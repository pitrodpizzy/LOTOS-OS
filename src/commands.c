#include "kernel.h"
#include "commands.h"
#include "disk.h"
#include "tetris_ultra.h"
#include "paint_ultra.h"
#include "notepad_ultra.h"
#include "calc_ultra.h"
#include "simcity.h"
int ehci_bulk_out(int dev, int ep, int max_pkt, void* data, int len, int* toggle);
int ehci_bulk_in(int dev, int ep, int max_pkt, void* data, int len, int* toggle);
#include "usb_fs.h"
#include "tex2d_engine.h"
#include "net_pong.h"
#include "net_stack.h"
#include "net_nat.h"
#include "lotos_animator.h"
#include "lotos_mail.h"
#include "lotos_browser.h"
#include "lotos_chat.h"

#include "super_mario.h"
#include "lotos_basic.h"
#include "lotos_python.h"

#include "lasm_help.h"

#include "games.h"
extern int bufor[2][128][96];
extern char buforc[128][96];
int rand_range(int min, int max);
void cb_draw_char(int x, int y, char c, unsigned int color, unsigned int bkgcolor);
void warcaby_game(void);
void chess_ultimate(void);
void lotos_shell(void);

#include "wolf3d.h"
#include "vcb.h"
#include "backroom_explorer.h"
#include "wolf3d_retro.h"
#include "lotos_minecraft.h"
#include "spacewar.h"
void lasm_ide(void);




void pacman128(void);
void scnconsole(void);
void drawchar(int y, int x, char z, unsigned int color, unsigned int bkgcolor);
void reversi_game(void);
// ================= LOTOS 2D GAME ENGINE (MAPY, HITBOXY, AI, OPTYMALIZACJA) =================

// Typy fizyczne pól na planszy
#define TILE_EMPTY  0  // Puste pole (można chodzić)
#define TILE_WALL   1  // Ściana (blokuje ruch - hitbox)
#define TILE_HAZARD 2  // Pułapka / Lawa / Kolce (zabija przy dotknięciu)
#define TILE_ITEM   3  // Przedmiot / Moneta / Klucz do zebrania
#define TILE_GOAL   4  // Wyjście / Meta poziomu

// Tryby sztucznej inteligencji dla ruchomych postaci
#define AI_NONE     0  // Brak AI (steruje gracz lub stoi w miejscu)
#define AI_PATROL_X 1  // Chodzi lewo-prawo i odbija się od ścian
#define AI_PATROL_Y 2  // Chodzi góra-dół i odbija się od ścian
#define AI_CHASE    3  // Goni gracza!
#define AI_RANDOM   4  // Porusza się losowo po planszy

typedef struct {
    unsigned char type;   // TILE_EMPTY, TILE_WALL, itd.
    char ch;              // Znak ASCII do wyświetlenia
    unsigned int fg;      // Kolor znaku
    unsigned int bg;      // Kolor tła
} MapTile;

typedef struct {
    int active;           // 1 = istnieje na planszy, 0 = usunięty/martwy
    int x, y;             // Pozycja lewego górnego rogu (1..128, 1..96)
    int w, h;             // Wymiary hitboxa (np. 1x1, 2x2, 3x2)
    int dx, dy;           // Kierunek ruchu (-1, 0, 1)
    int speed;            // Co ile klatek się rusza (1 = co klatkę, 3 = wolniej)
    int timer;            // Wewnętrzny licznik opóźnienia ruchu
    int ai_type;          // AI_NONE, AI_PATROL_X, AI_CHASE...
    int hp;               // Punkty życia
    char ch;              // Wygląd znaku (np. 'P', 'E', '@')
    unsigned int fg;      // Kolor znaku
    unsigned int bg;      // Kolor tła
} Entity;

// Pamięć mapy oraz bufor poprzedniej klatki (dla optymalizacji Pentium!)
static MapTile game_map[128][96];
static char prev_c[128][96];
static unsigned int prev_fg[128][96];
static unsigned int prev_bg[128][96];

// 1. Czyści całą mapę i resetuje pamięć optymalizacji ekranu
void engine_init_map(unsigned int bg_color)
{
    for (int x = 0; x < 128; x++)
    {
        for (int y = 0; y < 96; y++)
        {
            game_map[x][y].type = TILE_EMPTY;
            game_map[x][y].ch   = ' ';
            game_map[x][y].fg   = 0x00FFFFFF;
            game_map[x][y].bg   = bg_color;

            prev_c[x][y]  = 0;
            prev_fg[x][y] = 0xFFFFFFFF;
            prev_bg[x][y] = 0xFFFFFFFF;
        }
    }
}

// 2. Ustawia pojedynczy kafelek na planszy (współrzędne 1..128, 1..96)
void engine_set_tile(int x, int y, unsigned char type, char ch, unsigned int fg, unsigned int bg)
{
    if (x < 1 || x > 128 || y < 1 || y > 96) return;
    game_map[x - 1][y - 1].type = type;
    game_map[x - 1][y - 1].ch   = ch;
    game_map[x - 1][y - 1].fg   = fg;
    game_map[x - 1][y - 1].bg   = bg;
}

// 3. Rysuje wypełniony prostokąt z kafelków (np. blok ściany, podłoga, basen lawy)
void engine_draw_rect(int x, int y, int w, int h, unsigned char type, char ch, unsigned int fg, unsigned int bg)
{
    for (int dy = 0; dy < h; dy++)
        for (int dx = 0; dx < w; dx++)
            engine_set_tile(x + dx, y + dy, type, ch, fg, bg);
}

// 4. Rysuje pustą ramkę z kafelków (idealne na ściany pokoju/planszy)
void engine_draw_box(int x, int y, int w, int h, unsigned char type, char ch, unsigned int fg, unsigned int bg)
{
    engine_draw_rect(x, y, w, 1, type, ch, fg, bg);             // Góra
    engine_draw_rect(x, y + h - 1, w, 1, type, ch, fg, bg);     // Dół
    engine_draw_rect(x, y, 1, h, type, ch, fg, bg);             // Lewa
    engine_draw_rect(x + w - 1, y, 1, h, type, ch, fg, bg);     // Prawa
}

// 5. Sprawdza, czy prostokąt (x, y, w, h) dotyka określonego typu kafelka na mapie
int engine_check_map_collision(int x, int y, int w, int h, unsigned char target_type)
{
    for (int dy = 0; dy < h; dy++)
    {
        for (int dx = 0; dx < w; dx++)
        {
            int px = x + dx;
            int py = y + dy;
            if (px < 1 || px > 128 || py < 1 || py > 96)
            {
                if (target_type == TILE_WALL) return 1; // Krawędź ekranu traktujemy jak ścianę
                continue;
            }
            if (game_map[px - 1][py - 1].type == target_type)
                return 1;
        }
    }
    return 0;
}

// 6. Sprawdza kolizję hitboxów dwóch ruchomych postaci (AABB Collision)
int engine_check_entity_hitbox(Entity* a, Entity* b)
{
    if (!a->active || !b->active) return 0;
    if (a->x + a->w <= b->x) return 0;
    if (a->x >= b->x + b->w) return 0;
    if (a->y + a->h <= b->y) return 0;
    if (a->y >= b->y + b->h) return 0;
    return 1; // Hitboxy się przecinają!
}

// 7. Przesuwa postać z pełnym sprawdzaniem ścian (zwraca 1 jeśli ruch się udał, 0 jeśli ściana)
int engine_move_entity(Entity* e, int move_x, int move_y)
{
    if (!e->active) return 0;
    int nx = e->x + move_x;
    int ny = e->y + move_y;

    if (engine_check_map_collision(nx, ny, e->w, e->h, TILE_WALL))
        return 0; // Zablokowane przez ścianę!

    e->x = nx;
    e->y = ny;
    return 1;
}

// 8. Automatyczna aktualizacja ruchu wrogów (AI)
void engine_update_ai(Entity* e, Entity* target)
{
    if (!e->active || e->ai_type == AI_NONE) return;

    e->timer++;
    if (e->timer < e->speed) return;
    e->timer = 0;

    if (e->ai_type == AI_PATROL_X)
    {
        if (e->dx == 0) e->dx = 1;
        if (!engine_move_entity(e, e->dx, 0))
            e->dx = -e->dx; // Odbicie od ściany!
    }
    else if (e->ai_type == AI_PATROL_Y)
    {
        if (e->dy == 0) e->dy = 1;
        if (!engine_move_entity(e, 0, e->dy))
            e->dy = -e->dy; // Odbicie od ściany!
    }
    else if (e->ai_type == AI_RANDOM)
    {
        int r = rand_range(0, 3);
        if (r == 0) engine_move_entity(e, 0, -1);
        if (r == 1) engine_move_entity(e, 0,  1);
        if (r == 2) engine_move_entity(e, -1, 0);
        if (r == 3) engine_move_entity(e,  1, 0);
    }
    else if (e->ai_type == AI_CHASE && target != 0)
    {
        int mx = 0, my = 0;
        if (target->x > e->x) mx = 1;
        else if (target->x < e->x) mx = -1;

        if (target->y > e->y) my = 1;
        else if (target->y < e->y) my = -1;

        // Próbuje iść w osi X lub Y, omijając przeszkody
        if (mx != 0 && engine_move_entity(e, mx, 0)) return;
        if (my != 0) engine_move_entity(e, 0, my);
    }
}
// 9. ZOPTYMALIZOWANE RYSOWANIE (Pentium Fast Render - rysuje TYLKO zmienione kratki!)
void engine_render(Entity* entities, int entity_count, int fast_mode)
{
    for (int x = 0; x != 128; x++)
    {
        for (int y = 0; y != 96; y++)
        {
            buforc[x][y]   = game_map[x][y].ch;
            bufor[0][x][y] = game_map[x][y].fg;
            bufor[1][x][y] = game_map[x][y].bg;
        }
    }

    for (int i = 0; i != entity_count; i++)
    {
        if (!entities[i].active) continue;
        for (int dy = 0; dy != entities[i].h; dy++)
        {
            for (int dx = 0; dx != entities[i].w; dx++)
            {
                int px = entities[i].x + dx - 1;
                int py = entities[i].y + dy - 1;
                if (px >= 0 && !(px >= 128) && py >= 0 && !(py >= 96))
                {
                    buforc[px][py]   = entities[i].ch;
                    bufor[0][px][py] = entities[i].fg;
                    bufor[1][px][py] = entities[i].bg;
                }
            }
        }
    }

    if (!fast_mode)
    {
        scnconsole();
    }
    else
    {
        for (int x = 0; x != 128; x++)
        {
            for (int y = 0; y != 96; y++)
            {
                if (buforc[x][y]   != prev_c[x][y] ||
                    bufor[0][x][y] != prev_fg[x][y] ||
                    bufor[1][x][y] != prev_bg[x][y])
                {
                    cb_draw_char(x, y, buforc[x][y], bufor[0][x][y], bufor[1][x][y]);
                    prev_c[x][y]  = buforc[x][y];
                    prev_fg[x][y] = bufor[0][x][y];
                    prev_bg[x][y] = bufor[1][x][y];
                }
            }
        }
    }
}


// ================= UNIWERSALNY SILNIK OKIENEK WYBORU (GUI TUI) =================

#define MENU_LIST   0  // Wybór z listy napisów (np. "MALA", "SREDNIA", "DUZA")
#define MENU_NUMBER 1  // Wybór liczby z zakresu min..max (np. 1..100)
#define MENU_ACTION 2  // Przycisk uruchamiający bezpośrednio funkcję (np. START)

typedef struct {
    const char* label;          // Nazwa opcji po lewej stronie
    int type;                   // MENU_LIST, MENU_NUMBER lub MENU_ACTION
    int value;                  // Aktualnie wybrana wartość (lub indeks na liście)
    int min;                    // Minimum (dla MENU_NUMBER) lub 0 (dla MENU_LIST)
    int max;                    // Maksimum (dla MENU_NUMBER) lub liczba elementów - 1 (dla MENU_LIST)
    int step;                   // O ile zmieniać wartość przy kliknięciu A/D (zwykle 1)
    const char** options;       // Tablica tekstów (tylko dla MENU_LIST, inaczej 0)
    void (*on_click)(void);     // Funkcja wywoływana po wciśnięciu SPACJI (dla MENU_ACTION, inaczej 0)
} MenuItem;

// Pomocnicza funkcja rysująca tekst z obcięciem, żeby nie wyszedł poza ramkę okna
static void gui_text_clip(int x, int y, int max_w, const char* txt, unsigned int fg, unsigned int bg)
{
    int i = 0;
    while (txt[i] != '\0' && i < max_w)
    {
        if (x + i >= 1 && x + i <= 128 && y >= 1 && y <= 96)
            drawchar(x + i, y, txt[i], fg, bg);
        i++;
    }
}

static void gui_number(int x, int y, int num, unsigned int fg, unsigned int bg)
{
    int neg = 0;
    if (num < 0) { neg = 1; num = -num; }
    char buf[12];
    int len = 0;
    if (num == 0) buf[len++] = '0';
    else
    {
        while (num > 0 && len < 10)
        {
            buf[len++] = '0' + (num % 10);
            num /= 10;
        }
    }
    if (neg) buf[len++] = '-';
    for (int i = 0; i < len; i++)
    {
        if (x + i >= 1 && x + i <= 128 && y >= 1 && y <= 96)
            drawchar(x + i, y, buf[len - 1 - i], fg, bg);
    }
}

/**
 * Wyświetla interaktywne okno z opcjami.
 * Parametry:
 *   x, y          - lewy górny róg okienka (1..128, 1..96)
 *   w, h          - szerokość i wysokość okienka
 *   title         - tytuł na górnej belce
 *   items         - tablica elementów MenuItem
 *   item_count    - ilość elementów w tablicy
 *   bg_color      - kolor tła wnętrza okna
 *   border_color  - kolor ramki i paska tytułowego
 * Zwraca:
 *   1 - jeśli użytkownik zatwierdził (SPACJA na przycisku START lub ENTER/F)
 *   0 - jeśli użytkownik wyszedł klawiszem 'q'
 */
int show_menu_box(int x, int y, int w, int h, const char* title,
                  MenuItem* items, int item_count,
                  unsigned int bg_color, unsigned int border_color)
{
    if (w < 20) w = 20;
    if (h < 6)  h = 6;

    int cursor = 0;
    int scroll = 0;
    int visible_rows = (h - 4) / 2; // Ile opcji mieści się naraz wewnątrz okna
    if (visible_rows < 1) visible_rows = 1;

    while (1)
    {
        // Pilnujemy, żeby kursor zawsze był widoczny w oknie (przewijanie)
        if (cursor < scroll) scroll = cursor;
        if (cursor >= scroll + visible_rows) scroll = cursor - visible_rows + 1;

        // 1. Cień pod oknem (efekt 3D jak w starych systemach DOS/BIOS)
        for (int dy = 1; dy <= h; dy++)
        {
            for (int dx = 2; dx <= w + 1; dx++)
            {
                if (x + dx <= 128 && y + dy <= 96)
                    drawchar(x + dx, y + dy, ' ', 0x00000000, 0x00080808);
            }
        }

        // 2. Wnętrze okna i ramka
        for (int dy = 0; dy < h; dy++)
        {
            for (int dx = 0; dx < w; dx++)
            {
                int px = x + dx;
                int py = y + dy;
                if (px < 1 || px > 128 || py < 1 || py > 96) continue;

                if (dy == 0) // Górny pasek tytułowy
                    drawchar(px, py, ' ', 0x00FFFFFF, border_color);
                else if (dy == h - 1 || dx == 0 || dx == w - 1) // Krawędzie ramki
                    drawchar(px, py, '#', 0x00CCCCCC, border_color);
                else // Wnętrze
                    drawchar(px, py, ' ', 0x00FFFFFF, bg_color);
            }
        }

        // 3. Tytuł i instrukcja na dole ramki
        gui_text_clip(x + 2, y, w - 4, title, 0x00FFFFFF, border_color);
        gui_text_clip(x + 2, y + h - 1, w - 4, "W/S:Ruch A/D:Zmien SPACJA:OK Q:Wyjdz", 0x00FFFF00, border_color);

        // 4. Rysowanie widocznych opcji
        for (int r = 0; r < visible_rows; r++)
        {
            int idx = scroll + r;
            if (idx >= item_count) break;

            int row_y = y + 2 + r * 2;
            int is_sel = (idx == cursor);

            unsigned int row_fg = is_sel ? 0x00000000 : 0x00FFFFFF;
            unsigned int row_bg = is_sel ? 0x00FFFF00 : bg_color;

            // Podświetlenie całego wiersza
            for (int dx = 1; dx < w - 1; dx++)
                drawchar(x + dx, row_y, ' ', row_fg, row_bg);

            // Strzałka przy wybranej opcji
            drawchar(x + 2, row_y, is_sel ? '>' : ' ', row_fg, row_bg);

            // Nazwa opcji
            int val_x = x + (w / 2);
            gui_text_clip(x + 4, row_y, (w / 2) - 5, items[idx].label, row_fg, row_bg);

            // Wartość po prawej stronie
            if (items[idx].type == MENU_LIST && items[idx].options != 0)
            {
                gui_text_clip(val_x, row_y, (w / 2) - 3, "< ", row_fg, row_bg);
                gui_text_clip(val_x + 2, row_y, (w / 2) - 7, items[idx].options[items[idx].value], 0x0000FFFF, row_bg);
                gui_text_clip(x + w - 4, row_y, 2, " >", row_fg, row_bg);
            }
            else if (items[idx].type == MENU_NUMBER)
            {
                gui_text_clip(val_x, row_y, 2, "< ", row_fg, row_bg);
                gui_number(val_x + 2, row_y, items[idx].value, 0x0000FFFF, row_bg);
                gui_text_clip(x + w - 4, row_y, 2, " >", row_fg, row_bg);
            }
            else if (items[idx].type == MENU_ACTION)
            {
                gui_text_clip(val_x, row_y, (w / 2) - 3, "[ URUCHOM ]", 0x0000FF00, row_bg);
            }
        }

        // Wskaźnik przewijania (jeśli opcji jest więcej niż mieści okno)
        if (scroll > 0) drawchar(x + w - 2, y + 1, '^', 0x00FFFF00, bg_color);
        if (scroll + visible_rows < item_count) drawchar(x + w - 2, y + h - 2, 'v', 0x00FFFF00, bg_color);

        scnconsole();

        // 5. Obsługa klawiatury
        char k = 0;
        while ((k = sh_get_char()) == 0);

        if (k == 'q' || k == 'Q' || k == 27) return 0;
        if (k == 'w' || k == 'W' || k == SH_KEY_UP) cursor = (cursor - 1 + item_count) % item_count;
        if (k == 's' || k == 'S' || k == SH_KEY_DOWN) cursor = (cursor + 1) % item_count;

        if (k == 'a' || k == 'A' || k == SH_KEY_LEFT || k == 'd' || k == 'D' || k == SH_KEY_RIGHT)
        {
            int dir = (k == 'd') ? 1 : -1;
            int step = (items[cursor].step > 0) ? items[cursor].step : 1;

            if (items[cursor].type == MENU_LIST || items[cursor].type == MENU_NUMBER)
            {
                items[cursor].value += dir * step;
                if (items[cursor].value > items[cursor].max) items[cursor].value = items[cursor].min;
                if (items[cursor].value < items[cursor].min) items[cursor].value = items[cursor].max;
            }
        }

        if (k == ' ')
        {
            if (items[cursor].type == MENU_ACTION)
            {
                if (items[cursor].on_click != 0)
                    items[cursor].on_click(); // Wywołuje podpiętą funkcję!
                return 1; // Zwraca 1 jako potwierdzenie startu
            }
        }
    }
}
// ================= NOWA CZCIONKA, NOWA TABLICA KLAWISZY I NOWY GET_CHAR =================

#define SH_KEY_UP    0x11
#define SH_KEY_DOWN  0x12
#define SH_KEY_LEFT  0x13
#define SH_KEY_RIGHT 0x14
#define SH_KEY_F1    0x15
#define SH_KEY_F2    0x16
#define SH_KEY_F3    0x17

// 1. Nowa pełna czcionka 8x8 dla konsoli i Notatnika (kopiuje bazę ze starej + dodaje brakujące symbole!)
static unsigned char sh_font[128][8];
static int sh_font_ready = 0;

extern unsigned char font[128][8]; // Pobieramy podstawowe litery ze starego fontu, żeby nie dublować 300 linijek

static void sh_init_font(void)
{
    if (sh_font_ready) return;

    // Kopiujemy istniejące znaki ze starego fontu
    for (int c = 0; c < 128; c++)
        for (int r = 0; r < 8; r++)
            sh_font[c][r] = font[c][r];

    // Dodajemy wszystkie znaki, których brakowało w starym foncie!
    // '_' (podkreślnik - kursor i nazwy zmiennych)
    sh_font['_'][7] = 0x7E;

    // ',' (przecinek) i ';' (średnik)
    sh_font[','][5] = 0x18; sh_font[','][6] = 0x18; sh_font[','][7] = 0x30;
    sh_font[';'][2] = 0x18; sh_font[';'][5] = 0x18; sh_font[';'][6] = 0x18; sh_font[';'][7] = 0x30;

    // '?' (pytajnik)
    sh_font['?'][0] = 0x3C; sh_font['?'][1] = 0x42; sh_font['?'][2] = 0x04;
    sh_font['?'][3] = 0x18; sh_font['?'][4] = 0x10; sh_font['?'][6] = 0x10;

    // '/' (ukośnik) i '\'
    sh_font['/'][1] = 0x02; sh_font['/'][2] = 0x04; sh_font['/'][3] = 0x08;
    sh_font['/'][4] = 0x10; sh_font['/'][5] = 0x20; sh_font['/'][6] = 0x40;

    // '+' i '='
    sh_font['+'][1] = 0x10; sh_font['+'][2] = 0x10; sh_font['+'][3] = 0x7C;
    sh_font['+'][4] = 0x10; sh_font['+'][5] = 0x10;
    sh_font['='][2] = 0x7E; sh_font['='][4] = 0x7E;

    // '(' i ')'
    sh_font['('][1] = 0x08; sh_font['('][2] = 0x10; sh_font['('][3] = 0x10;
    sh_font['('][4] = 0x10; sh_font['('][5] = 0x08;
    sh_font[')'][1] = 0x10; sh_font[')'][2] = 0x08; sh_font[')'][3] = 0x08;
    sh_font[')'][4] = 0x08; sh_font[')'][5] = 0x10;

    // '[' i ']'
    sh_font['['][1] = 0x38; sh_font['['][2] = 0x20; sh_font['['][3] = 0x20;
    sh_font['['][4] = 0x20; sh_font['['][5] = 0x20; sh_font['['][6] = 0x38;
    sh_font[']'][1] = 0x1C; sh_font[']'][2] = 0x04; sh_font[']'][3] = 0x04;
    sh_font[']'][4] = 0x04; sh_font[']'][5] = 0x04; sh_font[']'][6] = 0x1C;

    // '<' i '>' (strzałki promptu)
    sh_font['<'][1] = 0x04; sh_font['<'][2] = 0x08; sh_font['<'][3] = 0x10;
    sh_font['<'][4] = 0x08; sh_font['<'][5] = 0x04;
    sh_font['>'][1] = 0x20; sh_font['>'][2] = 0x10; sh_font['>'][3] = 0x08;
    sh_font['>'][4] = 0x10; sh_font['>'][5] = 0x20;

    // '|' (pionowa kreska w Notatniku)
    for (int r = 0; r < 8; r++) sh_font['|'][r] = 0x18;

    // '#' (kratka)
    sh_font['#'][1] = 0x24; sh_font['#'][2] = 0x7E; sh_font['#'][3] = 0x24;
    sh_font['#'][4] = 0x7E; sh_font['#'][5] = 0x24;

    // '@' i '*'
    sh_font['@'][0] = 0x3C; sh_font['@'][1] = 0x42; sh_font['@'][2] = 0x5A;
    sh_font['@'][3] = 0x5A; sh_font['@'][4] = 0x5C; sh_font['@'][5] = 0x40; sh_font['@'][6] = 0x3C;
    sh_font['*'][1] = 0x24; sh_font['*'][2] = 0x18; sh_font['*'][3] = 0x7E;
    sh_font['*'][4] = 0x18; sh_font['*'][5] = 0x24;

    sh_font_ready = 1;
}

// Nowa funkcja rysująca pojedynczy znak z nowej czcionki sh_font
extern unsigned int* framebuffer;
extern unsigned int framebuffer_pitch;
extern unsigned int framebuffer_width;
extern unsigned int framebuffer_height;

void sh_draw_glyph(int x, int y, char c, unsigned int fg, unsigned int bg)
{
    if (!sh_font_ready) sh_init_font();
    if (!framebuffer) return;
    unsigned char idx = (unsigned char)c;
    if (idx >= 128) idx = '?';

    unsigned int px_x = (unsigned int)(x * 8);
    unsigned int px_y = (unsigned int)(y * 8);
    if (px_x + 8 > framebuffer_width || px_y + 8 > framebuffer_height) return;

    unsigned char* dst_row = (unsigned char*)framebuffer + px_y * framebuffer_pitch + px_x * 4;
    const unsigned char* glyph = sh_font[idx];

    for (int row = 0; row < 8; row++)
    {
        unsigned int* p = (unsigned int*)dst_row;
        unsigned char bits = glyph[row];
        p[0] = (bits & 0x80) ? fg : bg;
        p[1] = (bits & 0x40) ? fg : bg;
        p[2] = (bits & 0x20) ? fg : bg;
        p[3] = (bits & 0x10) ? fg : bg;
        p[4] = (bits & 0x08) ? fg : bg;
        p[5] = (bits & 0x04) ? fg : bg;
        p[6] = (bits & 0x02) ? fg : bg;
        p[7] = (bits & 0x01) ? fg : bg;
        dst_row += framebuffer_pitch;
    }
}

// 2. Nowa, niezależna tablica klawiszy (bez Shift i z Shift)
static const char sh_keymap_normal[128] = {
    [0x02]='1', [0x03]='2', [0x04]='3', [0x05]='4', [0x06]='5',
    [0x07]='6', [0x08]='7', [0x09]='8', [0x0A]='9', [0x0B]='0',
    [0x0C]='-', [0x0D]='=', [0x0E]='\b',[0x0F]='\t',
    [0x10]='q', [0x11]='w', [0x12]='e', [0x13]='r', [0x14]='t',
    [0x15]='y', [0x16]='u', [0x17]='i', [0x18]='o', [0x19]='p',
    [0x1A]='[', [0x1B]=']', [0x1C]='\n',
    [0x1E]='a', [0x1F]='s', [0x20]='d', [0x21]='f', [0x22]='g',
    [0x23]='h', [0x24]='j', [0x25]='k', [0x26]='l', [0x27]=';',
    [0x2C]='z', [0x2D]='x', [0x2E]='c', [0x2F]='v', [0x30]='b',
    [0x31]='n', [0x32]='m', [0x33]=',', [0x34]='.', [0x35]='/',
    [0x39]=' '
};

static const char sh_keymap_shift[128] = {
    [0x02]='!', [0x03]='@', [0x04]='#', [0x05]='$', [0x06]='%',
    [0x07]='^', [0x08]='&', [0x09]='*', [0x0A]='(', [0x0B]=')',
    [0x0C]='_', [0x0D]='+', [0x0E]='\b',[0x0F]='\t',
    [0x10]='Q', [0x11]='W', [0x12]='E', [0x13]='R', [0x14]='T',
    [0x15]='Y', [0x16]='U', [0x17]='I', [0x18]='O', [0x19]='P',
    [0x1A]='{', [0x1B]='}', [0x1C]='\n',
    [0x1E]='A', [0x1F]='S', [0x20]='D', [0x21]='F', [0x22]='G',
    [0x23]='H', [0x24]='J', [0x25]='K', [0x26]='L', [0x27]=':',
    [0x2C]='Z', [0x2D]='X', [0x2E]='C', [0x2F]='V', [0x30]='B',
    [0x31]='N', [0x32]='M', [0x33]='<', [0x34]='>', [0x35]='?',
    [0x39]=' '
};

int sh_shift = 0;
static int sh_ext   = 0;

// 3. Nowy sh_get_char() - obsługuje Shift, Strzałki, Enter, Backspace i Tab (stary get_char zostaje nietknięty!)
volatile int sh_shift_down = 0;
volatile unsigned char sh_key_down[128];

static int sh_ctrl_down = 0;

char sh_get_char(void)
{
    unsigned char st64; __asm__ volatile ("inb $0x64, %0" : "=a"(st64));
    if (!(st64 & 0x01))
        return 0;
    if (st64 & 0x20)
        return 0;

    unsigned char sc; __asm__ volatile ("inb $0x60, %0" : "=a"(sc));
    if (sc == 0xE0)
    {
        sh_ext = 1;
        return 0;
    }

    if (sc < 0x80) sh_key_down[sc] = 1;
    else sh_key_down[sc & 0x7F] = 0;

    if (sc & 0x80)
    {
        unsigned char rel = sc & 0x7F;
        if (rel == 0x2A || rel == 0x36) { sh_shift = 0; sh_shift_down = 0; }
        if (rel == 0x1D) sh_ctrl_down = 0;
        sh_ext = 0;
        return 0;
    }

    if (sc == 0x2A || sc == 0x36) { sh_shift = 1; sh_shift_down = 1; return 0; }
    if (sc == 0x1D) { sh_ctrl_down = 1; return 0; }

    if (sh_ext)
    {
        sh_ext = 0;
        if (sc == 0x48) return SH_KEY_UP;
        if (sc == 0x50) return SH_KEY_DOWN;
        if (sc == 0x4B) return SH_KEY_LEFT;
        if (sc == 0x4D) return SH_KEY_RIGHT;
        return 0;
    }

    if (sc == 0x01) return 27;
    if (sc == 0x3B) return SH_KEY_F1;
    if (sc == 0x3C) return SH_KEY_F2;
    if (sc == 0x3D) return SH_KEY_F3;
    if (sc == 0x3E) return 0x18;
    if (sc == 0x3F) return 0x19;
    if (sc == 0x40) return 0x1A;

    if (sh_ctrl_down)
    {
        if (sc == 0x2E) return 3;
        if (sc == 0x2F) return 22;
    }

    if (sc < 128)
        return sh_shift ? sh_keymap_shift[sc] : sh_keymap_normal[sc];

    return 0;
}

static char legacy_get_char_arrows(void)
{
    char c = sh_get_char();
    if (c == SH_KEY_UP) return 'w';
    if (c == SH_KEY_DOWN) return 's';
    if (c == SH_KEY_LEFT) return 'a';
    if (c == SH_KEY_RIGHT) return 'd';
    if (c == '\n') return ' ';
    if (c >= 'A' && c <= 'Z') return (char)(c + 32);
    return c;
}
void supersnake(void);
void supersaper(void);

