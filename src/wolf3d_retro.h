#ifndef WOLF3D_RETRO_H
#define WOLF3D_RETRO_H

#include "wolf3d.h"

#define W3DR_RAYS   80
#define W3DR_STRIP  8
#define W3DR_VIEW_W 640
#define W3DR_VIEW_H 420
#define W3DR_OX     192
#define W3DR_OY     40

static int w3dr_zbuf[W3DR_RAYS];
static unsigned int w3dr_backbuf[W3DR_VIEW_W * W3DR_VIEW_H] __attribute__((aligned(16)));

static void w3dr_draw_frame_bg(int fullscreen_mode)
{
    if (!fullscreen_mode) {
        tex2d_cls(0x00181C28);
        tex2d_rect(0, 0, 1024, 28, 0x00003870);
        draw_string(16, 8, "WOLF3D RETRO VGA [OKNO 640x420] | [V] Duze Piksele | [1-9] Sloty [X] Plecak [Z] Wyrzuc [T] Czat", 0x00FFFF00);
        tex2d_rect(W3DR_OX - 6, W3DR_OY - 6, W3DR_VIEW_W + 12, W3DR_VIEW_H + 12, 0x00384868);
    } else {
        tex2d_rect(0, 672, 1024, 96, 0x00101828);
        tex2d_rect(0, 672, 1024, 3, 0x000055AA);
    }
}

