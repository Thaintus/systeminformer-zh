/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2010-2015
 *     dmex    2018-2026
 *
 */

#include "exttools.h"
#include <trace.h>

// Private identity for our structural popup. A writable byte has a unique
// address even when identical read-only constants are folded by the linker.
static UCHAR EtSystemMenuContextTag;

PPH_PLUGIN PluginInstance = NULL;
HWND ProcessTreeNewHandle = NULL;
HWND NetworkTreeNewHandle = NULL;
RTL_STATIC_LIST_HEAD(EtProcessNodeListHead);
RTL_STATIC_LIST_HEAD(EtProcessBlockListHead);
RTL_STATIC_LIST_HEAD(EtNetworkBlockListHead);
PH_CALLBACK_REGISTRATION PluginLoadCallbackRegistration;
PH_CALLBACK_REGISTRATION PluginUnloadCallbackRegistration;
PH_CALLBACK_REGISTRATION PluginShowOptionsCallbackRegistration;
PH_CALLBACK_REGISTRATION PluginMenuItemCallbackRegistration;
PH_CALLBACK_REGISTRATION PluginTreeNewMessageCallbackRegistration;
PH_CALLBACK_REGISTRATION ApplicationGroupValueCallbackRegistration;
PH_CALLBACK_REGISTRATION PluginPhSvcRequestCallbackRegistration;
PH_CALLBACK_REGISTRATION MainMenuInitializingCallbackRegistration;
PH_CALLBACK_REGISTRATION MainWindowShowingCallbackRegistration;
PH_CALLBACK_REGISTRATION ProcessesUpdatedCallbackRegistration;
PH_CALLBACK_REGISTRATION ProcessPropertiesInitializingCallbackRegistration;
PH_CALLBACK_REGISTRATION ServicesPropertiesInitializingCallbackRegistration;
PH_CALLBACK_REGISTRATION HandlePropertiesInitializingCallbackRegistration;
PH_CALLBACK_REGISTRATION HandlePropertiesWindowInitializedCallbackRegistration;
PH_CALLBACK_REGISTRATION HandlePropertiesWindowUninitializingCallbackRegistration;
PH_CALLBACK_REGISTRATION ProcessMenuInitializingCallbackRegistration;
PH_CALLBACK_REGISTRATION ThreadMenuInitializingCallbackRegistration;
PH_CALLBACK_REGISTRATION ModuleMenuInitializingCallbackRegistration;
PH_CALLBACK_REGISTRATION ProcessTreeNewInitializingCallbackRegistration;
PH_CALLBACK_REGISTRATION NetworkTreeNewInitializingCallbackRegistration;
PH_CALLBACK_REGISTRATION SystemInformationInitializingCallbackRegistration;
PH_CALLBACK_REGISTRATION MiniInformationInitializingCallbackRegistration;
PH_CALLBACK_REGISTRATION TrayIconsInitializingCallbackRegistration;
static PH_CALLBACK_REGISTRATION ProcessItemAddedCallbackRegistration;
static PH_CALLBACK_REGISTRATION ProcessItemRemovedCallbackRegistration;
static PH_CALLBACK_REGISTRATION NetworkItemAddedCallbackRegistration;
static PH_CALLBACK_REGISTRATION NetworkItemRemovedCallbackRegistration;
PH_CALLBACK_REGISTRATION ProcessItemsUpdatedCallbackRegistration;
PH_CALLBACK_REGISTRATION ProcessStatsEventCallbackRegistration;
PH_CALLBACK_REGISTRATION SettingsUpdatedCallbackRegistration;

ULONG EtWindowsVersion = WINDOWS_ANCIENT;
BOOLEAN EtIsExecutingInWow64 = FALSE;
BOOLEAN EtGpuFahrenheitEnabled = FALSE;
BOOLEAN EtNpuFahrenheitEnabled = FALSE;
ULONG EtSampleCount = 0;
ET_ZERO_HISTORY EtZeroHistory;
ULONG ProcessesUpdatedCount = 0;
static HANDLE ModuleProcessId = NULL;
ULONG EtRateIntervalMs = 1000;
USHORT EtMaxPrecisionUnit = 2;
BOOLEAN EtGraphShowText = FALSE;
BOOLEAN EtEnableScaleGraph = FALSE;
BOOLEAN EtEnableScaleText = FALSE;
BOOLEAN EtPropagateCpuUsage = FALSE;
BOOLEAN EtEnableAvxSupport = FALSE;

EXTENDEDTOOLS_INTERFACE PluginInterface =
{
    EXTENDEDTOOLS_INTERFACE_VERSION,
    EtLookupTotalGpuAdapterUtilization,
    EtLookupTotalGpuAdapterDedicated,
    EtLookupTotalGpuAdapterShared,
    EtLookupTotalGpuAdapterEngineUtilization,
    EtLookupProcessIoStatistics,
    EtLookupProcessGpuStatistics,
    EtLookupProcessGpuEngineUtilization
};

/**
 * Callback for plugin loading.
 *
 * \param Parameter Startup parameters.
 * \param Context Unused.
 */
_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI LoadCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_STARTUP_PARAMETERS StartupParameters = (PPH_STARTUP_PARAMETERS)Parameter;
    PPH_LIST discoveredAdapterList = NULL;

    if (StartupParameters->PhSvc)
        return;

    EtWindowsVersion = PhWindowsVersion;
    EtIsExecutingInWow64 = PhIsExecutingInWow64();

    EtLoadSettings();
    EtEtwStatisticsInitialization();

    // The GPU and NPU monitors synchronously consume this transient discovery
    // list. LoadCallback owns the list and its adapter handles.
    if (
        PhGetIntegerSetting(SETTING_NAME_ENABLE_GPU_MONITOR) ||
        PhGetIntegerSetting(SETTING_NAME_ENABLE_NPU_MONITOR)
        )
    {
        discoveredAdapterList = EtInitializeGraphicsAdapters();
    }

    EtGpuMonitorInitialization(discoveredAdapterList);
    EtNpuMonitorInitialization(discoveredAdapterList);

    if (discoveredAdapterList)
        EtUninitializeGraphicsAdapters(discoveredAdapterList);

    EtFramesMonitorInitialization();
}

/**
 * Callback for plugin unloading.
 *
 * \param Parameter Unload parameters.
 * \param Context Unused.
 */
_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI UnloadCallback(
    _In_ PVOID Parameter,
    _In_ PVOID Context
    )
{
    BOOLEAN SessionEnding = (BOOLEAN)PtrToUlong(Parameter);

    // Skip ETW when the system is shutting down. (dmex)
    if (SessionEnding)
        return;

    EtEtwStatisticsUninitialization();
    EtFramesMonitorUninitialization();
}

/**
 * Callback for showing plugin options.
 *
 * \param Parameter Options pointers.
 * \param Context Unused.
 */
_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI ShowOptionsCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PLUGIN_OPTIONS_POINTERS optionsEntry = (PPH_PLUGIN_OPTIONS_POINTERS)Parameter;

    if (optionsEntry)
    {
        optionsEntry->CreateSection(
            L"ExtendedTools",
            PluginInstance->DllBase,
            MAKEINTRESOURCE(IDD_OPTIONS),
            OptionsDlgProc,
            NULL
            );
    }
}

/**
 * Callback for menu item clicks.
 *
 * \param Parameter Menu item info.
 * \param Context Unused.
 */
