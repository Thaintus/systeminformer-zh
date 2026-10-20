#ifndef PH_SYSINFOPANELP_H
#define PH_SYSINFOPANELP_H

// Private layout helper shared by the system-information window and its GDI
// regression. The caller selects the actual subtitle font into DeviceContext.
static LONG PhpMeasureSysInfoIoPanelWidth(
    _In_ HDC DeviceContext,
    _In_ LONG MinimumWidth,
    _In_ LONG HorizontalPadding
    )
{
    ULONGLONG probes[14] = { MAXULONGLONG, 18438888888888888888ULL };
    ULONG count = 2;
    LONG width = MinimumWidth;
    PCWSTR prefixes[] =
    {
        PhLocalizeStringContext(L"disk", L"R+O: "),
        PhLocalizeStringContext(L"disk", L"W: ")
    };

    // Cover every unit transition, a wide-digit fractional value in each unit,
    // and the largest counter. PhFormat applies the current unit cap and locale,
    // exactly as the live I/O subtitle does; no counters or settings are changed.
    for (ULONG rank = 1; rank <= 6; rank++)
    {
        ULONGLONG unit = 1ULL << ((rank - 1) * 10);
        // format_i.h promotes at 1000, then divides by 1024. The longest
        // still-unpromoted fractional value is therefore 999.5, not 1023.5.
        ULONGLONG boundary = unit * 1000;
        probes[count++] = boundary - max(unit >> 1, 1ULL);
        probes[count++] = unit * 888 + (unit >> 1);
    }

    for (ULONG prefix = 0; prefix < RTL_NUMBER_OF(prefixes); prefix++)
    {
        for (ULONG index = 0; index < count; index++)
        {
            PH_FORMAT format[2];
            PPH_STRING text;
            SIZE extent;

            PhInitFormatS(&format[0], prefixes[prefix]);
            PhInitFormatSizeWithPrecision(&format[1], probes[index], 1);
            text = PhFormat(format, RTL_NUMBER_OF(format), 64);

            if (GetTextExtentPoint32W(DeviceContext, text->Buffer,
                (int)(text->Length / sizeof(WCHAR)), &extent))
            {
                width = max(width, extent.cx + HorizontalPadding);
            }

            PhDereferenceObject(text);
        }
    }

    return width;
}

#endif
