#ifndef SIMCITY_H
#define SIMCITY_H

#include "tex2d_engine.h"

#define ZONE_W 20
#define ZONE_H 18
#define MAX_WORLD_W (ZONE_W * 4)
#define MAX_WORLD_H (ZONE_H * 4)

typedef struct {
    unsigned char type;
    unsigned char level;
    unsigned char powered;
    unsigned char watered;
} CityTile;

typedef struct {
    char magic[8];
    int money;
    int population;
    int year;
    int month;
    int tax_rate;
    int happiness;
    int grid_dim;
    CityTile map[MAX_WORLD_W][MAX_WORLD_H];
} SimCitySave;

static SimCitySave sc_city;
static unsigned int sc_rng = 133799;
static int sc_tex_ready = 0;

typedef struct {
    int active;
    int x, y, dx, dy;
    unsigned int col;
} CityCar;

#define MAX_CARS 48
static CityCar sc_cars[MAX_CARS];

static unsigned int sc_rand(void)
{
    sc_rng = sc_rng * 1664525U + 1013904223U;
    return sc_rng;
}

static void sc_num_to_str(int val, char* b)
{
    int l = 0, neg = 0;
    if (val < 0) { neg = 1; val = -val; }
    if (val == 0) b[l++] = '0';
    else while (val > 0 && l < 13) { b[l++] = '0' + (val % 10); val /= 10; }
    if (neg) b[l++] = '-';
    for (int i = 0; i < l / 2; i++) { char t = b[i]; b[i] = b[l - 1 - i]; b[l - 1 - i] = t; }
    b[l] = 0;
}

// Buduje bank customowych tekstur 32x32 px w silniku tex2d_engine.h (sloty 16..27)
static void sc_build_textures(void)
{
    tex2d_init_defaults(); if (sc_tex_ready) return;
    sc_tex_ready = 1;

    for (int id = 16; id <= 27; id++) tex2d_new_texture(id, 32, 32);

    // 16: Trawa
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
            tex2d_set_texel(16, x, y, ((x + y) % 7 == 0) ? 0x00246A24 : 0x00144616);

    // 17: Droga asfaltowa z pasami
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
        {
            unsigned int col = 0x002C3038;
            if (x >= 14 && x <= 17 && ((y >= 4 && y <= 11) || (y >= 20 && y <= 27))) col = 0x00FFFF66;
            tex2d_set_texel(17, x, y, col);
        }

    // 18: Strefa Mieszkalna (Domki / Bloki z dachem i oknami)
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
        {
            unsigned int col = 0x00144616;
            if (y >= 4 && y <= 8 && x >= 3 && x <= 28) col = 0x00AA3322;
            else if (y > 8 && y <= 29 && x >= 4 && x <= 27)
            {
                col = 0x00228844;
                if ((x % 6 == 1 || x % 6 == 2) && (y % 6 == 1 || y % 6 == 2)) col = 0x00FFFF00;
            }
            tex2d_set_texel(18, x, y, col);
        }

    // 19: Strefa Handlowa (Szklany biurowiec)
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
        {
            unsigned int col = 0x00182230;
            if (y >= 3 && y <= 29 && x >= 4 && x <= 27)
                col = (y % 4 == 0) ? 0x0066FFFF : 0x001155AA;
            tex2d_set_texel(19, x, y, col);
        }

    // 20: Strefa Przemyslowa (Fabryka z kominem i dymem)
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
        {
            unsigned int col = 0x00262018;
            if (y >= 12 && y <= 29 && x >= 3 && x <= 28) col = 0x00886611;
            if (y >= 4 && y <= 12 && x >= 21 && x <= 25) col = 0x00555555;
            if (y >= 1 && y <= 3 && x >= 22 && x <= 28) col = 0x00CCCCCC;
            tex2d_set_texel(20, x, y, col);
        }

    // 21: Elektrownia
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
        {
            unsigned int col = 0x00332010;
            if (y >= 6 && y <= 29 && ((x >= 4 && x <= 13) || (x >= 18 && x <= 27))) col = 0x00DD5500;
            if (x >= 12 && x <= 19 && y >= 13 && y <= 20) col = 0x00FFFF00;
            tex2d_set_texel(21, x, y, col);
        }

    // 22: Wodociagi
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
        {
            unsigned int col = 0x00103050;
            int dx = x - 16, dy = y - 16;
            if (dx * dx + dy * dy <= 144) col = (dx * dx + dy * dy <= 64) ? 0x0088EEFF : 0x000088EE;
            tex2d_set_texel(22, x, y, col);
        }

    // 23: Park / Las
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
        {
            unsigned int col = 0x00144616;
            int d1 = (x - 10) * (x - 10) + (y - 11) * (y - 11);
            int d2 = (x - 21) * (x - 21) + (y - 20) * (y - 20);
            if (d1 <= 45 || d2 <= 50) col = ((x + y) & 1) ? 0x0033CC33 : 0x001E991E;
            tex2d_set_texel(23, x, y, col);
        }

    // 24: Straz Pozarna / Policja
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
        {
            unsigned int col = 0x00281010;
            if (y >= 7 && y <= 29 && x >= 4 && x <= 27) col = 0x00CC1111;
            if (y >= 3 && y <= 6 && x >= 13 && x <= 18) col = 0x0000FFFF;
            tex2d_set_texel(24, x, y, col);
        }

    // 25: Woda / Rzeka
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
            tex2d_set_texel(25, x, y, ((y % 8 == 3) && ((x + y) % 6 < 3)) ? 0x0066CCFF : 0x000E4499);

    // 26: Pozar
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
            tex2d_set_texel(26, x, y, ((x + y) % 3 == 0) ? 0x00FFFF00 : 0x00EE2200);

    // 27: Gory ze szczytem
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
        {
            unsigned int col = 0x00484852;
            int half = y / 2;
            if (x >= 16 - half && x <= 16 + half && y >= 3)
                col = (y < 11) ? 0x00FFFFFF : 0x00777788;
            tex2d_set_texel(27, x, y, col);
        }
}

