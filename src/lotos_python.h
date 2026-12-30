#ifndef LOTOS_PYTHON_H
#define LOTOS_PYTHON_H

#include "tex2d_engine.h"
#include "net_stack.h"

void sh_draw_glyph(int x, int y, char c, unsigned int fg, unsigned int bg);
char sh_get_char(void);
void sh_render_screen(int force_full);
void kernel_delay_ms(unsigned int ms);
extern volatile unsigned char sh_key_down[128];
extern volatile int sh_shift_down;

#define PY_MAX_LINES 160
#define PY_LINE_LEN  96
#define PY_MAX_VARS  64
#define PY_MAX_FUNCS 24
#define PY_MAX_LISTS 16
#define PY_LIST_CAP  64

typedef struct {
    char name[24];
    int used;
    int is_str;
    int is_list;
    int ival;
    char sval[64];
    int list_idx;
} PyVar;

typedef struct {
    char name[24];
    int used;
    int start_line;
    int indent;
    char param[24];
} PyFunc;

static char py_code[PY_MAX_LINES][PY_LINE_LEN];
static PyVar py_vars[PY_MAX_VARS];
static PyFunc py_funcs[PY_MAX_FUNCS];
static int py_lists[PY_MAX_LISTS][PY_LIST_CAP];
static int py_list_len[PY_MAX_LISTS];
static int py_ready = 0;
static int py_console_y = 60;
static unsigned int py_rng = 9876543;

static int py_rand(int a, int b)
{
    if (b <= a) return a;
    py_rng = py_rng * 1664525U + 1013904223U;
    return a + (int)((py_rng >> 8) % (unsigned int)(b - a + 1));
}

static void py_beep(unsigned int freq, unsigned int ms)
{
    if (!freq) return;
    unsigned int div = 1193180 / freq;
    __asm__ volatile("outb %0, %1"::"a"((unsigned char)0xB6),"Nd"((unsigned short)0x43));
    __asm__ volatile("outb %0, %1"::"a"((unsigned char)(div & 0xFF)),"Nd"((unsigned short)0x42));
    __asm__ volatile("outb %0, %1"::"a"((unsigned char)(div >> 8)),"Nd"((unsigned short)0x42));
    unsigned char tmp;
    __asm__ volatile("inb %1, %0":"=a"(tmp):"Nd"((unsigned short)0x61));
    __asm__ volatile("outb %0, %1"::"a"((unsigned char)(tmp | 3)),"Nd"((unsigned short)0x61));
    kernel_delay_ms(ms);
    __asm__ volatile("outb %0, %1"::"a"((unsigned char)(tmp & 0xFC)),"Nd"((unsigned short)0x61));
}

static void py_num_to_str(int v, char* out)
{
    int l = 0, neg = 0;
    if (v < 0) { neg = 1; v = -v; }
    if (v == 0) out[l++] = '0';
    else while (v > 0 && l < 12) { out[l++] = (char)('0' + (v % 10)); v /= 10; }
    if (neg) out[l++] = '-';
    for (int i = 0; i < l / 2; i++) { char t = out[i]; out[i] = out[l - 1 - i]; out[l - 1 - i] = t; }
    out[l] = 0;
}

static int py_streq(const char* a, const char* b)
{
    int i = 0;
    while (a[i] && b[i]) { if (a[i] != b[i]) return 0; i++; }
    return a[i] == b[i];
}

static int py_starts(const char* s, const char* pfx)
{
    int i = 0;
    while (pfx[i]) { if (s[i] != pfx[i]) return 0; i++; }
    return 1;
}

