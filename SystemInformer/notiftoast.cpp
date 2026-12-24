/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     jxy-s   2021
 *
 */

#include <phapp.h>
#include <utility>
#include <mapldr.h>
#include <appresolver.h>

#include <mainwnd.h>
#include <notifico.h>
#include <notiftoast.h>

#include <wrl.h>
#include <roapi.h>
#include <windows.foundation.h>
#include <windows.ui.core.h>

#include <atomic>
#include <memory>
#include <ntstrsafe.h>

#ifndef RETURN_IF_FAILED
#define RETURN_IF_FAILED(_HR_) do { const auto __hr = _HR_; if (HR_FAILED(__hr)) { return __hr; }} while (false)
#endif

using namespace Microsoft::WRL;
using namespace Microsoft::WRL::Wrappers;
using namespace ABI::Windows::Foundation;
using namespace ABI::Windows::Foundation::Collections;
using namespace ABI::Windows::UI::Notifications;
using namespace ABI::Windows::Data::Xml::Dom;

namespace PH
{
    enum ToastNotificationPriority
    {
        ToastNotificationPriority_Default = 0,
        ToastNotificationPriority_High = 1
    };

    MIDL_INTERFACE("15154935-28ea-4727-88e9-c58680e2d118")
    IToastNotification4 : public IInspectable
    {
    public:
        virtual HRESULT STDMETHODCALLTYPE get_Data(
            _COM_Outptr_ IInspectable** Value
            ) = 0;

        virtual HRESULT STDMETHODCALLTYPE put_Data(
            _In_ IInspectable* Value
            ) = 0;

        virtual HRESULT STDMETHODCALLTYPE get_Priority(
            _Out_ ToastNotificationPriority* Value
            ) = 0;

        virtual HRESULT STDMETHODCALLTYPE put_Priority(
            _In_ ToastNotificationPriority Value
            ) = 0;
    };

    template <typename I, size_t t_SizeDestName, size_t t_SizeDestClass>
    _Must_inspect_result_
    HRESULT RoGetActivationFactory(
        _In_ wchar_t const (&DllName)[t_SizeDestName],
        _In_ wchar_t const (&ActivatableClassId)[t_SizeDestClass],
        _COM_Outptr_ I** Interface
        )
    {
        HRESULT hr = PhGetActivationFactory(
                                      DllName,
                                      ActivatableClassId,
                                      __uuidof(I),
                                      reinterpret_cast<void**>(Interface)
                                      );
        if (HR_FAILED(hr))
        {
            *Interface = nullptr;
        }
        return hr;
    }

}

// Toast callbacks run on one STA thread. Only hold the lock while handing
// work to the pump or returning a result. COM calls can re-enter this code.
typedef _Function_class_(PH_TOAST_INVOKE_ROUTINE)
HRESULT NTAPI PH_TOAST_INVOKE_ROUTINE(
    _In_opt_ PVOID Context
    );
typedef PH_TOAST_INVOKE_ROUTINE* PPH_TOAST_INVOKE_ROUTINE;

typedef struct _PH_TOAST_INVOKE_WORK
{
    LIST_ENTRY ListEntry;
    PPH_TOAST_INVOKE_ROUTINE Routine;
    PVOID Context;
    PH_CONDITION Completed;
    BOOLEAN Done;
    HRESULT Result;
} PH_TOAST_INVOKE_WORK, *PPH_TOAST_INVOKE_WORK;

static PH_QUEUED_LOCK PhpToastLock = PH_QUEUED_LOCK_INIT;
static RTL_STATIC_LIST_HEAD(PhpToastInvokeQueue);
static HANDLE PhpToastWake = nullptr;
static HANDLE PhpToastThreadId = nullptr;
static BOOLEAN PhpToastStopping = FALSE;

static DWORD PhpExpireToastNotifications(BOOLEAN Shutdown);

