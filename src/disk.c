
#include "disk.h"

// Funkcje z powłoki LOTOS OS (zdefiniowane w commands.c bez static)
extern void sh_draw_glyph(int x, int y, char c, unsigned int fg, unsigned int bg);
extern char sh_get_char(void);
extern void sh_render_screen(int force_full);
extern int  string_equals(const char* a, const char* b);

#define SH_KEY_UP    0x11
#define SH_KEY_DOWN  0x12
#define SH_KEY_LEFT  0x13
#define SH_KEY_RIGHT 0x14

// Globalnie zamontowany wolumin (współdzielony z terminalem, Notatnikiem i LASM)
MountedVolume global_vol = {0};

// Porty kontrolera IDE / ATA Primary Master
#define ATA_DATA        0x1F0
#define ATA_ERROR       0x1F1
#define ATA_SEC_COUNT   0x1F2
#define ATA_LBA_LO      0x1F3
#define ATA_LBA_MID     0x1F4
#define ATA_LBA_HI      0x1F5
#define ATA_DRIVE_HEAD  0x1F6
#define ATA_STATUS      0x1F7
#define ATA_COMMAND     0x1F7

#define ATA_SR_BSY      0x80
#define ATA_SR_DRQ      0x08
#define ATA_SR_ERR      0x01

static int ata_present = 0;
static unsigned int ata_total_sectors = 0;

