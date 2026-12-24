/*
 * Copyright (c) 2026 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     dmex    2026
 *
 */

#include "updater.h"

#define UPDATER_TOAST_APP_ID L"SystemInformer"
#define UPDATER_TOAST_TAG    L"SI.Updater"
#define UPDATER_TOAST_GROUP  L"SI.Updater"

#define UPDATER_TOAST_ACTION_DOWNLOAD L"download"
#define UPDATER_TOAST_ACTION_INSTALL  L"install"

typedef struct _UPDATER_TOAST_CONTEXT
{
    PPH_UPDATER_CONTEXT UpdaterContext;
    PPH_TOAST Toast;
    ULONG64 LastProgress;
    BOOLEAN Hide;
} UPDATER_TOAST_CONTEXT, *PUPDATER_TOAST_CONTEXT;

static PH_QUEUED_LOCK UpdaterToastLock = PH_QUEUED_LOCK_INIT;
static PUPDATER_TOAST_CONTEXT UpdaterProgressToast = NULL;
static PUPDATER_TOAST_CONTEXT UpdaterAvailableToast = NULL;
static PUPDATER_TOAST_CONTEXT UpdaterReadyToInstallToast = NULL;

_Function_class_(PH_TYPE_DELETE_PROCEDURE)
static VOID NTAPI UpdaterDeleteToast(
    _In_ PVOID Object,
    _In_ ULONG Flags
    )
{
    PUPDATER_TOAST_CONTEXT entry = Object;

    if (entry->Toast)
    {
        if (entry->Hide)
            PhHideToast(entry->Toast);
        PhReleaseToast(entry->Toast);
    }

    PhDereferenceObject(entry->UpdaterContext);
}

// Transfer the slot's reference to exactly one callback or cleanup path.
// Never hold the slot lock across a synchronous call to the toast thread.
static PUPDATER_TOAST_CONTEXT UpdaterTakeToast(
    _Inout_ PUPDATER_TOAST_CONTEXT *Slot,
    _In_opt_ PUPDATER_TOAST_CONTEXT Expected,
    _In_ BOOLEAN Hide
    )
{
    PUPDATER_TOAST_CONTEXT entry = NULL;

    PhAcquireQueuedLockExclusive(&UpdaterToastLock);
    if (*Slot && (!Expected || *Slot == Expected))
    {
        entry = *Slot;
        *Slot = NULL;
        entry->Hide = Hide;
    }
    PhReleaseQueuedLockExclusive(&UpdaterToastLock);

    return entry;
}

static VOID UpdaterCloseToast(
    _Inout_ PUPDATER_TOAST_CONTEXT *Slot
    )
{
    PUPDATER_TOAST_CONTEXT entry = UpdaterTakeToast(Slot, NULL, TRUE);

    if (entry)
        PhDereferenceObject(entry);
}

