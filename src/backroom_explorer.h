#ifndef BACKROOM_EXPLORER_H
#define BACKROOM_EXPLORER_H

#include "tex2d_engine.h"
#include "net_stack.h"

extern unsigned int* framebuffer;
extern unsigned int framebuffer_pitch;
extern unsigned int framebuffer_width;
extern unsigned int framebuffer_height;

void sh_render_screen(int force_full);
void kernel_delay_ms(unsigned int ms);
int pt_mouse_poll(void);
void pt_mouse_enable(void);
void pt_mouse_disable(void);
extern int pt_mbtn;
extern volatile int sh_shift_down;
extern volatile unsigned char sh_key_down[128];
extern int pt_mdx_accum;

#define BR_MAX_W  64
#define BR_MAX_H  64
#define BR_VIEW_W 1024
#define BR_VIEW_H 672
#define BR_RAYS   256
#define BR_STRIP  4
#define BR_DM_PORT 7777

static int br_cur_w = 48;
static int br_cur_h = 48;

static int br_sin_lut[360];
static int br_cos_lut[360];
static int br_trig_ready = 0;

static unsigned int br_wall_tex[17][32][32];
static unsigned int br_wall_tex_dark[17][32][32];
static unsigned int br_spr_tex[36][32][32];
static int br_spr_x0[36], br_spr_x1[36], br_spr_y0[36], br_spr_y1[36];
static int br_assets_ready = 0;

static unsigned char br_map[BR_MAX_W][BR_MAX_H];
static unsigned char br_door_open[BR_MAX_W][BR_MAX_H];
static unsigned char br_door_state[BR_MAX_W][BR_MAX_H];
static unsigned short br_door_timer[BR_MAX_W][BR_MAX_H];
static int br_tp_cd = 0;

typedef struct { uint8_t x, y, type; } BRPortalNode;
static BRPortalNode br_portals[32];
static int br_portal_cnt = 0;

static int br_zbuf[512];

static int br_res_idx  = 2; // 0=64, 1=128, 2=256 (Domyslna), 3=512
static int br_qual_idx = 2; // 0=32 kroki, 1=48 krokow, 2=72 kroki, 3=96 krokow + Mgla
static const int br_res_rays[4]  = { 64, 128, 256, 512 };
static const int br_res_strip[4] = { 16,   8,   4,   2 };
static const char* br_res_lbl[4] = {
    "64 PROMIENI [TURBO PENTIUM]",
    "128 PROMIENI [SZYBKA]",
    "256 PROMIENI [DOMYSLNA HD]",
    "512 PROMIENI [ULTRA OSTRO]"
};
static const int br_qual_steps[4] = { 32, 48, 72, 96 };
static const char* br_qual_lbl[4] = {
    "1/4 [ZASIEG 32 - TURBO]",
    "2/4 [ZASIEG 48 - SZYBKA]",
    "3/4 [ZASIEG 72 - STANDARD]",
    "4/4 [ZASIEG 96 + MGLA GLEBI]"
};

static void br_gfx_options_ui(void)
{
    int gsel = 0;
    while (sh_get_char() != 0);
    for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
    while (1) {
        char vr[64] = "[....] ";
        for (int b = 0; b < 4; b++) vr[1 + b] = (b <= br_res_idx) ? '#' : '-';
        int p = 7; for (int i = 0; br_res_lbl[br_res_idx][i] && p < 62; i++) vr[p++] = br_res_lbl[br_res_idx][i];
        vr[p] = 0;

        char vq[64] = "[....] ";
        for (int b = 0; b < 4; b++) vq[1 + b] = (b <= br_qual_idx) ? '#' : '-';
        p = 7; for (int i = 0; br_qual_lbl[br_qual_idx][i] && p < 62; i++) vq[p++] = br_qual_lbl[br_qual_idx][i];
        vq[p] = 0;

        const char* gl[3] = {
            "GESTOSC PROMIENI (Lewo/Prawo):",
            "ZASIEG / MGLA GLEBI (Lewo/Prawo):",
            "POWROT DO GRY / MENU"
        };
        const char* gv[3] = { vr, vq, "[ENTER / ESC / O]" };
        int act = tex_window_dialog("WOLF3D - USTAWIENIA GRAFIKI [O]", gl, gv, 3, &gsel);
        if (act == -1 || (gsel == 2 && act == 1)) break;
        if (gsel == 0) {
            if (act == -2 && br_res_idx > 0) br_res_idx--;
            else if ((act == 2 || act == 1) && br_res_idx < 3) br_res_idx++;
            else if (act == 1 && br_res_idx == 3) br_res_idx = 0;
        } else if (gsel == 1) {
            if (act == -2 && br_qual_idx > 0) br_qual_idx--;
            else if ((act == 2 || act == 1) && br_qual_idx < 3) br_qual_idx++;
            else if (act == 1 && br_qual_idx == 3) br_qual_idx = 0;
        }
    }
    while (sh_get_char() != 0);
    for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
}

static unsigned int br_backbuf[BR_VIEW_W * BR_VIEW_H] __attribute__((aligned(16)));

typedef struct {
    int active, alive, type;
    int x, y, hp, max_hp, radius;
    int hurt_timer, ai_cd, shoot_cd, respawn_cd;
    int ai_state, look_timer, peek_ox, peek_oy, anim_frame;
} BREntity;

typedef struct {
    int active, owner, tex_id;
    int x, y, vx, vy, dmg, fuse, z, vz;
} BRProjectile;

typedef struct {
    char magic[4];
    uint8_t pkt_type;
    int16_t x, y, angle, hp, frags;
    uint8_t firing, hit_dmg;
    int16_t vx, vy;
    uint8_t proj_tex;
    char chat_txt[48];
} __attribute__((packed)) BRNetPkt;

#define BR_MAX_ENT  256
#define BR_MAX_PROJ 64
static BREntity br_ents[BR_MAX_ENT];
static BRProjectile br_projs[BR_MAX_PROJ];

static void br_rebuild_portal_cache(void)
{
    br_portal_cnt = 0;
    for (int mx = 1; mx < br_cur_w - 1; mx++)
        for (int my = 1; my < br_cur_h - 1; my++)
            if (br_map[mx][my] >= 12 && br_map[mx][my] <= 16 && br_portal_cnt < 32)
                br_portals[br_portal_cnt++] = (BRPortalNode){(uint8_t)mx, (uint8_t)my, br_map[mx][my]};
}

static void br_reset_doors(void)
{
    for (int x = 0; x < BR_MAX_W; x++)
        for (int y = 0; y < BR_MAX_H; y++) {
            br_door_open[x][y] = 0; br_door_state[x][y] = 0; br_door_timer[x][y] = 0;
        }
}

static void br_init_trig(void)
{
    if (br_trig_ready) return;
    br_trig_ready = 1;
    for (int d = 0; d < 360; d++) {
        int a = d % 360, sign = 1;
        if (a >= 180) { a -= 180; sign = -1; }
        int num = 4 * a * (180 - a), den = 40500 - a * (180 - a);
        br_sin_lut[d] = sign * ((num * 1024) / (den ? den : 1));
    }
    for (int d = 0; d < 360; d++) br_cos_lut[d] = br_sin_lut[(d + 90) % 360];
}

static void br_init_assets(void)
{
    br_init_trig();
    if (br_assets_ready) return;
    br_assets_ready = 1;

    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            // 1: Klasyczna zolta tapeta Backrooms Level 0 z pionowym wzorem i listwa przypodlogowa
            int stripe = (x % 4 == 0) && ((y % 4) != 0);
            unsigned int wp_col = stripe ? 0x00B8A238 : (((x + y) & 1) ? 0x00CFC058 : 0x00C4B44C);
            if (y >= 29) wp_col = 0x005C4A24; // Ciemna listwa przypodlogowa
            else if (y <= 1) wp_col = 0x008A7C38;
            br_wall_tex[1][x][y] = wp_col;

            // 2: Wilgotna zolta tapeta z zaciekami i plesnia
            unsigned int wp2 = wp_col;
            if ((y > 20 && ((x * 5 + y) % 7 < 2)) || (y < 6 && ((x * 3 + y) % 9 == 0))) wp2 = 0x004E4826;
            br_wall_tex[2][x][y] = wp2;
            unsigned int dcol = (x < 2 || x > 29 || y < 2 || y > 29) ? 0x00282C34 : 0x005A626E;
            if (x >= 10 && x <= 21 && y >= 5 && y <= 14 && (x % 3 == 0 || y == 5 || y == 14)) dcol = 0x00101216;
            if (x >= 23 && x <= 26 && y >= 15 && y <= 19) dcol = 0x00FFAA00;
            br_wall_tex[3][x][y] = dcol;
            unsigned int bcol = ((x % 4 == 0) && (y % 4 != 0)) ? 0x00B8A238 : 0x00C8B850;
            if (y >= 29) bcol = 0x005C4A24;
            if (x >= 5 && x <= 26 && y >= 5 && y <= 14) {
                bcol = (x == 5 || x == 26 || y == 5 || y == 14) ? 0x00FFFFFF : 0x00DD1111;
                if (y >= 7 && y <= 12 && (x == 8 || ((y == 7 || y == 9 || y == 12) && x >= 8 && x <= 10))) bcol = 0x00FFFFFF;
                if (y >= 7 && y <= 12 && ((x - 12 == y - 7 && x <= 15) || (15 - x == y - 7 && x >= 12))) bcol = 0x00FFFFFF;
                if (y >= 7 && y <= 12 && (x == 18 || ((y == 7 || y == 12) && x >= 17 && x <= 19))) bcol = 0x00FFFFFF;
                if (y >= 7 && y <= 12 && ((y == 7 && x >= 21 && x <= 24) || (x == 22 || x == 23))) bcol = 0x00FFFFFF;
            }
            br_wall_tex[4][x][y] = bcol;
            unsigned int ecol = (x < 3 || x > 28 || y < 3 || y > 28) ? 0x00181818 : 0x00145522;
            if (x >= 10 && x <= 21 && y >= 10 && y <= 21) ecol = 0x0000FF44;
            br_wall_tex[5][x][y] = ecol;
            int mortar = (y % 8 == 0) || (((y / 8) & 1) ? (x % 16 == 8) : (x % 16 == 0));
            unsigned int c6 = mortar ? 0x00101015 : (((x + y) & 1) ? 0x00645248 : 0x0052423A);
            if ((x == y && x > 6 && x < 25) || (x + y == 31 && x > 10 && x < 22)) c6 = 0x000A0A0E;
            br_wall_tex[6][x][y] = c6;
            unsigned int c7 = (x < 2 || x > 29 || y < 2 || y > 29) ? 0x00101824 : 0x00243248;
            if (y == 15 || y == 16) c7 = 0x0000FFFF;
            if ((x == 8 || x == 23) && (y > 6 && y < 25)) c7 = 0x000088FF;
            br_wall_tex[7][x][y] = c7;
            unsigned int c8w = (x < 2 || x > 29 || y < 2 || y > 29) ? 0x00303844 : 0x00184878;
            if ((x + y) % 10 == 0 && x > 3 && x < 28 && y > 3 && y < 28) c8w = 0x0066CCFF;
            br_wall_tex[8][x][y] = c8w;
            unsigned int c9w = (x < 3 || x > 28 || y < 3 || y > 28) ? 0x00885500 : (((x + y) & 1) ? 0x00FFDD22 : 0x00DDA000);
            if (x >= 12 && x <= 19 && y >= 12 && y <= 19) c9w = 0x00EE1122;
            br_wall_tex[9][x][y] = c9w;
            unsigned int c10w = (x < 2 || x > 29 || y < 2 || y > 29) ? 0x00181028 : 0x00381458;
            if ((x >= 13 && x <= 18) || (y >= 13 && y <= 18)) c10w = ((x + y) & 1) ? 0x00FF00FF : 0x0000FFFF;
            br_wall_tex[10][x][y] = c10w;
            unsigned int c11w = 0x00141820;
            if (x >= 7 && x <= 24 && y >= 6 && y <= 30) {
                c11w = (y == 12 || y == 24) ? 0x0022262E : ((x < 12) ? 0x0044AA22 : 0x00287714);
                if (x >= 13 && x <= 18 && y >= 15 && y <= 21) c11w = ((x + y) & 1) ? 0x00FFFF00 : 0x00CC1100;
            }
            br_wall_tex[11][x][y] = c11w;
            br_wall_tex[12][x][y] = 0x000A1428;

            // 13..16: Subtelnie rozniace sie tekstury tajnych blokow bez kolizji (17..20)
            br_wall_tex[13][x][y] = ((x == 11 && y >= 10 && y <= 14) || (x == 12 && y >= 13 && y <= 16)) ? 0x00242026 : br_wall_tex[1][x][y];
            br_wall_tex[14][x][y] = (y > 20 && ((x * 5 + y) % 4 == 0)) ? 0x001E5A28 : br_wall_tex[2][x][y];
            br_wall_tex[15][x][y] = ((x == 15 || x == 16) && y >= 13 && y <= 18) ? 0x0000B8CC : br_wall_tex[7][x][y];
            br_wall_tex[16][x][y] = (x >= 13 && x <= 18 && y >= 13 && y <= 18) ? 0x00B81828 : br_wall_tex[9][x][y];

            for (int t = 1; t <= 16; t++)
                br_wall_tex_dark[t][x][y] = (br_wall_tex[t][x][y] >> 1) & 0x007F7F7F;
        }
    }

    for (int id = 0; id < 36; id++)
        for (int x = 0; x < 32; x++)
            for (int y = 0; y < 32; y++)
                br_spr_tex[id][x][y] = 0;

    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            // Czarna cienka sylwetka Bytu Bacteria + swiecace biale oczy Smilera!
            if (y >= 2 && y <= 30 && ((x >= 13 && x <= 18) || (y >= 10 && y <= 13 && x >= 6 && x <= 25) || (y >= 18 && y <= 20 && x >= 8 && x <= 23)))
                br_spr_tex[0][x][y] = 0x000A0A0E;
            if (y == 6 && (x == 14 || x == 17)) br_spr_tex[0][x][y] = 0x00FFFFFF;
            if (y == 8 && x >= 13 && x <= 18) br_spr_tex[0][x][y] = 0x00FFFFFF;

            // 1: Bacteria (wysoki czarny splatany byt z dlugimi ramionami)
            if ((x == 14 || x == 17) && y >= 1 && y <= 30) br_spr_tex[1][x][y] = 0x0008080A;
            if ((y == 7 || y == 13 || y == 19) && x >= 5 && x <= 26) br_spr_tex[1][x][y] = 0x000C0C10;
            if ((x == 6 || x == 25) && y >= 13 && y <= 27) br_spr_tex[1][x][y] = 0x0008080A;
            if (y == 3 && (x == 14 || x == 17)) br_spr_tex[1][x][y] = 0x00FF2222;

            // 2: Skin-Stealer (blady humanoid o wydluzonych konczynach)
            if (y >= 3 && y <= 9 && x >= 12 && x <= 19) br_spr_tex[2][x][y] = (y == 5 && (x == 14 || x == 17)) ? 0x00FFFFFF : 0x00C8B8A8;
            else if (y >= 10 && y <= 22 && x >= 10 && x <= 21) br_spr_tex[2][x][y] = 0x00B8A898;
            else if (y >= 23 && y <= 31 && ((x >= 10 && x <= 13) || (x >= 18 && x <= 21))) br_spr_tex[2][x][y] = 0x00988878;
            if (y >= 11 && y <= 24 && (x == 8 || x == 23)) br_spr_tex[2][x][y] = 0x00B8A898;

            if (y >= 18 && y <= 29 && x >= 9 && x <= 22) br_spr_tex[3][x][y] = ((x >= 14 && x <= 17 && y >= 20 && y <= 27) || (y >= 22 && y <= 25 && x >= 11 && x <= 20)) ? 0x00EE1111 : 0x00EEEEEE;
            if (y >= 19 && y <= 29 && x >= 8 && x <= 23) br_spr_tex[4][x][y] = (y == 22 || y == 26) ? 0x00FFAA00 : 0x00335522;
            if ((y >= 16 && y <= 23 && x >= 11 && x <= 20) || (y >= 24 && y <= 29 && x >= 14 && x <= 17) || (y >= 28 && y <= 30 && x >= 11 && x <= 20)) br_spr_tex[5][x][y] = 0x00FFDD00;

            // NPC 6: STARY KTORY POSZEDL PO MLEKO (koszula w krate, wasy i bialy karton mleka w rece!)
            if (y >= 2 && y <= 4 && x >= 11 && x <= 20) br_spr_tex[6][x][y] = 0x00777788;
            else if (y >= 5 && y <= 11 && x >= 11 && x <= 20) {
                unsigned int fc = 0x00FFCC99;
                if (y == 6 && (x == 13 || x == 18)) fc = 0x00000000;
                else if (y == 9 && x >= 13 && x <= 18) fc = 0x00665544;
                br_spr_tex[6][x][y] = fc;
            }
            else if (y >= 12 && y <= 22 && x >= 8 && x <= 23)
                br_spr_tex[6][x][y] = ((x + y) % 4 == 0) ? 0x00CC3333 : 0x00335588;
            else if (y >= 23 && y <= 31 && ((x >= 10 && x <= 14) || (x >= 17 && x <= 21)))
                br_spr_tex[6][x][y] = 0x00223355;
            // Bialo-niebieski karton mleka w prawej rece Starego!
            if (y >= 13 && y <= 20 && x >= 23 && x <= 28)
                br_spr_tex[6][x][y] = (y >= 16 && y <= 18) ? 0x002288FF : 0x00FFFFFF;
int dx = x - 16, dy = y - 16, d2 = dx * dx + dy * dy;
if (d2 <= 36) br_spr_tex[7][x][y] = (d2 <= 12) ? 0x00FFFFFF : 0x00FF6600;
for (int py = 12; py <= 29; py++) {
    int cx = 24 - ((py - 12) * 16) / 17;
    for (int dx = -2; dx <= 2; dx++) {
        int px_i = cx + dx;
        if (px_i >= 2 && px_i <= 29) {
            unsigned int col = (dx == 0) ? 0x00D8E2EE : ((dx == -1 || dx == 1) ? 0x008A96A4 : 0x0048525E);
            if (py <= 14 || py >= 27) col = 0x00586472;
            br_spr_tex[8][px_i][py] = col;
        }
    }
}
if (y >= 16 && y <= 29 && x >= 7 && x <= 24) br_spr_tex[9][x][y] = (y == 16 || y == 29 || x == 7 || x == 24) ? 0x00222834 : ((y >= 20 && y <= 25 && x >= 10 && x <= 21) ? (((x + y) & 1) ? 0x00FF00FF : 0x0000FFFF) : 0x00485468);
if (d2 <= 36) br_spr_tex[10][x][y] = (d2 <= 12) ? 0x00FFFFFF : 0x0000FFFF;
if (y >= 11 && y <= 14 && x >= 13 && x <= 19) { br_spr_tex[11][x][y] = 0x00FFCC00; br_spr_tex[12][x][y] = 0x00CCCCCC; br_spr_tex[13][x][y] = 0x0000FFFF; }
if (y >= 15 && y <= 27 && x >= 10 && x <= 21) {
br_spr_tex[11][x][y] = ((x % 3 == 0 || y % 3 == 0)) ? 0x00183818 : 0x00338833;
br_spr_tex[12][x][y] = (y >= 19 && y <= 22) ? 0x00FFAA00 : 0x00CC2211;
br_spr_tex[13][x][y] = ((x + y) & 1) ? 0x00FF00FF : 0x002244AA;
}
// 19=Kamizelka, 20=Pancerz Tytanowy, 21=Epicka Skrzynia
if (y >= 13 && y <= 28 && x >= 8 && x <= 23 && !(y <= 16 && x >= 13 && x <= 18))
br_spr_tex[19][x][y] = (x == 8 || x == 23 || y == 28) ? 0x00102855 : ((y == 20 || y == 24) ? 0x0066CCFF : 0x002277EE);
if (y >= 11 && y <= 29 && x >= 6 && x <= 25 && !(y <= 15 && x >= 13 && x <= 18))
br_spr_tex[20][x][y] = (x <= 7 || x >= 24 || y >= 28) ? 0x00FFCC00 : ((x >= 13 && x <= 18 && y >= 19 && y <= 23) ? 0x0000FFFF : 0x007722CC);
if (y >= 14 && y <= 30 && x >= 5 && x <= 26)
br_spr_tex[21][x][y] = (y <= 16 || y >= 28 || x <= 7 || x >= 24) ? 0x00FFDD00 : ((x >= 13 && x <= 18 && y >= 19 && y <= 24) ? (((x + y) & 1) ? 0x0000FFFF : 0x00FF00FF) : ((y == 21 || y == 22) ? 0x00FFAA00 : 0x00481478));
}
}

    // Klatki animacji ataku potworow Backrooms (14=Smiler Atak, 15=Bacteria Atak, 16=SkinStealer Atak)
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        // 14: Smiler Atak (pelna czarna sylwetka + swiecace oczy i wielki usmiech)
        if (y >= 2 && y <= 30 && ((x >= 11 && x <= 20) || (y >= 10 && y <= 14 && x >= 5 && x <= 26) || (y >= 18 && y <= 21 && x >= 7 && x <= 24)))
            br_spr_tex[14][x][y] = 0x00101018;
        if (y >= 5 && y <= 7 && ((x >= 12 && x <= 14) || (x >= 17 && x <= 19))) br_spr_tex[14][x][y] = 0x00FFFFFF;
        if (y >= 9 && y <= 11 && x >= 11 && x <= 20) br_spr_tex[14][x][y] = ((x + y) & 1) ? 0x00FF2222 : 0x00FFFFFF;

        // 15: Bacteria Atak (szeroko rozlozone czarne ramiona + czerwone oczy)
        if (y >= 1 && y <= 31 && ((x >= 12 && x <= 19) || (y >= 6 && y <= 9 && x >= 2 && x <= 29) || (y >= 14 && y <= 17 && x >= 3 && x <= 28)))
            br_spr_tex[15][x][y] = 0x00121218;
        if ((x <= 4 || x >= 27) && y >= 6 && y <= 24) br_spr_tex[15][x][y] = 0x00CC1111;
        if (y == 3 && (x == 13 || x == 18)) br_spr_tex[15][x][y] = 0x00FFFF00;

        // 16: Skin-Stealer Atak (szerokie ramiona ze szponami)
        if (y >= 2 && y <= 9 && x >= 11 && x <= 20) br_spr_tex[16][x][y] = (y == 5 && (x == 13 || x == 18)) ? 0x00FF2222 : 0x00D8C8B8;
        if (y >= 10 && y <= 23 && x >= 9 && x <= 22) br_spr_tex[16][x][y] = 0x00C8B8A8;
        if (y >= 24 && y <= 31 && ((x >= 10 && x <= 13) || (x >= 18 && x <= 21))) br_spr_tex[16][x][y] = 0x00988878;
        if (y >= 9 && y <= 16 && ((x >= 4 && x <= 8) || (x >= 23 && x <= 27))) br_spr_tex[16][x][y] = 0x00EE2222;
    }

