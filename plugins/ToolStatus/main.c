/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2010-2016
 *     dmex    2011-2026
 *
 */

#include "toolstatus.h"
#include <trace.h>

TOOLSTATUS_CONFIG ToolStatusConfig = { 0 };
HWND ProcessTreeNewHandle = NULL;
HWND ServiceTreeNewHandle = NULL;
HWND NetworkTreeNewHandle = NULL;
LONG SelectedTabIndex = 0;
ULONG MaxInitializationDelay = 3;
BOOLEAN UpdateAutomatically = TRUE;
BOOLEAN UpdateGraphs = TRUE;
BOOLEAN EnableThemeSupport = FALSE;
BOOLEAN IsWindowSizeMove = FALSE;
BOOLEAN IsWindowMinimized = FALSE;
BOOLEAN IsWindowMaximized = FALSE;
BOOLEAN EnableAvxSupport = FALSE;
BOOLEAN EnableGraphMaxScale = FALSE;
BOOLEAN RestoreRowAfterSearch = FALSE;
TOOLBAR_DISPLAY_STYLE DisplayStyle = TOOLBAR_DISPLAY_STYLE_SELECTIVETEXT;
SEARCHBOX_DISPLAY_MODE SearchBoxDisplayMode = SEARCHBOX_DISPLAY_MODE_ALWAYSSHOW;
REBAR_DISPLAY_LOCATION RebarDisplayLocation = REBAR_DISPLAY_LOCATION_TOP;
HWND RebarHandle = NULL;
#if TOOLSTATUS_ENABLE_MENUBAR
HWND MenuBarHandle = NULL;
#endif
HWND ToolBarHandle = NULL;
HWND SearchboxHandle = NULL;
WNDPROC MainWindowHookProc = NULL;
HWND MainWindowHandle = NULL;
HMENU MainMenu = NULL;
HACCEL AcceleratorTable = NULL;
ULONG_PTR SearchMatchHandle = 0;
static ULONG RestoreSearchSelectedProcessId = ULONG_MAX;
static LARGE_INTEGER RestoreSearchProcessTime;
PH_PLUGIN_SYSTEM_STATISTICS SystemStatistics = { 0 };
PPH_TN_FILTER_ENTRY ProcessTreeFilterEntry = NULL;
PPH_TN_FILTER_ENTRY ServiceTreeFilterEntry = NULL;
PPH_TN_FILTER_ENTRY NetworkTreeFilterEntry = NULL;
PPH_PLUGIN PluginInstance = NULL;

static ULONG TargetingMode = 0;
static PPH_WINDOW_TARGETING_CONTEXT TargetingContext = NULL;
static PH_CALLBACK_REGISTRATION PluginLoadCallbackRegistration;
static PH_CALLBACK_REGISTRATION PluginMenuItemCallbackRegistration;
static PH_CALLBACK_REGISTRATION MainMenuInitializingCallbackRegistration;
static PH_CALLBACK_REGISTRATION PluginShowOptionsCallbackRegistration;
static PH_CALLBACK_REGISTRATION MainWindowShowingCallbackRegistration;
static PH_CALLBACK_REGISTRATION ProcessesUpdatedCallbackRegistration;
static PH_CALLBACK_REGISTRATION UpdateAutomaticallyCallbackRegistration;
static PH_CALLBACK_REGISTRATION SettingsUpdatedCallbackRegistration;
static PH_CALLBACK_REGISTRATION LayoutPaddingCallbackRegistration;
static PH_CALLBACK_REGISTRATION TabPageCallbackRegistration;
static PH_CALLBACK_REGISTRATION ProcessTreeNewInitializingCallbackRegistration;
static PH_CALLBACK_REGISTRATION ServiceTreeNewInitializingCallbackRegistration;
static PH_CALLBACK_REGISTRATION NetworkTreeNewInitializingCallbackRegistration;

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI ProcessesUpdatedCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    if (!UpdateAutomatically)
        return;
    if (PtrToUlong(Parameter) < MaxInitializationDelay)
        return;
    if (TaskbarMainWndExiting)
        return;

    PhPluginGetSystemStatistics(&SystemStatistics);

    if (ToolStatusConfig.ToolBarEnabled && ToolBarHandle && UpdateGraphs)
        ToolbarUpdateGraphs();

    if (ToolStatusConfig.StatusBarEnabled && StatusBarHandle && UpdateGraphs)
        StatusBarUpdate(FALSE);

    if (TaskbarListIconType != TASKBAR_ICON_NONE)
        TaskbarUpdateEvents();
}

_Function_class_(PH_CALLBACK_FUNCTION)
static VOID NTAPI UpdateAutomaticallyCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    UpdateAutomatically = !!PtrToUlong(Parameter);
    ToolbarUpdateRefreshState();
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI TreeNewInitializingCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    if (Context && Parameter)
    {
        *(HWND*)Context = ((PPH_PLUGIN_TREENEW_INFORMATION)Parameter)->TreeNewHandle;
    }
}

HWND GetCurrentTreeNewHandle(
    VOID
    )
{
    PPH_MAIN_TAB_PAGE page = SystemInformer_GetTabPage(-1);

    if (page)
    {
        if (PhEqualStringRef2(&page->Name, L"Processes", FALSE))
            return ProcessTreeNewHandle;
        if (PhEqualStringRef2(&page->Name, L"Services", FALSE))
            return ServiceTreeNewHandle;
        if (PhEqualStringRef2(&page->Name, L"Network", FALSE))
            return NetworkTreeNewHandle;

        return GetTabIndexTreeNewHandle(page->Index);
    }

    // Older hosts do not expose stable page objects
    switch (SelectedTabIndex)
    {
    case 0:
        return ProcessTreeNewHandle;
    case 1:
        return ServiceTreeNewHandle;
    case 2:
        return NetworkTreeNewHandle;
    }

    return GetTabIndexTreeNewHandle(SelectedTabIndex);
}

static BOOLEAN AttachMainMenu(
    _In_ HWND WindowHandle
    )
{
    if (!MainMenu)
        return FALSE;

    // The window theme can change while the menu is detached.
    PhInitializeWindowThemeMainMenu(MainMenu);
    if (!SetMenu(WindowHandle, MainMenu))
        return FALSE;

    DrawMenuBar(WindowHandle);
    return TRUE;
}

static BOOLEAN IsMainMenuAccelerator(
    _In_ WCHAR Character
    )
{
    LONG count = GetMenuItemCount(MainMenu);
    WCHAR key = PhDowncaseUnicodeChar(Character);

    // Check the localized captions. A doubled ampersand is a literal.
    for (LONG i = 0; i < count; i++)
    {
        WCHAR text[128];
        MENUITEMINFO info = { sizeof(MENUITEMINFO), MIIM_STRING };

        info.dwTypeData = text;
        info.cch = RTL_NUMBER_OF(text);
        if (!GetMenuItemInfo(MainMenu, i, TRUE, &info))
            continue;

        for (ULONG j = 0; j + 1 < info.cch; j++)
        {
            if (text[j] != L'&')
                continue;

            j++;
            if (text[j] != L'&' && PhDowncaseUnicodeChar(text[j]) == key)
                return TRUE;
        }
    }

    return FALSE;
}

VOID ToolStatusApplyMainMenuVisibility(
    _In_ HWND WindowHandle
    )
{
    if (!WindowHandle || !MainMenu)
        return;

    if (
#if TOOLSTATUS_ENABLE_MENUBAR
        (ToolStatusConfig.EnableMenuBar && MenuBarHandle) ||
#endif
        ToolStatusConfig.AutoHideMenu
        )
    {
        if (GetMenu(WindowHandle))
        {
            SetMenu(WindowHandle, NULL);
            DrawMenuBar(WindowHandle);
        }
    }
    else if (!GetMenu(WindowHandle))
    {
        AttachMainMenu(WindowHandle);
    }
}

static BOOLEAN ToolbarMenuVisible(
    VOID
    )
{
#if TOOLSTATUS_ENABLE_MENUBAR
    return MenuBarHandle != NULL;
#else
    return FALSE;
#endif
}

