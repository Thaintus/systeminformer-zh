/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     dmex    2012-2026
 *     jxy-s   2023-2024
 *
 */

#include <ph.h>
#include <searchbox.h>
#include <searchmatch.h>
#include <guisup.h>
#include <settings.h>
#include <vssym32.h>
#include <emenu.h>
#include <thirdparty.h>
#include <uxtheme.h>

typedef struct _PH_SEARCHCONTROL_BUTTON
{
    BOOLEAN Active;
    BOOLEAN Error;
    ULONG ImageIndex;
    ULONG ActiveImageIndex;
} PH_SEARCHCONTROL_BUTTON, *PPH_SEARCHCONTROL_BUTTON;

typedef enum _PH_SEARCH_COMMAND
{
    SearchUndo = 1,
    SearchCut,
    SearchCopy,
    SearchPaste,
    SearchDelete,
    SearchSelectAll,
    SearchCase,
    SearchFuzzy,
    SearchRegex,
    SearchNegate,
    SearchClear
} PH_SEARCH_COMMAND;

typedef struct _PH_SEARCHCONTROL_CONTEXT
{
    union
    {
        ULONG Flags;
        struct
        {
            ULONG Hot : 1;
            ULONG HotTrack : 1;
            ULONG WindowFocus : 1;
            ULONG HighContrast : 1;
            ULONG Spare : 28;
        };
    };

    HWND ParentWindowHandle;
    HWND PreviousFocusWindowHandle;
    LONG WindowDpi;

    PCWSTR RegexSetting;
    PCWSTR CaseSetting;
    PCWSTR FuzzySetting;

    PVOID ImageBaseAddress;
    PCWSTR SearchButtonResource;
    PCWSTR SearchButtonActiveResource;
    PCWSTR RegexButtonResource;
    PCWSTR CaseButtonResource;

    PH_SEARCHCONTROL_BUTTON SearchButton;
    PH_SEARCHCONTROL_BUTTON RegexButton;
    PH_SEARCHCONTROL_BUTTON CaseButton;
    PH_SEARCHCONTROL_BUTTON FuzzyButton;
    PH_SEARCHCONTROL_BUTTON NegateButton;
    PH_SEARCHCONTROL_BUTTON ModesButton;
    PPH_SEARCHCONTROL_BUTTON HotButton;
    PPH_SEARCHCONTROL_BUTTON PressedButton;
    ULONG ButtonCount;

    LONG ButtonWidth;
    LONG BorderSize;
    LONG ImageWidth;
    LONG ImageHeight;
    WNDPROC DefaultWindowProc;
    HFONT WindowFont;
    HFONT NegateFont;
    LONG NegateGlyphOffsetY;
    HIMAGELIST ImageListHandle;
    PPH_STRING CueBannerText;
    HWND TooltipHandle;

    HBRUSH WindowBrush;
    HBRUSH DcBrush;

    COLORREF WindowBorderOuterColor;
    COLORREF WindowBorderInnerColor;
    COLORREF WindowBackgroundColor;
    COLORREF FrameDefaultColor;
    COLORREF ButtonPushedColor;
    COLORREF ButtonHotActiveColor;
    COLORREF ButtonHotColor;
    COLORREF ButtonErrorColor;
    COLORREF ButtonActiveColor;
    COLORREF ButtonDefaultColor;
    COLORREF FrameHotColor;
    COLORREF CueBannerTextColor;
    COLORREF CueBannerBackgroundColor;

    PPH_SEARCHCONTROL_CALLBACK Callback;
    PVOID CallbackContext;

    PH_SEARCH_MATCH_STATE Match;
} PH_SEARCHCONTROL_CONTEXT, *PPH_SEARCHCONTROL_CONTEXT;

/**
 * Selects the appropriate color based on whether theme support is enabled.
 *
 * \param ThemeColor The color to use when a theme is active.
 * \param ClassicColor The color to use when no theme is active.
 * \return The selected color.
 */
COLORREF PhSearchControlSelectColor(
    _In_ COLORREF ThemeColor,
    _In_ COLORREF ClassicColor
    )
{
    return PhEnableThemeSupport ? ThemeColor : ClassicColor;
}

/**
 * Initializes the colors used by the search control.
 *
 * \param Context The search control context.
 */
VOID PhSearchControlInitializeColors(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context
    )
{
    const PH_WINDOW_THEME_PALETTE *palette = PhGetWindowThemePalette();
    HIGHCONTRAST contrast = { sizeof(HIGHCONTRAST) };
    BOOLEAN highContrast = SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON);
    COLORREF errorColor = highContrast ? GetSysColor(COLOR_HIGHLIGHT) :
        (PhGetColorBrightness(palette->EditColor) < 128 ? RGB(100, 28, 30) : RGB(255, 215, 217));

    Context->HighContrast = highContrast;

    // Use the active palette for light, dark and custom themes. Enabling theme
    // support does not imply that the search field should use a dark background.
    Context->DcBrush = PhStockDcBrush;
    Context->WindowBrush = GetSysColorBrush(COLOR_WINDOW);

    Context->WindowBorderOuterColor = PhSearchControlSelectColor(palette->Background2Color, GetSysColor(COLOR_BTNFACE));
    Context->WindowBorderInnerColor = PhSearchControlSelectColor(palette->EditColor, GetSysColor(COLOR_WINDOW));
    Context->WindowBackgroundColor = PhSearchControlSelectColor(palette->EditColor, GetSysColor(COLOR_WINDOW));
    Context->FrameDefaultColor = PhSearchControlSelectColor(palette->EditNormalBorderColor, GetSysColor(COLOR_WINDOWFRAME));
    Context->ButtonPushedColor = PhSearchControlSelectColor(palette->PressedColor, RGB(153, 209, 255));
    Context->ButtonHotActiveColor = PhSearchControlSelectColor(palette->Highlight2Color, RGB(133, 199, 255));
    Context->ButtonHotColor = PhSearchControlSelectColor(palette->HighlightColor, RGB(205, 232, 255));
    Context->ButtonErrorColor = PhSearchControlSelectColor(errorColor, RGB(255, 155, 155));
    Context->ButtonActiveColor = PhSearchControlSelectColor(palette->Highlight2Color, RGB(123, 189, 255));
    Context->ButtonDefaultColor = PhSearchControlSelectColor(palette->EditColor, GetSysColor(COLOR_WINDOW));
    Context->FrameHotColor = PhSearchControlSelectColor(palette->FocusBorderColor, GetSysColor(COLOR_HOTLIGHT));
    Context->CueBannerTextColor = PhSearchControlSelectColor(palette->DisabledTextColor, GetSysColor(COLOR_GRAYTEXT));
    Context->CueBannerBackgroundColor = PhSearchControlSelectColor(palette->EditColor, GetSysColor(COLOR_WINDOW));

    if (highContrast)
    {
        Context->FrameHotColor = GetSysColor(COLOR_HIGHLIGHT);
        Context->FrameDefaultColor = GetSysColor(COLOR_WINDOWTEXT);
        Context->ButtonHotColor = Context->ButtonHotActiveColor = Context->ButtonPushedColor =
            Context->ButtonActiveColor = Context->ButtonErrorColor = GetSysColor(COLOR_HIGHLIGHT);
        Context->ButtonDefaultColor = Context->CueBannerBackgroundColor = GetSysColor(COLOR_WINDOW);
        Context->CueBannerTextColor = GetSysColor(COLOR_WINDOWTEXT);
    }
}

/**
 * Measures how far a centered text label must move vertically for its ink to be centered.
 *
 * \param Hdc A device context compatible with the search window.
 * \param Font The font the label is drawn with.
 * \param Text The label.
 * \return The offset to add to the label rectangle, in pixels.
 * \remarks The label is rendered and scanned rather than measured from font metrics, because
 * GDI font linking can draw the glyph from a different font than the one selected.
 */
