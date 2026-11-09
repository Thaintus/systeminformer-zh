/*
 * This file is part of System Informer.
 * Exercises the calculations included by floatingball.c, without application startup.
 */

#include <windows.h>
#include <intrin.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include "../../../SystemInformer/include/floatingballlogic.h"

static unsigned long Checks;

#define CHECK(Expression) do { \
    Checks++; \
    if (!(Expression)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #Expression); \
        exit(1); \
    } \
} while (0)

static void TestRates(void)
{
    const ULONG64 maximum = ~((ULONG64)0);
    struct { ULONG64 Delta; ULONG Milliseconds; ULONG64 Expected; } cases[] = {
        { 0, 1000, 0 }, { 123, 0, 0 }, { 1, 1, 1000 },
        { 1, 1001, 0 }, { 1, 3, 333 }, { 1024, 500, 2048 },
        { 1000000, 250, 4000000 }, { 1000000, 2000, 500000 },
        { maximum, 1000, maximum }, { maximum, 1, maximum },
        { maximum, 999, maximum },
        { maximum, 2000, maximum / 2 },
        { maximum, ULONG_MAX, 4294967297000ULL },
        { maximum / 1000, 1, (maximum / 1000) * 1000 },
        { maximum / 1000 + 1, 1, maximum }
    };
    size_t index;

    for (index = 0; index < ARRAYSIZE(cases); index++)
        CHECK(PhFbpRate(cases[index].Delta, cases[index].Milliseconds) == cases[index].Expected);

#if defined(_M_X64)
    {
        ULONG64 seed = 0x514e238119a679dfULL;

        // An independent 128-bit multiply/divide oracle covers both saturation paths.
        for (index = 0; index < 100000; index++)
        {
            ULONG64 high, low, expected, delta;
            ULONG interval;

            seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
            delta = seed;
            interval = index % 2 ? (ULONG)(seed >> 32) : (ULONG)(seed % 2001);
            if (!interval)
                interval = 1;
            low = _umul128(delta, 1000, &high);
            expected = high >= interval ? maximum : _udiv128(high, low, interval, NULL);
            CHECK(PhFbpRate(delta, interval) == expected);
        }
    }
#endif
}

static void CheckDockArea(const RECT *work, LONG size, PH_FBP_EDGE edge, POINT position)
{
    POINT hidden = PhFbpDockPosition(position, size, work, edge, TRUE);
    POINT shown = PhFbpDockPosition(hidden, size, work, edge, FALSE);
    LONG visibleWidth = min(hidden.x + size, work->right) - max(hidden.x, work->left);
    LONG visibleHeight = min(hidden.y + size, work->bottom) - max(hidden.y, work->top);
    POINT center = { hidden.x + size / 2, hidden.y + size / 2 };

    CHECK(shown.x >= work->left && shown.y >= work->top);
    CHECK(shown.x + size <= work->right && shown.y + size <= work->bottom);
    CHECK(center.x >= work->left && center.x < work->right);
    CHECK(center.y >= work->top && center.y < work->bottom);
    CHECK((LONGLONG)visibleWidth * visibleHeight * 2 > (LONGLONG)size * size);
    CHECK(edge != FbpEdgeLeft || shown.x == work->left);
    CHECK(edge != FbpEdgeRight || shown.x + size == work->right);
    CHECK(edge != FbpEdgeTop || shown.y == work->top);
    CHECK(edge != FbpEdgeBottom || shown.y + size == work->bottom);
    CHECK(PhFbpNearestEdge(shown, size, work, 20) != FbpEdgeNone);
    CHECK(PhFbpDockPosition(shown, size, work, edge, TRUE).x == hidden.x);
    CHECK(PhFbpDockPosition(shown, size, work, edge, TRUE).y == hidden.y);
}

