// Test only. No filesystem, network, process or GUI API is linked from the plugin.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NTAPI
#define VOID void
#define TRUE 1
#define FALSE 0
#define NT_ASSERT assert
#define NT_SUCCESS(x) ((x) >= 0)
#define STATUS_SUCCESS 0
#define STATUS_CANCELLED (-1)
#define STATUS_UNSUCCESSFUL (-2)
#define LONG64_MAX INT64_MAX
#define RTL_NUMBER_OF(a) (sizeof(a) / sizeof(*(a)))
#define FlagOn(v, f) ((v) & (f))
#define SetFlag(v, f) ((v) |= (f))
#define ClearFlag(v, f) ((v) &= ~(f))
#define ReadAcquire8(p) (*(p))
#define WriteRelease8(p, v) (*(p) = (v))
#define WriteRelease(p, v) (*(p) = (v))
#define WriteNoFence64(p, v) (*(p) = (v))
#define PhAllocateZero(n) calloc(1, (n))
#define PhFree free
#define PhClearReference(p) (*(p) = NULL)
#define PhDereferenceObject(p) ((void)(p))
#define PhReferenceObject(p) (p)
#define PhReferenceEmptyString() (&empty)
#define PhFormatString(f, a, b) ((void)(a), (b))
#define PhGetString(p) (p)
#define PhQuerySystemTime(t) ((t)->QuadPart = 1)
#define MakeExpiry(t, min, max) ((t)->QuadPart + 1)
#define AdvanceRateLimitCutoff(p, n) ((void)(n))
#define UpdateDBHybridAnalysis(hash, status, t, m, vx, score, v) \
    ((void)(m), (void)(vx), (void)(score), (void)(v), cachedStatus = (status))
#define QueryDBHybridAnalysis(hash, status, expiry, m, vx) \
    (*(status) = cachedStatus, (expiry)->QuadPart = 2, *(m) = 0, *(vx) = &empty, cachedStatus != 0)
#define SetScanResult(p, v) ((p)->Result = (v))
#define PhQueueItemWorkQueue(...) ((void)0)
#define RtlInterlockedPushEntrySList(q, p) (++*(q), 0)
#define PhDelayExecution(ms) ((void)(ms))
#define ScanLoadExclusions() ((void)0)
#define InitializeScanning() TRUE
#define PhDialogBox(...) (dialogs++, answer)
#define SystemInformer_Invoke(f, p) (action = (f))
#define IDOK 1
#define IDCANCEL 2
#define OnlineChecksRestartForPartner 3
#define OnlineChecksShowPartnerOptions 4
#define SCAN_TYPE_HYBRIDANALYSIS 1
#define PhGetIntegerSetting(k) settings[k]
#define PhSetIntegerSetting(k, v) (settings[k] = (v))

