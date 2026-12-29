#ifndef LOTOS_ANIMATOR_H
#define LOTOS_ANIMATOR_H
#include "lotos_paint.h"
#define ANI_MAX_FRAMES 24
static unsigned char ani_frames[ANI_MAX_FRAMES][PT_W][PT_H];
static int ani_frame_count = 1;
static int ani_fps = 6;
static int ani_inited = 0;
static void ani_init_project(void)
{
if (ani_inited) return;
ani_inited = 1;
ani_frame_count = 1;
ani_fps = 6;
for (int f = 0; f < ANI_MAX_FRAMES; f++)
for (int x = 0; x < PT_W; x++)
for (int y = 0; y < PT_H; y++)
ani_frames[f][x][y] = 0; // Czarne tlo kinowe
}
// Zapisuje gotowa animacje wideo w formacie RLE (.LAN) na dysku FAT32
static int ani_save_video(const char* fname)
{
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
static unsigned char vbuf[65536];
int p = 0;
vbuf[p++] = 'L'; vbuf[p++] = 'A'; vbuf[p++] = 'N'; vbuf[p++] = '1';
vbuf[p++] = (unsigned char)ani_frame_count;
vbuf[p++] = (unsigned char)ani_fps;
vbuf[p++] = PT_W;
vbuf[p++] = PT_H;
for (int f = 0; f < ani_frame_count; f++)
{
unsigned char cur = ani_frames[f][0][0];
unsigned char run = 0;
for (int y = 0; y < PT_H; y++)
for (int x = 0; x < PT_W; x++)
{
unsigned char v = ani_frames[f][x][y] & 0x0F;
if (v == cur && run < 250) run++;
else
{
if (p + 4 >= 65530) return 0;
vbuf[p++] = run; vbuf[p++] = cur;
cur = v; run = 1;
}
}
if (run > 0 && p + 4 < 65530) { vbuf[p++] = run; vbuf[p++] = cur; }
// Znacznik konca klatki (0xFF, 0xFF)
vbuf[p++] = 0xFF; vbuf[p++] = 0xFF;
}
return fat32_write_file(&global_vol, fname, vbuf, (unsigned int)p);
}
// Odtwarzacz wideo .LAN (uzywany zarowno w Animatorze jak i w aplikacji MEDIA!)
static int ani_play_lan_file(const char* fname)
{
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
static unsigned char vbuf[65536];
unsigned int rsz = 0;
if (!fat32_read_file(&global_vol, fname, vbuf, sizeof(vbuf), &rsz)) return 0;
if (rsz < 10 || vbuf[0] != 'L' || vbuf[1] != 'A' || vbuf[2] != 'N' || vbuf[3] != '1') return 0;
int fcnt = vbuf[4];
int fps  = vbuf[5];
if (fcnt < 1 || fcnt > ANI_MAX_FRAMES) return 0;
if (fps < 1) fps = 6;
int p = 8;
for (int f = 0; f < fcnt; f++)
{
int idx = 0, total = PT_W * PT_H;
while (p + 1 < (int)rsz)
{
unsigned char run = vbuf[p++];
unsigned char col = vbuf[p++];
if (run == 0xFF && col == 0xFF) break;
for (int k = 0; k < run && idx < total; k++, idx++)
ani_frames[f][idx % PT_W][idx / PT_W] = col & 0x0F;
}
}
ani_frame_count = fcnt;
ani_fps = fps;
ani_inited = 1;
tex2d_cls(0x00080C14);
tex2d_rect(0, 0, 1024, 36, 0x00440066);
draw_string(20, 10, "ODTWARZACZ WIDEO LOTOS (.LAN) | [SPACJA] Pauza | [ESC] Zakoncz odtwarzanie", 0x00FFFF00);
int cur_f = 0, paused = 0;
while (1)
{
if (!paused)
{
for (int y = 0; y < PT_H; y++)
for (int x = 0; x < PT_W; x++)
tex2d_rect(128 + x * 4, 84 + y * 4, 4, 4, pt_palette[ani_frames[cur_f][x][y]]);
tex2d_rect(0, 728, 1024, 40, 0x00141C2E);
char fb[12] = {'K', 'L', 'A', 'T', 'K', 'A', ':', ' ', (char)('0' + (cur_f + 1) / 10), (char)('0' + (cur_f + 1) % 10), 0, 0};
draw_string(20, 740, fb, 0x0000FF00);
draw_string(220, 740, fname, 0x0000FFFF);
cur_f = (cur_f + 1) % ani_frame_count;
}
int delay_loops = 18000000 / ani_fps;
for (volatile int d = 0; d < delay_loops; d++)
{
char k = sh_get_char();
if (k == 27) { sh_render_screen(1); return 1; }
if (k == ' ') paused = !paused;
}
}
}
void lotos_animator_app(void)
{
ani_init_project();
int cur_f = 0;
int cx = PT_W / 2, cy = PT_H / 2;
unsigned char cur_col = 5;
int brush_sz = 3;
int onion_skin = 1;
const char* status = "[N] Nowa klatka (kopiuje obecna!) | [Q/E] Poprz/Nast klatka | [O] Kalka | [P] Odtworz | [F2] Zapisz .LAN";
tex2d_cls(0x000C1220);
int dirty_ui = 1, dirty_canvas = 1;
while (1)
{
if (dirty_ui)
{
tex2d_rect(0, 0, 1024, 34, 0x00440066);
draw_string(16, 9, "LOTOS ANIMATOR (KLATKA PO KLATCE) | [N] Dodaj+Kopiuj klatke | [P] Play | [F2] Zapisz Wideo .LAN", 0x00FFFF00);
tex2d_rect(12, 48, 196, 660, 0x00182238);
draw_string(22, 58, "KLATKA:", 0x0000FFFF);
char fstr[16] = {(char)('0' + (cur_f + 1) / 10), (char)('0' + (cur_f + 1) % 10), '/',
(char)('0' + ani_frame_count / 10), (char)('0' + ani_frame_count % 10), 0};
draw_string(110, 58, fstr, 0x00FFFF00);
draw_string(22, 90, "[N] Nowa (kopia)", 0x0000FF00);
draw_string(22, 118, "[K] Kopiuj poprz.", 0x00FFFFFF);
draw_string(22, 146, "[Q / E] Zmien kl.", 0x00FFFFFF);
draw_string(22, 174, "[X] Wyczysc kl.", 0x00FF6666);
draw_string(22, 206, "[O] Kalka (Duch):", 0x0000FFFF);
draw_string(165, 206, onion_skin ? "ON" : "OFF", onion_skin ? 0x0000FF00 : 0x00FF4444);
draw_string(22, 238, "[+/-] FPS:", 0x0000FFFF);
char fps_s[6] = {(char)('0' + ani_fps / 10), (char)('0' + ani_fps % 10), 0};
draw_string(130, 238, fps_s, 0x00FFFF00);
draw_string(22, 270, "[B] Pedzel:", 0x0000FFFF);
char bs_s[4] = {(char)('0' + brush_sz), 'p', 'x', 0};
draw_string(130, 270, bs_s, 0x0000FF00);
draw_string(22, 304, "[P] ODTWORZ WIDEO", 0x00FFFF00);
draw_string(22, 346, "PALETA [C / V]:", 0x0000FFFF);
for (int i = 0; i < 16; i++)
{
int px = 26 + (i % 4) * 42;
int py = 374 + (i / 4) * 42;
if (i == cur_col) tex2d_rect(px - 3, py - 3, 38, 38, 0x00FFFF00);
tex2d_rect(px, py, 32, 32, pt_palette[i]);
}
tex2d_rect(0, 736, 1024, 32, 0x00182438);
draw_string(16, 744, status, 0x0000FFFF);
dirty_ui = 0;
}
if (dirty_canvas)
{
tex2d_rect(PT_OX - 4, PT_OY - 4, PT_W * PT_SCALE + 8, PT_H * PT_SCALE + 8, 0x00662288);
for (int y = 0; y < PT_H; y++)
for (int x = 0; x < PT_W; x++)
{
unsigned char pix = ani_frames[cur_f][x][y];
unsigned int col = pt_palette[pix];
// Efekt kalki (Onion Skin): jesli aktualny piksel jest pusty (0), pokaz przyciemniony duch z poprzedniej klatki!
if (pix == 0 && onion_skin && cur_f > 0 && ani_frames[cur_f - 1][x][y] != 0)
col = (pt_palette[ani_frames[cur_f - 1][x][y]] >> 2) & 0x003F3F3F;
tex2d_rect(PT_OX + x * PT_SCALE, PT_OY + y * PT_SCALE, PT_SCALE, PT_SCALE, col);
}
int kx = PT_OX + cx * PT_SCALE, ky = PT_OY + cy * PT_SCALE;
tex2d_rect(kx - 4, ky, 12, 2, 0x00FFFF00);
tex2d_rect(kx, ky - 4, 2, 12, 0x00FFFF00);
dirty_canvas = 0;
}
char k = 0; while ((k = sh_get_char()) == 0);
if (k == 27) { sh_render_screen(1); return; }
int step = (k >= 'A' && k <= 'Z') ? 4 : 1;
if ((k == 'w' || k == 'W' || k == 0x11) && cy > 0) { cy -= step; if (cy < 0) cy = 0; dirty_canvas = 1; }
if ((k == 's' || k == 'S' || k == 0x12) && cy < PT_H - 1) { cy += step; if (cy >= PT_H) cy = PT_H - 1; dirty_canvas = 1; }
if ((k == 'a' || k == 'A' || k == 0x13) && cx > 0) { cx -= step; if (cx < 0) cx = 0; dirty_canvas = 1; }
if ((k == 'd' || k == 'D' || k == 0x14) && cx < PT_W - 1) { cx += step; if (cx >= PT_W) cx = PT_W - 1; dirty_canvas = 1; }
if (k == 'c' || k == 'C') { cur_col = (unsigned char)((cur_col + 15) % 16); dirty_ui = 1; }
if (k == 'v' || k == 'V') { cur_col = (unsigned char)((cur_col + 1) % 16); dirty_ui = 1; }
if (k == 'b' || k == 'B') { brush_sz = (brush_sz == 1) ? 3 : (brush_sz == 3 ? 5 : 1); dirty_ui = 1; }
if (k == 'o' || k == 'O') { onion_skin = !onion_skin; dirty_ui = 1; dirty_canvas = 1; }
if ((k == '+' || k == '=') && ani_fps < 30) { ani_fps++; dirty_ui = 1; }
if (k == '-' && ani_fps > 1) { ani_fps--; dirty_ui = 1; }
// Dodanie nowej klatki (automatycznie kopiuje obecna klatke, zebys mogl lekko ja zmienic!)
if (k == 'n' || k == 'N')
{
if (ani_frame_count < ANI_MAX_FRAMES)
{
for (int f = ani_frame_count; f > cur_f + 1; f--)
for (int x = 0; x < PT_W; x++)
for (int y = 0; y < PT_H; y++)
ani_frames[f][x][y] = ani_frames[f - 1][x][y];
for (int x = 0; x < PT_W; x++)
for (int y = 0; y < PT_H; y++)
ani_frames[cur_f + 1][x][y] = ani_frames[cur_f][x][y];
ani_frame_count++;
cur_f++;
status = "Dodano nowa klatke (skopiowano poprzedni rysunek - zmodyfikuj go!).";
dirty_ui = 1; dirty_canvas = 1;
}
}
else if ((k == 'k' || k == 'K') && cur_f > 0)
{
for (int x = 0; x < PT_W; x++)
for (int y = 0; y < PT_H; y++)
ani_frames[cur_f][x][y] = ani_frames[cur_f - 1][x][y];
status = "Skopiowano zawartosc poprzedniej klatki.";
dirty_ui = 1; dirty_canvas = 1;
}
else if ((k == 'q' || k == 'Q') && cur_f > 0) { cur_f--; dirty_ui = 1; dirty_canvas = 1; }
else if ((k == 'e' || k == 'E') && cur_f < ani_frame_count - 1) { cur_f++; dirty_ui = 1; dirty_canvas = 1; }
else if (k == 'x' || k == 'X')
{
for (int x = 0; x < PT_W; x++) for (int y = 0; y < PT_H; y++) ani_frames[cur_f][x][y] = 0;
dirty_canvas = 1;
}
else if (k == ' ')
{
int r = brush_sz / 2;
for (int dy = -r; dy <= r; dy++)
for (int dx = -r; dx <= r; dx++)
{
int nx = cx + dx, ny = cy + dy;
if (nx >= 0 && nx < PT_W && ny >= 0 && ny < PT_H)
ani_frames[cur_f][nx][ny] = cur_col;
}
dirty_canvas = 1;
}
else if (k == 'p' || k == 'P')
{
// Podglad animacji na zywo w petli
int pf = 0;
draw_string(360, 50, "ODTWARZANIE PODGLADU [ESC = STOP]", 0x0000FF00);
while (1)
{
for (int y = 0; y < PT_H; y++)
for (int x = 0; x < PT_W; x++)
tex2d_rect(PT_OX + x * PT_SCALE, PT_OY + y * PT_SCALE, PT_SCALE, PT_SCALE, pt_palette[ani_frames[pf][x][y]]);
pf = (pf + 1) % ani_frame_count;
int stop = 0;
for (volatile int d = 0; d < 18000000 / ani_fps; d++)
if (sh_get_char() == 27) { stop = 1; break; }
if (stop) break;
}
tex2d_cls(0x000C1220); dirty_ui = 1; dirty_canvas = 1;
}
else if (k == 0x16)
{
static char fn[16] = "FILM1.LAN";
if (fs_file_dialog(1, "ZAPISZ WIDEO ANIMATOR (.LAN)", fn))
status = ani_save_video(fn) ? "SUKCES! Zapisano wideo .LAN (odtworzysz je w MEDIA)!" : "BLAD zapisu wideo!";
tex2d_cls(0x000C1220); dirty_ui = 1; dirty_canvas = 1;
}
}
}

