/* run.py inserts current production source at the markers on every run. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
#include <string.h>
#define PHLIBAPI
typedef double DOUBLE;
#include <circbuf.h>

#define PHBF_DIB 0
#define NT_SUCCESS(Status) ((LONG)(Status) >= 0)
typedef LONG NTSTATUS;
typedef const VOID *PCVOID;
typedef const VOID *PCSID;
typedef struct { SRWLOCK Native; } PH_QUEUED_LOCK;
#define PH_QUEUED_LOCK_INIT { SRWLOCK_INIT }
typedef struct { ULONG Kind; volatile LONG References; } OBJECT_HEADER;
typedef struct { OBJECT_HEADER Header; ULONG Value; } PH_STRING, *PPH_STRING;
typedef struct { PCSID Sid; PPH_STRING FullName; } PH_SID_FULL_NAME_CACHE_ENTRY, *PPH_SID_FULL_NAME_CACHE_ENTRY;
typedef struct {
    OBJECT_HEADER Header;
    ULONG Count, Capacity;
    PH_SID_FULL_NAME_CACHE_ENTRY *Entries;
    BOOLEAN (*Equal)(PVOID, PVOID);
    ULONG (*Hash)(PVOID);
} PH_HASHTABLE, *PPH_HASHTABLE;
typedef struct { PPH_HASHTABLE Table; ULONG Index; } PH_HASHTABLE_ENUM_CONTEXT;
typedef struct { LONG Width, Height; ULONG Step, LineDataCount; } PH_GRAPH_DRAW_INFO, *PPH_GRAPH_DRAW_INFO;
typedef struct { BOOLEAN Valid; } PH_GRAPH_BUFFERS, *PPH_GRAPH_BUFFERS;
typedef struct { PH_GRAPH_BUFFERS GraphBuffers[3]; ULONG GraphSampleCount[3]; } TEST_NODE, *PPH_PROCESS_NODE;
static void PhGetDrawInfoGraphBuffers(PPH_GRAPH_BUFFERS buffers, PPH_GRAPH_DRAW_INFO info, ULONG history)
{
    // Simulate a buffer with spare capacity, even after a resize.
    (void)buffers;
    info->LineDataCount = min(history, (ULONG)info->Width);
}
typedef struct _PH_LIST *PPH_LIST;
typedef struct _PH_TREENEW_NODE *PPH_TREENEW_NODE;
typedef struct { FLOAT Offset; } PH_GRAPH_SCROLL_STATE;
static PH_GRAPH_SCROLL_STATE ProcessTreeGraphScroll = { 0.75f };
typedef struct { HDC Dc; } PH_TREENEW_CUSTOM_DRAW;
static __declspec(thread) ULONG SharedDepth, ExclusiveDepth;
static volatile LONG NamesAlive, TablesAlive, SidsAlive, ArraysAlive, SlowQueries, BulkQueries;
static HANDLE ReaderInside, ReaderRelease, FlushStarted, FlushDone, ResolveReady, ResolveRelease;
static volatile LONG PauseReader, ResolveBarrier, ResolveArrivals;
static volatile LONG FailLookup;

/* CAPTURED_GLOBALS */

