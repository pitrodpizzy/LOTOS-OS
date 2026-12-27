#ifndef WOLF3D_H
#define WOLF3D_H

#include "tex2d_engine.h"

#define W3D_MAP_W  24
#define W3D_MAP_H  24
#define W3D_VIEW_W 1024
#define W3D_VIEW_H 672
#define W3D_STRIP  8    // 128 paskow po 8 px = ultra-plynne 60 FPS na x86!

static int w3d_sin[360];
static int w3d_cos[360];
static int w3d_trig_ready = 0;

// Pre-obliczone tekstury 32x32 px (indeksowane [typ][u][v] dla maksymalnej szybkosci!)
static unsigned int w3d_tex[10][32][32];
static int w3d_tex_ready = 0;

static void w3d_init_tables(void)
{
    if (!w3d_trig_ready)
    {
        w3d_trig_ready = 1;
        for (int a = 0; a < 360; a++)
        {
            int deg = a % 180;
            int num = 4 * deg * (180 - deg);
            int den = 40500 - deg * (180 - deg);
            int val = (num * 1024) / den;
            w3d_sin[a] = (a < 180) ? val : -val;
        }
        for (int a = 0; a < 360; a++) w3d_cos[a] = w3d_sin[(a + 90) % 360];
    }

    if (!w3d_tex_ready)
    {
        w3d_tex_ready = 1;
        for (int u = 0; u < 32; u++)
        {
            for (int v = 0; v < 32; v++)
            {
                // 1: Bogata Cegla z zaprawa, cieniem i faktura
                int mortar = (v == 0 || v == 16) || ((v < 16) && (u == 0 || u == 16)) || ((v >= 16) && (u == 8 || u == 24));
                int top_edge = (v == 1 || v == 17);
                if (mortar) w3d_tex[1][u][v] = 0x00888888;
                else if (top_edge) w3d_tex[1][u][v] = 0x00CC4433;
                else w3d_tex[1][u][v] = (((u * 3 + v * 5) & 7) == 0) ? 0x007A1E14 : (((u + v) & 1) ? 0x00B23424 : 0x00982A1C);

                // 2: Ciosany Niebieski Kamien Bunkra
                int seam = (u == 0 || v == 0 || (u == 16 && v < 16) || (v == 16));
                if (seam) w3d_tex[2][u][v] = 0x0018243C;
                else if (u == 1 || v == 1 || v == 17) w3d_tex[2][u][v] = 0x005577BB;
                else w3d_tex[2][u][v] = (((u + v * 2) % 5) == 0) ? 0x002B487A : 0x003B5E9C;

                // 3: Zlota Komnata Skarbow z rubinem na srodku
                int dx = u - 16, dy = v - 16;
                if (u < 3 || u > 28 || v < 3 || v > 28) w3d_tex[3][u][v] = 0x00996600;
                else if (dx * dx + dy * dy <= 25) w3d_tex[3][u][v] = ((u + v) & 1) ? 0x00FF2244 : 0x00CC0022;
                else w3d_tex[3][u][v] = ((u + v) & 2) ? 0x00FFDD22 : 0x00DDAA00;

                // 4: Pancerne Stalowe Drzwi z nitami i zamkiem
                if (u < 2 || u > 29 || v < 2 || v > 29) w3d_tex[4][u][v] = 0x00282C34;
                else if (u == 15 || u == 16) w3d_tex[4][u][v] = 0x00181A20;
                else if (u >= 21 && u <= 26 && v >= 13 && v <= 18) w3d_tex[4][u][v] = 0x00FFFF00;
                else if ((u == 5 || u == 26) && (v % 6 == 3)) w3d_tex[4][u][v] = 0x00AABBCC;
                else w3d_tex[4][u][v] = (((u + v) & 3) == 0) ? 0x00668899 : 0x00506E7E;

                // 9: Winda Wyjsciowa (zielony panel + strzalka w gore)
                if (u >= 8 && u <= 23 && v >= 8 && v <= 23)
                    w3d_tex[9][u][v] = ((u + v) & 1) ? 0x0000FF44 : 0x0000AA22;
                else
                    w3d_tex[9][u][v] = 0x00383C44;
            }
        }
    }
}

static unsigned char w3d_map[W3D_MAP_W][W3D_MAP_H];
static int w3d_zbuf[W3D_VIEW_W / W3D_STRIP];

