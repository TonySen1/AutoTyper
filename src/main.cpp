// ============================================================
//  AutoTyper - 单文件 Win32 自动键入工具
//  用 SendInput(KEYEVENTF_UNICODE) 逐字发送，不依赖剪贴板，
//  适用于 VMware / VirtualBox / Hyper-V / RDP / 远控等禁用粘贴的场景。
// ============================================================
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <objidl.h>
#include <cwctype>

#include <algorithm>
#include <atomic>
#include <string>
#include <thread>
#include <vector>
#include <cstdio>

namespace Gdiplus {
    using std::min;
    using std::max;
}
#include <gdiplus.h>

#include "textfmt.h"
#include "typing.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "gdiplus.lib")

// ---------------- 资源 ID ----------------
#define IDR_FONT_ROUNDED 101

// ---------------- 控件 ID ----------------
#define IDC_HINT          1001
#define IDC_EDIT          1002
#define IDC_SPEED_LBL     1003
#define IDC_SPEED         1004
#define IDC_CD_LBL        1005
#define IDC_CD            1006
#define IDC_CHK_ENGLISH   1007
#define IDC_CHK_RESTORE   1008
#define IDC_BTN_LOAD      1009
#define IDC_BTN_CLEAR     1010
#define IDC_BTN_START     1011
#define IDC_BTN_STOP      1012
#define IDC_STATUS        1013
#define IDC_BTN_SETTINGS  1014
#define IDC_REPO          1016
#define IDC_CHK_HUMANIZE  1017
#define IDC_CHK_ENTER     1018
#define IDC_BTN_TOPMOST   1019
#define IDC_BTN_THEME     1020

// 设置窗口内控件
#define IDC_LBL_START     2001
#define IDC_LBL_STOP      2002
#define IDC_BOX_START     2003
#define IDC_BOX_STOP      2004
#define IDC_BTN_DEFAULT   2005
#define IDC_SET_TIP       2006

#define TIMER_COUNTDOWN   1
#define TIMER_SELFTEST    2
#define TIMER_SELFTEST2   3

#define WM_APP_DONE       (WM_APP + 1)

static const wchar_t* kMainClass  = L"AutoTyperMainWnd";
static const wchar_t* kCountClass = L"AutoTyperCountWnd";
static const wchar_t* kSetClass   = L"AutoTyperSettingsWnd";

// ---------------- 全局状态 ----------------
static HINSTANCE g_hInst = nullptr;

static HWND g_hMain = nullptr;
static HWND g_hHint = nullptr;
static HWND g_hEdit = nullptr;
static HWND g_hSpeedLbl = nullptr;
static HWND g_hSpeed = nullptr;
static HWND g_hCdLbl = nullptr;
static HWND g_hCd = nullptr;
static HWND g_hChkEnglish = nullptr;
static HWND g_hChkRestore = nullptr;
static HWND g_hChkEnter = nullptr;
static HWND g_hBtnLoad = nullptr;
static HWND g_hBtnClear = nullptr;
static HWND g_hBtnStart = nullptr;
static HWND g_hBtnStop = nullptr;
static HWND g_hBtnSettings = nullptr;
static HWND g_hBtnTopmost = nullptr;
static HWND g_hBtnTheme = nullptr;
static HWND g_hRepo = nullptr;
static bool g_verHot = false;
static const wchar_t* kRepoUrl = L"https://github.com/TonySen1/AutoTyper";
// 毛玻璃为默认效果，不再提供开关

static HWND g_hStatus = nullptr;
static HWND g_hCountdown = nullptr;

static ULONG_PTR g_gdipToken = 0;

static HANDLE g_hEmbeddedFont   = nullptr;
static bool   g_hasEmbeddedFont = false;
static const wchar_t* kAppFontFace = L"Resource Han Rounded CN Medium";

static HFONT g_font           = nullptr;   // 正文 / 按钮
static HFONT g_fontTitle      = nullptr;   // 顶部主标题
static HFONT g_fontMedium     = nullptr;   // 卡片标题 / 主按钮
static HFONT g_fontSmall      = nullptr;   // 次要提示 / 状态栏 / 胶囊
static HFONT g_fontBadge      = nullptr;   // 快捷键键帽徽章
static HFONT g_fontEdit       = nullptr;   // 主编辑区文字
static HFONT g_fontNum        = nullptr;   // 数值输入框
static HFONT g_fontUnit       = nullptr;   // 数值单位后缀 (ms / s)
static HFONT g_countFont      = nullptr;
static HFONT g_countFontSmall = nullptr;
static HFONT g_countFontSub   = nullptr;

enum UiStatusKind {
    ST_IDLE = 0,
    ST_COUNTDOWN,
    ST_RUNNING,
    ST_SUCCESS,
    ST_WARN,
    ST_ERROR
};
static UiStatusKind g_statusKind = ST_IDLE;

static int  g_dpi = 96;
static int  g_settingsDpi = 96;
static int  g_countdownLeft  = 0;
static int  g_countdownTotal = 0;
static int  g_charCount      = 0;
static int  g_lineCount      = 0;

// 主窗口共享布局矩形（绘制与 Layout 共用，保证像素级对齐）
struct MainLayoutRects {
    RECT rcTopBar{};
    RECT rcHintCard{};
    RECT rcEditorCard{};
    RECT rcEditorHeader{};
    RECT rcEditScroll{};
    RECT rcCtrlCard{};
    RECT rcSpeedPill{};
    RECT rcCdPill{};
    RECT rcSpeedBox{};
    RECT rcCdBox{};
    RECT rcStatusDot{};
    int  ctrlDividerY = 0;
};
static MainLayoutRects g_layout{};

// 自定义编辑器滚动条状态
static bool g_sbHover       = false;
static bool g_sbDragging    = false;
static int  g_sbDragOffsetY = 0;
static int  g_sbLastFirst   = -1;
static int  g_sbLastTotal   = -1;

// 设置窗口共享布局矩形
struct SettingsLayoutRects {
    RECT rcHotkeyCard{};
    RECT rcBoxStart{};
    RECT rcBoxStop{};
    RECT rcTipBox{};
    RECT rcAdvCard{};
};
static SettingsLayoutRects g_setLayout{};
static HFONT g_setFont       = nullptr;
static HFONT g_setFontMedium = nullptr;
static HFONT g_setFontSmall  = nullptr;
static HFONT g_setFontMono   = nullptr;

static std::atomic<bool> g_stop{ false };
static std::atomic<bool> g_running{ false };
static std::thread g_worker;
static std::wstring g_pending;
static bool g_restoreAfter = false;

static bool g_selftest = false;
static std::wstring g_testExpected;

// ---------------- 快捷键配置 ----------------
struct Hotkey {
    UINT mods = 0;
    UINT vk = 0;
};

static Hotkey g_hkStart{ 0, VK_F9 };    // 默认单键 F9
static Hotkey g_hkStop { 0, VK_F10 };   // 默认单键 F10
static bool   g_hkStartOK = false;
static bool   g_hkStopOK  = false;

// 设置窗口
static HWND g_hSettings = nullptr;
static HWND g_hBoxStart = nullptr;
static HWND g_hBoxStop = nullptr;
static Hotkey g_capStart{};
static Hotkey g_capStop{};
static int    g_captureTarget = 0;   // 0=无 1=开始 2=停止

static int S(int v) { return MulDiv(v, g_dpi, 96); }

// 前置声明：绘制辅助
static bool IsTypingActive();
static void UpdateHeaderCharStats();
static void ApplyLiveTheme(HWND hWnd);
static void ApplyTopmost(HWND hWnd);
static void SyncEditScrollbar(bool force = false);
static void ScrollEditByLines(int deltaLines);

// 前置声明（定义在后面，供上方函数调用）
static std::wstring HotkeyToString(const Hotkey& hk);
static bool ParseHotkey(const std::wstring& text, Hotkey& out);


// ============================================================
//  文本编解码：实现在 textfmt.cpp，行为与 v1.0.0 一致
// ============================================================
using at::ReadTextFile;

// ============================================================
//  键鼠注入：实现在 typing.cpp
// ============================================================
static at::TypingOptions g_typeOpts;

// GUI 参数的持久化值（created 时套用到控件，改动时落盘）
static int  g_uiIntervalMs   = 8;
static int  g_uiCountdownSec = 3;
static bool g_uiEnglish      = true;
static bool g_uiRestoreAfter = true;
static bool g_uiEnterAfter = false;
static at::TypingReport TypingWorker(const std::wstring& text,
                                     const at::TypingOptions& opts)
{
    return at::TypeText(text, opts, &g_stop);
}

// ============================================================
//  UI 辅助
// ============================================================
static void SetStatus(const wchar_t* msg, UiStatusKind kind = ST_IDLE)
{
    g_statusKind = kind;
    if (g_hStatus) {
        SetWindowTextW(g_hStatus, msg);
        InvalidateRect(g_hStatus, nullptr, TRUE);
    }
    if (g_hMain && g_layout.rcStatusDot.right > g_layout.rcStatusDot.left) {
        RECT r = g_layout.rcStatusDot;
        InflateRect(&r, S(4), S(4));
        InvalidateRect(g_hMain, &r, FALSE);
    }
}

static bool IsTypingActive()
{
    return g_running.load() || g_countdownLeft > 0;
}

static void RefreshActionButtons()
{
    if (g_hBtnStart) InvalidateRect(g_hBtnStart, nullptr, FALSE);
    if (g_hBtnStop)  InvalidateRect(g_hBtnStop,  nullptr, FALSE);
}

static std::wstring ReadEdit(HWND h)
{
    int len = GetWindowTextLengthW(h);
    if (len <= 0) return L"";
    std::wstring buf((size_t)len + 1, L'\0');
    int got = GetWindowTextW(h, &buf[0], len + 1);
    if (got <= 0) return L"";
    buf.resize((size_t)got);
    return buf;
}

static int ReadInt(HWND h, int defVal, int lo, int hi)
{
    std::wstring s = ReadEdit(h);
    if (s.empty()) return defVal;
    wchar_t* end = nullptr;
    long v = wcstol(s.c_str(), &end, 10);
    if (end == s.c_str()) return defVal;
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    return (int)v;
}

static int GetSpeedMs()      { return ReadInt(g_hSpeed, 8, 0, 1000); }
static int GetCountdownSec() { return ReadInt(g_hCd, 3, 0, 30); }

static bool IsChecked(HWND h)
{
    if (!h) return false;
    return (GetPropW(h, L"AutoTyperChecked") != nullptr);
}

static void SetChecked(HWND h, bool on)
{
    if (!h) return;
    SetPropW(h, L"AutoTyperChecked", on ? (HANDLE)1 : nullptr);
    InvalidateRect(h, nullptr, TRUE);
}

static void ToggleChecked(HWND h)
{
    if (!h) return;
    SetChecked(h, !IsChecked(h));
}

static void LoadEmbeddedFont()
{
    if (g_hEmbeddedFont) return;
    HRSRC hRes = FindResourceW(g_hInst, MAKEINTRESOURCEW(IDR_FONT_ROUNDED), RT_RCDATA);
    if (!hRes) return;
    HGLOBAL hMem = LoadResource(g_hInst, hRes);
    if (!hMem) return;
    DWORD sz = SizeofResource(g_hInst, hRes);
    void* ptr = LockResource(hMem);
    if (!ptr || sz == 0) return;
    DWORD count = 0;
    g_hEmbeddedFont = AddFontMemResourceEx(ptr, sz, nullptr, &count);
    g_hasEmbeddedFont = (g_hEmbeddedFont != nullptr && count > 0);
}

static void UnloadEmbeddedFont()
{
    if (g_hEmbeddedFont) {
        RemoveFontMemResourceEx(g_hEmbeddedFont);
        g_hEmbeddedFont = nullptr;
    }
    g_hasEmbeddedFont = false;
}

static int WindowDpi(HWND hwnd)
{
    using GetDpiFn = UINT (WINAPI*)(HWND);
    static auto getDpi = reinterpret_cast<GetDpiFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
    UINT dpi = getDpi ? getDpi(hwnd) : 0;
    return dpi ? (int)dpi : g_dpi;
}

