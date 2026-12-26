#include <phapp.h>
#undef PHAPPAPI
#define PHAPPAPI
#include <procgrp.h>
#include <procprv.h>
#include <proctree.h>
#include <srvprv.h>
#include <thrdprv.h>
#include <modprv.h>
#include <modlist.h>
#include <procprp.h>
#include <graphprp.h>
#include <hndlprv.h>
#include <kphuser.h>
#include <memprv.h>
#include <memlist.h>
#include <strsrch.h>
#include <netprv.h>
#include <netlist.h>
#include <miniinfo.h>
#include <phsettings.h>
#include <settings.h>
#include <colmgr.h>
#include <phplug.h>
#include <emenu.h>
#include <cpysave.h>
#include <stdio.h>
#include <math.h>
#include <evntrace.h>
#include <evntcons.h>
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

static ULONG Checks;
#define CHECK(x) do { Checks++; if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static BOOLEAN TestGroupingEnabled = TRUE;
static ULONGLONG TestClock = 100000;
static PPH_LIST TestNodes;
static PPH_OBJECT_TYPE TestProcessType;
static ULONG DeletedProcesses;
static ULONG FocusCalls, StructureCalls, IconCalls, NativeSortCalls;
static PPH_APPLICATION_TREE_GROUPING PopupGrouping;
static BOOLEAN DeleteInPopup;
static PH_CALLBACK TestPluginCallback;

PPH_LIST PhDuplicateProcessNodeList(VOID) { PPH_LIST copy = PhCreateList(TestNodes->Count); PhInsertItemsList(copy, 0, TestNodes->Items, TestNodes->Count); return copy; }
PPH_PROCESS_ITEM PhReferenceProcessItem(HANDLE Pid)
{
    for (ULONG i = TestNodes->Count; i != 0; i--)
    {
        PPH_PROCESS_ITEM item = ((PPH_PROCESS_NODE)TestNodes->Items[i - 1])->ProcessItem;
        if (item->ProcessId == Pid && !(item->State & PH_PROCESS_ITEM_REMOVED))
            return PhReferenceObject(item);
    }
    return NULL;
}
static PPH_CALLBACK FakePluginCallback(PPH_PLUGIN Plugin, PH_PLUGIN_CALLBACK Callback) { return &TestPluginCallback; }
static PPH_EMENU_ITEM FakeShowMenu(PPH_EMENU Menu, HWND Window, ULONG Flags, ULONG Align, LONG X, LONG Y)
{
    if (DeleteInPopup)
    {
        PH_TREENEW_GET_CHILDREN roots = { 0 };

        CHECK(PhHandleApplicationTreeGrouping(PopupGrouping, TreeNewGetChildren, &roots, NULL, 1, NoSortOrder));
        CHECK(PhHandleApplicationTreeGrouping(PopupGrouping, TreeNewGetChildren, &roots, NULL, 1, NoSortOrder));
        CHECK(!roots.NumberOfChildren);
        PhDeleteApplicationTreeGrouping(PopupGrouping);
    }
    return Menu->Items->Items[0];
}
static VOID FakeExpanded(HWND Window, PPH_TREENEW_NODE Node, BOOLEAN Expanded) { Node->Expanded = Expanded; }
#define PhGetProcessGrouping() TestGroupingEnabled
#define GetTickCount64() TestClock
// Model two visible windows for the same worker. The first title wins.
#define IsWindowVisible(Window) TRUE
#define GetParent(Window) NULL
#define PhGetWindowClientId(Window, Id) (((Id)->UniqueProcess = UlongToHandle(207)), STATUS_SUCCESS)
#define PhGetWindowTextEx(Window, Flags, Text) 1
#define PhEnumChildWindows(Window, Callback, Context) do { \
    Callback((HWND)UlongToHandle(1), Context); \
    Callback((HWND)UlongToHandle(2), Context); \
} while (0)
#define PhGetPluginCallback FakePluginCallback
#undef TreeNew_GetColumn
#define TreeNew_GetColumn(Window, Id, Column) FALSE
#undef TreeNew_SetColumn
#define TreeNew_SetColumn(Window, Flags, Column) ((VOID)0)
#undef TreeNew_SetFocusNode
#define TreeNew_SetFocusNode(Window, Node) (++FocusCalls)
#undef TreeNew_NodesStructured
#define TreeNew_NodesStructured(Window) (++StructureCalls)
#undef TreeNew_SetNodeExpanded
#define TreeNew_SetNodeExpanded FakeExpanded
#define PhShowEMenu FakeShowMenu
#define PhGetTreeNewText(Window, Flags) PhCreateString(L"fixture copy")
#define PhSetClipboardString(Window, Text) ((VOID)0)
#include "procgrp.c.inc"
#undef IsWindowVisible
#undef GetParent
#undef PhGetWindowClientId
#undef PhGetWindowTextEx
#undef PhEnumChildWindows
#include "appgroup.c.inc"
#include "displayhash.inc"
#include "telemetry.inc"
#include "mini.inc"

static ULONG TestNativeVersion;
static NTSTATUS TestNativeStatus;
static ULONG PolicyQueries, TestPolicyFlags;
ULONG PhProcessProviderFlagsMask;

static NTSTATUS FakeMitigationPolicy(HANDLE Handle, PROCESS_MITIGATION_POLICY Policy, PPROCESS_MITIGATION_POLICY_INFORMATION Result)
{
    CHECK(Handle && Policy == ProcessControlFlowGuardPolicy);
    PolicyQueries++;
    Result->ControlFlowGuardPolicy.Flags = TestPolicyFlags;
    return TestNativeStatus;
}

static NTSTATUS FakeNetworkCounters(HANDLE Handle, PPROCESS_NETWORK_COUNTERS Counters)
{ memset(Counters, 0x5a, sizeof(*Counters)); return TestNativeStatus; }
#define WindowsVersion TestNativeVersion
#define PhGetProcessNetworkIoCounters FakeNetworkCounters
#define PhGetProcessMitigationPolicy FakeMitigationPolicy
#include "native.inc"
#undef PhGetProcessMitigationPolicy
#undef WindowsVersion
static PPH_HASHTABLE EtpThreadProcessTable;
static PH_QUEUED_LOCK EtpThreadProcessTableLock = PH_QUEUED_LOCK_INIT;
static typeof(&PhGetProcessProviderSnapshot) EtpGetProcessProviderSnapshot;
PH_PROVIDER_THREAD PhPrimaryProviderThread;
PVOID PhProcessInformation;
static SYSTEM_PROCESS_INFORMATION Snapshot[2];
static ULONG DuplicateCount, EnumerationCount;

static BOOLEAN FakeDuplicate(PPVOID Copy)
{
    DuplicateCount++;
    if (!PhProcessInformation)
        return FALSE;
    *Copy = PhAllocateCopy(PhProcessInformation, sizeof(Snapshot));
    return TRUE;
}

static NTSTATUS FakeEnumerate(PPVOID Copy)
{
    EnumerationCount++;
    return STATUS_UNSUCCESSFUL;
}

#define PhDuplicateProcessInformation FakeDuplicate
#define PhEnumProcesses FakeEnumerate
#define PhPluginGetSystemStatistics(Statistics) ((Statistics)->NumberOfThreads = 2)
#include "snapshot.inc"
#undef PhPluginGetSystemStatistics
#undef PhEnumProcesses
#undef PhDuplicateProcessInformation

static PH_QUEUED_LOCK PhpProcessInformationLock = PH_QUEUED_LOCK_INIT;
BOOLEAN PhEnableProcessExtension;
static ULONG EnergyQueries;
static HANDLE EnergyHandle;

static NTSTATUS FakeEnergy(HANDLE Handle, PPROCESS_EXTENDED_ENERGY_VALUES Values)
{
    EnergyQueries++;
    if (Handle != EnergyHandle)
        return STATUS_ACCESS_DENIED;
    memset(Values, 0, sizeof(*Values));
    Values->Extension.MouseInput = 51;
    Values->Extension.KeyboardInput = 32;
    Values->Base.NetworkTxRxBytes = 123456;
    return STATUS_SUCCESS;
}

#define PhGetProcessEnergyValues FakeEnergy
#include "energy.inc"
#undef PhGetProcessEnergyValues

static BOOLEAN NetworkExtensionEnabled;
static LIST_ENTRY NetworkExtensionListHead;
static PH_TOKEN_ATTRIBUTES TestToken;
#define PhGetOwnTokenAttributes() TestToken
#define NetworkItemAddedCallback TcpItemAdded
#define NetworkItemRemovedCallback TcpItemRemoved
#include "tcp.inc"
#undef NetworkItemRemovedCallback
#undef NetworkItemAddedCallback
#undef PhGetOwnTokenAttributes

static ULONG CountryQueries;
static BOOLEAN LookupCountryCodeFromMmdb(PPH_IP_ADDRESS Address, PULONG Code, PPH_STRING *Name)
{
    CountryQueries++;
    if (PhIsNullIpAddress(Address))
        return FALSE;
    *Code = 123;
    *Name = PhCreateString(L"Fixture");
    return TRUE;
}
#define LookupCountryIcon(Code) INT_ERROR
#include "geocache.inc"
#undef LookupCountryIcon

static BOOLEAN EtpEtwExiting, EtpStartedSession;
static PPH_STRING EtpActualKernelLoggerName;
static ULONG TestTraceMode, TestTraceError, TraceStarts, TraceOpens, TraceReads, TraceCloses, TraceDelays;
static VOID EtStartEtwSession(VOID) { TraceStarts++; EtpStartedSession = TRUE; }
static TRACEHANDLE FakeOpenTrace(PEVENT_TRACE_LOGFILE Log)
{ CHECK(!EtEtwConsumerActive); TraceOpens++; return TestTraceMode ? 1 : INVALID_PROCESSTRACE_HANDLE; }
static ULONG FakeProcessTrace(PTRACEHANDLE Handles, ULONG Count, PFILETIME Start, PFILETIME End)
{
    CHECK(EtEtwConsumerActive); TraceReads++;
    if (TestTraceMode == 2) EtpEtwExiting = TRUE;
    return TestTraceMode == 2 ? ERROR_SUCCESS : TestTraceError;
}
static ULONG FakeCloseTrace(TRACEHANDLE Handle) { CHECK(!EtEtwConsumerActive); TraceCloses++; return ERROR_SUCCESS; }
static VOID FakeDelay(ULONG Milliseconds) { CHECK(Milliseconds == 250); TraceDelays++; EtpEtwExiting = TRUE; }
#define PhSetThreadName(Handle, Name) ((VOID)0)
#define PhSetThreadBasePriority(Handle, Priority) ((VOID)0)
#define EtpEtwBufferCallback NULL
#define EtpEtwEventCallback NULL
#undef OpenTrace
#define OpenTrace FakeOpenTrace
#define ProcessTrace FakeProcessTrace
#define CloseTrace FakeCloseTrace
#define PhDelayExecution FakeDelay
#define GetLastError() TestTraceError
#include "etw.inc"

