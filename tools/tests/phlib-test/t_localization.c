/* Exercise the actual phlib implementation, not a Python translation mock. */
#include "tests.h"
#include <guisup.h>
#include <settings.h>
#include <phafd.h>
#include <hndlinfo.h>
#include <kphapi.h>
#include <emenu.h>
#include <secedit.h>
#include <shobjidl.h>
#include <commdlg.h>
#include <localizationp.h>
#include <process.h>
#include "../../../SystemInformer/include/uipresentation.h"
#include "../../../SystemInformer/include/memlistcommandp.h"
#include "../../../SystemInformer/include/alpcstatep.h"
#include "../../../SystemInformer/include/ksisup.h"
#include "../../../SystemInformer/include/sysinfopanelp.h"
#include "../../../SystemInformer/include/statpriorityp.h"


// Private factory used only to exercise the real filter/lifetime code with a
// retaining COM test double. No shell window is created or shown.
PVOID PhpCreateFileDialog(BOOLEAN Save, OPENFILENAME *OpenFileName, IFileDialog *FileDialog);
// Pure captured-data formatter; no live process/thread query in these fixtures.
PPH_STRING NTAPI PhpFormatClientIdName(PCLIENT_ID ClientId, PCPH_STRINGREF ProcessName,
    PCPH_STRINGREF ThreadName, BOOLEAN ProcessTerminated, BOOLEAN ThreadTerminated, BOOLEAN ForDisplay);

typedef struct _PHP_TEST_DISPLAY_CACHE
{
    PHP_DISPLAY_NAME_CACHE Cache;
    volatile LONG Stop;
    volatile LONG Reads;
    HANDLE Ready;
} PHP_TEST_DISPLAY_CACHE;

static unsigned __stdcall PhpTestDisplayCacheReader(PVOID Context)
{
    PHP_TEST_DISPLAY_CACHE *test = Context;
    while (!InterlockedCompareExchange(&test->Stop, 0, 0))
    {
        PPH_STRING raw;
        PPH_STRING display;
        PhpReferenceDisplayNameCache(&test->Cache, &raw, &display);
        assert((raw == NULL) == (display == NULL));
        if (raw)
        {
            if (PhEqualString2(raw, L"Raw A", FALSE))
                assert(PhEqualString2(display, L"\x663e\x793a A", FALSE));
            else
            {
                assert(PhEqualString2(raw, L"Raw B", FALSE));
                assert(PhEqualString2(display, L"\x663e\x793a B", FALSE));
            }
        }
        PhClearReference(&raw);
        PhClearReference(&display);
        if (InterlockedIncrement(&test->Reads) == 1)
            SetEvent(test->Ready);
    }
    return 0;
}

typedef struct _PH_TEST_FILE_DIALOG
{
    IFileDialog Interface;
    const COMDLG_FILTERSPEC *Types;
    UINT Count;
    BOOLEAN Reject;
    BOOLEAN Released;
} PH_TEST_FILE_DIALOG, *PPH_TEST_FILE_DIALOG;

static HRESULT STDMETHODCALLTYPE PhpTestSetFileTypes(IFileDialog *This, UINT Count, const COMDLG_FILTERSPEC *Types)
{
    PPH_TEST_FILE_DIALOG dialog = (PPH_TEST_FILE_DIALOG)This;
    if (dialog->Reject)
        return E_FAIL;
    dialog->Types = Types;
    dialog->Count = Count;
    return S_OK;
}

static ULONG STDMETHODCALLTYPE PhpTestReleaseFileDialog(IFileDialog *This)
{
    PPH_TEST_FILE_DIALOG dialog = (PPH_TEST_FILE_DIALOG)This;
    assert(dialog->Count == 1);
    assert(wcscmp(dialog->Types[0].pszSpec, L"*.txt") == 0);
    dialog->Released = TRUE;
    return 0;
}


PPH_STRING NTAPI PhpFormatAlpcName(HANDLE OwnerProcessId,
    PKPH_ALPC_COMMUNICATION_INFORMATION Communication, PCPH_STRINGREF PartnerName,
    PCPH_STRINGREF PartnerDisplayName, PCUNICODE_STRING ConnectionPort, PPH_STRING *DisplayName);

static VOID PhpTestAlpcCapturedNames(VOID)
{
    ULONG languages[] = { PH_LANGUAGE_ENGLISH, PH_LANGUAGE_CHINESE_SIMPLIFIED };
    PCWSTR states[] = { L"", L"Refused ", L"Closed ", L"Disconnected ", L"Pending " };
    PCWSTR chineseStates[] = { L"", L"已拒绝 ", L"已关闭 ", L"已断开 ", L"等待中 " };
    WCHAR rawPartner[] = L"Client: Primary on Terminated";
    WCHAR port[] = L"Server: on Primary";
    PH_STRINGREF partner = { sizeof(rawPartner) - sizeof(WCHAR), rawPartner };
    PH_STRINGREF partnerDisplay = PH_STRINGREF_INIT(L"paired display name");
    UNICODE_STRING portName = { sizeof(port) - sizeof(WCHAR), sizeof(port) - sizeof(WCHAR), port };
    // Intentionally remove terminators: every captured name is length bounded.
    rawPartner[RTL_NUMBER_OF(rawPartner) - 1] = L'!';
    port[RTL_NUMBER_OF(port) - 1] = L'!';

    for (ULONG lang = 0; lang < RTL_NUMBER_OF(languages); lang++)
    {
        PhInitializeLocalization(languages[lang]);
        for (ULONG server = 0; server < 2; server++)
        {
            for (ULONG state = 0; state < 6; state++)
            {
                for (ULONG withPort = 0; withPort < 2; withPort++)
                {
                    KPH_ALPC_COMMUNICATION_INFORMATION info = { 0 };
                    PPH_STRING raw, display, expectedRaw, expectedDisplay;
                    PCWSTR role = server ? L"Server: " : L"Client: ";
                    PCWSTR stateText = state == 5 ? (server ? L" Connection from " : L"Connection to ") : states[state];
                    if (server) info.ServerCommunicationPort.OwnerProcessId = ULongToHandle(1);
                    else info.ClientCommunicationPort.OwnerProcessId = ULongToHandle(1);
                    // Preserve the upstream shared refusal flag for both roles.
                    if (state == 1) info.ClientCommunicationPort.ConnectionRefused = TRUE;
                    if (server)
                    {
                        if (state == 2) info.ServerCommunicationPort.Closed = TRUE;
                        if (state == 3) info.ServerCommunicationPort.Disconnected = TRUE;
                        if (state == 4) info.ServerCommunicationPort.ConnectionPending = TRUE;
                        if (state == 5) info.ClientCommunicationPort.OwnerProcessId = ULongToHandle(2);
                    }
                    else
                    {
                        if (state == 2) info.ClientCommunicationPort.Closed = TRUE;
                        if (state == 3) info.ClientCommunicationPort.Disconnected = TRUE;
                        if (state == 4) info.ClientCommunicationPort.ConnectionPending = TRUE;
                        if (state == 5) info.ServerCommunicationPort.OwnerProcessId = ULongToHandle(2);
                    }
                    raw = PhpFormatAlpcName(ULongToHandle(1), &info, state == 5 ? &partner : NULL,
                        state == 5 ? &partnerDisplay : NULL, withPort ? &portName : NULL, &display);
                    expectedRaw = PhConcatStrings(5, role, stateText,
                        state == 5 ? L"Client: Primary on Terminated" : L"",
                        state == 5 && withPort ? L" on " : L"", withPort ? L"Server: on Primary" : L"");
                    // Independent literal oracle: lookup fallback must not validate itself.
                    PCWSTR displayRole = lang == 0 ? role : (server ? L"服务端：" : L"客户端：");
                    PCWSTR displayState = lang == 0 ? stateText :
                        (state == 5 ? (server ? L" 连接来自 " : L"连接至 ") : chineseStates[state]);
                    expectedDisplay = PhConcatStrings(5, displayRole, displayState,
                        state == 5 ? (lang == 0 ? L"Client: Primary on Terminated" : L"paired display name") : L"",
                        state == 5 && withPort ? (lang == 0 ? L" on " : L" 位于 ") : L"", withPort ? L"Server: on Primary" : L"");
                    assert(PhEqualString(raw, expectedRaw, FALSE));
                    assert(PhEqualString(display, expectedDisplay, FALSE));
                    PhDereferenceObject(raw); PhDereferenceObject(display);
                    PhDereferenceObject(expectedRaw); PhDereferenceObject(expectedDisplay);
                }
            }
        }
        for (ULONG connection = 0; connection < 2; connection++)
        {
            KPH_ALPC_COMMUNICATION_INFORMATION info = { 0 };
            PPH_STRING raw, display;
            if (connection) info.ConnectionPort.OwnerProcessId = ULongToHandle(1);
            raw = PhpFormatAlpcName(ULongToHandle(1), &info, NULL, NULL, NULL, &display);
            if (connection)
            {
                assert(PhEqualString2(raw, L"Connection: ", FALSE));
                assert(PhEqualString2(display, lang == 0 ? L"Connection: " : L"连接：", FALSE));
                PhDereferenceObject(raw); PhDereferenceObject(display);
            }
            else assert(raw == NULL && display == NULL);
        }
    }
    PhInitializeLocalization(PH_LANGUAGE_ENGLISH);
    puts("ALPC captured branches: client/server states, connection, paired names and counted ports passed.");
}

