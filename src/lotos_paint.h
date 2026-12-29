#ifndef LOTOS_PAINT_H
#define LOTOS_PAINT_H

#include "tex2d_engine.h"

#define PT_W 192
#define PT_H 144
#define PT_SCALE 4
#define PT_OX 224
#define PT_OY 84

static unsigned int pt_pal256[256];
static unsigned int pt_palette[16] = {
    0x00000000, 0x00FFFFFF, 0x00FF2222, 0x0000DD22,
    0x002266FF, 0x00FFFF00, 0x0000FFFF, 0x00FF00FF,
    0x00FF8800, 0x00884411, 0x00888888, 0x00CCCCCC,
    0x00880000, 0x00006600, 0x00002288, 0x00FFCC99
};

static unsigned int pt_canvas[PT_W][PT_H];
static int pt_inited = 0;

#define PT_MAX_UNDO 8
static unsigned int pt_undo_buf[PT_MAX_UNDO][PT_W][PT_H];
static int pt_undo_count = 0;

static unsigned int pt_clip[PT_W][PT_H];
static int pt_clip_w = 0, pt_clip_h = 0;

static int pt_cur_pat = 0;
static int pt_mirror_mode = 0;
static int pt_show_grid = 0;
static unsigned int pt_rng = 48271;

// ================= STABILNY STEROWNIK MYSZY PS/2 (TYLKO DLA PAINT I WOLF3D) =================
static int pt_mx = 512, pt_my = 384;
static int pt_mbtn = 0;
static int pt_mdx_accum = 0;
static unsigned char pt_mpkt[3];
static int pt_mpkt_idx = 0;

