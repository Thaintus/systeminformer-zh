/* Standalone harness: run.py inserts current production code at the markers. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

static uint64_t testAssertions;
#undef assert
#define assert(expression) do { \
    testAssertions++; \
    if (!(expression)) { \
        fprintf(stderr, "Assertion failed at line %d: %s\n", __LINE__, #expression); \
        abort(); \
    } \
} while (0)

#ifndef _In_
#define _In_
#define _Inout_
#define _Out_
#define _In_opt_
#endif
#define VOID void
#ifndef UNREFERENCED_PARAMETER
#define UNREFERENCED_PARAMETER(x) ((void)(x))
#endif
#define NTAPI
#define FORCEINLINE static inline
#undef ULONG_MAX
#define ULONG_MAX UINT32_MAX
#define TRUE 1
#define FALSE 0
#ifndef min
#define min(a,b) ((a) < (b) ? (a) : (b))
#endif
#ifndef max
#define max(a,b) ((a) > (b) ? (a) : (b))
#endif
#define RTL_NUMBER_OF(a) (sizeof(a) / sizeof((a)[0]))
typedef int32_t LONG, *PLONG;
typedef uint32_t ULONG, UINT;
typedef uint64_t ULONGLONG;
typedef double DOUBLE;
typedef struct { LONG x, y; } POINT;
typedef uint64_t ULONG64;
typedef uintptr_t UINT_PTR;
typedef unsigned char BOOLEAN;
typedef void *HWND;
typedef void *PVOID;
typedef void *HANDLE;
typedef struct { LONG cx, cy; } SIZE;
typedef struct { LONG X, Y; } PH_INTEGER_PAIR;
typedef struct { PH_INTEGER_PAIR Pair; LONG Scale; } PH_SCALABLE_INTEGER_PAIR;
typedef struct { LONG lfHeight, lfWeight; } LOGFONT;
typedef struct { LONG tmHeight, tmAveCharWidth; } TEXTMETRIC;
typedef struct { LONG height; BOOLEAN deleted; } TEST_FONT, *HFONT;
typedef struct { HFONT selected; } TEST_DC, *HDC;
typedef struct { LONG left, top, right, bottom; } RECT, *PRECT;
typedef struct { ULONG cbSize; RECT rcMonitor, rcWork; } MONITORINFO;
typedef enum { NoAdjustPinResult, ShowAdjustPinResult, HideAdjustPinResult } PH_MIP_ADJUST_PIN_RESULT;
/* CAPTURED_PIN_DECLARATIONS */

#define SWP_NOSIZE 1
#define SWP_NOMOVE 2
#define SWP_NOZORDER 4
#define SWP_NOACTIVATE 16
#define SWP_NOOWNERZORDER 512
#define MONITOR_DEFAULTTONEAREST 2
#define MIP_MSG_FLOATING_BALL_MOVE 32920
#define MIP_TIMER_FLOATING_BALL 256
#define MIP_TIMER_PIN_FIRST 1
#define MIP_UNPIN_CHILD_CONTROL_DELAY 1000
#define WM_MOUSEMOVE 512
#define WINDOWS_11 11
#define DWMWCP_DEFAULT 0
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#define WS_DLGFRAME 0x00400000
#define WS_SYSMENU 0x00080000
#define SETTING_MINI_INFO_WINDOW_OPACITY L"opacity"
#define SETTING_MINI_INFO_WINDOW_PINNED L"pinned"
#define SETTING_MINI_INFO_WINDOW_REFRESH_AUTOMATICALLY L"refresh"
#define MIP_REFRESH_AUTOMATICALLY_FLAG(pinned) ((pinned) ? 1 : 2)
#define SETTING_FILE_BROWSE_EXECUTABLE L"browse"
#define VK_DELETE 46
#define VK_RETURN 13
#define VK_CONTROL 17
#define ID_PROCESS_GOTOPROCESS 1
#define IDC_SECTION 10
#define FW_SEMIBOLD 600
#define SPI_GETICONTITLELOGFONT 31
#define RDW_INVALIDATE 1
#define RDW_ALLCHILDREN 128
#define MIP_MAX_PROCESS_GROUPS 15
#define PH_GROUP_PROCESSES_DEFER_WINDOWS 0x4
#define PH_PROCESS_ITEM_REMOVED 1
#define MIP_SINGLE_COLUMN_ID 0
#define TN_AUTOSIZE_REMAINING_SPACE 0
#define SETTING_FLOATING_BALL_ENABLED L"enabled"
#define SETTING_FLOATING_BALL_INFO_WINDOW_SIZE L"FloatingBallInfoWindowSize"
#define FBP_TIMER_ANIMATION 1

static LONG PhMipPinCounts[MaxMiniInfoPinType], PhMipDelayedPinAdjustments[MaxMiniInfoPinType];
static HWND PhMipContainerWindow, PhMipFloatingBallAnchor, PhMipWindow;
static ULONGLONG PhMipFloatingBallFadeStart;
static LONG PhMipFloatingBallSide = -1;
static BOOLEAN PhMipFloatingBallPositioning, PhMipFloatingBallMovePosted, PhMipPinned;
static BOOLEAN PhMipFloatingBallSizeMove;
static ULONG PhMipFloatingBallResizeAxes;
static BOOLEAN PhMipFloatingBallRefreshAutomatically;
static ULONG PhMipRefreshAutomatically, refreshSettingValue;
static unsigned refreshSettingWrites;
static ULONG WindowsVersion = WINDOWS_11;
static RECT testAnchorRect, panelRect, workRect;
static unsigned positionCalls, postCalls, killedTimers, settingWrites, actionCalls, terminateCalls, navigateCalls;
static UINT positionFlags;
static BOOLEAN reenterPosition, manualSetting;
static BOOLEAN controlPressed;
static LONG testDpi = 96, PhMipParametersFontDpi, PhMipFloatingBallFontDpi, PhMipFloatingBallFontHeight;
static LONG PhMipFloatingBallOriginalDpi;
static LONG PhMipFloatingBallValueFontHeight, PhMipFloatingBallValueLineHeight;
static LONG PhMipFloatingBallTextBaselineOffset, PhMipFloatingBallValueBaselineOffset;
static SIZE PhMipFloatingBallOriginalSize;
static HFONT PhMipFloatingBallFont, PhMipFloatingBallTitleFont, PhMipFloatingBallValueFont;
static HFONT PhMipReadingFont, PhMipSymbolFont;
static PH_SCALABLE_INTEGER_PAIR storedPanelPreference;
static unsigned preferenceReads;
typedef struct
{
    HWND ContainerWindowHandle, MiniInfoWindowHandle;
    HFONT Font, MediumFont;
    LONG FontHeight, FontAverageWidth, MediumFontHeight, MediumFontAverageWidth;
    void (*SetSectionText)(void);
} PH_MINIINFO_PARAMETERS;
static PH_MINIINFO_PARAMETERS CurrentParameters;
static TEST_FONT appFont = { 12, FALSE }, testFonts[128];
static HFONT PhApplicationFont = &appFont, sectionFont, quickSectionFont;
static TEST_DC testDc;
static unsigned fontCreates, fontDeletes, metricCalls, layoutCalls, appearanceCalls;
static unsigned failFontCreate, failMetricCall;
static BOOLEAN failFontQuery, failDc;

typedef struct { wchar_t *Buffer; } TEST_STRING;
typedef struct { int64_t QuadPart; } TEST_TIME;
typedef TEST_TIME LARGE_INTEGER;
typedef struct { TEST_STRING *FileName; HANDLE ProcessId; TEST_TIME CreateTime; ULONG State; } TEST_PROCESS, *PPH_PROCESS_ITEM;
typedef struct { ULONG Count; void *Items[16]; } PH_LIST, *PPH_LIST;
typedef struct
{
    PPH_PROCESS_ITEM Representative;
    PPH_LIST Processes;
    TEST_STRING *ApplicationKey;
    HWND WindowHandle;
} TEST_GROUP, *PPH_PROCESS_GROUP;
typedef struct
{
    TEST_GROUP *ProcessGroup;
    void *RepresentativeProcessId;
    TEST_TIME RepresentativeCreateTime;
    struct { BOOLEAN Selected; } Node;
    LONG SortData;
    TEST_STRING *TooltipText;
    BOOLEAN RepresentativeIsHung, RepresentativeIsTerminated;
} TEST_NODE, *PPH_MIP_GROUP_NODE;
typedef struct _TEST_LIST_SECTION TEST_LIST_SECTION, *PPH_MINIINFO_LIST_SECTION;
typedef BOOLEAN (*TEST_SECTION_CALLBACK)(TEST_LIST_SECTION *, ULONG, void *, void *);
typedef struct { TEST_LIST_SECTION *Context; ULONG Flags; } TEST_MINI_SECTION;
static TEST_MINI_SECTION *CurrentSection;
struct _TEST_LIST_SECTION
{
    HWND DialogHandle, TreeNewHandle;
    TEST_SECTION_CALLBACK Callback;
    PPH_LIST NodeList;
    void *SelectedRepresentativeProcessId;
    TEST_TIME SelectedRepresentativeCreateTime;
    TEST_MINI_SECTION *Section;
    LONG SuspendUpdate;
};
typedef struct { TEST_GROUP *ProcessGroup; LONG *SortData; } PH_MINIINFO_LIST_SECTION_ASSIGN_SORT_DATA;
typedef struct { PPH_LIST List; } PH_MINIINFO_LIST_SECTION_SORT_LIST;
enum { MiListSectionTick, MiListSectionAssignSortData, MiListSectionShowing, MiListSectionSortGroupList };
enum { MiniInfoTick, MiniInfoSectionChanging, MiniInfoShowing };
static TEST_STRING processFile = { L"fixture.exe" };
static TEST_PROCESS sampleProcess = { &processFile, NULL, { 0 }, 0 };
static PH_LIST groupMembers = { 1, { &sampleProcess } };
static TEST_GROUP group = { &sampleProcess, &groupMembers, NULL, (HWND)(uintptr_t)1 };
static TEST_NODE selectedNode = { .ProcessGroup = &group };
static unsigned sortCalls, groupReleases, windowQueries;
static unsigned groupCreates, groupListReleases, nodesDestroyed, graphTicks, processTicks, assignCalls, nodesStructured;
static BOOLEAN deferListUpdate, failGroups;
static BOOLEAN testWindowVisible = TRUE;
static PH_LIST testGroups;
static TEST_NODE testGroupNodes[16];
static TEST_PROCESS candidates[16];
static TEST_GROUP candidateGroups[16];
static ULONG resolvedGroups;

