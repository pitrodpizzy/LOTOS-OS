#ifndef SPACEWAR_H
#define SPACEWAR_H

#include "tex2d_engine.h"
#include "net_stack.h"

void sh_render_screen(int force_full);
void kernel_delay_ms(unsigned int ms);
extern volatile unsigned char sh_key_down[128];

#define SW_NET_PORT 7790
#define SW_MAX_TORP 16

static int sw_sin[360];
static int sw_cos[360];
static int sw_trig_ok = 0;

typedef struct {
    int x, y;       // Wspolrzedne 16.8 (ekran 1024x672 -> 0..262144, 0..172032)
    int vx, vy;
    int angle;
    int fuel;
    int score;
    int alive;
    int respawn_t;
    int cd;
    int thrusting;
} SWShip;

typedef struct {
    int active;
    int owner;      // 1 lub 2
    int x, y;
    int vx, vy;
    int life;
} SWTorpedo;

typedef struct {
    char magic[4];  // "SW62"
    uint8_t type;   // 1=Stan, 2=Trafienie
    int32_t x, y;
    int16_t angle;
    uint8_t thrust;
    uint8_t fire;
    int16_t score;
} __attribute__((packed)) SWNetPkt;

static void sw_init_trig(void)
{
    if (sw_trig_ok) return;
    sw_trig_ok = 1;
    for (int d = 0; d < 360; d++)
    {
        int a = d % 360;
        int sign = 1;
        if (a >= 180) { a -= 180; sign = -1; }
        int num = 4 * a * (180 - a);
        int den = 40500 - a * (180 - a);
        sw_sin[d] = sign * ((num * 1024) / (den ? den : 1));
    }
    for (int d = 0; d < 360; d++)
        sw_cos[d] = sw_sin[(d + 90) % 360];
}

static void sw_line(int x0, int y0, int x1, int y1, unsigned int col)
{
    int dx = x1 - x0; if (dx < 0) dx = -dx;
    int dy = y1 - y0; if (dy < 0) dy = -dy;
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;
    for (int steps = 0; steps < 600; steps++)
    {
        if (x0 >= 0 && x0 < 1022 && y0 >= 0 && y0 < 670)
            tex2d_rect(x0, y0, 2, 2, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx)  { err += dx; y0 += sy; }
    }
}

// Rysuje klasyczny wektorowy statek z 1962 r. (style=1: Needle smukly, style=2: Wedge szeroki)
static void sw_draw_ship(const SWShip* s, int style, unsigned int col)
{
    if (!s->alive) return;
    int sx = s->x >> 8;
    int sy = s->y >> 8;
    int a = (s->angle + 3600) % 360;
    int ca = sw_cos[a], sa = sw_sin[a];

    // Dziob statku
    int nx = sx + ((ca * 18) >> 10);
    int ny = sy + ((sa * 18) >> 10);

    // Lewe i prawe skrzydlo
    int la = (a + (style == 1 ? 150 : 138)) % 360;
    int ra = (a + (style == 1 ? 210 : 222)) % 360;
    int wing_len = (style == 1) ? 16 : 15;
    int lx = sx + ((sw_cos[la] * wing_len) >> 10);
    int ly = sy + ((sw_sin[la] * wing_len) >> 10);
    int rx = sx + ((sw_cos[ra] * wing_len) >> 10);
    int ry = sy + ((sw_sin[ra] * wing_len) >> 10);

    // Rufa (silnik)
    int tx = sx - ((ca * 8) >> 10);
    int ty = sy - ((sa * 8) >> 10);

    sw_line(nx, ny, lx, ly, col);
    sw_line(nx, ny, rx, ry, col);
    sw_line(lx, ly, tx, ty, col);
    sw_line(rx, ry, tx, ty, col);

    if (s->thrusting && s->fuel > 0)
    {
        int fx = sx - ((ca * 22) >> 10);
        int fy = sy - ((sa * 22) >> 10);
        sw_line(tx, ty, fx, fy, 0x00FFAA00);
    }
}

