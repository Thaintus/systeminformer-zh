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

#include <phapp.h>
#include <sysinfo.h>
#include <graphstyles.h>
#include <phsettings.h>

#include <shellapi.h>

#include <mainwnd.h>
#include <phplug.h>
#include <procprv.h>
#include <settings.h>
#include <appresolver.h>

#include <mainwndp.h>
#include <notifico.h>
#include <notificop.h>
#include <notiftoast.h>
#include <ntstrsafe.h>

BOOLEAN PhNfMiniInfoEnabled = FALSE;
static volatile BOOLEAN PhNfMiniInfoPinned = FALSE;
BOOLEAN PhNfTransparencyEnabled = FALSE;
BOOLEAN PhNfPersistTrayIconPositionEnabled = FALSE;
PPH_LIST PhTrayIconItemList = NULL;

PH_NF_POINTERS PhNfpPointers;
PH_CALLBACK_REGISTRATION PhNfpProcessesUpdatedRegistration;
static PH_ICON_BITMAP PhNfpDefaultBitmapContext = { 0 };
static LONG PhpTrayIconDpi = USER_DEFAULT_SCREEN_DPI;
static HFONT PhNfTrayIconFont = NULL;
GUID PhNfpTrayIconItemGuids[PH_TRAY_ICON_GUID_MAXIMUM];

static POINT IconClickLocation;
static PH_NF_MSG_SHOWMINIINFOSECTION_DATA IconClickShowMiniInfoSectionData;
static BOOLEAN IconClickUpDueToDown = FALSE;
static BOOLEAN IconDisableHover = FALSE;
static PH_QUEUED_LOCK PhpTrayIconLock = PH_QUEUED_LOCK_INIT;
static HANDLE PhpTrayIconEventHandle = NULL;
static volatile LONG PhpTrayIconUpdatePending = FALSE;
static volatile LONG PhpTrayIconTipsPending = FALSE;
static volatile LONG PhpTrayIconShellPending = FALSE;
static volatile BOOLEAN PhpTrayIconsNeedSamples = FALSE;
static volatile BOOLEAN PhpTrayIconsReady = FALSE;
static volatile BOOLEAN PhpTrayIconsEnabled = FALSE;
static SLIST_HEADER PhpTrayIconWorkQueueListHead;

static VOID PhNfTrayIconFlushWorkQueueData(_In_ BOOLEAN Show);
static ULONG PopupIconIndex = ULONG_MAX; // Win11 workaround (dmex)
static PPH_NF_ICON PopupRegisteredIcon = NULL; // Win11 workaround (dmex)

VOID PhNfLoadStage1(
    VOID
    )
{
    PhTrayIconItemList = PhCreateList(20);

    PhNfpPointers.BeginBitmap = PhNfpBeginBitmap;
    PhInitializeSListHead(&PhpTrayIconWorkQueueListHead);
}

VOID PhNfLoadSettings(
    VOID
    )
{
    PPH_STRING settingsString;
    PH_STRINGREF remaining;

    settingsString = PhGetStringSetting(SETTING_ICON_SETTINGS);

    if (PhIsNullOrEmptyString(settingsString))
        return;

    remaining = PhGetStringRef(settingsString);

    while (remaining.Length != 0)
    {
        PH_STRINGREF idPart;
        PH_STRINGREF flagsPart;
        PH_STRINGREF pluginNamePart;
        ULONG64 idInteger;
        ULONG64 flagsInteger;

        PhSplitStringRefAtChar(&remaining, L'|', &idPart, &remaining);
        PhSplitStringRefAtChar(&remaining, L'|', &flagsPart, &remaining);
        PhSplitStringRefAtChar(&remaining, L'|', &pluginNamePart, &remaining);

        if (!PhStringToUInt64(&idPart, 10, &idInteger))
            break;
        if (!PhStringToUInt64(&flagsPart, 10, &flagsInteger))
            break;

        if (flagsInteger)
        {
            PPH_NF_ICON icon;

            if (pluginNamePart.Length)
            {
                if (icon = PhNfFindIcon(&pluginNamePart, (ULONG)idInteger))
                {
                    RtlInterlockedSetBits(&icon->Flags, PH_NF_ICON_ENABLED);
                }
            }
            else
            {
                if (icon = PhNfGetIconById((ULONG)idInteger))
                {
                    RtlInterlockedSetBits(&icon->Flags, PH_NF_ICON_ENABLED);
                }
            }
        }
    }

    PhDereferenceObject(settingsString);
}

VOID PhNfSaveSettings(
    VOID
    )
{
    PPH_STRING settingsString;
    PH_STRING_BUILDER iconListBuilder;

    PhInitializeStringBuilder(&iconListBuilder, 200);

    for (ULONG i = 0; i < PhTrayIconItemList->Count; i++)
    {
        PPH_NF_ICON icon = PhTrayIconItemList->Items[i];

        if (BooleanFlagOn(icon->Flags, PH_NF_ICON_ENABLED))
        {
            PH_FORMAT format[6];
            SIZE_T returnLength;
            WCHAR buffer[PH_INT64_STR_LEN_1];

            // %lu|%lu|%s|
            PhInitFormatU(&format[0], icon->SubId);
            PhInitFormatC(&format[1], L'|');
            PhInitFormatU(&format[2], TRUE);
            PhInitFormatC(&format[3], L'|');
            if (icon->Plugin)
                PhInitFormatSR(&format[4], icon->Plugin->Name);
            else
                PhInitFormatS(&format[4], L"");
            PhInitFormatC(&format[5], L'|');

            if (PhFormatToBuffer(format, RTL_NUMBER_OF(format), buffer, sizeof(buffer), &returnLength))
            {
                PhAppendStringBuilderEx(&iconListBuilder, buffer, returnLength - sizeof(UNICODE_NULL));
            }
            else
            {
                PhAppendFormatStringBuilder(
                    &iconListBuilder,
                    L"%lu|%lu|%s|",
                    icon->SubId,
                    TRUE,
                    icon->Plugin ? PhGetStringRefZ(&icon->Plugin->Name) : L""
                    );
            }
        }
    }

    if (iconListBuilder.String->Length != 0)
        PhRemoveEndStringBuilder(&iconListBuilder, 1);

    settingsString = PhFinalStringBuilderString(&iconListBuilder);
    PhSetStringSetting2(SETTING_ICON_SETTINGS, &settingsString->sr);
    PhDereferenceObject(settingsString);
}

VOID PhNfLoadGuids(
    VOID
    )
{
    PPH_STRING settingsString;
    PH_STRINGREF remaining;
    ULONG i;

    settingsString = PhGetStringSetting(SETTING_ICON_TRAY_GUIDS);

    if (PhIsNullOrEmptyString(settingsString))
    {
        PH_STRING_BUILDER iconListBuilder;
        PPH_STRING iconGuid;

        PhInitializeStringBuilder(&iconListBuilder, 100);

        for (i = 0; i < RTL_NUMBER_OF(PhNfpTrayIconItemGuids); i++)
        {
            PhGenerateGuid(&PhNfpTrayIconItemGuids[i]);

            if (iconGuid = PhFormatGuid(&PhNfpTrayIconItemGuids[i]))
            {
                PhAppendFormatStringBuilder(
                    &iconListBuilder,
                    L"%s|",
                    iconGuid->Buffer
                    );
                PhDereferenceObject(iconGuid);
            }
        }

        if (iconListBuilder.String->Length != 0)
            PhRemoveEndStringBuilder(&iconListBuilder, 1);

        PhMoveReference(&settingsString, PhFinalStringBuilderString(&iconListBuilder));
        PhSetStringSetting2(SETTING_ICON_TRAY_GUIDS, &settingsString->sr);
        PhDereferenceObject(settingsString);
    }
    else
    {
        remaining = PhGetStringRef(settingsString);

        for (i = 0; i < RTL_NUMBER_OF(PhNfpTrayIconItemGuids); i++)
        {
            PH_STRINGREF guidPart;
            GUID guid;

            if (remaining.Length == 0)
                continue;

            PhSplitStringRefAtChar(&remaining, L'|', &guidPart, &remaining);

            if (guidPart.Length == 0)
                continue;

            if (!NT_SUCCESS(PhStringToGuid(&guidPart, &guid)))
                PhGenerateGuid(&PhNfpTrayIconItemGuids[i]);
            else
                PhNfpTrayIconItemGuids[i] = guid;
        }

        PhDereferenceObject(settingsString);
    }
}

static ULONG PhNfpCountEnabledTrayIcons(
    VOID
    )
{
    ULONG count = 0;

    if (!PhTrayIconItemList)
        return 0;

    for (ULONG i = 0; i < PhTrayIconItemList->Count; i++)
    {
        PPH_NF_ICON icon = PhTrayIconItemList->Items[i];

        if (icon && BooleanFlagOn(icon->Flags, PH_NF_ICON_ENABLED))
        {
            count++;

            if (count > 1)
                break;
        }
    }

    return count;
}

