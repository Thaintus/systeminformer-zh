/* run.py inserts the current production source; every process endpoint below is fake. */
#include <assert.h>
#include <limits.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#ifndef _In_
#define _In_
#define _In_opt_
#define _Out_
#endif
#define TRUE 1
#define FALSE 0
#define VOID void
#define PH_PROCESS_ITEM_REMOVED 1
#define RemovingItemState 2
#define STATUS_SUCCESS ((NTSTATUS)0)
#define STATUS_ACCESS_DENIED ((NTSTATUS)0xc0000022)
#define STATUS_INVALID_CID ((NTSTATUS)0xc000000b)
#define STATUS_PROCESS_IS_TERMINATING ((NTSTATUS)0xc000010a)
#define PROCESS_QUERY_LIMITED_INFORMATION 0x1000
#define PROCESS_TERMINATE 1
#define DBG_TERMINATE_PROCESS ((NTSTATUS)0x40010004)
#define NT_SUCCESS(status) ((status) >= 0)
#define PhSvcControlProcessTerminate 1
typedef int32_t NTSTATUS;
typedef uint32_t ULONG, *PULONG;
typedef int BOOLEAN;
typedef void *PVOID, *HWND, *HANDLE;
typedef const wchar_t *PCWSTR;
typedef struct { int64_t QuadPart; } LARGE_INTEGER;
typedef struct { LARGE_INTEGER CreateTime; } KERNEL_USER_TIMES;
typedef struct { const wchar_t *Buffer; } TEST_STRING, *PPH_STRING;
typedef struct _TEST_PROCESS
{
    ULONG State;
    HANDLE ProcessId, QueryHandle;
    LARGE_INTEGER CreateTime;
    PPH_STRING ProcessName;
} PH_PROCESS_ITEM, *PPH_PROCESS_ITEM;
typedef struct { ULONG Count; PVOID *Items; } PH_LIST, *PPH_LIST;
typedef struct _TEST_NODE
{
    struct { BOOLEAN Visible, Selected; } Node;
    struct { ULONG State; } ShState;
    PPH_PROCESS_ITEM ProcessItem;
    PPH_LIST Children;
} PH_PROCESS_NODE, *PPH_PROCESS_NODE;
typedef struct { PH_PROCESS_NODE Header; } PHP_PROCESS_DISPLAY_GROUP, *PPHP_PROCESS_DISPLAY_GROUP;
typedef struct { ULONG Count; PVOID *Items; } PH_ARRAY;
static BOOLEAN ProcessGroupingEnabled;
static PPH_LIST ProcessDisplayGroups, ProcessNodeList;
typedef struct { ULONG Count; struct { PVOID Key, Value; } Entries[32]; } PH_HASHTABLE, *PPH_HASHTABLE;
static PPH_HASHTABLE ProcessDisplayGroupIndex;
static PPH_HASHTABLE PhCreateSimpleHashtable(ULONG capacity)
{ (void)capacity; PPH_HASHTABLE table = calloc(1, sizeof(*table)); assert(table); return table; }
static void PhClearHashtable(PPH_HASHTABLE table) { table->Count = 0; }
static PVOID PhFindItemSimpleHashtable2(PPH_HASHTABLE table, PVOID key)
{ for (ULONG i = 0; i < table->Count; i++) if (table->Entries[i].Key == key) return table->Entries[i].Value; return NULL; }
static void PhAddItemSimpleHashtable(PPH_HASHTABLE table, PVOID key, PVOID value)
{
    assert(table->Count < 32 && !PhFindItemSimpleHashtable2(table, key));
    table->Entries[table->Count].Key = key; table->Entries[table->Count++].Value = value;
}
static void PhInitializeArray(PH_ARRAY *array, size_t size, ULONG capacity)
{ (void)size; (void)capacity; array->Count = 0; array->Items = malloc(16 * sizeof(PVOID)); assert(array->Items); }
static void PhAddItemArray(PH_ARRAY *array, const void *item)
{ assert(array->Count < 16); array->Items[array->Count++] = *(PVOID const *)item; }
static ULONG PhFinalArrayCount(PH_ARRAY *array) { return array->Count; }
static PVOID PhFinalArrayItems(PH_ARRAY *array) { return array->Items; }
static void PhDeleteArray(PH_ARRAY *array) { free(array->Items); }

