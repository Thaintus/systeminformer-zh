/*
 * This file is part of System Informer.
 *
 * The provider publishes one coherent snapshot. Placement, animation and drawing
 * belong to the UI thread; timers run only while a transition or edge delay is active.
 */

#include <phapp.h>
#include <floatingball.h>
#include <floatingballlogic.h>
#include <floatingballrender.h>
#include <mainwnd.h>
#include <miniinfo.h>
#include <phplug.h>
#include <phsettings.h>
#include <procprv.h>
#include <settings.h>
#include <emenu.h>

#define FBP_UPDATE (WM_APP + 1)
#define FBP_TIMER_ANIMATION 1
#define FBP_TIMER_EDGE 2
#define FBP_ANIMATION_DURATION 180
#define FBP_SAMPLE_DURATION 240
#define FBP_RENDER_SCALE PH_FBP_RENDER_SCALE
#define FBP_PERCENT_HEIGHT_RATIO 34

typedef struct _PH_FBP_SAMPLE
{
    LONG Cpu;
    LONG Memory;
    ULONG64 IoRead;
    ULONG64 IoWrite;
    ULONG Processes;
    BOOLEAN Ready;
} PH_FBP_SAMPLE;

typedef struct _PH_FBP_CONFIG
{
    ULONG Primary;
    ULONG Secondary;
    ULONG Ring;
    ULONG Size;
    ULONG Opacity;
    BOOLEAN Animation;
    BOOLEAN Snap;
} PH_FBP_CONFIG;

typedef struct _PH_FBP_INK_CACHE
{
    ULONG MeasuredMask;
    ULONG AvailableMask;
    LONG Top[11]; // 0-9 and percent
    LONG Height[11];
} PH_FBP_INK_CACHE;

typedef struct _PH_FBP_FONT_CACHE
{
    HFONT Font;
    HFONT FittedFont;
    LONG Height;
    LONG Weight;
    LONG FittedHeight;
    LONG RequestedFittedHeight;
    LONG FittedWidth;
    LONG FittedMaxHeight;
    PH_FBP_INK_CACHE Ink;
    PH_FBP_INK_CACHE FittedInk;
} PH_FBP_FONT_CACHE;

typedef struct _PH_FBP_RENDER_CACHE
{
    HDC Dc;
    HBITMAP Bitmap;
    HGDIOBJ DefaultBitmap;
    PULONG Bits;
    HDC OutputDc;
    HBITMAP OutputBitmap;
    HGDIOBJ OutputDefaultBitmap;
    PULONG OutputBits;
    HRGN SurfaceClip;
    LONG Diameter;
    BOOLEAN Valid;
    HPEN Ring;
    HPEN Usage;
    HPEN Divider;
    COLORREF RingColor;
    COLORREF UsageColor;
    COLORREF DividerColor;
    PH_FBP_FONT_CACHE Fonts[6]; // Label, value and unit for each half.
} PH_FBP_RENDER_CACHE;

enum
{
    FbpMenuCpu = 1,
    FbpMenuMemory,
    FbpMenuIo,
    FbpMenuOptions,
    FbpMenuMainWindow,
    FbpMenuHide,
    FbpMenuSizeFirst = 100
};

static HWND PhFbpWindow;
static HWND PhFbpTooltip;
static LONG PhFbpDpi = USER_DEFAULT_SCREEN_DPI;
static PH_CALLBACK_REGISTRATION PhFbpRegistration;
static BOOLEAN PhFbpRegistered;
static BOOLEAN PhFbpCaptured;
static BOOLEAN PhFbpDragged;
static BOOLEAN PhFbpHover;
static BOOLEAN PhFbpMenuActive;
static BOOLEAN PhFbpCollapseInformation;
static BOOLEAN PhFbpHighContrast;
static BOOLEAN PhFbpAnimate;
static POINT PhFbpDownPoint;
static RECT PhFbpDownRect;
static RECT PhFbpDragOrigin;
static PH_FBP_EDGE PhFbpDragEdge;
static BOOLEAN PhFbpRestoringDrag;
static PH_FBP_CONFIG PhFbpConfig;
static PH_FBP_SAMPLE PhFbpSample;
static PH_FBP_SAMPLE PhFbpDisplaySample;
static PH_QUEUED_LOCK PhFbpSampleLock = PH_QUEUED_LOCK_INIT;
static volatile LONG PhFbpUpdatePosted;
static PH_FBP_EDGE PhFbpEdge;
static HMONITOR PhFbpDockMonitor;
static BOOLEAN PhFbpHidden;
static BOOLEAN PhFbpMoving;
static BOOLEAN PhFbpAnimatingValues;
static BOOLEAN PhFbpAnimatingHover;
static POINT PhFbpMoveFrom;
static POINT PhFbpMoveTo;
static ULONGLONG PhFbpMoveStarted;
static ULONGLONG PhFbpValuesStarted;
static ULONGLONG PhFbpHoverStarted;
static LONG PhFbpCpuFrom;
static LONG PhFbpMemoryFrom;
static LONG PhFbpCpuTo;
static LONG PhFbpMemoryTo;
static LONG PhFbpCpuDraw;
static LONG PhFbpMemoryDraw;
static LONG PhFbpHoverFrom;
static LONG PhFbpHoverTo;
static LONG PhFbpHoverDraw;
static WCHAR PhFbpWindowText[256];
static WCHAR PhFbpTooltipText[512];
static PH_FBP_RENDER_CACHE PhFbpRender;
static BOOLEAN PhFbpRegionValid;
static LONG PhFbpRegionSize;
static RECT PhFbpRegionClip;

static LRESULT CALLBACK PhpFbpWndProc(HWND WindowHandle, UINT Message, WPARAM WParam, LPARAM LParam);
static VOID PhpFbpResizeRegion(HWND WindowHandle);
static VOID PhpFbpScheduleEdge(VOID);

static VOID PhpFbpReadConfig(VOID)
{
    PhFbpConfig.Primary = PhGetIntegerSetting(SETTING_FLOATING_BALL_PRIMARY_METRIC);
    PhFbpConfig.Secondary = PhGetIntegerSetting(SETTING_FLOATING_BALL_SECONDARY_METRIC);
    PhFbpConfig.Ring = PhGetIntegerSetting(SETTING_FLOATING_BALL_RING_METRIC);
    PhFbpConfig.Size = min(max(PhGetIntegerSetting(SETTING_FLOATING_BALL_SIZE), PH_FLOATING_BALL_MIN_SIZE), PH_FLOATING_BALL_MAX_SIZE);
    PhFbpConfig.Opacity = min(max(PhGetIntegerSetting(SETTING_FLOATING_BALL_OPACITY), 40), 100);
    PhFbpConfig.Animation = !!PhGetIntegerSetting(SETTING_FLOATING_BALL_ANIMATION);
    PhFbpConfig.Snap = !!PhGetIntegerSetting(SETTING_FLOATING_BALL_SNAP_TO_EDGE);
    if (PhFbpConfig.Primary >= PhFloatingBallMetricNone)
        PhFbpConfig.Primary = PhFloatingBallMetricCpu;
    if (PhFbpConfig.Secondary >= PhFloatingBallMetricMax)
        PhFbpConfig.Secondary = PhFloatingBallMetricMemory;
    if (PhFbpConfig.Ring > 1)
        PhFbpConfig.Ring = 0;
}

static VOID PhpFbpAccessibility(VOID)
{
    BOOL animation = FALSE;
    HIGHCONTRAST contrast = { sizeof(HIGHCONTRAST) };

    PhFbpHighContrast = SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON);
    SystemParametersInfo(SPI_GETCLIENTAREAANIMATION, 0, &animation, 0);
    PhFbpAnimate = PhFbpConfig.Animation && animation && !PhFbpHighContrast;
    // Opacity is applied with the per-pixel alpha in UpdateLayeredWindow.
    // SetLayeredWindowAttributes would disable that presentation path.
}

static VOID PhpFbpWorkArea(_In_ HMONITOR Monitor, _Out_ PRECT WorkArea)
{
    MONITORINFO info = { sizeof(MONITORINFO) };

    if (GetMonitorInfo(Monitor, &info))
        *WorkArea = info.rcWork;
    else if (!SystemParametersInfo(SPI_GETWORKAREA, 0, WorkArea, 0))
        SetRect(WorkArea, 0, 0, max(GetSystemMetrics(SM_CXSCREEN), 1), max(GetSystemMetrics(SM_CYSCREEN), 1));
}

static HMONITOR PhpFbpMonitorForRect(_In_ PRECT Rectangle)
{
    POINT point = { Rectangle->left + (Rectangle->right - Rectangle->left) / 2,
        Rectangle->top + (Rectangle->bottom - Rectangle->top) / 2 };

    return MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST);
}

static LONG PhpFbpSize(_In_ PRECT WorkArea)
{
    return PhFbpFitSize(PhScaleToDisplay(PhFbpConfig.Size, PhFbpDpi), WorkArea);
}

static VOID PhpFbpReadSample(_Out_ PH_FBP_SAMPLE *Sample)
{
    // Painting and settings consume only the last sample accepted by the UI
    *Sample = PhFbpDisplaySample;
}

static VOID PhpFbpStartTimer(VOID)
{
    SetTimer(PhFbpWindow, FBP_TIMER_ANIMATION, 16, NULL);
}

static VOID PhpFbpInvalidate(_In_ HWND WindowHandle)
{
    PhFbpRender.Valid = FALSE;
    InvalidateRect(WindowHandle, NULL, FALSE);
}

static VOID PhpFbpUpdateValues(_In_ const PH_FBP_SAMPLE *Sample, _In_ BOOLEAN Animate)
{
    PhFbpCpuFrom = PhFbpCpuDraw;
    PhFbpMemoryFrom = PhFbpMemoryDraw;
    PhFbpCpuTo = Sample->Cpu;
    PhFbpMemoryTo = Sample->Memory;
    PhFbpValuesStarted = GetTickCount64();
    PhFbpAnimatingValues = Animate && IsWindowVisible(PhFbpWindow) && Sample->Ready && (PhFbpConfig.Ring ?
        PhFbpMemoryFrom != PhFbpMemoryTo : PhFbpCpuFrom != PhFbpCpuTo);

    // Keep the other metric current without spending animation frames on it
    if (PhFbpConfig.Ring)
        PhFbpCpuFrom = PhFbpCpuDraw = PhFbpCpuTo;
    else
        PhFbpMemoryFrom = PhFbpMemoryDraw = PhFbpMemoryTo;

    if (PhFbpAnimatingValues)
        PhpFbpStartTimer();
    else
    {
        PhFbpCpuDraw = PhFbpCpuTo;
        PhFbpMemoryDraw = PhFbpMemoryTo;
    }
}