static ULONG PhpTestRawNameCalls;
static ULONG PhpTestPairedNameCalls;
static PPH_STRING NTAPI PhpTestRawClientName(PCLIENT_ID ClientId)
{
    PhpTestRawNameCalls++;
    return PhCreateString(L"Plugin original Client: Primary on Terminated");
}
static PPH_STRING NTAPI PhpTestPairedClientName(PCLIENT_ID ClientId, PPH_STRING *DisplayName)
{
    PhpTestPairedNameCalls++;
    *DisplayName = PhCreateString(L"Plugin display");
    return PhCreateString(L"Plugin original Client: Primary on Terminated");
}

static VOID PhpTestSharedDisplayNames(VOID)
{
    PCWSTR labels[] = { L"Client: ", L"Server: ", L"Connection: ",
        L"Connection to ", L" Connection from ", L"Refused ", L"Closed ",
        L"Disconnected ", L"Pending ", L" on ", L" (Primary)",
        L" (Impersonation)", L"Unnamed file: ", L"(No processes)" };
    // Counted, non-NUL data includes the very labels we must never translate.
    WCHAR captured[] = { L'o', L'n', L' ', L'P', L'r', L'i', L'm', L'a', L'r', L'y' };
    PH_STRINGREF data = { sizeof(captured), captured };
    PH_STRINGREF paired = PH_STRINGREF_INIT(L"paired client name");
    ULONG languages[] = { PH_LANGUAGE_ENGLISH, PH_LANGUAGE_CHINESE_SIMPLIFIED };
    HANDLE job, process, token;
    NTSTATUS status, subStatus;
    PPH_GET_CLIENT_ID_NAME oldCallback;

    for (ULONG lang = 0; lang < RTL_NUMBER_OF(languages); lang++)
    {
        PhInitializeLocalization(languages[lang]);
        for (ULONG i = 0; i < RTL_NUMBER_OF(labels); i++)
        {
            PH_FORMAT format[5];
            USHORT count = 0;
            ULONG mask = 0;
            PPH_STRING raw, display, expected, rawExpected;
            PhpInitDisplayNameLabel(format, &count, &mask, labels[i]);
            PhInitFormatSR(&format[count++], data);
            raw = PhpFormatDisplayName(format, count, mask, 0, ULONG_MAX, NULL, &display);
            rawExpected = PhFormat(format, count, 0);
            expected = PhConcatStrings2(PhLocalizeString(labels[i]), L"on Primary");
            assert(PhEqualString(raw, rawExpected, FALSE));
            assert(PhEqualString(display, expected, FALSE));
            PhDereferenceObject(raw); PhDereferenceObject(display);
            PhDereferenceObject(expected); PhDereferenceObject(rawExpected);

            raw = PhpFormatDisplayName(format, count, mask, 0, 1, &paired, &display);
            expected = PhConcatStrings2(PhLocalizeString(labels[i]),
                languages[lang] == PH_LANGUAGE_ENGLISH ? L"on Primary" : L"paired client name");
            assert(PhEqualString(display, expected, FALSE));
            PhDereferenceObject(raw); PhDereferenceObject(display); PhDereferenceObject(expected);
        }
    }

    // Real user-mode queries use handles owned by this test process. No driver
    // connection, system configuration, or foreign process mutation is needed.
    status = NtCreateJobObject(&job, JOB_OBJECT_QUERY, NULL);
    assert(NT_SUCCESS(status));
    status = NtDuplicateObject(NtCurrentProcess(), NtCurrentProcess(), NtCurrentProcess(),
        &process, PROCESS_QUERY_LIMITED_INFORMATION, 0, 0);
    assert(NT_SUCCESS(status));
    status = NtOpenProcessToken(NtCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, &token);
    assert(NT_SUCCESS(status));
    for (ULONG lang = 0; lang < RTL_NUMBER_OF(languages); lang++)
    {
        HANDLE handles[] = { job, process, token };
        PCWSTR types[] = { L"Job", L"Process", L"Token" };
        PhInitializeLocalization(languages[lang]);
        for (ULONG i = 0; i < RTL_NUMBER_OF(handles); i++)
        {
            PPH_STRING raw = NULL, display = NULL, oldRaw = NULL;
            ULONG type = PhGetObjectTypeNumberZ(types[i]);
            assert(type != ULONG_MAX);
            status = PhGetHandleInformationExWithDisplay(NtCurrentProcess(), handles[i], type,
                0, &subStatus, NULL, NULL, NULL, &raw, NULL, &display, NULL);
            if (!NT_SUCCESS(status) || !NT_SUCCESS(subStatus))
                fprintf(stderr, "Shared query %ls: status=0x%08lx substatus=0x%08lx\n", types[i], (ULONG)status, (ULONG)subStatus);
            assert(NT_SUCCESS(status) && NT_SUCCESS(subStatus));
            assert(raw && display);
            status = PhGetHandleInformation(NtCurrentProcess(), handles[i], type, NULL, NULL, NULL, &oldRaw);
            assert(NT_SUCCESS(status));
            assert(PhEqualString(raw, oldRaw, FALSE));
            if (languages[lang] == PH_LANGUAGE_ENGLISH)
                assert(PhEqualString(raw, display, FALSE));
            if (i == 0)
            {
                assert(PhEqualString2(raw, L"(No processes)", FALSE));
                assert(PhEqualString2(display, PhLocalizeString(L"(No processes)"), FALSE));
            }
            if (i == 2)
            {
                assert(PhEndsWithString2(raw, L" (Primary)", FALSE));
                assert(PhEndsWithString2(display, PhLocalizeString(L" (Primary)"), FALSE));
            }
            PhDereferenceObject(raw); PhDereferenceObject(display); PhDereferenceObject(oldRaw);
        }
    }

    // Unknown plugin callback: run it once and preserve its exact output.
    oldCallback = PhSetHandleClientIdFunction(PhpTestRawClientName);
    PhInitializeLocalization(PH_LANGUAGE_CHINESE_SIMPLIFIED);
    for (ULONG match = 0; match < 2; match++)
    {
        PPH_STRING raw = NULL, display = NULL;
        PH_HANDLE_NAME_DISPLAY_CALLBACKS callbacks = {
            match ? PhpTestRawClientName : PhStdGetClientIdName, PhpTestPairedClientName
        };
        PhpTestRawNameCalls = PhpTestPairedNameCalls = 0;
        status = PhGetHandleInformationExWithDisplay(NtCurrentProcess(), process,
            PhGetObjectTypeNumberZ(L"Process"), 0, &subStatus, NULL, NULL, NULL,
            &raw, NULL, &display, &callbacks);
        assert(NT_SUCCESS(status) && NT_SUCCESS(subStatus));
        assert(PhpTestRawNameCalls == (match ? 0 : 1));
        assert(PhpTestPairedNameCalls == (match ? 1 : 0));
        assert(PhEqualString2(raw, L"Plugin original Client: Primary on Terminated", FALSE));
        assert(PhEqualString2(display, match ? L"Plugin display" : L"Plugin original Client: Primary on Terminated", FALSE));
        PhDereferenceObject(raw); PhDereferenceObject(display);
    }
    PhSetHandleClientIdFunction(oldCallback);

    // Outputs on invalid/early exit cannot expose an uninitialized display ptr.
    {
        PPH_STRING display = (PPH_STRING)1;
        status = PhGetHandleInformationExWithDisplay(NULL, NULL, ULONG_MAX,
            0, NULL, NULL, NULL, NULL, NULL, NULL, &display, NULL);
        assert(status == STATUS_INVALID_HANDLE && display == NULL);
    }
    NtClose(job); NtClose(process); NtClose(token);
    PhInitializeLocalization(PH_LANGUAGE_ENGLISH);
    puts("Shared display names: captured labels, live Job/Process/Token, callback isolation passed.");
}