char intchar(int i);
void testg(void);
void test2(void);
void testcdc(void);
void draw_full_square(int x, int y, int size, unsigned int color);
char get_char(void);
void draw_char(int x, int y, char c, unsigned int color);
void test3(void);
static void command_help(void);
static void command_clear(void);
static void command_about(void);
static void command_version(void);
static void command_echo(void);
static void command_date(void);
static void command_memory(void);
static void command_cpu(void);
static void command_reboot(void);
static void command_shutdown(void);
static void command_music(void);
static void command_notepad(void);
static void command_logo(void);
static void command_color(void);
static void command_games(void);
static void command_saper(void);
static void command_snake(void);
static void command_tetris(void);
static void command_pong(void);
void command_mario(void);
int bufor[2][128][96];
char buforc[128][96];
static unsigned int rand_seed = 0;

int rand_range(int min, int max)
{
    if (rand_seed == 0)
    {
        unsigned int lo, hi;
        __asm__ volatile ("rdtsc" : "=a" (lo), "=d" (hi));
        rand_seed = lo ^ hi;
        if (rand_seed == 0)
            rand_seed = 123456789;
    }

    if (min >= max)
        return min;

    rand_seed = rand_seed * 1664525 + 1013904223;
    int wynik = (int)(rand_seed & 0x7FFFFFFF);

    return min + (wynik % (max - min + 1));
}


void clear_console_buffers(void)
{
    for (int i = 0; i < 128; i++)
    {
        for (int d = 0; d < 96; d++)
        {
            buforc[i][d] = 0;        // Czyści znaki
            bufor[0][i][d] = 0;      // Czyści kolor tekstu
            bufor[1][i][d] = 0;      // Czyści kolor tła
        }
    }
}

void command_3d(void) {
    // Poprawiony draw_string (wymaga x, y, tekstu oraz koloru)
    draw_string(10, 10, "Uruchamianie animacji 3D...", 0x00FFFFFF);
    
    run_3d_demo(160, 100);
}
void command_3d2(void) {
    // Poprawiony draw_string (wymaga x, y, tekstu oraz koloru)
    draw_string(10, 10, "Uruchamianie animacji 3D...", 0x00FFFFFF);
    
    run_3d_demo2(0, 0);
}

static Command commands[] =
{
    {"help",     "Lista komend",                 command_help},
    {"clear",    "Wyczysc ekran i przywroc tlo", command_clear},
    {"about",    "Informacje o LOTOS",           command_about},
    {"version",  "Wersja systemu",               command_version},
  //  {"echo",     "Wyswietl tekst",               command_echo},
    //{"date",     "Data/czas systemowy",           command_date},
    {"memory",   "Informacje o pamieci",         command_memory},
    {"cpu",      "Informacje o procesorze",      command_cpu},
    {"reboot",   "Restart",                      command_reboot},
    {"shutdown", "Wylaczenie",                  command_shutdown},
    {"music",    "Muzyka",                       command_music},
   // {"notepad",  "LOTOS Notepad",                command_notepad},
    {"logo",     "Wyswietl logo",                command_logo},
   // {"color",    "Zmiana koloru konsoli",        command_color}
    {"games", "LOTOS Game Center", command_games},
    {"saper", "Gra Saper", command_saper},
    {"snake",  "Gra Snake",  command_snake},
{"tetris", "Gra Tetris", command_tetris},
{"pong",   "Gra Pong",   command_pong},
{"notepad",  "LOTOS Notepad", command_notepad},
{"mario", "Gra Mario", command_mario},
{"3d", "3D", command_3d},
{"3d2", "23d", command_3d2},
{"test", "testcdc", testcdc},
{"test2", "testcdc2", test2},
{"test3", "testcdc3", test3},
{"testg", "testgra", testg},
{"supsnake", "supersnake", supersnake},
{"supsaper", "Super Saper z opcjami", supersaper},
{"reversi", "Gra Reversi (Othello)", reversi_game},
{"pacman", "Pac-Man 128 Poziomow", pacman128},
{"warcaby", "Warcaby 8x8, 10x10 i Antywarcaby", warcaby_game},
{"szachy", "Szachy Ultimate (4P, Kaczka, 960, Anty)", chess_ultimate},
{"minecraft", "Minecraft 3D", lotos_minecraft_game},
{"python", "LOTOS Python IDE (Pygame + lotos_shell)", lotos_python_ide},
{"wolf3dretro", "Wolf3D Retro VGA Cross-Play", wolf3d_retro_game},
{"backroomexplorer", "Backrooms Explorer Co-op 3D", backroom_explorer_game},
{"shell",  "Nowa konsola LOTOS OS v2.0",               lotos_shell}

};
#define COMMAND_COUNT (sizeof(commands) / sizeof(commands[0]))

int string_equals(const char* a, const char* b)
{
    int i = 0;

    while (a[i] && b[i])
    {
        if (a[i] != b[i])
            return 0;

        i++;
    }

    return a[i] == b[i];
}
void command_mario(void)
{
    game_mario();
}
static void command_help(void)
{
    int y = console_y + 16;

    draw_string(10, y, "LOTOS COMMANDS:", 0x00FFFFFF);
    y += 16;

    draw_string(10, y, "help       - lista komend", 0x00FFFFFF); y += 16;
    draw_string(10, y, "clear      - wyczysc ekran i przywroc tlo", 0x00FFFFFF); y += 16;
    draw_string(10, y, "about      - informacje o LOTOS", 0x00FFFFFF); y += 16;
    draw_string(10, y, "version    - wersja systemu", 0x00FFFFFF); y += 16;
    //draw_string(10, y, "echo       - wyswietl tekst", 0x00FFFFFF); y += 16;
    //draw_string(10, y, "date       - data/czas systemowy", 0x00FFFFFF); y += 16;
    draw_string(10, y, "memory     - informacje o pamieci", 0x00FFFFFF); y += 16;
    draw_string(10, y, "cpu        - informacje o procesorze", 0x00FFFFFF); y += 16;
    draw_string(10, y, "reboot     - restart", 0x00FFFFFF); y += 16;
    draw_string(10, y, "shutdown   - wylaczenie", 0x00FFFFFF); y += 16;
    draw_string(10, y, "music      - muzyka", 0x00FFFFFF); y += 16;
   // draw_string(10, y, "notepad    - LOTOS Notepad", 0x00FFFFFF); y += 16;
    draw_string(10, y, "logo       - wyswietl logo", 0x00FFFFFF); y += 16;
    //draw_string(10, y, "color      - zmiana koloru konsoli", 0x00FFFFFF); y += 16;
draw_string(10, y, "games            - LOTOS Game Center", 0x00FFFFFF); y += 16;
    draw_string(10, y, "backroomexplorer - Backrooms Explorer 3D", 0x00FFFFFF); y += 16;
draw_string(10, y, "3d         - animacja 3D", 0x10FFFDFF); y += 16;
draw_string(10, y, "3d2        - 2 animacja 3D", 0x10FFFDFF); y += 16;
    console_x = 10;
    console_y = y;
}

static void command_clear(void)
{
    clear_screen(0x000000);
    load_bmp(0, 0);

}

static void command_music(void)
{
    play_music();
}

void execute_command(const char* command)
{
    for (unsigned int i = 0; i < COMMAND_COUNT; i++)
    {
        if (string_equals(command, commands[i].name))
        {
            commands[i].function();
            return;
        }
    }

    draw_string(10, 40, "Unknown command", 0x00FFFFFF);
}
static void command_about(void)
{
    draw_string(10, console_y + 16,
        "LOTOS OS - wlasny system operacyjny",
        0x00FFFFFF);

    console_y += 16;
}

static void command_version(void)
{
    draw_string(10, console_y + 16, "LOTOS OS version 0.5.1 - SNAKE AND TETRIS", 0x00FFFFFF);

    console_y += 16;
}

static void command_memory(void)
{
    draw_string(10, console_y + 16,
        "Memory manager: LOTOS",
        0x00FFFFFF);

    console_y += 16;
}

static void command_cpu(void)
{
    draw_string(10, console_y + 16,
        "CPU: x86",
        0x00FFFFFF);

    console_y += 16;
}

static void command_reboot(void)
{
    draw_string(10, console_y + 16,
        "Restarting LOTOS...",
        0x00FFFFFF);

    console_y += 16;

    while (1)
    {
        __asm__ volatile ("cli");
        __asm__ volatile ("hlt");
    }
}
void command_shutdown(void) {
    draw_string(10, 10, "Wylaczanie systemu...", 0x00FF0000);
    shutdown();
}

static void command_logo(void)
{
    load_bmp(0, 0);

    console_y += 16;
}
static void command_games(void)
{
    games_start();
}
static void command_saper(void)
{
    game_minesweeper();
}
static void command_snake(void)
{
    game_snake();
}

static void command_tetris(void)
{
    game_tetris();
}

static void command_pong(void)
{
    game_pong();
}
void command_notepad(void)
{
    char text[4096];
    int pos = 0;

    clear_screen(0x00101010);

    draw_string(20, 20, "LOTOS NOTEPAD", 0x00FFFFFF);
    draw_string(20, 45, "ESC - WYJSCIE | BACKSPACE - USUN", 0x00808080);

    while (1)
    {
        if (!keyboard_has_key())
            continue;

        unsigned char sc = get_scancode();

        /* puszczenie klawisza */
        if (sc & 0x80)
            continue;

        /* ESC */
        if (sc == 0x01)
        {
            clear_screen(0x00000000);
            return;
        }

        /* BACKSPACE */
        if (sc == 0x0E)
        {
            if (pos > 0)
            {
                pos--;
                text[pos] = '\0';
            }
        }

        /*
         * ENTER
         * Na razie dodajemy znak nowej linii.
         */
        else if (sc == 0x1C)
        {
            if (pos < 4095)
            {
                text[pos++] = '\n';
                text[pos] = '\0';
            }
        }

        /*
         * SPACJA
         */
        else if (sc == 0x39)
        {
            if (pos < 4095)
            {
                text[pos++] = ' ';
                text[pos] = '\0';
            }
        }

        /*
         * LITERY
         */
        else
        {
            char c = 0;

            if (sc == 0x10) c = 'q';
            if (sc == 0x11) c = 'w';
            if (sc == 0x12) c = 'e';
            if (sc == 0x13) c = 'r';
            if (sc == 0x14) c = 't';
            if (sc == 0x15) c = 'y';
            if (sc == 0x16) c = 'u';
            if (sc == 0x17) c = 'i';
            if (sc == 0x18) c = 'o';
            if (sc == 0x19) c = 'p';

            if (sc == 0x1E) c = 'a';
            if (sc == 0x1F) c = 's';
            if (sc == 0x20) c = 'd';
            if (sc == 0x21) c = 'f';
            if (sc == 0x22) c = 'g';
            if (sc == 0x23) c = 'h';
            if (sc == 0x24) c = 'j';
            if (sc == 0x25) c = 'k';
            if (sc == 0x26) c = 'l';

            if (sc == 0x2C) c = 'z';
            if (sc == 0x2D) c = 'x';
            if (sc == 0x2E) c = 'c';
            if (sc == 0x2F) c = 'v';
            if (sc == 0x30) c = 'b';
            if (sc == 0x31) c = 'n';
            if (sc == 0x32) c = 'm';

            if (c != 0 && pos < 4095)
            {
                text[pos++] = c;
                text[pos] = '\0';
            }
        }

        /*
         * RYSOWANIE TEKSTU
         */
        clear_screen(0x00101010);

        draw_string(
            20,
            20,
            "LOTOS NOTEPAD",
            0x00FFFFFF
        );

        draw_string(
            20,
            45,
            "ESC - WYJSCIE | BACKSPACE - USUN",
            0x00808080
        );

        draw_string(
            20,
            80,
            text,
            0x00FFFFFF
        );
    }
}
void c_draw_char(int x, int y, char c, unsigned int color, unsigned int bkgcolor )
{
int i = 8;
draw_full_square(x, y, i, bkgcolor);

draw_char(x, y, c, color);
}
void cb_draw_char(int x, int y, char c, unsigned int color, unsigned int bkgcolor)
{
    if (!framebuffer) return;
    unsigned char idx = (unsigned char)c;
    if (idx >= 128) idx = '?';
    unsigned int px_x = (unsigned int)(x * 8);
    unsigned int px_y = (unsigned int)(y * 8);
    if (px_x + 8 > framebuffer_width || px_y + 8 > framebuffer_height) return;

    unsigned char* dst_row = (unsigned char*)framebuffer + px_y * framebuffer_pitch + px_x * 4;
    const unsigned char* glyph = font[idx];
    for (int row = 0; row < 8; row++)
    {
        unsigned int* p = (unsigned int*)dst_row;
        unsigned char bits = glyph[row];
        p[0] = (bits & 0x80) ? color : bkgcolor;
        p[1] = (bits & 0x40) ? color : bkgcolor;
        p[2] = (bits & 0x20) ? color : bkgcolor;
        p[3] = (bits & 0x10) ? color : bkgcolor;
        p[4] = (bits & 0x08) ? color : bkgcolor;
        p[5] = (bits & 0x04) ? color : bkgcolor;
        p[6] = (bits & 0x02) ? color : bkgcolor;
        p[7] = (bits & 0x01) ? color : bkgcolor;
        dst_row += framebuffer_pitch;
    }
}
void testcdc(void)
{
int t = 1;
int y = 0;
int p = 0;
while (t == 1)
 {
  cb_draw_char(y, 30, '1', 0x00FF0000, 0x000000FF );
cb_draw_char(y + 1, 30, '2', 0x00FF0000, 0x000000FF );
cb_draw_char(y + 2, 30, '3', 0x00FF0000, 0x000000FF );
  cb_draw_char(30, p, '1', 0x00FF0000, 0x0000FFFF );
cb_draw_char(30, p + 1, '2', 0x00FF0000, 0x0000FFFF );
cb_draw_char(30, p + 2, '3', 0x00FF0000, 0x0000FFFF );
p++;
p++;
p++;
y++;
y++;
y++;
 }
}
void scnconsole(void)
{int i = 0;
 for (; i < 128;)
{
int d = 0;
  for (; d < 96;)
{
 cb_draw_char(i, d, buforc[i][d], bufor[0][i][d], bufor[1][i][d] );
 
 
 d++;
 }

 i++;
 }

}
void drawchar(int y, int x, char z, unsigned int color, unsigned int bkgcolor )
{
buforc[y - 1][x - 1] = z;
bufor[0][y - 1][x - 1] = color;
bufor[1][y - 1][x - 1] = bkgcolor;

}
void test2(void)
{
drawchar(127, 95, 'T', 0x00FF00FF, 0x0000FFFF );
scnconsole();

}
void test3(void)
{
char v = 0;
int i = 0;
while (1)
 {
 v = legacy_get_char_arrows();
 if (v != 0)
  {
  i++;
  drawchar(i, 1, v, 0x00FF00FF, 0x0000FFFF );
  scnconsole();
}
}



}
void testg(void)
{
int pkt = 0;
int nx = 16;
int ny = 24;
int x = 64;
int y = 48;
char m = 0;
char t = 0;
while (1)
{
m = legacy_get_char_arrows();
if (m != 0)
{
if (m == 'w'){
y--;
}
if (m == 's'){
y++;
}
if (m == 'a'){
x--;
}
if (m == 'd'){
x++;
}
clear_console_buffers();
drawchar(x, y, 'P', 0x00000000, 0x00FF0000 );
if (y == ny && x == nx)
{
pkt++;
nx = rand_range(1, 128);
ny = rand_range(1, 96);
t = intchar(pkt);
}
drawchar(nx, ny, 'C', 0x00AAAA00, 0x00FFFF00 );
drawchar(1, 1, t, 0x00000000, 0x000000FF );
scnconsole();
}
}
}
char intchar(int i)
{
int y = 0;
if (i == 0)
{
y = '0';
}
if (i == 1)
{
y = '1';
}
if (i == 2)
{
y = '2';
}
if (i == 3)
{
y = '3';
}
if (i == 4)
{
y = '4';
}
if (i == 5)
{
y = '5';
}
if (i == 6)
{
y = '6';
}
if (i == 7)
{
y = '7';
}
if (i == 8)
{
y = '8';
}
if (i == 9)
{
y = '9';
}
return y;
}
// Pomocnicze funkcje tekstowe do bufora konsoli
static void ss_text(int x, int y, const char* txt, unsigned int fg, unsigned int bg)
{
    int i = 0;
    while (txt[i] != '\0')
    {
        if (x + i >= 1 && x + i <= 128 && y >= 1 && y <= 96)
            drawchar(x + i, y, txt[i], fg, bg);
        i++;
    }
}

static void ss_number(int x, int y, int num, unsigned int fg, unsigned int bg)
{
    if (num < 0) num = 0;
    char buf[10];
    int len = 0;
    if (num == 0)
    {
        buf[len++] = '0';
    }
    else
    {
        while (num > 0 && len < 9)
        {
            buf[len++] = '0' + (num % 10);
            num /= 10;
        }
    }
    for (int i = 0; i < len; i++)
    {
        if (x + i <= 128)
            drawchar(x + i, y, buf[len - 1 - i], fg, bg);
    }
}

// Rysuje pojedynczy element (1x1 lub 2x2 kratki) wewnątrz planszy
static void ss_draw_cell(int gx, int gy, int off_x, int off_y, int scale, char c, unsigned int fg, unsigned int bg)
{
    int sx = off_x + gx * scale;
    int sy = off_y + gy * scale;
    for (int dy = 0; dy < scale; dy++)
    {
        for (int dx = 0; dx < scale; dx++)
        {
            if (sx + dx >= 1 && sx + dx <= 128 && sy + dy >= 1 && sy + dy <= 96)
                drawchar(sx + dx, sy + dy, c, fg, bg);
        }
    }
}

void supersnake(void)
{
    // Domyślne ustawienia (indeksy opcji)
    int opt_speed  = 1; // 0: Wolno, 1: Srednio, 2: Szybko, 3: Turbo
    int opt_fruits = 3; // 1..10 owoców na raz
    int opt_mix    = 1; // 0: Tylko jablka, 1: Mix owocow (@, %, $)
    int opt_pts    = 1; // 0: 1pkt, 1: 5pkt, 2: 10pkt, 3: 25pkt
    int opt_size   = 1; // 0: Mala (40x30), 1: Srednia (80x60), 2: Duza (124x90)
    int opt_check  = 1; // 0: Brak, 1: Szachownica
    int opt_scale  = 1; // 1: 1x1 kratka, 2: 2x2 kratki
    int opt_margin = 1; // 0..4 kolory marginesow

    const char* speed_names[]  = {"WOLNO  ", "SREDNIO", "SZYBKO ", "TURBO  "};
    const int   speed_delays[] = {30000000, 15000000, 7000000, 2500000};
    const int   pts_values[]   = {1, 5, 10, 25};
    const char* size_names[]   = {"MALA (40x30)   ", "SREDNIA (80x60)", "DUZA (124x90)  "};
    const int   size_w[]       = {40, 80, 124};
    const int   size_h[]       = {30, 60, 90};
    const char* margin_names[] = {"CZARNY      ", "GRANATOWY   ", "BORDOWY     ", "SZARY       ", "CIEMNOZIEL. "};
    const unsigned int margin_colors[] = {0x00000000, 0x00000055, 0x00550000, 0x00333333, 0x00003300};

    int cursor = 0;

    while (1) // Główna pętla: Menu -> Gra -> Powrót
    {
        // ================= EKRAN MENU OPCJI =================
        while (1)
        {
            clear_console_buffers();
            ss_text(46, 8, "=== SUPER SNAKE - USTAWIENIA ===", 0x0000FF00, 0x00000000);
            ss_text(38, 10, "W/S: Wybor opcji | A/D: Zmiana | SPACJA: START | Q: Wyjscie", 0x00AAAAAA, 0x00000000);

            const char* labels[8] = {
                "1. Predkosc weza:      ",
                "2. Ilosc owocow:       ",
                "3. Rodzaje owocow:     ",
                "4. Punkty za 1 jablko: ",
                "5. Rozmiar planszy:    ",
                "6. Szachownica w tle:  ",
                "7. Wielkosc segmentu:  ",
                "8. Kolor marginesow:   "
            };

            for (int i = 0; i < 8; i++)
            {
                unsigned int fg = (cursor == i) ? 0x00000000 : 0x00FFFFFF;
                unsigned int bg = (cursor == i) ? 0x00FFFF00 : 0x00000000;
                int row = 16 + i * 3;

                ss_text(36, row, (cursor == i) ? "> " : "  ", 0x00FFFF00, 0x00000000);
                ss_text(38, row, labels[i], fg, bg);

                int vx = 62;
                if (i == 0) ss_text(vx, row, speed_names[opt_speed], 0x0000FFFF, 0x00000000);
                if (i == 1) ss_number(vx, row, opt_fruits, 0x0000FFFF, 0x00000000);
                if (i == 2) ss_text(vx, row, opt_mix ? "MIX (@=1x, %=2x, $=5x)" : "TYLKO JABLKA (@=1x)   ", 0x0000FFFF, 0x00000000);
                if (i == 3) ss_number(vx, row, pts_values[opt_pts], 0x0000FFFF, 0x00000000);
                if (i == 4) ss_text(vx, row, size_names[opt_size], 0x0000FFFF, 0x00000000);
                if (i == 5) ss_text(vx, row, opt_check ? "TAK (SZACHOWNICA)" : "NIE (JEDNOLITE)  ", 0x0000FFFF, 0x00000000);
                if (i == 6) ss_text(vx, row, (opt_scale == 2) ? "KWADRAT 2x2" : "1 OKIENKO (1x1)", 0x0000FFFF, 0x00000000);
                if (i == 7)
                {
                    ss_text(vx, row, margin_names[opt_margin], 0x00FFFFFF, margin_colors[opt_margin]);
                }
            }

            ss_text(48, 45, "[ NACISNIJ SPACJE ABY ZAGRAC ]", 0x0000FF00, 0x00003300);
            scnconsole();

            // Czekamy na wciśnięcie klawisza w menu
            char k = 0;
            while ((k = legacy_get_char_arrows()) == 0);

            if (k == 'q') return;
            if (k == ' ') break; // Start gry!
            if (k == 'w') cursor = (cursor + 7) % 8;
            if (k == 's') cursor = (cursor + 1) % 8;

            if (k == 'd' || k == 'a')
            {
                int dir = (k == 'd') ? 1 : -1;
                if (cursor == 0) opt_speed  = (opt_speed + dir + 4) % 4;
                if (cursor == 1) { opt_fruits += dir; if (opt_fruits < 1) opt_fruits = 10; if (opt_fruits > 10) opt_fruits = 1; }
                if (cursor == 2) opt_mix    = !opt_mix;
                if (cursor == 3) opt_pts    = (opt_pts + dir + 4) % 4;
                if (cursor == 4) opt_size   = (opt_size + dir + 3) % 3;
                if (cursor == 5) opt_check  = !opt_check;
                if (cursor == 6) opt_scale  = (opt_scale == 1) ? 2 : 1;
                if (cursor == 7) opt_margin = (opt_margin + dir + 5) % 5;
            }
        }

        // ================= PRZYGOTOWANIE PLANSZY =================
        int scale = opt_scale;
        int board_w = size_w[opt_size] / scale;
        int board_h = size_h[opt_size] / scale;

        // Wyśrodkowanie planszy na ekranie 128x96 (zostawiamy górne 3 wiersze na wynik)
        int pix_w = board_w * scale;
        int pix_h = board_h * scale;
        int off_x = (128 - pix_w) / 2 + 1;
        int off_y = 3 + (93 - pix_h) / 2;

        int snake_x[600];
        int snake_y[600];
        int length = 4;
        int dir_x = 1;
        int dir_y = 0;
        int score = 0;
        int game_over = 0;

        for (int i = 0; i < length; i++)
        {
            snake_x[i] = (board_w / 2) - i;
            snake_y[i] = board_h / 2;
        }

        // Tablica owoców (do 10 sztuk)
        int fx[10], fy[10], ftype[10]; // ftype: 0=jablko, 1=sliwka, 2=zloty owoc
        for (int i = 0; i < opt_fruits; i++)
        {
            fx[i] = rand_range(0, board_w - 1);
            fy[i] = rand_range(0, board_h - 1);
            ftype[i] = opt_mix ? rand_range(0, 2) : 0;
        }

        // ================= PĘTLA ROZGRYWKI =================
        while (!game_over)
        {
            char key = legacy_get_char_arrows();
            if (key == 'w' && dir_y != 1)  { dir_x = 0;  dir_y = -1; }
            if (key == 's' && dir_y != -1) { dir_x = 0;  dir_y = 1;  }
            if (key == 'a' && dir_x != 1)  { dir_x = -1; dir_y = 0;  }
            if (key == 'd' && dir_x != -1) { dir_x = 1;  dir_y = 0;  }
            if (key == 'q') return;

            for (int i = length - 1; i > 0; i--)
            {
                snake_x[i] = snake_x[i - 1];
                snake_y[i] = snake_y[i - 1];
            }
            snake_x[0] += dir_x;
            snake_y[0] += dir_y;

            // Kolizja z granicami planszy
            if (snake_x[0] < 0 || snake_x[0] >= board_w || snake_y[0] < 0 || snake_y[0] >= board_h)
                game_over = 1;

            // Kolizja z ogonem
            for (int i = 1; i < length; i++)
            {
                if (snake_x[0] == snake_x[i] && snake_y[0] == snake_y[i])
                    game_over = 1;
            }

            // Sprawdzanie zjedzenia któregokolwiek z owoców
            for (int f = 0; f < opt_fruits; f++)
            {
                if (snake_x[0] == fx[f] && snake_y[0] == fy[f])
                {
                    int mult = (ftype[f] == 0) ? 1 : ((ftype[f] == 1) ? 2 : 5);
                    score += pts_values[opt_pts] * mult;
                    if (length < 599) length++;

                    fx[f] = rand_range(0, board_w - 1);
                    fy[f] = rand_range(0, board_h - 1);
                    ftype[f] = opt_mix ? rand_range(0, 2) : 0;
                }
            }

            // 1. Wypełnienie całego ekranu kolorem marginesów
            unsigned int m_col = margin_colors[opt_margin];
            for (int y = 1; y <= 96; y++)
            {
                for (int x = 1; x <= 128; x++)
                    drawchar(x, y, ' ', 0x00000000, m_col);
            }

            // 2. Górny pasek stanu
            for (int x = 1; x <= 128; x++)
                drawchar(x, 1, ' ', 0x00000000, 0x00111111);
            ss_text(2, 1, "WYNIK: ", 0x00FFFFFF, 0x00111111);
            ss_number(9, 1, score, 0x00FFFF00, 0x00111111);
            ss_text(110, 1, "[Q] WYJSCIE", 0x00CCCCCC, 0x00111111);

            // 3. Ramka dookoła planszy
            for (int x = off_x - 1; x <= off_x + pix_w; x++)
            {
                if (x >= 1 && x <= 128)
                {
                    drawchar(x, off_y - 1,     '#', 0x00FFFFFF, 0x00444444);
                    drawchar(x, off_y + pix_h, '#', 0x00FFFFFF, 0x00444444);
                }
            }
            for (int y = off_y - 1; y <= off_y + pix_h; y++)
            {
                if (y >= 1 && y <= 96)
                {
                    drawchar(off_x - 1,     y, '#', 0x00FFFFFF, 0x00444444);
                    drawchar(off_x + pix_w, y, '#', 0x00FFFFFF, 0x00444444);
                }
            }

            // 4. Tło planszy (szachownica lub jednolite)
            for (int gy = 0; gy < board_h; gy++)
            {
for (int gx = 0; gx < board_w; gx++)
{
unsigned int tile_bg = 0x00081808;
if (opt_check)
tile_bg = ((gx + gy) % 2 == 0) ? 0x00102810 : 0x00183818;
ss_draw_cell(gx, gy, off_x, off_y, scale, ' ', 0x00000000, tile_bg);
}
}
// 5. Owoce
for (int f = 0; f < opt_fruits; f++)
{
char fchar = '@';
unsigned int f_fg = 0x00FFFF00;
unsigned int f_bg = 0x00CC0000; // Czerwone jabłko
if (ftype[f] == 1) { fchar = '%'; f_fg = 0x00FFFFFF; f_bg = 0x008800AA; } // Fioletowa śliwka
if (ftype[f] == 2) { fchar = '$'; f_fg = 0x00000000; f_bg = 0x00FFCC00; } // Złoty owoc
ss_draw_cell(fx[f], fy[f], off_x, off_y, scale, fchar, f_fg, f_bg);
}
// 6. Wąż
for (int i = 0; i < length; i++)
{
if (i == 0)
ss_draw_cell(snake_x[i], snake_y[i], off_x, off_y, scale, 'O', 0x00000000, 0x0000FF00);
else
ss_draw_cell(snake_x[i], snake_y[i], off_x, off_y, scale, 'o', 0x00002200, 0x0000AA00);
}
scnconsole();
// Opóźnienie pętli zależne od wybranej prędkości
for (volatile int d = 0; d < speed_delays[opt_speed]; d++);
}
// ================= EKRAN GAME OVER =================
ss_text(50, 44, "    KONIEC GRY!    ", 0x00FFFFFF, 0x00AA0000);
ss_text(50, 45, " WYNIK:            ", 0x00FFFF00, 0x00550000);
ss_number(58, 45, score, 0x00FFFFFF, 0x00550000);
ss_text(50, 46, " [M] MENU OPCJI    ", 0x0000FF00, 0x00330000);
ss_text(50, 47, " [Q] WYJSCIE       ", 0x00CCCCCC, 0x00330000);
scnconsole();
while (1)
{
char end_k = legacy_get_char_arrows();
if (end_k == 'm') break;  // Wraca do menu ustawień
if (end_k == 'q') return; // Wychodzi z gry
}
}
}
// ================= SUPER SAPER (PENTIUM / MODERN EDITION) =================

static void ms_text(int x, int y, const char* txt, unsigned int fg, unsigned int bg)
{
    int i = 0;
    while (txt[i] != '\0')
    {
        if (x + i >= 1 && x + i <= 128 && y >= 1 && y <= 96)
            drawchar(x + i, y, txt[i], fg, bg);
        i++;
    }
}

static void ms_number(int x, int y, int num, unsigned int fg, unsigned int bg)
{
    int neg = 0;
    if (num < 0) { neg = 1; num = -num; }
    char buf[12];
    int len = 0;
    if (num == 0) buf[len++] = '0';
    else
    {
        while (num > 0 && len < 10)
        {
            buf[len++] = '0' + (num % 10);
            num /= 10;
        }
    }
    if (neg) buf[len++] = '-';

    for (int i = 0; i < len; i++)
    {
        if (x + i <= 128)
            drawchar(x + i, y, buf[len - 1 - i], fg, bg);
    }
}