typedef int BOOLEAN, *PBOOLEAN, NTSTATUS, INT_PTR;
typedef unsigned long ULONG;
typedef uint64_t ULONG64;
typedef void *PVOID, *PPH_HTTP_CONTEXT;
typedef struct { int64_t QuadPart; } LARGE_INTEGER, *PLARGE_INTEGER;
typedef struct { ULONG Length; } STRING, *PPH_STRING;
typedef struct { BOOLEAN Submitted, SubmitGate; } HASH;
typedef struct { ULONG Flags, Type; BOOLEAN Abort; HASH *FileHash; PPH_STRING Result; LARGE_INTEGER Expiry; } ITEM, *PSCAN_ITEM;
enum {
    SETTING_NAME_SCAN_ENABLED, SETTING_NAME_HYBRIDANALYSIS_LOOKUPS_ENABLED,
    SETTING_NAME_HYBRIDANALYSIS_SUBMIT_ENABLED, SETTING_NAME_HYBRIDANALYSIS_SUBMIT_CONSENT,
    SETTING_NAME_PARTNER_PROMPT_SHOWN, SETTING_NAME_VIRUSTOTAL_LOOKUPS_ENABLED,
    SETTING_NAME_SCAN_MAX_FILE_SIZE, SETTING_NAME_SCAN_STARTUP_DELAY, SETTING_COUNT
};
static ULONG settings[SETTING_COUNT], ScanMaxFileSize, ScanStartupDelay, cachedStatus;
static BOOLEAN ScanningEnabled, ScanningInitialized, HybridAnalysisLookupsEnabled, VirusTotalLookupsEnabled;
static int dialogs, action, answer, calls, polls, writes, shortWrite, fail, ScanHybridAnalysisUnauthorized;
static int ScanItemSubmitQueueListHead, ScanItemQueueListHead;
static STRING empty, unknown, submitted, other;
static PPH_STRING ScanCleanString, ScanUnauthorizedString, ScanRateLimitedString;
static PPH_STRING ScanUnknownString = &unknown, ScanSubmittedString = &submitted;
static PPH_STRING ScanSubmittingString = &other, ScanAnalyzingString = &other;
static const int ScanSubmitCheckDelays[] = { 1, 2 };

static int InterlockedExchange8(BOOLEAN *p, int value)
{
    int previous = *p;
    *p = value;
    return previous;
}

#define PhHttpWriteData(ctx, buf, len, n) ((void)(ctx), (void)(buf), writes++, *(n) = (len) - shortWrite, 0)
#define HybridAnalysisSubmitFile(name, pat, id, finished) \
    (calls++, *(id) = &other, *(finished) = FALSE, fail ? STATUS_UNSUCCESSFUL : STATUS_SUCCESS)
#define HybridAnalysisSubmitFinished(id, pat, done) (polls++, *(done) = TRUE, STATUS_SUCCESS)

#pragma warning(push)
#pragma warning(disable:4100) // Unused plugin callback parameters in captured functions.
/* PRODUCTION */
#pragma warning(pop)

static void checkSettings(void)
{
    const int answers[] = {-1, 0, IDOK, IDCANCEL, IDC_PARTNER_CONFIGURE};
    // Treat missing, inconsistent and non-boolean settings as no consent.
    for (unsigned int code = 0; code < 81; ++code)
    {
        unsigned int value = code;
        for (int j = 0; j < 4; ++j)
        {
            settings[j] = value % 3;
            value /= 3;
        }
        ULONG expected = settings[0] == 1 && settings[1] == 1 && settings[2] == 1 && settings[3] == 1;
        ULONG scan = settings[0], lookups = settings[1];
        LoadCallback(NULL, NULL);
        assert(settings[0] == scan && settings[1] == lookups);
        assert(settings[2] == expected && settings[3] == expected);
        assert(OnlineChecksCanAutoSubmit() == (BOOLEAN)expected);
    }
    for (size_t i = 0; i < RTL_NUMBER_OF(answers); i++)
    {
        answer = answers[i];
        memset(settings, 0, sizeof(settings));
        action = dialogs = 0;
        MainWindowShowingCallback(NULL, NULL);
        assert(dialogs == 1 && !settings[2] && !settings[3]);
        assert(settings[0] == (ULONG)(answer == IDOK) && settings[1] == (ULONG)(answer == IDOK));
        assert(settings[4] == (ULONG)(answer != -1));
        assert(action == (answer == IDOK ? OnlineChecksRestartForPartner :
            answer == IDC_PARTNER_CONFIGURE ? OnlineChecksShowPartnerOptions : 0));
        MainWindowShowingCallback(NULL, NULL);
        assert(dialogs == (answer == -1 ? 2 : 1));
    }
}

static void lookup(ITEM *item, ULONG status)
{
    LARGE_INTEGER now = {1}, until = {0};
    cachedStatus = 0;
    ApplyHybridAnalysisReport(item, status, 0, &empty, 0, &empty, &now, &until);
}