_Function_class_(USER_THREAD_START_ROUTINE)
static NTSTATUS NTAPI PhpToastPumpThread(
    _In_opt_ PVOID Parameter
    )
{
    HANDLE wake = Parameter;
    MSG message;

    PhSetThreadName(NtCurrentThread(), L"ToastPumpThread");

    // PhCreateThread2 already initializes COM in an STA. The event also
    // covers requests queued before this thread has created a message queue.
    PhAcquireQueuedLockExclusive(&PhpToastLock);
    PhpToastThreadId = NtCurrentThreadId();
    PhReleaseQueuedLockExclusive(&PhpToastLock);

    for (;;)
    {
        DWORD timeout = PhpExpireToastNotifications(FALSE);
        DWORD status = MsgWaitForMultipleObjectsEx(1, &wake, timeout, QS_ALLINPUT, MWMO_INPUTAVAILABLE);

        if (status == WAIT_FAILED)
            break;

        if (status == WAIT_OBJECT_0)
        {
            PhAcquireQueuedLockExclusive(&PhpToastLock);
            // Limit this batch to callers already queued, so a busy source
            // cannot starve activation and dismissal messages on this STA.
            PLIST_ENTRY last = PhpToastInvokeQueue.Blink;
            while (!IsListEmpty(&PhpToastInvokeQueue))
            {
                PLIST_ENTRY entry = RemoveHeadList(&PhpToastInvokeQueue);
                auto work = CONTAINING_RECORD(entry, PH_TOAST_INVOKE_WORK, ListEntry);

                PhReleaseQueuedLockExclusive(&PhpToastLock);
                HRESULT result = work->Routine(work->Context);
                PhAcquireQueuedLockExclusive(&PhpToastLock);

                work->Result = result;
                work->Done = TRUE;
                PhPulseCondition(&work->Completed);
                if (entry == last)
                    break;
            }
            BOOLEAN stopping = PhpToastStopping && IsListEmpty(&PhpToastInvokeQueue);
            if (!IsListEmpty(&PhpToastInvokeQueue))
                NtSetEvent(wake, nullptr);
            PhReleaseQueuedLockExclusive(&PhpToastLock);

            if (stopping)
                break;
        }

        while (PeekMessage(&message, nullptr, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_QUIT)
                goto CleanupExit;

            TranslateMessage(&message);
            DispatchMessage(&message);
        }
    }

CleanupExit:
    PhpExpireToastNotifications(TRUE);
    PhAcquireQueuedLockExclusive(&PhpToastLock);
    PhpToastThreadId = nullptr;
    PhpToastWake = nullptr;

    // A failed wait must never strand a caller with a queued stack frame.
    while (!IsListEmpty(&PhpToastInvokeQueue))
    {
        PLIST_ENTRY entry = RemoveHeadList(&PhpToastInvokeQueue);
        auto work = CONTAINING_RECORD(entry, PH_TOAST_INVOKE_WORK, ListEntry);

        work->Result = E_FAIL;
        work->Done = TRUE;
        PhPulseCondition(&work->Completed);
    }
    PhReleaseQueuedLockExclusive(&PhpToastLock);
    NtClose(wake);
    return STATUS_SUCCESS;
}

static HRESULT PhpToastThreadInvoke(
    _In_ PPH_TOAST_INVOKE_ROUTINE Routine,
    _In_opt_ PVOID Context
    )
{
    PH_TOAST_INVOKE_WORK work{};

    PhAcquireQueuedLockExclusive(&PhpToastLock);

    if (NtCurrentThreadId() == PhpToastThreadId)
    {
        PhReleaseQueuedLockExclusive(&PhpToastLock);
        return Routine(Context);
    }

    if (PhpToastStopping)
    {
        PhReleaseQueuedLockExclusive(&PhpToastLock);
        return E_FAIL;
    }

    if (!PhpToastWake)
    {
        HANDLE wake;
        NTSTATUS status = PhCreateEvent(&wake, EVENT_ALL_ACCESS, SynchronizationEvent, FALSE);

        if (NT_SUCCESS(status))
        {
            status = PhCreateThread2(PhpToastPumpThread, wake);
            if (NT_SUCCESS(status))
                PhpToastWake = wake;
            else
                NtClose(wake);
        }

        if (!NT_SUCCESS(status))
        {
            PhReleaseQueuedLockExclusive(&PhpToastLock);
            return HRESULT_FROM_NT(status);
        }
    }

    work.Routine = Routine;
    work.Context = Context;
    PhInitializeCondition(&work.Completed);

    if (IsListEmpty(&PhpToastInvokeQueue))
        NtSetEvent(PhpToastWake, nullptr);
    InsertTailList(&PhpToastInvokeQueue, &work.ListEntry);

    while (!work.Done)
        PhWaitForCondition(&work.Completed, &PhpToastLock, nullptr);

    PhReleaseQueuedLockExclusive(&PhpToastLock);
    return work.Result;
}

VOID NTAPI PhUninitializeToastRuntime()
{
    PhAcquireQueuedLockExclusive(&PhpToastLock);
    PhpToastStopping = TRUE;
    if (PhpToastWake)
        NtSetEvent(PhpToastWake, nullptr);
    PhReleaseQueuedLockExclusive(&PhpToastLock);
}

namespace PH
{
    using IToastActivatedHandler2 = ITypedEventHandler<ToastNotification*, IInspectable*>;
    using IToastDismissedHandler2 = ITypedEventHandler<ToastNotification*, ToastDismissedEventArgs*>;
    using IToastFailedHandler2 = ITypedEventHandler<ToastNotification*, ToastFailedEventArgs*>;

    class ToastEventHandlerV2;

