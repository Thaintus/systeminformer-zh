/* Private UI presentation storage; excluded from the generated plugin SDK. */
#ifndef _PH_LOCALIZATIONP_H
#define _PH_LOCALIZATIONP_H

#include <queuedlock.h>

typedef struct _PHP_DISPLAY_NAME_CACHE
{
    PH_QUEUED_LOCK Lock;
    PPH_STRING OriginalName;
    PPH_STRING DisplayName;
} PHP_DISPLAY_NAME_CACHE, *PPHP_DISPLAY_NAME_CACHE;

VOID NTAPI PhpInitializeDisplayNameCache(_Out_ PPHP_DISPLAY_NAME_CACHE Cache);
VOID NTAPI PhpUpdateDisplayNameCache(_Inout_ PPHP_DISPLAY_NAME_CACHE Cache,
    _In_opt_ PPH_STRING OriginalName, _In_opt_ PPH_STRING DisplayName);
VOID NTAPI PhpReferenceDisplayNameCache(_Inout_ PPHP_DISPLAY_NAME_CACHE Cache,
    _Out_opt_ PPH_STRING *OriginalName, _Out_opt_ PPH_STRING *DisplayName);

// LabelMask marks only controlled literals; every unmarked captured data slot
// keeps its original bytes. OverrideIndex optionally supplies a paired client
// name captured by the same query (ULONG_MAX means there is no override).
PPH_STRING NTAPI PhpFormatDisplayName(_In_reads_(Count) PPH_FORMAT Format,
    _In_ ULONG Count, _In_ ULONG LabelMask, _In_ SIZE_T InitialCapacity,
    _In_ ULONG OverrideIndex, _In_opt_ PCPH_STRINGREF OverrideText,
    _Out_opt_ PPH_STRING *DisplayName);

VOID NTAPI PhpInitDisplayNameLabel(_Inout_updates_(5) PPH_FORMAT Format,
    _Inout_ PUSHORT Count, _Inout_ PULONG LabelMask, _In_ PCWSTR Text);

#endif
