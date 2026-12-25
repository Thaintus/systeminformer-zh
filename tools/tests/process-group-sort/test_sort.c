/* run.py inserts current production source at the markers on every run. */
#include <windows.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* CAPTURED_COLUMNS */

typedef enum { NoSortOrder, AscendingSortOrder, DescendingSortOrder } PH_SORT_ORDER;
typedef struct { const wchar_t *Buffer; } PH_STRING, *PPH_STRING;
typedef struct { ULONG64 Value, Delta; } TEST_DELTA;
typedef struct {
    PPH_STRING ProcessName, UserName, FileName;
    struct { PPH_STRING FileDescription, CompanyName, FileVersion; } VersionInfo;
    FLOAT CpuUsage, CpuKernelUsage, CpuUserUsage, CpuAverageUsage;
    struct {
        ULONG64 PagefileUsage, WorkingSetSize, VirtualSize, QuotaPagedPoolUsage, QuotaNonPagedPoolUsage;
        ULONG PageFaultCount;
    } VmCounters;
    ULONG64 WorkingSetPrivateSize, SharedCommitCharge, ProcessSequenceNumber;
    ULONG NumberOfThreads, NumberOfHandles, SessionId;
    TEST_DELTA CycleTimeDelta, IoReadCountDelta, IoWriteCountDelta, IoOtherCountDelta;
    TEST_DELTA IoReadDelta, IoWriteDelta, IoOtherDelta;
    HANDLE ProcessId;
    LONG BasePriority;
    LARGE_INTEGER CreateTime, KernelTime, UserTime;
} PH_PROCESS_ITEM, *PPH_PROCESS_ITEM;
typedef struct { ULONG Count; void **Items; } TEST_LIST, *PPH_LIST;
typedef struct {
    struct { ULONG Index; } Node;
    PPH_PROCESS_ITEM ProcessItem;
    TEST_LIST *Children;
} PH_PROCESS_NODE, *PPH_PROCESS_NODE;
typedef struct { PH_PROCESS_NODE Header; PPH_STRING ApplicationName; PPH_LIST Values; } PHP_PROCESS_DISPLAY_GROUP, *PPHP_PROCESS_DISPLAY_GROUP;

static ULONG ProcessTreeListSortColumn;
static PH_SORT_ORDER ProcessTreeListSortOrder;
static unsigned long Checks;
static BOOLEAN ProcessGroupingEnabled = TRUE;
static PPH_LIST ProcessDisplayGroups;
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

#define CHECK(Expression) do { Checks++; if (!(Expression)) { \
    fprintf(stderr, "FAIL line %d column %lu order %d: %s\n", \
        __LINE__, ProcessTreeListSortColumn, ProcessTreeListSortOrder, #Expression); exit(1); \
} } while (0)
#define intcmp(a,b) (((a) > (b)) - ((a) < (b)))
#define uintcmp(a,b) intcmp(a,b)
#define intptrcmp(a,b) intcmp(a,b)
#define uintptrcmp(a,b) intcmp(a,b)
#define uint64cmp(a,b) intcmp(a,b)
#define int64cmp(a,b) intcmp(a,b)
#define singlecmp(a,b) intcmp(a,b)

static LONG PhCompareString(PPH_STRING a, PPH_STRING b, BOOLEAN ignoreCase)
{ return ignoreCase ? _wcsicmp(a->Buffer, b->Buffer) : wcscmp(a->Buffer, b->Buffer); }

static void *PhAllocateZero(size_t size) { return calloc(1, size); }
static void PhAddItemList(PPH_LIST list, void *item) { list->Items = realloc(list->Items, (list->Count + 1) * sizeof(void *)); list->Items[list->Count++] = item; }
static int PhpQueryProcessPluginValue(PPH_PROCESS_NODE node, PPHP_PROCESS_DISPLAY_GROUP group, ULONG column, PULONG64 integer, PFLOAT decimal, PBOOLEAN available)
{ (void)node; (void)group; (void)column; *integer = 0; *decimal = 0; *available = FALSE; return 0; }
/* CAPTURED_PRODUCTION */