    // Legacy callers receive no handle. Keep the notification alive on the
    // STA until its first event or expiration, even when Show drops its refs.
    struct PendingToast
    {
        LIST_ENTRY Link;
        ULONGLONG Expires;
        ComPtr<IToastNotifier> Notifier;
        ComPtr<IToastNotification> Toast;
        ComPtr<ToastEventHandlerV2> Handler;
    };

    static RTL_STATIC_LIST_HEAD(PendingToasts);

    // A legacy notification completes on the first event. Action-aware
    // notifications can still be dismissed after the user presses a button.
    class ToastEventHandlerV2 final : public RuntimeClass<RuntimeClassFlags<ClassicCom>,
                                                  IToastActivatedHandler2,
                                                  IToastDismissedHandler2,
                                                  IToastFailedHandler2>
    {
    public:

        HRESULT RuntimeClassInitialize(
            PPH_TOAST_CALLBACK2 ToastCallback,
            PPH_TOAST_CALLBACK SingleCallback,
            PVOID Context
            )
        {
            m_ToastCallback = ToastCallback;
            m_SingleCallback = SingleCallback;
            m_Context = Context;
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE Invoke(
            _In_ IToastNotification* Sender,
            _In_ IInspectable* Args
            ) override;

        HRESULT STDMETHODCALLTYPE Invoke(
            _In_ IToastNotification* Sender,
            _In_ IToastDismissedEventArgs* Args
            ) override;

        HRESULT STDMETHODCALLTYPE Invoke(
            _In_ IToastNotification* Sender,
            _In_ IToastFailedEventArgs* Args
            ) override;

        void SetActivatedToken(const EventRegistrationToken& Token)
        {
            m_ActivatedToken = Token;
        }
        void SetDismissedToken(const EventRegistrationToken& Token)
        {
            m_DismissedToken = Token;
        }
        void SetFailedToken(const EventRegistrationToken& Token)
        {
            m_FailedToken = Token;
        }

        void Retain(IToastNotifier* Notifier, IToastNotification* Toast, ULONG Timeout)
        {
            if (m_Unhooked.load())
                return;

            auto pending = std::make_unique<PendingToast>();
            pending->Expires = Timeout ? NtGetTickCount64() + Timeout : MAXULONGLONG;
            pending->Notifier = Notifier;
            pending->Toast = Toast;
            pending->Handler = this;
            // Most toasts have the same duration and append at the tail.
            auto previous = PendingToasts.Blink;
            while (previous != &PendingToasts &&
                CONTAINING_RECORD(previous, PendingToast, Link)->Expires > pending->Expires)
            {
                previous = previous->Blink;
            }

            InsertHeadList(previous, &pending->Link);
            m_Pending = pending.release();
        }

        void Expire(bool Shutdown)
        {
            ComPtr<ToastEventHandlerV2> keepAlive(this);

            if (Shutdown)
                UnhookAll(m_Pending->Toast.Get());
            else
                Complete(m_Pending->Toast.Get(), S_OK, PhToastReasonTimedOut);
        }

        bool UnhookAll(IToastNotification* Sender)
        {
            if (m_Unhooked.exchange(true))
                return false;

            std::unique_ptr<PendingToast> pending(m_Pending);
            if (pending)
            {
                m_Pending = nullptr;
                RemoveEntryList(&pending->Link);
            }

            Sender->remove_Dismissed(m_DismissedToken);
            Sender->remove_Activated(m_ActivatedToken);
            Sender->remove_Failed(m_FailedToken);
            return true;
        }

    private:
        void Complete(IToastNotification* Sender, HRESULT Result, PH_TOAST_REASON Reason)
        {
            // A callback may free its context and release the toast. Detach
            // before entering user code, and ignore any already posted event.
            ComPtr<ToastEventHandlerV2> keepAlive(this);
            if (!UnhookAll(Sender))
                return;

            if (m_SingleCallback)
                m_SingleCallback(Result, Reason, m_Context);
            else
                m_ToastCallback(Result, Reason, nullptr, m_Context);
        }

        PendingToast* m_Pending{ nullptr };
        PPH_TOAST_CALLBACK m_SingleCallback{ nullptr };
        PPH_TOAST_CALLBACK2 m_ToastCallback{ nullptr };
        PVOID m_Context{ nullptr };

        EventRegistrationToken m_ActivatedToken{};
        EventRegistrationToken m_DismissedToken{};
        EventRegistrationToken m_FailedToken{};

        std::atomic<bool> m_Unhooked{ false };
    };

    class ToastV2
    {
    public:
        ComPtr<IToastNotifier> Notifier;
        ComPtr<IToastNotification> Toast;
        ComPtr<ToastEventHandlerV2> Handler;
        PPH_STRING Tag{ nullptr };
        PPH_STRING Group{ nullptr };
        std::atomic<unsigned int> Sequence{ 1 };

        ~ToastV2()
        {
            PhClearReference((PVOID*)&Tag);
            PhClearReference((PVOID*)&Group);
        }
    };
}

// Only the toast STA touches this list. Re-read its head after each callback
// because user code can re-enter the apartment and change the list.
static DWORD PhpExpireToastNotifications(BOOLEAN Shutdown)
{
    while (!IsListEmpty(&PH::PendingToasts))
    {
        auto pending = CONTAINING_RECORD(PH::PendingToasts.Flink, PH::PendingToast, Link);

        if (!Shutdown)
        {
            if (pending->Expires == MAXULONGLONG)
                break;

            ULONGLONG now = NtGetTickCount64();
            if (pending->Expires > now)
            {
                auto delay = pending->Expires - now;
                return delay < INFINITE ? static_cast<DWORD>(delay) : INFINITE - 1;
            }
        }

        pending->Handler->Expire(!!Shutdown);
    }

    return INFINITE;
}

static VOID PhpLogToastNotifierSetting(
    _In_ IToastNotifier* Notifier
    )
{
    NotificationSetting setting;

    if (SUCCEEDED(Notifier->get_Setting(&setting)))
    {
        if (setting != NotificationSetting_Enabled)
        {
            dprintf(
                "Toast: notifier setting is not enabled (%lu)\n",
                (ULONG)setting
                );
        }
    }
}

_Must_inspect_result_
static HRESULT PhpCreateToastNotifierWithFallback(
    _In_ IToastNotificationManagerStatics* Manager,
    _In_ PPH_STRINGREF ApplicationId,
    _COM_Outptr_ IToastNotifier** Notifier
    )
{
    HSTRING_REFERENCE appIdRef;
    HRESULT status;

    *Notifier = nullptr;

    status = PhCreateWindowsRuntimeStringRef(ApplicationId, &appIdRef);
    if (HR_SUCCESS(status))
    {
        status = Manager->CreateToastNotifierWithId(HSTRING_FROM_STRING(appIdRef), Notifier);
        if (HR_SUCCESS(status))
            return status;
    }

    {
        PPH_STRING resolvedAppId = NULL;

        if (SUCCEEDED(PhAppResolverGetAppIdForProcess(NtCurrentProcessId(), &resolvedAppId)) &&
            !PhIsNullOrEmptyString(resolvedAppId))
        {
            HSTRING_REFERENCE resolvedAppIdRef;
            PH_STRINGREF resolvedAppIdSr;
            HRESULT fallbackStatus;

            resolvedAppIdSr = resolvedAppId->sr;

            fallbackStatus = PhCreateWindowsRuntimeStringRef(&resolvedAppIdSr, &resolvedAppIdRef);
            if (HR_SUCCESS(fallbackStatus))
            {
                fallbackStatus = Manager->CreateToastNotifierWithId(HSTRING_FROM_STRING(resolvedAppIdRef), Notifier);

                if (HR_SUCCESS(fallbackStatus))
                {
                    dprintf(
                        "Toast: fallback AppUserModelID '%ls' used (requested '%.*ls')\n",
                        resolvedAppId->Buffer,
                        (int)(ApplicationId->Length / sizeof(WCHAR)),
                        ApplicationId->Buffer
                        );
                    PhDereferenceObject(resolvedAppId);
                    return fallbackStatus;
                }
            }
        }

        PhClearReference(&resolvedAppId);
    }

    return status;
}

HRESULT STDMETHODCALLTYPE PH::ToastEventHandlerV2::Invoke(
    _In_ IToastNotification* Sender,
    _In_ IInspectable* Args
    )
{
    if (m_Unhooked.load())
        return S_OK;

    if (m_SingleCallback)
    {
        Complete(Sender, S_OK, PhToastReasonActivated);
        return S_OK;
    }

    ComPtr<ToastEventHandlerV2> keepAlive(this);

    PCWSTR arguments = nullptr;
    HSTRING argsHandle = nullptr;
    ComPtr<IToastActivatedEventArgs> activatedArgs;

    if (Args && SUCCEEDED(Args->QueryInterface(IID_PPV_ARGS(&activatedArgs))))
    {
        if (SUCCEEDED(activatedArgs->get_Arguments(&argsHandle)) && argsHandle)
        {
            arguments = PhGetWindowsRuntimeStringBuffer(argsHandle, nullptr);
        }
    }

    // QueryInterface/get_Arguments can re-enter this STA.
    if (!m_Unhooked.load())
        m_ToastCallback(S_OK, PhToastReasonAction, arguments, m_Context);

    if (argsHandle)
    {
        PhDeleteWindowsRuntimeString(argsHandle);
    }

    // Activated is NOT terminal for v2 -- progress/multi-event toasts may
    // still receive Dismissed after a button press. Cleanup occurs on
    // Dismissed/Failed or on explicit PhReleaseToast.
    return S_OK;
}

HRESULT STDMETHODCALLTYPE PH::ToastEventHandlerV2::Invoke(
    _In_ IToastNotification* Sender,
    _In_ IToastDismissedEventArgs* Args
    )
{
    PH_TOAST_REASON phReason = PhToastReasonUnknown;
    ToastDismissalReason reason;
    HRESULT result;

    result = Args->get_Reason(&reason);

    if (HR_SUCCESS(result))
    {
        switch (reason)
        {
        case ToastDismissalReason_UserCanceled:
            phReason = PhToastReasonUserCanceled;
            break;
        case ToastDismissalReason_ApplicationHidden:
            phReason = PhToastReasonApplicationHidden;
            break;
        case ToastDismissalReason_TimedOut:
            phReason = PhToastReasonTimedOut;
            break;
        }
    }

    Complete(Sender, result, phReason);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE PH::ToastEventHandlerV2::Invoke(
    _In_ IToastNotification* Sender,
    _In_ IToastFailedEventArgs* Args
    )
{
    HRESULT err;
    HRESULT hr = Args->get_ErrorCode(&err);
    if (HR_FAILED(hr))
    {
        err = hr;
    }

    Complete(Sender, err, PhToastReasonError);
    return S_OK;
}

PPH_STRING PhEscapeStringForXml(
    _In_opt_ PCWSTR Input
    )
{
    if (!Input)
        return nullptr;

    static const WCHAR specialChars[] = { L'&', L'<', L'>', L'"', L'\'' };

    PH_STRING_BUILDER sb;
    PhInitializeStringBuilder(&sb, 64);

    SIZE_T length = PhCountStringZ((PWSTR)Input);
    SIZE_T pos = 0;

    while (std::cmp_less(pos, length))
    {
        // Emit the literal run up to the next character that needs escaping in
        // one block instead of appending character-by-character.
        SIZE_T runLength = PhFindFirstOfCharsW(&Input[pos], length - pos, specialChars, RTL_NUMBER_OF(specialChars));

        if (std::cmp_not_equal(runLength, 0))
            PhAppendStringBuilderEx(&sb, (PWCHAR)&Input[pos], runLength * sizeof(WCHAR));

        pos += runLength;

        if (std::cmp_greater_equal(pos, length))
            break;

        switch (Input[pos])
        {
        case L'&':  PhAppendStringBuilder2(&sb, L"&amp;"); break;
        case L'<':  PhAppendStringBuilder2(&sb, L"&lt;"); break;
        case L'>':  PhAppendStringBuilder2(&sb, L"&gt;"); break;
        case L'"':  PhAppendStringBuilder2(&sb, L"&quot;"); break;
        case L'\'': PhAppendStringBuilder2(&sb, L"&apos;"); break;
        }

        pos++;
    }

    return PhFinalStringBuilderString(&sb);
}

typedef struct _PH_SHOW_TOAST_EX2_PARAMS
{
    PPH_STRINGREF ApplicationId;
    PPH_STRINGREF ToastXml;
    PPH_STRINGREF Tag;
    PPH_STRINGREF Group;
    ULONG TimeoutMilliseconds;
    PH_TOAST_PRIORITY Priority;
    PPH_TOAST_CALLBACK2 ToastCallback;
    PPH_TOAST_CALLBACK SingleCallback;
    PVOID Context;
    PPH_TOAST* OutToast;
} PH_SHOW_TOAST_EX2_PARAMS, *PPH_SHOW_TOAST_EX2_PARAMS;

// Runs on the toast pump thread. All COM objects in the PH::ToastV2 handle are
// created here so they live on (and are released on) the pump thread apartment.
static HRESULT NTAPI PhpShowToastEx2Worker(
    _In_opt_ PVOID Parameter
    )
{
    PPH_SHOW_TOAST_EX2_PARAMS params = (PPH_SHOW_TOAST_EX2_PARAMS)Parameter;
    PPH_STRINGREF ApplicationId = params->ApplicationId;
    PPH_STRINGREF ToastXml = params->ToastXml;
    PPH_STRINGREF Tag = params->Tag;
    PPH_STRINGREF Group = params->Group;
    ULONG TimeoutMilliseconds = params->TimeoutMilliseconds;
    PH_TOAST_PRIORITY Priority = params->Priority;
    PPH_TOAST_CALLBACK2 ToastCallback = params->ToastCallback;
    PVOID Context = params->Context;
    PPH_TOAST* OutToast = params->OutToast;

    HSTRING_REFERENCE stringToastXmlRef;

    ComPtr<IToastNotificationManagerStatics> manager;
    RETURN_IF_FAILED(PH::RoGetActivationFactory<IToastNotificationManagerStatics>(
        L"WpnApps.dll",
        L"Windows.UI.Notifications.ToastNotificationManager",
        &manager));

    ComPtr<IToastNotificationFactory> factory;
    RETURN_IF_FAILED(PH::RoGetActivationFactory<IToastNotificationFactory>(
        L"WpnApps.dll",
        L"Windows.UI.Notifications.ToastNotification",
        &factory));

    ComPtr<IToastNotifier> notifier;
    RETURN_IF_FAILED(PhpCreateToastNotifierWithFallback(manager.Get(), ApplicationId, &notifier));
    if (!params->SingleCallback)
        PhpLogToastNotifierSetting(notifier.Get());

    ComPtr<IXmlDocument> xmlDocument;
    RETURN_IF_FAILED(manager->GetTemplateContent(
        ToastTemplateType::ToastTemplateType_ToastImageAndText02,
        &xmlDocument));

    ComPtr<IXmlDocumentIO> xmlIo;
    RETURN_IF_FAILED(xmlDocument.As(&xmlIo));

    RETURN_IF_FAILED(PhCreateWindowsRuntimeStringRef(ToastXml, &stringToastXmlRef));
    RETURN_IF_FAILED(xmlIo->LoadXml(HSTRING_FROM_STRING(stringToastXmlRef)));

    ComPtr<IToastNotification> toast;
    RETURN_IF_FAILED(factory->CreateToastNotification(xmlDocument.Get(), &toast));

    // Priority
    if (Priority == PhToastPriorityHigh)
    {
        ComPtr<PH::IToastNotification4> toast4;
        HRESULT status = toast.As(&toast4);
        if (std::cmp_not_equal(status, E_NOINTERFACE))
        {
            RETURN_IF_FAILED(status);
            RETURN_IF_FAILED(toast4->put_Priority(PH::ToastNotificationPriority_High));
        }
    }

    // Only progress toasts need tag/group support.
    ComPtr<IToastNotification2> toast2;
    if ((Tag || Group) && SUCCEEDED(toast.As(&toast2)))
    {
        if (Tag && Tag->Length)
        {
            HSTRING_REFERENCE tagRef;
            if (SUCCEEDED(PhCreateWindowsRuntimeStringRef(Tag, &tagRef)))
                toast2->put_Tag(HSTRING_FROM_STRING(tagRef));
        }
        if (Group && Group->Length)
        {
            HSTRING_REFERENCE groupRef;
            if (SUCCEEDED(PhCreateWindowsRuntimeStringRef(Group, &groupRef)))
                toast2->put_Group(HSTRING_FROM_STRING(groupRef));
        }
    }

    // Expiration (timeout)
    if (std::cmp_greater(TimeoutMilliseconds, 0))
    {
        ComPtr<IPropertyValueStatics> propertyStats;
        RETURN_IF_FAILED(PH::RoGetActivationFactory<IPropertyValueStatics>(
            L"WinTypes.dll",
            L"Windows.Foundation.PropertyValue",
            &propertyStats));

        LARGE_INTEGER sysTime;
        PhQuerySystemTime(&sysTime);
        sysTime.QuadPart += UInt32x32To64(TimeoutMilliseconds, PH_TIMEOUT_MS);

        DateTime time;
        time.UniversalTime = sysTime.QuadPart;

        ComPtr<IInspectable> inspectable;
        RETURN_IF_FAILED(propertyStats->CreateDateTime(time, &inspectable));

        ComPtr<IReference<DateTime>> dateTime;
        RETURN_IF_FAILED(inspectable.As(&dateTime));

        RETURN_IF_FAILED(toast->put_ExpirationTime(dateTime.Get()));
    }

    ComPtr<PH::ToastEventHandlerV2> callbacks;
    if (ToastCallback || params->SingleCallback)
    {
        ComPtr<PH::IToastActivatedHandler2> activatedNotif;
        ComPtr<PH::IToastDismissedHandler2> dismissedNotif;
        ComPtr<PH::IToastFailedHandler2> failedNotif;

        RETURN_IF_FAILED(MakeAndInitialize<PH::ToastEventHandlerV2>(
            &callbacks, ToastCallback, params->SingleCallback, Context));

        RETURN_IF_FAILED(callbacks.As(&activatedNotif));
        RETURN_IF_FAILED(callbacks.As(&dismissedNotif));
        RETURN_IF_FAILED(callbacks.As(&failedNotif));

        EventRegistrationToken token;
        RETURN_IF_FAILED(toast->add_Activated(activatedNotif.Get(), &token));
        callbacks->SetActivatedToken(token);
        RETURN_IF_FAILED(toast->add_Dismissed(dismissedNotif.Get(), &token));
        callbacks->SetDismissedToken(token);
        RETURN_IF_FAILED(toast->add_Failed(failedNotif.Get(), &token));
        callbacks->SetFailedToken(token);
    }

    HRESULT result = notifier->Show(toast.Get());
    if (FAILED(result))
    {
        // A synchronous completion has already transferred the callback context.
        if (callbacks && !callbacks->UnhookAll(toast.Get()) && params->SingleCallback)
            return S_OK;
        return result;
    }

    if (params->SingleCallback)
        callbacks->Retain(notifier.Get(), toast.Get(), TimeoutMilliseconds);

    if (OutToast)
    {
        auto entry = std::make_unique<PH::ToastV2>();
        entry->Notifier = notifier;
        entry->Toast = toast;
        entry->Handler = callbacks;
        if (Tag && Tag->Length) entry->Tag = PhCreateString2(Tag);
        if (Group && Group->Length) entry->Group = PhCreateString2(Group);
        *OutToast = reinterpret_cast<PPH_TOAST>(entry.release());
    }

    return S_OK;
}

_Must_inspect_result_
HRESULT NTAPI PhShowToastStringRef(
    _In_ PPH_STRINGREF ApplicationId,
    _In_ PPH_STRINGREF ToastXml,
    _In_opt_ ULONG TimeoutMilliseconds,
    _In_opt_ PPH_TOAST_CALLBACK ToastCallback,
    _In_opt_ PVOID Context
    )
{
    PH_SHOW_TOAST_EX2_PARAMS params{};

    params.ApplicationId = ApplicationId;
    params.ToastXml = ToastXml;
    params.TimeoutMilliseconds = TimeoutMilliseconds;
    params.Priority = PhToastPriorityDefault;
    params.SingleCallback = ToastCallback;
    params.Context = Context;

    return PhpToastThreadInvoke(PhpShowToastEx2Worker, &params);
}

_Must_inspect_result_
HRESULT PhShowToastEx2(
    _In_ PPH_STRINGREF ApplicationId,
    _In_ PPH_STRINGREF ToastXml,
    _In_opt_ PPH_STRINGREF Tag,
    _In_opt_ PPH_STRINGREF Group,
    _In_opt_ ULONG TimeoutMilliseconds,
    _In_opt_ PH_TOAST_PRIORITY Priority,
    _In_opt_ PPH_TOAST_CALLBACK2 ToastCallback,
    _In_opt_ PVOID Context,
    _Outptr_opt_result_maybenull_ PPH_TOAST* OutToast
    )
{
    PH_SHOW_TOAST_EX2_PARAMS params{};

    if (OutToast) *OutToast = nullptr;

    params.ApplicationId = ApplicationId;
    params.ToastXml = ToastXml;
    params.Tag = Tag;
    params.Group = Group;
    params.TimeoutMilliseconds = TimeoutMilliseconds;
    params.Priority = Priority;
    params.ToastCallback = ToastCallback;
    params.Context = Context;
    params.OutToast = OutToast;

    // Marshal the COM work onto the pump thread; callbacks are delivered there.
    return PhpToastThreadInvoke(PhpShowToastEx2Worker, &params);
}

typedef struct _PH_UPDATE_TOAST_PROGRESS_PARAMS
{
    PPH_TOAST Toast;
    double Value;
    PCWSTR String;
    PCWSTR Status;
    PCWSTR Title;
} PH_UPDATE_TOAST_PROGRESS_PARAMS, *PPH_UPDATE_TOAST_PROGRESS_PARAMS;

// Runs on the toast pump thread (same apartment that owns the toast ComPtrs).
static HRESULT NTAPI PhpUpdateToastProgressWorker(
    _In_opt_ PVOID Parameter
    )
{
    PPH_UPDATE_TOAST_PROGRESS_PARAMS params = (PPH_UPDATE_TOAST_PROGRESS_PARAMS)Parameter;
    PPH_TOAST Toast = params->Toast;
    double Value = params->Value;
    PCWSTR String = params->String;
    PCWSTR Status = params->Status;
    PCWSTR Title = params->Title;

    if (!Toast)
        return E_INVALIDARG;

    auto entry = reinterpret_cast<PH::ToastV2*>(Toast);

    if (!entry->Notifier)
        return E_NOT_VALID_STATE;

    ComPtr<IToastNotifier2> notifier2;
    RETURN_IF_FAILED(entry->Notifier.As(&notifier2));

    // Build NotificationData via the runtime factory.
    ComPtr<INotificationDataFactory> dataFactory;
    RETURN_IF_FAILED(PH::RoGetActivationFactory<INotificationDataFactory>(
        L"WpnApps.dll",
        L"Windows.UI.Notifications.NotificationData",
        &dataFactory));

    ComPtr<INotificationData> data;
    RETURN_IF_FAILED(dataFactory->CreateNotificationDataWithValues(nullptr, &data));

    //{
    //    ComPtr<IActivationFactory> activationFactory;
    //    RETURN_IF_FAILED(PH::RoGetActivationFactory<IActivationFactory>(
    //        L"WpnApps.dll",
    //        L"Windows.UI.Notifications.NotificationData",
    //        &activationFactory));

    //    ComPtr<IInspectable> inspectable;
    //    RETURN_IF_FAILED(activationFactory->ActivateInstance(&inspectable));

    //    ComPtr<INotificationData> data;
    //    RETURN_IF_FAILED(inspectable.As(&data));
    //}



    ComPtr<IMap<HSTRING, HSTRING>> values;
    RETURN_IF_FAILED(data->get_Values(&values));

    auto insertValue = [&](PCWSTR key, PCWSTR value) -> HRESULT
    {
        if (!value) return S_OK;
        HSTRING_REFERENCE keyRef, valRef;
        PH_STRINGREF keySr, valSr;
        PhInitializeStringRefLongHint(&keySr, key);
        PhInitializeStringRefLongHint(&valSr, value);
        RETURN_IF_FAILED(PhCreateWindowsRuntimeStringRef(&keySr, &keyRef));
        RETURN_IF_FAILED(PhCreateWindowsRuntimeStringRef(&valSr, &valRef));
        boolean replaced;
        return values->Insert(HSTRING_FROM_STRING(keyRef), HSTRING_FROM_STRING(valRef), &replaced);
    };

    // Format the numeric progress value.
    WCHAR valueBuffer[32];
    if (Value < 0.0) Value = 0.0;
    if (Value > 1.0) Value = 1.0;
    RtlStringCchPrintf(valueBuffer, RTL_NUMBER_OF(valueBuffer), L"%.4f", Value);

    RETURN_IF_FAILED(insertValue(L"progressValue", valueBuffer));
    RETURN_IF_FAILED(insertValue(L"progressValueString", String));
    RETURN_IF_FAILED(insertValue(L"progressStatus", Status));
    RETURN_IF_FAILED(insertValue(L"progressTitle", Title));

    // Monotonically increasing sequence number (0 means "always overwrite").
    unsigned int seq = entry->Sequence.fetch_add(1) + 1;
    RETURN_IF_FAILED(data->put_SequenceNumber(seq));

    // Address by Tag (+ optional Group)
    HSTRING_REFERENCE tagRef{};
    HSTRING_REFERENCE groupRef{};
    HSTRING tagHandle = nullptr;
    HSTRING groupHandle = nullptr;

    if (entry->Tag)
    {
        PhCreateWindowsRuntimeStringRef(&entry->Tag->sr, &tagRef);
        tagHandle = HSTRING_FROM_STRING(tagRef);
    }
    if (entry->Group)
    {
        PhCreateWindowsRuntimeStringRef(&entry->Group->sr, &groupRef);
        groupHandle = HSTRING_FROM_STRING(groupRef);
    }

    NotificationUpdateResult updateResult;
    HRESULT hr;

    if (groupHandle)
    {
        hr = notifier2->UpdateWithTagAndGroup(data.Get(), tagHandle, groupHandle, &updateResult);
    }
    else
    {
        hr = notifier2->UpdateWithTag(data.Get(), tagHandle, &updateResult);
    }
    return hr;
}

EXTERN_C
HRESULT PhUpdateToastProgress(
    _In_ PPH_TOAST Toast,
    _In_ double Value,
    _In_opt_ PCWSTR String,
    _In_opt_ PCWSTR Status,
    _In_opt_ PCWSTR Title
    )
{
    PH_UPDATE_TOAST_PROGRESS_PARAMS params;

    params.Toast = Toast;
    params.Value = Value;
    params.String = String;
    params.Status = Status;
    params.Title = Title;

    return PhpToastThreadInvoke(PhpUpdateToastProgressWorker, &params);
}

static HRESULT NTAPI PhpHideToastWorker(
    _In_opt_ PVOID Parameter
    )
{
    const auto entry = static_cast<PH::ToastV2*>(Parameter);

    if (entry->Notifier && entry->Toast)
        entry->Notifier->Hide(entry->Toast.Get());

    return S_OK;
}

VOID PhHideToast(
    _In_opt_ PPH_TOAST Toast
    )
{
    if (!Toast)
        return;

    PhpToastThreadInvoke(PhpHideToastWorker, Toast);
}

static HRESULT NTAPI PhpReleaseToastWorker(
    _In_opt_ PVOID Parameter
    )
{
    const auto entry = static_cast<PH::ToastV2*>(Parameter);

    if (entry->Handler && entry->Toast)
    {
        entry->Handler->UnhookAll(entry->Toast.Get());
    }

    // ComPtrs are released here on the pump thread apartment.
    delete entry;

    return S_OK;
}

VOID PhReleaseToast(
    _In_opt_ PPH_TOAST Toast
    )
{
    if (!Toast)
        return;

    PhpToastThreadInvoke(PhpReleaseToastWorker, Toast);
}
