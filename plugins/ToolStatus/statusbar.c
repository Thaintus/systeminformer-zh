/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2010-2013
 *     dmex    2011-2026
 *
 */

#include "toolstatus.h"

#include <kphuser.h>

HWND StatusBarHandle = NULL;
ULONG StatusBarMaxWidths[MAX_STATUSBAR_ITEMS];
PPH_LIST StatusBarItemList = NULL;
ULONG StatusBarItems[MAX_STATUSBAR_ITEMS] =
{
    // Default items (displayed)
    ID_STATUS_CPUUSAGE,
    ID_STATUS_PHYSICALMEMORY,
    ID_STATUS_FREEMEMORY,
    // Available items (hidden)
    ID_STATUS_COMMITCHARGE,
    ID_STATUS_NUMBEROFPROCESSES,
    ID_STATUS_NUMBEROFTHREADS,
    ID_STATUS_NUMBEROFHANDLES,
    ID_STATUS_NUMBEROFVISIBLEITEMS,
    ID_STATUS_NUMBEROFSELECTEDITEMS,
    ID_STATUS_INTERVALSTATUS,
    ID_STATUS_IO_RO,
    ID_STATUS_IO_W,
    ID_STATUS_MAX_CPU_PROCESS,
    ID_STATUS_MAX_IO_PROCESS,
    ID_STATUS_SELECTEDWORKINGSET,
    ID_STATUS_SELECTEDPRIVATEBYTES,
    ID_STATUS_KSICOUNTER,
};

VOID StatusBarLoadDefault(
    VOID
    )
{
    if (!StatusBarItemList)
        StatusBarItemList = PhCreateList(MAX_DEFAULT_STATUSBAR_ITEMS);

    for (ULONG i = 0; i < MAX_DEFAULT_STATUSBAR_ITEMS; i++)
    {
        PhAddItemList(StatusBarItemList, UlongToPtr(StatusBarItems[i]));
    }
}

VOID StatusBarLoadSettings(
    VOID
    )
{
    LONG64 buttonCount = 0;
    PPH_STRING settingsString;
    PH_STRINGREF remaining;
    PH_STRINGREF part;

    settingsString = PhGetStringSetting(SETTING_NAME_STATUSBAR_CONFIG);

    if (PhIsNullOrEmptyString(settingsString))
    {
        // Load default settings
        StatusBarLoadDefault();
        goto CleanupExit;
    }

    remaining = PhGetStringRef(settingsString);

    // Query the number of buttons to insert
    if (!PhSplitStringRefAtChar(&remaining, L'|', &part, &remaining))
    {
        // Load default settings
        StatusBarLoadDefault();
        goto CleanupExit;
    }

    if (!PhStringToInteger64(&part, 10, &buttonCount))
    {
        // Load default settings
        StatusBarLoadDefault();
        goto CleanupExit;
    }

    StatusBarItemList = PhCreateList((ULONG)buttonCount);

    for (ULONG i = 0; i < (ULONG)buttonCount; i++)
    {
        PH_STRINGREF idPart;
        ULONG64 idInteger;

        if (remaining.Length == 0)
            break;

        PhSplitStringRefAtChar(&remaining, L'|', &idPart, &remaining);

        if (PhStringToInteger64(&idPart, 10, &idInteger))
        {
            PhInsertItemList(StatusBarItemList, i, UlongToPtr((ULONG)idInteger));
        }
    }

CleanupExit:
    PhClearReference(&settingsString);
}

VOID StatusBarSaveSettings(
    VOID
    )
{
    PPH_STRING settingsString;
    PH_STRING_BUILDER stringBuilder;

    PhInitializeStringBuilder(&stringBuilder, 100);

    PhAppendFormatStringBuilder(
        &stringBuilder,
        L"%lu|",
        StatusBarItemList->Count
        );

    for (ULONG i = 0; i < StatusBarItemList->Count; i++)
    {
        PhAppendFormatStringBuilder(
            &stringBuilder,
            L"%lu|",
            PtrToUlong(StatusBarItemList->Items[i])
            );
    }

    if (stringBuilder.String->Length != 0)
        PhRemoveEndStringBuilder(&stringBuilder, 1);

    settingsString = PH_AUTO(PhFinalStringBuilderString(&stringBuilder));
    PhSetStringSetting2(SETTING_NAME_STATUSBAR_CONFIG, &settingsString->sr);
}

VOID StatusBarResetSettings(
    VOID
    )
{
    PhClearList(StatusBarItemList);

    StatusBarLoadDefault();
}

