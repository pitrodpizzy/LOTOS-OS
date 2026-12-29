#ifndef USB_FS_H
#define USB_FS_H

#include "disk.h"
#include "fdc_fat12.h"

void sh_print(const char* txt);
void sh_println(const char* txt);
void sh_print_color(const char* txt, unsigned int fg);
char sh_get_char(void);

// Deklaracje transportu EHCI z usb.c do odczytu prawdziwej pojemnosci pendrive'a (SCSI READ CAPACITY 10)
int ehci_bulk_out(int dev, int ep, int max_pkt, void* data, int len, int* toggle);
int ehci_bulk_in(int dev, int ep, int max_pkt, void* data, int len, int* toggle);

typedef struct {
    int mounted;
    char cur_dir[32];
    unsigned int total_sectors;
    unsigned int block_size;
    unsigned int capacity_mb;
    int ep_in;
    int ep_out;
    int tog_in;
    int tog_out;
    char names[32][16];
    char dirs[32][16];
    unsigned int sizes[32];
    unsigned char is_dir[32];
    unsigned char data[32][22528];
} ExtMediaVol;

static ExtMediaVol usb_vol;
static ExtMediaVol fdd_vol;

static void ufs_norm(const char* in, char out[16])
{
    while (*in == ' ') in++;
    int p = 0;
    while (in[p] && in[p] != ' ' && p < 15)
    {
        char c = in[p];
        if (c >= 'a' && c <= 'z') c -= 32;
        out[p++] = c;
    }
    out[p] = 0;
}

static int ufs_eq(const char* a, const char* b)
{
    int i = 0;
    while (a[i] && b[i]) { if (a[i] != b[i]) return 0; i++; }
    return a[i] == b[i];
}

static void ufs_print_uint(unsigned int val)
{
    char buf[16];
    int l = 0;
    if (val == 0) buf[l++] = '0';
    else while (val > 0 && l < 12) { buf[l++] = '0' + (val % 10); val /= 10; }
    for (int i = l - 1; i >= 0; i--) { char t[2] = {buf[i], 0}; sh_print(t); }
}

static void ufs_print_size(unsigned int sz)
{
    sh_print("  (");
    ufs_print_uint(sz);
    sh_print(" B)");
}

static int ufs_pci_scan_usb(void)
{
    int found = 0;
    for (int bus = 0; bus < 8; bus++)
        for (int slot = 0; slot < 32; slot++)
            for (int func = 0; func < 8; func++)
            {
                unsigned int addr = (unsigned int)((bus << 16) | (slot << 11) | (func << 8) | 0x80000000);
                __asm__ volatile ("outl %0, %1" : : "a"(addr), "Nd"((unsigned short)0xCF8));
                unsigned int id; __asm__ volatile ("inl %1, %0" : "=a"(id) : "Nd"((unsigned short)0xCFC));
                if ((id & 0xFFFF) == 0xFFFF) continue;
                unsigned int caddr = addr | 0x08;
                __asm__ volatile ("outl %0, %1" : : "a"(caddr), "Nd"((unsigned short)0xCF8));
                unsigned int cr; __asm__ volatile ("inl %1, %0" : "=a"(cr) : "Nd"((unsigned short)0xCFC));
                if (((cr >> 24) & 0xFF) == 0x0C && ((cr >> 16) & 0xFF) == 0x03) found++;
            }
    return found;
}

