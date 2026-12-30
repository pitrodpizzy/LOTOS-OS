#ifndef LOTOS_CHAT_H
#define LOTOS_CHAT_H

#include "tex2d_engine.h"
#include "net_stack.h"
#include "net_nat.h"

void sh_render_screen(int force_full);
void kernel_delay_ms(unsigned int ms);
void beep(unsigned int frequency);

#define CHAT_UDP_PORT 7788
#define CHAT_MAX_LINES 18
#define CHAT_MAX_PEERS 10

typedef struct {
    char magic[4];   // "LCH1"
    uint8_t ptype;   // 1=MSG_ALL, 2=MSG_PRIV, 3=PRESENCE
    char nick[16];
    char text[96];
} __attribute__((packed)) LotosChatPkt;

typedef struct {
    int active;
    char nick[16];
    uint8_t ip[4];
    int ttl;
} ChatPeer;

static char chat_my_nick[16] = "Piotr";
static char chat_lines[CHAT_MAX_LINES][116];
static unsigned int chat_line_cols[CHAT_MAX_LINES];
static int chat_line_cnt = 0;
static ChatPeer chat_peers[CHAT_MAX_PEERS];
static uint8_t chat_target_ip[4] = {255, 255, 255, 255};
static int chat_priv_mode = 0;

