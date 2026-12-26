/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     jxy-s   2024
 *
 */

#include <phapp.h>
#include <emenu.h>
#include <mainwnd.h>
#include <memsrch.h>
#include <memprv.h>
#include <procprv.h>
#include <settings.h>
#include <phsettings.h>
#include <strsrch.h>
#include <colmgr.h>
#include <cpysave.h>

#define WM_PH_MEMSEARCH_SHOWMENU    (WM_USER + 3000)
#define WM_PH_MEMSEARCH_FINISHED    (WM_USER + 3001)

#define PH_MEMSTRINGS_FILTER_TIMER (PH_WINDOW_TIMER_DEFAULT + 1)

static CONST PH_STRINGREF EmptyStringsText = PH_STRINGREF_INIT(L"There are no strings to display.");
static CONST PH_STRINGREF LoadingStringsText = PH_STRINGREF_INIT(L"Loading strings...");

typedef struct _PH_MEMSTRINGS_SETTINGS
{
    ULONG MinimumLength;

    union
    {
        struct
        {
            ULONG Ansi : 1;
            ULONG Unicode : 1;
            ULONG ExtendedCharSet : 1;
            ULONG Private : 1;
            ULONG Image : 1;
            ULONG Mapped : 1;
            ULONG ZeroPadAddresses : 1;
            ULONG Spare : 25;
        };

        ULONG Flags;
    };
} PH_MEMSTRINGS_SETTINGS, *PPH_MEMSTRINGS_SETTINGS;

typedef struct _PH_MEMSTRINGS_CONTEXT
{
    PPH_PROCESS_ITEM ProcessItem;
    HANDLE ProcessHandle;
    BOOLEAN UseClone;
    HANDLE CloneHandle;

    HWND WindowHandle;
    HICON WindowIcon;
    HWND TreeNewHandle;
    HWND MessageHandle;
    HWND SearchHandle;
    HWND FilterHandle;
    RECT MinimumSize;
    ULONG_PTR SearchMatchHandle;
    PH_LAYOUT_MANAGER LayoutManager;
    PH_TN_FILTER_SUPPORT FilterSupport;
    PH_CM_MANAGER Cm;
    ULONG TreeNewSortColumn;
    PH_SORT_ORDER TreeNewSortOrder;
    BOOLEAN NeedsSort;
    PPH_LIST NodeList;

    BOOLEAN StopSearch;
    HANDLE SearchThreadHandle;
    PPH_LIST SearchResults;
    PH_QUEUED_LOCK SearchResultsLock;

    PH_MEMSTRINGS_SETTINGS Settings;

    ULONG ThreadCount;              // 0 = auto (CPU count), 1..N = fixed
    struct _PH_MEMSTRINGS_NODE_SLAB* SlabHead;
    PH_QUEUED_LOCK SlabLock;
    PPH_LIST StringArenaList;
    PH_QUEUED_LOCK StringArenaLock;
} PH_MEMSTRINGS_CONTEXT, *PPH_MEMSTRINGS_CONTEXT;

typedef enum _PH_MEMSTRINGS_TREE_COLUMN_ITEM
{
    PH_MEMSTRINGS_TREE_COLUMN_ITEM_INDEX,
    PH_MEMSTRINGS_TREE_COLUMN_ITEM_BASE_ADDRESS,
    PH_MEMSTRINGS_TREE_COLUMN_ITEM_ADDRESS,
    PH_MEMSTRINGS_TREE_COLUMN_ITEM_TYPE,
    PH_MEMSTRINGS_TREE_COLUMN_ITEM_LENGTH,
    PH_MEMSTRINGS_TREE_COLUMN_ITEM_STRING,
    PH_MEMSTRINGS_TREE_COLUMN_ITEM_PROTECTION,
    PH_MEMSTRINGS_TREE_COLUMN_ITEM_MEMORY_TYPE,
    PH_MEMSTRINGS_TREE_COLUMN_ITEM_MAXIMUM
} PH_MEMSTRINGS_TREE_COLUMN_ITEM;

typedef struct _PH_MEMSTRINGS_NODE
{
    PH_TREENEW_NODE Node;

    ULONG Index;
    BOOLEAN Unicode;
    PVOID BaseAddress;
    PVOID Address;
    PH_STRINGREF StringRef;
    ULONG Protection;
    ULONG MemoryType;

    PPH_STRING IndexText;
    PPH_STRING BaseAddressText;
    PPH_STRING AddressText;
    PPH_STRING LengthText;
    PPH_STRING ProtectionText;
    // No TextCache array: PPH_STRING fields serve as the per-node cache.
    // GetCellText does not set TN_CACHE so TreeNew calls us per visible cell,
    // but each call is a pointer lookup once the string is allocated.
} PH_MEMSTRINGS_NODE, *PPH_MEMSTRINGS_NODE;

#define MEMSTRINGS_SLAB_CAPACITY 256

typedef struct _PH_MEMSTRINGS_NODE_SLAB
{
    struct _PH_MEMSTRINGS_NODE_SLAB* Next;
    ULONG Used;
    PH_MEMSTRINGS_NODE Nodes[MEMSTRINGS_SLAB_CAPACITY];
} PH_MEMSTRINGS_NODE_SLAB, *PPH_MEMSTRINGS_NODE_SLAB;

typedef struct _PH_MEMSTRINGS_SEARCH_CONTEXT
{
    PPH_MEMSTRINGS_CONTEXT TreeContext;
    MEMORY_BASIC_INFORMATION BasicInfo;
    PVOID CurrentReadAddress;
    PVOID NextReadAddress;
    SIZE_T ReadRemaning;
    PBYTE Buffer;
    SIZE_T BufferSize;
    PMEMORY_BASIC_INFORMATION RegionArray;
    ULONG RegionEnd;
    ULONG CurrentRegionIndex;
    PPH_MEMSTRINGS_NODE LocalBatch[1024];
    ULONG LocalBatchCount;
    PPH_MEMSTRINGS_NODE_SLAB CurrentSlab;
    PWCHAR StringBuffer;
    SIZE_T StringBufferUsed;
    SIZE_T StringBufferCapacity;
} PH_MEMSTRINGS_SEARCH_CONTEXT, *PPH_MEMSTRINGS_SEARCH_CONTEXT;

typedef struct _PH_MEMSTRINGS_WORKER_CONTEXT
{
    PPH_MEMSTRINGS_CONTEXT TreeContext;
    PMEMORY_BASIC_INFORMATION RegionArray;
    ULONG RegionStart;
    ULONG RegionEnd;
} PH_MEMSTRINGS_WORKER_CONTEXT, *PPH_MEMSTRINGS_WORKER_CONTEXT;

BOOLEAN PhpShowMemoryStringTreeDialog(
    _In_ HWND ParentWindowHandle,
    _In_ PPH_PROCESS_ITEM ProcessItem,
    _In_opt_ PPH_MEMSTRINGS_CONTEXT SourceContext,
    _In_ BOOLEAN UseClone
    );

VOID PhpShowMemoryEditor(
    PPH_MEMSTRINGS_CONTEXT context,
    PPH_MEMSTRINGS_NODE node
    );

static PPH_MEMSTRINGS_NODE PhpAllocateStringNode(
    _Inout_ PPH_MEMSTRINGS_SEARCH_CONTEXT Context,
    _In_ PCPH_STRINGREF String
    )
{
    PPH_MEMSTRINGS_CONTEXT treeContext = Context->TreeContext;
    PPH_MEMSTRINGS_NODE_SLAB slab = Context->CurrentSlab;
    PPH_MEMSTRINGS_NODE node;
    SIZE_T chars = String->Length / sizeof(WCHAR);

    if (!slab || slab->Used == MEMSTRINGS_SLAB_CAPACITY)
    {
        slab = PhAllocateZero(sizeof(PH_MEMSTRINGS_NODE_SLAB));

        PhAcquireQueuedLockExclusive(&treeContext->SlabLock);
        slab->Next = treeContext->SlabHead;
        treeContext->SlabHead = slab;
        PhReleaseQueuedLockExclusive(&treeContext->SlabLock);

        Context->CurrentSlab = slab;
    }

    // Grow per worker, keeping earlier buffers stable for the lifetime of the view.
    if (chars + 1 > Context->StringBufferCapacity - Context->StringBufferUsed)
    {
        SIZE_T capacity = Context->StringBufferCapacity ? min(Context->StringBufferCapacity * 2, 1024 * 1024) : 64 * 1024;

        Context->StringBufferCapacity = max(capacity, chars + 1);
        Context->StringBuffer = PhAllocate(Context->StringBufferCapacity * sizeof(WCHAR));
        Context->StringBufferUsed = 0;

        PhAcquireQueuedLockExclusive(&treeContext->StringArenaLock);
        PhAddItemList(treeContext->StringArenaList, Context->StringBuffer);
        PhReleaseQueuedLockExclusive(&treeContext->StringArenaLock);
    }

    node = &slab->Nodes[slab->Used++];
    node->StringRef.Buffer = Context->StringBuffer + Context->StringBufferUsed;
    node->StringRef.Length = String->Length;
    memcpy(node->StringRef.Buffer, String->Buffer, String->Length);
    node->StringRef.Buffer[chars] = UNICODE_NULL;
    Context->StringBufferUsed += chars + 1;

    return node;
}

