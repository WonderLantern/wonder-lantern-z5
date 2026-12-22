#ifdef IMENU_EXT
#define IMENU_EXTRA_PICS IMENU_PICS
#else
#define IMENU_EXTRA_PICS 0u
#endif
typedef struct { u32 slot, id, callback; } b51_row;

static u32 og32_fw(void);
static void b51_set_back(u32 hdr, u32 back)
{
    if (!hdr) return;
    const u32 *h = (const u32 *)hdr;
    for (u32 i = 0; i < (h[5] & 0xFFFFu); ++i) {
        u32 *map = (u32 *)((const u32 *)h[4])[i];
        for (; map[0] != EV_END; map += 4u) {
            if (map[3] != BACK) continue;
            map[1] = back;
            map[2] = 0u;
            map[3] = STAY;
        }
    }
}

static u32 b51_build_page(cm_t *c, u32 *title, u32 first_map, const b51_row *entries,
                          u32 count, u32 back)
{
    const u32 *th = (const u32 *)TEMPLATE_HDR;
    const u32 *layout = (const u32 *)LAYOUTS_2ROW;
    if (count != 2u) {
        layout = 0;
        for (u32 i = 0; i < 8u; ++i) {
            const u32 *candidate = (const u32 *)(th[1] + i * 0x10u);
            if (candidate[0] == count) { layout = candidate; if (count != 6u) break; }
        }
    }
    if (!layout || layout[0] != count) return 0u;
    u32 *rows = z5_alloc(count * ROW_SIZE, 0);
    u32 *maps = z5_alloc(count * sizeof(u32), 0);
    u32 *h = z5_alloc(7u * sizeof(u32), 0);
    if (!rows || !maps || !h) return 0u;
    for (u32 i = 0; i < count; ++i) {
        u32 *r = rows + i * ROW_WORDS;
        copy_words(r, (const u32 *)SETUP_ROWS + (STOCK_ROWS - 1u) * ROW_WORDS, ROW_WORDS);
        r[0] = entries[i].slot;
        r[4] = ENTRY_FLAGS | ((c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII);
        r[6] = entries[i].id;
        maps[i] = build_map(first_map, entries[i].callback, STAY);
        if (!maps[i]) return 0u;
    }
    h[0] = th[0]; h[1] = (u32)layout; h[2] = (u32)title; h[3] = (u32)rows;
    h[4] = (u32)maps; h[5] = (count << 16) | count; h[6] = th[6];
    if (back) b51_set_back((u32)h, back);
    return (u32)h;
}

#ifdef LUT3D
/* A scrolling page: `count` rows shown `visible` at a time (the stock SETUP list is 8 of 41: 0x00080029). */
static u32 b51_build_scroll(cm_t *c, u32 *title, u32 first_map, const b51_row *entries, u32 count, u32 visible,
                            u32 back)
{
    const u32 *th = (const u32 *)TEMPLATE_HDR;
    const u32 *layout = 0;
    for (u32 i = 0; i < 8u; ++i) {
        const u32 *candidate = (const u32 *)(th[1] + i * 0x10u);
        if (candidate[0] == visible) { layout = candidate; break; }
    }
    if (!layout) return 0u;
    u32 *rows = z5_alloc(count * ROW_SIZE, 0);
    u32 *maps = z5_alloc(count * sizeof(u32), 0);
    u32 *h = z5_alloc(7u * sizeof(u32), 0);
    if (!rows || !maps || !h) return 0u;
    for (u32 i = 0; i < count; ++i) {
        u32 *r = rows + i * ROW_WORDS;
        copy_words(r, (const u32 *)SETUP_ROWS + (STOCK_ROWS - 1u) * ROW_WORDS, ROW_WORDS);
        r[0] = entries[i].slot;
        r[4] = ENTRY_FLAGS | ((c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII);
        r[6] = entries[i].id;
        maps[i] = build_map(first_map, entries[i].callback, STAY);
        if (!maps[i]) return 0u;
    }
    h[0] = th[0]; h[1] = (u32)layout; h[2] = (u32)title; h[3] = (u32)rows;
    h[4] = (u32)maps; h[5] = (visible << 16) | count; h[6] = th[6];
    b51_set_back((u32)h, back);
    return (u32)h;
}
#endif
static u32 install_b51_menu(cm_t *c, u32 *title, u32 first_map)
{
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (!s || !c->vui_hdr || !c->touch_hdr || !c->zebra_hdr ||
        !c->focal_hdr || !c->bat_hdr || !c->dg_buf || !A44_LOG(c)[8])
        return 0u;
    /* Copy literals at install time. Static pointer tables contain link-time
     * offsets in this position-independent module and are unavailable at runtime. */
#define B51_TEXT(i, hz, en) \
    copy_u16(s->b51_hz[i], 12u, (const u16 *)hz); copy_str(s->b51_en[i], 24u, en)
    B51_TEXT(B51_PORTRAIT, u"竖拍功能", "Portrait features");
    B51_TEXT(B51_DISPLAY, u"显示功能", "Display features");
#ifdef IMAGE_FX_MENU
    B51_TEXT(B51_FILM, u"图像效果", "Image effects");
#else
    B51_TEXT(B51_FILM, u"胶片功能", "Film features");
#endif
    B51_TEXT(B51_DATE, u"胶片日期", "Film date stamp");
    B51_TEXT(B51_ENABLE, u"日期水印", "Date stamp");
    B51_TEXT(B51_FMT_ROW, u"格式", "Format");
    B51_TEXT(B51_CLR_ROW, u"颜色", "Color");
    B51_TEXT(B51_GLOW, u"光晕", "Glow");
    B51_TEXT(B51_FIRST_FORMAT, u"年 月 日", "Year Month Day");
    B51_TEXT(B51_FIRST_FORMAT + 1, u"年 月 日 时:分", "Year Month Day Time");
    B51_TEXT(B51_FIRST_FORMAT + 2, u"月 日 年", "Month Day Year");
    B51_TEXT(B51_FIRST_FORMAT + 3, u"日 月 年", "Day Month Year");
    B51_TEXT(B51_FIRST_FORMAT + 4, u"日 时:分", "Day Time");
    B51_TEXT(B51_FIRST_COLOR, u"橙色", "Orange");
    B51_TEXT(B51_FIRST_COLOR + 1, u"红色", "Red");
    B51_TEXT(B51_FIRST_COLOR + 2, u"黄色", "Yellow");
    B51_TEXT(B51_FIRST_COLOR + 3, u"白色", "White");
#ifdef B82_HOLD
    B51_TEXT(B82_HOLD_KEY, u"连拍保帧", "Burst hold frame");
#endif
#ifdef SKIN_F5
    B51_TEXT(F5_KEY, u"磨皮", "Skin smoothing");
    B51_TEXT(F5_KEY + 1u, u"弱", "Low");
    B51_TEXT(F5_KEY + 2u, u"中", "Mid");
    B51_TEXT(F5_KEY + 3u, u"强", "High");
#endif
#undef B51_TEXT
    copy_str(s->b51_stamp_path, sizeof(s->b51_stamp_path), "A:\\SHUTTER\\Z5STAMP.CFG");
#if defined(B82_HOLD) && defined(SKIN_F5)
    s->b51_stamp_path[0] = (char)(c->date_stamp_drive & F5_DRIVE_MASK);
    copy_str(s->b82_hold_path, sizeof(s->b82_hold_path), "A:\\SHUTTER\\Z5HOLD.CFG");
    s->b82_hold_path[0] = (char)(c->date_stamp_drive & F5_DRIVE_MASK);
    copy_str(s->j3_path, sizeof(s->j3_path), "A:\\SHUTTER\\Z5DIST.CFG");
    s->j3_path[0]=s->b82_hold_path[0];
    s->j3_on=b82_read_hold(s->j3_path)!=1u;
    copy_u16(s->j3_text[0][0],28u,(const u16 *)u"Focus distance: Off");
    copy_u16(s->j3_text[0][1],28u,(const u16 *)u"Focus distance: On");
    copy_u16(s->j3_text[1][0],28u,(const u16 *)u"对焦距离：关");
    copy_u16(s->j3_text[1][1],28u,(const u16 *)u"对焦距离：开");
    copy_u16(s->j3_text[2][0],28u,(const u16 *)u"對焦距離：關");
    copy_u16(s->j3_text[2][1],28u,(const u16 *)u"對焦距離：開");
    copy_u16(s->j3_text[3][0],28u,(const u16 *)u"ピントキョリ: オフ");
    copy_u16(s->j3_text[3][1],28u,(const u16 *)u"ピントキョリ: オン");
    copy_u16(s->j3_text[4][0],28u,(const u16 *)u"Дист. фокуса: Выкл.");
    copy_u16(s->j3_text[4][1],28u,(const u16 *)u"Дист. фокуса: Вкл.");
    copy_str(s->f5_skin_path, sizeof(s->f5_skin_path), "A:\\SHUTTER\\Z5SKIN.CFG");
    s->f5_skin_path[0] = (char)(c->date_stamp_drive & F5_DRIVE_MASK);
#ifdef IMAGE_FX_MENU
#ifdef LUT3D
    copy_str(s->lut_cfg_path, sizeof(s->lut_cfg_path), "A:\\SHUTTER\\Z5LUT.CFG");
    s->lut_cfg_path[0] = (char)(c->date_stamp_drive & F5_DRIVE_MASK);
    {
        u32 v = lut_cfg_read(s->lut_cfg_path);
        s->lut_mode = v ? (v & 31u) : 0u;
        s->lut_str = v ? ((v >> 5) & 3u) : 0u;
        if (s->lut_mode > LUT_SLOTS) s->lut_mode = 0u;
        s->lut_names = (u32)z5_alloc(LUT_SLOTS * LUT_NAME_SLOT+32u+sizeof(l64_job), 0);
        if (s->lut_names) {
            l64_job *job=L64_JOB(s);
            zero_words((u32 *)job,sizeof(*job)/4u);
            u8 *obj=z5_alloc(0x100u,0), *args=z5_alloc(32u,0);
            const u32 *tmpl=Z5_TASK_REG_LOOKUP(0x40u);
            if (obj && args && tmpl) {
                zero_words((u32 *)obj,64u);
                zero_words((u32 *)args,8u);
                copy_words((u32 *)args,tmpl,7u);
                args[0]=2u;
                ((u32 *)args)[1]=0x32u;
                ((u32 *)args)[2]=0x2000u;
                ((u32 *)args)[4]=0x3654554cu;
                ((u32 *)args)[5]=0x34u;
                *(u32 *)(obj+Z5_TCB_MSGSIZE)=0x1ffu;
                if (!Z5_TASK_CREATE(obj,img_addr(c,l64_worker)|1u,args) && !Z5_TASK_START(obj))
                    job->installed=1u;
            }
        }
        s->lut_named = s->lut_missing = 0u;
#ifdef LUT_THUMBS
        /* B98 thumbnails: copy the stock image table (only if the RAM pointer still holds it and its last entry is
         * where C1.50 has it) with ten more entries, then move the pointer to the copy. */
        s->lut_imgtab = s->lut_thumb_mem = s->lut_thumbs = 0u;
        {
            volatile u32 *g = (volatile u32 *)(LUT_IMG_GLOBAL + 0x28u);
            const u32 *st = (const u32 *)LUT_IMG_STOCK;
            u32 last = st[(LUT_IMG_COUNT - 1u) * 5u + 4u], next = st[LUT_IMG_COUNT * 5u + 4u];
            if (*g == LUT_IMG_STOCK && st[(LUT_IMG_COUNT - 1u) * 5u] == 0x100u && last >= 0x10020000u &&
                last < 0x12200000u && *(const u32 *)last == 0x474E5089u && !(next >= 0x10020000u && next < 0x12200000u)) {
                u32 *t = (u32 *)FW(alloc_fn, FW_ALLOC)(0x1706u * 20u, 0);
                u32 th = (u32)FW(alloc_fn, FW_ALLOC)(LUT_SLOTS * LUT_THUMB_MAX, 0);
                if (t && th) {
                    for (u32 i = 0; i < LUT_IMG_COUNT * 5u; ++i) t[i] = st[i];
                    for (u32 i = 0; i < 0x1706u - LUT_IMG_COUNT; ++i) {
                        u32 *e = t + (LUT_IMG_COUNT + i) * 5u;
                        e[0] = st[0]; e[1] = 0u; e[2] = 0u; e[3] = 0u; e[4] = 0u;
                    }
                    __asm__ volatile ("dsb sy" ::: "memory");
                    s->lut_imgtab = (u32)t; s->lut_thumb_mem = th;
                    *g = (u32)t;
                }
            }
        }
#endif
#ifdef LV_MIST
        lut_lv_alloc(s);
#endif
        if (s->lut_mode && !lut_load(c,s)) s->lut_mode=0u;
#ifdef SOFT_FOCUS
        copy_str(s->soft_cfg_path, sizeof(s->soft_cfg_path), "A:\\SHUTTER\\Z5SOFT.CFG");
        s->soft_cfg_path[0] = (char)(c->date_stamp_drive & F5_DRIVE_MASK);
        {
            u32 v = soft_cfg_read(s->soft_cfg_path);
            soft_apply_cfg(s, v);
            s->soft_mem = s->soft_error = 0u; s->soft_pick = 1u;
            soft_ensure(s);
        }
#endif
    }
#endif
    copy_str(s->gfx_path, sizeof(s->gfx_path), "A:\\SHUTTER\\Z5GRAIN.CFG");
    s->gfx_path[0] = (char)(c->date_stamp_drive & F5_DRIVE_MASK);
    {
        u8 v[5];
        u32 mode = A44_LOG(c)[A44_MODE], lvl = a44_strength(A44_LOG(c)[A44_LEVEL]), nef = A44_LOG(c)[A47_LIGHTROOM] ? 1u : 0u;
        if (gfx_read(s->gfx_path, v)) {
            s->gfx_last = v[0]; s->gfx_lvl[1] = v[1]; s->gfx_nef[1] = v[2]; s->gfx_lvl[2] = v[3]; s->gfx_nef[2] = v[4];
        } else {
            s->gfx_last = (u8)(mode == 2u ? 2u : 1u);
            s->gfx_lvl[1] = s->gfx_lvl[2] = (u8)lvl; s->gfx_nef[1] = s->gfx_nef[2] = (u8)nef;
        }
        if (mode == 1u || mode == 2u) {   /* MENU.DAT holds the active style's values: they win */
            s->gfx_last = (u8)mode; s->gfx_lvl[mode] = (u8)lvl; s->gfx_nef[mode] = (u8)nef;
        }
    }
#endif
#elif defined(B82_HOLD)
    s->b51_stamp_path[0] = (char)(c->date_stamp_drive & 0x7Fu);
    copy_str(s->b82_hold_path, sizeof(s->b82_hold_path), "A:\\SHUTTER\\Z5HOLD.CFG");
    s->b82_hold_path[0] = (char)(c->date_stamp_drive & 0x7Fu);
#else
    s->b51_stamp_path[0] = (char)c->date_stamp_drive;
#endif

#define B51_ROW(slot, id, fn) {slot, id, img_addr(c, fn)}
#define B51_NEW(key, fn) B51_ROW(B51_FIRST_SLOT + (key), B51_FIRST_ID + (key), fn)
#define B51_CHOICE(i, id, fn) B51_ROW(B51_CHOICE_SLOT + (i), B51_FIRST_ID + (id), fn)
    const b51_row portrait[] = {
        B51_ROW(SLOT_V_ENTRY, ID_V_ENTRY, vui_entry_ok), B51_ROW(SLOT_T_ENTRY, ID_T_ENTRY, touch_entry_ok)
    };
    const b51_row display[] = {
        B51_ROW(SLOT_Z_ENTRY, ID_Z_ENTRY, zebra_entry_ok), B51_ROW(SLOT_F_ENTRY, ID_F_ENTRY, focal_entry_ok),
        B51_ROW(SLOT_B_ENTRY, ID_B_ENTRY, bat_entry_ok)
#ifdef B82_HOLD
        , B51_ROW(B82_HOLD_SLOT, B51_FIRST_ID + B82_HOLD_KEY, b82_hold_toggle)
        , B51_ROW(B51_CHOICE_SLOT + 2u, 0x2F7Du, j3_toggle)
        , B51_ROW(298u,0x2F7Eu,j13_cb11)
#endif
    };
    const b51_row film[] = {
#ifdef IMAGE_FX_MENU
        B51_ROW(A44_ENTRY_SLOT, A44_ENTRY_ID, gfx_open_a), B51_NEW(B51_DATE, b51_date)
#ifdef LUT3D
        , B51_ROW(B51_CHOICE_SLOT + 1u, 0x2FB9u, lut_open), B51_ROW(B51_CHOICE_SLOT + 2u, 0x2FBAu, lut_str_cycle)
#endif
#else
        B51_ROW(A44_ENTRY_SLOT, A44_ENTRY_ID, a44_entry), B51_NEW(B51_DATE, b51_date)
#endif
#ifdef SKIN_F5
        , B51_ROW(F5_SLOT, B51_FIRST_ID + F5_KEY, f5_skin_cycle)
#endif
#ifdef SOFT_FOCUS
        , B51_ROW(SOFT_SLOT, SOFT_ROW_ID, soft_open_a)
#endif
    };
    const b51_row date[] = {
        B51_NEW(B51_ENABLE, b51_toggle), B51_NEW(B51_FMT_ROW, b51_format),
        B51_NEW(B51_CLR_ROW, b51_color), B51_NEW(B51_GLOW, b51_glow)
    };
    const b51_row formats[] = {
        B51_CHOICE(0u, 8u, b51_format1), B51_CHOICE(1u, 9u, b51_format2),
        B51_CHOICE(2u, 10u, b51_format3), B51_CHOICE(3u, 11u, b51_format4),
        B51_CHOICE(4u, 12u, b51_format5)
    };
    const b51_row colors[] = {
        B51_CHOICE(0u, 13u, b51_color0), B51_CHOICE(1u, 14u, b51_color1),
        B51_CHOICE(2u, 15u, b51_color2), B51_CHOICE(3u, 16u, b51_color3)
    };
    const b51_row root[] = {
        B51_ROW(SLOT_SOUND, ID_SOUND, sound_entry_ok), B51_NEW(B51_PORTRAIT, b51_portrait),
        B51_NEW(B51_DISPLAY, b51_display), B51_NEW(B51_FILM, b51_film),
        B51_ROW(253u, 0x2FD0u, custom_entry_ok)
    };
#ifdef SOFT_FOCUS
    const b51_row soft_p0[] = {
        B51_ROW(272u, 0x2FE0u, soft_off), B51_ROW(273u, 0x2FE1u, soft_white),
        B51_ROW(274u, 0x2FE6u, soft_black)
    };
    const b51_row soft_p1[] = {
        B51_ROW(272u, 0x2FD2u, soft_lv0), B51_ROW(273u, 0x2FD3u, soft_lv1),
        B51_ROW(274u, 0x2FFAu, soft_lv2)
    };
#endif
#ifdef LUT3D
    const b51_row lut_rows[] = {
        B51_ROW(272u, 0x2FBBu, lut_pick0), B51_ROW(273u, 0x2FBCu, lut_pick1), B51_ROW(274u, 0x2FBDu, lut_pick2),
        B51_ROW(275u, 0x2FBEu, lut_pick3), B51_ROW(276u, 0x2FBFu, lut_pick4), B51_ROW(277u, 0x2FC2u, lut_pick5),
        B51_ROW(278u, 0x2FC3u, lut_pick6), B51_ROW(279u, 0x2FC4u, lut_pick7), B51_ROW(280u, 0x2FC5u, lut_pick8),
        B51_ROW(281u, 0x2FC6u, lut_pick9), B51_ROW(282u, 0x2FE4u, lut_pick10),
        B51_ROW(283u, 0x2F93u, lut_pick11),
        B51_ROW(284u, 0x2F94u, lut_pick12),
        B51_ROW(285u, 0x2F95u, lut_pick13),
        B51_ROW(286u, 0x2F96u, lut_pick14),
        B51_ROW(287u, 0x2F97u, lut_pick15),
        B51_ROW(288u, 0x2F98u, lut_pick16)
    };
#endif
#ifdef IMAGE_FX_MENU
    const b51_row gfx_a[] = { B51_ROW(272u, 0x2FB3u, gfx_off), B51_ROW(273u, 0x2FB4u, gfx_on) };
    const b51_row gfx_b[] = { B51_ROW(274u, 0x2FB5u, gfx_fuji), B51_ROW(GFX_HP5_SLOT, 0x2FB6u, gfx_hp5) };
    const b51_row gfx_c[] = { B51_ROW(A44_LEVEL_SLOT, 0x2FB7u, gfx_level), B51_ROW(A47_SWITCH_SLOT, 0x2FB8u, gfx_nef) };
#endif
#undef B51_CHOICE
    s->j13=z5_alloc(sizeof(j13_state),0);
    if(!s->j13)return 0u;
    j13_state *j=s->j13;
    zero_words((u32 *)j,sizeof(*j)/4u);
    copy_u16(j->text[0][0],25u,(const u16 *)u"Lens calibration");
    copy_u16(j->text[1][0],25u,(const u16 *)u"镜头标定");
    copy_u16(j->text[2][0],25u,(const u16 *)u"レンズホセイ");
    copy_u16(j->text[3][0],25u,(const u16 *)u"Калибровка");
    copy_u16(j->hant[0],25u,(const u16 *)u"鏡頭標定");
    copy_u16(j->text[0][2],25u,(const u16 *)u"No lens name");
    copy_u16(j->text[1][2],25u,(const u16 *)u"读不到镜头名称");
    copy_u16(j->text[2][2],25u,(const u16 *)u"レンズメイナシ");
    copy_u16(j->text[3][2],25u,(const u16 *)u"Нет имени линзы");
    copy_u16(j->hant[2],25u,(const u16 *)u"讀不到鏡頭名稱");
    copy_u16(j->text[0][3],25u,(const u16 *)u"Now  ");
    copy_u16(j->text[1][3],25u,(const u16 *)u"当前  ");
    copy_u16(j->text[2][3],25u,(const u16 *)u"ゲンザイ  ");
    copy_u16(j->text[3][3],25u,(const u16 *)u"Сейчас  ");
    copy_u16(j->hant[3],25u,(const u16 *)u"目前  ");
    copy_u16(j->text[0][4],25u,(const u16 *)u"  calibrated");
    copy_u16(j->text[1][4],25u,(const u16 *)u"  已标定");
    copy_u16(j->text[2][4],25u,(const u16 *)u"  トウロクズミ");
    copy_u16(j->text[3][4],25u,(const u16 *)u"  есть");
    copy_u16(j->hant[4],25u,(const u16 *)u"  已標定");
    copy_u16(j->text[0][5],25u,(const u16 *)u"  estimated");
    copy_u16(j->text[1][5],25u,(const u16 *)u"  可推算");
    copy_u16(j->text[2][5],25u,(const u16 *)u"  スイテイ");
    copy_u16(j->text[3][5],25u,(const u16 *)u"  расчёт");
    copy_u16(j->hant[5],25u,(const u16 *)u"  可計算");
    copy_u16(j->text[0][6],25u,(const u16 *)u"  not calibrated");
    copy_u16(j->text[1][6],25u,(const u16 *)u"  未标定");
    copy_u16(j->text[2][6],25u,(const u16 *)u"  ミトウロク");
    copy_u16(j->text[3][6],25u,(const u16 *)u"  нет");
    copy_u16(j->hant[6],25u,(const u16 *)u"  未標定");
    copy_u16(j->text[0][7],25u,(const u16 *)u"Start calibration");
    copy_u16(j->text[1][7],25u,(const u16 *)u"开始标定");
    copy_u16(j->text[2][7],25u,(const u16 *)u"トウロクカイシ");
    copy_u16(j->text[3][7],25u,(const u16 *)u"Начать");
    copy_u16(j->hant[7],25u,(const u16 *)u"開始標定");
    copy_u16(j->text[0][8],25u,(const u16 *)u"Calibrate again");
    copy_u16(j->text[1][8],25u,(const u16 *)u"重新标定");
    copy_u16(j->text[2][8],25u,(const u16 *)u"サイトウロク");
    copy_u16(j->text[3][8],25u,(const u16 *)u"Повторить");
    copy_u16(j->hant[8],25u,(const u16 *)u"重新標定");
    copy_u16(j->text[0][9],25u,(const u16 *)u"Use calibration  On");
    copy_u16(j->text[1][9],25u,(const u16 *)u"使用标定  开");
    copy_u16(j->text[2][9],25u,(const u16 *)u"ホセイ: オン");
    copy_u16(j->text[3][9],25u,(const u16 *)u"Калибровка: Вкл.");
    copy_u16(j->hant[9],25u,(const u16 *)u"使用標定  開");
    copy_u16(j->text[0][10],25u,(const u16 *)u"Use calibration  Off");
    copy_u16(j->text[1][10],25u,(const u16 *)u"使用标定  关");
    copy_u16(j->text[2][10],25u,(const u16 *)u"ホセイ: オフ");
    copy_u16(j->text[3][10],25u,(const u16 *)u"Калибровка: Выкл.");
    copy_u16(j->hant[10],25u,(const u16 *)u"使用標定  關");
    copy_u16(j->text[0][11],25u,(const u16 *)u"Focal lengths  ");
    copy_u16(j->text[1][11],25u,(const u16 *)u"已标定焦段  ");
    copy_u16(j->text[2][11],25u,(const u16 *)u"トウロクショウテン  ");
    copy_u16(j->text[3][11],25u,(const u16 *)u"Фокусные  ");
    copy_u16(j->hant[11],25u,(const u16 *)u"已標定焦段  ");
    copy_u16(j->text[0][12],25u,(const u16 *)u"Saved lenses  ");
    copy_u16(j->text[1][12],25u,(const u16 *)u"已保存镜头  ");
    copy_u16(j->text[2][12],25u,(const u16 *)u"トウロクレンズ  ");
    copy_u16(j->text[3][12],25u,(const u16 *)u"Объективы  ");
    copy_u16(j->hant[12],25u,(const u16 *)u"已儲存鏡頭  ");
    copy_u16(j->text[0][13],25u,(const u16 *)u"Cancel");
    copy_u16(j->text[1][13],25u,(const u16 *)u"取消");
    copy_u16(j->text[2][13],25u,(const u16 *)u"キャンセル");
    copy_u16(j->text[3][13],25u,(const u16 *)u"Отмена");
    copy_u16(j->hant[13],25u,(const u16 *)u"取消");
    copy_u16(j->text[0][14],25u,(const u16 *)u"Confirm delete");
    copy_u16(j->text[1][14],25u,(const u16 *)u"确认删除");
    copy_u16(j->text[2][14],25u,(const u16 *)u"サクジョスル");
    copy_u16(j->text[3][14],25u,(const u16 *)u"Удалить");
    copy_u16(j->hant[14],25u,(const u16 *)u"確認刪除");
    copy_u16(j->text[0][15],25u,(const u16 *)u"Use for this lens");
    copy_u16(j->text[1][15],25u,(const u16 *)u"用于当前镜头");
    copy_u16(j->text[2][15],25u,(const u16 *)u"コノレンズニツカウ");
    copy_u16(j->text[3][15],25u,(const u16 *)u"Для этой линзы");
    copy_u16(j->hant[15],25u,(const u16 *)u"用於目前鏡頭");
    copy_u16(j->text[0][16],25u,(const u16 *)u"Delete this lens");
    copy_u16(j->text[1][16],25u,(const u16 *)u"删除这支镜头的标定");
    copy_u16(j->text[2][16],25u,(const u16 *)u"レンズヲサクジョ");
    copy_u16(j->text[3][16],25u,(const u16 *)u"Удалить линзу");
    copy_u16(j->hant[16],25u,(const u16 *)u"刪除此鏡頭標定");
    copy_u16(j->text[0][17],25u,(const u16 *)u"Finish and save  ");
    copy_u16(j->text[1][17],25u,(const u16 *)u"完成并保存  已记录 ");
    copy_u16(j->text[2][17],25u,(const u16 *)u"ホゾンシテオワル  ");
    copy_u16(j->text[3][17],25u,(const u16 *)u"Сохранить  ");
    copy_u16(j->hant[17],25u,(const u16 *)u"完成並儲存  已記錄 ");
    copy_u16(j->text[0][18],25u,(const u16 *)u"Keep turning");
    copy_u16(j->text[1][18],25u,(const u16 *)u"继续转环");
    copy_u16(j->text[2][18],25u,(const u16 *)u"ツヅケル");
    copy_u16(j->text[3][18],25u,(const u16 *)u"Продолжить");
    copy_u16(j->hant[18],25u,(const u16 *)u"繼續轉環");
    copy_u16(j->text[0][19],25u,(const u16 *)u"Discard");
    copy_u16(j->text[1][19],25u,(const u16 *)u"放弃本次");
    copy_u16(j->text[2][19],25u,(const u16 *)u"ハキ");
    copy_u16(j->text[3][19],25u,(const u16 *)u"Отменить");
    copy_u16(j->hant[19],25u,(const u16 *)u"放棄本次");
    copy_u16(j->text[0][20],25u,(const u16 *)u"Empty");
    copy_u16(j->text[1][20],25u,(const u16 *)u"空");
    copy_u16(j->text[2][20],25u,(const u16 *)u"アキ");
    copy_u16(j->text[3][20],25u,(const u16 *)u"Пусто");
    copy_u16(j->hant[20],25u,(const u16 *)u"空");
    copy_u16(j->text[0][21],25u,(const u16 *)u"Delete ");
    copy_u16(j->text[1][21],25u,(const u16 *)u"删除 ");
    copy_u16(j->text[2][21],25u,(const u16 *)u"サクジョ ");
    copy_u16(j->text[3][21],25u,(const u16 *)u"Удалить ");
    copy_u16(j->hant[21],25u,(const u16 *)u"刪除 ");
    copy_u16(j->text[0][22],25u,(const u16 *)u"Exit  turn near-far-near");
    copy_u16(j->text[1][22],25u,(const u16 *)u"退出菜单 从近到远再转回");
    copy_u16(j->text[2][22],25u,(const u16 *)u"キンキョリ-エンキョリ-キンキョリ");
    copy_u16(j->text[3][22],25u,(const u16 *)u"Близко-далеко-близко");
    copy_u16(j->hant[22],25u,(const u16 *)u"退出選單 從近到遠再轉回");
    copy_u16(j->text[0][23],25u,(const u16 *)u"Turn near-far-near again");
    copy_u16(j->text[1][23],25u,(const u16 *)u"不够完整 请再来回转一次");
    copy_u16(j->text[2][23],25u,(const u16 *)u"モウイチド オウフク");
    copy_u16(j->text[3][23],25u,(const u16 *)u"Ещё раз туда-обратно");
    copy_u16(j->hant[23],25u,(const u16 *)u"不夠完整 請再來回轉一次");
    copy_u16(j->text[0][24],25u,(const u16 *)u"Zoom or AF mode changed");
    copy_u16(j->text[1][24],25u,(const u16 *)u"焦段或对焦模式变了 请重来");
    copy_u16(j->text[2][24],25u,(const u16 *)u"ズームカMFガカワリマシタ");
    copy_u16(j->text[3][24],25u,(const u16 *)u"Зум или MF изменён");
    copy_u16(j->hant[24],25u,(const u16 *)u"焦段或對焦模式變了 請重來");
    copy_u16(j->text[0][25],25u,(const u16 *)u"Set the lens to MF");
    copy_u16(j->text[1][25],25u,(const u16 *)u"请先切到手动对焦");
    copy_u16(j->text[2][25],25u,(const u16 *)u"MFニシテクダサイ");
    copy_u16(j->text[3][25],25u,(const u16 *)u"Включите MF");
    copy_u16(j->hant[25],25u,(const u16 *)u"請先切換到手動對焦");
    copy_u16(j->text[0][26],25u,(const u16 *)u"Turn on focus distance");
    copy_u16(j->text[1][26],25u,(const u16 *)u"请先打开对焦距离显示");
    copy_u16(j->text[2][26],25u,(const u16 *)u"キョリヒョウジヲオンニ");
    copy_u16(j->text[3][26],25u,(const u16 *)u"Включите дистанцию");
    copy_u16(j->hant[26],25u,(const u16 *)u"請先開啟對焦距離顯示");
    copy_u16(j->text[0][27],25u,(const u16 *)u"4 stored  delete one");
    copy_u16(j->text[1][27],25u,(const u16 *)u"已满四个焦段 请先删一个");
    copy_u16(j->text[2][27],25u,(const u16 *)u"4ケンマデ 1ケンサクジョ");
    copy_u16(j->text[3][27],25u,(const u16 *)u"Уже 4  удалите одно");
    copy_u16(j->hant[27],25u,(const u16 *)u"已滿四個焦段 請先刪一個");
    copy_u16(j->text[0][28],25u,(const u16 *)u"10 stored  delete one");
    copy_u16(j->text[1][28],25u,(const u16 *)u"已满十支镜头 请先删一支");
    copy_u16(j->text[2][28],25u,(const u16 *)u"10ケンマデ 1ケンサクジョ");
    copy_u16(j->text[3][28],25u,(const u16 *)u"Уже 10  удалите одну");
    copy_u16(j->hant[28],25u,(const u16 *)u"已滿10支鏡頭 請先刪一支");
    copy_u16(j->text[0][29],25u,(const u16 *)u"Saved and in use");
    copy_u16(j->text[1][29],25u,(const u16 *)u"已保存并启用");
    copy_u16(j->text[2][29],25u,(const u16 *)u"ホゾンシテシヨウチュウ");
    copy_u16(j->text[3][29],25u,(const u16 *)u"Сохранено");
    copy_u16(j->hant[29],25u,(const u16 *)u"已儲存並啟用");
    copy_u16(j->text[0][30],25u,(const u16 *)u"Deleted");
    copy_u16(j->text[1][30],25u,(const u16 *)u"已删除");
    copy_u16(j->text[2][30],25u,(const u16 *)u"サクジョシマシタ");
    copy_u16(j->text[3][30],25u,(const u16 *)u"Удалено");
    copy_u16(j->hant[30],25u,(const u16 *)u"已刪除");
    copy_u16(j->text[0][31],25u,(const u16 *)u"Calibrate first");
    copy_u16(j->text[1][31],25u,(const u16 *)u"请先标定");
    copy_u16(j->text[2][31],25u,(const u16 *)u"サキニトウロク");
    copy_u16(j->text[3][31],25u,(const u16 *)u"Сначала калибровка");
    copy_u16(j->hant[31],25u,(const u16 *)u"請先標定");
    copy_u16(j->text[0][32],25u,(const u16 *)u"Lens changed  retry");
    copy_u16(j->text[1][32],25u,(const u16 *)u"镜头换了 请重新标定");
    copy_u16(j->text[2][32],25u,(const u16 *)u"レンズコウカン サイトウロク");
    copy_u16(j->text[3][32],25u,(const u16 *)u"Линза сменилась");
    copy_u16(j->hant[32],25u,(const u16 *)u"鏡頭換了 請重新標定");
    copy_u16(j->text[0][33],25u,(const u16 *)u"Save failed");
    copy_u16(j->text[1][33],25u,(const u16 *)u"保存失败");
    copy_u16(j->text[2][33],25u,(const u16 *)u"ホゾンシッパイ");
    copy_u16(j->text[3][33],25u,(const u16 *)u"Ошибка записи");
    copy_u16(j->hant[33],25u,(const u16 *)u"儲存失敗");
    copy_u16(j->text[0][34],25u,(const u16 *)u"Calibrating  ");
    copy_u16(j->text[1][34],25u,(const u16 *)u"标定中  ");
    copy_u16(j->text[2][34],25u,(const u16 *)u"トウロクチュウ  ");
    copy_u16(j->text[3][34],25u,(const u16 *)u"Запись  ");
    copy_u16(j->hant[34],25u,(const u16 *)u"標定中  ");
    copy_u16(j->text[0][44],25u,(const u16 *)u"E1 Check slot file");
    copy_u16(j->text[1][44],25u,(const u16 *)u"E1 检查档案文件");
    copy_u16(j->text[2][44],25u,(const u16 *)u"E1 ファイルカクニン");
    copy_u16(j->text[3][44],25u,(const u16 *)u"E1 Проверьте файл");
    copy_u16(j->hant[44],25u,(const u16 *)u"E1 檢查檔案");
    copy_u16(j->text[0][45],25u,(const u16 *)u"E2 Size or seek");
    copy_u16(j->text[1][45],25u,(const u16 *)u"E2 文件大小或定位错误");
    copy_u16(j->text[2][45],25u,(const u16 *)u"E2 サイズカイチエラー");
    copy_u16(j->text[3][45],25u,(const u16 *)u"E2 Размер или позиция");
    copy_u16(j->hant[45],25u,(const u16 *)u"E2 檔案大小錯誤");
    copy_u16(j->text[0][46],25u,(const u16 *)u"E3 Short write");
    copy_u16(j->text[1][46],25u,(const u16 *)u"E3 写入不完整");
    copy_u16(j->text[2][46],25u,(const u16 *)u"E3 カキコミフソク");
    copy_u16(j->text[3][46],25u,(const u16 *)u"E3 Ошибка записи");
    copy_u16(j->hant[46],25u,(const u16 *)u"E3 寫入不完整");
    copy_u16(j->text[0][47],25u,(const u16 *)u"E4 Verify failed");
    copy_u16(j->text[1][47],25u,(const u16 *)u"E4 回读校验失败");
    copy_u16(j->text[2][47],25u,(const u16 *)u"E4 カクニンシッパイ");
    copy_u16(j->text[3][47],25u,(const u16 *)u"E4 Ошибка проверки");
    copy_u16(j->hant[47],25u,(const u16 *)u"E4 回讀檢查失敗");
    copy_u16(j->text[0][52],25u,(const u16 *)u"No memory");
    copy_u16(j->text[1][52],25u,(const u16 *)u"内存不足");
    copy_u16(j->text[2][52],25u,(const u16 *)u"メモリブソク");
    copy_u16(j->text[3][52],25u,(const u16 *)u"Нет памяти");
    copy_u16(j->hant[52],25u,(const u16 *)u"記憶體不足");
    copy_u16(j->text[0][53],25u,(const u16 *)u"No usable map");
    copy_u16(j->text[1][53],25u,(const u16 *)u"没有可用的标定");
    copy_u16(j->text[2][53],25u,(const u16 *)u"ツカエルキロクナシ");
    copy_u16(j->text[3][53],25u,(const u16 *)u"Нет годной карты");
    copy_u16(j->hant[53],25u,(const u16 *)u"沒有可用的標定");
    copy_u16(j->text[0][54],25u,(const u16 *)u"Mount this lens first");
    copy_u16(j->text[1][54],25u,(const u16 *)u"请先装上这支镜头");
    copy_u16(j->text[2][54],25u,(const u16 *)u"コノレンズヲソウチャク");
    copy_u16(j->text[3][54],25u,(const u16 *)u"Установите объектив");
    copy_u16(j->hant[54],25u,(const u16 *)u"請先裝上此鏡頭");
    copy_u16(j->text[0][55],25u,(const u16 *)u"Lens name not readable");
    copy_u16(j->text[1][55],25u,(const u16 *)u"读不到镜头名称");
    copy_u16(j->text[2][55],25u,(const u16 *)u"レンズメイヲヨメマセン");
    copy_u16(j->text[3][55],25u,(const u16 *)u"Имя линзы не читается");
    copy_u16(j->hant[55],25u,(const u16 *)u"讀不到鏡頭名稱");
    copy_str(j->path,32u,"A:\\Z5LENS\\Z5JL01.DAT");
    j->path[0]=s->j3_path[0];
    s->j16=z5_alloc(sizeof(j16_table),0);
    if(s->j16){
        zero_words((u32 *)s->j16,sizeof(j16_table)/4u);
        j16_boot(j,s->j16);
    }
    const b51_row jp0[]={B51_ROW(272u,11824u,j13_cb0),B51_ROW(273u,11825u,j13_cb1),B51_ROW(274u,11826u,j13_cb2),B51_ROW(275u,11827u,j13_cb3),B51_ROW(276u,11828u,j13_cb4),B51_ROW(277u,11829u,j13_cb5)};
    j->page[0]=b51_build_page(c,title,first_map,jp0,6u,img_addr(c,b51_display));
    if(!j->page[0])return 0u;
    const b51_row jp1[]={B51_ROW(272u,11834u,j13_cb0),B51_ROW(273u,11835u,j13_cb1),B51_ROW(274u,11836u,j13_cb2),B51_ROW(275u,11837u,j13_cb3)};
    j->page[1]=b51_build_scroll(c,title,first_map,jp1,4u,8u,img_addr(c,j13_cb10));
    if(!j->page[1])return 0u;
    const b51_row jp2[]={B51_ROW(272u,11844u,j13_cb0),B51_ROW(273u,11845u,j13_cb1),B51_ROW(274u,11846u,j13_cb2),B51_ROW(275u,11847u,j13_cb3),B51_ROW(276u,11848u,j13_cb4),B51_ROW(277u,11849u,j13_cb5),B51_ROW(278u,11850u,j13_cb6),B51_ROW(279u,11851u,j13_cb7),B51_ROW(280u,11852u,j13_cb8),B51_ROW(281u,11853u,j13_cb9)};
    j->page[2]=b51_build_scroll(c,title,first_map,jp2,10u,8u,img_addr(c,j13_cb10));
    if(!j->page[2])return 0u;
    const b51_row jp3[]={B51_ROW(272u,11854u,j13_cb0),B51_ROW(273u,11855u,j13_cb1)};
    j->page[3]=b51_build_page(c,title,first_map,jp3,2u,img_addr(c,j13_cb10));
    if(!j->page[3])return 0u;
    const b51_row jp4[]={B51_ROW(272u,11864u,j13_cb0),B51_ROW(273u,11865u,j13_cb1),B51_ROW(274u,11866u,j13_cb2)};
    j->page[4]=b51_build_scroll(c,title,first_map,jp4,3u,8u,img_addr(c,j13_cb10));
    if(!j->page[4])return 0u;
#undef B51_NEW
#undef B51_ROW
#define B51_BUILD(rows, back) b51_build_page(c, title, first_map, rows, sizeof(rows) / sizeof(*rows), back)
    _Static_assert(LUT_IMG_COUNT + LUT_SLOTS + IMENU_EXTRA_PICS + 25u <= 0x1700u, "D32 picture numbers");
    u32 home = img_addr(c, b51_back_root);
    u32 headers[6];
    headers[B51_PORTRAIT] = B51_BUILD(portrait, home);
    headers[B51_DISPLAY] = B51_BUILD(display, home);
#ifdef SOFT_FOCUS
    headers[B51_FILM] = b51_build_scroll(c, title, first_map, film, sizeof(film) / sizeof(*film), 8u, home);
#else
    headers[B51_FILM] = B51_BUILD(film, home);
#endif
    headers[B51_DATE] = B51_BUILD(date, img_addr(c, b51_film));
    headers[B51_FORMAT] = B51_BUILD(formats, img_addr(c, b51_date));
    headers[B51_COLOR] = B51_BUILD(colors, img_addr(c, b51_date));
    u32 hub = B51_BUILD(root, 0u);
#ifdef IMAGE_FX_MENU
    s->gfx_hdr[0] = B51_BUILD(gfx_a, img_addr(c, b51_film));
    s->gfx_hdr[1] = B51_BUILD(gfx_b, img_addr(c, gfx_open_a));
    s->gfx_hdr[2] = B51_BUILD(gfx_c, img_addr(c, gfx_open_b));
    if (!s->gfx_hdr[0] || !s->gfx_hdr[1] || !s->gfx_hdr[2]) return 0u;
#ifdef LUT3D
    s->lut_hdr = b51_build_scroll(c, title, first_map, lut_rows, 17u, 8u, img_addr(c, b51_film));
#ifdef SOFT_FOCUS
    s->soft_hdr[0] = b51_build_scroll(c, title, first_map, soft_p0, 3u, 8u, img_addr(c, b51_film));
    s->soft_hdr[1] = b51_build_scroll(c, title, first_map, soft_p1, 3u, 8u, img_addr(c, soft_open_a));
#endif
#endif
    {
        /* The stock strength page returns to the old film page (a44_entry): send it to the style page. */
        const u32 *lh = (const u32 *)A44_LOG(c)[13];
        u32 old = img_addr(c, a44_entry), now = img_addr(c, gfx_open_c);
        for (u32 i = 0; lh && i < (lh[5] & 0xFFFFu); ++i)
            for (u32 *map = (u32 *)((const u32 *)lh[4])[i]; map[0] != EV_END; map += 4u)
                if (map[1] == old) map[1] = now;
    }
#endif
#undef B51_BUILD
    if (!hub) return 0u;
    for (u32 i = 0; i < 6u; ++i) if (!headers[i]) return 0u;
    copy_words(s->b51_hdr, headers, 6u);
    b51_set_back(c->vui_hdr, img_addr(c, b51_portrait));
    b51_set_back(c->touch_hdr, img_addr(c, b51_portrait));
    b51_set_back(c->zebra_hdr, img_addr(c, b51_display));
    b51_set_back(c->focal_hdr, img_addr(c, b51_display));
    b51_set_back(c->bat_hdr, img_addr(c, b51_display));
    c->hub_hdr = hub;
    c->hub_rows = ((const u32 *)hub)[3];
    c->hub_n = sizeof(root) / sizeof(*root);
    return 1u;
}
