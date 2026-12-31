#ifndef NET_LAN_H
#define NET_LAN_H

#include <stdint.h>

void sh_print(const char* txt);
void sh_println(const char* txt);
void sh_print_color(const char* txt, unsigned int fg);
char sh_get_char(void);

#define LOTOS_ETHERTYPE_HI 0x88
#define LOTOS_ETHERTYPE_LO 0xB5

#define NIC_PCNET 4
#define NIC_VIA 5
#define NIC_GENERIC 6
#define NIC_NONE    0
#define NIC_RTL8139 1
#define NIC_RTL8169 2
#define NIC_E1000   3

static int net_ready = 0;
static int net_drv_type = NIC_NONE;
static int net_pci_found = 0;
static uint16_t net_io_base = 0;
static volatile uint32_t* net_mmio = 0;
static uint8_t net_mac[6] = {0x52, 0x54, 0x00, 0x12, 0x34, 0x56};
static uint16_t net_pci_vid = 0, net_pci_did = 0;

// Bufory DMA dla RTL8139
static uint8_t net_rx_ring[8192 + 16 + 1500] __attribute__((aligned(32)));
static uint8_t net_tx_buf[4][1536] __attribute__((aligned(32)));
static int net_tx_slot = 0;
static uint16_t net_rx_offset = 0;

// Deskryptory i bufory DMA dla Intel e1000 oraz Realtek RTL8111/8168/8169
typedef struct {
    uint64_t addr;
    uint16_t length;
    uint16_t checksum;
    uint8_t  status;
    uint8_t  errors;
    uint16_t special;
} __attribute__((packed)) E1000RxDesc;

typedef struct {
    uint64_t addr;
    uint16_t length;
    uint8_t  cso;
    uint8_t  cmd;
    uint8_t  status;
    uint8_t  css;
    uint16_t special;
} __attribute__((packed)) E1000TxDesc;

typedef struct {
    uint32_t opts1;
    uint32_t opts2;
    uint64_t addr;
} __attribute__((packed)) Rtl8169Desc;

static E1000RxDesc e1000_rx_descs[8] __attribute__((aligned(16)));
static E1000TxDesc e1000_tx_descs[8] __attribute__((aligned(16)));
static Rtl8169Desc r8169_rx_descs[8] __attribute__((aligned(256)));
static Rtl8169Desc r8169_tx_descs[8] __attribute__((aligned(256)));
static uint8_t nic_rx_pkts[8][2048]  __attribute__((aligned(16)));
static uint8_t nic_tx_pkts[8][2048]  __attribute__((aligned(16)));
static int nic_rx_cur = 0;
static int nic_tx_cur = 0;