static PH_MIP_ADJUST_PIN_RESULT PhMipAdjustPin(PH_MINIINFO_PIN_TYPE type, LONG count);
VOID PhMoveFloatingBallInformation(HWND anchor);
static BOOLEAN PhGetWindowRect(HWND window, PRECT rect)
{ *rect = window == PhMipFloatingBallAnchor ? testAnchorRect : panelRect; return window != NULL; }
static HWND MonitorFromWindow(HWND window, ULONG flags)
{ (void)window; (void)flags; return (HWND)(uintptr_t)3; }
static int GetMonitorInfo(HWND monitor, MONITORINFO *info)
{ (void)monitor; info->rcWork = workRect; return TRUE; }
static LONG PhGetWindowDpi(HWND window) { (void)window; return testDpi; }
static LONG PhScaleToDisplay(LONG value, LONG dpi) { return value * dpi / 96; }
static LONG PhMultiplyDivideSigned(LONG value, LONG numerator, LONG denominator) { return value * numerator / denominator; }
static PH_SCALABLE_INTEGER_PAIR PhGetScalableIntegerPairSetting(const wchar_t *name, BOOLEAN scale, LONG dpi)
{
    PH_SCALABLE_INTEGER_PAIR result = storedPanelPreference;
    assert(wcscmp(name, SETTING_FLOATING_BALL_INFO_WINDOW_SIZE) == 0 && scale);
    preferenceReads++;
    result.Pair.X = PhMultiplyDivideSigned(result.Pair.X, dpi, result.Scale);
    result.Pair.Y = PhMultiplyDivideSigned(result.Pair.Y, dpi, result.Scale);
    result.Scale = dpi;
    return result;
}
static void PhMipSetSectionText(void) { }
static BOOLEAN PhGetSystemParametersInfo(ULONG action, size_t size, LOGFONT *font, LONG dpi)
{ (void)action; (void)size; font->lfHeight = -12 * dpi / 96; return !failFontQuery; }
static HFONT CreateFontIndirect(LOGFONT *font)
{
    fontCreates++;
    if (fontCreates == failFontCreate) return NULL;
    assert(fontCreates < RTL_NUMBER_OF(testFonts));
    testFonts[fontCreates] = (TEST_FONT){ -font->lfHeight, FALSE };
    return &testFonts[fontCreates];
}
static void DeleteFont(HFONT font)
{
    assert(font && font != PhApplicationFont && !font->deleted && testDc.selected != font && sectionFont != font && quickSectionFont != font);
    font->deleted = TRUE; fontDeletes++;
}
static HDC PhGetDC(HWND window) { (void)window; return failDc ? NULL : &testDc; }
static void PhReleaseDC(HWND window, HDC dc) { (void)window; (void)dc; }
static HFONT SelectFont(HDC dc, HFONT font)
{ HFONT old = dc->selected; assert(font && !font->deleted); dc->selected = font; return old; }
static BOOLEAN GetTextMetrics(HDC dc, TEXTMETRIC *metrics)
{
    metricCalls++;
    if (metricCalls == failMetricCall) return FALSE;
    metrics->tmHeight = dc->selected->height; metrics->tmAveCharWidth = dc->selected->height / 2;
    return TRUE;
}
static HWND GetDlgItem(HWND window, ULONG id) { (void)id; return window; }
static void SetWindowFont(HWND window, HFONT font, BOOLEAN redraw)
{ (void)window; (void)redraw; assert(font && !font->deleted); sectionFont = font; }
static void PhpMipSetQuickSectionFont(HFONT font)
{ assert(font && !font->deleted); quickSectionFont = font; }
static BOOLEAN IsWindow(HWND window) { return window != NULL; }
static BOOLEAN IsWindowVisible(HWND window) { return window != NULL && testWindowVisible; }
static void PhMipLayout(void) { layoutCalls++; }
static void PhpMipRefreshListAppearances(void) { appearanceCalls++; }
static void RedrawWindow(HWND window, void *rect, void *region, ULONG flags)
{ (void)window; (void)rect; (void)region; (void)flags; }
static int PostMessage(HWND window, ULONG message, uintptr_t wparam, intptr_t lparam)
{ (void)window; (void)wparam; (void)lparam; if (message == MIP_MSG_FLOATING_BALL_MOVE) postCalls++; return TRUE; }
static int SetWindowPos(HWND window, HWND after, LONG x, LONG y, LONG width, LONG height, UINT flags)
{
    (void)window; (void)after;
    positionCalls++; positionFlags = flags;
    if (reenterPosition)
    {
        reenterPosition = FALSE;
        PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
        PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
    }
    if (flags & SWP_NOMOVE) { x = panelRect.left; y = panelRect.top; }
    if (flags & SWP_NOSIZE) { width = panelRect.right - panelRect.left; height = panelRect.bottom - panelRect.top; }
    panelRect = (RECT){ x, y, x + width, y + height };
    return TRUE;
}
static void PhKillTimer(HWND window, uintptr_t timer) { (void)window; (void)timer; killedTimers++; }
static void PhSetWindowOpacity(HWND window, ULONG opacity) { (void)window; (void)opacity; }
static ULONG PhGetIntegerSetting(const wchar_t *name) { return wcscmp(name, SETTING_FLOATING_BALL_ENABLED) == 0; }
void PhSetIntegerSetting(const wchar_t *name, ULONG value)
{
    if (wcscmp(name, SETTING_MINI_INFO_WINDOW_REFRESH_AUTOMATICALLY) == 0)
    { refreshSettingValue = value; refreshSettingWrites++; }
    else { manualSetting = !!value; settingWrites++; }
}
static void PhSetWindowThemeAttribute(HWND window, ULONG attribute, void *value, ULONG size)
{ (void)window; (void)attribute; (void)value; (void)size; }
static void PhSetWindowStyle(HWND window, ULONG mask, ULONG value) { (void)window; (void)mask; (void)value; }
static void PhSetWindowFrameChanged(HWND window) { (void)window; }
static void PhNfNotifyMiniInfoPinned(BOOLEAN pinned) { (void)pinned; }
static void PhPinMiniInformation(PH_MINIINFO_PIN_TYPE type, LONG count, ULONG delay, ULONG flags, void *section, void *point)
{
    (void)flags; (void)section; (void)point;
    PhMipDelayedPinAdjustments[type] = delay ? count : 0;
    if (!delay) PhMipAdjustPin(type, count);
}
static void PhReferenceObject(void *object) { (void)object; }
static void PhDereferenceObject(void *object) { if (object == &testGroups) groupListReleases++; }
static BOOLEAN PhStartsWithString2(TEST_STRING *value, const wchar_t *prefix, BOOLEAN ignoreCase)
{
    const wchar_t *text = value->Buffer;
    while (*prefix)
    {
        if ((ignoreCase ? towlower(*text) : *text) != (ignoreCase ? towlower(*prefix) : *prefix))
            return FALSE;
        text++; prefix++;
    }
    return TRUE;
}
static void PhUiTerminateProcesses(HWND window, PPH_PROCESS_ITEM *items, ULONG count)
{
    (void)window; (void)items; (void)count;
    assert(PhMipPinCounts[MiniInfoChildControlPinType] == 1);
    actionCalls++; terminateCalls++;
}
static void SetFocus(HWND window) { (void)window; }
static BOOLEAN PhGetKeyState(LONG key) { assert(key == VK_CONTROL); return controlPressed; }
static void PhMipHandleListSectionCommand(TEST_LIST_SECTION *section, TEST_GROUP *value, ULONG command)
{ (void)section; (void)value; (void)command; assert(PhMipPinCounts[MiniInfoChildControlPinType] == 1); actionCalls++; navigateCalls++; }
static void PhShellExecuteUserString(HWND window, const wchar_t *setting, const wchar_t *file, BOOLEAN flag, const wchar_t *error)
{ (void)window; (void)setting; (void)file; (void)flag; (void)error; assert(PhMipPinCounts[MiniInfoChildControlPinType] == 1); actionCalls++; }

