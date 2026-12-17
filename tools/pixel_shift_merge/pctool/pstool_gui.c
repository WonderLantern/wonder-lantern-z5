/* Z5 pixel-shift PC merge tool: window (Win32, no dependencies). Chinese or English by the Windows UI language.
 * Drop folders / NEFs on the window (or use the buttons), tick the sets, choose DNG / JPG / 16-bit TIFF, start. */
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include "pstool.h"

/* ------------------------------------------------------------------ strings */
enum {
    S_TITLE, S_HINT, S_ADD_DIR, S_ADD_FILES, S_CLEAR, S_COL_NO, S_COL_FILES, S_COL_N, S_COL_RES, S_COL_STATE,
    S_FORMATS, S_DNG, S_JPG, S_TIF, S_SAVE_TO, S_SAVE_SAME, S_SAVE_OTHER, S_BROWSE, S_PER_SET, S_AUTO,
    S_START, S_STOP, S_OPEN_OUT, S_WAIT, S_WORKING, S_DONE, S_FAILED, S_BAD_N, S_SKIPPED, S_CANCELLED,
    S_MP24, S_MP48, S_MP96, S_READY, S_NO_SETS, S_FOUND, S_ALL_DONE, S_PICK_OUT, S_NEED_OUT, S_NEED_FMT,
    S_NONE_CHECKED, S_DISK, S_ABOUT, S_COUNT
};
static const wchar_t *ZH[S_COUNT] = {
    L"Z5 像素位移合成", L"拖入照片文件夹或 NEF 文件", L"+  添加文件夹", L"+  添加照片", L"清空",
    L"#", L"照片", L"张数", L"输出结果", L"状态",
    L"输出格式", L"DNG（Lightroom、Capture One 等）", L"JPG", L"16 位 TIFF（尼康工坊等，文件较大）",
    L"保存到", L"与照片同一文件夹", L"指定文件夹", L"浏览…", L"每组张数", L"自动",
    L"开始合成", L"停止", L"打开输出文件夹", L"等待", L"合成中 %d%%", L"完成（%.1f 秒）", L"失败：%S", L"张数不对（%d 张），跳过",
    L"未勾选", L"已停止",
    L"2400 万像素", L"4800 万像素", L"9600 万像素", L"就绪", L"没有找到像素位移照片（需要 14 位无压缩 NEF）",
    L"找到 %d 张照片，%d 组可以合成", L"全部完成：%d 组成功，%d 组失败", L"选择保存合成文件的文件夹", L"请先选择保存的文件夹",
    L"请至少选择一种输出格式", L"请勾选要处理的照片", L"磁盘空间可能不够：需要约 %.1f GB，剩余 %.1f GB",
    L"按拍摄时间自动分组  ·  支持 4 / 8 / 16 / 24 张合成"
};
static const wchar_t *EN[S_COUNT] = {
    L"Z5 Pixel Shift Merge", L"Drop folders or NEF files here", L"Add folder...", L"Add photos...", L"Clear",
    L"#", L"Photos", L"Frames", L"Result", L"Status",
    L"Output", L"DNG (Lightroom, Capture One...)", L"JPG", L"16-bit TIFF (NX Studio..., very large)",
    L"Save to", L"Same folder as the photos", L"Custom folder", L"Browse...", L"Frames per set", L"Auto",
    L"Start merge", L"Stop", L"Open output folder", L"Waiting", L"Merging %d%%", L"Done (%.1f s)", L"Failed: %S", L"Wrong frame count (%d), skipped",
    L"Not selected", L"Stopped",
    L"24 MP", L"48 MP", L"96 MP", L"Ready", L"No pixel-shift frames found (needs 14-bit uncompressed NEF)",
    L"%d photos, %d sets can be merged", L"All done: %d merged, %d failed", L"Choose the folder for the merged files", L"Choose the output folder first",
    L"Choose at least one output format", L"Tick the sets to merge", L"Disk space may be short: about %.1f GB needed, %.1f GB free",
    L"Auto-group by capture time  ·  4 / 8 / 16 / 24 frames"
};
static const wchar_t **T = EN;

