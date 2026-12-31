#ifndef HELP_MENU_H
#define HELP_MENU_H

static void sh_cmd_about(void) { sh_print_color("LOTOS OS ", 0x0000FFFF); sh_println("- Wlasny system operacyjny napisany od zera w C i ASM."); }
static void sh_cmd_version(void) { sh_println("LOTOS OS v2.0 ULTIMATE - Buffered Shell, FAT32, USB/FDD & Games"); }
static void sh_cmd_memory(void) { sh_println("Bufor konsoli: 128x300 | Bufor komendy: 256 B | Bufor Notatnika: 120x120"); }
static void sh_cmd_cpu(void) { sh_println("Architektura: x86 (IA-32) | TSC Timer (rdtsc) + Optymalizacja Pentium"); }
static void sh_cmd_logo(void) { load_bmp(0, 0); while (sh_get_char() == 0); sh_render_screen(1); }
static void sh_cmd_3d(void) { run_3d_demo(160, 100); sh_render_screen(1); }
static void sh_cmd_3d2(void) { run_3d_demo2(0, 0); sh_render_screen(1); }

typedef struct {
    const char* name;
    const char* desc;
    int cat; // 0 = SYSTEMOWE, 1 = PROGRAMY, 2 = DYSK/USB/FDD, 3 = GRY
    void (*func)(void);
} ShellCmd;

static void sh_cmd_help(void);
static void sh_cmd_usb_info(void) { sh_println("Uzyj: scusb, dirusb, lsusb, mkdirusb, mkdusb, cdusb, rmusb, cpusb, cp"); }
static void sh_cmd_fdd_info(void) { sh_println("Uzyj: scfdd, dirfdd, lsfdd, mkdirfdd, mkdfdd, cdfdd, rmfdd, cpfdd, cp"); }
static void sh_cmd_dsk_info(void) { sh_println("Uzyj: ls, dir, cd, mkdir, rm, cat, cp <plik> U: / A: / folder"); }

