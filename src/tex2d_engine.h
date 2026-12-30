#ifndef TEX2D_ENGINE_H
#define TEX2D_ENGINE_H

#include "disk.h"

void put_pixel(int x, int y, unsigned int color);
void fast_fill_rect(int x, int y, int w, int h, unsigned int color);
void draw_string(int x, int y, const char* str, unsigned int color);
char sh_get_char(void);
void sh_render_screen(int force_full);
int rand_range(int min, int max);

#define TEX_MAX_SLOTS 64
#define TEX_MAX_DIM   64
#define TEX_TRANS     0x00FF00FF

typedef struct {
    int w;
    int h;
    unsigned int pixels[TEX_MAX_DIM][TEX_MAX_DIM];
} CustomTexture;

static CustomTexture tex_slots[TEX_MAX_SLOTS];
static int tex_bank_ready = 0;

void tex2d_new_texture(int id, int w, int h)
{
    if (id < 0 || id >= TEX_MAX_SLOTS) return;
    if (w < 1) w = 1; if (w > TEX_MAX_DIM) w = TEX_MAX_DIM;
    if (h < 1) h = 1; if (h > TEX_MAX_DIM) h = TEX_MAX_DIM;
    tex_slots[id].w = w;
    tex_slots[id].h = h;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            tex_slots[id].pixels[x][y] = TEX_TRANS;
}

void tex2d_set_texel(int id, int tx, int ty, unsigned int color)
{
    if (id < 0 || id >= TEX_MAX_SLOTS) return;
    if (tx < 0 || tx >= tex_slots[id].w || ty < 0 || ty >= tex_slots[id].h) return;
    tex_slots[id].pixels[tx][ty] = color;
}

// Wczytuje plik .BMP z dysku FAT32 bezposrednio jako customowa teksture (do 64x64 px)!
int tex2d_load_bmp_texture(int id, const char* filename)
{
    if (id < 0 || id >= TEX_MAX_SLOTS || !global_vol.mounted) return 0;
    static unsigned char bbuf[22000];
    unsigned int rsz = 0;
    if (!fat32_read_file(&global_vol, filename, bbuf, 22000, &rsz)) return 0;
    if (rsz < 54 || bbuf[0] != 'B' || bbuf[1] != 'M') return 0;

    unsigned int off = (unsigned int)bbuf[10] | ((unsigned int)bbuf[11] << 8) | ((unsigned int)bbuf[12] << 16);
    int w = (int)((unsigned int)bbuf[18] | ((unsigned int)bbuf[19] << 8));
    int h = (int)((unsigned int)bbuf[22] | ((unsigned int)bbuf[23] << 8));
    int bpp = (int)((unsigned int)bbuf[28] | ((unsigned int)bbuf[29] << 8));
    if (w <= 0 || h <= 0 || bpp != 24) return 0;

    int tw = (w > TEX_MAX_DIM) ? TEX_MAX_DIM : w;
    int th = (h > TEX_MAX_DIM) ? TEX_MAX_DIM : h;
    tex2d_new_texture(id, tw, th);

    int row_stride = ((w * 3 + 3) / 4) * 4;
    for (int y = 0; y < th; y++)
    {
        unsigned int rp = off + (unsigned int)((h - 1 - y) * row_stride);
        for (int x = 0; x < tw; x++)
        {
            if (rp + (unsigned int)x * 3 + 2 < rsz)
            {
                unsigned int col = ((unsigned int)bbuf[rp + x * 3 + 2] << 16) |
                                   ((unsigned int)bbuf[rp + x * 3 + 1] << 8) |
                                    (unsigned int)bbuf[rp + x * 3 + 0];
                tex_slots[id].pixels[x][y] = col;
            }
        }
    }
    return 1;
}

