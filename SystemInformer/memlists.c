/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2010-2011
 *     dmex    2017-2026
 *
 */

#include <phapp.h>
#include <secedit.h>
#include <uipresentation.h>
#include <memlistcommandp.h>
#include <phplug.h>
#include <emenu.h>
#include <settings.h>
#include <phsettings.h>
#include <actions.h>
#include <phsvccl.h>
#include <kphuser.h>
#include <ksisup.h>

#define MSG_UPDATE (WM_APP + 1)

INT_PTR CALLBACK PhpMemoryListsDlgProc(
    _In_ HWND hwndDlg,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    );

HWND PhMemoryListsWindowHandle = NULL;
static VOID (NTAPI *UnregisterDialogFunction)(HWND);
static PH_CALLBACK_REGISTRATION ProcessesUpdatedRegistration;

VOID PhShowMemoryListsDialog(
    _In_ HWND ParentWindowHandle,
    _In_opt_ VOID (NTAPI *RegisterDialog)(HWND),
    _In_opt_ VOID (NTAPI *UnregisterDialog)(HWND)
    )
{
    if (!PhMemoryListsWindowHandle)
    {
        PhMemoryListsWindowHandle = PhCreateDialog(
            PhInstanceHandle,
            MAKEINTRESOURCE(IDD_MEMLISTS),
            ParentWindowHandle,
            PhpMemoryListsDlgProc,
            NULL
            );

        if (RegisterDialog)
            RegisterDialog(PhMemoryListsWindowHandle);
        UnregisterDialogFunction = UnregisterDialog;
    }

    if (!IsWindowVisible(PhMemoryListsWindowHandle))
    {
        ShowWindow(PhMemoryListsWindowHandle, SW_SHOW);
        PhUpdateWindow(PhMemoryListsWindowHandle);
    }
    else if (IsMinimized(PhMemoryListsWindowHandle))
    {
        ShowWindow(PhMemoryListsWindowHandle, SW_RESTORE);
        PhUpdateWindow(PhMemoryListsWindowHandle);
    }
    else
        SetForegroundWindow(PhMemoryListsWindowHandle);
}

_Function_class_(PH_CALLBACK_FUNCTION)
static VOID NTAPI ProcessesUpdatedCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    if (PhMemoryListsWindowHandle)
    {
        PostMessage(PhMemoryListsWindowHandle, MSG_UPDATE, 0, 0);
    }
}

