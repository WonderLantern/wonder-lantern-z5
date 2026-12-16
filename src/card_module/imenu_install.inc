/* Kept in loader-resident text so function pointers are relocated once. */
static void imenu_install(cm_t *c)
{
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (!s) return;
    const u32 *stock = (const u32 *)IMENU_STOCK_EVENTS;
    const volatile u32 *header = (const volatile u32 *)IMENU_LIST_HEADER;
    if (header[4] != IMENU_STOCK_EVENTS || (header[5] & 0xffffu) != IMENU_LIST_ROWS) return;
    for (u32 i = 0; i < IMENU_LIST_ROWS; ++i) {
        const u32 *mapping = (const u32 *)stock[i] - 1;
        if (stock[i] != IMENU_STOCK_ROWS + 240u * i ||
            mapping[5u*4u+1u] != 0x24au || mapping[8u*4u+1u] != 0x263u ||
            mapping[10u*4u+1u] != 0x270u ||
            mapping[5u*4u+2u] != imenu_stock_callbacks[i] ||
            mapping[8u*4u+2u] != imenu_stock_callbacks[i] ||
            mapping[10u*4u+2u] != imenu_stock_callbacks[i]) return;
    }
    u32 *events = (u32 *)z5_alloc((IMENU_ROW_WORDS + 1u) * IMENU_LIST_ROWS * 4u, 0);
    if (!events) return;
    imenu_bind_callbacks(c, events);
    for (u32 i = 0; i < IMENU_LIST_ROWS; ++i) {
        u32 *mapping = events + IMENU_LIST_ROWS + i * IMENU_ROW_WORDS;
        copy_words(mapping, (const u32 *)stock[i] - 1, IMENU_ROW_WORDS);
        const u32 callback = events[i];
        mapping[5u*4u+2u] = callback;
        mapping[8u*4u+2u] = callback;
        mapping[10u*4u+2u] = callback;
        events[i] = (u32)(mapping + 1);
    }
    s->imenu_page = s->imenu_f1_page = s->imenu_flips = 0u;
    s->imenu_cfg_read = s->imenu_cfg_write = 0u;
    for (u32 i = 0; i < 12u; ++i) s->imenu_codes[i] = imenu_defaults[i];
    s->imenu_events = (u32)events;
    copy_str(s->imenu_path, sizeof(s->imenu_path), "A:\\SHUTTER\\Z5IMENU.CFG");
    s->imenu_path[0] = (char)(c->date_stamp_drive & F5_DRIVE_MASK);
}