static VOID PhNfCreateIconThreadDelayed(
    VOID
    )
{
    PhAcquireQueuedLockExclusive(&PhpTrayIconLock);
    PhpTrayIconsEnabled = !!PhNfpCountEnabledTrayIcons();
    PhpTrayIconsReady = TRUE;

    if (PhpTrayIconsEnabled && !PhpTrayIconEventHandle && !PhMainWndExiting)
    {
        HANDLE eventHandle;
        BOOLEAN update = !PhGetIntegerSetting(SETTING_ICON_TRAY_LAZY_START_DELAY);

        PhpTrayIconUpdatePending = update;
        if (NT_SUCCESS(PhCreateEvent(&eventHandle, EVENT_ALL_ACCESS, SynchronizationEvent, update)))
        {
            // Publish the event only when a worker can service it.
            if (NT_SUCCESS(PhCreateThread2(PhNfpTrayIconUpdateThread, eventHandle)))
                PhpTrayIconEventHandle = eventHandle;
            else
                NtClose(eventHandle);
        }
    }

    // A queued startup balloon has no consumer if no icon was registered.
    if (!PhpTrayIconEventHandle)
        PhNfTrayIconFlushWorkQueueData(FALSE);

    PhReleaseQueuedLockExclusive(&PhpTrayIconLock);
}

PPH_NF_ICON PhNfRegisterIcon(
    _In_opt_ PPH_PLUGIN Plugin,
    _In_ ULONG Id,
    _In_ PCGUID Guid,
    _In_opt_ PVOID Context,
    _In_ PCWSTR Text,
    _In_ ULONG Flags,
    _In_opt_ PPH_NF_ICON_UPDATE_CALLBACK UpdateCallback,
    _In_opt_ PPH_NF_ICON_MESSAGE_CALLBACK MessageCallback
    )
{
    PPH_NF_ICON icon;

    icon = PhAllocateZero(sizeof(PH_NF_ICON));
    icon->Plugin = Plugin;
    icon->SubId = Id;
    icon->Context = Context;
    icon->Pointers = &PhNfpPointers;
    icon->Text = Text;
    icon->Flags = Flags;
    icon->UpdateCallback = UpdateCallback;
    icon->MessageCallback = MessageCallback;
    icon->TextCache = !Plugin && Id == PH_TRAY_ICON_ID_PLAIN_ICON ?
        PhCreateString(L"System Informer") : PhReferenceEmptyString();
    icon->IconId = PhTrayIconItemList->Count + 1; // HACK
    icon->IconGuid = *Guid;

    PhAddItemList(PhTrayIconItemList, icon);

    return icon;
}

_Function_class_(PH_REGISTER_TRAY_ICON)
PPH_NF_ICON PhNfPluginRegisterIcon(
    _In_ PPH_PLUGIN Plugin,
    _In_ ULONG SubId,
    _In_ PCGUID Guid,
    _In_opt_ PVOID Context,
    _In_ PCWSTR Text,
    _In_ ULONG Flags,
    _In_ PPH_NF_ICON_REGISTRATION_DATA RegistrationData
    )
{
    return PhNfRegisterIcon(
        Plugin,
        SubId,
        Guid,
        Context,
        Text,
        Flags,
        RegistrationData->UpdateCallback,
        RegistrationData->MessageCallback
        );
}

VOID PhNfLoadStage2(
    VOID
    )
{
    PhNfMiniInfoEnabled = !!PhGetIntegerSetting(SETTING_MINI_INFO_WINDOW_ENABLED);
    PhNfTransparencyEnabled = !!PhGetIntegerSetting(SETTING_ICON_TRANSPARENCY_ENABLED);
    PhNfPersistTrayIconPositionEnabled = !!PhGetIntegerSetting(SETTING_ICON_TRAY_PERSIST_GUID_ENABLED);

    if (PhNfPersistTrayIconPositionEnabled)
    {
        PhNfLoadGuids();
    }

    PhNfRegisterIcon(NULL, PH_TRAY_ICON_ID_CPU_USAGE, &PhNfpTrayIconItemGuids[PH_TRAY_ICON_GUID_CPU_USAGE], NULL, PhLocalizeString(L"CPU &usage"), 0, PhNfpCpuUsageIconUpdateCallback, NULL);
    PhNfRegisterIcon(NULL, PH_TRAY_ICON_ID_CPU_HISTORY, &PhNfpTrayIconItemGuids[PH_TRAY_ICON_GUID_CPU_HISTORY], NULL, PhLocalizeString(L"CPU &history"), 0, PhNfpHistoryIconUpdateCallback, NULL);
    PhNfRegisterIcon(NULL, PH_TRAY_ICON_ID_IO_HISTORY, &PhNfpTrayIconItemGuids[PH_TRAY_ICON_GUID_IO_HISTORY], NULL, PhLocalizeString(L"&I/O history"), 0, PhNfpHistoryIconUpdateCallback, NULL);
    PhNfRegisterIcon(NULL, PH_TRAY_ICON_ID_COMMIT_HISTORY, &PhNfpTrayIconItemGuids[PH_TRAY_ICON_GUID_COMMIT_HISTORY], NULL, PhLocalizeString(L"&Commit charge history"), 0, PhNfpHistoryIconUpdateCallback, NULL);
    PhNfRegisterIcon(NULL, PH_TRAY_ICON_ID_PHYSICAL_HISTORY, &PhNfpTrayIconItemGuids[PH_TRAY_ICON_GUID_PHYSICAL_HISTORY], NULL, PhLocalizeString(L"&Physical memory history"), 0, PhNfpHistoryIconUpdateCallback, NULL);
    PhNfRegisterIcon(NULL, PH_TRAY_ICON_ID_CPU_TEXT, &PhNfpTrayIconItemGuids[PH_TRAY_ICON_GUID_CPU_TEXT], NULL, PhLocalizeString(L"CPU usage (text)"), 0, PhNfpCpuUsageTextIconUpdateCallback, NULL);
    PhNfRegisterIcon(NULL, PH_TRAY_ICON_ID_IO_TEXT, &PhNfpTrayIconItemGuids[PH_TRAY_ICON_GUID_IO_TEXT], NULL, PhLocalizeString(L"IO usage (text)"), 0, PhNfpIoUsageTextIconUpdateCallback, NULL);
    PhNfRegisterIcon(NULL, PH_TRAY_ICON_ID_COMMIT_TEXT, &PhNfpTrayIconItemGuids[PH_TRAY_ICON_GUID_COMMIT_TEXT], NULL, PhLocalizeString(L"Commit usage (text)"), 0, PhNfpCommitTextIconUpdateCallback, NULL);
    PhNfRegisterIcon(NULL, PH_TRAY_ICON_ID_PHYSICAL_TEXT, &PhNfpTrayIconItemGuids[PH_TRAY_ICON_GUID_PHYSICAL_TEXT], NULL, PhLocalizeString(L"Physical usage (text)"), 0, PhNfpPhysicalUsageTextIconUpdateCallback, NULL);
    PhNfRegisterIcon(NULL, PH_TRAY_ICON_ID_PLAIN_ICON, &PhNfpTrayIconItemGuids[PH_TRAY_ICON_GUID_PLAIN_ICON], NULL, PhLocalizeString(L"System Informer icon (static)"), 0, NULL, NULL);

    if (PhPluginsEnabled)
    {
        PH_TRAY_ICON_POINTERS pointers;

        pointers.RegisterTrayIcon = (PPH_REGISTER_TRAY_ICON)PhNfPluginRegisterIcon;

        PhInvokeCallback(PhGetGeneralCallback(GeneralCallbackTrayIconsInitializing), &pointers);
    }

    // Load tray icon settings.
    PhNfLoadSettings();

    PhNfCreateIconThreadDelayed();

    PhRegisterCallback(
        PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent),
        PhNfpProcessesUpdatedHandler,
        NULL,
        &PhNfpProcessesUpdatedRegistration
        );
}

VOID PhNfUninitialization(
    VOID
    )
{
    PhUninitializeToastRuntime();

    PhAcquireQueuedLockExclusive(&PhpTrayIconLock);
    if (PhpTrayIconEventHandle)
        NtSetEvent(PhpTrayIconEventHandle, NULL);
    PhNfTrayIconFlushWorkQueueData(FALSE);
    PhReleaseQueuedLockExclusive(&PhpTrayIconLock);

    for (ULONG i = 0; i < PhTrayIconItemList->Count; i++)
    {
        PPH_NF_ICON icon = PhTrayIconItemList->Items[i];

        PhNfpRemoveNotifyIcon(icon);
    }
}

PCWSTR PhNfpGetMiniInfoInitialSectionName(
    _In_ PPH_NF_ICON Icon,
    _In_opt_ PCWSTR SectionName
    )
{
    if (!SectionName)
        return NULL;

    if (!PhGetIntegerSetting(SETTING_MINI_INFO_SHOW_GRAPHS_DEFAULT))
        return SectionName;

    if (PhNfpCountEnabledTrayIcons() != 1)
        return SectionName;

    if (Icon->Plugin)
        return SectionName;

    switch (Icon->SubId)
    {
    case PH_TRAY_ICON_ID_CPU_HISTORY:
    case PH_TRAY_ICON_ID_CPU_USAGE:
    case PH_TRAY_ICON_ID_CPU_TEXT:
    case PH_TRAY_ICON_ID_PLAIN_ICON:
    case PH_TRAY_ICON_ID_IO_HISTORY:
    case PH_TRAY_ICON_ID_IO_TEXT:
    case PH_TRAY_ICON_ID_COMMIT_HISTORY:
    case PH_TRAY_ICON_ID_COMMIT_TEXT:
    case PH_TRAY_ICON_ID_PHYSICAL_HISTORY:
    case PH_TRAY_ICON_ID_PHYSICAL_TEXT:
        return L"Graphs";
    }

    return SectionName;
}

