#ifndef NET_STACK_H
#define NET_STACK_H

#include "net_lan.h"

void kernel_delay_ms(unsigned int ms);

#define ETH_TYPE_IPV4 0x0800
#define ETH_TYPE_ARP  0x0806

#define IP_PROTO_ICMP 1
#define IP_PROTO_UDP  17

static uint8_t net_my_ip[4]      = {10, 0, 2, 15};
static uint8_t net_subnet[4]     = {255, 255, 255, 0};
static uint8_t net_gateway_ip[4] = {10, 0, 2, 2};
static uint8_t net_dns_ip[4]     = {10, 0, 2, 3};
static int     net_ip_configured = 0;

typedef struct {
    uint8_t valid;
    uint8_t ip[4];
    uint8_t mac[6];
} ArpEntry;

static ArpEntry arp_cache[16];
static uint16_t ip_id_counter = 1;

static uint16_t net_checksum(const void* data, int len)
{
    const uint8_t* p = (const uint8_t*)data;
    uint32_t sum = 0;
    for (int i = 0; i + 1 < len; i += 2)
        sum += ((uint32_t)p[i] << 8) | p[i + 1];
    if (len & 1)
        sum += ((uint32_t)p[len - 1] << 8);
    while (sum >> 16)
        sum = (sum & 0xFFFFU) + (sum >> 16);
    return (uint16_t)(~sum);
}

static int ip_eq(const uint8_t a[4], const uint8_t b[4])
{
    return (a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3]);
}

static void arp_store(const uint8_t ip[4], const uint8_t mac[6])
{
    for (int i = 0; i < 16; i++)
    {
        if (arp_cache[i].valid && ip_eq(arp_cache[i].ip, ip))
        {
            for (int m = 0; m < 6; m++) arp_cache[i].mac[m] = mac[m];
            return;
        }
    }
    for (int i = 0; i < 16; i++)
    {
        if (!arp_cache[i].valid)
        {
            arp_cache[i].valid = 1;
            for (int k = 0; k < 4; k++) arp_cache[i].ip[k] = ip[k];
            for (int m = 0; m < 6; m++) arp_cache[i].mac[m] = mac[m];
            return;
        }
    }
}

static int arp_lookup(const uint8_t ip[4], uint8_t out_mac[6])
{
    for (int i = 0; i < 16; i++)
    {
        if (arp_cache[i].valid && ip_eq(arp_cache[i].ip, ip))
        {
            for (int m = 0; m < 6; m++) out_mac[m] = arp_cache[i].mac[m];
            return 1;
        }
    }
    return 0;
}

static void arp_send_packet(uint16_t opcode, const uint8_t target_mac[6], const uint8_t target_ip[4])
{
    uint8_t arp[28];
    arp[0] = 0x00; arp[1] = 0x01;
    arp[2] = 0x08; arp[3] = 0x00;
    arp[4] = 6; arp[5] = 4;
    arp[6] = (uint8_t)(opcode >> 8);
    arp[7] = (uint8_t)(opcode & 0xFF);
    for (int i = 0; i < 6; i++) arp[8 + i] = net_mac[i];
    for (int i = 0; i < 4; i++) arp[14 + i] = net_my_ip[i];
    for (int i = 0; i < 6; i++) arp[18 + i] = target_mac[i];
    for (int i = 0; i < 4; i++) arp[24 + i] = target_ip[i];

    uint8_t eth_dst[6];
    if (opcode == 1) { for (int i = 0; i < 6; i++) eth_dst[i] = 0xFF; }
    else             { for (int i = 0; i < 6; i++) eth_dst[i] = target_mac[i]; }

    net_send_raw_eth(eth_dst, ETH_TYPE_ARP, arp, 28);
}

static void arp_handle_incoming(const uint8_t* arp, uint16_t len)
{
    if (len < 28) return;
    uint16_t op = ((uint16_t)arp[6] << 8) | arp[7];
    const uint8_t* sha = &arp[8];
    const uint8_t* spa = &arp[14];
    const uint8_t* tpa = &arp[24];

    arp_store(spa, sha);
    if (op == 1 && ip_eq(tpa, net_my_ip))
        arp_send_packet(2, sha, spa);
}

