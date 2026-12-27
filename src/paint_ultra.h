#ifndef PAINT_ULTRA_H
#define PAINT_ULTRA_H

#define SH_KEY_F2 0x16
#define SH_KEY_F3 0x17

void sh_draw_glyph(int x, int y, char c, unsigned int fg, unsigned int bg);
char sh_get_char(void);
void sh_render_screen(int force_full);

static unsigned int pu_canvas[96][72];
static unsigned int pu_undo_buf[96][72];
static unsigned int pu_pal256[256];
static unsigned int pu_fav16[16];
static int pu_init_done = 0;
static int pu_mirror_x = 0;
static unsigned int pu_rng = 1234567;

static void pu_save_undo(void)
{
    for (int x = 0; x < 96; x++) for (int y = 0; y < 72; y++) pu_undo_buf[x][y] = pu_canvas[x][y];
}

static void pu_init_palettes(void)
{
    if (pu_init_done) return;
    pu_init_done = 1;
    int idx = 0;
    for (int r = 0; r < 6; r++)
        for (int g = 0; g < 6; g++)
            for (int b = 0; b < 6; b++)
                pu_pal256[idx++] = ((unsigned int)(r * 51) << 16) | ((unsigned int)(g * 51) << 8) | (unsigned int)(b * 51);
    for (int i = 0; i < 40; i++)
    {
        unsigned int v = (unsigned int)((i * 255) / 39);
        pu_pal256[idx++] = (v << 16) | (v << 8) | v;
    }
    const unsigned int def_fav[16] = {
        0x00000000, 0x00FFFFFF, 0x00FF0000, 0x0000FF00, 0x000000FF, 0x00FFFF00, 0x0000FFFF, 0x00FF00FF,
        0x00FF8800, 0x00884400, 0x00888888, 0x00CCCCCC, 0x00FF88AA, 0x0088FF88, 0x008888FF, 0x00440088
    };
    for (int i = 0; i < 16; i++) pu_fav16[i] = def_fav[i];
    for (int x = 0; x < 96; x++) for (int y = 0; y < 72; y++) { pu_canvas[x][y] = 0x00FFFFFF; pu_undo_buf[x][y] = 0x00FFFFFF; }
}

static void pu_plot_single(int x, int y, unsigned int col, int pat)
{
    if (x < 0 || x >= 96 || y < 0 || y >= 72) return;
    if (pat == 1 && ((x + y) & 1)) return;
    if (pat == 2 && ((x + y) % 3 != 0)) return;
    if (pat == 3 && ((x & 1) || (y & 1))) return;
    if (pat == 4 && (x % 3 != 0) && (y % 3 != 0)) return;
    pu_canvas[x][y] = col;
    sh_draw_glyph(4 + x, 4 + y, ' ', 0x00FFFFFF, col);
}

static void pu_plot(int x, int y, unsigned int col, int pat)
{
    pu_plot_single(x, y, col, pat);
    if (pu_mirror_x) pu_plot_single(95 - x, y, col, pat);
}