static void PhAcquireQueuedLockShared(PH_QUEUED_LOCK *lock)
{ assert(!SharedDepth && !ExclusiveDepth); AcquireSRWLockShared(&lock->Native); SharedDepth++; }
static void PhReleaseQueuedLockShared(PH_QUEUED_LOCK *lock)
{ assert(SharedDepth == 1 && !ExclusiveDepth); SharedDepth--; ReleaseSRWLockShared(&lock->Native); }
static void PhAcquireQueuedLockExclusive(PH_QUEUED_LOCK *lock)
{ assert(!SharedDepth && !ExclusiveDepth); AcquireSRWLockExclusive(&lock->Native); ExclusiveDepth++; }
static void PhReleaseQueuedLockExclusive(PH_QUEUED_LOCK *lock)
{ assert(ExclusiveDepth == 1 && !SharedDepth); ExclusiveDepth--; ReleaseSRWLockExclusive(&lock->Native); }
static ULONG PhLengthSid(PCSID sid) { assert(sid); return sizeof(ULONG); }
static BOOLEAN PhEqualSid(PCSID a, PCSID b) { return *(const ULONG *)a == *(const ULONG *)b; }
static ULONG PhHashBytes(const UCHAR *data, ULONG length)
{ assert(length == sizeof(ULONG)); return *(const ULONG *)data; }
static PVOID PhAllocateCopy(PCVOID data, SIZE_T size)
{
    ULONG64 *allocation = malloc(sizeof(*allocation) + size);
    assert(allocation && size == sizeof(ULONG)); *allocation = 0x51d;
    memcpy(allocation + 1, data, size); InterlockedIncrement(&SidsAlive); return allocation + 1;
}
static void PhFree(PVOID data)
{
    ULONG64 *allocation;
    if (!data) return;
    allocation = (ULONG64 *)data - 1;
    assert(*allocation == 0x51d || *allocation == 0xa22);
    if (*allocation == 0x51d) InterlockedDecrement(&SidsAlive);
    else InterlockedDecrement(&ArraysAlive);
    free(allocation);
}
static PVOID PhReferenceObject(PVOID object)
{
    OBJECT_HEADER *header = object;
    assert(header && header->Kind == 1 && InterlockedIncrement(&header->References) > 1);
    return object;
}
static void PhDereferenceObject(PVOID object)
{
    OBJECT_HEADER *header = object;
    LONG remaining = InterlockedDecrement(&header->References);
    assert(remaining >= 0);
    if (!remaining)
    {
        if (header->Kind == 1) InterlockedDecrement(&NamesAlive);
        else { assert(header->Kind == 2); free(((PPH_HASHTABLE)object)->Entries); InterlockedDecrement(&TablesAlive); }
        header->Kind = 0; free(object);
    }
}
#define PhClearReference(Value) do { if (*(Value)) { PhDereferenceObject(*(Value)); *(Value) = NULL; } } while (0)
static PPH_HASHTABLE PhCreateHashtable(SIZE_T size, BOOLEAN (*equal)(PVOID, PVOID), ULONG (*hash)(PVOID), ULONG capacity)
{
    PPH_HASHTABLE table;
    assert(size == sizeof(PH_SID_FULL_NAME_CACHE_ENTRY) && ExclusiveDepth);
    table = calloc(1, sizeof(*table)); assert(table);
    table->Header = (OBJECT_HEADER){ 2, 1 }; table->Capacity = capacity;
    table->Entries = calloc(capacity, size); assert(table->Entries);
    table->Equal = equal; table->Hash = hash; InterlockedIncrement(&TablesAlive); return table;
}
static PPH_SID_FULL_NAME_CACHE_ENTRY PhFindEntryHashtable(PPH_HASHTABLE table, PPH_SID_FULL_NAME_CACHE_ENTRY lookup)
{
    assert((SharedDepth || ExclusiveDepth) && table->Header.Kind == 2);
    if (SharedDepth && InterlockedCompareExchange(&PauseReader, 0, 1) == 1)
    {
        SetEvent(ReaderInside); assert(WaitForSingleObject(ReaderRelease, 5000) == WAIT_OBJECT_0);
    }
    for (ULONG i = 0; i < table->Count; i++)
        if (table->Hash(&table->Entries[i]) == table->Hash(lookup) && table->Equal(&table->Entries[i], lookup))
            return &table->Entries[i];
    return NULL;
}
static void PhAddEntryHashtable(PPH_HASHTABLE table, PPH_SID_FULL_NAME_CACHE_ENTRY entry)
{
    assert(ExclusiveDepth && !PhFindEntryHashtable(table, entry));
    if (table->Count == table->Capacity)
    {
        table->Capacity *= 2; table->Entries = realloc(table->Entries, table->Capacity * sizeof(*entry));
        assert(table->Entries);
    }
    table->Entries[table->Count++] = *entry;
}
static void PhBeginEnumHashtable(PPH_HASHTABLE table, PH_HASHTABLE_ENUM_CONTEXT *context)
{ assert(table->Header.Kind == 2); *context = (PH_HASHTABLE_ENUM_CONTEXT){ table, 0 }; }
static PPH_SID_FULL_NAME_CACHE_ENTRY PhNextEnumHashtable(PH_HASHTABLE_ENUM_CONTEXT *context)
{ return context->Index < context->Table->Count ? &context->Table->Entries[context->Index++] : NULL; }
static PPH_STRING MakeName(PCSID sid)
{
    PPH_STRING name = malloc(sizeof(*name)); assert(name);
    name->Header = (OBJECT_HEADER){ 1, 1 }; name->Value = *(const ULONG *)sid;
    InterlockedIncrement(&NamesAlive); return name;
}
static PPH_STRING PhGetSidFullName(PSID sid, BOOLEAN domain, PVOID ignored)
{
    assert(!SharedDepth && !ExclusiveDepth && domain && !ignored);
    InterlockedIncrement(&SlowQueries);
    if (InterlockedCompareExchange(&ResolveBarrier, 0, 0))
    {
        if (InterlockedIncrement(&ResolveArrivals) == 2) SetEvent(ResolveReady);
        assert(WaitForSingleObject(ResolveRelease, 5000) == WAIT_OBJECT_0);
    }
    return InterlockedCompareExchange(&FailLookup, 0, 0) ? NULL : MakeName(sid);
}
static NTSTATUS PhLookupSids(ULONG count, PSID *sids, PPH_STRING **names)
{
    ULONG64 *allocation;
    LONG failure = InterlockedCompareExchange(&FailLookup, 0, 0);
    assert(!SharedDepth && !ExclusiveDepth); InterlockedIncrement(&BulkQueries);
    if (failure == 1) return (LONG)0xc0000022;
    allocation = calloc(1, sizeof(*allocation) + count * sizeof(PPH_STRING)); assert(allocation); *allocation = 0xa22;
    InterlockedIncrement(&ArraysAlive);
    *names = (PPH_STRING *)(allocation + 1);
    for (ULONG i = 0; i < count; i++) if (failure != 3 && *(ULONG *)sids[i] != 99) (*names)[i] = MakeName(sids[i]);
    return failure ? (LONG)0xc0000022 : 0;
}