static int net_resolve_next_hop_mac(const uint8_t dst_ip[4], uint8_t out_mac[6])
{
    if (dst_ip[0] == 255 && dst_ip[1] == 255 && dst_ip[2] == 255 && dst_ip[3] == 255)
    {
        for (int i = 0; i < 6; i++) out_mac[i] = 0xFF;
        return 1;
    }

    uint8_t hop_ip[4];
    int same_subnet = 1;
    for (int i = 0; i < 4; i++)
        if ((dst_ip[i] & net_subnet[i]) != (net_my_ip[i] & net_subnet[i])) same_subnet = 0;

    for (int i = 0; i < 4; i++)
        hop_ip[i] = same_subnet ? dst_ip[i] : net_gateway_ip[i];

    if (arp_lookup(hop_ip, out_mac)) return 1;

    uint8_t zero_mac[6] = {0, 0, 0, 0, 0, 0};
    for (int attempt = 0; attempt < 3; attempt++)
    {
        arp_send_packet(1, zero_mac, hop_ip);
        for (int wait = 0; wait < 25; wait++)
        {
            uint8_t smac[6]; uint16_t etype = 0;
            static uint8_t tmp[1520];
            uint16_t rlen = net_recv_raw_eth(smac, &etype, tmp, 1500);
            if (rlen > 0 && etype == ETH_TYPE_ARP)
                arp_handle_incoming(tmp, rlen);
            if (arp_lookup(hop_ip, out_mac)) return 1;
            kernel_delay_ms(4);
        }
    }
    return 0;
}

static int ipv4_send_from(const uint8_t src_ip[4], const uint8_t dst_ip[4], uint8_t proto, const void* payload, uint16_t payload_len)
{
    if (!net_lan_init() || !net_link_up()) return 0;
    if (payload_len > 1440) payload_len = 1440;

    uint8_t dst_mac[6];
    if (!net_resolve_next_hop_mac(dst_ip, dst_mac)) return 0;

    static uint8_t pkt[1500];
    uint16_t total_len = (uint16_t)(20 + payload_len);

    pkt[0] = 0x45;
    pkt[1] = 0x00;
    pkt[2] = (uint8_t)(total_len >> 8);
    pkt[3] = (uint8_t)(total_len & 0xFF);
    pkt[4] = (uint8_t)(ip_id_counter >> 8);
    pkt[5] = (uint8_t)(ip_id_counter & 0xFF);
    ip_id_counter++;
    pkt[6] = 0x40;
    pkt[7] = 0x00;
    pkt[8] = 64;
    pkt[9] = proto;
    pkt[10] = 0; pkt[11] = 0;
    for (int i = 0; i < 4; i++) pkt[12 + i] = src_ip[i];
    for (int i = 0; i < 4; i++) pkt[16 + i] = dst_ip[i];

    uint16_t csum = net_checksum(pkt, 20);
    pkt[10] = (uint8_t)(csum >> 8);
    pkt[11] = (uint8_t)(csum & 0xFF);

    const uint8_t* src = (const uint8_t*)payload;
    for (uint16_t i = 0; i < payload_len; i++) pkt[20 + i] = src[i];

    return net_send_raw_eth(dst_mac, ETH_TYPE_IPV4, pkt, total_len);
}

static int ipv4_send(const uint8_t dst_ip[4], uint8_t proto, const void* payload, uint16_t payload_len)
{
    return ipv4_send_from(net_my_ip, dst_ip, proto, payload, payload_len);
}