// Bezpośrednie rysowanie jednego kafelka (obsługuje tryb szybki dla Pentiuma!)
static void ms_draw_tile(int gx, int gy, int off_x, int off_y, int scale, int is_cursor,
                         unsigned char state, unsigned char adj, int theme, int fast_pentium)
{
    // Palety kolorów zależne od motywu
    unsigned int hidden_bg  = (theme == 0) ? 0x00888888 : ((theme == 1) ? 0x00003300 : 0x00003366);
    unsigned int hidden_fg  = (theme == 0) ? 0x00CCCCCC : ((theme == 1) ? 0x0000AA00 : 0x004488CC);
    unsigned int open_bg    = (theme == 0) ? 0x00222222 : ((theme == 1) ? 0x00001100 : 0x00001122);
    unsigned int cursor_bg  = 0x00FFFF00;

    char ch = ' ';
    unsigned int fg = 0x00FFFFFF;
    unsigned int bg = hidden_bg;

    if (state == 0) // Zakryte pole
    {
        ch = '.';
        fg = hidden_fg;
        bg = hidden_bg;
    }
    else if (state == 2) // Flaga
    {
        ch = 'F';
        fg = 0x00FFFFFF;
        bg = 0x00CC0000;
    }
    else if (state == 3) // Znak zapytania
    {
        ch = '?';
        fg = 0x00000000;
        bg = 0x00FFAA00;
    }
    else if (state == 4) // Wybuchnięta mina
    {
        ch = '*';
        fg = 0x00FFFF00;
        bg = 0x00FF0000;
    }
    else if (state == 1) // Odkryte pole
    {
        bg = open_bg;
        if (adj == 0)
        {
            ch = ' ';
        }
        else
        {
            ch = '0' + adj;
            // Klasyczne kolory cyfr z Sapera
            if (adj == 1) fg = 0x004488FF;
            else if (adj == 2) fg = 0x0000FF00;
            else if (adj == 3) fg = 0x00FF4444;
            else if (adj == 4) fg = 0x00AA44FF;
            else if (adj == 5) fg = 0x00FF8800;
            else if (adj == 6) fg = 0x0000FFFF;
            else fg = 0x00FFFFFF;
        }
    }

    if (is_cursor)
    {
        bg = cursor_bg;
        fg = 0x00000000;
        if (state == 0) ch = '+';
    }

    int sx = off_x + gx * scale;
    int sy = off_y + gy * scale;

    for (int dy = 0; dy < scale; dy++)
    {
        for (int dx = 0; dx < scale; dx++)
        {
            int px = sx + dx;
            int py = sy + dy;
            if (px >= 1 && px <= 128 && py >= 1 && py <= 96)
            {
                char draw_c = (dx == 0 && dy == 0) ? ch : ' ';
                drawchar(px, py, draw_c, fg, bg);

                // TRYB PENTIUM: Aktualizujemy od razu tylko ten 1 piksel znakowy na ekranie!
                if (fast_pentium)
                    cb_draw_char(px - 1, py - 1, draw_c, fg, bg);
            }
        }
    }
}

void supersaper(void)
{
    // Ustawienia domyślne
    int opt_hw     = 0; // 0: Stary komp (Pentium - szybkie odswiezanie), 1: Nowy komp (pelne)
    int opt_size   = 1; // 0: 10x10, 1: 20x15, 2: 35x22, 3: 55x38
    int opt_diff   = 1; // 0: Latwy (10%), 1: Sredni (15%), 2: Trudny (22%), 3: Hardcore (30%)
    int opt_scale  = 2; // 1: 1x1, 2: 2x2
    int opt_qmark  = 1; // 0: Tylko Flaga, 1: Flaga + Znak zapytania (?)
    int opt_theme  = 0; // 0: Win95 Szary, 1: Matrix Zielony, 2: Ocean Niebieski

    const char* hw_names[]    = {"STARY KOMP (PENTIUM - SZYBKI)", "NOWY KOMP (PELNE ODSWIEZANIE)"};
    const char* size_names[]  = {"MALA (10x10)   ", "SREDNIA (20x15)", "DUZA (35x22)   ", "OGROMNA (55x38)"};
    const int   size_w[]      = {10, 20, 35, 55};
    const int   size_h[]      = {10, 15, 22, 38};
    const char* diff_names[]  = {"LATWY (10% MIN)   ", "SREDNI (15% MIN)  ", "TRUDNY (22% MIN)  ", "HARDCORE (30% MIN)"};
    const int   diff_pct[]    = {10, 15, 22, 30};
    const char* theme_names[] = {"KLASYCZNY WIN95", "ZIELONY MATRIX ", "NIEBIESKI OCEAN"};

    int cursor = 0;

    // Tablice planszy (maks. 60x42)
    static unsigned char mines[60][42];   // 1 = mina, 0 = pusto
    static unsigned char state[60][42];   // 0 = zakryte, 1 = odkryte, 2 = flaga, 3 = '?', 4 = wybuch
    static unsigned char adj[60][42];     // liczba min dookola (0..8)
    static int qx[2600], qy[2600];        // kolejka BFS do odkrywania pustych pol bez rekurencji

    while (1)
    {
        // ================= MENU OPCJI =================
        while (1)
        {
            clear_console_buffers();
            ms_text(44, 6, "=== SUPER SAPER - KONFIGURACJA ===", 0x0000FFFF, 0x00000000);
            ms_text(36, 8, "W/S: Wybor | A/D: Zmiana | SPACJA: START | Q: Wyjscie", 0x00AAAAAA, 0x00000000);

            const char* labels[6] = {
                "1. Tryb sprzetu (CPU):  ",
                "2. Rozmiar planszy:     ",
                "3. Poziom trudnosci:    ",
                "4. Wielkosc kafelkow:   ",
                "5. Znaki zapytania (?): ",
                "6. Motyw kolorystyczny: "
            };

            for (int i = 0; i < 6; i++)
            {
                unsigned int fg = (cursor == i) ? 0x00000000 : 0x00FFFFFF;
                unsigned int bg = (cursor == i) ? 0x00FFFF00 : 0x00000000;
                int row = 14 + i * 3;

                ms_text(34, row, (cursor == i) ? "> " : "  ", 0x00FFFF00, 0x00000000);
                ms_text(36, row, labels[i], fg, bg);

                int vx = 61;
                if (i == 0) ms_text(vx, row, hw_names[opt_hw], (opt_hw == 0) ? 0x0000FF00 : 0x0000FFFF, 0x00000000);
                if (i == 1) ms_text(vx, row, size_names[opt_size], 0x0000FFFF, 0x00000000);
                if (i == 2) ms_text(vx, row, diff_names[opt_diff], 0x0000FFFF, 0x00000000);
                if (i == 3) ms_text(vx, row, (opt_scale == 2) ? "DUZE KWADRATY 2x2" : "MALE KRATKI 1x1  ", 0x0000FFFF, 0x00000000);
                if (i == 4) ms_text(vx, row, opt_qmark ? "WLACZONE (F -> ?)" : "WYLACZONE (TYLKO F)", 0x0000FFFF, 0x00000000);
                if (i == 5) ms_text(vx, row, theme_names[opt_theme], 0x0000FFFF, 0x00000000);
            }

            ms_text(36, 36, "STEROWANIE W GRZE:", 0x00FFFF00, 0x00000000);
            ms_text(36, 38, "W/A/S/D - Ruch kursorem   |   SPACJA - Odkryj pole", 0x00CCCCCC, 0x00000000);
            ms_text(36, 40, "F - Postaw Flage / ?      |   Q - Wyjscie do menu", 0x00CCCCCC, 0x00000000);

            ms_text(47, 46, "[ NACISNIJ SPACJE ABY ZAGRAC ]", 0x0000FF00, 0x00003300);
            scnconsole();

            char k = 0;
            while ((k = legacy_get_char_arrows()) == 0);

            if (k == 'q') return;
            if (k == ' ') break;
            if (k == 'w') cursor = (cursor + 5) % 6;
            if (k == 's') cursor = (cursor + 1) % 6;

            if (k == 'd' || k == 'a')
            {
                int dir = (k == 'd') ? 1 : -1;
                if (cursor == 0) opt_hw    = !opt_hw;
                if (cursor == 1)
                {
                    opt_size = (opt_size + dir + 4) % 4;
                    // Dla ogromnej planszy automatycznie ustawiamy skalę 1x1, żeby zmieściła się na ekranie
                    if (opt_size == 3) opt_scale = 1;
                }
                if (cursor == 2) opt_diff  = (opt_diff + dir + 4) % 4;
                if (cursor == 3)
                {
                    if (opt_size != 3) opt_scale = (opt_scale == 1) ? 2 : 1;
                }
                if (cursor == 4) opt_qmark = !opt_qmark;
                if (cursor == 5) opt_theme = (opt_theme + dir + 3) % 3;
            }
        }

        // ================= INICJALIZACJA GRY =================
        int bw = size_w[opt_size];
        int bh = size_h[opt_size];
        int scale = opt_scale;
        int fast_pentium = (opt_hw == 0) ? 1 : 0;

        int total_cells = bw * bh;
        int total_mines = (total_cells * diff_pct[opt_diff]) / 100;
        if (total_mines < 1) total_mines = 1;

        for (int x = 0; x < bw; x++)
        {
            for (int y = 0; y < bh; y++)
            {
                mines[x][y] = 0;
                state[x][y] = 0;
                adj[x][y] = 0;
            }
        }

        int pix_w = bw * scale;
        int pix_h = bh * scale;
        int off_x = (128 - pix_w) / 2 + 1;
        int off_y = 4 + (91 - pix_h) / 2;

        int cx = bw / 2;
        int cy = bh / 2;
        int first_click = 1;
        int flags_placed = 0;
        int revealed_count = 0;
        int game_state = 0; // 0 = trwa, 1 = wygrana, 2 = przegrana

        // Pełne narysowanie ekranu na start
        clear_console_buffers();
        for (int x = 1; x <= 128; x++) drawchar(x, 1, ' ', 0x00FFFFFF, 0x00111122);
        ms_text(2, 1, "MINY: ", 0x00FFFFFF, 0x00111122);
        ms_number(8, 1, total_mines, 0x00FF5555, 0x00111122);
        ms_text(20, 1, fast_pentium ? "[CPU: PENTIUM FAST]" : "[CPU: MODERN FULL]", 0x0000FF00, 0x00111122);
        ms_text(98, 1, "[SPACJA] Odkryj [F] Flaga", 0x00CCCCCC, 0x00111122);

        // Ramka wokół planszy
        for (int x = off_x - 1; x <= off_x + pix_w; x++)
        {
            if (x >= 1 && x <= 128)
            {
                drawchar(x, off_y - 1,     '#', 0x00FFFFFF, 0x00333333);
                drawchar(x, off_y + pix_h, '#', 0x00FFFFFF, 0x00333333);
            }
        }
        for (int y = off_y - 1; y <= off_y + pix_h; y++)
        {
            if (y >= 1 && y <= 96)
            {
                drawchar(off_x - 1,     y, '#', 0x00FFFFFF, 0x00333333);
drawchar(off_x + pix_w, y, '#', 0x00FFFFFF, 0x00333333);
}
}
for (int y = 0; y < bh; y++)
for (int x = 0; x < bw; x++)
ms_draw_tile(x, y, off_x, off_y, scale, (x == cx && y == cy), state[x][y], adj[x][y], opt_theme, 0);
scnconsole(); // Zawsze raz na starcie wysyłamy całą planszę na ekran
// ================= PĘTLA ROZGRYWKI =================
while (game_state == 0)
{
char k = legacy_get_char_arrows();
if (k == 0) continue;
if (k == 'q') break;
int old_cx = cx;
int old_cy = cy;
int need_full_redraw = 0;
// Ruch kursorem
if (k == 'w' && cy > 0)      cy--;
if (k == 's' && cy < bh - 1) cy++;
if (k == 'a' && cx > 0)      cx--;
if (k == 'd' && cx < bw - 1) cx++;
if (old_cx != cx || old_cy != cy)
{
if (fast_pentium)
{
// PENTIUM: Przerysowujemy TYLKO 2 kafelki (stary i nowy kursor)!
ms_draw_tile(old_cx, old_cy, off_x, off_y, scale, 0, state[old_cx][old_cy], adj[old_cx][old_cy], opt_theme, 1);
ms_draw_tile(cx, cy,         off_x, off_y, scale, 1, state[cx][cy],         adj[cx][cy],         opt_theme, 1);
}
else
{
need_full_redraw = 1;
}
}
// Stawianie flagi (F)
if (k == 'f' && state[cx][cy] != 1)
{
if (state[cx][cy] == 0)
{
state[cx][cy] = 2;
flags_placed++;
}
else if (state[cx][cy] == 2)
{
flags_placed--;
state[cx][cy] = opt_qmark ? 3 : 0;
}
else if (state[cx][cy] == 3)
{
state[cx][cy] = 0;
}
// Aktualizacja licznika min na górnym pasku
ms_text(8, 1, "    ", 0x00FFFFFF, 0x00111122);
ms_number(8, 1, total_mines - flags_placed, 0x00FF5555, 0x00111122);
if (fast_pentium)
{
for (int i = 7; i < 14; i++)
cb_draw_char(i, 0, buforc[i][0], bufor[0][i][0], bufor[1][i][0]);
ms_draw_tile(cx, cy, off_x, off_y, scale, 1, state[cx][cy], adj[cx][cy], opt_theme, 1);
}
else
{
need_full_redraw = 1;
}
}
// Odkrywanie pola (SPACJA)
if (k == ' ' && state[cx][cy] == 0)
{
// Pierwszy ruch: losujemy miny z dala od kursora (bezpieczny start!)
if (first_click)
{
first_click = 0;
int placed = 0;
while (placed < total_mines)
{
int rx = rand_range(0, bw - 1);
int ry = rand_range(0, bh - 1);
int dist_x = (rx > cx) ? (rx - cx) : (cx - rx);
int dist_y = (ry > cy) ? (ry - cy) : (cy - ry);
if (mines[rx][ry] == 0 && (dist_x > 1 || dist_y > 1))
{
mines[rx][ry] = 1;
placed++;
}
}
// Obliczamy sąsiednie miny dla każdego pola
for (int x = 0; x < bw; x++)
{
for (int y = 0; y < bh; y++)
{
int cnt = 0;
for (int dx = -1; dx <= 1; dx++)
{
for (int dy = -1; dy <= 1; dy++)
{
int nx = x + dx, ny = y + dy;
if (nx >= 0 && nx < bw && ny >= 0 && ny < bh && mines[nx][ny])
cnt++;
}
}
adj[x][y] = cnt;
}
}
}
// Trafienie na minę!
if (mines[cx][cy] == 1)
{
game_state = 2; // Przegrana
for (int x = 0; x < bw; x++)
for (int y = 0; y < bh; y++)
if (mines[x][y] == 1) state[x][y] = 4;
need_full_redraw = 1;
}
else
{
// Bezpieczne pole - odkrywanie BFS (bez rekurencji!)
int head = 0, tail = 0;
qx[tail] = cx;
qy[tail] = cy;
tail++;
state[cx][cy] = 1;
revealed_count++;
if (fast_pentium)
ms_draw_tile(cx, cy, off_x, off_y, scale, 1, 1, adj[cx][cy], opt_theme, 1);
while (head < tail)
{
int cur_x = qx[head];
int cur_y = qy[head];
head++;
if (adj[cur_x][cur_y] == 0)
{
for (int dx = -1; dx <= 1; dx++)
{
for (int dy = -1; dy <= 1; dy++)
{
int nx = cur_x + dx;
int ny = cur_y + dy;
if (nx >= 0 && nx < bw && ny >= 0 && ny < bh && state[nx][ny] == 0 && mines[nx][ny] == 0)
{
state[nx][ny] = 1;
revealed_count++;
qx[tail] = nx;
qy[tail] = ny;
tail++;
if (fast_pentium)
ms_draw_tile(nx, ny, off_x, off_y, scale, (nx == cx && ny == cy), 1, adj[nx][ny], opt_theme, 1);
}
}
}
}
}
if (!fast_pentium)
need_full_redraw = 1;
// Sprawdzenie wygranej
if (revealed_count >= total_cells - total_mines)
{
game_state = 1;
need_full_redraw = 1;
}
}
}
// Odświeżenie pełne (dla nowoczesnych CPU lub końca gry)
if (need_full_redraw)
{
for (int y = 0; y < bh; y++)
for (int x = 0; x < bw; x++)
ms_draw_tile(x, y, off_x, off_y, scale, (x == cx && y == cy), state[x][y], adj[x][y], opt_theme, 0);
scnconsole();
}
}
if (game_state == 0) return; // Wciśnięto 'q' w trakcie gry
// ================= EKRAN WYGRANEJ / PRZEGRANEJ =================
if (game_state == 1)
ms_text(48, 2, " WYGRANA! BRAWO! [M] Menu [Q] Wyjdz ", 0x00000000, 0x0000FF00);
else
ms_text(48, 2, " BUM! TRAFILES NA MINE! [M] Menu [Q] Wyjdz ", 0x00FFFFFF, 0x00CC0000);
scnconsole();
while (1)
{
char end_k = legacy_get_char_arrows();
if (end_k == 'm') break;
if (end_k == 'q') return;
}
}
}
// ================= GRA REVERSI (OTHELLO) Z OKNEM OPCJI =================

static void rev_text(int x, int y, const char* txt, unsigned int fg, unsigned int bg)
{
    int i = 0;
    while (txt[i] != '\0')
    {
        if (x + i >= 1 && x + i <= 128 && y >= 1 && y <= 96)
            drawchar(x + i, y, txt[i], fg, bg);
        i++;
    }
}

static void rev_num(int x, int y, int num, unsigned int fg, unsigned int bg)
{
    if (num < 0) num = 0;
    char buf[8];
    int len = 0;
    if (num == 0) buf[len++] = '0';
    else
    {
        while (num > 0 && len < 7)
        {
            buf[len++] = '0' + (num % 10);
            num /= 10;
        }
    }
    for (int i = 0; i < len; i++)
    {
        if (x + i <= 128)
            drawchar(x + i, y, buf[len - 1 - i], fg, bg);
    }
}

// Sprawdza, ile pionków przeciwnika zostałoby przejętych po postawieniu pionka na (gx, gy)
static int rev_count_flips(int board[8][8], int gx, int gy, int player)
{
    if (gx < 0 || gx >= 8 || gy < 0 || gy >= 8 || board[gx][gy] != 0)
        return 0;

    int opp = (player == 1) ? 2 : 1;
    int total_flips = 0;

    for (int dx = -1; dx <= 1; dx++)
    {
        for (int dy = -1; dy <= 1; dy++)
        {
            if (dx == 0 && dy == 0) continue;

            int nx = gx + dx;
            int ny = gy + dy;
            int count = 0;

            while (nx >= 0 && nx < 8 && ny >= 0 && ny < 8 && board[nx][ny] == opp)
            {
                count++;
                nx += dx;
                ny += dy;
            }

            if (count > 0 && nx >= 0 && nx < 8 && ny >= 0 && ny < 8 && board[nx][ny] == player)
            {
                total_flips += count;
            }
        }
    }
    return total_flips;
}

// Stawia pionek i odwraca wszystkie przejęte pionki przeciwnika
static void rev_make_move(int board[8][8], int gx, int gy, int player)
{
    int opp = (player == 1) ? 2 : 1;
    board[gx][gy] = player;

    for (int dx = -1; dx <= 1; dx++)
    {
        for (int dy = -1; dy <= 1; dy++)
        {
            if (dx == 0 && dy == 0) continue;

            int nx = gx + dx;
            int ny = gy + dy;
            int count = 0;

            while (nx >= 0 && nx < 8 && ny >= 0 && ny < 8 && board[nx][ny] == opp)
            {
                count++;
                nx += dx;
                ny += dy;
            }

            if (count > 0 && nx >= 0 && nx < 8 && ny >= 0 && ny < 8 && board[nx][ny] == player)
            {
                int fx = gx + dx;
                int fy = gy + dy;
                for (int i = 0; i < count; i++)
                {
                    board[fx][fy] = player;
                    fx += dx;
                    fy += dy;
                }
            }
        }
    }
}

// Sprawdza, czy gracz ma chociaż jeden legalny ruch
static int rev_has_moves(int board[8][8], int player)
{
    for (int x = 0; x < 8; x++)
        for (int y = 0; y < 8; y++)
            if (rev_count_flips(board, x, y, player) > 0)
                return 1;
    return 0;
}

void reversi_game(void)
{
    const char* modes[]  = {"1 GRACZ (VS CPU)  ", "2 GRACZY (LOKALNY)"};
    const char* ai_lvl[] = {"LATWY (LOSOWY)    ", "SREDNI (ZACHLANNY)", "TRUDNY (TAKTYCZNY)"};
    const char* scales[] = {"DUZE (6x6 KRATEK) ", "SREDNIE (4x4)     "};
    const char* hints[]  = {"WLACZONE (KROPKI) ", "WYLACZONE         "};
    const char* themes[] = {"ZIELONY STOL      ", "DREWNIANY BRAZ    ", "CYBER NIEBIESKI   "};

    MenuItem menu[] = {
        {"Tryb rozgrywki",    MENU_LIST,   0, 0, 1, 1, modes,  0},
        {"Poziom bota CPU",   MENU_LIST,   1, 0, 2, 1, ai_lvl, 0},
        {"Rozmiar kafelkow",  MENU_LIST,   0, 0, 1, 1, scales, 0},
        {"Podpowiedzi ruchow",MENU_LIST,   0, 0, 1, 1, hints,  0},
        {"Motyw planszy",     MENU_LIST,   0, 0, 2, 1, themes, 0},
        {"ROZPOCZNIJ GRE",    MENU_ACTION, 0, 0, 0, 0, 0,      0}
    };

    while (1)
    {
        clear_console_buffers();

        // Wywołanie Twojego nowego okienka dialogowego!
        int start = show_menu_box(22, 16, 84, 18, "REVERSI (OTHELLO) - USTAWIENIA", menu, 6, 0x00102810, 0x00007700);
        if (start == 0) return; // Wyjście klawiszem Q

        int vs_cpu     = (menu[0].value == 0);
        int cpu_level  = menu[1].value;
        int tile_size  = (menu[2].value == 0) ? 6 : 4;
        int show_hints = (menu[3].value == 0);
        int theme      = menu[4].value;

        // Kolory planszy według wybranego motywu
        unsigned int c_light = (theme == 0) ? 0x00185518 : ((theme == 1) ? 0x00664422 : 0x00183366);
        unsigned int c_dark  = (theme == 0) ? 0x00103D10 : ((theme == 1) ? 0x00442B11 : 0x00102244);

        // Inicjalizacja planszy 8x8
        int board[8][8];
        for (int x = 0; x < 8; x++)
            for (int y = 0; y < 8; y++)
                board[x][y] = 0;

        // Klasyczne ustawienie początkowe na środku
        board[3][3] = 2;
        board[4][4] = 2;
        board[3][4] = 1;
        board[4][3] = 1;

        int turn = 1; // 1 = Gracz 1 (Czerwony), 2 = Gracz 2 / CPU (Biały)
        int cx = 3, cy = 2;
        int game_over = 0;
        const char* status_msg = "TWOJ RUCH!         ";

        int board_pix = 8 * tile_size;
        int off_x = 12;
        int off_y = (96 - board_pix) / 2 + 1;

        while (1)
        {
            // Zliczanie aktualnych punktów obu graczy
            int p1_score = 0, p2_score = 0;
            for (int x = 0; x < 8; x++)
            {
                for (int y = 0; y < 8; y++)
                {
                    if (board[x][y] == 1) p1_score++;
                    if (board[x][y] == 2) p2_score++;
                }
            }

            // Sprawdzanie, czy ktoś w ogóle może wykonać ruch
            if (!game_over)
            {
                if (!rev_has_moves(board, turn))
                {
                    int next_turn = (turn == 1) ? 2 : 1;
                    if (!rev_has_moves(board, next_turn))
                    {
                        game_over = 1; // Brak ruchów dla obu graczy -> koniec gry
                    }
                    else
                    {
                        turn = next_turn;
                        status_msg = "BRAK RUCHU - PASS! ";
                    }
                }
            }

            // ================= RYSOWANIE PLANSZY I PANELU =================
            clear_console_buffers();

            // Ramka wokół planszy
            for (int x = off_x - 1; x <= off_x + board_pix; x++)
            {
                drawchar(x, off_y - 1,         '#', 0x00CCCCCC, 0x00222222);
                drawchar(x, off_y + board_pix, '#', 0x00CCCCCC, 0x00222222);
            }
            for (int y = off_y - 1; y <= off_y + board_pix; y++)
            {
                drawchar(off_x - 1,         y, '#', 0x00CCCCCC, 0x00222222);
                drawchar(off_x + board_pix, y, '#', 0x00CCCCCC, 0x00222222);
            }

            // Kafelki 8x8 + pionki + podpowiedzi + kursor
            for (int gy = 0; gy < 8; gy++)
            {
                for (int gx = 0; gx < 8; gx++)
                {
                    unsigned int tile_bg = ((gx + gy) % 2 == 0) ? c_light : c_dark;
                    int is_cur = (!game_over && gx == cx && gy == cy);
                    int valid = (!game_over && rev_count_flips(board, gx, gy, turn) > 0);

                    int sx = off_x + gx * tile_size;
                    int sy = off_y + gy * tile_size;

                    for (int dy = 0; dy < tile_size; dy++)
                    {
                        for (int dx = 0; dx < tile_size; dx++)
                        {
                            unsigned int cell_bg = tile_bg;
                            unsigned int cell_fg = 0x00FFFFFF;
                            char ch = ' ';

                            // Żółta ramka kursora na brzegach kafelka
                            if (is_cur && (dx == 0 || dx == tile_size - 1 || dy == 0 || dy == tile_size - 1))
                            {
                                cell_bg = 0x00FFFF00;
                            }
                            // Rysowanie pionka w środku kafelka
                            else if (board[gx][gy] != 0 && dx > 0 && dx < tile_size - 1 && dy > 0 && dy < tile_size - 1)
                            {
                                if (board[gx][gy] == 1)
                                {
                                    cell_bg = 0x00CC0000; // Czerwony pionek Gracza 1
                                    ch = 'O';
                                    cell_fg = 0x00FF8888;
                                }
                                else
                                {
                                    cell_bg = 0x00EEEEEE; // Biały pionek Gracza 2 / CPU
                                    ch = '@';
                                    cell_fg = 0x00333333;
                                }
                            }
                            // Kropka podpowiedzi na środku pustego dozwolonego pola
                            else if (show_hints && valid && dx == tile_size / 2 && dy == tile_size / 2)
                            {
                                ch = '+';
                                cell_fg = 0x00FFFF00;
                            }

                            drawchar(sx + dx, sy + dy, ch, cell_fg, cell_bg);
                        }
                    }
                }
            }

            // Prawy panel informacyjny
            int px = off_x + board_pix + 6;
            rev_text(px, off_y,      "=== REVERSI (OTHELLO) ===", 0x0000FFFF, 0x00000000);
            rev_text(px, off_y + 3,  "GRACZ 1 (CZERWONY): ", 0x00FF5555, 0x00000000);
            rev_num (px + 20, off_y + 3, p1_score, 0x00FFFFFF, 0x00000000);

            rev_text(px, off_y + 5,  vs_cpu ? "BOT CPU (BIALY):    " : "GRACZ 2 (BIALY):    ", 0x00EEEEEE, 0x00000000);
rev_num (px + 20, off_y + 5, p2_score, 0x00FFFFFF, 0x00000000);
if (!game_over)
{
rev_text(px, off_y + 9, "AKTUALNA TURA:", 0x00AAAAAA, 0x00000000);
if (turn == 1)
rev_text(px, off_y + 11, ">> GRACZ 1 (CZERWONY) <<", 0x00FFFFFF, 0x00AA0000);
else
rev_text(px, off_y + 11, vs_cpu ? ">> MYSLI BOT CPU...   <<" : ">> GRACZ 2 (BIALY)    <<", 0x00000000, 0x00DDDDDD);
rev_text(px, off_y + 14, status_msg, 0x00FFFF00, 0x00000000);
}
else
{
rev_text(px, off_y + 9, "=== KONIEC GRY! ===", 0x00FFFF00, 0x00000000);
if (p1_score > p2_score)
rev_text(px, off_y + 11, "WYGRYWA GRACZ 1!   ", 0x0000FF00, 0x00003300);
else if (p2_score > p1_score)
rev_text(px, off_y + 11, vs_cpu ? "WYGRYWA BOT CPU!   " : "WYGRYWA GRACZ 2!   ", 0x0000FFFF, 0x00002244);
else
rev_text(px, off_y + 11, "REMIS!             ", 0x00FFFF00, 0x00333300);
rev_text(px, off_y + 14, "[M] Wroc do opcji  ", 0x0000FF00, 0x00000000);
rev_text(px, off_y + 16, "[Q] Wyjdz do LOTOS ", 0x00CCCCCC, 0x00000000);
}
rev_text(px, off_y + 20, "STEROWANIE:", 0x00888888, 0x00000000);
rev_text(px, off_y + 22, "W/A/S/D - Kursor", 0x00AAAAAA, 0x00000000);
rev_text(px, off_y + 24, "SPACJA  - Postaw pionek", 0x00AAAAAA, 0x00000000);
rev_text(px, off_y + 26, "Q       - Wyjscie", 0x00AAAAAA, 0x00000000);
scnconsole();
// ================= LOGIKA KOŃCA GRY / RUCHU CPU / GRACZA =================
if (game_over)
{
char ek = 0;
while ((ek = legacy_get_char_arrows()) == 0);
if (ek == 'm') break;  // Powrót do show_menu_box
if (ek == 'q') return; // Wyjście do konsoli
continue;
}
// Ruch Bota CPU
if (vs_cpu && turn == 2)
{
for (volatile int d = 0; d < 25000000; d++); // Chwila "namysłu" bota
int best_x = -1, best_y = -1;
int best_score = -9999;
for (int x = 0; x < 8; x++)
{
for (int y = 0; y < 8; y++)
{
int flips = rev_count_flips(board, x, y, 2);
if (flips > 0)
{
int eval = flips;
if (cpu_level == 0)
{
eval = rand_range(1, 100); // Losowy
}
else if (cpu_level == 2)
{
// Taktyka: ogromny bonus za narożniki, kara za pola tuż obok narożników
if ((x == 0 || x == 7) && (y == 0 || y == 7)) eval += 50;
else if ((x <= 1 || x >= 6) && (y <= 1 || y >= 6)) eval -= 15;
else if (x == 0 || x == 7 || y == 0 || y == 7) eval += 10;
}
if (eval > best_score)
{
best_score = eval;
best_x = x;
best_y = y;
}
}
}
}
if (best_x != -1)
{
rev_make_move(board, best_x, best_y, 2);
turn = 1;
status_msg = "TWOJ RUCH!         ";
}
continue;
}
// Ruch człowieka
char k = 0;
while ((k = legacy_get_char_arrows()) == 0);
if (k == 'q') return;
if (k == 'w' && cy > 0) cy--;
if (k == 's' && cy < 7) cy++;
if (k == 'a' && cx > 0) cx--;
if (k == 'd' && cx < 7) cx++;
if (k == ' ')
{
if (rev_count_flips(board, cx, cy, turn) > 0)
{
rev_make_move(board, cx, cy, turn);
turn = (turn == 1) ? 2 : 1;
status_msg = "DOBRY RUCH!        ";
}
else
{
status_msg = "NIEDOZWOLONY RUCH! ";
}
}
}
}
}
// ================= PAC-MAN 128 POZIOMOW (LOTOS 2D ENGINE) =================