static VOID NTAPI DeleteProcess(PVOID Object, ULONG Flags)
{
    PPH_PROCESS_ITEM item = Object;
    PhClearReference(&item->ProcessName);
    PhClearReference(&item->FileName);
    PhClearReference(&item->PackageFullName);
    PhClearReference(&item->VersionInfo.ProductName);
    PhClearReference(&item->VersionInfo.CompanyName);
    PhClearReference(&item->ApplicationOwnerKey);
    PhClearReference(&item->ApplicationOwnerName);
    PhClearReference(&item->ApplicationOwnerDirectory);
    PhClearReference(&item->ServiceList);
    DeletedProcesses++;
}
static SID TestSid = { SID_REVISION, 1, SECURITY_NT_AUTHORITY, { 1 } };
static SID OtherSid = { SID_REVISION, 1, SECURITY_NT_AUTHORITY, { 2 } };
static PPH_PROCESS_NODE AddProcess(ULONG Pid, PCWSTR Path, PCWSTR Product, PCWSTR Company)
{
    PPH_PROCESS_NODE node = PhAllocateZero(sizeof(PH_PROCESS_NODE));
    PPH_PROCESS_ITEM item = PhCreateObjectZero(sizeof(PH_PROCESS_ITEM), TestProcessType);
    PhInitializeTreeNewNode(&node->Node);
    node->ProcessId = item->ProcessId = UlongToHandle(Pid);
    item->CreateTime.QuadPart = Pid;
    item->SessionId = 1;
    item->Sid = &TestSid;
    item->FileName = Path ? PhCreateString(Path) : NULL;
    item->ProcessName = Path ? PhGetBaseName(item->FileName) : PhCreateString(L"unknown");
    item->VersionInfo.ProductName = Product ? PhCreateString(Product) : NULL;
    item->VersionInfo.CompanyName = Company ? PhCreateString(Company) : NULL;
    node->ProcessItem = item;
    PhAddItemList(TestNodes, node);
    return node;
}
static VOID ResetNodes(VOID)
{
    PhInvalidateApplicationGroupSnapshot();
    for (ULONG i = 0; i < TestNodes->Count; i++)
    {
        PPH_PROCESS_NODE node = TestNodes->Items[i];
        PhDereferenceObject(node->ProcessItem);
        PhFree(node);
    }
    PhClearList(TestNodes);
}
static VOID AddInstall(PCWSTR Directory, PCWSTR Name)
{
    PPH_STRING directory = PhCreateString(Directory);
    PPH_STRING name = PhCreateString(Name);

    PhpAddApplicationInstall(directory, name);
    PhDereferenceObject(directory);
    PhDereferenceObject(name);
}
static VOID ExpectCounts(ULONG Groups, ULONG Members)
{
    PPH_LIST groups = PhCreateApplicationProcessGroupList(TestNodes);
    ULONG members = 0;
    if (groups->Count != Groups)
    {
        fprintf(stderr, "Expected %lu groups, got %lu for %lu nodes\n", Groups, groups->Count, TestNodes->Count);
        for (ULONG i = 0; i < TestNodes->Count; i++)
        {
            PPH_PROCESS_ITEM item = ((PPH_PROCESS_NODE)TestNodes->Items[i])->ProcessItem;
            PPH_STRING key, name;
            PhGetProcessApplicationIdentity(item, &key, &name);
            fwprintf(stderr, L"PID %lu path=%s key=%s\n", HandleToUlong(item->ProcessId), PhGetString(item->FileName), PhGetString(key));
            PhDereferenceObject(key); PhDereferenceObject(name);
        }
    }
    CHECK(groups->Count == Groups);
    for (ULONG i = 0; i < groups->Count; i++)
        members += ((PPH_PROCESS_GROUP)groups->Items[i])->Processes->Count;
    CHECK(members == Members);
    PhFreeProcessGroupList(groups);
}
static BOOLEAN SameIdentity(PPH_PROCESS_ITEM A, PPH_PROCESS_ITEM B)
{
    PPH_STRING ak, an, bk, bn;
    BOOLEAN equal;
    PhGetProcessApplicationIdentity(A, &ak, &an);
    PhGetProcessApplicationIdentity(B, &bk, &bn);
    equal = PhEqualString(ak, bk, TRUE);
    PhDereferenceObject(ak); PhDereferenceObject(an); PhDereferenceObject(bk); PhDereferenceObject(bn);
    return equal;
}
static VOID ClassifierTests(VOID)
{
    PPH_PROCESS_NODE a, b, c;
    PPH_STRING raw, normalized, key, name;
    raw = PhCreateString(L"  \"D:/Apps/Foo/\"  ");
    normalized = PhpNormalizeApplicationDirectory(raw);
    CHECK(normalized && PhEqualString2(normalized, L"D:\\Apps\\Foo", TRUE));
    PhDereferenceObject(raw); PhDereferenceObject(normalized);
    raw = PhCreateString(L"C:\\Program Files\\");
    CHECK(!PhpNormalizeApplicationDirectory(raw)); PhDereferenceObject(raw);
    a = AddProcess(10, L"D:\\Apps\\Foo\\main.exe", NULL, NULL);
    b = AddProcess(11, L"D:\\Apps\\Foo\\service.exe", NULL, NULL);
    b->ProcessItem->SessionId = 0; b->ProcessItem->Sid = &OtherSid;
    c = AddProcess(12, L"D:\\Apps\\FooBar\\main.exe", NULL, NULL);
    AddProcess(13, L"D:\\Apps\\Foo\\Nested\\main.exe", NULL, NULL);
    ExpectCounts(3, 4);
    CHECK(SameIdentity(a->ProcessItem, b->ProcessItem));
    CHECK(!SameIdentity(a->ProcessItem, c->ProcessItem));
    b->Node.Visible = FALSE;
    ExpectCounts(3, 3);
    CHECK(SameIdentity(a->ProcessItem, b->ProcessItem));
    PhAddItemList(TestNodes, a); ExpectCounts(3, 3); TestNodes->Count--;
    c->ProcessItem->State = PH_PROCESS_ITEM_REMOVED; ExpectCounts(2, 2);
    ResetNodes();
    a = AddProcess(20, L"D:\\Portable\\Writer\\writer.exe", L"Writer", L"Vendor");
    b = AddProcess(21, L"D:\\Portable\\Writer\\app-1.2.3\\bin\\worker.exe", L"Writer", L"Vendor");
    c = AddProcess(22, L"D:\\Portable\\Writer\\app-1.2.3\\bin\\alien.exe", L"Writer", L"OtherVendor");
    ExpectCounts(2, 3); CHECK(SameIdentity(a->ProcessItem, b->ProcessItem));
    CHECK(!SameIdentity(a->ProcessItem, c->ProcessItem)); ResetNodes();
    a = AddProcess(30, L"C:\\Windows\\System32\\a.exe", L"Windows", L"Microsoft");
    b = AddProcess(31, L"C:\\Windows\\System32\\b.exe", L"Windows", L"Microsoft");
    ExpectCounts(2, 2); ResetNodes();
    a = AddProcess(40, L"D:\\Apps\\Foo\\main.exe", NULL, NULL);
    b = AddProcess(41, L"C:\\Runtime\\msedgewebview2.exe", NULL, NULL);
    c = AddProcess(42, L"C:\\Runtime\\QtWebEngineProcess.exe", NULL, NULL);
    b->Parent = a; b->ProcessItem->ParentProcessId = a->ProcessId;
    c->Parent = b; c->ProcessItem->ParentProcessId = b->ProcessId;
    ExpectCounts(1, 3);
    a->ProcessItem->State = PH_PROCESS_ITEM_REMOVED; b->Parent = NULL;
    ExpectCounts(1, 2); CHECK(SameIdentity(b->ProcessItem, c->ProcessItem));
    ResetNodes();
    a = AddProcess(50, L"D:\\Apps\\Foo\\main.exe", NULL, NULL);
    b = AddProcess(51, L"C:\\Runtime\\msedgewebview2.exe", NULL, NULL);
    b->Parent = a; b->ProcessItem->ParentProcessId = a->ProcessId;
    b->ProcessItem->Sid = &OtherSid; ExpectCounts(2, 2);
    b->ProcessItem->Sid = &TestSid; b->ProcessItem->SessionId = 0; ExpectCounts(2, 2);
    b->ProcessItem->SessionId = 1; a->ProcessItem->CreateTime.QuadPart = 100; ExpectCounts(2, 2);
    a->ProcessItem->CreateTime.QuadPart = 50; b->ProcessItem->ParentProcessId = UlongToHandle(99); ExpectCounts(2, 2);
    b->ProcessItem->ParentProcessId = a->ProcessId; ExpectCounts(1, 2);
    ResetNodes();
    a = AddProcess(60, L"C:\\Windows\\System32\\svchost.exe", NULL, NULL);
    b = AddProcess(61, L"C:\\Windows\\System32\\svchost.exe", NULL, NULL);
    ExpectCounts(1, 2);
    PH_SERVICE_ITEM s1 = { 0 }, s2 = { 0 };
    s1.Name = PhCreateString(L"FooService"); s1.FileName = PhCreateString(L"D:\\Apps\\Foo\\service.dll");
    s2.Name = PhCreateString(L"OtherService"); s2.FileName = PhCreateString(L"D:\\Apps\\FooBar\\other.dll");
    a->ProcessItem->ServiceList = PhCreatePointerList(2); PhAddItemPointerList(a->ProcessItem->ServiceList, &s1);
    PhInvalidateApplicationGroupSnapshot();
    PhGetProcessApplicationIdentity(a->ProcessItem, &key, &name); CHECK(PhEqualString2(name, L"Foo", TRUE));
    PhDereferenceObject(key); PhDereferenceObject(name);
    ExpectCounts(2, 2); CHECK(!SameIdentity(a->ProcessItem, b->ProcessItem));
    PhAddItemPointerList(a->ProcessItem->ServiceList, &s2); PhInvalidateApplicationGroupSnapshot();
    PhGetProcessApplicationIdentity(a->ProcessItem, &key, &name); CHECK(PhStartsWithString2(key, L"host-image:", FALSE));
    PhDereferenceObject(key); PhDereferenceObject(name);
    ExpectCounts(1, 2); CHECK(SameIdentity(a->ProcessItem, b->ProcessItem));
    s1.ProcessId = b->ProcessId;
    PhGetServiceApplicationIdentity(&s1, &key, &name); CHECK(PhEqualString2(name, L"Foo", TRUE));
    PhDereferenceObject(key); PhDereferenceObject(name);
    PhDereferenceObject(s1.Name); PhDereferenceObject(s1.FileName); PhDereferenceObject(s2.Name); PhDereferenceObject(s2.FileName);
    ResetNodes();
    a = AddProcess(70, L"D:\\Apps\\Foo\\main.exe", NULL, NULL);
    PH_NETWORK_ITEM net = { 0 };
    net.ProcessId = a->ProcessId; net.ProcessItem = a->ProcessItem; net.CreateTime.QuadPart = 71;
    PhGetNetworkApplicationIdentity(&net, &key, &name); CHECK(PhEqualString2(name, L"Foo", TRUE));
    PhDereferenceObject(key); PhDereferenceObject(name);
    a->ProcessItem->State = PH_PROCESS_ITEM_REMOVED;
    b = AddProcess(70, L"D:\\Apps\\FooBar\\main.exe", NULL, NULL);
    net.ProcessItem = b->ProcessItem; b->ProcessItem->CreateTime.QuadPart = 100;
    PhInvalidateApplicationGroupSnapshot();
    PhGetNetworkApplicationIdentity(&net, &key, &name); CHECK(PhEqualString2(name, L"Foo", TRUE));
    PhDereferenceObject(key); PhDereferenceObject(name);
    PhClearReference(&net.ApplicationKey); PhClearReference(&net.ApplicationName);
    PhGetNetworkApplicationIdentity(&net, &key, &name); CHECK(wcsstr(key->Buffer, L"connection:") == key->Buffer);
    PhDereferenceObject(key); PhDereferenceObject(name); ResetNodes();
}