static ShellCmd sh_commands[] = {
    {"help",      "Interaktywne centrum pomocy z kategoriami",       0, sh_cmd_help},
    {"clear",     "Czysci bufor ekranu konsoli",                     0, sh_clear},
    {"color",     "Otwiera okno ustawien kolorow tekstu i tla",       0, shell_settings},
    {"settings",  "Ustawienia konsoli (kolory, prompt, CPU)",        0, shell_settings},
    {"about",     "Informacje o systemie LOTOS OS",                  0, sh_cmd_about},
    {"version",   "Wersja jadra i powloki",                          0, sh_cmd_version},
    {"memory",    "Informacje o buforach systemowych",               0, sh_cmd_memory},
    {"ipconfig",  "Wyswietla adres IPv4, maske i brame routera",    0, cmd_ipconfig},
    {"dhcp",      "Automatycznie pobiera IP z routera (DHCP)",      0, cmd_dhcp},
    {"nat",       "Auto-UPnP/STUN: Publiczne IP i port UDP 7777",   0, cmd_nat_info},
    {"cplan",     "Wysyla/odbiera pliki po sieci (cplan plik / recv)", 1, 0},
    {"mail",      "LOTOS Mail (Poczta IPv4/LAN, kontakty, pliki)",    1, lotos_mail_app},
    {"browser",   "LOTOS Browser (Myszka, YouTube, CrazyGames, Gemini)",1, lotos_browser_app},
    {"chat",      "LOTOS Chat Sieciowy (LAN + IPv4 UDP 7788)",        1, lotos_chat_app},
    {"upnp",      "Automatyczne przekierowanie portu UDP 7777 na routerze", 0, cmd_upnp},
    {"lan",       "Status karty sieciowej PCI i kabla LAN (RTL8139)",  0, cmd_lan_info},
    {"lanrecv",   "Odbiera wiadomosci i pliki z kabla sieciowego LAN", 0, cmd_lan_recv},
    {"cpu",       "Informacje o procesorze x86",                     0, sh_cmd_cpu},
    {"music",     "Odtwarza melodie przez glosniczek systemowy",     0, play_music},
    {"logo",      "Wyswietla ekran powitalny logo.bmp",              0, sh_cmd_logo},
    {"reboot",    "Ponownie uruchamia komputer",                     0, command_reboot},
    {"shutdown",  "Wylacza komputer",                                0, command_shutdown},

    {"notepad",   "Notepad Ultra (Numery linii, Shift, PL, FAT32)",  1, notepad_ultra},
    {"paint",     "Paint 2D (Nowy silnik 1024x768 + zapis .PIC)",     1, lotos_paint_app},
    {"animator",  "Animator klatka po klatce (Kalka + wideo .LAN)",  1, lotos_animator_app},
    {"media",     "Odtwarzacz Wideo (.LAN) i Obrazow (.PIC)",         1, lotos_media_app},
    {"calc",      "Kalkulator Pro + Desmos Graficzny 2D",            1, calc_ultra_app},
    {"lasmhelp",  "Pelna skladnia x86 ASM + Silnik Tekstur 2D",      1, lasm_help_screen},
    {"python",    "Python 3 IDE (Pygame, lotos_shell, F1=Rozpiska)", 1, lotos_python_ide},
    {"basic",     "LOTOS BASIC (wlasny jezyk: petle, zmienne, 2D)",  1, lotos_basic_ide},
    {"lasm",      "Kompilator JIT LOTOS Assembly -> kod x86",        1, lasm_ide},
    {"3d",        "Demonstracja grafiki 3D (szescian)",              1, sh_cmd_3d},
    {"3d2",       "Druga demonstracja grafiki 3D",                   1, sh_cmd_3d2},

    {"ls",        "Lista plikow i rozmiarow na C: (lub dir)",        2, sh_cmd_dsk_info},
    {"dir",       "Lista plikow i rozmiarow na dysku C:",            2, sh_cmd_dsk_info},
    {"cd",        "Zmiana katalogu na C: (np. cd GRY, cd \\)",       2, sh_cmd_dsk_info},
    {"mkdir",     "Tworzy nowy folder na dysku C:",                  2, sh_cmd_dsk_info},
    {"rm",        "Usuwa plik z dysku C: (lub del)",                 2, sh_cmd_dsk_info},
    {"cat",       "Wyswietla zawartosc pliku tekstowego (lub type)", 2, sh_cmd_dsk_info},
    {"cp",        "Kopiuje pliki (np. cp a.txt U: lub U:folder)",    2, sh_cmd_dsk_info},
    {"scusb",     "Skanuje i montuje pendrive USB (U: 64 MB)",       2, cmd_scusb},
    {"dirusb",    "Lista plikow i rozmiarow na USB U:",              2, cmd_dirusb},
    {"lsusb",     "Alias dla dirusb (lista plikow na USB)",          2, cmd_dirusb},
    {"mkdirusb",  "Tworzy katalog na USB (np. mkdirusb GRY)",        2, sh_cmd_usb_info},
    {"mkdusb",    "Krotka wersja mkdirusb (np. mkdusb GRY)",         2, sh_cmd_usb_info},
    {"cdusb",     "Zmienia katalog na USB (np. cdusb GRY, cdusb \\)",2, sh_cmd_usb_info},
    {"rmusb",     "Usuwa plik z pendrive USB U:",                    2, sh_cmd_usb_info},
    {"cpusb",     "Kopiuje plik z USB U: na dysk C:",                2, sh_cmd_usb_info},
    {"scfdd",     "Skanuje i montuje dyskietke FDD (A: 1.44 MB)",    2, cmd_scfdd},
    {"dirfdd",    "Lista plikow na dyskietce FAT12 A: (wykrywa wyjecie)", 2, cmd_dirfdd},
    {"lsfdd",     "Alias dla dirfdd (lista plikow FAT12 A:)",          2, cmd_dirfdd},
    {"mkdirfdd",  "Tworzy katalog na dyskietce A:",                  2, sh_cmd_fdd_info},
    {"mkdfdd",    "Krotka wersja mkdirfdd (np. mkdfdd DANE)",        2, sh_cmd_fdd_info},
    {"cdfdd",     "Zmienia katalog na FDD (np. cdfdd DANE, cdfdd \\)",2, sh_cmd_fdd_info},
    {"rmfdd",     "Usuwa plik z dyskietki A:",                       2, sh_cmd_fdd_info},
    {"cpfdd",     "Kopiuje plik z dyskietki A: na dysk C:",          2, sh_cmd_fdd_info},

    {"pong",      "Pong Ultra 60 FPS (Zero migotania + gra po LAN)",  3, net_pong_game},
    {"netpong",   "Alias dla Pong Sieciowy LAN",                     3, net_pong_game},
    {"games",     "LOTOS Game Center (okno wyboru gier)",            3, new_game_center},
    {"mario",     "Super Mario Bros (32 poziomy, 2P, Edytor RLE)",  3, super_mario_game},
    {"spacewar",  "Bitwa kosmiczna Spacewar! (1962) z trybem LAN", 0, spacewar_game},
    {"minecraft", "Minecraft 3D (60 FPS Zero Migotania, Pentium Voxel)", 3, lotos_minecraft_game},
    {"wolf3dretro", "Wolf3D Retro VGA (Low-Res 60FPS + Cross-Play UDP)", 3, wolf3d_retro_game},
    {"backroomexplorer", "Backrooms Explorer (Proceduralne chunki, Co-op, FAT32)", 3, backroom_explorer_game},
    {"vcb", "Sandbox strzalek, bramek logicznych i pamieci SRAM 256B", 0, cmd_vcb},
    {"wolf3d",    "Wolfenstein 3D (Raycaster, tekstury, drzwi, bron)", 3, wolf3d_game},
    {"snakev2",   "Snake V2 (Pygame Pixel Engine, bez siatki!)",     3, snake_v2_game},
    {"simcity",   "LOTOS SimCity 3000 (Budynki 5x5, Strefy, FAT32)", 3, simcity_game},
    {"tetris",    "Tetris Ultra v2 (Ghost, Hold, Bot AI, Bomby)",    3, tetris_ultra_game},
    {"szachy",    "Szachy Ultimate (4P, Kaczka, Fischer 960, Anty)", 3, chess_ultimate},
    {"warcaby",   "Warcaby Pro (Klasyczne, 100-polowe, Fryzyjskie)", 3, warcaby_game},
    {"pacman",    "Pac-Man 128 Poziomow (Silnik 2D)",                3, pacman128},
    {"reversi",   "Reversi / Othello vs Bot CPU",                    3, reversi_game},
    {"supsnake",  "Super Snake z opcjami i szachownica",             3, supersnake},
    {"supsaper",  "Super Saper (tryb Pentium Fast / Modern)",        3, supersaper}
};
#define SH_CMD_COUNT (sizeof(sh_commands) / sizeof(sh_commands[0]))

