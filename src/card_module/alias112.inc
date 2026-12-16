/* C112 zero-copy cached alias for the JPEG LUT pass (idea from Z30 4b1e5fb5, own code).
 *
 * A41 camera readout (2026-11-22): TTBCR = 0, TTBR0 = 0xC2A54000, only 1 MiB sections; the main JPEG Y/C
 * planes are VA = PA with descriptor low bits 0x14422 (TEX 100, C 0, B 0: inner non-cacheable, shareable,
 * AP 01, domain 1) and no other mapping covers them; the RTOS heap uses 0x14426 (inner WBWA). Every row of the
 * LUT pass word-copies the plane into a cached scratch and back, ~0.3 s per 512 rows of plain traffic.
 *
 * a112_map: for a span of identity 0x14422 sections, write 0x14426 copies into a run of free first-level slots
 * inside 0x40000000..0x7FFFFFFF (free on the camera table), clean the table lines, invalidate the TLB entries
 * (inner shareable, all ASIDs), then check with ATS1CPR that both ends translate to the original PA as inner
 * write-back write-allocate. Any check failing -> undo and return 0 (the caller keeps the stock addresses).
 * a112_done: clean + invalidate the alias span by address (broadcast to both cores: the task may migrate), then
 * remove the slots again (only entries that still hold what we wrote) and invalidate the TLB.
 * No new data is read before mapping: the span was only ever accessed non-cacheably, so the D-cache (PIPT) holds
 * none of its lines; prefetched lines after mapping hold the current DRAM content. camera_verified: false.
 */
#define A112_SLOT_LO   (0x40000000u >> 20)
#define A112_SLOT_HI   (0x80000000u >> 20)
#define A112_ATTR_NC   0x14422u
#define A112_ATTR_WB   0x14426u
#define A112_MAX_MB    64u

typedef struct { u32 slot, n, pa_mb, ok; } a112_span;

static inline __attribute__((always_inline)) u32 a112_par(u32 va)
{
    u32 par;
    __asm__ volatile ("mcr p15, 0, %1, c7, c8, 0\n\tisb\n\tmrc p15, 0, %0, c7, c4, 0" : "=r"(par) : "r"(va) : "memory");
    return par;
}

/* First-level table VA (identity), or 0. */
IMG_FN static volatile u32 *a112_table(void)
{
    u32 ttbcr, ttbr;
    __asm__ volatile ("mrc p15, 0, %0, c2, c0, 2" : "=r"(ttbcr));
    __asm__ volatile ("mrc p15, 0, %0, c2, c0, 0" : "=r"(ttbr));
    if (ttbcr & 7u) return 0;
    u32 t = ttbr & ~0x3FFFu, par = a112_par(t);
    if ((par & 1u) || (par & ~0xFFFu) != t) return 0;
    return (volatile u32 *)t;
}

IMG_FN static void a112_sync_entries(volatile u32 *t, u32 first, u32 n)
{
    for (u32 k = 0; k < n; ++k)
        __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"((u32)&t[first + k]) : "memory");   /* DCCMVAC */
    __asm__ volatile ("dsb sy" ::: "memory");
    for (u32 k = 0; k < n; ++k)
        __asm__ volatile ("mcr p15, 0, %0, c8, c3, 3" :: "r"((first + k) << 20) : "memory");     /* TLBIMVAAIS */
    __asm__ volatile ("dsb sy\n\tisb" ::: "memory");
}

/* Map [va, va+bytes) (identity, non-cacheable) to a cached alias. Returns the alias VA or 0. */
IMG_FN static u32 a112_map(a112_span *sp, u32 va, u32 bytes)
{
    sp->ok = 0u;
    if (!bytes || va < 0x80000000u) return 0u;
    u32 s0 = va >> 20, s1 = (va + bytes - 1u) >> 20, n = s1 - s0 + 1u;
    if (s1 < s0 || n > A112_MAX_MB) return 0u;
    volatile u32 *t = a112_table();
    if (!t) return 0u;
    u32 par = a112_par(va);
    if ((par & 1u) || (par & ~0xFFFu) != (va & ~0xFFFu)) return 0u;               /* VA = PA */
    for (u32 k = 0; k < n; ++k) {
        u32 e = t[s0 + k];
        if ((e & 0x000FFFFFu) != A112_ATTR_NC || (e >> 20) != s0 + k) return 0u;
    }
    u32 slot = 0u;
    for (u32 a = A112_SLOT_LO; a + n <= A112_SLOT_HI && !slot; ++a) {
        u32 k = 0;
        while (k < n && !t[a + k]) ++k;
        if (k == n) slot = a; else a += k;
    }
    if (!slot) return 0u;
    for (u32 k = 0; k < n; ++k) t[slot + k] = ((s0 + k) << 20) | A112_ATTR_WB;
    a112_sync_entries(t, slot, n);
    sp->slot = slot; sp->n = n; sp->pa_mb = s0;
    u32 alias = (slot << 20) | (va & 0xFFFFFu), last = alias + bytes - 1u;
    u32 p0 = a112_par(alias), p1 = a112_par(last);
    /* PA must match; PAR[6:4] (inner attributes) 0b101 = write-back write-allocate. */
    if ((p0 & 1u) || (p1 & 1u) || (p0 & ~0xFFFu) != (va & ~0xFFFu) || (p1 & ~0xFFFu) != ((va + bytes - 1u) & ~0xFFFu) ||
        ((p0 >> 4) & 7u) != 5u) {
        for (u32 k = 0; k < n; ++k) t[slot + k] = 0u;
        a112_sync_entries(t, slot, n);
        sp->n = 0u;
        return 0u;
    }
    sp->ok = 1u;
    return alias;
}

/* Clean + invalidate the alias span, then remove the slots. */
IMG_FN static void a112_done(a112_span *sp, u32 alias, u32 bytes)
{
    if (!sp->ok) return;
    u32 ctr;
    __asm__ volatile ("mrc p15, 0, %0, c0, c0, 1" : "=r"(ctr));
    u32 line = 4u << ((ctr >> 16) & 15u);
    for (u32 p = alias & ~(line - 1u); p < alias + bytes; p += line)
        __asm__ volatile ("mcr p15, 0, %0, c7, c14, 1" :: "r"(p) : "memory");                 /* DCCIMVAC */
    __asm__ volatile ("dsb sy" ::: "memory");
    volatile u32 *t = a112_table();
    if (t) {
        for (u32 k = 0; k < sp->n; ++k)
            if (t[sp->slot + k] == (((sp->pa_mb + k) << 20) | A112_ATTR_WB)) t[sp->slot + k] = 0u;
        a112_sync_entries(t, sp->slot, sp->n);
    }
    sp->ok = 0u;
}