static VOID PhpFbpMoveTo(_In_ LONG X, _In_ LONG Y, _In_ BOOLEAN Animate)
{
    RECT rect;

    GetWindowRect(PhFbpWindow, &rect);
    PhFbpMoveFrom.x = rect.left;
    PhFbpMoveFrom.y = rect.top;
    PhFbpMoveTo.x = X;
    PhFbpMoveTo.y = Y;
    PhFbpMoving = Animate && PhFbpAnimate && (rect.left != X || rect.top != Y);
    PhFbpMoveStarted = GetTickCount64();
    if (PhFbpMoving)
        PhpFbpStartTimer();
    else
        SetWindowPos(PhFbpWindow, NULL, X, Y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static VOID PhpFbpDockTarget(_In_ BOOLEAN Hidden, _Out_ PPOINT Point)
{
    RECT work, rect;
    LONG size;

    PhpFbpWorkArea(PhFbpDockMonitor, &work);
    GetWindowRect(PhFbpWindow, &rect);
    size = rect.right - rect.left;
    Point->x = rect.left;
    Point->y = rect.top;
    *Point = PhFbpDockPosition(*Point, size, &work, PhFbpEdge, Hidden);
}

static VOID PhpFbpReveal(_In_ BOOLEAN Animate)
{
    POINT point;

    KillTimer(PhFbpWindow, FBP_TIMER_EDGE);
    if (PhFbpEdge == FbpEdgeNone || (Animate && !PhFbpHidden))
        return;
    PhFbpHidden = FALSE;
    PhpFbpDockTarget(FALSE, &point);
    PhpFbpMoveTo(point.x, point.y, Animate);
}

static VOID PhpFbpScheduleEdge(VOID)
{
    if (PhFbpEdge != FbpEdgeNone && !PhFbpHover && !PhFbpCaptured && !PhFbpMenuActive && !PhFbpHidden)
        SetTimer(PhFbpWindow, FBP_TIMER_EDGE, 700, NULL);
}

static VOID PhpFbpSetHover(_In_ BOOLEAN Hover)
{
    if (PhFbpHover == Hover)
        return;
    if (Hover)
    {
        TRACKMOUSEEVENT track = { sizeof(TRACKMOUSEEVENT), TME_LEAVE, PhFbpWindow, 0 };
        TrackMouseEvent(&track);
    }
    PhFbpHover = Hover;
    PhFbpHoverFrom = PhFbpHoverDraw;
    PhFbpHoverTo = Hover ? 1000 : 0;
    PhFbpHoverStarted = GetTickCount64();
    PhFbpAnimatingHover = PhFbpAnimate;
    if (PhFbpAnimatingHover)
        PhpFbpStartTimer();
    else
    {
        PhFbpHoverDraw = PhFbpHoverTo;
        PhpFbpInvalidate(PhFbpWindow);
    }
    if (Hover)
        PhpFbpReveal(TRUE);
    else
        PhpFbpScheduleEdge();
}

static VOID PhpFbpResizeRegion(_In_ HWND WindowHandle)
{
    RECT rect, work, clipRect;
    HRGN region = NULL;
    LONG size;

    GetWindowRect(WindowHandle, &rect);
    size = rect.right - rect.left;
    SetRect(&clipRect, 0, 0, size, size);
    if (PhFbpEdge != FbpEdgeNone && PhFbpDockMonitor)
    {
        PhpFbpWorkArea(PhFbpDockMonitor, &work);
        clipRect.left = min(max(work.left - rect.left, 0), size);
        clipRect.top = min(max(work.top - rect.top, 0), size);
        clipRect.right = min(max(work.right - rect.left, 0), size);
        clipRect.bottom = min(max(work.bottom - rect.top, 0), size);
    }
    // 只在形状或贴边裁剪变化时重建窗口区域
    if (PhFbpRegionValid && PhFbpRegionSize == size && EqualRect(&PhFbpRegionClip, &clipRect))
        return;
    if (clipRect.left != 0 || clipRect.top != 0 || clipRect.right != size || clipRect.bottom != size)
    {
        // Only the monitor boundary is a hard clip. The circular silhouette
        // comes from coverage alpha, including transparent hit-test corners.
        region = CreateRectRgn(clipRect.left, clipRect.top, clipRect.right, clipRect.bottom);
        if (!region)
            return;
    }
    if (!SetWindowRgn(WindowHandle, region, IsWindowVisible(WindowHandle)))
    {
        if (region)
            DeleteObject(region);
    }
    else
    {
        PhFbpRegionSize = size;
        PhFbpRegionClip = clipRect;
        PhFbpRegionValid = TRUE;
    }
}

static VOID PhpFbpConstrain(_In_ BOOLEAN Snap, _In_ BOOLEAN RestoreHidden)
{
    RECT rect, work;
    MONITORINFO monitor = { sizeof(MONITORINFO) };
    LONG size, threshold;
    PH_FBP_EDGE edge = FbpEdgeNone;
    POINT point;

    GetWindowRect(PhFbpWindow, &rect);
    PhFbpMoving = FALSE;
    if (Snap && PhFbpConfig.Snap && PhFbpEdge != FbpEdgeNone &&
        GetMonitorInfo(PhFbpDockMonitor, &monitor))
        edge = PhFbpEdge;
    else
        PhFbpDockMonitor = PhpFbpMonitorForRect(&rect);
    PhpFbpWorkArea(PhFbpDockMonitor, &work);
    size = PhpFbpSize(&work);
    threshold = PhScaleToDisplay(20, PhFbpDpi);
    point.x = rect.left;
    point.y = rect.top;
    if (Snap && PhFbpConfig.Snap && edge == FbpEdgeNone)
        edge = PhFbpNearestEdge(point, size, &work, threshold);
    PhFbpEdge = edge;
    PhFbpHidden = RestoreHidden && edge != FbpEdgeNone;
    point = PhFbpClampPosition(point, size, &work);
    SetWindowPos(PhFbpWindow, NULL, point.x, point.y, size, size, SWP_NOZORDER | SWP_NOACTIVATE);
    if (edge != FbpEdgeNone)
    {
        PhpFbpDockTarget(PhFbpHidden, &point);
        PhpFbpMoveTo(point.x, point.y, !RestoreHidden);
    }
    PhpFbpResizeRegion(PhFbpWindow);
    PhpFbpScheduleEdge();
}

VOID PhSaveFloatingBallSettings(VOID)
{
    RECT rect;

    if (PhFbpWindow && !PhFbpCaptured && GetWindowRect(PhFbpWindow, &rect))
    {
        PH_INTEGER_PAIR position;
        POINT point = { rect.left, rect.top };

        // Store an in-monitor anchor and its edge, independent of animation or another screen's DPI.
        if (PhFbpEdge != FbpEdgeNone)
            PhpFbpDockTarget(FALSE, &point);
        else if (PhFbpMoving)
            point = PhFbpMoveTo;
        position.X = point.x;
        position.Y = point.y;
        PhSetIntegerPairSetting(SETTING_FLOATING_BALL_POSITION, position);
        PhSetIntegerSetting(SETTING_FLOATING_BALL_POSITION_VALID, TRUE);
        PhSetIntegerSetting(SETTING_FLOATING_BALL_DOCK_EDGE, PhFbpEdge);
    }
}

static PCWSTR PhpFbpMetricLabel(_In_ ULONG Metric)
{
    switch (Metric)
    {
    case PhFloatingBallMetricCpu: return L"CPU";
    case PhFloatingBallMetricMemory: return PhLocalizeString(L"Memory");
    case PhFloatingBallMetricIoRead: return PhLocalizeString(L"I/O read");
    case PhFloatingBallMetricIoWrite: return PhLocalizeString(L"I/O write");
    case PhFloatingBallMetricProcesses: return PhLocalizeString(L"Processes");
    default: return L"";
    }
}

static VOID PhpFbpFormatMetric(_In_ ULONG Metric, _In_ PH_FBP_SAMPLE *Sample,
    _Out_writes_bytes_(BufferLength) PWSTR Buffer, _In_ SIZE_T BufferLength)
{
    PH_FORMAT format[2];
    ULONG count = 1;

    if (!Sample->Ready)
        PhInitFormatS(&format[0], L"--");
    else if (Metric == PhFloatingBallMetricCpu || Metric == PhFloatingBallMetricMemory)
    {
        PhInitFormatU(&format[0], (Metric == PhFloatingBallMetricCpu ? Sample->Cpu : Sample->Memory) / 100);
        PhInitFormatC(&format[1], L'%');
        count = 2;
    }
    else if (Metric == PhFloatingBallMetricIoRead || Metric == PhFloatingBallMetricIoWrite)
    {
        PhInitFormatSizeWithPrecision(&format[0], Metric == PhFloatingBallMetricIoRead ? Sample->IoRead : Sample->IoWrite, 0);
        PhInitFormatS(&format[1], L"/s");
        count = 2;
    }
    else
        PhInitFormatU(&format[0], Sample->Processes);
    if (!PhFormatToBuffer(format, count, Buffer, BufferLength, NULL))
        Buffer[0] = UNICODE_NULL;
}

static COLORREF PhpFbpBlend(_In_ COLORREF From, _In_ COLORREF To, _In_ LONG Amount)
{
    return RGB(GetRValue(From) + (GetRValue(To) - GetRValue(From)) * Amount / 1000,
        GetGValue(From) + (GetGValue(To) - GetGValue(From)) * Amount / 1000,
        GetBValue(From) + (GetBValue(To) - GetBValue(From)) * Amount / 1000);
}

static COLORREF PhpFbpMetricColor(_In_ ULONG Metric, _In_ BOOLEAN Dark, _In_ COLORREF Accent)
{
    if (PhFbpHighContrast)
        return GetSysColor(COLOR_WINDOWTEXT);

    switch (Metric)
    {
    case PhFloatingBallMetricCpu:
        return PhGetUiMetricColor(PhUiMetricCpu, Dark, PhFbpHighContrast);
    case PhFloatingBallMetricMemory:
        return PhGetUiMetricColor(PhUiMetricMemory, Dark, PhFbpHighContrast);
    case PhFloatingBallMetricIoRead:
    case PhFloatingBallMetricIoWrite:
        return PhGetUiMetricColor(PhUiMetricIo, Dark, PhFbpHighContrast);
    default:
        return Accent;
    }
}

static VOID PhpFbpDeleteRenderCache(_Inout_ PH_FBP_RENDER_CACHE *Cache)
{
    if (Cache->Dc)
    {
        if (Cache->DefaultBitmap && Cache->DefaultBitmap != HGDI_ERROR)
            SelectObject(Cache->Dc, Cache->DefaultBitmap);
        if (Cache->Bitmap)
            DeleteObject(Cache->Bitmap);
        DeleteDC(Cache->Dc);
    }
    if (Cache->OutputDc)
    {
        if (Cache->OutputDefaultBitmap && Cache->OutputDefaultBitmap != HGDI_ERROR)
            SelectObject(Cache->OutputDc, Cache->OutputDefaultBitmap);
        if (Cache->OutputBitmap)
            DeleteObject(Cache->OutputBitmap);
        DeleteDC(Cache->OutputDc);
    }
    if (Cache->Ring)
        DeleteObject(Cache->Ring);
    if (Cache->Usage)
        DeleteObject(Cache->Usage);
    if (Cache->Divider)
        DeleteObject(Cache->Divider);
    if (Cache->SurfaceClip)
        DeleteObject(Cache->SurfaceClip);
    for (ULONG i = 0; i < RTL_NUMBER_OF(Cache->Fonts); i++)
    {
        if (Cache->Fonts[i].Font)
            DeleteObject(Cache->Fonts[i].Font);
        if (Cache->Fonts[i].FittedFont)
            DeleteObject(Cache->Fonts[i].FittedFont);
    }
    memset(Cache, 0, sizeof(*Cache));
}

static VOID PhpFbpReleaseRenderCache(VOID)
{
    PhpFbpDeleteRenderCache(&PhFbpRender);
}

static BOOLEAN PhpFbpPrepareRenderCache(_In_ LONG Diameter)
{
    PH_FBP_RENDER_CACHE cache = { 0 };
    BITMAPINFO info = { 0 };

    if (PhFbpRender.Dc && PhFbpRender.Diameter == Diameter)
        return TRUE;

    // Allocate both surfaces before replacing the cache. If memory is scarce,
    // keep the previous frame and retry on the next normal invalidation.
    cache.Dc = CreateCompatibleDC(NULL);
    cache.OutputDc = CreateCompatibleDC(NULL);
    if (!cache.Dc || !cache.OutputDc)
        goto Failed;
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = Diameter;
    info.bmiHeader.biHeight = -Diameter;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    cache.Bitmap = CreateDIBSection(cache.Dc, &info, DIB_RGB_COLORS, (PVOID *)&cache.Bits, NULL, 0);
    info.bmiHeader.biWidth = Diameter / FBP_RENDER_SCALE;
    info.bmiHeader.biHeight = -info.bmiHeader.biWidth;
    cache.OutputBitmap = CreateDIBSection(cache.OutputDc, &info, DIB_RGB_COLORS,
        (PVOID *)&cache.OutputBits, NULL, 0);
    if (cache.Bitmap && cache.Bits && cache.OutputBitmap && cache.OutputBits)
    {
        cache.DefaultBitmap = SelectObject(cache.Dc, cache.Bitmap);
        cache.OutputDefaultBitmap = SelectObject(cache.OutputDc, cache.OutputBitmap);
        if (cache.DefaultBitmap && cache.DefaultBitmap != HGDI_ERROR &&
            cache.OutputDefaultBitmap && cache.OutputDefaultBitmap != HGDI_ERROR)
        {
            cache.Diameter = Diameter;
            PhpFbpReleaseRenderCache();
            PhFbpRender = cache;
            return TRUE;
        }
    }
Failed:
    PhpFbpDeleteRenderCache(&cache);
    SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    return FALSE;
}

static VOID PhpFbpPreparePens(_In_ LONG Diameter, _In_ COLORREF Track, _In_ COLORREF Accent,
    _In_ COLORREF Divider)
{
    LONG ringWidth = max(MulDiv(Diameter, 3, PhFbpHighContrast ? 84 : 168), FBP_RENDER_SCALE);

    if (!PhFbpRender.Ring || PhFbpRender.RingColor != Track)
    {
        if (PhFbpRender.Ring)
            DeleteObject(PhFbpRender.Ring);
        PhFbpRender.Ring = CreatePen(PS_SOLID, ringWidth, Track);
        PhFbpRender.RingColor = Track;
    }
    if (!PhFbpRender.Usage || PhFbpRender.UsageColor != Accent)
    {
        LOGBRUSH usageBrush = { BS_SOLID };

        if (PhFbpRender.Usage)
            DeleteObject(PhFbpRender.Usage);
        usageBrush.lbColor = Accent;
        PhFbpRender.Usage = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND,
            ringWidth, &usageBrush, 0, NULL);
        PhFbpRender.UsageColor = Accent;
    }
    if (!PhFbpRender.Divider || PhFbpRender.DividerColor != Divider)
    {
        if (PhFbpRender.Divider)
            DeleteObject(PhFbpRender.Divider);
        PhFbpRender.Divider = CreatePen(PS_SOLID,
            max(MulDiv(Diameter, 1, PhFbpHighContrast ? 112 : 168), PhFbpHighContrast ? FBP_RENDER_SCALE : FBP_RENDER_SCALE / 2), Divider);
        PhFbpRender.DividerColor = Divider;
    }
}

static VOID PhpFbpDrawSurface(_In_ HDC Dc, _In_ LONG Diameter, _In_ LONG Stroke,
    _In_ COLORREF Surface, _In_ COLORREF Upper, _In_ COLORREF Lower, _In_ BOOLEAN Dark)
{
    // Fade the two metric tints into a bright central band behind the labels.
    TRIVERTEX vertices[6] =
    {
        { 0, 0 }, { Diameter, 0 },
        { Diameter, Diameter / 4 }, { 0, Diameter * 3 / 4 },
        { 0, Diameter }, { Diameter, Diameter }
    };
    GRADIENT_TRIANGLE triangles[4] = { { 0, 1, 2 }, { 0, 2, 3 }, { 3, 2, 5 }, { 3, 5, 4 } };
    COLORREF colors[6];
    INT savedDc;

    // The flat surface below remains the fallback when clipping or the native
    // gradient is unavailable. Cache only this size's region, never one per frame.
    if (!PhFbpRender.SurfaceClip)
        PhFbpRender.SurfaceClip = CreateEllipticRgn(Stroke, Stroke, Diameter - Stroke, Diameter - Stroke);
    if (!PhFbpRender.SurfaceClip)
        return;
    savedDc = SaveDC(Dc);
    if (!savedDc)
        return;
    if (SelectClipRgn(Dc, PhFbpRender.SurfaceClip) == ERROR)
    {
        RestoreDC(Dc, savedDc);
        return;
    }

    colors[0] = PhpFbpBlend(Upper, RGB(255, 255, 255), Dark ? 45 : 300);
    colors[1] = Upper;
    colors[2] = colors[3] = Surface;
    colors[4] = Lower;
    colors[5] = PhpFbpBlend(Lower, RGB(8, 15, 26), Dark ? 100 : 15);
    for (ULONG i = 0; i < RTL_NUMBER_OF(vertices); i++)
    {
        vertices[i].Red = (USHORT)(GetRValue(colors[i]) << 8);
        vertices[i].Green = (USHORT)(GetGValue(colors[i]) << 8);
        vertices[i].Blue = (USHORT)(GetBValue(colors[i]) << 8);
    }
    GdiGradientFill(Dc, vertices, RTL_NUMBER_OF(vertices), triangles, RTL_NUMBER_OF(triangles), GRADIENT_FILL_TRIANGLE);
    RestoreDC(Dc, savedDc);
}

static BOOLEAN PhpFbpMeasureText(_In_ HDC Dc, _In_ PCWSTR Text, _In_ LONG Count,
    _Out_ PSIZE Extent, _Out_opt_ PLONG InkTop, _Inout_ PH_FBP_INK_CACHE *Cache)
{
    MAT2 transform = { 0 };
    LONG top = MAXLONG;
    LONG bottom = -MAXLONG;

    memset(Extent, 0, sizeof(SIZE));
    if (InkTop)
        *InkTop = 0;
    if (!GetTextExtentPoint32(Dc, Text, Count, Extent))
        return FALSE;
    if (!InkTop)
        return TRUE;

    // Percentage values contain only ASCII digits. Fit their visible
    // outlines instead of reserving the font's unused ascent/descent space.
    // Cache each outline metric once per font so animation frames only read it.
    // Keep the normal line box if glyph metrics are unavailable or text changes.
    transform.eM11.value = transform.eM22.value = 1;
    for (LONG i = 0; i < Count; i++)
    {
        ULONG index;
        ULONG bit;

        if ((Text[i] < L'0' || Text[i] > L'9') && Text[i] != L'%')
            return TRUE;
        index = Text[i] == L'%' ? 10 : (ULONG)(Text[i] - L'0');
        bit = 1u << index;
        if (!(Cache->MeasuredMask & bit))
        {
            TEXTMETRIC metrics;
            GLYPHMETRICS glyph;

            Cache->MeasuredMask |= bit;
            if (GetTextMetrics(Dc, &metrics) &&
                GetGlyphOutline(Dc, Text[i], GGO_METRICS, &glyph, 0, NULL, &transform) != GDI_ERROR && glyph.gmBlackBoxY)
            {
                Cache->Top[index] = metrics.tmAscent - glyph.gmptGlyphOrigin.y;
                Cache->Height[index] = (LONG)glyph.gmBlackBoxY;
                Cache->AvailableMask |= bit;
            }
        }
        if (!(Cache->AvailableMask & bit))
            return TRUE;
        top = min(top, Cache->Top[index]);
        bottom = max(bottom, Cache->Top[index] + Cache->Height[index]);
    }
    if (bottom > top)
    {
        *InkTop = top;
        Extent->cy = bottom - top;
    }
    return TRUE;
}

static HFONT PhpFbpGetTextFont(_In_ HDC Dc, _In_ PCWSTR Text, _In_ LONG Width,
    _In_ LONG MaxHeight, _In_ LONG Height, _In_ LONG Weight, _In_ ULONG FontIndex,
    _Out_ PSIZE Extent, _Out_opt_ PLONG InkTop)
{
    PH_FBP_FONT_CACHE *cache = &PhFbpRender.Fonts[FontIndex];
    HGDIOBJ oldFont;
    HFONT font;
    LONG count = (LONG)PhCountStringZ(Text);

    Height = max(Height, 1);
    Width = max(Width, 1);
    MaxHeight = max(MaxHeight, 1);
    if (!cache->Font || cache->Height != Height || cache->Weight != Weight)
    {
        if (cache->Font) DeleteObject(cache->Font);
        if (cache->FittedFont) DeleteObject(cache->FittedFont);
        memset(cache, 0, sizeof(*cache));
        cache->Height = Height;
        cache->Weight = Weight;
        cache->Font = CreateFont(-Height, 0, 0, 0, Weight, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
            DEFAULT_PITCH, PH_UI_FONT_NAME);
    }
    font = cache->Font ? cache->Font : GetStockObject(DEFAULT_GUI_FONT);
    oldFont = SelectObject(Dc, font);
    if (PhpFbpMeasureText(Dc, Text, count, Extent, InkTop, &cache->Ink) &&
        (Extent->cx > Width || Extent->cy > MaxHeight) && cache->Font)
    {
        LONG fittedHeight = Height;
        LONG requestedFittedHeight;
        BOOLEAN fitted = FALSE;

        // Font height is an em size, not its full line height. Fit both axes so
        // fallback glyphs and the three-digit 100% value stay inside their row.
        if (Extent->cx > Width)
            fittedHeight = min(fittedHeight, MulDiv(Height, Width, Extent->cx));
        if (Extent->cy > MaxHeight)
            fittedHeight = min(fittedHeight, MulDiv(Height, max(MaxHeight - 1, 1), Extent->cy));
        fittedHeight = max(fittedHeight, 1);
        requestedFittedHeight = fittedHeight;
        if (cache->FittedFont && cache->RequestedFittedHeight == fittedHeight &&
            cache->FittedWidth == Width && cache->FittedMaxHeight == MaxHeight)
            fittedHeight = cache->FittedHeight;

        // GDI rounds hinted glyphs to whole pixels. The first proportional
        // estimate can still be one pixel too large; verify the actual ink
        // instead of sending a nearly fitting value through the small-text path.
        for (;;)
        {
            if (!cache->FittedFont || cache->FittedHeight != fittedHeight)
            {
                HFONT fittedFont = CreateFont(-fittedHeight, 0, 0, 0, Weight, FALSE, FALSE, FALSE,
                    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                    DEFAULT_PITCH, PH_UI_FONT_NAME);
                HGDIOBJ selectedFont;

                if (!fittedFont)
                    break;
                selectedFont = SelectObject(Dc, fittedFont);
                if (!selectedFont || selectedFont == HGDI_ERROR)
                {
                    DeleteObject(fittedFont);
                    break;
                }
                if (cache->FittedFont) DeleteObject(cache->FittedFont);
                memset(&cache->FittedInk, 0, sizeof(cache->FittedInk));
                cache->FittedHeight = fittedHeight;
                cache->FittedFont = fittedFont;
            }
            font = cache->FittedFont;
            SelectObject(Dc, font);
            if (!PhpFbpMeasureText(Dc, Text, count, Extent, InkTop, &cache->FittedInk))
                break;
            if (Extent->cx <= Width && Extent->cy <= MaxHeight)
            {
                fitted = TRUE;
                break;
            }
            if (fittedHeight == 1)
                break;
            fittedHeight--;
        }
        cache->RequestedFittedHeight = fitted ? requestedFittedHeight : 0;
        cache->FittedWidth = Width;
        cache->FittedMaxHeight = MaxHeight;
    }
    SelectObject(Dc, oldFont);
    return font;
}

static VOID PhpFbpDrawText(_In_ HDC Dc, _In_ PCWSTR Text, _In_ PRECT Rect,
    _In_ LONG Height, _In_ LONG Weight, _In_ COLORREF Color, _In_ ULONG FontIndex)
{
    SIZE extent;
    HFONT font = PhpFbpGetTextFont(Dc, Text, Rect->right - Rect->left,
        Rect->bottom - Rect->top, Height, Weight, FontIndex, &extent, NULL);
    HGDIOBJ oldFont = SelectObject(Dc, font);
    RECT rect = *Rect;

    SetTextColor(Dc, Color);
    DrawText(Dc, Text, (LONG)PhCountStringZ(Text), &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(Dc, oldFont);
}

static VOID PhpFbpDrawMetricValue(_In_ HDC Dc, _In_ ULONG Metric, _In_ PH_FBP_SAMPLE *Sample,
    _In_ PRECT Rect, _In_ LONG Height, _In_ COLORREF Foreground, _In_ COLORREF Secondary,
    _In_ ULONG FontIndex, _In_ BOOLEAN DetachedUnit)
{
    WCHAR text[64];

    // Keep the number visually dominant; place its readable unit at the shoulder.
    // Other metrics retain their units and use the same measured, cached font fitting.
    if (Sample->Ready &&
        (Metric == PhFloatingBallMetricCpu || Metric == PhFloatingBallMetricMemory))
    {
        PH_FORMAT format;
        SIZE numberExtent, unitExtent;
        HFONT numberFont, unitFont;
        HGDIOBJ oldFont;
        PH_FBP_FONT_CACHE *numberCache = &PhFbpRender.Fonts[FontIndex];
        LONG width = Rect->right - Rect->left;
        LONG maxHeight = Rect->bottom - Rect->top;
        ULONG percentage = (Metric == PhFloatingBallMetricCpu ? Sample->Cpu : Sample->Memory) / 100;
        LONG gap = max(maxHeight / 20, 1);
        // The unit has its own shoulder column, outside the large digit box.
        // A tiny percentage-width budget previously made it almost disappear.
        LONG unitWidth = max(MulDiv(maxHeight, 34, 100), 1);
        LONG unitHeight;
        LONG numberTop, unitTop;
        LONG x, numberY, unitY;
        RECT unitRect = *Rect;

        PhInitFormatU(&format, percentage);
        if (!PhFormatToBuffer(&format, 1, text, sizeof(text), NULL))
            return;
        // One- and two-digit readings share a large, stable font. Only 100
        // needs the three-digit fit. Start above the available ink height so
        // both axes, rather than the requested em size, determine the result.
        numberFont = PhpFbpGetTextFont(Dc, percentage >= 100 ? L"100" : L"88",
            max(DetachedUnit ? width : width - unitWidth - gap, 1), maxHeight,
            max(Height, maxHeight * 2), FW_SEMIBOLD, FontIndex, &numberExtent, &numberTop);
        // Size the unit from the fitted number's visible glyphs, not from the
        // original requested font. Each cache slot is fitted only once per
        // paint, avoiding repeated font replacement during ring animation.
        unitHeight = max(MulDiv(numberExtent.cy, FBP_PERCENT_HEIGHT_RATIO, 100), 1);
        unitFont = PhpFbpGetTextFont(Dc, L"%", unitWidth, unitHeight,
            unitHeight * 2, FW_NORMAL, FontIndex + 1, &unitExtent, &unitTop);
        if (numberExtent.cx <= 0 || numberExtent.cy <= 0 || unitExtent.cx <= 0 || unitExtent.cy <= 0)
            goto DrawPercentageFallback;

        oldFont = SelectObject(Dc, numberFont);
        if (!oldFont || oldFont == HGDI_ERROR)
            goto DrawPercentageFallback;
        if (!PhpFbpMeasureText(Dc, text, (LONG)PhCountStringZ(text), &numberExtent, &numberTop,
            numberFont == numberCache->FittedFont ? &numberCache->FittedInk : &numberCache->Ink))
        {
            SelectObject(Dc, oldFont);
            goto DrawPercentageFallback;
        }
        if (numberExtent.cy > maxHeight || unitExtent.cy > maxHeight ||
            numberExtent.cx + (DetachedUnit ? 0 : gap + unitExtent.cx) > width)
        {
            SelectObject(Dc, oldFont);
            goto DrawPercentageFallback;
        }

        x = Rect->left + (width - numberExtent.cx - (DetachedUnit ? 0 : gap + unitExtent.cx)) / 2;
        numberY = Rect->top + (maxHeight - numberExtent.cy) / 2;
        unitY = min(numberY, Rect->bottom - unitExtent.cy);
        unitRect.left = x + numberExtent.cx + gap;
        unitRect.right = unitRect.left + unitWidth;
        SetTextColor(Dc, Foreground);
        ExtTextOut(Dc, x, numberY - numberTop,
            ETO_CLIPPED, Rect, text, (UINT)PhCountStringZ(text), NULL);
        SelectObject(Dc, unitFont);
        SetTextColor(Dc, Secondary);
        ExtTextOut(Dc, x + numberExtent.cx + gap, unitY - unitTop,
            ETO_CLIPPED, &unitRect, L"%", 1, NULL);
        SelectObject(Dc, oldFont);
        return;

DrawPercentageFallback:
        {
            RECT numberRect = *Rect;
            RECT unitRect = *Rect;
            LONG fallbackUnitHeight = max(MulDiv(maxHeight, FBP_PERCENT_HEIGHT_RATIO, 100), 1);

            // Every failure above restores the caller's font before arriving
            // here. Separate runs keep the unit small even without ink metrics;
            // fitting them may replace cached fonts, so never reuse old handles.
            if (!DetachedUnit)
                numberRect.right = max(numberRect.left + 1, Rect->right - unitWidth - gap);
            unitRect.left = DetachedUnit ? Rect->right + gap : Rect->right - unitWidth;
            unitRect.right = unitRect.left + unitWidth;
            unitRect.top = Rect->top;
            unitRect.bottom = min(unitRect.top + fallbackUnitHeight, Rect->bottom);
            PhpFbpDrawText(Dc, text, &numberRect, Height, FW_SEMIBOLD, Foreground, FontIndex);
            PhpFbpDrawText(Dc, L"%", &unitRect, fallbackUnitHeight, FW_NORMAL, Secondary, FontIndex + 1);
        }
    }
    else
    {
        PhpFbpFormatMetric(Metric, Sample, text, sizeof(text));
        PhpFbpDrawText(Dc, text, Rect, Height, FW_SEMIBOLD, Foreground, FontIndex);
    }
}

static BOOLEAN PhpFbpRenderWindow(_In_ HWND WindowHandle)
{
    RECT client, rect, textRect;
    HDC buffer;
    HGDIOBJ oldPen, oldBrush;
    HPEN ring, usage;
    const PH_WINDOW_THEME_PALETTE *palette;
    COLORREF background, foreground, muted, track, accent, loadColor, border, surface, divider;
    COLORREF primaryColor, secondaryColor, upperSurface, lowerSurface;
    PH_FBP_SAMPLE sample;
    LONG diameter, inset, center, radius, ringValue, stroke;
    BOOLEAN dark;
    SIZE outputSize;
    POINT source = { 0, 0 };
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };

    GetClientRect(WindowHandle, &client);
    diameter = min(client.right, client.bottom);
    if (diameter <= 0 || diameter > MAXLONG / FBP_RENDER_SCALE)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    outputSize.cx = outputSize.cy = diameter;
    diameter *= FBP_RENDER_SCALE;
    if (!PhpFbpPrepareRenderCache(diameter))
        return FALSE;
    buffer = PhFbpRender.Dc;
    if (PhFbpRender.Valid)
        goto PresentBuffer;
    PhpFbpReadSample(&sample);
    ringValue = PhFbpConfig.Ring ? PhFbpMemoryDraw : PhFbpCpuDraw;
    palette = PhGetWindowThemePalette();
    background = PhEnableThemeSupport ? palette->BackgroundColor : GetSysColor(COLOR_WINDOW);
    dark = GetRValue(background) * 299 + GetGValue(background) * 587 + GetBValue(background) * 114 < 128000;
    accent = PhEnableThemeSupport ? palette->FocusBorderColor : GetSysColor(COLOR_HIGHLIGHT);
    primaryColor = PhpFbpMetricColor(PhFbpConfig.Primary, dark, accent);
    secondaryColor = PhpFbpMetricColor(PhFbpConfig.Secondary, dark, accent);
    // Stable blue/teal labels identify the metrics. Only the selected load arc
    // changes to orange/red; the two halves never compete as warning lights.
    loadColor = ringValue >= 9000 ? PhGetUiMetricColor(PhUiMetricCritical, dark, PhFbpHighContrast) :
        ringValue >= 7000 ? PhGetUiMetricColor(PhUiMetricWarning, dark, PhFbpHighContrast) :
        PhpFbpMetricColor(PhFbpConfig.Ring ? PhFloatingBallMetricMemory : PhFloatingBallMetricCpu, dark, accent);
    // Keep the pen colours independent of hover. Only the stock brush and
    // gradient change during a pointer transition, so the pens stay cached.
    surface = PhpFbpBlend(dark ? RGB(18, 28, 43) : RGB(253, 254, 255), background, 80);
    foreground = dark ? RGB(242, 247, 255) : RGB(23, 40, 61);
    track = PhpFbpBlend(surface, foreground, dark ? 165 : 125);
    divider = PhpFbpBlend(surface, foreground, dark ? 245 : 220);
    muted = PhpFbpBlend(surface, foreground, 780);
    border = PhpFbpBlend(surface, foreground, dark ? 275 : 225);
    border = PhpFbpBlend(border, accent, PhFbpDragged ? 920 : PhFbpCaptured ? 780 : PhFbpHoverDraw / 2);
    surface = PhpFbpBlend(surface, accent, PhFbpDragged ? 110 : PhFbpCaptured ? 85 : PhFbpHoverDraw / 25);
    upperSurface = PhpFbpBlend(surface, primaryColor, dark ? 255 : 185);
    lowerSurface = PhFbpConfig.Secondary != PhFloatingBallMetricNone ?
        PhpFbpBlend(surface, secondaryColor, dark ? 215 : 165) : upperSurface;
    // Small labels need more contrast than the outer progress arc.
    primaryColor = PhpFbpBlend(primaryColor, foreground, dark ? 100 : 230);
    secondaryColor = PhpFbpBlend(secondaryColor, foreground, dark ? 100 : 230);
    if (PhFbpHighContrast)
    {
        surface = GetSysColor(COLOR_WINDOW);
        primaryColor = secondaryColor = foreground = muted = GetSysColor(COLOR_WINDOWTEXT);
        border = track = GetSysColor(COLOR_WINDOWTEXT);
        divider = GetSysColor(COLOR_WINDOWTEXT);
        loadColor = GetSysColor(COLOR_HIGHLIGHT);
    }
    SetRect(&rect, 0, 0, diameter, diameter);
    SetDCBrushColor(buffer, border);
    FillRect(buffer, &rect, GetStockObject(DC_BRUSH));
    oldPen = SelectObject(buffer, GetStockObject(NULL_PEN));
    oldBrush = SelectObject(buffer, GetStockObject(DC_BRUSH));
    // The outer keyline carries hover, press and drag feedback. A solid
    // base remains visible if the gradient clip cannot be created.
    SetDCBrushColor(buffer, surface);
    stroke = max(MulDiv(diameter, 1, PhFbpHighContrast ? 70 : 110), 1);
    Ellipse(buffer, stroke, stroke, diameter - stroke, diameter - stroke);
    center = diameter / 2;
    if (!PhFbpHighContrast)
        PhpFbpDrawSurface(buffer, diameter, stroke, surface, upperSurface, lowerSurface, dark);
    inset = max(MulDiv(diameter, 4, 100), 1);
    radius = max(center - inset, 1);
    PhpFbpPreparePens(diameter, track, loadColor, divider);
    ring = PhFbpRender.Ring;
    usage = PhFbpRender.Usage;
    SetDCPenColor(buffer, track);
    SelectObject(buffer, ring ? ring : GetStockObject(DC_PEN));
    SelectObject(buffer, GetStockObject(NULL_BRUSH));
    Ellipse(buffer, center - radius, center - radius, center + radius, center + radius);
    if (sample.Ready && ringValue > 0 && usage)
    {
        POINT tip;

        SelectObject(buffer, usage);
        MoveToEx(buffer, center, center - radius, NULL);
        // AngleArc leaves the current position at the exact tip of the arc.
        // A contrasting pin marks small loads without adding another ring.
        if (AngleArc(buffer, center, center, radius, 90, -(FLOAT)ringValue * 0.036f) &&
            !PhFbpHighContrast && GetCurrentPositionEx(buffer, &tip))
        {
            LONG dot = max(MulDiv(diameter, PhFbpCaptured ? 28 : 24, 1000), 2);
            LONG core = max(dot * 2 / 5, 1);

            SelectObject(buffer, GetStockObject(NULL_PEN));
            SelectObject(buffer, GetStockObject(DC_BRUSH));
            SetDCBrushColor(buffer, loadColor);
            Ellipse(buffer, tip.x - dot, tip.y - dot, tip.x + dot, tip.y + dot);
            SetDCBrushColor(buffer, surface);
            Ellipse(buffer, tip.x - core, tip.y - core, tip.x + core, tip.y + core);
        }
    }
    SelectObject(buffer, GetStockObject(NULL_PEN));
    SetBkMode(buffer, TRANSPARENT);
    if (PhFbpConfig.Secondary != PhFloatingBallMetricNone)
    {
        // Mirror the control points around the centre. The ends flatten out
        // under each label and the middle clears both digit boxes.
        LONG reach = MulDiv(diameter, 37, 100);
        LONG bend = MulDiv(diameter, 13, 100);
        LONG shoulder = MulDiv(diameter, 17, 100);
        POINT seam[4] =
        {
            { center - reach, center + bend }, { center - shoulder, center + bend },
            { center + shoulder, center - bend }, { center + reach, center - bend }
        };

        SetDCPenColor(buffer, divider);
        SelectObject(buffer, PhFbpRender.Divider ? PhFbpRender.Divider : GetStockObject(DC_PEN));
        PolyBezier(buffer, seam, RTL_NUMBER_OF(seam));
        SelectObject(buffer, GetStockObject(NULL_PEN));

        for (ULONG i = 0; i < 2; i++)
        {
            ULONG metric = i ? PhFbpConfig.Secondary : PhFbpConfig.Primary;
            ULONG fontIndex = i * 3;
            RECT labelRect, valueRect;

            // Give the upper/lower readings the broad interior of each half.
            // Opposing labels sit above the left end and below the right end
            // of the divider, balancing the two halves like a yin-yang layout.
            SetRect(&labelRect, diameter * 12 / 100, diameter * 43 / 100,
                diameter * 36 / 100, diameter * 55 / 100);
            // Reserve these bounds exclusively for digits, with the small unit
            // on the open right shoulder. Mirror the actual digit boxes so
            // neither reading is pushed towards the diagonal by its percent sign.
            SetRect(&valueRect, diameter * 20 / 100, diameter * 14 / 100,
                diameter * 66 / 100, diameter * 42 / 100);

            if (i)
            {
                // Rotate both bounds around the centre so labels and readings
                // remain symmetric, including rounding at the minimum size.
                SetRect(&labelRect, diameter - labelRect.right, diameter - labelRect.bottom,
                    diameter - labelRect.left, diameter - labelRect.top);
                SetRect(&valueRect, diameter - valueRect.right, diameter - valueRect.bottom,
                    diameter - valueRect.left, diameter - valueRect.top);
            }

            PhpFbpDrawText(buffer, PhpFbpMetricLabel(metric), &labelRect,
                diameter * 12 / 100, FW_SEMIBOLD, i ? secondaryColor : primaryColor, fontIndex);
            PhpFbpDrawMetricValue(buffer, metric, &sample, &valueRect,
                diameter * 40 / 100, foreground, muted, fontIndex + 1, TRUE);
        }
    }
    else
    {
        // A single configured metric retains the full-width, centred layout.
        SetRect(&textRect, diameter * 28 / 100, diameter * 13 / 100,
            diameter * 72 / 100, diameter * 29 / 100);
        PhpFbpDrawText(buffer, PhpFbpMetricLabel(PhFbpConfig.Primary), &textRect,
            diameter * 14 / 100, FW_SEMIBOLD, primaryColor, 0);
        SetRect(&textRect, diameter * 12 / 100, diameter * 29 / 100,
            diameter * 88 / 100, diameter * 74 / 100);
        PhpFbpDrawMetricValue(buffer, PhFbpConfig.Primary, &sample, &textRect,
            diameter * 48 / 100, foreground, muted, 1, FALSE);
    }
    SelectObject(buffer, oldPen);
    SelectObject(buffer, oldBrush);
    // GDI may batch writes to DIB memory. Finish them before the CPU converts
    // coverage into premultiplied alpha; GDI's alpha bytes are not meaningful.
    GdiFlush();
    if (!PhFbpDownsampleCircular(PhFbpRender.Bits, PhFbpRender.OutputBits, outputSize.cx))
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    PhFbpRender.Valid = TRUE;
PresentBuffer:
    blend.SourceConstantAlpha = (BYTE)(PhFbpHighContrast ? 255 : MulDiv(PhFbpConfig.Opacity, 255, 100));
    // NULL destination preserves the current position during drag/DPI changes.
    // A failed upload leaves Windows' last composed frame intact. The next
    // invalidation retries it without switching layered-window modes or timers.
    return !!UpdateLayeredWindow(WindowHandle, NULL, NULL, &outputSize,
        PhFbpRender.OutputDc, &source, 0, &blend, ULW_ALPHA);
}

static VOID PhpFbpPaint(_In_ HWND WindowHandle)
{
    PAINTSTRUCT paint;

    BeginPaint(WindowHandle, &paint);
    PhpFbpRenderWindow(WindowHandle);
    EndPaint(WindowHandle, &paint);
}

static VOID PhpFbpCaptureProviderSample(
    _In_opt_ PPH_PROCESS_PROVIDER_UPDATED_EVENT Event,
    _Out_ PH_FBP_SAMPLE *Sample
    )
{
    ULONG elapsed = Event ? Event->ElapsedMilliseconds : PhProcessProviderElapsedMilliseconds;
    ULONG64 total = PhSystemBasicInformation.NumberOfPhysicalPages;
    ULONG64 available = min((ULONG64)PhPerfInformation.AvailablePages, total);
    FLOAT cpu = min(max(PhCpuKernelUsage + PhCpuUserUsage, 0.0f), 1.0f);

    memset(Sample, 0, sizeof(PH_FBP_SAMPLE));
    Sample->Cpu = (LONG)(cpu * 10000 + 0.5f);
    Sample->Memory = total ? (LONG)((total - available) * 10000 / total) : 0;
    Sample->Processes = PhTotalProcesses;
    Sample->Ready = PhProcessStatisticsInitialized && (!Event || Event->RunCount != 0);
    if (Sample->Ready)
    {
        Sample->IoRead = PhFbpRate(PhIoReadDelta.Delta, elapsed);
        Sample->IoWrite = PhFbpRate(PhIoWriteDelta.Delta, elapsed);
    }
}

_Function_class_(PH_CALLBACK_FUNCTION)
static VOID NTAPI PhpFbpProviderUpdated(_In_opt_ PVOID Parameter, _In_opt_ PVOID Context)
{
    PH_FBP_SAMPLE sample;

    UNREFERENCED_PARAMETER(Context);
    if (!SystemInformer_GetUpdateAutomatically())
        return;

    PhpFbpCaptureProviderSample(Parameter, &sample);
    PhAcquireQueuedLockExclusive(&PhFbpSampleLock);
    if (!SystemInformer_GetUpdateAutomatically())
    {
        PhReleaseQueuedLockExclusive(&PhFbpSampleLock);
        return;
    }
    PhFbpSample = sample;
    PhReleaseQueuedLockExclusive(&PhFbpSampleLock);
    if (!InterlockedExchange(&PhFbpUpdatePosted, TRUE))
    {
        if (!PostMessage(PhFbpWindow, FBP_UPDATE, 0, 0))
            InterlockedExchange(&PhFbpUpdatePosted, FALSE);
    }
}

static VOID PhpFbpStopUpdates(VOID)
{
    if (PhFbpRegistered)
    {
        PhUnregisterCallback(PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent), &PhFbpRegistration);
        PhFbpRegistered = FALSE;
    }
}