static BOOLEAN PhMipGraphsListSectionCallback(TEST_LIST_SECTION *section, ULONG message, void *p1, void *p2)
{ (void)section; (void)p1; (void)p2; assert(message == MiListSectionTick); graphTicks++; return TRUE; }
static BOOLEAN ProcessListCallback(TEST_LIST_SECTION *section, ULONG message, void *p1, void *p2)
{
    (void)section; (void)p2;
    if (message == MiListSectionTick) processTicks++;
    else if (message == MiListSectionAssignSortData) assignCalls++;
    else if (message == MiListSectionSortGroupList)
    {
        PPH_LIST nodes = ((PH_MINIINFO_LIST_SECTION_SORT_LIST *)p1)->List;
        sortCalls++;
        if (nodes->Count > MIP_MAX_PROCESS_GROUPS)
        {
            // The last candidate wins. Truncation before ranking would discard it.
            void *first = nodes->Items[0];
            nodes->Items[0] = nodes->Items[nodes->Count - 1];
            nodes->Items[nodes->Count - 1] = first;
        }
    }
    return TRUE;
}
static BOOLEAN PhMipCpuListSectionCallback(TEST_LIST_SECTION *s, ULONG m, void *p1, void *p2)
{ return ProcessListCallback(s, m, p1, p2); }
static BOOLEAN PhMipCommitListSectionCallback(TEST_LIST_SECTION *s, ULONG m, void *p1, void *p2)
{ return ProcessListCallback(s, m, p1, p2); }
static BOOLEAN PhMipPhysicalListSectionCallback(TEST_LIST_SECTION *s, ULONG m, void *p1, void *p2)
{ return ProcessListCallback(s, m, p1, p2); }
static BOOLEAN PhMipIoListSectionCallback(TEST_LIST_SECTION *s, ULONG m, void *p1, void *p2)
{ return ProcessListCallback(s, m, p1, p2); }
static BOOLEAN PhMipDeferUpdateIfWindowThreadMismatch(HWND window) { (void)window; return deferListUpdate; }
static void PhMipListSectionSortFunction(PPH_LIST list, void *context) { (void)list; (void)context; }
static BOOLEAN PhGetProcessGrouping(void) { return TRUE; }
static void PhQueryProcessGroupWindows(PPH_LIST groups)
{
    resolvedGroups = groups->Count;
    for (ULONG i = 0; i < groups->Count; i++)
    {
        TEST_GROUP *candidate = groups->Items[i];
        candidate->WindowHandle = group.WindowHandle;
        candidate->Representative = &candidates[candidate - candidateGroups];
    }
}
static PPH_LIST PhCreateProcessGroupList(void (*sort)(PPH_LIST, void *), void *context, ULONG count, ULONG flags)
{
    (void)sort; (void)context; assert(count == ULONG_MAX); groupCreates++;
    if (failGroups) return NULL;
    for (ULONG i = 0; i < testGroups.Count; i++)
    {
        candidateGroups[i] = group;
        candidateGroups[i].WindowHandle = NULL;
        testGroups.Items[i] = &candidateGroups[i];
    }
    if (!(flags & PH_GROUP_PROCESSES_DEFER_WINDOWS))
        PhQueryProcessGroupWindows(&testGroups);
    return &testGroups;
}
static void PhFreeProcessGroup(PPH_PROCESS_GROUP value)
{ assert(value >= candidateGroups && value < candidateGroups + RTL_NUMBER_OF(candidateGroups)); groupReleases++; }
static void PhFree(void *node) { assert(node); nodesDestroyed++; }
static BOOLEAN IsHungAppWindow(HWND window) { assert(window == group.WindowHandle); windowQueries++; return TRUE; }
static HWND PhHungWindowFromGhostWindow(HWND window) { (void)window; return NULL; }
static void PhClearList(PPH_LIST list) { list->Count = 0; }
static PPH_MIP_GROUP_NODE PhMipAddGroupNode(TEST_LIST_SECTION *section, void *value)
{
    TEST_NODE *node = &testGroupNodes[section->NodeList->Count];
    memset(node, 0, sizeof(*node));
    node->ProcessGroup = value;
    section->NodeList->Items[section->NodeList->Count++] = node;
    return node;
}
static void TreeNew_NodesStructured(HWND window) { (void)window; nodesStructured++; }
static void TreeNew_AutoSizeColumn(HWND window, ULONG column, ULONG flags) { (void)window; (void)column; (void)flags; }

static void PhUpdateFloatingBallRefreshControl(void) { }
static void MipSetActiveBorderColor(void) { }
static unsigned graphSampleCalls;
static void PhMipGraphsCaptureSample(void) { graphSampleCalls++; }
typedef struct { BOOLEAN Valid; ULONG AllocatedCount; } TEST_GRAPH_BUFFERS;
typedef struct { ULONG VisibleCount, LineDataCount; } TEST_GRAPH_DRAW_INFO, *PPH_GRAPH_DRAW_INFO;
static void PhGetDrawInfoGraphBuffers(TEST_GRAPH_BUFFERS *buffers, PPH_GRAPH_DRAW_INFO drawInfo, ULONG count)
{
    drawInfo->LineDataCount = min(count, drawInfo->VisibleCount);
    assert(drawInfo->LineDataCount <= buffers->AllocatedCount);
}
typedef struct {
    struct {
        union { BOOLEAN Valid; TEST_GRAPH_BUFFERS Buffers; };
        ULONG TooltipIndex;
    } GraphState;
    ULONG SampleCount;
    TEST_STRING *TooltipText;
} TEST_GRAPH_ROW, *PPH_MIP_GRAPH_ROW_NODE;
typedef struct {
    HWND TreeNewHandle;
    PPH_LIST NodeList;
    BOOLEAN Graph;
} TEST_GRAPHS_SECTION, *PPH_MIP_GRAPHS_SECTION;
static void PhDeleteGraphBuffers(TEST_GRAPH_BUFFERS *buffers) { *buffers = (TEST_GRAPH_BUFFERS){ 0 }; }
static void PhClearReference(TEST_STRING **text) { *text = NULL; }
static void PhSiDeleteGraphBitmap(BOOLEAN *graph) { *graph = FALSE; }
static void PhInvalidateRect(HWND window, void *rect, BOOLEAN erase) { assert(window && !rect && !erase); }

typedef struct { LONG Cpu, Memory; ULONG64 IoRead, IoWrite; ULONG Processes; BOOLEAN Ready; } PH_FBP_SAMPLE;
static struct { ULONG Ring; BOOLEAN Snap; } PhFbpConfig;
static LONG PhFbpCpuFrom, PhFbpMemoryFrom, PhFbpCpuTo, PhFbpMemoryTo, PhFbpCpuDraw, PhFbpMemoryDraw;
static LONG PhFbpHoverDraw, PhFbpHoverFrom, PhFbpHoverTo;
static POINT PhFbpMoveFrom, PhFbpMoveTo;
static ULONGLONG PhFbpValuesStarted, PhFbpHoverStarted, PhFbpMoveStarted, testTime;
static BOOLEAN PhFbpAnimatingValues, PhFbpAnimatingHover, PhFbpMoving, PhFbpHidden;
static HWND PhFbpWindow = (HWND)(uintptr_t)5;
static PH_FBP_SAMPLE testSample;
static ULONG nextRing;
static unsigned animationStarts, animationStops, sampleReads, textUpdates;
static struct { BOOLEAN Valid; } PhFbpRender;
static ULONGLONG GetTickCount64(void) { return testTime; }
static void PhpFbpStartTimer(void) { animationStarts++; }
static void PhpFbpReadConfig(void) { PhFbpConfig.Ring = nextRing; }
static void PhSetFloatingBallEnabled(BOOLEAN enabled) { (void)enabled; }
static void KillTimer(HWND window, ULONG timer) { assert(window == PhFbpWindow && timer == FBP_TIMER_ANIMATION); animationStops++; }
static void PhpFbpReadSample(PH_FBP_SAMPLE *sample) { *sample = testSample; sampleReads++; }
static void PhpFbpAccessibility(void) { }
static void PhpFbpConstrain(BOOLEAN snap, BOOLEAN hidden) { (void)snap; (void)hidden; }
static BOOLEAN PhIsFloatingBallInformationVisible(void) { return FALSE; }
static void PhpFbpUpdateText(void) { textUpdates++; }
static void PhSaveFloatingBallSettings(void) { }
static void InvalidateRect(HWND window, void *rect, BOOLEAN erase) { (void)window; (void)rect; (void)erase; }

typedef TEST_STRING *PPH_STRING;
typedef struct { BOOLEAN Enabled; unsigned Boosts; } TEST_PROVIDER;
static TEST_PROVIDER PhMwpProcessProviderRegistration, PhMwpServiceProviderRegistration, PhMwpNetworkProviderRegistration;
static BOOLEAN PhMwpUpdateAutomatically, PhPluginsEnabled, networkPageSelected;
static HWND PhMainWndHandle;
static unsigned pageNotifications, pluginNotifications, titleUpdates, manualRefreshes, manualMiniUpdates, automaticMiniUpdates;
static TEST_STRING pauseTitle = { L"paused" };
enum { MainTabPageUpdateAutomaticallyChanged = 1, GeneralCallbackUpdateAutomatically = 2 };
#define UlongToPtr(value) ((void *)(uintptr_t)(value))
static void PhMwpNotifyAllPages(ULONG message, PVOID value, PVOID context)
{
    (void)context;
    assert(message == MainTabPageUpdateAutomaticallyChanged && (BOOLEAN)(uintptr_t)value == PhMwpUpdateAutomatically);
    pageNotifications++;
    PhMwpProcessProviderRegistration.Enabled = PhMwpServiceProviderRegistration.Enabled = PhMwpUpdateAutomatically;
    PhMwpNetworkProviderRegistration.Enabled = PhMwpUpdateAutomatically && networkPageSelected;
}
static PVOID PhGetGeneralCallback(ULONG kind) { assert(kind == GeneralCallbackUpdateAutomatically); return UlongToPtr(kind); }
static void PhInvokeCallback(PVOID callback, PVOID value)
{
    assert(callback == UlongToPtr(GeneralCallbackUpdateAutomatically));
    assert((BOOLEAN)(uintptr_t)value == PhMwpUpdateAutomatically && pageNotifications > pluginNotifications);
    pluginNotifications++;
}
static PPH_STRING PhMwpInitializeWindowTitle(void) { return &pauseTitle; }
static wchar_t *PhGetString(PPH_STRING string) { return string->Buffer; }
static void PhSetWindowText(HWND window, const wchar_t *text)
{ assert(window == PhMainWndHandle && text == pauseTitle.Buffer); titleUpdates++; }
static void PhBoostProvider(TEST_PROVIDER *provider, void *runId)
{
    (void)runId;
    assert(PhMwpUpdateAutomatically && provider->Enabled && pageNotifications != 0);
    if (PhPluginsEnabled) assert(pluginNotifications == pageNotifications);
    provider->Boosts++;
}
static BOOLEAN PhGetEnabledProvider(TEST_PROVIDER *provider) { return provider->Enabled; }
static BOOLEAN SystemInformer_GetUpdateAutomatically(void) { return PhMwpUpdateAutomatically; }
static void SystemInformer_Refresh(void) { manualRefreshes++; }
static void PhMipRequestUpdate(BOOLEAN automatic)
{ if (automatic) automaticMiniUpdates++; else manualMiniUpdates++; }