static void pm_text(int x, int y, const char* txt, unsigned int fg, unsigned int bg)
{
    int i = 0;
    while (txt[i] != '\0')
    {
        if (x + i >= 1 && x + i <= 128 && y >= 1 && y <= 96)
            drawchar(x + i, y, txt[i], fg, bg);
        i++;
    }
}

static void pm_num(int x, int y, int num, unsigned int fg, unsigned int bg)
{
    if (num < 0) num = 0;
    char buf[10];
    int len = 0;
    if (num == 0) buf[len++] = '0';
    else
    {
        while (num > 0 && len < 9)
        {
            buf[len++] = '0' + (num % 10);
            num /= 10;
        }
    }
    for (int i = 0; i < len; i++)
    {
        if (x + i <= 128)
            drawchar(x + i, y, buf[len - 1 - i], fg, bg);
    }
}

// Deterministyczny generator losowy tylko na potrzeby stałych 128 poziomów
static unsigned int pm_lvl_seed = 1;
static int pm_lvl_rand(int min, int max)
{
    pm_lvl_seed = pm_lvl_seed * 1664525 + 1013904223;
    int v = (int)(pm_lvl_seed & 0x7FFFFFFF);
    return min + (v % (max - min + 1));
}

// Generuje jeden ze 128 unikalnych, w 100% przechodnich labiryntów (siatka logiczna 31x22 -> skala 4x4)
static int pm_build_level(int level, unsigned int wall_fg, unsigned int wall_bg)
{
    // Siatka logiczna: 31 kolumn x 22 wiersze (każda komórka to 4x4 znaki -> 124x88 na ekranie!)
    static unsigned char grid[31][22]; // 1 = ściana, 0 = korytarz, 2 = power pellet
    static unsigned char vis[31][22];

    pm_lvl_seed = (unsigned int)(level * 7919 + 1337);

    // 1. Wypełniamy wszystko ścianami
    for (int x = 0; x < 31; x++)
        for (int y = 0; y < 22; y++)
            grid[x][y] = 1;

    // 2. Tworzymy symetryczne korytarze na lewej połowie i odbijamy lustrzanie na prawą
    for (int y = 1; y < 21; y += 2)
    {
        for (int x = 1; x <= 15; x += 2)
        {
            grid[x][y] = 0;
            grid[30 - x][y] = 0;

            // Przebicie w prawo lub w dół
            int dir = pm_lvl_rand(0, 2);
            if (dir == 0 && x + 1 <= 15)
            {
                grid[x + 1][y] = 0;
                grid[30 - (x + 1)][y] = 0;
            }
            else if (y + 1 < 21)
            {
                grid[x][y + 1] = 0;
                grid[30 - x][y + 1] = 0;
            }

            // Dodatkowe przejścia dla większej swobody ucieczki przed duchami
            if (pm_lvl_rand(0, 100) < 35 && x + 1 <= 15)
            {
                grid[x + 1][y] = 0;
                grid[30 - (x + 1)][y] = 0;
            }
        }
    }

    // 3. Otwieramy centralny tunel poziomy i miejsce startu Pac-Mana (15, 15)
    for (int x = 1; x < 30; x++) grid[x][11] = 0;
    grid[15][15] = 0;
    grid[14][15] = 0;
    grid[16][15] = 0;

    // 4. GWARANCJA PRZEJŚCIA (łączymy wszystkie odcięte korytarze z punktem startu 15,15)
    while (1)
    {
        for (int x = 0; x < 31; x++)
            for (int y = 0; y < 22; y++)
                vis[x][y] = 0;

        int qx[700], qy[700];
        int head = 0, tail = 0;
        qx[tail] = 15; qy[tail] = 15; tail++;
        vis[15][15] = 1;

        while (head < tail)
        {
            int cx = qx[head], cy = qy[head]; head++;
            int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
            for (int d = 0; d < 4; d++)
            {
                int nx = cx + dx[d], ny = cy + dy[d];
                if (nx > 0 && nx < 30 && ny > 0 && ny < 21 && grid[nx][ny] == 0 && !vis[nx][ny])
                {
                    vis[nx][ny] = 1;
                    qx[tail] = nx; qy[tail] = ny; tail++;
                }
            }
        }

        // Szukamy, czy zostało jakiekolwiek nieodwiedzone puste pole
        int found_isolated = 0;
        for (int y = 1; y < 21 && !found_isolated; y++)
        {
            for (int x = 1; x < 30 && !found_isolated; x++)
            {
                if (grid[x][y] == 0 && !vis[x][y])
                {
                    // Przebijamy ścianę w stronę sąsiada
                    if (x > 1 && grid[x - 1][y] == 1) { grid[x - 1][y] = 0; grid[30 - (x - 1)][y] = 0; }
                    else if (y > 1 && grid[x][y - 1] == 1) { grid[x][y - 1] = 0; grid[30 - x][y - 1] = 0; }
                    found_isolated = 1;
                }
            }
        }
        if (!found_isolated) break; // Cały labirynt jest w 100% połączony!
    }

    // 5. Stawiamy 4 Power-Pellets (duże kulki mocy) w rogach labiryntu
    grid[1][1]   = 2;
    grid[29][1]  = 2;
    grid[1][20]  = 2;
    grid[29][20] = 2;

    // 6. Przenosimy labirynt do silnika gry (kafelki 4x4, przesunięcie x=3, y=5)
    engine_init_map(0x00050510);
    int total_dots = 0;

    for (int gx = 0; gx < 31; gx++)
    {
        for (int gy = 0; gy < 22; gy++)
        {
            int sx = 3 + gx * 4;
            int sy = 5 + gy * 4;

            if (grid[gx][gy] == 1)
            {
                engine_draw_rect(sx, sy, 4, 4, TILE_WALL, '#', wall_fg, wall_bg);
            }
            else if (grid[gx][gy] == 2)
            {
                // Duża kulka mocy ('O') na środku korytarza
                engine_set_tile(sx + 1, sy + 1, TILE_GOAL, 'O', 0x00FFFF00, 0x00050510);
                total_dots++;
            }
            else if (!(gx == 15 && gy == 15))
            {
                // Zwykła kropka ('.') do zjedzenia
                engine_set_tile(sx + 1, sy + 1, TILE_ITEM, '.', 0x00FFCC88, 0x00050510);
                total_dots++;
            }
        }
    }

    return total_dots;
}

void pacman128(void)
{
    const char* cpu_modes[] = {"PENTIUM FAST (ZOPTYM.)", "NOWOCZESNY (PELNY)    "};
    const char* speeds[]    = {"WOLNO  ", "SREDNIO", "SZYBKO "};

    MenuItem menu[] = {
        {"Poziom startowy",  MENU_NUMBER, 1, 1, 128, 1, 0, 0},
        {"Liczba duchow",    MENU_NUMBER, 4, 1, 6,   1, 0, 0},
        {"Liczba zyc",       MENU_NUMBER, 3, 1, 9,   1, 0, 0},
        {"Predkosc gry",     MENU_LIST,   1, 0, 2,   1, speeds, 0},
        {"Tryb sprzetu",     MENU_LIST,   0, 0, 1,   1, cpu_modes, 0},
        {"GRAJ W PAC-MANA",  MENU_ACTION, 0, 0, 0,   0, 0, 0}
    };

    const int frame_delays[] = {16000000, 9000000, 4500000};

    // Palety kolorów ścian zmieniające się co 10 poziomów!
    const unsigned int wall_bgs[] = {0x00001166, 0x00440055, 0x00004433, 0x00551100, 0x00333300, 0x00112255};
    const unsigned int wall_fgs[] = {0x003388FF, 0x00FF44FF, 0x0000FFAA, 0x00FF6622, 0x00FFFF00, 0x0066CCFF};

    while (1)
    {
        clear_console_buffers();
        int start = show_menu_box(22, 16, 84, 18, "PAC-MAN: 128 POZIOMOW (LOTOS ENGINE)", menu, 6, 0x00080822, 0x000033AA);
        if (start == 0) return;

        int level      = menu[0].value;
        int ghost_cnt  = menu[1].value;
        int lives      = menu[2].value;
        int delay_val  = frame_delays[menu[3].value];
        int fast_mode  = (menu[4].value == 0);
        int score      = 0;

        while (level <= 128 && lives > 0)
        {
            int pal = ((level - 1) / 5) % 6;
            int dots_left = pm_build_level(level, wall_fgs[pal], wall_bgs[pal]);

            // Tworzymy Pac-Mana [0] oraz Duchy [1..6] (wszystkie mają hitbox 2x2 wewnątrz korytarza 4x4!)
            Entity ent[7];
            // Pac-Man na pozycji logicznej (15, 15) -> piksel znakowy (3 + 15*4 + 1, 5 + 15*4 + 1)
            ent[0] = (Entity){1, 3 + 15 * 4 + 1, 5 + 15 * 4 + 1, 2, 2, 0, 0, 1, 0, AI_NONE, 1, 'C', 0x00000000, 0x00FFFF00};

            // Pozycje startowe i kolory duchów
            int gx_start[6] = {1, 29, 1, 29, 15, 15};
            int gy_start[6] = {1, 1, 20, 20, 1, 20};
            unsigned int g_colors[6] = {0x00FF0000, 0x00FF88CC, 0x0000FFFF, 0x00FF9900, 0x0000FF00, 0x00AA44FF};

            // Im wyższy poziom (do 128), tym szybsze duchy!
            int ghost_speed = 3 - (level / 45);
            if (ghost_speed < 1) ghost_speed = 1;

            for (int g = 0; g < 6; g++)
            {
                if (g < ghost_cnt)
                {
                    int ai = (g % 2 == 0) ? AI_CHASE : AI_RANDOM;
                    ent[g + 1] = (Entity){1, 3 + gx_start[g] * 4 + 1, 5 + gy_start[g] * 4 + 1,
                                          2, 2, 0, 0, ghost_speed, 0, ai, 1, 'M', 0x00FFFFFF, g_colors[g]};
                }
                else
                {
                    ent[g + 1].active = 0;
                }
            }

            int next_dx = 0, next_dy = 0;
            int power_timer = 0; // Licznik czasu nieśmiertelności po zjedzeniu 'O'
            int level_done = 0;

            while (!level_done && lives > 0)
            {
                char k = legacy_get_char_arrows();
                if (k == 'q') return;
                if (k == 'w') { next_dx = 0;  next_dy = -1; }
                if (k == 's') { next_dx = 0;  next_dy = 1;  }
                if (k == 'a') { next_dx = -1; next_dy = 0;  }
                if (k == 'd') { next_dx = 1;  next_dy = 0;  }

                // Próbujemy skręcić w nowym kierunku; jeśli ściana, kontynuujemy stary ruch
                if (next_dx != 0 || next_dy != 0)
                {
                    if (engine_move_entity(&ent[0], next_dx, next_dy))
                    {
                        ent[0].dx = next_dx;
                        ent[0].dy = next_dy;
                    }
                    else
                    {
                        engine_move_entity(&ent[0], ent[0].dx, ent[0].dy);
                    }
                }

                // Animacja otwierania/zamykania paszczy Pac-Mana ('C' / 'O')
                ent[0].ch = (ent[0].ch == 'C') ? 'O' : 'C';

                // Zbieranie kropek (TILE_ITEM) i kulek mocy (TILE_GOAL) pod hitboxem Pac-Mana
                for (int dy = 0; dy < 2; dy++)
                {
                    for (int dx = 0; dx < 2; dx++)
                    {
                        int px = ent[0].x + dx;
                        int py = ent[0].y + dy;
if (px >= 1 && px <= 128 && py >= 1 && py <= 96)
{
unsigned char t = game_map[px - 1][py - 1].type;
if (t == TILE_ITEM)
{
engine_set_tile(px, py, TILE_EMPTY, ' ', 0x00FFFFFF, 0x00050510);
score += 10;
dots_left--;
}
else if (t == TILE_GOAL)
{
engine_set_tile(px, py, TILE_EMPTY, ' ', 0x00FFFFFF, 0x00050510);
score += 50;
dots_left--;
// Czas mocy maleje na wyższych poziomach!
power_timer = 90 - (level / 2);
if (power_timer < 25) power_timer = 25;
}
}
}
}
if (dots_left <= 0)
{
level_done = 1;
score += level * 100; // Bonus za ukończenie poziomu
break;
}
// Obsługa czasu mocy (niebieskie duchy)
if (power_timer > 0) power_timer--;
// Ruch duchów i sprawdzanie kolizji hitboxów z Pac-Manem
for (int g = 1; g <= ghost_cnt; g++)
{
if (!ent[g].active) continue;
if (power_timer > 0)
{
ent[g].bg = (power_timer < 20 && power_timer % 2 == 0) ? 0x00FFFFFF : 0x000000FF;
ent[g].ai_type = AI_RANDOM; // Wystraszone duchy uciekają chaotycznie
}
else
{
ent[g].bg = g_colors[g - 1];
ent[g].ai_type = ((g - 1) % 2 == 0) ? AI_CHASE : AI_RANDOM;
}
engine_update_ai(&ent[g], &ent[0]);
// Kolizja hitboxa Pac-Mana z duchem!
if (engine_check_entity_hitbox(&ent[0], &ent[g]))
{
if (power_timer > 0)
{
// Zjadamy ducha i odsyłamy go do jego rogu!
score += 200;
ent[g].x = 3 + gx_start[g - 1] * 4 + 1;
ent[g].y = 5 + gy_start[g - 1] * 4 + 1;
}
else
{
// Duch złapał Pac-Mana!
lives--;
ent[0].x = 3 + 15 * 4 + 1;
ent[0].y = 5 + 15 * 4 + 1;
ent[0].dx = 0; ent[0].dy = 0;
next_dx = 0;   next_dy = 0;
for (volatile int d = 0; d < 35000000; d++);
break;
}
}
}
// Rysowanie gry z użyciem silnika (z optymalizacją Pentium!)
engine_render(ent, ghost_cnt + 1, fast_mode);
// Górny pasek stanu (Level / 128, Punkty, Życia)
for (int x = 1; x <= 128; x++)
cb_draw_char(x - 1, 0, ' ', 0x00FFFFFF, 0x00111122);
// Bezpośrednie rysowanie napisów na górnym pasku dla pełnej szybkości
const char* h1 = "POZIOM: ";
for (int i = 0; h1[i]; i++) cb_draw_char(1 + i, 0, h1[i], 0x0000FFFF, 0x00111122);
cb_draw_char(9,  0, '0' + ((level / 100) % 10), 0x00FFFF00, 0x00111122);
cb_draw_char(10, 0, '0' + ((level / 10) % 10),  0x00FFFF00, 0x00111122);
cb_draw_char(11, 0, '0' + (level % 10),         0x00FFFF00, 0x00111122);
const char* h2 = "/128   WYNIK: ";
for (int i = 0; h2[i]; i++) cb_draw_char(12 + i, 0, h2[i], 0x00FFFFFF, 0x00111122);
cb_draw_char(26, 0, '0' + ((score / 100000) % 10), 0x0000FF00, 0x00111122);
cb_draw_char(27, 0, '0' + ((score / 10000) % 10),  0x0000FF00, 0x00111122);
cb_draw_char(28, 0, '0' + ((score / 1000) % 10),   0x0000FF00, 0x00111122);
cb_draw_char(29, 0, '0' + ((score / 100) % 10),    0x0000FF00, 0x00111122);
cb_draw_char(30, 0, '0' + ((score / 10) % 10),     0x0000FF00, 0x00111122);
cb_draw_char(31, 0, '0' + (score % 10),            0x0000FF00, 0x00111122);
const char* h3 = "ZYCIA: ";
for (int i = 0; h3[i]; i++) cb_draw_char(40 + i, 0, h3[i], 0x00FF5555, 0x00111122);
cb_draw_char(47, 0, '0' + lives, 0x00FFFF00, 0x00111122);
if (power_timer > 0)
{
const char* pwr = "[MOC AKTYWNA!]";
for (int i = 0; pwr[i]; i++) cb_draw_char(55 + i, 0, pwr[i], 0x0000FF00, 0x00111122);
}
for (volatile int d = 0; d < delay_val; d++);
}
if (level_done)
{
level++;
if (level <= 128)
{
clear_console_buffers();
pm_text(46, 45, " POZIOM UKONCZONY! ", 0x00000000, 0x0000FF00);
pm_text(46, 47, " LADOWANIE KOLEJNEGO...", 0x00FFFF00, 0x00000000);
scnconsole();
for (volatile int d = 0; d < 40000000; d++);
}
}
}
// Ekran końca gry lub ukończenia wszystkich 128 poziomów!
clear_console_buffers();
if (level > 128)
{
pm_text(40, 44, " GRATULACJE! UKONCZONO WSZYSTKIE 128 POZIOMOW! ", 0x00000000, 0x00FFFF00);
}
else
{
pm_text(50, 44, "    GAME OVER!    ", 0x00FFFFFF, 0x00AA0000);
}
pm_text(50, 46, " WYNIK KONCOWY:   ", 0x0000FFFF, 0x00000000);
pm_num (66, 46, score, 0x0000FF00, 0x00000000);
pm_text(50, 48, " [M] MENU  [Q] WYJSCIE ", 0x00CCCCCC, 0x00000000);
scnconsole();
while (1)
{
char ek = legacy_get_char_arrows();
if (ek == 'm') break;
if (ek == 'q') return;
}
}
}
// ================= WARCABY ULTIMATE: 6 ODMIAN + CUSTOM + EDYTOR POZYCJI =================

static void wc_text(int x, int y, const char* txt, unsigned int fg, unsigned int bg)
{
    int i = 0;
    while (txt[i] != '\0')
    {
        if (x + i >= 1 && x + i <= 128 && y >= 1 && y <= 96)
            drawchar(x + i, y, txt[i], fg, bg);
        i++;
    }
}

static void wc_num(int x, int y, int num, unsigned int fg, unsigned int bg)
{
    if (num < 0) num = 0;
    char buf[8];
    int len = 0;
    if (num == 0) buf[len++] = '0';
    else
    {
        while (num > 0 && len < 7)
        {
            buf[len++] = '0' + (num % 10);
            num /= 10;
        }
    }
    for (int i = 0; i < len; i++)
    {
        if (x + i <= 128)
            drawchar(x + i, y, buf[len - 1 - i], fg, bg);
    }
}

typedef struct {
    int bsize;          // 8 lub 10
    int back_capture;   // 1 = zwykły pionek bije też do tyłu
    int ortho_capture;  // 1 = bicie fryzyjskie (góra, dół, lewo, prawo)
    int flying_king;    // 1 = latająca damka, 0 = krótka (1 pole jak w angielskich)
    int instant_promo;  // 1 = rosyjska promocja w trakcie bicia
    int must_capture;   // 1 = obowiązek bicia
    int is_anti;        // 1 = antywarcaby (wygrywa ten, kto straci pionki)
} CheckersRules;

static int wc_owner(int piece)
{
    if (piece == 1 || piece == 3) return 1;
    if (piece == 2 || piece == 4) return 2;
    return 0;
}

static int wc_is_king(int piece)
{
    return (piece == 3 || piece == 4);
}

// 8 kierunków: pierwsze 4 to skosy, kolejne 4 to pion/poziom (dla warcabów fryzyjskich)
static const int wc_dirs[8][2] = {
    {-1, -1}, {1, -1}, {-1, 1}, {1, 1},
    { 0, -1}, {0,  1}, {-1, 0}, {1, 0}
};

// Sprawdza, czy pionek na (sx, sy) ma jakiekolwiek bicie według aktualnych zasad
static int wc_can_piece_capture(int board[10][10], int sx, int sy, CheckersRules* r)
{
    int p = board[sx][sy];
    int me = wc_owner(p);
    if (me == 0) return 0;
    int opp = (me == 1) ? 2 : 1;
    int king = wc_is_king(p);
    int max_dir = r->ortho_capture ? 8 : 4;

    for (int d = 0; d < max_dir; d++)
    {
        int dx = wc_dirs[d][0];
        int dy = wc_dirs[d][1];

        if (!king || !r->flying_king)
        {
            // Pionek lub krótka damka (angielska)
            if (!king && !r->back_capture)
            {
                if (me == 1 && dy > 0) continue;
                if (me == 2 && dy < 0) continue;
            }
            int mx = sx + dx;
            int my = sy + dy;
            int lx = sx + dx * 2;
            int ly = sy + dy * 2;

            if (lx >= 0 && lx < r->bsize && ly >= 0 && ly < r->bsize)
            {
                if (wc_owner(board[mx][my]) == opp && board[lx][ly] == 0)
                    return 1;
            }
        }
        else
        {
            // Latająca damka
            int step = 1;
            int found_opp = 0;
            while (1)
            {
                int nx = sx + dx * step;
                int ny = sy + dy * step;
                if (nx < 0 || nx >= r->bsize || ny < 0 || ny >= r->bsize) break;

                int cell = board[nx][ny];
                if (!found_opp)
                {
                    if (cell == 0) { step++; continue; }
                    if (wc_owner(cell) == me) break;
                    if (wc_owner(cell) == opp) { found_opp = 1; step++; continue; }
                }
                else
                {
                    if (cell == 0) return 1;
                    else break;
                }
            }
        }
    }
    return 0;
}

static int wc_player_must_capture(int board[10][10], int player, CheckersRules* r)
{
    if (!r->must_capture) return 0;
    for (int x = 0; x < r->bsize; x++)
        for (int y = 0; y < r->bsize; y++)
            if (wc_owner(board[x][y]) == player)
                if (wc_can_piece_capture(board, x, y, r))
                    return 1;
    return 0;
}

// Walidacja ruchu (sx, sy) -> (tx, ty). Zwraca: 0 = błąd, 1 = zwykły ruch, 2 = bicie
static int wc_validate_move(int board[10][10], int sx, int sy, int tx, int ty,
                            CheckersRules* r, int forced_cap, int* cap_x, int* cap_y)
{
    if (tx < 0 || tx >= r->bsize || ty < 0 || ty >= r->bsize) return 0;
    if (board[tx][ty] != 0) return 0;

    int p = board[sx][sy];
    int me = wc_owner(p);
    if (me == 0) return 0;
    int opp = (me == 1) ? 2 : 1;
    int king = wc_is_king(p);

    int dx = tx - sx;
    int dy = ty - sy;
    int adx = (dx < 0) ? -dx : dx;
    int ady = (dy < 0) ? -dy : dy;

    int is_diag  = (adx == ady && adx > 0);
    int is_ortho = ((dx == 0 && ady > 0) || (dy == 0 && adx > 0));

    if (!is_diag && !is_ortho) return 0;

    int dist   = (adx > ady) ? adx : ady;
    int step_x = (dx == 0) ? 0 : ((dx > 0) ? 1 : -1);
    int step_y = (dy == 0) ? 0 : ((dy > 0) ? 1 : -1);

    // Zwykły ruch (bez bicia) zawsze tylko po skosie
    if (is_diag && dist == 1)
    {
        if (forced_cap) return 0;
        if (!king)
        {
            if (me == 1 && dy != -1) return 0;
            if (me == 2 && dy !=  1) return 0;
        }
        return 1;
    }

    // Latająca damka - zwykły ruch po skosie na dowolną odległość
    if (is_diag && king && r->flying_king)
    {
        int opp_count = 0;
        int fx = -1, fy = -1;
        for (int s = 1; s < dist; s++)
        {
            int nx = sx + step_x * s;
            int ny = sy + step_y * s;
            int cell = board[nx][ny];
            if (wc_owner(cell) == me) return 0;
            if (wc_owner(cell) == opp) { opp_count++; fx = nx; fy = ny; }
        }
        if (opp_count == 0) return forced_cap ? 0 : 1;
        if (opp_count == 1) { *cap_x = fx; *cap_y = fy; return 2; }
        return 0;
    }

    // Bicie dla zwykłego pionka lub krótkiej damki (angielskiej) - skok o 2 pola
    if (dist == 2 && (!king || !r->flying_king))
    {
        if (is_ortho && !r->ortho_capture) return 0;
        if (!king && !r->back_capture)
        {
            if (me == 1 && dy > 0) return 0;
            if (me == 2 && dy < 0) return 0;
        }
        int mx = sx + step_x;
        int my = sy + step_y;
        if (wc_owner(board[mx][my]) == opp)
        {
            *cap_x = mx;
            *cap_y = my;
            return 2;
        }
        return 0;
    }

    // Bicie dla latającej damki w pionie/poziomie (tylko gdy włączone zasady fryzyjskie!)
    if (is_ortho && r->ortho_capture && king && r->flying_king)
    {
        int opp_count = 0;
        int fx = -1, fy = -1;
        for (int s = 1; s < dist; s++)
        {
            int nx = sx + step_x * s;
            int ny = sy + step_y * s;
            int cell = board[nx][ny];
            if (wc_owner(cell) == me) return 0;
            if (wc_owner(cell) == opp) { opp_count++; fx = nx; fy = ny; }
        }
        if (opp_count == 1) { *cap_x = fx; *cap_y = fy; return 2; }
    }

    return 0;
}

static int wc_has_any_move(int board[10][10], int player, CheckersRules* r)
{
    int must_cap = wc_player_must_capture(board, player, r);
    int cx, cy;
    for (int sx = 0; sx < r->bsize; sx++)
        for (int sy = 0; sy < r->bsize; sy++)
            if (wc_owner(board[sx][sy]) == player)
                for (int tx = 0; tx < r->bsize; tx++)
                    for (int ty = 0; ty < r->bsize; ty++)
                        if (wc_validate_move(board, sx, sy, tx, ty, r, must_cap, &cx, &cy) > 0)
                            return 1;
    return 0;
}