VOID PhNfForwardMessage(
    _In_ HWND WindowHandle,
    _In_ ULONG_PTR WParam,
    _In_ ULONG_PTR LParam
    )
{
    ULONG iconIndex = HIWORD(LParam);
    PPH_NF_ICON registeredIcon = NULL;

    if (iconIndex == 0)
        return;

    for (ULONG i = 0; i < PhTrayIconItemList->Count; i++)
    {
        PPH_NF_ICON icon = PhTrayIconItemList->Items[i];

        if (icon->IconId == iconIndex)
        {
            registeredIcon = icon;
            break;
        }
    }

    if (!registeredIcon)
        return;

    if (registeredIcon->MessageCallback)
    {
        if (registeredIcon->MessageCallback(
            registeredIcon,
            WParam,
            LParam,
            registeredIcon->Context
            ))
        {
            return;
        }
    }

    switch (LOWORD(LParam))
    {
    case WM_LBUTTONDOWN:
        {
            if (PhGetIntegerSetting(SETTING_ICON_SINGLE_CLICK))
            {
                SystemInformer_IconClick();
                PhNfpDisableHover();
            }
            else
            {
                IconClickUpDueToDown = TRUE;
            }
        }
        break;
    case WM_LBUTTONUP:
        {
            if (!PhGetIntegerSetting(SETTING_ICON_SINGLE_CLICK) && PhNfMiniInfoEnabled && IconClickUpDueToDown)
            {
                PH_NF_MSG_SHOWMINIINFOSECTION_DATA showMiniInfoSectionData;

                if (PhNfpGetShowMiniInfoSectionData(iconIndex, registeredIcon, &showMiniInfoSectionData))
                {
                    PhGetCursorPos(&IconClickLocation);

                    if (IconClickShowMiniInfoSectionData.SectionName)
                    {
                        PhFree(IconClickShowMiniInfoSectionData.SectionName);
                        IconClickShowMiniInfoSectionData.SectionName = NULL;
                    }

                    if (showMiniInfoSectionData.SectionName)
                    {
                        IconClickShowMiniInfoSectionData.SectionName = PhDuplicateStringZ(
                            PhNfpGetMiniInfoInitialSectionName(registeredIcon, showMiniInfoSectionData.SectionName)
                            );
                    }

                    PhSetTimer(WindowHandle, TIMER_ICON_CLICK_ACTIVATE, GetDoubleClickTime() + NFP_ICON_CLICK_ACTIVATE_DELAY, PhNfpIconClickActivateTimerProc);
                }
                else
                {
                    PhKillTimer(WindowHandle, TIMER_ICON_CLICK_ACTIVATE);
                }
            }
        }
        break;
    case WM_LBUTTONDBLCLK:
        {
            if (!PhGetIntegerSetting(SETTING_ICON_SINGLE_CLICK))
            {
                if (PhNfMiniInfoEnabled)
                {
                    // We will get another WM_LBUTTONUP message corresponding to the double-click,
                    // and we need to make sure that it doesn't start the activation timer again.
                    PhKillTimer(WindowHandle, TIMER_ICON_CLICK_ACTIVATE);
                    IconClickUpDueToDown = FALSE;
                    PhNfpDisableHover();
                }

                SystemInformer_IconClick();
            }
        }
        break;
    case WM_RBUTTONUP:
    case WM_CONTEXTMENU:
        {
            POINT location;

            if (!PhGetIntegerSetting(SETTING_ICON_SINGLE_CLICK) && PhNfMiniInfoEnabled)
                PhKillTimer(WindowHandle, TIMER_ICON_CLICK_ACTIVATE);

            PhNfpIconDisablePopupHoverWin11Workaround();

            PhPinMiniInformation(MiniInfoIconPinType, -1, 0, 0, NULL, NULL);
            PhGetCursorPos(&location);
            PhShowIconContextMenu(WindowHandle, &location);
        }
        break;
    case NIN_KEYSELECT:
        {
            // HACK: explorer seems to send two NIN_KEYSELECT messages when the user selects the icon and presses ENTER.
            if (GetForegroundWindow() != WindowHandle)
                SystemInformer_IconClick();
        }
        break;
    case NIN_BALLOONUSERCLICK:
        {
            if (!PhGetIntegerSetting(SETTING_ICON_IGNORE_BALLOON_CLICK))
                PhShowDetailsForIconNotification();
        }
        break;
    case NIN_POPUPOPEN:
        {
            if (WindowsVersion >= WINDOWS_11_22H2)
            {
                // NIN_POPUPOPEN is sent when the user hovers the cursor over an icon BUT Windows 11 either blocks the notification
                // or ignores the hover time and displays the popup instantly. We try and workaround the missing hover time by using
                // a timer to delay the popup for 1 second. If we get a NIN_POPUPCLOSE then cancel the timer and the popup.
                // Note: We only workaround the missing hover time not the blocked/missing NIN_POPUPOPEN notifications. If we want to workaround
                // the broken NIN_POPUPOPEN notifications on Win11 the tray icons also send WM_MOUSEMOSE and before NIN_POPUPOPEN existed
                // XP applications would compare the cursor position in a timer callback to show or hide the popup. (dmex)

                PopupIconIndex = iconIndex;
                PopupRegisteredIcon = registeredIcon;

                PhSetTimer(PhMainWndHandle, TIMER_ICON_POPUPOPEN, NFP_ICON_RESTORE_HOVER_DELAY, PhNfpIconShowPopupHoverTimerProc);
            }
            else
            {
                PH_NF_MSG_SHOWMINIINFOSECTION_DATA showMiniInfoSectionData;
                POINT location;

                if (PhNfMiniInfoEnabled && !IconDisableHover && PhNfpGetShowMiniInfoSectionData(iconIndex, registeredIcon, &showMiniInfoSectionData))
                {
                    PhGetCursorPos(&location);
                    PhPinMiniInformation(MiniInfoIconPinType, 1, 0, PH_MINIINFO_DONT_CHANGE_SECTION_IF_PINNED,
                        PhNfpGetMiniInfoInitialSectionName(registeredIcon, showMiniInfoSectionData.SectionName), &location);
                }
            }
        }
        break;
    case NIN_POPUPCLOSE:
        {
            PhNfpIconDisablePopupHoverWin11Workaround();

            PhPinMiniInformation(MiniInfoIconPinType, -1, 350, 0, NULL, NULL);
        }
        break;
    }
}

static VOID PhNfpRequestIconUpdate(
    _Inout_ volatile LONG *Pending
    )
{
    if (PhMainWndExiting || InterlockedExchange(Pending, TRUE))
        return;

    PhAcquireQueuedLockShared(&PhpTrayIconLock);
    if (PhpTrayIconEventHandle)
        NtSetEvent(PhpTrayIconEventHandle, NULL);
    PhReleaseQueuedLockShared(&PhpTrayIconLock);
}

VOID PhNfRefreshTaskbar(
    VOID
    )
{
    if (PhpTrayIconsEnabled)
        PhNfpRequestIconUpdate(&PhpTrayIconShellPending);
}

VOID PhNfSetVisibleIcon(
    _In_ PPH_NF_ICON Icon,
    _In_ BOOLEAN Visible
    )
{
    if (Visible)
        RtlInterlockedSetBits(&Icon->Flags, PH_NF_ICON_ENABLED);
    else
        RtlInterlockedClearBits(&Icon->Flags, PH_NF_ICON_ENABLED);

    // Reconcile the latest state even when the last icon was disabled.
    PhNfCreateIconThreadDelayed();
    PhNfpRequestIconUpdate(&PhpTrayIconUpdatePending);
}

_Function_class_(INVOKE_START_ROUTINE)
static NTSTATUS NTAPI PhpShowToastDetails(
    _In_ PVOID Parameter
    )
{
    UNREFERENCED_PARAMETER(Parameter);

    PhShowDetailsForIconNotification();
    return STATUS_SUCCESS;
}

_Function_class_(PH_TOAST_CALLBACK)
static VOID NTAPI PhpToastCallback(
    _In_ HRESULT Result,
    _In_ PH_TOAST_REASON Reason,
    _In_ PVOID Context
    )
{
    if (Reason == PhToastReasonActivated && !PhMainWndExiting)
        PhInvokeOnMainThread(PhpShowToastDetails, NULL);
}

// Avoid allocating a second copy of the usual plain title and body.
static PPH_STRING PhpEscapeToastText(
    _In_ PCWSTR Text
    )
{
    static const WCHAR special[] = { L'&', L'<', L'>' };
    SIZE_T length = PhCountStringZ(Text);

    if (PhFindFirstOfCharsW(Text, length, special, RTL_NUMBER_OF(special)) == length)
        return NULL;

    return PhEscapeStringForXml(Text);
}

