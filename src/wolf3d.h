#ifndef WOLF3D_H
#define WOLF3D_H

#include "tex2d_engine.h"
#include "net_stack.h"
#include "smp_mt.h"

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

#define W3D_MAX_W  64
#define W3D_MAX_H  64
#define W3D_VIEW_W 1024
#define W3D_VIEW_H 672
#define W3D_RAYS   256
#define W3D_STRIP  4
#define W3D_DM_PORT 7777

static int w3d_cur_w = 48;
static int w3d_cur_h = 48;

static int w3d_sin_lut[360];
static int w3d_cos_lut[360];
static int w3d_trig_ready = 0;

static unsigned int w3d_wall_tex[17][32][32];
static unsigned int w3d_wall_tex_dark[17][32][32];
static unsigned int w3d_spr_tex[26][32][32];
static int w3d_spr_x0[26], w3d_spr_x1[26], w3d_spr_y0[26], w3d_spr_y1[26];
static int w3d_assets_ready = 0;
static int w3d_tex_idx = 1; // 0=16x16, 1=32x32 (Domyslna), 2=48x48, 3=64x64, 4=128x128
static const int w3d_tex_sizes[5] = { 16, 32, 48, 64, 128 };
static const char* w3d_tex_lbl[5] = {
    "16x16 [RETRO DOOM LOW]",
    "32x32 [KLASYCZNA]",
    "48x48 [SREDNIA HD]",
    "64x64 [WYSOKA DETAL]",
    "128x128 [ULTRA HD]"
};
static unsigned int w3d_wall_hd[17][128][128];
static unsigned int w3d_wall_hd_dark[17][128][128];
static unsigned int w3d_spr_hd[26][128][128];
static int w3d_hd_x0[26], w3d_hd_x1[26], w3d_hd_y0[26], w3d_hd_y1[26];
static int w3d_built_tex_sz = 0;

static unsigned int w3d_lerp_col(unsigned int c1, unsigned int c2, int t256)
{
    int r1 = (c1 >> 16) & 0xFF, g1 = (c1 >> 8) & 0xFF, b1 = c1 & 0xFF;
    int r2 = (c2 >> 16) & 0xFF, g2 = (c2 >> 8) & 0xFF, b2 = c2 & 0xFF;
    int r = r1 + (((r2 - r1) * t256) >> 8);
    int g = g1 + (((g2 - g1) * t256) >> 8);
    int b = b1 + (((b2 - b1) * t256) >> 8);
    return ((unsigned int)(r & 0xFF) << 16) | ((unsigned int)(g & 0xFF) << 8) | (unsigned int)(b & 0xFF);
}


static int w3d_zbuf[2048];
static int w3d_res_idx  = 2;
static int w3d_qual_idx = 2;
static int w3d_mt_enabled = 1;
static int w3d_mt_threads = 10;
static const int w3d_res_rays[6]  = { 64, 128, 256, 512, 1024, 2048 };
static const int w3d_res_strip[6] = { 16,   8,   4,   2,    1,    1 };
static const char* w3d_res_lbl[6] = {
    "64x672 [TURBO PENTIUM]",
    "128x672 [SZYBKA]",
    "256x672 [DOMYSLNA]",
    "512x672 [OSTRO]",
    "1024x672 [NATYWNA 1:1 FULL]",
    "2048x653 [TEST SMP 2048]"
};
static const int w3d_qual_steps[4] = { 32, 48, 72, 96 };
static const char* w3d_qual_lbl[4] = {
    "1/4 [ZASIEG 32 - TURBO]",
    "2/4 [ZASIEG 48 - SZYBKA]",
    "3/4 [ZASIEG 72 - STANDARD]",
    "4/4 [ZASIEG 96 + MGLA GLEBI]"
};
static void w3d_rebuild_hd_textures(void);

static void w3d_init_trig(void)
{
    if (w3d_trig_ready) return;
    w3d_trig_ready = 1;
    for (int d = 0; d < 360; d++) {
        int a = d % 360, sign = 1;
        if (a >= 180) { a -= 180; sign = -1; }
        int num = 4 * a * (180 - a), den = 40500 - a * (180 - a);
        w3d_sin_lut[d] = sign * ((num * 1024) / (den ? den : 1));
    }
    for (int d = 0; d < 360; d++) w3d_cos_lut[d] = w3d_sin_lut[(d + 90) % 360];
}

static void w3d_init_assets(void)
{
    w3d_init_trig();
    if (w3d_assets_ready) return;
    w3d_assets_ready = 1;

    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            int mortar = (y % 8 == 0) || (((y / 8) & 1) ? (x % 16 == 8) : (x % 16 == 0));
            w3d_wall_tex[1][x][y] = mortar ? 0x00181820 : (((x + y) & 1) ? 0x00584C48 : 0x00463C38);
            int sm = (y % 16 == 0) || (x % 16 == 0);
            unsigned int st_col = sm ? 0x00141C18 : (((x * 3 + y) & 4) ? 0x002A4438 : 0x0022362C);
            if (y > 22 && ((x * 7 + y) % 5 == 0)) st_col = 0x00186622;
            w3d_wall_tex[2][x][y] = st_col;
            unsigned int dcol = (x < 2 || x > 29 || y < 2 || y > 29) ? 0x00282C34 : 0x005A626E;
            if (x >= 10 && x <= 21 && y >= 5 && y <= 14 && (x % 3 == 0 || y == 5 || y == 14)) dcol = 0x00101216;
            if (x >= 23 && x <= 26 && y >= 15 && y <= 19) dcol = 0x00FFAA00;
            w3d_wall_tex[3][x][y] = dcol;
            unsigned int bcol = (x < 2 || x > 29 || y < 2 || y > 29) ? 0x002A2624 : 0x004A423E;
            if (x >= 14 && x <= 17 && y >= 12 && y <= 22) bcol = 0x00553311;
            if (x >= 13 && x <= 18 && y >= 6 && y <= 11) bcol = ((x + y) & 1) ? 0x00FFAA00 : 0x00FF3300;
            w3d_wall_tex[4][x][y] = bcol;
            unsigned int ecol = (x < 3 || x > 28 || y < 3 || y > 28) ? 0x00181818 : 0x00145522;
            if (x >= 10 && x <= 21 && y >= 10 && y <= 21) ecol = 0x0000FF44;
            w3d_wall_tex[5][x][y] = ecol;
            unsigned int c6 = mortar ? 0x00101015 : (((x + y) & 1) ? 0x00645248 : 0x0052423A);
            if ((x == y && x > 6 && x < 25) || (x + y == 31 && x > 10 && x < 22)) c6 = 0x000A0A0E;
            w3d_wall_tex[6][x][y] = c6;
            unsigned int c7 = (x < 2 || x > 29 || y < 2 || y > 29) ? 0x00101824 : 0x00243248;
            if (y == 15 || y == 16) c7 = 0x0000FFFF;
            if ((x == 8 || x == 23) && (y > 6 && y < 25)) c7 = 0x000088FF;
            w3d_wall_tex[7][x][y] = c7;
            unsigned int c8w = (x < 2 || x > 29 || y < 2 || y > 29) ? 0x00303844 : 0x00184878;
            if ((x + y) % 10 == 0 && x > 3 && x < 28 && y > 3 && y < 28) c8w = 0x0066CCFF;
            w3d_wall_tex[8][x][y] = c8w;
            unsigned int c9w = (x < 3 || x > 28 || y < 3 || y > 28) ? 0x00885500 : (((x + y) & 1) ? 0x00FFDD22 : 0x00DDA000);
            if (x >= 12 && x <= 19 && y >= 12 && y <= 19) c9w = 0x00EE1122;
            w3d_wall_tex[9][x][y] = c9w;
            unsigned int c10w = (x < 2 || x > 29 || y < 2 || y > 29) ? 0x00181028 : 0x00381458;
            if ((x >= 13 && x <= 18) || (y >= 13 && y <= 18)) c10w = ((x + y) & 1) ? 0x00FF00FF : 0x0000FFFF;
            w3d_wall_tex[10][x][y] = c10w;
            unsigned int c11w = 0x00141820;
            if (x >= 7 && x <= 24 && y >= 6 && y <= 30) {
                c11w = (y == 12 || y == 24) ? 0x0022262E : ((x < 12) ? 0x0044AA22 : 0x00287714);
                if (x >= 13 && x <= 18 && y >= 15 && y <= 21) c11w = ((x + y) & 1) ? 0x00FFFF00 : 0x00CC1100;
            }
            w3d_wall_tex[11][x][y] = c11w;
            w3d_wall_tex[12][x][y] = 0x000A1428;

            // 13..16: Subtelnie rozniace sie tekstury tajnych blokow bez kolizji (17..20)
            w3d_wall_tex[13][x][y] = ((x == 11 && y >= 10 && y <= 14) || (x == 12 && y >= 13 && y <= 16)) ? 0x00242026 : w3d_wall_tex[1][x][y];
            w3d_wall_tex[14][x][y] = (y > 20 && ((x * 5 + y) % 4 == 0)) ? 0x001E5A28 : w3d_wall_tex[2][x][y];
            w3d_wall_tex[15][x][y] = ((x == 15 || x == 16) && y >= 13 && y <= 18) ? 0x0000B8CC : w3d_wall_tex[7][x][y];
            w3d_wall_tex[16][x][y] = (x >= 13 && x <= 18 && y >= 13 && y <= 18) ? 0x00B81828 : w3d_wall_tex[9][x][y];

            for (int t = 1; t <= 16; t++)
                w3d_wall_tex_dark[t][x][y] = (w3d_wall_tex[t][x][y] >> 1) & 0x007F7F7F;
        }
    }

    for (int id = 0; id < 26; id++)
        for (int x = 0; x < 32; x++)
            for (int y = 0; y < 32; y++)
                w3d_spr_tex[id][x][y] = 0;

    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            if (y >= 2 && y <= 5 && x >= 11 && x <= 20) w3d_spr_tex[0][x][y] = 0x00445533;
            else if (y >= 6 && y <= 10 && x >= 12 && x <= 19) w3d_spr_tex[0][x][y] = 0x00FFCC99;
            else if (y >= 11 && y <= 21 && x >= 9 && x <= 22) w3d_spr_tex[0][x][y] = (y == 18) ? 0x00221100 : 0x00886633;
            else if (y >= 22 && y <= 31 && ((x >= 10 && x <= 14) || (x >= 17 && x <= 21))) w3d_spr_tex[0][x][y] = (y >= 29) ? 0x00181818 : 0x00554422;
            if (y >= 13 && y <= 16 && x >= 15 && x <= 25) w3d_spr_tex[0][x][y] = 0x00222830;

            if (y >= 1 && y <= 8 && x >= 10 && x <= 21) w3d_spr_tex[1][x][y] = (y >= 4 && y <= 6 && x >= 12 && x <= 19) ? 0x0000FFFF : 0x00223348;
            else if (y >= 9 && y <= 12 && x >= 6 && x <= 25) w3d_spr_tex[1][x][y] = 0x002266DD;
            else if (y >= 13 && y <= 21 && x >= 9 && x <= 22) w3d_spr_tex[1][x][y] = (y == 18) ? 0x00FFAA00 : ((x >= 14 && x <= 17) ? 0x0000CCFF : 0x001A4499);
            else if (y >= 22 && y <= 31 && ((x >= 9 && x <= 14) || (x >= 17 && x <= 22))) w3d_spr_tex[1][x][y] = (y >= 28) ? 0x00181C24 : 0x00283855;
            if (y >= 13 && y <= 17 && x >= 16 && x <= 28) w3d_spr_tex[1][x][y] = (x >= 26) ? 0x0000FFFF : 0x00444C58;

            if (y >= 3 && y <= 10 && x >= 10 && x <= 21) w3d_spr_tex[2][x][y] = 0x00558844;
            else if (y >= 11 && y <= 22 && x >= 7 && x <= 24) w3d_spr_tex[2][x][y] = 0x00226633;
            else if (y >= 23 && y <= 31 && ((x >= 8 && x <= 14) || (x >= 17 && x <= 23))) w3d_spr_tex[2][x][y] = 0x00183322;
            if (y >= 14 && y <= 18 && x >= 12 && x <= 27) w3d_spr_tex[2][x][y] = 0x00FF3300;

            if (y >= 18 && y <= 29 && x >= 9 && x <= 22) w3d_spr_tex[3][x][y] = ((x >= 14 && x <= 17 && y >= 20 && y <= 27) || (y >= 22 && y <= 25 && x >= 11 && x <= 20)) ? 0x00EE1111 : 0x00EEEEEE;
            if (y >= 19 && y <= 29 && x >= 8 && x <= 23) w3d_spr_tex[4][x][y] = (y == 22 || y == 26) ? 0x00FFAA00 : 0x00335522;
            if ((y >= 16 && y <= 23 && x >= 11 && x <= 20) || (y >= 24 && y <= 29 && x >= 14 && x <= 17) || (y >= 28 && y <= 30 && x >= 11 && x <= 20)) w3d_spr_tex[5][x][y] = 0x00FFDD00;

            if (y >= 1 && y <= 4 && x >= 10 && x <= 21) w3d_spr_tex[6][x][y] = (y == 4) ? 0x00111111 : 0x00775522;
            else if (y >= 5 && y <= 11 && x >= 11 && x <= 20) w3d_spr_tex[6][x][y] = 0x00FFCC99;
            else if (y >= 12 && y <= 23 && x >= 6 && x <= 25) w3d_spr_tex[6][x][y] = (y == 19) ? 0x00221100 : ((x >= 14 && x <= 17) ? 0x00CC1111 : 0x00664418);
else if (y >= 24 && y <= 31 && ((x >= 8 && x <= 14) || (x >= 17 && x <= 23))) w3d_spr_tex[6][x][y] = (y >= 28) ? 0x00111111 : 0x00332211;
if (y >= 14 && y <= 18 && ((x >= 2 && x <= 8) || (x >= 23 && x <= 29))) w3d_spr_tex[6][x][y] = 0x00333844;
int dx = x - 16, dy = y - 16, d2 = dx * dx + dy * dy;
if (d2 <= 36) w3d_spr_tex[7][x][y] = (d2 <= 12) ? 0x00FFFFFF : 0x00FF6600;
if (y >= 15 && y <= 30 && x >= 6 && x <= 25) w3d_spr_tex[8][x][y] = (y <= 17 || y >= 28 || x <= 8 || x >= 23) ? 0x00303844 : ((y == 22 || y == 23) ? 0x0022262E : ((x >= 14 && x <= 17 && y >= 20 && y <= 25) ? 0x00FFCC00 : 0x007A4B1E));
if (y >= 16 && y <= 29 && x >= 7 && x <= 24) w3d_spr_tex[9][x][y] = (y == 16 || y == 29 || x == 7 || x == 24) ? 0x00222834 : ((y >= 20 && y <= 25 && x >= 10 && x <= 21) ? (((x + y) & 1) ? 0x00FF00FF : 0x0000FFFF) : 0x00485468);
if (d2 <= 36) w3d_spr_tex[10][x][y] = (d2 <= 12) ? 0x00FFFFFF : 0x0000FFFF;
if (y >= 11 && y <= 14 && x >= 13 && x <= 19) { w3d_spr_tex[11][x][y] = 0x00FFCC00; w3d_spr_tex[12][x][y] = 0x00CCCCCC; w3d_spr_tex[13][x][y] = 0x0000FFFF; }
if (y >= 15 && y <= 27 && x >= 10 && x <= 21) {
w3d_spr_tex[11][x][y] = ((x % 3 == 0 || y % 3 == 0)) ? 0x00183818 : 0x00338833;
w3d_spr_tex[12][x][y] = (y >= 19 && y <= 22) ? 0x00FFAA00 : 0x00CC2211;
w3d_spr_tex[13][x][y] = ((x + y) & 1) ? 0x00FF00FF : 0x002244AA;
}
// 19=Kamizelka, 20=Pancerz Tytanowy, 21=Epicka Skrzynia
if (y >= 13 && y <= 28 && x >= 8 && x <= 23 && !(y <= 16 && x >= 13 && x <= 18))
w3d_spr_tex[19][x][y] = (x == 8 || x == 23 || y == 28) ? 0x00102855 : ((y == 20 || y == 24) ? 0x0066CCFF : 0x002277EE);
if (y >= 11 && y <= 29 && x >= 6 && x <= 25 && !(y <= 15 && x >= 13 && x <= 18))
w3d_spr_tex[20][x][y] = (x <= 7 || x >= 24 || y >= 28) ? 0x00FFCC00 : ((x >= 13 && x <= 18 && y >= 19 && y <= 23) ? 0x0000FFFF : 0x007722CC);
if (y >= 14 && y <= 30 && x >= 5 && x <= 26)
w3d_spr_tex[21][x][y] = (y <= 16 || y >= 28 || x <= 7 || x >= 24) ? 0x00FFDD00 : ((x >= 13 && x <= 18 && y >= 19 && y <= 24) ? (((x + y) & 1) ? 0x0000FFFF : 0x00FF00FF) : ((y == 21 || y == 22) ? 0x00FFAA00 : 0x00481478));
}
}
const unsigned int p_outer[5] = {0x00FFAA00, 0x0000AA22, 0x00CC1111, 0x000088FF, 0x00AA00FF};
const unsigned int p_inner[5] = {0x00FFFF44, 0x0044FF66, 0x00FF5544, 0x0044FFFF, 0x00FF66FF};
for (int p = 0; p < 5; p++)
for (int y = 0; y < 32; y++)
for (int x = 0; x < 32; x++) {
int dx = (x - 16) * 2, dy = y - 16, d2 = dx * dx + dy * dy;
if (d2 <= 210) {
if (d2 <= 32) w3d_spr_tex[14 + p][x][y] = 0x00FFFFFF;
else if (d2 <= 115) w3d_spr_tex[14 + p][x][y] = ((x + y) & 1) ? p_inner[p] : p_outer[p];
else if ((x + y) % 3 != 0) w3d_spr_tex[14 + p][x][y] = p_outer[p];
}
}
for (int id = 0; id < 26; id++) {
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        if (y >= 17 && y <= 28 && x >= 9 && x <= 22) w3d_spr_tex[22][x][y] = (y == 20 || y == 25) ? 0x00CCCCCC : ((x >= 14 && x <= 17 && y >= 21 && y <= 24) ? 0x00EE1111 : 0x00FFFFFF);
        if ((y >= 13 && y <= 16 && x >= 14 && x <= 17) || (y >= 17 && y <= 28 && x >= 10 && x <= 21)) { w3d_spr_tex[23][x][y] = (y <= 16) ? 0x00AA7744 : ((y >= 20) ? 0x0000FFCC : 0x00AADDFF); w3d_spr_tex[24][x][y] = (y <= 16) ? 0x00AA7744 : ((y >= 20) ? 0x00FF2244 : 0x00FFAAAA); }
        if ((x == 15 && y >= 10 && y <= 17) || (y >= 18 && y <= 28 && x >= 9 && x <= 22)) w3d_spr_tex[25][x][y] = (y < 18) ? 0x00FFFF00 : ((y == 22 && ((x + y) & 1)) ? 0x0000FFFF : 0x00222834);
    }
    int x0 = 31, x1 = 0, y0 = 31, y1 = 0;