static void ApplyDpiRect(HWND hwnd, LPARAM lp)
{
    const RECT& r = *reinterpret_cast<const RECT*>(lp);
    SetWindowPos(hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

static HFONT CreateAppFont(int ptTenths, int dpi, int weight, bool fallbackSegoe = false)
{
    const wchar_t* face = g_hasEmbeddedFont
        ? kAppFontFace
        : (fallbackSegoe ? L"Segoe UI" : L"Microsoft YaHei UI");
    // 单一 Medium 字面，避免 GDI 合成粗体。小字号下 ANTIALIASED_QUALITY
    // 可能退回单色光栅化。原生控件和已铺底的兼容位图统一使用 ClearType。
    if (g_hasEmbeddedFont) weight = FW_MEDIUM;
    return CreateFontW(-MulDiv(ptTenths, dpi, 720), 0, 0, 0, weight,
                       FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, face);
}

static void ApplyFont(HWND h)
{
    if (h && g_font) SendMessageW(h, WM_SETFONT, (WPARAM)g_font, TRUE);
}

static void UpdateHotkeyLabels()
{
    if (g_hBtnStart) {
        std::wstring s = L"开始输入";
        if (g_hkStart.vk != 0) s += L"  (" + HotkeyToString(g_hkStart) + L")";
        SetWindowTextW(g_hBtnStart, s.c_str());
    }
    if (g_hBtnStop) {
        std::wstring s = L"停止";
        if (g_hkStop.vk != 0) s += L"  (" + HotkeyToString(g_hkStop) + L")";
        SetWindowTextW(g_hBtnStop, s.c_str());
    }
}

// ============================================================
//  主题（现代 Fluent 浅色 / 深色）
// ============================================================
struct Palette {
    COLORREF bg;            // 窗口画布背景
    COLORREF surface;       // 卡片表面
    COLORREF surfaceSub;    // 次级微底色（提示条 / 徽章）
    COLORREF surfaceHover;  // 控件悬停底色
    COLORREF surfaceDown;   // 控件按下底色
    COLORREF divider;       // 卡片内细分隔线
    COLORREF border;        // 卡片 / 控件边框
    COLORREF borderHover;   // 控件悬停边框
    COLORREF shadow;        // 卡片底部微弱投影线
    COLORREF text;          // 主文本
    COLORREF textSub;       // 次级文本
    COLORREF textDim;       // 弱化文本 / 占位符
    COLORREF editBg;        // 编辑框底色
    COLORREF editText;      // 编辑框文字
    COLORREF accent;        // 主强调色（现代蓝）
    COLORREF accentTop;     // 主按钮渐变顶色
    COLORREF accentHot;     // 主按钮悬停
    COLORREF accentDown;    // 主按钮按下
    COLORREF accentSoft;    // 柔和强调底色（聚焦 / 激活胶囊）
    COLORREF accentBorder;  // 激活胶囊柔和描边
    COLORREF accentText;    // 强调底上文字
    COLORREF danger;        // 活跃危险红（运行中停止按钮）
    COLORREF dangerHot;     // 危险红悬停
    COLORREF dangerSoft;    // 空闲停止按钮悬停淡红底
    COLORREF dangerBorder;  // 空闲停止按钮悬停淡红边
    COLORREF okDot;         // 就绪 / 成功状态点
    COLORREF warnDot;       // 倒计时 / 提示状态点
    COLORREF countBg;       // 倒计时浮窗背景
    COLORREF countBorder;   // 倒计时浮窗描边
    COLORREF countText;     // 倒计时大数字
    COLORREF countSub;      // 倒计时说明文字
};

static const Palette kDark = {
    RGB( 17,  19,  24),   // bg            深曜石画布
    RGB( 24,  27,  34),   // surface       深灰蓝浮层卡片
    RGB( 32,  36,  46),   // surfaceSub    次级微底色（胶囊/内嵌槽）
    RGB( 40,  46,  58),   // surfaceHover  控件悬停底色
    RGB( 49,  56,  71),   // surfaceDown   控件按下底色
    RGB( 38,  43,  54),   // divider       极细分隔线
    RGB( 46,  52,  66),   // border        克制描边
    RGB( 72,  82, 104),   // borderHover   悬停描边
    RGB(  8,  10,  14),   // shadow        深色环境投影
    RGB(241, 245, 249),   // text          雪白主字
    RGB(168, 179, 196),   // textSub       次级灰蓝
    RGB(108, 120, 140),   // textDim       弱化/占位符
    RGB( 24,  27,  34),   // editBg        编辑区底色
    RGB(241, 245, 249),   // editText      编辑区主字
    RGB( 59, 130, 246),   // accent        亮科技蓝
    RGB( 82, 148, 252),   // accentTop     主按钮渐变顶色
    RGB( 96, 165, 250),   // accentHot     主按钮悬停
    RGB( 37,  99, 235),   // accentDown    主按钮按下
    RGB( 26,  41,  68),   // accentSoft    柔和深蓝激活底
    RGB( 52,  86, 148),   // accentBorder  激活胶囊描边
    RGB(255, 255, 255),   // accentText    纯白文字
    RGB(239,  68,  68),   // danger
    RGB(220,  38,  38),   // dangerHot
    RGB( 64,  26,  30),   // dangerSoft
    RGB(148,  46,  50),   // dangerBorder
    RGB( 52, 211, 153),   // okDot
    RGB(251, 191,  36),   // warnDot
    RGB( 15,  23,  42),   // countBg
    RGB( 51,  65,  85),   // countBorder
    RGB(248, 250, 252),   // countText
    RGB(148, 163, 184),   // countSub
};

static const Palette kLight = {
    RGB(246, 247, 250),   // bg            极净浅灰白画布
    RGB(255, 255, 255),   // surface       纯净白卡片
    RGB(241, 243, 248),   // surfaceSub    柔和浅灰蓝内嵌槽
    RGB(235, 239, 246),   // surfaceHover  轻盈悬停态
    RGB(224, 230, 240),   // surfaceDown   按下态
    RGB(238, 241, 246),   // divider       极细分隔线
    RGB(224, 229, 238),   // border        柔和卡片边框
    RGB(186, 196, 212),   // borderHover   悬停边框
    RGB( 15,  23,  42),   // shadow        微弱环境投影基色（低透明）
    RGB( 15,  23,  42),   // text          深石板蓝黑
    RGB( 71,  85, 105),   // textSub       次级文字
    RGB(142, 155, 174),   // textDim       弱化/占位符文字
    RGB(255, 255, 255),   // editBg        纯白编辑区
    RGB( 15,  23,  42),   // editText      主文字
    RGB( 37,  99, 235),   // accent        现代科技蓝
    RGB( 59, 130, 246),   // accentTop     主按钮渐变顶色
    RGB( 29,  78, 216),   // accentHot     悬停深蓝
    RGB( 30,  64, 175),   // accentDown    按下深蓝
    RGB(238, 244, 255),   // accentSoft    柔和淡蓝激活底
    RGB(191, 219, 254),   // accentBorder  激活胶囊淡蓝边
    RGB(255, 255, 255),   // accentText    纯白文字
    RGB(220,  38,  38),   // danger        活跃停止红
    RGB(185,  28,  28),   // dangerHot     停止悬停红
    RGB(254, 242, 242),   // dangerSoft    空闲停止悬停淡红底
    RGB(252, 165, 165),   // dangerBorder  空闲停止悬停柔红边
    RGB( 16, 185, 129),   // okDot         翡翠绿状态灯
    RGB(245, 158,  11),   // warnDot       琥珀黄状态灯
    RGB( 15,  23,  42),   // countBg       午夜蓝倒计时浮窗（高对比）
    RGB( 51,  65,  85),   // countBorder   精致高光边
    RGB(248, 250, 252),   // countText     雪白大数字
    RGB(148, 163, 184),   // countSub      浅灰说明
};

// 支持运行期浅色 / 深色主题无缝切换，持久化在 ini [gui] dark_mode
static bool    g_dark    = false;
static bool    g_topmost = false;
static Palette g_pal     = kLight;

// 自绘资源
static HBRUSH g_brBg         = nullptr;
static HBRUSH g_brSurface    = nullptr;
static HBRUSH g_brSurfaceSub = nullptr;
static HBRUSH g_brEdit       = nullptr;
static HBRUSH g_brAccentSoft = nullptr;

static void RebuildBrushes()
{
    if (g_brBg)         DeleteObject(g_brBg);
    if (g_brSurface)    DeleteObject(g_brSurface);
    if (g_brSurfaceSub) DeleteObject(g_brSurfaceSub);
    if (g_brEdit)       DeleteObject(g_brEdit);
    if (g_brAccentSoft) DeleteObject(g_brAccentSoft);

    g_brBg         = CreateSolidBrush(g_pal.bg);
    g_brSurface    = CreateSolidBrush(g_pal.surface);
    g_brSurfaceSub = CreateSolidBrush(g_pal.surfaceSub);
    g_brEdit       = CreateSolidBrush(g_pal.editBg);
    g_brAccentSoft = CreateSolidBrush(g_pal.accentSoft);
}

// ============================================================
//  GDI+ 抗锯齿绘图原语
// ============================================================
static inline Gdiplus::Color GpColor(COLORREF c, BYTE a = 255)
{
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

static void AddRoundRectPath(Gdiplus::GraphicsPath& path,
                             Gdiplus::REAL x, Gdiplus::REAL y,
                             Gdiplus::REAL w, Gdiplus::REAL h,
                             Gdiplus::REAL r)
{
    if (w <= 0.0f || h <= 0.0f) return;
    Gdiplus::REAL maxR = (w < h ? w : h) * 0.5f;
    if (r > maxR) r = maxR;
    if (r <= 0.5f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    Gdiplus::REAL d = r * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

static void GpFillRoundRect(Gdiplus::Graphics& g, const RECT& rc, float radius,
                            COLORREF color, BYTE alpha = 255)
{
    Gdiplus::GraphicsPath path;
    AddRoundRectPath(path, (float)rc.left, (float)rc.top,
                     (float)(rc.right - rc.left), (float)(rc.bottom - rc.top), radius);
    Gdiplus::SolidBrush br(GpColor(color, alpha));
    g.FillPath(&br, &path);
}

static void GpStrokeRoundRect(Gdiplus::Graphics& g, const RECT& rc, float radius,
                              COLORREF color, float width = 1.0f, BYTE alpha = 255)
{
    Gdiplus::GraphicsPath path;
    float half = width * 0.5f;
    AddRoundRectPath(path, (float)rc.left + half, (float)rc.top + half,
                     (float)(rc.right - rc.left) - width,
                     (float)(rc.bottom - rc.top) - width,
                     radius);
    Gdiplus::Pen pen(GpColor(color, alpha), width);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawPath(&pen, &path);
}

// 绘制现代 Fluent 卡片（双层柔和环境阴影 + 精致细描边 + 聚焦光环）
static void GpDrawCard(Gdiplus::Graphics& g, const RECT& rc, float radius,
                       COLORREF fill, bool focused = false)
{
    if (!focused) {
        RECT sh2 = rc;
        sh2.top += S(2);
        sh2.bottom += S(3);
        sh2.left -= 1;
        sh2.right += 1;
        GpFillRoundRect(g, sh2, radius + 1.0f, g_pal.shadow, g_dark ? 44 : 11);

        RECT sh1 = rc;
        sh1.top += 1;
        sh1.bottom += S(1);
        GpFillRoundRect(g, sh1, radius, g_pal.shadow, g_dark ? 65 : 18);
    } else {
        RECT glow = rc;
        InflateRect(&glow, S(2), S(2));
        GpFillRoundRect(g, glow, radius + 2.0f, g_pal.accent, g_dark ? 36 : 24);
    }

    GpFillRoundRect(g, rc, radius, fill, 255);

    if (focused) {
        GpStrokeRoundRect(g, rc, radius, g_pal.accent, 1.5f, 235);
    } else {
        GpStrokeRoundRect(g, rc, radius, g_pal.border, 1.0f, 255);
    }
}

static void ApplyThemePalette()
{
    g_pal = g_dark ? kDark : kLight;
    RebuildBrushes();
}

// DWM 窗口外观：Win10/11 深浅标题栏 + Win11 标题栏同色融合 + Win11 弹出圆角
#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWA_CAPTION_COLOR
#define DWMWA_CAPTION_COLOR 35
#endif
#ifndef DWMWA_TEXT_COLOR
#define DWMWA_TEXT_COLOR 36
#endif

static void ApplyWindowChrome(HWND hWnd, bool dark, bool roundPopup = false)
{
    if (!hWnd) return;
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;

    typedef HRESULT (WINAPI *PFN_DwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
    PFN_DwmSetWindowAttribute fn =
        (PFN_DwmSetWindowAttribute)GetProcAddress(dwm, "DwmSetWindowAttribute");

    if (fn) {
        BOOL v = dark ? TRUE : FALSE;
        if (FAILED(fn(hWnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &v, sizeof(v))))
            fn(hWnd, 19, &v, sizeof(v));

        if (!roundPopup) {
            COLORREF cap = g_pal.bg;
            COLORREF txt = g_pal.text;
            fn(hWnd, DWMWA_CAPTION_COLOR, &cap, sizeof(cap));
            fn(hWnd, DWMWA_TEXT_COLOR, &txt, sizeof(txt));
        } else {
            // DWMWCP_ROUND = 2（Win11 原生圆角 + 阴影）
            DWORD pref = 2;
            fn(hWnd, DWMWA_WINDOW_CORNER_PREFERENCE, &pref, sizeof(pref));
        }
    }
    FreeLibrary(dwm);
}

static HICON g_icoApp   = nullptr;   // 应用图标（固定 1 号资源）
static HICON g_icoAppSm = nullptr;   // 应用小图标

static void LoadAppIcons()
{
    g_icoApp = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                 0, 0, LR_DEFAULTSIZE);
    g_icoAppSm = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), 0);
}

// 应用图标与主题无关，固定使用 1 号资源
static void ApplyWindowIcons(HWND hWnd, bool)
{
    if (g_icoApp)   SendMessageW(hWnd, WM_SETICON, ICON_BIG, (LPARAM)g_icoApp);
    if (g_icoAppSm) SendMessageW(hWnd, WM_SETICON, ICON_SMALL, (LPARAM)g_icoAppSm);
}

// ============================================================
//  快捷键：格式化 / 判定
// ============================================================
static const wchar_t* VkName(UINT vk, wchar_t* buf, size_t cch)
{
    if (vk == 0) { wcscpy_s(buf, cch, L"无"); return buf; }

    if (vk >= VK_F1 && vk <= VK_F24) {
        swprintf_s(buf, cch, L"F%u", vk - VK_F1 + 1);
        return buf;
    }
    if (vk >= 'A' && vk <= 'Z') { swprintf_s(buf, cch, L"%c", (wchar_t)vk); return buf; }
    if (vk >= '0' && vk <= '9') { swprintf_s(buf, cch, L"%c", (wchar_t)vk); return buf; }

    switch (vk) {
    case VK_SPACE:      wcscpy_s(buf, cch, L"Space"); break;
    case VK_RETURN:     wcscpy_s(buf, cch, L"Enter"); break;
    case VK_TAB:        wcscpy_s(buf, cch, L"Tab"); break;
    case VK_ESCAPE:     wcscpy_s(buf, cch, L"Esc"); break;
    case VK_BACK:       wcscpy_s(buf, cch, L"Backspace"); break;
    case VK_INSERT:     wcscpy_s(buf, cch, L"Insert"); break;
    case VK_DELETE:     wcscpy_s(buf, cch, L"Delete"); break;
    case VK_HOME:       wcscpy_s(buf, cch, L"Home"); break;
    case VK_END:        wcscpy_s(buf, cch, L"End"); break;
    case VK_PRIOR:      wcscpy_s(buf, cch, L"PgUp"); break;
    case VK_NEXT:       wcscpy_s(buf, cch, L"PgDn"); break;
    case VK_LEFT:       wcscpy_s(buf, cch, L"Left"); break;
    case VK_RIGHT:      wcscpy_s(buf, cch, L"Right"); break;
    case VK_UP:         wcscpy_s(buf, cch, L"Up"); break;
    case VK_DOWN:       wcscpy_s(buf, cch, L"Down"); break;
    case VK_PAUSE:      wcscpy_s(buf, cch, L"Pause"); break;
    case VK_SNAPSHOT:   wcscpy_s(buf, cch, L"PrtSc"); break;
    case VK_SCROLL:     wcscpy_s(buf, cch, L"ScrollLock"); break;
    case VK_CAPITAL:    wcscpy_s(buf, cch, L"CapsLock"); break;
    case VK_NUMLOCK:    wcscpy_s(buf, cch, L"NumLock"); break;
    case VK_OEM_1:      wcscpy_s(buf, cch, L";"); break;
    case VK_OEM_PLUS:   wcscpy_s(buf, cch, L"="); break;
    case VK_OEM_COMMA:  wcscpy_s(buf, cch, L","); break;
    case VK_OEM_MINUS:  wcscpy_s(buf, cch, L"-"); break;
    case VK_OEM_PERIOD: wcscpy_s(buf, cch, L"."); break;
    case VK_OEM_2:      wcscpy_s(buf, cch, L"/"); break;
    case VK_OEM_3:      wcscpy_s(buf, cch, L"`"); break;
    case VK_OEM_4:      wcscpy_s(buf, cch, L"["); break;
    case VK_OEM_5:      wcscpy_s(buf, cch, L"\\"); break;
    case VK_OEM_6:      wcscpy_s(buf, cch, L"]"); break;
    case VK_OEM_7:      wcscpy_s(buf, cch, L"'"); break;
    default:            swprintf_s(buf, cch, L"VK%02X", vk); break;
    }
    return buf;
}

static std::wstring HotkeyToString(const Hotkey& hk)
{
    if (hk.vk == 0) return L"无";

    std::wstring s;
    if (hk.mods & MOD_CONTROL) s += L"Ctrl+";
    if (hk.mods & MOD_SHIFT)   s += L"Shift+";
    if (hk.mods & MOD_ALT)     s += L"Alt+";
    if (hk.mods & MOD_WIN)     s += L"Win+";

    wchar_t name[32];
    s += VkName(hk.vk, name, 32);
    return s;
}

static bool IsModifierVk(UINT vk)
{
    return vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
           vk == VK_SHIFT   || vk == VK_LSHIFT   || vk == VK_RSHIFT   ||
           vk == VK_MENU    || vk == VK_LMENU    || vk == VK_RMENU    ||
           vk == VK_LWIN    || vk == VK_RWIN;
}

// 无修饰键时只放行功能键/媒体键；字母数字等会造成全局抢占，禁止单独使用
static bool IsStandaloneAllowed(UINT vk)
{
    if (vk >= VK_F1 && vk <= VK_F24) return true;

    switch (vk) {
    case VK_PAUSE:
    case VK_SNAPSHOT:
    case VK_SCROLL:
    case VK_BROWSER_BACK:
    case VK_BROWSER_FORWARD:
    case VK_BROWSER_REFRESH:
    case VK_BROWSER_STOP:
    case VK_BROWSER_SEARCH:
    case VK_BROWSER_FAVORITES:
    case VK_BROWSER_HOME:
    case VK_MEDIA_NEXT_TRACK:
    case VK_MEDIA_PREV_TRACK:
    case VK_MEDIA_STOP:
    case VK_MEDIA_PLAY_PAUSE:
    case VK_VOLUME_MUTE:
    case VK_VOLUME_DOWN:
    case VK_VOLUME_UP:
        return true;
    default:
        return false;
    }
}

// ============================================================
//  配置文件（ini，exe 同目录优先，不可写时退回 %APPDATA%）
// ============================================================
static std::wstring ConfigPath()
{
    wchar_t base[MAX_PATH] = L"";
    DWORD n = GetModuleFileNameW(nullptr, base, MAX_PATH);
    std::wstring p(base, n ? n : 0);

    size_t slash = p.find_last_of(L'\\');
    std::wstring dir = (slash == std::wstring::npos) ? L"." : p.substr(0, slash);
    std::wstring portable = dir + L"\\AutoTyper.ini";

    if (GetFileAttributesW(portable.c_str()) != INVALID_FILE_ATTRIBUTES) return portable;

    // 探测可写性：在目录里建临时探针文件，绝不留下空 ini
    DWORD attrs = GetFileAttributesW(dir.c_str());
    bool dirWritable = (attrs != INVALID_FILE_ATTRIBUTES) && !(attrs & FILE_ATTRIBUTE_READONLY);

    if (dirWritable) {
        wchar_t tmp[MAX_PATH];
        swprintf_s(tmp, L"%s\\~autotyper_%lu.tmp", dir.c_str(), GetCurrentProcessId());
        HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, nullptr,
                               CREATE_ALWAYS,
                               FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
            return portable;
        }
    }

    wchar_t appdata[MAX_PATH] = L"";
    DWORD m = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    if (m > 0 && m < MAX_PATH) {
        std::wstring d = std::wstring(appdata) + L"\\AutoTyper";
        CreateDirectoryW(d.c_str(), nullptr);
        return d + L"\\AutoTyper.ini";
    }
    return portable;
}

static void LoadConfig()
{
    std::wstring path = ConfigPath();
    wchar_t buf[128];

    GetPrivateProfileStringW(L"hotkey", L"start", L"F9", buf, 128, path.c_str());
    Hotkey hk;
    if (ParseHotkey(buf, hk)) g_hkStart = hk;

    GetPrivateProfileStringW(L"hotkey", L"stop", L"F10", buf, 128, path.c_str());
    if (ParseHotkey(buf, hk)) g_hkStop = hk;

    // [typing] 段：全部可选，缺省即 v1.0.0 行为
    auto rdInt = [&](const wchar_t* sec, const wchar_t* key, int def, int lo, int hi) -> int {
        GetPrivateProfileStringW(sec, key, L"", buf, 128, path.c_str());
        if (!buf[0]) return def;
        int v = (int)wcstol(buf, nullptr, 10);
        return v < lo ? lo : (v > hi ? hi : v);
    };
    auto rdBool = [&](const wchar_t* sec, const wchar_t* key, bool def) -> bool {
        GetPrivateProfileStringW(sec, key, L"", buf, 128, path.c_str());
        if (!buf[0]) return def;
        return _wcsicmp(buf, L"1") == 0 || _wcsicmp(buf, L"true") == 0 ||
               _wcsicmp(buf, L"yes") == 0 || _wcsicmp(buf, L"on") == 0;
    };

    g_typeOpts.intervalMs        = rdInt(L"typing", L"interval", 8, 0, 1000);
    g_typeOpts.batchChars        = rdInt(L"typing", L"batch", 0, 0, 256);
    g_typeOpts.forceEnglish      = rdBool(L"typing", L"english", false);
    g_typeOpts.restoreLayout     = rdBool(L"typing", L"restore_layout", false);
    g_typeOpts.checkUipi         = rdBool(L"typing", L"check_uipi", true);

    // GUI 记忆项：[gui] 段，缺省与控件初值一致
    g_uiIntervalMs   = rdInt(L"gui", L"interval", 8, 0, 1000);
    g_uiCountdownSec = rdInt(L"gui", L"countdown", 3, 0, 30);
    g_uiEnglish      = rdBool(L"gui", L"english_layout", true);
    g_uiRestoreAfter = rdBool(L"gui", L"notify_done", true);
    g_uiEnterAfter   = rdBool(L"gui", L"enter_after", false);
    g_dark           = rdBool(L"gui", L"dark_mode", false);
    g_topmost        = rdBool(L"gui", L"topmost", false);

    auto& hz = g_typeOpts.humanize;
    hz.enabled               = rdBool(L"typing", L"humanize", false);
    hz.meanMs                = (double)rdInt(L"typing", L"humanize_mean_ms", 45, 1, 2000);
    hz.sigmaMs               = (double)rdInt(L"typing", L"humanize_sigma_ms", 18, 0, 1000);
    hz.minMs                 = rdInt(L"typing", L"humanize_min_ms", 8, 0, 5000);
    hz.maxMs                 = rdInt(L"typing", L"humanize_max_ms", 400, 1, 10000);
    hz.pauseAfterPunct       = rdBool(L"typing", L"humanize_pause_punct", true);
    hz.pauseAfterNewline     = rdBool(L"typing", L"humanize_pause_newline", true);
    hz.pauseAfterLongWord    = rdBool(L"typing", L"humanize_pause_word", true);
    hz.fatigue               = rdBool(L"typing", L"humanize_fatigue", true);
    hz.typoRate              = (double)rdInt(L"typing", L"humanize_typo_percent", 0, 0, 5) / 100.0;
    if (hz.maxMs < hz.minMs) hz.maxMs = hz.minMs;
}

static void SaveConfig()
{
    std::wstring path = ConfigPath();
    std::wstring start = HotkeyToString(g_hkStart);
    std::wstring stop  = HotkeyToString(g_hkStop);
    WritePrivateProfileStringW(L"hotkey", L"start", start.c_str(), path.c_str());
    WritePrivateProfileStringW(L"hotkey", L"stop",  stop.c_str(),  path.c_str());
}

// 保存主界面上的参数（倒计时 / 间隔 / 两个复选），[gui] 段
static void SaveGuiConfig()
{
    std::wstring path = ConfigPath();
    wchar_t buf[64];

    if (g_hCd) g_uiCountdownSec = GetCountdownSec();
    if (g_hChkEnglish) g_uiEnglish = IsChecked(g_hChkEnglish);
    if (g_hChkRestore) g_uiRestoreAfter = IsChecked(g_hChkRestore);
    if (g_hChkEnter) g_uiEnterAfter = IsChecked(g_hChkEnter);

    swprintf_s(buf, L"%d", g_uiCountdownSec);
    WritePrivateProfileStringW(L"gui", L"countdown", buf, path.c_str());
    WritePrivateProfileStringW(L"gui", L"english_layout",
                              g_uiEnglish ? L"1" : L"0", path.c_str());
    WritePrivateProfileStringW(L"gui", L"notify_done",
                              g_uiRestoreAfter ? L"1" : L"0", path.c_str());
    WritePrivateProfileStringW(L"gui", L"enter_after",
                              g_uiEnterAfter ? L"1" : L"0", path.c_str());

    if (g_hSpeed) {
        swprintf_s(buf, L"%d", GetSpeedMs());
        WritePrivateProfileStringW(L"gui", L"interval", buf, path.c_str());
    }
    WritePrivateProfileStringW(L"gui", L"dark_mode", g_dark ? L"1" : L"0", path.c_str());
    WritePrivateProfileStringW(L"gui", L"topmost",   g_topmost ? L"1" : L"0", path.c_str());
}

// 用户显式改过高级选项时才落盘 [typing]，避免默认安装凭空多出配置段
static void SaveTypingConfig(const at::TypingOptions& o)
{
    std::wstring path = ConfigPath();
    wchar_t buf[64];

    swprintf_s(buf, L"%d", o.batchChars);
    WritePrivateProfileStringW(L"typing", L"batch", buf, path.c_str());

    WritePrivateProfileStringW(L"typing", L"humanize",
                              o.humanize.enabled ? L"1" : L"0", path.c_str());

    swprintf_s(buf, L"%d", (int)(o.humanize.meanMs + 0.5));
    WritePrivateProfileStringW(L"typing", L"humanize_mean_ms", buf, path.c_str());

    swprintf_s(buf, L"%d", (int)(o.humanize.sigmaMs + 0.5));
    WritePrivateProfileStringW(L"typing", L"humanize_sigma_ms", buf, path.c_str());

    swprintf_s(buf, L"%d", (int)(o.humanize.typoRate * 100.0 + 0.5));
    WritePrivateProfileStringW(L"typing", L"humanize_typo_percent", buf, path.c_str());

    WritePrivateProfileStringW(L"typing", L"humanize_fatigue",
                              o.humanize.fatigue ? L"1" : L"0", path.c_str());
}

static bool RegisterHotkeys(HWND hWnd)
{
    if (g_hkStartOK) { UnregisterHotKey(hWnd, 1); g_hkStartOK = false; }
    if (g_hkStopOK)  { UnregisterHotKey(hWnd, 2); g_hkStopOK  = false; }

    if (g_hkStart.vk != 0)
        g_hkStartOK = RegisterHotKey(hWnd, 1, g_hkStart.mods, g_hkStart.vk) != 0;
    if (g_hkStop.vk != 0)
        g_hkStopOK = RegisterHotKey(hWnd, 2, g_hkStop.mods, g_hkStop.vk) != 0;

    return g_hkStartOK || g_hkStopOK;
}


// 从 ini 的 "Ctrl+Shift+F9" 形式解析
static bool ParseHotkey(const std::wstring& text, Hotkey& out)
{
    out.mods = 0;
    out.vk = 0;

    std::wstring s = text;
    if (s.empty()) return false;
    if (_wcsicmp(s.c_str(), L"none") == 0 || s == L"\u65e0") return true;   // 禁用

    size_t pos = 0;
    while (pos < s.size()) {
        size_t plus = s.find(L'+', pos);
        std::wstring tok = s.substr(pos, (plus == std::wstring::npos) ? std::wstring::npos : plus - pos);

        while (!tok.empty() && (tok.front() == L' ' || tok.front() == L'\t')) tok.erase(tok.begin());
        while (!tok.empty() && (tok.back() == L' ' || tok.back() == L'\t')) tok.pop_back();

        if (tok.empty()) { if (plus == std::wstring::npos) break; pos = plus + 1; continue; }

        std::wstring low;
        low.reserve(tok.size());
        for (wchar_t c : tok) low.push_back((wchar_t)towlower(c));

        if (low == L"ctrl" || low == L"control")   out.mods |= MOD_CONTROL;
        else if (low == L"shift")                  out.mods |= MOD_SHIFT;
        else if (low == L"alt")                    out.mods |= MOD_ALT;
        else if (low == L"win" || low == L"super") out.mods |= MOD_WIN;
        else {
            UINT vk = 0;
            if (tok.size() == 1) {
                wchar_t c = (wchar_t)towupper(tok[0]);
                if ((c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9')) vk = (UINT)c;
            }
            if (!vk && (tok[0] == L'F' || tok[0] == L'f')) {
                int n = _wtoi(tok.c_str() + 1);
                if (n >= 1 && n <= 24) vk = VK_F1 + (UINT)(n - 1);
            }
            if (!vk) {
                struct { const wchar_t* name; UINT vk; } kNamed[] = {
                    { L"space", VK_SPACE }, { L"enter", VK_RETURN }, { L"return", VK_RETURN },
                    { L"tab", VK_TAB }, { L"esc", VK_ESCAPE }, { L"escape", VK_ESCAPE },
                    { L"backspace", VK_BACK }, { L"insert", VK_INSERT }, { L"ins", VK_INSERT },
                    { L"delete", VK_DELETE }, { L"del", VK_DELETE },
                    { L"home", VK_HOME }, { L"end", VK_END },
                    { L"pgup", VK_PRIOR }, { L"pageup", VK_PRIOR },
                    { L"pgdn", VK_NEXT }, { L"pagedown", VK_NEXT },
                    { L"left", VK_LEFT }, { L"right", VK_RIGHT },
                    { L"up", VK_UP }, { L"down", VK_DOWN },
                    { L"pause", VK_PAUSE }, { L"prtsc", VK_SNAPSHOT },
                    { L"printscreen", VK_SNAPSHOT },
                };
                for (auto& e : kNamed) {
                    if (low == e.name) { vk = e.vk; break; }
                }
            }
            if (!vk) return false;
            out.vk = vk;
        }

        if (plus == std::wstring::npos) break;
        pos = plus + 1;
    }

    if (out.vk == 0) return false;
    if (IsModifierVk(out.vk)) return false;
    if (out.mods == 0 && !IsStandaloneAllowed(out.vk)) return false;
    return true;
}

// ============================================================
//  双缓冲绘制辅助（彻底消除重绘闪烁）
// ============================================================
struct DoubleBuffer {
    HDC     dst = nullptr;
    HDC     mem = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ old = nullptr;
    int     w   = 0;
    int     h   = 0;

    DoubleBuffer(HDC target, int width, int height) : dst(target), w(width), h(height)
    {
        if (dst && w > 0 && h > 0) {
            mem = CreateCompatibleDC(dst);
            if (mem) {
                bmp = CreateCompatibleBitmap(dst, w, h);
                if (bmp) old = SelectObject(mem, bmp);
            }
        }
    }
    ~DoubleBuffer()
    {
        if (mem) {
            if (old) SelectObject(mem, old);
            if (bmp) DeleteObject(bmp);
            DeleteDC(mem);
        }
    }
    HDC dc() const { return (mem && bmp) ? mem : dst; }
    void flush(int x = 0, int y = 0) const
    {
        if (dst && mem && bmp && w > 0 && h > 0) {
            BitBlt(dst, x, y, w, h, mem, 0, 0, SRCCOPY);
        }
    }
};

// 测量字体单行高度，用于让单行 EDIT 在圆角外框内真正垂直居中
static int MeasureFontHeight(HWND hWnd, HFONT font)
{
    HDC dc = GetDC(hWnd);
    HGDIOBJ old = font ? SelectObject(dc, font) : nullptr;
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    if (old) SelectObject(dc, old);
    ReleaseDC(hWnd, dc);
    return tm.tmHeight > 0 ? tm.tmHeight : S(16);
}

// 刷新编辑框所属的外层圆角卡片/边框（聚焦环联动）
static void InvalidateEditHostBorder(HWND hEdit)
{
    HWND parent = GetParent(hEdit);
    if (!parent) return;

    if (parent == g_hMain) {
        if (hEdit == g_hEdit) {
            InvalidateRect(parent, &g_layout.rcEditorCard, FALSE);
        } else if (hEdit == g_hSpeed) {
            RECT r = g_layout.rcSpeedPill;
            InflateRect(&r, S(3), S(3));
            InvalidateRect(parent, &r, FALSE);
        } else if (hEdit == g_hCd) {
            RECT r = g_layout.rcCdPill;
            InflateRect(&r, S(3), S(3));
            InvalidateRect(parent, &r, FALSE);
        }
    } else if (parent == g_hSettings) {
        if (hEdit == g_hBoxStart) {
            RECT r = g_setLayout.rcBoxStart;
            InflateRect(&r, S(2), S(2));
            InvalidateRect(parent, &r, FALSE);
        } else if (hEdit == g_hBoxStop) {
            RECT r = g_setLayout.rcBoxStop;
            InflateRect(&r, S(2), S(2));
            InvalidateRect(parent, &r, FALSE);
        }
    }
}

// ============================================================
//  编辑框子类（无锯齿外框由父窗承载 + Ctrl+A + 空态占位符 + 聚焦环）
// ============================================================
static LRESULT CALLBACK EditBorderProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp,
                                       UINT_PTR, DWORD_PTR)
{
    if (msg == WM_ERASEBKGND) {
        HDC dc = (HDC)wp;
        RECT rc;
        GetClientRect(hWnd, &rc);
        bool capFocused = (hWnd == g_hBoxStart || hWnd == g_hBoxStop) &&
                          (GetPropW(hWnd, L"AutoTyperFocused") != nullptr);
        HBRUSH br = g_brEdit;
        if (capFocused) {
            br = g_brAccentSoft;
        } else if (hWnd == g_hSpeed || hWnd == g_hCd) {
            br = (GetFocus() == hWnd) ? g_brSurface : g_brSurfaceSub;
        }
        FillRect(dc, &rc, br ? br : (HBRUSH)(COLOR_WINDOW + 1));
        return 1;
    }

    if (msg == WM_NCPAINT)
        return 0;

    // 多行 EDIT 不实现 Ctrl+A —— 系统只在单行编辑框里内建全选
    if (msg == WM_KEYDOWN && (UINT)wp == 'A') {
        if ((GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000)) {
            SendMessageW(hWnd, EM_SETSEL, 0, (LPARAM)-1);
            return 0;
        }
    }

    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        LRESULT r = DefSubclassProc(hWnd, msg, wp, lp);
        InvalidateEditHostBorder(hWnd);
        if (hWnd == g_hEdit || hWnd == g_hSpeed || hWnd == g_hCd)
            InvalidateRect(hWnd, nullptr, TRUE);
        return r;
    }

    if (msg == WM_MOUSEWHEEL && hWnd == g_hEdit) {
        static int s_wheelAccum = 0;
        s_wheelAccum += GET_WHEEL_DELTA_WPARAM(wp);
        UINT scrollLines = 3;
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &scrollLines, 0);
        if (scrollLines == 0) scrollLines = 3;
        int notches = s_wheelAccum / WHEEL_DELTA;
        if (notches != 0) {
            s_wheelAccum -= notches * WHEEL_DELTA;
            int step = (scrollLines == WHEEL_PAGESCROLL) ? 10 : (int)scrollLines;
            ScrollEditByLines(-notches * step);
        }
        return 0;
    }

    if (hWnd == g_hEdit && (msg == WM_SETTEXT || msg == WM_PASTE || msg == WM_CLEAR || msg == WM_CUT)) {
        LRESULT r = DefSubclassProc(hWnd, msg, wp, lp);
        InvalidateRect(hWnd, nullptr, TRUE);
        UpdateHeaderCharStats();
        SyncEditScrollbar(true);
        return r;
    }

    if (hWnd == g_hEdit && (msg == WM_VSCROLL || msg == WM_KEYDOWN || msg == WM_KEYUP ||
                            msg == WM_CHAR || msg == WM_LBUTTONUP ||
                            (msg == WM_MOUSEMOVE && (wp & MK_LBUTTON)))) {
        LRESULT r = DefSubclassProc(hWnd, msg, wp, lp);
        SyncEditScrollbar(false);
        return r;
    }

    if (msg == WM_PAINT && hWnd == g_hEdit) {
        LRESULT r = DefSubclassProc(hWnd, msg, wp, lp);
        SyncEditScrollbar(false);
        if (GetWindowTextLengthW(hWnd) == 0) {
            HDC dc = GetDC(hWnd);
            if (dc) {
                RECT rc;
                GetClientRect(hWnd, &rc);
                rc.left += S(4);
                rc.top  += S(2);
                rc.right -= S(8);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, g_pal.textDim);
                HFONT f = g_fontEdit ? g_fontEdit : g_font;
                HGDIOBJ old = f ? SelectObject(dc, f) : nullptr;
                RECT rMain = rc;
                int h1 = DrawTextW(dc,
                    L"在此粘贴或输入需要自动键入的文本，或直接拖入文本文件…",
                    -1, &rMain, DT_LEFT | DT_TOP | DT_WORDBREAK);

                std::wstring hkStr = (g_hkStart.vk != 0) ? HotkeyToString(g_hkStart) : L"开始输入";
                std::wstring subTip = L"按 " + hkStr +
                    L" 开始 · 倒计时内切到目标窗口即可自动逐字键入 · 不走剪贴板，虚拟机 / 远程桌面可用";
                RECT rSub = { rc.left, rc.top + h1 + S(8), rc.right, rc.bottom };
                SelectObject(dc, g_fontSmall ? g_fontSmall : g_font);
                SetTextColor(dc, g_pal.textDim);
                DrawTextW(dc, subTip.c_str(), -1, &rSub, DT_LEFT | DT_TOP | DT_WORDBREAK);

                if (old) SelectObject(dc, old);
                ReleaseDC(hWnd, dc);
            }
        }
        return r;
    }

    return DefSubclassProc(hWnd, msg, wp, lp);
}