void wolf3d_retro_game(void)
{
    if (!framebuffer) return;
    w3d_init_assets();
    int custom_loaded = 0, dm_mode = 0, arena_dim = 32, fullscreen_mode = 0;
    uint8_t peer_ip[4] = {10, 0, 2, 2};
    uint16_t peer_port = W3D_DM_PORT;
    static char ip_input[20] = "10.0.2.2";

    while (1) {
        tex2d_cls(0x00080C16);
        const char* labels[7] = {
            "1. KAMPANIA RETRO VGA (Pentium 60 FPS)",
            "2. WCZYTAJ MAPE Z DYSKU (.W3D)",
            "3. EDYTOR MAP (16x16..64x64)",
            "4. DEATHMATCH CROSS-PLAY: HOST (UDP 7777)",
            "5. DEATHMATCH CROSS-PLAY: PRZEGLADARKA LOBBY",
            "6. TRYB EKRANU (Ramka / Duze Piksele):",
            "7. WYJSCIE DO KONSOLI"
        };
        const char* vals[7] = {
            "[ENTER]", "[ENTER]", "[ENTER]", "[ENTER]", "[ENTER]",
            fullscreen_mode ? "PELNY EKRAN (DUZE PIKSELE)" : "OKNO Z RAMKA (640x420)",
            "[ESC]"
        };
        int sel = 0;
        int act = tex_window_dialog("WOLF3D RETRO EDITION (PELNA FUNKCJONALNOSC + VGA)", labels, vals, 7, &sel);
        if (act == -1 || (sel == 6 && act == 1)) { sh_render_screen(1); return; }
        if (sel == 5 && (act == 1 || act == 2 || act == -2)) { fullscreen_mode = !fullscreen_mode; continue; }
        if (sel == 0 && act == 1) { custom_loaded = 0; dm_mode = 0; break; }
        if (sel == 1 && act == 1) {
            static char fn[16] = "MAPA1.W3D";
            if (fs_file_dialog(0, "WYBIERZ MAPE (.W3D)", fn) && w3d_load_custom_map(fn)) { custom_loaded = 1; dm_mode = 0; break; }
        }
        if (sel == 2 && act == 1) {
            if (!w3d_prompt_map_size(&arena_dim)) continue;
            w3d_cur_w = arena_dim; w3d_cur_h = arena_dim; w3d_reset_doors();
            for (int x = 0; x < W3D_MAX_W; x++)
                for (int y = 0; y < W3D_MAX_H; y++)
                    w3d_map[x][y] = (x == 0 || y == 0 || x >= w3d_cur_w - 1 || y >= w3d_cur_h - 1) ? 1 : 0;
            for (int i = 0; i < W3D_MAX_ENT; i++) w3d_ents[i].active = 0;
            for (int i = 0; i < W3D_MAX_PROJ; i++) w3d_projs[i].active = 0;
            w3d_start_gx = 2; w3d_start_gy = 2;
            w3d_map_editor();
            w3d_map[w3d_start_gx][w3d_start_gy] = 0;
            custom_loaded = 1; dm_mode = 0; break;
        }
        if ((sel == 3 || sel == 4) && act == 1) {
            if (!net_lan_init() || !net_link_up()) {
                tex2d_rect(262, 330, 500, 80, 0x00880000);
                draw_string(285, 360, "BLAD: Brak karty sieciowej lub kabla LAN!", 0x00FFFF00);
                while (sh_get_char() == 0);
                continue;
            }
            if (!net_ip_configured) net_dhcp_discover();
            if (sel == 3) {
                if (!w3d_prompt_map_size(&arena_dim)) continue;
                custom_loaded = 0; dm_mode = 1; break;
            }
            if (sel == 4 && w3d_lobby_browser_ui(ip_input, peer_ip)) { dm_mode = 2; break; }
        }
    }

    int level = 1, hp = 100, armor = 0, ammo = 50, score = 0, stamina = 100;
    int gren_type = 11, cur_weapon = 1, active_slot = 0;
    w3d_inv_reset();
    int buff_speed = 0, buff_strength = 0, buff_jammer = 0, peer_jammed = 0;
    int my_frags = 0, peer_frags = 0;
    int px = (custom_loaded ? w3d_start_gx : 3) * 256 + 128;
    int py = (custom_loaded ? w3d_start_gy : 15) * 256 + 128;
    int angle = 0;

    if (dm_mode > 0) {
        w3d_build_deathmatch_arena(arena_dim);
        int far_sp = w3d_cur_w - 4;
        if (dm_mode == 1) { px = 3 * 256 + 128; py = 3 * 256 + 128; angle = 45; w3d_ents[0].x = far_sp * 256 + 128; w3d_ents[0].y = far_sp * 256 + 128; }
        else { px = far_sp * 256 + 128; py = far_sp * 256 + 128; angle = 225; w3d_ents[0].x = 3 * 256 + 128; w3d_ents[0].y = 3 * 256 + 128; }

        net_nat_open_port(W3D_DM_PORT);
        char my_ip_txt[20]; net_format_ip(net_public_ip_ok ? net_public_ip : net_my_ip, my_ip_txt);
        tex2d_cls(0x000A1020);
        tex2d_rect(190, 220, 644, 210, 0x00142038);
        draw_string(215, 250, "WOLF3D RETRO CROSS-PLAY LOBBY | IP:", 0x0000FFFF);
        draw_string(520, 250, my_ip_txt, 0x0000FF00);
        draw_string(215, 295, dm_mode == 1 ? "HOST RETRO: Oczekiwanie na gracza..." : "KLIENT RETRO: Laczenie z Hostem...", 0x00FFFF00);
        draw_string(215, 355, "[ESC] Anuluj", 0x00FF6666);

        W3DDeathmatchPkt hello = {{'W','3','D','M'}, (uint8_t)(dm_mode == 1 ? 11 : 10), (int16_t)px, (int16_t)py, (int16_t)angle, 100, 0, 0, 0, 0, 0, 0, {0}};
        int attempts = 0, connected = 0;
        while (!connected) {
            if (sh_get_char() == 27) { sh_render_screen(1); return; }
            if (dm_mode == 1) {
                W3DLobbyBeacon bcn = {{'W','3','D','L'}, "RETRO_HOST", (uint8_t)w3d_cur_w, {net_public_ip[0],net_public_ip[1],net_public_ip[2],net_public_ip[3]}, {net_my_ip[0],net_my_ip[1],net_my_ip[2],net_my_ip[3]}};
                uint8_t bcast_l[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
                net_send_raw_eth(bcast_l, 0x88BA, &bcn, sizeof(bcn));
                uint8_t bcast_ip4[4] = {255,255,255,255};
                udp_send(W3D_DM_PORT, bcast_ip4, W3D_DM_PORT, &bcn, sizeof(bcn));

                uint8_t sip[4]; uint16_t sport = 0, rlen = 0; W3DDeathmatchPkt rx;
                if (udp_recv(W3D_DM_PORT, sip, &sport, (uint8_t*)&rx, sizeof(rx), &rlen) && rlen >= 20 && rx.magic[0] == 'W') {
                    for (int i = 0; i < 4; i++) peer_ip[i] = sip[i];
                    peer_port = sport; w3d_ents[0].x = rx.x; w3d_ents[0].y = rx.y;
                    w3d_dm_send(peer_ip, peer_port, &hello);
                    uint8_t* mflat = (uint8_t*)w3d_map;
                    uint8_t bcast_m[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
                    static uint8_t mpkt[1030];
                    for (int rep = 0; rep < 3; rep++) {
                        for (int p = 0; p < 4; p++) {
                            mpkt[0] = (uint8_t)p; mpkt[1] = (uint8_t)w3d_cur_w; mpkt[2] = (uint8_t)w3d_cur_h;
                            for (int b = 0; b < 1024; b++) mpkt[3 + b] = mflat[p * 1024 + b];
                            net_send_raw_eth(bcast_m, 0x88B7, mpkt, 1027);
                            udp_send(W3D_DM_PORT, peer_ip, peer_port, mpkt, 1027);
                            kernel_delay_ms(6);
                        }
                    }
                    connected = 1;
                }
            } else {
                w3d_dm_send(peer_ip, peer_port, &hello);
                uint8_t sip[4]; uint16_t sport = 0, rlen = 0; W3DDeathmatchPkt rx;
                if (udp_recv(W3D_DM_PORT, sip, &sport, (uint8_t*)&rx, sizeof(rx), &rlen) && rlen >= 20 && rx.magic[0] == 'W') {
                    w3d_ents[0].x = rx.x; w3d_ents[0].y = rx.y;
                    int got_parts = 0; uint8_t* mflat = (uint8_t*)w3d_map;
                    for (int mw = 0; mw < 40 && got_parts < 15; mw++) {
                        uint8_t mmac[6]; uint16_t met = 0; static uint8_t mraw[1520];
                        uint16_t mlen = net_recv_raw_eth(mmac, &met, mraw, 1500);
                        if (met == ETH_TYPE_IPV4 && mlen >= 28 + 1027 && mraw[9] == IP_PROTO_UDP) { mlen -= 28; for (int k = 0; k < mlen; k++) mraw[k] = mraw[28 + k]; met = 0x88B7; }
                        if (mlen >= 1027 && met == 0x88B7 && mraw[0] < 4) {
                            int p = mraw[0];
                            if (mraw[1] >= 16 && mraw[1] <= 64) { w3d_cur_w = mraw[1]; w3d_cur_h = mraw[2]; }
                            for (int b = 0; b < 1024; b++) mflat[p * 1024 + b] = mraw[3 + b];
                            got_parts |= (1 << p);
                        }
                        kernel_delay_ms(5);
                    }
                    int nf = w3d_cur_w - 4;
                    px = nf * 256 + 128; py = nf * 256 + 128;
                    connected = 1;
                } else if (++attempts >= 50) { sh_render_screen(1); return; }
            }
            kernel_delay_ms(40);
        }
        while (sh_get_char() != 0);
    } else if (!custom_loaded) {
        w3d_build_dungeon(level);
    }

    for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
    w3d_rebuild_portal_cache();
    pt_mouse_enable();
    w3dr_draw_frame_bg(fullscreen_mode);

    int weapon_anim = 0, target_ent_idx = -1, w3d_dirty = 1, prev_lmb = 0, prev_rmb = 0;
    const char* msg = "RETRO VGA: [V] Ramka/DuzePiksele [1-9] Sloty [X] Plecak [Z] Wyrzuc [T] Czat";
    const unsigned int pitch32 = framebuffer_pitch >> 2;
    const unsigned int view_pitch32 = W3DR_VIEW_W;

    static int spr_x[W3D_MAX_ENT + W3D_MAX_PROJ + 32], spr_y[W3D_MAX_ENT + W3D_MAX_PROJ + 32];
    static int spr_tex_id[W3D_MAX_ENT + W3D_MAX_PROJ + 32], spr_ent_ref[W3D_MAX_ENT + W3D_MAX_PROJ + 32];
    static int spr_y_shift[W3D_MAX_ENT + W3D_MAX_PROJ + 32], spr_scale[W3D_MAX_ENT + W3D_MAX_PROJ + 32];
    static int order[W3D_MAX_ENT + W3D_MAX_PROJ + 32], dists[W3D_MAX_ENT + W3D_MAX_PROJ + 32];

    while (hp > 0 || dm_mode > 0) {
        if (dm_mode > 0 && hp <= 0) {
            peer_frags++; hp = 100; armor = 0; ammo = 50;
            int nf = w3d_cur_w - 4;
            int sp_x[4] = {3, nf, 3, nf}, sp_y[4] = {3, nf, nf, 3}, pick = w3d_rand(0, 3);
            px = sp_x[pick] * 256 + 128; py = sp_y[pick] * 256 + 128;
            msg = "ZOSTALES TRAFIONY! Odrodzenie na arenie!"; w3d_dirty = 1;
        }
        int shoot_req = 0, use_req = 0, gren_req = 0, drop_req = 0, open_bp = 0, open_chat = 0, open_gfx = 0;
        pt_mdx_accum = 0;
        if (pt_mouse_poll()) {
            if (pt_mdx_accum != 0) { angle = (angle + (pt_mdx_accum / 2) + 3600) % 360; w3d_dirty = 1; }
            if ((pt_mbtn & 1) && !prev_lmb) shoot_req = 1;
            if ((pt_mbtn & 2) && !prev_rmb) use_req = 1;
            prev_lmb = (pt_mbtn & 1); prev_rmb = (pt_mbtn & 2);
        }
        char k = 0;
        while ((k = sh_get_char()) != 0) {
            if (k == 27) { pt_mouse_disable(); sh_render_screen(1); return; }
            else if (k == 'v' || k == 'V') { fullscreen_mode = !fullscreen_mode; w3dr_draw_frame_bg(fullscreen_mode); w3d_dirty = 1; }
            else if (k == ' ') shoot_req = 1;
            else if (k == 'f' || k == 'F') use_req = 1;
            else if (k == 'z' || k == 'Z') drop_req = 1;
            else if (k == 'x' || k == 'X') open_bp = 1;
            else if (k == 't' || k == 'T') open_chat = 1;
            else if (k == 'o' || k == 'O') open_gfx = 1;
            else if (k >= '1' && k <= '9') {
                active_slot = k - '1';
                int tid = w3d_inv_type[active_slot];
                if (tid >= 1 && tid <= 6) cur_weapon = tid;
                w3d_dirty = 1;
            }
        }
                if (open_gfx) {
            pt_mouse_disable();
            w3d_gfx_options_ui();
            pt_mouse_enable();
            w3dr_draw_frame_bg(fullscreen_mode);
            w3d_dirty = 1;
        }
        if (open_chat) {
            char cbuf[46] = ""; int clen = 0;
            for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
            while (1) {
                tex2d_rect(200, 420, 620, 34, 0x000A1428);
                tex2d_rect(200, 420, 620, 2, 0x0000FFFF);
                draw_string(210, 430, "CZAT [ENTER=Wyslij, ESC=Anuluj]:", 0x00FFFF00);
                draw_string(475, 430, cbuf, 0x0000FF00);
                char ck = 0; while ((ck = sh_get_char()) == 0);
                if (ck == 27) break;
                if ((ck == 10 || ck == 13) && clen > 0) {
                    w3d_chat_push("[JA]: ", cbuf);
                    if (dm_mode > 0) {
                        W3DDeathmatchPkt cpkt = {{'W','3','D','M'}, 6, 0,0,0,0,0, 0,0, 0,0, 0, {0}};
                        for (int ci = 0; ci < clen && ci < 47; ci++) cpkt.chat_txt[ci] = cbuf[ci];
                        w3d_dm_send(peer_ip, peer_port, &cpkt);
                    }
                    break;
                }
                if (ck == 8 && clen > 0) cbuf[--clen] = 0;
                else if (ck >= 32 && ck <= 126 && clen < 38) { cbuf[clen++] = ck; cbuf[clen] = 0; }
            }
            w3dr_draw_frame_bg(fullscreen_mode);
            w3d_dirty = 1;
        }
        if (w3d_chat_timer > 0) { if (--w3d_chat_timer == 0) w3d_dirty = 1; }

        if (open_bp) {
            int bp_drop = 0;
            w3d_backpack_ui(&active_slot, &bp_drop);
            if (w3d_inv_type[active_slot] >= 1 && w3d_inv_type[active_slot] <= 6) cur_weapon = w3d_inv_type[active_slot];
            if (bp_drop > 0) for (int ei = 1; ei < W3D_MAX_ENT; ei++) if (!w3d_ents[ei].active || !w3d_ents[ei].alive) { w3d_ents[ei] = (W3DEntity){1, 1, bp_drop, px + ((w3d_cos_lut[angle]*240)>>10), py + ((w3d_sin_lut[angle]*240)>>10), 1, 1, 80, 0, 0, 0, 0}; break; }
            for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
            w3dr_draw_frame_bg(fullscreen_mode);
            w3d_dirty = 1;
        }
        int held_id = w3d_inv_type[active_slot];
        if (shoot_req) {
            if (held_id >= 1 && held_id <= 6 && w3d_inv_cnt[active_slot] > 0) cur_weapon = held_id;
            else if (held_id >= 11 && held_id <= 13 && w3d_inv_cnt[active_slot] > 0) { shoot_req = 0; gren_req = 1; gren_type = held_id; if (--w3d_inv_cnt[active_slot] <= 0) w3d_inv_type[active_slot] = 0; }
            else if (held_id >= 22 && held_id <= 25 && w3d_inv_cnt[active_slot] > 0) {
                shoot_req = 0; w3d_dirty = 1;
                if (held_id == 22 && hp < 100) { hp += 35; if (hp > 100) hp = 100; if (--w3d_inv_cnt[active_slot] <= 0) w3d_inv_type[active_slot] = 0; msg = "UZYTO BANDAZA (+35 HP)!"; }
                else if (held_id == 23) { buff_speed = 450; if (--w3d_inv_cnt[active_slot] <= 0) w3d_inv_type[active_slot] = 0; msg = "POTKA SZYBKOSCI (+100%)!"; }
                else if (held_id == 24) { buff_strength = 450; if (--w3d_inv_cnt[active_slot] <= 0) w3d_inv_type[active_slot] = 0; msg = "POTKA SILY (+50% DMG)!"; }
                else if (held_id == 25) { buff_jammer = 540; if (--w3d_inv_cnt[active_slot] <= 0) w3d_inv_type[active_slot] = 0; msg = "ZAKLOCACZ RADARU AKTYWNY!"; }
            } else shoot_req = 0;
        }
        if (drop_req) {
            w3d_dirty = 1; int tid = w3d_inv_type[active_slot];
            if (tid > 1 && w3d_inv_cnt[active_slot] > 0) {
                int drop_ent = (tid >= 2 && tid <= 3) ? 8 : ((tid == 4) ? 9 : ((tid >= 5 && tid <= 6) ? 21 : tid));
                if (--w3d_inv_cnt[active_slot] <= 0) w3d_inv_type[active_slot] = 0;
                for (int ei = 1; ei < W3D_MAX_ENT; ei++) if (!w3d_ents[ei].active || !w3d_ents[ei].alive) { w3d_ents[ei] = (W3DEntity){1, 1, drop_ent, px + ((w3d_cos_lut[angle]*240)>>10), py + ((w3d_sin_lut[angle]*240)>>10), 1, 1, 80, 0, 0, 0, 0}; break; }
            }
        }
        if (buff_speed > 0) buff_speed--;
        if (buff_strength > 0) buff_strength--;
        if (buff_jammer > 0) buff_jammer--;

        if (sh_key_down[0x10] || sh_key_down[0x4B]) { angle = (angle + 354) % 360; w3d_dirty = 1; }
        if (sh_key_down[0x12] || sh_key_down[0x4D]) { angle = (angle + 6) % 360; w3d_dirty = 1; }

        int is_sprint = (sh_shift_down && stamina > 5);
        int spd = (is_sprint ? 74 : 46) * (buff_speed > 0 ? 2 : 1);
        int vx = 0, vy = 0;
        if (sh_key_down[0x11] || sh_key_down[0x48]) { vx += (w3d_cos_lut[angle] * spd) >> 10; vy += (w3d_sin_lut[angle] * spd) >> 10; }
        if (sh_key_down[0x1F] || sh_key_down[0x50]) { vx -= (w3d_cos_lut[angle] * spd) >> 10; vy -= (w3d_sin_lut[angle] * spd) >> 10; }
        if (sh_key_down[0x1E]) { int la = (angle + 270) % 360; vx += (w3d_cos_lut[la] * 40) >> 10; vy += (w3d_sin_lut[la] * 40) >> 10; }
        if (sh_key_down[0x20]) { int ra = (angle + 90) % 360;  vx += (w3d_cos_lut[ra] * 40) >> 10; vy += (w3d_sin_lut[ra] * 40) >> 10; }
        if (vx != 0 || vy != 0) {
            if (is_sprint && stamina > 0) stamina--;
            if (w3d_can_move_to(px + vx, py, 75, -1)) px += vx;
            if (w3d_can_move_to(px, py + vy, 75, -1)) py += vy;
            w3d_dirty = 1;
        }
        if (!sh_shift_down && stamina < 100) stamina++;

        // Teleporty 12..16
        if (w3d_tp_cd > 0) w3d_tp_cd--;
        unsigned char cur_tp = w3d_map[px >> 8][py >> 8];
        if (cur_tp >= 12 && cur_tp <= 16 && w3d_tp_cd == 0) {
            int cur_tx = px >> 8, cur_ty = py >> 8, txs[16], tys[16], tcnt = 0, cur_idx = -1;
            for (int pi = 0; pi < w3d_portal_cnt && tcnt < 16; pi++)
                if (w3d_portals[pi].type == cur_tp) {
                    if (w3d_portals[pi].x == cur_tx && w3d_portals[pi].y == cur_ty) cur_idx = tcnt;
                    txs[tcnt] = w3d_portals[pi].x; tys[tcnt] = w3d_portals[pi].y; tcnt++;
                }
            if (tcnt > 1 && cur_idx != -1) {
                int nxt = (cur_idx + 1) % tcnt;
                px = txs[nxt] * 256 + 128; py = tys[nxt] * 256 + 128; w3d_tp_cd = 45;
                msg = "TELEPORTACJA!"; w3d_dirty = 1;
            }
        }

        // Wyjscie na kolejny poziom kampanii
        if (dm_mode == 0 && !custom_loaded && (px >> 8) >= 28 && ((py >> 8) == 15 || (py >> 8) == 16)) {
            level++; score += 1500; px = 3 * 256 + 128; py = 15 * 256 + 128; angle = 0;
            w3d_build_dungeon(level); w3d_rebuild_portal_cache(); msg = "PORTAL! Kolejny poziom!"; w3d_dirty = 1;
        }

        if (use_req) {
            int fx = (px + (w3d_cos_lut[angle] * 260) / 1024) >> 8, fy = (py + (w3d_sin_lut[angle] * 260) / 1024) >> 8;
            if (fx >= 0 && fx < w3d_cur_w && fy >= 0 && fy < w3d_cur_h) {
                if (w3d_map[fx][fy] == 3) {
                    w3d_door_open[fx][fy] = w3d_door_open[fx][fy] ? 0 : 255; w3d_dirty = 1;
                    if (dm_mode > 0) { W3DDeathmatchPkt dpkt = {{'W','3','D','M'}, 3, (int16_t)fx, (int16_t)fy, (int16_t)(w3d_door_open[fx][fy] ? 1 : 3), 0,0,0,0,0,0,0,{0}}; w3d_dm_send(peer_ip, peer_port, &dpkt); }
                } else if (w3d_map[fx][fy] == 6) { w3d_map[fx][fy] = 0; msg = "Sekretne przejscie!"; w3d_dirty = 1; }
                else if (w3d_map[fx][fy] == 5) {
                    if (!custom_loaded) { level++; score += 1500; px = 3 * 256 + 128; py = 15 * 256 + 128; angle = 0; w3d_build_dungeon(level); w3d_rebuild_portal_cache(); w3d_dirty = 1; }
                    else { pt_mouse_disable(); sh_render_screen(1); return; }
                }
            }
        }
        if (gren_req) {
            int gdmg = (gren_type == 13) ? 140 : (gren_type == 12 ? 110 : 90);
int vx_g = (w3d_cos_lut[angle] * 64) >> 10, vy_g = (w3d_sin_lut[angle] * 64) >> 10;
for (int i = 0; i < W3D_MAX_PROJ; i++) if (!w3d_projs[i].active) { w3d_projs[i] = (W3DProjectile){1, 3, gren_type, px + vx_g, py + vy_g, vx_g, vy_g, gdmg, 36, 110, 12}; break; }
if (dm_mode > 0) { W3DDeathmatchPkt gpkt = {{'W','3','D','M'}, 4, (int16_t)(px + vx_g), (int16_t)(py + vy_g), (int16_t)angle, (int16_t)hp, (int16_t)my_frags, 1, (uint8_t)gdmg, (int16_t)vx_g, (int16_t)vy_g, (uint8_t)gren_type, {0}}; w3d_dm_send(peer_ip, peer_port, &gpkt); }
msg = "RZUCONO GRANAT!"; w3d_dirty = 1;
}
if (shoot_req && ammo > 0) {
ammo--; weapon_anim = 4; w3d_dirty = 1;
// Wybuchajace beczki (11)
for (int sb = 1; sb <= 14; sb++) {
int bx = (px + ((w3d_cos_lut[angle] * sb * 128) >> 10)) >> 8, by = (py + ((w3d_sin_lut[angle] * sb * 128) >> 10)) >> 8;
if (bx <= 0 || bx >= w3d_cur_w - 1 || by <= 0 || by >= w3d_cur_h - 1) break;
if (w3d_map[bx][by] == 11) {
w3d_map[bx][by] = 0; int ex = bx * 256 + 128, ey = by * 256 + 128;
for (int sp = 0; sp < W3D_MAX_PROJ; sp++) if (!w3d_projs[sp].active) { w3d_projs[sp] = (W3DProjectile){1, 4, 7, ex, ey, 0, 0, 110, 14, 64, 0}; break; }
for (int ei2 = 0; ei2 < W3D_MAX_ENT; ei2++) {
if (!w3d_ents[ei2].active || !w3d_ents[ei2].alive) continue;
int dx = w3d_ents[ei2].x - ex; if (dx < 0) dx = -dx; int dy = w3d_ents[ei2].y - ey; if (dy < 0) dy = -dy;
if (dx < 680 && dy < 680) { w3d_ents[ei2].hp -= 110; if (w3d_ents[ei2].hp <= 0) { if (dm_mode > 0 && ei2 == 0) { my_frags++; w3d_ents[ei2].hp = 100; } else w3d_ents[ei2].alive = 0; } }
}
msg = "BUM! WYSADZILES BECZKE!"; break;
} else if (w3d_map[bx][by] != 0 && !(w3d_map[bx][by] >= 12 && w3d_map[bx][by] <= 20)) break;
}
if (target_ent_idx != -1 && w3d_ents[target_ent_idx].active && w3d_ents[target_ent_idx].alive) {
W3DEntity* te = &w3d_ents[target_ent_idx]; te->hurt_timer = 3;
int wdmg = (cur_weapon == 6) ? 110 : (cur_weapon == 5 ? 75 : (cur_weapon == 4 ? 50 : (cur_weapon == 3 ? 37 : (cur_weapon == 2 ? 27 : 17))));
if (buff_strength > 0) wdmg = (wdmg * 3) >> 1;
if (dm_mode > 0 && target_ent_idx == 0) {
W3DDeathmatchPkt hitp = {{'W','3','D','M'}, 2, (int16_t)px, (int16_t)py, (int16_t)angle, (int16_t)hp, (int16_t)my_frags, 1, (uint8_t)wdmg, 0,0,0,{0}};
w3d_dm_send(peer_ip, peer_port, &hitp);
te->hp -= wdmg; if (te->hp <= 0) { my_frags++; te->hp = 100; msg = "FRAG!"; }
} else {
te->hp -= wdmg; if (te->hp <= 0) { te->alive = 0; score += (te->type == 6 ? 5000 : 250); msg = (te->type == 6) ? "BOSS POKONANY!" : "Wrog wyeliminowany!"; }
}
}
if (dm_mode > 0) { int bvx = (w3d_cos_lut[angle] * 110) >> 10, bvy = (w3d_sin_lut[angle] * 110) >> 10; W3DDeathmatchPkt spkt = {{'W','3','D','M'}, 5, (int16_t)(px + bvx), (int16_t)(py + bvy), (int16_t)angle, (int16_t)hp, (int16_t)my_frags, 1, 0, (int16_t)bvx, (int16_t)bvy, (uint8_t)(cur_weapon >= 4 ? 10 : 7), {0}}; w3d_dm_send(peer_ip, peer_port, &spkt); }
}
if (weapon_anim > 0) { weapon_anim--; w3d_dirty = 1; }
if (dm_mode > 0) {
W3DDeathmatchPkt txp = {{'W','3','D','M'}, 1, (int16_t)px, (int16_t)py, (int16_t)angle, (int16_t)hp, (int16_t)my_frags, (uint8_t)((weapon_anim > 0 ? 1 : 0) | (buff_jammer > 0 ? 2 : 0)), 0, 0,0,0,{0}};
w3d_dm_send(peer_ip, peer_port, &txp);
uint8_t sip[4]; uint16_t sport = 0; W3DDeathmatchPkt rxp;
for (int u = 0; u < 4 && w3d_dm_recv(sip, &sport, &rxp); u++) {
w3d_ents[0].x = rxp.x; w3d_ents[0].y = rxp.y;
if (rxp.hp > 0) w3d_ents[0].hp = rxp.hp;
peer_frags = rxp.frags; peer_jammed = (rxp.firing & 2) ? 1 : 0;
if (rxp.pkt_type == 2 && rxp.hit_dmg > 0) { int _ab = rxp.hit_dmg >> 1; if (_ab > armor) _ab = armor; armor -= _ab; hp -= (rxp.hit_dmg - _ab); msg = "TRAFIONY PRZEZ GRACZA 2!"; }
else if (rxp.pkt_type == 3 && rxp.x >= 0 && rxp.x < w3d_cur_w && rxp.y >= 0 && rxp.y < w3d_cur_h) w3d_door_open[rxp.x][rxp.y] = (rxp.angle == 3) ? 0 : 255;
else if (rxp.pkt_type == 4) { for (int i = 0; i < W3D_MAX_PROJ; i++) if (!w3d_projs[i].active) { w3d_projs[i] = (W3DProjectile){1, 6, rxp.proj_tex, rxp.x, rxp.y, rxp.vx, rxp.vy, rxp.hit_dmg, 36, 110, 12}; break; } msg = "UWAGA! Granat Gracza 2!"; }
else if (rxp.pkt_type == 5) { for (int i = 0; i < W3D_MAX_PROJ; i++) if (!w3d_projs[i].active) { w3d_projs[i] = (W3DProjectile){1, 8, rxp.proj_tex, rxp.x, rxp.y, rxp.vx, rxp.vy, 0, 20, 0, 0}; break; } }
else if (rxp.pkt_type == 6) { w3d_chat_push("[GRACZ 2]: ", rxp.chat_txt); }
w3d_dirty = 1;
}
}
// Fizyka granatow, 16 odlamkow HE, eksplozji i pociskow
for (int p = 0; p < W3D_MAX_PROJ; p++) {
if (!w3d_projs[p].active) continue;
if (w3d_projs[p].owner == 8) { w3d_projs[p].x += w3d_projs[p].vx; w3d_projs[p].y += w3d_projs[p].vy; w3d_dirty = 1; int gx = w3d_projs[p].x >> 8, gy = w3d_projs[p].y >> 8; if (--w3d_projs[p].fuse <= 0 || gx < 0 || gx >= w3d_cur_w || gy < 0 || gy >= w3d_cur_h || w3d_map[gx][gy] != 0) w3d_projs[p].active = 0; continue; }
if (w3d_projs[p].owner == 4 || w3d_projs[p].owner == 7) { w3d_dirty = 1; if (--w3d_projs[p].fuse <= 0) w3d_projs[p].active = 0; continue; }
if (w3d_projs[p].owner == 3 || w3d_projs[p].owner == 6) {
int nx = w3d_projs[p].x + w3d_projs[p].vx, ny = w3d_projs[p].y + w3d_projs[p].vy;
if ((nx >> 8) <= 0 || (nx >> 8) >= w3d_cur_w - 1 || w3d_map[nx >> 8][w3d_projs[p].y >> 8] != 0) w3d_projs[p].vx = -w3d_projs[p].vx / 2; else w3d_projs[p].x = nx;
if ((ny >> 8) <= 0 || (ny >> 8) >= w3d_cur_h - 1 || w3d_map[w3d_projs[p].x >> 8][ny >> 8] != 0) w3d_projs[p].vy = -w3d_projs[p].vy / 2; else w3d_projs[p].y = ny;
w3d_projs[p].vz -= 4; w3d_projs[p].z += w3d_projs[p].vz;
if (w3d_projs[p].z <= 0) { w3d_projs[p].z = 0; w3d_projs[p].vz = (-w3d_projs[p].vz) / 3; w3d_projs[p].vx = (w3d_projs[p].vx * 6) / 10; w3d_projs[p].vy = (w3d_projs[p].vy * 6) / 10; }
w3d_dirty = 1;
if (--w3d_projs[p].fuse <= 0) {
int is_rem = (w3d_projs[p].owner == 6), ex = w3d_projs[p].x, ey = w3d_projs[p].y, gk = w3d_projs[p].tex_id, dmg_g = w3d_projs[p].dmg;
w3d_projs[p].owner = is_rem ? 7 : 4; w3d_projs[p].tex_id = (gk == 13) ? 10 : 7; w3d_projs[p].vx = 0; w3d_projs[p].vy = 0; w3d_projs[p].z = 64; w3d_projs[p].fuse = 14;
if (gk == 11) {
for (int sh = 0; sh < 16; sh++) {
int ang_sh = (sh * 360) / 16, svx = (w3d_cos_lut[ang_sh] * 78) >> 10, svy = (w3d_sin_lut[ang_sh] * 78) >> 10;
for (int si = 0; si < W3D_MAX_PROJ; si++) if (!w3d_projs[si].active) { w3d_projs[si] = (W3DProjectile){1, is_rem ? 9 : 5, 7, ex + svx, ey + svy, svx, svy, 28, 22, 48, 0}; break; }
}
}
if (is_rem) { int dx = px - ex; if (dx < 0) dx = -dx; int dy = py - ey; if (dy < 0) dy = -dy; if (dx < 640 && dy < 640) { int _ab = dmg_g >> 1; if (_ab > armor) _ab = armor; armor -= _ab; hp -= (dmg_g - _ab); } }
else for (int i = 0; i < W3D_MAX_ENT; i++) {
if (!w3d_ents[i].active || !w3d_ents[i].alive) continue;
if (!((dm_mode > 0 && i == 0) || (dm_mode == 0 && (w3d_ents[i].type <= 2 || w3d_ents[i].type == 6)))) continue;
int dx = w3d_ents[i].x - ex; if (dx < 0) dx = -dx; int dy = w3d_ents[i].y - ey; if (dy < 0) dy = -dy;
if (dx < 640 && dy < 640) { w3d_ents[i].hp -= dmg_g; w3d_ents[i].hurt_timer = 5; if (w3d_ents[i].hp <= 0) { if (dm_mode > 0 && i == 0) { my_frags++; w3d_ents[i].hp = 100; } else { w3d_ents[i].alive = 0; score += 300; } } }
}
}
continue;
}
w3d_projs[p].x += w3d_projs[p].vx; w3d_projs[p].y += w3d_projs[p].vy; w3d_dirty = 1;
int gx = w3d_projs[p].x >> 8, gy = w3d_projs[p].y >> 8;
if (gx < 0 || gx >= w3d_cur_w || gy < 0 || gy >= w3d_cur_h || (w3d_map[gx][gy] != 0 && !(w3d_map[gx][gy] >= 12 && w3d_map[gx][gy] <= 20))) { w3d_projs[p].active = 0; continue; }
if (w3d_projs[p].owner == 5) {
if (--w3d_projs[p].fuse <= 0) { w3d_projs[p].active = 0; continue; }
for (int ei = 0; ei < W3D_MAX_ENT; ei++) {
if (!w3d_ents[ei].active || !w3d_ents[ei].alive) continue;
if (!((dm_mode > 0 && ei == 0) || (dm_mode == 0 && (w3d_ents[ei].type <= 2 || w3d_ents[ei].type == 6)))) continue;
int ex_d = w3d_ents[ei].x - w3d_projs[p].x; if (ex_d < 0) ex_d = -ex_d; int ey_d = w3d_ents[ei].y - w3d_projs[p].y; if (ey_d < 0) ey_d = -ey_d;
if (ex_d < 110 && ey_d < 110) { w3d_ents[ei].hp -= w3d_projs[p].dmg; if (w3d_ents[ei].hp <= 0) { if (dm_mode > 0 && ei == 0) { my_frags++; w3d_ents[ei].hp = 100; } else w3d_ents[ei].alive = 0; } w3d_projs[p].active = 0; break; }
}
continue;
}
if (w3d_projs[p].owner == 9 && --w3d_projs[p].fuse <= 0) { w3d_projs[p].active = 0; continue; }
int dx = px - w3d_projs[p].x; if (dx < 0) dx = -dx; int dy = py - w3d_projs[p].y; if (dy < 0) dy = -dy;
if (dx < 85 && dy < 85) { int _ab = w3d_projs[p].dmg >> 1; if (_ab > armor) _ab = armor; armor -= _ab; hp -= (w3d_projs[p].dmg - _ab); w3d_projs[p].active = 0; msg = "TRAFIL CIE POCISK!"; }
}
// Przedmioty + AI wrogow i Bossa (wraz ze strzelaniem!)
for (int i = 0; i < W3D_MAX_ENT; i++) {
if (!w3d_ents[i].active) continue;
W3DEntity* e = &w3d_ents[i];
if (!e->alive) {
if (dm_mode > 0 && e->type >= 3 && e->type != 6 && ++e->respawn_cd >= 250) { e->alive = 1; e->respawn_cd = 0; w3d_dirty = 1; }
continue;
}
if (e->hurt_timer > 0) { e->hurt_timer--; w3d_dirty = 1; }
int dx = px - e->x, dy = py - e->y, adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
if (e->type >= 3 && e->type != 6) {
if (adx < 210 && ady < 210) {
if (e->type == 3 && hp < 100) { hp += 25; if (hp > 100) hp = 100; e->alive = 0; }
else if (e->type == 4) { ammo += 16; e->alive = 0; }
else if (e->type == 5) { score += 500; e->alive = 0; }
else if (e->type == 8) { w3d_inv_give(w3d_rand(2, 4), 1); w3d_inv_give(w3d_rand(22, 25), 1); ammo += 25; e->alive = 0; }
else if (e->type == 9) { w3d_inv_give(4, 1); ammo += 20; e->alive = 0; }
else if (e->type == 19 && armor < 200) { armor += 50; if (armor > 200) armor = 200; e->alive = 0; }
else if (e->type == 20 && armor < 200) { armor += 100; if (armor > 200) armor = 200; e->alive = 0; }
else if (e->type == 21) { w3d_inv_give(w3d_rand(5, 6), 1); w3d_inv_give(w3d_rand(23, 25), 1); ammo += 35; e->alive = 0; }
else if (e->type >= 11 && e->type <= 25 && w3d_inv_give(e->type, 1)) e->alive = 0;
w3d_dirty = 1;
}
continue;
}
if (dm_mode > 0 && i == 0) continue;
if (adx < 2200 && ady < 2200) {
if (++e->ai_cd >= 4) {
e->ai_cd = 0;
if (adx + ady > 360) {
int spd_e = (e->type == 6) ? 30 : 24, sx = (dx > 0) ? spd_e : -spd_e, sy = (dy > 0) ? spd_e : -spd_e;
if (w3d_can_move_to(e->x + sx, e->y, e->radius, i)) e->x += sx;
if (w3d_can_move_to(e->x, e->y + sy, e->radius, i)) e->y += sy;
w3d_dirty = 1;
}
}
if (e->shoot_cd > 0) e->shoot_cd--;
else if (w3d_has_line_of_sight(e->x, e->y, px, py)) {
if (e->type == 6) {
w3d_spawn_enemy_bullet(e->x, e->y, px, py, 16);
w3d_spawn_enemy_bullet(e->x, e->y, px - 180, py + 180, 14);
w3d_spawn_enemy_bullet(e->x, e->y, px + 180, py - 180, 14);
e->shoot_cd = 15;
} else {
w3d_spawn_enemy_bullet(e->x, e->y, px, py, e->type == 2 ? 10 : 6);
e->shoot_cd = 38;
}
w3d_dirty = 1;
}
}
}
if (w3d_dirty) {
int dirX = w3d_cos_lut[angle], dirY = w3d_sin_lut[angle];
int planeX = (-dirY * 680) / 1024, planeY = (dirX * 680) / 1024;
const uint64_t ceil_c = 0x0010121A0010121AULL, floor_c = 0x0026262C0026262CULL;
for (int r = 0; r < W3DR_RAYS; r++) {
int camX = ((2 * r * 1024) / W3DR_RAYS) - 1024;
int rayX = dirX + (planeX * camX) / 1024, rayY = dirY + (planeY * camX) / 1024;
if (rayX == 0) rayX = 1; if (rayY == 0) rayY = 1;
int mapX = px >> 8, mapY = py >> 8;
int dDistX = 262144 / (rayX < 0 ? -rayX : rayX), dDistY = 262144 / (rayY < 0 ? -rayY : rayY);
int stepX = (rayX < 0) ? -1 : 1, stepY = (rayY < 0) ? -1 : 1;
int sDistX = (rayX < 0) ? (((px - (mapX << 8)) * dDistX) >> 8) : (((((mapX + 1) << 8) - px) * dDistX) >> 8);
int sDistY = (rayY < 0) ? (((py - (mapY << 8)) * dDistY) >> 8) : (((((mapY + 1) << 8) - py) * dDistY) >> 8);
int hit = 0, side = 0;
int max_st = w3d_qual_steps[w3d_qual_idx];
for (int st = 0; st < max_st && !hit; st++) {
if (sDistX < sDistY) { sDistX += dDistX; mapX += stepX; side = 0; }
else { sDistY += dDistY; mapY += stepY; side = 1; }
if (mapX < 0 || mapX >= w3d_cur_w || mapY < 0 || mapY >= w3d_cur_h) hit = 1;
else if (w3d_map[mapX][mapY] > 0 && !(w3d_map[mapX][mapY] == 3 && w3d_door_open[mapX][mapY] >= 180) && !(w3d_map[mapX][mapY] >= 12 && w3d_map[mapX][mapY] <= 16))
hit = w3d_map[mapX][mapY];
}
int perp = (side == 0) ? (sDistX - dDistX) : (sDistY - dDistY);
if (perp < 32) perp = 32;
w3dr_zbuf[r] = perp;
int lh = (W3DR_VIEW_H * 256) / perp;
int ds = (W3DR_VIEW_H - lh) >> 1, de = ds + lh;
if (ds < 0) ds = 0; if (de > W3DR_VIEW_H) de = W3DR_VIEW_H;
int wx = (side == 0) ? (py + (perp * rayY) / 1024) : (px + (perp * rayX) / 1024);
int texX = (wx & 255) >> 3;
int tid = (hit >= 17 && hit <= 20) ? (hit - 4) : ((hit >= 1 && hit <= 12) ? hit : 1);
const unsigned int* tcol = (side == 1) ? w3d_wall_tex_dark[tid][texX] : w3d_wall_tex[tid][texX];
int tstep = (32 << 16) / (lh > 0 ? lh : 1), tpos = (ds - ((W3DR_VIEW_H - (lh > 0 ? lh : 1)) >> 1)) * tstep;
unsigned int* fp = w3dr_backbuf + r * W3DR_STRIP;
int y = 0;
for (; y < ds; y++) { uint64_t* f64 = (uint64_t*)fp; f64[0]=f64[1]=f64[2]=f64[3]=ceil_c; fp += view_pitch32; }
for (; y < de; y++) { unsigned int c = tcol[(tpos >> 16) & 31]; tpos += tstep; uint64_t c64 = ((uint64_t)c << 32) | c; uint64_t* f64 = (uint64_t*)fp; f64[0]=f64[1]=f64[2]=f64[3]=c64; fp += view_pitch32; }
for (; y < W3DR_VIEW_H; y++) { uint64_t* f64 = (uint64_t*)fp; f64[0]=f64[1]=f64[2]=f64[3]=floor_c; fp += view_pitch32; }
}
// Sprite'y: Wrogowie/Przedmioty + Granaty/Pociski + Teleporty!
int scnt = 0;
for (int i = 0; i < W3D_MAX_ENT; i++) {
if (!w3d_ents[i].active || !w3d_ents[i].alive) continue;
int rx = w3d_ents[i].x - px, ry = w3d_ents[i].y - py, fwd = (dirX * rx + dirY * ry) >> 10;
if (fwd <= 32) continue;
spr_x[scnt] = w3d_ents[i].x; spr_y[scnt] = w3d_ents[i].y; spr_tex_id[scnt] = w3d_ents[i].type; spr_ent_ref[scnt] = i; spr_y_shift[scnt] = 0; spr_scale[scnt] = 1;
order[scnt] = scnt; dists[scnt] = (rx >> 4) * (rx >> 4) + (ry >> 4) * (ry >> 4); scnt++;
}
for (int p = 0; p < W3D_MAX_PROJ; p++) {
if (!w3d_projs[p].active) continue;
int rx = w3d_projs[p].x - px, ry = w3d_projs[p].y - py, fwd = (dirX * rx + dirY * ry) >> 10;
if (fwd <= 32) continue;
spr_x[scnt] = w3d_projs[p].x; spr_y[scnt] = w3d_projs[p].y; spr_tex_id[scnt] = (w3d_projs[p].tex_id >= 0 && w3d_projs[p].tex_id < 26) ? w3d_projs[p].tex_id : 7;
spr_ent_ref[scnt] = -1; spr_y_shift[scnt] = (w3d_projs[p].owner == 3 || w3d_projs[p].owner == 6) ? (64 - w3d_projs[p].z) : 0;
spr_scale[scnt] = (w3d_projs[p].owner == 4 || w3d_projs[p].owner == 7) ? 3 : 1;
order[scnt] = scnt; dists[scnt] = (rx >> 4) * (rx >> 4) + (ry >> 4) * (ry >> 4); scnt++;
}
for (int pi = 0; pi < w3d_portal_cnt && scnt < W3D_MAX_ENT + W3D_MAX_PROJ + 31; pi++) {
int mx = w3d_portals[pi].x, my = w3d_portals[pi].y;
int rx = (mx * 256 + 128) - px, ry = (my * 256 + 128) - py, fwd = (dirX * rx + dirY * ry) >> 10;
if (fwd <= 32) continue;
spr_x[scnt] = mx * 256 + 128; spr_y[scnt] = my * 256 + 128; spr_tex_id[scnt] = 14 + (w3d_portals[pi].type - 12);
spr_ent_ref[scnt] = -1; spr_y_shift[scnt] = 0; spr_scale[scnt] = 1;
order[scnt] = scnt; dists[scnt] = (rx >> 4) * (rx >> 4) + (ry >> 4) * (ry >> 4); scnt++;
}
for (int i = 1; i < scnt; i++) {
int kd = dists[i], ko = order[i], j = i - 1;
while (j >= 0 && dists[j] < kd) { dists[j + 1] = dists[j]; order[j + 1] = order[j]; j--; }
dists[j + 1] = kd; order[j + 1] = ko;
}
target_ent_idx = -1;
int invDet = (planeX * dirY - dirX * planeY) / 64; if (invDet == 0) invDet = -1;
for (int s = 0; s < scnt; s++) {
int idx = order[s], rx = spr_x[idx] - px, ry = spr_y[idx] - py;
int tx = (((dirY * rx - dirX * ry) / 64) * 1024) / invDet;
int ty = (((-planeY * rx + planeX * ry) / 64) * 1024) / invDet;
if (ty <= 48) continue;
int sx = (W3DR_VIEW_W / 2) * (1024 + (tx * 1024) / ty) / 1024;
int sh = (W3DR_VIEW_H * 256) / ty;
if (spr_scale[idx] > 1) sh = (sh * 5) / 2;
if (sh < 1) sh = 1;
int bx = sx - (sh >> 1), by = ((W3DR_VIEW_H - sh) >> 1) + ((spr_y_shift[idx] * sh) >> 7), ei = spr_ent_ref[idx], tid = spr_tex_id[idx];
if (ei != -1 && (tid <= 2 || tid == 6) && bx <= W3DR_VIEW_W / 2 && bx + sh >= W3DR_VIEW_W / 2 && ty < w3dr_zbuf[W3DR_RAYS / 2]) target_ent_idx = ei;
int cs = bx & ~7, ce = bx + sh; if (cs < 0) cs = 0; if (ce > W3DR_VIEW_W) ce = W3DR_VIEW_W;
int y0 = by, y1 = by + sh; if (y0 < 0) y0 = 0; if (y1 > W3DR_VIEW_H) y1 = W3DR_VIEW_H;
int step = (32 << 16) / sh, is_hurt = (ei != -1 && w3d_ents[ei].hurt_timer > 0);
for (int st = cs; st < ce; st += W3DR_STRIP) {
int ri = st >> 3; if (ri < 0 || ri >= W3DR_RAYS || ty >= w3dr_zbuf[ri]) continue;
const unsigned int* sc = w3d_spr_tex[tid][((st - bx) * 32) / sh];
int sp = (y0 - by) * step; unsigned int* fp = w3dr_backbuf + y0 * view_pitch32 + st;
for (int y = y0; y < y1; y++) {
unsigned int pix = sc[(sp >> 16) & 31]; sp += step;
if (pix) { if (is_hurt) pix = 0x00FF2222; uint64_t p64 = ((uint64_t)pix << 32) | pix; uint64_t* f64 = (uint64_t*)fp; f64[0]=f64[1]=f64[2]=f64[3]=p64; }
fp += view_pitch32;
}
}
}
if (!fullscreen_mode) {
for (int by = 0; by < W3DR_VIEW_H; by++) {
unsigned int* dst = framebuffer + (unsigned int)(W3DR_OY + by) * pitch32 + W3DR_OX;
const unsigned int* src = w3dr_backbuf + by * W3DR_VIEW_W;
int cnt = W3DR_VIEW_W;
__asm__ volatile ("rep movsl" : "+D"(dst), "+S"(src), "+c"(cnt) : : "memory");
}
int wy = W3DR_OY + 340 - weapon_anim * 5;
if (weapon_anim >= 3) tex2d_rect(W3DR_OX + 304, wy - 20, 32, 20, 0x00FFAA00);
tex2d_rect(W3DR_OX + 308, wy, 24, 42, cur_weapon >= 4 ? 0x0000FFFF : 0x0038404C);
tex2d_rect(W3DR_OX + 302, wy + 40, 36, 40, 0x00553311);
tex2d_rect(W3DR_OX + 312, W3DR_OY + 209, 16, 2, target_ent_idx != -1 ? 0x00FF2222 : 0x0000FF00);
tex2d_rect(W3DR_OX + 319, W3DR_OY + 202, 2, 16, target_ent_idx != -1 ? 0x00FF2222 : 0x0000FF00);
} else {
for (int ry = 0; ry < W3DR_VIEW_H; ry += 2) {
const unsigned int* srow = w3dr_backbuf + (unsigned int)ry * W3DR_VIEW_W;
int dy0 = (ry * 672) / W3DR_VIEW_H, dy1 = ((ry + 2) * 672) / W3DR_VIEW_H;
for (int sy = dy0; sy < dy1 && sy < 672; sy++) {
unsigned int* drow = framebuffer + (unsigned int)sy * pitch32;
for (int r = 0; r < W3DR_RAYS; r++) {
unsigned int c = srow[r * W3DR_STRIP];
uint64_t c64 = ((uint64_t)c << 32) | c;
int x0 = (r * 1024) / W3DR_RAYS, x1 = ((r + 1) * 1024) / W3DR_RAYS;
for (int x = x0; x + 1 < x1; x += 2) *(uint64_t*)(drow + x) = c64;
if ((x1 - x0) & 1) drow[x1 - 1] = c;
}
}
}
int wy = 550 - weapon_anim * 6;
if (weapon_anim >= 3) tex2d_rect(492, wy - 26, 40, 26, 0x00FFAA00);
tex2d_rect(496, wy, 32, 56, cur_weapon >= 4 ? 0x0000FFFF : 0x0038404C);
tex2d_rect(488, wy + 55, 48, 67, 0x00553311);
tex2d_rect(502, 335, 20, 2, target_ent_idx != -1 ? 0x00FF2222 : 0x0000FF00);
tex2d_rect(511, 326, 2, 20, target_ent_idx != -1 ? 0x00FF2222 : 0x0000FF00);
}
if (w3d_chat_timer > 0) {
int cx = fullscreen_mode ? 16 : (W3DR_OX + 10), cy0 = fullscreen_mode ? 14 : (W3DR_OY + 10);
for (int cl = 0; cl < 3; cl++)
if (w3d_chat_log[cl][0]) { tex2d_rect(cx, cy0 + cl * 20 - 2, 420, 16, 0x000A1220); draw_string(cx + 4, cy0 + cl * 20, w3d_chat_log[cl], (w3d_chat_log[cl][1] == 'J') ? 0x0000FF88 : 0x00FFFF00); }
}
// Dolny HUD ze skalowanym radarem 76x76 px, zbroja i paskiem 9 slotow!
int hy = fullscreen_mode ? 675 : 476;
tex2d_rect(0, hy, 1024, 93, 0x00101828);
char b_hp[12], b_ar[12], b_am[12], b_fr[12];
w3d_num_str(hp, b_hp); w3d_num_str(armor, b_ar); w3d_num_str(ammo, b_am); w3d_num_str(dm_mode > 0 ? my_frags : score, b_fr);
draw_string(20, hy + 10, "HP:", 0x00FF4444); draw_string(50, hy + 10, b_hp, 0x0000FF00);
draw_string(100, hy + 10, "ZBR:", 0x0044AAFF); draw_string(138, hy + 10, b_ar, 0x0000FFFF);
draw_string(190, hy + 10, "AMMO:", 0x00FFAA00); draw_string(238, hy + 10, b_am, 0x00FFFFFF);
draw_string(300, hy + 10, dm_mode > 0 ? "ZABOJS.:" : "PUNKTY:", 0x00FFFF00); draw_string(380, hy + 10, b_fr, 0x0000FF88);
for (int sl = 0; sl < 9; sl++) {
int sx = 20 + sl * 70, tid = w3d_inv_type[sl], cnt = w3d_inv_cnt[sl];
tex2d_rect(sx, hy + 30, 66, 16, active_slot == sl ? 0x000055AA : 0x00182438);
char lbl[8] = {(char)('1' + sl), ':', '-', '-', '-', '-', 0};
if (tid > 0 && cnt > 0) { const char* sn = w3d_slot_short(tid); lbl[2]=sn[0]; lbl[3]=sn[1]; lbl[4]=sn[2]; lbl[5]=(tid >= 11 && cnt > 1) ? (char)('0'+cnt) : sn[3]; }
draw_string(sx + 3, hy + 34, lbl, active_slot == sl ? 0x00FFFF00 : ((tid > 0 && cnt > 0) ? w3d_slot_col(tid) : 0x00445566));
}
draw_string(20, hy + 56, msg, 0x00CCCCCC);
// Skalowany Radar 76x76 px
int rx0 = 936, ry0 = hy + 8, rsize = 76;
for (int ry = 0; ry < rsize; ry++) {
int my = (ry * w3d_cur_h) / rsize;
unsigned int* rrow = framebuffer + (unsigned int)(ry0 + ry) * pitch32 + rx0;
for (int rx = 0; rx < rsize; rx++) { int mx = (rx * w3d_cur_w) / rsize; rrow[rx] = w3d_map[mx][my] ? 0x00446699 : 0x00081018; }
}
for (int i = 0; i < W3D_MAX_ENT; i++) {
if (!w3d_ents[i].active || !w3d_ents[i].alive || !(w3d_ents[i].type <= 2 || w3d_ents[i].type == 6)) continue;
if (dm_mode > 0 && i == 0 && peer_jammed) continue;
tex2d_rect(rx0 + ((w3d_ents[i].x >> 8) * rsize) / w3d_cur_w, ry0 + ((w3d_ents[i].y >> 8) * rsize) / w3d_cur_h, 3, 3, (dm_mode > 0 && i == 0) ? 0x0000FFFF : 0x00FF2222);
}
tex2d_rect(rx0 + ((px >> 8) * rsize) / w3d_cur_w, ry0 + ((py >> 8) * rsize) / w3d_cur_h, 3, 3, buff_jammer > 0 ? 0x00668899 : 0x00FFFF00);
w3d_dirty = 0;
}
kernel_delay_ms(14);
}
pt_mouse_disable();
tex2d_rect(312, 310, 400, 120, 0x00880000);
draw_string(425, 340, "ZOSTALES POKONANY!", 0x00FFFF00);
draw_string(360, 380, "Nacisnij dowolny klawisz...", 0x00FFFFFF);
while (sh_get_char() == 0);
sh_render_screen(1);
}
#endif