static void tex2d_init_defaults(void)
{
    if (tex_bank_ready) return;
    tex_bank_ready = 1;
    for (int i = 0; i < TEX_MAX_SLOTS; i++) tex2d_new_texture(i, 16, 16);

    // 1: Cegla 16x16
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
        {
            int m = (y == 0 || y == 8) || ((y < 8) && (x == 0 || x == 8)) || ((y >= 8) && (x == 4 || x == 12));
            tex_slots[1].pixels[x][y] = m ? 0x00AAAAAA : ((x + y) & 1 ? 0x00993322 : 0x00B84028);
        }

    // 2: Glowa weza 20x20 (okrągła z oczami)
    tex2d_new_texture(2, 20, 20);
    for (int y = 0; y < 20; y++)
        for (int x = 0; x < 20; x++)
        {
            int dx = x - 10, dy = y - 10;
            if (dx * dx + dy * dy <= 85)
                tex_slots[2].pixels[x][y] = ((x + y) & 1) ? 0x0000FF00 : 0x0000CC00;
        }
    tex_slots[2].pixels[6][6] = 0x00FFFFFF; tex_slots[2].pixels[7][6] = 0x00000000;
    tex_slots[2].pixels[13][6] = 0x00FFFFFF; tex_slots[2].pixels[14][6] = 0x00000000;

    // 3: Segment tulowia weza 18x18
    tex2d_new_texture(3, 18, 18);
    for (int y = 0; y < 18; y++)
        for (int x = 0; x < 18; x++)
        {
            int dx = x - 9, dy = y - 9;
            if (dx * dx + dy * dy <= 70)
                tex_slots[3].pixels[x][y] = ((x + y) % 3 == 0) ? 0x0055FF55 : 0x00009900;
        }

    // 4: Jablko 18x18 z listkiem
    tex2d_new_texture(4, 18, 18);
    for (int y = 0; y < 18; y++)
        for (int x = 0; x < 18; x++)
        {
            int dx = x - 9, dy = y - 10;
            if (dx * dx + dy * dy <= 42)
                tex_slots[4].pixels[x][y] = (dx < -2 && dy < -2) ? 0x00FF9999 : 0x00EE1111;
            else if (y >= 2 && y <= 4 && x >= 9 && x <= 13)
                tex_slots[4].pixels[x][y] = 0x0000EE00;
        }

    // 5: Zloty diament / owoc 18x18
    tex2d_new_texture(5, 18, 18);
    for (int y = 0; y < 18; y++)
        for (int x = 0; x < 18; x++)
        {
            int adx = (x > 9) ? x - 9 : 9 - x;
            int ady = (y > 9) ? y - 9 : 9 - y;
            if (adx + ady <= 7)
                tex_slots[5].pixels[x][y] = ((x + y) & 1) ? 0x00FFFF44 : 0x00FFAA00;
        }

    // 6: Statek kosmiczny 24x24
    tex2d_new_texture(6, 24, 24);
    for (int y = 0; y < 24; y++)
    {
        int half_w = (y * 10) / 24 + 1;
        for (int x = 12 - half_w; x <= 12 + half_w; x++)
            tex_slots[6].pixels[x][y] = (x == 12) ? 0x0000FFFF : 0x00CCCCCC;
    }
}

// Rysuje customowa teksture w DOWOLNYM punkcie (px, py) ekranu 1024x768 (brak sztywnej siatki!)
void tex2d_blit(int id, int px, int py)
{
    tex2d_init_defaults();
    if (!framebuffer || id < 0 || id >= TEX_MAX_SLOTS) return;
    int w = tex_slots[id].w, h = tex_slots[id].h;
    for (int dy = 0; dy < h; dy++)
    {
        int sy = py + dy;
        if (sy < 0 || sy >= (int)framebuffer_height) continue;
        unsigned int* row = (unsigned int*)((unsigned char*)framebuffer + (unsigned int)sy * framebuffer_pitch);
        for (int dx = 0; dx < w; dx++)
        {
            int sx = px + dx;
            if (sx < 0 || sx >= (int)framebuffer_width) continue;
            unsigned int col = tex_slots[id].pixels[dx][dy];
            if (col != TEX_TRANS) row[sx] = col;
        }
    }
}