static void sc_generate_world(int start_money, int grid_dim)
{
    const char* m = "LOTOSCT5";
    for (int i = 0; i < 8; i++) sc_city.magic[i] = m[i];
    sc_city.money = start_money;
    sc_city.population = 0;
    sc_city.year = 1998;
    sc_city.month = 1;
    sc_city.tax_rate = 8;
    sc_city.happiness = 80;
    sc_city.grid_dim = grid_dim;

    int ww = ZONE_W * grid_dim, wh = ZONE_H * grid_dim;
    for (int x = 0; x < ww; x++)
        for (int y = 0; y < wh; y++)
            sc_city.map[x][y] = (CityTile){0, 0, 0, 0};

    int m_cnt = 3 * grid_dim * grid_dim;
    for (int m_idx = 0; m_idx < m_cnt; m_idx++)
    {
        int mx = (int)(sc_rand() % (unsigned int)(ww - 6)) + 3;
        int my = (int)(sc_rand() % (unsigned int)(wh - 6)) + 3;
        int rad = 2 + (int)(sc_rand() % 3);
        for (int dy = -rad; dy <= rad; dy++)
            for (int dx = -rad; dx <= rad; dx++)
            {
                int nx = mx + dx, ny = my + dy;
                int dist2 = dx * dx + dy * dy;
                if (nx >= 0 && nx < ww && ny >= 0 && ny < wh && dist2 <= rad * rad)
                {
                    sc_city.map[nx][ny].type = 11;
                    sc_city.map[nx][ny].level = (dist2 <= (rad * rad) / 3) ? 2 : 1;
                }
            }
    }

    for (int r_idx = 0; r_idx < grid_dim; r_idx++)
    {
        int rx = 7 + r_idx * ZONE_W;
        for (int y = 0; y < wh; y++)
        {
            if (rx >= 0 && rx < ww) { sc_city.map[rx][y].type = 9; sc_city.map[rx][y].level = 0; }
            if (rx + 1 < ww) { sc_city.map[rx + 1][y].type = 9; sc_city.map[rx + 1][y].level = 0; }
            rx += ((int)(sc_rand() % 3) - 1);
            if (rx < 2) rx = 2;
            if (rx > ww - 4) rx = ww - 4;
        }
    }

    int f_cnt = 6 * grid_dim * grid_dim;
    for (int f_idx = 0; f_idx < f_cnt; f_idx++)
    {
        int fx = (int)(sc_rand() % (unsigned int)ww), fy = (int)(sc_rand() % (unsigned int)wh);
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++)
            {
                int nx = fx + dx, ny = fy + dy;
                if (nx >= 0 && nx < ww && ny >= 0 && ny < wh && sc_city.map[nx][ny].type == 0 && (sc_rand() % 2 == 0))
                    sc_city.map[nx][ny].type = 7;
            }
    }

    for (int i = 0; i < MAX_CARS; i++) sc_cars[i].active = 0;
}