/* ------------------------------------------------------------------ state */
enum { ID_ADD_DIR = 100, ID_ADD_FILES, ID_CLEAR, ID_LIST, ID_DNG, ID_JPG, ID_TIF, ID_SAME, ID_OTHER, ID_OUTDIR,
       ID_BROWSE, ID_PERSET, ID_START, ID_STOP, ID_OPEN, ID_PROGRESS, ID_STATUS, ID_HINT, ID_FMT_LBL, ID_SAVE_LBL,
       ID_PERSET_LBL, ID_ABOUT, ID_RAW, ID_MERGE };
#define WM_PST_PROGRESS (WM_APP + 1)   /* wParam group, lParam pct */
#define WM_PST_GROUP    (WM_APP + 2)   /* wParam group, lParam 0 ok / 1 failed / 2 cancelled */
#define WM_PST_DONE     (WM_APP + 3)

static HWND g_wnd, g_list, g_prog, g_status, g_outdir, g_perset;
static HFONT g_font;
static int g_dpi = 96;
static pst_file_t *g_files; static int g_nfiles, g_cap;
static pst_group_t g_groups[1024]; static int g_ngroups;
static wchar_t g_wpaths[256][520]; static int g_nwpaths;   /* what the user added (rescanned on per-set change) */
static volatile long g_cancel;
static HANDLE g_thread;
static int g_running, g_raw;
static char g_errs[1024][128];
static double g_secs[1024];
static wchar_t g_last_out[520];
static int g_ok_count, g_fail_count;

static int S(int v) { return MulDiv(v, g_dpi, 96); }

static void set_status(const wchar_t *s) { SetWindowTextW(g_status, s); }

/* ------------------------------------------------------------------ list */
static const wchar_t *base_name(const wchar_t *p) { const wchar_t *s = wcsrchr(p, L'\\'); return s ? s + 1 : p; }

static void folder_name(const wchar_t *p, wchar_t *out, int n)
{
    const wchar_t *e = wcsrchr(p, L'\\');
    if (!e) { out[0] = 0; return; }
    const wchar_t *b = e - 1;
    while (b > p && *b != L'\\') --b;
    if (*b == L'\\') ++b;
    int l = (int)(e - b); if (l >= n) l = n - 1;
    wcsncpy(out, b, (size_t)l); out[l] = 0;
}

static void stem(const wchar_t *p, wchar_t *out, int n)
{
    wcsncpy(out, base_name(p), (size_t)n - 1); out[n - 1] = 0;
    wchar_t *d = wcsrchr(out, L'.'); if (d) *d = 0;
}

static void list_set_state(int k, const wchar_t *s)
{
    LVITEMW it; memset(&it, 0, sizeof it);
    it.iSubItem = 4; it.pszText = (wchar_t *)s;
    SendMessageW(g_list, LVM_SETITEMTEXTW, (WPARAM)k, (LPARAM)&it);
}

static void list_fill(void)
{
    ListView_DeleteAllItems(g_list);
    for (int k = 0; k < g_ngroups; ++k) {
        const pst_group_t *g = &g_groups[k];
        const pst_file_t *a = &g_files[g->first], *b = &g_files[g->first + g->count - 1];
        wchar_t no[16], files[700], n[16], sa[260], sb[260], fold[260];
        swprintf(no, 16, L"%d", k + 1);
        stem(a->path, sa, 260); stem(b->path, sb, 260); folder_name(a->path, fold, 260);
        if (g->count > 1) swprintf(files, 700, L"%ls – %ls   (%ls)", sa, sb, fold);
        else swprintf(files, 700, L"%ls   (%ls)", sa, fold);
        swprintf(n, 16, L"%d", g->count);
        LVITEMW it; memset(&it, 0, sizeof it);
        it.mask = LVIF_TEXT; it.iItem = k; it.pszText = no;
        SendMessageW(g_list, LVM_INSERTITEMW, 0, (LPARAM)&it);
        it.iSubItem = 1; it.pszText = files; SendMessageW(g_list, LVM_SETITEMTEXTW, (WPARAM)k, (LPARAM)&it);
        it.iSubItem = 2; it.pszText = n; SendMessageW(g_list, LVM_SETITEMTEXTW, (WPARAM)k, (LPARAM)&it);
        it.iSubItem = 3; it.pszText = (wchar_t *)(!g->ok ? L"" : g_raw ? L"RAW DNG" : g->count <= 8 ? T[S_MP24] : g->count == 16 ? T[S_MP48] : T[S_MP96]);
        SendMessageW(g_list, LVM_SETITEMTEXTW, (WPARAM)k, (LPARAM)&it);
        wchar_t st[128];
        if (g->ok) wcscpy(st, T[S_WAIT]); else swprintf(st, 128, T[S_BAD_N], g->count);
        list_set_state(k, st);
        ListView_SetCheckState(g_list, k, g->ok ? TRUE : FALSE);
    }
}