typedef struct { ULONG Kind; PVOID Bits; LONG Width, Height; } MOCK_BITMAP;
typedef struct { MOCK_BITMAP *Selected; } MOCK_DC;
static MOCK_BITMAP StockBitmap = { 0, NULL, 0, 0 };
/* Resizing the ball holds the old and new pair of DCs until both DIBs are ready. */
static MOCK_DC DcPool[4];
static LONG DcAlive, BitmapAlive, DrawCalls, CreateCalls, GdiFailure;
static ULONG SkipFaults;
static LONG CachedGdiObjects;
static BOOLEAN FailGdiCall(LONG failure)
{
    if (GdiFailure != failure) return FALSE;
    if (SkipFaults) { SkipFaults--; return FALSE; }
    GdiFailure = 0;
    return TRUE;
}
static HDC MockCreateCompatibleDC(HDC reference)
{
    (void)reference; CreateCalls++;
    if (FailGdiCall(1)) return NULL;
    for (ULONG i = 0; i < ARRAYSIZE(DcPool); i++)
    {
        if (DcPool[i].Selected) continue;
        DcPool[i].Selected = &StockBitmap;
        DcAlive++; return (HDC)&DcPool[i];
    }
    abort();
}
static HBITMAP PhCreateDIBSection(HDC reference, ULONG flags, LONG width, LONG height, PVOID *bits)
{
    MOCK_BITMAP *bitmap; (void)reference; assert(!flags && width > 0 && height > 0);
    if (FailGdiCall(2)) return NULL;
    bitmap = malloc(sizeof(*bitmap)); assert(bitmap);
    *bitmap = (MOCK_BITMAP){ 1, calloc((SIZE_T)width * height, 4), width, height }; assert(bitmap->Bits);
    *bits = FailGdiCall(3) ? NULL : bitmap->Bits;
    BitmapAlive++; return (HBITMAP)bitmap;
}
static HBITMAP MockSelectBitmap(HDC context, HBITMAP handle)
{
    MOCK_DC *dc = (MOCK_DC *)context; MOCK_BITMAP *bitmap = (MOCK_BITMAP *)handle;
    MOCK_BITMAP *old; assert(dc && dc->Selected && bitmap);
    if (bitmap != &StockBitmap && FailGdiCall(4)) return NULL;
    if (bitmap != &StockBitmap && FailGdiCall(5)) return (HBITMAP)HGDI_ERROR;
    old = dc->Selected; dc->Selected = bitmap; return (HBITMAP)old;
}
static void MockDeleteBitmap(HBITMAP handle)
{
    MOCK_BITMAP *bitmap = (MOCK_BITMAP *)handle;
    assert(bitmap && bitmap != &StockBitmap);
    for (ULONG i = 0; i < ARRAYSIZE(DcPool); i++) assert(DcPool[i].Selected != bitmap);
    free(bitmap->Bits); bitmap->Bits = NULL; free(bitmap); BitmapAlive--;
}
static void MockDeleteDC(HDC context)
{
    MOCK_DC *dc = (MOCK_DC *)context;
    assert(dc && dc->Selected == &StockBitmap);
    dc->Selected = NULL; DcAlive--;
}
static HBITMAP MockCreateDIBSection(HDC dc, const BITMAPINFO *info, UINT usage, PVOID *bits, HANDLE section, DWORD offset)
{
    const BITMAPINFOHEADER *header = &info->bmiHeader;
    assert(dc && ((MOCK_DC *)dc)->Selected == &StockBitmap && usage == DIB_RGB_COLORS && !section && !offset);
    assert(header->biSize == sizeof(*header) && header->biPlanes == 1 && header->biBitCount == 32);
    assert(header->biCompression == BI_RGB && header->biHeight == -header->biWidth);
    return PhCreateDIBSection(dc, PHBF_DIB, header->biWidth, -header->biHeight, bits);
}
static HGDIOBJ MockSelectObject(HDC context, HGDIOBJ object)
{ return (HGDIOBJ)MockSelectBitmap(context, (HBITMAP)object); }
static HGDIOBJ MockOwnedGdiObject(void)
{
    MOCK_BITMAP *object = calloc(1, sizeof(*object)); assert(object);
    object->Kind = 2; CachedGdiObjects++; return (HGDIOBJ)object;
}
static void MockDeleteObject(HGDIOBJ object)
{
    MOCK_BITMAP *value = (MOCK_BITMAP *)object;
    assert(value && value != &StockBitmap);
    if (value->Kind == 1) MockDeleteBitmap((HBITMAP)object);
    else { assert(value->Kind == 2); free(value); CachedGdiObjects--; }
}
static void PhDrawGraphDirect(HDC context, PVOID bits, PH_GRAPH_DRAW_INFO *info)
{
    MOCK_DC *dc = (MOCK_DC *)context;
    assert(dc && dc->Selected != &StockBitmap && dc->Selected->Bits == bits);
    assert(dc->Selected->Width == info->Width && dc->Selected->Height == info->Height);
    memset(bits, 0, (SIZE_T)info->Width * info->Height * 4); DrawCalls++;
}
static BOOLEAN PhGetGraphScrollOffset(PH_GRAPH_SCROLL_STATE *state, ULONG step, PFLOAT offset)
{
    assert(state == &ProcessTreeGraphScroll && step == 2);
    *offset = state->Offset;
    return *offset != 0.0f;
}
static void PhDrawGraphDirectEx(HDC context, PVOID bits, PH_GRAPH_DRAW_INFO *info, FLOAT offset)
{
    assert(offset == ProcessTreeGraphScroll.Offset);
    PhDrawGraphDirect(context, bits, info);
}
static void MockBitBlt(HDC target, LONG x, LONG y, LONG width, LONG height, HDC source, LONG sx, LONG sy, DWORD rop)
{ (void)target; (void)x; (void)y; assert(width > 0 && height > 0 && source && !sx && !sy && rop == SRCCOPY); }
static LONG PhGetSystemMetrics(int metric, LONG dpi)
{
    assert(metric == SM_CXSMICON || metric == SM_CYSMICON);
    return dpi / 6;
}
static HBITMAP MockCreateBitmap(int width, int height, UINT planes, UINT depth, const VOID *data)
{
    PVOID bits;
    assert(planes == 1 && depth == 1 && !data);
    if (FailGdiCall(6)) return NULL;
    return PhCreateDIBSection(NULL, PHBF_DIB, width, height, &bits);
}
static HICON MockCreateIconIndirect(PICONINFO info)
{
    MOCK_BITMAP *color = (MOCK_BITMAP *)info->hbmColor;
    MOCK_BITMAP *mask = (MOCK_BITMAP *)info->hbmMask;
    assert(info->fIcon && color && mask && color != mask);
    assert(color->Width == mask->Width && color->Height == mask->Height);
    for (ULONG i = 0; i < ARRAYSIZE(DcPool); i++) assert(DcPool[i].Selected != color);
    return FailGdiCall(7) ? NULL : (HICON)(ULONG_PTR)1;
}
#define CreateBitmap MockCreateBitmap
#define CreateIconIndirect MockCreateIconIndirect
#define CreateCompatibleDC MockCreateCompatibleDC
#define SelectBitmap MockSelectBitmap
#define DeleteBitmap MockDeleteBitmap
#define DeleteDC MockDeleteDC
#define BitBlt MockBitBlt
#define CreateDIBSection MockCreateDIBSection
#define SelectObject MockSelectObject
#define DeleteObject MockDeleteObject

static ULONG EtSampleCount;
typedef struct {
    PH_CIRCULAR_BUFFER_FLOAT CpuKernelHistory, CpuUserHistory;
    PH_CIRCULAR_BUFFER_ULONG64 IoReadHistory, IoWriteHistory, IoOtherHistory;
    PH_CIRCULAR_BUFFER_SIZE_T PrivateBytesHistory;
    FLOAT CpuKernelUsage, CpuUserUsage, CpuAverageUsage;
    DOUBLE CpuUsageSum;
} TEST_PROCESS_ITEM, *PPH_PROCESS_ITEM;

