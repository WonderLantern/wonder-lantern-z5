/* Native Win32 view. All coordinates are logical pixels at 96 DPI. */
#include <uxtheme.h>
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "msimg32.lib")
#define SIDE RGB(246,251,255)
#define PAPER RGB(237,246,255)
#define INK RGB(32,76,117)
#define MUTED RGB(82,115,146)
#define LINE RGB(198,221,241)
#define BLUE RGB(43,118,230)
#define WHITE RGB(255,255,255)
#define LILAC RGB(246,244,255)
#define MINT RGB(244,253,253)
#define TXT(c,e) (T == ZH ? L##c : L##e)
static HFONT title_font, label_font, small_font;
static HBRUSH lilac_brush, mint_brush;
static RECT queue, formats, destination, footer;
static HIMAGELIST spacing;

static HFONT font(int height, int weight)
{
    return CreateFontW(-S(height),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
}

static void box(HDC dc, RECT r, int radius, COLORREF fill, COLORREF edge)
{
    HGDIOBJ p = SelectObject(dc,GetStockObject(DC_PEN)), b = SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCPenColor(dc,edge);
    SetDCBrushColor(dc,fill);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,S(2*radius),S(2*radius));
    SelectObject(dc,b);
    SelectObject(dc,p);
}

static void text(HDC dc, RECT r, const wchar_t *s, HFONT f, COLORREF color, UINT align)
{
    HGDIOBJ old = SelectObject(dc,f);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,color);
    DrawTextW(dc,s,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS|align);
    SelectObject(dc,old);
}

static void label(HDC dc, int x, int y, int width, int height, const wchar_t *s, HFONT f, COLORREF color)
{
    RECT r = {x,y,x+width,y+height};
    text(dc,r,s,f,color,DT_LEFT);
}

static void gradient(HDC dc, RECT r, int radius, COLORREF from, COLORREF to)
{
    int saved = SaveDC(dc);
    HRGN region = CreateRoundRectRgn(r.left,r.top,r.right+1,r.bottom+1,S(radius*2),S(radius*2));
    ExtSelectClipRgn(dc,region,RGN_AND);
    TRIVERTEX v[2] = {{r.left,r.top,GetRValue(from)<<8,GetGValue(from)<<8,GetBValue(from)<<8,0},
                      {r.right,r.bottom,GetRValue(to)<<8,GetGValue(to)<<8,GetBValue(to)<<8,0}};
    GRADIENT_RECT band = {0,1};
    GradientFill(dc,v,2,&band,1,GRADIENT_FILL_RECT_V);
    RestoreDC(dc,saved);
    DeleteObject(region);
}

/* A stack of offset frames, repeated in the empty queue. */
static void frames(HDC dc, int x, int y, int size)
{
    int u = S(size);
    RECT r = {x,y,x+u,y+u*3/4};
    box(dc,r,6,RGB(190,221,255),RGB(143,195,247));
    OffsetRect(&r,u/8,u/8);
    box(dc,r,6,WHITE,RGB(126,182,245));
    OffsetRect(&r,u/8,u/8);
    box(dc,r,6,RGB(58,141,242),BLUE);
    x=r.left; y=r.top;
    POINT hills[]={{x+u/10,y+u*3/5},{x+u*7/20,y+u/3},{x+u/2,y+u*9/20},
        {x+u*13/20,y+u/4},{x+u*9/10,y+u*3/5}};
    HGDIOBJ p=SelectObject(dc,GetStockObject(NULL_PEN)), b=SelectObject(dc,GetStockObject(WHITE_BRUSH));
    Polygon(dc,hills,5);
    Ellipse(dc,x+u/6,y+u/7,x+u/3,y+u*3/10);
    SelectObject(dc,b); SelectObject(dc,p);
}