static int sc_has_neighbor(int x, int y, unsigned char target, int rad, int ww, int wh)
{
    for (int dy = -rad; dy <= rad; dy++)
        for (int dx = -rad; dx <= rad; dx++)
        {
            int nx = x + dx, ny = y + dy;
            if (nx >= 0 && nx < ww && ny >= 0 && ny < wh && sc_city.map[nx][ny].type == target)
                return 1;
        }
    return 0;
}

static void sc_update_traffic(void)
{
    int ww = ZONE_W * sc_city.grid_dim, wh = ZONE_H * sc_city.grid_dim;
    for (int i = 0; i < MAX_CARS; i++)
    {
        if (!sc_cars[i].active)
        {
            if (sc_city.population > 0 && (sc_rand() % 5 == 0))
            {
                for (int t = 0; t < 25; t++)
                {
                    int rx = (int)(sc_rand() % (unsigned int)ww), ry = (int)(sc_rand() % (unsigned int)wh);
                    if (sc_city.map[rx][ry].type == 1)
                    {
                        sc_cars[i].active = 1; sc_cars[i].x = rx; sc_cars[i].y = ry;
                        sc_cars[i].dx = 1; sc_cars[i].dy = 0;
                        const unsigned int ccols[4] = {0x00FFFF00, 0x00FF4444, 0x0000FFFF, 0x00FFFFFF};
                        sc_cars[i].col = ccols[sc_rand() % 4];
                        break;
                    }
                }
            }
            continue;
        }
        const int dxs[4] = {1, -1, 0, 0}, dys[4] = {0, 0, 1, -1};
        int moved = 0, start_d = (int)(sc_rand() % 4);
        for (int k = 0; k < 4; k++)
        {
            int d = (start_d + k) % 4;
            int nx = sc_cars[i].x + dxs[d], ny = sc_cars[i].y + dys[d];
            if (nx >= 0 && nx < ww && ny >= 0 && ny < wh && sc_city.map[nx][ny].type == 1)
            {
                if (dxs[d] == -sc_cars[i].dx && dys[d] == -sc_cars[i].dy && (sc_rand() % 4 != 0)) continue;
                sc_cars[i].x = nx; sc_cars[i].y = ny; sc_cars[i].dx = dxs[d]; sc_cars[i].dy = dys[d];
                moved = 1; break;
            }
        }
        if (!moved || (sc_rand() % 30 == 0)) sc_cars[i].active = 0;
    }
}

