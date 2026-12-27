#ifndef TETRIS_ULTRA_H
#define TETRIS_ULTRA_H

void sh_draw_glyph(int x, int y, char c, unsigned int fg, unsigned int bg);
char sh_get_char(void);
void sh_render_screen(int force_full);

#define SH_KEY_UP    0x11
#define SH_KEY_DOWN  0x12
#define SH_KEY_LEFT  0x13
#define SH_KEY_RIGHT 0x14

static unsigned int tu_seed = 987654321;
static unsigned int tu_rand(void) { tu_seed = tu_seed * 1664525U + 1013904223U; return tu_seed; }

typedef struct {
    int board[16][24];
    int cur_type, cur_rot, cur_x, cur_y, has_bomb;
    int next_type, next_bomb;
    int hold_type, hold_bomb, hold_used;
    int score, lines, level, combo, alive, pending_garbage, drop_timer;
    int flash_timer;
    int bot_tx, bot_trot, bot_decided;
} TetrisPlayer;

static const unsigned char TU_SHAPES[7][4][16] = {
    { {0,0,0,0, 1,1,1,1, 0,0,0,0, 0,0,0,0}, {0,0,1,0, 0,0,1,0, 0,0,1,0, 0,0,1,0}, {0,0,0,0, 0,0,0,0, 1,1,1,1, 0,0,0,0}, {0,1,0,0, 0,1,0,0, 0,1,0,0, 0,1,0,0} },
    { {0,1,1,0, 0,1,1,0, 0,0,0,0, 0,0,0,0}, {0,1,1,0, 0,1,1,0, 0,0,0,0, 0,0,0,0}, {0,1,1,0, 0,1,1,0, 0,0,0,0, 0,0,0,0}, {0,1,1,0, 0,1,1,0, 0,0,0,0, 0,0,0,0} },
    { {0,1,0,0, 1,1,1,0, 0,0,0,0, 0,0,0,0}, {0,1,0,0, 0,1,1,0, 0,1,0,0, 0,0,0,0}, {0,0,0,0, 1,1,1,0, 0,1,0,0, 0,0,0,0}, {0,1,0,0, 1,1,0,0, 0,1,0,0, 0,0,0,0} },
    { {0,1,1,0, 1,1,0,0, 0,0,0,0, 0,0,0,0}, {0,1,0,0, 0,1,1,0, 0,0,1,0, 0,0,0,0}, {0,0,0,0, 0,1,1,0, 1,1,0,0, 0,0,0,0}, {1,0,0,0, 1,1,0,0, 0,1,0,0, 0,0,0,0} },
    { {1,1,0,0, 0,1,1,0, 0,0,0,0, 0,0,0,0}, {0,0,1,0, 0,1,1,0, 0,1,0,0, 0,0,0,0}, {0,0,0,0, 1,1,0,0, 0,1,1,0, 0,0,0,0}, {0,1,0,0, 1,1,0,0, 1,0,0,0, 0,0,0,0} },
    { {1,0,0,0, 1,1,1,0, 0,0,0,0, 0,0,0,0}, {0,1,1,0, 0,1,0,0, 0,1,0,0, 0,0,0,0}, {0,0,0,0, 1,1,1,0, 0,0,1,0, 0,0,0,0}, {0,1,0,0, 0,1,0,0, 1,1,0,0, 0,0,0,0} },
    { {0,0,1,0, 1,1,1,0, 0,0,0,0, 0,0,0,0}, {0,1,0,0, 0,1,0,0, 0,1,1,0, 0,0,0,0}, {0,0,0,0, 1,1,1,0, 1,0,0,0, 0,0,0,0}, {1,1,0,0, 0,1,0,0, 0,1,0,0, 0,0,0,0} }
};

static int tu_collide(TetrisPlayer* p, int bw, int bh, int nx, int ny, int nrot)
{
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            if (TU_SHAPES[p->cur_type][nrot][r * 4 + c])
            {
                int bx = nx + c, by = ny + r;
                if (bx < 0 || bx >= bw || by >= bh) return 1;
                if (by >= 0 && p->board[bx][by] != 0) return 1;
            }
    return 0;
}