static HRESULT PhpShowToastNotification(
    _In_ PCWSTR Title,
    _In_ PCWSTR Text,
    _In_ ULONG Timeout,
    _In_opt_ PPH_TOAST_CALLBACK ToastCallback,
    _In_opt_ PVOID Context,
    _In_opt_ BOOLEAN Force
    )
{
    static PH_INITONCE initOnce = PH_INITONCE_INIT;
    static PPH_STRING iconFileName = NULL;
    PH_STRINGREF iconAppId = PH_STRINGREF_INIT(L"");
    PPH_STRING processAppId = NULL;
    PPH_STRING escapedTitle;
    PPH_STRING escapedText;
    HRESULT result;
    PPH_STRING toastXml;
    PH_FORMAT format[7];

    if (!Force && !PhGetIntegerSetting(SETTING_TOAST_NOTIFY_ENABLED))
        return E_FAIL;

    if (PhBeginInitOnce(&initOnce))
    {
        PPH_STRING path = PhGetApplicationDirectoryFileNameZ(L"Resources\\icon.png", FALSE);

        if (path && PhDoesFileExistWin32(path->Buffer))
            iconFileName = PhEscapeStringForXml(path->Buffer);

        PhClearReference(&path);
        PhEndInitOnce(&initOnce);
    }

    if (!iconFileName || !Title || !Text)
        return E_FAIL;

    if ((HR_SUCCESS(PhAppResolverGetAppIdForProcess(NtCurrentProcessId(), &processAppId)) ||
        HR_SUCCESS(PhAppResolverGetAppIdForWindow(PhMainWndHandle, &processAppId))) && processAppId)
        iconAppId = processAppId->sr;
    else
        PhInitializeStringRefLongHint(&iconAppId, PhApplicationName);

    escapedTitle = PhpEscapeToastText(Title);
    escapedText = PhpEscapeToastText(Text);

    PhInitFormatS(&format[0], L"<toast><visual><binding template=\"ToastImageAndText02\"><image id=\"1\" src=\"");
    PhInitFormatSR(&format[1], iconFileName->sr);
    PhInitFormatS(&format[2], L"\" alt=\"System Informer\"/><text id=\"1\">");
    PhInitFormatS(&format[3], PhGetStringOrDefault(escapedTitle, Title));
    PhInitFormatS(&format[4], L"</text><text id=\"2\">");
    PhInitFormatS(&format[5], PhGetStringOrDefault(escapedText, Text));
    PhInitFormatS(&format[6], L"</text></binding></visual></toast>");
    toastXml = PhFormat(format, RTL_NUMBER_OF(format), 0);
    PhClearReference(&escapedTitle);
    PhClearReference(&escapedText);

    result = PhShowToastStringRef(
        &iconAppId,
        &toastXml->sr,
        Timeout,
        ToastCallback,
        Context
        );

    PhClearReference(&toastXml);
    PhClearReference(&processAppId);

    return result;
}

BOOLEAN PhNfpShowBalloonTip(
    _In_ PCWSTR Title,
    _In_ PCWSTR Text,
    _In_ ULONG Timeout
    )
{
    NOTIFYICONDATA notifyIcon;
    PPH_NF_ICON registeredIcon = NULL;

    for (ULONG i = 0; i < PhTrayIconItemList->Count; i++)
    {
        PPH_NF_ICON icon = PhTrayIconItemList->Items[i];

        if (!BooleanFlagOn(icon->Flags, PH_NF_ICON_ENABLED))
            continue;

        registeredIcon = icon;
        break;
    }

    if (!registeredIcon)
        return FALSE;

    memset(&notifyIcon, 0, sizeof(NOTIFYICONDATA));
    notifyIcon.cbSize = sizeof(NOTIFYICONDATA);
    notifyIcon.uFlags = NIF_INFO;
    notifyIcon.hWnd = PhMainWndHandle;
    notifyIcon.uID = registeredIcon->IconId;

    if (PhNfPersistTrayIconPositionEnabled)
    {
        SetFlag(notifyIcon.uFlags, NIF_GUID);
        notifyIcon.guidItem = registeredIcon->IconGuid;
    }

    RtlStringCchCopy(notifyIcon.szInfoTitle, RTL_NUMBER_OF(notifyIcon.szInfoTitle), Title);
    RtlStringCchCopy(notifyIcon.szInfo, RTL_NUMBER_OF(notifyIcon.szInfo), Text);
    notifyIcon.uTimeout = Timeout;

    if (PhGetIntegerSetting(SETTING_ICON_BALLOON_SHOW_ICON) || WindowsVersion < WINDOWS_11)
        SetFlag(notifyIcon.dwInfoFlags, NIIF_INFO);
    if (PhGetIntegerSetting(SETTING_ICON_BALLOON_MUTE_SOUND))
        SetFlag(notifyIcon.dwInfoFlags, NIIF_NOSOUND);

    return PhShellNotifyIcon(NIM_MODIFY, &notifyIcon);
}

BOOLEAN PhNfShowBalloonTip(
    _In_ PCWSTR Title,
    _In_ PCWSTR Text,
    _In_ ULONG Timeout
    )
{
    PPH_NF_WORKQUEUE_DATA data;

    PhAcquireQueuedLockShared(&PhpTrayIconLock);
    if (PhMainWndExiting || !PhTrayIconItemList || !PhNfIconsEnabled() ||
        (PhpTrayIconsReady && !PhpTrayIconEventHandle))
    {
        PhReleaseQueuedLockShared(&PhpTrayIconLock);
        return FALSE;
    }

    data = PhAllocate(sizeof(PH_NF_WORKQUEUE_DATA));
    data->BalloonTitle = PhCreateString(Title ? Title : L"");
    data->BalloonText = PhCreateString(Text ? Text : L"");
    data->BalloonTimeout = Timeout;

    // Before delayed initialization, the first worker pass drains the queue.
    if (!RtlInterlockedPushEntrySList(&PhpTrayIconWorkQueueListHead, &data->ListEntry) && PhpTrayIconEventHandle)
        NtSetEvent(PhpTrayIconEventHandle, NULL);

    PhReleaseQueuedLockShared(&PhpTrayIconLock);
    return TRUE;
}

HRESULT PhNfShowBalloonTipEx(
    _In_ PCWSTR Title,
    _In_ PCWSTR Text,
    _In_ ULONG Timeout,
    _In_opt_ PPH_TOAST_CALLBACK ToastCallback,
    _In_opt_ PVOID Context
    )
{
    return PhpShowToastNotification(Title, Text, Timeout, ToastCallback, Context, TRUE);
}

HICON PhNfBitmapToIcon(
    _In_ HBITMAP Bitmap
    )
{
    ICONINFO iconInfo = { 0 };
    BITMAP bitmapInfo;
    HICON iconHandle;

    if (Bitmap == PhNfpDefaultBitmapContext.Bitmap)
        return PhCreateCachedBitmapIcon(&PhNfpDefaultBitmapContext);

    // Plugins may return a bitmap of their own with different dimensions.
    if (!GetObject(Bitmap, sizeof(BITMAP), &bitmapInfo))
        return NULL;

    iconInfo.fIcon = TRUE;
    iconInfo.hbmColor = Bitmap;
    iconInfo.hbmMask = CreateBitmap(bitmapInfo.bmWidth, bitmapInfo.bmHeight, 1, 1, NULL);
    if (!iconInfo.hbmMask)
        return NULL;

    iconHandle = CreateIconIndirect(&iconInfo);
    DeleteBitmap(iconInfo.hbmMask);
    return iconHandle;
}

PPH_NF_ICON PhNfGetIconById(
    _In_ ULONG SubId
    )
{
    for (ULONG i = 0; i < PhTrayIconItemList->Count; i++)
    {
        PPH_NF_ICON icon = PhTrayIconItemList->Items[i];

        if (icon->SubId == SubId)
            return icon;
    }

    return NULL;
}

PPH_NF_ICON PhNfFindIcon(
    _In_ PPH_STRINGREF PluginName,
    _In_ ULONG SubId
    )
{
    for (ULONG i = 0; i < PhTrayIconItemList->Count; i++)
    {
        PPH_NF_ICON icon = PhTrayIconItemList->Items[i];

        if (icon->Plugin)
        {
            if (icon->SubId == SubId &&
                PhEqualStringRef(PluginName, &icon->Plugin->Name, TRUE))
            {
                return icon;
            }
        }
    }

    return NULL;
}

BOOLEAN PhNfIconsEnabled(
    VOID
    )
{
    PPH_STRING settingsString;
    BOOLEAN enabled;

    if (PhpTrayIconsReady)
        return PhpTrayIconsEnabled;

    // Startup checks run before the icons have been registered.
    settingsString = PhGetStringSetting(SETTING_ICON_SETTINGS);
    enabled = !PhIsNullOrEmptyString(settingsString);

    PhClearReference(&settingsString);
    return enabled;
}

VOID PhNfNotifyMiniInfoPinned(
    _In_ BOOLEAN Pinned
    )
{
    if (PhNfMiniInfoPinned != Pinned)
    {
        PhNfMiniInfoPinned = Pinned;

        // Let the worker refresh NIF_SHOWTIP without racing its tooltip cache.
        if (PhpTrayIconsEnabled)
            PhNfpRequestIconUpdate(&PhpTrayIconTipsPending);
    }
}

#define COLORREF_TO_BITS(Color) (_byteswap_ulong(Color) >> 8)