static PVOID PhAllocateZero(SIZE_T bytes)
{
    ULONG64 *allocation = calloc(1, sizeof(*allocation) + bytes);
    assert(allocation);
    *allocation = 0xa22;
    InterlockedIncrement(&ArraysAlive);
    return allocation + 1;
}

// Only storage is mocked. The ring operations come from the production header.
#define DEFINE_HISTORY_INIT(Type) \
VOID NTAPI PhInitializeCircularBuffer_##Type(PPH_CIRCULAR_BUFFER_##Type buffer, ULONG size) \
{ \
    assert(size && !(size & (size - 1))); \
    buffer->Size = size; \
    buffer->SizeMinusOne = size - 1; \
    buffer->Index = 0; \
    buffer->Count = 0; \
    buffer->Data = PhAllocateZero(sizeof(Type) * size); \
    memset(buffer->Data, 0xcc, sizeof(Type) * size); \
} \
VOID NTAPI PhDeleteCircularBuffer_##Type(PPH_CIRCULAR_BUFFER_##Type buffer) \
{ \
    PhFree(buffer->Data); \
}
DEFINE_HISTORY_INIT(ULONG)
DEFINE_HISTORY_INIT(ULONG64)
DEFINE_HISTORY_INIT(FLOAT)
DEFINE_HISTORY_INIT(SIZE_T)
#undef DEFINE_HISTORY_INIT

typedef struct { SIZE_T Length; PWSTR Buffer; } PH_STRINGREF, *PPH_STRINGREF;
struct _PH_TREENEW_NODE { PPH_STRINGREF TextCache; ULONG TextCacheSize; };
typedef struct {
    ULONG Flags;
    PPH_TREENEW_NODE Node;
    ULONG Id;
    PH_STRINGREF Text;
} PH_TREENEW_GET_CELL_TEXT, *PPH_TREENEW_GET_CELL_TEXT;
typedef struct {
    HWND Handle;
    BOOLEAN (*Callback)(HWND, ULONG, PVOID, PVOID, PVOID);
    PVOID CallbackContext;
} PH_TREENEW_CONTEXT, *PPH_TREENEW_CONTEXT;
#define TN_CACHE 1
#define TreeNewGetCellText 2
static void PhInitializeEmptyStringRef(PPH_STRINGREF text)
{ text->Buffer = L""; text->Length = 0; }
static BOOLEAN FailTextAllocation;
static PVOID PhReAllocateZeroSafe(PVOID buffer, SIZE_T bytes)
{
    if (FailTextAllocation) return NULL;
    if (!buffer) return PhAllocateZero(bytes);
    PVOID copy = PhAllocateZero(bytes);
    memcpy(copy, buffer, _msize((ULONG64*)buffer - 1) - sizeof(ULONG64));
    PhFree(buffer);
    return copy;
}

typedef struct { WCHAR Text[64]; } PH_TREENEW_HEADER_TEXT_CACHE;
typedef struct {
    ULONG HeaderTreeColumnMax;
    PVOID HeaderTreeColumnStringCache, HeaderTreeColumnTextCache;
} PH_TREENEW_SET_HEADER_CACHE;
static PH_TREENEW_SET_HEADER_CACHE ProcessTreeHeaderCache, treeCache;
static void TreeNew_SetColumnTextCache(HWND hwnd, PH_TREENEW_SET_HEADER_CACHE *cache)
{ (void)hwnd; treeCache = *cache; }

/* CAPTURED_PRODUCTION */

static ULONG TextCalls;
static BOOLEAN CellCallback(HWND hwnd, ULONG message, PVOID data, PVOID unused, PVOID context)
{
    PPH_TREENEW_GET_CELL_TEXT cell = data;
    (void)hwnd; (void)unused; (void)context;
    assert(message == TreeNewGetCellText);
    TextCalls++;
    cell->Text.Buffer = L"ok";
    cell->Text.Length = 2 * sizeof(WCHAR);
    PhpCacheTreeNewText(cell, 7, 110);
    return TRUE;
}

static void TextCacheCases(void)
{
    PH_STRINGREF text;
    struct _PH_TREENEW_NODE node = { 0 };
    PH_TREENEW_CONTEXT context = { NULL, CellCallback, NULL };

    PhpClearTreeNewTextCache(&node, 2);
    assert(PhTnpGetCellText(&context, &node, 110, &text) && !ArraysAlive); // Plugin column.
    FailTextAllocation = TRUE;
    assert(PhTnpGetCellText(&context, &node, 0, &text) && !wcscmp(text.Buffer, L"ok"));
    assert(!node.TextCacheSize && !node.TextCache);
    FailTextAllocation = FALSE;
    for (ULONG i = 0; i < 7; i++)
        assert(PhTnpGetCellText(&context, &node, i, &text) && text.Length == 4);
    assert(TextCalls == 9 && node.TextCacheSize == 7 && ArraysAlive == 1);
    FailTextAllocation = TRUE;
    assert(PhTnpGetCellText(&context, &node, 109, &text) && !wcscmp(text.Buffer, L"ok"));
    assert(node.TextCacheSize == 7 && ArraysAlive == 1);
    FailTextAllocation = FALSE;
    assert(PhTnpGetCellText(&context, &node, 7, &text) && node.TextCacheSize == 14);
    assert(PhTnpGetCellText(&context, &node, 109, &text) && node.TextCacheSize == 110);
    assert(TextCalls == 12 && ArraysAlive == 1 && !node.TextCache[108].Buffer);
    assert(PhTnpGetCellText(&context, &node, 6, &text));
    assert(PhTnpGetCellText(&context, &node, 109, &text) && TextCalls == 12);
    PhpClearTreeNewTextCache(&node, 2);
    assert(PhTnpGetCellText(&context, &node, 1, &text) && TextCalls == 12);
    assert(PhTnpGetCellText(&context, &node, 2, &text) && TextCalls == 13);
    assert(PhTnpGetCellText(&context, &node, 109, &text) && TextCalls == 14);
    PhpClearTreeNewTextCache(&node, 0);
    assert(PhTnpGetCellText(&context, &node, 0, &text) && TextCalls == 15);
    PhFree(node.TextCache);
    assert(!ArraysAlive);
    puts("tree text cache: lazy allocation, growth, failure, plugin, refresh and release passed");
}

