/* z5mod - state that outlives one module load.
 *
 * The loader frees the module image as soon as z5_main returns, and the menu
 * calls z5_main again on the next redraw with a freshly loaded image. So:
 *
 *   - a static in the module image is dead after the call  -> dangling pointer
 *   - alloc() on every redraw is never freed               -> leak per frame
 *
 * Both are easy to write by accident, so the SDK offers one place for state
 * that has to survive: a block taken from the heap once, remembered in the SDK
 * anchor below, and handed out by a bump allocator.
 */
#ifndef Z5_STATE_H
#define Z5_STATE_H

#include "z5.h"

/* The SDK anchor: eight words that survive module reloads until the camera
 * powers down (standby wake is a power-up too).
 *
 * They lie in the 32-byte gap between the initialised data (copied to
 * 0xC1800000..0xC18F8120 at boot) and the zero-initialised data (from
 * 0xC18F8140), as given by the scatter-load table at 0x10034000. No firmware
 * code references the gap, and it was seen unchanged on a camera through
 * shooting, playback, Bluetooth and a SnapBridge transfer. It is neither
 * copied nor zeroed at boot, so it starts with whatever the RAM held: every
 * word is garbage until z5_state() validates or resets the anchor.
 *
 * The previous slot, 0xC1811738, is field +0x30 of a firmware notification
 * object that Bluetooth code writes; it is no longer used. */
#define Z5_ANCHOR        0xC18F8120u
#define Z5_ANCHOR_WORDS  8u
#define Z5_STATE_SLOT    (Z5_ANCHOR + 0x00u)   /* state block pointer P      */
#define Z5_STATE_CHECK   (Z5_ANCHOR + 0x04u)   /* ~P: P is valid only if set */
#define Z5_ANCHOR_AUDIO  (Z5_ANCHOR + 0x08u)   /* audio state (hook image)   */
#define Z5_ANCHOR_BGLOG  (Z5_ANCHOR + 0x0Cu)   /* bglog magic, control block */
#define Z5_ANCHOR_LOG    (Z5_ANCHOR + 0x14u)   /* log ring ptr, index, count */

/* True when the anchor holds a state pointer with its check word, i.e. a
 * z5_state() of this power-up created it. Until then every other anchor
 * word is garbage and must not be dereferenced. */
static inline int z5_anchor_valid(void)
{
    u32 p = *(volatile u32 *)Z5_STATE_SLOT;
    return p >= 0xC1800000u && p < 0xC8700000u && *(volatile u32 *)Z5_STATE_CHECK == ~p;
}

/* The first 32 bytes are reserved for the SDK: +0x00 the bump offset, +0x04 and
 * +0x08 the z5_ui_text() buffer and its size, +0x0C and +0x10 the
 * z5_state_user() block and its size; the rest is free for the SDK.
 * User data starts after them. */
#define Z5_STATE_RESERVED 0x20u

/* Total size of the block. Nothing is ever freed, so keep it modest. */
#define Z5_STATE_SIZE  0x1010u /* D6 appends 16 bytes to the user object */

/* Return the persistent block, allocating and zeroing it on first use.
 * Returns 0 when the heap is exhausted. */
void *z5_state(void);

/* Bump-allocate inside that block. The result is zeroed, 8-byte aligned and
 * stays valid for the rest of the camera session. Returns 0 when full.
 * Every call takes new space: z5_main runs again on every redraw, so calling
 * this from z5_main without remembering the result uses the block up. */
void *z5_state_alloc(u32 bytes);

/* The module's own persistent structure: allocated and zeroed by the first
 * call of a power-up, the same pointer on every later call. Put everything a
 * module must remember across redraws in one struct and fetch it with this.
 * A larger size than before gets a new, zeroed block. Returns 0 when full. */
void *z5_state_user(u32 bytes);

#endif /* Z5_STATE_H */
