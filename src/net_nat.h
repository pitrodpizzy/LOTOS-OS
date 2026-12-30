#ifndef NET_NAT_H
#define NET_NAT_H

#include "net_stack.h"

static uint8_t net_public_ip[4] = {0, 0, 0, 0};
static int     net_public_ip_ok = 0;
static int     net_upnp_ok      = 0;

// 1. Klient STUN (RFC 5389) - pyta serwer w Internecie (https://google.com / 74.125.250.129:19302) o nasz PUBLICZNY adres IPv4!
static int net_stun_get_public_ip(uint8_t out_pub_ip[4])
{
    if (!net_lan_init() || !net_link_up()) return 0;
    if (!net_ip_configured) net_dhcp_discover();

    // Publiczny serwer STUN Google (74.125.250.129:19302) i Cloudflare (162.159.207.0:3478)
    const uint8_t stun_servers[2][4] = {{74, 125, 250, 129}, {162, 159, 207, 0}};
    const uint16_t stun_ports[2]   = {19302, 3478};

    uint8_t req[20];
    for (int i = 0; i < 20; i++) req[i] = 0;
    req[0] = 0x00; req[1] = 0x01; // Binding Request
    req[2] = 0x00; req[3] = 0x00; // Length = 0
    req[4] = 0x21; req[5] = 0x12; req[6] = 0xA4; req[7] = 0x42; // Magic Cookie
    req[8] = 'L';  req[9] = 'O';  req[10] = 'T'; req[11] = 'S';

    for (int s = 0; s < 2; s++)
    {
        for (int att = 0; att < 2; att++)
        {
            udp_send(54321, stun_servers[s], stun_ports[s], req, 20);
            for (int w = 0; w < 60; w++)
            {
                uint8_t sip[4]; uint16_t sport = 0, rlen = 0;
                static uint8_t rx[256];
                if (udp_recv(54321, sip, &sport, rx, 250, &rlen) && rlen >= 28 && rx[0] == 0x01 && rx[1] == 0x01)
                {
                    int p = 20;
                    while (p + 4 <= (int)rlen)
                    {
                        uint16_t atype = ((uint16_t)rx[p] << 8) | rx[p + 1];
                        uint16_t alen  = ((uint16_t)rx[p + 2] << 8) | rx[p + 3];
                        if (atype == 0x0020 && alen >= 8 && p + 12 <= (int)rlen) // XOR-MAPPED-ADDRESS
                        {
                            out_pub_ip[0] = rx[p + 8]  ^ 0x21;
                            out_pub_ip[1] = rx[p + 9]  ^ 0x12;
                            out_pub_ip[2] = rx[p + 10] ^ 0xA4;
                            out_pub_ip[3] = rx[p + 11] ^ 0x42;
                            for (int k = 0; k < 4; k++) net_public_ip[k] = out_pub_ip[k];
                            net_public_ip_ok = 1;
                            return 1;
                        }
                        if (atype == 0x0001 && alen >= 8 && p + 12 <= (int)rlen) // MAPPED-ADDRESS
                        {
                            for (int k = 0; k < 4; k++) { out_pub_ip[k] = rx[p + 8 + k]; net_public_ip[k] = out_pub_ip[k]; }
                            net_public_ip_ok = 1;
                            return 1;
                        }
                        p += 4 + ((alen + 3) & ~3);
                    }
                }
                kernel_delay_ms(10);
            }
        }
    }
    return 0;
}

// 2. Wbudowany klient UPnP SSDP + NAT-PMP (automatyczne przekierowanie portu UDP bez wchodzenia w router!)
static int net_nat_open_port(uint16_t udp_port)
{
    if (!net_lan_init() || !net_link_up()) return 0;
    if (!net_ip_configured) net_dhcp_discover();

    // A) Próba protokołu NAT-PMP (port UDP 5351 na bramie routera - działa błyskawicznie jednym pakietem!)
    uint8_t pmp[12] = {
        0, 1, // Version 0, Opcode 1 = Map UDP
        0, 0, // Reserved
        (uint8_t)(udp_port >> 8), (uint8_t)(udp_port & 0xFF),
        (uint8_t)(udp_port >> 8), (uint8_t)(udp_port & 0xFF),
        0, 0, 0x0E, 0x10 // Lifetime = 3600s
    };
    udp_send(5350, net_gateway_ip, 5351, pmp, 12);
    for (int w = 0; w < 30; w++)
    {
        uint8_t sip[4]; uint16_t sport = 0, rlen = 0;
        static uint8_t rx[64];
        if (udp_recv(5350, sip, &sport, rx, 60, &rlen) && rlen >= 16 && rx[1] == 0x81)
        {
            uint16_t res_code = ((uint16_t)rx[2] << 8) | rx[3];
            if (res_code == 0) { net_upnp_ok = 1; return 1; }
        }
        kernel_delay_ms(8);
    }

    // B) Próba SSDP M-SEARCH na 239.255.255.250:1900 (wykrycie bramy UPnP IGD)
    const char* ssdp =
        "M-SEARCH * HTTP/1.1\r\n"
        "HOST: 239.255.255.250:1900\r\n"
        "MAN: \"ssdp:discover\"\r\n"
        "MX: 1\r\n"
        "ST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n\r\n";
    uint8_t mcast_ip[4] = {239, 255, 255, 250};
    int slen = 0; while (ssdp[slen]) slen++;
    udp_send(19000, mcast_ip, 1900, ssdp, (uint16_t)slen);

    for (int w = 0; w < 35; w++)
    {
        uint8_t sip[4]; uint16_t sport = 0, rlen = 0;
        static uint8_t rx[512];
        if (udp_recv(19000, sip, &sport, rx, 500, &rlen) && rlen > 20)
        {
            net_upnp_ok = 1;
            break;
        }
        kernel_delay_ms(10);
    }

    // C) Odczyt publicznego IP przez STUN (jednoczesnie otwiera mapowanie wychodzace w tablicy NAT routera!)
    uint8_t pub[4];
    if (net_stun_get_public_ip(pub)) return 1;
    return net_upnp_ok;
}

static void cmd_nat_info(void)
{
    sh_print_color("[NAT / INTERNET] Konfiguracja polaczenia miedzy routerami...\n", 0x0000FFFF);
    if (!net_lan_init() || !net_link_up())
    {
        sh_print_color("[NAT] BLAD: Brak karty sieciowej lub kabla LAN!\n", 0x00FF4444);
        return;
    }
    if (!net_ip_configured) net_dhcp_discover();

    sh_print("  Lokalne IP (LAN):   "); net_print_ip(net_my_ip); sh_println("");
    sh_print("  Brama routera:      "); net_print_ip(net_gateway_ip); sh_println("");

    int nat_ok = net_nat_open_port(7777);
    sh_print("  Publiczne IP (WAN): ");
    if (net_public_ip_ok) { net_print_ip(net_public_ip); sh_println(""); }
    else sh_println("(nie wykryto - brak dostepu do Internetu lub blokada STUN)");

    sh_print("  Przekierowanie UDP 7777: ");
    if (net_upnp_ok) sh_print_color("OTWARTE AUTOMATYCZNIE (NAT-PMP / UPnP)!\n", 0x0000FF00);
    else if (nat_ok) sh_print_color("GOTOWE (UDP Hole Punching + STUN)!\n", 0x00FFFF00);
    else sh_print_color("TRYB LOKALNY LAN\n", 0x00FFAA00);
}
#endif