static HRESULT UpdaterPublishToast(
    _In_ PPH_UPDATER_CONTEXT Context,
    _In_ PPH_STRING Xml,
    _Inout_ PUPDATER_TOAST_CONTEXT *Slot,
    _In_opt_ PPH_TOAST_CALLBACK2 Callback
    )
{
    static PH_INITONCE initOnce = PH_INITONCE_INIT;
    static PPH_OBJECT_TYPE toastType;
    static PH_STRINGREF appId = PH_STRINGREF_INIT(UPDATER_TOAST_APP_ID);
    static PH_STRINGREF availableTag = PH_STRINGREF_INIT(L"tag");
    static PH_STRINGREF availableGroup = PH_STRINGREF_INIT(L"group");
    static PH_STRINGREF tag = PH_STRINGREF_INIT(UPDATER_TOAST_TAG);
    static PH_STRINGREF group = PH_STRINGREF_INIT(UPDATER_TOAST_GROUP);
    BOOLEAN available = Slot == &UpdaterAvailableToast;
    PUPDATER_TOAST_CONTEXT entry;
    PUPDATER_TOAST_CONTEXT previous;
    PPH_TOAST toast = NULL;
    HRESULT result;

    if (PhBeginInitOnce(&initOnce))
    {
        toastType = PhCreateObjectType(L"UpdaterToast", 0, UpdaterDeleteToast);
        PhEndInitOnce(&initOnce);
    }

    entry = PhCreateObjectZero(sizeof(UPDATER_TOAST_CONTEXT), toastType);
    entry->UpdaterContext = PhReferenceObject(Context);

    // A callback can run before Show returns. Publish the slot first and
    // keep a separate reference until the returned handle has been stored.
    PhAcquireQueuedLockExclusive(&UpdaterToastLock);
    if (ReadBooleanAcquire(&UpdaterStopping))
    {
        PhReleaseQueuedLockExclusive(&UpdaterToastLock);
        PhDereferenceObject(entry);
        return E_ABORT;
    }

    previous = *Slot;
    *Slot = PhReferenceObject(entry);
    PhReleaseQueuedLockExclusive(&UpdaterToastLock);

    if (previous)
        PhDereferenceObject(previous);

    result = PhShowToastEx2(
        &appId,
        &Xml->sr,
        available ? &availableTag : &tag,
        available ? &availableGroup : &group,
        available ? 50000 : 0,
        Callback ? PhToastPriorityHigh : PhToastPriorityDefault,
        Callback,
        Callback ? entry : NULL,
        &toast
        );

    if (HR_SUCCESS(result))
    {
        PhAcquireQueuedLockExclusive(&UpdaterToastLock);
        entry->Toast = toast;
        PhReleaseQueuedLockExclusive(&UpdaterToastLock);
    }
    else
    {
        PUPDATER_TOAST_CONTEXT failed = UpdaterTakeToast(Slot, entry, FALSE);

        if (failed)
            PhDereferenceObject(failed);
    }

    PhDereferenceObject(entry);
    return result;
}

static BOOLEAN UpdaterToastActionMatches(
    _In_opt_ PCWSTR Arguments,
    _In_ PCWSTR Action
    )
{
    PH_STRINGREF arguments;

    if (!Arguments)
        return FALSE;

    PhInitializeStringRefLongHint(&arguments, Arguments);
    return PhFindStringInStringRefZ(&arguments, Action, TRUE) != SIZE_MAX;
}


_Function_class_(USER_THREAD_START_ROUTINE)
NTSTATUS NTAPI UpdaterToastDownloadThread(
    _In_ PVOID Parameter
    )
{
    PPH_UPDATER_CONTEXT updaterContext = Parameter;

    if (UpdaterShowProgressToast(updaterContext))
        return UpdateInstallerDownloadThreadStage1(updaterContext);

    updaterContext->ToastMode = FALSE;
    ShowUpdateDialog(updaterContext);
    return STATUS_SUCCESS;
}

VOID UpdaterLaunchInstaller(
    _In_ PPH_UPDATER_CONTEXT Context
    )
{
    // Launch the cached installer; mirrors the IDYES path in
    // FinalTaskDialogCallbackProc (page5.c). NULL parent because there is
    // no active dialog window in the toast flow.
    Context->ElevationRequired = !!UpdateCheckDirectoryElevationRequired();

#ifdef FORCE_ELEVATION_CHECK
    Context->ElevationRequired = TRUE;
#endif

    if (!NT_SUCCESS(UpdateShellExecute(Context, NULL)))
    {
        // Re-emit the ready-to-install toast on failure so the user can
        // try again. UpdateShellExecute already surfaces UAC errors.
    }
}

_Function_class_(USER_THREAD_START_ROUTINE)
NTSTATUS NTAPI UpdaterToastInstallThread(
    _In_ PVOID Parameter
    )
{
    PPH_UPDATER_CONTEXT updaterContext = (PPH_UPDATER_CONTEXT)Parameter;

    UpdaterLaunchInstaller(updaterContext);

    PhDereferenceObject(updaterContext);
    return STATUS_SUCCESS;
}