static void SubclassEdit(HWND h)
{
    if (!h) return;
    SetWindowSubclass(h, EditBorderProc, 200, 0);
}

// ============================================================
//  顶部步骤引导条（双缓冲 GDI+ 自绘，彻底消除色块拼缝）
// ============================================================
static LRESULT CALLBACK HintBarProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp,
                                    UINT_PTR, DWORD_PTR)
{
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        DoubleBuffer db(hdc, w, h);
        HDC dc = db.dc();

        FillRect(dc, &rc, g_brBg);

        {
            Gdiplus::Graphics g(dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

            // 柔和圆角浅蓝灰引导条（干净四周边框，无多余贴边装饰线）
            GpFillRoundRect(g, rc, (float)S(9), g_pal.surfaceSub, 255);
            GpStrokeRoundRect(g, rc, (float)S(9), g_pal.border, 1.0f, 185);
        }

        // 第一行：三个步骤（带数字小圆点 + 箭头）
        std::wstring hkStr = (g_hkStart.vk != 0) ? HotkeyToString(g_hkStart) : L"开始";
        std::wstring step2 = L"点开始输入 / 按 " + hkStr;

        const wchar_t* nums[3]  = { L"1", L"2", L"3" };
        std::wstring   steps[3] = { L"粘贴文本或载入文件", step2, L"倒计时内切到目标窗口自动键入" };

        SetBkMode(dc, TRANSPARENT);
        int x = S(14);
        int row1Y = S(8);
        int dotD = S(16);

        for (int i = 0; i < 3; ++i) {
            // 小数字圆徽章
            {
                Gdiplus::Graphics g(dc);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                Gdiplus::SolidBrush b(GpColor(g_pal.accent, 28));
                g.FillEllipse(&b, (float)x, (float)(row1Y + S(1)), (float)dotD, (float)dotD);
                Gdiplus::Pen p(GpColor(g_pal.accent, 90), 1.0f);
                g.DrawEllipse(&p, (float)x + 0.5f, (float)(row1Y + S(1)) + 0.5f,
                              (float)dotD - 1.0f, (float)dotD - 1.0f);
            }
            RECT rNum = { x, row1Y + S(1), x + dotD, row1Y + S(1) + dotD };
            HGDIOBJ oldF = SelectObject(dc, g_fontBadge ? g_fontBadge : g_fontSmall);
            SetTextColor(dc, g_pal.accent);
            DrawTextW(dc, nums[i], -1, &rNum, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            x += dotD + S(6);

            SelectObject(dc, g_fontSmall ? g_fontSmall : g_font);
            SetTextColor(dc, g_pal.text);
            SIZE sz{};
            GetTextExtentPoint32W(dc, steps[i].c_str(), (int)steps[i].size(), &sz);
            RECT rTxt = { x, row1Y, x + sz.cx + S(2), row1Y + S(18) };
            DrawTextW(dc, steps[i].c_str(), -1, &rTxt, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            x += sz.cx + S(10);

            if (i < 2) {
                SetTextColor(dc, g_pal.textDim);
                RECT rArr = { x, row1Y, x + S(14), row1Y + S(18) };
                DrawTextW(dc, L"→", -1, &rArr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                x += S(20);
            }
            SelectObject(dc, oldF);
        }

        // 第二行：精炼能力说明
        HGDIOBJ oldF2 = SelectObject(dc, g_fontSmall ? g_fontSmall : g_font);
        SetTextColor(dc, g_pal.textDim);
        RECT rSub = { S(14), S(29), w - S(14), h - S(5) };
        DrawTextW(dc, L"支持中文、Emoji、换行与制表符 · 不走剪贴板 · 虚拟机 / 远程桌面内同样有效",
                  -1, &rSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        SelectObject(dc, oldF2);

        db.flush();
        EndPaint(hWnd, &ps);
        return 0;
    }
    return DefSubclassProc(hWnd, msg, wp, lp);
}

static void SubclassHintBar(HWND h)
{
    if (h) SetWindowSubclass(h, HintBarProc, 250, 0);
}

// ============================================================
//  右下角版本标签（点击跳转仓库）
// ============================================================
static LRESULT CALLBACK VersionLabelProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp,
                                         UINT_PTR, DWORD_PTR)
{
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);

        DoubleBuffer db(hdc, rc.right - rc.left, rc.bottom - rc.top);
        HDC dc = db.dc();
        FillRect(dc, &rc, g_brBg);

        wchar_t text[64] = L"";
        GetWindowTextW(hWnd, text, 64);

        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, g_verHot ? g_pal.accent : g_pal.textDim);

        HFONT font = g_fontSmall ? g_fontSmall : (HFONT)SendMessageW(hWnd, WM_GETFONT, 0, 0);
        HGDIOBJ old = font ? SelectObject(dc, font) : nullptr;

        DrawTextW(dc, text, -1, &rc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        // 悬停时绘制细腻下划线，直观暗示可点击打开 GitHub
        if (g_verHot && text[0]) {
            SIZE sz{};
            GetTextExtentPoint32W(dc, text, (int)wcslen(text), &sz);
            int lineY = (rc.top + rc.bottom + sz.cy) / 2;
            if (lineY >= rc.bottom) lineY = rc.bottom - 1;
            HPEN pen = CreatePen(PS_SOLID, 1, g_pal.accent);
            HGDIOBJ op = SelectObject(dc, pen);
            MoveToEx(dc, rc.right - sz.cx, lineY, nullptr);
            LineTo(dc, rc.right, lineY);
            SelectObject(dc, op);
            DeleteObject(pen);
        }

        if (old) SelectObject(dc, old);
        db.flush();
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT tme{};
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hWnd;
        TrackMouseEvent(&tme);
        if (!g_verHot) { g_verHot = true; InvalidateRect(hWnd, nullptr, FALSE); }
        SetCursor(LoadCursor(nullptr, IDC_HAND));
        return 0;
    }

    case WM_MOUSELEAVE:
        g_verHot = false;
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursor(nullptr, IDC_HAND));
            return TRUE;
        }
        break;

    default:
        break;
    }
    return DefSubclassProc(hWnd, msg, wp, lp);
}

static void SubclassVersionLabel(HWND h)
{
    if (h) SetWindowSubclass(h, VersionLabelProc, 300, 0);
}

// ============================================================
//  快捷键捕获框
// ============================================================
static LRESULT CALLBACK CaptureBoxProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp,
                                       UINT_PTR, DWORD_PTR refData)
{
    int which = (int)refData;
    Hotkey* dst = (which == 1) ? &g_capStart : &g_capStop;

    switch (msg) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        UINT vk = (UINT)wp;
        if (IsModifierVk(vk)) return 0;

        UINT mods = 0;
        if (GetKeyState(VK_CONTROL) & 0x8000) mods |= MOD_CONTROL;
        if (GetKeyState(VK_SHIFT)   & 0x8000) mods |= MOD_SHIFT;
        if (GetKeyState(VK_MENU)    & 0x8000) mods |= MOD_ALT;
        if ((GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000)) mods |= MOD_WIN;

        if (vk == VK_ESCAPE) {
            SetWindowTextW(hWnd, L"\u6309\u4e0b\u65b0\u7684\u7ec4\u5408\u952e\u2026");
            InvalidateRect(hWnd, nullptr, TRUE);
            return 0;
        }
        if (vk == VK_BACK || vk == VK_DELETE) {
            dst->mods = 0;
            dst->vk = 0;
            SetWindowTextW(hWnd, L"\u65e0\uff08\u5df2\u7981\u7528\uff09");
            InvalidateRect(hWnd, nullptr, TRUE);
            return 0;
        }

        if (mods == 0 && !IsStandaloneAllowed(vk)) {
            SetWindowTextW(hWnd, L"\u5355\u952e\u4ec5\u652f\u6301 F1\u2013F24 \u7b49\u529f\u80fd\u952e");
            InvalidateRect(hWnd, nullptr, TRUE);
            return 0;
        }

        dst->mods = mods;
        dst->vk = vk;
        g_captureTarget = 0;   // 已捕获，退出等待态

        std::wstring combo = HotkeyToString(*dst);
        SetWindowTextW(hWnd, combo.c_str());
        InvalidateRect(hWnd, nullptr, TRUE);
        InvalidateEditHostBorder(hWnd);
        return 0;
    }

    case WM_CHAR:
    case WM_SYSCHAR:
        return 0;

    case WM_GETDLGCODE:
        return DLGC_WANTALLKEYS | DLGC_WANTCHARS;

    case WM_LBUTTONDOWN:
        SetFocus(hWnd);
        g_captureTarget = which;
        SetPropW(hWnd, L"AutoTyperFocused", (HANDLE)1);
        SetWindowTextW(hWnd, L"\u6309\u4e0b\u65b0\u7684\u7ec4\u5408\u952e\u2026");
        InvalidateRect(hWnd, nullptr, TRUE);
        InvalidateEditHostBorder(hWnd);
        return 0;

    case WM_SETFOCUS:
        g_captureTarget = which;
        SetPropW(hWnd, L"AutoTyperFocused", (HANDLE)1);
        SetWindowTextW(hWnd, L"\u6309\u4e0b\u65b0\u7684\u7ec4\u5408\u952e\u2026");
        InvalidateRect(hWnd, nullptr, TRUE);
        InvalidateEditHostBorder(hWnd);
        return 0;

    case WM_KILLFOCUS: {
        RemovePropW(hWnd, L"AutoTyperFocused");
        if (g_captureTarget == which) g_captureTarget = 0;

        SetWindowTextW(hWnd, HotkeyToString(*dst).c_str());
        InvalidateRect(hWnd, nullptr, TRUE);
        InvalidateEditHostBorder(hWnd);
        return 0;
    }

    default:
        break;
    }
    return DefSubclassProc(hWnd, msg, wp, lp);
}

// ============================================================
//  自定义主题适配编辑器滚动条（深浅主题统一、无多余白条）
// ============================================================
struct EditScrollInfo {
    bool visible    = false;
    int  totalLines = 1;
    int  visLines   = 1;
    int  firstLine  = 0;
    int  maxFirst   = 0;
    RECT rcTrack{};
    RECT rcThumb{};
};

static int GetEditLineHeight()
{
    if (!g_hEdit) return S(18);
    int h = MeasureFontHeight(g_hEdit, g_fontEdit ? g_fontEdit : g_font);
    return h > 0 ? h : S(18);
}