static inline unsigned char io_inb(unsigned short port)
{
    unsigned char val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

static inline void io_outb(unsigned short port, unsigned char val)
{
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline unsigned short io_inw(unsigned short port)
{
    unsigned short val;
    __asm__ volatile ("inw %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

static inline void io_outw(unsigned short port, unsigned short val)
{
    __asm__ volatile ("outw %0, %1" : : "a"(val), "Nd"(port));
}

static void ata_wait_not_busy(void)
{
    while (io_inb(ATA_STATUS) & ATA_SR_BSY);
}

static int ata_wait_drq(void)
{
    while (1)
    {
        unsigned char st = io_inb(ATA_STATUS);
        if (st & ATA_SR_ERR) return 0;
        if (!(st & ATA_SR_BSY) && (st & ATA_SR_DRQ)) return 1;
    }
}


// ================= NATYWNY STEROWNIK DYSKOW SATA AHCI (DMA MMIO) =================

typedef volatile struct {
    unsigned int clb;       // Command List Base Address
    unsigned int clbu;
    unsigned int fb;        // FIS Base Address
    unsigned int fbu;
    unsigned int is;        // Interrupt Status
    unsigned int ie;        // Interrupt Enable
    unsigned int cmd;       // Command and Status
    unsigned int rsv0;
    unsigned int tfd;       // Task File Data
    unsigned int sig;       // Signature
    unsigned int ssts;      // SATA Status (SCR0: SStatus)
    unsigned int sctl;      // SATA Control (SCR2: SControl)
    unsigned int serr;      // SATA Error (SCR1: SError)
    unsigned int sact;      // SATA Active (SCR3: SActive)
    unsigned int ci;        // Command Issue
    unsigned int sntf;
    unsigned int fbs;
    unsigned int rsv1[11];
    unsigned int vendor[4];
} __attribute__((packed)) HbaPort;

typedef volatile struct {
    unsigned int cap;       // Host Capability
    unsigned int ghc;       // Global Host Control
    unsigned int is;        // Interrupt Status
    unsigned int pi;        // Ports Implemented
    unsigned int vs;        // Version
    unsigned int ccc_ctl;
    unsigned int ccc_pts;
    unsigned int em_loc;
    unsigned int em_ctl;
    unsigned int cap2;
    unsigned int bohc;
    unsigned char rsv[116];
    unsigned char vendor[96];
    HbaPort ports[32];
} __attribute__((packed)) HbaMem;

typedef struct {
    unsigned char cfl:5;
    unsigned char a:1;
    unsigned char w:1;
    unsigned char p:1;
    unsigned char r:1;
    unsigned char b:1;
    unsigned char c:1;
    unsigned char rsv0:1;
    unsigned char pmp:4;
    unsigned short prdtl;
    volatile unsigned int prdbc;
    unsigned int ctba;
    unsigned int ctbau;
    unsigned int rsv1[4];
} __attribute__((packed)) HbaCmdHeader;

typedef struct {
    unsigned int dba;
    unsigned int dbau;
    unsigned int rsv0;
    unsigned int dbc:22;
    unsigned int rsv1:9;
    unsigned int i:1;
} __attribute__((packed)) HbaPrdtEntry;

typedef struct {
    unsigned char cfis[64];
    unsigned char acmd[16];
    unsigned char rsv[48];
    HbaPrdtEntry prdt_entry[1];
} __attribute__((packed)) HbaCmdTable;

typedef struct {
    unsigned char fis_type; // 0x27 = Register Host to Device
    unsigned char pmport:4;
    unsigned char rsv0:3;
    unsigned char c:1;
    unsigned char command;
    unsigned char featurel;
    unsigned char lba0;
    unsigned char lba1;
    unsigned char lba2;
    unsigned char device;
    unsigned char lba3;
    unsigned char lba4;
    unsigned char lba5;
    unsigned char featureh;
    unsigned char countl;
    unsigned char counth;
    unsigned char icc;
    unsigned char control;
    unsigned char rsv1[4];
} __attribute__((packed)) FisRegH2D;

static int ahci_active = 0;
static HbaPort* ahci_port = 0;

// Wyrównane bufory DMA w pamięci RAM dla kontrolera SATA AHCI
static unsigned char ahci_clb_mem[1024]   __attribute__((aligned(1024)));
static unsigned char ahci_fb_mem[256]     __attribute__((aligned(256)));
static unsigned char ahci_ctba_mem[256]   __attribute__((aligned(128)));
static unsigned char ahci_dma_buf[512]    __attribute__((aligned(16)));

static void ahci_stop_cmd(HbaPort* port)
{
    port->cmd &= ~0x0001; // ST = 0
    port->cmd &= ~0x0010; // FRE = 0
    while (1)
    {
        if (port->cmd & 0x4000) continue; // FR
        if (port->cmd & 0x8000) continue; // CR
        break;
    }
}

static void ahci_start_cmd(HbaPort* port)
{
    while (port->cmd & 0x8000); // Czekaj aż CR == 0
    port->cmd |= 0x0010; // FRE = 1
    port->cmd |= 0x0001; // ST = 1
}

static int ahci_send_ata_cmd(unsigned char cmd, unsigned int lba, int is_write)
{
    if (!ahci_active || !ahci_port) return 0;

    ahci_port->is = (unsigned int)-1; // Czyścimy flagi przerwań

    HbaCmdHeader* cmdheader = (HbaCmdHeader*)ahci_clb_mem;
    cmdheader->cfl = sizeof(FisRegH2D) / sizeof(unsigned int);
    cmdheader->w = is_write ? 1 : 0;
    cmdheader->prdtl = 1;

    HbaCmdTable* cmdtbl = (HbaCmdTable*)ahci_ctba_mem;
    for (int i = 0; i < (int)sizeof(HbaCmdTable); i++)
        ((unsigned char*)cmdtbl)[i] = 0;

    cmdtbl->prdt_entry[0].dba  = (unsigned int)ahci_dma_buf;
    cmdtbl->prdt_entry[0].dbau = 0;
    cmdtbl->prdt_entry[0].dbc  = 511; // 512 bajtów - 1
    cmdtbl->prdt_entry[0].i    = 1;

    FisRegH2D* cmdfis = (FisRegH2D*)(&cmdtbl->cfis[0]);
    cmdfis->fis_type = 0x27; // Register H2D
    cmdfis->c        = 1;    // Command
    cmdfis->command  = cmd;

    cmdfis->lba0 = (unsigned char)(lba & 0xFF);
    cmdfis->lba1 = (unsigned char)((lba >> 8) & 0xFF);
    cmdfis->lba2 = (unsigned char)((lba >> 16) & 0xFF);
    cmdfis->device = 1 << 6; // Tryb LBA

    cmdfis->lba3 = (unsigned char)((lba >> 24) & 0xFF);
    cmdfis->lba4 = 0;
    cmdfis->lba5 = 0;

    cmdfis->countl = 1;
    cmdfis->counth = 0;

    int spin = 0;
    while ((ahci_port->tfd & (0x80 | 0x08)) && spin < 1000000) spin++;
    if (spin == 1000000) return 0;

    ahci_port->ci = 1 << 0; // Uruchamiamy slot 0 na kontrolerze SATA!

    while (1)
    {
        if ((ahci_port->ci & (1 << 0)) == 0) break;
        if (ahci_port->is & (1 << 30)) return 0; // Task File Error
    }
    if (ahci_port->is & (1 << 30)) return 0;

    return 1;
}

int pci_scan_sata(SataControllerInfo* info) { info->found = 0; for (int b=0; b<8; b++) for (int s=0; s<32; s++) { unsigned int a=(b<<16)|(s<<11)|0x80000000; __asm__ volatile("outl %0,%1"::"a"(a),"Nd"((unsigned short)0xCF8)); unsigned int id; __asm__ volatile("inl %1,%0":"=a"(id):"Nd"((unsigned short)0xCFC)); if((id&0xFFFF)==0xFFFF) continue; unsigned int ca=a|0x08; __asm__ volatile("outl %0,%1"::"a"(ca),"Nd"((unsigned short)0xCF8)); unsigned int cr; __asm__ volatile("inl %1,%0":"=a"(cr):"Nd"((unsigned short)0xCFC)); if(((cr>>24)&0xFF)==0x01 && ((cr>>16)&0xFF)==0x06) { info->found=1; info->bus=b; info->slot=s; info->func=0; info->vendor_id=id&0xFFFF; info->device_id=(id>>16)&0xFFFF; info->prog_if=(cr>>8)&0xFF; unsigned int ba=a|0x24; __asm__ volatile("outl %0,%1"::"a"(ba),"Nd"((unsigned short)0xCF8)); unsigned int abar; __asm__ volatile("inl %1,%0":"=a"(abar):"Nd"((unsigned short)0xCFC)); info->abar=abar&0xFFFFFFF0; return 1; } } return 0; }
static int ahci_init_controller(void)
{
    SataControllerInfo sata;
    if (!pci_scan_sata(&sata) || sata.abar == 0)
        return 0;

    // Włączamy Bus Mastering (bit 2) i Memory Space (bit 1) w rejestrze Command PCI (offset 0x04)
    unsigned int pci_cmd_addr = (unsigned int)((sata.bus << 16) | (sata.slot << 11) | 0x04 | 0x80000000);
    __asm__ volatile ("outl %0, %1" : : "a"(pci_cmd_addr), "Nd"((unsigned short)0xCF8));
    unsigned int pci_cmd;
    __asm__ volatile ("inl %1, %0" : "=a"(pci_cmd) : "Nd"((unsigned short)0xCFC));
    pci_cmd |= 0x06;
    __asm__ volatile ("outl %0, %1" : : "a"(pci_cmd_addr), "Nd"((unsigned short)0xCF8));
    __asm__ volatile ("outl %0, %1" : : "a"(pci_cmd), "Nd"((unsigned short)0xCFC));

    HbaMem* abar = (HbaMem*)sata.abar;
    abar->ghc |= (1U << 31); // AHCI Enable (AE)

    unsigned int pi = abar->pi;
    for (int i = 0; i < 32; i++)
    {
        if (pi & (1U << i))
        {
            unsigned int ssts = abar->ports[i].ssts;
            unsigned char det = ssts & 0x0F;
            unsigned char ipm = (ssts >> 8) & 0x0F;
            // DET == 3 oznacza wykryty dysk fizyczny SATA, IPM == 1 aktywne zasilanie
            if (det == 3 && ipm == 1 && abar->ports[i].sig == 0x00000101)
            {
                ahci_port = &abar->ports[i];
                ahci_stop_cmd(ahci_port);

                for (int b = 0; b < 1024; b++) ahci_clb_mem[b] = 0;
                for (int b = 0; b < 256; b++)  ahci_fb_mem[b] = 0;

                ahci_port->clb  = (unsigned int)ahci_clb_mem;
                ahci_port->clbu = 0;
                ahci_port->fb   = (unsigned int)ahci_fb_mem;
                ahci_port->fbu  = 0;

                HbaCmdHeader* cmdheader = (HbaCmdHeader*)ahci_clb_mem;
                cmdheader[0].ctba  = (unsigned int)ahci_ctba_mem;
                cmdheader[0].ctbau = 0;

                ahci_start_cmd(ahci_port);
                ahci_active = 1;

                // Wysyłamy IDENTIFY DEVICE (0xEC) przez SATA DMA, żeby pobrać liczbę sektorów
                if (ahci_send_ata_cmd(0xEC, 0, 0))
                {
                    unsigned short* id_buf = (unsigned short*)ahci_dma_buf;
                    ata_total_sectors = ((unsigned int)id_buf[61] << 16) | id_buf[60];
                    ata_present = (ata_total_sectors > 0) ? 1 : 0;
                    return ata_present;
                }
                ahci_active = 0;
            }
        }
    }
    return 0;
}

int ata_init(void)
{
    if (ahci_init_controller()) return 1;
    io_outb(ATA_DRIVE_HEAD, 0xA0);
    for (int i = 0; i < 1000; i++) io_inb(ATA_STATUS);

    io_outb(ATA_SEC_COUNT, 0);
    io_outb(ATA_LBA_LO, 0);
    io_outb(ATA_LBA_MID, 0);
    io_outb(ATA_LBA_HI, 0);
    io_outb(ATA_COMMAND, 0xEC); // IDENTIFY DEVICE

    unsigned char st = io_inb(ATA_STATUS);
    if (st == 0)
    {
        ata_present = 0;
        return 0;
    }

    ata_wait_not_busy();
    if (io_inb(ATA_LBA_MID) != 0 || io_inb(ATA_LBA_HI) != 0)
    {
        ata_present = 0;
        return 0;
    }

    if (!ata_wait_drq())
    {
        ata_present = 0;
        return 0;
    }

    unsigned short id_buf[256];
    for (int i = 0; i < 256; i++)
        id_buf[i] = io_inw(ATA_DATA);

    ata_total_sectors = ((unsigned int)id_buf[61] << 16) | id_buf[60];
    ata_present = (ata_total_sectors > 0) ? 1 : 0;
    return ata_present;
}

unsigned int ata_get_total_sectors(void)
{
    return ata_total_sectors;
}

int ata_read_sector(unsigned int lba, unsigned char* buffer)
{
    if (!ata_present) return 0;
    if (ahci_active)
    {
        if (!ahci_send_ata_cmd(0x25, lba, 0)) return 0;
        for (int i = 0; i < 512; i++) buffer[i] = ahci_dma_buf[i];
        return 1;
    }

    ata_wait_not_busy();
    io_outb(ATA_DRIVE_HEAD, 0xE0 | ((lba >> 24) & 0x0F));
    io_outb(ATA_SEC_COUNT, 1);
    io_outb(ATA_LBA_LO,  (unsigned char)(lba & 0xFF));
    io_outb(ATA_LBA_MID, (unsigned char)((lba >> 8) & 0xFF));
    io_outb(ATA_LBA_HI,  (unsigned char)((lba >> 16) & 0xFF));
    io_outb(ATA_COMMAND, 0x20); // READ SECTORS

    if (!ata_wait_drq()) return 0;

    __asm__ volatile ("rep insw" : "+D"(buffer) : "d"(ATA_DATA), "c"(256) : "memory");

    return 1;
}

int ata_write_sector(unsigned int lba, const unsigned char* buffer)
{
    if (!ata_present) return 0;
    if (ahci_active)
    {
        for (int i = 0; i < 512; i++) ahci_dma_buf[i] = buffer[i];
        return ahci_send_ata_cmd(0x35, lba, 1);
    }

    ata_wait_not_busy();
    io_outb(ATA_DRIVE_HEAD, 0xE0 | ((lba >> 24) & 0x0F));
    io_outb(ATA_SEC_COUNT, 1);
    io_outb(ATA_LBA_LO,  (unsigned char)(lba & 0xFF));
    io_outb(ATA_LBA_MID, (unsigned char)((lba >> 8) & 0xFF));
    io_outb(ATA_LBA_HI,  (unsigned char)((lba >> 16) & 0xFF));
    io_outb(ATA_COMMAND, 0x30); // WRITE SECTORS

    if (!ata_wait_drq()) return 0;

    __asm__ volatile ("rep outsw" : "+S"(buffer) : "d"(ATA_DATA), "c"(256));

    io_outb(ATA_COMMAND, 0xE7); // CACHE FLUSH
    ata_wait_not_busy();
    return 1;
}

// ================= MBR, WERYFIKACJA PUSTEGO OBSZARU I DZIELENIE PARTYCJI =================

const char* mbr_type_name(unsigned char type)
{
    if (type == PART_EMPTY)     return "PUSTA (WOLNE) ";
    if (type == PART_FAT16)     return "FAT16 (RO)    ";
    if (type == PART_NTFS)      return "NTFS / WIN XP ";
    if (type == PART_FAT32_CHS) return "FAT32 (RW)    ";
    if (type == PART_FAT32_LBA) return "FAT32 LBA (RW)";
    if (type == PART_LINUX)     return "LINUX EXT (RO)";
    return "INNY SYSTEM   ";
}

int mbr_read_partitions(MbrPartition parts[4])
{
    unsigned char mbr[512];
    if (!ata_read_sector(0, mbr)) return 0;

    if (mbr[510] != 0x55 || mbr[511] != 0xAA)
    {
        for (int i = 0; i < 4; i++)
        {
            parts[i].bootable = 0;
            parts[i].type = 0;
            parts[i].lba_start = 0;
            parts[i].sector_count = 0;
        }
        return 1;
    }

    for (int i = 0; i < 4; i++)
    {
        unsigned char* p = &mbr[446 + i * 16];
        parts[i].bootable     = p[0];
        parts[i].chs_start[0] = p[1];
        parts[i].chs_start[1] = p[2];
        parts[i].chs_start[2] = p[3];
        parts[i].type         = p[4];
        parts[i].chs_end[0]   = p[5];
        parts[i].chs_end[1]   = p[6];
        parts[i].chs_end[2]   = p[7];
        parts[i].lba_start    = (unsigned int)p[8] | ((unsigned int)p[9] << 8) |
                                ((unsigned int)p[10] << 16) | ((unsigned int)p[11] << 24);
        parts[i].sector_count = (unsigned int)p[12] | ((unsigned int)p[13] << 8) |
                                ((unsigned int)p[14] << 16) | ((unsigned int)p[15] << 24);
    }
    return 1;
}

int mbr_write_partitions(const MbrPartition parts[4])
{
    unsigned char mbr[512];
    if (!ata_read_sector(0, mbr)) return 0;

    for (int i = 0; i < 4; i++)
    {
        unsigned char* p = &mbr[446 + i * 16];
        p[0]  = parts[i].bootable;
        p[1]  = parts[i].chs_start[0];
        p[2]  = parts[i].chs_start[1];
        p[3]  = parts[i].chs_start[2];
        p[4]  = parts[i].type;
        p[5]  = parts[i].chs_end[0];
        p[6]  = parts[i].chs_end[1];
        p[7]  = parts[i].chs_end[2];
        p[8]  = (unsigned char)(parts[i].lba_start & 0xFF);
        p[9]  = (unsigned char)((parts[i].lba_start >> 8) & 0xFF);
        p[10] = (unsigned char)((parts[i].lba_start >> 16) & 0xFF);
        p[11] = (unsigned char)((parts[i].lba_start >> 24) & 0xFF);
        p[12] = (unsigned char)(parts[i].sector_count & 0xFF);
        p[13] = (unsigned char)((parts[i].sector_count >> 8) & 0xFF);
        p[14] = (unsigned char)((parts[i].sector_count >> 16) & 0xFF);
        p[15] = (unsigned char)((parts[i].sector_count >> 24) & 0xFF);
    }

    mbr[510] = 0x55;
    mbr[511] = 0xAA;
    return ata_write_sector(0, mbr);
}

/**
 * Sprawdza i czyści (zeruje) obszar odzielony pod nową partycję:
 * 1. Weryfikuje granice fizyczne dysku.
 * 2. Zeruje pierwsze 64 sektory nowej partycji (VBR, FSInfo, FAT, stare sygnatury).
 * 3. Odczytuje z powrotem wyzerowane sektory i weryfikuje, czy wszystkie bajty == 0x00 (test powierzchni).
 */
int disk_verify_and_wipe_range(unsigned int start_lba, unsigned int sector_count)
{
    if (!ata_present || sector_count < 64) return 0;
    if (start_lba + sector_count > ata_total_sectors) return 0;

    unsigned char zero_sec[512];
    unsigned char check_sec[512];
    for (int i = 0; i < 512; i++) zero_sec[i] = 0;

    unsigned int sectors_to_wipe = (sector_count < 64) ? sector_count : 64;

    // 1. Czyszczenie nagłówków nowej partycji (usuwa ślady po poprzednich systemach plików)
    for (unsigned int s = 0; s < sectors_to_wipe; s++)
    {
        if (!ata_write_sector(start_lba + s, zero_sec))
            return 0;
    }

    // 2. Weryfikacja odczytu (czy dysk poprawnie zapisał puste sektory i brak bad sectorów na starcie)
    for (unsigned int s = 0; s < sectors_to_wipe; s++)
    {
        if (!ata_read_sector(start_lba + s, check_sec))
            return 0;
        for (int b = 0; b < 512; b++)
        {
            if (check_sec[b] != 0)
                return 0; // Błąd weryfikacji zapisu!
        }
    }

    // 3. Test końcowego sektora nowej partycji (weryfikacja dostępności końca woluminu)
    if (!ata_read_sector(start_lba + sector_count - 1, check_sec))
        return 0;

    return 1; // Obszar jest czysty, sprawdzony i gotowy!
}

int disk_split_partition(int part_idx, unsigned int first_part_mb, int format_second_fat32, const char* new_label)
{
    if (part_idx < 0 || part_idx > 3) return 0;

    MbrPartition parts[4];
    if (!mbr_read_partitions(parts)) return 0;

    if (parts[part_idx].type == PART_EMPTY || parts[part_idx].sector_count < 65536)
        return 0;

    int free_slot = -1;
    for (int i = 0; i < 4; i++)
    {
        if (parts[i].type == PART_EMPTY)
        {
            free_slot = i;
            break;
        }
    }
    if (free_slot == -1) return -1;

    unsigned int new_first_sectors = first_part_mb * 2048;
    if (new_first_sectors < 32768 || parts[part_idx].sector_count <= new_first_sectors + 32768)
        return -2;

    unsigned int old_total = parts[part_idx].sector_count;
    unsigned int second_start = parts[part_idx].lba_start + new_first_sectors;
    unsigned int align_rem = second_start % 2048;
    if (align_rem != 0)
        second_start += (2048 - align_rem);

    unsigned int first_actual_sectors = second_start - parts[part_idx].lba_start;
    unsigned int second_sectors = (parts[part_idx].lba_start + old_total) - second_start;

    // Sprawdzamy, czy nowa partycja nie koliduje z żadną inną istniejącą partycją w MBR
    for (int i = 0; i < 4; i++)
    {
        if (i == part_idx || parts[i].type == PART_EMPTY) continue;
unsigned int p_start = parts[i].lba_start;
unsigned int p_end   = parts[i].lba_start + parts[i].sector_count;
if (!(second_start + second_sectors <= p_start || second_start >= p_end))
return -3; // Kolizja z inną partycją!
}
// Czyścimy i weryfikujemy oddzielony obszar przed zapisaniem nowej partycji!
if (!disk_verify_and_wipe_range(second_start, second_sectors))
return -4; // Błąd weryfikacji powierzchni nowego obszaru!
// Aktualizujemy tablicę MBR
parts[part_idx].sector_count = first_actual_sectors;
parts[free_slot].bootable     = 0x00;
parts[free_slot].chs_start[0] = 0xFE; parts[free_slot].chs_start[1] = 0xFF; parts[free_slot].chs_start[2] = 0xFF;
parts[free_slot].type         = format_second_fat32 ? PART_FAT32_LBA : 0x83;
parts[free_slot].chs_end[0]   = 0xFE; parts[free_slot].chs_end[1]   = 0xFF; parts[free_slot].chs_end[2]   = 0xFF;
parts[free_slot].lba_start    = second_start;
parts[free_slot].sector_count = second_sectors;
if (!mbr_write_partitions(parts)) return 0;
if (format_second_fat32)
{
return fat32_format_partition(free_slot, new_label);
}
return 1;
}
// ================= FORMATER FAT32 (MKFS.FAT32) =================
int fat32_format_partition(int part_idx, const char* label)
{
if (part_idx < 0 || part_idx > 3) return 0;
MbrPartition parts[4];
if (!mbr_read_partitions(parts)) return 0;
if (parts[part_idx].sector_count < 65536) return 0;
unsigned int part_lba = parts[part_idx].lba_start;
unsigned int total_secs = parts[part_idx].sector_count;
// Najpierw weryfikujemy i czyścimy początek partycji
if (!disk_verify_and_wipe_range(part_lba, total_secs))
return 0;
parts[part_idx].type = PART_FAT32_LBA;
mbr_write_partitions(parts);
unsigned char sec_per_clus = 8;
if (total_secs >= 16777216) sec_per_clus = 16;
if (total_secs >= 33554432) sec_per_clus = 32;
unsigned short reserved_secs = 32;
unsigned char num_fats = 2;
unsigned int tmp1 = total_secs - reserved_secs;
unsigned int tmp2 = (256 * sec_per_clus) + num_fats;
tmp2 /= 2;
unsigned int fat_size_secs = (tmp1 + (tmp2 - 1)) / tmp2;
unsigned char sec[512];
for (int i = 0; i < 512; i++) sec[i] = 0;
sec[0] = 0xEB; sec[1] = 0x58; sec[2] = 0x90;
const char* oem = "LOTOSOS2";
for (int i = 0; i < 8; i++) sec[3 + i] = oem[i];
sec[11] = 0x00; sec[12] = 0x02;
sec[13] = sec_per_clus;
sec[14] = (unsigned char)(reserved_secs & 0xFF);
sec[15] = (unsigned char)((reserved_secs >> 8) & 0xFF);
sec[16] = num_fats;
sec[21] = 0xF8;
sec[24] = 63; sec[25] = 0;
sec[26] = 255; sec[27] = 0;
sec[28] = (unsigned char)(part_lba & 0xFF);
sec[29] = (unsigned char)((part_lba >> 8) & 0xFF);
sec[30] = (unsigned char)((part_lba >> 16) & 0xFF);
sec[31] = (unsigned char)((part_lba >> 24) & 0xFF);
sec[32] = (unsigned char)(total_secs & 0xFF);
sec[33] = (unsigned char)((total_secs >> 8) & 0xFF);
sec[34] = (unsigned char)((total_secs >> 16) & 0xFF);
sec[35] = (unsigned char)((total_secs >> 24) & 0xFF);
sec[36] = (unsigned char)(fat_size_secs & 0xFF);
sec[37] = (unsigned char)((fat_size_secs >> 8) & 0xFF);
sec[38] = (unsigned char)((fat_size_secs >> 16) & 0xFF);
sec[39] = (unsigned char)((fat_size_secs >> 24) & 0xFF);
sec[44] = 2; sec[45] = 0; sec[46] = 0; sec[47] = 0;
sec[48] = 1; sec[49] = 0;
sec[50] = 6; sec[51] = 0;
sec[64] = 0x80;
sec[66] = 0x29;
sec[67] = 0x12; sec[68] = 0x34; sec[69] = 0x56; sec[70] = 0x78;
for (int i = 0; i < 11; i++) sec[71 + i] = ' ';
for (int i = 0; label != 0 && label[i] != '\0' && i < 11; i++)
sec[71 + i] = label[i];
const char* fstype = "FAT32   ";
for (int i = 0; i < 8; i++) sec[82 + i] = fstype[i];
sec[510] = 0x55;
sec[511] = 0xAA;
if (!ata_write_sector(part_lba, sec)) return 0;
ata_write_sector(part_lba + 6, sec);
unsigned char fsinfo[512];
for (int i = 0; i < 512; i++) fsinfo[i] = 0;
fsinfo[0] = 'R'; fsinfo[1] = 'R'; fsinfo[2] = 'a'; fsinfo[3] = 'A';
fsinfo[484] = 'r'; fsinfo[485] = 'r'; fsinfo[486] = 'A'; fsinfo[487] = 'a';
fsinfo[488] = 0xFF; fsinfo[489] = 0xFF; fsinfo[490] = 0xFF; fsinfo[491] = 0xFF;
fsinfo[492] = 0x03;
fsinfo[510] = 0x55; fsinfo[511] = 0xAA;
ata_write_sector(part_lba + 1, fsinfo);
unsigned char zero_sec[512];
for (int i = 0; i < 512; i++) zero_sec[i] = 0;
unsigned int fat1_lba = part_lba + reserved_secs;
unsigned int fat2_lba = fat1_lba + fat_size_secs;
unsigned int clear_limit = (fat_size_secs < 128) ? fat_size_secs : 128;
for (unsigned int s = 1; s < clear_limit; s++)
{
ata_write_sector(fat1_lba + s, zero_sec);
ata_write_sector(fat2_lba + s, zero_sec);
}
unsigned char fat0[512];
for (int i = 0; i < 512; i++) fat0[i] = 0;
unsigned int* fat_entries = (unsigned int*)fat0;
fat_entries[0] = 0x0FFFFFF8;
fat_entries[1] = 0x0FFFFFFF;
fat_entries[2] = 0x0FFFFFFF;
ata_write_sector(fat1_lba, fat0);
ata_write_sector(fat2_lba, fat0);
unsigned int data_lba = fat1_lba + (num_fats * fat_size_secs);
for (unsigned int s = 0; s < sec_per_clus; s++)
ata_write_sector(data_lba + s, zero_sec);
return 1;
}
// ================= MONTOWANIE SYSTEMÓW PLIKÓW =================
int fs_mount_partition(int part_idx, MountedVolume* vol)
{
vol->mounted = 0;
if (part_idx < 0 || part_idx > 3) return 0;
MbrPartition parts[4];
if (!mbr_read_partitions(parts)) return 0;
if (parts[part_idx].type == PART_EMPTY) return 0;
unsigned char vbr[512];
if (!ata_read_sector(parts[part_idx].lba_start, vbr)) return 0;
vol->part_index   = part_idx;
vol->part_lba     = parts[part_idx].lba_start;
vol->part_sectors = parts[part_idx].sector_count;
vol->current_path[0] = '/';
vol->current_path[1] = '\0';
// 1. NTFS (Windows XP) -> TRYB READ-ONLY
if (vbr[3] == 'N' && vbr[4] == 'T' && vbr[5] == 'F' && vbr[6] == 'S')
{
vol->mounted   = 1;
vol->fs_type   = FS_NTFS_RO;
vol->read_only = 1;
vol->bytes_per_sec = (unsigned int)vbr[11] | ((unsigned int)vbr[12] << 8);
vol->sec_per_clus  = vbr[13];
const char* lbl = "WIN_XP_NTFS";
for (int i = 0; i < 12; i++) vol->volume_label[i] = lbl[i];
return 1;
}
// 2. FAT32 -> PEŁNY TRYB READ/WRITE
if (vbr[82] == 'F' && vbr[83] == 'A' && vbr[84] == 'T' && vbr[85] == '3' && vbr[86] == '2')
{
vol->mounted       = 1;
vol->fs_type       = FS_FAT32_RW;
vol->read_only     = 0;
vol->bytes_per_sec = (unsigned int)vbr[11] | ((unsigned int)vbr[12] << 8);
vol->sec_per_clus  = vbr[13];
vol->reserved_secs = (unsigned int)vbr[14] | ((unsigned int)vbr[15] << 8);
vol->num_fats      = vbr[16];
vol->fat_size_secs = (unsigned int)vbr[36] | ((unsigned int)vbr[37] << 8) |
((unsigned int)vbr[38] << 16) | ((unsigned int)vbr[39] << 24);
vol->root_cluster  = (unsigned int)vbr[44] | ((unsigned int)vbr[45] << 8) |
((unsigned int)vbr[46] << 16) | ((unsigned int)vbr[47] << 24);
vol->current_dir_cluster = vol->root_cluster;
vol->fat_lba  = vol->part_lba + vol->reserved_secs;
vol->data_lba = vol->fat_lba + (vol->num_fats * vol->fat_size_secs);
for (int i = 0; i < 11; i++) vol->volume_label[i] = (char)vbr[71 + i];
vol->volume_label[11] = '\0';
return 1;
}
// 3. Linux ext2/ext3/ext4 -> READ-ONLY
unsigned char sb[512];
if (ata_read_sector(vol->part_lba + 2, sb))
{
unsigned short magic = (unsigned short)sb[56] | ((unsigned short)sb[57] << 8);
if (magic == 0xEF53)
{
vol->mounted   = 1;
vol->fs_type   = FS_EXT_RO;
vol->read_only = 1;
const char* lbl = "LINUX_EXT_RO";
for (int i = 0; i < 12; i++) vol->volume_label[i] = lbl[i];
return 1;
}
}
vol->mounted   = 1;
vol->fs_type   = FS_FAT16_RO;
vol->read_only = 1;
const char* lbl = "RAW_EMPTY_RO";
for (int i = 0; i < 12; i++) vol->volume_label[i] = lbl[i];
return 1;
}
// ================= KATALOGI I PLIKI FAT32 (DIR, CD, MKDIR, READ, WRITE) =================
static unsigned int fat32_cluster_to_lba(MountedVolume* vol, unsigned int cluster)
{
return vol->data_lba + (cluster - 2) * vol->sec_per_clus;
}
static void fat32_format_83_name(const char* input, char out83[11])
{
for (int i = 0; i < 11; i++) out83[i] = ' ';
int i = 0, pos = 0;
while (input[i] != '\0' && input[i] != '.' && pos < 8)
{
char c = input[i++];
if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
out83[pos++] = c;
}
while (input[i] != '\0' && input[i] != '.') i++;
if (input[i] == '.')
{
i++;
pos = 8;
while (input[i] != '\0' && pos < 11)
{
char c = input[i++];
if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
out83[pos++] = c;
}
}
}
static unsigned int fat32_alloc_cluster(MountedVolume* vol)
{
unsigned char fsec[512];
if (!ata_read_sector(vol->fat_lba, fsec)) return 0;
unsigned int* fat = (unsigned int*)fsec;
for (unsigned int c = 3; c < 128; c++)
{
if ((fat[c] & 0x0FFFFFFF) == 0)
{
fat[c] = 0x0FFFFFFF;
ata_write_sector(vol->fat_lba, fsec);
ata_write_sector(vol->fat_lba + vol->fat_size_secs, fsec);
unsigned char zero[512];
for (int i = 0; i < 512; i++) zero[i] = 0;
unsigned int clus_lba = fat32_cluster_to_lba(vol, c);
for (unsigned int s = 0; s < vol->sec_per_clus; s++)
ata_write_sector(clus_lba + s, zero);
return c;
}
}
return 0;
}
int fs_list_current_dir(MountedVolume* vol, char out_names[32][16], unsigned int out_sizes[32], unsigned char out_is_dir[32])
{
if (!vol->mounted) return 0;
if (vol->fs_type != FS_FAT32_RW)
{
const char* info1 = (vol->fs_type == FS_NTFS_RO) ? "[NTFS_READ_ONLY]" : "[EXT_READ_ONLY]";
for (int i = 0; i < 16; i++) out_names[0][i] = info1[i];
out_sizes[0] = vol->part_sectors * 512;
out_is_dir[0] = 1;
return 1;
}
int count = 0;
unsigned int dir_lba = fat32_cluster_to_lba(vol, vol->current_dir_cluster);
unsigned char sec[512];
for (unsigned int s = 0; s < vol->sec_per_clus && count < 32; s++)
{
if (!ata_read_sector(dir_lba + s, sec)) break;
for (int e = 0; e < 16 && count < 32; e++)
{
unsigned char* entry = &sec[e * 32];
if (entry[0] == 0x00) return count;
if (entry[0] == 0xE5) continue;
if (entry[11] == 0x0F || (entry[11] & 0x08)) continue;
int p = 0;
for (int i = 0; i < 8 && entry[i] != ' '; i++) out_names[count][p++] = (char)entry[i];
if (entry[8] != ' ')
{
out_names[count][p++] = '.';
for (int i = 8; i < 11 && entry[i] != ' '; i++) out_names[count][p++] = (char)entry[i];
}
out_names[count][p] = '\0';
out_sizes[count] = (unsigned int)entry[28] | ((unsigned int)entry[29] << 8) |
((unsigned int)entry[30] << 16) | ((unsigned int)entry[31] << 24);
out_is_dir[count] = (entry[11] & 0x10) ? 1 : 0;
count++;
}
}
return count;
}
int fat32_mkdir(MountedVolume* vol, const char* dirname_83)
{
if (!vol->mounted || vol->read_only || vol->fs_type != FS_FAT32_RW)
return 0;
char target83[11];
fat32_format_83_name(dirname_83, target83);
unsigned int new_clus = fat32_alloc_cluster(vol);
if (new_clus == 0) return 0;
unsigned char dsec[512];
for (int i = 0; i < 512; i++) dsec[i] = 0;
dsec[0] = '.';
for (int i = 1; i < 11; i++) dsec[i] = ' ';
dsec[11] = 0x10;
dsec[20] = (unsigned char)((new_clus >> 16) & 0xFF);
dsec[21] = (unsigned char)((new_clus >> 24) & 0xFF);
dsec[26] = (unsigned char)(new_clus & 0xFF);
dsec[27] = (unsigned char)((new_clus >> 8) & 0xFF);
unsigned int parent_clus = (vol->current_dir_cluster == vol->root_cluster) ? 0 : vol->current_dir_cluster;
dsec[32] = '.'; dsec[33] = '.';
for (int i = 34; i < 43; i++) dsec[i] = ' ';
dsec[43] = 0x10;
dsec[52] = (unsigned char)((parent_clus >> 16) & 0xFF);
dsec[53] = (unsigned char)((parent_clus >> 24) & 0xFF);
dsec[58] = (unsigned char)(parent_clus & 0xFF);
dsec[59] = (unsigned char)((parent_clus >> 8) & 0xFF);
ata_write_sector(fat32_cluster_to_lba(vol, new_clus), dsec);
unsigned int cur_lba = fat32_cluster_to_lba(vol, vol->current_dir_cluster);
unsigned char rsec[512];
for (unsigned int s = 0; s < vol->sec_per_clus; s++)
{
ata_read_sector(cur_lba + s, rsec);
for (int e = 0; e < 16; e++)
{
unsigned char* entry = &rsec[e * 32];
if (entry[0] == 0x00 || entry[0] == 0xE5)
{
for (int i = 0; i < 11; i++) entry[i] = (unsigned char)target83[i];
entry[11] = 0x10;
entry[20] = (unsigned char)((new_clus >> 16) & 0xFF);
entry[21] = (unsigned char)((new_clus >> 24) & 0xFF);
entry[26] = (unsigned char)(new_clus & 0xFF);
entry[27] = (unsigned char)((new_clus >> 8) & 0xFF);
entry[28] = 0; entry[29] = 0; entry[30] = 0; entry[31] = 0;
return ata_write_sector(cur_lba + s, rsec);
}
}
}
return 0;
}
int fat32_cd(MountedVolume* vol, const char* dirname_83)
{
if (!vol->mounted || vol->fs_type != FS_FAT32_RW) return 0;
if (dirname_83[0] == '/' && dirname_83[1] == '\0')
{
vol->current_dir_cluster = vol->root_cluster;
vol->current_path[0] = '/';
vol->current_path[1] = '\0';
return 1;
}
char target83[11];
if (dirname_83[0] == '.' && dirname_83[1] == '.' && dirname_83[2] == '\0')
{
target83[0] = '.'; target83[1] = '.';
for (int i = 2; i < 11; i++) target83[i] = ' ';
}
else
{
fat32_format_83_name(dirname_83, target83);
}
unsigned int cur_lba = fat32_cluster_to_lba(vol, vol->current_dir_cluster);
unsigned char sec[512];
for (unsigned int s = 0; s < vol->sec_per_clus; s++)
{
if (!ata_read_sector(cur_lba + s, sec)) return 0;
for (int e = 0; e < 16; e++)
{
unsigned char* entry = &sec[e * 32];
if (entry[0] == 0x00) return 0;
if (entry[0] == 0xE5 || !(entry[11] & 0x10)) continue;
int match = 1;
for (int i = 0; i < 11; i++)
if (entry[i] != (unsigned char)target83[i]) { match = 0; break; }
if (match)
{
unsigned int clus_hi = (unsigned int)entry[20] | ((unsigned int)entry[21] << 8);
unsigned int clus_lo = (unsigned int)entry[26] | ((unsigned int)entry[27] << 8);
unsigned int clus = (clus_hi << 16) | clus_lo;
if (clus == 0) clus = vol->root_cluster;
vol->current_dir_cluster = clus;
if (clus == vol->root_cluster)
{
vol->current_path[0] = '/';
vol->current_path[1] = '\0';
}
else
{
int p = 0;
vol->current_path[p++] = '/';
for (int i = 0; i < 8 && entry[i] != ' '; i++)
vol->current_path[p++] = (char)entry[i];
vol->current_path[p] = '\0';
}
return 1;
}
}
}
return 0;
}
int fat32_read_file(MountedVolume* vol, const char* filename_83, unsigned char* out_buf, unsigned int max_len, unsigned int* out_size)
{
if (!vol->mounted || vol->fs_type != FS_FAT32_RW) return 0;
char target83[11];
fat32_format_83_name(filename_83, target83);
unsigned int dir_lba = fat32_cluster_to_lba(vol, vol->current_dir_cluster);
unsigned char sec[512];
for (unsigned int s = 0; s < vol->sec_per_clus; s++)
{
if (!ata_read_sector(dir_lba + s, sec)) return 0;
for (int e = 0; e < 16; e++)
{
unsigned char* entry = &sec[e * 32];
if (entry[0] == 0x00) return 0;
if (entry[0] == 0xE5 || entry[11] == 0x0F || (entry[11] & 0x18)) continue;
int match = 1;
for (int i = 0; i < 11; i++)
if (entry[i] != (unsigned char)target83[i]) { match = 0; break; }
if (match)
{
unsigned int clus_hi = (unsigned int)entry[20] | ((unsigned int)entry[21] << 8);
unsigned int clus_lo = (unsigned int)entry[26] | ((unsigned int)entry[27] << 8);
unsigned int clus = (clus_hi << 16) | clus_lo;
unsigned int fsize = (unsigned int)entry[28] | ((unsigned int)entry[29] << 8) |
((unsigned int)entry[30] << 16) | ((unsigned int)entry[31] << 24);
if (out_size) *out_size = fsize;
unsigned int read_bytes = 0;
while (clus >= 2 && clus < 0x0FFFFFF8 && read_bytes < fsize && read_bytes < max_len)
{
unsigned int clus_lba = fat32_cluster_to_lba(vol, clus);
for (unsigned int cs = 0; cs < vol->sec_per_clus && read_bytes < fsize && read_bytes < max_len; cs++)
{
unsigned char dsec[512];
ata_read_sector(clus_lba + cs, dsec);
for (int b = 0; b < 512 && read_bytes < fsize && read_bytes < max_len; b++)
out_buf[read_bytes++] = dsec[b];
}
unsigned int fat_sec = vol->fat_lba + (clus / 128);
unsigned int fat_off = clus % 128;
unsigned char fsec[512];
ata_read_sector(fat_sec, fsec);
clus = ((unsigned int*)fsec)[fat_off] & 0x0FFFFFFF;
}
return 1;
}
}
}
return 0;
}
static void fat32_set_next_cluster(MountedVolume* vol, unsigned int clus, unsigned int next_val)
{
    unsigned int fat_sec = vol->fat_lba + (clus / 128);
    unsigned int fat_off = clus % 128;
    unsigned char fsec[512];
    if (!ata_read_sector(fat_sec, fsec)) return;
    ((unsigned int*)fsec)[fat_off] = next_val;
    ata_write_sector(fat_sec, fsec);
    ata_write_sector(fat_sec + vol->fat_size_secs, fsec);
}

int fat32_write_file(MountedVolume* vol, const char* filename_83, const unsigned char* data, unsigned int size)
{
if (!vol->mounted || vol->read_only || vol->fs_type != FS_FAT32_RW)
return 0;
char target83[11];
fat32_format_83_name(filename_83, target83);
unsigned int free_clus = fat32_alloc_cluster(vol);
if (free_clus == 0) return 0;
unsigned int cur_clus = free_clus, written = 0;
while (1)
{
    unsigned int data_lba = fat32_cluster_to_lba(vol, cur_clus);
    for (unsigned int s = 0; s < vol->sec_per_clus; s++)
    {
        unsigned char dsec[512];
        for (int b = 0; b < 512; b++)
            dsec[b] = (written < size) ? data[written++] : 0;
        ata_write_sector(data_lba + s, dsec);
    }
    if (written >= size) break;
    unsigned int nxt = fat32_alloc_cluster(vol);
    if (nxt == 0) break;
    fat32_set_next_cluster(vol, cur_clus, nxt);
    cur_clus = nxt;
}
unsigned int dir_lba = fat32_cluster_to_lba(vol, vol->current_dir_cluster);
unsigned char rsec[512];
for (unsigned int s = 0; s < vol->sec_per_clus; s++)
{
ata_read_sector(dir_lba + s, rsec);
for (int e = 0; e < 16; e++)
{
unsigned char* entry = &rsec[e * 32];
int is_same = 1;
for (int i = 0; i < 11; i++) if (entry[i] != (unsigned char)target83[i]) is_same = 0;
if (entry[0] == 0x00 || entry[0] == 0xE5 || is_same)
{
for (int i = 0; i < 11; i++) entry[i] = (unsigned char)target83[i];
entry[11] = 0x20;
entry[20] = (unsigned char)((free_clus >> 16) & 0xFF);
entry[21] = (unsigned char)((free_clus >> 24) & 0xFF);
entry[26] = (unsigned char)(free_clus & 0xFF);
entry[27] = (unsigned char)((free_clus >> 8) & 0xFF);
entry[28] = (unsigned char)(size & 0xFF);
entry[29] = (unsigned char)((size >> 8) & 0xFF);
entry[30] = (unsigned char)((size >> 16) & 0xFF);
entry[31] = (unsigned char)((size >> 24) & 0xFF);
return ata_write_sector(dir_lba + s, rsec);
}
}
}
return 0;
}
// ================= INTERAKTYWNE OKNO PLIKÓW DLA NOTEPAD I LASM =================
static void dm_text(int x, int y, const char* txt, unsigned int fg, unsigned int bg)
{
for (int i = 0; txt[i] != '\0' && x + i < 127; i++)
sh_draw_glyph(x + i, y, txt[i], fg, bg);
}
static void dm_num(int x, int y, unsigned int val, unsigned int fg, unsigned int bg)
{
char buf[12];
int len = 0;
if (val == 0) buf[len++] = '0';
else
{
while (val > 0 && len < 11)
{
buf[len++] = '0' + (val % 10);
val /= 10;
}
}
for (int i = 0; i < len; i++)
sh_draw_glyph(x + i, y, buf[len - 1 - i], fg, bg);
}
// Wewnętrzne menu otwierania i zapisywania plików (używane przez Notepad i LASM).
// save_mode: 0 = Otwórz plik (wybór z listy lub wpisanie nazwy), 1 = Zapisz plik (wpisanie nazwy 8.3)
// Zwraca 1 jeśli zatwierdzono, 0 jeśli anulowano (ESC).


int fs_file_dialog(int save_mode, const char* title, char out_filename[16])
{
// Automatyczna próba zamontowania pierwszej partycji FAT32, jeśli nic nie jest zamontowane
if (!global_vol.mounted)
{
if (ata_init())
{
MbrPartition parts[4];
if (mbr_read_partitions(parts))
{
for (int p = 0; p < 4; p++)
{
if (parts[p].type == PART_FAT32_LBA || parts[p].type == PART_FAT32_CHS)
{
fs_mount_partition(p, &global_vol);
break;
}
}
}
}
}char names[32][16];
unsigned int sizes[32];
unsigned char is_dir[32];
int fcnt = global_vol.mounted ? fs_list_current_dir(&global_vol, names, sizes, is_dir) : 0;char typed[16] = {0};
int tpos = 0;
if (out_filename[0] != '\0')
{
while (out_filename[tpos] != '\0' && tpos < 12)
{
typed[tpos] = out_filename[tpos];
tpos++;
}
typed[tpos] = '\0';
}int sel = 0;while (1)
{
// Rysujemy okno dialogowe na środku ekranu (x=24..104, y=14..60)
for (int y = 14; y < 60; y++)
for (int x = 24; x < 104; x++)
sh_draw_glyph(x, y, ' ', 0x00FFFFFF, (y == 14) ? 0x000055AA : 0x00121828);dm_text(26, 14, title, 0x00FFFFFF, 0x000055AA);if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW)
{
dm_text(26, 18, "BLAD: Brak zamontowanej partycji FAT32!", 0x00FF4444, 0x00121828);
dm_text(26, 20, "Uzyj komendy 'disk' lub 'mount 1..4' w terminalu.", 0x00CCCCCC, 0x00121828);
dm_text(26, 23, "[ESC] Powrot do edytora", 0x00FFFF00, 0x00121828);
char k = 0;
while ((k = sh_get_char()) == 0);
if (k == 27) return 0;
continue;
}dm_text(26, 16, "Wolumin: ", 0x00AAAAAA, 0x00121828);
dm_text(35, 16, global_vol.volume_label, 0x0000FF00, 0x00121828);
dm_text(48, 16, "Sciezka: ", 0x00AAAAAA, 0x00121828);
dm_text(57, 16, global_vol.current_path, 0x00FFFF00, 0x00121828);// Pole wpisywania nazwy pliku (np. PLIK.TXT / KOD.ASM)
dm_text(26, 18, "Nazwa pliku (8.3): ", 0x0000FFFF, 0x00121828);
for (int x = 45; x < 62; x++) sh_draw_glyph(x, 18, ' ', 0x00000000, 0x00EEEEEE);
dm_text(46, 18, typed, 0x00000000, 0x00EEEEEE);
sh_draw_glyph(46 + tpos, 18, '_', 0x00CC0000, 0x00EEEEEE);// Lista plików i folderów w bieżącym katalogu
dm_text(26, 21, "Pliki w katalogu ([Gora/Dol] Wybierz | [ENTER] Zatwierdz | [ESC] Anuluj):", 0x00AAAAAA, 0x00121828);
for (int i = 0; i < fcnt && i < 20; i++)
{
unsigned int bg = (i == sel) ? 0x00224477 : 0x00121828;
for (int x = 26; x < 102; x++) sh_draw_glyph(x, 23 + i, ' ', 0x00FFFFFF, bg);
dm_text(28, 23 + i, is_dir[i] ? "" : "     ", 0x0000FFFF, bg);
dm_text(35, 23 + i, names[i], 0x00FFFFFF, bg);
if (!is_dir[i])
{
dm_num(55, 23 + i, sizes[i], 0x0000FF00, bg);
dm_text(63, 23 + i, "B", 0x00888888, bg);
}
}char k = 0;
while ((k = sh_get_char()) == 0);if (k == 27) return 0;if (k == SH_KEY_UP && fcnt > 0)
{
sel = (sel - 1 + fcnt) % fcnt;
if (!is_dir[sel])
{
tpos = 0;
while (names[sel][tpos] != '\0' && tpos < 12) { typed[tpos] = names[sel][tpos]; tpos++; }
typed[tpos] = '\0';
}
}
else if (k == SH_KEY_DOWN && fcnt > 0)
{
sel = (sel + 1) % fcnt;
if (!is_dir[sel])
{
tpos = 0;
while (names[sel][tpos] != '\0' && tpos < 12) { typed[tpos] = names[sel][tpos]; tpos++; }
typed[tpos] = '\0';
}
}
else if (k == '\b' && tpos > 0)
{
tpos--;
typed[tpos] = '\0';
}
else if (k == '\n')
{
// Jeśli w trybie otwierania wybrano katalog , wchodzimy do niego!
if (!save_mode && fcnt > 0 && is_dir[sel] && tpos == 0)
{
fat32_cd(&global_vol, names[sel]);
fcnt = fs_list_current_dir(&global_vol, names, sizes, is_dir);
sel = 0;
continue;
}
if (tpos > 0)
{
for (int i = 0; i <= tpos; i++) out_filename[i] = typed[i];
return 1;
}
}
else if (((k >= 'a' && k <= 'z') || (k >= 'A' && k <= 'Z') ||
(k >= '0' && k <= '9') || k == '.' || k == '_' || k == '-') && tpos < 12)
{
if (k >= 'a' && k <= 'z') k = k - 'a' + 'A';
typed[tpos++] = k;
typed[tpos] = '\0';
}
}
}
// ================= INTERAKTYWNY MENEDŻER DYSKÓW, PARTYCJI I FAT32 =================

static int disk_tail_is_safe_to_shrink(unsigned int tail_start_lba, unsigned int tail_sectors)
{
    static unsigned char sec[512];
    unsigned int step = tail_sectors / 32;
    if (step < 1) step = 1;
    for (unsigned int off = 0; off < tail_sectors; off += step)
    {
        if (!ata_read_sector(tail_start_lba + off, sec)) return 0;
        for (int b = 0; b < 512; b++)
            if (sec[b] != 0x00 && sec[b] != 0xFF) return 0;
    }
    return 1;
}

int auto_mount_or_create_fat32(MountedVolume* vol)
{
    if (!ata_init()) return 0;
    unsigned int total_secs = ata_get_total_sectors();
    if (total_secs < 16384) return 0;

    MbrPartition parts[4];
    int has_mbr = mbr_read_partitions(parts);
    if (!has_mbr)
    {
        for (int i = 0; i < 4; i++) { parts[i].bootable = 0; parts[i].type = PART_EMPTY; parts[i].lba_start = 0; parts[i].sector_count = 0; }
    }

    for (int i = 0; i < 4; i++)
    {
        if (parts[i].type == PART_FAT32_CHS || parts[i].type == PART_FAT32_LBA)
        {
            if (fs_mount_partition(i, vol) && vol->fs_type == FS_FAT32_RW)
                return 1;
        }
    }

    int free_slot = -1;
    unsigned int max_lba = 2048;
    for (int i = 0; i < 4; i++)
    {
        if (parts[i].type == PART_EMPTY && free_slot == -1) free_slot = i;
        else if (parts[i].type != PART_EMPTY && parts[i].lba_start + parts[i].sector_count > max_lba)
            max_lba = parts[i].lba_start + parts[i].sector_count;
    }
    if (free_slot == -1) return 0;

    if (max_lba + 16384 <= total_secs)
    {
        unsigned int req = 1024 * 2048;
        if (max_lba + req > total_secs) req = total_secs - max_lba;
        parts[free_slot].bootable = 0x00;
        parts[free_slot].type = PART_FAT32_LBA;
        parts[free_slot].lba_start = max_lba;
        parts[free_slot].sector_count = req;
        if (mbr_write_partitions(parts) && fat32_format_partition(free_slot, "LOTOS_DATA"))
            return fs_mount_partition(free_slot, vol);
    }

    for (int i = 0; i < 4; i++)
    {
        if (parts[i].type != PART_EMPTY)
        {
            unsigned int part_mb = parts[i].sector_count / 2048;
            if (part_mb >= 4096)
            {
                unsigned int cut_secs  = 1024 * 2048;
                unsigned int keep_secs = parts[i].sector_count - cut_secs;
                unsigned int tail_lba  = parts[i].lba_start + keep_secs;
                if (disk_tail_is_safe_to_shrink(tail_lba, cut_secs))
                {
                    if (disk_split_partition(i, keep_secs / 2048, 1, "LOTOS_DATA") == 1)
                    {
                        mbr_read_partitions(parts);
                        for (int j = 0; j < 4; j++)
                            if (parts[j].type == PART_FAT32_LBA)
                                return fs_mount_partition(j, vol);
                    }
                }
            }
            fs_mount_partition(i, vol);
            vol->read_only = 1;
            return 0;
        }
    }
    return 0;
}

void disk_manager_ui(void)
{
    int ok_ata = ata_init();
    SataControllerInfo sata_info;
    int ok_sata = pci_scan_sata(&sata_info);

    MbrPartition parts[4];
    int sel_part = 0;
    const char* status = ok_ata ? "Gotowy. [W/S] Wybor partycji | [D] Podziel | [N] Utworz partycje | [F] Format FAT32 | [M] Montuj" : "BLAD: Nie wykryto dysku IDE/SATA!";

    if (ok_ata) mbr_read_partitions(parts);

    while (1)
    {
        for (int x = 0; x != 128; x++)
            for (int y = 0; y != 96; y++)
                sh_draw_glyph(x, y, ' ', 0x00FFFFFF, 0x000A0E1A);

        for (int x = 0; x != 128; x++)
            sh_draw_glyph(x, 0, ' ', 0x00FFFFFF, 0x00004488);
        dm_text(2, 0, "LOTOS DISK MANAGER  |  Zarzadzanie partycjami MBR, podzial dysku i system plikow FAT32", 0x00FFFFFF, 0x00004488);

        dm_text(3, 2, "KONTROLER DYSKU:", 0x00AAAAAA, 0x000A0E1A);
        if (ok_ata)
        {
            dm_num(20, 2, ata_get_total_sectors() / 2048, 0x0000FF00, 0x000A0E1A);
            dm_text(28, 2, ok_sata ? "MB [SATA AHCI / IDE]" : "MB [IDE / ATA PIO]", 0x0000FFFF, 0x000A0E1A);
        }
        else dm_text(20, 2, "BRAK DYSKU", 0x00FF4444, 0x000A0E1A);

        dm_text(3, 5, "NR | SYSTEM PLIKOW       | SEKTOR START | ROZMIAR (MB) | STATUS", 0x00FFFF00, 0x00141C30);

        for (int i = 0; i < 4; i++)
        {
            int row = 7 + i * 2;
            unsigned int bg = (i == sel_part) ? 0x00224477 : 0x000A0E1A;
            for (int x = 3; x < 124; x++) sh_draw_glyph(x, row, ' ', 0x00FFFFFF, bg);

            dm_num(4, row, i + 1, 0x00FFFF00, bg);
            if (!ok_ata || parts[i].type == PART_EMPTY || parts[i].sector_count == 0)
            {
                dm_text(8, row, "[ WOLNY SLOT MBR ]", 0x00777777, bg);
                dm_text(30, row, "-", 0x00777777, bg);
                dm_text(45, row, "0 MB", 0x00777777, bg);
                dm_text(60, row, "PUSTY", 0x00777777, bg);
            }
            else
            {
                dm_text(8, row, mbr_type_name(parts[i].type), 0x0000FFFF, bg);
                dm_num(30, row, parts[i].lba_start, 0x00CCCCCC, bg);
                dm_num(45, row, parts[i].sector_count / 2048, 0x0000FF00, bg);
                dm_text(60, row, (parts[i].bootable == 0x80) ? "AKTYWNA (BOOT)" : "GOTOWA", 0x00FFFF00, bg);
            }
        }

        dm_text(3, 18, "OPERACJE NA PARTYCJACH:", 0x0000FFFF, 0x000A0E1A);
        dm_text(3, 20, "[W/S] Wybierz slot (1-4)   |   [N] Utworz nowa partycje FAT32 na wolnym miejscu", 0x0000FF00, 0x000A0E1A);
        dm_text(3, 22, "[D]   Podziel partycje     |   [F] Sformatuj do FAT32   |   [M] Zamontuj   |   [ESC] Wyjscie", 0x00FFAA00, 0x000A0E1A);

        if (global_vol.mounted)
        {
            dm_text(3, 26, "ZAMONTOWANY WOLUMIN: ", 0x00FFFF00, 0x00141C30);
            dm_text(24, 26, global_vol.volume_label, 0x0000FFFF, 0x00141C30);
            dm_text(38, 26, global_vol.read_only ? "[TRYB: READ-ONLY]" : "[TRYB: READ / WRITE FAT32]",
                    global_vol.read_only ? 0x00FF5555 : 0x0000FF00, 0x00141C30);
        }

        for (int x = 0; x != 128; x++) sh_draw_glyph(x, 95, ' ', 0x00FFFFFF, 0x00222244);
        dm_text(2, 95, status, 0x00FFFF00, 0x00222244);

        char k = 0;
        while ((k = sh_get_char()) == 0);
        if (k == 27) { sh_render_screen(1); return; }

        if (k == SH_KEY_UP || k == 'w' || k == 'W')   sel_part = (sel_part + 3) % 4;
        if (k == SH_KEY_DOWN || k == 's' || k == 'S') sel_part = (sel_part + 1) % 4;
        if (!ok_ata) continue;

        if (k == 'n' || k == 'N')
        {
            if (parts[sel_part].type != PART_EMPTY) { status = "BLAD: Wybierz pusty slot MBR!"; continue; }
            unsigned int max_lba = 2048;
            for (int i = 0; i < 4; i++)
                if (parts[i].type != PART_EMPTY && parts[i].lba_start + parts[i].sector_count > max_lba)
                    max_lba = parts[i].lba_start + parts[i].sector_count;
            unsigned int tot = ata_get_total_sectors();
            if (max_lba + 65536 > tot) { status = "BLAD: Brak wolnego miejsca na dysku!"; continue; }
            parts[sel_part].bootable = (sel_part == 0) ? 0x80 : 0x00;
            parts[sel_part].type = PART_FAT32_LBA;
            parts[sel_part].lba_start = max_lba;
            parts[sel_part].sector_count = tot - max_lba;
            if (mbr_write_partitions(parts))
            {
                mbr_read_partitions(parts);
                status = "SUKCES! Utworzono nowa partycje! Wcisnij [F] aby sformatowac do FAT32.";
            }
            else status = "BLAD zapisu tablicy MBR!";
        }
        else if (k == 'd' || k == 'D')
        {
            if (parts[sel_part].type == PART_EMPTY) { status = "BLAD: Wybrany slot jest pusty!"; continue; }
            unsigned int cur_mb = parts[sel_part].sector_count / 2048;
            if (cur_mb < 64) { status = "BLAD: Partycja za mala do podzialu (min. 64 MB)!"; continue; }

            int pct = 50;
            int do_format = 1;
            while (1)
            {
                unsigned int p1_mb = (cur_mb * pct) / 100;
                unsigned int p2_mb = cur_mb - p1_mb;
                for (int x = 18; x < 110; x++)
                    for (int y = 32; y < 44; y++)
                        sh_draw_glyph(x, y, ' ', 0x00FFFFFF, 0x00182848);

                dm_text(20, 33, "PODZIAL PARTYCJI ([A/D] Proporcje % | [F] Formatuj FAT32 | [ENTER] Wykonaj | [ESC] Anuluj):", 0x00FFFF00, 0x00182848);
                dm_text(20, 35, "1. Zachowana czesc: ", 0x00FFFFFF, 0x00182848);
                dm_num (42, 35, pct, 0x0000FFFF, 0x00182848);
                dm_text(46, 35, "% (", 0x00FFFFFF, 0x00182848);
                dm_num (50, 35, p1_mb, 0x0000FF00, 0x00182848);
                dm_text(58, 35, "MB)", 0x0000FF00, 0x00182848);

                dm_text(20, 37, "2. Nowa partycja:   ", 0x00FFFFFF, 0x00182848);
                dm_num (42, 37, 100 - pct, 0x0000FFFF, 0x00182848);
                dm_text(46, 37, "% (", 0x00FFFFFF, 0x00182848);
                dm_num (50, 37, p2_mb, 0x00FFAA00, 0x00182848);
                dm_text(58, 37, "MB)", 0x00FFAA00, 0x00182848);

                dm_text(20, 39, "Formatowanie [F]:   ", 0x00FFFFFF, 0x00182848);
                dm_text(42, 39, do_format ? "TAK (FAT32 READ/WRITE)" : "NIE (PUSTA WYCZYSZCZONA)", 0x0000FF00, 0x00182848);

                char sk = 0;
                while ((sk = sh_get_char()) == 0);
                if (sk == 27) { status = "Anulowano podzial."; break; }
                if ((sk == 'a' || sk == 'A' || sk == SH_KEY_LEFT) && pct > 10) pct -= 5;
                if ((sk == 'd' || sk == 'D' || sk == SH_KEY_RIGHT) && pct < 90) pct += 5;
                if (sk == 'f' || sk == 'F') do_format = !do_format;
                if (sk == 10 || sk == 13)
                {
                    int res = disk_split_partition(sel_part, p1_mb, do_format, "LOTOS_DATA");
                    mbr_read_partitions(parts);
                    status = (res == 1) ? "SUKCES! Podzielono partycje i zweryfikowano nowy obszar!" : "BLAD podzialu (brak wolnego slotu MBR lub bledny rozmiar)!";
                    break;
                }
            }
        }
        else if (k == 'f' || k == 'F')
        {
            if (parts[sel_part].type == PART_EMPTY) { status = "BLAD: Pusty slot MBR!"; continue; }
            status = fat32_format_partition(sel_part, "LOTOS_FAT32") ? "SUKCES! Sformatowano partycje do FAT32!" : "BLAD formatowania FAT32!";
            mbr_read_partitions(parts);
        }
        else if (k == 'm' || k == 'M')
        {
            if (parts[sel_part].type == PART_EMPTY) { status = "BLAD: Pusty slot MBR!"; continue; }
            if (fs_mount_partition(sel_part, &global_vol))
                status = global_vol.read_only ? "Zamontowano w trybie READ-ONLY." : "SUKCES! Zamontowano partycje FAT32 (Odczyt/Zapis)!";
            else
                status = "BLAD montowania partycji!";
        }
    }
}