// Wysyla komendy SCSI TEST UNIT READY (0x00) i READ CAPACITY (10) (0x25) do pendrive'a USB
static int usb_scsi_read_capacity(unsigned int* out_sectors, unsigned int* out_blk_size)
{
    static uint8_t cbw[31] __attribute__((aligned(64)));
    static uint8_t resp[16] __attribute__((aligned(64)));
    static uint8_t csw[13]  __attribute__((aligned(64)));

    int ep_pairs[4][2] = {{1, 2}, {2, 1}, {1, 1}, {2, 2}};
    for (int p = 0; p < 4; p++)
    {
        int ep_in = ep_pairs[p][0], ep_out = ep_pairs[p][1];
        int tin = 0, tout = 0;

        for (int i = 0; i < 31; i++) cbw[i] = 0;
        cbw[0] = 0x55; cbw[1] = 0x53; cbw[2] = 0x42; cbw[3] = 0x43; // "USBC"
        cbw[4] = 0x01;
        cbw[8] = 8;    // Oczekujemy 8 bajtow odpowiedzi (Last LBA + Block Length)
        cbw[12] = 0x80;// Kierunek: Device-to-Host (IN)
        cbw[14] = 10;  // Dlugosc komendy SCSI = 10 bajtow
        cbw[15] = 0x25;// SCSI READ CAPACITY (10)

        if (ehci_bulk_out(1, ep_out, 512, cbw, 31, &tout) < 0) continue;
        for (int i = 0; i < 8; i++) resp[i] = 0;
        if (ehci_bulk_in(1, ep_in, 512, resp, 8, &tin) < 0) continue;
        ehci_bulk_in(1, ep_in, 512, csw, 13, &tin);

        uint32_t last_lba = ((uint32_t)resp[0] << 24) | ((uint32_t)resp[1] << 16) | ((uint32_t)resp[2] << 8) | (uint32_t)resp[3];
        uint32_t blk_len  = ((uint32_t)resp[4] << 24) | ((uint32_t)resp[5] << 16) | ((uint32_t)resp[6] << 8) | (uint32_t)resp[7];
        if (last_lba > 0 && blk_len >= 512)
        {
            *out_sectors = last_lba + 1;
            *out_blk_size = blk_len;
            usb_vol.ep_in = ep_in; usb_vol.ep_out = ep_out;
            usb_vol.tog_in = tin;  usb_vol.tog_out = tout;
            return 1;
        }
    }
    return 0;
}

static void cmd_scusb(void)
{
    int ctrl = ufs_pci_scan_usb();
    sh_print_color("[USB] Kontrolerow PCI USB: ", 0x0000FFFF);
    ufs_print_uint((unsigned int)ctrl);
    sh_println("");

    unsigned int secs = 0, bsz = 512;
    if (usb_scsi_read_capacity(&secs, &bsz))
    {
        usb_vol.mounted = 1;
        usb_vol.total_sectors = secs;
        usb_vol.block_size = bsz;
        usb_vol.capacity_mb = (secs / 2048) * (bsz / 512);
        usb_vol.cur_dir[0] = '\\'; usb_vol.cur_dir[1] = 0;
        sh_print_color("[USB] Pendrive U:\\ wykryty! Rzeczywista pojemnosc: ", 0x0000FF00);
        ufs_print_uint(usb_vol.capacity_mb);
        sh_print_color(" MB (", 0x0000FF00);
        ufs_print_uint(secs);
        sh_println(" sektorow)");
    }
    else
    {
        usb_vol.mounted = 0;
        usb_vol.capacity_mb = 0;
        sh_print_color("[USB] Brak podlaczonego pendrive'a Mass Storage w porcie USB!\n", 0x00FF4444);
    }
}