static EditScrollInfo CalcEditScrollInfo()
{
    EditScrollInfo info{};
    info.rcTrack = g_layout.rcEditScroll;
    if (!g_hEdit) return info;

    int trackH = info.rcTrack.bottom - info.rcTrack.top;
    if (trackH <= 0) return info;

    int total = (int)SendMessageW(g_hEdit, EM_GETLINECOUNT, 0, 0);
    if (total < 1) total = 1;
    int first = (int)SendMessageW(g_hEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
    if (first < 0) first = 0;

    RECT erc{};
    SendMessageW(g_hEdit, EM_GETRECT, 0, (LPARAM)&erc);
    int viewH = erc.bottom - erc.top;
    if (viewH <= 0) {
        GetClientRect(g_hEdit, &erc);
        viewH = erc.bottom - erc.top;
    }
    int lineH = GetEditLineHeight();
    int vis = std::max(1, viewH / lineH);

    int maxFirst = std::max(0, total - vis);
    if (first > maxFirst) maxFirst = first;

    info.totalLines = total;
    info.visLines   = vis;
    info.firstLine  = first;
    info.maxFirst   = maxFirst;
    info.visible    = (total > vis || first > 0);
    if (!info.visible) return info;

    int minThumbH = std::min(trackH, S(28));
    int thumbH = (int)((double)trackH * vis / (double)total + 0.5);
    if (thumbH < minThumbH) thumbH = minThumbH;
    if (thumbH > trackH) thumbH = trackH;

    int avail = trackH - thumbH;
    int thumbTop = info.rcTrack.top;
    if (maxFirst > 0 && avail > 0) {
        thumbTop += (int)((double)avail * first / (double)maxFirst + 0.5);
    }

    bool active = g_sbHover || g_sbDragging;
    int thumbW = active ? S(7) : S(5);
    int trackW = info.rcTrack.right - info.rcTrack.left;
    int thumbL = info.rcTrack.left + (trackW - thumbW) / 2;
    info.rcThumb = { thumbL, thumbTop, thumbL + thumbW, thumbTop + thumbH };
    return info;
}

static void InvalidateEditScrollbar()
{
    if (g_hMain && g_layout.rcEditScroll.right > g_layout.rcEditScroll.left) {
        InvalidateRect(g_hMain, &g_layout.rcEditScroll, FALSE);
    }
}

static void SyncEditScrollbar(bool force)
{
    if (!g_hEdit) return;
    int total = (int)SendMessageW(g_hEdit, EM_GETLINECOUNT, 0, 0);
    int first = (int)SendMessageW(g_hEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
    if (force || total != g_sbLastTotal || first != g_sbLastFirst) {
        g_sbLastTotal = total;
        g_sbLastFirst = first;
        InvalidateEditScrollbar();
    }
}

static void ScrollEditByLines(int deltaLines)
{
    if (!g_hEdit || deltaLines == 0) return;
    SendMessageW(g_hEdit, EM_LINESCROLL, 0, deltaLines);
    SyncEditScrollbar(true);
}

static void ScrollEditToThumbTop(int desiredThumbTop)
{
    if (!g_hEdit) return;
    EditScrollInfo info = CalcEditScrollInfo();
    if (!info.visible || info.maxFirst <= 0) return;

    int trackH = info.rcTrack.bottom - info.rcTrack.top;
    int thumbH = info.rcThumb.bottom - info.rcThumb.top;
    int avail  = trackH - thumbH;
    if (avail <= 0) return;

    int rel = desiredThumbTop - info.rcTrack.top;
    if (rel < 0) rel = 0;
    if (rel > avail) rel = avail;

    int targetFirst = (int)((double)rel * info.maxFirst / (double)avail + 0.5);
    int delta = targetFirst - info.firstLine;
    if (delta != 0) {
        SendMessageW(g_hEdit, EM_LINESCROLL, 0, delta);
    }
    SyncEditScrollbar(true);
}

static void PaintEditScrollbar(Gdiplus::Graphics& g)
{
    EditScrollInfo info = CalcEditScrollInfo();
    g_sbLastFirst = info.firstLine;
    g_sbLastTotal = info.totalLines;
    if (!info.visible) return;

    bool active = g_sbHover || g_sbDragging;

    // 悬停/拖拽时绘制极淡轨道，静止时无多余背景框
    if (active) {
        int trW = S(9);
        int trL = info.rcTrack.left + ((info.rcTrack.right - info.rcTrack.left) - trW) / 2;
        RECT rcRail = { trL, info.rcTrack.top, trL + trW, info.rcTrack.bottom };
        COLORREF railCol = g_dark ? RGB(255, 255, 255) : RGB(15, 23, 42);
        GpFillRoundRect(g, rcRail, (float)trW * 0.5f, railCol, g_dark ? 14 : 12);
    }

    COLORREF thumbCol;
    BYTE thumbAlpha;
    if (g_dark) {
        thumbCol   = g_sbDragging ? RGB(172, 186, 208) : RGB(148, 163, 184);
        thumbAlpha = g_sbDragging ? 205 : (g_sbHover ? 150 : 92);
    } else {
        thumbCol   = g_sbDragging ? RGB(51, 65, 85) : (g_sbHover ? RGB(71, 85, 105) : RGB(100, 116, 139));
        thumbAlpha = g_sbDragging ? 190 : (g_sbHover ? 140 : 88);
    }

    float radius = (float)(info.rcThumb.right - info.rcThumb.left) * 0.5f;
    GpFillRoundRect(g, info.rcThumb, radius, thumbCol, thumbAlpha);
}

// ============================================================
//  自绘按钮 / 复选框（GDI+ 抗锯齿圆角 + 矢量图标 + 内嵌快捷键徽章）
// ============================================================
enum BtnRole {
    ROLE_NORMAL   = 0,
    ROLE_PRIMARY  = 1,
    ROLE_DANGER   = 2,
    ROLE_CHECKBOX = 3,
    ROLE_GHOST    = 4
};

static LRESULT CALLBACK ButtonSubProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp,
                                      UINT_PTR, DWORD_PTR refData);

static void SubclassButton(HWND h, BtnRole role)
{
    if (!h) return;
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)role);
    SetWindowSubclass(h, ButtonSubProc, 100 + (int)role, (DWORD_PTR)role);
}

static inline bool ptr_to_bool(HANDLE v) { return v != nullptr; }

// 为核心按钮绘制极简 GDI+ 矢量图标（不依赖任何图标字体）
static void DrawButtonIcon(Gdiplus::Graphics& g, int ctrlId,
                           float cx, float cy, float sz, COLORREF color)
{
    Gdiplus::Color col = GpColor(color, 235);
    float r = sz * 0.5f;

    if (ctrlId == IDC_BTN_START) {
        // 实心圆润播放三角
        Gdiplus::PointF pts[3] = {
            Gdiplus::PointF(cx - r * 0.55f, cy - r * 0.72f),
            Gdiplus::PointF(cx + r * 0.78f, cy),
            Gdiplus::PointF(cx - r * 0.55f, cy + r * 0.72f)
        };
        Gdiplus::SolidBrush br(col);
        g.FillPolygon(&br, pts, 3);
    } else if (ctrlId == IDC_BTN_STOP) {
        // 圆角停止方块
        float s = sz * 0.66f;
        Gdiplus::GraphicsPath p;
        AddRoundRectPath(p, cx - s * 0.5f, cy - s * 0.5f, s, s, 2.0f);
        Gdiplus::SolidBrush br(col);
        g.FillPath(&br, &p);
    } else if (ctrlId == IDC_BTN_LOAD) {
        // 极简文件夹线性图标
        Gdiplus::Pen pen(col, 1.35f);
        pen.SetLineJoin(Gdiplus::LineJoinRound);
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        Gdiplus::PointF pts[6] = {
            Gdiplus::PointF(cx - r * 0.85f, cy - r * 0.55f),
            Gdiplus::PointF(cx - r * 0.15f, cy - r * 0.55f),
            Gdiplus::PointF(cx + r * 0.08f, cy - r * 0.25f),
            Gdiplus::PointF(cx + r * 0.85f, cy - r * 0.25f),
            Gdiplus::PointF(cx + r * 0.85f, cy + r * 0.65f),
            Gdiplus::PointF(cx - r * 0.85f, cy + r * 0.65f),
        };
        g.DrawPolygon(&pen, pts, 6);
    } else if (ctrlId == IDC_BTN_CLEAR) {
        // 极简关闭/清空圆圈 X
        Gdiplus::Pen pen(col, 1.35f);
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        float d = r * 0.82f;
        g.DrawEllipse(&pen, cx - d, cy - d, d * 2.0f, d * 2.0f);
        float k = r * 0.34f;
        g.DrawLine(&pen, cx - k, cy - k, cx + k, cy + k);
        g.DrawLine(&pen, cx + k, cy - k, cx - k, cy + k);
    } else if (ctrlId == IDC_BTN_SETTINGS) {
        // 极简键盘 / 快捷键图标
        Gdiplus::Pen pen(col, 1.35f);
        pen.SetLineJoin(Gdiplus::LineJoinRound);
        Gdiplus::GraphicsPath p;
        AddRoundRectPath(p, cx - r * 0.9f, cy - r * 0.62f, sz * 0.9f, sz * 0.62f, 2.0f);
        g.DrawPath(&pen, &p);
        g.DrawLine(&pen, cx - r * 0.52f, cy - r * 0.18f, cx - r * 0.22f, cy - r * 0.18f);
        g.DrawLine(&pen, cx + r * 0.02f, cy - r * 0.18f, cx + r * 0.32f, cy - r * 0.18f);
        g.DrawLine(&pen, cx - r * 0.38f, cy + r * 0.22f, cx + r * 0.38f, cy + r * 0.22f);
    } else if (ctrlId == IDC_BTN_TOPMOST) {
        // 极简图钉图标（窗口置顶）
        Gdiplus::Pen pen(col, 1.4f);
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        pen.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawLine(&pen, cx - r * 0.45f, cy - r * 0.78f, cx + r * 0.45f, cy - r * 0.78f);
        g.DrawLine(&pen, cx - r * 0.30f, cy - r * 0.78f, cx - r * 0.48f, cy + r * 0.10f);
        g.DrawLine(&pen, cx + r * 0.30f, cy - r * 0.78f, cx + r * 0.48f, cy + r * 0.10f);
        g.DrawLine(&pen, cx - r * 0.68f, cy + r * 0.10f, cx + r * 0.68f, cy + r * 0.10f);
        g.DrawLine(&pen, cx, cy + r * 0.10f, cx, cy + r * 0.85f);
    } else if (ctrlId == IDC_BTN_THEME) {
        Gdiplus::Pen pen(col, 1.4f);
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        if (g_dark) {
            // 太阳图标（点击切回浅色）
            float cr = r * 0.42f;
            g.DrawEllipse(&pen, cx - cr, cy - cr, cr * 2.0f, cr * 2.0f);
            const float dirs[8][2] = {
                {0,-1},{0,1},{-1,0},{1,0},
                {-0.707f,-0.707f},{0.707f,-0.707f},{-0.707f,0.707f},{0.707f,0.707f}
            };
            for (auto& d : dirs) {
                g.DrawLine(&pen, cx + d[0] * r * 0.68f, cy + d[1] * r * 0.68f,
                                 cx + d[0] * r * 0.95f, cy + d[1] * r * 0.95f);
            }
        } else {
            // 新月图标（点击切到深色）
            Gdiplus::GraphicsPath mp;
            mp.AddArc(cx - r * 0.78f, cy - r * 0.78f, r * 1.56f, r * 1.56f, 45.0f, 250.0f);
            mp.AddArc(cx - r * 0.25f, cy - r * 0.85f, r * 1.25f, r * 1.25f, 275.0f, -195.0f);
            mp.CloseFigure();
            g.DrawPath(&pen, &mp);
        }
    }
}

static void DrawOwnedButton(LPDRAWITEMSTRUCT dis, BtnRole role)
{
    auto scale = [dpi = GetParent(dis->hwndItem) == g_hSettings ? g_settingsDpi : g_dpi](int v) { return MulDiv(v, dpi, 96); };
    HDC targetDc = dis->hDC;
    RECT rc = dis->rcItem;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    DoubleBuffer db(targetDc, w, h);
    HDC dc = db.dc();
    RECT local = { 0, 0, w, h };

    bool disabled = (dis->itemState & ODS_DISABLED) != 0;
    bool pressed  = (dis->itemState & ODS_SELECTED) != 0;
    bool focused  = (dis->itemState & ODS_FOCUS) != 0;
    bool hot      = ptr_to_bool(GetPropW(dis->hwndItem, L"AutoTyperHot"));
    int  ctrlId   = GetDlgCtrlID(dis->hwndItem);

    // 判断外围背景（顶栏工具按钮与设置窗底部按钮贴 bg，主窗卡片内按钮贴 surface）
    HWND parent = GetParent(dis->hwndItem);
    bool isTopBarBtn = (ctrlId == IDC_BTN_TOPMOST || ctrlId == IDC_BTN_THEME);
    bool onBg = (parent == g_hSettings) || isTopBarBtn;
    FillRect(dc, &local, onBg ? g_brBg : g_brSurface);

    COLORREF bg = g_pal.surface;
    COLORREF fg = g_pal.text;
    COLORREF bd = g_pal.border;
    bool drawBorder = true;
    bool activeDanger = (role == ROLE_DANGER) && IsTypingActive();
    bool isTopmostOn  = (ctrlId == IDC_BTN_TOPMOST) && g_topmost;

    if (role == ROLE_PRIMARY) {
        bg = pressed ? g_pal.accentDown : (hot ? g_pal.accentHot : g_pal.accent);
        fg = g_pal.accentText;
        bd = bg;
        drawBorder = false;
    } else if (role == ROLE_DANGER) {
        if (activeDanger) {
            bg = pressed ? g_pal.dangerHot : (hot ? g_pal.dangerHot : g_pal.danger);
            fg = g_pal.accentText;
            bd = bg;
            drawBorder = false;
        } else {
            bg = pressed ? g_pal.dangerSoft : (hot ? g_pal.dangerSoft : g_pal.surface);
            fg = (hot || pressed) ? g_pal.danger : g_pal.textSub;
            bd = (hot || pressed) ? g_pal.dangerBorder : g_pal.border;
        }
    } else if (isTopmostOn) {
        bg = g_pal.accentSoft;
        fg = g_dark ? g_pal.accentHot : g_pal.accent;
        bd = g_pal.accentBorder;
        drawBorder = true;
    } else if (isTopBarBtn) {
        bg = pressed ? g_pal.surfaceDown : (hot ? g_pal.surface : g_pal.surfaceSub);
        fg = (hot || pressed) ? g_pal.text : g_pal.textSub;
        bd = (hot || pressed) ? g_pal.borderHover : g_pal.border;
        drawBorder = true;
    } else if (role == ROLE_GHOST) {
        bg = pressed ? g_pal.surfaceDown : (hot ? g_pal.surfaceHover : g_pal.surface);
        fg = (ctrlId == IDC_BTN_CLEAR && hot) ? g_pal.danger : g_pal.textSub;
        bd = (hot || pressed) ? g_pal.border : g_pal.surface;
        drawBorder = (hot || pressed);
    } else {
        bg = pressed ? g_pal.surfaceDown : (hot ? g_pal.surfaceHover : g_pal.surface);
        fg = g_pal.text;
        bd = (hot || pressed) ? g_pal.borderHover : g_pal.border;
    }

    if (disabled) {
        bg = g_pal.surfaceSub;
        fg = g_pal.textDim;
        bd = g_pal.border;
        drawBorder = true;
    }

    float radius = (float)(isTopBarBtn ? scale(8) : ((role == ROLE_GHOST) ? scale(6) : scale(8)));
    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        RECT btnRc = { 0, 0, w, h };
        if (role == ROLE_PRIMARY && !disabled) {
            // 现代微渐变主按钮 + 顶部柔和光泽线
            Gdiplus::GraphicsPath path;
            AddRoundRectPath(path, 0.0f, 0.0f, (float)w, (float)h, radius);
            COLORREF cTop = pressed ? g_pal.accentDown : (hot ? g_pal.accent : g_pal.accentTop);
            COLORREF cBot = pressed ? g_pal.accentDown : (hot ? g_pal.accentHot : g_pal.accent);
            Gdiplus::LinearGradientBrush lgb(
                Gdiplus::PointF(0.0f, 0.0f), Gdiplus::PointF(0.0f, (float)h),
                GpColor(cTop, 255), GpColor(cBot, 255));
            g.FillPath(&lgb, &path);
            if (!pressed) {
                RECT hi = { 1, 1, w - 1, h - 1 };
                GpStrokeRoundRect(g, hi, radius - 0.5f, RGB(255, 255, 255), 1.0f, 38);
            }
        } else {
            GpFillRoundRect(g, btnRc, radius, bg, 255);
            if (drawBorder) {
                GpStrokeRoundRect(g, btnRc, radius, bd, 1.0f, 255);
            }
        }
        if (focused && !disabled) {
            RECT fr = btnRc;
            InflateRect(&fr, -scale(2), -scale(2));
            COLORREF ringCol = (role == ROLE_PRIMARY || activeDanger) ? g_pal.accentText : g_pal.accent;
            GpStrokeRoundRect(g, fr, radius - 1.5f, ringCol, 1.2f, 150);
        }
    }

    // 拆解文字与快捷键括号（例如 "开始输入  (F9)" -> "开始输入" + 键帽 "F9"）
    wchar_t raw[256] = L"";
    GetWindowTextW(dis->hwndItem, raw, 256);
    std::wstring label = raw;
    std::wstring badge;

    size_t lpPos = label.rfind(L'(');
    if (lpPos != std::wstring::npos && label.back() == L')' && lpPos + 1 < label.size() - 1) {
        badge = label.substr(lpPos + 1, label.size() - lpPos - 2);
        label = label.substr(0, lpPos);
        while (!label.empty() && label.back() == L' ') label.pop_back();
    }

    bool hasIcon = (ctrlId == IDC_BTN_START || ctrlId == IDC_BTN_STOP ||
                    ctrlId == IDC_BTN_LOAD  || ctrlId == IDC_BTN_CLEAR ||
                    ctrlId == IDC_BTN_SETTINGS || ctrlId == IDC_BTN_TOPMOST ||
                    ctrlId == IDC_BTN_THEME);

    HFONT font = (parent != g_hSettings && role == ROLE_PRIMARY && g_fontMedium) ? g_fontMedium :
                 (HFONT)SendMessageW(dis->hwndItem, WM_GETFONT, 0, 0);
    if (!font) font = g_font;

    HGDIOBJ oldFont = SelectObject(dc, font);
    SIZE lblSz{};
    GetTextExtentPoint32W(dc, label.c_str(), (int)label.size(), &lblSz);

    int iconW   = hasIcon ? scale(13) : 0;
    int iconGap = hasIcon ? scale(6)  : 0;

    int badgeW = 0, badgeH = 0, badgeGap = 0;
    if (!badge.empty()) {
        SelectObject(dc, g_fontBadge ? g_fontBadge : g_fontSmall);
        SIZE bSz{};
        GetTextExtentPoint32W(dc, badge.c_str(), (int)badge.size(), &bSz);
        badgeW   = bSz.cx + scale(12);
        badgeH   = scale(19);
        badgeGap = scale(8);
    }

    int totalW = iconW + iconGap + lblSz.cx + badgeGap + badgeW;
    int startX = (w - totalW) / 2;
    if (startX < scale(8)) startX = scale(8);
    int pressDy = pressed ? 1 : 0;

    // 1) 图标
    if (hasIcon) {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        DrawButtonIcon(g, ctrlId,
                       (float)(startX + iconW / 2),
                       (float)(h / 2 + pressDy),
                       (float)iconW, fg);
        startX += iconW + iconGap;
    }

    // 2) 主文字
    SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, fg);
    RECT rLbl = { startX, pressDy, startX + lblSz.cx + scale(2), h + pressDy };
    DrawTextW(dc, label.c_str(), -1, &rLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    startX += lblSz.cx + badgeGap;

    // 3) 内嵌快捷键键帽徽章
    if (!badge.empty()) {
        int by = (h - badgeH) / 2 + pressDy;
        RECT rBadge = { startX, by, startX + badgeW, by + badgeH };
        {
            Gdiplus::Graphics g(dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            if (role == ROLE_PRIMARY || activeDanger) {
                GpFillRoundRect(g, rBadge, (float)scale(4), RGB(255, 255, 255), 42);
                GpStrokeRoundRect(g, rBadge, (float)scale(4), RGB(255, 255, 255), 1.0f, 80);
            } else {
                COLORREF bFill = (hot || pressed) ? g_pal.surface : g_pal.surfaceSub;
                GpFillRoundRect(g, rBadge, (float)scale(4), bFill, 255);
                GpStrokeRoundRect(g, rBadge, (float)scale(4),
                                  (hot || pressed) ? g_pal.dangerBorder : g_pal.border, 1.0f, 220);
            }
        }
        SelectObject(dc, g_fontBadge ? g_fontBadge : g_fontSmall);
        SetTextColor(dc, (role == ROLE_PRIMARY || activeDanger) ? g_pal.accentText : fg);
        DrawTextW(dc, badge.c_str(), -1, &rBadge, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    if (oldFont) SelectObject(dc, oldFont);
    db.flush(rc.left, rc.top);
}

static void DrawOwnedCheckbox(LPDRAWITEMSTRUCT dis)
{
    auto scale = [dpi = GetParent(dis->hwndItem) == g_hSettings ? g_settingsDpi : g_dpi](int v) { return MulDiv(v, dpi, 96); };
    HDC targetDc = dis->hDC;
    RECT rc = dis->rcItem;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    DoubleBuffer db(targetDc, w, h);
    HDC dc = db.dc();
    RECT local = { 0, 0, w, h };

    // 主窗与设置窗里的开关胶囊均位于卡片表面上
    FillRect(dc, &local, g_brSurface);

    bool checked  = IsChecked(dis->hwndItem);
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;
    bool hot      = ptr_to_bool(GetPropW(dis->hwndItem, L"AutoTyperHot"));

    RECT pillRc = { 0, 1, w, h - 1 };
    float pillR = (float)(h - 2) * 0.5f;
    int dotD = scale(14);
    int dotX = scale(8);
    int dotY = (h - dotD) / 2;

    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        if (checked) {
            COLORREF fill = disabled ? g_pal.surfaceSub : g_pal.accentSoft;
            COLORREF bd   = disabled ? g_pal.border : (hot ? g_pal.accent : g_pal.accentBorder);
            GpFillRoundRect(g, pillRc, pillR, fill, 255);
            GpStrokeRoundRect(g, pillRc, pillR, bd, 1.0f, 255);

            // 左侧圆形勾选徽章
            COLORREF dotCol = disabled ? g_pal.border : (hot ? g_pal.accentHot : g_pal.accent);
            Gdiplus::SolidBrush dotBr(GpColor(dotCol, 255));
            g.FillEllipse(&dotBr, (float)dotX, (float)dotY, (float)dotD, (float)dotD);

            Gdiplus::Pen checkPen(GpColor(g_pal.accentText, 255), 1.6f);
            checkPen.SetStartCap(Gdiplus::LineCapRound);
            checkPen.SetEndCap(Gdiplus::LineCapRound);
            checkPen.SetLineJoin(Gdiplus::LineJoinRound);
            Gdiplus::PointF pts[3] = {
                Gdiplus::PointF(dotX + dotD * 0.25f, dotY + dotD * 0.52f),
                Gdiplus::PointF(dotX + dotD * 0.44f, dotY + dotD * 0.72f),
                Gdiplus::PointF(dotX + dotD * 0.76f, dotY + dotD * 0.30f)
            };
            g.DrawLines(&checkPen, pts, 3);
        } else {
            COLORREF fill = hot ? g_pal.surfaceHover : g_pal.surfaceSub;
            COLORREF bd   = disabled ? g_pal.border : (hot ? g_pal.borderHover : g_pal.border);
            GpFillRoundRect(g, pillRc, pillR, fill, 255);
            GpStrokeRoundRect(g, pillRc, pillR, bd, 1.0f, 255);

            // 未勾选态：克制空心圆环
            Gdiplus::Pen ringPen(GpColor(hot ? g_pal.textSub : g_pal.borderHover, 255), 1.3f);
            g.DrawEllipse(&ringPen, (float)dotX + 0.8f, (float)dotY + 0.8f,
                          (float)dotD - 1.6f, (float)dotD - 1.6f);
        }
    }

    wchar_t text[256] = L"";
    GetWindowTextW(dis->hwndItem, text, 256);

    SetBkMode(dc, TRANSPARENT);
    COLORREF txtCol = disabled ? g_pal.textDim :
                      (checked ? (g_dark ? g_pal.text : g_pal.accent) :
                                 (hot ? g_pal.text : g_pal.textSub));
    SetTextColor(dc, txtCol);

    HFONT font = (HFONT)SendMessageW(dis->hwndItem, WM_GETFONT, 0, 0);
    HGDIOBJ oldFont = font ? SelectObject(dc, font) : nullptr;

    RECT tr = { dotX + dotD + scale(6), 0, w - scale(8), h };
    DrawTextW(dc, text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    if (oldFont) SelectObject(dc, oldFont);
    db.flush(rc.left, rc.top);
}

static LRESULT CALLBACK ButtonSubProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp,
                                      UINT_PTR, DWORD_PTR)
{
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;

    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT tme{};
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hWnd;
        TrackMouseEvent(&tme);
        if (!GetPropW(hWnd, L"AutoTyperHot")) {
            SetPropW(hWnd, L"AutoTyperHot", (HANDLE)1);
            InvalidateRect(hWnd, nullptr, FALSE);
        }
        break;
    }

    case WM_MOUSELEAVE:
        RemovePropW(hWnd, L"AutoTyperHot");
        InvalidateRect(hWnd, nullptr, FALSE);
        break;

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursor(nullptr, IDC_HAND));
            return TRUE;
        }
        break;

    default:
        break;
    }
    return DefSubclassProc(hWnd, msg, wp, lp);
}

