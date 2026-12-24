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

static PH_KEY_VALUE_PAIR GraphTypePairs[] =
{
    { L"None", (PVOID)TASKBAR_ICON_NONE },
    { L"CPU usage", (PVOID)TASKBAR_ICON_CPU_USAGE },
    { L"CPU history", (PVOID)TASKBAR_ICON_CPU_HISTORY },
    { L"I/O history", (PVOID)TASKBAR_ICON_IO_HISTORY },
    { L"Commit charge history", (PVOID)TASKBAR_ICON_COMMIT_HISTORY },
    { L"Physical memory history", (PVOID)TASKBAR_ICON_PHYSICAL_HISTORY },
};

static CONST PCWSTR GraphTypeStrings[] =
{
    L"None",
    L"CPU usage",
    L"CPU history",
    L"I/O history",
    L"Commit charge history",
    L"Physical memory history"
};

PCWSTR GraphTypeGetTypeString(
    _In_ ULONG SidType
    )
{
    PCWSTR string;

    if (PhFindStringSiKeyValuePairs(
        GraphTypePairs,
        sizeof(GraphTypePairs),
        SidType,
        &string
        ))
    {
        return string;
    }

    return L"None";
}

ULONG GraphTypeGetTypeInteger(
    _In_ PCWSTR SidType
    )
{
    ULONG integer;

    if (PhFindIntegerSiKeyValuePairs(
        GraphTypePairs,
        sizeof(GraphTypePairs),
        SidType,
        &integer
        ))
    {
        return integer;
    }

    return 0;
}

static VOID UpdateToolbarOptions(
    _In_ HWND WindowHandle
    )
{
    BOOLEAN toolbar = Button_GetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_TOOLBAR)) == BST_CHECKED;
    BOOLEAN search = Button_GetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_SEARCHBOX)) == BST_CHECKED;
    BOOLEAN snapshot = Button_GetCheck(GetDlgItem(WindowHandle, IDC_FINDWINDOW_SNAPSHOT)) == BST_CHECKED;

    EnableWindow(GetDlgItem(WindowHandle, IDC_ENABLE_LARGETOOLBARICON), toolbar);
    EnableWindow(GetDlgItem(WindowHandle, IDC_ENABLE_MENUBAR), toolbar && TOOLSTATUS_ENABLE_MENUBAR);
    EnableWindow(GetDlgItem(WindowHandle, IDC_ENABLE_AUTOHIDE_MENU), !toolbar || !TOOLSTATUS_ENABLE_MENUBAR ||
        Button_GetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_MENUBAR)) != BST_CHECKED);
    EnableWindow(GetDlgItem(WindowHandle, IDC_ENABLE_SEARCHBOX), toolbar);
    EnableWindow(GetDlgItem(WindowHandle, IDC_ENABLE_AUTOFOCUS_SEARCH), toolbar && search);
    EnableWindow(GetDlgItem(WindowHandle, IDC_RESOLVEGHOSTWINDOWS), toolbar);
    EnableWindow(GetDlgItem(WindowHandle, IDC_FINDWINDOW_SNAPSHOT), toolbar);
    EnableWindow(GetDlgItem(WindowHandle, IDC_FINDWINDOW_OVERLAY), toolbar && !snapshot);
}

INT_PTR CALLBACK OptionsDlgProc(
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
            HWND graphTypeHandle;

            Button_SetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_TOOLBAR), ToolStatusConfig.ToolBarEnabled ? BST_CHECKED : BST_UNCHECKED);
            Button_SetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_STATUSBAR), ToolStatusConfig.StatusBarEnabled ? BST_CHECKED : BST_UNCHECKED);
            Button_SetCheck(GetDlgItem(WindowHandle, IDC_RESOLVEGHOSTWINDOWS), ToolStatusConfig.ResolveGhostWindows ? BST_CHECKED : BST_UNCHECKED);
            Button_SetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_AUTOHIDE_MENU), ToolStatusConfig.AutoHideMenu ? BST_CHECKED : BST_UNCHECKED);
#if TOOLSTATUS_ENABLE_MENUBAR
            Button_SetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_MENUBAR), ToolStatusConfig.EnableMenuBar ? BST_CHECKED : BST_UNCHECKED);