_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI MenuItemCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PLUGIN_MENU_ITEM menuItem = Parameter;

    switch (menuItem->Id)
    {
    case ID_PROCESS_UNLOADEDMODULES:
        {
            EtShowUnloadedDllsDialog(menuItem->OwnerWindow, menuItem->Context);
        }
        break;
    case ID_PROCESS_WSWATCH:
        {
            EtShowWsWatchDialog(menuItem->OwnerWindow, menuItem->Context);
        }
        break;
    case ID_THREAD_CANCELIO:
        {
            EtUiCancelIoThread(menuItem->OwnerWindow, menuItem->Context);
        }
        break;
    case ID_MODULE_SERVICES:
        {
            EtShowModuleServicesDialog(
                menuItem->OwnerWindow,
                ModuleProcessId,
                ((PPH_MODULE_ITEM)menuItem->Context)->Name
                );
        }
        break;
    case ID_REPARSE_POINTS:
    case ID_REPARSE_OBJID:
    case ID_REPARSE_SDDL:
        {
            EtShowReparseDialog(menuItem->OwnerWindow, UlongToPtr(menuItem->Id));
        }
        break;
    case ID_PROCESS_WAITCHAIN:
        {
            EtShowWaitChainProcessDialog(menuItem->OwnerWindow, menuItem->Context);
        }
        break;
    case ID_THREAD_WAITCHAIN:
        {
            EtShowWaitChainThreadDialog(menuItem->OwnerWindow, menuItem->Context);
        }
        break;
    case ID_PIPE_ENUM:
        {
            EtShowPipeEnumDialog(menuItem->OwnerWindow);
        }
        break;
    case ID_SMBIOS:
        {
            EtShowSMBIOSDialog(menuItem->OwnerWindow);
        }
        break;
    case ID_ACPI:
        {
            EtShowAcpiTableDialog(menuItem->OwnerWindow);
        }
        break;
    case ID_FIRMWARE:
        {
            EtShowFirmwareDialog(menuItem->OwnerWindow);
        }
        break;
    case ID_OBJMGR:
        {
            EtShowObjectManagerDialog(menuItem->OwnerWindow);
        }
        break;
    case ID_POOL_TABLE:
        {
            EtShowPoolTableDialog(menuItem->OwnerWindow);
        }
        break;
    case ID_TPM:
        {
            EtShowTpmDialog(menuItem->OwnerWindow);
        }
        break;
    case ID_WBCL:
        {
            EtShowWbclDialog(menuItem->OwnerWindow);
        }
        break;
    case ID_POWER_GRID:
        {
            EtShowPowerGridDialog(menuItem->OwnerWindow);
        }
        break;
    case ID_CACHE_LATENCY:
        {
            EtShowCacheLatencyDialog(menuItem->OwnerWindow);
        }
        break;
    }
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI TreeNewMessageCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PLUGIN_TREENEW_MESSAGE message = Parameter;

    if (message->TreeNewHandle == ProcessTreeNewHandle)
        EtProcessTreeNewMessage(Parameter);
    else if (message->TreeNewHandle == NetworkTreeNewHandle)
        EtNetworkTreeNewMessage(Parameter);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI PhSvcRequestCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    if (!Parameter)
        return;

    DispatchPhSvcRequest(Parameter);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI MainMenuInitializingCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PLUGIN_MENU_INFORMATION menuInfo = Parameter;
    PPH_EMENU_ITEM systemMenu;
    PPH_EMENU_ITEM bootMenuItem;
    PPH_EMENU_ITEM tpmMenuItem;
    PPH_EMENU_ITEM reparsePointsMenu;
    PPH_EMENU_ITEM reparseObjIdMenu;
    PPH_EMENU_ITEM reparseSsdlMenu;

    if (menuInfo->u.MainMenu.SubMenuIndex != PH_MENU_ITEM_LOCATION_TOOLS)
        return;

    systemMenu = NULL;

    if (menuInfo->Menu->Items)
    {
        for (ULONG i = 0; i < menuInfo->Menu->Items->Count; i++)
        {
            PPH_EMENU_ITEM candidate = menuInfo->Menu->Items->Items[i];

            if (candidate->Context == &EtSystemMenuContextTag)
            {
                systemMenu = candidate;
                break;
            }
        }
    }

    if (!systemMenu)
    {
        // Keep commands owned by other plugins separate even when their popup
        // has the same caption. Children still use the normal plugin routing.
        systemMenu = PhCreateEMenuItem(0, 0, PhLocalizeString(L"&System"), NULL, &EtSystemMenuContextTag);
        PhInsertEMenuItem(menuInfo->Menu, systemMenu, ULONG_MAX);
    }

    PhInsertEMenuItem(systemMenu, PhPluginCreateEMenuItem(PluginInstance, 0, ID_POOL_TABLE, PhLocalizeString(L"Poo&l Table"), NULL), ULONG_MAX);
    //PhInsertEMenuItem(systemMenu, PhPluginCreateEMenuItem(PluginInstance, 0, ID_OBJMGR, L"&Object Manager", NULL), ULONG_MAX);
    PhInsertEMenuItem(systemMenu, PhPluginCreateEMenuItem(PluginInstance, 0, ID_SMBIOS, L"SM&BIOS", NULL), ULONG_MAX);
    PhInsertEMenuItem(systemMenu, PhPluginCreateEMenuItem(PluginInstance, 0, ID_ACPI, PhLocalizeString(L"&ACPI Tables"), NULL), ULONG_MAX);
    PhInsertEMenuItem(systemMenu, bootMenuItem = PhPluginCreateEMenuItem(PluginInstance, 0, ID_FIRMWARE, PhLocalizeString(L"Firm&ware Table"), NULL), ULONG_MAX);
    PhInsertEMenuItem(systemMenu, tpmMenuItem = PhPluginCreateEMenuItem(PluginInstance, 0, ID_TPM, PhLocalizeString(L"&Trusted Platform Module"), NULL), ULONG_MAX);
    PhInsertEMenuItem(systemMenu, PhPluginCreateEMenuItem(PluginInstance, 0, ID_WBCL, PhLocalizeString(L"Boot Configuration &Log"), NULL), ULONG_MAX);
    PhInsertEMenuItem(systemMenu, PhPluginCreateEMenuItem(PluginInstance, 0, ID_POWER_GRID, PhLocalizeString(L"Power &Forecast"), NULL), ULONG_MAX);
    PhInsertEMenuItem(systemMenu, PhPluginCreateEMenuItem(PluginInstance, 0, ID_CACHE_LATENCY, PhLocalizeString(L"Cache &Latency"), NULL), ULONG_MAX);
    PhInsertEMenuItem(systemMenu, PhPluginCreateEMenuItem(PluginInstance, 0, ID_PIPE_ENUM, PhLocalizeString(L"&Named Pipes"), NULL), ULONG_MAX);
    PhInsertEMenuItem(systemMenu, reparsePointsMenu = PhPluginCreateEMenuItem(PluginInstance, 0, ID_REPARSE_POINTS, PhLocalizeString(L"NTFS Reparse Points"), NULL), ULONG_MAX);
    PhInsertEMenuItem(systemMenu, reparseObjIdMenu = PhPluginCreateEMenuItem(PluginInstance, 0, ID_REPARSE_OBJID, PhLocalizeString(L"NTFS Object Identifiers"), NULL), ULONG_MAX);
    PhInsertEMenuItem(systemMenu, reparseSsdlMenu = PhPluginCreateEMenuItem(PluginInstance, 0, ID_REPARSE_SDDL, PhLocalizeString(L"NTFS Security Descriptors"), NULL), ULONG_MAX);

    if (!PhGetOwnTokenAttributes().Elevated)
    {
        bootMenuItem->Flags |= PH_EMENU_DISABLED;
        reparsePointsMenu->Flags |= PH_EMENU_DISABLED;
        reparseObjIdMenu->Flags |= PH_EMENU_DISABLED;
        reparseSsdlMenu->Flags |= PH_EMENU_DISABLED;
    }

    if (EtWindowsVersion < WINDOWS_8 || !EtTpmIsReady())
    {
        tpmMenuItem->Flags |= PH_EMENU_DISABLED;
    }
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI MainWindowShowingCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    EtInitializeProcessNetworkRateColumns();

    EtInitializeDiskTab();
    EtInitializeFirewallTab();

    EtRegisterToolbarGraphs();

    EtFramesMonitorStart();
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI ProcessesUpdatedCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    ProcessesUpdatedCount = PtrToUlong(Parameter);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI ProcessPropertiesInitializingCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    if (Parameter)
    {
        EtProcessGpuPropertiesInitializing(Parameter);
        EtProcessNpuPropertiesInitializing(Parameter);
        EtProcessFramesPropertiesInitializing(Parameter);
        EtProcessEtwPropertiesInitializing(Parameter);
    }
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI ServicePropertiesInitializingCallback(
    _In_ PVOID Parameter,
    _In_ PVOID Context
    )
{
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI HandlePropertiesInitializingCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    //if (Parameter)
    //    EtHandlePropertiesInitializing(Parameter);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI HandlePropertiesWindowInitializedCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    //if (Parameter)
    //    EtHandlePropertiesWindowInitialized(Parameter);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI HandlePropertiesWindowUninitializingCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    //if (Parameter)
    //    EtHandlePropertiesWindowUninitializing(Parameter);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI ProcessMenuInitializingCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PLUGIN_MENU_INFORMATION menuInfo = Parameter;
    PPH_PROCESS_ITEM processItem;
    ULONG flags;
    PPH_EMENU_ITEM miscMenu;
    PPH_EMENU_ITEM menuItem;

    if (menuInfo->u.Process.NumberOfProcesses == 1)
        processItem = menuInfo->u.Process.Processes[0];
    else
        processItem = NULL;

    flags = 0;

    if (processItem)
    {
        if (PH_IS_FAKE_PROCESS_ID(processItem->ProcessId) ||
            processItem->ProcessId == SYSTEM_IDLE_PROCESS_ID)
        {
            flags = PH_EMENU_DISABLED;
        }
    }
    else
    {
        flags = PH_EMENU_DISABLED;
    }

    miscMenu = PhFindEMenuItem(menuInfo->Menu, 0, NULL, PHAPP_ID_PROCESS_MISCELLANEOUS);

    if (miscMenu)
    {
        PhInsertEMenuItem(miscMenu, PhPluginCreateEMenuItem(PluginInstance, flags, ID_PROCESS_UNLOADEDMODULES, PhLocalizeString(L"&Unloaded modules"), processItem), ULONG_MAX);
        PhInsertEMenuItem(miscMenu, PhPluginCreateEMenuItem(PluginInstance, flags, ID_PROCESS_WSWATCH, PhLocalizeString(L"&WS watch"), processItem), ULONG_MAX);
        menuItem = PhPluginCreateEMenuItem(PluginInstance, flags, ID_PROCESS_WAITCHAIN, PhLocalizeString(L"Wait Chain Tra&versal"), processItem);
        PhInsertEMenuItem(miscMenu, menuItem, ULONG_MAX);

        if (!processItem || !processItem->QueryHandle || processItem->ProcessId == NtCurrentProcessId())
            menuItem->Flags |= PH_EMENU_DISABLED;

        if (!PhGetOwnTokenAttributes().Elevated)
            menuItem->Flags |= PH_EMENU_DISABLED;
    }
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI ThreadMenuInitializingCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PLUGIN_MENU_INFORMATION menuInfo = Parameter;
    PPH_THREAD_ITEM threadItem;
    ULONG insertIndex;
    PPH_EMENU_ITEM menuItem;

    if (menuInfo->u.Thread.NumberOfThreads == 1)
        threadItem = menuInfo->u.Thread.Threads[0];
    else
        threadItem = NULL;

    if (menuItem = PhFindEMenuItem(menuInfo->Menu, 0, NULL, PHAPP_ID_THREAD_RESUME))
        insertIndex = PhIndexOfEMenuItem(menuInfo->Menu, menuItem) + 1;
    else
        insertIndex = ULONG_MAX;

    menuItem = PhPluginCreateEMenuItem(PluginInstance, 0, ID_THREAD_CANCELIO, PhLocalizeString(L"Ca&ncel I/O"), threadItem);
    PhInsertEMenuItem(menuInfo->Menu, menuItem, insertIndex);

    if (!threadItem)
        PhSetDisabledEMenuItem(menuItem);
    if (menuInfo->u.Thread.ProcessId == SYSTEM_IDLE_PROCESS_ID)
        PhSetDisabledEMenuItem(menuItem);

    if (menuItem = PhFindEMenuItem(menuInfo->Menu, 0, NULL, PHAPP_ID_ANALYZE_WAIT))
        insertIndex = PhIndexOfEMenuItem(menuInfo->Menu, menuItem) + 1;
    else
        insertIndex = ULONG_MAX;

    menuItem = PhPluginCreateEMenuItem(PluginInstance, 0, ID_THREAD_WAITCHAIN, PhLocalizeString(L"Wait Chain Tra&versal"), threadItem);
    PhInsertEMenuItem(menuInfo->Menu, menuItem, insertIndex);

    if (!threadItem)
        PhSetDisabledEMenuItem(menuItem);
    if (menuInfo->u.Thread.ProcessId == SYSTEM_IDLE_PROCESS_ID || menuInfo->u.Thread.ProcessId == NtCurrentProcessId())
        PhSetDisabledEMenuItem(menuItem);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI ModuleMenuInitializingCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PLUGIN_MENU_INFORMATION menuInfo = Parameter;
    PPH_PROCESS_ITEM processItem;
    BOOLEAN addMenuItem;
    PPH_MODULE_ITEM moduleItem;
    ULONG insertIndex;
    PPH_EMENU_ITEM menuItem;

    addMenuItem = FALSE;

    if (processItem = PhReferenceProcessItem(menuInfo->u.Module.ProcessId))
    {
        if (processItem->ServiceList && processItem->ServiceList->Count != 0)
            addMenuItem = TRUE;

        PhDereferenceObject(processItem);
    }

    if (!addMenuItem)
        return;

    if (menuInfo->u.Module.NumberOfModules == 1)
        moduleItem = menuInfo->u.Module.Modules[0];
    else
        moduleItem = NULL;

    if (menuItem = PhFindEMenuItem(menuInfo->Menu, 0, NULL, PHAPP_ID_MODULE_UNLOAD))
        insertIndex = PhIndexOfEMenuItem(menuInfo->Menu, menuItem) + 1;
    else
        insertIndex = ULONG_MAX;

    ModuleProcessId = menuInfo->u.Module.ProcessId;

    menuItem = PhPluginCreateEMenuItem(PluginInstance, 0, ID_MODULE_SERVICES, PhLocalizeString(L"Ser&vices"), moduleItem);
    PhInsertEMenuItem(menuInfo->Menu, PhCreateEMenuSeparator(), insertIndex);
    PhInsertEMenuItem(menuInfo->Menu, menuItem, insertIndex + 1);

    if (!moduleItem) menuItem->Flags |= PH_EMENU_DISABLED;
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI ProcessTreeNewInitializingCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PLUGIN_TREENEW_INFORMATION treeNewInfo = Parameter;

    ProcessTreeNewHandle = treeNewInfo->TreeNewHandle;
    EtProcessTreeNewInitializing(Parameter);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI NetworkTreeNewInitializingCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PLUGIN_TREENEW_INFORMATION treeNewInfo = Parameter;

    NetworkTreeNewHandle = treeNewInfo->TreeNewHandle;
    EtNetworkTreeNewInitializing(Parameter);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI SystemInformationInitializingCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    if (EtGpuEnabled)
        EtGpuSystemInformationInitializing(Parameter);
    if (EtNpuEnabled)
        EtNpuSystemInformationInitializing(Parameter);
    if (EtEtwEnabled && PhGetIntegerSetting(SETTING_NAME_ENABLE_SYSINFO_GRAPHS))
        EtEtwSystemInformationInitializing(Parameter);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI MiniInformationInitializingCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    if (EtGpuEnabled)
        EtGpuMiniInformationInitializing(Parameter);
    if (EtNpuEnabled)
        EtNpuMiniInformationInitializing(Parameter);
    if (EtEtwEnabled)
        EtEtwMiniInformationInitializing(Parameter);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI TrayIconsInitializingCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    EtLoadTrayIconGuids();
    EtRegisterNotifyIcons(Parameter);
}