static void sc_simulate_month(void)
{
int ww = ZONE_W * sc_city.grid_dim, wh = ZONE_H * sc_city.grid_dim;
sc_city.month++;
if (sc_city.month > 12) { sc_city.month = 1; sc_city.year++; }
for (int x = 0; x < ww; x++)
for (int y = 0; y < wh; y++)
if (sc_city.map[x][y].type >= 2 && sc_city.map[x][y].type <= 4)
{
sc_city.map[x][y].powered = sc_has_neighbor(x, y, 5, 8, ww, wh);
sc_city.map[x][y].watered = sc_has_neighbor(x, y, 6, 8, ww, wh);
}
int pop = 0, comm = 0, ind = 0, parks = 0, services = 0, roads = 0;
for (int x = 0; x < ww; x++)
for (int y = 0; y < wh; y++)
{
CityTile* t = &sc_city.map[x][y];
if (t->type == 1) roads++;
else if (t->type == 7) parks++;
else if (t->type == 8) services++;
else if (t->type == 10)
{
if (sc_has_neighbor(x, y, 8, 7, ww, wh) || (sc_rand() % 4 == 0)) { t->type = 0; t->level = 0; }
else if (sc_rand() % 5 == 0)
{
int nx = x + ((int)(sc_rand() % 3) - 1), ny = y + ((int)(sc_rand() % 3) - 1);
if (nx >= 0 && nx < ww && ny >= 0 && ny < wh && sc_city.map[nx][ny].type >= 2 && sc_city.map[nx][ny].type <= 4)
sc_city.map[nx][ny].type = 10;
}
}
else if (t->type >= 2 && t->type <= 4)
{
int has_road = sc_has_neighbor(x, y, 1, 1, ww, wh);
int good = (has_road && t->powered && t->watered && sc_city.tax_rate <= 13);
if (good && t->level < 3 && (sc_rand() % 4 == 0)) t->level++;
else if ((!has_road || !t->powered || sc_city.tax_rate > 15) && t->level > 0 && (sc_rand() % 4 == 0)) t->level--;
if (t->type == 2) pop  += 40 + t->level * 90;
if (t->type == 3) comm += 25 + t->level * 60;
if (t->type == 4) ind  += 30 + t->level * 70;
}
}
sc_city.population = pop;
int happy = 78 + (parks / 2) + (services * 4) - (ind / 100) - ((sc_city.tax_rate - 7) * 4);
if (happy < 5) happy = 5; if (happy > 100) happy = 100;
sc_city.happiness = happy;
int income = ((pop + comm * 2 + ind * 2) * sc_city.tax_rate) / 20;
int upkeep = (roads * 2) + (services * 20);
sc_city.money += (income - upkeep);
}
void simcity_game(void)
{
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
sc_build_textures();
int opt_grid = 2, opt_money = 1, opt_seed = 1;
const char* gr_lbl[4] = {"1x1 STREFA", "2x2 STREFY (4)", "3x3 STREFY (9)", "4x4 STREFY (16)"};
const char* mn_lbl[4] = {"$10,000 (Trudny)", "$25,000 (Standard)", "$60,000 (Latwy)", "$999,999 (Sandbox)"};
const int money_vals[4] = {10000, 25000, 60000, 999999};
while (1)
{
tex2d_cls(0x000A101E);
char sbuf[16]; sc_num_to_str(opt_seed, sbuf);
const char* labels[4] = {"1. Siatka stref:", "2. Budzet start:", "3. Seed terenu:", ">>> START SIMCITY <<<"};
const char* vals[4]   = {gr_lbl[opt_grid - 1], mn_lbl[opt_money], sbuf, "[ENTER]"};
int sel = 0;
int act = tex_window_dialog("LOTOS SIMCITY - SILNIK TEKSTUR 32x32 PX (1024x768)", labels, vals, 4, &sel);
if (act == -1) { sh_render_screen(1); return; }
if (sel == 0 && (act == 2 || act == -2 || act == 1)) { opt_grid += (act == -2 ? -1 : 1); if (opt_grid < 1) opt_grid = 4; if (opt_grid > 4) opt_grid = 1; }
else if (sel == 1 && (act == 2 || act == -2 || act == 1)) opt_money = (opt_money + (act == -2 ? 3 : 1)) % 4;
else if (sel == 2 && (act == 2 || act == -2 || act == 1)) { opt_seed += (act == -2 ? -1 : 1); if (opt_seed < 1) opt_seed = 999; }
else if (sel == 3 && act == 1) break;
}
sc_rng = (unsigned int)(opt_seed * 7919 + 42);
sc_generate_world(money_vals[opt_money], opt_grid);
int cx = ZONE_W / 2, cy = ZONE_H / 2, tool = 1, speed = 1, tick = 0;
const char* status = "[WASD] Kursor (krawedz=nowa strefa) | [SPACJA] Buduj | [0-8] Narzedzie | [F2/F3] Zapis";
const int costs[9] = {20, 25, 100, 120, 150, 800, 600, 80, 400};
const char* tnames[9] = {
"[0] BULDOZ. $20", "[1] DROGA   $25", "[2] DOMY   $100",
"[3] SKLEPY $120", "[4] FABRYK.$150", "[5] PRAD   $800",
"[6] WODA   $600", "[7] PARK    $80", "[8] STRAZ  $400"
};
tex2d_cls(0x00080C18);
while (1)
{
int ww = ZONE_W * sc_city.grid_dim, wh = ZONE_H * sc_city.grid_dim;
int zone_x = cx / ZONE_W, zone_y = cy / ZONE_H;
int base_x = zone_x * ZONE_W, base_y = zone_y * ZONE_H;
tex2d_rect(0, 0, 1024, 30, 0x00004488);
draw_string(16, 7, "LOTOS SIMCITY (SILNIK TEKSTUR 32x32) | [F2] Zapisz FAT32 | [F3] Wczytaj | [ESC] Wyjdz", 0x00FFFF00);
for (int zy = 0; zy < ZONE_H; zy++)
for (int zx = 0; zx < ZONE_W; zx++)
{
int wx = base_x + zx, wy = base_y + zy;
CityTile t = sc_city.map[wx][wy];
int tex_id = 16 + t.type;
int sx = 16 + zx * 32, sy = 44 + zy * 32;
tex2d_blit(tex_id, sx, sy);
for (int c = 0; c < MAX_CARS; c++)
if (sc_cars[c].active && sc_cars[c].x == wx && sc_cars[c].y == wy)
{ tex2d_rect(sx + 10, sy + 11, 12, 8, sc_cars[c].col); break; }
if (t.type >= 2 && t.type <= 4 && (!t.powered || !t.watered))
tex2d_rect(sx + 25, sy + 25, 6, 6, !t.powered ? 0x00FF2222 : 0x0000FFFF);
if (wx == cx && wy == cy)
{
tex2d_rect(sx, sy, 32, 3, 0x00FFFF00); tex2d_rect(sx, sy + 29, 32, 3, 0x00FFFF00);
tex2d_rect(sx, sy, 3, 32, 0x00FFFF00); tex2d_rect(sx + 29, sy, 3, 32, 0x00FFFF00);
}
}
tex2d_rect(680, 40, 332, 680, 0x00121A2E);
char b1[16], b2[16], b3[16], b4[16];
sc_num_to_str(sc_city.money, b1);
sc_num_to_str(sc_city.population, b2);
sc_num_to_str(sc_city.year, b3);
sc_num_to_str(sc_city.tax_rate, b4);
draw_string(692, 50, "BUDZET ($):", 0x00AAAAAA);
draw_string(810, 50, b1, sc_city.money >= 0 ? 0x0000FF00 : 0x00FF4444);
draw_string(692, 76, "LUDNOSC:", 0x00AAAAAA);
draw_string(810, 76, b2, 0x0000FFFF);
draw_string(692, 102, "ROK / PODATEK[T]:", 0x00AAAAAA);
draw_string(850, 102, b3, 0x00FFFF00);
draw_string(910, 102, b4, 0x00FFAA00);
draw_string(935, 102, "%", 0x00FFAA00);
draw_string(692, 134, "MINIMAPA REGIONU:", 0x0000FFFF);
tex2d_rect(692, 154, 160, 144, 0x00000000);
for (int my = 0; my < 144; my++)
for (int mx = 0; mx < 160; mx++)
{
int wx = (mx * ww) / 160, wy = (my * wh) / 144;
unsigned char tp = sc_city.map[wx][wy].type;
unsigned int mc = 0x00144616;
if (tp == 1) mc = 0x00666666;
else if (tp == 2) mc = 0x0000FF00;
else if (tp == 3) mc = 0x0000AAFF;
else if (tp == 4) mc = 0x00FFAA00;
else if (tp == 9) mc = 0x001155CC;
else if (tp == 11) mc = 0x009999AA;
put_pixel(692 + mx, 154 + my, mc);
}
int rx1 = 692 + (zone_x * 160) / sc_city.grid_dim, ry1 = 154 + (zone_y * 144) / sc_city.grid_dim;
int rw = 160 / sc_city.grid_dim, rh = 144 / sc_city.grid_dim;
tex2d_rect(rx1, ry1, rw, 2, 0x00FFFF00); tex2d_rect(rx1, ry1 + rh - 2, rw, 2, 0x00FFFF00);
tex2d_rect(rx1, ry1, 2, rh, 0x00FFFF00); tex2d_rect(rx1 + rw - 2, ry1, 2, rh, 0x00FFFF00);
draw_string(692, 316, "NARZEDZIA BUDOWY [0-8]:", 0x00FFFF00); tex2d_rect(688, 336, 316, 292, 0x00121A2E);
for (int i = 0; i < 9; i++)
{
int ty = 340 + i * 32;
if (i == tool) tex2d_rect(688, ty - 4, 316, 24, 0x00225599);
draw_string(696, ty, tnames[i], (i == tool) ? 0x00FFFF00 : 0x00FFFFFF);
}
draw_string(692, 642, "[P] Pauza/Czas   [B] Pozar", 0x0000FFFF);
draw_string(692, 672, "[N] Nowy Region", 0x00AAAAAA);
tex2d_rect(0, 738, 1024, 30, 0x00182438);
draw_string(16, 745, status, 0x00FFFF00);
char k = sh_get_char();
if (k == 27) { sh_render_screen(1); return; }
int old_zx = zone_x, old_zy = zone_y;
if ((k == 'w' || k == 'W' || k == 0x11) && cy > 0) cy--;
if ((k == 's' || k == 'S' || k == 0x12) && cy < wh - 1) cy++;
if ((k == 'a' || k == 'A' || k == 0x13) && cx > 0) cx--;
if ((k == 'd' || k == 'D' || k == 0x14) && cx < ww - 1) cx++;
if ((cx / ZONE_W) != old_zx || (cy / ZONE_H) != old_zy) status = "Przeszles do sasiedniej strefy regionu!";
if (k >= '0' && k <= '8') tool = k - '0';
if (k == 't' || k == 'T') { sc_city.tax_rate = (sc_city.tax_rate + 1) % 21; status = "Zmieniono podatki."; }
if (k == 'p' || k == 'P') { speed = (speed + 1) % 3; }
if (k == 'n' || k == 'N') { sc_generate_world(money_vals[opt_money], sc_city.grid_dim); status = "Wygenerowano nowy region!"; }
if (k == 'b' || k == 'B')
{
for (int t = 0; t < 80; t++)
{
int fx = (int)(sc_rand() % (unsigned int)ww), fy = (int)(sc_rand() % (unsigned int)wh);
if (sc_city.map[fx][fy].type >= 2 && sc_city.map[fx][fy].type <= 4)
{ sc_city.map[fx][fy].type = 10; cx = fx; cy = fy; status = "ALARM! Wybuchl pozar!"; break; }
}
}
if (k == ' ')
{
CityTile* cur = &sc_city.map[cx][cy];
if (cur->type == 9) status = "Nie mozna budowac na wodzie!";
else if (cur->type == 11) status = "Gory blokuja budowe!";
else if (tool == 0)
{
if (cur->type != 0 && sc_city.money >= 20)
{ cur->type = 0; cur->level = 0; sc_city.money -= 20; status = "Wyburzono obiekt (-$20)."; }
}
else if (cur->type == 0)
{
if (sc_city.money >= costs[tool])
{ cur->type = (unsigned char)tool; cur->level = 0; sc_city.money -= costs[tool]; status = "Zbudowano obiekt!"; }
else status = "Brak srodkow w budzecie!";
}
}
else if (k == 0x16)
{
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
static char fn[16] = "MIASTO.CTY";
if (fs_file_dialog(1, "ZAPISZ MIASTO (FAT32)", fn))
{
unsigned int save_sz = (unsigned int)(sizeof(SimCitySave) - sizeof(sc_city.map) + (unsigned int)(ww * MAX_WORLD_H * sizeof(CityTile)));
if (fat32_write_file(&global_vol, fn, (const unsigned char*)&sc_city, save_sz))
status = "SUKCES! Zapisano region na dysku FAT32!";
else status = "BLAD zapisu na dysk!";
}
}
else if (k == 0x17)
{
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
static char fn[16] = "";
if (fs_file_dialog(0, "WCZYTAJ MIASTO (FAT32)", fn))
{
unsigned int rsz = 0;
if (fat32_read_file(&global_vol, fn, (unsigned char*)&sc_city, sizeof(SimCitySave), &rsz) && rsz > 64)
status = "SUKCES! Wczytano miasto z dysku!";
else status = "BLAD odczytu pliku!";
}
}
if (speed > 0)
{
sc_update_traffic();
int limit = (speed == 1) ? 40 : 12;
if (++tick >= limit) { tick = 0; sc_simulate_month(); }
}
for (volatile int d = 0; d < 200000; d++);
}
}
#endif