#define WINDOWS_11_22H2 12
#define TIMER_ICON_POPUPOPEN 123
#define PH_MINIINFO_DONT_CHANGE_SECTION_IF_PINNED 0x4
typedef void *PPH_NF_ICON;
typedef struct { void *SectionName; } PH_NF_MSG_SHOWMINIINFOSECTION_DATA;
static BOOLEAN PhNfMiniInfoEnabled = TRUE, IconDisableHover;
static ULONG PopupIconIndex;
static PPH_NF_ICON PopupRegisteredIcon;
static unsigned hoverQueries;

static BOOLEAN PhNfpGetShowMiniInfoSectionData(ULONG index, PPH_NF_ICON icon, PH_NF_MSG_SHOWMINIINFOSECTION_DATA *data)
{
    assert(index == 1 && icon == &hoverQueries);
    assert(!PopupRegisteredIcon && PopupIconIndex == ULONG_MAX && killedTimers == 1);
    hoverQueries++;
    data->SectionName = icon;
    return TRUE;
}
static void PhGetCursorPos(POINT *point) { *point = (POINT){ 0, 0 }; }
static void *PhNfpGetMiniInfoInitialSectionName(PPH_NF_ICON icon, void *section)
{ assert(icon == &hoverQueries && section == icon); return section; }

/* CAPTURED_PRODUCTION_FUNCTIONS */

static void Reset(void)
{
    memset(PhMipPinCounts, 0, sizeof(PhMipPinCounts));
    memset(PhMipDelayedPinAdjustments, 0, sizeof(PhMipDelayedPinAdjustments));
    PhMipContainerWindow = (HWND)(uintptr_t)1;
    PhMipFloatingBallAnchor = (HWND)(uintptr_t)2;
    PhMipWindow = PhMipContainerWindow;
    PhMipFloatingBallSide = -1;
    PhMipFloatingBallPositioning = PhMipFloatingBallMovePosted = PhMipPinned = FALSE;
    PhMipFloatingBallSizeMove = FALSE;
    PhMipFloatingBallResizeAxes = 0;
    PhMipFloatingBallRefreshAutomatically = TRUE;
    PhMipRefreshAutomatically = refreshSettingValue = refreshSettingWrites = 0;
    automaticMiniUpdates = 0;
    quickSectionFont = NULL;
    positionCalls = postCalls = killedTimers = settingWrites = actionCalls = terminateCalls = navigateCalls = 0;
    group.ApplicationKey = NULL;
    groupMembers.Count = 1;
    manualSetting = reenterPosition = FALSE;
    testDpi = PhMipParametersFontDpi = 96;
    PhMipFloatingBallFontDpi = PhMipFloatingBallFontHeight = PhMipFloatingBallOriginalDpi = 0;
    PhMipFloatingBallFont = PhMipFloatingBallTitleFont = PhMipFloatingBallValueFont = NULL;
    PhMipReadingFont = PhMipSymbolFont = NULL;
    PhMipFloatingBallValueFontHeight = PhMipFloatingBallValueLineHeight = 0;
    PhMipFloatingBallTextBaselineOffset = PhMipFloatingBallValueBaselineOffset = 0;
    storedPanelPreference = (PH_SCALABLE_INTEGER_PAIR){ { 400, 300 }, 96 };
    preferenceReads = 0;
    memset(&CurrentParameters, 0, sizeof(CurrentParameters));
    CurrentParameters.Font = CurrentParameters.MediumFont = PhApplicationFont;
    CurrentParameters.FontHeight = CurrentParameters.MediumFontHeight = 12;
    CurrentParameters.FontAverageWidth = CurrentParameters.MediumFontAverageWidth = 6;
    testDc.selected = sectionFont = PhApplicationFont;
    fontCreates = fontDeletes = metricCalls = layoutCalls = appearanceCalls = 0;
    failFontCreate = failMetricCall = 0;
    failFontQuery = failDc = FALSE;
    memset(testFonts, 0, sizeof(testFonts));
    groupCreates = groupListReleases = nodesDestroyed = graphTicks = processTicks = assignCalls = nodesStructured = 0;
    sortCalls = groupReleases = windowQueries = 0;
    deferListUpdate = failGroups = FALSE;
    testWindowVisible = TRUE;
    CurrentSection = NULL;
    PhFbpRender.Valid = TRUE;
    testGroups.Count = 2;
    resolvedGroups = 0;
    for (ULONG i = 0; i < RTL_NUMBER_OF(candidates); i++)
    {
        candidates[i].ProcessId = (HANDLE)(uintptr_t)(42 + i);
        candidates[i].CreateTime.QuadPart = 1234 + i;
    }
    PhFbpCpuFrom = PhFbpCpuDraw = PhFbpCpuTo = 1000;
    PhFbpMemoryFrom = PhFbpMemoryDraw = PhFbpMemoryTo = 5000;
    PhFbpAnimatingValues = PhFbpAnimatingHover = PhFbpMoving = FALSE;
    animationStarts = animationStops = sampleReads = textUpdates = 0;
    testTime = 100;
    testAnchorRect = (RECT){ 10, 200, 70, 260 };
    panelRect = (RECT){ 0, 0, 400, 300 };
    workRect = (RECT){ 0, 0, 1920, 1040 };
}

static void TrayHoverCases(void)
{
    Reset();
    WindowsVersion = WINDOWS_11_22H2;
    PopupIconIndex = 1;
    PopupRegisteredIcon = &hoverQueries;
    PhNfpIconShowPopupHoverTimerProc(PhMainWndHandle, 0, TIMER_ICON_POPUPOPEN, 0);
    assert(hoverQueries == 1 && PhMipPinCounts[MiniInfoIconPinType] == 1);

    // A queued tick must not select the icon's section again.
    PhNfpIconShowPopupHoverTimerProc(PhMainWndHandle, 0, TIMER_ICON_POPUPOPEN, 0);
    assert(hoverQueries == 1);

    PopupIconIndex = 1;
    PopupRegisteredIcon = &hoverQueries;
    PhNfpIconDisablePopupHoverWin11Workaround();
    PhNfpIconShowPopupHoverTimerProc(PhMainWndHandle, 0, TIMER_ICON_POPUPOPEN, 0);
    assert(hoverQueries == 1);
    WindowsVersion = WINDOWS_11;
}

static void PinCases(void)
{
    Reset();
    assert(PhMipAdjustPin(MiniInfoFloatingBallPinType, 1) == ShowAdjustPinResult);
    assert(PhMipAdjustPin(MiniInfoFloatingBallPinType, 1) == NoAdjustPinResult);
    assert(PhMipPinCounts[MiniInfoFloatingBallPinType] == 1);
    assert(PhMipAdjustPin(MiniInfoActivePinType, 1) == NoAdjustPinResult);
    assert(PhMipAdjustPin(MiniInfoActivePinType, -1) == NoAdjustPinResult);
    assert(PhMipAdjustPin(MiniInfoIconPinType, -1) == NoAdjustPinResult);
    assert(PhMipAdjustPin(MiniInfoFloatingBallPinType, -1) == HideAdjustPinResult);
    assert(PhMipAdjustPin(MiniInfoFloatingBallPinType, -1) == NoAdjustPinResult);

    assert(PhMipAdjustPin(MiniInfoFloatingBallPinType, 1) == ShowAdjustPinResult);
    PhMipAdjustPin(MiniInfoManualPinType, 1);
    PhMipFloatingBallMovePosted = TRUE;
    PhMipFloatingBallFadeStart = 10;
    PhMipSetPinned(TRUE, TRUE);
    assert(PhMipPinned && !PhMipFloatingBallAnchor);
    assert(PhMipPinCounts[MiniInfoFloatingBallPinType] == 0);
    assert(PhMipPinCounts[MiniInfoManualPinType] == 1);
    assert(!PhMipFloatingBallMovePosted && !PhMipFloatingBallFadeStart && killedTimers == 2);
    assert(PhMipAdjustPin(MiniInfoManualPinType, -1) == HideAdjustPinResult);
}