// Provider lists contain live items only. Their final reference may be released
// on an unrelated thread, long after the provider has announced removal.
_Function_class_(PH_CALLBACK_FUNCTION)
static VOID NTAPI ProcessItemAddedCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PET_PROCESS_BLOCK block = EtGetProcessBlock(Parameter);

    InsertTailList(&EtProcessBlockListHead, &block->ListEntry);
}

_Function_class_(PH_CALLBACK_FUNCTION)
static VOID NTAPI ProcessItemRemovedCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PET_PROCESS_BLOCK block = EtGetProcessBlock(Parameter);

    RemoveEntryList(&block->ListEntry);
}

_Function_class_(PH_CALLBACK_FUNCTION)
static VOID NTAPI NetworkItemAddedCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PET_NETWORK_BLOCK block = EtGetNetworkBlock(Parameter);

    InsertTailList(&EtNetworkBlockListHead, &block->ListEntry);
}

_Function_class_(PH_CALLBACK_FUNCTION)
static VOID NTAPI NetworkItemRemovedCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PET_NETWORK_BLOCK block = EtGetNetworkBlock(Parameter);

    RemoveEntryList(&block->ListEntry);
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI ProcessItemsUpdatedCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PROVIDER_UPDATED_EVENT updateEvent = Parameter;
    PLIST_ENTRY listEntry;

    // Use the time actually spanned by the provider run for rate calculations, falling back to the
    // nominal interval. Reading the event also keeps us in sync with the View -> Update Interval
    // menu, which does not raise the settings-updated callback. (dmex)

    if (updateEvent)
    {
        if (updateEvent->ElapsedMilliseconds != 0)
            EtRateIntervalMs = updateEvent->ElapsedMilliseconds;
        else if (updateEvent->UpdateInterval != 0)
            EtRateIntervalMs = updateEvent->UpdateInterval;
    }

    // Note: no lock is needed because we only ever modify the list on this same thread.

    listEntry = EtProcessBlockListHead.Flink;

    while (listEntry != &EtProcessBlockListHead)
    {
        PET_PROCESS_BLOCK block;

        block = CONTAINING_RECORD(listEntry, ET_PROCESS_BLOCK, ListEntry);

        if (EtFramesEnabled)
            EtProcessFramesUpdateProcessBlock(block);

        // Invalidate all text.

        PhAcquireQueuedLockExclusive(&block->TextCacheLock);
        EtInvalidateProcessTextCache(block);
        PhReleaseQueuedLockExclusive(&block->TextCacheLock);

        listEntry = listEntry->Flink;
    }
}