static VOID SharedHostClassifierTests(VOID)
{
    PPH_PROCESS_NODE a, b, c;
    PPH_STRING path, key, name, expected;
    PHP_APPLICATION_IDENTITY identity;
    const PCWSTR equivalentPaths[] =
    {
        L"c:\\windows\\system32\\svchost.exe",
        L"C:/Windows/System32/svchost.exe",
        L"C:\\Windows\\System32\\.\\svchost.exe",
        L"C:\\Windows\\Temp\\..\\System32\\svchost.exe",
        L"\\??\\C:\\Windows\\System32\\svchost.exe",
        L"\\\\?\\C:\\Windows\\System32\\svchost.exe"
    };
    const PCWSTR invalidPaths[] =
    {
        L"", L"svchost.exe", L"System32\\svchost.exe", L"C:svchost.exe",
        L"\\Windows\\System32\\svchost.exe", L"\\\\server\\svchost.exe",
        L"\\\\server\\\\svchost.exe", L"\\\\.\\pipe\\svchost.exe",
        L"\\Device\\svchost.exe", L"\\??\\svchost.exe", L"\\\\?\\C:svchost.exe"
    };

    a = AddProcess(300, L"C:\\Windows\\System32\\svchost.exe", NULL, NULL);
    b = AddProcess(301, L"C:\\Windows\\System32\\svchost.exe", NULL, NULL);
    for (ULONG i = 0; i < RTL_NUMBER_OF(equivalentPaths); i++)
    {
        PhMoveReference(&b->ProcessItem->FileName, PhCreateString(equivalentPaths[i]));
        PhInvalidateApplicationGroupSnapshot();
        ExpectCounts(1, 2); CHECK(SameIdentity(a->ProcessItem, b->ProcessItem));
    }
    PhMoveReference(&b->ProcessItem->FileName, PhCreateString(L"C:\\Windows\\System32\\svchost.exe"));
    PhpGetApplicationIdentity(a->ProcessItem, FALSE, &identity);
    CHECK(identity.SharedHost && !identity.Directory && !identity.Renderer);
    CHECK(PhStartsWithString2(identity.Key, L"host-image:", FALSE));
    expected = PhFormatString(PhLocalizeString(L"%s (shared host)"), L"svchost.exe");
    CHECK(PhEqualString(identity.Name, expected, FALSE)); PhDereferenceObject(expected);
    PhDereferenceObject(identity.Key); PhDereferenceObject(identity.Name);
    CHECK(!a->ProcessItem->ApplicationOwnerKey && !a->ProcessItem->ApplicationOwnerName &&
        !a->ProcessItem->ApplicationOwnerDirectory);

    b->ProcessItem->Sid = &OtherSid;
    PhInvalidateApplicationGroupSnapshot(); ExpectCounts(2, 2); CHECK(!SameIdentity(a->ProcessItem, b->ProcessItem));
    b->ProcessItem->Sid = &TestSid; b->ProcessItem->SessionId = 2;
    PhInvalidateApplicationGroupSnapshot(); ExpectCounts(2, 2); CHECK(!SameIdentity(a->ProcessItem, b->ProcessItem));
    b->ProcessItem->SessionId = 1;
    PhMoveReference(&b->ProcessItem->FileName, PhCreateString(L"C:\\Windows\\SysWOW64\\svchost.exe"));
    PhInvalidateApplicationGroupSnapshot(); ExpectCounts(2, 2); CHECK(!SameIdentity(a->ProcessItem, b->ProcessItem));
    PhMoveReference(&b->ProcessItem->FileName, PhCreateString(L"C:\\Windows\\System32\\svchost.exe"));
    a->ProcessItem->Sid = b->ProcessItem->Sid = NULL;
    PhInvalidateApplicationGroupSnapshot(); ExpectCounts(2, 2); CHECK(!SameIdentity(a->ProcessItem, b->ProcessItem));
    a->ProcessItem->Sid = b->ProcessItem->Sid = &TestSid;
    PhClearReference(&a->ProcessItem->FileName); PhClearReference(&b->ProcessItem->FileName);
    PhInvalidateApplicationGroupSnapshot(); ExpectCounts(2, 2); CHECK(!SameIdentity(a->ProcessItem, b->ProcessItem));

    for (ULONG i = 0; i < RTL_NUMBER_OF(invalidPaths); i++)
    {
        PhMoveReference(&a->ProcessItem->FileName, PhCreateString(invalidPaths[i]));
        PhMoveReference(&b->ProcessItem->FileName, PhCreateString(invalidPaths[i]));
        PhInvalidateApplicationGroupSnapshot();
        ExpectCounts(2, 2); CHECK(!SameIdentity(a->ProcessItem, b->ProcessItem));
    }
    ResetNodes();

    a = AddProcess(310, L"\\\\server\\share\\RuntimeBroker.exe", NULL, NULL);
    b = AddProcess(311, L"\\??\\UNC\\SERVER\\share\\RuntimeBroker.exe", NULL, NULL);
    c = AddProcess(312, L"\\\\?\\UNC\\server\\share\\RuntimeBroker.exe", NULL, NULL);
    ExpectCounts(1, 3); CHECK(SameIdentity(a->ProcessItem, b->ProcessItem));
    CHECK(SameIdentity(a->ProcessItem, c->ProcessItem)); ResetNodes();

    a = AddProcess(320, L"\\Device\\FixtureVolume\\Windows\\System32\\dllhost.exe", NULL, NULL);
    b = AddProcess(321, L"\\Device\\FixtureVolume\\Windows\\System32\\dllhost.exe", NULL, NULL);
    ExpectCounts(1, 2); CHECK(SameIdentity(a->ProcessItem, b->ProcessItem)); ResetNodes();
    a = AddProcess(330, L"\\SystemRoot\\System32\\dllhost.exe", NULL, NULL);
    path = PhGetFileName(a->ProcessItem->FileName);
    b = AddProcess(331, path->Buffer, NULL, NULL); PhDereferenceObject(path);
    ExpectCounts(1, 2); CHECK(SameIdentity(a->ProcessItem, b->ProcessItem)); ResetNodes();

    a = AddProcess(340, L"D:\\Apps\\Foo\\main.exe", NULL, NULL);
    b = AddProcess(341, L"C:\\Runtime\\msedgewebview2.exe", NULL, NULL);
    c = AddProcess(342, L"C:\\Runtime\\msedgewebview2.exe", NULL, NULL);
    ExpectCounts(2, 3); CHECK(SameIdentity(b->ProcessItem, c->ProcessItem));
    CHECK(!b->ProcessItem->ApplicationOwnerKey && !c->ProcessItem->ApplicationOwnerKey);
    b->Parent = a; b->ProcessItem->ParentProcessId = a->ProcessId;
    PhInvalidateApplicationGroupSnapshot(); ExpectCounts(2, 3);
    CHECK(SameIdentity(a->ProcessItem, b->ProcessItem)); CHECK(!SameIdentity(b->ProcessItem, c->ProcessItem));
    CHECK(b->ProcessItem->ApplicationOwnerKey &&
        PhStartsWithString2(b->ProcessItem->ApplicationOwnerKey, L"install:", FALSE));
    CHECK(!c->ProcessItem->ApplicationOwnerKey && !c->ProcessItem->ApplicationOwnerName &&
        !c->ProcessItem->ApplicationOwnerDirectory);
    a->ProcessItem->State = PH_PROCESS_ITEM_REMOVED; b->Parent = NULL;
    PhInvalidateApplicationGroupSnapshot(); ExpectCounts(2, 2);
    CHECK(!SameIdentity(b->ProcessItem, c->ProcessItem)); ResetNodes();

    path = PhCreateString(L"C:\\Windows\\System32\\svchost.exe");
    CHECK(!PhGetFileApplicationIdentity(path, &key, &name));
    CHECK(PhStartsWithString2(key, L"process:", FALSE));
    PhDereferenceObject(path); PhDereferenceObject(key); PhDereferenceObject(name);
    path = PhCreateString(L"C:\\Runtime\\msedgewebview2.exe");
    CHECK(!PhGetFileApplicationIdentity(path, &key, &name));
    PhDereferenceObject(path); PhDereferenceObject(key); PhDereferenceObject(name);
}

typedef struct _TEST_RECORD { PH_TREENEW_NODE Node; ULONG App; ULONG64 Value; BOOLEAN Available; FLOAT Decimal; BOOLEAN UpperCaseKey; } TEST_RECORD;
static BOOLEAN NTAPI RecordIdentity(PPH_TREENEW_NODE Node, PPH_STRING *Key, PPH_STRING *Name, PVOID Context)
{
    TEST_RECORD *record = (TEST_RECORD *)Node;
    *Key = PhFormatString(record->UpperCaseKey ? L"APP:%lu" : L"app:%lu", record->App); *Name = PhFormatString(L"Application %lu", record->App); return TRUE;
}
static VOID NTAPI RecordValue(PPH_LIST Nodes, PPH_APPLICATION_GROUP_VALUE Value, PVOID Context)
{
    if (Value->Column == 3)
    {
        Value->Type = PhApplicationGroupValueText;
        Value->Available = TRUE;
        Value->String = PhCreateString(L"fixture text");
        return;
    }
    Value->Type = Value->Column == 2 ? PhApplicationGroupValueDecimal : PhApplicationGroupValueSize;
    Value->Available = TRUE;
    for (ULONG i = 0; i < Nodes->Count; i++)
    {
        TEST_RECORD *record = Nodes->Items[i];
        Value->Integer += record->Value; Value->Decimal += record->Decimal;
        if (!record->Available) Value->Available = FALSE;
    }
}
static BOOLEAN NTAPI NativeCallback(HWND Window, PH_TREENEW_MESSAGE Message, PVOID P1, PVOID P2, PVOID Context)
{
    PPH_LIST records = Context;
    if (Message == TreeNewGetChildren) { CHECK(!((PPH_TREENEW_GET_CHILDREN)P1)->Node); NativeSortCalls++; }
    else if (Message == TreeNewGetNodeIcon)
    {
        CHECK(PhFindItemList(records, ((PPH_TREENEW_GET_NODE_ICON)P1)->Node) != ULONG_MAX); IconCalls++;
    }
    else CHECK(FALSE);
    return TRUE;
}
static VOID TreeTests(VOID)
{
    for (ULONG view = PhApplicationGroupServices; view <= PhApplicationGroupDisk; view++)
    {
        TEST_RECORD records[4] = { 0 };
        PPH_LIST nodes = PhCreateList(5);
        for (ULONG i = 0; i < 4; i++)
        {
            PhInitializeTreeNewNode(&records[i].Node); records[i].App = i < 2 ? 1 : i;
            records[i].UpperCaseKey = i == 1;
            records[i].Value = 0x100000000ULL + i; records[i].Available = TRUE;
            PhAddItemList(nodes, &records[i]);
        }
        records[3].Node.Visible = FALSE; PhAddItemList(nodes, &records[0]);
        PH_APPLICATION_TREE_CONFIG config = { 0 };
        config.Nodes = nodes; config.View = view; config.NameColumn = 0; config.NativeColumnCount = 4;
        config.NativeCallback = NativeCallback; config.IdentityCallback = RecordIdentity; config.ValueCallback = RecordValue; config.Context = nodes;
        PPH_APPLICATION_TREE_GROUPING grouping = PhCreateApplicationTreeGrouping(&config);
        PH_TREENEW_GET_CHILDREN roots = { 0 };
        CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewGetChildren, &roots, NULL, 1, DescendingSortOrder));
        CHECK(roots.NumberOfChildren == 2);
        PPHP_APPLICATION_TREE_GROUP first = (PPHP_APPLICATION_TREE_GROUP)roots.Children[0];
        CHECK(first->Children->Count == 2);
        CHECK(PhpQueryApplicationTreeValue(grouping, first, 1)->Integer == 0x200000001ULL);
        CHECK(!PhpQueryApplicationTreeValue(grouping, first, 1)->String);
        PH_TREENEW_GET_NODE_ICON icon = { 0 }; icon.Node = &first->Node;
        CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewGetNodeIcon, &icon, NULL, 1, DescendingSortOrder));
        PH_TREENEW_MOUSE_EVENT click = { 0 }; click.Node = &first->Node;
        CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewLeftDoubleClick, &click, NULL, 1, DescendingSortOrder)); CHECK(first->Node.Expanded);
        first->Node.Expanded = FALSE; PhExpandApplicationTreeNode(grouping, first->Children->Items[0]); CHECK(first->Node.Expanded);
        PH_TREENEW_GET_CELL_TEXT cell = { 0 }; cell.Node = &first->Node; cell.Id = 0;
        CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewGetCellText, &cell, NULL, 1, DescendingSortOrder)); CHECK(cell.Text.Length != 0);
        cell.Id = 1;
        CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewGetCellText, &cell, NULL, 1, DescendingSortOrder));
        PPH_STRING savedNumeric = PhReferenceObject(PhpQueryApplicationTreeValue(grouping, first, 1)->String);
        CHECK(savedNumeric && cell.Text.Buffer == savedNumeric->Buffer && cell.Text.Length != 0);
        CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewGetCellText, &cell, NULL, 1, DescendingSortOrder));
        CHECK(PhpQueryApplicationTreeValue(grouping, first, 1)->String == savedNumeric);
        PPH_STRING savedText = PhpQueryApplicationTreeValue(grouping, first, 3)->String;
        cell.Id = 3;
        CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewGetCellText, &cell, NULL, 1, DescendingSortOrder));
        CHECK(savedText && cell.Text.Buffer == savedText->Buffer && PhEqualString2(savedText, L"fixture text", FALSE));
        cell.Id = 0;
        cell.Node = &records[0].Node; CHECK(!PhHandleApplicationTreeGrouping(grouping, TreeNewGetCellText, &cell, NULL, 1, DescendingSortOrder));
        first->Node.Selected = records[0].Node.Selected = TRUE; PhRefreshApplicationTreeGroupings();
        CHECK(!first->Node.Selected && !records[0].Node.Selected);
        PPH_STRING label = PhReferenceObject(first->Label);
        PPH_APPLICATION_GROUP_VALUE slot = first->Values->Items[0];
        records[0].Available = FALSE;
        CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewGetChildren, &roots, NULL, 1, DescendingSortOrder));
        CHECK(((PPHP_APPLICATION_TREE_GROUP)roots.Children[0])->Children->Count == 1);
        CHECK(first->Label == label && first->Values->Items[0] == slot);
        PhDereferenceObject(label);
        CHECK(savedNumeric->Length != 0); // retained consumer survives cache rebuild
        PhDereferenceObject(savedNumeric);
        CHECK(!PhpQueryApplicationTreeValue(grouping, first, 1)->Available && !PhpQueryApplicationTreeValue(grouping, first, 1)->String);
        cell.Node = &first->Node; cell.Id = 1;
        CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewGetCellText, &cell, NULL, 1, DescendingSortOrder));
        CHECK(PhEqualString2(PhpQueryApplicationTreeValue(grouping, first, 1)->String, PhLocalizeString(L"N/A"), FALSE));
        cell.Id = 0;
        records[0].Decimal = NAN;
        CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewGetChildren, &roots, NULL, 2, DescendingSortOrder));
        CHECK(!PhpQueryApplicationTreeValue(grouping, first, 2)->Available);
        // Every retained header, including an empty header, remains recognized
        records[0].Node.Visible = records[1].Node.Visible = FALSE;
        CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewGetChildren, &roots, NULL, 1, NoSortOrder));
        CHECK(roots.NumberOfChildren == 1);
        cell.Node = &first->Node; CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewGetCellText, &cell, NULL, 1, NoSortOrder));
        TestGroupingEnabled = FALSE; CHECK(!PhHandleApplicationTreeGrouping(grouping, TreeNewGetChildren, &roots, NULL, 1, NoSortOrder)); TestGroupingEnabled = TRUE;
        CHECK(grouping->Groups->Count == 2);
        CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewGetChildren, &roots, NULL, 1, NoSortOrder));
        CHECK(grouping->Groups->Count == 1 && roots.NumberOfChildren == 1);
        PopupGrouping = grouping; DeleteInPopup = TRUE;
        PH_TREENEW_CONTEXT_MENU menu = { 0 }; menu.Node = roots.Children[0];
        records[2].Node.Visible = FALSE;
        CHECK(PhHandleApplicationTreeGrouping(grouping, TreeNewContextMenu, &menu, NULL, 1, NoSortOrder));
        CHECK(!PhpApplicationTreeViews); DeleteInPopup = FALSE;
        PhDereferenceObject(nodes);
    }
    CHECK(IconCalls == 3 && FocusCalls == 3 && StructureCalls == 3 && NativeSortCalls == 9);
}
static VOID GpuCounterTests(VOID)
{
    ETP_GPU_ADAPTER first = { { 10 }, 1, 0 }, second = { { 20 }, 1, 1 }, npu = { { 30 }, 1, 0 };
    PVOID items[] = { &first, &second };
    PH_LIST adapters = { 2, 2, items };
    PVOID npuItems[] = { &npu, &second };
    PH_LIST npus = { 2, 2, npuItems };
    HANDLE pid = UlongToHandle(4);
    ET_GPU_ENGINE_PERFCOUNTER engines[] = {
        // Instance, process, engine, adapter, raw time fields, percentage.
        { 1, 4, 0, 10, 0, 0, 50 },
        { 2, 4, 0, 10, 0, 0, 0 }, // Last instance wins for this process/engine.
        { 3, 8, 0, 10, 0, 0, 25 },
        { 4, 12, 0, 10, 0, 0, 12.5 },
        { 5, 4, 1, 10, 0, 0, 12.5 },
        { 6, 4, 0, 20, 0, 0, 25 },
        { 7, 4, 0, 30, 0, 0, 99 } // Outside the selected adapter list.
    };
    ET_GPU_PROCESS_PERFCOUNTER memory = { .ProcessId = 4, .AdapterLuid = 10 };
    ULONG64 shared, dedicated, commit, dedicatedCommitted, sharedCommitted;

    EtGpuCreatePerfCounterHashTables();
    PhAcquireQueuedLockExclusive(&EtGpuRunningTimeHashTableLock);
    for (ULONG i = 0; i < RTL_NUMBER_OF(engines); i++)
        EtPerfCounterProcessGpuEngineUtilizationCounter(&engines[i]);
    EtpSummarizeGpuEngines();
    // Zero usage cannot establish a memory row, even when an engine row exists.
    EtPerfCounterGpuProcessUtilizationCounter(&memory);
    memory.DedicatedCommitted = 9; // Only observable if the first sample wrongly created a row.
    EtPerfCounterGpuProcessUtilizationCounter(&memory);
    PhReleaseQueuedLockExclusive(&EtGpuRunningTimeHashTableLock);

    CHECK(EtpLookupTotalGpuUtilization(&adapters) == 0.875f); // Raw total includes the replaced 50.
    // Both adapters report eng_0. History uses global nodes, not the sum of matching local IDs.
    EtpGpuAdapterList = &adapters;
    EtpNpuAdapterList = &npus;
    CHECK(EtLookupTotalGpuEngineUtilization(0) == 0.375f);
    CHECK(EtLookupTotalGpuEngineUtilization(1) == 0.25f);
    CHECK(EtLookupTotalGpuEngineUtilization(0) + EtLookupTotalGpuEngineUtilization(1) == 0.625f);
    CHECK(EtLookupTotalGpuEngineUtilization(2) == 0);
    CHECK(EtLookupTotalNpuEngineUtilization(0) == 0.99f);
    CHECK(EtLookupTotalNpuEngineUtilization(1) == 0.25f);
    CHECK(EtLookupTotalNpuEngineUtilization(2) == 0);
    first.NodeCount = 2;
    second.FirstNodeIndex = 2;
    CHECK(EtLookupTotalGpuEngineUtilization(1) == 0.125f);
    CHECK(EtLookupTotalGpuEngineUtilization(2) == 0.25f);
    EtpGpuAdapterList = EtpNpuAdapterList = NULL;
    CHECK(EtLookupTotalGpuAdapterUtilization(first.AdapterLuid) == 0.25f);
    CHECK(EtLookupTotalGpuAdapterEngineUtilization(first.AdapterLuid, 0) == 0.25f);
    CHECK(EtLookupProcessGpuEngineUtilization(pid, first.AdapterLuid, 0) == 0.0f);
    CHECK(EtpLookupProcessGpuUtilization(&adapters, pid) == 0.375f);
    CHECK(!EtpLookupProcessGpuMemoryCounters(&adapters, pid, &shared, &dedicated, &commit, &dedicatedCommitted, &sharedCommitted));

    PhAcquireQueuedLockExclusive(&EtGpuRunningTimeHashTableLock);
    memory.SharedUsage = 0x100000000ULL;
    EtPerfCounterGpuProcessUtilizationCounter(&memory);
    memory.AdapterLuid = 20;
    memory.SharedUsage = 7;
    EtPerfCounterGpuProcessUtilizationCounter(&memory);
    PhReleaseQueuedLockExclusive(&EtGpuRunningTimeHashTableLock);
    CHECK(EtpLookupProcessGpuMemoryCounters(&adapters, pid, &shared, &dedicated, &commit, &dedicatedCommitted, &sharedCommitted));
    CHECK(shared == 0x100000007ULL && dedicatedCommitted == 18);
    CHECK(EtpLookupProcessGpuUtilization(&adapters, pid) == 0.375f);

    PhAcquireQueuedLockExclusive(&EtGpuRunningTimeHashTableLock);
    EtGpuResetHashtables(FALSE);
    PhReleaseQueuedLockExclusive(&EtGpuRunningTimeHashTableLock);
    CHECK(EtpLookupProcessGpuUtilization(&adapters, pid) == 0);
    EtGpuDeletePerfCounterHashTables();
}