typedef struct {
    int active, alive, x, y, hp, cooldown, type;
} W3dEntity;

#define W3D_MAX_ENT 24
static W3dEntity w3d_ents[W3D_MAX_ENT];

// Zapisuje przykladowa mape, przykladowy mod LASM oraz instrukcje DLAMODS.TXT na dysku FAT32
static void w3d_ensure_disk_files(void)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW)
        auto_mount_or_create_fat32(&global_vol);
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) return;

    unsigned int saved_c = global_vol.current_dir_cluster;
    char saved_p[64];
    for (int i = 0; i < 64; i++) saved_p[i] = global_vol.current_path[i];

    if (!fat32_cd(&global_vol, "WOLF3D"))
    {
        fat32_mkdir(&global_vol, "WOLF3D");
        fat32_cd(&global_vol, "WOLF3D");
    }

    // 1. Plik instrukcji DLAMODS.TXT
    const char* doc =
        "=== LOTOS WOLFENSTEIN 3D - INSTRUKCJA TWORZENIA MAP I MODOW (LASM) ===\r\n"
        "1. FOLDER WOLF3D\\MAPS (SCHEMAT MAPY 24x24):\r\n"
        "   Utworz lub edytuj plik WOLF3D\\MAPS\\MAPA1.MAP (24 linie po 24 znaki):\r\n"
        "   0 = Pusta podloga        1 = Ceglana sciana      2 = Niebieski kamien\r\n"
        "   3 = Zlota komnata        4 = Stalowe drzwi      9 = Winda (Koniec poziomu)\r\n"
        "   P = Pozycja startu gracza\r\n"
        "   S = Straznik (zielony)   O = Oficer (niebieski)\r\n"
        "   H = Apteczka (+25 HP)    A = Amunicja (+16 naboi)\r\n\r\n"
        "2. FOLDER WOLF3D\\MODS (MODY KODOWANE W LASM):\r\n"
        "   Zapisz plik WOLF3D\\MODS\\MOD.ASM w edytorze LASM lub Notepad.\r\n"
        "   Kod MOD.ASM jest kompilowany przez JIT x86 i uruchamiany w kazdej klatce gry!\r\n"
        "   Mozesz uzywac pelnego asemblera x86 oraz nowego silnika tekstur 2D:\r\n"
        "   - TEXRECT 508, 332, 8, 8, 0x0000FFFF  -> Rysuje celownik laserowy na srodku!\r\n"
        "   - TEXBLIT id, x, y                    -> Rysuje wlasna teksture na ekranie 3D\r\n"
        "   - TEXKEY R0                           -> Odczytuje klawisz gracza\r\n"
        "   - BEEP 880                            -> Efekty dzwiekowe w modzie\r\n";
    unsigned int dlen = 0; while (doc[dlen]) dlen++;
    fat32_write_file(&global_vol, "DLAMODS.TXT", (const unsigned char*)doc, dlen);

    // 2. Podfolder MAPS i przykladowy schemat MAPA1.MAP
    if (!fat32_cd(&global_vol, "MAPS")) { fat32_mkdir(&global_vol, "MAPS"); fat32_cd(&global_vol, "MAPS"); }
    unsigned int rsz = 0;
    static unsigned char check_buf[64];
    if (!fat32_read_file(&global_vol, "MAPA1.MAP", check_buf, 64, &rsz))
    {
        const char* sample_map =
            "111111111111111111111111\r\n"
            "1P00001000S0000022222221\r\n"
            "1000H04000000000200000A2\r\n"
            "10000010000000004000O002\r\n"
            "111411100000000020000021\r\n"
            "100000000000000022242221\r\n"
            "100000000333300000000001\r\n"
            "1000000003HA300000S00001\r\n"
            "100000000344300000000001\r\n"
            "111141111100111111411111\r\n"
            "100000000000000000000001\r\n"
            "100000000000000000000001\r\n"
            "122224222200222242222201\r\n"
            "12000S0002002000O0000201\r\n"
            "120000000200200000H00201\r\n"
            "122222222200222222222201\r\n"
            "100000000000000000000001\r\n"
            "10003300S000000O33000001\r\n"
            "100033000000000033000001\r\n"
            "111111111144111111111111\r\n"
            "1000000000OO000000000001\r\n"
            "100000000000000000000001\r\n"
            "100000000099000000000001\r\n"
            "111111111111111111111111\r\n";
        unsigned int mlen = 0; while (sample_map[mlen]) mlen++;
        fat32_write_file(&global_vol, "MAPA1.MAP", (const unsigned char*)sample_map, mlen);
    }
    fat32_cd(&global_vol, "..");

    // 3. Podfolder MODS i przykladowy mod w LASM (MOD.ASM)
    if (!fat32_cd(&global_vol, "MODS")) { fat32_mkdir(&global_vol, "MODS"); fat32_cd(&global_vol, "MODS"); }
    if (!fat32_read_file(&global_vol, "MOD.ASM", check_buf, 64, &rsz))
    {
        const char* sample_mod =
            "; MOD DO WOLFENSTEIN 3D W LASM (CELOWNIK LASEROWY)\r\n"
            "TEXRECT 510, 326, 4, 20, 0x0000FFFF\r\n"
            "TEXRECT 502, 334, 20, 4, 0x0000FFFF\r\n"
            "RET\r\n";
        unsigned int slen = 0; while (sample_mod[slen]) slen++;
        fat32_write_file(&global_vol, "MOD.ASM", (const unsigned char*)sample_mod, slen);
    }

    global_vol.current_dir_cluster = saved_c;
    for (int i = 0; i < 64; i++) global_vol.current_path[i] = saved_p[i];
}

