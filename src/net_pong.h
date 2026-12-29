#ifndef NET_PONG_H
#define NET_PONG_H

#include "tex2d_engine.h"
#include "net_lan.h"

void kernel_delay_ms(unsigned int ms);

typedef struct {
    int16_t p1_y;
    int16_t p2_y;
    int16_t ball_x;
    int16_t ball_y;
    int16_t score1;
    int16_t score2;
    uint8_t event_flags;
} __attribute__((packed)) PongNetPacket;

static void np_num_str(int val, char* out)
{
    int l = 0;
    if (val < 0) val = 0;
    if (val == 0) out[l++] = '0';
    else while (val > 0 && l < 10) { out[l++] = '0' + (val % 10); val /= 10; }
    for (int i = 0; i < l / 2; i++) { char t = out[i]; out[i] = out[l - 1 - i]; out[l - 1 - i] = t; }
    out[l] = 0;
}

static void np_draw_center_net_slice(int y0, int y1)
{
    if (y0 < 56) y0 = 56;
    if (y1 > 756) y1 = 756;
    for (int y = y0; y <= y1; y++)
    {
        if (((y - 56) & 31) < 16)
            tex2d_rect(510, y, 4, 1, 0x00334466);
    }
}

static void np_draw_scores(int s1, int s2, int mode)
{
    tex2d_rect(0, 0, 1024, 48, 0x000C162C);
    char b1[12], b2[12];
    np_num_str(s1, b1);
    np_num_str(s2, b2);

    draw_string(24, 16, mode >= 2 ? "GRACZ 1 (HOST):" : "GRACZ 1:", 0x0000FFFF);
    draw_string(165, 16, b1, 0x00FFFF00);

    draw_string(390, 16, mode == 0 ? "[1P VS CPU]" : (mode == 1 ? "[2P LOKALNIE]" : "[GRA SIECIOWA LAN]"), 0x0000FF00);

    draw_string(740, 16, mode == 0 ? "BOT CPU:" : (mode >= 2 ? "GRACZ 2 (LAN):" : "GRACZ 2:"), 0x00FF6666);
    draw_string(880, 16, b2, 0x00FFFF00);
}