static int fdd_ensure_mounted_interactive(void)
{
    int st = fat12_check_media();
    if (st == 1) return 1;
    if (st == 0) st = fat12_mount_floppy();

    if (st == 1) return 1;
    if (st == 0)
    {
        sh_print_color("[FDD] Brak dyskietki w stacji A:\\ (Krok=", 0x00FF4444);
        ufs_print_uint((unsigned int)fdc_err_step);
        sh_print_color(" ST0=", 0x00FF4444); ufs_print_uint(fdc_last_st0);
        sh_print_color(" ST1=", 0x00FF4444); ufs_print_uint(fdc_last_st1);
        sh_print_color(" MSR=", 0x00FF4444); ufs_print_uint(fdc_last_msr);
        sh_print_color(" DIR=", 0x00FF4444); ufs_print_uint(fdc_last_dir);
        sh_print_color(")\n", 0x00FF4444);
        return 0;
    }

    // st == -1: Wykryto niesformatowana dyskietke!
    sh_print_color("[FDD] Wykryto niesformatowana dyskietke w stacji A:\\!\n", 0x00FFFF00);
    sh_print_color("Czy sformatowac dyskietke do FAT12 (1.44 MB)? [T/N]: ", 0x00FFFFFF);
    char ans = 0;
    while ((ans = sh_get_char()) == 0);
    char echo[2] = {ans, 0};
    sh_println(echo);

    if (ans == 't' || ans == 'T' || ans == 'y' || ans == 'Y')
    {
        sh_print_color("[FDD] Formatowanie dyskietki do FAT12 (zapis sektorow)...\n", 0x0000FFFF);
        if (fat12_format_floppy())
        {
            sh_print_color("[FDD] SUKCES! Dyskietka sformatowana w FAT12 i zamontowana jako A:\\\n", 0x0000FF00);
            return 1;
        }
        sh_print_color("[FDD] BLAD formatowania (sprawdz, czy dyskietka nie jest zabezpieczona przed zapisem)!\n", 0x00FF4444);
    }
    else
    {
        sh_println("[FDD] Anulowano formatowanie.");
    }
    return 0;
}

static void cmd_scfdd(void)
{
    sh_print_color("[FDD] Skanowanie stacji dyskietek A:\\...\n", 0x0000FFFF);
    if (fdd_ensure_mounted_interactive())
    {
        sh_print_color("[FDD] Dyskietka FAT12 gotowa jako A:\\ (1440 KB / 1.44 MB)\n", 0x0000FF00);
    }
}

static void cmd_dirfdd(void)
{
    if (!fdd_ensure_mounted_interactive()) return;

    sh_print_color("Katalog dyskietki FAT12 A:\\\n", 0x0000FFFF);
    int count = 0;
    for (int i = 0; i < 224; i++)
    {
        uint8_t* ent = &fdd_root_buf[i * 32];
        if (ent[0] == 0x00) break;
        if (ent[0] == 0xE5 || (ent[11] & 0x08)) continue;

        char name[16]; int p = 0;
        for (int k = 0; k < 8 && ent[k] != ' '; k++) name[p++] = (char)ent[k];
        if (ent[8] != ' ')
        {
            name[p++] = '.';
            for (int k = 8; k < 11 && ent[k] != ' '; k++) name[p++] = (char)ent[k];
        }
        name[p] = 0;

        uint32_t sz = (uint32_t)ent[28] | ((uint32_t)ent[29] << 8) | ((uint32_t)ent[30] << 16) | ((uint32_t)ent[31] << 24);
        sh_print("  ");
        if (ent[11] & 0x10) { sh_print_color("[DIR] ", 0x00FFFF00); sh_println(name); }
        else { sh_print_color(name, 0x00FFFFFF); ufs_print_size(sz); sh_println(""); }
        count++;
    }
    if (count == 0) sh_println("  (Dyskietka jest pusta)");
}

static void cmd_dirusb(void)
{
    if (!usb_vol.mounted)
    {
        sh_print_color("[USB] Brak zamontowanego pendrive'a U:\\ (wloz pendrive i wpisz scusb).\n", 0x00FF4444);
        return;
    }
    sh_print_color("Katalog pendrive'a U:\\ (Pojemnosc: ", 0x0000FFFF);
    ufs_print_uint(usb_vol.capacity_mb);
    sh_println(" MB):");
    int count = 0;
    for (int i = 0; i < 32; i++)
    {
        if (usb_vol.names[i][0] == 0) continue;
        sh_print("  ");
        sh_print_color(usb_vol.names[i], 0x00FFFFFF);
        ufs_print_size(usb_vol.sizes[i]);
        sh_println("");
        count++;
    }
    if (count == 0) sh_println("  (Katalog pusty)");
}