static VOID NetworkEndpointTests(VOID)
{
    for (ULONG i = 0; i < 4; i++)
    {
        ULONG family = (i & 1) ? PH_NETWORK_TYPE_IPV6 : PH_NETWORK_TYPE_IPV4;
        BOOLEAN udp = !!(i & 2);
        ET_ETW_NETWORK_EVENT event = { 0 };
        PH_NETWORK_ITEM wildcard = { 0 }, exact = { 0 };

        event.ProtocolType = family | (udp ? PH_PROTOCOL_TYPE_UDP : PH_PROTOCOL_TYPE_TCP);
        event.ClientId.UniqueProcess = UlongToHandle(12);
        event.LocalEndpoint.Address.Type = family;
        event.LocalEndpoint.Address.Ipv6[family == PH_NETWORK_TYPE_IPV4 ? 3 : 15] = 7;
        event.LocalEndpoint.Port = 100;
        event.RemoteEndpoint.Address.Type = family;
        event.RemoteEndpoint.Address.Ipv6[0] = 42;
        event.RemoteEndpoint.Port = 200;
        wildcard.ProtocolType = event.ProtocolType;
        wildcard.ProcessId = event.ClientId.UniqueProcess;
        wildcard.LocalEndpoint.Address.Type = family;
        wildcard.LocalEndpoint.Port = event.LocalEndpoint.Port;
        if (!udp)
            wildcard.RemoteEndpoint = event.RemoteEndpoint;

        exact = wildcard;
        exact.LocalEndpoint = event.LocalEndpoint;
        CHECK(!EtpReferenceNetworkItem(&event));
        PhAddEntryHashSet(PhNetworkHashSet, PH_HASH_SET_SIZE(PhNetworkHashSet), &wildcard.HashEntry,
            PhpHashNetworkKey(wildcard.ProtocolType, &wildcard.LocalEndpoint, &wildcard.RemoteEndpoint, wildcard.ProcessId));
        CHECK(EtpReferenceNetworkItem(&event) == &wildcard);
        event.ClientId.UniqueProcess = UlongToHandle(16);
        CHECK(!EtpReferenceNetworkItem(&event));
        event.ClientId.UniqueProcess = wildcard.ProcessId;
        event.LocalEndpoint.Port++;
        CHECK(!EtpReferenceNetworkItem(&event));
        event.LocalEndpoint.Port--;
        event.RemoteEndpoint.Port++;
        CHECK(EtpReferenceNetworkItem(&event) == (udp ? &wildcard : NULL));
        event.RemoteEndpoint.Port--;
        PhAddEntryHashSet(PhNetworkHashSet, PH_HASH_SET_SIZE(PhNetworkHashSet), &exact.HashEntry,
            PhpHashNetworkKey(exact.ProtocolType, &exact.LocalEndpoint, &exact.RemoteEndpoint, exact.ProcessId));
        CHECK(EtpReferenceNetworkItem(&event) == &exact);
        event.LocalEndpoint = wildcard.LocalEndpoint;
        CHECK(EtpReferenceNetworkItem(&event) == &wildcard);
        PhRemoveEntryHashSet(PhNetworkHashSet, PH_HASH_SET_SIZE(PhNetworkHashSet), &wildcard.HashEntry);
        CHECK(!EtpReferenceNetworkItem(&event));
        PhRemoveEntryHashSet(PhNetworkHashSet, PH_HASH_SET_SIZE(PhNetworkHashSet), &exact.HashEntry);
    }
}

static ULONG FilterFrees;
static LONG PendingFilter;
static VOID FreeFilter(PVOID Entry) { FilterFrees++; PhFree(Entry); }

#define PhInitializeTreeNewFilterSupport TestInitFilters
#define PhDeleteTreeNewFilterSupport TestDeleteFilters
#define PhAddTreeNewFilter TestAddFilter
#define PhRemoveTreeNewFilter TestRemoveFilter
#define PhApplyTreeNewFiltersToNode TestFilterNode
#define PhApplyTreeNewFilters TestApplyFilters
#define PhFree FreeFilter
#include "filters.inc"
#undef PhFree
#define PhSetTimer(Window, Id, Interval, Procedure) ((VOID)0)
#define PhKillTimer(Window, Id) ((Id) == PH_MEMSTRINGS_FILTER_TIMER && InterlockedExchange(&PendingFilter, FALSE))
#define PhEmCallObjectOperation(Type, Object, Operation) ((VOID)0)
#define PhpReadDialogTemplateTitle(Instance, Template) PhCreateString(L"Page")
#define PhGetImageListIcon(Index, Large) NULL
#define PhpProcessPropertiesNewInitialized NULL
#define PhpProcessPropertiesNewPreTranslate NULL
#define PhPropSheetNewShowModal(Sheet) CHECK((Sheet)->PageCount == 2)
#include "refresh.inc"
#undef PhPropSheetNewShowModal
#undef PhpProcessPropertiesNewPreTranslate
#undef PhpProcessPropertiesNewInitialized
#undef PhGetImageListIcon
#undef PhpReadDialogTemplateTitle
#undef PhEmCallObjectOperation
#undef PhSetTimer
#undef PhKillTimer

static VOID SnapshotLookupTests(VOID)
{
    PH_THREAD_PROVIDER threads = { 0 };
    PH_THREAD_ITEM thread = { 0 }, *pt = &thread;
    SYSTEM_THREAD_INFORMATION rows[2] = { 0 };
    PH_MODULE_PROVIDER modules = { 0 };
    PH_MODULE_ITEM module = { 0 }, *pm = &module;
    PH_MODULE_INFO info = { 0 };
    PH_ARRAY snapshot;
    PH_SERVICE_ITEM service = { 0 }, *ps = &service;
    ENUM_SERVICE_STATUS_PROCESS entry = { 0 };
    PH_HANDLE_PROVIDER handles = { 0 };
    PH_HANDLE_ITEM handle = { 0 };
    SYSTEM_HANDLE_TABLE_ENTRY_INFO_EX value = { 0 };

    threads.ProcessId = UlongToHandle(40);
    threads.ThreadHashtable = PhCreateHashtable(sizeof(pt), PhpThreadHashtableEqualFunction, PhpThreadHashtableHashFunction, 2);
    thread.ThreadId = rows[0].ClientId.UniqueThread = UlongToHandle(88);
    thread.CreateTime.QuadPart = 12;
    rows[0].CreateTime.QuadPart = 13;
    rows[1].ClientId.UniqueThread = UlongToHandle(92);
    PhAddEntryHashtable(threads.ThreadHashtable, &pt);
    PhpMarkSnapshotThreads(&threads, rows, 2);
    CHECK(!thread.PresentInSnapshot && !PhpLookupThreadItem(&threads, rows[1].ClientId.UniqueThread));
    rows[0].CreateTime.QuadPart = 12;
    PhpMarkSnapshotThreads(&threads, rows, 2);
    CHECK(thread.PresentInSnapshot);
    thread.PresentInSnapshot = FALSE;
    rows[0].CreateTime.QuadPart = 0;
    PhpMarkSnapshotThreads(&threads, rows, 1);
    CHECK(thread.PresentInSnapshot);
    thread.PresentInSnapshot = FALSE;
    threads.ProcessId = SYSTEM_IDLE_PROCESS_ID;
    rows[0].CreateTime.QuadPart = 14;
    PhpMarkSnapshotThreads(&threads, rows, 1);
    CHECK(thread.PresentInSnapshot);
    PhDereferenceObject(threads.ThreadHashtable);

    modules.ModuleHashtable = PhCreateHashtable(sizeof(pm), PhpModuleHashtableEqualFunction, PhpModuleHashtableHashFunction, 2);
    module.BaseAddress = info.BaseAddress = &module;
    module.FileName = info.FileName = PhCreateString(L"bin\\Module.dll");
    info.Name = PhCreateString(L"Module.dll");
    PhAddEntryHashtable(modules.ModuleHashtable, &pm);
    PhInitializeArray(&snapshot, sizeof(info), 1);
    CHECK(PhpEnumModulesCallback(&info, &snapshot));
    info.EnclaveBaseAddress = &info;
    CHECK(PhpEnumModulesCallback(&info, &snapshot));
    CHECK(snapshot.Count == 2 && PhGetObjectRefCount(info.FileName) == 3);
    CHECK(PhpLookupModuleItem(&modules, PhItemArray(&snapshot, 0)) == &module);
    CHECK(!PhpLookupModuleItem(&modules, PhItemArray(&snapshot, 1)));
    info.EnclaveBaseAddress = NULL;
    info.FileName = PhCreateString(L"bin\\module.dll");
    CHECK(!PhpLookupModuleItem(&modules, &info));
    PhDereferenceObject(info.FileName);
    for (ULONG i = 0; i < snapshot.Count; i++)
    {
        PPH_MODULE_INFO row = PhItemArray(&snapshot, i);
        PhDereferenceObject(row->Name);
        PhDereferenceObject(row->FileName);
    }
    PhDeleteArray(&snapshot);
    CHECK(PhGetObjectRefCount(info.Name) == 1 && PhGetObjectRefCount(module.FileName) == 1);
    PhDereferenceObject(info.Name);
    PhDereferenceObject(module.FileName);
    PhDereferenceObject(modules.ModuleHashtable);

    PhServiceHashtable = PhCreateHashtable(sizeof(ps), PhpServiceHashtableEqualFunction, PhpServiceHashtableHashFunction, 2);
    PhInitializeStringRef(&service.Key, L"DemoSvc");
    PhAddEntryHashtable(PhServiceHashtable, &ps);
    entry.lpServiceName = L"dEMOsVC";
    CHECK(PhpLookupServiceEntry(&entry) == &service);
    entry.lpServiceName = L"DemoSvc2";
    CHECK(!PhpLookupServiceEntry(&entry));
    PhClearReference(&PhServiceHashtable);

    handles.HandleHashSetSize = 2;
    handles.HandleHashSet = PhCreateHashSet(handles.HandleHashSetSize);
    handle.Handle = value.HandleValue = UlongToHandle(4);
    handle.ProcessId = value.UniqueProcessId = UlongToHandle(40);
    handle.TypeIndex = value.ObjectTypeIndex = 2;
    handle.GrantedAccess = value.GrantedAccess = 7;
    PhpAddHandleItem(&handles, &handle);
    CHECK(PhpLookupHandleItem(&handles, value.HandleValue) == &handle);
    CHECK(!PhpLookupHandleItem(&handles, UlongToHandle(12)));
    CHECK(PhpMatchesHandleSnapshot(&handle, &value));
    value.GrantedAccess++;
    CHECK(!PhpMatchesHandleSnapshot(&handle, &value));
    value.GrantedAccess--;
    handle.Object = value.Object = &handle;
    CHECK(PhpMatchesHandleSnapshot(&handle, &value));
    value.Object = &value;
    CHECK(!PhpMatchesHandleSnapshot(&handle, &value));
    value.Object = NULL;
    CHECK(!PhpMatchesHandleSnapshot(&handle, &value));
    value.Object = handle.Object;
    value.GrantedAccess++;
    CHECK(!PhpMatchesHandleSnapshot(&handle, &value));
    value.GrantedAccess--;
    value.ObjectTypeIndex++;
    CHECK(!PhpMatchesHandleSnapshot(&handle, &value));
    value.ObjectTypeIndex--;
    value.UniqueProcessId = UlongToHandle(44);
    CHECK(!PhpMatchesHandleSnapshot(&handle, &value));
    value.UniqueProcessId = handle.ProcessId;
    value.HandleAttributes++;
    CHECK(PhpMatchesHandleSnapshot(&handle, &value));
    PhFree(handles.HandleHashSet);
}