static void py_strcpy(char* dst, const char* src, int max_len)
{
    int i = 0;
    while (src[i] && i < max_len - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void py_load_demo(int which)
{
    for (int r = 0; r < PY_MAX_LINES; r++)
        for (int c = 0; c < PY_LINE_LEN; c++) py_code[r][c] = 0;

    const char* demo_pygame[] = {
        "# LOTOS PYTHON + PYGAME + LOTOS_SHELL (F1 = Pelna rozpiska funkcji)",
        "import pygame",
        "import lotos_shell",
        "",
        "screen = pygame.display.set_mode((1024, 768))",
        "lotos_shell.beep(660, 60)",
        "x = 480",
        "y = 350",
        "score = 0",
        "",
        "while True:",
        "    screen.fill((12, 20, 38))",
        "    pygame.draw.rect(screen, (0, 85, 170), (0, 0, 1024, 36))",
        "    pygame.draw.text(16, 10, \"PYTHON PYGAME 60FPS | [WASD/Strzalki] Ruch | [B] Dzwiek | [ESC] Koniec\", (255, 255, 0))",
        "    pygame.draw.text(820, 10, \"PUNKTY: \" + str(score), (0, 255, 128))",
        "    if pygame.key.pressed(\"LEFT\") or pygame.key.pressed(\"A\"):",
        "        x = x - 8",
        "    if pygame.key.pressed(\"RIGHT\") or pygame.key.pressed(\"D\"):",
        "        x = x + 8",
        "    if pygame.key.pressed(\"UP\") or pygame.key.pressed(\"W\"):",
        "        y = y - 8",
        "    if pygame.key.pressed(\"DOWN\") or pygame.key.pressed(\"S\"):",
        "        y = y + 8",
        "    if pygame.key.pressed(\"B\"):",
        "        lotos_shell.beep(880, 30)",
        "        score = score + 10",
        "    if pygame.key.pressed(\"ESC\"):",
        "        break",
        "    pygame.draw.circle(screen, (0, 255, 136), (x, y), 24)",
        "    pygame.draw.rect(screen, (255, 170, 0), (200, 500, 624, 16))",
        "    pygame.time.wait(16)"
    };

    const char* demo_shell[] = {
        "# DEMO BIBLIOTEKI LOTOS_SHELL (Komendy LOTOS OS + Pliki FAT32)",
        "import lotos_shell",
        "",
        "print(\"=== TEST PYTHON + LOTOS SHELL ===\")",
        "print(\"CPU: \" + lotos_shell.cpu())",
        "print(\"IP : \" + lotos_shell.ip())",
        "lotos_shell.write_file(\"PYTEST.TXT\", \"Zapisano z Pythona w LOTOS OS!\")",
        "dane = lotos_shell.read_file(\"PYTEST.TXT\")",
        "print(\"Odczyt z dysku C: -> \" + dane)",
        "for i in range(1, 6):",
        "    print(\"Petla Python nr: \" + str(i))",
        "    lotos_shell.beep(300 + i * 100, 40)",
        "lotos_shell.msgbox(\"LOTOS PYTHON\", \"Skrypt zakonczony! Nacisnij dowolny klawisz.\")"
    };

    const char** src = (which == 1) ? demo_shell : demo_pygame;
    int cnt = (which == 1) ? (int)(sizeof(demo_shell)/sizeof(demo_shell[0])) : (int)(sizeof(demo_pygame)/sizeof(demo_pygame[0]));
    for (int i = 0; i < cnt && i < PY_MAX_LINES; i++)
        py_strcpy(py_code[i], src[i], PY_LINE_LEN);
}

static PyVar* py_get_var(const char* name, int create)
{
    for (int i = 0; i < PY_MAX_VARS; i++)
        if (py_vars[i].used && py_streq(py_vars[i].name, name)) return &py_vars[i];
    if (!create) return 0;
    for (int i = 0; i < PY_MAX_VARS; i++) {
        if (!py_vars[i].used) {
            py_vars[i].used = 1;
            py_vars[i].is_str = 0;
            py_vars[i].is_list = 0;
            py_vars[i].ival = 0;
            py_vars[i].sval[0] = 0;
            py_vars[i].list_idx = -1;
            py_strcpy(py_vars[i].name, name, 24);
            return &py_vars[i];
        }
    }
    return 0;
}

static const char* py_skip_ws(const char* p)
{
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

static int py_eval_int(const char** pp);
static void py_eval_str(const char** pp, char* out, int max_out);

static int py_key_code_from_name(const char* kn)
{
    if (py_streq(kn, "ESC") || py_streq(kn, "ESCAPE")) return -1;
    if (py_streq(kn, "SPACE") || py_streq(kn, "SPACJA")) return 0x39;
    if (py_streq(kn, "UP") || py_streq(kn, "GORA")) return 0x48;
    if (py_streq(kn, "DOWN") || py_streq(kn, "DOL")) return 0x50;
    if (py_streq(kn, "LEFT") || py_streq(kn, "LEWO")) return 0x4B;
    if (py_streq(kn, "RIGHT") || py_streq(kn, "PRAWO")) return 0x4D;
    if (py_streq(kn, "W") || py_streq(kn, "w")) return 0x11;
    if (py_streq(kn, "S") || py_streq(kn, "s")) return 0x1F;
    if (py_streq(kn, "A") || py_streq(kn, "a")) return 0x1E;
    if (py_streq(kn, "D") || py_streq(kn, "d")) return 0x20;
    if (py_streq(kn, "Q") || py_streq(kn, "q")) return 0x10;
    if (py_streq(kn, "E") || py_streq(kn, "e")) return 0x12;
    if (py_streq(kn, "B") || py_streq(kn, "b")) return 0x30;
    if (py_streq(kn, "Z") || py_streq(kn, "z")) return 0x2C;
    if (py_streq(kn, "X") || py_streq(kn, "x")) return 0x2D;
    if (py_streq(kn, "ENTER") || py_streq(kn, "RETURN")) return 0x1C;
    return 0;
}

static int py_esc_pressed = 0;

static int py_is_ident_char(char ch, int first)
{
    if (ch >= 'a' && ch <= 'z') return 1;
    if (ch >= 'A' && ch <= 'Z') return 1;
    if (ch == 95) return 1;
    if (!first && ch >= '0' && ch <= '9') return 1;
    return 0;
}

static int py_eval_factor(const char** pp)
{
    const char* p = py_skip_ws(*pp);
    int neg = 0;
    if (*p == '-') { neg = 1; p = py_skip_ws(p + 1); }

    int val = 0;
    if (*p == '(') {
        p++;
        val = py_eval_int(&p);
        p = py_skip_ws(p);
        if (*p == ')') p++;
    } else if (*p == '0' && (p[1] == 'x' || p[1] == 'X')) {
        p += 2;
        while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')) {
            int d = (*p >= '0' && *p <= '9') ? (*p - '0') : ((*p >= 'a' && *p <= 'f') ? (*p - 'a' + 10) : (*p - 'A' + 10));
            val = (val << 4) | d;
            p++;
        }
    } else if (*p >= '0' && *p <= '9') {
        while (*p >= '0' && *p <= '9') { val = val * 10 + (*p - '0'); p++; }
    } else if (py_starts(p, "True")) {
        val = 1; p += 4;
    } else if (py_starts(p, "False")) {
        val = 0; p += 5;
    } else if (py_starts(p, "pygame.key.pressed(")) {
        p += 19;
        char kn[24]; py_eval_str(&p, kn, 24);
        p = py_skip_ws(p); if (*p == ')') p++;
        int sc = py_key_code_from_name(kn);
        if (sc == -1) val = py_esc_pressed ? 1 : 0;
        else if (sc > 0 && sc < 128) val = sh_key_down[sc] ? 1 : 0;
    } else if (py_starts(p, "pygame.mouse.x()")) {
        p += 16; pt_mouse_poll(); val = pt_mx;
    } else if (py_starts(p, "pygame.mouse.y()")) {
        p += 16; pt_mouse_poll(); val = pt_my;
    } else if (py_starts(p, "pygame.mouse.btn()")) {
        p += 18; pt_mouse_poll(); val = pt_mbtn;
    } else if (py_starts(p, "rnd(")) {
        p += 4;
        int a = py_eval_int(&p);
p = py_skip_ws(p); if (*p == ',') p++;
int b = py_eval_int(&p);
p = py_skip_ws(p); if (*p == ')') p++;
val = py_rand(a, b);
} else if (py_starts(p, "abs(")) {
p += 4;
val = py_eval_int(&p); if (val < 0) val = -val;
p = py_skip_ws(p); if (*p == ')') p++;
} else if (py_starts(p, "len(")) {
p += 4;
p = py_skip_ws(p);
char vn[24]; int vi = 0;
while (py_is_ident_char(*p, vi == 0) && vi < 23) vn[vi++] = *p++;
vn[vi] = 0;
PyVar* v = py_get_var(vn, 0);
if (v && v->is_list && v->list_idx >= 0) val = py_list_len[v->list_idx];
else if (v && v->is_str) { int l = 0; while (v->sval[l]) l++; val = l; }
p = py_skip_ws(p); if (*p == ')') p++;
} else if (py_is_ident_char(*p, 1)) {
char vn[24]; int vi = 0;
while (py_is_ident_char(*p, vi == 0) && vi < 23) vn[vi++] = *p++;
vn[vi] = 0;
p = py_skip_ws(p);
PyVar* v = py_get_var(vn, 0);
if (*p == '[' && v && v->is_list && v->list_idx >= 0) {
p++;
int idx = py_eval_int(&p);
p = py_skip_ws(p); if (*p == ']') p++;
if (idx >= 0 && idx < py_list_len[v->list_idx]) val = py_lists[v->list_idx][idx];
} else if (v) {
val = v->ival;
}
}
*pp = p;
return neg ? -val : val;
}
static int py_eval_term(const char** pp)
{
int v = py_eval_factor(pp);
while (1) {
const char* p = py_skip_ws(*pp);
if (*p == '*') { p++; v *= py_eval_factor(&p); *pp = p; }
else if (*p == '/' && p[1] == '/') { p += 2; int d = py_eval_factor(&p); v = d ? (v / d) : 0; *pp = p; }
else if (*p == '/') { p++; int d = py_eval_factor(&p); v = d ? (v / d) : 0; *pp = p; }
else if (*p == '%') { p++; int d = py_eval_factor(&p); v = d ? (v % d) : 0; *pp = p; }
else break;
}
return v;
}
static int py_eval_arith(const char** pp)
{
int v = py_eval_term(pp);
while (1) {
const char* p = py_skip_ws(*pp);
if (*p == '+') { p++; v += py_eval_term(&p); *pp = p; }
else if (*p == '-') { p++; v -= py_eval_term(&p); *pp = p; }
else break;
}
return v;
}
static int py_eval_cmp(const char** pp)
{
int a = py_eval_arith(pp);
const char* p = py_skip_ws(*pp);
if (p[0] == '=' && p[1] == '=') { p += 2; int b = py_eval_arith(&p); *pp = p; return a == b; }
if (p[0] == '!' && p[1] == '=') { p += 2; int b = py_eval_arith(&p); *pp = p; return a != b; }
if (p[0] == '<' && p[1] == '=') { p += 2; int b = py_eval_arith(&p); *pp = p; return a <= b; }
if (p[0] == '>' && p[1] == '=') { p += 2; int b = py_eval_arith(&p); *pp = p; return a >= b; }
if (p[0] == '<') { p += 1; int b = py_eval_arith(&p); *pp = p; return a < b; }
if (p[0] == '>') { p += 1; int b = py_eval_arith(&p); *pp = p; return a > b; }
return a;
}
static int py_eval_int(const char** pp)
{
const char* p = py_skip_ws(*pp);
if (py_starts(p, "not ")) { p += 4; int v = !py_eval_cmp(&p); *pp = p; return v; }
int v = py_eval_cmp(&p);
while (1) {
p = py_skip_ws(p);
if (py_starts(p, "and ")) { p += 4; int r = py_eval_cmp(&p); v = (v && r) ? 1 : 0; }
else if (py_starts(p, "or ")) { p += 3; int r = py_eval_cmp(&p); v = (v || r) ? 1 : 0; }
else break;
}
*pp = p;
return v;
}
static void py_eval_str(const char** pp, char* out, int max_out)
{
int pos = 0;
out[0] = 0;
while (1) {
const char* p = py_skip_ws(*pp);
if (*p == 34 || *p == 39) {
char q = *p++;
while (*p && *p != q && pos < max_out - 1) out[pos++] = *p++;
if (*p == q) p++;
out[pos] = 0;
} else if (py_starts(p, "str(")) {
p += 4;
int val = py_eval_int(&p);
p = py_skip_ws(p); if (*p == ')') p++;
char nb[16]; py_num_to_str(val, nb);
for (int i = 0; nb[i] && pos < max_out - 1; i++) out[pos++] = nb[i];
out[pos] = 0;
} else if (py_starts(p, "lotos_shell.ip()")) {
p += 16;
char ips[20]; net_format_ip(net_my_ip, ips);
for (int i = 0; ips[i] && pos < max_out - 1; i++) out[pos++] = ips[i];
out[pos] = 0;
} else if (py_starts(p, "lotos_shell.cpu()")) {
p += 17;
const char* cs = "x86 IA-32 Pentium TSC";
for (int i = 0; cs[i] && pos < max_out - 1; i++) out[pos++] = cs[i];
out[pos] = 0;
} else if (py_starts(p, "lotos_shell.mem()")) {
p += 17;
const char* ms = "FAT32 + 1024x768x32 LFB";
for (int i = 0; ms[i] && pos < max_out - 1; i++) out[pos++] = ms[i];
out[pos] = 0;
} else if (py_starts(p, "lotos_shell.read_file(")) {
p += 22;
char fn[20]; py_eval_str(&p, fn, 20);
p = py_skip_ws(p); if (*p == ')') p++;
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
static unsigned char rbuf[128]; unsigned int rsz = 0;
if (fat32_read_file(&global_vol, fn, rbuf, 60, &rsz)) {
for (unsigned int i = 0; i < rsz && pos < max_out - 1; i++)
if (rbuf[i] >= 32 && rbuf[i] <= 126) out[pos++] = (char)rbuf[i];
}
out[pos] = 0;
} else if (py_is_ident_char(*p, 1)) {
char vn[24]; int vi = 0;
while (py_is_ident_char(*p, vi == 0) && vi < 23) vn[vi++] = *p++;
vn[vi] = 0;
PyVar* v = py_get_var(vn, 0);
if (v && v->is_str) {
for (int i = 0; v->sval[i] && pos < max_out - 1; i++) out[pos++] = v->sval[i];
} else if (v) {
char nb[16]; py_num_to_str(v->ival, nb);
for (int i = 0; nb[i] && pos < max_out - 1; i++) out[pos++] = nb[i];
}
out[pos] = 0;
} else {
break;
}
p = py_skip_ws(p);
if (*p == '+') { p++; *pp = p; }
else { *pp = p; break; }
}
}
static unsigned int py_parse_rgb(const char** pp)
{
const char* p = py_skip_ws(*pp);
if (*p == '(') {
p++;
int r = py_eval_int(&p); p = py_skip_ws(p); if (*p == ',') p++;
int g = py_eval_int(&p); p = py_skip_ws(p); if (*p == ',') p++;
int b = py_eval_int(&p); p = py_skip_ws(p); if (*p == ')') p++;
*pp = p;
return ((unsigned int)(r & 255) << 16) | ((unsigned int)(g & 255) << 8) | (unsigned int)(b & 255);
}
unsigned int c = (unsigned int)py_eval_int(&p);
*pp = p;
return c;
}
static int py_line_indent(const char* line)
{
int ind = 0;
while (line[ind] == ' ') ind++;
return ind;
}
static int py_is_blank_or_comment(const char* line)
{
const char* p = py_skip_ws(line);
return (*p == 0 || *p == '#');
}
static int py_find_block_end(int start_line, int base_indent)
{
int ln = start_line + 1;
while (ln < PY_MAX_LINES) {
if (!py_is_blank_or_comment(py_code[ln])) {
if (py_line_indent(py_code[ln]) <= base_indent) break;
}
ln++;
}
return ln;
}
static void py_exec_shell_cmd(const char* cmd)
{
if (py_streq(cmd, "clear") || py_streq(cmd, "cls")) {
tex2d_cls(0x000A101E);
py_console_y = 20;
} else if (py_streq(cmd, "ipconfig") || py_streq(cmd, "ip")) {
char ips[20]; net_format_ip(net_my_ip, ips);
draw_string(24, py_console_y, "LOTOS IPv4:", 0x0000FFFF);
draw_string(130, py_console_y, ips, 0x0000FF00);
py_console_y += 22;
} else if (py_streq(cmd, "memory") || py_streq(cmd, "mem")) {
draw_string(24, py_console_y, "RAM LFB: 1024x768x32 | FAT32: AKTYWNY", 0x0000FF88);
py_console_y += 22;
} else if (py_streq(cmd, "cpu")) {
draw_string(24, py_console_y, "CPU: Intel x86 IA-32 (TSC Timer)", 0x0000FF88);
py_console_y += 22;
} else {
draw_string(24, py_console_y, "[LOTOS SHELL EXEC]:", 0x00FFAA00);
draw_string(210, py_console_y, cmd, 0x00FFFFFF);
py_console_y += 22;
}
}
static void py_run_program(void)
{
for (int i = 0; i < PY_MAX_VARS; i++) py_vars[i].used = 0;
for (int i = 0; i < PY_MAX_FUNCS; i++) py_funcs[i].used = 0;
for (int i = 0; i < PY_MAX_LISTS; i++) py_list_len[i] = 0;
for (int i = 0; i < 128; i++) sh_key_down[i] = 0;
py_esc_pressed = 0;
py_console_y = 54;
tex2d_cls(0x000A101E);
tex2d_rect(0, 0, 1024, 34, 0x000055AA);
draw_string(16, 9, "LOTOS PYTHON RUNTIME | [ESC] Zatrzymaj program", 0x00FFFF00);
int fcnt = 0;
for (int i = 0; i < PY_MAX_LINES && fcnt < PY_MAX_FUNCS; i++) {
const char* p = py_skip_ws(py_code[i]);
if (py_starts(p, "def ")) {
py_funcs[fcnt].used = 1;
py_funcs[fcnt].start_line = i;
py_funcs[fcnt].indent = py_line_indent(py_code[i]);
p += 4;
int ni = 0;
while (*p && *p != '(' && ni < 23) py_funcs[fcnt].name[ni++] = *p++;
py_funcs[fcnt].name[ni] = 0;
if (*p == '(') p++;
p = py_skip_ws(p);
int pi = 0;
while (*p && *p != ')' && pi < 23) py_funcs[fcnt].param[pi++] = *p++;
py_funcs[fcnt].param[pi] = 0;
fcnt++;
}
}
int loop_line[16], loop_type[16], loop_var_idx[16], loop_end[16], loop_sp = 0;
int call_ret[16], call_sp = 0;
int pc = 0, steps = 0, used_pygame = 0;
while (pc < PY_MAX_LINES) {
char k = 0;
while ((k = sh_get_char()) != 0) {
if (k == 27) { py_esc_pressed = 1; break; }
}
if (py_esc_pressed) break;
if (++steps > 250000) break;
if (py_is_blank_or_comment(py_code[pc])) {
pc++;
} else {
int ind = py_line_indent(py_code[pc]);
if (loop_sp > 0 && ind <= py_line_indent(py_code[loop_line[loop_sp - 1]])) {
int top = loop_sp - 1;
if (loop_type[top] == 1) {
pc = loop_line[top];
continue;
} else if (loop_type[top] == 2) {
PyVar* fv = &py_vars[loop_var_idx[top]];
fv->ival++;
if (fv->ival < loop_end[top]) {
pc = loop_line[top] + 1;
continue;
} else {
loop_sp--;
}
}
}
if (call_sp > 0 && ind <= py_line_indent(py_code[call_ret[call_sp - 1] - 1])) {
pc = call_ret[--call_sp];
continue;
}
const char* p = py_skip_ws(py_code[pc]);
if (py_starts(p, "import ")) {
pc++;
} else if (py_starts(p, "def ")) {
pc = py_find_block_end(pc, ind);
} else if (py_starts(p, "return")) {
if (call_sp > 0) pc = call_ret[--call_sp];
else break;
} else if (py_starts(p, "break")) {
if (loop_sp > 0) {
int lline = loop_line[--loop_sp];
pc = py_find_block_end(lline, py_line_indent(py_code[lline]));
} else pc++;
} else if (py_starts(p, "continue")) {
if (loop_sp > 0) pc = loop_line[loop_sp - 1];
else pc++;
} else if (py_starts(p, "if ") || py_starts(p, "elif ")) {
p += (p[0] == 'i') ? 3 : 5;
int cond = py_eval_int(&p);
if (cond) pc++;
else pc = py_find_block_end(pc, ind);
} else if (py_starts(p, "else:")) {
pc = py_find_block_end(pc, ind);
} else if (py_starts(p, "while ")) {
p += 6;
int cond = py_eval_int(&p);
if (cond) {
if (loop_sp == 0 || loop_line[loop_sp - 1] != pc) {
if (loop_sp < 16) {
loop_line[loop_sp] = pc;
loop_type[loop_sp] = 1;
loop_sp++;
}
}
pc++;
} else {
if (loop_sp > 0 && loop_line[loop_sp - 1] == pc) loop_sp--;
pc = py_find_block_end(pc, ind);
}
} else if (py_starts(p, "for ")) {
p += 4;
char vn[24]; int vi = 0;
while (*p && *p != ' ' && vi < 23) vn[vi++] = *p++;
vn[vi] = 0;
p = py_skip_ws(p);
if (py_starts(p, "in range(")) {
p += 9;
int a = py_eval_int(&p), b = a;
p = py_skip_ws(p);
if (*p == ',') { p++; b = py_eval_int(&p); }
else { a = 0; }
PyVar* fv = py_get_var(vn, 1);
if (fv) { fv->is_str = 0; fv->ival = a; }
if (a < b && loop_sp < 16) {
loop_line[loop_sp] = pc;
loop_type[loop_sp] = 2;
loop_var_idx[loop_sp] = (int)(fv - py_vars);
loop_end[loop_sp] = b;
loop_sp++;
pc++;
} else {
pc = py_find_block_end(pc, ind);
}
} else pc++;
} else if (py_starts(p, "print(")) {
p += 6;
char msg[80]; py_eval_str(&p, msg, 80);
if (py_console_y > 720) { tex2d_rect(0, 40, 1024, 728, 0x000A101E); py_console_y = 54; }
draw_string(24, py_console_y, msg, 0x0000FF00);
py_console_y += 22;
pc++;
} else if (py_starts(p, "pygame.init()") || py_starts(p, "pygame.display.flip()")) {
used_pygame = 1;
pc++;
} else if (py_starts(p, "screen.fill(")) {
used_pygame = 1;
p += 12;
unsigned int col = py_parse_rgb(&p);
tex2d_cls(col);
pc++;
} else if (py_starts(p, "pygame.draw.rect(")) {
used_pygame = 1;
p += 17;
while (*p && *p != ',') p++;
if (*p == ',') p++;
unsigned int col = py_parse_rgb(&p);
p = py_skip_ws(p); if (*p == ',') p++;
p = py_skip_ws(p); if (*p == '(') p++;
int rx = py_eval_int(&p); p = py_skip_ws(p); if (*p == ',') p++;
int ry = py_eval_int(&p); p = py_skip_ws(p); if (*p == ',') p++;
int rw = py_eval_int(&p); p = py_skip_ws(p); if (*p == ',') p++;
int rh = py_eval_int(&p);
tex2d_rect(rx, ry, rw, rh, col);
pc++;
} else if (py_starts(p, "pygame.draw.circle(")) {
used_pygame = 1;
p += 19;
while (*p && *p != ',') p++;
if (*p == ',') p++;
unsigned int col = py_parse_rgb(&p);
p = py_skip_ws(p); if (*p == ',') p++;
p = py_skip_ws(p); if (*p == '(') p++;
int cx = py_eval_int(&p); p = py_skip_ws(p); if (*p == ',') p++;
int cy = py_eval_int(&p); p = py_skip_ws(p); if (*p == ')') p++;
p = py_skip_ws(p); if (*p == ',') p++;
int rad = py_eval_int(&p);
for (int dy = -rad; dy <= rad; dy++) {
for (int dx = -rad; dx <= rad; dx++) {
if (dx * dx + dy * dy <= rad * rad)
tex2d_rect(cx + dx, cy + dy, 1, 1, col);
}
}
pc++;
} else if (py_starts(p, "pygame.draw.line(")) {
used_pygame = 1;
p += 17;
while (*p && *p != ',') p++;
if (*p == ',') p++;
unsigned int col = py_parse_rgb(&p);
p = py_skip_ws(p); if (*p == ',') p++;
p = py_skip_ws(p); if (*p == '(') p++;
int x1 = py_eval_int(&p); p = py_skip_ws(p); if (*p == ',') p++;
int y1 = py_eval_int(&p); p = py_skip_ws(p); if (*p == ')') p++;
p = py_skip_ws(p); if (*p == ',') p++;
p = py_skip_ws(p); if (*p == '(') p++;
int x2 = py_eval_int(&p); p = py_skip_ws(p); if (*p == ',') p++;
int y2 = py_eval_int(&p);
int dx = x2 - x1, dy = y2 - y1;
int st = (dx < 0 ? -dx : dx); if ((dy < 0 ? -dy : dy) > st) st = (dy < 0 ? -dy : dy);
if (st < 1) st = 1;
for (int i = 0; i <= st; i++)
tex2d_rect(x1 + (dx * i) / st, y1 + (dy * i) / st, 2, 2, col);
pc++;
} else if (py_starts(p, "pygame.draw.text(")) {
used_pygame = 1;
p += 17;
int tx = py_eval_int(&p); p = py_skip_ws(p); if (*p == ',') p++;
int ty = py_eval_int(&p); p = py_skip_ws(p); if (*p == ',') p++;
char txt[64]; py_eval_str(&p, txt, 64);
p = py_skip_ws(p); if (*p == ',') p++;
unsigned int col = py_parse_rgb(&p);
draw_string(tx, ty, txt, col);
pc++;
} else if (py_starts(p, "pygame.time.wait(")) {
used_pygame = 1;
p += 17;
int ms = py_eval_int(&p);
if (ms > 0) kernel_delay_ms((unsigned int)ms);
pc++;
} else if (py_starts(p, "lotos_shell.beep(")) {
p += 17;
int f = py_eval_int(&p); p = py_skip_ws(p); if (*p == ',') p++;
int ms = py_eval_int(&p);
py_beep((unsigned int)f, (unsigned int)ms);
pc++;
} else if (py_starts(p, "lotos_shell.cmd(")) {
p += 16;
char cmd[64]; py_eval_str(&p, cmd, 64);
py_exec_shell_cmd(cmd);
pc++;
} else if (py_starts(p, "lotos_shell.write_file(")) {
p += 23;
char fn[20], txt[64];
py_eval_str(&p, fn, 20); p = py_skip_ws(p); if (*p == ',') p++;
py_eval_str(&p, txt, 64);
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
int l = 0; while (txt[l]) l++;
fat32_write_file(&global_vol, fn, (const unsigned char*)txt, (unsigned int)l);
pc++;
} else if (py_starts(p, "lotos_shell.msgbox(")) {
p += 19;
char t1[48], t2[64];
py_eval_str(&p, t1, 48); p = py_skip_ws(p); if (*p == ',') p++;
py_eval_str(&p, t2, 64);
tex2d_rect(212, 290, 600, 140, 0x00142038);
tex2d_rect(212, 290, 600, 32, 0x000055AA);
draw_string(230, 298, t1, 0x00FFFF00);
draw_string(230, 345, t2, 0x00FFFFFF);
draw_string(230, 395, "[Nacisnij dowolny klawisz...]", 0x0000FF88);
while (sh_get_char() == 0) kernel_delay_ms(10);
pc++;
} else {
char lhs[24]; int li = 0;
while (py_is_ident_char(*p, li == 0) && li < 23) lhs[li++] = *p++;
lhs[li] = 0;
p = py_skip_ws(p);
if (*p == '(' && li > 0) {
p++;
int arg = py_eval_int(&p);
int jumped = 0;
for (int fi = 0; fi < fcnt; fi++) {
if (py_streq(py_funcs[fi].name, lhs) && call_sp < 16) {
if (py_funcs[fi].param[0]) {
PyVar* pv = py_get_var(py_funcs[fi].param, 1);
if (pv) { pv->is_str = 0; pv->ival = arg; }
}
call_ret[call_sp++] = pc + 1;
pc = py_funcs[fi].start_line + 1;
jumped = 1;
break;
}
}
if (!jumped) pc++;
} else if (*p == '=') {
p = py_skip_ws(p + 1);
if (py_starts(p, "pygame.display.set_mode")) {
used_pygame = 1;
tex2d_cls(0x00000000);
} else if (*p == '[') {
p++;
PyVar* v = py_get_var(lhs, 1);
int lidx = -1;
for (int k_i = 0; k_i < PY_MAX_LISTS; k_i++) if (py_list_len[k_i] == 0) { lidx = k_i; break; }
if (v && lidx != -1) {
v->is_list = 1; v->is_str = 0; v->list_idx = lidx;
while (*p && *p != ']' && py_list_len[lidx] < PY_LIST_CAP) {
py_lists[lidx][py_list_len[lidx]++] = py_eval_int(&p);
p = py_skip_ws(p); if (*p == ',') p++;
}
}
} else if (*p == 34 || *p == 39 || py_starts(p, "str(") || py_starts(p, "lotos_shell.ip") || py_starts(p, "lotos_shell.cpu") || py_starts(p, "lotos_shell.mem") || py_starts(p, "lotos_shell.read_file")) {
PyVar* v = py_get_var(lhs, 1);
if (v) { v->is_str = 1; v->is_list = 0; py_eval_str(&p, v->sval, 64); }
} else {
PyVar* v = py_get_var(lhs, 1);
if (v) { v->is_str = 0; v->is_list = 0; v->ival = py_eval_int(&p); }
}
pc++;
} else {
pc++;
}
}
}
}
if (!used_pygame && !py_esc_pressed) {
draw_string(24, 736, "[PROGRAM ZAKONCZONY - Nacisnij dowolny klawisz aby wrocic do IDE]", 0x00FFFF00);
while (sh_get_char() == 0) kernel_delay_ms(10);
}
}
static void lotos_python_help_f1(void)
{
int page = 0;
while (1) {
tex2d_cls(0x000A1020);
tex2d_rect(0, 0, 1024, 36, 0x000055AA);
draw_string(16, 10, "LOTOS PYTHON [F1] - ROZPISKA SKLADNI, PYGAME I LOTOS_SHELL", 0x00FFFF00);
draw_string(740, 10, page == 0 ? "STRONA 1/2 [SPACJA=Dalej]" : "STRONA 2/2 [SPACJA=Wstecz]", 0x0000FF88);
if (page == 0) {
draw_string(24, 52, "1. SKLADNIA JEZYKA LOTOS PYTHON (KOMPILATOR WCIEC AST):", 0x0000FFFF);
draw_string(36, 78, "- Zmienne i listy:  x = 10   |   tekst = \"LOTOS\"   |   tab = [1, 2, 3]", 0x00FFFFFF);
draw_string(36, 102, "- Warunki (wciecie): if x > 5 and y != 0:   /   elif x == 5:   /   else:", 0x00FFFFFF);
draw_string(36, 126, "- Petle:             while True:   |   for i in range(0, 10):   |   break / continue", 0x00FFFFFF);
draw_string(36, 150, "- Funkcje:           def moja_funkcja(n):   ...   return n * 2", 0x00FFFFFF);
draw_string(36, 174, "- Funkcje wbudowane: print(txt), str(n), len(tab), abs(x), rnd(min, max)", 0x00FFFFFF);
draw_string(24, 214, "2. BIBLIOTEKA PYGAME (SILNIK GRAFICZNY 1024x768 60 FPS):", 0x0000FFFF);
draw_string(36, 240, "- screen = pygame.display.set_mode((1024, 768))  -> Inicjalizuje ekran graficzny", 0x0000FF88);
draw_string(36, 264, "- screen.fill((R, G, B))                         -> Czysci ekran kolorem RGB (0..255)", 0x00FFFFFF);
draw_string(36, 288, "- pygame.draw.rect(screen, (R,G,B), (x,y,w,h))   -> Rysuje wypelniony prostokat", 0x00FFFFFF);
draw_string(36, 312, "- pygame.draw.circle(screen, (R,G,B), (x,y), r)  -> Rysuje kolo o promieniu r", 0x00FFFFFF);
draw_string(36, 336, "- pygame.draw.line(screen, (R,G,B), (x1,y1),(x2,y2)) -> Rysuje linie", 0x00FFFFFF);
draw_string(36, 360, "- pygame.draw.text(x, y, \"Napis\", (R, G, B))     -> Rysuje tekst w dowolnym miejscu", 0x00FFFFFF);
draw_string(36, 384, "- pygame.key.pressed(\"W\" / \"LEFT\" / \"SPACE\" / \"ESC\") -> Sprawdza klawisz", 0x00FFFF00);
draw_string(36, 408, "- pygame.mouse.x() / pygame.mouse.y() / pygame.mouse.btn() -> Pozycja i klik myszy", 0x00FFFFFF);
draw_string(36, 432, "- pygame.time.wait(16)                           -> Opoznienie klatki w ms (16ms=60FPS)", 0x00FFFFFF);
} else {
draw_string(24, 52, "3. BIBLIOTEKA LOTOS_SHELL (INTEGRACJA Z SYSTEMEM LOTOS OS):", 0x0000FFFF);
draw_string(36, 80, "- lotos_shell.cmd(\"clear\" / \"ipconfig\" / \"cpu\" / \"memory\")", 0x0000FF88);
draw_string(52, 102, "Wykonuje polecenie powloki systemowej LOTOS OS.", 0x00CCCCCC);
draw_string(36, 132, "- lotos_shell.beep(czestotliwosc_Hz, czas_ms)", 0x0000FF88);
draw_string(52, 154, "Generuje dzwiek na glosniku systemowym PC Speaker (np. beep(440, 100)).", 0x00CCCCCC);
draw_string(36, 184, "- lotos_shell.write_file(\"NAZWA.TXT\", \"Tresc\")", 0x0000FF88);
draw_string(52, 206, "Zapisuje dane bezposrednio na dysku twardym FAT32 (C:).", 0x00CCCCCC);
draw_string(36, 236, "- tekst = lotos_shell.read_file(\"NAZWA.TXT\")", 0x0000FF88);
draw_string(52, 258, "Odczytuje zawartosc pliku z dysku FAT32 do zmiennej tekstowej.", 0x00CCCCCC);
draw_string(36, 288, "- lotos_shell.ip()   |   lotos_shell.cpu()   |   lotos_shell.mem()", 0x0000FF88);
draw_string(52, 310, "Zwraca aktualny adres IPv4 karty sieciowej, model CPU oraz stan pamieci.", 0x00CCCCCC);
draw_string(36, 340, "- lotos_shell.msgbox(\"Tytul okna\", \"Tresc komunikatu\")", 0x0000FF88);
draw_string(52, 362, "Wyswietla systemowe okno dialogowe LOTOS OS i czeka na klawisz.", 0x00CCCCCC);
draw_string(24, 412, "4. SKROTY KLAWISZOWE W EDYTORZE LOTOS PYTHON IDE:", 0x00FFFF00);
draw_string(36, 440, "[F1] Ta rozpiska pomocy     [F5] Uruchom program     [F2] Zapisz .PY   [F3] Wczytaj .PY", 0x00FFFFFF);
draw_string(36, 464, "[F4] Wczytaj Demo Pygame    [F6] Wczytaj Demo Shell  [ESC] Wyjscie do konsoli", 0x00FFFFFF);
}
tex2d_rect(0, 732, 1024, 36, 0x00182438);
draw_string(20, 742, "[SPACJA / LEWO / PRAWO] Zmien strone   |   [ESC / F1] Powrot do edytora Python", 0x00FFFF00);
char k = 0; while ((k = sh_get_char()) == 0) kernel_delay_ms(10);
if (k == 27 || k == 0x15) break;
if (k == ' ' || k == 0x13 || k == 0x14) page = !page;
}
}
void lotos_python_ide(void)
{
if (!framebuffer) return;
if (!py_ready) { py_ready = 1; py_load_demo(0); }
int cur_r = 0, cur_c = 0, scroll_y = 0;
const char* status = "[F1] Rozpiska Pygame/Shell | [F5] Uruchom | [F2] Zapisz | [F3] Wczytaj | [F4] Demo1 | [F6] Demo2";
while (1) {
tex2d_cls(0x000C1220);
tex2d_rect(0, 0, 1024, 32, 0x00004488);
draw_string(16, 8, "LOTOS PYTHON 3.x IDE (PYGAME + LOTOS_SHELL) | Wcisnij [F1] aby otworzyc rozpiske!", 0x00FFFF00);
if (cur_r < scroll_y) scroll_y = cur_r;
if (cur_r >= scroll_y + 26) scroll_y = cur_r - 25;
for (int row = 0; row < 26; row++) {
int ln = scroll_y + row;
if (ln >= PY_MAX_LINES) break;
int y = 42 + row * 25;
if (ln == cur_r) tex2d_rect(0, y - 3, 1024, 24, 0x001A2844);
char lnum[8]; py_num_to_str(ln + 1, lnum);
draw_string(10, y, lnum, 0x00557799);
const char* line = py_code[ln];
const char* trim = py_skip_ws(line);
unsigned int col = 0x00FFFFFF;
if (*trim == '#') col = 0x0055AA66;
else if (py_starts(trim, "import ") || py_starts(trim, "def ") || py_starts(trim, "if ") ||
py_starts(trim, "elif ") || py_starts(trim, "else:") || py_starts(trim, "while ") ||
py_starts(trim, "for ") || py_starts(trim, "return") || py_starts(trim, "break")) col = 0x00FFAA00;
else if (py_starts(trim, "pygame.") || py_starts(trim, "screen.")) col = 0x0000FFFF;
else if (py_starts(trim, "lotos_shell.")) col = 0x0000FF88;
draw_string(52, y, line, col);
if (ln == cur_r) tex2d_rect(52 + cur_c * 8, y + 16, 8, 3, 0x00FFFF00);
}
tex2d_rect(0, 734, 1024, 34, 0x00182438);
draw_string(14, 743, status, 0x0000FFFF);
char k = 0; while ((k = sh_get_char()) == 0) kernel_delay_ms(10);
if (k == 27) { sh_render_screen(1); return; }
else if (k == 0x15) { lotos_python_help_f1(); }
else if (k == 0x19) { py_run_program(); status = "Wykonano program Python! [F1=Rozpiska, F5=Uruchom ponownie]"; }
else if (k == 0x18) { py_load_demo(0); cur_r = 0; cur_c = 0; status = "Zaladowano Demo Pygame 60 FPS!"; }
else if (k == 0x1A) { py_load_demo(1); cur_r = 0; cur_c = 0; status = "Zaladowano Demo biblioteki lotos_shell!"; }
else if (k == 0x11 && cur_r > 0) {
cur_r--;
int l = 0; while (py_code[cur_r][l]) l++;
if (cur_c > l) cur_c = l;
}
else if (k == 0x12 && cur_r < PY_MAX_LINES - 1) {
cur_r++;
int l = 0; while (py_code[cur_r][l]) l++;
if (cur_c > l) cur_c = l;
}
else if (k == 0x13 && cur_c > 0) cur_c--;
else if (k == 0x14) {
int l = 0; while (py_code[cur_r][l]) l++;
if (cur_c < l) cur_c++;
}
else if (k == 10 || k == 13) {
if (cur_r < PY_MAX_LINES - 1) {
int auto_ind = py_line_indent(py_code[cur_r]);
int l = 0; while (py_code[cur_r][l]) l++;
if (l > 0 && py_code[cur_r][l - 1] == ':') auto_ind += 4;
for (int r = PY_MAX_LINES - 1; r > cur_r + 1; r--)
py_strcpy(py_code[r], py_code[r - 1], PY_LINE_LEN);
for (int c = 0; c < PY_LINE_LEN; c++) py_code[cur_r + 1][c] = 0;
for (int i = 0; i < auto_ind && i < PY_LINE_LEN - 1; i++) py_code[cur_r + 1][i] = ' ';
cur_r++;
cur_c = auto_ind;
}
}
else if (k == 8) {
if (cur_c > 0) {
int l = 0; while (py_code[cur_r][l]) l++;
for (int c = cur_c - 1; c < l; c++) py_code[cur_r][c] = py_code[cur_r][c + 1];
cur_c--;
} else if (cur_r > 0) {
int prev_l = 0; while (py_code[cur_r - 1][prev_l]) prev_l++;
for (int r = cur_r; r < PY_MAX_LINES - 1; r++)
py_strcpy(py_code[r], py_code[r + 1], PY_LINE_LEN);
cur_r--;
cur_c = prev_l;
}
}
else if (k == 0x16) {
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
static char fn[16] = "GRA.PY";
if (fs_file_dialog(1, "ZAPISZ SKRYPT PYTHON (.PY)", fn)) {
static char out_buf[16000]; int p = 0;
for (int r = 0; r < PY_MAX_LINES; r++) {
int l = 0; while (py_code[r][l]) l++;
if (l > 0) {
for (int c = 0; c < l; c++) out_buf[p++] = py_code[r][c];
out_buf[p++] = '\r'; out_buf[p++] = '\n';
}
}
if (fat32_write_file(&global_vol, fn, (const unsigned char*)out_buf, (unsigned int)p))
status = "Zapisano skrypt .PY na dysku FAT32!";
}
}
else if (k == 0x17) {
if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
static char fn[16] = "GRA.PY";
if (fs_file_dialog(0, "WCZYTAJ SKRYPT PYTHON (.PY)", fn)) {
static char in_buf[16000]; unsigned int rsz = 0;
if (fat32_read_file(&global_vol, fn, (unsigned char*)in_buf, 15990, &rsz)) {
for (int r = 0; r < PY_MAX_LINES; r++)
for (int c = 0; c < PY_LINE_LEN; c++) py_code[r][c] = 0;
int r = 0, c = 0;
for (unsigned int i = 0; i < rsz && r < PY_MAX_LINES; i++) {
if (in_buf[i] == '\r') continue;
if (in_buf[i] == '\n') { r++; c = 0; continue; }
if (c < PY_LINE_LEN - 1) py_code[r][c++] = in_buf[i];
}
cur_r = 0; cur_c = 0;
status = "Wczytano skrypt Python (.PY) z dysku!";
}
}
}
else if (k >= 32 && k <= 126) {
int l = 0; while (py_code[cur_r][l]) l++;
if (l < PY_LINE_LEN - 1 && cur_c < PY_LINE_LEN - 1) {
for (int c = l; c > cur_c; c--) py_code[cur_r][c] = py_code[cur_r][c - 1];
py_code[cur_r][cur_c++] = k;
}
}
}
}
#endif