VOID UpdaterUpdateProgressToast(
    _In_ PPH_UPDATER_CONTEXT Context,
    _In_opt_ PCWSTR StatusText
    )
{
    PPH_STRING valueString = NULL;
    PPH_STRING statusString = NULL;
    double value;
    ULONG64 total;
    ULONG64 downloaded;
    ULONG64 bitsPerSecond;
    PUPDATER_TOAST_CONTEXT entry;
    ULONG64 now;

    if (!Context->ToastMode)
        return;

    // Coalesce progress from all download backends. Explicit status
    // transitions (including finalization) always go through immediately.
    now = NtGetTickCount64();
    PhAcquireQueuedLockExclusive(&UpdaterToastLock);
    entry = UpdaterProgressToast;
    if (!entry || !entry->Toast || entry->UpdaterContext != Context ||
        (!StatusText && entry->LastProgress && now - entry->LastProgress < 250))
    {
        PhReleaseQueuedLockExclusive(&UpdaterToastLock);
        return;
    }

    entry->LastProgress = now;
    PhReferenceObject(entry);
    PhReleaseQueuedLockExclusive(&UpdaterToastLock);

    total = (ULONG64)InterlockedCompareExchange64(&Context->ProgressTotal, 0, 0);
    downloaded = (ULONG64)InterlockedCompareExchange64(&Context->ProgressDownloaded, 0, 0);
    bitsPerSecond = (ULONG64)InterlockedCompareExchange64(&Context->ProgressBitsPerSecond, 0, 0);

    if (total)
        value = (double)downloaded / (double)total;
    else
        value = 0.0;

    if (Context->ProgressFinalizing && value >= 1.0)
        value = 0.9999;

    if (!StatusText)
    {
        PPH_STRING speedString;

        speedString = PhFormatSize(bitsPerSecond, ULONG_MAX);
        statusString = PhFormatString(PhLocalizeString(L"Speed: %s/s"), PhGetStringOrEmpty(speedString));
        if (speedString)
            PhDereferenceObject(speedString);
    }

    if (total)
    {
        PPH_STRING downloadedString;
        PPH_STRING totalString;
        ULONG64 percent;

        percent = 0;
        PhMultiplyDivide128(downloaded, 100, total, 0, &percent);
        downloadedString = PhFormatSize(downloaded, ULONG_MAX);
        totalString = PhFormatSize(total, ULONG_MAX);

        if (!downloadedString || !totalString)
        {
            if (downloadedString)
                PhDereferenceObject(downloadedString);
            if (totalString)
                PhDereferenceObject(totalString);
            goto CleanupExit;
        }

        valueString = PhFormatString(
            PhLocalizeString(L"%s of %s (%I64u%%)"),
            PhGetStringOrEmpty(downloadedString),
            PhGetStringOrEmpty(totalString),
            percent
            );
        PhDereferenceObject(downloadedString);
        PhDereferenceObject(totalString);
    }
    else
    {
        valueString = PhCreateString(L"Downloaded: ~ of ~");
    }

    if (!valueString || (!StatusText && !statusString))
        goto CleanupExit;

    PhUpdateToastProgress(
        entry->Toast,
        value,
        PhGetString(valueString),
        StatusText ? StatusText : PhGetString(statusString),
        NULL
        );

CleanupExit:
    PhDereferenceObject(entry);
    if (valueString)
        PhDereferenceObject(valueString);
    if (statusString)
        PhDereferenceObject(statusString);
}

VOID UpdaterHideActiveToasts(
    VOID
    )
{
    UpdaterCloseToast(&UpdaterAvailableToast);
    UpdaterCloseToast(&UpdaterProgressToast);
    UpdaterCloseToast(&UpdaterReadyToInstallToast);
}