// Capture only the host wrappers' formatted text. No KSI connection or window.
static PPH_STRING PhpCapturedKsiTitle;
static PPH_STRING PhpCapturedKsiText;
PPH_STRING PhGetKsiMessage(NTSTATUS Status, BOOLEAN Force, PCWSTR Format, ...)
{
    PH_STRING_BUILDER builder;
    va_list args;
    PhInitializeStringBuilder(&builder, 32);
    va_start(args, Format);
    PhpAppendUiFormatV(&builder, Format, args);
    va_end(args);
    return PhFinalStringBuilderString(&builder);
}
VOID PhShowKsiMessage(HWND Window, PCWSTR Icon, PCWSTR Title, PCWSTR Format, ...)
{
    PH_STRING_BUILDER builder;
    va_list args;
    PhMoveReference(&PhpCapturedKsiTitle, PhCreateString(PhLocalizeString(Title)));
    PhInitializeStringBuilder(&builder, 32);
    va_start(args, Format);
    PhpAppendUiFormatV(&builder, Format, args);
    va_end(args);
    PhMoveReference(&PhpCapturedKsiText, PhFinalStringBuilderString(&builder));
}

static ULONG PhpMemoryMockCalls;
static PPH_MEMORY_LIST_COMMAND_CONTEXT PhpMemoryMockContext;
static VOID NTAPI PhpMemorySuccessMock(HWND Window, PPH_STRING *Message)
{
    PhpMemoryMockCalls++;
    *Message = PhCreateString(PhLocalizeString(L"Working sets emptied."));
}
static VOID NTAPI PhpMemoryFailureMock(HWND Window, PPH_STRING *Message)
{
    PhpMemoryMockCalls++;
    *Message = PhpFormatUiCommandStatus(L"Unable to empty working sets.", STATUS_ACCESS_DENIED);
}
static VOID NTAPI PhpMemoryCancelMock(HWND Window, PPH_STRING *Message)
{
    PhpMemorySuccessMock(Window, Message);
    InterlockedExchange(&PhpMemoryMockContext->Cancel, TRUE);
}
static VOID NTAPI PhpTestMemoryPublicationCallback(HWND Window, PPH_STRING *Message)
{
    Sleep(1); // Allow the reader to sample between the real worker publications.
    *Message = PhCreateString(L"\x25cf");
}
static unsigned __stdcall PhpTestMemoryPublicationWorker(PVOID Parameter)
{
    return PhpRunMemoryListCommands(Parameter);
}
static VOID PhpTestMemoryPublication(VOID)
{
    ULONG reads = 0;
    for (ULONG language = 0; language < 2; language++)
    {
        PhInitializeLocalization(language ? PH_LANGUAGE_CHINESE_SIMPLIFIED : PH_LANGUAGE_ENGLISH);
        for (ULONG round = 0; round < 10; round++)
        {
            PH_MEMORY_LIST_COMMAND_CONTEXT context = { 0 };
            HANDLE worker;
            ULONG complete;
            context.CommandsCount = RTL_NUMBER_OF(context.Commands);
            PhInitializeQueuedLock(&context.MessageLock);
            for (ULONG i = 0; i < context.CommandsCount; i++)
            {
                context.Commands[i].Callback = PhpTestMemoryPublicationCallback;
                PhInitializeStringRef(&context.Commands[i].WorkingMessage, L"Working");
            }
            worker = (HANDLE)_beginthreadex(NULL, 0, PhpTestMemoryPublicationWorker, &context, 0, NULL);
            assert(worker);
            do
            {
                PPH_STRING message = PhpReferenceMemoryListCommandMessage(&context, &complete);
                ULONG results = 0;
                if (message)
                {
                    for (SIZE_T i = 0; i < message->Length / sizeof(WCHAR); i++)
                        if (message->Buffer[i] == 0x25cf) results++;
                }
                assert(results == complete && complete <= context.CommandsCount);
                PhClearReference(&message);
                reads++;
                SwitchToThread();
            } while (complete != context.CommandsCount);
            assert(WaitForSingleObject(worker, 5000) == WAIT_OBJECT_0);
            CloseHandle(worker);
            PhClearReference(&context.Message);
        }
    }
    PhInitializeLocalization(PH_LANGUAGE_ENGLISH);
    printf("Memory message/count publication: 20 mocked worker runs, %lu consistent snapshots passed.\n", reads);
}

static VOID PhpTestReviewedPresentation(VOID)
{
    ULONG languages[] = { PH_LANGUAGE_ENGLISH, PH_LANGUAGE_CHINESE_SIMPLIFIED };
    // Acceptance fixtures deliberately do not call the production dictionary.
    PCWSTR alpcTypes[2][4] = {
        { L"Unconnected", L"Server connection", L"Client communication", L"Server communication" },
        { L"未连接", L"服务端连接", L"客户端通信", L"服务端通信" }
    };
    PCWSTR alpcFlags[2][15] = {
        { L"Initialized", L"Connection pending", L"Connection refused", L"Disconnected", L"Closed",
          L"No flush on close", L"Return extended info", L"Waitable", L"Dynamic security", L"WOW64 completion list",
          L"LPC", L"LPC-to-LPC", L"Has completion list", L"Had completion list", L"Enable completion list" },
        { L"已初始化", L"等待连接", L"连接被拒绝", L"已断开", L"已关闭",
          L"关闭时不刷新", L"返回扩展信息", L"可等待", L"动态安全", L"WOW64 完成列表",
          L"LPC", L"LPC 到 LPC", L"具有完成列表", L"曾有完成列表", L"启用完成列表" }
    };
    C_ASSERT(RTL_NUMBER_OF(AlpcStateFlags) == 15);
    PCWSTR progress[] = {
        L"Combining memory pages...", L"Emptying compression store...", L"Emptying system file cache ...",
        L"Emptying registry cache...", L"Emptying working sets...", L"Emptying modified page list...",
        L"Emptying modified file cache...", L"Emptying standby list...", L"Emptying priority 0 standby list..."
    };
    for (ULONG lang = 0; lang < RTL_NUMBER_OF(languages); lang++)
    {
        PH_MEMORY_LIST_COMMAND_CONTEXT context = { 0 };
        PH_STRING_BUILDER expected;
        PPH_STRING osMessage, ksi;
        PhInitializeLocalization(languages[lang]);
        PhInitializeQueuedLock(&context.MessageLock);
        context.CommandsCount = RTL_NUMBER_OF(progress);
        PhInitializeStringBuilder(&expected, 64);
        for (ULONG i = 0; i < RTL_NUMBER_OF(progress); i++)
        {
            context.Commands[i].Callback = i & 1 ? PhpMemoryFailureMock : PhpMemorySuccessMock;
            PhInitializeStringRef(&context.Commands[i].WorkingMessage, progress[i]);
            if (i) PhAppendStringBuilder2(&expected, L"\r\n");
            PhAppendStringBuilder2(&expected, PhLocalizeString(progress[i]));
            PhAppendStringBuilder2(&expected, L"\r\n");
            if (i & 1)
            {
                osMessage = PhGetStatusMessage(STATUS_ACCESS_DENIED, 0);
                assert(osMessage != NULL);
                PhAppendStringBuilder2(&expected, PhLocalizeString(L"Unable to empty working sets."));
                PhAppendStringBuilder2(&expected, L" ");
                PhAppendStringBuilder(&expected, &osMessage->sr);
                PhDereferenceObject(osMessage);
            }
            else PhAppendStringBuilder2(&expected, PhLocalizeString(L"Working sets emptied."));
        }
        PhpMemoryMockCalls = 0;
        assert(NT_SUCCESS(PhpRunMemoryListCommands(&context)));
        assert(context.CommandsComplete == 9 && PhpMemoryMockCalls == 9);
        if (lang == 1) assert(PhStartsWithString2(context.Message, L"\x6b63\x5728\x5408\x5e76", FALSE));
        assert(PhEqualString(context.Message, expected.String, FALSE));
        PhDeleteStringBuilder(&expected);
        PhClearReference(&context.Message);
        context.CommandsComplete = 0;
        context.Commands[0].Callback = PhpMemoryCancelMock;
        PhpMemoryMockContext = &context;
        PhpMemoryMockCalls = 0;
        assert(NT_SUCCESS(PhpRunMemoryListCommands(&context)));
        assert(context.CommandsComplete == 1 && PhpMemoryMockCalls == 1);
        PhClearReference(&context.Message);
        assert(NT_SUCCESS(PhpRunMemoryListCommands(&context)));
        assert(context.Message == NULL && PhpMemoryMockCalls == 1);

        // Real header wrappers + shared varargs formatter, with driver/UI calls
        // replaced by the captures above. Payload happens to equal a catalog key.
        PhShowKsiNotConnected(NULL, L"Kernel driver not connected");
        assert(PhEqualString2(PhpCapturedKsiTitle, PhLocalizeString(L"Kernel driver not connected"), FALSE));
        if (lang == 1) assert(PhEqualString2(PhpCapturedKsiTitle, L"\x672a\x8fde\x63a5\x5185\x6838\x9a71\x52a8\x7a0b\x5e8f", FALSE));
        assert(PhStartsWithString2(PhpCapturedKsiText, L"Kernel driver not connected\r\n\r\n", FALSE));
        ksi = PhGetKsiNotConnectedString(L"raw %s <Primary>");
        assert(PhEndsWithString2(ksi, L"raw %s <Primary>", FALSE));
        assert(PhStartsWithString2(ksi, PhLocalizeString(L"Kernel driver not connected"), FALSE));
        PhDereferenceObject(ksi);
        PhClearReference(&PhpCapturedKsiTitle); PhClearReference(&PhpCapturedKsiText);

        for (ULONG type = 0; type < 4; type++)
        {
            ULONG value = 0x80000001UL | (type << 1) | 0x0010UL | 0x0040UL;
            WCHAR hex[16];
            PPH_STRING formatted = PhpFormatAlpcStateForDisplay(value, AlpcStateFlags, RTL_NUMBER_OF(AlpcStateFlags));
            swprintf_s(hex, RTL_NUMBER_OF(hex), L"0x%08lX", value);
            assert(PhStartsWithString2(formatted, hex, FALSE));
            assert(wcsstr(formatted->Buffer, alpcTypes[lang][type]));
            assert(wcsstr(formatted->Buffer, alpcFlags[lang][2]));
            assert(wcscmp(AlpcStateFlags[0].Name, L"Initialized") == 0);
            PhDereferenceObject(formatted);
        }
        // Each flag is covered independently, not just a combined happy path.
        for (ULONG i = 0; i < RTL_NUMBER_OF(AlpcStateFlags); i++)
        {
            PPH_STRING formatted = PhpFormatAlpcStateForDisplay(AlpcStateFlags[i].Access,
                AlpcStateFlags, RTL_NUMBER_OF(AlpcStateFlags));
            PCWSTR label = alpcFlags[lang][i];
            assert(wcsstr(formatted->Buffer, label));
            PhDereferenceObject(formatted);
        }
    }
    PhInitializeLocalization(PH_LANGUAGE_ENGLISH);
    puts("Reviewed presentation: KSI header/varargs, nine mocked memory commands/cancel, ALPC captured type/flags passed.");
}