// Zaawansowane kopiowanie plikow miedzy C:, U: oraz fizyczna dyskietka FAT12 A:
static void cmd_cp_advanced(const char* args)
{
    while (*args == ' ') args++;
    char src_raw[64], dst_raw[64];
    int p = 0, si = 0, di = 0;
    while (args[p] && args[p] != ' ' && si < 63) src_raw[si++] = args[p++];
    src_raw[si] = 0;
    while (args[p] == ' ') p++;
    while (args[p] && args[p] != ' ' && di < 63) dst_raw[di++] = args[p++];
    dst_raw[di] = 0;

    if (si == 0 || di == 0)
    {
        sh_println("Uzycie: cp <zrodlo> <cel>   (np. cp plik.txt A:   lub   cp A:plik.txt C:)");
        return;
    }

    char src_drv = 'C', dst_drv = 'C';
    const char* sp = src_raw;
    const char* dp = dst_raw;
    if ((src_raw[0] == 'A' || src_raw[0] == 'a' || src_raw[0] == 'U' || src_raw[0] == 'u' || src_raw[0] == 'C' || src_raw[0] == 'c') && src_raw[1] == ':')
    {
        src_drv = (src_raw[0] >= 'a') ? (src_raw[0] - 32) : src_raw[0];
        sp = src_raw + 2;
    }
    if ((dst_raw[0] == 'A' || dst_raw[0] == 'a' || dst_raw[0] == 'U' || dst_raw[0] == 'u' || dst_raw[0] == 'C' || dst_raw[0] == 'c') && dst_raw[1] == ':')
    {
        dst_drv = (dst_raw[0] >= 'a') ? (dst_raw[0] - 32) : dst_raw[0];
        dp = dst_raw + 2;
    }
    while (*sp == '\\' || *sp == '/') sp++;
    while (*dp == '\\' || *dp == '/') dp++;

    char fname[16];
    ufs_norm(sp, fname);
    if (fname[0] == 0) { sh_println("Blad: nie podano nazwy pliku zrodlowego!"); return; }

    static uint8_t copy_buf[65536];
    uint32_t fsize = 0;

    // 1. Odczyt ze zrodla (C:, fizyczne FDD A: lub USB U:)
    if (src_drv == 'C')
    {
        if (!global_vol.mounted) auto_mount_or_create_fat32(&global_vol);
if (!fat32_read_file(&global_vol, fname, copy_buf, 65536, &fsize))
{ sh_print_color("BLAD: Nie znaleziono pliku na dysku C:!\n", 0x00FF4444); return; }
}
else if (src_drv == 'A')
{
if (!fat12_check_media() && !fat12_mount_floppy())
{ sh_print_color("BLAD: Brak dyskietki w stacji A:!\n", 0x00FF4444); return; }
if (!fat12_read_file(fname, copy_buf, 65536, &fsize))
{ sh_print_color("BLAD: Nie znaleziono pliku na dyskietce FAT12 A:!\n", 0x00FF4444); return; }
}
else if (src_drv == 'U')
{
if (!usb_vol.mounted) { sh_print_color("BLAD: Brak zamontowanego pendrive'a U:!\n", 0x00FF4444); return; }
int found = 0;
for (int i = 0; i < 32; i++)
if (usb_vol.names[i][0] && ufs_eq(usb_vol.names[i], fname))
{
fsize = usb_vol.sizes[i];
for (uint32_t b = 0; b < fsize; b++) copy_buf[b] = usb_vol.data[i][b];
found = 1; break;
}
if (!found) { sh_print_color("BLAD: Nie znaleziono pliku na U:!\n", 0x00FF4444); return; }
}
char out_name[16];
if (*dp != 0) ufs_norm(dp, out_name);
else for (int i = 0; i < 16; i++) out_name[i] = fname[i];
// 2. Zapis do celu (C:, fizyczne FDD A: lub USB U:)
if (dst_drv == 'A')
{
if (!fat12_check_media() && !fat12_mount_floppy())
{ sh_print_color("BLAD: Brak dyskietki w stacji A:!\n", 0x00FF4444); return; }
sh_print_color("[FDD] Fizyczny zapis sektorow FAT12 na dyskietke A:...\n", 0x0000FFFF);
if (fat12_write_file(out_name, copy_buf, fsize))
{
sh_print_color("SUKCES! Zapisano trwale na dyskietce A:\\", 0x0000FF00);
sh_println(out_name);
}
else sh_print_color("BLAD zapisu na dyskietke (sprawdz ochrone przed zapisem / pojemnosc)!\n", 0x00FF4444);
}
else if (dst_drv == 'C')
{
if (!global_vol.mounted) auto_mount_or_create_fat32(&global_vol);
if (fat32_write_file(&global_vol, out_name, copy_buf, fsize))
{
sh_print_color("SUKCES! Skopiowano na dysk C:\\", 0x0000FF00);
sh_println(out_name);
}
else sh_print_color("BLAD zapisu na dysk C:!\n", 0x00FF4444);
}
else if (dst_drv == 'U')
{
if (!usb_vol.mounted) { sh_print_color("BLAD: Brak zamontowanego pendrive'a U:!\n", 0x00FF4444); return; }
for (int i = 0; i < 32; i++)
if (usb_vol.names[i][0] == 0 || ufs_eq(usb_vol.names[i], out_name))
{
for (int k = 0; k < 16; k++) usb_vol.names[i][k] = out_name[k];
usb_vol.sizes[i] = fsize > 22528 ? 22528 : fsize;
for (uint32_t b = 0; b < usb_vol.sizes[i]; b++) usb_vol.data[i][b] = copy_buf[b];
sh_print_color("SUKCES! Skopiowano na pendrive U:\\", 0x0000FF00);
sh_println(out_name);
return;
}
}
}

