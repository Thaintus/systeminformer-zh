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

#ifdef __cplusplus
extern "C" {
#endif

typedef struct T___(_PH_CIRCULAR_BUFFER, T)
{
    ULONG Size;
#ifdef PH_CIRCULAR_BUFFER_POWER_OF_TWO_SIZE
    ULONG SizeMinusOne;
#endif
    ULONG Count;
    LONG Index;
    T *Data;
} T___(PH_CIRCULAR_BUFFER, T), *T___(PPH_CIRCULAR_BUFFER, T);

PHLIBAPI
VOID
NTAPI
T___(PhInitializeCircularBuffer, T)(
    _Out_ T___(PPH_CIRCULAR_BUFFER, T) Buffer,
    _In_ ULONG Size
    );

PHLIBAPI
VOID
NTAPI
T___(PhDeleteCircularBuffer, T)(
    _Inout_ T___(PPH_CIRCULAR_BUFFER, T) Buffer
    );

PHLIBAPI
VOID
NTAPI
T___(PhResizeCircularBuffer, T)(
    _Inout_ T___(PPH_CIRCULAR_BUFFER, T) Buffer,
    _In_ ULONG NewSize
    );

PHLIBAPI
VOID
NTAPI
T___(PhClearCircularBuffer, T)(
    _Inout_ T___(PPH_CIRCULAR_BUFFER, T) Buffer
    );

PHLIBAPI
VOID
NTAPI
T___(PhCopyCircularBuffer, T)(
    _Inout_ T___(PPH_CIRCULAR_BUFFER, T) Buffer,
    _Out_writes_(Count) T *Destination,
    _In_ ULONG Count
    );

FORCEINLINE T T___(PhGetItemCircularBuffer, T)(
    _In_ T___(PPH_CIRCULAR_BUFFER, T) Buffer,
    _In_ LONG Index
    )
{
#ifdef PH_CIRCULAR_BUFFER_POWER_OF_TWO_SIZE
    return Buffer->Data[(Buffer->Index + Index) & Buffer->SizeMinusOne];
#else
    ULONG size;

    size = Buffer->Size;
    // Modulo is dividend-based.
    return Buffer->Data[(((Buffer->Index + Index) % size) + size) % size];
#endif
}

FORCEINLINE VOID T___(PhSetItemCircularBuffer, T)(
    _Inout_ T___(PPH_CIRCULAR_BUFFER, T) Buffer,
    _In_ LONG Index,
    _In_ T Value
    )
{
#ifdef PH_CIRCULAR_BUFFER_POWER_OF_TWO_SIZE
    Buffer->Data[(Buffer->Index + Index) & Buffer->SizeMinusOne] = Value;
#else
    ULONG size;

    size = Buffer->Size;
    Buffer->Data[(((Buffer->Index + Index) % size) + size) % size] = Value;
#endif
}

FORCEINLINE VOID T___(PhAddItemCircularBuffer, T)(
    _Inout_ T___(PPH_CIRCULAR_BUFFER, T) Buffer,
    _In_ T Value
    )
{
#ifdef PH_CIRCULAR_BUFFER_POWER_OF_TWO_SIZE
    Buffer->Data[Buffer->Index = ((Buffer->Index - 1) & Buffer->SizeMinusOne)] = Value;
#else
    LONG size;

    size = (LONG)Buffer->Size;
    // Index can be -1 here (when Index is 0), so use a signed size to keep the
    // modulo signed; otherwise the operands are promoted to unsigned and the wrap-around
    // (((x % size) + size) % size) correction produces the wrong index. (dmex)
    Buffer->Data[Buffer->Index = (((Buffer->Index - 1) % size) + size) % size] = Value;
#endif

    if (Buffer->Count < Buffer->Size)
        Buffer->Count++;
}

FORCEINLINE T T___(PhAddItemCircularBuffer2, T)(
    _Inout_ T___(PPH_CIRCULAR_BUFFER, T) Buffer,
    _In_ T Value
    )
{
    LONG index;
    T oldValue;

#ifdef PH_CIRCULAR_BUFFER_POWER_OF_TWO_SIZE
    index = ((Buffer->Index - 1) & Buffer->SizeMinusOne);
#else
    LONG size;

    size = (LONG)Buffer->Size;
    // Index can be -1 here (when Index is 0), so use a signed size to keep the
    // modulo signed; otherwise the operands are promoted to unsigned and the wrap-around
    // (((x % size) + size) % size) correction produces the wrong index. (dmex)
    index = (((Buffer->Index - 1) % size) + size) % size;
#endif

    Buffer->Index = index;
    // Unused slots may be uninitialized or still contain a value from before Clear.
    oldValue = Buffer->Count == Buffer->Size ? Buffer->Data[index] : (T)0;
    Buffer->Data[index] = Value;

    if (Buffer->Count < Buffer->Size)
        Buffer->Count++;

    return oldValue;
}

#ifdef PH_CIRCULAR_BUFFER_POWER_OF_TWO_SIZE
// Single-writer histories only. Use the same zero array for initialization,
// updates and the ownership check at teardown. Never resize a shared history.
FORCEINLINE VOID T___(PhInitializeZeroHistory, T)(
    _Out_ T___(PPH_CIRCULAR_BUFFER, T) Buffer,
    _In_ ULONG Size,
    _In_reads_(ZeroCount) T *ZeroData,
    _In_ ULONG ZeroCount
    )
{
    if (!Size || Size > ZeroCount || (Size & (Size - 1)))
    {
        T___(PhInitializeCircularBuffer, T)(Buffer, Size);
        return;
    }

    Buffer->Size = Size;
    Buffer->SizeMinusOne = Size - 1;
    Buffer->Count = 0;
    Buffer->Index = 0;
    Buffer->Data = ZeroData;
}

FORCEINLINE T T___(PhAddZeroHistorySample, T)(
    _Inout_ T___(PPH_CIRCULAR_BUFFER, T) Buffer,
    _In_ T Value,
    _In_ T *ZeroData
    )
{
    if (Buffer->Data == ZeroData)
    {
        T___(PH_CIRCULAR_BUFFER, T) storage;

        if (Value == (T)0)
        {
            Buffer->Index = (Buffer->Index - 1) & Buffer->SizeMinusOne;
            if (Buffer->Count < Buffer->Size)
                Buffer->Count++;
            return (T)0;
        }

        // Preserve the index and all preceding zero samples, including after wrap.
        // Readers may still be using ZeroData, which has static lifetime.
        T___(PhInitializeCircularBuffer, T)(&storage, Buffer->Size);
        if (Buffer->Count)
            memset(storage.Data + (Buffer->Size - Buffer->Count), 0, sizeof(T) * Buffer->Count);
        InterlockedExchangePointer((PVOID volatile *)&Buffer->Data, storage.Data);
    }

    return T___(PhAddItemCircularBuffer2, T)(Buffer, Value);
}
#endif

#ifdef __cplusplus
}
#endif

#endif