VOID PhDrawTrayIconText(
    _In_ HDC hdc,
    _In_ PVOID Bits,
    _Inout_ PPH_GRAPH_DRAW_INFO DrawInfo,
    _In_ PPH_STRINGREF Text
    )
{
    PULONG bits = Bits;
    LONG width = DrawInfo->Width;
    LONG height = DrawInfo->Height;
    LONG numberOfPixels = width * height;
    HFONT oldFont = NULL;
    SIZE textSize;
    PH_RECTANGLE textRectangle;
    PH_GRAPH_STYLE_COLORS colors;
    COLORREF textColor;

    PhGsGetStyleColors(PhGraphSurfaceIcon, &colors);
    textColor = PhGsDeriveIconColor(DrawInfo->TextColor, colors.BackColor, colors.TransparentBack);

    if (colors.BackColor == 0)
    {
        memset(bits, 0, numberOfPixels * sizeof(RGBQUAD));
    }
    else
    {
        PhFillMemoryUlong(bits, COLORREF_TO_BITS(colors.BackColor), numberOfPixels);
    }

    if (DrawInfo->TextFont)
        oldFont = SelectFont(hdc, DrawInfo->TextFont);

    DrawInfo->Text = *Text;
    GetTextExtentPoint32(hdc, Text->Buffer, (ULONG)Text->Length / sizeof(WCHAR), &textSize);

    textRectangle.Left = (width - textSize.cx) / 2;
    textRectangle.Top = (height - textSize.cy) / 2;
    textRectangle.Width = textSize.cx;
    textRectangle.Height = textSize.cy;
    PhRectangleToRect(&DrawInfo->TextRect, &textRectangle);
    DrawInfo->TextBoxRect = DrawInfo->TextRect;

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, textColor);

    DrawText(hdc, DrawInfo->Text.Buffer, (ULONG)DrawInfo->Text.Length / sizeof(WCHAR), &DrawInfo->TextRect, DT_NOCLIP | DT_SINGLELINE);

    if (oldFont)
        SelectFont(hdc, oldFont);
}

HFONT PhNfGetTrayIconFont(
    _In_opt_ LONG DpiValue
    )
{
    if (DpiValue != 0 && PhNfTrayIconFont)
    {
        DeleteFont(PhNfTrayIconFont);
        PhNfTrayIconFont = NULL;
    }

    if (!PhNfTrayIconFont)
    {
        if (DpiValue == 0)
        {
            DpiValue = PhGetTaskbarDpi();
        }

        PhNfTrayIconFont = CreateFont(
            PhScaleToDisplay(-11, DpiValue),
            0,
            0,
            0,
            FW_NORMAL,
            FALSE,
            FALSE,
            FALSE,
            DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY,
            DEFAULT_PITCH,
            L"Tahoma"
            );
    }

    return PhNfTrayIconFont;
}

BOOLEAN PhNfpAddNotifyIcon(
    _In_ PPH_NF_ICON Icon
    )
{
    NOTIFYICONDATA notifyIcon;

    if (PhMainWndExiting)
        return FALSE;

    memset(&notifyIcon, 0, sizeof(NOTIFYICONDATA));
    notifyIcon.cbSize = sizeof(NOTIFYICONDATA);
    notifyIcon.hWnd = PhMainWndHandle;
    notifyIcon.uID = Icon->IconId;
    notifyIcon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    notifyIcon.uCallbackMessage = WM_PH_NOTIFY_ICON_MESSAGE;

    if (PhNfPersistTrayIconPositionEnabled)
    {
        SetFlag(notifyIcon.uFlags, NIF_GUID);
        notifyIcon.guidItem = Icon->IconGuid;
    }

    RtlStringCchCopy(notifyIcon.szTip, RTL_NUMBER_OF(notifyIcon.szTip), PhGetStringOrDefault(Icon->TextCache, PhApplicationName));
    notifyIcon.hIcon = PhGetApplicationIcon(TRUE, PhpTrayIconDpi); // Fixes GH#1845 (dmex)

    if (!PhNfMiniInfoEnabled || PhNfMiniInfoPinned || FlagOn(Icon->Flags, PH_NF_ICON_NOSHOW_MINIINFO))
        SetFlag(notifyIcon.uFlags, NIF_SHOWTIP);

    // A previous delete may have raced Explorer restarting. An existing
    // icon with our ID can be adopted without another round of retries.
    if (!PhShellNotifyIcon(NIM_ADD, &notifyIcon) && !PhShellNotifyIcon(NIM_MODIFY, &notifyIcon))
        return FALSE;

    RtlInterlockedSetBits(&Icon->Flags, PH_NF_ICON_REGISTERED);

    if (PhMainWndExiting || !FlagOn(Icon->Flags, PH_NF_ICON_ENABLED))
    {
        PhNfpRemoveNotifyIcon(Icon);
        return FALSE;
    }

    notifyIcon.uVersion = NOTIFYICON_VERSION_4;
    PhShellNotifyIcon(NIM_SETVERSION, &notifyIcon);

    return TRUE;
}

BOOLEAN PhNfpRemoveNotifyIcon(
    _In_ PPH_NF_ICON Icon
    )
{
    NOTIFYICONDATA notifyIcon;

    if (!FlagOn(RtlInterlockedClearBits(&Icon->Flags, PH_NF_ICON_REGISTERED), PH_NF_ICON_REGISTERED))
        return FALSE;

    memset(&notifyIcon, 0, sizeof(NOTIFYICONDATA));
    notifyIcon.cbSize = sizeof(NOTIFYICONDATA);
    notifyIcon.hWnd = PhMainWndHandle;
    notifyIcon.uID = Icon->IconId;

    if (PhNfPersistTrayIconPositionEnabled)
    {
        SetFlag(notifyIcon.uFlags, NIF_GUID);
        notifyIcon.guidItem = Icon->IconGuid;
    }

    return PhShellNotifyIcon(NIM_DELETE, &notifyIcon);
}

BOOLEAN PhNfpModifyNotifyIcon(
    _In_ PPH_NF_ICON Icon,
    _In_ ULONG Flags,
    _In_opt_ HICON IconHandle
    )
{
    NOTIFYICONDATA notifyIcon;

    if (PhMainWndExiting || !FlagOn(Icon->Flags, PH_NF_ICON_ENABLED) ||
        FlagOn(Icon->Flags, PH_NF_ICON_UNAVAILABLE))
        return FALSE;

    memset(&notifyIcon, 0, sizeof(NOTIFYICONDATA));
    notifyIcon.cbSize = sizeof(NOTIFYICONDATA);
    notifyIcon.uFlags = Flags;
    notifyIcon.hWnd = PhMainWndHandle;
    notifyIcon.uID = Icon->IconId;
    notifyIcon.hIcon = IconHandle;

    if (PhNfPersistTrayIconPositionEnabled)
    {
        SetFlag(notifyIcon.uFlags, NIF_GUID);
        notifyIcon.guidItem = Icon->IconGuid;
    }

    if (!PhNfMiniInfoEnabled || PhNfMiniInfoPinned || FlagOn(Icon->Flags, PH_NF_ICON_NOSHOW_MINIINFO))
        SetFlag(notifyIcon.uFlags, NIF_SHOWTIP);

    if (FlagOn(Flags, NIF_TIP))
    {
        RtlStringCchCopy(notifyIcon.szTip, RTL_NUMBER_OF(notifyIcon.szTip), PhGetStringOrDefault(Icon->TextCache, PhApplicationName));
    }

    if (!PhShellNotifyIcon(NIM_MODIFY, &notifyIcon))
    {
        // Explorer probably died and we lost our icon. Try to add the icon, and try again.
        if (!PhNfpAddNotifyIcon(Icon))
            return FALSE;

        return PhShellNotifyIcon(NIM_MODIFY, &notifyIcon);
    }

    return TRUE;
}

static VOID PhNfTrayIconFlushWorkQueueData(
    _In_ BOOLEAN Show
    )
{
    PSLIST_ENTRY entry = RtlInterlockedFlushSList(&PhpTrayIconWorkQueueListHead);
    PSLIST_ENTRY ordered = NULL;

    // Restore arrival order so the most recent notification is shown last.
    while (entry)
    {
        PSLIST_ENTRY next = entry->Next;

        entry->Next = ordered;
        ordered = entry;
        entry = next;
    }

    while (ordered)
    {
        PPH_NF_WORKQUEUE_DATA data = CONTAINING_RECORD(ordered, PH_NF_WORKQUEUE_DATA, ListEntry);

        ordered = ordered->Next;

        if (Show && !PhMainWndExiting && HR_FAILED(PhpShowToastNotification(
            data->BalloonTitle->Buffer,
            data->BalloonText->Buffer,
            data->BalloonTimeout,
            PhpToastCallback,
            NULL,
            FALSE
            )))
        {
            PhNfpShowBalloonTip(
                data->BalloonTitle->Buffer,
                data->BalloonText->Buffer,
                data->BalloonTimeout
                );
        }

        PhDereferenceObject(data->BalloonTitle);
        PhDereferenceObject(data->BalloonText);
        PhFree(data);
    }
}

static VOID PhNfpDeleteIconResources(VOID)
{
    PhDeleteIconBitmap(&PhNfpDefaultBitmapContext);
    if (PhNfTrayIconFont)
    {
        DeleteFont(PhNfTrayIconFont);
        PhNfTrayIconFont = NULL;
    }
}

