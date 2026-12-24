/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2011-2016
 *     dmex    2017-2026
 *
 */

/*
 * This file contains the System Information framework. The "framework" handles creation, layout and
 * events for the top-level window itself. It manages the list of sections.
 *
 * A section is an object that provides information to the user about a type of system resource. The
 * CPU, Memory and I/O sections are added automatically to every System Information window. Plugins
 * can also add sections to the window. There are two views: summary and section. In summary view,
 * rows of graphs are displayed in the window, one graph for each section. The section is
 * responsible for providing the graph data and any text to draw on the left-hand side of the graph.
 * In section view, the graphs become mini-graphs on the left-hand side of the window. The section
 * displays its own embedded dialog in the remaining space. Any controls contained in this dialog,
 * including graphs, are the responsibility of the section.
 *
 * Users can enter section view by:
 * * Clicking on a graph or mini-graph.
 * * Pressing a number from 1 to 9.
 * * Using the tab or arrow keys to select a graph and pressing space or enter.
 *
 * Users can return to summary view by:
 * * Clicking "Back" on the left-hand side of the window.
 * * Pressing Backspace.
 * * Using the tab or arrow keys to select "Back" and pressing space or enter.
 */

#include <phapp.h>
#include <settings.h>
#include <sysinfo.h>
#include <sysinfop.h>
#include <sysinfopanelp.h>

#include <vssym32.h>

#include <mainwnd.h>
#include <guisup.h>
#include <graphstyles.h>
#include <phplug.h>
#include <phsettings.h>
#include <emenu.h>

HWND PhSipWindow = NULL;
static HANDLE PhSipThread = NULL;
static PPH_LIST PhSipDialogList = NULL;
static PH_EVENT InitializedEvent = PH_EVENT_INIT;
static PCWSTR InitialSectionName;
static RECT MinimumSize;
static PH_CALLBACK_REGISTRATION ProcessesUpdatedRegistration;
static PH_CALLBACK_REGISTRATION SettingsUpdatedRegistration;

static PPH_LIST SectionList;
static PH_SYSINFO_PARAMETERS CurrentParameters = {0};
static PH_SYSINFO_VIEW_TYPE CurrentView;
static PPH_SYSINFO_SECTION CurrentSection;
static HWND ContainerControl;
static LONG SectionContentWidth;
static LONG SectionWheelDelta;
static HWND SeparatorControl;
static HWND RestoreSummaryControl;
static WNDPROC RestoreSummaryControlOldWndProc;
static BOOLEAN RestoreSummaryControlHot;
static BOOLEAN RestoreSummaryControlHasFocus;
static BOOLEAN SysInfoHighContrast;
#if defined(SYSINFO_SCROLL_ANCHOR)
static ULONG SummaryScrollEnabled;
static LONG SummaryScrollOffset;
static LONG SummaryScrollMax;
static LONG SummaryScrollPage;
static LONG SummaryContentHeight;
static LONG SummaryGraphHeight;
static LONG SummaryGraphSpacing;
static LONG SummaryWheelDelta;
#endif

VOID PhSipLayoutSummaryView(VOID);
VOID PhSipLayoutSectionView(VOID);
static VOID PhSipUpdateMinimumSize(VOID);
static VOID PhpSipMeasureSectionWidth(VOID);
static VOID PhpSipEnsureWindowSize(VOID);


static VOID PhSipFillContainerBackground(
    _In_ HDC hdc,
    _In_ PRECT rect
    )
{
    switch (PhSiGetGraphPalette())
    {
    case PhSiGraphPaletteLight:
        SetDCBrushColor(hdc, GetSysColor(COLOR_WINDOW));
        FillRect(hdc, rect, PhStockDcBrush);
        break;
    case PhSiGraphPaletteDark:
        SetDCBrushColor(hdc, PhThemeWindowBackgroundColor);
        FillRect(hdc, rect, PhStockDcBrush);
        break;
    }
}

VOID PhSipSaveSectionOrder(
    VOID
    )
{
    PH_STRING_BUILDER sb;
    ULONG i;
    PPH_SYSINFO_SECTION section;
    PPH_STRING orderString;

    PhInitializeStringBuilder(&sb, 128);

    for (i = 0; i < SectionList->Count; i++)
    {
        section = SectionList->Items[i];
        PhAppendStringBuilder(&sb, &section->Name);
        if (i < SectionList->Count - 1)
            PhAppendCharStringBuilder(&sb, L',');
    }

    orderString = PhFinalStringBuilderString(&sb);
    PhSetStringSetting2(SETTING_SYSINFO_SECTION_ORDER, &orderString->sr);
    PhDereferenceObject(orderString);
}

VOID PhSipLoadSectionOrder(
    VOID
    )
{
    PPH_STRING orderSetting;
    PH_STRINGREF remainingPart;
    PH_STRINGREF part;
    PPH_LIST newSectionList;
    ULONG i;
    PPH_SYSINFO_SECTION section;

    orderSetting = PhaGetStringSetting(SETTING_SYSINFO_SECTION_ORDER);
    if (PhIsNullOrEmptyString(orderSetting))
        return;

    newSectionList = PhCreateList(SectionList->Count);
    remainingPart = orderSetting->sr;

    while (remainingPart.Length != 0)
    {
        if (!PhSplitStringRefAtChar(&remainingPart, L',', &part, &remainingPart))
        {
            part = remainingPart;
            remainingPart.Length = 0;
        }

        for (i = 0; i < SectionList->Count; i++)
        {
            section = SectionList->Items[i];

            if (PhEqualStringRef(&section->Name, &part, TRUE))
            {
                if (PhFindItemList(newSectionList, section) == ULONG_MAX)
                {
                    PhAddItemList(newSectionList, section);
                }
                break;
            }
        }
    }

    for (i = 0; i < SectionList->Count; i++)
    {
        section = SectionList->Items[i];
        if (PhFindItemList(newSectionList, section) == ULONG_MAX)
        {
            PhAddItemList(newSectionList, section);
        }
    }

    if (newSectionList->Count == SectionList->Count)
    {
        for (i = 0; i < SectionList->Count; i++)
        {
            SectionList->Items[i] = newSectionList->Items[i];
        }
    }

    PhDereferenceObject(newSectionList);
}

VOID PhSipShowSectionContextMenu(
    _In_ PPH_SYSINFO_SECTION Section,
    _In_ HWND WindowHandle,
    _In_ HWND TargetWindow,
    _In_ INT X,
    _In_ INT Y
    )
{
    PPH_EMENU menu;
    PPH_EMENU_ITEM moveUpItem;
    PPH_EMENU_ITEM moveDownItem;
    PPH_EMENU_ITEM selectedItem;
    ULONG index = ULONG_MAX;
    ULONG i;

    for (i = 0; i < SectionList->Count; i++)
    {
        if (SectionList->Items[i] == Section)
        {
            index = i;
            break;
        }
    }

    if (index == ULONG_MAX)
        return;

    menu = PhCreateEMenu();
    moveUpItem = PhCreateEMenuItem(0, 1, PhLocalizeString(L"Move Up"), NULL, NULL);
    moveDownItem = PhCreateEMenuItem(0, 2, PhLocalizeString(L"Move Down"), NULL, NULL);

    if (index == 0)
        moveUpItem->Flags |= PH_EMENU_DISABLED;
    if (index == SectionList->Count - 1)
        moveDownItem->Flags |= PH_EMENU_DISABLED;

    PhInsertEMenuItem(menu, moveUpItem, ULONG_MAX);
    PhInsertEMenuItem(menu, moveDownItem, ULONG_MAX);

    if (X == -1 && Y == -1)
    {
        RECT rect;
        GetWindowRect(TargetWindow, &rect);
        X = rect.left + (rect.right - rect.left) / 2;
        Y = rect.top + (rect.bottom - rect.top) / 2;
    }

    selectedItem = PhShowEMenu(
        menu,
        WindowHandle,
        PH_EMENU_SHOW_LEFTRIGHT,
        PH_ALIGN_LEFT | PH_ALIGN_TOP,
        X,
        Y
        );

    if (selectedItem)
    {
        if (selectedItem->Id == 1) // Move Up
        {
            SectionList->Items[index] = SectionList->Items[index - 1];
            SectionList->Items[index - 1] = Section;
            PhSipSaveSectionOrder();

            if (CurrentView == SysInfoSummaryView)
                PhSipLayoutSummaryView();
            else
                PhSipLayoutSectionView();

            InvalidateRect(PhSipWindow, NULL, TRUE);
        }
        else if (selectedItem->Id == 2) // Move Down
        {
            SectionList->Items[index] = SectionList->Items[index + 1];
            SectionList->Items[index + 1] = Section;
            PhSipSaveSectionOrder();

            if (CurrentView == SysInfoSummaryView)
                PhSipLayoutSummaryView();
            else
                PhSipLayoutSectionView();

            InvalidateRect(PhSipWindow, NULL, TRUE);
        }
    }

    PhDestroyEMenu(menu);
}

VOID PhShowSystemInformationDialog(
    _In_opt_ PCWSTR SectionName
    )
{
    InitialSectionName = SectionName;

    // The sysinfo thread clears PhSipWindow (WM_NCDESTROY) before its message
    // loop exits; if the window is gone, reap the old thread before recreating.
    if (PhSipThread && !ReadPointerAcquire(&PhSipWindow))
    {
        NtWaitForSingleObject(PhSipThread, FALSE, NULL);
        NtClose(PhSipThread);
        PhSipThread = NULL;
    }

    if (!PhSipThread)
    {
        PhResetEvent(&InitializedEvent);

        if (!NT_SUCCESS(PhCreateThreadEx(&PhSipThread, PhSipSysInfoThreadStart, NULL)))
        {
            PhShowStatus(PhMainWndHandle, PhLocalizeString(L"Unable to create the window."), 0, ERROR_OUTOFMEMORY);
            return;
        }

        PhWaitForEvent(&InitializedEvent, NULL);
    }

    SendMessage(PhSipWindow, SI_MSG_SYSINFO_ACTIVATE, (WPARAM)SectionName, 0);
}

_Function_class_(USER_THREAD_START_ROUTINE)
NTSTATUS PhSipSysInfoThreadStart(
    _In_ PVOID Parameter
    )
{
    PH_AUTO_POOL autoPool;
    BOOL result;
    MSG message;
    HACCEL acceleratorTable;
    BOOLEAN processed;
    HWND windowHandle;

    PhInitializeAutoPool(&autoPool);

    windowHandle = PhCreateDialog(
        PhInstanceHandle,
        MAKEINTRESOURCE(IDD_SYSINFO),
        NULL,
        PhSipSysInfoDialogProc,
        NULL
        );

    PhSipWindow = windowHandle;

    PhSetEvent(&InitializedEvent);

    acceleratorTable = LoadAccelerators(PhInstanceHandle, MAKEINTRESOURCE(IDR_SYSINFO_ACCEL));

    while (result = GetMessage(&message, NULL, 0, 0))
    {
        if (result == INT_ERROR)
            break;

        processed = FALSE;

        if (
            message.hwnd == windowHandle ||
            IsChild(windowHandle, message.hwnd)
            )
        {
            if (TranslateAccelerator(windowHandle, acceleratorTable, &message))
                processed = TRUE;
        }

        if (!processed && PhSipDialogList)
        {
            ULONG i;

            for (i = 0; i < PhSipDialogList->Count; i++)
            {
                if (IsDialogMessage((HWND)PhSipDialogList->Items[i], &message))
                {
                    processed = TRUE;
                    break;
                }
            }
        }

        if (!processed)
        {
            if (!IsDialogMessage(windowHandle, &message))
            {
                TranslateMessage(&message);
                DispatchMessage(&message);
            }
        }

        PhDrainAutoPool(&autoPool);
    }

    PhDeleteAutoPool(&autoPool);

    // Note: PhSipWindow is cleared during WM_NCDESTROY, and PhSipThread is
    // reaped by PhShowSystemInformationDialog on the main thread. Clearing
    // them here would race the main thread's create/reuse path. (dmex)

    if (PhSipDialogList)
    {
        PhDereferenceObject(PhSipDialogList);
        PhSipDialogList = NULL;
    }

    return STATUS_SUCCESS;
}