_Function_class_(PH_TOAST_CALLBACK2)
static VOID NTAPI UpdaterAvailableToastCallback(
    _In_ HRESULT Result,
    _In_ PH_TOAST_REASON Reason,
    _In_opt_ PCWSTR Arguments,
    _In_ PVOID Context
    )
{
    PUPDATER_TOAST_CONTEXT entry = UpdaterTakeToast(&UpdaterAvailableToast, Context, FALSE);

    if (!entry)
        return;

    if (Reason == PhToastReasonAction && !ReadBooleanAcquire(&UpdaterStopping))
    {
        BOOLEAN download = UpdaterToastActionMatches(Arguments, UPDATER_TOAST_ACTION_DOWNLOAD);

        if (download || !Arguments || !Arguments[0])
        {
            PPH_UPDATER_CONTEXT updater = PhReferenceObject(entry->UpdaterContext);

            if (!download || !NT_SUCCESS(PhCreateThread2(UpdaterToastDownloadThread, updater)))
            {
                updater->ToastMode = FALSE;
                ShowUpdateDialog(updater);
            }
        }
    }

    PhDereferenceObject(entry);
}

_Function_class_(PH_TOAST_CALLBACK2)
static VOID NTAPI UpdaterReadyToInstallToastCallback(
    _In_ HRESULT Result,
    _In_ PH_TOAST_REASON Reason,
    _In_opt_ PCWSTR Arguments,
    _In_ PVOID Context
    )
{
    PUPDATER_TOAST_CONTEXT entry = UpdaterTakeToast(&UpdaterReadyToInstallToast, Context, FALSE);

    if (!entry)
        return;

    if (Reason == PhToastReasonAction && !ReadBooleanAcquire(&UpdaterStopping) &&
        (!Arguments || !Arguments[0] || UpdaterToastActionMatches(Arguments, UPDATER_TOAST_ACTION_INSTALL)))
    {
        PPH_UPDATER_CONTEXT updater = PhReferenceObject(entry->UpdaterContext);

        if (!NT_SUCCESS(PhCreateThread2(UpdaterToastInstallThread, updater)))
        {
            UpdaterLaunchInstaller(updater);
            PhDereferenceObject(updater);
        }
    }

    PhDereferenceObject(entry);
}

// Format translated human text before XML escaping. Action identifiers and
// progress binding keys belong to the toast protocol and stay in the templates.
static PPH_STRING UpdaterToastFormatText(
    _In_ _Printf_format_string_ PCWSTR EnglishFormat,
    ...
    )
{
    va_list args;
    PPH_STRING text;
    PPH_STRING escaped;

    va_start(args, EnglishFormat);
    text = PhFormatString_V(PhLocalizeString(EnglishFormat), args);
    va_end(args);

    if (!text)
        return PhReferenceEmptyString();

    escaped = PhEscapeStringForXml(text->Buffer);
    PhDereferenceObject(text);
    return escaped ? escaped : PhReferenceEmptyString();
}

BOOLEAN UpdaterShowAvailableToast(
    _In_ PPH_UPDATER_CONTEXT Context
    )
{
    PPH_STRING titleEsc;
    PPH_STRING bodyEsc;
    PPH_STRING actionEsc;
    PPH_STRING xml;
    HRESULT result;

    titleEsc = UpdaterToastFormatText(L"System Informer - Update Available");
    bodyEsc = UpdaterToastFormatText(L"Version %s (download %s)",
        PhGetStringOrEmpty(Context->Version), PhGetStringOrEmpty(Context->SetupFileLength));
    actionEsc = UpdaterToastFormatText(L"Download");

    xml = PhFormatString(
        L"<toast launch=\"\" duration=\"long\">"
        L"<visual><binding template=\"ToastGeneric\">"
        L"<text>%s</text>"
        L"<text>%s</text>"
        L"</binding></visual>"
        L"<actions>"
        L"<action content=\"%s\" arguments=\"" UPDATER_TOAST_ACTION_DOWNLOAD L"\" activationType=\"foreground\"/>"
        L"</actions>"
        L"</toast>",
        titleEsc->Buffer,
        bodyEsc->Buffer,
        actionEsc->Buffer
        );

    PhDereferenceObject(titleEsc);
    PhDereferenceObject(bodyEsc);
    PhDereferenceObject(actionEsc);

    if (!xml)
    {
        return FALSE;
    }

    result = UpdaterPublishToast(Context, xml, &UpdaterAvailableToast, UpdaterAvailableToastCallback);
    PhDereferenceObject(xml);

    return HR_SUCCESS(result);
}

