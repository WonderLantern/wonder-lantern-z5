/* Z5 pixel-shift PC merge tool: shared declarations (core <-> GUI / CLI).
 * The merge math is the camera's own code (../hires/pxs_hires_core.inc, ../jpeg/pxs_jpeg.inc); this tool only
 * adds file I/O, threads, EXIF copying, a 16-bit TIFF writer and the grouping of NEFs into pixel-shift sets. */
#ifndef PSTOOL_H
#define PSTOOL_H
#include <wchar.h>
#include <stdint.h>

#define PST_VERSION_A "1.0"
#define PST_MAX_FRAMES 24

enum { PST_OUT_DNG = 1, PST_OUT_JPG = 2, PST_OUT_TIF = 4 };

typedef struct {
    wchar_t path[520];
    int valid;                   /* 1 = 6040 x 4032 uncompressed 14-bit NEF (a pixel-shift frame) */
    double t;                    /* DateTimeOriginal + SubSecTimeOriginal, seconds */
    double exposure;             /* s */
    uint32_t iso;
    double fnum, focal;
    uint32_t num;                /* DSC_nnnn number (0 if the name has none) */
} pst_file_t;

typedef struct {
    int first, count;            /* index range into the sorted file array */
    int ok;                      /* count is 4, 8, 16 or 24 */
    int done;                    /* 0 pending, 1 done, -1 failed, 2 skipped */
    char err[128];
} pst_group_t;

/* Progress: group index, percent 0..100, phase text (ASCII key: "read", "measure", "merge", "write") */
typedef void (*pst_progress_fn)(void *ctx, int group, int pct);

typedef struct {
    int outputs;                 /* PST_OUT_* bits */
    const wchar_t *out_dir;      /* 0 / empty = next to the first NEF */
    int threads;                 /* 0 = all logical CPUs */
    int no_csmooth;              /* 1 = no colour smoothing (X47 output, for checks) */
    int gather;                  /* X51: 1 = per-cell gather instead of splat (same result) */
    int ideal4;                  /* 4 / 8 shots: 1 = ideal 1-px square (camera X44), 0 = measured shifts */
    volatile long *cancel;
    pst_progress_fn progress;
    void *ctx;
    wchar_t written[3][520];     /* files written for the last group */
    int nwritten;
    double seconds;              /* time of the last group */
    int32_t dx_q16[PST_MAX_FRAMES], dy_q16[PST_MAX_FRAMES];   /* measured shifts (16 / 24 shots) */
    uint32_t window;             /* hr_win word as in the camera record */
} pst_opts_t;

/* Read the header of every file (fills valid/t/exposure/...), sort by time and split into groups.
 * Returns the number of groups written to groups (max maxg). force_n = 0 auto, else 4 / 8 / 16 / 24. */
int pst_scan(pst_file_t *files, int nfiles, pst_group_t *groups, int maxg, int force_n);

/* Merge one group. Returns 0 or an error code; err gets a short English reason. */
int pst_merge_group(const pst_file_t *files, const pst_group_t *g, pst_opts_t *o, char *err, int errlen);

/* Adds the NEFs of a file or folder (subfolders 3 deep) to *arr (realloc). Returns how many were added. */
int pst_collect(const wchar_t *path, pst_file_t **arr, int *n, int *cap);

#endif