_Function_class_(DLGPROC)
INT_PTR CALLBACK PhSipSysInfoDialogProc(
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
            PhSipWindow = hwndDlg;
            PhSipOnInitDialog();
        }
        break;
    case WM_DESTROY:
        {
            PhSipOnDestroy();
        }
        break;
    case WM_NCDESTROY:
        {
            PhSipOnNcDestroy();
        }
        break;
    case WM_NCACTIVATE:
        {
            COLORREF borderColor = PhGetWindowActiveBorderColor((BOOLEAN)wParam);
            if (borderColor)
                PhSetWindowBorderColor(hwndDlg, borderColor);
        }
        break;
    case WM_SYSCOMMAND:
        {
            if (PhSipOnSysCommand((ULONG)wParam, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)))
                return 0;
        }
        break;
    case WM_SIZE:
        {
            PhSipOnSize(hwndDlg, (UINT)wParam, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        }
        break;
    case WM_VSCROLL:
        {
#if defined(SYSINFO_SCROLL_ANCHOR)
            if (PhSipSummaryScrollEnabled())
            {
                PhSipHandleSummaryVScroll(wParam);
                return 0;
            }
#endif
        }
        break;
    case WM_MOUSEWHEEL:
        {
#if defined(SYSINFO_SCROLL_ANCHOR)
            if (PhSipSummaryScrollEnabled())
            {
                PhSipHandleSummaryMouseWheel(wParam);
                return 0;
            }
#endif
        }
        break;
    case WM_GETMINMAXINFO:
        if (PhSipWindow == hwndDlg && MinimumSize.right && MinimumSize.bottom)
        {
            LPMINMAXINFO limits = (LPMINMAXINFO)lParam;

            limits->ptMinTrackSize.x = max(limits->ptMinTrackSize.x, MinimumSize.right);
            limits->ptMinTrackSize.y = max(limits->ptMinTrackSize.y, MinimumSize.bottom);
            return TRUE;
        }
        break;
    case WM_SIZING:
        {
            PhSipOnSizing((ULONG)wParam, (PRECT)lParam);
        }
        break;
    case WM_THEMECHANGED:
    case WM_SYSCOLORCHANGE:
        {
            PhSipOnThemeChanged();
        }
        break;
    case WM_COMMAND:
        {
            PhSipOnCommand((HWND)lParam, LOWORD(wParam), HIWORD(wParam));
        }
        break;
    case WM_NOTIFY:
        {
            LRESULT result;

            if (PhSipOnNotify((NMHDR *)lParam, &result))
            {
                SetWindowLongPtr(hwndDlg, DWLP_MSGRESULT, result);
                return TRUE;
            }
        }
        break;
    case WM_DRAWITEM:
        {
            if (PhSipOnDrawItem(wParam, (DRAWITEMSTRUCT *)lParam))
                return TRUE;
        }
        break;
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
        {
            SetBkMode((HDC)wParam, TRANSPARENT);

            if (PhEnableThemeSupport)
            {
                switch (PhSiGetGraphPalette())
                {
                case PhSiGraphPaletteLight:
                    SetTextColor((HDC)wParam, RGB(0x0, 0x0, 0x0));
                    SetDCBrushColor((HDC)wParam, RGB(0xef, 0xef, 0xef)); // GetSysColor(COLOR_WINDOW)
                    break;
                case PhSiGraphPaletteDark:
                    SetTextColor((HDC)wParam, RGB(0xff, 0xff, 0xff));
                    SetDCBrushColor((HDC)wParam, PhThemeWindowBackgroundColor); // RGB(30, 30, 30));
                    break;
                }
            }
            else
            {
                SetTextColor((HDC)wParam, GetSysColor(COLOR_WINDOWTEXT));
                SetDCBrushColor((HDC)wParam, GetSysColor(COLOR_WINDOW));
            }

            return (INT_PTR)PhStockDcBrush;
        }
        break;
    case WM_DPICHANGED:
        {
            PhSipInitializeParameters();
            PhSipUpdateThemeData();
            PhSipUpdateMinimumSize();

            if (SectionList)
            {
                for (ULONG i = 0; i < SectionList->Count; i++)
                {
                    PPH_SYSINFO_SECTION section = SectionList->Items[i];

                    if (section->DialogHandle)
                    {
                        section->Callback(section, SysInfoDpiChanged, UlongToPtr(LOWORD(wParam)), NULL);
                    }
                }
            }

            PhpSipMeasureSectionWidth();
            PhSipOnSize(hwndDlg, 0, 0, 0);
        }
        break;
    }

    if (uMsg >= SI_MSG_SYSINFO_FIRST && uMsg <= SI_MSG_SYSINFO_LAST)
    {
        PhSipOnUserMessage(uMsg, wParam, lParam);
    }

    return FALSE;
}

// The footer dialogs have fixed columns. Only the detail pane scrolls on a
// narrow monitor, keeping the section list and the Back action in reach.
static VOID PhpSipScrollSection(
    _In_ HWND WindowHandle,
    _In_ WPARAM Command,
    _In_ LONG Steps
    )
{
    SCROLLINFO scroll = { sizeof(SCROLLINFO), SIF_ALL };
    LONG step = PhScaleToDisplay(32 * Steps, CurrentParameters.WindowDpi);

    if (!CurrentSection || !CurrentSection->DialogHandle ||
        !GetScrollInfo(WindowHandle, SB_HORZ, &scroll))
        return;

    switch (LOWORD(Command))
    {
    case SB_LINELEFT: scroll.nPos -= step; break;
    case SB_LINERIGHT: scroll.nPos += step; break;
    case SB_PAGELEFT: scroll.nPos -= (LONG)scroll.nPage; break;
    case SB_PAGERIGHT: scroll.nPos += (LONG)scroll.nPage; break;
    case SB_LEFT: scroll.nPos = scroll.nMin; break;
    case SB_RIGHT: scroll.nPos = scroll.nMax; break;
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION:
        scroll.nPos = scroll.nTrackPos;
        break;
    default:
        return;
    }

    scroll.fMask = SIF_POS;
    scroll.nPos = SetScrollInfo(WindowHandle, SB_HORZ, &scroll, TRUE);
    SetWindowPos(CurrentSection->DialogHandle, NULL,
        CurrentParameters.WindowPadding - scroll.nPos, CurrentParameters.WindowPadding,
        0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOZORDER);
}

_Function_class_(DLGPROC)
INT_PTR CALLBACK PhSipContainerDialogProc(
    _In_ HWND WindowHandle,
    _In_ UINT WindowMessage,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
    switch (WindowMessage)
    {
    case WM_INITDIALOG:
        {
            PhSetWindowStyle(WindowHandle, WS_CLIPCHILDREN, WS_CLIPCHILDREN);
        }
        break;
    case WM_HSCROLL:
        if (!lParam)
        {
            PhpSipScrollSection(WindowHandle, wParam, 1);
            return TRUE;
        }
        break;
    case WM_MOUSEHWHEEL:
    case WM_MOUSEWHEEL:
        if ((WindowMessage == WM_MOUSEHWHEEL || (GET_KEYSTATE_WPARAM(wParam) & MK_SHIFT)) &&
            (PhGetWindowStyle(WindowHandle) & WS_HSCROLL))
        {
            LONG delta = GET_WHEEL_DELTA_WPARAM(wParam);

            if (WindowMessage == WM_MOUSEWHEEL)
                delta = -delta;

            SectionWheelDelta += delta;
            if (abs(SectionWheelDelta) >= WHEEL_DELTA)
            {
                LONG steps = SectionWheelDelta / WHEEL_DELTA;

                SectionWheelDelta %= WHEEL_DELTA;
                PhpSipScrollSection(WindowHandle, steps > 0 ? SB_LINERIGHT : SB_LINELEFT, abs(steps));
            }
            return TRUE;
        }
        break;
    case WM_ERASEBKGND:
        {
            RECT clipRect;

            SetBkMode((HDC)wParam, TRANSPARENT);

            if (GetClipBox((HDC)wParam, &clipRect) <= NULLREGION)
                return TRUE;

            PhSipFillContainerBackground((HDC)wParam, &clipRect);

            return TRUE;
        }
        break;
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
        {
            SetBkMode((HDC)wParam, TRANSPARENT);

            if (PhEnableThemeSupport)
            {
                switch (PhSiGetGraphPalette())
                {
                case PhSiGraphPaletteLight:
                    SetTextColor((HDC)wParam, RGB(0x0, 0x0, 0x0));
                    SetDCBrushColor((HDC)wParam, GetSysColor(COLOR_WINDOW));
                    break;
                case PhSiGraphPaletteDark:
                    SetTextColor((HDC)wParam, RGB(0xff, 0xff, 0xff));
                    SetDCBrushColor((HDC)wParam, PhThemeWindowBackgroundColor);
                    break;
                }
            }
            else
            {
                SetTextColor((HDC)wParam, GetSysColor(COLOR_WINDOWTEXT));
                SetDCBrushColor((HDC)wParam, GetSysColor(COLOR_WINDOW));
            }

            return (INT_PTR)PhStockDcBrush;
        }
        break;
    }

    return FALSE;
}

VOID PhSipOnInitDialog(
    VOID
    )
{
    PH_STRINGREF sectionName;
    PPH_SYSINFO_SECTION section;

    PhSetApplicationWindowIcon(PhSipWindow);

    PhSetControlTheme(PhSipWindow, L"explorer");
    PhSetWindowStyle(PhSipWindow, WS_CLIPCHILDREN, WS_CLIPCHILDREN);

    PhRegisterCallback(
        PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent),
        PhSipSysInfoUpdateHandler,
        PhSipWindow,
        &ProcessesUpdatedRegistration
        );
    PhRegisterCallback(
        PhGetGeneralCallback(GeneralCallbackSettingsUpdated),
        PhSipSysInfoSettingsCallback,
        PhSipWindow,
        &SettingsUpdatedRegistration
        );

    ContainerControl = PhCreateDialog(
        PhInstanceHandle,
        MAKEINTRESOURCE(IDD_CONTAINER),
        PhSipWindow,
        PhSipContainerDialogProc,
        NULL
        );

    PhSipUpdateThemeData();

    SectionList = PhCreateList(8);
    PhSipInitializeParameters();
    CurrentView = SysInfoSummaryView;
    CurrentSection = NULL;
    SectionContentWidth = 0;

    PhSipCreateInternalSection(L"CPU", 0, PhSipCpuSectionCallback);
    PhSipCreateInternalSection(L"Memory", 0, PhSipMemorySectionCallback);
    PhSipCreateInternalSection(L"I/O", 0, PhSipIoSectionCallback);

    if (PhPluginsEnabled)
    {
        PH_PLUGIN_SYSINFO_POINTERS pointers;

        pointers.WindowHandle = PhSipWindow;
        pointers.CreateSection = PhSipCreateSection;
        pointers.FindSection = PhSipFindSection;
        pointers.EnterSectionView = PhSipEnterSectionView;
        pointers.RestoreSummaryView = PhSipRestoreSummaryView;
        PhInvokeCallback(PhGetGeneralCallback(GeneralCallbackSystemInformationInitializing), &pointers);
    }

    PhSipLoadSectionOrder();

    SeparatorControl = PhCreateWindow(
        WC_STATIC,
        NULL,
        WS_CHILD | WS_CLIPSIBLINGS | SS_OWNERDRAW,
        0,
        0,
        0,
        0,
        PhSipWindow,
        NULL,
        NULL,
        NULL
        );
    RestoreSummaryControl = PhCreateWindow(
        WC_STATIC,
        PhLocalizeString(L"Back to overview"),
        WS_CHILD | WS_CLIPSIBLINGS | WS_TABSTOP | SS_OWNERDRAW | SS_NOTIFY,
        0,
        0,
        0,
        0,
        PhSipWindow,
        NULL,
        NULL,
        NULL
        );

    SummaryScrollEnabled = PhGetIntegerSetting(SETTING_SYSINFO_WINDOW_SCROLL_ENABLED);

    RestoreSummaryControlOldWndProc = PhGetWindowProcedure(RestoreSummaryControl);
    PhSetWindowProcedure(RestoreSummaryControl, PhSipPanelHookWndProc);
    RestoreSummaryControlHot = FALSE;
    RestoreSummaryControlHasFocus = FALSE;
    SummaryScrollOffset = 0;
    SummaryWheelDelta = 0;

    PhSipUpdateMinimumSize();

    if (PhValidWindowPlacementFromSetting(SETTING_SYSINFO_WINDOW_POSITION))
        PhLoadWindowPlacementFromSetting(SETTING_SYSINFO_WINDOW_POSITION, SETTING_SYSINFO_WINDOW_SIZE, PhSipWindow);
    else
    {
        PhpSipEnsureWindowSize();
        PhCenterWindow(PhSipWindow, NULL);
    }

    if (InitialSectionName)
        PhInitializeStringRefLongHint(&sectionName, InitialSectionName);
    else
        sectionName = PhaGetStringSetting(SETTING_SYSINFO_WINDOW_SECTION)->sr;

    if (sectionName.Length != 0 && (section = PhSipFindSection(&sectionName)))
    {
        PhSipEnterSectionView(section);
    }

    PhRegisterWindowCallback(PhSipWindow, PH_PLUGIN_WINDOW_EVENT_TYPE_TOPMOST, NULL);

    //PhInitializeWindowTheme(PhSipWindow, PhEnableThemeSupport);
    PhInitializeThemeWindowFrame(PhSipWindow);

    PhSipOnSize(PhSipWindow, 0, 0, 0);
    PhSipOnUserMessage(SI_MSG_SYSINFO_UPDATE, 0, 0);
}

