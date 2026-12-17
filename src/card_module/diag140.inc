/* C140 manual test records. Only scalar fields enter a preallocated slot.
 * Never export the shared image/trace arena, filenames, or raw RAM. */
IMG_FN static u32 dg140_open(u32 *f, char *path, u32 mode)
{
    zero_words(f, 16u);
    FW(bind_fn, FW_BIND)(f, path);
    return (u32)FW(open_fn, FW_OPEN)(f, mode, 0) == FS_OPEN_OK;
}

IMG_FN static u32 dg140_size(u32 *f)
{
    u32 length = 0u;
    return FW(seek_fn, FW_SEEK)(f[2], 0u, 2u, &length) == 1 && length == DG_SIZE;
}

/* 128 little-endian words. Word 47 stays at the original DG_SEQ_OFF.
 * Words 48..119 are 24 triples (shift, release, wait in ms). */
IMG_FN static u32 dg140_fill(cm_t *c, u32 *w)
{
    bt_t *bt = BTP(c);
    pxs_t *p = bt ? (pxs_t *)bt->pxs_mem : 0;
    lp_t *l = bt ? (lp_t *)bt->lp_mem : 0;
    if ((p && (p->state == PXS_ST_ARMED || p->state == PXS_ST_RUNNING || p->state == PXS_ST_MERGING)) ||
        (l && (l->in_rec_ui || l->m_state || l->state == LP_ST_BUSY))) return 0u;
    zero_words(w, 128u);
    w[0] = DG_MAGIC; w[1] = 140u; w[2] = 512u; w[3] = *(volatile u32 *)CM_MS_CLOCK;
    w[4] = c->reqs; w[5] = c->save_err; w[6] = c->dg_writes + 1u;
    if (p) {
        w[7] |= 1u;
        w[8] = p->state; w[9] = p->shots; w[10] = p->shots_done;
        w[11] = p->err_stage; w[12] = p->err_code; w[13] = p->last_9207_code;
        w[14] = p->busy_retries; w[15] = p->merge_rc; w[16] = p->merge_ms;
        w[17] = p->pre_folder; w[18] = p->pre_nef; w[19] = p->out_folder;
        w[20] = p->mstat[PXM_FIND_N]; w[21] = p->mstat[PXM_WAIT_MS];
        w[22] = p->total_ms; w[23] = p->restore_rc; w[24] = p->d7_center_rc;
        w[25] = p->d7_resends; w[26] = p->pf_rb; w[27] = p->merge_on;
        for (u32 i = 0; i < p->shots_done && i < 24u; ++i) {
            w[48+3*i] = p->frames[i].shift_ms;
            w[49+3*i] = p->frames[i].shot_ms;
            w[50+3*i] = p->frames[i].wait_ms;
        }
    }
    if (l) {
        w[7] |= 2u;
        w[28] = l->enabled; w[29] = l->state; w[30] = l->err_code; w[31] = l->saved_cnt;
        w[32] = l->last_photo_num; w[33] = l->last_mov_num; w[34] = l->last_mp4_bytes;
        w[35] = l->last_pc1_rc; w[36] = l->last_d1a6_rc; w[37] = l->last_e25_rc;
        w[38] = l->last_lv_prep_rc; w[39] = l->last_lv_start_rc; w[40] = l->last_prechk;
        w[41] = l->last_start_rc; w[42] = l->last_end_rc; w[43] = l->last_sw_ms;
        w[44] = l->last_merge_ms; w[45] = l->last_total_ms; w[46] = l->write_flags;
    }
    return 1u;
}

IMG_FN static u32 dg140_store(char *path, u32 *w)
{
    u32 f[16], pos = 1u, got = 0u, check[8];
    if (!dg140_open(f, path, FS_WRITE_EXISTING)) return 0u;
    if (dg140_size(f) && FW(seek_fn, FW_SEEK)(f[2], 0u, 0u, &pos) == 1 && pos == 0u) {
        for (u32 a = (u32)w & ~31u; a < (u32)w + 512u; a += 32u)
            __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory");
        __asm__ volatile ("dsb sy" ::: "memory");
        FW(write_fn, FW_WRITE)(f[2], w, 512u, &got);
    }
    FW(close_fn, FW_CLOSE)(f);
    if (got != 512u || !dg140_open(f, path, 0u)) return 0u;
    u32 ok = dg140_size(f);
    for (u32 i = 0; ok && i < 128u; i += 8u) {
        ok = FW(readat_fn, FW_READAT)(f, check, i*4u, sizeof(check)) == 1;
        for (u32 j = 0; ok && j < 8u; ++j) ok = check[j] == w[i+j];
    }
    FW(close_fn, FW_CLOSE)(f);
    return ok;
}

IMG_FN static void diag_save(cm_t *c)
{
    c->dg_ix = 0xFEu; c->dg_res = 4u;
    if (!c->dg_buf) return;
    u32 *w = (u32 *)(c->dg_buf + DG_SIZE + 0x10000u);
    if (!dg140_fill(c, w)) return;
    u32 f[16], first = 0u, oldest = 0u, low = 0u, high = 0u;
    for (u32 folder = 0; folder < 3u; ++folder) {
        for (u32 k = 1; k <= (folder == 2u ? 1u : DG_FILES); ++k) {
            dg_name(c->dg_path, folder, folder == 2u ? 0u : k);
            if (!dg140_open(f, c->dg_path, 0u)) continue;
            u32 h[2], seq = 0u;
            u32 ok = dg140_size(f) && FW(readat_fn, FW_READAT)(f, h, 0u, 8u) == 1 &&
                     FW(readat_fn, FW_READAT)(f, &seq, DG_SEQ_OFF, 4u) == 1;
            FW(close_fn, FW_CLOSE)(f);
            if (!ok) continue;
            if (!h[0] && !h[1] && !seq) { if (!first) first = k; continue; }
            if (h[0] != DG_MAGIC || h[1] != 140u) continue;
            if (!oldest || (s32)(seq - low) < 0) { low = seq; oldest = k; }
            if ((s32)(seq - high) > 0 || !high) high = seq;
        }
        if (!first && !oldest) continue;
        u32 slot = first ? first : oldest;
        dg_name(c->dg_path, folder, folder == 2u ? 0u : slot);
        w[DG_SEQ_OFF / 4u] = high == 0xFFFFFFFFu ? 1u : high + 1u;
        w[120] = folder; w[121] = slot;
        if (BTP(c) && BTP(c)->pxs_mem) {
            pxs_t *px=(pxs_t *)BTP(c)->pxs_mem;
            w[122]=px->card_status; w[123]=px->pf_dcf; w[124]=px->pre_dcf;
            w[125]=px->pf_restored; w[126]=px->nm_restored;
        }
        u32 hash = 2166136261u;
        for (u32 j = 0; j < 127u; ++j) hash = (hash ^ w[j]) * 16777619u;
        w[127] = hash;
        c->dg_res = 3u;
        if (dg140_store(c->dg_path, w)) {
            c->dg_ix = folder == 2u ? 0x80u : slot;
            c->dg_res = 0u; c->dg_writes++;
        }
        return;
    }
    c->dg_res = 1u;
}