#endif
            Button_SetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_AUTOFOCUS_SEARCH), ToolStatusConfig.SearchAutoFocus ? BST_CHECKED : BST_UNCHECKED);
            Button_SetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_LARGETOOLBARICON), ToolStatusConfig.ToolBarLargeIcons ? BST_CHECKED : BST_UNCHECKED);

            Button_SetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_SEARCHBOX), ToolStatusConfig.SearchBoxEnabled ? BST_CHECKED : BST_UNCHECKED);
            Button_SetCheck(GetDlgItem(WindowHandle, IDC_FINDWINDOW_SNAPSHOT), ToolStatusConfig.FindWindowSnapshot ? BST_CHECKED : BST_UNCHECKED);
            Button_SetCheck(GetDlgItem(WindowHandle, IDC_FINDWINDOW_OVERLAY), ToolStatusConfig.FindWindowOverlayHighlight ? BST_CHECKED : BST_UNCHECKED);
            UpdateToolbarOptions(WindowHandle);

            graphTypeHandle = GetDlgItem(WindowHandle, IDC_CURRENT);
            PhAddComboBoxStringsForDisplay(graphTypeHandle, (PCWSTR*)GraphTypeStrings, RTL_NUMBER_OF(GraphTypeStrings));
            PhSelectComboBoxOriginalString(graphTypeHandle, GraphTypeGetTypeString(PhGetIntegerSetting(SETTING_NAME_TASKBARDISPLAYSTYLE)));
        }
        break;
    case WM_COMMAND:
        switch (GET_WM_COMMAND_ID(wParam, lParam))
        {
        case IDC_ENABLE_TOOLBAR:
        case IDC_ENABLE_MENUBAR:
        case IDC_ENABLE_SEARCHBOX:
        case IDC_FINDWINDOW_SNAPSHOT:
            UpdateToolbarOptions(WindowHandle);
            break;
        }
        break;
    case WM_DESTROY:
        {
            TOOLSTATUS_CONFIG config = ToolStatusConfig;
            PPH_STRING graphTypeString;

            config.ToolBarEnabled = Button_GetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_TOOLBAR)) == BST_CHECKED;
            config.StatusBarEnabled = Button_GetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_STATUSBAR)) == BST_CHECKED;
            config.ResolveGhostWindows = Button_GetCheck(GetDlgItem(WindowHandle, IDC_RESOLVEGHOSTWINDOWS)) == BST_CHECKED;
            config.AutoHideMenu = Button_GetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_AUTOHIDE_MENU)) == BST_CHECKED;
#if TOOLSTATUS_ENABLE_MENUBAR
            config.EnableMenuBar = Button_GetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_MENUBAR)) == BST_CHECKED;
#endif
            config.SearchAutoFocus = Button_GetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_AUTOFOCUS_SEARCH)) == BST_CHECKED;
            config.ToolBarLargeIcons = Button_GetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_LARGETOOLBARICON)) == BST_CHECKED;

            config.SearchBoxEnabled = Button_GetCheck(GetDlgItem(WindowHandle, IDC_ENABLE_SEARCHBOX)) == BST_CHECKED;
            config.FindWindowSnapshot = Button_GetCheck(GetDlgItem(WindowHandle, IDC_FINDWINDOW_SNAPSHOT)) == BST_CHECKED;
            config.FindWindowOverlayHighlight = Button_GetCheck(GetDlgItem(WindowHandle, IDC_FINDWINDOW_OVERLAY)) == BST_CHECKED;

            ToolbarApplyConfig(config);

            graphTypeString = PH_AUTO(PhGetComboBoxOriginalString(GetDlgItem(WindowHandle, IDC_CURRENT)));
            if (graphTypeString)
            {
                PH_TASKBAR_ICON graphType = (PH_TASKBAR_ICON)GraphTypeGetTypeInteger(graphTypeString->Buffer);

                if (graphType != TaskbarListIconType)
                {
                    PhSetIntegerSetting(SETTING_NAME_TASKBARDISPLAYSTYLE, graphType);
                    TaskbarListIconType = graphType;
                    TaskbarIsDirty = TRUE;
                    TaskbarInitialize();
                }
            }
        }
        break;
    case WM_CTLCOLORBTN:
        return HANDLE_WM_CTLCOLORBTN(WindowHandle, wParam, lParam, PhWindowThemeControlColor);
    case WM_CTLCOLORDLG:
        return HANDLE_WM_CTLCOLORDLG(WindowHandle, wParam, lParam, PhWindowThemeControlColor);
    case WM_CTLCOLORSTATIC:
        return HANDLE_WM_CTLCOLORSTATIC(WindowHandle, wParam, lParam, PhWindowThemeControlColor);
    }

    return FALSE;
}