static BOOLEAN NTAPI OddRow(PPH_TREENEW_NODE Node, PVOID Context)
{
    return ((PPH_MEMSTRINGS_NODE)Node)->Index & 1;
}

static VOID ModuleNodeLifetimeTests(VOID)
{
    PH_MODULE_LIST_CONTEXT list = { 0 };
    PPH_MODULE_NODE root = PhAllocateZero(sizeof(PH_MODULE_NODE));
    PPH_MODULE_NODE leaf = PhAllocateZero(sizeof(PH_MODULE_NODE));
    PPH_LIST children = PhCreateList(1);
    PPH_LIST empty = PhCreateList(1);

    list.NodeRootList = PhCreateList(1);
    root->ModuleItem = PhCreateAlloc(sizeof(PH_MODULE_ITEM));
    leaf->ModuleItem = PhCreateAlloc(sizeof(PH_MODULE_ITEM));
    root->Children = PhReferenceObject(children);
    leaf->Children = PhReferenceObject(empty);
    leaf->Parent = root;
    PhAddItemList(list.NodeRootList, root);
    PhAddItemList(children, leaf);

    PhpDestroyModuleNode(&list, root);
    CHECK(PhGetObjectRefCount(children) == 1);
    CHECK(list.NodeRootList->Count == 1 && list.NodeRootList->Items[0] == leaf && !leaf->Parent);
    PhpDestroyModuleNode(&list, leaf);
    CHECK(PhGetObjectRefCount(empty) == 1 && list.NodeRootList->Count == 0);
    PhDereferenceObject(empty);
    PhDereferenceObject(children);
    PhDereferenceObject(list.NodeRootList);
}

static VOID PropertyPageLifetimeTests(VOID)
{
    PPH_OBJECT_TYPE sheetType = PhCreateObjectType(L"FixtureSheet", 0, PhpProcessPropContextDeleteProcedure);
    PPH_OBJECT_TYPE pageType = PhCreateObjectType(L"FixturePage", 0, PhpProcessPropPageContextDeleteProcedure);
    PH_OBJECT_TYPE_INFORMATION info;

    for (ULONG retain = 0; retain < 2; retain++)
    {
        PPH_PROCESS_PROPCONTEXT sheet = PhCreateObjectZero(sizeof(PH_PROCESS_PROPCONTEXT), sheetType);
        PPH_PROCESS_PROPPAGECONTEXT held = NULL;

        sheet->Title = PhCreateString(L"fixture");
        sheet->ProcessItem = PhCreateAlloc(sizeof(PH_PROCESS_ITEM));
        sheet->PropSheetNewPages = PhAllocateZero(2 * sizeof(PH_PROPSHEETNEW_PAGE));
        sheet->PropSheetNewPageContexts = PhAllocateZero(2 * sizeof(PVOID));
        sheet->PropSheetNewPageTitles = PhAllocateZero(2 * sizeof(PVOID));

        for (ULONG i = 0; i < 2; i++)
        {
            PPH_PROCESS_PROPPAGECONTEXT page = PhCreateObjectZero(sizeof(PH_PROCESS_PROPPAGECONTEXT), pageType);
            CHECK(PhAddProcessPropPage(sheet, page));
            if (retain && !i) held = PhReferenceObject(page);
        }

        CHECK(PhGetObjectRefCount(sheet) == 3);
        TestModalHost(sheet);
        PhGetObjectTypeInformation(pageType, &info);
        CHECK(info.NumberOfObjects == retain);
        PhGetObjectTypeInformation(sheetType, &info);
        CHECK(info.NumberOfObjects == retain);
        if (held)
        {
            CHECK(held->PropContext == sheet && PhGetObjectRefCount(sheet) == 1);
            CHECK(!((PPH_PROCESS_PROPPAGECONTEXT *)sheet->PropSheetNewPageContexts)[0]);
            PhDereferenceObject(held);
            PhGetObjectTypeInformation(sheetType, &info);
            CHECK(info.NumberOfObjects == 0);
            PhGetObjectTypeInformation(pageType, &info);
            CHECK(info.NumberOfObjects == 0);
        }
    }
}

static VOID MemoryRowTests(VOID)
{
    PPH_MEMORY_NODE memory = PhAllocateZero(sizeof(PH_MEMORY_NODE));
    PPH_STRING formatted = PhCreateString(L"15");
    PH_TREENEW_GET_CELL_TEXT cell = { 0 };

    memory->MemoryItem = PhCreateAlloc(sizeof(PH_MEMORY_ITEM));
    memory->OriginalPagesText = PhReferenceObject(formatted);
    cell.Node = &memory->Node;
    cell.Text = formatted->sr;
    PhpCacheTreeNewText(&cell, PHMMTLC_MODIFIED_PAGES + 1, PHMMTLC_MAXIMUM);
    CHECK(cell.Node->TextCacheSize == PHMMTLC_MODIFIED_PAGES + 1);
    cell.Node->TextCache[0] = cell.Text;
    cell.Id = PHMMTLC_PRIORITY;
    PhpCacheTreeNewText(&cell, PHMMTLC_MODIFIED_PAGES + 1, PHMMTLC_MAXIMUM);
    CHECK(cell.Node->TextCacheSize == PHMMTLC_MAXIMUM);
    CHECK(cell.Node->TextCache[0].Buffer == formatted->Buffer && !cell.Node->TextCache[cell.Id].Buffer);
    PhpDestroyMemoryNode(memory);
    CHECK(PhGetObjectRefCount(formatted) == 1);
    PhDereferenceObject(formatted);
}

// Thirteen non-overlapping synthetic regions, no live process or UI.
static LONG RegionReads[13];
static ULONG WorkerAttempts, FailMask, SearchCompletions;

static NTSTATUS TestQueryRegion(PVOID Address, PMEMORY_BASIC_INFORMATION Region)
{
    if ((ULONG_PTR)Address >= sizeof(RegionReads))
        return STATUS_NO_MORE_ENTRIES;

    memset(Region, 0, sizeof(*Region));
    Region->BaseAddress = Address;
    Region->RegionSize = sizeof(LONG);
    Region->State = MEM_COMMIT;
    Region->Type = MEM_PRIVATE;
    return STATUS_SUCCESS;
}

static NTSTATUS TestReadRegion(PVOID Address, PVOID Buffer, SIZE_T Length, PSIZE_T Read)
{
    if ((ULONG_PTR)Address >= sizeof(RegionReads) || Length != sizeof(LONG))
        return STATUS_INVALID_PARAMETER;
    InterlockedIncrement(&RegionReads[(ULONG_PTR)Address / sizeof(LONG)]);
    memset(Buffer, 0, Length);
    *Read = Length;
    return STATUS_SUCCESS;
}

static NTSTATUS TestStartWorker(PHANDLE Thread, PUSER_THREAD_START_ROUTINE Start, PVOID Context)
{
    if ((1u << WorkerAttempts++) & FailMask)
        return STATUS_INSUFFICIENT_RESOURCES;
    return PhCreateThreadEx(Thread, Start, Context);
}

#define NtQueryVirtualMemory(Handle, Address, Class, Info, Length, Return) TestQueryRegion(Address, Info)
#define PhReadVirtualMemory(Handle, Address, Buffer, Length, Read) TestReadRegion(Address, Buffer, Length, Read)
#define PhCreateThreadEx TestStartWorker
#define PostMessageW(Window, Message, W, L) (SearchCompletions++)
#include "workers.inc"
#undef PostMessageW
#undef PhCreateThreadEx
#undef PhReadVirtualMemory
#undef NtQueryVirtualMemory

static VOID StringWorkerTests(VOID)
{
    PH_MEMSTRINGS_CONTEXT context = { 0 };
    const ULONG failures[] = { 0, 5, ULONG_MAX, 0 };

    context.Settings.Private = TRUE;
    context.Settings.MinimumLength = 10;
    for (ULONG i = 0; i < RTL_NUMBER_OF(failures); i++)
    {
        memset(RegionReads, 0, sizeof(RegionReads));
        WorkerAttempts = SearchCompletions = 0;
        FailMask = failures[i];
        context.ThreadCount = i == 3 ? 1 : 4;
        CHECK(NT_SUCCESS(PhpMemorySearchStringsThread(&context)));
        CHECK(SearchCompletions == 1 && WorkerAttempts == context.ThreadCount - 1);
        for (ULONG j = 0; j < RTL_NUMBER_OF(RegionReads); j++)
            CHECK(RegionReads[j] == 1);
    }
}