static void pu_draw_line(int x0, int y0, int x1, int y1, unsigned int col, int pat)
{
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1), sx = (x0 < x1) ? 1 : -1;
    int dy = (y1 > y0) ? (y0 - y1) : (y1 - y0), sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    while (1)
    {
        pu_plot(x0, y0, col, pat);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void pu_draw_circle(int xc, int yc, int r, unsigned int col, int pat)
{
    int x = 0, y = r, d = 3 - 2 * r;
    while (y >= x)
    {
        pu_plot(xc + x, yc + y, col, pat); pu_plot(xc - x, yc + y, col, pat);
        pu_plot(xc + x, yc - y, col, pat); pu_plot(xc - x, yc - y, col, pat);
        pu_plot(xc + y, yc + x, col, pat); pu_plot(xc - y, yc + x, col, pat);
        pu_plot(xc + y, yc - x, col, pat); pu_plot(xc - y, yc - x, col, pat);
        x++;
        if (d > 0) { y--; d = d + 4 * (x - y) + 10; }
        else d = d + 4 * x + 6;
    }
}

static void pu_draw_triangle(int x0, int y0, int x1, int y1, int x2, int y2, unsigned int col, int pat)
{
    pu_draw_line(x0, y0, x1, y1, col, pat);
    pu_draw_line(x1, y1, x2, y2, col, pat);
    pu_draw_line(x2, y2, x0, y0, col, pat);
    int miny = y0 < y1 ? y0 : y1; if (y2 < miny) miny = y2;
    int maxy = y0 > y1 ? y0 : y1; if (y2 > maxy) maxy = y2;
    for (int y = miny; y <= maxy; y++)
    {
        int xl = 999, xr = -999;
        int vx[3] = {x0, x1, x2}, vy[3] = {y0, y1, y2};
        for (int i = 0; i < 3; i++)
        {
            int j = (i + 1) % 3;
            if ((vy[i] <= y && vy[j] > y) || (vy[j] <= y && vy[i] > y))
            {
                int ix = vx[i] + (y - vy[i]) * (vx[j] - vx[i]) / (vy[j] - vy[i]);
                if (ix < xl) xl = ix; if (ix > xr) xr = ix;
            }
        }
        for (int x = xl; x <= xr; x++) pu_plot(x, y, col, pat);
    }
}

static void pu_flood_fill(int sx, int sy, unsigned int new_col, int pat)
{
    unsigned int target = pu_canvas[sx][sy];
    if (target == new_col && pat == 0) return;
    static unsigned short qx[7000], qy[7000];
    static unsigned char vis[96][72];
    for (int x = 0; x < 96; x++) for (int y = 0; y < 72; y++) vis[x][y] = 0;

    int head = 0, tail = 0;
    qx[tail] = (unsigned short)sx; qy[tail] = (unsigned short)sy; tail++;
    vis[sx][sy] = 1;

    while (head < tail)
    {
        int cx = qx[head], cy = qy[head]; head++;
        pu_plot_single(cx, cy, new_col, pat);
        const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        for (int d = 0; d < 4; d++)
        {
            int nx = cx + dx[d], ny = cy + dy[d];
            if (nx >= 0 && nx < 96 && ny >= 0 && ny < 72 && !vis[nx][ny] && pu_canvas[nx][ny] == target)
            {
                vis[nx][ny] = 1;
                if (tail < 7000) { qx[tail] = (unsigned short)nx; qy[tail] = (unsigned short)ny; tail++; }
            }
        }
    }
}

static void pu_txt(int x, int y, const char* s, unsigned int fg, unsigned int bg) { for (int i = 0; s[i]; i++) sh_draw_glyph(x + i, y, s[i], fg, bg); }

static void pu_hex_str(unsigned int col, char out[11])
{
    const char* h = "0123456789ABCDEF";
    out[0] = '0'; out[1] = 'x';
    for (int i = 0; i < 8; i++) out[2 + i] = h[(col >> ((7 - i) * 4)) & 0xF];
    out[10] = 0;
}

static unsigned int pu_pick_256_dialog(unsigned int cur_col)
{
    int sel = 0;
    for (int i = 0; i < 256; i++) if (pu_pal256[i] == cur_col) { sel = i; break; }
    while (1)
    {
        for (int x = 28; x < 98; x++) for (int y = 14; y < 56; y++) sh_draw_glyph(x, y, ' ', 0x00FFFFFF, 0x00101828);
        pu_txt(30, 15, "PALETA 256 KOLOROW | [WASD] Wybor | [ENTER] Zatwierdz | [ESC] Anuluj", 0x00FFFF00, 0x00101828);
        for (int i = 0; i < 256; i++)
        {
            int gx = 32 + (i % 16) * 4, gy = 18 + (i / 16) * 2;
            for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 4; dx++)
                sh_draw_glyph(gx + dx, gy + dy, (i == sel) ? '#' : ' ', 0x00FFFF00, pu_pal256[i]);
        }
        char hbuf[11]; pu_hex_str(pu_pal256[sel], hbuf);
        pu_txt(32, 52, "KOD HEX: ", 0x00CCCCCC, 0x00101828); pu_txt(42, 52, hbuf, 0x0000FF00, 0x00101828);

        char k = 0; while ((k = sh_get_char()) == 0);
        if (k == 27) return cur_col;
        if (k == 10 || k == 13 || k == ' ') return pu_pal256[sel];
        if ((k == 'a' || k == 'A' || k == SH_KEY_LEFT) && sel % 16 > 0) sel--;
        if ((k == 'd' || k == 'D' || k == SH_KEY_RIGHT) && sel % 16 < 15) sel++;
        if ((k == 'w' || k == 'W' || k == SH_KEY_UP) && sel >= 16) sel -= 16;
        if ((k == 's' || k == 'S' || k == SH_KEY_DOWN) && sel < 240) sel += 16;
    }
}