typedef struct
{
    PPH_PROCESS_ITEM Item;
    BOOLEAN Open, Identity;
} TEST_HANDLE;
typedef struct
{
    NTSTATUS QueryOpen, Times, TerminateOpen, Terminate, Service;
    int64_t ActualCreateTime;
    BOOLEAN RemoveOnTimes, RemoveOnConnect;
} TEST_BEHAVIOR;
static PH_PROCESS_ITEM actionItems[2];
static TEST_HANDLE borrowed[2], queried[2], terminateHandles[2];
static TEST_BEHAVIOR behavior[2];
static TEST_STRING processName = { L"fixture.exe" }, errorString = { L"error" };
static BOOLEAN confirm, removeOnConfirm, reuseOnConfirm, offerService, connectService, cancelService, continueAfterError;
static ULONG queryOpens, terminateOpens, terminations, services, errors, connects, closes, exits, scenarios;
static jmp_buf exitJump;

static unsigned ItemIndex(PPH_PROCESS_ITEM item) { assert(item >= actionItems && item < actionItems + 2); return (unsigned)(item - actionItems); }
static unsigned PidIndex(HANDLE pid)
{ for (unsigned i = 0; i < 2; i++) if (actionItems[i].ProcessId == pid) return i; assert(FALSE); return 0; }
static void IdentityPinned(unsigned index)
{ assert(borrowed[index].Open || queried[index].Open); }
static BOOLEAN PhpShowContinueMessageProcesses(HWND window, PCWSTR verb, PCWSTR message, BOOLEAN warning, PPH_PROCESS_ITEM *items, ULONG count)
{
    (void)window; (void)verb; (void)message; (void)warning;
    if (removeOnConfirm && count) items[0]->State |= PH_PROCESS_ITEM_REMOVED;
    if (reuseOnConfirm && count) behavior[ItemIndex(items[0])].ActualCreateTime++;
    return count && confirm;
}
static HANDLE NtCurrentProcessId(void) { return (HANDLE)(uintptr_t)999; }
__declspec(noreturn) static void RtlExitUserProcess(NTSTATUS status)
{ assert(status == STATUS_SUCCESS); exits++; longjmp(exitJump, 1); }
static NTSTATUS PhOpenProcess(HANDLE *handle, ULONG access, HANDLE pid)
{
    unsigned index = PidIndex(pid);
    if (access == PROCESS_QUERY_LIMITED_INFORMATION)
    {
        queryOpens++;
        if (!NT_SUCCESS(behavior[index].QueryOpen)) return behavior[index].QueryOpen;
        queried[index] = (TEST_HANDLE){ &actionItems[index], TRUE, TRUE };
        *handle = &queried[index];
    }
    else
    {
        assert(access == PROCESS_TERMINATE);
        IdentityPinned(index);
        terminateOpens++;
        if (!NT_SUCCESS(behavior[index].TerminateOpen)) return behavior[index].TerminateOpen;
        terminateHandles[index] = (TEST_HANDLE){ &actionItems[index], TRUE, FALSE };
        *handle = &terminateHandles[index];
    }
    return STATUS_SUCCESS;
}
static NTSTATUS PhGetProcessTimes(HANDLE handle, KERNEL_USER_TIMES *times)
{
    TEST_HANDLE *value = handle;
    unsigned index = ItemIndex(value->Item);
    assert(value->Open && value->Identity);
    times->CreateTime.QuadPart = behavior[index].ActualCreateTime;
    if (behavior[index].RemoveOnTimes) value->Item->State |= PH_PROCESS_ITEM_REMOVED;
    return behavior[index].Times;
}
static NTSTATUS PhTerminateProcess(HANDLE handle, NTSTATUS code)
{
    TEST_HANDLE *value = handle;
    unsigned index = ItemIndex(value->Item);
    assert(value->Open && !value->Identity && (code == 1 || code == DBG_TERMINATE_PROCESS));
    IdentityPinned(index);
    terminations++;
    return behavior[index].Terminate;
}
static void NtClose(HANDLE handle)
{ TEST_HANDLE *value = handle; assert(value->Open); value->Open = FALSE; closes++; }
static BOOLEAN PhpShowErrorProcess(HWND window, PCWSTR verb, PPH_PROCESS_ITEM item, NTSTATUS status, ULONG result)
{ (void)window; (void)verb; (void)item; (void)result; assert(!NT_SUCCESS(status)); errors++; return continueAfterError; }
static BOOLEAN PhpShowErrorAndConnectToPhSvc(HWND window, PCWSTR message, NTSTATUS status, BOOLEAN *connected, BOOLEAN *cancelled)
{
    (void)window; (void)message; assert(!NT_SUCCESS(status)); connects++;
    *connected = connectService; *cancelled = cancelService;
    for (unsigned i = 0; i < 2; i++) if (behavior[i].RemoveOnConnect) actionItems[i].State |= PH_PROCESS_ITEM_REMOVED;
    return offerService;
}
static PCWSTR PhLocalizeString(PCWSTR value) { return value; }
static PPH_STRING PhaConcatStrings2(PCWSTR first, PCWSTR second) { (void)first; (void)second; return &errorString; }
static NTSTATUS PhSvcCallControlProcess(HANDLE pid, ULONG command, ULONG arg)
{ unsigned index = PidIndex(pid); assert(command == PhSvcControlProcessTerminate && arg == 0); IdentityPinned(index); services++; return behavior[index].Service; }
static void PhUiDisconnectFromPhSvc(void) { }

