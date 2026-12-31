#ifndef LOTOS_MINECRAFT_H
#define LOTOS_MINECRAFT_H

#include "tex2d_engine.h"
#include "lotos_paint.h"
#include "net_stack.h"
#include "net_nat.h"

extern unsigned int* framebuffer;
extern unsigned int framebuffer_pitch;
extern unsigned int framebuffer_width;
extern unsigned int framebuffer_height;

void sh_render_screen(int force_full);
void kernel_delay_ms(unsigned int ms);
extern volatile int sh_shift_down;
extern volatile unsigned char sh_key_down[128];

#define MC_WX 32
#define MC_WY 16
#define MC_WZ 32

#define MC_VIEW_W 1024
#define MC_VIEW_H 672
#define MC_NET_PORT 7778

static int mc_res_idx = 2;   // 0=64x42, 1=128x84, 2=256x168, 3=512x336
static int mc_qual_idx = 2;  // 0=10 krokow, 1=18 krokow, 2=28 krokow, 3=40 krokow + mgla
static const int mc_res_rx[4]    = { 64, 128, 256, 512 };
static const int mc_res_ry[4]    = { 42,  84, 168, 336 };
static const int mc_res_scale[4] = { 16,   8,   4,   2 };
static const char* mc_res_lbl[4] = {
    "64x42 [MEGA MALA - TURBO FPS]",
    "128x84 [MALA RETRO - 4x SZYBCIEJ]",
    "256x168 [DOMYSLNA - ZBALANSOWANA]",
    "512x336 [WYSOKA HD - ULTRA OSTRO]"
};
static const int mc_qual_steps[4] = { 10, 18, 28, 42 };
static const char* mc_qual_lbl[4] = {
    "1/4 [TURBO - ZASIEG 10 BLOKOW]",
    "2/4 [SZYBKA - ZASIEG 18 BLOKOW]",
    "3/4 [STANDARD - ZASIEG 28 BLOKOW]",
    "4/4 [MAX - ZASIEG 42 + MGLA GLEBI]"
};

#define MC_RAYS_X (mc_res_rx[mc_res_idx])
#define MC_RAYS_Y (mc_res_ry[mc_res_idx])
#define MC_SCALE  (mc_res_scale[mc_res_idx])

static unsigned char mc_world[MC_WX][MC_WY][MC_WZ];
static unsigned int mc_backbuf[MC_VIEW_W * MC_VIEW_H] __attribute__((aligned(16)));
static unsigned int mc_tex[11][16][16];
static unsigned int mc_tex_side[11][16][16];
static unsigned int mc_tex_dark[11][16][16];

static int mc_sin[360];
static int mc_cos[360];
static int mc_ready = 0;

static void mc_init_engine(void)
{
    if (mc_ready) return;
    mc_ready = 1;

    for (int d = 0; d < 360; d++) {
        int a = d % 360, sign = 1;
        if (a >= 180) { a -= 180; sign = -1; }
        int num = 4 * a * (180 - a), den = 40500 - a * (180 - a);
        mc_sin[d] = sign * ((num * 1024) / (den ? den : 1));
    }
    for (int d = 0; d < 360; d++) mc_cos[d] = mc_sin[(d + 90) % 360];

    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            int n = (x * 7 + y * 13) & 7;
            mc_tex[1][x][y]      = (n < 3) ? 0x0033AA22 : ((n < 6) ? 0x00268818 : 0x0044CC33);
            mc_tex_side[1][x][y] = (y < 4 + (x & 1)) ? 0x002E991E : ((n < 4) ? 0x006B4423 : 0x0058361A);
            mc_tex[2][x][y] = mc_tex_side[2][x][y] = (n < 3) ? 0x006B4423 : ((n < 6) ? 0x0058361A : 0x007A502C);
            mc_tex[3][x][y] = mc_tex_side[3][x][y] = (n < 3) ? 0x00787C84 : ((n < 6) ? 0x0062666E : 0x008C9098);
            mc_tex[4][x][y]      = ((x - 8)*(x - 8) + (y - 8)*(y - 8) < 25) ? 0x00B88A44 : 0x004E3218;
            mc_tex_side[4][x][y] = (x % 4 == 0) ? 0x003E2610 : 0x005C3A1C;
            mc_tex[5][x][y] = mc_tex_side[5][x][y] = ((x + y) & 1) ? 0x001E7A1E : 0x00145814;
            int mort = (y % 4 == 0) || (((y / 4) & 1) ? (x % 8 == 4) : (x % 8 == 0));
            mc_tex[6][x][y] = mc_tex_side[6][x][y] = mort ? 0x00CCCCCC : ((n < 4) ? 0x00AA3322 : 0x008E2618);
            mc_tex[7][x][y] = mc_tex_side[7][x][y] = (y % 4 == 0) ? 0x006E4820 : ((n < 4) ? 0x00A87438 : 0x0094642E);
            mc_tex[8][x][y] = mc_tex_side[8][x][y] = ((x + y) % 5 == 0) ? 0x0044AAFF : 0x001866CC;
            int dia = ((x >= 4 && x <= 6 && y >= 4 && y <= 6) || (x >= 10 && x <= 12 && y >= 9 && y <= 11));
            mc_tex[9][x][y] = mc_tex_side[9][x][y] = dia ? 0x0000FFFF : mc_tex[3][x][y];
            mc_tex[10][x][y] = mc_tex_side[10][x][y] = ((x + y) % 3 == 0) ? 0x00FFFF00 : 0x00EE3300;
            for (int b = 1; b <= 10; b++)
                mc_tex_dark[b][x][y] = (mc_tex_side[b][x][y] >> 1) & 0x007F7F7F;
        }
    }
}

static unsigned int mc_rng = 202612;
static int mc_rand(int min, int max)
{
    mc_rng = mc_rng * 1664525U + 1013904223U;
    return min + (int)((mc_rng >> 8) % (unsigned int)(max - min + 1));
}

static void mc_num_str(int val, char* out)
{
    int l = 0, neg = 0;
    if (val < 0) { neg = 1; val = -val; }
    if (val == 0) out[l++] = '0';
    else while (val > 0 && l < 10) { out[l++] = (char)('0' + (val % 10)); val /= 10; }
    if (neg) out[l++] = '-';
    for (int i = 0; i < l / 2; i++) { char t = out[i]; out[i] = out[l - 1 - i]; out[l - 1 - i] = t; }
    out[l] = 0;
}