static int per_set(void)
{
    if (g_raw) return 1;
    int sel = (int)SendMessageW(g_perset, CB_GETCURSEL, 0, 0);
    static const int V[5] = {0, 4, 8, 16, 24};
    return sel >= 0 && sel < 5 ? V[sel] : 0;
}

static void rescan(void)
{
    HCURSOR old = SetCursor(LoadCursor(0, IDC_WAIT));
    free(g_files); g_files = 0; g_nfiles = g_cap = 0;
    for (int i = 0; i < g_nwpaths; ++i) pst_collect(g_wpaths[i], &g_files, &g_nfiles, &g_cap);
    g_ngroups = pst_scan(g_files, g_nfiles, g_groups, 1024, per_set());
    list_fill();
    SendMessageW(g_prog,PBM_SETPOS,0,0);
    InvalidateRect(g_wnd,NULL,FALSE);
    InvalidateRect(g_list,NULL,TRUE);
    int nok = 0;
    for (int k = 0; k < g_ngroups; ++k) nok += g_groups[k].ok;
    wchar_t s[256];
    if (!g_nwpaths) wcscpy(s, T[S_READY]);
    else if (!g_ngroups) wcscpy(s, T[S_NO_SETS]);
    else if (g_raw) swprintf(s, 256, T == ZH ? L"共 %d 张，列出 %d 张可输出照片（上限 1024）" : L"%d files, %d eligible shown (limit 1024)", g_nfiles, nok);
    else swprintf(s, 256, T[S_FOUND], g_nfiles, nok);
    set_status(s);
    SetCursor(old);
}

static void add_path(const wchar_t *p)
{
    for (int i = 0; i < g_nwpaths; ++i) if (!_wcsicmp(g_wpaths[i], p)) return;
    if (g_nwpaths < 256) { wcsncpy(g_wpaths[g_nwpaths], p, 519); g_wpaths[g_nwpaths][519] = 0; g_nwpaths++; }
}

/* ------------------------------------------------------------------ pickers (IFileOpenDialog) */
static int pick(int folders, int multi, const wchar_t *title, void (*each)(const wchar_t *))
{
    IFileOpenDialog *d = 0;
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, 0, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&d))) return 0;
    DWORD opt = 0;
    d->lpVtbl->GetOptions(d, &opt);
    opt |= FOS_FORCEFILESYSTEM | (folders ? FOS_PICKFOLDERS : 0) | (multi ? FOS_ALLOWMULTISELECT : 0);
    d->lpVtbl->SetOptions(d, opt);
    if (title) d->lpVtbl->SetTitle(d, title);
    if (!folders) {
        COMDLG_FILTERSPEC f[1] = {{L"NEF", L"*.nef"}};
        d->lpVtbl->SetFileTypes(d, 1, f);
    }
    int n = 0;
    if (SUCCEEDED(d->lpVtbl->Show(d, g_wnd))) {
        IShellItemArray *arr = 0;
        if (SUCCEEDED(d->lpVtbl->GetResults(d, &arr))) {
            DWORD c = 0;
            arr->lpVtbl->GetCount(arr, &c);
            for (DWORD i = 0; i < c; ++i) {
                IShellItem *it = 0;
                if (SUCCEEDED(arr->lpVtbl->GetItemAt(arr, i, &it))) {
                    wchar_t *p = 0;
                    if (SUCCEEDED(it->lpVtbl->GetDisplayName(it, SIGDN_FILESYSPATH, &p))) { each(p); CoTaskMemFree(p); n++; }
                    it->lpVtbl->Release(it);
                }
            }
            arr->lpVtbl->Release(arr);
        }
    }
    d->lpVtbl->Release(d);
    return n;
}
static void set_outdir(const wchar_t *p) { SetWindowTextW(g_outdir, p); CheckRadioButton(g_wnd, ID_SAME, ID_OTHER, ID_OTHER); }

