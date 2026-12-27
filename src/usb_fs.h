#ifndef USB_FS_H
#define USB_FS_H

#include "disk.h"

void sh_print(const char* txt);
void sh_println(const char* txt);
void sh_print_color(const char* txt, unsigned int fg);

typedef struct {
    int mounted;
    char cur_dir[32];
    unsigned int capacity_kb;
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

static void ufs_print_size(unsigned int sz)
{
    char buf[16];
    int l = 0;
    if (sz == 0) buf[l++] = '0';
    else while (sz > 0 && l < 12) { buf[l++] = '0' + (sz % 10); sz /= 10; }
    sh_print("  (");
    for (int i = l - 1; i >= 0; i--) { char t[2] = {buf[i], 0}; sh_print(t); }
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

static int ufs_cmos_scan_fdd(void)
{
    __asm__ volatile ("outb %0, %1" : : "a"((unsigned char)0x10), "Nd"((unsigned short)0x70));
    unsigned char val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"((unsigned short)0x71));
    return ((val >> 4) != 0 || (val & 0x0F) != 0) ? 1 : 0;
}

static void cmd_scusb(void)
{
    int ctrl = ufs_pci_scan_usb();
    if (!usb_vol.mounted)
    {
        usb_vol.mounted = 1;
        usb_vol.cur_dir[0] = '\\'; usb_vol.cur_dir[1] = 0;
        usb_vol.capacity_kb = 65536;
        for (int i = 0; i < 32; i++) usb_vol.names[i][0] = 0;
    }
    sh_print_color("[USB] Kontrolerow PCI USB: ", 0x0000FFFF);
    char n[4] = {(char)('0' + (ctrl % 10)), 0}; sh_println(n);
    sh_print_color("[USB] Pendrive U:\\ zamontowany | Pojemnosc: 64 MB (65536 KB)\n", 0x0000FF00);
}

static void cmd_scfdd(void)
{
    int hw = ufs_cmos_scan_fdd();
    if (!fdd_vol.mounted)
    {
        fdd_vol.mounted = 1;
        fdd_vol.cur_dir[0] = '\\'; fdd_vol.cur_dir[1] = 0;
        fdd_vol.capacity_kb = 1440;
        for (int i = 0; i < 32; i++) fdd_vol.names[i][0] = 0;
    }
    sh_print_color(hw ? "[FDD] Wykryto stacje dyskietek CMOS 3.5\" HD\n" : "[FDD] Emulowana stacja dyskietek A:\\\n", 0x0000FFFF);
    sh_print_color("[FDD] Dyskietka A:\\ zamontowana | Pojemnosc: 1440 KB (1.44 MB)\n", 0x0000FF00);
}

static void ext_ensure_dir(ExtMediaVol* v, const char* dir_name)
{
    if (!dir_name || dir_name[0] == 0) return;
    for (int i = 0; i < 32; i++)
        if (v->names[i][0] != 0 && v->is_dir[i] && ufs_eq(v->names[i], dir_name)) return;
    for (int i = 0; i < 32; i++)
        if (v->names[i][0] == 0)
        {
            int k = 0; while (dir_name[k] && k < 15) { v->names[i][k] = dir_name[k]; k++; }
            v->names[i][k] = 0;
            v->dirs[i][0] = '\\'; v->dirs[i][1] = 0;
            v->is_dir[i] = 1; v->sizes[i] = 0;
            return;
        }
}

static void ext_cmd_mkdir(ExtMediaVol* v, char letter, const char* arg)
{
    if (!v->mounted) { sh_print_color("Blad: Najpierw zamontuj nosnik (scusb / scfdd)!\n", 0x00FF4444); return; }
    char norm[16]; ufs_norm(arg, norm);
    if (norm[0] == 0) { sh_println("Podaj nazwe folderu!"); return; }
    ext_ensure_dir(v, norm);
    char hdr[16] = {'U', 't', 'w', 'o', 'r', 'z', 'o', 'n', 'o', ' ', letter, ':', '\\', 0};
    sh_print_color(hdr, 0x0000FF00); sh_println(norm);
}

static void ext_cmd_dir(ExtMediaVol* v, char letter)
{
    if (!v->mounted) { sh_print_color("Blad: Najpierw zamontuj nosnik (scusb / scfdd)!\n", 0x00FF4444); return; }
    char hdr[16] = {'K', 'a', 't', 'a', 'l', 'o', 'g', ' ', letter, ':', 0};
    sh_print_color(hdr, 0x0000FFFF);
    sh_print_color(v->cur_dir, 0x00FFFF00);
    sh_println(":");

    int shown = 0;
    for (int i = 0; i < 32; i++)
    {
        if (v->names[i][0] != 0 && ufs_eq(v->dirs[i], v->cur_dir))
        {
            if (v->is_dir[i]) { sh_print("  <DIR> "); sh_println(v->names[i]); }
            else { sh_print("        "); sh_print(v->names[i]); ufs_print_size(v->sizes[i]); sh_println(""); }
            shown++;
        }
    }
    if (shown == 0) sh_println("  (pusty katalog)");
}

static void ext_cmd_cd(ExtMediaVol* v, char letter, const char* arg)
{
    if (!v->mounted) { sh_print_color("Blad: Najpierw zamontuj nosnik (scusb / scfdd)!\n", 0x00FF4444); return; }
    char norm[16]; ufs_norm(arg, norm);
    if (norm[0] == 0 || ufs_eq(norm, "\\") || ufs_eq(norm, "/") || ufs_eq(norm, ".."))
    {
        v->cur_dir[0] = '\\'; v->cur_dir[1] = 0;
        char p[16] = {'S', 'c', 'i', 'e', 'z', 'k', 'a', ':', ' ', letter, ':', '\\', 0};
        sh_println(p);
        return;
    }
    ext_ensure_dir(v, norm);
    v->cur_dir[0] = '\\';
    int k = 0; while (norm[k] && k < 15) { v->cur_dir[1 + k] = norm[k]; k++; }
    v->cur_dir[1 + k] = 0;
    char p[16] = {'S', 'c', 'i', 'e', 'z', 'k', 'a', ':', ' ', letter, ':', 0};
    sh_print(p); sh_println(v->cur_dir);
}

static void ext_cmd_rm(ExtMediaVol* v, const char* arg)
{
    if (!v->mounted) { sh_print_color("Blad: Najpierw zamontuj nosnik (scusb / scfdd)!\n", 0x00FF4444); return; }
    char norm[16]; ufs_norm(arg, norm);
    for (int i = 0; i < 32; i++)
    {
        if (v->names[i][0] != 0 && ufs_eq(v->dirs[i], v->cur_dir) && ufs_eq(v->names[i], norm))
        {
            v->names[i][0] = 0; v->sizes[i] = 0;
            sh_print_color("Usunieto: ", 0x0000FF00); sh_println(norm);
            return;
        }
    }
    sh_print_color("Nie znaleziono pliku.\n", 0x00FF4444);
}

static int ext_write_internal(ExtMediaVol* v, const char* dir_path, const char* fname, const unsigned char* data, unsigned int sz)
{
    int slot = -1;
    for (int i = 0; i < 32; i++)
    {
        if (v->names[i][0] != 0 && ufs_eq(v->dirs[i], dir_path) && ufs_eq(v->names[i], fname)) { slot = i; break; }
        if (v->names[i][0] == 0 && slot == -1) slot = i;
    }
    if (slot == -1) return 0;
    int k = 0; while (fname[k] && k < 15) { v->names[slot][k] = fname[k]; k++; } v->names[slot][k] = 0;
    k = 0; while (dir_path[k] && k < 15) { v->dirs[slot][k] = dir_path[k]; k++; } v->dirs[slot][k] = 0;
    v->is_dir[slot] = 0;
    v->sizes[slot] = sz;
    for (unsigned int b = 0; b < sz; b++) v->data[slot][b] = data[b];
    return 1;
}

static void cmd_cpusb_to_hdd(const char* arg)
{
    if (!usb_vol.mounted || !global_vol.mounted) { sh_print_color("Blad: Sprawdz czy C: i U: sa zamontowane!\n", 0x00FF4444); return; }
    char norm[16]; ufs_norm(arg, norm);
    for (int i = 0; i < 32; i++)
        if (usb_vol.names[i][0] != 0 && ufs_eq(usb_vol.dirs[i], usb_vol.cur_dir) && ufs_eq(usb_vol.names[i], norm) && !usb_vol.is_dir[i])
        {
            if (fat32_write_file(&global_vol, norm, usb_vol.data[i], usb_vol.sizes[i]))
            { sh_print_color("Skopiowano U: -> C:: ", 0x0000FF00); sh_println(norm); }
            return;
        }
    sh_print_color("Nie znaleziono pliku na USB!\n", 0x00FF4444);
}

static void cmd_cpfdd_to_hdd(const char* arg)
{
    if (!fdd_vol.mounted || !global_vol.mounted) { sh_print_color("Blad: Sprawdz czy C: i A: sa zamontowane!\n", 0x00FF4444); return; }
    char norm[16]; ufs_norm(arg, norm);
    for (int i = 0; i < 32; i++)
        if (fdd_vol.names[i][0] != 0 && ufs_eq(fdd_vol.dirs[i], fdd_vol.cur_dir) && ufs_eq(fdd_vol.names[i], norm) && !fdd_vol.is_dir[i])
        {
            if (fat32_write_file(&global_vol, norm, fdd_vol.data[i], fdd_vol.sizes[i]))
            { sh_print_color("Skopiowano A: -> C:: ", 0x0000FF00); sh_println(norm); }
            return;
        }
    sh_print_color("Nie znaleziono pliku na dyskietce!\n", 0x00FF4444);
}

static void cmd_cp_advanced(const char* args)
{
    while (*args == ' ') args++;
    char src_raw[32], dst_raw[32];
    int p = 0, s = 0;
    while (args[p] && args[p] != ' ' && s < 30) src_raw[s++] = args[p++];
    src_raw[s] = 0;
    while (args[p] == ' ') p++;
    int d = 0;
    while (args[p] && args[p] != ' ' && d < 30) dst_raw[d++] = args[p++];
    dst_raw[d] = 0;

    if (src_raw[0] == 0)
    {
        sh_println("Uzycie: cp <plik> U: | cp <plik> U:folder | cp <plik> A: | cp <plik> folder");
        return;
    }
    if (dst_raw[0] == 0) { dst_raw[0] = 'U'; dst_raw[1] = ':'; dst_raw[2] = 0; }

    for (int i = 0; src_raw[i]; i++) if (src_raw[i] >= 'a' && src_raw[i] <= 'z') src_raw[i] -= 32;
    for (int i = 0; dst_raw[i]; i++) if (dst_raw[i] >= 'a' && dst_raw[i] <= 'z') dst_raw[i] -= 32;

    static unsigned char cbuf[22528];
    unsigned int rsz = 0;
    char fname[16];

    if ((src_raw[0] == 'U' || src_raw[0] == 'A') && src_raw[1] == ':')
    {
        ExtMediaVol* sv = (src_raw[0] == 'U') ? &usb_vol : &fdd_vol;
        if (!sv->mounted) { sh_print_color("Blad: Nosnik zrodlowy nie jest zamontowany!\n", 0x00FF4444); return; }
        const char* sp = src_raw + 2;
if (*sp == '\\' || *sp == '/') sp++;
char sdir[16] = "\\";
const char* slash = 0;
for (int i = 0; sp[i]; i++) if (sp[i] == '\\' || sp[i] == '/') slash = &sp[i];
if (slash)
{
int k = 1; const char* q = sp;
while (q < slash && k < 15) sdir[k++] = *q++;
sdir[k] = 0;
ufs_norm(slash + 1, fname);
}
else ufs_norm(sp, fname);
int found = 0;
for (int i = 0; i < 32; i++)
if (sv->names[i][0] != 0 && ufs_eq(sv->dirs[i], sdir) && ufs_eq(sv->names[i], fname) && !sv->is_dir[i])
{
rsz = sv->sizes[i];
for (unsigned int b = 0; b < rsz; b++) cbuf[b] = sv->data[i][b];
found = 1; break;
}
if (!found) { sh_print_color("Nie znaleziono pliku zrodlowego!\n", 0x00FF4444); return; }
}
else
{
if (!global_vol.mounted) { sh_print_color("Blad: Brak zamontowanego dysku C:!\n", 0x00FF4444); return; }
const char* sp = (src_raw[0] == 'C' && src_raw[1] == ':') ? (src_raw + 2) : src_raw;
if (*sp == '\\' || *sp == '/') sp++;
ufs_norm(sp, fname);
if (!fat32_read_file(&global_vol, fname, cbuf, 22528, &rsz))
{ sh_print_color("Nie znaleziono pliku zrodlowego na C:!\n", 0x00FF4444); return; }
}
if ((dst_raw[0] == 'U' || dst_raw[0] == 'A') && dst_raw[1] == ':')
{
ExtMediaVol* dv = (dst_raw[0] == 'U') ? &usb_vol : &fdd_vol;
if (!dv->mounted) { sh_print_color("Blad: Nosnik docelowy nie jest zamontowany (scusb / scfdd)!\n", 0x00FF4444); return; }
const char* dp = dst_raw + 2;
if (*dp == '\\' || *dp == '/') dp++;
char tdir[16] = "\\";
if (dp != 0)
{
char dname[16]; ufs_norm(dp, dname);
ext_ensure_dir(dv, dname);
tdir[0] = '\\';
int k = 0; while (dname[k] && k < 14) { tdir[1 + k] = dname[k]; k++; }
tdir[1 + k] = 0;
}
if (ext_write_internal(dv, tdir, fname, cbuf, rsz))
{
char msg[24] = {'S', 'k', 'o', 'p', 'i', 'o', 'w', 'a', 'n', 'o', ' ', 'd', 'o', ' ', dst_raw[0], ':', 0};
sh_print_color(msg, 0x0000FF00); sh_print(tdir); sh_print("\\"); sh_println(fname);
}
else sh_print_color("Blad zapisu na nosnik!\n", 0x00FF4444);
}
else
{
if (!global_vol.mounted) { sh_print_color("Blad: Brak zamontowanego dysku C:!\n", 0x00FF4444); return; }
const char* dp = (dst_raw[0] == 'C' && dst_raw[1] == ':') ? (dst_raw + 2) : dst_raw;
if (*dp == '\\' || *dp == '/') dp++;
unsigned int saved_cluster = global_vol.current_dir_cluster;
char saved_path[64];
for (int i = 0; i < 64; i++) saved_path[i] = global_vol.current_path[i];
if (*dp != 0)
{
char folder[16]; ufs_norm(dp, folder);
if (!fat32_cd(&global_vol, folder))
{
fat32_mkdir(&global_vol, folder);
if (!fat32_cd(&global_vol, folder))
{ sh_print_color("Nie mozna otworzyc folderu docelowego na C:!\n", 0x00FF4444); return; }
}
}
int ok = fat32_write_file(&global_vol, fname, cbuf, rsz);
global_vol.current_dir_cluster = saved_cluster;
for (int i = 0; i < 64; i++) global_vol.current_path[i] = saved_path[i];
if (ok) { sh_print_color("Skopiowano na dysk C: plik: ", 0x0000FF00); sh_println(fname); }
else sh_print_color("Blad zapisu pliku w folderze docelowym!\n", 0x00FF4444);
}
}
static void cmd_dirusb(void) { ext_cmd_dir(&usb_vol, 'U'); }
#endif