static void TestPlacement(void)
{
    // Negative coordinates, taskbars on different edges, an upper screen and a tiny work area.
    const RECT workAreas[] = {
        { 0, 0, 1920, 1040 }, { -1920, 40, 0, 1080 },
        { 1920, 0, 4480, 1400 }, { -1200, -2000, 0, 0 },
        { 40, 0, 1920, 1080 }, { -5, -7, 12, 6 }, { 0, 0, 1, 1 }
    };
    const LONG logicalSizes[] = { 64, 84, 128, 160 };
    const LONG dpis[] = { 96, 120, 144, 168, 192, 288 };
    size_t wi, si, di;
    int edge;

    for (wi = 0; wi < ARRAYSIZE(workAreas); wi++)
    {
        const RECT *work = &workAreas[wi];
        POINT positions[] = {
            { work->left - 100, work->top - 100 },
            { work->right + 100, work->bottom + 100 },
            { work->left + (work->right - work->left) / 2,
              work->top + (work->bottom - work->top) / 2 }
        };
        size_t pi;

        for (si = 0; si < ARRAYSIZE(logicalSizes); si++)
        for (di = 0; di < ARRAYSIZE(dpis); di++)
        {
            LONG desired = MulDiv(logicalSizes[si], dpis[di], 96);
            LONG size = PhFbpFitSize(desired, work);

            CHECK(size > 0 && size <= desired);
            CHECK(size <= work->right - work->left && size <= work->bottom - work->top);
            for (pi = 0; pi < ARRAYSIZE(positions); pi++)
            for (edge = FbpEdgeLeft; edge <= FbpEdgeBottom; edge++)
                CheckDockArea(work, size, (PH_FBP_EDGE)edge, positions[pi]);
        }
    }

    {
        RECT work = { -1920, 0, 0, 1080 };
        POINT point = { -1800, 300 };
        LONG size;

        // Exhaust the parity boundary used to keep more than half on the owning monitor.
        for (size = 1; size <= 512; size++)
        for (edge = FbpEdgeLeft; edge <= FbpEdgeBottom; edge++)
            CheckDockArea(&work, size, (PH_FBP_EDGE)edge, point);
    }

    {
        RECT work = { 0, 0, 1000, 800 };
        struct { POINT Position; PH_FBP_EDGE Expected; } cases[] = {
            { { 500, 400 }, FbpEdgeNone },
            { { 20, 400 }, FbpEdgeLeft }, { { 21, 400 }, FbpEdgeNone },
            { { 880, 400 }, FbpEdgeRight }, { { 879, 400 }, FbpEdgeNone },
            { { 500, 20 }, FbpEdgeTop }, { { 500, 21 }, FbpEdgeNone },
            { { 500, 680 }, FbpEdgeBottom }, { { 500, 679 }, FbpEdgeNone },
            { { -500, 400 }, FbpEdgeLeft }, { { 1200, 400 }, FbpEdgeRight },
            { { 500, -300 }, FbpEdgeTop }, { { 500, 1000 }, FbpEdgeBottom },
            { { 0, 0 }, FbpEdgeLeft }, { { 900, 700 }, FbpEdgeRight },
            { { LONG_MIN, 400 }, FbpEdgeLeft }, { { LONG_MAX, 400 }, FbpEdgeRight }
        };
        size_t index;

        for (index = 0; index < ARRAYSIZE(cases); index++)
            CHECK(PhFbpNearestEdge(cases[index].Position, 100, &work, 20) == cases[index].Expected);
    }
}

static void TestAnimation(void)
{
    const LONG endpoints[][2] = {
        { 0, 10000 }, { 10000, 0 }, { -1920, -1880 }, { -500, 500 },
        { LONG_MIN, LONG_MAX }, { LONG_MAX, LONG_MIN }, { 7, 7 }
    };
    size_t index;

    for (index = 0; index < ARRAYSIZE(endpoints); index++)
    {
        LONG from = endpoints[index][0], to = endpoints[index][1], previous = from;
        ULONG elapsed;

        CHECK(PhFbpEaseValue(from, to, 0, 180) == from);
        CHECK(PhFbpEaseValue(from, to, 180, 180) == to);
        CHECK(PhFbpEaseValue(from, to, 5000, 180) == to);
        CHECK(PhFbpEaseValue(from, to, 0, 0) == to);
        for (elapsed = 0; elapsed <= 180; elapsed++)
        {
            LONG value = PhFbpEaseValue(from, to, elapsed, 180);

            CHECK(value >= min(from, to) && value <= max(from, to));
            CHECK(from <= to ? value >= previous : value <= previous);
            previous = value;
        }
    }

    {
        // Retarget from the current rendered position, as hover and value updates do.
        LONG current = PhFbpEaseValue(-41, 0, 45, 180);

        CHECK(current > -41 && current < 0);
        CHECK(PhFbpEaseValue(current, -41, 0, 180) == current);
        CHECK(PhFbpEaseValue(current, -41, 180, 180) == -41);
        CHECK(PhFbpEaseValue(current, 0, 0, 0) == 0);
    }
}

int main(void)
{
    TestRates();
    TestPlacement();
    TestAnimation();
    printf("Floating monitor logic: %lu checks passed.\n", Checks);
    return 0;
}