// Wczytuje schemat mapy z WOLF3D\MAPS\MAPA1.MAP (jesli istnieje)
static int w3d_try_load_custom_map(int* start_px, int* start_py)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) return 0;
    unsigned int saved_c = global_vol.current_dir_cluster;
    char saved_p[64];
    for (int i = 0; i < 64; i++) saved_p[i] = global_vol.current_path[i];

    int ok = 0;
    if (fat32_cd(&global_vol, "WOLF3D") && fat32_cd(&global_vol, "MAPS"))
    {
        static unsigned char mbuf[2048];
        unsigned int rsz = 0;
        if (fat32_read_file(&global_vol, "MAPA1.MAP", mbuf, 2000, &rsz) && rsz >= 576)
        {
            for (int i = 0; i < W3D_MAX_ENT; i++) w3d_ents[i].active = 0;
            int ent_idx = 0, x = 0, y = 0;
            for (unsigned int p = 0; p < rsz && y < 24; p++)
            {
                char ch = (char)mbuf[p];
                if (ch == '\r') continue;
                if (ch == '\n') { if (x > 0) { y++; x = 0; } continue; }
                if (x < 24)
                {
                    w3d_map[x][y] = 0;
                    if (ch >= '1' && ch <= '9') w3d_map[x][y] = (unsigned char)(ch - '0');
                    else if (ch == 'P' || ch == 'p') { *start_px = x * 256 + 128; *start_py = y * 256 + 128; }
                    else if ((ch == 'S' || ch == 'O' || ch == 'H' || ch == 'A') && ent_idx < W3D_MAX_ENT)
                    {
                        int tp = (ch == 'S') ? 0 : (ch == 'O' ? 1 : (ch == 'H' ? 2 : 3));
                        w3d_ents[ent_idx++] = (W3dEntity){1, 1, x * 256 + 128, y * 256 + 128, tp == 1 ? 50 : 30, 20, tp};
                    }
                    x++;
                }
            }
            if (y >= 20) ok = 1;
        }
    }

    global_vol.current_dir_cluster = saved_c;
    for (int i = 0; i < 64; i++) global_vol.current_path[i] = saved_p[i];
    return ok;
}

static void w3d_num_str(int val, char* b)
{
    int l = 0, neg = 0;
    if (val < 0) { neg = 1; val = -val; }
    if (val == 0) b[l++] = '0';
    else while (val > 0 && l < 12) { b[l++] = '0' + (val % 10); val /= 10; }
    if (neg) b[l++] = '-';
for (int i = 0; i < l / 2; i++) { char t = b[i]; b[i] = b[l - 1 - i]; b[l - 1 - i] = t; }
b[l] = 0;
}
// Deklaracja funkcji kompilatora JIT z commands.c dla obslugi modow LASM
extern unsigned char lasm_code_mem[];
extern char lasm_src[100][80];
int lasm_compile(char* err_msg);