#define REAL_COUNT 8
#define GROUP_COUNT 4
#define NODE_COUNT (REAL_COUNT + GROUP_COUNT)
static PH_PROCESS_ITEM Items[REAL_COUNT];
static PH_PROCESS_NODE NativeNodes[REAL_COUNT];
static PHP_PROCESS_DISPLAY_GROUP Groups[GROUP_COUNT];
static PPH_PROCESS_NODE Nodes[NODE_COUNT];
static TEST_LIST Caches[GROUP_COUNT];
static TEST_LIST Lists[GROUP_COUNT];
static void *Children[GROUP_COUNT][2];
static void *GroupItems[GROUP_COUNT];
static TEST_LIST GroupList = { GROUP_COUNT, GroupItems };
static PH_STRING Names[] = { { L"zeta.exe" }, { L"same.exe" }, { L"SAME.exe" }, { L"alpha.exe" } };
static PH_STRING Texts[] = { { L"" }, { L"alpha" }, { L"BETA" } };

static int Compare(PPH_PROCESS_NODE a, PPH_PROCESS_NODE b)
{ return PhpCompareProcessDisplayNodes(&a, &b); }
static int Sign(int value) { return (value > 0) - (value < 0); }

static void Initialize(void)
{
    const LONG pids[REAL_COUNT] = { 80, 4, 30, 12, 5, 42, -2, 0 };
    const ULONG64 values[REAL_COUNT] = { 2, 4, 6, 8, 3, 7, 10, 0 };
    ULONG i;

    memset(Items, 0, sizeof(Items));
    memset(NativeNodes, 0, sizeof(NativeNodes));
    memset(Groups, 0, sizeof(Groups));
    for (i = 0; i < REAL_COUNT; i++) Nodes[i] = &NativeNodes[i];
    for (i = 0; i < GROUP_COUNT; i++) {
        Nodes[REAL_COUNT + i] = &Groups[i].Header;
        Groups[i].Values = &Caches[i];
        Groups[i].ApplicationName = &Names[i % ARRAYSIZE(Names)];
    }
    for (i = 0; i < REAL_COUNT; i++)
    {
        PPH_PROCESS_ITEM item = &Items[i];
        PPH_STRING text = i % 4 ? &Texts[i % 3] : NULL;

        item->ProcessName = &Names[i % ARRAYSIZE(Names)];
        item->UserName = item->FileName = item->VersionInfo.FileDescription = text;
        item->VersionInfo.CompanyName = item->VersionInfo.FileVersion = text;
        item->ProcessId = (HANDLE)(LONG_PTR)pids[i];
        item->ProcessSequenceNumber = 100 - i;
        item->BasePriority = pids[i] % 10;
        item->SessionId = (ULONG)(i % 3);
        item->CreateTime.QuadPart = 10000 + pids[i];
        item->KernelTime.QuadPart = 200 + pids[i];
        item->UserTime.QuadPart = 2000 + pids[i];
        item->CpuUsage = (FLOAT)values[i] / 64;
        item->CpuAverageUsage = item->CpuUsage / 2;
        item->CpuKernelUsage = item->CpuUsage / 4;
        item->CpuUserUsage = item->CpuUsage - item->CpuKernelUsage;
        item->VmCounters.PagefileUsage = item->VmCounters.WorkingSetSize = values[i];
        item->VmCounters.VirtualSize = item->VmCounters.QuotaPagedPoolUsage = values[i];
        item->VmCounters.QuotaNonPagedPoolUsage = values[i];
        item->VmCounters.PageFaultCount = (ULONG)values[i];
        item->WorkingSetPrivateSize = item->SharedCommitCharge = values[i];
        item->NumberOfThreads = item->NumberOfHandles = (ULONG)values[i];
        item->CycleTimeDelta.Value = item->CycleTimeDelta.Delta = values[i];
        item->IoReadCountDelta.Value = item->IoWriteCountDelta.Value = item->IoOtherCountDelta.Value = values[i];
        item->IoReadDelta.Value = item->IoWriteDelta.Value = item->IoOtherDelta.Value = values[i];
        item->IoReadDelta.Delta = item->IoWriteDelta.Delta = item->IoOtherDelta.Delta = values[i] / 2;
        (*Nodes[i]).ProcessItem = item;
        (*Nodes[i]).Node.Index = i;
    }
    for (i = 0; i < GROUP_COUNT; i++)
    {
        Children[i][0] = Nodes[i * 2];
        Children[i][1] = Nodes[i * 2 + 1];
        Lists[i].Count = 2;
        Lists[i].Items = Children[i];
        (*Nodes[REAL_COUNT + i]).ProcessItem = &Items[i * 2];
        (*Nodes[REAL_COUNT + i]).Children = &Lists[i];
        GroupItems[i] = Nodes[REAL_COUNT + i];
        (*Nodes[REAL_COUNT + i]).Node.Index = REAL_COUNT + i;
    }
    ProcessDisplayGroups = &GroupList;
    PhpRebuildProcessDisplayGroupIndex();
}