static inline void pt_outb(unsigned short port, unsigned char val)
{
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline unsigned char pt_inb(unsigned short port)
{
    unsigned char val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

static void pt_ps2_wait_write(void)
{
    for (int i = 0; i < 50000; i++) if (!(pt_inb(0x64) & 0x02)) return;
}

static void pt_ps2_wait_read(void)
{
    for (int i = 0; i < 50000; i++) if (pt_inb(0x64) & 0x01) return;
}

static void pt_ps2_flush(void)
{
    for (int i = 0; i < 64; i++)
    {
        if (!(pt_inb(0x64) & 0x01)) break;
        (void)pt_inb(0x60);
    }
}

static void pt_mouse_enable(void)
{
    pt_ps2_flush();
    pt_ps2_wait_write(); pt_outb(0x64, 0xA8);
    pt_ps2_wait_write(); pt_outb(0x64, 0x20);
    pt_ps2_wait_read();
    unsigned char status = pt_inb(0x60);
    status = (unsigned char)((status & ~0x22) | 0x01); // IRQ1 ON, IRQ12 OFF
    pt_ps2_wait_write(); pt_outb(0x64, 0x60);
    pt_ps2_wait_write(); pt_outb(0x60, status);

    // Ustawienie domyslne (0xF6)
    pt_ps2_wait_write(); pt_outb(0x64, 0xD4);
    pt_ps2_wait_write(); pt_outb(0x60, 0xF6);
    pt_ps2_wait_read(); (void)pt_inb(0x60);

    // Niska, precyzyjna czulosc (0xE8, 0x01 = 2 counts/mm) + skalowanie 1:1 (0xE6)
    pt_ps2_wait_write(); pt_outb(0x64, 0xD4);
    pt_ps2_wait_write(); pt_outb(0x60, 0xE8);
    pt_ps2_wait_read(); (void)pt_inb(0x60);
    pt_ps2_wait_write(); pt_outb(0x64, 0xD4);
    pt_ps2_wait_write(); pt_outb(0x60, 0x01);
    pt_ps2_wait_read(); (void)pt_inb(0x60);

    pt_ps2_wait_write(); pt_outb(0x64, 0xD4);
    pt_ps2_wait_write(); pt_outb(0x60, 0xE6);
    pt_ps2_wait_read(); (void)pt_inb(0x60);

    // Wlacz raportowanie myszy (0xF4) i wyczysc bufor
    pt_ps2_wait_write(); pt_outb(0x64, 0xD4);
    pt_ps2_wait_write(); pt_outb(0x60, 0xF4);
    pt_ps2_wait_read(); (void)pt_inb(0x60);

    pt_ps2_flush();
    pt_mpkt_idx = 0;
    pt_mbtn = 0;
    pt_mdx_accum = 0;
}

static void pt_mouse_disable(void)
{
    pt_ps2_wait_write(); pt_outb(0x64, 0xD4);
    pt_ps2_wait_write(); pt_outb(0x60, 0xF5); // Wylacz raportowanie myszy poza Paint/Wolf3D
    pt_ps2_wait_read(); (void)pt_inb(0x60);
    pt_ps2_flush();
    pt_mpkt_idx = 0;
    pt_mbtn = 0;
}

static int pt_mouse_poll(void)
{
    int changed = 0;
    for (int guard = 0; guard < 32; guard++)
    {
        unsigned char st = pt_inb(0x64);
        if (!(st & 0x01)) break;
        if (!(st & 0x20)) break; // Dane klawiatury zostawiamy dla sh_get_char()

        unsigned char b = pt_inb(0x60);
        if (b == 0xFA && pt_mpkt_idx == 0) continue; // Ignoruj opoznione ACK

        // Pierwszy bajt pakietu PS/2 musi miec bit 3 = 1 oraz bity przepelnienia (6,7) = 0
        if (pt_mpkt_idx == 0)
        {
            if ((b & 0xC8) != 0x08) continue;
        }
        pt_mpkt[pt_mpkt_idx++] = b;

        if (pt_mpkt_idx == 3)
        {
            pt_mpkt_idx = 0;
            int dx = (int)pt_mpkt[1] - ((pt_mpkt[0] & 0x10) ? 256 : 0);
            int dy = (int)pt_mpkt[2] - ((pt_mpkt[0] & 0x20) ? 256 : 0);

            // Odrzuc zdesynchronizowane skoki powyzej 45 jednostek
            if (dx < -45 || dx > 45 || dy < -45 || dy > 45) continue;

            pt_mdx_accum += dx;
            pt_mx += dx / 2;
            pt_my -= dy / 2;
            if (pt_mx < 0) pt_mx = 0;
            if (pt_mx > 1012) pt_mx = 1012;
            if (pt_my < 0) pt_my = 0;
            if (pt_my > 754) pt_my = 754;
            pt_mbtn = pt_mpkt[0] & 0x03; // Tylko LPM (bit 0) i PPM (bit 1)
            changed = 1;
        }
    }
    return changed;
}

// ================= SILNIK GRAFICZNY PAINT ULTRA =================
static void pt_init_pal256(void)
{
    for (int i = 0; i < 16; i++) pt_pal256[i] = pt_palette[i];
    for (int i = 0; i < 16; i++)
    {
        unsigned int g = (unsigned int)(i * 17);
        pt_pal256[16 + i] = (g << 16) | (g << 8) | g;
    }
    int idx = 32;
    const unsigned int steps[6] = {0, 51, 102, 153, 204, 255};
    for (int r = 0; r < 6; r++)
        for (int g = 0; g < 6; g++)
            for (int b = 0; b < 6; b++)
                pt_pal256[idx++] = (steps[r] << 16) | (steps[g] << 8) | steps[b];
    const unsigned int extra[8] = {
        0x00FF66AA, 0x0066FFAA, 0x00AA66FF, 0x00FFCC33,
        0x0033CCFF, 0x00CCFF33, 0x00FF4466, 0x0044FFCC
    };
    for (int i = 0; i < 8; i++) pt_pal256[248 + i] = extra[i];
}

static void pt_push_undo(void)
{
    if (pt_undo_count < PT_MAX_UNDO)
    {
        for (int x = 0; x < PT_W; x++)
            for (int y = 0; y < PT_H; y++)
                pt_undo_buf[pt_undo_count][x][y] = pt_canvas[x][y];
        pt_undo_count++;
    }
    else
    {
        for (int u = 0; u < PT_MAX_UNDO - 1; u++)
            for (int x = 0; x < PT_W; x++)
                for (int y = 0; y < PT_H; y++)
                    pt_undo_buf[u][x][y] = pt_undo_buf[u + 1][x][y];
        for (int x = 0; x < PT_W; x++)
            for (int y = 0; y < PT_H; y++)
                pt_undo_buf[PT_MAX_UNDO - 1][x][y] = pt_canvas[x][y];
    }
}

static int pt_pop_undo(void)
{
    if (pt_undo_count <= 0) return 0;
    pt_undo_count--;
    for (int x = 0; x < PT_W; x++)
        for (int y = 0; y < PT_H; y++)
            pt_canvas[x][y] = pt_undo_buf[pt_undo_count][x][y];
    return 1;
}

static void pt_clear_canvas(unsigned int rgb)
{
    for (int x = 0; x < PT_W; x++)
        for (int y = 0; y < PT_H; y++)
            pt_canvas[x][y] = rgb;
}

static void pt_draw_cell(int x, int y)
{
    if (x < 0 || x >= PT_W || y < 0 || y >= PT_H) return;
    int sx = PT_OX + x * PT_SCALE, sy = PT_OY + y * PT_SCALE;
    tex2d_rect(sx, sy, PT_SCALE, PT_SCALE, pt_canvas[x][y]);
    if (pt_show_grid) put_pixel(sx, sy, 0x00888888);
}

static int pt_pat_hit(int x, int y)
{
    if (pt_cur_pat == 0) return 1;
    if (pt_cur_pat == 1) return ((x + y) & 1) == 0;
    if (pt_cur_pat == 2) return (y & 1) == 0;
    if (pt_cur_pat == 3) return (x & 1) == 0;
    if (pt_cur_pat == 4) return ((x % 3) == 0 && (y % 3) == 0);
    if (pt_cur_pat == 5) return ((x + y) % 3) == 0;
    return 1;
}

static void pt_set_pixel_sym(int x, int y, unsigned int rgb, int ignore_pat)
{
    int xs[4] = {x, PT_W - 1 - x, x, PT_W - 1 - x};
    int ys[4] = {y, y, PT_H - 1 - y, PT_H - 1 - y};
    int cnt = (pt_mirror_mode == 0) ? 1 : (pt_mirror_mode == 1 ? 2 : 4);

    for (int i = 0; i < cnt; i++)
    {
        int nx = xs[i], ny = ys[i];
        if (nx >= 0 && nx < PT_W && ny >= 0 && ny < PT_H)
        {
            if (ignore_pat || rgb == 0x00FFFFFF || pt_pat_hit(nx, ny))
            {
                pt_canvas[nx][ny] = rgb;
                pt_draw_cell(nx, ny);
            }
        }
    }
}

static void pt_plot_brush(int cx, int cy, unsigned int rgb, int sz)
{
    int r = sz / 2;
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            pt_set_pixel_sym(cx + dx, cy + dy, rgb, 0);
}

static void pt_plot_spray(int cx, int cy, unsigned int rgb, int sz)
{
    int rad = sz * 2 + 2;
    for (int i = 0; i < 14; i++)
    {
        pt_rng = pt_rng * 1664525U + 1013904223U;
        int dx = (int)(pt_rng % (unsigned int)(rad * 2 + 1)) - rad;
        pt_rng = pt_rng * 1664525U + 1013904223U;
        int dy = (int)(pt_rng % (unsigned int)(rad * 2 + 1)) - rad;
        if (dx * dx + dy * dy <= rad * rad)
            pt_set_pixel_sym(cx + dx, cy + dy, rgb, 0);
    }
}

static void pt_draw_line(int x0, int y0, int x1, int y1, unsigned int rgb, int sz)
{
    int dx = x1 - x0; if (dx < 0) dx = -dx;
    int dy = y1 - y0; if (dy < 0) dy = -dy;
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;

    while (1)
    {
        pt_plot_brush(x0, y0, rgb, sz);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx)  { err += dx; y0 += sy; }
    }
}

static void pt_draw_rect_shape(int x0, int y0, int x1, int y1, unsigned int rgb, int filled)
{
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (filled || x == x0 || x == x1 || y == y0 || y == y1)
                pt_set_pixel_sym(x, y, (!filled || pt_pat_hit(x, y)) ? rgb : 0x00FFFFFF, 1);
}

static void pt_draw_circle_shape(int x0, int y0, int x1, int y1, unsigned int rgb)
{
    int rx = x1 - x0; if (rx < 0) rx = -rx;
    int ry = y1 - y0; if (ry < 0) ry = -ry;
    int r = (rx > ry) ? rx : ry;
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
        {
            int d2 = dx * dx + dy * dy;
            if (d2 >= (r - 1) * (r - 1) && d2 <= r * r + r)
                pt_set_pixel_sym(x0 + dx, y0 + dy, rgb, 1);
        }
}

static void pt_flood_fill(int sx, int sy, unsigned int new_rgb)
{
if (sx < 0 || sx >= PT_W || sy < 0 || sy >= PT_H) return;
unsigned int target = pt_canvas[sx][sy];
if (target == new_rgb && pt_cur_pat == 0) return;
static unsigned short qx[PT_W * PT_H];
static unsigned short qy[PT_W * PT_H];
int head = 0, tail = 0;
qx[tail] = (unsigned short)sx;
qy[tail] = (unsigned short)sy;
tail++;
pt_canvas[sx][sy] = new_rgb;
while (head < tail)
{
int x = qx[head], y = qy[head];
head++;
const int dxs[4] = {1, -1, 0, 0};
const int dys[4] = {0, 0, 1, -1};
for (int d = 0; d < 4; d++)
{
int nx = x + dxs[d], ny = y + dys[d];
if (nx >= 0 && nx < PT_W && ny >= 0 && ny < PT_H && pt_canvas[nx][ny] == target)
{
pt_canvas[nx][ny] = new_rgb;
qx[tail] = (unsigned short)nx;
qy[tail] = (unsigned short)ny;
tail++;
}
}
}
if (pt_cur_pat != 0)
for (int i = 0; i < tail; i++)
if (!pt_pat_hit(qx[i], qy[i]))
pt_canvas[qx[i]][qy[i]] = 0x00FFFFFF;
}
static int pt_save_file(const char* fname)
{
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
static unsigned char buf[PT_W * PT_H + 16];
buf[0] = 'L'; buf[1] = 'P'; buf[2] = 'I'; buf[3] = 'C';
buf[4] = PT_W; buf[5] = 0; buf[6] = PT_H; buf[7] = 0;
int p = 8;
for (int y = 0; y < PT_H; y++)
for (int x = 0; x < PT_W; x++)
{
unsigned int c = pt_canvas[x][y];
unsigned char best = 0;
int best_d = 10000000;
int cr = (int)((c >> 16) & 0xFF), cg = (int)((c >> 8) & 0xFF), cb = (int)(c & 0xFF);
for (int i = 0; i < 256; i++)
{
unsigned int pc = pt_pal256[i];
int dr = cr - (int)((pc >> 16) & 0xFF);
int dg = cg - (int)((pc >> 8) & 0xFF);
int db = cb - (int)(pc & 0xFF);
int d = dr * dr + dg * dg + db * db;
if (d < best_d) { best_d = d; best = (unsigned char)i; if (d == 0) break; }
}
buf[p++] = best;
}
return fat32_write_file(&global_vol, fname, buf, (unsigned int)p);
}
static int pt_load_file(const char* fname)
{
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
pt_init_pal256();
static unsigned char buf[PT_W * PT_H + 16];
unsigned int rsz = 0;
if (!fat32_read_file(&global_vol, fname, buf, sizeof(buf), &rsz)) return 0;
if (rsz < 8 + PT_W * PT_H || buf[0] != 'L' || buf[1] != 'P' || buf[2] != 'I' || buf[3] != 'C') return 0;
int p = 8;
for (int y = 0; y < PT_H; y++)
for (int x = 0; x < PT_W; x++)
pt_canvas[x][y] = pt_pal256[buf[p++]];
return 1;
}
static unsigned int pt_prompt_rgb_hex(unsigned int current_rgb)
{
tex2d_rect(312, 310, 400, 120, 0x00182848);
tex2d_rect(312, 310, 400, 28, 0x000055AA);
draw_string(330, 316, "WPISZ KOLOR RGB HEX (np. FF5500):", 0x00FFFF00);
draw_string(330, 396, "[ENTER] Zatwierdz   [ESC] Anuluj", 0x00CCCCCC);
char hex[8] = {0};
int len = 0;
while (1)
{
tex2d_rect(330, 350, 220, 30, 0x00081020);
draw_string(340, 357, hex, 0x0000FF00);
unsigned int preview = 0;
for (int i = 0; i < len; i++)
{
preview <<= 4;
char c = hex[i];
if (c >= '0' && c <= '9') preview |= (unsigned int)(c - '0');
else if (c >= 'a' && c <= 'f') preview |= (unsigned int)(c - 'a' + 10);
else if (c >= 'A' && c <= 'F') preview |= (unsigned int)(c - 'A' + 10);
}
tex2d_rect(580, 348, 100, 34, preview);
char k = 0; while ((k = sh_get_char()) == 0);
if (k == 27) return current_rgb;
if (k == 10 || k == 13) return (len > 0) ? preview : current_rgb;
if (k == 8 && len > 0) hex[--len] = 0;
else if (len < 6 && ((k >= '0' && k <= '9') || (k >= 'a' && k <= 'f') || (k >= 'A' && k <= 'F')))
{
if (k >= 'a' && k <= 'f') k -= 32;
hex[len++] = k;
hex[len] = 0;
}
}
}
// Caly czarny wskaznik myszy (strzalka)
static void pt_draw_mouse_pointer(int mx, int my)
{
tex2d_rect(mx, my, 2, 14, 0x00000000);
tex2d_rect(mx + 2, my + 2, 2, 10, 0x00000000);
tex2d_rect(mx + 4, my + 4, 2, 7, 0x00000000);
tex2d_rect(mx + 6, my + 6, 2, 4, 0x00000000);
tex2d_rect(mx + 8, my + 8, 2, 2, 0x00000000);
}
static void pt_erase_mouse_pointer(int mx, int my)
{
int gx0 = (mx - PT_OX) / PT_SCALE - 1;
int gy0 = (my - PT_OY) / PT_SCALE - 1;
int gx1 = (mx + 12 - PT_OX) / PT_SCALE + 1;
int gy1 = (my + 16 - PT_OY) / PT_SCALE + 1;
for (int y = gy0; y <= gy1; y++)
for (int x = gx0; x <= gx1; x++)
pt_draw_cell(x, y);
}
void lotos_paint_app(void)
{
pt_init_pal256();
pt_mouse_enable();
if (!pt_inited) { pt_clear_canvas(0x00FFFFFF); pt_inited = 1; }
int cx = PT_W / 2, cy = PT_H / 2;
pt_mx = PT_OX + cx * PT_SCALE;
pt_my = PT_OY + cy * PT_SCALE;
int tool = 0;
int brush_sz = 2;
int pal_idx = 2;
unsigned int active_rgb = pt_pal256[pal_idx];
int shape_active = 0, sx0 = 0, sy0 = 0;
int sel_has_box = 0, sel_x0 = 0, sel_y0 = 0, sel_x1 = 0, sel_y1 = 0;
int prev_lmb = 0;
const char* status = "MYSZ (LPM=Rysuj/Klikaj, PPM=Pobierz kolor) lub KLAWIATURA [WASD+SPACJA] | [U] Cofnij | [F2/F3] Zapis";
const char* tnames[9] = {
"[1] PEDZEL", "[2] LINIA", "[3] PROSTOKAT", "[4] RAMKA",
"[5] OKRAG", "[6] WIADRO", "[7] AEROGRAF", "[8] GUMKA", "[9] ZAZNACZ"
};
const char* pnames[6] = {"PELNY", "KRATKA", "PASKI POZ", "PASKI PION", "KROPKI", "UKOS"};
const char* mnames[3] = {"BRAK", "LUSTRO X", "KALEJD. 4X"};
tex2d_cls(0x00101624);
int dirty_ui = 1, dirty_full = 1;
while (1)
{
if (dirty_ui)
{
tex2d_rect(0, 0, 1024, 34, 0x00004488);
draw_string(12, 9, "LOTOS PAINT ULTRA (MYSZ + 256 RGB + UNDO + LUSTRO) | [F2] Zapisz | [F3] Otworz | [ESC] Wyjdz", 0x00FFFF00);
tex2d_rect(8, 40, 206, 690, 0x00182238);
draw_string(16, 46, "NARZEDZIA [1-9]:", 0x0000FFFF);
for (int i = 0; i < 9; i++)
{
int ty = 66 + i * 24;
if (i == tool) tex2d_rect(14, ty - 2, 194, 20, 0x00225599);
draw_string(20, ty, tnames[i], (i == tool) ? 0x00FFFF00 : 0x00FFFFFF);
}
tex2d_rect(14, 286, 194, 20, 0x0022304C);
draw_string(18, 288, "WZOR[T]:", 0x0000FFFF);
draw_string(92, 288, pnames[pt_cur_pat], 0x0000FF00);
tex2d_rect(14, 310, 194, 20, 0x0022304C);
draw_string(18, 312, "LUST[Y]:", 0x0000FFFF);
draw_string(92, 312, mnames[pt_mirror_mode], 0x00FFAA00);
tex2d_rect(14, 334, 94, 20, 0x0022304C);
char sb[6] = {'R', 'O', 'Z', ':', (char)('0' + brush_sz), 0};
draw_string(18, 336, sb, 0x00FFFFFF);
tex2d_rect(114, 334, 94, 20, 0x00334466);
draw_string(120, 336, "COFNIJ[U]", 0x00FFFF00);
tex2d_rect(14, 358, 118, 22, 0x0022304C);
draw_string(18, 361, "KOLOR [H=RGB]", 0x0000FFFF);
tex2d_rect(138, 358, 70, 22, active_rgb);
for (int i = 0; i < 256; i++)
{
int px = 14 + (i % 16) * 12;
int py = 386 + (i / 16) * 12;
tex2d_rect(px, py, 11, 11, pt_pal256[i]);
if (i == pal_idx)
{
tex2d_rect(px, py, 11, 2, 0x00FFFFFF);
tex2d_rect(px, py + 9, 11, 2, 0x00FFFFFF);
}
}
tex2d_rect(14, 586, 94, 20, 0x0022304C); draw_string(18, 588, "WYTNIJ[X]", 0x00FFFF00);
tex2d_rect(114, 586, 94, 20, 0x0022304C); draw_string(118, 588, "KOPIUJ[K]", 0x00FFFF00);
tex2d_rect(14, 610, 94, 20, 0x0022304C); draw_string(18, 612, "WKLEJ[G]", 0x0000FF00);
tex2d_rect(114, 610, 94, 20, 0x0022304C); draw_string(118, 612, "SIATKA[Q]", 0x00CCCCCC);
tex2d_rect(14, 636, 94, 22, 0x00005533); draw_string(18, 639, "ZAPIS[F2]", 0x00FFFFFF);
tex2d_rect(114, 636, 94, 22, 0x00004466); draw_string(118, 639, "OTW.[F3]", 0x00FFFFFF);
tex2d_rect(14, 664, 194, 22, 0x00551111); draw_string(36, 667, "WYCZYSC PLOTNO [N]", 0x00FFFFFF);
tex2d_rect(0, 736, 1024, 32, 0x00182438);
draw_string(14, 744, status, 0x0000FFFF);
pt_draw_mouse_pointer(pt_mx, pt_my);
dirty_ui = 0;
}
if (dirty_full)
{
tex2d_rect(PT_OX - 4, PT_OY - 4, PT_W * PT_SCALE + 8, PT_H * PT_SCALE + 8, 0x00445577);
for (int y = 0; y < PT_H; y++)
for (int x = 0; x < PT_W; x++)
pt_draw_cell(x, y);
if (sel_has_box)
{
int x0 = (sel_x0 < sel_x1 ? sel_x0 : sel_x1), x1 = (sel_x0 > sel_x1 ? sel_x0 : sel_x1);
int y0 = (sel_y0 < sel_y1 ? sel_y0 : sel_y1), y1 = (sel_y0 > sel_y1 ? sel_y0 : sel_y1);
int sx = PT_OX + x0 * PT_SCALE, sy = PT_OY + y0 * PT_SCALE;
int sw = (x1 - x0 + 1) * PT_SCALE, sh = (y1 - y0 + 1) * PT_SCALE;
tex2d_rect(sx, sy, sw, 2, 0x0000FFFF);
tex2d_rect(sx, sy + sh - 2, sw, 2, 0x0000FFFF);
tex2d_rect(sx, sy, 2, sh, 0x0000FFFF);
tex2d_rect(sx + sw - 2, sy, 2, sh, 0x0000FFFF);
}
pt_draw_mouse_pointer(pt_mx, pt_my);
dirty_full = 0;
}
int old_mx = pt_mx, old_my = pt_my;
if (pt_mouse_poll())
{
if (old_mx < PT_OX) dirty_ui = 1;
else pt_erase_mouse_pointer(old_mx, old_my);
int lmb = (pt_mbtn & 1);
int rmb = (pt_mbtn & 2);
if (lmb && !prev_lmb && pt_mx >= 8 && pt_mx <= 214)
{
if (pt_my >= 64 && pt_my < 66 + 9 * 24)
{
tool = (pt_my - 64) / 24;
if (tool > 8) tool = 8;
shape_active = 0; dirty_ui = 1;
}
else if (pt_my >= 286 && pt_my <= 306) { pt_cur_pat = (pt_cur_pat + 1) % 6; dirty_ui = 1; }
else if (pt_my >= 310 && pt_my <= 330) { pt_mirror_mode = (pt_mirror_mode + 1) % 3; dirty_ui = 1; }
else if (pt_my >= 334 && pt_my <= 354)
{
if (pt_mx < 110) brush_sz = (brush_sz == 1) ? 2 : (brush_sz == 2 ? 4 : (brush_sz == 4 ? 7 : 1));
else if (pt_pop_undo()) { status = "Cofnieto ostatnia operacje!"; dirty_full = 1; }
dirty_ui = 1;
}
else if (pt_my >= 358 && pt_my <= 380)
{
pt_mouse_disable();
active_rgb = pt_prompt_rgb_hex(active_rgb);
pt_mouse_enable();
tex2d_cls(0x00101624); dirty_ui = 1; dirty_full = 1;
}
else if (pt_my >= 386 && pt_my < 386 + 16 * 12 && pt_mx >= 14 && pt_mx < 14 + 16 * 12)
{
int col = (pt_mx - 14) / 12;
int row = (pt_my - 386) / 12;
pal_idx = row * 16 + col;
active_rgb = pt_pal256[pal_idx];
dirty_ui = 1;
}
else if (pt_my >= 586 && pt_my <= 606)
{
if (sel_has_box)
{
int x0 = (sel_x0 < sel_x1 ? sel_x0 : sel_x1), x1 = (sel_x0 > sel_x1 ? sel_x0 : sel_x1);
int y0 = (sel_y0 < sel_y1 ? sel_y0 : sel_y1), y1 = (sel_y0 > sel_y1 ? sel_y0 : sel_y1);
pt_clip_w = x1 - x0 + 1; pt_clip_h = y1 - y0 + 1;
int is_cut = (pt_mx < 110);
if (is_cut) pt_push_undo();
for (int y = 0; y < pt_clip_h; y++)
for (int x = 0; x < pt_clip_w; x++)
{
pt_clip[x][y] = pt_canvas[x0 + x][y0 + y];
if (is_cut) pt_canvas[x0 + x][y0 + y] = 0x00FFFFFF;
}
sel_has_box = 0; dirty_full = 1;
status = is_cut ? "Wycieto fragment! Kliknij [WKLEJ] lub [G]." : "Skopiowano fragment! Kliknij [WKLEJ] lub [G].";
}
dirty_ui = 1;
}
else if (pt_my >= 610 && pt_my <= 630)
{
if (pt_mx < 110 && pt_clip_w > 0)
{
pt_push_undo();
for (int y = 0; y < pt_clip_h; y++)
for (int x = 0; x < pt_clip_w; x++)
if (cx + x < PT_W && cy + y < PT_H) pt_canvas[cx + x][cy + y] = pt_clip[x][y];
dirty_full = 1;
}
else if (pt_mx >= 110) { pt_show_grid = !pt_show_grid; dirty_full = 1; }
dirty_ui = 1;
}
else if (pt_my >= 636 && pt_my <= 658)
{
pt_mouse_disable();
static char fn[16] = "OBRAZ.PIC";
if (pt_mx < 110)
{
if (fs_file_dialog(1, "ZAPISZ OBRAZ (.PIC)", fn))
status = pt_save_file(fn) ? "SUKCES! Zapisano obraz .PIC!" : "BLAD zapisu!";
}
else
{
if (fs_file_dialog(0, "WCZYTAJ OBRAZ (.PIC)", fn) && pt_load_file(fn))
status = "SUKCES! Wczytano obraz .PIC!";
}
pt_mouse_enable();
tex2d_cls(0x00101624); dirty_ui = 1; dirty_full = 1;
}
else if (pt_my >= 664 && pt_my <= 686)
{
pt_push_undo(); pt_clear_canvas(0x00FFFFFF); dirty_full = 1;
}
}
if (pt_mx >= PT_OX && pt_mx < PT_OX + PT_W * PT_SCALE &&
pt_my >= PT_OY && pt_my < PT_OY + PT_H * PT_SCALE)
{
cx = (pt_mx - PT_OX) / PT_SCALE;
cy = (pt_my - PT_OY) / PT_SCALE;
if (rmb)
{
active_rgb = pt_canvas[cx][cy];
status = "Kroplomierz: pobrano kolor z plotna!";
dirty_ui = 1;
}
else if (lmb)
{
if (!prev_lmb) pt_push_undo();
if (tool == 0) pt_plot_brush(cx, cy, active_rgb, brush_sz);
else if (tool == 6) pt_plot_spray(cx, cy, active_rgb, brush_sz);
else if (tool == 7) pt_plot_brush(cx, cy, 0x00FFFFFF, brush_sz + 2);
else if (tool == 5 && !prev_lmb) { pt_flood_fill(cx, cy, active_rgb); dirty_full = 1; }
else if (!prev_lmb)
{
if (!shape_active) { sx0 = cx; sy0 = cy; shape_active = 1; status = "Kliknij drugi punkt na plotnie!"; dirty_ui = 1; }
else
{
if (tool == 1) pt_draw_line(sx0, sy0, cx, cy, active_rgb, brush_sz);
else if (tool == 2) pt_draw_rect_shape(sx0, sy0, cx, cy, active_rgb, 1);
else if (tool == 3) pt_draw_rect_shape(sx0, sy0, cx, cy, active_rgb, 0);
else if (tool == 4) pt_draw_circle_shape(sx0, sy0, cx, cy, active_rgb);
else if (tool == 8) { sel_x0 = sx0; sel_y0 = sy0; sel_x1 = cx; sel_y1 = cy; sel_has_box = 1; dirty_full = 1; }
shape_active = 0; dirty_ui = 1;
}
}
}
}
prev_lmb = lmb;
pt_draw_mouse_pointer(pt_mx, pt_my);
}
char k = sh_get_char();
if (k == 0) continue;
if (k == 27) { pt_mouse_disable(); sh_render_screen(1); return; }
int step = (k >= 'A' && k <= 'Z') ? 8 : 2;
int kmoved = 0;
if (k == 'w' || k == 'W' || k == 0x11) { cy -= step; if (cy < 0) cy = 0; kmoved = 1; }
if (k == 's' || k == 'S' || k == 0x12) { cy += step; if (cy >= PT_H) cy = PT_H - 1; kmoved = 1; }
if (k == 'a' || k == 'A' || k == 0x13) { cx -= step; if (cx < 0) cx = 0; kmoved = 1; }
if (k == 'd' || k == 'D' || k == 0x14) { cx += step; if (cx >= PT_W) cx = PT_W - 1; kmoved = 1; }
if (kmoved)
{
pt_erase_mouse_pointer(pt_mx, pt_my);
pt_mx = PT_OX + cx * PT_SCALE;
pt_my = PT_OY + cy * PT_SCALE;
pt_draw_mouse_pointer(pt_mx, pt_my);
continue;
}
if (k >= '1' && k <= '9') { tool = k - '1'; shape_active = 0; dirty_ui = 1; }
if (k == 't' || k == 'T') { pt_cur_pat = (pt_cur_pat + 1) % 6; dirty_ui = 1; }
if (k == 'y' || k == 'Y') { pt_mirror_mode = (pt_mirror_mode + 1) % 3; dirty_ui = 1; }
if (k == 'q' || k == 'Q') { pt_show_grid = !pt_show_grid; dirty_full = 1; }
if (k == 'b' || k == 'B') { brush_sz = (brush_sz == 1) ? 2 : (brush_sz == 2 ? 4 : (brush_sz == 4 ? 7 : 1)); dirty_ui = 1; }
if (k == 'c' || k == 'C') { pal_idx = (pal_idx + 255) % 256; active_rgb = pt_pal256[pal_idx]; dirty_ui = 1; }
if (k == 'v' || k == 'V') { pal_idx = (pal_idx + 1) % 256; active_rgb = pt_pal256[pal_idx]; dirty_ui = 1; }
if (k == 'u' || k == 'U') { if (pt_pop_undo()) { status = "Cofnieto ostatnia operacje!"; dirty_full = 1; dirty_ui = 1; } }
if (k == 'h' || k == 'H') { pt_mouse_disable(); active_rgb = pt_prompt_rgb_hex(active_rgb); pt_mouse_enable(); tex2d_cls(0x00101624); dirty_ui = 1; dirty_full = 1; }
if (k == 'n' || k == 'N') { pt_push_undo(); pt_clear_canvas(0x00FFFFFF); sel_has_box = 0; dirty_full = 1; }
if ((k == 'k' || k == 'K' || k == 'x' || k == 'X') && sel_has_box)
{
int x0 = (sel_x0 < sel_x1 ? sel_x0 : sel_x1), x1 = (sel_x0 > sel_x1 ? sel_x0 : sel_x1);
int y0 = (sel_y0 < sel_y1 ? sel_y0 : sel_y1), y1 = (sel_y0 > sel_y1 ? sel_y0 : sel_y1);
pt_clip_w = x1 - x0 + 1; pt_clip_h = y1 - y0 + 1;
int is_cut = (k == 'x' || k == 'X');
if (is_cut) pt_push_undo();
for (int y = 0; y < pt_clip_h; y++)
for (int x = 0; x < pt_clip_w; x++)
{
pt_clip[x][y] = pt_canvas[x0 + x][y0 + y];
if (is_cut) pt_canvas[x0 + x][y0 + y] = 0x00FFFFFF;
}
sel_has_box = 0; dirty_full = 1; dirty_ui = 1;
}
if ((k == 'g' || k == 'G') && pt_clip_w > 0)
{
pt_push_undo();
for (int y = 0; y < pt_clip_h; y++)
for (int x = 0; x < pt_clip_w; x++)
if (cx + x < PT_W && cy + y < PT_H) pt_canvas[cx + x][cy + y] = pt_clip[x][y];
dirty_full = 1;
}
if (k == ' ')
{
pt_erase_mouse_pointer(pt_mx, pt_my);
pt_push_undo();
if (tool == 0) pt_plot_brush(cx, cy, active_rgb, brush_sz);
else if (tool == 6) pt_plot_spray(cx, cy, active_rgb, brush_sz);
else if (tool == 7) pt_plot_brush(cx, cy, 0x00FFFFFF, brush_sz + 2);
else if (tool == 5) { pt_flood_fill(cx, cy, active_rgb); dirty_full = 1; }
else
{
if (!shape_active) { sx0 = cx; sy0 = cy; shape_active = 1; status = "Przesun kursor na koniec figury i wcisnij SPACJE!"; dirty_ui = 1; }
else
{
if (tool == 1) pt_draw_line(sx0, sy0, cx, cy, active_rgb, brush_sz);
else if (tool == 2) pt_draw_rect_shape(sx0, sy0, cx, cy, active_rgb, 1);
else if (tool == 3) pt_draw_rect_shape(sx0, sy0, cx, cy, active_rgb, 0);
else if (tool == 4) pt_draw_circle_shape(sx0, sy0, cx, cy, active_rgb);
else if (tool == 8) { sel_x0 = sx0; sel_y0 = sy0; sel_x1 = cx; sel_y1 = cy; sel_has_box = 1; dirty_full = 1; }
shape_active = 0; dirty_ui = 1;
}
}
pt_draw_mouse_pointer(pt_mx, pt_my);
}
else if (k == 0x16)
{
pt_mouse_disable();
static char fn[16] = "OBRAZ.PIC";
if (fs_file_dialog(1, "ZAPISZ OBRAZ PAINT (.PIC)", fn))
status = pt_save_file(fn) ? "SUKCES! Zapisano obraz .PIC!" : "BLAD zapisu!";
pt_mouse_enable();
tex2d_cls(0x00101624); dirty_ui = 1; dirty_full = 1;
}
else if (k == 0x17)
{
pt_mouse_disable();
static char fn[16] = "";
if (fs_file_dialog(0, "WCZYTAJ OBRAZ PAINT (.PIC)", fn) && pt_load_file(fn))
status = "SUKCES! Wczytano obraz .PIC!";
pt_mouse_enable();
tex2d_cls(0x00101624); dirty_ui = 1; dirty_full = 1;
}
}
}
#endif
