/* B23 (2026-11-27, -DB23_PERIPH, readout only, with -DB22_SYSMAP): peripheral ID / status registers at "save log".
 *
 * Every device read goes through a tiny ARM-state reader that runs with IRQ / FIQ / async aborts masked and VBAR
 * pointing at the module's own vector table (Z30 bench v4's method), whose data-abort entry only sets a flag and skips
 * the load: a register that does not answer is recorded as an error instead of stopping the camera. A self-test reads
 * VA 0x00000000 first (an L1 fault in the stock page table, B22): unless that abort is caught, no device is touched.
 * Not read on purpose: GICC_IAR / AIAR (acknowledge), SD data port +0x20 (FIFO), the 0x04282xxx block (EXMCU / SPI
 * traffic, Z30 linux.md), anything not in the lists below. Registers read: GIC distributor (CTLR, TYPER, IIDR, enable,
 * pending, active, priority, targets, config, PPI / SPI status, ID), GIC CPU interface (CTLR, PMR, BPR, RPR, HPPIR,
 * ABPR, APR, IIDR), GIC-400 virtual control (GICH 0x04304000 first 4 words), SP805 0x0426C000 (LOAD, VALUE, CONTROL,
 * RIS, MIS, LOCK, ITCR, IDs), CRG 0x04280000 / 0x04280400 / 0x04281000 blocks, the first 16 words of six display
 * controller blocks, SDHCI 0x2A100000 / 0x2A200000 standard registers and the Milbeaut bridge (+0x200).
 * Record 0x8000 .. 0x10000 (B22 keeps 0x4000 .. 0x7F80; the reader code sits at 0x7F80): header 'B23R' {version,
 * status (0 ok, 1 high vectors / Thumb exceptions, 2 self-test not caught), ms, count, VBAR, SCTLR, CPSR, CNTKCTL,
 * CNTP_CTL, CNTV_CTL, CNTP_CVAL lo / hi, CNTV_CVAL lo / hi, ms after, self-test flag}, address list from 0x8100, then (value, error flag) pairs. decode: research/qemu/decode_b23.py.
 * camera_verified: false. */
#define B23_OFF      0x8000u
#define B23_LIST     0x8100u
#define B23_MAX      1200u
#define B23_CODE     0x7F80u
#define B23_FN __attribute__((section(".z5img.cm"), noinline, used, optimize("no-tree-loop-distribute-patterns", \
                              "no-jump-tables", "no-tree-switch-conversion")))

typedef void (*b23_reader_fn)(const u32 *list, u32 n, u32 flag, u32 *out);

B23_FN static u32 b23_range(u32 *list, u32 n, u32 base, u32 words)
{
    u32 i;
    for (i = 0; i < words && n < B23_MAX; i++) list[n++] = base + i * 4u;
    return n;
}

#ifdef C12_CLKSCAN
/* C12 (2026-12-08): CPU clock search, read-only. CRG page 0x04281000 (again, and the never-read rest of the page),
 * then the first 64 words of the CRG neighbour pages. Not 0x04282xxx (GPIO / EX MCU), not 0x04287xxx (clock
 * switch controller: C5 hung, the PTP firmware refuses it). */
B23_FN static u32 c12_build(u32 *l)
{
    u32 n = 0u, k;
    n = b23_range(l, n, 0x04281000u, 192u);
    n = b23_range(l, n, 0x04281300u, 192u);
    for (k = 3u; k < 16u; k++) {
        if (k == 7u) continue;
        n = b23_range(l, n, 0x04280000u + k * 0x1000u, 64u);
    }
    return n;
}

/* CNTVCT low word / PMCCNTR (B21's readers). */
B23_FN static u32 c12_cntvct(void)
{
    u32 lo, hi;
    __asm__ volatile ("isb\nmrrc p15, 1, %0, %1, c14" : "=r"(lo), "=r"(hi));
    (void)hi;
    return lo;
}

B23_FN static u32 c12_pmccntr(void)
{
    u32 v;
    __asm__ volatile ("isb\nmrc p15, 0, %0, c9, c13, 0" : "=r"(v));
    return v;
}