void net_pong_game(void)
{
    int mode = 0;
    int cpu_lvl = 1;
    const char* m_lbl[4] = {
        "1. 1 GRACZ VS BOT CPU",
        "2. 2 GRACZY PRZY JEDNYM PC",
        "3. GRA PRZEZ KABEL LAN (HOST - LEWY)",
        "4. GRA PRZEZ KABEL LAN (KLIENT - PRAWY)"
    };
    const char* c_lbl[3] = {"LATWY", "SREDNI", "TRUDNY"};

    tex2d_cls(0x00081020);
    while (1)
    {
        const char* labels[4] = {"Tryb gry:", "Poziom CPU:", "Test portu LAN plyty glownej", ">>> START MECZU <<<"};
        const char* vals[4]   = {m_lbl[mode], c_lbl[cpu_lvl], "[ENTER]", "[ENTER]"};
        int sel = 0;
        int act = tex_window_dialog("LOTOS PONG ULTRA (60 FPS ZERO MIGOTANIA + KABEL LAN)", labels, vals, 4, &sel);
        if (act == -1) { sh_render_screen(1); return; }
        if (sel == 0 && (act == 1 || act == 2 || act == -2)) { mode = (mode + (act == -2 ? 3 : 1)) % 4; }
        else if (sel == 1 && (act == 1 || act == 2 || act == -2)) { cpu_lvl = (cpu_lvl + (act == -2 ? 2 : 1)) % 3; }
        else if (sel == 2 && act == 1)
        {
            tex2d_rect(262, 540, 500, 70, 0x00102038);
            if (net_lan_init())
                draw_string(285, 565, net_link_up() ? "PORT LAN OK | KABEL SIECIOWY PODLACZONY!" : "PORT LAN OK | PODLACZ KABEL DO PLYTY GLOWNEJ!", 0x0000FF00);
            else
                draw_string(285, 565, "NIE WYKRYTO PORTU LAN (SPRAWDZ BIOS)!", 0x00FF4444);
        }
        else if (sel == 3 && act == 1) break;
    }

    if (mode >= 2 && !net_lan_init())
    {
        tex2d_cls(0x00100808);
        draw_string(260, 350, "BLAD: Nie wykryto wbudowanego portu sieciowego LAN!", 0x00FF4444);
        draw_string(330, 390, "Nacisnij dowolny klawisz...", 0x00FFFFFF);
        while (sh_get_char() == 0);
        sh_render_screen(1);
        return;
    }

    const unsigned int bg_col = 0x00060B16;
    tex2d_cls(bg_col);
    tex2d_rect(0, 48, 1024, 6, 0x002255AA);
    tex2d_rect(0, 762, 1024, 6, 0x002255AA);
    np_draw_center_net_slice(56, 756);

    int p1_y = 350, p2_y = 350;
    const int pad_w = 14, pad_h = 96;
    const int p1_x = 28, p2_x = 1024 - 28 - pad_w;

    int bx = 506, by = 400;
    int bvx = 7, bvy = 4;
    const int bsz = 12;
    int s1 = 0, s2 = 0;

    np_draw_scores(s1, s2, mode);
    tex2d_rect(p1_x, p1_y, pad_w, pad_h, 0x0000FFFF);
    tex2d_rect(p2_x, p2_y, pad_w, pad_h, 0x00FF4444);
    tex2d_rect(bx, by, bsz, bsz, 0x00FFFF00);

    if (mode == 2 || mode == 3)
    {
        draw_string(290, 380, mode == 2 ? "HOST: Czekam na polaczenie po kablu LAN... [ESC=Anuluj]" : "KLIENT: Lacze przez port LAN plyty glownej... [ESC=Anuluj]", 0x00FFFF00);
        PongNetPacket sync_pkt = {0};
        while (1)
        {
            if (sh_get_char() == 27) { sh_render_screen(1); return; }
            if (mode == 2)
            {
                uint8_t pt = 0; uint16_t pl = 0;
                if (net_recv_packet(&pt, (uint8_t*)&sync_pkt, sizeof(sync_pkt), &pl) && pt == 0x50)
                {
                    net_send_packet(0x50, &sync_pkt, sizeof(sync_pkt));
                    break;
                }
            }
            else
            {
                net_send_packet(0x50, &sync_pkt, sizeof(sync_pkt));
                uint8_t pt = 0; uint16_t pl = 0;
                if (net_recv_packet(&pt, (uint8_t*)&sync_pkt, sizeof(sync_pkt), &pl) && pt == 0x50)
                    break;
            }
            kernel_delay_ms(25);
        }
        tex2d_rect(280, 370, 480, 30, bg_col);
        np_draw_center_net_slice(370, 405);
    }

    int net_tick = 0;
    while (s1 < 11 && s2 < 11)
    {
        int old_p1_y = p1_y;
        int old_p2_y = p2_y;
        int old_bx = bx;
        int old_by = by;
        int score_changed = 0;

        char k = sh_get_char();
        if (k == 27) { sh_render_screen(1); return; }

        if (mode == 0 || mode == 1 || mode == 2)
        {
            if ((k == 'w' || k == 'W' || (mode != 1 && k == 0x11)) && p1_y > 58) p1_y -= 18;
            if ((k == 's' || k == 'S' || (mode != 1 && k == 0x12)) && p1_y + pad_h < 758) p1_y += 18;
            if (p1_y < 58) p1_y = 58;
            if (p1_y + pad_h > 758) p1_y = 758 - pad_h;
        }
        if (mode == 1)
        {
            if (k == 0x11 && p2_y > 58) p2_y -= 18;
            if (k == 0x12 && p2_y + pad_h < 758) p2_y += 18;
        }
        else if (mode == 3)
        {
            if ((k == 'w' || k == 'W' || k == 0x11) && p2_y > 58) p2_y -= 18;
            if ((k == 's' || k == 'S' || k == 0x12) && p2_y + pad_h < 758) p2_y += 18;
            if (p2_y < 58) p2_y = 58;
            if (p2_y + pad_h > 758) p2_y = 758 - pad_h;
        }

        if (mode == 0)
        {
            int ai_spd = (cpu_lvl == 0) ? 4 : (cpu_lvl == 1 ? 6 : 9);
            int target_y = by + bsz / 2 - pad_h / 2;
            if (bvx > 0)
            {
                if (p2_y + 8 < target_y) p2_y += ai_spd;
                else if (p2_y - 8 > target_y) p2_y -= ai_spd;
            }
            if (p2_y < 58) p2_y = 58;
            if (p2_y + pad_h > 758) p2_y = 758 - pad_h;
        }

        if (mode != 3)
        {
            bx += bvx;
            by += bvy;

            if (by <= 56) { by = 56; bvy = -bvy; }
            if (by + bsz >= 760) { by = 760 - bsz; bvy = -bvy; }

            if (bvx < 0 && bx <= p1_x + pad_w && bx + bsz >= p1_x &&
                by + bsz >= p1_y && by <= p1_y + pad_h)
            {
                bx = p1_x + pad_w;
                bvx = -bvx;
                if (bvx < 14) bvx++;
                int hit_off = (by + bsz / 2) - (p1_y + pad_h / 2);
                bvy = hit_off / 8;
                if (bvy == 0) bvy = (hit_off >= 0) ? 2 : -2;
            }

            if (bvx > 0 && bx + bsz >= p2_x && bx <= p2_x + pad_w &&
                by + bsz >= p2_y && by <= p2_y + pad_h)
            {
                bx = p2_x - bsz;
                bvx = -bvx;
                if (bvx > -14) bvx--;
                int hit_off = (by + bsz / 2) - (p2_y + pad_h / 2);
                bvy = hit_off / 8;
                if (bvy == 0) bvy = (hit_off >= 0) ? 2 : -2;
            }

            if (bx < 0)
            {
                s2++; score_changed = 1;
                bx = 506; by = 400; bvx = 7; bvy = 3;
            }
            else if (bx > 1024)
            {
                s1++; score_changed = 1;
                bx = 506; by = 400; bvx = -7; bvy = -3;
            }

            if (mode == 2)
            {
                PongNetPacket rxp;
                uint8_t pt = 0; uint16_t pl = 0;
                while (net_recv_packet(&pt, (uint8_t*)&rxp, sizeof(rxp), &pl))
                {
                    if (pt == 0x50 && pl >= sizeof(PongNetPacket))
                        p2_y = rxp.p2_y;
                }
                if ((net_tick++ & 1) == 0)
                {
                    PongNetPacket txp = {(int16_t)p1_y, (int16_t)p2_y, (int16_t)bx, (int16_t)by, (int16_t)s1, (int16_t)s2, (uint8_t)score_changed};
                    net_send_packet(0x50, &txp, sizeof(txp));
                }
            }
        }
        else
        {
            if ((net_tick++ & 1) == 0)
            {
                PongNetPacket txp = {0, (int16_t)p2_y, 0, 0, 0, 0, 0};
                net_send_packet(0x50, &txp, sizeof(txp));
            }
            PongNetPacket rxp;
            uint8_t pt = 0; uint16_t pl = 0;
            while (net_recv_packet(&pt, (uint8_t*)&rxp, sizeof(rxp), &pl))
            {
                if (pt == 0x50 && pl >= sizeof(PongNetPacket))
                {
                    p1_y = rxp.p1_y;
                    bx = rxp.ball_x;
                    by = rxp.ball_y;
                    if (s1 != rxp.score1 || s2 != rxp.score2) score_changed = 1;
                    s1 = rxp.score1;
                    s2 = rxp.score2;
                }
            }
        }

        if (old_bx != bx || old_by != by)
        {
            tex2d_rect(old_bx, old_by, bsz, bsz, bg_col);
            if (old_bx + bsz >= 508 && old_bx <= 516)
                np_draw_center_net_slice(old_by - 2, old_by + bsz + 2);
        }

        if (old_p1_y != p1_y)
        {
            if (p1_y > old_p1_y) tex2d_rect(p1_x, old_p1_y, pad_w, p1_y - old_p1_y, bg_col);
else tex2d_rect(p1_x, p1_y + pad_h, pad_w, old_p1_y - p1_y, bg_col);
tex2d_rect(p1_x, p1_y, pad_w, pad_h, 0x0000FFFF);
}
if (old_p2_y != p2_y)
{
if (p2_y > old_p2_y) tex2d_rect(p2_x, old_p2_y, pad_w, p2_y - old_p2_y, bg_col);
else tex2d_rect(p2_x, p2_y + pad_h, pad_w, old_p2_y - p2_y, bg_col);
tex2d_rect(p2_x, p2_y, pad_w, pad_h, 0x00FF4444);
}
tex2d_rect(bx, by, bsz, bsz, 0x00FFFF00);
if (score_changed) np_draw_scores(s1, s2, mode);
kernel_delay_ms(14);
}
tex2d_rect(312, 320, 400, 110, 0x00004488);
draw_string(395, 345, s1 >= 11 ? "WYGRYWA GRACZ 1!" : "WYGRYWA GRACZ 2!", 0x00FFFF00);
draw_string(360, 385, "Nacisnij dowolny klawisz...", 0x00FFFFFF);
while (sh_get_char() == 0);
sh_render_screen(1);
}
#endif