VOID PhSipOnDestroy(
    VOID
    )
{
    PhUnregisterWindowCallback(PhSipWindow);
    PhUnregisterCallback(PhGetGeneralCallback(GeneralCallbackSettingsUpdated), &SettingsUpdatedRegistration);
    PhUnregisterCallback(PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent), &ProcessesUpdatedRegistration);

    if (CurrentSection)
        PhSetStringSetting2(SETTING_SYSINFO_WINDOW_SECTION, &CurrentSection->Name);
    else
        PhSetStringSetting(SETTING_SYSINFO_WINDOW_SECTION, L"");

    PhSaveWindowPlacementToSetting(SETTING_SYSINFO_WINDOW_POSITION, SETTING_SYSINFO_WINDOW_SIZE, PhSipWindow);
    PhSipSaveWindowState();

    PostQuitMessage(0);
}

VOID PhSipOnNcDestroy(
    VOID
    )
{
    ULONG i;
    PPH_SYSINFO_SECTION section;

    for (i = 0; i < SectionList->Count; i++)
    {
        section = SectionList->Items[i];
        PhSipDestroySection(section);
    }

    PhDereferenceObject(SectionList);
    SectionList = NULL;
    PhSipDeleteParameters();

    // Publish the window teardown last so the main thread's
    // PhShowSystemInformationDialog reaps this thread and recreates the
    // window instead of activating a destroyed handle. (dmex)
    WritePointerRelease(&PhSipWindow, NULL);
}

BOOLEAN PhSipOnSysCommand(
    _In_ ULONG Type,
    _In_ LONG CursorScreenX,
    _In_ LONG CursorScreenY
    )
{
    switch (Type)
    {
    case SC_MINIMIZE:
        {
            // Save the current window state because we may not have a chance to later.
            PhSipSaveWindowState();
        }
        break;
    }

    return FALSE;
}

VOID PhSipOnSize(
    _In_ HWND WindowHandle,
    _In_ UINT State,
    _In_ LONG Width,
    _In_ LONG Height
    )
{
    if (State != SIZE_MINIMIZED)
    {
        if (SectionList && SectionList->Count != 0)
        {
            if (CurrentView == SysInfoSummaryView)
                PhSipLayoutSummaryView();
            else if (CurrentView == SysInfoSectionView)
                PhSipLayoutSectionView();
        }
    }
}

static VOID PhSipUpdateMinimumSize(VOID)
{
    RECT frame;
    RECT client;
    PH_RECTANGLE size = { 0 };

    // The content area must fit a complete graph page in addition to the rail.
    // Wider hardware footers can scroll without imposing their width on the overview.
    SetRect(&MinimumSize, 0, 0, 340, 290);
    MapDialogRect(PhSipWindow, &MinimumSize);
    MinimumSize.right += CurrentParameters.SmallGraphWidth + CurrentParameters.SmallGraphPadding +
        CurrentParameters.PanelWidth + CurrentParameters.SeparatorWidth + 4 * CurrentParameters.WindowPadding;
    MinimumSize.bottom += 2 * CurrentParameters.WindowPadding;
    if (PhGetWindowRect(PhSipWindow, &frame) && PhGetClientRect(PhSipWindow, &client))
    {
        MinimumSize.right += frame.right - frame.left - client.right;
        MinimumSize.bottom += frame.bottom - frame.top - client.bottom;
    }

    PhRectToRectangle(&size, &MinimumSize);
    PhAdjustRectangleToWorkingArea(PhSipWindow, &size);
    MinimumSize.right = size.Width;
    MinimumSize.bottom = size.Height;
}

static VOID PhpSipEnsureWindowSize(VOID)
{
    RECT rect;
    PH_RECTANGLE size;

    if (IsZoomed(PhSipWindow) || IsIconic(PhSipWindow) || !PhGetWindowRect(PhSipWindow, &rect))
        return;

    PhRectToRectangle(&size, &rect);
    if (size.Width >= MinimumSize.right && size.Height >= MinimumSize.bottom)
        return;

    size.Width = max(size.Width, MinimumSize.right);
    size.Height = max(size.Height, MinimumSize.bottom);
    PhAdjustRectangleToWorkingArea(PhSipWindow, &size);
    SetWindowPos(PhSipWindow, NULL, size.Left, size.Top, size.Width, size.Height, SWP_NOZORDER | SWP_NOACTIVATE);
}

VOID PhSipOnSizing(
    _In_ ULONG Edge,
    _In_ PRECT DragRectangle
    )
{
    PhResizingMinimumSize(DragRectangle, Edge, MinimumSize.right, MinimumSize.bottom);
}

