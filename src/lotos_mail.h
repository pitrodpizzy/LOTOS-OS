#ifndef LOTOS_MAIL_H
#define LOTOS_MAIL_H

#include "tex2d_engine.h"
#include "net_stack.h"

void sh_render_screen(int force_full);
void kernel_delay_ms(unsigned int ms);

#define MAIL_UDP_PORT 7795
#define MAIL_MAX_INBOX 16
#define MAIL_MAX_CONTACTS 12
#define MAIL_MAX_ATT 16384

typedef struct {
    char name[16];
    char addr[24];
} MailContact;

typedef struct {
    uint8_t used;
    uint8_t unread;
    char from[24];
    char subject[32];
    char body[160];
    char att_name[16];
    uint16_t att_size;
} MailMsgMeta;

typedef struct {
    char magic[4]; // "LML1"
    uint8_t ptype; // 1=MSG, 2=ATT_CHUNK
    uint16_t seq;
    uint16_t total;
    char from[24];
    char subject[32];
    char body[160];
    char att_name[16];
    uint16_t att_size;
    uint8_t chunk[512];
} __attribute__((packed)) MailNetPkt;

static MailContact mail_contacts[MAIL_MAX_CONTACTS];
static MailMsgMeta mail_inbox[MAIL_MAX_INBOX];
static uint8_t mail_att_store[MAIL_MAX_INBOX][MAIL_MAX_ATT];
static char mail_my_addr[24] = "piotr@lotos.os";
static int mail_loaded = 0;

static void ml_strcpy(char* d, const char* s, int max)
{
    int i = 0;
    while (s[i] && i < max - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}

static void ml_num_str(int v, char out[12])
{
    int l = 0;
    if (v < 0) v = 0;
    if (v == 0) out[l++] = '0';
    else while (v > 0 && l < 10) { out[l++] = (char)('0' + (v % 10)); v /= 10; }
    for (int i = 0; i < l / 2; i++) { char t = out[i]; out[i] = out[l - 1 - i]; out[l - 1 - i] = t; }
    out[l] = 0;
}

static void mail_save_storage(void)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    fat32_write_file(&global_vol, "CONTACTS.DAT", (const unsigned char*)mail_contacts, sizeof(mail_contacts));
    fat32_write_file(&global_vol, "MAILBOX.DAT", (const unsigned char*)mail_inbox, sizeof(mail_inbox));
}

static void mail_load_storage(void)
{
    if (mail_loaded) return;
    mail_loaded = 1;
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    unsigned int sz = 0;
    if (!fat32_read_file(&global_vol, "CONTACTS.DAT", (unsigned char*)mail_contacts, sizeof(mail_contacts), &sz) || sz < sizeof(mail_contacts))
    {
        for (int i = 0; i < MAIL_MAX_CONTACTS; i++) { mail_contacts[i].name[0] = 0; mail_contacts[i].addr[0] = 0; }
        ml_strcpy(mail_contacts[0].name, "QEMU_HOST", 16);
        ml_strcpy(mail_contacts[0].addr, "10.0.2.2", 24);
        ml_strcpy(mail_contacts[1].name, "LAN_BROADCAST", 16);
        ml_strcpy(mail_contacts[1].addr, "255.255.255.255", 24);
    }
    if (!fat32_read_file(&global_vol, "MAILBOX.DAT", (unsigned char*)mail_inbox, sizeof(mail_inbox), &sz) || sz < sizeof(mail_inbox))
    {
        for (int i = 0; i < MAIL_MAX_INBOX; i++) mail_inbox[i].used = 0;
        mail_inbox[0].used = 1; mail_inbox[0].unread = 1;
        ml_strcpy(mail_inbox[0].from, "system@lotos.os", 24);
        ml_strcpy(mail_inbox[0].subject, "Witaj w LOTOS Mail!", 32);
        ml_strcpy(mail_inbox[0].body, "Mozesz wysylac wiadomosci i pliki z C: na dowolny adres IPv4 lub w sieci LAN.", 160);
        mail_inbox[0].att_name[0] = 0; mail_inbox[0].att_size = 0;
    }
}