/* CAPTURED_PRODUCTION */

// The production caller clears the index before rebuilding the group headers.
static void RebuildGroupIndex(void)
{
    if (ProcessDisplayGroupIndex)
        PhClearHashtable(ProcessDisplayGroupIndex);
    PhpRebuildProcessDisplayGroupIndex();
}


static void SelectionCases(void)
{
    PH_PROCESS_ITEM items[7] = { 0 };
    PH_PROCESS_NODE nodes[7] = { 0 };
    PVOID all[7], membersA[] = { &nodes[0], &nodes[1] }, membersB[] = { &nodes[2], &nodes[3] };
    PH_LIST list = { 7, all }, childrenA = { 2, membersA }, childrenB = { 2, membersB };
    PHP_PROCESS_DISPLAY_GROUP groups[2] = { 0 };
    PVOID heads[] = { &groups[0], &groups[1] };
    PH_LIST groupList = { 2, heads };
    PPH_PROCESS_ITEM *selectedItems;
    PPH_PROCESS_NODE *selectedNodes;
    ULONG count, matrixCases = 0;
    ProcessNodeList = &list; ProcessDisplayGroups = &groupList;
    groups[0].Header.Children = &childrenA; groups[1].Header.Children = &childrenB;
    for (unsigned i = 0; i < 7; i++) { nodes[i].ProcessItem = &items[i]; nodes[i].Node.Visible = TRUE; all[i] = &nodes[i]; }
    for (unsigned bits = 0; bits < 256; bits++)
    {
        BOOLEAN expected;
        nodes[0].Node.Visible = !!(bits & 1); nodes[0].Node.Selected = !!(bits & 2);
        items[0].State = bits & 4 ? PH_PROCESS_ITEM_REMOVED : 0;
        nodes[0].ShState.State = bits & 8 ? RemovingItemState : 0;
        ProcessGroupingEnabled = !!(bits & 16);
        groups[0].Header.Node.Selected = !!(bits & 32); groups[0].Header.Node.Visible = !!(bits & 64);
        childrenA.Count = bits & 128 ? 2 : 1;
        RebuildGroupIndex();
        expected = !!(bits & 1) && !(bits & 4) && !(bits & 8) &&
            (!!(bits & 2) || ((bits & 16) && (bits & 32) && (bits & 64) && (bits & 128)));
        assert(!!PhpIsProcessDisplayMemberSelected(&nodes[0]) == expected);
        matrixCases++;
    }
    items[0].State = 0; nodes[0].ShState.State = 0; nodes[0].Node.Visible = nodes[0].Node.Selected = TRUE;
    ProcessGroupingEnabled = TRUE; childrenA.Count = 2;
    RebuildGroupIndex();
    assert(PhpFindProcessDisplayGroup(&groups[0].Header) == &groups[0]);
    assert(!PhpFindProcessDisplayGroup(&nodes[0]) && !PhpFindProcessMemberGroup(&groups[0].Header));
    assert(!PhpFindProcessDisplayGroup(NULL) && !PhpFindProcessMemberGroup(NULL));
    groups[0].Header.Node.Visible = groups[0].Header.Node.Selected = TRUE;
    groups[1].Header.Node.Visible = groups[1].Header.Node.Selected = TRUE;
    items[2].State = PH_PROCESS_ITEM_REMOVED; nodes[3].ShState.State = RemovingItemState;
    nodes[2].Node.Selected = nodes[3].Node.Selected = TRUE;
    nodes[4].Node.Visible = FALSE; nodes[4].Node.Selected = TRUE;
    nodes[5].ShState.State = RemovingItemState; nodes[5].Node.Selected = TRUE;
    nodes[6].Node.Selected = TRUE;
    assert(PhGetSelectedProcessItems(&selectedItems, &count) && count == 3);
    assert(selectedItems[0] == &items[0] && selectedItems[1] == &items[1] && selectedItems[2] == &items[6]);
    free(selectedItems);
    assert(PhGetSelectedProcessNodes(&selectedNodes, &count) && count == 3);
    assert(selectedNodes[0] == &nodes[0] && selectedNodes[1] == &nodes[1] && selectedNodes[2] == &nodes[6]);
    free(selectedNodes);
    assert(PhGetSelectedProcessItem() == NULL && PhGetSelectedProcessNode() == NULL);
    ProcessGroupingEnabled = FALSE;
    items[0].State = PH_PROCESS_ITEM_REMOVED;
    assert(PhGetSelectedProcessItem() == &items[6] && PhGetSelectedProcessNode() == &nodes[6]);
    items[6].State = PH_PROCESS_ITEM_REMOVED;
    assert(!PhGetSelectedProcessItems(&selectedItems, &count) && count == 0 && selectedItems == NULL);
    assert(!PhGetSelectedProcessNodes(&selectedNodes, &count) && count == 0 && selectedNodes == NULL);
    ProcessGroupingEnabled = TRUE;
    childrenA.Count = 1;
    RebuildGroupIndex();
    assert(!PhpFindProcessDisplayGroup(&groups[0].Header) && !PhpFindProcessMemberGroup(&nodes[0]));
    assert(PhpFindProcessMemberGroup(&nodes[2]) == &groups[1]);
    groupList.Count = 0;
    RebuildGroupIndex();
    assert(ProcessDisplayGroupIndex->Count == 0 && !PhpFindProcessMemberGroup(&nodes[2]));
    free(ProcessDisplayGroupIndex); ProcessDisplayGroupIndex = NULL;
    assert(!PhpFindProcessMemberGroup(&nodes[0]));
    groupList.Count = 2; childrenA.Count = 2;
    RebuildGroupIndex();
    assert(PhpFindProcessMemberGroup(&nodes[0]) == &groups[0]);
    free(ProcessDisplayGroupIndex); ProcessDisplayGroupIndex = NULL;
    ProcessDisplayGroups = ProcessNodeList = NULL;
    printf("Selection: %lu predicate combinations, indexed rebuild/removal/re-enable, mixed group/member, stale, hidden, single/array collectors passed\n", (unsigned long)matrixCases);
}