static VOID PhpFlushLocalStringsBatch(
    _In_ PPH_MEMSTRINGS_SEARCH_CONTEXT Context
    )
{
    PPH_MEMSTRINGS_CONTEXT treeContext = Context->TreeContext;

    PhAcquireQueuedLockExclusive(&treeContext->SearchResultsLock);
    PhAddItemsList(treeContext->SearchResults, (PVOID*)Context->LocalBatch, Context->LocalBatchCount);
    PhReleaseQueuedLockExclusive(&treeContext->SearchResultsLock);

    Context->LocalBatchCount = 0;
}

_Function_class_(PH_STRING_SEARCH_CALLBACK)
BOOLEAN NTAPI PhpMemoryStringSearchTreeCallback(
    _In_ PPH_STRING_SEARCH_RESULT Result,
    _In_opt_ PVOID Context
    )
{
    PPH_MEMSTRINGS_SEARCH_CONTEXT context;
    PPH_MEMSTRINGS_CONTEXT treeContext;
    PPH_MEMSTRINGS_NODE node;

    assert(Context);

    context = Context;
    treeContext = context->TreeContext;

    node = PhpAllocateStringNode(context, &Result->String);
    node->Unicode = Result->Encoding == PH_STRING_SEARCH_ENCODING_UTF16;
    node->BaseAddress = context->BasicInfo.BaseAddress;
    node->Address = PTR_ADD_OFFSET(context->CurrentReadAddress, PTR_SUB_OFFSET(Result->Address, context->Buffer));
    node->Protection = context->BasicInfo.Protect;
    node->MemoryType = context->BasicInfo.Type;

    context->LocalBatch[context->LocalBatchCount++] = node;
    if (context->LocalBatchCount >= RTL_NUMBER_OF(context->LocalBatch))
        PhpFlushLocalStringsBatch(context);

    return !!ReadBooleanAcquire(&treeContext->StopSearch);
}

static VOID PhpFreeMemoryStringsStorage(
    _In_ PPH_MEMSTRINGS_CONTEXT Context
    )
{
    PPH_MEMSTRINGS_NODE_SLAB slab = Context->SlabHead;
    while (slab)
    {
        PPH_MEMSTRINGS_NODE_SLAB next = slab->Next;
        PhFree(slab);
        slab = next;
    }
    Context->SlabHead = NULL;

    if (!Context->StringArenaList)
        return;

    for (ULONG i = 0; i < Context->StringArenaList->Count; i++)
        PhFree(Context->StringArenaList->Items[i]);

    PhClearReference(&Context->StringArenaList);
}

_Function_class_(PH_STRING_SEARCH_NEXT_BUFFER)
_Must_inspect_result_
NTSTATUS NTAPI PhpMemoryStringSearchTreeNextBufferParallel(
    _Inout_bytecount_(*Length) PVOID* Buffer,
    _Out_ PSIZE_T Length,
    _In_opt_ PVOID Context
    )
{
    NTSTATUS status;
    HANDLE handle;
    PPH_MEMSTRINGS_SEARCH_CONTEXT context;

    assert(Context);

    context = Context;

    if (context->TreeContext->UseClone)
        handle = context->TreeContext->CloneHandle;
    else
        handle = context->TreeContext->ProcessHandle;

    *Buffer = NULL;
    *Length = 0;

    for (;;)
    {
        if (ReadBooleanAcquire(&context->TreeContext->StopSearch))
            return STATUS_CANCELLED;

        if (context->ReadRemaning == 0)
        {
            if (context->CurrentRegionIndex >= context->RegionEnd)
                return STATUS_NO_MORE_ENTRIES;

            context->BasicInfo = context->RegionArray[context->CurrentRegionIndex++];
            context->NextReadAddress = context->BasicInfo.BaseAddress;
            context->ReadRemaning = context->BasicInfo.RegionSize;

            if (context->ReadRemaning == 0)
                continue;

            {
                SIZE_T bufLength = min(context->ReadRemaning, 32 * 1024 * 1024);
                if (bufLength > context->BufferSize)
                {
                    context->Buffer = PhReAllocate(context->Buffer, bufLength);
                    context->BufferSize = bufLength;
                }
            }
        }

        context->CurrentReadAddress = context->NextReadAddress;
        {
            SIZE_T length = min(context->ReadRemaning, context->BufferSize);

            if (NT_SUCCESS(status = PhReadVirtualMemory(
                handle,
                context->CurrentReadAddress,
                context->Buffer,
                length,
                &length
                )))
            {
                *Buffer = context->Buffer;
                *Length = length;
                context->ReadRemaning -= length;
                context->NextReadAddress = PTR_ADD_OFFSET(context->NextReadAddress, length);
                return STATUS_SUCCESS;
            }
        }

        context->ReadRemaning = 0;
    }
}

_Function_class_(USER_THREAD_START_ROUTINE)
static NTSTATUS PhpMemoryStringsWorkerThread(
    _In_ PVOID Parameter
    )
{
    PPH_MEMSTRINGS_WORKER_CONTEXT worker = Parameter;
    PH_MEMSTRINGS_SEARCH_CONTEXT context;

    memset(&context, 0, sizeof(context));
    context.TreeContext = worker->TreeContext;
    context.RegionArray = worker->RegionArray;
    context.RegionEnd = worker->RegionEnd;
    context.CurrentRegionIndex = worker->RegionStart;

    PhSearchStrings(
        worker->TreeContext->Settings.MinimumLength,
        !!worker->TreeContext->Settings.ExtendedCharSet,
        PhpMemoryStringSearchTreeNextBufferParallel,
        PhpMemoryStringSearchTreeCallback,
        &context
        );

    if (context.LocalBatchCount > 0)
        PhpFlushLocalStringsBatch(&context);

    if (context.Buffer)
        PhFree(context.Buffer);

    return STATUS_SUCCESS;
}

_Function_class_(USER_THREAD_START_ROUTINE)
NTSTATUS PhpMemorySearchStringsThread(
    _In_ PPH_MEMSTRINGS_CONTEXT Context
    )
{
    HANDLE handle;
    ULONG typeMask;
    PMEMORY_BASIC_INFORMATION regionArray;
    ULONG regionCount;
    ULONG regionCapacity;

    handle = Context->UseClone ? Context->CloneHandle : Context->ProcessHandle;

    typeMask = 0;
    if (Context->Settings.Private)
        SetFlag(typeMask, MEM_PRIVATE);
    if (Context->Settings.Image)
        SetFlag(typeMask, MEM_IMAGE);
    if (Context->Settings.Mapped)
        SetFlag(typeMask, MEM_MAPPED);

    if (!typeMask)
        goto Finished;

    regionCapacity = 256;
    regionCount = 0;
    regionArray = PhAllocate(regionCapacity * sizeof(MEMORY_BASIC_INFORMATION));

    {
        PVOID address = NULL;
        MEMORY_BASIC_INFORMATION basicInfo;

        while (NT_SUCCESS(NtQueryVirtualMemory(
            handle,
            address,
            MemoryBasicInformation,
            &basicInfo,
            sizeof(MEMORY_BASIC_INFORMATION),
            NULL
            )))
        {
            if (ReadBooleanAcquire(&Context->StopSearch))
                break;

            if (basicInfo.State == MEM_COMMIT &&
                !FlagOn(basicInfo.Protect, PAGE_NOACCESS | PAGE_GUARD) &&
                FlagOn(basicInfo.Type, typeMask))
            {
                if (regionCount >= regionCapacity)
                {
                    regionCapacity *= 2;
                    regionArray = PhReAllocate(regionArray, regionCapacity * sizeof(MEMORY_BASIC_INFORMATION));
                }
                regionArray[regionCount++] = basicInfo;
            }

            address = PTR_ADD_OFFSET(basicInfo.BaseAddress, basicInfo.RegionSize);
        }
    }

    if (regionCount > 0 && !ReadBooleanAcquire(&Context->StopSearch))
    {
        PH_MEMSTRINGS_WORKER_CONTEXT workers[MAXIMUM_WAIT_OBJECTS];
        HANDLE threadHandles[MAXIMUM_WAIT_OBJECTS];
        ULONG threadsCreated = 0;
        ULONG threadCount = Context->ThreadCount ? Context->ThreadCount : PhSystemBasicInformation.NumberOfProcessors;

        threadCount = min(max(threadCount, 1), min(regionCount, RTL_NUMBER_OF(workers)));

        for (ULONG t = 0; t < threadCount && !ReadBooleanAcquire(&Context->StopSearch); t++)
        {
            PPH_MEMSTRINGS_WORKER_CONTEXT worker = &workers[t];

            worker->TreeContext = Context;
            worker->RegionArray = regionArray;
            worker->RegionStart = (ULONG)((ULONG64)t * regionCount / threadCount);
            worker->RegionEnd = (ULONG)((ULONG64)(t + 1) * regionCount / threadCount);

            // The search thread handles the last partition and any worker that could not start.
            if (t + 1 < threadCount && NT_SUCCESS(PhCreateThreadEx(
                &threadHandles[threadsCreated],
                PhpMemoryStringsWorkerThread,
                worker
                )))
            {
                threadsCreated++;
            }
            else
            {
                PhpMemoryStringsWorkerThread(worker);
            }
        }

        // Both the partition descriptors and the regions must outlive every worker.
        for (ULONG t = 0; t < threadsCreated; t++)
        {
            NtWaitForSingleObject(threadHandles[t], FALSE, NULL);
            NtClose(threadHandles[t]);
        }
    }

    PhFree(regionArray);

Finished:
    if (!ReadBooleanAcquire(&Context->StopSearch))
        PostMessage(Context->WindowHandle, WM_PH_MEMSEARCH_FINISHED, 0, 0);

    return STATUS_SUCCESS;
}