static int mail_prompt_line(const char* title, char* buf, int max_len)
{
    int len = 0;
    while (buf[len] && len < max_len - 1) len++;
    while (1)
    {
        tex2d_rect(220, 290, 584, 130, 0x00142038);
        tex2d_rect(220, 290, 584, 28, 0x000055AA);
        draw_string(235, 296, title, 0x00FFFF00);
        tex2d_rect(235, 336, 550, 32, 0x00081020);
        draw_string(245, 344, buf, 0x0000FF00);
        draw_string(235, 388, "[ENTER] Zatwierdz   [BACKSPACE] Usun   [ESC] Anuluj", 0x00CCCCCC);

        char k = 0; while ((k = sh_get_char()) == 0);
        if (k == 27) return 0;
        if (k == 10 || k == 13) return 1;
        if (k == 8 && len > 0) buf[--len] = 0;
        else if (len < max_len - 1 && k >= 32 && k <= 126) { buf[len++] = k; buf[len] = 0; }
    }
}

static void mail_send_packet_raw(const uint8_t dst_ip[4], const MailNetPkt* pkt)
{
    uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    net_send_raw_eth(bcast, 0x88B9, pkt, sizeof(MailNetPkt));
    udp_send(MAIL_UDP_PORT, dst_ip, MAIL_UDP_PORT, pkt, sizeof(MailNetPkt));
}

static int mail_poll_incoming(void)
{
    uint8_t smac[6]; uint16_t et = 0;
    static uint8_t raw[1520];
    uint16_t rlen = net_recv_raw_eth(smac, &et, raw, 1500);
    if (rlen == 0) return 0;
    if (et == ETH_TYPE_ARP) { arp_handle_incoming(raw, rlen); return 0; }

    const MailNetPkt* p = 0;
    if (et == 0x88B9 && rlen >= sizeof(MailNetPkt)) p = (const MailNetPkt*)raw;
    else if (et == ETH_TYPE_IPV4 && rlen >= 28 + sizeof(MailNetPkt) && raw[9] == IP_PROTO_UDP)
    {
        uint8_t ihl = (uint8_t)((raw[0] & 0x0F) * 4);
        uint16_t dp = ((uint16_t)raw[ihl + 2] << 8) | raw[ihl + 3];
        if (dp == MAIL_UDP_PORT && rlen >= ihl + 8 + sizeof(MailNetPkt))
            p = (const MailNetPkt*)&raw[ihl + 8];
    }
    if (!p || p->magic[0] != 'L' || p->magic[1] != 'M' || p->magic[2] != 'L' || p->magic[3] != '1') return 0;

    int slot = -1;
    for (int i = 0; i < MAIL_MAX_INBOX; i++)
        if (mail_inbox[i].used && mail_inbox[i].att_size == p->att_size && p->att_size > 0)
        {
            int same = 1;
            for (int k = 0; k < 16; k++) if (mail_inbox[i].att_name[k] != p->att_name[k]) same = 0;
            if (same) { slot = i; break; }
        }
    if (slot == -1)
    {
        for (int i = 0; i < MAIL_MAX_INBOX; i++) if (!mail_inbox[i].used) { slot = i; break; }
        if (slot == -1)
        {
            for (int i = MAIL_MAX_INBOX - 1; i > 0; i--)
            {
                mail_inbox[i] = mail_inbox[i - 1];
                for (int b = 0; b < MAIL_MAX_ATT; b++) mail_att_store[i][b] = mail_att_store[i - 1][b];
            }
            slot = 0;
        }
        mail_inbox[slot].used = 1;
        mail_inbox[slot].unread = 1;
        ml_strcpy(mail_inbox[slot].from, p->from, 24);
        ml_strcpy(mail_inbox[slot].subject, p->subject, 32);
        ml_strcpy(mail_inbox[slot].body, p->body, 160);
        ml_strcpy(mail_inbox[slot].att_name, p->att_name, 16);
        mail_inbox[slot].att_size = p->att_size > MAIL_MAX_ATT ? MAIL_MAX_ATT : p->att_size;
    }
    if (p->ptype == 2 && p->att_size > 0)
    {
        uint32_t off = (uint32_t)p->seq * 512U;
        for (uint32_t i = 0; i < 512 && off + i < mail_inbox[slot].att_size; i++)
            mail_att_store[slot][off + i] = p->chunk[i];
    }
    mail_save_storage();
    return 1;
}

