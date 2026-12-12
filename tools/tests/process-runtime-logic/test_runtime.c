/* run.py inserts current production source at the markers on every run. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
typedef struct { LONG Width, Height; ULONG Step; } PH_GRAPH_DRAW_INFO;
typedef struct _PH_LIST *PPH_LIST;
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
    SIZE_T *allocation = malloc(sizeof(SIZE_T) + size);
    assert(allocation && size == sizeof(ULONG)); *allocation = 0x51d;
    memcpy(allocation + 1, data, size); InterlockedIncrement(&SidsAlive); return allocation + 1;
}
static void PhFree(PVOID data)
{
    SIZE_T *allocation;
    if (!data) return;
    allocation = (SIZE_T *)data - 1;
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
    SIZE_T *allocation;
    LONG failure = InterlockedCompareExchange(&FailLookup, 0, 0);
    assert(!SharedDepth && !ExclusiveDepth); InterlockedIncrement(&BulkQueries);
    if (failure == 1) return (LONG)0xc0000022;
    allocation = calloc(1, sizeof(SIZE_T) + count * sizeof(PPH_STRING)); assert(allocation); *allocation = 0xa22;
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
    assert(dc && context == GraphContext && dc->Selected != &StockBitmap && dc->Selected->Bits == bits);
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
{ (void)target; (void)x; (void)y; assert(width > 0 && height > 0 && source == GraphContext && !sx && !sy && rop == SRCCOPY); }
#define CreateCompatibleDC MockCreateCompatibleDC
#define SelectBitmap MockSelectBitmap
#define DeleteBitmap MockDeleteBitmap
#define DeleteDC MockDeleteDC
#define BitBlt MockBitBlt
#define CreateDIBSection MockCreateDIBSection
#define SelectObject MockSelectObject
#define DeleteObject MockDeleteObject

/* CAPTURED_PRODUCTION */

static void DrawGraph(LONG width, LONG height)
{
    PH_TREENEW_CUSTOM_DRAW draw = { NULL }, *customDraw = &draw;
    PH_GRAPH_DRAW_INFO drawInfo = { width, height, 2 };
    RECT rect = { 0 };
    /* CAPTURED_GRAPH_DRAW */
}
static void EmptyGraph(void)
{ assert(!GraphContext && !GraphBits && !GraphBitmap && !GraphOldBitmap && !GraphContextWidth && !GraphContextHeight && !DcAlive && !BitmapAlive); }
static void GraphCases(void)
{
    LONG width = 30, before;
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
    puts("Graph: reuse, 5 allocation/selection faults, same-size retries and zero/negative dimensions passed");
}

static void MiniGraphCases(void)
{
    PH_MIP_GRAPHS_SECTION graphs = { 0 };
    for (LONG failure = 1; failure <= 5; failure++)
    {
        LONG width = 240 + failure;
        GdiFailure = failure;
        PhMipGraphsEnsureGraphContext(&graphs, NULL, width, 80);
        assert(!DcAlive && !BitmapAlive && !graphs.GraphContext && !graphs.GraphBits);
        assert(!graphs.GraphBitmap && !graphs.GraphOldBitmap && !graphs.GraphContextWidth && !graphs.GraphContextHeight);
        PhMipGraphsEnsureGraphContext(&graphs, NULL, width, 80);
        assert(DcAlive == 1 && BitmapAlive == 1 && graphs.GraphBits && graphs.GraphContextWidth == width);
        LONG creates = CreateCalls;
        PhMipGraphsEnsureGraphContext(&graphs, NULL, width, 80);
        assert(CreateCalls == creates);
    }
    PhMipGraphsDeleteGraphContext(&graphs);
    PhMipGraphsDeleteGraphContext(&graphs);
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
    const LONG faults[] = { 1, 2, 4, 5 };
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
    PhFbpRender.Highlight = (HPEN)MockOwnedGdiObject();
    PhFbpRender.SurfaceClip = (HRGN)MockOwnedGdiObject();
    for (ULONG i = 0; i < ARRAYSIZE(PhFbpRender.Fonts); i++)
    {
        PhFbpRender.Fonts[i].Font = (HFONT)MockOwnedGdiObject();
        PhFbpRender.Fonts[i].FittedFont = (HFONT)MockOwnedGdiObject();
    }
    assert(CachedGdiObjects == 17);
    HBITMAP firstBitmap = PhFbpRender.Bitmap, firstOutput = PhFbpRender.OutputBitmap;
    for (ULONG i = 0; i < ARRAYSIZE(faults); i++)
    {
        for (ULONG surface = 0; surface < 2; surface++)
        {
            GdiFailure = faults[i]; SkipFaults = surface;
            assert(!PhpFbpPrepareRenderCache(256));
            assert(!GdiFailure && GetLastError() == ERROR_NOT_ENOUGH_MEMORY);
            assert(PhFbpRender.Valid && CachedGdiObjects == 17);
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
    puts("Floating GDI cache: 1000 reuses, two surfaces, 17 owned objects, failed resize preservation and retry passed");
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
    if (!strcmp(argv[1], "all") || !strcmp(argv[1], "graph")) { GraphCases(); MiniGraphCases(); FloatingCacheCases(); }
    if (!strcmp(argv[1], "all") || !strcmp(argv[1], "sid")) SidCases();
    return 0;
}
