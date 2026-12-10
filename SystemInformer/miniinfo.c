/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2015-2016
 *     dmex    2017-2026
 *
 */

#include <phapp.h>
#include <miniinfo.h>
#include <miniinfop.h>

#include <actions.h>
#include <mainwnd.h>
#include <notifico.h>
#include <phplug.h>
#include <procprv.h>
#include <proctree.h>
#include <sysinfo.h>
#include <sysinfop.h>

#include <emenu.h>
#include <graphscroll.h>
#include <settings.h>
#include <phsettings.h>
#include <dwmapi.h>

static HWND PhMipContainerWindow = NULL;
static POINT PhMipSourcePoint;
static LONG PhMipPinCounts[MaxMiniInfoPinType];
static LONG PhMipMaxPinCounts[] =
{
    1, // MiniInfoManualPinType
    1, // MiniInfoIconPinType
    1, // MiniInfoActivePinType
    1, // MiniInfoHoverPinType
    1, // MiniInfoChildControlPinType
    1, // MiniInfoFloatingBallPinType
};
C_ASSERT(sizeof(PhMipMaxPinCounts) / sizeof(LONG) == MaxMiniInfoPinType);
static LONG PhMipDelayedPinAdjustments[MaxMiniInfoPinType];
static PPH_MESSAGE_LOOP_FILTER_ENTRY PhMipMessageLoopFilterEntry;
static HWND PhMipLastTrackedWindow;
static HWND PhMipLastNcTrackedWindow;
static ULONG PhMipRefreshAutomatically;
static BOOLEAN PhMipPinned;

static HWND PhMipWindow = NULL;
static HWND PhMipLayoutWindow = NULL;
static PH_LAYOUT_MANAGER PhMipLayoutManager;
static RECT MinimumSize;
static PH_CALLBACK_REGISTRATION ProcessesUpdatedRegistration;
static CONST PH_STRINGREF DownArrowPrefix = PH_STRINGREF_INIT(L"\u25be ");
static LONG PhMipUpdatePosted;
static LONG PhMipUpdateInProgress;
static LONG PhMipUpdatePending;
static LONG PhMipManualUpdatePending;
static ULONG PhMipSectionTextStyle;

#define MIP_TIMER_FLOATING_BALL 0x100
#define MIP_FLOATING_BALL_FADE_MS 180
#define MIP_MSG_FLOATING_BALL_MOVE (WM_APP + 152)
#define MIP_ID_QUICK_SECTION_FIRST 0x7f00
#define MIP_FLOATING_BALL_MIN_WIDTH 320
#define MIP_FLOATING_BALL_MIN_HEIGHT 240
#define MIP_FLOATING_BALL_CONTENT_PADDING 12
#define MIP_FLOATING_BALL_CARD_INSET 1
#define MIP_FLOATING_BALL_ICON_SIZE 24
#define MIP_FLOATING_BALL_ICON_GAP 8

static const struct
{
    PCWSTR Name;
    PCWSTR Label;
} PhMipQuickSections[] =
{
    { L"Graphs", L"Overview" },
    { L"CPU", L"CPU" },
    { L"Physical memory", L"Memory" },
    { L"I/O", L"I/O" },
};

static HWND PhMipFloatingBallAnchor;
static BOOLEAN PhMipFloatingBallRefreshAutomatically = TRUE;
static ULONGLONG PhMipFloatingBallFadeStart;
static ULONG PhMipFloatingBallTargetOpacity;
static LONG PhMipFloatingBallSide = -1;
static BOOLEAN PhMipFloatingBallPositioning;
static BOOLEAN PhMipFloatingBallMovePosted;
static BOOLEAN PhMipFloatingBallSizeMove;
static ULONG PhMipFloatingBallResizeAxes; // 1 = width, 2 = height
static PH_SCALABLE_INTEGER_PAIR PhMipFloatingBallSizeMoveStart;
static HFONT PhMipFloatingBallFont;
static HFONT PhMipFloatingBallTitleFont;
static HFONT PhMipFloatingBallValueFont;
static LONG PhMipFloatingBallFontHeight;
static LONG PhMipFloatingBallValueFontHeight;
static LONG PhMipFloatingBallValueLineHeight;
static LONG PhMipFloatingBallTextBaselineOffset;
static LONG PhMipFloatingBallValueBaselineOffset;
static LONG PhMipFloatingBallFontDpi;
static SIZE PhMipFloatingBallOriginalSize;
static LONG PhMipFloatingBallOriginalDpi;

typedef struct _PH_MIP_FLOATING_COLORS
{
    COLORREF Background;
    COLORREF Card;
    COLORREF Text;
    COLORREF SecondaryText;
    COLORREF Border;
    COLORREF Accent;
    COLORREF Cpu;
    COLORREF Memory;
    COLORREF Io;
    BOOLEAN HighContrast;
} PH_MIP_FLOATING_COLORS, *PPH_MIP_FLOATING_COLORS;

static VOID PhpMipEndFloatingBallAttachment(VOID);
static VOID PhpMipPrepareFloatingBallAppearance(_In_ BOOLEAN Animate);
static BOOLEAN PhpMipIsFloatingBallFamilyWindow(_In_opt_ HWND WindowHandle);
static VOID PhpMipRefreshListAppearances(VOID);
static VOID PhpMipRefreshListAppearance(_In_ PPH_MINIINFO_LIST_SECTION ListSection);
static BOOLEAN PhpMipUpdateParametersFonts(_In_ LONG Dpi);
static VOID PhMipChangeSectionByName(_In_ PCWSTR SectionName);

static PPH_LIST SectionList;
static PH_MINIINFO_PARAMETERS CurrentParameters;
static LONG PhMipParametersFontDpi;
static PPH_MINIINFO_SECTION CurrentSection;

#define PH_MIP_GRAPHS_FILL_AVAILABLE_ROW_HEIGHT 1

static COLORREF PhpMipBlendColor(_In_ COLORREF Background, _In_ COLORREF Foreground, _In_ ULONG Alpha)
{
    return RGB(
        (GetRValue(Background) * (255 - Alpha) + GetRValue(Foreground) * Alpha) / 255,
        (GetGValue(Background) * (255 - Alpha) + GetGValue(Foreground) * Alpha) / 255,
        (GetBValue(Background) * (255 - Alpha) + GetBValue(Foreground) * Alpha) / 255
        );
}

static VOID PhpMipGetFloatingBallColors(_Out_ PPH_MIP_FLOATING_COLORS Colors)
{
    const PH_WINDOW_THEME_PALETTE *palette = PhGetWindowThemePalette();
    HIGHCONTRAST contrast = { sizeof(HIGHCONTRAST) };
    BOOLEAN dark;

    Colors->HighContrast = SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON);
    Colors->Background = Colors->HighContrast || !PhEnableThemeSupport ? GetSysColor(COLOR_WINDOW) : palette->BackgroundColor;
    Colors->Text = Colors->HighContrast || !PhEnableThemeSupport ? GetSysColor(COLOR_WINDOWTEXT) : palette->TextColor;
    Colors->Card = Colors->HighContrast ? Colors->Background :
        (PhEnableThemeSupport ? palette->Background2Color : PhpMipBlendColor(Colors->Background, Colors->Text, 8));
    Colors->SecondaryText = Colors->HighContrast ? GetSysColor(COLOR_WINDOWTEXT) :
        PhpMipBlendColor(Colors->Background, Colors->Text, 185);
    Colors->Border = Colors->HighContrast ? GetSysColor(COLOR_WINDOWTEXT) :
        (PhEnableThemeSupport ? palette->BorderColor : GetSysColor(COLOR_3DSHADOW));
    Colors->Accent = Colors->HighContrast ? GetSysColor(COLOR_WINDOWTEXT) :
        (PhEnableThemeSupport ? palette->FocusBorderColor : GetSysColor(COLOR_HIGHLIGHT));
    dark = GetRValue(Colors->Background) * 299 + GetGValue(Colors->Background) * 587 +
        GetBValue(Colors->Background) * 114 < 128000;
    Colors->Cpu = PhGetUiMetricColor(PhUiMetricCpu, dark, Colors->HighContrast);
    Colors->Memory = PhGetUiMetricColor(PhUiMetricMemory, dark, Colors->HighContrast);
    Colors->Io = PhGetUiMetricColor(PhUiMetricIo, dark, Colors->HighContrast);
}

static VOID PhpMipSetFlatButton(_In_ HWND Button)
{
    ULONG_PTR originalStyle;

    if (!Button)
        return;
    originalStyle = (ULONG_PTR)PhGetWindowContext(Button, (ULONG)'mibf');

    if (PhMipFloatingBallAnchor && !originalStyle)
    {
        // Preserve the button type/check state, and restore a pre-existing flat style on detach.
        PhSetWindowContext(Button, (ULONG)'mibf', UlongToPtr((PhGetWindowStyle(Button) & BS_FLAT) | 1));
        PhSetWindowStyle(Button, BS_FLAT, BS_FLAT);
        InvalidateRect(Button, NULL, FALSE);
    }
    else if (!PhMipFloatingBallAnchor && originalStyle)
    {
        PhRemoveWindowContext(Button, (ULONG)'mibf');
        PhSetWindowStyle(Button, BS_FLAT, (ULONG)originalStyle & BS_FLAT);
        InvalidateRect(Button, NULL, FALSE);
    }
}

static VOID PhpMipSetQuickSectionFont(_In_ HFONT Font)
{
    for (ULONG i = 0; i < RTL_NUMBER_OF(PhMipQuickSections); i++)
        SetWindowFont(GetDlgItem(PhMipWindow, MIP_ID_QUICK_SECTION_FIRST + i), Font, FALSE);
}

static VOID PhpMipUpdateFloatingBallFonts(_In_ LONG Dpi)
{
    LOGFONT logFont;
    HFONT font;
    HFONT titleFont;
    HFONT valueFont;
    HFONT oldFont;
    HFONT previousFont;
    HDC hdc;
    TEXTMETRIC metrics;
    TEXTMETRIC valueMetrics;

    if (!PhMipFloatingBallAnchor || !PhMipWindow || PhMipFloatingBallFontDpi == Dpi)
        return;
    if (!PhGetSystemParametersInfo(SPI_GETICONTITLELOGFONT, sizeof(logFont), &logFont, Dpi))
        return;
    font = CreateFontIndirect(&logFont);
    logFont.lfWeight = FW_SEMIBOLD;
    titleFont = CreateFontIndirect(&logFont);
    // Give live values their own hierarchy without changing navigation text.
    // Cache this font with the regular fonts so painting never creates fonts.
    logFont.lfHeight = MulDiv(logFont.lfHeight, 5, 4);
    valueFont = CreateFontIndirect(&logFont);
    hdc = PhGetDC(PhMipWindow);
    if (!font || !titleFont || !valueFont || !hdc)
    {
        if (font) DeleteFont(font);
        if (titleFont) DeleteFont(titleFont);
        if (valueFont) DeleteFont(valueFont);
        if (hdc) PhReleaseDC(PhMipWindow, hdc);
        return;
    }
    oldFont = SelectFont(hdc, font);
    if (!oldFont || oldFont == (HFONT)HGDI_ERROR || !GetTextMetrics(hdc, &metrics))
        goto FontMetricsFailed;
    previousFont = SelectFont(hdc, valueFont);
    if (!previousFont || previousFont == (HFONT)HGDI_ERROR || !GetTextMetrics(hdc, &valueMetrics))
        goto FontMetricsFailed;
    PhMipFloatingBallFontHeight = metrics.tmHeight;
    PhMipFloatingBallValueFontHeight = valueMetrics.tmHeight;
    PhMipFloatingBallValueLineHeight = max(metrics.tmAscent, valueMetrics.tmAscent) +
        max(metrics.tmDescent, valueMetrics.tmDescent);
    PhMipFloatingBallTextBaselineOffset = max(metrics.tmAscent, valueMetrics.tmAscent) - metrics.tmAscent;
    PhMipFloatingBallValueBaselineOffset = max(metrics.tmAscent, valueMetrics.tmAscent) - valueMetrics.tmAscent;
    SelectFont(hdc, oldFont);
    PhReleaseDC(PhMipWindow, hdc);

    SetWindowFont(GetDlgItem(PhMipWindow, IDC_SECTION), titleFont, FALSE);
    PhpMipSetQuickSectionFont(font);
    if (PhMipFloatingBallFont) DeleteFont(PhMipFloatingBallFont);
    if (PhMipFloatingBallTitleFont) DeleteFont(PhMipFloatingBallTitleFont);
    if (PhMipFloatingBallValueFont) DeleteFont(PhMipFloatingBallValueFont);
    PhMipFloatingBallFont = font;
    PhMipFloatingBallTitleFont = titleFont;
    PhMipFloatingBallValueFont = valueFont;
    PhMipFloatingBallFontDpi = Dpi;
    return;

FontMetricsFailed:
    {
        if (oldFont && oldFont != (HFONT)HGDI_ERROR)
            SelectFont(hdc, oldFont);
        PhReleaseDC(PhMipWindow, hdc);
        DeleteFont(font);
        DeleteFont(titleFont);
        DeleteFont(valueFont);
        return;
    }
}

static VOID PhpMipAlignFloatingBallTextRect(_Inout_ PRECT Rect, _In_ BOOLEAN Value)
{
    if (!PhMipFloatingBallFont || !PhMipFloatingBallValueFont)
        return;

    // Both fonts share a baseline inside the measured value-line box.
    Rect->top += Value ? PhMipFloatingBallValueBaselineOffset : PhMipFloatingBallTextBaselineOffset;
    Rect->bottom = max(Rect->top, min(Rect->bottom,
        Rect->top + (Value ? PhMipFloatingBallValueFontHeight : PhMipFloatingBallFontHeight)));
}

static PH_INTEGER_PAIR PhpMipGetFloatingBallWindowSize(_In_ const RECT *WorkArea)
{
    LONG dpi = PhGetWindowDpi(PhMipContainerWindow);
    PH_INTEGER_PAIR size = PhGetScalableIntegerPairSetting(SETTING_FLOATING_BALL_INFO_WINDOW_SIZE, TRUE, dpi).Pair;

    if (size.X <= 0) size.X = PhScaleToDisplay(380, dpi);
    if (size.Y <= 0) size.Y = PhScaleToDisplay(400, dpi);
    size.X = min(max(size.X, PhScaleToDisplay(MIP_FLOATING_BALL_MIN_WIDTH, dpi)),
        max(WorkArea->right - WorkArea->left, 1));
    size.Y = min(max(size.Y, PhScaleToDisplay(MIP_FLOATING_BALL_MIN_HEIGHT, dpi)),
        max(WorkArea->bottom - WorkArea->top, 1));
    return size;
}