static int w3d_load_lasm_mod(void)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) return 0;
    unsigned int saved_c = global_vol.current_dir_cluster;
    char saved_p[64];
    for (int i = 0; i < 64; i++) saved_p[i] = global_vol.current_path[i];

    int ok = 0;
    if (fat32_cd(&global_vol, "WOLF3D") && fat32_cd(&global_vol, "MODS"))
    {
        static char mod_src[4096];
        unsigned int rsz = 0;
        if (fat32_read_file(&global_vol, "MOD.ASM", (unsigned char*)mod_src, 4090, &rsz) && rsz > 0)
        {
            for (int r = 0; r < 100; r++) for (int c = 0; c < 80; c++) lasm_src[r][c] = 0;
            int row = 0, col = 0;
            for (unsigned int p = 0; p < rsz && row < 100; p++)
            {
                if (mod_src[p] == 13) continue;
                if (mod_src[p] == 10) { row++; col = 0; continue; }
                if (col < 79) lasm_src[row][col++] = mod_src[p];
            }
            char err[64];
            if (lasm_compile(err) == 0) ok = 1;
        }
    }

    global_vol.current_dir_cluster = saved_c;
    for (int i = 0; i < 64; i++) global_vol.current_path[i] = saved_p[i];
    return ok;
}

void wolf3d_game(void)
{
w3d_init_tables();
w3d_ensure_disk_files();
int mod_active = w3d_load_lasm_mod();
int level = 1, hp = 100, ammo = 32, score = 0, weapon = 1, fire_anim = 0;
while (1)
{
int px = 2 * 256 + 128, py = 2 * 256 + 128, angle = 0;
int custom_map = w3d_try_load_custom_map(&px, &py);
if (!custom_map)
{
const char* layout[24] = {
"111111111111111111111111", "100000100000000022222221", "100000400000000020000021",
"100000100000000040000021", "111411100000000020000021", "100000000000000022242221",
"100000000333300000000001", "100000000300300000000001", "100000000344300000000001",
"111141111100111111411111", "100000000000000000000001", "100000000000000000000001",
"122224222200222242222201", "120000000200200000000201", "120000000200200000000201",
"122222222200222222222201", "100000000000000000000001", "100033000000000033000001",
"100033000000000033000001", "111111111144111111111111", "100000000000000000000001",
"100000000000000000000001", "100000000099000000000001", "111111111111111111111111"
};
for (int y = 0; y < 24; y++)
for (int x = 0; x < 24; x++)
w3d_map[x][y] = (unsigned char)(layout[y][x] - '0');
for (int i = 0; i < W3D_MAX_ENT; i++) w3d_ents[i].active = 0;
const int ex[10] = {10, 19, 10, 11, 18, 5, 16, 8, 15, 10};
const int ey[10] = { 2,  3,  7,  7,  7, 13, 13, 17, 17, 20};
const int et[10] = { 0,  1,  2,  3,  0,  0,  1,  0,  1,  1};
for (int i = 0; i < 10; i++)
w3d_ents[i] = (W3dEntity){1, 1, ex[i] * 256 + 128, ey[i] * 256 + 128, et[i] == 1 ? 50 : 30, 20, et[i]};
}
const char* msg = mod_active
? "MOD LASM AKTYWNY! [WASD] Ruch | [Q/E] Obrot | [F] Drzwi | [SPACJA] Strzal"
: "[WASD] Ruch | [Q/E] Obrot | [F] Drzwi | [SPACJA] Strzal | Folder: C:\\WOLF3D";
while (hp > 0)
{
// 1. Szybkie tlo nieba/sufitu i podlogi
tex2d_rect(0, 0, W3D_VIEW_W, W3D_VIEW_H / 2, 0x00222630);
tex2d_rect(0, W3D_VIEW_H / 2, W3D_VIEW_W, W3D_VIEW_H / 2, 0x00424248);
// 2. Zoptymalizowany Raycasting 3D (128 paskow x 8 px + pre-obliczone tekstury 32x32)
int rays = W3D_VIEW_W / W3D_STRIP;
for (int r = 0; r < rays; r++)
{
int ray_ang = (angle - 32 + (r * 64) / rays + 360) % 360;
int rdx = w3d_cos[ray_ang];
int rdy = w3d_sin[ray_ang];
if (rdx == 0) rdx = 1;
if (rdy == 0) rdy = 1;
int mapX = px >> 8, mapY = py >> 8;
int deltaDistX = (rdx < 0) ? (-262144 / rdx) : (262144 / rdx);
int deltaDistY = (rdy < 0) ? (-262144 / rdy) : (262144 / rdy);
int stepX, stepY, sideDistX, sideDistY;
if (rdx < 0) { stepX = -1; sideDistX = ((px - (mapX << 8)) * deltaDistX) >> 8; }
else         { stepX = 1;  sideDistX = ((((mapX + 1) << 8) - px) * deltaDistX) >> 8; }
if (rdy < 0) { stepY = -1; sideDistY = ((py - (mapY << 8)) * deltaDistY) >> 8; }
else         { stepY = 1;  sideDistY = ((((mapY + 1) << 8) - py) * deltaDistY) >> 8; }
int hit = 0, side = 0, wall_type = 1, steps = 0;
while (!hit && steps++ < 44)
{
if (sideDistX < sideDistY) { sideDistX += deltaDistX; mapX += stepX; side = 0; }
else                       { sideDistY += deltaDistY; mapY += stepY; side = 1; }
if (mapX < 0 || mapX >= W3D_MAP_W || mapY < 0 || mapY >= W3D_MAP_H) { hit = 1; wall_type = 1; }
else if (w3d_map[mapX][mapY] != 0 && w3d_map[mapX][mapY] != 5)
{ hit = 1; wall_type = w3d_map[mapX][mapY]; }
}
int perpDist = (side == 0) ? (sideDistX - deltaDistX) : (sideDistY - deltaDistY);
if (perpDist < 32) perpDist = 32;
w3d_zbuf[r] = perpDist;
int lineH = (W3D_VIEW_H * 256) / perpDist;
int origTop = (W3D_VIEW_H - lineH) / 2;
int drawStart = origTop < 0 ? 0 : origTop;
int drawEnd = origTop + lineH;
if (drawEnd > W3D_VIEW_H) drawEnd = W3D_VIEW_H;
int wallX = (side == 0) ? (py + ((perpDist * rdy) >> 10)) : (px + ((perpDist * rdx) >> 10));
int texU = (wallX & 255) >> 3;
if (wall_type > 9) wall_type = 1;
// Szybkie rysowanie kolumny tekstury z krokiem staloprzecinkowym
int sx = r * W3D_STRIP;
int step_v = (32 << 16) / (lineH > 0 ? lineH : 1);
int tex_pos = (drawStart - origTop) * step_v;
for (int y = drawStart; y < drawEnd; y += 6)
{
int texV = (tex_pos >> 16) & 31;
tex_pos += step_v * 6;
unsigned int c = w3d_tex[wall_type][texU][texV];
if (side == 1) c = (c >> 1) & 0x007F7F7F;
int bh = (y + 6 <= drawEnd) ? 6 : (drawEnd - y);
tex2d_rect(sx, y, W3D_STRIP, bh, c);
}
}
// 3. Render Sprite'ow z Z-buforem
int dirX = w3d_cos[angle], dirY = w3d_sin[angle];
int planeX = (-dirY * 600) >> 10, planeY = (dirX * 600) >> 10;
for (int e = 0; e < W3D_MAX_ENT; e++)
{
if (!w3d_ents[e].active) continue;
int spX = w3d_ents[e].x - px, spY = w3d_ents[e].y - py;
int invDet = (planeX * dirY - dirX * planeY);
if (invDet == 0) continue;
int transX = ((dirY * spX - dirX * spY) * 1024) / invDet;
int transY = ((-planeY * spX + planeX * spY) * 1024) / invDet;
if (transY <= 40) continue;
int sprScreenX = (W3D_VIEW_W / 2) + ((transX * (W3D_VIEW_W / 2)) / transY);
int sprH = (W3D_VIEW_H * 220) / transY;
int sprW = sprH / 2;
if (sprH > W3D_VIEW_H) sprH = W3D_VIEW_H;
int x0 = sprScreenX - sprW / 2;
int y0 = (W3D_VIEW_H - sprH) / 2;
if (!w3d_ents[e].alive) { y0 += sprH / 2; sprH /= 3; }
for (int sx = x0; sx < x0 + sprW; sx += W3D_STRIP)
{
if (sx < 0 || sx >= W3D_VIEW_W) continue;
if (transY >= w3d_zbuf[sx / W3D_STRIP]) continue;
unsigned int body_col = 0x0000AA00;
if (w3d_ents[e].type == 1) body_col = 0x002266CC;
else if (w3d_ents[e].type == 2) body_col = 0x00FFFFFF;
else if (w3d_ents[e].type == 3) body_col = 0x00FFAA00;
tex2d_rect(sx, y0, W3D_STRIP, sprH, body_col);
if (w3d_ents[e].alive && w3d_ents[e].type <= 1)
tex2d_rect(sx, y0 + sprH / 8, W3D_STRIP, sprH / 6, 0x00FFCC99);
if (w3d_ents[e].type == 2)
tex2d_rect(sx, y0 + sprH / 3, W3D_STRIP, sprH / 3, 0x00EE1111);
}
}
// 4. Bron w dloni + Radar
int gun_y = W3D_VIEW_H - 130 - (fire_anim > 0 ? 18 : 0);
tex2d_rect(488, gun_y, 48, 130, weapon == 0 ? 0x00CCCCCC : (weapon == 1 ? 0x00444450 : 0x00222228));
tex2d_rect(498, gun_y - 16, 28, 24, 0x00666677);
if (fire_anim > 0)
{
tex2d_rect(482, gun_y - 44, 60, 32, 0x00FFFF00);
tex2d_rect(496, gun_y - 36, 32, 20, 0x00FFFFFF);
fire_anim--;
}
for (int my = 0; my < 24; my++)
for (int mx = 0; mx < 24; mx++)
{
unsigned char t = w3d_map[mx][my];
unsigned int mc = (t == 0 || t == 5) ? 0x0010141C : (t == 4 ? 0x00FFFF00 : (t == 9 ? 0x0000FF00 : 0x00883322));
tex2d_rect(12 + mx * 4, 12 + my * 4, 4, 4, mc);
}
tex2d_rect(12 + (px >> 8) * 4, 12 + (py >> 8) * 4, 4, 4, 0x0000FFFF);
// 5. Wywolanie skryptu modu z WOLF3D\MODS\MOD.ASM (jesli aktywny!)
if (mod_active)
{
void (*mod_fn)(void) = (void (*)(void))lasm_code_mem;
mod_fn();
}
// 6. Dolny panel HUD
tex2d_rect(0, 672, 1024, 96, 0x00003377);
char b_lv[12], b_hp[12], b_am[12], b_sc[12];
w3d_num_str(level, b_lv); w3d_num_str(hp, b_hp); w3d_num_str(ammo, b_am); w3d_num_str(score, b_sc);
draw_string(24, 686, "POZIOM:", 0x00AAAAAA); draw_string(105, 686, b_lv, 0x00FFFF00);
draw_string(210, 686, "ZDROWIE:", 0x00AAAAAA); draw_string(305, 686, b_hp, hp > 30 ? 0x0000FF00 : 0x00FF3333);
draw_string(410, 686, "AMUNICJA:", 0x00AAAAAA); draw_string(515, 686, b_am, 0x0000FFFF);
draw_string(620, 686, "WYNIK:", 0x00AAAAAA); draw_string(695, 686, b_sc, 0x00FFFF00);
draw_string(820, 686, weapon == 0 ? "[1] NOZ" : (weapon == 1 ? "[2] PISTOLET" : "[3] KARABIN"), 0x0000FF00);
draw_string(24, 728, msg, 0x00FFFFFF);
// 7. Sterowanie (szybki ruch i plynny obrot)
char k = sh_get_char();
if (k == 27) { sh_render_screen(1); return; }
int move_step = 72;
int nx = px, ny = py;
if (k == 'w' || k == 'W' || k == 0x11) { nx += (w3d_cos[angle] * move_step) >> 10; ny += (w3d_sin[angle] * move_step) >> 10; }
if (k == 's' || k == 'S' || k == 0x12) { nx -= (w3d_cos[angle] * move_step) >> 10; ny -= (w3d_sin[angle] * move_step) >> 10; }
if (k == 'a' || k == 'A') { nx += (w3d_sin[angle] * move_step) >> 10; ny -= (w3d_cos[angle] * move_step) >> 10; }
if (k == 'd' || k == 'D') { nx -= (w3d_sin[angle] * move_step) >> 10; ny += (w3d_cos[angle] * move_step) >> 10; }
if (k == 'q' || k == 'Q' || k == 0x13) angle = (angle - 12 + 360) % 360;
if (k == 'e' || k == 'E' || k == 0x14) angle = (angle + 12) % 360;
if (k == '1') weapon = 0;
if (k == '2') weapon = 1;
if (k == '3') weapon = 2;
if (k == 'f' || k == 'F')
{
int fx = (px + ((w3d_cos[angle] * 220) >> 10)) >> 8;
int fy = (py + ((w3d_sin[angle] * 220) >> 10)) >> 8;
if (fx >= 0 && fx < 24 && fy >= 0 && fy < 24 && w3d_map[fx][fy] == 4)
{ w3d_map[fx][fy] = 5; msg = "Otwarto stalowe drzwi!"; }
}
if (k == ' ')
{
if (weapon == 0 || ammo > 0)
{
if (weapon > 0) ammo--;
fire_anim = 2;
int range = (weapon == 0) ? 280 : 2400;
int dmg   = (weapon == 0) ? 40 : (weapon == 1 ? 30 : 50);
for (int e = 0; e < W3D_MAX_ENT; e++)
{
if (!w3d_ents[e].active || !w3d_ents[e].alive || w3d_ents[e].type > 1) continue;
int dx = w3d_ents[e].x - px, dy = w3d_ents[e].y - py;
int dot = (dx * w3d_cos[angle] + dy * w3d_sin[angle]) >> 10;
int cross = (dx * w3d_sin[angle] - dy * w3d_cos[angle]) >> 10;
if (dot > 0 && dot < range && cross > -130 && cross < 130)
{
w3d_ents[e].hp -= dmg;
if (w3d_ents[e].hp <= 0)
{ w3d_ents[e].alive = 0; score += (w3d_ents[e].type == 1 ? 250 : 100); msg = "Przeciwnik wyeliminowany!"; }
else msg = "Trafienie!";
break;
}
}
}
else msg = "Brak amunicji! Przelacz na noz [1]!";
}
int gx = nx >> 8, gy = ny >> 8;
if (gx >= 0 && gx < 24 && gy >= 0 && gy < 24)
{
if (w3d_map[gx][gy] == 9) { level++; score += 500; msg = "UKONCZONO POZIOM! Winda na nastepne pietro!"; break; }
if (w3d_map[gx][gy] == 0 || w3d_map[gx][gy] == 5) { px = nx; py = ny; }
}
for (int e = 0; e < W3D_MAX_ENT; e++)
{
if (!w3d_ents[e].active || !w3d_ents[e].alive) continue;
int dx = px - w3d_ents[e].x, dy = py - w3d_ents[e].y;
int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
if (w3d_ents[e].type >= 2 && adx < 150 && ady < 150)
{
if (w3d_ents[e].type == 2 && hp < 100) { hp += 25; if (hp > 100) hp = 100; w3d_ents[e].active = 0; msg = "Zebrano apteczke (+25 HP)!"; }
else if (w3d_ents[e].type == 3) { ammo += 16; w3d_ents[e].active = 0; msg = "Zebrano amunicje (+16 naboi)!"; }
}
else if (w3d_ents[e].type <= 1 && adx + ady < 1400)
{
int stepx = (dx > 0) ? 14 : -14, stepy = (dy > 0) ? 14 : -14;
int ex = (w3d_ents[e].x + stepx) >> 8, ey = (w3d_ents[e].y + stepy) >> 8;
if (ex >= 0 && ex < 24 && ey >= 0 && ey < 24 && (w3d_map[ex][ey] == 0 || w3d_map[ex][ey] == 5))
{ w3d_ents[e].x += stepx; w3d_ents[e].y += stepy; }
if (--w3d_ents[e].cooldown <= 0)
{
w3d_ents[e].cooldown = 30;
if (adx + ady < 950) { hp -= 8; msg = "Trafienie od straznika (-8 HP)!"; }
}
}
}
}
if (hp <= 0)
{
tex2d_rect(312, 300, 400, 110, 0x00880000);
draw_string(415, 325, "POLEGLES W WALCE!", 0x00FFFF00);
draw_string(360, 365, "Nacisnij dowolny klawisz...", 0x00FFFFFF);
while (sh_get_char() == 0);
sh_render_screen(1);
return;
}
}
}
#endif