static unsigned int pu_input_hex_dialog(unsigned int cur_col)
{
    char buf[12] = "0x00"; int len = 4;
    while (1)
    {
        for (int x = 32; x < 94; x++) for (int y = 30; y < 40; y++) sh_draw_glyph(x, y, ' ', 0x00FFFFFF, 0x00182848);
        pu_txt(34, 31, "WPISZ KOLOR FORMULA HEX (0x00RRGGBB):", 0x00FFFF00, 0x00182848);
        pu_txt(34, 34, buf, 0x0000FF00, 0x00000000);
        sh_draw_glyph(34 + len, 34, '_', 0x00FFFFFF, 0x00000000);
        pu_txt(34, 37, "[ENTER] Zatwierdz  |  [BACKSPACE] Usun  |  [ESC] Anuluj", 0x00CCCCCC, 0x00182848);

        char k = 0; while ((k = sh_get_char()) == 0);
        if (k == 27) return cur_col;
        if (k == 8 && len > 2) buf[--len] = 0;
        else if ((k == 10 || k == 13) && len == 10)
        {
            unsigned int val = 0;
            for (int i = 2; i < 10; i++)
            {
                char c = buf[i];
                unsigned int d = (c >= '0' && c <= '9') ? (unsigned int)(c - '0') :
                                 (c >= 'a' && c <= 'f') ? (unsigned int)(c - 'a' + 10) :
                                 (c >= 'A' && c <= 'F') ? (unsigned int)(c - 'A' + 10) : 0;
                val = (val << 4) | d;
            }
            return val & 0x00FFFFFF;
        }
        else if (len < 10 && ((k >= '0' && k <= '9') || (k >= 'a' && k <= 'f') || (k >= 'A' && k <= 'F')))
        {
            if (k >= 'a' && k <= 'f') k -= 32;
            buf[len++] = k; buf[len] = 0;
        }
    }
}