const unsigned int p_outer[5] = {0x00FFAA00, 0x0000AA22, 0x00CC1111, 0x000088FF, 0x00AA00FF};
const unsigned int p_inner[5] = {0x00FFFF44, 0x0044FF66, 0x00FF5544, 0x0044FFFF, 0x00FF66FF};
for (int p = 0; p < 5; p++)
for (int y = 0; y < 32; y++)
for (int x = 0; x < 32; x++) {
int dx = (x - 16) * 2, dy = y - 16, d2 = dx * dx + dy * dy;
if (d2 <= 210) {
if (d2 <= 32) br_spr_tex[14 + p][x][y] = 0x00FFFFFF;
else if (d2 <= 115) br_spr_tex[14 + p][x][y] = ((x + y) & 1) ? p_inner[p] : p_outer[p];
else if ((x + y) % 3 != 0) br_spr_tex[14 + p][x][y] = p_outer[p];
}
}
for (int id = 0; id < 36; id++) {
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        // 22: Bandaz medyczny
        if (y >= 17 && y <= 28 && x >= 9 && x <= 22) br_spr_tex[22][x][y] = (y == 20 || y == 25) ? 0x00CCCCCC : ((x >= 14 && x <= 17 && y >= 21 && y <= 24) ? 0x00EE1111 : 0x00FFFFFF);
        // 23: Woda Migdalowa (Almond Water - blekitna butelka z zielona etykieta)
        if ((y >= 12 && y <= 15 && x >= 14 && x <= 17) || (y >= 16 && y <= 29 && x >= 10 && x <= 21))
            br_spr_tex[23][x][y] = (y <= 15) ? 0x00EEEEEE : ((y >= 20 && y <= 24) ? 0x0044DD88 : 0x0066CCFF);
        // 24: Racja Zywnosciowa (zloty/brazowy pakiet energetyczny)
        if (y >= 17 && y <= 28 && x >= 8 && x <= 23)
            br_spr_tex[24][x][y] = (y == 17 || y == 28 || x == 8 || x == 23) ? 0x00885511 : ((y == 22 || y == 23) ? 0x00EE2222 : 0x00FFAA22);
        // 25: Bateria alkaliczna (czarno-zlota z biegunem +)
        if ((y >= 14 && y <= 16 && x >= 14 && x <= 17) || (y >= 17 && y <= 29 && x >= 11 && x <= 20))
            br_spr_tex[25][x][y] = (y <= 16) ? 0x00CCCCCC : ((y <= 21) ? 0x00FFAA00 : 0x00181C24);
    }

    // Nowe potwory Backrooms (4=Partygoer na Lvl 2+, 5=Shadow Hound na Lvl 3+) oraz ich klatki ataku (17, 18)
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        br_spr_tex[4][x][y] = 0;
        br_spr_tex[5][x][y] = 0;
        br_spr_tex[17][x][y] = 0;
        br_spr_tex[18][x][y] = 0;

        // 4: Partygoer (zolty humanoid z czerwonym usmiechem i oczami)
        if (y >= 2 && y <= 10 && x >= 11 && x <= 20) {
            unsigned int yc = 0x00DDBB22;
            if (y == 5 && (x == 13 || x == 18)) yc = 0x00CC1111;
            if (y == 8 && x >= 13 && x <= 18) yc = 0x00CC1111;
            br_spr_tex[4][x][y] = yc;
        } else if (y >= 11 && y <= 23 && x >= 9 && x <= 22) {
            br_spr_tex[4][x][y] = 0x00CCAA18;
        } else if (y >= 24 && y <= 31 && ((x >= 10 && x <= 13) || (x >= 18 && x <= 21))) {
            br_spr_tex[4][x][y] = 0x00AA8810;
        }
        if (y >= 12 && y <= 22 && (x == 7 || x == 24)) br_spr_tex[4][x][y] = 0x00CCAA18;

        // 17: Partygoer Atak (uniesione ramiona i wielki czerwony usmiech)
        if (y >= 2 && y <= 10 && x >= 10 && x <= 21) {
            unsigned int yc = 0x00EECC28;
            if (y == 5 && (x == 13 || x == 18)) yc = 0x00FF0000;
            if (y >= 7 && y <= 9 && x >= 12 && x <= 19) yc = 0x00FF0000;
            br_spr_tex[17][x][y] = yc;
        } else if (y >= 11 && y <= 23 && x >= 8 && x <= 23) {
            br_spr_tex[17][x][y] = 0x00CCAA18;
        } else if (y >= 24 && y <= 31 && ((x >= 10 && x <= 13) || (x >= 18 && x <= 21))) {
            br_spr_tex[17][x][y] = 0x00AA8810;
        }
        if (y >= 5 && y <= 15 && (x <= 6 || x >= 25)) br_spr_tex[17][x][y] = 0x00EECC28;

        // 5: Shadow Hound (czworonozny ogar cienia)
        if (y >= 15 && y <= 24 && x >= 6 && x <= 25) br_spr_tex[5][x][y] = 0x0014141C;
        if (y >= 12 && y <= 18 && x >= 20 && x <= 28) br_spr_tex[5][x][y] = 0x001A1A24;
        if (y == 14 && (x == 24 || x == 26)) br_spr_tex[5][x][y] = 0x00FF2222;
        if (y >= 25 && y <= 31 && ((x >= 7 && x <= 10) || (x >= 21 && x <= 24))) br_spr_tex[5][x][y] = 0x000E0E14;

        // 18: Shadow Hound Atak (skok z otwarta paszcza)
        if (y >= 9 && y <= 21 && x >= 5 && x <= 27) br_spr_tex[18][x][y] = 0x00181822;
        if (y == 11 && (x == 23 || x == 26)) br_spr_tex[18][x][y] = 0x00FFFF00;
        if (y >= 14 && y <= 17 && x >= 23 && x <= 28) br_spr_tex[18][x][y] = 0x00EE1111;
        if (y >= 22 && y <= 30 && ((x >= 6 && x <= 9) || (x >= 22 && x <= 25))) br_spr_tex[18][x][y] = 0x000E0E14;

        // 13: Drut miedziany (zwoj drutu)
        br_spr_tex[13][x][y] = 0;
        int d_w = (x - 16) * (x - 16) + (y - 22) * (y - 22);
        if (d_w >= 20 && d_w <= 64) br_spr_tex[13][x][y] = ((x + y) & 1) ? 0x00DD7733 : 0x00AA5522;

        // 21: Kanister z olejem do lampy
        br_spr_tex[21][x][y] = 0;
        if (y >= 15 && y <= 29 && x >= 10 && x <= 21)
            br_spr_tex[21][x][y] = (y == 15 || y == 29 || x == 10 || x == 21) ? 0x00333844 : ((y >= 20 && y <= 23) ? 0x00FFAA00 : 0x00222630);
    }


    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        br_spr_tex[26][x][y] = 0; br_spr_tex[27][x][y] = 0; br_spr_tex[28][x][y] = 0;
        br_spr_tex[29][x][y] = 0; br_spr_tex[30][x][y] = 0;

        // 26: Stol Rzemieslniczy (brazowy blat + narzedzia)
        if (y >= 16 && y <= 19 && x >= 4 && x <= 27) br_spr_tex[26][x][y] = 0x00A87438;
        if (y >= 20 && y <= 31 && ((x >= 6 && x <= 9) || (x >= 22 && x <= 25))) br_spr_tex[26][x][y] = 0x006E4820;
        if (y >= 13 && y <= 15 && x >= 9 && x <= 16) br_spr_tex[26][x][y] = 0x00CCCCCC;

        // 27: Garnek do gotowania (czarny kociolek nad ogniem)
        if (y >= 18 && y <= 27 && x >= 9 && x <= 22) br_spr_tex[27][x][y] = (y == 18) ? 0x00888899 : 0x0022262E;
        if (y >= 28 && y <= 31 && x >= 10 && x <= 21) br_spr_tex[27][x][y] = ((x + y) & 1) ? 0x00FF5500 : 0x00FFFF00;

        // 28: Cieply Posilek / Zupa (miska z para)
        if (y >= 21 && y <= 28 && x >= 9 && x <= 22) br_spr_tex[28][x][y] = (y <= 23) ? 0x00FFAA22 : 0x00DDDDDD;
        if ((x == 13 || x == 18) && y >= 14 && y <= 19 && ((x + y) & 1)) br_spr_tex[28][x][y] = 0x00FFFFFF;

        // 29: Namiot (duzy zielono-zolty namiot ekspedycyjny)
        int half = (y - 6) / 2;
        if (y >= 6 && y <= 30 && x >= 16 - half && x <= 16 + half) {
            br_spr_tex[29][x][y] = (y >= 18 && x >= 13 && x <= 19) ? 0x00101418 : (((x + y) & 1) ? 0x00228833 : 0x0033AA44);
        }

        // 30: Barykada (krzyzujace sie deski i metalowe wzmocnienia)
        if (y >= 10 && y <= 31 && x >= 2 && x <= 29) {
            if (y == 14 || y == 15 || y == 23 || y == 24 || x == 6 || x == 7 || x == 24 || x == 25)
                br_spr_tex[30][x][y] = ((x + y) & 1) ? 0x00885522 : 0x006E4218;
            if ((x == y || x + y == 31) && y >= 12 && y <= 28)
                br_spr_tex[30][x][y] = 0x0078828E;
        }
    }


    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        br_spr_tex[32][x][y] = 0; br_spr_tex[33][x][y] = 0; br_spr_tex[34][x][y] = 0; br_spr_tex[35][x][y] = 0;
        // 32: Surowe Mieso (czerwony stek z biala koscia)
        if (y >= 18 && y <= 27 && x >= 8 && x <= 23)
            br_spr_tex[32][x][y] = (x >= 19 && y >= 21 && y <= 24) ? 0x00FFFFFF : (((x + y) & 1) ? 0x00DD2233 : 0x00BB1828);
        // 33: Pieczone Mieso (zloto-brazowy stek)
        if (y >= 18 && y <= 27 && x >= 8 && x <= 23)
            br_spr_tex[33][x][y] = (x >= 19 && y >= 21 && y <= 24) ? 0x00EEEEEE : (((x + y) & 1) ? 0x00A85818 : 0x00884410);
        // 34: Kly potwora (dwa ostre biale kly)
        if (y >= 16 && y <= 28 && ((x >= 11 && x <= 13 && y - 16 >= x - 11) || (x >= 18 && x <= 20 && y - 16 >= 20 - x)))
            br_spr_tex[34][x][y] = (y <= 19) ? 0x00FFFFFF : 0x00E8DEC0;
        // 35: Futro bestii (ciemne geste futro)
        if (y >= 17 && y <= 28 && x >= 7 && x <= 24)
            br_spr_tex[35][x][y] = ((x * 3 + y) & 1) ? 0x004A3828 : 0x002E2218;
        // 3: Ognisko (polana drewna + plomien)
        br_spr_tex[3][x][y] = 0;
        if (y >= 26 && y <= 30 && x >= 6 && x <= 25) br_spr_tex[3][x][y] = 0x006E4218;
        if (y >= 15 && y <= 26 && x >= 10 && x <= 21 && ((x - 16)*(x - 16) + (y - 23)*(y - 23) <= 36))
            br_spr_tex[3][x][y] = (y >= 21) ? 0x00FFFF00 : 0x00FF4400;
    }


    for (int id = 0; id < 36; id++) {
        int bx0 = 31, bx1 = 0, by0 = 31, by1 = 0;
        for (int x = 0; x < 32; x++)
            for (int y = 0; y < 32; y++)
                if (br_spr_tex[id][x][y] != 0) {
                    if (x < bx0) bx0 = x; if (x > bx1) bx1 = x;
                    if (y < by0) by0 = y; if (y > by1) by1 = y;
                }
        if (bx0 > bx1) { bx0 = 0; bx1 = 31; by0 = 0; by1 = 31; }
        br_spr_x0[id] = bx0; br_spr_x1[id] = bx1; br_spr_y0[id] = by0; br_spr_y1[id] = by1;
    }

    int x0 = 31, x1 = 0, y0 = 31, y1 = 0;