static VOID PhpFbpUpdateText(VOID)
{
    PH_FBP_SAMPLE sample;
    PH_FORMAT format[5];
    WCHAR primary[64], secondary[64], title[192], text[256];
    WCHAR tooltip[RTL_NUMBER_OF(PhFbpTooltipText)];
    TOOLINFO tool = { sizeof(TOOLINFO) };

    PhpFbpReadSample(&sample);
    PhpFbpFormatMetric(PhFbpConfig.Primary, &sample, primary, sizeof(primary));
    PhpFbpFormatMetric(PhFbpConfig.Secondary, &sample, secondary, sizeof(secondary));
    PhInitFormatS(&format[0], PhpFbpMetricLabel(PhFbpConfig.Primary));
    PhInitFormatS(&format[1], L": ");
    PhInitFormatS(&format[2], primary);
    PhInitFormatS(&format[3], PhFbpConfig.Secondary == PhFloatingBallMetricNone ? L"" : L" / ");
    PhInitFormatS(&format[4], PhFbpConfig.Secondary == PhFloatingBallMetricNone ? L"" : PhpFbpMetricLabel(PhFbpConfig.Secondary));
    if (PhFormatToBuffer(format, 5, title, sizeof(title), NULL))
    {
        PH_FORMAT caption[3];
        PhInitFormatS(&caption[0], title);
        PhInitFormatC(&caption[1], L' ');
        PhInitFormatS(&caption[2], PhFbpConfig.Secondary == PhFloatingBallMetricNone ? L"" : secondary);
        if (!PhFormatToBuffer(caption, 3, text, sizeof(text), NULL))
            return;

        // Keep the accessible window caption concise, and retain the operation
        // hint after the first sample replaces the startup tooltip.
        PhInitFormatS(&caption[0], text);
        PhInitFormatS(&caption[1], L"\r\n");
        PhInitFormatS(&caption[2], PhLocalizeString(L"Click for process details. Drag to move; right-click for more options."));
        if (!PhFormatToBuffer(caption, RTL_NUMBER_OF(caption), tooltip, sizeof(tooltip), NULL))
            return;

        if (!PhEqualStringZ(text, PhFbpWindowText, FALSE))
        {
            PhCopyStringZ(text, PhCountStringZ(text), PhFbpWindowText, RTL_NUMBER_OF(PhFbpWindowText), NULL);
            SetWindowText(PhFbpWindow, PhFbpWindowText);
        }
        if (PhEqualStringZ(tooltip, PhFbpTooltipText, FALSE))
            return;
        PhCopyStringZ(tooltip, PhCountStringZ(tooltip), PhFbpTooltipText, RTL_NUMBER_OF(PhFbpTooltipText), NULL);
    }
    else
        return;
    tool.hwnd = PhFbpWindow;
    tool.uId = (UINT_PTR)PhFbpWindow;
    tool.uFlags = TTF_IDISHWND;
    tool.lpszText = PhFbpTooltipText;
    if (PhFbpTooltip)
        SendMessage(PhFbpTooltip, TTM_UPDATETIPTEXT, 0, (LPARAM)&tool);
}

