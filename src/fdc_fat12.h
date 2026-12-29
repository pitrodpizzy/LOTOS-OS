#ifndef FDC_FAT12_H
#define FDC_FAT12_H

#include <stdint.h>

// Rejestry kontrolera stacji dyskietek FDC (Primary 0x3F0 - 0x3F7)
#define FDC_DOR   0x3F2
#define FDC_MSR   0x3F4
#define FDC_FIFO  0x3F5
#define FDC_CCR   0x3F7
#define FDC_DIR   0x3F7

// Bezpieczny bufor DMA ponizej 1 MB (adres fizyczny 0x00004000, wyrównany do 64 KB)
#define FDC_DMA_ADDR 0x00004000

static int fdc_motor_on = 0;
static int fdc_cur_cyl  = -1;
static int fdc_err_step = 0;
static uint8_t fdc_last_st0 = 0, fdc_last_st1 = 0, fdc_last_msr = 0, fdc_last_dir = 0;

static inline void fdc_outb(uint16_t port, uint8_t val)
{
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t fdc_inb(uint16_t port)
{
    uint8_t val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

static void fdc_sleep_ms(int ms)
{
    // Wlacz bramke kanalu 2 PIT (bit 0 portu 0x61) z bezpiecznym limitem petli (nigdy nie zawiesza!)
    uint8_t p61 = fdc_inb(0x61);
    fdc_outb(0x61, (uint8_t)((p61 | 0x01) & ~0x02));
    for (int m = 0; m < ms; m++)
    {
        uint8_t prev = fdc_inb(0x61) & 0x10;
        int ticks = 0, guard = 0;
        while (ticks < 66 && guard++ < 50000)
        {
            uint8_t cur = fdc_inb(0x61) & 0x10;
            if (cur != prev) { prev = cur; ticks++; }
        }
    }
}

static void fdc_motor(int on)
{
    if (on && !fdc_motor_on)
    {
        fdc_outb(FDC_DOR, 0x1C); // Silnik A ON + DMA/IRQ + Reset=1
        fdc_sleep_ms(500);       // Pelne 500 ms na rozpedzenie talerza dyskietki 300 RPM!
        fdc_motor_on = 1;
    }
    else if (!on && fdc_motor_on)
    {
        fdc_outb(FDC_DOR, 0x0C); // Silnik A OFF
        fdc_motor_on = 0;
    }
}

static int fdc_wait_rqm(int want_dio)
{
    for (int t = 0; t < 400000; t++)
    {
        uint8_t msr = fdc_inb(FDC_MSR);
        if (msr & 0x80)
        {
            int dio = (msr & 0x40) ? 1 : 0;
            if (want_dio == -1 || dio == want_dio) return 1;
        }
    }
    return 0;
}

static int fdc_send_cmd(uint8_t cmd)
{
    if (!fdc_wait_rqm(0)) return 0;
    fdc_outb(FDC_FIFO, cmd);
    return 1;
}

static uint8_t fdc_read_data(void)
{
    if (!fdc_wait_rqm(1)) return 0xFF;
    return fdc_inb(FDC_FIFO);
}

static void fdc_sense_interrupt(uint8_t* st0, uint8_t* cyl)
{
    fdc_send_cmd(0x08); // SENSE INTERRUPT STATUS
    *st0 = fdc_read_data();
    *cyl = fdc_read_data();
}

static int fdc_reset(void)
{
    fdc_outb(FDC_MSR, 0x80);
    fdc_sleep_ms(10);
    fdc_outb(FDC_DOR, 0x00);
    fdc_sleep_ms(20);
    fdc_outb(FDC_DOR, 0x1C);
    fdc_motor_on = 1;
    fdc_sleep_ms(450);
    fdc_outb(FDC_CCR, 0x00); // 500 kbps (1.44 MB HD)

    for (int i = 0; i < 4; i++)
    {
        uint8_t st0, cyl;
        fdc_sense_interrupt(&st0, &cyl);
    }

    // SPECIFY: SRT=3ms, HUT=240ms, HLT=16ms, ND=0 (DMA mode)
    fdc_send_cmd(0x03);
    fdc_send_cmd(0xDF);
    fdc_send_cmd(0x02);
    fdc_cur_cyl = -1;
    return 1;
}

static int fdc_recalibrate(void)
{
    fdc_motor(1);
    for (int try_i = 0; try_i < 3; try_i++)
    {
        fdc_send_cmd(0x07); // RECALIBRATE
        fdc_send_cmd(0x00); // Drive 0
        for (int w = 0; w < 600 && (fdc_inb(FDC_MSR) & 0x01); w++) fdc_sleep_ms(1); fdc_sleep_ms(20);
        uint8_t st0, cyl;
        fdc_sense_interrupt(&st0, &cyl);
        if ((st0 & 0x20) && cyl == 0) { fdc_cur_cyl = 0; return 1; }
    }
    return 0;
}

static int fdc_seek(uint8_t cyl, uint8_t head)
{
    if (fdc_cur_cyl == (int)cyl) return 1;
    fdc_motor(1);
    for (int try_i = 0; try_i < 3; try_i++)
    {
        fdc_send_cmd(0x0F); // SEEK
        fdc_send_cmd((uint8_t)((head << 2) | 0));
        fdc_send_cmd(cyl);
        for (int w = 0; w < 400 && (fdc_inb(FDC_MSR) & 0x01); w++) fdc_sleep_ms(1); fdc_sleep_ms(15);
        uint8_t st0, pcyl;
        fdc_sense_interrupt(&st0, &pcyl);
        if ((st0 & 0x20) && pcyl == cyl) { fdc_cur_cyl = (int)cyl; return 1; }
    }
    return 0;
}

// Konfiguracja kanalu 2 kontrolera ISA DMA dla bufora 512 bajtow pod FDC_DMA_ADDR
static void fdc_setup_dma(int is_write)
{
    uint32_t addr = FDC_DMA_ADDR;
    uint16_t count = 511;

    fdc_outb(0x08, 0x00); // Wlacz glowny kontroler ISA DMA1 (Command Register = 0)
    fdc_outb(0xD0, 0x00); // Wlacz nadrzedny kontroler ISA DMA2
    fdc_outb(0xD4, 0x00); // Odmaskuj kaskade DMA

    fdc_outb(0x0A, 0x06); // Maskuj kanal 2
    fdc_outb(0x0C, 0xFF); // Reset flip-flop
    fdc_outb(0x04, (uint8_t)(addr & 0xFF));
    fdc_outb(0x04, (uint8_t)((addr >> 8) & 0xFF));
    fdc_outb(0x81, (uint8_t)((addr >> 16) & 0xFF));
    fdc_outb(0x0C, 0xFF); // Reset flip-flop
    fdc_outb(0x05, (uint8_t)(count & 0xFF));
    fdc_outb(0x05, (uint8_t)((count >> 8) & 0xFF));
    fdc_outb(0x0B, is_write ? 0x4A : 0x46);
    fdc_outb(0x0A, 0x02); // Odmaskuj kanal 2
}

// Bezposredni transfer PIO (Non-DMA) z pelnym oczekiwaniem na obrót dyskietki (400 ms)
static int fdc_rw_sector_pio(uint8_t cyl, uint8_t head, uint8_t sec, uint8_t* buf, int is_write)
{
    uint8_t rates[2] = {0x00, 0x02}; // 0x00 = 500 kbps (1.44 MB HD), 0x02 = 250 kbps (720 KB DD)
    for (int r = 0; r < 2; r++)
    {
        fdc_outb(FDC_CCR, rates[r]);
        fdc_outb(FDC_DOR, 0x14); // Silnik A ON, Reset=1, tryb PIO (bez DMA)
        fdc_motor_on = 1;

        fdc_send_cmd(0x03);
        fdc_send_cmd(0xDF);
        fdc_send_cmd(0x03);      // ND=1 (tryb PIO)

        fdc_send_cmd(is_write ? 0xC5 : 0xE6);
        fdc_send_cmd((uint8_t)((head << 2) | 0));
        fdc_send_cmd(cyl);
        fdc_send_cmd(head);
        fdc_send_cmd(sec);
        fdc_send_cmd(0x02);
        fdc_send_cmd(18);
        fdc_send_cmd(0x1B);
        fdc_send_cmd(0xFF);

        int ok_bytes = 1;
        for (int b = 0; b < 512; b++)
        {
            int ready = 0;
            // Dla pierwszego bajtu czekamy do 400 ms (2 pelne obroty talerza dyskietki!)
            int max_ms = (b == 0) ? 400 : 20;
            int max_spins = (b == 0) ? 1200000 : 100000;
            for (int sp = 0; sp < max_spins; sp++)
            {
                uint8_t msr = fdc_inb(FDC_MSR);
                if ((msr & 0xA0) == 0xA0) { ready = 1; break; }
                if ((msr & 0xC0) == 0xC0 && !(msr & 0x20)) break;
            }
            if (!ready)
            {
                fdc_err_step = 100 + b;
                fdc_last_msr = fdc_inb(FDC_MSR);
                ok_bytes = 0;
                break;
            }
            if (is_write) fdc_outb(FDC_FIFO, buf[b]);
            else buf[b] = fdc_inb(FDC_FIFO);
        }

        if (fdc_wait_rqm(1))
        {
            uint8_t st0 = fdc_read_data();
            uint8_t st1 = fdc_read_data();
            uint8_t st2 = fdc_read_data();
            fdc_read_data(); fdc_read_data(); fdc_read_data(); fdc_read_data();
            fdc_last_st0 = st0; fdc_last_st1 = st1;
            (void)st2;
            if (ok_bytes && (st0 & 0xC0) == 0x00) return 1;
        }
        fdc_reset();
        fdc_recalibrate();
        fdc_seek(cyl, head);
    }
    return 0;
}

static int fdc_rw_sector(uint32_t lba, uint8_t* buf, int is_write)
{
    if (lba >= 2880) return 0;
    uint8_t cyl  = (uint8_t)(lba / 36);
    uint8_t rem  = (uint8_t)(lba % 36);
    uint8_t head = (uint8_t)(rem / 18);
    uint8_t sec  = (uint8_t)((rem % 18) + 1);

    fdc_motor(1);
    if (fdc_cur_cyl == -1 && !fdc_recalibrate()) { fdc_err_step = 1; return 0; }
    if (!fdc_seek(cyl, head)) { fdc_err_step = 3; return 0; }
    return fdc_rw_sector_pio(cyl, head, sec, buf, is_write);
}

// ================= OBSLUGA SYSTEMU PLIKOW FAT12 NA FIZYCZNEJ DYSKIETCE =================
static int fdd_hw_mounted = 0;
static uint8_t fdd_fat_buf[9 * 512];   // Tablica FAT12 (sektory 1..9)
static uint8_t fdd_root_buf[14 * 512]; // Katalog glowny FAT12 (sektory 19..32 = 224 wpisy)

static uint16_t fat12_get_cluster(uint16_t cl)
{
    uint32_t off = (uint32_t)cl + ((uint32_t)cl >> 1);
    uint16_t val = (uint16_t)fdd_fat_buf[off] | ((uint16_t)fdd_fat_buf[off + 1] << 8);
    return (cl & 1) ? (val >> 4) : (val & 0x0FFF);
}

static void fat12_set_cluster(uint16_t cl, uint16_t val)
{
    uint32_t off = (uint32_t)cl + ((uint32_t)cl >> 1);
    if (cl & 1)
    {
        fdd_fat_buf[off]     = (uint8_t)((fdd_fat_buf[off] & 0x0F) | ((val & 0x0F) << 4));
        fdd_fat_buf[off + 1] = (uint8_t)((val >> 4) & 0xFF);
    }
    else
    {
        fdd_fat_buf[off]     = (uint8_t)(val & 0xFF);
        fdd_fat_buf[off + 1] = (uint8_t)((fdd_fat_buf[off + 1] & 0xF0) | ((val >> 8) & 0x0F));
    }
}

static int fat12_flush_metadata(void)
{
    // Zapisuje obie kopie FAT12 (sektory 1..9 oraz 10..18) i katalog glowny (19..32) fizycznie na dyskietke!
    for (int s = 0; s < 9; s++)
    {
        if (!fdc_rw_sector((uint32_t)(1 + s), &fdd_fat_buf[s * 512], 1)) return 0;
        if (!fdc_rw_sector((uint32_t)(10 + s), &fdd_fat_buf[s * 512], 1)) return 0;
    }
    for (int s = 0; s < 14; s++)
    {
        if (!fdc_rw_sector((uint32_t)(19 + s), &fdd_root_buf[s * 512], 1)) return 0;
    }
    return 1;
}

static int fat12_format_floppy(void)
{
    static uint8_t bsec[512];
    for (int i = 0; i < 512; i++) bsec[i] = 0;

    // Standardowy Boot Sector DOS FAT12 (3.5" HD 1.44 MB)
    bsec[0] = 0xEB; bsec[1] = 0x3C; bsec[2] = 0x90;
    const char* oem = "LOTOS1.2";
    for (int i = 0; i < 8; i++) bsec[3 + i] = (uint8_t)oem[i];
    bsec[11] = 0x00; bsec[12] = 0x02; // 512 bajtow / sektor
    bsec[13] = 0x01;                   // 1 sektor / klaster
    bsec[14] = 0x01; bsec[15] = 0x00; // 1 sektor zarezerwowany
    bsec[16] = 0x02;                   // 2 tablice FAT
    bsec[17] = 0xE0; bsec[18] = 0x00; // 224 wpisy w katalogu glownym
    bsec[19] = 0x40; bsec[20] = 0x0B; // 2880 sektorow (1440 KB)
    bsec[21] = 0xF0;                   // Media descriptor (3.5" HD)
    bsec[22] = 0x09; bsec[23] = 0x00; // 9 sektorow na tablice FAT
    bsec[24] = 0x12; bsec[25] = 0x00; // 18 sektorow na sciezke
    bsec[26] = 0x02; bsec[27] = 0x00; // 2 glowice
    bsec[38] = 0x29;                   // Extended boot signature
    const char* vol = "LOTOS_FDD  ";
    for (int i = 0; i < 11; i++) bsec[43 + i] = (uint8_t)vol[i];
    const char* fst = "FAT12   ";
    for (int i = 0; i < 8; i++) bsec[54 + i] = (uint8_t)fst[i];
    bsec[510] = 0x55; bsec[511] = 0xAA;

    if (!fdc_rw_sector(0, bsec, 1)) return 0;

    for (int i = 0; i < 9 * 512; i++) fdd_fat_buf[i] = 0;
    fdd_fat_buf[0] = 0xF0; fdd_fat_buf[1] = 0xFF; fdd_fat_buf[2] = 0xFF;

    for (int i = 0; i < 14 * 512; i++) fdd_root_buf[i] = 0;

    if (!fat12_flush_metadata()) return 0;
    fdd_hw_mounted = 1;
    return 1;
}

static int fat12_mount_floppy(void)
{
    static uint8_t boot_sec[512];
    fdc_reset();
    fdc_last_msr = fdc_inb(FDC_MSR); fdc_last_dir = fdc_inb(FDC_DIR);
    if (!fdc_recalibrate()) { fdc_err_step = 1; fdd_hw_mounted = 0; return 0; }

    fdc_seek(1, 0);
    fdc_seek(0, 0);

    // Jesli nie da sie fizycznie odczytac sektora 0 -> brak dyskietki w napedzie!
    if (!fdc_rw_sector(0, boot_sec, 0)) { fdc_err_step = 2; fdd_hw_mounted = 0; return 0; }

    // Sektor 0 odczytany fizycznie, sprawdzamy czy ma poprawny uklad FAT12
    uint16_t bps = (uint16_t)boot_sec[11] | ((uint16_t)boot_sec[12] << 8);
    if (boot_sec[510] != 0x55 || boot_sec[511] != 0xAA || bps != 512 || boot_sec[16] == 0)
    {
        fdd_hw_mounted = 0;
        return -1; // Dyskietka jest w stacji, ale jest NIESFORMATOWANA!
    }

    for (int s = 0; s < 9; s++)
        if (!fdc_rw_sector((uint32_t)(1 + s), &fdd_fat_buf[s * 512], 0)) { fdd_hw_mounted = 0; return 0; }

    for (int s = 0; s < 14; s++)
        if (!fdc_rw_sector((uint32_t)(19 + s), &fdd_root_buf[s * 512], 0)) { fdd_hw_mounted = 0; return 0; }

    fdd_hw_mounted = 1;
    return 1;
}

// Weryfikuje przed kazda operacja, czy dyskietka nie zostala wyjeta lub zmieniona!
static int fdc_disk_changed(void) { fdc_motor(1); return (fdc_inb(FDC_DIR) & 0x80) ? 1 : 0; }
static int fat12_check_media(void)
{
    if (!fdd_hw_mounted) return 0;
    if (fdc_disk_changed())
    {
        // Dyskietka zostala wyjeta - natychmiast uniewazniamy stary bufor!
        fdd_hw_mounted = 0;
        // Probujemy zamontowac ponownie (jesli wlozono nowa dyskietke, wczyta ja; jesli pusto, zwroci 0!)
        return fat12_mount_floppy();
    }
    return 1;
}

static void fat12_format_83(const char* name, char out11[11])
{
    for (int i = 0; i < 11; i++) out11[i] = ' ';
    int p = 0, out_i = 0;
    while (name[p] == ' ' || name[p] == '\\' || name[p] == '/') p++;
    while (name[p] && name[p] != '.' && out_i < 8)
    {
        char c = name[p++];
        if (c >= 'a' && c <= 'z') c -= 32;
        out11[out_i++] = c;
    }
    while (name[p] && name[p] != '.') p++;
    if (name[p] == '.')
    {
        p++; out_i = 8;
        while (name[p] && out_i < 11)
        {
            char c = name[p++];
            if (c >= 'a' && c <= 'z') c -= 32;
            out11[out_i++] = c;
        }
    }
}

static int fat12_read_file(const char* filename, uint8_t* dst, uint32_t max_len, uint32_t* out_size)
{
    if (!fat12_check_media()) return 0;
    char n11[11];
    fat12_format_83(filename, n11);

    for (int i = 0; i < 224; i++)
    {
        uint8_t* ent = &fdd_root_buf[i * 32];
        if (ent[0] == 0x00) break;
        if (ent[0] == 0xE5 || (ent[11] & 0x08) || (ent[11] & 0x10)) continue;

        int eq = 1;
        for (int k = 0; k < 11; k++) if ((char)ent[k] != n11[k]) { eq = 0; break; }
        if (!eq) continue;

        uint16_t cl = (uint16_t)ent[26] | ((uint16_t)ent[27] << 8);
        uint32_t sz = (uint32_t)ent[28] | ((uint32_t)ent[29] << 8) | ((uint32_t)ent[30] << 16) | ((uint32_t)ent[31] << 24);
if (sz > max_len) sz = max_len;
*out_size = sz;
uint32_t copied = 0;
static uint8_t sec_tmp[512];
while (cl >= 2 && cl < 0xFF8 && copied < sz)
{
uint32_t lba = 33 + (uint32_t)(cl - 2);
if (!fdc_rw_sector(lba, sec_tmp, 0)) return 0;
uint32_t chunk = sz - copied;
if (chunk > 512) chunk = 512;
for (uint32_t b = 0; b < chunk; b++) dst[copied + b] = sec_tmp[b];
copied += chunk;
cl = fat12_get_cluster(cl);
}
return 1;
}
return 0;
}
static int fat12_write_file(const char* filename, const uint8_t* src, uint32_t size)
{
if (!fat12_check_media()) return 0;
char n11[11];
fat12_format_83(filename, n11);
// Jesli plik juz istnieje, najpierw zwalniamy jego stare klastry
int free_ent = -1;
for (int i = 0; i < 224; i++)
{
uint8_t* ent = &fdd_root_buf[i * 32];
if (ent[0] == 0x00 || ent[0] == 0xE5)
{
if (free_ent == -1) free_ent = i;
if (ent[0] == 0x00) break;
continue;
}
int eq = 1;
for (int k = 0; k < 11; k++) if ((char)ent[k] != n11[k]) { eq = 0; break; }
if (eq)
{
uint16_t cl = (uint16_t)ent[26] | ((uint16_t)ent[27] << 8);
while (cl >= 2 && cl < 0xFF8)
{
uint16_t nxt = fat12_get_cluster(cl);
fat12_set_cluster(cl, 0x000);
cl = nxt;
}
ent[0] = 0xE5;
if (free_ent == -1) free_ent = i;
}
}
if (free_ent == -1) return 0;
uint16_t first_cl = 0, prev_cl = 0;
uint32_t written = 0;
static uint8_t sec_tmp[512];
while (written < size || (size == 0 && first_cl == 0))
{
uint16_t found_cl = 0;
for (uint16_t c = 2; c < 2849; c++)
if (fat12_get_cluster(c) == 0x000) { found_cl = c; break; }
if (found_cl == 0) return 0; // Brak wolnego miejsca na dyskietce!
fat12_set_cluster(found_cl, 0xFFF);
if (first_cl == 0) first_cl = found_cl;
if (prev_cl != 0) fat12_set_cluster(prev_cl, found_cl);
prev_cl = found_cl;
for (int b = 0; b < 512; b++) sec_tmp[b] = 0;
uint32_t chunk = size - written;
if (chunk > 512) chunk = 512;
for (uint32_t b = 0; b < chunk; b++) sec_tmp[b] = src[written + b];
// Fizyczny zapis sektora danych na dyskietke!
if (!fdc_rw_sector(33 + (uint32_t)(found_cl - 2), sec_tmp, 1)) return 0;
written += chunk;
if (size == 0) break;
}
uint8_t* ent = &fdd_root_buf[free_ent * 32];
for (int k = 0; k < 32; k++) ent[k] = 0;
for (int k = 0; k < 11; k++) ent[k] = (uint8_t)n11[k];
ent[11] = 0x20; // Archive
ent[26] = (uint8_t)(first_cl & 0xFF);
ent[27] = (uint8_t)((first_cl >> 8) & 0xFF);
ent[28] = (uint8_t)(size & 0xFF);
ent[29] = (uint8_t)((size >> 8) & 0xFF);
ent[30] = (uint8_t)((size >> 16) & 0xFF);
ent[31] = (uint8_t)((size >> 24) & 0xFF);
return fat12_flush_metadata();
}
static int fat12_delete_file(const char* filename)
{
if (!fat12_check_media()) return 0;
char n11[11];
fat12_format_83(filename, n11);
for (int i = 0; i < 224; i++)
{
uint8_t* ent = &fdd_root_buf[i * 32];
if (ent[0] == 0x00) break;
if (ent[0] == 0xE5 || (ent[11] & 0x08) || (ent[11] & 0x10)) continue;
int eq = 1;
for (int k = 0; k < 11; k++) if ((char)ent[k] != n11[k]) { eq = 0; break; }
if (eq)
{
uint16_t cl = (uint16_t)ent[26] | ((uint16_t)ent[27] << 8);
while (cl >= 2 && cl < 0xFF8)
{
uint16_t nxt = fat12_get_cluster(cl);
fat12_set_cluster(cl, 0x000);
cl = nxt;
}
ent[0] = 0xE5;
return fat12_flush_metadata();
}
}
return 0;
}
#endif
