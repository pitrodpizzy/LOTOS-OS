#ifndef SUPER_MARIO_H
#define SUPER_MARIO_H

#include "tex2d_engine.h"

#define SMB_W 128
#define SMB_H 22
#define SMB_TILE 32

// Kafelki 0..17:
// 0=Tlo, 1=Ziemia, 2=Cegla, 3=Blok(?), 4=Zuzyty, 5=Rura, 6=Moneta, 7=Flaga,
// 8=Goomba, 9=Koopa, 10=Lawa, 11=Trampolina, 12=Chmurka, 13=Portal,
// 14=Lod(sliski), 15=MostZamkowy, 16=Topor(Axe), 17=BowserSpawn
static unsigned char smb_grid[SMB_W][SMB_H];
static int smb_tex_ready = 0;

typedef struct {
    int active, alive, x, y, vx, vy;
    int type;   // 0=Goomba, 1=Koopa, 2=Skorupa(stoi), 3=Skorupa(pedzi), 4=SuperGrzyb, 5=OgnistyKwiat, 6=Gwiazdka, 7=Bowser
    int hp;
} SmbActor;

typedef struct {
    int active, x, y, vx, vy, is_enemy;
} SmbFireball;

#define SMB_MAX_ACTORS 40
#define SMB_MAX_FIRE   16
static SmbActor smb_actors[SMB_MAX_ACTORS];
static SmbFireball smb_fire[SMB_MAX_FIRE];

static void smb_num_str(int val, char* out)
{
    int l = 0, neg = 0;
    if (val < 0) { neg = 1; val = -val; }
    if (val == 0) out[l++] = '0';
    else while (val > 0 && l < 12) { out[l++] = '0' + (val % 10); val /= 10; }
    if (neg) out[l++] = '-';
    for (int i = 0; i < l / 2; i++) { char t = out[i]; out[i] = out[l - 1 - i]; out[l - 1 - i] = t; }
    out[l] = 0;
}

// Wydajny zapis poziomow z kompresja RLE (Run-Length Encoding: [liczba_powtorzen][typ_kafelka])
static int smb_save_rle(const char* filename)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    static unsigned char rle[4096];
    int p = 0;
    rle[p++] = 'S'; rle[p++] = 'M'; rle[p++] = 'B'; rle[p++] = 'R';

    unsigned char cur = smb_grid[0][0];
    unsigned char run = 0;
    for (int x = 0; x < SMB_W; x++)
        for (int y = 0; y < SMB_H; y++)
        {
            unsigned char v = smb_grid[x][y];
            if (v == cur && run < 250) run++;
            else { rle[p++] = run; rle[p++] = cur; cur = v; run = 1; }
        }
    if (run > 0) { rle[p++] = run; rle[p++] = cur; }
    return fat32_write_file(&global_vol, filename, rle, (unsigned int)p);
}

static int smb_load_rle(const char* filename)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    static unsigned char rle[4096];
    unsigned int rsz = 0;
    if (!fat32_read_file(&global_vol, filename, rle, 4096, &rsz)) return 0;
    if (rsz < 6 || rle[0] != 'S' || rle[1] != 'M' || rle[2] != 'B' || rle[3] != 'R') return 0;

    int p = 4, idx = 0, total = SMB_W * SMB_H;
    while (p + 1 < (int)rsz && idx < total)
    {
        int cnt = rle[p++];
        unsigned char val = rle[p++];
        for (int k = 0; k < cnt && idx < total; k++, idx++)
            smb_grid[idx / SMB_H][idx % SMB_H] = val;
    }
    return idx == total;
}