// ============================================================
//  设置窗口（双卡片现代布局）
// ============================================================
static void ApplySettings(HWND hDlg)
{
    bool startEnabled = g_capStart.vk != 0;
    bool stopEnabled  = g_capStop.vk  != 0;

    if (startEnabled && stopEnabled &&
        g_capStart.mods == g_capStop.mods && g_capStart.vk == g_capStop.vk) {
        MessageBoxW(hDlg, L"“开始”和“停止”不能是同一个组合键。", L"快捷键冲突", MB_ICONWARNING | MB_OK);
        return;
    }
    if (!startEnabled && !stopEnabled) {
        if (MessageBoxW(hDlg, L"两个热键都被禁用了，之后只能用按钮操作。确定继续？",
                        L"提示", MB_ICONQUESTION | MB_YESNO) != IDYES)
            return;
    }

    Hotkey oldStart = g_hkStart, oldStop = g_hkStop;
    g_hkStart = g_capStart;
    g_hkStop  = g_capStop;

    if (g_hkStartOK) { UnregisterHotKey(g_hMain, 1); g_hkStartOK = false; }
    if (g_hkStopOK)  { UnregisterHotKey(g_hMain, 2); g_hkStopOK  = false; }

    LRESULT r1 = (g_hkStart.vk != 0)
        ? RegisterHotKey(g_hMain, 1, g_hkStart.mods, g_hkStart.vk) : 0;
    LRESULT r2 = (g_hkStop.vk != 0)
        ? RegisterHotKey(g_hMain, 2, g_hkStop.mods, g_hkStop.vk) : 0;

    bool okStart = (g_hkStart.vk == 0) || r1;
    bool okStop  = (g_hkStop.vk  == 0) || r2;

    if (!okStart || !okStop) {
        if (okStart && g_hkStart.vk != 0) UnregisterHotKey(g_hMain, 1);
        if (okStop  && g_hkStop.vk  != 0) UnregisterHotKey(g_hMain, 2);
        g_hkStart = oldStart;
        g_hkStop  = oldStop;
        g_hkStartOK = false;
        g_hkStopOK  = false;
        RegisterHotkeys(g_hMain);

        std::wstring bad;
        if (!okStart) bad += L"“开始”：" + HotkeyToString(g_capStart) + L"\r\n";
        if (!okStop)  bad += L"“停止”：" + HotkeyToString(g_capStop) + L"\r\n";
        std::wstring msg = L"以下组合键被系统或其他程序占用，注册失败：\r\n\r\n" + bad +
                           L"\r\n请换一组再试。";
        MessageBoxW(hDlg, msg.c_str(), L"注册失败", MB_ICONERROR | MB_OK);
        return;
    }

    g_hkStartOK = okStart;
    g_hkStopOK  = okStop;

    HWND chk = GetDlgItem(hDlg, IDC_CHK_HUMANIZE);
    bool wantHumanize = chk && GetPropW(chk, L"AutoTyperChecked") != nullptr;
    if (wantHumanize != g_typeOpts.humanize.enabled) {
        g_typeOpts.humanize.enabled = wantHumanize;
        SaveTypingConfig(g_typeOpts);
    }

    SaveConfig();
    UpdateHotkeyLabels();
    if (g_hHint) InvalidateRect(g_hHint, nullptr, FALSE);
    SetStatus(L"设置已更新并保存。", ST_SUCCESS);
    DestroyWindow(hDlg);
    g_hSettings = nullptr;
}

static LRESULT CALLBACK SettingsProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_DPICHANGED:
    case WM_CREATE: {
        bool resizing = msg == WM_DPICHANGED;
        int dpi = resizing ? HIWORD(wp) : WindowDpi(hWnd);
        g_settingsDpi = dpi;
        if (resizing) ApplyDpiRect(hWnd, lp);
        HFONT old[] = { g_setFont, g_setFontMedium, g_setFontSmall, g_setFontMono };
        auto D = [dpi](int v) { return MulDiv(v, dpi, 96); };

        g_setFont       = CreateAppFont(95,  dpi, FW_NORMAL);
        g_setFontMedium = CreateAppFont(95,  dpi, FW_SEMIBOLD);
        g_setFontSmall  = CreateAppFont(85,  dpi, FW_NORMAL);
        g_setFontMono   = CreateAppFont(100, dpi, FW_SEMIBOLD, true);

        RECT crc{};
        GetClientRect(hWnd, &crc);
        int cw = crc.right;
        int m  = D(16);
        int cardW = cw - 2 * m;

        // 卡片 1：全局快捷键
        g_setLayout.rcHotkeyCard = { m, D(14), m + cardW, D(236) };
        int boxX = m + D(108);
        int boxW = cardW - D(124);
        int boxH = D(32);

        g_setLayout.rcBoxStart = { boxX, D(48), boxX + boxW, D(48) + boxH };
        g_setLayout.rcBoxStop  = { boxX, D(90), boxX + boxW, D(90) + boxH };
        g_setLayout.rcTipBox   = { m + D(14), D(134), m + cardW - D(14), D(222) };

        // 卡片 2：高级选项
        g_setLayout.rcAdvCard  = { m, D(248), m + cardW, D(296) };

        int editH = MeasureFontHeight(hWnd, g_setFontMono) + D(2);
        if (editH > boxH - D(6)) editH = boxH - D(6);
        int editOffY = (boxH - editH) / 2;

        // 跨屏时保留原控件及尚未确认的快捷键和复选状态。
        auto place = [hWnd, resizing](LPCWSTR cls, LPCWSTR text, DWORD style,
                                      int x, int y, int w, int h, int id) {
            if (!resizing)
                return CreateWindowExW(0, cls, text, style, x, y, w, h, hWnd,
                                       (HMENU)(INT_PTR)id, g_hInst, nullptr);
            HWND child = GetDlgItem(hWnd, id);
            MoveWindow(child, x, y, w, h, FALSE);
            return child;
        };

        HWND lblStart = place(L"STATIC", L"开始输入",
            WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
            m + D(16), g_setLayout.rcBoxStart.top, D(84), boxH,
            IDC_LBL_START);

        g_hBoxStart = place(L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | ES_READONLY | ES_CENTER | WS_TABSTOP,
            g_setLayout.rcBoxStart.left + D(8), g_setLayout.rcBoxStart.top + editOffY,
            boxW - D(16), editH, IDC_BOX_START);

        HWND lblStop = place(L"STATIC", L"停止输入",
            WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
            m + D(16), g_setLayout.rcBoxStop.top, D(84), boxH,
            IDC_LBL_STOP);

        g_hBoxStop = place(L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | ES_READONLY | ES_CENTER | WS_TABSTOP,
            g_setLayout.rcBoxStop.left + D(8), g_setLayout.rcBoxStop.top + editOffY,
            boxW - D(16), editH, IDC_BOX_STOP);

        HWND tip = place(L"STATIC",
            L"点击上方快捷键框后直接按下按键即可设置：\r\n"
            L"· 支持单键（F1–F24、Pause、PrtSc、媒体键）及组合键（如 Alt+F8、Ctrl+Shift+F9）\r\n"
            L"· Backspace / Delete 禁用热键；字符键须搭配修饰键以防干扰正常打字",
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            g_setLayout.rcTipBox.left + D(10), g_setLayout.rcTipBox.top + D(8),
            (g_setLayout.rcTipBox.right - g_setLayout.rcTipBox.left) - D(20),
            (g_setLayout.rcTipBox.bottom - g_setLayout.rcTipBox.top) - D(14),
            IDC_SET_TIP);

        HWND chkHumanize = place(L"BUTTON", L"拟人化节奏（逐字输入、带自然停顿）",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | BS_AUTOCHECKBOX | WS_TABSTOP,
            m + D(14), g_setLayout.rcAdvCard.top + D(10), D(286), D(28),
            IDC_CHK_HUMANIZE);

        int btnY = D(312);
        int btnH = D(34);
        HWND btnDefault = place(L"BUTTON", L"恢复默认",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
            m, btnY, D(96), btnH, IDC_BTN_DEFAULT);

        HWND btnCancel = place(L"BUTTON", L"取消",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
            cw - m - D(88) - D(8) - D(88), btnY, D(88), btnH, IDCANCEL);

        HWND btnOk = place(L"BUTTON", L"确定",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | BS_DEFPUSHBUTTON | WS_TABSTOP,
            cw - m - D(88), btnY, D(88), btnH, IDOK);

        SendMessageW(lblStart,    WM_SETFONT, (WPARAM)g_setFont,      TRUE);
        SendMessageW(lblStop,     WM_SETFONT, (WPARAM)g_setFont,      TRUE);
        SendMessageW(g_hBoxStart, WM_SETFONT, (WPARAM)g_setFontMono,  TRUE);
        SendMessageW(g_hBoxStop,  WM_SETFONT, (WPARAM)g_setFontMono,  TRUE);
        SendMessageW(tip,         WM_SETFONT, (WPARAM)g_setFontSmall, TRUE);
        SendMessageW(chkHumanize, WM_SETFONT, (WPARAM)g_setFont,      TRUE);
        SendMessageW(btnDefault,  WM_SETFONT, (WPARAM)g_setFont,      TRUE);
        SendMessageW(btnOk,       WM_SETFONT, (WPARAM)g_setFontMedium,TRUE);
        SendMessageW(btnCancel,   WM_SETFONT, (WPARAM)g_setFont,      TRUE);

        if (resizing) {
            for (HFONT font : old) if (font) DeleteObject(font);
            RedrawWindow(hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
            return 0;
        }

        SubclassEdit(g_hBoxStart);
        SubclassEdit(g_hBoxStop);

        SubclassButton(chkHumanize, ROLE_CHECKBOX);
        SubclassButton(btnDefault,  ROLE_NORMAL);
        SubclassButton(btnOk,       ROLE_PRIMARY);
        SubclassButton(btnCancel,   ROLE_NORMAL);

        SetPropW(chkHumanize, L"AutoTyperChecked",
                 g_typeOpts.humanize.enabled ? (HANDLE)1 : nullptr);

        SetWindowLongPtrW(g_hBoxStart, GWLP_USERDATA, 1);
        SetWindowLongPtrW(g_hBoxStop,  GWLP_USERDATA, 2);
        SetWindowSubclass(g_hBoxStart, CaptureBoxProc, 1, 1);
        SetWindowSubclass(g_hBoxStop,  CaptureBoxProc, 2, 2);

        g_capStart = g_hkStart;
        g_capStop  = g_hkStop;
        SetWindowTextW(g_hBoxStart, HotkeyToString(g_capStart).c_str());
        SetWindowTextW(g_hBoxStop,  HotkeyToString(g_capStop).c_str());

        g_captureTarget = 0;

        ApplyWindowChrome(hWnd, g_dark);
        ApplyWindowIcons(hWnd, g_dark);
        return 0;
    }

    case WM_LBUTTONDOWN: {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        if (PtInRect(&g_setLayout.rcBoxStart, pt)) {
            SetFocus(g_hBoxStart);
            return 0;
        }
        if (PtInRect(&g_setLayout.rcBoxStop, pt)) {
            SetFocus(g_hBoxStop);
            return 0;
        }
        break;
    }

    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == IDC_CHK_HUMANIZE && HIWORD(wp) == BN_CLICKED) {
            HWND ctl = (HWND)lp;
            SetPropW(ctl, L"AutoTyperChecked",
                     GetPropW(ctl, L"AutoTyperChecked") ? nullptr : (HANDLE)1);
            InvalidateRect(ctl, nullptr, FALSE);
            return 0;
        }
        if (id == IDOK)        { ApplySettings(hWnd); return 0; }
        if (id == IDCANCEL)    { DestroyWindow(hWnd); g_hSettings = nullptr; return 0; }
        if (id == IDC_BTN_DEFAULT && HIWORD(wp) == BN_CLICKED) {
            g_capStart.mods = 0;
            g_capStart.vk = VK_F9;
            g_capStop.mods = 0;
            g_capStop.vk = VK_F10;
            SetWindowTextW(g_hBoxStart, HotkeyToString(g_capStart).c_str());
            SetWindowTextW(g_hBoxStop,  HotkeyToString(g_capStop).c_str());
            return 0;
        }
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        auto scale = [dpi = g_settingsDpi](int v) { return MulDiv(v, dpi, 96); };
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc{};
        GetClientRect(hWnd, &rc);
        DoubleBuffer db(hdc, rc.right, rc.bottom);
        HDC dc = db.dc();

        FillRect(dc, &rc, g_brBg);

        {
            Gdiplus::Graphics g(dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

            // 卡片 1 & 2
            GpDrawCard(g, g_setLayout.rcHotkeyCard, (float)scale(12), g_pal.surface, false);
            GpDrawCard(g, g_setLayout.rcAdvCard,    (float)scale(12), g_pal.surface, false);

            // 两个快捷键捕获框外框
            bool f1 = g_hBoxStart && GetPropW(g_hBoxStart, L"AutoTyperFocused") != nullptr;
            bool f2 = g_hBoxStop  && GetPropW(g_hBoxStop,  L"AutoTyperFocused") != nullptr;
            GpFillRoundRect(g, g_setLayout.rcBoxStart, (float)scale(7),
                            f1 ? g_pal.accentSoft : g_pal.surface, 255);
            GpStrokeRoundRect(g, g_setLayout.rcBoxStart, (float)scale(7),
                              f1 ? g_pal.accent : g_pal.border, f1 ? 1.5f : 1.0f, 255);

            GpFillRoundRect(g, g_setLayout.rcBoxStop, (float)scale(7),
                            f2 ? g_pal.accentSoft : g_pal.surface, 255);
            GpStrokeRoundRect(g, g_setLayout.rcBoxStop, (float)scale(7),
                              f2 ? g_pal.accent : g_pal.border, f2 ? 1.5f : 1.0f, 255);

            // 提示说明浅底子框
            GpFillRoundRect(g, g_setLayout.rcTipBox, (float)scale(7), g_pal.surfaceSub, 255);
        }

        // 卡片 1 标题
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, g_pal.text);
        HGDIOBJ oldF = SelectObject(dc, g_setFontMedium ? g_setFontMedium : g_font);
        RECT rTitle = {
            g_setLayout.rcHotkeyCard.left + scale(16),
            g_setLayout.rcHotkeyCard.top + scale(12),
            g_setLayout.rcHotkeyCard.right - scale(16),
            g_setLayout.rcHotkeyCard.top + scale(36)
        };
        DrawTextW(dc, L"全局快捷键", -1, &rTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (oldF) SelectObject(dc, oldF);

        db.flush();
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        HWND ctl = (HWND)lp;
        SetBkMode(dc, TRANSPARENT);
        if (ctl == g_hBoxStart || ctl == g_hBoxStop) {
            bool foc = GetPropW(ctl, L"AutoTyperFocused") != nullptr;
            SetBkMode(dc, OPAQUE);
            SetBkColor(dc, foc ? g_pal.accentSoft : g_pal.surface);
            SetTextColor(dc, foc ? g_pal.accent : g_pal.text);
            return (LRESULT)(foc ? g_brAccentSoft : g_brSurface);
        }
        if (GetDlgCtrlID(ctl) == IDC_SET_TIP) {
            SetTextColor(dc, g_pal.textSub);
            return (LRESULT)g_brSurfaceSub;
        }
        SetTextColor(dc, g_pal.textSub);
        return (LRESULT)g_brSurface;
    }

    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        HWND ctl = (HWND)lp;
        bool foc = GetPropW(ctl, L"AutoTyperFocused") != nullptr;
        SetBkColor(dc, foc ? g_pal.accentSoft : g_pal.editBg);
        SetTextColor(dc, foc ? g_pal.accent : g_pal.editText);
        return (LRESULT)(foc ? g_brAccentSoft : g_brEdit);
    }

    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT dis = (LPDRAWITEMSTRUCT)lp;
        if (!dis || dis->CtlType != ODT_BUTTON) break;
        LONG_PTR roleRaw = GetWindowLongPtrW(dis->hwndItem, GWLP_USERDATA);
        if ((BtnRole)roleRaw == ROLE_CHECKBOX) DrawOwnedCheckbox(dis);
        else                                   DrawOwnedButton(dis, (BtnRole)roleRaw);
        return TRUE;
    }

    case WM_CLOSE:
        DestroyWindow(hWnd);
        g_hSettings = nullptr;
        return 0;

    case WM_DESTROY:
        if (g_setFont)       { DeleteObject(g_setFont);       g_setFont = nullptr; }
        if (g_setFontMedium) { DeleteObject(g_setFontMedium); g_setFontMedium = nullptr; }
        if (g_setFontSmall)  { DeleteObject(g_setFontSmall);  g_setFontSmall = nullptr; }
        if (g_setFontMono)   { DeleteObject(g_setFontMono);   g_setFontMono = nullptr; }
        g_hSettings = nullptr;
        return 0;

    default:
        break;
    }
    return DefWindowProcW(hWnd, msg, wp, lp);
}