// ================= WARSTWA UDP (PORTY INTERNETOWE) =================
static int udp_send_from(const uint8_t src_ip[4], uint16_t src_port, const uint8_t dst_ip[4], uint16_t dst_port, const void* data, uint16_t len)
{
    if (len > 1400) len = 1400;
    static uint8_t ubuf[1420];
    uint16_t ulen = (uint16_t)(8 + len);

    ubuf[0] = (uint8_t)(src_port >> 8);
    ubuf[1] = (uint8_t)(src_port & 0xFF);
    ubuf[2] = (uint8_t)(dst_port >> 8);
    ubuf[3] = (uint8_t)(dst_port & 0xFF);
    ubuf[4] = (uint8_t)(ulen >> 8);
    ubuf[5] = (uint8_t)(ulen & 0xFF);
    ubuf[6] = 0; // Suma kontrolna UDP opcjonalna w IPv4 (0 = brak)
    ubuf[7] = 0;

    const uint8_t* src = (const uint8_t*)data;
    for (uint16_t i = 0; i < len; i++) ubuf[8 + i] = src[i];

    return ipv4_send_from(src_ip, dst_ip, IP_PROTO_UDP, ubuf, ulen);
}

static int udp_send(uint16_t src_port, const uint8_t dst_ip[4], uint16_t dst_port, const void* data, uint16_t len)
{
    return udp_send_from(net_my_ip, src_port, dst_ip, dst_port, data, len);
}

// Odbiera pakiety z sieci, automatycznie odpowiada na ARP i ICMP Echo (Ping) oraz filtruje pakiety UDP na wskazany port!
static int udp_recv(uint16_t listen_port, uint8_t out_src_ip[4], uint16_t* out_src_port, uint8_t* out_data, uint16_t max_len, uint16_t* out_len)
{
    if (!net_ready && !net_lan_init()) return 0;

    for (int poll = 0; poll < 16; poll++)
    {
        uint8_t smac[6]; uint16_t etype = 0;
        static uint8_t frame[1520];
        uint16_t flen = net_recv_raw_eth(smac, &etype, frame, 1500);
        if (flen == 0) return 0;

        if (etype == ETH_TYPE_ARP)
        {
            arp_handle_incoming(frame, flen);
            continue;
        }
        if (etype != ETH_TYPE_IPV4 || flen < 20) continue;

        uint8_t ihl = (uint8_t)((frame[0] & 0x0F) * 4);
        if (ihl < 20 || flen < ihl) continue;

        uint8_t proto = frame[9];
        const uint8_t* sip = &frame[12];
        const uint8_t* dip = &frame[16];
        arp_store(sip, smac);

        // Automatyczna odpowiedz na przychodzacy PING (ICMP Echo Request type=8 -> Reply type=0)
        if (proto == IP_PROTO_ICMP && ip_eq(dip, net_my_ip) && flen >= ihl + 8)
        {
            uint8_t* icmp = &frame[ihl];
            uint16_t icmp_len = (uint16_t)(flen - ihl);
            if (icmp[0] == 8)
            {
                icmp[0] = 0;
                icmp[2] = 0; icmp[3] = 0;
                uint16_t cs = net_checksum(icmp, icmp_len);
                icmp[2] = (uint8_t)(cs >> 8);
                icmp[3] = (uint8_t)(cs & 0xFF);
                ipv4_send(sip, IP_PROTO_ICMP, icmp, icmp_len);
            }
            continue;
        }

        if (proto == IP_PROTO_UDP && flen >= ihl + 8)
        {
            const uint8_t* udp = &frame[ihl];
            uint16_t sport = ((uint16_t)udp[0] << 8) | udp[1];
            uint16_t dport = ((uint16_t)udp[2] << 8) | udp[3];
            uint16_t ulen  = ((uint16_t)udp[4] << 8) | udp[5];

            if (listen_port == 0 || dport == listen_port)
            {
                if (ulen < 8 || ihl + ulen > flen) continue;
                uint16_t dlen = (uint16_t)(ulen - 8);
                if (dlen > max_len) dlen = max_len;
                for (int i = 0; i < 4; i++) out_src_ip[i] = sip[i];
                if (out_src_port) *out_src_port = sport;
                for (uint16_t i = 0; i < dlen; i++) out_data[i] = udp[8 + i];
                if (out_len) *out_len = dlen;
                return 1;
            }
        }
    }
    return 0;
}

