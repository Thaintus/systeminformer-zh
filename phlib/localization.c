/* User interface localization shared by the host and its plugins. */
#include <ph.h>
#include <localizationp.h>

typedef struct _PH_LOCALIZATION_ENTRY
{
    PCWSTR English;
    PCWSTR Chinese;
} PH_LOCALIZATION_ENTRY;

typedef struct _PH_LOCALIZATION_CONTEXT_ENTRY
{
    PCWSTR Context;
    PCWSTR English;
    PCWSTR Chinese;
} PH_LOCALIZATION_CONTEXT_ENTRY;

static volatile LONG PhpCurrentLanguage = PH_LANGUAGE_ENGLISH;
static const PH_LOCALIZATION_ENTRY PhpLocalizationTable[] =
{
#include "localization_table.h"
};

#define PHP_LOCALIZATION_CONTEXT_ENTRIES
static const PH_LOCALIZATION_CONTEXT_ENTRY PhpLocalizationContextTable[] =
{
#include "localization_table.h"
};
#undef PHP_LOCALIZATION_CONTEXT_ENTRIES

VOID NTAPI PhpInitializeDisplayNameCache(
    _Out_ PPHP_DISPLAY_NAME_CACHE Cache
    )
{
    PhInitializeQueuedLock(&Cache->Lock);
    Cache->OriginalName = NULL;
    Cache->DisplayName = NULL;
}

VOID NTAPI PhpUpdateDisplayNameCache(
    _Inout_ PPHP_DISPLAY_NAME_CACHE Cache,
    _In_opt_ PPH_STRING OriginalName,
    _In_opt_ PPH_STRING DisplayName
    )
{
    PPH_STRING newOriginal = OriginalName ? PhReferenceObject(OriginalName) : NULL;
    PPH_STRING newDisplay = OriginalName ? PhReferenceObject(DisplayName ? DisplayName : OriginalName) : NULL;
    PPH_STRING oldOriginal;
    PPH_STRING oldDisplay;

    PhAcquireQueuedLockExclusive(&Cache->Lock);
    oldOriginal = Cache->OriginalName;
    oldDisplay = Cache->DisplayName;
    Cache->OriginalName = newOriginal;
    Cache->DisplayName = newDisplay;
    PhReleaseQueuedLockExclusive(&Cache->Lock);

    // Release outside the cache lock; retained UI references stay alive.
    PhClearReference(&oldOriginal);
    PhClearReference(&oldDisplay);
}

VOID NTAPI PhpReferenceDisplayNameCache(
    _Inout_ PPHP_DISPLAY_NAME_CACHE Cache,
    _Out_opt_ PPH_STRING *OriginalName,
    _Out_opt_ PPH_STRING *DisplayName
    )
{
    PhAcquireQueuedLockShared(&Cache->Lock);
    if (OriginalName)
        *OriginalName = Cache->OriginalName ? PhReferenceObject(Cache->OriginalName) : NULL;
    if (DisplayName)
        *DisplayName = Cache->DisplayName ? PhReferenceObject(Cache->DisplayName) : NULL;
    PhReleaseQueuedLockShared(&Cache->Lock);
}

PPH_STRING NTAPI PhpFormatDisplayName(
    _In_reads_(Count) PPH_FORMAT Format,
    _In_ ULONG Count,
    _In_ ULONG LabelMask,
    _In_ SIZE_T InitialCapacity,
    _In_ ULONG OverrideIndex,
    _In_opt_ PCPH_STRINGREF OverrideText,
    _Out_opt_ PPH_STRING *DisplayName
    )
{
    PPH_STRING original = PhFormat(Format, Count, InitialCapacity);

    if (DisplayName)
    {
        if (PhGetCurrentLanguage() == PH_LANGUAGE_CHINESE_SIMPLIFIED)
        {
            PH_FORMAT translated[16];

            assert(Count <= RTL_NUMBER_OF(translated));
            memcpy(translated, Format, Count * sizeof(PH_FORMAT));
            for (ULONG i = 0; i < Count; i++)
            {
                if (LabelMask & (1UL << i))
                {
                    PH_STRINGREF text = { Format[i].u.String.Length, Format[i].u.String.Buffer };
                    PhInitFormatSR(&translated[i], PhLocalizeStringRef(&text));
                }
            }
            if (OverrideText && OverrideIndex < Count)
                PhInitFormatSR(&translated[OverrideIndex], *OverrideText);
            *DisplayName = PhFormat(translated, Count, InitialCapacity);
        }
        else
            *DisplayName = original ? PhReferenceObject(original) : NULL;
    }

    return original;
}

VOID NTAPI PhpInitDisplayNameLabel(
    _Inout_updates_(5) PPH_FORMAT Format,
    _Inout_ PUSHORT Count,
    _Inout_ PULONG LabelMask,
    _In_ PCWSTR Text
    )
{
    assert(*Count < 5);
    *LabelMask |= 1UL << *Count;
    PhInitFormatS(&Format[(*Count)++], Text);
}