BOOLEAN UpdaterShowProgressToast(
    _In_ PPH_UPDATER_CONTEXT Context
    )
{
    PPH_STRING bodyEsc;
    PPH_STRING closeEsc;
    PPH_STRING xml;
    HRESULT result;

    bodyEsc = UpdaterToastFormatText(L"Downloading System Informer %s", PhGetStringOrEmpty(Context->Version));
    closeEsc = UpdaterToastFormatText(L"Close");

    xml = PhFormatString(
        L"<toast launch=\"\" duration=\"long\">"
        L"<visual><binding template=\"ToastGeneric\">"
        L"<text>%s</text>"
        L"<progress title=\"\" status=\"{progressStatus}\" "
        L"value=\"{progressValue}\" valueStringOverride=\"{progressValueString}\"/>"
        L"</binding></visual>"
        L"<actions>"
        L"<action content=\"%s\" arguments=\"dismiss\" activationType=\"system\"/>"
        L"</actions>"
        L"</toast>",
        bodyEsc->Buffer,
        closeEsc->Buffer
        );

    PhDereferenceObject(bodyEsc);
    PhDereferenceObject(closeEsc);

    if (!xml)
    {
        return FALSE;
    }

    UpdaterCloseToast(&UpdaterReadyToInstallToast);
    result = UpdaterPublishToast(Context, xml, &UpdaterProgressToast, NULL);
    PhDereferenceObject(xml);
    if (HR_FAILED(result))
        return FALSE;

    Context->ToastMode = TRUE;
    UpdaterUpdateProgressToast(Context, PhLocalizeString(L"Starting download..."));
    return TRUE;
}

BOOLEAN UpdaterShowReadyToInstallToast(
    _In_ PPH_UPDATER_CONTEXT Context
    )
{
    PPH_STRING versionEsc;
    PPH_STRING bodyEsc;
    PPH_STRING installEsc;
    PPH_STRING cancelEsc;
    PPH_STRING xml;
    HRESULT result;

    versionEsc = PhEscapeStringForXml(PhGetStringOrEmpty(Context->Version));

    bodyEsc = UpdaterToastFormatText(L"Update successfully downloaded and verified.");
    installEsc = UpdaterToastFormatText(L"Install");
    cancelEsc = UpdaterToastFormatText(L"Cancel");

    xml = PhFormatString(
        L"<toast launch=\"\" scenario=\"reminder\">"
        L"<visual><binding template=\"ToastGeneric\">"
        L"<text>System Informer %s</text>"
        L"<text>%s</text>"
        L"</binding></visual>"
        L"<actions>"
        L"<action content=\"%s\" arguments=\"" UPDATER_TOAST_ACTION_INSTALL L"\" activationType=\"foreground\"/>"
        L"<action content=\"%s\" arguments=\"dismiss\" activationType=\"system\"/>"
        L"</actions>"
        L"</toast>",
        PhGetStringOrEmpty(versionEsc),
        bodyEsc->Buffer,
        installEsc->Buffer,
        cancelEsc->Buffer
        );

    PhDereferenceObject(bodyEsc);
    PhDereferenceObject(installEsc);
    PhDereferenceObject(cancelEsc);

    if (!xml)
    {
        if (versionEsc) PhDereferenceObject(versionEsc);
        return FALSE;
    }

    UpdaterCloseToast(&UpdaterProgressToast);
    result = UpdaterPublishToast(Context, xml, &UpdaterReadyToInstallToast, UpdaterReadyToInstallToastCallback);
    PhDereferenceObject(xml);
    if (versionEsc) PhDereferenceObject(versionEsc);

    return HR_SUCCESS(result);
}