// Wypelniony prostokat pikselowy (jak pygame.draw.rect)
void tex2d_rect(int x, int y, int w, int h, unsigned int color)
{
    fast_fill_rect(x, y, w, h, color);
}

void tex2d_cls(unsigned int color)
{
    tex2d_init_defaults();
    tex2d_rect(0, 0, 1024, 768, color);
}

// Pikselowy test kolizji AABB (zwraca 1 gdy obiekty sie przecinaja, niezaleznie od siatki!)
int tex2d_collide_rect(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    if (ax + aw <= bx || ax >= bx + bw) return 0;
    if (ay + ah <= by || ay >= by + bh) return 0;
    return 1;
}

int tex2d_poll_key(void)
{
    return (int)(unsigned char)sh_get_char();
}

// Nowoczesne okno dialogowe oparte na pikselach 1024x768
int tex_window_dialog(const char* title, const char** labels, const char** values, int count, int* sel_out)
{
    int w = 640, h = 95 + count * 42;
    int x = (1024 - w) / 2, y = (768 - h) / 2;
    int cur = (sel_out && *sel_out >= 0 && *sel_out < count) ? *sel_out : 0;

    tex2d_rect(x + 8, y + 8, w, h, 0x0004060A);
    tex2d_rect(x, y, w, h, 0x00141C2E);
    tex2d_rect(x, y, w, 34, 0x000055AA);
    tex2d_rect(x, y + h - 4, w, 4, 0x000055AA);
    tex2d_rect(x, y, 4, h, 0x000055AA);
    tex2d_rect(x + w - 4, y, 4, h, 0x000055AA);
    draw_string(x + 16, y + 10, title, 0x00FFFF00);

    while (1)
    {
        for (int i = 0; i < count; i++)
        {
            int ry = y + 52 + i * 42;
            tex2d_rect(x + 14, ry - 6, w - 28, 30, (i == cur) ? 0x00244880 : 0x00141C2E);
            draw_string(x + 26, ry, labels[i], (i == cur) ? 0x00FFFF00 : 0x00FFFFFF);
            if (values && values[i]) draw_string(x + 340, ry, values[i], 0x0000FF00);
        }

        char k = 0;
        while ((k = sh_get_char()) == 0);
        if (k == 27) return -1;
        if (k == 'w' || k == 'W' || k == 0x11) cur = (cur + count - 1) % count;
        if (k == 's' || k == 'S' || k == 0x12) cur = (cur + 1) % count;
        if (k == 'a' || k == 'A' || k == 0x13 || k == 'd' || k == 'D' || k == 0x14 || k == 10 || k == 13 || k == ' ')
        {
            if (sel_out) *sel_out = cur;
            return (k == 'a' || k == 'A' || k == 0x13) ? -2 : ((k == 'd' || k == 'D' || k == 0x14) ? 2 : 1);
        }
    }
}