static VOID PhpMipSizeFloatingBallWindow(VOID)
{
    RECT rect;
    MONITORINFO monitor = { sizeof(monitor) };
    LONG dpi;
    PH_INTEGER_PAIR size;

    if (PhMipFloatingBallOriginalDpi || !PhGetWindowRect(PhMipContainerWindow, &rect) ||
        !GetMonitorInfo(MonitorFromWindow(PhMipFloatingBallAnchor, MONITOR_DEFAULTTONEAREST), &monitor))
        return;

    dpi = PhGetWindowDpi(PhMipContainerWindow);
    PhMipFloatingBallOriginalSize.cx = rect.right - rect.left;
    PhMipFloatingBallOriginalSize.cy = rect.bottom - rect.top;
    PhMipFloatingBallOriginalDpi = dpi;
    size = PhpMipGetFloatingBallWindowSize(&monitor.rcWork);
    SetWindowPos(PhMipContainerWindow, NULL, 0, 0,
        size.X, size.Y,
        SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

static VOID MipSetActiveBorderColor(
    VOID
    )
{
    COLORREF borderColor;

    if (!PhMipContainerWindow)
        return;

    borderColor = PhGetWindowActiveBorderColor(TRUE);

    if (borderColor)
        PhSetWindowBorderColor(PhMipContainerWindow, borderColor);
}

static BOOLEAN PhMipGetRefreshAutomatically(
    VOID
    )
{
    // The floating monitor is live by default, independently of tray popup preferences.
    if (PhMipFloatingBallAnchor)
        return PhMipFloatingBallRefreshAutomatically;

    return !!(PhMipRefreshAutomatically & MIP_REFRESH_AUTOMATICALLY_FLAG(PhMipPinned));
}

static VOID PhMipRequestFreshFloatingBallSample(
    VOID
    )
{
    if (PhMipFloatingBallAnchor && SystemInformer_GetUpdateAutomatically())
        PhBoostProvider(&PhMwpProcessProviderRegistration, NULL);
}

static VOID PhMipRequestUpdate(
    _In_ BOOLEAN Automatic
    )
{
    HWND windowHandle;

    windowHandle = PhMipWindow;

    if (!windowHandle)
        return;

    // Manual layout/show requests may initialize views from frozen provider data
    if (!Automatic)
        InterlockedExchange(&PhMipManualUpdatePending, TRUE);

    if (InterlockedCompareExchange(&PhMipUpdateInProgress, FALSE, FALSE))
    {
        InterlockedExchange(&PhMipUpdatePending, TRUE);
        return;
    }

    if (InterlockedCompareExchange(&PhMipUpdatePosted, TRUE, FALSE) == FALSE)
        PostMessage(windowHandle, MIP_MSG_UPDATE, 0, 0);
}

VOID PhRefreshMiniInformationGrouping(VOID)
{
    PhMipRequestUpdate(FALSE);
}

static BOOLEAN PhMipDeferUpdateIfWindowThreadMismatch(
    _In_opt_ HWND WindowHandle
    )
{
    CLIENT_ID clientId;

    if (!WindowHandle)
        return FALSE;

    if (
        NT_SUCCESS(PhGetWindowClientId(WindowHandle, &clientId)) &&
        clientId.UniqueThread != NtCurrentThreadId()
        )
    {
        if (!InterlockedCompareExchange(&PhMipUpdateInProgress, FALSE, FALSE))
            PhMipRequestUpdate(FALSE);

        return TRUE;
    }

    return FALSE;
}

VOID PhPinMiniInformation(
    _In_ PH_MINIINFO_PIN_TYPE PinType,
    _In_ LONG PinCount,
    _In_opt_ ULONG PinDelayMs,
    _In_ ULONG Flags,
    _In_opt_ PCWSTR SectionName,
    _In_opt_ PPOINT SourcePoint
    )
{
    PH_MIP_ADJUST_PIN_RESULT adjustPinResult;

    if (PhMipFloatingBallAnchor && PinType != MiniInfoFloatingBallPinType && SourcePoint && PinCount > 0)
    {
        // A tray popup request takes over the shared container, including its pin lifetime.
        PhHideFloatingBallInformation();
    }

    if (PhMipFloatingBallAnchor && PinType == MiniInfoIconPinType)
    {
        // Delayed tray unpins from before attachment must not affect this popup.
        PhMipDelayedPinAdjustments[PinType] = 0;
        PhKillTimer(PhMipContainerWindow, (UINT_PTR)MIP_TIMER_PIN_FIRST + PinType);
        return;
    }

    if (PinDelayMs && PinCount < 0)
    {
        // A delayed unpin is serviced by the container window's timer. Without a
        // container window there is no popup to unpin and no timer to apply the
        // delta, so don't stash an adjustment that would otherwise linger and be
        // consumed at the wrong time by a later timer of this type. (dmex)
        if (PhMipContainerWindow)
        {
            PhMipDelayedPinAdjustments[PinType] = PinCount;
            PhSetTimer(PhMipContainerWindow, (UINT_PTR)MIP_TIMER_PIN_FIRST + PinType, PinDelayMs, NULL);
        }
        return;
    }
    else
    {
        PhMipDelayedPinAdjustments[PinType] = 0;

        if (PhMipContainerWindow)
        {
            PhKillTimer(PhMipContainerWindow, (UINT_PTR)MIP_TIMER_PIN_FIRST + PinType);
        }
    }

    adjustPinResult = PhMipAdjustPin(PinType, PinCount);

    if (adjustPinResult == ShowAdjustPinResult)
    {
        PH_RECTANGLE windowRectangle;
        ULONG opacity;

        if (SourcePoint)
            PhMipSourcePoint = *SourcePoint;

        if (!PhMipContainerWindow)
        {
            RTL_ATOM windowAtom;

            if ((windowAtom = PhMipContainerInitializeWindowClass()) == INVALID_ATOM)
            {
                if (PhMipFloatingBallAnchor)
                    PhpMipEndFloatingBallAttachment();
                return;
            }

            PhMipContainerWindow = PhCreateWindowEx(
                MAKEINTATOM(windowAtom),
                NULL,
                WS_BORDER | WS_THICKFRAME | WS_POPUP | WS_CLIPCHILDREN,
                WS_EX_TOOLWINDOW,
                0,
                0,
                400,
                400,
                NULL,
                NULL,
                NULL,
                NULL
                );
            if (!PhMipContainerWindow)
            {
                if (PhMipFloatingBallAnchor)
                    PhpMipEndFloatingBallAttachment();
                return;
            }

            PhMipWindow = PhCreateDialog(
                PhInstanceHandle,
                MAKEINTRESOURCE(IDD_MINIINFO),
                PhMipContainerWindow,
                PhMipMiniInfoDialogProc,
                NULL
                );
            if (!PhMipWindow)
            {
                DestroyWindow(PhMipContainerWindow);
                PhMipContainerWindow = NULL;
                return;
            }
            ShowWindow(PhMipWindow, SW_SHOW);
            PhUpdateWindow(PhMipWindow);

            if (PhGetIntegerSetting(SETTING_MINI_INFO_WINDOW_PINNED))
                PhMipSetPinned(TRUE, TRUE);

            PhMipRefreshAutomatically = PhGetIntegerSetting(SETTING_MINI_INFO_WINDOW_REFRESH_AUTOMATICALLY);

            opacity = PhGetIntegerSetting(SETTING_MINI_INFO_WINDOW_OPACITY);

            if (opacity != 0)
                PhSetWindowOpacity(PhMipContainerWindow, opacity);

            MinimumSize.left = 0;
            MinimumSize.top = 0;
            MinimumSize.right = 210;
            MinimumSize.bottom = 60;
            MapDialogRect(PhMipWindow, &MinimumSize);
        }

        if ((Flags & PH_MINIINFO_LOAD_POSITION) && PhValidWindowPlacementFromSetting(SETTING_MINI_INFO_WINDOW_POSITION))
        {
            PhLoadWindowPlacementFromSetting(SETTING_MINI_INFO_WINDOW_POSITION, SETTING_MINI_INFO_WINDOW_SIZE, PhMipContainerWindow);
            SetWindowPos(PhMipContainerWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
        }
        else
        {
            PhMipCalculateWindowRectangle(&PhMipSourcePoint, Flags, &windowRectangle);
            SetWindowPos(
                PhMipContainerWindow,
                HWND_TOPMOST,
                windowRectangle.Left,
                windowRectangle.Top,
                windowRectangle.Width,
                windowRectangle.Height,
                SWP_NOACTIVATE
                );
        }

        PhInitializeWindowTheme(PhMipContainerWindow, PhEnableThemeSupport);
        MipSetActiveBorderColor();

        // Refresh the class brush before showing; the brush captured at registration
        // is deleted on palette changes made while the container is hidden. (dmex)
        PhUpdateWindowClassBackground(PhMipContainerWindow);

        if (PhMipFloatingBallAnchor)
        {
            PhpMipSizeFloatingBallWindow();
            PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
            PhpMipPrepareFloatingBallAppearance(TRUE);
            PhSetTimer(PhMipContainerWindow, MIP_TIMER_FLOATING_BALL, PhMipFloatingBallFadeStart ? 30 : 100, NULL);
        }

        ShowWindow(PhMipContainerWindow, (Flags & PH_MINIINFO_ACTIVATE_WINDOW) ? SW_SHOW : SW_SHOWNOACTIVATE);
        PhUpdateWindow(PhMipContainerWindow);
    }
    else if (adjustPinResult == HideAdjustPinResult)
    {
        if (PhMipContainerWindow)
            ShowWindow(PhMipContainerWindow, SW_HIDE);
    }
    else
    {
        if (
            SourcePoint &&
            (Flags & PH_MINIINFO_POSITION_ABOVE_SOURCE) &&
            PhMipContainerWindow &&
            IsWindowVisible(PhMipContainerWindow)
            )
        {
            PH_RECTANGLE windowRectangle;

            PhMipSourcePoint = *SourcePoint;
            PhMipCalculateWindowRectangle(&PhMipSourcePoint, Flags, &windowRectangle);
            SetWindowPos(
                PhMipContainerWindow,
                HWND_TOPMOST,
                windowRectangle.Left,
                windowRectangle.Top,
                windowRectangle.Width,
                windowRectangle.Height,
                SWP_NOACTIVATE
                );
        }

        if ((Flags & PH_MINIINFO_ACTIVATE_WINDOW) && PhMipContainerWindow && IsWindowVisible(PhMipContainerWindow))
            SetActiveWindow(PhMipContainerWindow);
    }

    if ((Flags & PH_MINIINFO_ACTIVATE_WINDOW) && PhMipContainerWindow)
        SetForegroundWindow(PhMipContainerWindow);

    if (SectionName && (!PhMipPinned || !(Flags & PH_MINIINFO_DONT_CHANGE_SECTION_IF_PINNED)))
    {
        PH_STRINGREF sectionName;
        PPH_MINIINFO_SECTION section;

        PhInitializeStringRefLongHint(&sectionName, SectionName);

        if (section = PhMipFindSection(&sectionName))
            PhMipChangeSection(section);
    }
}

BOOLEAN PhIsUnpinnedMiniInformationVisible(VOID)
{
    return PhMipContainerWindow && IsWindowVisible(PhMipContainerWindow) && !PhMipPinned;
}

static BOOLEAN PhpMipIsFloatingBallFamilyWindow(_In_opt_ HWND WindowHandle)
{
    if (!WindowHandle)
        return FALSE;

    // Owned dialogs and menus remain part of the interaction, even though they
    // are not child windows of the mini-info container.
    while (WindowHandle)
    {
        if (WindowHandle == PhMipContainerWindow || WindowHandle == PhMipFloatingBallAnchor ||
            IsChild(PhMipContainerWindow, WindowHandle))
        {
            return TRUE;
        }

        WindowHandle = GetWindow(WindowHandle, GW_OWNER);
    }

    return FALSE;
}

static VOID PhpMipPrepareFloatingBallAppearance(_In_ BOOLEAN Animate)
{
    HIGHCONTRAST contrast = { sizeof(HIGHCONTRAST) };
    BOOL animations = FALSE;
    BOOLEAN highContrast;
    ULONG corners;

    highContrast = SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON);
    PhMipFloatingBallTargetOpacity = highContrast ? 0 : min(PhGetIntegerSetting(SETTING_MINI_INFO_WINDOW_OPACITY), 90);
    PhMipFloatingBallFadeStart = 0;

    if (WindowsVersion >= WINDOWS_11)
    {
        corners = highContrast ? DWMWCP_DONOTROUND : DWMWCP_ROUND;
        PhSetWindowThemeAttribute(PhMipContainerWindow, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    }
    MipSetActiveBorderColor();
    PhpMipUpdateFloatingBallFonts(PhGetWindowDpi(PhMipContainerWindow));
    PhMipLayout();
    PhpMipRefreshListAppearances();
    RedrawWindow(PhMipWindow, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);

    if (Animate && !highContrast && PhGetIntegerSetting(SETTING_FLOATING_BALL_ANIMATION) &&
        SystemParametersInfo(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0) && animations)
    {
        BYTE alpha = (BYTE)(255 * (100 - PhMipFloatingBallTargetOpacity) / 300);

        PhSetWindowExStyle(PhMipContainerWindow, WS_EX_LAYERED, WS_EX_LAYERED);
        SetLayeredWindowAttributes(PhMipContainerWindow, 0, alpha, LWA_ALPHA);
        PhMipFloatingBallFadeStart = GetTickCount64();
    }
    else
    {
        PhSetWindowOpacity(PhMipContainerWindow, PhMipFloatingBallTargetOpacity);
        if (IsWindowVisible(PhMipContainerWindow))
            PhSetTimer(PhMipContainerWindow, MIP_TIMER_FLOATING_BALL, 100, NULL);
    }
}

static VOID PhpMipEndFloatingBallAttachment(VOID)
{
    ULONG corners = DWMWCP_DEFAULT;

    PhMipFloatingBallAnchor = NULL;
    PhMipFloatingBallSide = -1;
    PhMipFloatingBallFadeStart = 0;
    PhMipFloatingBallMovePosted = FALSE;
    PhMipFloatingBallSizeMove = FALSE;
    PhMipFloatingBallResizeAxes = 0;
    PhMipPinCounts[MiniInfoFloatingBallPinType] = 0;
    PhMipDelayedPinAdjustments[MiniInfoFloatingBallPinType] = 0;

    if (PhMipContainerWindow)
    {
        PhKillTimer(PhMipContainerWindow, MIP_TIMER_FLOATING_BALL);
        PhKillTimer(PhMipContainerWindow, (UINT_PTR)MIP_TIMER_PIN_FIRST + MiniInfoFloatingBallPinType);
        PhSetWindowOpacity(PhMipContainerWindow, PhGetIntegerSetting(SETTING_MINI_INFO_WINDOW_OPACITY));

        if (WindowsVersion >= WINDOWS_11)
            PhSetWindowThemeAttribute(PhMipContainerWindow, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));

        PhLayoutManagerUpdate(&PhMipLayoutManager, PhGetWindowDpi(PhMipContainerWindow));
        PhpMipUpdateParametersFonts(PhGetWindowDpi(PhMipContainerWindow));
        if (PhMipWindow && IsWindow(PhMipWindow))
            SetWindowFont(GetDlgItem(PhMipWindow, IDC_SECTION), CurrentParameters.MediumFont, FALSE);
        PhpMipSetQuickSectionFont(CurrentParameters.Font);
        if (PhMipFloatingBallFont) DeleteFont(PhMipFloatingBallFont);
        if (PhMipFloatingBallTitleFont) DeleteFont(PhMipFloatingBallTitleFont);
        if (PhMipFloatingBallValueFont) DeleteFont(PhMipFloatingBallValueFont);
        PhMipFloatingBallFont = NULL;
        PhMipFloatingBallTitleFont = NULL;
        PhMipFloatingBallValueFont = NULL;
        PhMipFloatingBallFontDpi = 0;
        PhMipFloatingBallFontHeight = 0;
        PhMipFloatingBallValueFontHeight = 0;
        PhMipFloatingBallValueLineHeight = 0;
        PhMipFloatingBallTextBaselineOffset = 0;
        PhMipFloatingBallValueBaselineOffset = 0;

        if (PhMipFloatingBallOriginalDpi)
        {
            LONG dpi = PhGetWindowDpi(PhMipContainerWindow);
            LONG originalDpi = PhMipFloatingBallOriginalDpi;

            PhMipFloatingBallOriginalDpi = 0;
            SetWindowPos(PhMipContainerWindow, NULL, 0, 0,
                PhMultiplyDivideSigned(PhMipFloatingBallOriginalSize.cx, dpi, originalDpi),
                PhMultiplyDivideSigned(PhMipFloatingBallOriginalSize.cy, dpi, originalDpi),
                SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        }
        PhMipLayout();
        PhpMipRefreshListAppearances();
        RedrawWindow(PhMipWindow, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }
}

BOOLEAN PhIsFloatingBallInformationVisible(VOID)
{
    return PhMipFloatingBallAnchor && PhMipContainerWindow && IsWindowVisible(PhMipContainerWindow);
}

static VOID PhpMipCalculateFloatingBallRectangle(
    _In_ const RECT *AnchorRectangle,
    _In_ const RECT *WorkArea,
    _In_ LONG Width,
    _In_ LONG Height,
    _In_ LONG Gap,
    _Inout_ PLONG Side,
    _Out_ PRECT Rectangle
    )
{
    RECT candidate = *AnchorRectangle;
    LONG side, order[5];
    ULONG i;

    Width = min(max(Width, 1), max(WorkArea->right - WorkArea->left, 1));
    Height = min(max(Height, 1), max(WorkArea->bottom - WorkArea->top, 1));

    // Keep the chosen side while it fits, avoiding side-to-side jitter near the
    // monitor midpoint. Other candidates are tried only when space runs out.
    order[0] = *Side;
    order[1] = AnchorRectangle->left + AnchorRectangle->right < WorkArea->left + WorkArea->right ? 0 : 1;
    order[2] = 1 - order[1];
    order[3] = 2;
    order[4] = 3;

    for (i = 0; i < RTL_NUMBER_OF(order); i++)
    {
        side = order[i];
        if (side < 0)
            continue;

        candidate.left = AnchorRectangle->left + (AnchorRectangle->right - AnchorRectangle->left - Width) / 2;
        candidate.top = AnchorRectangle->top + (AnchorRectangle->bottom - AnchorRectangle->top - Height) / 2;
        if (side <= 1)
        {
            candidate.left = side == 0 ? AnchorRectangle->right + Gap : AnchorRectangle->left - Gap - Width;
            candidate.top = max(WorkArea->top, min(candidate.top, WorkArea->bottom - Height));
        }
        else
        {
            candidate.top = side == 2 ? AnchorRectangle->top - Gap - Height : AnchorRectangle->bottom + Gap;
            candidate.left = max(WorkArea->left, min(candidate.left, WorkArea->right - Width));
        }

        if (candidate.left >= WorkArea->left && candidate.top >= WorkArea->top &&
            candidate.left + Width <= WorkArea->right && candidate.top + Height <= WorkArea->bottom)
        {
            *Side = side;
            break;
        }
    }

    // A very small work area may not have a non-overlapping side at all.
    candidate.left = max(WorkArea->left, min(candidate.left, WorkArea->right - Width));
    candidate.top = max(WorkArea->top, min(candidate.top, WorkArea->bottom - Height));
    candidate.right = candidate.left + Width;
    candidate.bottom = candidate.top + Height;
    *Rectangle = candidate;
}

static VOID PhpMipPostFloatingBallMove(VOID)
{
    if (PhMipFloatingBallAnchor && !PhMipFloatingBallMovePosted)
        PhMipFloatingBallMovePosted = !!PostMessage(PhMipContainerWindow, MIP_MSG_FLOATING_BALL_MOVE, 0, 0);
}

VOID PhMoveFloatingBallInformation(_In_ HWND AnchorWindow)
{
    RECT anchorRect, windowRect, candidate;
    MONITORINFO monitor = { sizeof(MONITORINFO) };
    LONG width, height;
    PH_INTEGER_PAIR preferredSize;
    UINT flags = SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER;

    if (!AnchorWindow || PhMipFloatingBallAnchor != AnchorWindow || !PhMipContainerWindow)
        return;
    // Do not apply the stored size or follow the anchor while the user drags a border.
    if (PhMipFloatingBallSizeMove)
        return;
    if (PhMipFloatingBallPositioning)
    {
        PhpMipPostFloatingBallMove();
        return;
    }
    if (!PhGetWindowRect(AnchorWindow, &anchorRect) || !PhGetWindowRect(PhMipContainerWindow, &windowRect) ||
        !GetMonitorInfo(MonitorFromWindow(AnchorWindow, MONITOR_DEFAULTTONEAREST), &monitor))
    {
        return;
    }

    // Work-area/DPI constraints only affect placement, never the stored preference.
    // Reading the preference again restores it after moving back to a larger monitor.
    preferredSize = PhpMipGetFloatingBallWindowSize(&monitor.rcWork);
    PhpMipCalculateFloatingBallRectangle(&anchorRect, &monitor.rcWork,
        preferredSize.X, preferredSize.Y,
        max(PhScaleToDisplay(12, PhGetWindowDpi(AnchorWindow)), 1), &PhMipFloatingBallSide, &candidate);
    width = candidate.right - candidate.left;
    height = candidate.bottom - candidate.top;
    if (width == windowRect.right - windowRect.left && height == windowRect.bottom - windowRect.top)
        flags |= SWP_NOSIZE;
    if (candidate.left == windowRect.left && candidate.top == windowRect.top)
        flags |= SWP_NOMOVE;
    if ((flags & (SWP_NOSIZE | SWP_NOMOVE)) != (SWP_NOSIZE | SWP_NOMOVE))
    {
        PhMipFloatingBallPositioning = TRUE;
        SetWindowPos(PhMipContainerWindow, NULL, candidate.left, candidate.top, width, height, flags);
        PhMipFloatingBallPositioning = FALSE;
    }
}

VOID PhHideFloatingBallInformation(VOID)
{
    if (!PhMipFloatingBallAnchor)
        return;

    if (PhMipContainerWindow && IsWindowVisible(PhMipContainerWindow))
        ShowWindow(PhMipContainerWindow, SW_HIDE);
    else
        PhpMipEndFloatingBallAttachment();
}

VOID PhShowFloatingBallInformation(_In_ HWND AnchorWindow, _In_opt_ PCWSTR SectionName, _In_ BOOLEAN Hide)
{
    RECT rect;
    POINT source;

    if (Hide)
    {
        PhHideFloatingBallInformation();
        return;
    }
    if (!IsWindow(AnchorWindow) || !PhGetWindowRect(AnchorWindow, &rect))
        return;

    if (PhMipPinned)
    {
        // An intentionally pinned tray panel remains independent of the ball.
        PhPinMiniInformation(MiniInfoActivePinType, 1, 0,
            PH_MINIINFO_ACTIVATE_WINDOW | PH_MINIINFO_DONT_CHANGE_SECTION_IF_PINNED, NULL, NULL);
        return;
    }

    if (PhMipContainerWindow && IsWindowVisible(PhMipContainerWindow) && !PhMipFloatingBallAnchor)
        ShowWindow(PhMipContainerWindow, SW_HIDE);

    if (!PhMipFloatingBallAnchor)
        PhMipFloatingBallRefreshAutomatically = TRUE;
    PhMipFloatingBallAnchor = AnchorWindow;
    source.x = rect.left + (rect.right - rect.left) / 2;
    source.y = rect.top;
    PhPinMiniInformation(MiniInfoFloatingBallPinType, 1, 0,
        PH_MINIINFO_ACTIVATE_WINDOW, NULL, &source);

    if (PhMipFloatingBallAnchor == AnchorWindow && SectionList)
    {
        PPH_STRING savedSection = NULL;
        PH_STRINGREF sectionName;
        PPH_MINIINFO_SECTION section;

        // The first show creates the built-in and plugin sections. Resolve the
        // saved name afterwards; an explicit context-menu choice takes priority.
        if (!SectionName)
        {
            savedSection = PhGetStringSetting(SETTING_FLOATING_BALL_INFO_WINDOW_SECTION);
            SectionName = savedSection->Buffer;
        }

        PhInitializeStringRefLongHint(&sectionName, SectionName);
        section = PhMipFindSection(&sectionName);

        if (!section)
        {
            // Missing settings or a removed plugin fall back to the configured
            // initial section, never to the shared tray panel's current section.
            switch (PhGetIntegerSetting(SETTING_FLOATING_BALL_CLICK_SECTION))
            {
            case 1: SectionName = L"Physical memory"; break;
            case 2: SectionName = L"I/O"; break;
            default: SectionName = L"CPU"; break;
            }

            PhInitializeStringRefLongHint(&sectionName, SectionName);
            section = PhMipFindSection(&sectionName);
        }

        if (section)
            PhMipChangeSection(section);

        PhClearReference(&savedSection);
    }

    PhMoveFloatingBallInformation(AnchorWindow);
}

LRESULT CALLBACK PhMipContainerWndProc(
    _In_ HWND hWnd,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
    switch (uMsg)
    {
    case WM_SHOWWINDOW:
        {
            PhMipContainerOnShowWindow(!!wParam, (ULONG)lParam);
        }
        break;
    case WM_ACTIVATE:
        {
            PhMipContainerOnActivate(GET_WM_COMMAND_ID(wParam, lParam), !!HIWORD(wParam));
        }
        break;
    case WM_MOUSEACTIVATE:
        return MA_ACTIVATE;
    case WM_NCACTIVATE:
        {
            LRESULT result;

            result = DefWindowProc(hWnd, uMsg, wParam, lParam);
            MipSetActiveBorderColor();

            return result;
        }
    case WM_SIZE:
        {
            PhMipContainerOnSize();
        }
        break;
    case WM_DPICHANGED:
        {
            RECT rect = *(PRECT)lParam;

            PhLayoutManagerUpdate(&PhMipLayoutManager, LOWORD(wParam));
            if (PhMipFloatingBallAnchor)
                PhpMipUpdateFloatingBallFonts(LOWORD(wParam));
            else if (SectionList)
                PhpMipUpdateParametersFonts(LOWORD(wParam));
            SetWindowPos(hWnd, NULL, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
                SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER);
            PhpMipRefreshListAppearances();
            // A cross-monitor SetWindowPos can deliver this message synchronously.
            // Reposition only after Windows has committed the new DPI and size.
            if (PhMipFloatingBallAnchor)
                PhpMipPostFloatingBallMove();
        }
        break;
    case WM_DISPLAYCHANGE:
        if (PhMipFloatingBallAnchor)
            PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
        break;
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
    case WM_SYSCOLORCHANGE:
        if (uMsg == WM_SETTINGCHANGE)
            PhMipParametersFontDpi = 0;
        if (PhMipFloatingBallAnchor)
        {
            if (uMsg == WM_SETTINGCHANGE)
                PhMipFloatingBallFontDpi = 0;
            PhpMipPrepareFloatingBallAppearance(FALSE);
            PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
        }
        else if (uMsg == WM_SETTINGCHANGE && SectionList)
        {
            PhpMipUpdateParametersFonts(PhGetWindowDpi(hWnd));
            PhMipLayout();
            PhpMipRefreshListAppearances();
        }
        break;
    case WM_ENTERSIZEMOVE:
        {
            RECT rect;

            PhMipFloatingBallSizeMove = PhMipFloatingBallAnchor && PhGetWindowRect(hWnd, &rect);
            PhMipFloatingBallResizeAxes = 0;
            if (PhMipFloatingBallSizeMove)
            {
                PhMipFloatingBallSizeMoveStart.X = rect.right - rect.left;
                PhMipFloatingBallSizeMoveStart.Y = rect.bottom - rect.top;
                PhMipFloatingBallSizeMoveStart.Scale = PhGetWindowDpi(hWnd);
            }
        }
        break;
    case WM_SIZING:
        {
            PhMipContainerOnSizing((ULONG)wParam, (PRECT)lParam);
            if (PhMipFloatingBallSizeMove && PhMipFloatingBallAnchor && !PhMipFloatingBallPositioning)
            {
                if (wParam != WMSZ_TOP && wParam != WMSZ_BOTTOM)
                    PhMipFloatingBallResizeAxes |= 1;
                if (wParam != WMSZ_LEFT && wParam != WMSZ_RIGHT)
                    PhMipFloatingBallResizeAxes |= 2;
            }
        }
        break;
    case WM_EXITSIZEMOVE:
        {
            PhMipContainerOnExitSizeMove();
        }
        break;
    case WM_CLOSE:
        {
            // Hide, don't close.
            ShowWindow(hWnd, SW_HIDE);
        }
        return TRUE;
    case WM_ERASEBKGND:
        {
            if (PhMipContainerOnEraseBkgnd((HDC)wParam))
                return TRUE;
        }
        break;
    case WM_TIMER:
        {
            PhMipContainerOnTimer((ULONG)wParam);
        }
        break;
    case WM_DESTROY:
        if (PhMipFloatingBallAnchor)
            PhpMipEndFloatingBallAttachment();
        break;
    case MIP_MSG_FLOATING_BALL_MOVE:
        PhMipFloatingBallMovePosted = FALSE;
        PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
        break;
    }

    return DefWindowProc(hWnd, uMsg, wParam, lParam);
}

INT_PTR CALLBACK PhMipMiniInfoDialogProc(
    _In_ HWND hwndDlg,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        {
            PhMipWindow = hwndDlg;
            PhMipLayoutWindow = GetDlgItem(hwndDlg, IDC_LAYOUT);
            PhMipOnInitDialog();
        }
        break;
    case WM_SHOWWINDOW:
        {
            PhMipOnShowWindow(!!wParam, (ULONG)lParam);
        }
        break;
    case WM_COMMAND:
        {
            PhMipOnCommand(GET_WM_COMMAND_ID(wParam, lParam), HIWORD(wParam));
        }
        break;
    case WM_NOTIFY:
        {
            LRESULT result;

            if (PhMipOnNotify((NMHDR *)lParam, &result))
            {
                SetWindowLongPtr(hwndDlg, DWLP_MSGRESULT, result);
                return TRUE;
            }
        }
        break;
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
        {
            HBRUSH brush;

            if (PhMipOnCtlColorXxx(uMsg, (HWND)lParam, (HDC)wParam, &brush))
                return (INT_PTR)brush;
        }
        break;
    case WM_DRAWITEM:
        {
            if (PhMipOnDrawItem(wParam, (DRAWITEMSTRUCT *)lParam))
                return TRUE;
        }
        break;
    }

    if (uMsg >= MIP_MSG_FIRST && uMsg <= MIP_MSG_LAST)
    {
        PhMipOnUserMessage(uMsg, wParam, lParam);
    }

    return FALSE;
}

RTL_ATOM PhMipContainerInitializeWindowClass(
    VOID
    )
{
    WNDCLASSEX wcex;
    PPH_STRING name;

    memset(&wcex, 0, sizeof(WNDCLASSEX));
    wcex.cbSize = sizeof(WNDCLASSEX);
    wcex.style = CS_DBLCLKS | CS_GLOBALCLASS;
    wcex.lpfnWndProc = PhMipContainerWndProc;
    wcex.cbClsExtra = 0;
    wcex.cbWndExtra = sizeof(PVOID);
    wcex.hInstance = NtCurrentImageBase();
    wcex.hCursor = PhLoadCursor(NULL, IDC_ARROW);
    wcex.hbrBackground = PhGetThemeWindowBackgroundBrush();
    name = PhaGetStringSetting(SETTING_MINI_INFO_CONTAINER_CLASS_NAME);
    wcex.lpszClassName = PhGetStringOrDefault(name, SETTING_MINI_INFO_CONTAINER_CLASS_NAME);

    return RegisterClassEx(&wcex);
}

VOID PhMipContainerOnShowWindow(
    _In_ BOOLEAN Showing,
    _In_ ULONG State
    )
{
    ULONG i;
    PPH_MINIINFO_SECTION section;
    BOOLEAN attached = PhMipFloatingBallAnchor != NULL;

    if (Showing)
    {
        PhMipRequestUpdate(FALSE);

        PhMipMessageLoopFilterEntry = PhRegisterMessageLoopFilter(PhMipMessageLoopFilter, NULL);

        PhRegisterCallback(
            PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent),
            PhMipUpdateHandler,
            NULL,
            &ProcessesUpdatedRegistration
            );

        // Subscribe before requesting fresh data so the first completed sample is displayed.
        PhMipRequestFreshFloatingBallSample();
    }
    else
    {
        if (attached)
            PhpMipEndFloatingBallAttachment();

        for (i = 0; i < MaxMiniInfoPinType; i++)
        {
            // Reset the pin counts and cancel any pending delayed pin
            // adjustments. Otherwise a leftover unpin timer (e.g. the delayed
            // icon unpin from NIN_POPUPCLOSE) can fire after the window is
            // re-shown and incorrectly hide a popup the user is hovering. (dmex)
            PhMipPinCounts[i] = 0;
            PhMipDelayedPinAdjustments[i] = 0;
            PhKillTimer(PhMipContainerWindow, (UINT_PTR)MIP_TIMER_PIN_FIRST + i);
        }

        Button_SetCheck(GetDlgItem(PhMipWindow, IDC_PINWINDOW), BST_UNCHECKED);
        PhMipSetPinned(FALSE, TRUE);
        PhSetIntegerSetting(SETTING_MINI_INFO_WINDOW_PINNED, FALSE);

        PhUnregisterCallback(
            PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent),
            &ProcessesUpdatedRegistration
            );

        if (PhMipMessageLoopFilterEntry)
        {
            PhUnregisterMessageLoopFilter(PhMipMessageLoopFilterEntry);
            PhMipMessageLoopFilterEntry = NULL;
        }

        if (!attached)
            PhSaveWindowPlacementToSetting(SETTING_MINI_INFO_WINDOW_POSITION,
                SETTING_MINI_INFO_WINDOW_SIZE, PhMipContainerWindow);
    }

    if (SectionList)
    {
        for (i = 0; i < SectionList->Count; i++)
        {
            section = SectionList->Items[i];
            section->Callback(section, MiniInfoShowing, UlongToPtr(Showing), NULL);
        }
    }
}

VOID PhMipContainerOnActivate(
    _In_ ULONG Type,
    _In_ BOOLEAN Minimized
    )
{
    if (Type == WA_ACTIVE || Type == WA_CLICKACTIVE)
    {
        PhPinMiniInformation(MiniInfoActivePinType, 1, 0, 0, NULL, NULL);
    }
    else if (Type == WA_INACTIVE)
    {
        PhPinMiniInformation(MiniInfoActivePinType, -1, 0, 0, NULL, NULL);
    }
}

VOID PhMipContainerOnSize(
    VOID
    )
{
    if (PhMipWindow)
    {
        PhMipLayout();
        PhInvalidateRect(PhMipWindow, NULL, FALSE);
    }
}

VOID PhMipContainerOnSizing(
    _In_ ULONG Edge,
    _In_ PRECT DragRectangle
    )
{
    if (PhMipFloatingBallAnchor && PhMipFloatingBallOriginalDpi)
    {
        LONG dpi = PhGetWindowDpi(PhMipContainerWindow);
        LONG minimumWidth = PhScaleToDisplay(MIP_FLOATING_BALL_MIN_WIDTH, dpi);
        LONG minimumHeight = PhScaleToDisplay(MIP_FLOATING_BALL_MIN_HEIGHT, dpi);
        MONITORINFO monitor = { sizeof(monitor) };

        if (GetMonitorInfo(MonitorFromWindow(PhMipFloatingBallAnchor, MONITOR_DEFAULTTONEAREST), &monitor))
        {
            LONG maximumWidth = max(monitor.rcWork.right - monitor.rcWork.left, 1);
            LONG maximumHeight = max(monitor.rcWork.bottom - monitor.rcWork.top, 1);

            minimumWidth = min(minimumWidth, maximumWidth);
            minimumHeight = min(minimumHeight, maximumHeight);
            if (DragRectangle->right - DragRectangle->left > maximumWidth)
            {
                if (Edge == WMSZ_LEFT || Edge == WMSZ_TOPLEFT || Edge == WMSZ_BOTTOMLEFT)
                    DragRectangle->left = DragRectangle->right - maximumWidth;
                else
                    DragRectangle->right = DragRectangle->left + maximumWidth;
            }
            if (DragRectangle->bottom - DragRectangle->top > maximumHeight)
            {
                if (Edge == WMSZ_TOP || Edge == WMSZ_TOPLEFT || Edge == WMSZ_TOPRIGHT)
                    DragRectangle->top = DragRectangle->bottom - maximumHeight;
                else
                    DragRectangle->bottom = DragRectangle->top + maximumHeight;
            }
        }

        PhResizingMinimumSize(DragRectangle, Edge, minimumWidth, minimumHeight);
        return;
    }

    PhResizingMinimumSize(DragRectangle, Edge, MinimumSize.right, MinimumSize.bottom);
}

VOID PhMipContainerOnExitSizeMove(
    VOID
    )
{
    BOOLEAN saveFloatingSize = FALSE;
    RECT rect;

    // WM_EXITSIZEMOVE also follows a position-only drag. Only an actual user resize
    // may replace the preferred size, and capture it before automatic positioning.
    if (PhMipFloatingBallAnchor && PhMipFloatingBallSizeMove && PhMipFloatingBallResizeAxes &&
        PhGetWindowRect(PhMipContainerWindow, &rect))
    {
        LONG dpi = PhGetWindowDpi(PhMipContainerWindow);
        PH_INTEGER_PAIR size = PhGetScalableIntegerPairSetting(SETTING_FLOATING_BALL_INFO_WINDOW_SIZE, TRUE, dpi).Pair;

        // Cancelling a border drag (or changing only DPI) leaves the preference intact.
        if (rect.right - rect.left == PhMultiplyDivideSigned(PhMipFloatingBallSizeMoveStart.X,
            dpi, max(PhMipFloatingBallSizeMoveStart.Scale, 1)))
            PhMipFloatingBallResizeAxes &= ~1u;
        if (rect.bottom - rect.top == PhMultiplyDivideSigned(PhMipFloatingBallSizeMoveStart.Y,
            dpi, max(PhMipFloatingBallSizeMoveStart.Scale, 1)))
            PhMipFloatingBallResizeAxes &= ~2u;

        // A width-only drag must not overwrite a height temporarily reduced on a small screen.
        if (PhMipFloatingBallResizeAxes & 1) size.X = max(rect.right - rect.left, 1);
        if (PhMipFloatingBallResizeAxes & 2) size.Y = max(rect.bottom - rect.top, 1);
        if (PhMipFloatingBallResizeAxes)
        {
            PhSetScalableIntegerPairSetting2(SETTING_FLOATING_BALL_INFO_WINDOW_SIZE, size, dpi);
            saveFloatingSize = TRUE;
        }
    }
    PhMipFloatingBallSizeMove = FALSE;
    PhMipFloatingBallResizeAxes = 0;

    if (PhMipFloatingBallAnchor)
        PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
    else
        PhSaveWindowPlacementToSetting(SETTING_MINI_INFO_WINDOW_POSITION,
            SETTING_MINI_INFO_WINDOW_SIZE, PhMipContainerWindow);

    if (saveFloatingSize && !PhStartupParameters.NoSettings && !PhIsNullOrEmptyString(PhSettingsFileName))
        SystemInformer_SaveAllSettings();
}

BOOLEAN PhMipContainerOnEraseBkgnd(
    _In_ HDC hdc
    )
{
    return TRUE;
}

VOID PhMipContainerOnTimer(
    _In_ ULONG Id
    )
{
    if (Id == MIP_TIMER_FLOATING_BALL)
    {
        HWND foreground;

        if (!PhMipFloatingBallAnchor)
        {
            PhKillTimer(PhMipContainerWindow, MIP_TIMER_FLOATING_BALL);
            return;
        }
        if (!IsWindow(PhMipFloatingBallAnchor))
        {
            PhHideFloatingBallInformation();
            return;
        }

        foreground = GetForegroundWindow();
        if (!PhMipPinned && foreground && !PhpMipIsFloatingBallFamilyWindow(foreground) &&
            !PhMipPinCounts[MiniInfoChildControlPinType] && GetCapture() != PhMipFloatingBallAnchor)
        {
            PhHideFloatingBallInformation();
            return;
        }

        if (PhMipFloatingBallFadeStart)
        {
            ULONG elapsed = (ULONG)min(GetTickCount64() - PhMipFloatingBallFadeStart, MIP_FLOATING_BALL_FADE_MS);

            if (elapsed == MIP_FLOATING_BALL_FADE_MS)
            {
                PhMipFloatingBallFadeStart = 0;
                PhSetWindowOpacity(PhMipContainerWindow, PhMipFloatingBallTargetOpacity);
                PhSetTimer(PhMipContainerWindow, MIP_TIMER_FLOATING_BALL, 100, NULL);
            }
            else
            {
                ULONG remaining = MIP_FLOATING_BALL_FADE_MS - elapsed;
                ULONG progress = 255 - remaining * remaining * 255 / (MIP_FLOATING_BALL_FADE_MS * MIP_FLOATING_BALL_FADE_MS);
                ULONG target = 255 * (100 - PhMipFloatingBallTargetOpacity) / 100;
                BYTE alpha = (BYTE)(target / 3 + (target - target / 3) * progress / 255);

                SetLayeredWindowAttributes(PhMipContainerWindow, 0, alpha, LWA_ALPHA);
            }
        }

        return;
    }

    if (Id >= MIP_TIMER_PIN_FIRST && Id <= MIP_TIMER_PIN_LAST)
    {
        PH_MINIINFO_PIN_TYPE pinType = Id - MIP_TIMER_PIN_FIRST;

        // PhPinMiniInformation kills the timer for us.
        PhPinMiniInformation(pinType, PhMipDelayedPinAdjustments[pinType], 0, 0, NULL, NULL);
    }
}

VOID PhMipOnInitDialog(
    VOID
    )
{
    HICON cog;
    HICON pin;
    LONG dpiValue;
    HWND sectionWindow;
    WNDPROC oldWndProc;

    dpiValue = PhGetWindowDpi(PhMipWindow);
    sectionWindow = GetDlgItem(PhMipWindow, IDC_SECTION);
    PhMipSectionTextStyle = PhGetWindowStyle(sectionWindow) & (SS_TYPEMASK | SS_ELLIPSISMASK | WS_TABSTOP);

    cog = PH_LOAD_SHARED_ICON_SMALL(PhInstanceHandle, MAKEINTRESOURCE(IDI_COG), dpiValue);
    SET_BUTTON_ICON(PhMipWindow, IDC_OPTIONS, cog);

    pin = PH_LOAD_SHARED_ICON_SMALL(PhInstanceHandle, MAKEINTRESOURCE(IDI_PIN), dpiValue);
    SET_BUTTON_ICON(PhMipWindow, IDC_PINWINDOW, pin);

    PhInitializeLayoutManager(&PhMipLayoutManager, PhMipWindow);
    PhAddLayoutItem(&PhMipLayoutManager, PhMipLayoutWindow, NULL, PH_ANCHOR_ALL);
    PhAddLayoutItem(&PhMipLayoutManager, sectionWindow, NULL, PH_ANCHOR_LEFT | PH_ANCHOR_RIGHT | PH_ANCHOR_BOTTOM | PH_LAYOUT_FORCE_INVALIDATE);
    PhAddLayoutItem(&PhMipLayoutManager, GetDlgItem(PhMipWindow, IDC_OPTIONS), NULL, PH_ANCHOR_RIGHT | PH_ANCHOR_BOTTOM);
    PhAddLayoutItem(&PhMipLayoutManager, GetDlgItem(PhMipWindow, IDC_PINWINDOW), NULL, PH_ANCHOR_RIGHT | PH_ANCHOR_BOTTOM);

    Button_SetCheck(GetDlgItem(PhMipWindow, IDC_PINWINDOW), !!PhGetIntegerSetting(SETTING_MINI_INFO_WINDOW_PINNED));

    // Subclass the window procedure.
    oldWndProc = PhGetWindowProcedure(sectionWindow);
    PhSetWindowContext(sectionWindow, 0xF, oldWndProc);
    PhSetWindowProcedure(sectionWindow, PhMipSectionControlHookWndProc);

    for (ULONG i = 0; i < RTL_NUMBER_OF(PhMipQuickSections); i++)
    {
        HWND button = CreateWindowEx(0, WC_BUTTON, PhLocalizeString(PhMipQuickSections[i].Label),
            WS_CHILD | WS_TABSTOP | BS_AUTORADIOBUTTON | BS_PUSHLIKE | (i == 0 ? WS_GROUP : 0),
            0, 0, 0, 0, PhMipWindow, (HMENU)(ULONG_PTR)(MIP_ID_QUICK_SECTION_FIRST + i),
            PhInstanceHandle, NULL);

        if (button)
            SetWindowFont(button, PhApplicationFont, FALSE);
    }
}

VOID PhMipOnShowWindow(
    _In_ BOOLEAN Showing,
    _In_ ULONG State
    )
{
    if (SectionList)
        return;

    SectionList = PhCreateList(8);
    PhMipInitializeParameters();

    SetWindowFont(GetDlgItem(PhMipWindow, IDC_SECTION), CurrentParameters.MediumFont, FALSE);

    PhMipCreateInternalListSection(L"Graphs", 0, PhMipGraphsListSectionCallback);
    PhMipCreateInternalListSection(L"CPU", 0, PhMipCpuListSectionCallback);
    PhMipCreateInternalListSection(L"Commit charge", 0, PhMipCommitListSectionCallback);
    PhMipCreateInternalListSection(L"Physical memory", 0, PhMipPhysicalListSectionCallback);
    PhMipCreateInternalListSection(L"I/O", 0, PhMipIoListSectionCallback);

    if (PhPluginsEnabled)
    {
        PH_PLUGIN_MINIINFO_POINTERS pointers;

        pointers.WindowHandle = PhMipContainerWindow;
        pointers.CreateSection = PhMipCreateSection;
        pointers.FindSection = PhMipFindSection;
        pointers.CreateListSection = PhMipCreateListSection;
        PhInvokeCallback(PhGetGeneralCallback(GeneralCallbackMiniInformationInitializing), &pointers);
    }

    PhMipChangeSection(SectionList->Items[0]);
}

VOID PhMipOnCommand(
    _In_ ULONG Id,
    _In_ ULONG Code
    )
{
    if (Id >= MIP_ID_QUICK_SECTION_FIRST &&
        Id < MIP_ID_QUICK_SECTION_FIRST + RTL_NUMBER_OF(PhMipQuickSections))
    {
        if (Code == BN_CLICKED && PhMipFloatingBallAnchor)
            PhMipChangeSectionByName(PhMipQuickSections[Id - MIP_ID_QUICK_SECTION_FIRST].Name);
        return;
    }

    switch (Id)
    {
    case IDC_SECTION:
        {
            switch (Code)
            {
            case STN_CLICKED:
                PhMipShowSectionMenu();
                break;
            }
        }
        break;
    case IDC_OPTIONS:
        PhMipShowOptionsMenu();
        break;
    case IDC_PINWINDOW:
        {
            BOOLEAN pinned;

            pinned = Button_GetCheck(GetDlgItem(PhMipWindow, IDC_PINWINDOW)) == BST_CHECKED;
            PhPinMiniInformation(MiniInfoManualPinType, pinned ? 1 : -1, 0, 0, NULL, NULL);
            PhMipSetPinned(pinned, TRUE);
            PhSetIntegerSetting(SETTING_MINI_INFO_WINDOW_PINNED, pinned);
        }
        break;
    }
}

_Success_(return)
BOOLEAN PhMipOnNotify(
    _In_ NMHDR *Header,
    _Out_ LRESULT *Result
    )
{
    if (PhMipFloatingBallAnchor && Header->code == NM_CUSTOMDRAW &&
        (Header->idFrom == IDC_OPTIONS || Header->idFrom == IDC_PINWINDOW ||
        (Header->idFrom >= MIP_ID_QUICK_SECTION_FIRST &&
        Header->idFrom < MIP_ID_QUICK_SECTION_FIRST + RTL_NUMBER_OF(PhMipQuickSections))))
    {
        // The theme hook handles this when enabled; use the same flat renderer otherwise.
        *Result = PhThemeWindowDrawButton((LPNMCUSTOMDRAW)Header);
        return TRUE;
    }

    return FALSE;
}

_Success_(return)
BOOLEAN PhMipOnCtlColorXxx(
    _In_ ULONG Message,
    _In_ HWND WindowHandle,
    _In_ HDC hdc,
    _Out_ HBRUSH *Brush
    )
{
    if (PhMipFloatingBallAnchor && (Message == WM_CTLCOLORDLG || Message == WM_CTLCOLORSTATIC))
    {
        PH_MIP_FLOATING_COLORS colors;

        PhpMipGetFloatingBallColors(&colors);
        SetTextColor(hdc, colors.Text);
        SetBkColor(hdc, colors.Background);
        SetDCBrushColor(hdc, colors.Background);
        *Brush = PhGetStockBrush(DC_BRUSH);
        return TRUE;
    }
    return FALSE;
}

BOOLEAN PhMipOnDrawItem(
    _In_ ULONG_PTR Id,
    _In_ DRAWITEMSTRUCT *DrawItemStruct
    )
{
    if (PhMipFloatingBallAnchor && Id == IDC_SECTION && DrawItemStruct->CtlType == ODT_STATIC)
    {
        HWND window = DrawItemStruct->hwndItem;
        HDC hdc = DrawItemStruct->hDC;
        PH_MIP_FLOATING_COLORS colors;
        RECT rect = DrawItemStruct->rcItem;
        RECT focusRect = rect;
        WCHAR text[512];
        INT savedDc = SaveDC(hdc);

        if (!savedDc)
            return FALSE;

        PhpMipGetFloatingBallColors(&colors);
        SetDCBrushColor(hdc, colors.Background);
        FillRect(hdc, &rect, PhGetStockBrush(DC_BRUSH));
        SetBkMode(hdc, TRANSPARENT);
        GetWindowText(window, text, RTL_NUMBER_OF(text));
        InflateRect(&rect, -PhScaleToDisplay(3, PhGetWindowDpi(window)), 0);
        SelectFont(hdc, PhMipFloatingBallTitleFont ? PhMipFloatingBallTitleFont : CurrentParameters.MediumFont);
        SetTextColor(hdc, colors.Text);
        DrawText(hdc, text, -1, &rect, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
        if (GetFocus() == window && !(SendMessage(window, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
        {
            InflateRect(&focusRect, -1, -1);
            SetTextColor(hdc, colors.Text);
            SetBkColor(hdc, colors.Background);
            DrawFocusRect(hdc, &focusRect);
        }
        RestoreDC(hdc, savedDc);
        return TRUE;
    }

    return FALSE;
}

VOID PhMipOnUserMessage(
    _In_ ULONG Message,
    _In_ ULONG_PTR WParam,
    _In_ ULONG_PTR LParam
    )
{
    switch (Message)
    {
    case MIP_MSG_UPDATE:
        {
            InterlockedExchange(&PhMipUpdatePosted, FALSE);

            if (InterlockedCompareExchange(&PhMipUpdateInProgress, TRUE, FALSE) != FALSE)
            {
                InterlockedExchange(&PhMipUpdatePending, TRUE);
                break;
            }

            do
            {
                ULONG i;
                PPH_MINIINFO_SECTION section;
                BOOLEAN manualUpdate;

                InterlockedExchange(&PhMipUpdatePending, FALSE);
                manualUpdate = !!InterlockedExchange(&PhMipManualUpdatePending, FALSE);

                // Drop queued automatic ticks after either refresh switch is paused.
                // Manual show/layout requests may still display frozen provider data.
                if (!manualUpdate &&
                    (!SystemInformer_GetUpdateAutomatically() || !PhMipGetRefreshAutomatically()))
                    continue;

                if (SectionList)
                {
                    for (i = 0; i < SectionList->Count; i++)
                    {
                        section = SectionList->Items[i];
                        section->Callback(section, MiniInfoTick, NULL, NULL);
                    }
                }
            }
            while (InterlockedCompareExchange(&PhMipUpdatePending, FALSE, FALSE));

            InterlockedExchange(&PhMipUpdateInProgress, FALSE);

            if (InterlockedExchange(&PhMipUpdatePending, FALSE))
                PhMipRequestUpdate(TRUE);
        }
        break;
    }
}

_Function_class_(PH_MESSAGE_LOOP_FILTER)
BOOLEAN PhMipMessageLoopFilter(
    _In_ PMSG Message,
    _In_ PVOID Context
    )
{
    if (Message->hwnd == PhMipContainerWindow || IsChild(PhMipContainerWindow, Message->hwnd))
    {
        if (Message->message == WM_MOUSEMOVE || Message->message == WM_NCMOUSEMOVE)
        {
            TRACKMOUSEEVENT trackMouseEvent;

            trackMouseEvent.cbSize = sizeof(TRACKMOUSEEVENT);
            trackMouseEvent.dwFlags = TME_LEAVE | (Message->message == WM_NCMOUSEMOVE ? TME_NONCLIENT : 0);
            trackMouseEvent.hwndTrack = Message->hwnd;
            trackMouseEvent.dwHoverTime = 0;
            TrackMouseEvent(&trackMouseEvent);

            if (Message->message == WM_MOUSEMOVE)
                PhMipLastTrackedWindow = Message->hwnd;
            else
                PhMipLastNcTrackedWindow = Message->hwnd;

            PhPinMiniInformation(MiniInfoHoverPinType, 1, 0, 0, NULL, NULL);
        }
        else if (Message->message == WM_MOUSELEAVE && Message->hwnd == PhMipLastTrackedWindow)
        {
            PhPinMiniInformation(MiniInfoHoverPinType, -1, MIP_UNPIN_HOVER_DELAY, 0, NULL, NULL);
        }
        else if (Message->message == WM_NCMOUSELEAVE && Message->hwnd == PhMipLastNcTrackedWindow)
        {
            PhPinMiniInformation(MiniInfoHoverPinType, -1, MIP_UNPIN_HOVER_DELAY, 0, NULL, NULL);
        }
        else if (Message->message == WM_KEYDOWN)
        {
            switch (Message->wParam)
            {
            case VK_F5:
                PhMipRefresh();
                break;
            case VK_F6:
            case VK_PAUSE:
                PhMipToggleRefreshAutomatically();
                break;
            case VK_TAB:
                // This popup is not registered as a modeless dialog. Route only
                // Tab through the dialog manager so attached controls are reachable
                // without changing the section's existing command shortcuts.
                if (PhMipFloatingBallAnchor && GetActiveWindow() == PhMipContainerWindow &&
                    IsWindowVisible(PhMipWindow))
                {
                    if (!IsChild(PhMipWindow, GetFocus()))
                    {
                        HWND focusWindow = GetNextDlgTabItem(PhMipWindow, NULL, FALSE);

                        // Initial activation targets the outer container. Its
                        // message cannot be routed by the child dialog manager.
                        // Wrap backward from the first tab stop for Shift+Tab.
                        if (focusWindow && GetKeyState(VK_SHIFT) < 0)
                            focusWindow = GetNextDlgTabItem(PhMipWindow, focusWindow, TRUE);
                        if (focusWindow && IsWindowVisible(focusWindow) && IsWindowEnabled(focusWindow))
                        {
                            SendMessage(PhMipWindow, WM_CHANGEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEFOCUS), 0);
                            SendMessage(PhMipWindow, WM_NEXTDLGCTL, (WPARAM)focusWindow, TRUE);
                            return TRUE;
                        }
                    }
                    else if (IsDialogMessage(PhMipWindow, Message))
                        return TRUE;
                }
                break;
            }
        }
    }

    return FALSE;
}

BOOLEAN PhMipIsPinned(
    _In_ PH_MINIINFO_PIN_TYPE PinType
    )
{
    if (PinType >= MaxMiniInfoPinType)
        return FALSE;

    return PhMipPinCounts[PinType] > 0;
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI PhMipUpdateHandler(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    if (SystemInformer_GetUpdateAutomatically() && PhMipGetRefreshAutomatically())
        PhMipRequestUpdate(TRUE);
}

PH_MIP_ADJUST_PIN_RESULT PhMipAdjustPin(
    _In_ PH_MINIINFO_PIN_TYPE PinType,
    _In_ LONG PinCount
    )
{
    LONG oldTotalPinCount;
    LONG oldPinCount;
    LONG newPinCount;
    ULONG i;

    oldTotalPinCount = 0;

    for (i = 0; i < MaxMiniInfoPinType; i++)
        oldTotalPinCount += PhMipPinCounts[i];

    oldPinCount = PhMipPinCounts[PinType];
    newPinCount = max(oldPinCount + PinCount, 0);
    newPinCount = min(newPinCount, PhMipMaxPinCounts[PinType]);
    PhMipPinCounts[PinType] = newPinCount;

    if (oldTotalPinCount == 0 && newPinCount > oldPinCount)
        return ShowAdjustPinResult;
    else if (oldTotalPinCount > 0 && oldTotalPinCount - oldPinCount + newPinCount == 0)
        return HideAdjustPinResult;
    else
        return NoAdjustPinResult;
}

VOID PhMipCalculateWindowRectangle(
    _In_ PPOINT SourcePoint,
    _In_ ULONG Flags,
    _Out_ PPH_RECTANGLE WindowRectangle
    )
{
    RECT windowRect;
    PH_RECTANGLE windowRectangle;
    PH_RECTANGLE bounds;
    BOOLEAN haveBounds = FALSE;
    MONITORINFO monitorInfo = { sizeof(monitorInfo) };

    PhLoadWindowPlacementFromSetting(NULL, SETTING_MINI_INFO_WINDOW_SIZE, PhMipContainerWindow);
    PhGetWindowRect(PhMipContainerWindow, &windowRect);
    SendMessage(PhMipContainerWindow, WM_SIZING, WMSZ_BOTTOMRIGHT, (LPARAM)&windowRect); // Adjust for the minimum size.
    PhRectToRectangle(&windowRectangle, &windowRect);

    if (GetMonitorInfo(
        MonitorFromPoint(*SourcePoint, MONITOR_DEFAULTTOPRIMARY),
        &monitorInfo
        ))
    {
        if (RtlEqualMemory(&monitorInfo.rcWork, &monitorInfo.rcMonitor, sizeof(RECT)))
        {
            HWND trayWindow;
            RECT taskbarRect;

            // The taskbar probably has auto-hide enabled. We need to adjust for that.

            if ((trayWindow = FindWindow(L"Shell_TrayWnd", NULL)) &&
                GetMonitorInfo(MonitorFromWindow(trayWindow, MONITOR_DEFAULTTOPRIMARY), &monitorInfo) && // Just in case
                PhGetWindowRect(trayWindow, &taskbarRect))
            {
                LONG monitorMidX = (monitorInfo.rcMonitor.left + monitorInfo.rcMonitor.right) / 2;
                LONG monitorMidY = (monitorInfo.rcMonitor.top + monitorInfo.rcMonitor.bottom) / 2;

                if (taskbarRect.right < monitorMidX)
                {
                    // Left
                    monitorInfo.rcWork.left += taskbarRect.right - taskbarRect.left;
                }
                else if (taskbarRect.bottom < monitorMidY)
                {
                    // Top
                    monitorInfo.rcWork.top += taskbarRect.bottom - taskbarRect.top;
                }
                else if (taskbarRect.left > monitorMidX)
                {
                    // Right
                    monitorInfo.rcWork.right -= taskbarRect.right - taskbarRect.left;
                }
                else if (taskbarRect.top > monitorMidY)
                {
                    // Bottom
                    monitorInfo.rcWork.bottom -= taskbarRect.bottom - taskbarRect.top;
                }
            }
        }

        PhRectToRectangle(&bounds, &monitorInfo.rcWork);
        haveBounds = TRUE;
    }

    if (Flags & PH_MINIINFO_POSITION_ABOVE_SOURCE)
    {
        HWND sourceWindow;
        RECT sourceWindowRect;
        LONG gap;
        LONG sourceTop;
        LONG sourceBottom;
        LONG top;

        sourceTop = SourcePoint->y;
        sourceBottom = SourcePoint->y;

        sourceWindow = WindowFromPoint(*SourcePoint);
        if (sourceWindow && PhGetWindowRect(sourceWindow, &sourceWindowRect))
        {
            sourceTop = sourceWindowRect.top;
            sourceBottom = sourceWindowRect.bottom;
        }

        gap = PhMultiplyDivideSigned(4, PhGetWindowDpi(PhMipContainerWindow), USER_DEFAULT_SCREEN_DPI);
        top = sourceTop - windowRectangle.Height - gap;

        if (haveBounds && top < bounds.Top)
            top = sourceBottom + gap;

        windowRectangle.Left = SourcePoint->x - windowRectangle.Width / 2;
        windowRectangle.Top = top;
    }
    else
    {
        PH_RECTANGLE point;

        point.Left = SourcePoint->x;
        point.Top = SourcePoint->y;
        point.Width = 0;
        point.Height = 0;
        PhCenterRectangle(&windowRectangle, &point);
    }

    if (haveBounds)
        PhAdjustRectangleToBounds(&windowRectangle, &bounds);

    *WindowRectangle = windowRectangle;
}

static BOOLEAN PhpMipUpdateParametersFonts(_In_ LONG Dpi)
{
    LOGFONT logFont;
    HDC hdc;
    TEXTMETRIC fontMetrics = { 0 };
    TEXTMETRIC mediumMetrics = { 0 };
    HFONT font;
    HFONT mediumFont;
    HFONT oldFont;
    HFONT oldMediumFont;
    HFONT originalFont;
    BOOLEAN measured;

    if (!PhMipWindow || PhMipParametersFontDpi == Dpi)
        return FALSE;
    if (!PhGetSystemParametersInfo(SPI_GETICONTITLELOGFONT, sizeof(logFont), &logFont, Dpi))
        return FALSE;

    font = CreateFontIndirect(&logFont);
    logFont.lfHeight -= PhMultiplyDivideSigned(2, Dpi, 72);
    mediumFont = CreateFontIndirect(&logFont);
    hdc = PhGetDC(PhMipWindow);
    if (!font || !mediumFont || !hdc)
    {
        if (font) DeleteFont(font);
        if (mediumFont) DeleteFont(mediumFont);
        if (hdc) PhReleaseDC(PhMipWindow, hdc);
        return FALSE;
    }

    originalFont = SelectFont(hdc, font);
    measured = !!GetTextMetrics(hdc, &fontMetrics);
    SelectFont(hdc, mediumFont);
    measured = measured && GetTextMetrics(hdc, &mediumMetrics);
    SelectFont(hdc, originalFont);
    PhReleaseDC(PhMipWindow, hdc);
    if (!measured)
    {
        DeleteFont(font);
        DeleteFont(mediumFont);
        return FALSE;
    }

    oldFont = CurrentParameters.Font;
    oldMediumFont = CurrentParameters.MediumFont;
    CurrentParameters.Font = font;
    CurrentParameters.MediumFont = mediumFont;
    CurrentParameters.FontHeight = fontMetrics.tmHeight;
    CurrentParameters.FontAverageWidth = fontMetrics.tmAveCharWidth;
    CurrentParameters.MediumFontHeight = mediumMetrics.tmHeight;
    CurrentParameters.MediumFontAverageWidth = mediumMetrics.tmAveCharWidth;
    PhMipParametersFontDpi = Dpi;

    if (!PhMipFloatingBallAnchor)
    {
        SetWindowFont(GetDlgItem(PhMipWindow, IDC_SECTION), mediumFont, FALSE);
        PhpMipSetQuickSectionFont(font);
    }
    if (oldMediumFont && oldMediumFont != oldFont && oldMediumFont != PhApplicationFont)
        DeleteFont(oldMediumFont);
    if (oldFont && oldFont != PhApplicationFont)
        DeleteFont(oldFont);

    return TRUE;
}

VOID PhMipInitializeParameters(
    VOID
    )
{
    LONG dpiValue = PhGetWindowDpi(PhMipWindow);
    TEXTMETRIC metrics;
    HDC hdc;
    HFONT originalFont;

    memset(&CurrentParameters, 0, sizeof(PH_MINIINFO_PARAMETERS));
    PhMipParametersFontDpi = 0;
    CurrentParameters.ContainerWindowHandle = PhMipContainerWindow;
    CurrentParameters.MiniInfoWindowHandle = PhMipWindow;
    CurrentParameters.SetSectionText = PhMipSetSectionText;
    CurrentParameters.Font = CurrentParameters.MediumFont = PhApplicationFont;
    CurrentParameters.FontHeight = CurrentParameters.MediumFontHeight = max(PhScaleToDisplay(12, dpiValue), 1);
    CurrentParameters.FontAverageWidth = CurrentParameters.MediumFontAverageWidth = max(PhScaleToDisplay(6, dpiValue), 1);

    // Keep a measured, borrowed fallback if creating the DPI-specific fonts fails
    hdc = PhGetDC(PhMipWindow);
    if (hdc)
    {
        originalFont = SelectFont(hdc, PhApplicationFont);
        if (GetTextMetrics(hdc, &metrics))
        {
            CurrentParameters.FontHeight = CurrentParameters.MediumFontHeight = metrics.tmHeight;
            CurrentParameters.FontAverageWidth = CurrentParameters.MediumFontAverageWidth = metrics.tmAveCharWidth;
        }
        SelectFont(hdc, originalFont);
        PhReleaseDC(PhMipWindow, hdc);
    }
    PhpMipUpdateParametersFonts(dpiValue);
}

_Function_class_(PH_MINIINFO_CREATE_SECTION)
PPH_MINIINFO_SECTION PhMipCreateSection(
    _In_ PPH_MINIINFO_SECTION Template
    )
{
    PPH_MINIINFO_SECTION section;

    section = PhAllocateZero(sizeof(PH_MINIINFO_SECTION));
    section->Name = Template->Name;
    section->Flags = Template->Flags;
    section->Callback = Template->Callback;
    section->Context = Template->Context;
    section->Parameters = &CurrentParameters;

    PhAddItemList(SectionList, section);

    section->Callback(section, MiniInfoCreate, NULL, NULL);

    return section;
}

VOID PhMipDestroySection(
    _In_ PPH_MINIINFO_SECTION Section
    )
{
    Section->Callback(Section, MiniInfoDestroy, NULL, NULL);

    PhClearReference(&Section->Text);
    PhFree(Section);
}

_Function_class_(PH_MINIINFO_FIND_SECTION)
PPH_MINIINFO_SECTION PhMipFindSection(
    _In_ PPH_STRINGREF Name
    )
{
    ULONG i;
    PPH_MINIINFO_SECTION section;

    for (i = 0; i < SectionList->Count; i++)
    {
        section = SectionList->Items[i];

        if (PhEqualStringRef(&section->Name, Name, TRUE))
            return section;
    }

    return NULL;
}

PPH_MINIINFO_SECTION PhMipCreateInternalSection(
    _In_ PCWSTR Name,
    _In_ ULONG Flags,
    _In_ PPH_MINIINFO_SECTION_CALLBACK Callback
    )
{
    PH_MINIINFO_SECTION section;

    memset(&section, 0, sizeof(PH_MINIINFO_SECTION));
    PhInitializeStringRefLongHint(&section.Name, Name);
    section.Flags = Flags;
    section.Callback = Callback;

    return PhMipCreateSection(&section);
}

VOID PhMipCreateSectionDialog(
    _In_ PPH_MINIINFO_SECTION Section
    )
{
    PH_MINIINFO_CREATE_DIALOG createDialog;

    memset(&createDialog, 0, sizeof(PH_MINIINFO_CREATE_DIALOG));

    if (Section->Callback(Section, MiniInfoCreateDialog, &createDialog, NULL))
    {
        if (!createDialog.CustomCreate)
        {
            Section->DialogHandle = PhCreateDialogFromTemplate(
                PhMipWindow,
                DS_SETFONT | DS_FIXEDSYS | DS_CONTROL | WS_CHILD,
                createDialog.Instance,
                createDialog.Template,
                createDialog.DialogProc,
                createDialog.Parameter
                );

            PhInitializeWindowTheme(Section->DialogHandle, PhEnableThemeSupport);
        }
    }
}

VOID PhMipChangeSection(
    _In_ PPH_MINIINFO_SECTION NewSection
    )
{
    PPH_MINIINFO_SECTION oldSection;

    // Skip the temporary initial Graphs selection. Later choices must already
    // be in settings when shutdown or an early exit saves a still-open panel.
    if (PhMipFloatingBallAnchor && CurrentSection)
        PhSetStringSetting2(SETTING_FLOATING_BALL_INFO_WINDOW_SECTION, &NewSection->Name);

    if (NewSection == CurrentSection)
        return;

    oldSection = CurrentSection;
    CurrentSection = NewSection;

    if (oldSection)
    {
        oldSection->Callback(oldSection, MiniInfoSectionChanging, CurrentSection, NULL);

        if (oldSection->DialogHandle)
            ShowWindow(oldSection->DialogHandle, SW_HIDE);
    }

    if (!NewSection->DialogHandle)
        PhMipCreateSectionDialog(NewSection);
    if (NewSection->DialogHandle)
        ShowWindow(NewSection->DialogHandle, SW_SHOW);

    PhMipUpdateSectionText(NewSection);
    PhMipLayout();

    PhMipRequestUpdate(FALSE);
}

_Function_class_(PH_MINIINFO_SET_SECTION_TEXT)
VOID PhMipSetSectionText(
    _In_ struct _PH_MINIINFO_SECTION *Section,
    _In_opt_ PPH_STRING Text
    )
{
    if (Section->Text && Text && PhEqualString(Section->Text, Text, FALSE))
        return;

    PhSwapReference(&Section->Text, Text);

    if (Section == CurrentSection)
        PhMipUpdateSectionText(Section);
}

VOID PhMipUpdateSectionText(
    _In_ PPH_MINIINFO_SECTION Section
    )
{
    for (ULONG i = 0; i < RTL_NUMBER_OF(PhMipQuickSections); i++)
    {
        HWND tab = GetDlgItem(PhMipWindow, MIP_ID_QUICK_SECTION_FIRST + i);
        ULONG checked = PhEqualStringRef2(&Section->Name, PhMipQuickSections[i].Name, FALSE) ? BST_CHECKED : BST_UNCHECKED;

        if (Button_GetCheck(tab) != checked)
            Button_SetCheck(tab, checked);
    }

    if (Section->Text)
    {
        PhSetDialogItemText(PhMipWindow, IDC_SECTION,
            PH_AUTO_T(PH_STRING, PhConcatStringRef2(&DownArrowPrefix, &Section->Text->sr))->Buffer);
    }
    else
    {
        PPH_STRING name = PhCreateString2(&Section->Name);
        PH_STRINGREF label;

        PhInitializeStringRefLongHint(&label, PhLocalizeString(name->Buffer));
        PhSetDialogItemText(PhMipWindow, IDC_SECTION,
            PH_AUTO_T(PH_STRING, PhConcatStringRef2(&DownArrowPrefix, &label))->Buffer);
        PhDereferenceObject(name);
    }
}

VOID PhMipLayout(
    VOID
    )
{
    RECT clientRect;
    RECT windowRect;
    HWND sectionWindow;
    ULONG sectionStyle;

    if (!PhGetClientRect(PhMipContainerWindow, &clientRect))
        return;

    PhpMipSetFlatButton(GetDlgItem(PhMipWindow, IDC_OPTIONS));
    PhpMipSetFlatButton(GetDlgItem(PhMipWindow, IDC_PINWINDOW));
    for (ULONG i = 0; i < RTL_NUMBER_OF(PhMipQuickSections); i++)
        PhpMipSetFlatButton(GetDlgItem(PhMipWindow, MIP_ID_QUICK_SECTION_FIRST + i));

    // Static controls may paint synchronously inside WM_SETTEXT, bypassing a WM_PAINT hook.
    // Owner drawing also covers those updates and restores native rendering for tray popups.
    sectionWindow = GetDlgItem(PhMipWindow, IDC_SECTION);
    sectionStyle = PhMipFloatingBallAnchor ? SS_OWNERDRAW | WS_TABSTOP : PhMipSectionTextStyle;
    if ((PhGetWindowStyle(sectionWindow) & (SS_TYPEMASK | SS_ELLIPSISMASK | WS_TABSTOP)) != sectionStyle)
    {
        PhSetWindowStyle(sectionWindow, SS_TYPEMASK | SS_ELLIPSISMASK | WS_TABSTOP, sectionStyle);
        InvalidateRect(sectionWindow, NULL, FALSE);
    }

    SetWindowPos(
        PhMipWindow,
        NULL,
        clientRect.left,
        clientRect.top,
        clientRect.right - clientRect.left,
        clientRect.bottom - clientRect.top,
        SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER |
        SWP_NOSENDCHANGING | SWP_NOREDRAW
        );

    if (PhMipFloatingBallAnchor)
    {
        LONG dpi = PhGetWindowDpi(PhMipContainerWindow);
        LONG margin = PhScaleToDisplay(12, dpi);
        LONG gap = PhScaleToDisplay(4, dpi);
        LONG sectionGap = PhScaleToDisplay(8, dpi);
        LONG button;
        LONG tabs;
        LONG header;
        LONG fontHeight;
        LONG right;
        LONG top;

        PhpMipUpdateFloatingBallFonts(dpi);
        fontHeight = PhMipFloatingBallFont ? PhMipFloatingBallFontHeight : CurrentParameters.FontHeight;
        button = max(PhScaleToDisplay(28, dpi), fontHeight + PhScaleToDisplay(8, dpi));
        tabs = button;
        header = margin + button + sectionGap;
        top = margin;
        right = max(clientRect.right - margin, 0);
        SetWindowPos(GetDlgItem(PhMipWindow, IDC_PINWINDOW), NULL, max(right - button, 0), top, button, button,
            SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        right -= button + gap;
        SetWindowPos(GetDlgItem(PhMipWindow, IDC_OPTIONS), NULL, max(right - button, 0), top, button, button,
            SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        right -= button + gap;
        SetWindowPos(GetDlgItem(PhMipWindow, IDC_SECTION), NULL, margin,
            margin, max(right - margin, 0),
            button, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);

        for (ULONG i = 0; i < RTL_NUMBER_OF(PhMipQuickSections); i++)
        {
            LONG available = max(clientRect.right - margin * 2 - gap * ((LONG)RTL_NUMBER_OF(PhMipQuickSections) - 1), 0);
            LONG left = margin + MulDiv(available, i, RTL_NUMBER_OF(PhMipQuickSections)) + gap * i;
            LONG width = MulDiv(available, i + 1, RTL_NUMBER_OF(PhMipQuickSections)) -
                MulDiv(available, i, RTL_NUMBER_OF(PhMipQuickSections));
            HWND tab = GetDlgItem(PhMipWindow, MIP_ID_QUICK_SECTION_FIRST + i);

            SetWindowPos(tab, NULL, left, header, width, tabs,
                SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
        }

        header += tabs + sectionGap;

        if (CurrentSection && CurrentSection->DialogHandle)
        {
            MoveWindow(CurrentSection->DialogHandle, margin, header,
                max(clientRect.right - margin * 2, 0), max(clientRect.bottom - header - margin, 0), TRUE);
        }
        return;
    }

    for (ULONG i = 0; i < RTL_NUMBER_OF(PhMipQuickSections); i++)
        ShowWindow(GetDlgItem(PhMipWindow, MIP_ID_QUICK_SECTION_FIRST + i), SW_HIDE);

    PhLayoutManagerLayout(&PhMipLayoutManager);

    if (!PhGetWindowRect(PhMipLayoutWindow, &windowRect))
        return;

    MapWindowRect(NULL, PhMipWindow, &windowRect);

    if (CurrentSection && CurrentSection->DialogHandle)
    {
        if (CurrentSection->Flags & PH_MINIINFO_SECTION_NO_UPPER_MARGINS)
        {
            windowRect.left = 0;
            windowRect.top = 0;
            windowRect.right = clientRect.right;
        }
        else
        {
            LONG leftDistance = windowRect.left - clientRect.left;
            LONG rightDistance = clientRect.right - windowRect.right;
            LONG minDistance;

            if (leftDistance != rightDistance)
            {
                // HACK: Enforce symmetry. Sometimes these are off by a pixel.
                minDistance = min(leftDistance, rightDistance);
                windowRect.left = clientRect.left + minDistance;
                windowRect.right = clientRect.right - minDistance;
            }
        }

        MoveWindow(
            CurrentSection->DialogHandle,
            windowRect.left, windowRect.top,
            windowRect.right - windowRect.left, windowRect.bottom - windowRect.top,
            TRUE
            );
    }

    //PhGetWindowRect(GetDlgItem(PhMipWindow, IDC_PINWINDOW), &windowRect);
    //MapWindowPoints(NULL, PhMipWindow, (POINT *)&rect, 2);
}

VOID PhMipBeginChildControlPin(
    VOID
    )
{
    PhPinMiniInformation(MiniInfoChildControlPinType, 1, 0, 0, NULL, NULL);
}

VOID PhMipEndChildControlPin(
    VOID
    )
{
    PhPinMiniInformation(MiniInfoChildControlPinType, -1, MIP_UNPIN_CHILD_CONTROL_DELAY, 0, NULL, NULL);
    PostMessage(PhMipWindow, WM_MOUSEMOVE, 0, 0); // Re-evaluate hover pin
}

VOID PhMipRefresh(
    VOID
    )
{
    if (!SystemInformer_GetUpdateAutomatically())
        return;

    if (PhMipPinned)
        SystemInformer_Refresh();

    PhMipRequestUpdate(FALSE);
}

VOID PhMipToggleRefreshAutomatically(
    VOID
    )
{
    if (PhMipFloatingBallAnchor)
    {
        // F6 pauses this attachment only; reopening it starts a live view again.
        PhMipFloatingBallRefreshAutomatically = !PhMipFloatingBallRefreshAutomatically;
        if (PhMipFloatingBallRefreshAutomatically && SystemInformer_GetUpdateAutomatically())
        {
            PhMipRequestUpdate(TRUE);
            PhMipRequestFreshFloatingBallSample();
        }
        return;
    }

    PhMipRefreshAutomatically ^= MIP_REFRESH_AUTOMATICALLY_FLAG(PhMipPinned);
    PhSetIntegerSetting(SETTING_MINI_INFO_WINDOW_REFRESH_AUTOMATICALLY, PhMipRefreshAutomatically);
}

VOID PhMipSetPinned(
    _In_ BOOLEAN Pinned,
    _In_ BOOLEAN Update
    )
{
    if (Pinned && Update && PhMipFloatingBallAnchor)
    {
        // Explicit pinning makes this an independent panel. Temporary modal
        // guards pass Update = FALSE and keep their attachment.
        PhpMipEndFloatingBallAttachment();
    }

    if (Update)
    {
        PhSetWindowStyle(PhMipContainerWindow, WS_DLGFRAME | WS_SYSMENU, Pinned ? (WS_DLGFRAME | WS_SYSMENU) : 0);
        PhSetWindowFrameChanged(PhMipContainerWindow);
    }

    PhMipPinned = Pinned;

    PhNfNotifyMiniInfoPinned(Pinned);
}

VOID PhMipShowSectionMenu(
    VOID
    )
{
    PPH_EMENU menu;
    ULONG i;
    PPH_MINIINFO_SECTION section;
    PPH_EMENU_ITEM menuItem;
    POINT point;
    RECT sectionRect;

    if (!SectionList)
        return;

    PhMipBeginChildControlPin();
    menu = PhCreateEMenu();

    for (i = 0; i < SectionList->Count; i++)
    {
        section = SectionList->Items[i];
        menuItem = PhCreateEMenuItem(
            (section == CurrentSection ? (PH_EMENU_CHECKED | PH_EMENU_RADIOCHECK) : 0),
            0,
            PhLocalizeString(PH_AUTO_T(PH_STRING, PhCreateString2(&section->Name))->Buffer),
            NULL,
            section
            );
        PhInsertEMenuItem(menu, menuItem, ULONG_MAX);
    }

    if (PhMipFloatingBallAnchor && PhGetWindowRect(GetDlgItem(PhMipWindow, IDC_SECTION), &sectionRect))
    {
        point.x = sectionRect.left;
        point.y = sectionRect.bottom;
    }
    else
        PhGetCursorPos(&point);
    menuItem = PhShowEMenu(menu, PhMipWindow, PH_EMENU_SHOW_LEFTRIGHT,
        PH_ALIGN_LEFT | PH_ALIGN_TOP, point.x, point.y);

    if (menuItem)
    {
        PhMipChangeSection(menuItem->Context);
    }

    PhDestroyEMenu(menu);
    PhMipEndChildControlPin();
}

PPH_EMENU PhpMipCreateMenu(
    VOID
    )
{
    PPH_EMENU menu;
    PPH_EMENU_ITEM menuItem;

    menu = PhCreateEMenu();
    menuItem = PhCreateEMenuItem(0, 0, PhLocalizeString(L"&Opacity"), NULL, NULL);
    PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, ID_OPACITY_10, L"10%", NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, ID_OPACITY_20, L"20%", NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, ID_OPACITY_30, L"30%", NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, ID_OPACITY_40, L"40%", NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, ID_OPACITY_50, L"50%", NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, ID_OPACITY_60, L"60%", NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, ID_OPACITY_70, L"70%", NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, ID_OPACITY_80, L"80%", NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, ID_OPACITY_90, L"90%", NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, ID_OPACITY_OPAQUE, PhLocalizeString(L"Opaque"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, menuItem, ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, ID_MINIINFO_REFRESH, PhLocalizeString(L"&Refresh\bF5"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, ID_MINIINFO_REFRESHAUTOMATICALLY, PhLocalizeString(L"Refresh a&utomatically\bF6"), NULL, NULL), ULONG_MAX);

    if (!SystemInformer_GetUpdateAutomatically())
        PhSetFlagsEMenuItem(menu, ID_MINIINFO_REFRESH, PH_EMENU_DISABLED, PH_EMENU_DISABLED);

    return menu;
}

VOID PhMipShowOptionsMenu(
    VOID
    )
{
    PPH_EMENU menu;
    PPH_EMENU_ITEM menuItem;
    ULONG id;
    RECT rect;

    PhMipBeginChildControlPin();

    // Menu

    menu = PhpMipCreateMenu();

    // Opacity

    id = PH_OPACITY_TO_ID(PhGetIntegerSetting(SETTING_MINI_INFO_WINDOW_OPACITY));

    if (menuItem = PhFindEMenuItem(menu, PH_EMENU_FIND_DESCEND, NULL, id))
        menuItem->Flags |= PH_EMENU_CHECKED | PH_EMENU_RADIOCHECK;

    // Refresh Automatically

    if (PhMipGetRefreshAutomatically())
        PhSetFlagsEMenuItem(menu, ID_MINIINFO_REFRESHAUTOMATICALLY, PH_EMENU_CHECKED, PH_EMENU_CHECKED);

    // Show the menu.

    PhGetWindowRect(GetDlgItem(PhMipWindow, IDC_OPTIONS), &rect);
    menuItem = PhShowEMenu(menu, PhMipWindow, PH_EMENU_SHOW_LEFTRIGHT,
        PH_ALIGN_LEFT | PH_ALIGN_BOTTOM, rect.left, rect.top);

    if (menuItem)
    {
        switch (menuItem->Id)
        {
        case ID_OPACITY_10:
        case ID_OPACITY_20:
        case ID_OPACITY_30:
        case ID_OPACITY_40:
        case ID_OPACITY_50:
        case ID_OPACITY_60:
        case ID_OPACITY_70:
        case ID_OPACITY_80:
        case ID_OPACITY_90:
        case ID_OPACITY_OPAQUE:
            {
                ULONG opacity;

                opacity = PH_ID_TO_OPACITY(menuItem->Id);
                PhSetIntegerSetting(SETTING_MINI_INFO_WINDOW_OPACITY, opacity);
                if (PhMipFloatingBallAnchor)
                    PhpMipPrepareFloatingBallAppearance(FALSE);
                else
                    PhSetWindowOpacity(PhMipContainerWindow, opacity);
            }
            break;
        case ID_MINIINFO_REFRESH:
            PhMipRefresh();
            break;
        case ID_MINIINFO_REFRESHAUTOMATICALLY:
            PhMipToggleRefreshAutomatically();
            break;
        }
    }

    PhDestroyEMenu(menu);
    PhMipEndChildControlPin();
}

LRESULT CALLBACK PhMipSectionControlHookWndProc(
    _In_ HWND WindowHandle,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
    WNDPROC oldWndProc;

    if (!(oldWndProc = PhGetWindowContext(WindowHandle, 0xF)))
        return DefWindowProc(WindowHandle, uMsg, wParam, lParam);

    switch (uMsg)
    {
    case WM_DESTROY:
        {
            PhSetWindowProcedure(WindowHandle, oldWndProc);
            PhRemoveWindowContext(WindowHandle, 0xF);
            PhMipSectionTextStyle = 0;
        }
        break;
    case WM_GETDLGCODE:
        if (PhMipFloatingBallAnchor)
        {
            PMSG message = (PMSG)lParam;
            LRESULT code = CallWindowProc(oldWndProc, WindowHandle, uMsg, wParam, lParam) & ~DLGC_STATIC;

            if (message && (message->message == WM_KEYDOWN || message->message == WM_CHAR) &&
                (message->wParam == VK_RETURN || message->wParam == VK_SPACE || message->wParam == VK_DOWN))
            {
                code |= DLGC_WANTMESSAGE;
            }
            return code;
        }
        break;
    case WM_KEYDOWN:
        if (PhMipFloatingBallAnchor && (wParam == VK_RETURN || wParam == VK_SPACE || wParam == VK_DOWN))
        {
            if (!(lParam & (1UL << 30)))
            {
                SendMessage(WindowHandle, WM_CHANGEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEFOCUS), 0);
                PhMipShowSectionMenu();
            }
            return 0;
        }
        break;
    case WM_CHAR:
        if (PhMipFloatingBallAnchor && (wParam == VK_RETURN || wParam == VK_SPACE))
            return 0;
        break;
    case WM_LBUTTONDOWN:
        if (PhMipFloatingBallAnchor)
            SetFocus(WindowHandle);
        break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        if (PhMipFloatingBallAnchor)
            InvalidateRect(WindowHandle, NULL, FALSE);
        break;
    case WM_UPDATEUISTATE:
        {
            LRESULT result = CallWindowProc(oldWndProc, WindowHandle, uMsg, wParam, lParam);

            if (PhMipFloatingBallAnchor)
                InvalidateRect(WindowHandle, NULL, FALSE);
            return result;
        }
    case WM_SETCURSOR:
        {
            PhSetCursor(PhLoadCursor(NULL, IDC_HAND));
        }
        return TRUE;
    }

    return CallWindowProc(oldWndProc, WindowHandle, uMsg, wParam, lParam);
}

typedef enum _PH_MIP_GRAPH_ROW_KIND
{
    MipGraphRowMiniInfoCpu,
    MipGraphRowMiniInfoCommit,
    MipGraphRowMiniInfoPhysical,
    MipGraphRowMiniInfoIo,
    MaxMipGraphRowKind
} PH_MIP_GRAPH_ROW_KIND;

typedef struct _PH_MIP_GRAPH_ROW_NODE
{
    PH_TREENEW_NODE Node;

    PH_MIP_GRAPH_ROW_KIND Kind;
    PH_STRINGREF Title;

    PH_GRAPH_STATE GraphState;
    FLOAT LabelYFunctionParameter;
    PPH_STRING TooltipText;
} PH_MIP_GRAPH_ROW_NODE, *PPH_MIP_GRAPH_ROW_NODE;

typedef struct _PH_MIP_GRAPH_ROW_DEFINITION
{
    PH_MIP_GRAPH_ROW_KIND Kind;
    PH_STRINGREF Title;
} PH_MIP_GRAPH_ROW_DEFINITION, *PPH_MIP_GRAPH_ROW_DEFINITION;

typedef struct _PH_MIP_GRAPHS_SECTION
{
    PPH_MINIINFO_LIST_SECTION ListSection;

    HWND DialogHandle;
    HWND TreeNewHandle;
    PH_LAYOUT_MANAGER LayoutManager;

    PPH_LIST NodeList;

    HDC GraphContext;
    HBITMAP GraphBitmap;
    HBITMAP GraphOldBitmap;
    PVOID GraphBits;
    LONG GraphContextWidth;
    LONG GraphContextHeight;
} PH_MIP_GRAPHS_SECTION, *PPH_MIP_GRAPHS_SECTION;

static VOID PhMipGraphsEnsureGraphContext(
    _In_ PPH_MIP_GRAPHS_SECTION GraphsSection,
    _In_ HDC ReferenceHdc,
    _In_ LONG Width,
    _In_ LONG Height
    );

static VOID PhMipGraphsDeleteGraphContext(
    _Inout_ PPH_MIP_GRAPHS_SECTION GraphsSection
    );

static VOID PhMipGraphsInvalidateStates(
    _In_ PPH_MIP_GRAPHS_SECTION GraphsSection
    );

static PPH_MIP_GRAPH_ROW_NODE PhMipGraphsCreateRowNode(
    _In_ const PH_MIP_GRAPH_ROW_DEFINITION* Definition
    );

static VOID PhMipGraphsInitializeRows(
    _Inout_ PPH_MIP_GRAPHS_SECTION GraphsSection
    );

static VOID PhMipGraphsDrawFadeOut(
    _Inout_ PVOID Bits,
    _In_ LONG Width,
    _In_ LONG Height,
    _In_ COLORREF BackColor,
    _In_ LONG FadeOutWidth
    );

#ifdef PH_MIP_GRAPHS_FILL_AVAILABLE_ROW_HEIGHT
static VOID PhMipGraphsUpdateRowHeight(
    _In_ PPH_MIP_GRAPHS_SECTION GraphsSection
    );
#endif

static BOOLEAN PhMipGraphsTreeNewCallback(
    _In_ HWND WindowHandle,
    _In_ PH_TREENEW_MESSAGE Message,
    _In_opt_ PVOID Parameter1,
    _In_opt_ PVOID Parameter2,
    _In_opt_ PVOID Context
    );

static VOID PhpMipLayoutListControl(_In_ PPH_MINIINFO_LIST_SECTION ListSection)
{
    RECT rect;

    if (PhMipFloatingBallAnchor && GetClientRect(ListSection->DialogHandle, &rect))
    {
        SetWindowPos(ListSection->TreeNewHandle, NULL, 0, 0, rect.right, rect.bottom,
            SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    else
    {
        PhLayoutManagerLayout(&ListSection->LayoutManager);
    }
}

static VOID PhpMipRefreshListAppearance(_In_ PPH_MINIINFO_LIST_SECTION ListSection)
{
    HWND tree = ListSection->TreeNewHandle;
    HWND scroll = NULL;
    ULONG_PTR originalEdge;

    if (!tree || !IsWindow(tree))
        return;

    // Preserve the control's own style, including changes made by a section plugin.
    originalEdge = (ULONG_PTR)PhGetWindowContext(tree, (ULONG)'mied');
    if (PhMipFloatingBallAnchor && !originalEdge)
    {
        PhSetWindowContext(tree, (ULONG)'mied', (PVOID)((GetWindowLongPtr(tree, GWL_EXSTYLE) & WS_EX_CLIENTEDGE) | 1));
        PhSetWindowExStyle(tree, WS_EX_CLIENTEDGE, 0);
        PhSetWindowFrameChanged(tree);
    }
    else if (!PhMipFloatingBallAnchor && originalEdge)
    {
        PhRemoveWindowContext(tree, (ULONG)'mied');
        PhSetWindowExStyle(tree, WS_EX_CLIENTEDGE, (ULONG)originalEdge & WS_EX_CLIENTEDGE);
        PhSetWindowFrameChanged(tree);
    }

    TreeNew_SetRedraw(tree, FALSE);
    while ((scroll = FindWindowEx(tree, scroll, PH_SCROLLNEW_CLASSNAME, NULL)) != NULL)
        ScrollNew_SetCompact(scroll, PhMipFloatingBallAnchor != NULL);
    PhLayoutManagerUpdate(&ListSection->LayoutManager, PhGetWindowDpi(ListSection->DialogHandle));
    PhpMipLayoutListControl(ListSection);
    if (ListSection->Callback == PhMipGraphsListSectionCallback)
        PhMipGraphsUpdateRowHeight((PPH_MIP_GRAPHS_SECTION)ListSection->Context);
    else
        TreeNew_SetRowHeight(tree, PhMipCalculateRowHeight(ListSection->DialogHandle));
    TreeNew_AutoSizeColumn(tree, MIP_SINGLE_COLUMN_ID, TN_AUTOSIZE_REMAINING_SPACE);
    TreeNew_SetRedraw(tree, TRUE);
    InvalidateRect(tree, NULL, FALSE);
}

static VOID PhpMipRefreshListAppearances(VOID)
{
    if (!SectionList)
        return;
    for (ULONG i = 0; i < SectionList->Count; i++)
    {
        PPH_MINIINFO_SECTION section = SectionList->Items[i];

        if (section->Callback == PhMipListSectionCallback && section->DialogHandle)
            PhpMipRefreshListAppearance(section->Context);
    }
}

PPH_MINIINFO_LIST_SECTION PhMipCreateListSection(
    _In_ PCWSTR Name,
    _In_ ULONG Flags,
    _In_ PPH_MINIINFO_LIST_SECTION Template
    )
{
    PPH_MINIINFO_LIST_SECTION listSection;
    PH_MINIINFO_SECTION section;

    listSection = PhAllocateZero(sizeof(PH_MINIINFO_LIST_SECTION));
    listSection->Context = Template->Context;
    listSection->Callback = Template->Callback;

    memset(&section, 0, sizeof(PH_MINIINFO_SECTION));
    PhInitializeStringRefLongHint(&section.Name, Name);
    section.Flags = PH_MINIINFO_SECTION_NO_UPPER_MARGINS;
    section.Callback = PhMipListSectionCallback;
    section.Context = listSection;
    listSection->Section = PhMipCreateSection(&section);

    return listSection;
}

PPH_MINIINFO_LIST_SECTION PhMipCreateInternalListSection(
    _In_ PCWSTR Name,
    _In_ ULONG Flags,
    _In_ PPH_MINIINFO_LIST_SECTION_CALLBACK Callback
    )
{
    PH_MINIINFO_LIST_SECTION listSection;

    memset(&listSection, 0, sizeof(PH_MINIINFO_LIST_SECTION));
    listSection.Callback = Callback;

    return PhMipCreateListSection(Name, Flags, &listSection);
}

static BOOLEAN PhMipIsInternalListSection(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection
    )
{
    return ListSection->Callback == PhMipCpuListSectionCallback ||
        ListSection->Callback == PhMipCommitListSectionCallback ||
        ListSection->Callback == PhMipPhysicalListSectionCallback ||
        ListSection->Callback == PhMipIoListSectionCallback ||
        ListSection->Callback == PhMipGraphsListSectionCallback;
}

static VOID PhMipClearInactiveInternalListSection(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection,
    _In_ BOOLEAN Hidden
    )
{
    HANDLE selectedProcessId;
    LARGE_INTEGER selectedCreateTime;

    if (!PhMipIsInternalListSection(ListSection) || ListSection->SuspendUpdate != 0)
        return;
    if (!Hidden && ListSection->Section == CurrentSection &&
        PhMipContainerWindow && IsWindowVisible(PhMipContainerWindow))
        return;
    // 历史图表使用自己的固定行，不持有进程分组
    if (ListSection->Callback == PhMipGraphsListSectionCallback)
        return;
    if (!ListSection->ProcessGroupList && !ListSection->NodeList->Count)
        return;
    if (PhMipDeferUpdateIfWindowThreadMismatch(ListSection->TreeNewHandle))
        return;

    selectedProcessId = ListSection->SelectedRepresentativeProcessId;
    selectedCreateTime = ListSection->SelectedRepresentativeCreateTime;
    PhMipClearListSection(ListSection);
    if (ListSection->TreeNewHandle)
        TreeNew_NodesStructured(ListSection->TreeNewHandle);
    // 清空隐藏行时保留实例身份，切回页面后仍按 PID 和创建时间恢复选择
    ListSection->SelectedRepresentativeProcessId = selectedProcessId;
    ListSection->SelectedRepresentativeCreateTime = selectedCreateTime;
}

_Function_class_(PH_MINIINFO_SECTION_CALLBACK)
BOOLEAN PhMipListSectionCallback(
    _In_ PPH_MINIINFO_SECTION Section,
    _In_ PH_MINIINFO_SECTION_MESSAGE Message,
    _In_ PVOID Parameter1,
    _In_ PVOID Parameter2
    )
{
    PPH_MINIINFO_LIST_SECTION listSection = Section->Context;

    switch (Message)
    {
    case MiniInfoCreate:
        {
            listSection->NodeList = PhCreateList(2);
            listSection->Callback(listSection, MiListSectionCreate, NULL, NULL);
        }
        break;
    case MiniInfoDestroy:
        {
            listSection->Callback(listSection, MiListSectionDestroy, NULL, NULL);

            PhMipClearListSection(listSection);
            PhDereferenceObject(listSection->NodeList);
            PhFree(listSection);
        }
        break;
    case MiniInfoTick:
        if (listSection->SuspendUpdate == 0)
        {
            if (PhMipIsInternalListSection(listSection) &&
                (Section != CurrentSection || !PhMipContainerWindow || !IsWindowVisible(PhMipContainerWindow)))
            {
                // 未显示的内置页面无需重复枚举、分组、排序或更新标题
                PhMipClearInactiveInternalListSection(listSection, FALSE);
            }
            else
            {
                PhMipTickListSection(listSection);
            }
        }
        break;
    case MiniInfoSectionChanging:
        PhMipClearInactiveInternalListSection(listSection, FALSE);
        break;
    case MiniInfoShowing:
        {
            listSection->Callback(listSection, MiListSectionShowing, Parameter1, Parameter2);

            if (!Parameter1) // Showing
            {
                if (PhMipIsInternalListSection(listSection))
                {
                    // 隐藏通知可能先于窗口可见标志更新，以通知本身为准
                    PhMipClearInactiveInternalListSection(listSection, TRUE);
                    break;
                }

                // We don't want to hold process item references while the mini info window
                // is hidden.
                if (PhMipDeferUpdateIfWindowThreadMismatch(listSection->TreeNewHandle))
                    break;

                PhMipClearListSection(listSection);

                if (listSection->TreeNewHandle)
                {
                    TreeNew_NodesStructured(listSection->TreeNewHandle);
                }
            }
        }
        break;
    case MiniInfoCreateDialog:
        {
            PPH_MINIINFO_CREATE_DIALOG createDialog = Parameter1;

            createDialog->Instance = PhInstanceHandle;
            createDialog->Template = MAKEINTRESOURCE(IDD_MINIINFO_LIST);
            createDialog->DialogProc = PhMipListSectionDialogProc;
            createDialog->Parameter = listSection;
        }
        return TRUE;
    }

    return FALSE;
}

INT_PTR CALLBACK PhMipListSectionDialogProc(
    _In_ HWND hwndDlg,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
    PPH_MINIINFO_LIST_SECTION listSection;

    if (uMsg == WM_INITDIALOG)
    {
        listSection = (PPH_MINIINFO_LIST_SECTION)lParam;
        PhSetWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT, listSection);
    }
    else
    {
        listSection = PhGetWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT);
    }

    if (!listSection)
        return FALSE;

    switch (uMsg)
    {
    case WM_INITDIALOG:
        {
            PPH_LAYOUT_ITEM layoutItem;

            listSection->DialogHandle = hwndDlg;
            listSection->TreeNewHandle = GetDlgItem(hwndDlg, IDC_LIST);

            PhInitializeLayoutManager(&listSection->LayoutManager, hwndDlg);
            layoutItem = PhAddLayoutItem(&listSection->LayoutManager, listSection->TreeNewHandle, NULL, PH_ANCHOR_ALL);

            // Use negative margins to maximize our use of the window area.
            layoutItem->Margin.left = -1;
            layoutItem->Margin.top = -1;
            layoutItem->Margin.right = -1;

            PhSetControlTheme(listSection->TreeNewHandle, L"explorer");
            TreeNew_SetRedraw(listSection->TreeNewHandle, FALSE);
            TreeNew_SetCallback(listSection->TreeNewHandle, PhMipListSectionTreeNewCallback, listSection);
            TreeNew_SetRowHeight(listSection->TreeNewHandle, PhMipCalculateRowHeight(hwndDlg));
            PhAddTreeNewColumnEx2(listSection->TreeNewHandle, MIP_SINGLE_COLUMN_ID, TRUE, PhLocalizeString(L"Process"), 1, PH_ALIGN_LEFT, 0, 0, TN_COLUMN_FLAG_CUSTOMDRAW);
            TreeNew_SetRedraw(listSection->TreeNewHandle, TRUE);

            listSection->Callback(listSection, MiListSectionDialogCreated, hwndDlg, NULL);
            PhpMipRefreshListAppearance(listSection);
            PhMipTickListSection(listSection);
        }
        break;
    case WM_DESTROY:
        {
            PhRemoveWindowContext(listSection->TreeNewHandle, (ULONG)'mied');
            PhRemoveWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT);

            PhDeleteLayoutManager(&listSection->LayoutManager);

            listSection->TreeNewHandle = NULL;
            listSection->DialogHandle = NULL;
        }
        break;
    case WM_DPICHANGED:
        {
            PhLayoutManagerUpdate(&listSection->LayoutManager, LOWORD(wParam));
            PhpMipLayoutListControl(listSection);
        }
        break;
    case WM_SIZE:
        {
            // Suspend redraw across the resize so the stale-row-height scrollbar update from
            // PhLayoutManagerLayout (which sends the TreeNew a synchronous WM_SIZE before the
            // fill row height is recomputed) is coalesced with the corrected update below.
            // Without this the vertical scrollbar visibly flashes on/off during each resize tick.
            if (PhMipDeferUpdateIfWindowThreadMismatch(listSection->TreeNewHandle))
                break;

            if (listSection->TreeNewHandle)
                TreeNew_SetRedraw(listSection->TreeNewHandle, FALSE);

            PhpMipLayoutListControl(listSection);

#ifdef PH_MIP_GRAPHS_FILL_AVAILABLE_ROW_HEIGHT
            if (listSection->Callback == PhMipGraphsListSectionCallback)
                PhMipGraphsUpdateRowHeight((PPH_MIP_GRAPHS_SECTION)listSection->Context);
#endif

            if (listSection->TreeNewHandle)
                TreeNew_AutoSizeColumn(listSection->TreeNewHandle, MIP_SINGLE_COLUMN_ID, TN_AUTOSIZE_REMAINING_SPACE);

            if (listSection->TreeNewHandle)
                TreeNew_SetRedraw(listSection->TreeNewHandle, TRUE);
        }
        break;
    }

    return FALSE;
}

VOID PhMipListSectionSortFunction(
    _In_ PPH_LIST List,
    _In_opt_ PVOID Context
    )
{
    PPH_MINIINFO_LIST_SECTION listSection = Context;
    PH_MINIINFO_LIST_SECTION_SORT_LIST sortList;

    if (!listSection)
        return;

    sortList.List = List;
    listSection->Callback(listSection, MiListSectionSortProcessList, &sortList, NULL);
}

VOID PhMipTickListSection(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection
    )
{
    ULONG i;
    PPH_MIP_GROUP_NODE node;
    PH_MINIINFO_LIST_SECTION_ASSIGN_SORT_DATA assignSortData;

    if (PhMipDeferUpdateIfWindowThreadMismatch(ListSection->TreeNewHandle))
        return;

    // Graphs owns fixed history rows and does not consume process-group nodes
    if (ListSection->Callback == PhMipGraphsListSectionCallback)
    {
        ListSection->Callback(ListSection, MiListSectionTick, NULL, NULL);
        return;
    }

    PhMipClearListSection(ListSection);

    ListSection->ProcessGroupList = PhCreateProcessGroupList(
        PhMipListSectionSortFunction,
        ListSection,
        PhGetProcessGrouping() ? ULONG_MAX : MIP_MAX_PROCESS_GROUPS,
        0
        );

    if (!ListSection->ProcessGroupList)
        return;

    for (i = 0; i < ListSection->ProcessGroupList->Count; i++)
    {
        node = PhMipAddGroupNode(ListSection, ListSection->ProcessGroupList->Items[i]);

        if (node->RepresentativeProcessId == ListSection->SelectedRepresentativeProcessId &&
            node->RepresentativeCreateTime.QuadPart == ListSection->SelectedRepresentativeCreateTime.QuadPart)
        {
            node->Node.Selected = TRUE;
        }

        assignSortData.ProcessGroup = node->ProcessGroup;
        assignSortData.SortData = &node->SortData;
        ListSection->Callback(ListSection, MiListSectionAssignSortData, &assignSortData, NULL);
    }

    if (ListSection->TreeNewHandle)
    {
        TreeNew_NodesStructured(ListSection->TreeNewHandle);
        TreeNew_AutoSizeColumn(ListSection->TreeNewHandle, MIP_SINGLE_COLUMN_ID, TN_AUTOSIZE_REMAINING_SPACE);
    }

    ListSection->Callback(ListSection, MiListSectionTick, NULL, NULL);
}

VOID PhMipClearListSection(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection
    )
{
    if (ListSection->ProcessGroupList)
    {
        PhFreeProcessGroupList(ListSection->ProcessGroupList);
        ListSection->ProcessGroupList = NULL;
    }

    for (ULONG i = 0; i < ListSection->NodeList->Count; i++)
        PhMipDestroyGroupNode(ListSection->NodeList->Items[i]);

    PhClearList(ListSection->NodeList);
}

LONG PhMipCalculateRowHeight(
    _In_ HWND WindowHandle
    )
{
    LONG iconHeight;
    LONG titleAndSubtitleHeight;
    LONG dpiValue;

    dpiValue = PhGetWindowDpi(WindowHandle);

    if (PhMipFloatingBallAnchor)
    {
        LONG textHeight = PhMipFloatingBallFont ? PhMipFloatingBallFontHeight : CurrentParameters.FontHeight;
        LONG valueHeight = PhMipFloatingBallValueFont ? PhMipFloatingBallValueLineHeight : textHeight;

        return max(PhScaleToDisplay(48, dpiValue),
            max(textHeight, valueHeight) + textHeight + PhScaleToDisplay(8, dpiValue) * 2 +
            max(PhScaleToDisplay(4, dpiValue), 1));
    }

    iconHeight = PhScaleToDisplay(MIP_ICON_PADDING + MIP_CELL_PADDING, dpiValue) + PhGetSystemMetrics(SM_CXICON, dpiValue);
    titleAndSubtitleHeight =
        PhScaleToDisplay(MIP_CELL_PADDING, dpiValue) * 2 + CurrentParameters.FontHeight + PhScaleToDisplay(MIP_INNER_PADDING, dpiValue) + CurrentParameters.FontHeight;

    return max(iconHeight, titleAndSubtitleHeight);
}

PPH_MIP_GROUP_NODE PhMipAddGroupNode(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection,
    _In_ PPH_PROCESS_GROUP ProcessGroup
    )
{
    PPH_MIP_GROUP_NODE node;

    node = PhAllocate(sizeof(PH_MIP_GROUP_NODE));
    memset(node, 0, sizeof(PH_MIP_GROUP_NODE));

    PhInitializeTreeNewNode(&node->Node);
    node->ProcessGroup = ProcessGroup;
    node->RepresentativeProcessId = ProcessGroup->Representative->ProcessId;
    node->RepresentativeCreateTime = ProcessGroup->Representative->CreateTime;
    node->RepresentativeIsHung = ProcessGroup->WindowHandle && IsHungAppWindow(ProcessGroup->WindowHandle);

    if (node->RepresentativeIsHung)
    {
        // Make sure this is a real hung window, not a ghost window.
        if (PhHungWindowFromGhostWindow(ProcessGroup->WindowHandle))
            node->RepresentativeIsHung = FALSE;
    }

    if (FlagOn(ProcessGroup->Representative->State, PH_PROCESS_ITEM_REMOVED))
    {
        node->RepresentativeIsTerminated = TRUE;
    }

    PhAddItemList(ListSection->NodeList, node);

    return node;
}

VOID PhMipDestroyGroupNode(
    _In_ PPH_MIP_GROUP_NODE Node
    )
{
    PhClearReference(&Node->TooltipText);
    PhFree(Node);
}

VOID PhMipClearListSectionSelection(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection
    )
{
    ULONG i;
    BOOLEAN selectionChanged = FALSE;

    ListSection->SelectedRepresentativeProcessId = NULL;
    ListSection->SelectedRepresentativeCreateTime.QuadPart = 0;

    for (i = 0; i < ListSection->NodeList->Count; i++)
    {
        PPH_MIP_GROUP_NODE node;

        node = ListSection->NodeList->Items[i];

        if (node->Node.Selected)
        {
            node->Node.Selected = FALSE;
            selectionChanged = TRUE;
        }
    }

    if (selectionChanged && ListSection->TreeNewHandle)
        TreeNew_NodesStructured(ListSection->TreeNewHandle);
}

static BOOLEAN PhpMipIsSharedHostDisplayGroup(
    _In_ PPH_PROCESS_GROUP ProcessGroup
    )
{
    return ProcessGroup->Processes->Count > 1 && ProcessGroup->ApplicationKey &&
        PhStartsWithString2(ProcessGroup->ApplicationKey, L"host-image:", TRUE);
}

BOOLEAN PhMipListSectionTreeNewCallback(
    _In_ HWND WindowHandle,
    _In_ PH_TREENEW_MESSAGE Message,
    _In_opt_ PVOID Parameter1,
    _In_opt_ PVOID Parameter2,
    _In_opt_ PVOID Context
    )
{
    PPH_MINIINFO_LIST_SECTION listSection = Context;

    switch (Message)
    {
    case TreeNewGetChildren:
        {
            PPH_TREENEW_GET_CHILDREN getChildren = Parameter1;
            PH_MINIINFO_LIST_SECTION_SORT_LIST sortList;

            if (!getChildren->Node)
            {
                getChildren->Children = (PPH_TREENEW_NODE *)listSection->NodeList->Items;
                getChildren->NumberOfChildren = min(listSection->NodeList->Count, MIP_MAX_PROCESS_GROUPS);

                sortList.List = listSection->NodeList;
                listSection->Callback(listSection, MiListSectionSortGroupList, &sortList, NULL);
            }
        }
        return TRUE;
    case TreeNewIsLeaf:
        {
            PPH_TREENEW_IS_LEAF isLeaf = Parameter1;
            isLeaf->IsLeaf = TRUE;
        }
        return TRUE;
    case TreeNewGetNodeColor:
        if (PhMipFloatingBallAnchor)
        {
            PPH_TREENEW_GET_NODE_COLOR color = Parameter1;
            PH_MIP_FLOATING_COLORS colors;

            PhpMipGetFloatingBallColors(&colors);
            color->BackColor = colors.Background;
            color->ForeColor = colors.Text;
            return TRUE;
        }
        break;
    case TreeNewCustomDraw:
        {
            PPH_TREENEW_CUSTOM_DRAW customDraw = Parameter1;
            PPH_MIP_GROUP_NODE node = (PPH_MIP_GROUP_NODE)customDraw->Node;
            PPH_PROCESS_ITEM processItem = node->ProcessGroup->Representative;
            HDC hdc = customDraw->Dc;
            RECT rect = customDraw->CellRect;
            ULONG baseTextFlags = DT_NOPREFIX | DT_VCENTER | DT_SINGLELINE;
            HICON icon;
            COLORREF originalTextColor;
            RECT topRect;
            RECT bottomRect;
            PH_MINIINFO_LIST_SECTION_GET_USAGE_TEXT getUsageText;
            ULONG usageTextTopWidth = 0;
            ULONG usageTextBottomWidth = 0;
            PH_MINIINFO_LIST_SECTION_GET_TITLE_TEXT getTitleText;
            LONG dpiValue;
            LONG width;
            LONG height;
            LONG iconPadding;
            LONG cellPadding;
            LONG fontHeight;
            LONG valueHeight;
            COLORREF metricColor = 0;
            BOOLEAN attached = PhMipFloatingBallAnchor != NULL;
            PH_MIP_FLOATING_COLORS colors = { 0 };
            INT savedDc = SaveDC(hdc);

            if (!savedDc)
                return FALSE;

            dpiValue = PhGetWindowDpi(WindowHandle);
            fontHeight = attached && PhMipFloatingBallFont ? PhMipFloatingBallFontHeight : CurrentParameters.FontHeight;
            valueHeight = attached && PhMipFloatingBallValueFont ? PhMipFloatingBallValueLineHeight : fontHeight;
            width = attached ? PhScaleToDisplay(MIP_FLOATING_BALL_ICON_SIZE, dpiValue) : PhGetSystemMetrics(SM_CXICON, dpiValue);
            height = attached ? width : PhGetSystemMetrics(SM_CYICON, dpiValue);
            // Share the card's inset and content padding so icon/graph starts
            // and numeric right edges line up across the detail pages.
            iconPadding = attached ? PhScaleToDisplay(MIP_FLOATING_BALL_CARD_INSET, dpiValue) +
                PhScaleToDisplay(MIP_FLOATING_BALL_CONTENT_PADDING, dpiValue) : PhScaleToDisplay(MIP_ICON_PADDING, dpiValue);
            cellPadding = attached ? iconPadding : PhScaleToDisplay(MIP_CELL_PADDING, dpiValue);
            if (attached)
            {
                RECT card = rect;

                PhpMipGetFloatingBallColors(&colors);
                if (listSection->Callback == PhMipCpuListSectionCallback)
                    metricColor = colors.Cpu;
                else if (listSection->Callback == PhMipCommitListSectionCallback ||
                    listSection->Callback == PhMipPhysicalListSectionCallback)
                    metricColor = colors.Memory;
                else if (listSection->Callback == PhMipIoListSectionCallback)
                    metricColor = colors.Io;
                else
                    metricColor = colors.Accent;
                SetDCBrushColor(hdc, colors.Background);
                FillRect(hdc, &card, PhGetStockBrush(DC_BRUSH));
                InflateRect(&card, -PhScaleToDisplay(MIP_FLOATING_BALL_CARD_INSET, dpiValue), -PhScaleToDisplay(2, dpiValue));
                if (node->Node.Selected)
                {
                    SelectBrush(hdc, PhGetStockBrush(DC_BRUSH));
                    SelectPen(hdc, GetStockObject(GetFocus() == WindowHandle ? DC_PEN : NULL_PEN));
                    SetDCPenColor(hdc, colors.HighContrast ? GetSysColor(COLOR_HIGHLIGHTTEXT) : colors.Accent);
                    SetDCBrushColor(hdc, colors.HighContrast ? GetSysColor(COLOR_HIGHLIGHT) :
                        PhpMipBlendColor(colors.Background, colors.Accent, 24));
                    if (colors.HighContrast)
                    {
                        Rectangle(hdc, card.left, card.top, card.right, card.bottom);
                    }
                    else
                    {
                        RECT indicator = card;

                        RoundRect(hdc, card.left, card.top, card.right, card.bottom,
                            PhScaleToDisplay(8, dpiValue), PhScaleToDisplay(8, dpiValue));
                        indicator.top += PhScaleToDisplay(8, dpiValue);
                        indicator.bottom -= PhScaleToDisplay(8, dpiValue);
                        indicator.right = indicator.left + max(PhScaleToDisplay(2, dpiValue), 1);
                        SetDCBrushColor(hdc, colors.Accent);
                        FillRect(hdc, &indicator, PhGetStockBrush(DC_BRUSH));
                    }
                }
                else
                {
                    // Quiet separators replace a border and shaded card around every process.
                    RECT separator = rect;

                    separator.left += iconPadding + width + PhScaleToDisplay(MIP_FLOATING_BALL_ICON_GAP, dpiValue);
                    separator.right -= cellPadding;
                    separator.top = separator.bottom - max(PhScaleToDisplay(1, dpiValue), 1);
                    SetDCBrushColor(hdc, colors.HighContrast ? colors.Border :
                        PhpMipBlendColor(colors.Background, colors.Text, 16));
                    FillRect(hdc, &separator, PhGetStockBrush(DC_BRUSH));
                }
                SetTextColor(hdc, colors.HighContrast && node->Node.Selected ? GetSysColor(COLOR_HIGHLIGHTTEXT) : colors.Text);
                SetBkMode(hdc, TRANSPARENT);
            }

            rect.left += iconPadding;
            rect.top += attached ? PhScaleToDisplay(8, dpiValue) : iconPadding;
            rect.right -= cellPadding;
            rect.bottom -= attached ? PhScaleToDisplay(8, dpiValue) : cellPadding;

            icon = PhGetImageListIcon(processItem->LargeIconIndex, TRUE);
            DrawIconEx(hdc, rect.left, attached ? rect.top + max((rect.bottom - rect.top - height) / 2, 0) : rect.top,
                icon, width, height, 0, NULL, DI_NORMAL);
            DestroyIcon(icon);

            rect.left += attached ? width + PhScaleToDisplay(MIP_FLOATING_BALL_ICON_GAP, dpiValue) :
                (cellPadding - iconPadding) + width + cellPadding;
            rect.top += cellPadding - iconPadding;
            SelectFont(hdc, attached && PhMipFloatingBallFont ? PhMipFloatingBallFont : CurrentParameters.Font);

            // This color changes depending on whether the node is selected, etc.
            originalTextColor = GetTextColor(hdc);

            // Usage text

            topRect = rect;
            topRect.bottom = topRect.top + max(fontHeight, valueHeight);
            bottomRect = rect;
            bottomRect.top = bottomRect.bottom - fontHeight;

            getUsageText.ProcessGroup = node->ProcessGroup;
            getUsageText.SortData = &node->SortData;
            getUsageText.Line1 = NULL;
            getUsageText.Line2 = NULL;
            getUsageText.Line1Color = attached && !node->Node.Selected ? metricColor : originalTextColor;
            getUsageText.Line2Color = attached && !node->Node.Selected ? colors.SecondaryText : originalTextColor;

            if (listSection->Callback(listSection, MiListSectionGetUsageText, &getUsageText, NULL))
            {
                PH_STRINGREF text;
                RECT textRect;
                SIZE textSize;

                if (attached)
                {
                    if (colors.HighContrast && node->Node.Selected)
                    {
                        getUsageText.Line1Color = originalTextColor;
                        getUsageText.Line2Color = originalTextColor;
                    }
                    else if (getUsageText.Line2Color == GetSysColor(COLOR_GRAYTEXT))
                    {
                        getUsageText.Line2Color = node->Node.Selected ? originalTextColor : colors.SecondaryText;
                    }
                }

                // Top
                if (attached && PhMipFloatingBallValueFont)
                    SelectFont(hdc, PhMipFloatingBallValueFont);
                text = PhGetStringRef(getUsageText.Line1);
                GetTextExtentPoint32(hdc, text.Buffer, (ULONG)text.Length / sizeof(WCHAR), &textSize);
                usageTextTopWidth = attached ? min(textSize.cx, max((rect.right - rect.left) / 2, 0)) : textSize.cx;
                textRect = topRect;
                if (attached)
                    PhpMipAlignFloatingBallTextRect(&textRect, TRUE);
                textRect.left = textRect.right - usageTextTopWidth;
                SetTextColor(hdc, getUsageText.Line1Color);
                DrawText(hdc, text.Buffer, (ULONG)text.Length / sizeof(WCHAR), &textRect,
                    baseTextFlags | DT_RIGHT | (attached ? DT_END_ELLIPSIS : 0));
                PhClearReference(&getUsageText.Line1);

                // Bottom
                SelectFont(hdc, attached && PhMipFloatingBallFont ? PhMipFloatingBallFont : CurrentParameters.Font);
                text = PhGetStringRef(getUsageText.Line2);
                GetTextExtentPoint32(hdc, text.Buffer, (ULONG)text.Length / sizeof(WCHAR), &textSize);
                usageTextBottomWidth = attached ? min(textSize.cx, max((rect.right - rect.left) / 2, 0)) : textSize.cx;
                textRect = bottomRect;
                textRect.left = textRect.right - usageTextBottomWidth;
                SetTextColor(hdc, getUsageText.Line2Color);
                DrawText(hdc, text.Buffer, (ULONG)text.Length / sizeof(WCHAR), &textRect,
                    baseTextFlags | DT_RIGHT | (attached ? DT_END_ELLIPSIS : 0));
                PhClearReference(&getUsageText.Line2);
            }

            // Title, subtitle

            getTitleText.ProcessGroup = node->ProcessGroup;
            getTitleText.SortData = &node->SortData;

            if (!PhIsNullOrEmptyString(node->ProcessGroup->ApplicationName))
                PhSetReference(&getTitleText.Title, node->ProcessGroup->ApplicationName);
            else if (!PhIsNullOrEmptyString(processItem->VersionInfo.FileDescription))
                PhSetReference(&getTitleText.Title, processItem->VersionInfo.FileDescription);
            else
                PhSetReference(&getTitleText.Title, processItem->ProcessName);

            if (node->ProcessGroup->Processes->Count == 1)
            {
                PhSetReference(&getTitleText.Subtitle, processItem->ProcessName);
            }
            else
            {
                getTitleText.Subtitle = PhFormatString(
                    PhLocalizeString(L"%s (%u processes)"),
                    processItem->ProcessName->Buffer,
                    node->ProcessGroup->Processes->Count
                    );
            }

            getTitleText.TitleColor = originalTextColor;
            getTitleText.SubtitleColor = attached ?
                (node->Node.Selected ? originalTextColor : colors.SecondaryText) : GetSysColor(COLOR_GRAYTEXT);

            // Special text for hung windows
            if (node->RepresentativeIsHung)
            {
                static CONST PH_STRINGREF hungPrefix = PH_STRINGREF_INIT(L"(Not responding) ");
                PH_STRINGREF displayPrefix = PhLocalizeStringRef(&hungPrefix);

                PhMoveReference(&getTitleText.Title, PhConcatStringRef2(&displayPrefix, &getTitleText.Title->sr));
                getTitleText.TitleColor = RGB(0xff, 0x00, 0x00);
            }

            if (node->RepresentativeIsTerminated)
            {
                static CONST PH_STRINGREF terminatedPrefix = PH_STRINGREF_INIT(L"(Terminated) ");
                PH_STRINGREF displayPrefix = PhLocalizeStringRef(&terminatedPrefix);

                PhMoveReference(&getTitleText.Title, PhConcatStringRef2(&displayPrefix, &getTitleText.Title->sr));
                getTitleText.TitleColor = RGB(0xA9, 0xA9, 0xA9);
            }

            listSection->Callback(listSection, MiListSectionGetTitleText, &getTitleText, NULL);

            if (attached && colors.HighContrast)
            {
                getTitleText.TitleColor = originalTextColor;
                getTitleText.SubtitleColor = originalTextColor;
            }

            if (!PhIsNullOrEmptyString(getTitleText.Title))
            {
                RECT textRect;

                textRect = topRect;
                if (attached)
                    PhpMipAlignFloatingBallTextRect(&textRect, FALSE);
                textRect.right -= usageTextTopWidth + (attached ? PhScaleToDisplay(8, dpiValue) : MIP_INNER_PADDING);
                textRect.right = max(textRect.right, textRect.left);
                SelectFont(hdc, attached && PhMipFloatingBallFont ? PhMipFloatingBallFont : CurrentParameters.Font);
                SetTextColor(hdc, getTitleText.TitleColor);
                DrawText(
                    hdc,
                    getTitleText.Title->Buffer,
                    (ULONG)getTitleText.Title->Length / sizeof(WCHAR),
                    &textRect,
                    baseTextFlags | DT_END_ELLIPSIS
                    );
            }

            if (!PhIsNullOrEmptyString(getTitleText.Subtitle))
            {
                RECT textRect;

                textRect = bottomRect;
                textRect.right -= usageTextBottomWidth + (attached ? PhScaleToDisplay(8, dpiValue) : MIP_INNER_PADDING);
                textRect.right = max(textRect.right, textRect.left);
                SelectFont(hdc, attached && PhMipFloatingBallFont ? PhMipFloatingBallFont : CurrentParameters.Font);
                SetTextColor(hdc, getTitleText.SubtitleColor);
                DrawText(
                    hdc,
                    getTitleText.Subtitle->Buffer,
                    (ULONG)getTitleText.Subtitle->Length / sizeof(WCHAR),
                    &textRect,
                    baseTextFlags | DT_END_ELLIPSIS
                    );
            }

            PhClearReference(&getTitleText.Title);
            PhClearReference(&getTitleText.Subtitle);
            if (savedDc) RestoreDC(hdc, savedDc);
        }
        return TRUE;
    case TreeNewGetCellTooltip:
        {
            PPH_TREENEW_GET_CELL_TOOLTIP getCellTooltip = Parameter1;
            PPH_MIP_GROUP_NODE node = (PPH_MIP_GROUP_NODE)getCellTooltip->Node;

            // This is useless most of the time because the tooltip doesn't display unless the window is active.
            // TODO: Find a way to make the tooltip display all the time.

            if (!node->TooltipText)
                node->TooltipText = PhMipGetGroupNodeTooltip(listSection, node);

            if (!PhIsNullOrEmptyString(node->TooltipText))
            {
                getCellTooltip->Text = node->TooltipText->sr;
                getCellTooltip->Unfolding = FALSE;
                getCellTooltip->MaximumWidth = ULONG_MAX;
            }
            else
            {
                return FALSE;
            }
        }
        return TRUE;
    case TreeNewSelectionChanged:
        {
            ULONG i;
            PPH_MIP_GROUP_NODE node;

            listSection->SelectedRepresentativeProcessId = NULL;
            listSection->SelectedRepresentativeCreateTime.QuadPart = 0;

            for (i = 0; i < listSection->NodeList->Count; i++)
            {
                node = listSection->NodeList->Items[i];

                if (node->Node.Selected)
                {
                    listSection->SelectedRepresentativeProcessId = node->RepresentativeProcessId;
                    listSection->SelectedRepresentativeCreateTime = node->RepresentativeCreateTime;
                    break;
                }
            }
        }
        break;
    case TreeNewKeyDown:
        {
            PPH_TREENEW_KEY_EVENT keyEvent = Parameter1;

            // A held graph activation key can arrive here after switching pages.
            if (keyEvent->VirtualKey == VK_RETURN && (keyEvent->Data & (1UL << 30)))
            {
                keyEvent->Handled = TRUE;
                break;
            }

            listSection->SuspendUpdate++;

            switch (keyEvent->VirtualKey)
            {
            case VK_DELETE:
                {
                    PPH_MIP_GROUP_NODE node;
                    PPH_PROCESS_ITEM processItem;
                    BOOLEAN focusMini = TRUE;

                    // Keep the popup alive without changing the user's manual pin preference.
                    PhMipBeginChildControlPin();

                    if (node = PhMipGetSelectedGroupNode(listSection))
                    {
                        // A display-only host group has no representative action target
                        if (PhpMipIsSharedHostDisplayGroup(node->ProcessGroup))
                        {
                            focusMini = FALSE;
                            PhMipHandleListSectionCommand(listSection, node->ProcessGroup, ID_PROCESS_GOTOPROCESS);
                        }
                        else
                        {
                            processItem = node->ProcessGroup->Representative;

                            PhReferenceObject(processItem);
                            PhUiTerminateProcesses(listSection->DialogHandle, &processItem, 1);
                            PhDereferenceObject(processItem);
                        }
                    }

                    if (focusMini)
                        SetFocus(listSection->TreeNewHandle);
                    //SystemInformer_Refresh();
                    //PostMessage(PhMipWindow, MIP_MSG_UPDATE, 0, 0);

                    PhMipEndChildControlPin();
                }
                break;
            case VK_RETURN:
                {
                    PPH_MIP_GROUP_NODE node;

                    // Keep the popup alive without changing the user's manual pin preference.
                    PhMipBeginChildControlPin();

                    if (node = PhMipGetSelectedGroupNode(listSection))
                    {
                        if (!PhGetKeyState(VK_CONTROL))
                        {
                            PhMipHandleListSectionCommand(listSection, node->ProcessGroup, ID_PROCESS_GOTOPROCESS);
                        }
                        else
                        {
                            if (node->ProcessGroup->Representative->FileName)
                            {
                                PhShellExecuteUserString(
                                    listSection->DialogHandle,
                                    SETTING_FILE_BROWSE_EXECUTABLE,
                                    node->ProcessGroup->Representative->FileName->Buffer,
                                    FALSE,
                                    L"Make sure the Explorer executable file is present."
                                    );
                            }
                        }
                    }

                    SetFocus(listSection->TreeNewHandle);
                    //SystemInformer_Refresh();
                    //PostMessage(PhMipWindow, MIP_MSG_UPDATE, 0, 0);

                    PhMipEndChildControlPin();
                }
                break;
            }

            listSection->SuspendUpdate--;
        }
        return TRUE;
    case TreeNewLeftClick:
        {
            PPH_TREENEW_MOUSE_EVENT mouseEvent = Parameter1;

            if (mouseEvent && !mouseEvent->Node)
            {
                PhMipClearListSectionSelection(listSection);
            }
        }
        break;
    case TreeNewLeftDoubleClick:
        {
            PPH_TREENEW_MOUSE_EVENT mouseEvent = Parameter1;
            PPH_MIP_GROUP_NODE node = (PPH_MIP_GROUP_NODE)mouseEvent->Node;

            if (node)
            {
                listSection->SuspendUpdate++;
                PhMipHandleListSectionCommand(listSection, node->ProcessGroup, ID_PROCESS_GOTOPROCESS);
                listSection->SuspendUpdate--;
            }
        }
        break;
    case TreeNewContextMenu:
        {
            PPH_TREENEW_CONTEXT_MENU contextMenu = Parameter1;

            // Prevent the node list from being updated (otherwise any nodes we're using might be destroyed while we're
            // in a modal message loop).
            listSection->SuspendUpdate++;
            PhMipBeginChildControlPin();
            PhMipShowListSectionContextMenu(listSection, contextMenu);
            PhMipEndChildControlPin();
            listSection->SuspendUpdate--;
        }
        break;
    }

    return FALSE;
}

PPH_STRING PhMipGetGroupNodeTooltip(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection,
    _In_ PPH_MIP_GROUP_NODE Node
    )
{
    PH_STRING_BUILDER sb;

    PhInitializeStringBuilder(&sb, 100);

    // TODO

    return PhFinalStringBuilderString(&sb);
}

PPH_MIP_GROUP_NODE PhMipGetSelectedGroupNode(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection
    )
{
    ULONG i;
    PPH_MIP_GROUP_NODE node;

    for (i = 0; i < ListSection->NodeList->Count; i++)
    {
        node = ListSection->NodeList->Items[i];

        if (node->Node.Selected)
            return node;
    }

    return NULL;
}

VOID PhMipShowListSectionContextMenu(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection,
    _In_ PPH_TREENEW_CONTEXT_MENU ContextMenu
    )
{
    PPH_MIP_GROUP_NODE selectedNode;
    PPH_EMENU menu;
    PPH_EMENU_ITEM item;
    PH_MINIINFO_LIST_SECTION_MENU_INFORMATION menuInfo;
    PH_PLUGIN_MENU_INFORMATION pluginMenuInfo;
    BOOLEAN sharedHostDisplayGroup;

    selectedNode = PhMipGetSelectedGroupNode(ListSection);

    if (!selectedNode)
        return;

    sharedHostDisplayGroup = PhpMipIsSharedHostDisplayGroup(selectedNode->ProcessGroup);
    menu = PhCreateEMenu();
    if (!sharedHostDisplayGroup)
    {
        // TODO: If there are multiple processes, then create submenus for each process.
        PhAddMiniProcessMenuItems(menu, ListSection->SelectedRepresentativeProcessId);
        PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);
    }
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, ID_PROCESS_GOTOPROCESS, PhLocalizeString(L"&Go to process"), NULL, NULL), ULONG_MAX);
    PhSetFlagsEMenuItem(menu, ID_PROCESS_GOTOPROCESS, PH_EMENU_DEFAULT, PH_EMENU_DEFAULT);

    if (selectedNode->ProcessGroup->Processes->Count != 1)
    {
        if (item = PhFindEMenuItem(menu, 0, NULL, ID_PROCESS_GOTOPROCESS))
                    PhModifyEMenuItem(item, PH_EMENU_MODIFY_TEXT, 0, (PWSTR)PhLocalizeString(L"&Go to processes"), NULL);
    }

    memset(&menuInfo, 0, sizeof(PH_MINIINFO_LIST_SECTION_MENU_INFORMATION));
    menuInfo.ProcessGroup = selectedNode->ProcessGroup;
    menuInfo.SortData = &selectedNode->SortData;
    menuInfo.ContextMenu = ContextMenu;
    if (!sharedHostDisplayGroup)
        ListSection->Callback(ListSection, MiListSectionInitializeContextMenu, &menuInfo, NULL);

    if (PhPluginsEnabled && !sharedHostDisplayGroup)
    {
        PhPluginInitializeMenuInfo(&pluginMenuInfo, menu, ListSection->DialogHandle, 0);
        pluginMenuInfo.Menu = menu;
        pluginMenuInfo.OwnerWindow = PhMipWindow;
        pluginMenuInfo.u.MiListSection.SectionName = &ListSection->Section->Name;
        pluginMenuInfo.u.MiListSection.ProcessGroup = selectedNode->ProcessGroup;

        PhInvokeCallback(PhGetGeneralCallback(GeneralCallbackMiListSectionMenuInitializing), &pluginMenuInfo);
    }

    item = PhShowEMenu(
        menu,
        PhMipWindow,
        PH_EMENU_SHOW_LEFTRIGHT,
        PH_ALIGN_LEFT | PH_ALIGN_TOP,
        ContextMenu->Location.x,
        ContextMenu->Location.y
        );

    if (item)
    {
        BOOLEAN handled = FALSE;

        if (!handled && PhPluginsEnabled && !sharedHostDisplayGroup)
            handled = PhPluginTriggerEMenuItem(&pluginMenuInfo, item);

        if (!handled && !sharedHostDisplayGroup)
        {
            menuInfo.SelectedItem = item;
            handled = ListSection->Callback(ListSection, MiListSectionHandleContextMenu, &menuInfo, NULL);
        }

        if (!handled && !sharedHostDisplayGroup)
            PhHandleMiniProcessMenuItem(item);

        if (!handled)
            PhMipHandleListSectionCommand(ListSection, selectedNode->ProcessGroup, item->Id);
    }

    PhDestroyEMenu(menu);
}

VOID PhMipHandleListSectionCommand(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection,
    _In_ PPH_PROCESS_GROUP ProcessGroup,
    _In_ ULONG Id
    )
{
    switch (Id)
    {
    case ID_PROCESS_GOTOPROCESS:
        {
            PPH_LIST nodes;
            ULONG i;
            BOOLEAN invalid;

            nodes = PhCreateList(ProcessGroup->Processes->Count);

            for (i = 0; i < ProcessGroup->Processes->Count; i++)
            {
                PPH_PROCESS_ITEM processItem = ProcessGroup->Processes->Items[i];
                PPH_PROCESS_NODE node;

                // Retained group members must not select a new process that reused a PID
                if ((node = PhFindProcessNode(processItem->ProcessId)) && node->ProcessItem == processItem)
                    PhAddItemList(nodes, node);
            }

            invalid = ProcessGroup->Processes->Count == 1 && nodes->Count == 0;

            PhPinMiniInformation(MiniInfoIconPinType, -1, 0, 0, NULL, NULL);
            PhPinMiniInformation(MiniInfoActivePinType, -1, 0, 0, NULL, NULL);
            PhPinMiniInformation(MiniInfoHoverPinType, -1, 0, 0, NULL, NULL);

            SystemInformer_ToggleVisible(TRUE);
            SystemInformer_SelectTabPage(0);
            PhSelectAndEnsureVisibleProcessNodes((PPH_PROCESS_NODE*)nodes->Items, nodes->Count);
            PhDereferenceObject(nodes);

            if (invalid)
            {
                PhShowStatus(PhMainWndHandle, PhLocalizeString(L"The process does not exist."), STATUS_INVALID_CID, 0);
            }
        }
        break;
    }
}

_Function_class_(PH_MINIINFO_LIST_SECTION_CALLBACK)
BOOLEAN PhMipCpuListSectionCallback(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection,
    _In_ PH_MINIINFO_LIST_SECTION_MESSAGE Message,
    _In_opt_ PVOID Parameter1,
    _In_opt_ PVOID Parameter2
    )
{
    switch (Message)
    {
    case MiListSectionTick:
        {
            PH_FORMAT format[3];

            // CPU    %.2f%%
            PhInitFormatS(&format[0], PhLocalizeString(L"CPU    "));
            PhInitFormatF(&format[1], (PhCpuUserUsage + PhCpuKernelUsage) * 100, PhMaxPrecisionUnit);
            PhInitFormatC(&format[2], L'%');

            ListSection->Section->Parameters->SetSectionText(ListSection->Section,
                PH_AUTO(PhFormat(format, RTL_NUMBER_OF(format), 16)));
        }
        break;
    case MiListSectionSortProcessList:
        {
            PPH_MINIINFO_LIST_SECTION_SORT_LIST sortList = Parameter1;

            if (!sortList)
                break;

            qsort(sortList->List->Items, sortList->List->Count,
                sizeof(PPH_PROCESS_NODE), PhMipCpuListSectionProcessCompareFunction);
        }
        return TRUE;
    case MiListSectionAssignSortData:
        {
            PPH_MINIINFO_LIST_SECTION_ASSIGN_SORT_DATA assignSortData = Parameter1;
            PPH_LIST processes;
            FLOAT cpuUsage;
            ULONG i;

            if (!assignSortData)
                break;

            processes = assignSortData->ProcessGroup->Processes;
            cpuUsage = 0;

            for (i = 0; i < processes->Count; i++)
                cpuUsage += ((PPH_PROCESS_ITEM)processes->Items[i])->CpuUsage;

            *(PFLOAT)assignSortData->SortData->UserData = cpuUsage;
        }
        return TRUE;
    case MiListSectionSortGroupList:
        {
            PPH_MINIINFO_LIST_SECTION_SORT_LIST sortList = Parameter1;

            if (!sortList)
                break;

            qsort(sortList->List->Items, sortList->List->Count,
                sizeof(PPH_MINIINFO_LIST_SECTION_SORT_DATA), PhMipCpuListSectionNodeCompareFunction);
        }
        return TRUE;
    case MiListSectionGetUsageText:
        {
            PPH_MINIINFO_LIST_SECTION_GET_USAGE_TEXT getUsageText = Parameter1;
            PPH_LIST processes;
            FLOAT cpuUsage;
            PPH_STRING cpuUsageText;
            PH_FORMAT format[3];

            if (!getUsageText)
                break;

            processes = getUsageText->ProcessGroup->Processes;
            cpuUsage = *(PFLOAT)getUsageText->SortData->UserData * 100;

            if (cpuUsage >= PhMaxPrecisionLimit)
            {
                // %.2f%%
                PhInitFormatF(&format[0], cpuUsage, PhMaxPrecisionUnit);
                PhInitFormatC(&format[1], L'%');

                cpuUsageText = PhFormat(format, 2, 16);
            }
            else if (cpuUsage != 0)
            {
                PhInitFormatS(&format[0], L"< ");
                PhInitFormatF(&format[1], cpuUsage, PhMaxPrecisionUnit);
                PhInitFormatC(&format[2], L'%');

                cpuUsageText = PhFormat(format, 3, 16);
            }
            else
                cpuUsageText = NULL;

            PhMoveReference(&getUsageText->Line1, cpuUsageText);
        }
        return TRUE;
    }

    return FALSE;
}

int __cdecl PhMipCpuListSectionProcessCompareFunction(
    _In_ const void *elem1,
    _In_ const void *elem2
    )
{
    int result;
    PPH_PROCESS_NODE node1 = *(PPH_PROCESS_NODE *)elem1;
    PPH_PROCESS_NODE node2 = *(PPH_PROCESS_NODE *)elem2;

    result = singlecmp(node2->ProcessItem->CpuUsage, node1->ProcessItem->CpuUsage);

    if (result == 0)
        result = uint64cmp(node2->ProcessItem->UserTime.QuadPart, node1->ProcessItem->UserTime.QuadPart);

    return result;
}

int __cdecl PhMipCpuListSectionNodeCompareFunction(
    _In_ const void *elem1,
    _In_ const void *elem2
    )
{
    PPH_MINIINFO_LIST_SECTION_SORT_DATA data1 = *(PPH_MINIINFO_LIST_SECTION_SORT_DATA *)elem1;
    PPH_MINIINFO_LIST_SECTION_SORT_DATA data2 = *(PPH_MINIINFO_LIST_SECTION_SORT_DATA *)elem2;

    return singlecmp(*(PFLOAT)data2->UserData, *(PFLOAT)data1->UserData);
}

_Function_class_(PH_MINIINFO_LIST_SECTION_CALLBACK)
BOOLEAN PhMipCommitListSectionCallback(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection,
    _In_ PH_MINIINFO_LIST_SECTION_MESSAGE Message,
    _In_opt_ PVOID Parameter1,
    _In_opt_ PVOID Parameter2
    )
{
    switch (Message)
    {
    case MiListSectionTick:
        {
            FLOAT commitFraction = (FLOAT)PhPerfInformation.CommittedPages / PhPerfInformation.CommitLimit;
            PH_FORMAT format[5];

            PhInitFormatS(&format[0], PhLocalizeString(L"Commit    "));
            PhInitFormatSize(&format[1], UInt32x32To64(PhPerfInformation.CommittedPages, PAGE_SIZE));
            PhInitFormatS(&format[2], L" (");
            PhInitFormatF(&format[3], commitFraction * 100, PhMaxPrecisionUnit);
            PhInitFormatS(&format[4], L"%)");

            ListSection->Section->Parameters->SetSectionText(ListSection->Section,
                PH_AUTO(PhFormat(format, RTL_NUMBER_OF(format), 96)));
        }
        break;
    case MiListSectionSortProcessList:
        {
            PPH_MINIINFO_LIST_SECTION_SORT_LIST sortList = Parameter1;

            if (!sortList)
                break;

            qsort(sortList->List->Items, sortList->List->Count,
                sizeof(PPH_PROCESS_NODE), PhMipCommitListSectionProcessCompareFunction);
        }
        return TRUE;
    case MiListSectionAssignSortData:
        {
            PPH_MINIINFO_LIST_SECTION_ASSIGN_SORT_DATA assignSortData = Parameter1;
            PPH_LIST processes;
            ULONG64 privateBytes;
            ULONG i;

            if (!assignSortData)
                break;

            processes = assignSortData->ProcessGroup->Processes;
            privateBytes = 0;

            for (i = 0; i < processes->Count; i++)
                privateBytes += ((PPH_PROCESS_ITEM)processes->Items[i])->VmCounters.PagefileUsage;

            *(PULONG64)assignSortData->SortData->UserData = privateBytes;
        }
        return TRUE;
    case MiListSectionSortGroupList:
        {
            PPH_MINIINFO_LIST_SECTION_SORT_LIST sortList = Parameter1;

            if (!sortList)
                break;

            qsort(sortList->List->Items, sortList->List->Count,
                sizeof(PPH_MINIINFO_LIST_SECTION_SORT_DATA), PhMipCommitListSectionNodeCompareFunction);
        }
        return TRUE;
    case MiListSectionGetUsageText:
        {
            PPH_MINIINFO_LIST_SECTION_GET_USAGE_TEXT getUsageText = Parameter1;
            PPH_LIST processes;
            ULONG64 privateBytes;

            if (!getUsageText)
                break;

            processes = getUsageText->ProcessGroup->Processes;
            privateBytes = *(PULONG64)getUsageText->SortData->UserData;

            PhMoveReference(&getUsageText->Line1, PhFormatSize(privateBytes, ULONG_MAX));
            PhMoveReference(&getUsageText->Line2, PhCreateString(PhLocalizeString(L"Private bytes")));
            getUsageText->Line2Color = GetSysColor(COLOR_GRAYTEXT);
        }
        return TRUE;
    }

    return FALSE;
}

int __cdecl PhMipCommitListSectionProcessCompareFunction(
    _In_ const void *elem1,
    _In_ const void *elem2
    )
{
    PPH_PROCESS_NODE node1 = *(PPH_PROCESS_NODE *)elem1;
    PPH_PROCESS_NODE node2 = *(PPH_PROCESS_NODE *)elem2;

    return uintptrcmp(node2->ProcessItem->VmCounters.PagefileUsage, node1->ProcessItem->VmCounters.PagefileUsage);
}

int __cdecl PhMipCommitListSectionNodeCompareFunction(
    _In_ const void *elem1,
    _In_ const void *elem2
    )
{
    PPH_MINIINFO_LIST_SECTION_SORT_DATA data1 = *(PPH_MINIINFO_LIST_SECTION_SORT_DATA *)elem1;
    PPH_MINIINFO_LIST_SECTION_SORT_DATA data2 = *(PPH_MINIINFO_LIST_SECTION_SORT_DATA *)elem2;

    return uint64cmp(*(PULONG64)data2->UserData, *(PULONG64)data1->UserData);
}

_Function_class_(PH_MINIINFO_LIST_SECTION_CALLBACK)
BOOLEAN PhMipPhysicalListSectionCallback(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection,
    _In_ PH_MINIINFO_LIST_SECTION_MESSAGE Message,
    _In_opt_ PVOID Parameter1,
    _In_opt_ PVOID Parameter2
    )
{
    switch (Message)
    {
    case MiListSectionTick:
        {
            ULONG_PTR physicalUsage = PhSystemBasicInformation.NumberOfPhysicalPages - PhPerfInformation.AvailablePages;
            FLOAT physicalFraction = (FLOAT)physicalUsage / PhSystemBasicInformation.NumberOfPhysicalPages;
            FLOAT physicalPercent = physicalFraction * 100;
            PH_FORMAT format[5];

            PhInitFormatS(&format[0], PhLocalizeString(L"Physical    "));
            PhInitFormatSize(&format[1], UInt32x32To64(physicalUsage, PAGE_SIZE));
            PhInitFormatS(&format[2], L" (");
            PhInitFormatF(&format[3], physicalPercent, PhMaxPrecisionUnit);
            PhInitFormatS(&format[4], L"%)");

            ListSection->Section->Parameters->SetSectionText(ListSection->Section,
                PH_AUTO(PhFormat(format, RTL_NUMBER_OF(format), 96)));
        }
        break;
    case MiListSectionSortProcessList:
        {
            PPH_MINIINFO_LIST_SECTION_SORT_LIST sortList = Parameter1;

            if (!sortList)
                break;

            qsort(sortList->List->Items, sortList->List->Count,
                sizeof(PPH_PROCESS_NODE), PhMipPhysicalListSectionProcessCompareFunction);
        }
        return TRUE;
    case MiListSectionAssignSortData:
        {
            PPH_MINIINFO_LIST_SECTION_ASSIGN_SORT_DATA assignSortData = Parameter1;
            PPH_LIST processes;
            ULONG64 workingSet;
            ULONG i;

            if (!assignSortData)
                break;

            processes = assignSortData->ProcessGroup->Processes;
            workingSet = 0;

            for (i = 0; i < processes->Count; i++)
                workingSet += ((PPH_PROCESS_ITEM)processes->Items[i])->VmCounters.WorkingSetSize;

            *(PULONG64)assignSortData->SortData->UserData = workingSet;
        }
        return TRUE;
    case MiListSectionSortGroupList:
        {
            PPH_MINIINFO_LIST_SECTION_SORT_LIST sortList = Parameter1;

            if (!sortList)
                break;

            qsort(sortList->List->Items, sortList->List->Count,
                sizeof(PPH_MINIINFO_LIST_SECTION_SORT_DATA), PhMipPhysicalListSectionNodeCompareFunction);
        }
        return TRUE;
    case MiListSectionGetUsageText:
        {
            PPH_MINIINFO_LIST_SECTION_GET_USAGE_TEXT getUsageText = Parameter1;
            PPH_LIST processes;
            ULONG64 privateBytes;

            if (!getUsageText)
                break;

            processes = getUsageText->ProcessGroup->Processes;
            privateBytes = *(PULONG64)getUsageText->SortData->UserData;

            PhMoveReference(&getUsageText->Line1, PhFormatSize(privateBytes, ULONG_MAX));
            PhMoveReference(&getUsageText->Line2, PhCreateString(PhLocalizeString(L"Working set")));
            getUsageText->Line2Color = GetSysColor(COLOR_GRAYTEXT);
        }
        return TRUE;
    }

    return FALSE;
}

int __cdecl PhMipPhysicalListSectionProcessCompareFunction(
    _In_ const void *elem1,
    _In_ const void *elem2
    )
{
    PPH_PROCESS_NODE node1 = *(PPH_PROCESS_NODE *)elem1;
    PPH_PROCESS_NODE node2 = *(PPH_PROCESS_NODE *)elem2;

    return uintptrcmp(node2->ProcessItem->VmCounters.WorkingSetSize, node1->ProcessItem->VmCounters.WorkingSetSize);
}

int __cdecl PhMipPhysicalListSectionNodeCompareFunction(
    _In_ const void *elem1,
    _In_ const void *elem2
    )
{
    PPH_MINIINFO_LIST_SECTION_SORT_DATA data1 = *(PPH_MINIINFO_LIST_SECTION_SORT_DATA *)elem1;
    PPH_MINIINFO_LIST_SECTION_SORT_DATA data2 = *(PPH_MINIINFO_LIST_SECTION_SORT_DATA *)elem2;

    return uint64cmp(*(PULONG64)data2->UserData, *(PULONG64)data1->UserData);
}

_Function_class_(PH_MINIINFO_LIST_SECTION_CALLBACK)
BOOLEAN PhMipIoListSectionCallback(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection,
    _In_ PH_MINIINFO_LIST_SECTION_MESSAGE Message,
    _In_opt_ PVOID Parameter1,
    _In_opt_ PVOID Parameter2
    )
{
    switch (Message)
    {
    case MiListSectionTick:
        {
            PH_FORMAT format[6];

            PhInitFormatS(&format[0], PhLocalizeString(L"I/O    R: "));
            PhInitFormatSizeWithPrecision(&format[1], PhIoReadDelta.Delta, 0);
            PhInitFormatS(&format[2], PhLocalizeString(L"  W: "));
            PhInitFormatSizeWithPrecision(&format[3], PhIoWriteDelta.Delta, 0);
            PhInitFormatS(&format[4], PhLocalizeString(L"  O: "));
            PhInitFormatSizeWithPrecision(&format[5], PhIoOtherDelta.Delta, 0);

            ListSection->Section->Parameters->SetSectionText(ListSection->Section,
                PH_AUTO(PhFormat(format, RTL_NUMBER_OF(format), 80)));
        }
        break;
    case MiListSectionSortProcessList:
        {
            PPH_MINIINFO_LIST_SECTION_SORT_LIST sortList = Parameter1;

            if (!sortList)
                break;

            qsort(sortList->List->Items, sortList->List->Count,
                sizeof(PPH_PROCESS_NODE), PhMipIoListSectionProcessCompareFunction);
        }
        return TRUE;
    case MiListSectionAssignSortData:
        {
            PPH_MINIINFO_LIST_SECTION_ASSIGN_SORT_DATA assignSortData = Parameter1;
            PPH_LIST processes;
            ULONG64 ioReadOtherDelta;
            ULONG64 ioWriteDelta;
            ULONG i;

            if (!assignSortData)
                break;

            processes = assignSortData->ProcessGroup->Processes;
            ioReadOtherDelta = 0;
            ioWriteDelta = 0;

            for (i = 0; i < processes->Count; i++)
            {
                PPH_PROCESS_ITEM processItem = processes->Items[i];
                ioReadOtherDelta += processItem->IoReadDelta.Delta;
                ioWriteDelta += processItem->IoWriteDelta.Delta;
                ioReadOtherDelta += processItem->IoOtherDelta.Delta;
            }

            assignSortData->SortData->UserData[0] = ioReadOtherDelta;
            assignSortData->SortData->UserData[1] = ioWriteDelta;
        }
        return TRUE;
    case MiListSectionSortGroupList:
        {
            PPH_MINIINFO_LIST_SECTION_SORT_LIST sortList = Parameter1;

            if (!sortList)
                break;

            qsort(sortList->List->Items, sortList->List->Count,
                sizeof(PPH_MINIINFO_LIST_SECTION_SORT_DATA), PhMipIoListSectionNodeCompareFunction);
        }
        return TRUE;
    case MiListSectionGetUsageText:
        {
            PPH_MINIINFO_LIST_SECTION_GET_USAGE_TEXT getUsageText = Parameter1;
            PPH_LIST processes;
            ULONG64 ioReadOtherDelta;
            ULONG64 ioWriteDelta;
            PH_FORMAT format[1];

            if (!getUsageText)
                break;

            processes = getUsageText->ProcessGroup->Processes;
            ioReadOtherDelta = getUsageText->SortData->UserData[0];
            ioWriteDelta = getUsageText->SortData->UserData[1];

            PhInitFormatSize(&format[0], ioReadOtherDelta + ioWriteDelta);
            PhMoveReference(&getUsageText->Line1, PhFormat(format, 1, 16));
        }
        return TRUE;
    }

    return FALSE;
}

int __cdecl PhMipIoListSectionProcessCompareFunction(
    _In_ const void *elem1,
    _In_ const void *elem2
    )
{
    int result;
    PPH_PROCESS_NODE node1 = *(PPH_PROCESS_NODE *)elem1;
    PPH_PROCESS_NODE node2 = *(PPH_PROCESS_NODE *)elem2;
    ULONG64 delta1 = node1->ProcessItem->IoReadDelta.Delta + node1->ProcessItem->IoWriteDelta.Delta + node1->ProcessItem->IoOtherDelta.Delta;
    ULONG64 delta2 = node2->ProcessItem->IoReadDelta.Delta + node2->ProcessItem->IoWriteDelta.Delta + node2->ProcessItem->IoOtherDelta.Delta;
    ULONG64 value1 = node1->ProcessItem->IoReadDelta.Value + node1->ProcessItem->IoWriteDelta.Value + node1->ProcessItem->IoOtherDelta.Value;
    ULONG64 value2 = node2->ProcessItem->IoReadDelta.Value + node2->ProcessItem->IoWriteDelta.Value + node2->ProcessItem->IoOtherDelta.Value;

    result = uint64cmp(delta2, delta1);

    if (result == 0)
        result = uint64cmp(value2, value1);

    return result;
}

int __cdecl PhMipIoListSectionNodeCompareFunction(
    _In_ const void *elem1,
    _In_ const void *elem2
    )
{
    PPH_MINIINFO_LIST_SECTION_SORT_DATA data1 = *(PPH_MINIINFO_LIST_SECTION_SORT_DATA *)elem1;
    PPH_MINIINFO_LIST_SECTION_SORT_DATA data2 = *(PPH_MINIINFO_LIST_SECTION_SORT_DATA *)elem2;

    return uint64cmp(data2->UserData[0] + data2->UserData[1], data1->UserData[0] + data1->UserData[1]);
}

static VOID PhMipGraphsEnsureGraphContext(
    _In_ PPH_MIP_GRAPHS_SECTION GraphsSection,
    _In_ HDC ReferenceHdc,
    _In_ LONG Width,
    _In_ LONG Height
    )
{
    if (GraphsSection->GraphContextWidth == Width && GraphsSection->GraphContextHeight == Height)
        return;

    PhMipGraphsDeleteGraphContext(GraphsSection);
    GraphsSection->GraphContextWidth = Width;
    GraphsSection->GraphContextHeight = Height;

    GraphsSection->GraphContext = CreateCompatibleDC(ReferenceHdc);
    if (!GraphsSection->GraphContext)
        return;

    GraphsSection->GraphBitmap = PhCreateDIBSection(ReferenceHdc, PHBF_DIB, Width, Height, &GraphsSection->GraphBits);
    if (!GraphsSection->GraphBitmap || !GraphsSection->GraphBits)
    {
        PhMipGraphsDeleteGraphContext(GraphsSection);
        return;
    }

    GraphsSection->GraphOldBitmap = SelectBitmap(GraphsSection->GraphContext, GraphsSection->GraphBitmap);
}

static VOID PhMipGraphsDeleteGraphContext(
    _Inout_ PPH_MIP_GRAPHS_SECTION GraphsSection
    )
{
    if (GraphsSection->GraphContext)
    {
        if (GraphsSection->GraphOldBitmap)
        {
            SelectBitmap(GraphsSection->GraphContext, GraphsSection->GraphOldBitmap);
            GraphsSection->GraphOldBitmap = NULL;
        }

        if (GraphsSection->GraphBitmap)
        {
            DeleteBitmap(GraphsSection->GraphBitmap);
            GraphsSection->GraphBitmap = NULL;
        }

        DeleteDC(GraphsSection->GraphContext);
        GraphsSection->GraphContext = NULL;
        GraphsSection->GraphBits = NULL;
    }

    GraphsSection->GraphContextWidth = 0;
    GraphsSection->GraphContextHeight = 0;
}

static VOID PhMipGraphsInvalidateStates(
    _In_ PPH_MIP_GRAPHS_SECTION GraphsSection
    )
{
    for (ULONG i = 0; i < GraphsSection->NodeList->Count; i++)
    {
        PPH_MIP_GRAPH_ROW_NODE node = GraphsSection->NodeList->Items[i];

        node->GraphState.Valid = FALSE;
        node->GraphState.TooltipIndex = ULONG_MAX;

        PhClearReference(&node->TooltipText);
    }
}

static PPH_MIP_GRAPH_ROW_NODE PhMipGraphsCreateRowNode(
    _In_ const PH_MIP_GRAPH_ROW_DEFINITION* Definition
    )
{
    PPH_MIP_GRAPH_ROW_NODE node;

    node = PhAllocateZero(sizeof(PH_MIP_GRAPH_ROW_NODE));
    PhInitializeTreeNewNode(&node->Node);
    PhInitializeGraphState(&node->GraphState);
    node->Kind = Definition->Kind;
    node->Title = PhLocalizeStringRef(&Definition->Title);

    return node;
}

static VOID PhMipGraphsInitializeRows(
    _Inout_ PPH_MIP_GRAPHS_SECTION GraphsSection
    )
{
    static const PH_MIP_GRAPH_ROW_DEFINITION rows[] =
    {
        { MipGraphRowMiniInfoCpu, PH_STRINGREF_INIT(L"CPU") },
        { MipGraphRowMiniInfoCommit, PH_STRINGREF_INIT(L"Commit charge") },
        { MipGraphRowMiniInfoPhysical, PH_STRINGREF_INIT(L"Physical memory") },
        { MipGraphRowMiniInfoIo, PH_STRINGREF_INIT(L"I/O") }
    };

    GraphsSection->NodeList = PhCreateList(RTL_NUMBER_OF(rows));

    for (ULONG i = 0; i < RTL_NUMBER_OF(rows); i++)
        PhAddItemList(GraphsSection->NodeList, PhMipGraphsCreateRowNode(&rows[i]));
}

static VOID PhMipGraphsDrawFadeOut(
    _Inout_ PVOID Bits,
    _In_ LONG Width,
    _In_ LONG Height,
    _In_ COLORREF BackColor,
    _In_ LONG FadeOutWidth
    )
{
    PULONG bits = Bits;
    ULONG backRed;
    ULONG backGreen;
    ULONG backBlue;
    LONG width;

    if (!bits || Width <= 0 || Height <= 0 || FadeOutWidth <= 0)
        return;

    width = min(Width, FadeOutWidth);
    backRed = GetRValue(BackColor);
    backGreen = GetGValue(BackColor);
    backBlue = GetBValue(BackColor);

    for (LONG x = 0; x < width; x++)
    {
        ULONG alpha;

        alpha = 255 - (ULONG)((FLOAT)(x * x) / ((FLOAT)width * width) * 255);

        for (LONG y = 0; y < Height; y++)
        {
            PULONG pixel;
            ULONG color;
            ULONG red;
            ULONG green;
            ULONG blue;

            pixel = &bits[y * Width + x];
            color = *pixel;

            blue = color & 0xff;
            green = (color >> 8) & 0xff;
            red = (color >> 16) & 0xff;

            blue = (backBlue * alpha + blue * (255 - alpha)) / 255;
            green = (backGreen * alpha + green * (255 - alpha)) / 255;
            red = (backRed * alpha + red * (255 - alpha)) / 255;

            *pixel = blue | (green << 8) | (red << 16);
        }
    }
}

#ifdef PH_MIP_GRAPHS_FILL_AVAILABLE_ROW_HEIGHT
static VOID PhMipGraphsUpdateRowHeight(
    _In_ PPH_MIP_GRAPHS_SECTION GraphsSection
    )
{
    RECT clientRect;
    LONG rowHeight;
    LONG minimumRowHeight;

    if (
        !GraphsSection ||
        !GraphsSection->DialogHandle ||
        !GraphsSection->TreeNewHandle ||
        !GraphsSection->NodeList ||
        !GraphsSection->NodeList->Count
        )
    {
        return;
    }

    if (!GetClientRect(GraphsSection->TreeNewHandle, &clientRect))
        return;

    if (PhMipDeferUpdateIfWindowThreadMismatch(GraphsSection->TreeNewHandle))
        return;

    rowHeight = (clientRect.bottom - clientRect.top) / (LONG)GraphsSection->NodeList->Count;
    minimumRowHeight = PhMipCalculateRowHeight(GraphsSection->DialogHandle);
    if (PhMipFloatingBallAnchor)
        minimumRowHeight = max(PhScaleToDisplay(72, PhGetWindowDpi(GraphsSection->DialogHandle)),
            max(PhMipFloatingBallFont ? PhMipFloatingBallFontHeight : (LONG)CurrentParameters.FontHeight,
                PhMipFloatingBallValueFont ? PhMipFloatingBallValueLineHeight : (LONG)CurrentParameters.FontHeight) +
            PhScaleToDisplay(56, PhGetWindowDpi(GraphsSection->DialogHandle)));

    TreeNew_SetRowHeight(GraphsSection->TreeNewHandle, max(rowHeight, minimumRowHeight));
    TreeNew_NodesStructured(GraphsSection->TreeNewHandle);
}
#endif

VOID PhMipGraphsFormatTooltipCpu(
    _Out_ PPH_STRING *TooltipText
    )
{
    PH_FORMAT format[2];

    PhInitFormatF(&format[0], (PhCpuKernelUsage + PhCpuUserUsage) * 100, PhMaxPrecisionUnit);
    PhInitFormatC(&format[1], L'%');
    *TooltipText = PhFormat(format, RTL_NUMBER_OF(format), 32);
}

VOID PhMipGraphsFormatTooltipIo(
    _Out_ PPH_STRING *TooltipText
    )
{
    PH_FORMAT format[4];

    PhInitFormatS(&format[0], PhLocalizeString(L"R+O: "));
    PhInitFormatSizeWithPrecision(&format[1], PhIoReadDelta.Delta + PhIoOtherDelta.Delta, 1);
    PhInitFormatS(&format[2], PhLocalizeString(L"\nW: "));
    PhInitFormatSizeWithPrecision(&format[3], PhIoWriteDelta.Delta, 1);

    *TooltipText = PhFormat(format, RTL_NUMBER_OF(format), 64);
}

VOID PhMipGraphsFormatTooltipCommit(
    _Out_ PPH_STRING *TooltipText
    )
{
    PH_FORMAT format[4];

    PhInitFormatS(&format[0], PhLocalizeString(L"Used: "));
    PhInitFormatSize(&format[1], UInt32x32To64(PhPerfInformation.CommittedPages, PAGE_SIZE));
    PhInitFormatS(&format[2], PhLocalizeString(L"\nLimit: "));
    PhInitFormatSize(&format[3], UInt32x32To64(PhPerfInformation.CommitLimit, PAGE_SIZE));

    *TooltipText = PhFormat(format, RTL_NUMBER_OF(format), 64);
}

VOID PhMipGraphsFormatTooltipPhysical(
    _Out_ PPH_STRING *TooltipText
    )
{
    PH_FORMAT format[4];
    ULONG physicalUsagePages;

    physicalUsagePages = PhSystemBasicInformation.NumberOfPhysicalPages - PhPerfInformation.AvailablePages;

    PhInitFormatS(&format[0], PhLocalizeString(L"Used: "));
    PhInitFormatSize(&format[1], UInt32x32To64(physicalUsagePages, PAGE_SIZE));
    PhInitFormatS(&format[2], PhLocalizeString(L"\nTotal: "));
    PhInitFormatSize(&format[3], UInt32x32To64(PhSystemBasicInformation.NumberOfPhysicalPages, PAGE_SIZE));

    *TooltipText = PhFormat(format, RTL_NUMBER_OF(format), 64);
}

_Function_class_(PH_MINIINFO_LIST_SECTION_CALLBACK)
static BOOLEAN NTAPI PhMipGraphsListSectionCallback(
    _In_ PPH_MINIINFO_LIST_SECTION ListSection,
    _In_ PH_MINIINFO_LIST_SECTION_MESSAGE Message,
    _In_opt_ PVOID Parameter1,
    _In_opt_ PVOID Parameter2
    )
{
    PPH_MIP_GRAPHS_SECTION graphsSection = ListSection->Context;

    switch (Message)
    {
    case MiListSectionCreate:
        {
            graphsSection = PhAllocateZero(sizeof(PH_MIP_GRAPHS_SECTION));
            graphsSection->ListSection = ListSection;
            ListSection->Context = graphsSection;
            PhMipGraphsInitializeRows(graphsSection);
        }
        return TRUE;
    case MiListSectionDestroy:
        {
            if (!graphsSection)
                break;

            if (graphsSection->NodeList)
            {
                for (ULONG i = 0; i < graphsSection->NodeList->Count; i++)
                {
                    PPH_MIP_GRAPH_ROW_NODE node = graphsSection->NodeList->Items[i];

                    if (node)
                    {
                        PhClearReference(&node->TooltipText);
                        PhDeleteGraphState(&node->GraphState);
                        PhFree(node);
                    }
                }

                PhDereferenceObject(graphsSection->NodeList);
                graphsSection->NodeList = NULL;
            }

            PhMipGraphsDeleteGraphContext(graphsSection);

            ListSection->Context = NULL;
            PhFree(graphsSection);
        }
        return TRUE;
    case MiListSectionTick:
        {
            if (graphsSection && graphsSection->TreeNewHandle)
            {
                PhMipGraphsInvalidateStates(graphsSection);
                PhInvalidateRect(graphsSection->TreeNewHandle, NULL, FALSE);
            }
        }
        return TRUE;
    case MiListSectionShowing:
        {
            if (!graphsSection)
                break;

            if (!Parameter1) // Showing
            {
                PhMipGraphsInvalidateStates(graphsSection);

                if (PhMipDeferUpdateIfWindowThreadMismatch(graphsSection->TreeNewHandle))
                    break;

                if (graphsSection->TreeNewHandle)
                    TreeNew_NodesStructured(graphsSection->TreeNewHandle);
            }
        }
        return TRUE;
    case MiListSectionDialogCreated:
        {
            HWND hwndDlg = (HWND)Parameter1;

            if (!hwndDlg || !graphsSection)
                break;

            graphsSection->DialogHandle = hwndDlg;
            graphsSection->TreeNewHandle = ListSection->TreeNewHandle;

            if (graphsSection->TreeNewHandle)
            {
                if (PhMipDeferUpdateIfWindowThreadMismatch(graphsSection->TreeNewHandle))
                    break;

                TreeNew_SetCallback(graphsSection->TreeNewHandle, PhMipGraphsTreeNewCallback, graphsSection);

#ifdef PH_MIP_GRAPHS_FILL_AVAILABLE_ROW_HEIGHT
                PhMipGraphsUpdateRowHeight(graphsSection);
#endif
                TreeNew_AutoSizeColumn(graphsSection->TreeNewHandle, MIP_SINGLE_COLUMN_ID, TN_AUTOSIZE_REMAINING_SPACE);
            }
        }
        return TRUE;
    }

    return FALSE;
}

static BOOLEAN PhMipGraphsFillDrawInfoCpu(
    _Inout_ PPH_GRAPH_DRAW_INFO DrawInfo,
    _Inout_ PPH_GRAPH_STATE GraphState,
    _Inout_ PFLOAT LabelYFunctionParameter,
    _In_ LONG WindowDpi
    )
{
    DrawInfo->Flags = PH_GRAPH_USE_GRID_X | PH_GRAPH_USE_GRID_Y | PH_GRAPH_USE_LINE_2;
    DrawInfo->GridWidth = 20;
    DrawInfo->GridHeight = 0.25f;
    DrawInfo->GridXOffset = 0;
    DrawInfo->GridYThreshold = 10;
    DrawInfo->GridBase = 2.0f;
    PhSiSetColorsGraphDrawInfo(DrawInfo, PhCsColorCpuKernel, PhCsColorCpuUser, WindowDpi);
    PhGetDrawInfoGraphBuffers(&GraphState->Buffers, DrawInfo, PhCpuKernelHistory.Count);

    DrawInfo->LabelYFunction = PhSiDoubleLabelYFunction;

    if (!GraphState->Valid)
    {
        PhCopyCircularBuffer_FLOAT(&PhCpuKernelHistory, GraphState->Data1, DrawInfo->LineDataCount);
        PhCopyCircularBuffer_FLOAT(&PhCpuUserHistory, GraphState->Data2, DrawInfo->LineDataCount);

        if (PhCsEnableGraphMaxScale)
        {
            FLOAT max = 0;

            if (PhCsEnableAvxSupport && DrawInfo->LineDataCount > 128)
            {
                max = PhAddPlusMaxMemorySingles(GraphState->Data1, GraphState->Data2, DrawInfo->LineDataCount);
            }
            else
            {
                for (ULONG i = 0; i < DrawInfo->LineDataCount; i++)
                {
                    FLOAT data = GraphState->Data1[i] + GraphState->Data2[i];

                    if (max < data)
                        max = data;
                }
            }

            if (max != 0)
            {
                PhDivideSinglesBySingle(GraphState->Data1, max, DrawInfo->LineDataCount);
                PhDivideSinglesBySingle(GraphState->Data2, max, DrawInfo->LineDataCount);
            }

            DrawInfo->LabelYFunction = PhSiDoubleLabelYFunction;
            DrawInfo->LabelYFunctionParameter = max;
            *LabelYFunctionParameter = max;
        }
        else
        {
            DrawInfo->LabelYFunctionParameter = 1.0f;
            *LabelYFunctionParameter = 1.0f;
        }

        GraphState->Valid = TRUE;
    }
    else
    {
        DrawInfo->LabelYFunctionParameter = *LabelYFunctionParameter;
    }

    return TRUE;
}

static BOOLEAN PhMipGraphsFillDrawInfoIo(
    _Inout_ PPH_GRAPH_DRAW_INFO DrawInfo,
    _Inout_ PPH_GRAPH_STATE GraphState,
    _Inout_ PFLOAT LabelYFunctionParameter,
    _In_ LONG WindowDpi
    )
{
    ULONG i;
    FLOAT max;

    DrawInfo->Flags = PH_GRAPH_USE_GRID_X | PH_GRAPH_USE_GRID_Y | PH_GRAPH_LABEL_MAX_Y;
    DrawInfo->GridWidth = 20;
    DrawInfo->GridHeight = 0.25f;
    DrawInfo->GridXOffset = 0;
    DrawInfo->GridYThreshold = 10;
    DrawInfo->GridBase = 2.0f;
    PhSiSetColorsGraphDrawInfo(DrawInfo, PhCsColorIoReadOther, 0, WindowDpi);
    PhGetDrawInfoGraphBuffers(&GraphState->Buffers, DrawInfo, PhIoReadHistory.Count);

    DrawInfo->LabelYFunction = PhSiSizeLabelYFunction;

    if (!GraphState->Valid)
    {
        max = 1024 * 1024;

        for (i = 0; i < DrawInfo->LineDataCount; i++)
        {
            FLOAT data;

            GraphState->Data1[i] = data =
                (FLOAT)PhGetItemCircularBuffer_ULONG64(&PhIoReadHistory, i) +
                (FLOAT)PhGetItemCircularBuffer_ULONG64(&PhIoOtherHistory, i) +
                (FLOAT)PhGetItemCircularBuffer_ULONG64(&PhIoWriteHistory, i);

            if (max < data)
                max = data;
        }

        if (max != 0)
            PhDivideSinglesBySingle(GraphState->Data1, max, DrawInfo->LineDataCount);

        DrawInfo->LabelYFunctionParameter = max;
        *LabelYFunctionParameter = max;

        GraphState->Valid = TRUE;
    }
    else
    {
        DrawInfo->LabelYFunctionParameter = *LabelYFunctionParameter;
    }

    return TRUE;
}

static BOOLEAN PhMipGraphsFillDrawInfoMemory(
    _Inout_ PPH_GRAPH_DRAW_INFO DrawInfo,
    _Inout_ PPH_GRAPH_STATE GraphState,
    _In_ LONG WindowDpi,
    _In_ BOOLEAN UseCommit
    )
{
    ULONG i;
    ULONG dataCount;

    DrawInfo->Flags = PH_GRAPH_USE_GRID_X | PH_GRAPH_USE_GRID_Y | (PhCsEnableGraphMaxText ? PH_GRAPH_LABEL_MAX_Y : 0);
    DrawInfo->GridWidth = 20;
    DrawInfo->GridHeight = 0.25f;
    DrawInfo->GridXOffset = 0;
    DrawInfo->GridYThreshold = 10;
    DrawInfo->GridBase = 2.0f;

    if (UseCommit)
    {
        PhSiSetColorsGraphDrawInfo(DrawInfo, PhCsColorPrivate, 0, WindowDpi);
        dataCount = PhCommitHistory.Count;
        PhGetDrawInfoGraphBuffers(&GraphState->Buffers, DrawInfo, dataCount);

        if (PhCsEnableGraphMaxText)
        {
            DrawInfo->LabelYFunction = PhSiSizeLabelYFunction;
            DrawInfo->LabelYFunctionParameter = (FLOAT)UInt32x32To64(PhPerfInformation.CommitLimit, PAGE_SIZE);
        }

        if (!GraphState->Valid)
        {
            if (PhCsEnableAvxSupport)
            {
                PhCopyConvertCircularBufferULONG(&PhCommitHistory, GraphState->Data1, DrawInfo->LineDataCount);
            }
            else
            {
                for (i = 0; i < DrawInfo->LineDataCount; i++)
                    GraphState->Data1[i] = (FLOAT)PhGetItemCircularBuffer_ULONG(&PhCommitHistory, i);
            }

            if (PhPerfInformation.CommitLimit != 0)
            {
                PhDivideSinglesBySingle(GraphState->Data1, (FLOAT)PhPerfInformation.CommitLimit, DrawInfo->LineDataCount);
            }

            GraphState->Valid = TRUE;
        }
    }
    else
    {
        PhSiSetColorsGraphDrawInfo(DrawInfo, PhCsColorPhysical, 0, WindowDpi);
        dataCount = PhPhysicalHistory.Count;
        PhGetDrawInfoGraphBuffers(&GraphState->Buffers, DrawInfo, dataCount);

        if (PhCsEnableGraphMaxText)
        {
            DrawInfo->LabelYFunction = PhSiSizeLabelYFunction;
            DrawInfo->LabelYFunctionParameter = (FLOAT)UInt32x32To64(PhSystemBasicInformation.NumberOfPhysicalPages, PAGE_SIZE);
        }

        if (!GraphState->Valid)
        {
            if (PhCsEnableAvxSupport)
            {
                PhCopyConvertCircularBufferULONG(&PhPhysicalHistory, GraphState->Data1, DrawInfo->LineDataCount);
            }
            else
            {
                for (i = 0; i < DrawInfo->LineDataCount; i++)
                    GraphState->Data1[i] = (FLOAT)PhGetItemCircularBuffer_ULONG(&PhPhysicalHistory, i);
            }

            if (PhSystemBasicInformation.NumberOfPhysicalPages != 0)
            {
                PhDivideSinglesBySingle(GraphState->Data1, (FLOAT)PhSystemBasicInformation.NumberOfPhysicalPages, DrawInfo->LineDataCount);
            }

            GraphState->Valid = TRUE;
        }
    }

    return TRUE;
}

static VOID PhMipChangeSectionByName(
    _In_ PCWSTR SectionName
    )
{
    PH_STRINGREF sectionName;
    PPH_MINIINFO_SECTION section;

    PhInitializeStringRefLongHint(&sectionName, SectionName);

    if (section = PhMipFindSection(&sectionName))
        PhMipChangeSection(section);
}

static VOID PhpMipDrawFloatingBallGraphCard(
    _In_ PPH_MIP_GRAPHS_SECTION GraphsSection,
    _In_ PPH_MIP_GRAPH_ROW_NODE Node,
    _In_ PPH_TREENEW_CUSTOM_DRAW CustomDraw
    )
{
    PH_MIP_FLOATING_COLORS colors;
    PH_GRAPH_DRAW_INFO drawInfo = { 0 };
    RECT card = CustomDraw->CellRect;
    RECT titleRect;
    RECT valueRect;
    RECT graphRect;
    HDC hdc = CustomDraw->Dc;
    INT savedDc = SaveDC(hdc);
    LONG dpi = PhGetWindowDpi(GraphsSection->TreeNewHandle);
    LONG padding = PhScaleToDisplay(MIP_FLOATING_BALL_CONTENT_PADDING, dpi);
    LONG fontHeight = PhMipFloatingBallFont ? PhMipFloatingBallFontHeight : CurrentParameters.FontHeight;
    LONG valueHeight = PhMipFloatingBallValueFont ? PhMipFloatingBallValueLineHeight : fontHeight;
    COLORREF metricColor;
    COLORREF cardColor;
    PPH_STRING value = NULL;

    if (!savedDc)
        return;

    PhpMipGetFloatingBallColors(&colors);
    metricColor = colors.Accent;
    cardColor = Node->Node.Selected && !colors.HighContrast ?
        PhpMipBlendColor(colors.Card, colors.Accent, 12) : colors.Card;
    SetDCBrushColor(hdc, colors.Background);
    FillRect(hdc, &card, PhGetStockBrush(DC_BRUSH));
    InflateRect(&card, -PhScaleToDisplay(MIP_FLOATING_BALL_CARD_INSET, dpi), -PhScaleToDisplay(4, dpi));
    if (card.right <= card.left || card.bottom <= card.top)
        goto Cleanup;

    SelectBrush(hdc, PhGetStockBrush(DC_BRUSH));
    SelectPen(hdc, GetStockObject(colors.HighContrast || Node->Node.Selected ? DC_PEN : NULL_PEN));
    SetDCBrushColor(hdc, cardColor);
    SetDCPenColor(hdc, Node->Node.Selected ? colors.Accent : colors.Border);
    if (colors.HighContrast)
        Rectangle(hdc, card.left, card.top, card.right, card.bottom);
    else
        RoundRect(hdc, card.left, card.top, card.right, card.bottom, PhScaleToDisplay(8, dpi), PhScaleToDisplay(8, dpi));

    titleRect = card;
    InflateRect(&titleRect, -padding, -PhScaleToDisplay(8, dpi));
    titleRect.right = max(titleRect.right, titleRect.left);
    titleRect.bottom = min(titleRect.top + max(fontHeight, valueHeight), card.bottom);
    graphRect = card;
    graphRect.left += padding;
    graphRect.right -= padding;
    graphRect.top = titleRect.bottom + PhScaleToDisplay(8, dpi);
    graphRect.bottom -= PhScaleToDisplay(8, dpi);

    drawInfo.Width = max(graphRect.right - graphRect.left, 0);
    drawInfo.Height = max(graphRect.bottom - graphRect.top, 0);
    drawInfo.Step = 2;
    // Both non-NULL cached handles and the matching DPI prevent the color setup
    // helper from replacing or deleting these borrowed fonts.
    drawInfo.CachedTextFont = PhMipFloatingBallFont ? PhMipFloatingBallFont :
        (CurrentParameters.Font ? CurrentParameters.Font : GetStockObject(DEFAULT_GUI_FONT));
    drawInfo.CachedLabelYFont = drawInfo.CachedTextFont;
    drawInfo.CachedFontDpi = dpi;

    switch (Node->Kind)
    {
    case MipGraphRowMiniInfoCpu:
        metricColor = colors.Cpu;
        PhMipGraphsFillDrawInfoCpu(&drawInfo, &Node->GraphState, &Node->LabelYFunctionParameter, dpi);
        PhMipGraphsFormatTooltipCpu(&value);
        break;
    case MipGraphRowMiniInfoCommit:
        metricColor = colors.Memory;
        PhMipGraphsFillDrawInfoMemory(&drawInfo, &Node->GraphState, dpi, TRUE);
        value = PhFormatSize(UInt32x32To64(PhPerfInformation.CommittedPages, PAGE_SIZE), ULONG_MAX);
        break;
    case MipGraphRowMiniInfoPhysical:
        metricColor = colors.Memory;
        PhMipGraphsFillDrawInfoMemory(&drawInfo, &Node->GraphState, dpi, FALSE);
        value = PhFormatSize(UInt32x32To64(PhSystemBasicInformation.NumberOfPhysicalPages -
            min(PhPerfInformation.AvailablePages, PhSystemBasicInformation.NumberOfPhysicalPages), PAGE_SIZE), ULONG_MAX);
        break;
    case MipGraphRowMiniInfoIo:
        metricColor = colors.Io;
        PhMipGraphsFillDrawInfoIo(&drawInfo, &Node->GraphState, &Node->LabelYFunctionParameter, dpi);
        value = PhFormatSize(PhIoReadDelta.Delta + PhIoOtherDelta.Delta + PhIoWriteDelta.Delta, ULONG_MAX);
        break;
    }

    // The numeric heading carries the current value; the sparkline needs no axis labels.
    drawInfo.Flags &= PH_GRAPH_USE_LINE_2;
    drawInfo.BackColor = cardColor;
    // The heading uses the shared metric colour; retain user-selected graph
    // line colours from the draw-info helpers except in system high contrast.
    if (colors.HighContrast)
        drawInfo.LineColor1 = drawInfo.LineColor2 = colors.Text;
    drawInfo.LineBackColor1 = cardColor;
    drawInfo.LineBackColor2 = cardColor;
    if (drawInfo.Width && drawInfo.Height)
    {
        PhMipGraphsEnsureGraphContext(GraphsSection, hdc, drawInfo.Width, drawInfo.Height);
        if (GraphsSection->GraphContext && GraphsSection->GraphBits)
        {
            PhDrawGraphDirect(GraphsSection->GraphContext, GraphsSection->GraphBits, &drawInfo);
            BitBlt(hdc, graphRect.left, graphRect.top, drawInfo.Width, drawInfo.Height, GraphsSection->GraphContext, 0, 0, SRCCOPY);
        }
    }

    SetBkMode(hdc, TRANSPARENT);
    valueRect = titleRect;
    if (value)
    {
        SIZE titleSize = { 0 };
        SIZE valueSize = { 0 };
        LONG contentWidth = max(titleRect.right - titleRect.left, 0);
        LONG textGap = PhScaleToDisplay(12, dpi);
        LONG valueWidth;

        SelectFont(hdc, PhMipFloatingBallFont ? PhMipFloatingBallFont : CurrentParameters.Font);
        GetTextExtentPoint32(hdc, Node->Title.Buffer, (ULONG)Node->Title.Length / sizeof(WCHAR), &titleSize);
        SelectFont(hdc, PhMipFloatingBallValueFont ? PhMipFloatingBallValueFont : CurrentParameters.Font);
        GetTextExtentPoint32(hdc, value->Buffer, (ULONG)value->Length / sizeof(WCHAR), &valueSize);
        // Let short labels return space to the value, while preserving a readable title.
        valueWidth = min(valueSize.cx, max(contentWidth - min(titleSize.cx, PhScaleToDisplay(96, dpi)) - textGap, 0));
        valueRect.left = valueRect.right - valueWidth;
        titleRect.right = max(valueRect.left - textGap, titleRect.left);
    }
    PhpMipAlignFloatingBallTextRect(&titleRect, FALSE);
    PhpMipAlignFloatingBallTextRect(&valueRect, TRUE);
    SelectFont(hdc, PhMipFloatingBallFont ? PhMipFloatingBallFont : CurrentParameters.Font);
    SetTextColor(hdc, colors.SecondaryText);
    DrawText(hdc, Node->Title.Buffer, (ULONG)Node->Title.Length / sizeof(WCHAR), &titleRect,
        DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    if (value)
    {
        SelectFont(hdc, PhMipFloatingBallValueFont ? PhMipFloatingBallValueFont : CurrentParameters.Font);
        SetTextColor(hdc, metricColor);
        DrawText(hdc, value->Buffer, (ULONG)value->Length / sizeof(WCHAR), &valueRect,
            DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_RIGHT);
    }

Cleanup:
    PhClearReference(&value);
    if (savedDc) RestoreDC(hdc, savedDc);
}

static VOID PhpMipActivateGraphRow(
    _In_ HWND WindowHandle,
    _In_ PPH_MIP_GRAPH_ROW_NODE Node
    )
{
    if (PhGetIntegerSetting(SETTING_MINI_INFO_GRAPH_CLICK_SWITCHES_SECTION))
    {
        switch (Node->Kind)
        {
        case MipGraphRowMiniInfoCpu:
            PhMipChangeSectionByName(L"CPU");
            break;
        case MipGraphRowMiniInfoCommit:
            PhMipChangeSectionByName(L"Commit charge");
            break;
        case MipGraphRowMiniInfoPhysical:
            PhMipChangeSectionByName(L"Physical memory");
            break;
        case MipGraphRowMiniInfoIo:
            PhMipChangeSectionByName(L"I/O");
            break;
        }

        TreeNew_DeselectRange(WindowHandle, 0, -1);
    }
    else
    {
        switch (Node->Kind)
        {
        case MipGraphRowMiniInfoCpu:
            PhShowSystemInformationDialog(L"CPU");
            break;
        case MipGraphRowMiniInfoCommit:
        case MipGraphRowMiniInfoPhysical:
            PhShowSystemInformationDialog(L"Memory");
            break;
        case MipGraphRowMiniInfoIo:
            PhShowSystemInformationDialog(L"I/O");
            break;
        }
    }
}

static BOOLEAN PhMipGraphsTreeNewCallback(
    _In_ HWND WindowHandle,
    _In_ PH_TREENEW_MESSAGE Message,
    _In_ PVOID Parameter1,
    _In_opt_ PVOID Parameter2,
    _In_opt_ PVOID Context
    )
{
    PPH_MIP_GRAPHS_SECTION graphsSection = Context;

    switch (Message)
    {
    case TreeNewGetChildren:
        {
            PPH_TREENEW_GET_CHILDREN getChildren = Parameter1;

            if (!getChildren->Node)
            {
                getChildren->Children = (PPH_TREENEW_NODE *)graphsSection->NodeList->Items;
                getChildren->NumberOfChildren = graphsSection->NodeList->Count;
            }
        }
        return TRUE;
    case TreeNewIsLeaf:
        {
            PPH_TREENEW_IS_LEAF isLeaf = Parameter1;
            isLeaf->IsLeaf = TRUE;
        }
        return TRUE;
    case TreeNewCustomDraw:
        {
            PPH_TREENEW_CUSTOM_DRAW customDraw = Parameter1;
            PPH_MIP_GRAPH_ROW_NODE node = (PPH_MIP_GRAPH_ROW_NODE)customDraw->Node;
            HDC hdc = customDraw->Dc;
            RECT rect = customDraw->CellRect;
            RECT graphRect;
            RECT textRect;
            LONG dpiValue;
            LONG graphHeight;
            LONG padding;
            PH_GRAPH_DRAW_INFO drawInfo;
            COLORREF borderColor;
            HBRUSH oldBrush;

            if (PhMipFloatingBallAnchor)
            {
                PhpMipDrawFloatingBallGraphCard(graphsSection, node, customDraw);
                return TRUE;
            }

            dpiValue = PhGetWindowDpi(WindowHandle);
            padding = PhScaleToDisplay(3, dpiValue);

            graphRect = rect;
            graphRect.left += padding;
            graphRect.top += padding;
            graphRect.bottom -= padding;
            graphRect.right -= padding;

            graphHeight = graphRect.bottom - graphRect.top;
            switch (PhSiGetGraphPalette())
            {
            case PhSiGraphPaletteLight:
                borderColor = RGB(0xc7, 0xc7, 0xc7);
                break;
            case PhSiGraphPaletteDark:
                borderColor = PhThemeWindowBorderColor;
                break;
            default:
                borderColor = RGB(0x00, 0x57, 0x00);
                break;
            }

            textRect = graphRect;
            textRect.left += padding;
            textRect.right -= padding;

            if (graphRect.right > graphRect.left && graphRect.bottom > graphRect.top)
            {
                memset(&drawInfo, 0, sizeof(PH_GRAPH_DRAW_INFO));
                drawInfo.BackColor = PhSiGetGraphPalette() == PhSiGraphPaletteLight ? RGB(0xef, 0xef, 0xef) : RGB(0x00, 0x00, 0x00);
                drawInfo.Width = graphRect.right - graphRect.left;
                drawInfo.Height = graphHeight;
                drawInfo.Step = 2;

                PhMipGraphsEnsureGraphContext(graphsSection, hdc, drawInfo.Width, drawInfo.Height);

                if (graphsSection->GraphContext && graphsSection->GraphBits)
                {
                    switch (node->Kind)
                    {
                    case MipGraphRowMiniInfoCpu:
                        PhMipGraphsFillDrawInfoCpu(&drawInfo, &node->GraphState, &node->LabelYFunctionParameter, dpiValue);
                        break;
                    case MipGraphRowMiniInfoCommit:
                        PhMipGraphsFillDrawInfoMemory(&drawInfo, &node->GraphState, dpiValue, TRUE);
                        break;
                    case MipGraphRowMiniInfoPhysical:
                        PhMipGraphsFillDrawInfoMemory(&drawInfo, &node->GraphState, dpiValue, FALSE);
                        break;
                    case MipGraphRowMiniInfoIo:
                        PhMipGraphsFillDrawInfoIo(&drawInfo, &node->GraphState, &node->LabelYFunctionParameter, dpiValue);
                        break;
                    }

                    PhDrawGraphDirect(graphsSection->GraphContext, graphsSection->GraphBits, &drawInfo);
                    PhMipGraphsDrawFadeOut(
                        graphsSection->GraphBits,
                        drawInfo.Width,
                        drawInfo.Height,
                        drawInfo.BackColor,
                        PhScaleToDisplay(100, dpiValue)
                        );
                    BitBlt(hdc, graphRect.left, graphRect.top, drawInfo.Width, drawInfo.Height, graphsSection->GraphContext, 0, 0, SRCCOPY);
                    // The direct renderer restores selected fonts before returning.
                    if (drawInfo.CachedLabelYFont && drawInfo.CachedLabelYFont != drawInfo.CachedTextFont)
                        DeleteFont(drawInfo.CachedLabelYFont);
                    if (drawInfo.CachedTextFont)
                        DeleteFont(drawInfo.CachedTextFont);
                }
            }

            SetDCBrushColor(hdc, borderColor);
            oldBrush = SelectBrush(hdc, PhStockDcBrush);
            FrameRect(hdc, &graphRect, PhStockDcBrush);
            SelectBrush(hdc, oldBrush);

            SetBkMode(hdc, TRANSPARENT);
            SelectFont(hdc, CurrentParameters.Font);
            DrawText(
                hdc,
                node->Title.Buffer,
                (ULONG)node->Title.Length / sizeof(WCHAR),
                &textRect,
                DT_NOPREFIX | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS
                );
        }
        return TRUE;
    case TreeNewGetCellTooltip:
        {
            PPH_TREENEW_GET_CELL_TOOLTIP getCellTooltip = Parameter1;
            PPH_MIP_GRAPH_ROW_NODE node = (PPH_MIP_GRAPH_ROW_NODE)getCellTooltip->Node;

            if (!node->TooltipText)
            {
                switch (node->Kind)
                {
                case MipGraphRowMiniInfoCpu:
                    PhMipGraphsFormatTooltipCpu(&node->TooltipText);
                    break;
                case MipGraphRowMiniInfoCommit:
                    PhMipGraphsFormatTooltipCommit(&node->TooltipText);
                    break;
                case MipGraphRowMiniInfoPhysical:
                    PhMipGraphsFormatTooltipPhysical(&node->TooltipText);
                    break;
                case MipGraphRowMiniInfoIo:
                    PhMipGraphsFormatTooltipIo(&node->TooltipText);
                    break;
                }
            }

            if (!PhIsNullOrEmptyString(node->TooltipText))
            {
                getCellTooltip->Text = node->TooltipText->sr;
                getCellTooltip->Unfolding = FALSE;
                getCellTooltip->MaximumWidth = ULONG_MAX;
                return TRUE;
            }
        }
        return FALSE;
    case TreeNewKeyDown:
        {
            PPH_TREENEW_KEY_EVENT keyEvent = Parameter1;
            PPH_MIP_GRAPH_ROW_NODE node;

            if (keyEvent->VirtualKey != VK_RETURN && keyEvent->VirtualKey != VK_SPACE)
                break;

            keyEvent->Handled = TRUE;
            if (keyEvent->Data & (1UL << 30))
                break;

            node = (PPH_MIP_GRAPH_ROW_NODE)TreeNew_GetFocusNode(WindowHandle);
            if (node)
            {
                PPH_MINIINFO_SECTION previousSection = CurrentSection;

                PhpMipActivateGraphRow(WindowHandle, node);
                if (CurrentSection != previousSection && CurrentSection && CurrentSection->DialogHandle)
                {
                    HWND focusWindow = GetNextDlgTabItem(CurrentSection->DialogHandle, NULL, FALSE);

                    if (focusWindow && IsWindowVisible(focusWindow) && IsWindowEnabled(focusWindow))
                        SetFocus(focusWindow);
                }
            }
        }
        break;
    case TreeNewLeftClick:
        {
            PPH_TREENEW_MOUSE_EVENT mouseEvent = Parameter1;

            if (!mouseEvent || !mouseEvent->Node)
                break;

            PhpMipActivateGraphRow(WindowHandle, (PPH_MIP_GRAPH_ROW_NODE)mouseEvent->Node);
        }
        break;
    case TreeNewDestroying:
        {
            PhMipGraphsDeleteGraphContext(graphsSection);
        }
        break;
    }

    return FALSE;
}
