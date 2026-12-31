#ifndef VCB_SANDBOX_H
#define VCB_SANDBOX_H

#include <stdint.h>

extern unsigned int* framebuffer;
extern unsigned int framebuffer_width;
extern unsigned int framebuffer_height;
extern unsigned int framebuffer_pitch;

void tex2d_rect(int x, int y, int w, int h, unsigned int col);
void tex2d_cls(unsigned int col);
void draw_string(int x, int y, const char* str, unsigned int col);
char sh_get_char(void);
void kernel_delay_ms(unsigned int ms);
extern MountedVolume global_vol;
void pt_mouse_enable(void);
void pt_mouse_disable(void);
int pt_mouse_poll(void);
extern int pt_mx, pt_my, pt_mbtn;

#define VCB_W 60
#define VCB_H 34
#define VCB_CELL 16

enum {
    VCB_EMPTY = 0,
    VCB_ARROW,     // Strzalka kierunkowa (przesyla impuls w kierunku dir)
    VCB_SPLIT,     // Rozdzielacz (wysyla impuls w 3 strony)
    VCB_BRIDGE,    // Mostek krzyzowy (przepuszcza impulsy na krzyz)
    VCB_BTN,       // Przycisk / Wlacznik [E lub klik]
    VCB_PULSE,     // Generator fal impulsow
    VCB_LAMP,      // Kolorowa lampka / piksel
    VCB_NOT,       // Bramka NOT
    VCB_AND,       // Bramka AND
    VCB_OR,        // Bramka OR
    VCB_XOR,       // Bramka XOR
    VCB_ROT,       // Rotator (obraca sasiednie strzalki!)
    VCB_LATCH,     // Pamiec 1-bit (zatrzask)
    VCB_SRAM_CHIP  // Blok Pamieci 256B (sekwencer / magazyn wzorow)
};

typedef struct {
    uint8_t type;
    uint8_t dir;   // 0=Prawo, 1=Dol, 2=Lewo, 3=Gora
    uint8_t state; // 0 = brak impulsu, 1..4 = kolorowy impuls energii!
    uint8_t next_state;
} VCBCell;

typedef struct {
    char magic[4];
    VCBCell grid[VCB_W][VCB_H];
    uint8_t sram_mem[256];
    int sram_gx, sram_gy, sram_active;
} __attribute__((packed)) VCBSaveFile;

static VCBSaveFile vcb_proj;

static void vcb_init_project(void)
{
    vcb_proj.magic[0] = 'V'; vcb_proj.magic[1] = 'C'; vcb_proj.magic[2] = 'B'; vcb_proj.magic[3] = '1';
    for (int x = 0; x < VCB_W; x++)
        for (int y = 0; y < VCB_H; y++)
            vcb_proj.grid[x][y] = (VCBCell){VCB_EMPTY, 0, 0, 0};
    for (int i = 0; i < 256; i++) vcb_proj.sram_mem[i] = 0;
    vcb_proj.sram_gx = -1; vcb_proj.sram_gy = -1; vcb_proj.sram_active = 0;

    // Przykladowa petla strzalek z rozdzielaczem i lampkami na start zabawy!
    vcb_proj.grid[6][8]  = (VCBCell){VCB_PULSE, 0, 1, 1};
    vcb_proj.grid[7][8]  = (VCBCell){VCB_ARROW, 0, 0, 0};
    vcb_proj.grid[8][8]  = (VCBCell){VCB_ARROW, 0, 0, 0};
    vcb_proj.grid[9][8]  = (VCBCell){VCB_SPLIT, 0, 0, 0};
    vcb_proj.grid[10][8] = (VCBCell){VCB_ARROW, 0, 0, 0};
    vcb_proj.grid[11][8] = (VCBCell){VCB_LAMP,  0, 0, 0};
    vcb_proj.grid[9][7]  = (VCBCell){VCB_ARROW, 3, 0, 0};
    vcb_proj.grid[9][6]  = (VCBCell){VCB_LAMP,  3, 0, 0};
    vcb_proj.grid[9][9]  = (VCBCell){VCB_ARROW, 1, 0, 0};
    vcb_proj.grid[9][10] = (VCBCell){VCB_LAMP,  1, 0, 0};
}

