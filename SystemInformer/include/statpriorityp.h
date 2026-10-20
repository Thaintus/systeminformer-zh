#ifndef PH_STATPRIORITYP_H
#define PH_STATPRIORITYP_H

// Display adapters only. The shared raw names and numeric priority identities
// remain unchanged; invalid/sentinel values never index either name table.
static PH_STRINGREF PhpStatisticsIoPriorityDisplay(_In_ LONG Value)
{
    PH_STRINGREF value;

    if (Value >= IoPriorityVeryLow && Value < MaxIoPriorityTypes)
        value = PhIoPriorityHintNames[Value];
    else
        PhInitializeStringRef(&value, L"N/A");

    return PhLocalizeStringRef(&value);
}

static PH_STRINGREF PhpStatisticsPagePriorityDisplay(_In_ ULONG Value)
{
    PH_STRINGREF value;

    if (Value <= MEMORY_PRIORITY_NORMAL)
        value = PhPagePriorityNames[Value];
    else
        PhInitializeStringRef(&value, L"N/A");

    return PhLocalizeStringRef(&value);
}

#endif