PWSTR StatusBarGetText(
    _In_ ULONG CommandID
    )
{
    switch (CommandID)
    {
    case ID_STATUS_CPUUSAGE:
        return (PWSTR)PhLocalizeString(L"CPU usage");
    case ID_STATUS_PHYSICALMEMORY:
        return (PWSTR)PhLocalizeString(L"Physical memory");
    case ID_STATUS_NUMBEROFPROCESSES:
        return (PWSTR)PhLocalizeString(L"Number of processes");
    case ID_STATUS_COMMITCHARGE:
        return (PWSTR)PhLocalizeString(L"Commit charge");
    case ID_STATUS_FREEMEMORY:
        return (PWSTR)PhLocalizeString(L"Free physical memory");
    case ID_STATUS_NUMBEROFTHREADS:
        return (PWSTR)PhLocalizeString(L"Number of threads");
    case ID_STATUS_NUMBEROFHANDLES:
        return (PWSTR)PhLocalizeString(L"Number of handles");
    case ID_STATUS_NUMBEROFVISIBLEITEMS:
        return (PWSTR)PhLocalizeString(L"Number of visible items");
    case ID_STATUS_NUMBEROFSELECTEDITEMS:
        return (PWSTR)PhLocalizeString(L"Number of selected items");
    case ID_STATUS_INTERVALSTATUS:
        return (PWSTR)PhLocalizeString(L"Interval status");
    case ID_STATUS_IO_RO:
        return (PWSTR)PhLocalizeString(L"I/O read+other");
    case ID_STATUS_IO_W:
        return (PWSTR)PhLocalizeString(L"I/O write");
    case ID_STATUS_MAX_CPU_PROCESS:
        return (PWSTR)PhLocalizeString(L"Max. CPU process");
    case ID_STATUS_MAX_IO_PROCESS:
        return (PWSTR)PhLocalizeString(L"Max. I/O process");
    case ID_STATUS_SELECTEDWORKINGSET:
        return (PWSTR)PhLocalizeString(L"Selected process WS");
    case ID_STATUS_SELECTEDPRIVATEBYTES:
        return (PWSTR)PhLocalizeString(L"Selected process private bytes");
    case ID_STATUS_KSICOUNTER:
        return (PWSTR)PhLocalizeString(L"KSI status");
    }

    return (PWSTR)PhLocalizeString(L"ERROR");
}

VOID StatusBarShowMenu(
    _In_ HWND WindowHandle
    )
{
    PPH_EMENU menu;
    PPH_EMENU_ITEM menuItem;
    PPH_EMENU_ITEM selectedItem;
    POINT cursorPos;

    if (!PhGetMessagePos(&cursorPos))
        return;

    menu = PhCreateEMenu();
    menuItem = PhCreateEMenuItem(0, COMMAND_ID_ENABLE_SEARCHBOX, PhLocalizeString(L"Customize..."), NULL, NULL);
    PhInsertEMenuItem(menu, menuItem, ULONG_MAX);

    selectedItem = PhShowEMenu(
        menu,
        WindowHandle,
        PH_EMENU_SHOW_LEFTRIGHT,
        PH_ALIGN_LEFT | PH_ALIGN_BOTTOM,
        cursorPos.x,
        cursorPos.y
        );

    if (selectedItem && selectedItem->Id != ULONG_MAX)
    {
        StatusBarShowCustomizeDialog(WindowHandle);

        StatusBarUpdate(TRUE);
    }

    PhDestroyEMenu(menu);
}

#define STATUSBAR_METRIC_PROC_PROPERTY L"ToolStatus.StatusBarMetricOriginalProc"

static BOOLEAN StatusBarUseMetricStyle(VOID)
{
    HIGHCONTRAST highContrast = { sizeof(HIGHCONTRAST) };

    return EnableThemeSupport &&
        SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(highContrast), &highContrast, 0) &&
        !(highContrast.dwFlags & HCF_HIGHCONTRASTON);
}

static COLORREF StatusBarMetricColor(
    _In_ ULONG CommandId,
    _In_ BOOLEAN Dark,
    _In_ COLORREF Fallback
    )
{
    // Match the CPU, memory and I/O cues used by the floating monitor.
    switch (CommandId)
    {
    case ID_STATUS_CPUUSAGE:
    case ID_STATUS_MAX_CPU_PROCESS:
        return PhGetUiMetricColor(PhUiMetricCpu, Dark, FALSE);
    case ID_STATUS_COMMITCHARGE:
    case ID_STATUS_PHYSICALMEMORY:
    case ID_STATUS_FREEMEMORY:
    case ID_STATUS_SELECTEDWORKINGSET:
    case ID_STATUS_SELECTEDPRIVATEBYTES:
        return PhGetUiMetricColor(PhUiMetricMemory, Dark, FALSE);
    case ID_STATUS_IO_RO:
    case ID_STATUS_IO_W:
    case ID_STATUS_MAX_IO_PROCESS:
        return PhGetUiMetricColor(PhUiMetricIo, Dark, FALSE);
    default:
        return Fallback;
    }
}