static VOID AddToolbarMenuItems(
    _In_ PPH_EMENU Menu
    )
{
    PPH_EMENU_ITEM graphs;
    ULONG disabled = ToolStatusConfig.ToolBarEnabled ? 0 : PH_EMENU_DISABLED;

    PhInsertEMenuItem(Menu, PhPluginCreateEMenuItem(PluginInstance,
        ToolStatusConfig.ToolBarEnabled ? PH_EMENU_CHECKED : 0, COMMAND_ID_ENABLE_TOOLBAR, PhLocalizeString(L"Enable toolbar"), NULL), ULONG_MAX);
    PhInsertEMenuItem(Menu, PhPluginCreateEMenuItem(PluginInstance,
        ToolStatusConfig.StatusBarEnabled ? PH_EMENU_CHECKED : 0, COMMAND_ID_ENABLE_STATUSBAR, PhLocalizeString(L"Enable status bar"), NULL), ULONG_MAX);
    PhInsertEMenuItem(Menu, PhCreateEMenuSeparator(), ULONG_MAX);
    PhInsertEMenuItem(Menu, PhPluginCreateEMenuItem(PluginInstance,
        disabled | (ToolStatusConfig.SearchBoxEnabled ? PH_EMENU_CHECKED : 0), COMMAND_ID_ENABLE_SEARCHBOX, PhLocalizeString(L"Search box"), NULL), ULONG_MAX);
    graphs = PhCreateEMenuItem(disabled | PH_EMENU_RESERVECHECKSPACE, 0, PhLocalizeString(L"Graphs"), NULL, NULL);
    ToolbarGraphCreatePluginMenu(graphs, COMMAND_ID_GRAPHS_CUSTOMIZE);
    PhInsertEMenuItem(Menu, graphs, ULONG_MAX);
#if TOOLSTATUS_ENABLE_MENUBAR
    PhInsertEMenuItem(Menu, PhPluginCreateEMenuItem(PluginInstance,
        disabled | (ToolStatusConfig.EnableMenuBar ? PH_EMENU_CHECKED : 0), COMMAND_ID_ENABLE_MENUBAR, PhLocalizeString(L"Enable toolbar menu bar"), NULL), ULONG_MAX);
#endif
    PhInsertEMenuItem(Menu, PhPluginCreateEMenuItem(PluginInstance,
        (ToolbarMenuVisible() ? PH_EMENU_DISABLED : 0) | (ToolStatusConfig.AutoHideMenu ? PH_EMENU_CHECKED : 0),
        COMMAND_ID_ENABLE_MENU, PhLocalizeString(L"Main menu (auto-hide)"), NULL), ULONG_MAX);
    PhInsertEMenuItem(Menu, PhCreateEMenuSeparator(), ULONG_MAX);
    PhInsertEMenuItem(Menu, PhPluginCreateEMenuItem(PluginInstance,
        disabled | (ToolStatusConfig.ToolBarLocked ? PH_EMENU_CHECKED : 0), COMMAND_ID_TOOLBAR_LOCKUNLOCK, PhLocalizeString(L"Lock the toolbar"), NULL), ULONG_MAX);
    PhInsertEMenuItem(Menu, PhPluginCreateEMenuItem(PluginInstance, disabled, COMMAND_ID_TOOLBAR_CUSTOMIZE, PhLocalizeString(L"Customize..."), NULL), ULONG_MAX);
}

static NTSTATUS NTAPI InvokeToolbarCommand(
    _In_ PVOID Parameter
    )
{
    TOOLSTATUS_CONFIG config = ToolStatusConfig;

    switch (PtrToUlong(Parameter))
    {
    case COMMAND_ID_ENABLE_TOOLBAR:
        config.ToolBarEnabled = !config.ToolBarEnabled;
        break;
    case COMMAND_ID_ENABLE_STATUSBAR:
        config.StatusBarEnabled = !config.StatusBarEnabled;
        break;
    case COMMAND_ID_ENABLE_MENU:
        config.AutoHideMenu = !config.AutoHideMenu;
        break;
    case COMMAND_ID_ENABLE_SEARCHBOX:
        config.SearchBoxEnabled = !config.SearchBoxEnabled;
        break;
#if TOOLSTATUS_ENABLE_MENUBAR
    case COMMAND_ID_ENABLE_MENUBAR:
        config.EnableMenuBar = !config.EnableMenuBar;
        break;
#endif
    case COMMAND_ID_TOOLBAR_LOCKUNLOCK:
        {
            ULONG count;

            if (!RebarHandle || !RebarGetBandCount(&count))
                return STATUS_INVALID_PARAMETER;

            config.ToolBarLocked = !config.ToolBarLocked;
            SendMessage(RebarHandle, WM_SETREDRAW, FALSE, 0);
            for (ULONG i = 0; i < count; i++)
            {
                ULONG style;

                if (!RebarGetBandIndexStyle(i, &style))
                    continue;

                // Toggling GRIPPERALWAYS makes the rebar recalculate its padding.
                RebarSetBandIndexStyle(i, style | RBBS_GRIPPERALWAYS);
                ClearFlag(style, RBBS_GRIPPERALWAYS | RBBS_NOGRIPPER);
                if (config.ToolBarLocked)
                    SetFlag(style, RBBS_NOGRIPPER);
                RebarSetBandIndexStyle(i, style);
            }
            SendMessage(RebarHandle, WM_SETREDRAW, TRUE, 0);
            RedrawWindow(RebarHandle, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN);
        }
        break;
    case COMMAND_ID_TOOLBAR_CUSTOMIZE:
        ToolBarShowCustomizeDialog(MainWindowHandle);
        return STATUS_SUCCESS;
    default:
        return STATUS_INVALID_PARAMETER;
    }

    ToolbarApplyConfig(config);
    return STATUS_SUCCESS;
}

static VOID HandleToolbarMenuItem(
    _In_ PPH_PLUGIN_MENU_ITEM Item
    )
{
    // A command can destroy the control that opened this menu. Let its
    // notification return first. Only the registered graph outlives the menu.
    if (Item->Id == COMMAND_ID_GRAPHS_CUSTOMIZE)
        SystemInformer_Invoke(ToolbarUpdateVisibleGraph, Item->Context);
    else
        SystemInformer_Invoke(InvokeToolbarCommand, UlongToPtr(Item->Id));
}