_Function_class_(USER_THREAD_START_ROUTINE)
NTSTATUS PhNfpTrayIconUpdateThread(
    _In_opt_ PVOID Context
    )
{
    HANDLE eventHandle = Context;
    BOOLEAN initial = TRUE;

    PhSetThreadName(NtCurrentThread(), L"TrayIconUpdateThread");

    // Register immediately, but honor the configured delay before the first sample.
    do
    {
        BOOLEAN update = !initial && InterlockedExchange(&PhpTrayIconUpdatePending, FALSE);
        BOOLEAN refreshTips = !!InterlockedExchange(&PhpTrayIconTipsPending, FALSE);
        BOOLEAN refreshShell = !!InterlockedExchange(&PhpTrayIconShellPending, FALSE);

        if (initial || update || refreshShell)
        {
            if (PhpTrayIconsEnabled)
                PhpTrayIconDpi = PhGetTaskbarDpi();
            else
                PhNfpDeleteIconResources();
        }

        if (initial || update || refreshTips || refreshShell)
        {
            BOOLEAN needSamples = FALSE;

            for (ULONG i = 0; i < PhTrayIconItemList->Count && !PhMainWndExiting; i++)
            {
                PPH_NF_ICON icon = PhTrayIconItemList->Items[i];

                if (FlagOn(icon->Flags, PH_NF_ICON_ENABLED))
                {
                    BOOLEAN registered = !!FlagOn(icon->Flags, PH_NF_ICON_REGISTERED);

                    if (!registered && !PhNfpAddNotifyIcon(icon))
                    {
                        needSamples = TRUE; // Retry when Explorer is ready.
                        continue;
                    }

                    if (icon->UpdateCallback)
                    {
                        needSamples = TRUE;
                        if (update || refreshShell)
                            PhNfpUpdateRegisteredIcon(icon, refreshTips || refreshShell);
                        else if (refreshTips && registered)
                            PhNfpModifyNotifyIcon(icon, NIF_TIP, NULL);
                    }
                    else if (registered && (refreshShell || refreshTips))
                    {
                        // NIM_ADD already supplied the static image and tooltip.
                        HICON image = refreshShell ? PhGetApplicationIcon(TRUE, PhpTrayIconDpi) : NULL;

                        if (!PhNfpModifyNotifyIcon(icon, image ? NIF_ICON | NIF_TIP : NIF_TIP, image))
                        {
                            RtlInterlockedClearBits(&icon->Flags, PH_NF_ICON_REGISTERED);
                            needSamples = TRUE;
                        }
                    }
                }
                else if (FlagOn(icon->Flags, PH_NF_ICON_REGISTERED))
                {
                    PhNfpRemoveNotifyIcon(icon);
                }
            }

            PhpTrayIconsNeedSamples = needSamples;
        }

        initial = FALSE;
        PhNfTrayIconFlushWorkQueueData(TRUE);
    } while (!PhMainWndExiting && NT_SUCCESS(NtWaitForSingleObject(eventHandle, FALSE, NULL)));

    PhAcquireQueuedLockExclusive(&PhpTrayIconLock);
    PhpTrayIconEventHandle = NULL;
    PhNfTrayIconFlushWorkQueueData(FALSE);
    PhReleaseQueuedLockExclusive(&PhpTrayIconLock);
    NtClose(eventHandle);

    PhNfpDeleteIconResources();
    return STATUS_SUCCESS;
}

_Function_class_(PH_CALLBACK_FUNCTION)
VOID PhNfpProcessesUpdatedHandler(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PROVIDER_UPDATED_EVENT updateEvent = Parameter;

    if (updateEvent->RunCount >= 3 && PhpTrayIconsNeedSamples)
        PhNfpRequestIconUpdate(&PhpTrayIconUpdatePending);
}

VOID PhNfpUpdateRegisteredIcon(
    _In_ PPH_NF_ICON Icon,
    _In_ BOOLEAN RefreshTip
    )
{
    PVOID newIconOrBitmap = NULL;
    ULONG updateFlags = 0;
    PPH_STRING newText = NULL;
    HICON newIcon = NULL;
    ULONG flags = RefreshTip ? NIF_TIP : 0;

    Icon->UpdateCallback(
        Icon,
        &newIconOrBitmap,
        &updateFlags,
        &newText,
        Icon->Context
        );

    if (newIconOrBitmap)
    {
        if (FlagOn(updateFlags, PH_NF_UPDATE_IS_BITMAP))
            newIcon = PhNfBitmapToIcon(newIconOrBitmap);
        else
            newIcon = newIconOrBitmap;

        if (newIcon)
            SetFlag(flags, NIF_ICON);
    }

    if (newText)
    {
        PhMoveReference(&Icon->TextCache, newText);
        SetFlag(flags, NIF_TIP);
    }

    if (flags != 0)
        PhNfpModifyNotifyIcon(Icon, flags, newIcon);

    if (newIcon && FlagOn(updateFlags, PH_NF_UPDATE_IS_BITMAP))
        DestroyIcon(newIcon);

    if (newIconOrBitmap && FlagOn(updateFlags, PH_NF_UPDATE_DESTROY_RESOURCE))
    {
        if (FlagOn(updateFlags, PH_NF_UPDATE_IS_BITMAP))
            DeleteBitmap(newIconOrBitmap);
        else
            DestroyIcon(newIconOrBitmap);
    }
}

_Function_class_(PH_NF_BEGIN_BITMAP)
VOID PhNfpBeginBitmap(
    _Out_ PULONG Width,
    _Out_ PULONG Height,
    _Out_ HBITMAP *Bitmap,
    _Out_opt_ PVOID *Bits,
    _Out_ HDC *Hdc,
    _Out_ HBITMAP *OldBitmap
    )
{
    PPH_ICON_BITMAP context = &PhNfpDefaultBitmapContext;
    LONG oldDpi = context->Dpi;

    *OldBitmap = PhBeginIconBitmap(context, PhpTrayIconDpi);
    if (*OldBitmap && oldDpi != context->Dpi && PhNfTrayIconFont)
        PhNfGetTrayIconFont(context->Dpi);

    *Width = context->Width;
    *Height = context->Height;
    *Bitmap = context->Bitmap;
    if (Bits) *Bits = context->Bits;
    *Hdc = context->Hdc;
}

static PPH_STRING PhNfpFormatCpuTip(
    _In_ PCWSTR Label
    )
{
    HANDLE maxCpuProcessId;
    PPH_PROCESS_ITEM maxCpuProcessItem;
    PH_FORMAT format[8];
    PPH_STRING text;

    if (PhMaxCpuHistory.Count != 0)
        maxCpuProcessId = UlongToHandle(PhGetItemCircularBuffer_ULONG(&PhMaxCpuHistory, 0));
    else
        maxCpuProcessId = NULL;

    if (maxCpuProcessId)
        maxCpuProcessItem = PhReferenceProcessItem(maxCpuProcessId);
    else
        maxCpuProcessItem = NULL;

    PhInitFormatS(&format[0], Label);
    PhInitFormatF(&format[1], (PhCpuKernelUsage + PhCpuUserUsage) * 100, PhMaxPrecisionUnit);
    PhInitFormatC(&format[2], '%');

    if (maxCpuProcessItem)
    {
        PhInitFormatC(&format[3], '\n');
        PhInitFormatSR(&format[4], maxCpuProcessItem->ProcessName->sr);
        PhInitFormatS(&format[5], L": ");
        PhInitFormatF(&format[6], maxCpuProcessItem->CpuUsage * 100, PhMaxPrecisionUnit);
        PhInitFormatC(&format[7], '%');
    }

    text = PhFormat(format, maxCpuProcessItem ? 8 : 3, 0);
    if (maxCpuProcessItem) PhDereferenceObject(maxCpuProcessItem);

    return text;
}

static PPH_STRING PhNfpFormatIoTip(
    VOID
    )
{
    HANDLE maxIoProcessId;
    PPH_PROCESS_ITEM maxIoProcessItem;
    PH_FORMAT format[8];
    PPH_STRING text;

    if (PhMaxIoHistory.Count != 0)
        maxIoProcessId = UlongToHandle(PhGetItemCircularBuffer_ULONG(&PhMaxIoHistory, 0));
    else
        maxIoProcessId = NULL;

    if (maxIoProcessId)
        maxIoProcessItem = PhReferenceProcessItem(maxIoProcessId);
    else
        maxIoProcessItem = NULL;

    PhInitFormatS(&format[0], PhLocalizeString(L"I/O\nR: "));
    PhInitFormatSize(&format[1], PhIoReadDelta.Delta);
    PhInitFormatS(&format[2], PhLocalizeString(L"\nW: "));
    PhInitFormatSize(&format[3], PhIoWriteDelta.Delta);
    PhInitFormatS(&format[4], PhLocalizeString(L"\nO: "));
    PhInitFormatSize(&format[5], PhIoOtherDelta.Delta);

    if (maxIoProcessItem)
    {
        PhInitFormatC(&format[6], '\n');
        PhInitFormatSR(&format[7], maxIoProcessItem->ProcessName->sr);
    }

    text = PhFormat(format, maxIoProcessItem ? 8 : 6, 0);
    if (maxIoProcessItem) PhDereferenceObject(maxIoProcessItem);

    return text;
}

static PPH_STRING PhNfpFormatMemoryTip(
    _In_ PCWSTR Label,
    _In_ ULONG_PTR Pages,
    _In_ FLOAT Percent
    )
{
    PH_FORMAT format[5];

    PhInitFormatS(&format[0], Label);
    PhInitFormatSize(&format[1], (ULONG64)Pages * PAGE_SIZE);
    PhInitFormatS(&format[2], L" (");
    PhInitFormatF(&format[3], Percent, PhMaxPrecisionUnit);
    PhInitFormatS(&format[4], L"%)");

    return PhFormat(format, 5, 0);
}

static PPH_STRING PhNfpFormatCommitTip(
    _Out_opt_ PFLOAT Value
    )
{
    ULONG committed = PhPerfInformation.CommittedPages;
    ULONG limit = PhPerfInformation.CommitLimit;
    FLOAT percent = limit ? (FLOAT)committed / limit * 100.f : 0.f;

    if (Value) *Value = percent;

    return PhNfpFormatMemoryTip(PhLocalizeString(L"Commit: "), committed, percent);
}