static LONG PhpSearchControlGlyphOffsetY(
    _In_ HDC Hdc,
    _In_ HFONT Font,
    _In_ PCWSTR Text
    )
{
    LONG offset = 0;
    HDC memoryDc;
    HBITMAP bitmap;
    HBITMAP oldBitmap;
    HFONT oldFont;
    BITMAPINFO bitmapInfo;
    PVOID bitsBuffer;
    PULONG bits;
    TEXTMETRIC textMetrics;
    RECT rect;
    LONG width;
    LONG height;
    LONG top = LONG_MAX;
    LONG bottom = LONG_MIN;

    if (!(memoryDc = CreateCompatibleDC(Hdc)))
        return 0;

    oldFont = SelectFont(memoryDc, Font);

    if (!GetTextMetrics(memoryDc, &textMetrics))
        goto CleanupExit;

    width = textMetrics.tmMaxCharWidth * 2;
    height = textMetrics.tmHeight * 2;

    memset(&bitmapInfo, 0, sizeof(BITMAPINFO));
    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = width;
    bitmapInfo.bmiHeader.biHeight = -height;
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    if (!(bitmap = CreateDIBSection(memoryDc, &bitmapInfo, DIB_RGB_COLORS, &bitsBuffer, NULL, 0)))
        goto CleanupExit;

    bits = bitsBuffer;

    oldBitmap = SelectBitmap(memoryDc, bitmap);
    memset(bits, 0, (SIZE_T)width * height * sizeof(ULONG));
    SetBkMode(memoryDc, TRANSPARENT);
    SetTextColor(memoryDc, RGB(255, 255, 255));

    SetRect(&rect, 0, 0, width, height);
    DrawText(memoryDc, Text, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
    GdiFlush();

    for (LONG y = 0; y < height; y++)
    {
        for (LONG x = 0; x < width; x++)
        {
            if (bits[y * width + x] & 0xffffff)
            {
                top = __min(top, y);
                bottom = __max(bottom, y);
                break;
            }
        }
    }

    if (top <= bottom)
        offset = height / 2 - (top + bottom + 1) / 2;

    SelectBitmap(memoryDc, oldBitmap);
    DeleteBitmap(bitmap);

CleanupExit:
    SelectFont(memoryDc, oldFont);
    DeleteDC(memoryDc);

    return offset;
}

/**
 * Initializes the font used by the search control.
 *
 * \param Context The search control context.
 * \param WindowHandle A handle to the search window.
 */
VOID PhSearchControlInitializeFont(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ HWND WindowHandle
    )
{
    HFONT previous = Context->WindowFont;
    HFONT font = PhCreateFontHandle(PH_UI_FONT_NAME, 9, FW_NORMAL, DEFAULT_PITCH, Context->WindowDpi);

    if (!font)
        return;

    Context->WindowFont = font;
    SetWindowFont(WindowHandle, font, FALSE);
    if (previous)
        DeleteFont(previous);

    if (Context->NegateFont)
    {
        DeleteFont(Context->NegateFont);
        Context->NegateFont = NULL;
    }

    Context->NegateGlyphOffsetY = 0;

    // The not-equal glyph is much narrower than the two-letter labels, so it gets a larger font
    // sized to roughly the width of "Aa". DT_VCENTER centers the font's line box, and this glyph
    // sits low in it, so also measure its ink to center it on the button like the icons.
    {
        LONG negateSize = 10;
        HDC hdc;

        if (hdc = GetDC(WindowHandle))
        {
            HFONT oldFont;
            SIZE labelSize;
            SIZE glyphSize;

            oldFont = SelectFont(hdc, Context->WindowFont);

            if (GetTextExtentPoint32(hdc, L"Aa", 2, &labelSize) &&
                GetTextExtentPoint32(hdc, L"\x2260", 1, &glyphSize) &&
                glyphSize.cx > 0)
            {
                negateSize = MulDiv(9, labelSize.cx, glyphSize.cx);
                negateSize = __min(__max(negateSize, 10), 16);
            }

            Context->NegateFont = PhCreateCommonFont(negateSize, FW_MEDIUM, NULL, Context->WindowDpi);

            if (Context->NegateFont)
                Context->NegateGlyphOffsetY = PhpSearchControlGlyphOffsetY(hdc, Context->NegateFont, L"\x2260");

            SelectFont(hdc, oldFont);
            ReleaseDC(WindowHandle, hdc);
        }
    }
}

/**
 * Initializes the theme parameters for the search control.
 *
 * \param Context The search control context.
 * \param WindowHandle A handle to the search window.
 */
VOID PhSearchControlInitializeTheme(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ HWND WindowHandle
    )
{
    LONG borderSize;

    borderSize = PhGetSystemMetrics(SM_CXBORDER, Context->WindowDpi);

    Context->ButtonWidth = PhScaleToDisplay(24, Context->WindowDpi);
    Context->BorderSize = borderSize;
    PhSearchControlInitializeColors(Context);

    if (PhIsThemeActive())
    {
        HTHEME themeHandle;

        if (themeHandle = PhOpenThemeData(WindowHandle, VSCLASS_EDIT, Context->WindowDpi))
        {
            if (PhGetThemeInt(themeHandle, 0, 0, TMT_BORDERSIZE, &borderSize))
            {
                Context->BorderSize = borderSize;
            }

            PhCloseThemeData(themeHandle);
        }
    }
}

// The PNG resources do not change with the color scheme. Reuse their decoded
// images between theme notifications and reload only when the pixel size changes.
static VOID PhSearchControlInitializeImages(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context
    )
{
    LONG width = PhScaleToDisplay(18, Context->WindowDpi);
    LONG height = width;
    PCWSTR resources[] =
    {
        Context->SearchButtonResource,
        Context->SearchButtonActiveResource,
        Context->RegexButtonResource,
        Context->CaseButtonResource
    };
    PULONG indices[] =
    {
        &Context->SearchButton.ImageIndex,
        &Context->SearchButton.ActiveImageIndex,
        &Context->RegexButton.ImageIndex,
        &Context->CaseButton.ImageIndex
    };

    if (Context->ImageListHandle && Context->ImageWidth == width && Context->ImageHeight == height)
        return;

    Context->ImageWidth = width;
    Context->ImageHeight = height;
    Context->RegexButton.ActiveImageIndex = ULONG_MAX;
    Context->CaseButton.ActiveImageIndex = ULONG_MAX;
    Context->FuzzyButton.ImageIndex = ULONG_MAX;
    Context->FuzzyButton.ActiveImageIndex = ULONG_MAX;
    Context->NegateButton.ImageIndex = ULONG_MAX;
    Context->NegateButton.ActiveImageIndex = ULONG_MAX;

    if (Context->ImageListHandle)
        PhImageListDestroy(Context->ImageListHandle);

    Context->ImageListHandle = PhImageListCreate(width, height, ILC_MASK | ILC_COLOR32, RTL_NUMBER_OF(resources), 0);
    if (Context->ImageListHandle)
        PhImageListSetImageCount(Context->ImageListHandle, RTL_NUMBER_OF(resources));

    for (ULONG i = 0; i < RTL_NUMBER_OF(resources); i++)
    {
        HBITMAP bitmap;

        *indices[i] = ULONG_MAX;
        if (!Context->ImageListHandle || !resources[i])
            continue;

        bitmap = PhLoadImageFormatFromResource(Context->ImageBaseAddress, resources[i], L"PNG", PH_IMAGE_FORMAT_TYPE_PNG, width, height);
        if (bitmap)
        {
            if (PhImageListReplace(Context->ImageListHandle, i, bitmap, NULL))
                *indices[i] = i;
            DeleteBitmap(bitmap);
        }
    }
}

// Numbered from the right edge. The same slots drive painting, hit testing
// and tooltips. Keep room for the query even in narrow property pages.
static PPH_SEARCHCONTROL_BUTTON PhpSearchButtonAt(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ ULONG Slot
    )
{
    switch (Slot)
    {
    case 0: return &Context->SearchButton;
    case 1: return Context->ButtonCount == 2 ? &Context->ModesButton : &Context->RegexButton;
    case 2: return &Context->FuzzyButton;
    case 3: return &Context->CaseButton;
    default: return &Context->NegateButton;
    }
}

static RECT PhpSearchButtonRect(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ const RECT *WindowRect,
    _In_ ULONG Slot
    )
{
    RECT rect = *WindowRect;

    PhInflateRect(&rect, -Context->BorderSize - 1, -Context->BorderSize - 1);
    rect.right -= (LONG)Slot * Context->ButtonWidth;
    rect.left = rect.right - Context->ButtonWidth;
    return rect;
}

static PPH_SEARCHCONTROL_BUTTON PhpSearchHitTest(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ const RECT *WindowRect,
    _In_ PPOINT Point,
    _Out_opt_ PRECT ButtonRect
    )
{
    for (ULONG i = 0; i < Context->ButtonCount; i++)
    {
        RECT rect = PhpSearchButtonRect(Context, WindowRect, i);

        if (PhPtInRect(&rect, Point))
        {
            if (ButtonRect)
                *ButtonRect = rect;
            return PhpSearchButtonAt(Context, i);
        }
    }

    return NULL;
}

/**
 * Creates or updates a tooltip for the search control.
 *
 * \param Context The search control context.
 * \param ParentWindow A handle to the parent window of the tooltip.
 * \param TooltipRect The bounding rectangle of the tooltip.
 * \param TooltipText The text to display in the tooltip.
 */
VOID PhSearchControlCreateTooltip(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ HWND ParentWindow,
    _In_ PRECT TooltipRect,
    _In_ PCWSTR TooltipText
    )
{
    TOOLINFO toolInfo;

    if (GetCapture() == ParentWindow)
        return;

    MapWindowRect(HWND_DESKTOP, ParentWindow, TooltipRect);
    PhInflateRect(TooltipRect, -1, -1);

    if (!Context->TooltipHandle)
    {
        Context->TooltipHandle = PhCreateWindowEx(
            TOOLTIPS_CLASS,
            NULL,
            WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX | TTS_NOANIMATE | TTS_NOFADE,
            WS_EX_TOPMOST | WS_EX_TRANSPARENT,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            NULL,
            NULL,
            NULL,
            NULL
            );

        SetWindowPos(
            Context->TooltipHandle,
            HWND_TOPMOST,
            0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER
            );

        memset(&toolInfo, 0, sizeof(TOOLINFO));
        toolInfo.cbSize = sizeof(TOOLINFO);
        toolInfo.uFlags = TTF_TRANSPARENT | TTF_SUBCLASS;
        toolInfo.hwnd = ParentWindow;
        toolInfo.uId = 1;
        toolInfo.lpszText = (PWSTR)TooltipText;
        toolInfo.rect = *TooltipRect;
        SendMessage(Context->TooltipHandle, TTM_ADDTOOL, 0, (LPARAM)&toolInfo);
        SendMessage(Context->TooltipHandle, TTM_SETDELAYTIME, TTDT_INITIAL, 0);
        SendMessage(Context->TooltipHandle, TTM_SETDELAYTIME, TTDT_AUTOPOP, MAXSHORT);
        SendMessage(Context->TooltipHandle, TTM_SETMAXTIPWIDTH, 0, MAXSHORT);
    }
    else
    {
        memset(&toolInfo, 0, sizeof(TOOLINFO));
        toolInfo.cbSize = sizeof(TOOLINFO);
        toolInfo.hwnd = ParentWindow;
        toolInfo.uId = 1;
        toolInfo.lpszText = (PWSTR)TooltipText;
        toolInfo.rect = *TooltipRect;
        SendMessage(Context->TooltipHandle, TTM_UPDATETIPTEXT, 0, (LPARAM)&toolInfo);
        SendMessage(Context->TooltipHandle, TTM_NEWTOOLRECT, 0, (LPARAM)&toolInfo);
    }

    SendMessage(Context->TooltipHandle, TTM_POPUP, 0, 0);
}

/**
 * Handles theme change events for the search control.
 *
 * \param Context The search control context.
 * \param WindowHandle A handle to the search window.
 */
VOID PhSearchControlThemeChanged(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ HWND WindowHandle
    )
{
    PhSearchControlInitializeFont(Context, WindowHandle);
    PhSearchControlInitializeTheme(Context, WindowHandle);
    PhSearchControlInitializeImages(Context);

    // Keep the caret and the cue banner aligned inside the frame.
    CallWindowProc(Context->DefaultWindowProc, WindowHandle, EM_SETMARGINS,
        EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(PhScaleToDisplay(4, Context->WindowDpi), 0));

    PhSetWindowFrameChanged(WindowHandle);
    RedrawWindow(WindowHandle, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
}

/**
 * Determines the frame color for the search control.
 *
 * \param Context The search control context.
 * \param WindowHandle A handle to the search window.
 * \return The frame color.
 */
COLORREF PhSearchControlFrameColor(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ HWND WindowHandle
    )
{
    if (GetFocus() == WindowHandle)
        return Context->FrameHotColor;

    if (Context->Hot)
        return Context->FrameHotColor;

    return Context->FrameDefaultColor;
}

/**
 * Determines the color for a search control button based on its state.
 *
 * \param Context The search control context.
 * \param Button The button to determine the color for.
 * \return The button color.
 */
COLORREF PhSearchControlButtonColor(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ PPH_SEARCHCONTROL_BUTTON Button
    )
{
    if (Button == Context->PressedButton && Button == Context->HotButton)
        return Context->ButtonPushedColor;

    if (Button == Context->HotButton)
    {
        if (Button->Active && Button->ActiveImageIndex == ULONG_MAX)
            return Context->ButtonHotActiveColor;

        return Context->ButtonHotColor;
    }

    if (Button->Error)
        return Context->ButtonErrorColor;

    if (Button->Active && Button->ActiveImageIndex == ULONG_MAX)
        return Context->ButtonActiveColor;

    return Context->ButtonDefaultColor;
}

/**
 * Gets the text color for the cue banner.
 *
 * \param Context The search control context.
 * \return The cue banner text color.
 */
COLORREF PhSearchControlCueBannerTextColor(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context
    )
{
    return Context->CueBannerTextColor;
}

/**
 * Gets the background color for the cue banner.
 *
 * \param Context The search control context.
 * \return The cue banner background color.
 */
COLORREF PhSearchControlCueBannerBackgroundColor(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context
    )
{
    return Context->CueBannerBackgroundColor;
}

static VOID PhSearchControlPaintButtons(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ HDC Hdc,
    _In_ PRECT WindowRect
    )
{
    Context->ModesButton.Active = Context->CaseButton.Active || Context->FuzzyButton.Active ||
        Context->RegexButton.Active || Context->NegateButton.Active;
    Context->ModesButton.Error = Context->RegexButton.Error;
    Context->ModesButton.ActiveImageIndex = ULONG_MAX;

    for (ULONG i = 0; i < Context->ButtonCount; i++)
    {
        PPH_SEARCHCONTROL_BUTTON button = PhpSearchButtonAt(Context, i);
        RECT rect = PhpSearchButtonRect(Context, WindowRect, i);
        COLORREF background = PhSearchControlButtonColor(Context, button);
        COLORREF ink = PhEnableThemeSupport ? PhGetWindowThemePalette()->TextColor : GetSysColor(COLOR_WINDOWTEXT);
        ULONG imageIndex = button == &Context->SearchButton && button->Active ?
            button->ActiveImageIndex : button->ImageIndex;

        if (Context->HighContrast)
            ink = GetSysColor(background == GetSysColor(COLOR_HIGHLIGHT) ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT);

        SetDCBrushColor(Hdc, background);
        FillRect(Hdc, &rect, Context->DcBrush);

        if (button == &Context->ModesButton)
        {
            LONG center = (rect.left + rect.right) / 2;
            LONG middle = (rect.top + rect.bottom) / 2;
            LONG unit = max(PhScaleToDisplay(1, Context->WindowDpi), 1);

            SetDCBrushColor(Hdc, ink);
            for (LONG j = -1; j <= 1; j++)
            {
                LONG half = PhScaleToDisplay(5 - j * 2, Context->WindowDpi);
                LONG top = middle + j * PhScaleToDisplay(4, Context->WindowDpi);
                RECT line = { center - half, top, center + half, top + unit };

                FillRect(Hdc, &line, Context->DcBrush);
            }
        }
        else if (button == &Context->SearchButton && !button->Active && (imageIndex == ULONG_MAX || Context->HighContrast))
        {
            LONG center = (rect.left + rect.right) / 2;
            LONG middle = (rect.top + rect.bottom) / 2;
            LONG radius = max(2, PhScaleToDisplay(4, Context->WindowDpi));
            HGDIOBJ oldPen = SelectObject(Hdc, GetStockObject(DC_PEN));
            HGDIOBJ oldBrush = SelectObject(Hdc, GetStockObject(HOLLOW_BRUSH));
            COLORREF oldColor = SetDCPenColor(Hdc, ink);

            Ellipse(Hdc, center - radius - radius / 2, middle - radius - radius / 2,
                center + radius / 2 + 1, middle + radius / 2 + 1);
            MoveToEx(Hdc, center + radius / 4, middle + radius / 4, NULL);
            LineTo(Hdc, center + radius + radius / 2, middle + radius + radius / 2);
            SetDCPenColor(Hdc, oldColor);
            SelectObject(Hdc, oldBrush);
            SelectObject(Hdc, oldPen);
        }
        else if (imageIndex == ULONG_MAX || Context->HighContrast)
        {
            PCWSTR glyph = button == &Context->CaseButton ? L"Aa" :
                button == &Context->FuzzyButton ? L"Fz" :
                button == &Context->RegexButton ? L".*" :
                button == &Context->NegateButton ? L"\x2260" :
                L"\x00d7";
            RECT glyphRect = rect;
            HFONT font = Context->WindowFont;
            HFONT previousFont;

            if (button == &Context->NegateButton && Context->NegateFont)
            {
                font = Context->NegateFont;
                PhOffsetRect(&glyphRect, 0, Context->NegateGlyphOffsetY);
            }

            previousFont = SelectFont(Hdc, font);

            SetBkMode(Hdc, TRANSPARENT);
            SetTextColor(Hdc, ink);
            DrawText(Hdc, glyph, -1, &glyphRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectFont(Hdc, previousFont);
        }
        else
        {
            PhImageListDrawIcon(
                Context->ImageListHandle,
                imageIndex,
                Hdc,
                rect.left + ((rect.right - rect.left) - Context->ImageWidth) / 2,
                rect.top + ((rect.bottom - rect.top) - Context->ImageHeight) / 2,
                ILD_TRANSPARENT,
                FALSE
                );
        }

        if (button != &Context->SearchButton && button->Active)
        {
            LONG inset = PhScaleToDisplay(5, Context->WindowDpi);

            rect.left += inset;
            rect.right -= inset;
            rect.top = rect.bottom - max(PhScaleToDisplay(2, Context->WindowDpi), 1);
            SetDCBrushColor(Hdc, Context->HighContrast || button->Error ? ink : Context->FrameHotColor);
            FillRect(Hdc, &rect, Context->DcBrush);
        }
    }
}

VOID PhSearchControlPaintFrame(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ HWND WindowHandle,
    _In_ HDC Hdc,
    _In_ PRECT WindowRect
    )
{
    RECT frameRect = *WindowRect;

    SetDCBrushColor(Hdc, PhSearchControlFrameColor(Context, WindowHandle));
    FrameRect(Hdc, &frameRect, Context->DcBrush);

    SetDCBrushColor(Hdc, Context->CueBannerBackgroundColor);
    PhInflateRect(&frameRect, -1, -1);
    FrameRect(Hdc, &frameRect, Context->DcBrush);
    if (Context->WindowFocus)
    {
        frameRect.top = frameRect.bottom - 1;
        SetDCBrushColor(Hdc, Context->FrameHotColor);
        FillRect(Hdc, &frameRect, Context->DcBrush);
    }
}

/**
 * Excludes the client area of the search window from the clipping region.
 *
 * \param Context The search control context.
 * \param WindowHandle A handle to the search window.
 * \param Hdc A handle to the device context.
 * \param WindowRect The bounding rectangle of the search window.
 */
VOID PhSearchControlExcludeClient(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ HWND WindowHandle,
    _In_ HDC Hdc,
    _In_ PRECT WindowRect
    )
{
    WINDOWINFO windowInfo;

    memset(&windowInfo, 0, sizeof(WINDOWINFO));
    windowInfo.cbSize = sizeof(WINDOWINFO);

    if (GetWindowInfo(WindowHandle, &windowInfo))
    {
        PhOffsetRect(
            &windowInfo.rcClient,
            -windowInfo.rcWindow.left,
            -windowInfo.rcWindow.top
            );

        ExcludeClipRect(
            Hdc,
            windowInfo.rcClient.left,
            windowInfo.rcClient.top,
            windowInfo.rcClient.right,
            windowInfo.rcClient.bottom
            );

        return;
    }

    ExcludeClipRect(
        Hdc,
        WindowRect->left + (Context->BorderSize + 1),
        WindowRect->top + (Context->BorderSize + 1),
        WindowRect->right - Context->ButtonWidth * (LONG)Context->ButtonCount - (Context->BorderSize + 1),
        WindowRect->bottom - (Context->BorderSize + 1)
        );
}

/**
 * Copies the button toggle states into the shared match state.
 *
 * \param Context The search control context.
 */
VOID PhpSearchSyncMatchFlags(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context
    )
{
    Context->Match.CaseActive = !!Context->CaseButton.Active;
    Context->Match.RegexActive = !!Context->RegexButton.Active;
    Context->Match.FuzzyActive = !!Context->FuzzyButton.Active;
    Context->Match.NegateActive = !!Context->NegateButton.Active;
}

/**
 * Updates the regular expression for the search control.
 *
 * \param WindowHandle A handle to the search window.
 * \param Context The search control context.
 */
VOID PhpSearchUpdateRegex(
    _In_ HWND WindowHandle,
    _In_ PPH_SEARCHCONTROL_CONTEXT Context
    )
{
    PhpSearchSyncMatchFlags(Context);
    PhSearchMatchUpdateRegex(&Context->Match);
    Context->RegexButton.Error = !!Context->Match.RegexError;
}

/**
 * Updates the text for the search control.
 *
 * \param WindowHandle A handle to the search window.
 * \param Context The search control context.
 * \param Force TRUE to force an update even if the text has not changed.
 * \return TRUE if the text was updated, otherwise FALSE.
 */
BOOLEAN PhSearchUpdateText(
    _In_ HWND WindowHandle,
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ BOOLEAN Force
    )
{
    ULONG_PTR matchHandle;
    PPH_STRING searchboxTextString;

    searchboxTextString = PhGetWindowText(WindowHandle);
    if (!searchboxTextString)
        return FALSE;

    Context->SearchButton.Active = searchboxTextString->Length != 0;
    PhpSearchSyncMatchFlags(Context);

    if (!PhSearchMatchSetText(&Context->Match, searchboxTextString, Force))
    {
        PhDereferenceObject(searchboxTextString);
        return FALSE;
    }

    PhDereferenceObject(searchboxTextString);

    PhpSearchUpdateRegex(WindowHandle, Context);

    if (!Context->Callback)
        return TRUE;

    matchHandle = PhSearchMatchGetHandle(&Context->Match);

    Context->Callback(matchHandle, Context->CallbackContext);

    return TRUE;
}

// A page can disappear while a search is focused. Never reactivate a hidden
// page or an unrelated window saved before the user switched tabs.
static HWND PhpSearchPreviousFocus(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ HWND WindowHandle
    )
{
    HWND target = Context->PreviousFocusWindowHandle;

    if (target && target != WindowHandle && IsWindowVisible(target) && IsWindowEnabled(target) &&
        GetAncestor(target, GA_ROOT) == GetAncestor(WindowHandle, GA_ROOT))
        return target;

    return NULL;
}

static PCWSTR PhpSearchButtonHint(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ PPH_SEARCHCONTROL_BUTTON Button
    )
{
    if (Button == &Context->NegateButton)
        return PhLocalizeString(L"Exclude Matches");
    if (Button == &Context->CaseButton)
        return PhLocalizeString(L"Match case");
    if (Button == &Context->FuzzyButton)
        return PhLocalizeString(L"Fuzzy match");
    if (Button == &Context->RegexButton)
        return Button->Error ? PhLocalizeString(L"Invalid regular expression") : PhLocalizeString(L"Regular expression");
    if (Button == &Context->ModesButton)
        return Button->Error ? PhLocalizeString(L"Invalid regular expression") : PhLocalizeString(L"Search options");

    return Button->Active ? PhLocalizeString(L"Clear search") : PhLocalizeString(L"Search");
}

static VOID PhpSearchActivateButton(
    _In_ HWND WindowHandle,
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ PPH_SEARCHCONTROL_BUTTON Button
    )
{
    if (Button == &Context->SearchButton)
    {
        SetFocus(WindowHandle);
        if (!(PhGetWindowStyle(WindowHandle) & ES_READONLY) && GetWindowTextLength(WindowHandle))
            PhSetWindowText(WindowHandle, L"");
        return;
    }

    Button->Active = !Button->Active;
    if (Button == &Context->CaseButton)
        PhSetIntegerSetting(Context->CaseSetting, Button->Active);
    else if (Button == &Context->RegexButton)
    {
        PhSetIntegerSetting(Context->RegexSetting, Button->Active);
        if (Button->Active)
        {
            Context->FuzzyButton.Active = FALSE;
            PhSetIntegerSetting(Context->FuzzySetting, FALSE);
        }
    }
    else if (Button == &Context->FuzzyButton)
    {
        PhSetIntegerSetting(Context->FuzzySetting, Button->Active);
        if (Button->Active)
        {
            Context->RegexButton.Active = FALSE;
            PhSetIntegerSetting(Context->RegexSetting, FALSE);
        }
    }

    RedrawWindow(WindowHandle, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
    PhSearchUpdateText(WindowHandle, Context, TRUE);
}

static VOID PhpSearchShowMenu(
    _In_ HWND WindowHandle,
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ POINT Point,
    _In_ BOOLEAN ModesOnly
    )
{
    PPH_EMENU menu = PhCreateCheckableEMenu();
    PPH_EMENU_ITEM item;
    ULONG command;

    if (Context->TooltipHandle)
        SendMessage(Context->TooltipHandle, TTM_POP, 0, 0);

    if (!ModesOnly)
    {
        ULONG start = 0;
        ULONG end = 0;
        BOOLEAN canEdit = !(PhGetWindowStyle(WindowHandle) & ES_READONLY);
        BOOLEAN hasText = GetWindowTextLength(WindowHandle) > 0;

        if (Point.x == -1 && Point.y == -1)
        {
            if (GetFocus() != WindowHandle || !GetCaretPos(&Point))
                Point.x = Point.y = 0;
            Point.y += PhScaleToDisplay(16, Context->WindowDpi);
            ClientToScreen(WindowHandle, &Point);
        }

        SendMessage(WindowHandle, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, SearchUndo, PhLocalizeString(L"Undo"), NULL, NULL), ULONG_MAX);
        PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);
        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, SearchCut, PhLocalizeString(L"Cut"), NULL, NULL), ULONG_MAX);
        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, SearchCopy, PhLocalizeString(L"Copy"), NULL, NULL), ULONG_MAX);
        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, SearchPaste, PhLocalizeString(L"Paste"), NULL, NULL), ULONG_MAX);
        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, SearchDelete, PhLocalizeString(L"Delete"), NULL, NULL), ULONG_MAX);
        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, SearchSelectAll, PhLocalizeString(L"Select all"), NULL, NULL), ULONG_MAX);
        PhInsertEMenuItem(menu, PhCreateEMenuItem(0, SearchClear, PhLocalizeString(L"Clear search"), NULL, NULL), ULONG_MAX);
        PhInsertEMenuItem(menu, PhCreateEMenuSeparator(), ULONG_MAX);

        PhEnableEMenuItem(menu, SearchUndo, canEdit && !!SendMessage(WindowHandle, EM_CANUNDO, 0, 0));
        PhEnableEMenuItem(menu, SearchCut, canEdit && start != end);
        PhEnableEMenuItem(menu, SearchCopy, start != end);
        PhEnableEMenuItem(menu, SearchPaste, canEdit && IsClipboardFormatAvailable(CF_UNICODETEXT));
        PhEnableEMenuItem(menu, SearchDelete, canEdit && start != end);
        PhEnableEMenuItem(menu, SearchSelectAll, hasText);
        PhEnableEMenuItem(menu, SearchClear, canEdit && hasText);
    }

    PhInsertEMenuItem(menu, PhCreateEMenuItem(Context->NegateButton.Active ? PH_EMENU_CHECKED : 0,
        SearchNegate, PhLocalizeString(L"Exclude Matches"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(Context->CaseButton.Active ? PH_EMENU_CHECKED : 0,
        SearchCase, PhLocalizeString(L"Match case"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(Context->FuzzyButton.Active ? PH_EMENU_CHECKED : 0,
        SearchFuzzy, PhLocalizeString(L"Fuzzy match"), NULL, NULL), ULONG_MAX);
    PhInsertEMenuItem(menu, PhCreateEMenuItem(Context->RegexButton.Active ? PH_EMENU_CHECKED : 0,
        SearchRegex, PhLocalizeString(L"Regular expression"), NULL, NULL), ULONG_MAX);

    item = PhShowEMenu(menu, WindowHandle, PH_EMENU_SHOW_LEFTRIGHT, PH_ALIGN_LEFT | PH_ALIGN_TOP, Point.x, Point.y);
    command = item ? item->Id : 0;
    PhDestroyEMenu(menu);

    // The menu runs a nested message loop and can outlive the dialog.
    if (!command || PhGetWindowContext(WindowHandle, SHRT_MAX) != Context)
        return;

    switch (command)
    {
    case SearchUndo: SendMessage(WindowHandle, WM_UNDO, 0, 0); break;
    case SearchCut: SendMessage(WindowHandle, WM_CUT, 0, 0); break;
    case SearchCopy: SendMessage(WindowHandle, WM_COPY, 0, 0); break;
    case SearchPaste: SendMessage(WindowHandle, WM_PASTE, 0, 0); break;
    case SearchDelete: SendMessage(WindowHandle, WM_CLEAR, 0, 0); break;
    case SearchSelectAll: SendMessage(WindowHandle, EM_SETSEL, 0, -1); break;
    case SearchClear: PhpSearchActivateButton(WindowHandle, Context, &Context->SearchButton); break;
    case SearchNegate: PhpSearchActivateButton(WindowHandle, Context, &Context->NegateButton); break;
    case SearchCase: PhpSearchActivateButton(WindowHandle, Context, &Context->CaseButton); break;
    case SearchFuzzy: PhpSearchActivateButton(WindowHandle, Context, &Context->FuzzyButton); break;
    case SearchRegex: PhpSearchActivateButton(WindowHandle, Context, &Context->RegexButton); break;
    }
}

/**
 * Paints the non-client area of the search control.
 *
 * \param Context The search control context.
 * \param WindowHandle A handle to the search window.
 * \param Hdc A handle to the device context.
 * \param WindowRect The bounding rectangle of the search window.
 * \param BufferRect The bounding rectangle of the buffer.
 */
VOID PhSearchControlPaintNonClient(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ HWND WindowHandle,
    _In_ HDC Hdc,
    _In_ PRECT WindowRect,
    _In_ PRECT BufferRect
    )
{
    PhSearchControlExcludeClient(Context, WindowHandle, Hdc, WindowRect);

    SetDCBrushColor(Hdc, Context->CueBannerBackgroundColor);
    FillRect(Hdc, BufferRect, Context->DcBrush);

    PhSearchControlPaintFrame(Context, WindowHandle, Hdc, WindowRect);
    PhSearchControlPaintButtons(Context, Hdc, WindowRect);
}

/**
 * Handles painting the non-client area of the search control.
 *
 * \param Context The search control context.
 * \param WindowHandle A handle to the search window.
 * \param WParam The WPARAM value from the window message.
 * \return TRUE if the message was handled, otherwise FALSE.
 */
BOOLEAN PhSearchControlHandleNonClientPaint(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ HWND WindowHandle,
    _In_ WPARAM WParam
    )
{
    RECT windowRect;
    RECT bufferRect;
    LONG width;
    LONG height;
    HDC hdc;
    HDC bufferDc;
    HRGN updateRegion;
    ULONG flags;
    PH_BUFFERED_PAINT bufferedPaint;
    PH_PAINTPARAMS bufferParams;

    if (!PhGetWindowRect(WindowHandle, &windowRect))
        return FALSE;

    width = windowRect.right - windowRect.left;
    height = windowRect.bottom - windowRect.top;

    if (width <= 0 || height <= 0)
        return FALSE;

    updateRegion = (HRGN)WParam;

    if (updateRegion != HRGN_FULL && updateRegion != RGN_ERROR)
    {
        if (!RectInRegion(updateRegion, &windowRect))
            return FALSE;   // frame area isn't dirty at all — skip GetDCEx entirely
    }

    if (updateRegion == HRGN_FULL)
        updateRegion = NULL;

    flags = DCX_WINDOW | DCX_CACHE | DCX_USESTYLE;

    if (updateRegion)
        flags |= DCX_INTERSECTRGN | DCX_NODELETERGN;

    if (hdc = GetDCEx(WindowHandle, updateRegion, flags))
    {
        PhOffsetRect(&windowRect, -windowRect.left, -windowRect.top);

        bufferRect.left = 0;
        bufferRect.top = 0;
        bufferRect.right = width;
        bufferRect.bottom = height;

        PhSearchControlExcludeClient(Context, WindowHandle, hdc, &windowRect);

        memset(&bufferParams, 0, sizeof(PH_PAINTPARAMS));
        bufferParams.Size = sizeof(PH_PAINTPARAMS);
        bufferParams.Flags = BPPF_NONCLIENT;

        if (PhBeginBufferedPaint(
            hdc,
            &bufferRect,
            PHBF_COMPATIBLEBITMAP,
            &bufferParams,
            &bufferedPaint,
            &bufferDc
            ))
        {
            PhSearchControlPaintNonClient(Context, WindowHandle, bufferDc, &windowRect, &bufferRect);
            PhEndBufferedPaint(&bufferedPaint, TRUE);
        }
        else
        {
            PhSearchControlPaintNonClient(Context, WindowHandle, hdc, &windowRect, &bufferRect);
        }

        PhReleaseDC(WindowHandle, hdc);
        return TRUE;
    }

    return FALSE;
}

/**
 * Paints the cue banner text for the search control.
 *
 * \param Context The search control context.
 * \param Hdc A handle to the device context.
 * \param ClientRect The client rectangle of the search window.
 * \param Erase TRUE to erase the background before painting.
 */
VOID PhSearchControlPaintCueBanner(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ HDC Hdc,
    _In_ PRECT ClientRect,
    _In_ BOOLEAN Erase
    )
{
    HFONT oldFont;
    RECT textRect;

    if (Erase)
        FillRect(Hdc, ClientRect, Context->WindowBrush);

    SetBkMode(Hdc, TRANSPARENT);
    SetTextColor(Hdc, PhSearchControlCueBannerTextColor(Context));
    SetDCBrushColor(Hdc, PhSearchControlCueBannerBackgroundColor(Context));
    FillRect(Hdc, ClientRect, Context->DcBrush);

    oldFont = SelectFont(Hdc, Context->WindowFont);

    textRect = *ClientRect;
    textRect.left += PhScaleToDisplay(4, Context->WindowDpi);

    DrawText(
        Hdc,
        Context->CueBannerText->Buffer,
        (UINT)(Context->CueBannerText->Length / sizeof(WCHAR)),
        &textRect,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS
        );

    SelectFont(Hdc, oldFont);
}

/**
 * Handles painting the client area of the search control.
 *
 * \param Context The search control context.
 * \param WindowHandle A handle to the search window.
 * \param OldWndProc The original window procedure.
 * \return TRUE if the message was handled, otherwise FALSE.
 */
BOOLEAN PhSearchControlHandleClientPaint(
    _In_ PPH_SEARCHCONTROL_CONTEXT Context,
    _In_ HWND WindowHandle,
    _In_ WNDPROC OldWndProc
    )
{
    PAINTSTRUCT ps;
    RECT clientRect;
    PH_BUFFERED_PAINT bufferedPaint;
    HDC hdc;
    HDC bufferDc;
    LONG width;
    LONG height;
    PH_PAINTPARAMS paintParams;

    if (PhIsNullOrEmptyString(Context->CueBannerText) ||
        Context->WindowFocus ||
        CallWindowProc(OldWndProc, WindowHandle, WM_GETTEXTLENGTH, 0, 0) > 0)
    {
        return FALSE;
    }

    if (!PhGetClientRect(WindowHandle, &clientRect))
        return FALSE;

    width = clientRect.right - clientRect.left;
    height = clientRect.bottom - clientRect.top;

    if (width <= 0 || height <= 0)
        return FALSE;

    if (hdc = BeginPaint(WindowHandle, &ps))
    {
        memset(&paintParams, 0, sizeof(paintParams));
        paintParams.Size = sizeof(paintParams);
        paintParams.Flags = BPPF_NOCLIP | (ps.fErase ? BPPF_ERASE : 0);

        if (PhBeginBufferedPaint(
            hdc,
            &clientRect,
            PHBF_COMPATIBLEBITMAP,
            &paintParams,
            &bufferedPaint,
            &bufferDc
            ))
        {
            PhSearchControlPaintCueBanner(Context, bufferDc, &clientRect, !!ps.fErase);
            PhEndBufferedPaint(&bufferedPaint, TRUE);
        }
        else
        {
            PhSearchControlPaintCueBanner(Context, hdc, &clientRect, !!ps.fErase);
        }

        EndPaint(WindowHandle, &ps);
        return TRUE;
    }

    return FALSE;
}

/**
 * The subclass window procedure for the search control.
 *
 * \param WindowHandle A handle to the search window.
 * \param WindowMessage The window message.
 * \param wParam The WPARAM value from the window message.
 * \param lParam The LPARAM value from the window message.
 * \return The result of the message processing.
 */
LRESULT CALLBACK PhSearchWndSubclassProc(
    _In_ HWND WindowHandle,
    _In_ UINT WindowMessage,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
    PPH_SEARCHCONTROL_CONTEXT context;
    WNDPROC oldWndProc;

    if (!(context = PhGetWindowContext(WindowHandle, SHRT_MAX)))
        return 0;

    oldWndProc = context->DefaultWindowProc;

    switch (WindowMessage)
    {
    case WM_NCDESTROY:
        {
            PhSetWindowProcedure(WindowHandle, oldWndProc);
            PhRemoveWindowContext(WindowHandle, SHRT_MAX);

            if (context->NegateFont)
            {
                DeleteFont(context->NegateFont);
                context->NegateFont = NULL;
            }

            if (context->WindowFont)
            {
                DeleteFont(context->WindowFont);
                context->WindowFont = NULL;
            }

            if (context->ImageListHandle)
            {
                PhImageListDestroy(context->ImageListHandle);
                context->ImageListHandle = NULL;
            }

            if (context->CueBannerText)
            {
                PhDereferenceObject(context->CueBannerText);
                context->CueBannerText = NULL;
            }

            PhSearchMatchDelete(&context->Match);

            if (context->TooltipHandle)
            {
                DestroyWindow(context->TooltipHandle);
                context->TooltipHandle = NULL;
            }

            PhFree(context);
        }
        break;
    case WM_ERASEBKGND:
        return TRUE;
    case WM_NCCALCSIZE:
        {
            PRECT client = (PRECT)lParam; // RECT or the first rectangle of NCCALCSIZE_PARAMS.
            LONG inset = context->BorderSize + 1;
            LONG width;
            ULONG count;

            CallWindowProc(oldWndProc, WindowHandle, WindowMessage, wParam, lParam);
            PhInflateRect(client, -inset, -inset);
            width = client->right - client->left;
            if (width >= PhScaleToDisplay(120, context->WindowDpi) + context->ButtonWidth * 5)
                count = 5;
            else if (width >= PhScaleToDisplay(48, context->WindowDpi) + context->ButtonWidth * 2)
                count = 2;
            else if (width >= PhScaleToDisplay(24, context->WindowDpi) + context->ButtonWidth)
                count = 1;
            else
                count = 0;

            if (context->ButtonCount != count)
            {
                context->HotButton = NULL;
                context->ButtonCount = count;
            }

            client->right = max(client->left, client->right - context->ButtonWidth * (LONG)count);
            client->bottom = max(client->top, client->bottom);
        }
        return 0;
    case WM_NCPAINT:
        {
            if (PhSearchControlHandleNonClientPaint(context, WindowHandle, wParam))
                return 0;
        }
        break;
    case WM_NCHITTEST:
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        {
            POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            RECT rect;
            PPH_SEARCHCONTROL_BUTTON button;

            if (!PhGetWindowRect(WindowHandle, &rect) ||
                !(button = PhpSearchHitTest(context, &rect, &point, NULL)))
                break;

            if (WindowMessage == WM_NCHITTEST)
                return HTBORDER;

            SetCapture(WindowHandle);
            if (GetCapture() != WindowHandle)
                return 0;

            context->HotButton = context->PressedButton = button;
            if (context->TooltipHandle)
                SendMessage(context->TooltipHandle, TTM_ACTIVATE, FALSE, 0);
            RedrawWindow(WindowHandle, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
            return 0;
        }
    case WM_LBUTTONUP:
        if (context->PressedButton && GetCapture() == WindowHandle)
        {
            PPH_SEARCHCONTROL_BUTTON pressed = context->PressedButton;
            POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            RECT rect;
            RECT buttonRect = { 0 };
            BOOLEAN activate = ClientToScreen(WindowHandle, &point) && PhGetWindowRect(WindowHandle, &rect) &&
                PhpSearchHitTest(context, &rect, &point, &buttonRect) == pressed;

            // Release capture before opening a menu or calling an external filter.
            ReleaseCapture();
            if (activate && PhGetWindowContext(WindowHandle, SHRT_MAX) == context)
            {
                if (pressed == &context->ModesButton)
                {
                    point.x = buttonRect.left;
                    point.y = buttonRect.bottom;
                    PhpSearchShowMenu(WindowHandle, context, point, TRUE);
                }
                else
                    PhpSearchActivateButton(WindowHandle, context, pressed);
            }
            return 0;
        }
        break;
    case WM_CAPTURECHANGED:
        if (context->PressedButton)
        {
            context->PressedButton = NULL;
            if (context->TooltipHandle)
                SendMessage(context->TooltipHandle, TTM_ACTIVATE, TRUE, 0);
            RedrawWindow(WindowHandle, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
        }
        break;
    case WM_MEASUREITEM:
    case WM_DRAWITEM:
        if (PhHandleEMenuOwnerDraw(WindowHandle, WindowMessage, lParam))
            return TRUE;
        break;
    case WM_CONTEXTMENU:
        {
            POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            PhpSearchShowMenu(WindowHandle, context, point, FALSE);
            return 0;
        }
    case WM_CUT:
    case WM_CLEAR:
    case WM_PASTE:
    case WM_UNDO:
    case EM_UNDO:
    case EM_REPLACESEL:
    case WM_IME_ENDCOMPOSITION:
    case WM_KEYUP:
    case WM_SETTEXT:
        {
            LRESULT result = CallWindowProc(oldWndProc, WindowHandle, WindowMessage, wParam, lParam);

            // IME commits, menu commands and direct edits may have no matching key-up.
            if (PhGetWindowContext(WindowHandle, SHRT_MAX) == context &&
                PhSearchUpdateText(WindowHandle, context, FALSE))
            {
                RedrawWindow(WindowHandle, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
            }

            return result;
        }
        break;
    case WM_SETFOCUS:
        {
            context->WindowFocus = TRUE;
            context->PreviousFocusWindowHandle = (HWND)wParam;

            RedrawWindow(WindowHandle, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
        }
        break;
    case WM_KILLFOCUS:
        {
            context->WindowFocus = FALSE;

            RedrawWindow(WindowHandle, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
        }
        break;
    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE:
    case WM_THEMECHANGED:
        {
            PhSearchControlThemeChanged(context, WindowHandle);
        }
        break;
    case WM_DPICHANGED_AFTERPARENT:
        {
            context->WindowDpi = PhGetWindowDpi(context->ParentWindowHandle);

            PhSearchControlThemeChanged(context, WindowHandle);
        }
        break;
    case WM_MOUSEMOVE:
    case WM_NCMOUSEMOVE:
    case WM_MOUSELEAVE:
    case WM_NCMOUSELEAVE:
        {
            BOOLEAN leaving = WindowMessage == WM_MOUSELEAVE || WindowMessage == WM_NCMOUSELEAVE;
            POINT point;
            RECT rect;
            RECT buttonRect = { 0 };
            BOOLEAN hot;
            PPH_SEARCHCONTROL_BUTTON button;

            if (leaving)
                context->HotTrack = FALSE;
            if (!PhGetMessagePos(&point) || !PhGetWindowRect(WindowHandle, &rect))
                break;

            hot = PhPtInRect(&rect, &point) && (!leaving || WindowFromPoint(point) == WindowHandle);
            button = hot ? PhpSearchHitTest(context, &rect, &point, &buttonRect) : NULL;

            if (!context->HotTrack && !leaving)
            {
                TRACKMOUSEEVENT track = { sizeof(TRACKMOUSEEVENT), TME_LEAVE, WindowHandle, 0 };

                if (WindowMessage == WM_NCMOUSEMOVE)
                    track.dwFlags |= TME_NONCLIENT;
                context->HotTrack = !!TrackMouseEvent(&track);
            }

            if (context->HotButton != button || context->Hot != hot)
            {
                context->Hot = hot;
                context->HotButton = button;

                if (button && !context->PressedButton)
                    PhSearchControlCreateTooltip(context, WindowHandle, &buttonRect, PhpSearchButtonHint(context, button));
                else if (context->TooltipHandle)
                    SendMessage(context->TooltipHandle, TTM_POP, 0, 0);

                RedrawWindow(WindowHandle, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
            }
        }
        break;
    case WM_PAINT:
        {
            if (PhSearchControlHandleClientPaint(context, WindowHandle, oldWndProc))
                return 0;
        }
        break;
    case WM_KEYDOWN:
        {
            if (wParam == VK_BACK && GetKeyState(VK_CONTROL) < 0 && !(PhGetWindowStyle(WindowHandle) & ES_READONLY))
            {
                ULONG start = 0;
                ULONG end = 0;

                CallWindowProc(oldWndProc, WindowHandle, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
                if (start == end && start)
                {
                    PPH_STRING text = PhGetWindowText(WindowHandle);

                    if (text && end <= text->Length / sizeof(WCHAR))
                    {
                        while (start && iswspace(text->Buffer[start - 1]))
                            start--;
                        while (start && !iswspace(text->Buffer[start - 1]))
                            start--;
                    }
                    PhClearReference(&text);
                }

                if (start < end)
                {
                    CallWindowProc(oldWndProc, WindowHandle, EM_SETSEL, start, end);
                    SendMessage(WindowHandle, EM_REPLACESEL, TRUE, (LPARAM)L"");
                }
                return 1;
            }
            else if (wParam == VK_ESCAPE || wParam == VK_UP || wParam == VK_DOWN)
            {
                HWND target = PhpSearchPreviousFocus(context, WindowHandle);

                if (wParam == VK_ESCAPE && !(PhGetWindowStyle(WindowHandle) & ES_READONLY) && GetWindowTextLength(WindowHandle))
                    PhSetWindowText(WindowHandle, L"");

                if (GetFocus() == WindowHandle && target && PhGetWindowContext(WindowHandle, SHRT_MAX) == context &&
                    PhpSearchPreviousFocus(context, WindowHandle) == target)
                {
                    context->PreviousFocusWindowHandle = NULL;
                    SetFocus(target);
                }
                if (target || wParam == VK_ESCAPE)
                    return 1;
            }
        }
        break;
    case WM_CHAR:
        {
            // Ctrl+Backspace was handled in WM_KEYDOWN.
            if (wParam == L'\x7f' && GetKeyState(VK_CONTROL) < 0)
                return 1;
        }
        break;
    case WM_GETDLGCODE:
        {
            // Intercept esc key only when there is text to clear or focus to restore,
            // otherwise let the dialog manager translate it to IDCANCEL. (dmex)
            if (wParam == VK_ESCAPE && lParam && ((MSG*)lParam)->message == WM_KEYDOWN)
            {
                if ((!(PhGetWindowStyle(WindowHandle) & ES_READONLY) && GetWindowTextLength(WindowHandle)) ||
                    PhpSearchPreviousFocus(context, WindowHandle))
                    return DLGC_WANTMESSAGE;
            }
        }
        break;
    case EM_SETCUEBANNER:
        {
            PWSTR text = (PWSTR)lParam;

            PhMoveReference(&context->CueBannerText, text ? PhCreateString(text) : NULL);
            PhInvalidateRect(WindowHandle, NULL, FALSE);
        }
        return TRUE;
    }

    return CallWindowProc(oldWndProc, WindowHandle, WindowMessage, wParam, lParam);
//DefaultWndProc:
//    return DefWindowProc(WindowHandle, WindowMessage, wParam, lParam);
}

/**
 * Creates an extended search control.
 *
 * \param ParentWindowHandle A handle to the parent window.
 * \param SearchWindowHandle A handle to the search edit control.
 * \param BannerText An optional string for the cue banner text.
 * \param ImageBaseAddress The base address of the image containing the button resources.
 * \param SearchButtonResource The resource name for the search button image.
 * \param SearchButtonActiveResource The resource name for the active search button image.
 * \param RegexButtonResource The resource name for the regular expression button image.
 * \param CaseButtonResource The resource name for the case-sensitive button image.
 * \param RegexSetting The setting name for the regular expression state.
 * \param CaseSetting The setting name for the case-sensitive state.
 * \param FuzzySetting The setting name for the fuzzy search state.
 * \param Callback A callback function that is invoked when the search text changes.
 * \param Context An optional user-defined value passed to the callback function.
 */
VOID PhCreateSearchControlEx(
    _In_ HWND ParentWindowHandle,
    _In_ HWND SearchWindowHandle,
    _In_opt_ PCWSTR BannerText,
    _In_ PVOID ImageBaseAddress,
    _In_ PCWSTR SearchButtonResource,
    _In_ PCWSTR SearchButtonActiveResource,
    _In_ PCWSTR RegexButtonResource,
    _In_ PCWSTR CaseButtonResource,
    _In_ PCWSTR RegexSetting,
    _In_ PCWSTR CaseSetting,
    _In_ PCWSTR FuzzySetting,
    _In_ PPH_SEARCHCONTROL_CALLBACK Callback,
    _In_opt_ PVOID Context
    )
{
    PPH_SEARCHCONTROL_CONTEXT context;

    context = PhAllocateZero(sizeof(PH_SEARCHCONTROL_CONTEXT));
    context->ParentWindowHandle = ParentWindowHandle;
    context->CueBannerText = BannerText ? PhCreateString(BannerText) : NULL;
    context->WindowDpi = PhGetWindowDpi(ParentWindowHandle);

    context->RegexSetting = RegexSetting;
    context->CaseSetting = CaseSetting;
    context->FuzzySetting = FuzzySetting;

    context->ImageBaseAddress = ImageBaseAddress;
    context->SearchButtonResource = SearchButtonResource;
    context->SearchButtonActiveResource = SearchButtonActiveResource;
    context->RegexButtonResource = RegexButtonResource;
    context->CaseButtonResource = CaseButtonResource;

    context->Callback = Callback;
    context->CallbackContext = Context;

    context->RegexButton.Active = !!PhGetIntegerSetting(context->RegexSetting);
    context->CaseButton.Active = !!PhGetIntegerSetting(context->CaseSetting);
    context->FuzzyButton.Active = !!PhGetIntegerSetting(context->FuzzySetting);

    // The fuzzy setting is shared by every search control; this control's own regex setting wins.
    if (context->RegexButton.Active)
        context->FuzzyButton.Active = FALSE;

    // Subclass the Edit control window procedure.
    context->DefaultWindowProc = PhGetWindowProcedure(SearchWindowHandle);
    PhSetWindowContext(SearchWindowHandle, SHRT_MAX, context);
    PhSetWindowProcedure(SearchWindowHandle, PhSearchWndSubclassProc);

    // The control draws a 2px non-client border, so it needs the client edge to reserve that
    // non-client space. The generic edit theming path skips this control (it already owns the
    // window context), so set the extended style here. The SWP_FRAMECHANGED in
    // PhpSearchControlThemeChanged below forces WM_NCCALCSIZE to recompute. (dmex)
    PhSetWindowExStyle(SearchWindowHandle, WS_EX_CLIENTEDGE, WS_EX_CLIENTEDGE);

    // Initialize the theme parameters.
    PhSearchControlThemeChanged(context, SearchWindowHandle);

}

/**
 * Clears the search text and restores focus to the search control.
 *
 * \param SearchWindowHandle A handle to the search window.
 */
VOID PhSearchControlClear(
    _In_ HWND SearchWindowHandle
    )
{
    SetFocus(SearchWindowHandle);
    PhSetWindowText(SearchWindowHandle, L"");
}

/**
 * Checks if a text string matches the current search criteria.
 *
 * \param MatchHandle A handle used for matching, provided by the search callback.
 * \param Text The text to match against the search criteria.
 * \return TRUE if the text matches the search criteria, otherwise FALSE.
 */
BOOLEAN PhSearchControlMatch(
    _In_ ULONG_PTR MatchHandle,
    _In_ PCPH_STRINGREF Text
    )
{
    return PhSearchMatchString(MatchHandle, Text);
}

/**
 * Checks if a text string matches the current search criteria and retrieves the match ranges.
 *
 * \param MatchHandle A handle used for matching, provided by the search callback.
 * \param Text The text to match against the search criteria.
 * \param Ranges A buffer that receives the match ranges.
 * \param MaximumRanges The maximum number of ranges that the buffer can hold.
 * \param RangeCount A variable which receives the number of match ranges.
 * \return TRUE if the text matches the search criteria, otherwise FALSE.
 */
BOOLEAN PhSearchControlMatchEx(
    _In_ ULONG_PTR MatchHandle,
    _In_ PCPH_STRINGREF Text,
    _Out_writes_to_opt_(MaximumRanges, *RangeCount) PPH_SEARCHCONTROL_MATCH_RANGE Ranges,
    _In_ ULONG MaximumRanges,
    _Out_opt_ PULONG RangeCount
    )
{
    return PhSearchMatchStringEx(MatchHandle, Text, Ranges, MaximumRanges, RangeCount);
}

/**
 * Checks if a null-terminated text string matches the current search criteria.
 *
 * \param MatchHandle A handle used for matching, provided by the search callback.
 * \param Text The null-terminated text to match against the search criteria.
 * \return TRUE if the text matches the search criteria, otherwise FALSE.
 */
BOOLEAN PhSearchControlMatchZ(
    _In_ ULONG_PTR MatchHandle,
    _In_ PCWSTR Text
    )
{
    PH_STRINGREF text;

    PhInitializeStringRef(&text, Text);

    return PhSearchControlMatch(MatchHandle, &text);
}

/**
 * Checks if a long null-terminated text string matches the current search criteria.
 *
 * \param MatchHandle A handle used for matching, provided by the search callback.
 * \param Text The long null-terminated text to match against the search criteria.
 * \return TRUE if the text matches the search criteria, otherwise FALSE.
 */
BOOLEAN PhSearchControlMatchLongHintZ(
    _In_ ULONG_PTR MatchHandle,
    _In_ PCWSTR Text
    )
{
    PH_STRINGREF text;

    PhInitializeStringRefLongHint(&text, Text);

    return PhSearchControlMatch(MatchHandle, &text);
}

/**
 * Applies the search control's exclude (negate) setting to the combined result for one item.
 *
 * \param MatchHandle A handle used for matching, provided by the search callback.
 * \param Matched TRUE if any of the item's fields matched the search criteria.
 * \return TRUE if the item should be shown, otherwise FALSE.
 * \remarks Filters call this once per item, after combining every field match, never per field.
 * A MatchHandle of 0 means there is no filter and every item is shown.
 */
BOOLEAN PhSearchControlMatchResult(
    _In_ ULONG_PTR MatchHandle,
    _In_ BOOLEAN Matched
    )
{
    return PhSearchMatchResult(MatchHandle, Matched);
}

/**
 * Checks if a pointer matches the current search criteria.
 *
 * \param MatchHandle A handle used for matching, provided by the search callback.
 * \param Pointer The pointer to match against the search criteria.
 * \return TRUE if the pointer matches the search criteria, otherwise FALSE.
 */
BOOLEAN PhSearchControlMatchPointer(
    _In_ ULONG_PTR MatchHandle,
    _In_ PVOID Pointer
    )
{
    return PhSearchMatchPointer(MatchHandle, Pointer);
}

/**
 * Checks if any pointer in a given range matches the current search criteria.
 *
 * \param MatchHandle A handle used for matching, provided by the search callback.
 * \param Pointer The start of the pointer range.
 * \param Size The size of the pointer range, in bytes.
 * \return TRUE if a pointer in the range matches the search criteria, otherwise FALSE.
 */
BOOLEAN PhSearchControlMatchPointerRange(
    _In_ ULONG_PTR MatchHandle,
    _In_ PVOID Pointer,
    _In_ SIZE_T Size
    )
{
    return PhSearchMatchPointerRange(MatchHandle, Pointer, Size);
}