static void mc_generate_world(int seed)
{
    mc_rng = (unsigned int)(seed * 7919 + 133);
    for (int x = 0; x < MC_WX; x++)
        for (int y = 0; y < MC_WY; y++)
            for (int z = 0; z < MC_WZ; z++)
                mc_world[x][y][z] = 0;

    for (int x = 0; x < MC_WX; x++) {
        for (int z = 0; z < MC_WZ; z++) {
            int h = 5 + ((mc_sin[(x * 18 + seed * 11) % 360] + mc_cos[(z * 18 + seed * 7) % 360]) >> 9);
            if (h < 3) h = 3;
            if (h > 10) h = 10;
            for (int y = 0; y <= h; y++) {
                if (y == 0) mc_world[x][y][z] = 3;
                else if (y < h - 2) {
                    int r = mc_rand(0, 100);
                    mc_world[x][y][z] = (r < 5) ? 9 : ((r < 8) ? 10 : 3);
                }
                else if (y < h) mc_world[x][y][z] = 2;
                else mc_world[x][y][z] = (h <= 4) ? 8 : 1;
            }
            if (h < 4) {
                for (int wy = h + 1; wy <= 4; wy++) mc_world[x][wy][z] = 8;
            }
        }
    }
    for (int t = 0; t < 16; t++) {
        int tx = mc_rand(3, MC_WX - 4), tz = mc_rand(3, MC_WZ - 4), gy = -1;
        for (int y = MC_WY - 6; y >= 3; y--) if (mc_world[tx][y][tz] == 1) { gy = y; break; }
        if (gy != -1) {
            for (int h = 1; h <= 3; h++) mc_world[tx][gy + h][tz] = 4;
            for (int lx = -1; lx <= 1; lx++)
                for (int lz = -1; lz <= 1; lz++)
                    for (int ly = 3; ly <= 4; ly++)
                        if (mc_world[tx + lx][gy + ly][tz + lz] == 0)
                            mc_world[tx + lx][gy + ly][tz + lz] = 5;
        }
    }
}

static int mc_save_world(const char* fname)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    static unsigned char buf[16400];
    buf[0] = 'M'; buf[1] = 'C'; buf[2] = 'W'; buf[3] = '1';
    int p = 4;
    for (int x = 0; x < MC_WX; x++)
        for (int y = 0; y < MC_WY; y++)
            for (int z = 0; z < MC_WZ; z++)
                buf[p++] = mc_world[x][y][z];
    return fat32_write_file(&global_vol, fname, buf, (unsigned int)p);
}

static int mc_load_world(const char* fname)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    static unsigned char buf[16400];
    unsigned int rsz = 0;
    if (!fat32_read_file(&global_vol, fname, buf, sizeof(buf), &rsz)) return 0;
    if (rsz < 4 + MC_WX * MC_WY * MC_WZ || buf[0] != 'M' || buf[1] != 'C') return 0;
    int p = 4;
    for (int x = 0; x < MC_WX; x++)
        for (int y = 0; y < MC_WY; y++)
            for (int z = 0; z < MC_WZ; z++)
                mc_world[x][y][z] = buf[p++];
    return 1;
}

// === MENU USTAWIEN GRAFICZNYCH MINECRAFT (SUWAKI LEWO/PRAWO) ===
static void mc_gfx_options_ui(void)
{
    int gsel = 0;
    while (sh_get_char() != 0);
    for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
    while (1) {
        char val_res[64] = "[....] ";
        for (int b = 0; b < 4; b++) val_res[1 + b] = (b <= mc_res_idx) ? '#' : '-';
        const char* rtxt = mc_res_lbl[mc_res_idx];
        int p = 7;
        for (int i = 0; rtxt[i] && p < 62; i++) val_res[p++] = rtxt[i];
        val_res[p] = 0;

        char val_qual[64] = "[....] ";
        for (int b = 0; b < 4; b++) val_qual[1 + b] = (b <= mc_qual_idx) ? '#' : '-';
        const char* qtxt = mc_qual_lbl[mc_qual_idx];
        p = 7;
        for (int i = 0; qtxt[i] && p < 62; i++) val_qual[p++] = qtxt[i];
        val_qual[p] = 0;

        const char* glabels[3] = {
            "ROZDZIELCZOSC VOXELI (Lewo/Prawo):",
            "ZASIEG WIDZENIA / MGLA (Lewo/Prawo):",
            "POWROT DO GRY / MENU"
        };
        const char* gvals[3] = { val_res, val_qual, "[ENTER / ESC / O]" };
        int gact = tex_window_dialog("MINECRAFT - USTAWIENIA GRAFIKI (STRZALKI LEWO/PRAWO)", glabels, gvals, 3, &gsel);
        if (gact == -1 || (gsel == 2 && gact == 1)) break;
        if (gsel == 0) {
            if (gact == -2 && mc_res_idx > 0) mc_res_idx--;
            else if ((gact == 2 || gact == 1) && mc_res_idx < 3) mc_res_idx++;
            else if (gact == 1 && mc_res_idx == 3) mc_res_idx = 0;
        } else if (gsel == 1) {
            if (gact == -2 && mc_qual_idx > 0) mc_qual_idx--;
            else if ((gact == 2 || gact == 1) && mc_qual_idx < 3) mc_qual_idx++;
            else if (gact == 1 && mc_qual_idx == 3) mc_qual_idx = 0;
        }
    }
    while (sh_get_char() != 0);
    for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
}

// === MULTIPLAYER UDP 7778 + ETHERNET 0x88C6/0x88C7 (IDENTYCZNY MECHANIZM JAK W WOLF3D) ===
typedef struct {
    char magic[4];      // "MCMP"
    uint8_t pkt_type;   // 1=Pozycja, 2=Blok zmieniony, 3=Czat, 10=Join, 11=HostAck
    int16_t px, py, pz;
    int16_t yaw;
    uint8_t bx, by, bz, bval;
    char chat_txt[44];
} __attribute__((packed)) MCNetPkt;

typedef struct {
    char magic[4];      // "MCBL" lub "MCBQ"
    char host_name[16];
    uint8_t mode;
    uint8_t pub_ip[4];
    uint8_t lan_ip[4];
} __attribute__((packed)) MCLobbyBeacon;

typedef struct {
    int active;
    char name[16];
    uint8_t ip[4];
    int is_saved;
} MCServerEntry;

static MCServerEntry mc_srv_list[12];
static char mc_chat_log[3][64];
static int mc_chat_timer = 0;

