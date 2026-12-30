#ifndef LOTOS_BROWSER_H
#define LOTOS_BROWSER_H

#include "tex2d_engine.h"
#include "lotos_paint.h"
#include "net_stack.h"

void sh_render_screen(int force_full);
void kernel_delay_ms(unsigned int ms);

#define BRW_UDP_PORT 7799

static char brw_url[128] = "https://lotos.os";
static int  brw_tab = 0; // 0=Home, 1=YouTube, 2=CrazyGames, 3=Gemini, 4=Web(Mostek)
static int  brw_scroll_y = 0;

static void brw_strcpy(char* d, const char* s, int max)
{
    int i = 0;
    while (s[i] && i < max - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}

static int brw_in_rect(int mx, int my, int x, int y, int w, int h)
{
    return (mx >= x && mx < x + w && my >= y && my < y + h);
}

// Kursor myszy przegladarki (zapisuje tlo pod kursorem, zeby nie niszczyc grafiki!)
static unsigned int brw_cursor_bg[16][16];
static int brw_cursor_saved = 0, brw_old_mx = 512, brw_old_my = 384;

static void brw_save_and_draw_cursor(int mx, int my)
{
    if (!framebuffer) return;
    unsigned int p32 = framebuffer_pitch >> 2;
    for (int dy = 0; dy < 16; dy++) {
        int sy = my + dy;
        if (sy < 0 || sy >= 768) continue;
        unsigned int* row = framebuffer + (unsigned int)sy * p32;
        for (int dx = 0; dx < 16; dx++) {
            int sx = mx + dx;
            if (sx >= 0 && sx < 1024) brw_cursor_bg[dx][dy] = row[sx];
        }
    }
    brw_old_mx = mx; brw_old_my = my; brw_cursor_saved = 1;

    // Rysujemy wyrazny kursor strzalki (bialy z czarna obwodka)
    for (int dy = 0; dy < 15; dy++) {
        int w = (dy < 10) ? (dy + 1) : (15 - dy);
        for (int dx = 0; dx < w; dx++) {
            int sx = mx + dx, sy = my + dy;
            if (sx >= 0 && sx < 1024 && sy >= 0 && sy < 768) {
                unsigned int col = (dx == 0 || dx == w - 1 || dy == 0) ? 0x00000000 : 0x00FFFFFF;
                framebuffer[(unsigned int)sy * p32 + (unsigned int)sx] = col;
            }
        }
    }
}

static void brw_restore_cursor(void)
{
    if (!brw_cursor_saved || !framebuffer) return;
    unsigned int p32 = framebuffer_pitch >> 2;
    for (int dy = 0; dy < 16; dy++) {
        int sy = brw_old_my + dy;
        if (sy < 0 || sy >= 768) continue;
        unsigned int* row = framebuffer + (unsigned int)sy * p32;
        for (int dx = 0; dx < 16; dx++) {
            int sx = brw_old_mx + dx;
            if (sx >= 0 && sx < 1024) row[sx] = brw_cursor_bg[dx][dy];
        }
    }
    brw_cursor_saved = 0;
}

static void brw_draw_chrome(const char* status_txt)
{
    // 1. Gorny pasek zakladek (y = 0..34)
    tex2d_rect(0, 0, 1024, 34, 0x00141B2D);
    const char* tnames[5] = {"[1] START", "[2] YouTube", "[3] CrazyGames", "[4] Gemini AI", "[5] Siec WWW"};
    const unsigned int tcols[5] = {0x0000FFFF, 0x00FF3333, 0x00AA44FF, 0x0000FF88, 0x00FFAA00};
    for (int t = 0; t < 5; t++) {
        int tx = 10 + t * 165;
        tex2d_rect(tx, 4, 158, 28, (brw_tab == t) ? 0x00243456 : 0x000E1422);
        if (brw_tab == t) tex2d_rect(tx, 4, 158, 3, tcols[t]);
        draw_string(tx + 14, 12, tnames[t], (brw_tab == t) ? 0x00FFFF00 : tcols[t]);
    }
    tex2d_rect(940, 4, 74, 26, 0x00881111);
    draw_string(952, 11, "[X] WYJDZ", 0x00FFFFFF);

    // 2. Pasek nawigacji i adresu URL (y = 34..74)
    tex2d_rect(0, 34, 1024, 40, 0x001E2942);
    tex2d_rect(10, 40, 36, 28, 0x002C3D63); draw_string(22, 48, "<", 0x00FFFFFF);
    tex2d_rect(52, 40, 36, 28, 0x002C3D63); draw_string(64, 48, "R", 0x0000FF00);
    tex2d_rect(94, 40, 56, 28, 0x002C3D63); draw_string(106, 48, "HOME", 0x0000FFFF);

    tex2d_rect(160, 40, 760, 28, 0x000B101C);
    tex2d_rect(160, 40, 760, 2, 0x004466AA);
    draw_string(172, 48, brw_url, 0x0000FF88);

    tex2d_rect(930, 40, 84, 28, 0x000066CC);
    draw_string(946, 48, "IDZ ->", 0x00FFFF00);

    // 3. Dolny pasek stanu (y = 740..768)
    tex2d_rect(0, 740, 1024, 28, 0x00121828);
    draw_string(14, 748, status_txt, 0x0000FFFF);
}

static uint8_t brw_bridge_ip[4] = {10, 0, 2, 2};
static int     brw_bridge_online = 0;

typedef struct {
    char magic[4];   // "LWB1"
    uint8_t cmd;     // 1=GEMINI_ASK, 2=YT_SEARCH, 3=YT_FRAME, 4=WEB_OPEN, 5=WEB_CLICK
    uint16_t seq;
    uint16_t arg1;
    uint16_t arg2;
    char query[128];
    uint8_t data[960];
} __attribute__((packed)) LotosWebPkt;

static char brw_gem_input[96] = "Napisz krotki kod w LOTOS BASIC";
static char brw_gem_hist[6][96];
static int  brw_gem_lines = 0;

static void brw_gem_add_line(const char* prefix, const char* txt)
{
    if (brw_gem_lines >= 6) {
        for (int i = 0; i < 5; i++) brw_strcpy(brw_gem_hist[i], brw_gem_hist[i + 1], 96);
        brw_gem_lines = 5;
    }
    int p = 0;
    while (prefix[p] && p < 20) { brw_gem_hist[brw_gem_lines][p] = prefix[p]; p++; }
    int q = 0;
    while (txt[q] && p < 95) { brw_gem_hist[brw_gem_lines][p++] = txt[q++]; }
    brw_gem_hist[brw_gem_lines][p] = 0;
    brw_gem_lines++;
}

static void brw_send_bridge_cmd(uint8_t cmd, uint16_t a1, uint16_t a2, const char* q)
{
    if (!net_lan_init() || !net_link_up()) return;
    static LotosWebPkt pkt;
    pkt.magic[0] = 'L'; pkt.magic[1] = 'W'; pkt.magic[2] = 'B'; pkt.magic[3] = '1';
    pkt.cmd = cmd; pkt.seq = 1; pkt.arg1 = a1; pkt.arg2 = a2;
    brw_strcpy(pkt.query, q ? q : "", 128);
    uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    net_send_raw_eth(bcast, 0x88BC, &pkt, 150);
    udp_send(BRW_UDP_PORT, brw_bridge_ip, BRW_UDP_PORT, &pkt, 150);
}

static void brw_gemini_ask(const char* prompt)
{
    if (!prompt[0]) return;
    brw_gem_add_line("TY: ", prompt);

    // 1. Proba zapytania prawdziwego Gemini przez bramke sieciowa (UDP 7799)
    if (net_lan_init() && net_link_up()) {
        brw_send_bridge_cmd(1, 0, 0, prompt);
        for (int w = 0; w < 90; w++) {
            uint8_t smac[6]; uint16_t et = 0;
            static uint8_t raw[1520];
            uint16_t rlen = net_recv_raw_eth(smac, &et, raw, 1500);
            if (rlen > 0) {
                if (et == ETH_TYPE_ARP) { arp_handle_incoming(raw, rlen); continue; }
                const LotosWebPkt* rx = 0;
                if (et == 0x88BC && rlen >= 150) rx = (const LotosWebPkt*)raw;
                else if (et == ETH_TYPE_IPV4 && rlen >= 28 + 150 && raw[9] == IP_PROTO_UDP) {
                    uint8_t ihl = (uint8_t)((raw[0] & 0x0F) * 4);
                    uint16_t dp = ((uint16_t)raw[ihl + 2] << 8) | raw[ihl + 3];
                    if (dp == BRW_UDP_PORT && rlen >= ihl + 8 + 150) rx = (const LotosWebPkt*)&raw[ihl + 8];
                }
                if (rx && rx->magic[0] == 'L' && rx->magic[1] == 'W' && rx->cmd == 1) {
                    brw_bridge_online = 1;
                    brw_gem_add_line("GEMINI: ", rx->query);
                    if (rx->data[0]) brw_gem_add_line("        ", (const char*)rx->data);
                    return;
                }
            }
            kernel_delay_ms(12);
        }
    }

    // 2. Tryb wbudowany LOTOS AI (gdy brak polaczenia z bramka)
    if (prompt[0] == 'c' || prompt[0] == 'C' || prompt[0] == 'h' || prompt[0] == 'H')
        brw_gem_add_line("GEMINI (Offline): ", "Czesc! Uruchom lotos_web_bridge.py na hoście, aby polaczyc sie z Google Gemini.");
    else if (prompt[0] == 'k' || prompt[0] == 'K' || prompt[0] == 'n' || prompt[0] == 'N')
        brw_gem_add_line("GEMINI (Offline): ", "Przyklad LOTOS BASIC: CLS 0x001020 | RECT 100,100,80,80,0x00FF00 | END");
    else
        brw_gem_add_line("GEMINI (Offline): ", "Wpisz 'basic', 'wolf3d', 'mail' lub polacz mostek sieciowy UDP 7799!");
}

static void brw_render_gemini_page(void)
{
    tex2d_rect(0, 74, 1024, 666, 0x000B0F1A);
    tex2d_rect(80, 96, 864, 58, 0x00122038);
    tex2d_rect(80, 96, 864, 3, 0x0000FF88);
    draw_string(104, 110, "GOOGLE GEMINI AI  |  Asystent Sztucznej Inteligencji w LOTOS OS", 0x0000FF88);
    draw_string(104, 130, brw_bridge_online ? "STATUS: POLACZONO Z PRAWDZIWYM GEMINI API (UDP 7799)" : "STATUS: TRYB LOKALNY (Uruchom bramke na PC dla pelnego Gemini)", 0x0000FFFF);

    // Okno czatu (y = 170..560)
    tex2d_rect(80, 170, 864, 390, 0x000F1626);
    if (brw_gem_lines == 0) {
        draw_string(110, 210, "Witaj w Gemini AI! Kliknij pole na dole, wpisz pytanie i nacisnij [ENTER].", 0x00CCCCCC);
        draw_string(110, 240, "Szybkie podpowiedzi (kliknij mysza):", 0x00FFFF00);
        tex2d_rect(110, 270, 360, 34, 0x001C2C4A); draw_string(124, 282, "1. Napisz kod gry w LOTOS BASIC", 0x0000FFFF);
        tex2d_rect(490, 270, 360, 34, 0x001C2C4A); draw_string(504, 282, "2. Jak dziala architektura x86?", 0x0000FFFF);
    } else {
        for (int i = 0; i < brw_gem_lines; i++) {
            int ly = 190 + i * 56;
            unsigned int bg = (brw_gem_hist[i][0] == 'T') ? 0x001A2B4C : 0x00122822;
            unsigned int fg = (brw_gem_hist[i][0] == 'T') ? 0x00FFFF00 : 0x0000FF88;
            tex2d_rect(100, ly, 824, 42, bg);
            draw_string(114, ly + 14, brw_gem_hist[i], fg);
        }
    }

    // Pole wpisywania pytania + przycisk WYSLIJ
    tex2d_rect(80, 580, 720, 44, 0x00162238);
    tex2d_rect(80, 580, 720, 2, 0x0000FF88);
    draw_string(96, 595, brw_gem_input, 0x00FFFFFF);
    tex2d_rect(812, 580, 132, 44, 0x00007744);
    draw_string(836, 595, "WYSLIJ ->", 0x00FFFF00);
}

static char brw_yt_search[64] = "LOTOS OS Gameplay";
static int  brw_yt_selected = 0;
static int  brw_yt_playing  = 1;
static int  brw_yt_tick     = 0;

static char brw_yt_titles[4][40] = {
    "1. LOTOS OS Wolf3D Deathmatch 60FPS",
    "2. Budowa Systemu Operacyjnego x86",
    "3. Super Mario Bros 32 Poziomy",
    "4. Strumien YouTube Live (Mostek UDP)"
};

// Bufor na klatke wideo odbierana z prawdziwego YouTube przez bramke (160x90 kolorow 16-bit -> skalowane do 620x360)
static unsigned int brw_yt_frame[160][90];
static int brw_yt_has_net_frame = 0;

static void brw_yt_poll_stream(void)
{
    if (!net_lan_init() || !net_link_up()) return;
    for (int p = 0; p < 8; p++) {
        uint8_t smac[6]; uint16_t et = 0;
        static uint8_t raw[1520];
        uint16_t rlen = net_recv_raw_eth(smac, &et, raw, 1500);
        if (rlen == 0) break;
        if (et == ETH_TYPE_ARP) { arp_handle_incoming(raw, rlen); continue; }
        const LotosWebPkt* rx = 0;
        if (et == 0x88BC && rlen >= 200) rx = (const LotosWebPkt*)raw;
        else if (et == ETH_TYPE_IPV4 && rlen >= 28 + 200 && raw[9] == IP_PROTO_UDP) {
            uint8_t ihl = (uint8_t)((raw[0] & 0x0F) * 4);
            uint16_t dp = ((uint16_t)raw[ihl + 2] << 8) | raw[ihl + 3];
            if (dp == BRW_UDP_PORT && rlen >= ihl + 8 + 200) rx = (const LotosWebPkt*)&raw[ihl + 8];
        }
        if (rx && rx->magic[0] == 'L' && rx->magic[1] == 'W') {
            brw_bridge_online = 1;
            if (rx->cmd == 2 && rx->arg1 < 4) {
                brw_strcpy(brw_yt_titles[rx->arg1], rx->query, 40);
            } else if (rx->cmd == 3) {
                // Pasek 3 wierszy klatki 160x90 (480 pikseli RGB565 = 960 bajtow)
                int y0 = rx->arg1;
                brw_yt_has_net_frame = 1;
                for (int dy = 0; dy < 3 && (y0 + dy) < 90; dy++) {
                    for (int x = 0; x < 160; x++) {
                        int off = (dy * 160 + x) * 2;
                        uint16_t c16 = (uint16_t)rx->data[off] | ((uint16_t)rx->data[off + 1] << 8);
                        unsigned int r = ((c16 >> 11) & 0x1F) << 3;
                        unsigned int g = ((c16 >> 5)  & 0x3F) << 2;
                        unsigned int b = (c16 & 0x1F) << 3;
                        brw_yt_frame[x][y0 + dy] = (r << 16) | (g << 8) | b;
                    }
                }
            }
        }
    }
}

static void brw_render_youtube_page(void)
{
    tex2d_rect(0, 74, 1024, 666, 0x000D0D12);

    // Pasek naglowka YouTube + wyszukiwarka
    tex2d_rect(24, 86, 976, 46, 0x00181822);
    tex2d_rect(36, 94, 120, 30, 0x00CC0000);
    draw_string(52, 103, "YouTube", 0x00FFFFFF);

    tex2d_rect(180, 94, 540, 30, 0x0009090E);
    tex2d_rect(180, 94, 540, 2, 0x00444455);
    draw_string(192, 103, brw_yt_search, 0x00FFFFFF);

    tex2d_rect(730, 94, 110, 30, 0x002A2A3A);
    draw_string(754, 103, "SZUKAJ", 0x0000FFFF);

    tex2d_rect(850, 94, 138, 30, 0x00005533);
    draw_string(862, 103, "PLIK .LAN", 0x0000FF88);

    // Glowne okno odtwarzacza wideo (x=24..644, y=148..508 -> 620x360)
    tex2d_rect(24, 148, 620, 360, 0x00000000);
    if (brw_yt_has_net_frame) {
        unsigned int p32 = framebuffer_pitch >> 2;
        for (int y = 0; y < 90; y++) {
            for (int dy = 0; dy < 4; dy++) {
                unsigned int* row = framebuffer + (unsigned int)(148 + y * 4 + dy) * p32 + 24;
                for (int x = 0; x < 155; x++) {
                    unsigned int col = brw_yt_frame[x][y];
                    row[x * 4] = col; row[x * 4 + 1] = col; row[x * 4 + 2] = col; row[x * 4 + 3] = col;
                }
            }
        }
    } else {
        // Wbudowany podglad animowany 60 FPS gdy bramka offline
        if (brw_yt_playing) brw_yt_tick++;
        int t = brw_yt_tick;
        for (int b = 0; b < 12; b++) {
            int bx = 44 + b * 48;
            int bh = 40 + (((t * 3 + b * 29) & 63) * 3);
            unsigned int col = (brw_yt_selected == 0) ? 0x0000AAFF : ((brw_yt_selected == 1) ? 0x0000FF66 : ((brw_yt_selected == 2) ? 0x00FF4444 : 0x00FFAA00));
            tex2d_rect(bx, 460 - bh, 36, bh, col);
        }
        draw_string(140, 220, brw_yt_titles[brw_yt_selected], 0x00FFFF00);
        draw_string(140, 250, "Kliknij [SZUKAJ] aby pobrac filmy z YouTube przez mostek UDP!", 0x00CCCCCC);
    }

    // Pasek kontrolny odtwarzacza (y=512..556)
    tex2d_rect(24, 512, 620, 44, 0x001A1A26);
    tex2d_rect(34, 520, 86, 28, brw_yt_playing ? 0x00AA2222 : 0x00007733);
    draw_string(52, 528, brw_yt_playing ? "PAUZA" : "PLAY ", 0x00FFFFFF);
    tex2d_rect(134, 530, 490, 8, 0x00333344);
    tex2d_rect(134, 530, (brw_yt_tick * 4) % 490, 8, 0x00FF0000);

    draw_string(28, 572, brw_yt_titles[brw_yt_selected], 0x00FFFFFF);
    draw_string(28, 598, "Kanal: LOTOS OS Official  |  Rozdzielczosc: 620x360  |  Audio: PC Speaker", 0x008899AA);

    // Prawa kolumna: Lista proponowanych filmow (x=664..1000)
    draw_string(668, 148, "PROPONOWANE WIDEO (KLIKNIJ):", 0x0000FFFF);
    for (int i = 0; i < 4; i++) {
        int cy = 174 + i * 116;
        tex2d_rect(664, cy, 336, 102, (brw_yt_selected == i) ? 0x0026283C : 0x00161620);
        tex2d_rect(674, cy + 12, 110, 78, (i == 0) ? 0x00004488 : ((i == 1) ? 0x00006633 : ((i == 2) ? 0x00882222 : 0x00664400)));
        draw_string(708, cy + 46, "PLAY", 0x00FFFF00);
        char short_t[24]; brw_strcpy(short_t, brw_yt_titles[i], 24);
        draw_string(794, cy + 24, short_t, 0x00FFFFFF);
        draw_string(794, cy + 52, "Kliknij aby wlaczyc", 0x0000FF88);
    }
}

void wolf3d_game(void);
void super_mario_game(void);
void snake_v2_game(void);
void spacewar_game(void);
void simcity_game(void);
void tetris_ultra_game(void);
int  ani_play_lan_file(const char* fname);

static void brw_render_crazygames_page(void)
{
    tex2d_rect(0, 74, 1024, 666, 0x000E0A1C);

    // Naglowek CrazyGames
    tex2d_rect(24, 86, 976, 48, 0x001D1438);
    tex2d_rect(36, 94, 160, 32, 0x006622CC);
    draw_string(52, 104, "CrazyGames", 0x00FFFFFF);
    draw_string(220, 104, "DARMOWE GRY PRZEGLADARKOWE 3D & ARCADE | Kliknij kafel, aby zagrac!", 0x00FFFF00);

    const char* g_titles[6] = {
        "WOLFENSTEIN 3D",
        "SUPER MARIO BROS",
        "SNAKE V2 PIXEL",
        "SPACEWAR! 1962",
        "SIMCITY 3000",
        "TETRIS ULTRA AI"
    };
    const char* g_tags[6] = {
        "FPS / DEATHMATCH UDP",
        "PLATFORMA / 32 SWIATY",
        "ARCADE / BEZ SIATKI",
        "KOSMOS / GRAWITACJA",
        "STRATEGIA / BUDOWA",
        "PUZZLE / BOT AI"
    };
    const unsigned int g_cols[6] = {
        0x00881122, 0x001155AA, 0x00117733,
        0x00182855, 0x00885511, 0x00551188
    };

    for (int i = 0; i < 6; i++) {
        int col = i % 3;
        int row = i / 3;
        int gx = 36 + col * 324;
        int gy = 156 + row * 276;

        tex2d_rect(gx, gy, 304, 252, 0x0018122E);
        tex2d_rect(gx + 10, gy + 10, 284, 148, g_cols[i]);

        // Dekoracyjna grafika na miniaturze gry
        tex2d_rect(gx + 100, gy + 58, 104, 48, 0x000A0A14);
        draw_string(gx + 114, gy + 76, "GRAJ 60FPS", 0x0000FF88);

        draw_string(gx + 16, gy + 172, g_titles[i], 0x00FFFF00);
        draw_string(gx + 16, gy + 196, g_tags[i], 0x0000FFFF);

        tex2d_rect(gx + 16, gy + 216, 272, 26, 0x00008844);
        draw_string(gx + 88, gy + 223, "URUCHOM GRE ->", 0x00FFFFFF);
    }
}

static void brw_render_home_page(void)
{
    tex2d_rect(0, 74, 1024, 666, 0x000A101E);

    // Logo LOTOS Browser na srodku
    draw_string(350, 130, "LOTOS GRAPHICAL WEB BROWSER v1.0", 0x0000FFFF);
    draw_string(310, 158, "Obsluga Myszy PS/2 | YouTube | CrazyGames | Gemini AI", 0x00AAAAAA);

    // Pasek wyszukiwania na stronie glownej
    tex2d_rect(212, 200, 600, 42, 0x00142038);
    tex2d_rect(212, 200, 600, 2, 0x0000FFFF);
    draw_string(230, 215, brw_url, 0x0000FF00);

    // 4 duze kafelki szybkiego wyboru (YouTube, CrazyGames, Gemini AI, Mostek Sieciowy)
    const char* cards[4] = {"YouTube", "CrazyGames", "Gemini AI", "Mostek WWW (IP)"};
    const char* descs[4] = {"Wideo & Strumien", "Gry 3D & Arcade", "Asystent AI", "Konfiguruj IP PC"};
    const unsigned int ccols[4] = {0x00991111, 0x00551199, 0x00006644, 0x00114488};

    for (int i = 0; i < 4; i++) {
        int cx = 112 + i * 206;
        tex2d_rect(cx, 286, 186, 150, ccols[i]);
        tex2d_rect(cx, 286, 186, 4, 0x00FFFF00);
        draw_string(cx + 24, 336, cards[i], 0x00FFFFFF);
        draw_string(cx + 18, 372, descs[i], 0x0000FFFF);
    }

    // Status polaczenia z bramka internetowa
    tex2d_rect(112, 476, 800, 120, 0x00121A2E);
    draw_string(136, 496, "JAK OTWORZYC PRAWDZIWY YOUTUBE / GEMINI / CRAZYGAMES:", 0x00FFFF00);
    draw_string(136, 524, "1. Kliknij dowolna zakladke u gory lub kafel powyzej (dziala od razu!).", 0x00FFFFFF);
    draw_string(136, 550, "2. Aby odbierac prawdziwy Internet z PC, uruchom 'python3 lotos_web_bridge.py'", 0x0000FF88);
    char b_ip[20]; net_format_ip(brw_bridge_ip, b_ip);
    draw_string(136, 574, "Aktualny adres IP Bramki PC (kliknij kafel Mostek WWW aby zmienic):", 0x0000FFFF);
    draw_string(685, 574, b_ip, 0x0000FF00);
}

static char brw_web_lines[6][92];
static void brw_poll_web_page(void) {
    if (!net_lan_init() || !net_link_up()) return;
    for (int p = 0; p < 8; p++) {
        uint8_t smac[6]; uint16_t et = 0; static uint8_t raw[1520];
        uint16_t rlen = net_recv_raw_eth(smac, &et, raw, 1500);
        if (rlen == 0) break;
        if (et == ETH_TYPE_ARP) { arp_handle_incoming(raw, rlen); continue; }
        const LotosWebPkt* rx = 0;
        if (et == 0x88BC && rlen >= 150) rx = (const LotosWebPkt*)raw;
        else if (et == ETH_TYPE_IPV4 && rlen >= 178 && raw[9] == IP_PROTO_UDP) {
            uint8_t ihl = (uint8_t)((raw[0] & 0x0F) * 4);
            if (rlen >= ihl + 158) rx = (const LotosWebPkt*)&raw[ihl + 8];
        }
        if (rx && rx->magic[0] == 'L' && rx->magic[1] == 'W' && rx->cmd == 4 && rx->arg1 < 6) {
            brw_bridge_online = 1;
            brw_strcpy(brw_web_lines[rx->arg1], rx->query, 92);
        }
    }
}

static void brw_navigate_to(int tab_id)
{
    brw_tab = tab_id;
    brw_scroll_y = 0;
    if (tab_id == 0) brw_strcpy(brw_url, "https://lotos.os", 128);
    else if (tab_id == 1) { brw_strcpy(brw_url, "https://youtube.com", 128); brw_send_bridge_cmd(2, 0, 0, brw_yt_search); }
    else if (tab_id == 2) brw_strcpy(brw_url, "https://crazygames.com", 128);
    else if (tab_id == 3) brw_strcpy(brw_url, "https://google.com", 128);
    else if (tab_id == 4) brw_strcpy(brw_url, "https://google.com", 128);
}

static void brw_prompt_bridge_ip(void)
{
    pt_mouse_disable();
    char ip_s[20]; net_format_ip(brw_bridge_ip, ip_s);
    int l = 0; while (ip_s[l] && l < 15) l++;
    while (1) {
        tex2d_rect(262, 290, 500, 140, 0x00142038);
        tex2d_rect(262, 290, 500, 28, 0x000055AA);
        draw_string(280, 296, "IP KOMPUTERA Z BRAMKA INTERNETOWA (np. 10.0.2.2):", 0x00FFFF00);
        tex2d_rect(280, 340, 300, 32, 0x00081020);
        draw_string(292, 348, ip_s, 0x0000FF00);
        draw_string(280, 392, "[ENTER] Zapisz IP   [ESC] Anuluj", 0x00CCCCCC);
        char k = 0; while ((k = sh_get_char()) == 0);
        if (k == 27) break;
        if (k == 10 || k == 13) { if (net_parse_ipv4(ip_s, brw_bridge_ip)) break; }
        else if (k == 8 && l > 0) ip_s[--l] = 0;
        else if (l < 15 && ((k >= '0' && k <= '9') || k == '.')) { ip_s[l++] = k; ip_s[l] = 0; }
    }
    pt_mouse_enable();
}

void lotos_browser_app(void)
{
    if (!framebuffer) return;
    if (net_lan_init() && net_link_up() && !net_ip_configured) net_dhcp_discover();

    pt_mouse_enable();
    pt_mx = 512; pt_my = 384;
    int prev_lmb = 0;
    int focus_field = 0; // 0=Brak, 1=Pasek URL, 2=Pole Gemini, 3=Szukaj YouTube
    int dirty = 1;
    const char* status = "LOTOS Browser gotowy! Klikaj mysza zakladki, pola tekstowe i przyciski | [ESC] Wyjscie";

    while (1) {
        if (brw_tab == 4) { brw_poll_web_page(); dirty = 1; }
        if (brw_tab == 1 && brw_yt_playing) {
            brw_yt_poll_stream();
            dirty = 1;
        }

        if (dirty) {
            brw_restore_cursor();
            brw_draw_chrome(status);
            if (brw_tab == 0) brw_render_home_page();
            else if (brw_tab == 1) brw_render_youtube_page();
            else if (brw_tab == 2) brw_render_crazygames_page();
            else if (brw_tab == 3) brw_render_gemini_page();
            else {
                tex2d_rect(0, 74, 1024, 666, 0x000A101E);
                draw_string(120, 140, "BRAMKA INTERNETOWA WWW (HTTPS -> LOTOS RENDER STREAM)", 0x00FFAA00);
                draw_string(120, 175, "Wpisz dowolny adres w pasku URL u gory i kliknij [IDZ ->]!", 0x00FFFFFF);
                draw_string(120, 210, "Wspierane portale: youtube.com | crazygames.com | www.google.com", 0x0000FF88);
                for (int wl = 0; wl < 6; wl++) if (brw_web_lines[wl][0]) draw_string(120, 260 + wl * 34, brw_web_lines[wl], 0x00FFFFFF);
            }
            brw_save_and_draw_cursor(pt_mx, pt_my);
            dirty = 0;
        }

        // Obsluga myszy PS/2 (ruch kursora + klikniecia LPM)
        if (pt_mouse_poll()) {
            brw_restore_cursor();
            int lmb = (pt_mbtn & 1);
            if (lmb && !prev_lmb) {
                dirty = 1;
                // 1. Pasek zakladek u gory (y = 0..34)
                if (pt_my < 34) {
                    if (pt_mx >= 940) { pt_mouse_disable(); sh_render_screen(1); return; }
                    for (int t = 0; t < 5; t++)
                        if (brw_in_rect(pt_mx, pt_my, 10 + t * 165, 4, 158, 28)) brw_navigate_to(t);
                }
                // 2. Pasek adresu URL i nawigacji (y = 34..74)
                else if (pt_my < 74) {
                    if (brw_in_rect(pt_mx, pt_my, 10, 40, 36, 28)) brw_navigate_to(0);
                    else if (brw_in_rect(pt_mx, pt_my, 52, 40, 36, 28)) { status = "Odswiezono strone!"; }
                    else if (brw_in_rect(pt_mx, pt_my, 94, 40, 56, 28)) brw_navigate_to(0);
                    else if (brw_in_rect(pt_mx, pt_my, 160, 40, 760, 28)) { focus_field = 1; status = "Wpisz adres URL i nacisnij ENTER..."; }
                    else if (brw_in_rect(pt_mx, pt_my, 930, 40, 84, 28)) {
                        brw_send_bridge_cmd(4, 0, 0, brw_url);
                        status = "Wyslano zadanie otwarcia strony przez bramke!";
                    }
                }
                // 3. Klikniecia wewnatrz Strony Startowej (tab == 0)
                else if (brw_tab == 0) {
                    if (brw_in_rect(pt_mx, pt_my, 212, 200, 600, 42)) { focus_field = 1; status = "Wpisz URL..."; }
                    else if (brw_in_rect(pt_mx, pt_my, 112, 286, 186, 150)) brw_navigate_to(1);
                    else if (brw_in_rect(pt_mx, pt_my, 318, 286, 186, 150)) brw_navigate_to(2);
                    else if (brw_in_rect(pt_mx, pt_my, 524, 286, 186, 150)) brw_navigate_to(3);
                    else if (brw_in_rect(pt_mx, pt_my, 730, 286, 186, 150)) brw_prompt_bridge_ip();
                }
                // 4. Klikniecia wewnatrz YouTube (tab == 1)
                else if (brw_tab == 1) {
                    if (brw_in_rect(pt_mx, pt_my, 180, 94, 540, 30)) { focus_field = 3; status = "Wpisz fraze do wyszukania na YouTube..."; }
                    else if (brw_in_rect(pt_mx, pt_my, 730, 94, 110, 30)) { brw_send_bridge_cmd(2, 0, 0, brw_yt_search); status = "Wyszukiwanie na YouTube..."; }
                    else if (brw_in_rect(pt_mx, pt_my, 850, 94, 138, 30)) {
                        pt_mouse_disable();
                        static char vfn[16] = "FILM1.LAN";
                        if (fs_file_dialog(0, "WYBIERZ WIDEO (.LAN)", vfn)) ani_play_lan_file(vfn);
                        pt_mouse_enable();
                    }
                    else if (brw_in_rect(pt_mx, pt_my, 34, 520, 86, 28)) brw_yt_playing = !brw_yt_playing;
                    for (int i = 0; i < 4; i++)
                        if (brw_in_rect(pt_mx, pt_my, 664, 174 + i * 116, 336, 102)) {
                            brw_yt_selected = i; brw_yt_playing = 1; brw_yt_has_net_frame = 0;
                            brw_send_bridge_cmd(3, (uint16_t)i, 0, brw_yt_titles[i]);
                        }
                }
                // 5. Klikniecia wewnatrz CrazyGames (tab == 2) -> Uruchamia wybrana gre!
                else if (brw_tab == 2) {
                    for (int i = 0; i < 6; i++) {
                        int gx = 36 + (i % 3) * 324, gy = 156 + (i / 3) * 276;
                        if (brw_in_rect(pt_mx, pt_my, gx, gy, 304, 252)) {
                            pt_mouse_disable();
                            if (i == 0) wolf3d_game();
                            else if (i == 1) super_mario_game();
                            else if (i == 2) snake_v2_game();
                            else if (i == 3) spacewar_game();
                            else if (i == 4) simcity_game();
                            else if (i == 5) tetris_ultra_game();
                            pt_mouse_enable();
                            dirty = 1;
                            break;
                        }
                    }
                }
                // 6. Klikniecia wewnatrz Gemini AI (tab == 3)
                else if (brw_tab == 3) {
                    if (brw_in_rect(pt_mx, pt_my, 80, 580, 720, 44)) { focus_field = 2; status = "Wpisz pytanie do Gemini AI i nacisnij ENTER..."; }
                    else if (brw_in_rect(pt_mx, pt_my, 812, 580, 132, 44)) { brw_gemini_ask(brw_gem_input); brw_gem_input[0] = 0; }
                    else if (brw_in_rect(pt_mx, pt_my, 110, 270, 360, 34)) brw_gemini_ask("Napisz kod gry w LOTOS BASIC");
                    else if (brw_in_rect(pt_mx, pt_my, 490, 270, 360, 34)) brw_gemini_ask("Jak dziala architektura x86?");
                }
            }
            prev_lmb = lmb;
            brw_save_and_draw_cursor(pt_mx, pt_my);
        }

        // Obsluga klawiatury (wpisywanie tekstu w aktywne pole URL / Gemini / YouTube + skroty)
        char k = sh_get_char();
        if (k != 0) {
            dirty = 1;
            if (k == 27) { pt_mouse_disable(); sh_render_screen(1); return; }
            if (focus_field == 1) {
                int l = 0; while (brw_url[l] && l < 120) l++;
                if (k == 8 && l > 0) brw_url[--l] = 0;
                else if (k == 10 || k == 13) {
                    focus_field = 0;
                    // Automatyczne rozpoznanie znanych adresow
                    int is_yt = 0, is_cg = 0, is_gm = 0;
                    for (int i = 0; brw_url[i]; i++) {
                        if (brw_url[i]=='y' && brw_url[i+1]=='o' && brw_url[i+2]=='u') is_yt = 1;
                        if (brw_url[i]=='c' && brw_url[i+1]=='r' && brw_url[i+2]=='a') is_cg = 1;
                        if (brw_url[i]=='g' && brw_url[i+1]=='e' && brw_url[i+2]=='m') is_gm = 1;
                    }
                    if (is_yt) brw_navigate_to(1);
                    else if (is_cg) brw_navigate_to(2);
                    else if (is_gm) brw_navigate_to(3);
                    else { brw_tab = 4; brw_send_bridge_cmd(4, 0, 0, brw_url); }
                } else if (k >= 32 && k <= 126 && l < 120) { brw_url[l++] = k; brw_url[l] = 0; }
            } else if (focus_field == 2) {
                int l = 0; while (brw_gem_input[l] && l < 90) l++;
                if (k == 8 && l > 0) brw_gem_input[--l] = 0;
                else if (k == 10 || k == 13) { brw_gemini_ask(brw_gem_input); brw_gem_input[0] = 0; }
                else if (k >= 32 && k <= 126 && l < 90) { brw_gem_input[l++] = k; brw_gem_input[l] = 0; }
            } else if (focus_field == 3) {
                int l = 0; while (brw_yt_search[l] && l < 60) l++;
                if (k == 8 && l > 0) brw_yt_search[--l] = 0;
                else if (k == 10 || k == 13) { focus_field = 0; brw_send_bridge_cmd(2, 0, 0, brw_yt_search); }
                else if (k >= 32 && k <= 126 && l < 60) { brw_yt_search[l++] = k; brw_yt_search[l] = 0; }
            } else {
                if (k == '1') brw_navigate_to(0);
else if (k == '2') brw_navigate_to(1);
else if (k == '3') brw_navigate_to(2);
else if (k == '4') brw_navigate_to(3);
else if (k == '5') brw_navigate_to(4);
}
}
kernel_delay_ms(14);
}
}
#endif