static PPH_STRING PhNfpFormatPhysicalTip(
    _Out_opt_ PFLOAT Value
    )
{
    ULONG_PTR total = PhSystemBasicInformation.NumberOfPhysicalPages;
    ULONG available = PhPerfInformation.AvailablePages;
    ULONG_PTR used = total > available ? total - available : 0;
    FLOAT percent = total ? (FLOAT)used / total * 100.f : 0.f;

    if (Value) *Value = percent;

    return PhNfpFormatMemoryTip(PhLocalizeString(L"Physical memory: "), used, percent);
}

_Function_class_(PH_NF_ICON_UPDATE_CALLBACK)
VOID PhNfpHistoryIconUpdateCallback(
    _In_ PPH_NF_ICON Icon,
    _Out_ PVOID *NewIconOrBitmap,
    _Out_ PULONG Flags,
    _Out_ PPH_STRING *NewText,
    _In_opt_ PVOID Context
    )
{
    PH_GRAPH_DRAW_INFO drawInfo = { 0 };
    ULONG width, height, capacity, stride, lines;
    HBITMAP bitmap, oldBitmap;
    HDC hdc;
    PVOID bits;
    PFLOAT data;
    COLORREF color1, color2 = 0;
    BOOLEAN transparent;

    *NewIconOrBitmap = NULL;
    *Flags = 0;
    *NewText = NULL;

    Icon->Pointers->BeginBitmap(&width, &height, &bitmap, &bits, &hdc, &oldBitmap);
    if (!bitmap || !bits)
        return;

    drawInfo.Width = width;
    drawInfo.Height = height;
    drawInfo.Step = 2;
    capacity = PH_GRAPH_DATA_COUNT(width, drawInfo.Step);
    stride = ALIGN_UP_BY(capacity, 8);
    lines = Icon->SubId == PH_TRAY_ICON_ID_IO_HISTORY ? 3 : Icon->SubId == PH_TRAY_ICON_ID_CPU_HISTORY ? 2 : 1;

    data = PhAllocateStack(sizeof(FLOAT) * stride * lines);
    if (!data)
    {
        SelectBitmap(hdc, oldBitmap);
        return;
    }

    drawInfo.LineData1 = data;
    switch (Icon->SubId)
    {
    case PH_TRAY_ICON_ID_CPU_HISTORY:
        drawInfo.Flags = PH_GRAPH_USE_LINE_2;
        drawInfo.LineData2 = data + stride;
        drawInfo.LineDataCount = min(capacity, min(PhCpuKernelHistory.Count, PhCpuUserHistory.Count));
        PhCopyCircularBuffer_FLOAT(&PhCpuKernelHistory, data, drawInfo.LineDataCount);
        PhCopyCircularBuffer_FLOAT(&PhCpuUserHistory, drawInfo.LineData2, drawInfo.LineDataCount);
        color1 = PhCsColorCpuKernel;
        color2 = PhCsColorCpuUser;
        *NewText = PhNfpFormatCpuTip(PhLocalizeString(L"CPU history: "));
        break;
    case PH_TRAY_ICON_ID_IO_HISTORY:
        {
            ULONG count = min(capacity, PhIoReadHistory.Count);
            PFLOAT scratch = data + 2 * stride;
            FLOAT scale;

            count = min(count, min(PhIoOtherHistory.Count, PhIoWriteHistory.Count));
            drawInfo.Flags = PH_GRAPH_USE_LINE_2;
            drawInfo.LineData2 = data + stride;
            drawInfo.LineDataCount = count;
            PhCopyConvertCircularBufferULONG64(&PhIoReadHistory, data, count);
            PhCopyConvertCircularBufferULONG64(&PhIoWriteHistory, drawInfo.LineData2, count);
            PhCopyConvertCircularBufferULONG64(&PhIoOtherHistory, scratch, count);
            PhAddMemorySingles(data, scratch, count);
            scale = PhAddPlusMaxMemorySingles(data, drawInfo.LineData2, count);
            scale = max(scale, 1024.0f * 1024.0f);
            PhDivideSinglesBySingle(data, scale, count);
            PhDivideSinglesBySingle(drawInfo.LineData2, scale, count);
            color1 = PhCsColorIoReadOther;
            color2 = PhCsColorIoWrite;
            *NewText = PhNfpFormatIoTip();
        }
        break;
    case PH_TRAY_ICON_ID_COMMIT_HISTORY:
    case PH_TRAY_ICON_ID_PHYSICAL_HISTORY:
        {
            BOOLEAN commit = Icon->SubId == PH_TRAY_ICON_ID_COMMIT_HISTORY;
            PPH_CIRCULAR_BUFFER_ULONG history = commit ? &PhCommitHistory : &PhPhysicalHistory;
            FLOAT limit = commit ? (FLOAT)PhPerfInformation.CommitLimit : (FLOAT)PhSystemBasicInformation.NumberOfPhysicalPages;

            if (limit > 0)
            {
                drawInfo.LineDataCount = min(capacity, history->Count);
                PhCopyConvertCircularBufferULONG(history, data, drawInfo.LineDataCount);
                PhDivideSinglesBySingle(data, limit, drawInfo.LineDataCount);
            }
            color1 = commit ? PhCsColorPrivate : PhCsColorPhysical;
            *NewText = commit ? PhNfpFormatCommitTip(NULL) : PhNfpFormatPhysicalTip(NULL);
        }
        break;
    default:
        PhFreeStack(data);
        SelectBitmap(hdc, oldBitmap);
        return;
    }

    transparent = PhSiSetGraphStyleColors(&drawInfo, color1, color2, PhGraphSurfaceIcon);
    PhDrawGraphDirect(hdc, bits, &drawInfo);
    if (transparent)
        PhBitmapSetAlpha(bits, width, height);

    PhFreeStack(data);
    SelectBitmap(hdc, oldBitmap);
    *NewIconOrBitmap = bitmap;
    *Flags = PH_NF_UPDATE_IS_BITMAP;
}

_Function_class_(PH_NF_ICON_UPDATE_CALLBACK)
VOID PhNfpCpuUsageIconUpdateCallback(
    _In_ PPH_NF_ICON Icon,
    _Out_ PVOID *NewIconOrBitmap,
    _Out_ PULONG Flags,
    _Out_ PPH_STRING *NewText,
    _In_opt_ PVOID Context
    )
{
    ULONG width, height;
    HBITMAP bitmap;
    PVOID bits;
    HDC hdc;
    HBITMAP oldBitmap;

    *NewIconOrBitmap = NULL;
    *Flags = 0;
    *NewText = NULL;

    Icon->Pointers->BeginBitmap(&width, &height, &bitmap, &bits, &hdc, &oldBitmap);
    if (!bitmap || !bits)
        return;

    // This stuff is copied from CpuUsageIcon.cs (PH 1.x).
    {
        PH_GRAPH_STYLE_COLORS colors;
        COLORREF kColor;
        COLORREF uColor;
        COLORREF kbColor;
        COLORREF ubColor;
        FLOAT k = PhCpuKernelUsage;
        FLOAT u = PhCpuUserUsage;
        LONG kl = (LONG)(k * height);
        LONG ul = (LONG)(u * height);
        RECT rect;
        HBRUSH dcBrush;
        HPEN dcPen;
        POINT points[2];

        PhGsGetStyleColors(PhGraphSurfaceIcon, &colors);
        kColor = PhGsDeriveIconColor(PhCsColorCpuKernel, colors.BackColor, colors.TransparentBack);
        uColor = PhGsDeriveIconColor(PhCsColorCpuUser, colors.BackColor, colors.TransparentBack);
        kbColor = PhGsDeriveFillColor(kColor, colors.BackColor, colors.TransparentBack);
        ubColor = PhGsDeriveFillColor(uColor, colors.BackColor, colors.TransparentBack);

        dcBrush = PhStockDcBrush;
        dcPen = PhGetStockPen(DC_PEN);
        rect.left = 0;
        rect.top = 0;
        rect.right = width;
        rect.bottom = height;
        SetDCBrushColor(hdc, colors.BackColor);
        FillRect(hdc, &rect, dcBrush);

        // Draw the base line.
        if (kl + ul == 0)
        {
            SelectPen(hdc, dcPen);
            SetDCPenColor(hdc, uColor);
            points[0].x = 0;
            points[0].y = height - 1;
            points[1].x = width;
            points[1].y = height - 1;
            Polyline(hdc, points, 2);
        }
        else
        {
            rect.left = 0;
            rect.top = height - ul - kl;
            rect.right = width;
            rect.bottom = height - kl;
            SetDCBrushColor(hdc, ubColor);
            FillRect(hdc, &rect, dcBrush);

            points[0].x = 0;
            points[0].y = height - 1 - ul - kl;
            if (points[0].y < 0) points[0].y = 0;
            points[1].x = width;
            points[1].y = points[0].y;
            SelectPen(hdc, dcPen);
            SetDCPenColor(hdc, uColor);
            Polyline(hdc, points, 2);

            if (kl != 0)
            {
                rect.left = 0;
                rect.top = height - kl;
                rect.right = width;
                rect.bottom = height;
                SetDCBrushColor(hdc, kbColor);
                FillRect(hdc, &rect, dcBrush);

                points[0].x = 0;
                points[0].y = height - 1 - kl;
                if (points[0].y < 0) points[0].y = 0;
                points[1].x = width;
                points[1].y = points[0].y;
                SelectPen(hdc, dcPen);
                SetDCPenColor(hdc, kColor);
                Polyline(hdc, points, 2);
            }
        }
        if (colors.TransparentBack)
        {
            PhBitmapSetAlpha(bits, width, height);
        }
    }

    SelectBitmap(hdc, oldBitmap);
    *NewIconOrBitmap = bitmap;
    *Flags = PH_NF_UPDATE_IS_BITMAP;

    *NewText = PhNfpFormatCpuTip(PhLocalizeString(L"CPU usage: "));
}