static void sw_num_str(int v, char out[12])
{
    int l = 0;
    if (v < 0) v = 0;
    if (v == 0) out[l++] = '0';
    else while (v > 0 && l < 10) { out[l++] = (char)('0' + (v % 10)); v /= 10; }
    for (int i = 0; i < l / 2; i++) { char t = out[i]; out[i] = out[l - 1 - i]; out[l - 1 - i] = t; }
    out[l] = 0;
}

static void sw_net_send(const uint8_t peer_ip[4], uint16_t peer_port, const SWNetPkt* pkt)
{
    uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    net_send_raw_eth(bcast, 0x88B8, pkt, sizeof(SWNetPkt));
    uint8_t mac[6];
    if (arp_lookup(peer_ip, mac))
        udp_send(SW_NET_PORT, peer_ip, peer_port, pkt, sizeof(SWNetPkt));
}

static int sw_net_recv(uint8_t out_sip[4], uint16_t* out_sport, SWNetPkt* out_pkt)
{
    uint8_t smac[6]; uint16_t et = 0;
    static uint8_t raw[1520];
    uint16_t rlen = net_recv_raw_eth(smac, &et, raw, 1500);
    if (rlen == 0) return 0;
    if (et == ETH_TYPE_ARP) { arp_handle_incoming(raw, rlen); return 0; }
    if (et == 0x88B8 && rlen >= sizeof(SWNetPkt))
    {
        const SWNetPkt* p = (const SWNetPkt*)raw;
        if (p->magic[0] == 'S' && p->magic[1] == 'W' && p->magic[2] == '6' && p->magic[3] == '2')
        {
            *out_pkt = *p;
            if (out_sport) *out_sport = SW_NET_PORT;
            return 1;
        }
    }
    if (et == ETH_TYPE_IPV4 && rlen >= 28 + sizeof(SWNetPkt) && raw[9] == IP_PROTO_UDP)
    {
        uint8_t ihl = (uint8_t)((raw[0] & 0x0F) * 4);
        uint16_t dp = ((uint16_t)raw[ihl + 2] << 8) | raw[ihl + 3];
        if (dp == SW_NET_PORT && rlen >= ihl + 8 + sizeof(SWNetPkt))
        {
            const SWNetPkt* p = (const SWNetPkt*)&raw[ihl + 8];
            if (p->magic[0] == 'S' && p->magic[1] == 'W' && p->magic[2] == '6' && p->magic[3] == '2')
            {
                for (int i = 0; i < 4; i++) out_sip[i] = raw[12 + i];
                if (out_sport) *out_sport = ((uint16_t)raw[ihl] << 8) | raw[ihl + 1];
                *out_pkt = *p;
                return 1;
            }
        }
    }
    return 0;
}