static void CheckOrderingLaws(void)
{
    int matrix[NODE_COUNT][NODE_COUNT];
    PPH_PROCESS_NODE shuffled[NODE_COUNT];
    ULONG i, j, k, rotation;

    for (i = 0; i < NODE_COUNT; i++)
    for (j = 0; j < NODE_COUNT; j++)
        matrix[i][j] = Sign(Compare(&(*Nodes[i]), &(*Nodes[j])));
    for (i = 0; i < NODE_COUNT; i++)
    {
        CHECK(matrix[i][i] == 0);
        for (j = 0; j < NODE_COUNT; j++)
        {
            CHECK(matrix[i][j] == -matrix[j][i]);
            for (k = 0; k < NODE_COUNT; k++)
            {
                if (matrix[i][j] <= 0 && matrix[j][k] <= 0)
                    CHECK(matrix[i][k] <= 0);
                if (matrix[i][j] < 0 && matrix[j][k] < 0)
                    CHECK(matrix[i][k] < 0);
            }
        }
    }
    for (rotation = 0; rotation < NODE_COUNT; rotation++)
    {
        for (i = 0; i < NODE_COUNT; i++)
            shuffled[i] = Nodes[(NODE_COUNT - i - 1 + rotation) % NODE_COUNT];
        qsort(shuffled, NODE_COUNT, sizeof(shuffled[0]), PhpCompareProcessDisplayNodes);
        for (i = 0; i < NODE_COUNT; i++)
        for (j = i + 1; j < NODE_COUNT; j++)
            CHECK(Compare(shuffled[i], shuffled[j]) <= 0);
    }
}

static void TestNumericDelegation(void)
{
    const ULONG columns[] = { PHPRTLC_PID, PHPRTLC_PIDHEX, PHPRTLC_PRIORITYCLASS, PHPRTLC_BASEPRIORITY,
        PHPRTLC_SESSIONID, PHPRTLC_STARTTIME, PHPRTLC_TOTALCPUTIME, PHPRTLC_KERNELCPUTIME,
        PHPRTLC_USERCPUTIME, PHPRTLC_RELATIVESTARTTIME, PHPRTLC_TIMELINE };
    size_t column;
    int order;
    ULONG i, j;

    for (column = 0; column < ARRAYSIZE(columns); column++)
    for (order = AscendingSortOrder; order <= DescendingSortOrder; order++)
    {
        _CoreCrtNonSecureSearchSortCompareFunction native;
        ProcessTreeListSortColumn = columns[column];
        ProcessTreeListSortOrder = (PH_SORT_ORDER)order;
        native = PhpGetProcessTreeSortFunction(columns[column]);
        CHECK(native != NULL);
        for (i = 0; i < REAL_COUNT; i++)
        for (j = 0; j < REAL_COUNT; j++)
        {
            PPH_PROCESS_NODE a = &(*Nodes[i]), b = Nodes[j];
            CHECK(Sign(Compare(a, b)) == Sign(native(&a, &b)));
        }
        for (i = REAL_COUNT; i < NODE_COUNT; i++)
        for (j = 0; j < REAL_COUNT; j++)
            CHECK(Sign(Compare(&(*Nodes[i]), &(*Nodes[j]))) == (order == AscendingSortOrder ? -1 : 1));
        CheckOrderingLaws();
    }
    ProcessTreeListSortColumn = PHPRTLC_PID;
    ProcessTreeListSortOrder = AscendingSortOrder;
    CHECK(Compare(&(*Nodes[0]), &(*Nodes[1])) > 0); // 80 versus 4, independent of name order.
    CHECK(Compare(&(*Nodes[6]), &(*Nodes[7])) < 0); // Pseudo PID -2 precedes Idle 0.
    ProcessTreeListSortOrder = DescendingSortOrder;
    CHECK(Compare(&(*Nodes[0]), &(*Nodes[1])) < 0);
}