// Text icons

static BOOLEAN PhNfpIsTrayIconTransparent(
    VOID
    )
{
    PH_GRAPH_STYLE_COLORS colors;

    PhGsGetStyleColors(PhGraphSurfaceIcon, &colors);
    return colors.TransparentBack;
}

_Function_class_(PH_NF_ICON_UPDATE_CALLBACK)
VOID PhNfpCpuUsageTextIconUpdateCallback(
    _In_ PPH_NF_ICON Icon,
    _Out_ PVOID *NewIconOrBitmap,
    _Out_ PULONG Flags,
    _Out_ PPH_STRING *NewText,
    _In_opt_ PVOID Context
    )
{
    PH_FORMAT format;

    *NewText = PhNfpFormatCpuTip(PhLocalizeString(L"CPU usage: "));
    PhInitFormatF(&format, (PhCpuKernelUsage + PhCpuUserUsage) * 100.f, 0);
    *NewIconOrBitmap = PhNfDrawIconValue(Icon, PhCsColorCpuKernel, PhNfpIsTrayIconTransparent(), &format);
    *Flags = *NewIconOrBitmap ? PH_NF_UPDATE_IS_BITMAP : 0;
}

_Function_class_(PH_NF_ICON_UPDATE_CALLBACK)
VOID PhNfpIoUsageTextIconUpdateCallback(
    _In_ PPH_NF_ICON Icon,
    _Out_ PVOID *NewIconOrBitmap,
    _Out_ PULONG Flags,
    _Out_ PPH_STRING *NewText,
    _In_opt_ PVOID Context
    )
{
    PH_FORMAT format;
    static DOUBLE maxValue = 100000.0 * 1024;
    DOUBLE total = (DOUBLE)PhIoReadDelta.Delta + PhIoWriteDelta.Delta + PhIoOtherDelta.Delta;

    if (total > maxValue)
        maxValue = total;

    *NewText = PhNfpFormatIoTip();
    PhInitFormatF(&format, (FLOAT)(total / maxValue * 100), 0);
    *NewIconOrBitmap = PhNfDrawIconValue(Icon, PhCsColorIoReadOther, PhNfpIsTrayIconTransparent(), &format);
    *Flags = *NewIconOrBitmap ? PH_NF_UPDATE_IS_BITMAP : 0;
}

_Function_class_(PH_NF_ICON_UPDATE_CALLBACK)
VOID PhNfpCommitTextIconUpdateCallback(
    _In_ PPH_NF_ICON Icon,
    _Out_ PVOID *NewIconOrBitmap,
    _Out_ PULONG Flags,
    _Out_ PPH_STRING *NewText,
    _In_opt_ PVOID Context
    )
{
    PH_FORMAT format;
    FLOAT percent;

    *NewText = PhNfpFormatCommitTip(&percent);
    PhInitFormatF(&format, percent, 0);
    *NewIconOrBitmap = PhNfDrawIconValue(Icon, PhCsColorPrivate, PhNfpIsTrayIconTransparent(), &format);
    *Flags = *NewIconOrBitmap ? PH_NF_UPDATE_IS_BITMAP : 0;
}

_Function_class_(PH_NF_ICON_UPDATE_CALLBACK)
VOID PhNfpPhysicalUsageTextIconUpdateCallback(
    _In_ PPH_NF_ICON Icon,
    _Out_ PVOID *NewIconOrBitmap,
    _Out_ PULONG Flags,
    _Out_ PPH_STRING *NewText,
    _In_opt_ PVOID Context
    )
{
    PH_FORMAT format;
    FLOAT percent;

    *NewText = PhNfpFormatPhysicalTip(&percent);
    PhInitFormatF(&format, percent, 0);
    *NewIconOrBitmap = PhNfDrawIconValue(Icon, PhCsColorPhysical, PhNfpIsTrayIconTransparent(), &format);
    *Flags = *NewIconOrBitmap ? PH_NF_UPDATE_IS_BITMAP : 0;
}

_Success_(return)
BOOLEAN PhNfpGetShowMiniInfoSectionData(
    _In_ ULONG IconIndex,
    _In_ PPH_NF_ICON RegisteredIcon,
    _Out_ PPH_NF_MSG_SHOWMINIINFOSECTION_DATA Data
    )
{
    BOOLEAN showMiniInfo = FALSE;

    if (RegisteredIcon && RegisteredIcon->MessageCallback)
    {
        Data->SectionName = NULL;

        if (!FlagOn(RegisteredIcon->Flags, PH_NF_ICON_NOSHOW_MINIINFO))
        {
            if (RegisteredIcon->MessageCallback)
            {
                RegisteredIcon->MessageCallback(
                    RegisteredIcon,
                    (ULONG_PTR)Data,
                    MAKELPARAM(PH_NF_MSG_SHOWMINIINFOSECTION, 0),
                    RegisteredIcon->Context
                    );
            }

            showMiniInfo = TRUE;
        }
    }
    else
    {
        showMiniInfo = TRUE;

        switch (IconIndex)
        {
        case PH_TRAY_ICON_ID_CPU_HISTORY:
        case PH_TRAY_ICON_ID_CPU_USAGE:
        case PH_TRAY_ICON_ID_CPU_TEXT:
        case PH_TRAY_ICON_ID_PLAIN_ICON:
            Data->SectionName = L"CPU";
            break;
        case PH_TRAY_ICON_ID_IO_HISTORY:
        case PH_TRAY_ICON_ID_IO_TEXT:
            Data->SectionName = L"I/O";
            break;
        case PH_TRAY_ICON_ID_COMMIT_HISTORY:
        case PH_TRAY_ICON_ID_COMMIT_TEXT:
            Data->SectionName = L"Commit charge";
            break;
        case PH_TRAY_ICON_ID_PHYSICAL_HISTORY:
        case PH_TRAY_ICON_ID_PHYSICAL_TEXT:
            Data->SectionName = L"Physical memory";
            break;
        default:
            showMiniInfo = FALSE;
            break;
        }
    }

    return showMiniInfo;
}

VOID PhNfpIconClickActivateTimerProc(
    _In_ HWND WindowHandle,
    _In_ UINT uMsg,
    _In_ UINT_PTR idEvent,
    _In_ ULONG dwTime
    )
{
    PhPinMiniInformation(MiniInfoActivePinType, 1, 0,
        PH_MINIINFO_ACTIVATE_WINDOW | PH_MINIINFO_DONT_CHANGE_SECTION_IF_PINNED,
        IconClickShowMiniInfoSectionData.SectionName, &IconClickLocation);
    PhKillTimer(PhMainWndHandle, TIMER_ICON_CLICK_ACTIVATE);
}

VOID PhNfpDisableHover(
    VOID
    )
{
    IconDisableHover = TRUE;
    PhSetTimer(PhMainWndHandle, TIMER_ICON_RESTORE_HOVER, NFP_ICON_RESTORE_HOVER_DELAY, PhNfpIconRestoreHoverTimerProc);
}

VOID PhNfpIconRestoreHoverTimerProc(
    _In_ HWND WindowHandle,
    _In_ UINT uMsg,
    _In_ UINT_PTR idEvent,
    _In_ ULONG dwTime
    )
{
    IconDisableHover = FALSE;
    PhKillTimer(PhMainWndHandle, TIMER_ICON_RESTORE_HOVER);
}

VOID PhNfpIconDisablePopupHoverWin11Workaround(
    VOID
    )
{
    if (WindowsVersion >= WINDOWS_11_22H2)
    {
        PopupIconIndex = ULONG_MAX;
        PopupRegisteredIcon = NULL;

        PhKillTimer(PhMainWndHandle, TIMER_ICON_POPUPOPEN);
    }
}

VOID PhNfpIconShowPopupHoverTimerProc(
    _In_ HWND WindowHandle,
    _In_ UINT uMsg,
    _In_ UINT_PTR idEvent,
    _In_ ULONG dwTime
    )
{
    PH_NF_MSG_SHOWMINIINFOSECTION_DATA showMiniInfoSectionData;
    POINT location;
    ULONG iconIndex = PopupIconIndex;
    PPH_NF_ICON registeredIcon = PopupRegisteredIcon;

    UNREFERENCED_PARAMETER(WindowHandle);
    UNREFERENCED_PARAMETER(uMsg);
    UNREFERENCED_PARAMETER(idEvent);
    UNREFERENCED_PARAMETER(dwTime);

    // Consume this hover before calling plugins. A repeating timer would reset the user's section.
    PhNfpIconDisablePopupHoverWin11Workaround();

    if (
        PhNfMiniInfoEnabled && !IconDisableHover &&
        iconIndex != ULONG_MAX && registeredIcon &&
        PhNfpGetShowMiniInfoSectionData(iconIndex, registeredIcon, &showMiniInfoSectionData)
        )
    {
        PhGetCursorPos(&location);
        PhPinMiniInformation(MiniInfoIconPinType, 1, 0, PH_MINIINFO_DONT_CHANGE_SECTION_IF_PINNED,
            PhNfpGetMiniInfoInitialSectionName(registeredIcon, showMiniInfoSectionData.SectionName), &location);
    }
}
