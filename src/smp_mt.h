#ifndef SMP_MT_H
#define SMP_MT_H

#include <stdint.h>

#define SMP_MAX_THREADS 10
#define LAPIC_BASE      0xFEE00000U
#define LAPIC_ID        0x0020U
#define LAPIC_SVR       0x00F0U
#define LAPIC_ICR_LOW   0x0300U
#define LAPIC_ICR_HIGH  0x0310U
#define SMP_TRAMP_ADDR  0x00008000U

typedef void (*smp_job_fn)(int start, int end, void* arg);

static volatile int smp_online_cpus = 1;
static volatile int smp_active_threads = 1;
static volatile int smp_job_gen = 0;
static volatile int smp_workers_done = 0;
static volatile smp_job_fn smp_cur_fn = 0;
static void* volatile smp_cur_arg = 0;
static volatile int smp_slice_start[SMP_MAX_THREADS];
static volatile int smp_slice_end[SMP_MAX_THREADS];
static volatile int smp_ap_lock = 0;
static int smp_initialized = 0;

static uint8_t smp_ap_stacks[SMP_MAX_THREADS][8192] __attribute__((aligned(16)));

static inline uint32_t lapic_read(uint32_t reg)
{
    return *(volatile uint32_t*)(LAPIC_BASE + reg);
}

static inline void lapic_write(uint32_t reg, uint32_t val)
{
    *(volatile uint32_t*)(LAPIC_BASE + reg) = val;
    (void)*(volatile uint32_t*)(LAPIC_BASE + LAPIC_ID);
}