void lotos_paint_ultra(void)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    pu_init_palettes();
    int cx = 48, cy = 36, ox = 48, oy = 36;
    int fav_idx = 0, bsize = 1, tool = 0, pat = 0; // 0=Pedzel, 1=Linia, 2=Prostokat, 3=Trojkat, 4=Okrag, 5=Spray, 6=Wypelnij
    int pts_x[3], pts_y[3], pt_cnt = 0;
    unsigned int cur_col = pu_fav16[0];
    int full_redraw = 1, ui_redraw = 1;

    const char* hdr = "PAINT ULTRA v2 | [WASD] Kursor | [SPACJA] Rysuj | [T] Narzedzie | [P] Wzor | [Z] Cofnij | [Y] Lustro | [F2/F3] BMP";

    while (1)
    {
        if (full_redraw)
        {
            for (int x = 0; x != 128; x++) for (int y = 0; y != 96; y++) sh_draw_glyph(x, y, ' ', 0x00FFFFFF, 0x00181C28);
            pu_txt(1, 0, hdr, 0x00FFFF00, 0x00003366);
            for (int y = 0; y < 72; y++) for (int x = 0; x < 96; x++) sh_draw_glyph(4 + x, 4 + y, ' ', 0x00FFFFFF, pu_canvas[x][y]);
            pu_txt(103, 4, "16 ULUBIONYCH [Q/E]:", 0x00FFFFFF, 0x00181C28);
            pu_txt(103, 44, "[K] Paleta 256 barw", 0x0000FFFF, 0x00181C28);
            pu_txt(103, 46, "[H] Wpisz 0x00RRGGBB", 0x0000FF00, 0x00181C28);
pu_txt(103, 48, "[M] Zapisz ulubiony", 0x00FFFF00, 0x00181C28);
pu_txt(103, 50, "[I] Pipeta | [Z] Cofnij", 0x00FF88FF, 0x00181C28);
pu_txt(103, 52, "[C] Wyczysc plotno", 0x00FF5555, 0x00181C28);
pu_txt(103, 54, "[F2] Zapisz [F3] Otworz", 0x00CCCCCC, 0x00181C28);
full_redraw = 0; ui_redraw = 1;
}
if (ui_redraw)
{
for (int c = 0; c < 16; c++)
{
int px = 103 + (c % 4) * 6, py = 6 + (c / 4) * 4;
for (int dy = 0; dy < 3; dy++) for (int dx = 0; dx < 5; dx++)
sh_draw_glyph(px + dx, py + dy, (c == fav_idx && pu_fav16[c] == cur_col) ? '#' : ' ', 0x00FFFF00, pu_fav16[c]);
}
pu_txt(103, 23, "AKTYWNY KOLOR:", 0x00CCCCCC, 0x00181C28);
for (int dy = 0; dy < 3; dy++) for (int dx = 0; dx < 22; dx++)
sh_draw_glyph(103 + dx, 25 + dy, ' ', 0x00FFFFFF, cur_col);
char hbuf[11]; pu_hex_str(cur_col, hbuf);
pu_txt(103, 29, hbuf, 0x0000FF00, 0x00181C28);
const char* t_names[7] = {"NARZ[T]: PEDZEL    ", "NARZ[T]: LINIA     ", "NARZ[T]: PROSTOKAT ", "NARZ[T]: TROJKAT   ", "NARZ[T]: OKRAG     ", "NARZ[T]: SPRAY     ", "NARZ[T]: WYPELNIJ  "};
const char* p_names[5] = {"WZOR[P]: PELNY     ", "WZOR[P]: SZACHOWN. ", "WZOR[P]: PASKI     ", "WZOR[P]: KROPKI    ", "WZOR[P]: KRATKA    "};
pu_txt(103, 33, t_names[tool], 0x0000FFFF, 0x00181C28);
pu_txt(103, 36, p_names[pat],  0x00FFAA00, 0x00181C28);
pu_txt(103, 39, "ROZM[B]: ", 0x00CCCCCC, 0x00181C28); sh_draw_glyph(112, 39, '0' + bsize, 0x0000FF00, 0x00181C28);
pu_txt(115, 39, pu_mirror_x ? "LUSTRO:ON" : "LUSTRO:--", pu_mirror_x ? 0x0000FF00 : 0x00777777, 0x00181C28);
ui_redraw = 0;
}
sh_draw_glyph(4 + ox, 4 + oy, ' ', 0x00FFFFFF, pu_canvas[ox][oy]);
for (int i = 0; i < pt_cnt; i++) sh_draw_glyph(4 + pts_x[i], 4 + pts_y[i], 'X', 0x00FF0000, pu_canvas[pts_x[i]][pts_y[i]]);
unsigned int cbg = pu_canvas[cx][cy];
sh_draw_glyph(4 + cx, 4 + cy, '+', (cbg == 0) ? 0x00FFFFFF : 0x00000000, cbg);
ox = cx; oy = cy;
char k = 0; while ((k = sh_get_char()) == 0);
if (k == 27) { sh_render_screen(1); return; }
if ((k == 'w' || k == 'W' || k == SH_KEY_UP) && cy > 0) cy--;
if ((k == 's' || k == 'S' || k == SH_KEY_DOWN) && cy < 71) cy++;
if ((k == 'a' || k == 'A' || k == SH_KEY_LEFT) && cx > 0) cx--;
if ((k == 'd' || k == 'D' || k == SH_KEY_RIGHT) && cx < 95) cx++;
if (k == 'q' || k == 'Q') { fav_idx = (fav_idx + 15) % 16; cur_col = pu_fav16[fav_idx]; ui_redraw = 1; }
if (k == 'e' || k == 'E') { fav_idx = (fav_idx + 1) % 16; cur_col = pu_fav16[fav_idx]; ui_redraw = 1; }
if (k == 'b' || k == 'B') { bsize = (bsize % 3) + 1; ui_redraw = 1; }
if (k == 't' || k == 'T') { tool = (tool + 1) % 7; pt_cnt = 0; ui_redraw = 1; }
if (k == 'p' || k == 'P') { pat = (pat + 1) % 5; ui_redraw = 1; }
if (k == 'y' || k == 'Y') { pu_mirror_x = !pu_mirror_x; ui_redraw = 1; }
if (k == 'm' || k == 'M') { pu_fav16[fav_idx] = cur_col; ui_redraw = 1; }
if (k == 'i' || k == 'I') { cur_col = pu_canvas[cx][cy]; ui_redraw = 1; }
if (k == 'z' || k == 'Z') { for (int x = 0; x < 96; x++) for (int y = 0; y < 72; y++) pu_canvas[x][y] = pu_undo_buf[x][y]; full_redraw = 1; }
if (k == 'k' || k == 'K') { cur_col = pu_pick_256_dialog(cur_col); full_redraw = 1; }
if (k == 'h' || k == 'H') { cur_col = pu_input_hex_dialog(cur_col); full_redraw = 1; }
if (k == 'c'
|| k == 'C') { pu_save_undo(); for (int x = 0; x < 96; x++) for (int y = 0; y < 72; y++) pu_canvas[x][y] = 0x00FFFFFF; full_redraw = 1; }
if (k == ' ')
{
pu_save_undo();
if (tool == 0) { for (int dy = 0; dy < bsize; dy++) for (int dx = 0; dx < bsize; dx++) pu_plot(cx + dx, cy + dy, cur_col, pat); }
else if (tool == 1)
{
if (pt_cnt == 0) { pts_x[0] = cx; pts_y[0] = cy; pt_cnt = 1; }
else { pu_draw_line(pts_x[0], pts_y[0], cx, cy, cur_col, pat); pt_cnt = 0; }
}
else if (tool == 2)
{
if (pt_cnt == 0) { pts_x[0] = cx; pts_y[0] = cy; pt_cnt = 1; }
else
{
int x1 = pts_x[0] < cx ? pts_x[0] : cx, x2 = pts_x[0] > cx ? pts_x[0] : cx;
int y1 = pts_y[0] < cy ? pts_y[0] : cy, y2 = pts_y[0] > cy ? pts_y[0] : cy;
for (int y = y1; y <= y2; y++) for (int x = x1; x <= x2; x++) pu_plot(x, y, cur_col, pat);
pt_cnt = 0;
}
}
else if (tool == 3)
{
pts_x[pt_cnt] = cx; pts_y[pt_cnt] = cy; pt_cnt++;
if (pt_cnt == 3) { pu_draw_triangle(pts_x[0], pts_y[0], pts_x[1], pts_y[1], pts_x[2], pts_y[2], cur_col, pat); pt_cnt = 0; }
}
else if (tool == 4)
{
if (pt_cnt == 0) { pts_x[0] = cx; pts_y[0] = cy; pt_cnt = 1; }
else
{
int dx = cx - pts_x[0], dy = cy - pts_y[0], r = 1;
while (r * r < dx * dx + dy * dy) r++;
pu_draw_circle(pts_x[0], pts_y[0], r, cur_col, pat);
pt_cnt = 0;
}
}
else if (tool == 5)
{
for (int s = 0; s < 14; s++)
{
pu_rng = pu_rng * 1664525U + 1013904223U;
int sx = (int)((pu_rng >> 16) % 7) - 3;
pu_rng = pu_rng * 1664525U + 1013904223U;
int sy = (int)((pu_rng >> 16) % 7) - 3;
if (sx * sx + sy * sy <= 9) pu_plot(cx + sx, cy + sy, cur_col, pat);
}
}
else if (tool == 6) { pu_flood_fill(cx, cy, cur_col, pat); }
}
else if (k == SH_KEY_F2)
{
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
static char bname[16] = "OBRAZ.BMP";
if (fs_file_dialog(1, "ZAPISZ 24-BIT BMP", bname))
{
static unsigned char bbuf[22000];
int row_stride = ((96 * 3 + 3) / 4) * 4;
unsigned int fsz = 54 + (unsigned int)(row_stride * 72);
for (int i = 0; i < 22000; i++) bbuf[i] = 0;
bbuf[0] = 'B'; bbuf[1] = 'M';
bbuf[2] = fsz & 0xFF; bbuf[3] = (fsz >> 8) & 0xFF; bbuf[4] = (fsz >> 16) & 0xFF; bbuf[5] = (fsz >> 24) & 0xFF;
bbuf[10] = 54; bbuf[14] = 40; bbuf[18] = 96; bbuf[22] = 72; bbuf[26] = 1; bbuf[28] = 24;
for (int y = 0; y < 72; y++)
{
unsigned int row_pos = 54 + (unsigned int)((71 - y) * row_stride);
for (int x = 0; x < 96; x++)
{
unsigned int px = pu_canvas[x][y];
bbuf[row_pos + x * 3 + 0] = px & 0xFF;
bbuf[row_pos + x * 3 + 1] = (px >> 8) & 0xFF;
bbuf[row_pos + x * 3 + 2] = (px >> 16) & 0xFF;
}
}
fat32_write_file(&global_vol, bname, bbuf, fsz);
}
full_redraw = 1;
}
else if (k == SH_KEY_F3)
{
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
static char bname[16] = "";
if (fs_file_dialog(0, "OTWORZ BMP", bname))
{
static unsigned char bbuf[22000]; unsigned int rsz = 0;
for (int i = 0; i < 22000; i++) bbuf[i] = 0;
if (fat32_read_file(&global_vol, bname, bbuf, 22000, &rsz) && rsz >= 54 && bbuf[0] == 'B' && bbuf[1] == 'M')
{
pu_save_undo();
unsigned int off = (unsigned int)bbuf[10] | ((unsigned int)bbuf[11] << 8) | ((unsigned int)bbuf[12] << 16);
int w = (int)((unsigned int)bbuf[18] | ((unsigned int)bbuf[19] << 8));
int h = (int)((unsigned int)bbuf[22] | ((unsigned int)bbuf[23] << 8));
int bpp = (int)((unsigned int)bbuf[28] | ((unsigned int)bbuf[29] << 8));
if (w > 0 && h > 0 && bpp == 24)
{
int row_stride = ((w * 3 + 3) / 4) * 4;
for (int y = 0; y < h && y < 72; y++)
{
unsigned int row_pos = off + (unsigned int)((h - 1 - y) * row_stride);
for (int x = 0; x < w && x < 96; x++)
if (row_pos + (unsigned int)x * 3 + 2 < rsz)
pu_canvas[x][y] = ((unsigned int)bbuf[row_pos + x * 3 + 2] << 16) | ((unsigned int)bbuf[row_pos + x * 3 + 1] << 8) | (unsigned int)bbuf[row_pos + x * 3 + 0];
}
}
}
}
full_redraw = 1;
}
}
}
#endif