static void smb_init_textures(void)
{
    tex2d_init_defaults();
    if (smb_tex_ready) return;
    smb_tex_ready = 1;

    for (int id = 32; id <= 55; id++) tex2d_new_texture(id, 32, 32);

    // 32: Ziemia, 33: Cegla, 34: Blok ?, 35: Zuzyty, 36: Rura, 37: Moneta, 38: Flaga
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
        {
            tex2d_set_texel(32, x, y, y < 6 ? (((x + y) & 1) ? 0x0022CC22 : 0x00189918) : ((((x * 3 + y * 5) % 7) == 0) ? 0x00663311 : 0x00884418));
            int m = (y == 0 || y == 16) || ((y < 16) && (x == 0 || x == 16)) || ((y >= 16) && (x == 8 || x == 24));
            tex2d_set_texel(33, x, y, m ? 0x00221100 : 0x00CC4422);
            unsigned int qcol = (x < 2 || x > 29 || y < 2 || y > 29) ? 0x00884400 : 0x00FFAA00;
            if ((x >= 11 && x <= 20 && y >= 6 && y <= 9) || (x >= 17 && x <= 20 && y >= 9 && y <= 15) ||
                (x >= 14 && x <= 18 && y >= 15 && y <= 19) || (x >= 14 && x <= 18 && y >= 23 && y <= 26)) qcol = 0x00FFFFFF;
            tex2d_set_texel(34, x, y, qcol);
            tex2d_set_texel(35, x, y, (x < 2 || x > 29 || y < 2 || y > 29) ? 0x00333333 : 0x00776655);
            if (x >= 2 && x <= 29) tex2d_set_texel(36, x, y, (x >= 6 && x <= 10) ? 0x0055FF55 : (x >= 24 ? 0x00006600 : 0x0000AA00));
            int dx = (x - 16) * 2, dy = y - 16;
            if (dx * dx + dy * dy <= 120) tex2d_set_texel(37, x, y, (x >= 14 && x <= 17 && y >= 9 && y <= 22) ? 0x00FFAA00 : 0x00FFFF22);
            if (x >= 14 && x <= 17) tex2d_set_texel(38, x, y, 0x00EEEEEE);
            else if (x >= 3 && x <= 13 && y >= 4 && y <= 16) tex2d_set_texel(38, x, y, 0x0000FF00);
        }

    // 39: Lawa, 40: Trampolina, 41: Chmurka, 42: Portal, 48: Lod, 49: MostZamkowy, 50: Topor
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
        {
            tex2d_set_texel(39, x, y, (y < 6 && ((x + y) & 2)) ? 0x00FFFF00 : (((x + y) & 1) ? 0x00FF3300 : 0x00CC1100));
            if (y >= 14 && y <= 19 && x >= 3 && x <= 28) tex2d_set_texel(40, x, y, 0x00FF2222);
            else if (y > 19 && y <= 28 && x >= 6 && x <= 25 && ((x + y) % 4 == 0)) tex2d_set_texel(40, x, y, 0x00CCCCCC);
            if (y >= 10 && y <= 22 && x >= 2 && x <= 29) tex2d_set_texel(41, x, y, (y > 18) ? 0x00AADDFF : 0x00FFFFFF);
            int d2 = (x - 16) * (x - 16) + (y - 16) * (y - 16);
            if (d2 <= 196) tex2d_set_texel(42, x, y, d2 <= 64 ? 0x00FFFFFF : (d2 <= 120 ? 0x00AA22FF : 0x0000FFFF));
            tex2d_set_texel(48, x, y, ((x + y) % 6 == 0) ? 0x00FFFFFF : 0x0077DDFF);
            if (y < 10) tex2d_set_texel(49, x, y, ((x % 8) == 0) ? 0x00FFAA00 : 0x00AA3311);
            if (x >= 14 && x <= 17 && y >= 4) tex2d_set_texel(50, x, y, 0x00885522);
            if (x >= 6 && x <= 25 && y >= 4 && y <= 14) tex2d_set_texel(50, x, y, 0x00FFFF00);
        }

    // 43: Mario (Czerwony), 47: Luigi (Zielony), 44: Goomba, 45: Koopa, 46: SuperGrzyb, 51: OgnistyKwiat, 52: Bowser
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
        {
            if (y >= 2 && y <= 7 && x >= 8 && x <= 24) { tex2d_set_texel(43, x, y, 0x00EE1111); tex2d_set_texel(47, x, y, 0x0000CC22); }
            else if (y >= 8 && y <= 15 && x >= 9 && x <= 22) { tex2d_set_texel(43, x, y, 0x00FFCC99); tex2d_set_texel(47, x, y, 0x00FFCC99); }
            else if (y >= 16 && y <= 25 && x >= 7 && x <= 24)
            {
                tex2d_set_texel(43, x, y, (x >= 11 && x <= 20) ? 0x001144CC : 0x00EE1111);
                tex2d_set_texel(47, x, y, (x >= 11 && x <= 20) ? 0x001144CC : 0x0000CC22);
            }
            else if (y >= 26 && y <= 31 && ((x >= 7 && x <= 13) || (x >= 18 && x <= 24)))
            { tex2d_set_texel(43, x, y, 0x00663311); tex2d_set_texel(47, x, y, 0x00663311); }

            // Goomba (44)
            if (y >= 6 && y <= 20 && x >= 5 && x <= 26) tex2d_set_texel(44, x, y, 0x00994411);
            else if (y >= 21 && y <= 26 && x >= 10 && x <= 21) tex2d_set_texel(44, x, y, 0x00FFCC99);
            else if (y >= 27 && y <= 31 && ((x >= 6 && x <= 13) || (x >= 18 && x <= 25))) tex2d_set_texel(44, x, y, 0x00221100);

            // Koopa (45)
            if (y >= 4 && y <= 12 && x >= 18 && x <= 26) tex2d_set_texel(45, x, y, 0x00FFCC44);
            else if (y >= 11 && y <= 25 && x >= 6 && x <= 23) tex2d_set_texel(45, x, y, ((x + y) & 2) ? 0x0000CC00 : 0x00008800);
            else if (y >= 26 && y <= 31 && ((x >= 8 && x <= 13) || (x >= 17 && x <= 22))) tex2d_set_texel(45, x, y, 0x00FFAA00);

            // SuperGrzyb (46)
            if (y >= 5 && y <= 19 && x >= 5 && x <= 26) tex2d_set_texel(46, x, y, (x >= 12 && x <= 19 && y >= 8 && y <= 14) ? 0x00FFFFFF : 0x00EE1111);
            else if (y >= 20 && y <= 29 && x >= 10 && x <= 21) tex2d_set_texel(46, x, y, 0x00FFDDAA);

            // OgnistyKwiat (51)
            if (y >= 4 && y <= 16 && x >= 7 && x <= 24) tex2d_set_texel(51, x, y, (x >= 12 && x <= 19 && y >= 8 && y <= 12) ? 0x00FFFF00 : 0x00FF4400);
            else if (y >= 17 && y <= 29 && x >= 14 && x <= 17) tex2d_set_texel(51, x, y, 0x0000DD00);

            // Bowser (52)
            if (y >= 3 && y <= 28 && x >= 4 && x <= 27)
                tex2d_set_texel(52, x, y, (x >= 16) ? 0x00008800 : ((y < 12) ? 0x00FF3300 : 0x00FFCC33));
        }
}