static void ResetActions(void)
{
    memset(actionItems, 0, sizeof(actionItems)); memset(borrowed, 0, sizeof(borrowed));
    memset(queried, 0, sizeof(queried)); memset(terminateHandles, 0, sizeof(terminateHandles));
    memset(behavior, 0, sizeof(behavior));
    for (unsigned i = 0; i < 2; i++)
    {
        actionItems[i].ProcessId = (HANDLE)(uintptr_t)(10 + i);
        actionItems[i].ProcessName = &processName; actionItems[i].CreateTime.QuadPart = 100 + i;
        behavior[i].ActualCreateTime = 100 + i;
    }
    confirm = continueAfterError = TRUE;
    removeOnConfirm = reuseOnConfirm = offerService = connectService = cancelService = FALSE;
    queryOpens = terminateOpens = terminations = services = errors = connects = closes = exits = 0;
    scenarios++;
}
static void BorrowIdentity(unsigned index)
{ borrowed[index] = (TEST_HANDLE){ &actionItems[index], TRUE, TRUE }; actionItems[index].QueryHandle = &borrowed[index]; }
static void NoOwnedHandles(void)
{ for (unsigned i = 0; i < 2; i++) assert(!queried[i].Open && !terminateHandles[i].Open); }
static BOOLEAN Invoke(ULONG count)
{ PPH_PROCESS_ITEM targets[] = { &actionItems[0], &actionItems[1] }; BOOLEAN result = PhUiTerminateProcesses(NULL, targets, count); NoOwnedHandles(); return result; }