/* ------------------------------------------------------------------ worker */
typedef struct { int outputs; wchar_t out_dir[520]; int checked[1024]; } job_t;
static job_t g_job;

static void cb_progress(void *ctx, int group, int pct) { (void)group; PostMessageW(g_wnd, WM_PST_PROGRESS, (WPARAM)(intptr_t)ctx, pct); }

static unsigned __stdcall worker(void *arg)
{
    (void)arg;
    CoInitializeEx(0, COINIT_APARTMENTTHREADED);
    for (int k = 0; k < g_ngroups; ++k) {
        if (!g_job.checked[k]) continue;
        if (g_cancel) break;
        pst_opts_t o;
        memset(&o, 0, sizeof o);
        o.outputs = g_job.outputs;
        o.out_dir = g_job.out_dir[0] ? g_job.out_dir : 0;
        o.cancel = &g_cancel;
        o.progress = cb_progress;
        o.ctx = (void *)(intptr_t)k;
        PostMessageW(g_wnd, WM_PST_PROGRESS, (WPARAM)k, 0);
        int rc = pst_merge_group(g_files, &g_groups[k], &o, g_errs[k], sizeof g_errs[k]);
        g_secs[k] = o.seconds;
        if (!rc && o.nwritten) wcscpy(g_last_out, o.written[0]);
        PostMessageW(g_wnd, WM_PST_GROUP, (WPARAM)k, rc ? (g_cancel ? 2 : 1) : 0);
    }
    CoUninitialize();
    PostMessageW(g_wnd, WM_PST_DONE, 0, 0);
    return 0;
}

static void enable_ui(int running)
{
    static const int ids[] = {ID_ADD_DIR, ID_ADD_FILES, ID_CLEAR, ID_DNG, ID_JPG, ID_TIF, ID_SAME, ID_OTHER, ID_OUTDIR,
                              ID_BROWSE, ID_PERSET, ID_RAW, ID_MERGE, ID_START};
    for (int i = 0; i < (int)(sizeof ids / sizeof ids[0]); ++i) EnableWindow(GetDlgItem(g_wnd, ids[i]), !running);
    if (g_raw) EnableWindow(g_perset, FALSE);
    EnableWindow(GetDlgItem(g_wnd, ID_STOP), running);
    DragAcceptFiles(g_wnd, !running);
}

static double est_bytes(const pst_group_t *g, int outputs)
{
    if (g->count == 1) return 6040.0 * 4032 * 2 + 65536;
    double px = g->count <= 8 ? 6016.0 * 4016 : g->count == 16 ? 8508.0 * 5678 : 12032.0 * 8032;
    double b = 0;
    if (outputs & PST_OUT_DNG) b += px * 6;
    if (outputs & PST_OUT_TIF) b += px * 6;
    if (outputs & PST_OUT_JPG) b += px * 1.2;
    return b;
}