for (int x = 0; x < 32; x++)
for (int y = 0; y < 32; y++)
if (br_spr_tex[id][x][y] != 0) {
if (x < x0) x0 = x; if (x > x1) x1 = x;
if (y < y0) y0 = y; if (y > y1) y1 = y;
}
if (x0 > x1) { x0 = 0; x1 = 31; y0 = 0; y1 = 31; }
br_spr_x0[id] = x0; br_spr_x1[id] = x1; br_spr_y0[id] = y0; br_spr_y1[id] = y1;
}
}
static unsigned int br_rng = 1337;
static int br_rand(int min, int max)
{
br_rng = br_rng * 1664525U + 1013904223U;
return min + (int)((br_rng >> 8) % (unsigned int)(max - min + 1));
}
static int br_prompt_map_size(int* out_dim)
{
const char* opts[5] = {
"1. MALA ARENA (16x16 - Szybkie starcia)",
"2. SREDNIA ARENA (24x24 - Taktyczna)",
"3. KLASYCZNA ARENA (32x32 - Standard)",
"4. DUZA ARENA (48x48 - Rozbudowana)",
"5. OGROMNA ARENA (64x64 - Z tajnymi pokojami)"
};
const int dims[5] = {16, 24, 32, 48, 64};
int sel = 2;
int act = tex_window_dialog("WYBIERZ WIELKOSC MAPY (16x16 - 64x64)", opts, 0, 5, &sel);
if (act != 1) return 0;
*out_dim = dims[sel];
return 1;
}
// Dynamiczny generator areny Deathmatch dostosowujacy sie do dowolnego rozmiaru (16..64)
static void br_build_deathmatch_arena(int dim)
{
if (dim < 16) dim = 16;
if (dim > 64) dim = 64;
br_cur_w = dim;
br_cur_h = dim;
br_reset_doors();
for (int x = 0; x < BR_MAX_W; x++)
for (int y = 0; y < BR_MAX_H; y++)
br_map[x][y] = (x == 0 || y == 0 || x >= dim - 1 || y >= dim - 1) ? 1 : 0;
int mid = dim / 2;
int q1 = dim / 4;
int q3 = dim - 1 - q1;
// Centralny pawilon z drzwiami i epickimi skrzyniami
for (int i = q1; i <= q3; i++) {
if (i != mid && i != mid - 1) {
br_map[i][q1] = 2; br_map[i][q3] = 2;
br_map[q1][i] = 7; br_map[q3][i] = 7;
}
}
br_map[mid][q1] = 3; br_map[mid][q3] = 3;
br_map[q1][mid] = 3; br_map[q3][mid] = 3;
// Kolumny, beczki i kolorowe teleporty w rogach
br_map[q1 + 2][q1 + 2] = 9; br_map[q3 - 2][q3 - 2] = 9;
br_map[q1 + 2][q3 - 2] = 11; br_map[q3 - 2][q1 + 2] = 11;
br_map[2][mid - 1] = 12; br_map[dim - 3][mid] = 12;
br_map[mid - 1][2] = 13; br_map[mid][dim - 3] = 13;
// Tajny pokoj za sciana bez kolizji (dla map >= 24)
if (dim >= 24) {
for (int x = 1; x <= 5; x++) { br_map[x][1] = 2; br_map[x][5] = 2; }
for (int y = 1; y <= 5; y++) { br_map[1][y] = 2; br_map[5][y] = 2; }
br_map[3][5] = 18; // Tajna sciana bez kolizji!
br_map[2][2] = 0; br_map[3][2] = 0; br_map[4][2] = 0;
br_map[2][3] = 0; br_map[3][3] = 0; br_map[4][3] = 0;
br_map[2][4] = 0; br_map[3][4] = 0; br_map[4][4] = 0;
}
for (int i = 0; i < BR_MAX_ENT; i++) br_ents[i].active = 0;
for (int i = 0; i < BR_MAX_PROJ; i++) br_projs[i].active = 0;
int far_sp = dim - 4;
br_ents[0] = (BREntity){1, 1, 1, far_sp * 256 + 128, far_sp * 256 + 128, 100, 100, 92, 0, 0, 0, 0};
int idx = 1;
br_ents[idx++] = (BREntity){1, 1, 21, mid * 256 + 128, mid * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
br_ents[idx++] = (BREntity){1, 1, 20, (mid - 1) * 256 + 128, (mid - 1) * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
br_ents[idx++] = (BREntity){1, 1, 19, (q1 + 1) * 256 + 128, mid * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
br_ents[idx++] = (BREntity){1, 1, 19, (q3 - 1) * 256 + 128, mid * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
br_ents[idx++] = (BREntity){1, 1, 3,  mid * 256 + 128, (q1 + 1) * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
br_ents[idx++] = (BREntity){1, 1, 4,  mid * 256 + 128, (q3 - 1) * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
br_ents[idx++] = (BREntity){1, 1, 8,  2 * 256 + 128, far_sp * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
br_ents[idx++] = (BREntity){1, 1, 8,  far_sp * 256 + 128, 2 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
if (dim >= 24) {
br_ents[idx++] = (BREntity){1, 1, 21, 3 * 256 + 128, 3 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
br_ents[idx++] = (BREntity){1, 1, 20, 4 * 256 + 128, 3 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
}
}
static void br_build_dungeon(int level)
{
br_cur_w = 32;
br_cur_h = 32;
br_reset_doors();
br_rng = (unsigned int)(level * 9157 + 421);
for (int x = 0; x < BR_MAX_W; x++)
for (int y = 0; y < BR_MAX_H; y++)
br_map[x][y] = (x == 0 || y == 0 || x >= br_cur_w - 1 || y >= br_cur_h - 1) ? 1 : (((x + y) % 5 == 0) ? 4 : ((level % 2 == 0) ? 2 : 1));
int rooms[5][2] = {{2, 5}, {7, 11}, {13, 17}, {19, 23}, {25, 29}};
for (int r = 0; r < 5; r++) {
int x0 = rooms[r][0], x1 = rooms[r][1], y0 = (r == 4) ? 10 : 12, y1 = (r == 4) ? 21 : 19;
for (int x = x0; x <= x1; x++) for (int y = y0; y <= y1; y++) br_map[x][y] = 0;
}
int door_xs[4] = {6, 12, 18, 24};
for (int d = 0; d < 4; d++) { br_map[door_xs[d]][15] = 3; br_map[door_xs[d]][16] = 3; }
br_map[15][13] = 4; br_map[15][18] = 4; br_map[26][12] = 4; br_map[26][19] = 4;
br_map[29][15] = 5; br_map[29][16] = 5;
for (int i = 0; i < BR_MAX_ENT; i++) br_ents[i].active = 0;
for (int i = 0; i < BR_MAX_PROJ; i++) br_projs[i].active = 0;
int idx = 0, boss_hp = 850 + level * 250;
br_ents[idx++] = (BREntity){1, 1, 6, 27 * 256 + 128, 15 * 256 + 128, boss_hp, boss_hp, 110, 0, 0, 12, 0};
int per_room = 2 + level; if (per_room > 7) per_room = 7;
for (int r = 1; r < 5; r++) {
int x0 = rooms[r][0] + 1, x1 = rooms[r][1] - 1;
for (int e = 0; e < per_room && idx < BR_MAX_ENT - 10; e++) {
int gx = br_rand(x0, x1), gy = br_rand(13, 18);
if (br_map[gx][gy] != 0) continue;
int tp = br_rand(0, level >= 2 ? 2 : 1);
int hp = (tp == 0) ? (40 + level * 10) : (tp == 1 ? (70 + level * 15) : (115 + level * 20));
br_ents[idx++] = (BREntity){1, 1, tp, gx * 256 + 128, gy * 256 + 128, hp, hp, 92, 0, 0, br_rand(10, 35), 0};
}
}
for (int r = 1; r < 5 && idx < BR_MAX_ENT; r++) {
int gx = rooms[r][0];
br_ents[idx++] = (BREntity){1, 1, 3, gx * 256 + 128, 13 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
br_ents[idx++] = (BREntity){1, 1, 4, gx * 256 + 128, 18 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
if (r == 1 && idx < BR_MAX_ENT) br_ents[idx++] = (BREntity){1, 1, 8, (gx + 1) * 256 + 128, 15 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
if (r == 2 && idx < BR_MAX_ENT) br_ents[idx++] = (BREntity){1, 1, 19, (gx + 1) * 256 + 128, 17 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
if (r == 3 && idx < BR_MAX_ENT) br_ents[idx++] = (BREntity){1, 1, 21, (gx + 1) * 256 + 128, 16 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
if (r == 4 && idx < BR_MAX_ENT) br_ents[idx++] = (BREntity){1, 1, 20, (gx + 1) * 256 + 128, 14 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
if (idx < BR_MAX_ENT) br_ents[idx++] = (BREntity){1, 1, 11 + br_rand(0, 2), (gx + 1) * 256 + 128, 14 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
}
}

static int br_can_move_to(int nx, int ny, int radius, int self_idx)
{
    int gx0 = (nx - radius) >> 8, gx1 = (nx + radius) >> 8;
    int gy0 = (ny - radius) >> 8, gy1 = (ny + radius) >> 8;
    for (int gx = gx0; gx <= gx1; gx++)
        for (int gy = gy0; gy <= gy1; gy++) {
            if (gx < 0 || gx >= br_cur_w || gy < 0 || gy >= br_cur_h) return 0;
            unsigned char mc = br_map[gx][gy];
            if (mc != 0 && !(mc >= 12 && mc <= 20) && !(mc == 3 && br_door_open[gx][gy] >= 180)) return 0;
        }
    for (int i = 0; i < BR_MAX_ENT; i++) {
        if (i == self_idx || !br_ents[i].active || !br_ents[i].alive) continue;
        if (br_ents[i].type >= 3 && br_ents[i].type != 6 && br_ents[i].type != 4 && br_ents[i].type != 5 && br_ents[i].type != 30) continue;
        int dx = nx - br_ents[i].x; if (dx < 0) dx = -dx;
        int dy = ny - br_ents[i].y; if (dy < 0) dy = -dy;
        int min_d = radius + br_ents[i].radius - 55;
        if (dx < min_d && dy < min_d) return 0;
    }
    return 1;
}

static int br_has_line_of_sight(int x0, int y0, int x1, int y1)
{
    for (int s = 1; s < 20; s++) {
        int gx = (x0 + ((x1 - x0) * s) / 20) >> 8;
        int gy = (y0 + ((y1 - y0) * s) / 20) >> 8;
        if (gx < 0 || gx >= br_cur_w || gy < 0 || gy >= br_cur_h) return 0;
        if (br_map[gx][gy] != 0) return 0;
    }
    return 1;
}

static void br_spawn_enemy_bullet(int sx, int sy, int tx, int ty, int dmg)
{
    int dx = tx - sx, dy = ty - sy;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int len = (adx > ady ? adx : ady) + ((adx < ady ? adx : ady) >> 1);
    if (len < 1) len = 1;
    for (int i = 0; i < BR_MAX_PROJ; i++)
        if (!br_projs[i].active) {
            br_projs[i] = (BRProjectile){1, 2, 7, sx, sy, (dx * 42) / len, (dy * 42) / len, dmg, 0, 0, 0};
            return;
        }
}

static void br_num_str(int val, char* out)
{
    int l = 0;
    if (val < 0) val = 0;
    if (val == 0) out[l++] = '0';
    else while (val > 0 && l < 10) { out[l++] = '0' + (val % 10); val /= 10; }
    for (int i = 0; i < l / 2; i++) { char t = out[i]; out[i] = out[l - 1 - i]; out[l - 1 - i] = t; }
    out[l] = 0;
}

static int br_prompt_ip_dialog(char out_ip_str[20], uint8_t out_ip[4])
{
    tex2d_rect(262, 290, 500, 150, 0x00142038);
    tex2d_rect(262, 290, 500, 30, 0x000055AA);
    draw_string(280, 298, "WPISZ ADRES IP HOSTA (np. 10.0.2.2):", 0x00FFFF00);
    draw_string(280, 405, "[ENTER] Polacz UDP 7777   [ESC] Anuluj", 0x00CCCCCC);
    int len = 0; while (out_ip_str[len] && len < 15) len++;
    while (1) {
        tex2d_rect(280, 340, 320, 34, 0x00081020);
        draw_string(292, 349, out_ip_str, 0x0000FF00);
        char k = 0; while ((k = sh_get_char()) == 0);
        if (k == 27) return 0;
        if (k == 10 || k == 13) { if (net_parse_ipv4(out_ip_str, out_ip)) return 1; }
        else if (k == 8 && len > 0) out_ip_str[--len] = 0;
        else if (len < 15 && ((k >= '0' && k <= '9') || k == '.')) { out_ip_str[len++] = k; out_ip_str[len] = 0; }
    }
}

static int br_start_gx = 3;
static int br_start_gy = 3;

typedef struct {
    char magic[4];
    unsigned char map_w, map_h, start_gx, start_gy;
    unsigned char map[BR_MAX_W][BR_MAX_H];
    unsigned char ent_type[BR_MAX_ENT];
    unsigned char ent_gx[BR_MAX_ENT];
    unsigned char ent_gy[BR_MAX_ENT];
} BRMapFile;

static int br_save_custom_map(const char* fname)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    static BRMapFile mf;
    mf.magic[0] = 'W'; mf.magic[1] = '3'; mf.magic[2] = 'D'; mf.magic[3] = '4';
    mf.map_w = (unsigned char)br_cur_w; mf.map_h = (unsigned char)br_cur_h;
    mf.start_gx = (unsigned char)br_start_gx; mf.start_gy = (unsigned char)br_start_gy;
    for (int x = 0; x < BR_MAX_W; x++)
        for (int y = 0; y < BR_MAX_H; y++) mf.map[x][y] = br_map[x][y];
    for (int i = 0; i < BR_MAX_ENT; i++) {
        if (br_ents[i].active) {
            mf.ent_type[i] = (unsigned char)(br_ents[i].type + 1);
            mf.ent_gx[i] = (unsigned char)(br_ents[i].x >> 8);
            mf.ent_gy[i] = (unsigned char)(br_ents[i].y >> 8);
        } else mf.ent_type[i] = 0;
    }
    return fat32_write_file(&global_vol, fname, (const unsigned char*)&mf, sizeof(BRMapFile));
}

static int br_load_custom_map(const char* fname)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    static unsigned char raw[4600];
    unsigned int rsz = 0;
    if (!fat32_read_file(&global_vol, fname, raw, sizeof(raw), &rsz)) return 0;
    if (rsz < 2400 || raw[0] != 'W' || raw[1] != '3' || raw[2] != 'D') return 0;
    br_reset_doors();
    for (int i = 0; i < BR_MAX_PROJ; i++) br_projs[i].active = 0;
    if (raw[3] == '4') {
        const BRMapFile* mf = (const BRMapFile*)raw;
        br_cur_w = (mf->map_w >= 16 && mf->map_w <= 64) ? mf->map_w : 48;
        br_cur_h = (mf->map_h >= 16 && mf->map_h <= 64) ? mf->map_h : 48;
        for (int x = 0; x < BR_MAX_W; x++)
            for (int y = 0; y < BR_MAX_H; y++) br_map[x][y] = mf->map[x][y];
        for (int i = 0; i < BR_MAX_ENT; i++) {
            if (mf->ent_type[i] > 0 && (8 + BR_MAX_W * BR_MAX_H + i) < (int)rsz) {
                int tp = mf->ent_type[i] - 1;
                int hp = (tp == 6) ? 950 : (tp == 2 ? 130 : (tp == 1 ? 80 : (tp == 0 ? 45 : 1)));
                br_ents[i] = (BREntity){1, 1, tp, mf->ent_gx[i] * 256 + 128, mf->ent_gy[i] * 256 + 128, hp, hp, tp == 6 ? 110 : 92, 0, 0, 15, 0};
            } else br_ents[i].active = 0;
        }
        br_start_gx = (mf->start_gx > 0 && mf->start_gx < br_cur_w - 1) ? mf->start_gx : 2;
        br_start_gy = (mf->start_gy > 0 && mf->start_gy < br_cur_h - 1) ? mf->start_gy : 2;
    } else {
        br_cur_w = 48; br_cur_h = 48;
        for (int x = 0; x < 48; x++)
            for (int y = 0; y < 48; y++) br_map[x][y] = raw[4 + x * 48 + y];
        for (int i = 0; i < BR_MAX_ENT; i++) br_ents[i].active = 0;
        br_start_gx = 3; br_start_gy = 15;
    }
    return 1;
}

static void br_map_editor(void)
{
    int cx = br_start_gx, cy = br_start_gy, brush = 1, tp_color = 0, ghost_type = 0;
    const char* tp_names[5] = {"[M] TP: ZOLTY", "[M] TP: ZIELONY", "[M] TP: CZERWONY", "[M] TP: NIEBIESKI", "[M] TP: FIOLETOWY"};
    const char* ghost_names[4] = {"[G] BEZ KOLIZJI: CEGLA", "[G] BEZ KOLIZJI: KAMIEN", "[G] BEZ KOLIZJI: CYBER", "[G] BEZ KOLIZJI: ZLOTO"};
    const char* item_names[4] = {"[F] ITEM: BANDAZ (+35 HP)", "[F] ITEM: POTKA SZYBKOSCI", "[F] ITEM: POTKA SILY (+50%)", "[F] ITEM: ZAKLOCACZ RADARU"};
    int item_pick = 0;
    const char* bnames[30] = {
        "[0] PODLOGA", "[1] CEGLA LOCHU", "[2] KAMIEN", "[3] DRZWI/KRATA",
        "[4] POCHODNIA", "[5] WINDA", "[6] STRAZNIK", "[7] STRZELEC",
        "[8] MUTANT", "[9] APTECZKA", "[Q] AMUNICJA", "[E] SKARB", "[B] BOSS WODZ",
        "[R] SKRZYNIA BRONI", "[T] PLAZMA GUN", "[Y] GRANAT HE", "[U] GRANAT NAPALM", "[I] GRANAT EMP",
        "[Z] SEKRETNY MUR", "[V] CYBER METAL", "[N] SZYBA PANCERNA",
        "[J] ZLOTY SKARBIEC", "[K] REAKTOR PLAZMY", "[L] BECZKA WYBUCHOWA", "[M] TELEPORT",
        "[P] KAMIZELKA +50", "[H] PANCERZ TYTAN +100", "[O] EPICKA SKRZYNIA", "[G] BLOK BEZ KOLIZJI", "[F] ITEM: BANDAZ/POTKA/JAM"
    };
    const int b_to_ent[30] = {-1,-1,-1,-1,-1,-1, 0, 1, 2, 3, 4, 5, 6, 8, 9, 11, 12, 13, -1, -1, -1, -1, -1, -1, -1, 19, 20, 21, -1, 22};
    const unsigned char b_to_wall[30] = {0, 1, 2, 3, 4, 5, 0,0,0,0,0,0,0,0,0,0,0,0, 6, 7, 8, 9, 10, 11, 12, 0, 0, 0, 17, 0};
    const char* status = "[WASD] Kursor | [SPACJA] Postaw | [X] Start | [C] Wyczysc | [F2/F3] Zapis | [ENTER] GRAJ";

    tex2d_cls(0x000C1220);
    while (1) {
        tex2d_rect(0, 0, 1024, 64, 0x00004488);
        char dim_s[16]; br_num_str(br_cur_w, dim_s);
        draw_string(16, 6, "WOLF3D EDYTOR", 0x00FFFF00);
        draw_string(132, 6, dim_s, 0x0000FF00);
        draw_string(154, 6, "x", 0x0000FF00);
        draw_string(164, 6, dim_s, 0x0000FF00);
        draw_string(192, 6, "| Element:", 0x00FFFF00);
        draw_string(280, 6, (brush == 24) ? tp_names[tp_color] : ((brush == 28) ? ghost_names[ghost_type] : ((brush == 29) ? item_names[item_pick] : bnames[brush])), 0x0000FF00);
        draw_string(16, 26, "[1-5/Z/V/N/J/K/L] Sciany  [M] Teleport(kolor)  [G] TajnyBlok  [6-8/B] Wrogowie  [9/Q/E] Przedm.", 0x00FFFFFF);
        draw_string(16, 44, "[R/T] Bron [Y/U/I] Granat [P/H] Zbroje [O] EpickaSkrz [X] Start [F2/F3] Zapis [ENTER] Graj", 0x0000FFFF);

        int cell = 640 / br_cur_w;
        int ox = (1024 - br_cur_w * cell) / 2, oy = 68;
        for (int y = 0; y < br_cur_h; y++)
            for (int x = 0; x < br_cur_w; x++) {
                unsigned char t = br_map[x][y];
                unsigned int c = 0x00141C2C;
                if (t == 1) c = 0x00665550; else if (t == 2) c = 0x00285538; else if (t == 3) c = 0x00FFAA00;
                else if (t == 4) c = 0x00AA4422; else if (t == 5) c = 0x0000DD44; else if (t == 6) c = 0x00886655;
                else if (t == 7) c = 0x0000AAAA; else if (t == 8) c = 0x003388DD; else if (t == 9) c = 0x00FFCC00;
                else if (t == 10) c = 0x00CC22FF; else if (t == 11) c = 0x0044CC22; else if (t == 12) c = 0x00FFFF00;
                else if (t == 13) c = 0x0000FF44; else if (t == 14) c = 0x00FF2222; else if (t == 15) c = 0x0000FFFF;
                else if (t == 16) c = 0x00FF00FF; else if (t >= 17 && t <= 20) c = 0x00557799;
                tex2d_rect(ox + x * cell, oy + y * cell, cell - 1, cell - 1, c);
            }
        draw_string(ox + br_start_gx * cell + 2, oy + br_start_gy * cell + 2, "P", 0x0000FFFF);
        for (int i = 0; i < BR_MAX_ENT; i++)
            if (br_ents[i].active) {
                int ex = br_ents[i].x >> 8, ey = br_ents[i].y >> 8, tp = br_ents[i].type;
                if (ex >= br_cur_w || ey >= br_cur_h) continue;
                const char* sym = (tp == 0) ? "S" : (tp == 1 ? "E" : (tp == 2 ? "M" : (tp == 3 ? "+" : (tp == 4 ? "A" : (tp == 5 ? "$" : (tp == 6 ? "B" : (tp == 8 ? "W" : (tp == 9 ? "Z" : (tp == 19 ? "V" : (tp == 20 ? "T" : (tp == 21 ? "E" : "G")))))))))));
draw_string(ox + ex * cell + 2, oy + ey * cell + 2, sym, 0x00FFFF00);
}
int kx = ox + cx * cell, ky = oy + cy * cell;
tex2d_rect(kx, ky, cell - 1, 2, 0x00FFFF00); tex2d_rect(kx, ky + cell - 3, cell - 1, 2, 0x00FFFF00);
tex2d_rect(kx, ky, 2, cell - 1, 0x00FFFF00); tex2d_rect(kx + cell - 3, ky, 2, cell - 1, 0x00FFFF00);
tex2d_rect(0, 736, 1024, 32, 0x00182438);
draw_string(16, 744, status, 0x0000FFFF);
char k = 0; while ((k = sh_get_char()) == 0);
if (k == 27 || k == 10 || k == 13) {
while (sh_get_char() != 0);
for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
return;
}
if ((k == 'w' || k == 'W' || k == 0x11) && cy > 1) cy--;
if ((k == 's' || k == 'S' || k == 0x12) && cy < br_cur_h - 2) cy++;
if ((k == 'a' || k == 'A' || k == 0x13) && cx > 1) cx--;
if ((k == 'd' || k == 'D' || k == 0x14) && cx < br_cur_w - 2) cx++;
if (k >= '0' && k <= '9') brush = k - '0';
if (k == 'q' || k == 'Q') brush = 10; if (k == 'e' || k == 'E') brush = 11;
if (k == 'b' || k == 'B') brush = 12; if (k == 'r' || k == 'R') brush = 13;
if (k == 't' || k == 'T') brush = 14; if (k == 'y' || k == 'Y') brush = 15;
if (k == 'u' || k == 'U') brush = 16; if (k == 'i' || k == 'I') brush = 17;
if (k == 'z' || k == 'Z') brush = 18; if (k == 'v' || k == 'V') brush = 19;
if (k == 'n' || k == 'N') brush = 20; if (k == 'j' || k == 'J') brush = 21;
if (k == 'k' || k == 'K') brush = 22; if (k == 'l' || k == 'L') brush = 23;
if (k == 'm' || k == 'M') { if (brush == 24) tp_color = (tp_color + 1) % 5; else brush = 24; }
if (k == 'p' || k == 'P') brush = 25; if (k == 'h' || k == 'H') brush = 26;
if (k == 'o' || k == 'O') brush = 27;
if (k == 'g' || k == 'G') { if (brush == 28) ghost_type = (ghost_type + 1) % 4; else brush = 28; }
        if (k == 'f' || k == 'F') { if (brush == 29) item_pick = (item_pick + 1) % 4; else brush = 29; }
if (k == 'x' || k == 'X') { br_map[cx][cy] = 0; br_start_gx = cx; br_start_gy = cy; status = "Ustawiono punkt startu gracza (P)!"; }
if (k == 'c' || k == 'C') {
for (int x = 0; x < BR_MAX_W; x++)
for (int y = 0; y < BR_MAX_H; y++)
br_map[x][y] = (x == 0 || y == 0 || x >= br_cur_w - 1 || y >= br_cur_h - 1) ? 1 : 0;
for (int i = 0; i < BR_MAX_ENT; i++) br_ents[i].active = 0;
status = "Wyczyszczono mape!";
}
if (k == ' ') {
if (cx == br_start_gx && cy == br_start_gy) { status = "Tu stoi gracz (P)!"; continue; }
for (int i = 0; i < BR_MAX_ENT; i++)
if (br_ents[i].active && (br_ents[i].x >> 8) == cx && (br_ents[i].y >> 8) == cy) br_ents[i].active = 0;
if (b_to_ent[brush] == -1) {
unsigned char wt = (brush == 24) ? (unsigned char)(12 + tp_color) : ((brush == 28) ? (unsigned char)(17 + ghost_type) : b_to_wall[brush]);
br_map[cx][cy] = (br_map[cx][cy] == wt) ? 0 : wt;
} else {
br_map[cx][cy] = 0;
int tp = (brush == 29) ? (22 + item_pick) : b_to_ent[brush];
int hp = (tp == 6) ? 950 : (tp == 2 ? 130 : (tp == 1 ? 80 : (tp == 0 ? 45 : 1)));
for (int i = 0; i < BR_MAX_ENT - 1; i++)
if (!br_ents[i].active) { br_ents[i] = (BREntity){1, 1, tp, cx * 256 + 128, cy * 256 + 128, hp, hp, tp == 6 ? 110 : 92, 0, 0, 15, 0}; break; }
}
} else if (k == 0x16) {
static char fn[16] = "MAPA1.W3D";
if (fs_file_dialog(1, "ZAPISZ MAPE WOLF3D (.W3D)", fn))
status = br_save_custom_map(fn) ? "SUKCES! Zapisano mape .W3D!" : "BLAD zapisu!";
tex2d_cls(0x000C1220);
} else if (k == 0x17) {
static char fn[16] = "MAPA1.W3D";
if (fs_file_dialog(0, "WCZYTAJ MAPE WOLF3D (.W3D)", fn)) {
if (br_load_custom_map(fn)) { cx = br_start_gx; cy = br_start_gy; status = "SUKCES! Wczytano mape!"; }
else status = "BLAD wczytywania pliku!";
}
tex2d_cls(0x000C1220);
}
}
}


static int br_inv_type[36]; // 0..8 = Pasek [1..9], 9..35 = Plecak [X]
static int br_inv_cnt[36];

static void br_inv_reset(void)
{
    for (int i = 0; i < 36; i++) { br_inv_type[i] = 0; br_inv_cnt[i] = 0; }
    br_inv_type[0] = 2;  br_inv_cnt[0] = 1; // Slot 1: Latarka (nieusuwalna)
    br_inv_type[1] = 23; br_inv_cnt[1] = 2; // Slot 2: 2x Woda Migdalowa
    br_inv_type[2] = 24; br_inv_cnt[2] = 2; // Slot 3: 2x Racja Zywnosciowa
    br_inv_type[3] = 11; br_inv_cnt[3] = 2; // Slot 4: 2x Flara swietlna
}

static int br_inv_give(int item_id, int amount)
{
    // Najpierw szukamy istniejacego stosu (dla granatow i przedmiotow >= 11)
    if (item_id >= 8) {
        for (int i = 0; i < 36; i++)
            if (br_inv_type[i] == item_id && br_inv_cnt[i] < 9) {
                br_inv_cnt[i] += amount;
                if (br_inv_cnt[i] > 9) br_inv_cnt[i] = 9;
                return 1;
            }
    } else {
        // Bron - jesli juz ja mamy, nie dublujemy tylko dajemy amunicje
        for (int i = 0; i < 36; i++)
            if (br_inv_type[i] == item_id && br_inv_cnt[i] > 0) return 1;
    }
    for (int i = 0; i < 36; i++)
        if (br_inv_type[i] == 0 || br_inv_cnt[i] <= 0) {
            br_inv_type[i] = item_id;
            br_inv_cnt[i] = (item_id < 8) ? 1 : (amount > 9 ? 9 : amount);
            return 1;
        }
    return 0;
}

static const char* br_slot_short(int id)
{
    if (id == 2)  return "LATA";
    if (id == 7)  return "WLOC";
    if (id == 8)  return "RURA";
    if (id == 9)  return "META";
    if (id == 10) return "POCH";
    if (id == 11) return "FLAR";
    if (id == 12) return "BUTL";
    if (id == 13) return "DRUT";
    if (id == 14) return "LAMP";
    if (id == 15) return "APTE";
    if (id == 16) return "TARC";
    if (id == 19) return "TASM";
    if (id == 20) return "SZMA";
    if (id == 21) return "OLEJ";
    if (id == 17) return "BARY";
    if (id == 18) return "NAMI";
    if (id == 22) return "BAND";
    if (id == 23) return "WODA";
    if (id == 24) return "JEDZ";
    if (id == 3)  return "OGNI";
    if (id == 6)  return "WKLY";
    if (id == 26) return "STOL";
    if (id == 27) return "GARN";
    if (id == 28) return "ZUPA";
    if (id == 32) return "MIES";
    if (id == 33) return "PIEC";
    if (id == 34) return "KLY ";
    if (id == 35) return "FUTR";
    return "----";
}

static unsigned int br_slot_col(int id)
{
    if (id >= 1 && id <= 6) return 0x0000FFFF;
    if (id >= 11 && id <= 13) return 0x00FFAA00;
    if (id == 22) return 0x00FF5555;
    if (id == 23) return 0x0000FFCC;
    if (id == 24) return 0x00FF3344;
    if (id == 25) return 0x00FFFF00;
    return 0x00556677;
}

static void br_backpack_ui(int* cur_slot, int* out_drop_ent)
{
    int sel = *cur_slot;
    int held = -1;
    int prev_mb = 0;
    while (sh_get_char() != 0);
    while (1) {
        tex2d_rect(140, 110, 744, 490, 0x00141C2E);
        tex2d_rect(140, 110, 744, 34, 0x000055AA);
        draw_string(160, 119, "PLECAK EKSPEDYCJI (JAK W MINECRAFT) | [X / ESC] Zamknij", 0x00FFFF00);
        draw_string(160, 156, "PLECAK (27 SLOTOW):", 0x00CCCCCC);
        draw_string(160, 412, "PASEK PODRECZNY [KLAWISZE 1..9]:", 0x0000FFFF);

        for (int i = 0; i < 36; i++) {
            int gx = (i < 9) ? i : ((i - 9) % 9);
            int gy = (i < 9) ? 0 : ((i - 9) / 9);
            int sx = 160 + gx * 78;
            int sy = (i < 9) ? 436 : (180 + gy * 72);
            unsigned int bg = (i == held) ? 0x00665500 : ((i == sel) ? 0x00244888 : 0x000C1220);
            tex2d_rect(sx, sy, 70, 62, bg);
            if (i == sel || i == held) {
                tex2d_rect(sx, sy, 70, 2, 0x00FFFF00);
                tex2d_rect(sx, sy + 60, 70, 2, 0x00FFFF00);
            }
            if (i < 9) { char nb[4] = {(char)('1' + i), 0}; draw_string(sx + 4, sy + 4, nb, 0x008899AA); }
            int tid = br_inv_type[i], cnt = br_inv_cnt[i];
            if (tid > 0 && cnt > 0) {
                draw_string(sx + 14, sy + 22, br_slot_short(tid), br_slot_col(tid));
                if (tid >= 8 && cnt > 1) {
                    char cb[4] = {'x', (char)('0' + cnt), 0};
                    draw_string(sx + 38, sy + 42, cb, 0x00FFFFFF);
                }
            }
        }
        tex2d_rect(160, 520, 704, 58, 0x000E1626);
        draw_string(174, 530, "[WASD / Strzalki / Mysz] Wybierz slot   [SPACJA / LPM] Podnies / Zamien sloty", 0x00FFFFFF);
        draw_string(174, 552, "[Z] Wyrzuc wybrany przedmiot przed siebie   [X / ESC] Powrot do gry", 0x0000FF88);

        if (pt_mouse_poll()) {
            for (int i = 0; i < 36; i++) {
                int gx = (i < 9) ? i : ((i - 9) % 9);
                int gy = (i < 9) ? 0 : ((i - 9) / 9);
                int sx = 160 + gx * 78;
                int sy = (i < 9) ? 436 : (180 + gy * 72);
                if (pt_mx >= sx && pt_mx <= sx + 70 && pt_my >= sy && pt_my <= sy + 62) {
                    sel = i;
                    if ((pt_mbtn & 1) && !prev_mb) {
                        if (held == -1) { if (br_inv_type[sel] > 0 && br_inv_cnt[sel] > 0) held = sel; }
                        else {
                            if (held != sel) {
                                int tt = br_inv_type[held], tc = br_inv_cnt[held];
                                br_inv_type[held] = br_inv_type[sel]; br_inv_cnt[held] = br_inv_cnt[sel];
                                br_inv_type[sel] = tt; br_inv_cnt[sel] = tc;
                            }
                            held = -1;
                        }
                    }
                }
            }
            prev_mb = (pt_mbtn & 1);
        }

        char k = sh_get_char();
        if (k == 0) { kernel_delay_ms(16); continue; }
        if (k == 27 || k == 'x' || k == 'X') {
            if (sel < 9) *cur_slot = sel;
            while (sh_get_char() != 0);
            return;
        }
        int col = (sel < 9) ? sel : ((sel - 9) % 9);
        int row = (sel < 9) ? 3 : ((sel - 9) / 9);
        if (k == 'a' || k == 'A' || k == 0x13) col = (col + 8) % 9;
        if (k == 'd' || k == 'D' || k == 0x14) col = (col + 1) % 9;
        if (k == 'w' || k == 'W' || k == 0x11) row = (row + 3) % 4;
        if (k == 's' || k == 'S' || k == 0x12) row = (row + 1) % 4;
        sel = (row == 3) ? col : (9 + row * 9 + col);

        if (k == ' ' || k == 10 || k == 13) {
            if (held == -1) {
                if (br_inv_type[sel] > 0 && br_inv_cnt[sel] > 0) held = sel;
            } else {
                if (held != sel) {
                    int tt = br_inv_type[held], tc = br_inv_cnt[held];
                    br_inv_type[held] = br_inv_type[sel]; br_inv_cnt[held] = br_inv_cnt[sel];
                    br_inv_type[sel] = tt; br_inv_cnt[sel] = tc;
                }
                held = -1;
            }
        } else if ((k == 'z' || k == 'Z') && br_inv_type[sel] > 0 && br_inv_cnt[sel] > 0) {
            int tid = br_inv_type[sel];
            if (tid != 2) {
                *out_drop_ent = (tid >= 2 && tid <= 3) ? 8 : ((tid == 4) ? 9 : ((tid >= 5 && tid <= 6) ? 21 : tid));
                if (--br_inv_cnt[sel] <= 0) { br_inv_type[sel] = 0; br_inv_cnt[sel] = 0; }
                if (held == sel) held = -1;
            }
        }
    }
}


typedef struct {
    char magic[4];
    char host_name[16];
    uint8_t map_dim;
    uint8_t pub_ip[4];
    uint8_t lan_ip[4];
} __attribute__((packed)) BRLobbyBeacon;

typedef struct {
    int active;
    char name[16];
    uint8_t ip[4];
    uint8_t dim;
    int is_saved;
} BRServerEntry;

static BRServerEntry br_srv_list[12];

static void br_load_saved_servers(void)
{
    for (int i = 0; i < 12; i++) br_srv_list[i].active = 0;
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    static uint8_t sbuf[512];
    unsigned int rsz = 0;
    if (fat32_read_file(&global_vol, "SERVERS.DAT", sbuf, 512, &rsz) && rsz >= 4) {
        int cnt = sbuf[0]; if (cnt > 8) cnt = 8;
        for (int i = 0; i < cnt && (4 + i * 24 + 24) <= (int)rsz; i++) {
            br_srv_list[i].active = 1;
            br_srv_list[i].is_saved = 1;
            for (int k = 0; k < 16; k++) br_srv_list[i].name[k] = (char)sbuf[4 + i * 24 + k];
            for (int k = 0; k < 4; k++)  br_srv_list[i].ip[k]   = sbuf[4 + i * 24 + 16 + k];
            br_srv_list[i].dim = sbuf[4 + i * 24 + 20];
        }
    }
}

static void br_save_server_to_disk(const char* name, const uint8_t ip[4], uint8_t dim)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    for (int i = 0; i < 8; i++) {
        if (br_srv_list[i].active && br_srv_list[i].is_saved &&
            br_srv_list[i].ip[0] == ip[0] && br_srv_list[i].ip[1] == ip[1] &&
            br_srv_list[i].ip[2] == ip[2] && br_srv_list[i].ip[3] == ip[3]) return;
    }
    for (int i = 0; i < 8; i++) {
        if (!br_srv_list[i].active || !br_srv_list[i].is_saved) {
            br_srv_list[i].active = 1; br_srv_list[i].is_saved = 1; br_srv_list[i].dim = dim;
            for (int k = 0; k < 15; k++) br_srv_list[i].name[k] = name[k];
            br_srv_list[i].name[15] = 0;
            for (int k = 0; k < 4; k++) br_srv_list[i].ip[k] = ip[k];
            break;
        }
    }
    static uint8_t sbuf[256];
    for (int i = 0; i < 256; i++) sbuf[i] = 0;
    int cnt = 0;
    for (int i = 0; i < 8; i++) {
        if (br_srv_list[i].active && br_srv_list[i].is_saved) {
            for (int k = 0; k < 16; k++) sbuf[4 + cnt * 24 + k] = (uint8_t)br_srv_list[i].name[k];
            for (int k = 0; k < 4; k++)  sbuf[4 + cnt * 24 + 16 + k] = br_srv_list[i].ip[k];
            sbuf[4 + cnt * 24 + 20] = br_srv_list[i].dim;
            cnt++;
        }
    }
    sbuf[0] = (uint8_t)cnt;
    fat32_write_file(&global_vol, "SERVERS.DAT", sbuf, (unsigned int)(4 + cnt * 24));
}

static int br_lobby_browser_ui(char ip_input[20], uint8_t out_ip[4])
{
    br_load_saved_servers();
    net_nat_open_port(BR_DM_PORT);
    int sel = 0, scan_t = 0;
    const char* status = "Skanowanie lobby... [ENTER] Dolacz | [I] Dodaj IP routera | [D] Usun | [ESC] Wroc";

    while (1) {
        if (scan_t == 0) {
            uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
            BRLobbyBeacon probe = {{'W','3','D','Q'}, "SCANNER", 0, {0}, {0}};
            net_send_raw_eth(bcast, 0x88BA, &probe, sizeof(probe));
            uint8_t bcast_ip[4] = {255,255,255,255};
            udp_send(BR_DM_PORT, bcast_ip, BR_DM_PORT, &probe, sizeof(probe));
            for (int i = 0; i < 12; i++)
                if (br_srv_list[i].active && br_srv_list[i].is_saved)
                    udp_send(BR_DM_PORT, br_srv_list[i].ip, BR_DM_PORT, &probe, sizeof(probe));
        }
        scan_t = (scan_t + 1) % 25;

        for (int p = 0; p < 6; p++) {
            uint8_t smac[6], sip[4] = {0}; uint16_t et = 0;
            static uint8_t raw[1520];
            uint16_t rlen = net_recv_raw_eth(smac, &et, raw, 1500);
            if (rlen == 0) break;
            if (et == ETH_TYPE_ARP) { arp_handle_incoming(raw, rlen); continue; }
            const BRLobbyBeacon* b = 0;
            if (et == 0x88BA && rlen >= sizeof(BRLobbyBeacon)) {
                b = (const BRLobbyBeacon*)raw;
                for (int k = 0; k < 4; k++) sip[k] = b->lan_ip[k];
            } else if (et == ETH_TYPE_IPV4 && rlen >= 28 + sizeof(BRLobbyBeacon) && raw[9] == IP_PROTO_UDP) {
                uint8_t ihl = (uint8_t)((raw[0] & 0x0F) * 4);
                uint16_t dp = ((uint16_t)raw[ihl + 2] << 8) | raw[ihl + 3];
                if (dp == BR_DM_PORT && rlen >= ihl + 8 + sizeof(BRLobbyBeacon)) {
                    b = (const BRLobbyBeacon*)&raw[ihl + 8];
                    for (int k = 0; k < 4; k++) sip[k] = raw[12 + k];
                }
            }
            if (b && b->magic[0] == 'W' && b->magic[1] == '3' && b->magic[2] == 'D' && b->magic[3] == 'L') {
                int found = -1;
                for (int i = 0; i < 12; i++)
                    if (br_srv_list[i].active && br_srv_list[i].ip[0] == sip[0] && br_srv_list[i].ip[1] == sip[1] &&
                        br_srv_list[i].ip[2] == sip[2] && br_srv_list[i].ip[3] == sip[3]) { found = i; break; }
                if (found == -1) {
                    for (int i = 0; i < 12; i++) if (!br_srv_list[i].active) { found = i; break; }
                }
                if (found != -1) {
                    br_srv_list[found].active = 1;
                    br_srv_list[found].dim = b->map_dim;
                    for (int k = 0; k < 15; k++) br_srv_list[found].name[k] = b->host_name[k];
                    br_srv_list[found].name[15] = 0;
                    for (int k = 0; k < 4; k++) br_srv_list[found].ip[k] = sip[k];
                    status = "ZNALEZIONO AKTYWNE LOBBY! Nacisnij [ENTER] aby dolaczyc!";
                }
            }
        }

        tex2d_cls(0x000A1020);
        tex2d_rect(0, 0, 1024, 36, 0x00004488);
        char my_pub_s[20]; net_format_ip(net_public_ip_ok ? net_public_ip : net_my_ip, my_pub_s);
        draw_string(16, 10, "WOLF3D PRZEGLADARKA AKTYWNYCH LOBBY | TWOJE IP:", 0x00FFFF00);
        draw_string(410, 10, my_pub_s, 0x0000FF00);

        tex2d_rect(32, 48, 960, 28, 0x00182438);
        draw_string(44, 56, "[I] DODAJ IP ROUTERA ZNAJOMEGO (ZAPISZE SIE NA STALE)   |   [R] ODSWIEZ SKAN   |   [ESC] WROC", 0x0000FFFF);

        for (int i = 0; i < 10; i++) {
            int ry = 88 + i * 56;
            tex2d_rect(32, ry, 960, 46, (i == sel) ? 0x001E3F7A : 0x00121A2E);
            if (br_srv_list[i].active) {
                char ip_s[20], dm_s[12];
                net_format_ip(br_srv_list[i].ip, ip_s);
                br_num_str(br_srv_list[i].dim > 0 ? br_srv_list[i].dim : 32, dm_s);
                draw_string(48, ry + 15, br_srv_list[i].is_saved ? "[ZAPISANY]" : "[WYKRYTY] ", br_srv_list[i].is_saved ? 0x00FFAA00 : 0x0000FF00);
                draw_string(145, ry + 15, br_srv_list[i].name, 0x00FFFFFF);
                draw_string(350, ry + 15, "IP:", 0x0000FFFF);
                draw_string(382, ry + 15, ip_s, 0x0000FF00);
                draw_string(580, ry + 15, "MAPA:", 0x0000FFFF);
                draw_string(630, ry + 15, dm_s, 0x00FFFF00);
                draw_string(655, ry + 15, "x", 0x00FFFF00);
                draw_string(668, ry + 15, dm_s, 0x00FFFF00);
                draw_string(760, ry + 15, "[ENTER = DOLACZ]", 0x0000FF88);
            } else {
                draw_string(48, ry + 15, "(wolny slot listy - wcisnij [I] aby dodac IP routera lub czekaj na wykrycie)", 0x00445566);
            }
        }
        tex2d_rect(0, 736, 1024, 32, 0x00182438);
        draw_string(16, 744, status, 0x0000FFFF);

        char k = sh_get_char();
        if (k == 0) { kernel_delay_ms(20); continue; }
        if (k == 27) return 0;
        if (k == 'w' || k == 'W' || k == 0x11) sel = (sel + 9) % 10;
        if (k == 's' || k == 'S' || k == 0x12) sel = (sel + 1) % 10;
        if (k == 'r' || k == 'R') { scan_t = 0; status = "Ponowne skanowanie sieci..."; }
        if (k == 'i' || k == 'I') {
            if (br_prompt_ip_dialog(ip_input, out_ip)) {
                br_save_server_to_disk("SERWER_WAN", out_ip, 32);
                br_load_saved_servers();
                status = "Zapisano adres routera na dysku! Wybierz go i wcisnij ENTER.";
            }
        }
        if ((k == 'd' || k == 'D') && br_srv_list[sel].active) {
            br_srv_list[sel].active = 0; br_srv_list[sel].is_saved = 0;
            status = "Usunieto wpis z listy.";
        }
        if ((k == 10 || k == 13 || k == ' ') && br_srv_list[sel].active) {
            for (int b = 0; b < 4; b++) out_ip[b] = br_srv_list[sel].ip[b];
            return 1;
        }
    }
}


static char br_chat_log[3][64];
static int  br_chat_timer = 0;

static void br_chat_push(const char* prefix, const char* txt)
{
    for (int i = 0; i < 2; i++)
        for (int k = 0; k < 64; k++) br_chat_log[i][k] = br_chat_log[i + 1][k];
    int p = 0;
    for (int i = 0; prefix[i] && p < 62; i++) br_chat_log[2][p++] = prefix[i];
    for (int i = 0; txt[i] && p < 62; i++) br_chat_log[2][p++] = txt[i];
    br_chat_log[2][p] = 0;
    br_chat_timer = 210; // ~7 sekund widocznosci
}

static void br_dm_send(const uint8_t peer_ip[4], uint16_t peer_port, const BRNetPkt* pkt)
{
    uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    net_send_raw_eth(bcast, 0x88B6, pkt, sizeof(BRNetPkt));
    udp_send(BR_DM_PORT, peer_ip, peer_port, pkt, sizeof(BRNetPkt));
}

static int br_dm_recv(uint8_t out_sip[4], uint16_t* out_sport, BRNetPkt* out_pkt)
{
    uint8_t smac[6]; uint16_t etype = 0;
    static uint8_t raw[1520];
    uint16_t rlen = net_recv_raw_eth(smac, &etype, raw, 1500);
    if (rlen > 0) {
        if (etype == 0x88B6 && rlen >= sizeof(BRNetPkt)) {
            const BRNetPkt* p = (const BRNetPkt*)raw;
            if (p->magic[0] == 'W' && p->magic[1] == '3' && p->magic[2] == 'D' && p->magic[3] == 'M') {
                *out_pkt = *p; if (out_sport) *out_sport = BR_DM_PORT; return 1;
            }
        } else if (etype == ETH_TYPE_ARP) arp_handle_incoming(raw, rlen);
        else if (etype == ETH_TYPE_IPV4 && rlen >= 28 && raw[9] == IP_PROTO_UDP) {
            uint8_t ihl = (uint8_t)((raw[0] & 0x0F) * 4);
            if (rlen >= ihl + 8 + sizeof(BRNetPkt)) {
                uint16_t dport = ((uint16_t)raw[ihl + 2] << 8) | raw[ihl + 3];
                if (dport == BR_DM_PORT) {
                    const BRNetPkt* p = (const BRNetPkt*)&raw[ihl + 8];
                    if (p->magic[0] == 'W' && p->magic[1] == '3' && p->magic[2] == 'D' && p->magic[3] == 'M') {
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


// === STREAMING FRAGMENTOW MAPY (CHUNKI), PROGRESJA POZIOMOW I ZAPIS BACKROOM.SAV (MAX 4 GRACZY) ===
#define BR_MAX_PLAYERS   4
#define BR_MAX_COLLECTED 4096

static int br_diff_idx = 1;
static const int br_diff_step[3] = { 250, 200, 150 };
static const char* br_diff_lbl[3] = { "LATWY (Co 250 kratek)", "SREDNI (Co 200 kratek)", "TRUDNY (Co 150 kratek)" };

typedef struct {
    uint8_t active;
    int16_t x, y, angle;
    int16_t hp, armor, ammo;
    uint8_t inv_type[36];
    uint8_t inv_cnt[36];
} BRPlayerSlot;

typedef struct {
    char magic[4];       // "BRSV"
    uint32_t world_seed;
    int32_t  level;
    int32_t  explored_chunks;
    int32_t  difficulty;
    BRPlayerSlot players[BR_MAX_PLAYERS];
    uint16_t collected_cnt;
    int32_t  collected_gx[BR_MAX_COLLECTED];
    int32_t  collected_gy[BR_MAX_COLLECTED];
} __attribute__((packed)) BRSaveState;

static BRSaveState br_state;

typedef struct {
    int active;
    int type; // 3=Ognisko, 26=Stol, 27=Garnek, 29=Namiot, 9=Blok Barykady
    int32_t gx, gy;
} BRPlacedObj;

#define BR_MAX_PLACED 128
static BRPlacedObj br_placed[BR_MAX_PLACED];

static void br_register_placed(int type, int32_t gx, int32_t gy)
{
    for (int i = 0; i < BR_MAX_PLACED; i++) {
        if (br_placed[i].active && br_placed[i].gx == gx && br_placed[i].gy == gy) {
            br_placed[i].type = type;
            return;
        }
    }
    for (int i = 0; i < BR_MAX_PLACED; i++) {
        if (!br_placed[i].active) {
            br_placed[i] = (BRPlacedObj){1, type, gx, gy};
            return;
        }
    }
}

static void br_remove_placed(int32_t gx, int32_t gy)
{
    for (int i = 0; i < BR_MAX_PLACED; i++) {
        if (br_placed[i].active && br_placed[i].gx == gx && br_placed[i].gy == gy) {
            br_placed[i].active = 0;
        }
    }
}

static int br_last_chunk_x = -999, br_last_chunk_y = -999;

static unsigned int br_hash2d(int gx, int gy, uint32_t seed, int lvl)
{
    unsigned int h = (unsigned int)(gx * 374761393U + gy * 668265263U) ^ (seed + (uint32_t)lvl * 1337U);
    h = (h ^ (h >> 13)) * 1274126177U;
    return h ^ (h >> 16);
}

static int br_is_item_collected(int gx, int gy)
{
    for (int i = 0; i < (int)br_state.collected_cnt && i < BR_MAX_COLLECTED; i++)
        if (br_state.collected_gx[i] == gx && br_state.collected_gy[i] == gy) return 1;
    return 0;
}

static void br_mark_item_collected(int gx, int gy)
{
    if (br_is_item_collected(gx, gy)) return;
    if (br_state.collected_cnt < BR_MAX_COLLECTED) {
        br_state.collected_gx[br_state.collected_cnt] = gx;
        br_state.collected_gy[br_state.collected_cnt] = gy;
        br_state.collected_cnt++;
    }
}

static int br_save_host_progress(void)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    br_state.magic[0] = 'B'; br_state.magic[1] = 'R'; br_state.magic[2] = 'S'; br_state.magic[3] = 'V';
    for (int s = 0; s < 36; s++) {
        br_state.players[0].inv_type[s] = (uint8_t)br_inv_type[s];
        br_state.players[0].inv_cnt[s]  = (uint8_t)br_inv_cnt[s];
    }
    return fat32_write_file(&global_vol, "BACKROOM.SAV", (const unsigned char*)&br_state, sizeof(BRSaveState));
}

static int br_load_host_progress(void)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    unsigned int rsz = 0;
    if (!fat32_read_file(&global_vol, "BACKROOM.SAV", (unsigned char*)&br_state, sizeof(BRSaveState), &rsz)) return 0;
    if (rsz < sizeof(BRSaveState) || br_state.magic[0] != 'B' || br_state.magic[1] != 'R') return 0;
    for (int s = 0; s < 36; s++) {
        br_inv_type[s] = br_state.players[0].inv_type[s];
        br_inv_cnt[s]  = br_state.players[0].inv_cnt[s];
    }
    return 1;
}


static int32_t br_win_ox = 0; // Przesuniecie okna 64x64 wzgledem nieskonczonego swiata!
static int32_t br_win_oy = 0;
static int32_t br_world_px = 32 * 256 + 128;
static int32_t br_world_py = 32 * 256 + 128;

static void br_sync_infinite_window(int max_render_steps, int dm_mode, int* out_lvl_up)
{
    (void)max_render_steps;
    int32_t wgx = br_world_px >> 8;
    int32_t wgy = br_world_py >> 8;

    int32_t dist_x = wgx; if (dist_x < 0) dist_x = -dist_x;
    int32_t dist_y = wgy; if (dist_y < 0) dist_y = -dist_y;
    int32_t max_dist = (dist_x > dist_y) ? dist_x : dist_y;
    int step_d = br_diff_step[br_diff_idx];
    int depth_lvl = (max_dist < 100) ? 1 : (2 + (int)((max_dist - 100) / step_d));
    if (depth_lvl > br_state.level) {
        br_state.level = depth_lvl;
        if (out_lvl_up) *out_lvl_up = 1;
    }

    int local_gx = (int)(wgx - br_win_ox);
    int local_gy = (int)(wgy - br_win_oy);
    int shift_x = 0, shift_y = 0;
    if (local_gx < 20) shift_x = -12;
    else if (local_gx > 43) shift_x = 12;
    if (local_gy < 20) shift_y = -12;
    else if (local_gy > 43) shift_y = 12;

    if (shift_x != 0 || shift_y != 0) {
        br_win_ox += shift_x;
        br_win_oy += shift_y;
        br_last_chunk_x = -999;
        for (int i = 0; i < BR_MAX_ENT; i++) {
            if (!br_ents[i].active) continue;
            br_ents[i].x -= shift_x * 256;
            br_ents[i].y -= shift_y * 256;
            if (br_ents[i].x < 256 || br_ents[i].x >= 63 * 256 || br_ents[i].y < 256 || br_ents[i].y >= 63 * 256) {
                if (!(dm_mode > 0 && i == 0) && br_ents[i].type != 31 && br_ents[i].type != 6 && br_ents[i].type != 3 && br_ents[i].type != 26 && br_ents[i].type != 27 && br_ents[i].type != 29 && br_ents[i].type != 30) br_ents[i].active = 0;
            }
        }
    }

    int pgx = (int)(wgx - br_win_ox);
    int pgy = (int)(wgy - br_win_oy);
    int cx = (int)(wgx >> 2), cy = (int)(wgy >> 2);
    if (cx == br_last_chunk_x && cy == br_last_chunk_y) return;

    if (br_last_chunk_x != -999) br_state.explored_chunks++;
    br_last_chunk_x = cx; br_last_chunk_y = cy;

    // Szerokie, czytelne korytarze Backrooms (co 4 kratki pas korytarza o szerokosci 3 kratek + zalamania co 11 kratek)
    for (int lx = 1; lx <= 62; lx++) {
        for (int ly = 1; ly <= 62; ly++) {
            int gx = (int)(br_win_ox + lx);
            int gy = (int)(br_win_oy + ly);
            // Strefa bezpieczna wokol startu (0, 0) i (1, 0) - calkowicie otwarta przestrzen!
            if (gx >= -5 && gx <= 6 && gy >= -5 && gy <= 6) {
                br_map[lx][ly] = 0; continue;
            }
            // Siatka korytarzy o szerokosci 3 kratek (wiersze/kolumny podzielne przez 4 to sciany z szerokimi przejsciami)
            int wall_x = ((gx & 3) == 0);
            int wall_y = ((gy & 3) == 0);
            int cell_x = gx >> 2;
            int cell_y = gy >> 2;
            unsigned int ch = br_hash2d(cell_x, cell_y, br_state.world_seed, 0);

            int is_wall = 0;
            if (wall_x && wall_y) {
                is_wall = 1; // Naroznik / filar konstrukcyjny
            } else if (wall_x) {
                // Sciana pionowa - otwarte szerokie przejscie w polowie lub przy zalamaniu korytarza
                int mod_y = ((gy % 4) + 4) % 4;
                if (mod_y == 2 && ((ch & 3) != 0)) is_wall = 0; // Otwarte przejscie Wschod-Zachod
                else if (((ch >> 2) & 3) == 0) is_wall = 1;
            } else if (wall_y) {
                // Sciana pozioma - otwarte szerokie przejscie Polnoc-Poludnie
                int mod_x = ((gx % 4) + 4) % 4;
                if (mod_x == 2 && (((ch >> 4) & 3) != 0)) is_wall = 0; // Otwarte przejscie Polnoc-Poludnie
                else if (((ch >> 6) & 3) == 0) is_wall = 1;
            }

            // Zabezpieczenie: zaden korytarz nie ciagnie sie prosto dluzej niz 11 kratek (zalamanie na koncu zasiegu!)
            int run_break = ((((gx % 11) == 0) && ((gy % 4) == 2) && ((ch & 1) == 0)) ||
                             (((gy % 11) == 0) && ((gx % 4) == 2) && ((ch & 2) == 0)));
            if (run_break) is_wall = 1;

            if (is_wall) {
                unsigned int wh = br_hash2d(gx, gy, br_state.world_seed, 1);
                br_map[lx][ly] = ((wh % 17) == 0) ? 4 : (((wh >> 5) & 1) ? 2 : 1);
            } else {
                br_map[lx][ly] = 0;
            }
        }
    }

    // ZELAZNA GWARANCJA: 5x5 kratek wokol aktualnej pozycji gracza w buforze ZAWSZE jest puste (0)!
    for (int clx = pgx - 2; clx <= pgx + 2; clx++)
        for (int cly = pgy - 2; cly <= pgy + 2; cly++)
            if (clx >= 1 && clx <= 62 && cly >= 1 && cly <= 62)
                br_map[clx][cly] = 0;

    // Spawn widocznych przedmiotow na podlodze i potworow w oddali

    // Gwarantowane surowce startowe w pobliskich korytarzach (jesli jeszcze nie zebrane)
    const int st_loot[8][3] = {
        { 5,  0, 8},  // RURA
        { 6,  1, 8},  // RURA
        { 5, -1, 9},  // META
        { 0,  5, 19}, // TASMA
        {-5,  0, 20}, // SZMATKA
        { 0, -5, 13}, // DRUT
        { 6, -2, 23}, // WODA MIGDALOWA
        {-6,  2, 21}  // OLEJ
    };
    for (int sl = 0; sl < 8; sl++) {
        int sgx = st_loot[sl][0], sgy = st_loot[sl][1], stp = st_loot[sl][2];
        if (br_is_item_collected(sgx, sgy)) continue;
        int slx = sgx - (int)br_win_ox, sly = sgy - (int)br_win_oy;
        if (slx < 2 || slx > 61 || sly < 2 || sly > 61) continue;
        br_map[slx][sly] = 0;
        int exs = 0;
        for (int i = 2; i < BR_MAX_ENT; i++)
            if (br_ents[i].active && br_ents[i].alive && (br_ents[i].x >> 8) == slx && (br_ents[i].y >> 8) == sly) { exs = 1; break; }
        if (!exs) {
            for (int i = 2; i < BR_MAX_ENT; i++) {
                if (!br_ents[i].active || !br_ents[i].alive) {
                    br_ents[i] = (BREntity){1, 1, stp, slx * 256 + 128, sly * 256 + 128, 1, 1, 85, 0, 0, 0, 0, 0, 0, 0, 0, 0};
                    break;
                }
            }
        }
    }


    // Przywrocenie postawionych struktur i blokow barykad w oknie 64x64
    for (int pi = 0; pi < BR_MAX_PLACED; pi++) {
        if (!br_placed[pi].active) continue;
        int lx = (int)(br_placed[pi].gx - br_win_ox);
        int ly = (int)(br_placed[pi].gy - br_win_oy);
        if (lx < 1 || lx >= 63 || ly < 1 || ly >= 63) continue;
        if (br_placed[pi].type == 9) {
            br_map[lx][ly] = 9;
        } else {
            int found = 0;
            for (int ei = 2; ei < BR_MAX_ENT; ei++) {
                if (br_ents[ei].active && br_ents[ei].alive && br_ents[ei].type == br_placed[pi].type &&
                    (br_ents[ei].x >> 8) == lx && (br_ents[ei].y >> 8) == ly) { found = 1; break; }
            }
            if (!found) {
                for (int ei = 2; ei < BR_MAX_ENT; ei++) {
                    if (!br_ents[ei].active || !br_ents[ei].alive) {
                        br_ents[ei] = (BREntity){1, 1, br_placed[pi].type, lx * 256 + 128, ly * 256 + 128, 200, 200, 80, 0, 0, 0, 0, 0, 0, 0, 0, 0};
                        break;
                    }
                }
            }
        }
    }

    int ent_start = 1; // Slot 0 zarezerwowany dla Starego (lub Gracza 2 w Co-op)
    int x0 = pgx - 24; if (x0 < 2) x0 = 2;
    int x1 = pgx + 24; if (x1 > 61) x1 = 61;
    int y0 = pgy - 24; if (y0 < 2) y0 = 2;
    int y1 = pgy + 24; if (y1 > 61) y1 = 61;

    for (int lx = x0; lx <= x1; lx += 2) {
        for (int ly = y0; ly <= y1; ly += 2) {
            int gx = (int)(br_win_ox + lx);
            int gy = (int)(br_win_oy + ly);
            if (br_map[lx][ly] != 0 || br_is_item_collected(gx, gy)) continue;
            if (gx >= -2 && gx <= 2 && gy >= -2 && gy <= 2) continue;

            unsigned int h = br_hash2d(gx, gy, br_state.world_seed ^ 0x9933U, 0);
            int item_mod = (br_diff_idx == 0) ? 3 : ((br_diff_idx == 1) ? 4 : 5);
            if ((int)(h % (unsigned int)item_mod) != 0) continue;

            int dup = 0;
            for (int i = ent_start; i < BR_MAX_ENT; i++)
                if (br_ents[i].active && (br_ents[i].x >> 8) == lx && (br_ents[i].y >> 8) == ly) { dup = 1; break; }
            if (dup) continue;

            int32_t agx = (gx < 0 ? -gx : gx), agy = (gy < 0 ? -gy : gy);
            int32_t d_sp = (agx > agy) ? agx : agy;
            int roll = (int)((h >> 8) % 100);
            int mob_prob = (br_state.level <= 1 || d_sp < 100) ? 0 : (14 + br_state.level * 5);
            if (mob_prob > 50) mob_prob = 50;

            int tp = 23;
            if (roll < mob_prob) {
                int mpick = (int)((h >> 14) % 100);
                if (br_state.level == 2) tp = 0;
                else if (br_state.level == 3) tp = (mpick < 50) ? 2 : 0;
                else if (br_state.level == 4) tp = (mpick < 45) ? 4 : ((mpick < 75) ? 2 : 0);
                else {
                    if (mpick < 25) tp = 5;
                    else if (mpick < 50) tp = 1;
                    else if (mpick < 75) tp = 4;
                    else if (mpick < 90) tp = 2;
                    else tp = 0;
                }
            } else if ((h % 35) == 0 && d_sp >= 16) {
                tp = 31;
            } else {
                int ir = (int)((h >> 16) % 11);
                if (ir <= 1) tp = 8;
                else if (ir == 2) tp = 23;
                else if (ir == 3) tp = 24;
                else if (ir == 4) tp = 25;
                else if (ir == 5) tp = 22;
                else if (ir == 6) tp = 9;
                else if (ir == 7) tp = 19;
                else if (ir == 8) tp = 20;
                else if (ir == 9) tp = 13;
                else tp = 21;
            }

            int is_mob = (tp <= 2 || tp == 4 || tp == 5);
            int ehp = is_mob ? (80 + br_state.level * 30 + (tp == 4 ? 40 : 0)) : 1;
            for (int i = ent_start; i < BR_MAX_ENT; i++) {
                if (!br_ents[i].active || !br_ents[i].alive) {
                    br_ents[i] = (BREntity){1, 1, tp, lx * 256 + 128, ly * 256 + 128, ehp, ehp, 85, 0, 0, 20, 0, 1, 0, 0, 0, 0};
                    break;
                }
            }
        }
    }
}


static int br_inv_count_total(int item_id) {
    int tot = 0;
    for (int i = 0; i < 36; i++) if (br_inv_type[i] == item_id && br_inv_cnt[i] > 0) tot += br_inv_cnt[i];
    return tot;
}
static void br_inv_consume(int item_id, int amount) {
    for (int i = 0; i < 36 && amount > 0; i++) {
        if (br_inv_type[i] == item_id && br_inv_cnt[i] > 0) {
            int take = (br_inv_cnt[i] >= amount) ? amount : br_inv_cnt[i];
            br_inv_cnt[i] -= take; amount -= take;
            if (br_inv_cnt[i] <= 0) { br_inv_type[i] = 0; br_inv_cnt[i] = 0; }
        }
    }
}
static void br_crafting_ui_mode(int at_table) {
    int sel = 0;
    const char* status = at_table ? "STOL RZEMIESLNICZY: Wszystkie receptury odblokowane!" : "PODRECZNY CRAFTING [C]: Zbuduj STOL, aby odblokowac reszte!";
    while (sh_get_char() != 0);
    while (1) {
        int c_rura = br_inv_count_total(8), c_meta = br_inv_count_total(9), c_tasm = br_inv_count_total(19);
        int c_szma = br_inv_count_total(20), c_woda = br_inv_count_total(23), c_drut = br_inv_count_total(13);
        int c_olej = br_inv_count_total(21), c_butl = br_inv_count_total(12), c_kly  = br_inv_count_total(34);

        tex2d_rect(110, 60, 804, 630, 0x00141C2E);
        tex2d_rect(110, 60, 804, 34, at_table ? 0x00006633 : 0x000055AA);
        draw_string(130, 69, at_table ? "STOL RZEMIESLNICZY (PELNY CRAFTING)" : "PODRECZNY CRAFTING [C] (Zbuduj STOL aby odblokowac wiecej!)", 0x00FFFF00);

        const char* rn[10] = {
            "1. STOL RZEMIESLNICZY (Postaw [SPACJA], uzyj [F])",
            "2. OGNISKO (Postaw [SPACJA], piecz mieso [F], zabierz [G])",
            "3. BARYKADA (Blokuje potwory, podnies [G])",
            "4. POCHODNIA (Swieci bez baterii)",
            "5. BANDAZ LECZNICZY (+35 HP)",
            "6. [STOL] WLOCZNIA Z KLAMI (85 DMG - z Klow potwora!)",
            "7. [STOL] WLOCZNIA METALOWA (55 DMG)",
            "8. [STOL] NAMIOT (Postaw i spij [F], zloz [G])",
            "9. [STOL] GARNEK DO GOTOWANIA (Gotuj zupy [F])",
            "10. [STOL] LAMPA OLEJOWA (Dlugie swiatlo 3x)"
        };
        const char* rq[10] = {
            "Wymaga: 2x RURA + 1x META + 1x TASM",
            "Wymaga: 1x SZMA + 1x OLEJ (lub 2x RURA + 1x SZMA)",
            "Wymaga: 2x RURA + 1x DRUT",
            "Wymaga: 1x RURA + 1x SZMA",
            "Wymaga: 1x SZMA + 1x WODA",
            "Wymaga: 1x RURA + 2x KLY + 1x TASM (Wymaga Stolu)",
            "Wymaga: 1x RURA + 1x META + 1x TASM (Wymaga Stolu)",
            "Wymaga: 2x RURA + 2x SZMA + 1x TASM (Wymaga Stolu)",
            "Wymaga: 2x META + 1x DRUT (Wymaga Stolu)",
            "Wymaga: 1x BUTL + 1x OLEJ + 1x SZMA (Wymaga Stolu)"
        };
        int ok[10] = {
            (c_rura >= 2 && c_meta >= 1 && c_tasm >= 1),
            ((c_szma >= 1 && c_olej >= 1) || (c_rura >= 2 && c_szma >= 1)),
            (c_rura >= 2 && c_drut >= 1),
            (c_rura >= 1 && c_szma >= 1),
            (c_szma >= 1 && c_woda >= 1),
            (at_table && c_rura >= 1 && c_kly >= 2 && c_tasm >= 1),
            (at_table && c_rura >= 1 && c_meta >= 1 && c_tasm >= 1),
            (at_table && c_rura >= 2 && c_szma >= 2 && c_tasm >= 1),
            (at_table && c_meta >= 2 && c_drut >= 1),
            (at_table && c_butl >= 1 && c_olej >= 1 && c_szma >= 1)
        };

        for (int i = 0; i < 10; i++) {
            int ry = 104 + i * 52;
            tex2d_rect(130, ry, 764, 44, (i == sel) ? 0x00244888 : 0x000E1626);
            draw_string(144, ry + 5, rn[i], (i == sel) ? 0x00FFFF00 : ((i >= 5 && !at_table) ? 0x00778899 : 0x00FFFFFF));
            draw_string(144, ry + 24, rq[i], ok[i] ? 0x0000FF88 : 0x00FF5555);
        }

        tex2d_rect(130, 636, 764, 34, 0x000A101C);
        draw_string(142, 645, status, 0x0000FFFF);

        char k = 0; while ((k = sh_get_char()) == 0) kernel_delay_ms(10);
        if (k == 27 || k == 'c' || k == 'C') break;
        if (k == 'w' || k == 'W' || k == 0x11) sel = (sel + 9) % 10;
        if (k == 's' || k == 'S' || k == 0x12) sel = (sel + 1) % 10;
        if (k == 10 || k == 13 || k == ' ') {
            if (!ok[sel]) { status = (sel >= 5 && !at_table) ? "PODEJDZ DO STOLU RZEMIESLNICZEGO [F]!" : "BRAK WYMAGANYCH SUROWCOW!"; continue; }
            if (sel == 0 && br_inv_give(26, 1)) { br_inv_consume(8, 2); br_inv_consume(9, 1); br_inv_consume(19, 1); status = "WYCRAFTOWANO STOL RZEMIESLNICZY!"; }
            else if (sel == 1 && br_inv_give(3, 1)) { if (c_szma >= 1 && c_olej >= 1) { br_inv_consume(20, 1); br_inv_consume(21, 1); } else { br_inv_consume(8, 2); br_inv_consume(20, 1); } status = "WYCRAFTOWANO OGNISKO! Postaw [SPACJA], piecz [F]!"; }
            else if (sel == 2 && br_inv_give(17, 1)) { br_inv_consume(8, 2); br_inv_consume(13, 1); status = "WYCRAFTOWANO BARYKADE!"; }
            else if (sel == 3 && br_inv_give(10, 1)) { br_inv_consume(8, 1); br_inv_consume(20, 1); status = "WYCRAFTOWANO POCHODNIE!"; }
            else if (sel == 4 && br_inv_give(22, 1)) { br_inv_consume(20, 1); br_inv_consume(23, 1); status = "WYCRAFTOWANO BANDAZ!"; }
            else if (sel == 5 && br_inv_give(6, 1))  { br_inv_consume(8, 1); br_inv_consume(34, 2); br_inv_consume(19, 1); status = "WYCRAFTOWANO WLOCZNIE Z KLAMI (85 DMG)!"; }
            else if (sel == 6 && br_inv_give(7, 1))  { br_inv_consume(8, 1); br_inv_consume(9, 1); br_inv_consume(19, 1); status = "WYCRAFTOWANO WLOCZNIE METALOWA (55 DMG)!"; }
            else if (sel == 7 && br_inv_give(18, 1)) { br_inv_consume(8, 2); br_inv_consume(20, 2); br_inv_consume(19, 1); status = "WYCRAFTOWANO NAMIOT!"; }
            else if (sel == 8 && br_inv_give(27, 1)) { br_inv_consume(9, 2); br_inv_consume(13, 1); status = "WYCRAFTOWANO GARNEK!"; }
            else if (sel == 9 && br_inv_give(14, 1)) { br_inv_consume(12, 1); br_inv_consume(21, 1); br_inv_consume(20, 1); status = "WYCRAFTOWANO LAMPE OLEJOWA!"; }
        }
    }
    while (sh_get_char() != 0);
}

static void br_crafting_ui(void) { br_crafting_ui_mode(0); }


static void br_campfire_ui(void) {
    while (sh_get_char() != 0);
    while (1) {
        int c_mies = br_inv_count_total(32);
        tex2d_rect(212, 220, 600, 250, 0x001E120C);
        tex2d_rect(212, 220, 600, 34, 0x00CC4400);
        draw_string(230, 229, "OGNISKO [F] | PIECZENIE SUROWEGO MIESA", 0x00FFFF00);
        draw_string(230, 276, "Receptura: 1x MIES (Surowe Mieso z potwora)", 0x00FFFFFF);
        draw_string(230, 304, "Efekt: Piecze PIEC (Pieczone Mieso: +65 Glod, +25 HP)", 0x0000FF88);
        draw_string(230, 350, (c_mies >= 1) ? "[ENTER / SPACJA] UPIECZ MIESO TERAZ!" : "Brak Surowego Miesa (pokonaj potwora!)", (c_mies >= 1) ? 0x0000FF00 : 0x00FF5555);
        draw_string(230, 415, "[ESC / F] Odejdz od ogniska   |   [G] Zabierz ognisko", 0x00CCCCCC);
        char k = 0; while ((k = sh_get_char()) == 0) kernel_delay_ms(10);
        if (k == 27 || k == 'f' || k == 'F') break;
        if ((k == 10 || k == 13 || k == ' ') && c_mies >= 1) {
            if (br_inv_give(33, 1)) {
                br_inv_consume(32, 1);
                draw_string(230, 382, "UPIECZONO MIESO! Otrzymano PIEC!", 0x00FFFF00);
                kernel_delay_ms(500);
            }
        }
    }
    while (sh_get_char() != 0);
}

static void br_cooking_pot_ui(void) {
    while (sh_get_char() != 0);
    while (1) {
        int c_jedz = br_inv_count_total(24), c_woda = br_inv_count_total(23);
        tex2d_rect(212, 220, 600, 260, 0x00181410);
        tex2d_rect(212, 220, 600, 34, 0x00AA4400);
        draw_string(230, 229, "GARNEK DO GOTOWANIA [F] | CIEPLY POSILEK", 0x00FFFF00);
        draw_string(230, 276, "Receptura: 1x JEDZ (Racja) + 1x WODA (Woda Migdalowa)", 0x00FFFFFF);
        draw_string(230, 304, "Efekt: Tworzy CIEPLY POSILEK (+75 Glod, +45 Woda, +30 HP + Butelka)", 0x0000FF88);
draw_string(230, 350, (c_jedz >= 1 && c_woda >= 1) ? "[ENTER / SPACJA] UGOTUJ TERAZ!" : "Brak skladnikow (potrzeba 1x JEDZ + 1x WODA)", (c_jedz >= 1 && c_woda >= 1) ? 0x0000FF00 : 0x00FF5555);
draw_string(230, 420, "[ESC / F] Odejdź od garnka   |   [G] Zabierz garnek do plecaka", 0x00CCCCCC);
char k = 0; while ((k = sh_get_char()) == 0) kernel_delay_ms(10);
if (k == 27 || k == 'f' || k == 'F') break;
if ((k == 10 || k == 13 || k == ' ') && c_jedz >= 1 && c_woda >= 1) {
if (br_inv_give(28, 1)) {
br_inv_consume(24, 1); br_inv_consume(23, 1);
br_inv_give(12, 1); // Zostaje Szklana Butelka!
draw_string(230, 384, "UGOTOWANO CIEPLY POSILEK! Zostala tez Szklana Butelka!", 0x00FFFF00);
kernel_delay_ms(600);
}
}
}
while (sh_get_char() != 0);
}

static int br_stary_talked = 0;
static void br_talk_to_stary_ui(void) {
    while (sh_get_char() != 0);
    tex2d_rect(140, 160, 744, 380, 0x00141C2E); tex2d_rect(140, 160, 744, 34, 0x000055AA);
    draw_string(160, 169, "STARY (Kiedys poszedl po mleko i utknal w Backrooms)", 0x00FFFF00);
    draw_string(160, 214, "O, kolejna zblakana dusza! Ja tylko wyszedlem do sklepu po mleko...", 0x00FFFFFF);
    draw_string(160, 238, "...a podloga pod nogami sie zapadla i wyladowalem tutaj na (0, 0).", 0x00FFFFFF);
    draw_string(160, 274, "PORADNIK PRZETRWANIA OD STAREGO:", 0x0000FFFF);
    draw_string(160, 300, "1. Tu na (0, 0) jest bezpiecznie, a poziom wzrasta co 100 kratek!", 0x0000FF88);
    draw_string(160, 324, "2. Pilnuj 4 paskow: HP, WODA, GLOD i PSYCH (Woda zostawia szklana butelke).", 0x00CCCCCC);
    draw_string(160, 348, "3. Latarka [L] zuzywa baterie - zbieraj baterie [BAT+] z podlogi.", 0x00CCCCCC);
    draw_string(160, 372, "4. Zbieraj RURY, METAL, TASME i SZMATKI -> wcisnij [C], aby zrobic WLOCZNIE!", 0x00FFFF00);
    draw_string(160, 396, "5. Uwazaj na potwory za rogami: niektore sie chowaja, inne szarzuja!", 0x00FF6666);
    if (!br_stary_talked) { br_stary_talked = 1; br_inv_give(8, 1); br_inv_give(23, 1); draw_string(160, 440, "[STARY WRECZA CI NA DROGE: 1x RURA + 1x WODA MIGDALOWA!]", 0x0000FF00); }
    draw_string(160, 495, "Nacisnij dowolny klawisz, aby ruszyc w glab Backrooms...", 0x00FFFF00);
    while (sh_get_char() == 0) kernel_delay_ms(10);
    while (sh_get_char() != 0);
}



#define BR_MAX_ALLIES 322
typedef struct {
    int active;
    int recruited;
    int ent_idx;
    int hp;
    uint8_t inv_type[12];
    uint8_t inv_cnt[12];
} BRAllyData;

static BRAllyData br_allies[BR_MAX_ALLIES];

static void br_allies_reset(void)
{
    for (int a = 0; a < BR_MAX_ALLIES; a++) {
        br_allies[a].active = 0;
        br_allies[a].recruited = 0;
        br_allies[a].ent_idx = -1;
        br_allies[a].hp = 100;
        for (int s = 0; s < 12; s++) { br_allies[a].inv_type[s] = 0; br_allies[a].inv_cnt[s] = 0; }
    }
}

static int br_ally_give(int a_idx, int item_id, int amount)
{
    if (a_idx < 0 || a_idx >= BR_MAX_ALLIES) return 0;
    for (int s = 0; s < 12; s++) {
        if (br_allies[a_idx].inv_type[s] == item_id && br_allies[a_idx].inv_cnt[s] < 9) {
            br_allies[a_idx].inv_cnt[s] = (uint8_t)(br_allies[a_idx].inv_cnt[s] + amount);
            if (br_allies[a_idx].inv_cnt[s] > 9) br_allies[a_idx].inv_cnt[s] = 9;
            return 1;
        }
    }
    for (int s = 0; s < 12; s++) {
        if (br_allies[a_idx].inv_type[s] == 0 || br_allies[a_idx].inv_cnt[s] == 0) {
            br_allies[a_idx].inv_type[s] = (uint8_t)item_id;
            br_allies[a_idx].inv_cnt[s]  = (uint8_t)(amount > 9 ? 9 : amount);
            return 1;
        }
    }
    return 0;
}

static int br_ally_has_spear(int a_idx)
{
    if (a_idx < 0 || a_idx >= BR_MAX_ALLIES) return 0;
    for (int s = 0; s < 12; s++)
        if (br_allies[a_idx].inv_type[s] == 7 && br_allies[a_idx].inv_cnt[s] > 0) return 1;
    return 0;
}

static void br_ally_trade_ui(int a_idx)
{
    if (a_idx < 0 || a_idx >= BR_MAX_ALLIES) return;
    int col_side = 0; // 0 = Plecak Starego (Zabierz), 1 = Twoj Pasek (Daj Staremu)
    int sel = 0;
    const char* status = "[LEWO/PRAWO] Zmien plecak | [W/S] Wybierz | [ENTER/SPACJA] Przenies | [F/ESC] Zamknij";
    while (sh_get_char() != 0);
    while (1) {
        tex2d_rect(130, 120, 764, 480, 0x00141C2E);
        tex2d_rect(130, 120, 764, 34, 0x00006644);
        draw_string(150, 129, "EKWIPUNEK TOWARZYSZA (STARY Z MLEKIEM) | WYMIANA RZECZY", 0x00FFFF00);
        draw_string(150, 166, br_ally_has_spear(a_idx) ? "STATUS STAREGO: UZBROJONY W WLOCZNIE (45 DMG)!" : "STATUS STAREGO: BEZ BRONI (Daj mu WLOC z prawej!)", br_ally_has_spear(a_idx) ? 0x0000FF00 : 0x00FFAA00);

        draw_string(160, 200, "PLECAK STAREGO (Zabierz):", col_side == 0 ? 0x00FFFF00 : 0x00AAAAAA);
        draw_string(520, 200, "TWOJ PASEK 1-9 (Daj mu):", col_side == 1 ? 0x00FFFF00 : 0x00AAAAAA);

        for (int i = 0; i < 9; i++) {
            int ry = 228 + i * 32;
            // Lewa kolumna: Plecak Starego
            int a_tid = br_allies[a_idx].inv_type[i], a_cnt = br_allies[a_idx].inv_cnt[i];
            tex2d_rect(160, ry, 310, 26, (col_side == 0 && sel == i) ? 0x00245888 : 0x000E1626);
            if (a_tid > 0 && a_cnt > 0) {
                char lb[16] = {0};
                const char* sn = br_slot_short(a_tid);
                lb[0]=sn[0]; lb[1]=sn[1]; lb[2]=sn[2]; lb[3]=sn[3]; lb[4]=' '; lb[5]='x'; lb[6]=(char)('0'+a_cnt);
                draw_string(174, ry + 6, lb, 0x0000FF88);
            } else draw_string(174, ry + 6, "(pusty slot)", 0x00445566);

            // Prawa kolumna: Twoj pasek 1..9
            int p_tid = br_inv_type[i], p_cnt = br_inv_cnt[i];
            tex2d_rect(520, ry, 330, 26, (col_side == 1 && sel == i) ? 0x00245888 : 0x000E1626);
            if (p_tid > 0 && p_cnt > 0) {
                char lb[16] = {0};
                const char* sn = br_slot_short(p_tid);
                lb[0]=sn[0]; lb[1]=sn[1]; lb[2]=sn[2]; lb[3]=sn[3]; lb[4]=' '; lb[5]='x'; lb[6]=(char)('0'+p_cnt);
                draw_string(534, ry + 6, lb, 0x0000FFFF);
            } else draw_string(534, ry + 6, "(pusty slot)", 0x00445566);
        }

        tex2d_rect(150, 535, 724, 34, 0x000A101C);
        draw_string(162, 544, status, 0x0000FFFF);

        char k = 0; while ((k = sh_get_char()) == 0) kernel_delay_ms(10);
        if (k == 27 || k == 'f' || k == 'F') break;
        if (k == 'a' || k == 'A' || k == 0x13 || k == 'd' || k == 'D' || k == 0x14) col_side = !col_side;
        if (k == 'w' || k == 'W' || k == 0x11) sel = (sel + 8) % 9;
        if (k == 's' || k == 'S' || k == 0x12) sel = (sel + 1) % 9;
        if (k == 10 || k == 13 || k == ' ') {
            if (col_side == 0) {
                // Zabierz od Starego do siebie
                int tid = br_allies[a_idx].inv_type[sel];
                if (tid > 0 && br_allies[a_idx].inv_cnt[sel] > 0 && br_inv_give(tid, 1)) {
                    if (--br_allies[a_idx].inv_cnt[sel] <= 0) br_allies[a_idx].inv_type[sel] = 0;
                    status = "Zabrano przedmiot z plecaka Starego!";
                }
            } else {
                // Daj Staremu ze swojego paska (Latarki id==2 nie oddajemy)
                int tid = br_inv_type[sel];
                if (tid == 2) { status = "Nie mozesz oddac swojej jedynej latarki!"; continue; }
                if (tid > 0 && br_inv_cnt[sel] > 0 && br_ally_give(a_idx, tid, 1)) {
                    if (--br_inv_cnt[sel] <= 0) br_inv_type[sel] = 0;
                    status = (tid == 7) ? "DANO STARYMU WLOCZNIE! Teraz zadaje 45 DMG!" : "Przekazano przedmiot Staremu!";
                }
            }
        }
    }
    while (sh_get_char() != 0);
}


static void br_drop_mob_loot(int mob_type, int mx, int my)
{
    int drops[3] = {0, 0, 0};
    if (mob_type == 2) { drops[0] = 32; drops[1] = 34; }
    else if (mob_type == 4) { drops[0] = 32; drops[1] = 20; }
    else if (mob_type == 5) { drops[0] = 34; drops[1] = 32; drops[2] = 35; }
    else if (mob_type == 1) { drops[0] = 34; drops[1] = 13; }
    else { drops[0] = 20; }

    for (int d = 0; d < 3; d++) {
        if (drops[d] == 0) continue;
        for (int ei = 1; ei < BR_MAX_ENT; ei++) {
            if (!br_ents[ei].active || !br_ents[ei].alive) {
                br_ents[ei] = (BREntity){1, 1, drops[d], mx + (d - 1) * 55, my + (d % 2) * 45, 1, 1, 70, 0, 0, 0, 0, 0, 0, 0, 0, 0};
                break;
            }
        }
    }
}

void backroom_explorer_game(void)
{
    if (!framebuffer) return;
    br_init_assets();
    int custom_loaded = 0, dm_mode = 0, arena_dim = 48;
    uint8_t peer_ip[4] = {10, 0, 2, 2};
    uint16_t peer_port = BR_DM_PORT;
    static char ip_input[20] = "10.0.2.2";

    while (1) {
        tex2d_cls(0x00101420);
        const char* labels[7] = {
            "1. EKSPEDYCJA SOLO (Proceduralne Backroomsy)",
            "2. KONTYNUUJ EKSPEDYCJE (Wczytaj BACKROOM.SAV)",
            "3. POZIOM TRUDNOSCI (Lewo/Prawo):",
            "4. CO-OP MULTIPLAYER: ZALOZ SERWER (HOST)",
            "5. CO-OP MULTIPLAYER: PRZEGLADARKA LOBBY",
            "6. USTAWIENIA GRAFIKI [O]",
            "7. WYJSCIE DO KONSOLI"
        };
        const char* vals[7] = { "[ENTER]", "[ENTER]", br_diff_lbl[br_diff_idx], "[ENTER]", "[ENTER]", "[ENTER]", "[ESC]" };
        int sel = 0;
        int act = tex_window_dialog("BACKROOMS EXPLORER - SURVIVAL HORROR (CO-OP)", labels, vals, 7, &sel);
        if (act == -1 || (sel == 6 && act == 1)) { sh_render_screen(1); return; }
        if (sel == 2 && (act == 1 || act == 2 || act == -2)) {
            br_diff_idx = (br_diff_idx + (act == -2 ? 2 : 1)) % 3;
            continue;
        }
        if (sel == 5 && act == 1) { br_gfx_options_ui(); continue; }
        if (sel == 0 && act == 1) { custom_loaded = 0; dm_mode = 0; break; }
        if (sel == 1 && act == 1) {
            if (br_load_host_progress()) { custom_loaded = 2; dm_mode = 0; break; }
        }
        if (sel == 2 && act == 1) {
            if (!br_prompt_map_size(&arena_dim)) continue;
            br_cur_w = arena_dim; br_cur_h = arena_dim;
            br_reset_doors();
            for (int x = 0; x < BR_MAX_W; x++)
                for (int y = 0; y < BR_MAX_H; y++)
                    br_map[x][y] = (x == 0 || y == 0 || x >= br_cur_w - 1 || y >= br_cur_h - 1) ? 1 : 0;
            for (int i = 0; i < BR_MAX_ENT; i++) br_ents[i].active = 0;
            for (int i = 0; i < BR_MAX_PROJ; i++) br_projs[i].active = 0;
            br_start_gx = 2; br_start_gy = 2;
            br_map_editor();
            for (int bx = 0; bx < br_cur_w; bx++) { br_map[bx][0] = 1; br_map[bx][br_cur_h - 1] = 1; }
            for (int by = 0; by < br_cur_h; by++) { br_map[0][by] = 1; br_map[br_cur_w - 1][by] = 1; }
            if (br_start_gx < 1 || br_start_gx >= br_cur_w - 1) br_start_gx = 2;
            if (br_start_gy < 1 || br_start_gy >= br_cur_h - 1) br_start_gy = 2;
            br_map[br_start_gx][br_start_gy] = 0;
            while (sh_get_char() != 0);
            for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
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
                int m_sel = 0;
                const char* m_opts[2] = {"1. GENEROWANA ARENA DEATHMATCH (16x16..64x64)", "2. WCZYTAJ WLASNA MAPE Z DYSKU (.W3D)"};
                if (tex_window_dialog("WYBIERZ MAPE DO MECZU DEATHMATCH", m_opts, 0, 2, &m_sel) == -1) continue;
                if (m_sel == 1) {
                    static char dm_fn[16] = "MAPA1.W3D";
                    if (fs_file_dialog(0, "WYBIERZ MAPE DEATHMATCH (.W3D)", dm_fn) && br_load_custom_map(dm_fn)) custom_loaded = 1;
                    else continue;
                } else {
                    if (!br_prompt_map_size(&arena_dim)) continue;
                    custom_loaded = 0;
                }
                dm_mode = 1; break;
            }
            if (sel == 4 && br_lobby_browser_ui(ip_input, peer_ip)) { dm_mode = 2; break; }
        }
    }

    int level = 1, hp = 100, armor = 0, ammo = 50, score = 0, stamina = 100;
    int thirst = 100, hunger = 100, sanity = 100, flashlight_on = 1, battery = 100, torch_fuel = 100, surv_tick = 0;
    int gren_inv[14] = {0,0,0,0,0,0,0,0,0,0,0, 2, 1, 1}, gren_type = 11;
    int cur_weapon = 1, has_weapons[7] = {0, 1, 0, 0, 0, 0, 0};
    int active_slot = 0;
    br_inv_reset();
    int buff_speed = 0, buff_strength = 0, buff_jammer = 0, peer_jammed = 0;
    int my_frags = 0, peer_frags = 0;
    int px = 33 * 256 + 128; // Lokalnie 33 -> Swiatowo X = 1
    int py = 32 * 256 + 128; // Lokalnie 32 -> Swiatowo Y = 0
    int angle = 180;         // Patrzysz prosto na Starego na (0, 0)

    if (dm_mode > 0) {
        br_cur_w = 64; br_cur_h = 64; br_reset_doors();
        for (int x = 0; x < 64; x++) for (int y = 0; y < 64; y++) br_map[x][y] = 0;
        for (int i = 0; i < BR_MAX_ENT; i++) br_ents[i].active = 0;
        for (int i = 0; i < BR_MAX_PROJ; i++) br_projs[i].active = 0;
        unsigned int tsc_s; __asm__ volatile ("rdtsc" : "=a"(tsc_s));
        br_state.world_seed = tsc_s ? tsc_s : 2026001;
        br_state.level = 1; br_state.explored_chunks = 0; br_state.collected_cnt = 0;
        br_win_ox = -32; br_win_oy = -32;
        if (dm_mode == 1) {
            px = 33 * 256 + 128; py = 32 * 256 + 128; angle = 180;
            br_world_px = 1 * 256 + 128; br_world_py = 0 * 256 + 128;
            br_ents[0] = (BREntity){1, 1, 31, 33 * 256 + 128, 33 * 256 + 128, 100, 100, 80, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        } else {
            px = 33 * 256 + 128; py = 33 * 256 + 128; angle = 180;
            br_world_px = 1 * 256 + 128; br_world_py = 1 * 256 + 128;
            br_ents[0] = (BREntity){1, 1, 31, 33 * 256 + 128, 32 * 256 + 128, 100, 100, 80, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        }
        br_ents[1] = (BREntity){1, 1, 6, 32 * 256 + 128, 32 * 256 + 128, 9999, 9999, 90, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        net_nat_open_port(BR_DM_PORT);
        char my_ip_txt[20]; net_format_ip(net_my_ip, my_ip_txt);
        char pub_ip_txt[20]; net_format_ip(net_public_ip_ok ? net_public_ip : net_my_ip, pub_ip_txt);
        tex2d_cls(0x000A1020);
        tex2d_rect(180, 200, 664, 250, 0x00142038);
        draw_string(205, 230, "WOLF3D LOBBY | IP LAN:", 0x0000FFFF);
        draw_string(400, 230, my_ip_txt, 0x0000FF00);
        draw_string(545, 230, "PUBLICZNE IP:", 0x00FFFF00);
        draw_string(665, 230, pub_ip_txt, 0x0000FF00);
        draw_string(205, 275, dm_mode == 1 ? "HOST: Lobby widoczne w sieci! Oczekiwanie na gracza..." : "KLIENT: Laczenie z wybranym serwerem...", 0x00FFFF00);
        draw_string(205, 315, net_upnp_ok ? "PORT UDP 7777: OTWARTY AUTOMATYCZNIE (UPnP/NAT-PMP)" : "PORT UDP 7777: GOTOWY (STUN / HOLE PUNCHING)", 0x0000FF88);
        draw_string(205, 370, "[ESC] Anuluj", 0x00FF6666);

        BRNetPkt hello = {{'W','3','D','M'}, (uint8_t)(dm_mode == 1 ? 11 : 10), (int16_t)px, (int16_t)py, (int16_t)angle, 100, (int16_t)(br_state.world_seed & 0x7FFF), (uint8_t)br_diff_idx, (uint8_t)((br_state.world_seed >> 15) & 0xFF)};
        int attempts = 0, connected = 0;
        while (!connected) {
            if (sh_get_char() == 27) { sh_render_screen(1); return; }
            if (dm_mode == 1) {
                BRLobbyBeacon bcn = {{'W','3','D','L'}, "LOTOS_HOST", (uint8_t)br_cur_w, {net_public_ip[0],net_public_ip[1],net_public_ip[2],net_public_ip[3]}, {net_my_ip[0],net_my_ip[1],net_my_ip[2],net_my_ip[3]}};
                uint8_t bcast_l[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
                net_send_raw_eth(bcast_l, 0x88BA, &bcn, sizeof(bcn));
                uint8_t bcast_ip4[4] = {255,255,255,255};
                udp_send(BR_DM_PORT, bcast_ip4, BR_DM_PORT, &bcn, sizeof(bcn));
                uint8_t sip[4]; uint16_t sport = 0, rlen = 0; BRNetPkt rx;
                if (udp_recv(BR_DM_PORT, sip, &sport, (uint8_t*)&rx, sizeof(rx), &rlen) && rlen >= sizeof(BRNetPkt) && rx.magic[0] == 'W') {
                    for (int i = 0; i < 4; i++) peer_ip[i] = sip[i];
                    peer_port = sport; br_ents[0].x = rx.x; br_ents[0].y = rx.y;
                    br_dm_send(peer_ip, peer_port, &hello);
                    uint8_t* mflat = (uint8_t*)br_map;
                    uint8_t bcast_m[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
                    static uint8_t mpkt[1030];
                    for (int rep = 0; rep < 3; rep++) {
                        for (int p = 0; p < 4; p++) {
                            mpkt[0] = (uint8_t)p; mpkt[1] = (uint8_t)br_cur_w; mpkt[2] = (uint8_t)br_cur_h;
                            for (int b = 0; b < 1024; b++) mpkt[3 + b] = mflat[p * 1024 + b];
                            net_send_raw_eth(bcast_m, 0x88B7, mpkt, 1027);
                            udp_send(BR_DM_PORT, peer_ip, peer_port, mpkt, 1027);
                            kernel_delay_ms(6);
                        }
                        uint8_t epkt[1027];
                        for (int b = 0; b < 1027; b++) epkt[b] = 0;
                        epkt[0] = 4; epkt[1] = (uint8_t)br_cur_w; epkt[2] = (uint8_t)br_cur_h;
                        for (int ei = 1; ei < 64 && ei < BR_MAX_ENT; ei++) {
                            int off = 3 + ei * 8;
                            epkt[off + 0] = (uint8_t)(br_ents[ei].active ? 1 : 0);
                            epkt[off + 1] = (uint8_t)(br_ents[ei].alive ? 1 : 0);
                            epkt[off + 2] = (uint8_t)br_ents[ei].type;
                            epkt[off + 3] = (uint8_t)(br_ents[ei].x & 0xFF);
                            epkt[off + 4] = (uint8_t)((br_ents[ei].x >> 8) & 0xFF);
                            epkt[off + 5] = (uint8_t)(br_ents[ei].y & 0xFF);
                            epkt[off + 6] = (uint8_t)((br_ents[ei].y >> 8) & 0xFF);
                            epkt[off + 7] = (uint8_t)(br_ents[ei].hp > 255 ? 255 : br_ents[ei].hp);
                        }
                        net_send_raw_eth(bcast_m, 0x88B7, epkt, 1027);
                        udp_send(BR_DM_PORT, peer_ip, peer_port, epkt, 1027);
                        kernel_delay_ms(6);
                    }
                    connected = 1;
                }
            } else {
                br_dm_send(peer_ip, peer_port, &hello);
                uint8_t sip[4]; uint16_t sport = 0, rlen = 0; BRNetPkt rx;
                if (udp_recv(BR_DM_PORT, sip, &sport, (uint8_t*)&rx, sizeof(rx), &rlen) && rlen >= sizeof(BRNetPkt) && rx.magic[0] == 'W') {
                    br_state.world_seed = ((uint32_t)rx.frags & 0x7FFFU) | (((uint32_t)rx.hit_dmg) << 15);
                    if (rx.firing < 3) br_diff_idx = rx.firing;
                    br_last_chunk_x = -999; br_last_chunk_y = -999;
                    br_sync_infinite_window(br_qual_steps[br_qual_idx], dm_mode, 0);
                    br_ents[0].x = rx.x; br_ents[0].y = rx.y;
                    for (int ei = 1; ei < BR_MAX_ENT; ei++) br_ents[ei].active = 0;
                    int got_parts = 0; uint8_t* mflat = (uint8_t*)br_map;
                    for (int mw = 0; mw < 50 && got_parts < 31; mw++) {
                        uint8_t mmac[6]; uint16_t met = 0; static uint8_t mraw[1520];
                        uint16_t mlen = net_recv_raw_eth(mmac, &met, mraw, 1500);
                        if (met == ETH_TYPE_IPV4 && mlen >= 28 + 1027 && mraw[9] == IP_PROTO_UDP) { mlen -= 28; for (int k = 0; k < mlen; k++) mraw[k] = mraw[28 + k]; met = 0x88B7; }
                        if (mlen >= 1027 && met == 0x88B7 && mraw[0] < 4) {
                            int p = mraw[0];
                            if (mraw[1] >= 16 && mraw[1] <= 64) { br_cur_w = mraw[1]; br_cur_h = mraw[2]; }
                            for (int b = 0; b < 1024; b++) mflat[p * 1024 + b] = mraw[3 + b];
                            got_parts |= (1 << p);
                        } else if (mlen >= 1027 && met == 0x88B7 && mraw[0] == 4) {
                            for (int ei = 1; ei < 64 && ei < BR_MAX_ENT; ei++) {
                                int off = 3 + ei * 8;
                                int act_e = mraw[off + 0];
                                int alv_e = mraw[off + 1];
                                int typ_e = mraw[off + 2];
                                int ex_e  = (int)mraw[off + 3] | ((int)mraw[off + 4] << 8);
                                int ey_e  = (int)mraw[off + 5] | ((int)mraw[off + 6] << 8);
                                int hp_e  = (int)mraw[off + 7];
                                br_ents[ei] = (BREntity){act_e, alv_e, typ_e, ex_e, ey_e, hp_e > 0 ? hp_e : 80, hp_e > 0 ? hp_e : 80, 80, 0, 0, 0, 0};
                            }
                            got_parts |= (1 << 4);
                        }
                        kernel_delay_ms(5);
                    }
px = 33 * 256 + 128; py = 33 * 256 + 128; angle = 180;
connected = 1;
} else if (++attempts >= 50) { sh_render_screen(1); return; }
}
kernel_delay_ms(50);
}
while (sh_get_char() != 0);
} else if (!custom_loaded) {
br_build_dungeon(level);
}
for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
br_rebuild_portal_cache();
pt_mouse_enable();
int weapon_anim = 0, target_ent_idx = -1, target_dist_m = 0;
const char* msg = dm_mode > 0 ? "DEATHMATCH AKTYWNY! [WASD] [Mysz/QE] [LPM/Spacja] [F] Drzwi [F3] Debug" : "WOLF3D: [WASD] Ruch [Mysz/QE] Obrot [Spacja] Strzal [F] Drzwi [F3] Debug";
int br_dirty = 1, br_f3_debug = 0, br_cur_speed = 0;
int prev_lmb = 0, prev_rmb = 0, prev_mmb = 0, net_sync_cd = 0;
int hold_turn_t = 0, hold_move_t = 0;
int hud_init_done = 0, last_hp = -1, last_ar = -1, last_ammo = -1, last_sc = -1, last_lv = -1, last_wp = -1, last_st = -1, last_gt = -1, last_gc = -1, last_pgx = -1, last_pgy = -1;
const char* last_msg = 0;
const unsigned int pitch32 = framebuffer_pitch >> 2;
const unsigned int view_pitch32 = BR_VIEW_W;
static int spr_x[BR_MAX_ENT + BR_MAX_PROJ + 32], spr_y[BR_MAX_ENT + BR_MAX_PROJ + 32];
static int spr_tex_id[BR_MAX_ENT + BR_MAX_PROJ + 32], spr_ent_ref[BR_MAX_ENT + BR_MAX_PROJ + 32];
static int spr_y_shift[BR_MAX_ENT + BR_MAX_PROJ + 32], spr_scale[BR_MAX_ENT + BR_MAX_PROJ + 32];
static int order[BR_MAX_ENT + BR_MAX_PROJ + 32], dists[BR_MAX_ENT + BR_MAX_PROJ + 32];
if (dm_mode == 0 && custom_loaded != 2) {
    br_cur_w = 64; br_cur_h = 64;
    br_win_ox = -32; br_win_oy = -32;
    px = 33 * 256 + 128; py = 32 * 256 + 128; angle = 180;
    br_world_px = 1 * 256 + 128; br_world_py = 0 * 256 + 128;
    br_last_chunk_x = -999; br_last_chunk_y = -999;
    br_sync_infinite_window(br_qual_steps[br_qual_idx], 0, 0);
    for (int sx = 26; sx <= 39; sx++)
        for (int sy = 26; sy <= 39; sy++)
            br_map[sx][sy] = 0;
    br_ents[0] = (BREntity){1, 1, 6, 32 * 256 + 128, 32 * 256 + 128, 9999, 9999, 90, 0, 0, 0, 0, 0, 0, 0, 0, 0};
}
while (hp > 0 || dm_mode > 0) {
if (dm_mode > 0 && hp <= 0) {
peer_frags++; hp = 100; armor = 0; ammo = 50;
int nf = br_cur_w - 4;
int sp_x[4] = {3, nf, 3, nf}, sp_y[4] = {3, nf, nf, 3}, pick = br_rand(0, 3);
px = sp_x[pick] * 256 + 128; py = sp_y[pick] * 256 + 128;
msg = "ZOSTALES TRAFIONY! Odrodzenie na arenie!"; br_dirty = 1;
}
int lvl_up = 0;
        br_map[px >> 8][py >> 8] = 0;
        int32_t old_ox = br_win_ox, old_oy = br_win_oy;
        br_world_px = br_win_ox * 256 + px;
        br_world_py = br_win_oy * 256 + py;
        {
            int32_t vgx = br_world_px >> 8, vgy = br_world_py >> 8;
            for (int vx = -3; vx <= 3; vx++)
                for (int vy_i = -3; vy_i <= 3; vy_i++)
                    br_mark_item_collected((int)(vgx + vx), (int)(vgy + vy_i));
        }
        br_sync_infinite_window(br_qual_steps[br_qual_idx], dm_mode, &lvl_up);
        if (br_win_ox != old_ox || br_win_oy != old_oy) {
            px = (int)(br_world_px - br_win_ox * 256);
            py = (int)(br_world_py - br_win_oy * 256);
            br_dirty = 1;
        }
        if (lvl_up) {
            level = br_state.level;
            msg = (br_state.level == 2) ? "POZIOM 2: W ciemnosci czai sie SMILER (tylko straszy)!" : ((br_state.level == 3) ? "POZIOM 3: Pojawil sie SKIN-STEALER!" : ((br_state.level == 4) ? "POZIOM 4: Uwaga na zoltego PARTYGOERA!" : "POZIOM 5+: Wkraczasz w strefe BACTERII i OGAROW CIENIA!"));
            br_dirty = 1;
        }
        br_state.players[0].x = (int16_t)px; br_state.players[0].y = (int16_t)py; br_state.players[0].angle = (int16_t)angle;
        br_state.players[0].hp = (int16_t)hp; br_state.players[0].armor = (int16_t)armor; br_state.players[0].ammo = (int16_t)ammo;
        int shoot_req = 0, use_req = 0, gren_req = 0;
pt_mdx_accum = 0;
if (pt_mouse_poll()) {
if (pt_mdx_accum != 0) { angle = (angle + (pt_mdx_accum / 2) + 3600) % 360; br_dirty = 1; }
if ((pt_mbtn & 1) && !prev_lmb) shoot_req = 1;
if ((pt_mbtn & 2) && !prev_rmb) use_req = 1;
if ((pt_mbtn & 4) && !prev_mmb) gren_req = 1;
prev_mmb = (pt_mbtn & 4); prev_lmb = (pt_mbtn & 1); prev_rmb = (pt_mbtn & 2);
}
char k = 0;
int drop_req = 0, open_bp = 0, open_chat = 0, open_gfx = 0, open_craft = 0, pickup_struct = 0, open_cmd = 0;
        while ((k = sh_get_char()) != 0) {
            if (k == 27) { pt_mouse_disable(); sh_render_screen(1); return; }
            else if (k == 0x17) { br_f3_debug = !br_f3_debug; br_dirty = 1; }
            else if (k == 0x16 && dm_mode != 2) { msg = br_save_host_progress() ? "ZAPISANO POSTEP EKSPEDYCJI (BACKROOM.SAV)!" : "BLAD zapisu na FAT32!"; br_dirty = 1; }
            else if (k == ' ') shoot_req = 1;
            else if (k == 'f' || k == 'F') use_req = 1;
            else if (k == 'z' || k == 'Z') drop_req = 1;
            else if (k == 'x' || k == 'X') open_bp = 1;
            else if (k == 't' || k == 'T') open_chat = 1;
            else if (k == 'l' || k == 'L') { if (battery > 0) { flashlight_on = !flashlight_on; msg = flashlight_on ? "LATARKA WLACZONA" : "LATARKA WYLACZONA"; } else { flashlight_on = 0; msg = "ROZLADOWANA BATERIA LATARKI!"; } br_dirty = 1; }
            else if (k == 'o' || k == 'O') open_gfx = 1;
            else if (k == 'c' || k == 'C') open_craft = 1;
            else if (k == 'g' || k == 'G') pickup_struct = 1;
            else if (k == '/') open_cmd = 1;
            else if (k >= '1' && k <= '9') {
                active_slot = k - '1';
                int tid = br_inv_type[active_slot];
                if (tid >= 1 && tid <= 6) cur_weapon = tid;
                msg = (tid > 0) ? "Wybrano slot [SPACJA=Uzyj, Z=Wyrzuc, X=Plecak]" : "Pusty slot [X=Otworz Plecak]";
                br_dirty = 1;
            }
        }
                                        if (pickup_struct) {
for (int si = 1; si < BR_MAX_ENT; si++) {
if (!br_ents[si].active || !br_ents[si].alive) continue;
int et = br_ents[si].type;
if (et == 3 || et == 26 || et == 27 || et == 29 || et == 30) {
                        msg = (et == 26) ? "STOL RZEMIESLNICZY: Nacisnij [F] aby otworzyc menu craftingu!" :
                              ((et == 3) ? "OGNISKO: Nacisnij [F] aby piec mieso | [G] Zabierz" :
                              ((et == 27) ? "GARNEK: Nacisnij [F] aby gotowac | [G] Zabierz" :
                              ((et == 29) ? "NAMIOT: Nacisnij [F] aby przespac noc | [G] Zloz" : "BARYKADA")));
int sdx = px - br_ents[si].x; if (sdx < 0) sdx = -sdx;
int sdy = py - br_ents[si].y; if (sdy < 0) sdy = -sdy;
if (sdx < 420 && sdy < 420) {
int item_back = (et == 30) ? 17 : ((et == 29) ? 18 : et);
if (br_inv_give(item_back, 1)) {
br_ents[si].active = 0; br_ents[si].alive = 0; br_dirty = 1;
msg = "Zebrano obiekt z powrotem do ekwipunku!";
}
break;
}
}
}
}
        if (open_craft) {
            pt_mouse_disable();
            br_crafting_ui();
            pt_mouse_enable();
            br_dirty = 1;
        }
        if (open_gfx) {
            pt_mouse_disable();
            br_gfx_options_ui();
            pt_mouse_enable();
            hud_init_done = 0; last_hp = -1; last_ar = -1; last_ammo = -1; last_sc = -1; last_lv = -1; last_wp = -1; last_st = -1; last_msg = 0;
            br_dirty = 1;
        }
                if (open_cmd) {
            char cmdb[40] = "/"; int clen = 1;
            for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
            while (1) {
                tex2d_rect(20, 626, 620, 34, 0x000A1428);
                tex2d_rect(20, 626, 620, 2, 0x00FFFF00);
                draw_string(30, 636, "KOMENDA (/getstary, /tpstary):", 0x00FFFF00);
                draw_string(280, 636, cmdb, 0x0000FF00);
                char ck = 0; while ((ck = sh_get_char()) == 0) kernel_delay_ms(8);
                if (ck == 27) break;
                if (ck == 10 || ck == 13) {
                    while (clen > 0 && cmdb[clen - 1] == ' ') cmdb[--clen] = 0;
                    if (string_equals(cmdb, "/getstary") || string_equals(cmdb, "getstary")) {
                        int a_slot = -1;
                        for (int a = 0; a < BR_MAX_ALLIES; a++) if (!br_allies[a].active) { a_slot = a; break; }
                        if (a_slot == -1) a_slot = 0;
                        int e_slot = -1;
                        for (int ei = 1; ei < BR_MAX_ENT; ei++) if (!br_ents[ei].active || !br_ents[ei].alive) { e_slot = ei; break; }
                        if (e_slot == -1) e_slot = BR_MAX_ENT - 1;
                        int sx = px + ((br_cos_lut[angle] * 280) >> 10);
                        int sy = py + ((br_sin_lut[angle] * 280) >> 10);
                        if ((sx >> 8) >= 1 && (sx >> 8) < 63 && (sy >> 8) >= 1 && (sy >> 8) < 63) br_map[sx >> 8][sy >> 8] = 0;
                        br_ents[e_slot] = (BREntity){1, 1, 31, sx, sy, 150, 150, 70, 0, 0, 0, 0, 0, 0, 0, 0, 0};
                        br_allies[a_slot].active = 1; br_allies[a_slot].recruited = 1; br_allies[a_slot].ent_idx = e_slot; br_allies[a_slot].hp = 150;
                        br_ally_give(a_slot, 23, 1);
                        msg = "PRZYWOLANO STAREGO Z MLEKIEM DO EKIPY! [F = Wymiana plecaka]";
                    } else if (string_equals(cmdb, "/tpstary")) {
                        br_win_ox = -32; br_win_oy = -32;
                        px = 33 * 256 + 128; py = 32 * 256 + 128; angle = 180;
                        br_world_px = 1 * 256 + 128; br_world_py = 0 * 256 + 128;
                        br_last_chunk_x = -999; br_last_chunk_y = -999;
                        br_sync_infinite_window(br_qual_steps[br_qual_idx], 0, 0);
                        for (int sx = 28; sx <= 37; sx++) for (int sy = 28; sy <= 37; sy++) br_map[sx][sy] = 0;
                        br_ents[0] = (BREntity){1, 1, 6, 32 * 256 + 128, 32 * 256 + 128, 9999, 9999, 90, 0, 0, 0, 0, 0, 0, 0, 0, 0};
                        msg = "TELEPORTOWANO DO STAREGO NA (0, 0)!";
                    } else {
                        msg = "Nieznana komenda! Dostepne: /getstary , /tpstary";
                    }
                    break;
                }
                if (ck == 8 && clen > 1) cmdb[--clen] = 0;
                else if (ck >= 32 && ck <= 126 && clen < 32) { cmdb[clen++] = ck; cmdb[clen] = 0; }
            }
            for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
            br_dirty = 1;
        }
        if (open_chat) {
            char cbuf[46] = ""; int clen = 0;
            for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
            while (1) {
                tex2d_rect(20, 626, 620, 34, 0x000A1428);
                tex2d_rect(20, 626, 620, 2, 0x0000FFFF);
                draw_string(30, 636, "CZAT [ENTER=Wyslij, ESC=Anuluj]:", 0x00FFFF00);
                draw_string(295, 636, cbuf, 0x0000FF00);
                char ck = 0; while ((ck = sh_get_char()) == 0);
                if (ck == 27) break;
                if ((ck == 10 || ck == 13) && clen > 0) {
                    br_chat_push("[JA]: ", cbuf);
                    if (dm_mode > 0) {
                        BRNetPkt cpkt = {{'W','3','D','M'}, 6, 0,0,0,0,0, 0,0, 0,0, 0, {0}};
                        for (int ci = 0; ci < clen && ci < 47; ci++) cpkt.chat_txt[ci] = cbuf[ci];
                        br_dm_send(peer_ip, peer_port, &cpkt);
                    }
                    break;
                }
                if (ck == 8 && clen > 0) cbuf[--clen] = 0;
                else if (ck >= 32 && ck <= 126 && clen < 38) { cbuf[clen++] = ck; cbuf[clen] = 0; }
            }
            br_dirty = 1;
        }
        if (br_chat_timer > 0) { if (--br_chat_timer == 0) br_dirty = 1; }
        if (open_bp) {
            int bp_drop = 0;
            br_backpack_ui(&active_slot, &bp_drop);
            if (br_inv_type[active_slot] >= 1 && br_inv_type[active_slot] <= 6) cur_weapon = br_inv_type[active_slot];
            if (bp_drop > 0) {
                for (int ei = 1; ei < BR_MAX_ENT; ei++)
                    if (!br_ents[ei].active || !br_ents[ei].alive) {
                        br_ents[ei] = (BREntity){1, 1, bp_drop, px + ((br_cos_lut[angle]*240)>>10), py + ((br_sin_lut[angle]*240)>>10), 1, 1, 80, 0, 0, 0, 0}; break;
                    }
            }
            for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
            hud_init_done = 0; last_hp = -1; last_ar = -1; last_ammo = -1; last_sc = -1; last_lv = -1; last_wp = -1; last_st = -1; last_msg = 0;
            br_dirty = 1;
        }
        int held_id = br_inv_type[active_slot];
        if (shoot_req) {
            if (held_id == 2 && br_inv_cnt[active_slot] > 0) {
                shoot_req = 0; br_dirty = 1;
                if (battery > 0) { flashlight_on = !flashlight_on; msg = flashlight_on ? "LATARKA: WLACZONA" : "LATARKA: WYLACZONA"; }
                else { flashlight_on = 0; msg = "BRAK ENERGII W LATARCE! Znajdz baterie!"; }
                        } else if ((held_id == 6 || held_id == 7 || held_id == 8) && br_inv_cnt[active_slot] > 0) {
                shoot_req = 0; weapon_anim = 4; br_dirty = 1;
                int dmg_melee = (held_id == 6) ? 85 : ((held_id == 7) ? 55 : 25);
                if (target_ent_idx != -1 && br_ents[target_ent_idx].active && br_ents[target_ent_idx].alive && (br_ents[target_ent_idx].type <= 2 || br_ents[target_ent_idx].type == 4 || br_ents[target_ent_idx].type == 5)) {
                    int sdx = px - br_ents[target_ent_idx].x; if (sdx < 0) sdx = -sdx;
                    int sdy = py - br_ents[target_ent_idx].y; if (sdy < 0) sdy = -sdy;
                    if (sdx < 580 && sdy < 580) {
                        br_ents[target_ent_idx].hp -= dmg_melee;
                        br_ents[target_ent_idx].hurt_timer = 4;
                        br_ents[target_ent_idx].ai_state = 2;
                        if (br_ents[target_ent_idx].hp <= 0) { br_ents[target_ent_idx].alive = 0; br_drop_mob_loot(br_ents[target_ent_idx].type, br_ents[target_ent_idx].x, br_ents[target_ent_idx].y); msg = "POKONANO POTWORA! Wypadly lupy (Mieso / Kly / Futro)!"; }
                        else msg = (held_id == 7) ? "DZGNieto BYTA WLOCZNIA (-55 HP)!" : "UDERZONO BYTA RURA (-25 HP)!";
                    } else msg = "Za daleko na cios! Podejdz blizej!";
                } else msg = (held_id == 7) ? "Machnieto wlocznia!" : "Machnieto metalowa rura!";
            } else if (0) {
                shoot_req = 0; weapon_anim = 4; br_dirty = 1;
                if (target_ent_idx != -1 && br_ents[target_ent_idx].active && br_ents[target_ent_idx].alive && br_ents[target_ent_idx].type <= 2) {
                    int sdx = px - br_ents[target_ent_idx].x; if (sdx < 0) sdx = -sdx;
                    int sdy = py - br_ents[target_ent_idx].y; if (sdy < 0) sdy = -sdy;
                    if (sdx < 460 && sdy < 460) {
                        br_ents[target_ent_idx].hp -= 45;
                        br_ents[target_ent_idx].hurt_timer = 4;
                        br_ents[target_ent_idx].ai_state = 2; // Odrzuca potwora!
                        if (br_ents[target_ent_idx].hp <= 0) { br_ents[target_ent_idx].alive = 0; msg = "POKONANO BYTA WLOCZNIA!"; }
                        else msg = "DZGNieto BYTA WLOCZNIA (-45 HP)!";
                    } else msg = "Za daleko na cios wlocznia! Podejdz blizej!";
                } else msg = "Machnieto wlocznia!";
            } else if (held_id >= 11 && held_id <= 13 && br_inv_cnt[active_slot] > 0) {
                shoot_req = 0; gren_req = 1; gren_type = held_id;
                if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0;
                        } else if ((held_id == 3 || held_id == 17 || held_id == 18 || held_id == 26 || held_id == 27) && br_inv_cnt[active_slot] > 0) {
                shoot_req = 0; br_dirty = 1;
                int drop_x = px + ((br_cos_lut[angle] * 256) >> 10);
                int drop_y = py + ((br_sin_lut[angle] * 256) >> 10);
                int dgx = drop_x >> 8, dgy = drop_y >> 8;
                if (dgx < 1 || dgx >= 63 || dgy < 1 || dgy >= 63) { dgx = px >> 8; dgy = py >> 8; drop_x = px; drop_y = py; }

                if (held_id == 17) {
                    // Barykada stawiana jak blok sciany na siatce (jesli kratka wolna i nie stoisz w jej srodku)
                    if (br_map[dgx][dgy] == 0 && !(dgx == (px >> 8) && dgy == (py >> 8))) {
                        br_map[dgx][dgy] = 9;
                        br_register_placed(9, br_win_ox + dgx, br_win_oy + dgy);
                        if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0;
                        msg = "POSTAWIONO BLOK BARYKADY! [G = Rozbierz blok]";
                        if (dm_mode > 0) { BRNetPkt spkt = {{'W','3','D','M'}, 9, (int16_t)(br_win_ox + dgx), (int16_t)(br_win_oy + dgy), 9, 0, 0, 0, 0}; br_dm_send(peer_ip, peer_port, &spkt); }
                    } else {
                        msg = "Nie mozna postawic bloku barykady w tym miejscu!";
                    }
                } else {
                    // Struktury (Ognisko=3, Stol=26, Garnek=27, Namiot=29) wyrzucane jak zwykly przedmiot na ziemie!
                    if (br_map[dgx][dgy] != 0) { dgx = px >> 8; dgy = py >> 8; drop_x = px; drop_y = py; }
                    int ent_tp = (held_id == 18) ? 29 : held_id;
                    for (int ei = 2; ei < BR_MAX_ENT; ei++) {
                        if (!br_ents[ei].active || !br_ents[ei].alive) {
                            br_ents[ei] = (BREntity){1, 1, ent_tp, dgx * 256 + 128, dgy * 256 + 128, 200, 200, 80, 0, 0, 0, 0, 0, 0, 0, 0, 0};
                            br_register_placed(ent_tp, br_win_ox + dgx, br_win_oy + dgy);
                            if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0;
                            msg = (ent_tp == 3) ? "WYRZUCONO OGNISKO! Podejdz [F] aby piec mieso!" :
                                  ((ent_tp == 26) ? "POSTAWIONO STOL RZEMIESLNICZY! Podejdz [F]!" :
                                  ((ent_tp == 29) ? "ROZBITO NAMIOT! Podejdz [F] aby spac!" : "POSTAWIONO GARNEK! Podejdz [F]!"));
                            if (dm_mode > 0) { BRNetPkt spkt = {{'W','3','D','M'}, 7, (int16_t)(br_win_ox + dgx), (int16_t)(br_win_oy + dgy), (int16_t)ent_tp, 0, 0, 0, 0}; br_dm_send(peer_ip, peer_port, &spkt); }
                            break;
                        }
                    }
                }
            } else if (held_id == 32 && br_inv_cnt[active_slot] > 0) { shoot_req = 0; hunger += 15; if (hunger > 100) hunger = 100; sanity -= 12; if (sanity < 0) sanity = 0; if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0; br_dirty = 1; msg = "ZJEDZONO SUROWE MIESO (+15 Glod, -12 Psych - upiecz na Ognisku!)"; } else if (held_id == 33 && br_inv_cnt[active_slot] > 0) { shoot_req = 0; hunger += 65; if (hunger > 100) hunger = 100; hp += 25; if (hp > 100) hp = 100; if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0; br_dirty = 1; msg = "ZJEDZONO PIECZONE MIESO (+65 Glod, +25 HP)!"; } else if (held_id == 28 && br_inv_cnt[active_slot] > 0) {
shoot_req = 0; br_dirty = 1;
hunger += 75; if (hunger > 100) hunger = 100;
thirst += 45; if (thirst > 100) thirst = 100;
hp += 30; if (hp > 100) hp = 100;
sanity += 20; if (sanity > 100) sanity = 100;
if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0;
msg = "ZJEDZONO CIEPLY POSILEK (+75 Glod, +45 Woda, +30 HP)!";
} else if (held_id == 15 && br_inv_cnt[active_slot] > 0) { shoot_req = 0; hp += 80; if (hp > 100) hp = 100; sanity += 30; if (sanity > 100) sanity = 100; if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0; br_dirty = 1; msg = "UZYTO DUZEJ APTECZKI (+80 HP, +30 PSYCH)!"; } else if (held_id >= 22 && held_id <= 25 && br_inv_cnt[active_slot] > 0) {
                shoot_req = 0; br_dirty = 1;
                if (held_id == 22) {
                    if (hp >= 100) msg = "Masz juz pelne 100 HP!";
                    else { hp += 35; if (hp > 100) hp = 100; if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0; msg = "UZYTO BANDAZA (+35 HP)!"; }
                } else if (held_id == 23) {
                    thirst += 35; if (thirst > 100) thirst = 100;
                    sanity += 25; if (sanity > 100) sanity = 100;
                    if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0;
                    br_inv_give(12, 1); // Zostaje Szklana Butelka (BUTL)!
                    msg = "WYPITO WODE MIGDALOWA (+35 Wody, +25 Psych)! Zostala Szklana Butelka!";
                } else if (held_id == 24) {
                    hunger += 40; if (hunger > 100) hunger = 100;
                    hp += 10; if (hp > 100) hp = 100;
                    if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0;
                    msg = "ZJEDZONO RACJE ZYWNOSCIOWA (+40 Najedzenia, +10 HP)!";
                } else if (held_id == 25) {
                    buff_jammer = 540; if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0; msg = "ZAKLOCACZ RADARU AKTYWNY (18s)!";
                }
            } else {
                shoot_req = 0; msg = "Pusty slot! Wybierz bron [1..9] lub otworz plecak [X]."; br_dirty = 1;
            }
        }
        if (drop_req) {
            br_dirty = 1; int tid = br_inv_type[active_slot];
            if (tid > 1 && br_inv_cnt[active_slot] > 0) {
                int drop_ent = (tid >= 2 && tid <= 3) ? 8 : ((tid == 4) ? 9 : ((tid >= 5 && tid <= 6) ? 21 : tid));
                if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0;
                for (int ei = 1; ei < BR_MAX_ENT; ei++)
                    if (!br_ents[ei].active || !br_ents[ei].alive) {
                        br_ents[ei] = (BREntity){1, 1, drop_ent, px + ((br_cos_lut[angle]*240)>>10), py + ((br_sin_lut[angle]*240)>>10), 1, 1, 80, 0, 0, 0, 0}; break;
                    }
                msg = "Wyrzucono przedmiot/granat z aktywnego slota!";
            } else msg = "Tego przedmiotu nie mozna wyrzucic!";
        }
                if (++surv_tick >= 650) {
            surv_tick = 0;
                                    if (held_id == 14 && br_inv_cnt[active_slot] > 0) {
                torch_fuel -= 1;
                if (torch_fuel <= 0) {
                    torch_fuel = 100;
                    if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0;
msg = "OLEJ W LAMPIE WYPALIL SIE DO ZERA!";
br_dirty = 1;
}
}
            if (held_id == 10 && br_inv_cnt[active_slot] > 0) {
                torch_fuel -= 3;
                if (torch_fuel <= 0) {
                    torch_fuel = 100;
                    if (--br_inv_cnt[active_slot] <= 0) br_inv_type[active_slot] = 0;
                    msg = "POCHODNIA WYPALILA SIE DO ZERA!";
                    br_dirty = 1;
                }
            }
            if (flashlight_on && battery > 0) {
                battery--;
                if (battery <= 0) { battery = 0; flashlight_on = 0; msg = "LATARKA ZGASLA! Bateria rozladowana!"; }
                br_dirty = 1;
            }
            static int hunger_sub = 0;
            hunger_sub ^= 1;
            if (thirst > 0) thirst--;
            if (hunger > 0 && hunger_sub) hunger -= (sh_shift_down ? 2 : 1);
            if (hunger < 0) hunger = 0;
            if (!flashlight_on && sanity > 0) sanity--;
            if (thirst == 0 || hunger == 0) { hp -= 1; msg = "ODWODNIENIE LUB GLOD! Wypij Wode Migdalowa lub zjedz jedzenie!"; br_dirty = 1; }
        }
        if (buff_speed > 0) buff_speed--;
        if (buff_strength > 0) buff_strength--;
        if (buff_jammer > 0) buff_jammer--;
        int move_f = (sh_key_down[0x11] || sh_key_down[0x48]) ? 1 : 0;
int move_b = (sh_key_down[0x1F] || sh_key_down[0x50]) ? 1 : 0;
int move_l = sh_key_down[0x1E] ? 1 : 0;
int move_r = sh_key_down[0x20] ? 1 : 0;
int turn_l = (sh_key_down[0x10] || sh_key_down[0x4B]) ? 1 : 0;
int turn_r = (sh_key_down[0x12] || sh_key_down[0x4D]) ? 1 : 0;
if (turn_l || turn_r) {
if (hold_turn_t < 30) hold_turn_t++;
int turn_step = (hold_turn_t == 1) ? 2 : ((hold_turn_t < 7) ? 0 : 6);
if (turn_step > 0) {
if (turn_l) angle = (angle + 360 - turn_step) % 360;
if (turn_r) angle = (angle + turn_step) % 360;
br_dirty = 1;
}
} else hold_turn_t = 0;
if (move_f || move_b || move_l || move_r) {
if (hold_move_t < 30) hold_move_t++;
int is_sprint = ((sh_shift_down || sh_key_down[0x2A] || sh_key_down[0x36]) && stamina > 5);
int spd = (hold_move_t == 1) ? 18 : ((hold_move_t < 6) ? 0 : (is_sprint ? 74 : 46));
if (buff_speed > 0) spd *= 2; br_cur_speed = spd;
if (spd > 0) {
if (is_sprint && hold_move_t >= 6) { stamina -= 2; if (stamina < 0) stamina = 0; }
int cos_a = br_cos_lut[angle], sin_a = br_sin_lut[angle], vx = 0, vy = 0;
if (move_f) { vx += (cos_a * spd) >> 10; vy += (sin_a * spd) >> 10; }
if (move_b) { vx -= (cos_a * spd) >> 10; vy -= (sin_a * spd) >> 10; }
int st_spd = (hold_move_t == 1) ? 16 : 40;
if (move_l) { int la = (angle + 270) % 360; vx += (br_cos_lut[la] * st_spd) >> 10; vy += (br_sin_lut[la] * st_spd) >> 10; }
if (move_r) { int ra = (angle + 90) % 360;  vx += (br_cos_lut[ra] * st_spd) >> 10; vy += (br_sin_lut[ra] * st_spd) >> 10; }
if (br_can_move_to(px + vx, py, 75, -1)) px += vx;
if (br_can_move_to(px, py + vy, 75, -1)) py += vy;
br_dirty = 1;
}
} else { hold_move_t = 0; br_cur_speed = 0; }
if (br_tp_cd > 0) br_tp_cd--;
unsigned char cur_tp = br_map[px >> 8][py >> 8];
if (0 && cur_tp >= 12) {
int cur_tx = px >> 8, cur_ty = py >> 8, txs[16], tys[16], tcnt = 0, cur_idx = -1;
for (int pi = 0; pi < br_portal_cnt && tcnt < 16; pi++)
if (br_portals[pi].type == cur_tp) {
if (br_portals[pi].x == cur_tx && br_portals[pi].y == cur_ty) cur_idx = tcnt;
txs[tcnt] = br_portals[pi].x; tys[tcnt] = br_portals[pi].y; tcnt++;
}
if (tcnt > 1 && cur_idx != -1) {
int nxt = (cur_idx + 1) % tcnt;
px = txs[nxt] * 256 + 128; py = tys[nxt] * 256 + 128; br_tp_cd = 45;
msg = (cur_tp == 12) ? "TELEPORT ZOLTY!" : (cur_tp == 13 ? "TELEPORT ZIELONY!" : (cur_tp == 14 ? "TELEPORT CZERWONY!" : (cur_tp == 15 ? "TELEPORT NIEBIESKI!" : "TELEPORT FIOLETOWY!")));
br_dirty = 1;
}
}
for (int dx = 1; dx < br_cur_w - 1; dx++)
for (int dy = 1; dy < br_cur_h - 1; dy++)
if (br_map[dx][dy] == 3 && br_door_state[dx][dy] != 0) {
if (br_door_state[dx][dy] == 1) {
if (br_door_open[dx][dy] + 16 >= 255) { br_door_open[dx][dy] = 255; br_door_state[dx][dy] = 2; br_door_timer[dx][dy] = 160; }
else br_door_open[dx][dy] += 16;
br_dirty = 1;
} else if (br_door_state[dx][dy] == 2) {
if (br_door_timer[dx][dy] > 0) br_door_timer[dx][dy]--;
else if ((px >> 8) != dx || (py >> 8) != dy) br_door_state[dx][dy] = 3;
} else if (br_door_state[dx][dy] == 3) {
if (br_door_open[dx][dy] <= 16) { br_door_open[dx][dy] = 0; br_door_state[dx][dy] = 0; }
else br_door_open[dx][dy] -= 16;
br_dirty = 1;
}
}
if (dm_mode == 0 && !custom_loaded && (px >> 8) >= 28 && ((py >> 8) == 15 || (py >> 8) == 16)) {
level++; score += 1500; px = 3 * 256 + 128; py = 15 * 256 + 128; angle = 0;
br_build_dungeon(level); br_rebuild_portal_cache(); msg = "PORTAL! Kolejny poziom!"; br_dirty = 1;
}
if (use_req) {
int fx = (px + (br_cos_lut[angle] * 260) / 1024) >> 8;
int fy = (py + (br_sin_lut[angle] * 260) / 1024) >> 8;
if (fx >= 0 && fx < br_cur_w && fy >= 0 && fy < br_cur_h) {
            for (int si = 0; si < BR_MAX_ENT; si++) {
                                if (br_ents[si].active && br_ents[si].alive && (br_ents[si].type == 3 || br_ents[si].type == 26 || br_ents[si].type == 27 || br_ents[si].type == 29)) {
int sdx = px - br_ents[si].x; if (sdx < 0) sdx = -sdx;
int sdy = py - br_ents[si].y; if (sdy < 0) sdy = -sdy;
if (sdx < 420 && sdy < 420) {
pt_mouse_disable();
if (br_ents[si].type == 26) br_crafting_ui_mode(1);
else if (br_ents[si].type == 3) br_campfire_ui();
                        else if (br_ents[si].type == 27) br_cooking_pot_ui();
else if (br_ents[si].type == 29) {
tex2d_cls(0x0004060C);
draw_string(360, 350, "SPISZ W NAMIOCIE... ODPOCZYNEK...", 0x0000FF88);
kernel_delay_ms(900);
hp += 50; if (hp > 100) hp = 100;
sanity += 60; if (sanity > 100) sanity = 100;
stamina = 100;
msg = "WYSPAŁES SIE W NAMIOCIE! (+50 HP, +60 Psych, 100% Energii)";
}
pt_mouse_enable();
br_dirty = 1;
}
}
if (br_ents[si].active && br_ents[si].alive && br_ents[si].type == 6) {
                    int sdx = px - br_ents[si].x; if (sdx < 0) sdx = -sdx;
                    int sdy = py - br_ents[si].y; if (sdy < 0) sdy = -sdy;
                    if (sdx < 450 && sdy < 450) {
                        pt_mouse_disable();
                        br_talk_to_stary_ui();
                        pt_mouse_enable();
                        br_dirty = 1;
                    }
                }
            }
            if (br_map[fx][fy] == 3) {
br_door_state[fx][fy] = (br_door_state[fx][fy] == 0 || br_door_state[fx][fy] == 3) ? 1 : 3;
msg = (br_door_state[fx][fy] == 1) ? "Otwieranie drzwi..." : "Zamykanie drzwi..."; br_dirty = 1;
if (dm_mode > 0) { BRNetPkt dpkt = {{'W','3','D','M'}, 3, (int16_t)fx, (int16_t)fy, (int16_t)br_door_state[fx][fy], 0, 0, 0, 0}; br_dm_send(peer_ip, peer_port, &dpkt); }
} else if (br_map[fx][fy] == 6) { br_map[fx][fy] = 0; msg = "Odkryto sekretne przejscie!"; br_dirty = 1; }
else if (br_map[fx][fy] == 5) {
if (!custom_loaded) { level++; score += 1500; px = 3 * 256 + 128; py = 15 * 256 + 128; angle = 0; br_build_dungeon(level); br_rebuild_portal_cache(); msg = "ZEJSCIE NIZEJ!"; br_dirty = 1; }
else { pt_mouse_disable(); sh_render_screen(1); return; }
}
}
}
if (gren_req) {
if (0) { }
else {
int gdmg = (gren_type == 13) ? 140 : (gren_type == 12 ? 110 : 90);
int vx = (br_cos_lut[angle] * 64) >> 10, vy = (br_sin_lut[angle] * 64) >> 10;
for (int i = 0; i < BR_MAX_PROJ; i++)
if (!br_projs[i].active) { br_projs[i] = (BRProjectile){1, 3, gren_type, px + vx, py + vy, vx, vy, gdmg, 36, 110, 12}; break; }
if (dm_mode > 0) { BRNetPkt gpkt = {{'W','3','D','M'}, 4, (int16_t)(px + vx), (int16_t)(py + vy), (int16_t)angle, (int16_t)hp, (int16_t)my_frags, 1, (uint8_t)gdmg, (int16_t)vx, (int16_t)vy, (uint8_t)gren_type}; br_dm_send(peer_ip, peer_port, &gpkt); }
msg = "RZUCONO GRANAT!"; br_dirty = 1;
}
}
if (shoot_req) {
br_dirty = 1;
if (ammo <= 0) msg = "BRAK AMUNICJI!";
else {
ammo--; weapon_anim = 4;
for (int step_b = 1; step_b <= 14; step_b++) {
int bx = (px + ((br_cos_lut[angle] * step_b * 128) >> 10)) >> 8;
int by = (py + ((br_sin_lut[angle] * step_b * 128) >> 10)) >> 8;
if (bx <= 0 || bx >= br_cur_w - 1 || by <= 0 || by >= br_cur_h - 1) break;
unsigned char cell_b = br_map[bx][by];
if (cell_b == 11) {
br_map[bx][by] = 0; int ex = bx * 256 + 128, ey = by * 256 + 128;
for (int sp = 0; sp < BR_MAX_PROJ; sp++)
if (!br_projs[sp].active) { br_projs[sp] = (BRProjectile){1, 4, 7, ex, ey, 0, 0, 110, 14, 64, 0}; break; }
for (int ei2 = 0; ei2 < BR_MAX_ENT; ei2++) {
if (!br_ents[ei2].active || !br_ents[ei2].alive) continue;
if (dm_mode == 0 && br_ents[ei2].type >= 3 && br_ents[ei2].type != 6) continue;
int dx = br_ents[ei2].x - ex; if (dx < 0) dx = -dx;
int dy = br_ents[ei2].y - ey; if (dy < 0) dy = -dy;
if (dx < 680 && dy < 680) {
br_ents[ei2].hp -= 110; br_ents[ei2].hurt_timer = 5;
if (br_ents[ei2].hp <= 0) { if (dm_mode > 0 && ei2 == 0) { my_frags++; br_ents[ei2].hp = 100; } else { br_ents[ei2].alive = 0; score += 300; } }
}
}
msg = "BUM! WYSADZILES BECZKE!"; break;
} else if (cell_b != 0 && cell_b != 8 && !(cell_b >= 12 && cell_b <= 20)) break;
}
if (target_ent_idx != -1 && br_ents[target_ent_idx].active && br_ents[target_ent_idx].alive) {
BREntity* te = &br_ents[target_ent_idx]; te->hurt_timer = 3;
int wdmg = (cur_weapon == 6) ? 110 : (cur_weapon == 5 ? 75 : (cur_weapon == 4 ? 50 : (cur_weapon == 3 ? 37 : (cur_weapon == 2 ? 27 : 17)))); if (buff_strength > 0) wdmg = (wdmg * 3) >> 1;
if (dm_mode > 0 && target_ent_idx == 0) { msg = "SOJUSZNIK CO-OP! Nie strzelaj do drugiego badacza!"; } else if (0) {
BRNetPkt hitp = {{'W','3','D','M'}, 2, (int16_t)px, (int16_t)py, (int16_t)angle, (int16_t)hp, (int16_t)my_frags, 1, (uint8_t)(wdmg > 220 ? 220 : wdmg)};
br_dm_send(peer_ip, peer_port, &hitp);
te->hp -= wdmg;
if (te->hp <= 0) { my_frags++; te->hp = 100; msg = "FRAG! Pokonales Gracza 2!"; }
else msg = "TRAFIONO GRACZA 2!";
} else {
te->hp -= wdmg;
if (te->hp <= 0) { te->alive = 0; score += (te->type == 6 ? 5000 : 250); msg = (te->type == 6) ? "BOSS POKONANY!" : "Wrog wyeliminowany!"; }
else msg = "Trafiono przeciwnika!";
}
if (cur_weapon == 5) {
for (int sp = 0; sp < BR_MAX_PROJ; sp++)
if (!br_projs[sp].active) { br_projs[sp] = (BRProjectile){1, 4, 7, te->x, te->y, 0, 0, 80, 12, 64, 0}; break; }
}
}
if (dm_mode > 0) { int bvx = (br_cos_lut[angle] * 110) >> 10, bvy = (br_sin_lut[angle] * 110) >> 10; BRNetPkt spkt = {{'W','3','D','M'}, 5, (int16_t)(px + bvx), (int16_t)(py + bvy), (int16_t)angle, (int16_t)hp, (int16_t)my_frags, 1, 0, (int16_t)bvx, (int16_t)bvy, (uint8_t)(cur_weapon >= 4 ? 10 : 7)}; br_dm_send(peer_ip, peer_port, &spkt); }
}
}
if (weapon_anim > 0) { weapon_anim--; br_dirty = 1; }
if (!sh_shift_down && stamina < 100) { stamina++; br_dirty = 1; }
if (dm_mode > 0) {
if (++net_sync_cd >= 1) {
net_sync_cd = 0;
BRNetPkt txp = {{'W','3','D','M'}, 1, (int16_t)px, (int16_t)py, (int16_t)angle, (int16_t)hp, (int16_t)my_frags, (uint8_t)((weapon_anim > 0 ? 1 : 0) | (buff_jammer > 0 ? 2 : 0)), 0};
br_dm_send(peer_ip, peer_port, &txp);
}
uint8_t sip[4]; uint16_t sport = 0; BRNetPkt rxp;
for (int ulim = 0; ulim < 4 && br_dm_recv(sip, &sport, &rxp); ulim++) {
if (br_ents[0].x != rxp.x || br_ents[0].y != rxp.y || br_ents[0].hp != rxp.hp) br_dirty = 1;
br_ents[0].x = rxp.x; br_ents[0].y = rxp.y;
if (rxp.hp > 0) br_ents[0].hp = rxp.hp;
peer_frags = rxp.frags; peer_jammed = (rxp.firing & 2) ? 1 : 0;
if (0 && rxp.pkt_type == 2) { int _ab = rxp.hit_dmg >> 1; if (_ab > armor) _ab = armor; armor -= _ab; hp -= (rxp.hit_dmg - _ab); msg = "TRAFIONY PRZEZ GRACZA 2!"; br_dirty = 1; }
else if (rxp.pkt_type == 3 && rxp.x >= 0 && rxp.x < br_cur_w && rxp.y >= 0 && rxp.y < br_cur_h) { br_door_state[rxp.x][rxp.y] = (rxp.angle == 3) ? 3 : 1; br_dirty = 1; }
else if (rxp.pkt_type == 4) { for (int i = 0; i < BR_MAX_PROJ; i++) if (!br_projs[i].active) { br_projs[i] = (BRProjectile){1, 6, rxp.proj_tex, rxp.x, rxp.y, rxp.vx, rxp.vy, rxp.hit_dmg, 36, 110, 12}; break; } msg = "UWAGA! Granat Gracza 2!"; br_dirty = 1; }
else if (rxp.pkt_type == 5) { for (int i = 0; i < BR_MAX_PROJ; i++) if (!br_projs[i].active) { br_projs[i] = (BRProjectile){1, 8, rxp.proj_tex, rxp.x, rxp.y, rxp.vx, rxp.vy, 0, 20, 0, 0}; break; } br_dirty = 1; }
else if (rxp.pkt_type == 6) { br_chat_push("[GRACZ 2]: ", rxp.chat_txt); br_dirty = 1; }
else if (rxp.pkt_type == 7) {
    int lx = (int)rxp.x - (int)br_win_ox, ly = (int)rxp.y - (int)br_win_oy;
    if (lx >= 1 && lx < 63 && ly >= 1 && ly < 63) {
        for (int ei = 2; ei < BR_MAX_ENT; ei++) {
            if (!br_ents[ei].active || !br_ents[ei].alive) {
                br_register_placed((int)rxp.angle, (int32_t)rxp.x, (int32_t)rxp.y);
                br_ents[ei] = (BREntity){1, 1, (int)rxp.angle, lx * 256 + 128, ly * 256 + 128, 200, 200, 80, 0, 0, 0, 0, 0, 0, 0, 0, 0};
                br_dirty = 1; break;
            }
        }
    }
}
else if (rxp.pkt_type == 9) {
int lx = (int)rxp.x - (int)br_win_ox, ly = (int)rxp.y - (int)br_win_oy;
if (rxp.angle == 9) { br_register_placed(9, (int32_t)rxp.x, (int32_t)rxp.y); if (lx >= 1 && lx < 63 && ly >= 1 && ly < 63) br_map[lx][ly] = 9; }
else { br_remove_placed((int32_t)rxp.x, (int32_t)rxp.y); if (lx >= 1 && lx < 63 && ly >= 1 && ly < 63) br_map[lx][ly] = 0; }
br_dirty = 1;
}
else if (rxp.pkt_type == 8) {
    br_mark_item_collected((int)rxp.x, (int)rxp.y);
    int lx = (int)rxp.x - (int)br_win_ox, ly = (int)rxp.y - (int)br_win_oy;
    for (int ei = 2; ei < BR_MAX_ENT; ei++) {
        if (br_ents[ei].active && br_ents[ei].alive && (br_ents[ei].x >> 8) == lx && (br_ents[ei].y >> 8) == ly && br_ents[ei].type >= 8) {
            br_ents[ei].alive = 0; br_dirty = 1;
        }
    }
}
}
}
for (int p = 0; p < BR_MAX_PROJ; p++) {
if (!br_projs[p].active) continue;
if (br_projs[p].owner == 8) { br_projs[p].x += br_projs[p].vx; br_projs[p].y += br_projs[p].vy; br_dirty = 1; int gx = br_projs[p].x >> 8, gy = br_projs[p].y >> 8; if (--br_projs[p].fuse <= 0 || gx < 0 || gx >= br_cur_w || gy < 0 || gy >= br_cur_h || br_map[gx][gy] != 0) br_projs[p].active = 0; continue; }
if (br_projs[p].owner == 4 || br_projs[p].owner == 7) { br_dirty = 1; if (--br_projs[p].fuse <= 0) br_projs[p].active = 0; continue; }
if (br_projs[p].owner == 3 || br_projs[p].owner == 6) {
int nx = br_projs[p].x + br_projs[p].vx, ny = br_projs[p].y + br_projs[p].vy;
int ngx = nx >> 8, ngy = ny >> 8;
if (ngx <= 0 || ngx >= br_cur_w - 1 || br_map[ngx][br_projs[p].y >> 8] != 0) br_projs[p].vx = -br_projs[p].vx / 2; else br_projs[p].x = nx;
if (ngy <= 0 || ngy >= br_cur_h - 1 || br_map[br_projs[p].x >> 8][ngy] != 0) br_projs[p].vy = -br_projs[p].vy / 2; else br_projs[p].y = ny;
br_projs[p].vz -= 4; br_projs[p].z += br_projs[p].vz;
if (br_projs[p].z <= 0) { br_projs[p].z = 0; br_projs[p].vz = (-br_projs[p].vz) / 3; br_projs[p].vx = (br_projs[p].vx * 6) / 10; br_projs[p].vy = (br_projs[p].vy * 6) / 10; }
br_dirty = 1;
if (--br_projs[p].fuse <= 0) {
int is_rem = (br_projs[p].owner == 6), ex = br_projs[p].x, ey = br_projs[p].y, gk = br_projs[p].tex_id, dmg_g = br_projs[p].dmg;
br_projs[p].owner = is_rem ? 7 : 4; br_projs[p].tex_id = (gk == 13) ? 10 : 7; br_projs[p].vx = 0; br_projs[p].vy = 0; br_projs[p].z = 64; br_projs[p].fuse = 14;
if (gk == 11) {
    for (int sh = 0; sh < 16; sh++) {
        int ang_sh = (sh * 360) / 16;
        int svx = (br_cos_lut[ang_sh] * 78) >> 10;
        int svy = (br_sin_lut[ang_sh] * 78) >> 10;
        for (int s_i = 0; s_i < BR_MAX_PROJ; s_i++)
            if (!br_projs[s_i].active) {
                br_projs[s_i] = (BRProjectile){1, is_rem ? 9 : 5, 7, ex + svx, ey + svy, svx, svy, 28, 22, 48, 0};
                break;
            }
    }
}
if (is_rem) { int dx = px - ex; if (dx < 0) dx = -dx; int dy = py - ey; if (dy < 0) dy = -dy; if (dx < 640 && dy < 640) { int _ab = dmg_g >> 1; if (_ab > armor) _ab = armor; armor -= _ab; hp -= (dmg_g - _ab); } }
else for (int i = 0; i < BR_MAX_ENT; i++) {
if (!br_ents[i].active || !br_ents[i].alive) continue;
if (!((dm_mode > 0 && i == 0) || (dm_mode == 0 && (br_ents[i].type <= 2 || br_ents[i].type == 6)))) continue;
int dx = br_ents[i].x - ex; if (dx < 0) dx = -dx; int dy = br_ents[i].y - ey; if (dy < 0) dy = -dy;
if (dx < 640 && dy < 640) { br_ents[i].hp -= dmg_g; br_ents[i].hurt_timer = 5; if (br_ents[i].hp <= 0) { if (dm_mode > 0 && i == 0) { my_frags++; br_ents[i].hp = 100; } else { br_ents[i].alive = 0; score += 300; } } }
}
}
continue;
}
br_projs[p].x += br_projs[p].vx; br_projs[p].y += br_projs[p].vy; br_dirty = 1;
int gx = br_projs[p].x >> 8, gy = br_projs[p].y >> 8;
if (gx < 0 || gx >= br_cur_w || gy < 0 || gy >= br_cur_h || (br_map[gx][gy] != 0 && !(br_map[gx][gy] >= 12 && br_map[gx][gy] <= 20))) { br_projs[p].active = 0; continue; }
if (br_projs[p].owner == 5) {
    if (--br_projs[p].fuse <= 0) { br_projs[p].active = 0; continue; }
    for (int ei = 0; ei < BR_MAX_ENT; ei++) {
        if (!br_ents[ei].active || !br_ents[ei].alive) continue;
        if (!((dm_mode > 0 && ei == 0) || (dm_mode == 0 && (br_ents[ei].type <= 2 || br_ents[ei].type == 6)))) continue;
        int ex_d = br_ents[ei].x - br_projs[p].x; if (ex_d < 0) ex_d = -ex_d;
        int ey_d = br_ents[ei].y - br_projs[p].y; if (ey_d < 0) ey_d = -ey_d;
        if (ex_d < 110 && ey_d < 110) {
            br_ents[ei].hp -= br_projs[p].dmg; br_ents[ei].hurt_timer = 3;
            if (br_ents[ei].hp <= 0) { if (dm_mode > 0 && ei == 0) { my_frags++; br_ents[ei].hp = 100; } else { br_ents[ei].alive = 0; score += 250; } }
            br_projs[p].active = 0; break;
        }
    }
    continue;
}
if (br_projs[p].owner == 9 && --br_projs[p].fuse <= 0) { br_projs[p].active = 0; continue; }
int dx = px - br_projs[p].x; if (dx < 0) dx = -dx; int dy = py - br_projs[p].y; if (dy < 0) dy = -dy;
if (dx < 85 && dy < 85) { int _ab = br_projs[p].dmg >> 1; if (_ab > armor) _ab = armor; armor -= _ab; hp -= (br_projs[p].dmg - _ab); br_projs[p].active = 0; msg = (br_projs[p].owner == 9) ? "TRAFIL CIE ODLAMEK GRANATU!" : "TRAFIL CIE POCISK!"; }
}
for (int i = 0; i < BR_MAX_ENT; i++) {
if (!br_ents[i].active) continue;
BREntity* e = &br_ents[i];
if (!e->alive) {
if (dm_mode > 0 && e->type >= 3 && e->type != 6 && ++e->respawn_cd >= 250) { e->alive = 1; e->respawn_cd = 0; br_dirty = 1; }
continue;
}
if (e->hurt_timer > 0) { e->hurt_timer--; br_dirty = 1; }
int dx = px - e->x, dy = py - e->y;
int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
if (e->type == 30) continue;
            if (e->type >= 3 && e->type != 6 && e->type != 4 && e->type != 5) {
if (adx < 210 && ady < 210) { int32_t cgx = br_win_ox + (e->x >> 8), cgy = br_win_oy + (e->y >> 8);
br_mark_item_collected((int)cgx, (int)cgy);
if (dm_mode > 0) { BRNetPkt cpkt = {{'W','3','D','M'}, 8, (int16_t)cgx, (int16_t)cgy, 0, 0, 0, 0, 0}; br_dm_send(peer_ip, peer_port, &cpkt); }
if (e->type == 3) { continue; }
else if (e->type == 4) { ammo += 16; e->alive = 0; msg = "Zebrano amunicje (+16)!"; br_dirty = 1; }
else if (e->type == 5) { score += 500; e->alive = 0; msg = "Zebrano skarb (+500 pkt)!"; br_dirty = 1; }
else if (e->type == 8 && br_inv_give(8, 1)) { e->alive = 0; br_dirty = 1; msg = "Zebrano METALOWA RURE (surowiec do craftingu [C])!"; }
                    else if (e->type == 9 && br_inv_give(9, 1)) { e->alive = 0; br_dirty = 1; msg = "Zebrano KAWALEK METALU (surowiec do craftingu [C])!"; }
                    else if (e->type >= 11 && e->type <= 13 && br_inv_give(e->type, 1)) { e->alive = 0; br_dirty = 1; msg = (e->type == 13) ? "Zebrano DRUT MIEDZIANY (surowiec [C])!" : ((e->type == 12) ? "Zebrano SZKLANA BUTELKE!" : "Zebrano FLARE SWIETLNA!"); }
else if (e->type == 19 && br_inv_give(19, 1)) { e->alive = 0; br_dirty = 1; msg = "Zebrano TASME KLEJACA (surowiec do craftingu [C])!"; }
else if (e->type == 20 && br_inv_give(20, 1)) { e->alive = 0; br_dirty = 1; msg = "Zebrano SZMATKE (surowiec do craftingu [C])!"; }
                    else if ((e->type >= 32 && e->type <= 35) && br_inv_give(e->type, 1)) {
                        e->alive = 0; br_dirty = 1;
                        msg = (e->type == 32) ? "Zebrano SUROWE MIESO (upiecz na Ognisku [F])!" : ((e->type == 34) ? "Zebrano KLY POTWORA (do Wloczni z Klami [C])!" : ((e->type == 35) ? "Zebrano FUTRO BESTII!" : "Zebrano PIECZONE MIESO!"));
                    }
                    else if (e->type == 21 && br_inv_give(21, 1)) {
                        e->alive = 0; br_dirty = 1;
                        msg = "Zebrano KANISTER Z OLEJEM (do Lampy Olejowej [C])!";
                    }
                    else if (e->type == 25) {
                        e->alive = 0; battery += 45; if (battery > 100) battery = 100; br_dirty = 1;
                        msg = "ZEBRANO BATERIE! Energia latarki naladowana (+45%)!";
                    }
                    else if (e->type >= 22 && e->type <= 24) {
                        if (br_inv_give(e->type, 1)) {
                            e->alive = 0; br_dirty = 1;
                            msg = (e->type==22)?"Zebrano BANDAZ (+35 HP)":((e->type==23)?"Zebrano WODE MIGDALOWA":"Zebrano RACJE ZYWNOSCIOWA");
                        }
                    }
                }
                continue;
            }
            if (dm_mode > 0 && i == 0) continue;
if (e->type == 6) continue; // Stary stoi statycznie na (0, 0)!
if (adx < 2400 && ady < 2400) {
    int los = br_has_line_of_sight(e->x, e->y, px, py);
    int player_looking = 0;
    if (los) {
        int to_ex = e->x - px, to_ey = e->y - py;
        int dot = (to_ex * br_cos_lut[angle] + to_ey * br_sin_lut[angle]) >> 10;
        if (dot > 120) player_looking = 1;
    }

    if (player_looking) {
        e->look_timer++;
        if (sanity > 0 && (e->look_timer & 3) == 0) sanity--;
    } else if (e->look_timer > 0) {
        e->look_timer--;
    }

    if ((e->type == 0 || e->type == 2) && (e->look_timer > 14 || (flashlight_on && player_looking && adx + ady < 1100))) {
        e->ai_state = 2; // Chowa sie za rog
    } else if ((e->type == 1 || e->type == 4 || e->type == 5) && e->look_timer > 12) {
        e->ai_state = 3; // Szarza / Atak!
        msg = "UWAGA! BACTERIA CIE ZAUWAZYLA - UCIEKAJ!";
    } else if (adx + ady < 650 && los) {
        e->ai_state = 3;
    } else if (los) {
        e->ai_state = 1; // Spoglada zza rogu
    }

    e->anim_frame = (e->anim_frame + 1) & 15;
    if (++e->ai_cd >= 3) {
        e->ai_cd = 0;
        if (e->ai_state == 1) {
            int egx = e->x >> 8, egy = e->y >> 8;
            int off = (e->anim_frame < 8) ? 36 : -36;
            e->peek_ox = (br_map[egx - 1][egy] != 0 || br_map[egx + 1][egy] != 0) ? 0 : off;
            e->peek_oy = (br_map[egx][egy - 1] != 0 || br_map[egx][egy + 1] != 0) ? 0 : off;
            br_dirty = 1;
        } else if (e->ai_state == 2) {
            e->peek_ox = 0; e->peek_oy = 0;
            int sx = (dx > 0) ? -34 : 34, sy = (dy > 0) ? -34 : 34;
            if (br_can_move_to(e->x + sx, e->y, e->radius, i)) { e->x += sx; br_dirty = 1; }
            if (br_can_move_to(e->x, e->y + sy, e->radius, i)) { e->y += sy; br_dirty = 1; }
            if (!player_looking) e->ai_state = 1;
        } else if (e->ai_state == 3) {
            e->peek_ox = 0; e->peek_oy = 0;
            int spd_e = (e->type == 1) ? (38 + br_state.level * 3) : (28 + br_state.level * 2);
            int sx = (dx > 0) ? spd_e : -spd_e, sy = (dy > 0) ? spd_e : -spd_e;
            if (br_can_move_to(e->x + sx, e->y, e->radius, i)) { e->x += sx; br_dirty = 1; }
            if (br_can_move_to(e->x, e->y + sy, e->radius, i)) { e->y += sy; br_dirty = 1; }
            if (adx < 240 && ady < 240) {
                if (e->shoot_cd <= 0) {
                    if (e->type == 0) {
                        // Smiler tylko straszy (zero obrazen HP, zabiera tylko 8 Psychiki i znika za rog!)
                        sanity -= 8; if (sanity < 0) sanity = 0;
                        e->ai_state = 2;
                        e->shoot_cd = 35;
                        msg = "SMILER WYJAWIL SIE Z CIEMNOSCI I CIE PRZESTRASZYL! (-8 PSYCH)";
                    } else {
                        if (e->type == 0) { sanity -= 8; if (sanity < 0) sanity = 0; e->ai_state = 2; msg = "SMILER CIE PRZESTRASZYL! (-8 PSYCH)"; } else { int raw_d = 12 + br_state.level * 3; if (br_inv_count_total(16) > 0) raw_d >>= 1; hp -= raw_d; }
                        sanity -= 10; if (sanity < 0) sanity = 0;
                        e->shoot_cd = 22;
                        msg = "BYT CIE ZAATAKOWAL! Uciekaj lub uzyj Wloczni/Bandaza!";
                    }
                    br_dirty = 1;
                }
            }
        }
    }
    if (e->shoot_cd > 0) e->shoot_cd--;
}
}
if (br_dirty) {
unsigned int* orig_fb = framebuffer; unsigned int orig_pitch = framebuffer_pitch;
framebuffer = br_backbuf; framebuffer_pitch = BR_VIEW_W * 4;
int dirX = br_cos_lut[angle], dirY = br_sin_lut[angle];
int planeX = (-dirY * 680) / 1024, planeY = (dirX * 680) / 1024;
int any_light = ((flashlight_on && battery > 0) || ((br_inv_type[active_slot] == 10 || br_inv_type[active_slot] == 14) && br_inv_cnt[active_slot] > 0));
const uint64_t ceil_col64 = any_light ? (((uint64_t)0x00242218 << 32) | 0x00242218ULL) : 0x00000000ULL;
const uint64_t floor_col64 = 0x00000000ULL;
int cur_rays = br_res_rays[br_res_idx], cur_strip = br_res_strip[br_res_idx], max_steps = br_qual_steps[br_qual_idx], use_fog = (br_qual_idx >= 3);
for (int r = 0; r < cur_rays; r++) {
int cameraX = ((2 * r * 1024) / cur_rays) - 1024;
int rayDirX = dirX + (planeX * cameraX) / 1024, rayDirY = dirY + (planeY * cameraX) / 1024;
if (rayDirX == 0) rayDirX = 1;
if (rayDirY == 0) rayDirY = 1;
int mapX = px >> 8, mapY = py >> 8;
int deltaDistX = 262144 / (rayDirX < 0 ? -rayDirX : rayDirX);
int deltaDistY = 262144 / (rayDirY < 0 ? -rayDirY : rayDirY);
int stepX = (rayDirX < 0) ? -1 : 1;
int sideDistX = (rayDirX < 0) ? (((px - (mapX << 8)) * deltaDistX) >> 8) : (((((mapX + 1) << 8) - px) * deltaDistX) >> 8);
int stepY = (rayDirY < 0) ? -1 : 1;
int sideDistY = (rayDirY < 0) ? (((py - (mapY << 8)) * deltaDistY) >> 8) : (((((mapY + 1) << 8) - py) * deltaDistY) >> 8);
int hit = 0, side = 0;
int fog_steps = (max_steps > 22) ? 22 : max_steps;
for (int steps = 0; steps < fog_steps && !hit; steps++) {
if (sideDistX < sideDistY) { sideDistX += deltaDistX; mapX += stepX; side = 0; }
else { sideDistY += deltaDistY; mapY += stepY; side = 1; }
if (mapX < 0 || mapX >= br_cur_w || mapY < 0 || mapY >= br_cur_h) hit = 1;
else if (br_map[mapX][mapY] > 0) {
unsigned char cell_h = br_map[mapX][mapY];
if (cell_h == 3 && br_door_open[mapX][mapY] > 0) {
int d_dist = (side == 0) ? (sideDistX - deltaDistX) : (sideDistY - deltaDistY);
int d_wx = (side == 0) ? (py + (d_dist * rayDirY) / 1024) : (px + (d_dist * rayDirX) / 1024);
int d_off = d_wx & 255;
if ((side == 0 && rayDirX > 0) || (side == 1 && rayDirY < 0)) d_off = 255 - d_off;
if (d_off >= br_door_open[mapX][mapY]) hit = 3;
} else if (!(cell_h >= 12 && cell_h <= 16)) hit = cell_h;
}
}
int perpWallDist = (side == 0) ? (sideDistX - deltaDistX) : (sideDistY - deltaDistY);
if (perpWallDist < 32) perpWallDist = 32;
br_zbuf[r] = perpWallDist;
int lineHeight = (BR_VIEW_H * 256) / perpWallDist;
int drawStart = (BR_VIEW_H - lineHeight) >> 1, drawEnd = drawStart + lineHeight;
if (drawStart < 0) drawStart = 0;
if (drawEnd > BR_VIEW_H) drawEnd = BR_VIEW_H;
int wallX = (side == 0) ? (py + (perpWallDist * rayDirY) / 1024) : (px + (perpWallDist * rayDirX) / 1024);
int w_off = wallX & 255;
if ((side == 0 && rayDirX > 0) || (side == 1 && rayDirY < 0)) w_off = 255 - w_off;
if (hit == 3 && mapX >= 0 && mapX < br_cur_w && mapY >= 0 && mapY < br_cur_h) w_off -= br_door_open[mapX][mapY];
if (w_off < 0) w_off = 0;
int texX = w_off >> 3;
int tex_id = (hit >= 17 && hit <= 20) ? (hit - 4) : ((hit >= 1 && hit <= 12) ? hit : 1);
const unsigned int* tex_col = (side == 1) ? br_wall_tex_dark[tex_id][texX] : br_wall_tex[tex_id][texX];
int full_h = lineHeight > 0 ? lineHeight : 1;
int tex_step = (32 << 16) / full_h, tex_pos = (drawStart - ((BR_VIEW_H - full_h) >> 1)) * tex_step;
unsigned int* fb_p = br_backbuf + (r * cur_strip);
int y = 0;
int pairs = cur_strip >> 1, center_diff = r - (cur_rays >> 1); if (center_diff < 0) center_diff = -center_diff;
int has_torch = ((br_inv_type[active_slot] == 10 || br_inv_type[active_slot] == 14) && br_inv_cnt[active_slot] > 0);
int in_beam = ((flashlight_on && battery > 0 && center_diff < (cur_rays / 3)) || has_torch);
for (; y < drawStart; y++) { uint64_t cc = ((y % 28 < 4) && ((r & 15) >= 4 && (r & 15) <= 11)) ? 0x00F4FAFF00F4FAFFULL : ceil_col64; uint64_t* f64 = (uint64_t*)fb_p; for (int pr = 0; pr < pairs; pr++) f64[pr] = cc; fb_p += view_pitch32; }
for (; y < drawEnd; y++) { unsigned int col = tex_col[(tex_pos >> 16) & 31]; tex_pos += tex_step; 
int max_vis = in_beam ? 2600 : 768; // Bez latarki dokladnie 3 bloki (3 * 256 = 768), dalej czern!
if (perpWallDist > max_vis) col = 0x00000000;
else if (perpWallDist > (max_vis * 3) / 4) col = (col >> 3) & 0x001F1F1F;
else if (perpWallDist > max_vis / 2) col = (col >> 2) & 0x003F3F3F;
else if (!in_beam && perpWallDist > 384) col = (col >> 1) & 0x007F7F7F; uint64_t c64 = ((uint64_t)col << 32) | col; uint64_t* f64 = (uint64_t*)fb_p; for (int pr = 0; pr < pairs; pr++) f64[pr] = c64; fb_p += view_pitch32; }
for (; y < BR_VIEW_H; y++) {
    int dy_f = y - (BR_VIEW_H >> 1);
    int f_vis = in_beam ? 80 : 190; // Im nizej ekranu (wieksze dy_f), tym blizej gracza!
    uint64_t fc = (dy_f >= f_vis) ? (((uint64_t)0x0028200E << 32) | 0x0028200EULL) : 0x00000000ULL;
    uint64_t* f64 = (uint64_t*)fb_p;
    for (int pr = 0; pr < pairs; pr++) f64[pr] = fc;
    fb_p += view_pitch32;
}
}
int scnt = 0;
for (int i = 0; i < BR_MAX_ENT; i++) {
if (!br_ents[i].active || !br_ents[i].alive) continue;
int rx = br_ents[i].x - px, ry = br_ents[i].y - py, fwd = (dirX * rx + dirY * ry) >> 10;
if (fwd <= 32) continue;
int side_d = (dirY * rx - dirX * ry) >> 10; if (side_d < 0) side_d = -side_d;
if (side_d > fwd + 160) continue;
spr_x[scnt] = br_ents[i].x + br_ents[i].peek_ox; spr_y[scnt] = br_ents[i].y + br_ents[i].peek_oy; spr_tex_id[scnt] = ((br_ents[i].type <= 2 || br_ents[i].type == 4 || br_ents[i].type == 5) && br_ents[i].ai_state == 3 && (br_ents[i].anim_frame & 4)) ? (br_ents[i].type <= 2 ? (14 + br_ents[i].type) : (13 + br_ents[i].type)) : br_ents[i].type; spr_ent_ref[scnt] = i; spr_y_shift[scnt] = 0; spr_scale[scnt] = 1;
int dx = rx >> 4, dy = ry >> 4; order[scnt] = scnt; dists[scnt] = dx * dx + dy * dy; scnt++;
}
for (int p = 0; p < BR_MAX_PROJ; p++) {
if (!br_projs[p].active) continue;
int rx = br_projs[p].x - px, ry = br_projs[p].y - py, fwd = (dirX * rx + dirY * ry) >> 10;
if (fwd <= 32) continue;
int side_d = (dirY * rx - dirX * ry) >> 10; if (side_d < 0) side_d = -side_d;
if (side_d > fwd + 128) continue;
spr_x[scnt] = br_projs[p].x; spr_y[scnt] = br_projs[p].y; spr_tex_id[scnt] = (br_projs[p].tex_id >= 0 && br_projs[p].tex_id < 32) ? br_projs[p].tex_id : 7;
spr_ent_ref[scnt] = -1; spr_y_shift[scnt] = (br_projs[p].owner == 3 || br_projs[p].owner == 6) ? (64 - br_projs[p].z) : 0;
spr_scale[scnt] = (br_projs[p].owner == 4 || br_projs[p].owner == 7) ? 3 : 1;
int dx = rx >> 4, dy = ry >> 4; order[scnt] = scnt; dists[scnt] = dx * dx + dy * dy; scnt++;
}
for (int pi = 0; 0 && pi < br_portal_cnt; pi++) {
int mx = br_portals[pi].x, my = br_portals[pi].y;
int rx = (mx * 256 + 128) - px, ry = (my * 256 + 128) - py, fwd = (dirX * rx + dirY * ry) >> 10;
if (fwd <= 32) continue;
int side_d = (dirY * rx - dirX * ry) >> 10; if (side_d < 0) side_d = -side_d;
if (side_d > fwd + 160) continue;
spr_x[scnt] = mx * 256 + 128; spr_y[scnt] = my * 256 + 128; spr_tex_id[scnt] = 14 + (br_portals[pi].type - 12);
spr_ent_ref[scnt] = -1; spr_y_shift[scnt] = 0; spr_scale[scnt] = 1;
int dx = rx >> 4, dy = ry >> 4; order[scnt] = scnt; dists[scnt] = dx * dx + dy * dy; scnt++;
}
for (int i = 1; i < scnt; i++) {
int kd = dists[i], ko = order[i], j = i - 1;
while (j >= 0 && dists[j] < kd) { dists[j + 1] = dists[j]; order[j + 1] = order[j]; j--; }
dists[j + 1] = kd; order[j + 1] = ko;
}
target_ent_idx = -1; target_dist_m = 0;
int invDet_s = (planeX * dirY - dirX * planeY) / 64; if (invDet_s == 0) invDet_s = -1;
for (int s = 0; s < scnt; s++) {
int idx = order[s], relX = spr_x[idx] - px, relY = spr_y[idx] - py;
int transformX = (((dirY * relX - dirX * relY) / 64) * 1024) / invDet_s;
int transformY = (((-planeY * relX + planeX * relY) / 64) * 1024) / invDet_s;
if (transformY <= 48) continue;
int spriteScreenX = (BR_VIEW_W / 2) * (1024 + (transformX * 1024) / transformY) / 1024;
int spr_c_diff = (spriteScreenX >> 2) - (cur_rays >> 1); if (spr_c_diff < 0) spr_c_diff = -spr_c_diff;
int spr_lit = ((flashlight_on && battery > 0 && spr_c_diff < (cur_rays / 3)) || ((br_inv_type[active_slot] == 10 || br_inv_type[active_slot] == 14) && br_inv_cnt[active_slot] > 0));
if (transformY > (spr_lit ? 2600 : 768)) continue;
int spriteHeight = (BR_VIEW_H * 256) / transformY;
if (spr_tex_id[idx] == 6) spriteHeight = (spriteHeight * 5) / 4;
if (spr_scale[idx] > 1) spriteHeight = (spriteHeight * 5) / 2;
int full_w = spriteHeight > 0 ? spriteHeight : 1, full_h = full_w;
int base_x = spriteScreenX - (full_w >> 1), base_y = ((BR_VIEW_H - full_h) >> 1) + ((spr_y_shift[idx] * full_h) >> 7);
int ei = spr_ent_ref[idx], tid = spr_tex_id[idx];
if (ei != -1 && (tid <= 2 || tid == 4 || tid == 5 || tid == 6) && base_x <= 512 && base_x + full_w >= 512 && transformY < br_zbuf[cur_rays / 2]) {
target_ent_idx = ei; target_dist_m = (transformY / 128) < 1 ? 1 : (transformY / 128);
}
int c_start = (base_x + (br_spr_x0[tid] * full_w) / 32) & ~(cur_strip - 1);
int c_end = base_x + ((br_spr_x1[tid] + 1) * full_w) / 32;
if (c_start < 0) c_start = 0;
if (c_end > BR_VIEW_W) c_end = BR_VIEW_W;
int drawStartY = base_y + (br_spr_y0[tid] * full_h) / 32, drawEndY = base_y + ((br_spr_y1[tid] + 1) * full_h) / 32;
if (drawStartY < 0) drawStartY = 0;
if (drawEndY > BR_VIEW_H) drawEndY = BR_VIEW_H;
if (c_start >= c_end || drawStartY >= drawEndY) continue;
int spr_tex_step = (32 << 16) / full_h, is_hurt = (ei != -1 && br_ents[ei].hurt_timer > 0), spairs = cur_strip >> 1;
for (int stripe = c_start; stripe < c_end; stripe += cur_strip) {
int ray_idx = stripe / cur_strip;
if (ray_idx < 0 || ray_idx >= cur_rays || transformY >= br_zbuf[ray_idx]) continue;
int texX = ((stripe - base_x) * 32) / full_w;
if (texX < 0 || texX >= 32) continue;
const unsigned int* scol = br_spr_tex[tid][texX];
int stex_pos = (drawStartY - base_y) * spr_tex_step;
unsigned int* fb_p = br_backbuf + (unsigned int)drawStartY * view_pitch32 + stripe;
for (int y = drawStartY; y < drawEndY; y++) {
unsigned int pix = scol[(stex_pos >> 16) & 31]; stex_pos += spr_tex_step;
if (pix != 0) { if (is_hurt) pix = 0x00FF2222; uint64_t p64 = ((uint64_t)pix << 32) | pix; uint64_t* f64 = (uint64_t*)fb_p; for (int pr = 0; pr < spairs; pr++) f64[pr] = p64; }
fb_p += view_pitch32;
}
}
}
tex2d_rect(502, 335, 20, 2, target_ent_idx != -1 ? 0x00FF2222 : 0x0000FF00);
tex2d_rect(511, 326, 2, 20, target_ent_idx != -1 ? 0x00FF2222 : 0x0000FF00);
int wy = 560;
tex2d_rect(492, wy, 40, 112, 0x0022262E);
tex2d_rect(488, wy - 12, 48, 16, 0x00444C58);
tex2d_rect(494, wy - 10, 36, 8, flashlight_on ? 0x00FFFFAA : 0x00181C20);
int h_item = br_inv_type[active_slot];
int swing = weapon_anim * 10;
if (h_item == 8) {
    // Metalowa Rura w rece
    tex2d_rect(504, wy - 50 + swing, 16, 160, 0x0078828E);
    tex2d_rect(508, wy - 50 + swing, 4, 160, 0x00B8C2CE);
} else if (h_item == 7) {
    // Wlocznia (drzewce + metalowy grot)
    tex2d_rect(506, wy - 40 + swing, 12, 150, 0x006E4820);
    tex2d_rect(502, wy - 76 + swing, 20, 38, 0x00D8E2EE);
} else if (h_item == 10) {
    // Plonaca Pochodnia
    tex2d_rect(505, wy - 30, 14, 140, 0x006E4820);
    tex2d_rect(500, wy - 54, 24, 26, 0x00FF5500);
    tex2d_rect(505, wy - 48, 14, 16, 0x00FFFF00);
}
if (br_f3_debug) {
tex2d_rect(10, 10, 310, 126, 0x000A1220); tex2d_rect(10, 10, 310, 2, 0x0000FFFF);
draw_string(18, 16, "LOTOS WOLF3D DEBUG [F3]", 0x00FFFF00);
char b1[12], b2[12], b3[12], b4[12], b5[12], b6[12], b7[12];
br_num_str((int)(br_world_px >> 8), b1); br_num_str((int)(br_world_py >> 8), b2); br_num_str(px, b3); br_num_str(py, b4);
br_num_str(angle, b5); br_num_str(br_cur_speed, b6); br_num_str(br_map[px >> 8][py >> 8], b7);
draw_string(18, 36, "POZYCJA MAPA X/Y:", 0x00CCCCCC); draw_string(165, 36, b1, 0x0000FF00); draw_string(205, 36, "/", 0x00888888); draw_string(220, 36, b2, 0x0000FF00);
draw_string(18, 54, "SUB-PX (256/krat):", 0x00CCCCCC); draw_string(165, 54, b3, 0x0000FFFF); draw_string(225, 54, b4, 0x0000FFFF);
draw_string(18, 72, "KAT PATRZENIA:", 0x00CCCCCC); draw_string(165, 72, b5, 0x00FFFF00); draw_string(200, 72, "deg", 0x00888888);
draw_string(18, 90, "PREDKOSC RUCHU:", 0x00CCCCCC); draw_string(165, 90, b6, 0x00FF8800);
draw_string(18, 108, "KAFELEK POD NOGAMI:", 0x00CCCCCC); draw_string(180, 108, b7, 0x00FFFFFF);
}
if (br_chat_timer > 0) {
    for (int cl = 0; cl < 3; cl++) {
        if (br_chat_log[cl][0]) {
            int cy = (br_f3_debug ? 146 : 14) + cl * 22;
            tex2d_rect(12, cy - 2, 460, 18, 0x000A1220);
            draw_string(18, cy, br_chat_log[cl], (br_chat_log[cl][1] == 'J') ? 0x0000FF88 : 0x00FFFF00);
        }
    }
}
framebuffer = orig_fb; framebuffer_pitch = orig_pitch;
for (int by = 0; by < BR_VIEW_H; by++) {
unsigned int* dst_row = (unsigned int*)((unsigned char*)framebuffer + (unsigned int)by * framebuffer_pitch);
const unsigned int* src_row = br_backbuf + (unsigned int)by * BR_VIEW_W;
int cnt = BR_VIEW_W;
__asm__ volatile ("rep movsl" : "+D"(dst_row), "+S"(src_row), "+c"(cnt) : : "memory");
}
int cur_lv = br_state.level, cur_sc = dm_mode > 0 ? peer_frags : score;
{
tex2d_rect(0, 672, 1024, 96, 0x0012100C); tex2d_rect(0, 672, 1024, 3, 0x00B8A238);
char b_lv[12]; br_num_str(br_state.level, b_lv);
draw_string(8, 684, "POZ:", 0x00FFFF00); draw_string(42, 684, b_lv, 0x0000FF00);
draw_string(62, 684, br_diff_idx == 0 ? "L" : (br_diff_idx == 1 ? "S" : "T"), br_diff_idx == 0 ? 0x0000FF88 : (br_diff_idx == 1 ? 0x00FFAA00 : 0x00FF3333));

draw_string(86, 684, "HP", 0x00FF4444);
tex2d_rect(108, 684, 76, 10, 0x00281010); if (hp > 0) tex2d_rect(108, 684, (hp * 76) / 100, 10, 0x00EE2222);

draw_string(194, 684, "WODA", 0x0044CCFF);
tex2d_rect(232, 684, 76, 10, 0x00102030); if (thirst > 0) tex2d_rect(232, 684, (thirst * 76) / 100, 10, 0x0022AAFF);

draw_string(318, 684, "GLOD", 0x00FFAA22);
tex2d_rect(356, 684, 76, 10, 0x00281C10); if (hunger > 0) tex2d_rect(356, 684, (hunger * 76) / 100, 10, 0x00FF9900);

draw_string(442, 684, "PSYCH", 0x00DD66FF);
tex2d_rect(488, 684, 76, 10, 0x00221028); if (sanity > 0) tex2d_rect(488, 684, (sanity * 76) / 100, 10, 0x00CC44FF);

draw_string(574, 684, flashlight_on ? "BAT[ON]" : "BAT[OFF]", flashlight_on ? 0x00FFFF00 : 0x00777777);
tex2d_rect(646, 684, 76, 10, 0x00242410); if (battery > 0) tex2d_rect(646, 684, (battery * 76) / 100, 10, 0x00FFFF00);

draw_string(732, 684, "BIEG", 0x0000FF88);
tex2d_rect(770, 684, 56, 10, 0x00102818); if (stamina > 0) tex2d_rect(770, 684, (stamina * 56) / 100, 10, 0x0000FF88);
}
if (0)
if (cur_lv != last_lv) { last_lv = cur_lv; char b_lv[8]; br_num_str(cur_lv, b_lv); tex2d_rect(115, 686, 48, 12, 0x00101828); draw_string(115, 686, b_lv, 0x00FFFF00); }
if (hp != last_hp) { last_hp = hp; char b_hp[8]; br_num_str(hp, b_hp); tex2d_rect(195, 686, 38, 12, 0x00101828); draw_string(195, 686, b_hp, 0x0000FF00); }
if (armor != last_ar) { last_ar = armor; char b_ar[8]; br_num_str(armor, b_ar); tex2d_rect(272, 686, 40, 12, 0x00101828); draw_string(272, 686, b_ar, 0x0000FFFF); }
if (ammo != last_ammo) { last_ammo = ammo; char b_am[8]; br_num_str(ammo, b_am); tex2d_rect(400, 686, 56, 12, 0x00101828); draw_string(400, 686, b_am, 0x00FFFFFF); }
if (cur_sc != last_sc) { last_sc = cur_sc; char b_sc[12]; br_num_str(cur_sc, b_sc); tex2d_rect(565, 686, 85, 12, 0x00101828); draw_string(565, 686, b_sc, 0x00FFFFFF); }
if (cur_weapon != last_wp) {
last_wp = cur_weapon;
const char* wname = (cur_weapon == 6) ? "[6] RAILGUN" : (cur_weapon == 5 ? "[5] RAKIETY" : (cur_weapon == 4 ? "[4] PLAZMA" : (cur_weapon == 3 ? "[3] STRZELBA" : (cur_weapon == 2 ? "[2] MP40" : "[1] PISTOLET"))));
tex2d_rect(710, 686, 110, 12, 0x00101828);
draw_string(710, 686, wname, cur_weapon >= 5 ? 0x00FFFF00 : (cur_weapon >= 3 ? 0x00FF00FF : (cur_weapon == 2 ? 0x0000AAFF : 0x00FFFFFF)));
}
if (stamina != last_st) { last_st = stamina; tex2d_rect(885, 688, 52, 10, 0x00182838); if (stamina > 0) tex2d_rect(885, 688, (stamina * 52) / 100, 10, 0x0000FF88); }
{
    for (int sl = 0; sl < 9; sl++) {
        int sx = 20 + sl * 70;
        int tid = br_inv_type[sl], cnt = br_inv_cnt[sl];
        int act = (active_slot == sl);
        tex2d_rect(sx, 704, 66, 16, act ? 0x000055AA : 0x00141E30);
        char lbl[8] = {(char)('1' + sl), ':', '-', '-', '-', '-', 0};
        if (tid > 0 && cnt > 0) {
            const char* sn = br_slot_short(tid);
            lbl[2] = sn[0]; lbl[3] = sn[1]; lbl[4] = sn[2];
            lbl[5] = (tid >= 11 && cnt > 1) ? (char)('0' + cnt) : sn[3];
        }
        draw_string(sx + 3, 708, lbl, act ? 0x00FFFF00 : ((tid > 0 && cnt > 0) ? br_slot_col(tid) : 0x00445566));
    }
    tex2d_rect(660, 704, 270, 16, 0x00101828);
    if (buff_speed > 0)    draw_string(662, 708, "[SPD+100%]", 0x0000FFFF);
    if (buff_strength > 0) draw_string(746, 708, "[DMG+50%]", 0x00FF4444);
    if (buff_jammer > 0)   draw_string(825, 708, "[UKRYTY]", 0x00FFFF00);
}
if (msg != last_msg) { last_msg = msg; tex2d_rect(20, 728, 910, 14, 0x00101828); draw_string(20, 728, msg, 0x00CCCCCC); }
int rx0 = 936, ry0 = 682, rsize = 76, pgx = px >> 8, pgy = py >> 8;
if (pgx != last_pgx || pgy != last_pgy || dm_mode > 0) {
    last_pgx = pgx; last_pgy = pgy;
    static const unsigned int rpal[21] = {0x00081018,0x00446699,0x00446699,0x00FFAA00,0x00446699,0x0000FF00,0x00446699,0x00446699,0x00446699,0x00FFFF00,0x00FF00FF,0x0066FF22,0x00FFFF00,0x0000FF44,0x00FF2222,0x0000FFFF,0x00FF00FF,0x00557799,0x00557799,0x00557799,0x00557799};
    for (int ry = 0; ry < rsize; ry++) {
        int my = (ry * br_cur_h) / rsize;
        unsigned int* rrow = framebuffer + (unsigned int)(ry0 + ry) * pitch32 + rx0;
        for (int rx = 0; rx < rsize; rx++) { int mx = (rx * br_cur_w) / rsize; unsigned char cl = br_map[mx][my]; rrow[rx] = (cl < 21) ? rpal[cl] : 0x00446699; }
    }
    for (int i = 0; i < BR_MAX_ENT; i++) {
        if (!br_ents[i].active || !br_ents[i].alive || !(br_ents[i].type <= 2 || br_ents[i].type == 6)) continue;
        if (dm_mode > 0 && i == 0 && peer_jammed) continue;
        tex2d_rect(rx0 + ((br_ents[i].x >> 8) * rsize) / br_cur_w, ry0 + ((br_ents[i].y >> 8) * rsize) / br_cur_h, 3, 3, (dm_mode > 0 && i == 0) ? 0x0000FFFF : 0x00FF2222);
    }
    tex2d_rect(rx0 + (pgx * rsize) / br_cur_w, ry0 + (pgy * rsize) / br_cur_h, 3, 3, buff_jammer > 0 ? 0x00668899 : 0x00FFFF00);
}
br_dirty = 0;
}
kernel_delay_ms(16);
}
pt_mouse_disable();
tex2d_rect(312, 310, 400, 120, 0x00880000);
draw_string(425, 340, "ZOSTALES POKONANY!", 0x00FFFF00);
draw_string(360, 380, "Nacisnij dowolny klawisz...", 0x00FFFFFF);
while (sh_get_char() == 0);
sh_render_screen(1);
}
#endif