/* Three windows of 480000 timer ticks; cycles over each. Bails out after 100 ms of the module clock (no timer). */
B23_FN static void c12_freq(volatile u32 *h)
{
    u32 pmcr, en, r, t0, t1, c0, c1, m0, v;
    __asm__ volatile ("mrc p15, 0, %0, c14, c0, 0" : "=r"(v)); h[17] = v;                 /* CNTFRQ */
    __asm__ volatile ("mrc p15, 0, %0, c9, c12, 0" : "=r"(pmcr));
    __asm__ volatile ("mrc p15, 0, %0, c9, c12, 1" : "=r"(en));
    h[18] = pmcr; h[19] = en;
    __asm__ volatile ("mcr p15, 0, %0, c9, c12, 0\nisb" :: "r"((pmcr | 1u) & ~8u) : "memory");   /* E, no /64 */
    __asm__ volatile ("mcr p15, 0, %0, c9, c12, 1\nisb" :: "r"(0x80000000u) : "memory");        /* cycle counter */
    for (r = 0; r < 3u; r++) {
        m0 = *(volatile u32 *)CM_MS_CLOCK;
        t0 = c12_cntvct(); c0 = c12_pmccntr();
        do {
            t1 = c12_cntvct();
        } while ((u32)(t1 - t0) < 480000u && (u32)(*(volatile u32 *)CM_MS_CLOCK - m0) < 100u);
        c1 = c12_pmccntr();
        h[20u + 3u * r] = t1 - t0;
        h[21u + 3u * r] = c1 - c0;
        h[22u + 3u * r] = *(volatile u32 *)CM_MS_CLOCK - m0;
    }
    if (!(en & 0x80000000u)) __asm__ volatile ("mcr p15, 0, %0, c9, c12, 2\nisb" :: "r"(0x80000000u) : "memory");
    __asm__ volatile ("mcr p15, 0, %0, c9, c12, 0\nisb" :: "r"(pmcr) : "memory");
    h[29] = 0x43313243u;                                                                    /* 'C12C' */
}
#endif

B23_FN static u32 b23_build(u32 *l)
{
    u32 n = 0u, k, base;
#ifdef C12_CLKSCAN
    (void)k; (void)base;
    return c12_build(l);
#endif
#if defined(B23_EMU_LIST) && B23_EMU_LIST == 0
    return 0u;                                      /* emulator, compat GIC elsewhere: self-test only */
#endif
    n = b23_range(l, n, 0x04301000u, 4u);           /* GICD CTLR, TYPER, IIDR, (0x00C) */
    n = b23_range(l, n, 0x04301080u, 8u);           /* IGROUPR */
    n = b23_range(l, n, 0x04301100u, 8u);           /* ISENABLER */
    n = b23_range(l, n, 0x04301200u, 8u);           /* ISPENDR */
    n = b23_range(l, n, 0x04301300u, 8u);           /* ISACTIVER */
    n = b23_range(l, n, 0x04301400u, 64u);          /* IPRIORITYR */
    n = b23_range(l, n, 0x04301800u, 64u);          /* ITARGETSR */
    n = b23_range(l, n, 0x04301C00u, 16u);          /* ICFGR */
    n = b23_range(l, n, 0x04301D00u, 16u);          /* PPISR / SPISR (GIC-400) */
    n = b23_range(l, n, 0x04301FD0u, 12u);          /* peripheral / component IDs */
    n = b23_range(l, n, 0x04302000u, 3u);           /* GICC CTLR, PMR, BPR (not IAR at 0x00C) */
    n = b23_range(l, n, 0x04302014u, 3u);           /* RPR, HPPIR, ABPR (not AIAR at 0x020) */
    n = b23_range(l, n, 0x043020D0u, 4u);           /* APR */
    n = b23_range(l, n, 0x043020FCu, 1u);           /* IIDR */
#if defined(B23_EMU_LIST) && B23_EMU_LIST == 1
    return n;                                       /* emulator (accurate): only the modelled GIC; QEMU stops on any
                                                     * unmodelled register by design (z5-lab-unmodeled) */
#endif
    n = b23_range(l, n, 0x04304000u, 4u);           /* GICH HCR, VTR, VMCR, (0x0C) */
#if defined(B23_EMU_LIST) && B23_EMU_LIST == 2
    return n;                                       /* emulator (accurate, GIC-400 model): GICD, GICC and GICH */
#endif
    n = b23_range(l, n, 0x0426C000u, 2u);           /* SP805 LOAD, VALUE */
    n = b23_range(l, n, 0x0426C008u, 1u);           /* CONTROL (not INTCLR at 0x00C, write-only) */
    n = b23_range(l, n, 0x0426C010u, 2u);           /* RIS, MIS */
    n = b23_range(l, n, 0x0426CC00u, 1u);           /* LOCK */
    n = b23_range(l, n, 0x0426CF00u, 1u);           /* ITCR */
    n = b23_range(l, n, 0x0426CFE0u, 8u);           /* PeriphID0-3, PCellID0-3 */
    n = b23_range(l, n, 0x04280000u, 64u);          /* CRG blocks the firmware uses most */
    n = b23_range(l, n, 0x04280400u, 64u);
    n = b23_range(l, n, 0x04281000u, 192u);
    for (k = 0; k < 6u; k++) {                      /* display controller blocks (stock literals), first 16 words */
        base = k == 0u ? 0x20140000u : k == 1u ? 0x20141000u : k == 2u ? 0x20142000u : k == 3u ? 0x20143000u :
               k == 4u ? 0x2014D000u : 0x2014E000u;
        n = b23_range(l, n, base, 16u);
    }
    for (k = 0; k < 2u; k++) {                      /* SDHCI 0 / 1 */
        base = k ? 0x2A200000u : 0x2A100000u;
        n = b23_range(l, n, base, 8u);              /* 0x00 .. 0x1C: SDMA, block, argument, command, responses */
        n = b23_range(l, n, base + 0x24u, 10u);     /* PRESENT .. MAX CURRENT (skip the data port 0x20) */
        n = b23_range(l, n, base + 0xFCu, 1u);      /* versions */
        n = b23_range(l, n, base + 0x200u, 16u);    /* Milbeaut bridge */
    }
    return n;
}