void spacewar_game(void)
{
    sw_init_trig();
    int mode = 0; // 0=VS AI, 1=2P Lokalnie, 2=LAN Host, 3=LAN Klient
    uint8_t peer_ip[4] = {192, 168, 1, 1};
    uint16_t peer_port = SW_NET_PORT;
    static char ip_buf[20] = "192.168.1.1";

    while (1)
    {
        tex2d_cls(0x00040814);
        const char* opts[5] = {
            "1. SPACEWAR! (1962) - 1 GRACZ vs KOMPUTER (AI)",
            "2. SPACEWAR! (1962) - 2 GRACZY NA JEDNEJ KLAWIATURZE",
            "3. SPACEWAR! LAN/IPv4 - ZALOZ GRE (HOST)",
            "4. SPACEWAR! LAN/IPv4 - DOLACZ DO GRY (WPISZ IP)",
            "5. POWROT DO KONSOLI"
        };
        int sel = 0;
        int act = tex_window_dialog("SPACEWAR! (1962) - BITWA KOSMICZNA Z GRAWITACJA", opts, 0, 5, &sel);
        if (act == -1 || (sel == 4 && act == 1)) { sh_render_screen(1); return; }
        if (sel == 0 && act == 1) { mode = 0; break; }
        if (sel == 1 && act == 1) { mode = 1; break; }
        if ((sel == 2 || sel == 3) && act == 1)
        {
            if (!net_lan_init() || !net_link_up())
            {
                tex2d_rect(262, 330, 500, 80, 0x00880000);
                draw_string(285, 360, "BLAD: Brak karty sieciowej lub kabla LAN!", 0x00FFFF00);
                while (sh_get_char() == 0);
                continue;
            }
            if (sel == 2) { mode = 2; break; }
            if (sel == 3)
            {
                // Proste wpisanie IP Hosta
                tex2d_rect(262, 290, 500, 140, 0x00101C30);
                draw_string(280, 305, "WPISZ IP HOSTA SPACEWAR (np. 192.168.1.1):", 0x00FFFF00);
                int l = 0; while (ip_buf[l] && l < 15) l++;
                int ok_ip = 0;
                while (1)
                {
                    tex2d_rect(280, 345, 300, 30, 0x00060C18);
                    draw_string(290, 353, ip_buf, 0x0000FF00);
                    char ch = 0; while ((ch = sh_get_char()) == 0);
                    if (ch == 27) break;
                    if (ch == 10 || ch == 13) { if (net_parse_ipv4(ip_buf, peer_ip)) { ok_ip = 1; break; } }
                    else if (ch == 8 && l > 0) ip_buf[--l] = 0;
                    else if (l < 15 && ((ch >= '0' && ch <= '9') || ch == '.')) { ip_buf[l++] = ch; ip_buf[l] = 0; }
                }
                if (ok_ip) { mode = 3; break; }
            }
        }
    }

    for (int i = 0; i < 128; i++) sh_key_down[i] = 0;

    SWShip s1 = {180 * 256, 336 * 256, 0, -320, 270, 1200, 0, 1, 0, 0, 0};
    SWShip s2 = {844 * 256, 336 * 256, 0,  320,  90, 1200, 0, 1, 0, 0, 0};
    if (mode == 3) { SWShip tmp = s1; s1 = s2; s2 = tmp; } // Klient startuje po prawej

    SWTorpedo torps[SW_MAX_TORP];
    for (int i = 0; i < SW_MAX_TORP; i++) torps[i].active = 0;

    if (mode == 2 || mode == 3)
    {
        char my_ip_s[20];
        net_format_ip(net_my_ip, my_ip_s);
        tex2d_cls(0x00060C18);
        draw_string(280, 300, mode == 2 ? "SPACEWAR HOST: Oczekiwanie na drugiego pilota..." : "SPACEWAR KLIENT: Laczenie z Hostem...", 0x00FFFF00);
        draw_string(280, 335, "TWOJE IP:", 0x0000FFFF);
        draw_string(370, 335, my_ip_s, 0x0000FF00);
        draw_string(280, 375, "[ESC] Anuluj", 0x00CCCCCC);

        SWNetPkt hello = {{'S','W','6','2'}, 1, s1.x, s1.y, (int16_t)s1.angle, 0, 0, 0};
        while (1)
        {
            if (sh_get_char() == 27) { sh_render_screen(1); return; }
            if (mode == 2)
            {
                uint8_t sip[4]; uint16_t sp = 0; SWNetPkt rx;
                if (sw_net_recv(sip, &sp, &rx))
                {
                    for (int i = 0; i < 4; i++) peer_ip[i] = sip[i];
                    peer_port = sp;
                    sw_net_send(peer_ip, peer_port, &hello);
                    break;
                }
            }
            else
            {
                sw_net_send(peer_ip, peer_port, &hello);
                uint8_t sip[4]; uint16_t sp = 0; SWNetPkt rx;
                if (sw_net_recv(sip, &sp, &rx)) break;
            }
            kernel_delay_ms(30);
        }
    }

    unsigned int rng = 1962;
    int star_anim = 0;

    while (1)
    {
        int fire1 = 0, hyper1 = 0, fire2 = 0, hyper2 = 0;
        char k = 0;
        while ((k = sh_get_char()) != 0)
        {
            if (k == 27) { sh_render_screen(1); return; }
            if (k == ' ') fire1 = 1;
            if (k == 'q' || k == 'Q' || k == 'h' || k == 'H') hyper1 = 1;
            if (k == 10 || k == 13) fire2 = 1;
            if (k == 'p' || k == 'P') hyper2 = 1;
        }

        // Sterowanie Statku 1 (A/D obrot, W ciag, Spacja torpeda, Q/H nadprzestrzen)
        if (s1.alive)
        {
            if (sh_key_down[0x1E]) s1.angle = (s1.angle + 354) % 360; // A
if (sh_key_down[0x20]) s1.angle = (s1.angle + 6) % 360;   // D
s1.thrusting = (sh_key_down[0x11] && s1.fuel > 0) ? 1 : 0; // W
if (s1.thrusting)
{
s1.vx += (sw_cos[s1.angle] * 5) >> 10;
s1.vy += (sw_sin[s1.angle] * 5) >> 10;
s1.fuel--;
}
if (hyper1)
{
rng = rng * 1664525U + 1013904223U;
s1.x = (100 + (int)((rng >> 8) % 820)) * 256;
rng = rng * 1664525U + 1013904223U;
s1.y = (80 + (int)((rng >> 8) % 500)) * 256;
s1.vx = 0; s1.vy = 0;
}
if (s1.cd > 0) s1.cd--;
if (fire1 && s1.cd == 0)
{
s1.cd = 14;
for (int t = 0; t < SW_MAX_TORP; t++)
{
if (!torps[t].active)
{
int tvx = s1.vx + ((sw_cos[s1.angle] * 1200) >> 10);
int tvy = s1.vy + ((sw_sin[s1.angle] * 1200) >> 10);
torps[t] = (SWTorpedo){1, 1, s1.x + ((sw_cos[s1.angle] * 22) >> 2), s1.y + ((sw_sin[s1.angle] * 22) >> 2), tvx, tvy, 75};
break;
}
}
}
}
// Sterowanie Statku 2 (AI, 2 Gracz lokalnie lub Siec LAN)
if (mode == 0 && s2.alive)
{
// Proste AI kosmiczne
int dx = (s1.x - s2.x) >> 8;
int dy = (s1.y - s2.y) >> 8;
int target_a = (dy < 0 ? 270 : 90);
if (dx > 40) target_a = (dy < -40 ? 315 : (dy > 40 ? 45 : 0));
else if (dx < -40) target_a = (dy < -40 ? 225 : (dy > 40 ? 135 : 180));
int diff = (target_a - s2.angle + 360) % 360;
if (diff > 180) s2.angle = (s2.angle + 356) % 360;
else if (diff > 4) s2.angle = (s2.angle + 4) % 360;
s2.thrusting = ((star_anim & 3) == 0 && s2.fuel > 0) ? 1 : 0;
if (s2.thrusting)
{
s2.vx += (sw_cos[s2.angle] * 4) >> 10;
s2.vy += (sw_sin[s2.angle] * 4) >> 10;
s2.fuel--;
}
if (s2.cd > 0) s2.cd--;
else if (s1.alive && diff < 15)
{
s2.cd = 26;
for (int t = 0; t < SW_MAX_TORP; t++)
if (!torps[t].active)
{
int tvx = s2.vx + ((sw_cos[s2.angle] * 1100) >> 10);
int tvy = s2.vy + ((sw_sin[s2.angle] * 1100) >> 10);
torps[t] = (SWTorpedo){1, 2, s2.x + ((sw_cos[s2.angle] * 22) >> 2), s2.y + ((sw_sin[s2.angle] * 22) >> 2), tvx, tvy, 75};
break;
}
}
}
else if (mode == 1 && s2.alive)
{
if (sh_key_down[0x4B]) s2.angle = (s2.angle + 354) % 360; // Left
if (sh_key_down[0x4D]) s2.angle = (s2.angle + 6) % 360;   // Right
s2.thrusting = (sh_key_down[0x48] && s2.fuel > 0) ? 1 : 0; // Up
if (s2.thrusting)
{
s2.vx += (sw_cos[s2.angle] * 5) >> 10;
s2.vy += (sw_sin[s2.angle] * 5) >> 10;
s2.fuel--;
}
if (hyper2)
{
rng = rng * 1664525U + 1013904223U;
s2.x = (100 + (int)((rng >> 8) % 820)) * 256;
rng = rng * 1664525U + 1013904223U;
s2.y = (80 + (int)((rng >> 8) % 500)) * 256;
s2.vx = 0; s2.vy = 0;
}
if (s2.cd > 0) s2.cd--;
if (fire2 && s2.cd == 0)
{
s2.cd = 14;
for (int t = 0; t < SW_MAX_TORP; t++)
if (!torps[t].active)
{
int tvx = s2.vx + ((sw_cos[s2.angle] * 1200) >> 10);
int tvy = s2.vy + ((sw_sin[s2.angle] * 1200) >> 10);
torps[t] = (SWTorpedo){1, 2, s2.x + ((sw_cos[s2.angle] * 22) >> 2), s2.y + ((sw_sin[s2.angle] * 22) >> 2), tvx, tvy, 75};
break;
}
}
}
else if (mode >= 2)
{
SWNetPkt tx = {{'S','W','6','2'}, 1, s1.x, s1.y, (int16_t)s1.angle, (uint8_t)s1.thrusting, (uint8_t)fire1, (int16_t)s1.score};
sw_net_send(peer_ip, peer_port, &tx);
uint8_t sip[4]; uint16_t sp = 0; SWNetPkt rx;
for (int lim = 0; lim < 4 && sw_net_recv(sip, &sp, &rx); lim++)
{
s2.x = rx.x; s2.y = rx.y; s2.angle = rx.angle; s2.thrusting = rx.thrust;
if (rx.fire)
{
for (int t = 0; t < SW_MAX_TORP; t++)
if (!torps[t].active)
{
int tvx = (sw_cos[s2.angle] * 1200) >> 10;
int tvy = (sw_sin[s2.angle] * 1200) >> 10;
torps[t] = (SWTorpedo){1, 2, s2.x + ((sw_cos[s2.angle] * 22) >> 2), s2.y + ((sw_sin[s2.angle] * 22) >> 2), tvx, tvy, 75};
break;
}
}
}
}
// Fizyka grawitacji centralnej gwiazdy (512, 336) oraz zawijanie krawedzi ekranu
SWShip* ships[2] = {&s1, &s2};
for (int si = 0; si < 2; si++)
{
SWShip* sh = ships[si];
if (!sh->alive)
{
if (--sh->respawn_t <= 0)
{
sh->alive = 1; sh->fuel = 500;
sh->x = (si == 0 ? 180 : 844) * 256; sh->y = 336 * 256;
sh->vx = 0; sh->vy = (si == 0 ? -320 : 320);
}
continue;
}
if (mode >= 2 && si == 1) continue; // Pozycja Gracza 2 przychodzi z sieci
int dx = 512 - (sh->x >> 8);
int dy = 336 - (sh->y >> 8);
int d2 = dx * dx + dy * dy;
if (d2 < 320) // Wpadniecie w gwiazde!
{
sh->alive = 0; sh->respawn_t = 50;
ships[1 - si]->score++;
continue;
}
if (d2 > 320)
{
int grav = 22000 / d2;
if (grav > 12) grav = 12;
sh->vx += (dx * grav) / 16;
sh->vy += (dy * grav) / 16;
}
// Ograniczenie predkosci maksymalnej
if (sh->vx > 1400) sh->vx = 1400; if (sh->vx < -1400) sh->vx = -1400;
if (sh->vy > 1400) sh->vy = 1400; if (sh->vy < -1400) sh->vy = -1400;
sh->x += sh->vx;
sh->y += sh->vy;
if (sh->x < 0) sh->x += 1024 * 256;
if (sh->x >= 1024 * 256) sh->x -= 1024 * 256;
if (sh->y < 0) sh->y += 672 * 256;
if (sh->y >= 672 * 256) sh->y -= 672 * 256;
}
// Ruch torped + grawitacja gwiazdy + kolizje ze statkami
for (int t = 0; t < SW_MAX_TORP; t++)
{
if (!torps[t].active) continue;
if (--torps[t].life <= 0) { torps[t].active = 0; continue; }
int dx = 512 - (torps[t].x >> 8);
int dy = 336 - (torps[t].y >> 8);
int d2 = dx * dx + dy * dy;
if (d2 < 260) { torps[t].active = 0; continue; }
torps[t].x += torps[t].vx;
torps[t].y += torps[t].vy;
if (torps[t].x < 0) torps[t].x += 1024 * 256;
if (torps[t].x >= 1024 * 256) torps[t].x -= 1024 * 256;
if (torps[t].y < 0) torps[t].y += 672 * 256;
if (torps[t].y >= 672 * 256) torps[t].y -= 672 * 256;
int tx = torps[t].x >> 8, ty = torps[t].y >> 8;
if (s1.alive && torps[t].owner == 2)
{
int hx = (s1.x >> 8) - tx; if (hx < 0) hx = -hx;
int hy = (s1.y >> 8) - ty; if (hy < 0) hy = -hy;
if (hx < 16 && hy < 16) { s1.alive = 0; s1.respawn_t = 50; s2.score++; torps[t].active = 0; }
}
if (s2.alive && torps[t].owner == 1)
{
int hx = (s2.x >> 8) - tx; if (hx < 0) hx = -hx;
int hy = (s2.y >> 8) - ty; if (hy < 0) hy = -hy;
if (hx < 16 && hy < 16) { s2.alive = 0; s2.respawn_t = 50; s1.score++; torps[t].active = 0; }
}
}
// Renderowanie kosmosu (1962 PDP-1 Vector Look!)
tex2d_rect(0, 0, 1024, 672, 0x00030610);
// Gwiazdy w tle
for (int st = 0; st < 40; st++)
{
int sx = (st * 197 + 53) % 1020;
int sy = (st * 131 + 29) % 668;
tex2d_rect(sx, sy, 2, 2, (st & 1) ? 0x00557799 : 0x00334466);
}
// Centralna gwiazda z pulsujacymi promieniami grawitacji
star_anim++;
int r_pulse = 10 + (star_anim & 7);
sw_line(512 - r_pulse, 336, 512 + r_pulse, 336, 0x00FFFF00);
sw_line(512, 336 - r_pulse, 512, 336 + r_pulse, 0x00FFFF00);
sw_line(512 - 8, 336 - 8, 512 + 8, 336 + 8, 0x00FFAA00);
sw_line(512 - 8, 336 + 8, 512 + 8, 336 - 8, 0x00FFAA00);
sw_draw_ship(&s1, 1, 0x0000FFFF);
sw_draw_ship(&s2, 2, 0x00FF4466);
for (int t = 0; t < SW_MAX_TORP; t++)
if (torps[t].active)
tex2d_rect((torps[t].x >> 8) - 2, (torps[t].y >> 8) - 2, 4, 4, torps[t].owner == 1 ? 0x0000FF88 : 0x00FF6644);
// HUD dolny
tex2d_rect(0, 672, 1024, 96, 0x000C1424);
tex2d_rect(0, 672, 1024, 3, 0x000088CC);
char b_sc1[12], b_sc2[12], b_fl1[12], b_fl2[12];
sw_num_str(s1.score, b_sc1); sw_num_str(s2.score, b_sc2);
sw_num_str(s1.fuel, b_fl1);  sw_num_str(s2.fuel, b_fl2);
draw_string(20, 686, "NEEDLE (P1):", 0x0000FFFF); draw_string(125, 686, b_sc1, 0x00FFFF00);
draw_string(180, 686, "PALIWO:", 0x00CCCCCC);      draw_string(245, 686, b_fl1, 0x0000FF00);
draw_string(520, 686, "WEDGE (P2):", 0x00FF4466);  draw_string(620, 686, b_sc2, 0x00FFFF00);
draw_string(675, 686, "PALIWO:", 0x00CCCCCC);      draw_string(740, 686, b_fl2, 0x0000FF00);
draw_string(20, 728, "P1: [W] Ciag [A/D] Obrot [SPACJA] Torpeda [Q] Nadprzestrzen  |  P2: [Strzalki] [Enter] [P]  |  [ESC] Wyjscie", 0x00AAAAAA);
kernel_delay_ms(16);
}
}
#endif