VOID PhSipOnThemeChanged(
    VOID
    )
{
    PhSipUpdateThemeData();

    if (SectionList)
    {
        PhSipUpdateColorParameters();
        RedrawWindow(PhSipWindow, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }
}

VOID PhSipOnCommand(
    _In_ HWND HwndControl,
    _In_ ULONG Id,
    _In_ ULONG Code
    )
{
    switch (Id)
    {
    case IDCANCEL:
        DestroyWindow(PhSipWindow);
        break;
    case IDC_BACK:
        {
            PhSipRestoreSummaryView();
        }
        break;
    case IDC_REFRESH:
        {
            SystemInformer_Refresh();
        }
        break;
    case IDC_PAUSE:
        {
            SystemInformer_SetUpdateAutomatically(!SystemInformer_GetUpdateAutomatically());
        }
        break;
    case IDC_MAXSCREEN:
        {
            static WINDOWPLACEMENT windowLayout = { sizeof(WINDOWPLACEMENT) };
            ULONG windowStyle = PhGetWindowStyle(PhSipWindow);

            if (FlagOn(windowStyle, WS_OVERLAPPEDWINDOW))
            {
                MONITORINFO info = { sizeof(MONITORINFO) };

                if (
                    GetWindowPlacement(PhSipWindow, &windowLayout) &&
                    GetMonitorInfo(MonitorFromWindow(PhSipWindow, MONITOR_DEFAULTTOPRIMARY), &info)
                    )
                {
                    PhSetWindowStyle(PhSipWindow, WS_OVERLAPPEDWINDOW, 0);
                    SetWindowPos(
                        PhSipWindow,
                        HWND_TOPMOST,
                        info.rcMonitor.left,
                        info.rcMonitor.top,
                        (info.rcMonitor.right - info.rcMonitor.left),
                        (info.rcMonitor.bottom - info.rcMonitor.top),
                        SWP_NOOWNERZORDER | SWP_FRAMECHANGED
                        );
                }
            }
            else
            {
                PhSetWindowStyle(PhSipWindow, WS_OVERLAPPEDWINDOW, WS_OVERLAPPEDWINDOW);
                SetWindowPlacement(PhSipWindow, &windowLayout);
                SetWindowPos(PhSipWindow, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            }
        }
        break;
    }

    if (SectionList && Id >= ID_DIGIT1 && Id <= ID_DIGIT9)
    {
        ULONG index;

        index = Id - ID_DIGIT1;

        if (index < SectionList->Count)
            PhSipEnterSectionView(SectionList->Items[index]);
    }

    if (SectionList && Code == STN_CLICKED)
    {
        ULONG i;
        PPH_SYSINFO_SECTION section;

        for (i = 0; i < SectionList->Count; i++)
        {
            section = SectionList->Items[i];

            if (Id == section->PanelId)
            {
                PhSipEnterSectionView(section);
                break;
            }
        }
    }

    if (HwndControl == RestoreSummaryControl)
    {
        if (Code == STN_CLICKED)
        {
            PhSipRestoreSummaryView();
        }
    }
}

_Function_class_(PH_GRAPH_MESSAGE_CALLBACK)
BOOLEAN NTAPI PhSipGraphCallback(
    _In_ HWND GraphHandle,
    _In_ ULONG GraphMessage,
    _In_ PVOID Parameter1,
    _In_ PVOID Parameter2,
    _In_ PVOID Context
    )
{
    switch (GraphMessage)
    {
    case GCN_GETDRAWINFO:
        {
            PPH_GRAPH_GETDRAWINFO getDrawInfo = (PPH_GRAPH_GETDRAWINFO)Parameter1;
            PPH_GRAPH_DRAW_INFO drawInfo = getDrawInfo->DrawInfo;
            PPH_SYSINFO_SECTION section = (PPH_SYSINFO_SECTION)Context;

            section->Callback(section, SysInfoGraphGetDrawInfo, drawInfo, NULL);

            if (CurrentView == SysInfoSectionView)
            {
                drawInfo->Flags &= ~(PH_GRAPH_USE_GRID_X | PH_GRAPH_USE_GRID_Y | PH_GRAPH_LABEL_MAX_Y);
            }
            else
            {
                LONG badWidth = CurrentParameters.PanelWidth;

                // Try not to draw max data point labels that will get covered by the
                // fade-out part of the graph.
                if (badWidth < drawInfo->Width)
                    drawInfo->LabelMaxYIndexLimit = (drawInfo->Width - badWidth) / 2;
                else
                    drawInfo->LabelMaxYIndexLimit = ULONG_MAX;
            }
        }
        break;
    case GCN_GETTOOLTIPTEXT:
        {
            PPH_GRAPH_GETTOOLTIPTEXT getTooltipText = (PPH_GRAPH_GETTOOLTIPTEXT)Parameter1;
            PPH_SYSINFO_SECTION section = (PPH_SYSINFO_SECTION)Context;

            if (getTooltipText->Index < getTooltipText->TotalCount)
            {
                PH_SYSINFO_GRAPH_GET_TOOLTIP_TEXT graphGetTooltipText;

                graphGetTooltipText.Index = getTooltipText->Index;
                PhInitializeEmptyStringRef(&graphGetTooltipText.Text);

                section->Callback(section, SysInfoGraphGetTooltipText, &graphGetTooltipText, NULL);

                getTooltipText->Text = graphGetTooltipText.Text;
            }
        }
        break;
    case GCN_DRAWPANEL:
        {
            PPH_GRAPH_DRAWPANEL drawPanel = (PPH_GRAPH_DRAWPANEL)Parameter1;
            PPH_SYSINFO_SECTION section = (PPH_SYSINFO_SECTION)Context;

            if (CurrentView == SysInfoSummaryView)
            {
                PhSipDrawPanel(section, drawPanel->hdc, &drawPanel->Rect);
            }
        }
        break;
    case GCN_MOUSEEVENT:
        {
            PPH_GRAPH_MOUSEEVENT mouseEvent = (PPH_GRAPH_MOUSEEVENT)Parameter1;
            PPH_SYSINFO_SECTION section = (PPH_SYSINFO_SECTION)Context;

            if (mouseEvent->Message == WM_LBUTTONDOWN)
            {
                PhSipEnterSectionView(section);
            }
        }
        break;
    }

    return TRUE;
}

_Success_(return)
BOOLEAN PhSipOnNotify(
    _In_ NMHDR *Header,
    _Out_ LRESULT *Result
    )
{
    switch (Header->code)
    {
    case GCN_GETDRAWINFO:
        {
            PPH_GRAPH_GETDRAWINFO getDrawInfo = (PPH_GRAPH_GETDRAWINFO)Header;
            PPH_GRAPH_DRAW_INFO drawInfo = getDrawInfo->DrawInfo;
            ULONG i;
            PPH_SYSINFO_SECTION section;

            for (i = 0; i < SectionList->Count; i++)
            {
                section = SectionList->Items[i];

                if (getDrawInfo->Header.hwndFrom == section->GraphHandle)
                {
                    section->Callback(section, SysInfoGraphGetDrawInfo, drawInfo, NULL);

                    if (CurrentView == SysInfoSectionView)
                    {
                        drawInfo->Flags &= ~(PH_GRAPH_USE_GRID_X | PH_GRAPH_USE_GRID_Y | PH_GRAPH_LABEL_MAX_Y);
                    }
                    else
                    {
                        LONG badWidth = CurrentParameters.PanelWidth;

                        // Try not to draw max data point labels that will get covered by the
                        // fade-out part of the graph.
                        if (badWidth < drawInfo->Width)
                            drawInfo->LabelMaxYIndexLimit = (drawInfo->Width - badWidth) / 2;
                        else
                            drawInfo->LabelMaxYIndexLimit = ULONG_MAX;
                    }

                    break;
                }
            }
        }
        break;
    case GCN_GETTOOLTIPTEXT:
        {
            PPH_GRAPH_GETTOOLTIPTEXT getTooltipText = (PPH_GRAPH_GETTOOLTIPTEXT)Header;
            ULONG i;
            PPH_SYSINFO_SECTION section;

            if (getTooltipText->Index < getTooltipText->TotalCount)
            {
                for (i = 0; i < SectionList->Count; i++)
                {
                    section = SectionList->Items[i];

                    if (getTooltipText->Header.hwndFrom == section->GraphHandle)
                    {
                        PH_SYSINFO_GRAPH_GET_TOOLTIP_TEXT graphGetTooltipText;

                        graphGetTooltipText.Index = getTooltipText->Index;
                        PhInitializeEmptyStringRef(&graphGetTooltipText.Text);

                        section->Callback(section, SysInfoGraphGetTooltipText, &graphGetTooltipText, NULL);

                        getTooltipText->Text = graphGetTooltipText.Text;

                        break;
                    }
                }
            }
        }
        break;
    case GCN_DRAWPANEL:
        {
            PPH_GRAPH_DRAWPANEL drawPanel = (PPH_GRAPH_DRAWPANEL)Header;
            ULONG i;
            PPH_SYSINFO_SECTION section;

            if (CurrentView == SysInfoSummaryView)
            {
                for (i = 0; i < SectionList->Count; i++)
                {
                    section = SectionList->Items[i];

                    if (drawPanel->Header.hwndFrom == section->GraphHandle)
                    {
                        PhSipDrawPanel(section, drawPanel->hdc, &drawPanel->Rect);
                        break;
                    }
                }
            }
        }
        break;
    case GCN_MOUSEEVENT:
        {
            PPH_GRAPH_MOUSEEVENT mouseEvent = (PPH_GRAPH_MOUSEEVENT)Header;
            ULONG i;
            PPH_SYSINFO_SECTION section;

            for (i = 0; i < SectionList->Count; i++)
            {
                section = SectionList->Items[i];

                if (mouseEvent->Header.hwndFrom == section->GraphHandle)
                {
                    if (mouseEvent->Message == WM_LBUTTONDOWN)
                    {
                        PhSipEnterSectionView(section);
                    }

                    break;
                }
            }
        }
        break;
    }

    return FALSE;
}

BOOLEAN PhSipOnDrawItem(
    _In_ ULONG_PTR Id,
    _In_ PDRAWITEMSTRUCT DrawItemStruct
    )
{
    ULONG i;
    PPH_SYSINFO_SECTION section;

    if (DrawItemStruct->hwndItem == RestoreSummaryControl)
    {
        PhSipDrawRestoreSummaryPanel(DrawItemStruct);
        return TRUE;
    }
    else if (DrawItemStruct->hwndItem == SeparatorControl)
    {
        PhSipDrawSeparator(DrawItemStruct);
        return TRUE;
    }

    for (i = 0; i < SectionList->Count; i++)
    {
        section = SectionList->Items[i];

        if (Id == section->PanelId)
        {
            PhSipDrawPanel(section, DrawItemStruct->hDC, &DrawItemStruct->rcItem);
            return TRUE;
        }
    }

    return FALSE;
}

VOID PhSipOnUserMessage(
    _In_ ULONG Message,
    _In_ ULONG_PTR WParam,
    _In_ ULONG_PTR LParam
    )
{
    switch (Message)
    {
    case SI_MSG_SYSINFO_ACTIVATE:
        {
            PWSTR sectionName = (PWSTR)WParam;

            if (SectionList && sectionName)
            {
                PH_STRINGREF sectionNameSr;
                PPH_SYSINFO_SECTION section;

                PhInitializeStringRefLongHint(&sectionNameSr, sectionName);
                section = PhSipFindSection(&sectionNameSr);

                if (section)
                    PhSipEnterSectionView(section);
                else
                    PhSipRestoreSummaryView();
            }

            if (IsMinimized(PhSipWindow))
                ShowWindow(PhSipWindow, SW_RESTORE);
            else if (!IsWindowVisible(PhSipWindow) &&
                PhGetIntegerSetting(SETTING_SYSINFO_WINDOW_STATE) == SW_MAXIMIZE)
                ShowWindow(PhSipWindow, SW_SHOWMAXIMIZED);
            else
                ShowWindow(PhSipWindow, SW_SHOW);

            SetForegroundWindow(PhSipWindow);
        }
        break;
    case SI_MSG_SYSINFO_UPDATE:
        {
            ULONG i;
            PPH_SYSINFO_SECTION section;

            if (SectionList)
            {
                for (i = 0; i < SectionList->Count; i++)
                {
                    section = SectionList->Items[i];

                    section->Callback(section, SysInfoTick, NULL, NULL);

                    section->GraphState.Valid = FALSE;
                    section->GraphState.TooltipIndex = ULONG_MAX;
                    Graph_Update(section->GraphHandle);

                    InvalidateRect(section->PanelHandle, NULL, FALSE);
                }
            }
        }
        break;
    case SI_MSG_SYSINFO_CHANGE_SETTINGS:
        {
            ULONG i;
            PPH_SYSINFO_SECTION section;
            PH_GRAPH_OPTIONS options;
            HDC hdc;
            HFONT oldFont;
            LONG oldPanelWidth = CurrentParameters.PanelWidth;

            // A new maximum size unit can change the longest formatted value
            // without recreating the window. Re-measure and keep the existing
            // detail-area minimum width when this private setting changes.
            hdc = GetDC(PhSipWindow);
            oldFont = SelectFont(hdc, CurrentParameters.Font);
            CurrentParameters.PanelWidth = PhpMeasureSysInfoIoPanelWidth(
                hdc,
                CurrentParameters.MediumFontAverageWidth * 10,
                CurrentParameters.SmallGraphPadding + CurrentParameters.PanelPadding * 2
                );
            SelectFont(hdc, oldFont);
            ReleaseDC(PhSipWindow, hdc);
            PhSipUpdateMinimumSize();
            SummaryScrollEnabled = PhGetIntegerSetting(SETTING_SYSINFO_WINDOW_SCROLL_ENABLED);
            CurrentParameters.MinimumGraphHeight = PhGetIntegerSetting(SETTING_SYSINFO_MINIMUM_GRAPH_HEIGHT);

            if (CurrentParameters.PanelWidth > oldPanelWidth)
                PhpSipEnsureWindowSize();

            PhSipUpdateColorParameters();

            if (SectionList)
            {
                for (i = 0; i < SectionList->Count; i++)
                {
                    section = SectionList->Items[i];
                    Graph_GetOptions(section->GraphHandle, &options);
                    options.FadeOutBackColor = CurrentParameters.GraphBackColor;
                    options.FadeOutWidth = CurrentParameters.PanelWidth + PH_SYSINFO_FADE_ADD;
                    Graph_SetOptions(section->GraphHandle, &options);
                }
            }

            PhSipOnSize(PhSipWindow, 0, 0, 0);
        }
        break;
    }
}

VOID PhSiNotifyChangeSettings(
    VOID
    )
{
    PhSipUpdateColorParameters();
}

static VOID PhSipDeleteGraphFonts(
    _Inout_ PPH_GRAPH_DRAW_INFO DrawInfo
    )
{
    HFONT textFont = DrawInfo->CachedTextFont;
    HFONT labelYFont = DrawInfo->CachedLabelYFont;

    if (DrawInfo->CachedTextFont)
    {
        DeleteFont(textFont);
        DrawInfo->CachedTextFont = NULL;
    }

    if (DrawInfo->CachedLabelYFont)
    {
        if (labelYFont != textFont)
            DeleteFont(labelYFont);

        DrawInfo->CachedLabelYFont = NULL;
    }

    DrawInfo->CachedFontDpi = 0;
}

VOID PhSiDeleteGraphBitmap(
    _Inout_ PPH_SI_GRAPH_BITMAP Graph
    )
{
    if (Graph->OldBitmap)
        SelectBitmap(Graph->Dc, Graph->OldBitmap);
    if (Graph->Bitmap)
        DeleteBitmap(Graph->Bitmap);
    if (Graph->Dc)
        DeleteDC(Graph->Dc);

    memset(Graph, 0, sizeof(*Graph));
}

BOOLEAN PhSiEnsureGraphBitmap(
    _Inout_ PPH_SI_GRAPH_BITMAP Graph,
    _In_ HDC ReferenceHdc,
    _In_ LONG Width,
    _In_ LONG Height
    )
{
    // PhDrawGraphDirect uses the exact width as its pixel stride.
    if (Graph->Bits && Graph->Width == Width && Graph->Height == Height)
        return TRUE;

    PhSiDeleteGraphBitmap(Graph);
    if (Width <= 0 || Height <= 0)
        return FALSE;

    Graph->Dc = CreateCompatibleDC(ReferenceHdc);
    if (!Graph->Dc)
        return FALSE;

    Graph->Bitmap = PhCreateDIBSection(ReferenceHdc, PHBF_DIB, Width, Height, &Graph->Bits);
    if (!Graph->Bitmap || !Graph->Bits)
        goto Fail;

    Graph->OldBitmap = SelectBitmap(Graph->Dc, Graph->Bitmap);
    if (!Graph->OldBitmap || Graph->OldBitmap == (HBITMAP)HGDI_ERROR)
    {
        Graph->OldBitmap = NULL;
        goto Fail;
    }

    Graph->Width = Width;
    Graph->Height = Height;
    return TRUE;

Fail:
    PhSiDeleteGraphBitmap(Graph);
    return FALSE;
}

PH_SI_GRAPH_PALETTE PhSiGetGraphPalette(
    VOID
    )
{
    return PhGsIsDarkMode() ? PhSiGraphPaletteDark : PhSiGraphPaletteLight;
}

BOOLEAN PhSiSetGraphStyleColors(
    _Inout_ PPH_GRAPH_DRAW_INFO DrawInfo,
    _In_ COLORREF Color1,
    _In_ COLORREF Color2,
    _In_ PH_GRAPH_SURFACE Surface
    )
{
    PH_GRAPH_STYLE_COLORS colors;

    if (!PhGsGetStyleColors(Surface, &colors))
        ClearFlag(DrawInfo->Flags, PH_GRAPH_USE_GRID_X | PH_GRAPH_USE_GRID_Y);

    if (Surface == PhGraphSurfaceIcon)
    {
        Color1 = PhGsDeriveIconColor(Color1, colors.BackColor, colors.TransparentBack);
        Color2 = PhGsDeriveIconColor(Color2, colors.BackColor, colors.TransparentBack);
    }

    DrawInfo->BackColor = colors.BackColor;
    DrawInfo->GridColor = colors.GridColor;
    DrawInfo->TextColor = colors.TextColor;
    DrawInfo->TextBoxColor = colors.TextBoxColor;
    DrawInfo->LabelYColor = colors.LabelYColor;
    DrawInfo->LineColor1 = Color1;
    DrawInfo->LineBackColor1 = PhGsDeriveFillColor(Color1, colors.BackColor, colors.TransparentBack);
    DrawInfo->LineColor2 = Color2;
    DrawInfo->LineBackColor2 = PhGsDeriveFillColor(Color2, colors.BackColor, colors.TransparentBack);

    return colors.TransparentBack;
}

_Function_class_(PH_SYSINFO_COLOR_SETUP_FUNCTION)
VOID PhSiSetColorsGraphDrawInfo(
    _Inout_ PPH_GRAPH_DRAW_INFO DrawInfo,
    _In_ COLORREF Color1,
    _In_ COLORREF Color2,
    _In_ LONG WindowDpi
    )
{
    if (DrawInfo->CachedFontDpi != WindowDpi || !DrawInfo->CachedTextFont || !DrawInfo->CachedLabelYFont)
    {
        PhSipDeleteGraphFonts(DrawInfo);

        if (!DrawInfo->CachedTextFont)
        {
            DrawInfo->CachedTextFont = PhCreateApplicationFont(WindowDpi);
        }

        if (!DrawInfo->CachedLabelYFont)
        {
            DrawInfo->CachedLabelYFont = DrawInfo->CachedTextFont;
        }

        DrawInfo->CachedFontDpi = WindowDpi;
    }

    // Cache per-graph fonts so one window's DPI does not replace another's handles.

    if (FlagOn(DrawInfo->Flags, PH_GRAPH_LABEL_MAX_Y))
        DrawInfo->LabelYFont = DrawInfo->CachedLabelYFont;
    else
        DrawInfo->LabelYFont = NULL;

    DrawInfo->TextFont = DrawInfo->CachedTextFont;

    PhSiSetGraphStyleColors(DrawInfo, Color1, Color2, PhGraphSurfacePanel);
}

_Function_class_(PH_GRAPH_LABEL_Y_FUNCTION)
PPH_STRING PhSiSizeLabelYFunction(
    _In_ PPH_GRAPH_DRAW_INFO DrawInfo,
    _In_ ULONG DataIndex,
    _In_ FLOAT Value,
    _In_ FLOAT Parameter
    )
{
    ULONG64 size;

    size = (ULONG64)(Value * Parameter);

    if (size != 0)
    {
        PH_FORMAT format;

        format.Type = SizeFormatType | FormatUsePrecision | FormatUseRadix;
        format.Precision = 0;
        format.Radix = (UCHAR)PhMaxSizeUnit;
        format.u.Size = size;

        return PhFormat(&format, 1, 0);
    }
    else
    {
        return PhReferenceEmptyString();
    }
}

_Function_class_(PH_GRAPH_LABEL_Y_FUNCTION)
PPH_STRING PhSiDoubleLabelYFunction(
    _In_ PPH_GRAPH_DRAW_INFO DrawInfo,
    _In_ ULONG DataIndex,
    _In_ FLOAT Value,
    _In_ FLOAT Parameter
    )
{
    FLOAT value;

    value = (FLOAT)(Value * Parameter);

    if (value != 0)
    {
        PH_FORMAT format[2];

        PhInitFormatF(&format[0], value * 100.f, PhMaxPrecisionUnit);
        PhInitFormatC(&format[1], L'%');

        return PhFormat(format, RTL_NUMBER_OF(format), 0);
    }
    else
    {
        return PhReferenceEmptyString();
    }
}

_Function_class_(PH_GRAPH_LABEL_Y_FUNCTION)
PPH_STRING PhSiUInt64LabelYFunction(
    _In_ PPH_GRAPH_DRAW_INFO DrawInfo,
    _In_ ULONG DataIndex,
    _In_ FLOAT Value,
    _In_ FLOAT Parameter
    )
{
    ULONG64 value = (ULONG64)(Value * Parameter);

    if (value != 0)
    {
        return PhFormatUInt64(value, TRUE);
    }
    else
    {
        return PhReferenceEmptyString();
    }
}

VOID PhSipRegisterDialog(
    _In_ HWND DialogWindowHandle
    )
{
    if (!PhSipDialogList)
        PhSipDialogList = PhCreateList(4);

    PhAddItemList(PhSipDialogList, DialogWindowHandle);
}

VOID PhSipUnregisterDialog(
    _In_ HWND DialogWindowHandle
    )
{
    ULONG index;

    if ((index = PhFindItemList(PhSipDialogList, DialogWindowHandle)) != ULONG_MAX)
        PhRemoveItemList(PhSipDialogList, index);
}

VOID PhSipInitializeParameters(
    VOID
    )
{
    LOGFONT logFont;
    HDC hdc;
    TEXTMETRIC textMetrics;
    HFONT originalFont;

    PhSipDeleteParameters();

    memset(&CurrentParameters, 0, sizeof(PH_SYSINFO_PARAMETERS));
    memset(&logFont, 0, sizeof(LOGFONT));

    CurrentParameters.WindowDpi = PhGetWindowDpi(PhSipWindow);
    CurrentParameters.SysInfoWindowHandle = PhSipWindow;
    CurrentParameters.ContainerWindowHandle = ContainerControl;

    CurrentParameters.Font = PhCreateFontHandle(PH_UI_FONT_NAME, 9, FW_NORMAL, DEFAULT_PITCH, CurrentParameters.WindowDpi);
    if (!CurrentParameters.Font)
        CurrentParameters.Font = PhCreateApplicationFont(CurrentParameters.WindowDpi);

    hdc = GetDC(PhSipWindow);

    if (CurrentParameters.Font)
        GetObject(CurrentParameters.Font, sizeof(LOGFONT), &logFont);

    logFont.lfWeight = FW_SEMIBOLD;
    logFont.lfHeight -= PhMultiplyDivideSigned(2, CurrentParameters.WindowDpi, 72);
    CurrentParameters.MediumFont = CreateFontIndirect(&logFont);

    logFont.lfHeight -= PhMultiplyDivideSigned(3, CurrentParameters.WindowDpi, 72);
    CurrentParameters.LargeFont = CreateFontIndirect(&logFont);

    PhSipUpdateColorParameters();

    CurrentParameters.ColorSetupFunction = PhSiSetColorsGraphDrawInfo;

    originalFont = SelectFont(hdc, CurrentParameters.Font);
    GetTextMetrics(hdc, &textMetrics);
    CurrentParameters.FontHeight = textMetrics.tmHeight;
    CurrentParameters.FontAverageWidth = textMetrics.tmAveCharWidth;

    SelectFont(hdc, CurrentParameters.MediumFont);
    GetTextMetrics(hdc, &textMetrics);
    CurrentParameters.MediumFontHeight = textMetrics.tmHeight;
    CurrentParameters.MediumFontAverageWidth = textMetrics.tmAveCharWidth;

    SelectFont(hdc, originalFont);

    // Internal padding and other values
    CurrentParameters.PanelPadding = PhScaleToDisplay(PH_SYSINFO_PANEL_PADDING, CurrentParameters.WindowDpi);
    CurrentParameters.WindowPadding = PhScaleToDisplay(PH_SYSINFO_WINDOW_PADDING, CurrentParameters.WindowDpi);
    CurrentParameters.GraphPadding = PhScaleToDisplay(PH_SYSINFO_GRAPH_PADDING, CurrentParameters.WindowDpi);
    CurrentParameters.SmallGraphWidth = PhScaleToDisplay(PH_SYSINFO_SMALL_GRAPH_WIDTH, CurrentParameters.WindowDpi);
    CurrentParameters.SmallGraphPadding = PhScaleToDisplay(PH_SYSINFO_SMALL_GRAPH_PADDING, CurrentParameters.WindowDpi);
    CurrentParameters.SeparatorWidth = PhScaleToDisplay(PH_SYSINFO_SEPARATOR_WIDTH, CurrentParameters.WindowDpi);
    CurrentParameters.CpuPadding = PhScaleToDisplay(PH_SYSINFO_CPU_PADDING, CurrentParameters.WindowDpi);
    CurrentParameters.MemoryPadding = PhScaleToDisplay(PH_SYSINFO_MEMORY_PADDING, CurrentParameters.WindowDpi);

#if defined(SYSINFO_SCROLL_ANCHOR)
    CurrentParameters.MinimumGraphHeight = PhGetIntegerSetting(SETTING_SYSINFO_MINIMUM_GRAPH_HEIGHT);
#else
    CurrentParameters.MinimumGraphHeight =
        CurrentParameters.PanelPadding +
        CurrentParameters.MediumFontHeight +
        CurrentParameters.PanelPadding;
#endif

    CurrentParameters.SectionViewGraphHeight =
        CurrentParameters.PanelPadding +
        CurrentParameters.MediumFontHeight +
        CurrentParameters.PanelPadding +
        CurrentParameters.FontHeight +
        2 +
        CurrentParameters.FontHeight +
        CurrentParameters.PanelPadding +
        2;

    // The former average-character estimate clipped localized prefixes and
    // large I/O values, regardless of the window width. Reserve the measured
    // full lines in the real subtitle font; minimum-window sizing below also
    // uses this width, so the detail area retains its existing minimum space.
    SelectFont(hdc, CurrentParameters.Font);
    CurrentParameters.PanelWidth = PhpMeasureSysInfoIoPanelWidth(
        hdc,
        CurrentParameters.MediumFontAverageWidth * 10,
        CurrentParameters.SmallGraphPadding + CurrentParameters.PanelPadding * 2
        );
    SelectFont(hdc, originalFont);

    ReleaseDC(PhSipWindow, hdc);
}

VOID PhSipDeleteParameters(
    VOID
    )
{
    if (CurrentParameters.Font)
        DeleteFont(CurrentParameters.Font);
    if (CurrentParameters.MediumFont)
        DeleteFont(CurrentParameters.MediumFont);
    if (CurrentParameters.LargeFont)
        DeleteFont(CurrentParameters.LargeFont);

    CurrentParameters.Font = NULL;
    CurrentParameters.MediumFont = NULL;
    CurrentParameters.LargeFont = NULL;
}

VOID PhSipUpdateColorParameters(
    VOID
    )
{
    PH_GRAPH_STYLE_COLORS colors;

    PhGsGetStyleColors(PhGraphSurfacePanel, &colors);
    CurrentParameters.GraphBackColor = colors.BackColor;
    CurrentParameters.PanelForeColor = colors.TextColor;
}

_Function_class_(PH_SYSINFO_CREATE_SECTION)
PPH_SYSINFO_SECTION PhSipCreateSection(
    _In_ PPH_SYSINFO_SECTION Template
    )
{
    PPH_SYSINFO_SECTION section;
    PH_GRAPH_OPTIONS options;
    PH_GRAPH_CREATEPARAMS graphCreateParams;

    section = PhAllocateZero(sizeof(PH_SYSINFO_SECTION));
    section->Name = Template->Name;
    section->Flags = Template->Flags;
    section->Callback = Template->Callback;
    section->Context = Template->Context;

    memset(&options, 0, sizeof(PH_GRAPH_OPTIONS));
    options.FadeOutBackColor = CurrentParameters.GraphBackColor;
    options.FadeOutWidth = CurrentParameters.PanelWidth + PH_SYSINFO_FADE_ADD;
    options.DefaultCursor = PhLoadCursor(NULL, IDC_HAND);

    memset(&graphCreateParams, 0, sizeof(PH_GRAPH_CREATEPARAMS));
    graphCreateParams.Size = sizeof(PH_GRAPH_CREATEPARAMS);
    graphCreateParams.Callback = PhSipGraphCallback;
    graphCreateParams.Options = options;
    graphCreateParams.Context = section;

    section->GraphHandle = PhCreateWindow(
        PH_GRAPH_CLASSNAME,
        NULL,
        WS_VISIBLE | WS_CHILD | WS_BORDER | WS_TABSTOP | GC_STYLE_FADEOUT | GC_STYLE_DRAW_PANEL,
        0,
        0,
        0,
        0,
        PhSipWindow,
        NULL,
        NULL,
        &graphCreateParams
        );
    PhInitializeGraphState(&section->GraphState);
    if (PhEnableTooltipSupport) Graph_SetTooltip(section->GraphHandle, TRUE);
    section->Parameters = &CurrentParameters;

    section->PanelId = IDDYNAMIC + SectionList->Count * 2 + 2;
    section->PanelHandle = PhCreateWindow(
        WC_STATIC,
        NULL,
        WS_CHILD | SS_OWNERDRAW | SS_NOTIFY,
        0,
        0,
        0,
        0,
        PhSipWindow,
        UlongToHandle(section->PanelId),
        NULL,
        NULL
        );

    section->GraphWindowProc = PhGetWindowProcedure(section->GraphHandle);
    section->PanelWindowProc = PhGetWindowProcedure(section->PanelHandle);

    PhSetWindowContext(section->GraphHandle, 0xF, section);
    PhSetWindowContext(section->PanelHandle, 0xF, section);

    PhSetWindowProcedure(section->GraphHandle, PhSipGraphHookWndProc);
    PhSetWindowProcedure(section->PanelHandle, PhSipPanelHookWndProc);

    PhAddItemList(SectionList, section);

    section->Callback(section, SysInfoCreate, NULL, NULL);

    return section;
}

VOID PhSipDestroySection(
    _In_ PPH_SYSINFO_SECTION Section
    )
{
    Section->Callback(Section, SysInfoDestroy, NULL, NULL);

    PhDeleteGraphState(&Section->GraphState);
    PhFree(Section);
}

_Function_class_(PH_SYSINFO_FIND_SECTION)
PPH_SYSINFO_SECTION PhSipFindSection(
    _In_ PPH_STRINGREF Name
    )
{
    ULONG i;
    PPH_SYSINFO_SECTION section;

    for (i = 0; i < SectionList->Count; i++)
    {
        section = SectionList->Items[i];

        if (PhEqualStringRef(&section->Name, Name, TRUE))
            return section;
    }

    return NULL;
}

PPH_SYSINFO_SECTION PhSipCreateInternalSection(
    _In_ PWSTR Name,
    _In_ ULONG Flags,
    _In_ PPH_SYSINFO_SECTION_CALLBACK Callback
    )
{
    PH_SYSINFO_SECTION section;

    memset(&section, 0, sizeof(PH_SYSINFO_SECTION));
    PhInitializeStringRefLongHint(&section.Name, Name);
    section.Flags = Flags;
    section.Callback = Callback;

    return PhSipCreateSection(&section);
}

// The detail rail belongs to the window palette. Only the graph overlay uses graph colors.
static COLORREF PhpSipDrawNavigationSurface(
    _In_ HDC Hdc,
    _In_ PRECT Rect,
    _In_ BOOLEAN Selected,
    _In_ BOOLEAN Hot,
    _In_ BOOLEAN Focused
    )
{
    BOOLEAN themed = PhEnableThemeSupport && !SysInfoHighContrast;
    COLORREF background;
    COLORREF text;
    COLORREF previous;
    LONG inset = max(1, PhScaleToDisplay(2, CurrentParameters.WindowDpi));

    if (themed)
    {
        background = Selected ? PhThemeWindowHighlight2Color :
            Hot ? PhThemeWindowHighlightColor : PhThemeWindowBackground2Color;
        text = PhThemeWindowTextColor;
    }
    else
    {
        background = GetSysColor(Selected || Hot ? COLOR_HIGHLIGHT : COLOR_WINDOW);
        text = GetSysColor(Selected || Hot ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT);
    }

    previous = SetDCBrushColor(Hdc, background);
    FillRect(Hdc, Rect, PhStockDcBrush);

    if (Selected)
    {
        RECT indicator = *Rect;

        indicator.right = min(indicator.right, indicator.left + max(2, PhScaleToDisplay(3, CurrentParameters.WindowDpi)));
        SetDCBrushColor(Hdc, themed ? PhThemeWindowFocusBorderColor : text);
        FillRect(Hdc, &indicator, PhStockDcBrush);
    }

    if (Focused)
    {
        RECT focus = *Rect;

        InflateRect(&focus, -inset, -inset);
        DrawFocusRect(Hdc, &focus);
    }

    SetDCBrushColor(Hdc, previous);
    return text;
}

VOID PhSipDrawRestoreSummaryPanel(
    _In_ PDRAWITEMSTRUCT DrawItemStruct
    )
{
    HDC hdc = DrawItemStruct->hDC;
    RECT rect = DrawItemStruct->rcItem;
    BOOLEAN focused = RestoreSummaryControlHasFocus &&
        !(SendMessage(RestoreSummaryControl, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS);
    HFONT oldFont = SelectFont(hdc, CurrentParameters.Font);
    INT oldMode = SetBkMode(hdc, TRANSPARENT);
    COLORREF oldText = SetTextColor(hdc, PhpSipDrawNavigationSurface(
        hdc, &rect, FALSE, RestoreSummaryControlHot, focused));

    DrawText(hdc, PhLocalizeString(L"Back to overview"), -1, &rect,
        DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SetTextColor(hdc, oldText);
    SetBkMode(hdc, oldMode);
    if (oldFont)
        SelectFont(hdc, oldFont);
}

VOID PhSipDrawSeparator(
    _In_ PDRAWITEMSTRUCT DrawItemStruct
    )
{
    HDC hdc = DrawItemStruct->hDC;
    COLORREF previous = SetDCBrushColor(hdc, PhEnableThemeSupport && !SysInfoHighContrast ?
        PhThemeWindowBorderColor : GetSysColor(COLOR_WINDOWFRAME));

    FillRect(hdc, &DrawItemStruct->rcItem, PhStockDcBrush);
    SetDCBrushColor(hdc, previous);
}

VOID PhSipDrawPanel(
    _In_ PPH_SYSINFO_SECTION Section,
    _In_ HDC hdc,
    _In_ PRECT Rect
    )
{
    PH_SYSINFO_DRAW_PANEL sysInfoDrawPanel = { 0 };
    BOOLEAN focused = Section->HasFocus && !Section->HideFocus;
    COLORREF previous;
    INT oldMode = SetBkMode(hdc, TRANSPARENT);

    if (CurrentView == SysInfoSectionView)
    {
        previous = SetTextColor(hdc, PhpSipDrawNavigationSurface(hdc, Rect,
            Section == CurrentSection, Section->GraphHot || Section->PanelHot, focused));
    }
    else
    {
        previous = SetTextColor(hdc, SysInfoHighContrast ? GetSysColor(COLOR_WINDOWTEXT) : CurrentParameters.PanelForeColor);
    }

    sysInfoDrawPanel.hdc = hdc;
    sysInfoDrawPanel.Rect = *Rect;
    sysInfoDrawPanel.Rect.right = CurrentParameters.PanelWidth;

    Section->Callback(Section, SysInfoGraphDrawPanel, &sysInfoDrawPanel, NULL);

    if (!sysInfoDrawPanel.CustomDraw)
    {
        sysInfoDrawPanel.Rect.right = Rect->right;
        PhSipDefaultDrawPanel(Section, &sysInfoDrawPanel);
    }

    if (CurrentView == SysInfoSummaryView && (focused || Section->GraphHot))
    {
        RECT frame = *Rect;
        COLORREF oldColor = SetDCBrushColor(hdc, SysInfoHighContrast ?
            GetSysColor(COLOR_HIGHLIGHT) : CurrentParameters.PanelForeColor);

        FrameRect(hdc, &frame, PhStockDcBrush);
        if (focused)
        {
            LONG inset = max(2, PhScaleToDisplay(3, CurrentParameters.WindowDpi));

            InflateRect(&frame, -inset, -inset);
            DrawFocusRect(hdc, &frame);
        }
        SetDCBrushColor(hdc, oldColor);
    }

    SetTextColor(hdc, previous);
    SetBkMode(hdc, oldMode);
    PhClearReference(&sysInfoDrawPanel.Title);
    PhClearReference(&sysInfoDrawPanel.SubTitle);
    PhClearReference(&sysInfoDrawPanel.SubTitleOverflow);
}

VOID PhSipDefaultDrawPanel(
    _In_ PPH_SYSINFO_SECTION Section,
    _In_ PPH_SYSINFO_DRAW_PANEL DrawPanel
    )
{
    HDC hdc;
    RECT rect;
    ULONG flags;

    hdc = DrawPanel->hdc;

    rect.left = CurrentParameters.SmallGraphPadding + CurrentParameters.PanelPadding;
    rect.top = CurrentParameters.PanelPadding;
    rect.right = CurrentParameters.PanelWidth;
    rect.bottom = DrawPanel->Rect.bottom;

    flags = DT_NOPREFIX;

    if (CurrentView == SysInfoSummaryView)
        rect.right = DrawPanel->Rect.right;
    else
    {
        LONG height = CurrentParameters.MediumFontHeight;

        if (DrawPanel->SubTitle && rect.bottom >= height + CurrentParameters.PanelPadding + (LONG)CurrentParameters.FontHeight)
            height += CurrentParameters.PanelPadding + CurrentParameters.FontHeight;

        rect.top = min(rect.top, max(0L, (rect.bottom - height) / 2));
        rect.right = min(rect.right, DrawPanel->Rect.right - CurrentParameters.PanelPadding);
        flags |= DT_END_ELLIPSIS;
    }

    if (CurrentView == SysInfoSummaryView && (PhGraphRenderOptions.Smooth || SysInfoHighContrast) && DrawPanel->Title)
    {
        COLORREF textColor = GetTextColor(hdc);
        RECT titleRect = rect;
        RECT subTitleRect = rect;
        RECT chipRect;
        HFONT oldFont;

        // Chip behind the title block so the grid and lines don't run through the text.
        oldFont = SelectFont(hdc, CurrentParameters.MediumFont);
        DrawText(hdc, DrawPanel->Title->Buffer, (ULONG)DrawPanel->Title->Length / sizeof(WCHAR), &titleRect, flags | DT_SINGLELINE | DT_CALCRECT);
        chipRect = titleRect;

        if (DrawPanel->SubTitle)
        {
            SelectFont(hdc, CurrentParameters.Font);
            subTitleRect.top += CurrentParameters.MediumFontHeight + CurrentParameters.PanelPadding;
            DrawText(hdc, DrawPanel->SubTitle->Buffer, (ULONG)DrawPanel->SubTitle->Length / sizeof(WCHAR), &subTitleRect, flags | DT_CALCRECT);
            chipRect.right = max(chipRect.right, subTitleRect.right);
            chipRect.bottom = min(subTitleRect.bottom, DrawPanel->Rect.bottom);
        }

        if (oldFont) SelectFont(hdc, oldFont);

        InflateRect(&chipRect, CurrentParameters.PanelPadding, CurrentParameters.PanelPadding / 2);
        PhStabilizeGraphTextBox(&Section->PanelTextBoxState, &chipRect, FALSE);
        if (SysInfoHighContrast)
            FillRect(hdc, &chipRect, GetSysColorBrush(COLOR_WINDOW));
        else
            PhDrawGraphTextBox(hdc, &chipRect, CurrentParameters.GraphBackColor, PhGsMixColor(CurrentParameters.GraphBackColor, textColor, 38));
    }

    if (DrawPanel->Title)
    {
        HFONT oldFont = SelectFont(hdc, CurrentParameters.MediumFont);
        DrawText(hdc, DrawPanel->Title->Buffer, (ULONG)DrawPanel->Title->Length / sizeof(WCHAR), &rect, flags | DT_SINGLELINE);
        if (oldFont) SelectFont(hdc, oldFont);
    }

    if (DrawPanel->SubTitle)
    {
        PPH_STRING subtitle = DrawPanel->SubTitle;
        HFONT oldFont = SelectFont(hdc, CurrentParameters.Font);
        RECT measureRect;

        if (DrawPanel->Title)
            rect.top += CurrentParameters.MediumFontHeight + CurrentParameters.PanelPadding;

        // Measure individual lines together, rather than treating line breaks as glyphs.
        measureRect = rect;
        DrawText(hdc, subtitle->Buffer, (INT)(subtitle->Length / sizeof(WCHAR)), &measureRect, DT_NOPREFIX | DT_CALCRECT);
        if (DrawPanel->SubTitleOverflow &&
            (measureRect.right > rect.right || measureRect.bottom > rect.bottom))
        {
            subtitle = DrawPanel->SubTitleOverflow;
            measureRect = rect;
            DrawText(hdc, subtitle->Buffer, (INT)(subtitle->Length / sizeof(WCHAR)), &measureRect, DT_NOPREFIX | DT_CALCRECT);
        }

        if (rect.bottom - rect.top >= (LONG)CurrentParameters.FontHeight)
        {
            PH_STRINGREF line;
            PH_STRINGREF remaining;

            if (measureRect.bottom > rect.bottom && PhSplitStringRefAtChar(&subtitle->sr, L'\n', &line, &remaining))
                DrawText(hdc, line.Buffer, (INT)(line.Length / sizeof(WCHAR)), &rect, flags | DT_SINGLELINE);
            else
                DrawText(hdc, subtitle->Buffer, (INT)(subtitle->Length / sizeof(WCHAR)), &rect, flags);
        }

        if (oldFont)
            SelectFont(hdc, oldFont);
    }
}

#if defined(SYSINFO_SCROLL_ANCHOR)
BOOLEAN PhSipSummaryScrollEnabled(
    VOID
    )
{
    return CurrentView == SysInfoSummaryView && SummaryScrollEnabled && SectionList && SectionList->Count != 0;
}

VOID PhSipSetSummaryScrollOffset(
    _In_ LONG Offset
    )
{
    LONG delta;

    if (Offset < 0)
        Offset = 0;
    else if (Offset > SummaryScrollMax)
        Offset = SummaryScrollMax;

    delta = SummaryScrollOffset - Offset;
    SummaryScrollOffset = Offset;

    if (delta != 0 && CurrentView == SysInfoSummaryView)
    {
        ScrollWindowEx(PhSipWindow, 0, delta, NULL, NULL, NULL, NULL, SW_ERASE | SW_INVALIDATE | SW_SCROLLCHILDREN);
    }
}

VOID PhSipUpdateSummaryScrollInfo(
    _In_ LONG AvailableHeight
    )
{
    if (AvailableHeight <= 0 || !PhSipSummaryScrollEnabled())
    {
        ShowScrollBar(PhSipWindow, SB_VERT, FALSE);
        SummaryScrollOffset = 0;
        SummaryScrollMax = 0;
        SummaryScrollPage = 0;
        SummaryContentHeight = 0;
        return;
    }

    SCROLLINFO si;
    RtlZeroMemory(&si, sizeof(SCROLLINFO));
    si.cbSize = sizeof(SCROLLINFO);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = max(0, SummaryContentHeight - 1);
    si.nPage = AvailableHeight;
    si.nPos = SummaryScrollOffset;
    SetScrollInfo(PhSipWindow, SB_VERT, &si, TRUE);
    SummaryScrollMax = max(0L, SummaryContentHeight - AvailableHeight);
    ShowScrollBar(PhSipWindow, SB_VERT, SummaryScrollMax > 0);
}

VOID PhSipHandleSummaryVScroll(
    _In_ WPARAM wParam
    )
{
    if (!PhSipSummaryScrollEnabled())
        return;

    SCROLLINFO si;
    RtlZeroMemory(&si, sizeof(SCROLLINFO));
    si.cbSize = sizeof(SCROLLINFO);
    si.fMask = SIF_TRACKPOS;
    GetScrollInfo(PhSipWindow, SB_VERT, &si);

    LONG newOffset = SummaryScrollOffset;
    LONG scrollStep = SummaryGraphSpacing ? SummaryGraphSpacing : CurrentParameters.MinimumGraphHeight;

    switch (LOWORD(wParam))
    {
    case SB_LINEUP:
        newOffset -= scrollStep;
        break;
    case SB_LINEDOWN:
        newOffset += scrollStep;
        break;
    case SB_PAGEUP:
        newOffset -= SummaryScrollPage;
        break;
    case SB_PAGEDOWN:
        newOffset += SummaryScrollPage;
        break;
    case SB_TOP:
        newOffset = 0;
        break;
    case SB_BOTTOM:
        newOffset = SummaryScrollMax;
        break;
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION:
        newOffset = si.nTrackPos;
        break;
    default:
        return;
    }

    if (SummaryScrollOffset != max(0L, min(SummaryScrollMax, newOffset)))
    {
        PhSipSetSummaryScrollOffset(newOffset);
        PhSipLayoutSummaryView();
    }
}

VOID PhSipHandleSummaryMouseWheel(
    _In_ WPARAM wParam
    )
{
    if (!PhSipSummaryScrollEnabled())
        return;

    // Fine-grained touchpad deltas must not each advance an entire graph.
    SummaryWheelDelta += GET_WHEEL_DELTA_WPARAM(wParam);
    if (abs(SummaryWheelDelta) >= WHEEL_DELTA)
    {
        LONG steps = SummaryWheelDelta / WHEEL_DELTA;
        LONG newOffset = SummaryScrollOffset - steps * SummaryGraphSpacing;

        SummaryWheelDelta %= WHEEL_DELTA;
        if (SummaryScrollOffset != max(0L, min(SummaryScrollMax, newOffset)))
        {
            PhSipSetSummaryScrollOffset(newOffset);
            PhSipLayoutSummaryView();
        }
    }
}

static VOID PhSipEnsureSummarySectionVisible(
    _In_ PPH_SYSINFO_SECTION Section
    )
{
    if (!PhSipSummaryScrollEnabled() || !SectionList)
        return;

    ULONG index;
    RECT clientRect;

    for (index = 0; index < SectionList->Count; index++)
    {
        if (SectionList->Items[index] == Section)
            break;
    }

    if (index == SectionList->Count)
        return;

    LONG top = CurrentParameters.WindowPadding + (LONG)index * SummaryGraphSpacing;
    LONG bottom = top + SummaryGraphHeight;

    if (!PhGetClientRect(PhSipWindow, &clientRect))
        return;

    LONG viewportTop = CurrentParameters.WindowPadding;
    LONG viewportBottom = clientRect.bottom - CurrentParameters.WindowPadding;
    LONG relativeTop = top - SummaryScrollOffset;
    LONG relativeBottom = bottom - SummaryScrollOffset;
    LONG newOffset = SummaryScrollOffset;

    if (relativeTop < viewportTop || SummaryGraphHeight > viewportBottom - viewportTop)
    {
        newOffset -= (viewportTop - relativeTop);
    }
    else if (relativeBottom > viewportBottom)
    {
        newOffset += (relativeBottom - viewportBottom);
    }

    if (newOffset != SummaryScrollOffset)
    {
        PhSipSetSummaryScrollOffset(newOffset);
        PhSipLayoutSummaryView();
    }
}
#endif

VOID PhSipLayoutSummaryView(
    VOID
    )
{
    RECT clientRect;
    LONG availableHeight;
    LONG availableWidth;
    LONG graphHeight;
    ULONG i;
    PPH_SYSINFO_SECTION section;
    HDWP deferHandle;
    LONG y;

    if (!PhGetClientRect(PhSipWindow, &clientRect))
        return;

    availableHeight = clientRect.bottom - CurrentParameters.WindowPadding * 2;
    availableWidth = clientRect.right - CurrentParameters.WindowPadding * 2;

#if defined(SYSINFO_SCROLL_ANCHOR)
    if (!SectionList || SectionList->Count == 0)
        return;

    if (availableWidth <= 0 || availableHeight <= 0)
        return;

    BOOLEAN useScroll = PhSipSummaryScrollEnabled();
    LONG numerator = availableHeight - (LONG)CurrentParameters.GraphPadding * ((LONG)SectionList->Count - 1);

    graphHeight = max(1L, numerator / (LONG)SectionList->Count);

    if (useScroll)
    {
        graphHeight = max(graphHeight, min(CurrentParameters.MinimumGraphHeight, availableHeight));

        SummaryGraphHeight = graphHeight;
        SummaryGraphSpacing = graphHeight + CurrentParameters.GraphPadding;
        SummaryContentHeight = CurrentParameters.WindowPadding * 2 + SectionList->Count * SummaryGraphSpacing - CurrentParameters.GraphPadding;

        SummaryScrollPage = availableHeight;
        SummaryScrollMax = max(0L, SummaryContentHeight - (LONG)clientRect.bottom);
        PhSipSetSummaryScrollOffset(SummaryScrollOffset);
    }
    else
    {
        SummaryGraphHeight = graphHeight;
        SummaryGraphSpacing = graphHeight + CurrentParameters.GraphPadding;
        SummaryContentHeight = availableHeight;

        SummaryScrollOffset = 0;
        SummaryScrollMax = 0;
    }
#else
    graphHeight = (availableHeight - CurrentParameters.GraphPadding * (SectionList->Count - 1)) / SectionList->Count;
#endif

    deferHandle = BeginDeferWindowPos(SectionList->Count);

#if defined(SYSINFO_SCROLL_ANCHOR)
    y = CurrentParameters.WindowPadding - SummaryScrollOffset;
#else
    y = CurrentParameters.WindowPadding;
#endif

    for (i = 0; i < SectionList->Count; i++)
    {
        section = SectionList->Items[i];

        deferHandle = DeferWindowPos(
            deferHandle,
            section->GraphHandle,
            NULL,
            CurrentParameters.WindowPadding,
            y,
            availableWidth,
            graphHeight,
            SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER
            );
        y += graphHeight + CurrentParameters.GraphPadding;

        section->GraphState.Valid = FALSE;
    }

    EndDeferWindowPos(deferHandle);

#if defined(SYSINFO_SCROLL_ANCHOR)
    PhSipUpdateSummaryScrollInfo(clientRect.bottom);
#endif
}

// Measure fixed child controls, not the stretched panel width. Measuring only
// on section/DPI changes keeps resizing and live graph updates inexpensive.
static VOID PhpSipMeasureSectionWidth(VOID)
{
    HWND dialog;

    SectionContentWidth = 0;
    if (!CurrentSection || !(dialog = CurrentSection->DialogHandle))
        return;

    for (HWND panel = GetWindow(dialog, GW_CHILD); panel; panel = GetWindow(panel, GW_HWNDNEXT))
    {
        WCHAR className[16];

        if (!GetClassName(panel, className, RTL_NUMBER_OF(className)) ||
            !PhEqualStringZ(className, L"#32770", FALSE))
            continue;

        for (HWND child = GetWindow(panel, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        {
            RECT rect;

            if (!(PhGetWindowStyle(child) & WS_VISIBLE) || !PhGetWindowRect(child, &rect))
                continue;

            MapWindowRect(HWND_DESKTOP, dialog, &rect);
            SectionContentWidth = max(SectionContentWidth, rect.right + PhScaleToDisplay(3, CurrentParameters.WindowDpi));
        }
    }
}

VOID PhSipLayoutSectionView(
    VOID
    )
{
    RECT clientRect;
    LONG availableHeight;
    LONG availableWidth;
    LONG graphHeight;
    ULONG i;
    PPH_SYSINFO_SECTION section;
    HDWP deferHandle;
    LONG y;
    LONG containerLeft;
    LONG backHeight;
    LONG railWidth;

#if defined(SYSINFO_SCROLL_ANCHOR)
    ShowScrollBar(PhSipWindow, SB_VERT, FALSE);
#endif

    if (!PhGetClientRect(PhSipWindow, &clientRect))
        return;

    availableHeight = clientRect.bottom - CurrentParameters.WindowPadding * 2;
    availableWidth = clientRect.right - CurrentParameters.WindowPadding * 2;
    if (!SectionList || !SectionList->Count || availableWidth <= 0 || availableHeight <= 0)
        return;

    // Keep Back at the foot of the rail. A short action should not consume a whole graph row.
    railWidth = CurrentParameters.SmallGraphWidth + CurrentParameters.SmallGraphPadding + CurrentParameters.PanelWidth;
    backHeight = min(availableHeight / 3, max(PhScaleToDisplay(30, CurrentParameters.WindowDpi),
        (LONG)CurrentParameters.FontHeight + 2 * CurrentParameters.PanelPadding));
    graphHeight = (availableHeight - backHeight) / (LONG)SectionList->Count - (LONG)CurrentParameters.SmallGraphPadding;
    graphHeight = max(1L, min(graphHeight, CurrentParameters.SectionViewGraphHeight));

    deferHandle = BeginDeferWindowPos(SectionList->Count * 2 + 3);
    y = CurrentParameters.WindowPadding;

    for (i = 0; i < SectionList->Count; i++)
    {
        section = SectionList->Items[i];

        deferHandle = DeferWindowPos(
            deferHandle,
            section->GraphHandle,
            NULL,
            CurrentParameters.WindowPadding,
            y,
            CurrentParameters.SmallGraphWidth,
            graphHeight,
            SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER
            );

        deferHandle = DeferWindowPos(
            deferHandle,
            section->PanelHandle,
            NULL,
            CurrentParameters.WindowPadding + CurrentParameters.SmallGraphWidth,
            y,
            CurrentParameters.SmallGraphPadding + CurrentParameters.PanelWidth,
            graphHeight,
            SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER
            );
        InvalidateRect(section->PanelHandle, NULL, TRUE);

        y += graphHeight + CurrentParameters.SmallGraphPadding;

        section->GraphState.Valid = FALSE;
    }

    deferHandle = DeferWindowPos(
        deferHandle,
        RestoreSummaryControl,
        NULL,
        CurrentParameters.WindowPadding,
        CurrentParameters.WindowPadding + availableHeight - backHeight,
        railWidth,
        backHeight,
        SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER
        );
    InvalidateRect(RestoreSummaryControl, NULL, TRUE);

    deferHandle = DeferWindowPos(
        deferHandle,
        SeparatorControl,
        NULL,
        CurrentParameters.WindowPadding + railWidth + CurrentParameters.WindowPadding / 2,
        0,
        CurrentParameters.SeparatorWidth,
        CurrentParameters.WindowPadding + availableHeight,
        SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER
        );

    containerLeft = CurrentParameters.WindowPadding + railWidth + CurrentParameters.WindowPadding / 2 + CurrentParameters.SeparatorWidth;
    deferHandle = DeferWindowPos(
        deferHandle,
        ContainerControl,
        NULL,
        containerLeft,
        0,
        max(0L, clientRect.right - containerLeft),
        CurrentParameters.WindowPadding + availableHeight,
        SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER
        );

    EndDeferWindowPos(deferHandle);

    if (CurrentSection && CurrentSection->DialogHandle)
    {
        LONG pageWidth = max(1L, availableWidth - containerLeft);
        LONG width = max(SectionContentWidth, pageWidth);
        SCROLLINFO scroll = { sizeof(SCROLLINFO), SIF_RANGE | SIF_PAGE };
        LONG offset;
        RECT pane;

        scroll.nMax = width - 1;
        scroll.nPage = pageWidth;
        offset = SetScrollInfo(ContainerControl, SB_HORZ, &scroll, TRUE);
        if (PhGetClientRect(ContainerControl, &pane))
            availableHeight = max(1L, pane.bottom - CurrentParameters.WindowPadding);

        SetWindowPos(
            CurrentSection->DialogHandle,
            NULL,
            CurrentParameters.WindowPadding - offset,
            CurrentParameters.WindowPadding,
            width,
            availableHeight,
            SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER
            );
    }
}

_Function_class_(PH_SYSINFO_ENTER_SECTION_VIEW)
VOID PhSipEnterSectionView(
    _In_ PPH_SYSINFO_SECTION NewSection
    )
{
    ULONG i;
    PPH_SYSINFO_SECTION section;
    BOOLEAN fromSummaryView;
    PPH_SYSINFO_SECTION oldSection;
    HDWP deferHandle;
    HDWP containerDeferHandle;

    if (CurrentSection == NewSection)
        return;

    fromSummaryView = CurrentView == SysInfoSummaryView;
    CurrentView = SysInfoSectionView;
    oldSection = CurrentSection;
    CurrentSection = NewSection;

    deferHandle = BeginDeferWindowPos(SectionList->Count + 3);
    containerDeferHandle = BeginDeferWindowPos(SectionList->Count);

    PhSipEnterSectionViewInner(NewSection, fromSummaryView, &deferHandle, &containerDeferHandle);
    PhpSipMeasureSectionWidth();
    SectionWheelDelta = 0;
    SetScrollPos(ContainerControl, SB_HORZ, 0, FALSE);
    PhSipLayoutSectionView();

    for (i = 0; i < SectionList->Count; i++)
    {
        section = SectionList->Items[i];

        if (section != NewSection)
            PhSipEnterSectionViewInner(section, fromSummaryView, &deferHandle, &containerDeferHandle);
    }

    deferHandle = DeferWindowPos(deferHandle, ContainerControl, NULL, 0, 0, 0, 0, SWP_SHOWWINDOW_ONLY);
    deferHandle = DeferWindowPos(deferHandle, RestoreSummaryControl, NULL, 0, 0, 0, 0, SWP_SHOWWINDOW_ONLY);
    deferHandle = DeferWindowPos(deferHandle, SeparatorControl, NULL, 0, 0, 0, 0, SWP_SHOWWINDOW_ONLY);

    EndDeferWindowPos(deferHandle);

    if (!fromSummaryView && NewSection->DialogHandle)
    {
        // Keep the outgoing dialog visible until the incoming dialog has painted.
        SetWindowPos(
            NewSection->DialogHandle,
            HWND_TOP,
            0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW
            );
        RedrawWindow(
            NewSection->DialogHandle,
            NULL,
            NULL,
            RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | (IsWindowVisible(PhSipWindow) ? RDW_UPDATENOW : 0)
            );
    }

    EndDeferWindowPos(containerDeferHandle);

    if (oldSection)
        InvalidateRect(oldSection->PanelHandle, NULL, TRUE);

    InvalidateRect(NewSection->PanelHandle, NULL, TRUE);

    if (fromSummaryView && NewSection->DialogHandle)
        RedrawWindow(NewSection->DialogHandle, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN);
}

VOID PhSipEnterSectionViewInner(
    _In_ PPH_SYSINFO_SECTION Section,
    _In_ BOOLEAN FromSummaryView,
    _Inout_ HDWP *DeferHandle,
    _Inout_ HDWP *ContainerDeferHandle
    )
{
    Section->HasFocus = GetFocus() == Section->GraphHandle;
    Section->Callback(Section, SysInfoViewChanging, UlongToPtr(CurrentView), CurrentSection);

    if (FromSummaryView)
    {
        PhSetWindowStyle(Section->GraphHandle, GC_STYLE_FADEOUT | GC_STYLE_DRAW_PANEL, 0);
        *DeferHandle = DeferWindowPos(*DeferHandle, Section->PanelHandle, NULL, 0, 0, 0, 0, SWP_SHOWWINDOW_ONLY);
    }

    if (Section == CurrentSection && !Section->DialogHandle)
        PhSipCreateSectionDialog(Section);

    if (Section->DialogHandle)
    {
        if (Section == CurrentSection)
        {
            if (FromSummaryView)
                *ContainerDeferHandle = DeferWindowPos(*ContainerDeferHandle, Section->DialogHandle, NULL, 0, 0, 0, 0, SWP_SHOWWINDOW_ONLY);
        }
        else
            *ContainerDeferHandle = DeferWindowPos(*ContainerDeferHandle, Section->DialogHandle, NULL, 0, 0, 0, 0, SWP_HIDEWINDOW_ONLY | SWP_NOREDRAW);
    }
}

_Function_class_(PH_SYSINFO_RESTORE_SUMMARY_VIEW)
VOID PhSipRestoreSummaryView(
    VOID
    )
{
    ULONG i;
    PPH_SYSINFO_SECTION section;

    PPH_SYSINFO_SECTION previous = CurrentSection;

    if (CurrentView == SysInfoSummaryView)
        return;

    CurrentView = SysInfoSummaryView;
    CurrentSection = NULL;

    for (i = 0; i < SectionList->Count; i++)
    {
        section = SectionList->Items[i];

        section->Callback(section, SysInfoViewChanging, UlongToPtr(CurrentView), NULL);

        PhSetWindowStyle(section->GraphHandle, GC_STYLE_FADEOUT | GC_STYLE_DRAW_PANEL, GC_STYLE_FADEOUT | GC_STYLE_DRAW_PANEL);
        ShowWindow(section->PanelHandle, SW_HIDE);

        if (section->DialogHandle)
            ShowWindow(section->DialogHandle, SW_HIDE);
    }

    ShowWindow(ContainerControl, SW_HIDE);
    ShowWindow(RestoreSummaryControl, SW_HIDE);
    ShowWindow(SeparatorControl, SW_HIDE);

    PhSipLayoutSummaryView();
    if (previous)
    {
#if defined(SYSINFO_SCROLL_ANCHOR)
        PhSipEnsureSummarySectionVisible(previous);
#endif
        if (GetActiveWindow() == PhSipWindow)
            SetFocus(previous->GraphHandle);
    }
}

VOID PhSipCreateSectionDialog(
    _In_ PPH_SYSINFO_SECTION Section
    )
{
    PH_SYSINFO_CREATE_DIALOG createDialog;

    memset(&createDialog, 0, sizeof(PH_SYSINFO_CREATE_DIALOG));

    if (Section->Callback(Section, SysInfoCreateDialog, &createDialog, NULL))
    {
        if (!createDialog.CustomCreate)
        {
            Section->DialogHandle = PhCreateDialogFromTemplate(
                ContainerControl,
                DS_SETFONT | DS_FIXEDSYS | DS_CONTROL | WS_CHILD | WS_CLIPCHILDREN,
                createDialog.Instance,
                createDialog.Template,
                createDialog.DialogProc,
                createDialog.Parameter
                );

            if (PhEnableThemeSupport)
            {
                PhInitializeWindowTheme(Section->DialogHandle, PhEnableThemeSupport);
            }
        }
    }
}

static VOID PhpSipInvalidateSection(
    _In_ PPH_SYSINFO_SECTION Section
    )
{
    if (CurrentView == SysInfoSummaryView)
    {
        Graph_Draw(Section->GraphHandle);
        InvalidateRect(Section->GraphHandle, NULL, FALSE);
    }
    else
    {
        InvalidateRect(Section->PanelHandle, NULL, FALSE);
    }
}

static VOID PhpSipMoveSectionFocus(
    _In_opt_ PPH_SYSINFO_SECTION Section,
    _In_ WPARAM Key
    )
{
    LONG index;
    LONG count;

    if (!SectionList || !SectionList->Count)
        return;

    count = (LONG)SectionList->Count;
    index = Section ? (LONG)PhFindItemList(SectionList, Section) : count;
    if (index < 0)
        return;

    switch (Key)
    {
    case VK_HOME:
        index = 0;
        break;
    case VK_END:
        index = count - 1;
        break;
    case VK_LEFT:
    case VK_UP:
        index--;
        break;
    case VK_RIGHT:
    case VK_DOWN:
        index++;
        break;
    default:
        return;
    }

    if (index >= 0 && index < count)
        SetFocus(((PPH_SYSINFO_SECTION)SectionList->Items[index])->GraphHandle);
    else if (index == count && CurrentView == SysInfoSectionView)
        SetFocus(RestoreSummaryControl);
}

_Function_class_(WNDPROC)
LRESULT CALLBACK PhSipGraphHookWndProc(
    _In_ HWND hwnd,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
    PPH_SYSINFO_SECTION section;
    WNDPROC oldWndProc;

    if (!(section = PhGetWindowContext(hwnd, 0xF)))
        return 0;

    oldWndProc = section->GraphWindowProc;

    switch (uMsg)
    {
    case WM_DESTROY:
        {
            PhSetWindowProcedure(hwnd, oldWndProc);
            PhRemoveWindowContext(hwnd, 0xF);
        }
        break;
    case WM_SETFOCUS:
        section->HasFocus = TRUE;
        section->HideFocus = !!(SendMessage(hwnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS);
#if defined(SYSINFO_SCROLL_ANCHOR)
        PhSipEnsureSummarySectionVisible(section);
#endif
        PhpSipInvalidateSection(section);
        break;
    case WM_KILLFOCUS:
        section->HasFocus = FALSE;
        PhpSipInvalidateSection(section);
        break;
    case WM_GETDLGCODE:
        if (wParam == VK_SPACE || wParam == VK_RETURN || wParam == VK_HOME || wParam == VK_END ||
            wParam == VK_UP || wParam == VK_DOWN || wParam == VK_LEFT || wParam == VK_RIGHT)
            return DLGC_WANTALLKEYS;
        break;
    case WM_KEYDOWN:
        if (wParam == VK_SPACE || wParam == VK_RETURN)
        {
            PhSipEnterSectionView(section);
            return 0;
        }
        PhpSipMoveSectionFocus(section, wParam);
        break;
    case WM_MOUSEMOVE:
        if (!section->GraphHot)
        {
            TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, hwnd, 0 };

            if (TrackMouseEvent(&track))
            {
                section->GraphHot = TRUE;
                PhpSipInvalidateSection(section);
            }
        }
        break;
    case WM_MOUSELEAVE:
        section->GraphHot = FALSE;
        PhpSipInvalidateSection(section);
        break;
    case WM_NCLBUTTONDOWN:
        {
            PhSipEnterSectionView(section);
        }
        break;
    case WM_CONTEXTMENU:
        {
            PhSipShowSectionContextMenu(section, hwnd, (HWND)wParam, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            return 0;
        }
        break;
    case WM_UPDATEUISTATE:
        {
            LRESULT result = CallWindowProc(oldWndProc, hwnd, uMsg, wParam, lParam);

            section->HideFocus = !!(SendMessage(hwnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS);
            if (section->HasFocus)
                PhpSipInvalidateSection(section);
            return result;
        }
    }

    return CallWindowProc(oldWndProc, hwnd, uMsg, wParam, lParam);
}

_Function_class_(WNDPROC)
LRESULT CALLBACK PhSipPanelHookWndProc(
    _In_ HWND hwnd,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
    PPH_SYSINFO_SECTION section;
    WNDPROC oldWndProc;

    section = PhGetWindowContext(hwnd, 0xF);

    if (section)
        oldWndProc = section->PanelWindowProc;
    else
        oldWndProc = RestoreSummaryControlOldWndProc;

    switch (uMsg)
    {
    case WM_DESTROY:
        {
            PhSetWindowProcedure(hwnd, oldWndProc);
            PhRemoveWindowContext(hwnd, 0xF);
        }
        break;
    case WM_SETFOCUS:
        {
            if (!section)
            {
                RestoreSummaryControlHasFocus = TRUE;
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        break;
    case WM_KILLFOCUS:
        {
            if (!section)
            {
                RestoreSummaryControlHasFocus = FALSE;
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        break;
    case WM_SETCURSOR:
        {
            PhSetCursor(PhLoadCursor(NULL, IDC_HAND));
        }
        return TRUE;
    case WM_UPDATEUISTATE:
        if (!section && RestoreSummaryControlHasFocus)
            InvalidateRect(hwnd, NULL, FALSE);
        break;
    case WM_GETDLGCODE:
        if (wParam == VK_SPACE || wParam == VK_RETURN || wParam == VK_HOME || wParam == VK_END ||
            wParam == VK_UP || wParam == VK_DOWN || wParam == VK_LEFT || wParam == VK_RIGHT)
            return DLGC_WANTALLKEYS;
        break;
    case WM_KEYDOWN:
        if (wParam == VK_SPACE || wParam == VK_RETURN)
        {
            if (section)
                PhSipEnterSectionView(section);
            else
                PhSipRestoreSummaryView();
            return 0;
        }
        PhpSipMoveSectionFocus(section, wParam);
        break;
    case WM_MOUSEMOVE:
        if (!(section ? section->PanelHot : RestoreSummaryControlHot))
        {
            TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, hwnd, 0 };

            if (TrackMouseEvent(&track))
            {
                if (section)
                    section->PanelHot = TRUE;
                else
                    RestoreSummaryControlHot = TRUE;
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        break;
    case WM_MOUSELEAVE:
        if (section)
            section->PanelHot = FALSE;
        else
            RestoreSummaryControlHot = FALSE;
        InvalidateRect(hwnd, NULL, FALSE);
        break;
    case WM_CONTEXTMENU:
        {
            if (section)
            {
                PhSipShowSectionContextMenu(section, hwnd, (HWND)wParam, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
                return 0;
            }
        }
        break;
    }

    return CallWindowProc(oldWndProc, hwnd, uMsg, wParam, lParam);
}

VOID PhSipUpdateThemeData(
    VOID
    )
{
    HIGHCONTRAST contrast = { sizeof(HIGHCONTRAST) };

    SysInfoHighContrast = SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON);
}

VOID PhSipSaveWindowState(
    VOID
    )
{
    WINDOWPLACEMENT placement = { sizeof(placement) };

    GetWindowPlacement(PhSipWindow, &placement);

    if (placement.showCmd == SW_NORMAL)
        PhSetIntegerSetting(SETTING_SYSINFO_WINDOW_STATE, SW_NORMAL);
    else if (placement.showCmd == SW_MAXIMIZE)
        PhSetIntegerSetting(SETTING_SYSINFO_WINDOW_STATE, SW_MAXIMIZE);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI PhSipSysInfoUpdateHandler(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PostMessage(PhSipWindow, SI_MSG_SYSINFO_UPDATE, 0, 0);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI PhSipSysInfoSettingsCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PostMessage(PhSipWindow, SI_MSG_SYSINFO_CHANGE_SETTINGS, 0, 0);
}