#ifdef B24_DISPLAY
/* B24 (2026-11-27, -DB24_DISPLAY with B23): read the display controller instead of the B23 list (B23's results are
 * in DIAG17 / DIAG18). Instances 0x20140000 / 0x20144000 / 0x20148000 are the three the QEMU model covers;
 * 0x2014C000 appears in the stock literals (0x2014D000 / E000 / F800) but is not modelled (camera only). Each
 * instance: the 277 registers of b24_display.inc. */
#include "b24_display.inc"
#ifndef B24_EMU_INSTANCES
#define B24_EMU_INSTANCES 4u
#endif
B23_FN static u32 b24_build(u32 *l)
{
    u32 n = 0u, k;
    for (k = 0; k < B24_EMU_INSTANCES; k++) n = b24_instance(l, n, 0x20140000u + k * 0x4000u);
    return n;
}
#endif

/* ARM-state code (written as words, the module is Thumb): vector table, data-abort handler, reader loop.
 *   00 b .  04 b .  08 b .  0C b .  10 b dabt  14 b .  18 b .  1C b .
 *   20 dabt: mov r2, #1 ; subs pc, lr, #4               (flag, skip the faulting load)
 *   28 loop: ldr ip, [r0], #4 ; mov r2, #0 ; ldr ip, [ip] ; str ip, [r3], #4 ; str r2, [r3], #4 ;
 *            subs r1, r1, #1 ; bne loop ; bx lr */
B23_FN static void b23_put_code(u32 *c)
{
    u32 i;
    for (i = 0; i < 8u; i++) c[i] = 0xEAFFFFFEu;
    c[4] = 0xEA000002u;
    c[8] = 0xE3A02001u; c[9] = 0xE25EF004u;
    c[10] = 0xE490C004u; c[11] = 0xE3A02000u; c[12] = 0xE59CC000u; c[13] = 0xE483C004u;
    c[14] = 0xE4832004u; c[15] = 0xE2511001u; c[16] = 0x1AFFFFF8u; c[17] = 0xE12FFF1Eu;
    for (i = 0; i < 18u; i++)
        __asm__ volatile ("mcr p15, 0, %0, c7, c11, 1" :: "r"((u32)(c + i)) : "memory");   /* DCCMVAU */
    __asm__ volatile ("dsb sy\nmcr p15, 0, %0, c7, c5, 0\nmcr p15, 0, %0, c7, c5, 6\ndsb sy\nisb" :: "r"(0u) : "memory");
}