static VOID StringViewTests(VOID)
{
    PH_MEMSTRINGS_CONTEXT source = { 0 }, copy = { 0 }, other = { 0 };
    PH_MEMSTRINGS_SEARCH_CONTEXT worker = { 0 };
    PH_STRINGREF text = PH_STRINGREF_INIT(L"Sample \x8fde\x63a5");
    PPH_MEMSTRINGS_NODE first, clone;
    PPH_TN_FILTER_ENTRY filter;
    PPH_STRING formatted = PhCreateString(L"1");
    ULONG structures = StructureCalls;

    worker.TreeContext = &source;
    source.SearchResults = PhCreateList(1);
    source.NodeList = PhCreateList(1);
    source.StringArenaList = PhCreateList(1);
    PhInitializeTreeNewFilterSupport(&source.FilterSupport, NULL, source.NodeList);
    filter = PhAddTreeNewFilter(&source.FilterSupport, OddRow, NULL);
    PhAddTreeNewFilter(&source.FilterSupport, OddRow, NULL);
    PhRemoveTreeNewFilter(&source.FilterSupport, filter);
    CHECK(FilterFrees == 1);
    PhpAddPendingMemoryStringsNodes(&source);
    CHECK(StructureCalls == structures);
    for (ULONG i = 0; i < 2; i++)
    {
        for (ULONG j = 0; j < 300; j++)
            worker.LocalBatch[worker.LocalBatchCount++] = PhpAllocateStringNode(&worker, &text);
        PhpFlushLocalStringsBatch(&worker);
        PhpAddPendingMemoryStringsNodes(&source);
        CHECK(!source.SearchResults->Count && !source.NeedsSort);
    }
    CHECK(source.NodeList->Count == 600 && StructureCalls == structures + 2);
    CHECK(worker.StringBufferCapacity == 64 * 1024 && source.SlabHead->Next);
    first = source.NodeList->Items[0];
    first->Node.Selected = TRUE;
    first->Address = &source;
    first->IndexText = PhReferenceObject(formatted);
    source.NeedsSort = TRUE;
    source.TreeNewSortOrder = DescendingSortOrder;
    PhpSortMemoryStrings(&source);
    // Copy immediately after typing, while the visible rows still reflect the old filter.
    ((PPH_MEMSTRINGS_NODE)source.NodeList->Items[0])->Node.Visible = TRUE; // even index
    PendingFilter = TRUE;
    PhpCopyFilteredMemoryStringsNodes(&source, &copy);
    CHECK(!PendingFilter && StructureCalls == structures + 3);
    CHECK(copy.NodeList->Count == 300 && copy.NeedsSort);
    CHECK(((PPH_MEMSTRINGS_NODE)copy.NodeList->Items[0])->Index == 599);
    copy.TreeNewSortOrder = AscendingSortOrder;
    PhpSortMemoryStrings(&copy);
    clone = copy.NodeList->Items[0];
    CHECK(!copy.NeedsSort && clone != first && clone->Index == 1 && clone->Address == &source);
    CHECK(!clone->Node.Selected && !clone->IndexText && clone->StringRef.Buffer != first->StringRef.Buffer);

    // Close a second filtered view first. Neither window can own the other's storage.
    PhpCopyFilteredMemoryStringsNodes(&source, &other);
    CHECK(StructureCalls == structures + 3 && other.NodeList->Count == 300);
    PhpClearMemoryStringsNodeList(other.NodeList);
    PhpFreeMemoryStringsStorage(&other);
    PhDereferenceObject(other.NodeList);
    CHECK(PhEqualStringRef(&first->StringRef, &text, FALSE) && PhGetObjectRefCount(formatted) == 2);

    {
        static WCHAR buffer[8192];
        PH_STRINGREF large = { sizeof(buffer), buffer };

        buffer[RTL_NUMBER_OF(buffer) - 1] = L'X';
        for (ULONG i = 0; i < 8; i++)
        {
            PPH_MEMSTRINGS_NODE node = PhpAllocateStringNode(&worker, &large);

            CHECK(PhEqualStringRef(&node->StringRef, &large, FALSE) && !node->StringRef.Buffer[RTL_NUMBER_OF(buffer)]);
        }
        CHECK(worker.StringBufferCapacity == 128 * 1024 && source.StringArenaList->Count == 2);
        CHECK(PhEqualStringRef(&first->StringRef, &text, FALSE));
    }

    PhpClearMemoryStringsNodeList(source.NodeList);
    PhpFreeMemoryStringsStorage(&source);
    CHECK(!source.SlabHead && !source.StringArenaList && PhGetObjectRefCount(formatted) == 1);
    for (ULONG i = 0; i < copy.NodeList->Count; i++)
    {
        clone = copy.NodeList->Items[i];
        CHECK(clone->Index == 2 * i + 1 && PhEqualStringRef(&clone->StringRef, &text, FALSE));
        CHECK(!clone->StringRef.Buffer[text.Length / sizeof(WCHAR)]);
    }
    PhDeleteTreeNewFilterSupport(&source.FilterSupport);
    PhDeleteTreeNewFilterSupport(&source.FilterSupport);
    CHECK(FilterFrees == 2);
    PhpClearMemoryStringsNodeList(copy.NodeList);
    PhpFreeMemoryStringsStorage(&copy);
    PhDereferenceObject(formatted);
    PhDereferenceObject(source.SearchResults);
    PhDereferenceObject(source.NodeList);
    PhDereferenceObject(copy.NodeList);
}

#undef PhInitializeTreeNewFilterSupport
#undef PhDeleteTreeNewFilterSupport
#undef PhAddTreeNewFilter
#undef PhRemoveTreeNewFilter
#undef PhApplyTreeNewFiltersToNode
#undef PhApplyTreeNewFilters

static VOID ConnectionSnapshotTests(VOID)
{
    PH_NETWORK_ITEM item = { 0 };
    PH_NETWORK_CONNECTION rows[3] = { 0 };
    PPH_NETWORK_ITEM matches[3];
    PPH_LIST removed;

    item.ProcessId = UlongToHandle(80);
    item.ProtocolType = PH_NETWORK_PROTOCOL_UDP4;
    item.LocalEndpoint.Address.Type = PH_NETWORK_TYPE_IPV4;
    item.LocalEndpoint.Port = 53;
    item.CreateTime.QuadPart = 100;
    PhAddEntryHashSet(PhNetworkHashSet, PH_HASH_SET_SIZE(PhNetworkHashSet), &item.HashEntry,
        PhpHashNetworkKey(item.ProtocolType, &item.LocalEndpoint, &item.RemoteEndpoint, item.ProcessId));
    rows[0].ProtocolType = item.ProtocolType;
    rows[0].ProcessId = item.ProcessId;
    rows[0].LocalEndpoint = item.LocalEndpoint;
    rows[0].CreateTime = item.CreateTime;
    rows[1] = rows[2] = rows[0];
    rows[1].CreateTime.QuadPart++;
    CHECK(!PhpMatchNetworkConnections(rows, 3, matches));
    CHECK(matches[0] == &item && !matches[1] && matches[2] == &item);
    removed = PhpMatchNetworkConnections(&rows[1], 1, matches);
    CHECK(!matches[0] && removed && removed->Count == 1 && removed->Items[0] == &item);
    PhDereferenceObject(removed);
    CHECK(!PhpMatchNetworkConnections(rows, 1, matches) && matches[0] == &item);
    removed = PhpMatchNetworkConnections(NULL, 0, NULL);
    CHECK(removed && removed->Count == 1 && removed->Items[0] == &item);
    PhDereferenceObject(removed);
    PhRemoveEntryHashSet(PhNetworkHashSet, PH_HASH_SET_SIZE(PhNetworkHashSet), &item.HashEntry);
}

static VOID SampleCacheTests(VOID)
{
    ET_NETWORK_BLOCK network = { 0 };
    InitializeListHead(&EtNetworkBlockListHead);
    InsertTailList(&EtNetworkBlockListHead, &network.ListEntry);
    network.ReceiveRaw = 400;
    network.SendCount = 5;
    network.TextCacheValid = MAXULONG;
    EtEtwNetworkItemsUpdatedCallback(NULL, NULL);
    CHECK(network.HaveFirstSample && !network.TextCacheValid);
    CHECK(!network.ReceiveRawDelta.Delta && !network.SendDelta.Delta);
    network.ReceiveRaw += 150;
    network.SendCount++;
    EtEtwNetworkItemsUpdatedCallback(NULL, NULL);
    CHECK(network.ReceiveRawDelta.Delta == 150 && network.SendDelta.Delta == 1);
    network.TextCacheValid = MAXULONG;
    EtEtwNetworkItemsUpdatedCallback(NULL, NULL);
    CHECK(!network.TextCacheValid && !network.ReceiveRawDelta.Delta && !network.SendDelta.Delta);
    RemoveEntryList(&network.ListEntry);

    ET_PROCESS_BLOCK process = { 0 };
    ET_GPU_COLUMN_TEXT cells[2] = { 0 };
    PH_FORMAT format;
    process.GpuNodesTextCache = cells;
    process.GpuTextColumnCount = RTL_NUMBER_OF(cells);
    process.TextCacheValid = 1ULL << ETPRTNC_MAXIMUM;
    cells[0].Valid = cells[1].Valid = TRUE;
    PhInitFormatI64U(&format, 12345);
    cells[1].Length = EtFormatCellText(&format, 1, &cells[1].Buffer);
    CHECK(cells[1].Length == 5 * sizeof(WCHAR) && !wcscmp(cells[1].Buffer, L"12345"));
    PWSTR buffer = cells[1].Buffer;
    EtInvalidateProcessTextCache(&process);
    CHECK(!process.TextCacheValid && !cells[0].Valid && !cells[1].Valid);
    PhInitFormatI64U(&format, 1);
    CHECK(EtFormatCellText(&format, 1, &cells[1].Buffer) == sizeof(WCHAR));
    CHECK(!cells[0].Buffer && cells[1].Buffer == buffer && !wcscmp(buffer, L"1"));
    PhFree(buffer);
}

static VOID TelemetryTests(VOID)
{
    PPH_PROCESS_NODE a = AddProcess(80, L"D:\\Apps\\Foo\\main.exe", NULL, NULL);
    PPH_PROCESS_NODE b = AddProcess(81, L"D:\\Apps\\Foo\\service.exe", NULL, NULL);
    SampleProcesses[0] = a->ProcessItem; SampleProcesses[1] = b->ProcessItem;
    EXTENDEDTOOLS_PROCESS_IO io;
    PET_STATISTICS_RANGE range = &ProcessSamples[0].DiskTotalRawDeltaRange;
    EtUpdateStatisticsRange(range, 0);
    CHECK(!range->Minimum && !range->Maximum);
    EtUpdateStatisticsRange(range, 700);
    EtUpdateStatisticsRange(range, 0x100000001ULL);
    EtUpdateStatisticsRange(range, 400);
    EtUpdateStatisticsRange(range, 0);
    EtUpdateStatisticsRange(&ProcessSamples[0].NetworkTotalRawDeltaRange, 123);
    CHECK(range->Minimum == 400 && range->Maximum - range->Minimum == 0x100000001ULL - 400);
    CHECK(EtLookupProcessIoStatistics(a->ProcessItem->ProcessId, &io));
    CHECK(io.DiskTotalBytesDeltaPeak == 0x100000001ULL && io.NetworkTotalBytesDeltaPeak == 123);
    PPH_LIST nodes = PhCreateList(2); PhAddItemList(nodes, a); PhAddItemList(nodes, b);
    ProcessSamples[0].DiskReadRawDelta.Value = 0x100000000ULL; ProcessSamples[1].DiskWriteRawDelta.Value = 0x200000000ULL;
    ProcessSamples[0].DiskReadRawDelta.Delta = 1200; ProcessSamples[1].DiskWriteRawDelta.Delta = 1800;
    ProcessSamples[0].NetworkReceiveRawDelta.Delta = 900; ProcessSamples[1].NetworkSendRawDelta.Delta = 600;
    a->Children = PhCreateList(1); PhAddItemList(a->Children, b);
    PH_PLUGIN_APPLICATION_GROUP_VALUE query = { 0 };
    query.Nodes = nodes; query.View = PhApplicationGroupProcesses; query.SubId = ETPRTNC_DISKTOTALBYTES;
    EtApplicationGroupValueCallback(&query, NULL); CHECK(!query.Available);
    EtDiskCountersEnabled = TRUE; EtApplicationGroupValueCallback(&query, NULL); CHECK(query.Available && query.Integer == 0x300000000ULL);
    query.SubId = ETPRTNC_DISKTOTALRATE;
    EtRateIntervalMs = 500; EtApplicationGroupValueCallback(&query, NULL); CHECK(query.Available && query.Integer == 6000);
    EtRateIntervalMs = 1500; EtApplicationGroupValueCallback(&query, NULL); CHECK(query.Available && query.Integer == 2000);
    EtRateIntervalMs = 0; EtApplicationGroupValueCallback(&query, NULL); CHECK(!query.Available);
    EtRateIntervalMs = 500; query.SubId = ETPRTNC_NETWORKTOTALRATE; EtWindowsVersion = WINDOWS_11_24H2;
    EtApplicationGroupValueCallback(&query, NULL); CHECK(!query.Available);
    a->ProcessItem->NetworkCountersValid = TRUE; b->ProcessItem->NetworkCountersValid = TRUE;
    EtApplicationGroupValueCallback(&query, NULL); CHECK(query.Available && query.Integer == 3000);
    b->ProcessItem->NetworkCountersValid = FALSE; EtApplicationGroupValueCallback(&query, NULL); CHECK(!query.Available && query.Integer == 0);
    EtEtwEnabled = TRUE; EtEtwStatus = ERROR_SUCCESS; EtEtwConsumerActive = TRUE;
    EtApplicationGroupValueCallback(&query, NULL); CHECK(query.Available && query.Integer == 3000);
    query.SubId = ETPRTNC_NETWORKRECEIVES; EtEtwConsumerActive = FALSE;
    EtApplicationGroupValueCallback(&query, NULL); CHECK(!query.Available);
    EtEtwConsumerActive = TRUE; EtEtwStatus = ERROR_ACCESS_DENIED;
    EtApplicationGroupValueCallback(&query, NULL); CHECK(!query.Available);
    EtEtwStatus = ERROR_SUCCESS;
    ProcessSamples[0].GpuNodeUtilization = 0.25f; ProcessSamples[1].GpuNodeUtilization = 0.125f;
    query.SubId = ETPRTNC_GPU; EtApplicationGroupValueCallback(&query, NULL); CHECK(!query.Available);
    EtGpuEnabled = TRUE; EtApplicationGroupValueCallback(&query, NULL); CHECK(query.Available && query.Decimal == 0.375f);
    query.SubId = ETPRTNC_FPS; EtApplicationGroupValueCallback(&query, NULL); CHECK(query.Type == PhApplicationGroupValueNone);
    PH_NETWORK_ITEM net[2] = { 0 }; PH_NETWORK_NODE netNodes[2] = { 0 };
    for (ULONG i = 0; i < 2; i++) { net[i].ProcessId = UlongToHandle(i + 1); netNodes[i].NetworkItem = &net[i]; nodes->Items[i] = &netNodes[i]; }
    NetworkSamples[0].ReceiveRawDelta.Delta = 600; NetworkSamples[1].SendRawDelta.Delta = 900;
    query.View = PhApplicationGroupNetwork; query.SubId = ETNETNC_TOTALRATE;
    EtApplicationGroupValueCallback(&query, NULL); CHECK(query.Available && query.Integer == 3000);
    EtEtwConsumerActive = FALSE; EtApplicationGroupValueCallback(&query, NULL); CHECK(!query.Available);
    EtEtwConsumerActive = TRUE;
    ET_DISK_ITEM disks[2] = { 0 }; ET_DISK_NODE diskNodes[2] = { 0 };
    for (ULONG i = 0; i < 2; i++) { diskNodes[i].DiskItem = &disks[i]; nodes->Items[i] = &diskNodes[i]; disks[i].HistoryCount = 1; }
    disks[0].ReadHistory[0] = 1000; disks[1].WriteHistory[0] = 500;
    disks[0].ReadTotal = 0x100000000ULL; disks[1].WriteTotal = 0x200000000ULL;
    disks[0].ResponseTimeTotal = 20; disks[0].ResponseTimeCount = 2;
    disks[1].ResponseTimeTotal = 180; disks[1].ResponseTimeCount = 6;
    PH_APPLICATION_GROUP_VALUE value = { 0 }; value.Column = ETDSTNC_TOTALRATE;
    EtpDiskApplicationValue(nodes, &value, NULL); CHECK(value.Available && value.Integer == 3000);
    memset(&value, 0, sizeof(value)); value.Column = ETDSTNC_TOTALBYTES;
    EtpDiskApplicationValue(nodes, &value, NULL); CHECK(value.Available && value.Integer == 0x300000000ULL);
    memset(&value, 0, sizeof(value)); value.Column = ETDSTNC_RESPONSETIME;
    EtpDiskApplicationValue(nodes, &value, NULL); CHECK(value.Available && value.Decimal == 25.0f);
    EtEtwConsumerActive = FALSE; EtpDiskApplicationValue(nodes, &value, NULL); CHECK(!value.Available);
    PPH_STRING key, name;
    disks[0].ProcessItem = a->ProcessItem;
    EtpDiskApplicationIdentity(&diskNodes[0].Node, &key, &name, NULL); CHECK(PhEqualString2(name, L"Foo", TRUE));
    PhDereferenceObject(key); PhDereferenceObject(name);
    a->ProcessItem->State = PH_PROCESS_ITEM_REMOVED;
    EtpDiskApplicationIdentity(&diskNodes[0].Node, &key, &name, NULL); CHECK(PhEqualString2(name, L"Foo", TRUE));
    PhDereferenceObject(key); PhDereferenceObject(name);
    PhClearReference(&diskNodes[0].ApplicationKey); PhClearReference(&diskNodes[0].ApplicationName);
    PH_PROCESS_RECORD record = { 0 }; record.CreateTime.QuadPart = 1; record.ProcessId = a->ProcessId;
    record.FileName = b->ProcessItem->FileName; record.ProcessName = b->ProcessItem->ProcessName;
    disks[0].ProcessItem = b->ProcessItem; disks[0].ProcessRecord = &record;
    EtpDiskApplicationIdentity(&diskNodes[0].Node, &key, &name, NULL); CHECK(PhEqualString2(name, L"Foo", TRUE));
    PhDereferenceObject(key); PhDereferenceObject(name);
    PhClearReference(&diskNodes[0].ApplicationKey); PhClearReference(&diskNodes[0].ApplicationName);
    PhDereferenceObject(a->Children); a->Children = NULL;
    PhDereferenceObject(nodes); ResetNodes();
}
static VOID ProviderLifetimeTests(VOID)
{
    PH_PROCESS_ITEM item = { 0 };
    PH_PROCESS_NODE node = { 0 };
    PH_NETWORK_ITEM network = { 0 };
    PET_PROCESS_BLOCK block = EtGetProcessBlock(&item);

    InitializeListHead(&EtProcessBlockListHead);
    InitializeListHead(&EtProcessNodeListHead);
    InitializeListHead(&EtNetworkBlockListHead);
    node.ProcessItem = &item;
    ProcessItemAddedCallback(&item, NULL);
    ProcessNodeCreateCallback(&node, EmProcessNodeType, NULL);
    CHECK(EtProcessBlockListHead.Flink == &block->ListEntry && EtProcessNodeListHead.Flink == &block->NodeListEntry);
    ProcessItemRemovedCallback(&item, NULL);
    CHECK(IsListEmpty(&EtProcessBlockListHead) && !IsListEmpty(&EtProcessNodeListHead));
    ProcessNodeDeleteCallback(&node, EmProcessNodeType, NULL);
    CHECK(IsListEmpty(&EtProcessNodeListHead) && !block->ProcessNode);
    NetworkItemAddedCallback(&network, NULL);
    CHECK(!IsListEmpty(&EtNetworkBlockListHead));
    NetworkItemRemovedCallback(&network, NULL);
    CHECK(IsListEmpty(&EtNetworkBlockListHead));
}