static void tu_spawn(TetrisPlayer* p, int bw, int bh, int bombs_on)
{
    p->cur_type = p->next_type; p->has_bomb = p->next_bomb;
    p->next_type = (int)(tu_rand() % 7);
    p->next_bomb = (bombs_on && (tu_rand() % 4 == 0)) ? 1 : 0;
    p->cur_rot = 0; p->cur_x = (bw / 2) - 2; p->cur_y = 0;
    p->hold_used = 0; p->bot_decided = 0;
    if (tu_collide(p, bw, bh, p->cur_x, p->cur_y, p->cur_rot)) p->alive = 0;
}

static void tu_hold(TetrisPlayer* p, int bw, int bh, int bombs_on)
{
    if (p->hold_used || !p->alive) return;
    p->hold_used = 1;
    if (p->hold_type == -1)
    {
        p->hold_type = p->cur_type; p->hold_bomb = p->has_bomb;
        tu_spawn(p, bw, bh, bombs_on);
        p->hold_used = 1;
    }
    else
    {
        int tt = p->cur_type, tb = p->has_bomb;
        p->cur_type = p->hold_type; p->has_bomb = p->hold_bomb;
        p->hold_type = tt; p->hold_bomb = tb;
        p->cur_rot = 0; p->cur_x = (bw / 2) - 2; p->cur_y = 0;
    }
}

static void tu_lock(TetrisPlayer* p, TetrisPlayer* enemy, int bw, int bh, int start_lvl, int bombs_on)
{
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            if (TU_SHAPES[p->cur_type][p->cur_rot][r * 4 + c])
            {
                int bx = p->cur_x + c, by = p->cur_y + r;
                if (bx >= 0 && bx < bw && by >= 0 && by < bh)
                    p->board[bx][by] = p->has_bomb ? 9 : (p->cur_type + 1);
            }

    if (bombs_on)
    {
        for (int y = 0; y < bh - 1; y++)
            for (int x = 0; x < bw - 1; x++)
                if (p->board[x][y] && p->board[x+1][y] && p->board[x][y+1] && p->board[x+1][y+1] &&
                    (p->board[x][y]==9 || p->board[x+1][y]==9 || p->board[x][y+1]==9 || p->board[x+1][y+1]==9))
                {
                    p->score += 300; p->flash_timer = 4;
                    for (int dy = -1; dy <= 2; dy++)
                        for (int dx = -1; dx <= 2; dx++)
                            if (x+dx >= 0 && x+dx < bw && y+dy >= 0 && y+dy < bh) p->board[x+dx][y+dy] = 0;
                }
    }

    int cleared = 0;
    for (int y = 0; y < bh; y++)
    {
        int full = 1;
        for (int x = 0; x < bw; x++) if (p->board[x][y] == 0) { full = 0; break; }
        if (full)
        {
            cleared++;
            for (int yy = y; yy > 0; yy--) for (int x = 0; x < bw; x++) p->board[x][yy] = p->board[x][yy - 1];
            for (int x = 0; x < bw; x++) p->board[x][0] = 0;
        }
    }

    if (cleared > 0)
    {
        p->combo++;
        p->lines += cleared;
        p->score += (cleared * cleared * 100 + p->combo * 50) * p->level;
        p->level = start_lvl + (p->lines / 10); if (p->level > 20) p->level = 20;
        int attack = cleared + (p->combo > 1 ? 1 : 0);
        if (enemy && enemy->alive) enemy->pending_garbage += attack;
    }
    else p->combo = 0;

    while (p->pending_garbage > 0 && p->alive)
    {
        p->pending_garbage--;
        for (int x = 0; x < bw; x++) if (p->board[x][0] != 0) p->alive = 0;
        for (int y = 0; y < bh - 1; y++) for (int x = 0; x < bw; x++) p->board[x][y] = p->board[x][y + 1];
        int hole = (int)(tu_rand() % (unsigned int)bw);
        for (int x = 0; x < bw; x++) p->board[x][bh - 1] = (x == hole) ? 0 : 8;
    }
    tu_spawn(p, bw, bh, bombs_on);
}