static void ShowSettings(HWND owner)
{
    if (g_hSettings) {
        SetForegroundWindow(g_hSettings);
        return;
    }

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = SettingsProc;
    wc.hInstance = g_hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kSetClass;
    RegisterClassExW(&wc);

    RECT wr = { 0, 0, S(464), S(362) };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    DWORD exStyle = WS_EX_DLGMODALFRAME;
    using AdjustFn = BOOL (WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    auto adjust = reinterpret_cast<AdjustFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi"));
    if (!adjust || !adjust(&wr, style, FALSE, exStyle, g_dpi))
        AdjustWindowRectEx(&wr, style, FALSE, exStyle);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;

    RECT mrc;
    GetWindowRect(owner, &mrc);
    int x = mrc.left + (mrc.right - mrc.left - w) / 2;
    int y = mrc.top + (mrc.bottom - mrc.top - h) / 2;

    g_hSettings = CreateWindowExW(
        exStyle, kSetClass, L"快捷键与高级设置",
        style, x, y, w, h, owner, nullptr, g_hInst, nullptr);
    if (!g_hSettings) return;

    ShowWindow(g_hSettings, SW_SHOW);
    UpdateWindow(g_hSettings);
    SetForegroundWindow(g_hSettings);
}

// ============================================================
//  倒计时浮窗（高对比午夜蓝圆角胶囊 + 环形进度 + 取消提示）
// ============================================================
static LRESULT CALLBACK CountProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        DoubleBuffer db(hdc, w, h);
        HDC dc = db.dc();

        {
            Gdiplus::Graphics g(dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

            // 深午夜蓝卡片底 + 精致高光描边
            Gdiplus::SolidBrush bgBr(GpColor(g_pal.countBg, 255));
            g.FillRectangle(&bgBr, 0, 0, w, h);
            GpStrokeRoundRect(g, rc, (float)S(12), g_pal.countBorder, 1.5f, 220);

            // 左侧圆环进度（轨道 + 亮蓝进度弧）
            float ringD = (float)S(64);
            float rx = (float)S(20);
            float ry = (h - ringD) * 0.5f;
            float strokeW = (float)S(4);

            Gdiplus::Pen trackPen(GpColor(g_pal.countBorder, 180), strokeW);
            g.DrawEllipse(&trackPen, rx, ry, ringD, ringD);

            float ratio = 1.0f;
            if (g_countdownTotal > 0) {
                ratio = (float)g_countdownLeft / (float)g_countdownTotal;
                if (ratio < 0.0f) ratio = 0.0f;
                if (ratio > 1.0f) ratio = 1.0f;
            }
            Gdiplus::Pen arcPen(GpColor(RGB(59, 130, 246), 255), strokeW);
            arcPen.SetStartCap(Gdiplus::LineCapRound);
            arcPen.SetEndCap(Gdiplus::LineCapRound);
            g.DrawArc(&arcPen, rx, ry, ringD, ringD, -90.0f, 360.0f * ratio);
        }

        // 圆环内倒计时大数字
        wchar_t num[32];
        swprintf_s(num, L"%d", g_countdownLeft);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, g_pal.countText);
        HGDIOBJ old = SelectObject(dc, g_countFont);
        RECT rNum = { S(20), (h - S(64)) / 2 - S(1), S(20) + S(64), (h + S(64)) / 2 };
        DrawTextW(dc, num, -1, &rNum, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        // 右侧标题 + 副标题（与左侧圆环绝对垂直居中）
        int tx = S(100);
        SelectObject(dc, g_countFontSmall);
        SetTextColor(dc, g_pal.countText);
        RECT rTitle = { tx, S(24), w - S(16), S(50) };
        DrawTextW(dc, L"请切换到目标窗口…", -1, &rTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SelectObject(dc, g_countFontSub ? g_countFontSub : g_fontSmall);
        SetTextColor(dc, g_pal.countSub);
        std::wstring cancelTip = L"即将自动逐字键入";
        if (g_hkStop.vk != 0) cancelTip = L"按 " + HotkeyToString(g_hkStop) + L" 取消发送";
        RECT rSub = { tx, S(52), w - S(16), S(74) };
        DrawTextW(dc, cancelTip.c_str(), -1, &rSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SelectObject(dc, old);
        db.flush();
        EndPaint(hWnd, &ps);
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(hWnd, msg, wp, lp);
}

static void CreateCountdownWindow()
{
    if (g_hCountdown) return;
    int w = S(296), h = S(96);
    g_hCountdown = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED,
        kCountClass, L"倒计时", WS_POPUP,
        0, 0, w, h, nullptr, nullptr, g_hInst, nullptr);
    if (g_hCountdown) {
        SetLayeredWindowAttributes(g_hCountdown, 0, 245, LWA_ALPHA);
        ApplyWindowChrome(g_hCountdown, true, true);
        HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, S(24), S(24));
        if (rgn) SetWindowRgn(g_hCountdown, rgn, FALSE);
    }
}

static void ShowCountdownWindow()
{
    CreateCountdownWindow();
    if (!g_hCountdown) return;

    int sw = GetSystemMetrics(SM_CXSCREEN);
    int w = S(296), h = S(96);
    int x = (sw - w) / 2;
    int y = S(64);

    SetWindowPos(g_hCountdown, HWND_TOPMOST, x, y, w, h,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_hCountdown, nullptr, FALSE);
    UpdateWindow(g_hCountdown);
}

static void HideCountdownWindow()
{
    if (g_hCountdown) ShowWindow(g_hCountdown, SW_HIDE);
    g_countdownLeft = 0;
    RefreshActionButtons();
}

// ============================================================
//  发送流程
// ============================================================
static void JoinWorker()
{
    if (g_worker.joinable()) g_worker.join();
}

static void StartWorkerNow()
{
    if (g_pending.empty()) return;

    JoinWorker();

    g_stop = false;
    std::wstring text = std::move(g_pending);
    g_pending.clear();

    at::TypingOptions opts = g_typeOpts;
    opts.intervalMs    = GetSpeedMs();
    opts.forceEnglish  = IsChecked(g_hChkEnglish);
    opts.restoreLayout = opts.forceEnglish;
    opts.enterAfter    = IsChecked(g_hChkEnter);

    g_running = true;
    RefreshActionButtons();

    std::wstring stopTip = (g_hkStop.vk != 0)
        ? (L"正在输入…（按 " + HotkeyToString(g_hkStop) + L" 或点击“停止”中止）")
        : L"正在输入…（点击“停止”中止）";
    SetStatus(stopTip.c_str(), ST_RUNNING);

    g_worker = std::thread([text = std::move(text), opts]() {
        at::TypingReport rep = TypingWorker(text, opts);
        PostMessageW(g_hMain, WM_APP_DONE, (WPARAM)rep.status,
                     (LPARAM)rep.blockedEvents);
    });
}

static void BeginTyping()
{
    if (g_running.load()) {
        SetStatus(L"正在输入中，请先停止。", ST_WARN);
        return;
    }

    std::wstring text = ReadEdit(g_hEdit);
    if (text.empty()) {
        SetStatus(L"文本框为空，没有可输入的内容。", ST_WARN);
        MessageBeep(MB_ICONWARNING);
        return;
    }

    g_pending = std::move(text);
    g_stop = false;
    g_restoreAfter = IsChecked(g_hChkRestore);

    g_countdownLeft  = GetCountdownSec();
    g_countdownTotal = g_countdownLeft;

    if (g_countdownLeft <= 0) {
        HideCountdownWindow();
        ShowWindow(g_hMain, SW_MINIMIZE);
        StartWorkerNow();
        return;
    }

    SetStatus(L"倒计时中…请切换到目标窗口", ST_COUNTDOWN);
    RefreshActionButtons();
    ShowCountdownWindow();
    ShowWindow(g_hMain, SW_MINIMIZE);
    SetTimer(g_hMain, TIMER_COUNTDOWN, 1000, nullptr);
}

// 可选提权：只在注入失败后询问，绝不默认强制
static bool OfferElevate(HWND owner)
{
    at::IntegrityInfo probe = at::ProbeForegroundIntegrity();
    if (probe.self >= SECURITY_MANDATORY_HIGH_RID) {
        SetStatus(L"已具备管理员权限，但仍被拦截（可能是安全桌面或受保护进程）。", ST_ERROR);
        return false;
    }

    int r = MessageBoxW(owner,
        L"键鼠注入被系统拦截。\n\n"
        L"当前以普通权限运行，而目标窗口权限更高。\n"
        L"是否以管理员身份重新启动 AutoTyper？",
        L"需要更高权限", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2);
    if (r != IDYES) {
        SetStatus(L"发送失败：请右键“以管理员身份运行”本程序。", ST_ERROR);
        return false;
    }

    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exe, MAX_PATH);

    SHELLEXECUTEINFOW sei;
    ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas";
    sei.lpFile = exe;
    sei.nShow = SW_SHOWNORMAL;

    if (!ShellExecuteExW(&sei)) {
        if (GetLastError() == ERROR_CANCELLED) {
            SetStatus(L"已取消提权。", ST_IDLE);
        } else {
            SetStatus(L"提权启动失败。", ST_ERROR);
        }
        return false;
    }

    g_stop = true;
    DestroyWindow(owner);
    return true;
}

static bool ForceForegroundWindow(HWND hWnd)
{
    if (!hWnd) return false;
    if (GetForegroundWindow() == hWnd) return true;

    HWND fg = GetForegroundWindow();
    DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    DWORD myThread = GetCurrentThreadId();

    bool attached = false;
    if (fgThread && fgThread != myThread)
        attached = AttachThreadInput(myThread, fgThread, TRUE) != FALSE;

    ShowWindow(hWnd, SW_SHOW);
    BringWindowToTop(hWnd);
    SetForegroundWindow(hWnd);
    SetActiveWindow(hWnd);

    if (attached)
        AttachThreadInput(myThread, fgThread, FALSE);

    return GetForegroundWindow() == hWnd;
}