static inline void net_outb(uint16_t port, uint8_t val)  { __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port)); }
static inline void net_outw(uint16_t port, uint16_t val) { __asm__ volatile ("outw %0, %1" : : "a"(val), "Nd"(port)); }
static inline void net_outl(uint16_t port, uint32_t val) { __asm__ volatile ("outl %0, %1" : : "a"(val), "Nd"(port)); }
static inline uint8_t  net_inb(uint16_t port) { uint8_t v;  __asm__ volatile ("inb %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static inline uint16_t net_inw(uint16_t port) { uint16_t v; __asm__ volatile ("inw %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static inline uint32_t net_inl(uint16_t port) { uint32_t v; __asm__ volatile ("inl %1, %0" : "=a"(v) : "Nd"(port)); return v; }

static uint16_t net_pcnet_iobase = 0;
static uint16_t net_via_iobase   = 0;

typedef struct {
    uint16_t mode;
    uint8_t  rlen;
    uint8_t  tlen;
    uint8_t  mac[6];
    uint16_t reserved;
    uint8_t  ladr[8];
    uint32_t rdra;
    uint32_t tdra;
} __attribute__((packed)) PCNetInitBlock;

typedef struct {
    uint32_t addr;
    int16_t  length;
    uint16_t status;
    uint32_t misc;
    uint32_t reserved;
} __attribute__((packed)) PCNetDesc;

static PCNetInitBlock pcnet_ib __attribute__((aligned(16)));
static PCNetDesc pcnet_rx_ring[8] __attribute__((aligned(16)));
static PCNetDesc pcnet_tx_ring[8] __attribute__((aligned(16)));
static uint8_t pcnet_rx_buf[8][1536] __attribute__((aligned(16)));
static uint8_t pcnet_tx_buf[8][1536] __attribute__((aligned(16)));
static int pcnet_rx_cur = 0, pcnet_tx_cur = 0;

static inline void pcnet_write_csr(uint16_t io, uint32_t csr, uint32_t val)
{
    net_outl((uint16_t)(io + 0x14), csr);
    (void)net_inl((uint16_t)(io + 0x10));
    net_outl((uint16_t)(io + 0x10), val);
}

static inline uint32_t pcnet_read_csr(uint16_t io, uint32_t csr)
{
    net_outl((uint16_t)(io + 0x14), csr);
    return net_inl((uint16_t)(io + 0x10));
}

static void pcnet_init_hw(uint16_t io)
{
    net_pcnet_iobase = io;
    (void)net_inl((uint16_t)(io + 0x18));
    (void)net_inw((uint16_t)(io + 0x14));
    for (volatile int d = 0; d < 20000; d++);
    net_outl((uint16_t)(io + 0x10), 0);
    net_outl((uint16_t)(io + 0x14), 20);
    net_outl((uint16_t)(io + 0x1C), 2);
    for (int i = 0; i < 6; i++) net_mac[i] = net_inb((uint16_t)(io + i));
    for (int i = 0; i < 8; i++) {
        pcnet_rx_ring[i].addr = (uint32_t)(uintptr_t)pcnet_rx_buf[i];
        pcnet_rx_ring[i].length = (int16_t)(-1520);
        pcnet_rx_ring[i].status = 0x8000;
        pcnet_rx_ring[i].misc = 0;
        pcnet_tx_ring[i].addr = (uint32_t)(uintptr_t)pcnet_tx_buf[i];
        pcnet_tx_ring[i].length = 0;
        pcnet_tx_ring[i].status = 0;
        pcnet_tx_ring[i].misc = 0;
    }
    pcnet_rx_cur = 0; pcnet_tx_cur = 0;
    pcnet_ib.mode = 0x0000;
    pcnet_ib.rlen = 3 << 4;
    pcnet_ib.tlen = 3 << 4;
    for (int i = 0; i < 6; i++) pcnet_ib.mac[i] = net_mac[i];
    pcnet_ib.reserved = 0;
    for (int i = 0; i < 8; i++) pcnet_ib.ladr[i] = 0xFF;
    pcnet_ib.rdra = (uint32_t)(uintptr_t)pcnet_rx_ring;
    pcnet_ib.tdra = (uint32_t)(uintptr_t)pcnet_tx_ring;
    uint32_t ib_addr = (uint32_t)(uintptr_t)&pcnet_ib;
    pcnet_write_csr(io, 1, ib_addr & 0xFFFFU);
    pcnet_write_csr(io, 2, (ib_addr >> 16) & 0xFFFFU);
    pcnet_write_csr(io, 0, 0x0001);
    for (int t = 0; t < 100000; t++) {
        if (pcnet_read_csr(io, 0) & 0x0100) break;
    }
    pcnet_write_csr(io, 0, 0x0142);
}

static void via_rhine_init_hw(uint16_t io)
{
    net_via_iobase = io;
    net_outb((uint16_t)(io + 0x09), 0x80);
    for (volatile int d = 0; d < 20000; d++);
    for (int i = 0; i < 6; i++) net_mac[i] = net_inb((uint16_t)(io + i));
    net_outb((uint16_t)(io + 0x08), 0x06);
}


static inline uint32_t e1000_read(uint32_t reg) { return net_mmio[reg >> 2]; }
static inline void e1000_write(uint32_t reg, uint32_t val) { net_mmio[reg >> 2] = val; }

static uint32_t net_pci_read(int bus, int slot, int func, int off)
{
    uint32_t addr = (uint32_t)((bus << 16) | (slot << 11) | (func << 8) | (off & 0xFC) | 0x80000000U);
    net_outl(0xCF8, addr);
    return net_inl(0xCFC);
}

static void net_pci_write(int bus, int slot, int func, int off, uint32_t val)
{
    uint32_t addr = (uint32_t)((bus << 16) | (slot << 11) | (func << 8) | (off & 0xFC) | 0x80000000U);
    net_outl(0xCF8, addr);
    net_outl(0xCFC, val);
}

static void net_init_e1000(uint32_t mmio_phys)
{
    net_mmio = (volatile uint32_t*)(mmio_phys & ~0xFU);
    e1000_write(0x0000, e1000_read(0x0000) | (1U << 26)); // CTRL RST
    for (volatile int d = 0; d < 200000; d++);
    e1000_write(0x0000, (e1000_read(0x0000) | (1U << 6) | (1U << 5)) & ~(1U << 3)); // SLU + ASDE

    uint32_t ral = e1000_read(0x5400);
    uint32_t rah = e1000_read(0x5404);
    if (ral != 0 || (rah & 0xFFFF) != 0)
    {
        net_mac[0] = (uint8_t)(ral & 0xFF);
        net_mac[1] = (uint8_t)((ral >> 8) & 0xFF);
        net_mac[2] = (uint8_t)((ral >> 16) & 0xFF);
        net_mac[3] = (uint8_t)((ral >> 24) & 0xFF);
        net_mac[4] = (uint8_t)(rah & 0xFF);
        net_mac[5] = (uint8_t)((rah >> 8) & 0xFF);
    }

    for (int i = 0; i < 128; i++) e1000_write((uint32_t)(0x5200 + i * 4), 0); // MTA

    for (int i = 0; i < 8; i++)
    {
        e1000_rx_descs[i].addr = (uint64_t)(uint32_t)nic_rx_pkts[i];
        e1000_rx_descs[i].status = 0;
        e1000_tx_descs[i].addr = (uint64_t)(uint32_t)nic_tx_pkts[i];
        e1000_tx_descs[i].status = 1;
        e1000_tx_descs[i].cmd = 0;
    }
    nic_rx_cur = 0;
    nic_tx_cur = 0;

    e1000_write(0x2800, (uint32_t)e1000_rx_descs); // RDBAL
    e1000_write(0x2804, 0);
    e1000_write(0x2808, 8 * sizeof(E1000RxDesc)); // RDLEN
    e1000_write(0x2810, 0);                       // RDH
    e1000_write(0x2818, 7);                       // RDT
    // RCTL: EN(1<<1) | UPE(1<<3) | MPE(1<<4) | BAM(1<<15) | SECRC(1<<26)
    e1000_write(0x0100, (1U << 1) | (1U << 3) | (1U << 4) | (1U << 15) | (1U << 26));

    e1000_write(0x3800, (uint32_t)e1000_tx_descs); // TDBAL
    e1000_write(0x3804, 0);
    e1000_write(0x3808, 8 * sizeof(E1000TxDesc)); // TDLEN
    e1000_write(0x3810, 0);                       // TDH
    e1000_write(0x3818, 0);                       // TDT
    // TCTL: EN(1<<1) | PSP(1<<3) | CT(0x10<<4) | COLD(0x40<<12)
    e1000_write(0x0400, (1U << 1) | (1U << 3) | (0x10U << 4) | (0x40U << 12));
    e1000_write(0x00D8, 0xFFFFFFFFU); // IMC - wylacz przerwania (czysty polling)
}

static void net_init_rtl8169(uint16_t io)
{
    net_outb((uint16_t)(io + 0x37), 0x10); // Software Reset
    for (int t = 0; t < 100000; t++)
        if (!(net_inb((uint16_t)(io + 0x37)) & 0x10)) break;

    for (int i = 0; i < 6; i++)
        net_mac[i] = net_inb((uint16_t)(io + i));

    net_outb((uint16_t)(io + 0x50), 0xC0); // Odblokuj rejestry konfiguracyjne (Cfg9346)
    net_outw((uint16_t)(io + 0xE0), 0x0000); // C+ Command Reset (RTL8111C/DL/E PCIe)

    for (int i = 0; i < 8; i++)
    {
        r8169_rx_descs[i].addr  = (uint64_t)(uint32_t)nic_rx_pkts[i];
        r8169_rx_descs[i].opts2 = 0;
        r8169_rx_descs[i].opts1 = (1U << 31) | ((i == 7) ? (1U << 30) : 0U) | 2000U;

        r8169_tx_descs[i].addr  = (uint64_t)(uint32_t)nic_tx_pkts[i];
        r8169_tx_descs[i].opts2 = 0;
        r8169_tx_descs[i].opts1 = (i == 7) ? (1U << 30) : 0U;
    }
    nic_rx_cur = 0;
    nic_tx_cur = 0;

    net_outw((uint16_t)(io + 0xDA), 0x1FFF); // RxMaxSize = 8191 B
    net_outb((uint16_t)(io + 0xEC), 0x3F);   // Early Tx Threshold
    net_outl((uint16_t)(io + 0x20), (uint32_t)r8169_tx_descs);
    net_outl((uint16_t)(io + 0x24), 0);
    net_outl((uint16_t)(io + 0xE4), (uint32_t)r8169_rx_descs);
    net_outl((uint16_t)(io + 0xE8), 0);

    // KRYTYCZNE DLA RTL8111: Najpierw wlaczamy TE i RE (0x0C) w ChipCmd (0x37), a DOPIERO POTEM RCR i TCR!
    net_outb((uint16_t)(io + 0x37), 0x0C);
    net_outl((uint16_t)(io + 0x44), 0x0000E70F); // RCR: Promiscuous + Broadcast + Multicast + Physical
    net_outl((uint16_t)(io + 0x40), 0x03000700); // TCR: Standard IFG + DMA burst

    net_outw((uint16_t)(io + 0x3C), 0x0000); // IMR = 0
    net_outw((uint16_t)(io + 0x3E), 0xFFFF); // Wyczysc ISR
    net_outb((uint16_t)(io + 0x50), 0x00);   // Zablokuj rejestry konfiguracyjne
}

// Skanuje plyte glowna w poszukiwaniu zintegrowanego portu LAN (Intel PRO/1000, Realtek RTL8111/8168/8101/8139)
static int net_lan_init(void)
{
    if (net_ready) return 1;

    for (int bus = 0; bus < 8; bus++)
    {
        for (int slot = 0; slot < 32; slot++)
        {
            for (int func = 0; func < 8; func++)
            {
                uint32_t id = net_pci_read(bus, slot, func, 0x00);
                if ((id & 0xFFFF) == 0xFFFF) { if (func == 0) break; continue; }

                uint32_t cl = net_pci_read(bus, slot, func, 0x08);
                if (((cl >> 24) & 0xFF) == 0x02 && ((cl >> 16) & 0xFF) == 0x00)
                {
                    net_pci_found = 1;
                    net_pci_vid = (uint16_t)(id & 0xFFFF);
                    net_pci_did = (uint16_t)((id >> 16) & 0xFFFF);

                    // Wlaczamy I/O (1) + Memory Space (2) + Bus Master DMA (4) = 0x07
                    uint32_t cmd = net_pci_read(bus, slot, func, 0x04);
                    net_pci_write(bus, slot, func, 0x04, cmd | 0x07);

                    uint32_t bar0 = net_pci_read(bus, slot, func, 0x10);
                    uint32_t bar1 = net_pci_read(bus, slot, func, 0x14);
                    uint32_t bar2 = net_pci_read(bus, slot, func, 0x18);

                    // 1. Zintegrowana karta Intel PRO/1000 (0x8086)
                    if (net_pci_vid == 0x8086 && !(bar0 & 1) && (bar0 & ~0xFU) != 0)
                    {
                        net_init_e1000(bar0);
                        if (net_mac[0]==0x52 && net_mac[1]==0x54 && net_mac[4]==0x34 && net_mac[5]==0x56) {
        unsigned int tsc; __asm__ volatile ("rdtsc" : "=a"(tsc));
        net_mac[5] = (uint8_t)((tsc & 0xFE) | 0x02);
    }
                        net_drv_type = NIC_E1000;
                        net_ready = 1;
                        return 1;
                    }

                    // 2. Zintegrowana karta Realtek (0x10EC)
                    if (net_pci_vid == 0x1022 && (net_pci_did == 0x2000 || net_pci_did == 0x2001)) {
    uint16_t io = (uint16_t)(bar0 & ~0x3U);
    if (io != 0) {
        pcnet_init_hw(io);
        net_drv_type = NIC_PCNET;
        net_pci_found = 1;
        net_ready = 1;
        return 1;
    }
}
if (net_pci_vid == 0x1106 && (net_pci_did == 0x3065 || net_pci_did == 0x3106 || net_pci_did == 0x3043)) {
    uint16_t io = (uint16_t)(bar0 & ~0x3U);
    if (io != 0) {
        via_rhine_init_hw(io);
        net_drv_type = NIC_VIA;
        net_pci_found = 1;
        net_ready = 1;
        return 1;
    }
}
if (net_pci_vid == 0x14E4 || net_pci_vid == 0x1969 || net_pci_vid == 0x1039 || net_pci_vid == 0x11AB) {
    net_mac[0] = 0x52; net_mac[1] = 0x54; net_mac[2] = 0x00;
    net_mac[3] = (uint8_t)(net_pci_vid & 0xFF); net_mac[4] = (uint8_t)(net_pci_did >> 8); net_mac[5] = (uint8_t)(net_pci_did & 0xFF);
    net_drv_type = NIC_GENERIC;
    net_pci_found = 1;
    net_ready = 1;
}
if (net_pci_vid == 0x10EC)
                    {
                        uint16_t io = 0;
                        if (bar0 & 1) io = (uint16_t)(bar0 & 0xFFFC);
                        else if (bar1 & 1) io = (uint16_t)(bar1 & 0xFFFC);
                        else if (bar2 & 1) io = (uint16_t)(bar2 & 0xFFFC);

                        if (io != 0 && net_pci_did == 0x8139)
                        {
                            net_io_base = io;
                            net_outb((uint16_t)(io + 0x52), 0x00);
                            net_outb((uint16_t)(io + 0x37), 0x10);
                            for (int t = 0; t < 100000; t++)
                                if (!(net_inb((uint16_t)(io + 0x37)) & 0x10)) break;
                            for (int i = 0; i < 6; i++)
                                net_mac[i] = net_inb((uint16_t)(io + i));
                            for (int i = 0; i < (int)sizeof(net_rx_ring); i++) net_rx_ring[i] = 0;
                            net_rx_offset = 0;
                            net_outl((uint16_t)(io + 0x30), (uint32_t)net_rx_ring);
                            net_outw((uint16_t)(io + 0x3C), 0x0000);
                            net_outw((uint16_t)(io + 0x3E), 0xFFFF);
                            net_outl((uint16_t)(io + 0x44), 0x0000008F);
                            net_outl((uint16_t)(io + 0x40), 0x03000700);
net_outb((uint16_t)(io + 0x37), 0x0C);
net_drv_type = NIC_RTL8139;
net_ready = 1;
return 1;
}
else if (io != 0)
{
// Realtek RTL8111 / RTL8168 / RTL8169 / RTL8101E (Gigabit / Fast onboard)
net_io_base = io;
net_init_rtl8169(io);
net_drv_type = NIC_RTL8169;
net_ready = 1;
return 1;
}
}
}
}
}
}
return 0;
}
static int net_link_up(void)
{
if (!net_ready) return 0;
if (net_drv_type == NIC_E1000)
return (e1000_read(0x0008) & (1U << 1)) ? 1 : 0; // STATUS bit 1 = LU (Link Up)
if (net_drv_type == NIC_RTL8169)
return (net_inb((uint16_t)(net_io_base + 0x6C)) & 0x02) ? 1 : 0; // PHYstatus bit 1 = LinkSts
if (net_drv_type == NIC_RTL8139)
return (net_inb((uint16_t)(net_io_base + 0x58)) & 0x04) ? 0 : 1;
return 0;
}
// Wysyla dowolna surowa ramke Ethernet (uzywane przez stos ARP / IPv4 / UDP)
static int net_send_raw_eth(const uint8_t dst_mac[6], uint16_t ethertype, const void* payload, uint16_t len)
{
    if (!net_ready && !net_lan_init()) return 0;
    if (len > 1480) len = 1480;

    uint8_t* frame = (net_drv_type == NIC_RTL8139) ? net_tx_buf[net_tx_slot] : nic_tx_pkts[nic_tx_cur];
    for (int i = 0; i < 6; i++) frame[i] = dst_mac[i];
    for (int i = 0; i < 6; i++) frame[6 + i] = net_mac[i];
    frame[12] = (uint8_t)((ethertype >> 8) & 0xFF);
    frame[13] = (uint8_t)(ethertype & 0xFF);

    const uint8_t* src = (const uint8_t*)payload;
    for (uint16_t i = 0; i < len; i++) frame[14 + i] = src[i];

    uint32_t total_len = 14U + (uint32_t)len;
    if (total_len < 60)
    {
        for (uint32_t i = total_len; i < 60; i++) frame[i] = 0;
        total_len = 60;
    }

    if (net_drv_type == NIC_E1000)
    {
        int cur = nic_tx_cur;
        nic_tx_cur = (nic_tx_cur + 1) & 7;
        e1000_tx_descs[cur].length = (uint16_t)total_len;
        e1000_tx_descs[cur].cmd = 0x0B;
        e1000_tx_descs[cur].status = 0;
        e1000_write(0x3818, (uint32_t)nic_tx_cur);
        for (int t = 0; t < 100000; t++) if (e1000_tx_descs[cur].status & 0x01) return 1;
        return 1;
    }
    else if (net_drv_type == NIC_RTL8169)
    {
        int cur = nic_tx_cur;
        nic_tx_cur = (nic_tx_cur + 1) & 7;
        uint32_t eor = (cur == 7) ? (1U << 30) : 0U;
        r8169_tx_descs[cur].opts2 = 0;
        r8169_tx_descs[cur].opts1 = (1U << 31) | eor | (1U << 29) | (1U << 28) | (total_len & 0x3FFF);
        net_outb((uint16_t)(net_io_base + 0x38), 0x40);
        for (int t = 0; t < 100000; t++) if (!(r8169_tx_descs[cur].opts1 & (1U << 31))) return 1;
        return 1;
    }
    else if (net_drv_type == NIC_PCNET && net_pcnet_iobase != 0) {
    int idx = pcnet_tx_cur;
    if (pcnet_tx_ring[idx].status & 0x8000) return 0;
    uint16_t flen = (uint16_t)(14 + len);
    for (uint16_t i = 0; i < flen; i++) pcnet_tx_buf[idx][i] = frame[i];
    pcnet_tx_ring[idx].length = (int16_t)(-(int)flen);
    pcnet_tx_ring[idx].misc = 0;
    pcnet_tx_ring[idx].status = 0x8300;
    pcnet_write_csr(net_pcnet_iobase, 0, 0x0048);
    pcnet_tx_cur = (idx + 1) & 7;
    return 1;
}
else if (net_drv_type == NIC_RTL8139)
    {
        int slot = net_tx_slot;
        net_tx_slot = (net_tx_slot + 1) & 3;
        net_outl((uint16_t)(net_io_base + 0x20 + slot * 4), (uint32_t)frame);
        net_outl((uint16_t)(net_io_base + 0x10 + slot * 4), total_len & 0x1FFF);
        for (int t = 0; t < 100000; t++) if (net_inl((uint16_t)(net_io_base + 0x10 + slot * 4)) & (1U << 15)) return 1;
        return 1;
    }
    return 0;
}

// Odbiera surowa ramke Ethernet (zwraca dlugosc payloadu lub 0)
static uint16_t net_recv_raw_eth(uint8_t src_mac[6], uint16_t* out_ethertype, uint8_t* out_payload, uint16_t max_len)
{
    if (!net_ready && !net_lan_init()) return 0;

    if (net_drv_type == NIC_E1000)
    {
        for (int g = 0; g < 8; g++)
        {
            int cur = nic_rx_cur;
            if (!(e1000_rx_descs[cur].status & 0x01)) return 0;
            uint8_t* eth = nic_rx_pkts[cur];
            uint16_t flen = e1000_rx_descs[cur].length;
            int same = 1;
            for (int i = 0; i < 6; i++) if (eth[6 + i] != net_mac[i]) same = 0;

            uint16_t copied = 0;
            if (!same && flen >= 14)
            {
                for (int i = 0; i < 6; i++) src_mac[i] = eth[6 + i];
                *out_ethertype = ((uint16_t)eth[12] << 8) | eth[13];
                copied = (uint16_t)(flen - 14);
                if (copied > max_len) copied = max_len;
                for (uint16_t i = 0; i < copied; i++) out_payload[i] = eth[14 + i];
            }
            e1000_rx_descs[cur].status = 0;
            nic_rx_cur = (cur + 1) & 7;
            e1000_write(0x2818, (uint32_t)cur);
            if (copied > 0) return copied;
        }
    }
    else if (net_drv_type == NIC_RTL8169)
    {
        __asm__ volatile ("wbinvd" ::: "memory");
        for (int g = 0; g < 8; g++)
        {
            int cur = nic_rx_cur;
            if (r8169_rx_descs[cur].opts1 & (1U << 31)) return 0;
            uint8_t* eth = nic_rx_pkts[cur];
            uint16_t flen = (uint16_t)(r8169_rx_descs[cur].opts1 & 0x3FFF);
            int same = 1;
            for (int i = 0; i < 6; i++) if (eth[6 + i] != net_mac[i]) same = 0;

            uint16_t copied = 0;
            if (!same && flen >= 18)
            {
                for (int i = 0; i < 6; i++) src_mac[i] = eth[6 + i];
                *out_ethertype = ((uint16_t)eth[12] << 8) | eth[13];
                copied = (uint16_t)(flen - 18);
                if (copied > max_len) copied = max_len;
                for (uint16_t i = 0; i < copied; i++) out_payload[i] = eth[14 + i];
            }
            uint32_t eor = (cur == 7) ? (1U << 30) : 0U;
            r8169_rx_descs[cur].opts1 = (1U << 31) | eor | 2000U;
            nic_rx_cur = (cur + 1) & 7;
            __asm__ volatile ("wbinvd" ::: "memory");
            net_outw((uint16_t)(net_io_base + 0x3E), 0xFFFF);
            if (copied > 0) return copied;
        }
    }
    else if (net_drv_type == NIC_RTL8139)
    {
        for (int g = 0; g < 16; g++)
        {
            if (net_inb((uint16_t)(net_io_base + 0x37)) & 0x01) return 0;
            uint8_t* pkt = &net_rx_ring[net_rx_offset];
            uint16_t status  = (uint16_t)pkt[0] | ((uint16_t)pkt[1] << 8);
            uint16_t pkt_len = (uint16_t)pkt[2] | ((uint16_t)pkt[3] << 8);
            if (!(status & 0x01) || pkt_len < 20 || pkt_len > 1536)
            {
                net_rx_offset = 0;
                net_outw((uint16_t)(net_io_base + 0x38), 0xFFF0);
                return 0;
            }
            uint8_t* eth = pkt + 4;
            int same = 1;
            for (int i = 0; i < 6; i++) if (eth[6 + i] != net_mac[i]) same = 0;
            uint16_t copied = 0;
            if (!same && pkt_len >= 18)
            {
                for (int i = 0; i < 6; i++) src_mac[i] = eth[6 + i];
                *out_ethertype = ((uint16_t)eth[12] << 8) | eth[13];
                copied = (uint16_t)(pkt_len - 18);
                if (copied > max_len) copied = max_len;
                for (uint16_t i = 0; i < copied; i++) out_payload[i] = eth[14 + i];
            }
            net_rx_offset = (uint16_t)((net_rx_offset + pkt_len + 4 + 3) & ~3);
            if (net_rx_offset >= 8192) net_rx_offset -= 8192;
            net_outw((uint16_t)(net_io_base + 0x38), (uint16_t)(net_rx_offset - 16));
            net_outw((uint16_t)(net_io_base + 0x3E), 0x0001);
            if (copied > 0) return copied;
        }
    }
    return 0;
}

static int net_send_packet(uint8_t pkt_type, const void* payload, uint16_t len)
{
if (!net_ready && !net_lan_init()) return 0;
if (len > 1400) len = 1400;
uint8_t* frame = (net_drv_type == NIC_RTL8139) ? net_tx_buf[net_tx_slot] : nic_tx_pkts[nic_tx_cur];
for (int i = 0; i < 6; i++) frame[i] = 0xFF;
for (int i = 0; i < 6; i++) frame[6 + i] = net_mac[i];
frame[12] = LOTOS_ETHERTYPE_HI;
frame[13] = LOTOS_ETHERTYPE_LO;
frame[14] = 'L';
frame[15] = 'T';
frame[16] = pkt_type;
frame[17] = (uint8_t)(len & 0xFF);
frame[18] = (uint8_t)((len >> 8) & 0xFF);
const uint8_t* src = (const uint8_t*)payload;
for (uint16_t i = 0; i < len; i++) frame[19 + i] = src[i];
uint32_t total_len = 19U + (uint32_t)len;
if (total_len < 60)
{
for (uint32_t i = total_len; i < 60; i++) frame[i] = 0;
total_len = 60;
}
if (net_drv_type == NIC_E1000)
{
int cur = nic_tx_cur;
nic_tx_cur = (nic_tx_cur + 1) & 7;
e1000_tx_descs[cur].length = (uint16_t)total_len;
e1000_tx_descs[cur].cmd = 0x0B; // EOP | IFCS | RS
e1000_tx_descs[cur].status = 0;
e1000_write(0x3818, (uint32_t)nic_tx_cur); // TDT
for (int t = 0; t < 100000; t++)
if (e1000_tx_descs[cur].status & 0x01) return 1;
return 1;
}
else if (net_drv_type == NIC_RTL8169)
{
int cur = nic_tx_cur;
nic_tx_cur = (nic_tx_cur + 1) & 7;
uint32_t eor = (cur == 7) ? (1U << 30) : 0U;
r8169_tx_descs[cur].opts2 = 0;
r8169_tx_descs[cur].opts1 = (1U << 31) | eor | (1U << 29) | (1U << 28) | (total_len & 0x3FFF);
__asm__ volatile ("wbinvd" ::: "memory");
        if (net_pci_did == 0x8169) net_outb((uint16_t)(net_io_base + 0x38), 0x40);
        else net_outb((uint16_t)(net_io_base + 0xD9), 0x40); // TPPOLL NPQ dla RTL8111/8102 PCIe
for (int t = 0; t < 100000; t++)
if (!(r8169_tx_descs[cur].opts1 & (1U << 31))) return 1;
return 1;
}
else if (net_drv_type == NIC_RTL8139)
{
int slot = net_tx_slot;
net_tx_slot = (net_tx_slot + 1) & 3;
net_outl((uint16_t)(net_io_base + 0x20 + slot * 4), (uint32_t)frame);
net_outl((uint16_t)(net_io_base + 0x10 + slot * 4), total_len & 0x1FFF);
for (int t = 0; t < 100000; t++)
if (net_inl((uint16_t)(net_io_base + 0x10 + slot * 4)) & (1U << 15)) return 1;
return 1;
}
return 0;
}
static int net_parse_eth_frame(const uint8_t* eth, uint8_t* out_type, uint8_t* out_payload, uint16_t max_len, uint16_t* out_len)
{
if (eth[12] != LOTOS_ETHERTYPE_HI || eth[13] != LOTOS_ETHERTYPE_LO) return 0;
if (eth[14] != 'L' || eth[15] != 'T') return 0;
int same_mac = 1;
for (int i = 0; i < 6; i++) if (eth[6 + i] != net_mac[i]) same_mac = 0;
if (same_mac) return 0;
*out_type = eth[16];
uint16_t dlen = (uint16_t)eth[17] | ((uint16_t)eth[18] << 8);
if (dlen > max_len) dlen = max_len;
for (uint16_t i = 0; i < dlen; i++) out_payload[i] = eth[19 + i];
if (out_len) *out_len = dlen;
return 1;
}
static int net_recv_packet(uint8_t* out_type, uint8_t* out_payload, uint16_t max_len, uint16_t* out_len)
{
if (!net_ready && !net_lan_init()) return 0;
if (net_drv_type == NIC_E1000)
{
for (int g = 0; g < 8; g++)
{
int cur = nic_rx_cur;
if (!(e1000_rx_descs[cur].status & 0x01)) return 0;
int ok = net_parse_eth_frame(nic_rx_pkts[cur], out_type, out_payload, max_len, out_len);
e1000_rx_descs[cur].status = 0;
nic_rx_cur = (cur + 1) & 7;
e1000_write(0x2818, (uint32_t)cur);
if (ok) return 1;
}
return 0;
}
else if (net_drv_type == NIC_RTL8169)
{
for (int g = 0; g < 8; g++)
{
int cur = nic_rx_cur;
if (r8169_rx_descs[cur].opts1 & (1U << 31)) return 0;
int ok = net_parse_eth_frame(nic_rx_pkts[cur], out_type, out_payload, max_len, out_len);
uint32_t eor = (cur == 7) ? (1U << 30) : 0U;
r8169_rx_descs[cur].opts1 = (1U << 31) | eor | 2000U;
nic_rx_cur = (cur + 1) & 7;
if (ok) return 1;
}
return 0;
}
else if (net_drv_type == NIC_RTL8139)
{
for (int g = 0; g < 16; g++)
{
if (net_inb((uint16_t)(net_io_base + 0x37)) & 0x01) return 0;
uint8_t* pkt = &net_rx_ring[net_rx_offset];
uint16_t status  = (uint16_t)pkt[0] | ((uint16_t)pkt[1] << 8);
uint16_t pkt_len = (uint16_t)pkt[2] | ((uint16_t)pkt[3] << 8);
if (!(status & 0x01) || pkt_len < 20 || pkt_len > 1536)
{
net_rx_offset = 0;
net_outw((uint16_t)(net_io_base + 0x38), 0xFFF0);
return 0;
}
int ok = net_parse_eth_frame(pkt + 4, out_type, out_payload, max_len, out_len);
net_rx_offset = (uint16_t)((net_rx_offset + pkt_len + 4 + 3) & ~3);
if (net_rx_offset >= 8192) net_rx_offset -= 8192;
net_outw((uint16_t)(net_io_base + 0x38), (uint16_t)(net_rx_offset - 16));
net_outw((uint16_t)(net_io_base + 0x3E), 0x0001);
if (ok) return 1;
}
}
return 0;
}
static void net_print_hex_byte(uint8_t b)
{
const char* h = "0123456789ABCDEF";
char s[3] = {h[(b >> 4) & 0xF], h[b & 0xF], 0};
sh_print(s);
}
static void cmd_lan_info(void)
{
if (net_lan_init())
{
const char* chip = (net_drv_type == NIC_E1000) ? "Intel PRO/1000 (Zintegrowana)" :
(net_drv_type == NIC_PCNET ? "AMD PCnet-PCI II (VirtualBox/PCI)" : (net_drv_type == NIC_VIA ? "VIA Rhine II/III LAN" : (net_drv_type == NIC_GENERIC ? "Broadcom/Atheros/SiS PCI LAN" : (net_drv_type == NIC_RTL8169 ? "Realtek RTL8111/8168/8101 (Zintegrowana)" : "Realtek RTL8139"))));
sh_print_color("[LAN] Port sieciowy plyty glownej: ", 0x0000FF00);
sh_println(chip);
sh_print("      Adres MAC: ");
for (int i = 0; i < 6; i++) { net_print_hex_byte(net_mac[i]); if (i < 5) sh_print(":"); }
sh_println("");
if (net_link_up())
sh_print_color("      Kabel LAN: PODLACZONY (LINK UP)\n", 0x0000FFFF);
else
sh_print_color("      Kabel LAN: BRAK POLACZENIA (PODLACZ KABEL SIECIOWY)\n", 0x00FFAA00);
}
else if (net_pci_found)
{
sh_print_color("[LAN] Wykryto zintegrowany kontroler LAN (VID=0x", 0x00FFFF00);
net_print_hex_byte((uint8_t)(net_pci_vid >> 8)); net_print_hex_byte((uint8_t)(net_pci_vid & 0xFF));
sh_print(" DID=0x");
net_print_hex_byte((uint8_t)(net_pci_did >> 8)); net_print_hex_byte((uint8_t)(net_pci_did & 0xFF));
sh_println(") - nieobslugiwany chipset.");
}
else
{
sh_print_color("[LAN] Nie wykryto wbudowanego portu sieciowego Ethernet (sprawdz BIOS -> Onboard LAN).\n", 0x00FF4444);
}
}
static void cmd_lan_send(const char* msg)
{
while (*msg == ' ') msg++;
if (*msg == 0) { sh_println("Uzycie: lansend "); return; }
if (!net_lan_init()) { sh_print_color("[LAN] Brak aktywnego portu sieciowego!\n", 0x00FF4444); return; }
uint16_t len = 0;
while (msg[len] && len < 1000) len++;
if (net_send_packet(1, msg, len))
{
sh_print_color("[LAN ->] Wyslano przez kabel sieciowy: ", 0x0000FF00);
sh_println(msg);
}
else sh_print_color("[LAN] Blad wysylania!\n", 0x00FF4444);
}
static void cmd_lan_send_file(const char* fname)
{
while (*fname == ' ') fname++;
if (*fname == 0) { sh_println("Uzycie: lanfile <nazwa_pliku_na_C>"); return; }
if (!net_lan_init()) { sh_print_color("[LAN] Brak aktywnego portu sieciowego!\n", 0x00FF4444); return; }
if (!global_vol.mounted) auto_mount_or_create_fat32(&global_vol);
static uint8_t fbuf[32768];
unsigned int fsz = 0;
if (!fat32_read_file(&global_vol, fname, fbuf, 32768, &fsz))
{
sh_print_color("[LAN] Nie znaleziono pliku na dysku C:!\n", 0x00FF4444);
return;
}
uint8_t hdr[20];
for (int i = 0; i < 16; i++) hdr[i] = (i < 15 && fname[i]) ? (uint8_t)fname[i] : 0;
hdr[16] = (uint8_t)(fsz & 0xFF);
hdr[17] = (uint8_t)((fsz >> 8) & 0xFF);
hdr[18] = (uint8_t)((fsz >> 16) & 0xFF);
hdr[19] = (uint8_t)((fsz >> 24) & 0xFF);
net_send_packet(2, hdr, 20);
for (unsigned int off = 0; off < fsz; off += 1024)
{
uint16_t chunk = (fsz - off > 1024) ? 1024 : (uint16_t)(fsz - off);
net_send_packet(3, &fbuf[off], chunk);
for (volatile int d = 0; d < 100000; d++);
}
sh_print_color("[LAN ->] Wyslano caly plik przez kabel sieciowy!\n", 0x0000FF00);
}
static void cmd_lan_recv(void)
{
if (!net_lan_init()) { sh_print_color("[LAN] Brak aktywnego portu sieciowego!\n", 0x00FF4444); return; }
sh_print_color("[LAN] Nasluchiwanie portu sieciowego... [ESC = Zakoncz]\n", 0x0000FFFF);
static uint8_t rx_buf[1404];
static uint8_t rx_file_buf[32768];
char rx_fname[16] = "ODEBRANY.DAT";
unsigned int rx_expected = 0, rx_got = 0;
while (1)
{
if (sh_get_char() == 27) { sh_println("[LAN] Zakonczono nasluchiwanie."); return; }
uint8_t ptype = 0;
uint16_t plen = 0;
if (net_recv_packet(&ptype, rx_buf, 1400, &plen))
{
if (ptype == 1)
{
rx_buf[plen] = 0;
sh_print_color("[LAN <-] Wiadomosc: ", 0x0000FF00);
sh_println((const char*)rx_buf);
}
else if (ptype == 2 && plen >= 20)
{
for (int i = 0; i < 15; i++) rx_fname[i] = (char)rx_buf[i];
rx_fname[15] = 0;
rx_expected = (uint32_t)rx_buf[16] | ((uint32_t)rx_buf[17] << 8) |
((uint32_t)rx_buf[18] << 16) | ((uint32_t)rx_buf[19] << 24);
rx_got = 0;
sh_print_color("[LAN <-] Odbieranie pliku: ", 0x00FFFF00);
sh_println(rx_fname);
}
else if (ptype == 3 && rx_expected > 0)
{
for (uint16_t i = 0; i < plen && rx_got < 32768; i++)
rx_file_buf[rx_got++] = rx_buf[i];
if (rx_got >= rx_expected)
{
if (!global_vol.mounted) auto_mount_or_create_fat32(&global_vol);
fat32_write_file(&global_vol, rx_fname, rx_file_buf, rx_expected);
sh_print_color("[LAN <-] Zapisano odebrany plik na C:: ", 0x0000FF00);
sh_println(rx_fname);
rx_expected = 0;
}
}
}
}
}
#endif