static void vcb_place_sram_256b(int gx, int gy)
{
    if (gx < 3) gx = 3;
    if (gy < 3) gy = 3;
    if (gx > VCB_W - 10) gx = VCB_W - 10;
    if (gy > VCB_H - 11) gy = VCB_H - 11;

    if (vcb_proj.sram_active) {
        for (int x = 0; x < VCB_W; x++)
            for (int y = 0; y < VCB_H; y++)
                if (vcb_proj.grid[x][y].type == VCB_SRAM_CHIP)
                    vcb_proj.grid[x][y] = (VCBCell){VCB_EMPTY, 0, 0, 0};
    }

    vcb_proj.sram_gx = gx;
    vcb_proj.sram_gy = gy;
    vcb_proj.sram_active = 1;

    for (int dx = 0; dx < 6; dx++)
        for (int dy = 0; dy < 9; dy++)
            vcb_proj.grid[gx + dx][gy + dy] = (VCBCell){VCB_SRAM_CHIP, (uint8_t)(dy * 6 + dx), 0, 0};

    // Lewa: Adres A0..A4 (0..4) + Zapis WE (6)
    for (int r = 0; r < 5; r++) {
        vcb_proj.grid[gx - 1][gy + r] = (VCBCell){VCB_ARROW, 0, 0, 0};
        vcb_proj.grid[gx - 2][gy + r] = (VCBCell){VCB_BTN,   0, 0, 0};
    }
    vcb_proj.grid[gx - 1][gy + 6] = (VCBCell){VCB_ARROW, 0, 0, 0};
    vcb_proj.grid[gx - 2][gy + 6] = (VCBCell){VCB_BTN,   0, 0, 0};

    // Prawa: Wyjscia Q0..Q7 -> Lampki
    for (int b = 0; b < 8; b++) {
        vcb_proj.grid[gx + 6][gy + b] = (VCBCell){VCB_ARROW, 0, 0, 0};
        vcb_proj.grid[gx + 7][gy + b] = (VCBCell){VCB_LAMP,  0, 0, 0};
    }
    // Gora: Wejscia D0..D3
    for (int b = 0; b < 4; b++) {
        vcb_proj.grid[gx + 1 + b][gy - 1] = (VCBCell){VCB_ARROW, 1, 0, 0};
        vcb_proj.grid[gx + 1 + b][gy - 2] = (VCBCell){VCB_BTN,   1, 0, 0};
    }
}

static int vcb_cell_pushes_to(int sx, int sy, int tx, int ty)
{
    if (sx < 0 || sx >= VCB_W || sy < 0 || sy >= VCB_H) return 0;
    VCBCell c = vcb_proj.grid[sx][sy];
    if (c.type == VCB_EMPTY || !c.state) return 0;
    int dx = tx - sx, dy = ty - sy;
    if (c.type == VCB_BTN || c.type == VCB_PULSE || c.type == VCB_BRIDGE) return 1;
    if (c.type == VCB_SPLIT) {
        int back_d = (c.dir + 2) & 3;
        if (back_d == 0 && dx == 1 && dy == 0) return 0;
        if (back_d == 1 && dx == 0 && dy == 1) return 0;
        if (back_d == 2 && dx == -1 && dy == 0) return 0;
        if (back_d == 3 && dx == 0 && dy == -1) return 0;
        return 1;
    }
    if (c.dir == 0 && dx == 1 && dy == 0) return 1;
    if (c.dir == 1 && dx == 0 && dy == 1) return 1;
    if (c.dir == 2 && dx == -1 && dy == 0) return 1;
    if (c.dir == 3 && dx == 0 && dy == -1) return 1;
    return 0;
}