static void HeaderCases(void)
{
    PhpSetProcessTreeHeaderCache(NULL, 8);
    PH_STRINGREF *entries = treeCache.HeaderTreeColumnStringCache;
    PVOID text = treeCache.HeaderTreeColumnTextCache;
    assert(entries && text && ArraysAlive == 2);
    entries[7].Length = 16;
    PhpSetProcessTreeHeaderCache(NULL, 8);
    assert(entries == treeCache.HeaderTreeColumnStringCache && text == treeCache.HeaderTreeColumnTextCache);
    assert(!entries[7].Length && ArraysAlive == 2);
    PhpSetProcessTreeHeaderCache(NULL, 12);
    assert(treeCache.HeaderTreeColumnMax == 12 && ArraysAlive == 2);
    PhpSetProcessTreeHeaderCache(NULL, 0);
    assert(!treeCache.HeaderTreeColumnStringCache && !treeCache.HeaderTreeColumnTextCache && !ArraysAlive);
}

static void HistoryCases(void)
{
    TEST_PROCESS_ITEM item = { 0 };
    ULONG64 evicted;
    PH_CIRCULAR_BUFFER_ULONG64 first = { 0 }, second = { 0 };
    PH_CIRCULAR_BUFFER_ULONG gpu = { 0 }, custom = { 0 };
    PH_CIRCULAR_BUFFER_FLOAT frames = { 0 }, idle = { 0 };
    EtSampleCount = 4;
    for (ULONG i = 0; i < 12; i++)
    {
        EtAddProcessHistory_ULONG64(&first, 0);
        EtAddProcessHistory_ULONG64(&second, 0);
    }
    assert(!ArraysAlive && first.Count == 4 && first.Data == second.Data && first.Index == 0);
    EtAddProcessHistory_FLOAT(&idle, 0.0f);
    EtAddProcessHistory_FLOAT(&idle, 0.0f);
    assert(!ArraysAlive && idle.Index == 2 && idle.Count == 2);
    EtAddProcessHistory_ULONG64(&first, 42);
    EtAddProcessHistory_ULONG64(&first, 0);
    assert(ArraysAlive == 1 && first.Data != second.Data && first.Count == 4);
    assert(PhGetItemCircularBuffer_ULONG64(&first, 1) == 42);
    assert(PhGetItemCircularBuffer_ULONG64(&first, 2) == 0);
    for (ULONG i = 0; i < second.Count; i++)
        assert(PhGetItemCircularBuffer_ULONG64(&second, i) == 0);
    EtAddProcessHistory_ULONG(&gpu, 0);
    EtAddProcessHistory_ULONG(&gpu, 3);
    EtAddProcessHistory_FLOAT(&frames, 1.5f);
    assert(gpu.Index == 2 && gpu.Count == 2 && PhGetItemCircularBuffer_ULONG(&gpu, 1) == 0);
    assert(PhGetItemCircularBuffer_ULONG(&gpu, 0) == 3);
    assert(PhGetItemCircularBuffer_FLOAT(&frames, 0) == 1.5f && ArraysAlive == 3);
    assert(PhGetItemCircularBuffer_FLOAT(&idle, 0) == 0.0f);
    EtFreeProcessHistory(idle.Data);
    assert(ArraysAlive == 3);
    EtSampleCount = 8192;
    EtAddProcessHistory_ULONG(&custom, 0);
    assert(custom.Size == 8192 && custom.Count == 1 && ArraysAlive == 4);
    EtFreeProcessHistory(custom.Data);
    EtFreeProcessHistory(first.Data);
    EtFreeProcessHistory(second.Data);
    EtFreeProcessHistory(gpu.Data);
    EtFreeProcessHistory(frames.Data);
    assert(!ArraysAlive);

    PhpInitializeProcessHistories(&item, 4);
    assert(ArraysAlive == 1 && item.CpuKernelHistory.Data == item.CpuUserHistory.Data);
    assert(item.IoReadHistory.Data == item.IoWriteHistory.Data && item.IoReadHistory.Size == 4);
    assert(!item.IoReadHistory.Count && !item.IoReadHistory.Index);
    for (ULONG i = 0; i < 7; i++)
        PhAddZeroHistorySample_ULONG64(&item.IoReadHistory, 0, PhpZeroIoHistory);
    assert(item.IoReadHistory.Count == 4 && item.IoReadHistory.Index == 1 && ArraysAlive == 1);
    evicted = PhAddZeroHistorySample_ULONG64(&item.IoReadHistory, 25, PhpZeroIoHistory);
    assert(evicted == 0);
    assert(item.IoReadHistory.Data != item.IoWriteHistory.Data && ArraysAlive == 2);
    assert(PhGetItemCircularBuffer_ULONG64(&item.IoReadHistory, 0) == 25);
    assert(!PhGetItemCircularBuffer_ULONG64(&item.IoReadHistory, 3));
    evicted = PhAddZeroHistorySample_ULONG64(&item.IoWriteHistory, 0, PhpZeroIoHistory);
    assert(evicted == 0);
    assert(!PhGetItemCircularBuffer_ULONG64(&item.IoWriteHistory, 0));
    for (ULONG i = 0; i < 24; i++)
    {
        FLOAT sum = 0;
        item.CpuKernelUsage = i < 14 ? (FLOAT)(i % 4) * 0.125f : 0.0f;
        item.CpuUserUsage = i < 14 ? (FLOAT)(i % 3) * 0.25f : 0.0f;
        PhpUpdateProcessCpuHistory(&item);
        for (ULONG j = 0; j < item.CpuKernelHistory.Count; j++)
            sum += PhGetItemCircularBuffer_FLOAT(&item.CpuKernelHistory, j) + PhGetItemCircularBuffer_FLOAT(&item.CpuUserHistory, j);
        assert(item.CpuAverageUsage == sum / (FLOAT)item.CpuKernelHistory.Count);
    }
    PhpDeleteProcessHistories(&item);
    assert(!ArraysAlive);

    PhpInitializeProcessHistories(&item, 1);
    evicted = PhAddZeroHistorySample_ULONG64(&item.IoOtherHistory, 7, PhpZeroIoHistory);
    assert(evicted == 0);
    evicted = PhAddZeroHistorySample_ULONG64(&item.IoOtherHistory, 0, PhpZeroIoHistory);
    assert(evicted == 7);
    PhpDeleteProcessHistories(&item);
    assert(!ArraysAlive);

    PhpInitializeProcessHistories(&item, 8192);
    assert(ArraysAlive == 6 && item.IoReadHistory.Size == 8192);
    PhpDeleteProcessHistories(&item);
    assert(!ArraysAlive);
}