static void KeyboardCases(void)
{
    TEST_LIST_SECTION section = { 0 };
    PH_LIST rows = { 1, { &selectedNode } };
    section.NodeList = &rows;
    TEST_STRING appKey = { L"install:fixture" };
    TEST_STRING hostKey = { L"host-image:fixture" };
    for (unsigned identity = 0; identity < 4; identity++)
        for (unsigned pinned = 0; pinned < 2; pinned++)
            for (unsigned selected = 0; selected < 2; selected++)
                for (unsigned mode = 0; mode < 3; mode++)
                {
                    unsigned host = identity / 2, members = identity % 2 + 1;
                    Reset();
                    group.ApplicationKey = host ? &hostKey : &appKey;
                    groupMembers.Count = members;
                    manualSetting = PhMipPinned = (BOOLEAN)pinned;
                    PhMipPinCounts[MiniInfoManualPinType] = (LONG)pinned;
                    PhMipPinCounts[MiniInfoFloatingBallPinType] = 1;
                    selectedNode.Node.Selected = (BOOLEAN)selected;
                    controlPressed = mode == 2;
                    TestKeyboard(mode == 0 ? VK_DELETE : VK_RETURN, &section);
                    assert(PhMipPinned == pinned && manualSetting == pinned && settingWrites == 0);
                    assert(PhMipPinCounts[MiniInfoManualPinType] == (LONG)pinned);
                    assert(PhMipPinCounts[MiniInfoFloatingBallPinType] == 1);
                    assert(PhMipDelayedPinAdjustments[MiniInfoChildControlPinType] == -1);
                    assert(actionCalls == selected);
                    assert(terminateCalls == (unsigned)(selected && mode == 0 && !(host && members > 1)));
                    assert(navigateCalls == (unsigned)(selected && (mode == 1 || (mode == 0 && host && members > 1))));
                    PhMipAdjustPin(MiniInfoChildControlPinType, -1);
                    assert(PhMipPinCounts[MiniInfoChildControlPinType] == 0);
                }
}

static void RectangleCases(void)
{
    RECT anchor, work, result;
    LONG side;
    Reset();
    anchor = (RECT){ -30, 300, 30, 360 }; work = workRect; side = -1;
    PhpMipCalculateFloatingBallRectangle(&anchor, &work, 400, 300, 12, &side, &result);
    assert(side == 0 && result.left == 42 && result.right == 442);
    anchor = (RECT){ 1890, 300, 1950, 360 }; side = -1;
    PhpMipCalculateFloatingBallRectangle(&anchor, &work, 400, 300, 12, &side, &result);
    assert(side == 1 && result.right == 1878);
    work = (RECT){ -1920, -100, 0, 940 }; anchor = (RECT){ -1950, 0, -1890, 60 }; side = -1;
    PhpMipCalculateFloatingBallRectangle(&anchor, &work, 400, 300, 18, &side, &result);
    assert(result.left == -1872 && result.top == -100);

    work = (RECT){ 0, 0, 1000, 1000 }; anchor = (RECT){ 450, 500, 510, 560 }; side = -1;
    PhpMipCalculateFloatingBallRectangle(&anchor, &work, 300, 200, 12, &side, &result);
    assert(side == 0);
    anchor.left += 100; anchor.right += 100;
    PhpMipCalculateFloatingBallRectangle(&anchor, &work, 300, 200, 12, &side, &result);
    assert(side == 0); /* Crossing the midpoint must not flip an available side. */
    anchor = (RECT){ 450, 500, 510, 560 }; side = -1;
    PhpMipCalculateFloatingBallRectangle(&anchor, &work, 900, 200, 12, &side, &result);
    assert(side == 2 && result.bottom == 488);
    anchor = (RECT){ 450, 0, 510, 60 }; side = -1;
    PhpMipCalculateFloatingBallRectangle(&anchor, &work, 900, 200, 12, &side, &result);
    assert(side == 3 && result.top == 72);
    work = (RECT){ 10, 20, 110, 100 }; side = -1;
    PhpMipCalculateFloatingBallRectangle(&anchor, &work, 900, 200, 12, &side, &result);
    assert(memcmp(&work, &result, sizeof(work)) == 0);

    // No full gap fits. Keep the ball clear on the side requiring the least clamping.
    work = (RECT){ 0, 0, 430, 300 };
    anchor = (RECT){ 32, 110, 92, 170 }; side = -1;
    PhpMipCalculateFloatingBallRectangle(&anchor, &work, 334, 240, 12, &side, &result);
    assert(side == 0 && result.left == 96 && result.right == 430);

    uint32_t seed = 42;
    for (unsigned i = 0; i < 10000; i++)
    {
        LONG width, height, gap, spanX, spanY;
        RECT repeat;
        seed = seed * 1664525u + 1013904223u;
        spanX = 100 + (LONG)(seed % 3740);
        seed = seed * 1664525u + 1013904223u;
        spanY = 80 + (LONG)(seed % 2080);
        work = (RECT){ -spanX, -spanY, 0, 0 };
        anchor.left = work.left + (LONG)(seed % (uint32_t)spanX) - 30;
        seed = seed * 1664525u + 1013904223u;
        anchor.top = work.top + (LONG)(seed % (uint32_t)spanY) - 30;
        anchor.right = anchor.left + 60; anchor.bottom = anchor.top + 60;
        width = 1 + (LONG)(seed % 1600); height = 1 + (LONG)(seed % 1000); gap = 1 + (LONG)(seed % 36); side = -1;
        PhpMipCalculateFloatingBallRectangle(&anchor, &work, width, height, gap, &side, &result);
        assert(result.left >= work.left && result.right <= work.right);
        assert(result.top >= work.top && result.bottom <= work.bottom);
        assert(result.right - result.left == min(width, spanX));
        assert(result.bottom - result.top == min(height, spanY));
        if (width <= spanX && height <= spanY &&
            (anchor.left - work.left >= width + gap || work.right - anchor.right >= width + gap ||
             anchor.top - work.top >= height + gap || work.bottom - anchor.bottom >= height + gap))
            assert(result.right <= anchor.left || result.left >= anchor.right || result.bottom <= anchor.top || result.top >= anchor.bottom);
        PhpMipCalculateFloatingBallRectangle(&anchor, &work, width, height, gap, &side, &repeat);
        assert(memcmp(&result, &repeat, sizeof(result)) == 0);
    }
}

static void MoveCases(void)
{
    Reset();
    reenterPosition = TRUE;
    PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
    assert(positionCalls == 1 && postCalls == 1 && PhMipFloatingBallMovePosted);
    assert(!PhMipFloatingBallPositioning);
    assert((positionFlags & (SWP_NOACTIVATE | SWP_NOSIZE)) == (SWP_NOACTIVATE | SWP_NOSIZE));
    PhMipFloatingBallMovePosted = FALSE; /* Simulate dispatch of the posted relocation. */
    PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
    assert(positionCalls == 1 && postCalls == 1);
    PhMoveFloatingBallInformation((HWND)(uintptr_t)4);
    assert(positionCalls == 1);

    /* User border dragging must not restore stored size or move the panel. */
    PhMipFloatingBallSizeMove = TRUE;
    testAnchorRect.left += 100; testAnchorRect.right += 100;
    unsigned reads = preferenceReads;
    PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
    assert(positionCalls == 1 && preferenceReads == reads);
    PhMipFloatingBallSizeMove = FALSE;
    PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
    assert(positionCalls == 2 && preferenceReads == reads + 1);

    /* Constraining a small monitor must not overwrite the stored preference. */
    workRect = (RECT){ 0, 0, 200, 150 };
    PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
    assert(panelRect.right - panelRect.left == 200 && panelRect.bottom - panelRect.top == 150);
    assert(storedPanelPreference.Pair.X == 400 && storedPanelPreference.Pair.Y == 300);
    workRect = (RECT){ 0, 0, 1920, 1040 };
    testDpi = 144;
    PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
    assert(panelRect.right - panelRect.left == 600 && panelRect.bottom - panelRect.top == 450);
    assert(storedPanelPreference.Pair.X == 400 && storedPanelPreference.Pair.Y == 300 && storedPanelPreference.Scale == 96);
    testDpi = 96;
    PhMoveFloatingBallInformation(PhMipFloatingBallAnchor);
    assert(panelRect.right - panelRect.left == 400 && panelRect.bottom - panelRect.top == 300);
}

static void PreferredSizeCases(void)
{
    PH_INTEGER_PAIR result;

    assert(PhpMipSummaryHeight(250, 34, 42, 76) == 80); // five rows
    assert(PhpMipSummaryHeight(122, 34, 42, 76) == 54); // two rows
    assert(PhpMipSummaryHeight(72, 34, 42, 76) == 38); // one row with large text
    assert(PhpMipSummaryHeight(60, 48, 48, 96) == 24); // keep the section menu reachable
    assert(PhpMipSummaryHeight(-1, 34, 42, 76) == 0);
    for (LONG space = 76; space < 520; space++)
    {
        LONG heading = PhpMipSummaryHeight(space, 34, 42, 76);
        assert(heading >= 42 && (space - heading) % 34 == 0);
        assert(space - heading >= (space >= 110 ? 68 : 34));
    }

    Reset();
    storedPanelPreference.Pair = (PH_INTEGER_PAIR){ 0, -1 };
    result = PhpMipGetFloatingBallWindowSize(&workRect);
    assert(result.X == 368 && result.Y == 384);
    storedPanelPreference.Pair = (PH_INTEGER_PAIR){ 1, 1 };
    result = PhpMipGetFloatingBallWindowSize(&workRect);
    assert(result.X == 320 && result.Y == 240);
    testDpi = 144;
    result = PhpMipGetFloatingBallWindowSize(&workRect);
    assert(result.X == 480 && result.Y == 360);
    workRect = (RECT){ -10, -20, -9, -18 };
    result = PhpMipGetFloatingBallWindowSize(&workRect);
    assert(result.X == 1 && result.Y == 2);
    workRect = (RECT){ 0, 0, 0, 0 };
    result = PhpMipGetFloatingBallWindowSize(&workRect);
    assert(result.X == 1 && result.Y == 1);
    assert(storedPanelPreference.Pair.X == 1 && storedPanelPreference.Pair.Y == 1);
}

