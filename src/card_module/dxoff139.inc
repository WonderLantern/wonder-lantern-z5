/* C139: the 4K 24/25p "DX" extension (C24-C138, recording and live view) is gone from the module.
 *
 * The C125 firmware (C50 / S77 / C121 as well) still asks the module at its 4K size lookups, kinds 60-70 (71 in the
 * C138 firmware). They must return at once: r[] untouched = the stock answer (69 / 70: r[3] stays 0, stock settings).
 * Without this they would fall through to vui_hook, the overlay drawing path. camera_verified: false. */
#define DXOFF_FIRST 60u
#define DXOFF_LAST  71u

/* DIAG record save stays off, as in C114-C138 (was in dx4k.inc). */
IMG_FN static u32 c69_card_ok(cm_t *c) { (void)c; return 0u; }