static VOID PhpWriteSettingsFixture(PPH_STRING Path, PCSTR Bytes)
{
    HANDLE file;
    NTSTATUS status = PhCreateFile(&file, &Path->sr, FILE_GENERIC_WRITE,
        FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OVERWRITE_IF,
        FILE_NON_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT);
    assert(NT_SUCCESS(status));
    status = PhWriteFile(file, (PVOID)Bytes, (ULONG)strlen(Bytes), NULL, NULL);
    NtClose(file);
    assert(NT_SUCCESS(status));
}

static VOID PhpTestSysInfoSidebarLayout(VOID)
{
    const LANGID languages[] = { PH_LANGUAGE_ENGLISH, PH_LANGUAGE_CHINESE_SIMPLIFIED };
    const ULONG caps[] = { 0, 3, 6 };
    const ULONGLONG values[] =
    {
        0, 999999, 123456789012345ULL,
        (1ULL << 60) - (1ULL << 49), MAXULONGLONG
    };
    const PCWSTR prefixes[][2] =
    {
        { L"R+O: ", L"W: " },
        { L"\x8bfb+\x5176\x4ed6: ", L"\x5199: " }
    };
    ULONG savedCap = PhMaxSizeUnit;
    ULONG savedLanguage = PhGetCurrentLanguage();
    LOGFONT fontInfo;
    TEXTMETRIC metrics;
    HFONT font;
    HFONT mediumFont;
    HFONT oldFont;
    HDC dc = GetDC(NULL);
    LONG baseline;

    assert(dc != NULL);
    assert(SystemParametersInfoForDpi(SPI_GETICONTITLELOGFONT, sizeof(fontInfo), &fontInfo, 0, 144));
    font = CreateFontIndirect(&fontInfo);
    fontInfo.lfHeight -= MulDiv(3, 144, 72);
    mediumFont = CreateFontIndirect(&fontInfo);
    assert(font != NULL && mediumFont != NULL);
    oldFont = SelectObject(dc, mediumFont);
    assert(GetTextMetrics(dc, &metrics));
    baseline = metrics.tmAveCharWidth * 10;
    SelectObject(dc, font);

    for (ULONG language = 0; language < RTL_NUMBER_OF(languages); language++)
    {
        PhInitializeLocalization(languages[language]);
        for (ULONG unit = 0; unit < RTL_NUMBER_OF(caps); unit++)
        {
            LONG width;
            PhMaxSizeUnit = caps[unit];
            width = PhpMeasureSysInfoIoPanelWidth(dc, baseline, 18);
            assert(width >= baseline);

            // Independent translated prefixes and non-probe counter values.
            // This checks the real GDI/PhFormat path, including byte-only caps.
            for (ULONG prefix = 0; prefix < 2; prefix++)
            {
                for (ULONG value = 0; value < RTL_NUMBER_OF(values); value++)
                {
                    PH_FORMAT format[2];
                    PPH_STRING text;
                    SIZE extent;
                    PhInitFormatS(&format[0], prefixes[language][prefix]);
                    PhInitFormatSizeWithPrecision(&format[1], values[value], 1);
                    text = PhFormat(format, RTL_NUMBER_OF(format), 64);
                    assert(GetTextExtentPoint32W(dc, text->Buffer, (int)(text->Length / sizeof(WCHAR)), &extent));
                    assert(extent.cx + 18 <= width);
                    PhDereferenceObject(text);
                }
            }

            if (caps[unit] == 6)
            {
                PCWSTR longLine = language ? L"\x8bfb+\x5176\x4ed6: 999.5 PB" : L"R+O: 999.5 PB";
                SIZE extent;
                assert(GetTextExtentPoint32W(dc, longLine, (int)wcslen(longLine), &extent));
                assert(extent.cx + 18 <= width);
                assert(extent.cx + 18 > baseline); // The former estimate really fails this fixture.
            }

            printf("Sidebar GDI 144 DPI: language=%04x unit-cap=%lu baseline=%ld measured=%ld; long counters fit.\n",
                (unsigned)languages[language], caps[unit], baseline, width);
        }
    }

    PhMaxSizeUnit = savedCap;
    PhInitializeLocalization(savedLanguage);
    SelectObject(dc, oldFont);
    DeleteObject(mediumFont);
    DeleteObject(font);
    ReleaseDC(NULL, dc);
}


