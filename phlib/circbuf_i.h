/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2010-2016
 *
 */

#ifdef T

#include <templ.h>
#include <ntintsafe.h>

VOID T___(PhInitializeCircularBuffer, T)(
    _Out_ T___(PPH_CIRCULAR_BUFFER, T) Buffer,
    _In_ ULONG Size
    )
{
    SIZE_T bytes;

    // Even a zero setting needs one writable slot.
    Size = max(Size, 1);
#ifdef PH_CIRCULAR_BUFFER_POWER_OF_TWO_SIZE
    Buffer->Size = PhRoundUpToPowerOfTwo(Size);
    Buffer->SizeMinusOne = Buffer->Size - 1;
#else
    Buffer->Size = Size;
#endif

    Buffer->Count = 0;
    Buffer->Index = 0;
    if (!Buffer->Size || !NT_SUCCESS(RtlSIZETMult(Buffer->Size, sizeof(T), &bytes)))
        PhRaiseStatus(STATUS_INTEGER_OVERFLOW);
    Buffer->Data = PhAllocate(bytes);
}

VOID T___(PhDeleteCircularBuffer, T)(
    _Inout_ T___(PPH_CIRCULAR_BUFFER, T) Buffer
    )
{
    PhFree(Buffer->Data);
}

VOID T___(PhResizeCircularBuffer, T)(
    _Inout_ T___(PPH_CIRCULAR_BUFFER, T) Buffer,
    _In_ ULONG NewSize
    )
{
    T *newData;
    SIZE_T bytes;
    ULONG count;

#ifdef PH_CIRCULAR_BUFFER_POWER_OF_TWO_SIZE
    NewSize = PhRoundUpToPowerOfTwo(NewSize);
#endif

    // A zero capacity cannot be indexed, including when rounding overflows.
    if (!NewSize || NewSize == Buffer->Size)
        return;

    if (!NT_SUCCESS(RtlSIZETMult(NewSize, sizeof(T), &bytes)))
        PhRaiseStatus(STATUS_INTEGER_OVERFLOW);

    // Copy only live items, newest first.
    count = min(Buffer->Count, NewSize);
    newData = PhAllocateSafe(bytes);

    if (!newData)
        PhRaiseStatus(STATUS_NO_MEMORY);

    T___(PhCopyCircularBuffer, T)(Buffer, newData, count);
    PhFree(Buffer->Data);
    Buffer->Count = count;
    Buffer->Index = 0;
    Buffer->Data = newData;
    Buffer->Size = NewSize;
#ifdef PH_CIRCULAR_BUFFER_POWER_OF_TWO_SIZE
    Buffer->SizeMinusOne = NewSize - 1;
#endif
}

VOID T___(PhClearCircularBuffer, T)(
    _Inout_ T___(PPH_CIRCULAR_BUFFER, T) Buffer
    )
{
    Buffer->Count = 0;
    Buffer->Index = 0;
}

VOID T___(PhCopyCircularBuffer, T)(
    _Inout_ T___(PPH_CIRCULAR_BUFFER, T) Buffer,
    _Out_writes_(Count) T *Destination,
    _In_ ULONG Count
    )
{
    ULONG index;
    ULONG tailSize;

    Count = min(Count, Buffer->Count);
    if (!Count)
        return;

    index = Buffer->Index;
    tailSize = min(Count, Buffer->Size - index);
    memcpy(Destination, &Buffer->Data[index], sizeof(T) * tailSize);

    if (tailSize < Count)
        memcpy(&Destination[tailSize], Buffer->Data, sizeof(T) * (Count - tailSize));
}

#endif