BOOLEAN UpdaterShowFailedToast(
    _In_ PPH_UPDATER_CONTEXT Context,
    _In_ BOOLEAN HashFailed,
    _In_ BOOLEAN SignatureFailed
    )
{
    PPH_STRING errorEsc = NULL;
    PPH_STRING titleEsc;
    PPH_STRING xml;
    PH_STRINGREF appIdSr;
    PH_STRINGREF xmlSr;
    PH_STRINGREF tagSr;
    PH_STRINGREF groupSr;
    PCWSTR errorText;
    HRESULT result;

    if (ReadBooleanAcquire(&UpdaterStopping))
        return FALSE;

    UpdaterCloseToast(&UpdaterAvailableToast);

    if (SignatureFailed)
    {
        errorEsc = UpdaterToastFormatText(L"Signature check failed.");
        errorText = errorEsc->Buffer;
    }
    else if (HashFailed)
    {
        errorEsc = UpdaterToastFormatText(L"Hash check failed.");
        errorText = errorEsc->Buffer;
    }
    else if (Context->UpdateStatus)
    {
        PPH_STRING statusMessage;

        if (statusMessage = PhHttpGetErrorMessage(Context->UpdateStatus))
        {
            errorEsc = PhEscapeStringForXml(PhGetString(statusMessage));
            PhDereferenceObject(statusMessage);
            errorText = PhGetStringOrEmpty(errorEsc);
        }
        else if (statusMessage = PhGetStatusMessage(Context->UpdateStatus, 0))
        {
            errorEsc = PhEscapeStringForXml(PhGetString(statusMessage));
            PhDereferenceObject(statusMessage);
            errorText = PhGetStringOrEmpty(errorEsc);
        }
        else
        {
            errorEsc = UpdaterToastFormatText(L"Click Check for updates to try again.");
            errorText = errorEsc->Buffer;
        }
    }
    else
    {
        errorEsc = UpdaterToastFormatText(L"Click Check for updates to try again.");
        errorText = errorEsc->Buffer;
    }

    titleEsc = UpdaterToastFormatText(L"System Informer update failed");

    xml = PhFormatString(
        L"<toast launch=\"\" duration=\"long\">"
        L"<visual><binding template=\"ToastGeneric\">"
        L"<text>%s</text>"
        L"<text>%s</text>"
        L"</binding></visual>"
        L"</toast>",
        titleEsc->Buffer,
        errorText
        );

    PhDereferenceObject(titleEsc);

    if (!xml)
    {
        if (errorEsc)
            PhDereferenceObject(errorEsc);

        return FALSE;
    }

    PhInitializeStringRefLongHint(&appIdSr, UPDATER_TOAST_APP_ID);
    PhInitializeStringRefLongHint(&tagSr, UPDATER_TOAST_TAG);
    PhInitializeStringRefLongHint(&groupSr, UPDATER_TOAST_GROUP);
    xmlSr = xml->sr;

    UpdaterCloseToast(&UpdaterProgressToast);

    result = PhShowToastEx2(
        &appIdSr,
        &xmlSr,
        &tagSr,
        &groupSr,
        0,
        PhToastPriorityHigh,
        NULL,
        NULL,
        NULL
        );

    PhDereferenceObject(xml);
    if (errorEsc)
        PhDereferenceObject(errorEsc);

    return HR_SUCCESS(result);
}