static VOID PhpTestStatisticsPriorities(VOID)
{
    PCWSTR ioRaw[] = { L"Very low", L"Low", L"Normal", L"High", L"Critical" };
    PCWSTR pageRaw[] = { L"Lowest", L"Very low", L"Low", L"Medium", L"Below normal", L"Normal" };
    PCWSTR ioChinese[] = { L"\x5f88\x4f4e", L"\x4f4e", L"\x6b63\x5e38", L"\x9ad8", L"\x5173\x952e" };
    PCWSTR pageChinese[] = { L"\x6700\x4f4e", L"\x5f88\x4f4e", L"\x4f4e", L"\x4e2d", L"\x4f4e\x4e8e\x6b63\x5e38", L"\x6b63\x5e38" };
    const LONG invalidIo[] = { -1, MaxIoPriorityTypes, LONG_MAX };
    const ULONG invalidPage[] = { MEMORY_PRIORITY_NORMAL + 1, ULONG_MAX };
    ULONG savedLanguage = PhGetCurrentLanguage();

    for (ULONG language = 0; language < 2; language++)
    {
        PCWSTR unavailable = language ? L"\x4e0d\x53ef\x7528" : L"N/A";
        PhInitializeLocalization(language ? PH_LANGUAGE_CHINESE_SIMPLIFIED : PH_LANGUAGE_ENGLISH);

        for (ULONG i = 0; i < RTL_NUMBER_OF(ioRaw); i++)
        {
            PH_STRINGREF display = PhpStatisticsIoPriorityDisplay((LONG)i);
            assert(PhEqualStringRef2(&display, language ? ioChinese[i] : ioRaw[i], FALSE));
            assert(PhEqualStringRef2(&PhIoPriorityHintNames[i], ioRaw[i], FALSE));
        }
        for (ULONG i = 0; i < RTL_NUMBER_OF(pageRaw); i++)
        {
            PH_STRINGREF display = PhpStatisticsPagePriorityDisplay(i);
            assert(PhEqualStringRef2(&display, language ? pageChinese[i] : pageRaw[i], FALSE));
            assert(PhEqualStringRef2(&PhPagePriorityNames[i], pageRaw[i], FALSE));
        }
        for (ULONG i = 0; i < RTL_NUMBER_OF(invalidIo); i++)
        {
            PH_STRINGREF display = PhpStatisticsIoPriorityDisplay(invalidIo[i]);
            assert(PhEqualStringRef2(&display, unavailable, FALSE));
        }
        for (ULONG i = 0; i < RTL_NUMBER_OF(invalidPage); i++)
        {
            PH_STRINGREF display = PhpStatisticsPagePriorityDisplay(invalidPage[i]);
            assert(PhEqualStringRef2(&display, unavailable, FALSE));
        }
    }
    PhInitializeLocalization(savedLanguage);
    wprintf(L"Statistics priorities: bilingual values, raw tables and invalid boundaries passed.\n");
}