static void tu_bot_ai(TetrisPlayer* bot, int bw, int bh, int skill)
{
    if (bot->bot_decided) return;
    bot->bot_decided = 1;
    if (skill == 1) { bot->bot_trot = (int)(tu_rand() % 4); bot->bot_tx = (int)(tu_rand() % (unsigned int)(bw - 2)); return; }

    int best = -999999, bx = bot->cur_x, br = 0;
    for (int rot = 0; rot < 4; rot++)
        for (int tx = -2; tx < bw; tx++)
        {
            if (tu_collide(bot, bw, bh, tx, 0, rot)) continue;
            int ty = 0; while (!tu_collide(bot, bw, bh, tx, ty + 1, rot)) ty++;
            int sim[16][24];
            for (int x = 0; x < bw; x++) for (int y = 0; y < bh; y++) sim[x][y] = bot->board[x][y];
            for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++)
                if (TU_SHAPES[bot->cur_type][rot][r*4+c] && tx+c>=0 && tx+c<bw && ty+r>=0 && ty+r<bh) sim[tx+c][ty+r] = 1;
            int lines = 0, holes = 0, hsum = 0;
            for (int y = 0; y < bh; y++) { int f = 1; for (int x = 0; x < bw; x++) if (!sim[x][y]) f = 0; if (f) lines++; }
            for (int x = 0; x < bw; x++) { int s = 0; for (int y = 0; y < bh; y++) { if (sim[x][y]) { if (!s) { hsum += bh - y; s = 1; } } else if (s) holes++; } }
            int ev = lines * 140 - hsum * 4 - (skill == 3 ? holes * 28 : holes * 6);
            if (ev > best) { best = ev; bx = tx; br = rot; }
        }
    bot->bot_tx = bx; bot->bot_trot = br;
}

static void tu_txt(int x, int y, const char* s, unsigned int fg, unsigned int bg) { for (int i = 0; s[i]; i++) sh_draw_glyph(x + i, y, s[i], fg, bg); }
static void tu_num(int x, int y, int val, unsigned int fg, unsigned int bg)
{
    char b[12]; int l = 0;
    if (val <= 0) b[l++] = '0'; else while (val > 0 && l < 11) { b[l++] = '0' + (val % 10); val /= 10; }
    for (int i = 0; i < l / 2; i++) { char t = b[i]; b[i] = b[l - 1 - i]; b[l - 1 - i] = t; }
    b[l] = 0; tu_txt(x, y, b, fg, bg);
}