VOID NTAPI PhInitializeLocalization(
    _In_ ULONG Language
    )
{
    PCWSTR languages;
    ULONG languageCount;

    InterlockedExchange(&PhpCurrentLanguage,
        Language == PH_LANGUAGE_CHINESE_SIMPLIFIED ? PH_LANGUAGE_CHINESE_SIMPLIFIED : PH_LANGUAGE_ENGLISH);

    // Native property sheets and common controls also load resources directly.
    // Scope their preference to this process; never change Windows/user settings.
    languages = Language == PH_LANGUAGE_CHINESE_SIMPLIFIED ? L"zh-CN\0en-US\0" : L"en-US\0";
    SetProcessPreferredUILanguages(MUI_LANGUAGE_NAME, languages, &languageCount);
    SetThreadUILanguage((LANGID)PhGetCurrentLanguage());
}

ULONG NTAPI PhGetCurrentLanguage(
    VOID
    )
{
    return (ULONG)ReadAcquire(&PhpCurrentLanguage);
}

PCWSTR NTAPI PhLocalizeString(
    _In_opt_ PCWSTR EnglishText
    )
{
    SIZE_T low = 0;
    SIZE_T high = RTL_NUMBER_OF(PhpLocalizationTable);

    if (!EnglishText || PhGetCurrentLanguage() != PH_LANGUAGE_CHINESE_SIMPLIFIED)
        return EnglishText;

    while (low < high)
    {
        SIZE_T middle = low + (high - low) / 2;
        INT comparison = wcscmp(EnglishText, PhpLocalizationTable[middle].English);

        if (comparison == 0)
            return PhpLocalizationTable[middle].Chinese;
        if (comparison < 0)
            high = middle;
        else
            low = middle + 1;
    }

    return EnglishText;
}

PCWSTR NTAPI PhLocalizeStringContext(
    _In_opt_ PCWSTR Context,
    _In_opt_ PCWSTR EnglishText
    )
{
    SIZE_T low = 0;
    SIZE_T high = RTL_NUMBER_OF(PhpLocalizationContextTable);

    if (!Context)
        return PhLocalizeString(EnglishText);
    if (!EnglishText || PhGetCurrentLanguage() != PH_LANGUAGE_CHINESE_SIMPLIFIED)
        return EnglishText;

    while (low < high)
    {
        SIZE_T middle = low + (high - low) / 2;
        INT comparison = wcscmp(Context, PhpLocalizationContextTable[middle].Context);

        if (comparison == 0)
            comparison = wcscmp(EnglishText, PhpLocalizationContextTable[middle].English);
        if (comparison == 0)
            return PhpLocalizationContextTable[middle].Chinese;
        if (comparison < 0)
            high = middle;
        else
            low = middle + 1;
    }

    return PhLocalizeString(EnglishText);
}

PH_STRINGREF NTAPI PhLocalizeStringRef(
    _In_opt_ PCPH_STRINGREF EnglishText
    )
{
    return PhLocalizeStringRefContext(NULL, EnglishText);
}

static INT PhpCompareLocalizationStringRef(
    _In_ PCPH_STRINGREF Text,
    _In_ PCWSTR Key
    )
{
    SIZE_T textLength = Text->Length / sizeof(WCHAR);
    SIZE_T keyLength = PhCountStringZ(Key);
    INT comparison = wmemcmp(Text->Buffer, Key, min(textLength, keyLength));

    if (comparison != 0)
        return comparison;
    return textLength < keyLength ? -1 : textLength > keyLength ? 1 : 0;
}

PH_STRINGREF NTAPI PhLocalizeStringRefContext(
    _In_opt_ PCWSTR Context,
    _In_opt_ PCPH_STRINGREF EnglishText
    )
{
    PH_STRINGREF result = { 0 };
    SIZE_T low;
    SIZE_T high;

    if (!EnglishText)
        return result;

    result = *EnglishText;

    if (PhGetCurrentLanguage() != PH_LANGUAGE_CHINESE_SIMPLIFIED ||
        !EnglishText->Buffer || !EnglishText->Length ||
        EnglishText->Length % sizeof(WCHAR) != 0)
        return result;

    // Compare the counted slice directly; neither hits nor misses need a copy.
    if (Context)
    {
        low = 0;
        high = RTL_NUMBER_OF(PhpLocalizationContextTable);
        while (low < high)
        {
            SIZE_T middle = low + (high - low) / 2;
            INT comparison = wcscmp(Context, PhpLocalizationContextTable[middle].Context);

            if (comparison == 0)
                comparison = PhpCompareLocalizationStringRef(EnglishText, PhpLocalizationContextTable[middle].English);
            if (comparison == 0)
            {
                PhInitializeStringRefLongHint(&result, PhpLocalizationContextTable[middle].Chinese);
                return result;
            }
            if (comparison < 0)
                high = middle;
            else
                low = middle + 1;
        }
    }

    low = 0;
    high = RTL_NUMBER_OF(PhpLocalizationTable);
    while (low < high)
    {
        SIZE_T middle = low + (high - low) / 2;
        INT comparison = PhpCompareLocalizationStringRef(EnglishText, PhpLocalizationTable[middle].English);

        if (comparison == 0)
        {
            PhInitializeStringRefLongHint(&result, PhpLocalizationTable[middle].Chinese);
            return result;
        }
        if (comparison < 0)
            high = middle;
        else
            low = middle + 1;
    }
    return result;
}