static ULONG PhpMemoryStringsUpdateInterval(
    _In_ ULONG Count
    )
{
    if (Count >= 500000)
        return 400;
    if (Count >= 150000)
        return 250;
    return 200;
}

VOID PhpAddPendingMemoryStringsNodes(
    _In_ PPH_MEMSTRINGS_CONTEXT Context
    )
{
    ULONG start = Context->NodeList->Count;

    // Only transfer pointers under the lock. Filtering can be slow and must not block producers.
    PhAcquireQueuedLockExclusive(&Context->SearchResultsLock);
    PhAddItemsList(Context->NodeList, Context->SearchResults->Items, Context->SearchResults->Count);
    PhClearList(Context->SearchResults);
    PhReleaseQueuedLockExclusive(&Context->SearchResultsLock);

    if (start == Context->NodeList->Count)
        return;

    for (ULONG i = start; i < Context->NodeList->Count; i++)
    {
        PPH_MEMSTRINGS_NODE entry = Context->NodeList->Items[i];

        // Workers finish batches out of order. Number rows once, in publication order.
        entry->Index = i + 1;
        entry->Node.Expanded = TRUE;
        entry->Node.Visible = PhApplyTreeNewFiltersToNode(&Context->FilterSupport, &entry->Node);
    }

    if (Context->TreeNewSortColumn != PH_MEMSTRINGS_TREE_COLUMN_ITEM_INDEX ||
        Context->TreeNewSortOrder == DescendingSortOrder)
    {
        Context->NeedsSort = TRUE;
    }

    if (PhpMemoryStringsUpdateInterval(start) != PhpMemoryStringsUpdateInterval(Context->NodeList->Count))
    {
        PhSetTimer(Context->WindowHandle, PH_WINDOW_TIMER_DEFAULT,
            PhpMemoryStringsUpdateInterval(Context->NodeList->Count), NULL);
    }

    TreeNew_NodesStructured(Context->TreeNewHandle);
}

VOID PhpLoadSettingsMemoryStrings(
    _In_ PPH_MEMSTRINGS_CONTEXT Context
    )
{
    PPH_STRING settings;
    PPH_STRING sortSettings;

    settings = PhGetStringSetting(SETTING_MEM_STRINGS_TREE_LIST_COLUMNS);
    sortSettings = PhGetStringSetting(SETTING_MEM_STRINGS_TREE_LIST_SORT);
    Context->Settings.Flags = PhGetIntegerSetting(SETTING_MEM_STRINGS_TREE_LIST_FLAGS);
    Context->Settings.MinimumLength = PhGetIntegerSetting(SETTING_MEM_STRINGS_MINIMUM_LENGTH);

    PhCmLoadSettingsEx(Context->TreeNewHandle, &Context->Cm, 0, &settings->sr, &sortSettings->sr);

    PhDereferenceObject(settings);
    PhDereferenceObject(sortSettings);
}

VOID PhpSaveSettingsMemoryStrings(
    _In_ PPH_MEMSTRINGS_CONTEXT Context
    )
{
    PPH_STRING settings;
    PPH_STRING sortSettings;

    settings = PhCmSaveSettingsEx(Context->TreeNewHandle, &Context->Cm, 0, &sortSettings);

    PhSetIntegerSetting(SETTING_MEM_STRINGS_MINIMUM_LENGTH, Context->Settings.MinimumLength);
    PhSetIntegerSetting(SETTING_MEM_STRINGS_TREE_LIST_FLAGS, Context->Settings.Flags);
    PhSetStringSetting2(SETTING_MEM_STRINGS_TREE_LIST_COLUMNS, &settings->sr);
    PhSetStringSetting2(SETTING_MEM_STRINGS_TREE_LIST_SORT, &sortSettings->sr);

    PhDereferenceObject(settings);
    PhDereferenceObject(sortSettings);
}

VOID PhpInvalidateMemoryStringsAddresses(
    _In_ PPH_MEMSTRINGS_CONTEXT Context
    )
{
    for (ULONG i = 0; i < Context->NodeList->Count; i++)
    {
        PPH_MEMSTRINGS_NODE node = (PPH_MEMSTRINGS_NODE)Context->NodeList->Items[i];

        PhClearReference(&node->BaseAddressText);
        PhClearReference(&node->AddressText);
    }

    TreeNew_NodesStructured(Context->TreeNewHandle);
}

BOOLEAN PhpGetSelectedMemoryStringsNodes(
    _In_ PPH_MEMSTRINGS_CONTEXT Context,
    _Out_ PPH_MEMSTRINGS_NODE** Nodes,
    _Out_ PULONG NumberOfNodes
    )
{
    PPH_LIST list = PhCreateList(2);

    for (ULONG i = 0; i < Context->NodeList->Count; i++)
    {
        PPH_MEMSTRINGS_NODE node = (PPH_MEMSTRINGS_NODE)Context->NodeList->Items[i];

        if (node->Node.Selected)
            PhAddItemList(list, node);
    }

    if (list->Count)
    {
        *Nodes = PhAllocateCopy(list->Items, sizeof(PVOID) * list->Count);
        *NumberOfNodes = list->Count;

        PhDereferenceObject(list);
        return TRUE;
    }

    *Nodes = NULL;
    *NumberOfNodes = 0;

    PhDereferenceObject(list);
    return FALSE;
}

static VOID PhpCopyFilteredMemoryStringsNodes(
    _In_ PPH_MEMSTRINGS_CONTEXT Source,
    _Inout_ PPH_MEMSTRINGS_CONTEXT Destination
    )
{
    PH_MEMSTRINGS_SEARCH_CONTEXT allocator = { 0 };

    // A filter click can arrive before the typing debounce timer fires.
    if (PhKillTimer(Source->WindowHandle, PH_MEMSTRINGS_FILTER_TIMER))
        PhApplyTreeNewFilters(&Source->FilterSupport);

    allocator.TreeContext = Destination;
    Destination->NodeList = PhCreateList(16);
    Destination->StringArenaList = PhCreateList(1);
    Destination->NeedsSort = TRUE;

    // A filtered view can outlive a refresh or close of the original window.
    // Copy the values, never the tree state or lazily formatted display strings.
    for (ULONG i = 0; i < Source->NodeList->Count; i++)
    {
        PPH_MEMSTRINGS_NODE node = Source->NodeList->Items[i];

        if (node->Node.Visible)
        {
            PPH_MEMSTRINGS_NODE copy = PhpAllocateStringNode(&allocator, &node->StringRef);

            copy->Index = node->Index;
            copy->Unicode = node->Unicode;
            copy->BaseAddress = node->BaseAddress;
            copy->Address = node->Address;
            copy->Protection = node->Protection;
            copy->MemoryType = node->MemoryType;
            copy->Node.Expanded = TRUE;
            PhAddItemList(Destination->NodeList, copy);
        }
    }
}

_Function_class_(PH_TN_FILTER_FUNCTION)
BOOLEAN PhpMemoryStringsTreeFilterCallback(
    _In_ PPH_TREENEW_NODE Node,
    _In_opt_ PVOID Context
    )
{
    PPH_MEMSTRINGS_CONTEXT context = Context;
    PPH_MEMSTRINGS_NODE node = (PPH_MEMSTRINGS_NODE)Node;

    assert(Context);

    if (!context->Settings.Ansi && !node->Unicode)
        return FALSE;
    if (!context->Settings.Unicode && node->Unicode)
        return FALSE;

    if (!context->SearchMatchHandle)
        return TRUE;

    return PhSearchControlMatchResult(context->SearchMatchHandle, PhSearchControlMatch(context->SearchMatchHandle, &node->StringRef));
}

_Function_class_(PH_SEARCHCONTROL_CALLBACK)
VOID NTAPI PvpStringsSearchControlCallback(
    _In_ ULONG_PTR MatchHandle,
    _In_opt_ PVOID Context
    )
{
    PPH_MEMSTRINGS_CONTEXT context = Context;

    assert(context);

    context->SearchMatchHandle = MatchHandle;

    if (!context->NodeList)
        return;

    // Debounce large lists only while typing. Idle result windows need no periodic timer.
    if (context->NodeList->Count >= 150000 && PhSetTimer(context->WindowHandle,
        PH_MEMSTRINGS_FILTER_TIMER, PhpMemoryStringsUpdateInterval(context->NodeList->Count) * 2, NULL))
    {
        return;
    }

    PhApplyTreeNewFilters(&context->FilterSupport);
}

static VOID PhpClearMemoryStringsNodeList(
    _Inout_ PPH_LIST NodeList
    )
{
    // Only published nodes can have formatted display strings.
    for (ULONG i = 0; i < NodeList->Count; i++)
    {
        PPH_MEMSTRINGS_NODE node = (PPH_MEMSTRINGS_NODE)NodeList->Items[i];
        if (node->IndexText)       PhDereferenceObject(node->IndexText);
        if (node->BaseAddressText) PhDereferenceObject(node->BaseAddressText);
        if (node->AddressText)     PhDereferenceObject(node->AddressText);
        if (node->LengthText)      PhDereferenceObject(node->LengthText);
        if (node->ProtectionText)  PhDereferenceObject(node->ProtectionText);
    }
    PhClearList(NodeList);
}