static void start(void)
{
    if (g_running) return;
    memset(&g_job, 0, sizeof g_job);
    if (IsDlgButtonChecked(g_wnd, ID_DNG)) g_job.outputs |= PST_OUT_DNG;
    if (IsDlgButtonChecked(g_wnd, ID_JPG)) g_job.outputs |= PST_OUT_JPG;
    if (IsDlgButtonChecked(g_wnd, ID_TIF)) g_job.outputs |= PST_OUT_TIF;
    if (g_raw) g_job.outputs = PST_OUT_DNG;
    if (!g_job.outputs) { MessageBoxW(g_wnd, T[S_NEED_FMT], T[S_TITLE], MB_ICONINFORMATION); return; }
    if (IsDlgButtonChecked(g_wnd, ID_OTHER)) {
        GetWindowTextW(g_outdir, g_job.out_dir, 520);
        if (!g_job.out_dir[0]) { MessageBoxW(g_wnd, T[S_NEED_OUT], T[S_TITLE], MB_ICONINFORMATION); return; }
    }
    int n = 0;
    double need = 0;
    for (int k = 0; k < g_ngroups; ++k) {
        g_job.checked[k] = g_groups[k].ok && ListView_GetCheckState(g_list, k);
        if (g_job.checked[k]) { n++; need += est_bytes(&g_groups[k], g_job.outputs); }
        else if (g_groups[k].ok) list_set_state(k, T[S_SKIPPED]);
    }
    if (!n) { MessageBoxW(g_wnd, T[S_NONE_CHECKED], T[S_TITLE], MB_ICONINFORMATION); return; }
    /* free space (first checked set's folder when saving next to the photos) */
    wchar_t dir[520];
    if (g_job.out_dir[0]) wcscpy(dir, g_job.out_dir);
    else for (int k = 0; k < g_ngroups; ++k) if (g_job.checked[k]) {
        wcscpy(dir, g_files[g_groups[k].first].path);
        wchar_t *s = wcsrchr(dir, L'\\'); if (s) s[1] = 0;
        break;
    }
    ULARGE_INTEGER fb;
    if (GetDiskFreeSpaceExW(dir, &fb, 0, 0) && (double)fb.QuadPart < need) {
        wchar_t m[256];
        swprintf(m, 256, T[S_DISK], need / 1e9, (double)fb.QuadPart / 1e9);
        if (MessageBoxW(g_wnd, m, T[S_TITLE], MB_OKCANCEL | MB_ICONWARNING) != IDOK) return;
    }
    g_cancel = 0; g_running = 1; g_ok_count = g_fail_count = 0; g_last_out[0] = 0;
    enable_ui(1);
    SendMessageW(g_prog, PBM_SETPOS, 0, 0);
    g_thread = (HANDLE)_beginthreadex(0, 0, worker, 0, 0, 0);
    if (!g_thread) { g_running = 0; enable_ui(0); }
}

/* ------------------------------------------------------------------ layout */
static HWND mk(const wchar_t *cls, const wchar_t *txt, DWORD style, int id, DWORD ex)
{
    HWND h = CreateWindowExW(ex, cls, txt, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g_wnd, (HMENU)(intptr_t)id, GetModuleHandleW(0), 0);
    SendMessageW(h, WM_SETFONT, (WPARAM)g_font, TRUE);
    return h;
}

#include "pstool_view.inc"