VOID Test_localization(
    VOID
    )
{
    PCWSTR unknown = L"An untranslated plugin label";
    PCWSTR english = L"General";

    PhInitializeLocalization(PH_LANGUAGE_CHINESE_SIMPLIFIED);
    assert(wcscmp(PhLocalizeStringContext(L"agent-tool", L"List processes"), L"\x5217\x51fa\x8fdb\x7a0b") == 0);
    PhInitializeLocalization(PH_LANGUAGE_ENGLISH);
    assert(wcscmp(PhLocalizeStringContext(L"agent-tool", L"List processes"), L"List processes") == 0);
    PhpTestReviewedPresentation();
    PhpTestMemoryPublication();
    PhpTestSharedDisplayNames();
    PhpTestAlpcCapturedNames();
    PhpTestSysInfoSidebarLayout();
    PhpTestStatisticsPriorities();
    Test_plugin_error();

    PhInitializeLocalization(PH_LANGUAGE_ENGLISH);
    assert(PhGetCurrentLanguage() == PH_LANGUAGE_ENGLISH);
    assert(PhLocalizeString(english) == english);
    assert(PhLocalizeString(NULL) == NULL);

    PhInitializeLocalization(PH_LANGUAGE_CHINESE_SIMPLIFIED);
    assert(PhGetCurrentLanguage() == PH_LANGUAGE_CHINESE_SIMPLIFIED);
    assert(wcscmp(PhLocalizeString(english), L"\x5e38\x89c4") == 0);
    assert(PhLocalizeString(unknown) == unknown);
    assert(PhLocalizeString(NULL) == NULL);
    assert(wcscmp(PhLocalizeString(L"Prope&rties\bEnter"), L"\x5c5e\x6027(&R)\bEnter") == 0);

    // The same English abbreviation has different meanings in disk/network UI.
    assert(wcscmp(PhLocalizeStringContext(L"disk", L"R: "), L"\x8bfb: ") == 0);
    assert(wcscmp(PhLocalizeStringContext(L"network", L"R: "), L"\x6536: ") == 0);
    assert(wcscmp(PhLocalizeStringContext(L"missing", english), L"\x5e38\x89c4") == 0);
    assert(PhLocalizeStringContext(L"missing", unknown) == unknown);
    assert(PhLocalizeStringContext(NULL, unknown) == unknown);
    assert(PhLocalizeStringContext(L"disk", NULL) == NULL);
    assert(wcscmp(PhLocalizeStringContext(L"device-flags", L"Disabled"), L"\x53ef\x7981\x7528") == 0);

    {
        IFileDialogVtbl methods = { 0 };
        PH_TEST_FILE_DIALOG fake = { 0 };
        WCHAR name[64] = L"Text files (*.txt)";
        WCHAR pattern[16] = L"*.txt";
        PH_FILETYPE_FILTER filters[] = { { name, pattern } };
        PVOID dialog;
        const COMDLG_FILTERSPEC *accepted;

        methods.SetFileTypes = PhpTestSetFileTypes;
        methods.Release = PhpTestReleaseFileDialog;
        fake.Interface.lpVtbl = &methods;
        dialog = PhpCreateFileDialog(FALSE, NULL, &fake.Interface);
        PhSetFileDialogFilter(dialog, filters, 1);
        accepted = fake.Types;
        assert(fake.Count == 1);
        assert(filters[0].Name == name && filters[0].Filter == pattern);
        assert(wcscmp(name, L"Text files (*.txt)") == 0);
        assert(wcscmp(fake.Types[0].pszName, L"\x6587\x672c\x6587\x4ef6 (*.txt)") == 0);
        assert(wcscmp(fake.Types[0].pszSpec, L"*.txt") == 0);

        // COM retains its descriptors while caller storage changes. A failed
        // replacement must leave the previously accepted storage alive.
        wcscpy_s(name, RTL_NUMBER_OF(name), L"changed");
        wcscpy_s(pattern, RTL_NUMBER_OF(pattern), L"*.bin");
        fake.Reject = TRUE;
        PhSetFileDialogFilter(dialog, filters, 1);
        assert(fake.Types == accepted);
        assert(wcscmp(fake.Types[0].pszSpec, L"*.txt") == 0);
        PhFreeFileDialog(dialog);
        assert(fake.Released);
    }

    // Pure formatters: exercise English SDK results and Chinese display from
    // the same bitfields without opening a socket or issuing network queries.
    {
        SOCK_SHARED_INFO info = { 0 };
        ULONG flags;
        PPH_STRING raw;
        PPH_STRING display;

        info.Listening = TRUE;
        info.NonBlocking = TRUE;
        flags = info.Flags;
        raw = PhAfdFormatSharedInfoFlags(&info);
        display = PhAfdFormatSharedInfoFlagsForDisplay(&info);
        assert(wcsstr(raw->Buffer, L"Listening") != NULL);
        assert(wcsstr(raw->Buffer, L"Non-blocking") != NULL);
        assert(wcsstr(display->Buffer, L"\x6b63\x5728\x4fa6\x542c") != NULL);
        assert(wcsstr(display->Buffer, L"\x975e\x963b\x585e") != NULL);
        assert(info.Flags == flags);
        PhDereferenceObject(raw);
        PhDereferenceObject(display);

        raw = PhAfdFormatInterfaceOption(0);
        display = PhAfdFormatInterfaceOptionForDisplay(0);
        assert(wcscmp(raw->Buffer, L"Default") == 0);
        assert(wcscmp(display->Buffer, L"\x9ed8\x8ba4") == 0);
        PhDereferenceObject(raw);
        PhDereferenceObject(display);
    }

    // Prepared friendly-name formatter uses a captured snapshot only. Its
    // eventual GUI/cache integration is a separate acceptance item.
    {
        PH_AFD_SOCKET_ADDRESS_INFORMATION info = { 0 };
        PH_AFD_SOCKET_ADDRESS_INFORMATION original;
        PPH_STRING raw;
        PPH_STRING display;

        info.HasSharedInfo = TRUE;
        info.SharedInfo.State = SocketStateOpen;
        info.SharedInfo.AddressFamily = AF_INET;
        info.SharedInfo.Protocol = IPPROTO_TCP;
        memcpy(&original, &info, sizeof(info));
        raw = PhAfdFormatSocketBestName(&info);
        display = PhAfdFormatSocketBestNameForDisplay(&info);
        assert(raw != NULL && display != NULL);
        assert(wcsstr(raw->Buffer, L"AFD socket:") != NULL);
        assert(wcsstr(raw->Buffer, L"Open") != NULL);
        assert(wcsstr(raw->Buffer, L"TCP") != NULL);
        assert(wcsstr(display->Buffer, L"\x5957\x63a5\x5b57") != NULL);
        assert(wcsstr(display->Buffer, L"\x5df2\x6253\x5f00") != NULL);
        assert(wcsstr(display->Buffer, L"TCP") != NULL);
        assert(memcmp(&info, &original, sizeof(info)) == 0);
        PhDereferenceObject(raw);
        PhDereferenceObject(display);
    }

    // Display duration units follow the selected language; the SDK formatter
    // retains its English data contract even while the UI is Chinese.
    {
        PPH_STRING raw = PhFormatTimeSpanRelative(0);
        PPH_STRING display = PhFormatTimeSpanRelativeForDisplay(0);

        assert(wcscmp(raw->Buffer, L"a very short time") == 0);
        assert(wcscmp(display->Buffer, L"\x6781\x77ed\x65f6\x95f4") == 0);
        PhDereferenceObject(raw);
        PhDereferenceObject(display);

        display = PhFormatTimeSpanRelativeForDisplay(2 * PH_TICKS_PER_MIN);
        assert(wcscmp(display->Buffer, L"2 \x5206\x949f") == 0);
        PhDereferenceObject(display);
    }

    // Counted slices must neither read through the suffix nor return a freed
    // temporary buffer. Unknown, non-terminated text keeps caller ownership.
    {
        PH_STRINGREF slice = PH_STRINGREF_INIT(L"General suffix");
        WCHAR raw[] = { L'z', L'z', L'q', L'x' };
        PH_STRINGREF unknownSlice;
        PH_STRINGREF translated;

        slice.Length = 7 * sizeof(WCHAR);
        translated = PhLocalizeStringRef(&slice);
        assert(translated.Length == 2 * sizeof(WCHAR));
        assert(wcsncmp(translated.Buffer, L"\x5e38\x89c4", 2) == 0);

        unknownSlice.Buffer = raw;
        unknownSlice.Length = sizeof(raw);
        translated = PhLocalizeStringRef(&unknownSlice);
        assert(translated.Buffer == raw);
        assert(translated.Length == sizeof(raw));
        translated = PhLocalizeStringRef(NULL);
        assert(translated.Buffer == NULL && translated.Length == 0);
    }

    // Corrupt/unknown saved values must fall back deterministically to English.
    PhInitializeLocalization(0xdead);
    assert(PhGetCurrentLanguage() == PH_LANGUAGE_ENGLISH);
    assert(PhLocalizeString(english) == english);
    assert(PhLocalizeStringContext(L"disk", english) == english);

    // Hidden standard control: verify the retrieval used by themed combo boxes
    // preserves long UTF-16 labels rather than applying a MAX_PATH cutoff.
    {
        WCHAR label[512];
        HWND parent;
        HWND combo;
        PPH_STRING retrieved;

        for (ULONG i = 0; i < RTL_NUMBER_OF(label) - 1; i++)
            label[i] = L'\x4e2d';
        label[400] = 0xd83d;
        label[401] = 0xde80;
        label[RTL_NUMBER_OF(label) - 1] = UNICODE_NULL;

        parent = CreateWindowEx(0, L"STATIC", NULL, WS_OVERLAPPED,
            0, 0, 200, 150, NULL, NULL, NtCurrentImageBase(), NULL);
        assert(parent != NULL);
        combo = CreateWindowEx(0, WC_COMBOBOX, NULL, WS_CHILD | CBS_DROPDOWNLIST,
            0, 0, 140, 100, parent, NULL, NtCurrentImageBase(), NULL);
        assert(combo != NULL);
        assert(ComboBox_AddString(combo, label) == 0);
        retrieved = PhGetComboBoxString(combo, 0);
        assert(retrieved != NULL);
        assert(retrieved->Length == sizeof(label) - sizeof(WCHAR));
        assert(wcscmp(retrieved->Buffer, label) == 0);
        PhDereferenceObject(retrieved);
        assert(DestroyWindow(combo));
        {
            INITCOMMONCONTROLSEX controls = { sizeof(INITCOMMONCONTROLSEX), ICC_TAB_CLASSES };
            TCITEM item = { 0 };
            HWND tab;

            assert(InitCommonControlsEx(&controls));
            tab = CreateWindowEx(0, WC_TABCONTROL, NULL, WS_CHILD,
                0, 0, 140, 100, parent, NULL, NtCurrentImageBase(), NULL);
            assert(tab != NULL);
            item.mask = TCIF_TEXT;
            item.pszText = label;
            assert(TabCtrl_InsertItem(tab, 0, &item) == 0);
            retrieved = PhGetTabControlItemText(tab, 0);
            assert(retrieved && retrieved->Length == sizeof(label) - sizeof(WCHAR));
            assert(wcscmp(retrieved->Buffer, label) == 0);
            PhDereferenceObject(retrieved);
            label[128] = UNICODE_NULL;
            assert(TabCtrl_SetItem(tab, 0, &item));
            retrieved = PhGetTabControlItemText(tab, 0);
            assert(retrieved && retrieved->Length == 128 * sizeof(WCHAR));
            PhDereferenceObject(retrieved);
            assert(PhGetTabControlItemText(tab, 100) == NULL);
            assert(DestroyWindow(tab));
        }
        assert(DestroyWindow(parent));
    }

    // Duplicate translations and CBS_SORT must never choose a different raw
    // operation. Also exercise editable/external input without translating it.
    {
        HWND parent = CreateWindowEx(0, L"STATIC", NULL, WS_OVERLAPPED,
            0, 0, 200, 150, NULL, NULL, NtCurrentImageBase(), NULL);
        HWND combo;
        PPH_STRING raw;
        LONG first;
        LONG second;

        assert(parent != NULL);
        combo = CreateWindowEx(0, WC_COMBOBOX, NULL, WS_CHILD | CBS_DROPDOWN | CBS_SORT,
            0, 0, 140, 100, parent, NULL, NtCurrentImageBase(), NULL);
        assert(combo != NULL);
        PhInitializeLocalization(PH_LANGUAGE_CHINESE_SIMPLIFIED);
        assert(wcscmp(PhLocalizeString(L"Auto"), PhLocalizeString(L"Automatic")) == 0);
        assert(PhAddComboBoxStringForDisplay(combo, L"Automatic") >= 0);
        assert(PhAddComboBoxStringForDisplay(combo, L"Auto") >= 0);
        first = PhSelectComboBoxOriginalString(combo, L"Automatic");
        assert(first >= 0);
        raw = PhGetComboBoxOriginalString(combo);
        assert(wcscmp(raw->Buffer, L"Automatic") == 0);
        PhDereferenceObject(raw);
        second = PhSelectComboBoxOriginalString(combo, L"Auto");
        assert(second >= 0 && first != second);
        raw = PhGetComboBoxOriginalString(combo);
        assert(wcscmp(raw->Buffer, L"Auto") == 0);
        PhDereferenceObject(raw);
        assert(PhSelectComboBoxOriginalString(combo, L"Missing") == CB_ERR);
        assert(ComboBox_GetCurSel(combo) == second);

        ComboBox_SetCurSel(combo, -1);
        assert(SetWindowText(combo, L"user command --raw"));
        raw = PhGetComboBoxOriginalString(combo);
        assert(wcscmp(raw->Buffer, L"user command --raw") == 0);
        PhDereferenceObject(raw);
        // A publisher/user name coinciding with a dictionary key stays raw.
        first = ComboBox_AddString(combo, L"General");
        assert(first >= 0);
        ComboBox_SetCurSel(combo, first);
        raw = PhGetComboBoxOriginalString(combo);
        assert(wcscmp(raw->Buffer, L"General") == 0);
        PhDereferenceObject(raw);
        assert(DestroyWindow(combo));
        assert(DestroyWindow(parent));
        PhInitializeLocalization(PH_LANGUAGE_ENGLISH);
    }

    // Captions may collide in either language; a child command determines the
    // correct popup parent. This exercises the actual recursive menu lookup.
    {
        ULONG languages[] = { PH_LANGUAGE_ENGLISH, PH_LANGUAGE_CHINESE_SIMPLIFIED };
        PPH_EMENU menu = PhCreateEMenu();
        PPH_EMENU_ITEM other = PhCreateEMenuItem(0, 0, L"", NULL, NULL);
        PPH_EMENU_ITEM priority = PhCreateEMenuItem(0, 0, L"", NULL, NULL);
        PPH_EMENU_ITEM parent;

        PhInsertEMenuItem(menu, other, ULONG_MAX);
        PhInsertEMenuItem(menu, priority, ULONG_MAX);
        PhInsertEMenuItem(other, PhCreateEMenuItem(0, 0x7100, L"", NULL, NULL), ULONG_MAX);
        PhInsertEMenuItem(priority, PhCreateEMenuItem(0, 0x7101, L"", NULL, NULL), ULONG_MAX);

        for (ULONG i = 0; i < RTL_NUMBER_OF(languages); i++)
        {
            PhInitializeLocalization(languages[i]);
            other->Text = (PWSTR)PhLocalizeString(L"&Priority");
            priority->Text = other->Text;
            parent = NULL;
            assert(PhFindEMenuItemEx(menu, PH_EMENU_FIND_DESCEND, NULL, 0x7101, &parent, NULL));
            assert(parent == priority);
        }

        PhDestroyEMenu(menu);
        PhInitializeLocalization(PH_LANGUAGE_ENGLISH);
    }

    // A UI retains its own references while the provider publishes, clears and
    // replaces paired names. No public item layout or handle query is involved.
    {
        PHP_TEST_DISPLAY_CACHE test = { 0 };
        PPH_STRING rawA = PhCreateString(L"Raw A");
        PPH_STRING rawB = PhCreateString(L"Raw B");
        PPH_STRING displayA = PhCreateString(L"\x663e\x793a A");
        PPH_STRING displayB = PhCreateString(L"\x663e\x793a B");
        PPH_STRING retained = NULL;
        PPH_STRING ephemeralRaw;
        PPH_STRING ephemeralDisplay;
        HANDLE reader;

        PhpInitializeDisplayNameCache(&test.Cache);
        ephemeralRaw = PhCreateString2(&rawA->sr);
        ephemeralDisplay = PhCreateString2(&displayA->sr);
        PhpUpdateDisplayNameCache(&test.Cache, ephemeralRaw, ephemeralDisplay);
        PhDereferenceObject(ephemeralRaw);
        PhDereferenceObject(ephemeralDisplay);
        PhpReferenceDisplayNameCache(&test.Cache, NULL, &retained);
        PhpUpdateDisplayNameCache(&test.Cache, NULL, NULL);
        assert(PhEqualString2(retained, L"\x663e\x793a A", FALSE));
        PhDereferenceObject(retained);

        test.Ready = CreateEventW(NULL, TRUE, FALSE, NULL);
        assert(test.Ready != NULL);
        reader = (HANDLE)_beginthreadex(NULL, 0, PhpTestDisplayCacheReader, &test, 0, NULL);
        assert(reader != NULL);
        assert(WaitForSingleObject(test.Ready, 5000) == WAIT_OBJECT_0);
        for (ULONG i = 0; i < 10000; i++)
        {
            if (i % 3 == 0)
                PhpUpdateDisplayNameCache(&test.Cache, NULL, NULL);
            else
            {
                ephemeralRaw = PhCreateString2(i & 1 ? &rawA->sr : &rawB->sr);
                ephemeralDisplay = PhCreateString2(i & 1 ? &displayA->sr : &displayB->sr);
                PhpUpdateDisplayNameCache(&test.Cache, ephemeralRaw, ephemeralDisplay);
                PhDereferenceObject(ephemeralRaw);
                PhDereferenceObject(ephemeralDisplay);
            }
            if (i % 128 == 0)
                Sleep(1);
        }
        InterlockedExchange(&test.Stop, TRUE);
        assert(WaitForSingleObject(reader, 5000) == WAIT_OBJECT_0);
        assert(test.Reads != 0);
        printf("Display cache: 10000 publications/clears, %ld paired reads.\n", test.Reads);
        NtClose(reader);
        NtClose(test.Ready);
        PhpUpdateDisplayNameCache(&test.Cache, rawA, NULL);
        PhpReferenceDisplayNameCache(&test.Cache, NULL, &retained);
        assert(retained == rawA); // Unknown/custom callback display fallback.
        PhDereferenceObject(retained);
        PhpUpdateDisplayNameCache(&test.Cache, NULL, NULL);
        PhDereferenceObject(rawA);
        PhDereferenceObject(rawB);
        PhDereferenceObject(displayA);
        PhDereferenceObject(displayB);
    }

    // Client-ID labels must never translate names that resemble our fragments.
    // Counted non-NUL names and known empty names retain their exact contents.
    {
        CLIENT_ID id = { UlongToHandle(17), UlongToHandle(23) };
        WCHAR processBuffer[] = { L'P', L'r', L'i', L'm', L'a', L'r', L'y' };
        WCHAR threadBuffer[] = { L'o', L'n', L' ', L't', L'o' };
        PH_STRINGREF processName = { sizeof(processBuffer), processBuffer };
        PH_STRINGREF threadName = { sizeof(threadBuffer), threadBuffer };
        PH_STRINGREF emptyName = PH_STRINGREF_INIT(L"");
        PPH_STRING raw;
        PPH_STRING display;

        PhInitializeLocalization(PH_LANGUAGE_CHINESE_SIMPLIFIED);
        raw = PhpFormatClientIdName(&id, &processName, &threadName, TRUE, TRUE, FALSE);
        display = PhpFormatClientIdName(&id, &processName, &threadName, TRUE, TRUE, TRUE);
        assert(PhEqualString2(raw, L"Terminated Primary (17): Terminated on to (23)", FALSE));
        assert(PhEqualString2(display, L"\x5df2\x7ec8\x6b62 Primary (17): \x5df2\x7ec8\x6b62 on to (23)", FALSE));
        PhDereferenceObject(raw);
        PhDereferenceObject(display);

        display = PhpFormatClientIdName(&id, NULL, NULL, FALSE, FALSE, TRUE);
        assert(PhEqualString2(display, L"\x672a\x77e5\x8fdb\x7a0b (17): \x672a\x547d\x540d\x7ebf\x7a0b (23)", FALSE));
        PhDereferenceObject(display);
        display = PhpFormatClientIdName(&id, &emptyName, &emptyName, FALSE, FALSE, TRUE);
        assert(PhEqualString2(display, L" (17):  (23)", FALSE));
        PhDereferenceObject(display);

        PhInitializeLocalization(PH_LANGUAGE_ENGLISH);
        display = PhpFormatClientIdName(&id, &processName, &threadName, TRUE, TRUE, TRUE);
        assert(PhEqualString2(display, L"Terminated Primary (17): Terminated on to (23)", FALSE));
        PhDereferenceObject(display);
    }

    // Display-only permission formatting never edits the original entry/mask or
    // changes the raw SDK's abbreviated result. No handle/ACL query is needed.
    {
        PH_ACCESS_ENTRY entry = { L"Read permissions", READ_CONTROL, FALSE, TRUE, L"Read control" };
        PH_ACCESS_ENTRY original = entry;
        PPH_STRING raw;
        PPH_STRING display;

        PhInitializeLocalization(PH_LANGUAGE_CHINESE_SIMPLIFIED);
        raw = PhGetAccessString(READ_CONTROL, &entry, 1);
        display = PhGetAccessStringForDisplay(READ_CONTROL, &entry, 1);
        assert(wcscmp(raw->Buffer, L"Read control") == 0);
        assert(wcscmp(display->Buffer, PhLocalizeStringContext(L"security-access", L"Read permissions")) == 0);
        assert(wcscmp(raw->Buffer, display->Buffer) != 0);
        assert(entry.Name == original.Name && entry.ShortName == original.ShortName);
        assert(entry.Access == original.Access && entry.General == original.General && entry.Specific == original.Specific);
        PhDereferenceObject(raw);
        PhDereferenceObject(display);

        PhInitializeLocalization(PH_LANGUAGE_ENGLISH);
        display = PhGetAccessStringForDisplay(READ_CONTROL, &entry, 1);
        assert(wcscmp(display->Buffer, L"Read control") == 0);
        PhDereferenceObject(display);
    }

    // Counted context lookup supports slices, misses and technical identities.
    {
        WCHAR bounded[] = { L'L', L'o', L'w' };
        WCHAR unknown[] = { L'x', L'y', L'z' };
        WCHAR embedded[] = { L'L', L'o', L'w', L'\0', L'x' };
        WCHAR prefix[] = { L'L', L'o' };
        PH_STRINGREF low = { sizeof(bounded), bounded };
        PH_STRINGREF miss = { sizeof(unknown), unknown };
        PH_STRINGREF embeddedRef = { sizeof(embedded), embedded };
        PH_STRINGREF prefixRef = { sizeof(prefix), prefix };
        PH_STRINGREF oddRef = { sizeof(bounded) - 1, bounded };
        PH_STRINGREF result;

        PhInitializeLocalization(PH_LANGUAGE_CHINESE_SIMPLIFIED);
        result = PhLocalizeStringRefContext(L"typed-value", &low);
        assert(PhEqualStringRef2(&result, L"\x4f4e", FALSE));
        result = PhLocalizeStringRefContext(L"typed-value", &miss);
        assert(result.Buffer == unknown && result.Length == sizeof(unknown));
        result = PhLocalizeStringRefContext(L"typed-value", &embeddedRef);
        assert(result.Buffer == embedded && result.Length == sizeof(embedded));
        result = PhLocalizeStringRefContext(L"typed-value", &prefixRef);
        assert(result.Buffer == prefix && result.Length == sizeof(prefix));
        result = PhLocalizeStringRefContext(L"typed-value", &oddRef);
        assert(result.Buffer == bounded && result.Length == sizeof(bounded) - 1);
        result = PhLocalizeStringRefContext(L"typed-value", NULL);
        assert(!result.Buffer && !result.Length);
        PhInitializeLocalization(PH_LANGUAGE_ENGLISH);
        result = PhLocalizeStringRefContext(L"typed-value", &low);
        assert(result.Buffer == bounded && result.Length == sizeof(bounded));
    }

    // A guard page proves the counted lookup never reads a terminator beyond the slice.
    {
        SYSTEM_INFO systemInfo;
        PBYTE pages;
        DWORD oldProtect;
        PH_STRINGREF text;
        PH_STRINGREF result;

        GetSystemInfo(&systemInfo);
        pages = VirtualAlloc(NULL, (SIZE_T)systemInfo.dwPageSize * 2, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        assert(pages);
        assert(VirtualProtect(pages + systemInfo.dwPageSize, systemInfo.dwPageSize, PAGE_NOACCESS, &oldProtect));
        text.Length = 3 * sizeof(WCHAR);
        text.Buffer = (PWSTR)(pages + systemInfo.dwPageSize - text.Length);
        memcpy(text.Buffer, L"Low", text.Length);
        PhInitializeLocalization(PH_LANGUAGE_CHINESE_SIMPLIFIED);
        result = PhLocalizeStringRefContext(L"typed-value", &text);
        assert(PhEqualStringRef2(&result, L"\x4f4e", FALSE));
        memcpy(text.Buffer, L"xyz", text.Length);
        result = PhLocalizeStringRefContext(L"typed-value", &text);
        assert(result.Buffer == text.Buffer && result.Length == text.Length);
        assert(VirtualFree(pages, 0, MEM_RELEASE));
    }

    // Exercise every dictionary key through the counted lookup and context fallback.
    {
        static const struct { PCWSTR English; PCWSTR Chinese; } entries[] =
        {
#include "../../../phlib/localization_table.h"
        };
#define PHP_LOCALIZATION_CONTEXT_ENTRIES
        static const struct { PCWSTR Context; PCWSTR English; PCWSTR Chinese; } contexts[] =
        {
#include "../../../phlib/localization_table.h"
        };
#undef PHP_LOCALIZATION_CONTEXT_ENTRIES
        PH_STRINGREF text;
        PH_STRINGREF result;

        for (ULONG i = 0; i < RTL_NUMBER_OF(entries); i++)
        {
            PhInitializeStringRef(&text, entries[i].English);
            result = PhLocalizeStringRef(&text);
            assert(PhEqualStringRef2(&result, entries[i].Chinese, FALSE));
            result = PhLocalizeStringRefContext(L"missing-test-context", &text);
            assert(PhEqualStringRef2(&result, entries[i].Chinese, FALSE));
        }
        for (ULONG i = 0; i < RTL_NUMBER_OF(contexts); i++)
        {
            PhInitializeStringRef(&text, contexts[i].English);
            result = PhLocalizeStringRefContext(contexts[i].Context, &text);
            assert(PhEqualStringRef2(&result, contexts[i].Chinese, FALSE));
        }
        PhInitializeLocalization(PH_LANGUAGE_ENGLISH);
        printf("Counted localization: %zu global keys, %zu context keys, fallback and guard-page boundaries passed.\n",
            RTL_NUMBER_OF(entries), RTL_NUMBER_OF(contexts));
    }

    // Round-trip both existing file formats without touching real user settings.
    // Saving a choice must not change the language of the running process.
    {
        PCWSTR extensions[] = { L".json", L".xml" };
        ULONG languages[] = { PH_LANGUAGE_ENGLISH, PH_LANGUAGE_CHINESE_SIMPLIFIED, 0, 0x9999 };
        PPH_STRING basePath = PhGetTemporaryDirectoryRandomAlphaFileName();

        assert(basePath != NULL);
        // The settings stores accept native paths; the temporary-name helper
        // returns a DOS path. Convert once before the real file round trips.
        PhMoveReference(&basePath, PhDosPathNameToNtPathName(&basePath->sr));
        assert(basePath != NULL);
        PhSettingsInitialization();
        PhpAddIntegerSetting(SETTING_INTERFACE_LANGUAGE, L"804");

        for (ULONG i = 0; i < RTL_NUMBER_OF(extensions); i++)
        {
            PPH_STRING path = PhConcatStrings2(basePath->Buffer, extensions[i]);
            NTSTATUS status = PhLoadSettingsEx(&path->sr, NULL);

            if (status != STATUS_OBJECT_NAME_NOT_FOUND)
                fprintf(stderr, "Initial temporary settings load (%ls): 0x%08lx\n", extensions[i], (ULONG)status);
            assert(status == STATUS_OBJECT_NAME_NOT_FOUND);
            for (ULONG j = 0; j < RTL_NUMBER_OF(languages); j++)
            {
                PhSetIntegerSetting(SETTING_INTERFACE_LANGUAGE, languages[j]);
                assert(PhGetCurrentLanguage() == PH_LANGUAGE_ENGLISH);
                status = PhSaveSettings(&path->sr);
                assert(NT_SUCCESS(status));
                PhSetIntegerSetting(SETTING_INTERFACE_LANGUAGE, 0);
                status = PhLoadSettingsEx(&path->sr, NULL);
                assert(NT_SUCCESS(status));
                assert(PhGetIntegerSetting(SETTING_INTERFACE_LANGUAGE) == languages[j]);
                PhInitializeLocalization(PhGetIntegerSetting(SETTING_INTERFACE_LANGUAGE));
                assert(PhGetCurrentLanguage() == (languages[j] == PH_LANGUAGE_CHINESE_SIMPLIFIED ?
                    PH_LANGUAGE_CHINESE_SIMPLIFIED : PH_LANGUAGE_ENGLISH));
                PhInitializeLocalization(PH_LANGUAGE_ENGLISH);

            }


            // Fresh-start defaults, missing value, malformed value and corrupt
            // storage are tested through each actual on-disk parser.
            for (ULONG fixture = 0; fixture < 4; fixture++)
            {
                PCSTR json[] = { "{}", "{\"InterfaceLanguage\":\"not-a-number\"}", "{", "{}" };
                PCSTR xml[] = { "<settings></settings>",
                    "<settings><setting name=\"InterfaceLanguage\">not-a-number</setting></settings>", "<settings></broken>", "<settings" };
                if (fixture == 3 && i == 0) continue;
                PhResetSettings(NULL);
                PhInitializeLocalization(PH_LANGUAGE_ENGLISH);
                assert(PhGetIntegerSetting(SETTING_INTERFACE_LANGUAGE) == PH_LANGUAGE_CHINESE_SIMPLIFIED);
                PhpWriteSettingsFixture(path, i == 0 ? json[fixture] : xml[fixture]);
                status = PhLoadSettingsEx(&path->sr, NULL);
                if (fixture == 2) fprintf(stderr, "Corrupt fixture %ls: 0x%08lx\n", extensions[i], (ULONG)status);
                if (fixture < 2 || fixture == 3) assert(NT_SUCCESS(status));
                else assert(!NT_SUCCESS(status));
                if (fixture == 3) puts("XML legacy parser accepts a truncated start tag as an empty settings element; default language retained.");
                assert(PhGetIntegerSetting(SETTING_INTERFACE_LANGUAGE) == PH_LANGUAGE_CHINESE_SIMPLIFIED);
                // Loading/saving does not silently hot-switch this process.
                assert(PhGetCurrentLanguage() == PH_LANGUAGE_ENGLISH);
            }

            status = PhDeleteFile(&path->sr);
            assert(NT_SUCCESS(status));
            PhDereferenceObject(path);
        }

        PhDereferenceObject(basePath);
        puts("Settings storage: JSON/XML valid/unknown/zero language, missing/malformed value and corrupt file passed.");
    }
}