static VOID TcpColumnTests(VOID)
{
    PH_NETWORK_ITEM item = { 0 };
    PH_STRINGREF text;
    InitializeListHead(&NetworkExtensionListHead);
    item.ProtocolType = PH_NETWORK_PROTOCOL_UDP4;
    TcpItemAdded(&item, NULL);
    TcpItemRemoved(&item, NULL);
    CHECK(IsListEmpty(&NetworkExtensionListHead));
    item.ProtocolType = PH_NETWORK_PROTOCOL_TCP6;
    for (ULONG i = 0; i < 2; i++)
    {
        NetworkExtensionEnabled = !!i;
        TcpItemAdded(&item, NULL);
        CHECK(NetworkExtensionListHead.Flink == &TestExtension.ListEntry);
        NetworkExtensionEnabled = !NetworkExtensionEnabled;
        TcpItemRemoved(&item, NULL);
        CHECK(IsListEmpty(&NetworkExtensionListHead));
    }
    TestToken.Elevated = TRUE;
    for (ULONG column = NETWORK_COLUMN_ID_BYTES_IN; column <= NETWORK_COLUMN_ID_LATENCY; column++)
    {
        NetworkGetStatsText(column, &TestExtension, &text);
        CHECK(PhEqualStringRef2(&text, PhLocalizeString(L"Extended TCP statistics are disabled"), FALSE));
        CHECK(!TestExtension.StatsText[column - NETWORK_COLUMN_ID_BYTES_IN]);
    }
    TestToken.Elevated = FALSE;
    NetworkGetStatsText(NETWORK_COLUMN_ID_BYTES_IN, &TestExtension, &text);
    CHECK(!text.Length);
    NetworkExtensionEnabled = TRUE;
    NetworkGetStatsText(NETWORK_COLUMN_ID_BYTES_IN, &TestExtension, &text);
    CHECK(!text.Length && !TestExtension.StatsText[0]);
    TestExtension.NumberOfBytesIn = 0x100000001ULL;
    TestExtension.NumberOfBytesOut = 4096;
    TestExtension.NumberOfLostPackets = 123456;
    TestExtension.VarianceRtt = 8;
    TestExtension.SampleRtt = 15;
    PPH_STRING expected[] = { PhFormatSize(TestExtension.NumberOfBytesIn, ULONG_MAX), PhFormatSize(4096, ULONG_MAX),
        PhFormatUInt64(123456, TRUE), PhFormatUInt64(8, TRUE), PhFormatUInt64(15, TRUE) };
    for (ULONG i = 0; i < RTL_NUMBER_OF(expected); i++)
    {
        NetworkGetStatsText(NETWORK_COLUMN_ID_BYTES_IN + i, &TestExtension, &text);
        CHECK(PhEqualStringRef(&text, &expected[i]->sr, FALSE));
        PhDereferenceObject(expected[i]);
    }
    PWSTR bytes = TestExtension.StatsText[0];
    TestExtension.NumberOfBytesIn = 0;
    NetworkGetStatsText(NETWORK_COLUMN_ID_BYTES_IN, &TestExtension, &text);
    CHECK(!text.Length && TestExtension.StatsText[0] == bytes);
    TestExtension.NumberOfBytesIn = 4096;
    NetworkGetStatsText(NETWORK_COLUMN_ID_BYTES_IN, &TestExtension, &text);
    CHECK(text.Buffer == bytes && !wcscmp(text.Buffer, TestExtension.StatsText[1]));
    NetworkItemDeleteCallback(&item, EmNetworkItemType, &TestExtension);
}

static VOID GeoCacheTests(VOID)
{
    PH_IP_ADDRESS address = { 0 };
    PPH_STRING first, second;
    address.Type = PH_NETWORK_TYPE_IPV4;
    CHECK(LookupCountryCodeEx(&address, NULL, &first, NULL) && !first);
    CHECK(LookupCountryCodeEx(&address, NULL, &second, NULL) && !second && CountryQueries == 1);
    address.Ipv4[0] = 1;
    CHECK(LookupCountryCodeEx(&address, NULL, &first, NULL));
    CHECK(LookupCountryCodeEx(&address, NULL, &second, NULL));
    CHECK(first && first == second && CountryQueries == 2);
    PhDereferenceObject(second);
    NetworkToolsGeoDbFlushCache();
    CHECK(!NetworkToolsGeoDbCacheHashtable && PhEqualString2(first, L"Fixture", FALSE));
    CHECK(LookupCountryCodeEx(&address, NULL, &second, NULL));
    CHECK(CountryQueries == 3 && second != first && PhEqualString(first, second, FALSE));
    PhDereferenceObject(first);
    PhDereferenceObject(second);
    NetworkToolsGeoDbFlushCache();
    NetworkToolsGeoDbFlushCache();
    CHECK(!NetworkToolsGeoDbCacheHashtable);
}

static VOID EnergySampleTests(VOID)
{
    PH_PROCESS_ITEM item = { 0 };
    PH_STATISTICS_CONTEXT stats = { 0 };
    PSYSTEM_PROCESS_INFORMATION process = PhAllocateZero(sizeof(SYSTEM_PROCESS_INFORMATION) +
        sizeof(SYSTEM_PROCESS_INFORMATION_EXTENSION));
    PhProcessInformation = process;
    process->UniqueProcessId = item.ProcessId = UlongToHandle(80);
    process->CreateTime.QuadPart = item.CreateTime.QuadPart = 100;
    PH_PROCESS_EXTENSION(process)->EnergyValues.NetworkTxRxBytes = 314;
    item.QueryHandle = UlongToHandle(1);
    EnergyHandle = stats.ProcessHandle = UlongToHandle(2);
    PhEnableProcessExtension = TRUE;
    PhpUpdateProcessEnergyStatistics(&item, &stats);
    CHECK(EnergyQueries == 1 && stats.GotExtendedEnergyValues && stats.NetworkTxRxBytes == 123456);
    CHECK(stats.MouseDelta.Value == 51 && stats.KeyboardDelta.Value == 32);
    EnergyHandle = item.QueryHandle;
    PhpUpdateProcessEnergyStatistics(&item, &stats);
    CHECK(EnergyQueries == 3 && stats.GotExtendedEnergyValues && stats.NetworkTxRxBytes == 123456);
    EnergyHandle = NULL;
    stats.ProcessHandle = item.QueryHandle;
    PhpUpdateProcessEnergyStatistics(&item, &stats);
    CHECK(EnergyQueries == 4 && !stats.GotExtendedEnergyValues && stats.NetworkTxRxBytes == 314);
    process->CreateTime.QuadPart++;
    PhpUpdateProcessEnergyStatistics(&item, &stats);
    CHECK(!stats.GotExtendedEnergyValues && !stats.NetworkTxRxBytes);
    PhProcessInformation = NULL;
    PhFree(process);
    PhEnableProcessExtension = FALSE;
    EnergyHandle = stats.ProcessHandle;
    stats.MouseDelta.Value = 0;
    PhpUpdateProcessEnergyStatistics(&item, &stats);
    CHECK(!stats.GotExtendedEnergyValues && stats.MouseDelta.Value == 51);
}

static VOID ThreadSnapshotTests(VOID)
{
    Snapshot[0].NextEntryOffset = sizeof(Snapshot[0]);
    Snapshot[0].NumberOfThreads = Snapshot[1].NumberOfThreads = 1;
    Snapshot[0].UniqueProcessId = SYSTEM_IDLE_PROCESS_ID;
    Snapshot[1].UniqueProcessId = UlongToHandle(80);
    // A synthetic idle display ID must not shadow a real thread ID.
    Snapshot[0].Threads[0].ClientId.UniqueThread = Snapshot[1].Threads[0].ClientId.UniqueThread = UlongToHandle(88);
    PhProcessInformation = Snapshot;
    CHECK(!PhGetProcessProviderSnapshot());
    PhPrimaryProviderThread.ThreadHandle = GetCurrentThread();
    EtpGetProcessProviderSnapshot = PhGetProcessProviderSnapshot;
    EtpUpdateProcessInformation();
    CHECK(!DuplicateCount && !EnumerationCount);
    CHECK(EtThreadIdToProcessId(NULL) == SYSTEM_IDLE_PROCESS_ID);
    CHECK(EtThreadIdToProcessId(UlongToHandle(88)) == UlongToHandle(80));
    CHECK(EtThreadIdToProcessId(UlongToHandle(96)) == SYSTEM_PROCESS_ID);
    Snapshot[1].UniqueProcessId = UlongToHandle(84);
    CHECK(EtThreadIdToProcessId(UlongToHandle(88)) == UlongToHandle(80));
    EtpUpdateProcessInformation();
    CHECK(!DuplicateCount && EtThreadIdToProcessId(UlongToHandle(88)) == UlongToHandle(84));
    EtpGetProcessProviderSnapshot = NULL;
    Snapshot[1].Threads[0].ClientId.UniqueThread = UlongToHandle(96);
    EtpUpdateProcessInformation();
    CHECK(DuplicateCount == 1 && !EnumerationCount);
    CHECK(EtThreadIdToProcessId(UlongToHandle(88)) == SYSTEM_PROCESS_ID);
    CHECK(EtThreadIdToProcessId(UlongToHandle(96)) == UlongToHandle(84));
    PhProcessInformation = NULL;
    PhPrimaryProviderThread.ThreadHandle = NULL;
    EtpUpdateProcessInformation();
    CHECK(DuplicateCount == 2 && EnumerationCount == 1 && !EtpThreadProcessTable);
    CHECK(EtThreadIdToProcessId(UlongToHandle(96)) == SYSTEM_PROCESS_ID);
}