static void TerminateCases(void)
{
    ResetActions(); confirm = FALSE;
    assert(!Invoke(1) && !queryOpens && !terminateOpens && !services);
    ResetActions(); removeOnConfirm = TRUE;
    assert(Invoke(1) && !queryOpens && !terminateOpens && !services);
    ResetActions(); actionItems[0].State = PH_PROCESS_ITEM_REMOVED;
    assert(Invoke(1) && !queryOpens && !terminateOpens && !services);
    ResetActions(); BorrowIdentity(0);
    assert(Invoke(1) && !queryOpens && terminations == 2 && closes == 1 && borrowed[0].Open);
    ResetActions();
    assert(Invoke(1) && queryOpens == 1 && terminations == 2 && closes == 2);
    ResetActions(); behavior[0].ActualCreateTime++;
    assert(!Invoke(1) && !terminations && !connects && !services && errors == 1 && closes == 1);
    ResetActions(); BorrowIdentity(0); behavior[0].ActualCreateTime++;
    assert(!Invoke(1) && !terminations && !connects && !services && errors == 1 && borrowed[0].Open && !closes);
    ResetActions(); behavior[0].QueryOpen = STATUS_ACCESS_DENIED;
    assert(!Invoke(1) && !terminations && !connects && !services && errors == 1 && !closes);
    ResetActions(); behavior[0].Times = STATUS_ACCESS_DENIED;
    assert(!Invoke(1) && !terminations && !connects && !services && closes == 1);
    ResetActions(); actionItems[0].CreateTime.QuadPart = 0;
    assert(!Invoke(1) && !terminations && !connects && closes == 1);
    ResetActions(); behavior[0].RemoveOnTimes = TRUE;
    assert(Invoke(1) && !terminations && !connects && closes == 1);
    ResetActions(); behavior[0].TerminateOpen = STATUS_ACCESS_DENIED; offerService = connectService = TRUE;
    assert(Invoke(1) && services == 1 && !terminations && closes == 1);
    ResetActions(); behavior[0].TerminateOpen = STATUS_ACCESS_DENIED; behavior[0].Service = STATUS_ACCESS_DENIED; offerService = connectService = TRUE;
    assert(!Invoke(1) && services == 1 && errors == 1 && closes == 1);
    ResetActions(); behavior[0].TerminateOpen = STATUS_ACCESS_DENIED; cancelService = TRUE;
    assert(!Invoke(1) && !services && !errors && closes == 1);
    ResetActions(); behavior[0].TerminateOpen = STATUS_ACCESS_DENIED; continueAfterError = FALSE;
    assert(!Invoke(2) && queryOpens == 1 && !services && errors == 1 && closes == 1);
    ResetActions(); behavior[0].ActualCreateTime++; behavior[1].TerminateOpen = STATUS_ACCESS_DENIED; offerService = connectService = TRUE;
    assert(!Invoke(2) && queryOpens == 2 && services == 1 && errors == 1 && closes == 2);
    ResetActions(); actionItems[0].ProcessId = NtCurrentProcessId(); actionItems[0].State = PH_PROCESS_ITEM_REMOVED;
    assert(Invoke(1) && !exits && !queryOpens);
    ResetActions(); actionItems[0].ProcessId = NtCurrentProcessId();
    if (!setjmp(exitJump)) { Invoke(1); assert(FALSE); }
    assert(exits == 1 && closes == 1 && !terminateOpens); NoOwnedHandles();
    ResetActions(); behavior[0].TerminateOpen = STATUS_ACCESS_DENIED; behavior[0].RemoveOnConnect = TRUE; offerService = connectService = TRUE;
    assert(Invoke(1) && !services && closes == 1);
    ResetActions(); behavior[0].Times = STATUS_PROCESS_IS_TERMINATING;
    assert(Invoke(1) && !services && !terminations && !errors && closes == 1);
    ResetActions(); behavior[0].Terminate = STATUS_ACCESS_DENIED; offerService = connectService = TRUE;
    assert(Invoke(1) && services == 1 && terminations == 1 && closes == 2);
    ResetActions(); BorrowIdentity(0); behavior[0].Times = STATUS_ACCESS_DENIED;
    assert(!Invoke(1) && !terminations && !connects && !services && errors == 1 && !closes && borrowed[0].Open);
    ResetActions(); reuseOnConfirm = TRUE; offerService = connectService = TRUE;
    assert(!Invoke(1) && queryOpens == 1 && !terminateOpens && !connects && !services && errors == 1 && closes == 1);
    ResetActions(); behavior[0].ActualCreateTime++; continueAfterError = FALSE;
    assert(!Invoke(2) && queryOpens == 1 && !terminateOpens && !services && errors == 1 && closes == 1);
    ResetActions(); behavior[0].TerminateOpen = STATUS_ACCESS_DENIED; offerService = TRUE;
    assert(!Invoke(1) && connects == 1 && !services && !errors && closes == 1);
    printf("Termination: %lu identity, stale selection, cleanup, service and self-exit scenarios passed (all endpoints mocked)\n", (unsigned long)scenarios);
}

int main(void)
{
    SelectionCases();
    TerminateCases();
    return 0;
}
