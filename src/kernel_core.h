#ifndef KERNEL_CORE_H
#define KERNEL_CORE_H

#include "disk.h"

// ================= 1. TABLICA DESKRYPTOROW PRZERWAN (IDT x86 32-BIT) =================

typedef struct {
    unsigned short base_low;
    unsigned short sel;
    unsigned char  always0;
    unsigned char  flags;
    unsigned short base_high;
} __attribute__((packed)) IdtEntry;

typedef struct {
    unsigned short limit;
    unsigned int   base;
} __attribute__((packed)) IdtPtr;

static IdtEntry idt_entries[256];
static IdtPtr   idt_ptr;
static volatile unsigned int pit_ticks = 0;

static inline void idt_outb(unsigned short port, unsigned char val)
{
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

// Domyślny handler dla nieobsługiwanych przerwań
__attribute__((naked)) void isr_default_stub(void)
{
    __asm__ volatile (
        "pusha\n"
        "movb $0x20, %al\n"
        "outb %al, $0x20\n"
        "popa\n"
        "iret\n"
    );
}

// Handler sprzętowego zegara PIT (IRQ0 -> wektor 0x20)
void irq0_pit_handler_c(void)
{
    pit_ticks++;
    idt_outb(0x20, 0x20); // EOI dla Master PIC
}

__attribute__((naked)) void irq0_pit_stub(void)
{
    __asm__ volatile (
        "pusha\n"
        "call irq0_pit_handler_c\n"
        "popa\n"
        "iret\n"
    );
}

static void idt_set_gate(unsigned char num, unsigned int base, unsigned short sel, unsigned char flags)
{
    idt_entries[num].base_low  = (unsigned short)(base & 0xFFFF);
    idt_entries[num].base_high = (unsigned short)((base >> 16) & 0xFFFF);
    idt_entries[num].sel       = sel;
    idt_entries[num].always0   = 0;
    idt_entries[num].flags     = flags;
}

// Inicjalizacja IDT i remapowanie kontrolerów przerwań 8259 PIC (IRQ 0..15 -> 0x20..0x2F)
void idt_init(void)
{
    idt_ptr.limit = (sizeof(IdtEntry) * 256) - 1;
    idt_ptr.base  = (unsigned int)&idt_entries;

    unsigned short cs_val = 0x08;
    __asm__ volatile ("movw %%cs, %0" : "=r"(cs_val));
    for (int i = 0; i < 256; i++)
        idt_set_gate((unsigned char)i, (unsigned int)isr_default_stub, cs_val, 0x8E);

    // Remapowanie Master PIC (0x20) i Slave PIC (0xA0)
    idt_outb(0x20, 0x11);
    idt_outb(0xA0, 0x11);
    idt_outb(0x21, 0x20); // Master offset = 0x20 (32)
    idt_outb(0xA1, 0x28); // Slave offset  = 0x28 (40)
    idt_outb(0x21, 0x04);
    idt_outb(0xA1, 0x02);
    idt_outb(0x21, 0x01);
    idt_outb(0xA1, 0x01);

    // Maskowanie przerwań (odmaskowujemy tylko IRQ0 zegar i IRQ1 klawiaturę)
    idt_outb(0x21, 0xFC);
    idt_outb(0xA1, 0xFF);

    idt_set_gate(0x20, (unsigned int)irq0_pit_stub, cs_val, 0x8E);

    __asm__ volatile ("lidt (%0)" : : "r"(&idt_ptr));
    __asm__ volatile ("sti"); // Włączenie przerwań sprzętowych!
}

// ================= 2. USUWANIE PLIKOW I KATALOGOW FAT32 (RM / DEL) =================

static void kcore_format_83(const char* input, char out83[11])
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

int fat32_rm(MountedVolume* vol, const char* name_83)
{
    if (!vol->mounted || vol->read_only || vol->fs_type != FS_FAT32_RW)
        return 0;

    char target83[11];
    kcore_format_83(name_83, target83);

    unsigned int dir_lba = vol->data_lba + (vol->current_dir_cluster - 2) * vol->sec_per_clus;
    unsigned char sec[512];

    for (unsigned int s = 0; s < vol->sec_per_clus; s++)
    {
        if (!ata_read_sector(dir_lba + s, sec)) return 0;
        for (int e = 0; e < 16; e++)
        {
            unsigned char* entry = &sec[e * 32];
            if (entry[0] == 0x00) return 0;
            if (entry[0] == 0xE5 || entry[11] == 0x0F || (entry[11] & 0x08)) continue;

            int match = 1;
            for (int i = 0; i < 11; i++)
                if (entry[i] != (unsigned char)target83[i]) { match = 0; break; }

            if (match)
            {
                unsigned int clus_hi = (unsigned int)entry[20] | ((unsigned int)entry[21] << 8);
                unsigned int clus_lo = (unsigned int)entry[26] | ((unsigned int)entry[27] << 8);
                unsigned int clus = (clus_hi << 16) | clus_lo;

                // Oznaczamy wpis w katalogu jako usunięty (0xE5)
                entry[0] = 0xE5;
                if (!ata_write_sector(dir_lba + s, sec)) return 0;

                // Zwalniamy klastry w obu tablicach FAT1 i FAT2
                while (clus >= 2 && clus < 0x0FFFFFF8)
                {
                    unsigned int fat_sec = vol->fat_lba + (clus / 128);
                    unsigned int fat_off = clus % 128;
                    unsigned char fsec[512];
                    if (!ata_read_sector(fat_sec, fsec)) break;

                    unsigned int next_clus = ((unsigned int*)fsec)[fat_off] & 0x0FFFFFFF;
                    ((unsigned int*)fsec)[fat_off] = 0x00000000; // Klaster wolny!

                    ata_write_sector(fat_sec, fsec);
                    ata_write_sector(fat_sec + vol->fat_size_secs, fsec);
                    clus = next_clus;
                }
                return 1;
            }
        }
    }
    return 0;
}

#endif