// Generator wszystkich 32 klasycznych poziomow (Swiat 1-1 .. 8-4)!
static void smb_generate_stage(int world, int stage)
{
    int idx = (world - 1) * 4 + stage; // 1..32
    for (int x = 0; x < SMB_W; x++)
        for (int y = 0; y < SMB_H; y++)
            smb_grid[x][y] = 0;

    int is_castle = (stage == 4);
    int is_under  = (stage == 2 && (world % 2 == 1));
    int is_ice    = (world == 5 || world == 7);

    // Podloze
    for (int x = 0; x < SMB_W; x++)
    {
        int pit = ((x > 16 && x < 110) && ((x + idx * 7) % 23 < (2 + world / 3)));
        if (is_castle && x >= 98 && x <= 112) pit = 1; // Przepasc z lawa pod mostem Bowsera!
        if (pit)
        {
            if (is_castle) { smb_grid[x][20] = 10; smb_grid[x][21] = 10; }
            continue;
        }
        unsigned char floor_t = is_castle ? 2 : (is_ice ? 14 : 1);
        smb_grid[x][20] = floor_t;
        smb_grid[x][21] = floor_t;
        if (is_under || is_castle) smb_grid[x][0] = 2; // Sufit w podziemiach i zamku
    }

    // Bloki '?' i cegly
    for (int x = 12; x < 102; x += 9)
    {
        int row = 15 - ((x + idx) % 3);
        smb_grid[x][row] = 2;
        smb_grid[x + 1][row] = 3;
        smb_grid[x + 2][row] = ((x + idx) % 2 == 0) ? 2 : 3;
        if ((x + idx) % 4 == 0) smb_grid[x + 1][row - 4] = 3;
    }

    // Rury i monety
    for (int x = 22; x < 95; x += 17)
    {
        if (smb_grid[x][20] != 0 && smb_grid[x][20] != 10)
        {
            int h = 2 + ((x + world) % 3);
            for (int k = 0; k < h; k++) smb_grid[x][19 - k] = 5;
        }
        for (int c = 0; c < 4; c++) smb_grid[x + 3 + c][12] = 6;
    }

    // Dodatkowe mechaniki w wybranych swiatach (trampoliny, chmurki, portale)
    if (!is_castle && world >= 2)
    {
        smb_grid[48][19] = 11; // Trampolina
        for (int x = 51; x <= 56; x++) smb_grid[x][10] = 12; // Chmurki
    }
if (world >= 4 && !is_castle)
{
smb_grid[66][19] = 13; // Portal wejsciowy
smb_grid[80][13] = 13; // Portal wyjsciowy
}
// Wrogowie (liczba i trudnosc rosnie ze swiatem 1..8)
int step_e = 14 - world;
if (step_e < 6) step_e = 6;
for (int x = 18; x < 96; x += step_e)
if (smb_grid[x][20] != 0 && smb_grid[x][20] != 10)
smb_grid[x][19] = ((x + world) % 3 == 0) ? 9 : 8;
// Meta: Zamek Bowsera (Most + Bowser + Topor) albo Maszt z Flaga!
if (is_castle)
{
for (int x = 98; x <= 112; x++) smb_grid[x][16] = 15; // Most nad lawa
smb_grid[108][15] = 17; // Bowser na moscie!
smb_grid[114][15] = 16; // Topor (AXE) zawalajacy most!
}
else
{
for (int s = 0; s < 5; s++)
for (int h = 0; h <= s; h++)
smb_grid[106 + s][19 - h] = 2;
for (int y = 9; y <= 19; y++) smb_grid[118][y] = 7;
}
}
static void smb_spawn_actors(void)
{
for (int i = 0; i < SMB_MAX_ACTORS; i++) smb_actors[i].active = 0;
for (int i = 0; i < SMB_MAX_FIRE; i++) smb_fire[i].active = 0;
int idx = 0;
for (int x = 0; x < SMB_W; x++)
for (int y = 0; y < SMB_H; y++)
{
unsigned char t = smb_grid[x][y];
if ((t == 8 || t == 9 || t == 17) && idx < SMB_MAX_ACTORS)
{
int tp = (t == 8) ? 0 : (t == 9 ? 1 : 7);
smb_actors[idx++] = (SmbActor){1, 1, x * SMB_TILE, y * SMB_TILE, tp == 7 ? -1 : -2, 0, tp, tp == 7 ? 5 : 1};
}
}
}
static int smb_is_solid(int gx, int gy, int from_above)
{
if (gx < 0 || gx >= SMB_W) return 1;
if (gy < 0 || gy >= SMB_H) return 0;
unsigned char t = smb_grid[gx][gy];
if (t == 1 || t == 2 || t == 3 || t == 4 || t == 5 || t == 14 || t == 15) return 1;
if (t == 12 && from_above) return 1;
return 0;
}
static void smb_level_editor(void)
{
int cx = 8, cy = 15, cam_x = 0, brush = 2;
const char* status = "[WASD] Kursor | [SPACJA] Postaw/Usun | [0-9/Q-U] Element | [P] Graj | [F2/F3] Zapis RLE";
const char* bnames[18] = {
"[0] GUMKA", "[1] ZIEMIA", "[2] CEGLA", "[3] BLOK ?", "[4] PUSTY",
"[5] RURA", "[6] MONETA", "[7] FLAGA", "[8] GOOMBA", "[9] KOOPA",
"[Q] LAWA", "[E] TRAMPOLINA", "[R] CHMURKA", "[T] PORTAL",
"[Y] LOD (SLISKI)", "[U] MOST ZAMKOWY", "[I] TOPOR (AXE)", "[O] BOWSER"
};
while (1)
{
if (cx < cam_x + 4 && cam_x > 0) cam_x = cx - 4;
if (cx > cam_x + 27 && cam_x < SMB_W - 32) cam_x = cx - 27;
if (cam_x < 0) cam_x = 0;
if (cam_x > SMB_W - 32) cam_x = SMB_W - 32;
tex2d_rect(0, 0, 1024, 64, 0x00004488);
draw_string(14, 8, "SUPER MARIO EDYTOR (WSZYSTKIE MECHANIKI + KOMPRESJA RLE) | Pedzel:", 0x00FFFF00);
draw_string(560, 8, bnames[brush], 0x0000FF00);
draw_string(14, 36, "[0-9] Klasyczne | [Q]Lawa [E]Tramp [R]Chmurka [T]Portal [Y]Lod [U]Most [I]Topor [O]Bowser | [P]Graj", 0x00FFFFFF);
for (int vy = 0; vy < SMB_H; vy++)
for (int vx = 0; vx < 32; vx++)
{
int wx = cam_x + vx, sx = vx * 32, sy = 64 + vy * 32;
unsigned char t = smb_grid[wx][vy];
tex2d_rect(sx, sy, 32, 32, 0x003377CC);
const int map_tid[18] = {-1, 32, 33, 34, 35, 36, 37, 38, 44, 45, 39, 40, 41, 42, 48, 49, 50, 52};
if (t < 18 && map_tid[t] != -1) tex2d_blit(map_tid[t], sx, sy);
if (wx == cx && vy == cy)
{
tex2d_rect(sx, sy, 32, 3, 0x00FFFF00); tex2d_rect(sx, sy + 29, 32, 3, 0x00FFFF00);
tex2d_rect(sx, sy, 3, 32, 0x00FFFF00); tex2d_rect(sx + 29, sy, 3, 32, 0x00FFFF00);
}
}
tex2d_rect(0, 740, 1024, 28, 0x00182438);
draw_string(14, 746, status, 0x0000FFFF);
char k = 0; while ((k = sh_get_char()) == 0);
if (k == 27 || k == 'p' || k == 'P') return;
if ((k == 'w' || k == 'W' || k == 0x11) && cy > 0) cy--;
if ((k == 's' || k == 'S' || k == 0x12) && cy < SMB_H - 1) cy++;
if ((k == 'a' || k == 'A' || k == 0x13) && cx > 0) cx--;
if ((k == 'd' || k == 'D' || k == 0x14) && cx < SMB_W - 1) cx++;
if (k >= '0' && k <= '9') brush = k - '0';
if (k == 'q' || k == 'Q') brush = 10;
if (k == 'e' || k == 'E') brush = 11;
if (k == 'r' || k == 'R') brush = 12;
if (k == 't' || k == 'T') brush = 13;
if (k == 'y' || k == 'Y') brush = 14;
if (k == 'u' || k == 'U') brush = 15;
if (k == 'i' || k == 'I') brush = 16;
if (k == 'o' || k == 'O') brush = 17;
if (k == ' ') { smb_grid[cx][cy] = (smb_grid[cx][cy] == brush) ? 0 : (unsigned char)brush; }
else if (k == 0x16)
{
static char fn[16] = "MARIO1.RLE";
if (fs_file_dialog(1, "ZAPISZ POZIOM (KOMPRESJA RLE)", fn))
status = smb_save_rle(fn) ? "SUKCES! Zapisano skompresowany poziom RLE!" : "BLAD zapisu!";
}
else if (k == 0x17)
{
static char fn[16] = "";
if (fs_file_dialog(0, "WCZYTAJ POZIOM RLE", fn))
status = smb_load_rle(fn) ? "SUKCES! Wczytano poziom RLE!" : "BLAD odczytu pliku!";
}
}
}
void super_mario_game(void)
{
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
smb_init_textures();
int two_players = 0, start_world = 1, custom_mode = 0;
const char* p_lbl[2] = {"1 GRACZ (MARIO)", "2 GRACZY NA ZMIANE (MARIO & LUIGI)"};
const char* w_lbl[8] = {"SWIAT 1 (1-1..1-4)", "SWIAT 2 (2-1..2-4)", "SWIAT 3 (3-1..3-4)", "SWIAT 4 (4-1..4-4)",
"SWIAT 5 (5-1..5-4)", "SWIAT 6 (6-1..6-4)", "SWIAT 7 (7-1..7-4)", "SWIAT 8 (8-1..8-4)"};
tex2d_cls(0x00184488);
while (1)
{
const char* labels[4] = {"1. Tryb gry:", "2. Wybor Swiata:", "3. Otworz Edytor Poziomow", ">>> START GRY <<<"};
const char* vals[4]   = {p_lbl[two_players], w_lbl[start_world - 1], "[ENTER]", "[ENTER]"};
int sel = 0;
int act = tex_window_dialog("SUPER MARIO BROS (32 POZIOMY + 2 GRACZY + EDYTOR)", labels, vals, 4, &sel);
if (act == -1) { sh_render_screen(1); return; }
if (sel == 0 && (act == 2 || act == -2 || act == 1)) two_players = !two_players;
else if (sel == 1 && (act == 2 || act == -2 || act == 1)) { start_world += (act == -2 ? -1 : 1); if (start_world < 1) start_world = 8; if (start_world > 8) start_world = 1; }
else if (sel == 2 && act == 1) { smb_generate_stage(start_world, 1); smb_level_editor(); custom_mode = 1; break; }
else if (sel == 3 && act == 1) { custom_mode = 0; break; }
}
// Stan 2 graczy (0 = Mario, 1 = Luigi)
int cur_p = 0;
int lives[2]  = {3, two_players ? 3 : 0};
int coins[2]  = {0, 0};
int score[2]  = {0, 0};
int world[2]  = {start_world, start_world};
int stage[2]  = {1, 1};
int power[2]  = {0, 0}; // 0=Maly, 1=Duzy, 2=OgnistyKwiat
while (lives[0] > 0 || lives[1] > 0)
{
if (lives[cur_p] <= 0) cur_p = !cur_p;
if (!custom_mode) smb_generate_stage(world[cur_p], stage[cur_p]);
smb_spawn_actors();
int px = 2 * SMB_TILE, py = 18 * SMB_TILE;
int vx = 0, vy = 0, on_ground = 0, facing = 1, portal_cd = 0, fire_cd = 0, won = 0, dead = 0;
unsigned int sky_col = (stage[cur_p] == 4) ? 0x00100808 : ((stage[cur_p] == 2 && world[cur_p] % 2 == 1) ? 0x00081024 : 0x003377CC);
while (!dead && !won)
{
int cam_x = px - 360;
if (cam_x < 0) cam_x = 0;
if (cam_x > (SMB_W - 32) * SMB_TILE) cam_x = (SMB_W - 32) * SMB_TILE;
// Gorny pasek HUD (Mario vs Luigi, Swiat-Poziom, Monety, Zycia)
tex2d_rect(0, 0, 1024, 64, 0x00101828);
char b_sc[12], b_co[12], b_lv[12], b_w[4], b_s[4];
smb_num_str(score[cur_p], b_sc); smb_num_str(coins[cur_p], b_co); smb_num_str(lives[cur_p], b_lv);
smb_num_str(world[cur_p], b_w); smb_num_str(stage[cur_p], b_s);
draw_string(16, 10, cur_p == 0 ? "MARIO:" : "LUIGI:", cur_p == 0 ? 0x00FF4444 : 0x0000FF44);
draw_string(85, 10, b_sc, 0x00FFFFFF);
draw_string(205, 10, "SWIAT:", 0x0000FFFF);
draw_string(270, 10, b_w, 0x00FFFF00); draw_string(284, 10, "-", 0x00FFFF00); draw_string(296, 10, b_s, 0x00FFFF00);
draw_string(340, 10, "MONETY:", 0x00FFFF00); draw_string(418, 10, b_co, 0x00FFFF00);
draw_string(480, 10, "ZYCIA:", 0x0000FF00); draw_string(548, 10, b_lv, 0x0000FF00);
draw_string(600, 10, "[WASD] Ruch [X] Ogien [E] Edytor [ESC]", 0x00CCCCCC);
// Render widocznych kafelkow
int first_col = cam_x / SMB_TILE, off_x = cam_x % SMB_TILE;
const int map_tid[18] = {-1, 32, 33, 34, 35, 36, 37, 38, -1, -1, 39, 40, 41, 42, 48, 49, 50, -1};
for (int vy_t = 0; vy_t < SMB_H; vy_t++)
for (int vx_t = 0; vx_t <= 32; vx_t++)
{
int wx = first_col + vx_t;
if (wx >= SMB_W) break;
int sx = vx_t * SMB_TILE - off_x, sy = 64 + vy_t * SMB_TILE;
tex2d_rect(sx, sy, 32, 32, sky_col);
unsigned char t = smb_grid[wx][vy_t];
if (t < 18 && map_tid[t] != -1) tex2d_blit(map_tid[t], sx, sy);
}
// Kule ognia (Mario oraz Bowser)
if (fire_cd > 0) fire_cd--;
for (int f = 0; f < SMB_MAX_FIRE; f++)
{
if (!smb_fire[f].active) continue;
smb_fire[f].x += smb_fire[f].vx;
smb_fire[f].y += smb_fire[f].vy;
if (!smb_fire[f].is_enemy)
{
smb_fire[f].vy += 2;
int fgx = (smb_fire[f].x + 6) / SMB_TILE, fgy = (smb_fire[f].y + 10) / SMB_TILE;
if (smb_is_solid(fgx, fgy, 1)) smb_fire[f].vy = -8;
if (smb_is_solid(fgx, (smb_fire[f].y + 4) / SMB_TILE, 0)) smb_fire[f].active = 0;
}
int fsx = smb_fire[f].x - cam_x, fsy = 64 + smb_fire[f].y;
if (fsx < -16 || fsx > 1040) { smb_fire[f].active = 0; continue; }
tex2d_rect(fsx, fsy, 10, 10, smb_fire[f].is_enemy ? 0x00FF2200 : 0x00FFAA00);
tex2d_rect(fsx + 2, fsy + 2, 6, 6, 0x00FFFF00);
if (smb_fire[f].is_enemy && tex2d_collide_rect(fsx, fsy, 10, 10, px - cam_x + 4, 64 + py + 4, 24, 24))
{
smb_fire[f].active = 0;
if (power[cur_p] > 0) power[cur_p]--; else dead = 1;
}
}
// AI i render aktorow (Goomba, Koopa, Skorupa, SuperGrzyb, OgnistyKwiat, Bowser)
for (int i = 0; i < SMB_MAX_ACTORS; i++)
{
if (!smb_actors[i].active || !smb_actors[i].alive) continue;
SmbActor* a = &smb_actors[i];
if (a->type != 5 && a->type != 2) // Ognisty kwiat i stojaca skorupa nie chodza
{
int nax = a->x + a->vx;
int gx_chk = (a->vx > 0 ? (nax + 28) : nax) / SMB_TILE;
int gy_chk = (a->y + 16) / SMB_TILE;
if (smb_is_solid(gx_chk, gy_chk, 0)) a->vx = -a->vx;
else a->x = nax;
}
// Bowser zieje ogniem!
if (a->type == 7 && (a->x - px) < 420 && (a->x - px) > 0 && (a->x % 45 == 0))
{
for (int f = 0; f < SMB_MAX_FIRE; f++)
if (!smb_fire[f].active)
{ smb_fire[f] = (SmbFireball){1, a->x - 12, a->y + 10, -6, 0, 1}; break; }
}
// Trafienie wroga kula ognia gracza
for (int f = 0; f < SMB_MAX_FIRE; f++)
if (smb_fire[f].active && !smb_fire[f].is_enemy && a->type != 4 && a->type != 5 &&
tex2d_collide_rect(smb_fire[f].x, smb_fire[f].y, 10, 10, a->x, a->y, 32, 32))
{
smb_fire[f].active = 0;
a->hp--;
if (a->hp <= 0) { a->alive = 0; score[cur_p] += 300; }
}
// Pedzaca skorupa Koopa kosi innych wrogow!
if (a->type == 3)
for (int j = 0; j < SMB_MAX_ACTORS; j++)
if (i != j && smb_actors[j].active && smb_actors[j].alive && smb_actors[j].type <= 1 &&
tex2d_collide_rect(a->x, a->y, 30, 30, smb_actors[j].x, smb_actors[j].y, 30, 30))
{ smb_actors[j].alive = 0; score[cur_p] += 200; }
int asx = a->x - cam_x, asy = 64 + a->y;
if (asx > -32 && asx < 1024)
{
int atid = 44;
if (a->type == 1 || a->type == 2 || a->type == 3) atid = 45;
else if (a->type == 4) atid = 46;
else if (a->type == 5) atid = 51;
else if (a->type == 7) atid = 52;
tex2d_blit(atid, asx, asy);
}
// Kolizja z Mario / Luigi
if (tex2d_collide_rect(px + 4, py + 4, 24, 24, a->x + 4, a->y + 4, 24, 24))
{
if (a->type == 4) { if (power[cur_p] < 1) power[cur_p] = 1; score[cur_p] += 1000; a->active = 0; }
else if (a->type == 5) { power[cur_p] = 2; score[cur_p] += 1000; a->active = 0; }
else if (a->type == 2) { a->type = 3; a->vx = facing * 10; score[cur_p] += 400; }
else if (vy > 0 && (py + 22) < (a->y + 16) && a->type != 7)
{
vy = -12; score[cur_p] += 200;
if (a->type == 1) { a->type = 2; a->vx = 0; } // Koopa chowa sie w skorupie!
else a->alive = 0;
}
else
{
if (power[cur_p] > 0) { power[cur_p]--; if (a->type != 7) a->alive = 0; }
else dead = 1;
}
}
}
// Rysowanie Mario / Luigi (ze wskaznikiem rozmiaru i Ognistego Kwiatu)
tex2d_blit(cur_p == 0 ? 43 : 47, px - cam_x, 64 + py);
if (power[cur_p] >= 1)
tex2d_rect(px - cam_x + 8, 64 + py - 8, 16, 8, power[cur_p] == 2 ? 0x00FFFFFF : (cur_p == 0 ? 0x00EE1111 : 0x0000CC22));
char k = sh_get_char();
if (k == 27) { sh_render_screen(1); return; }
if (k == 'e' || k == 'E') { smb_level_editor(); smb_spawn_actors(); }
// Sliski lod (kafelek 14) daje bezwladnosc!
int on_ice = (smb_grid[(px + 16) / SMB_TILE][(py + 33) / SMB_TILE] == 14);
if (!on_ice) vx = 0;
if (k == 'a' || k == 'A' || k == 0x13) { vx = -7; facing = -1; }
if (k == 'd' || k == 'D' || k == 0x14) { vx = 7; facing = 1; }
if ((k == 'w' || k == 'W' || k == ' ' || k == 0x11) && on_ground) { vy = -17; on_ground = 0; }
// Strzal Ognistym Kwiatem [X] lub [F]
if ((k == 'x' || k == 'X' || k == 'f' || k == 'F') && power[cur_p] == 2 && fire_cd == 0)
{
for (int f = 0; f < SMB_MAX_FIRE; f++)
if (!smb_fire[f].active)
{ smb_fire[f] = (SmbFireball){1, px + (facing > 0 ? 28 : -8), py + 12, facing * 11, 2, 0}; fire_cd = 10; break; }
}
vy += 2; if (vy > 16) vy = 16;
int npx = px + vx;
int gx1 = (npx + 4) / SMB_TILE, gx2 = (npx + 27) / SMB_TILE;
int gy1 = (py + 4) / SMB_TILE, gy2 = (py + 28) / SMB_TILE;
if (!smb_is_solid(gx1, gy1, 0) && !smb_is_solid(gx2, gy1, 0) &&
!smb_is_solid(gx1, gy2, 0) && !smb_is_solid(gx2, gy2, 0)) px = npx;
int npy = py + vy;
on_ground = 0;
gx1 = (px + 5) / SMB_TILE; gx2 = (px + 26) / SMB_TILE;
if (vy > 0)
{
int foot_y = (npy + 31) / SMB_TILE;
if (smb_is_solid(gx1, foot_y, 1) || smb_is_solid(gx2, foot_y, 1))
{ py = foot_y * SMB_TILE - 32; vy = 0; on_ground = 1; }
else py = npy;
}
else if (vy < 0)
{
int head_y = (npy + 2) / SMB_TILE;
if (smb_is_solid(gx1, head_y, 0) || smb_is_solid(gx2, head_y, 0))
{
int hx = smb_is_solid(gx1, head_y, 0) ? gx1 : gx2;
if (smb_grid[hx][head_y] == 2 && power[cur_p] > 0) { smb_grid[hx][head_y] = 0; score[cur_p] += 50; }
else if (smb_grid[hx][head_y] == 3)
{
smb_grid[hx][head_y] = 4; coins[cur_p]++; score[cur_p] += 200;
int spawn_tp = (power[cur_p] == 0) ? 4 : 5; // Najpierw SuperGrzyb, potem OgnistyKwiat!
for (int i = 0; i < SMB_MAX_ACTORS; i++)
if (!smb_actors[i].active)
{ smb_actors[i] = (SmbActor){1, 1, hx * SMB_TILE, (head_y - 1) * SMB_TILE, 2, 0, spawn_tp, 1}; break; }
}
py = (head_y + 1) * SMB_TILE; vy = 0;
}
else py = npy;
}
if (portal_cd > 0) portal_cd--;
int cgx = (px + 16) / SMB_TILE, cgy = (py + 16) / SMB_TILE;
if (cgx >= 0 && cgx < SMB_W && cgy >= 0 && cgy < SMB_H)
{
unsigned char cur = smb_grid[cgx][cgy];
if (cur == 6) { smb_grid[cgx][cgy] = 0; coins[cur_p]++; score[cur_p] += 100; }
else if (cur == 7) { won = 1; score[cur_p] += 2000; }
else if (cur == 10) { dead = 1; }
else if (cur == 11) { vy = -25; on_ground = 0; }
else if (cur == 16) // Topor zawala most Bowsera!
{
for (int bx = 98; bx <= 112; bx++) smb_grid[bx][16] = 0;
for (int i = 0; i < SMB_MAX_ACTORS; i++) if (smb_actors[i].type == 7) smb_actors[i].alive = 0;
won = 1; score[cur_p] += 5000;
}
else if (cur == 13 && portal_cd == 0)
{
for (int sx = 1; sx < SMB_W; sx++)
{
int tx = (cgx + sx) % SMB_W, found = 0;
for (int ty = 0; ty < SMB_H; ty++)
if (smb_grid[tx][ty] == 13 && (tx != cgx || ty != cgy))
{ px = tx * SMB_TILE; py = ty * SMB_TILE; portal_cd = 25; found = 1; break; }
if (found) break;
}
}
}
if (py > (SMB_H - 1) * SMB_TILE) dead = 1;
for (volatile int d = 0; d < 1200000; d++);
}
if (won)
{
tex2d_rect(312, 300, 400, 110, 0x00006622);
draw_string(375, 330, "POZIOM UKONCZONY! DALEJ ->", 0x00FFFF00);
for (volatile int d = 0; d < 22000000; d++);
if (!custom_mode)
{
stage[cur_p]++;
if (stage[cur_p] > 4) { stage[cur_p] = 1; world[cur_p]++; if (world[cur_p] > 8) world[cur_p] = 1; }
}
else { sh_render_screen(1); return; }
}
if (dead)
{
lives[cur_p]--;
power[cur_p] = 0;
tex2d_rect(312, 300, 400, 110, 0x00880000);
if (two_players && (lives[0] > 0 || lives[1] > 0))
{
cur_p = !cur_p;
if (lives[cur_p] <= 0) cur_p = !cur_p;
draw_string(365, 335, cur_p == 0 ? "TERAZ TURA: MARIO!" : "TERAZ TURA: LUIGI!", 0x00FFFF00);
}
else draw_string(410, 335, lives[cur_p] > 0 ? "STRACILES ZYCIE!" : "GAME OVER!", 0x00FFFF00);
for (volatile int d = 0; d < 25000000; d++);
}
}
sh_render_screen(1);
}
#endif