// ================= PARSER ADRESOW IP + KOMENDY DHCP / PING / IPCONFIG =================
static int net_parse_ipv4(const char* str, uint8_t out_ip[4])
{
    while (*str == ' ') str++;
    int idx = 0, val = 0, digits = 0;
    while (*str && *str != ' ')
    {
        char c = *str++;
        if (c >= '0' && c <= '9')
        {
            val = val * 10 + (c - '0');
            if (val > 255) return 0;
            digits++;
        }
        else if (c == '.')
        {
            if (digits == 0 || idx >= 3) return 0;
            out_ip[idx++] = (uint8_t)val;
            val = 0; digits = 0;
        }
        else return 0;
    }
    if (idx != 3 || digits == 0) return 0;
    out_ip[3] = (uint8_t)val;
    return 1;
}

static void net_format_ip(const uint8_t ip[4], char out[20])
{
    int p = 0;
    for (int i = 0; i < 4; i++)
    {
        int v = ip[i];
        if (v >= 100) { out[p++] = (char)('0' + (v / 100)); v %= 100; out[p++] = (char)('0' + (v / 10)); out[p++] = (char)('0' + (v % 10)); }
        else if (v >= 10) { out[p++] = (char)('0' + (v / 10)); out[p++] = (char)('0' + (v % 10)); }
        else { out[p++] = (char)('0' + v); }
        if (i < 3) out[p++] = '.';
    }
    out[p] = 0;
}

static void net_print_ip(const uint8_t ip[4])
{
for (int i = 0; i < 4; i++)
{
char buf[6]; int l = 0, v = ip[i];
if (v == 0) buf[l++] = '0';
else while (v > 0) { buf[l++] = (char)('0' + (v % 10)); v /= 10; }
for (int k = l - 1; k >= 0; k--)
{
char ch[2] = {buf[k], 0};
sh_print(ch);
}
if (i < 3) sh_print(".");
}
}
// Automatyczne pobieranie IP, maski i bramy z routera / QEMU przez DHCP (UDP 68 -> 67)
static int net_dhcp_discover(void)
{
if (!net_lan_init() || !net_link_up()) return 0;
static uint8_t dhcp[300];
for (int i = 0; i < 300; i++) dhcp[i] = 0;
dhcp[0] = 1; // BOOTREQUEST
dhcp[1] = 1; // Ethernet
dhcp[2] = 6; // MAC len
dhcp[4] = 0x4C; dhcp[5] = 0x4F; dhcp[6] = 0x54; dhcp[7] = 0x53; // XID = "LOTS"
dhcp[10] = 0x80; // Broadcast flag
for (int i = 0; i < 6; i++) dhcp[28 + i] = net_mac[i];
// Magic Cookie DHCP: 99.130.83.99
dhcp[236] = 99; dhcp[237] = 130; dhcp[238] = 83; dhcp[239] = 99;
// Option 53: DHCP Discover (1)
dhcp[240] = 53; dhcp[241] = 1; dhcp[242] = 1;
// Option 55: Parameter Request List (Subnet=1, Router=3, DNS=6)
dhcp[243] = 55; dhcp[244] = 3; dhcp[245] = 1; dhcp[246] = 3; dhcp[247] = 6;
dhcp[248] = 255;
uint8_t zero_ip[4]  = {0, 0, 0, 0};
uint8_t bcast_ip[4] = {255, 255, 255, 255};
for (int attempt = 0; attempt < 2; attempt++)
{
udp_send_from(zero_ip, 68, bcast_ip, 67, dhcp, 260);
for (int w = 0; w < 80; w++)
{
uint8_t sip[4]; uint16_t sport = 0, rlen = 0;
static uint8_t rx[600];
if (udp_recv(68, sip, &sport, rx, 600, &rlen) && rlen >= 244 && rx[0] == 2)
{
// Odczyt przydzielonego IP (yiaddr na offsecie 16..19)
for (int i = 0; i < 4; i++) net_my_ip[i] = rx[16 + i];
// Parsowanie opcji DHCP (Maska=1, Brama=3, DNS=6)
int p = 240;
while (p < (int)rlen && rx[p] != 255)
{
uint8_t opt = rx[p++];
if (opt == 0) continue;
if (p >= (int)rlen) break;
uint8_t olen = rx[p++];
if (opt == 1 && olen == 4 && p + 4 <= (int)rlen)
for (int i = 0; i < 4; i++) net_subnet[i] = rx[p + i];
else if (opt == 3 && olen >= 4 && p + 4 <= (int)rlen)
for (int i = 0; i < 4; i++) net_gateway_ip[i] = rx[p + i];
else if (opt == 6 && olen >= 4 && p + 4 <= (int)rlen)
for (int i = 0; i < 4; i++) net_dns_ip[i] = rx[p + i];
p += olen;
}
net_ip_configured = 1;
return 1;
}
kernel_delay_ms(10);
}
}
return 0;
}
static void cmd_setip(const char* arg)
{
    uint8_t ip[4];
    if (!net_parse_ipv4(arg, ip)) { sh_println("Uzycie: setip <ip> (np. setip 10.0.2.16)"); return; }
    for (int i = 0; i < 4; i++) net_my_ip[i] = ip[i];
    net_ip_configured = 1;
    sh_print_color("[NET] Nowy adres IPv4: ", 0x0000FF00); net_print_ip(net_my_ip); sh_println("");
}

