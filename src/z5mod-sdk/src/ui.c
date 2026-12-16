/* z5mod - row text and drawing. */
#include "z5/ui.h"
#include "z5/state.h"

/* The draw callback receives the row in ctx->element; the text fields live on
 * the object found at [row + 0x60]. All four fields are written because the
 * previous length otherwise truncates the new text. */
void z5_row_set_text(void *row, void *text, u32 bytes)
{
    u8 *e = *(u8 **)((u8 *)row + 0x60);
    if (!e) return;
    *(u32 *)(e + Z5_ROW_TEXT_PTR1) = (u32)text;
    *(u32 *)(e + Z5_ROW_TEXT_PTR2) = (u32)text;
    *(u32 *)(e + Z5_ROW_TEXT_LEN1) = bytes;
    *(u32 *)(e + Z5_ROW_TEXT_LEN2) = bytes;
}

/* Reserved words of the state block (see Z5_STATE_RESERVED) that remember the
 * text buffer across module loads. */
#define UI_TEXT_PTR   0x04u
#define UI_TEXT_SIZE  0x08u

/* One buffer for the module's lifetime. The row keeps the pointer after the
 * callback returns, so it cannot live in the module image. The module image is
 * loaded afresh on every redraw, so the buffer is remembered in the state block
 * and reused: allocating on every call would use up the block after a few
 * dozen redraws. A larger request than before gets a new buffer. */
char *z5_ui_text(u32 bytes)
{
    u8 *block = (u8 *)z5_state();
    if (!block) return 0;
    u32 *ptr = (u32 *)(block + UI_TEXT_PTR);
    u32 *size = (u32 *)(block + UI_TEXT_SIZE);
    if (*ptr && *size >= bytes) return (char *)*ptr;
    char *text = (char *)z5_state_alloc(bytes);
    if (!text) return 0;
    *ptr = (u32)text;
    *size = bytes;
    return text;
}
