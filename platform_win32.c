/* platform_win32.c —— 用 Windows 自带的 GDI 实现 platform.h。
 *
 * 为什么不用 raylib / SDL2？
 * 因为组里每个人的电脑都要能直接编译。Win32 是 Windows 自带的，
 * 只需要 gcc + -lgdi32，不用装任何库、不用配环境变量、交作业不用带 DLL。
 *
 * 这个文件是"可以被替换的"：游戏逻辑完全不依赖它。
 */
#include "platform.h"

#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static HWND      g_hwnd    = NULL;
static HDC       g_mem     = NULL;   /* 后备缓冲 DC */
static HBITMAP   g_bmp     = NULL;
static HBITMAP   g_old_bmp = NULL;
static int       g_w = 0, g_h = 0;
static volatile int g_running = 1;

/* 上一帧的按键状态，用来算"刚按下"这种边沿信号 */
static int g_prev_jump = 0, g_prev_restart = 0, g_prev_pause = 0;

static LARGE_INTEGER g_freq, g_t0;

static HFONT g_font     = NULL;
static int   g_font_size = 0;

/* ------------------------------------------------------------------ */
/* 内部工具                                                            */
/* ------------------------------------------------------------------ */
static COLORREF to_ref(uint32_t c)
{
    return RGB((BYTE)((c >> 16) & 0xFF), (BYTE)((c >> 8) & 0xFF), (BYTE)(c & 0xFF));
}

static void release_font(void)
{
    if (g_font) { DeleteObject(g_font); g_font = NULL; g_font_size = 0; }
}

static void ensure_font(int px)
{
    if (g_font && g_font_size == px) return;
    release_font();
    /* Microsoft YaHei 同时有中文和西文，避免出现方块 */
    g_font = CreateFontA(-px, 0, 0, 0, FW_BOLD, 0, 0, 0,
                         DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                         CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                         "Microsoft YaHei");
    g_font_size = px;
}

static LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        g_running = 0;
        PostQuitMessage(0);
        return 0;
    case WM_ERASEBKGND:      /* 我们自己贴图，不需要系统擦背景 */
        return 1;
    default:
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* ------------------------------------------------------------------ */
/* 窗口与生命周期                                                      */
/* ------------------------------------------------------------------ */
int platform_open(const char *title, int w, int h)
{
    static const wchar_t CLASS_NAME[] = L"dsh_platformer_wnd";
    WNDCLASSW wc;
    RECT      rc;
    DWORD     style = WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX;
    HDC       wnd_dc;
    wchar_t   wtitle[256];

    memset(&wc, 0, sizeof wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = wnd_proc;
    wc.hInstance     = GetModuleHandleW(NULL);
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = CLASS_NAME;
    if (!RegisterClassW(&wc)) return 0;

    /* 让"客户区"正好是 w x h（不含标题栏和边框） */
    rc.left = 0; rc.top = 0; rc.right = w; rc.bottom = h;
    AdjustWindowRect(&rc, style, FALSE);

    /* 标题是 UTF-8，转成宽字符交给系统，中文标题才不会乱码 */
    MultiByteToWideChar(CP_UTF8, 0, title, -1, wtitle, 256);

    g_hwnd = CreateWindowExW(0, CLASS_NAME, wtitle, style,
                             CW_USEDEFAULT, CW_USEDEFAULT,
                             rc.right - rc.left, rc.bottom - rc.top,
                             NULL, NULL, wc.hInstance, NULL);
    if (!g_hwnd) return 0;

    g_w = w;
    g_h = h;

    /* 建后备缓冲：所有绘制先画到内存里，再一次性贴到窗口 */
    wnd_dc = GetDC(g_hwnd);
    g_mem  = CreateCompatibleDC(wnd_dc);
    g_bmp  = CreateCompatibleBitmap(wnd_dc, w, h);
    if (g_mem && g_bmp) g_old_bmp = (HBITMAP)SelectObject(g_mem, g_bmp);
    ReleaseDC(g_hwnd, wnd_dc);

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_t0);
    timeBeginPeriod(1);          /* 让 Sleep(1) 真的只睡 1ms 左右 */
    g_running = 1;
    return 1;
}