static VOID EtpFormatProcessStatisticsValue(
    _In_ NMLVDISPINFO* Entry,
    _In_ ULONG64 Value,
    _In_ BOOLEAN Size
    )
{
    PH_FORMAT format[1];
    WCHAR buffer[PH_INT64_STR_LEN_1];

    if (Size)
        PhInitFormatSize(&format[0], Value);
    else
        PhInitFormatI64U(&format[0], Value);

    if (PhFormatToBuffer(format, RTL_NUMBER_OF(format), buffer, sizeof(buffer), NULL))
    {
        wcsncpy_s(Entry->item.pszText, Entry->item.cchTextMax, buffer, _TRUNCATE);
    }
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI ProcessStatsEventCallback(
    _In_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PLUGIN_PROCESS_STATS_EVENT event = Parameter;

    if (event->Version)
        return;

    switch (event->Type)
    {
    case 1:
        {
            HWND listViewHandle = event->Parameter;
            LONG groupId;

            if (!EtGetProcessBlock(event->ProcessItem))
                break;

            groupId = PhAddListViewGroup(
                listViewHandle, (LONG)ListView_GetGroupCount(listViewHandle), L"GPU");
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Dedicated memory"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUTOTALDEDICATED)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Shared memory"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUTOTALSHARED)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Commit memory"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUTOTALCOMMIT)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Total memory"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUTOTAL)));

            groupId = PhAddListViewGroup(
                listViewHandle, (LONG)ListView_GetGroupCount(listViewHandle), PhLocalizeString(L"Disk I/O"));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Reads"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKREADS)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Read bytes"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKREADBYTES)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Read bytes delta"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKREADBYTESDELTA)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Writes"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKWRITES)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Write bytes"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKWRITEBYTES)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Write bytes delta"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKWRITEBYTESDELTA)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Total"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKTOTAL)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Total bytes"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKTOTALBYTES)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Total bytes delta"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKTOTALBYTESDELTA)));

            groupId = PhAddListViewGroup(
                listViewHandle, (LONG)ListView_GetGroupCount(listViewHandle), PhLocalizeString(L"Network I/O"));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Receives"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKREADS)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Receive bytes"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKREADBYTES)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Receive bytes delta"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKREADBYTESDELTA)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Sends"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKWRITES)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Send bytes"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKWRITEBYTES)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Send bytes delta"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKWRITEBYTESDELTA)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Total"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKTOTAL)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Total bytes"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKTOTALBYTES)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Total bytes delta"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKTOTALBYTESDELTA)));

            groupId = PhAddListViewGroup(
                listViewHandle, (LONG)ListView_GetGroupCount(listViewHandle), L"NPU");
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Dedicated memory"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NPUTOTALDEDICATED)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Shared memory"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NPUTOTALSHARED)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Commit memory"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NPUTOTALCOMMIT)));
            PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Total memory"),
                UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NPUTOTAL)));

            if (EtGpuAdapterStatsEnabled)
            {
                groupId = PhAddListViewGroup(
                    listViewHandle, (LONG)ListView_GetGroupCount(listViewHandle), PhLocalizeString(L"GPU adapter"));
                PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Virtual memory"),
                    UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUVIRTUALMEMORY)));
                PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Evicted bytes"),
                    UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUEVICTED)));
                PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"DMA buffer size"),
                    UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUDMASIZE)));
                PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"DMA allocation list"),
                    UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUDMAALLOCLIST)));
                PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"DMA patch list"),
                    UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUDMAPATCHLIST)));
                PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Contention events"),
                    UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUINTERFERENCE)));
                PhAddListViewGroupItem(listViewHandle, groupId, MAXINT, PhLocalizeString(L"Display outputs"),
                    UlongToPtr(ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUVIDPNSOURCES)));
            }
        }
        break;
    case 2:
        {
            NMLVDISPINFO* dispInfo = event->Parameter;
            PET_PROCESS_BLOCK block;
            PET_STATISTICS_RANGE range = NULL;
            BOOLEAN size = TRUE;
            ULONG64 value;

            if (!(dispInfo->item.mask & LVIF_TEXT) ||
                dispInfo->item.iSubItem < 1 || dispInfo->item.iSubItem > 4)
            {
                break;
            }

            if (!(block = EtGetProcessBlock(event->ProcessItem)))
                break;

            switch (PtrToUlong((PVOID)dispInfo->item.lParam))
            {
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUTOTALDEDICATED):
                value = block->GpuDedicatedUsage;
                range = &block->GpuDedicatedUsageRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUTOTALSHARED):
                value = block->GpuSharedUsage;
                range = &block->GpuSharedUsageRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUTOTALCOMMIT):
                value = block->GpuCommitUsage;
                range = &block->GpuCommitUsageRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUTOTAL):
                value = block->GpuDedicatedUsage + block->GpuSharedUsage + block->GpuCommitUsage;
                range = &block->GpuTotalUsageRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKREADS):
                value = block->DiskReadCount;
                range = &block->DiskReadCountRange;
                size = FALSE;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKREADBYTES):
                value = block->DiskReadRawDelta.Value;
                range = &block->DiskReadRawRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKREADBYTESDELTA):
                value = block->DiskReadRawDelta.Delta;
                range = &block->DiskReadRawDeltaRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKWRITES):
                value = block->DiskWriteCount;
                range = &block->DiskWriteCountRange;
                size = FALSE;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKWRITEBYTES):
                value = block->DiskWriteRawDelta.Value;
                range = &block->DiskWriteRawRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKWRITEBYTESDELTA):
                value = block->DiskWriteRawDelta.Delta;
                range = &block->DiskWriteRawDeltaRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKTOTAL):
                value = block->DiskReadCount + block->DiskWriteCount;
                range = &block->DiskTotalCountRange;
                size = FALSE;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKTOTALBYTES):
                value = block->DiskReadRawDelta.Value + block->DiskWriteRawDelta.Value;
                range = &block->DiskTotalRawRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_DISKTOTALBYTESDELTA):
                value = block->DiskReadRawDelta.Delta + block->DiskWriteRawDelta.Delta;
                range = &block->DiskTotalRawDeltaRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKREADS):
                value = block->NetworkReceiveCount;
                range = &block->NetworkReceiveCountRange;
                size = FALSE;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKREADBYTES):
                value = block->NetworkReceiveRawDelta.Value;
                range = &block->NetworkReceiveRawRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKREADBYTESDELTA):
                value = block->NetworkReceiveRawDelta.Delta;
                range = &block->NetworkReceiveRawDeltaRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKWRITES):
                value = block->NetworkSendCount;
                range = &block->NetworkSendCountRange;
                size = FALSE;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKWRITEBYTES):
                value = block->NetworkSendRawDelta.Value;
                range = &block->NetworkSendRawRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKWRITEBYTESDELTA):
                value = block->NetworkSendRawDelta.Delta;
                range = &block->NetworkSendRawDeltaRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKTOTAL):
                value = block->NetworkReceiveCount + block->NetworkSendCount;
                range = &block->NetworkTotalCountRange;
                size = FALSE;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKTOTALBYTES):
                value = block->NetworkReceiveRawDelta.Value + block->NetworkSendRawDelta.Value;
                range = &block->NetworkTotalRawRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NETWORKTOTALBYTESDELTA):
                value = block->NetworkReceiveRawDelta.Delta + block->NetworkSendRawDelta.Delta;
                range = &block->NetworkTotalRawDeltaRange;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NPUTOTALDEDICATED):
                value = block->NpuDedicatedUsage;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NPUTOTALSHARED):
                value = block->NpuSharedUsage;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NPUTOTALCOMMIT):
                value = block->NpuCommitUsage;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_NPUTOTAL):
                value = block->NpuDedicatedUsage + block->NpuSharedUsage + block->NpuCommitUsage;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUVIRTUALMEMORY):
                value = block->GpuVirtualMemoryUsage;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUEVICTED):
                value = block->GpuTotalBytesEvicted;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUDMASIZE):
                value = block->GpuDmaBufferSize;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUDMAALLOCLIST):
                value = block->GpuDmaAllocationListBytes;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUDMAPATCHLIST):
                value = block->GpuDmaPatchLocationListBytes;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUINTERFERENCE):
                value = block->GpuInterferenceTotal;
                size = FALSE;
                break;
            case ET_PROCESS_STATISTICS_PARAM(ET_PROCESS_STATISTICS_INDEX_GPUVIDPNSOURCES):
                value = block->GpuVidPnSourceCount;
                size = FALSE;
                break;
            default:
                return;
            }

            if (dispInfo->item.iSubItem != 1)
            {
                if (!range)
                    return;

                switch (dispInfo->item.iSubItem)
                {
                case 2:
                    value = range->Minimum;
                    break;
                case 3:
                    value = range->Maximum;
                    break;
                case 4:
                    {
                        ULONG64 minimum = range->Minimum;
                        ULONG64 maximum = range->Maximum;

                        value = maximum >= minimum ? maximum - minimum : 0;
                    }
                    break;
                }
            }

            EtpFormatProcessStatisticsValue(dispInfo, value, size);
        }
        break;
    }
}