static void FontCases(void)
{
    for (unsigned failure = 0; failure < 6; failure++)
    {
        PH_MINIINFO_PARAMETERS saved;
        Reset();
        PhMipFloatingBallAnchor = NULL;
        PhMipInitializeParameters();
        assert(fontCreates == 2 && CurrentParameters.Font != PhApplicationFont && fontDeletes == 0);
        assert(CurrentParameters.FontHeight == 12 && CurrentParameters.MediumFontHeight == 14);
        assert(sectionFont == CurrentParameters.MediumFont && testDc.selected == PhApplicationFont);
        saved = CurrentParameters;
        switch (failure)
        {
        case 0: failFontQuery = TRUE; break;
        case 1: failFontCreate = fontCreates + 1; break;
        case 2: failFontCreate = fontCreates + 2; break;
        case 3: failDc = TRUE; break;
        case 4: failMetricCall = metricCalls + 1; break;
        case 5: failMetricCall = metricCalls + 2; break;
        }
        assert(!PhpMipUpdateParametersFonts(144));
        assert(memcmp(&saved, &CurrentParameters, sizeof(saved)) == 0 && PhMipParametersFontDpi == 96);
        assert(!saved.Font->deleted && !saved.MediumFont->deleted && sectionFont == saved.MediumFont);
        failFontQuery = failDc = FALSE; failFontCreate = failMetricCall = 0;
        assert(PhpMipUpdateParametersFonts(144));
        assert(saved.Font->deleted && saved.MediumFont->deleted && !appFont.deleted);
        assert(CurrentParameters.FontHeight == 18 && CurrentParameters.MediumFontHeight == 22);
        assert(CurrentParameters.FontAverageWidth == 9 && PhMipParametersFontDpi == 144);
        assert(CurrentParameters.SetSectionText == saved.SetSectionText);
        assert(CurrentParameters.ContainerWindowHandle == saved.ContainerWindowHandle);
        unsigned creates = fontCreates;
        assert(!PhpMipUpdateParametersFonts(144) && fontCreates == creates);
    }

    Reset();
    failFontQuery = TRUE;
    PhMipInitializeParameters();
    assert(CurrentParameters.Font == PhApplicationFont && CurrentParameters.MediumFont == PhApplicationFont);
    assert(CurrentParameters.FontHeight == 12 && PhMipParametersFontDpi == 0 && fontDeletes == 0);
    failFontQuery = FALSE;
    assert(PhpMipUpdateParametersFonts(144) && !appFont.deleted);

    Reset();
    PhMipInitializeParameters();
    LOGFONT privateFont = { -20, FW_SEMIBOLD };
    PhMipFloatingBallFont = CreateFontIndirect(&privateFont);
    PhMipFloatingBallTitleFont = CreateFontIndirect(&privateFont);
    PhMipFloatingBallValueFont = CreateFontIndirect(&privateFont);
    HFONT attachedFont = PhMipFloatingBallFont, attachedTitleFont = PhMipFloatingBallTitleFont;
    HFONT attachedValueFont = PhMipFloatingBallValueFont;
    HFONT readingFont = PhMipReadingFont = CreateFontIndirect(&privateFont);
    HFONT symbolFont = PhMipSymbolFont = CreateFontIndirect(&privateFont);
    PhMipFloatingBallValueFontHeight = PhMipFloatingBallValueLineHeight = 20;
    PhMipFloatingBallTextBaselineOffset = PhMipFloatingBallValueBaselineOffset = 1;
    PhMipFloatingBallSizeMove = TRUE;
    PhMipFloatingBallResizeAxes = 3;
    quickSectionFont = attachedFont;
    sectionFont = attachedTitleFont;
    PhMipFloatingBallOriginalSize = (SIZE){ 400, 300 };
    PhMipFloatingBallOriginalDpi = 96;
    testDpi = 144;
    PhpMipEndFloatingBallAttachment();
    assert(!PhMipFloatingBallAnchor && !PhMipFloatingBallOriginalDpi);
    assert(PhMipParametersFontDpi == 144 && CurrentParameters.FontHeight == 18);
    assert(sectionFont == CurrentParameters.MediumFont && attachedFont->deleted && attachedTitleFont->deleted);
    assert(attachedValueFont->deleted && !PhMipFloatingBallValueFont);
    assert(readingFont->deleted && !PhMipReadingFont);
    assert(!symbolFont->deleted && PhMipSymbolFont == symbolFont); // Shared with the tray toolbar.
    assert(!PhMipFloatingBallValueFontHeight && !PhMipFloatingBallValueLineHeight);
    assert(!PhMipFloatingBallTextBaselineOffset && !PhMipFloatingBallValueBaselineOffset);
    assert(!PhMipFloatingBallSizeMove && !PhMipFloatingBallResizeAxes);
    assert(panelRect.right - panelRect.left == 600 && panelRect.bottom - panelRect.top == 450);
    assert(layoutCalls == 1 && appearanceCalls == 1);
}

static void RefreshCases(void)
{
    PH_LIST nodes = { 0 };
    TEST_LIST_SECTION section = { 0 };
    TEST_MINI_SECTION page = { &section, PH_MINIINFO_SECTION_VISIBLE_ONLY };
    Reset();
    section.Section = &page;
    section.TreeNewHandle = PhMipWindow;
    section.NodeList = &nodes;
    section.Callback = PhMipGraphsListSectionCallback;
    for (unsigned i = 0; i < 100; i++) PhMipTickListSection(&section);
    assert(graphTicks == 100 && groupCreates == 0 && groupListReleases == 0 && nodesDestroyed == 0 && nodes.Count == 0);
    deferListUpdate = TRUE;
    PhMipTickListSection(&section);
    assert(graphTicks == 100);
    deferListUpdate = FALSE;

    section.Callback = ProcessListCallback;
    section.SelectedRepresentativeProcessId = (void *)(uintptr_t)42;
    section.SelectedRepresentativeCreateTime.QuadPart = 1234;
    for (unsigned i = 0; i < 100; i++)
    {
        PhMipTickListSection(&section);
        assert(section.NodeList == &nodes && nodes.Count == 2);
        assert(((TEST_NODE *)nodes.Items[0])->Node.Selected);
    }
    assert(groupCreates == 100 && groupListReleases == 100 && nodesDestroyed == 198 && sortCalls == 100);
    assert(processTicks == 100 && assignCalls == 200 && nodesStructured == 100);
    failGroups = TRUE;
    PhMipTickListSection(&section);
    assert(section.NodeList == &nodes && nodes.Count == 0 && nodesStructured == 101);
    assert(processTicks == 100 && groupListReleases == 100 && nodesDestroyed == 200);
    PhMipClearListSection(&section);
    assert(section.NodeList == &nodes && groupListReleases == 100 && nodesDestroyed == 200);

    Reset();
    testGroups.Count = MIP_MAX_PROCESS_GROUPS + 1;
    section.SelectedRepresentativeProcessId = candidates[15].ProcessId;
    section.SelectedRepresentativeCreateTime = candidates[15].CreateTime;
    PhMipTickListSection(&section);
    assert(nodes.Count == MIP_MAX_PROCESS_GROUPS && assignCalls == 16 && sortCalls == 1);
    assert(nodes.Items[0] == &testGroupNodes[15] && nodesDestroyed == 1 && groupListReleases == 1);
    assert(resolvedGroups == MIP_MAX_PROCESS_GROUPS && !candidateGroups[0].WindowHandle);
    assert(testGroupNodes[15].Node.Selected && testGroupNodes[15].RepresentativeIsHung);
    assert(PhMipGetSelectedGroupNode(&section) == &testGroupNodes[15]);
    PhMipClearListSection(&section);
    assert(nodesDestroyed == 16 && groupReleases == 16 && windowQueries == MIP_MAX_PROCESS_GROUPS);

    // A legacy plugin may keep all candidates. Commands must ignore non-displayed rows.
    page.Flags = 0;
    testGroups.Count = MIP_MAX_PROCESS_GROUPS + 1;
    PhMipTickListSection(&section);
    assert(nodes.Count == 16 && sortCalls == 1 && resolvedGroups == 16);
    assert(testGroupNodes[15].Node.Selected && !PhMipGetSelectedGroupNode(&section));
    PhMipClearListSection(&section);

    // A new process reusing the selected PID must not inherit its selection.
    page.Flags = PH_MINIINFO_SECTION_VISIBLE_ONLY;
    candidates[15].CreateTime.QuadPart++;
    PhMipTickListSection(&section);
    assert(nodes.Items[0] == &testGroupNodes[15] && !PhMipGetSelectedGroupNode(&section));
    PhMipClearListSection(&section);
    assert(groupReleases == 48 && nodesDestroyed == 48);
}