void platform_close(void)
{
    release_font();
    if (g_mem) {
        if (g_old_bmp) SelectObject(g_mem, g_old_bmp);
        DeleteDC(g_mem);
        g_mem = NULL;
    }
    if (g_bmp) { DeleteObject(g_bmp); g_bmp = NULL; }
    timeEndPeriod(1);
}

/* ------------------------------------------------------------------ */
/* 消息与输入                                                          */
/* ------------------------------------------------------------------ */
#define KEY_DOWN(vk) ((GetKeyState(vk) & 0x8000) != 0)

int platform_poll(Input *in)
{
    MSG msg;
    int jump;

    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) return 0;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (!g_running) return 0;
    if (KEY_DOWN(VK_ESCAPE)) return 0;

    memset(in, 0, sizeof *in);

    in->left  = KEY_DOWN(VK_LEFT)  || KEY_DOWN('A');
    in->right = KEY_DOWN(VK_RIGHT) || KEY_DOWN('D');

    jump = KEY_DOWN(VK_SPACE) || KEY_DOWN(VK_UP) || KEY_DOWN('W');
    in->jump         = jump;
    in->jump_pressed = jump && !g_prev_jump;
    g_prev_jump      = jump;

    {
        int r = KEY_DOWN('R');
        int p = KEY_DOWN('P');
        in->restart  = r && !g_prev_restart;
        in->pause    = p && !g_prev_pause;
        g_prev_restart = r;
        g_prev_pause   = p;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* 绘制                                                                */
/* ------------------------------------------------------------------ */
void platform_begin_frame(void)
{
    if (!g_mem) return;
    /* 每帧先刷成深色底，避免上一帧残留 */
    {
        RECT r;
        r.left = 0; r.top = 0; r.right = g_w; r.bottom = g_h;
        {
            HGDIOBJ ob = SelectObject(g_mem, GetStockObject(DC_BRUSH));
            SetDCBrushColor(g_mem, RGB(10, 12, 16));
            FillRect(g_mem, &r, GetStockObject(DC_BRUSH));
            SelectObject(g_mem, ob);
        }
    }
}

void platform_end_frame(void)
{
    HDC wnd_dc;
    if (!g_mem || !g_hwnd) return;
    wnd_dc = GetDC(g_hwnd);
    BitBlt(wnd_dc, 0, 0, g_w, g_h, g_mem, 0, 0, SRCCOPY);
    ReleaseDC(g_hwnd, wnd_dc);
}

void draw_rect(float x, float y, float w, float h, uint32_t color)
{
    RECT    r;
    HGDIOBJ ob;
    if (!g_mem) return;

    r.left   = (LONG)x;
    r.top    = (LONG)y;
    r.right  = (LONG)(x + w + 0.5f);
    r.bottom = (LONG)(y + h + 0.5f);

    ob = SelectObject(g_mem, GetStockObject(DC_BRUSH));
    SetDCBrushColor(g_mem, to_ref(color));
    FillRect(g_mem, &r, GetStockObject(DC_BRUSH));
    SelectObject(g_mem, ob);
}

void draw_rect_outline(float x, float y, float w, float h, uint32_t color, float thickness)
{
    HPEN    pen, old_pen;
    HGDIOBJ ob;
    if (!g_mem) return;

    pen = CreatePen(PS_SOLID, (int)(thickness < 1.0f ? 1.0f : thickness), to_ref(color));
    old_pen = (HPEN)SelectObject(g_mem, pen);
    ob      = SelectObject(g_mem, GetStockObject(NULL_BRUSH));
    Rectangle(g_mem, (int)x, (int)y, (int)(x + w), (int)(y + h));
    SelectObject(g_mem, ob);
    SelectObject(g_mem, old_pen);
    DeleteObject(pen);
}

void draw_triangle(float x1, float y1, float x2, float y2,
                   float x3, float y3, uint32_t color)
{
    POINT   p[3];
    HGDIOBJ ob, op;
    if (!g_mem) return;

    p[0].x = (LONG)x1; p[0].y = (LONG)y1;
    p[1].x = (LONG)x2; p[1].y = (LONG)y2;
    p[2].x = (LONG)x3; p[2].y = (LONG)y3;

    ob = SelectObject(g_mem, GetStockObject(DC_BRUSH));
    op = SelectObject(g_mem, GetStockObject(NULL_PEN));
    SetDCBrushColor(g_mem, to_ref(color));
    Polygon(g_mem, p, 3);
    SelectObject(g_mem, ob);
    SelectObject(g_mem, op);
}

void draw_text(float x, float y, const char *text, uint32_t color, int pixel_size)
{
    wchar_t buf[512];
    int     n;
    HGDIOBJ old_font;

    if (!g_mem || !text) return;
    ensure_font(pixel_size < 8 ? 8 : pixel_size);
    if (!g_font) return;

    /* 游戏代码里的字符串是 UTF-8，转成宽字符再画，中文才不会乱码 */
    n = MultiByteToWideChar(CP_UTF8, 0, text, -1, buf, 512);
    if (n <= 1) return;

    old_font = SelectObject(g_mem, g_font);
    SetBkMode(g_mem, TRANSPARENT);
    SetTextColor(g_mem, to_ref(color));
    TextOutW(g_mem, (int)x, (int)y, buf, n - 1);
    SelectObject(g_mem, old_font);
}

/* ------------------------------------------------------------------ */
/* 离屏渲染与存图（用于出报告截图，不依赖窗口能否显示）                */
/* ------------------------------------------------------------------ */
int platform_open_offscreen(int w, int h)
{
    HDC         screen_dc = GetDC(NULL);
    if (!screen_dc) return 0;

    g_mem = CreateCompatibleDC(screen_dc);
    g_bmp = CreateCompatibleBitmap(screen_dc, w, h);
    if (g_mem && g_bmp) g_old_bmp = (HBITMAP)SelectObject(g_mem, g_bmp);
    ReleaseDC(NULL, screen_dc);

    g_w = w;
    g_h = h;

    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_t0);
    return (g_mem && g_bmp) ? 1 : 0;
}

