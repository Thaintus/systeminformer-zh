/* User interface localization. English source strings are the stable fallback. */
#ifndef _PH_LOCALIZATION_H
#define _PH_LOCALIZATION_H

EXTERN_C_START

#define PH_LANGUAGE_ENGLISH 0x0409
#define PH_LANGUAGE_CHINESE_SIMPLIFIED 0x0804
#define SETTING_INTERFACE_LANGUAGE L"InterfaceLanguage"

// Call during startup, before creating windows or starting plugin/provider threads.
// Changing the saved setting intentionally takes effect only in the next process.
PHLIBAPI
VOID
NTAPI
PhInitializeLocalization(
    _In_ ULONG Language
    );

PHLIBAPI
ULONG
NTAPI
PhGetCurrentLanguage(
    VOID
    );

// Returns immutable process-lifetime storage, or EnglishText on a miss.
// Use only at reviewed UI call sites, never on protocol strings or external data.
PHLIBAPI
PCWSTR
NTAPI
PhLocalizeString(
    _In_opt_ PCWSTR EnglishText
    );

// Context distinguishes abbreviated UI labels (for example disk R: vs network
// R:). An unknown context/key falls back through the ordinary English lookup.
PHLIBAPI
PCWSTR
NTAPI
PhLocalizeStringContext(
    _In_opt_ PCWSTR Context,
    _In_opt_ PCWSTR EnglishText
    );

// Supports counted/non-NUL-terminated UI text. On a miss, returns the original
// borrowed reference; on a hit, references immutable process-lifetime storage.
PHLIBAPI
PH_STRINGREF
NTAPI
PhLocalizeStringRef(
    _In_opt_ PCPH_STRINGREF EnglishText
    );

PHLIBAPI
PH_STRINGREF
NTAPI
PhLocalizeStringRefContext(
    _In_opt_ PCWSTR Context,
    _In_opt_ PCPH_STRINGREF EnglishText
    );

FORCEINLINE PH_STRINGREF NTAPI PhLocalizeStringRefContextValue(
    _In_opt_ PCWSTR Context,
    _In_ PH_STRINGREF EnglishText
    )
{
    return PhLocalizeStringRefContext(Context, &EnglishText);
}

// Value-returning SDK formatters keep their original English contract. UI
// callers can translate a borrowed result without changing its owner or model.
FORCEINLINE PH_STRINGREF NTAPI PhLocalizeStringRefValue(
    _In_ PH_STRINGREF EnglishText
    )
{
    return PhLocalizeStringRef(&EnglishText);
}

EXTERN_C_END

#endif