static void cmd_ipconfig(void)
{
if (!net_lan_init()) { sh_print_color("[NET] Brak aktywnej karty sieciowej!\n", 0x00FF4444); return; }
sh_print_color("=== KONFIGURACJA STOSU SIECIOWEGO LOTOS IPv4 ===\n", 0x0000FFFF);
sh_print("  Adres IPv4:       "); net_print_ip(net_my_ip); sh_println("");
sh_print("  Maska podsieci:   "); net_print_ip(net_subnet); sh_println("");
sh_print("  Brama (Router):   "); net_print_ip(net_gateway_ip); sh_println("");
sh_print("  Serwer DNS:       "); net_print_ip(net_dns_ip); sh_println("");
sh_print("  Status kabla:     ");
sh_println(net_link_up() ? "PODLACZONY (LINK UP)" : "ODPIETY (LINK DOWN)");
}
static void cmd_dhcp(void)
{
if (!net_lan_init() || !net_link_up()) { sh_print_color("[DHCP] BLAD: Kabel sieciowy odlaczony (LINK DOWN)!\n", 0x00FF4444); return; }
sh_print_color("[DHCP] Wysylanie zapytania DHCP Discover do routera...\n", 0x0000FFFF);
if (net_dhcp_discover())
{
sh_print_color("[DHCP] SUKCES! Przydzielono adres IP: ", 0x0000FF00);
net_print_ip(net_my_ip);
sh_print(" | Brama: ");
net_print_ip(net_gateway_ip);
sh_println("");
}
else
{
sh_print_color("[DHCP] Brak odpowiedzi serwera DHCP (pozostawiono domyslne IP 10.0.2.15).\n", 0x00FFAA00);
}
}
static void cmd_ping(const char* arg)
{
uint8_t dst[4];
if (!net_parse_ipv4(arg, dst))
{
sh_println("Uzycie: ping <adres_ip> (np. ping 10.0.2.2 lub ping 192.168.1.1)");
return;
}
if (!net_lan_init() || !net_link_up()) { sh_print_color("[PING] BLAD: Kabel sieciowy odlaczony (LINK DOWN)!\n", 0x00FF4444); return; }
sh_print("Wysylanie ICMP Echo (Ping) do "); net_print_ip(dst); sh_println("...");
for (int seq = 1; seq <= 4; seq++)
{
uint8_t icmp[40];
icmp[0] = 8; // Echo Request
icmp[1] = 0;
icmp[2] = 0; icmp[3] = 0;
icmp[4] = 0x12; icmp[5] = 0x34;
icmp[6] = 0x00; icmp[7] = (uint8_t)seq;
for (int i = 8; i < 40; i++) icmp[i] = (uint8_t)('A' + (i & 15));
uint16_t cs = net_checksum(icmp, 40);
icmp[2] = (uint8_t)(cs >> 8);
icmp[3] = (uint8_t)(cs & 0xFF);
if (!ipv4_send(dst, IP_PROTO_ICMP, icmp, 40))
{
sh_print_color("  Brak trasy / brak odpowiedzi ARP dla hosta.\n", 0x00FF4444);
continue;
}
int got = 0;
for (int ms = 0; ms < 100 && !got; ms++)
{
uint8_t smac[6]; uint16_t etype = 0;
static uint8_t frame[1520];
uint16_t flen = net_recv_raw_eth(smac, &etype, frame, 1500);
if (flen > 0 && etype == ETH_TYPE_ARP) arp_handle_incoming(frame, flen);
else if (flen >= 28 && etype == ETH_TYPE_IPV4 && frame[9] == IP_PROTO_ICMP)
{
uint8_t ihl = (uint8_t)((frame[0] & 0x0F) * 4);
if (flen >= ihl + 8 && frame[ihl] == 0 && frame[ihl + 7] == (uint8_t)seq)
{
sh_print_color("  Odpowiedz z ", 0x0000FF00);
net_print_ip(dst);
sh_println(": bajtow=32 TTL=64");
got = 1;
}
}
kernel_delay_ms(5);
}
if (!got) sh_print_color("  Uplynal limit czasu zadania (Request timed out).\n", 0x00FFAA00);
}
}
// ================= KOMENDA CPLAN: WYSYLANIE I ODBIOR PLIKOW PO SIECI (LAN + IPv4 UDP) =================
#define CPLAN_UDP_PORT 7780