static void vcb_step_sandbox(int tick)
{
    const int ox[4] = { 1, 0, -1, 0 };
    const int oy[4] = { 0, 1, 0, -1 };

    // 1. Pamiec SRAM 256B
    if (vcb_proj.sram_active) {
        int sx = vcb_proj.sram_gx, sy = vcb_proj.sram_gy;
        uint8_t addr = 0;
        for (int r = 0; r < 5; r++)
            if (vcb_proj.grid[sx - 1][sy + r].state) addr |= (uint8_t)(1U << r);
        uint8_t din = 0;
        for (int b = 0; b < 4; b++)
            if (vcb_proj.grid[sx + 1 + b][sy - 1].state) din |= (uint8_t)(1U << b);
        if (vcb_proj.grid[sx - 1][sy + 4].state) din |= (uint8_t)(din << 4);
        if (vcb_proj.grid[sx - 1][sy + 6].state) vcb_proj.sram_mem[addr] = din;
        uint8_t q = vcb_proj.sram_mem[addr];
        for (int b = 0; b < 8; b++) {
            uint8_t bitv = (q >> b) & 1U;
            vcb_proj.grid[sx + 6][sy + b].state = bitv;
            vcb_proj.grid[sx + 6][sy + b].next_state = bitv;
        }
    }

    // 2. Rotatory obracaja sasiednie strzalki co 10 klatek
    if ((tick % 10) == 0) {
        for (int x = 1; x < VCB_W - 1; x++) {
            for (int y = 1; y < VCB_H - 1; y++) {
                if (vcb_proj.grid[x][y].type == VCB_ROT) {
                    for (int d = 0; d < 4; d++) {
                        VCBCell* nb = &vcb_proj.grid[x + ox[d]][y + oy[d]];
                        if (nb->type == VCB_ARROW || nb->type == VCB_SPLIT) nb->dir = (uint8_t)((nb->dir + 1) & 3);
                    }
                }
            }
        }
    }

    // 3. Przeplyw impulsow po strzalkach i bramkach
    for (int x = 0; x < VCB_W; x++) {
        for (int y = 0; y < VCB_H; y++) {
            VCBCell* c = &vcb_proj.grid[x][y];
            if (c->type == VCB_EMPTY || c->type == VCB_SRAM_CHIP || c->type == VCB_ROT) { c->next_state = c->state; continue; }
            if (c->type == VCB_BTN) { c->next_state = c->state; continue; }
            if (c->type == VCB_PULSE) { c->next_state = (uint8_t)(((tick % 8) == 0) ? 1 : 0); continue; }

            int in_cnt = 0, any_in = 0;
            for (int d = 0; d < 4; d++) {
                int nx = x + ox[d], ny = y + oy[d];
                if (vcb_cell_pushes_to(nx, ny, x, y)) {
                    if (c->type != VCB_BRIDGE && d == c->dir) continue;
                    in_cnt++;
                    any_in = 1;
                }
            }

            if (c->type == VCB_ARROW || c->type == VCB_SPLIT || c->type == VCB_LAMP || c->type == VCB_BRIDGE) {
                c->next_state = (uint8_t)(any_in ? 1 : 0);
            } else if (c->type == VCB_NOT) {
                c->next_state = (uint8_t)(any_in ? 0 : 1);
            } else if (c->type == VCB_AND) {
                c->next_state = (uint8_t)(in_cnt >= 2 ? 1 : 0);
            } else if (c->type == VCB_OR) {
                c->next_state = (uint8_t)(in_cnt >= 1 ? 1 : 0);
            } else if (c->type == VCB_XOR) {
                c->next_state = (uint8_t)((in_cnt & 1) ? 1 : 0);
            } else if (c->type == VCB_LATCH) {
                int back_d = (c->dir + 2) & 3;
                int set_s = vcb_cell_pushes_to(x + ox[back_d], y + oy[back_d], x, y);
                int rst_s = 0;
                for (int d = 0; d < 4; d++)
                    if (d != c->dir && d != back_d && vcb_cell_pushes_to(x + ox[d], y + oy[d], x, y)) rst_s = 1;
                if (rst_s) c->next_state = 0;
                else if (set_s) c->next_state = 1;
                else c->next_state = c->state;
            }
        }
    }

    for (int x = 0; x < VCB_W; x++)
        for (int y = 0; y < VCB_H; y++)
            vcb_proj.grid[x][y].state = vcb_proj.grid[x][y].next_state;
}