static void DrawColumn(PPH_SI_GRAPH_BITMAP graph, LONG width, LONG height)
{
    PH_TREENEW_CUSTOM_DRAW draw = { NULL }, *customDraw = &draw;
    PH_GRAPH_DRAW_INFO drawInfo = { width, height, 2, 0 };
    RECT rect = { 0 };
    /* CAPTURED_GRAPH_DRAW */
}
static PH_SI_GRAPH_BITMAP columns[3];
static void DrawGraph(LONG width, LONG height)
{ DrawColumn(&columns[0], width, height); }
static void EmptyGraph(void)
{
    assert(!columns[0].Dc && !columns[0].Bits && !columns[0].Bitmap && !columns[0].OldBitmap);
    assert(!columns[0].Width && !columns[0].Height && !DcAlive && !BitmapAlive);
}
static void IconCacheCases(void)
{
    PH_ICON_BITMAP cache = { 0 };
    HBITMAP old;
    HICON icon;
    LONG before = CreateCalls;

    for (ULONG i = 0; i < 8; i++)
    {
        old = PhBeginIconBitmap(&cache, 96);
        assert(old && cache.Width == 16 && cache.Height == 16 && cache.Bits);
        SelectBitmap(cache.Hdc, old);
        icon = PhCreateCachedBitmapIcon(&cache);
        assert(icon && CreateCalls == before + 1 && DcAlive == 1 && BitmapAlive == 2);
    }

    old = PhBeginIconBitmap(&cache, 144);
    assert(old && cache.Width == 24 && CreateCalls == before + 2 && DcAlive == 1 && BitmapAlive == 2);
    SelectBitmap(cache.Hdc, old);
    GdiFailure = 7;
    icon = PhCreateCachedBitmapIcon(&cache);
    assert(!icon && !GdiFailure && BitmapAlive == 2);
    PhDeleteIconBitmap(&cache);
    PhDeleteIconBitmap(&cache);
    assert(!BitmapAlive && !DcAlive);

    for (LONG failure = 1; failure <= 6; failure++)
    {
        GdiFailure = failure;
        old = PhBeginIconBitmap(&cache, 96);
        assert(!old && !GdiFailure && !DcAlive && !BitmapAlive);
        assert(!cache.Hdc && !cache.Bitmap && !cache.Mask && !cache.Bits && !cache.Dpi);
    }
}

static void GraphCases(void)
{
    LONG width = 30, before;
    TEST_NODE node = { 0 };
    PH_GRAPH_DRAW_INFO info = { 80, 20, 2, 0 };
    assert(!PhpPrepareProcessGraph(&node, PHPRTLC_CPUHISTORY, &info, 0));
    assert(PhpPrepareProcessGraph(&node, PHPRTLC_CPUHISTORY, &info, 60));
    assert(!PhpPrepareProcessGraph(&node, PHPRTLC_CPUHISTORY, &info, 60));
    assert(PhpPrepareProcessGraph(&node, PHPRTLC_CPUHISTORY + 2, &info, 60));
    info.Width = 20;
    assert(PhpPrepareProcessGraph(&node, PHPRTLC_CPUHISTORY, &info, 60));
    info.Width = 80;
    assert(PhpPrepareProcessGraph(&node, PHPRTLC_CPUHISTORY, &info, 60));
    assert(!PhpPrepareProcessGraph(&node, PHPRTLC_CPUHISTORY + 2, &info, 60));
    node.GraphBuffers[0].Valid = FALSE;
    assert(PhpPrepareProcessGraph(&node, PHPRTLC_CPUHISTORY, &info, 60));

    DrawGraph(width, 20); assert(DrawCalls == 1 && DcAlive == 1 && BitmapAlive == 1);
    ProcessTreeGraphScroll.Offset = 0.0f;
    before = CreateCalls; DrawGraph(width, 20); assert(CreateCalls == before && DrawCalls == 2);
    for (LONG failure = 1; failure <= 5; failure++)
    {
        before = DrawCalls; GdiFailure = failure; width++;
        DrawGraph(width, 20); EmptyGraph(); assert(DrawCalls == before);
        DrawGraph(width, 20); assert(DrawCalls == before + 1 && DcAlive == 1 && BitmapAlive == 1);
    }
    before = DrawCalls; DrawGraph(0, 20); EmptyGraph(); assert(DrawCalls == before);
    DrawGraph(-1, 20); EmptyGraph(); assert(DrawCalls == before);
    DrawGraph(1, 0); EmptyGraph(); assert(DrawCalls == before);
    DrawGraph(1, -1); EmptyGraph(); assert(DrawCalls == before);
    before = CreateCalls;
    for (ULONG row = 0; row < 50; row++)
        for (LONG column = 0; column < 3; column++)
            DrawColumn(&columns[column], 100 + column * 30, 20);
    assert(CreateCalls == before + 3 && DcAlive == 3 && BitmapAlive == 3);
    for (ULONG i = 0; i < ARRAYSIZE(columns); i++)
        PhSiDeleteGraphBitmap(&columns[i]);
    EmptyGraph();
    puts("Graph: reuse, 5 allocation/selection faults, same-size retries and zero/negative dimensions passed");
}