static void TestSharedColumns(void)
{
    const ULONG columns[] = { PHPRTLC_NAME, PHPRTLC_USERNAME, PHPRTLC_DESCRIPTION, PHPRTLC_COMPANYNAME,
        PHPRTLC_VERSION, PHPRTLC_FILENAME, PHPRTLC_CPU, PHPRTLC_CPUAVERAGE, PHPRTLC_CPUKERNEL, PHPRTLC_CPUUSER,
        PHPRTLC_PRIVATEBYTES, PHPRTLC_WORKINGSET, PHPRTLC_PRIVATEWS, PHPRTLC_VIRTUALSIZE,
        PHPRTLC_COMMITSIZE, PHPRTLC_PAGEDPOOL, PHPRTLC_NONPAGEDPOOL, PHPRTLC_THREADS,
        PHPRTLC_HANDLES, PHPRTLC_PAGEFAULTS, PHPRTLC_CYCLES, PHPRTLC_CYCLESDELTA,
        PHPRTLC_IOREADS, PHPRTLC_IOWRITES, PHPRTLC_IOOTHER, PHPRTLC_IOREADBYTES,
        PHPRTLC_IOWRITEBYTES, PHPRTLC_IOOTHERBYTES, PHPRTLC_IOTOTALBYTES,
        PHPRTLC_IOTOTALRATE, PHPRTLC_IORORATE, PHPRTLC_IOWRATE };
    size_t column;
    int order;

    for (column = 0; column < ARRAYSIZE(columns); column++)
    for (order = AscendingSortOrder; order <= DescendingSortOrder; order++)
    {
        ProcessTreeListSortColumn = columns[column];
        ProcessTreeListSortOrder = (PH_SORT_ORDER)order;
        CheckOrderingLaws();
    }
    ProcessTreeListSortColumn = PHPRTLC_PRIVATEBYTES;
    ProcessTreeListSortOrder = AscendingSortOrder;
    CHECK(Compare(&(*Nodes[REAL_COUNT]), &(*Nodes[4])) > 0); // Group sum 2+4 exceeds real value 3.
    CHECK(Compare(&(*Nodes[REAL_COUNT]), &(*Nodes[5])) < 0); // Group sum 6 is below real value 7.
    ProcessTreeListSortColumn = PHPRTLC_CPU;
    CHECK(Compare(&(*Nodes[REAL_COUNT]), &(*Nodes[4])) > 0);
    CHECK(Compare(&(*Nodes[REAL_COUNT]), &(*Nodes[5])) < 0);
    ProcessTreeListSortColumn = PHPRTLC_USERNAME;
    CHECK(Compare(&(*Nodes[0]), &(*Nodes[1])) > 0); // Null sorts after a non-null shared text.
    CHECK(Compare(&(*Nodes[REAL_COUNT]), &(*Nodes[1])) > 0);
    ProcessTreeListSortOrder = DescendingSortOrder;
    CHECK(Compare(&(*Nodes[0]), &(*Nodes[1])) < 0);
    CHECK(Compare(&(*Nodes[REAL_COUNT]), &(*Nodes[1])) < 0);

    ProcessTreeListSortOrder = NoSortOrder;
    ProcessTreeListSortColumn = PHPRTLC_PID;
    CheckOrderingLaws(); // No-sort grouping falls back to a shared name ordering.
}

int main(void)
{
    ULONG i;

    Initialize();
    TestNumericDelegation();
    TestSharedColumns();
    // Telemetry may be unavailable for one process while other sequence IDs exist.
    Items[2].ProcessSequenceNumber = 0;
    TestNumericDelegation();
    TestSharedColumns();
    // Older providers may have no sequence IDs; index/PID tie-breaking still applies.
    for (i = 0; i < REAL_COUNT; i++)
        Items[i].ProcessSequenceNumber = 0;
    TestNumericDelegation();
    TestSharedColumns();
    printf("Process grouping sort: %lu checks passed.\n", Checks);
    for (i = 0; i < GROUP_COUNT; i++) {
        for (ULONG j = 0; j < Caches[i].Count; j++) free(Caches[i].Items[j]);
        free(Caches[i].Items);
    }
    free(ProcessDisplayGroupIndex);
    return 0;
}