static void create_controls(void)
{
    mk(L"BUTTON", TXT("像素合成","Merge"), BS_OWNERDRAW | WS_TABSTOP, ID_MERGE, 0);
    mk(L"BUTTON", TXT("还原","Restore"), BS_OWNERDRAW | WS_TABSTOP, ID_RAW, 0);
    mk(L"BUTTON", T[S_ADD_DIR], BS_OWNERDRAW | WS_TABSTOP, ID_ADD_DIR, 0);
    mk(L"BUTTON", T[S_ADD_FILES], BS_OWNERDRAW | WS_TABSTOP, ID_ADD_FILES, 0);
    mk(L"BUTTON", T[S_CLEAR], BS_OWNERDRAW | WS_TABSTOP, ID_CLEAR, 0);
    g_list = mk(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP, ID_LIST, 0);
    ListView_SetExtendedListViewStyle(g_list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    ListView_SetTextColor(g_list,INK);
    SetWindowSubclass(g_list,list_proc,1,0);
    spacing=ImageList_Create(1,S(34),ILC_COLOR32,1,1);
    ListView_SetImageList(g_list,spacing,LVSIL_SMALL);
    const int cols[5] = {S_COL_NO, S_COL_FILES, S_COL_N, S_COL_RES, S_COL_STATE};
    for (int i = 0; i < 5; ++i) {
        LVCOLUMNW c; memset(&c, 0, sizeof c);
        c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM; c.pszText = (wchar_t *)T[cols[i]]; c.cx = S(80); c.iSubItem = i;
        SendMessageW(g_list, LVM_INSERTCOLUMNW, (WPARAM)i, (LPARAM)&c);
    }
    mk(L"BUTTON", T[S_DNG], BS_AUTOCHECKBOX | WS_TABSTOP, ID_DNG, 0);
    mk(L"BUTTON", T[S_JPG], BS_AUTOCHECKBOX | WS_TABSTOP, ID_JPG, 0);
    mk(L"BUTTON", T[S_TIF], BS_AUTOCHECKBOX | WS_TABSTOP, ID_TIF, 0);
    CheckDlgButton(g_wnd, ID_DNG, BST_CHECKED); CheckDlgButton(g_wnd, ID_JPG, BST_CHECKED);
    mk(L"BUTTON", T[S_SAVE_SAME], BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, ID_SAME, 0);
    mk(L"BUTTON", T[S_SAVE_OTHER], BS_AUTORADIOBUTTON, ID_OTHER, 0);
    CheckRadioButton(g_wnd, ID_SAME, ID_OTHER, ID_SAME);
    g_outdir = mk(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, ID_OUTDIR, 0);
    mk(L"BUTTON", T[S_BROWSE], BS_OWNERDRAW | WS_TABSTOP, ID_BROWSE, 0);
    g_perset = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, ID_PERSET, 0);
    SendMessageW(g_perset, CB_ADDSTRING, 0, (LPARAM)T[S_AUTO]);
    SendMessageW(g_perset, CB_ADDSTRING, 0, (LPARAM)L"4");
    SendMessageW(g_perset, CB_ADDSTRING, 0, (LPARAM)L"8");
    SendMessageW(g_perset, CB_ADDSTRING, 0, (LPARAM)L"16");
    SendMessageW(g_perset, CB_ADDSTRING, 0, (LPARAM)L"24");
    SendMessageW(g_perset, CB_SETCURSEL, 0, 0);
    g_prog = mk(PROGRESS_CLASSW, L"", PBS_SMOOTH, ID_PROGRESS, 0);
    SetWindowTheme(g_prog,L"",L"");
    SendMessageW(g_prog,PBM_SETBKCOLOR,0,RGB(219,234,248));
    SendMessageW(g_prog,PBM_SETBARCOLOR,0,BLUE);
    SendMessageW(g_prog, PBM_SETRANGE32, 0, 1000);
    g_status = mk(L"STATIC", T[S_READY], SS_LEFT | SS_ENDELLIPSIS, ID_STATUS, 0);
    mk(L"BUTTON", T[S_OPEN_OUT], BS_OWNERDRAW | WS_TABSTOP, ID_OPEN, 0);
    mk(L"BUTTON", T[S_STOP], BS_OWNERDRAW | WS_TABSTOP, ID_STOP, 0);
    mk(L"BUTTON", T[S_START], BS_OWNERDRAW | WS_TABSTOP, ID_START, 0);
    enable_ui(0);
}

/* ------------------------------------------------------------------ window procedure */
static int g_total_checked, g_done_checked;