VOID ShowCustomizeMenu(
    _In_ HWND WindowHandle
    )
{
    POINT cursorPos;
    PPH_EMENU menu;
    PPH_EMENU_ITEM selectedItem;

    if (!PhGetMessagePos(&cursorPos))
        return;

    menu = PhCreateCheckableEMenu();
    AddToolbarMenuItems(menu);
    selectedItem = PhShowEMenu(
        menu,
        WindowHandle,
        PH_EMENU_SHOW_LEFTRIGHT,
        PH_ALIGN_LEFT | PH_ALIGN_TOP,
        cursorPos.x,
        cursorPos.y
        );

    if (selectedItem && selectedItem->Context)
        HandleToolbarMenuItem(selectedItem->Context);

    PhDestroyEMenu(menu);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI TabPageUpdatedCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    LONG tabIndex = PtrToLong(Parameter);
    LONG builtInIndex = -1;
    PPH_MAIN_TAB_PAGE page = SystemInformer_GetTabPage(tabIndex);

    if (page)
        tabIndex = page->Index;
    else if (tabIndex == -1)
        tabIndex = SelectedTabIndex;

    SelectedTabIndex = tabIndex;

    if (!SearchboxHandle)
        return;

    if (page)
    {
        if (PhEqualStringRef2(&page->Name, L"Processes", FALSE))
            builtInIndex = 0;
        else if (PhEqualStringRef2(&page->Name, L"Services", FALSE))
            builtInIndex = 1;
        else if (PhEqualStringRef2(&page->Name, L"Network", FALSE))
            builtInIndex = 2;
    }
    else
    {
        builtInIndex = tabIndex;
    }

    switch (builtInIndex)
    {
    case 0:
        Edit_SetCueBannerText(SearchboxHandle, PhLocalizeString(L"Search Processes (Ctrl+K)"));
        break;
    case 1:
        Edit_SetCueBannerText(SearchboxHandle, PhLocalizeString(L"Search Services (Ctrl+K)"));
        break;
    case 2:
        Edit_SetCueBannerText(SearchboxHandle, PhLocalizeString(L"Search Network (Ctrl+K)"));
        break;
    default:
        {
            static CONST PH_STRINGREF string = PH_STRINGREF_INIT(L" (Ctrl+K)");
            PPH_STRING text;

            text = PH_AUTO_T(PH_STRING, GetTabIndexBannerText(tabIndex, &string));
            Edit_SetCueBannerText(SearchboxHandle, PhGetStringOrDefault(text, PhLocalizeString(L"Search disabled")));
        }
        break;
    }
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI LayoutPaddingCallback(
    _In_ PVOID Parameter,
    _In_ PVOID Context
    )
{
    PPH_LAYOUT_PADDING_DATA layoutPadding = Parameter;

    if (RebarHandle && ToolStatusConfig.ToolBarEnabled)
    {
        RECT rebarRect;
        RECT parentRect;
        LONG desiredHeight;

        // Include row gaps and band borders, including the optional menu row.
        desiredHeight = (LONG)SendMessage(RebarHandle, RB_GETBARHEIGHT, 0, 0);

        if (desiredHeight > 0)
            desiredHeight += 1; // Leave room for the bottom row's child border.

        // Explicitly resize the rebar window to the computed height so that all rows
        // are visible. Sending WM_SIZE directly to the rebar only re-layouts bands
        // within the existing window bounds and does not grow the window itself.
        if (desiredHeight > 0 && PhGetClientRect(MainWindowHandle, &parentRect))
        {
            // Skip the resize when the rebar already has the desired size; the
            // SetWindowPos relayout would only repaint and flicker for nothing.
            if (!(PhGetWindowRect(RebarHandle, &rebarRect) &&
                rebarRect.right - rebarRect.left == parentRect.right &&
                rebarRect.bottom - rebarRect.top == desiredHeight))
            {
                SetWindowPos(RebarHandle, NULL, 0, 0,
                    parentRect.right, desiredHeight,
                    SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
            }
        }

        if (PhGetClientRect(RebarHandle, &rebarRect))
            layoutPadding->Padding.top += rebarRect.bottom;
    }

    if (StatusBarHandle && ToolStatusConfig.StatusBarEnabled)
    {
        RECT statusBarRect;

        SendMessage(StatusBarHandle, WM_SIZE, 0, 0);

        if (PhGetClientRect(StatusBarHandle, &statusBarRect))
        {
            // Adjust the PH client area and exclude the StatusBar width.
            layoutPadding->Padding.bottom += statusBarRect.bottom;
        }

        //InvalidateRect(StatusBarHandle, NULL, TRUE);
    }
}

BOOLEAN CheckRebarLastRedrawMessage(
    VOID
    )
{
    static LARGE_INTEGER lastUpdateTime = { 0 };
    LARGE_INTEGER currentUpdateTime;

    PhQueryInterruptTime(&currentUpdateTime);

    if (lastUpdateTime.QuadPart == 0 ||
        currentUpdateTime.QuadPart - lastUpdateTime.QuadPart >= PH_TICKS_PER_SEC)
    {
        lastUpdateTime.QuadPart = currentUpdateTime.QuadPart;
        return TRUE;
    }

    return FALSE;
}

VOID InvalidateMainWindowLayout(
    VOID
    )
{
    // Invalidate plugin window layout.
    SystemInformer_InvalidateLayoutPadding();

    // Invalidate the main window layout.
    MainWindowHookProc(MainWindowHandle, WM_SIZE, 0, 0);
}

static NTSTATUS NTAPI UpdateDpiMetrics(
    _In_opt_ PVOID InvokeContext
    )
{
    UNREFERENCED_PARAMETER(InvokeContext);

    ToolbarUpdateFont();

    if (ToolBarHandle)
    {
        SetWindowFont(ToolBarHandle, ToolbarWindowFont, TRUE);
    }

    if (StatusBarHandle)
    {
        SetWindowFont(StatusBarHandle, ToolbarWindowFont, TRUE);
    }

    ToolbarLoadSettings(TRUE);

    if (RebarHandle)
    {
        SendMessage(RebarHandle, WM_SIZE, 0, 0);
    }

    if (StatusBarHandle)
    {
        LONG statusbarButtonHeight;

        statusbarButtonHeight = ToolStatusGetWindowFontSize(StatusBarHandle, ToolbarWindowFont);
        statusbarButtonHeight = __max(23, statusbarButtonHeight); // 23/default statusbar height

        SendMessage(StatusBarHandle, SB_SETMINHEIGHT, statusbarButtonHeight, 0);
        SendMessage(StatusBarHandle, WM_SIZE, 0, 0); // redraw
        StatusBarUpdate(TRUE);
    }

    ToolbarGraphsInitializeDpi();

    InvalidateMainWindowLayout();
    return STATUS_SUCCESS;
}

VOID UpdateLayoutMetrics(
    VOID
    )
{
    ToolbarWindowFont = SystemInformer_GetFont();

    if (ToolBarHandle)
    {
        SetWindowFont(ToolBarHandle, ToolbarWindowFont, TRUE);
    }

    if (StatusBarHandle)
    {
        SetWindowFont(StatusBarHandle, ToolbarWindowFont, TRUE);
    }

    ToolbarUpdateBandSize();

    if (StatusBarHandle)
    {
        LONG statusbarButtonHeight = ToolStatusGetWindowFontSize(StatusBarHandle, ToolbarWindowFont);
        statusbarButtonHeight = __max(23, statusbarButtonHeight); // 23/default statusbar height

        SendMessage(StatusBarHandle, SB_SETMINHEIGHT, statusbarButtonHeight, 0);
        //SendMessage(StatusBarHandle, WM_SIZE, 0, 0); // redraw
        StatusBarUpdate(TRUE);
    }

    // Rebuild the toolbar buttons (same as a DPI change) so the button sizes
    // and autosize widths are recalculated for the new font.
    ToolbarLoadSettings(TRUE);

    // Resize the graph bands to the new toolbar row height.
    ToolbarGraphsInitializeDpi();
    InvalidateMainWindowLayout();
}

BOOLEAN NTAPI MessageLoopFilter(
    _In_ PMSG Message,
    _In_ PVOID Context
    )
{
    if (
        Message->hwnd == MainWindowHandle ||
        Message->hwnd && IsChild(MainWindowHandle, Message->hwnd)
        )
    {
#if TOOLSTATUS_ENABLE_MENUBAR
        if (ToolStatusConfig.EnableMenuBar && MenuBarHandle)
        {
            LRESULT result;

            if (ToolStatusMenuBarHandleMessage(MainWindowHandle, Message->message, Message->wParam, Message->lParam, &result))
                return TRUE;
        }
#endif

        // The plugin owns plain Tab only while the search edit is focused.
        if (SearchboxHandle && (Message->wParam != VK_TAB || GetFocus() == SearchboxHandle) &&
            TranslateAccelerator(MainWindowHandle, AcceleratorTable, Message))
            return TRUE;

        if (Message->message == WM_SYSCHAR && !ToolbarMenuVisible() && ToolStatusConfig.AutoHideMenu &&
        !GetMenu(MainWindowHandle) && IsMainMenuAccelerator((WCHAR)Message->wParam) && AttachMainMenu(MainWindowHandle))
    {
        SendMessage(MainWindowHandle, WM_SYSCHAR, Message->wParam, Message->lParam);
        return TRUE;
    }

    if (Message->message == WM_KEYDOWN && Message->wParam == 'D' && PhGetKeyState(VK_CONTROL))
        {
            ShowFindDialog(MainWindowHandle);
            return TRUE;
        }
    }

    return FALSE;
}

BOOLEAN ToolStatusIsValidTargetWindow(
    _In_opt_ HWND WindowHandle,
    _Out_opt_ PCLIENT_ID ClientId
    )
{
    CLIENT_ID clientId;

    if (!WindowHandle || !NT_SUCCESS(PhGetWindowClientId(WindowHandle, &clientId)))
        return FALSE;

    if (clientId.UniqueProcess == NtCurrentProcessId())
        return FALSE;

    if (ClientId)
        *ClientId = clientId;

    return TRUE;
}

BOOLEAN NTAPI ToolStatusTargetingCallback(
    _In_ HWND WindowHandle,
    _In_opt_ PVOID Context
    )
{
    return ToolStatusIsValidTargetWindow(WindowHandle, NULL);
}

typedef struct _TOOLSTATUS_CONSOLE_WINDOW_CONTEXT
{
    HWND TerminalWindow;
    CLIENT_ID ClientId;
    ULONG Matches;
} TOOLSTATUS_CONSOLE_WINDOW_CONTEXT, *PTOOLSTATUS_CONSOLE_WINDOW_CONTEXT;

static BOOLEAN NTAPI EnumConsoleWindowCallback(
    _In_ HWND WindowHandle,
    _In_opt_ PVOID Context
    )
{
    PTOOLSTATUS_CONSOLE_WINDOW_CONTEXT context = Context;
    WCHAR className[64];

    if (GetAncestor(WindowHandle, GA_ROOTOWNER) != context->TerminalWindow)
        return TRUE;

    if (!NT_SUCCESS(PhGetClassName(WindowHandle, className, RTL_NUMBER_OF(className), NULL)) ||
        !PhEqualStringZ(className, L"PseudoConsoleWindow", FALSE))
    {
        return TRUE;
    }

    // Every tab can have a proxy with the same owner. Do not choose an arbitrary tab.
    if (++context->Matches > 1)
        return FALSE;

    // Console hosts override the proxy's client ID with the console application.
    ToolStatusIsValidTargetWindow(WindowHandle, &context->ClientId);
    return TRUE;
}

static BOOLEAN ResolveConsoleWindowProcess(
    _In_ HWND WindowHandle,
    _Out_ PHANDLE ProcessId
    )
{
    TOOLSTATUS_CONSOLE_WINDOW_CONTEXT context = { 0 };
    WCHAR className[64];

    context.TerminalWindow = GetAncestor(WindowHandle, GA_ROOT);

    if (!context.TerminalWindow ||
        !NT_SUCCESS(PhGetClassName(context.TerminalWindow, className, RTL_NUMBER_OF(className), NULL)) ||
        !PhEqualStringZ(className, L"CASCADIA_HOSTING_WINDOW_CLASS", FALSE))
    {
        return FALSE;
    }

    if (NT_SUCCESS(PhEnumWindowsEx(NULL, EnumConsoleWindowCallback, &context)) &&
        context.Matches == 1 && context.ClientId.UniqueProcess)
    {
        *ProcessId = context.ClientId.UniqueProcess;
        return TRUE;
    }

    return FALSE;
}

VOID ToolStatusHandleTargetingResult(
    _In_ HWND WindowHandle,
    _In_opt_ HWND TargetWindow,
    _In_ ULONG TargetMode
    )
{
    CLIENT_ID clientId;

    if (!TargetWindow)
        return;

    if (ToolStatusConfig.ResolveGhostWindows)
    {
        HWND hungWindow = PhHungWindowFromGhostWindow(TargetWindow);

        if (hungWindow)
            TargetWindow = hungWindow;
    }

    if (ToolStatusIsValidTargetWindow(TargetWindow, &clientId))
    {
        PPH_PROCESS_NODE processNode;
        HANDLE processId = clientId.UniqueProcess;

        if (TargetMode == TIDC_FINDWINDOW)
        {
            HANDLE consoleProcessId;

            if (ResolveConsoleWindowProcess(TargetWindow, &consoleProcessId) &&
                PhFindProcessNode(consoleProcessId))
            {
                processId = consoleProcessId;
            }
        }

        if (SearchboxHandle)
        {
            // Clear the filter without focusing a hidden edit.
            PhSetWindowText(SearchboxHandle, L"");
            SearchBoxApplySettings();
        }

        if (processNode = PhFindProcessNode(processId))
        {
            SystemInformer_SelectTabPage(SystemInformer_GetTabIndex(0));
            //SystemInformer_ToggleVisible(FALSE);
            SystemInformer_SelectProcessNode(processNode);
        }

        switch (TargetMode)
        {
        case TIDC_FINDWINDOWTHREAD:
            {
                PPH_PROCESS_PROPCONTEXT propContext;
                PPH_PROCESS_ITEM processItem;

                if (processItem = PhReferenceProcessItem(clientId.UniqueProcess))
                {
                    if (propContext = PhCreateProcessPropContext(WindowHandle, processItem))
                    {
                        PhSetSelectThreadIdProcessPropContext(propContext, clientId.UniqueThread);
                        PhShowProcessProperties(propContext);
                        PhDereferenceObject(propContext);
                    }

                    PhDereferenceObject(processItem);
                }
                else
                {
                    PhShowError2(WindowHandle, SystemInformer_GetWindowName(), PhLocalizeString(L"The process (PID %lu) does not exist."), HandleToUlong(clientId.UniqueProcess));
                }
            }
            break;
        case TIDC_FINDWINDOWKILL:
            {
                PPH_PROCESS_ITEM processItem;

                if (processItem = PhReferenceProcessItem(clientId.UniqueProcess))
                {
                    PhUiTerminateProcesses(WindowHandle, &processItem, 1);
                    PhDereferenceObject(processItem);
                }
                else
                {
                    PhShowError2(WindowHandle, SystemInformer_GetWindowName(), PhLocalizeString(L"The process (PID %lu) does not exist."), HandleToUlong(clientId.UniqueProcess));
                }
            }
            break;
        }
    }
}

static VOID RestoreSearchRow(
    _In_ HWND Tree,
    _In_ PPH_TREENEW_NODE Node
    )
{
    TreeNew_SetFocusNode(Tree, Node);
    TreeNew_SetMarkNode(Tree, Node);
    TreeNew_EnsureVisible(Tree, Node);
    if (!Node->Selected)
        TreeNew_SelectRange(Tree, Node->Index, Node->Index);
}

_Function_class_(PH_SEARCHCONTROL_CALLBACK)
VOID NTAPI SearchControlCallback(
    _In_ ULONG_PTR MatchHandle,
    _In_opt_ PVOID Context
    )
{
    HWND tree = NULL;
    PPH_TREENEW_NODE selected = NULL;

    SearchMatchHandle = MatchHandle;

    if (SearchMatchHandle)
    {
        PhExpandAllProcessNodes(TRUE);
        PhDeselectAllProcessNodes();
        PhDeselectAllServiceNodes();
        PhDeselectAllNetworkNodes();
    }
    else if (RestoreRowAfterSearch && (tree = GetCurrentTreeNewHandle()))
    {
        selected = TreeNew_GetSelectedNode(tree);
    }

    PhApplyTreeNewFilters(PhGetFilterSupportProcessTreeList());
    PhApplyTreeNewFilters(PhGetFilterSupportServiceTreeList());
    PhApplyTreeNewFilters(PhGetFilterSupportNetworkTreeList());

    PluginInterfaceInvokeSearchChangedEvent(SearchMatchHandle);

    if (selected && tree == GetCurrentTreeNewHandle())
    {
        // A filter change can replace a group node. Only use the live list entry,
        // and leave keyboard focus on the control the user was operating.
        ULONG count = TreeNew_GetFlatNodeCount(tree);

        for (ULONG i = 0; i < count; i++)
        {
            PPH_TREENEW_NODE node = TreeNew_GetFlatNode(tree, i);

            if (node == selected)
            {
                RestoreSearchRow(tree, node);
                break;
            }
        }
    }
}

static VOID SetSearchFocus(
    _In_ BOOLEAN Focus
    )
{
    if (!SearchboxHandle || !ToolStatusConfig.SearchBoxEnabled)
        return;

    if (Focus)
    {
        if (SearchBoxDisplayMode == SEARCHBOX_DISPLAY_MODE_HIDEINACTIVE)
        {
            if (!RebarBandExists(REBAR_BAND_ID_SEARCHBOX))
                SearchBoxUpdateRebarBand();
            ShowWindow(SearchboxHandle, SW_SHOWNA);
        }

        SetFocus(SearchboxHandle);
        Edit_SetSel(SearchboxHandle, 0, -1);
    }
    else
    {
        HWND tree = GetCurrentTreeNewHandle();

        if (tree)
        {
            SetFocus(tree);
            if (!TreeNew_GetSelectedNode(tree))
                TreeNew_SelectFirstVisibleNode(tree);
        }
        else
        {
            SetFocus(MainWindowHandle);
        }
    }
}

LRESULT CALLBACK MainWindowCallbackProc(
    _In_ HWND WindowHandle,
    _In_ ULONG WindowMessage,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
#if TOOLSTATUS_ENABLE_MENUBAR
    if (ToolStatusConfig.EnableMenuBar && MenuBarHandle)
    {
        LRESULT result;

        if (ToolStatusMenuBarHandleMessage(WindowHandle, WindowMessage, wParam, lParam, &result))
            return result;
    }
#endif

    switch (WindowMessage)
    {
    case WM_NCCREATE:
        {
            MainWindowHandle = WindowHandle;
        }
        break;
    case WM_DESTROY:
        {
            TaskbarMainWndExiting = TRUE;
            TaskbarUpdateEvents();

            if (TargetingContext)
            {
                PPH_WINDOW_TARGETING_CONTEXT targetingContext = TargetingContext;

                TargetingContext = NULL;
                PhDestroyWindowTargeting(targetingContext);
            }

            SystemInformer_SetWindowProcedure(MainWindowHookProc);
            PhSetWindowProcedure(WindowHandle, MainWindowHookProc);
        }
        break;
    case WM_ENDSESSION:
        if (wParam)
        {
            TaskbarMainWndExiting = TRUE;
            TaskbarUpdateEvents();
        }
        break;
    case WM_DPICHANGED:
        {
            // Let System Informer perform the default processing.
            LRESULT result = MainWindowHookProc(WindowHandle, WindowMessage, wParam, lParam);

            SystemInformer_Invoke(UpdateDpiMetrics, NULL);

            return result;
        }
        break;
    case WM_COMMAND:
        {
            switch (GET_WM_COMMAND_CMD(wParam, lParam))
            {
            case EN_SETFOCUS:
                {
                    if (!SearchboxHandle || GET_WM_COMMAND_HWND(wParam, lParam) != SearchboxHandle)
                        break;

                    RestoreSearchSelectedProcessId = ULONG_MAX;
                    if (RestoreRowAfterSearch && ProcessTreeNewHandle && GetCurrentTreeNewHandle() == ProcessTreeNewHandle)
                    {
                        PPH_PROCESS_ITEM processItem = PhGetSelectedProcessItem();

                        if (processItem)
                        {
                            RestoreSearchSelectedProcessId = HandleToUlong(processItem->ProcessId);
                            RestoreSearchProcessTime = processItem->CreateTime;
                        }
                    }
                }
                break;
            case EN_KILLFOCUS:
                {
                    if (!SearchboxHandle || GET_WM_COMMAND_HWND(wParam, lParam) != SearchboxHandle)
                        break;

                    if (RestoreRowAfterSearch && !SearchMatchHandle && RestoreSearchSelectedProcessId != ULONG_MAX &&
                        ProcessTreeNewHandle && GetCurrentTreeNewHandle() == ProcessTreeNewHandle &&
                        !TreeNew_GetSelectedNode(ProcessTreeNewHandle))
                    {
                        PPH_PROCESS_NODE node = PhFindProcessNode(UlongToHandle(RestoreSearchSelectedProcessId));

                        // Do not change tabs or steal focus from the next control. A PID may have been reused.
                        if (node && node->ProcessItem->CreateTime.QuadPart == RestoreSearchProcessTime.QuadPart &&
                            node->Node.Visible && TreeNew_GetFlatNode(ProcessTreeNewHandle, node->Node.Index) == &node->Node)
                        {
                            RestoreSearchRow(ProcessTreeNewHandle, &node->Node);
                        }
                    }
                    RestoreSearchSelectedProcessId = ULONG_MAX;

                    if (ToolStatusConfig.ToolBarEnabled && ToolStatusConfig.SearchBoxEnabled &&
                        SearchBoxDisplayMode == SEARCHBOX_DISPLAY_MODE_HIDEINACTIVE && !GetWindowTextLength(SearchboxHandle))
                    {
                        RebarBandRemove(REBAR_BAND_ID_SEARCHBOX);
                        ShowWindow(SearchboxHandle, SW_HIDE);
                    }
                }
                goto DefaultWndProc;
            }

            switch (GET_WM_COMMAND_ID(wParam, lParam))
            {
            case PHAPP_ID_ESC_EXIT:
                {
                    // If we're targeting and the user presses the Esc key, cancel the targeting.
                    // We also make sure the window doesn't get closed, by filtering out the message.
                    if (TargetingContext)
                    {
                        ReleaseCapture();
                        goto DefaultWndProc;
                    }

                    if (SearchboxHandle && (GetFocus() == SearchboxHandle))
                    {
                        SendMessage(SearchboxHandle, WM_KEYDOWN, VK_ESCAPE, 0);
                        if (GetFocus() == SearchboxHandle)
                            SetSearchFocus(FALSE);

                        goto DefaultWndProc;
                    }
                }
                break;
            case ID_SEARCH:
                // handle keybind Ctrl + K
                SetSearchFocus(GetFocus() != SearchboxHandle);
                goto DefaultWndProc;
            case ID_SEARCH_TAB:
                // handle tab when the searchbox is focused
                if (SearchboxHandle && (GetFocus() == SearchboxHandle))
                    SetSearchFocus(FALSE);
                goto DefaultWndProc;
            case PHAPP_ID_VIEW_ALWAYSONTOP:
                {
                    // Let System Informer perform the default processing.
                    LRESULT result = MainWindowHookProc(WindowHandle, WindowMessage, wParam, lParam);

                    // Query the settings.
                    BOOLEAN isAlwaysOnTopEnabled = !!PhGetIntegerSetting(SETTING_MAIN_WINDOW_ALWAYS_ON_TOP);

                    // Set the pressed button state.
                    SendMessage(ToolBarHandle, TB_PRESSBUTTON, (WPARAM)PHAPP_ID_VIEW_ALWAYSONTOP, (LPARAM)(MAKELONG(isAlwaysOnTopEnabled, 0)));

                    return result;
                }
                break;
            case PHAPP_ID_UPDATEINTERVAL_FAST:
            case PHAPP_ID_UPDATEINTERVAL_NORMAL:
            case PHAPP_ID_UPDATEINTERVAL_BELOWNORMAL:
            case PHAPP_ID_UPDATEINTERVAL_SLOW:
            case PHAPP_ID_UPDATEINTERVAL_VERYSLOW:
                {
                    // Let System Informer perform the default processing.
                    LRESULT result = MainWindowHookProc(WindowHandle, WindowMessage, wParam, lParam);

                    StatusBarUpdate(TRUE);

                    return result;
                }
                break;
            }
        }
        break;
    case WM_NOTIFY:
        {
            LPNMHDR hdr = (LPNMHDR)lParam;

            if (RebarHandle && hdr->hwndFrom == RebarHandle)
            {
                switch (hdr->code)
                {
                case RBN_HEIGHTCHANGE:
                    {
                        // Note: RB_INSERTBAND sends RBN_HEIGHTCHANGE during initialization and we skip the first
                        // InvalidateMainWindowLayout since we invalidate layout during initialization from ToolbarLoadSettings (dmex)
                        if (ToolbarInitialized)
                        {
                            InvalidateMainWindowLayout();
                        }
                    }
                    break;
                case RBN_CHEVRONPUSHED:
                    {
                        LPNMREBARCHEVRON rebar = (LPNMREBARCHEVRON)lParam;
                        ULONG index = 0;
                        ULONG buttonCount = 0;
                        RECT toolbarRect;
                        PPH_EMENU menu;
                        PPH_EMENU_ITEM selectedItem;

                        if (!PhGetClientRect(ToolBarHandle, &toolbarRect))
                            break;

                        menu = PhCreateEMenu();
                        buttonCount = (ULONG)SendMessage(ToolBarHandle, TB_BUTTONCOUNT, 0, 0);

                        for (index = 0; index < buttonCount; index++)
                        {
                            RECT buttonRect;
                            TBBUTTONINFO buttonInfo =
                            {
                                sizeof(TBBUTTONINFO),
                                TBIF_BYINDEX | TBIF_STYLE | TBIF_COMMAND | TBIF_IMAGE
                            };

                            // Get the client coordinates of the button.
                            if (SendMessage(ToolBarHandle, TB_GETITEMRECT, index, (LPARAM)&buttonRect) == 0)
                                break;

                            if (buttonRect.right <= toolbarRect.right)
                                continue;

                            // Get extended button information.
                            if (SendMessage(ToolBarHandle, TB_GETBUTTONINFO, index, (LPARAM)&buttonInfo) == INT_ERROR)
                                break;

                            if (buttonInfo.fsStyle == BTNS_SEP)
                            {
                                // Add separators to menu.
                                PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);
                            }
                            else
                            {
                                PPH_EMENU_ITEM menuItem;
                                LONG dpiValue;

                                dpiValue = SystemInformer_GetWindowDpi();

                                // Add toolbar buttons to the context menu.
                                menuItem = PhCreateEMenuItem(0, buttonInfo.idCommand, ToolbarGetText(buttonInfo.idCommand), NULL, NULL);

                                // Add the button image to the context menu.
                                menuItem->Flags |= PH_EMENU_BITMAP_OWNED;
                                menuItem->Bitmap = ToolbarGetImage(buttonInfo.idCommand, dpiValue);

                                switch (buttonInfo.idCommand)
                                {
                                case PHAPP_ID_VIEW_REFRESH:
                                    if (!UpdateAutomatically)
                                        PhSetDisabledEMenuItem(menuItem);
                                    break;
                                case PHAPP_ID_VIEW_UPDATEAUTOMATICALLY:
                                    if (!UpdateAutomatically)
                                        menuItem->Flags |= PH_EMENU_CHECKED;
                                    break;
                                case TIDC_FINDWINDOW:
                                case TIDC_FINDWINDOWTHREAD:
                                case TIDC_FINDWINDOWKILL:
                                    {
                                        // Note: These buttons are incompatible with the context menu window messages.
                                        PhSetDisabledEMenuItem(menuItem);
                                    }
                                    break;
                                case PHAPP_ID_VIEW_ALWAYSONTOP:
                                    {
                                        // Set the pressed state.
                                        if (PhGetIntegerSetting(SETTING_MAIN_WINDOW_ALWAYS_ON_TOP))
                                            menuItem->Flags |= PH_EMENU_CHECKED;
                                    }
                                    break;
                                case PHAPP_ID_HACKER_SHOWDETAILSFORALLPROCESSES:
                                    {
                                        if (PhGetOwnTokenAttributes().Elevated)
                                        {
                                            // Disable the 'Show Details for All Processes' button when we're elevated.
                                            PhSetDisabledEMenuItem(menuItem);
                                        }
                                    }
                                    break;
                                case TIDC_POWERMENUDROPDOWN:
                                    {
                                        // Create the sub-menu...
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_LOCK, PhLocalizeString(L"&Lock"), NULL, NULL), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_LOGOFF, PhLocalizeString(L"Log o&ff"), NULL, NULL), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuSeparator(), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_SLEEP, PhLocalizeString(L"&Sleep"), NULL, NULL), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_HIBERNATE, PhLocalizeString(L"&Hibernate"), NULL, NULL), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuSeparator(), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_RESTART_UPDATE, PhLocalizeString(L"Update and restart"), NULL, NULL), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_SHUTDOWN_UPDATE, PhLocalizeString(L"Update and shut down"), NULL, NULL), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuSeparator(), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_RESTART, PhLocalizeString(L"R&estart"), NULL, NULL), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_RESTARTADVOPTIONS, PhLocalizeString(L"Restart to advanced options"), NULL, NULL), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_RESTARTBOOTOPTIONS, PhLocalizeString(L"Restart to boot &options"), NULL, NULL), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuItem(PhGetOwnTokenAttributes().Elevated ? 0 : PH_EMENU_DISABLED, PHAPP_ID_COMPUTER_RESTARTFWOPTIONS, PhLocalizeString(L"Restart to firmware options"), NULL, NULL), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuSeparator(), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_SHUTDOWN, PhLocalizeString(L"Shu&t down"), NULL, NULL), ULONG_MAX);
                                        PhInsertEMenuItem(menuItem, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_SHUTDOWNHYBRID, PhLocalizeString(L"H&ybrid shut down"), NULL, NULL), ULONG_MAX);

                                        if (PhWindowsVersion < WINDOWS_8)
                                        {
                                            PPH_EMENU_ITEM menuItemRemove;

                                            if (menuItemRemove = PhFindEMenuItem(menuItem, PH_EMENU_FIND_DESCEND, NULL, PHAPP_ID_COMPUTER_RESTARTBOOTOPTIONS))
                                                PhDestroyEMenuItem(menuItemRemove);
                                            if (menuItemRemove = PhFindEMenuItem(menuItem, PH_EMENU_FIND_DESCEND, NULL, PHAPP_ID_COMPUTER_SHUTDOWNHYBRID))
                                                PhDestroyEMenuItem(menuItemRemove);
                                        }
                                    }
                                    break;
                                }

                                PhInsertEMenuItem(menu, menuItem, ULONG_MAX);
                            }
                        }

                        MapWindowRect(RebarHandle, HWND_DESKTOP, &rebar->rc);

                        selectedItem = PhShowEMenu(
                            menu,
                            WindowHandle,
                            PH_EMENU_SHOW_LEFTRIGHT,
                            PH_ALIGN_LEFT | PH_ALIGN_TOP,
                            rebar->rc.left,
                            rebar->rc.bottom
                            );

                        if (selectedItem && selectedItem->Id != ULONG_MAX)
                        {
                            MainWindowHookProc(WindowHandle, WM_COMMAND, MAKEWPARAM(selectedItem->Id, BN_CLICKED), 0);
                        }

                        PhDestroyEMenu(menu);
                    }
                    break;
                case RBN_LAYOUTCHANGED:
                    {
                        if (ToolbarInitialized)
                            ReBarSaveLayoutSettings();
                    }
                    break;
                case NM_CUSTOMDRAW:
                    {
                        return PhThemeWindowDrawRebar((LPNMCUSTOMDRAW)lParam);
                    }
                    break;
                }

                goto DefaultWndProc;
            }