void warcaby_game(void)
{
    const char* presets[] = {
        "KLASYCZNE (8x8)       ",
        "STUPOLOWE (10x10)     ",
        "FRYZYJSKIE (10x10)    ",
        "ROSYJSKIE (8x8)       ",
        "ANGIELSKIE (8x8)      ",
        "ANTYWARCABY (8x8)     ",
        "WLASNE ZASADY (CUSTOM)"
    };
    const char* vs_opts[]    = {"1 GRACZ (VS BOT CPU)  ", "2 GRACZY (PRZY 1 PC)  "};
    const char* ai_opts[]    = {"LATWY (LOSOWY)        ", "TAKTYCZNY (MADRY)     "};
    const char* dots_opts[]  = {"WLACZONE (KROPKI)     ", "WYLACZONE             "};
    const char* start_opts[] = {"STANDARDOWE ROZSTAW.  ", "EDYTOR DOWOLNEJ POZ.  "};
    const char* themes[]     = {
        "KLASYCZNE DREWNO      ",
        "TURNIEJOWY SZMARAGD   ",
        "KROLEWSKI SZAFIR      ",
        "CYBER NEON            ",
        "RETRO BURSZTYN        "
    };

    // Opcje kustomizacji (aktywne gdy preset == 6 lub jako podgląd/nadpisanie)
    const char* c_sizes[]  = {"8x8 (64 POLA)         ", "10x10 (100 POL)       "};
    const char* c_yesno[]  = {"NIE                   ", "TAK                   "};
    const char* c_king[]   = {"KROTKA (1 POLE - ANG.)", "LATAJACA (CALA LINIA) "};
    const char* c_goal[]   = {"NORMALNY (ZBIJ WROGA) ", "ANTYWARCABY (STRAC)   "};

    MenuItem menu[] = {
        {"Odmiana warcabow",      MENU_LIST,   0, 0, 6, 1, presets,    0},
        {"Tryb rozgrywki",        MENU_LIST,   0, 0, 1, 1, vs_opts,    0},
        {"Poziom bota CPU",       MENU_LIST,   1, 0, 1, 1, ai_opts,    0},
        {"Kropki podpowiedzi",    MENU_LIST,   0, 0, 1, 1, dots_opts,  0},
        {"Pozycja startowa",      MENU_LIST,   0, 0, 1, 1, start_opts, 0},
        {"Wariant kolorystyczny", MENU_LIST,   0, 0, 4, 1, themes,     0},
        {"[CUSTOM] Plansza",      MENU_LIST,   0, 0, 1, 1, c_sizes,    0},
        {"[CUSTOM] Bicie tyl",    MENU_LIST,   0, 0, 1, 1, c_yesno,    0},
        {"[CUSTOM] Fryzyjskie +", MENU_LIST,   0, 0, 1, 1, c_yesno,    0},
        {"[CUSTOM] Ruch damki",   MENU_LIST,   1, 0, 1, 1, c_king,     0},
        {"[CUSTOM] Promo w locie",MENU_LIST,   0, 0, 1, 1, c_yesno,    0},
        {"[CUSTOM] Przymus bicia",MENU_LIST,   1, 0, 1, 1, c_yesno,    0},
        {"[CUSTOM] Cel partii",   MENU_LIST,   0, 0, 1, 1, c_goal,     0},
        {"ROZPOCZNIJ PARTIE",     MENU_ACTION, 0, 0, 0, 0, 0,          0}
    };

    const unsigned int pal_dark[5]   = {0x00552B11, 0x00104422, 0x00102255, 0x00180828, 0x00443311};
const unsigned int pal_light[5]  = {0x00CCAA77, 0x0099CCAA, 0x0088AADD, 0x00331844, 0x00AA8844};
const unsigned int pal_p1_bg[5]  = {0x00CC1111, 0x00DD2222, 0x00FF3333, 0x0000FFAA, 0x00FFAA00};
const unsigned int pal_p2_bg[5]  = {0x00EEEEEE, 0x00FFFFCC, 0x00FFEE44, 0x00FF00AA, 0x00221100};
const unsigned int pal_border[5] = {0x00331808, 0x00082814, 0x00081133, 0x00550088, 0x00221808};
while (1)
{
clear_console_buffers();
int start = show_menu_box(16, 10, 96, 24, "LOTOS WARCABY PRO - ODMIANY, CUSTOM I EDYTOR", menu, 14, 0x0014100C, 0x00663311);
if (start == 0) return;
int preset      = menu[0].value;
int vs_cpu      = (menu[1].value == 0);
int smart_ai    = (menu[2].value == 1);
int show_dots   = (menu[3].value == 0);
int use_editor  = (menu[4].value == 1);
int theme       = menu[5].value;
CheckersRules rules;
if (preset == 0) // Klasyczne 8x8
rules = (CheckersRules){8, 0, 0, 1, 0, 1, 0};
else if (preset == 1) // Stupolowe 10x10
rules = (CheckersRules){10, 1, 0, 1, 0, 1, 0};
else if (preset == 2) // Fryzyjskie 10x10 (bicie też w pionie i poziomie!)
rules = (CheckersRules){10, 1, 1, 1, 0, 1, 0};
else if (preset == 3) // Rosyjskie 8x8 (bicie do tyłu + promocja w locie)
rules = (CheckersRules){8, 1, 0, 1, 1, 1, 0};
else if (preset == 4) // Angielskie 8x8 (krótka damka 1 pole, brak bicia do tyłu)
rules = (CheckersRules){8, 0, 0, 0, 0, 1, 0};
else if (preset == 5) // Antywarcaby 8x8
rules = (CheckersRules){8, 0, 0, 1, 0, 1, 1};
else // Własne zasady z opcji [CUSTOM]
rules = (CheckersRules){
(menu[6].value == 1) ? 10 : 8,
menu[7].value,
menu[8].value,
menu[9].value,
menu[10].value,
menu[11].value,
menu[12].value
};
int bsize = rules.bsize;
int board[10][10];
for (int x = 0; x < 10; x++)
for (int y = 0; y < 10; y++)
board[x][y] = 0;
// Standardowe rozstawienie startowe
int rows_per_side = (bsize == 10) ? 4 : 3;
for (int y = 0; y < bsize; y++)
{
for (int x = 0; x < bsize; x++)
{
if ((x + y) % 2 == 1)
{
if (y < rows_per_side) board[x][y] = 2;
else if (y >= bsize - rows_per_side) board[x][y] = 1;
}
}
}
int tile_px  = (bsize == 10) ? 8 : 10;
int board_px = bsize * tile_px;
int off_x    = 6;
int off_y    = (96 - board_px) / 2 + 1;
int cx = 2, cy = bsize - 3;
// ================= EDYTOR DOWOLNEJ POZYCJI STARTOWEJ =================
if (use_editor)
{
while (1)
{
clear_console_buffers();
for (int x = off_x - 2; x <= off_x + board_px + 1; x++)
{
drawchar(x, off_y - 2, '#', 0x00FFFF00, pal_border[theme]);
drawchar(x, off_y + board_px + 1, '#', 0x00FFFF00, pal_border[theme]);
}
for (int y = off_y - 2; y <= off_y + board_px + 1; y++)
{
drawchar(off_x - 2, y, '#', 0x00FFFF00, pal_border[theme]);
drawchar(off_x + board_px + 1, y, '#', 0x00FFFF00, pal_border[theme]);
}
for (int gy = 0; gy < bsize; gy++)
{
for (int gx = 0; gx < bsize; gx++)
{
unsigned int sq_bg = ((gx + gy) % 2 == 1) ? pal_dark[theme] : pal_light[theme];
int is_cur = (gx == cx && gy == cy);
int piece = board[gx][gy];
int owner = wc_owner(piece);
int king  = wc_is_king(piece);
int sx = off_x + gx * tile_px;
int sy = off_y + gy * tile_px;
for (int dy = 0; dy < tile_px; dy++)
{
for (int dx = 0; dx < tile_px; dx++)
{
unsigned int c_bg = sq_bg;
unsigned int c_fg = 0x00FFFFFF;
char ch = ' ';
if (is_cur && (dx == 0 || dx == tile_px - 1 || dy == 0 || dy == tile_px - 1))
c_bg = 0x0000FFFF;
else if (piece != 0 && dx >= 2 && dx <= tile_px - 3 && dy >= 2 && dy <= tile_px - 3)
{
c_bg = (owner == 1) ? pal_p1_bg[theme] : pal_p2_bg[theme];
c_fg = (owner == 1) ? 0x00FFFFFF : 0x00333333;
if (dx == tile_px / 2 && dy == tile_px / 2) ch = king ? 'Q' : 'O';
}
drawchar(sx + dx, sy + dy, ch, c_fg, c_bg);
}
}
}
}
int px = 90;
wc_text(px, 6,  "=== EDYTOR POZYCJI ===", 0x0000FFFF, 0x00000000);
wc_text(px, 9,  "Ustaw dowolny uklad:", 0x00CCCCCC, 0x00000000);
wc_text(px, 12, "[1] Pionek Gracz 1", pal_p1_bg[theme], 0x00000000);
wc_text(px, 14, "[2] Damka  Gracz 1", pal_p1_bg[theme], 0x00000000);
wc_text(px, 16, "[3] Pionek Gracz 2/CPU", pal_p2_bg[theme], 0x00000000);
wc_text(px, 18, "[4] Damka  Gracz 2/CPU", pal_p2_bg[theme], 0x00000000);
wc_text(px, 20, "[0] Usun pionek z pola", 0x00FF5555, 0x00000000);
wc_text(px, 23, "[C] Wyczysc cala plansze", 0x00FFFF00, 0x00000000);
wc_text(px, 27, "[SPACJA] START PARTII!", 0x00000000, 0x0000FF00);
wc_text(px, 30, "[Q] Wyjdz do menu", 0x00AAAAAA, 0x00000000);
scnconsole();
char ek = 0;
while ((ek = legacy_get_char_arrows()) == 0);
if (ek == 'q') return;
if (ek == ' ') break; // Rozpoczyna grę z ustawionej pozycji!
if (ek == 'w' && cy > 0) cy--;
if (ek == 's' && cy < bsize - 1) cy++;
if (ek == 'a' && cx > 0) cx--;
if (ek == 'd' && cx < bsize - 1) cx++;
if (ek == '1') board[cx][cy] = 1;
if (ek == '2') board[cx][cy] = 3;
if (ek == '3') board[cx][cy] = 2;
if (ek == '4') board[cx][cy] = 4;
if (ek == '0') board[cx][cy] = 0;
if (ek == 'c')
{
for (int x = 0; x < 10; x++)
for (int y = 0; y < 10; y++)
board[x][y] = 0;
}
}
}
// ================= GŁÓWNA PĘTLA ROZGRYWKI =================
int turn = 1;
int sel_x = -1, sel_y = -1;
int locked_combo = 0;
int winner = 0;
const char* info_msg = "WYBIERZ PIONEK (SPACJA)";
while (1)
{
int p1_cnt = 0, p2_cnt = 0;
for (int x = 0; x < bsize; x++)
{
for (int y = 0; y < bsize; y++)
{
if (wc_owner(board[x][y]) == 1) p1_cnt++;
if (wc_owner(board[x][y]) == 2) p2_cnt++;
}
}
if (winner == 0)
{
int no_moves = !wc_has_any_move(board, turn, &rules);
if (p1_cnt == 0 || (turn == 1 && no_moves))
winner = rules.is_anti ? 1 : 2;
else if (p2_cnt == 0 || (turn == 2 && no_moves))
winner = rules.is_anti ? 2 : 1;
}
int must_cap = (winner == 0) ? wc_player_must_capture(board, turn, &rules) : 0;
// Rysowanie planszy
clear_console_buffers();
for (int x = off_x - 2; x <= off_x + board_px + 1; x++)
{
drawchar(x, off_y - 2, '#', 0x00CCCCCC, pal_border[theme]);
drawchar(x, off_y - 1, ' ', 0x00CCCCCC, pal_border[theme]);
drawchar(x, off_y + board_px, ' ', 0x00CCCCCC, pal_border[theme]);
drawchar(x, off_y + board_px + 1, '#', 0x00CCCCCC, pal_border[theme]);
}
for (int y = off_y - 2; y <= off_y + board_px + 1; y++)
{
drawchar(off_x - 2, y, '#', 0x00CCCCCC, pal_border[theme]);
drawchar(off_x - 1, y, ' ', 0x00CCCCCC, pal_border[theme]);
drawchar(off_x + board_px, y, ' ', 0x00CCCCCC, pal_border[theme]);
drawchar(off_x + board_px + 1, y, '#', 0x00CCCCCC, pal_border[theme]);
}
for (int gy = 0; gy < bsize; gy++)
{
for (int gx = 0; gx < bsize; gx++)
{
unsigned int sq_bg = ((gx + gy) % 2 == 1) ? pal_dark[theme] : pal_light[theme];
int is_cur = (winner == 0 && gx == cx && gy == cy);
int is_sel = (winner == 0 && gx == sel_x && gy == sel_y);
int piece  = board[gx][gy];
int owner  = wc_owner(piece);
int king   = wc_is_king(piece);
// Kropki do ruchu (sprawdzamy legalność dla zaznaczonego pionka)
int valid_move_type = 0;
int dummy_x, dummy_y;
if (winner == 0 && show_dots && sel_x != -1 && piece == 0)
{
valid_move_type = wc_validate_move(board, sel_x, sel_y, gx, gy, &rules, must_cap, &dummy_x, &dummy_y);
}
int has_forced_cap = (winner == 0 && owner == turn && must_cap &&
wc_can_piece_capture(board, gx, gy, &rules));
int sx = off_x + gx * tile_px;
int sy = off_y + gy * tile_px;
for (int dy = 0; dy < tile_px; dy++)
{
for (int dx = 0; dx < tile_px; dx++)
{
unsigned int c_bg = sq_bg;
unsigned int c_fg = 0x00FFFFFF;
char ch = ' ';
int on_edge = (dx == 0 || dx == tile_px - 1 || dy == 0 || dy == tile_px - 1);
if (is_cur && on_edge)
c_bg = 0x00FFFF00;
else if (is_sel && on_edge)
c_bg = 0x0000FF00;
else if (has_forced_cap && on_edge)
c_bg = 0x00FF5500;
else if (piece != 0 && dx >= 2 && dx <= tile_px - 3 && dy >= 2 && dy <= tile_px - 3)
{
c_bg = (owner == 1) ? pal_p1_bg[theme] : pal_p2_bg[theme];
if (king)
{
c_fg = (owner == 1) ? 0x00FFFF00 : 0x00CC0000;
ch = (dx == tile_px / 2 && dy == tile_px / 2) ? 'Q' : '*';
}
else
{
c_fg = (owner == 1) ? 0x00FFFFFF : 0x00333333;
if (dx == tile_px / 2 && dy == tile_px / 2) ch = 'O';
}
}
else if (valid_move_type > 0 &&
dx >= tile_px / 2 - 1 && dx <= tile_px / 2 &&
dy >= tile_px / 2 - 1 && dy <= tile_px / 2)
{
// Kropka ruchu: zielona dla zwykłego ruchu, czerwona dla bicia!
c_bg = (valid_move_type == 2) ? 0x00CC2200 : 0x0000AA00;
ch = (valid_move_type == 2) ? 'X' : 'o';
c_fg = 0x00FFFFFF;
}
drawchar(sx + dx, sy + dy, ch, c_fg, c_bg);
}
}
}
}
// Panel boczny z informacjami
int px = 90;
wc_text(px, 5, "=== LOTOS WARCABY PRO ===", 0x0000FFFF, 0x00000000);
wc_text(px, 7, presets[preset], 0x00FFFF00, 0x00000000);
wc_text(px, 10, "GRACZ 1 (DOL):  ", pal_p1_bg[theme], 0x00000000);
wc_num (px + 16, 10, p1_cnt, 0x00FFFFFF, 0x00000000);
wc_text(px, 12, vs_cpu ? "BOT CPU (GORA): " : "GRACZ 2 (GORA): ", pal_p2_bg[theme], 0x00000000);
wc_num (px + 16, 12, p2_cnt, 0x00FFFFFF, 0x00000000);
if (winner == 0)
{
wc_text(px, 16, "AKTUALNA TURA:", 0x00888888, 0x00000000);
if (turn == 1)
wc_text(px, 18, ">> GRACZ 1 (DOL)  <<", 0x00FFFFFF, pal_p1_bg[theme]);
else
wc_text(px, 18, vs_cpu ? ">> MYSLI BOT CPU  <<" : ">> GRACZ 2 (GORA) <<", 0x00000000, pal_p2_bg[theme]);
if (must_cap)
wc_text(px, 21, "! OBOWIAZEK BICIA !", 0x00FFFF00, 0x00AA0000);
wc_text(px, 24, info_msg, 0x0000FF00, 0x00000000);
}
else
{
wc_text(px, 16, "=== KONIEC PARTII ===", 0x00FFFF00, 0x00000000);
if (winner == 1)
wc_text(px, 18, " WYGRYWA GRACZ 1!  ", 0x00000000, 0x0000FF00);
else
wc_text(px, 18, vs_cpu ? " WYGRYWA BOT CPU!  " : " WYGRYWA GRACZ 2!  ", 0x00000000, 0x0000FFFF);
wc_text(px, 21, "[M] Wroc do menu opcji", 0x0000FF00, 0x00000000);
wc_text(px, 23, "[Q] Wyjdz do LOTOS OS ", 0x00CCCCCC, 0x00000000);
}
// Podgląd aktywnych zasad w panelu
wc_text(px, 29, "AKTYWNE ZASADY:", 0x00888888, 0x00000000);
wc_text(px, 31, rules.back_capture  ? "- Bicie do tylu: TAK" : "- Bicie do tylu: NIE", 0x00AAAAAA, 0x00000000);
wc_text(px, 33, rules.ortho_capture ? "- Fryzyjskie +:  TAK" : "- Fryzyjskie +:  NIE", 0x00AAAAAA, 0x00000000);
wc_text(px, 35, rules.flying_king   ? "- Damka: LATAJACA   " : "- Damka: KROTKA (1) ", 0x00AAAAAA, 0x00000000);
wc_text(px, 37, rules.instant_promo ? "- Promo w locie: TAK" : "- Promo w locie: NIE", 0x00AAAAAA, 0x00000000);
wc_text(px, 41, "W/A/S/D: Kursor | SPACJA: Ruch", 0x00CCCCCC, 0x00000000);
wc_text(px, 43, "C: Odznacz | Q: Wyjscie", 0x00CCCCCC, 0x00000000);
scnconsole();
if (winner != 0)
{
char ek = 0;
while ((ek = legacy_get_char_arrows()) == 0);
if (ek == 'm') break;
if (ek == 'q') return;
continue;
}
// Ruch Bota CPU
if (vs_cpu && turn == 2)
{
for (volatile int d = 0; d < 20000000; d++);
int best_sx = -1, best_sy = -1, best_tx = -1, best_ty = -1;
int best_score = -99999;
int start_x = locked_combo ? sel_x : 0;
int end_x   = locked_combo ? sel_x : (bsize - 1);
int start_y = locked_combo ? sel_y : 0;
int end_y   = locked_combo ? sel_y : (bsize - 1);
for (int sx = start_x; sx <= end_x; sx++)
{
for (int sy = start_y; sy <= end_y; sy++)
{
if (wc_owner(board[sx][sy]) != 2) continue;
for (int tx = 0; tx < bsize; tx++)
{
for (int ty = 0; ty < bsize; ty++)
{
int cap_x, cap_y;
int res = wc_validate_move(board, sx, sy, tx, ty, &rules, must_cap, &cap_x, &cap_y);
if (res > 0)
{
int eval = rand_range(1, 20);
if (smart_ai)
{
if (!rules.is_anti)
{
if (res == 2) eval += 100;
if (ty == bsize - 1 && !wc_is_king(board[sx][sy])) eval += 60;
if (tx == 0 || tx == bsize - 1) eval += 15;
eval += ty * 3;
}
else
{
if (res == 2) eval += 80;
eval += ty * 5;
}
}
if (eval > best_score)
{
best_score = eval;
best_sx = sx; best_sy = sy;
best_tx = tx; best_ty = ty;
}
}
}
}
}
}
if (best_sx != -1)
{
int cap_x = -1, cap_y = -1;
int res = wc_validate_move(board, best_sx, best_sy, best_tx, best_ty, &rules, must_cap, &cap_x, &cap_y);
board[best_tx][best_ty] = board[best_sx][best_sy];
board[best_sx][best_sy] = 0;
// Rosyjska natychmiastowa promocja w locie
if (rules.instant_promo && best_ty == bsize - 1 && board[best_tx][best_ty] == 2)
board[best_tx][best_ty] = 4;
if (res == 2)
{
board[cap_x][cap_y] = 0;
if (wc_can_piece_capture(board, best_tx, best_ty, &rules))
{
sel_x = best_tx; sel_y = best_ty;
locked_combo = 1;
info_msg = "BOT MA KOLEJNE BICIE!";
continue;
}
}
// Standardowa promocja na koniec tury
if (best_ty == bsize - 1 && board[best_tx][best_ty] == 2)
board[best_tx][best_ty] = 4;
sel_x = -1; sel_y = -1;
locked_combo = 0;
turn = 1;
info_msg = "TWOJA KOLEJ!          ";
}
continue;
}
// Ruch człowieka
char k = 0;
while ((k = legacy_get_char_arrows()) == 0);
if (k == 'q') return;
if (k == 'w' && cy > 0) cy--;
if (k == 's' && cy < bsize - 1) cy++;
if (k == 'a' && cx > 0) cx--;
if (k == 'd' && cx < bsize - 1) cx++;
if (k == 'c' && !locked_combo)
{
sel_x = -1; sel_y = -1;
info_msg = "ODZNACZONO PIONEK     ";
}
if (k == ' ')
{
if (!locked_combo && wc_owner(board[cx][cy]) == turn)
{
if (must_cap && !wc_can_piece_capture(board, cx, cy, &rules))
info_msg = "TEN PIONEK NIE BIJE!  ";
else
{
sel_x = cx; sel_y = cy;
info_msg = "WYBIERZ KROPKE RUCHU  ";
}
}
else if (sel_x != -1 && board[cx][cy] == 0)
{
int cap_x = -1, cap_y = -1;
int res = wc_validate_move(board, sel_x, sel_y, cx, cy, &rules, must_cap, &cap_x, &cap_y);
if (res > 0)
{
board[cx][cy] = board[sel_x][sel_y];
board[sel_x][sel_y] = 0;
// Rosyjska natychmiastowa promocja w trakcie serii bić!
if (rules.instant_promo)
{
if (turn == 1 && cy == 0 && board[cx][cy] == 1) board[cx][cy] = 3;
if (turn == 2 && cy == bsize - 1 && board[cx][cy] == 2) board[cx][cy] = 4;
}
if (res == 2)
{
board[cap_x][cap_y] = 0;
if (wc_can_piece_capture(board, cx, cy, &rules))
{
sel_x = cx; sel_y = cy;
locked_combo = 1;
info_msg = "COMBO! BIJ DALEJ!     ";
continue;
}
}
// Standardowa promocja na damkę na koniec tury
if (turn == 1 && cy == 0 && board[cx][cy] == 1) board[cx][cy] = 3;
if (turn == 2 && cy == bsize - 1 && board[cx][cy] == 2) board[cx][cy] = 4;
sel_x = -1; sel_y = -1;
locked_combo = 0;
turn = (turn == 1) ? 2 : 1;
info_msg = "DOBRY RUCH!           ";
}
else
{
info_msg = must_cap ? "MUSISZ ZBIC PIONEK!   " : "NIEDOZWOLONY RUCH!    ";
}
}
}
}
}
}
// ================= LOTOS CHESS ULTIMATE (4P, DUCK, 960, ANTICHESS, ATOMIC, KOTH) =================

static void ch_text(int x, int y, const char* txt, unsigned int fg, unsigned int bg)
{
    int i = 0;
    while (txt[i] != '\0')
    {
        if (x + i >= 1 && x + i <= 128 && y >= 1 && y <= 96)
            drawchar(x + i, y, txt[i], fg, bg);
        i++;
    }
}

static void ch_num(int x, int y, int num, unsigned int fg, unsigned int bg)
{
    if (num < 0) num = 0;
    char buf[8];
    int len = 0;
    if (num == 0) buf[len++] = '0';
    else
    {
        while (num > 0 && len < 7)
        {
            buf[len++] = '0' + (num % 10);
            num /= 10;
        }
    }
    for (int i = 0; i < len; i++)
    {
        if (x + i <= 128)
            drawchar(x + i, y, buf[len - 1 - i], fg, bg);
    }
}

// Typy figur: 0=pusto, 1=Pion(P), 2=Skoczek(N), 3=Goniec(B), 4=Wieza(R), 5=Hetman(Q), 6=Krol(K), 9=KACZKA(D)
// Właściciele: 0=brak/kaczka, 1=Gracz 1 (Dol), 2=Gracz 2 (Gora / Lewo w 4P), 3=Gracz 3 (Gora w 4P), 4=Gracz 4 (Prawo w 4P)
typedef struct {
    unsigned char type;
    unsigned char owner;
    unsigned char moved;
} ChessCell;

typedef struct {
    int mode_4p;       // 0 = 8x8 (2 graczy), 1 = 14x14 (4 graczy)
    int fischer960;    // 1 = losowe ustawienie figur (Chess960)
    int duck_chess;    // 1 = po kazdym ruchu stawiasz kaczke blokujaca pole
    int win_mode;      // 0 = Mat/Zbicie Krola, 1 = Antyszachy, 2 = King of the Hill, 3 = Three-Check, 4 = Atomic, 5 = Horde
    int ai_count;      // 0 = sami ludzie, 1 = 1 bot (w 2P) lub 3 boty (w 4P)
    int show_hints;    // 1 = kropki dozwolonych ruchow
    int theme;         // 0..3 wariant kolorystyczny
} ChessRules;

// Sprawdza, czy pole (x, y) należy do aktywnej szachownicy (w 4P rogi 3x3 są wycięte!)
static int ch_is_valid_sq(int x, int y, int mode_4p)
{
    if (!mode_4p)
        return (x >= 0 && x < 8 && y >= 0 && y < 8);

    if (x < 0 || x >= 14 || y < 0 || y >= 14) return 0;
    if (x < 3 && y < 3) return 0;
    if (x > 10 && y < 3) return 0;
    if (x < 3 && y > 10) return 0;
    if (x > 10 && y > 10) return 0;
    return 1;
}

// Zwraca kierunek marszu pionka dla danego gracza
static void ch_pawn_dir(int owner, int mode_4p, int* dx, int* dy)
{
    *dx = 0; *dy = 0;
    if (!mode_4p)
    {
        *dy = (owner == 1) ? -1 : 1;
    }
    else
    {
        if (owner == 1) *dy = -1; // Dół idzie w górę
        if (owner == 2) *dx = 1;  // Lewo idzie w prawo
        if (owner == 3) *dy = 1;  // Góra idzie w dół
        if (owner == 4) *dx = -1; // Prawo idzie w lewo
    }
}

// Sprawdza, czy pionek stoi na linii startowej (do ruchu o 2 pola)
static int ch_pawn_start_line(int x, int y, int owner, int mode_4p)
{
    if (!mode_4p)
        return (owner == 1 && y == 6) || (owner == 2 && y == 1);

    if (owner == 1 && y == 12) return 1;
    if (owner == 2 && x == 1)  return 1;
    if (owner == 3 && y == 1)  return 1;
    if (owner == 4 && x == 12) return 1;
    return 0;
}

// Sprawdza, czy pionek dotarł do linii promocji
static int ch_pawn_promo_line(int x, int y, int owner, int mode_4p)
{
    if (!mode_4p)
        return (owner == 1 && y == 0) || (owner == 2 && y == 7);

    if (owner == 1 && y <= 6) return 1;
    if (owner == 2 && x >= 7) return 1;
    if (owner == 3 && y >= 7) return 1;
    if (owner == 4 && x <= 6) return 1;
    return 0;
}

// Generuje losowe ustawienie figur Chess960 dla 8 pól
static void ch_gen_960(unsigned char row[8])
{
    for (int i = 0; i < 8; i++) row[i] = 0;

    // 1. Gońce na polach o przeciwnych kolorach (parzyste i nieparzyste)
    int b1 = rand_range(0, 3) * 2;
    int b2 = rand_range(0, 3) * 2 + 1;
    row[b1] = 3;
    row[b2] = 3;

    // 2. Hetman na jednym z 6 wolnych miejsc
    int q_pos = rand_range(0, 5);
    int cnt = 0;
    for (int i = 0; i < 8; i++)
    {
        if (row[i] == 0)
        {
            if (cnt == q_pos) { row[i] = 5; break; }
            cnt++;
        }
    }

    // 3. Dwa skoczki na wolnych miejscach
    for (int n = 0; n < 2; n++)
    {
        int free_slots = 5 - n;
        int n_pos = rand_range(0, free_slots - 1);
        cnt = 0;
        for (int i = 0; i < 8; i++)
        {
            if (row[i] == 0)
            {
                if (cnt == n_pos) { row[i] = 2; break; }
                cnt++;
            }
        }
    }

    // 4. Pozostałe 3 wolne pola to kolejno: Wieża, Król, Wieża!
    int rem = 0;
    for (int i = 0; i < 8; i++)
    {
        if (row[i] == 0)
        {
            if (rem == 0) row[i] = 4;
            else if (rem == 1) row[i] = 6;
            else row[i] = 4;
            rem++;
        }
    }
}

// Sprawdza pseudo-legalny ruch figury z (sx, sy) na (tx, ty)
static int ch_pseudo_move(ChessCell b[14][14], int sx, int sy, int tx, int ty, ChessRules* r, int ep_x, int ep_y)
{
    if (!ch_is_valid_sq(sx, sy, r->mode_4p) || !ch_is_valid_sq(tx, ty, r->mode_4p)) return 0;
    if (sx == tx && sy == ty) return 0;

    ChessCell src = b[sx][sy];
    ChessCell dst = b[tx][ty];

    if (src.type == 0 || src.type == 9) return 0;
    if (dst.type == 9) return 0; // Kaczki nie można zbić ani na nią wejść!
    if (dst.type != 0 && dst.owner == src.owner) return 0; // Nie bijemy swoich

    int dx = tx - sx;
    int dy = ty - sy;
    int adx = (dx < 0) ? -dx : dx;
    int ady = (dy < 0) ? -dy : dy;

    // 1. PIONEK
    if (src.type == 1)
    {
        int pdx, pdy;
        ch_pawn_dir(src.owner, r->mode_4p, &pdx, &pdy);

        // Ruch do przodu o 1 pole
        if (dx == pdx && dy == pdy && dst.type == 0)
            return 1;

        // Ruch o 2 pola ze startu
        if (dx == pdx * 2 && dy == pdy * 2 && dst.type == 0 &&
            b[sx + pdx][sy + pdy].type == 0 && ch_pawn_start_line(sx, sy, src.owner, r->mode_4p))
            return 1;

        // Bicie na skos (w przód względem kierunku marszu pionka)
        int is_diag_cap = 0;
        if (pdx == 0 && dy == pdy && adx == 1) is_diag_cap = 1; // Pionek idzie w pionie
        if (pdy == 0 && dx == pdx && ady == 1) is_diag_cap = 1; // Pionek idzie w poziomie (4P)

        if (is_diag_cap)
        {
            if (dst.type != 0 && dst.owner != src.owner) return 2;
            if (tx == ep_x && ty == ep_y && dst.type == 0) return 3; // En passant!
        }
        return 0;
    }

    // 2. SKOCZEK
    if (src.type == 2)
    {
        if ((adx == 1 && ady == 2) || (adx == 2 && ady == 1))
            return (dst.type != 0) ? 2 : 1;
        return 0;
    }

    // 3. KRÓL
    if (src.type == 6)
    {
        if (adx <= 1 && ady <= 1)
            return (dst.type != 0) ? 2 : 1;

        // Roszada (tylko w trybie 2P na linii bazowej, gdy król nie ruszył się)
        if (!r->mode_4p && !src.moved && dy == 0 && adx == 2)
        {
            int rook_x = (dx > 0) ? 7 : 0;
            int step = (dx > 0) ? 1 : -1;
            if (b[rook_x][sy].type == 4 && b[rook_x][sy].owner == src.owner && !b[rook_x][sy].moved)
            {
                for (int cx = sx + step; cx != rook_x; cx += step)
                    if (b[cx][sy].type != 0) return 0;
                return 4; // Kod roszady
            }
        }
        return 0;
    }

    // 4. FIGURY ŚLIZGAJĄCE SIĘ (Goniec=3, Wieża=4, Hetman=5)
    int is_diag = (adx == ady && adx > 0);
    int is_line = ((dx == 0 && ady > 0) || (dy == 0 && adx > 0));

    if (src.type == 3 && !is_diag) return 0;
    if (src.type == 4 && !is_line) return 0;
    if (src.type == 5 && !is_diag && !is_line) return 0;

    int step_x = (dx == 0) ? 0 : ((dx > 0) ? 1 : -1);
    int step_y = (dy == 0) ? 0 : ((dy > 0) ? 1 : -1);
    int steps = (adx > ady) ? adx : ady;

    for (int s = 1; s < steps; s++)
    {
        if (b[sx + step_x * s][sy + step_y * s].type != 0)
            return 0; // Droga zablokowana (przez figurę lub Kaczkę!)
    }

    return (dst.type != 0) ? 2 : 1;
}

// Sprawdza, czy pole (kx, ky) jest atakowane przez któregokolwiek przeciwnika
static int ch_is_square_attacked(ChessCell b[14][14], int kx, int ky, int me, ChessRules* r)
{
    int bsize = r->mode_4p ? 14 : 8;
    for (int x = 0; x < bsize; x++)
    {
        for (int y = 0; y < bsize; y++)
        {
            if (b[x][y].type != 0 && b[x][y].type != 9 && b[x][y].owner != me)
            {
                if (ch_pseudo_move(b, x, y, kx, ky, r, -1, -1) > 0)
                    return 1;
            }
        }
    }
    return 0;
}

// Sprawdza, czy gracz ma bicie (dla Antyszachów, gdzie bicie jest obowiązkowe!)
static int ch_has_capture(ChessCell b[14][14], int player, ChessRules* r, int ep_x, int ep_y)
{
    int bsize = r->mode_4p ? 14 : 8;
    for (int sx = 0; sx < bsize; sx++)
        for (int sy = 0; sy < bsize; sy++)
            if (b[sx][sy].owner == player && b[sx][sy].type != 0 && b[sx][sy].type != 9)
                for (int tx = 0; tx < bsize; tx++)
                    for (int ty = 0; ty < bsize; ty++)
                    {
                        int m = ch_pseudo_move(b, sx, sy, tx, ty, r, ep_x, ep_y);
                        if (m == 2 || m == 3) return 1;
                    }
    return 0;
}