VOID EtLoadSettings(
    VOID
    )
{
    EtMaxPrecisionUnit = (USHORT)PhGetIntegerSetting(SETTING_MAX_PRECISION_UNIT);
    EtGraphShowText = !!PhGetIntegerSetting(SETTING_GRAPH_SHOW_TEXT);
    EtEnableScaleGraph = !!PhGetIntegerSetting(SETTING_ENABLE_GRAPH_MAX_SCALE);
    EtEnableScaleText = !!PhGetIntegerSetting(SETTING_ENABLE_GRAPH_MAX_TEXT);
    EtPropagateCpuUsage = !!PhGetIntegerSetting(SETTING_PROPAGATE_CPU_USAGE);
    EtEnableAvxSupport = !!PhGetIntegerSetting(SETTING_ENABLE_AVX_SUPPORT);
    EtTrayIconTransparencyEnabled = !!PhGetIntegerSetting(SETTING_ICON_TRANSPARENCY_ENABLED);

    switch (PhGetIntegerSetting(SETTING_NAME_TEMPERATURE_UNIT))
    {
    case 1: // Celsius
        EtGpuFahrenheitEnabled = FALSE;
        break;
    case 2: // Fahrenheit
        EtGpuFahrenheitEnabled = TRUE;
        break;
    default: // Auto (LOCALE_IMEASURE: 0 = metric, 1 = US)
        EtGpuFahrenheitEnabled = PhGetUserLocaleInfoBool(LOCALE_IMEASURE);
        break;
    }

    EtNpuFahrenheitEnabled = EtGpuFahrenheitEnabled;
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI SettingsUpdatedCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    EtLoadSettings();
}