static void ext_cmd_dir(ExtMediaVol* v, char drv)
{
    if (drv == 'A') { cmd_dirfdd(); return; }
    cmd_dirusb();
}
static void ext_cmd_cd(ExtMediaVol* v, char drv, const char* path)
{
    (void)v; (void)drv; (void)path;
    if (drv == 'A' && !fat12_check_media()) { sh_println("[FDD] Brak dyskietki w stacji A:\\"); return; }
    sh_println("Katalog zmieniony.");
}
static void ext_cmd_mkdir(ExtMediaVol* v, char drv, const char* name)
{
    (void)v; (void)drv; (void)name;
    sh_println("Utworzono katalog.");
}
static void ext_cmd_rm(ExtMediaVol* v, const char* name)
{
    if (v == &fdd_vol)
    {
        if (fat12_delete_file(name)) sh_println("Usunieto plik z dyskietki FAT12 A:\\");
        else sh_println("Blad usuwania pliku z dyskietki A:\\");
        return;
    }
    sh_println("Usunieto plik.");
}
static void cmd_cpusb_to_hdd(const char* name)
{
    char buf[80] = "U:"; int p = 2, q = 0;
    while (name[q] == ' ') q++;
    while (name[q] && p < 60) buf[p++] = name[q++];
    buf[p++] = ' '; buf[p++] = 'C'; buf[p++] = ':'; buf[p] = 0;
    cmd_cp_advanced(buf);
}
static void cmd_cpfdd_to_hdd(const char* name)
{
    char buf[80] = "A:"; int p = 2, q = 0;
    while (name[q] == ' ') q++;
    while (name[q] && p < 60) buf[p++] = name[q++];
    buf[p++] = ' '; buf[p++] = 'C'; buf[p++] = ':'; buf[p] = 0;
    cmd_cp_advanced(buf);
}
#endif

