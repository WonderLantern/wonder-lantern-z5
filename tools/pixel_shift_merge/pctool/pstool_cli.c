/* Command-line front end of the PC merge tool (tests / batch):
 *   pstool_cli [--dng] [--jpg] [--tif] [--out DIR] [--threads N] [--n 4|8|16|24] [--group K] [--list] PATH...
 * PATH = NEF files or folders (subfolders 3 deep). Default output: DNG + JPG next to the first NEF of each set. */
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "pstool.h"

static void prog(void *ctx, int g, int pct) { (void)ctx; (void)g; fprintf(stderr, "\r  %3d %%", pct); }

int wmain(int argc, wchar_t **argv)
{
    setvbuf(stdout, 0, _IONBF, 0);
    int outputs = 0, threads = 0, force = 0, only = -1, list = 0, ideal4 = 0, nosmooth = 0, gather = 0;
    const wchar_t *out = 0;
    pst_file_t *files = 0; int n = 0, cap = 0;
    for (int i = 1; i < argc; ++i) {
        if (!wcscmp(argv[i], L"--dng")) outputs |= PST_OUT_DNG;
        else if (!wcscmp(argv[i], L"--jpg")) outputs |= PST_OUT_JPG;
        else if (!wcscmp(argv[i], L"--tif")) outputs |= PST_OUT_TIF;
        else if (!wcscmp(argv[i], L"--list")) list = 1;
        else if (!wcscmp(argv[i], L"--ideal4")) ideal4 = 1;
        else if (!wcscmp(argv[i], L"--nosmooth")) nosmooth = 1;
        else if (!wcscmp(argv[i], L"--gather")) gather = 1;
        else if (!wcscmp(argv[i], L"--out") && i + 1 < argc) out = argv[++i];
        else if (!wcscmp(argv[i], L"--threads") && i + 1 < argc) threads = _wtoi(argv[++i]);
        else if (!wcscmp(argv[i], L"--n") && i + 1 < argc) force = _wtoi(argv[++i]);
        else if (!wcscmp(argv[i], L"--group") && i + 1 < argc) only = _wtoi(argv[++i]);
        else if (!pst_collect(argv[i], &files, &n, &cap)) fwprintf(stderr, L"no NEF: %ls\n", argv[i]);
    }
    if (!outputs) outputs = PST_OUT_DNG | PST_OUT_JPG;
    static pst_group_t g[1024];
    int ng = pst_scan(files, n, g, 1024, force);
    int nvalid = 0;
    for (int i = 0; i < n; ++i) nvalid += files[i].valid;
    printf("%d NEF, %d pixel-shift frames, %d sets\n", n, nvalid, ng);
    for (int k = 0; k < ng; ++k) {
        const pst_file_t *a = &files[g[k].first], *b = &files[g[k].first + g[k].count - 1];
        printf("set %d: %d frames %s  %S .. %S  (%.1f s, 1/%.0f s ISO %u)\n", k, g[k].count, g[k].ok ? "ok" : "SKIP",
               wcsrchr(a->path, L'\\') + 1, wcsrchr(b->path, L'\\') + 1, b->t - a->t,
               a->exposure > 0 ? 1.0 / a->exposure : 0.0, a->iso);
    }
    if (list) return 0;
    int fails = 0;
    for (int k = 0; k < ng; ++k) {
        if (!g[k].ok || (only >= 0 && k != only)) continue;
        pst_opts_t o;
        memset(&o, 0, sizeof o);
        o.outputs = outputs; o.out_dir = out; o.threads = threads; o.progress = prog; o.ideal4 = ideal4; o.no_csmooth = nosmooth; o.gather = gather;
        char err[128];
        printf("set %d ...\n", k);
        int rc = pst_merge_group(files, &g[k], &o, err, sizeof err);
        fprintf(stderr, "\n");
        if (rc) { printf("  FAILED: %s\n", err); fails++; continue; }
        printf("  %.1f s", o.seconds);
        if (g[k].count >= 16 || !ideal4) {
            printf(", window %08X\n  shifts:", o.window);
            for (int i = 0; i < g[k].count; ++i) printf(" (%+.3f,%+.3f)", o.dx_q16[i] / 65536.0, o.dy_q16[i] / 65536.0);
        }
        printf("\n");
        for (int i = 0; i < o.nwritten; ++i) printf("  -> %S\n", o.written[i]);
    }
    free(files);
    return fails ? 1 : 0;
}