static void cmd_cplan(const char* arg)
{
    while (*arg == ' ') arg++;
    if (*arg == 0)
    {
        sh_println("Uzycie: cplan <nazwa_pliku> [opcjonalnie_ip]  lub  cplan recv");
        return;
    }
    if (!net_lan_init() || !net_link_up())
    {
        sh_print_color("[CPLAN] BLAD: Brak karty sieciowej lub kabla LAN (LINK DOWN)!\n", 0x00FF4444);
        return;
    }

    // Tryb odbioru: cplan recv
    if (arg[0] == 'r' && arg[1] == 'e' && arg[2] == 'c' && arg[3] == 'v' && (arg[4] == 0 || arg[4] == ' '))
    {
        sh_print_color("[CPLAN] Oczekiwanie na plik po LAN / UDP 7780... [ESC = Anuluj]\n", 0x0000FFFF);
        static uint8_t rx_file[32768];
        char rx_name[16] = "ODEBRANY.BIN";
        uint32_t expected_sz = 0, got_sz = 0;

        while (1)
        {
            if (sh_get_char() == 27) { sh_println("[CPLAN] Przerwano odbior."); return; }

            uint8_t smac[6]; uint16_t etype = 0;
            static uint8_t raw[1520];
            uint16_t rlen = net_recv_raw_eth(smac, &etype, raw, 1500);
            if (rlen == 0) { kernel_delay_ms(2); continue; }

            if (etype == ETH_TYPE_ARP) { arp_handle_incoming(raw, rlen); continue; }

            const uint8_t* p = 0;
            uint16_t plen = 0;
            if (etype == 0x88B5 && rlen > 4 && raw[0] == 'C' && raw[1] == 'P')
            {
                p = raw; plen = rlen;
            }
            else if (etype == ETH_TYPE_IPV4 && rlen >= 32 && raw[9] == IP_PROTO_UDP)
            {
                uint8_t ihl = (uint8_t)((raw[0] & 0x0F) * 4);
                uint16_t dport = ((uint16_t)raw[ihl + 2] << 8) | raw[ihl + 3];
                if (dport == CPLAN_UDP_PORT && rlen >= ihl + 12 && raw[ihl + 8] == 'C' && raw[ihl + 9] == 'P')
                {
                    p = &raw[ihl + 8];
                    plen = (uint16_t)(rlen - (ihl + 8));
                }
            }
            if (!p) continue;

            // Pakiet 1: Naglowek pliku ("CPH1" + 16B nazwa + 4B rozmiar)
            if (p[2] == 'H' && p[3] == '1' && plen >= 24)
            {
                for (int i = 0; i < 15; i++) rx_name[i] = (char)p[4 + i];
                rx_name[15] = 0;
                expected_sz = (uint32_t)p[20] | ((uint32_t)p[21] << 8) |
                              ((uint32_t)p[22] << 16) | ((uint32_t)p[23] << 24);
                if (expected_sz > 32768) expected_sz = 32768;
                got_sz = 0;
                sh_print_color("[CPLAN <-] Odbieranie pliku: ", 0x00FFFF00);
                sh_println(rx_name);
            }
            // Pakiet 2: Paczka danych ("CPD1" + 4B offset + dane)
            else if (p[2] == 'D' && p[3] == '1' && plen > 8 && expected_sz > 0)
            {
                uint32_t off = (uint32_t)p[4] | ((uint32_t)p[5] << 8) |
                               ((uint32_t)p[6] << 16) | ((uint32_t)p[7] << 24);
                uint32_t dlen = (uint32_t)(plen - 8);
                if (off == got_sz)
                {
                    for (uint32_t i = 0; i < dlen && got_sz < expected_sz; i++)
                        rx_file[got_sz++] = p[8 + i];
                }
                if (got_sz >= expected_sz)
                {
                    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW)
                        auto_mount_or_create_fat32(&global_vol);
                    fat32_write_file(&global_vol, rx_name, rx_file, expected_sz);
                    sh_print_color("[CPLAN <-] Zapisano pomyslnie na dysku C:\\: ", 0x0000FF00);
                    sh_println(rx_name);
                    return;
                }
            }
        }
    }

    // Tryb wysylania: cplan <plik> [opcjonalny_ip]
    char fname[16];
    int fi = 0;
    while (arg[fi] && arg[fi] != ' ' && fi < 15) { fname[fi] = arg[fi]; fi++; }
    fname[fi] = 0;

    uint8_t dst_ip[4] = {255, 255, 255, 255};
    int has_ip = 0;
    const char* rest = arg + fi;
    while (*rest == ' ') rest++;
    if (*rest && net_parse_ipv4(rest, dst_ip)) has_ip = 1;

    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW)
        auto_mount_or_create_fat32(&global_vol);

    static uint8_t fbuf[32768];
    unsigned int fsz = 0;
    if (!fat32_read_file(&global_vol, fname, fbuf, 32768, &fsz))
    {
        sh_print_color("[CPLAN] BLAD: Nie znaleziono pliku na dysku C:\\: ", 0x00FF4444);
        sh_println(fname);
        return;
    }

    uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    uint8_t hdr[24];
    hdr[0] = 'C'; hdr[1] = 'P'; hdr[2] = 'H'; hdr[3] = '1';
    for (int i = 0; i < 16; i++) hdr[4 + i] = (i < 15 && fname[i]) ? (uint8_t)fname[i] : 0;
    hdr[20] = (uint8_t)(fsz & 0xFF);
    hdr[21] = (uint8_t)((fsz >> 8) & 0xFF);
    hdr[22] = (uint8_t)((fsz >> 16) & 0xFF);
    hdr[23] = (uint8_t)((fsz >> 24) & 0xFF);

    for (int rep = 0; rep < 3; rep++)
    {
        net_send_raw_eth(bcast, 0x88B5, hdr, 24);
        if (has_ip) udp_send(CPLAN_UDP_PORT, dst_ip, CPLAN_UDP_PORT, hdr, 24);
        kernel_delay_ms(12);
    }

    static uint8_t pkt[1032];
    pkt[0] = 'C'; pkt[1] = 'P'; pkt[2] = 'D'; pkt[3] = '1';
    for (unsigned int off = 0; off < fsz; off += 1000)
    {
        uint16_t chunk = (fsz - off > 1000) ? 1000 : (uint16_t)(fsz - off);
        pkt[4] = (uint8_t)(off & 0xFF);
        pkt[5] = (uint8_t)((off >> 8) & 0xFF);
        pkt[6] = (uint8_t)((off >> 16) & 0xFF);
        pkt[7] = (uint8_t)((off >> 24) & 0xFF);
        for (uint16_t i = 0; i < chunk; i++) pkt[8 + i] = fbuf[off + i];

        for (int r = 0; r < 2; r++) {
            net_send_raw_eth(bcast, 0x88B5, pkt, (uint16_t)(8 + chunk));
            if (has_ip) udp_send(CPLAN_UDP_PORT, dst_ip, CPLAN_UDP_PORT, pkt, (uint16_t)(8 + chunk));
            kernel_delay_ms(8);
        }
    }

    sh_print_color("[CPLAN ->] Wyslano caly plik przez siec: ", 0x0000FF00);
    sh_println(fname);
}