static VOID PhpFbpShowInformation(_In_opt_ PCWSTR Section, _In_ BOOLEAN Hide)
{
    PhpFbpReveal(FALSE);
    PhShowFloatingBallInformation(PhFbpWindow, Section, Hide);
    PhpFbpScheduleEdge();
}

static VOID PhpFbpContextMenu(_In_ HWND WindowHandle, _In_ POINT Point)
{
    static const ULONG sizePresets[] =
    {
        PH_FLOATING_BALL_MIN_SIZE,
        64,
        72,
        PH_FLOATING_BALL_MAX_SIZE
    };
    PPH_EMENU menu, item, sizeMenu;
    WCHAR sizeLabels[RTL_NUMBER_OF(sizePresets)][32];
    ULONG command = 0;

    PhpFbpReveal(FALSE);
    PhFbpMenuActive = TRUE;
    menu = PhCreateEMenu();
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, FbpMenuCpu, PhLocalizeString(L"CPU information"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, FbpMenuMemory, PhLocalizeString(L"Memory information"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, FbpMenuIo, PhLocalizeString(L"I/O information"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);
    sizeMenu = PhCreateEMenuItem(0, 0, PhLocalizeString(L"Size"), NULL, NULL);
    for (ULONG i = 0; i < RTL_NUMBER_OF(sizePresets); i++)
    {
        PH_FORMAT format[2];
        ULONG flags = PH_EMENU_RADIOCHECK;

        PhInitFormatU(&format[0], sizePresets[i]);
        PhInitFormatS(&format[1], L" px");
        if (!PhFormatToBuffer(format, RTL_NUMBER_OF(format), sizeLabels[i], sizeof(sizeLabels[i]), NULL))
            continue;
        if (PhFbpConfig.Size == sizePresets[i])
            flags |= PH_EMENU_CHECKED;

        // These labels stay alive until the synchronous menu is destroyed below.
        PhInsertEMenuItem(sizeMenu, PhCreateEMenuItem(flags, FbpMenuSizeFirst + i, sizeLabels[i], NULL, NULL), ULONG_MAX);
    }
    PhInsertEMenuItem(menu, sizeMenu, ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, FbpMenuOptions, PhLocalizeString(L"Floating monitor settings..."), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, FbpMenuMainWindow, PhLocalizeString(L"Show main window"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, FbpMenuHide, PhLocalizeString(L"Hide floating monitor"), NULL, NULL), ULONG_MAX);
    SetForegroundWindow(WindowHandle);
    item = PhShowEMenu(menu, WindowHandle, PH_EMENU_SHOW_LEFTRIGHT, PH_ALIGN_LEFT | PH_ALIGN_TOP, Point.x, Point.y);
    if (item)
        command = item->Id;
    PhDestroyEMenu(menu);
    PhFbpMenuActive = FALSE;
    PostMessage(WindowHandle, WM_NULL, 0, 0);
    if (command >= FbpMenuSizeFirst && command - FbpMenuSizeFirst < RTL_NUMBER_OF(sizePresets))
    {
        PhSetIntegerSetting(SETTING_FLOATING_BALL_SIZE, sizePresets[command - FbpMenuSizeFirst]);
        PhApplyFloatingBallSettings();
        SystemInformer_SaveAllSettings();
    }
    else switch (command)
    {
    case FbpMenuCpu: PhpFbpShowInformation(L"CPU", FALSE); break;
    case FbpMenuMemory: PhpFbpShowInformation(L"Physical memory", FALSE); break;
    case FbpMenuIo: PhpFbpShowInformation(L"I/O", FALSE); break;
    case FbpMenuOptions: PhShowOptionsDialog(PhMainWndHandle, L"Floating monitor"); break;
    case FbpMenuMainWindow: SystemInformer_ToggleVisible(TRUE); break;
    case FbpMenuHide: PhSetFloatingBallEnabled(FALSE); break;
    }
    if (PhFbpWindow)
    {
        POINT cursor;
        PhpFbpSetHover(GetCursorPos(&cursor) && WindowFromPoint(cursor) == PhFbpWindow);
        PhpFbpScheduleEdge();
    }
}

static BOOLEAN PhpFbpPointerInDockArea(VOID)
{
    POINT point, origin;
    RECT rect;
    LONG size;

    if (!GetCursorPos(&point) || !GetWindowRect(PhFbpWindow, &rect))
        return FALSE;
    size = rect.right - rect.left;
    PhpFbpDockTarget(FALSE, &origin);
    SetRect(&rect, origin.x, origin.y, origin.x + size, origin.y + size);
    // The original hover point may fall outside the circle as it slides out.
    // Keep the reveal corridor active until the pointer actually leaves it.
    return PtInRect(&rect, point);
}

static VOID PhpFbpAnimateFrame(VOID)
{
    LONG previousRing = PhFbpConfig.Ring ? PhFbpMemoryDraw : PhFbpCpuDraw;
    LONG previousHover = PhFbpHoverDraw;

    // Freezing data must not freeze dragging, hover or edge transitions
    if (PhFbpAnimatingValues && !SystemInformer_GetUpdateAutomatically())
        PhFbpAnimatingValues = FALSE;

    if (PhFbpMoving)
    {
        ULONGLONG elapsed = GetTickCount64() - PhFbpMoveStarted;
        LONG x = PhFbpEaseValue(PhFbpMoveFrom.x, PhFbpMoveTo.x, elapsed, FBP_ANIMATION_DURATION);
        LONG y = PhFbpEaseValue(PhFbpMoveFrom.y, PhFbpMoveTo.y, elapsed, FBP_ANIMATION_DURATION);

        SetWindowPos(PhFbpWindow, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        if (elapsed >= FBP_ANIMATION_DURATION)
        {
            PhFbpMoving = FALSE;
            PhSaveFloatingBallSettings();
        }
    }
    if (PhFbpAnimatingValues)
    {
        ULONGLONG elapsed = GetTickCount64() - PhFbpValuesStarted;

        // PhpFbpUpdateValues already snapped the non-ring metric to its target.
        if (PhFbpConfig.Ring)
            PhFbpMemoryDraw = PhFbpEaseValue(PhFbpMemoryFrom, PhFbpMemoryTo, elapsed, FBP_SAMPLE_DURATION);
        else
            PhFbpCpuDraw = PhFbpEaseValue(PhFbpCpuFrom, PhFbpCpuTo, elapsed, FBP_SAMPLE_DURATION);
        if (elapsed >= FBP_SAMPLE_DURATION)
            PhFbpAnimatingValues = FALSE;
    }
    if (PhFbpAnimatingHover)
    {
        ULONGLONG elapsed = GetTickCount64() - PhFbpHoverStarted;

        PhFbpHoverDraw = PhFbpEaseValue(PhFbpHoverFrom, PhFbpHoverTo, elapsed, FBP_ANIMATION_DURATION);
        if (elapsed >= FBP_ANIMATION_DURATION)
            PhFbpAnimatingHover = FALSE;
    }
    // 单纯移动窗口或插值取整未变时，不重复绘制相同内容
    if (previousRing != (PhFbpConfig.Ring ? PhFbpMemoryDraw : PhFbpCpuDraw) ||
        previousHover != PhFbpHoverDraw)
        PhpFbpInvalidate(PhFbpWindow);
    if (!PhFbpMoving && !PhFbpAnimatingValues && !PhFbpAnimatingHover)
        KillTimer(PhFbpWindow, FBP_TIMER_ANIMATION);
}

static VOID PhpFbpEndDrag(_In_ BOOLEAN Cancelled)
{
    HWND window = PhFbpWindow;
    BOOLEAN dragged = PhFbpDragged;
    BOOLEAN hover;
    POINT cursor;

    // ReleaseCapture synchronously sends WM_CAPTURECHANGED.
    PhFbpCaptured = PhFbpDragged = FALSE;
    if (GetCapture() == window)
        ReleaseCapture();
    if (PhFbpWindow != window)
        return;

    if (dragged && Cancelled)
    {
        // The pointer baseline is rebased on each DPI change. Keep the original
        // bounds separate so cancelling a cross-monitor drag can still undo it.
        PhFbpEdge = PhFbpDragEdge;
        PhFbpDockMonitor = PhpFbpMonitorForRect(&PhFbpDragOrigin);
        PhFbpRestoringDrag = TRUE;
        SetWindowPos(window, NULL, PhFbpDragOrigin.left, PhFbpDragOrigin.top,
            PhFbpDragOrigin.right - PhFbpDragOrigin.left, PhFbpDragOrigin.bottom - PhFbpDragOrigin.top,
            SWP_NOZORDER | SWP_NOACTIVATE);
        PhFbpRestoringDrag = FALSE;
        if (PhFbpWindow != window)
            return;
        PhpFbpConstrain(PhFbpDragEdge != FbpEdgeNone, FALSE);
    }
    else if (dragged)
        PhpFbpConstrain(TRUE, FALSE);

    if (PhFbpWindow != window)
        return;
    if (!Cancelled)
        PhSaveFloatingBallSettings();
    PhpFbpInvalidate(window);
    hover = GetCursorPos(&cursor) && WindowFromPoint(cursor) == window;
    if (dragged && !GetCapture())
        PhSetCursor(PhLoadCursor(NULL, hover ? IDC_HAND : IDC_ARROW));
    PhpFbpSetHover(hover);
    if (!Cancelled && !dragged)
        PhpFbpShowInformation(NULL, PhFbpCollapseInformation);
    else
        PhpFbpScheduleEdge();
}

static ULONG64 PhpFbpDisplayedMetric(_In_ const PH_FBP_SAMPLE *Sample, _In_ ULONG Metric)
{
    switch (Metric)
    {
    case PhFloatingBallMetricCpu: return Sample->Cpu / 100;
    case PhFloatingBallMetricMemory: return Sample->Memory / 100;
    case PhFloatingBallMetricIoRead: return Sample->IoRead;
    case PhFloatingBallMetricIoWrite: return Sample->IoWrite;
    case PhFloatingBallMetricProcesses: return Sample->Processes;
    default: return 0;
    }
}

static LRESULT CALLBACK PhpFbpWndProc(HWND WindowHandle, UINT Message, WPARAM WParam, LPARAM LParam)
{
    switch (Message)
    {
    case WM_CREATE:
        {
            TOOLINFO tool = { sizeof(TOOLINFO) };
            PhFbpDpi = PhGetWindowDpi(WindowHandle);
            PhFbpTooltip = CreateWindowEx(WS_EX_TOPMOST, TOOLTIPS_CLASS, NULL,
                WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT, CW_USEDEFAULT,
                CW_USEDEFAULT, CW_USEDEFAULT, WindowHandle, NULL, PhInstanceHandle, NULL);
            if (PhFbpTooltip)
            {
                tool.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
                tool.hwnd = WindowHandle;
                tool.uId = (UINT_PTR)WindowHandle;
                tool.lpszText = (PWSTR)PhLocalizeString(L"Click for process details. Drag to move; right-click for more options.");
                SendMessage(PhFbpTooltip, TTM_ADDTOOL, 0, (LPARAM)&tool);
                SendMessage(PhFbpTooltip, TTM_SETMAXTIPWIDTH, 0, PhScaleToDisplay(320, PhFbpDpi));
            }
            PhpFbpResizeRegion(WindowHandle);
        }
        return 0;
    case WM_SIZE:
        {
            RECT client;

            // Layered windows do not resize their backing bitmap automatically.
            // Avoid invalidating a same-size notification during presentation.
            GetClientRect(WindowHandle, &client);
            if (PhFbpRender.Diameter / FBP_RENDER_SCALE != min(client.right, client.bottom))
                PhpFbpInvalidate(WindowHandle);
            PhpFbpResizeRegion(WindowHandle);
            PhMoveFloatingBallInformation(WindowHandle);
        }
        return 0;
    case WM_MOVE:
        PhpFbpResizeRegion(WindowHandle);
        PhMoveFloatingBallInformation(WindowHandle);
        return 0;
    case WM_ERASEBKGND: return TRUE;
    case WM_PAINT: PhpFbpPaint(WindowHandle); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR:
        if (PhFbpDragged)
        {
            PhSetCursor(PhLoadCursor(NULL, IDC_SIZEALL));
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE:
        if (!PhFbpCaptured && !PhFbpHover)
            PhpFbpSetHover(TRUE);
        if (PhFbpCaptured)
        {
            POINT point;
            LONG dx, dy;
            if (!GetCursorPos(&point))
                return 0;
            dx = point.x - PhFbpDownPoint.x;
            dy = point.y - PhFbpDownPoint.y;
            if (!PhFbpDragged)
            {
                if (abs(dx) < PhGetSystemMetrics(SM_CXDRAG, PhFbpDpi) &&
                    abs(dy) < PhGetSystemMetrics(SM_CYDRAG, PhFbpDpi))
                    return 0;

                PhFbpDragged = TRUE;
                PhFbpMoving = FALSE;
                PhFbpHidden = FALSE;
                PhFbpEdge = FbpEdgeNone;
                PhSetCursor(PhLoadCursor(NULL, IDC_SIZEALL));
                PhpFbpInvalidate(WindowHandle);
            }
            SetWindowPos(WindowHandle, NULL, PhFbpDownRect.left + dx, PhFbpDownRect.top + dy,
                0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;
    case WM_MOUSELEAVE: PhpFbpSetHover(FALSE); return 0;
    case WM_LBUTTONDOWN:
        if (PhFbpCaptured || PhFbpMenuActive)
            return 0;
        PhFbpCollapseInformation = PhIsFloatingBallInformationVisible();
        SetForegroundWindow(WindowHandle);
        if (PhFbpWindow != WindowHandle)
            return 0;
        PhpFbpReveal(FALSE);
        PhFbpMoving = FALSE;
        if (PhFbpTooltip) SendMessage(PhFbpTooltip, TTM_POP, 0, 0);
        if (GetCursorPos(&PhFbpDownPoint) && GetWindowRect(WindowHandle, &PhFbpDownRect))
        {
            PhFbpDragOrigin = PhFbpDownRect;
            PhFbpDragEdge = PhFbpEdge;
            SetCapture(WindowHandle);
            if (PhFbpWindow == WindowHandle && GetCapture() == WindowHandle)
            {
                PhFbpCaptured = TRUE;
                PhpFbpInvalidate(WindowHandle);
                return 0;
            }
        }
        if (PhFbpWindow == WindowHandle)
            PhpFbpScheduleEdge();
        return 0;
    case WM_LBUTTONUP:
        if (PhFbpCaptured) PhpFbpEndDrag(FALSE);
        return 0;
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
        if (PhFbpCaptured) PhpFbpEndDrag(TRUE);
        return 0;
    case WM_CONTEXTMENU:
        {
            POINT point;
            RECT rect;
            if (PhFbpCaptured || PhFbpMenuActive)
                return 0;
            if (LParam == (LPARAM)-1)
            {
                GetWindowRect(WindowHandle, &rect);
                point.x = rect.left + (rect.right - rect.left) / 2;
                point.y = rect.top + (rect.bottom - rect.top) / 2;
            }
            else
            {
                point.x = GET_X_LPARAM(LParam);
                point.y = GET_Y_LPARAM(LParam);
            }
            PhpFbpContextMenu(WindowHandle, point);
        }
        return 0;
    case WM_KEYDOWN:
        if ((LParam & (1UL << 30)) || PhFbpMenuActive)
            return 0;
        if (WParam == VK_ESCAPE)
        {
            if (PhFbpCaptured)
                PhpFbpEndDrag(TRUE);
            else
                PhHideFloatingBallInformation();
        }
        else if (!PhFbpCaptured && (WParam == VK_RETURN || WParam == VK_SPACE))
            PhpFbpShowInformation(NULL, PhIsFloatingBallInformationVisible());
        return 0;
    case WM_TIMER:
        if (WParam == FBP_TIMER_ANIMATION)
            PhpFbpAnimateFrame();
        else if (WParam == FBP_TIMER_EDGE)
        {
            if (PhFbpCaptured || PhFbpHover || PhFbpMenuActive || PhFbpEdge == FbpEdgeNone)
                KillTimer(WindowHandle, FBP_TIMER_EDGE);
            else if (!PhIsFloatingBallInformationVisible() && !PhpFbpPointerInDockArea())
            {
                POINT point;
                KillTimer(WindowHandle, FBP_TIMER_EDGE);
                PhFbpHidden = TRUE;
                PhpFbpDockTarget(TRUE, &point);
                PhpFbpMoveTo(point.x, point.y, TRUE);
            }
        }
        return 0;
    case WM_DPICHANGED:
        {
            RECT rect = *(PRECT)LParam;
            BOOLEAN hidden = PhFbpHidden;
            PhFbpMoving = FALSE;
            PhFbpDpi = HIWORD(WParam);
            PhpFbpReleaseRenderCache();
            // An undo already supplied the target monitor's original rectangle.
            if (!PhFbpRestoringDrag)
            {
                SetWindowPos(WindowHandle, NULL, rect.left, rect.top, rect.right - rect.left,
                    rect.bottom - rect.top, SWP_NOZORDER | SWP_NOACTIVATE);
                if (!PhFbpCaptured)
                    PhpFbpConstrain(TRUE, hidden);
                else if (!GetWindowRect(WindowHandle, &PhFbpDownRect) || !GetCursorPos(&PhFbpDownPoint))
                    PhpFbpEndDrag(TRUE);
            }
            if (PhFbpTooltip)
                SendMessage(PhFbpTooltip, TTM_SETMAXTIPWIDTH, 0, PhScaleToDisplay(320, PhFbpDpi));
            PhpFbpInvalidate(WindowHandle);
        }
        return 0;
    case WM_DISPLAYCHANGE:
        if (PhFbpCaptured) PhpFbpEndDrag(TRUE);
        if (PhFbpWindow != WindowHandle)
            return 0;
        PhpFbpReleaseRenderCache();
        PhFbpMoving = FALSE;
        PhpFbpConstrain(TRUE, PhFbpHidden);
        PhSaveFloatingBallSettings();
        PhpFbpInvalidate(WindowHandle);
        return 0;
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
    case WM_SYSCOLORCHANGE:
        PhpFbpReleaseRenderCache();
        PhpFbpAccessibility();
        if (Message == WM_SETTINGCHANGE && !PhFbpCaptured)
            PhpFbpConstrain(TRUE, PhFbpHidden);
        if (!PhFbpAnimate)
        {
            PhFbpAnimatingValues = PhFbpAnimatingHover = FALSE;
            PhFbpCpuDraw = PhFbpCpuTo;
            PhFbpMemoryDraw = PhFbpMemoryTo;
            PhFbpHoverDraw = PhFbpHoverTo;
            if (PhFbpMoving) PhpFbpMoveTo(PhFbpMoveTo.x, PhFbpMoveTo.y, FALSE);
            KillTimer(WindowHandle, FBP_TIMER_ANIMATION);
        }
        PhpFbpInvalidate(WindowHandle);
        return 0;
    case FBP_UPDATE:
        {
            PH_FBP_SAMPLE sample, previous = PhFbpDisplaySample;
            BOOLEAN textChanged, ringChanged;
            InterlockedExchange(&PhFbpUpdatePosted, FALSE);
            if (!SystemInformer_GetUpdateAutomatically())
            {
                PhFbpAnimatingValues = FALSE;
                return 0;
            }
            PhAcquireQueuedLockShared(&PhFbpSampleLock);
            PhFbpDisplaySample = PhFbpSample;
            PhReleaseQueuedLockShared(&PhFbpSampleLock);
            PhpFbpReadSample(&sample);
            textChanged = previous.Ready != sample.Ready ||
                PhpFbpDisplayedMetric(&previous, PhFbpConfig.Primary) != PhpFbpDisplayedMetric(&sample, PhFbpConfig.Primary) ||
                PhpFbpDisplayedMetric(&previous, PhFbpConfig.Secondary) != PhpFbpDisplayedMetric(&sample, PhFbpConfig.Secondary);
            ringChanged = previous.Ready != sample.Ready || (PhFbpConfig.Ring ?
                previous.Memory != sample.Memory : previous.Cpu != sample.Cpu);
            // 暂停中断了动画时，恢复采样后仍需抵达当前目标值
            if (!PhFbpAnimatingValues && (PhFbpConfig.Ring ?
                PhFbpMemoryDraw != sample.Memory : PhFbpCpuDraw != sample.Cpu))
                ringChanged = TRUE;
            if (ringChanged)
                PhpFbpUpdateValues(&sample, PhFbpAnimate);
            if (textChanged)
                PhpFbpUpdateText();
            // An animated ring still shows its old value until the first
            // timer tick that advances it. Text and instant updates draw now.
            if (textChanged || (ringChanged && !PhFbpAnimatingValues))
                PhpFbpInvalidate(WindowHandle);
        }
        return 0;
    case WM_CLOSE: PhSetFloatingBallEnabled(FALSE); return 0;
    case WM_DESTROY:
        PhFbpCaptured = PhFbpDragged = FALSE;
        if (GetCapture() == WindowHandle)
            ReleaseCapture();
        PhpFbpStopUpdates();
        PhHideFloatingBallInformation();
        KillTimer(WindowHandle, FBP_TIMER_ANIMATION);
        KillTimer(WindowHandle, FBP_TIMER_EDGE);
        if (PhFbpTooltip && IsWindow(PhFbpTooltip)) DestroyWindow(PhFbpTooltip);
        PhFbpTooltip = NULL;
        PhpFbpReleaseRenderCache();
        PhFbpRegionValid = FALSE;
        PhFbpHover = PhFbpMoving = PhFbpMenuActive = FALSE;
        PhFbpAnimatingValues = PhFbpAnimatingHover = FALSE;
        PhFbpWindow = NULL;
        return 0;
    }
    return DefWindowProc(WindowHandle, Message, WParam, LParam);
}

BOOLEAN PhIsFloatingBallEnabled(VOID)
{
    return PhFbpWindow != NULL;
}

VOID PhPreviewFloatingBallSize(_In_ ULONG Size)
{
    Size = min(max(Size, PH_FLOATING_BALL_MIN_SIZE), PH_FLOATING_BALL_MAX_SIZE);
    if (!PhFbpWindow || PhFbpConfig.Size == Size)
        return;

    // Only resize the live window while the options slider is moving. The
    // options page commits the chosen size on close with the other settings.
    PhFbpConfig.Size = Size;
    PhpFbpConstrain(PhFbpConfig.Snap, PhFbpHidden);
    PhpFbpInvalidate(PhFbpWindow);
}

VOID PhApplyFloatingBallSettings(VOID)
{
    PH_FBP_SAMPLE sample;

    PhpFbpReadConfig();
    if (!PhGetIntegerSetting(SETTING_FLOATING_BALL_ENABLED))
    {
        PhSetFloatingBallEnabled(FALSE);
        return;
    }
    if (!PhFbpWindow)
    {
        PhSetFloatingBallEnabled(TRUE);
        return;
    }
    KillTimer(PhFbpWindow, FBP_TIMER_ANIMATION);
    PhFbpMoving = PhFbpAnimatingValues = PhFbpAnimatingHover = FALSE;
    PhpFbpReadSample(&sample);
    PhpFbpUpdateValues(&sample, FALSE);
    PhFbpHoverDraw = PhFbpHoverTo;
    PhpFbpAccessibility();
    PhpFbpConstrain(PhFbpConfig.Snap, PhFbpHidden);
    if (PhIsFloatingBallInformationVisible())
        PhMoveFloatingBallInformation(PhFbpWindow);
    PhpFbpUpdateText();
    PhSaveFloatingBallSettings();
    PhpFbpInvalidate(PhFbpWindow);
}

VOID PhSetFloatingBallEnabled(_In_ BOOLEAN Enabled)
{
    static ATOM windowClass;
    RECT rect, work;
    LONG size;
    BOOLEAN saved;
    ULONG edge, error;

    if (!Enabled)
    {
        PhSetIntegerSetting(SETTING_FLOATING_BALL_ENABLED, FALSE);
        PhUninitializeFloatingBall();
        return;
    }
    if (PhFbpWindow || PhMainWndExiting)
        return;
    PhpFbpReadConfig();
    if (!windowClass)
    {
        WNDCLASSEX windowInfo = { sizeof(WNDCLASSEX) };
        windowInfo.lpfnWndProc = PhpFbpWndProc;
        windowInfo.hInstance = PhInstanceHandle;
        windowInfo.hCursor = LoadCursor(NULL, IDC_HAND);
        windowInfo.lpszClassName = L"SystemInformerFloatingMonitor";
        windowClass = RegisterClassEx(&windowInfo);
        if (!windowClass) goto Failed;
    }
    PhFbpDockMonitor = MonitorFromWindow(PhMainWndHandle, MONITOR_DEFAULTTONEAREST);
    PhpFbpWorkArea(PhFbpDockMonitor, &work);
    PhFbpDpi = PhGetMonitorDpi(NULL, &work);
    size = PhpFbpSize(&work);
    rect.left = work.right - size - PhScaleToDisplay(20, PhFbpDpi);
    rect.top = work.bottom - size - PhScaleToDisplay(20, PhFbpDpi);
    saved = !!PhGetIntegerSetting(SETTING_FLOATING_BALL_POSITION_VALID);
    if (saved)
    {
        PH_INTEGER_PAIR position = PhGetIntegerPairSetting(SETTING_FLOATING_BALL_POSITION);
        POINT anchor = { position.X, position.Y };

        rect.left = position.X;
        rect.top = position.Y;
        PhFbpDockMonitor = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
    }
    rect.right = rect.left + size;
    rect.bottom = rect.top + size;
    PhpFbpWorkArea(PhFbpDockMonitor, &work);
    PhFbpDpi = PhGetMonitorDpi(NULL, &work);
    size = PhpFbpSize(&work);
    edge = PhGetIntegerSetting(SETTING_FLOATING_BALL_DOCK_EDGE);
    PhFbpEdge = saved && PhFbpConfig.Snap && edge <= FbpEdgeBottom ? (PH_FBP_EDGE)edge : FbpEdgeNone;
    PhFbpHidden = PhFbpEdge != FbpEdgeNone;
    PhFbpCpuDraw = PhFbpMemoryDraw = PhFbpCpuTo = PhFbpMemoryTo = PhFbpHoverDraw = PhFbpHoverTo = 0;
    PhFbpWindowText[0] = PhFbpTooltipText[0] = UNICODE_NULL;
    // Opening the monitor while paused still shows the last available sample
    PhpFbpCaptureProviderSample(NULL, &PhFbpDisplaySample);
    PhAcquireQueuedLockExclusive(&PhFbpSampleLock);
    PhFbpSample = PhFbpDisplaySample;
    PhReleaseQueuedLockExclusive(&PhFbpSampleLock);
    InterlockedExchange(&PhFbpUpdatePosted, FALSE);
    PhFbpWindow = CreateWindowEx(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED,
        MAKEINTATOM(windowClass), PhLocalizeString(L"Floating monitor"), WS_POPUP,
        rect.left, rect.top, size, size, NULL, NULL, PhInstanceHandle, NULL);
    if (!PhFbpWindow) goto Failed;
    PhpFbpAccessibility();
    PhpFbpConstrain(PhFbpEdge != FbpEdgeNone, PhFbpHidden);
    PhRegisterCallback(PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent),
        PhpFbpProviderUpdated, NULL, &PhFbpRegistration);
    PhFbpRegistered = TRUE;
    PhpFbpUpdateValues(&PhFbpDisplaySample, FALSE);
    PhpFbpUpdateText();
    // Seed the layered surface before showing it. Waiting for WM_PAINT alone
    // can leave a newly created per-pixel-alpha window permanently invisible.
    if (!PhpFbpRenderWindow(PhFbpWindow))
        goto Failed;
    PhSetIntegerSetting(SETTING_FLOATING_BALL_ENABLED, TRUE);
    ShowWindow(PhFbpWindow, SW_SHOWNOACTIVATE);
    return;
Failed:
    error = GetLastError();
    if (PhFbpWindow)
        DestroyWindow(PhFbpWindow);
    PhShowStatus(PhMainWndHandle, PhLocalizeString(L"Unable to create the floating monitor."), 0, error);
}

VOID PhInitializeFloatingBall(VOID)
{
    if (PhGetIntegerSetting(SETTING_FLOATING_BALL_ENABLED))
        PhSetFloatingBallEnabled(TRUE);
}

VOID PhUninitializeFloatingBall(VOID)
{
    PhpFbpStopUpdates();
    PhSaveFloatingBallSettings();
    if (PhFbpWindow)
        DestroyWindow(PhFbpWindow);
}