for (int x = 0; x < 32; x++)
for (int y = 0; y < 32; y++)
if (w3d_spr_tex[id][x][y] != 0) {
if (x < x0) x0 = x; if (x > x1) x1 = x;
if (y < y0) y0 = y; if (y > y1) y1 = y;
}
if (x0 > x1) { x0 = 0; x1 = 31; y0 = 0; y1 = 31; }
w3d_spr_x0[id] = x0; w3d_spr_x1[id] = x1; w3d_spr_y0[id] = y0; w3d_spr_y1[id] = y1;
}
w3d_rebuild_hd_textures();
}

static void w3d_rebuild_hd_textures(void)
{
    int T = w3d_tex_sizes[w3d_tex_idx];
    if (w3d_built_tex_sz == T) return;
    w3d_built_tex_sz = T;

    for (int id = 1; id <= 16; id++) {
        for (int x = 0; x < T; x++) {
            int fx = (x * 31 * 256) / (T > 1 ? (T - 1) : 1);
            int x0 = fx >> 8, x1 = (x0 < 31) ? (x0 + 1) : 31, tx = fx & 255;
            for (int y = 0; y < T; y++) {
                int fy = (y * 31 * 256) / (T > 1 ? (T - 1) : 1);
                int y0 = fy >> 8, y1 = (y0 < 31) ? (y0 + 1) : 31, ty = fy & 255;
                unsigned int col;
                if (T <= 32) {
                    col = w3d_wall_tex[id][(x * 32) / T][(y * 32) / T];
                } else {
                    unsigned int c00 = w3d_wall_tex[id][x0][y0];
                    unsigned int c10 = w3d_wall_tex[id][x1][y0];
                    unsigned int c01 = w3d_wall_tex[id][x0][y1];
                    unsigned int c11 = w3d_wall_tex[id][x1][y1];
                    col = w3d_lerp_col(w3d_lerp_col(c00, c10, tx), w3d_lerp_col(c01, c11, tx), ty);

                    int u = (x * 128) / T;
                    int v = (y * 128) / T;
                    unsigned int h = (unsigned int)((x * 73856093U) ^ (y * 19349663U) ^ (id * 83492791U));
                    int delta = (int)((h >> 8) % 13) - 6;

                    // Zaawansowane detale HD dla rozdzielczosci 48x48, 64x64 i 128x128!
                    int base_id = (id >= 13) ? (id - 12) : id;
                    if (base_id == 1 || base_id == 4) {
                        // Cegla 3D z fazowaniem krawedzi, gleboka zaprawa i peknieciami
                        int row = v / 16;
                        int by = v % 16;
                        int bx = (u + ((row & 1) ? 16 : 0)) % 32;
                        if (by <= 1 || bx <= 1) {
                            col = 0x00181414; delta = 0; // Gleboka ciemna zaprawa
                        } else if (by == 2 || bx == 2) {
                            delta += 28; // Jasny gorny/lewy rant cegly 3D
                        } else if (by >= 14 || bx >= 30) {
                            delta -= 26; // Cien na dole/prawej stronie cegly 3D
                        }
                        if (((h >> 16) % 29) == 0) delta -= 22; // Wzery w cegle
                    } else if (base_id == 2) {
                        // Kamien z fazowaniem blokow i bogatym mchem
                        int by = v % 32;
                        int bx = (u + (((v / 32) & 1) ? 24 : 0)) % 48;
                        if (by <= 1 || bx <= 1) { col = 0x00101812; delta = 0; }
                        else if (by == 2 || bx == 2) delta += 24;
                        else if (by >= 30 || bx >= 46) delta -= 24;
                        if (by >= 22 && ((h >> 12) % 3 == 0)) {
                            col = ((h >> 15) & 1) ? 0x00246E32 : 0x00184E22; // Kepki mchu HD
                            delta = 0;
                        }
                    } else if (base_id == 3) {
                        // Stalowe drzwi / krata z nitami i blyskiem metalu
                        if (u < 8 || u >= 120 || v < 8 || v >= 120) {
                            col = 0x00323842;
                            if ((u == 4 || u == 123) && (v % 16 == 8)) col = 0x00AABBCC; // Nity
                            if ((v == 4 || v == 123) && (u % 16 == 8)) col = 0x00AABBCC;
                        } else if (u >= 36 && u <= 92 && v >= 18 && v <= 62) {
                            int bar = u % 12;
                            if (bar >= 4 && bar <= 7) col = (bar == 5) ? 0x0099AABB : 0x0022262E;
                            else col = 0x00080A0E;
                        }
                    } else if (base_id == 7 || base_id == 10) {
                        // Cyber-sciana / Reaktor: ostre panele i neony
                        if ((u % 32 == 0) || (v % 32 == 0)) delta -= 32;
                        if ((u % 32 == 1) || (v % 32 == 1)) delta += 26;
                    }

                    if (id == 4 && u >= 54 && u <= 74 && v >= 22 && v <= 56) {
                        // Plomien pochodni HD
                        int dx = u - 64, dy = v - 42;
                        int d2 = dx * dx + (dy * dy) / 2;
                        if (d2 < 36) col = 0x00FFFFFF;
                        else if (d2 < 95) col = 0x00FFEE22;
                        else if (d2 < 170) col = 0x00FF5500;
                    }

                    int r = ((col >> 16) & 0xFF) + delta; if (r < 0) r = 0; if (r > 255) r = 255;
                    int g = ((col >> 8) & 0xFF) + delta;  if (g < 0) g = 0; if (g > 255) g = 255;
                    int b = (col & 0xFF) + delta;         if (b < 0) b = 0; if (b > 255) b = 255;
                    col = ((unsigned int)r << 16) | ((unsigned int)g << 8) | (unsigned int)b;
                }
                w3d_wall_hd[id][x][y] = col;
                w3d_wall_hd_dark[id][x][y] = (col >> 1) & 0x007F7F7F;
            }
        }
    }

    // Przeciwnicy i przedmioty w HD (z wyraznym cieniowaniem 3D i detalami przy T >= 48)
    for (int id = 0; id < 26; id++) {
        int bx0 = T - 1, bx1 = 0, by0 = T - 1, by1 = 0;
        for (int x = 0; x < T; x++) {
            int sx = (x * 32) / T;
            int fx = (x * 31 * 256) / (T > 1 ? (T - 1) : 1);
            int x0 = fx >> 8, x1 = (x0 < 31) ? (x0 + 1) : 31, tx = fx & 255;
            for (int y = 0; y < T; y++) {
                int sy = (y * 32) / T;
                unsigned int base_c = w3d_spr_tex[id][sx][sy];
                if (base_c == 0) {
                    w3d_spr_hd[id][x][y] = 0;
                    continue;
                }
                unsigned int col = base_c;
                if (T > 32) {
                    int fy = (y * 31 * 256) / (T > 1 ? (T - 1) : 1);
                    int y0 = fy >> 8, y1 = (y0 < 31) ? (y0 + 1) : 31, ty = fy & 255;
                    unsigned int c00 = w3d_spr_tex[id][x0][y0] ? w3d_spr_tex[id][x0][y0] : base_c;
                    unsigned int c10 = w3d_spr_tex[id][x1][y0] ? w3d_spr_tex[id][x1][y0] : base_c;
                    unsigned int c01 = w3d_spr_tex[id][x0][y1] ? w3d_spr_tex[id][x0][y1] : base_c;
                    unsigned int c11 = w3d_spr_tex[id][x1][y1] ? w3d_spr_tex[id][x1][y1] : base_c;
                    col = w3d_lerp_col(w3d_lerp_col(c00, c10, tx), w3d_lerp_col(c01, c11, tx), ty);

                    // Kontur i cieniowanie 3D dla wrogow i przedmiotow w HD
                    int edge = (sx > 0 && w3d_spr_tex[id][sx - 1][sy] == 0) ||
                               (sx < 31 && w3d_spr_tex[id][sx + 1][sy] == 0) ||
                               (sy > 0 && w3d_spr_tex[id][sx][sy - 1] == 0) ||
                               (sy < 31 && w3d_spr_tex[id][sx][sy + 1] == 0);
                    int shade = edge ? -36 : (16 - ((x * 32) / T));
                    int r = ((col >> 16) & 0xFF) + shade; if (r < 8) r = 8; if (r > 255) r = 255;
                    int g = ((col >> 8) & 0xFF) + shade;  if (g < 8) g = 8; if (g > 255) g = 255;
                    int b = (col & 0xFF) + shade;         if (b < 8) b = 8; if (b > 255) b = 255;
                    col = ((unsigned int)r << 16) | ((unsigned int)g << 8) | (unsigned int)b;
                    if (col == 0) col = base_c;
                }
                w3d_spr_hd[id][x][y] = col;
                if (x < bx0) bx0 = x; if (x > bx1) bx1 = x;
                if (y < by0) by0 = y; if (y > by1) by1 = y;
            }
        }
        if (bx0 > bx1) { bx0 = 0; bx1 = T - 1; by0 = 0; by1 = T - 1; }
        w3d_hd_x0[id] = bx0; w3d_hd_x1[id] = bx1; w3d_hd_y0[id] = by0; w3d_hd_y1[id] = by1;
    }
}


static unsigned char w3d_map[W3D_MAX_W][W3D_MAX_H];
static unsigned char w3d_door_open[W3D_MAX_W][W3D_MAX_H];
static unsigned char w3d_door_state[W3D_MAX_W][W3D_MAX_H];
static unsigned short w3d_door_timer[W3D_MAX_W][W3D_MAX_H];
static int w3d_tp_cd = 0;

typedef struct { uint8_t x, y, type; } W3DPortalNode;
static W3DPortalNode w3d_portals[32];
static int w3d_portal_cnt = 0;

static unsigned int w3d_backbuf[W3D_VIEW_W * W3D_VIEW_H] __attribute__((aligned(16)));

typedef struct {
    int active, alive, type;
    int x, y, hp, max_hp, radius;
    int hurt_timer, ai_cd, shoot_cd, respawn_cd;
} W3DEntity;

typedef struct {
    int active, owner, tex_id;
    int x, y, vx, vy, dmg, fuse, z, vz;
} W3DProjectile;

typedef struct {
    char magic[4];
    uint8_t pkt_type;
    int16_t x, y, angle, hp, frags;
    uint8_t firing, hit_dmg;
    int16_t vx, vy;
    uint8_t proj_tex;
    char chat_txt[48];
} __attribute__((packed)) W3DDeathmatchPkt;

#define W3D_MAX_ENT  64
#define W3D_MAX_PROJ 64
static W3DEntity w3d_ents[W3D_MAX_ENT];
static W3DProjectile w3d_projs[W3D_MAX_PROJ];

static void w3d_rebuild_portal_cache(void)
{
    w3d_portal_cnt = 0;
    for (int mx = 1; mx < w3d_cur_w - 1; mx++)
        for (int my = 1; my < w3d_cur_h - 1; my++)
            if (w3d_map[mx][my] >= 12 && w3d_map[mx][my] <= 16 && w3d_portal_cnt < 32)
                w3d_portals[w3d_portal_cnt++] = (W3DPortalNode){(uint8_t)mx, (uint8_t)my, w3d_map[mx][my]};
}

static void w3d_reset_doors(void)
{
    for (int x = 0; x < W3D_MAX_W; x++)
        for (int y = 0; y < W3D_MAX_H; y++) {
            w3d_door_open[x][y] = 0; w3d_door_state[x][y] = 0; w3d_door_timer[x][y] = 0;
        }
}

static void w3d_gfx_options_ui(void)
{
    int gsel = 0;
    while (sh_get_char() != 0);
    for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
    while (1) {
        char vmt[48] = "WLACZONA (";
        int mp = 10, ut = w3d_mt_enabled ? w3d_mt_threads : 1;
        if (ut >= 10) { vmt[mp++] = '1'; vmt[mp++] = '0'; } else { vmt[mp++] = (char)('0' + ut); }
        vmt[mp++] = '/';
        if (smp_online_cpus >= 10) { vmt[mp++] = '1'; vmt[mp++] = '0'; } else { vmt[mp++] = (char)('0' + smp_online_cpus); }
        const char* sfx = " WATKOW)";
        for (int si = 0; sfx[si]; si++) vmt[mp++] = sfx[si];
        vmt[mp] = 0;

        const char* gl[5] = {
            "1. ROZDZIELCZOSC (64..2048x653):",
            "2. ZASIEG / MGLA GLEBI:",
            "3. WIELOWATKOWOSC SMP (1..10):",
            "4. TEKSTURY HD (16x16..128x128):",
            "5. POWROT DO GRY / MENU"
        };
        const char* gv[5] = {
            w3d_res_lbl[w3d_res_idx],
            w3d_qual_lbl[w3d_qual_idx],
            vmt,
            w3d_tex_lbl[w3d_tex_idx],
            "[ENTER / ESC / O]"
        };
        int act = tex_window_dialog("WOLF3D - USTAWIENIA GRAFIKI I SMP [O]", gl, gv, 5, &gsel);
        if (act == -1 || (gsel == 4 && act == 1)) break;
        if (gsel == 0) {
            if (act == -2) w3d_res_idx = (w3d_res_idx + 5) % 6;
            else w3d_res_idx = (w3d_res_idx + 1) % 6;
        } else if (gsel == 1) {
            if (act == -2) w3d_qual_idx = (w3d_qual_idx + 3) % 4;
            else w3d_qual_idx = (w3d_qual_idx + 1) % 4;
        } else if (gsel == 2) {
            if (act == -2) {
                if (w3d_mt_threads > 1) w3d_mt_threads--;
                else w3d_mt_enabled = 0;
            } else {
                if (!w3d_mt_enabled) { w3d_mt_enabled = 1; w3d_mt_threads = 2; }
                else if (w3d_mt_threads < SMP_MAX_THREADS) w3d_mt_threads++;
                else { w3d_mt_enabled = 0; w3d_mt_threads = 1; }
            }
        } else if (gsel == 3) {
            if (act == -2) w3d_tex_idx = (w3d_tex_idx + 4) % 5;
            else w3d_tex_idx = (w3d_tex_idx + 1) % 5;
            w3d_rebuild_hd_textures();
        }
    }
    while (sh_get_char() != 0);
    for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
}