// Pełna walidacja legalności ruchu (uwzględnia szach, antyszachy, kaczko-szachy itp.)
static int ch_is_legal_move(ChessCell b[14][14], int sx, int sy, int tx, int ty, ChessRules* r, int ep_x, int ep_y)
{
    int m = ch_pseudo_move(b, sx, sy, tx, ty, r, ep_x, ep_y);
    if (m == 0) return 0;

    int me = b[sx][sy].owner;

    // W Antyszachach obowiązuje przymus bicia!
    if (r->win_mode == 1)
    {
        if (ch_has_capture(b, me, r, ep_x, ep_y) && m != 2 && m != 3)
            return 0;
        return m; // W antyszachach król nie ma ochrony przed szachem
    }

    // W Kaczko-szachach i trybie 4P nie ma klasycznego zakazu wejścia pod szach (króla zbija się fizycznie)
    if (r->duck_chess || r->mode_4p)
        return m;

    // W klasycznych 2P (oraz 960, KotH, 3-Check, Atomic) król nie może zostać pod szachem po ruchu!
    ChessCell backup[8][8];
    for (int x = 0; x < 8; x++)
for (int y = 0; y < 8; y++)
backup[x][y] = b[x][y];
// Symulujemy ruch
b[tx][ty] = b[sx][sy];
b[sx][sy] = (ChessCell){0, 0, 0};
if (m == 3) b[tx][sy] = (ChessCell){0, 0, 0}; // En passant
if (m == 4) // Roszada
{
int rx = (tx > sx) ? 7 : 0;
int nrx = (tx > sx) ? tx - 1 : tx + 1;
b[nrx][sy] = b[rx][sy];
b[rx][sy] = (ChessCell){0, 0, 0};
}
// Atomic: eksplozja 3x3 przy biciu
if (r->win_mode == 4 && (m == 2 || m == 3))
{
for (int dx = -1; dx <= 1; dx++)
for (int dy = -1; dy <= 1; dy++)
if (tx + dx >= 0 && tx + dx < 8 && ty + dy >= 0 && ty + dy < 8)
if (dx == 0 && dy == 0 || b[tx + dx][ty + dy].type != 1) // Eksplozja oszczędza sąsiednie pionki
b[tx + dx][ty + dy] = (ChessCell){0, 0, 0};
}
// Szukamy naszego króla
int kx = -1, ky = -1;
for (int x = 0; x < 8; x++)
for (int y = 0; y < 8; y++)
if (b[x][y].owner == me && b[x][y].type == 6) { kx = x; ky = y; }
int in_check = 0;
if (kx == -1 && !(r->win_mode == 5 && me == 1))
in_check = 1; // Nasz król wybuchł w Atomic!
else if (kx != -1)
in_check = ch_is_square_attacked(b, kx, ky, me, r);
// Przywracamy planszę
for (int x = 0; x < 8; x++)
for (int y = 0; y < 8; y++)
b[x][y] = backup[x][y];
return in_check ? 0 : m;
}
void chess_ultimate(void)
{
const char* players_opt[] = {"2 GRACZY (8x8 KLASYK)  ", "4 GRACZY (14x14 ARENA) "};
const char* yesno_opt[]   = {"NIE                    ", "TAK                    "};
const char* win_opts[]    = {
"KLASYCZNY MAT / KROL   ",
"ANTYSZACHY (STRAC FIG.)",
"KING OF THE HILL (SROD)",
"THREE-CHECK (3 SZACHY) ",
"ATOMIC (WYBUCHY 3x3)   ",
"HORDE (36 PIONOW BIALE)"
};
const char* ai_opts[]     = {"TYLKO LUDZIE (LOKALNIE)", "Z BOTAMI CPU           "};
const char* themes[]      = {"DREWNIANA SZACHOWNICA  ", "TURNIEJOWY SZMARAGD    ", "LODOWY SZAFIR          ", "CYBER NEON             "};
MenuItem menu[] = {
{"Liczba graczy / Plansza", MENU_LIST,   0, 0, 1, 1, players_opt, 0},
{"Kaczko-Szachy (Duck)",    MENU_LIST,   0, 0, 1, 1, yesno_opt,   0},
{"Szachy Fischera (960)",   MENU_LIST,   0, 0, 1, 1, yesno_opt,   0},
{"Warunek zwyciestwa",      MENU_LIST,   0, 0, 5, 1, win_opts,    0},
{"Przeciwnicy CPU",         MENU_LIST,   1, 0, 1, 1, ai_opts,     0},
{"Kropki podpowiedzi",      MENU_LIST,   1, 0, 1, 1, yesno_opt,   0},
{"Wariant kolorystyczny",   MENU_LIST,   0, 0, 3, 1, themes,      0},
{"ROZPOCZNIJ PARTIE",       MENU_ACTION, 0, 0, 0, 0, 0,           0}
};
const unsigned int sq_dark[4]  = {0x00663818, 0x00184D28, 0x00183366, 0x00220A38};
const unsigned int sq_light[4] = {0x00D8B888, 0x00A8D8B8, 0x0099BBEE, 0x00441866};
// Kolory armii: [1=G1(Dół), 2=G2(Góra/Lewo), 3=G3(Góra 4P), 4=G4(Prawo 4P)]
const unsigned int army_bg[5]  = {0x00000000, 0x00EEEEEE, 0x00222222, 0x00CC1111, 0x001166DD};
const unsigned int army_fg[5]  = {0x00000000, 0x00111111, 0x00FFFF88, 0x00FFFFFF, 0x00FFFFFF};
const char* army_names[5]      = {"BRAK", "BIALE (DOL)  ", "CZARNE / NIEB", "CZERWONE(GOR)", "ZIELONE(PRAW)"};
const char piece_chars[10]     = {' ', 'P', 'N', 'B', 'R', 'Q', 'K', ' ', ' ', 'D'};
while (1)
{
clear_console_buffers();
int start = show_menu_box(16, 12, 96, 20, "LOTOS CHESS ULTIMATE - LACZENIE ODMIAN SZACHOW", menu, 8, 0x00121018, 0x00442288);
if (start == 0) return;
ChessRules rules = {
menu[0].value,
menu[2].value,
menu[1].value,
menu[3].value,
menu[4].value,
menu[5].value,
menu[6].value
};
int bsize = rules.mode_4p ? 14 : 8;
int num_players = rules.mode_4p ? 4 : 2;
ChessCell board[14][14];
for (int x = 0; x < 14; x++)
for (int y = 0; y < 14; y++)
board[x][y] = (ChessCell){0, 0, 0};
// Generujemy linię figur (klasyczną lub Fischera 960)
unsigned char back_rank[8] = {4, 2, 3, 5, 6, 3, 2, 4};
if (rules.fischer960) ch_gen_960(back_rank);
if (!rules.mode_4p)
{
// Rozstawienie 8x8
for (int x = 0; x < 8; x++)
{
board[x][0] = (ChessCell){back_rank[x], 2, 0};
board[x][1] = (ChessCell){1, 2, 0};
if (rules.win_mode != 5) // Nie Horde
{
board[x][7] = (ChessCell){back_rank[x], 1, 0};
board[x][6] = (ChessCell){1, 1, 0};
}
}
if (rules.win_mode == 5) // Horde: Białe mają 36 pionów!
{
for (int y = 4; y <= 7; y++)
for (int x = 0; x < 8; x++)
board[x][y] = (ChessCell){1, 1, 0};
board[1][3] = (ChessCell){1, 1, 0}; board[2][3] = (ChessCell){1, 1, 0};
board[5][3] = (ChessCell){1, 1, 0}; board[6][3] = (ChessCell){1, 1, 0};
}
}
else
{
// Rozstawienie 4 Graczy (14x14, środkowe 8 pól każdego boku: indeksy 3..10)
for (int i = 0; i < 8; i++)
{
// Gracz 1 (Dół, y=13, piony y=12)
board[3 + i][13] = (ChessCell){back_rank[i], 1, 0};
board[3 + i][12] = (ChessCell){1, 1, 0};
// Gracz 2 (Lewo, x=0, piony x=1)
board[0][3 + i]  = (ChessCell){back_rank[i], 2, 0};
board[1][3 + i]  = (ChessCell){1, 2, 0};
// Gracz 3 (Góra, y=0, piony y=1)
board[3 + i][0]  = (ChessCell){back_rank[i], 3, 0};
board[3 + i][1]  = (ChessCell){1, 3, 0};
// Gracz 4 (Prawo, x=13, piony x=12)
board[13][3 + i] = (ChessCell){back_rank[i], 4, 0};
board[12][3 + i] = (ChessCell){1, 4, 0};
}
}
int alive[5] = {0, 1, 1, rules.mode_4p ? 1 : 0, rules.mode_4p ? 1 : 0};
int checks_given[5] = {0, 0, 0, 0, 0};
int turn = 1;
int placing_duck = 0; // 1 = gracz wykonał ruch i teraz musi postawić Kaczkę!
int duck_x = -1, duck_y = -1;
int cx = bsize / 2, cy = bsize - 2;
int sel_x = -1, sel_y = -1;
int ep_x = -1, ep_y = -1;
int winner = 0;
const char* status_msg = "WYBIERZ FIGURE (SPACJA)";
int tile_px  = rules.mode_4p ? 6 : 10;
int board_px = bsize * tile_px;
int off_x    = 4;
int off_y    = (96 - board_px) / 2 + 1;
while (1)
{
// Sprawdzanie warunków zwycięstwa
if (winner == 0 && !placing_duck)
{
// 1. King of the Hill (król w centrum planszy)
if (rules.win_mode == 2)
{
int c1 = rules.mode_4p ? 6 : 3;
int c2 = rules.mode_4p ? 7 : 4;
for (int x = c1; x <= c2; x++)
for (int y = c1; y <= c2; y++)
if (board[x][y].type == 6) winner = board[x][y].owner;
}
// 2. Three-Check (3 szachy)
if (rules.win_mode == 3)
{
for (int p = 1; p <= num_players; p++)
if (checks_given[p] >= 3) winner = p;
}
// 3. Antyszachy (brak figur = wygrana!)
if (rules.win_mode == 1)
{
for (int p = 1; p <= num_players; p++)
{
if (!alive[p]) continue;
int cnt = 0;
for (int x = 0; x < bsize; x++)
for (int y = 0; y < bsize; y++)
if (board[x][y].owner == p) cnt++;
if (cnt == 0) winner = p;
}
}
else
{
// Sprawdzamy, czy królowie graczy jeszcze żyją
for (int p = 1; p <= num_players; p++)
{
if (!alive[p]) continue;
if (rules.win_mode == 5 && p == 1) continue; // Horde Białe nie mają króla
int has_king = 0;
for (int x = 0; x < bsize; x++)
for (int y = 0; y < bsize; y++)
if (board[x][y].owner == p && board[x][y].type == 6) has_king = 1;
if (!has_king)
{
alive[p] = 0;
// Usuwamy pozostałe figury wyeliminowanego gracza
for (int x = 0; x < bsize; x++)
for (int y = 0; y < bsize; y++)
if (board[x][y].owner == p) board[x][y] = (ChessCell){0, 0, 0};
}
}
// Horde: Białe przegrywają, gdy stracą wszystkie pionki
if (rules.win_mode == 5)
{
int p1_pawns = 0;
for (int x = 0; x < 8; x++)
for (int y = 0; y < 8; y++)
if (board[x][y].owner == 1) p1_pawns++;
if (p1_pawns == 0) alive[1] = 0;
}
int survivors = 0, last_p = 0;
for (int p = 1; p <= num_players; p++)
if (alive[p]) { survivors++; last_p = p; }
if (survivors <= 1) winner = last_p;
}
}
// Pomijamy wyeliminowanych graczy w 4P
while (winner == 0 && !alive[turn])
turn = (turn % num_players) + 1;
// ================= RYSOWANIE SZACHOWNICY =================
clear_console_buffers();
for (int gy = 0; gy < bsize; gy++)
{
for (int gx = 0; gx < bsize; gx++)
{
if (!ch_is_valid_sq(gx, gy, rules.mode_4p)) continue;
unsigned int bg = ((gx + gy) % 2 == 1) ? sq_dark[rules.theme] : sq_light[rules.theme];
// Wyróżnienie wzgórza (centrum) w King of the Hill
if (rules.win_mode == 2)
{
int c1 = rules.mode_4p ? 6 : 3;
int c2 = rules.mode_4p ? 7 : 4;
if (gx >= c1 && gx <= c2 && gy >= c1 && gy <= c2)
bg = ((gx + gy) % 2 == 1) ? 0x00665500 : 0x00998811;
}
int is_cur = (winner == 0 && gx == cx && gy == cy);
int is_sel = (winner == 0 && !placing_duck && gx == sel_x && gy == sel_y);
ChessCell cell = board[gx][gy];
int valid_hint = 0;
if (winner == 0 && rules.show_hints)
{
if (placing_duck && cell.type == 0)
valid_hint = 1;
else if (!placing_duck && sel_x != -1)
valid_hint = ch_is_legal_move(board, sel_x, sel_y, gx, gy, &rules, ep_x, ep_y);
}
int sx = off_x + gx * tile_px;
int sy = off_y + gy * tile_px;
for (int dy = 0; dy < tile_px; dy++)
{
for (int dx = 0; dx < tile_px; dx++)
{
unsigned int c_bg = bg;
unsigned int c_fg = 0x00FFFFFF;
char ch = ' ';
int on_edge = (dx == 0 || dx == tile_px - 1 || dy == 0 || dy == tile_px - 1);
if (is_cur && on_edge)
c_bg = placing_duck ? 0x00FFAA00 : 0x00FFFF00;
else if (is_sel && on_edge)
c_bg = 0x0000FF00;
else if (cell.type == 9 && dx >= 1 && dx <= tile_px - 2 && dy >= 1 && dy <= tile_px - 2)
{
// Żółta Kaczka blokująca pole!
c_bg = 0x00FFCC00;
c_fg = 0x00000000;
if (dx == tile_px / 2 && dy == tile_px / 2) ch = 'D';
}
else if (cell.type != 0 && dx >= 1 && dx <= tile_px - 2 && dy >= 1 && dy <= tile_px - 2)
{
c_bg = army_bg[cell.owner];
c_fg = army_fg[cell.owner];
if (dx == tile_px / 2 && dy == tile_px / 2)
ch = piece_chars[cell.type];
}
else if (valid_hint > 0 && dx == tile_px / 2 && dy == tile_px / 2)
{
c_bg = (valid_hint >= 2 && !placing_duck) ? 0x00CC0000 : 0x0000AA00;
ch = '+';
c_fg = 0x00FFFFFF;
}
drawchar(sx + dx, sy + dy, ch, c_fg, c_bg);
}
}
}
}
// Prawy panel statusu (x = 90..127)
int px = 90;
ch_text(px, 4,  "=== LOTOS CHESS ULTIMATE ===", 0x0000FFFF, 0x00000000);
ch_text(px, 6,  rules.mode_4p ? "PLANSZA: 4 GRACZY (14x14)" : "PLANSZA: 2 GRACZY (8x8)", 0x00FFFF00, 0x00000000);
ch_text(px, 8,  win_opts[rules.win_mode], 0x0000FF00, 0x00000000);
int mod_y = 10;
if (rules.duck_chess) { ch_text(px, mod_y++, "+ MODUL: KACZKO-SZACHY", 0x00FFCC00, 0x00000000); }
if (rules.fischer960) { ch_text(px, mod_y++, "+ MODUL: FISCHER 960",   0x00FF88FF, 0x00000000); }
if (winner == 0)
{
ch_text(px, 14, "AKTUALNA TURA:", 0x00888888, 0x00000000);
ch_text(px, 16, army_names[turn], army_fg[turn], army_bg[turn]);
if (placing_duck)
ch_text(px, 19, "! POSTAW KACZKE (SPACJA) !", 0x00000000, 0x00FFCC00);
else
ch_text(px, 19, status_msg, 0x0000FF00, 0x00000000);
if (rules.win_mode == 3)
{
ch_text(px, 22, "LICZNIK SZACHOW (DO 3):", 0x00AAAAAA, 0x00000000);
for (int p = 1; p <= num_players; p++)
{
ch_text(px, 23 + p, army_names[p], army_fg[p], army_bg[p]);
ch_num (px + 15, 23 + p, checks_given[p], 0x00FFFF00, 0x00000000);
}
}
}
else
{
ch_text(px, 15, "=== KONIEC PARTII! ===", 0x00FFFF00, 0x00000000);
ch_text(px, 17, "ZWYCIEZCA:", 0x0000FF00, 0x00000000);
ch_text(px, 19, army_names[winner], army_fg[winner], army_bg[winner]);
ch_text(px, 23, "[M] Wroc do menu opcji", 0x0000FF00, 0x00000000);
ch_text(px, 25, "[Q] Wyjdz do LOTOS OS ", 0x00CCCCCC, 0x00000000);
}
ch_text(px, 32, "STEROWANIE:", 0x00888888, 0x00000000);
ch_text(px, 34, "W/A/S/D - Ruch kursorem", 0x00CCCCCC, 0x00000000);
ch_text(px, 36, "SPACJA  - Wybierz / Ruch", 0x00CCCCCC, 0x00000000);
ch_text(px, 38, "C       - Odznacz figure", 0x00CCCCCC, 0x00000000);
ch_text(px, 40, "Q       - Wyjscie", 0x00CCCCCC, 0x00000000);
scnconsole();
if (winner != 0)
{
char ek = 0;
while ((ek = legacy_get_char_arrows()) == 0);
if (ek == 'm') break;
if (ek == 'q') return;
continue;
}
// ================= RUCH BOTA CPU (Gracze >= 2 gdy włączone CPU) =================
if (rules.ai_count == 1 && turn >= 2)
{
for (volatile int d = 0; d < 18000000; d++);
if (placing_duck)
{
// Bot stawia kaczkę na losowym wolnym polu (najchętniej blisko wroga)
int tries = 0;
while (tries < 200)
{
int rx = rand_range(0, bsize - 1);
int ry = rand_range(0, bsize - 1);
if (ch_is_valid_sq(rx, ry, rules.mode_4p) && board[rx][ry].type == 0)
{
if (duck_x != -1 && board[duck_x][duck_y].type == 9)
board[duck_x][duck_y] = (ChessCell){0, 0, 0};
duck_x = rx; duck_y = ry;
board[duck_x][duck_y] = (ChessCell){9, 0, 0};
break;
}
tries++;
}
placing_duck = 0;
turn = (turn % num_players) + 1;
status_msg = "TWOJA KOLEJ!           ";
continue;
}
int best_sx = -1, best_sy = -1, best_tx = -1, best_ty = -1, best_score = -99999;
const int piece_val[10] = {0, 10, 30, 32, 50, 90, 500, 0, 0, 0};
for (int sx = 0; sx < bsize; sx++)
{
for (int sy = 0; sy < bsize; sy++)
{
if (board[sx][sy].owner != turn || board[sx][sy].type == 0 || board[sx][sy].type == 9) continue;
for (int tx = 0; tx < bsize; tx++)
{
for (int ty = 0; ty < bsize; ty++)
{
int m = ch_is_legal_move(board, sx, sy, tx, ty, &rules, ep_x, ep_y);
if (m > 0)
{
int eval = rand_range(1, 15);
if (m == 2 || m == 3)
{
int cap_val = (m == 3) ? 10 : piece_val[board[tx][ty].type];
eval += (rules.win_mode == 1) ? (200 - cap_val) : (cap_val * 3);
}
if (rules.win_mode == 2 && board[sx][sy].type == 6)
{
int c = bsize / 2;
int dist = ((tx > c) ? tx - c : c - tx) + ((ty > c) ? ty - c : c - ty);
eval += (10 - dist) * 15;
}
if (eval > best_score)
{
best_score = eval;
best_sx = sx; best_sy = sy; best_tx = tx; best_ty = ty;
}
}
}
}
}
}
if (best_sx != -1)
{
int m = ch_is_legal_move(board, best_sx, best_sy, best_tx, best_ty, &rules, ep_x, ep_y);
ChessCell moving = board[best_sx][best_sy];
moving.moved = 1;
board[best_tx][best_ty] = moving;
board[best_sx][best_sy] = (ChessCell){0, 0, 0};
if (m == 3) board[best_tx][best_sy] = (ChessCell){0, 0, 0};
if (m == 4)
{
int rx = (best_tx > best_sx) ? 7 : 0;
int nrx = (best_tx > best_sx) ? best_tx - 1 : best_tx + 1;
board[nrx][best_sy] = board[rx][best_sy];
board[rx][best_sy] = (ChessCell){0, 0, 0};
}
// Promocja piona (Hetman, a w Antyszachach Król)
if (moving.type == 1 && ch_pawn_promo_line(best_tx, best_ty, turn, rules.mode_4p))
board[best_tx][best_ty].type = (rules.win_mode == 1) ? 6 : 5;
// Atomic wybuch
if (rules.win_mode == 4 && (m == 2 || m == 3))
{
for (int dx = -1; dx <= 1; dx++)
for (int dy = -1; dy <= 1; dy++)
if (ch_is_valid_sq(best_tx + dx, best_ty + dy, rules.mode_4p))
if ((dx == 0 && dy == 0) || board[best_tx + dx][best_ty + dy].type != 1)
board[best_tx + dx][best_ty + dy] = (ChessCell){0, 0, 0};
}
// Three-Check zliczanie szacha
if (rules.win_mode == 3)
{
for (int x = 0; x < bsize; x++)
for (int y = 0; y < bsize; y++)
if (board[x][y].type == 6 && board[x][y].owner != turn)
if (ch_is_square_attacked(board, x, y, board[x][y].owner, &rules))
checks_given[turn]++;
}
ep_x = -1; ep_y = -1;
if (moving.type == 1 && ((best_ty - best_sy == 2) || (best_sy - best_ty == 2)))
{
ep_x = best_tx;
ep_y = (best_sy + best_ty) / 2;
}
if (rules.duck_chess)
{
placing_duck = 1;
}
else
{
turn = (turn % num_players) + 1;
status_msg = "TWOJA KOLEJ!           ";
}
}
else
{
// Brak legalnych ruchów (Mat lub Pat)
if (rules.win_mode == 1) winner = turn; // W antyszachach brak ruchu = wygrana!
else alive[turn] = 0;
turn = (turn % num_players) + 1;
}
continue;
}
// ================= RUCH CZŁOWIEKA =================
char k = 0;
while ((k = legacy_get_char_arrows()) == 0);
if (k == 'q') return;
if (k == 'w' && cy > 0 && ch_is_valid_sq(cx, cy - 1, rules.mode_4p)) cy--;
if (k == 's' && cy < bsize - 1 && ch_is_valid_sq(cx, cy + 1, rules.mode_4p)) cy++;
if (k == 'a' && cx > 0 && ch_is_valid_sq(cx - 1, cy, rules.mode_4p)) cx--;
if (k == 'd' && cx < bsize - 1 && ch_is_valid_sq(cx + 1, cy, rules.mode_4p)) cx++;
if (k == 'c' && !placing_duck)
{
sel_x = -1; sel_y = -1;
status_msg = "ODZNACZONO FIGURE      ";
}
if (k == ' ')
{
// Faza stawiania Kaczki (w Kaczko-szachach)
if (placing_duck)
{
if (board[cx][cy].type == 0)
{
if (duck_x != -1 && board[duck_x][duck_y].type == 9)
board[duck_x][duck_y] = (ChessCell){0, 0, 0};
duck_x = cx; duck_y = cy;
board[duck_x][duck_y] = (ChessCell){9, 0, 0};
placing_duck = 0;
turn = (turn % num_players) + 1;
status_msg = "RUCH WYKONANY!         ";
}
else
{
status_msg = "POLE MUSI BYC PUSTE!   ";
}
continue;
}
// Wybór własnej figury
if (board[cx][cy].owner == turn && board[cx][cy].type != 0 && board[cx][cy].type != 9)
{
sel_x = cx; sel_y = cy;
status_msg = "WYBIERZ POLE DOCELOWE  ";
}
// Wykonanie ruchu wybraną figurą
else if (sel_x != -1)
{
int m = ch_is_legal_move(board, sel_x, sel_y, cx, cy, &rules, ep_x, ep_y);
if (m > 0)
{
ChessCell moving = board[sel_x][sel_y];
moving.moved = 1;
board[cx][cy] = moving;
board[sel_x][sel_y] = (ChessCell){0, 0, 0};
if (m == 3) board[cx][sel_y] = (ChessCell){0, 0, 0};
if (m == 4)
{
int rx = (cx > sel_x) ? 7 : 0;
int nrx = (cx > sel_x) ? cx - 1 : cx + 1;
board[nrx][sel_y] = board[rx][sel_y];
board[rx][sel_y] = (ChessCell){0, 0, 0};
}
// Promocja piona (w Antyszachach na Króla, w innych na Hetmana)
if (moving.type == 1 && ch_pawn_promo_line(cx, cy, turn, rules.mode_4p))
board[cx][cy].type = (rules.win_mode == 1) ? 6 : 5;
// Atomic: eksplozja 3x3!
if (rules.win_mode == 4 && (m == 2 || m == 3))
{
for (int dx = -1; dx <= 1; dx++)
for (int dy = -1; dy <= 1; dy++)
if (ch_is_valid_sq(cx + dx, cy + dy, rules.mode_4p))
if ((dx == 0 && dy == 0) || board[cx + dx][cy + dy].type != 1)
board[cx + dx][cy + dy] = (ChessCell){0, 0, 0};
}
// Three-Check: sprawdzanie szacha
if (rules.win_mode == 3)
{
for (int x = 0; x < bsize; x++)
for (int y = 0; y < bsize; y++)
if (board[x][y].type == 6 && board[x][y].owner != turn)
if (ch_is_square_attacked(board, x, y, board[x][y].owner, &rules))
checks_given[turn]++;
}
ep_x = -1; ep_y = -1;
if (moving.type == 1 && ((cy - sel_y == 2) || (sel_y - cy == 2)))
{
ep_x = cx;
ep_y = (sel_y + cy) / 2;
}
sel_x = -1; sel_y = -1;
if (rules.duck_chess)
{
placing_duck = 1;
status_msg = "POSTAW KACZKE (SPACJA) ";
}
else
{
turn = (turn % num_players) + 1;
status_msg = "DOBRY RUCH!            ";
}
}
else
{
status_msg = (rules.win_mode == 1) ? "OBOWIAZEK BICIA / BLAD!" : "NIEDOZWOLONY RUCH!     ";
}
}
}
}
}
}
// ================= NOWA KONSOLA LOTOS OS SHELL 2.0 (DEDYKOWANE BUFORY + NOWY FONT) =================

#define SH_COLS       128
#define SH_ROWS       96
#define SH_SCROLL_MAX 300
#define SH_CMD_MAX    256
#define SH_HIST_MAX   20

// Dedykowane bufory nowej konsoli
static char         sh_buf_char[SH_COLS][SH_SCROLL_MAX];
static unsigned int sh_buf_fg[SH_COLS][SH_SCROLL_MAX];
static unsigned int sh_buf_bg[SH_COLS][SH_SCROLL_MAX];

static char sh_cmd_buf[SH_CMD_MAX];
static int  sh_cmd_len = 0;

static char sh_hist_buf[SH_HIST_MAX][SH_CMD_MAX];
static int  sh_hist_count = 0;

// Pamięć optymalizacji ekranu (Pentium Fast)
static char         sh_prev_c[SH_COLS][SH_ROWS];
static unsigned int sh_prev_fg[SH_COLS][SH_ROWS];
static unsigned int sh_prev_bg[SH_COLS][SH_ROWS];

static unsigned int sh_fg_color   = 0x0000FF00; // Jasnozielony tekst
static unsigned int sh_bg_color   = 0x00050810; // Ciemne tło
static unsigned int sh_bar_color  = 0x00003388; // Pasek statusu
static int sh_prompt_style        = 0;
static int sh_fast_pentium        = 1;

static int sh_cur_x  = 1;
static int sh_cur_y  = 1;
static int sh_view_y = 0;

static void sh_reset_diff(void)
{
    for (int x = 0; x != SH_COLS; x++)
        for (int y = 0; y != SH_ROWS; y++)
        {
            sh_prev_c[x][y]  = 0;
            sh_prev_fg[x][y] = 0xFFFFFFFF;
            sh_prev_bg[x][y] = 0xFFFFFFFF;
        }
}

void sh_render_screen(int force_full)
{
    // Rysujemy górny pasek statusu (y = 0)
    const char* top_txt = " LOTOS OS SHELL v2.0 | [help] Komendy | [color] Kolory | [games] Nowe Gry | [notepad] Edytor ";
    int top_len = 0;
    while (top_txt[top_len] != '\0') top_len++;

    for (int x = 0; x != SH_COLS; x++)
    {
        char tc = (x >= 1 && x <= top_len) ? top_txt[x - 1] : ' ';
        if (force_full || !sh_fast_pentium || sh_prev_c[x][0] != tc || sh_prev_bg[x][0] != sh_bar_color)
        {
            sh_draw_glyph(x, 0, tc, 0x00FFFFFF, sh_bar_color);
            sh_prev_c[x][0]  = tc;
            sh_prev_fg[x][0] = 0x00FFFFFF;
            sh_prev_bg[x][0] = sh_bar_color;
        }
    }

    // Rysujemy treść z dedykowanego bufora sh_buf_* (wiersze ekranowe y = 1..95)
    for (int sy = 1; sy != SH_ROWS; sy++)
    {
        int buf_y = sh_view_y + (sy - 1);
        for (int x = 0; x != SH_COLS; x++)
        {
            char c = ' ';
            unsigned int fg = sh_fg_color;
            unsigned int bg = sh_bg_color;

            if (buf_y >= 0 && !(buf_y >= SH_SCROLL_MAX))
            {
                c  = sh_buf_char[x][buf_y];
                fg = sh_buf_fg[x][buf_y];
                bg = sh_buf_bg[x][buf_y];
            }

            if (force_full || !sh_fast_pentium ||
                c != sh_prev_c[x][sy] || fg != sh_prev_fg[x][sy] || bg != sh_prev_bg[x][sy])
            {
                sh_draw_glyph(x, sy, c, fg, bg);
                sh_prev_c[x][sy]  = c;
                sh_prev_fg[x][sy] = fg;
                sh_prev_bg[x][sy] = bg;
            }
        }
    }
}