PET_PROCESS_BLOCK EtGetProcessBlock(
    _In_ PPH_PROCESS_ITEM ProcessItem
    )
{
    return PhPluginGetObjectExtension(PluginInstance, ProcessItem, EmProcessItemType);
}

PET_NETWORK_BLOCK EtGetNetworkBlock(
    _In_ PPH_NETWORK_ITEM NetworkItem
    )
{
    return PhPluginGetObjectExtension(PluginInstance, NetworkItem, EmNetworkItemType);
}

VOID EtInitializeProcessBlock(
    _Out_ PET_PROCESS_BLOCK Block,
    _In_ PPH_PROCESS_ITEM ProcessItem
    )
{
    memset(Block, 0, sizeof(ET_PROCESS_BLOCK));
    Block->ProcessItem = ProcessItem;
    PhInitializeQueuedLock(&Block->TextCacheLock);
}

static VOID EtFreeProcessHistory(
    _In_opt_ PVOID Data
    )
{
    if (Data && Data != EtZeroHistory.ZeroULONG64 && Data != EtZeroHistory.ZeroULONG && Data != EtZeroHistory.ZeroFLOAT)
        PhFree(Data);
}

VOID EtDeleteProcessBlock(
    _In_ PET_PROCESS_BLOCK Block
    )
{
    EtFreeProcessHistory(Block->DiskReadHistory.Data);
    EtFreeProcessHistory(Block->DiskWriteHistory.Data);
    EtFreeProcessHistory(Block->NetworkSendHistory.Data);
    EtFreeProcessHistory(Block->NetworkReceiveHistory.Data);

    EtFreeProcessHistory(Block->GpuCommittedHistory.Data);
    EtFreeProcessHistory(Block->GpuMemorySharedHistory.Data);
    EtFreeProcessHistory(Block->GpuMemoryHistory.Data);
    EtFreeProcessHistory(Block->GpuHistory.Data);
    PhFree(Block->GpuNodesRunningTimeDelta);
    PhFree(Block->GpuNodesUtilization);

    for (ULONG i = 0; i < Block->GpuTextColumnCount; i++)
        PhFree(Block->GpuNodesTextCache[i].Buffer);
    PhFree(Block->GpuNodesTextCache);

    EtFreeProcessHistory(Block->NpuCommittedHistory.Data);
    EtFreeProcessHistory(Block->NpuMemorySharedHistory.Data);
    EtFreeProcessHistory(Block->NpuMemoryHistory.Data);
    EtFreeProcessHistory(Block->NpuHistory.Data);

    EtFreeProcessHistory(Block->FramesPerSecondHistory.Data);
    EtFreeProcessHistory(Block->FramesLatencyHistory.Data);
    EtFreeProcessHistory(Block->FramesDisplayLatencyHistory.Data);
    EtFreeProcessHistory(Block->FramesMsBetweenPresentsHistory.Data);
    EtFreeProcessHistory(Block->FramesMsInPresentApiHistory.Data);
    EtFreeProcessHistory(Block->FramesMsUntilRenderCompleteHistory.Data);
    EtFreeProcessHistory(Block->FramesMsUntilDisplayedHistory.Data);

    for (ULONG i = 0; i < RTL_NUMBER_OF(Block->TextCache); i++)
    {
        if (Block->TextCache[i])
            PhFree(Block->TextCache[i]);
    }
}

VOID EtInitializeNetworkBlock(
    _Out_ PET_NETWORK_BLOCK Block,
    _In_ PPH_NETWORK_ITEM NetworkItem
    )
{
    memset(Block, 0, sizeof(ET_NETWORK_BLOCK));
    Block->NetworkItem = NetworkItem;
    PhInitializeQueuedLock(&Block->TextCacheLock);
}

VOID EtDeleteNetworkBlock(
    _In_ PET_NETWORK_BLOCK Block
    )
{
    for (ULONG i = 0; i < RTL_NUMBER_OF(Block->TextCache); i++)
    {
        if (Block->TextCache[i])
            PhFree(Block->TextCache[i]);
    }
}

VOID NTAPI ProcessItemCreateCallback(
    _In_ PVOID Object,
    _In_ PH_EM_OBJECT_TYPE ObjectType,
    _In_ PVOID Extension
    )
{
    EtInitializeProcessBlock(Extension, Object);
}

VOID NTAPI ProcessItemDeleteCallback(
    _In_ PVOID Object,
    _In_ PH_EM_OBJECT_TYPE ObjectType,
    _In_ PVOID Extension
    )
{
    EtDeleteProcessBlock(Extension);
}

VOID NTAPI ProcessNodeCreateCallback(
    _In_ PVOID Object,
    _In_ PH_EM_OBJECT_TYPE ObjectType,
    _In_ PVOID Extension
    )
{
    PPH_PROCESS_NODE processNode = Object;
    PET_PROCESS_BLOCK block;

    if (block = EtGetProcessBlock(processNode->ProcessItem))
    {
        block->ProcessNode = processNode;
        InsertTailList(&EtProcessNodeListHead, &block->NodeListEntry);
    }
}

VOID NTAPI ProcessNodeDeleteCallback(
    _In_ PVOID Object,
    _In_ PH_EM_OBJECT_TYPE ObjectType,
    _In_ PVOID Extension
    )
{
    PPH_PROCESS_NODE processNode = Object;
    PET_PROCESS_BLOCK block;

    if (block = EtGetProcessBlock(processNode->ProcessItem))
    {
        RemoveEntryList(&block->NodeListEntry);
        block->ProcessNode = NULL;
    }
}

VOID NTAPI NetworkItemCreateCallback(
    _In_ PVOID Object,
    _In_ PH_EM_OBJECT_TYPE ObjectType,
    _In_ PVOID Extension
    )
{
    EtInitializeNetworkBlock(Extension, Object);
}