static VOID StatusBarUpdatePartWidths(
    _In_ HWND WindowHandle
    )
{
    RECT clientRect;
    LONG availableWidth;
    LONG right = 0;
    LONG widths[MAX_STATUSBAR_ITEMS];
    LONG currentWidths[MAX_STATUSBAR_ITEMS];
    ULONG count;

    if (!StatusBarItemList || !StatusBarItemList->Count || !GetClientRect(WindowHandle, &clientRect))
        return;

    availableWidth = clientRect.right;
    if ((PhGetWindowStyle(WindowHandle) & SBARS_SIZEGRIP) && !IsZoomed(GetParent(WindowHandle)))
        availableWidth -= PhGetSystemMetrics(SM_CXHSCROLL, PhGetWindowDpi(WindowHandle));
    availableWidth = max(0, availableWidth);
    count = min(StatusBarItemList->Count, MAX_STATUSBAR_ITEMS);

    // Keep natural widths separately so widening the window restores every part.
    // The real part bounds must match the visible width for native truncation
    // tooltips and hit testing; clipping only the paint would lose that behavior.
    for (ULONG i = 0; i < count; i++)
    {
        right += StatusBarMaxWidths[i];
        widths[i] = min(right, availableWidth);
    }

    // A data refresh with unchanged geometry must not reset the tooltip's tools.
    if ((ULONG)SendMessage(WindowHandle, SB_GETPARTS, count, (LPARAM)currentWidths) == count &&
        memcmp(widths, currentWidths, count * sizeof(LONG)) == 0)
        return;

    SendMessage(WindowHandle, SB_SETPARTS, count, (LPARAM)widths);
}