static void RequestStop()
{
    g_stop = true;

    if (g_countdownLeft > 0) {
        KillTimer(g_hMain, TIMER_COUNTDOWN);
        HideCountdownWindow();
        g_pending.clear();
        ShowWindow(g_hMain, SW_SHOWNOACTIVATE);
        SetWindowPos(g_hMain, HWND_TOP, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        SetStatus(L"已取消。", ST_IDLE);
        return;
    }

    if (g_running.load()) SetStatus(L"正在停止…", ST_WARN);
}

// ============================================================
//  文件载入（支持按钮选择与直接拖放）
// ============================================================
static void LoadFileFromPath(const wchar_t* path)
{
    if (!path || !path[0]) return;

    std::wstring text;
    if (!ReadTextFile(path, text)) {
        MessageBoxW(g_hMain, L"文件读取失败（或文件过大）。", L"载入失败", MB_ICONERROR);
        return;
    }

    std::wstring norm;
    norm.reserve(text.size() + text.size() / 8);
    for (wchar_t ch : text) {
        if (ch == L'\r') continue;
        if (ch == L'\n') { norm.push_back(L'\r'); norm.push_back(L'\n'); }
        else norm.push_back(ch);
    }

    SetWindowTextW(g_hEdit, norm.c_str());
    UpdateHeaderCharStats();

    wchar_t msg[128];
    swprintf_s(msg, L"已载入 %zu 个字符。", norm.size());
    SetStatus(msg, ST_SUCCESS);
}

static void DoLoadFile()
{
    wchar_t path[MAX_PATH] = L"";
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hMain;
    ofn.lpstrFilter = L"文本文件 (*.txt;*.md;*.log)\0*.txt;*.md;*.log\0所有文件 (*.*)\0*.*\0\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;

    if (!GetOpenFileNameW(&ofn)) return;
    LoadFileFromPath(path);
}

// ============================================================
//  编辑区头部字符统计
// ============================================================
static void UpdateHeaderCharStats()
{
    if (!g_hEdit) return;
    int len = GetWindowTextLengthW(g_hEdit);
    g_charCount = len;
    if (len == 0) {
        g_lineCount = 0;
    } else {
        int lines = (int)SendMessageW(g_hEdit, EM_GETLINECOUNT, 0, 0);
        g_lineCount = lines > 0 ? lines : 1;
    }
    if (g_hMain && g_layout.rcTopBar.right > g_layout.rcTopBar.left) {
        InvalidateRect(g_hMain, &g_layout.rcTopBar, FALSE);
    }
}

static void ApplyTopmost(HWND hWnd)
{
    if (!hWnd) return;
    SetWindowPos(hWnd, g_topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (g_hBtnTopmost) InvalidateRect(g_hBtnTopmost, nullptr, FALSE);
}

static void ApplyLiveTheme(HWND hWnd)
{
    ApplyThemePalette();
    if (hWnd) {
        ApplyWindowChrome(hWnd, g_dark);
        if (g_hBtnTheme) SetWindowTextW(g_hBtnTheme, g_dark ? L"浅色" : L"深色");
        RedrawWindow(hWnd, nullptr, nullptr,
                     RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    }
    if (g_hSettings) {
        ApplyWindowChrome(g_hSettings, g_dark);
        RedrawWindow(g_hSettings, nullptr, nullptr,
                     RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    }
}

// ============================================================
//  主窗口布局与创建（极简顶栏 + 大编辑区 + 胶囊控制坞）
// ============================================================
static void Layout(HWND hWnd)
{
    RECT rc;
    GetClientRect(hWnd, &rc);
    int cx = rc.right;
    int cy = rc.bottom;
    if (cx <= 0 || cy <= 0) return;

    int pad      = S(18);
    int cardW    = cx - 2 * pad;
    int cardPadX = S(16);

    // 隐藏旧版大步骤横幅（引导文案已融入编辑区空态）
    if (g_hHint) ShowWindow(g_hHint, SW_HIDE);
    if (g_hSpeedLbl) ShowWindow(g_hSpeedLbl, SW_HIDE);
    if (g_hCdLbl) ShowWindow(g_hCdLbl, SW_HIDE);

    // 1) 极简顶部标题与快捷工具栏
    int topH = S(32);
    g_layout.rcTopBar = { pad, S(10), pad + cardW, S(10) + topH };

    int topBtnH   = S(28);
    int topBtnY   = g_layout.rcTopBar.top + (topH - topBtnH) / 2;
    int themeW    = S(72);
    int topmostW  = S(72);
    int themeX    = g_layout.rcTopBar.right - themeW;
    int topmostX  = themeX - S(8) - topmostW;
    MoveWindow(g_hBtnTopmost, topmostX, topBtnY, topmostW, topBtnH, TRUE);
    MoveWindow(g_hBtnTheme,   themeX,   topBtnY, themeW,   topBtnH, TRUE);

    // 4) 底部极简状态栏（自底向上锚定）
    int statusH = S(22);
    int statusY = cy - S(10) - statusH;
    int verW    = S(56);

    g_layout.rcStatusDot = { pad + S(2), statusY + (statusH - S(7)) / 2,
                             pad + S(2) + S(7), statusY + (statusH - S(7)) / 2 + S(7) };
    int statusTextX = pad + S(16);
    int verX        = cx - pad - verW;
    MoveWindow(g_hStatus, statusTextX, statusY,
               std::max(S(80), verX - statusTextX - S(12)), statusH, TRUE);
    MoveWindow(g_hRepo, verX, statusY, verW, statusH, TRUE);

    // 3) 底部现代控制坞卡片
    int ctrlH = S(116);
    int ctrlTop = statusY - S(10) - ctrlH;
    g_layout.rcCtrlCard = { pad, ctrlTop, pad + cardW, ctrlTop + ctrlH };
    g_layout.ctrlDividerY = ctrlTop + S(56);

    // 2) 中央编辑区主卡片（更大更通透）
    int editorTop = g_layout.rcTopBar.bottom + S(10);
    int editorBot = ctrlTop - S(12);
    if (editorBot < editorTop + S(150)) editorBot = editorTop + S(150);
    g_layout.rcEditorCard = { pad, editorTop, pad + cardW, editorBot };

    int hdrH = S(38);
    g_layout.rcEditorHeader = { pad, editorTop, pad + cardW, editorTop + hdrH };

    // 编辑卡片右上角轻量化工具按钮：载入文件… / 清空
    int toolH     = S(26);
    int toolY     = editorTop + (hdrH - toolH) / 2;
    int clearW    = S(66);
    int loadW     = S(94);
    int clearX    = g_layout.rcEditorCard.right - S(12) - clearW;
    int loadX     = clearX - S(6) - loadW;
    MoveWindow(g_hBtnLoad,  loadX,  toolY, loadW,  toolH, TRUE);
    MoveWindow(g_hBtnClear, clearX, toolY, clearW, toolH, TRUE);

    // 主编辑框（内嵌于编辑卡片内，右侧预留自定义滚动条通道）
    int scrollW = S(12);
    int editX = g_layout.rcEditorCard.left + S(14);
    int editY = g_layout.rcEditorHeader.bottom + S(8);
    int editW = std::max(S(60), cardW - S(14) - scrollW - S(6));
    int editH = std::max(S(60), (int)(g_layout.rcEditorCard.bottom - S(10) - editY));
    g_layout.rcEditScroll = {
        g_layout.rcEditorCard.right - scrollW - S(3),
        editY + S(2),
        g_layout.rcEditorCard.right - S(3),
        editY + editH - S(2)
    };
    MoveWindow(g_hEdit, editX, editY, editW, editH, TRUE);
    g_sbLastFirst = -1;
    g_sbLastTotal = -1;

    // 控制卡片第 1 行：一体化数值胶囊 + 现代开关胶囊
    int row1Y   = ctrlTop + S(13);
    int row1H   = S(30);
    int numH    = MeasureFontHeight(hWnd, g_fontNum ? g_fontNum : g_font) + S(2);
    if (numH > row1H - S(8)) numH = row1H - S(8);
    int numOffY = (row1H - numH) / 2;

    auto measureTextW = [&](const wchar_t* s, HFONT f) -> int {
        HDC dc = GetDC(hWnd);
        HGDIOBJ old = f ? SelectObject(dc, f) : nullptr;
        SIZE sz{};
        GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
        if (old) SelectObject(dc, old);
        ReleaseDC(hWnd, dc);
        return sz.cx;
    };

    int x = pad + cardPadX;
    int speedPillW = S(124);
    g_layout.rcSpeedPill = { x, row1Y, x + speedPillW, row1Y + row1H };
    g_layout.rcSpeedBox  = { x + S(42), row1Y + S(2), x + speedPillW - S(26), row1Y + row1H - S(2) };
    MoveWindow(g_hSpeed, g_layout.rcSpeedBox.left + S(2), row1Y + numOffY,
               (g_layout.rcSpeedBox.right - g_layout.rcSpeedBox.left) - S(4), numH, TRUE);

    x += speedPillW + S(10);
    int cdPillW = S(120);
    g_layout.rcCdPill = { x, row1Y, x + cdPillW, row1Y + row1H };
    g_layout.rcCdBox  = { x + S(54), row1Y + S(2), x + cdPillW - S(20), row1Y + row1H - S(2) };
    MoveWindow(g_hCd, g_layout.rcCdBox.left + S(2), row1Y + numOffY,
               (g_layout.rcCdBox.right - g_layout.rcCdBox.left) - S(4), numH, TRUE);

    // 右侧三个现代开关胶囊：按真实文字宽度精准分配
    HFONT chkFont = g_fontSmall ? g_fontSmall : g_font;
    int chkPad   = S(8) + S(14) + S(6) + S(12);
    int restoreW = chkPad + measureTextW(L"完成后恢复", chkFont);
    int englishW = chkPad + measureTextW(L"切换英文布局", chkFont);
    int enterW   = chkPad + measureTextW(L"完成后回车", chkFont);
    int chkGap   = S(8);
    int chkH     = S(28);
    int chkY     = row1Y + (row1H - chkH) / 2;

    int xRestore = g_layout.rcCtrlCard.right - cardPadX - restoreW;
    int xEnglish = xRestore - chkGap - englishW;
    int xEnter   = xEnglish - chkGap - enterW;

    MoveWindow(g_hChkEnter,   xEnter,   chkY, enterW,   chkH, TRUE);
    MoveWindow(g_hChkEnglish, xEnglish, chkY, englishW, chkH, TRUE);
    MoveWindow(g_hChkRestore, xRestore, chkY, restoreW, chkH, TRUE);

    // 控制卡片第 2 行：主操作栏（左：快捷键设置，右：停止 + 渐变主按钮）
    int btnH = S(38);
    int row2Y = g_layout.ctrlDividerY + (g_layout.rcCtrlCard.bottom - g_layout.ctrlDividerY - btnH) / 2;

    int setW   = S(118);
    int startW = S(178);
    int stopW  = S(134);
    int btnGap = S(10);

    MoveWindow(g_hBtnSettings, pad + cardPadX, row2Y, setW, btnH, TRUE);

    int startX = g_layout.rcCtrlCard.right - cardPadX - startW;
    int stopX  = startX - btnGap - stopW;
    MoveWindow(g_hBtnStop,  stopX,  row2Y, stopW,  btnH, TRUE);
    MoveWindow(g_hBtnStart, startX, row2Y, startW, btnH, TRUE);
}

static void PaintMainCanvas(HWND hWnd, HDC hdc)
{
    RECT rc{};
    GetClientRect(hWnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;

    DoubleBuffer db(hdc, rc.right, rc.bottom);
    HDC dc = db.dc();

    // 1) 干净画布背景
    FillRect(dc, &rc, g_brBg);

    HWND focused = GetFocus();
    bool editFocused  = (focused == g_hEdit);
    bool speedFocused = (focused == g_hSpeed);
    bool cdFocused    = (focused == g_hCd);

    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        // 2) 中央编辑区主卡片（12px 圆角 + 柔和环境投影 + 聚焦光环）
        GpDrawCard(g, g_layout.rcEditorCard, (float)S(12), g_pal.surface, editFocused);

        // 编辑卡片顶栏分隔线
        {
            Gdiplus::Pen divPen(GpColor(g_pal.divider, 255), 1.0f);
            float ly = (float)g_layout.rcEditorHeader.bottom;
            g.DrawLine(&divPen,
                       (float)(g_layout.rcEditorCard.left + S(1)), ly,
                       (float)(g_layout.rcEditorCard.right - S(1)), ly);
        }

        // 编辑区自定义主题滚动条（仅内容溢出时显示）
        PaintEditScrollbar(g);

        // 3) 底部控制坞卡片
        GpDrawCard(g, g_layout.rcCtrlCard, (float)S(12), g_pal.surface, false);

        // 控制卡片内行间细分隔线
        {
            Gdiplus::Pen divPen(GpColor(g_pal.divider, 255), 1.0f);
            float ly = (float)g_layout.ctrlDividerY;
            g.DrawLine(&divPen,
                       (float)(g_layout.rcCtrlCard.left + S(16)), ly,
                       (float)(g_layout.rcCtrlCard.right - S(16)), ly);
        }

        // 间隔 / 倒计时一体化圆角数值胶囊（聚焦时亮起蓝色描边并提亮底色）
        GpFillRoundRect(g, g_layout.rcSpeedPill, (float)S(8),
                        speedFocused ? g_pal.surface : g_pal.surfaceSub, 255);
        GpStrokeRoundRect(g, g_layout.rcSpeedPill, (float)S(8),
                          speedFocused ? g_pal.accent : g_pal.border,
                          speedFocused ? 1.5f : 1.0f, 255);

        GpFillRoundRect(g, g_layout.rcCdPill, (float)S(8),
                        cdFocused ? g_pal.surface : g_pal.surfaceSub, 255);
        GpStrokeRoundRect(g, g_layout.rcCdPill, (float)S(8),
                          cdFocused ? g_pal.accent : g_pal.border,
                          cdFocused ? 1.5f : 1.0f, 255);

        // 4) 左下角状态指示圆点（带柔和外圈光晕）
        COLORREF dotCol = g_pal.okDot;
        switch (g_statusKind) {
        case ST_IDLE:      dotCol = g_pal.accent;  break;
        case ST_COUNTDOWN: dotCol = g_pal.warnDot; break;
        case ST_RUNNING:   dotCol = g_pal.okDot;   break;
        case ST_SUCCESS:   dotCol = g_pal.okDot;   break;
        case ST_WARN:      dotCol = g_pal.warnDot; break;
        case ST_ERROR:     dotCol = g_pal.danger;  break;
        }
        float dw = (float)(g_layout.rcStatusDot.right - g_layout.rcStatusDot.left);
        float dh = (float)(g_layout.rcStatusDot.bottom - g_layout.rcStatusDot.top);
        Gdiplus::SolidBrush haloBr(GpColor(dotCol, 45));
        g.FillEllipse(&haloBr,
                      (float)g_layout.rcStatusDot.left - 2.5f,
                      (float)g_layout.rcStatusDot.top - 2.5f,
                      dw + 5.0f, dh + 5.0f);
        Gdiplus::SolidBrush dotBr(GpColor(dotCol, 255));
        g.FillEllipse(&dotBr,
                      (float)g_layout.rcStatusDot.left,
                      (float)g_layout.rcStatusDot.top, dw, dh);
    }

    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ oldF = SelectObject(dc, g_fontTitle ? g_fontTitle : g_fontMedium);

    // 5) 顶部极简标题 + 实时统计胶囊（含预估耗时）
    SetTextColor(dc, g_pal.text);
    const wchar_t* hdrTitle = L"待键入文本";
    SIZE tSz{};
    GetTextExtentPoint32W(dc, hdrTitle, (int)wcslen(hdrTitle), &tSz);
    RECT rTitle = {
        g_layout.rcTopBar.left,
        g_layout.rcTopBar.top,
        g_layout.rcTopBar.left + tSz.cx + S(4),
        g_layout.rcTopBar.bottom
    };
    DrawTextW(dc, hdrTitle, -1, &rTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    wchar_t statBuf[96];
    if (g_charCount == 0) {
        wcscpy_s(statBuf, L"0 字符");
    } else {
        int spd = g_hSpeed ? GetSpeedMs() : g_uiIntervalMs;
        double sec = (g_charCount * (double)std::max(1, spd)) / 1000.0;
        if (g_lineCount > 1) {
            if (sec >= 0.5)
                swprintf_s(statBuf, L"%d 字符 · %d 行 · 约 %.1fs", g_charCount, g_lineCount, sec);
            else
                swprintf_s(statBuf, L"%d 字符 · %d 行", g_charCount, g_lineCount);
        } else {
            if (sec >= 0.5)
                swprintf_s(statBuf, L"%d 字符 · 约 %.1fs", g_charCount, sec);
            else
                swprintf_s(statBuf, L"%d 字符", g_charCount);
        }
    }

    SelectObject(dc, g_fontSmall ? g_fontSmall : g_font);
    SIZE sSz{};
    GetTextExtentPoint32W(dc, statBuf, (int)wcslen(statBuf), &sSz);
    int pillW = sSz.cx + S(16);
    int pillH = S(22);
    int pillX = rTitle.right + S(10);
    int pillY = g_layout.rcTopBar.top + (g_layout.rcTopBar.bottom - g_layout.rcTopBar.top - pillH) / 2;
    RECT rPill = { pillX, pillY, pillX + pillW, pillY + pillH };

    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        GpFillRoundRect(g, rPill, (float)(pillH / 2),
                        g_charCount > 0 ? g_pal.accentSoft : g_pal.surfaceSub, 255);
        GpStrokeRoundRect(g, rPill, (float)(pillH / 2),
                          g_charCount > 0 ? g_pal.accentBorder : g_pal.border, 1.0f, 200);
    }
    SetTextColor(dc, g_charCount > 0 ? (g_dark ? g_pal.accentHot : g_pal.accent) : g_pal.textDim);
    DrawTextW(dc, statBuf, -1, &rPill, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // 6) 编辑卡片内左侧精致能力说明
    SetTextColor(dc, g_pal.textDim);
    RECT rEdHint = {
        g_layout.rcEditorHeader.left + S(14),
        g_layout.rcEditorHeader.top,
        g_layout.rcEditorHeader.right - S(190),
        g_layout.rcEditorHeader.bottom
    };
    DrawTextW(dc, L"支持中文、Emoji、换行与制表符 · 不走剪贴板 · 可直接拖入文件",
              -1, &rEdHint, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    // 7) 数值胶囊内左右标签与单位（间隔 [8] ms / 倒计时 [3] s）
    SelectObject(dc, g_fontSmall ? g_fontSmall : g_font);
    SetTextColor(dc, g_pal.textSub);
    RECT rSpLbl = { g_layout.rcSpeedPill.left + S(10), g_layout.rcSpeedPill.top,
                    g_layout.rcSpeedBox.left, g_layout.rcSpeedPill.bottom };
    DrawTextW(dc, L"间隔", -1, &rSpLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT rCdLbl = { g_layout.rcCdPill.left + S(10), g_layout.rcCdPill.top,
                    g_layout.rcCdBox.left, g_layout.rcCdPill.bottom };
    DrawTextW(dc, L"倒计时", -1, &rCdLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(dc, g_fontUnit ? g_fontUnit : g_fontSmall);
    SetTextColor(dc, g_pal.textDim);
    RECT rSpUnit = { g_layout.rcSpeedBox.right, g_layout.rcSpeedPill.top,
                     g_layout.rcSpeedPill.right - S(8), g_layout.rcSpeedPill.bottom };
    DrawTextW(dc, L"ms", -1, &rSpUnit, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    RECT rCdUnit = { g_layout.rcCdBox.right, g_layout.rcCdPill.top,
                     g_layout.rcCdPill.right - S(8), g_layout.rcCdPill.bottom };
    DrawTextW(dc, L"s", -1, &rCdUnit, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    if (oldF) SelectObject(dc, oldF);
    db.flush();
}

static void CreateMainFonts()
{
    g_font           = CreateAppFont(98,  g_dpi, FW_NORMAL);
    g_fontTitle      = CreateAppFont(120, g_dpi, FW_SEMIBOLD);
    g_fontMedium     = CreateAppFont(98,  g_dpi, FW_SEMIBOLD);
    g_fontSmall      = CreateAppFont(88,  g_dpi, FW_NORMAL);
    g_fontBadge      = CreateAppFont(82,  g_dpi, FW_SEMIBOLD, true);
    g_fontEdit       = CreateAppFont(105, g_dpi, FW_NORMAL);
    g_fontNum        = CreateAppFont(98,  g_dpi, FW_SEMIBOLD, true);
    g_fontUnit       = CreateAppFont(82,  g_dpi, FW_NORMAL,   true);
    g_countFont      = CreateAppFont(240, g_dpi, FW_BOLD,     true);
    g_countFontSmall = CreateAppFont(108, g_dpi, FW_NORMAL);
    g_countFontSub   = CreateAppFont(88,  g_dpi, FW_NORMAL);
}

static void ApplyControlFonts()
{
    HWND normFontCtls[] = { g_hSpeedLbl, g_hCdLbl,
                            g_hBtnStart, g_hBtnStop, g_hBtnSettings };
    for (HWND h : normFontCtls) ApplyFont(h);

    SendMessageW(g_hEdit,       WM_SETFONT, (WPARAM)g_fontEdit,  TRUE);
    SendMessageW(g_hSpeed,      WM_SETFONT, (WPARAM)g_fontNum,   TRUE);
    SendMessageW(g_hCd,         WM_SETFONT, (WPARAM)g_fontNum,   TRUE);
    SendMessageW(g_hChkEnglish, WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
    SendMessageW(g_hChkRestore, WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
    SendMessageW(g_hChkEnter,   WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
    SendMessageW(g_hBtnLoad,    WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
    SendMessageW(g_hBtnClear,   WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
    SendMessageW(g_hBtnTopmost, WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
    SendMessageW(g_hBtnTheme,   WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
    SendMessageW(g_hStatus,     WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
    SendMessageW(g_hRepo,       WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
}

static void CreateControls(HWND hWnd)
{
    g_dpi = WindowDpi(hWnd);
    CreateMainFonts();

    g_hHint = CreateWindowExW(0, L"STATIC",
        L"1 粘贴文本或载入文件 → 2 点开始输入 / F9 → 3 在倒计时内切到目标窗口自动键入。",
        WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 0, 0, hWnd, (HMENU)IDC_HINT, g_hInst, nullptr);

    // 注意：g_hEdit 必须保持为第一个创建的 EDIT 子控件，兼容测试脚本 FindWindowExW("Edit")
    g_hEdit = CreateWindowExW(0, L"EDIT",
        L"",
        WS_CHILD | WS_VISIBLE |
        ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_TABSTOP,
        0, 0, 0, 0, hWnd, (HMENU)IDC_EDIT, g_hInst, nullptr);
    SendMessageW(g_hEdit, EM_SETLIMITTEXT, (WPARAM)0x7FFFFFFE, 0);

    g_hSpeedLbl = CreateWindowExW(0, L"STATIC", L"间隔(ms)",
        WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE, 0, 0, 0, 0, hWnd, (HMENU)IDC_SPEED_LBL, g_hInst, nullptr);
    {
        wchar_t speedTxt[16];
        swprintf_s(speedTxt, L"%d", g_uiIntervalMs);
        g_hSpeed = CreateWindowExW(0, L"EDIT", speedTxt,
            WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_CENTER | WS_TABSTOP,
            0, 0, 0, 0, hWnd, (HMENU)IDC_SPEED, g_hInst, nullptr);
    }

    g_hCdLbl = CreateWindowExW(0, L"STATIC", L"倒计时(s)",
        WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE, 0, 0, 0, 0, hWnd, (HMENU)IDC_CD_LBL, g_hInst, nullptr);
    {
        wchar_t cdTxt[16];
        swprintf_s(cdTxt, L"%d", g_uiCountdownSec);
        g_hCd = CreateWindowExW(0, L"EDIT", cdTxt,
            WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_CENTER | WS_TABSTOP,
            0, 0, 0, 0, hWnd, (HMENU)IDC_CD, g_hInst, nullptr);
    }

    g_hChkEnglish = CreateWindowExW(0, L"BUTTON", L"切换英文布局",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | BS_AUTOCHECKBOX | WS_TABSTOP,
        0, 0, 0, 0, hWnd, (HMENU)IDC_CHK_ENGLISH, g_hInst, nullptr);
    SetChecked(g_hChkEnglish, g_uiEnglish);

    g_hChkRestore = CreateWindowExW(0, L"BUTTON", L"完成后恢复",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | BS_AUTOCHECKBOX | WS_TABSTOP,
        0, 0, 0, 0, hWnd, (HMENU)IDC_CHK_RESTORE, g_hInst, nullptr);
    SetChecked(g_hChkRestore, g_uiRestoreAfter);

    g_hChkEnter = CreateWindowExW(0, L"BUTTON", L"完成后回车",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | BS_AUTOCHECKBOX | WS_TABSTOP,
        0, 0, 0, 0, hWnd, (HMENU)IDC_CHK_ENTER, g_hInst, nullptr);
    SetChecked(g_hChkEnter, g_uiEnterAfter);

    g_hBtnLoad = CreateWindowExW(0, L"BUTTON", L"载入文件…",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
        0, 0, 0, 0, hWnd, (HMENU)IDC_BTN_LOAD, g_hInst, nullptr);
    g_hBtnClear = CreateWindowExW(0, L"BUTTON", L"清空",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
        0, 0, 0, 0, hWnd, (HMENU)IDC_BTN_CLEAR, g_hInst, nullptr);
    g_hBtnStart = CreateWindowExW(0, L"BUTTON", L"开始输入",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
        0, 0, 0, 0, hWnd, (HMENU)IDC_BTN_START, g_hInst, nullptr);
    g_hBtnStop = CreateWindowExW(0, L"BUTTON", L"停止",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
        0, 0, 0, 0, hWnd, (HMENU)IDC_BTN_STOP, g_hInst, nullptr);
    g_hBtnSettings = CreateWindowExW(0, L"BUTTON", L"快捷键设置",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
        0, 0, 0, 0, hWnd, (HMENU)IDC_BTN_SETTINGS, g_hInst, nullptr);
    g_hBtnTopmost = CreateWindowExW(0, L"BUTTON", L"置顶",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
        0, 0, 0, 0, hWnd, (HMENU)IDC_BTN_TOPMOST, g_hInst, nullptr);
    g_hBtnTheme = CreateWindowExW(0, L"BUTTON", g_dark ? L"浅色" : L"深色",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
        0, 0, 0, 0, hWnd, (HMENU)IDC_BTN_THEME, g_hInst, nullptr);

    g_hRepo = CreateWindowExW(0, L"STATIC", L"v1.2.1",
        WS_CHILD | WS_VISIBLE | SS_RIGHT | SS_NOTIFY,
        0, 0, 0, 0, hWnd, (HMENU)IDC_REPO, g_hInst, nullptr);

    g_hStatus = CreateWindowExW(0, L"STATIC", L"就绪。",
        WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS,
        0, 0, 0, 0, hWnd, (HMENU)IDC_STATUS, g_hInst, nullptr);

    ApplyControlFonts();
    SubclassHintBar(g_hHint);
    SubclassVersionLabel(g_hRepo);

    SubclassEdit(g_hEdit);
    SubclassEdit(g_hSpeed);
    SubclassEdit(g_hCd);

    SubclassButton(g_hChkEnglish,  ROLE_CHECKBOX);
    SubclassButton(g_hChkRestore,  ROLE_CHECKBOX);
    SubclassButton(g_hChkEnter,    ROLE_CHECKBOX);
    SubclassButton(g_hBtnLoad,     ROLE_GHOST);
    SubclassButton(g_hBtnClear,    ROLE_GHOST);
    SubclassButton(g_hBtnTopmost,  ROLE_NORMAL);
    SubclassButton(g_hBtnTheme,    ROLE_NORMAL);
    SubclassButton(g_hBtnStart,    ROLE_PRIMARY);
    SubclassButton(g_hBtnStop,     ROLE_DANGER);
    SubclassButton(g_hBtnSettings, ROLE_NORMAL);

    UpdateHotkeyLabels();
    UpdateHeaderCharStats();
}

// ============================================================
//  主窗口过程
// ============================================================
static void UpdateCharCount()
{
    UpdateHeaderCharStats();
    SyncEditScrollbar(true);
    if (g_hEdit) InvalidateRect(g_hEdit, nullptr, FALSE);
    int len = GetWindowTextLengthW(g_hEdit);
    wchar_t msg[96];
    if (len == 0) {
        SetStatus(L"就绪。", ST_IDLE);
    } else {
        swprintf_s(msg, L"已准备 %d 个字符，随时可开始键入。", len);
        SetStatus(msg, ST_IDLE);
    }
}

static LRESULT CALLBACK MainProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        g_hMain = hWnd;
        LoadConfig();
        ApplyThemePalette();
        CreateControls(hWnd);
        Layout(hWnd);
        ApplyWindowChrome(hWnd, g_dark);
        ApplyWindowIcons(hWnd, g_dark);
        if (g_topmost) ApplyTopmost(hWnd);
        DragAcceptFiles(hWnd, TRUE);

        RegisterHotkeys(hWnd);
        if (!g_hkStartOK && g_hkStart.vk != 0) {
            SetStatus(L"警告：“开始”热键被占用，请点“快捷键设置”更换。", ST_WARN);
        }
        at::IntegrityInfo ii = at::ProbeForegroundIntegrity();
        if (ii.targetHigher && g_hkStartOK) {
            SetStatus(L"提示：目标窗口权限更高，发送前请以管理员身份运行本程序。", ST_WARN);
        }
        if (g_selftest) {
            SetTimer(hWnd, TIMER_SELFTEST, 700, nullptr);
        }
        return 0;
    }

    case WM_DROPFILES: {
        HDROP hDrop = (HDROP)wp;
        wchar_t path[MAX_PATH] = L"";
        if (DragQueryFileW(hDrop, 0, path, MAX_PATH) > 0) {
            LoadFileFromPath(path);
        }
        DragFinish(hDrop);
        return 0;
    }

    case WM_LBUTTONDOWN: {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        if (PtInRect(&g_layout.rcEditScroll, pt)) {
            EditScrollInfo info = CalcEditScrollInfo();
            if (info.visible) {
                g_sbDragging = true;
                g_sbHover    = true;
                SetCapture(hWnd);
                if (pt.y >= info.rcThumb.top && pt.y <= info.rcThumb.bottom) {
                    g_sbDragOffsetY = pt.y - info.rcThumb.top;
                } else {
                    int thumbH = info.rcThumb.bottom - info.rcThumb.top;
                    g_sbDragOffsetY = thumbH / 2;
                    ScrollEditToThumbTop(pt.y - g_sbDragOffsetY);
                }
                InvalidateEditScrollbar();
                return 0;
            }
        }
        if (PtInRect(&g_layout.rcSpeedPill, pt)) {
            SetFocus(g_hSpeed);
            SendMessageW(g_hSpeed, EM_SETSEL, 0, -1);
            return 0;
        }
        if (PtInRect(&g_layout.rcCdPill, pt)) {
            SetFocus(g_hCd);
            SendMessageW(g_hCd, EM_SETSEL, 0, -1);
            return 0;
        }
        if (PtInRect(&g_layout.rcEditorCard, pt) && pt.y >= g_layout.rcEditorHeader.bottom) {
            SetFocus(g_hEdit);
            return 0;
        }
        break;
    }

    case WM_MOUSEMOVE: {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        if (g_sbDragging) {
            ScrollEditToThumbTop(pt.y - g_sbDragOffsetY);
            return 0;
        }
        bool over = PtInRect(&g_layout.rcEditScroll, pt) != FALSE;
        if (over) {
            TRACKMOUSEEVENT tme{};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hWnd;
            TrackMouseEvent(&tme);
        }
        if (over != g_sbHover) {
            g_sbHover = over;
            InvalidateEditScrollbar();
        }
        break;
    }

    case WM_MOUSELEAVE:
        if (g_sbHover) {
            g_sbHover = false;
            InvalidateEditScrollbar();
        }
        return 0;

    case WM_LBUTTONUP:
        if (g_sbDragging) {
            g_sbDragging = false;
            ReleaseCapture();
            InvalidateEditScrollbar();
            return 0;
        }
        break;

    case WM_CAPTURECHANGED:
        if (g_sbDragging) {
            g_sbDragging = false;
            InvalidateEditScrollbar();
        }
        return 0;

    case WM_MOUSEWHEEL: {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        ScreenToClient(hWnd, &pt);
        if (PtInRect(&g_layout.rcEditorCard, pt) && g_hEdit) {
            SendMessageW(g_hEdit, WM_MOUSEWHEEL, wp, lp);
            return 0;
        }
        break;
    }

    case WM_DPICHANGED: {
        HFONT old[] = { g_font, g_fontTitle, g_fontMedium, g_fontSmall, g_fontBadge,
                        g_fontEdit, g_fontNum, g_fontUnit, g_countFont,
                        g_countFontSmall, g_countFontSub };
        g_dpi = HIWORD(wp);
        CreateMainFonts();
        ApplyControlFonts();
        for (HFONT font : old) if (font) DeleteObject(font);
        ApplyDpiRect(hWnd, lp);
        Layout(hWnd);
        RedrawWindow(hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
        return 0;
    }

    case WM_SIZE:
        if (g_hEdit) {
            Layout(hWnd);
            RedrawWindow(hWnd, nullptr, nullptr,
                         RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        }
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        PaintMainCanvas(hWnd, hdc);
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        HWND ctl = (HWND)lp;
        SetBkMode(dc, TRANSPARENT);
        if (ctl == g_hSpeedLbl || ctl == g_hCdLbl) {
            SetTextColor(dc, g_pal.textSub);
            return (LRESULT)g_brSurface;
        }
        SetTextColor(dc, g_pal.textSub);
        return (LRESULT)(g_brBg ? g_brBg : (HBRUSH)(COLOR_BTNFACE + 1));
    }

    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wp;
        HWND ctl = (HWND)lp;
        if (ctl == g_hSpeed || ctl == g_hCd) {
            bool foc = (GetFocus() == ctl);
            SetBkColor(dc, foc ? g_pal.surface : g_pal.surfaceSub);
            SetTextColor(dc, g_pal.text);
            return (LRESULT)(foc ? g_brSurface : g_brSurfaceSub);
        }
        SetBkColor(dc, g_pal.editBg);
        SetTextColor(dc, g_pal.editText);
        return (LRESULT)(g_brEdit ? g_brEdit : (HBRUSH)(COLOR_WINDOW + 1));
    }

    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT dis = (LPDRAWITEMSTRUCT)lp;
        if (!dis || dis->CtlType != ODT_BUTTON) break;

        LONG_PTR roleRaw = GetWindowLongPtrW(dis->hwndItem, GWLP_USERDATA);
        if ((BtnRole)roleRaw == ROLE_CHECKBOX) DrawOwnedCheckbox(dis);
        else                                   DrawOwnedButton(dis, (BtnRole)roleRaw);
        return TRUE;
    }

    case WM_GETMINMAXINFO: {
        MINMAXINFO* mmi = (MINMAXINFO*)lp;
        mmi->ptMinTrackSize.x = S(700);
        mmi->ptMinTrackSize.y = S(480);
        return 0;
    }

    case WM_COMMAND: {
        int id = LOWORD(wp);
        int code = HIWORD(wp);

        if (id == IDC_BTN_LOAD && code == BN_CLICKED) { DoLoadFile(); return 0; }
        if (id == IDC_BTN_CLEAR && code == BN_CLICKED) {
            SetWindowTextW(g_hEdit, L"");
            UpdateHeaderCharStats();
            SetStatus(L"已清空。", ST_IDLE);
            SetFocus(g_hEdit);
            return 0;
        }
        if (id == IDC_BTN_START && code == BN_CLICKED) { BeginTyping(); return 0; }
        if (id == IDC_BTN_STOP && code == BN_CLICKED) { RequestStop(); return 0; }
        if (id == IDC_BTN_SETTINGS && code == BN_CLICKED) { ShowSettings(hWnd); return 0; }
        if (id == IDC_BTN_TOPMOST && code == BN_CLICKED) {
            g_topmost = !g_topmost;
            ApplyTopmost(hWnd);
            SaveGuiConfig();
            SetStatus(g_topmost ? L"窗口已置顶。" : L"已取消窗口置顶。", ST_IDLE);
            return 0;
        }
        if (id == IDC_BTN_THEME && code == BN_CLICKED) {
            g_dark = !g_dark;
            ApplyLiveTheme(hWnd);
            SaveGuiConfig();
            return 0;
        }

        if (id == IDC_REPO && code == STN_CLICKED) {
            ShellExecuteW(hWnd, L"open", kRepoUrl, nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        }

        if (id == IDC_CHK_ENGLISH && code == BN_CLICKED) {
            ToggleChecked(g_hChkEnglish);
            SaveGuiConfig();
            return 0;
        }
        if (id == IDC_CHK_RESTORE && code == BN_CLICKED) {
            ToggleChecked(g_hChkRestore);
            SaveGuiConfig();
            return 0;
        }
        if (id == IDC_CHK_ENTER && code == BN_CLICKED) {
            ToggleChecked(g_hChkEnter);
            SaveGuiConfig();
            return 0;
        }

        if ((id == IDC_SPEED || id == IDC_CD) && code == EN_KILLFOCUS) {
            HWND ctl = (HWND)lp;
            wchar_t b[16];
            swprintf_s(b, L"%d", id == IDC_SPEED ? GetSpeedMs() : GetCountdownSec());
            if (ReadEdit(ctl) != b) SetWindowTextW(ctl, b);
            SaveGuiConfig();
            if (id == IDC_SPEED) UpdateHeaderCharStats();
            return 0;
        }
        if (id == IDC_SPEED && code == EN_CHANGE) {
            UpdateHeaderCharStats();
            return 0;
        }

        if (id == IDC_EDIT && code == EN_CHANGE) { UpdateCharCount(); return 0; }
        return 0;
    }

    case WM_HOTKEY:
        if (wp == 1) { BeginTyping(); return 0; }
        if (wp == 2) { RequestStop(); return 0; }
        return 0;

    case WM_TIMER:
        if (wp == TIMER_COUNTDOWN) {
            if (g_countdownLeft > 0) {
                InvalidateRect(g_hCountdown, nullptr, FALSE);
            }
            --g_countdownLeft;
            if (g_countdownLeft <= 0) {
                KillTimer(hWnd, TIMER_COUNTDOWN);
                HideCountdownWindow();
                StartWorkerNow();
            } else {
                InvalidateRect(g_hCountdown, nullptr, FALSE);
            }
            return 0;
        }
        if (wp == TIMER_SELFTEST) {
            KillTimer(hWnd, TIMER_SELFTEST);
            ShowWindow(hWnd, SW_SHOW);
            if (!ForceForegroundWindow(hWnd)) {
                SetStatus(L"自测无法取得前台焦点，结果不可信。", ST_WARN);
            }
            SetFocus(g_hEdit);
            g_testExpected = L"Hello 世界 123\r\n第二行 😀 end";
            std::wstring payload = g_testExpected;
            at::TypingOptions opts;
            opts.intervalMs = 4;
            opts.checkUipi = false;
            TypingWorker(payload, opts);
            SetTimer(hWnd, TIMER_SELFTEST2, 900, nullptr);
            return 0;
        }
        if (wp == TIMER_SELFTEST2) {
            KillTimer(hWnd, TIMER_SELFTEST2);
            std::wstring got = ReadEdit(g_hEdit);

            auto normalize = [](std::wstring s) {
                std::wstring r;
                for (wchar_t c : s) { if (c != L'\r') r.push_back(c); }
                return r;
            };
            bool pass = (normalize(got) == normalize(g_testExpected));

            wchar_t temp[MAX_PATH];
            GetTempPathW(MAX_PATH, temp);
            std::wstring outPath = std::wstring(temp) + L"autotyper_selftest.txt";

            HANDLE f = CreateFileW(outPath.c_str(), GENERIC_WRITE, 0, nullptr,
                                   CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (f != INVALID_HANDLE_VALUE) {
                char utf8[2048] = { 0 };
                std::wstring report =
                    std::wstring(L"SELFTEST=") + (pass ? L"PASS" : L"FAIL") +
                    L"\r\nexpected=" + normalize(g_testExpected) +
                    L"\r\nactual  =" + normalize(got) + L"\r\n";
                int n = WideCharToMultiByte(CP_UTF8, 0, report.c_str(), (int)report.size(),
                                            utf8, (int)sizeof(utf8) - 1, nullptr, nullptr);
                DWORD wr = 0;
                if (n > 0) WriteFile(f, utf8, (DWORD)n, &wr, nullptr);
                CloseHandle(f);
            }

            DestroyWindow(hWnd);
            return 0;
        }
        return 0;

    case WM_APP_DONE:
        JoinWorker();
        g_running = false;
        RefreshActionButtons();
        {
            at::TypingStatus st = (at::TypingStatus)wp;
            if (st == at::TypingStatus::Blocked) {
                SetStatus(L"发送失败：目标窗口权限更高，请以管理员身份重新运行。", ST_ERROR);
                if (OfferElevate(hWnd)) return 0;
            } else if (st == at::TypingStatus::TargetHigherIL) {
                SetStatus(L"目标窗口权限更高，注入可能被拦截；可尝试以管理员身份运行。", ST_WARN);
                if (OfferElevate(hWnd)) return 0;
            } else if (g_stop.load()) {
                SetStatus(L"已停止。", ST_IDLE);
            } else {
                SetStatus(L"输入完成。", ST_SUCCESS);
            }
        }
        MessageBeep(MB_OK);
        if (g_restoreAfter) {
            FLASHWINFO fwi;
            ZeroMemory(&fwi, sizeof(fwi));
            fwi.cbSize    = sizeof(fwi);
            fwi.hwnd      = hWnd;
            fwi.dwFlags   = FLASHW_TRAY | FLASHW_TIMERNOFG;
            fwi.uCount    = 3;
            fwi.dwTimeout = 0;
            FlashWindowEx(&fwi);
        }
        return 0;

    case WM_CLOSE:
        g_stop = true;
        KillTimer(hWnd, TIMER_COUNTDOWN);
        HideCountdownWindow();
        JoinWorker();
        UnregisterHotKey(hWnd, 1);
        UnregisterHotKey(hWnd, 2);
        DestroyWindow(hWnd);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }
    return DefWindowProcW(hWnd, msg, wp, lp);
}

// ============================================================
//  GUI 模式
// ============================================================
static int RunGui(int nCmdShow)
{
    Gdiplus::GdiplusStartupInput gdipIn;
    Gdiplus::GdiplusStartup(&g_gdipToken, &gdipIn, nullptr);

    LoadEmbeddedFont();

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    // 提前获取系统 DPI，使高分屏初始窗口尺寸准确
    {
        HDC sdc = GetDC(nullptr);
        if (sdc) {
            int d = GetDeviceCaps(sdc, LOGPIXELSY);
            if (d > 0) g_dpi = d;
            ReleaseDC(nullptr, sdc);
        }
    }

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MainProc;
    wc.hInstance = g_hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = g_icoApp ? g_icoApp : LoadIcon(nullptr, IDI_APPLICATION);
    wc.hIconSm = g_icoAppSm;
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kMainClass;
    if (!RegisterClassExW(&wc)) {
        UnloadEmbeddedFont();
        if (g_gdipToken) Gdiplus::GdiplusShutdown(g_gdipToken);
        return 1;
    }

    WNDCLASSEXW cc;
    ZeroMemory(&cc, sizeof(cc));
    cc.cbSize = sizeof(cc);
    cc.lpfnWndProc = CountProc;
    cc.hInstance = g_hInst;
    cc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    cc.hbrBackground = nullptr;
    cc.lpszClassName = kCountClass;
    RegisterClassExW(&cc);

    int w = S(780), h = S(600);
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int x = work.left + ((work.right - work.left) - w) / 2;
    int y = work.top  + ((work.bottom - work.top) - h) / 2;
    if (x < work.left) x = work.left;
    if (y < work.top)  y = work.top;

    HWND hWnd = CreateWindowExW(
        WS_EX_APPWINDOW, kMainClass, L"AutoTyper — 自动键入（虚拟机/远程桌面可用）",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        x, y, w, h,
        nullptr, nullptr, g_hInst, nullptr);
    if (!hWnd) {
        UnloadEmbeddedFont();
        if (g_gdipToken) Gdiplus::GdiplusShutdown(g_gdipToken);
        return 1;
    }

    ShowWindow(hWnd, g_selftest ? SW_SHOW : nCmdShow);
    UpdateWindow(hWnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_font)           DeleteObject(g_font);
    if (g_fontTitle)      DeleteObject(g_fontTitle);
    if (g_fontMedium)     DeleteObject(g_fontMedium);
    if (g_fontSmall)      DeleteObject(g_fontSmall);
    if (g_fontBadge)      DeleteObject(g_fontBadge);
    if (g_fontEdit)       DeleteObject(g_fontEdit);
    if (g_fontNum)        DeleteObject(g_fontNum);
    if (g_fontUnit)       DeleteObject(g_fontUnit);
    if (g_countFont)      DeleteObject(g_countFont);
    if (g_countFontSmall) DeleteObject(g_countFontSmall);
    if (g_countFontSub)   DeleteObject(g_countFontSub);
    UnloadEmbeddedFont();
    if (g_gdipToken)      Gdiplus::GdiplusShutdown(g_gdipToken);
    return 0;
}

// ============================================================
//  无界面模式（命令行）
// ============================================================
using at::Unescape;

static void ConsolePrint(const wchar_t* text)
{
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) return;
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h && h != INVALID_HANDLE_VALUE) {
        DWORD wr = 0;
        WriteConsoleW(h, text, (DWORD)wcslen(text), &wr, nullptr);
        WriteConsoleW(h, L"\r\n", 2, &wr, nullptr);
    }
    FreeConsole();
}

static int RunHeadless(const std::wstring& text, int delaySec, int intervalMs,
                       bool forceEnglish, bool humanize, bool enterAfter)
{
    if (delaySec > 0) {
        wchar_t buf[160];
        swprintf_s(buf,
            L"[AutoTyper] %d 秒后开始输入 %zu 个字符，请切换到目标窗口…",
            delaySec, at::CountCodePoints(text));
        ConsolePrint(buf);
        Sleep((DWORD)delaySec * 1000);
    }

    // 命令行以参数为准，其余高级项沿用 ini
    at::TypingOptions opts = g_typeOpts;
    opts.intervalMs    = intervalMs;
    opts.forceEnglish  = forceEnglish;
    opts.restoreLayout = forceEnglish;
    if (humanize) opts.humanize.enabled = true;
    if (enterAfter) opts.enterAfter = true;

    at::TypingReport rep = TypingWorker(text, opts);
    MessageBeep(MB_OK);

    switch (rep.status) {
    case at::TypingStatus::Blocked:
        ConsolePrint(L"[AutoTyper] 注入被拦截，请以管理员身份运行。");
        return 2;
    case at::TypingStatus::TargetHigherIL:
        ConsolePrint(L"[AutoTyper] 目标窗口权限更高，注入可能被拦截；请以管理员身份运行。");
        return 3;
    case at::TypingStatus::Empty:
        ConsolePrint(L"[AutoTyper] 文本为空。");
        return 1;
    default:
        break;
    }

    wchar_t done[160];
    swprintf_s(done, L"[AutoTyper] 完成：%d 个字符，%d 批。",
               rep.totalCodePoints, rep.batches);
    ConsolePrint(done);
    return 0;
}

// ============================================================
//  入口
// ============================================================
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int nCmdShow)
{
    g_hInst = hInst;
    LoadAppIcons();

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;

    std::wstring filePath;
    std::wstring inlineText;
    bool hasText = false;
    int delaySec = 3;
    int intervalMs = 8;
    bool forceEnglish = false;
    bool wantGui = false;
    bool humanize = false;
    bool enterAfter = false;
    int  batchChars = -1;      // -1 = 未指定，沿用 ini
    bool intervalSpecified = false;   // 未传 -i 时允许 ini 的 [typing] interval 生效

    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        auto next = [&](std::wstring& dst) -> bool {
            if (i + 1 >= argc) return false;
            dst = argv[++i];
            return true;
        };

        if (a == L"-f" || a == L"--file") {
            if (next(filePath)) hasText = true;
        } else if (a == L"-c" || a == L"--text") {
            std::wstring raw;
            if (next(raw)) { inlineText = Unescape(raw); hasText = true; }
        } else if (a == L"-d" || a == L"--delay") {
            std::wstring v;
            if (next(v)) delaySec = (int)wcstol(v.c_str(), nullptr, 10);
        } else if (a == L"-i" || a == L"--interval") {
            std::wstring v;
            if (next(v)) {
                intervalMs = (int)wcstol(v.c_str(), nullptr, 10);
                intervalSpecified = true;
            }
        } else if (a == L"--no-english") {
            forceEnglish = false;
        } else if (a == L"--english") {
            forceEnglish = true;
        } else if (a == L"--humanize") {
            humanize = true;
        } else if (a == L"--enter") {
            enterAfter = true;
        } else if (a == L"--batch") {
            std::wstring v;
            if (next(v)) batchChars = (int)wcstol(v.c_str(), nullptr, 10);
        } else if (a == L"--selftest") {
            g_selftest = true;
        } else if (a == L"--gui" || a == L"-g") {
            wantGui = true;
        } else if (a == L"-h" || a == L"--help" || a == L"/?") {
            ConsolePrint(
                L"AutoTyper 用法：\r\n"
                L"  AutoTyper.exe                              打开图形界面\r\n"
                L"  AutoTyper.exe -c \"文本\" [-d 3] [-i 8]      直接键入指定文本\r\n"
                L"  AutoTyper.exe -f 文件.txt [-d 3] [-i 8]    直接键入文件内容\r\n"
                L"  AutoTyper.exe --selftest                   运行自测\r\n"
                L"参数：\r\n"
                L"  -d  倒计时秒数（默认 3，0 立即开始）\r\n"
                L"  -i  每字符间隔毫秒（默认 8，0 最快）\r\n"
                L"  --batch N  每批注入字符数（0=自动，默认沿用 ini）\r\n"
                L"  --english / --no-english  是否在发送前切换英文键盘布局（默认不切）\r\n"
                L"  --humanize  启用拟人化节奏（默认关闭）\r\n"
                L"  --enter  输入完成后自动按一次回车（默认关闭）\r\n");
            LocalFree(argv);
            return 0;
        }
    }

    LocalFree(argv);

    if (delaySec < 0) delaySec = 0;
    if (delaySec > 60) delaySec = 60;
    if (intervalMs < 0) intervalMs = 0;
    if (intervalMs > 1000) intervalMs = 1000;

    if (g_selftest) {
        g_selftest = true;
        return RunGui(SW_SHOW);
    }

    if (hasText && !wantGui) {
        // 命令行模式也要读 ini 里的高级项（[typing] 段），但显式参数优先级更高
        LoadConfig();
        if (batchChars >= 0) {
            if (batchChars > 256) batchChars = 256;
            g_typeOpts.batchChars = batchChars;
        }
        if (!intervalSpecified) intervalMs = g_typeOpts.intervalMs;

        std::wstring text = inlineText;
        if (!filePath.empty()) {
            if (!ReadTextFile(filePath, text)) {
                ConsolePrint(L"[AutoTyper] 文件读取失败。");
                return 1;
            }
        }
        if (text.empty()) {
            ConsolePrint(L"[AutoTyper] 文本为空。");
            return 1;
        }
        return RunHeadless(text, delaySec, intervalMs, forceEnglish, humanize, enterAfter);
    }

    return RunGui(nCmdShow);
}