static VOID PhpStopMemoryStringsSearch(
    _In_ PPH_MEMSTRINGS_CONTEXT Context
    )
{
    if (Context->SearchThreadHandle)
    {
        PhKillTimer(Context->WindowHandle, PH_WINDOW_TIMER_DEFAULT);
        WriteBooleanRelease(&Context->StopSearch, TRUE);
        NtWaitForSingleObject(Context->SearchThreadHandle, FALSE, NULL);
        NtClose(Context->SearchThreadHandle);
        Context->SearchThreadHandle = NULL;
        WriteBooleanRelease(&Context->StopSearch, FALSE);
    }

    if (Context->CloneHandle)
    {
        NtTerminateProcess(Context->CloneHandle, STATUS_PROCESS_CLONED);
        NtClose(Context->CloneHandle);
        Context->CloneHandle = NULL;
    }

    PhClearReference(&Context->SearchResults);
}

static VOID PhpClearMemoryStringsTree(
    _In_ PPH_MEMSTRINGS_CONTEXT Context
    )
{
    MSG message;

    PhpStopMemoryStringsSearch(Context);
    PhKillTimer(Context->WindowHandle, PH_MEMSTRINGS_FILTER_TIMER);

    // Drop an already posted completion before a new search can start.
    while (PeekMessage(&message, Context->WindowHandle, WM_PH_MEMSEARCH_FINISHED, WM_PH_MEMSEARCH_FINISHED, PM_REMOVE))
        NOTHING;

    // Pending nodes have no display state. Discard them with their slabs without publishing them.
    PhpClearMemoryStringsNodeList(Context->NodeList);
    PhpFreeMemoryStringsStorage(Context);
    Context->NeedsSort = FALSE;
}

static VOID PhpUpdateMemoryStringsStatus(
    _In_ PPH_MEMSTRINGS_CONTEXT Context
    )
{
    PPH_STRING message;
    PH_FORMAT format[3];
    ULONG count = 0;

    if (Context->SearchThreadHandle)
        PhInitFormatS(&format[count++], PhLocalizeString(L"Searching... "));

    PhInitFormatU(&format[count++], Context->NodeList->Count);
    PhInitFormatS(&format[count++], PhLocalizeString(L" strings"));

    message = PhFormat(format, count, 80);
    SetWindowText(Context->MessageHandle, message->Buffer);
    PhDereferenceObject(message);

    if (!Context->SearchThreadHandle)
    {
        EnableWindow(Context->FilterHandle, TRUE);
        TreeNew_SetLocalizedEmptyText(Context->TreeNewHandle, &EmptyStringsText, 0);
    }
}

VOID PhpSearchMemoryStrings(
    _In_ PPH_MEMSTRINGS_CONTEXT Context
    )
{
    NTSTATUS status;

    TreeNew_SetRedraw(Context->TreeNewHandle, FALSE);

    if (Context->StringArenaList)
        PhpClearMemoryStringsTree(Context);

    Context->SearchResults = PhCreateList(1024);
    Context->StringArenaList = PhCreateList(16);

    TreeNew_SetLocalizedEmptyText(Context->TreeNewHandle, &LoadingStringsText, 0);
    TreeNew_NodesStructured(Context->TreeNewHandle);
    TreeNew_SetRedraw(Context->TreeNewHandle, TRUE);

    if (Context->UseClone)
    {
        if (!NT_SUCCESS(status = PhCreateProcessClone(
            &Context->CloneHandle,
            Context->ProcessItem->ProcessId
            )))
        {
            PhpStopMemoryStringsSearch(Context);
            PhpUpdateMemoryStringsStatus(Context);
            PhShowStatus(Context->WindowHandle, PhLocalizeString(L"Unable to clone the process"), status, 0);
            return;
        }
    }

    status = PhCreateThreadEx(&Context->SearchThreadHandle, PhpMemorySearchStringsThread, Context);
    if (NT_SUCCESS(status))
    {
        EnableWindow(Context->FilterHandle, FALSE);
        PhSetTimer(Context->WindowHandle, PH_WINDOW_TIMER_DEFAULT, PhpMemoryStringsUpdateInterval(0), NULL);
    }
    else
    {
        PhpStopMemoryStringsSearch(Context);
        PhShowStatus(Context->WindowHandle, PhLocalizeString(L"Unable to create the search thread"), status, 0);
    }

    PhpUpdateMemoryStringsStatus(Context);
}

#define SORT_FUNCTION(Column) PvpStringsTreeNewCompare##Column
#define BEGIN_SORT_FUNCTION(Column) static int __cdecl PvpStringsTreeNewCompare##Column( \
    _In_ void *_context, \
    _In_ const void *_elem1, \
    _In_ const void *_elem2 \
    ) \
{ \
    PPH_MEMSTRINGS_NODE node1 = *(PPH_MEMSTRINGS_NODE *)_elem1; \
    PPH_MEMSTRINGS_NODE node2 = *(PPH_MEMSTRINGS_NODE *)_elem2; \
    int sortResult = 0;

#define END_SORT_FUNCTION \
    if (sortResult == 0) \
        sortResult = uintcmp(node1->Index, node2->Index); \
    \
    return PhModifySort(sortResult, ((PPH_MEMSTRINGS_CONTEXT)_context)->TreeNewSortOrder); \
}

_Function_class_(PH_CM_POST_SORT_FUNCTION)
LONG PhpMemoryStringsTreeNewPostSortFunction(
    _In_ LONG Result,
    _In_ PVOID Node1,
    _In_ PVOID Node2,
    _In_ PH_SORT_ORDER SortOrder
    )
{
    if (Result == 0)
        Result = uintptrcmp((ULONG_PTR)((PPH_MEMSTRINGS_NODE)Node1)->Index, (ULONG_PTR)((PPH_MEMSTRINGS_NODE)Node2)->Index);

    return PhModifySort(Result, SortOrder);
}

BEGIN_SORT_FUNCTION(Index)
{
    NOTHING;
}
END_SORT_FUNCTION

BEGIN_SORT_FUNCTION(BaseAddress)
{
    sortResult = uintptrcmp((ULONG_PTR)node1->BaseAddress, (ULONG_PTR)node2->BaseAddress);
}
END_SORT_FUNCTION

BEGIN_SORT_FUNCTION(Address)
{
    sortResult = uintptrcmp((ULONG_PTR)node1->Address, (ULONG_PTR)node2->Address);
}
END_SORT_FUNCTION

BEGIN_SORT_FUNCTION(Type)
{
    sortResult = uintcmp(node1->Unicode, node2->Unicode);
}
END_SORT_FUNCTION

BEGIN_SORT_FUNCTION(Length)
{
    sortResult = uintptrcmp(node1->StringRef.Length, node2->StringRef.Length);
}
END_SORT_FUNCTION

BEGIN_SORT_FUNCTION(String)
{
    sortResult = PhCompareStringRef(&node1->StringRef, &node2->StringRef, FALSE);
}
END_SORT_FUNCTION

BEGIN_SORT_FUNCTION(Protection)
{
    sortResult = uintcmp(node1->Protection, node2->Protection);
}
END_SORT_FUNCTION

BEGIN_SORT_FUNCTION(MemoryType)
{
    sortResult = uintcmp(node1->MemoryType, node2->MemoryType);
}
END_SORT_FUNCTION

static VOID PhpSortMemoryStrings(
    _Inout_ PPH_MEMSTRINGS_CONTEXT Context
    )
{
    static CONST _CoreCrtSecureSearchSortCompareFunction sortFunctions[] =
    {
        SORT_FUNCTION(Index),
        SORT_FUNCTION(BaseAddress),
        SORT_FUNCTION(Address),
        SORT_FUNCTION(Type),
        SORT_FUNCTION(Length),
        SORT_FUNCTION(String),
        SORT_FUNCTION(Protection),
        SORT_FUNCTION(MemoryType),
    };

    static_assert(RTL_NUMBER_OF(sortFunctions) == PH_MEMSTRINGS_TREE_COLUMN_ITEM_MAXIMUM, "SortFunctions must equal maximum.");

    if (Context->NeedsSort && Context->TreeNewSortColumn < RTL_NUMBER_OF(sortFunctions))
    {
        qsort_s(Context->NodeList->Items, Context->NodeList->Count, sizeof(PVOID), sortFunctions[Context->TreeNewSortColumn], Context);
        Context->NeedsSort = FALSE;
    }
}