#if TOOLSTATUS_ENABLE_MENUBAR
            else if (ToolStatusConfig.EnableMenuBar && MenuBarHandle && hdr->hwndFrom == MenuBarHandle)
            {
                LRESULT result;

                if (ToolStatusMenuBarHandleNotify(hdr, &result))
                    return result;

                goto DefaultWndProc;
            }
#endif
            else if (ToolBarHandle && hdr->hwndFrom == ToolBarHandle)
            {
                switch (hdr->code)
                {
                case TBN_GETINFOTIP:
                    {
                        LPNMTBGETINFOTIP info = (LPNMTBGETINFOTIP)lParam;

                        if (info->iItem > 0 && info->pszText && info->cchTextMax > 0)
                        {
                            PCWSTR text;

                            switch (info->iItem)
                            {
                            case PHAPP_ID_VIEW_REFRESH:
                                text = PhLocalizeString(L"Refresh (F5)");
                                break;
                            case PHAPP_ID_VIEW_UPDATEAUTOMATICALLY:
                                text = UpdateAutomatically ?
                                    PhLocalizeString(L"Pause refreshing (F6)") :
                                    PhLocalizeString(L"Resume refreshing (F6)");
                                break;
                            case PHAPP_ID_VIEW_SYSTEMINFORMATION:
                                text = PhLocalizeString(L"System information (Ctrl+I)");
                                break;
                            case PHAPP_ID_HACKER_FINDHANDLESORDLLS:
                                text = PhLocalizeString(L"Find handles or DLLs (Ctrl+F)");
                                break;
                            case PHAPP_ID_HACKER_OPTIONS:
                                text = PhLocalizeString(L"Options (Ctrl+,)");
                                break;
                            case TIDC_FINDWINDOW:
                                text = ToolStatusConfig.FindWindowSnapshot ? ToolbarGetText(info->iItem) :
                                    PhLocalizeString(L"Drag onto a window to select its process");
                                break;
                            case TIDC_FINDWINDOWTHREAD:
                                text = ToolStatusConfig.FindWindowSnapshot ? ToolbarGetText(info->iItem) :
                                    PhLocalizeString(L"Drag onto a window to inspect its thread");
                                break;
                            case TIDC_FINDWINDOWKILL:
                                text = ToolStatusConfig.FindWindowSnapshot ? ToolbarGetText(info->iItem) :
                                    PhLocalizeString(L"Drag onto a window to terminate its process");
                                break;
                            default:
                                text = ToolbarGetText(info->iItem);
                                break;
                            }

                            PhCopyStringZ(text, min(PhCountStringZ(text), (SIZE_T)info->cchTextMax - 1),
                                info->pszText, info->cchTextMax, NULL);
                        }
                    }
                    break;
                case TBN_GETDISPINFO:
                    {
                        LPNMTBDISPINFO toolbarDisplayInfo = (LPNMTBDISPINFO)lParam;

                        if (FlagOn(toolbarDisplayInfo->dwMask, TBNF_IMAGE))
                        {
                            // Try to find the cached bitmap index.
                            // NOTE: The TBNF_DI_SETITEM flag below will cache the index so we only get called once.
                            //       However, when adding buttons from the customize dialog we get called a second time,
                            //       so we cache the index in our ToolbarButtons array to prevent ToolBarImageList from growing.
                            for (ULONG i = 0; i < ARRAYSIZE(ToolbarButtons); i++)
                            {
                                if (ToolbarButtons[i].idCommand == toolbarDisplayInfo->idCommand)
                                {
                                    // Cache the bitmap index.
                                    SetFlag(toolbarDisplayInfo->dwMask, TBNF_DI_SETITEM);
                                    // Set the bitmap index.
                                    toolbarDisplayInfo->iImage = ToolbarButtons[i].iBitmap;
                                    break;
                                }
                            }

                            if (toolbarDisplayInfo->iImage == I_IMAGECALLBACK)
                            {
                                LONG dpiValue = SystemInformer_GetWindowDpi();

                                // We didn't find a cached bitmap index...
                                // Load the button bitmap and cache the index.
                                for (ULONG i = 0; i < ARRAYSIZE(ToolbarButtons); i++)
                                {
                                    if (ToolbarButtons[i].idCommand == toolbarDisplayInfo->idCommand)
                                    {
                                        HBITMAP buttonImage;

                                        if (buttonImage = ToolbarGetImage(toolbarDisplayInfo->idCommand, dpiValue))
                                        {
                                            // Cache the bitmap index.
                                            SetFlag(toolbarDisplayInfo->dwMask, TBNF_DI_SETITEM);

                                            // Add the image, cache the value in the ToolbarButtons array, set the bitmap index.
                                            toolbarDisplayInfo->iImage = ToolbarButtons[i].iBitmap = PhImageListAddBitmap(
                                                ToolBarImageList,
                                                buttonImage,
                                                NULL
                                                );

                                            DeleteBitmap(buttonImage);
                                        }
                                        break;
                                    }
                                }
                            }
                        }
                    }
                    break;
                case TBN_DROPDOWN:
                    {
                        LPNMTOOLBAR toolbar = (LPNMTOOLBAR)hdr;
                        PPH_EMENU menu;
                        PPH_EMENU_ITEM selectedItem;
                        ULONG buttonState;

                        if (toolbar->iItem != TIDC_POWERMENUDROPDOWN)
                            break;

                        menu = PhCreateEMenu();
                        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_LOCK, PhLocalizeString(L"&Lock"), NULL, NULL), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_LOGOFF, PhLocalizeString(L"Log o&ff"), NULL, NULL), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_SLEEP, PhLocalizeString(L"&Sleep"), NULL, NULL), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_HIBERNATE, PhLocalizeString(L"&Hibernate"), NULL, NULL), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_RESTART_UPDATE, PhLocalizeString(L"Update and restart"), NULL, NULL), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_SHUTDOWN_UPDATE, PhLocalizeString(L"Update and shut down"), NULL, NULL), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_RESTART, PhLocalizeString(L"R&estart"), NULL, NULL), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_RESTARTADVOPTIONS, PhLocalizeString(L"Restart to advanced options"), NULL, NULL), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_RESTARTBOOTOPTIONS, PhLocalizeString(L"Restart to boot &options"), NULL, NULL), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuItem(PhGetOwnTokenAttributes().Elevated ? 0 : PH_EMENU_DISABLED, PHAPP_ID_COMPUTER_RESTARTFWOPTIONS, PhLocalizeString(L"Restart to firmware options"), NULL, NULL), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_SHUTDOWN, PhLocalizeString(L"Shu&t down"), NULL, NULL), ULONG_MAX);
                        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, PHAPP_ID_COMPUTER_SHUTDOWNHYBRID, PhLocalizeString(L"H&ybrid shut down"), NULL, NULL), ULONG_MAX);

                        if (PhWindowsVersion < WINDOWS_8)
                        {
                            PPH_EMENU_ITEM menuItemRemove;

                            if (menuItemRemove = PhFindEMenuItem(menu, PH_EMENU_FIND_DESCEND, NULL, PHAPP_ID_COMPUTER_RESTARTBOOTOPTIONS))
                                PhDestroyEMenuItem(menuItemRemove);
                            if (menuItemRemove = PhFindEMenuItem(menu, PH_EMENU_FIND_DESCEND, NULL, PHAPP_ID_COMPUTER_SHUTDOWNHYBRID))
                                PhDestroyEMenuItem(menuItemRemove);
                        }

                        MapWindowRect(ToolBarHandle, HWND_DESKTOP, &toolbar->rcButton);

                        buttonState = (ULONG)SendMessage(ToolBarHandle, TB_GETSTATE, toolbar->iItem, 0);

                        if (buttonState != (ULONG)INT_ERROR)
                        {
                            SendMessage(
                                ToolBarHandle,
                                TB_SETSTATE,
                                toolbar->iItem,
                                MAKELONG(buttonState | TBSTATE_PRESSED, 0)
                                );
                        }

                        SetForegroundWindow(WindowHandle);

                        selectedItem = PhShowEMenu(
                            menu,
                            WindowHandle,
                            PH_EMENU_SHOW_LEFTRIGHT,
                            PH_ALIGN_LEFT | PH_ALIGN_TOP,
                            toolbar->rcButton.left,
                            toolbar->rcButton.bottom
                            );

                        PostMessage(WindowHandle, WM_NULL, 0, 0);

                        if (buttonState != (ULONG)INT_ERROR)
                        {
                            SendMessage(
                                ToolBarHandle,
                                TB_SETSTATE,
                                toolbar->iItem,
                                MAKELONG(buttonState, 0)
                                );
                        }

                        if (selectedItem && selectedItem->Id != ULONG_MAX)
                        {
                            MainWindowHookProc(WindowHandle, WM_COMMAND, MAKEWPARAM(selectedItem->Id, BN_CLICKED), 0);
                        }

                        PhDestroyEMenu(menu);
                    }
                    return TBDDRET_DEFAULT;
                case NM_LDOWN:
                    {
                        LPNMCLICK toolbar = (LPNMCLICK)hdr;
                        ULONG id = (ULONG)toolbar->dwItemSpec;

                        if (id == ULONG_MAX)
                            break;

                        if (id == TIDC_FINDWINDOW || id == TIDC_FINDWINDOWTHREAD || id == TIDC_FINDWINDOWKILL)
                        {
                            TargetingMode = id;

                            if (ToolStatusConfig.FindWindowSnapshot)
                            {
                                HWND targetWindow = PhSelectWindowFromScreenSnapshot();

                                ToolStatusHandleTargetingResult(WindowHandle, targetWindow, TargetingMode);
                            }
                            else if (!TargetingContext)
                            {
                                TargetingContext = PhCreateWindowTargeting(
                                    WindowHandle,
                                    !!ToolStatusConfig.FindWindowOverlayHighlight,
                                    ToolStatusTargetingCallback,
                                    NULL
                                    );
                            }
                        }
                    }
                    break;
                case NM_RCLICK:
                    {
                        ShowCustomizeMenu(WindowHandle);
                    }
                    break;
                case NM_CUSTOMDRAW:
                    {
                        if (EnableThemeSupport)
                            return PhThemeWindowDrawToolbar((LPNMTBCUSTOMDRAW)lParam);
                    }
                    break;
                }

                goto DefaultWndProc;
            }
            else if (StatusBarHandle && hdr->hwndFrom == StatusBarHandle)
            {
                switch (hdr->code)
                {
                case NM_RCLICK:
                    {
                        StatusBarShowMenu(WindowHandle);
                    }
                    break;
                case NM_DBLCLK:
                    {
                        LPNMITEMACTIVATE nmItem = (LPNMITEMACTIVATE)lParam;
                        LONG parts[MAX_STATUSBAR_ITEMS];
                        LONG count;
                        POINT cursorPos;

                        if (nmItem->iItem < 0)
                            break;

                        if (!PhGetMessagePos(&cursorPos))
                            break;

                        count = (LONG)SendMessage(StatusBarHandle, SB_GETPARTS, (WPARAM)RTL_NUMBER_OF(parts), (LPARAM)parts);

                        for (LONG i = 0; i < count; ++i)
                        {
                            RECT rect;

                            if (i == 0)
                                rect.left = 0;
                            else
                                rect.left = parts[i - 1];

                            rect.right = parts[i];

                            if (cursorPos.x >= rect.left && cursorPos.x < rect.right)
                            {
                                switch (PtrToUlong(StatusBarItemList->Items[i]))
                                {
                                case ID_STATUS_CPUUSAGE:
                                    PhShowSystemInformationDialog(L"CPU");
                                    break;
                                case ID_STATUS_PHYSICALMEMORY:
                                    PhShowSystemInformationDialog(L"Memory");
                                    break;
                                case ID_STATUS_IO_RO:
                                case ID_STATUS_IO_W:
                                    PhShowSystemInformationDialog(L"I/O");
                                    break;
                                }

                                break;
                            }
                        }
                    }
                    break;
                }

                goto DefaultWndProc;
            }
        }
        break;
    case WM_MOUSEMOVE:
        {
            if (TargetingContext)
            {
                PhProcessWindowTargetingMessage(TargetingContext, WindowMessage, NULL);
                goto DefaultWndProc;
            }
        }
        break;
    case WM_LBUTTONUP:
        {
            if (TargetingContext)
            {
                HWND targetWindow;

                if (PhProcessWindowTargetingMessage(TargetingContext, WindowMessage, &targetWindow) == PhWindowTargetingCompleted)
                {
                    PPH_WINDOW_TARGETING_CONTEXT targetingContext = TargetingContext;

                    TargetingContext = NULL;
                    PhDestroyWindowTargeting(targetingContext);
                    ToolStatusHandleTargetingResult(WindowHandle, targetWindow, TargetingMode);
                }

                goto DefaultWndProc;
            }
        }
        break;
    case WM_CAPTURECHANGED:
        {
            if (TargetingContext &&
                PhProcessWindowTargetingMessage(TargetingContext, WindowMessage, NULL) == PhWindowTargetingCancelled)
            {
                PPH_WINDOW_TARGETING_CONTEXT targetingContext = TargetingContext;

                TargetingContext = NULL;
                PhDestroyWindowTargeting(targetingContext);
            }
        }
        break;
    case WM_SIZE:
        {
            // Invalidate plugin window layouts.
            SystemInformer_InvalidateLayoutPadding();
        }
        break;
    case WM_SETTINGCHANGE:
        {
            if (SearchboxHandle)
            {
                // Forward to the Searchbox so we can reinitialize the settings. (dmex)
                SendMessage(SearchboxHandle, WM_SETTINGCHANGE, 0, 0);
            }
        }
        break;
    case WM_SHOWWINDOW:
        {
            UpdateGraphs = !!(BOOL)wParam;
        }
        break;
    case WM_ENTERSIZEMOVE:
        {
            IsWindowSizeMove = TRUE;
        }
        break;
    case WM_EXITSIZEMOVE:
        {
            IsWindowSizeMove = FALSE;
        }
        break;
    case WM_WINDOWPOSCHANGED:
        {
            if (IsWindowSizeMove)
                break;

            // Note: The toolbar graphs sometimes stop updating after restoring
            // the window because WindowsNT doesn't always send a SC_RESTORE message...
            // The below code is an attempt at working around this issue. (dmex)

            BOOLEAN minimized = !!IsMinimized(WindowHandle);
            BOOLEAN maximized = !!IsMaximized(WindowHandle);

            if (IsWindowMinimized != minimized)
            {
                IsWindowMinimized = minimized;
                // Make sure graph drawing is enabled when not minimized. (dmex)
                UpdateGraphs = !minimized;

                if (UpdateGraphs && RebarHandle && ToolbarGraphsEnabled())// && CheckRebarLastRedrawMessage())
                {
                    // See notes in SC_RESTORE (dmex)
                    ToolbarUpdateGraphVisualStates();
                    SetWindowPos(RebarHandle, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING);
                }
            }

            if (IsWindowMaximized != maximized)
            {
                IsWindowMaximized = maximized;

                if (UpdateGraphs && RebarHandle && ToolbarGraphsEnabled())// && CheckRebarLastRedrawMessage())
                {
                    // See notes in SC_RESTORE (dmex)
                    ToolbarUpdateGraphVisualStates();
                    SetWindowPos(RebarHandle, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING);
                }
            }
        }
        break;
    case WM_SYSCOMMAND:
        {
            ULONG command = (wParam & 0xFFF0);

            switch (command)
            {
            case SC_KEYMENU:
                {
                    if (lParam != 0)
                        break;

                    if (ToolbarMenuVisible())
                        break;

                    if (!ToolStatusConfig.AutoHideMenu)
                        break;

                    if (GetMenu(WindowHandle))
                    {
                        SetMenu(WindowHandle, NULL);
                        DrawMenuBar(WindowHandle);
                    }
                    else
                    {
                        AttachMainMenu(WindowHandle);
                    }
                }
                break;
            case SC_MINIMIZE:
                {
                    UpdateGraphs = FALSE;
                }
                break;
            case SC_RESTORE:
                {
                    UpdateGraphs = TRUE;

                    //if (RebarHandle && CheckRebarLastRedrawMessage())
                    //{
                    //    ToolbarUpdateGraphVisualStates();
                    //
                    //    // NOTE: Maximizing and restoring the window when updating is paused will cause the graphs to leave
                    //    // artifacts on the window because the rebar control doesn't redraw... so we'll force the rebar to redraw.
                    //    // TODO: Figure out the exact SetWindowPos flags required. (dmex)
                    //    SetWindowPos(RebarHandle, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING);
                    //    //RedrawWindow(hWnd, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
                    //}
                }
                break;
            }
        }
        break;
    case WM_EXITMENULOOP:
        {
            if (ToolbarMenuVisible())
                break;

            if (!ToolStatusConfig.AutoHideMenu)
                break;

            if (GetMenu(WindowHandle))
            {
                SetMenu(WindowHandle, NULL);
                DrawMenuBar(WindowHandle);
            }
        }
        break;
    case WM_PH_NOTIFY_ICON_MESSAGE:
        {
            UINT action = LOWORD(lParam);
            LRESULT result;

            if (!SearchboxHandle || !ToolStatusConfig.SearchAutoFocus ||
                (action != WM_LBUTTONDOWN && action != WM_LBUTTONDBLCLK))
                break;

            result = MainWindowHookProc(WindowHandle, WindowMessage, wParam, lParam);

            // The tray can change the click preference without reloading the plugin.
            if (IsWindowVisible(WindowHandle) && !IsIconic(WindowHandle) && GetForegroundWindow() == WindowHandle &&
                (action == WM_LBUTTONDOWN) == !!PhGetIntegerSetting(SETTING_ICON_SINGLE_CLICK))
                SetSearchFocus(TRUE);

            return result;
        }
    case WM_PH_ACTIVATE:
        {
            // Don't do anything when search autofocus disabled. (dmex)
            if (!ToolStatusConfig.SearchAutoFocus)
                break;

            // Let System Informer perform the default processing. (dmex)
            LRESULT result = MainWindowHookProc(WindowHandle, WindowMessage, wParam, lParam);

            // Re-focus the searchbox when we're already running and we're moved
            // into the foreground by the new instance. Fixes GH #178 (dmex)
            if (SearchboxHandle && result == PH_ACTIVATE_REPLY && IsWindowVisible(WindowHandle) &&
                !IsIconic(WindowHandle) && GetForegroundWindow() == WindowHandle)
                SetSearchFocus(TRUE);

            return result;
        }
        break;
    default:
        if (FindDialogMessage != ULONG_MAX && WindowMessage == FindDialogMessage)
        {
            FindDialogHandleFindMessage(lParam);
        }
        break;
    }

    return MainWindowHookProc(WindowHandle, WindowMessage, wParam, lParam);