static VOID StatusBarPaintMetrics(
    _In_ HWND WindowHandle,
    _In_ HDC Hdc
    )
{
    const PH_WINDOW_THEME_PALETTE* palette = PhGetWindowThemePalette();
    LONG dpi = PhGetWindowDpi(WindowHandle);
    LONG inset = PhScaleToDisplay(8, dpi);
    LONG markerSpace = PhScaleToDisplay(8, dpi);
    LONG gap = PhScaleToDisplay(4, dpi);
    BOOLEAN dark = PhGetColorBrightness(palette->BackgroundColor) < 128;
    COLORREF labelColor = RGB(
        (GetRValue(palette->TextColor) * 4 + GetRValue(palette->BackgroundColor)) / 5,
        (GetGValue(palette->TextColor) * 4 + GetGValue(palette->BackgroundColor)) / 5,
        (GetBValue(palette->TextColor) * 4 + GetBValue(palette->BackgroundColor)) / 5);
    POINT cursorPoint;
    BOOLEAN cursorOnStatusBar;
    ULONG count;
    INT savedDc;

    if (!StatusBarItemList || !(savedDc = SaveDC(Hdc)))
        return;

    if ((PhGetWindowStyle(WindowHandle) & SBARS_SIZEGRIP) && !IsZoomed(GetParent(WindowHandle)))
    {
        RECT clientRect;

        if (GetClientRect(WindowHandle, &clientRect))
        {
            LONG gripWidth = PhGetSystemMetrics(SM_CXHSCROLL, dpi);
            LONG gripHeight = PhGetSystemMetrics(SM_CYVSCROLL, dpi);

            ExcludeClipRect(Hdc, max(clientRect.left, clientRect.right - gripWidth),
                max(clientRect.top, clientRect.bottom - gripHeight), clientRect.right, clientRect.bottom);
        }
    }

    cursorOnStatusBar = GetCursorPos(&cursorPoint) && WindowFromPoint(cursorPoint) == WindowHandle;
    if (cursorOnStatusBar)
        cursorOnStatusBar = ScreenToClient(WindowHandle, &cursorPoint);

    count = min(StatusBarItemList->Count, (ULONG)SendMessage(WindowHandle, SB_GETPARTS, 0, 0));
    count = min(count, MAX_STATUSBAR_ITEMS);
    SelectFont(Hdc, GetWindowFont(WindowHandle));
    SetBkMode(Hdc, TRANSPARENT);

    for (ULONG i = 0; i < count; i++)
    {
        WCHAR text[0x80];
        LRESULT textInfo = SendMessage(WindowHandle, SB_GETTEXTLENGTH, i, 0);
        ULONG length = LOWORD(textInfo);
        PWSTR separator;
        PWSTR value;
        RECT partRect;
        RECT labelRect;
        RECT valueRect;
        RECT markerRect;
        RECT backgroundRect;
        BOOLEAN hot;
        SIZE labelSize = { 0 };
        SIZE valueSize = { 0 };

        if (!length || length >= RTL_NUMBER_OF(text) || (HIWORD(textInfo) & SBT_OWNERDRAW) ||
            !SendMessage(WindowHandle, SB_GETRECT, i, (LPARAM)&partRect) || IsRectEmpty(&partRect))
            continue;

        SendMessage(WindowHandle, SB_GETTEXT, i, (LPARAM)text);
        text[length] = UNICODE_NULL;
        separator = wcschr(text, L':');
        if (!separator)
            separator = wcschr(text, L'\xff1a');
        value = separator ? separator + 1 : text;
        while (*value == L' ' || *value == L'\t')
            value++;

        // Use the same SB_GETRECT hit area and physical highlight expansion as
        // ThemeWindowStatusBarHitTest/DrawPart in delayhook.c. The underlying
        // hook owns mouse tracking and invalidates these margins on mouse leave.
        hot = cursorOnStatusBar && PhPtInRect(&partRect, &cursorPoint);
        backgroundRect = partRect;
        if (hot)
        {
            backgroundRect.left -= 3;
            backgroundRect.top -= 1;
        }
        SetDCBrushColor(Hdc, hot ? palette->HighlightColor : palette->BackgroundColor);
        FillRect(Hdc, &backgroundRect, PhGetStockBrush(DC_BRUSH));

        markerRect = partRect;
        markerRect.left += PhScaleToDisplay(4, dpi);
        markerRect.right = markerRect.left + max(1, PhScaleToDisplay(2, dpi));
        markerRect.top += inset;
        markerRect.bottom -= inset;
        markerRect.right = min(markerRect.right, partRect.right);
        SetDCBrushColor(Hdc, StatusBarMetricColor(
            PtrToUlong(StatusBarItemList->Items[i]), dark, palette->BorderColor));
        if (!IsRectEmpty(&markerRect))
            FillRect(Hdc, &markerRect, PhGetStockBrush(DC_BRUSH));

        labelRect = partRect;
        labelRect.left += inset + markerSpace;
        labelRect.right -= inset;
        if (IsRectEmpty(&labelRect))
            continue;
        valueRect = labelRect;

        if (separator)
        {
            LONG labelWidth;

            GetTextExtentPoint32(Hdc, text, (INT)(separator - text + 1), &labelSize);
            GetTextExtentPoint32(Hdc, value, (INT)PhCountStringZ(value), &valueSize);
            // A long process name must not consume the metric's entire label.
            // Both fields can ellipsize; the native tooltip retains the full text.
            labelWidth = min(labelSize.cx, (labelRect.right - labelRect.left) / 3);
            valueRect.left = min(valueRect.right, max(valueRect.left + labelWidth + gap,
                valueRect.right - valueSize.cx));
            labelRect.right = valueRect.left - gap;
            if (labelRect.right > labelRect.left)
            {
                SetTextColor(Hdc, labelColor);
                DrawText(Hdc, text, (INT)(separator - text + 1), &labelRect,
                    DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            }
        }

        SetTextColor(Hdc, palette->TextColor);
        if (!IsRectEmpty(&valueRect))
            DrawText(Hdc, value, -1, &valueRect,
                DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

        markerRect = partRect;
        markerRect.left = markerRect.right - 1;
        markerRect.top += gap;
        markerRect.bottom -= gap;
        SetDCBrushColor(Hdc, palette->GroupBoxFrameColor);
        if (!hot && !IsRectEmpty(&markerRect))
            FillRect(Hdc, &markerRect, PhGetStockBrush(DC_BRUSH));
    }

    RestoreDC(Hdc, savedDc);
}

static LRESULT CALLBACK StatusBarMetricWndProc(
    _In_ HWND WindowHandle,
    _In_ UINT Message,
    _In_ WPARAM WParam,
    _In_ LPARAM LParam
    )
{
    WNDPROC originalProc = (WNDPROC)GetProp(WindowHandle, STATUSBAR_METRIC_PROC_PROPERTY);
    LRESULT result;

    if (!originalProc)
        return DefWindowProc(WindowHandle, Message, WParam, LParam);

    if (Message == WM_NCDESTROY)
    {
        PhSetWindowProcedure(WindowHandle, originalProc);
        RemoveProp(WindowHandle, STATUSBAR_METRIC_PROC_PROPERTY);
        return CallWindowProc(originalProc, WindowHandle, Message, WParam, LParam);
    }

    result = CallWindowProc(originalProc, WindowHandle, Message, WParam, LParam);

    if (Message == WM_SIZE)
        StatusBarUpdatePartWidths(WindowHandle);

    // Keep native strings, hit testing, sizing and accessibility intact. Repaint
    // only the metric parts after the control has drawn its frame and size grip.
    if ((Message == WM_PAINT || Message == WM_PRINTCLIENT) && StatusBarUseMetricStyle())
    {
        HDC hdc = WParam ? (HDC)WParam : GetDC(WindowHandle);

        if (hdc)
        {
            StatusBarPaintMetrics(WindowHandle, hdc);
            if (!WParam)
                ReleaseDC(WindowHandle, hdc);
        }
    }

    return result;
}

static VOID StatusBarEnsureMetricStyle(_In_ HWND WindowHandle)
{
    if (!GetProp(WindowHandle, STATUSBAR_METRIC_PROC_PROPERTY))
    {
        WNDPROC originalProc = PhGetWindowProcedure(WindowHandle);

        if (SetProp(WindowHandle, STATUSBAR_METRIC_PROC_PROPERTY, (HANDLE)originalProc))
            PhSetWindowProcedure(WindowHandle, StatusBarMetricWndProc);
    }
}

VOID StatusBarUpdate(
    _In_ BOOLEAN ResetMaxWidths
    )
{
    static ULONG64 lastTickCount = 0;
    ULONG count;
    ULONG i;
    HDC hdc;
    HFONT oldFont;
    LONG horizontalPadding;
    BOOLEAN resetMaxWidths = FALSE;
    ULONG widths[MAX_STATUSBAR_ITEMS];
    SIZE_T textLength[MAX_STATUSBAR_ITEMS];
    WCHAR text[MAX_STATUSBAR_ITEMS][0x80];

    if (ResetMaxWidths)
        resetMaxWidths = TRUE;

    if (!StatusBarItemList || StatusBarItemList->Count == 0)
    {
        // The status bar doesn't cope well with 0 parts.
        widths[0] = -1;

        if (StatusBarHandle)
        {
            SendMessage(StatusBarHandle, SB_SETPARTS, 1, (LPARAM)widths);
            SendMessage(StatusBarHandle, SB_SETTEXT, 0, (LPARAM)L"");
            SendMessage(StatusBarHandle, SB_SETTIPTEXT, 0, (LPARAM)L"");
        }
        return;
    }

    if (!StatusBarHandle)
        return;

    StatusBarEnsureMetricStyle(StatusBarHandle);
    hdc = GetDC(StatusBarHandle);
    if (!hdc)
        return;

    oldFont = SelectFont(hdc, GetWindowFont(StatusBarHandle));
    // Reserve both insets, the metric cue and an explicit label/value gap,
    // including translations whose colon is not followed by a space.
    horizontalPadding = PhScaleToDisplay(StatusBarUseMetricStyle() ? 28 : 12, PhGetWindowDpi(StatusBarHandle));

    // Reset max. widths for Max. CPU Process and Max. I/O Process parts once in a while.
    {
        ULONG64 tickCount;

        tickCount = NtGetTickCount64();

        if (tickCount - lastTickCount >= 10 * 1000)
        {
            resetMaxWidths = TRUE;
            lastTickCount = tickCount;
        }
    }

    count = 0;
    memset(text, 0, sizeof(text));
    memset(textLength, 0, sizeof(textLength));

    for (i = 0; i < StatusBarItemList->Count; i++)
    {
        SIZE size;
        ULONG width;
        SIZE_T length;

        switch (PtrToUlong(StatusBarItemList->Items[i]))
        {
        case ID_STATUS_CPUUSAGE:
            {
                FLOAT cpuUsage = SystemStatistics.CpuKernelUsage + SystemStatistics.CpuUserUsage;
                PH_FORMAT format[3];

                PhInitFormatS(&format[0], PhLocalizeString(L"CPU usage: "));
                PhInitFormatF(&format[1], cpuUsage * 100, 2);
                PhInitFormatS(&format[2], L"%");

                PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
            }
            break;
        case ID_STATUS_COMMITCHARGE:
            {
                ULONG commitUsage;
                FLOAT commitFraction;
                PH_FORMAT format[5];

                if (!SystemStatistics.Performance)
                    break;

                commitUsage = SystemStatistics.Performance->CommittedPages;
                commitFraction = (FLOAT)commitUsage / SystemStatistics.Performance->CommitLimit * 100;

                PhInitFormatS(&format[0], PhLocalizeString(L"Commit charge: "));
                PhInitFormatSize(&format[1], UInt32x32To64(commitUsage, PAGE_SIZE));
                PhInitFormatS(&format[2], L" (");
                PhInitFormatF(&format[3], commitFraction, 2);
                PhInitFormatS(&format[4], L"%)");

                PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
            }
            break;
        case ID_STATUS_PHYSICALMEMORY:
            {
                ULONG physicalUsage;
                FLOAT physicalFraction;
                PH_FORMAT format[5];

                if (!SystemStatistics.Performance)
                    break;

                physicalUsage = PhSystemBasicInformation.NumberOfPhysicalPages - SystemStatistics.Performance->AvailablePages;
                physicalFraction = (FLOAT)physicalUsage / PhSystemBasicInformation.NumberOfPhysicalPages * 100;

                PhInitFormatS(&format[0], PhLocalizeString(L"Physical memory: "));
                PhInitFormatSize(&format[1], UInt32x32To64(physicalUsage, PAGE_SIZE));
                PhInitFormatS(&format[2], L" (");
                PhInitFormatF(&format[3], physicalFraction, 2);
                PhInitFormatS(&format[4], L"%)");

                PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
            }
            break;
        case ID_STATUS_FREEMEMORY:
            {
                ULONG physicalFree;
                FLOAT physicalFreeFraction;
                PH_FORMAT format[5];

                if (!SystemStatistics.Performance)
                    break;

                physicalFree = SystemStatistics.Performance->AvailablePages;
                physicalFreeFraction = (FLOAT)physicalFree / PhSystemBasicInformation.NumberOfPhysicalPages * 100;

                PhInitFormatS(&format[0], PhLocalizeString(L"Free memory: "));
                PhInitFormatSize(&format[1], UInt32x32To64(physicalFree, PAGE_SIZE));
                PhInitFormatS(&format[2], L" (");
                PhInitFormatF(&format[3], physicalFreeFraction, 2);
                PhInitFormatS(&format[4], L"%)");

                PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
            }
            break;
        case ID_STATUS_NUMBEROFPROCESSES:
            {
                PH_FORMAT format[2];

                PhInitFormatS(&format[0], PhLocalizeString(L"Processes: "));
                PhInitFormatI64UGroupDigits(&format[1], SystemStatistics.NumberOfProcesses);

                PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
            }
            break;
        case ID_STATUS_NUMBEROFTHREADS:
            {
                PH_FORMAT format[2];

                PhInitFormatS(&format[0], PhLocalizeString(L"Threads: "));
                PhInitFormatI64UGroupDigits(&format[1], SystemStatistics.NumberOfThreads);

                PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
            }
            break;
        case ID_STATUS_NUMBEROFHANDLES:
            {
                PH_FORMAT format[2];

                PhInitFormatS(&format[0], PhLocalizeString(L"Handles: "));
                PhInitFormatI64UGroupDigits(&format[1], SystemStatistics.NumberOfHandles);

                PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
            }
            break;
        case ID_STATUS_IO_RO:
            {
                PH_FORMAT format[2];

                PhInitFormatS(&format[0], PhLocalizeString(L"I/O R+O: "));
                PhInitFormatSize(&format[1], (SystemStatistics.IoReadDelta.Delta + SystemStatistics.IoOtherDelta.Delta));

                PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
            }
            break;
        case ID_STATUS_IO_W:
            {
                PH_FORMAT format[2];

                PhInitFormatS(&format[0], PhLocalizeString(L"I/O W: "));
                PhInitFormatSize(&format[1], SystemStatistics.IoWriteDelta.Delta);

                PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
            }
            break;
        case ID_STATUS_MAX_CPU_PROCESS:
            {
                PPH_PROCESS_ITEM processItem;

                if (SystemStatistics.MaxCpuProcessId && (processItem = PhReferenceProcessItem(SystemStatistics.MaxCpuProcessId)))
                {
                    if (!PH_IS_FAKE_PROCESS_ID(processItem->ProcessId))
                    {
                        PH_FORMAT format[6];

                        PhInitFormatSR(&format[0], processItem->ProcessName->sr);
                        PhInitFormatS(&format[1], L" (");
                        PhInitFormatI64U(&format[2], HandleToUlong(processItem->ProcessId));
                        PhInitFormatS(&format[3], L"): ");
                        PhInitFormatF(&format[4], processItem->CpuUsage * 100, 2);
                        PhInitFormatS(&format[5], L"%");

                        PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
                    }
                    else
                    {
                        PH_FORMAT format[4];

                        PhInitFormatSR(&format[0], processItem->ProcessName->sr);
                        PhInitFormatS(&format[1], L": ");
                        PhInitFormatF(&format[2], processItem->CpuUsage * 100, 2);
                        PhInitFormatS(&format[3], L"%)");

                        PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
                    }

                    PhDereferenceObject(processItem);
                }
                else
                {
                    PH_FORMAT format[1];

                    PhInitFormatS(&format[0], L"-");

                    PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
                }
            }
            break;
        case ID_STATUS_MAX_IO_PROCESS:
            {
                PPH_PROCESS_ITEM processItem;

                if (SystemStatistics.MaxIoProcessId && (processItem = PhReferenceProcessItem(SystemStatistics.MaxIoProcessId)))
                {
                    if (!PH_IS_FAKE_PROCESS_ID(processItem->ProcessId))
                    {
                        PH_FORMAT format[5];

                        PhInitFormatSR(&format[0], processItem->ProcessName->sr);
                        PhInitFormatS(&format[1], L" (");
                        PhInitFormatI64U(&format[2], HandleToUlong(processItem->ProcessId));
                        PhInitFormatS(&format[3], L"): ");
                        PhInitFormatSize(&format[4], processItem->IoReadDelta.Delta + processItem->IoWriteDelta.Delta + processItem->IoOtherDelta.Delta);

                        PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
                    }
                    else
                    {
                        PH_FORMAT format[3];

                        PhInitFormatSR(&format[0], processItem->ProcessName->sr);
                        PhInitFormatS(&format[1], L": ");
                        PhInitFormatSize(&format[2], processItem->IoReadDelta.Delta + processItem->IoWriteDelta.Delta + processItem->IoOtherDelta.Delta);

                        PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
                    }

                    PhDereferenceObject(processItem);
                }
                else
                {
                    PH_FORMAT format[1];

                    PhInitFormatS(&format[0], L"-");

                    PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
                }
            }
            break;
        case ID_STATUS_NUMBEROFVISIBLEITEMS:
            {
                HWND tnHandle;

                if (tnHandle = GetCurrentTreeNewHandle())
                {
                    PH_FORMAT format[2];

                    PhInitFormatS(&format[0], PhLocalizeString(L"Visible: "));
                    PhInitFormatI64UGroupDigits(&format[1], TreeNew_GetFlatNodeCount(tnHandle));

                    PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
                }
                else
                {
                    PH_FORMAT format[1];

                    PhInitFormatS(&format[0], PhLocalizeString(L"Visible: N/A"));

                    PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
                }
            }
            break;
        case ID_STATUS_NUMBEROFSELECTEDITEMS:
            {
                HWND tnHandle;

                if (tnHandle = GetCurrentTreeNewHandle())
                {
                    PH_FORMAT format[2];

                    PhInitFormatS(&format[0], PhLocalizeString(L"Selected: "));
                    PhInitFormatI64UGroupDigits(&format[1], TreeNew_GetSelectedNodeCount(tnHandle));

                    PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
                }
                else
                {
                    PH_FORMAT format[1];

                    PhInitFormatS(&format[0], PhLocalizeString(L"Selected: N/A"));

                    PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
                }
            }
            break;
        case ID_STATUS_INTERVALSTATUS:
            {
                PH_FORMAT format[1];

                if (UpdateAutomatically)
                {
                    switch (PhGetIntegerSetting(SETTING_UPDATE_INTERVAL))
                    {
                    case 500:
                        PhInitFormatS(&format[0], PhLocalizeString(L"Interval: Fast"));
                        break;
                    case 1000:
                        PhInitFormatS(&format[0], PhLocalizeString(L"Interval: Normal"));
                        break;
                    case 2000:
                        PhInitFormatS(&format[0], PhLocalizeString(L"Interval: Below normal"));
                        break;
                    case 5000:
                        PhInitFormatS(&format[0], PhLocalizeString(L"Interval: Slow"));
                        break;
                    case 10000:
                        PhInitFormatS(&format[0], PhLocalizeString(L"Interval: Very slow"));
                        break;
                    default:
                        PhInitFormatS(&format[0], PhLocalizeString(L"Interval: N/A"));
                        break;
                    }
                }
                else
                {
                    PhInitFormatS(&format[0], PhLocalizeString(L"Interval: Paused"));
                }

                PhFormatToBuffer(format, RTL_NUMBER_OF(format), text[count], sizeof(text[count]), &textLength[count]);
            }
            break;
        case ID_STATUS_SELECTEDWORKINGSET:
            {
                PPH_PROCESS_ITEM* processes;
                ULONG numberOfProcesses;
                SIZE_T value = 0;
                PH_FORMAT format[2];

                PhGetSelectedAndPropagateProcessItems(&processes, &numberOfProcesses);
                PhReferenceObjects(processes, numberOfProcesses);

                for (ULONG j = 0; j < numberOfProcesses; j++)
                {
                    value += processes[j]->VmCounters.WorkingSetSize;
                }

                if (value)
                {
                    PhInitFormatS(&format[0], PhLocalizeString(L"Selected WS: "));
                    PhInitFormatSize(&format[1], value);
                    PhFormatToBuffer(format, 2, text[count], sizeof(text[count]), &textLength[count]);
                }
                else
                {
                    PhInitFormatS(&format[0], PhLocalizeString(L"Selected WS: N/A"));
                    PhFormatToBuffer(format, 1, text[count], sizeof(text[count]), &textLength[count]);
                }

                PhDereferenceObjects(processes, numberOfProcesses);
                PhFree(processes);
            }
            break;
        case ID_STATUS_SELECTEDPRIVATEBYTES:
            {
                PPH_PROCESS_ITEM* processes;
                ULONG numberOfProcesses;
                SIZE_T value = 0;
                PH_FORMAT format[2];

                PhGetSelectedAndPropagateProcessItems(&processes, &numberOfProcesses);
                PhReferenceObjects(processes, numberOfProcesses);

                for (ULONG j = 0; j < numberOfProcesses; j++)
                {
                    value += processes[j]->VmCounters.PagefileUsage;
                }

                if (value)
                {
                    PhInitFormatS(&format[0], PhLocalizeString(L"Selected private bytes: "));
                    PhInitFormatSize(&format[1], value);
                    PhFormatToBuffer(format, 2, text[count], sizeof(text[count]), &textLength[count]);
                }
                else
                {
                    PhInitFormatS(&format[0], PhLocalizeString(L"Selected private bytes: N/A"));
                    PhFormatToBuffer(format, 1, text[count], sizeof(text[count]), &textLength[count]);
                }

                PhDereferenceObjects(processes, numberOfProcesses);
                PhFree(processes);
            }
            break;
        case ID_STATUS_KSICOUNTER:
            {
                ULONG64 duration;
                ULONG64 durationDown;
                ULONG64 durationUp;
                PH_FORMAT format[6];

                PhQueryKphCounters(&duration, &durationDown, &durationUp);

                PhInitFormatS(&format[0], L"KSI: ");

                if (KsiLevel() == KphLevelNone)
                {
                    PhInitFormatS(&format[1], PhLocalizeString(L"not connected"));
                    PhFormatToBuffer(format, 2, text[count], sizeof(text[count]), &textLength[count]);
                }
                else
                {
                    PhInitFormatI64U(&format[1], duration);
                    PhInitFormatS(&format[2], PhLocalizeString(L", D "));
                    PhInitFormatI64U(&format[3], durationDown);
                    PhInitFormatS(&format[4], PhLocalizeString(L", U "));
                    PhInitFormatI64U(&format[5], durationUp);
                    PhFormatToBuffer(format, 6, text[count], sizeof(text[count]), &textLength[count]);
                }
            }
            break;
        }

        if (textLength[count] > sizeof(UNICODE_NULL))
            length = textLength[count] - sizeof(UNICODE_NULL);
        else
            length = 0;

        if (!GetTextExtentPoint32(hdc, text[count], (UINT)(length / sizeof(WCHAR)), &size))
            size.cx = 200;

        width = size.cx + horizontalPadding;

        if (resetMaxWidths)
            StatusBarMaxWidths[count] = 0;

        if (width > StatusBarMaxWidths[count])
            StatusBarMaxWidths[count] = width;

        count++;
    }

    SelectFont(hdc, oldFont);
    ReleaseDC(StatusBarHandle, hdc);

    // Note: Suspend redrawing until after updating the statusbar text
    // otherwise SB_SETTEXT repaints multiple times during our loop. (dmex)
    SendMessage(StatusBarHandle, WM_SETREDRAW, FALSE, 0);
    StatusBarUpdatePartWidths(StatusBarHandle);

    for (i = 0; i < count; i++)
    {
        WCHAR tooltipText[RTL_NUMBER_OF(text[i])] = L"";

        SendMessage(StatusBarHandle, SB_SETTEXT, i, (LPARAM)text[i]);
        SendMessage(StatusBarHandle, SB_GETTIPTEXT, MAKEWPARAM(i, RTL_NUMBER_OF(tooltipText)), (LPARAM)tooltipText);
        // SB_SETTIPTEXT copies the string. Keep the native tooltip alive across
        // refreshes and avoid replacing unchanged text while it is visible.
        if (wcscmp(tooltipText, text[i]) != 0)
            SendMessage(StatusBarHandle, SB_SETTIPTEXT, i, (LPARAM)text[i]);
    }

    SendMessage(StatusBarHandle, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(StatusBarHandle, NULL, TRUE);
    UpdateWindow(StatusBarHandle);
}