static void mail_compose_ui(const char* preset_addr)
{
    static char to_ip_str[24] = "10.0.2.2";
    static char subj[32] = "Wiadomosc z LOTOS OS";
    static char body[160] = "Czesc! Wysylam wiadomosc z mojego systemu operacyjnego.";
    static char att_fn[16] = "";
    static uint8_t att_data[MAIL_MAX_ATT];
    unsigned int att_sz = 0;
    if (preset_addr && preset_addr[0]) ml_strcpy(to_ip_str, preset_addr, 24);

    int sel = 0;
    const char* status = "[W/S] Pole | [ENTER] Edytuj/Wybierz | [F2] WYSLIJ E-MAIL + PLIK | [ESC] Anuluj";
    while (1)
    {
        tex2d_cls(0x000A1020);
        tex2d_rect(0, 0, 1024, 34, 0x00004488);
        draw_string(16, 9, "LOTOS MAIL - NOWA WIADOMOSC I ZALACZNIK PLIKU | [F2] WYSLIJ", 0x00FFFF00);

        const char* lbls[6] = {
            "1. ADRES IP ODBIORCY:",
            "2. WYBIERZ Z KSIAZKI ADRESOWEJ",
            "3. TEMAT WIADOMOSCI:",
            "4. TRESC WIADOMOSCI:",
            "5. ZALACZ PLIK Z DYSKU C:",
            "6. >>> WYSLIJ WIADOMOSC TERAZ <<<"
        };
        for (int i = 0; i < 6; i++)
        {
            int ry = 64 + i * 54;
            tex2d_rect(32, ry, 960, 42, (i == sel) ? 0x001E3F7A : 0x00121A2E);
            draw_string(46, ry + 13, lbls[i], (i == sel) ? 0x00FFFF00 : 0x0000FFFF);
            if (i == 0) draw_string(310, ry + 13, to_ip_str, 0x0000FF00);
            if (i == 2) draw_string(310, ry + 13, subj, 0x00FFFFFF);
            if (i == 3) { char short_b[54]; ml_strcpy(short_b, body, 54); draw_string(310, ry + 13, short_b, 0x00CCCCCC); }
            if (i == 4) draw_string(310, ry + 13, att_sz > 0 ? att_fn : "(brak zalacznika)", att_sz > 0 ? 0x0000FF00 : 0x00888888);
        }
        tex2d_rect(0, 736, 1024, 32, 0x00182438);
        draw_string(16, 744, status, 0x0000FFFF);

        char k = 0; while ((k = sh_get_char()) == 0);
        if (k == 27) return;
        if ((k == 'w' || k == 'W' || k == 0x11)) sel = (sel + 5) % 6;
        if ((k == 's' || k == 'S' || k == 0x12)) sel = (sel + 1) % 6;
        if (k == 10 || k == 13 || k == ' ')
        {
            if (sel == 0) mail_prompt_line("WPISZ ADRES IPv4 ODBIORCY (np. 10.0.2.2):", to_ip_str, 24);
            else if (sel == 1)
            {
                const char* c_opts[MAIL_MAX_CONTACTS];
                int c_map[MAIL_MAX_CONTACTS], c_cnt = 0;
                for (int c = 0; c < MAIL_MAX_CONTACTS; c++)
                    if (mail_contacts[c].name[0]) { c_opts[c_cnt] = mail_contacts[c].addr; c_map[c_cnt] = c; c_cnt++; }
                if (c_cnt > 0)
                {
                    int cs = 0;
                    if (tex_window_dialog("WYBIERZ ADRES Z KSIAZKI ADRESOWEJ", c_opts, 0, c_cnt, &cs) == 1)
                        ml_strcpy(to_ip_str, mail_contacts[c_map[cs]].addr, 24);
                }
            }
            else if (sel == 2) mail_prompt_line("WPISZ TEMAT WIADOMOSCI:", subj, 32);
            else if (sel == 3) mail_prompt_line("WPISZ TRESC WIADOMOSCI:", body, 160);
            else if (sel == 4)
            {
                if (fs_file_dialog(0, "WYBIERZ PLIK DO WYSLANIA MAILEM", att_fn))
                {
                    if (!fat32_read_file(&global_vol, att_fn, att_data, MAIL_MAX_ATT, &att_sz))
                    { att_sz = 0; status = "BLAD odczytu pliku z dysku!"; }
else status = "Zalaczono plik! Gotowy do wyslania.";
}
}
else if (sel == 5) k = 0x16;
}
if (k == 0x16)
{
uint8_t dst_ip[4] = {255, 255, 255, 255};
if (!net_parse_ipv4(to_ip_str, dst_ip)) { status = "BLAD: Niepoprawny adres IPv4 odbiorcy!"; continue; }
if (!net_lan_init() || !net_link_up()) { status = "BLAD: Brak karty sieciowej lub kabla LAN!"; continue; }
static MailNetPkt pkt;
pkt.magic[0] = 'L'; pkt.magic[1] = 'M'; pkt.magic[2] = 'L'; pkt.magic[3] = '1';
ml_strcpy(pkt.from, mail_my_addr, 24);
ml_strcpy(pkt.subject, subj, 32);
ml_strcpy(pkt.body, body, 160);
ml_strcpy(pkt.att_name, att_sz > 0 ? att_fn : "", 16);
pkt.att_size = (uint16_t)att_sz;
if (att_sz == 0)
{
pkt.ptype = 1; pkt.seq = 0; pkt.total = 1;
for (int r = 0; r < 2; r++) { mail_send_packet_raw(dst_ip, &pkt); kernel_delay_ms(10); }
}
else
{
uint16_t chunks = (uint16_t)((att_sz + 511) / 512);
for (uint16_t c = 0; c < chunks; c++)
{
pkt.ptype = 2; pkt.seq = c; pkt.total = chunks;
for (int b = 0; b < 512; b++)
pkt.chunk[b] = (c * 512 + b < (int)att_sz) ? att_data[c * 512 + b] : 0;
mail_send_packet_raw(dst_ip, &pkt);
kernel_delay_ms(12);
}
}
status = "SUKCES! Wyslano wiadomosc pocztowa przez siec!";
}
}
}
static void mail_contacts_ui(void)
{
int sel = 0;
const char* status = "[N] Dodaj nowy kontakt | [D] Usun | [ENTER] Napisz maila | [ESC] Powrot";
while (1)
{
tex2d_cls(0x000A1020);
tex2d_rect(0, 0, 1024, 34, 0x00004488);
draw_string(16, 9, "LOTOS MAIL - KSIAZKA ADRESOWA (ZAPISYWANA NA DYSKU FAT32)", 0x00FFFF00);
for (int i = 0; i < MAIL_MAX_CONTACTS; i++)
{
int ry = 54 + i * 48;
tex2d_rect(40, ry, 944, 38, (i == sel) ? 0x001E3F7A : 0x00121A2E);
if (mail_contacts[i].name[0])
{
draw_string(56, ry + 11, mail_contacts[i].name, 0x0000FFFF);
draw_string(300, ry + 11, mail_contacts[i].addr, 0x0000FF00);
}
else draw_string(56, ry + 11, "(wolny wpis)", 0x00556677);
}
tex2d_rect(0, 736, 1024, 32, 0x00182438);
draw_string(16, 744, status, 0x0000FFFF);
char k = 0; while ((k = sh_get_char()) == 0);
if (k == 27) return;
if ((k == 'w' || k == 'W' || k == 0x11)) sel = (sel + MAIL_MAX_CONTACTS - 1) % MAIL_MAX_CONTACTS;
if ((k == 's' || k == 'S' || k == 0x12)) sel = (sel + 1) % MAIL_MAX_CONTACTS;
if (k == 'n' || k == 'N')
{
char nm[16] = "", ad[24] = "192.168.1.";
if (mail_prompt_line("NAZWA KONTAKTU (np. KOLEGA):", nm, 16) && nm[0] &&
mail_prompt_line("ADRES IPv4 KONTAKTU:", ad, 24) && ad[0])
{
ml_strcpy(mail_contacts[sel].name, nm, 16);
ml_strcpy(mail_contacts[sel].addr, ad, 24);
mail_save_storage();
status = "Zapisano kontakt na dysku FAT32!";
}
}
else if (k == 'd' || k == 'D')
{
mail_contacts[sel].name[0] = 0; mail_contacts[sel].addr[0] = 0;
mail_save_storage();
status = "Usunieto kontakt.";
}
else if ((k == 10 || k == 13 || k == ' ') && mail_contacts[sel].addr[0])
{
mail_compose_ui(mail_contacts[sel].addr);
return;
}
}
}
void lotos_mail_app(void)
{
mail_load_storage();
if (net_lan_init() && net_link_up() && !net_ip_configured) net_dhcp_discover();
int sel = 0;
const char* status = "[N] Nowy Mail | [K] Ksiazka Adresowa | [ENTER] Otworz | [Z] Zapisz zalacznik | [D] Usun | [ESC] Wyjdz";
int dirty = 1;
while (1)
{
if (mail_poll_incoming()) { status = "ODEBRANO NOWA WIADOMOSC POCZTOWA!"; dirty = 1; }
if (dirty)
{
dirty = 0;
tex2d_cls(0x000A1020);
tex2d_rect(0, 0, 1024, 34, 0x00004488);
char my_ip_s[20]; net_format_ip(net_my_ip, my_ip_s);
draw_string(16, 9, "LOTOS MAIL - SKRZYNKA ODBIORCZA (UDP 7795) | TWOJE IP:", 0x00FFFF00);
draw_string(465, 9, my_ip_s, 0x0000FF00);
tex2d_rect(24, 44, 976, 30, 0x00182438);
draw_string(36, 52, "[N] NOWA WIADOMOSC   |   [K] KSIAZKA ADRESOWA   |   [I] ZMIEN MOJ ADRES   |   [ESC] WYJSCIE", 0x0000FFFF);
for (int i = 0; i < 10; i++)
{
int ry = 84 + i * 38;
tex2d_rect(24, ry, 976, 32, (i == sel) ? 0x001E3F7A : 0x0010182A);
if (mail_inbox[i].used)
{
draw_string(36, ry + 9, mail_inbox[i].unread ? "[NEW]" : "[OK] ", mail_inbox[i].unread ? 0x0000FF00 : 0x00778899);
draw_string(92, ry + 9, mail_inbox[i].from, 0x0000FFFF);
draw_string(310, ry + 9, mail_inbox[i].subject, 0x00FFFFFF);
if (mail_inbox[i].att_size > 0)
draw_string(780, ry + 9, mail_inbox[i].att_name, 0x00FFFF00);
}
else draw_string(36, ry + 9, "(puste miejsce w skrzynce)", 0x00445566);
}
// Podglad wybranej wiadomosci na dole ekranu
tex2d_rect(24, 476, 976, 240, 0x00121A2E);
tex2d_rect(24, 476, 976, 26, 0x00223355);
draw_string(36, 482, "PODGLAD WIADOMOSCI:", 0x00FFFF00);
if (mail_inbox[sel].used)
{
draw_string(36, 514, "OD:", 0x0000FFFF); draw_string(80, 514, mail_inbox[sel].from, 0x0000FF00);
draw_string(350, 514, "TEMAT:", 0x0000FFFF); draw_string(410, 514, mail_inbox[sel].subject, 0x00FFFFFF);
char line1[80], line2[80];
ml_strcpy(line1, mail_inbox[sel].body, 78);
draw_string(36, 548, line1, 0x00EEEEEE);
int blen = 0; while (mail_inbox[sel].body[blen]) blen++;
if (blen > 77) { ml_strcpy(line2, mail_inbox[sel].body + 77, 78); draw_string(36, 572, line2, 0x00EEEEEE); }
if (mail_inbox[sel].att_size > 0)
{
char szb[12]; ml_num_str(mail_inbox[sel].att_size, szb);
draw_string(36, 630, "ZALACZNIK:", 0x00FFAA00);
draw_string(130, 630, mail_inbox[sel].att_name, 0x0000FF00);
draw_string(280, 630, szb, 0x00FFFFFF);
draw_string(340, 630, "B  -> Nacisnij [Z], aby zapisac na dysk C:!", 0x00FFFF00);
}
}
tex2d_rect(0, 736, 1024, 32, 0x00182438);
draw_string(16, 744, status, 0x0000FFFF);
}
char k = sh_get_char();
if (k == 0) { kernel_delay_ms(15); continue; }
dirty = 1;
if (k == 27) { sh_render_screen(1); return; }
if ((k == 'w' || k == 'W' || k == 0x11)) sel = (sel + 9) % 10;
if ((k == 's' || k == 'S' || k == 0x12)) sel = (sel + 1) % 10;
if (k == 10 || k == 13 || k == ' ') { if (mail_inbox[sel].used) { mail_inbox[sel].unread = 0; mail_save_storage(); } }
if (k == 'n' || k == 'N') mail_compose_ui(0);
if (k == 'k' || k == 'K') mail_contacts_ui();
if (k == 'i' || k == 'I') mail_prompt_line("TWOJ IDENTYFIKATOR NADAWCY:", mail_my_addr, 24);
if ((k == 'z' || k == 'Z') && mail_inbox[sel].used && mail_inbox[sel].att_size > 0)
{
if (fat32_write_file(&global_vol, mail_inbox[sel].att_name, mail_att_store[sel], mail_inbox[sel].att_size))
status = "SUKCES! Zapisano zalacznik na dysku C:!";
else status = "BLAD zapisu zalacznika na dysk!";
}
if ((k == 'd' || k == 'D') && mail_inbox[sel].used)
{
mail_inbox[sel].used = 0; mail_save_storage(); status = "Usunieto wiadomosc ze skrzynki.";
}
}
}
#endif