static void background(HDC dc, RECT r)
{
    int x=queue.left+S(20);
    gradient(dc,r,0,RGB(225,240,255),RGB(242,248,255));
    int rail=queue.left-S(20);
    RECT side={0,0,rail,r.bottom};
    box(dc,side,0,SIDE,LINE);
    frames(dc,S(15),S(25),30);
    label(dc,S(63),S(20),rail-S(64),S(38),L"Z5",title_font,INK);
    label(dc,S(15),r.bottom-S(52),rail-S(18),S(26),L"Pixel Shift",small_font,MUTED);
    label(dc,queue.left,S(10),r.right-queue.left-S(380),S(38),
          g_raw ? TXT("输出为 DNG","Export DNG") : TXT("像素合成","Pixel Shift Merge"),title_font,INK);
    label(dc,queue.left+S(1),S(48),r.right-queue.left-S(380),S(22),
          g_raw ? TXT("单张 NEF 转 DNG  ·  保留原始像素","Individual NEF to mosaic DNG") : T[S_ABOUT],small_font,MUTED);
    box(dc,queue,14,WHITE,LINE);
    box(dc,formats,14,LILAC,RGB(213,203,242));
    box(dc,destination,14,MINT,RGB(181,223,227));
    box(dc,footer,14,WHITE,LINE);
    label(dc,x,queue.top+S(10),S(130),S(28),g_raw ? TXT("单张输出","RAW files") : TXT("照片分组","Photo sets"),label_font,INK);
    wchar_t count[48];
    swprintf(count,48,g_raw ? TXT("%d 张照片   /   %d 张可选","%d photos   /   %d eligible") : TXT("%d 张照片   /   %d 组","%d photos   /   %d sets"),g_nfiles,g_ngroups);
    label(dc,x+S(118),queue.top+S(11),S(260),S(28),count,small_font,MUTED);
    if (!g_raw) label(dc,queue.right-S(250),queue.top+S(10),S(122),S(28),T[S_PER_SET],g_font,MUTED);
    label(dc,x,formats.top+S(9),S(170),S(28),T[S_FORMATS],label_font,INK);
    if (g_raw) {
        label(dc,x,formats.top+S(42),formats.right-x-S(8),S(26),TXT("每张 NEF 单独输出为 DNG","One mosaic DNG per NEF"),g_font,INK);
        label(dc,x,formats.top+S(76),formats.right-x-S(8),S(25),TXT("保留原片  ·  无需凑齐一组  ·  约 49 MB / 张","Originals kept  ·  ~49 MB per file"),small_font,MUTED);
    }
    label(dc,destination.left+S(20),formats.top+S(9),S(200),S(28),T[S_SAVE_TO],label_font,INK);
    RECT field={destination.left+S(19),formats.top+S(78),destination.right-S(116),formats.top+S(112)};
    box(dc,field,7,WHITE,RGB(180,211,229));
}

static void draw_action(DRAWITEMSTRUCT *d)
{
    int id=d->CtlID, primary=id==ID_START, off=d->itemState&ODS_DISABLED, down=d->itemState&ODS_SELECTED;
    int hover=SendMessageW(d->hwndItem,BM_GETSTATE,0,0)&BST_HOT;
    HDC dc=d->hDC;
    RECT r=d->rcItem;
    wchar_t s[100]; GetWindowTextW(d->hwndItem,s,100);
    int nav=id==ID_MERGE || id==ID_RAW;
    if (nav) primary=(id==ID_RAW)==g_raw;
    COLORREF bg=nav?SIDE:id==ID_BROWSE?MINT:id>=ID_START?WHITE:RGB(227,241,255);
    SetDCBrushColor(dc,bg);
    FillRect(dc,&r,GetStockObject(DC_BRUSH));
    COLORREF color=INK;
    if (nav && !primary && !hover && !down) {
        color=off?MUTED:INK;
    } else if (off && !nav) {
        box(dc,r,9,RGB(243,247,251),RGB(218,231,243));
        color=RGB(139,161,180);
    } else if (primary) {
        gradient(dc,r,9,down?RGB(34,102,212):hover?RGB(69,158,255):RGB(54,140,243),
                 down?RGB(27,83,188):RGB(36,105,224));
        color=WHITE;
    } else {
        box(dc,r,9,down?RGB(199,227,255):hover?RGB(220,238,255):RGB(246,251,255),
            hover?RGB(108,174,236):RGB(179,210,237));
        if(id==ID_STOP) color=RGB(197,61,85);
    }
    text(dc,r,s,primary?label_font:g_font,color,DT_CENTER);
    if ((d->itemState&ODS_FOCUS) && !(d->itemState&ODS_NOFOCUSRECT)) {
        InflateRect(&r,-S(4),-S(4)); DrawFocusRect(dc,&r);
    }
}

