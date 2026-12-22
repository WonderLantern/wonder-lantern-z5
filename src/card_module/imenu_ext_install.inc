/* B103 install (loader-resident: reads the generated pictures once). The image-table copy (B98, LUT_THUMBS) was
 * made with IMENU_PICS more entries after the ten LUT thumbnails; they get our pictures here. */
static void imenu_ext_install(cm_t *c)
{
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (!s || !s->imenu_path[0] || !s->lut_imgtab) return;
    u8 *blob = (u8 *)z5_alloc(sizeof(imenu_pic_blob), 0);
    u32 *lists = (u32 *)z5_alloc(IMENU_EXT_COUNT * IMENU_EXT_VALUES * 20u, 0);
    u32 *f1 = (u32 *)z5_alloc(IMENU_EXT_COUNT * 16u, 0);
    u32 *sdesc = (u32 *)z5_alloc(IMENU_EXT_COUNT * 32u, 0);
    u8 *sstrs = (u8 *)z5_alloc(80u + 17u*20u, 0);
    if (!blob || !lists || !f1 || !sdesc || !sstrs) return;
    for (u32 i = 0; i < sizeof(imenu_pic_blob); ++i) blob[i] = imenu_pic_blob[i];
    {
        u32 *ptrs = (u32 *)sstrs;
        char *ch = (char *)(sstrs + 24u);
        for (u32 i = 0; i < 6u; ++i) {
            ch[2u * i] = (char)('1' + i);
            ch[2u * i + 1u] = 0;
            ptrs[i] = (u32)(ch + 2u * i);
        }
    }
    for (u32 k = 0; k < IMENU_PICS; ++k) {
        u32 *e = (u32 *)s->lut_imgtab + (IMENU_IMG_BASE + k) * 5u;
        e[1] = imenu_pic_index[2u * k + 1u];
        e[4] = (u32)(blob + imenu_pic_index[2u * k]);
    }
    /* f1 entries {code, text, icon, extra}: text and extra copied from the stock entry of item 0x1A (a plain
     * two-value item); the icon is set per language at lookup time. */
    const u32 *stock = (const u32 *)IMENU_F1_TABLE;
    u32 text = 0u, extra = 0u;
    for (u32 i = 0; i < 47u; ++i) if (stock[4u * i] == 0x1Au) { text = stock[4u * i + 1u]; extra = stock[4u * i + 3u]; }
    for (u32 k = 0; k < IMENU_EXT_COUNT; ++k) {
        (void)text; (void)extra;
        f1[4u * k] = IMENU_EXT_FIRST + k; f1[4u * k + 1u] = IMENU_EXT_SLOT0 + k;   /* D13: our text slot */
        f1[4u * k + 2u] = 0u; f1[4u * k + 3u] = 0x25F40000u | (0x2FD4u + k);       /* D13: our list row, no movie row */
    }
    for (u32 k = 0; k < IMENU_EXT_COUNT && IMENU_EXT_CELL0 + k < 12u; ++k)   /* B110: the 5th has no default cell */
        s->imenu_codes[IMENU_EXT_CELL0 + k] = (u16)(IMENU_EXT_FIRST + k);
    __asm__ volatile ("dsb sy" ::: "memory");
    s->imenu_ext_pic = IMENU_IMG_BASE;
    s->imenu_ext_lists = (u32)lists;
    s->imenu_ext_f1 = (u32)f1;
    s->imenu_ext_lent = s->imenu_ext_lut_scanned = s->imenu_ext_quiet = s->imenu_ext_changes = 0u;
    s->imenu_ext_bad0 = s->imenu_ext_bad1 = s->imenu_ext_dirty = 0u;
    s->imenu_strip_cbs[0] = img_addr(c, imenu_grain_cb0);
    s->imenu_strip_cbs[1] = img_addr(c, imenu_grain_cb1);
    s->imenu_strip_cbs[2] = img_addr(c, imenu_grain_cb2);
    s->imenu_strip_cbs[3] = img_addr(c, imenu_grain_cb3);
    s->imenu_strip_cbs[4] = img_addr(c, imenu_grain_cb4);
    s->imenu_strip_cbs[5] = img_addr(c, imenu_grain_dial_step);
    s->imenu_strip_desc = (u32)sdesc;
    for (u32 k = 0; k < IMENU_EXT_COUNT; ++k) { s->imenu_strip_orig_desc[k] = 0u; s->imenu_strip_subpage[k] = 0xFFu; }
    s->imenu_strip_strs = (u32)sstrs;
    s->imenu_strip_ext = IMENU_EXT_COUNT;
    s->imenu_strip_cnt = 0u;
    s->imenu_ext_f1_rows = 0u;
    s->imenu_ext_f1_titled = 0u;
    if (s->imenu_events) {
        const u32 total = IMENU_LIST_ROWS + IMENU_EXT_COUNT;
        const u32 tail_rows = 1u + IMENU_EXT_COUNT;       /* row 36 (last stock row) + our 4 (5) custom rows */
        u32 *f1_rows = (u32 *)z5_alloc(total * 28u, 0);
        u32 *f1_events = (u32 *)z5_alloc((total + tail_rows * IMENU_ROW_WORDS + 1u) * 4u, 0);
        if (f1_rows && f1_events) {
            const u32 *stock_rows = (const u32 *)0x113C1788u;
            const u32 *old_events = (const u32 *)s->imenu_events;
            const u32 *stock_ev = (const u32 *)IMENU_STOCK_EVENTS;
            const u32 row_cbs[IMENU_EXT_COUNT] = {
                img_addr(c, imenu_ext_row_0), img_addr(c, imenu_ext_row_1),
                img_addr(c, imenu_ext_row_2), img_addr(c, imenu_ext_row_3),
#ifdef SOFT_FOCUS
                img_addr(c, imenu_ext_row_4),
#endif
            };
            copy_words(f1_rows, stock_rows, IMENU_LIST_ROWS * 7u);
            copy_words(f1_events, old_events, IMENU_LIST_ROWS - 1u);
            /* B107: re-copy stock row 36 right before row 37 so its EV_END (m[60]) reads 0x406 (STAY),
             * not the zero word past the end of imenu_install's buffer (which jumped to PAGE0 on key release). */
            {
                u32 *m36 = f1_events + total;
                copy_words(m36, (const u32 *)old_events[IMENU_LIST_ROWS - 1u] - 1, IMENU_ROW_WORDS);
                f1_events[IMENU_LIST_ROWS - 1u] = (u32)(m36 + 1);
            }
            for (u32 k = 0; k < IMENU_EXT_COUNT; ++k) {
                u32 *r = f1_rows + (IMENU_LIST_ROWS + k) * 7u;
                copy_words(r, stock_rows, 7u);
                r[0] = IMENU_EXT_SLOT0 + k;
                r[4] = 0x1001u | 0x2000u;                 /* ENTRY_FLAGS | F_UTF16 */
                r[5] = IMENU_IMG_BASE + (CM_JAPANESE ? IMENU_PIC_F1_JP_0 : CM_RUSSIAN ? IMENU_PIC_F1_RU_0 : CM_HANT ? IMENU_PIC_F1_HANT_0 : CM_HANS ? IMENU_PIC_F1_ZH_0 : IMENU_PIC_F1_EN_0) + k;
                r[6] = 0x2FD4u + k;
                u32 *m = f1_events + total + (1u + k) * IMENU_ROW_WORDS;
                copy_words(m, (const u32 *)stock_ev[0] - 1, IMENU_ROW_WORDS);
                m[5u * 4u + 2u] = row_cbs[k];
                m[8u * 4u + 2u] = row_cbs[k];
                m[10u * 4u + 2u] = row_cbs[k];
                f1_events[IMENU_LIST_ROWS + k] = (u32)(m + 1);
            }
            f1_events[total + tail_rows * IMENU_ROW_WORDS] = 0x00000406u; /* STAY for row 40's EV_END */
            s->imenu_events = (u32)f1_events;
            s->imenu_ext_f1_rows = (u32)f1_rows;
        }
    }
}