DefaultWndProc:
    return DefWindowProc(WindowHandle, WindowMessage, wParam, lParam);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI MainWindowShowingCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    UpdateAutomatically = SystemInformer_GetUpdateAutomatically();
    MainMenu = GetMenu(MainWindowHandle);

    AcceleratorTable = LoadAccelerators(PluginInstance->DllBase, MAKEINTRESOURCE(IDR_MAINWND_ACCEL));
    PhRegisterMessageLoopFilter(MessageLoopFilter, NULL);

    PhRegisterCallback(
        SystemInformer_GetCallbackLayoutPadding(),
        LayoutPaddingCallback,
        NULL,
        &LayoutPaddingCallbackRegistration
        );

    ToolbarLoadSettings(FALSE);
    ToolbarCreateGraphs();
    ReBarLoadLayoutSettings();
    ToolbarInitialized = TRUE;
    InvalidateMainWindowLayout();
    StatusBarLoadSettings();
    TaskbarInitialize();

    ToolStatusApplyMainMenuVisibility(MainWindowHandle);

    if (ToolStatusConfig.SearchBoxEnabled && ToolStatusConfig.SearchAutoFocus && SearchboxHandle)
    {
        SetSearchFocus(TRUE);
    }
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI MainMenuInitializingCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PLUGIN_MENU_INFORMATION menuInfo = Parameter;
    ULONG insertIndex;
    PPH_EMENU_ITEM menu;
    PPH_EMENU_ITEM menuItem;

    if (menuInfo->u.MainMenu.SubMenuIndex != PH_MENU_ITEM_LOCATION_VIEW)
        return;

    if (menuItem = PhFindEMenuItem(menuInfo->Menu, 0, NULL, PHAPP_ID_VIEW_TRAYICONS))
        insertIndex = PhIndexOfEMenuItem(menuInfo->Menu, menuItem) + 1;
    else
        insertIndex = ULONG_MAX;

    menu = PhPluginCreateEMenuItem(PluginInstance, PH_EMENU_RESERVECHECKSPACE, 0, PhLocalizeString(L"Toolbar"), NULL);
    AddToolbarMenuItems(menu);
    PhInsertEMenuItem(menuInfo->Menu, menu, insertIndex);
}