/* The header sends its drawing notifications to the list, not the top-level window. */
static LRESULT CALLBACK list_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data)
{
    if(msg==WM_NOTIFY && ((NMHDR*)lp)->code==NM_CUSTOMDRAW &&
       ((NMHDR*)lp)->hwndFrom==ListView_GetHeader(h)) {
        NMCUSTOMDRAW *cd=(NMCUSTOMDRAW*)lp;
        if(cd->dwDrawStage==CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
        if(cd->dwDrawStage==CDDS_ITEMPREPAINT && cd->dwItemSpec<5) {
            RECT r=cd->rc;
            SetDCBrushColor(cd->hdc,RGB(234,244,255));
            FillRect(cd->hdc,&r,GetStockObject(DC_BRUSH));
            r.left+=S(4);
            text(cd->hdc,r,T[S_COL_NO+cd->dwItemSpec],small_font,MUTED,DT_LEFT);
            return CDRF_SKIPDEFAULT;
        }
    }
    return DefSubclassProc(h,msg,wp,lp);
}

static LRESULT list_draw(NMLVCUSTOMDRAW *draw)
{
    NMCUSTOMDRAW *cd=&draw->nmcd;
    switch(cd->dwDrawStage) {
    case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW|CDRF_NOTIFYPOSTPAINT;
    case CDDS_ITEMPREPAINT:
        draw->clrText=INK;
        draw->clrTextBk=(cd->dwItemSpec&1)?RGB(245,250,255):WHITE;
        return CDRF_NOTIFYSUBITEMDRAW;
    case CDDS_ITEMPREPAINT|CDDS_SUBITEM:
        if(draw->iSubItem==4 && cd->dwItemSpec<(DWORD_PTR)g_ngroups)
            draw->clrText=g_groups[cd->dwItemSpec].ok?BLUE:RGB(175,83,47);
        return CDRF_DODEFAULT;
    case CDDS_POSTPAINT:
        if(!g_ngroups) {
            RECT r,header;
            GetClientRect(g_list,&r);
            GetClientRect(ListView_GetHeader(g_list),&header);
            int h=r.bottom-header.bottom, mid=header.bottom+h/2;
            if(h>S(120)) frames(cd->hdc,r.right/2-S(29),mid-S(55),46);
            int y=h>S(120)?mid+S(1):mid-S(24);
            r.top=y; r.bottom=y+S(26);
            text(cd->hdc,r,T[S_HINT],label_font,INK,DT_CENTER);
            OffsetRect(&r,0,S(27));
            text(cd->hdc,r,TXT("支持整个 DCIM 文件夹  ·  14 位无压缩 NEF","DCIM folders accepted  ·  14-bit uncompressed NEF"),
                 small_font,MUTED,DT_CENTER);
        }
        break;
    }
    return CDRF_DODEFAULT;
}

static void place(int id,int x,int y,int w,int h)
{
    MoveWindow(GetDlgItem(g_wnd,id),x,y,w,h,TRUE);
}

static void layout(void)
{
    RECT r; GetClientRect(g_wnd,&r);
    int rail=min(S(174),max(S(116),r.right-S(850)));
    int m=rail+S(20), gap=S(14), right=r.right-S(20), split=(m+right)/2-S(32), y=r.bottom-S(236);
    place(ID_MERGE,S(10),S(84),rail-S(20),S(44));
    place(ID_RAW,S(10),S(136),rail-S(20),S(44));
    queue=(RECT){m,S(84),right,y-gap};
    formats=(RECT){m,y,split,y+S(128)};
    destination=(RECT){split+gap,y,right,formats.bottom};
    footer=(RECT){m,formats.bottom+gap,right,r.bottom-S(20)};
    place(ID_ADD_DIR,right-S(340),S(24),S(126),S(38));
    place(ID_ADD_FILES,right-S(204),S(24),S(116),S(38));
    place(ID_CLEAR,right-S(78),S(24),S(78),S(38));
    place(ID_PERSET,right-S(123),queue.top+S(11),S(104),S(180));
    int w=right-m-S(36);
    place(ID_LIST,m+S(18),queue.top+S(51),w,queue.bottom-queue.top-S(65));
    int cw=w-S(62+82+130+225)-GetSystemMetrics(SM_CXVSCROLL);
    ListView_SetColumnWidth(g_list,0,S(62));
    ListView_SetColumnWidth(g_list,1,cw);
    ListView_SetColumnWidth(g_list,2,S(82));
    ListView_SetColumnWidth(g_list,3,S(130));
    ListView_SetColumnWidth(g_list,4,S(225));
    int x=m+S(21);
    place(ID_DNG,x,y+S(42),split-x-S(10),S(23));
    place(ID_JPG,x,y+S(68),split-x-S(10),S(23));
    place(ID_TIF,x,y+S(94),split-x-S(10),S(23));
    x=destination.left+S(20);
    place(ID_SAME,x,y+S(42),S(187),S(24));
    place(ID_OTHER,x+S(192),y+S(42),right-x-S(200),S(24));
    place(ID_OUTDIR,x+S(9),y+S(85),right-x-S(134),S(22));
    place(ID_BROWSE,right-S(106),y+S(78),S(87),S(34));
    y=footer.top;
    place(ID_STATUS,m+S(20),y+S(11),right-m-S(516),S(25));
    place(ID_PROGRESS,m+S(20),y+S(45),right-m-S(516),S(7));
    place(ID_OPEN,right-S(465),y+S(16),S(176),S(42));
    place(ID_STOP,right-S(278),y+S(16),S(88),S(42));
    place(ID_START,right-S(179),y+S(16),S(160),S(42));
    InvalidateRect(g_wnd,NULL,FALSE);
}