static void GraphBufferCases(void)
{
    TEST_GRAPH_ROW rows[2] = { 0 };
    PH_LIST nodes = { 2, { &rows[0], &rows[1] } };
    Reset();
    TEST_GRAPHS_SECTION graphs = { PhMipWindow, &nodes, TRUE };
    TEST_GRAPH_DRAW_INFO drawInfo = { 64, 0 };
    graphSampleCalls = 0;
    for (ULONG i = 0; i < nodes.Count; i++)
    {
        rows[i].GraphState.Buffers = (TEST_GRAPH_BUFFERS){ TRUE, 128 };
        rows[i].TooltipText = &processFile;
    }
    assert(TestGraphMessage(&graphs, MiListSectionTick, NULL));
    assert(graphSampleCalls == 1);
    for (ULONG i = 0; i < nodes.Count; i++)
    {
        assert(!rows[i].GraphState.Valid && rows[i].GraphState.Buffers.AllocatedCount == 128);
        assert(rows[i].GraphState.TooltipIndex == ULONG_MAX && !rows[i].TooltipText);
        PhMipGraphsGetBuffers(&rows[i], &drawInfo, 42);
        assert(drawInfo.LineDataCount == 42 && rows[i].SampleCount == 42);
        rows[i].GraphState.Valid = TRUE;
        rows[i].TooltipText = &processFile;
    }
    // Paused repaints can narrow, then widen, without exposing unfilled samples.
    drawInfo.VisibleCount = 24;
    PhMipGraphsGetBuffers(&rows[0], &drawInfo, 100);
    assert(drawInfo.LineDataCount == 24 && rows[0].SampleCount == 42);
    drawInfo.VisibleCount = 96;
    PhMipGraphsGetBuffers(&rows[0], &drawInfo, 100);
    assert(drawInfo.LineDataCount == 42 && rows[0].SampleCount == 42);
    assert(TestGraphMessage(&graphs, MiListSectionShowing, PhMipWindow));
    deferListUpdate = TRUE;
    assert(!TestGraphMessage(&graphs, MiListSectionShowing, NULL));
    assert(graphs.Graph && !nodesStructured && rows[0].GraphState.Valid && rows[0].TooltipText);
    deferListUpdate = FALSE;
    assert(TestGraphMessage(&graphs, MiListSectionShowing, NULL));
    assert(!graphs.Graph && nodesStructured == 1 && graphSampleCalls == 1);
    for (ULONG i = 0; i < nodes.Count; i++)
        assert(!rows[i].GraphState.Valid && !rows[i].GraphState.Buffers.AllocatedCount && !rows[i].TooltipText);
}

static void RingCases(void)
{
    unsigned cases = 0;
    for (unsigned ring = 0; ring < 2; ring++)
        for (unsigned ready = 0; ready < 2; ready++)
            for (unsigned animate = 0; animate < 2; animate++)
                for (unsigned cpuChanged = 0; cpuChanged < 2; cpuChanged++)
                    for (unsigned memoryChanged = 0; memoryChanged < 2; memoryChanged++)
                    {
                        Reset();
                        PH_FBP_SAMPLE sample = { 1000 + 100 * (LONG)cpuChanged, 5000 + 100 * (LONG)memoryChanged, 0, 0, 0, (BOOLEAN)ready };
                        BOOLEAN expected = (BOOLEAN)(ready && animate && (ring ? memoryChanged : cpuChanged));
                        PhFbpConfig.Ring = ring;
                        PhpFbpUpdateValues(&sample, (BOOLEAN)animate);
                        assert(PhFbpAnimatingValues == expected && animationStarts == expected);
                        assert(PhFbpCpuTo == sample.Cpu && PhFbpMemoryTo == sample.Memory);
                        if (ring || !expected) assert(PhFbpCpuDraw == sample.Cpu);
                        if (!ring || !expected) assert(PhFbpMemoryDraw == sample.Memory);
                        cases++;
                    }
    assert(cases == 32);

    for (unsigned ring = 0; ring < 2; ring++)
    {
        Reset();
        nextRing = ring;
        testSample = (PH_FBP_SAMPLE){ 2300, 6100, 0, 0, 0, TRUE };
        PhFbpAnimatingValues = TRUE;
        PhApplyFloatingBallSettings();
        assert(PhFbpConfig.Ring == ring && sampleReads == 1 && textUpdates == 1);
        assert(PhFbpCpuDraw == 2300 && PhFbpMemoryDraw == 6100);
        assert(PhFbpCpuTo == 2300 && PhFbpMemoryTo == 6100 && !PhFbpAnimatingValues && !animationStarts);
        assert(!PhFbpRender.Valid);
    }

    Reset();
    testWindowVisible = FALSE;
    PhFbpConfig.Ring = 0;
    testSample = (PH_FBP_SAMPLE){ 2300, 6100, 0, 0, 0, TRUE };
    PhpFbpUpdateValues(&testSample, TRUE);
    assert(!PhFbpAnimatingValues && !animationStarts && PhFbpCpuDraw == 2300);
}

static void AnimationFrameCases(void)
{
    for (ULONG ring = 0; ring < 2; ring++)
    {
        Reset();
        PhMwpUpdateAutomatically = TRUE;
        PhFbpConfig.Ring = ring;
        testSample = (PH_FBP_SAMPLE){ 1800, 5800, 0, 0, 0, TRUE };
        PhpFbpUpdateValues(&testSample, TRUE);
        PhpFbpAnimateFrame();
        assert(PhFbpRender.Valid && PhFbpAnimatingValues && !animationStops);
        testTime += FBP_SAMPLE_DURATION / 2;
        PhpFbpAnimateFrame();
        assert(!PhFbpRender.Valid && PhFbpAnimatingValues && !animationStops);
        assert(PhFbpCpuDraw == (ring ? 1800 : 1700) && PhFbpMemoryDraw == (ring ? 5700 : 5800));
        testTime = PhFbpValuesStarted + FBP_SAMPLE_DURATION;
        PhpFbpAnimateFrame();
        assert(!PhFbpAnimatingValues && animationStops == 1 && PhFbpCpuDraw == 1800 && PhFbpMemoryDraw == 5800);
    }

    Reset();
    PhMwpUpdateAutomatically = FALSE;
    PhFbpMoving = PhFbpAnimatingValues = PhFbpAnimatingHover = TRUE;
    PhFbpMoveStarted = PhFbpHoverStarted = testTime;
    PhFbpMoveFrom = (POINT){ 0, 0 };
    PhFbpMoveTo = (POINT){ 80, 40 };
    PhFbpHoverDraw = PhFbpHoverFrom = 0;
    PhFbpHoverTo = 1000;
    testTime += FBP_ANIMATION_DURATION;
    PhpFbpAnimateFrame();
    assert(!PhFbpAnimatingValues && PhFbpCpuDraw == 1000 && PhFbpMemoryDraw == 5000);
    assert(!PhFbpMoving && !PhFbpAnimatingHover && PhFbpHoverDraw == 1000 && animationStops == 1);
    assert(positionCalls == 1 && panelRect.left == 80 && panelRect.top == 40 && !PhFbpRender.Valid);
}

static void InactiveSectionCases(void)
{
    TEST_SECTION_CALLBACK callbacks[] = { PhMipCpuListSectionCallback, PhMipCommitListSectionCallback,
        PhMipPhysicalListSectionCallback, PhMipIoListSectionCallback };
    TEST_LIST_SECTION lists[5] = { 0 };
    TEST_MINI_SECTION sections[5];
    PH_LIST nodes[5] = { 0 };
    Reset();
    for (unsigned i = 0; i < 5; i++)
    {
        sections[i].Context = &lists[i];
        sections[i].Flags = i < 4 ? PH_MINIINFO_SECTION_VISIBLE_ONLY : 0;
        lists[i].Section = &sections[i];
        lists[i].NodeList = &nodes[i];
        lists[i].TreeNewHandle = PhMipWindow;
        lists[i].Callback = i < 4 ? callbacks[i] : ProcessListCallback;
        lists[i].SelectedRepresentativeProcessId = (void *)(uintptr_t)(42 + i);
        lists[i].SelectedRepresentativeCreateTime.QuadPart = 1234 + i;
    }
    CurrentSection = &sections[0];
    for (unsigned i = 0; i < 4; i++) TestMiniMessage(&sections[i], MiniInfoTick, NULL, NULL);
    assert(groupCreates == 1 && nodes[0].Count == 2 && processTicks == 1);
    for (unsigned i = 1; i < 4; i++) assert(nodes[i].Count == 0);
    TestMiniMessage(&sections[4], MiniInfoTick, NULL, NULL);
    assert(groupCreates == 2 && nodes[4].Count == 2); // plugin contract remains unchanged

    CurrentSection = &sections[1];
    TestMiniMessage(&sections[0], MiniInfoSectionChanging, CurrentSection, NULL);
    assert(nodes[0].Count == 0 && nodesDestroyed == 2);
    assert(lists[0].SelectedRepresentativeProcessId == (void *)(uintptr_t)42 && lists[0].SelectedRepresentativeCreateTime.QuadPart == 1234);
    TestMiniMessage(&sections[1], MiniInfoTick, NULL, NULL);
    assert(groupCreates == 3 && nodes[1].Count == 2);

    // WM_SHOWWINDOW can precede the visibility bit change
    assert(testWindowVisible);
    TestMiniMessage(&sections[1], MiniInfoShowing, NULL, NULL);
    assert(nodes[1].Count == 0 && nodesDestroyed == 4);
    TestMiniMessage(&sections[1], MiniInfoTick, NULL, NULL);
    lists[1].SuspendUpdate = 2;
    TestMiniMessage(&sections[1], MiniInfoShowing, NULL, NULL);
    assert(nodes[1].Count == 2 && nodesDestroyed == 4);
    testWindowVisible = FALSE;
    PhMipResumeListSection(&lists[1]);
    assert(nodes[1].Count == 2 && nodesDestroyed == 4);
    PhMipResumeListSection(&lists[1]);
    assert(nodes[1].Count == 0 && groupReleases == 6);
    TestMiniMessage(&sections[1], MiniInfoTick, NULL, NULL);
    assert(nodes[1].Count == 0 && nodesDestroyed == 6 && groupCreates == 4);

    testWindowVisible = TRUE;
    TestMiniMessage(&sections[1], MiniInfoTick, NULL, NULL);
    CurrentSection = &sections[2];
    deferListUpdate = TRUE;
    TestMiniMessage(&sections[1], MiniInfoSectionChanging, CurrentSection, NULL);
    assert(nodes[1].Count == 2);
    deferListUpdate = FALSE;
    TestMiniMessage(&sections[1], MiniInfoTick, NULL, NULL);
    assert(nodes[1].Count == 0);
    lists[0].Callback = PhMipGraphsListSectionCallback;
    TestMiniMessage(&sections[0], MiniInfoTick, NULL, NULL);
    assert(graphTicks == 0); // hidden fixed graph rows are not rebuilt
    CurrentSection = &sections[0];
    TestMiniMessage(&sections[0], MiniInfoTick, NULL, NULL);
    assert(graphTicks == 1 && groupCreates == 5);
    sections[4].Flags = PH_MINIINFO_SECTION_VISIBLE_ONLY;
    TestMiniMessage(&sections[4], MiniInfoTick, NULL, NULL);
    assert(nodes[4].Count == 0 && groupCreates == 5);
    CurrentSection = &sections[4];
    TestMiniMessage(&sections[4], MiniInfoTick, NULL, NULL);
    assert(nodes[4].Count == 2 && groupCreates == 6);
    sections[4].Flags = 0;
    testWindowVisible = FALSE;
    TestMiniMessage(&sections[4], MiniInfoTick, NULL, NULL);
    assert(nodes[4].Count == 0 && groupCreates == 6 && groupListReleases == 6);
}