static VOID PolicySnapshotTests(VOID)
{
    PH_PROCESS_ITEM item = { 0 };
    TestNativeStatus = STATUS_SUCCESS;
    TestNativeVersion = WINDOWS_11;
    PhProcessProviderFlagsMask = PH_PROCESS_PROVIDER_FLAG_CFGUARD;
    CHECK(!PhpUpdateProcessControlFlowGuard(&item) && !PolicyQueries);
    item.QueryHandle = UlongToHandle(1);
    PhProcessProviderFlagsMask = 0;
    CHECK(!PhpUpdateProcessControlFlowGuard(&item) && !PolicyQueries);
    PhProcessProviderFlagsMask = PH_PROCESS_PROVIDER_FLAG_CFGUARD;
    TestNativeVersion = WINDOWS_8;
    CHECK(!PhpUpdateProcessControlFlowGuard(&item) && !PolicyQueries);

    TestPolicyFlags = 1 | (1 << 3) | (1 << 4);
    TestNativeVersion = WINDOWS_10;
    CHECK(PhpUpdateProcessControlFlowGuard(&item) && PolicyQueries == 1);
    CHECK(item.IsControlFlowGuardEnabled && !item.IsXfgEnabled && !item.IsXfgAuditEnabled);
    TestNativeVersion = WINDOWS_11;
    CHECK(PhpUpdateProcessControlFlowGuard(&item) && PolicyQueries == 2);
    CHECK(item.IsControlFlowGuardEnabled && item.IsXfgEnabled && item.IsXfgAuditEnabled);
    CHECK(!PhpUpdateProcessControlFlowGuard(&item) && PolicyQueries == 3);
    TestNativeStatus = STATUS_ACCESS_DENIED;
    TestPolicyFlags = 0;
    CHECK(!PhpUpdateProcessControlFlowGuard(&item) && PolicyQueries == 4);
    CHECK(item.IsControlFlowGuardEnabled && item.IsXfgEnabled && item.IsXfgAuditEnabled);
    TestNativeStatus = STATUS_SUCCESS;
    TestPolicyFlags = 1 << 4;
    CHECK(PhpUpdateProcessControlFlowGuard(&item) && PolicyQueries == 5);
    CHECK(!item.IsControlFlowGuardEnabled && !item.IsXfgEnabled && item.IsXfgAuditEnabled);
}

static VOID MonitoringFaultTests(VOID)
{
    PH_PROCESS_ITEM item = { 0 };
    item.NetworkCountersValid = TRUE;
    TestNativeVersion = WINDOWS_10; TestNativeStatus = STATUS_SUCCESS;
    PhpUpdateProcessNetworkCounters(&item); CHECK(!item.NetworkCountersValid);
    TestNativeVersion = WINDOWS_11_24H2; PhpUpdateProcessNetworkCounters(&item); CHECK(!item.NetworkCountersValid);
    item.QueryHandle = UlongToHandle(1); PhpUpdateProcessNetworkCounters(&item); CHECK(item.NetworkCountersValid);
    TestNativeStatus = STATUS_ACCESS_DENIED; PhpUpdateProcessNetworkCounters(&item); CHECK(!item.NetworkCountersValid);
    EtpActualKernelLoggerName = PhCreateString(L"fixture-only-no-trace-session");
    const ULONG modes[] = { 0, 0, 1, 1, 2 };
    const ULONG errors[] = { ERROR_ACCESS_DENIED, ERROR_SUCCESS, ERROR_WMI_INSTANCE_NOT_FOUND, ERROR_ACCESS_DENIED, ERROR_SUCCESS };
    for (ULONG i = 0; i < RTL_NUMBER_OF(modes); i++)
    {
        TestTraceMode = modes[i]; TestTraceError = errors[i];
        EtpEtwExiting = EtpStartedSession = FALSE; EtEtwConsumerActive = FALSE;
        TraceStarts = TraceOpens = TraceReads = TraceCloses = TraceDelays = 0;
        CHECK(NT_SUCCESS(EtpEtwMonitorThreadStart(NULL))); CHECK(!EtEtwConsumerActive);
        CHECK(TraceOpens == 1); CHECK(TraceStarts == (i == 2 ? 2UL : 1UL));
        CHECK(TraceCloses == (TestTraceMode ? 1UL : 0UL));
        CHECK(TraceDelays == (TestTraceMode == 2 ? 0UL : 1UL));
        CHECK(EtEtwStatus == (i == 1 ? ERROR_GEN_FAILURE : TestTraceError));
    }
    PhDereferenceObject(EtpActualKernelLoggerName);
}
static VOID NTAPI SortCpuProcesses(PPH_LIST Nodes, PVOID Context)
{ qsort(Nodes->Items, Nodes->Count, sizeof(PVOID), PhMipCpuListSectionProcessCompareFunction); }
static VOID MiniTotalRankingTests(VOID)
{
    // Fifteen individually hot applications precede the application with ten smaller workers
    for (ULONG i = 0; i < 15; i++)
    {
        PPH_STRING path = PhFormatString(L"D:\\Hot%lu\\main.exe", i);
        AddProcess(100 + i, path->Buffer, NULL, NULL)->ProcessItem->CpuUsage = 0.1f;
        PhDereferenceObject(path);
    }
    for (ULONG i = 0; i < 10; i++)
        AddProcess(200 + i, L"D:\\Apps\\Foo\\worker.exe", NULL, NULL)->ProcessItem->CpuUsage = 0.02f;
    PPH_LIST groups = PhCreateProcessGroupList(SortCpuProcesses, NULL, ULONG_MAX, PH_GROUP_PROCESSES_DEFER_WINDOWS);
    CHECK(groups->Count == 16);
    PH_MINIINFO_LIST_SECTION_SORT_DATA data[16] = { 0 };
    PPH_MINIINFO_LIST_SECTION_SORT_DATA pointers[16];
    for (ULONG i = 0; i < groups->Count; i++)
    {
        PH_MINIINFO_LIST_SECTION_ASSIGN_SORT_DATA assign = { groups->Items[i], &data[i] };
        TestCpuAssign(&assign); pointers[i] = &data[i];
    }
    qsort(pointers, 16, sizeof(PVOID), PhMipCpuListSectionNodeCompareFunction);
    ULONG winner = (ULONG)(pointers[0] - data);
    CHECK(PhEqualString2(((PPH_PROCESS_GROUP)groups->Items[winner])->ApplicationName, L"Foo", TRUE));
    CHECK(fabsf(*(PFLOAT)pointers[0]->UserData - 0.2f) < 0.00001f);
    CHECK(!((PPH_PROCESS_GROUP)groups->Items[winner])->WindowHandle);
    PhQueryProcessGroupWindows(groups);
    CHECK(((PPH_PROCESS_GROUP)groups->Items[winner])->WindowHandle == (HWND)UlongToHandle(1));
    CHECK(((PPH_PROCESS_GROUP)groups->Items[winner])->Representative->ProcessId == UlongToHandle(207));
    PhFreeProcessGroupList(groups);
    groups = PhCreateProcessGroupList(SortCpuProcesses, NULL, 0, 0);
    CHECK(groups->Count == 0);
    PhFreeProcessGroupList(groups);
    groups = PhCreateProcessGroupList(SortCpuProcesses, NULL, 15, PH_GROUP_PROCESSES_DONT_GROUP);
    CHECK(groups->Count == 15);
    for (ULONG i = 0; i < groups->Count; i++) CHECK(((PPH_PROCESS_GROUP)groups->Items[i])->Processes->Count == 1);
    PhFreeProcessGroupList(groups); ResetNodes();
}
static VOID CheckHashIdentity(PPH_STRING A, PPH_STRING B)
{
    PH_KEY_VALUE_PAIR pairA = { A, NULL }, pairB = { B, NULL };
    PHP_APPLICATION_GROUP_ENTRY groupA = { A, NULL }, groupB = { B, NULL };
    CHECK(PhpApplicationGroupEqual(&groupA, &groupB));
    CHECK(PhpApplicationGroupHash(&groupA) == PhpApplicationGroupHash(&groupB));
    CHECK(PhpApplicationTreeKeyEqual(&pairA, &pairB));
    CHECK(PhpApplicationTreeKeyHash(&pairA) == PhpApplicationTreeKeyHash(&pairB));
    CHECK(PhpApplicationDisplayGroupEqual(&pairA, &pairB));
    CHECK(PhpApplicationDisplayGroupHash(&pairA) == PhpApplicationDisplayGroupHash(&pairB));
}
static VOID HashIdentityTests(VOID)
{
    // Non-Latin letters appear throughout each key, including SIMD-sized chunks.
    // Equality is the oracle: every grouping table must hash equal identities alike.
    const WCHAR uppercase[] = { L'A', L'\x0391', L'\x042f' };
    const WCHAR lowercase[] = { L'a', L'\x03b1', L'\x044f' };
    WCHAR upper[128], lower[128];
    for (ULONG alphabet = 0; alphabet < RTL_NUMBER_OF(uppercase); alphabet++)
    {
        for (ULONG length = 1; length < RTL_NUMBER_OF(upper); length++)
        {
            for (ULONG i = 0; i < length; i++) { upper[i] = uppercase[alphabet]; lower[i] = lowercase[alphabet]; }
            upper[length] = lower[length] = UNICODE_NULL;
            PPH_STRING a = PhCreateString(upper), b = PhCreateString(lower);
            CheckHashIdentity(a, b);
            PhDereferenceObject(a); PhDereferenceObject(b);
        }
    }

    // The grouping key is a PH_STRING and must not truncate through a USHORT length.
    const SIZE_T longLength = 32769;
    PPH_STRING a = PhCreateStringEx(NULL, longLength * sizeof(WCHAR));
    PPH_STRING b = PhCreateStringEx(NULL, longLength * sizeof(WCHAR));
    for (SIZE_T i = 0; i < longLength; i++)
    {
        a->Buffer[i] = uppercase[i % RTL_NUMBER_OF(uppercase)];
        b->Buffer[i] = lowercase[i % RTL_NUMBER_OF(lowercase)];
    }
    CheckHashIdentity(a, b);
    PhDereferenceObject(a); PhDereferenceObject(b);
}
int __cdecl main(VOID)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    CHECK(NT_SUCCESS(PhInitializePhLib(L"application-grouping-fixture")));
    PhInitializeCallback(&TestPluginCallback);
    TestNodes = PhCreateList(20); TestProcessType = PhCreateObjectType(L"FixtureProcess", 0, DeleteProcess);
    PhpApplicationInstalls = PhCreateHashtable(sizeof(PHP_APPLICATION_INSTALL),
        PhpApplicationInstallEqual, PhpApplicationInstallHash, 4);
    PhpApplicationCatalogTick = TestClock;
    AddInstall(L"D:\\Apps\\Foo", L"Foo"); AddInstall(L"D:\\Apps\\FooBar", L"FooBar"); AddInstall(L"D:\\Apps\\Foo\\Nested", L"Nested");
    AddInstall(L"d:\\APPS\\FOO", L"Duplicate");
    CHECK(PhpApplicationInstalls->Count == 3);
    PPH_STRING path = PhCreateString(L"d:\\apps\\foo\\NESTED\\bin\\program.exe");
    PPHP_APPLICATION_INSTALL nested = PhpFindApplicationInstall(path);
    CHECK(nested && PhEqualString2(nested->Name, L"Nested", FALSE));
    PhMoveReference(&path, PhCreateString(L"D:\\Apps\\Foobar2\\program.exe"));
    CHECK(!PhpFindApplicationInstall(path));
    PhDereferenceObject(path);
    HashIdentityTests(); ClassifierTests(); SharedHostClassifierTests(); TreeTests();
    ModuleNodeLifetimeTests(); PropertyPageLifetimeTests();
    SnapshotLookupTests(); MemoryRowTests(); StringWorkerTests(); StringViewTests();
    ProviderLifetimeTests(); NetworkEndpointTests(); ConnectionSnapshotTests(); SampleCacheTests();
    TcpColumnTests(); GeoCacheTests(); EnergySampleTests(); TelemetryTests(); GpuCounterTests();
    ThreadSnapshotTests(); PolicySnapshotTests(); MonitoringFaultTests(); MiniTotalRankingTests();
    PhInvalidateApplicationGroupCatalog(); PhDereferenceObject(TestNodes);
    PH_OBJECT_TYPE_INFORMATION info;
    PhGetObjectTypeInformation(TestProcessType, &info); CHECK(info.NumberOfObjects == 0);
    PhGetObjectTypeInformation(PhpApplicationTreeGroupingType, &info); CHECK(info.NumberOfObjects == 0);
    printf("Application grouping: %lu checks passed; %lu process objects released; 3 detail views exercised\n", Checks, DeletedProcesses);
    return 0;
}