static void sh_cmd_help(void)
{
    int cat = 0, sel = 0;
    const char* cat_names[4] = {"[1] SYSTEMOWE", "[2] PROGRAMY", "[3] DYSK / USB / FDD", "[4] GRY"};

    while (1)
    {
        for (int x = 0; x != 128; x++) for (int y = 0; y != 96; y++)
            sh_draw_glyph(x, y, ' ', 0x00FFFFFF, 0x000A101E);

        for (int x = 0; x != 128; x++) sh_draw_glyph(x, 0, ' ', 0x00FFFFFF, 0x00004488);
        const char* hdr = " LOTOS OS HELP CENTER | [A/D] Kategoria | [W/S] Wybor komendy | [ENTER] Uruchom | [ESC] Powrot ";
        for (int i = 0; hdr[i]; i++) sh_draw_glyph(2 + i, 0, hdr[i], 0x00FFFF00, 0x00004488);

        int tx = 4;
        for (int c_i = 0; c_i < 4; c_i++)
        {
            unsigned int bg = (c_i == cat) ? 0x00008844 : 0x00182438;
            unsigned int fg = (c_i == cat) ? 0x00FFFF00 : 0x00CCCCCC;
            sh_draw_glyph(tx++, 2, ' ', fg, bg);
            for (int j = 0; cat_names[c_i][j]; j++) sh_draw_glyph(tx++, 2, cat_names[c_i][j], fg, bg);
            sh_draw_glyph(tx++, 2, ' ', fg, bg);
            tx += 3;
        }

        int indices[40], count = 0;
        for (unsigned int i = 0; i < SH_CMD_COUNT; i++)
            if (sh_commands[i].cat == cat && count < 40) indices[count++] = (int)i;

        if (sel >= count) sel = count - 1;
        if (sel < 0) sel = 0;

        for (int r = 0; r < count; r++)
        {
            int idx = indices[r];
            int row_y = 5 + r * 3;
            if (row_y > 90) break;
            unsigned int bg = (r == sel) ? 0x001E4488 : 0x000A101E;
            for (int x = 4; x < 122; x++) sh_draw_glyph(x, row_y, ' ', 0x00FFFFFF, bg);

            if (r == sel) sh_draw_glyph(5, row_y, '>', 0x00FFFF00, bg);
            for (int j = 0; sh_commands[idx].name[j]; j++)
                sh_draw_glyph(8 + j, row_y, sh_commands[idx].name[j], 0x0000FF00, bg);
            for (int j = 0; sh_commands[idx].desc[j]; j++)
                sh_draw_glyph(24 + j, row_y, sh_commands[idx].desc[j], 0x00FFFFFF, bg);
        }

        for (int x = 0; x != 128; x++) sh_draw_glyph(x, 95, ' ', 0x00FFFFFF, 0x00182438);
        const char* foot = " OCHRONA DANYCH AKTYWNA: Partycje pierwotne (NTFS/Linux) sa chronione przed utrata danych! ";
        for (int i = 0; foot[i]; i++) sh_draw_glyph(2 + i, 95, foot[i], 0x0000FFFF, 0x00182438);

        char k = 0; while ((k = sh_get_char()) == 0);
        if (k == 27) { sh_render_screen(1); return; }
        if (k == '1') { cat = 0; sel = 0; }
        if (k == '2') { cat = 1; sel = 0; }
        if (k == '3') { cat = 2; sel = 0; }
        if (k == '4') { cat = 3; sel = 0; }
        if (k == 'a' || k == 'A' || k == SH_KEY_LEFT)  { cat = (cat + 3) % 4; sel = 0; }
        if (k == 'd' || k == 'D' || k == SH_KEY_RIGHT) { cat = (cat + 1) % 4; sel = 0; }
        if (k == 'w' || k == 'W' || k == SH_KEY_UP)    { if (count > 0) sel = (sel + count - 1) % count; }
        if (k == 's' || k == 'S' || k == SH_KEY_DOWN)  { if (count > 0) sel = (sel + 1) % count; }
        if ((k == 10 || k == 13 || k == ' ') && count > 0)
        {
            int chosen = indices[sel];
            sh_render_screen(1);
            if (sh_commands[chosen].func != sh_cmd_help)
                sh_commands[chosen].func();
            return;
        }
    }
}

#endif