BOOLEAN NTAPI PhpMemoryStringsTreeNewCallback(
    _In_ HWND WindowHandle,
    _In_ PH_TREENEW_MESSAGE Message,
    _In_ PVOID Parameter1,
    _In_ PVOID Parameter2,
    _In_ PVOID Context
    )
{
    PPH_MEMSTRINGS_CONTEXT context = Context;
    PPH_MEMSTRINGS_NODE node;

    switch (Message)
    {
    case TreeNewGetChildren:
        {
            PPH_TREENEW_GET_CHILDREN getChildren = Parameter1;
            node = (PPH_MEMSTRINGS_NODE)getChildren->Node;

            if (!getChildren->Node)
            {
                PhpSortMemoryStrings(context);
                getChildren->Children = (PPH_TREENEW_NODE *)context->NodeList->Items;
                getChildren->NumberOfChildren = context->NodeList->Count;
            }
        }
        return TRUE;
    case TreeNewIsLeaf:
        {
            PPH_TREENEW_IS_LEAF isLeaf = (PPH_TREENEW_IS_LEAF)Parameter1;
            node = (PPH_MEMSTRINGS_NODE)isLeaf->Node;

            isLeaf->IsLeaf = TRUE;
        }
        return TRUE;
    case TreeNewGetCellText:
        {
            PPH_TREENEW_GET_CELL_TEXT getCellText = (PPH_TREENEW_GET_CELL_TEXT)Parameter1;
            node = (PPH_MEMSTRINGS_NODE)getCellText->Node;

            switch (getCellText->Id)
            {
            case PH_MEMSTRINGS_TREE_COLUMN_ITEM_INDEX:
                if (!node->IndexText)
                {
                    PH_FORMAT format[1];
                    PhInitFormatU(&format[0], node->Index);
                    node->IndexText = PhFormat(format, 1, 16);
                }
                getCellText->Text = node->IndexText->sr;
                break;
            case PH_MEMSTRINGS_TREE_COLUMN_ITEM_BASE_ADDRESS:
                if (!node->BaseAddressText)
                {
                    WCHAR buf[PH_PTR_STR_LEN_1];
                    if (context->Settings.ZeroPadAddresses)
                        PhPrintPointerPadZeros(buf, node->BaseAddress);
                    else
                        PhPrintPointer(buf, node->BaseAddress);
                    node->BaseAddressText = PhCreateString(buf);
                }
                getCellText->Text = node->BaseAddressText->sr;
                break;
            case PH_MEMSTRINGS_TREE_COLUMN_ITEM_ADDRESS:
                if (!node->AddressText)
                {
                    WCHAR buf[PH_PTR_STR_LEN_1];
                    if (context->Settings.ZeroPadAddresses)
                        PhPrintPointerPadZeros(buf, node->Address);
                    else
                        PhPrintPointer(buf, node->Address);
                    node->AddressText = PhCreateString(buf);
                }
                getCellText->Text = node->AddressText->sr;
                break;
            case PH_MEMSTRINGS_TREE_COLUMN_ITEM_PROTECTION:
                if (!node->ProtectionText)
                {
                    WCHAR buf[17];
                    PhGetMemoryProtectionString(node->Protection, buf);
                    node->ProtectionText = PhCreateString(buf);
                }
                getCellText->Text = node->ProtectionText->sr;
                break;
            case PH_MEMSTRINGS_TREE_COLUMN_ITEM_MEMORY_TYPE:
                getCellText->Text = PhLocalizeStringRefContext(L"typed-value", PhGetMemoryTypeString(node->MemoryType));
                break;
            case PH_MEMSTRINGS_TREE_COLUMN_ITEM_TYPE:
                PhInitializeStringRef(&getCellText->Text, node->Unicode ? L"Unicode" : L"ANSI");
                break;
            case PH_MEMSTRINGS_TREE_COLUMN_ITEM_LENGTH:
                if (!node->LengthText)
                {
                    PH_FORMAT format[1];
                    PhInitFormatU(&format[0], (ULONG)(node->StringRef.Length / sizeof(WCHAR)));
                    node->LengthText = PhFormat(format, 1, 16);
                }
                getCellText->Text = node->LengthText->sr;
                break;
            case PH_MEMSTRINGS_TREE_COLUMN_ITEM_STRING:
                getCellText->Text = node->StringRef;
                break;
            default:
                return FALSE;
            }

            getCellText->Flags = 0;
        }
        return TRUE;
    case TreeNewGetNodeColor:
        {
            PPH_TREENEW_GET_NODE_COLOR getNodeColor = (PPH_TREENEW_GET_NODE_COLOR)Parameter1;
            node = (PPH_MEMSTRINGS_NODE)getNodeColor->Node;

            getNodeColor->Flags = TN_AUTO_FORECOLOR;
        }
        return TRUE;
    case TreeNewSortChanged:
        {
            PPH_TREENEW_SORT_CHANGED_EVENT sorting = Parameter1;

            context->TreeNewSortColumn = sorting->SortColumn;
            context->TreeNewSortOrder = sorting->SortOrder;
            context->NeedsSort = TRUE;

            TreeNew_NodesStructured(WindowHandle);
        }
        return TRUE;
    case TreeNewKeyDown:
        {
            PPH_TREENEW_KEY_EVENT keyEvent = Parameter1;

            switch (keyEvent->VirtualKey)
            {
            case 'C':
                {
                    if (PhGetKeyState(VK_CONTROL))
                    {
                        PPH_STRING text;

                        text = PhGetTreeNewText(WindowHandle, 0);
                        PhSetClipboardString(WindowHandle, &text->sr);
                        PhDereferenceObject(text);
                    }
                }
                break;
            case 'A':
                if (PhGetKeyState(VK_CONTROL))
                    TreeNew_SelectRange(context->TreeNewHandle, 0, -1);
                break;
            }
        }
        return TRUE;
    case TreeNewNodeExpanding:
        return TRUE;
    case TreeNewLeftDoubleClick:
        {
            PPH_TREENEW_MOUSE_EVENT mouseEvent = Parameter1;
            node = (PPH_MEMSTRINGS_NODE)mouseEvent->Node;

            PhpShowMemoryEditor(context, node);
        }
        return TRUE;
    case TreeNewContextMenu:
        {
            PPH_TREENEW_CONTEXT_MENU contextMenu = Parameter1;

            SendMessage(context->WindowHandle, WM_PH_MEMSEARCH_SHOWMENU, 0, (LPARAM)contextMenu);
        }
        return TRUE;
    case TreeNewHeaderRightClick:
        {
            PH_TN_COLUMN_MENU_DATA data;

            data.TreeNewHandle = WindowHandle;
            data.MouseEvent = Parameter1;
            data.DefaultSortColumn = 0;
            data.DefaultSortOrder = AscendingSortOrder;
            PhInitializeTreeNewColumnMenuEx(&data, PH_TN_COLUMN_MENU_SHOW_RESET_SORT);

            data.Selection = PhShowEMenu(data.Menu, WindowHandle, PH_EMENU_SHOW_LEFTRIGHT,
                PH_ALIGN_LEFT | PH_ALIGN_TOP, data.MouseEvent->ScreenLocation.x, data.MouseEvent->ScreenLocation.y);
            PhHandleTreeNewColumnMenu(&data);
            PhDeleteTreeNewColumnMenu(&data);
        }
        return TRUE;
    }

    return FALSE;
}

VOID PhpInitializeMemoryStringsTree(
    _In_ PPH_MEMSTRINGS_CONTEXT Context,
    _In_ HWND WindowHandle,
    _In_ HWND TreeNewHandle
    )
{
    BOOLEAN enableMonospaceFont = !!PhGetIntegerSetting(SETTING_ENABLE_MONOSPACE_FONT);

    Context->WindowHandle = WindowHandle;
    Context->TreeNewHandle = TreeNewHandle;

    if (!Context->NodeList)
        Context->NodeList = PhCreateList(100);

    PhInitializeTreeNewFilterSupport(&Context->FilterSupport, TreeNewHandle, Context->NodeList);
    PhAddTreeNewFilter(&Context->FilterSupport, PhpMemoryStringsTreeFilterCallback, Context);

    PhSetControlTheme(TreeNewHandle, L"explorer");

    TreeNew_SetCallback(TreeNewHandle, PhpMemoryStringsTreeNewCallback, Context);
    TreeNew_SetRedraw(TreeNewHandle, FALSE);

    PhAddTreeNewColumnEx2(TreeNewHandle, PH_MEMSTRINGS_TREE_COLUMN_ITEM_INDEX, TRUE, L"#", 40, PH_ALIGN_LEFT, PH_MEMSTRINGS_TREE_COLUMN_ITEM_INDEX, 0, 0);
    PhAddTreeNewColumnEx2(TreeNewHandle, PH_MEMSTRINGS_TREE_COLUMN_ITEM_BASE_ADDRESS, TRUE, PhLocalizeString(L"Base address"), 80, PH_ALIGN_LEFT | (enableMonospaceFont ? PH_ALIGN_MONOSPACE_FONT : 0), PH_MEMSTRINGS_TREE_COLUMN_ITEM_BASE_ADDRESS, 0, 0);
    PhAddTreeNewColumnEx2(TreeNewHandle, PH_MEMSTRINGS_TREE_COLUMN_ITEM_ADDRESS, TRUE, PhLocalizeString(L"Address"), 80, PH_ALIGN_LEFT | (enableMonospaceFont ? PH_ALIGN_MONOSPACE_FONT : 0), PH_MEMSTRINGS_TREE_COLUMN_ITEM_ADDRESS, 0, 0);
    PhAddTreeNewColumnEx2(TreeNewHandle, PH_MEMSTRINGS_TREE_COLUMN_ITEM_TYPE, TRUE, PhLocalizeString(L"Type"), 80, PH_ALIGN_LEFT, PH_MEMSTRINGS_TREE_COLUMN_ITEM_TYPE, 0, 0);
    PhAddTreeNewColumnEx2(TreeNewHandle, PH_MEMSTRINGS_TREE_COLUMN_ITEM_LENGTH, TRUE, PhLocalizeString(L"Length"), 80, PH_ALIGN_LEFT, PH_MEMSTRINGS_TREE_COLUMN_ITEM_LENGTH, 0, 0);
    PhAddTreeNewColumnEx2(TreeNewHandle, PH_MEMSTRINGS_TREE_COLUMN_ITEM_STRING, TRUE, PhLocalizeString(L"String"), 600, PH_ALIGN_LEFT, PH_MEMSTRINGS_TREE_COLUMN_ITEM_STRING, 0, 0);
    PhAddTreeNewColumnEx2(TreeNewHandle, PH_MEMSTRINGS_TREE_COLUMN_ITEM_PROTECTION, FALSE, PhLocalizeString(L"Protection"), 80, PH_ALIGN_LEFT, PH_MEMSTRINGS_TREE_COLUMN_ITEM_PROTECTION, 0, 0);
    PhAddTreeNewColumnEx2(TreeNewHandle, PH_MEMSTRINGS_TREE_COLUMN_ITEM_MEMORY_TYPE, FALSE, PhLocalizeString(L"Memory type"), 80, PH_ALIGN_LEFT, PH_MEMSTRINGS_TREE_COLUMN_ITEM_MEMORY_TYPE, 0, 0);

    TreeNew_SetRedraw(TreeNewHandle, TRUE);
    TreeNew_SetSort(TreeNewHandle, PH_MEMSTRINGS_TREE_COLUMN_ITEM_INDEX, AscendingSortOrder);

    PhCmInitializeManager(&Context->Cm, TreeNewHandle, PH_MEMSTRINGS_TREE_COLUMN_ITEM_MAXIMUM, PhpMemoryStringsTreeNewPostSortFunction);

    PhpLoadSettingsMemoryStrings(Context);
}