VOID UpdateCachedSettings(
    VOID
    )
{
    EnableAvxSupport = !!PhGetIntegerSetting(SETTING_ENABLE_AVX_SUPPORT);
    EnableGraphMaxScale = !!PhGetIntegerSetting(SETTING_ENABLE_GRAPH_MAX_SCALE);
    EnableThemeSupport = !!PhGetIntegerSetting(SETTING_ENABLE_THEME_SUPPORT);

    if (ToolbarInitialized)
    {
        SystemInformer_Invoke(UpdateDpiMetrics, NULL);
    }
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI LoadCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    ToolStatusConfig.Flags = PhGetIntegerSetting(SETTING_NAME_TOOLSTATUS_CONFIG);
    DisplayStyle = PhGetIntegerSetting(SETTING_NAME_TOOLBARDISPLAYSTYLE);
    SearchBoxDisplayMode = PhGetIntegerSetting(SETTING_NAME_SEARCHBOXDISPLAYMODE);
    TaskbarListIconType = PhGetIntegerSetting(SETTING_NAME_TASKBARDISPLAYSTYLE);
    RestoreRowAfterSearch = !!PhGetIntegerSetting(SETTING_NAME_RESTOREROWAFTERSEARCH);
    EnableThemeSupport = !!PhGetIntegerSetting(SETTING_ENABLE_THEME_SUPPORT);
    UpdateGraphs = !PhGetIntegerSetting(SETTING_START_HIDDEN);

    // Note: The initialization delay improves performance during application
    // launch and was made configurable per feature request. (dmex)
    MaxInitializationDelay = PhGetIntegerSetting(SETTING_NAME_DELAYED_INITIALIZATION_MAX);
    MaxInitializationDelay = __max(0, __min(MaxInitializationDelay, 5));

    PluginInterfaceInitialize();

    MainWindowHookProc = SystemInformer_GetWindowProcedure();
    SystemInformer_SetWindowProcedure(MainWindowCallbackProc);

    UpdateCachedSettings();

    ToolbarGraphsInitialize();
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI SettingsUpdatedCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    UpdateCachedSettings();

    if (MainWindowHandle)
    {
#if TOOLSTATUS_ENABLE_MENUBAR
        if (MenuBarHandle)
        {
            PhInitializeWindowThemeMainMenu(MainMenu);
            MenuBarApplySettings();

            PhInvalidateRect(MenuBarHandle, NULL, TRUE);
        }
#endif
        // Re-push the themed band colors so a live theme mode switch recolors the
        // exposed band background (e.g. right of the menu bar) and repaints.
        RebarUpdateBandColors();

        if (ToolBarHandle)
        {
            ToolbarUpdateWindowStyle();
            PhInvalidateRect(ToolBarHandle, NULL, FALSE);
            PhUpdateWindow(ToolBarHandle);
        }

        if (StatusBarHandle)
        {
            SendMessage(StatusBarHandle, WM_THEMECHANGED, 0, 0);
            PhInvalidateRect(StatusBarHandle, NULL, FALSE);
            PhUpdateWindow(StatusBarHandle);
        }
    }
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI MenuItemCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PLUGIN_MENU_ITEM menuItem = (PPH_PLUGIN_MENU_ITEM)Parameter;

    if (menuItem)
        HandleToolbarMenuItem(menuItem);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI ShowOptionsCallback(
    _In_ PVOID Parameter,
    _In_ PVOID Context
    )
{
    PPH_PLUGIN_OPTIONS_POINTERS optionsEntry = (PPH_PLUGIN_OPTIONS_POINTERS)Parameter;

    optionsEntry->CreateSection(
        L"ToolStatus",
        PluginInstance->DllBase,
        MAKEINTRESOURCE(IDD_OPTIONS),
        OptionsDlgProc,
        NULL
        );
}

LOGICAL DllMain(
    _In_ HINSTANCE Instance,
    _In_ ULONG Reason,
    _Reserved_ PVOID Reserved
    )
{
    switch (Reason)
    {
    case DLL_PROCESS_ATTACH:
        {
            PPH_PLUGIN_INFORMATION info;
            PH_SETTING_CREATE settings[] =
            {
                { IntegerSettingType, SETTING_NAME_TOOLSTATUS_CONFIG, L"3F" },
                { IntegerSettingType, SETTING_NAME_TOOLBARDISPLAYSTYLE, L"1" },
                { IntegerSettingType, SETTING_NAME_SEARCHBOXDISPLAYMODE, L"0" },
                { IntegerSettingType, SETTING_NAME_TASKBARDISPLAYSTYLE, L"0" },
                { IntegerSettingType, SETTING_NAME_SHOWSYSINFOGRAPH, L"1" },
                { IntegerSettingType, SETTING_NAME_DELAYED_INITIALIZATION_MAX, L"3" },
                { StringSettingType, SETTING_NAME_REBAR_CONFIG, L"" },
                { StringSettingType, SETTING_NAME_REBAR_MENUBAR_CONFIG, L"" },
                { StringSettingType, SETTING_NAME_TOOLBAR_CONFIG, L"" },
                { StringSettingType, SETTING_NAME_STATUSBAR_CONFIG, L"" },
                { StringSettingType, SETTING_NAME_TOOLBAR_GRAPH_CONFIG, L"" },
                { IntegerSettingType, SETTING_NAME_RESTOREROWAFTERSEARCH, L"1" },
                { IntegerSettingType, SETTING_NAME_PAUSE_REFRESH_BUTTON_INITIALIZED, L"0" },
            };

            WPP_INIT_TRACING(PLUGIN_NAME);

            PluginInstance = PhRegisterPlugin(PLUGIN_NAME, Instance, &info);

            if (!PluginInstance)
                return FALSE;

            info->DisplayName = PhLocalizeString(L"Toolbar and Status Bar");
            info->Description = PhLocalizeString(L"Adds a Toolbar, Status Bar and Search box.");
            info->Interface = (PVOID)&PluginInterface;

            PhRegisterCallback(
                PhGetPluginCallback(PluginInstance, PluginCallbackLoad),
                LoadCallback,
                NULL,
                &PluginLoadCallbackRegistration
                );
            PhRegisterCallback(
                PhGetPluginCallback(PluginInstance, PluginCallbackMenuItem),
                MenuItemCallback,
                NULL,
                &PluginMenuItemCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackMainWindowShowing),
                MainWindowShowingCallback,
                NULL,
                &MainWindowShowingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackMainMenuInitializing),
                MainMenuInitializingCallback,
                NULL,
                &MainMenuInitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackOptionsWindowInitializing),
                ShowOptionsCallback,
                NULL,
                &PluginShowOptionsCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackSettingsUpdated),
                SettingsUpdatedCallback,
                NULL,
                &SettingsUpdatedCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackProcessesUpdated),
                ProcessesUpdatedCallback,
                NULL,
                &ProcessesUpdatedCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackUpdateAutomatically),
                UpdateAutomaticallyCallback,
                NULL,
                &UpdateAutomaticallyCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackMainWindowTabChanged),
                TabPageUpdatedCallback,
                NULL,
                &TabPageCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackProcessTreeNewInitializing),
                TreeNewInitializingCallback,
                &ProcessTreeNewHandle,
                &ProcessTreeNewInitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackServiceTreeNewInitializing),
                TreeNewInitializingCallback,
                &ServiceTreeNewHandle,
                &ServiceTreeNewInitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackNetworkTreeNewInitializing),
                TreeNewInitializingCallback,
                &NetworkTreeNewHandle,
                &NetworkTreeNewInitializingCallbackRegistration
                );

            PhAddSettings(settings, RTL_NUMBER_OF(settings));
        }
        break;
    }

    return TRUE;
}