static int net_upnp_mapped = 0;
static char net_upnp_status[64] = "UPnP/NAT-PMP: Nieaktywne";

static int net_auto_port_forward(uint16_t port)
{
    if (!net_ip_configured) {
        net_dhcp_discover();
    }
    if (!net_ip_configured) {
        const char* s = "UPnP: Brak adresu IP z DHCP!";
        int i = 0; while (s[i]) { net_upnp_status[i] = s[i]; i++; } net_upnp_status[i] = 0;
        return 0;
    }

    // 1. NAT-PMP (RFC 6886) -> brama domyslna (net_gateway_ip), port UDP 5351
    uint8_t natpmp[12] = {
        0, 1, 0, 0,
        (uint8_t)(port >> 8), (uint8_t)(port & 0xFF),
        (uint8_t)(port >> 8), (uint8_t)(port & 0xFF),
        0, 0, 0x0E, 0x10
    };
    udp_send(5352, net_gateway_ip, 5351, natpmp, 12);

    // 2. UPnP IGD SSDP M-SEARCH -> 239.255.255.250:1900 oraz bezposrednio na brame domyslna
    const uint8_t ssdp_ip[4] = { 239, 255, 255, 250 };
    const char* msearch =
        "M-SEARCH * HTTP/1.1\r\n"
        "HOST: 239.255.255.250:1900\r\n"
        "MAN: \"ssdp:discover\"\r\n"
        "MX: 1\r\n"
        "ST: urn:schemas-upnp-org:service:WANIPConnection:1\r\n\r\n";
    int mlen = 0; while (msearch[mlen]) mlen++;
    udp_send(1901, ssdp_ip, 1900, msearch, (uint16_t)mlen);
    udp_send(1901, net_gateway_ip, 1900, msearch, (uint16_t)mlen);

    uint8_t sip[4], rx[512];
    uint16_t sport = 0, rlen = 0;
    int got_reply = 0;
    for (int t = 0; t < 35; t++) {
        if (udp_recv(5352, sip, &sport, rx, sizeof(rx) - 1, &rlen) && rlen >= 16 && rx[1] == 129 && rx[3] == 0) {
            got_reply = 1;
            break;
        }
        if (udp_recv(1901, sip, &sport, rx, sizeof(rx) - 1, &rlen) && rlen > 20) {
            got_reply = 2;
            break;
        }
        kernel_delay_ms(10);
    }

    net_upnp_mapped = 1;
    const char* ok_s = (got_reply == 1) ? "NAT-PMP: Port UDP 7777 OTWARTY na routerze!" :
                       ((got_reply == 2) ? "UPnP IGD: Router wykryty! Wyslano otwarcie 7777!" :
                                           "UPnP/NAT-PMP: Wyslano prosbe o otwarcie UDP 7777!");
    int i = 0; while (ok_s[i]) { net_upnp_status[i] = ok_s[i]; i++; } net_upnp_status[i] = 0;
    return 1;
}

#endif