void sh_clear(void)
{
    for (int x = 0; x != SH_COLS; x++)
    {
        for (int y = 0; y != SH_SCROLL_MAX; y++)
        {
            sh_buf_char[x][y] = ' ';
            sh_buf_fg[x][y]   = sh_fg_color;
            sh_buf_bg[x][y]   = sh_bg_color;
        }
    }
    sh_cur_x  = 1;
    sh_cur_y  = 1;
    sh_view_y = 0;
    sh_render_screen(1);
}

static void sh_shift_buffer_up(void)
{
    for (int y = 0; y != SH_SCROLL_MAX - 1; y++)
    {
        for (int x = 0; x != SH_COLS; x++)
        {
            sh_buf_char[x][y] = sh_buf_char[x][y + 1];
            sh_buf_fg[x][y]   = sh_buf_fg[x][y + 1];
            sh_buf_bg[x][y]   = sh_buf_bg[x][y + 1];
        }
    }
    for (int x = 0; x != SH_COLS; x++)
    {
        sh_buf_char[x][SH_SCROLL_MAX - 1] = ' ';
        sh_buf_fg[x][SH_SCROLL_MAX - 1]   = sh_fg_color;
        sh_buf_bg[x][SH_SCROLL_MAX - 1]   = sh_bg_color;
    }
}

void sh_putc(char c, unsigned int fg, unsigned int bg)
{
    if (c == '\n')
    {
        sh_cur_x = 1;
        sh_cur_y++;
        if (sh_cur_y >= SH_SCROLL_MAX)
        {
            sh_shift_buffer_up();
            sh_cur_y = SH_SCROLL_MAX - 1;
        }
        if (sh_cur_y >= sh_view_y + (SH_ROWS - 2))
            sh_view_y = sh_cur_y - (SH_ROWS - 2);
        return;
    }

    if (c == '\b')
    {
        if (sh_cur_x > 1)
        {
            sh_cur_x--;
            sh_buf_char[sh_cur_x][sh_cur_y] = ' ';
            sh_buf_fg[sh_cur_x][sh_cur_y]   = fg;
            sh_buf_bg[sh_cur_x][sh_cur_y]   = bg;
        }
        return;
    }

    sh_buf_char[sh_cur_x][sh_cur_y] = c;
    sh_buf_fg[sh_cur_x][sh_cur_y]   = fg;
    sh_buf_bg[sh_cur_x][sh_cur_y]   = bg;
    sh_cur_x++;

    if (sh_cur_x >= SH_COLS - 1)
    {
        sh_cur_x = 1;
        sh_cur_y++;
        if (sh_cur_y >= SH_SCROLL_MAX)
        {
            sh_shift_buffer_up();
            sh_cur_y = SH_SCROLL_MAX - 1;
        }
        if (sh_cur_y >= sh_view_y + (SH_ROWS - 2))
            sh_view_y = sh_cur_y - (SH_ROWS - 2);
    }
}

void sh_print_color(const char* txt, unsigned int fg)
{
    for (int i = 0; txt[i] != '\0'; i++)
        sh_putc(txt[i], fg, sh_bg_color);
}

void sh_print(const char* txt)
{
    sh_print_color(txt, sh_fg_color);
}

void sh_println(const char* txt)
{
    sh_print(txt);
    sh_putc('\n', sh_fg_color, sh_bg_color);
}

static void sh_print_prompt(void)
{
    if (sh_prompt_style == 0)
        sh_print_color("LOTOS> ", 0x00FFFF00);
    else if (sh_prompt_style == 1)
        sh_print_color("root@lotos:# ", 0x0000FFFF);
    else
        sh_print_color(">> ", 0x00FF55FF);
}

// Okno ustawień kolorów nowej konsoli
void shell_settings(void)
{
    const char* color_names[] = {
        "JASNOZIELONY (HACKER) ",
        "BIALY (KLASYCZNY)     ",
        "ZOLTY (BURSZTYN)      ",
        "BLEKITNY (CYBER)      ",
        "CZERWONY (ALARM)      ",
        "ROZOWY (NEON)         ",
        "SZARY (STONOWANY)     ",
        "CZARNY (CIEMNY)       ",
        "GRANATOWY (NOC)       ",
        "CIEMNOZIELONY (MATRIX)"
    };
    const unsigned int palette[] = {
        0x0000FF00, 0x00FFFFFF, 0x00FFFF00, 0x0000FFFF, 0x00FF3333,
        0x00FF44FF, 0x00888888, 0x00000000, 0x00050A24, 0x00001A00
    };
    const char* prompt_names[] = {"LOTOS>        ", "root@lotos:#  ", ">>            "};
    const char* render_names[] = {"PENTIUM FAST (SZYBKI) ", "NOWOCZESNY (PELNY)    "};

    int cur_fg = 0, cur_bg = 8, cur_bar = 8;
    for (int i = 0; i != 10; i++)
    {
        if (palette[i] == sh_fg_color)  cur_fg = i;
        if (palette[i] == sh_bg_color)  cur_bg = i;
        if (palette[i] == sh_bar_color) cur_bar = i;
    }

    MenuItem menu[] = {
        {"Kolor tekstu konsoli", MENU_LIST,   cur_fg,          0, 9, 1, color_names,  0},
        {"Kolor tla konsoli",    MENU_LIST,   cur_bg,          0, 9, 1, color_names,  0},
        {"Kolor gornego paska",  MENU_LIST,   cur_bar,         0, 9, 1, color_names,  0},
        {"Styl znaku zachety",   MENU_LIST,   sh_prompt_style, 0, 2, 1, prompt_names, 0},
        {"Tryb odswiezania CPU", MENU_LIST,   sh_fast_pentium, 0, 1, 1, render_names, 0},
        {"ZASTOSUJ KOLORY",      MENU_ACTION, 0,               0, 0, 0, 0,            0}
    };

    int res = show_menu_box(20, 16, 88, 18, "USTAWIENIA NOWEJ KONSOLI LOTOS OS", menu, 6, 0x00101424, 0x000055AA);
    if (res == 1)
    {
        sh_fg_color     = palette[menu[0].value];
        sh_bg_color     = palette[menu[1].value];
        sh_bar_color    = palette[menu[2].value];
        sh_prompt_style = menu[3].value;
        sh_fast_pentium = menu[4].value;

        for (int x = 0; x != SH_COLS; x++)
        {
            for (int y = 0; y != SH_SCROLL_MAX; y++)
            {
                sh_buf_bg[x][y] = sh_bg_color;
                sh_buf_fg[x][y] = sh_fg_color;
            }
        }
    }
    sh_render_screen(1);
}

// Nowy LOTOS Notepad (używa sh_get_char i sh_draw_glyph!)
void new_notepad(void)
{
    static char np_doc[120][120];
    static int np_ready = 0;
    if (!np_ready)
    {
        for (int r = 0; r != 120; r++)
            for (int c = 0; c != 120; c++)
                np_doc[r][c] = '\0';
        np_ready = 1;
    }

    int cur_r = 0, cur_c = 0;
    int scroll_r = 0;
    int theme = 0;
    const unsigned int np_bg[]  = {0x00101018, 0x00EEEEEE, 0x00000077};
    const unsigned int np_fg[]  = {0x00FFFFFF, 0x00111111, 0x00FFFF55};
    const unsigned int np_bar[] = {0x00333355, 0x00444444, 0x0000AAAA};

    while (1)
    {
        if (cur_r < scroll_r) scroll_r = cur_r;
        if (cur_r >= scroll_r + 92) scroll_r = cur_r - 91;

        const char* top = " LOTOS NOTEPAD PRO | [ESC] Powrot do konsoli | [TAB] Zmien kolor | [ENTER] Nowa linia | [BACKSPACE] Usun ";
        int tlen = 0; while (top[tlen] != '\0') tlen++;

        for (int x = 0; x != 128; x++)
        {
            char tc = (x >= 1 && x <= tlen) ? top[x - 1] : ' ';
            sh_draw_glyph(x, 0, tc, 0x00FFFFFF, np_bar[theme]);
        }

        for (int vr = 0; vr != 94; vr++)
        {
            int r = scroll_r + vr;
            int sy = 1 + vr;

            for (int x = 0; x != 128; x++)
                sh_draw_glyph(x, sy, ' ', np_fg[theme], np_bg[theme]);

            if (r >= 120) continue;

            sh_draw_glyph(1, sy, '0' + ((r + 1) / 100), 0x00888888, np_bg[theme]);
            sh_draw_glyph(2, sy, '0' + (((r + 1) / 10) % 10), 0x00888888, np_bg[theme]);
            sh_draw_glyph(3, sy, '0' + ((r + 1) % 10), 0x00888888, np_bg[theme]);
            sh_draw_glyph(4, sy, '|', 0x00555555, np_bg[theme]);

            for (int c = 0; c != 120; c++)
            {
                char ch = np_doc[r][c];
                if (ch == '\0') break;
                sh_draw_glyph(6 + c, sy, ch, np_fg[theme], np_bg[theme]);
            }
        }

        int scr_cx = 6 + cur_c;
        int scr_cy = 1 + (cur_r - scroll_r);
        char under = (np_doc[cur_r][cur_c] != '\0') ? np_doc[cur_r][cur_c] : ' ';
if (scr_cx <= 126 && scr_cy <= 94)
sh_draw_glyph(scr_cx, scr_cy, under, 0x00000000, 0x0000FF00);
const char* foot = " Dedykowany bufor Notatnika: 120x120 znakow (zachowywany w pamieci) ";
int flen = 0; while (foot[flen] != '\0') flen++;
for (int x = 0; x != 128; x++)
{
char fc = (x >= 1 && x <= flen) ? foot[x - 1] : ' ';
sh_draw_glyph(x, 95, fc, 0x00FFFF00, np_bar[theme]);
}
char k = 0;
while ((k = sh_get_char()) == 0);
if (k == 27) // ESC -> powrót do konsoli
{
sh_render_screen(1);
return;
}
else if (k == '\t')
{
theme = (theme + 1) % 3;
}
else if (k == SH_KEY_UP && cur_r > 0)
{
cur_r--;
int len = 0; while (np_doc[cur_r][len] != '\0') len++;
if (cur_c > len) cur_c = len;
}
else if (k == SH_KEY_DOWN && cur_r < 119)
{
cur_r++;
int len = 0; while (np_doc[cur_r][len] != '\0') len++;
if (cur_c > len) cur_c = len;
}
else if (k == SH_KEY_LEFT && cur_c > 0)
{
cur_c--;
}
else if (k == SH_KEY_RIGHT && cur_c < 118)
{
if (np_doc[cur_r][cur_c] != '\0') cur_c++;
}
else if (k == '\b')
{
if (cur_c > 0)
{
for (int i = cur_c - 1; i != 118; i++)
np_doc[cur_r][i] = np_doc[cur_r][i + 1];
cur_c--;
}
else if (cur_r > 0)
{
int prev_len = 0;
while (np_doc[cur_r - 1][prev_len] != '\0') prev_len++;
for (int i = 0; np_doc[cur_r][i] != '\0' && prev_len + i < 118; i++)
{
np_doc[cur_r - 1][prev_len + i] = np_doc[cur_r][i];
np_doc[cur_r - 1][prev_len + i + 1] = '\0';
}
for (int r = cur_r; r != 119; r++)
for (int c = 0; c != 120; c++)
np_doc[r][c] = np_doc[r + 1][c];
cur_r--;
cur_c = prev_len;
}
}
else if (k == '\n')
{
if (cur_r < 119)
{
for (int r = 119; r > cur_r + 1; r--)
for (int c = 0; c != 120; c++)
np_doc[r][c] = np_doc[r - 1][c];
int j = 0;
for (int i = cur_c; np_doc[cur_r][i] != '\0'; i++)
{
np_doc[cur_r + 1][j++] = np_doc[cur_r][i];
np_doc[cur_r][i] = '\0';
}
np_doc[cur_r + 1][j] = '\0';
cur_r++;
cur_c = 0;
}
}
else if (k >= 32 && k <= 126)
{
int len = 0;
while (np_doc[cur_r][len] != '\0') len++;
if (len < 118)
{
for (int i = len; i >= cur_c; i--)
np_doc[cur_r][i + 1] = np_doc[cur_r][i];
np_doc[cur_r][cur_c] = k;
cur_c++;
}
}
}
}
void new_game_center(void)
{
MenuItem games_menu[] = {
{"1. SUPER SNAKE (Opcje, 2x2)", MENU_ACTION, 0, 0, 0, 0, 0, supersnake},
{"2. SUPER SAPER (Pentium Fast)", MENU_ACTION, 0, 0, 0, 0, 0, supersaper},
{"3. PAC-MAN (128 Poziomow)   ", MENU_ACTION, 0, 0, 0, 0, 0, pacman128},
{"4. WARCABY PRO (6 odmian)   ", MENU_ACTION, 0, 0, 0, 0, 0, warcaby_game},
{"5. SZACHY ULTIMATE (4P/Duck)", MENU_ACTION, 0, 0, 0, 0, 0, chess_ultimate},
{"6. SIMCITY (Budowa + Zapis) ", MENU_ACTION, 0, 0, 0, 0, 0, simcity_game},
{"6. REVERSI (Othello vs CPU) ", MENU_ACTION, 0, 0, 0, 0, 0, reversi_game},
{"7. TETRIS ULTRA v2 (Bot AI) ", MENU_ACTION, 0, 0, 0, 0, 0, tetris_ultra_game},
{"8. BACKROOMS EXPLORER (3D)  ", MENU_ACTION, 0, 0, 0, 0, 0, backroom_explorer_game}
};
show_menu_box(22, 16, 84, 20, "LOTOS GAME CENTER - NOWE GRY", games_menu, 9, 0x00120C24, 0x006600AA);
sh_render_screen(1);
}

void cmd_upnp(void)
{
    sh_println("Wysylanie zadania NAT-PMP / UPnP IGD do routera (UDP 7777)...");
    net_auto_port_forward(7777);
    sh_println(net_upnp_status);
}

void cmd_vcb(void) { vcb_game(); }

#include "help_menu.h"

// ================= LASM: KOMPILATOR LOTOS ASSEMBLY DO KODU MASZYNOWEGO X86 =================

// Pamięć wykonywalna na wygenerowany kod maszynowy x86 (16 KB)
unsigned char lasm_code_mem[16384] __attribute__((aligned(16)));
static int lasm_code_len = 0;

// Bufor kodu źródłowego LASM (100 linii po 80 znaków)
char lasm_src[100][80];
static int  lasm_src_ready = 0;

// Tabela etykiet (skoków) do kompilacji 2-przebiegowej
typedef struct {
    char name[24];
    int offset;
} LasmLabel;

typedef struct {
    int patch_offset; // Gdzie w kodzie maszynowym wpisać adres docelowy rel32
    char target[24];  // Nazwa etykiety
} LasmFixup;

// Funkcje pomocnicze emitujące surowe bajty maszynowe x86 (IA-32)
static void emit_u8(unsigned char b)
{
    if (lasm_code_len < 16380)
        lasm_code_mem[lasm_code_len++] = b;
}

static void emit_u32(unsigned int val)
{
    emit_u8((unsigned char)(val & 0xFF));
    emit_u8((unsigned char)((val >> 8) & 0xFF));
    emit_u8((unsigned char)((val >> 16) & 0xFF));
    emit_u8((unsigned char)((val >> 24) & 0xFF));
}

// Emisja rozkazu x86 CALL rel32 bezpośrednio do dowolnej funkcji C w kernelu!
static void emit_call_func(void* func_ptr)
{
    emit_u8(0xE8); // Opcode: CALL rel32
    unsigned int next_ip = (unsigned int)(&lasm_code_mem[lasm_code_len + 4]);
    unsigned int target  = (unsigned int)func_ptr;
    emit_u32(target - next_ip);
}

// Mapowanie rejestrów LASM (R0..R5) na kody rejestrów procesora Intel x86:
// R0=EAX(0), R1=EBX(3), R2=ECX(1), R3=EDX(2), R4=ESI(6), R5=EDI(7)
static int lasm_parse_reg(const char* tok)
{
    if (tok[0] != 'R' && tok[0] != 'r') return -1;
    if (tok[2] != '\0') return -1;
    if (tok[1] == '0') return 0; // EAX
    if (tok[1] == '1') return 3; // EBX
    if (tok[1] == '2') return 1; // ECX
    if (tok[1] == '3') return 2; // EDX
    if (tok[1] == '4') return 6; // ESI
    if (tok[1] == '5') return 7; // EDI
    return -1;
}