static void MiniGraphCases(void)
{
    PH_MIP_GRAPHS_SECTION graphs = { 0 };
    for (LONG failure = 1; failure <= 5; failure++)
    {
        LONG width = 240 + failure;
        GdiFailure = failure;
        PhSiEnsureGraphBitmap(&graphs.Graph, NULL, width, 80);
        assert(!DcAlive && !BitmapAlive && !graphs.Graph.Dc && !graphs.Graph.Bits);
        assert(!graphs.Graph.Bitmap && !graphs.Graph.OldBitmap && !graphs.Graph.Width && !graphs.Graph.Height);
        PhSiEnsureGraphBitmap(&graphs.Graph, NULL, width, 80);
        assert(DcAlive == 1 && BitmapAlive == 1 && graphs.Graph.Bits && graphs.Graph.Width == width);
        LONG creates = CreateCalls;
        PhSiEnsureGraphBitmap(&graphs.Graph, NULL, width, 80);
        assert(CreateCalls == creates);
    }
    PhSiDeleteGraphBitmap(&graphs.Graph);
    PhSiDeleteGraphBitmap(&graphs.Graph);
    assert(!DcAlive && !BitmapAlive);
    puts("Mini graph: 5 allocation/selection faults, same-size retries, reuse and repeated release passed");
}

static void CheckFloatingCache(LONG diameter)
{
    MOCK_BITMAP *source = (MOCK_BITMAP *)PhFbpRender.Bitmap;
    MOCK_BITMAP *output = (MOCK_BITMAP *)PhFbpRender.OutputBitmap;
    assert(DcAlive == 2 && BitmapAlive == 2 && PhFbpRender.Diameter == diameter);
    assert(source && output && source != output);
    assert(((MOCK_DC *)PhFbpRender.Dc)->Selected == source && source->Bits == PhFbpRender.Bits);
    assert(((MOCK_DC *)PhFbpRender.OutputDc)->Selected == output && output->Bits == PhFbpRender.OutputBits);
    assert(source->Width == diameter && output->Width == diameter / FBP_RENDER_SCALE);
}