static void mc_chat_push(const char* prefix, const char* txt)
{
    for (int i = 0; i < 2; i++)
for (int k = 0; k < 64; k++) mc_chat_log[i][k] = mc_chat_log[i + 1][k];
int p = 0;
for (int i = 0; prefix[i] && p < 62; i++) mc_chat_log[2][p++] = prefix[i];
for (int i = 0; txt[i] && p < 62; i++) mc_chat_log[2][p++] = txt[i];
mc_chat_log[2][p] = 0;
mc_chat_timer = 210;
}
static int mc_prompt_ip_dialog(char out_ip_str[20], uint8_t out_ip[4])
{
tex2d_rect(262, 290, 500, 150, 0x00142038);
tex2d_rect(262, 290, 500, 30, 0x000055AA);
draw_string(280, 298, "WPISZ ADRES IP HOSTA MINECRAFT (np. 10.0.2.2):", 0x00FFFF00);
draw_string(280, 405, "[ENTER] Polacz UDP 7778   [ESC] Anuluj", 0x00CCCCCC);
int len = 0; while (out_ip_str[len] && len < 15) len++;
while (1) {
tex2d_rect(280, 340, 320, 34, 0x00081020);
draw_string(292, 349, out_ip_str, 0x0000FF00);
char k = 0; while ((k = sh_get_char()) == 0) kernel_delay_ms(8);
if (k == 27) return 0;
if (k == 10 || k == 13) { if (net_parse_ipv4(out_ip_str, out_ip)) return 1; }
else if (k == 8 && len > 0) out_ip_str[--len] = 0;
else if (len < 15 && ((k >= '0' && k <= '9') || k == '.')) { out_ip_str[len++] = k; out_ip_str[len] = 0; }
}
}
static void mc_load_saved_servers(void)
{
for (int i = 0; i < 12; i++) mc_srv_list[i].active = 0;
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
static uint8_t sbuf[512];
unsigned int rsz = 0;
if (fat32_read_file(&global_vol, "MCSERV.DAT", sbuf, 512, &rsz) && rsz >= 4) {
int cnt = sbuf[0]; if (cnt > 8) cnt = 8;
for (int i = 0; i < cnt && (4 + i * 24 + 24) <= (int)rsz; i++) {
mc_srv_list[i].active = 1; mc_srv_list[i].is_saved = 1;
for (int k = 0; k < 16; k++) mc_srv_list[i].name[k] = (char)sbuf[4 + i * 24 + k];
for (int k = 0; k < 4; k++)  mc_srv_list[i].ip[k]   = sbuf[4 + i * 24 + 16 + k];
}
}
}
static void mc_save_server_to_disk(const char* name, const uint8_t ip[4])
{
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
for (int i = 0; i < 8; i++)
if (mc_srv_list[i].active && mc_srv_list[i].is_saved &&
mc_srv_list[i].ip[0] == ip[0] && mc_srv_list[i].ip[1] == ip[1] &&
mc_srv_list[i].ip[2] == ip[2] && mc_srv_list[i].ip[3] == ip[3]) return;
for (int i = 0; i < 8; i++) {
if (!mc_srv_list[i].active || !mc_srv_list[i].is_saved) {
mc_srv_list[i].active = 1; mc_srv_list[i].is_saved = 1;
for (int k = 0; k < 15; k++) mc_srv_list[i].name[k] = name[k];
mc_srv_list[i].name[15] = 0;
for (int k = 0; k < 4; k++) mc_srv_list[i].ip[k] = ip[k];
break;
}
}
static uint8_t sbuf[256];
for (int i = 0; i < 256; i++) sbuf[i] = 0;
int cnt = 0;
for (int i = 0; i < 8; i++) {
if (mc_srv_list[i].active && mc_srv_list[i].is_saved) {
for (int k = 0; k < 16; k++) sbuf[4 + cnt * 24 + k] = (uint8_t)mc_srv_list[i].name[k];
for (int k = 0; k < 4; k++)  sbuf[4 + cnt * 24 + 16 + k] = mc_srv_list[i].ip[k];
cnt++;
}
}
sbuf[0] = (uint8_t)cnt;
fat32_write_file(&global_vol, "MCSERV.DAT", sbuf, (unsigned int)(4 + cnt * 24));
}
static int mc_lobby_browser_ui(char ip_input[20], uint8_t out_ip[4])
{
mc_load_saved_servers();
int sel = 0, scan_t = 0, dirty = 1;
const char* status = "Gotowe! [ENTER] Dolacz | [I] Dodaj IP routera | [D] Usun | [ESC] Wroc";
while (1) {
if (scan_t == 0) {
uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
MCLobbyBeacon probe = {{'M','C','B','Q'}, "SCANNER", 0, {0}, {0}};
net_send_raw_eth(bcast, 0x88CA, &probe, sizeof(probe));
uint8_t bcast_ip[4] = {255,255,255,255};
udp_send(MC_NET_PORT, bcast_ip, MC_NET_PORT, &probe, sizeof(probe));
for (int i = 0; i < 12; i++)
if (mc_srv_list[i].active && mc_srv_list[i].is_saved)
udp_send(MC_NET_PORT, mc_srv_list[i].ip, MC_NET_PORT, &probe, sizeof(probe));
}
scan_t = (scan_t + 1) % 30;
for (int p = 0; p < 6; p++) {
uint8_t smac[6], sip[4] = {0}; uint16_t et = 0;
static uint8_t raw[1520];
uint16_t rlen = net_recv_raw_eth(smac, &et, raw, 1500);
if (rlen == 0) break;
if (et == ETH_TYPE_ARP) { arp_handle_incoming(raw, rlen); continue; }
const MCLobbyBeacon* b = 0;
if (et == 0x88CA && rlen >= sizeof(MCLobbyBeacon)) {
b = (const MCLobbyBeacon*)raw;
for (int k = 0; k < 4; k++) sip[k] = b->lan_ip[k];
} else if (et == ETH_TYPE_IPV4 && rlen >= 28 + sizeof(MCLobbyBeacon) && raw[9] == IP_PROTO_UDP) {
uint8_t ihl = (uint8_t)((raw[0] & 0x0F) * 4);
uint16_t dp = ((uint16_t)raw[ihl + 2] << 8) | raw[ihl + 3];
if (dp == MC_NET_PORT && rlen >= ihl + 8 + sizeof(MCLobbyBeacon)) {
b = (const MCLobbyBeacon*)&raw[ihl + 8];
for (int k = 0; k < 4; k++) sip[k] = raw[12 + k];
}
}
if (b && b->magic[0] == 'M' && b->magic[1] == 'C' && b->magic[2] == 'B' && b->magic[3] == 'L') {
int found = -1;
for (int i = 0; i < 12; i++)
if (mc_srv_list[i].active && mc_srv_list[i].ip[0] == sip[0] && mc_srv_list[i].ip[1] == sip[1] &&
mc_srv_list[i].ip[2] == sip[2] && mc_srv_list[i].ip[3] == sip[3]) { found = i; break; }
if (found == -1) for (int i = 0; i < 12; i++) if (!mc_srv_list[i].active) { found = i; break; }
if (found != -1) {
mc_srv_list[found].active = 1;
for (int k = 0; k < 15; k++) mc_srv_list[found].name[k] = b->host_name[k];
mc_srv_list[found].name[15] = 0;
for (int k = 0; k < 4; k++) mc_srv_list[found].ip[k] = sip[k];
status = "ZNALEZIONO SERWER MINECRAFT! Nacisnij [ENTER] aby dolaczyc!";
dirty = 1;
}
}
}
if (dirty) {
dirty = 0;
tex2d_cls(0x000A1410);
tex2d_rect(0, 0, 1024, 36, 0x001E5C2A);
char my_pub_s[20]; net_format_ip(net_public_ip_ok ? net_public_ip : net_my_ip, my_pub_s);
draw_string(16, 10, "MINECRAFT 3D PRZEGLADARKA LOBBY | TWOJE IP:", 0x00FFFF00);
draw_string(390, 10, my_pub_s, 0x0000FF00);
tex2d_rect(32, 48, 960, 28, 0x0014281C);
draw_string(44, 56, "[I] DODAJ IP ROUTERA ZNAJOMEGO   |   [R] ODSWIEZ SKAN   |   [ESC] WROC", 0x0000FFFF);
for (int i = 0; i < 10; i++) {
int ry = 88 + i * 56;
tex2d_rect(32, ry, 960, 46, (i == sel) ? 0x00246834 : 0x00122018);
if (mc_srv_list[i].active) {
char ip_s[20]; net_format_ip(mc_srv_list[i].ip, ip_s);
draw_string(48, ry + 15, mc_srv_list[i].is_saved ? "[ZAPISANY]" : "[WYKRYTY] ", 0x00FFAA00);
draw_string(145, ry + 15, mc_srv_list[i].name, 0x00FFFFFF);
draw_string(350, ry + 15, "IP:", 0x0000FFFF);
draw_string(382, ry + 15, ip_s, 0x0000FF00);
draw_string(620, ry + 15, "SWIAT 32x16x32", 0x00FFFF00);
draw_string(780, ry + 15, "[ENTER = DOLACZ]", 0x0000FF88);
} else {
draw_string(48, ry + 15, "(wolny slot - wcisnij [I] aby dodac IP lub czekaj na hosta)", 0x00446655);
}
}
tex2d_rect(0, 736, 1024, 32, 0x0014281C);
draw_string(16, 744, status, 0x0000FFFF);
}
char k = sh_get_char();
if (k == 0) { kernel_delay_ms(12); continue; }
dirty = 1;
if (k == 27) return 0;
if (k == 'w' || k == 'W' || k == 0x11) sel = (sel + 9) % 10;
if (k == 's' || k == 'S' || k == 0x12) sel = (sel + 1) % 10;
if (k == 'r' || k == 'R') { scan_t = 0; status = "Ponowne skanowanie sieci..."; }
if (k == 'i' || k == 'I') {
if (mc_prompt_ip_dialog(ip_input, out_ip)) {
mc_save_server_to_disk("MC_SERWER", out_ip);
mc_load_saved_servers();
status = "Zapisano IP serwera! Wybierz go i wcisnij ENTER.";
}
}
if ((k == 'd' || k == 'D') && mc_srv_list[sel].active) {
mc_srv_list[sel].active = 0; mc_srv_list[sel].is_saved = 0;
status = "Usunieto wpis z listy.";
}
if ((k == 10 || k == 13 || k == ' ') && mc_srv_list[sel].active) {
for (int b = 0; b < 4; b++) out_ip[b] = mc_srv_list[sel].ip[b];
return 1;
}
}
}
static void mc_net_send(const uint8_t peer_ip[4], uint16_t peer_port, const MCNetPkt* pkt)
{
uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
net_send_raw_eth(bcast, 0x88C6, pkt, sizeof(MCNetPkt));
udp_send(MC_NET_PORT, peer_ip, peer_port, pkt, sizeof(MCNetPkt));
}
static int mc_net_recv(uint8_t out_sip[4], uint16_t* out_sport, MCNetPkt* out_pkt)
{
uint8_t smac[6]; uint16_t etype = 0;
static uint8_t raw[1520];
uint16_t rlen = net_recv_raw_eth(smac, &etype, raw, 1500);
if (rlen > 0) {
if (etype == 0x88C6 && rlen >= sizeof(MCNetPkt)) {
const MCNetPkt* p = (const MCNetPkt*)raw;
if (p->magic[0] == 'M' && p->magic[1] == 'C' && p->magic[2] == 'M' && p->magic[3] == 'P') {
*out_pkt = *p; if (out_sport) *out_sport = MC_NET_PORT; return 1;
}
} else if (etype == ETH_TYPE_ARP) arp_handle_incoming(raw, rlen);
else if (etype == ETH_TYPE_IPV4 && rlen >= 28 && raw[9] == IP_PROTO_UDP) {
uint8_t ihl = (uint8_t)((raw[0] & 0x0F) * 4);
if (rlen >= ihl + 8 + sizeof(MCNetPkt)) {
uint16_t dport = ((uint16_t)raw[ihl + 2] << 8) | raw[ihl + 3];
if (dport == MC_NET_PORT) {
const MCNetPkt* p = (const MCNetPkt*)&raw[ihl + 8];
if (p->magic[0] == 'M' && p->magic[1] == 'C' && p->magic[2] == 'M' && p->magic[3] == 'P') {
for (int i = 0; i < 4; i++) out_sip[i] = raw[12 + i];
if (out_sport) *out_sport = ((uint16_t)raw[ihl] << 8) | raw[ihl + 1];
*out_pkt = *p; return 1;
}
}
}
}
}
return 0;
}
static int mc_hit_valid = 0;
static int mc_hit_bx = 0, mc_hit_by = 0, mc_hit_bz = 0;
static int mc_place_bx = 0, mc_place_by = 0, mc_place_bz = 0;
static int mc_peer_active = 0, mc_peer_x = 0, mc_peer_y = 0, mc_peer_z = 0;
static void mc_render_3d(int px, int py, int pz, int yaw, int pitch)
{
int cy = mc_cos[yaw], sy = mc_sin[yaw];
int cp = mc_cos[(pitch + 360) % 360], sp = mc_sin[(pitch + 360) % 360];
int fwd_x = (cy * cp) >> 10, fwd_y = sp, fwd_z = (sy * cp) >> 10;
int right_x = -sy, right_y = 0, right_z = cy;
int up_x = (-cy * sp) >> 10, up_y = cp, up_z = (-sy * sp) >> 10;
int rx_cnt = MC_RAYS_X;
int ry_cnt = MC_RAYS_Y;
int sc = MC_SCALE;
int max_st = mc_qual_steps[mc_qual_idx];
int use_fog = (mc_qual_idx >= 3);
// Pozycja 2. gracza w siatce (do rysowania jego postaci w swiecie 3D!)
int p2_gx = mc_peer_x >> 8, p2_gy_foot = (mc_peer_y - 320) >> 8, p2_gy_head = mc_peer_y >> 8, p2_gz = mc_peer_z >> 8;
mc_hit_valid = 0;
for (int ry = 0; ry < ry_cnt; ry++) {
int v_cam = ((ry_cnt / 2 - ry) * 1024) / ry_cnt;
unsigned int sky_col = (v_cam > 0) ? (0x004488EE + ((v_cam >> 4) << 8)) : 0x00284820;
for (int rx = 0; rx < rx_cnt; rx++) {
int u_cam = ((rx - rx_cnt / 2) * 1360) / rx_cnt;
int rdx = fwd_x + ((right_x * u_cam + up_x * v_cam) >> 10);
int rdy = fwd_y + ((right_y * u_cam + up_y * v_cam) >> 10);
int rdz = fwd_z + ((right_z * u_cam + up_z * v_cam) >> 10);
if (rdx == 0) rdx = 1;
if (rdy == 0) rdy = 1;
if (rdz == 0) rdz = 1;
int mx = px >> 8, my = py >> 8, mz = pz >> 8;
int adx = rdx < 0 ? -rdx : rdx, ady = rdy < 0 ? -rdy : rdy, adz = rdz < 0 ? -rdz : rdz;
int ddx = 65536 / (adx > 0 ? adx : 1);
int ddy = 65536 / (ady > 0 ? ady : 1);
int ddz = 65536 / (adz > 0 ? adz : 1);
int sx = (rdx < 0) ? -1 : 1, sy_s = (rdy < 0) ? -1 : 1, sz = (rdz < 0) ? -1 : 1;
int sdx = (rdx < 0) ? (((px - (mx << 8)) * ddx) >> 8) : (((((mx + 1) << 8) - px) * ddx) >> 8);
int sdy = (rdy < 0) ? (((py - (my << 8)) * ddy) >> 8) : (((((my + 1) << 8) - py) * ddy) >> 8);
int sdz = (rdz < 0) ? (((pz - (mz << 8)) * ddz) >> 8) : (((((mz + 1) << 8) - pz) * ddz) >> 8);
int hit = 0, side = 0, hit_peer = 0;
for (int st = 0; st < max_st; st++) {
if (sdx < sdy && sdx < sdz) { sdx += ddx; mx += sx; side = 0; }
else if (sdy < sdz)         { sdy += ddy; my += sy_s; side = 1; }
else                        { sdz += ddz; mz += sz; side = 2; }
if (mx < 0 || mx >= MC_WX || my < 0 || my >= MC_WY || mz < 0 || mz >= MC_WZ) break;
if (mc_peer_active && mx == p2_gx && mz == p2_gz && (my == p2_gy_foot || my == p2_gy_head)) {
hit = 11; hit_peer = (my == p2_gy_head) ? 2 : 1; break;
}
unsigned char b = mc_world[mx][my][mz];
if (b > 0) { hit = b; break; }
}
unsigned int col = sky_col;
if (hit == 11) {
col = (hit_peer == 2) ? 0x00FFCC99 : 0x0000AAFF; // Glowa + Niebieska koszulka Steve'a!
} else if (hit > 0 && hit <= 10) {
int dist = (side == 0) ? (sdx - ddx) : ((side == 1) ? (sdy - ddy) : (sdz - ddz));
if (dist < 16) dist = 16;
if (rx == rx_cnt / 2 && ry == ry_cnt / 2 && dist < 1400) {
mc_hit_valid = 1;
mc_hit_bx = mx; mc_hit_by = my; mc_hit_bz = mz;
mc_place_bx = mx - (side == 0 ? sx : 0);
mc_place_by = my - (side == 1 ? sy_s : 0);
mc_place_bz = mz - (side == 2 ? sz : 0);
}
int hx = (px + ((rdx * dist) >> 8)) & 255;
int hy = (py + ((rdy * dist) >> 8)) & 255;
int hz = (pz + ((rdz * dist) >> 8)) & 255;
int tx = (side == 0) ? (hz >> 4) : (hx >> 4);
int ty = (side == 1) ? (hz >> 4) : (15 - (hy >> 4));
if (side == 1) col = mc_tex[hit][tx & 15][ty & 15];
else if (side == 0) col = mc_tex_side[hit][tx & 15][ty & 15];
else col = mc_tex_dark[hit][tx & 15][ty & 15];
if (use_fog && dist > 3600) col = (col >> 1) & 0x007F7F7F;
if (mc_hit_valid && mx == mc_hit_bx && my == mc_hit_by && mz == mc_hit_bz) {
if (tx == 0 || tx == 15 || ty == 0 || ty == 15) col = 0x00FFFF00;
}
}
uint64_t c64 = ((uint64_t)col << 32) | col;
unsigned int base_idx = (unsigned int)(ry * sc) * MC_VIEW_W + (unsigned int)(rx * sc);
int pairs = sc >> 1;
for (int dy = 0; dy < sc; dy++) {
uint64_t* dst64 = (uint64_t*)(mc_backbuf + base_idx + (unsigned int)dy * MC_VIEW_W);
for (int p = 0; p < pairs; p++) dst64[p] = c64;
}
}
}
}
static int mc_can_stand(int nx, int ny, int nz)
{
int rad = 68;
int x0 = (nx - rad) >> 8, x1 = (nx + rad) >> 8;
int z0 = (nz - rad) >> 8, z1 = (nz + rad) >> 8;
int y0 = (ny - 380) >> 8, y1 = (ny + 40) >> 8;
for (int x = x0; x <= x1; x++)
for (int y = y0; y <= y1; y++)
for (int z = z0; z <= z1; z++) {
if (x < 0 || x >= MC_WX || z < 0 || z >= MC_WZ) return 0;
if (y < 0) return 0;
if (y < MC_WY && mc_world[x][y][z] != 0 && mc_world[x][y][z] != 8) return 0;
}
return 1;
}
void lotos_minecraft_game(void)
{
if (!framebuffer) return;
mc_init_engine();
int seed = 1, survival_mode = 1, mp_mode = 0;
uint8_t peer_ip[4] = {10, 0, 2, 2};
uint16_t peer_port = MC_NET_PORT;
static char ip_input[20] = "10.0.2.2";
mc_peer_active = 0;
while (1) {
tex2d_cls(0x00122814);
char sb[12]; mc_num_str(seed, sb);
const char* labels[7] = {
"1. GRA JEDNOOSOBOWA (START SWIATA)",
"2. TRYB GRY (Survival / Creative):",
"3. MULTIPLAYER LAN/WAN: HOST (UDP 7778)",
"4. MULTIPLAYER: PRZEGLADARKA LOBBY",
"5. WCZYTAJ SWIAT Z DYSKU (.MCW)",
"6. USTAWIENIA GRAFIKI (Suwaki Lewo/Prawo)",
"7. WYJSCIE DO KONSOLI"
};
const char* vals[7] = {
"[ENTER]",
survival_mode ? "SURVIVAL (HP + ZBIERANIE BLOKOW)" : "CREATIVE (NIESKONCZONE BLOKI)",
"[ENTER]",
"[ENTER]",
"[ENTER]",
mc_res_lbl[mc_res_idx],
"[ESC]"
};
int sel = 0;
int act = tex_window_dialog("LOTOS MINECRAFT 3D - SURVIVAL & MULTIPLAYER UDP", labels, vals, 7, &sel);
if (act == -1 || (sel == 6 && act == 1)) { sh_render_screen(1); return; }
if (sel == 1 && (act == 1 || act == 2 || act == -2)) { survival_mode = !survival_mode; continue; }
if (sel == 5 && (act == 1 || act == 2 || act == -2)) { mc_gfx_options_ui(); continue; }
if (sel == 0 && act == 1) { mc_generate_world(seed); mp_mode = 0; break; }
if (sel == 4 && act == 1) {
static char fn[16] = "SWIAT1.MCW";
if (fs_file_dialog(0, "WCZYTAJ SWIAT MINECRAFT (.MCW)", fn) && mc_load_world(fn)) { mp_mode = 0; break; }
}
if ((sel == 2 || sel == 3) && act == 1) {
if (!net_lan_init() || !net_link_up()) {
tex2d_rect(262, 330, 500, 80, 0x00880000);
draw_string(285, 360, "BLAD: Brak karty sieciowej lub kabla LAN!", 0x00FFFF00);
while (sh_get_char() == 0);
continue;
}
if (sel == 2) { mc_generate_world(seed); mp_mode = 1; break; }
if (sel == 3 && mc_lobby_browser_ui(ip_input, peer_ip)) { mp_mode = 2; break; }
}
}
int px = 16 * 256 + 128, pz = 16 * 256 + 128, py = 12 * 256;
if (mp_mode == 1) { px = 10 * 256 + 128; pz = 10 * 256 + 128; }
if (mp_mode == 2) { px = 22 * 256 + 128; pz = 22 * 256 + 128; }
// Synchronizacja poczatkowa swiata 32x16x32 (16384 bajty = 16 pakietow po 1024B) w trybie Multiplayer
if (mp_mode > 0) {
char my_ip_txt[20]; net_format_ip(net_my_ip, my_ip_txt);
tex2d_cls(0x000A1410);
tex2d_rect(180, 220, 664, 210, 0x0014281C);
draw_string(205, 250, "MINECRAFT MULTIPLAYER LOBBY | IP:", 0x0000FFFF);
draw_string(495, 250, my_ip_txt, 0x0000FF00);
draw_string(205, 295, mp_mode == 1 ? "HOST: Oczekiwanie na drugiego gracza..." : "KLIENT: Pobieranie swiata od Hosta...", 0x00FFFF00);
draw_string(205, 355, "[ESC] Anuluj", 0x00FF6666);
MCNetPkt hello = {{'M','C','M','P'}, (uint8_t)(mp_mode == 1 ? 11 : 10), (int16_t)px, (int16_t)py, (int16_t)pz, 0, 0,0,0,0, {0}};
int connected = 0, attempts = 0;
while (!connected) {
if (sh_get_char() == 27) { sh_render_screen(1); return; }
if (mp_mode == 1) {
uint8_t bcast_l[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
MCLobbyBeacon bcn = {{'M','C','B','L'}, "LOTOS_MC_HOST", (uint8_t)survival_mode, {net_public_ip[0],net_public_ip[1],net_public_ip[2],net_public_ip[3]}, {net_my_ip[0],net_my_ip[1],net_my_ip[2],net_my_ip[3]}};
net_send_raw_eth(bcast_l, 0x88CA, &bcn, sizeof(bcn));
uint8_t bcast_ip4[4] = {255,255,255,255};
udp_send(MC_NET_PORT, bcast_ip4, MC_NET_PORT, &bcn, sizeof(bcn));
uint8_t sip[4]; uint16_t sport = 0; MCNetPkt rx;
if (mc_net_recv(sip, &sport, &rx)) {
for (int i = 0; i < 4; i++) peer_ip[i] = sip[i];
peer_port = sport;
mc_peer_active = 1; mc_peer_x = rx.px; mc_peer_y = rx.py; mc_peer_z = rx.pz;
mc_net_send(peer_ip, peer_port, &hello);
uint8_t* wflat = (uint8_t*)mc_world;
uint8_t wpkt[1027];
for (int rep = 0; rep < 2; rep++) {
for (int p = 0; p < 16; p++) {
wpkt[0] = (uint8_t)p; wpkt[1] = (uint8_t)survival_mode; wpkt[2] = 0;
for (int b = 0; b < 1024; b++) wpkt[3 + b] = wflat[p * 1024 + b];
net_send_raw_eth(bcast_l, 0x88C7, wpkt, 1027);
udp_send(MC_NET_PORT, peer_ip, peer_port, wpkt, 1027);
kernel_delay_ms(4);
}
}
connected = 1;
}
} else {
mc_net_send(peer_ip, peer_port, &hello);
uint8_t sip[4]; uint16_t sport = 0; MCNetPkt rx;
if (mc_net_recv(sip, &sport, &rx)) {
mc_peer_active = 1; mc_peer_x = rx.px; mc_peer_y = rx.py; mc_peer_z = rx.pz;
uint16_t got_mask = 0;
uint8_t* wflat = (uint8_t*)mc_world;
for (int mw = 0; mw < 80 && got_mask != 0xFFFF; mw++) {
uint8_t mmac[6]; uint16_t met = 0; static uint8_t mraw[1520];
uint16_t mlen = net_recv_raw_eth(mmac, &met, mraw, 1500);
if (met == ETH_TYPE_IPV4 && mlen >= 28 + 1027 && mraw[9] == IP_PROTO_UDP) {
mlen -= 28; for (int k = 0; k < mlen; k++) mraw[k] = mraw[28 + k]; met = 0x88C7;
}
if (mlen >= 1027 && met == 0x88C7 && mraw[0] < 16) {
int p = mraw[0];
survival_mode = mraw[1] ? 1 : 0;
for (int b = 0; b < 1024; b++) wflat[p * 1024 + b] = mraw[3 + b];
got_mask |= (uint16_t)(1U << p);
}
kernel_delay_ms(4);
}
connected = 1;
} else if (++attempts >= 60) { sh_render_screen(1); return; }
}
kernel_delay_ms(40);
}
while (sh_get_char() != 0);
}
int vy = 0, on_ground = 0, yaw = 0, pitch = -10, fall_top_y = py;
int hp = 20, hunger = 20, hunger_tick = 0, lava_cd = 0;
int hotbar[9] = {1, 2, 3, 4, 5, 6, 7, 9, 10};
int inv_cnt[11] = {0, 4, 4, 0, 4, 0, 0, 4, 0, 0, 0}; // W Survival zaczynasz z kilkoma blokami startowymi
int slot = 0;
const char* bnames[11] = {"POWIETRZE","TRAWA","ZIEMIA","KAMIEN","DREWNO","LISCIE","CEGLA","DESKI","WODA","DIAMENT","LAWA"};
const unsigned int bcols[11] = {0,0x0033AA22,0x006B4423,0x00787C84,0x005C3A1C,0x001E7A1E,0x00AA3322,0x00A87438,0x001866CC,0x0000FFFF,0x00EE3300};
for (int i = 0; i < 128; i++) sh_key_down[i] = 0;
pt_mouse_enable();
int prev_lmb = 0, prev_rmb = 0, prev_mx = 512, prev_my = 384;
int dirty = 1, hud_dirty = 1, net_cd = 0;
const char* status = "[WASD] [SPACJA] Skok [LPM/Z] Kop [PPM/X] Buduj [O] Opcje GFX [M] Tryb [T] Czat [F2] Zapis";
while (1) {
int dig_req = 0, build_req = 0, open_opts = 0, open_chat = 0;
if (pt_mouse_poll()) {
int dx = pt_mx - prev_mx, dy = pt_my - prev_my;
if (dx != 0 || dy != 0) {
yaw = (yaw + dx + 3600) % 360;
pitch -= dy;
if (pitch > 65) pitch = 65;
if (pitch < -65) pitch = -65;
dirty = 1;
}
if (pt_mx < 150 || pt_mx > 870 || pt_my < 150 || pt_my > 600) { pt_mx = 512; pt_my = 384; }
prev_mx = pt_mx; prev_my = pt_my;
if ((pt_mbtn & 1) && !prev_lmb) dig_req = 1;
if ((pt_mbtn & 2) && !prev_rmb) build_req = 1;
prev_lmb = (pt_mbtn & 1); prev_rmb = (pt_mbtn & 2);
}
char k = 0;
while ((k = sh_get_char()) != 0) {
if (k == 27) { pt_mouse_disable(); sh_render_screen(1); return; }
if (k >= '1' && k <= '9') { slot = k - '1'; hud_dirty = 1; }
if (k == 'z' || k == 'Z') dig_req = 1;
if (k == 'x' || k == 'X') build_req = 1;
if (k == 'o' || k == 'O') open_opts = 1;
if (k == 't' || k == 'T') open_chat = 1;
if ((k == 'm' || k == 'M') && mp_mode == 0) {
survival_mode = !survival_mode;
status = survival_mode ? "Tryb: SURVIVAL (HP + Zbieranie blokow)" : "Tryb: CREATIVE (Nieskonczone bloki)";
hud_dirty = 1;
}
if ((k == 'g' || k == 'G') && survival_mode && hunger < 20 && inv_cnt[5] > 0) {
inv_cnt[5]--; hunger += 4; if (hunger > 20) hunger = 20;
status = "Zjedzono jablko z lisci (+4 Glodu)!"; hud_dirty = 1;
}
if ((k == 'n' || k == 'N') && mp_mode == 0) {
seed++; mc_generate_world(seed); px = 16 * 256 + 128; pz = 16 * 256 + 128; py = 12*256; dirty = 1;
}
if (k == 0x16) {
pt_mouse_disable();
static char fn[16] = "SWIAT1.MCW";
if (fs_file_dialog(1, "ZAPISZ SWIAT MINECRAFT (.MCW)", fn))
status = mc_save_world(fn) ? "SUKCES! Zapisano swiat na dysku FAT32!" : "BLAD zapisu!";
pt_mouse_enable(); dirty = 1; hud_dirty = 1;
} else if (k == 0x17 && mp_mode == 0) {
pt_mouse_disable();
static char fn[16] = "SWIAT1.MCW";
if (fs_file_dialog(0, "WCZYTAJ SWIAT MINECRAFT (.MCW)", fn) && mc_load_world(fn))
status = "SUKCES! Wczytano swiat z dysku!";
pt_mouse_enable(); dirty = 1; hud_dirty = 1;
}
}
if (open_opts) {
pt_mouse_disable();
mc_gfx_options_ui();
pt_mouse_enable();
dirty = 1; hud_dirty = 1;
}
if (open_chat) {
char cbuf[42] = ""; int clen = 0;
for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
while (1) {
tex2d_rect(20, 626, 620, 34, 0x000A1428);
tex2d_rect(20, 626, 620, 2, 0x0000FFFF);
draw_string(30, 636, "CZAT MC [ENTER=Wyslij, ESC=Anuluj]:", 0x00FFFF00);
draw_string(325, 636, cbuf, 0x0000FF00);
char ck = 0; while ((ck = sh_get_char()) == 0) kernel_delay_ms(8);
if (ck == 27) break;
if ((ck == 10 || ck == 13) && clen > 0) {
mc_chat_push("[JA]: ", cbuf);
if (mp_mode > 0) {
MCNetPkt cpkt = {{'M','C','M','P'}, 3, 0,0,0, 0, 0,0,0,0, {0}};
for (int ci = 0; ci < clen && ci < 43; ci++) cpkt.chat_txt[ci] = cbuf[ci];
mc_net_send(peer_ip, peer_port, &cpkt);
}
break;
}
if (ck == 8 && clen > 0) cbuf[--clen] = 0;
else if (ck >= 32 && ck <= 126 && clen < 40) { cbuf[clen++] = ck; cbuf[clen] = 0; }
}
for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
dirty = 1;
}
// Obrot klawiatura
if (sh_key_down[0x10] || sh_key_down[0x4B]) { yaw = (yaw + 355) % 360; dirty = 1; }
if (sh_key_down[0x12] || sh_key_down[0x4D]) { yaw = (yaw + 5) % 360; dirty = 1; }
if (sh_key_down[0x13]) { pitch += 3; if (pitch > 65) pitch = 65; dirty = 1; }
if (sh_key_down[0x21]) { pitch -= 3; if (pitch < -65) pitch = -65; dirty = 1; }
// Ruch WASD
int spd = sh_shift_down ? 56 : 36;
int vx = 0, vz = 0;
if (sh_key_down[0x11] || sh_key_down[0x48]) { vx += (mc_cos[yaw] * spd) >> 10; vz += (mc_sin[yaw] * spd) >> 10; }
if (sh_key_down[0x1F] || sh_key_down[0x50]) { vx -= (mc_cos[yaw] * spd) >> 10; vz -= (mc_sin[yaw] * spd) >> 10; }
if (sh_key_down[0x1E]) { int la = (yaw + 270) % 360; vx += (mc_cos[la] * spd) >> 10; vz += (mc_sin[la] * spd) >> 10; }
if (sh_key_down[0x20]) { int ra = (yaw + 90) % 360;  vx += (mc_cos[ra] * spd) >> 10; vz += (mc_sin[ra] * spd) >> 10; }
if (vx != 0 && mc_can_stand(px + vx, py, pz)) { px += vx; dirty = 1; }
if (vz != 0 && mc_can_stand(px, py, pz + vz)) { pz += vz; dirty = 1; }
// Skok + Grawitacja + Obrazenia od upadku (Survival)
if (sh_key_down[0x39] && on_ground) { vy = 76; on_ground = 0; fall_top_y = py; }
vy -= 6;
if (vy < -90) vy = -90;
if (mc_can_stand(px, py + vy, pz)) {
if (vy > 0 && py + vy > fall_top_y) fall_top_y = py + vy;
py += vy;
on_ground = 0;
if (vy != 0) dirty = 1;
} else {
if (vy < 0) {
if (!on_ground && survival_mode) {
int fall_blocks = (fall_top_y - py) >> 8;
if (fall_blocks > 3) {
hp -= (fall_blocks - 3) * 2;
status = "AUĆ! Obrazenia od upadku!";
hud_dirty = 1;
}
}
on_ground = 1;
fall_top_y = py;
}
vy = 0;
}
// Mechanika Survival: Lawa, Glod i Regeneracja HP
if (survival_mode) {
int fx = px >> 8, fy = (py - 390) >> 8, fz = pz >> 8;
if (fx >= 0 && fx < MC_WX && fy >= 0 && fy < MC_WY && fz >= 0 && fz < MC_WZ && mc_world[fx][fy][fz] == 10) {
if (++lava_cd >= 15) { hp -= 3; lava_cd = 0; status = "PALISZ SIE W LAWIE!"; hud_dirty = 1; }
}
if (++hunger_tick >= 450) {
hunger_tick = 0;
if (hunger > 0) hunger--;
else hp--;
if (hunger >= 18 && hp < 20) hp++;
hud_dirty = 1;
}
if (hp <= 0 || py < 300) {
hp = 20; hunger = 20; px = 16 * 256 + 128; pz = 16 * 256 + 128; py = 12 * 256; vy = 0; fall_top_y = py;
status = "ZGINALES! Odrodzenie na spawnie [G = Zjedz liscie/jablko]";
dirty = 1; hud_dirty = 1;
}
} else if (py < 300) {
py = 12 * 256; vy = 0; dirty = 1;
}
// Kopanie blokow (+ zbieranie do plecaka w trybie Survival + synchronizacja Multiplayer)
if (dig_req && mc_hit_valid && mc_hit_by > 0) {
unsigned char dug = mc_world[mc_hit_bx][mc_hit_by][mc_hit_bz];
if (dug >= 1 && dug <= 10) {
mc_world[mc_hit_bx][mc_hit_by][mc_hit_bz] = 0;
if (survival_mode && inv_cnt[dug] < 99) inv_cnt[dug]++;
if (mp_mode > 0) {
MCNetPkt bpkt = {{'M','C','M','P'}, 2, (int16_t)px,(int16_t)py,(int16_t)pz, (int16_t)yaw, (uint8_t)mc_hit_bx,(uint8_t)mc_hit_by,(uint8_t)mc_hit_bz,0, {0}};
mc_net_send(peer_ip, peer_port, &bpkt); mc_net_send(peer_ip, peer_port, &bpkt);
}
dirty = 1; hud_dirty = 1;
}
}
// Budowanie blokow (+ zuzywanie ze slotu w trybie Survival + synchronizacja Multiplayer)
if (build_req && mc_hit_valid) {
int btype = hotbar[slot];
if (!survival_mode || inv_cnt[btype] > 0) {
if (mc_place_bx >= 0 && mc_place_bx < MC_WX && mc_place_by >= 0 && mc_place_by < MC_WY && mc_place_bz >= 0 && mc_place_bz < MC_WZ) {
if (mc_world[mc_place_bx][mc_place_by][mc_place_bz] == 0) {
mc_world[mc_place_bx][mc_place_by][mc_place_bz] = (unsigned char)btype;
if (!mc_can_stand(px, py, pz)) {
mc_world[mc_place_bx][mc_place_by][mc_place_bz] = 0;
} else {
if (survival_mode) inv_cnt[btype]--;
if (mp_mode > 0) {
MCNetPkt bpkt = {{'M','C','M','P'}, 2, (int16_t)px,(int16_t)py,(int16_t)pz, (int16_t)yaw, (uint8_t)mc_place_bx,(uint8_t)mc_place_by,(uint8_t)mc_place_bz,(uint8_t)btype, {0}};
mc_net_send(peer_ip, peer_port, &bpkt); mc_net_send(peer_ip, peer_port, &bpkt);
}
dirty = 1; hud_dirty = 1;
}
}
}
} else {
status = "Brak tego bloku w ekwipunku! Wykop go najpierw (LPM)!";
hud_dirty = 1;
}
}
// Synchronizacja Multiplayer (pozycja gracza + odbieranie zmian blokow i czatu)
if (mp_mode > 0) {
if (++net_cd >= 2) {
net_cd = 0;
MCNetPkt ppkt = {{'M','C','M','P'}, 1, (int16_t)px, (int16_t)py, (int16_t)pz, (int16_t)yaw, 0,0,0,0, {0}};
mc_net_send(peer_ip, peer_port, &ppkt);
}
uint8_t sip[4]; uint16_t sport = 0; MCNetPkt rx;
for (int u = 0; u < 6 && mc_net_recv(sip, &sport, &rx); u++) {
if (rx.pkt_type == 1) {
if (mc_peer_x != rx.px || mc_peer_y != rx.py || mc_peer_z != rx.pz) dirty = 1;
mc_peer_active = 1; mc_peer_x = rx.px; mc_peer_y = rx.py; mc_peer_z = rx.pz;
} else if (rx.pkt_type == 2) {
if (rx.bx < MC_WX && rx.by < MC_WY && rx.bz < MC_WZ && rx.bval <= 10) {
mc_world[rx.bx][rx.by][rx.bz] = rx.bval;
dirty = 1;
}
} else if (rx.pkt_type == 3) {
mc_chat_push("[GRACZ 2]: ", rx.chat_txt);
dirty = 1;
}
}
}
if (dirty) {
mc_render_3d(px, py, pz, yaw, pitch);
for (int y = 0; y < MC_VIEW_H; y++) {
unsigned int* dst = (unsigned int*)((unsigned char*)framebuffer + (unsigned int)y * framebuffer_pitch);
const unsigned int* src = mc_backbuf + (unsigned int)y * MC_VIEW_W;
int cnt = MC_VIEW_W;
__asm__ volatile ("rep movsl" : "+D"(dst), "+S"(src), "+c"(cnt) : : "memory");
}
tex2d_rect(504, 335, 16, 2, 0x00FFFFFF);
tex2d_rect(511, 328, 2, 16, 0x00FFFFFF);
if (mc_chat_timer > 0) {
mc_chat_timer--;
for (int cl = 0; cl < 3; cl++) {
if (mc_chat_log[cl][0]) {
tex2d_rect(18, 550 + cl * 20, 460, 17, 0x000A1420);
draw_string(24, 552 + cl * 20, mc_chat_log[cl], 0x00FFFF00);
}
}
}
dirty = 0;
hud_dirty = 1;
}
if (hud_dirty) {
hud_dirty = 0;
tex2d_rect(0, 672, 1024, 96, 0x00141822);
tex2d_rect(0, 672, 1024, 3, survival_mode ? 0x00EE4422 : 0x0033AA22);
for (int i = 0; i < 9; i++) {
int sx = 220 + i * 72;
int b_id = hotbar[i];
tex2d_rect(sx, 682, 64, 48, (i == slot) ? 0x00FFFF00 : 0x002A3040);
tex2d_rect(sx + 4, 686, 56, 40, bcols[b_id]);
char nb[8]; nb[0] = (char)('1' + i); nb[1] = 0;
draw_string(sx + 6, 688, nb, 0x00FFFFFF);
if (survival_mode) {
char cb[8]; mc_num_str(inv_cnt[b_id], cb);
draw_string(sx + 34, 708, cb, inv_cnt[b_id] > 0 ? 0x00FFFF00 : 0x00FF4444);
}
}
char bx_s[8], by_s[8], bz_s[8], hp_s[8], hu_s[8];
mc_num_str(px >> 8, bx_s); mc_num_str(py >> 8, by_s); mc_num_str(pz >> 8, bz_s);
draw_string(14, 682, "XYZ:", 0x0000FFFF);
draw_string(52, 682, bx_s, 0x0000FF00);
draw_string(84, 682, by_s, 0x0000FF00);
draw_string(116, 682, bz_s, 0x0000FF00);
if (survival_mode) {
mc_num_str(hp, hp_s); mc_num_str(hunger, hu_s);
draw_string(14, 702, "HP:", 0x00FF4444); draw_string(44, 702, hp_s, 0x00FF6666);
draw_string(84, 702, "GLOD:", 0x00FFAA00); draw_string(130, 702, hu_s, 0x00FFFF00);
} else {
draw_string(14, 702, "TRYB: CREATIVE", 0x0000FF88);
}
draw_string(14, 720, "BLOK:", 0x00FFFF00);
draw_string(60, 720, bnames[hotbar[slot]], 0x00FFFFFF);
draw_string(14, 744, status, 0x00CCCCCC);
}
kernel_delay_ms(14);
}
}
#endif