/* Run the reader over list[0..n) with VBAR on our table, interrupts and async aborts masked; restore everything. */
B23_FN static void b23_run(u32 *code, const u32 *list, u32 n, u32 *out)
{
    u32 cpsr, vbar;
    __asm__ volatile ("mrs %0, cpsr\ncpsid aif" : "=r"(cpsr) :: "memory", "cc");
    __asm__ volatile ("mrc p15, 0, %0, c12, c0, 0" : "=r"(vbar));
    __asm__ volatile ("mcr p15, 0, %0, c12, c0, 0\nisb" :: "r"((u32)code) : "memory");
    ((b23_reader_fn)((u32)code + 0x28u))(list, n, 0u, out);   /* even address: blx enters ARM state */
    __asm__ volatile ("mcr p15, 0, %0, c12, c0, 0\nisb" :: "r"(vbar) : "memory");
    __asm__ volatile ("msr cpsr_cx, %0" :: "r"(cpsr) : "memory", "cc");   /* cx: A (bit 8) is in the x field */
}

B23_FN static void b23_snapshot(u32 *b)
{
    volatile u32 *h = (volatile u32 *)(b + B23_OFF / 4u);
    u32 *list = b + B23_LIST / 4u, *out, *code, n, i, v, lo, hi, test[1], tout[2];
    for (i = 0; i < (0x10000u - B23_OFF) / 4u; i++) b[B23_OFF / 4u + i] = 0u;
    h[0] = 0x52333242u;                             /* 'B23R' */
    h[1] = 1u;
    h[3] = *(volatile u32 *)CM_MS_CLOCK;
    __asm__ volatile ("mrc p15, 0, %0, c12, c0, 0" : "=r"(v)); h[5] = v;
    __asm__ volatile ("mrc p15, 0, %0, c1, c0, 0" : "=r"(v)); h[6] = v;
    __asm__ volatile ("mrs %0, cpsr" : "=r"(v)); h[7] = v;
    __asm__ volatile ("mrc p15, 0, %0, c14, c1, 0" : "=r"(v)); h[8] = v;    /* CNTKCTL */
    __asm__ volatile ("mrc p15, 0, %0, c14, c2, 1" : "=r"(v)); h[9] = v;    /* CNTP_CTL */
    __asm__ volatile ("mrc p15, 0, %0, c14, c3, 1" : "=r"(v)); h[10] = v;   /* CNTV_CTL */
    __asm__ volatile ("mrrc p15, 2, %0, %1, c14" : "=r"(lo), "=r"(hi)); h[11] = lo; h[12] = hi;   /* CNTP_CVAL */
    __asm__ volatile ("mrrc p15, 3, %0, %1, c14" : "=r"(lo), "=r"(hi)); h[13] = lo; h[14] = hi;   /* CNTV_CVAL */
#ifdef C12_CLKSCAN
    h[1] = 12u;                                     /* record version 12: C12 clock probe */
    c12_freq(h);
#endif
    if (h[6] & ((1u << 13) | (1u << 30))) { h[2] = 1u; goto done; }      /* high vectors or Thumb exceptions */
    code = (u32 *)(((u32)b + B23_CODE + 31u) & ~31u);
    b23_put_code(code);
    test[0] = 0x00000000u;                          /* self-test: an L1 translation fault (B22 map) */
    tout[0] = 0u; tout[1] = 0u;
    b23_run(code, test, 1u, tout);
    h[16] = tout[1];                                /* self-test flag: 1 = the abort was caught */
    if (tout[1] != 1u) { h[2] = 2u; goto done; }    /* the abort was not caught: touch no device */
#ifdef B24_DISPLAY
    n = b24_build(list);
    h[1] = 24u;                                     /* record version 24: display list */
#else
    n = b23_build(list);
#endif
    out = list + ((n + 1u) & ~1u);
    if (n) b23_run(code, list, n, out);             /* the reader loop needs n >= 1 */
    h[4] = n;                                       /* registers read */
    h[2] = 0u;
done:
    h[15] = *(volatile u32 *)CM_MS_CLOCK;
}