static void FloatingRefreshCases(void)
{
    Reset();
    PhPluginsEnabled = FALSE;
    PhMainWndHandle = NULL;
    pageNotifications = 1;
    PhMwpUpdateAutomatically = TRUE;
    PhMwpProcessProviderRegistration = (TEST_PROVIDER){ TRUE, 0 };

    // An old/default tray preference of zero must not leave a newly opened ball frozen.
    PhMipFloatingBallAnchor = NULL;
    PhMipFloatingBallRefreshAutomatically = FALSE;
    TestStartAttachment((HWND)(uintptr_t)2);
    assert(PhMipGetRefreshAutomatically());
    PhMipUpdateHandler(NULL, NULL);
    assert(automaticMiniUpdates == 1);
    PhMipRequestFreshFloatingBallSample();
    assert(PhMwpProcessProviderRegistration.Boosts == 1);

    // F6 only affects the current attachment. Tray settings must not be overwritten.
    PhMipToggleRefreshAutomatically();
    assert(!PhMipGetRefreshAutomatically() && refreshSettingWrites == 0);
    PhMipUpdateHandler(NULL, NULL);
    assert(automaticMiniUpdates == 1);
    TestStartAttachment((HWND)(uintptr_t)2);
    assert(!PhMipGetRefreshAutomatically()); // existing attachment keeps the deliberate pause
    PhMipToggleRefreshAutomatically();
    assert(PhMipGetRefreshAutomatically() && refreshSettingWrites == 0);
    assert(automaticMiniUpdates == 2 && PhMwpProcessProviderRegistration.Boosts == 2);

    // Global pause suppresses both provider notifications and immediate sampling requests.
    PhMwpUpdateAutomatically = FALSE;
    PhMwpProcessProviderRegistration.Enabled = FALSE;
    PhMipUpdateHandler(NULL, NULL);
    PhMipRequestFreshFloatingBallSample();
    PhMipToggleRefreshAutomatically();
    assert(PhMipGetRefreshAutomatically()); // The disabled local control cannot resume global sampling.
    PhMipToggleRefreshAutomatically();
    assert(automaticMiniUpdates == 2 && PhMwpProcessProviderRegistration.Boosts == 2);
    assert(PhMipGetRefreshAutomatically() && refreshSettingWrites == 0);

    // A local pause predating the global pause is retained until the panel is reopened.
    PhMwpUpdateAutomatically = TRUE;
    PhMipToggleRefreshAutomatically();
    PhMwpUpdateAutomatically = FALSE;
    assert(!PhMipGetRefreshAutomatically());
    PhMipFloatingBallAnchor = NULL;
    TestStartAttachment((HWND)(uintptr_t)2);
    assert(PhMipGetRefreshAutomatically());
    PhMipUpdateHandler(NULL, NULL);
    PhMipRequestFreshFloatingBallSample();
    assert(automaticMiniUpdates == 2 && PhMwpProcessProviderRegistration.Boosts == 2);

    // Detachment restores separate pinned/unpinned tray preferences.
    PhMipFloatingBallAnchor = NULL;
    PhMipPinned = FALSE;
    assert(!PhMipGetRefreshAutomatically());
    PhMipToggleRefreshAutomatically();
    assert(PhMipGetRefreshAutomatically() && refreshSettingValue == 2 && refreshSettingWrites == 1);
    PhMipPinned = TRUE;
    assert(!PhMipGetRefreshAutomatically());
    PhMipToggleRefreshAutomatically();
    assert(PhMipGetRefreshAutomatically() && refreshSettingValue == 3 && refreshSettingWrites == 2);
    PhMipRequestFreshFloatingBallSample();
    assert(PhMwpProcessProviderRegistration.Boosts == 2);
}

static void PauseCases(void)
{
    for (unsigned plugins = 0; plugins < 2; plugins++)
        for (unsigned network = 0; network < 2; network++)
            for (unsigned window = 0; window < 2; window++)
            {
                PhMwpUpdateAutomatically = TRUE;
                PhPluginsEnabled = (BOOLEAN)plugins;
                networkPageSelected = (BOOLEAN)network;
                PhMainWndHandle = window ? (HWND)(uintptr_t)7 : NULL;
                PhMwpProcessProviderRegistration = (TEST_PROVIDER){ TRUE, 0 };
                PhMwpServiceProviderRegistration = (TEST_PROVIDER){ TRUE, 0 };
                PhMwpNetworkProviderRegistration = (TEST_PROVIDER){ (BOOLEAN)network, 0 };
                pageNotifications = pluginNotifications = titleUpdates = manualRefreshes = manualMiniUpdates = 0;
                PhMwpSetUpdateAutomatically(TRUE);
                assert(pageNotifications == 0 && titleUpdates == 0);
                PhMwpSetUpdateAutomatically(FALSE);
                assert(!PhMwpUpdateAutomatically && !PhMwpProcessProviderRegistration.Enabled && !PhMwpServiceProviderRegistration.Enabled);
                assert(!PhMwpNetworkProviderRegistration.Enabled && PhMwpProcessProviderRegistration.Boosts == 0);
                assert(pageNotifications == 1 && pluginNotifications == plugins && titleUpdates == window);
                PhMwpSetUpdateAutomatically(FALSE);
                assert(pageNotifications == 1 && titleUpdates == window);
                for (unsigned pinned = 0; pinned < 2; pinned++)
                {
                    PhMipPinned = (BOOLEAN)pinned;
                    PhMipRefresh();
                    assert(manualRefreshes == 0 && manualMiniUpdates == 0);
                }
                PhMwpSetUpdateAutomatically(TRUE);
                assert(PhMwpUpdateAutomatically && pageNotifications == 2 && pluginNotifications == 2 * plugins && titleUpdates == 2 * window);
                assert(PhMwpProcessProviderRegistration.Boosts == 1 && PhMwpServiceProviderRegistration.Boosts == 1);
                assert(PhMwpNetworkProviderRegistration.Boosts == network);
                PhMwpSetUpdateAutomatically(TRUE);
                assert(pageNotifications == 2 && PhMwpProcessProviderRegistration.Boosts == 1);
                PhMipPinned = FALSE; PhMipRefresh();
                assert(manualRefreshes == 0 && manualMiniUpdates == 1);
                PhMipPinned = TRUE; PhMipRefresh();
                assert(manualRefreshes == 1 && manualMiniUpdates == 2);
            }
}

int main(void)
{
    TrayHoverCases();
    PinCases();
    KeyboardCases();
    RectangleCases();
    MoveCases();
    PreferredSizeCases();
    FontCases();
    RefreshCases();
    GraphBufferCases();
    RingCases();
    AnimationFrameCases();
    InactiveSectionCases();
    FloatingRefreshCases();
    PauseCases();
    puts("miniinfo captured-C logic passed: one-shot tray hover; pin lifecycle; 48 keyboard cases; 10000 geometry cases; reentrant movement; 6 font failure/recovery paths; borrowed font fallback; DPI detach; 100 graph/process refreshes; 32 ring cases; 2 settings snapshot cases");
    puts("Optimization: visible-only built-in grouping; plugin compatibility; early hidden notification; suspended/thread-mismatched cleanup; lazy rebuild; hidden animation and render-cache invalidation passed");
    puts("Graph buffers retained on tick and released on hide, CPU and memory ring interpolation and paused movement passed");
    puts("Pause: 8 plugin/network/window combinations, idempotent toggles, ordered notifications, enabled-provider resume boosts and paused manual-refresh suppression passed");
    puts("Floating refresh: default live view; local F6 and reopen; global pause suppresses sampling; tray settings preserved; detached font lifetime passed");
    puts("Panel sizing: stored size restoration across monitor/DPI changes; tiny work area clamp; drag suppression; value font detach lifetime passed");
    printf("Native assertions executed: %llu (including mock resource/lifetime checks)\n", (unsigned long long)testAssertions);
    return 0;
}