static void FloatingCacheCases(void)
{
    const LONG faults[] = { 1, 2, 3, 4, 5 };
    assert(!DcAlive && !BitmapAlive);
    assert(PhpFbpPrepareRenderCache(168));
    CheckFloatingCache(168);
    LONG creates = CreateCalls;
    for (ULONG i = 0; i < 1000; i++)
        assert(PhpFbpPrepareRenderCache(168));
    assert(CreateCalls == creates);
    CheckFloatingCache(168);
    PhFbpRender.Valid = TRUE;
    PhFbpRender.Ring = (HPEN)MockOwnedGdiObject();
    PhFbpRender.Usage = (HPEN)MockOwnedGdiObject();
    PhFbpRender.Divider = (HPEN)MockOwnedGdiObject();
    PhFbpRender.SurfaceClip = (HRGN)MockOwnedGdiObject();
    for (ULONG i = 0; i < ARRAYSIZE(PhFbpRender.Fonts); i++)
    {
        PhFbpRender.Fonts[i].Font = (HFONT)MockOwnedGdiObject();
        PhFbpRender.Fonts[i].FittedFont = (HFONT)MockOwnedGdiObject();
    }
    assert(CachedGdiObjects == 16);
    HBITMAP firstBitmap = PhFbpRender.Bitmap, firstOutput = PhFbpRender.OutputBitmap;
    for (ULONG i = 0; i < ARRAYSIZE(faults); i++)
    {
        for (ULONG surface = 0; surface < 2; surface++)
        {
            GdiFailure = faults[i]; SkipFaults = surface;
            assert(!PhpFbpPrepareRenderCache(256));
            assert(!GdiFailure && GetLastError() == ERROR_NOT_ENOUGH_MEMORY);
            assert(PhFbpRender.Valid && CachedGdiObjects == 16);
            assert(PhFbpRender.Bitmap == firstBitmap && PhFbpRender.OutputBitmap == firstOutput);
            CheckFloatingCache(168);
        }
    }
    assert(PhpFbpPrepareRenderCache(256));
    CheckFloatingCache(256);
    assert(!CachedGdiObjects && !PhFbpRender.Valid);
    PhpFbpReleaseRenderCache();
    assert(!DcAlive && !BitmapAlive && !PhFbpRender.Dc && !PhFbpRender.OutputDc);
    PhpFbpReleaseRenderCache(); // repeat destruction must be harmless
    for (ULONG i = 0; i < ARRAYSIZE(faults); i++)
    {
        for (ULONG surface = 0; surface < 2; surface++)
        {
            GdiFailure = faults[i]; SkipFaults = surface;
            assert(!PhpFbpPrepareRenderCache(168));
            assert(!GdiFailure && !DcAlive && !BitmapAlive && !PhFbpRender.Dc && !PhFbpRender.OutputDc);
            assert(PhpFbpPrepareRenderCache(168));
            CheckFloatingCache(168);
            PhpFbpReleaseRenderCache();
            assert(!DcAlive && !BitmapAlive);
        }
    }
    puts("Floating GDI cache: 1000 reuses, two surfaces, 16 owned objects, failed resize preservation and retry passed");
}
static void NoObjects(void)
{ assert(!NamesAlive && !TablesAlive && !SidsAlive && !ArraysAlive && !PhpSidFullNameCacheHashtable && !SharedDepth && !ExclusiveDepth); }
static HANDLE StartWorker(LPTHREAD_START_ROUTINE procedure, PVOID parameter)
{ HANDLE thread = CreateThread(NULL, 0, procedure, parameter, 0, NULL); assert(thread); return thread; }
static void JoinWorker(HANDLE thread)
{ assert(WaitForSingleObject(thread, 10000) == WAIT_OBJECT_0); CloseHandle(thread); }
static PPH_STRING ConcurrentReadResult;
static DWORD WINAPI PausedReader(PVOID parameter)
{ ConcurrentReadResult = PhpGetSidFullNameCached(parameter); return 0; }
static DWORD WINAPI FlushWorker(PVOID parameter)
{ (void)parameter; SetEvent(FlushStarted); PhpFlushSidFullNameCache(); SetEvent(FlushDone); return 0; }
static DWORD WINAPI ResolveWorker(PVOID parameter)
{ PPH_STRING name = PhpGetSidFullNameCachedSlow(parameter); assert(name && name->Value == *(ULONG *)parameter); PhDereferenceObject(name); return 0; }
static DWORD WINAPI StressWorker(PVOID parameter)
{
    ULONG role = (ULONG)(uintptr_t)parameter;
    for (ULONG i = 0; i < 1500; i++)
    {
        ULONG sid = i % 40;
        if (role == 0) PhpFlushSidFullNameCache();
        else if (role == 1)
        {
            ULONG other = (sid + 1) % 40; PSID sids[] = { &sid, &other, &sid };
            PhpBulkResolveSidsToCache(sids, ARRAYSIZE(sids));
        }
        else
        {
            PPH_STRING name = role == 2 ? PhpGetSidFullNameCachedSlow(&sid) : PhpGetSidFullNameCached(&sid);
            if (name) { assert(name->Value == sid); PhDereferenceObject(name); }
        }
    }
    assert(!SharedDepth && !ExclusiveDepth); return 0;
}
static void SidCases(void)
{
    ULONG first = 1, second = 2, missing = 99;
    PSID sids[] = { &first, &first, &second, &missing };
    PPH_STRING name; HANDLE reader, writer, workers[6]; LONG queries;
    NoObjects(); assert(!PhpGetSidFullNameCached(&first)); PhpFlushSidFullNameCache();
    queries = BulkQueries; PhpBulkResolveSidsToCache(sids, 0); assert(BulkQueries == queries);
    FailLookup = 1; assert(!PhpGetSidFullNameCachedSlow(&first)); PhpBulkResolveSidsToCache(sids, 4); NoObjects();
    FailLookup = 2; PhpBulkResolveSidsToCache(sids, 4); NoObjects();
    FailLookup = 3; PhpBulkResolveSidsToCache(sids, 4); NoObjects(); FailLookup = 0;
    name = PhpGetSidFullNameCachedSlow(&first); assert(name && name->Value == first);
    queries = SlowQueries; PhDereferenceObject(PhpGetSidFullNameCachedSlow(&first)); assert(SlowQueries == queries);
    PhpBulkResolveSidsToCache(sids, 4); assert(PhpSidFullNameCacheHashtable->Count == 2 && NamesAlive == 2 && SidsAlive == 2);
    PhpFlushSidFullNameCache(); assert(name->Value == first && name->Header.References == 1 && NamesAlive == 1);
    PhDereferenceObject(name); NoObjects();

    ReaderInside = CreateEvent(NULL, TRUE, FALSE, NULL); ReaderRelease = CreateEvent(NULL, TRUE, FALSE, NULL);
    FlushStarted = CreateEvent(NULL, TRUE, FALSE, NULL); FlushDone = CreateEvent(NULL, TRUE, FALSE, NULL);
    name = PhpGetSidFullNameCachedSlow(&first); PhDereferenceObject(name); PauseReader = 1;
    reader = StartWorker(PausedReader, &first); assert(WaitForSingleObject(ReaderInside, 5000) == WAIT_OBJECT_0);
    writer = StartWorker(FlushWorker, NULL); assert(WaitForSingleObject(FlushStarted, 5000) == WAIT_OBJECT_0);
    assert(WaitForSingleObject(FlushDone, 50) == WAIT_TIMEOUT);
    SetEvent(ReaderRelease); JoinWorker(reader); JoinWorker(writer);
    assert(ConcurrentReadResult && ConcurrentReadResult->Value == first && ConcurrentReadResult->Header.References == 1);
    PhDereferenceObject(ConcurrentReadResult); ConcurrentReadResult = NULL; NoObjects();
    CloseHandle(ReaderInside); CloseHandle(ReaderRelease); CloseHandle(FlushStarted); CloseHandle(FlushDone);

    ResolveReady = CreateEvent(NULL, TRUE, FALSE, NULL); ResolveRelease = CreateEvent(NULL, TRUE, FALSE, NULL);
    ResolveBarrier = 1; ResolveArrivals = 0;
    reader = StartWorker(ResolveWorker, &first); writer = StartWorker(ResolveWorker, &first);
    assert(WaitForSingleObject(ResolveReady, 5000) == WAIT_OBJECT_0); SetEvent(ResolveRelease);
    JoinWorker(reader); JoinWorker(writer); ResolveBarrier = 0;
    assert(PhpSidFullNameCacheHashtable->Count == 1 && NamesAlive == 1 && SidsAlive == 1);
    PhpFlushSidFullNameCache(); NoObjects(); CloseHandle(ResolveReady); CloseHandle(ResolveRelease);

    for (ULONG i = 0; i < ARRAYSIZE(workers); i++) workers[i] = StartWorker(StressWorker, (PVOID)(uintptr_t)i);
    for (ULONG i = 0; i < ARRAYSIZE(workers); i++) JoinWorker(workers[i]);
    PhpFlushSidFullNameCache(); NoObjects();
    puts("SID: hit/miss, failed lookup with empty/owned outputs, duplicate bulk entries, retained refs, blocked flush, simultaneous resolver and 9000 concurrent operations passed");
}
int main(int argc, char **argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    assert(argc == 2);
    if (!strcmp(argv[1], "all") || !strcmp(argv[1], "cache")) TextCacheCases();
    if (!strcmp(argv[1], "all") || !strcmp(argv[1], "graph")) { HeaderCases(); GraphCases(); MiniGraphCases(); FloatingCacheCases(); IconCacheCases(); }
    if (!strcmp(argv[1], "all") || !strcmp(argv[1], "history")) HistoryCases();
    if (!strcmp(argv[1], "all") || !strcmp(argv[1], "sid")) SidCases();
    return 0;
}