INT_PTR CALLBACK PhpMemoryStringsMinimumLengthDlgProc(
    _In_ HWND hwndDlg,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
)
{
    PULONG length;

    if (uMsg == WM_INITDIALOG)
    {
        length = (PULONG)lParam;

        PhSetWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT, length);
    }
    else
    {
        length = PhGetWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT);
    }

    if (!length)
        return FALSE;

    switch (uMsg)
    {
    case WM_INITDIALOG:
        {
            WCHAR lengthString[PH_INT32_STR_LEN_1];

            PhCenterWindow(hwndDlg, GetParent(hwndDlg));

            PhPrintUInt32(lengthString, *length);

            PhSetDialogItemText(hwndDlg, IDC_MINIMUMLENGTH, lengthString);

            PhInitializeWindowTheme(hwndDlg, PhEnableThemeSupport);
        }
        break;
    case WM_DESTROY:
        {
            PhRemoveWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT);
        }
        break;
    case WM_COMMAND:
        {
            switch (GET_WM_COMMAND_ID(wParam, lParam))
            {
            case IDCANCEL:
                EndDialog(hwndDlg, IDCANCEL);
                break;
            case IDOK:
                {
                    ULONG64 minimumLength;

                    PhStringToInteger64(&PhaGetDlgItemText(hwndDlg, IDC_MINIMUMLENGTH)->sr, 0, &minimumLength);

                    if (!minimumLength || minimumLength > MAXULONG32)
                    {
                        PhShowError2(hwndDlg, PhLocalizeString(L"Unable to update the length."), L"%s", PhLocalizeString(L"The minimum length is invalid."));
                        break;
                    }

                    *length = (ULONG)minimumLength;
                    EndDialog(hwndDlg, IDOK);
                }
                break;
            }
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

INT_PTR CALLBACK PhpMemoryStringsThreadCountDlgProc(
    _In_ HWND hwndDlg,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
    PULONG threadCount;

    if (uMsg == WM_INITDIALOG)
    {
        threadCount = (PULONG)lParam;
        PhSetWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT, threadCount);
    }
    else
    {
        threadCount = PhGetWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT);
    }

    if (!threadCount)
        return FALSE;

    switch (uMsg)
    {
    case WM_INITDIALOG:
        {
            WCHAR countString[PH_INT32_STR_LEN_1];
            PhCenterWindow(hwndDlg, GetParent(hwndDlg));
            SetWindowText(hwndDlg, PhLocalizeString(L"Value (0 = auto / unlimited)"));
            PhPrintUInt32(countString, *threadCount);
            PhSetDialogItemText(hwndDlg, IDC_MINIMUMLENGTH, countString);
            PhInitializeWindowTheme(hwndDlg, PhEnableThemeSupport);
        }
        break;
    case WM_DESTROY:
        PhRemoveWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT);
        break;
    case WM_COMMAND:
        switch (GET_WM_COMMAND_ID(wParam, lParam))
        {
        case IDCANCEL:
            EndDialog(hwndDlg, IDCANCEL);
            break;
        case IDOK:
            {
                ULONG64 count;
                PhStringToInteger64(&PhaGetDlgItemText(hwndDlg, IDC_MINIMUMLENGTH)->sr, 0, &count);
                if (count > 64)
                {
                    PhShowError2(hwndDlg, PhLocalizeString(L"Invalid value."), L"%s", PhLocalizeString(L"Enter a value between 0 and 64."));
                    break;
                }
                *threadCount = (ULONG)count;
                EndDialog(hwndDlg, IDOK);
            }
            break;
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

ULONG PhpMemoryStringsValueDialog(
    _In_ HWND WindowHandle,
    _In_ ULONG Current
    )
{
    ULONG value = Current;
    PhDialogBox(
        PhInstanceHandle,
        MAKEINTRESOURCE(IDD_MEMSTRINGSMINLEN),
        WindowHandle,
        PhpMemoryStringsThreadCountDlgProc,
        &value
        );
    return value;
}

ULONG PhpMemoryStringsMinimumLengthDialog(
    _In_ HWND WindowHandle,
    _In_ ULONG CurrentMinimumLength
)
{
    ULONG length;

    length = CurrentMinimumLength;

    PhDialogBox(
        PhInstanceHandle,
        MAKEINTRESOURCE(IDD_MEMSTRINGSMINLEN),
        WindowHandle,
        PhpMemoryStringsMinimumLengthDlgProc,
        &length
        );

    return length;
}

VOID PhpMemoryStringsSetWindowTitle(
    _In_ PPH_MEMSTRINGS_CONTEXT Context
    )
{
    PPH_STRING title;
    CLIENT_ID clientId;

    if (Context->ProcessItem->IconEntry && Context->ProcessItem->IconEntry->SmallIconIndex)
    {
        Context->WindowIcon = PhGetImageListIcon(Context->ProcessItem->IconEntry->SmallIconIndex, FALSE);
        if (Context->WindowIcon)
            PhSetWindowIcon(Context->WindowHandle, Context->WindowIcon, NULL, FALSE);
    }

    clientId.UniqueProcess = Context->ProcessItem->ProcessId;
    clientId.UniqueThread = NULL;
    title = PhaConcatStrings2(PhGetStringOrEmpty(PH_AUTO(PhGetClientIdNameForDisplay(&clientId))), PhLocalizeString(L" Strings"));
    SetWindowTextW(Context->WindowHandle, title->Buffer);
}

VOID PhpShowMemoryEditor(
    PPH_MEMSTRINGS_CONTEXT context,
    PPH_MEMSTRINGS_NODE node
    )
{
    NTSTATUS status;
    MEMORY_BASIC_INFORMATION basicInfo;
    PPH_SHOW_MEMORY_EDITOR showMemoryEditor;
    PVOID address;
    SIZE_T length;

    address = node->Address;
    if (node->Unicode)
        length = node->StringRef.Length;
    else
        length = node->StringRef.Length / 2;

    if (NT_SUCCESS(status = NtQueryVirtualMemory(
        context->ProcessHandle,
        address,
        MemoryBasicInformation,
        &basicInfo,
        sizeof(basicInfo),
        NULL
        )))
    {
        showMemoryEditor = PhAllocateZero(sizeof(PH_SHOW_MEMORY_EDITOR));
        showMemoryEditor->ProcessId = context->ProcessItem->ProcessId;
        showMemoryEditor->BaseAddress = basicInfo.BaseAddress;
        showMemoryEditor->RegionSize = basicInfo.RegionSize;
        showMemoryEditor->SelectOffset = (ULONG)((ULONG_PTR)address - (ULONG_PTR)basicInfo.BaseAddress);
        showMemoryEditor->SelectLength = (ULONG)length;

        SystemInformer_ShowMemoryEditor(showMemoryEditor);
    }
    else
    {
        PhShowStatus(context->WindowHandle, PhLocalizeString(L"Unable to edit memory"), status, 0);
    }
}

INT_PTR CALLBACK PhpMemoryStringsDlgProc(
    _In_ HWND hwndDlg,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
    PPH_MEMSTRINGS_CONTEXT context;

    if (uMsg == WM_INITDIALOG)
    {
        context = (PPH_MEMSTRINGS_CONTEXT)lParam;

        PhSetWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT, context);
    }
    else
    {
        context = PhGetWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT);
    }

    if (!context)
        return FALSE;

    switch (uMsg)
    {
    case WM_INITDIALOG:
        {
            context->WindowHandle = hwndDlg;
            context->MessageHandle = GetDlgItem(hwndDlg, IDC_MESSAGE);
            context->SearchHandle = GetDlgItem(hwndDlg, IDC_SEARCH);
            context->FilterHandle = GetDlgItem(hwndDlg, IDC_FILTER);

            PhpMemoryStringsSetWindowTitle(context);

            PhCreateSearchControl2(
                hwndDlg,
                context->SearchHandle,
                PhLocalizeString(L"Search Strings (Ctrl+K)"),
                SETTING_SEARCH_MEMORY_STRINGS_REGEX,
                SETTING_SEARCH_MEMORY_STRINGS_CASE_SENSITIVE,
                PvpStringsSearchControlCallback,
                context
                );

            PhpInitializeMemoryStringsTree(context, hwndDlg, GetDlgItem(hwndDlg, IDC_TREELIST));

            PhInitializeLayoutManager(&context->LayoutManager, hwndDlg);
            PhAddLayoutItem(&context->LayoutManager, context->SearchHandle, NULL, PH_ANCHOR_LEFT | PH_ANCHOR_TOP | PH_ANCHOR_RIGHT);
            PhAddLayoutItem(&context->LayoutManager, context->TreeNewHandle, NULL, PH_ANCHOR_ALL);
            PhAddLayoutItem(&context->LayoutManager, context->MessageHandle, NULL, PH_ANCHOR_LEFT | PH_ANCHOR_BOTTOM | PH_ANCHOR_RIGHT);

            context->MinimumSize.left = 0;
            context->MinimumSize.top = 0;
            context->MinimumSize.right = 300;
            context->MinimumSize.bottom = 100;
            MapDialogRect(hwndDlg, &context->MinimumSize);

            if (PhValidWindowPlacementFromSetting(SETTING_MEM_STRINGS_WINDOW_POSITION))
                PhLoadWindowPlacementFromSetting(SETTING_MEM_STRINGS_WINDOW_POSITION, SETTING_MEM_STRINGS_WINDOW_SIZE, hwndDlg);
            else
                PhCenterWindow(hwndDlg, PhMainWndHandle);

            if (context->StringArenaList)
            {
                PhApplyTreeNewFilters(&context->FilterSupport);
                PhpUpdateMemoryStringsStatus(context);
            }
            else
            {
                PhpSearchMemoryStrings(context);
            }

            PhInitializeWindowTheme(hwndDlg, PhEnableThemeSupport);
        }
        break;
    case WM_DESTROY:
        {
            PhpSaveSettingsMemoryStrings(context);
            PhpClearMemoryStringsTree(context);
            PhDeleteTreeNewFilterSupport(&context->FilterSupport);
            PhCmDeleteManager(&context->Cm);

            PhSaveWindowPlacementToSetting(SETTING_MEM_STRINGS_WINDOW_POSITION, SETTING_MEM_STRINGS_WINDOW_SIZE, hwndDlg);

            PhDeleteLayoutManager(&context->LayoutManager);

            PhRemoveWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT);

            context->WindowHandle = NULL;
            PostQuitMessage(0);
        }
        break;
    case WM_DPICHANGED:
        {
            PhLayoutManagerUpdate(&context->LayoutManager, LOWORD(wParam));
            PhLayoutManagerLayout(&context->LayoutManager);
        }
        break;
    case WM_SIZE:
        {
            PhLayoutManagerLayout(&context->LayoutManager);
        }
        break;
    case WM_SIZING:
        {
            PhResizingMinimumSize((PRECT)lParam, wParam, context->MinimumSize.right, context->MinimumSize.bottom);
        }
        break;
    case WM_NOTIFY:
        {
            LPNMHDR header = (LPNMHDR)lParam;

            switch (header->code)
            {
            case PSN_QUERYINITIALFOCUS:
                SetWindowLongPtr(hwndDlg, DWLP_MSGRESULT, (LONG_PTR)context->TreeNewHandle);
                return TRUE;
            }
        }
        break;
    case WM_PH_MEMSEARCH_FINISHED:
        if (context->SearchThreadHandle)
        {
            PhpAddPendingMemoryStringsNodes(context);
            PhpStopMemoryStringsSearch(context);
            PhpUpdateMemoryStringsStatus(context);
        }
        break;
    case WM_TIMER:
        if (wParam == PH_WINDOW_TIMER_DEFAULT && context->SearchThreadHandle)
        {
            ULONG count = context->NodeList->Count;

            PhpAddPendingMemoryStringsNodes(context);
            if (count != context->NodeList->Count)
                PhpUpdateMemoryStringsStatus(context);
        }
        else if (wParam == PH_MEMSTRINGS_FILTER_TIMER && PhKillTimer(hwndDlg, PH_MEMSTRINGS_FILTER_TIMER))
        {
            PhApplyTreeNewFilters(&context->FilterSupport);
        }
        break;
    case WM_PH_MEMSEARCH_SHOWMENU:
        {
            PPH_TREENEW_CONTEXT_MENU contextMenuEvent = (PPH_TREENEW_CONTEXT_MENU)lParam;
            PPH_EMENU menu;
            PPH_EMENU_ITEM selectedItem;
            PPH_MEMSTRINGS_NODE* stringsNodes = NULL;
            ULONG numberOfNodes = 0;

            if (!PhpGetSelectedMemoryStringsNodes(context, &stringsNodes, &numberOfNodes))
                break;

            if (numberOfNodes != 0)
            {
                PPH_EMENU_ITEM readWrite;

                menu = PhCreateEMenu();

                readWrite = PhCreateEMenuItem(0, IDC_SHOW, PhLocalizeString(L"Read/Write memory"), NULL, NULL);
                readWrite->Flags |= PH_EMENU_DEFAULT;
                PhInsertEMenuItem(menu, readWrite, ULONG_MAX);
                PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);
                PhInsertEMenuItem(menu, PhCreateEMenuItem(0, IDC_COPY, PhLocalizeString(L"Copy"), NULL, NULL), ULONG_MAX);
                PhInsertCopyCellEMenuItem(menu, IDC_COPY, context->TreeNewHandle, contextMenuEvent->Column);

                if (numberOfNodes != 1)
                    readWrite->Flags |= PH_EMENU_DISABLED;

                selectedItem = PhShowEMenu(
                    menu,
                    hwndDlg,
                    PH_EMENU_SHOW_SEND_COMMAND | PH_EMENU_SHOW_LEFTRIGHT,
                    PH_ALIGN_LEFT | PH_ALIGN_TOP,
                    contextMenuEvent->Location.x,
                    contextMenuEvent->Location.y
                    );

                if (selectedItem && selectedItem->Id != ULONG_MAX && !PhHandleCopyCellEMenuItem(selectedItem))
                {
                    switch (selectedItem->Id)
                    {
                    case IDC_SHOW:
                        {
                            assert(numberOfNodes == 1);

                            PhpShowMemoryEditor(context, stringsNodes[0]);
                        }
                        break;
                    case IDC_COPY:
                        {
                            PPH_STRING text;

                            text = PhGetTreeNewText(context->TreeNewHandle, 0);
                            PhSetClipboardString(context->TreeNewHandle, &text->sr);
                            PhDereferenceObject(text);
                        }
                        break;
                    }
                }

                PhDestroyEMenu(menu);
                PhFree(stringsNodes);
            }
        }
        break;
    case WM_COMMAND:
        {
            switch (GET_WM_COMMAND_ID(wParam, lParam))
            {
            case IDCANCEL:
                DestroyWindow(hwndDlg);
                break;
            case IDC_SETTINGS:
                {
                    RECT rect;
                    PPH_EMENU menu;
                    PPH_EMENU_ITEM selectedItem;
                    PPH_EMENU_ITEM ansi;
                    PPH_EMENU_ITEM unicode;
                    PPH_EMENU_ITEM extendedUnicode;
                    PPH_EMENU_ITEM private;
                    PPH_EMENU_ITEM image;
                    PPH_EMENU_ITEM mapped;
                    PPH_EMENU_ITEM minimumLength;
                    PPH_EMENU_ITEM threadCount;
                    PPH_EMENU_ITEM zeroPad;
                    PPH_EMENU_ITEM refresh;
                    WCHAR threadCountLabel[64];

                    if (!PhGetWindowRect(GetDlgItem(hwndDlg, IDC_SETTINGS), &rect))
                        break;

                    ansi = PhCreateEMenuItem(0, 1, L"ANSI", NULL, NULL);
                    unicode = PhCreateEMenuItem(0, 2, L"Unicode", NULL, NULL);
                    extendedUnicode = PhCreateEMenuItem(0, 3, PhLocalizeString(L"Extended character set"), NULL, NULL);
                    private = PhCreateEMenuItem(0, 4, PhLocalizeString(L"Private"), NULL, NULL);
                    image = PhCreateEMenuItem(0, 5, PhLocalizeString(L"Image"), NULL, NULL);
                    mapped = PhCreateEMenuItem(0, 6, PhLocalizeString(L"Mapped"), NULL, NULL);
                    minimumLength = PhCreateEMenuItem(0, 7, PhLocalizeString(L"Minimum length..."), NULL, NULL);
                    zeroPad = PhCreateEMenuItem(0, 8, PhLocalizeString(L"Zero pad addresses"), NULL, NULL);
                    refresh = PhCreateEMenuItem(0, 9, PhLocalizeString(L"Refresh\bF5"), NULL, NULL);
                    if (context->ThreadCount == 0)
                        swprintf_s(threadCountLabel, RTL_NUMBER_OF(threadCountLabel), PhLocalizeString(L"Thread count... (auto)"));
                    else
                        swprintf_s(threadCountLabel, RTL_NUMBER_OF(threadCountLabel), PhLocalizeString(L"Thread count... (%lu)"), context->ThreadCount);
                    threadCount = PhCreateEMenuItem(0, 10, threadCountLabel, NULL, NULL);

                    menu = PhCreateCheckableEMenu();
                    PhInsertEMenuItem(menu, ansi, ULONG_MAX);
                    PhInsertEMenuItem(menu, unicode, ULONG_MAX);
                    PhInsertEMenuItem(menu, extendedUnicode, ULONG_MAX);
                    PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);
                    PhInsertEMenuItem(menu, private, ULONG_MAX);
                    PhInsertEMenuItem(menu, image, ULONG_MAX);
                    PhInsertEMenuItem(menu, mapped, ULONG_MAX);
                    PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);
                    PhInsertEMenuItem(menu, minimumLength, ULONG_MAX);
                    PhInsertEMenuItem(menu, threadCount, ULONG_MAX);
                    PhInsertEMenuItem(menu, zeroPad, ULONG_MAX);
                    PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);
                    PhInsertEMenuItem(menu, refresh, ULONG_MAX);

                    if (context->Settings.Ansi)
                        ansi->Flags |= PH_EMENU_CHECKED;
                    if (context->Settings.Unicode)
                        unicode->Flags |= PH_EMENU_CHECKED;
                    if (context->Settings.ExtendedCharSet)
                        extendedUnicode->Flags |= PH_EMENU_CHECKED;
                    if (context->Settings.Private)
                        private->Flags |= PH_EMENU_CHECKED;
                    if (context->Settings.Image)
                        image->Flags |= PH_EMENU_CHECKED;
                    if (context->Settings.Mapped)
                        mapped->Flags |= PH_EMENU_CHECKED;
                    if (context->Settings.ZeroPadAddresses)
                        zeroPad->Flags |= PH_EMENU_CHECKED;

                    selectedItem = PhShowEMenu(
                        menu,
                        hwndDlg,
                        PH_EMENU_SHOW_LEFTRIGHT,
                        PH_ALIGN_LEFT | PH_ALIGN_TOP,
                        rect.left,
                        rect.bottom
                        );

                    if (selectedItem && selectedItem->Id != ULONG_MAX)
                    {
                        if (selectedItem == ansi)
                        {
                            context->Settings.Ansi = !context->Settings.Ansi;
                            PhpSaveSettingsMemoryStrings(context);
                            PhApplyTreeNewFilters(&context->FilterSupport);
                        }
                        else if (selectedItem == unicode)
                        {
                            context->Settings.Unicode = !context->Settings.Unicode;
                            PhpSaveSettingsMemoryStrings(context);
                            PhApplyTreeNewFilters(&context->FilterSupport);
                        }
                        else if (selectedItem == extendedUnicode)
                        {
                            context->Settings.ExtendedCharSet = !context->Settings.ExtendedCharSet;
                            PhpSaveSettingsMemoryStrings(context);
                            PhpSearchMemoryStrings(context);
                        }
                        else if (selectedItem == private)
                        {
                            context->Settings.Private = !context->Settings.Private;
                            PhpSaveSettingsMemoryStrings(context);
                            PhpSearchMemoryStrings(context);
                        }
                        else if (selectedItem == image)
                        {
                            context->Settings.Image = !context->Settings.Image;
                            PhpSaveSettingsMemoryStrings(context);
                            PhpSearchMemoryStrings(context);
                        }
                        else if (selectedItem == mapped)
                        {
                            context->Settings.Mapped = !context->Settings.Mapped;
                            PhpSaveSettingsMemoryStrings(context);
                            PhpSearchMemoryStrings(context);
                        }
                        else if (selectedItem == minimumLength)
                        {
                            ULONG length = PhpMemoryStringsMinimumLengthDialog(hwndDlg, context->Settings.MinimumLength);
                            if (length != context->Settings.MinimumLength)
                            {
                                context->Settings.MinimumLength = length;
                                PhpSaveSettingsMemoryStrings(context);
                                PhpSearchMemoryStrings(context);
                            }
                        }
                        else if (selectedItem == threadCount)
                        {
                            context->ThreadCount = PhpMemoryStringsValueDialog(hwndDlg, context->ThreadCount);
                        }
                        else if (selectedItem == zeroPad)
                        {
                            context->Settings.ZeroPadAddresses = !context->Settings.ZeroPadAddresses;
                            PhpSaveSettingsMemoryStrings(context);
                            PhpInvalidateMemoryStringsAddresses(context);
                        }
                        else if (selectedItem == refresh)
                        {
                            PhpSearchMemoryStrings(context);
                        }
                    }

                    PhDestroyEMenu(menu);
                }
                break;
            case IDC_FILTER:
                PhpShowMemoryStringTreeDialog(hwndDlg, context->ProcessItem, context, context->UseClone);
                break;
            }
        }
        break;
    case WM_KEYDOWN:
        {
            switch (wParam)
            {
            case VK_F5:
                PhpSearchMemoryStrings(context);
                return TRUE;
            }
        }
        break;
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORLISTBOX:
        {
            SetBkMode((HDC)wParam, TRANSPARENT);
            SetTextColor((HDC)wParam, RGB(0, 0, 0));
            SetDCBrushColor((HDC)wParam, RGB(255, 255, 255));
            return (INT_PTR)GetStockBrush(DC_BRUSH);
        }
        break;
    }

    return FALSE;
}

