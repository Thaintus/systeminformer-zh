/* Private, side-effect-free UI formatting. Not part of the plugin SDK. */
#ifndef _PH_UI_PRESENTATION_H
#define _PH_UI_PRESENTATION_H

FORCEINLINE VOID PhpAppendUiFormatV(PPH_STRING_BUILDER Builder, PCWSTR Format, va_list Arguments)
{
    PhAppendFormatStringBuilder_V(Builder, PhLocalizeString(Format), Arguments);
}

FORCEINLINE PPH_STRING PhpFormatUiCommandStatus(PCWSTR Message, NTSTATUS Status)
{
    PPH_STRING systemMessage = PhGetStatusMessage(Status, 0);
    PPH_STRING result;
    if (systemMessage)
    {
        result = PhFormatString(L"%s %s", PhLocalizeString(Message), systemMessage->Buffer);
        PhDereferenceObject(systemMessage);
    }
    else result = PhCreateString(PhLocalizeString(Message));
    return result;
}

FORCEINLINE PPH_STRING PhpFormatAlpcStateForDisplay(ULONG State,
    const PH_ACCESS_ENTRY *Flags, ULONG Count)
{
    PH_ACCESS_ENTRY displayFlags[15];
    PCWSTR type;
    PPH_STRING flags, result;
    assert(Count <= RTL_NUMBER_OF(displayFlags));
    memcpy(displayFlags, Flags, Count * sizeof(PH_ACCESS_ENTRY));
    if (PhGetCurrentLanguage() == PH_LANGUAGE_CHINESE_SIMPLIFIED)
    {
        for (ULONG i = 0; i < Count; i++)
        {
            displayFlags[i].Name = PhLocalizeStringContext(L"alpc-state", Flags[i].Name);
            displayFlags[i].ShortName = displayFlags[i].Name;
        }
    }
    switch ((State >> 1) & 3)
    {
    case 1: type = L"Server connection"; break;
    case 2: type = L"Client communication"; break;
    case 3: type = L"Server communication"; break;
    default: type = L"Unconnected"; break;
    }
    flags = PhGetAccessString(State & ~0x6UL, displayFlags, Count);
    type = PhLocalizeStringContext(L"alpc-state", type);
    result = flags->Length ? PhFormatString(L"0x%08lX (%s, %s)", State, type, flags->Buffer) :
        PhFormatString(L"0x%08lX (%s)", State, type);
    PhDereferenceObject(flags);
    return result;
}
#endif