static VOID PhpUpdateMemoryListInfo(
    _In_ HWND hwndDlg
    )
{
    SYSTEM_MEMORY_LIST_INFORMATION memoryListInfo;

    if (NT_SUCCESS(NtQuerySystemInformation(
        SystemMemoryListInformation,
        &memoryListInfo,
        sizeof(SYSTEM_MEMORY_LIST_INFORMATION),
        NULL
        )))
    {
        ULONG_PTR standbyPageCount;
        ULONG_PTR repurposedPageCount;
        ULONG i;

        standbyPageCount = 0;
        repurposedPageCount = 0;

        for (i = 0; i < 8; i++)
        {
            standbyPageCount += memoryListInfo.PageCountByPriority[i];
            repurposedPageCount += memoryListInfo.RepurposedPagesByPriority[i];
        }

        PhSetDialogItemText(hwndDlg, IDC_ZLISTZEROED_V, PhaFormatSize((ULONG64)memoryListInfo.ZeroPageCount * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTFREE_V, PhaFormatSize((ULONG64)memoryListInfo.FreePageCount * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTMODIFIED_V, PhaFormatSize((ULONG64)memoryListInfo.ModifiedPageCount * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTMODIFIEDNOWRITE_V, PhaFormatSize((ULONG64)memoryListInfo.ModifiedNoWritePageCount * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTBAD_V, PhaFormatSize((ULONG64)memoryListInfo.BadPageCount * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY_V, PhaFormatSize((ULONG64)standbyPageCount * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY0_V, PhaFormatSize((ULONG64)memoryListInfo.PageCountByPriority[0] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY1_V, PhaFormatSize((ULONG64)memoryListInfo.PageCountByPriority[1] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY2_V, PhaFormatSize((ULONG64)memoryListInfo.PageCountByPriority[2] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY3_V, PhaFormatSize((ULONG64)memoryListInfo.PageCountByPriority[3] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY4_V, PhaFormatSize((ULONG64)memoryListInfo.PageCountByPriority[4] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY5_V, PhaFormatSize((ULONG64)memoryListInfo.PageCountByPriority[5] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY6_V, PhaFormatSize((ULONG64)memoryListInfo.PageCountByPriority[6] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY7_V, PhaFormatSize((ULONG64)memoryListInfo.PageCountByPriority[7] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED_V, PhaFormatSize((ULONG64)repurposedPageCount * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED0_V, PhaFormatSize((ULONG64)memoryListInfo.RepurposedPagesByPriority[0] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED1_V, PhaFormatSize((ULONG64)memoryListInfo.RepurposedPagesByPriority[1] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED2_V, PhaFormatSize((ULONG64)memoryListInfo.RepurposedPagesByPriority[2] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED3_V, PhaFormatSize((ULONG64)memoryListInfo.RepurposedPagesByPriority[3] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED4_V, PhaFormatSize((ULONG64)memoryListInfo.RepurposedPagesByPriority[4] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED5_V, PhaFormatSize((ULONG64)memoryListInfo.RepurposedPagesByPriority[5] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED6_V, PhaFormatSize((ULONG64)memoryListInfo.RepurposedPagesByPriority[6] * PAGE_SIZE, ULONG_MAX)->Buffer);
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED7_V, PhaFormatSize((ULONG64)memoryListInfo.RepurposedPagesByPriority[7] * PAGE_SIZE, ULONG_MAX)->Buffer);

        if (WindowsVersion >= WINDOWS_8)
            PhSetDialogItemText(hwndDlg, IDC_ZLISTMODIFIEDPAGEFILE_V, PhaFormatSize((ULONG64)memoryListInfo.ModifiedPageCountPageFile * PAGE_SIZE, ULONG_MAX)->Buffer);
        else
            PhSetDialogItemText(hwndDlg, IDC_ZLISTMODIFIEDPAGEFILE_V, PhLocalizeString(L"N/A"));
    }
    else
    {
        PhSetDialogItemText(hwndDlg, IDC_ZLISTZEROED_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTFREE_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTMODIFIED_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTMODIFIEDNOWRITE_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTMODIFIEDPAGEFILE_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTBAD_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY0_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY1_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY2_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY3_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY4_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY5_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY6_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTSTANDBY7_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED0_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED1_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED2_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED3_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED4_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED5_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED6_V, PhLocalizeString(L"Unknown"));
        PhSetDialogItemText(hwndDlg, IDC_ZLISTREPURPOSED7_V, PhLocalizeString(L"Unknown"));
    }
}

PPH_STRING PhpCreateCommandStatusString(PCWSTR Message, NTSTATUS Status)
{
    return PhpFormatUiCommandStatus(Message, Status);
}

NTSTATUS PhpMemoryListCommandCommon(
    _In_ HWND ParentWindow,
    _In_ SYSTEM_MEMORY_LIST_COMMAND Command
    )
{
    NTSTATUS status;

    PhSetCursor(PhLoadCursor(NULL, IDC_WAIT));
    status = NtSetSystemInformation(
        SystemMemoryListInformation,
        &Command,
        sizeof(SYSTEM_MEMORY_LIST_COMMAND)
        );
    PhSetCursor(PhLoadCursor(NULL, IDC_ARROW));

    if (status == STATUS_PRIVILEGE_NOT_HELD)
    {
        if (!PhGetOwnTokenAttributes().Elevated)
        {
            if (PhUiConnectToPhSvc(ParentWindow, FALSE))
            {
                PhSetCursor(PhLoadCursor(NULL, IDC_WAIT));
                status = PhSvcCallIssueMemoryListCommand(Command);
                PhSetCursor(PhLoadCursor(NULL, IDC_ARROW));
                PhUiDisconnectFromPhSvc();
            }
            else
            {
                // User cancelled elevation.
                status = STATUS_CANCELLED;
            }
        }
    }

    return status;
}

_Function_class_(PH_MEMORY_LIST_COMMAND_CALLBACK)
VOID NTAPI PhpEmptyWorkingSetsCommand(
    _In_ HWND ParentWindow,
    _Out_ PPH_STRING* Message
    )
{
    NTSTATUS status;

    status = PhpMemoryListCommandCommon(ParentWindow, MemoryEmptyWorkingSets);

    if (NT_SUCCESS(status))
        *Message = PhCreateString(PhLocalizeString(L"Working sets emptied."));
    else
        *Message = PhpCreateCommandStatusString(PhLocalizeString(L"Unable to empty working sets."), status);
}

_Function_class_(PH_MEMORY_LIST_COMMAND_CALLBACK)
VOID NTAPI PhpFlushModifiedListCommand(
    _In_ HWND ParentWindow,
    _Out_ PPH_STRING* Message
    )
{
    NTSTATUS status;

    status = PhpMemoryListCommandCommon(ParentWindow, MemoryFlushModifiedList);

    if (NT_SUCCESS(status))
        *Message = PhCreateString(PhLocalizeString(L"Modified page lists emptied."));
    else
        *Message = PhpCreateCommandStatusString(PhLocalizeString(L"Unable to empty modified page lists."), status);
}

_Function_class_(PH_MEMORY_LIST_COMMAND_CALLBACK)
VOID NTAPI PhpPurgeStandbyListCommand(
    _In_ HWND ParentWindow,
    _Out_ PPH_STRING* Message
    )
{
    NTSTATUS status;

    status = PhpMemoryListCommandCommon(ParentWindow, MemoryPurgeStandbyList);

    if (NT_SUCCESS(status))
        *Message = PhCreateString(PhLocalizeString(L"Standby lists emptied."));
    else
        *Message = PhpCreateCommandStatusString(PhLocalizeString(L"Unable to empty standby lists."), status);
}

_Function_class_(PH_MEMORY_LIST_COMMAND_CALLBACK)
VOID NTAPI PhpPurgeLowPriorityStandbyListCommand(
    _In_ HWND ParentWindow,
    _Out_ PPH_STRING* Message
    )
{
    NTSTATUS status;

    status = PhpMemoryListCommandCommon(ParentWindow, MemoryPurgeLowPriorityStandbyList);

    if (NT_SUCCESS(status))
        *Message = PhCreateString(PhLocalizeString(L"Priority 0 standby list emptied."));
    else
        *Message = PhpCreateCommandStatusString(PhLocalizeString(L"Unable to empty priority 0 standby list."), status);
}

_Function_class_(PH_MEMORY_LIST_COMMAND_CALLBACK)
VOID NTAPI PhpCombineMemoryListsCommand(
    _In_ HWND ParentWindow,
    _Out_ PPH_STRING* Message
    )
{
    NTSTATUS status;
    MEMORY_COMBINE_INFORMATION_EX combineInfo = { 0 };

    PhSetCursor(PhLoadCursor(NULL, IDC_WAIT));
    status = NtSetSystemInformation(
        SystemCombinePhysicalMemoryInformation,
        &combineInfo,
        sizeof(MEMORY_COMBINE_INFORMATION_EX)
        );
    PhSetCursor(PhLoadCursor(NULL, IDC_ARROW));

    if (NT_SUCCESS(status))
    {
        PH_FORMAT format[5];

        // Memory pages combined: %s (%llu pages)
        PhInitFormatS(&format[0], PhLocalizeString(L"Memory pages combined: "));
        PhInitFormatSize(&format[1], combineInfo.PagesCombined * PAGE_SIZE);
        PhInitFormatS(&format[2], L" (");
        PhInitFormatI64U(&format[3], combineInfo.PagesCombined);
        PhInitFormatS(&format[4], PhLocalizeString(L" pages)"));

        *Message = PhFormat(format, RTL_NUMBER_OF(format), 0);
    }
    else
    {
        *Message = PhpCreateCommandStatusString(PhLocalizeString(L"Unable to combine memory pages."), status);
    }
}

_Function_class_(PH_MEMORY_LIST_COMMAND_CALLBACK)
VOID NTAPI PhpEmptyCompressionStoreCommand(
    _In_ HWND ParentWindow,
    _Out_ PPH_STRING* Message
    )
{
    NTSTATUS status;

    if (KsiLevel() < KphLevelMax)
    {
        PhShowKsiNotConnected(
            ParentWindow,
            PhLocalizeString(L"Emptying the compression store requires a connection to the kernel driver.")
            );

        *Message = NULL;
        return;
    }

    PhSetCursor(PhLoadCursor(NULL, IDC_WAIT));
    status = KphSystemControl(
        KphSystemControlEmptyCompressionStore,
        NULL,
        0
        );
    PhSetCursor(PhLoadCursor(NULL, IDC_ARROW));

    if (NT_SUCCESS(status))
        *Message = PhCreateString(PhLocalizeString(L"Compression stores emptied."));
    else
        *Message = PhpCreateCommandStatusString(PhLocalizeString(L"Unable to empty compression stores."), status);
}

_Function_class_(PH_MEMORY_LIST_COMMAND_CALLBACK)
VOID NTAPI PhpEmptyRegistryCacheCommand(
    _In_ HWND ParentWindow,
    _Out_ PPH_STRING* Message
    )
{
    NTSTATUS status;

    PhSetCursor(PhLoadCursor(NULL, IDC_WAIT));
    status = NtSetSystemInformation(SystemRegistryReconciliationInformation, NULL, 0);
    PhSetCursor(PhLoadCursor(NULL, IDC_ARROW));

    if (NT_SUCCESS(status))
        *Message = PhCreateString(PhLocalizeString(L"Registry cache emptied."));
    else
        *Message = PhpCreateCommandStatusString(PhLocalizeString(L"Unable to empty registry cache."), status);
}

_Function_class_(PH_MEMORY_LIST_COMMAND_CALLBACK)
VOID NTAPI PhpEmptySystemFileCacheCommand(
    _In_ HWND ParentWindow,
    _Out_ PPH_STRING* Message
    )
{
    NTSTATUS status;
    SYSTEM_FILECACHE_INFORMATION cacheInfo = { 0 };

    PhAdjustPrivilege(NULL, SE_INCREASE_QUOTA_PRIVILEGE, TRUE);

    PhGetSystemFileCacheSize(&cacheInfo);

    PhSetCursor(PhLoadCursor(NULL, IDC_WAIT));
    status = PhSetSystemFileCacheSize(
        MAXSIZE_T,
        MAXSIZE_T,
        0
        );
    PhSetCursor(PhLoadCursor(NULL, IDC_ARROW));

    if (NT_SUCCESS(status))
    {
        PH_FORMAT format[5];

        // System file cache emptied: %s (%llu pages)
        PhInitFormatS(&format[0], PhLocalizeString(L"System file cache emptied: "));
        PhInitFormatSize(&format[1], cacheInfo.CurrentSize);
        PhInitFormatS(&format[2], L" (");
        PhInitFormatI64U(&format[3], cacheInfo.CurrentSize / PAGE_SIZE);
        PhInitFormatS(&format[4], PhLocalizeString(L" pages)"));

        *Message = PhFormat(format, RTL_NUMBER_OF(format), 0);
    }
    else
    {
        *Message = PhpCreateCommandStatusString(PhLocalizeString(L"Unable to empty system file cache."), status);
    }
}

_Function_class_(PH_MEMORY_LIST_COMMAND_CALLBACK)
VOID NTAPI PhpFlushModifiedFileCacheCommand(
    _In_ HWND ParentWindow,
    _Out_ PPH_STRING* Message
    )
{
    NTSTATUS status;

    PhSetCursor(PhLoadCursor(NULL, IDC_WAIT));
    status = PhFlushVolumeCache();
    PhSetCursor(PhLoadCursor(NULL, IDC_ARROW));

    if (NT_SUCCESS(status))
        *Message = PhCreateString(PhLocalizeString(L"Volume file cache flushed to disk."));
    else
        *Message = PhpCreateCommandStatusString(PhLocalizeString(L"Unable to flush volume file cache."), status);
}

static const PH_MEMORY_LIST_COMMAND_ENTRY PhMemoryListCommands[] =
{
    { PhpCombineMemoryListsCommand, PH_STRINGREF_INIT(L"Combining memory pages...") },
    { PhpEmptyCompressionStoreCommand, PH_STRINGREF_INIT(L"Emptying compression store...") },
    { PhpEmptySystemFileCacheCommand, PH_STRINGREF_INIT(L"Emptying system file cache ...") },
    { PhpEmptyRegistryCacheCommand, PH_STRINGREF_INIT(L"Emptying registry cache...") },
    { PhpEmptyWorkingSetsCommand, PH_STRINGREF_INIT(L"Emptying working sets...") },
    { PhpFlushModifiedListCommand, PH_STRINGREF_INIT(L"Emptying modified page list...") },
    { PhpFlushModifiedFileCacheCommand, PH_STRINGREF_INIT(L"Emptying modified file cache...") },
    { PhpPurgeStandbyListCommand, PH_STRINGREF_INIT(L"Emptying standby list...") },
    { PhpPurgeLowPriorityStandbyListCommand, PH_STRINGREF_INIT(L"Emptying priority 0 standby list...") },
};

_Function_class_(USER_THREAD_START_ROUTINE)
NTSTATUS NTAPI PhMemoryListCommandThread(PVOID ThreadParameter)
{
    return PhpRunMemoryListCommands(ThreadParameter);
}

HRESULT CALLBACK PhMemoryListCommandDialogCallbackProc(
    _In_ HWND WindowHandle,
    _In_ UINT Notification,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam,
    _In_ LONG_PTR Context
    )
{
    PPH_MEMORY_LIST_COMMAND_CONTEXT context = (PPH_MEMORY_LIST_COMMAND_CONTEXT)Context;

    switch (Notification)
    {
    case TDN_CREATED:
        {
            NTSTATUS status;
            HANDLE threadHandle;

            context->WindowHandle = WindowHandle;
            PhInitializeQueuedLock(&context->MessageLock);

            SendMessage(WindowHandle, TDM_ENABLE_BUTTON, IDCLOSE, FALSE);

            if (context->CommandsCount == 1)
            {
                SendMessage(WindowHandle, TDM_SET_MARQUEE_PROGRESS_BAR, TRUE, 0);
                SendMessage(WindowHandle, TDM_SET_PROGRESS_BAR_MARQUEE, TRUE, 1);
            }

            if (NT_SUCCESS(status = PhCreateThreadEx(
                &threadHandle,
                PhMemoryListCommandThread,
                context
                )))
            {
                context->ThreadHandle = threadHandle;
            }
            else
            {
                PhShowStatus(WindowHandle, PhLocalizeString(L"Unable to create the window."), status, 0);
            }
        }
        break;
    case TDN_BUTTON_CLICKED:
        {
            if ((INT)wParam == IDCANCEL)
            {
                InterlockedExchange(&context->Cancel, TRUE);
                SendMessage(WindowHandle, TDM_ENABLE_BUTTON, IDCANCEL, FALSE);
            }
        }
        break;
    case TDN_TIMER:
        {
            PPH_STRING string;
            ULONG commandsComplete;

            if (context->Completed)
                break;

            string = PhpReferenceMemoryListCommandMessage(context, &commandsComplete);

            if (string)
            {
                SendMessage(WindowHandle, TDM_SET_ELEMENT_TEXT, TDE_CONTENT, (LPARAM)string->Buffer);
                PhDereferenceObject(string);
            }

            if (commandsComplete == context->CommandsCount)
            {
                if (context->CommandsCount == 1)
                {
                    SendMessage(WindowHandle, TDM_SET_MARQUEE_PROGRESS_BAR, FALSE, 0);
                    SendMessage(WindowHandle, TDM_SET_PROGRESS_BAR_MARQUEE, FALSE, 0);
                }

                SendMessage(WindowHandle, TDM_SET_PROGRESS_BAR_POS, (WPARAM)100, 0);

                SendMessage(WindowHandle, TDM_ENABLE_BUTTON, IDCLOSE, TRUE);
                SendMessage(WindowHandle, TDM_ENABLE_BUTTON, IDCANCEL, FALSE);

                context->Completed = TRUE;
            }
            else if (context->CommandsCount > 1)
            {
                FLOAT progress = (FLOAT)(commandsComplete + 1) / context->CommandsCount;
                SendMessage(WindowHandle, TDM_SET_PROGRESS_BAR_POS, (WPARAM)(progress * 100), 0);
            }
        }
        break;
    }

    return S_OK;
}

VOID PhMemoryListCommandDialog(
    _In_ HWND PrentWindow,
    _In_ PPH_MEMORY_LIST_COMMAND_CONTEXT Context
    )
{
    TASKDIALOGCONFIG config;
    PPH_MEMORY_LIST_COMMAND_CONTEXT context;

    context = PhAllocateCopy(Context, sizeof(PH_MEMORY_LIST_COMMAND_CONTEXT));

    memset(&config, 0, sizeof(TASKDIALOGCONFIG));
    config.cbSize = sizeof(TASKDIALOGCONFIG);
    config.dwFlags = TDF_USE_HICON_MAIN | TDF_POSITION_RELATIVE_TO_WINDOW | TDF_SHOW_PROGRESS_BAR | TDF_CAN_BE_MINIMIZED | TDF_CALLBACK_TIMER;
    config.dwCommonButtons = TDCBF_CLOSE_BUTTON | TDCBF_CANCEL_BUTTON;
    config.hMainIcon = PhGetApplicationIcon(FALSE, PhGetWindowDpi(PrentWindow));
    config.pfCallback = PhMemoryListCommandDialogCallbackProc;
    config.hwndParent = PrentWindow;
    config.lpCallbackData = (LONG_PTR)context;
    config.pszWindowTitle = PhApplicationName;
    if (context->CommandsCount > 1)
        config.pszMainInstruction = PhLocalizeString(L"Executing memory commands...");
    else
        config.pszMainInstruction = PhLocalizeString(L"Executing memory command...");
    config.pszContent = L" ";
    config.cxWidth = 200;

    TaskDialogIndirect(&config, NULL, NULL, NULL);

    if (context->ThreadHandle)
        NtWaitForSingleObject(context->ThreadHandle, FALSE, NULL);

    PhClearReference(&context->Message);

    PhFree(context);
}

VOID PhShowMemoryListCommand(
    _In_ HWND ParentWindow,
    _In_ HWND ButtonWindow,
    _In_ BOOLEAN ShowTopAlign
    )
{
    PPH_EMENU menu;
    RECT buttonRect = { 0 };
    PPH_EMENU_ITEM selectedItem;

    menu = PhCreateEMenu();
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, 0, PhLocalizeString(L"&Combine memory pages"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, 1, PhLocalizeString(L"Empty &compression cache"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, 2, PhLocalizeString(L"Empty system &file cache"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, 3, PhLocalizeString(L"Empty &registry cache"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, 4, PhLocalizeString(L"Empty &working sets"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, 5, PhLocalizeString(L"Empty &modified page list"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, 6, PhLocalizeString(L"Empty &modified file cache"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, 7, PhLocalizeString(L"Empty &standby list"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, 8, PhLocalizeString(L"Empty &priority 0 standby list"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(0, RTL_NUMBER_OF(PhMemoryListCommands), PhLocalizeString(L"Empty &all"), NULL, NULL), ULONG_MAX);

    if (ShowTopAlign)
    {
        PhGetWindowRect(ButtonWindow, &buttonRect);
        selectedItem = PhShowEMenu(
            menu,
            ParentWindow,
            PH_EMENU_SHOW_LEFTRIGHT,
            PH_ALIGN_LEFT | PH_ALIGN_BOTTOM,
            buttonRect.left,
            buttonRect.top
            );
    }
    else
    {
        POINT point;

        PhGetClientRect(ButtonWindow, &buttonRect);
        point.x = 0;
        point.y = buttonRect.bottom;
        PhClientToScreen(ButtonWindow, &point);

        selectedItem = PhShowEMenu(
            menu,
            ParentWindow,
            PH_EMENU_SHOW_LEFTRIGHT,
            PH_ALIGN_LEFT | PH_ALIGN_TOP,
            point.x,
            point.y
            );
    }

    if (selectedItem)
    {
        PH_MEMORY_LIST_COMMAND_CONTEXT context;

        memset(&context, 0, sizeof(PH_MEMORY_LIST_COMMAND_CONTEXT));

        if (selectedItem->Id < RTL_NUMBER_OF(PhMemoryListCommands))
        {
            context.CommandsCount = 1;
            context.Commands[0] = PhMemoryListCommands[selectedItem->Id];
            PhMemoryListCommandDialog(ParentWindow, &context);
        }
        else if (!PhGetOwnTokenAttributes().Elevated)
        {
            PhShowStatus(ParentWindow, PhLocalizeString(L"Unable to empty the memory list."), 0, ERROR_ELEVATION_REQUIRED);
        }
        else
        {
            context.CommandsCount = RTL_NUMBER_OF(PhMemoryListCommands);
            memcpy(
                context.Commands,
                PhMemoryListCommands,
                sizeof(PH_MEMORY_LIST_COMMAND_ENTRY) * context.CommandsCount
                );
            PhMemoryListCommandDialog(ParentWindow, &context);
        }
    }

    PhDestroyEMenu(menu);
}

INT_PTR CALLBACK PhpMemoryListsDlgProc(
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
            PhAdjustPrivilege(NULL, SE_PROF_SINGLE_PROCESS_PRIVILEGE, TRUE);

            PhRegisterCallback(PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent), ProcessesUpdatedCallback, NULL, &ProcessesUpdatedRegistration);
            PhpUpdateMemoryListInfo(hwndDlg);

            if (PhValidWindowPlacementFromSetting(SETTING_MEMORY_LISTS_WINDOW_POSITION))
                PhLoadWindowPlacementFromSetting(SETTING_MEMORY_LISTS_WINDOW_POSITION, NULL, hwndDlg);
            else
                PhCenterWindow(hwndDlg, GetParent(hwndDlg));
            PhRegisterDialog(hwndDlg);

            PhInitializeWindowTheme(hwndDlg, PhEnableThemeSupport);
        }
        break;
    case WM_DESTROY:
        {
            PhUnregisterDialog(hwndDlg);
            PhSaveWindowPlacementToSetting(SETTING_MEMORY_LISTS_WINDOW_POSITION, NULL, hwndDlg);

            PhUnregisterCallback(PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent), &ProcessesUpdatedRegistration);

            if (UnregisterDialogFunction)
                UnregisterDialogFunction(hwndDlg);
            PhMemoryListsWindowHandle = NULL;
        }
        break;
    case WM_COMMAND:
        {
            switch (GET_WM_COMMAND_ID(wParam, lParam))
            {
            case IDCANCEL:
            case IDOK:
                DestroyWindow(hwndDlg);
                break;
            case IDC_EMPTY:
                {
                    PhShowMemoryListCommand(hwndDlg, GET_WM_COMMAND_HWND(wParam, lParam), FALSE);
                }
                break;
            }
        }
        break;
    case MSG_UPDATE:
        {
            PhpUpdateMemoryListInfo(hwndDlg);
        }
        break;
    case WM_CTLCOLORBTN:
        return HANDLE_WM_CTLCOLORBTN(hwndDlg, wParam, lParam, PhWindowThemeControlColor);
    case WM_CTLCOLORDLG:
        return HANDLE_WM_CTLCOLORDLG(hwndDlg, wParam, lParam, PhWindowThemeControlColor);
    case WM_CTLCOLORSTATIC:
        return HANDLE_WM_CTLCOLORSTATIC(hwndDlg, wParam, lParam, PhWindowThemeControlColor);
    }

    return FALSE;
}