// Aplikacja MEDIA: odtwarzacz wideo .LAN z Animatora, obrazow .PIC z Painta oraz muzyki
void lotos_media_app(void)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    while (1)
    {
        tex2d_cls(0x00101426);
        const char* labels[4] = {
            "1. ODTWORZ WIDEO Z ANIMATORA (.LAN)",
            "2. WYSWIETL OBRAZ Z PAINTA (.PIC)",
            "3. ODTWORZ MUZYKE SYSTEMOWA",
            "4. WYJSCIE DO KONSOLI"
        };
        int sel = 0;
        int act = tex_window_dialog("LOTOS MEDIA PLAYER - WIDEO (.LAN) / OBRAZY (.PIC)", labels, 0, 4, &sel);
        if (act == -1 || (sel == 3 && act == 1)) { sh_render_screen(1); return; }
        if (sel == 0 && act == 1)
        {
            static char fn[16] = "FILM1.LAN";
            if (fs_file_dialog(0, "WYBIERZ PLIK WIDEO (.LAN)", fn))
            {
                if (!ani_play_lan_file(fn))
                {
                    tex2d_rect(312, 330, 400, 90, 0x00880000);
                    draw_string(350, 365, "BLAD: Nieprawidlowy plik .LAN!", 0x00FFFF00);
                    while (sh_get_char() == 0);
                }
            }
        }
        else if (sel == 1 && act == 1)
        {
            static char fn[16] = "OBRAZ.PIC";
            if (fs_file_dialog(0, "WYBIERZ OBRAZ (.PIC)", fn) && pt_load_file(fn))
            {
                tex2d_cls(0x00080C14);
                tex2d_rect(0, 0, 1024, 36, 0x00004488);
                draw_string(20, 10, "PODGLAD OBRAZU LOTOS PAINT (.PIC) | [ESC / SPACJA] Powrot", 0x00FFFF00);
                for (int y = 0; y < PT_H; y++)
                    for (int x = 0; x < PT_W; x++)
                        tex2d_rect(128 + x * 4, 84 + y * 4, 4, 4, pt_palette[pt_canvas[x][y]]);
                while (sh_get_char() == 0);
            }
        }
        else if (sel == 2 && act == 1)
        {
            sh_render_screen(1);
            play_music();
            return;
        }
    }
}

#endif