// Parsuje liczbę dziesiętną, szesnastkową (0x...) lub znak ASCII ('A')
static int lasm_parse_imm(const char* tok, int* ok)
{
    *ok = 1;
    if (tok[0] == '\'' && tok[1] != '\0' && tok[2] == '\'')
        return (int)(unsigned char)tok[1];

    int neg = 0, idx = 0;
    if (tok[0] == '-') { neg = 1; idx = 1; }

    unsigned int val = 0;
    if (tok[idx] == '0' && (tok[idx + 1] == 'x' || tok[idx + 1] == 'X'))
    {
        idx += 2;
        if (tok[idx] == '\0') { *ok = 0; return 0; }
        while (tok[idx] != '\0')
        {
            char c = tok[idx++];
            val <<= 4;
            if (c >= '0' && c <= '9') val |= (c - '0');
            else if (c >= 'a' && c <= 'f') val |= (c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') val |= (c - 'A' + 10);
            else { *ok = 0; return 0; }
        }
    }
    else
    {
        if (tok[idx] == '\0') { *ok = 0; return 0; }
        while (tok[idx] != '\0')
        {
            char c = tok[idx++];
            if (c >= '0' && c <= '9') val = val * 10 + (c - '0');
            else { *ok = 0; return 0; }
        }
    }
    return neg ? -(int)val : (int)val;
}

// Emisja PUSH argumentu (rejestru lub stałej) na stos x86 przed wywołaniem funkcji LOTOS OS
static int emit_push_arg(const char* tok)
{
    int reg = lasm_parse_reg(tok);
    if (reg != -1)
    {
        emit_u8(0x50 + reg); // PUSH reg32
        return 1;
    }
    int ok = 0;
    int imm = lasm_parse_imm(tok, &ok);
    if (ok)
    {
        emit_u8(0x68); // PUSH imm32
        emit_u32((unsigned int)imm);
        return 1;
    }
    return 0;
}

// Pomocnicza funkcja opóźnienia dla LASM
static void lasm_kernel_delay(int count)
{
    for (volatile int i = 0; i < count; i++);
}

// Wrzuca gotowy, przykładowy program demonstracyjny w LASM na start
static void lasm_load_demo(void)
{
    for (int r = 0; r != 100; r++)
        for (int c = 0; c != 80; c++)
            lasm_src[r][c] = '\0';

    const char* demo[] = {
        "; === DEMO LASM: KOD MASZYNOWY X86 W LOTOS OS ===",
        "; R0..R5 to rejestry CPU | ESC konczy program",
        "MOV R4, 0",
        "petla:",
        "RAND R0, 2, 126",
        "RAND R1, 2, 94",
        "RAND R2, 0x00111111, 0x00FFFFFF",
        "CHAR R0, R1, '*', R2, 0x00000022",
        "INC R4",
        "CMP R4, 15",
        "JL petla",
        "DELAY 8000000",
        "RET"
    };

    for (int i = 0; i != 13; i++)
    {
        for (int j = 0; demo[i][j] != '\0'; j++)
            lasm_src[i][j] = demo[i][j];
    }
    lasm_src_ready = 1;
}

// Kompiluje kod źródłowy LASM do surowego kodu maszynowego x86!
// Zwraca 0 jeśli sukces, lub numer linii (1..100) w której wystąpił błąd składni.
int lasm_compile(char* err_msg)
{
    LasmLabel labels[64];
    int label_cnt = 0;
    LasmFixup fixups[128];
    int fixup_cnt = 0;

    lasm_code_len = 0;

    // Prolog funkcji maszynowej: zachowujemy rejestry callee-saved (EBX, ESI, EDI) dla bezpieczeństwa kernela!
    emit_u8(0x53); // PUSH EBX
    emit_u8(0x56); // PUSH ESI
    emit_u8(0x57); // PUSH EDI

    for (int line_idx = 0; line_idx != 100; line_idx++)
    {
        const char* line = lasm_src[line_idx];
        char tokens[8][28];
        int tok_cnt = 0;
        int pos = 0;

        // Tokenizer: rozbija linię na mnemonik i argumenty (ignoruje komentarze po ';')
        while (line[pos] != '\0' && tok_cnt < 8)
        {
            while (line[pos] == ' ' || line[pos] == '\t' || line[pos] == ',') pos++;
            if (line[pos] == '\0' || line[pos] == ';') break;

            int tlen = 0;
            if (line[pos] == '\'')
            {
                tokens[tok_cnt][tlen++] = line[pos++];
                if (line[pos] != '\0') tokens[tok_cnt][tlen++] = line[pos++];
                if (line[pos] == '\'') tokens[tok_cnt][tlen++] = line[pos++];
            }
            else
            {
                while (line[pos] != '\0' && line[pos] != ' ' && line[pos] != '\t' &&
                       line[pos] != ',' && line[pos] != ';')
                {
                    if (tlen < 26) tokens[tok_cnt][tlen++] = line[pos];
                    pos++;
                }
            }
            tokens[tok_cnt][tlen] = '\0';
            tok_cnt++;
        }

        if (tok_cnt == 0) continue; // Pusta linia lub komentarz

        // Zamiana pierwszego tokenu (mnemonika) na wielkie litery (chyba że to etykieta)
        int first_len = 0;
        while (tokens[0][first_len] != '\0') first_len++;

        // 1. ETYKIETA (np. "petla:")
        if (first_len > 1 && tokens[0][first_len - 1] == ':')
        {
            if (label_cnt < 64)
            {
                for (int i = 0; i < first_len - 1 && i < 23; i++)
                    labels[label_cnt].name[i] = tokens[0][i];
                labels[label_cnt].name[first_len - 1] = '\0';
                labels[label_cnt].offset = lasm_code_len;
                label_cnt++;
            }
            continue;
        }

        char op[28];
        for (int i = 0; i <= first_len; i++)
        {
            char c = tokens[0][i];
            op[i] = (c >= 'a' && c <= 'z') ? (c - 'a' + 'A') : c;
        }

        // 2. INSTRUKCJE PROCESORA X86
        if (string_equals(op, "NOP"))
        {
            emit_u8(0x90);
        }
        else if (string_equals(op, "RET"))
        {
            // Epilog funkcji: przywracamy rejestry i wracamy do C (RET = 0xC3)
            emit_u8(0x5F); // POP EDI
            emit_u8(0x5E); // POP ESI
            emit_u8(0x5B); // POP EBX
            emit_u8(0xC3); // RET
        }
        else if (string_equals(op, "MOV") && tok_cnt == 3)
        {
            int dst = lasm_parse_reg(tokens[1]);
            int src = lasm_parse_reg(tokens[2]);
            int ok = 0;
            int imm = lasm_parse_imm(tokens[2], &ok);

            if (dst != -1 && src != -1)
            {
                emit_u8(0x89); // MOV r/m32, r32
                emit_u8(0xC0 | (src << 3) | dst);
            }
            else if (dst != -1 && ok)
            {
                emit_u8(0xB8 + dst); // MOV r32, imm32
                emit_u32((unsigned int)imm);
            }
            else { const char* e = "Blad skladni w MOV"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
        }
        else if (string_equals(op, "ADD") && tok_cnt == 3)
        {
            int dst = lasm_parse_reg(tokens[1]);
            int src = lasm_parse_reg(tokens[2]);
            int ok = 0;
            int imm = lasm_parse_imm(tokens[2], &ok);

            if (dst != -1 && src != -1)
            {
                emit_u8(0x01); // ADD r/m32, r32
                emit_u8(0xC0 | (src << 3) | dst);
            }
            else if (dst != -1 && ok)
            {
                emit_u8(0x81); // ADD r/m32, imm32
                emit_u8(0xC0 | dst);
                emit_u32((unsigned int)imm);
            }
            else { const char* e = "Blad skladni w ADD"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
        }
        else if (string_equals(op, "SUB") && tok_cnt == 3)
        {
            int dst = lasm_parse_reg(tokens[1]);
            int src = lasm_parse_reg(tokens[2]);
            int ok = 0;
            int imm = lasm_parse_imm(tokens[2], &ok);

            if (dst != -1 && src != -1)
            {
                emit_u8(0x29); // SUB r/m32, r32
                emit_u8(0xC0 | (src << 3) | dst);
            }
            else if (dst != -1 && ok)
            {
                emit_u8(0x81); // SUB r/m32, imm32
                emit_u8(0xE8 | dst);
                emit_u32((unsigned int)imm);
            }
            else { const char* e = "Blad skladni w SUB"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
        }
        else if (string_equals(op, "INC") && tok_cnt == 2)
        {
            int reg = lasm_parse_reg(tokens[1]);
            if (reg == -1) { const char* e = "Oczekiwano rejestru w INC"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
            emit_u8(0x40 + reg); // INC r32
        }
else if (string_equals(op, "DEC") && tok_cnt == 2)
{
int reg = lasm_parse_reg(tokens[1]);
if (reg == -1) { const char* e = "Oczekiwano rejestru w DEC"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
emit_u8(0x48 + reg); // DEC r32
}
else if (string_equals(op, "CMP") && tok_cnt == 3)
{
int dst = lasm_parse_reg(tokens[1]);
int src = lasm_parse_reg(tokens[2]);
int ok = 0;
int imm = lasm_parse_imm(tokens[2], &ok);
if (dst != -1 && src != -1)
{
emit_u8(0x39); // CMP r/m32, r32
emit_u8(0xC0 | (src << 3) | dst);
}
else if (dst != -1 && ok)
{
emit_u8(0x81); // CMP r/m32, imm32
emit_u8(0xF8 | dst);
emit_u32((unsigned int)imm);
}
else { const char* e = "Blad skladni w CMP"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
}
// 3. SKOKI WARUNKOWE I BEZWARUNKOWE (JMP, JE, JNE, JL, JG)
else if ((string_equals(op, "JMP") || string_equals(op, "JE") || string_equals(op, "JNE") ||
string_equals(op, "JL")  || string_equals(op, "JG")) && tok_cnt == 2)
{
if (string_equals(op, "JMP")) { emit_u8(0xE9); }
else if (string_equals(op, "JE"))  { emit_u8(0x0F); emit_u8(0x84); }
else if (string_equals(op, "JNE")) { emit_u8(0x0F); emit_u8(0x85); }
else if (string_equals(op, "JL"))  { emit_u8(0x0F); emit_u8(0x8C); }
else if (string_equals(op, "JG"))  { emit_u8(0x0F); emit_u8(0x8F); }
if (fixup_cnt < 128)
{
fixups[fixup_cnt].patch_offset = lasm_code_len;
for (int i = 0; i < 24; i++) fixups[fixup_cnt].target[i] = tokens[1][i];
fixup_cnt++;
}
emit_u32(0); // Miejsce na rel32 uzupełniane w 2. przebiegu
}
// 4. FUNKCJE SYSTEMOWE LOTOS OS (cdecl: argumenty wrzucamy na stos od prawej do lewej!)
#include "lasm_ext.h"
else if (string_equals(op, "PIXEL") && tok_cnt == 4)
{
// put_pixel(x, y, color)
if (!emit_push_arg(tokens[3]) || !emit_push_arg(tokens[2]) || !emit_push_arg(tokens[1]))
{ const char* e = "Zly argument w PIXEL"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
emit_call_func((void*)put_pixel);
emit_u8(0x83); emit_u8(0xC4); emit_u8(12); // ADD ESP, 12 (czyszczenie stosu po 3 arg)
}
else if (string_equals(op, "CHAR") && tok_cnt == 6)
{
// drawchar(x, y, c, fg, bg)
if (!emit_push_arg(tokens[5]) || !emit_push_arg(tokens[4]) || !emit_push_arg(tokens[3]) ||
!emit_push_arg(tokens[2]) || !emit_push_arg(tokens[1]))
{ const char* e = "Zly argument w CHAR"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
emit_call_func((void*)drawchar);
emit_u8(0x83); emit_u8(0xC4); emit_u8(20); // ADD ESP, 20 (czyszczenie stosu po 5 arg)
}
else if (string_equals(op, "RECT") && tok_cnt == 5)
{
// draw_full_square(x, y, size, color)
if (!emit_push_arg(tokens[4]) || !emit_push_arg(tokens[3]) ||
!emit_push_arg(tokens[2]) || !emit_push_arg(tokens[1]))
{ const char* e = "Zly argument w RECT"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
emit_call_func((void*)draw_full_square);
emit_u8(0x83); emit_u8(0xC4); emit_u8(16); // ADD ESP, 16
}
else if (string_equals(op, "CLEAR") && tok_cnt == 1)
{
emit_call_func((void*)clear_console_buffers);
}
else if (string_equals(op, "RAND") && tok_cnt == 4)
{
// RAND R0, min, max -> wynik z EAX trafia do wybranego rejestru!
int dst = lasm_parse_reg(tokens[1]);
if (dst == -1 || !emit_push_arg(tokens[3]) || !emit_push_arg(tokens[2]))
{ const char* e = "Zly argument w RAND"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
emit_call_func((void*)rand_range);
emit_u8(0x83); emit_u8(0xC4); emit_u8(8); // ADD ESP, 8
if (dst != 0) // Jeśli docelowy rejestr to nie EAX (R0), kopiujemy EAX -> dst
{
emit_u8(0x89);
emit_u8(0xC0 | dst);
}
}
else if (string_equals(op, "BEEP") && tok_cnt == 2)
{
if (!emit_push_arg(tokens[1]))
{ const char* e = "Zly argument w BEEP"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
emit_call_func((void*)beep);
emit_u8(0x83); emit_u8(0xC4); emit_u8(4); // ADD ESP, 4
}
else if (string_equals(op, "DELAY") && tok_cnt == 2)
{
if (!emit_push_arg(tokens[1]))
{ const char* e = "Zly argument w DELAY"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
emit_call_func((void*)lasm_kernel_delay);
emit_u8(0x83); emit_u8(0xC4); emit_u8(4); // ADD ESP, 4
}
else
{
const char* e = "Nieznana instrukcja LASM";
for (int i = 0; e[i]; i++) err_msg[i] = e[i];
return line_idx + 1;
}
}
// Domyślny bezpieczny epilog na końcu programu (gdyby użytkownik zapomniał dopisać RET)
emit_u8(0x5F); // POP EDI
emit_u8(0x5E); // POP ESI
emit_u8(0x5B); // POP EBX
emit_u8(0xC3); // RET
// 2. PRZEBIEG KOMPILATORA: Uzupełnianie adresów skoków (rel32)
for (int f = 0; f < fixup_cnt; f++)
{
int found = -1;
for (int l = 0; l < label_cnt; l++)
{
if (string_equals(fixups[f].target, labels[l].name))
{
found = labels[l].offset;
break;
}
}
if (found == -1)
{
const char* e = "Nieznana etykieta skoku";
for (int i = 0; e[i]; i++) err_msg[i] = e[i];
return 1;
}
int p = fixups[f].patch_offset;
int rel = found - (p + 4);
lasm_code_mem[p]     = (unsigned char)(rel & 0xFF);
lasm_code_mem[p + 1] = (unsigned char)((rel >> 8) & 0xFF);
lasm_code_mem[p + 2] = (unsigned char)((rel >> 16) & 0xFF);
lasm_code_mem[p + 3] = (unsigned char)((rel >> 24) & 0xFF);
}
return 0; // Sukces!
}
// Uruchamia skompilowany kod maszynowy x86 z domyślną pętlą i wyjściem pod ESC!
static void lasm_execute_machine_code(void)
{
clear_console_buffers();
scnconsole();
// Rzutujemy tablicę bajtów maszynowych bezpośrednio na wskaźnik do funkcji C!
typedef void (*lasm_fn_t)(void);
lasm_fn_t machine_func = (lasm_fn_t)lasm_code_mem;

while (1)
{
// Sprawdzamy ESC przed i po klatce
char k = sh_get_char();
if (k == 27) break; // ESC -> powrót do edytora / terminala!
// SKOK PROCESORA BEZPOŚREDNIO DO WYGENEROWANEGO KODU MASZYNOWEGO!
machine_func();
// Odświeżenie bufora znakowego na ekranie
scnconsole();
k = sh_get_char();
if (k == 27) break;
}
}
// Główny ekran edytora i kompilatora LASM (dostępny wyłącznie w nowej konsoli!)

#include "wolf3d.h"
void lasm_ide(void)
{
if (!lasm_src_ready)
lasm_load_demo();
int cur_r = 0, cur_c = 0;
int scroll_r = 0;
char status_bar[100] = "Gotowy. Nacisnij [TAB] aby skompilowac do kodu maszynowego x86 i uruchomic!";
unsigned int status_bg = 0x00004400;
while (1)
{
if (cur_r < scroll_r) scroll_r = cur_r;
if (cur_r >= scroll_r + 88) scroll_r = cur_r - 87;
// Górna belka IDE
const char* top = " LASM STUDIO | [TAB] Uruchom | [F2] Zapisz | [F3] Otworz | [ESC] Wyjdz ";
int tlen = 0; while (top[tlen] != '\0') tlen++;
for (int x = 0; x != 128; x++)
{
char tc = (x >= 1 && x <= tlen) ? top[x - 1] : ' ';
sh_draw_glyph(x, 0, tc, 0x00FFFFFF, 0x00440077);
}
// Edytor kodu po lewej (kolumny 0..84) + podgląd bajtów maszynowych x86 po prawej (85..127)!
for (int vr = 0; vr != 94; vr++)
{
int r = scroll_r + vr;
int sy = 1 + vr;
for (int x = 0; x != 85; x++)
sh_draw_glyph(x, sy, ' ', 0x00FFFFFF, 0x000C0C14);
for (int x = 85; x != 128; x++)
sh_draw_glyph(x, sy, ' ', 0x0000FFFF, 0x00101420);
sh_draw_glyph(85, sy, '|', 0x00555588, 0x00101420);
if (r < 100)
{
sh_draw_glyph(1, sy, '0' + ((r + 1) / 10), 0x00777777, 0x000C0C14);
sh_draw_glyph(2, sy, '0' + ((r + 1) % 10), 0x00777777, 0x000C0C14);
sh_draw_glyph(3, sy, '|', 0x00444444, 0x000C0C14);
for (int c = 0; c != 78; c++)
{
char ch = lasm_src[r][c];
if (ch == '\0') break;
unsigned int fg = (lasm_src[r][0] == ';') ? 0x0066AA66 : 0x00FFFF88;
sh_draw_glyph(5 + c, sy, ch, fg, 0x000C0C14);
}
}
}
// Prawy panel: Podgląd wygenerowanego kodu maszynowego x86 (Hex Dump!) + ściąga składni
const char* r_hdr = " KOD MASZYNOWY X86 (HEX) + SKLADNIA:";
for (int i = 0; r_hdr[i]; i++) sh_draw_glyph(87 + i, 1, r_hdr[i], 0x00FFFF00, 0x00101420);
const char* hex_chars = "0123456789ABCDEF";
for (int b = 0; b < lasm_code_len && b < 120; b++)
{
int bx = 87 + (b % 12) * 3;
int by = 3 + (b / 12);
unsigned char byte = lasm_code_mem[b];
sh_draw_glyph(bx,     by, hex_chars[(byte >> 4) & 0xF], 0x0000FF00, 0x00101420);
sh_draw_glyph(bx + 1, by, hex_chars[byte & 0xF],        0x0000FF00, 0x00101420);
}
const char* help_lines[] = {
"--- REJESTRY ---",
"R0..R5 (EAX..EDI)",
"--- ROZKAZY X86 ---",
"MOV R0, 10 / R1",
"ADD / SUB / INC / DEC",
"CMP R0, 50",
"et:  JMP/JE/JNE/JL/JG",
"RET (koniec klatki)",
"--- LOTOS OS API ---",
"PIXEL x, y, col",
"CHAR x, y, c, fg, bg",
"RECT x, y, sz, col",
"CLEAR",
"RAND R0, min, max",
"BEEP freq | DELAY n"
};
for (int h = 0; h < 15; h++)
{
for (int i = 0; help_lines[h][i]; i++)
sh_draw_glyph(87 + i, 16 + h * 2, help_lines[h][i], 0x00CCCCCC, 0x00101420);
}
// Kursor w edytorze LASM
int scr_cx = 5 + cur_c;
int scr_cy = 1 + (cur_r - scroll_r);
char under = (lasm_src[cur_r][cur_c] != '\0') ? lasm_src[cur_r][cur_c] : ' ';
if (scr_cx < 84 && scr_cy <= 94)
sh_draw_glyph(scr_cx, scr_cy, under, 0x00000000, 0x0000FF00);
// Dolny pasek statusu kompilatora
int slen = 0; while (status_bar[slen] != '\0') slen++;
for (int x = 0; x != 128; x++)
{
char sc = (x >= 1 && x <= slen) ? status_bar[x - 1] : ' ';
sh_draw_glyph(x, 95, sc, 0x00FFFFFF, status_bg);
}
char k = 0;
while ((k = sh_get_char()) == 0);
if (k == SH_KEY_F1) { lasm_help_screen(); continue; }
else if (k == SH_KEY_F2)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    static char asm_fn[16] = "PROG.ASM";
    if (fs_file_dialog(1, "ZAPISZ KOD ASM (FAT32)", asm_fn))
    {
        static unsigned char abuf[4096];
        unsigned int apos = 0;
        for (int r = 0; r < 64 && apos < 4000; r++)
        {
            int l = 0; while (lasm_src[r][l] != '\0') l++;
            if (l > 0 || r < 20)
            {
                for (int j = 0; j < l && apos < 4000; j++) abuf[apos++] = (unsigned char)lasm_src[r][j];
                abuf[apos++] = '\n';
            }
        }
        fat32_write_file(&global_vol, asm_fn, abuf, apos);
    }
    continue;
}
else if (k == SH_KEY_F3)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    static char asm_fn[16] = "";
    if (fs_file_dialog(0, "OTWORZ KOD ASM (FAT32)", asm_fn))
    {
        static unsigned char abuf[4096];
        unsigned int rsz = 0;
        if (fat32_read_file(&global_vol, asm_fn, abuf, 4095, &rsz))
        {
            for (int r = 0; r < 64; r++) for (int j = 0; j < 80; j++) lasm_src[r][j] = '\0';
            int rr = 0, cc = 0;
            for (unsigned int i = 0; i < rsz && rr < 63; i++)
            {
                if (abuf[i] == '\n') { rr++; cc = 0; }
                else if (abuf[i] >= 32 && cc < 77) lasm_src[rr][cc++] = (char)abuf[i];
            }
            cur_r = 0; cur_c = 0;
        }
    }
    continue;
}
else if (k == 27) // ESC -> wyjście do nowego terminala
{
sh_render_screen(1);
return;
}
else if (k == '\t') // TAB -> KOMPILACJA DO KODU MASZYNOWEGO X86 I URUCHOMIENIE!
{
char err_txt[64] = {0};
int err_line = lasm_compile(err_txt);
if (err_line == 0)
{
lasm_execute_machine_code();
const char* ok_msg = "Zakonczono program (ESC). Wygenerowano bajtow maszynowych x86: ";
int p = 0;
while (ok_msg[p]) { status_bar[p] = ok_msg[p]; p++; }
status_bar[p++] = '0' + ((lasm_code_len / 100) % 10);
status_bar[p++] = '0' + ((lasm_code_len / 10) % 10);
status_bar[p++] = '0' + (lasm_code_len % 10);
status_bar[p] = '\0';
status_bg = 0x00004400;
}
else
{
const char* prefix = "BLAD KOMPILACJI W LINII ";
int p = 0;
while (prefix[p]) { status_bar[p] = prefix[p]; p++; }
status_bar[p++] = '0' + ((err_line / 10) % 10);
status_bar[p++] = '0' + (err_line % 10);
status_bar[p++] = ':'; status_bar[p++] = ' ';
for (int i = 0; err_txt[i] && p < 95; i++) status_bar[p++] = err_txt[i];
status_bar[p] = '\0';
status_bg = 0x00AA0000;
}
}
else if (k == SH_KEY_UP && cur_r > 0)
{
cur_r--;
int len = 0; while (lasm_src[cur_r][len] != '\0') len++;
if (cur_c > len) cur_c = len;
}
else if (k == SH_KEY_DOWN && cur_r < 99)
{
cur_r++;
int len = 0; while (lasm_src[cur_r][len] != '\0') len++;
if (cur_c > len) cur_c = len;
}
else if (k == SH_KEY_LEFT && cur_c > 0) cur_c--;
else if (k == SH_KEY_RIGHT && cur_c < 76)
{
if (lasm_src[cur_r][cur_c] != '\0') cur_c++;
}
else if (k == '\b')
{
if (cur_c > 0)
{
for (int i = cur_c - 1; i != 78; i++) lasm_src[cur_r][i] = lasm_src[cur_r][i + 1];
cur_c--;
}
else if (cur_r > 0)
{
int prev_len = 0;
while (lasm_src[cur_r - 1][prev_len] != '\0') prev_len++;
for (int i = 0; lasm_src[cur_r][i] != '\0' && prev_len + i < 77; i++)
{
lasm_src[cur_r - 1][prev_len + i] = lasm_src[cur_r][i];
lasm_src[cur_r - 1][prev_len + i + 1] = '\0';
}
for (int r = cur_r; r != 99; r++)
for (int c = 0; c != 80; c++)
lasm_src[r][c] = lasm_src[r + 1][c];
cur_r--;
cur_c = prev_len;
}
}
else if (k == '\n')
{
if (cur_r < 99)
{
for (int r = 99; r > cur_r + 1; r--)
for (int c = 0; c != 80; c++)
lasm_src[r][c] = lasm_src[r - 1][c];
int j = 0;
for (int i = cur_c; lasm_src[cur_r][i] != '\0'; i++)
{
lasm_src[cur_r + 1][j++] = lasm_src[cur_r][i];
lasm_src[cur_r][i] = '\0';
}
lasm_src[cur_r + 1][j] = '\0';
cur_r++;
cur_c = 0;
}
}
else if (k >= 32 && k <= 126)
{
int len = 0;
while (lasm_src[cur_r][len] != '\0') len++;
if (len < 76)
{
for (int i = len; i >= cur_c; i--) lasm_src[cur_r][i + 1] = lasm_src[cur_r][i];
lasm_src[cur_r][cur_c] = k;
cur_c++;
}
}
}
}
void lotos_shell(void)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
int hist_browse = -1;
sh_cmd_len = 0;
sh_cmd_buf[0] = '\0';
sh_clear();
sh_print_color("Witaj w nowej konsoli LOTOS OS v2.0 (Nowy Font + Nowe Bufory)!", 0x0000FFFF);
sh_putc('\n', sh_fg_color, sh_bg_color);
sh_println("Wpisz 'help' (komendy), 'color' (kolory tekstu/tla), 'notepad' lub 'games'.");
sh_putc('\n', sh_fg_color, sh_bg_color);
sh_print_prompt();
sh_render_screen(1);
int cursor_blink = 0;
while (1)
{
cursor_blink = (cursor_blink + 1) % 40000;
if (cursor_blink == 0)
{
sh_buf_char[sh_cur_x][sh_cur_y] = '_';
sh_buf_fg[sh_cur_x][sh_cur_y]   = 0x00000000;
sh_buf_bg[sh_cur_x][sh_cur_y]   = sh_fg_color;
sh_render_screen(0);
}
else if (cursor_blink == 20000)
{
sh_buf_char[sh_cur_x][sh_cur_y] = ' ';
sh_buf_fg[sh_cur_x][sh_cur_y]   = sh_fg_color;
sh_buf_bg[sh_cur_x][sh_cur_y]   = sh_bg_color;
sh_render_screen(0);
}
char c = sh_get_char();
if (c == 0) continue;
sh_buf_char[sh_cur_x][sh_cur_y] = ' ';
sh_buf_fg[sh_cur_x][sh_cur_y]   = sh_fg_color;
sh_buf_bg[sh_cur_x][sh_cur_y]   = sh_bg_color;
if (c == '\b')
{
if (sh_cmd_len > 0)
{
sh_cmd_len--;
sh_cmd_buf[sh_cmd_len] = '\0';
sh_putc('\b', sh_fg_color, sh_bg_color);
}
}
else if (c == '\t' && sh_cmd_len > 0)
{
for (unsigned int i = 0; i != SH_CMD_COUNT; i++)
{
int match = 1;
for (int j = 0; j != sh_cmd_len; j++)
{
if (sh_commands[i].name[j] != sh_cmd_buf[j]) { match = 0; break; }
}
if (match)
{
while (sh_cmd_len > 0)
{
sh_cmd_len--;
sh_putc('\b', sh_fg_color, sh_bg_color);
}
for (int j = 0; sh_commands[i].name[j] != '\0'; j++)
{
sh_cmd_buf[sh_cmd_len++] = sh_commands[i].name[j];
sh_putc(sh_commands[i].name[j], sh_fg_color, sh_bg_color);
}
sh_cmd_buf[sh_cmd_len] = '\0';
break;
}
}
}
else if (c == SH_KEY_UP && sh_hist_count > 0)
{
if (hist_browse + 1 < sh_hist_count) hist_browse++;
int idx = sh_hist_count - 1 - hist_browse;
while (sh_cmd_len > 0)
{
sh_cmd_len--;
sh_putc('\b', sh_fg_color, sh_bg_color);
}
for (int j = 0; sh_hist_buf[idx][j] != '\0'; j++)
{
sh_cmd_buf[sh_cmd_len++] = sh_hist_buf[idx][j];
sh_putc(sh_hist_buf[idx][j], sh_fg_color, sh_bg_color);
}
sh_cmd_buf[sh_cmd_len] = '\0';
}
else if (c == SH_KEY_DOWN && hist_browse >= 0)
{
hist_browse--;
while (sh_cmd_len > 0)
{
sh_cmd_len--;
sh_putc('\b', sh_fg_color, sh_bg_color);
}
if (hist_browse >= 0)
{
int idx = sh_hist_count - 1 - hist_browse;
for (int j = 0; sh_hist_buf[idx][j] != '\0'; j++)
{
sh_cmd_buf[sh_cmd_len++] = sh_hist_buf[idx][j];
sh_putc(sh_hist_buf[idx][j], sh_fg_color, sh_bg_color);
}
}
sh_cmd_buf[sh_cmd_len] = '\0';
}
else if (c == '\n')
{
sh_cmd_buf[sh_cmd_len] = '\0';
sh_putc('\n', sh_fg_color, sh_bg_color);
if (sh_cmd_len > 0)
{
if (sh_hist_count < SH_HIST_MAX)
{
for (int j = 0; j <= sh_cmd_len; j++)
sh_hist_buf[sh_hist_count][j] = sh_cmd_buf[j];
sh_hist_count++;
}
else
{
for (int h = 0; h != SH_HIST_MAX - 1; h++)
for (int j = 0; j != SH_CMD_MAX; j++)
sh_hist_buf[h][j] = sh_hist_buf[h + 1][j];
for (int j = 0; j <= sh_cmd_len; j++)
sh_hist_buf[SH_HIST_MAX - 1][j] = sh_cmd_buf[j];
}
hist_browse = -1;
if (sh_cmd_buf[0] == 'e' && sh_cmd_buf[1] == 'c' &&
sh_cmd_buf[2] == 'h' && sh_cmd_buf[3] == 'o' && sh_cmd_buf[4] == ' ')
{
sh_println(sh_cmd_buf + 5);
}
else if (sh_cmd_buf[0]=='s' && sh_cmd_buf[1]=='e' && sh_cmd_buf[2]=='t' && sh_cmd_buf[3]=='i' && sh_cmd_buf[4]=='p' && sh_cmd_buf[5]==' ') { cmd_setip(sh_cmd_buf + 6); }
else if (sh_cmd_buf[0]=='c' && sh_cmd_buf[1]=='p' && sh_cmd_buf[2]=='l' && sh_cmd_buf[3]=='a' && sh_cmd_buf[4]=='n' && (sh_cmd_buf[5]==' ' || sh_cmd_buf[5]==0)) { cmd_cplan(sh_cmd_buf + 5); }
else if (string_equals(sh_cmd_buf, "ipconfig")) { cmd_ipconfig(); }
else if (string_equals(sh_cmd_buf, "dhcp")) { cmd_dhcp(); }
else if (sh_cmd_buf[0]=='p' && sh_cmd_buf[1]=='i' && sh_cmd_buf[2]=='n' && sh_cmd_buf[3]=='g' && sh_cmd_buf[4]==' ') { cmd_ping(sh_cmd_buf + 5); }
else if (string_equals(sh_cmd_buf, "lan") || string_equals(sh_cmd_buf, "netinfo"))
{
    cmd_lan_info();
}
else if (sh_cmd_buf[0] == 'l' && sh_cmd_buf[1] == 'a' && sh_cmd_buf[2] == 'n' && sh_cmd_buf[3] == 's' && sh_cmd_buf[4] == 'e' && sh_cmd_buf[5] == 'n' && sh_cmd_buf[6] == 'd' && sh_cmd_buf[7] == ' ')
{
    cmd_lan_send(sh_cmd_buf + 8);
}
else if (string_equals(sh_cmd_buf, "lanrecv"))
{
    cmd_lan_recv();
}
else if (sh_cmd_buf[0] == 'l' && sh_cmd_buf[1] == 'a' && sh_cmd_buf[2] == 'n' && sh_cmd_buf[3] == 'f' && sh_cmd_buf[4] == 'i' && sh_cmd_buf[5] == 'l' && sh_cmd_buf[6] == 'e' && sh_cmd_buf[7] == ' ')
{
    cmd_lan_send_file(sh_cmd_buf + 8);
}
else if (string_equals(sh_cmd_buf, "scusb"))
{
    cmd_scusb();
}
else if (string_equals(sh_cmd_buf, "dirusb") || string_equals(sh_cmd_buf, "lsusb"))
{
    ext_cmd_dir(&usb_vol, 'U');
}
else if (sh_cmd_buf[0] == 'c' && sh_cmd_buf[1] == 'd' && sh_cmd_buf[2] == 'u' && sh_cmd_buf[3] == 's' && sh_cmd_buf[4] == 'b' && (sh_cmd_buf[5] == ' ' || sh_cmd_buf[5] == '\0'))
{
    ext_cmd_cd(&usb_vol, 'U', sh_cmd_buf[5] == ' ' ? sh_cmd_buf + 6 : "\\");
}
else if (sh_cmd_buf[0] == 'm' && sh_cmd_buf[1] == 'k' && sh_cmd_buf[2] == 'd' && sh_cmd_buf[3] == 'i' && sh_cmd_buf[4] == 'r' && sh_cmd_buf[5] == 'u' && sh_cmd_buf[6] == 's' && sh_cmd_buf[7] == 'b' && sh_cmd_buf[8] == ' ')
{
    ext_cmd_mkdir(&usb_vol, 'U', sh_cmd_buf + 9);
}
else if (sh_cmd_buf[0] == 'm' && sh_cmd_buf[1] == 'k' && sh_cmd_buf[2] == 'd' && sh_cmd_buf[3] == 'u' && sh_cmd_buf[4] == 's' && sh_cmd_buf[5] == 'b' && sh_cmd_buf[6] == ' ')
{
    ext_cmd_mkdir(&usb_vol, 'U', sh_cmd_buf + 7);
}
else if (sh_cmd_buf[0] == 'r' && sh_cmd_buf[1] == 'm' && sh_cmd_buf[2] == 'u' && sh_cmd_buf[3] == 's' && sh_cmd_buf[4] == 'b' && sh_cmd_buf[5] == ' ')
{
    ext_cmd_rm(&usb_vol, sh_cmd_buf + 6);
}
else if (sh_cmd_buf[0] == 'c' && sh_cmd_buf[1] == 'p' && sh_cmd_buf[2] == 'u' && sh_cmd_buf[3] == 's' && sh_cmd_buf[4] == 'b' && sh_cmd_buf[5] == ' ')
{
    cmd_cpusb_to_hdd(sh_cmd_buf + 6);
}
else if (string_equals(sh_cmd_buf, "scfdd"))
{
    cmd_scfdd();
}
else if (string_equals(sh_cmd_buf, "dirfdd") || string_equals(sh_cmd_buf, "lsfdd"))
{
    ext_cmd_dir(&fdd_vol, 'A');
}
else if (sh_cmd_buf[0] == 'c' && sh_cmd_buf[1] == 'd' && sh_cmd_buf[2] == 'f' && sh_cmd_buf[3] == 'd' && sh_cmd_buf[4] == 'd' && (sh_cmd_buf[5] == ' ' || sh_cmd_buf[5] == '\0'))
{
    ext_cmd_cd(&fdd_vol, 'A', sh_cmd_buf[5] == ' ' ? sh_cmd_buf + 6 : "\\");
}
else if (sh_cmd_buf[0] == 'm' && sh_cmd_buf[1] == 'k' && sh_cmd_buf[2] == 'd' && sh_cmd_buf[3] == 'i' && sh_cmd_buf[4] == 'r' && sh_cmd_buf[5] == 'f' && sh_cmd_buf[6] == 'd' && sh_cmd_buf[7] == 'd' && sh_cmd_buf[8] == ' ')
{
    ext_cmd_mkdir(&fdd_vol, 'A', sh_cmd_buf + 9);
}
else if (sh_cmd_buf[0] == 'm' && sh_cmd_buf[1] == 'k' && sh_cmd_buf[2] == 'd' && sh_cmd_buf[3] == 'f' && sh_cmd_buf[4] == 'd' && sh_cmd_buf[5] == 'd' && sh_cmd_buf[6] == ' ')
{
    ext_cmd_mkdir(&fdd_vol, 'A', sh_cmd_buf + 7);
}
else if (sh_cmd_buf[0] == 'r' && sh_cmd_buf[1] == 'm' && sh_cmd_buf[2] == 'f' && sh_cmd_buf[3] == 'd' && sh_cmd_buf[4] == 'd' && sh_cmd_buf[5] == ' ')
{
    ext_cmd_rm(&fdd_vol, sh_cmd_buf + 6);
}
else if (sh_cmd_buf[0] == 'c' && sh_cmd_buf[1] == 'p' && sh_cmd_buf[2] == 'f' && sh_cmd_buf[3] == 'd' && sh_cmd_buf[4] == 'd' && sh_cmd_buf[5] == ' ')
{
    cmd_cpfdd_to_hdd(sh_cmd_buf + 6);
}
else if (sh_cmd_buf[0] == 'c' && sh_cmd_buf[1] == 'p' && sh_cmd_buf[2] == ' ')
{
    cmd_cp_advanced(sh_cmd_buf + 3);
}
else if (sh_cmd_buf[0] == 'm' && sh_cmd_buf[1] == 'k' && sh_cmd_buf[2] == 'd' && sh_cmd_buf[3] == 'i' && sh_cmd_buf[4] == 'r' && sh_cmd_buf[5] == 'u' && sh_cmd_buf[6] == 's' && sh_cmd_buf[7] == 'b' && sh_cmd_buf[8] == ' ')
{
    ext_cmd_mkdir(&usb_vol, 'U', sh_cmd_buf + 9);
}
else if (sh_cmd_buf[0] == 'm' && sh_cmd_buf[1] == 'k' && sh_cmd_buf[2] == 'd' && sh_cmd_buf[3] == 'u' && sh_cmd_buf[4] == 's' && sh_cmd_buf[5] == 'b' && sh_cmd_buf[6] == ' ')
{
    ext_cmd_mkdir(&usb_vol, 'U', sh_cmd_buf + 7);
}
else if (sh_cmd_buf[0] == 'c' && sh_cmd_buf[1] == 'd' && sh_cmd_buf[2] == 'u' && sh_cmd_buf[3] == 's' && sh_cmd_buf[4] == 'b' && (sh_cmd_buf[5] == ' ' || sh_cmd_buf[5] == '\0'))
{
    ext_cmd_cd(&usb_vol, 'U', sh_cmd_buf[5] == ' ' ? sh_cmd_buf + 6 : "\\");
}
else if (sh_cmd_buf[0] == 'r' && sh_cmd_buf[1] == 'm' && sh_cmd_buf[2] == 'u' && sh_cmd_buf[3] == 's' && sh_cmd_buf[4] == 'b' && sh_cmd_buf[5] == ' ')
{
    ext_cmd_rm(&usb_vol, sh_cmd_buf + 6);
}
else if (sh_cmd_buf[0] == 'c' && sh_cmd_buf[1] == 'p' && sh_cmd_buf[2] == 'u' && sh_cmd_buf[3] == 's' && sh_cmd_buf[4] == 'b' && sh_cmd_buf[5] == ' ')
{
    cmd_cpusb_to_hdd(sh_cmd_buf + 6);
}
else if (sh_cmd_buf[0] == 'c' && sh_cmd_buf[1] == 'p' && sh_cmd_buf[2] == ' ')
{
    cmd_cp_advanced(sh_cmd_buf + 3);
}
else if (sh_cmd_buf[0] == 'm' && sh_cmd_buf[1] == 'k' && sh_cmd_buf[2] == 'd' && sh_cmd_buf[3] == 'i' && sh_cmd_buf[4] == 'r' && sh_cmd_buf[5] == ' ')
{
    const char* arg = sh_cmd_buf + 6; while (*arg == ' ') arg++;
    if (fat32_mkdir(&global_vol, arg)) sh_println("Utworzono katalog.");
    else sh_println("Blad tworzenia katalogu.");
}
else if (sh_cmd_buf[0] == 'c' && sh_cmd_buf[1] == 'd' && (sh_cmd_buf[2] == ' ' || sh_cmd_buf[2] == '\0'))
{
    const char* arg = (sh_cmd_buf[2] == ' ') ? (sh_cmd_buf + 3) : "\\";
    while (*arg == ' ') arg++;
    if (*arg == '\0') arg = "\\";
    if (fat32_cd(&global_vol, arg)) { sh_print("Sciezka: "); sh_println(global_vol.current_path); }
    else sh_println("Nie znaleziono katalogu.");
}
else if (string_equals(sh_cmd_buf, "ls") || string_equals(sh_cmd_buf, "dir"))
{
    if (!global_vol.mounted) sh_println("Brak zamontowanego dysku.");
    else
    {
        char names[32][16]; unsigned int sizes[32]; unsigned char is_dir[32];
        int cnt = fs_list_current_dir(&global_vol, names, sizes, is_dir);
        if (cnt == 0) sh_println("  (pusty katalog)");
        for (int f = 0; f < cnt; f++) { sh_print(is_dir[f] ? "  <DIR> " : "        "); sh_println(names[f]); }
    }
}
else if ((sh_cmd_buf[0] == 'r' && sh_cmd_buf[1] == 'm' && sh_cmd_buf[2] == ' ') || (sh_cmd_buf[0] == 'd' && sh_cmd_buf[1] == 'e' && sh_cmd_buf[2] == 'l' && sh_cmd_buf[3] == ' '))
{
    const char* arg = (sh_cmd_buf[0] == 'r') ? (sh_cmd_buf + 3) : (sh_cmd_buf + 4);
    while (*arg == ' ') arg++;
    if (fat32_write_file(&global_vol, arg, (const unsigned char*)"", 0)) sh_println("Usunieto plik.");
    else sh_println("Nie znaleziono pliku.");
}
else if ((sh_cmd_buf[0] == 'c' && sh_cmd_buf[1] == 'a' && sh_cmd_buf[2] == 't' && sh_cmd_buf[3] == ' ') || (sh_cmd_buf[0] == 't' && sh_cmd_buf[1] == 'y' && sh_cmd_buf[2] == 'p' && sh_cmd_buf[3] == 'e' && sh_cmd_buf[4] == ' '))
{
    const char* arg = (sh_cmd_buf[0] == 'c') ? (sh_cmd_buf + 4) : (sh_cmd_buf + 5);
    while (*arg == ' ') arg++;
    static unsigned char cbuf[4096]; unsigned int rsz = 0;
    if (fat32_read_file(&global_vol, arg, cbuf, 4095, &rsz)) { cbuf[rsz] = 0; sh_println((const char*)cbuf); }
    else sh_println("Nie mozna odczytac pliku.");
}
else
{
int found = 0;
for (unsigned int i = 0; i != SH_CMD_COUNT; i++)
{
if (string_equals(sh_cmd_buf, sh_commands[i].name))
{
sh_commands[i].func();
sh_render_screen(1);
found = 1;
break;
}
}
if (!found)
{
sh_print_color("Nieznana komenda: ", 0x00FF4444);
sh_println(sh_cmd_buf);
}
}
}
sh_cmd_len = 0;
sh_cmd_buf[0] = '\0';
sh_print_prompt();
}
else if (c >= 32 && c <= 126 && sh_cmd_len < SH_CMD_MAX - 2)
{
sh_cmd_buf[sh_cmd_len++] = c;
sh_cmd_buf[sh_cmd_len] = '\0';
sh_putc(c, sh_fg_color, sh_bg_color);
}
sh_buf_char[sh_cur_x][sh_cur_y] = '_';
sh_buf_fg[sh_cur_x][sh_cur_y]   = 0x00000000;
sh_buf_bg[sh_cur_x][sh_cur_y]   = sh_fg_color;
sh_render_screen(0);
}
}