static VOID PhpDeleteMemoryStringsContext(
    _In_ PPH_MEMSTRINGS_CONTEXT Context
    )
{
    // A filtered snapshot may already exist if the thread or dialog failed to start.
    PhpFreeMemoryStringsStorage(Context);
    PhClearReference(&Context->NodeList);
    if (Context->WindowIcon)
        DestroyIcon(Context->WindowIcon);
    PhDereferenceObject(Context->ProcessItem);
    NtClose(Context->ProcessHandle);
    PhFree(Context);
}

_Function_class_(USER_THREAD_START_ROUTINE)
NTSTATUS NTAPI PhpShowMemoryStringDialogThreadStart(
    _In_ PVOID Parameter
    )
{
    PPH_MEMSTRINGS_CONTEXT context = Parameter;
    HWND windowHandle;
    BOOL result;
    MSG message;
    PH_AUTO_POOL autoPool;

    PhInitializeAutoPool(&autoPool);

    windowHandle = PhCreateDialog(
        PhInstanceHandle,
        MAKEINTRESOURCE(IDD_MEMSTRINGS),
        NULL,
        PhpMemoryStringsDlgProc,
        context
        );

    if (!windowHandle)
        goto CleanupExit;

    ShowWindow(windowHandle, SW_SHOW);
    PhUpdateWindow(windowHandle);
    SetForegroundWindow(windowHandle);

    while (result = GetMessage(&message, NULL, 0, 0))
    {
        if (result == INT_ERROR)
            break;

        if (!IsDialogMessage(windowHandle, &message))
        {
            TranslateMessage(&message);
            DispatchMessage(&message);
        }

        PhDrainAutoPool(&autoPool);
    }

    if (context->WindowHandle)
        DestroyWindow(windowHandle);

CleanupExit:
    PhpDeleteMemoryStringsContext(context);
    PhDeleteAutoPool(&autoPool);

    return windowHandle ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
}