static int smp_can_access_lapic(void)
{
    uint32_t eax = 1, ebx = 0, ecx = 0, edx = 0;
    __asm__ volatile ("cpuid" : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    if (!(edx & (1U << 9))) return 0; // Brak sprzetowego APIC

    uint32_t cr0 = 0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    if (cr0 & 0x80000000U) {
        // Jesli stronicowanie (PG) jest wlaczone, sprawdzamy czy katalog stron mapuje 0xFEE00000 oraz 0x00008000!
        uint32_t cr3 = 0;
        __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
        uint32_t* pd = (uint32_t*)(uintptr_t)(cr3 & 0xFFFFF000U);
        if (!(pd[0] & 1U)) return 0;
        uint32_t pde_apic = pd[LAPIC_BASE >> 22];
        if (!(pde_apic & 1U)) return 0;
        if (!(pde_apic & 0x80U)) {
            uint32_t* pt = (uint32_t*)(uintptr_t)(pde_apic & 0xFFFFF000U);
            if (!(pt[(LAPIC_BASE >> 12) & 0x3FFU] & 1U)) return 0;
        }
    }
    return 1;
}

static void smp_ap_entry_c(void)
{
    while (__sync_lock_test_and_set(&smp_ap_lock, 1)) {
        __asm__ volatile ("pause");
    }
    int tid = smp_online_cpus;
    if (tid < SMP_MAX_THREADS) {
        smp_online_cpus = tid + 1;
    } else {
        __sync_lock_release(&smp_ap_lock);
        while (1) __asm__ volatile ("hlt");
    }
    __sync_lock_release(&smp_ap_lock);

    int last_gen = 0;
    while (1) {
        int g = smp_job_gen;
        if (g != last_gen) {
            last_gen = g;
            if (tid < smp_active_threads && smp_cur_fn) {
                int s = smp_slice_start[tid];
                int e = smp_slice_end[tid];
                if (s < e) smp_cur_fn(s, e, smp_cur_arg);
            }
            __sync_fetch_and_add(&smp_workers_done, 1);
        }
        __asm__ volatile ("pause");
    }
}

static void smp_init(void)
{
    if (smp_initialized) return;
    smp_initialized = 1;

    if (!smp_can_access_lapic()) {
        smp_online_cpus = 1;
        return;
    }

    // Wlaczenie Local APIC w rejestrze SVR (bit 8 = APIC Software Enable)
    uint32_t svr = lapic_read(LAPIC_SVR);
    if (!(svr & 0x100U)) lapic_write(LAPIC_SVR, svr | 0x100U);

    uint8_t* tr = (uint8_t*)SMP_TRAMP_ADDR;
    for (int i = 0; i < 512; i++) tr[i] = 0;

    // 16-bitowy kod startowy (CS:IP = 0x0800:0x0000 -> 0x8000):
    // 0x66 0x0F 0x01 0x16 0x50 0x80 = o32 lgdt [0x8050] (laduje pelna 32-bitowa baze GDT!)
    static const uint8_t code16[] = {
        0xFA,                               // cli
        0x31, 0xC0,                         // xor ax, ax
        0x8E, 0xD8,                         // mov ds, ax
        0x66, 0x0F, 0x01, 0x16, 0x50, 0x80, // o32 lgdt [0x8050]
        0x0F, 0x20, 0xC0,                   // mov eax, cr0
        0x0C, 0x01,                         // or al, 1
        0x0F, 0x22, 0xC0,                   // mov cr0, eax
        0x66, 0xEA, 0x30, 0x80, 0x00, 0x00, 0x08, 0x00 // jmp far 0x08:0x00008030
    };
    for (unsigned int i = 0; i < sizeof(code16); i++) tr[i] = code16[i];

    // GDT pod 0x8060
    uint64_t* gdt = (uint64_t*)(SMP_TRAMP_ADDR + 0x60);
    gdt[0] = 0x0000000000000000ULL;
    gdt[1] = 0x00CF9A000000FFFFULL; // 0x08: 32-bit Code
    gdt[2] = 0x00CF92000000FFFFULL; // 0x10: 32-bit Data

    // GDTR pod 0x8050
    *(uint16_t*)(SMP_TRAMP_ADDR + 0x50) = 23;
    *(uint32_t*)(SMP_TRAMP_ADDR + 0x52) = SMP_TRAMP_ADDR + 0x60;

    // 32-bitowy kod pod 0x8030
    uint8_t* c32 = (uint8_t*)(SMP_TRAMP_ADDR + 0x30);
    int p = 0;
    c32[p++] = 0x66; c32[p++] = 0xB8; c32[p++] = 0x10; c32[p++] = 0x00; // mov ax, 0x10
    c32[p++] = 0x8E; c32[p++] = 0xD8; // mov ds, ax
    c32[p++] = 0x8E; c32[p++] = 0xC0; // mov es, ax
    c32[p++] = 0x8E; c32[p++] = 0xD0; // mov ss, ax
    c32[p++] = 0xB8; c32[p++] = 0x01; c32[p++] = 0x00; c32[p++] = 0x00; c32[p++] = 0x00; // mov eax, 1
    c32[p++] = 0xF0; c32[p++] = 0x0F; c32[p++] = 0xC1; c32[p++] = 0x05; // lock xadd [0x8080], eax
    *(uint32_t*)&c32[p] = SMP_TRAMP_ADDR + 0x80; p += 4;
    c32[p++] = 0xC1; c32[p++] = 0xE0; c32[p++] = 0x0D; // shl eax, 13 (8192 B)
    c32[p++] = 0x05; // add eax, stack_base + 8192
    *(uint32_t*)&c32[p] = (uint32_t)(uintptr_t)&smp_ap_stacks[0][8192]; p += 4;
    c32[p++] = 0x89; c32[p++] = 0xC4; // mov esp, eax
    c32[p++] = 0xB8; // mov eax, smp_ap_entry_c
    *(uint32_t*)&c32[p] = (uint32_t)(uintptr_t)&smp_ap_entry_c; p += 4;
    c32[p++] = 0xFF; c32[p++] = 0xD0; // call eax

    *(volatile uint32_t*)(SMP_TRAMP_ADDR + 0x80) = 1;

    uint32_t bsp_id = (lapic_read(LAPIC_ID) >> 24) & 0xFF;
    for (uint32_t apic = 0; apic < 10; apic++) {
        if (apic == bsp_id) continue;
        lapic_write(LAPIC_ICR_HIGH, apic << 24);
        lapic_write(LAPIC_ICR_LOW, 0x00004500U); // INIT
        for (volatile int d = 0; d < 40000; d++);

        for (int sipi = 0; sipi < 2; sipi++) {
            lapic_write(LAPIC_ICR_HIGH, apic << 24);
            lapic_write(LAPIC_ICR_LOW, 0x00004608U); // SIPI -> 0x8000
            for (volatile int d = 0; d < 20000; d++);
        }
    }
    for (volatile int w = 0; w < 250000; w++);
    if (smp_online_cpus > SMP_MAX_THREADS) smp_online_cpus = SMP_MAX_THREADS;
}

static void smp_parallel_for(int total_items, int requested_threads, smp_job_fn fn, void* arg)
{
    if (!fn || total_items <= 0) return;
    int threads = requested_threads;
    if (threads < 1) threads = 1;
    if (threads > smp_online_cpus) threads = smp_online_cpus;
    if (threads > SMP_MAX_THREADS) threads = SMP_MAX_THREADS;
    if (threads > total_items) threads = total_items;

    if (threads <= 1) {
        fn(0, total_items, arg);
        return;
    }

    int chunk = (total_items + threads - 1) / threads;
    for (int t = 0; t < threads; t++) {
        int s = t * chunk;
        int e = s + chunk;
        if (s > total_items) s = total_items;
        if (e > total_items) e = total_items;
        smp_slice_start[t] = s;
        smp_slice_end[t] = e;
    }

    smp_cur_fn = fn;
    smp_cur_arg = arg;
    smp_active_threads = threads;
    smp_workers_done = 0;
    __sync_synchronize();
    smp_job_gen++;

    if (smp_slice_start[0] < smp_slice_end[0]) {
        fn(smp_slice_start[0], smp_slice_end[0], arg);
    }

    while (smp_workers_done < (threads - 1)) {
        __asm__ volatile ("pause");
    }
}

#endif