static unsigned int w3d_rng = 1337;
static int w3d_rand(int min, int max)
{
w3d_rng = w3d_rng * 1664525U + 1013904223U;
return min + (int)((w3d_rng >> 8) % (unsigned int)(max - min + 1));
}
static int w3d_prompt_map_size(int* out_dim)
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
static void w3d_build_deathmatch_arena(int dim)
{
if (dim < 16) dim = 16;
if (dim > 64) dim = 64;
w3d_cur_w = dim;
w3d_cur_h = dim;
w3d_reset_doors();
for (int x = 0; x < W3D_MAX_W; x++)
for (int y = 0; y < W3D_MAX_H; y++)
w3d_map[x][y] = (x == 0 || y == 0 || x >= dim - 1 || y >= dim - 1) ? 1 : 0;
int mid = dim / 2;
int q1 = dim / 4;
int q3 = dim - 1 - q1;
// Centralny pawilon z drzwiami i epickimi skrzyniami
for (int i = q1; i <= q3; i++) {
if (i != mid && i != mid - 1) {
w3d_map[i][q1] = 2; w3d_map[i][q3] = 2;
w3d_map[q1][i] = 7; w3d_map[q3][i] = 7;
}
}
w3d_map[mid][q1] = 3; w3d_map[mid][q3] = 3;
w3d_map[q1][mid] = 3; w3d_map[q3][mid] = 3;
// Kolumny, beczki i kolorowe teleporty w rogach
w3d_map[q1 + 2][q1 + 2] = 9; w3d_map[q3 - 2][q3 - 2] = 9;
w3d_map[q1 + 2][q3 - 2] = 11; w3d_map[q3 - 2][q1 + 2] = 11;
w3d_map[2][mid - 1] = 12; w3d_map[dim - 3][mid] = 12;
w3d_map[mid - 1][2] = 13; w3d_map[mid][dim - 3] = 13;
// Tajny pokoj za sciana bez kolizji (dla map >= 24)
if (dim >= 24) {
for (int x = 1; x <= 5; x++) { w3d_map[x][1] = 2; w3d_map[x][5] = 2; }
for (int y = 1; y <= 5; y++) { w3d_map[1][y] = 2; w3d_map[5][y] = 2; }
w3d_map[3][5] = 18; // Tajna sciana bez kolizji!
w3d_map[2][2] = 0; w3d_map[3][2] = 0; w3d_map[4][2] = 0;
w3d_map[2][3] = 0; w3d_map[3][3] = 0; w3d_map[4][3] = 0;
w3d_map[2][4] = 0; w3d_map[3][4] = 0; w3d_map[4][4] = 0;
}
for (int i = 0; i < W3D_MAX_ENT; i++) w3d_ents[i].active = 0;
for (int i = 0; i < W3D_MAX_PROJ; i++) w3d_projs[i].active = 0;
int far_sp = dim - 4;
w3d_ents[0] = (W3DEntity){1, 1, 1, far_sp * 256 + 128, far_sp * 256 + 128, 100, 100, 92, 0, 0, 0, 0};
int idx = 1;
w3d_ents[idx++] = (W3DEntity){1, 1, 21, mid * 256 + 128, mid * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
w3d_ents[idx++] = (W3DEntity){1, 1, 20, (mid - 1) * 256 + 128, (mid - 1) * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
w3d_ents[idx++] = (W3DEntity){1, 1, 19, (q1 + 1) * 256 + 128, mid * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
w3d_ents[idx++] = (W3DEntity){1, 1, 19, (q3 - 1) * 256 + 128, mid * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
w3d_ents[idx++] = (W3DEntity){1, 1, 3,  mid * 256 + 128, (q1 + 1) * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
w3d_ents[idx++] = (W3DEntity){1, 1, 4,  mid * 256 + 128, (q3 - 1) * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
w3d_ents[idx++] = (W3DEntity){1, 1, 8,  2 * 256 + 128, far_sp * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
w3d_ents[idx++] = (W3DEntity){1, 1, 8,  far_sp * 256 + 128, 2 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
if (dim >= 24) {
w3d_ents[idx++] = (W3DEntity){1, 1, 21, 3 * 256 + 128, 3 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
w3d_ents[idx++] = (W3DEntity){1, 1, 20, 4 * 256 + 128, 3 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
}
}
static void w3d_build_dungeon(int level)
{
w3d_cur_w = 32;
w3d_cur_h = 32;
w3d_reset_doors();
w3d_rng = (unsigned int)(level * 9157 + 421);
for (int x = 0; x < W3D_MAX_W; x++)
for (int y = 0; y < W3D_MAX_H; y++)
w3d_map[x][y] = (x == 0 || y == 0 || x >= w3d_cur_w - 1 || y >= w3d_cur_h - 1) ? 1 : (((x + y) % 5 == 0) ? 4 : ((level % 2 == 0) ? 2 : 1));
int rooms[5][2] = {{2, 5}, {7, 11}, {13, 17}, {19, 23}, {25, 29}};
for (int r = 0; r < 5; r++) {
int x0 = rooms[r][0], x1 = rooms[r][1], y0 = (r == 4) ? 10 : 12, y1 = (r == 4) ? 21 : 19;
for (int x = x0; x <= x1; x++) for (int y = y0; y <= y1; y++) w3d_map[x][y] = 0;
}
int door_xs[4] = {6, 12, 18, 24};
for (int d = 0; d < 4; d++) { w3d_map[door_xs[d]][15] = 3; w3d_map[door_xs[d]][16] = 3; }
w3d_map[15][13] = 4; w3d_map[15][18] = 4; w3d_map[26][12] = 4; w3d_map[26][19] = 4;
w3d_map[29][15] = 5; w3d_map[29][16] = 5;
for (int i = 0; i < W3D_MAX_ENT; i++) w3d_ents[i].active = 0;
for (int i = 0; i < W3D_MAX_PROJ; i++) w3d_projs[i].active = 0;
int idx = 0, boss_hp = 850 + level * 250;
w3d_ents[idx++] = (W3DEntity){1, 1, 6, 27 * 256 + 128, 15 * 256 + 128, boss_hp, boss_hp, 110, 0, 0, 12, 0};
int per_room = 2 + level; if (per_room > 7) per_room = 7;
for (int r = 1; r < 5; r++) {
int x0 = rooms[r][0] + 1, x1 = rooms[r][1] - 1;
for (int e = 0; e < per_room && idx < W3D_MAX_ENT - 10; e++) {
int gx = w3d_rand(x0, x1), gy = w3d_rand(13, 18);
if (w3d_map[gx][gy] != 0) continue;
int tp = w3d_rand(0, level >= 2 ? 2 : 1);
int hp = (tp == 0) ? (40 + level * 10) : (tp == 1 ? (70 + level * 15) : (115 + level * 20));
w3d_ents[idx++] = (W3DEntity){1, 1, tp, gx * 256 + 128, gy * 256 + 128, hp, hp, 92, 0, 0, w3d_rand(10, 35), 0};
}
}
for (int r = 1; r < 5 && idx < W3D_MAX_ENT; r++) {
int gx = rooms[r][0];
w3d_ents[idx++] = (W3DEntity){1, 1, 3, gx * 256 + 128, 13 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
w3d_ents[idx++] = (W3DEntity){1, 1, 4, gx * 256 + 128, 18 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
if (r == 1 && idx < W3D_MAX_ENT) w3d_ents[idx++] = (W3DEntity){1, 1, 8, (gx + 1) * 256 + 128, 15 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
if (r == 2 && idx < W3D_MAX_ENT) w3d_ents[idx++] = (W3DEntity){1, 1, 19, (gx + 1) * 256 + 128, 17 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
if (r == 3 && idx < W3D_MAX_ENT) w3d_ents[idx++] = (W3DEntity){1, 1, 21, (gx + 1) * 256 + 128, 16 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
if (r == 4 && idx < W3D_MAX_ENT) w3d_ents[idx++] = (W3DEntity){1, 1, 20, (gx + 1) * 256 + 128, 14 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
if (idx < W3D_MAX_ENT) w3d_ents[idx++] = (W3DEntity){1, 1, 11 + w3d_rand(0, 2), (gx + 1) * 256 + 128, 14 * 256 + 128, 1, 1, 80, 0, 0, 0, 0};
}
}

static int w3d_can_move_to(int nx, int ny, int radius, int self_idx)
{
    int gx0 = (nx - radius) >> 8, gx1 = (nx + radius) >> 8;
    int gy0 = (ny - radius) >> 8, gy1 = (ny + radius) >> 8;
    for (int gx = gx0; gx <= gx1; gx++)
        for (int gy = gy0; gy <= gy1; gy++) {
            if (gx < 0 || gx >= w3d_cur_w || gy < 0 || gy >= w3d_cur_h) return 0;
            unsigned char mc = w3d_map[gx][gy];
            if (mc != 0 && !(mc >= 12 && mc <= 20) && !(mc == 3 && w3d_door_open[gx][gy] >= 180)) return 0;
        }
    for (int i = 0; i < W3D_MAX_ENT; i++) {
        if (i == self_idx || !w3d_ents[i].active || !w3d_ents[i].alive) continue;
        if (w3d_ents[i].type >= 3 && w3d_ents[i].type != 6) continue;
        int dx = nx - w3d_ents[i].x; if (dx < 0) dx = -dx;
        int dy = ny - w3d_ents[i].y; if (dy < 0) dy = -dy;
        int min_d = radius + w3d_ents[i].radius - 20;
        if (dx < min_d && dy < min_d) return 0;
    }
    return 1;
}

static int w3d_has_line_of_sight(int x0, int y0, int x1, int y1)
{
    for (int s = 1; s < 20; s++) {
        int gx = (x0 + ((x1 - x0) * s) / 20) >> 8;
        int gy = (y0 + ((y1 - y0) * s) / 20) >> 8;
        if (gx < 0 || gx >= w3d_cur_w || gy < 0 || gy >= w3d_cur_h) return 0;
        if (w3d_map[gx][gy] != 0) return 0;
    }
    return 1;
}

static void w3d_spawn_enemy_bullet(int sx, int sy, int tx, int ty, int dmg)
{
    int dx = tx - sx, dy = ty - sy;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int len = (adx > ady ? adx : ady) + ((adx < ady ? adx : ady) >> 1);
    if (len < 1) len = 1;
    for (int i = 0; i < W3D_MAX_PROJ; i++)
        if (!w3d_projs[i].active) {
            w3d_projs[i] = (W3DProjectile){1, 2, 7, sx, sy, (dx * 42) / len, (dy * 42) / len, dmg, 0, 0, 0};
            return;
        }
}

static void w3d_num_str(int val, char* out)
{
    int l = 0;
    if (val < 0) val = 0;
    if (val == 0) out[l++] = '0';
    else while (val > 0 && l < 10) { out[l++] = '0' + (val % 10); val /= 10; }
    for (int i = 0; i < l / 2; i++) { char t = out[i]; out[i] = out[l - 1 - i]; out[l - 1 - i] = t; }
    out[l] = 0;
}

static int w3d_prompt_ip_dialog(char out_ip_str[20], uint8_t out_ip[4])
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

static int w3d_start_gx = 3;
static int w3d_start_gy = 3;

typedef struct {
    char magic[4];
    unsigned char map_w, map_h, start_gx, start_gy;
    unsigned char map[W3D_MAX_W][W3D_MAX_H];
    unsigned char ent_type[W3D_MAX_ENT];
    unsigned char ent_gx[W3D_MAX_ENT];
    unsigned char ent_gy[W3D_MAX_ENT];
} W3DMapFile;

static int w3d_save_custom_map(const char* fname)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    static W3DMapFile mf;
    mf.magic[0] = 'W'; mf.magic[1] = '3'; mf.magic[2] = 'D'; mf.magic[3] = '4';
    mf.map_w = (unsigned char)w3d_cur_w; mf.map_h = (unsigned char)w3d_cur_h;
    mf.start_gx = (unsigned char)w3d_start_gx; mf.start_gy = (unsigned char)w3d_start_gy;
    for (int x = 0; x < W3D_MAX_W; x++)
        for (int y = 0; y < W3D_MAX_H; y++) mf.map[x][y] = w3d_map[x][y];
    for (int i = 0; i < W3D_MAX_ENT; i++) {
        if (w3d_ents[i].active) {
            mf.ent_type[i] = (unsigned char)(w3d_ents[i].type + 1);
            mf.ent_gx[i] = (unsigned char)(w3d_ents[i].x >> 8);
            mf.ent_gy[i] = (unsigned char)(w3d_ents[i].y >> 8);
        } else mf.ent_type[i] = 0;
    }
    return fat32_write_file(&global_vol, fname, (const unsigned char*)&mf, sizeof(W3DMapFile));
}

static int w3d_load_custom_map(const char* fname)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    static unsigned char raw[4600];
    unsigned int rsz = 0;
    if (!fat32_read_file(&global_vol, fname, raw, sizeof(raw), &rsz)) return 0;
    if (rsz < 2400 || raw[0] != 'W' || raw[1] != '3' || raw[2] != 'D') return 0;
    w3d_reset_doors();
    for (int i = 0; i < W3D_MAX_PROJ; i++) w3d_projs[i].active = 0;
    if (raw[3] == '4') {
        const W3DMapFile* mf = (const W3DMapFile*)raw;
        w3d_cur_w = (mf->map_w >= 16 && mf->map_w <= 64) ? mf->map_w : 48;
        w3d_cur_h = (mf->map_h >= 16 && mf->map_h <= 64) ? mf->map_h : 48;
        for (int x = 0; x < W3D_MAX_W; x++)
            for (int y = 0; y < W3D_MAX_H; y++) w3d_map[x][y] = mf->map[x][y];
        for (int i = 0; i < W3D_MAX_ENT; i++) {
            if (mf->ent_type[i] > 0 && (8 + W3D_MAX_W * W3D_MAX_H + i) < (int)rsz) {
                int tp = mf->ent_type[i] - 1;
                int hp = (tp == 6) ? 950 : (tp == 2 ? 130 : (tp == 1 ? 80 : (tp == 0 ? 45 : 1)));
                w3d_ents[i] = (W3DEntity){1, 1, tp, mf->ent_gx[i] * 256 + 128, mf->ent_gy[i] * 256 + 128, hp, hp, tp == 6 ? 110 : 92, 0, 0, 15, 0};
            } else w3d_ents[i].active = 0;
        }
        w3d_start_gx = (mf->start_gx > 0 && mf->start_gx < w3d_cur_w - 1) ? mf->start_gx : 2;
        w3d_start_gy = (mf->start_gy > 0 && mf->start_gy < w3d_cur_h - 1) ? mf->start_gy : 2;
    } else {
        w3d_cur_w = 48; w3d_cur_h = 48;
        for (int x = 0; x < 48; x++)
            for (int y = 0; y < 48; y++) w3d_map[x][y] = raw[4 + x * 48 + y];
        for (int i = 0; i < W3D_MAX_ENT; i++) w3d_ents[i].active = 0;
        w3d_start_gx = 3; w3d_start_gy = 15;
    }
    return 1;
}

static void w3d_map_editor(void)
{
    int cx = w3d_start_gx, cy = w3d_start_gy, brush = 1, tp_color = 0, ghost_type = 0;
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
        char dim_s[16]; w3d_num_str(w3d_cur_w, dim_s);
        draw_string(16, 6, "WOLF3D EDYTOR", 0x00FFFF00);
        draw_string(132, 6, dim_s, 0x0000FF00);
        draw_string(154, 6, "x", 0x0000FF00);
        draw_string(164, 6, dim_s, 0x0000FF00);
        draw_string(192, 6, "| Element:", 0x00FFFF00);
        draw_string(280, 6, (brush == 24) ? tp_names[tp_color] : ((brush == 28) ? ghost_names[ghost_type] : ((brush == 29) ? item_names[item_pick] : bnames[brush])), 0x0000FF00);
        draw_string(16, 26, "[1-5/Z/V/N/J/K/L] Sciany  [M] Teleport(kolor)  [G] TajnyBlok  [6-8/B] Wrogowie  [9/Q/E] Przedm.", 0x00FFFFFF);
        draw_string(16, 44, "[R/T] Bron [Y/U/I] Granat [P/H] Zbroje [O] EpickaSkrz [X] Start [F2/F3] Zapis [ENTER] Graj", 0x0000FFFF);

        int cell = 640 / w3d_cur_w;
        int ox = (1024 - w3d_cur_w * cell) / 2, oy = 68;
        for (int y = 0; y < w3d_cur_h; y++)
            for (int x = 0; x < w3d_cur_w; x++) {
                unsigned char t = w3d_map[x][y];
                unsigned int c = 0x00141C2C;
                if (t == 1) c = 0x00665550; else if (t == 2) c = 0x00285538; else if (t == 3) c = 0x00FFAA00;
                else if (t == 4) c = 0x00AA4422; else if (t == 5) c = 0x0000DD44; else if (t == 6) c = 0x00886655;
                else if (t == 7) c = 0x0000AAAA; else if (t == 8) c = 0x003388DD; else if (t == 9) c = 0x00FFCC00;
                else if (t == 10) c = 0x00CC22FF; else if (t == 11) c = 0x0044CC22; else if (t == 12) c = 0x00FFFF00;
                else if (t == 13) c = 0x0000FF44; else if (t == 14) c = 0x00FF2222; else if (t == 15) c = 0x0000FFFF;
                else if (t == 16) c = 0x00FF00FF; else if (t >= 17 && t <= 20) c = 0x00557799;
                tex2d_rect(ox + x * cell, oy + y * cell, cell - 1, cell - 1, c);
            }
        draw_string(ox + w3d_start_gx * cell + 2, oy + w3d_start_gy * cell + 2, "P", 0x0000FFFF);
        for (int i = 0; i < W3D_MAX_ENT; i++)
            if (w3d_ents[i].active) {
                int ex = w3d_ents[i].x >> 8, ey = w3d_ents[i].y >> 8, tp = w3d_ents[i].type;
                if (ex >= w3d_cur_w || ey >= w3d_cur_h) continue;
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
if ((k == 's' || k == 'S' || k == 0x12) && cy < w3d_cur_h - 2) cy++;
if ((k == 'a' || k == 'A' || k == 0x13) && cx > 1) cx--;
if ((k == 'd' || k == 'D' || k == 0x14) && cx < w3d_cur_w - 2) cx++;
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
if (k == 'x' || k == 'X') { w3d_map[cx][cy] = 0; w3d_start_gx = cx; w3d_start_gy = cy; status = "Ustawiono punkt startu gracza (P)!"; }
if (k == 'c' || k == 'C') {
for (int x = 0; x < W3D_MAX_W; x++)
for (int y = 0; y < W3D_MAX_H; y++)
w3d_map[x][y] = (x == 0 || y == 0 || x >= w3d_cur_w - 1 || y >= w3d_cur_h - 1) ? 1 : 0;
for (int i = 0; i < W3D_MAX_ENT; i++) w3d_ents[i].active = 0;
status = "Wyczyszczono mape!";
}
if (k == ' ') {
if (cx == w3d_start_gx && cy == w3d_start_gy) { status = "Tu stoi gracz (P)!"; continue; }
for (int i = 0; i < W3D_MAX_ENT; i++)
if (w3d_ents[i].active && (w3d_ents[i].x >> 8) == cx && (w3d_ents[i].y >> 8) == cy) w3d_ents[i].active = 0;
if (b_to_ent[brush] == -1) {
unsigned char wt = (brush == 24) ? (unsigned char)(12 + tp_color) : ((brush == 28) ? (unsigned char)(17 + ghost_type) : b_to_wall[brush]);
w3d_map[cx][cy] = (w3d_map[cx][cy] == wt) ? 0 : wt;
} else {
w3d_map[cx][cy] = 0;
int tp = (brush == 29) ? (22 + item_pick) : b_to_ent[brush];
int hp = (tp == 6) ? 950 : (tp == 2 ? 130 : (tp == 1 ? 80 : (tp == 0 ? 45 : 1)));
for (int i = 0; i < W3D_MAX_ENT - 1; i++)
if (!w3d_ents[i].active) { w3d_ents[i] = (W3DEntity){1, 1, tp, cx * 256 + 128, cy * 256 + 128, hp, hp, tp == 6 ? 110 : 92, 0, 0, 15, 0}; break; }
}
} else if (k == 0x16) {
static char fn[16] = "MAPA1.W3D";
if (fs_file_dialog(1, "ZAPISZ MAPE WOLF3D (.W3D)", fn))
status = w3d_save_custom_map(fn) ? "SUKCES! Zapisano mape .W3D!" : "BLAD zapisu!";
tex2d_cls(0x000C1220);
} else if (k == 0x17) {
static char fn[16] = "MAPA1.W3D";
if (fs_file_dialog(0, "WCZYTAJ MAPE WOLF3D (.W3D)", fn)) {
if (w3d_load_custom_map(fn)) { cx = w3d_start_gx; cy = w3d_start_gy; status = "SUKCES! Wczytano mape!"; }
else status = "BLAD wczytywania pliku!";
}
tex2d_cls(0x000C1220);
}
}
}


static int w3d_inv_type[36]; // 0..8 = Pasek [1..9], 9..35 = Plecak [X]
static int w3d_inv_cnt[36];

static void w3d_inv_reset(void)
{
    for (int i = 0; i < 36; i++) { w3d_inv_type[i] = 0; w3d_inv_cnt[i] = 0; }
    w3d_inv_type[0] = 1;  w3d_inv_cnt[0] = 1; // Slot 1: Pistolet
    w3d_inv_type[1] = 11; w3d_inv_cnt[1] = 2; // Slot 2: 2x Granat HE
    w3d_inv_type[2] = 22; w3d_inv_cnt[2] = 1; // Slot 3: 1x Bandaz
}

static int w3d_inv_give(int item_id, int amount)
{
    // Najpierw szukamy istniejacego stosu (dla granatow i przedmiotow >= 11)
    if (item_id >= 11) {
        for (int i = 0; i < 36; i++)
            if (w3d_inv_type[i] == item_id && w3d_inv_cnt[i] < 9) {
                w3d_inv_cnt[i] += amount;
                if (w3d_inv_cnt[i] > 9) w3d_inv_cnt[i] = 9;
                return 1;
            }
    } else {
        // Bron - jesli juz ja mamy, nie dublujemy tylko dajemy amunicje
        for (int i = 0; i < 36; i++)
            if (w3d_inv_type[i] == item_id && w3d_inv_cnt[i] > 0) return 1;
    }
    for (int i = 0; i < 36; i++)
        if (w3d_inv_type[i] == 0 || w3d_inv_cnt[i] <= 0) {
            w3d_inv_type[i] = item_id;
            w3d_inv_cnt[i] = (item_id < 11) ? 1 : (amount > 9 ? 9 : amount);
            return 1;
        }
    return 0;
}

static const char* w3d_slot_short(int id)
{
    if (id == 1) return "PIST"; if (id == 2) return "MP40"; if (id == 3) return "SHOT";
    if (id == 4) return "PLZM"; if (id == 5) return "RAKT"; if (id == 6) return "RAIL";
    if (id == 11) return "G-HE"; if (id == 12) return "GNAP"; if (id == 13) return "GEMP";
    if (id == 22) return "BAND"; if (id == 23) return "SZYB"; if (id == 24) return "SILA";
    if (id == 25) return "JMMR"; return "----";
}

static unsigned int w3d_slot_col(int id)
{
    if (id >= 1 && id <= 6) return 0x0000FFFF;
    if (id >= 11 && id <= 13) return 0x00FFAA00;
    if (id == 22) return 0x00FF5555;
    if (id == 23) return 0x0000FFCC;
    if (id == 24) return 0x00FF3344;
    if (id == 25) return 0x00FFFF00;
    return 0x00556677;
}

static void w3d_backpack_ui(int* cur_slot, int* out_drop_ent)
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
            int tid = w3d_inv_type[i], cnt = w3d_inv_cnt[i];
            if (tid > 0 && cnt > 0) {
                draw_string(sx + 14, sy + 22, w3d_slot_short(tid), w3d_slot_col(tid));
                if (tid >= 11 && cnt > 1) {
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
                        if (held == -1) { if (w3d_inv_type[sel] > 0 && w3d_inv_cnt[sel] > 0) held = sel; }
                        else {
                            if (held != sel) {
                                int tt = w3d_inv_type[held], tc = w3d_inv_cnt[held];
                                w3d_inv_type[held] = w3d_inv_type[sel]; w3d_inv_cnt[held] = w3d_inv_cnt[sel];
                                w3d_inv_type[sel] = tt; w3d_inv_cnt[sel] = tc;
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
                if (w3d_inv_type[sel] > 0 && w3d_inv_cnt[sel] > 0) held = sel;
            } else {
                if (held != sel) {
                    int tt = w3d_inv_type[held], tc = w3d_inv_cnt[held];
                    w3d_inv_type[held] = w3d_inv_type[sel]; w3d_inv_cnt[held] = w3d_inv_cnt[sel];
                    w3d_inv_type[sel] = tt; w3d_inv_cnt[sel] = tc;
                }
                held = -1;
            }
        } else if ((k == 'z' || k == 'Z') && w3d_inv_type[sel] > 0 && w3d_inv_cnt[sel] > 0) {
            int tid = w3d_inv_type[sel];
            if (tid != 1) {
                *out_drop_ent = (tid >= 2 && tid <= 3) ? 8 : ((tid == 4) ? 9 : ((tid >= 5 && tid <= 6) ? 21 : tid));
                if (--w3d_inv_cnt[sel] <= 0) { w3d_inv_type[sel] = 0; w3d_inv_cnt[sel] = 0; }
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
} __attribute__((packed)) W3DLobbyBeacon;

typedef struct {
    int active;
    char name[16];
    uint8_t ip[4];
    uint8_t dim;
    int is_saved;
} W3DServerEntry;

static W3DServerEntry w3d_srv_list[12];

static void w3d_load_saved_servers(void)
{
    for (int i = 0; i < 12; i++) w3d_srv_list[i].active = 0;
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    static uint8_t sbuf[512];
    unsigned int rsz = 0;
    if (fat32_read_file(&global_vol, "SERVERS.DAT", sbuf, 512, &rsz) && rsz >= 4) {
        int cnt = sbuf[0]; if (cnt > 8) cnt = 8;
        for (int i = 0; i < cnt && (4 + i * 24 + 24) <= (int)rsz; i++) {
            w3d_srv_list[i].active = 1;
            w3d_srv_list[i].is_saved = 1;
            for (int k = 0; k < 16; k++) w3d_srv_list[i].name[k] = (char)sbuf[4 + i * 24 + k];
            for (int k = 0; k < 4; k++)  w3d_srv_list[i].ip[k]   = sbuf[4 + i * 24 + 16 + k];
            w3d_srv_list[i].dim = sbuf[4 + i * 24 + 20];
        }
    }
}

static void w3d_save_server_to_disk(const char* name, const uint8_t ip[4], uint8_t dim)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    for (int i = 0; i < 8; i++) {
        if (w3d_srv_list[i].active && w3d_srv_list[i].is_saved &&
            w3d_srv_list[i].ip[0] == ip[0] && w3d_srv_list[i].ip[1] == ip[1] &&
            w3d_srv_list[i].ip[2] == ip[2] && w3d_srv_list[i].ip[3] == ip[3]) return;
    }
    for (int i = 0; i < 8; i++) {
        if (!w3d_srv_list[i].active || !w3d_srv_list[i].is_saved) {
            w3d_srv_list[i].active = 1; w3d_srv_list[i].is_saved = 1; w3d_srv_list[i].dim = dim;
            for (int k = 0; k < 15; k++) w3d_srv_list[i].name[k] = name[k];
            w3d_srv_list[i].name[15] = 0;
            for (int k = 0; k < 4; k++) w3d_srv_list[i].ip[k] = ip[k];
            break;
        }
    }
    static uint8_t sbuf[256];
    for (int i = 0; i < 256; i++) sbuf[i] = 0;
    int cnt = 0;
    for (int i = 0; i < 8; i++) {
        if (w3d_srv_list[i].active && w3d_srv_list[i].is_saved) {
            for (int k = 0; k < 16; k++) sbuf[4 + cnt * 24 + k] = (uint8_t)w3d_srv_list[i].name[k];
            for (int k = 0; k < 4; k++)  sbuf[4 + cnt * 24 + 16 + k] = w3d_srv_list[i].ip[k];
            sbuf[4 + cnt * 24 + 20] = w3d_srv_list[i].dim;
            cnt++;
        }
    }
    sbuf[0] = (uint8_t)cnt;
    fat32_write_file(&global_vol, "SERVERS.DAT", sbuf, (unsigned int)(4 + cnt * 24));
}

static int w3d_lobby_browser_ui(char ip_input[20], uint8_t out_ip[4])
{
    w3d_load_saved_servers();
    net_nat_open_port(W3D_DM_PORT);
    int sel = 0, scan_t = 0;
    const char* status = "Skanowanie lobby... [ENTER] Dolacz | [I] Dodaj IP routera | [D] Usun | [ESC] Wroc";

    while (1) {
        if (scan_t == 0) {
            uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
            W3DLobbyBeacon probe = {{'W','3','D','Q'}, "SCANNER", 0, {0}, {0}};
            net_send_raw_eth(bcast, 0x88BA, &probe, sizeof(probe));
            uint8_t bcast_ip[4] = {255,255,255,255};
            udp_send(W3D_DM_PORT, bcast_ip, W3D_DM_PORT, &probe, sizeof(probe));
            for (int i = 0; i < 12; i++)
                if (w3d_srv_list[i].active && w3d_srv_list[i].is_saved)
                    udp_send(W3D_DM_PORT, w3d_srv_list[i].ip, W3D_DM_PORT, &probe, sizeof(probe));
        }
        scan_t = (scan_t + 1) % 25;

        for (int p = 0; p < 6; p++) {
            uint8_t smac[6], sip[4] = {0}; uint16_t et = 0;
            static uint8_t raw[1520];
            uint16_t rlen = net_recv_raw_eth(smac, &et, raw, 1500);
            if (rlen == 0) break;
            if (et == ETH_TYPE_ARP) { arp_handle_incoming(raw, rlen); continue; }
            const W3DLobbyBeacon* b = 0;
            if (et == 0x88BA && rlen >= sizeof(W3DLobbyBeacon)) {
                b = (const W3DLobbyBeacon*)raw;
                for (int k = 0; k < 4; k++) sip[k] = b->lan_ip[k];
            } else if (et == ETH_TYPE_IPV4 && rlen >= 28 + sizeof(W3DLobbyBeacon) && raw[9] == IP_PROTO_UDP) {
                uint8_t ihl = (uint8_t)((raw[0] & 0x0F) * 4);
                uint16_t dp = ((uint16_t)raw[ihl + 2] << 8) | raw[ihl + 3];
                if (dp == W3D_DM_PORT && rlen >= ihl + 8 + sizeof(W3DLobbyBeacon)) {
                    b = (const W3DLobbyBeacon*)&raw[ihl + 8];
                    for (int k = 0; k < 4; k++) sip[k] = raw[12 + k];
                }
            }
            if (b && b->magic[0] == 'W' && b->magic[1] == '3' && b->magic[2] == 'D' && b->magic[3] == 'L') {
                int found = -1;
                for (int i = 0; i < 12; i++)
                    if (w3d_srv_list[i].active && w3d_srv_list[i].ip[0] == sip[0] && w3d_srv_list[i].ip[1] == sip[1] &&
                        w3d_srv_list[i].ip[2] == sip[2] && w3d_srv_list[i].ip[3] == sip[3]) { found = i; break; }
                if (found == -1) {
                    for (int i = 0; i < 12; i++) if (!w3d_srv_list[i].active) { found = i; break; }
                }
                if (found != -1) {
                    w3d_srv_list[found].active = 1;
                    w3d_srv_list[found].dim = b->map_dim;
                    for (int k = 0; k < 15; k++) w3d_srv_list[found].name[k] = b->host_name[k];
                    w3d_srv_list[found].name[15] = 0;
                    for (int k = 0; k < 4; k++) w3d_srv_list[found].ip[k] = sip[k];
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
            if (w3d_srv_list[i].active) {
                char ip_s[20], dm_s[12];
                net_format_ip(w3d_srv_list[i].ip, ip_s);
                w3d_num_str(w3d_srv_list[i].dim > 0 ? w3d_srv_list[i].dim : 32, dm_s);
                draw_string(48, ry + 15, w3d_srv_list[i].is_saved ? "[ZAPISANY]" : "[WYKRYTY] ", w3d_srv_list[i].is_saved ? 0x00FFAA00 : 0x0000FF00);
                draw_string(145, ry + 15, w3d_srv_list[i].name, 0x00FFFFFF);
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
            if (w3d_prompt_ip_dialog(ip_input, out_ip)) {
                w3d_save_server_to_disk("SERWER_WAN", out_ip, 32);
                w3d_load_saved_servers();
                status = "Zapisano adres routera na dysku! Wybierz go i wcisnij ENTER.";
            }
        }
        if ((k == 'd' || k == 'D') && w3d_srv_list[sel].active) {
            w3d_srv_list[sel].active = 0; w3d_srv_list[sel].is_saved = 0;
            status = "Usunieto wpis z listy.";
        }
        if ((k == 10 || k == 13 || k == ' ') && w3d_srv_list[sel].active) {
            for (int b = 0; b < 4; b++) out_ip[b] = w3d_srv_list[sel].ip[b];
            return 1;
        }
    }
}


static char w3d_chat_log[3][64];
static int  w3d_chat_timer = 0;

static void w3d_chat_push(const char* prefix, const char* txt)
{
    for (int i = 0; i < 2; i++)
        for (int k = 0; k < 64; k++) w3d_chat_log[i][k] = w3d_chat_log[i + 1][k];
    int p = 0;
    for (int i = 0; prefix[i] && p < 62; i++) w3d_chat_log[2][p++] = prefix[i];
    for (int i = 0; txt[i] && p < 62; i++) w3d_chat_log[2][p++] = txt[i];
    w3d_chat_log[2][p] = 0;
    w3d_chat_timer = 210; // ~7 sekund widocznosci
}

static void w3d_dm_send(const uint8_t peer_ip[4], uint16_t peer_port, const W3DDeathmatchPkt* pkt)
{
    uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    net_send_raw_eth(bcast, 0x88B6, pkt, sizeof(W3DDeathmatchPkt));
    udp_send(W3D_DM_PORT, peer_ip, peer_port, pkt, sizeof(W3DDeathmatchPkt));
}

static int w3d_dm_recv(uint8_t out_sip[4], uint16_t* out_sport, W3DDeathmatchPkt* out_pkt)
{
    uint8_t smac[6]; uint16_t etype = 0;
    static uint8_t raw[1520];
    uint16_t rlen = net_recv_raw_eth(smac, &etype, raw, 1500);
    if (rlen > 0) {
        if (etype == 0x88B6 && rlen >= sizeof(W3DDeathmatchPkt)) {
            const W3DDeathmatchPkt* p = (const W3DDeathmatchPkt*)raw;
            if (p->magic[0] == 'W' && p->magic[1] == '3' && p->magic[2] == 'D' && p->magic[3] == 'M') {
                *out_pkt = *p; if (out_sport) *out_sport = W3D_DM_PORT; return 1;
            }
        } else if (etype == ETH_TYPE_ARP) arp_handle_incoming(raw, rlen);
        else if (etype == ETH_TYPE_IPV4 && rlen >= 28 && raw[9] == IP_PROTO_UDP) {
            uint8_t ihl = (uint8_t)((raw[0] & 0x0F) * 4);
            if (rlen >= ihl + 8 + sizeof(W3DDeathmatchPkt)) {
                uint16_t dport = ((uint16_t)raw[ihl + 2] << 8) | raw[ihl + 3];
                if (dport == W3D_DM_PORT) {
                    const W3DDeathmatchPkt* p = (const W3DDeathmatchPkt*)&raw[ihl + 8];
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


typedef struct {
    int px, py, dirX, dirY, planeX, planeY;
    int cur_rays, cur_strip, max_steps, use_fog, is_2048;
    int view_h;
} W3DRayJobArgs;

static void w3d_raycast_worker(int r_start, int r_end, void* arg)
{
    const W3DRayJobArgs* a = (const W3DRayJobArgs*)arg;
    const uint64_t ceil_col64  = ((uint64_t)0x001E222E << 32) | 0x001E222EULL;
    const uint64_t floor_col64 = ((uint64_t)0x0034363C << 32) | 0x0034363CULL;
    const unsigned int view_pitch32 = W3D_VIEW_W;
    int vh = a->view_h;

    for (int r = r_start; r < r_end; r++) {
        int cameraX = ((2 * r * 1024) / a->cur_rays) - 1024;
        int rayDirX = a->dirX + (a->planeX * cameraX) / 1024;
        int rayDirY = a->dirY + (a->planeY * cameraX) / 1024;
        if (rayDirX == 0) rayDirX = 1;
        if (rayDirY == 0) rayDirY = 1;

        int mapX = a->px >> 8, mapY = a->py >> 8;
        int deltaDistX = 262144 / (rayDirX < 0 ? -rayDirX : rayDirX);
        int deltaDistY = 262144 / (rayDirY < 0 ? -rayDirY : rayDirY);
        int stepX = (rayDirX < 0) ? -1 : 1;
        int sideDistX = (rayDirX < 0) ? (((a->px - (mapX << 8)) * deltaDistX) >> 8) : (((((mapX + 1) << 8) - a->px) * deltaDistX) >> 8);
        int stepY = (rayDirY < 0) ? -1 : 1;
        int sideDistY = (rayDirY < 0) ? (((a->py - (mapY << 8)) * deltaDistY) >> 8) : (((((mapY + 1) << 8) - a->py) * deltaDistY) >> 8);

        int hit = 0, side = 0;
        for (int steps = 0; steps < a->max_steps && !hit; steps++) {
            if (sideDistX < sideDistY) { sideDistX += deltaDistX; mapX += stepX; side = 0; }
            else { sideDistY += deltaDistY; mapY += stepY; side = 1; }
            if (mapX < 0 || mapX >= w3d_cur_w || mapY < 0 || mapY >= w3d_cur_h) hit = 1;
            else if (w3d_map[mapX][mapY] > 0) {
                unsigned char cell_h = w3d_map[mapX][mapY];
                if (cell_h == 3 && w3d_door_open[mapX][mapY] > 0) {
                    int d_dist = (side == 0) ? (sideDistX - deltaDistX) : (sideDistY - deltaDistY);
                    int d_wx = (side == 0) ? (a->py + (d_dist * rayDirY) / 1024) : (a->px + (d_dist * rayDirX) / 1024);
                    int d_off = d_wx & 255;
                    if ((side == 0 && rayDirX > 0) || (side == 1 && rayDirY < 0)) d_off = 255 - d_off;
                    if (d_off >= w3d_door_open[mapX][mapY]) hit = 3;
                } else if (!(cell_h >= 12 && cell_h <= 16)) hit = cell_h;
            }
        }

        int perpWallDist = (side == 0) ? (sideDistX - deltaDistX) : (sideDistY - deltaDistY);
        if (perpWallDist < 32) perpWallDist = 32;
        w3d_zbuf[r] = perpWallDist;

        // W trybie 2048x653 rysujemy parzyste promienie na ekranie 1024x653 (pelne 2048 promieni policzone przez watki SMP!)
        if (a->is_2048 && (r & 1)) continue;

        int lineHeight = (vh * 256) / perpWallDist;
        int drawStart = (vh - lineHeight) >> 1, drawEnd = drawStart + lineHeight;
        if (drawStart < 0) drawStart = 0;
        if (drawEnd > vh) drawEnd = vh;

        int wallX = (side == 0) ? (a->py + (perpWallDist * rayDirY) / 1024) : (a->px + (perpWallDist * rayDirX) / 1024);
        int w_off = wallX & 255;
        if ((side == 0 && rayDirX > 0) || (side == 1 && rayDirY < 0)) w_off = 255 - w_off;
        if (hit == 3 && mapX >= 0 && mapX < w3d_cur_w && mapY >= 0 && mapY < w3d_cur_h) w_off -= w3d_door_open[mapX][mapY];
        if (w_off < 0) w_off = 0;

        int T = w3d_tex_sizes[w3d_tex_idx];
        int tex_mask = T - 1;
        int texX = (w_off * T) >> 8;
        if (texX < 0) texX = 0; if (texX >= T) texX = T - 1;
        int tex_id = (hit >= 17 && hit <= 20) ? (hit - 4) : ((hit >= 1 && hit <= 12) ? hit : 1);
        const unsigned int* tex_col = (side == 1) ? w3d_wall_hd_dark[tex_id][texX] : w3d_wall_hd[tex_id][texX];
        int full_h = lineHeight > 0 ? lineHeight : 1;
        int tex_step = (T << 16) / full_h, tex_pos = (drawStart - ((vh - full_h) >> 1)) * tex_step;

        int screen_x = a->is_2048 ? (r >> 1) : (r * a->cur_strip);
        unsigned int* fb_p = w3d_backbuf + screen_x;
        int y = 0;

        if (a->is_2048 || a->cur_strip == 1) {
            for (; y < drawStart; y++) { *fb_p = 0x001E222E; fb_p += view_pitch32; }
            for (; y < drawEnd; y++) {
                unsigned int col = tex_col[((tex_pos >> 16) % T + T) % T]; tex_pos += tex_step;
                if (a->use_fog && perpWallDist > 1800) col = (col >> 2) & 0x003F3F3F;
                else if (a->use_fog && perpWallDist > 1100) col = (col >> 1) & 0x007F7F7F;
                *fb_p = col; fb_p += view_pitch32;
            }
            for (; y < vh; y++) { *fb_p = 0x0034363C; fb_p += view_pitch32; }
            for (; y < W3D_VIEW_H; y++) { *fb_p = 0x000A0E16; fb_p += view_pitch32; }
        } else {
            int pairs = a->cur_strip >> 1;
            for (; y < drawStart; y++) { uint64_t* f64 = (uint64_t*)fb_p; for (int pr = 0; pr < pairs; pr++) f64[pr] = ceil_col64; fb_p += view_pitch32; }
            for (; y < drawEnd; y++) {
                unsigned int col = tex_col[((tex_pos >> 16) % T + T) % T]; tex_pos += tex_step;
                if (a->use_fog && perpWallDist > 1800) col = (col >> 2) & 0x003F3F3F;
                else if (a->use_fog && perpWallDist > 1100) col = (col >> 1) & 0x007F7F7F;
                uint64_t c64 = ((uint64_t)col << 32) | col;
                uint64_t* f64 = (uint64_t*)fb_p;
                for (int pr = 0; pr < pairs; pr++) f64[pr] = c64;
                fb_p += view_pitch32;
            }
for (; y < W3D_VIEW_H; y++) { uint64_t* f64 = (uint64_t*)fb_p; for (int pr = 0; pr < pairs; pr++) f64[pr] = floor_col64; fb_p += view_pitch32; }
}
}
}

void wolf3d_game(void)
{
    if (!framebuffer) return;
    smp_init();
    w3d_mt_enabled = 1;
    w3d_mt_threads = (smp_online_cpus > 1) ? smp_online_cpus : 1;
    w3d_init_assets();
    int custom_loaded = 0, dm_mode = 0, arena_dim = 48;
    uint8_t peer_ip[4] = {10, 0, 2, 2};
    uint16_t peer_port = W3D_DM_PORT;
    static char ip_input[20] = "10.0.2.2";

    while (1) {
        tex2d_cls(0x00101420);
        const char* labels[6] = {
            "1. KAMPANIA DUNGEON (Pokonaj wrogow i Bossa)",
            "2. WCZYTAJ MAPE GRACZA Z DYSKU (.W3D)",
            "3. EDYTOR MAP (Wybierz rozmiar 16x16..64x64)",
            "4. DEATHMATCH INTERNET/LAN: HOST (UDP 7777)",
            "5. DEATHMATCH: PRZEGLADARKA LOBBY (Szukaj / Dolacz)",
            "6. WYJSCIE DO KONSOLI"
        };
        int sel = 0;
        int act = tex_window_dialog("WOLFENSTEIN 3D - DUNGEON & DEATHMATCH UDP", labels, 0, 6, &sel);
        if (act == -1 || (sel == 5 && act == 1)) { sh_render_screen(1); return; }
        if (sel == 0 && act == 1) { custom_loaded = 0; dm_mode = 0; break; }
        if (sel == 1 && act == 1) {
            static char fn[16] = "MAPA1.W3D";
            if (fs_file_dialog(0, "WYBIERZ MAPE GRACZA (.W3D)", fn) && w3d_load_custom_map(fn)) { custom_loaded = 1; dm_mode = 0; break; }
        }
        if (sel == 2 && act == 1) {
            if (!w3d_prompt_map_size(&arena_dim)) continue;
            w3d_cur_w = arena_dim; w3d_cur_h = arena_dim;
            w3d_reset_doors();
            for (int x = 0; x < W3D_MAX_W; x++)
                for (int y = 0; y < W3D_MAX_H; y++)
                    w3d_map[x][y] = (x == 0 || y == 0 || x >= w3d_cur_w - 1 || y >= w3d_cur_h - 1) ? 1 : 0;
            for (int i = 0; i < W3D_MAX_ENT; i++) w3d_ents[i].active = 0;
            for (int i = 0; i < W3D_MAX_PROJ; i++) w3d_projs[i].active = 0;
            w3d_start_gx = 2; w3d_start_gy = 2;
            w3d_map_editor();
            for (int bx = 0; bx < w3d_cur_w; bx++) { w3d_map[bx][0] = 1; w3d_map[bx][w3d_cur_h - 1] = 1; }
            for (int by = 0; by < w3d_cur_h; by++) { w3d_map[0][by] = 1; w3d_map[w3d_cur_w - 1][by] = 1; }
            if (w3d_start_gx < 1 || w3d_start_gx >= w3d_cur_w - 1) w3d_start_gx = 2;
            if (w3d_start_gy < 1 || w3d_start_gy >= w3d_cur_h - 1) w3d_start_gy = 2;
            w3d_map[w3d_start_gx][w3d_start_gy] = 0;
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
                    if (fs_file_dialog(0, "WYBIERZ MAPE DEATHMATCH (.W3D)", dm_fn) && w3d_load_custom_map(dm_fn)) custom_loaded = 1;
                    else continue;
                } else {
                    if (!w3d_prompt_map_size(&arena_dim)) continue;
                    custom_loaded = 0;
                }
                dm_mode = 1; break;
            }
            if (sel == 4 && w3d_lobby_browser_ui(ip_input, peer_ip)) { dm_mode = 2; break; }
        }
    }

    int level = 1, hp = 100, armor = 0, ammo = 50, score = 0, stamina = 100;
    int gren_inv[14] = {0,0,0,0,0,0,0,0,0,0,0, 2, 1, 1}, gren_type = 11;
    int cur_weapon = 1, has_weapons[7] = {0, 1, 0, 0, 0, 0, 0};
    int active_slot = 0;
    w3d_inv_reset();
    int buff_speed = 0, buff_strength = 0, buff_jammer = 0, peer_jammed = 0;
    int my_frags = 0, peer_frags = 0;
    int px = (custom_loaded ? w3d_start_gx : 3) * 256 + 128;
    int py = (custom_loaded ? w3d_start_gy : 15) * 256 + 128;
    int angle = 0;

    if (dm_mode > 0) {
        if (!custom_loaded) w3d_build_deathmatch_arena(arena_dim);
        else {
            for (int i = 0; i < W3D_MAX_PROJ; i++) w3d_projs[i].active = 0;
            for (int i = W3D_MAX_ENT - 1; i >= 1; i--) w3d_ents[i] = w3d_ents[i - 1];
            for (int i = 1; i < W3D_MAX_ENT; i++)
                if (w3d_ents[i].active && (w3d_ents[i].type <= 2 || w3d_ents[i].type == 6)) w3d_ents[i].active = 0;
            w3d_ents[0] = (W3DEntity){1, 1, 1, (w3d_cur_w - 4) * 256 + 128, (w3d_cur_h - 4) * 256 + 128, 100, 100, 92, 0, 0, 0, 0};
        }
        int far_sp = w3d_cur_w - 4;
        if (dm_mode == 1) {
            px = 3 * 256 + 128; py = 3 * 256 + 128; angle = 45;
            w3d_ents[0].x = far_sp * 256 + 128; w3d_ents[0].y = far_sp * 256 + 128;
        } else {
            px = far_sp * 256 + 128; py = far_sp * 256 + 128; angle = 225;
            w3d_ents[0].x = 3 * 256 + 128; w3d_ents[0].y = 3 * 256 + 128;
        }
        net_nat_open_port(W3D_DM_PORT);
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

        W3DDeathmatchPkt hello = {{'W','3','D','M'}, (uint8_t)(dm_mode == 1 ? 11 : 10), (int16_t)px, (int16_t)py, (int16_t)angle, 100, 0, 0, 0};
        int attempts = 0, connected = 0;
        while (!connected) {
            if (sh_get_char() == 27) { sh_render_screen(1); return; }
            if (dm_mode == 1) {
                W3DLobbyBeacon bcn = {{'W','3','D','L'}, "LOTOS_HOST", (uint8_t)w3d_cur_w, {net_public_ip[0],net_public_ip[1],net_public_ip[2],net_public_ip[3]}, {net_my_ip[0],net_my_ip[1],net_my_ip[2],net_my_ip[3]}};
                uint8_t bcast_l[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
                net_send_raw_eth(bcast_l, 0x88BA, &bcn, sizeof(bcn));
                uint8_t bcast_ip4[4] = {255,255,255,255};
                udp_send(W3D_DM_PORT, bcast_ip4, W3D_DM_PORT, &bcn, sizeof(bcn));
                uint8_t sip[4]; uint16_t sport = 0, rlen = 0; W3DDeathmatchPkt rx;
                if (udp_recv(W3D_DM_PORT, sip, &sport, (uint8_t*)&rx, sizeof(rx), &rlen) && rlen >= sizeof(W3DDeathmatchPkt) && rx.magic[0] == 'W') {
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
                        uint8_t epkt[1027];
                        for (int b = 0; b < 1027; b++) epkt[b] = 0;
                        epkt[0] = 4; epkt[1] = (uint8_t)w3d_cur_w; epkt[2] = (uint8_t)w3d_cur_h;
                        for (int ei = 1; ei < W3D_MAX_ENT; ei++) {
                            int off = 3 + ei * 8;
                            epkt[off + 0] = (uint8_t)(w3d_ents[ei].active ? 1 : 0);
                            epkt[off + 1] = (uint8_t)(w3d_ents[ei].alive ? 1 : 0);
                            epkt[off + 2] = (uint8_t)w3d_ents[ei].type;
                            epkt[off + 3] = (uint8_t)(w3d_ents[ei].x & 0xFF);
                            epkt[off + 4] = (uint8_t)((w3d_ents[ei].x >> 8) & 0xFF);
                            epkt[off + 5] = (uint8_t)(w3d_ents[ei].y & 0xFF);
                            epkt[off + 6] = (uint8_t)((w3d_ents[ei].y >> 8) & 0xFF);
                            epkt[off + 7] = (uint8_t)(w3d_ents[ei].hp > 255 ? 255 : w3d_ents[ei].hp);
                        }
                        net_send_raw_eth(bcast_m, 0x88B7, epkt, 1027);
                        udp_send(W3D_DM_PORT, peer_ip, peer_port, epkt, 1027);
                        kernel_delay_ms(6);
                    }
                    connected = 1;
                }
            } else {
                w3d_dm_send(peer_ip, peer_port, &hello);
                uint8_t sip[4]; uint16_t sport = 0, rlen = 0; W3DDeathmatchPkt rx;
                if (udp_recv(W3D_DM_PORT, sip, &sport, (uint8_t*)&rx, sizeof(rx), &rlen) && rlen >= sizeof(W3DDeathmatchPkt) && rx.magic[0] == 'W') {
                    w3d_ents[0].x = rx.x; w3d_ents[0].y = rx.y;
                    for (int ei = 1; ei < W3D_MAX_ENT; ei++) w3d_ents[ei].active = 0;
                    int got_parts = 0; uint8_t* mflat = (uint8_t*)w3d_map;
                    for (int mw = 0; mw < 50 && got_parts < 31; mw++) {
                        uint8_t mmac[6]; uint16_t met = 0; static uint8_t mraw[1520];
                        uint16_t mlen = net_recv_raw_eth(mmac, &met, mraw, 1500);
                        if (met == ETH_TYPE_IPV4 && mlen >= 28 + 1027 && mraw[9] == IP_PROTO_UDP) { mlen -= 28; for (int k = 0; k < mlen; k++) mraw[k] = mraw[28 + k]; met = 0x88B7; }
                        if (mlen >= 1027 && met == 0x88B7 && mraw[0] < 4) {
                            int p = mraw[0];
                            if (mraw[1] >= 16 && mraw[1] <= 64) { w3d_cur_w = mraw[1]; w3d_cur_h = mraw[2]; }
                            for (int b = 0; b < 1024; b++) mflat[p * 1024 + b] = mraw[3 + b];
                            got_parts |= (1 << p);
                        } else if (mlen >= 1027 && met == 0x88B7 && mraw[0] == 4) {
                            for (int ei = 1; ei < W3D_MAX_ENT; ei++) {
                                int off = 3 + ei * 8;
                                int act_e = mraw[off + 0];
                                int alv_e = mraw[off + 1];
                                int typ_e = mraw[off + 2];
                                int ex_e  = (int)mraw[off + 3] | ((int)mraw[off + 4] << 8);
                                int ey_e  = (int)mraw[off + 5] | ((int)mraw[off + 6] << 8);
                                int hp_e  = (int)mraw[off + 7];
                                w3d_ents[ei] = (W3DEntity){act_e, alv_e, typ_e, ex_e, ey_e, hp_e > 0 ? hp_e : 80, hp_e > 0 ? hp_e : 80, 80, 0, 0, 0, 0};
                            }
                            got_parts |= (1 << 4);
                        }
                        kernel_delay_ms(5);
                    }
int nf = w3d_cur_w - 4;
px = nf * 256 + 128; py = nf * 256 + 128;
connected = 1;
} else if (++attempts >= 50) { sh_render_screen(1); return; }
}
kernel_delay_ms(50);
}
while (sh_get_char() != 0);
} else if (!custom_loaded) {
w3d_build_dungeon(level);
}
for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
w3d_rebuild_portal_cache();
pt_mouse_enable();
int weapon_anim = 0, target_ent_idx = -1, target_dist_m = 0;
const char* msg = dm_mode > 0 ? "DEATHMATCH AKTYWNY! [WASD] [Mysz/QE] [LPM/Spacja] [F] Drzwi [F3] Debug" : "WOLF3D: [WASD] Ruch [Mysz/QE] Obrot [Spacja] Strzal [F] Drzwi [F3] Debug";
int w3d_dirty = 1, w3d_f3_debug = 0, w3d_cur_speed = 0;
int prev_lmb = 0, prev_rmb = 0, prev_mmb = 0, net_sync_cd = 0;
int hold_turn_t = 0, hold_move_t = 0;
int hud_init_done = 0, last_hp = -1, last_ar = -1, last_ammo = -1, last_sc = -1, last_lv = -1, last_wp = -1, last_st = -1, last_gt = -1, last_gc = -1, last_pgx = -1, last_pgy = -1;
const char* last_msg = 0;
const unsigned int pitch32 = framebuffer_pitch >> 2;
const unsigned int view_pitch32 = W3D_VIEW_W;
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
int shoot_req = 0, use_req = 0, gren_req = 0;
pt_mdx_accum = 0;
if (pt_mouse_poll()) {
if (pt_mdx_accum != 0) { angle = (angle + (pt_mdx_accum / 2) + 3600) % 360; w3d_dirty = 1; }
if ((pt_mbtn & 1) && !prev_lmb) shoot_req = 1;
if ((pt_mbtn & 2) && !prev_rmb) use_req = 1;
if ((pt_mbtn & 4) && !prev_mmb) gren_req = 1;
prev_mmb = (pt_mbtn & 4); prev_lmb = (pt_mbtn & 1); prev_rmb = (pt_mbtn & 2);
}
char k = 0;
int drop_req = 0, open_bp = 0, open_chat = 0, open_gfx = 0;
        while ((k = sh_get_char()) != 0) {
            if (k == 27) { pt_mouse_disable(); sh_render_screen(1); return; }
            else if (k == 0x17) { w3d_f3_debug = !w3d_f3_debug; w3d_dirty = 1; }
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
                msg = (tid > 0) ? "Wybrano slot [SPACJA=Uzyj, Z=Wyrzuc, X=Plecak]" : "Pusty slot [X=Otworz Plecak]";
                w3d_dirty = 1;
            }
        }
                        if (open_gfx) {
            pt_mouse_disable();
            w3d_gfx_options_ui();
            pt_mouse_enable();
            hud_init_done = 0; last_hp = -1; last_ar = -1; last_ammo = -1; last_sc = -1; last_lv = -1; last_wp = -1; last_st = -1; last_msg = 0;
            w3d_dirty = 1;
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
            w3d_dirty = 1;
        }
        if (w3d_chat_timer > 0) { if (--w3d_chat_timer == 0) w3d_dirty = 1; }
        if (open_bp) {
            int bp_drop = 0;
            w3d_backpack_ui(&active_slot, &bp_drop);
            if (w3d_inv_type[active_slot] >= 1 && w3d_inv_type[active_slot] <= 6) cur_weapon = w3d_inv_type[active_slot];
            if (bp_drop > 0) {
                for (int ei = 1; ei < W3D_MAX_ENT; ei++)
                    if (!w3d_ents[ei].active || !w3d_ents[ei].alive) {
                        w3d_ents[ei] = (W3DEntity){1, 1, bp_drop, px + ((w3d_cos_lut[angle]*240)>>10), py + ((w3d_sin_lut[angle]*240)>>10), 1, 1, 80, 0, 0, 0, 0}; break;
                    }
            }
            for (int ki = 0; ki < 128; ki++) sh_key_down[ki] = 0;
            hud_init_done = 0; last_hp = -1; last_ar = -1; last_ammo = -1; last_sc = -1; last_lv = -1; last_wp = -1; last_st = -1; last_msg = 0;
            w3d_dirty = 1;
        }
        int held_id = w3d_inv_type[active_slot];
        if (shoot_req) {
            if (held_id >= 1 && held_id <= 6 && w3d_inv_cnt[active_slot] > 0) {
                cur_weapon = held_id;
            } else if (held_id >= 11 && held_id <= 13 && w3d_inv_cnt[active_slot] > 0) {
                shoot_req = 0; gren_req = 1; gren_type = held_id;
                if (--w3d_inv_cnt[active_slot] <= 0) w3d_inv_type[active_slot] = 0;
            } else if (held_id >= 22 && held_id <= 25 && w3d_inv_cnt[active_slot] > 0) {
                shoot_req = 0; w3d_dirty = 1;
                if (held_id == 22) {
                    if (hp >= 100) msg = "Masz juz pelne 100 HP!";
                    else { hp += 35; if (hp > 100) hp = 100; if (--w3d_inv_cnt[active_slot] <= 0) w3d_inv_type[active_slot] = 0; msg = "UZYTO BANDAZA (+35 HP)!"; }
                } else if (held_id == 23) {
                    buff_speed = 450; if (--w3d_inv_cnt[active_slot] <= 0) w3d_inv_type[active_slot] = 0; msg = "POTKA SZYBKOSCI (+100% SPD na 15s)!";
                } else if (held_id == 24) {
                    buff_strength = 450; if (--w3d_inv_cnt[active_slot] <= 0) w3d_inv_type[active_slot] = 0; msg = "POTKA SILY (+50% DMG na 15s)!";
                } else if (held_id == 25) {
                    buff_jammer = 540; if (--w3d_inv_cnt[active_slot] <= 0) w3d_inv_type[active_slot] = 0; msg = "ZAKLOCACZ RADARU AKTYWNY (18s)!";
                }
            } else {
                shoot_req = 0; msg = "Pusty slot! Wybierz bron [1..9] lub otworz plecak [X]."; w3d_dirty = 1;
            }
        }
        if (drop_req) {
            w3d_dirty = 1; int tid = w3d_inv_type[active_slot];
            if (tid > 1 && w3d_inv_cnt[active_slot] > 0) {
                int drop_ent = (tid >= 2 && tid <= 3) ? 8 : ((tid == 4) ? 9 : ((tid >= 5 && tid <= 6) ? 21 : tid));
                if (--w3d_inv_cnt[active_slot] <= 0) w3d_inv_type[active_slot] = 0;
                for (int ei = 1; ei < W3D_MAX_ENT; ei++)
                    if (!w3d_ents[ei].active || !w3d_ents[ei].alive) {
                        w3d_ents[ei] = (W3DEntity){1, 1, drop_ent, px + ((w3d_cos_lut[angle]*240)>>10), py + ((w3d_sin_lut[angle]*240)>>10), 1, 1, 80, 0, 0, 0, 0}; break;
                    }
                msg = "Wyrzucono przedmiot/granat z aktywnego slota!";
            } else msg = "Tego przedmiotu nie mozna wyrzucic!";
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
w3d_dirty = 1;
}
} else hold_turn_t = 0;
if (move_f || move_b || move_l || move_r) {
if (hold_move_t < 30) hold_move_t++;
int is_sprint = ((sh_shift_down || sh_key_down[0x2A] || sh_key_down[0x36]) && stamina > 5);
int spd = (hold_move_t == 1) ? 18 : ((hold_move_t < 6) ? 0 : (is_sprint ? 74 : 46));
if (buff_speed > 0) spd *= 2; w3d_cur_speed = spd;
if (spd > 0) {
if (is_sprint && hold_move_t >= 6) { stamina -= 2; if (stamina < 0) stamina = 0; }
int cos_a = w3d_cos_lut[angle], sin_a = w3d_sin_lut[angle], vx = 0, vy = 0;
if (move_f) { vx += (cos_a * spd) >> 10; vy += (sin_a * spd) >> 10; }
if (move_b) { vx -= (cos_a * spd) >> 10; vy -= (sin_a * spd) >> 10; }
int st_spd = (hold_move_t == 1) ? 16 : 40;
if (move_l) { int la = (angle + 270) % 360; vx += (w3d_cos_lut[la] * st_spd) >> 10; vy += (w3d_sin_lut[la] * st_spd) >> 10; }
if (move_r) { int ra = (angle + 90) % 360;  vx += (w3d_cos_lut[ra] * st_spd) >> 10; vy += (w3d_sin_lut[ra] * st_spd) >> 10; }
if (w3d_can_move_to(px + vx, py, 75, -1)) px += vx;
if (w3d_can_move_to(px, py + vy, 75, -1)) py += vy;
w3d_dirty = 1;
}
} else { hold_move_t = 0; w3d_cur_speed = 0; }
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
msg = (cur_tp == 12) ? "TELEPORT ZOLTY!" : (cur_tp == 13 ? "TELEPORT ZIELONY!" : (cur_tp == 14 ? "TELEPORT CZERWONY!" : (cur_tp == 15 ? "TELEPORT NIEBIESKI!" : "TELEPORT FIOLETOWY!")));
w3d_dirty = 1;
}
}
for (int dx = 1; dx < w3d_cur_w - 1; dx++)
for (int dy = 1; dy < w3d_cur_h - 1; dy++)
if (w3d_map[dx][dy] == 3 && w3d_door_state[dx][dy] != 0) {
if (w3d_door_state[dx][dy] == 1) {
if (w3d_door_open[dx][dy] + 16 >= 255) { w3d_door_open[dx][dy] = 255; w3d_door_state[dx][dy] = 2; w3d_door_timer[dx][dy] = 160; }
else w3d_door_open[dx][dy] += 16;
w3d_dirty = 1;
} else if (w3d_door_state[dx][dy] == 2) {
if (w3d_door_timer[dx][dy] > 0) w3d_door_timer[dx][dy]--;
else if ((px >> 8) != dx || (py >> 8) != dy) w3d_door_state[dx][dy] = 3;
} else if (w3d_door_state[dx][dy] == 3) {
if (w3d_door_open[dx][dy] <= 16) { w3d_door_open[dx][dy] = 0; w3d_door_state[dx][dy] = 0; }
else w3d_door_open[dx][dy] -= 16;
w3d_dirty = 1;
}
}
if (dm_mode == 0 && !custom_loaded && (px >> 8) >= 28 && ((py >> 8) == 15 || (py >> 8) == 16)) {
level++; score += 1500; px = 3 * 256 + 128; py = 15 * 256 + 128; angle = 0;
w3d_build_dungeon(level); w3d_rebuild_portal_cache(); msg = "PORTAL! Kolejny poziom!"; w3d_dirty = 1;
}
if (use_req) {
int fx = (px + (w3d_cos_lut[angle] * 260) / 1024) >> 8;
int fy = (py + (w3d_sin_lut[angle] * 260) / 1024) >> 8;
if (fx >= 0 && fx < w3d_cur_w && fy >= 0 && fy < w3d_cur_h) {
if (w3d_map[fx][fy] == 3) {
w3d_door_state[fx][fy] = (w3d_door_state[fx][fy] == 0 || w3d_door_state[fx][fy] == 3) ? 1 : 3;
msg = (w3d_door_state[fx][fy] == 1) ? "Otwieranie drzwi..." : "Zamykanie drzwi..."; w3d_dirty = 1;
if (dm_mode > 0) { W3DDeathmatchPkt dpkt = {{'W','3','D','M'}, 3, (int16_t)fx, (int16_t)fy, (int16_t)w3d_door_state[fx][fy], 0, 0, 0, 0}; w3d_dm_send(peer_ip, peer_port, &dpkt); }
} else if (w3d_map[fx][fy] == 6) { w3d_map[fx][fy] = 0; msg = "Odkryto sekretne przejscie!"; w3d_dirty = 1; }
else if (w3d_map[fx][fy] == 5) {
if (!custom_loaded) { level++; score += 1500; px = 3 * 256 + 128; py = 15 * 256 + 128; angle = 0; w3d_build_dungeon(level); w3d_rebuild_portal_cache(); msg = "ZEJSCIE NIZEJ!"; w3d_dirty = 1; }
else { pt_mouse_disable(); sh_render_screen(1); return; }
}
}
}
if (gren_req) {
if (0) { }
else {
int gdmg = (gren_type == 13) ? 140 : (gren_type == 12 ? 110 : 90);
int vx = (w3d_cos_lut[angle] * 64) >> 10, vy = (w3d_sin_lut[angle] * 64) >> 10;
for (int i = 0; i < W3D_MAX_PROJ; i++)
if (!w3d_projs[i].active) { w3d_projs[i] = (W3DProjectile){1, 3, gren_type, px + vx, py + vy, vx, vy, gdmg, 36, 110, 12}; break; }
if (dm_mode > 0) { W3DDeathmatchPkt gpkt = {{'W','3','D','M'}, 4, (int16_t)(px + vx), (int16_t)(py + vy), (int16_t)angle, (int16_t)hp, (int16_t)my_frags, 1, (uint8_t)gdmg, (int16_t)vx, (int16_t)vy, (uint8_t)gren_type}; w3d_dm_send(peer_ip, peer_port, &gpkt); }
msg = "RZUCONO GRANAT!"; w3d_dirty = 1;
}
}
if (shoot_req) {
w3d_dirty = 1;
if (ammo <= 0) msg = "BRAK AMUNICJI!";
else {
ammo--; weapon_anim = 4;
for (int step_b = 1; step_b <= 14; step_b++) {
int bx = (px + ((w3d_cos_lut[angle] * step_b * 128) >> 10)) >> 8;
int by = (py + ((w3d_sin_lut[angle] * step_b * 128) >> 10)) >> 8;
if (bx <= 0 || bx >= w3d_cur_w - 1 || by <= 0 || by >= w3d_cur_h - 1) break;
unsigned char cell_b = w3d_map[bx][by];
if (cell_b == 11) {
w3d_map[bx][by] = 0; int ex = bx * 256 + 128, ey = by * 256 + 128;
for (int sp = 0; sp < W3D_MAX_PROJ; sp++)
if (!w3d_projs[sp].active) { w3d_projs[sp] = (W3DProjectile){1, 4, 7, ex, ey, 0, 0, 110, 14, 64, 0}; break; }
for (int ei2 = 0; ei2 < W3D_MAX_ENT; ei2++) {
if (!w3d_ents[ei2].active || !w3d_ents[ei2].alive) continue;
if (dm_mode == 0 && w3d_ents[ei2].type >= 3 && w3d_ents[ei2].type != 6) continue;
int dx = w3d_ents[ei2].x - ex; if (dx < 0) dx = -dx;
int dy = w3d_ents[ei2].y - ey; if (dy < 0) dy = -dy;
if (dx < 680 && dy < 680) {
w3d_ents[ei2].hp -= 110; w3d_ents[ei2].hurt_timer = 5;
if (w3d_ents[ei2].hp <= 0) { if (dm_mode > 0 && ei2 == 0) { my_frags++; w3d_ents[ei2].hp = 100; } else { w3d_ents[ei2].alive = 0; score += 300; } }
}
}
msg = "BUM! WYSADZILES BECZKE!"; break;
} else if (cell_b != 0 && cell_b != 8 && !(cell_b >= 12 && cell_b <= 20)) break;
}
if (target_ent_idx != -1 && w3d_ents[target_ent_idx].active && w3d_ents[target_ent_idx].alive) {
W3DEntity* te = &w3d_ents[target_ent_idx]; te->hurt_timer = 3;
int wdmg = (cur_weapon == 6) ? 110 : (cur_weapon == 5 ? 75 : (cur_weapon == 4 ? 50 : (cur_weapon == 3 ? 37 : (cur_weapon == 2 ? 27 : 17)))); if (buff_strength > 0) wdmg = (wdmg * 3) >> 1;
if (dm_mode > 0 && target_ent_idx == 0) {
W3DDeathmatchPkt hitp = {{'W','3','D','M'}, 2, (int16_t)px, (int16_t)py, (int16_t)angle, (int16_t)hp, (int16_t)my_frags, 1, (uint8_t)(wdmg > 220 ? 220 : wdmg)};
w3d_dm_send(peer_ip, peer_port, &hitp);
te->hp -= wdmg;
if (te->hp <= 0) { my_frags++; te->hp = 100; msg = "FRAG! Pokonales Gracza 2!"; }
else msg = "TRAFIONO GRACZA 2!";
} else {
te->hp -= wdmg;
if (te->hp <= 0) { te->alive = 0; score += (te->type == 6 ? 5000 : 250); msg = (te->type == 6) ? "BOSS POKONANY!" : "Wrog wyeliminowany!"; }
else msg = "Trafiono przeciwnika!";
}
if (cur_weapon == 5) {
for (int sp = 0; sp < W3D_MAX_PROJ; sp++)
if (!w3d_projs[sp].active) { w3d_projs[sp] = (W3DProjectile){1, 4, 7, te->x, te->y, 0, 0, 80, 12, 64, 0}; break; }
}
}
if (dm_mode > 0) { int bvx = (w3d_cos_lut[angle] * 110) >> 10, bvy = (w3d_sin_lut[angle] * 110) >> 10; W3DDeathmatchPkt spkt = {{'W','3','D','M'}, 5, (int16_t)(px + bvx), (int16_t)(py + bvy), (int16_t)angle, (int16_t)hp, (int16_t)my_frags, 1, 0, (int16_t)bvx, (int16_t)bvy, (uint8_t)(cur_weapon >= 4 ? 10 : 7)}; w3d_dm_send(peer_ip, peer_port, &spkt); }
}
}
if (weapon_anim > 0) { weapon_anim--; w3d_dirty = 1; }
if (!sh_shift_down && stamina < 100) { stamina++; w3d_dirty = 1; }
if (dm_mode > 0) {
if (++net_sync_cd >= 1) {
net_sync_cd = 0;
W3DDeathmatchPkt txp = {{'W','3','D','M'}, 1, (int16_t)px, (int16_t)py, (int16_t)angle, (int16_t)hp, (int16_t)my_frags, (uint8_t)((weapon_anim > 0 ? 1 : 0) | (buff_jammer > 0 ? 2 : 0)), 0};
w3d_dm_send(peer_ip, peer_port, &txp);
}
uint8_t sip[4]; uint16_t sport = 0; W3DDeathmatchPkt rxp;
for (int ulim = 0; ulim < 4 && w3d_dm_recv(sip, &sport, &rxp); ulim++) {
if (w3d_ents[0].x != rxp.x || w3d_ents[0].y != rxp.y || w3d_ents[0].hp != rxp.hp) w3d_dirty = 1;
w3d_ents[0].x = rxp.x; w3d_ents[0].y = rxp.y;
if (rxp.hp > 0) w3d_ents[0].hp = rxp.hp;
peer_frags = rxp.frags; peer_jammed = (rxp.firing & 2) ? 1 : 0;
if (rxp.pkt_type == 2 && rxp.hit_dmg > 0) { int _ab = rxp.hit_dmg >> 1; if (_ab > armor) _ab = armor; armor -= _ab; hp -= (rxp.hit_dmg - _ab); msg = "TRAFIONY PRZEZ GRACZA 2!"; w3d_dirty = 1; }
else if (rxp.pkt_type == 3 && rxp.x >= 0 && rxp.x < w3d_cur_w && rxp.y >= 0 && rxp.y < w3d_cur_h) { w3d_door_state[rxp.x][rxp.y] = (rxp.angle == 3) ? 3 : 1; w3d_dirty = 1; }
else if (rxp.pkt_type == 4) { for (int i = 0; i < W3D_MAX_PROJ; i++) if (!w3d_projs[i].active) { w3d_projs[i] = (W3DProjectile){1, 6, rxp.proj_tex, rxp.x, rxp.y, rxp.vx, rxp.vy, rxp.hit_dmg, 36, 110, 12}; break; } msg = "UWAGA! Granat Gracza 2!"; w3d_dirty = 1; }
else if (rxp.pkt_type == 5) { for (int i = 0; i < W3D_MAX_PROJ; i++) if (!w3d_projs[i].active) { w3d_projs[i] = (W3DProjectile){1, 8, rxp.proj_tex, rxp.x, rxp.y, rxp.vx, rxp.vy, 0, 20, 0, 0}; break; } w3d_dirty = 1; }
else if (rxp.pkt_type == 6) { w3d_chat_push("[GRACZ 2]: ", rxp.chat_txt); w3d_dirty = 1; }
}
}
for (int p = 0; p < W3D_MAX_PROJ; p++) {
if (!w3d_projs[p].active) continue;
if (w3d_projs[p].owner == 8) { w3d_projs[p].x += w3d_projs[p].vx; w3d_projs[p].y += w3d_projs[p].vy; w3d_dirty = 1; int gx = w3d_projs[p].x >> 8, gy = w3d_projs[p].y >> 8; if (--w3d_projs[p].fuse <= 0 || gx < 0 || gx >= w3d_cur_w || gy < 0 || gy >= w3d_cur_h || w3d_map[gx][gy] != 0) w3d_projs[p].active = 0; continue; }
if (w3d_projs[p].owner == 4 || w3d_projs[p].owner == 7) { w3d_dirty = 1; if (--w3d_projs[p].fuse <= 0) w3d_projs[p].active = 0; continue; }
if (w3d_projs[p].owner == 3 || w3d_projs[p].owner == 6) {
int nx = w3d_projs[p].x + w3d_projs[p].vx, ny = w3d_projs[p].y + w3d_projs[p].vy;
int ngx = nx >> 8, ngy = ny >> 8;
if (ngx <= 0 || ngx >= w3d_cur_w - 1 || w3d_map[ngx][w3d_projs[p].y >> 8] != 0) w3d_projs[p].vx = -w3d_projs[p].vx / 2; else w3d_projs[p].x = nx;
if (ngy <= 0 || ngy >= w3d_cur_h - 1 || w3d_map[w3d_projs[p].x >> 8][ngy] != 0) w3d_projs[p].vy = -w3d_projs[p].vy / 2; else w3d_projs[p].y = ny;
w3d_projs[p].vz -= 4; w3d_projs[p].z += w3d_projs[p].vz;
if (w3d_projs[p].z <= 0) { w3d_projs[p].z = 0; w3d_projs[p].vz = (-w3d_projs[p].vz) / 3; w3d_projs[p].vx = (w3d_projs[p].vx * 6) / 10; w3d_projs[p].vy = (w3d_projs[p].vy * 6) / 10; }
w3d_dirty = 1;
if (--w3d_projs[p].fuse <= 0) {
int is_rem = (w3d_projs[p].owner == 6), ex = w3d_projs[p].x, ey = w3d_projs[p].y, gk = w3d_projs[p].tex_id, dmg_g = w3d_projs[p].dmg;
w3d_projs[p].owner = is_rem ? 7 : 4; w3d_projs[p].tex_id = (gk == 13) ? 10 : 7; w3d_projs[p].vx = 0; w3d_projs[p].vy = 0; w3d_projs[p].z = 64; w3d_projs[p].fuse = 14;
if (gk == 11) {
    for (int sh = 0; sh < 16; sh++) {
        int ang_sh = (sh * 360) / 16;
        int svx = (w3d_cos_lut[ang_sh] * 78) >> 10;
        int svy = (w3d_sin_lut[ang_sh] * 78) >> 10;
        for (int s_i = 0; s_i < W3D_MAX_PROJ; s_i++)
            if (!w3d_projs[s_i].active) {
                w3d_projs[s_i] = (W3DProjectile){1, is_rem ? 9 : 5, 7, ex + svx, ey + svy, svx, svy, 28, 22, 48, 0};
                break;
            }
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
        int ex_d = w3d_ents[ei].x - w3d_projs[p].x; if (ex_d < 0) ex_d = -ex_d;
        int ey_d = w3d_ents[ei].y - w3d_projs[p].y; if (ey_d < 0) ey_d = -ey_d;
        if (ex_d < 110 && ey_d < 110) {
            w3d_ents[ei].hp -= w3d_projs[p].dmg; w3d_ents[ei].hurt_timer = 3;
            if (w3d_ents[ei].hp <= 0) { if (dm_mode > 0 && ei == 0) { my_frags++; w3d_ents[ei].hp = 100; } else { w3d_ents[ei].alive = 0; score += 250; } }
            w3d_projs[p].active = 0; break;
        }
    }
    continue;
}
if (w3d_projs[p].owner == 9 && --w3d_projs[p].fuse <= 0) { w3d_projs[p].active = 0; continue; }
int dx = px - w3d_projs[p].x; if (dx < 0) dx = -dx; int dy = py - w3d_projs[p].y; if (dy < 0) dy = -dy;
if (dx < 85 && dy < 85) { int _ab = w3d_projs[p].dmg >> 1; if (_ab > armor) _ab = armor; armor -= _ab; hp -= (w3d_projs[p].dmg - _ab); w3d_projs[p].active = 0; msg = (w3d_projs[p].owner == 9) ? "TRAFIL CIE ODLAMEK GRANATU!" : "TRAFIL CIE POCISK!"; }
}
for (int i = 0; i < W3D_MAX_ENT; i++) {
if (!w3d_ents[i].active) continue;
W3DEntity* e = &w3d_ents[i];
if (!e->alive) {
if (dm_mode > 0 && e->type >= 3 && e->type != 6 && ++e->respawn_cd >= 250) { e->alive = 1; e->respawn_cd = 0; w3d_dirty = 1; }
continue;
}
if (e->hurt_timer > 0) { e->hurt_timer--; w3d_dirty = 1; }
int dx = px - e->x, dy = py - e->y;
int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
if (e->type >= 3 && e->type != 6) {
if (adx < 210 && ady < 210) {
if (e->type == 3 && hp < 100) { hp += 25; if (hp > 100) hp = 100; e->alive = 0; msg = "Zebrano apteczke (+25 HP)!"; w3d_dirty = 1; }
else if (e->type == 4) { ammo += 16; e->alive = 0; msg = "Zebrano amunicje (+16)!"; w3d_dirty = 1; }
else if (e->type == 5) { score += 500; e->alive = 0; msg = "Zebrano skarb (+500 pkt)!"; w3d_dirty = 1; }
else if (e->type == 8) {
                        int d = w3d_rand(2, 4), bonus = w3d_rand(22, 25);
                        w3d_inv_give(d, 1); w3d_inv_give(bonus, 1); ammo += 25; e->alive = 0; w3d_dirty = 1;
                        msg = (bonus==23)?"SKRZYNIA: Bron + POTKA SZYBKOSCI!":((bonus==24)?"SKRZYNIA: Bron + POTKA SILY!":((bonus==25)?"SKRZYNIA: Bron + ZAKLOCACZ RADARU!":"SKRZYNIA: Bron + BANDAZ!"));
                    }
                    else if (e->type == 9) { w3d_inv_give(4, 1); ammo += 20; e->alive = 0; msg = "ZDOBYTO DZIALKO PLAZMOWE!"; w3d_dirty = 1; }
                    else if (e->type >= 11 && e->type <= 13) { if (w3d_inv_give(e->type, 1)) { e->alive = 0; msg = "Zebrano granat do plecaka [SPACJA=Rzut, Z=Wyrzuc]!"; w3d_dirty = 1; } }
                    else if (e->type == 19 && armor < 200) { armor += 50; if (armor > 200) armor = 200; e->alive = 0; msg = "Zebrano KAMIZELKE (+50 ZBR)!"; w3d_dirty = 1; }
                    else if (e->type == 20 && armor < 200) { armor += 100; if (armor > 200) armor = 200; e->alive = 0; msg = "Zebrano PANCERZ TYTANOWY (+100 ZBR)!"; w3d_dirty = 1; }
                    else if (e->type == 21) {
                        int ep = w3d_rand(0, 1), bonus = w3d_rand(23, 25);
                        e->alive = 0; ammo += 35;
                        w3d_inv_give(ep == 0 ? 5 : 6, 1);
                        w3d_inv_give(bonus, 1);
                        if (bonus == 25) w3d_inv_give(24, 1);
                        msg = (ep == 0) ? "EPICKA SKRZYNIA: WYRZUTNIA RAKIET + MIKSTURA/ZAKLOCACZ!" : "EPICKA SKRZYNIA: RAILGUN LASER + MIKSTURA/ZAKLOCACZ!";
                        w3d_dirty = 1;
                    }
                    else if (e->type >= 22 && e->type <= 25) {
                        if (w3d_inv_give(e->type, 1)) {
                            e->alive = 0; w3d_dirty = 1;
                            msg = (e->type==22)?"Zebrano BANDAZ (+35 HP)":((e->type==23)?"Zebrano POTKE SZYBKOSCI":((e->type==24)?"Zebrano POTKE SILY":"Zebrano ZAKLOCACZ RADARU"));
                        }
                    }
                }
                continue;
            }
            if (dm_mode > 0 && i == 0) continue;
if (adx < 2200 && ady < 2200) {
if (++e->ai_cd >= 4) {
e->ai_cd = 0;
if (adx + ady > 360) {
int spd_e = (e->type == 6) ? 30 : 24, sx = (dx > 0) ? spd_e : -spd_e, sy = (dy > 0) ? spd_e : -spd_e;
if (w3d_can_move_to(e->x + sx, e->y, e->radius, i)) { e->x += sx; w3d_dirty = 1; }
if (w3d_can_move_to(e->x, e->y + sy, e->radius, i)) { e->y += sy; w3d_dirty = 1; }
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
    w3d_spawn_enemy_bullet(e->x, e->y, px, py, (e->type == 2 ? 10 : 6));
    e->shoot_cd = 38;
}
w3d_dirty = 1;
}
}
}
if (w3d_dirty) {
w3d_rebuild_hd_textures();
unsigned int* orig_fb = framebuffer; unsigned int orig_pitch = framebuffer_pitch;
framebuffer = w3d_backbuf; framebuffer_pitch = W3D_VIEW_W * 4;
int dirX = w3d_cos_lut[angle], dirY = w3d_sin_lut[angle];
int planeX = (-dirY * 680) / 1024, planeY = (dirX * 680) / 1024;
const uint64_t ceil_col64 = ((uint64_t)0x0012141C << 32) | 0x0012141CULL;
const uint64_t floor_col64 = ((uint64_t)0x002A2A30 << 32) | 0x002A2A30ULL;
int cur_rays = w3d_res_rays[w3d_res_idx], cur_strip = w3d_res_strip[w3d_res_idx], max_steps = w3d_qual_steps[w3d_qual_idx], use_fog = (w3d_qual_idx >= 3);
int is_2048 = (w3d_res_idx == 5) ? 1 : 0;
int active_vh = is_2048 ? 653 : W3D_VIEW_H;
int use_threads = w3d_mt_enabled ? w3d_mt_threads : 1;

uint32_t tsc_lo0, tsc_hi0, tsc_lo1, tsc_hi1;
__asm__ volatile ("rdtsc" : "=a"(tsc_lo0), "=d"(tsc_hi0));

W3DRayJobArgs rargs = { px, py, dirX, dirY, planeX, planeY, cur_rays, cur_strip, max_steps, use_fog, is_2048, active_vh };
smp_parallel_for(cur_rays, use_threads, w3d_raycast_worker, &rargs);

__asm__ volatile ("rdtsc" : "=a"(tsc_lo1), "=d"(tsc_hi1));
uint32_t frame_kcycles = (tsc_lo1 - tsc_lo0) >> 10;

int scnt = 0;
for (int i = 0; i < W3D_MAX_ENT; i++) {
if (!w3d_ents[i].active || !w3d_ents[i].alive) continue;
int rx = w3d_ents[i].x - px, ry = w3d_ents[i].y - py, fwd = (dirX * rx + dirY * ry) >> 10;
if (fwd <= 32) continue;
int side_d = (dirY * rx - dirX * ry) >> 10; if (side_d < 0) side_d = -side_d;
if (side_d > fwd + 160) continue;
spr_x[scnt] = w3d_ents[i].x; spr_y[scnt] = w3d_ents[i].y; spr_tex_id[scnt] = w3d_ents[i].type; spr_ent_ref[scnt] = i; spr_y_shift[scnt] = 0; spr_scale[scnt] = 1;
int dx = rx >> 4, dy = ry >> 4; order[scnt] = scnt; dists[scnt] = dx * dx + dy * dy; scnt++;
}
for (int p = 0; p < W3D_MAX_PROJ; p++) {
if (!w3d_projs[p].active) continue;
int rx = w3d_projs[p].x - px, ry = w3d_projs[p].y - py, fwd = (dirX * rx + dirY * ry) >> 10;
if (fwd <= 32) continue;
int side_d = (dirY * rx - dirX * ry) >> 10; if (side_d < 0) side_d = -side_d;
if (side_d > fwd + 128) continue;
spr_x[scnt] = w3d_projs[p].x; spr_y[scnt] = w3d_projs[p].y; spr_tex_id[scnt] = (w3d_projs[p].tex_id >= 0 && w3d_projs[p].tex_id < 26) ? w3d_projs[p].tex_id : 7;
spr_ent_ref[scnt] = -1; spr_y_shift[scnt] = (w3d_projs[p].owner == 3 || w3d_projs[p].owner == 6) ? (64 - w3d_projs[p].z) : 0;
spr_scale[scnt] = (w3d_projs[p].owner == 4 || w3d_projs[p].owner == 7) ? 3 : 1;
int dx = rx >> 4, dy = ry >> 4; order[scnt] = scnt; dists[scnt] = dx * dx + dy * dy; scnt++;
}
for (int pi = 0; pi < w3d_portal_cnt && scnt < W3D_MAX_ENT + W3D_MAX_PROJ + 31; pi++) {
int mx = w3d_portals[pi].x, my = w3d_portals[pi].y;
int rx = (mx * 256 + 128) - px, ry = (my * 256 + 128) - py, fwd = (dirX * rx + dirY * ry) >> 10;
if (fwd <= 32) continue;
int side_d = (dirY * rx - dirX * ry) >> 10; if (side_d < 0) side_d = -side_d;
if (side_d > fwd + 160) continue;
spr_x[scnt] = mx * 256 + 128; spr_y[scnt] = my * 256 + 128; spr_tex_id[scnt] = 14 + (w3d_portals[pi].type - 12);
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
int spriteScreenX = (W3D_VIEW_W / 2) * (1024 + (transformX * 1024) / transformY) / 1024;
int spriteHeight = (W3D_VIEW_H * 256) / transformY;
if (spr_tex_id[idx] == 6) spriteHeight = (spriteHeight * 5) / 4;
if (spr_scale[idx] > 1) spriteHeight = (spriteHeight * 5) / 2;
int full_w = spriteHeight > 0 ? spriteHeight : 1, full_h = full_w;
int base_x = spriteScreenX - (full_w >> 1), base_y = ((W3D_VIEW_H - full_h) >> 1) + ((spr_y_shift[idx] * full_h) >> 7);
int ei = spr_ent_ref[idx], tid = spr_tex_id[idx];
if (ei != -1 && (tid <= 2 || tid == 6) && base_x <= 512 && base_x + full_w >= 512 && transformY < w3d_zbuf[cur_rays >> 1]) {
target_ent_idx = ei; target_dist_m = (transformY / 128) < 1 ? 1 : (transformY / 128);
}
int T_spr = w3d_tex_sizes[w3d_tex_idx];
int c_start = (base_x + (w3d_hd_x0[tid] * full_w) / T_spr) & ~(cur_strip - 1);
int c_end = base_x + ((w3d_hd_x1[tid] + 1) * full_w) / T_spr;
if (c_start < 0) c_start = 0;
if (c_end > W3D_VIEW_W) c_end = W3D_VIEW_W;
int drawStartY = base_y + (w3d_hd_y0[tid] * full_h) / T_spr, drawEndY = base_y + ((w3d_hd_y1[tid] + 1) * full_h) / T_spr;
if (drawStartY < 0) drawStartY = 0;
if (drawEndY > active_vh) drawEndY = active_vh;
if (c_start >= c_end || drawStartY >= drawEndY) continue;
int spr_tex_step = (T_spr << 16) / full_h, is_hurt = (ei != -1 && w3d_ents[ei].hurt_timer > 0), spairs = cur_strip >> 1;
for (int stripe = c_start; stripe < c_end; stripe += cur_strip) {
int ray_idx = is_2048 ? (stripe << 1) : (stripe / cur_strip);
if (ray_idx < 0 || ray_idx >= cur_rays || transformY >= w3d_zbuf[ray_idx]) continue;
int texX = ((stripe - base_x) * T_spr) / full_w;
if (texX < 0 || texX >= T_spr) continue;
const unsigned int* scol = w3d_spr_hd[tid][texX];
int stex_pos = (drawStartY - base_y) * spr_tex_step;
unsigned int* fb_p = w3d_backbuf + (unsigned int)drawStartY * view_pitch32 + stripe;
for (int y = drawStartY; y < drawEndY; y++) {
int sy_idx = (stex_pos >> 16); if (sy_idx < 0) sy_idx = 0; if (sy_idx >= T_spr) sy_idx = T_spr - 1;
unsigned int pix = scol[sy_idx]; stex_pos += spr_tex_step;
if (pix != 0) {
    if (is_hurt) pix = 0x00FF2222;
    if (spairs == 0) { *fb_p = pix; }
    else { uint64_t p64 = ((uint64_t)pix << 32) | pix; uint64_t* f64 = (uint64_t*)fb_p; for (int pr = 0; pr < spairs; pr++) f64[pr] = p64; }
}
fb_p += view_pitch32;
}
}
}
tex2d_rect(502, 335, 20, 2, target_ent_idx != -1 ? 0x00FF2222 : 0x0000FF00);
tex2d_rect(511, 326, 2, 20, target_ent_idx != -1 ? 0x00FF2222 : 0x0000FF00);
int wy = 550 - weapon_anim * 6;
if (weapon_anim >= 3) { tex2d_rect(492, wy - 26, 40, 26, 0x00FFAA00); tex2d_rect(500, wy - 18, 24, 16, 0x00FFFFFF); }
if (cur_weapon == 1) { tex2d_rect(498, wy + 6, 28, 54, 0x0038404C); tex2d_rect(490, wy + 55, 44, 67, 0x00553311); }
else if (cur_weapon == 2) { tex2d_rect(492, wy - 8, 40, 68, 0x00222830); tex2d_rect(476, wy + 24, 18, 34, 0x00181C22); tex2d_rect(486, wy + 55, 52, 67, 0x00442810); }
else if (cur_weapon == 3) { tex2d_rect(488, wy - 10, 22, 70, 0x002C323C); tex2d_rect(514, wy - 10, 22, 70, 0x002C323C); tex2d_rect(484, wy + 55, 56, 67, 0x00663814); }
else if (cur_weapon == 4) { tex2d_rect(486, wy - 14, 52, 74, 0x00283855); tex2d_rect(504, wy - 6, 16, 48, 0x0000FFFF); tex2d_rect(482, wy + 55, 60, 67, 0x00182030); }
else if (cur_weapon == 5) { tex2d_rect(480, wy - 20, 64, 80, 0x00334422); tex2d_rect(496, wy - 26, 32, 24, 0x00CC2200); tex2d_rect(476, wy + 55, 72, 67, 0x00222818); }
else { tex2d_rect(484, wy - 24, 56, 84, 0x00201438); tex2d_rect(506, wy - 28, 12, 76, 0x00FF00FF); tex2d_rect(509, wy - 28, 6, 76, 0x00FFFFFF); tex2d_rect(480, wy + 55, 64, 67, 0x00382255); }

{
    tex2d_rect(640, 8, 374, 38, 0x000A1220);
    tex2d_rect(640, 8, 374, 2, w3d_mt_enabled ? 0x0000FF88 : 0x00FF5555);
    char b_ut[8], b_on[8], b_kc[12];
    w3d_num_str(w3d_mt_enabled ? w3d_mt_threads : 1, b_ut);
    w3d_num_str(smp_online_cpus, b_on);
    w3d_num_str((int)frame_kcycles, b_kc);
    draw_string(648, 14, w3d_mt_enabled ? "SMP [O]:" : "1-WATEK [O]:", w3d_mt_enabled ? 0x0000FF88 : 0x00FF6666);
    draw_string(746, 14, b_ut, 0x00FFFF00);
    draw_string(766, 14, "/", 0x00888888);
    draw_string(776, 14, b_on, 0x0000FFFF);
    draw_string(806, 14, is_2048 ? "2048x653" : (w3d_res_idx == 4 ? "1024x672" : "STD-HD"), is_2048 ? 0x00FF00FF : (w3d_res_idx == 4 ? 0x0000FFFF : 0x00CCCCCC));
    draw_string(648, 30, "CZAS KLATKI (kCyc):", 0x00AAAAAA);
    draw_string(805, 30, b_kc, 0x0000FF00);
    draw_string(885, 30, "[O]=Opcje", 0x00FFFF00);
}

if (w3d_f3_debug) {
tex2d_rect(10, 10, 310, 126, 0x000A1220); tex2d_rect(10, 10, 310, 2, 0x0000FFFF);
draw_string(18, 16, "LOTOS WOLF3D DEBUG [F3]", 0x00FFFF00);
char b1[12], b2[12], b3[12], b4[12], b5[12], b6[12], b7[12];
w3d_num_str(px >> 8, b1); w3d_num_str(py >> 8, b2); w3d_num_str(px, b3); w3d_num_str(py, b4);
w3d_num_str(angle, b5); w3d_num_str(w3d_cur_speed, b6); w3d_num_str(w3d_map[px >> 8][py >> 8], b7);
draw_string(18, 36, "POZYCJA MAPA X/Y:", 0x00CCCCCC); draw_string(165, 36, b1, 0x0000FF00); draw_string(205, 36, "/", 0x00888888); draw_string(220, 36, b2, 0x0000FF00);
draw_string(18, 54, "SUB-PX (256/krat):", 0x00CCCCCC); draw_string(165, 54, b3, 0x0000FFFF); draw_string(225, 54, b4, 0x0000FFFF);
draw_string(18, 72, "KAT PATRZENIA:", 0x00CCCCCC); draw_string(165, 72, b5, 0x00FFFF00); draw_string(200, 72, "deg", 0x00888888);
draw_string(18, 90, "PREDKOSC RUCHU:", 0x00CCCCCC); draw_string(165, 90, b6, 0x00FF8800);
draw_string(18, 108, "KAFELEK POD NOGAMI:", 0x00CCCCCC); draw_string(180, 108, b7, 0x00FFFFFF);
}
if (w3d_chat_timer > 0) {
    for (int cl = 0; cl < 3; cl++) {
        if (w3d_chat_log[cl][0]) {
            int cy = (w3d_f3_debug ? 146 : 14) + cl * 22;
            tex2d_rect(12, cy - 2, 460, 18, 0x000A1220);
            draw_string(18, cy, w3d_chat_log[cl], (w3d_chat_log[cl][1] == 'J') ? 0x0000FF88 : 0x00FFFF00);
        }
    }
}
framebuffer = orig_fb; framebuffer_pitch = orig_pitch;
for (int by = 0; by < W3D_VIEW_H; by++) {
unsigned int* dst_row = (unsigned int*)((unsigned char*)framebuffer + (unsigned int)by * framebuffer_pitch);
const unsigned int* src_row = w3d_backbuf + (unsigned int)by * W3D_VIEW_W;
int cnt = W3D_VIEW_W;
__asm__ volatile ("rep movsl" : "+D"(dst_row), "+S"(src_row), "+c"(cnt) : : "memory");
}
int cur_lv = dm_mode > 0 ? my_frags : level, cur_sc = dm_mode > 0 ? peer_frags : score;
if (!hud_init_done) {
hud_init_done = 1;
tex2d_rect(0, 672, 1024, 96, 0x00101828); tex2d_rect(0, 672, 1024, 3, 0x000055AA);
draw_string(20, 686, dm_mode > 0 ? "ZABOJS.:" : "DUNGEON:", 0x0000FFFF);
draw_string(165, 686, "HP:", 0x00FF4444); draw_string(235, 686, "ZBR:", 0x0044AAFF);
draw_string(315, 686, "AMUNICJA:", 0x00FFAA00);
draw_string(470, 686, dm_mode > 0 ? "ZGONY:" : "PUNKTY:", 0x00FFFF00);
draw_string(660, 686, "BRON:", 0x0000FFFF); draw_string(825, 686, "SPRINT:", 0x0000FFFF);
}
if (cur_lv != last_lv) { last_lv = cur_lv; char b_lv[8]; w3d_num_str(cur_lv, b_lv); tex2d_rect(115, 686, 48, 12, 0x00101828); draw_string(115, 686, b_lv, 0x00FFFF00); }
if (hp != last_hp) { last_hp = hp; char b_hp[8]; w3d_num_str(hp, b_hp); tex2d_rect(195, 686, 38, 12, 0x00101828); draw_string(195, 686, b_hp, 0x0000FF00); }
if (armor != last_ar) { last_ar = armor; char b_ar[8]; w3d_num_str(armor, b_ar); tex2d_rect(272, 686, 40, 12, 0x00101828); draw_string(272, 686, b_ar, 0x0000FFFF); }
if (ammo != last_ammo) { last_ammo = ammo; char b_am[8]; w3d_num_str(ammo, b_am); tex2d_rect(400, 686, 56, 12, 0x00101828); draw_string(400, 686, b_am, 0x00FFFFFF); }
if (cur_sc != last_sc) { last_sc = cur_sc; char b_sc[12]; w3d_num_str(cur_sc, b_sc); tex2d_rect(565, 686, 85, 12, 0x00101828); draw_string(565, 686, b_sc, 0x00FFFFFF); }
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
        int tid = w3d_inv_type[sl], cnt = w3d_inv_cnt[sl];
        int act = (active_slot == sl);
        tex2d_rect(sx, 704, 66, 16, act ? 0x000055AA : 0x00141E30);
        char lbl[8] = {(char)('1' + sl), ':', '-', '-', '-', '-', 0};
        if (tid > 0 && cnt > 0) {
            const char* sn = w3d_slot_short(tid);
            lbl[2] = sn[0]; lbl[3] = sn[1]; lbl[4] = sn[2];
            lbl[5] = (tid >= 11 && cnt > 1) ? (char)('0' + cnt) : sn[3];
        }
        draw_string(sx + 3, 708, lbl, act ? 0x00FFFF00 : ((tid > 0 && cnt > 0) ? w3d_slot_col(tid) : 0x00445566));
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
        int my = (ry * w3d_cur_h) / rsize;
        unsigned int* rrow = framebuffer + (unsigned int)(ry0 + ry) * pitch32 + rx0;
        for (int rx = 0; rx < rsize; rx++) { int mx = (rx * w3d_cur_w) / rsize; unsigned char cl = w3d_map[mx][my]; rrow[rx] = (cl < 21) ? rpal[cl] : 0x00446699; }
    }
    for (int i = 0; i < W3D_MAX_ENT; i++) {
        if (!w3d_ents[i].active || !w3d_ents[i].alive || !(w3d_ents[i].type <= 2 || w3d_ents[i].type == 6)) continue;
        if (dm_mode > 0 && i == 0 && peer_jammed) continue;
        tex2d_rect(rx0 + ((w3d_ents[i].x >> 8) * rsize) / w3d_cur_w, ry0 + ((w3d_ents[i].y >> 8) * rsize) / w3d_cur_h, 3, 3, (dm_mode > 0 && i == 0) ? 0x0000FFFF : 0x00FF2222);
    }
    tex2d_rect(rx0 + (pgx * rsize) / w3d_cur_w, ry0 + (pgy * rsize) / w3d_cur_h, 3, 3, buff_jammer > 0 ? 0x00668899 : 0x00FFFF00);
}
w3d_dirty = 0;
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