static void vcb_show_help_f1(void)
{
    while (sh_get_char() != 0);
    tex2d_cls(0x00101424);
    tex2d_rect(40, 30, 944, 610, 0x00182236);
    tex2d_rect(40, 30, 944, 36, 0x000077CC);
    draw_string(60, 40, "SANDBOX STRZALEK (VCB) - ROZPISKA ZABAWY [F1]", 0x00FFFF00);

    draw_string(60, 84,  "STEROWANIE MYSZKA I KLAWIATURA:", 0x0000FFFF);
    draw_string(75, 108, "LPM (Lewy przycisk) / SPACJA : Postaw wybrana strzalke / klocek", 0x00FFFFFF);
    draw_string(75, 128, "PPM (Prawy przycisk) / X     : Usun klocek z planszy", 0x00FFFFFF);
    draw_string(75, 148, "E / Klik na Przycisk [BTN]   : Wlacz / Wylacz przycisk", 0x00FFFFFF);
    draw_string(75, 168, "R                            : Obroc kierunek strzalki / bramki", 0x00FFFFFF);
    draw_string(75, 188, "WASD / Strzalki              : Poruszanie kursorem po planszy", 0x00FFFFFF);
    draw_string(75, 208, "F5 / F9                      : Zapisz / Wczytaj swoj swiat (CIRCUIT.VCB)", 0x0000FF88);

draw_string(60, 244, "KLOCKI DO ZABAWY I BRAMKI (Klawisze 1..9, 0, L, M):", 0x0000FFFF);
draw_string(75, 268, "[1] ARROW (Strzalka)  : Popycha impuls energii w kierunku grotu", 0x00CCCCCC);
draw_string(75, 288, "[2] SPLIT (Rozdziel.) : Rozdziela impuls na 3 strony naraz", 0x00CCCCCC);
draw_string(75, 308, "[3] BRIDGE (Mostek)   : Pozwala skrzyzowac dwa tory strzalek", 0x00CCCCCC);
draw_string(75, 328, "[4] BTN (Przycisk)    : Reczny wlacznik impulsu", 0x00CCCCCC);
draw_string(75, 348, "[5] PULSE (Generator) : Wysyla rytmiczne fale impulsow", 0x00CCCCCC);
draw_string(75, 368, "[6] LAMP (Lampka)     : Kolorowy piksel - swieci gdy trafi w niego impuls", 0x00CCCCCC);
draw_string(75, 388, "[7] NOT | [8] AND | [9] OR | [0] XOR : Bramki reagujace na impulsy", 0x00CCCCCC);
draw_string(75, 408, "[R] ROTATOR (w pasku) : Automatycznie obraca sasiednie strzalki w kolko!", 0x00CCCCCC);
draw_string(75, 428, "[L] LATCH (Pamiec 1b) : Zapamietuje impuls z tylu, kasuje z boku", 0x00CCCCCC);
draw_string(60, 464, "DUZY BLOK PAMIECI: SRAM 256B [Klawisz M]:", 0x00FFFF00);
draw_string(75, 488, "- Magazyn na 256 wzorow (komorki 0..255) z lampkami wyjsciowymi!", 0x00FFFFFF);
draw_string(75, 508, "- Lewa: Wybor komorki A0..A4 + Zapis WE | Gora: Dane D0..D3 | Prawa: Lampki", 0x0000FF88);
draw_string(60, 588, "Nacisnij dowolny klawisz, aby wrocic do piaskownicy...", 0x00FFFF00);
while (sh_get_char() == 0) kernel_delay_ms(10);
while (sh_get_char() != 0);
}
static void vcb_draw_cell(int gx, int gy, int is_cur)
{
int px = 32 + gx * VCB_CELL;
int py = 46 + gy * VCB_CELL;
VCBCell c = vcb_proj.grid[gx][gy];
unsigned int bg = ((gx + gy) & 1) ? 0x00141A26 : 0x0018202E;
tex2d_rect(px, py, VCB_CELL, VCB_CELL, bg);
if (c.type == VCB_ARROW) {
unsigned int acol = c.state ? 0x00FFFF00 : 0x0022AADD;
tex2d_rect(px + 2, py + 2, 12, 12, 0x00102234);
if (c.dir == 0) { tex2d_rect(px + 3, py + 6, 7, 4, acol); tex2d_rect(px + 9, py + 4, 4, 8, acol); }
else if (c.dir == 1) { tex2d_rect(px + 6, py + 3, 4, 7, acol); tex2d_rect(px + 4, py + 9, 8, 4, acol); }
else if (c.dir == 2) { tex2d_rect(px + 6, py + 6, 7, 4, acol); tex2d_rect(px + 3, py + 4, 4, 8, acol); }
else { tex2d_rect(px + 6, py + 6, 4, 7, acol); tex2d_rect(px + 4, py + 3, 8, 4, acol); }
} else if (c.type == VCB_SPLIT) {
unsigned int scol = c.state ? 0x0000FF88 : 0x00188855;
tex2d_rect(px + 2, py + 2, 12, 12, scol);
tex2d_rect(px + 5, py + 5, 6, 6, 0x00FFFFFF);
} else if (c.type == VCB_BRIDGE) {
unsigned int bcol = c.state ? 0x0000FFFF : 0x00667788;
tex2d_rect(px + 1, py + 6, 14, 4, bcol);
tex2d_rect(px + 6, py + 1, 4, 14, bcol);
} else if (c.type == VCB_BTN) {
tex2d_rect(px + 2, py + 2, 12, 12, 0x00333B48);
tex2d_rect(px + 4, py + 4, 8, 8, c.state ? 0x0000FF44 : 0x00DD2222);
} else if (c.type == VCB_PULSE) {
tex2d_rect(px + 2, py + 2, 12, 12, 0x00381858);
tex2d_rect(px + 4, py + 4, 8, 8, c.state ? 0x00FF00FF : 0x008822AA);
} else if (c.type == VCB_LAMP) {
tex2d_rect(px + 2, py + 2, 12, 12, 0x00222630);
tex2d_rect(px + 3, py + 3, 10, 10, c.state ? 0x00FFDD00 : 0x002E3644);
} else if (c.type == VCB_ROT) {
tex2d_rect(px + 2, py + 2, 12, 12, 0x00CC6600);
tex2d_rect(px + 5, py + 5, 6, 6, 0x00FFFF00);
} else if (c.type >= VCB_NOT && c.type <= VCB_LATCH) {
unsigned int gcol = (c.type == VCB_NOT) ? 0x00BB3333 : ((c.type == VCB_AND) ? 0x002266BB : ((c.type == VCB_OR) ? 0x00228855 : ((c.type == VCB_XOR) ? 0x008844BB : 0x00AA7722)));
tex2d_rect(px + 1, py + 1, 14, 14, gcol);
tex2d_rect(px + 3, py + 3, 10, 10, c.state ? 0x0000FF88 : 0x00141C24);
if (c.dir == 0) tex2d_rect(px + 12, py + 6, 4, 4, 0x00FFFF00);
else if (c.dir == 1) tex2d_rect(px + 6, py + 12, 4, 4, 0x00FFFF00);
else if (c.dir == 2) tex2d_rect(px, py + 6, 4, 4, 0x00FFFF00);
else tex2d_rect(px + 6, py, 4, 4, 0x00FFFF00);
} else if (c.type == VCB_SRAM_CHIP) {
tex2d_rect(px, py, VCB_CELL, VCB_CELL, 0x0010141C);
if (c.dir == 0 || c.dir == 5) tex2d_rect(px + 4, py + 4, 8, 8, 0x00446688);
}
if (is_cur) {
tex2d_rect(px, py, VCB_CELL, 2, 0x00FFFF00);
tex2d_rect(px, py + VCB_CELL - 2, VCB_CELL, 2, 0x00FFFF00);
tex2d_rect(px, py, 2, VCB_CELL, 0x00FFFF00);
tex2d_rect(px + VCB_CELL - 2, py, 2, VCB_CELL, 0x00FFFF00);
}
}
void vcb_game(void)
{
if (!framebuffer) return;
vcb_init_project();
pt_mouse_enable();
int cur_x = 6, cur_y = 8;
int tool = VCB_ARROW;
uint8_t cur_dir = 0;
int tick = 0;
int prev_btn = 0;
const char* status = "SANDBOX STRZALEK | [F1] Rozpiska | [M] Pamiec SRAM 256B | [F5] Zapisz | [F9] Wczytaj";
const char* tool_names[14] = {
"GUMKA", "STRZALKA", "ROZDZIELACZ", "MOSTEK", "PRZYCISK", "GENERATOR",
"LAMPKA", "BRAMKA NOT", "BRAMKA AND", "BRAMKA OR", "BRAMKA XOR", "ROTATOR", "PAMIEC 1b", "SRAM 256B"
};
while (1) {
tick++;
vcb_step_sandbox(tick);
int mx = 0, my = 0, mbtn = 0;
pt_mouse_poll(); mx = pt_mx; my = pt_my; mbtn = pt_mbtn;
if (mx >= 32 && mx < 32 + VCB_W * VCB_CELL && my >= 46 && my < 46 + VCB_H * VCB_CELL) {
cur_x = (mx - 32) / VCB_CELL;
cur_y = (my - 46) / VCB_CELL;
if (mbtn & 1) {
if (tool == VCB_SRAM_CHIP) {
vcb_place_sram_256b(cur_x, cur_y);
status = "WSTAWIONO BLOK PAMIECI SRAM 256B!";
} else if (vcb_proj.grid[cur_x][cur_y].type == VCB_BTN && !(prev_btn & 1)) {
vcb_proj.grid[cur_x][cur_y].state ^= 1;
status = "Kliknieto przycisk!";
} else if (vcb_proj.grid[cur_x][cur_y].type != VCB_SRAM_CHIP) {
vcb_proj.grid[cur_x][cur_y] = (VCBCell){(uint8_t)tool, cur_dir, (uint8_t)(tool == VCB_BTN ? 1 : 0), 0};
}
} else if (mbtn & 2) {
if (vcb_proj.grid[cur_x][cur_y].type != VCB_SRAM_CHIP)
vcb_proj.grid[cur_x][cur_y] = (VCBCell){VCB_EMPTY, 0, 0, 0};
}
} else if ((mbtn & 1) && !(prev_btn & 1) && my >= 604 && my <= 640) {
int idx = (mx - 20) / 82;
if (idx >= 0 && idx < 12) {
int map_t[12] = { VCB_ARROW, VCB_SPLIT, VCB_BRIDGE, VCB_BTN, VCB_PULSE, VCB_LAMP, VCB_NOT, VCB_AND, VCB_OR, VCB_XOR, VCB_ROT, VCB_SRAM_CHIP };
tool = map_t[idx];
if (tool == VCB_SRAM_CHIP) { vcb_place_sram_256b(cur_x, cur_y); status = "WSTAWIONO PAMIEC SRAM 256B!"; }
}
}
prev_btn = mbtn;
char k = sh_get_char();
if (k == 27) break;
if (k == 0x01 || k == 'h' || k == 'H') vcb_show_help_f1();
else if (k == 'w' || k == 'W' || k == 0x11) { if (cur_y > 0) cur_y--; }
else if (k == 's' || k == 'S' || k == 0x12) { if (cur_y + 1 < VCB_H) cur_y++; }
else if (k == 'a' || k == 'A' || k == 0x13) { if (cur_x > 0) cur_x--; }
else if (k == 'd' || k == 'D' || k == 0x14) { if (cur_x + 1 < VCB_W) cur_x++; }
else if (k == 'r' || k == 'R') { cur_dir = (uint8_t)((cur_dir + 1) & 3); vcb_proj.grid[cur_x][cur_y].dir = cur_dir; status = "Obrocono klocek [R]!"; }
else if (k == 'e' || k == 'E') { if (vcb_proj.grid[cur_x][cur_y].type == VCB_BTN) vcb_proj.grid[cur_x][cur_y].state ^= 1; }
else if (k == ' ') {
if (tool == VCB_SRAM_CHIP) { vcb_place_sram_256b(cur_x, cur_y); status = "WSTAWIONO PAMIEC SRAM 256B!"; }
else if (vcb_proj.grid[cur_x][cur_y].type != VCB_SRAM_CHIP) vcb_proj.grid[cur_x][cur_y] = (VCBCell){(uint8_t)tool, cur_dir, 0, 0};
}
else if (k == 'x' || k == 'X' || k == 8) {
if (vcb_proj.grid[cur_x][cur_y].type != VCB_SRAM_CHIP) vcb_proj.grid[cur_x][cur_y] = (VCBCell){VCB_EMPTY, 0, 0, 0};
}
else if (k == '1') tool = VCB_ARROW;
else if (k == '2') tool = VCB_SPLIT;
else if (k == '3') tool = VCB_BRIDGE;
else if (k == '4') tool = VCB_BTN;
else if (k == '5') tool = VCB_PULSE;
else if (k == '6') tool = VCB_LAMP;
else if (k == '7') tool = VCB_NOT;
else if (k == '8') tool = VCB_AND;
else if (k == '9') tool = VCB_OR;
else if (k == '0') tool = VCB_XOR;
else if (k == 't' || k == 'T') tool = VCB_ROT;
else if (k == 'l' || k == 'L') tool = VCB_LATCH;
else if (k == 'm' || k == 'M') { tool = VCB_SRAM_CHIP; vcb_place_sram_256b(cur_x, cur_y); status = "WSTAWIONO BLOK SRAM 256B!"; }
else if (k == 0x05 || k == 'k' || k == 'K') {
if (fat32_write_file(&global_vol, "CIRCUIT.VCB", (const unsigned char*)&vcb_proj, sizeof(vcb_proj))) status = "ZAPISANO PROJEKT DO CIRCUIT.VCB!";
else status = "BLAD ZAPISU NA DYSK FAT32!";
}
else if (k == 0x09 || k == 'o' || k == 'O') {
unsigned int rsz = 0;
if (fat32_read_file(&global_vol, "CIRCUIT.VCB", (unsigned char*)&vcb_proj, sizeof(vcb_proj), &rsz) && rsz == sizeof(vcb_proj)) status = "WCZYTANO PROJEKT Z CIRCUIT.VCB!";
else status = "BRAK PLIKU CIRCUIT.VCB NA DYSKU!";
}
tex2d_rect(0, 0, 1024, 42, 0x00101828);
draw_string(16, 13, "SANDBOX STRZALEK (VCB) | KLOCEK:", 0x0000FFFF);
draw_string(290, 13, tool_names[tool], 0x00FFFF00);
const char* dir_s[4] = { "KIER: PRAWO", "KIER: DOL", "KIER: LEWO", "KIER: GORA" };
draw_string(430, 13, dir_s[cur_dir], 0x0000FF88);
draw_string(570, 13, "[F1/H] Pomoc | [F5/K] Zapis | [F9/O] Wczytaj | [ESC] Wyjscie", 0x00CCCCCC);
for (int x = 0; x < VCB_W; x++)
for (int y = 0; y < VCB_H; y++)
vcb_draw_cell(x, y, (x == cur_x && y == cur_y));
if (vcb_proj.sram_active) {
int sx = 32 + vcb_proj.sram_gx * VCB_CELL;
int sy = 46 + vcb_proj.sram_gy * VCB_CELL;
draw_string(sx + 8, sy + 40, "SRAM", 0x00FFFF00);
draw_string(sx + 8, sy + 62, "256B", 0x0000FF88);
}
tex2d_rect(0, 598, 1024, 74, 0x000E1622);
const char* bar_lbl[12] = { "1:ARRW", "2:SPLT", "3:BRDG", "4:BTN", "5:PULS", "6:LAMP", "7:NOT", "8:AND", "9:OR", "0:XOR", "T:ROT", "M:SRAM" };
int bar_t[12] = { VCB_ARROW, VCB_SPLIT, VCB_BRIDGE, VCB_BTN, VCB_PULSE, VCB_LAMP, VCB_NOT, VCB_AND, VCB_OR, VCB_XOR, VCB_ROT, VCB_SRAM_CHIP };
for (int b = 0; b < 12; b++) {
int bx = 20 + b * 82;
tex2d_rect(bx, 604, 76, 30, (tool == bar_t[b]) ? 0x000077CC : 0x001A2638);
draw_string(bx + 8, 613, bar_lbl[b], (tool == bar_t[b]) ? 0x00FFFF00 : 0x00FFFFFF);
}
draw_string(20, 646, status, 0x0000FF88);
kernel_delay_ms(30);
}
pt_mouse_disable();
while (sh_get_char() != 0);
}
#endif
