/*
 * This file is part of System Informer.
 *
 * Shared placement and sampling calculations. The native regression tests use
 * these same functions without creating windows or starting the application.
 */

#ifndef PH_FLOATINGBALLLOGIC_H
#define PH_FLOATINGBALLLOGIC_H

typedef enum _PH_FBP_EDGE
{
    FbpEdgeNone,
    FbpEdgeLeft,
    FbpEdgeRight,
    FbpEdgeTop,
    FbpEdgeBottom
} PH_FBP_EDGE;

FORCEINLINE LONG PhFbpFitSize(_In_ LONG DesiredSize, _In_ const RECT *WorkArea)
{
    return max(min(DesiredSize,
        min(WorkArea->right - WorkArea->left, WorkArea->bottom - WorkArea->top)), 1);
}

FORCEINLINE POINT PhFbpClampPosition(_In_ POINT Position, _In_ LONG Size, _In_ const RECT *WorkArea)
{
    Position.x = max(WorkArea->left, min(Position.x, WorkArea->right - Size));
    Position.y = max(WorkArea->top, min(Position.y, WorkArea->bottom - Size));
    return Position;
}

FORCEINLINE POINT PhFbpDockPosition(
    _In_ POINT Position,
    _In_ LONG Size,
    _In_ const RECT *WorkArea,
    _In_ PH_FBP_EDGE Edge,
    _In_ BOOLEAN Hidden
    )
{
    // Retain a majority on the owning monitor even when its neighbor has another DPI.
    LONG offset = Hidden ? (Size - 1) / 2 : 0;

    Position = PhFbpClampPosition(Position, Size, WorkArea);
    switch (Edge)
    {
    case FbpEdgeLeft: Position.x = WorkArea->left - offset; break;
    case FbpEdgeRight: Position.x = WorkArea->right - Size + offset; break;
    case FbpEdgeTop: Position.y = WorkArea->top - offset; break;
    case FbpEdgeBottom: Position.y = WorkArea->bottom - Size + offset; break;
    }
    return Position;
}

FORCEINLINE PH_FBP_EDGE PhFbpNearestEdge(
    _In_ POINT Position,
    _In_ LONG Size,
    _In_ const RECT *WorkArea,
    _In_ LONG Threshold
    )
{
    LONGLONG distance;
    LONGLONG nearest = (LONGLONG)Threshold + 1;
    PH_FBP_EDGE edge = FbpEdgeNone;

    // Distances beyond an edge are zero so releasing an off-screen drag still docks.
    distance = max((LONGLONG)Position.x - WorkArea->left, 0);
    if (distance < nearest) { nearest = distance; edge = FbpEdgeLeft; }
    distance = max((LONGLONG)WorkArea->right - Position.x - Size, 0);
    if (distance < nearest) { nearest = distance; edge = FbpEdgeRight; }
    distance = max((LONGLONG)Position.y - WorkArea->top, 0);
    if (distance < nearest) { nearest = distance; edge = FbpEdgeTop; }
    distance = max((LONGLONG)WorkArea->bottom - Position.y - Size, 0);
    if (distance < nearest) { edge = FbpEdgeBottom; }
    return edge;
}

FORCEINLINE LONG PhFbpEaseValue(
    _In_ LONG From,
    _In_ LONG To,
    _In_ ULONGLONG Elapsed,
    _In_ ULONG Duration
    )
{
    DOUBLE progress;

    if (!Duration || Elapsed >= Duration)
        return To;
    progress = (DOUBLE)Elapsed / Duration;
    progress = 1.0 - (1.0 - progress) * (1.0 - progress) * (1.0 - progress);
    // Convert before subtraction so distant coordinates cannot overflow a LONG.
    return (LONG)((DOUBLE)From + ((DOUBLE)To - (DOUBLE)From) * progress);
}

FORCEINLINE ULONG64 PhFbpRate(_In_ ULONG64 Delta, _In_ ULONG Milliseconds)
{
    ULONG64 whole, remainder, base;
    const ULONG64 maximum = ~((ULONG64)0);

    if (!Milliseconds)
        return 0;
    whole = Delta / Milliseconds;
    remainder = (Delta % Milliseconds) * 1000 / Milliseconds;
    if (whole > maximum / 1000)
        return maximum;
    base = whole * 1000;
    return base > maximum - remainder ? maximum : base + remainder;
}

#endif
