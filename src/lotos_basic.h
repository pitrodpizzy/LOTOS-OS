#ifndef LOTOS_BASIC_H
#define LOTOS_BASIC_H

#include "tex2d_engine.h"

void sh_draw_glyph(int x, int y, char c, unsigned int fg, unsigned int bg);
char sh_get_char(void);
void sh_render_screen(int force_full);
int rand_range(int min, int max);
static void bas_beep_hw(unsigned int freq, unsigned int ms) { if (!freq) return; unsigned int div = 1193180 / freq; __asm__ volatile("outb %0, %1"::"a"((unsigned char)0xB6),"Nd"((unsigned short)0x43)); __asm__ volatile("outb %0, %1"::"a"((unsigned char)(div&0xFF)),"Nd"((unsigned short)0x42)); __asm__ volatile("outb %0, %1"::"a"((unsigned char)(div>>8)),"Nd"((unsigned short)0x42)); unsigned char tmp; __asm__ volatile("inb %1, %0":"=a"(tmp):"Nd"((unsigned short)0x61)); __asm__ volatile("outb %0, %1"::"a"((unsigned char)(tmp|3)),"Nd"((unsigned short)0x61)); for(volatile unsigned int d=0; d<ms*180000; d++); __asm__ volatile("outb %0, %1"::"a"((unsigned char)(tmp&0xFC)),"Nd"((unsigned short)0x61)); }

#define BAS_MAX_LINES 120
#define BAS_LINE_LEN  80

static char bas_code[BAS_MAX_LINES][BAS_LINE_LEN];
static int  bas_ready = 0;
static int  bas_vars[26]; // Zmienne A..Z

static void bas_load_demo(void)
{
    if (bas_ready) return;
    bas_ready = 1;
    for (int r = 0; r < BAS_MAX_LINES; r++)
        for (int c = 0; c < BAS_LINE_LEN; c++)
            bas_code[r][c] = 0;

    const char* demo[] = {
        "REM PROGRAM DEMO: ANIMACJA + PETLA + ZMIENNE + KLAWIATURA",
        "CLS 0x000A1428",
        "X = 200",
        "Y = 200",
        "VX = 6",
        "VY = 5",
        "FOR I = 1 TO 15",
        "  RECT I * 60, 60, 40, 20, 0x0000AAFF",
        "NEXT I",
        "10 RECT X, Y, 28, 28, 0x000A1428",
        "X = X + VX",
        "Y = Y + VY",
        "IF X < 20 THEN VX = 6",
        "IF X > 970 THEN VX = -6",
        "IF Y < 100 THEN VY = 5",
        "IF Y > 710 THEN VY = -5",
        "SPRITE 4, X, Y",
        "PRINT 20, 20, \"LOTOS BASIC - NACISNIJ ESC ABY ZAKONCZYC | POZYCJA X:\", 0x00FFFF00",
        "RECT 460, 16, 120, 24, 0x000A1428",
        "PRINTVAL 465, 20, X, 0x0000FF00",
        "WAIT 8",
        "KEY K",
        "IF K <> 27 THEN GOTO 10",
        "END"
    };
    int cnt = (int)(sizeof(demo) / sizeof(demo[0]));
    for (int i = 0; i < cnt; i++)
        for (int j = 0; demo[i][j] && j < BAS_LINE_LEN - 1; j++)
            bas_code[i][j] = demo[i][j];
}