static void tu_draw_board(TetrisPlayer* p, int ox, int oy, int bw, int bh, const unsigned int* pal, const char* title)
{
    unsigned int border_col = (p->flash_timer > 0) ? 0x00FFFF00 : 0x005588CC;
    if (p->flash_timer > 0) p->flash_timer--;

    tu_txt(ox, oy - 2, title, 0x00FFFF00, 0x000A0E1A);
    tu_txt(ox, oy - 1, "PKT:", 0x00AAAAAA, 0x000A0E1A); tu_num(ox + 5, oy - 1, p->score, 0x0000FF00, 0x000A0E1A);
    tu_txt(ox + 13, oy - 1, "LVL:", 0x00AAAAAA, 0x000A0E1A); tu_num(ox + 18, oy - 1, p->level, 0x0000FFFF, 0x000A0E1A);

    int gy = p->cur_y;
    while (p->alive && !tu_collide(p, bw, bh, p->cur_x, gy + 1, p->cur_rot)) gy++;

    for (int y = 0; y <= bh; y++) { sh_draw_glyph(ox - 1, oy + y, '|', border_col, 0x000A0E1A); sh_draw_glyph(ox + bw * 2, oy + y, '|', border_col, 0x000A0E1A); }
    for (int x = -1; x <= bw * 2; x++) sh_draw_glyph(ox + x, oy + bh, '=', border_col, 0x000A0E1A);

    for (int y = 0; y < bh; y++)
        for (int x = 0; x < bw; x++)
        {
            int cell = p->board[x][y], rx = x - p->cur_x, ry = y - p->cur_y, gry = y - gy, bomb = 0, ghost = 0;
            if (p->alive && rx >= 0 && rx < 4 && gry >= 0 && gry < 4 && TU_SHAPES[p->cur_type][p->cur_rot][gry * 4 + rx]) ghost = 1;
            if (p->alive && rx >= 0 && rx < 4 && ry >= 0 && ry < 4 && TU_SHAPES[p->cur_type][p->cur_rot][ry * 4 + rx])
            { cell = p->cur_type + 1; bomb = p->has_bomb; ghost = 0; }

            if (cell == 0 && !ghost) { sh_draw_glyph(ox + x*2, oy + y, '.', 0x00222838, 0x000D1220); sh_draw_glyph(ox + x*2 + 1, oy + y, ' ', 0x00222838, 0x000D1220); }
            else if (ghost) { sh_draw_glyph(ox + x*2, oy + y, ':', 0x006688AA, 0x00131B2E); sh_draw_glyph(ox + x*2 + 1, oy + y, ':', 0x006688AA, 0x00131B2E); }
else if (cell == 9 || bomb) { sh_draw_glyph(ox + x * 2, oy + y, '[', 0x00FFFF00, 0x00CC0000); sh_draw_glyph(ox + x * 2 + 1, oy + y, 'B', 0x00FFFF00, 0x00CC0000); }
else { unsigned int col = pal[cell % 9]; sh_draw_glyph(ox + x * 2, oy + y, '[', 0x00FFFFFF, col); sh_draw_glyph(ox + x * 2 + 1, oy + y, ']', 0x00FFFFFF, col); }
}
int nx = ox + bw * 2 + 3;
tu_txt(nx, oy, "NASTEPNY:", 0x00CCCCCC, 0x000A0E1A);
for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++)
{
int v = TU_SHAPES[p->next_type][0][r * 4 + c];
unsigned int col = p->next_bomb ? 0x00CC0000 : pal[(p->next_type + 1) % 9];
sh_draw_glyph(nx + c * 2, oy + 2 + r, v ? (p->next_bomb ? '(' : '[') : ' ', 0x00FFFF00, v ? col : 0x000A0E1A);
sh_draw_glyph(nx + c * 2 + 1, oy + 2 + r, v ? (p->next_bomb ? 'B' : ']') : ' ', 0x00FFFF00, v ? col : 0x000A0E1A);
}
tu_txt(nx, oy + 7, "SCHOWEK [C]:", 0x0000FFFF, 0x000A0E1A);
for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++)
{
int v = (p->hold_type != -1) ? TU_SHAPES[p->hold_type][0][r * 4 + c] : 0;
unsigned int col = p->hold_bomb ? 0x00CC0000 : pal[(p->hold_type + 1) % 9];
sh_draw_glyph(nx + c * 2, oy + 9 + r, v ? '[' : ' ', 0x00FFFFFF, v ? col : 0x000A0E1A);
sh_draw_glyph(nx + c * 2 + 1, oy + 9 + r, v ? ']' : ' ', 0x00FFFFFF, v ? col : 0x000A0E1A);
}
if (p->pending_garbage > 0) { tu_txt(nx, oy + 15, "ATAK! +", 0x00FF4444, 0x000A0E1A); tu_num(nx + 7, oy + 15, p->pending_garbage, 0x00FFFF00, 0x000A0E1A); }
if (p->combo > 1) { tu_txt(nx, oy + 17, "COMBO x", 0x0000FF00, 0x000A0E1A); tu_num(nx + 7, oy + 17, p->combo, 0x00FFFF00, 0x000A0E1A); }
if (!p->alive) tu_txt(ox + 2, oy + bh / 2, " GAME OVER! ", 0x00FFFFFF, 0x00AA0000);
}
void tetris_ultra_game(void)
{
int mode = 2, size_opt = 0, theme = 0, start_lvl = 1, bot_lvl = 2, bombs_on = 1, row = 0;
const unsigned int TH[4][9] = {
{0, 0x0000AAAA, 0x00AAAA00, 0x008800AA, 0x0000AA00, 0x00AA0000, 0x000000AA, 0x00CC6600, 0x00555555},
{0, 0x0000FF00, 0x0000CC00, 0x00009900, 0x0033FF33, 0x00007700, 0x0066FF66, 0x0000AA44, 0x00224422},
{0, 0x008BAC0F, 0x009BBC0F, 0x00306230, 0x000F380F, 0x00557711, 0x00446622, 0x0077990F, 0x00223311},
{0, 0x00FF2200, 0x00FF7700, 0x00FFCC00, 0x000088FF, 0x0000CCFF, 0x000044CC, 0x00FF0055, 0x00444455}
};
const char* m_str[3] = {"SOLO (Maraton + Ghost + Hold)", "2 PLAYER (WASD vs Strzalki)", "PLAYER vs BOT (AI)"};
const char* s_str[3] = {"Klasyczny (10x20)", "Szeroki (14x22)", "Waski Hardcore (8x20)"};
const char* t_str[4] = {"Klasyczny Neon", "Cyber Matrix", "Retro GameBoy", "Ogien i Lod"};
const char* b_str[3] = {"Latwy", "Sredni", "Trudny (Mistrz)"};
const char* lbl[7] = {"1. TRYB GRY:", "2. ROZMIAR:", "3. KOLORY:", "4. POZIOM START:", "5. POZIOM BOTA:", "6. BOMBY 2x2:", ">>> START [ENTER] <<<"};
while (1)
{
for (int x = 0; x != 128; x++) for (int y = 0; y != 96; y++) sh_draw_glyph(x, y, ' ', 0x00FFFFFF, 0x00080C18);
tu_txt(34, 15, "LOTOS TETRIS ULTRA v2 (Ghost + HardDrop + Hold + Bomby)", 0x00FFFF00, 0x00080C18);
for (int i = 0; i < 7; i++)
{
unsigned int bg = (i == row) ? 0x001E3A6E : 0x00080C18, fg = (i == row) ? 0x00FFFF00 : 0x00CCCCCC;
tu_txt(34, 21 + i * 3, lbl[i], fg, bg);
if (i == 0) tu_txt(54, 21 + i * 3, m_str[mode], 0x0000FF00, bg);
if (i == 1) tu_txt(54, 21 + i * 3, s_str[size_opt], 0x0000FFFF, bg);
if (i == 2) tu_txt(54, 21 + i * 3, t_str[theme], 0x00FF88FF, bg);
if (i == 3) tu_num(54, 21 + i * 3, start_lvl, 0x00FFAA00, bg);
if (i == 4) tu_txt(54, 21 + i * 3, b_str[bot_lvl - 1], 0x00FF5555, bg);
if (i == 5) tu_txt(54, 21 + i * 3, bombs_on ? "WLACZONE (Kwadrat 2x2 = WYBUCH)" : "WYLACZONE", 0x0000FF00, bg);
}
char k = 0; while ((k = sh_get_char()) == 0);
if (k == 27) { sh_render_screen(1); return; }
if (k == 'w' || k == 'W' || k == SH_KEY_UP) row = (row + 6) % 7;
if (k == 's' || k == 'S' || k == SH_KEY_DOWN) row = (row + 1) % 7;
if (k == 'a' || k == 'A' || k == SH_KEY_LEFT || k == 'd' || k == 'D' || k == SH_KEY_RIGHT || k == ' ')
{
int dir = (k == 'a' || k == 'A' || k == SH_KEY_LEFT) ? -1 : 1;
if (row == 0) mode = (mode + dir + 3) % 3;
if (row == 1) size_opt = (size_opt + dir + 3) % 3;
if (row == 2) theme = (theme + dir + 4) % 4;
if (row == 3) { start_lvl += dir; if (start_lvl < 1) start_lvl = 15; if (start_lvl > 15) start_lvl = 1; }
if (row == 4) { bot_lvl += dir; if (bot_lvl < 1) bot_lvl = 3; if (bot_lvl > 3) bot_lvl = 1; }
if (row == 5) bombs_on = !bombs_on;
}
if (k == 10 || k == 13 || (row == 6 && k == ' ')) break;
}
int bw = (size_opt == 0) ? 10 : (size_opt == 1) ? 14 : 8, bh = (size_opt == 1) ? 22 : 20;
TetrisPlayer p1 = {0}, p2 = {0};
p1.alive = 1; p1.level = start_lvl; p1.hold_type = -1; p1.next_type = (int)(tu_rand() % 7); tu_spawn(&p1, bw, bh, bombs_on);
if (mode > 0) { p2.alive = 1; p2.level = start_lvl; p2.hold_type = -1; p2.next_type = (int)(tu_rand() % 7); tu_spawn(&p2, bw, bh, bombs_on); }
for (int x = 0; x != 128; x++) for (int y = 0; y != 96; y++) sh_draw_glyph(x, y, ' ', 0x00FFFFFF, 0x000A0E1A);
tu_txt(4, 2, "TETRIS ULTRA v2 | [WASD] Ruch | [SPACJA] HardDrop | [C] Schowek | P2: [Strzalki] | [ESC] Koniec", 0x0000FFFF, 0x000A0E1A);
while (1)
{
if (mode == 0) tu_draw_board(&p1, 44, 24, bw, bh, TH[theme], "GRACZ 1 (SOLO)");
else { tu_draw_board(&p1, 10, 24, bw, bh, TH[theme], "GRACZ 1 (WASD)"); tu_draw_board(&p2, 68, 24, bw, bh, TH[theme], (mode == 1) ? "GRACZ 2 (STRZALKI)" : "BOT AI"); }
char k = sh_get_char();
if (k == 27) { sh_render_screen(1); return; }
if (p1.alive && k != 0)
{
if ((k == 'a' || k == 'A' || (mode == 0 && k == SH_KEY_LEFT)) && !tu_collide(&p1, bw, bh, p1.cur_x - 1, p1.cur_y, p1.cur_rot)) p1.cur_x--;
if ((k == 'd' || k == 'D' || (mode == 0 && k == SH_KEY_RIGHT)) && !tu_collide(&p1, bw, bh, p1.cur_x + 1, p1.cur_y, p1.cur_rot)) p1.cur_x++;
if (k == 'w' || k == 'W' || (mode == 0 && k == SH_KEY_UP)) { int nr = (p1.cur_rot + 1) % 4; if (!tu_collide(&p1, bw, bh, p1.cur_x, p1.cur_y, nr)) p1.cur_rot = nr; }
if (k == 's' || k == 'S' || (mode == 0 && k == SH_KEY_DOWN)) { if (!tu_collide(&p1, bw, bh, p1.cur_x, p1.cur_y + 1, p1.cur_rot)) p1.cur_y++; else tu_lock(&p1, (mode > 0) ? &p2 : 0, bw, bh, start_lvl, bombs_on); }
if (k == ' ') { while (!tu_collide(&p1, bw, bh, p1.cur_x, p1.cur_y + 1, p1.cur_rot)) { p1.cur_y++; p1.score += 2; } tu_lock(&p1, (mode > 0) ? &p2 : 0, bw, bh, start_lvl, bombs_on); }
if (k == 'c' || k == 'C') tu_hold(&p1, bw, bh, bombs_on);
}
if (mode == 1 && p2.alive && k != 0)
{
if (k == SH_KEY_LEFT && !tu_collide(&p2, bw, bh, p2.cur_x - 1, p2.cur_y, p2.cur_rot)) p2.cur_x--;
if (k == SH_KEY_RIGHT && !tu_collide(&p2, bw, bh, p2.cur_x + 1, p2.cur_y, p2.cur_rot)) p2.cur_x++;
if (k == SH_KEY_UP) { int nr = (p2.cur_rot + 1) % 4; if (!tu_collide(&p2, bw, bh, p2.cur_x, p2.cur_y, nr)) p2.cur_rot = nr; }
if (k == SH_KEY_DOWN) { if (!tu_collide(&p2, bw, bh, p2.cur_x, p2.cur_y + 1, p2.cur_rot)) p2.cur_y++; else tu_lock(&p2, &p1, bw, bh, start_lvl, bombs_on); }
}
else if (mode == 2 && p2.alive)
{
tu_bot_ai(&p2, bw, bh, bot_lvl);
if (p2.cur_rot != p2.bot_trot) { int nr = (p2.cur_rot + 1) % 4; if (!tu_collide(&p2, bw, bh, p2.cur_x, p2.cur_y, nr)) p2.cur_rot = nr; }
else if (p2.cur_x < p2.bot_tx && !tu_collide(&p2, bw, bh, p2.cur_x + 1, p2.cur_y, p2.cur_rot)) p2.cur_x++;
else if (p2.cur_x > p2.bot_tx && !tu_collide(&p2, bw, bh, p2.cur_x - 1, p2.cur_y, p2.cur_rot)) p2.cur_x--;
}
int sp1 = 24 - p1.level; if (sp1 < 3) sp1 = 3;
if (p1.alive && ++p1.drop_timer >= sp1) { p1.drop_timer = 0; if (!tu_collide(&p1, bw, bh, p1.cur_x, p1.cur_y + 1, p1.cur_rot)) p1.cur_y++; else tu_lock(&p1, (mode > 0) ? &p2 : 0, bw, bh, start_lvl, bombs_on); }
if (mode > 0 && p2.alive)
{
int sp2 = (mode == 2) ? (22 - bot_lvl * 5 - p2.level / 2) : (24 - p2.level); if (sp2 < 2) sp2 = 2;
if (++p2.drop_timer >= sp2) { p2.drop_timer = 0; if (!tu_collide(&p2, bw, bh, p2.cur_x, p2.cur_y + 1, p2.cur_rot)) p2.cur_y++; else tu_lock(&p2, &p1, bw, bh, start_lvl, bombs_on); }
}
for (volatile int d = 0; d < 180000; d++);
}
}
#endif