static void ch_strcpy(char* d, const char* s, int max)
{
    int i = 0;
    while (s[i] && i < max - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}

static void chat_push_line(const char* prefix, const char* nick, const char* msg, unsigned int col)
{
    if (chat_line_cnt >= CHAT_MAX_LINES) {
        for (int i = 0; i < CHAT_MAX_LINES - 1; i++) {
            ch_strcpy(chat_lines[i], chat_lines[i + 1], 116);
            chat_line_cols[i] = chat_line_cols[i + 1];
        }
        chat_line_cnt = CHAT_MAX_LINES - 1;
    }
    int p = 0;
    for (int i = 0; prefix[i] && p < 114; i++) chat_lines[chat_line_cnt][p++] = prefix[i];
    if (nick && nick[0]) {
        for (int i = 0; nick[i] && p < 114; i++) chat_lines[chat_line_cnt][p++] = nick[i];
        if (p + 2 < 114) { chat_lines[chat_line_cnt][p++] = ':'; chat_lines[chat_line_cnt][p++] = ' '; }
    }
    for (int i = 0; msg[i] && p < 114; i++) chat_lines[chat_line_cnt][p++] = msg[i];
    chat_lines[chat_line_cnt][p] = 0;
    chat_line_cols[chat_line_cnt] = col;
    chat_line_cnt++;
}

static void chat_update_peer(const char* nick, const uint8_t ip[4])
{
    for (int i = 0; i < CHAT_MAX_PEERS; i++) {
        if (chat_peers[i].active && chat_peers[i].ip[0] == ip[0] && chat_peers[i].ip[1] == ip[1] &&
            chat_peers[i].ip[2] == ip[2] && chat_peers[i].ip[3] == ip[3]) {
            ch_strcpy(chat_peers[i].nick, nick, 16);
            chat_peers[i].ttl = 300;
            return;
        }
    }
    for (int i = 0; i < CHAT_MAX_PEERS; i++) {
        if (!chat_peers[i].active) {
            chat_peers[i].active = 1;
            ch_strcpy(chat_peers[i].nick, nick, 16);
            for (int k = 0; k < 4; k++) chat_peers[i].ip[k] = ip[k];
            chat_peers[i].ttl = 300;
            return;
        }
    }
}

static void chat_send_pkt(uint8_t ptype, const char* text)
{
    if (!net_lan_init() || !net_link_up()) return;
    LotosChatPkt pkt;
    pkt.magic[0] = 'L'; pkt.magic[1] = 'C'; pkt.magic[2] = 'H'; pkt.magic[3] = '1';
    pkt.ptype = ptype;
    ch_strcpy(pkt.nick, chat_my_nick, 16);
    ch_strcpy(pkt.text, text ? text : "", 96);

    uint8_t bcast_mac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    uint8_t bcast_ip[4]  = {255, 255, 255, 255};
    if (!chat_priv_mode || ptype == 3) {
        net_send_raw_eth(bcast_mac, 0x88BB, &pkt, sizeof(pkt));
        udp_send(CHAT_UDP_PORT, bcast_ip, CHAT_UDP_PORT, &pkt, sizeof(pkt));
        for (int i = 0; i < CHAT_MAX_PEERS; i++)
            if (chat_peers[i].active)
                udp_send(CHAT_UDP_PORT, chat_peers[i].ip, CHAT_UDP_PORT, &pkt, sizeof(pkt));
    } else {
        udp_send(CHAT_UDP_PORT, chat_target_ip, CHAT_UDP_PORT, &pkt, sizeof(pkt));
    }
}

static int chat_poll_net(void)
{
    if (!net_lan_init() || !net_link_up()) return 0;
    int got = 0;
    for (int p = 0; p < 8; p++) {
        uint8_t smac[6], sip[4] = {0}; uint16_t et = 0;
        static uint8_t raw[1520];
        uint16_t rlen = net_recv_raw_eth(smac, &et, raw, 1500);
        if (rlen == 0) break;
        if (et == ETH_TYPE_ARP) { arp_handle_incoming(raw, rlen); continue; }

        const LotosChatPkt* rx = 0;
        if (et == 0x88BB && rlen >= sizeof(LotosChatPkt)) {
            rx = (const LotosChatPkt*)raw;
        } else if (et == ETH_TYPE_IPV4 && rlen >= 28 + sizeof(LotosChatPkt) && raw[9] == IP_PROTO_UDP) {
            uint8_t ihl = (uint8_t)((raw[0] & 0x0F) * 4);
            uint16_t dp = ((uint16_t)raw[ihl + 2] << 8) | raw[ihl + 3];
            if (dp == CHAT_UDP_PORT && rlen >= ihl + 8 + sizeof(LotosChatPkt)) {
                rx = (const LotosChatPkt*)&raw[ihl + 8];
                for (int k = 0; k < 4; k++) sip[k] = raw[12 + k];
            }
        }
        if (rx && rx->magic[0] == 'L' && rx->magic[1] == 'C' && rx->magic[2] == 'H' && rx->magic[3] == '1') {
            if (sip[0] != 0) chat_update_peer(rx->nick, sip);
            if (rx->ptype == 1) {
                chat_push_line("[LAN/WAN] ", rx->nick, rx->text, 0x0000FFFF);
                beep(880); got = 1;
            } else if (rx->ptype == 2) {
                chat_push_line("[PRYWATNA] ", rx->nick, rx->text, 0x00FF66FF);
                beep(1100); got = 1;
            }
        }
    }
    return got;
}

static int chat_prompt_box(const char* title, char* buf, int max_len)
{
    int len = 0; while (buf[len] && len < max_len - 1) len++;
    while (1) {
        tex2d_rect(262, 300, 500, 130, 0x00142038);
        tex2d_rect(262, 300, 500, 28, 0x000055AA);
        draw_string(280, 306, title, 0x00FFFF00);
        tex2d_rect(280, 346, 460, 32, 0x00081020);
        draw_string(292, 354, buf, 0x0000FF00);
        draw_string(280, 396, "[ENTER] Zatwierdz   [ESC] Anuluj", 0x00CCCCCC);
        char k = 0; while ((k = sh_get_char()) == 0);
        if (k == 27) return 0;
        if (k == 10 || k == 13) return 1;
        if (k == 8 && len > 0) buf[--len] = 0;
        else if (len < max_len - 1 && k >= 32 && k <= 126) { buf[len++] = k; buf[len] = 0; }
    }
}

void lotos_chat_app(void)
{
    if (!framebuffer) return;
    if (net_lan_init() && net_link_up()) {
        if (!net_ip_configured) net_dhcp_discover();
        net_nat_open_port(CHAT_UDP_PORT);
    }
    if (chat_line_cnt == 0)
        chat_push_line("[SYSTEM] ", "", "Witaj w LOTOS Chat! Wpisz wiadomosc i nacisnij ENTER.", 0x00FFFF00);

    char input[96] = "";
    int ilen = 0, ping_cd = 0, dirty = 1;

    while (1) {
        if (ping_cd == 0) chat_send_pkt(3, "");
        ping_cd = (ping_cd + 1) % 60;
        if (chat_poll_net()) dirty = 1;

        if (dirty) {
            dirty = 0;
            tex2d_cls(0x000A0F1C);
            tex2d_rect(0, 0, 1024, 36, 0x00004488);
            char my_ip_s[20]; net_format_ip(net_public_ip_ok ? net_public_ip : net_my_ip, my_ip_s);
            draw_string(16, 10, "LOTOS CHAT SIECIOWY (LAN + IPv4 UDP 7788) | TWOJE IP:", 0x00FFFF00);
            draw_string(445, 10, my_ip_s, 0x0000FF00);
            draw_string(620, 10, "NICK:", 0x0000FFFF);
            draw_string(668, 10, chat_my_nick, 0x00FFFFFF);

            // Okno wiadomosci (lewa strona x=16..740, y=48..668)
            tex2d_rect(16, 48, 724, 620, 0x0010182A);
            draw_string(28, 56, chat_priv_mode ? "KANAL: ROZMOWA PRYWATNA (IP)" : "KANAL: #OGOLNY (WSZYSCY W SIECI)", chat_priv_mode ? 0x00FF66FF : 0x0000FF88);
            tex2d_rect(16, 76, 724, 2, 0x0024385A);

            for (int i = 0; i < chat_line_cnt; i++)
                draw_string(28, 90 + i * 31, chat_lines[i], chat_line_cols[i]);

            // Panel osob online po prawej (x=754..1008, y=48..668)
            tex2d_rect(754, 48, 254, 620, 0x00121C30);
            draw_string(768, 56, "UZYTKOWNICY ONLINE:", 0x00FFFF00);
            tex2d_rect(754, 76, 254, 2, 0x0024385A);

            int py = 90;
            for (int i = 0; i < CHAT_MAX_PEERS; i++) {
                if (!chat_peers[i].active) continue;
                char pip[20]; net_format_ip(chat_peers[i].ip, pip);
                draw_string(768, py, "*", 0x0000FF00);
                draw_string(782, py, chat_peers[i].nick, 0x00FFFFFF);
                draw_string(782, py + 16, pip, 0x0000FFFF);
                py += 44;
            }
            if (py == 90) draw_string(768, 96, "(brak innych osob)", 0x00667788);

            draw_string(768, 550, "SKROTY:", 0x00FFFF00);
            draw_string(768, 574, "[F1] Zmien Nick", 0x00CCCCCC);
            draw_string(768, 596, "[F2] Dodaj IP znajomego", 0x00CCCCCC);
            draw_string(768, 618, "[F3] Tryb Ogolny/Pryw.", 0x00CCCCCC);
            draw_string(768, 640, "[ESC] Wyjdz z czatu", 0x00FF6666);

            // Pole wpisywania wiadomosci na dole (y=680..726)
            tex2d_rect(16, 680, 992, 46, 0x0018243C);
            tex2d_rect(16, 680, 992, 2, 0x0000FFFF);
            draw_string(28, 696, ">", 0x00FFFF00);
            draw_string(46, 696, input, 0x00FFFFFF);
            draw_string(46 + ilen * 8, 696, "_", 0x0000FF00);

            tex2d_rect(0, 740, 1024, 28, 0x00141C2E);
            draw_string(16, 748, "Wpisz wiadomosc i wcisnij [ENTER] | [F1] Nick | [F2] Dodaj IP routera | [F3] Ogolny/Pryw.", 0x0000FFFF);
        }

        char k = sh_get_char();
        if (k == 0) { kernel_delay_ms(16); continue; }
        dirty = 1;
        if (k == 27) { sh_render_screen(1); return; }
        if (k == 0x15) { chat_prompt_box("WPISZ SWOJ NICK:", chat_my_nick, 16); }
        else if (k == 0x16) {
            static char ip_in[20] = "10.0.2.2";
            if (chat_prompt_box("DODAJ ADRES IPv4 ZNAJOMEGO:", ip_in, 20) && net_parse_ipv4(ip_in, chat_target_ip)) {
                chat_update_peer("ZNAJOMY_WAN", chat_target_ip);
                chat_priv_mode = 1;
                chat_push_line("[SYSTEM] ", "", "Dodano adres IP znajomego (tryb prywatny).", 0x0000FF88);
            }
        }
        else if (k == 0x17) { chat_priv_mode = !chat_priv_mode; }
        else if (k == 8 && ilen > 0) { input[--ilen] = 0; }
        else if ((k == 10 || k == 13) && ilen > 0) {
            chat_send_pkt(chat_priv_mode ? 2 : 1, input);
chat_push_line(chat_priv_mode ? "[JA -> PRYW] " : "[JA] ", chat_my_nick, input, 0x0000FF00);
ilen = 0; input[0] = 0;
}
else if (k >= 32 && k <= 126 && ilen < 90) { input[ilen++] = k; input[ilen] = 0; }
}
}
#endif