BOOLEAN PhpShowMemoryStringTreeDialog(
    _In_ HWND ParentWindowHandle,
    _In_ PPH_PROCESS_ITEM ProcessItem,
    _In_opt_ PPH_MEMSTRINGS_CONTEXT SourceContext,
    _In_ BOOLEAN UseClone
    )
{
    NTSTATUS status;
    HANDLE processHandle;
    PPH_MEMSTRINGS_CONTEXT context;

    if (!NT_SUCCESS(status = PhOpenProcess(
        &processHandle,
        PROCESS_QUERY_INFORMATION | PROCESS_VM_READ,
        ProcessItem->ProcessId
        )))
    {
        PhShowStatus(ParentWindowHandle, PhLocalizeString(L"Unable to open the process"), status, 0);
        return FALSE;
    }

    context = PhAllocateZero(sizeof(PH_MEMSTRINGS_CONTEXT));
    context->ProcessItem = PhReferenceObject(ProcessItem);
    context->ProcessHandle = processHandle;
    context->UseClone = UseClone;

    if (SourceContext)
        PhpCopyFilteredMemoryStringsNodes(SourceContext, context);

    if (!NT_SUCCESS(status = PhCreateThread2(PhpShowMemoryStringDialogThreadStart, context)))
    {
        PhpDeleteMemoryStringsContext(context);

        PhShowStatus(ParentWindowHandle, PhLocalizeString(L"Unable to create the window."), status, 0);
        return FALSE;
    }

    return TRUE;
}

VOID PhShowMemoryStringTreeDialog(
    _In_ HWND ParentWindowHandle,
    _In_ PPH_PROCESS_ITEM ProcessItem
    )
{
    PhpShowMemoryStringTreeDialog(
        ParentWindowHandle,
        ProcessItem,
        NULL,
        ProcessItem->ProcessId == NtCurrentProcessId()
        );
}