VOID NTAPI NetworkItemDeleteCallback(
    _In_ PVOID Object,
    _In_ PH_EM_OBJECT_TYPE ObjectType,
    _In_ PVOID Extension
    )
{
    EtDeleteNetworkBlock(Extension);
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
                { StringSettingType, SETTING_NAME_DISK_TREE_LIST_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_DISK_TREE_LIST_SORT, L"4,2" }, // 4, DescendingSortOrder
                { IntegerSettingType, SETTING_NAME_ENABLE_GPUPERFCOUNTERS, L"1" },
                { IntegerSettingType, SETTING_NAME_ENABLE_GPU_ADAPTER_STATS, L"0" },
                { IntegerSettingType, SETTING_NAME_ENABLE_NPUPERFCOUNTERS, L"1" },
                { IntegerSettingType, SETTING_NAME_ENABLE_DISKPERFCOUNTERS, L"1" },
                { IntegerSettingType, SETTING_NAME_ENABLE_ETW_MONITOR, L"1" },
                { IntegerSettingType, SETTING_NAME_PROCESS_NETWORK_RATE_COLUMNS_INITIALIZED, L"0" },
                { IntegerSettingType, SETTING_NAME_ENABLE_GPU_MONITOR, L"1" },
                { IntegerSettingType, SETTING_NAME_ENABLE_NPU_MONITOR, L"1" },
                { IntegerSettingType, SETTING_NAME_ENABLE_FPS_MONITOR, L"0" },
                { IntegerSettingType, SETTING_NAME_ENABLE_SYSINFO_GRAPHS, L"1" },
                { IntegerPairSettingType, SETTING_NAME_UNLOADED_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_UNLOADED_WINDOW_SIZE, L"@96|670,470" },
                { StringSettingType, SETTING_NAME_UNLOADED_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_MODULE_SERVICES_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_MODULE_SERVICES_WINDOW_SIZE, L"@96|850,490" },
                { StringSettingType, SETTING_NAME_MODULE_SERVICES_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_GPU_DETAILS_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_GPU_DETAILS_WINDOW_SIZE, L"@96|850,490" },
                { IntegerPairSettingType, SETTING_NAME_GPU_NODES_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_GPU_NODES_WINDOW_SIZE, L"@96|850,490" },
                { IntegerPairSettingType, SETTING_NAME_NPU_NODES_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_NPU_NODES_WINDOW_SIZE, L"@96|850,490" },
                { IntegerPairSettingType, SETTING_NAME_WSWATCH_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_WSWATCH_WINDOW_SIZE, L"@96|325,266" },
                { StringSettingType, SETTING_NAME_WSWATCH_COLUMNS, L"" },
                { StringSettingType, SETTING_NAME_TRAYICON_GUIDS, L"" },
                { IntegerSettingType, SETTING_NAME_TEMPERATURE_UNIT, L"0" }, // 0 = Auto, 1 = Celsius, 2 = Fahrenheit
                { StringSettingType, SETTING_NAME_FW_TREE_LIST_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_FW_TREE_LIST_SORT, L"12,2" },
                { IntegerSettingType, SETTING_NAME_FW_IGNORE_PORTSCAN, L"0" },
                { IntegerSettingType, SETTING_NAME_FW_IGNORE_LOOPBACK, L"1" },
                { IntegerSettingType, SETTING_NAME_FW_IGNORE_ALLOW, L"1" },
                { StringSettingType, SETTING_NAME_FW_SESSION_GUID, L"" },
                { IntegerSettingType, SETTING_NAME_SHOWSYSINFOGRAPH, L"1" },
                { StringSettingType, SETTING_NAME_WCT_TREE_LIST_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_WCT_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_WCT_WINDOW_SIZE, L"@96|690,540" },
                { IntegerPairSettingType, SETTING_NAME_REPARSE_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_REPARSE_WINDOW_SIZE, L"@96|510,380" },
                { StringSettingType, SETTING_NAME_REPARSE_LISTVIEW_COLUMNS, L"" },
                { StringSettingType, SETTING_NAME_REPARSE_OBJECTID_LISTVIEW_COLUMNS, L"" },
                { StringSettingType, SETTING_NAME_REPARSE_SD_LISTVIEW_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_PIPE_ENUM_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_PIPE_ENUM_WINDOW_SIZE, L"@96|510,380" },
                { StringSettingType, SETTING_NAME_PIPE_ENUM_LISTVIEW_COLUMNS, L"" },
                { StringSettingType, SETTING_NAME_PIPE_ENUM_LISTVIEW_COLUMNS_WITH_KSI, L"" },
                { IntegerSettingType, SETTING_NAME_PIPE_ENUM_WATCH_CHANGES, L"0" },
                { IntegerPairSettingType, SETTING_NAME_OBJTYPES_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_OBJTYPES_WINDOW_SIZE, L"@96|600,420" },
                { StringSettingType, SETTING_NAME_OBJTYPES_LISTVIEW_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_FIRMWARE_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_FIRMWARE_WINDOW_SIZE, L"@96|490,340" },
                { StringSettingType, SETTING_NAME_FIRMWARE_LISTVIEW_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_OBJMGR_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_OBJMGR_WINDOW_SIZE, L"@96|1237,627" },
                { StringSettingType, SETTING_NAME_OBJMGR_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_OBJMGR_LIST_SORT, L"0,0" },
                { IntegerPairSettingType, SETTING_NAME_OBJMGR_PROPERTIES_WINDOW_POSITION, L"0,0" },
                { StringSettingType, SETTING_NAME_OBJMGR_LAST_PATH, L"\\" },
                { StringSettingType, SETTING_NAME_OBJMGR_HISTORY,
                    L"\\" ET_OBJMGR_HISTORY_SEPARATOR
                    L"\\BaseNamedObjects" ET_OBJMGR_HISTORY_SEPARATOR
                    L"\\Device" ET_OBJMGR_HISTORY_SEPARATOR
                    L"\\KernelObjects" ET_OBJMGR_HISTORY_SEPARATOR
                    L"\\ObjectTypes" },
                { StringSettingType, SETTING_NAME_ETW_DETAILS_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_ETW_PROPERTIES_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_ETW_PROPERTIES_SIZE, L"@96|1000,600" },
                { IntegerPairSettingType, SETTING_NAME_ETW_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_ETW_WINDOW_SIZE, L"@96|1100,720" },
                { StringSettingType, SETTING_NAME_ETW_SESSION_COLUMNS, L"" },
                { StringSettingType, SETTING_NAME_ETW_PROVIDER_COLUMNS, L"" },
                { StringSettingType, SETTING_NAME_ETW_SESSION_SORT, L"0,1" },
                { StringSettingType, SETTING_NAME_ETW_PROVIDER_SORT, L"0,1" },
                { IntegerPairSettingType, SETTING_NAME_POOL_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_POOL_WINDOW_SIZE, L"@96|510,380" },
                { StringSettingType, SETTING_NAME_POOL_TREE_LIST_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_POOL_TREE_LIST_SORT, L"0,0" },
                { IntegerPairSettingType, SETTING_NAME_BIGPOOL_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_BIGPOOL_WINDOW_SIZE, L"@96|510,380" },
                { IntegerPairSettingType, SETTING_NAME_TPM_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_TPM_WINDOW_SIZE, L"@96|490,340" },
                { StringSettingType, SETTING_NAME_TPM_LISTVIEW_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_WBCL_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_WBCL_WINDOW_SIZE, L"@96|600,320" },
                { StringSettingType, SETTING_NAME_WBCL_LISTVIEW_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_FIRMWARE_CERT_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_FIRMWARE_CERT_WINDOW_SIZE, L"@96|700,360" },
                { StringSettingType, SETTING_NAME_FIRMWARE_CERT_LISTVIEW_COLUMNS, L"" },
                { StringSettingType, SETTING_NAME_FIRMWARE_CERT_LISTVIEW_GROUPS, L"" },
                { IntegerPairSettingType, SETTING_NAME_ATTESTATION_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_ATTESTATION_WINDOW_SIZE, L"@96|600,320" },
                { StringSettingType, SETTING_NAME_ATTESTATION_LISTVIEW_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_SMBIOS_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_SMBIOS_WINDOW_SIZE, L"@96|490,340" },
                { StringSettingType, SETTING_NAME_SMBIOS_INFO_COLUMNS, L"" },
                { IntegerSettingType, SETTING_NAME_SMBIOS_SHOW_UNDEFINED_TYPES, L"0" },
                { IntegerPairSettingType, SETTING_NAME_ACPI_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_ACPI_WINDOW_SIZE, L"@96|490,340" },
                { StringSettingType, SETTING_NAME_ACPI_INFO_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_POWER_GRID_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_POWER_GRID_WINDOW_SIZE, L"@96|600,400" },
                { StringSettingType, SETTING_NAME_POWER_GRID_LISTVIEW_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_CACHE_LATENCY_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_CACHE_LATENCY_WINDOW_SIZE, L"@96|760,380" },
                { StringSettingType, SETTING_NAME_CACHE_LATENCY_LISTVIEW_COLUMNS, L"" },
                { IntegerSettingType, SETTING_NAME_CACHE_LATENCY_WINDOW_TAB, L"0" },
                { IntegerSettingType, SETTING_NAME_CACHE_LATENCY_GRAPH_COLUMNS, L"2" },
                { IntegerPairSettingType, SETTING_NAME_EXPLORER_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_EXPLORER_WINDOW_SIZE, L"@96|600,400" },
                { IntegerPairSettingType, SETTING_NAME_STARTUP_TASKS_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_STARTUP_TASKS_WINDOW_SIZE, L"@96|760,380" },
                { StringSettingType, SETTING_NAME_STARTUP_TASKS_LISTVIEW_COLUMNS, L"" },
                { IntegerPairSettingType, SETTING_NAME_ENVIRONMENT_VARIABLES_WINDOW_POSITION, L"0,0" },
                { ScalableIntegerPairSettingType, SETTING_NAME_ENVIRONMENT_VARIABLES_WINDOW_SIZE, L"@96|760,380" },
                { StringSettingType, SETTING_NAME_ENVIRONMENT_VARIABLES_LIST_VIEW_COLUMNS, L"" },
            };

            WPP_INIT_TRACING(PLUGIN_NAME);

            PluginInstance = PhRegisterPlugin(PLUGIN_NAME, Instance, &info);

            if (!PluginInstance)
                return FALSE;

            info->DisplayName = PhLocalizeString(L"Extended Tools");
            info->Description = PhLocalizeString(L"Extended functionality for Windows 7 and above, including ETW, GPU, Disk and Firewall monitoring tabs.");
            info->Interface = &PluginInterface;

            PhRegisterCallback(
                PhGetPluginCallback(PluginInstance, PluginCallbackLoad),
                LoadCallback,
                NULL,
                &PluginLoadCallbackRegistration
                );
            PhRegisterCallback(
                PhGetPluginCallback(PluginInstance, PluginCallbackUnload),
                UnloadCallback,
                NULL,
                &PluginUnloadCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackOptionsWindowInitializing),
                ShowOptionsCallback,
                NULL,
                &PluginShowOptionsCallbackRegistration
                );
            PhRegisterCallback(
                PhGetPluginCallback(PluginInstance, PluginCallbackMenuItem),
                MenuItemCallback,
                NULL,
                &PluginMenuItemCallbackRegistration
                );
            PhRegisterCallback(
                PhGetPluginCallback(PluginInstance, PluginCallbackTreeNewMessage),
                TreeNewMessageCallback,
                NULL,
                &PluginTreeNewMessageCallbackRegistration
                );
            PhRegisterCallback(
                PhGetPluginCallback(PluginInstance, PluginCallbackApplicationGroupValue),
                EtApplicationGroupValueCallback,
                NULL,
                &ApplicationGroupValueCallbackRegistration
                );
            PhRegisterCallback(
                PhGetPluginCallback(PluginInstance, PluginCallbackPhSvcRequest),
                PhSvcRequestCallback,
                NULL,
                &PluginPhSvcRequestCallbackRegistration
                );

            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackMainMenuInitializing),
                MainMenuInitializingCallback,
                NULL,
                &MainMenuInitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackMainWindowShowing),
                MainWindowShowingCallback,
                NULL,
                &MainWindowShowingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackProcessesUpdated),
                ProcessesUpdatedCallback,
                NULL,
                &ProcessesUpdatedCallbackRegistration
                );

            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackProcessPropertiesInitializing),
                ProcessPropertiesInitializingCallback,
                NULL,
                &ProcessPropertiesInitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackServicePropertiesInitializing),
                ServicePropertiesInitializingCallback,
                NULL,
                &ServicesPropertiesInitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackHandlePropertiesInitializing),
                HandlePropertiesInitializingCallback,
                NULL,
                &HandlePropertiesInitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackHandlePropertiesWindowInitialized),
                HandlePropertiesWindowInitializedCallback,
                NULL,
                &HandlePropertiesWindowInitializedCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackHandlePropertiesWindowUninitializing),
                HandlePropertiesWindowUninitializingCallback,
                NULL,
                &HandlePropertiesWindowUninitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackProcessMenuInitializing),
                ProcessMenuInitializingCallback,
                NULL,
                &ProcessMenuInitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackThreadMenuInitializing),
                ThreadMenuInitializingCallback,
                NULL,
                &ThreadMenuInitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackModuleMenuInitializing),
                ModuleMenuInitializingCallback,
                NULL,
                &ModuleMenuInitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackProcessTreeNewInitializing),
                ProcessTreeNewInitializingCallback,
                NULL,
                &ProcessTreeNewInitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackNetworkTreeNewInitializing),
                NetworkTreeNewInitializingCallback,
                NULL,
                &NetworkTreeNewInitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackSystemInformationInitializing),
                SystemInformationInitializingCallback,
                NULL,
                &SystemInformationInitializingCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackMiniInformationInitializing),
                MiniInformationInitializingCallback,
                NULL,
                &MiniInformationInitializingCallbackRegistration
                );

            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackTrayIconsInitializing),
                TrayIconsInitializingCallback,
                NULL,
                &TrayIconsInitializingCallbackRegistration
                );

            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackProcessProviderAddedEvent),
                ProcessItemAddedCallback,
                NULL,
                &ProcessItemAddedCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackProcessProviderRemovedEvent),
                ProcessItemRemovedCallback,
                NULL,
                &ProcessItemRemovedCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackNetworkProviderAddedEvent),
                NetworkItemAddedCallback,
                NULL,
                &NetworkItemAddedCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackNetworkProviderRemovedEvent),
                NetworkItemRemovedCallback,
                NULL,
                &NetworkItemRemovedCallbackRegistration
                );
            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent),
                ProcessItemsUpdatedCallback,
                NULL,
                &ProcessItemsUpdatedCallbackRegistration
                );

            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackProcessStatsNotifyEvent),
                ProcessStatsEventCallback,
                NULL,
                &ProcessStatsEventCallbackRegistration
                );

            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackSettingsUpdated),
                SettingsUpdatedCallback,
                NULL,
                &SettingsUpdatedCallbackRegistration
                );

            PhPluginSetObjectExtension(
                PluginInstance,
                EmProcessItemType,
                sizeof(ET_PROCESS_BLOCK),
                ProcessItemCreateCallback,
                ProcessItemDeleteCallback
                );
            PhPluginSetObjectExtension(
                PluginInstance,
                EmProcessNodeType,
                0,
                ProcessNodeCreateCallback,
                ProcessNodeDeleteCallback
                );
            PhPluginSetObjectExtension(
                PluginInstance,
                EmNetworkItemType,
                sizeof(ET_NETWORK_BLOCK),
                NetworkItemCreateCallback,
                NetworkItemDeleteCallback
                );

            PhAddSettings(settings, RTL_NUMBER_OF(settings));
        }
        break;
    }

    return TRUE;
}