static const char* bas_skip_ws(const char* p)
{
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

static int bas_starts_with(const char* s, const char* kw)
{
    int i = 0;
    while (kw[i])
    {
        char c = s[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c != kw[i]) return 0;
        i++;
    }
    char next = s[i];
    if ((next >= 'A' && next <= 'Z') || (next >= 'a' && next <= 'z') || (next >= '0' && next <= '9'))
        return 0;
    return 1;
}

// Parser wyrazen arytmetycznych (liczby, hex 0x..., zmienne A..Z, RND(min,max), +, -, *, /)
static int bas_eval_expr(const char** pp);

static int bas_eval_factor(const char** pp)
{
    const char* p = bas_skip_ws(*pp);
    int neg = 0;
    if (*p == '-') { neg = 1; p++; p = bas_skip_ws(p); }

    int val = 0;
    if (*p == '(')
    {
        p++;
        val = bas_eval_expr(&p);
        p = bas_skip_ws(p);
        if (*p == ')') p++;
    }
    else if (bas_starts_with(p, "RND"))
    {
        p += 3; p = bas_skip_ws(p);
        if (*p == '(') p++;
        int a = bas_eval_expr(&p);
        p = bas_skip_ws(p);
        if (*p == ',') p++;
        int b = bas_eval_expr(&p);
        p = bas_skip_ws(p);
        if (*p == ')') p++;
        val = rand_range(a, b);
    }
    else if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X'))
    {
        p += 2;
        while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F'))
        {
            val <<= 4;
            if (*p >= '0' && *p <= '9') val |= (*p - '0');
            else if (*p >= 'a' && *p <= 'f') val |= (*p - 'a' + 10);
            else val |= (*p - 'A' + 10);
            p++;
        }
    }
    else if (*p >= '0' && *p <= '9')
    {
        while (*p >= '0' && *p <= '9') { val = val * 10 + (*p - '0'); p++; }
    }
    else if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z'))
    {
        char c = *p;
        if (c >= 'a' && c <= 'z') c -= 32;
        val = bas_vars[c - 'A'];
        p++;
    }

    *pp = p;
    return neg ? -val : val;
}

static int bas_eval_term(const char** pp)
{
    int v = bas_eval_factor(pp);
    while (1)
    {
        const char* p = bas_skip_ws(*pp);
        if (*p == '*') { p++; *pp = p; v *= bas_eval_factor(pp); }
        else if (*p == '/') { p++; *pp = p; int d = bas_eval_factor(pp); v = (d != 0) ? (v / d) : 0; }
        else if (*p == '%') { p++; *pp = p; int d = bas_eval_factor(pp); v = (d != 0) ? (v % d) : 0; }
        else break;
    }
    return v;
}

static int bas_eval_expr(const char** pp)
{
    int v = bas_eval_term(pp);
    while (1)
    {
        const char* p = bas_skip_ws(*pp);
        if (*p == '+') { p++; *pp = p; v += bas_eval_term(pp); }
        else if (*p == '-') { p++; *pp = p; v -= bas_eval_term(pp); }
        else break;
    }
    return v;
}

static int bas_find_line_number(int target)
{
    for (int i = 0; i < BAS_MAX_LINES; i++)
    {
        const char* p = bas_skip_ws(bas_code[i]);
        if (*p >= '0' && *p <= '9')
        {
            int num = 0;
            while (*p >= '0' && *p <= '9') { num = num * 10 + (*p - '0'); p++; }
            if (num == target) return i;
        }
    }
    return -1;
}

static void bas_num_str(int val, char* out)
{
    int l = 0, neg = 0;
    if (val < 0) { neg = 1; val = -val; }
    if (val == 0) out[l++] = '0';
    else while (val > 0 && l < 13) { out[l++] = '0' + (val % 10); val /= 10; }
    if (neg) out[l++] = '-';
    for (int i = 0; i < l / 2; i++) { char t = out[i]; out[i] = out[l - 1 - i]; out[l - 1 - i] = t; }
    out[l] = 0;
}

typedef struct {
    int var_idx;
    int limit;
    int step;
    int loop_line;
} BasForFrame;

static void bas_execute_stmt(const char* p, int* pc, BasForFrame* fstack, int* fsp, int* running)
{
    p = bas_skip_ws(p);
    if (*p == 0 || *p == ';' || bas_starts_with(p, "REM")) return;

    if (bas_starts_with(p, "END") || bas_starts_with(p, "STOP"))
    {
        *running = 0;
        return;
    }
    if (bas_starts_with(p, "CLS"))
    {
        p += 3;
        unsigned int col = (unsigned int)bas_eval_expr(&p);
        tex2d_cls(col);
        return;
    }
    if (bas_starts_with(p, "PIXEL"))
    {
        p += 5;
        int x = bas_eval_expr(&p);
        p = bas_skip_ws(p); if (*p == ',') p++;
        int y = bas_eval_expr(&p);
        p = bas_skip_ws(p); if (*p == ',') p++;
        unsigned int col = (unsigned int)bas_eval_expr(&p);
        put_pixel(x, y, col);
        return;
    }
    if (bas_starts_with(p, "RECT"))
    {
        p += 4;
        int x = bas_eval_expr(&p);
        p = bas_skip_ws(p); if (*p == ',') p++;
        int y = bas_eval_expr(&p);
        p = bas_skip_ws(p); if (*p == ',') p++;
        int w = bas_eval_expr(&p);
        p = bas_skip_ws(p); if (*p == ',') p++;
        int h = bas_eval_expr(&p);
        p = bas_skip_ws(p); if (*p == ',') p++;
        unsigned int col = (unsigned int)bas_eval_expr(&p);
        tex2d_rect(x, y, w, h, col);
        return;
    }
    if (bas_starts_with(p, "SPRITE"))
    {
        p += 6;
        int id = bas_eval_expr(&p);
        p = bas_skip_ws(p); if (*p == ',') p++;
        int x = bas_eval_expr(&p);
        p = bas_skip_ws(p); if (*p == ',') p++;
        int y = bas_eval_expr(&p);
        tex2d_blit(id, x, y);
        return;
    }
    if (bas_starts_with(p, "PRINTVAL"))
    {
        p += 8;
        int x = bas_eval_expr(&p);
        p = bas_skip_ws(p); if (*p == ',') p++;
        int y = bas_eval_expr(&p);
        p = bas_skip_ws(p); if (*p == ',') p++;
        int val = bas_eval_expr(&p);
        p = bas_skip_ws(p); if (*p == ',') p++;
        unsigned int col = (unsigned int)bas_eval_expr(&p);
        char nb[16]; bas_num_str(val, nb);
        draw_string(x, y, nb, col);
        return;
    }
    if (bas_starts_with(p, "PRINT"))
    {
        p += 5;
        int x = bas_eval_expr(&p);
        p = bas_skip_ws(p); if (*p == ',') p++;
        int y = bas_eval_expr(&p);
        p = bas_skip_ws(p); if (*p == ',') p++;
        p = bas_skip_ws(p);
        char txt[64]; int tl = 0;
        if (*p == '"')
        {
            p++;
            while (*p && *p != '"' && tl < 62) txt[tl++] = *p++;
            if (*p == '"') p++;
        }
        txt[tl] = 0;
        p = bas_skip_ws(p); if (*p == ',') p++;
        unsigned int col = (unsigned int)bas_eval_expr(&p);
        draw_string(x, y, txt, col);
        return;
    }
    if (bas_starts_with(p, "KEY"))
    {
        p += 3; p = bas_skip_ws(p);
        char c = *p;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c >= 'A' && c <= 'Z') bas_vars[c - 'A'] = (int)(unsigned char)sh_get_char();
        return;
    }
    if (bas_starts_with(p, "WAIT"))
    {
        p += 4;
        int ms = bas_eval_expr(&p);
        for (volatile int d = 0; d < ms * 250000; d++);
        return;
    }
    if (bas_starts_with(p, "BEEP"))
    {
        p += 4;
        int fr = bas_eval_expr(&p);
        if (fr > 20) bas_beep_hw((unsigned int)fr, 60);
        return;
    }
    if (bas_starts_with(p, "GOTO"))
    {
        p += 4;
        int target = bas_eval_expr(&p);
        int idx = bas_find_line_number(target);
        if (idx != -1) *pc = idx - 1;
        return;
    }
    if (bas_starts_with(p, "FOR"))
    {
        p += 3; p = bas_skip_ws(p);
        char c = *p;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c < 'A' || c > 'Z') return;
        int vidx = c - 'A';
        p++; p = bas_skip_ws(p);
        if (*p == '=') p++;
        int start_v = bas_eval_expr(&p);
        p = bas_skip_ws(p);
        if (bas_starts_with(p, "TO")) p += 2;
        int end_v = bas_eval_expr(&p);
        int step_v = 1;
        p = bas_skip_ws(p);
        if (bas_starts_with(p, "STEP")) { p += 4; step_v = bas_eval_expr(&p); }

        bas_vars[vidx] = start_v;
        if (*fsp < 16)
        {
            fstack[*fsp] = (BasForFrame){vidx, end_v, step_v, *pc};
            (*fsp)++;
        }
        return;
    }
    if (bas_starts_with(p, "NEXT"))
    {
        if (*fsp > 0)
        {
            BasForFrame* fr = &fstack[*fsp - 1];
            bas_vars[fr->var_idx] += fr->step;
            int cont = (fr->step >= 0) ? (bas_vars[fr->var_idx] <= fr->limit) : (bas_vars[fr->var_idx] >= fr->limit);
            if (cont) *pc = fr->loop_line;
else (*fsp)--;
}
return;
}
if (bas_starts_with(p, "IF"))
{
p += 2;
int lhs = bas_eval_expr(&p);
p = bas_skip_ws(p);
int op = 0; // 1:=, 2:<>, 3:<, 4:>, 5:<=, 6:>=
if (p[0] == '<' && p[1] == '>') { op = 2; p += 2; }
else if (p[0] == '<' && p[1] == '=') { op = 5; p += 2; }
else if (p[0] == '>' && p[1] == '=') { op = 6; p += 2; }
else if (p[0] == '=') { op = 1; p++; }
else if (p[0] == '<') { op = 3; p++; }
else if (p[0] == '>') { op = 4; p++; }
int rhs = bas_eval_expr(&p);
p = bas_skip_ws(p);
if (bas_starts_with(p, "THEN")) p += 4;
int cond = 0;
if (op == 1) cond = (lhs == rhs);
else if (op == 2) cond = (lhs != rhs);
else if (op == 3) cond = (lhs < rhs);
else if (op == 4) cond = (lhs > rhs);
else if (op == 5) cond = (lhs <= rhs);
else if (op == 6) cond = (lhs >= rhs);
if (cond) bas_execute_stmt(p, pc, fstack, fsp, running);
return;
}
// Przypisanie zmiennej: np. X = X + 5 lub LET X = 10
if (bas_starts_with(p, "LET")) { p += 3; p = bas_skip_ws(p); }
char c = *p;
if (c >= 'a' && c <= 'z') c -= 32;
if (c >= 'A' && c <= 'Z')
{
int vidx = c - 'A';
p++; p = bas_skip_ws(p);
if (*p == '=')
{
p++;
bas_vars[vidx] = bas_eval_expr(&p);
}
}
}
static void bas_run_program(void)
{
for (int i = 0; i < 26; i++) bas_vars[i] = 0;
BasForFrame fstack[16];
int fsp = 0, pc = 0, running = 1;
tex2d_cls(0x00000000);
while (running && pc >= 0 && pc < BAS_MAX_LINES)
{
if (sh_get_char() == 27) break; // Awaryjne zatrzymanie klawiszem ESC
const char* p = bas_skip_ws(bas_code[pc]);
while (*p >= '0' && *p <= '9') p++; // Pomin opcjonalny numer linii na poczatku
bas_execute_stmt(p, &pc, fstack, &fsp, &running);
pc++;
}
draw_string(20, 740, "KONIEC PROGRAMU - Nacisnij dowolny klawisz...", 0x0000FFFF);
while (sh_get_char() == 0);
}
static void bas_help_screen(void)
{
for (int x = 0; x != 128; x++) for (int y = 0; y != 96; y++) sh_draw_glyph(x, y, ' ', 0x00FFFFFF, 0x000A101E);
const char* lines[] = {
"=== LOTOS BASIC - INSTRUKCJA WLASNEGO JEZYKA PROGRAMOWANIA ===",
"1. ZMIENNE I MATEMATYKA:  A..Z (26 zmiennych), +, -, *, /, %, nawiasy ( ), RND(min, max)",
"                          Przyklad: X = X + 5   |   R = RND(10, 500)",
"2. PETLE FOR / NEXT:      FOR I = 1 TO 10 STEP 1  ...  NEXT I (obsluguje zagniezdzanie!)",
"3. WARUNKI I SKOKI:       IF X > 800 THEN VX = -5   (operatory: =, <>, <, >, <=, >=)",
"                          10 ...  GOTO 10  (skok do linii o numerze 10)  |  END",
"4. OBSLUGA EKRANU 2D:     CLS kolor               -> Czysci ekran 1024x768 kolorem RGB (np. 0x00102030)",
"                          RECT x, y, w, h, kolor  -> Rysuje wypelniony prostokat",
"                          PIXEL x, y, kolor       -> Stawia pojedynczy piksel",
"                          SPRITE id, x, y         -> Rysuje teksture 2D (1..27) w punkcie (x, y)",
"                          PRINT x, y, 'TXT', kol  -> Wyswietla tekst na ekranie",
"                          PRINTVAL x, y, Z, kol   -> Wyswietla wartosc zmiennej liczbowej Z",
"5. STEROWANIE I DZWIEK:   KEY K -> Odczytuje klawisz do K (27 = ESC) | WAIT ms | BEEP freq",
"Nacisnij dowolny klawisz, aby wrocic do edytora..."
};
for (int i = 0; i < 14; i++)
{
unsigned int col = (i == 0) ? 0x00FFFF00 : ((i >= 6 && i <= 11) ? 0x0000FF00 : 0x00FFFFFF);
for (int j = 0; lines[i][j] && j + 2 < 127; j++) sh_draw_glyph(2 + j, 4 + i * 5, lines[i][j], col, 0x000A101E);
}
while (sh_get_char() == 0);
}
void lotos_basic_ide(void)
{
bas_load_demo();
int cur_r = 0, cur_c = 0, scroll = 0;
const char* status = "Gotowy. [TAB] Uruchom program | [F1] Pomoc skladni | [F2/F3] Dysk FAT32";
while (1)
{
if (cur_r < scroll) scroll = cur_r;
if (cur_r >= scroll + 28) scroll = cur_r - 27;
for (int x = 0; x != 128; x++) for (int y = 0; y != 96; y++) sh_draw_glyph(x, y, ' ', 0x00FFFFFF, 0x000C1424);
for (int x = 0; x != 128; x++) sh_draw_glyph(x, 0, ' ', 0x00FFFFFF, 0x00005588);
const char* hdr = " LOTOS BASIC IDE | [TAB] Uruchom | [F1] Pomoc | [F2] Zapisz | [F3] Otworz | [ESC] Wyjdz ";
for (int i = 0; hdr[i]; i++) sh_draw_glyph(2 + i, 0, hdr[i], 0x00FFFF00, 0x00005588);
for (int r = 0; r < 28; r++)
{
int line_idx = scroll + r;
if (line_idx >= BAS_MAX_LINES) break;
int ry = 3 + r * 3;
unsigned int bg = (line_idx == cur_r) ? 0x00182844 : 0x000C1424;
for (int x = 1; x < 126; x++) sh_draw_glyph(x, ry, ' ', 0x00FFFFFF, bg);
char ln[4] = {(char)('0' + ((line_idx + 1) / 100) % 10), (char)('0' + ((line_idx + 1) / 10) % 10), (char)('0' + (line_idx + 1) % 10), 0};
for (int i = 0; i < 3; i++) sh_draw_glyph(2 + i, ry, ln[i], 0x00888888, bg);
for (int c = 0; c < BAS_LINE_LEN; c++)
{
char ch = bas_code[line_idx][c];
if (ch == 0) break;
sh_draw_glyph(7 + c, ry, ch, 0x0000FF88, bg);
}
if (line_idx == cur_r)
{
char under = bas_code[cur_r][cur_c] ? bas_code[cur_r][cur_c] : ' ';
sh_draw_glyph(7 + cur_c, ry, under, 0x00000000, 0x00FFFF00);
}
}
for (int x = 0; x != 128; x++) sh_draw_glyph(x, 95, ' ', 0x00FFFFFF, 0x00182438);
for (int i = 0; status[i] && i + 2 < 127; i++) sh_draw_glyph(2 + i, 95, status[i], 0x0000FFFF, 0x00182438);
char k = 0; while ((k = sh_get_char()) == 0);
if (k == 27) { sh_render_screen(1); return; }
else if (k == 9) { bas_run_program(); status = "Wykonano program LOTOS BASIC."; }
else if (k == 0x15) { bas_help_screen(); }
else if (k == 0x11 && cur_r > 0) { cur_r--; int l = 0; while (bas_code[cur_r][l]) l++; if (cur_c > l) cur_c = l; }
else if (k == 0x12 && cur_r < BAS_MAX_LINES - 1) { cur_r++; int l = 0; while (bas_code[cur_r][l]) l++; if (cur_c > l) cur_c = l; }
else if (k == 0x13 && cur_c > 0) cur_c--;
else if (k == 0x14 && cur_c < BAS_LINE_LEN - 1 && bas_code[cur_r][cur_c] != 0) cur_c++;
else if (k == 8)
{
if (cur_c > 0)
{
for (int c = cur_c - 1; c < BAS_LINE_LEN - 1; c++) bas_code[cur_r][c] = bas_code[cur_r][c + 1];
bas_code[cur_r][BAS_LINE_LEN - 1] = 0;
cur_c--;
}
}
else if (k == 10 || k == 13)
{
if (cur_r < BAS_MAX_LINES - 1)
{
for (int r = BAS_MAX_LINES - 1; r > cur_r + 1; r--)
for (int c = 0; c < BAS_LINE_LEN; c++) bas_code[r][c] = bas_code[r - 1][c];
for (int c = 0; c < BAS_LINE_LEN; c++) bas_code[cur_r + 1][c] = 0;
cur_r++; cur_c = 0;
}
}
else if (k == 0x16)
{
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
static char fn[16] = "PROG.BAS";
if (fs_file_dialog(1, "ZAPISZ PROGRAM BASIC", fn))
{
static char out_buf[10000]; int p = 0;
for (int r = 0; r < BAS_MAX_LINES; r++)
{
int l = 0; while (bas_code[r][l]) l++;
if (l > 0)
{
for (int c = 0; c < l; c++) out_buf[p++] = bas_code[r][c];
out_buf[p++] = '\r'; out_buf[p++] = '\n';
}
}
if (fat32_write_file(&global_vol, fn, (const unsigned char*)out_buf, (unsigned int)p))
status = "Zapisano program BASIC na dysku!";
}
}
else if (k == 0x17)
{
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
static char fn[16] = "";
if (fs_file_dialog(0, "WCZYTAJ PROGRAM BASIC", fn))
{
static char in_buf[10000]; unsigned int rsz = 0;
if (fat32_read_file(&global_vol, fn, (unsigned char*)in_buf, 9990, &rsz))
{
for (int r = 0; r < BAS_MAX_LINES; r++) for (int c = 0; c < BAS_LINE_LEN; c++) bas_code[r][c] = 0;
int r = 0, c = 0;
for (unsigned int i = 0; i < rsz && r < BAS_MAX_LINES; i++)
{
if (in_buf[i] == '\r') continue;
if (in_buf[i] == '\n') { r++; c = 0; continue; }
if (c < BAS_LINE_LEN - 1) bas_code[r][c++] = in_buf[i];
}
cur_r = 0; cur_c = 0; status = "Wczytano program BASIC!";
}
}
}
else if (k >= 32 && k <= 126)
{
int l = 0; while (bas_code[cur_r][l]) l++;
if (l < BAS_LINE_LEN - 1 && cur_c < BAS_LINE_LEN - 1)
{
for (int c = l; c > cur_c; c--) bas_code[cur_r][c] = bas_code[cur_r][c - 1];
bas_code[cur_r][cur_c++] = k;
}
}
}
}
#endif