// ================= SNAKE V2 (NAPRAWIONY: PLYNNY RUCH BEZ MIGOTANIA I SMIECI) =================
void snake_v2_game(void)
{
    tex2d_init_defaults();
    int opt_speed = 1, opt_walls = 1, opt_fruits = 1;
    const char* sp_lbl[3] = {"WOLNO (4 px/kl)", "SREDNIO (6 px/kl)", "TURBO (8 px/kl)"};
    const int sp_px[3]    = {4, 6, 8};
    const char* wl_lbl[2] = {"OTWARTA POLANA", "LABIRYNT CEGLANY"};
    const char* fr_lbl[3] = {"2 OWOCE", "5 OWOCOW (MIX)", "8 OWOCOW (MIX)"};
    const int fr_cnt[3]   = {2, 5, 8};

    while (1)
    {
        tex2d_cls(0x000E2E14);
        const char* labels[4] = {"1. Predkosc plynna:", "2. Arena / Przeszkody:", "3. Ilosc owocow:", ">>> START SNAKE V2 <<<"};
        const char* vals[4]   = {sp_lbl[opt_speed], wl_lbl[opt_walls], fr_lbl[opt_fruits], "[ENTER]"};
        int sel = 0;
        int act = tex_window_dialog("SNAKE V2 - PLYNNY SILNIK PIKSELOWY (1024x768)", labels, vals, 4, &sel);
        if (act == -1) { sh_render_screen(1); return; }
        if (sel == 0 && (act == 2 || act == -2 || act == 1)) opt_speed = (opt_speed + (act == -2 ? 2 : 1)) % 3;
        else if (sel == 1 && (act == 2 || act == -2 || act == 1)) opt_walls = !opt_walls;
        else if (sel == 2 && (act == 2 || act == -2 || act == 1)) opt_fruits = (opt_fruits + (act == -2 ? 2 : 1)) % 3;
        else if (sel == 3 && act == 1) break;
    }

    int spd = sp_px[opt_speed];
    int step_gap = 16 / spd; // Odstep w klatkach miedzy kolejnymi segmentami 18x18 px
    if (step_gap < 2) step_gap = 2;

    static int hx[2400], hy[2400];
    int seg_count = 5;
    int px = 512, py = 384;
    int vx = spd, vy = 0;

    for (int i = 0; i < 2400; i++) { hx[i] = px - i * spd; hy[i] = py; }

    // Przeszkody ceglane (wielokrotnosci 16 px)
    int obs_x[8], obs_y[8], obs_w[8], obs_h[8], obs_cnt = 0;
    if (opt_walls)
    {
        obs_x[0] = 208; obs_y[0] = 192; obs_w[0] = 240; obs_h[0] = 32;
        obs_x[1] = 576; obs_y[1] = 544; obs_w[1] = 240; obs_h[1] = 32;
        obs_x[2] = 208; obs_y[2] = 320; obs_w[2] = 32;  obs_h[2] = 192;
        obs_x[3] = 784; obs_y[3] = 224; obs_w[3] = 32;  obs_h[3] = 192;
        obs_cnt = 4;
    }

    // Rysujemy tlo areny i sciany raz na start gry
    tex2d_cls(0x00103218);
    for (int x = 0; x < 1024; x += 16) { tex2d_blit(1, x, 32); tex2d_blit(1, x, 752); }
    for (int y = 32; y < 768; y += 16) { tex2d_blit(1, 0, y); tex2d_blit(1, 1008, y); }
    for (int o = 0; o < obs_cnt; o++)
        for (int oy = obs_y[o]; oy < obs_y[o] + obs_h[o]; oy += 16)
            for (int ox = obs_x[o]; ox < obs_x[o] + obs_w[o]; ox += 16)
                tex2d_blit(1, ox, oy);

    int fx[10], fy[10], ftype[10];
    int nfruits = fr_cnt[opt_fruits];
    for (int f = 0; f < nfruits; f++)
    {
        while (1)
        {
            fx[f] = rand_range(32, 970);
            fy[f] = rand_range(64, 710);
            int bad = 0;
            for (int o = 0; o < obs_cnt; o++)
                if (tex2d_collide_rect(fx[f] - 8, fy[f] - 8, 34, 34, obs_x[o], obs_y[o], obs_w[o], obs_h[o])) bad = 1;
            if (!bad) break;
        }
        ftype[f] = (rand_range(0, 4) == 0) ? 5 : 4;
    }

    int score = 0, alive = 1, last_score = -1;

    while (alive)
    {
        char k = sh_get_char();
        if (k == 27) { sh_render_screen(1); return; }
        if ((k == 'w' || k == 'W' || k == 0x11) && vy == 0) { vx = 0; vy = -spd; }
        if ((k == 's' || k == 'S' || k == 0x12) && vy == 0) { vx = 0; vy = spd; }
        if ((k == 'a' || k == 'A' || k == 0x13) && vx == 0) { vx = -spd; vy = 0; }
        if ((k == 'd' || k == 'D' || k == 0x14) && vx == 0) { vx = spd; vy = 0; }

        // Czyscimy ostatni segment ogona dokladnym prostokatem koloru trawy
        int tail_pos = seg_count * step_gap;
        if (tail_pos < 2390)
            tex2d_rect(hx[tail_pos], hy[tail_pos], 20, 20, 0x00103218);

        // Przesuwamy historie pozycji o 1 krok
        int max_hist = (seg_count + 2) * step_gap;
        if (max_hist > 2395) max_hist = 2395;
        for (int i = max_hist; i > 0; i--) { hx[i] = hx[i - 1]; hy[i] = hy[i - 1]; }

        px += vx; py += vy;
        hx[0] = px; hy[0] = py;

        // Kolizja ze scianami zewnetrznymi
        if (px < 16 || px > 988 || py < 48 || py > 732) alive = 0;

        // Kolizja z przeszkodami ceglanymi
        for (int o = 0; o < obs_cnt; o++)
            if (tex2d_collide_rect(px + 2, py + 2, 16, 16, obs_x[o], obs_y[o], obs_w[o], obs_h[o])) alive = 0;

        // Kolizja glowy z wlasnym ogonem (od 4 segmentu wzwyz)
        for (int s = 4; s <= seg_count; s++)
        {
            int idx = s * step_gap;
            if (idx < max_hist && tex2d_collide_rect(px + 4, py + 4, 12, 12, hx[idx] + 4, hy[idx] + 4, 10, 10))
                alive = 0;
        }

        // Zbieranie owocow
        for (int f = 0; f < nfruits; f++)
        {
            if (tex2d_collide_rect(px, py, 20, 20, fx[f], fy[f], 18, 18))
            {
                tex2d_rect(fx[f], fy[f], 18, 18, 0x00103218);
                score += (ftype[f] == 5) ? 50 : 10;
                if (seg_count < 180) seg_count++;
                while (1)
                {
                    fx[f] = rand_range(32, 970);
                    fy[f] = rand_range(64, 710);
                    int bad = 0;
                    for (int o = 0; o < obs_cnt; o++)
                        if (tex2d_collide_rect(fx[f] - 8, fy[f] - 8, 34, 34, obs_x[o], obs_y[o], obs_w[o], obs_h[o])) bad = 1;
                    if (!bad) break;
                }
                ftype[f] = (rand_range(0, 4) == 0) ? 5 : 4;
            }
        }

        // Rysujemy owoce, tulow oraz glowe weza
        for (int f = 0; f < nfruits; f++) tex2d_blit(ftype[f], fx[f], fy[f]);
        for (int s = seg_count; s >= 1; s--)
        {
            int idx = s * step_gap;
            if (idx < max_hist) tex2d_blit(3, hx[idx], hy[idx]);
        }
        tex2d_blit(2, px, py);

        // Gorny pasek wyniku (odswiezany tylko gdy zmieni sie wynik!)
        if (score != last_score)
        {
            last_score = score;
            tex2d_rect(0, 0, 1024, 32, 0x000A1428);
            draw_string(20, 8, "SNAKE V2 (PYGAME PIXEL ENGINE - BEZ SIATKI)   WYNIK:", 0x0000FFFF);
            char sbuf[12]; int tmp = score, sl = 0;
            if (tmp == 0) sbuf[sl++] = '0'; else while (tmp > 0) { sbuf[sl++] = '0' + (tmp % 10); tmp /= 10; }
            for (int i = 0; i < sl / 2; i++) { char t = sbuf[i]; sbuf[i] = sbuf[sl - 1 - i]; sbuf[sl - 1 - i] = t; }
            sbuf[sl] = 0;
            draw_string(450, 8, sbuf, 0x0000FF00);
            draw_string(780, 8, "[WASD] Ruch  [ESC] Wyjdz", 0x00FFFF00);
        }

        for (volatile int d = 0; d < 1800000; d++);
    }

    tex2d_rect(312, 330, 400, 100, 0x00880000);
    draw_string(410, 355, "GAME OVER! SNAKE V2", 0x00FFFF00);
    draw_string(365, 390, "Nacisnij dowolny klawisz...", 0x00FFFFFF);
    while (sh_get_char() == 0);
    sh_render_screen(1);
}

#endif