static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        g_wnd = h;
        create_controls();
        layout();
        DragAcceptFiles(h, TRUE);
        return 0;
    case WM_SIZE: if(wp!=SIZE_MINIMIZED) layout(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; RECT rc;
        HDC dc=BeginPaint(h,&ps);
        GetClientRect(h,&rc);
        background(dc,rc);
        EndPaint(h,&ps);
        return 0;
    }
    case WM_DRAWITEM:
        if (((DRAWITEMSTRUCT*)lp)->CtlType==ODT_BUTTON) { draw_action((DRAWITEMSTRUCT*)lp); return TRUE; }
        break;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT: {
        int id=GetDlgCtrlID((HWND)lp);
        HDC dc=(HDC)wp;
        SetTextColor(dc,IsWindowEnabled((HWND)lp)?INK:MUTED);
        SetBkMode(dc,TRANSPARENT);
        if(id>=ID_DNG && id<=ID_TIF) return (LRESULT)lilac_brush;
        if(id==ID_SAME || id==ID_OTHER) return (LRESULT)mint_brush;
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    }
    case WM_GETMINMAXINFO: ((MINMAXINFO *)lp)->ptMinTrackSize.x = S(900); ((MINMAXINFO *)lp)->ptMinTrackSize.y = S(530); return 0;
    case WM_DROPFILES: {
        HDROP d = (HDROP)wp;
        UINT n = DragQueryFileW(d, 0xFFFFFFFF, 0, 0);
        for (UINT i = 0; i < n; ++i) { wchar_t p[520]; if (DragQueryFileW(d, i, p, 520)) add_path(p); }
        DragFinish(d);
        rescan();
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_ADD_DIR: if (pick(1, 1, 0, add_path)) rescan(); break;
        case ID_ADD_FILES: if (pick(0, 1, 0, add_path)) rescan(); break;
        case ID_CLEAR: g_nwpaths = 0; rescan(); break;
        case ID_OUTDIR: if(HIWORD(wp)==EN_CHANGE) CheckRadioButton(h,ID_SAME,ID_OTHER,ID_OTHER); break;
        case ID_BROWSE: pick(1, 0, T[S_PICK_OUT], set_outdir); break;
        case ID_MERGE:
        case ID_RAW:
            if (g_running || g_raw == (LOWORD(wp) == ID_RAW)) break;
            g_raw = LOWORD(wp) == ID_RAW;
            InvalidateRect(GetDlgItem(h, ID_MERGE), NULL, FALSE);
            InvalidateRect(GetDlgItem(h, ID_RAW), NULL, FALSE);
            ShowWindow(g_perset, g_raw ? SW_HIDE : SW_SHOW);
            for (int id = ID_DNG; id <= ID_TIF; ++id)
                ShowWindow(GetDlgItem(h, id), g_raw ? SW_HIDE : SW_SHOW);
            EnableWindow(g_perset, !g_raw);
            SetDlgItemTextW(h, ID_START, g_raw ? TXT("输出为 DNG","Export DNG") : T[S_START]);
            rescan();
            break;
        case ID_PERSET: if (HIWORD(wp) == CBN_SELCHANGE) rescan(); break;
        case ID_START: {
            g_total_checked = g_done_checked = 0;
            start();
            if (g_running) for (int k = 0; k < g_ngroups; ++k) g_total_checked += g_job.checked[k];
            break;
        }
        case ID_STOP: g_cancel = 1; break;
        case ID_OPEN: {
            if (g_last_out[0]) {
                wchar_t a[600]; swprintf(a, 600, L"/select,\"%ls\"", g_last_out);
                ShellExecuteW(h, L"open", L"explorer.exe", a, 0, SW_SHOWNORMAL);
            } else if (IsDlgButtonChecked(h, ID_OTHER)) {
                wchar_t d[520]; GetWindowTextW(g_outdir, d, 520);
                if (d[0]) ShellExecuteW(h, L"open", d, 0, 0, SW_SHOWNORMAL);
            } else if (g_ngroups) {
                wchar_t a[600]; swprintf(a, 600, L"/select,\"%ls\"", g_files[g_groups[0].first].path);
                ShellExecuteW(h, L"open", L"explorer.exe", a, 0, SW_SHOWNORMAL);
            }
            break;
        }
        }
        return 0;
    case WM_NOTIFY: {
        NMHDR *nh = (NMHDR *)lp;
        if (nh->hwndFrom==g_list && nh->code==NM_CUSTOMDRAW)
            return list_draw((NMLVCUSTOMDRAW*)lp);
        if (nh->idFrom == ID_LIST && nh->code == NM_DBLCLK) {
            int i = ((NMITEMACTIVATE *)lp)->iItem;
            if (i >= 0 && i < g_ngroups) {
                wchar_t a[600]; swprintf(a, 600, L"/select,\"%ls\"", g_files[g_groups[i].first].path);
                ShellExecuteW(h, L"open", L"explorer.exe", a, 0, SW_SHOWNORMAL);
            }
        }
        if (nh->idFrom == ID_LIST && nh->code == LVN_ITEMCHANGING && g_running &&
            (((NMLISTVIEW *)lp)->uChanged & LVIF_STATE) &&
            ((((NMLISTVIEW *)lp)->uNewState ^ ((NMLISTVIEW *)lp)->uOldState) & LVIS_STATEIMAGEMASK))
            return TRUE;                                       /* no (un)ticking while busy */
        break;
    }
    case WM_PST_PROGRESS: {
        int k = (int)wp, pct = (int)lp;
        wchar_t s[64]; swprintf(s, 64, g_raw ? TXT("正在输出 DNG %d%%","Exporting DNG %d%%") : T[S_WORKING], pct);
        list_set_state(k, s);
        ListView_EnsureVisible(g_list, k, FALSE);
        int tot = g_total_checked ? g_total_checked : 1;
        SendMessageW(g_prog, PBM_SETPOS, (WPARAM)((g_done_checked * 1000 + pct * 10) / tot), 0);
        wchar_t st[256], sa[260];
        stem(g_files[g_groups[k].first].path, sa, 260);
        swprintf(st, 256, L"%d / %d   %ls   %d%%", g_done_checked + 1, tot, sa, pct);
        set_status(st);
        return 0;
    }
    case WM_PST_GROUP: {
        int k = (int)wp;
        wchar_t s[256];
        if (lp == 0) { swprintf(s, 256, T[S_DONE], g_secs[k]); g_ok_count++; }
        else if (lp == 2) { wcscpy(s, T[S_CANCELLED]); }
        else { swprintf(s, 256, T[S_FAILED], g_errs[k]); g_fail_count++; }
        list_set_state(k, s);
        g_done_checked++;
        return 0;
    }
    case WM_PST_DONE: {
        if (g_thread) { WaitForSingleObject(g_thread, INFINITE); CloseHandle(g_thread); g_thread = 0; }
        g_running = 0;
        enable_ui(0);
        wchar_t s[256];
        if (g_cancel) wcscpy(s, T[S_CANCELLED]);
        else { swprintf(s, 256, g_raw ? TXT("DNG 输出完成：%d 张成功，%d 张失败","Exported %d, failed %d") : T[S_ALL_DONE], g_ok_count, g_fail_count); SendMessageW(g_prog, PBM_SETPOS, 1000, 0); }
        set_status(s);
        FlashWindow(h, TRUE);
        return 0;
    }
    case WM_CLOSE:
        if (g_running) { g_cancel = 1; if (g_thread) WaitForSingleObject(g_thread, 30000); }
        DestroyWindow(h);
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show)
{
    (void)prev; (void)cmd;
    if ((GetUserDefaultUILanguage() & 0x3FF) == LANG_CHINESE) T = ZH;
    CoInitializeEx(0, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc = {sizeof icc, ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    HDC dc = GetDC(0); g_dpi = GetDeviceCaps(dc, LOGPIXELSY); ReleaseDC(0, dc);
    g_font=font(14,FW_NORMAL);
    title_font=font(27,FW_BOLD);
    label_font=font(17,FW_BOLD);
    small_font=font(13,FW_NORMAL);
    lilac_brush=CreateSolidBrush(LILAC);
    mint_brush=CreateSolidBrush(MINT);
    WNDCLASSEXW wc; memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc; wc.lpfnWndProc = wndproc; wc.hInstance = inst;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1)); wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursor(0, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"Z5PixelShiftMerge";
    RegisterClassExW(&wc);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    HWND h = CreateWindowExW(WS_EX_ACCEPTFILES, wc.lpszClassName, T[S_TITLE], WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             CW_USEDEFAULT, CW_USEDEFAULT, min(S(1150),work.right-work.left),
                             min(S(700),work.bottom-work.top), 0, 0, inst, 0);
    /* command line: paths to add (e.g. a folder dropped on the exe icon) */
    int argc = 0;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; argv && i < argc; ++i) add_path(argv[i]);
    if (argv) LocalFree(argv);
    if (g_nwpaths) rescan();
    ShowWindow(h, show);
    UpdateWindow(h);
    MSG m;
    while (GetMessageW(&m, 0, 0, 0) > 0) {
        if (!IsDialogMessageW(h, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    DeleteObject(g_font); DeleteObject(title_font); DeleteObject(label_font); DeleteObject(small_font);
    DeleteObject(lilac_brush); DeleteObject(mint_brush);
    CoUninitialize();
    return 0;
}