static void checkQueue(void)
{
    LARGE_INTEGER now = {1};
    HASH hash = {0};
    ITEM item = {0};
    PSCAN_ITEM items[] = { &item };
    item.Type = SCAN_TYPE_HYBRIDANALYSIS;
    item.FileHash = &hash;
    settings[0] = settings[1] = TRUE;
    OnlineChecksSetAutoSubmit(FALSE);
    // A cached 202 can come from a lookup or an older client, without any upload.
    lookup(&item, 202);
    assert(item.Result == &unknown && !ScanItemSubmitQueueListHead);
    assert(TryApplyHybridAnalysisCacheHit(&item, &now) && item.Result == &unknown);

    item.Flags = SCAN_FLAG_RESCAN | SCAN_FLAG_SUBMIT;
    lookup(&item, 404);
    assert(item.Result == &unknown && cachedStatus == 404 && !ScanItemSubmitQueueListHead);
    OnlineChecksSetAutoSubmit(TRUE);
    lookup(&item, 200);
    assert(cachedStatus == 200 && !ScanItemSubmitQueueListHead);
    lookup(&item, 404);
    assert(ScanItemSubmitQueueListHead == 1 && item.Result == ScanSubmittingString);
    OnlineChecksSetAutoSubmit(FALSE);
    ProcessScanItemsSubmit(items, 1);
    assert(!calls && !hash.Submitted && item.Result == &unknown && !ScanItemQueueListHead);
    assert(item.Expiry.QuadPart > 0);
    assert(!FlagOn(item.Flags, SCAN_FLAG_SUBMIT | SCAN_FLAG_SUBMITTED));

    OnlineChecksSetAutoSubmit(TRUE);
    item.Flags = SCAN_FLAG_SUBMIT;
    hash.SubmitGate = TRUE;
    ProcessScanItemsSubmit(items, 1);
    assert(!calls && hash.SubmitGate && !hash.Submitted && !ScanItemQueueListHead);
    hash.SubmitGate = FALSE;
    fail = TRUE;
    item.Flags = SCAN_FLAG_SUBMIT;
    ProcessScanItemsSubmit(items, 1);
    assert(calls == 1 && !hash.SubmitGate && !hash.Submitted && !ScanItemQueueListHead);
    assert(!FlagOn(item.Flags, SCAN_FLAG_SUBMITTED) && item.Result == &unknown);
    fail = FALSE;
    item.Flags = SCAN_FLAG_SUBMIT;
    ProcessScanItemsSubmit(items, 1);
    assert(calls == 2 && polls == 1 && hash.Submitted && !hash.SubmitGate);
    assert(ScanItemQueueListHead == 1 && FlagOn(item.Flags, SCAN_FLAG_SUBMITTED));
    lookup(&item, 404);
    assert(cachedStatus == 202 && item.Result == &submitted);
    assert(TryApplyHybridAnalysisCacheHit(&item, &now) && item.Result == &submitted);
    item.Flags = SCAN_FLAG_SUBMIT;
    ProcessScanItemsSubmit(items, 1);
    assert(calls == 2 && !hash.SubmitGate && ScanItemQueueListHead == 1);
}

int main(void)
{
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    checkSettings();
    checkQueue();
    assert(HybridAnalysisWriteUploadData(NULL, NULL, 4) == STATUS_SUCCESS);
    OnlineChecksSetAutoSubmit(FALSE);
    assert(HybridAnalysisWriteUploadData(NULL, NULL, 4) == STATUS_CANCELLED && writes == 1);
    OnlineChecksSetAutoSubmit(TRUE);
    shortWrite = 1;
    assert(HybridAnalysisWriteUploadData(NULL, NULL, 4) == STATUS_UNSUCCESSFUL && writes == 2);
    puts("OnlineChecks: migration, prompt, lookup, queue, upload revocation and failure handling OK");
    return 0;
}