int platform_save_bmp(const char *path)
{
    BITMAPINFOHEADER bi;
    BITMAPFILEHEADER bf;
    unsigned char   *bits;
    FILE            *f;
    int              stride, imagesize;

    if (!g_mem || !g_bmp || !path) return 0;

    memset(&bi, 0, sizeof bi);
    bi.biSize        = sizeof bi;
    bi.biWidth       = g_w;
    bi.biHeight      = g_h;              /* 正数 = 自下而上，正是 BMP 要的顺序 */
    bi.biPlanes      = 1;
    bi.biBitCount    = 24;
    bi.biCompression = BI_RGB;

    stride    = ((g_w * 3 + 3) / 4) * 4; /* 每行按 4 字节对齐 */
    imagesize = stride * g_h;
    bi.biSizeImage = imagesize;

    bits = (unsigned char *)malloc((size_t)imagesize);
    if (!bits) return 0;
    if (GetDIBits(g_mem, g_bmp, 0, (UINT)g_h, bits,
                  (BITMAPINFO *)&bi, DIB_RGB_COLORS) == 0) {
        free(bits);
        return 0;
    }

    memset(&bf, 0, sizeof bf);
    bf.bfType    = 0x4D42;               /* 'BM' */
    bf.bfOffBits = (DWORD)(sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER));
    bf.bfSize    = bf.bfOffBits + (DWORD)imagesize;

    f = fopen(path, "wb");
    if (!f) { free(bits); return 0; }
    fwrite(&bf, sizeof bf, 1, f);
    fwrite(&bi, sizeof bi, 1, f);
    fwrite(bits, 1, (size_t)imagesize, f);
    fclose(f);
    free(bits);
    return 1;
}

/* ------------------------------------------------------------------ */
/* 时间                                                                */
/* ------------------------------------------------------------------ */
double platform_time(void)
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (double)(now.QuadPart - g_t0.QuadPart) / (double)g_freq.QuadPart;
}

void platform_sleep_ms(int ms)
{
    if (ms > 0) Sleep((DWORD)ms);
}
