/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2010
 *     dmex    2017-2026
 *
 */

// NOTE: Copied from processhacker\ProcessHacker\chcol.c

#include <peview.h>
#include <settings.h>

typedef struct _COLUMNS_DIALOG_CONTEXT
{
    HWND ControlHandle;
    HFONT ControlFont;
    ULONG Type;
    PPH_LIST Columns;

    HBRUSH BrushNormal;
    HBRUSH BrushPushed;
    HBRUSH BrushHot;
    COLORREF TextColor;

    HWND InactiveWindowHandle;
    HWND ActiveWindowHandle;
    HWND SearchInactiveHandle;
    HWND SearchActiveHandle;
    PPH_LIST InactiveListArray;
    PPH_LIST ActiveListArray;
} COLUMNS_DIALOG_CONTEXT, *PCOLUMNS_DIALOG_CONTEXT;

// Keep a private copy of the label while providers/columns may refresh behind
// the modal chooser. Identity is the descriptor, not its translated caption.
typedef struct _COLUMNS_DIALOG_ITEM
{
    PH_TREENEW_COLUMN Column;
    PPH_STRING DisplayText;
} COLUMNS_DIALOG_ITEM, *PCOLUMNS_DIALOG_ITEM;

static PPH_TREENEW_COLUMN PvColumnsCopyColumn(_In_ PPH_TREENEW_COLUMN Column)
{
    PCOLUMNS_DIALOG_ITEM item = PhAllocateZero(sizeof(COLUMNS_DIALOG_ITEM));

    item->Column = *Column;
    item->DisplayText = PhCreateString(Column->Text ? Column->Text : L"");
    item->Column.Text = item->DisplayText->Buffer;
    return &item->Column;
}

static VOID PvColumnsFreeColumn(_In_ PPH_TREENEW_COLUMN Column)
{
    PCOLUMNS_DIALOG_ITEM item = CONTAINING_RECORD(Column, COLUMNS_DIALOG_ITEM, Column);

    PhDereferenceObject(item->DisplayText);
    PhFree(item);
}

INT_PTR CALLBACK PvColumnsDlgProc(
    _In_ HWND hwndDlg,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    );

/**
 * Shows the column chooser dialog for a control.
 *
 * \param ParentWindowHandle Parent window for the dialog.
 * \param ControlHandle The handle to the control.
 * \param Type The type of the control.
 */
VOID PvShowChooseColumnsDialog(
    _In_ HWND ParentWindowHandle,
    _In_ HWND ControlHandle,
    _In_ ULONG Type
    )
{
    COLUMNS_DIALOG_CONTEXT context;

    memset(&context, 0, sizeof(COLUMNS_DIALOG_CONTEXT));
    context.ControlHandle = ControlHandle;
    context.Type = Type;

    if (Type == PV_CONTROL_TYPE_TREE_NEW)
        context.Columns = PhCreateList(TreeNew_GetColumnCount(ControlHandle));
    else
        return;

    PhDialogBox(
        PhInstanceHandle,
        MAKEINTRESOURCE(IDD_CHOOSECOLUMNS),
        ParentWindowHandle,
        PvColumnsDlgProc,
        &context
        );

    for (ULONG i = 0; i < context.Columns->Count; i++)
        PvColumnsFreeColumn(context.Columns->Items[i]);

    PhDereferenceObject(context.Columns);
}

/**
 * Compares the display index of two columns for sorting.
 *
 * \param Context Optional callback context.
 * \param elem1 First column pointer.
 * \param elem2 Second column pointer.
 * \return Comparison result.
 */
static int __cdecl PvColumnsCompareDisplayIndexTn(
    _In_ const void* Context,
    _In_ const void* elem1,
    _In_ const void* elem2
    )
{
    PPH_TREENEW_COLUMN column1 = *(PPH_TREENEW_COLUMN*)elem1;
    PPH_TREENEW_COLUMN column2 = *(PPH_TREENEW_COLUMN*)elem2;

    return uintcmp(column1->DisplayIndex, column2->DisplayIndex);
}

/**
 * Compares the names of two inactive columns alphabetically.
 *
 * \param Context Optional callback context.
 * \param elem1 First string pointer.
 * \param elem2 Second string pointer.
 * \return Comparison result.
 */
static int __cdecl PvInactiveColumnsCompareNameTn(
    _In_ const void* Context,
    _In_ const void* elem1,
    _In_ const void* elem2
    )
{
    PPH_TREENEW_COLUMN column1 = *(PPH_TREENEW_COLUMN*)elem1;
    PPH_TREENEW_COLUMN column2 = *(PPH_TREENEW_COLUMN*)elem2;
    INT result = PhCompareStringZ(column1->Text, column2->Text, FALSE);

    return result ? result : uintcmp(column1->Id, column2->Id);
}

/**
 * Retrieves the stable column descriptor stored in a list-box row.
 *
 * Display labels are used only for rendering and search, never identity.
 */
static PPH_TREENEW_COLUMN PvColumnsGetItem(
    _In_ HWND ListBoxHandle,
    _In_ LONG Index
    )
{
    LRESULT data = ListBox_GetItemData(ListBoxHandle, Index);

    return data == LB_ERR ? NULL : (PPH_TREENEW_COLUMN)data;
}

static LONG PvColumnsInsertItem(
    _In_ HWND ListBoxHandle,
    _In_ LONG Index,
    _In_ PPH_TREENEW_COLUMN Column
    )
{
    return (LONG)ListBox_InsertItemData(ListBoxHandle, Index, Column);
}

/**
 * Gets the current message font for a window.
 *
 * \param hwnd The window handle.
 * \return The handle to the font, or NULL on failure.
 */
static HFONT PvColumnsGetCurrentFont(
    _In_ HWND hwnd
    )
{
    NONCLIENTMETRICS metrics = { sizeof(NONCLIENTMETRICS) };
    HFONT font;
    LONG dpiValue;

    dpiValue = PhGetWindowDpi(hwnd);

    if (PhGetSystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(NONCLIENTMETRICS), &metrics, dpiValue))
        font = CreateFontIndirect(&metrics.lfMessageFont);
    else
        font = NULL;

    return font;
}

/**
 * Matches words from a search string against a target string.
 *
 * \param SearchboxText The search string.
 * \param Text The target string.
 * \return TRUE if a match is found, FALSE otherwise.
 */
BOOLEAN PvColumnsWordMatchStringRef(
    _In_ PPH_STRING SearchboxText,
    _In_ PPH_STRINGREF Text
    )
{
    PH_STRINGREF part;
    PH_STRINGREF remainingPart;

    remainingPart = SearchboxText->sr;

    while (remainingPart.Length)
    {
        PhSplitStringRefAtChar(&remainingPart, L'|', &part, &remainingPart);

        if (part.Length)
        {
            if (PhFindStringInStringRef(Text, &part, TRUE) != SIZE_MAX)
                return TRUE;
        }
    }

    return FALSE;
}

/**
 * Resets a list box and populates it with items, optionally sorting and filtering them.
 *
 * \param ListBoxHandle The handle to the list box control.
 * \param SearchMatchHandle The search control match handle for filtering.
 * \param Array The list containing the items to display.
 * \param CompareFunction Optional comparison function for sorting.
 */
VOID PvColumnsResetListBox(
    _In_ HWND ListBoxHandle,
    _In_ ULONG_PTR SearchMatchHandle,
    _In_ PPH_LIST Array,
    _In_opt_ PVOID CompareFunction
    )
{
    SendMessage(ListBoxHandle, WM_SETREDRAW, FALSE, 0);

    ListBox_ResetContent(ListBoxHandle);

    if (CompareFunction)
        qsort_s(Array->Items, Array->Count, sizeof(ULONG_PTR), CompareFunction, NULL);

    if (!SearchMatchHandle)
    {
        for (ULONG i = 0; i < Array->Count; i++)
        {
            PvColumnsInsertItem(ListBoxHandle, i, Array->Items[i]);
        }
    }
    else
    {
        ULONG index = 0;

        for (ULONG i = 0; i < Array->Count; i++)
        {
            PH_STRINGREF text;
            BOOLEAN matched;

            PhInitializeStringRefLongHint(&text, ((PPH_TREENEW_COLUMN)Array->Items[i])->Text);
            matched = PvSearchControlMatch(SearchMatchHandle, &text);

            if (PvSearchControlMatchResult(SearchMatchHandle, matched))
            {
                PvColumnsInsertItem(ListBoxHandle, index, Array->Items[i]);
                index++;
            }
        }
    }

    SendMessage(ListBoxHandle, WM_SETREDRAW, TRUE, 0);
}

// Filtered rows need not be adjacent in the complete column array. Resolve
// both rows through their descriptors before changing the persistent order.
static VOID PvColumnsMoveActiveItem(
    _In_ PCOLUMNS_DIALOG_CONTEXT Context,
    _In_ HWND DialogHandle,
    _In_ BOOLEAN MoveDown
    )
{
    LONG selection = ListBox_GetCurSel(Context->ActiveWindowHandle);
    LONG count = ListBox_GetCount(Context->ActiveWindowHandle);
    LONG target;
    PPH_TREENEW_COLUMN column;
    PPH_TREENEW_COLUMN targetColumn;
    ULONG arrayFrom;
    ULONG arrayTo;

    if (selection == LB_ERR || (!MoveDown && selection == 0) ||
        (MoveDown && selection >= count - 1))
        return;

    target = MoveDown ? selection + 1 : selection - 1;
    column = PvColumnsGetItem(Context->ActiveWindowHandle, selection);
    targetColumn = PvColumnsGetItem(Context->ActiveWindowHandle, target);

    if (!column || !targetColumn)
        return;

    arrayFrom = PhFindItemList(Context->ActiveListArray, column);
    arrayTo = PhFindItemList(Context->ActiveListArray, targetColumn);

    if (arrayFrom == ULONG_MAX || arrayTo == ULONG_MAX)
        return;

    if (MoveDown)
        arrayTo++;
    PhRemoveItemsList(Context->ActiveListArray, arrayFrom, 1);
    if (arrayTo > arrayFrom)
        arrayTo--;
    PhInsertItemList(Context->ActiveListArray, arrayTo, column);

    ListBox_DeleteString(Context->ActiveWindowHandle, selection);
    PvColumnsInsertItem(Context->ActiveWindowHandle, target, column);
    ListBox_SetCurSel(Context->ActiveWindowHandle, target);
    EnableWindow(GetDlgItem(DialogHandle, IDC_MOVEUP), target != 0);
    EnableWindow(GetDlgItem(DialogHandle, IDC_MOVEDOWN), target != count - 1);
}

/**
 * Sets the height of the list boxes based on the current DPI.
 *
 * \param context The columns dialog context.
 * \param hwndDlg The dialog window handle.
 */
VOID PvSetListHeight(
    _In_ PCOLUMNS_DIALOG_CONTEXT context,
    _In_ HWND hwndDlg
    )
{
    LONG dpiValue;

    dpiValue = PhGetWindowDpi(hwndDlg);

    ListBox_SetItemHeight(context->InactiveWindowHandle, 0, PhScaleToDisplay(16, dpiValue));
    ListBox_SetItemHeight(context->ActiveWindowHandle, 0, PhScaleToDisplay(16, dpiValue));
}

/**
 * Callback for the inactive columns search control.
 *
 * \param MatchHandle The search control match handle.
 * \param Context The columns dialog context.
 */
_Function_class_(PH_SEARCHCONTROL_CALLBACK)
VOID NTAPI PvpInactiveColumnsSearchControlCallback(
    _In_ ULONG_PTR MatchHandle,
    _In_opt_ PVOID Context
    )
{
    PCOLUMNS_DIALOG_CONTEXT context = Context;

    assert(context);

    PvColumnsResetListBox(
        context->InactiveWindowHandle,
        MatchHandle,
        context->InactiveListArray,
        PvInactiveColumnsCompareNameTn
        );
}

/**
 * Callback for the active columns search control.
 *
 * \param MatchHandle The search control match handle.
 * \param Context The columns dialog context.
 */
_Function_class_(PH_SEARCHCONTROL_CALLBACK)
VOID NTAPI PvpActiveColumnsSearchControlCallback(
    _In_ ULONG_PTR MatchHandle,
    _In_opt_ PVOID Context
    )
{
    PCOLUMNS_DIALOG_CONTEXT context = Context;

    assert(context);

    PvColumnsResetListBox(
        context->ActiveWindowHandle,
        MatchHandle,
        context->ActiveListArray,
        NULL
        );
}

/**
 * The dialog procedure for the column chooser dialog.
 *
 * \param hwndDlg The handle to the dialog window.
 * \param uMsg The window message.
 * \param wParam Additional message-specific information.
 * \param lParam Additional message-specific information.
 * \return INT_PTR Dialog return value.
 */
INT_PTR CALLBACK PvColumnsDlgProc(
    _In_ HWND hwndDlg,
    _In_ UINT uMsg,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
    PCOLUMNS_DIALOG_CONTEXT context = NULL;

    if (uMsg == WM_INITDIALOG)
    {
        context = (PCOLUMNS_DIALOG_CONTEXT)lParam;
        PhSetWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT, context);
    }
    else
    {
        context = PhGetWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT);
    }

    if (!context)
        return FALSE;

    switch (uMsg)
    {
    case WM_INITDIALOG:
        {
            ULONG count;
            ULONG total;
            ULONG i;
            PPH_LIST displayOrderList = NULL;

            PhCenterWindow(hwndDlg, GetParent(hwndDlg));
            SendMessage(hwndDlg, WM_SETICON, ICON_SMALL, (LPARAM)PvImageSmallIcon);
            SendMessage(hwndDlg, WM_SETICON, ICON_BIG, (LPARAM)PvImageLargeIcon);

            context->InactiveWindowHandle = GetDlgItem(hwndDlg, IDC_INACTIVE);
            context->ActiveWindowHandle = GetDlgItem(hwndDlg, IDC_ACTIVE);
            context->SearchInactiveHandle = GetDlgItem(hwndDlg, IDC_SEARCH);
            context->SearchActiveHandle = GetDlgItem(hwndDlg, IDC_FILTER);
            context->InactiveListArray = PhCreateList(1);
            context->ActiveListArray = PhCreateList(1);
            context->ControlFont = PvColumnsGetCurrentFont(hwndDlg);

            PvCreateSearchControl(
                hwndDlg,
                context->SearchInactiveHandle,
                L"Inactive columns...",
                PvpInactiveColumnsSearchControlCallback,
                context
                );

            PvCreateSearchControl(
                hwndDlg,
                context->SearchActiveHandle,
                L"Active columns...",
                PvpActiveColumnsSearchControlCallback,
                context
                );

            PvSetListHeight(context, hwndDlg);

            Button_Enable(GetDlgItem(hwndDlg, IDC_HIDE), FALSE);
            Button_Enable(GetDlgItem(hwndDlg, IDC_SHOW), FALSE);
            Button_Enable(GetDlgItem(hwndDlg, IDC_MOVEUP), FALSE);
            Button_Enable(GetDlgItem(hwndDlg, IDC_MOVEDOWN), FALSE);

            if (PhEnableThemeSupport)
            {
                context->BrushNormal = CreateSolidBrush(PhThemeWindowBackgroundColor);
                context->BrushHot = CreateSolidBrush(PhThemeWindowHighlightColor);
                context->BrushPushed = CreateSolidBrush(PhThemeWindowHighlight2Color);
                context->TextColor = PhThemeWindowTextColor;
            }
            else
            {
                context->BrushNormal = GetSysColorBrush(COLOR_WINDOW);
                context->BrushHot = CreateSolidBrush(RGB(145, 201, 247));
                context->BrushPushed = CreateSolidBrush(RGB(153, 209, 255));
                context->TextColor = GetSysColor(COLOR_WINDOWTEXT);
            }

            if (context->Type == PV_CONTROL_TYPE_TREE_NEW)
            {
                PH_TREENEW_COLUMN column;

                count = 0;
                total = TreeNew_GetColumnCount(context->ControlHandle);
                i = 0;

                displayOrderList = PhCreateList(total);

                while (count < total)
                {
                    if (TreeNew_GetColumn(context->ControlHandle, i, &column))
                    {
                        PPH_TREENEW_COLUMN copy;

                        if (column.Fixed)
                        {
                            i++;
                            total--;
                            continue;
                        }

                        copy = PvColumnsCopyColumn(&column);
                        PhAddItemList(context->Columns, copy);
                        count++;

                        if (column.Visible)
                        {
                            PhAddItemList(displayOrderList, copy);
                        }
                        else
                        {
                            PhAddItemList(context->InactiveListArray, copy);
                        }
                    }

                    i++;
                }

                qsort_s(displayOrderList->Items, displayOrderList->Count, sizeof(PVOID), PvColumnsCompareDisplayIndexTn, NULL);
            }

            PvColumnsResetListBox(
                context->InactiveWindowHandle,
                0,
                context->InactiveListArray,
                PvInactiveColumnsCompareNameTn
                );

            if (displayOrderList)
            {
                for (i = 0; i < displayOrderList->Count; i++)
                {
                    if (context->Type == PV_CONTROL_TYPE_TREE_NEW)
                    {
                        PPH_TREENEW_COLUMN copy = displayOrderList->Items[i];

                        PhAddItemList(context->ActiveListArray, copy);
                        PvColumnsInsertItem(context->ActiveWindowHandle, i, copy);
                    }
                }

                PhDereferenceObject(displayOrderList);
            }

            SendMessage(hwndDlg, WM_COMMAND, MAKEWPARAM(IDC_INACTIVE, LBN_SELCHANGE), (LPARAM)context->InactiveWindowHandle);
            SendMessage(hwndDlg, WM_COMMAND, MAKEWPARAM(IDC_ACTIVE, LBN_SELCHANGE), (LPARAM)context->ActiveWindowHandle);

            PhInitializeWindowTheme(hwndDlg, PhEnableThemeSupport);

            PhSetDialogFocus(hwndDlg, GetDlgItem(hwndDlg, IDCANCEL));
        }
        break;
    case WM_DESTROY:
        {
            if (context->BrushHot)
                DeleteBrush(context->BrushHot);
            if (context->BrushPushed)
                DeleteBrush(context->BrushPushed);
            if (context->ControlFont)
                DeleteFont(context->ControlFont);
            if (context->InactiveListArray)
                PhDereferenceObject(context->InactiveListArray);
            if (context->ActiveListArray)
                PhDereferenceObject(context->ActiveListArray);

            PhRemoveWindowContext(hwndDlg, PH_WINDOW_CONTEXT_DEFAULT);
        }
        break;
    case WM_DPICHANGED:
        {
            HFONT controlFont;

            if (controlFont = PvColumnsGetCurrentFont(hwndDlg))
                PhSwapReferenceFont(&context->ControlFont, NULL, controlFont, FALSE);

            PvSetListHeight(context, hwndDlg);
        }
        break;
    case WM_COMMAND:
        {
            switch (GET_WM_COMMAND_ID(wParam, lParam))
            {
            case IDCANCEL:
                EndDialog(hwndDlg, IDCANCEL);
                break;
            case IDOK:
                {
#define ORDER_LIMIT 200
                    ULONG i;
                    INT orderArray[ORDER_LIMIT];
                    INT maxOrder;

                    memset(orderArray, 0, sizeof(orderArray));
                    maxOrder = 0;

                    if (context->Type == PV_CONTROL_TYPE_TREE_NEW)
                    {
                        // Apply visibility settings and build the order array.

                        TreeNew_SetRedraw(context->ControlHandle, FALSE);

                        for (i = 0; i < context->Columns->Count; i++)
                        {
                            PPH_TREENEW_COLUMN column = context->Columns->Items[i];
                            ULONG index;

                            index = PhFindItemList(context->ActiveListArray, column);
                            column->Visible = index != ULONG_MAX;

                            TreeNew_SetColumn(context->ControlHandle, TN_COLUMN_FLAG_VISIBLE, column);

                            if (column->Visible && index < ORDER_LIMIT)
                            {
                                orderArray[index] = column->Id;

                                if ((ULONG)maxOrder < index + 1)
                                    maxOrder = index + 1;
                            }
                        }

                        // Apply display order.
                        TreeNew_SetColumnOrderArray(context->ControlHandle, maxOrder, orderArray);

                        TreeNew_SetRedraw(context->ControlHandle, TRUE);

                        InvalidateRect(context->ControlHandle, NULL, FALSE);
                    }

                    EndDialog(hwndDlg, IDOK);
                }
                break;
            case IDC_INACTIVE:
                {
                    switch (HIWORD(wParam))
                    {
                    case LBN_DBLCLK:
                        {
                            SendMessage(hwndDlg, WM_COMMAND, IDC_SHOW, 0);
                        }
                        break;
                    case LBN_SELCHANGE:
                        {
                            INT sel = ListBox_GetCurSel(context->InactiveWindowHandle);

                            EnableWindow(GetDlgItem(hwndDlg, IDC_SHOW), sel != LB_ERR);
                        }
                        break;
                    }
                }
                break;
            case IDC_ACTIVE:
                {
                    switch (HIWORD(wParam))
                    {
                    case LBN_DBLCLK:
                        {
                            SendMessage(hwndDlg, WM_COMMAND, IDC_HIDE, 0);
                        }
                        break;
                    case LBN_SELCHANGE:
                        {
                            INT sel = ListBox_GetCurSel(context->ActiveWindowHandle);
                            INT count = ListBox_GetCount(context->ActiveWindowHandle);

                            if (sel != LB_ERR)
                            {
                                EnableWindow(GetDlgItem(hwndDlg, IDC_HIDE), sel != 0);
                                EnableWindow(GetDlgItem(hwndDlg, IDC_MOVEUP), sel != 0);
                                EnableWindow(GetDlgItem(hwndDlg, IDC_MOVEDOWN), sel != count - 1);
                            }
                        }
                        break;
                    }
                }
                break;
            case IDC_SHOW:
                {
                    INT sel;
                    INT count;
                    PPH_TREENEW_COLUMN column;

                    sel = ListBox_GetCurSel(context->InactiveWindowHandle);
                    count = ListBox_GetCount(context->InactiveWindowHandle);

                    if (sel != LB_ERR)
                    {
                        if (column = PvColumnsGetItem(context->InactiveWindowHandle, sel))
                        {
                            ULONG index = PhFindItemList(context->InactiveListArray, column);

                            if (index != ULONG_MAX)
                            {
                                PVOID item = context->InactiveListArray->Items[index];

                                PhRemoveItemsList(context->InactiveListArray, index, 1);
                                PhAddItemList(context->ActiveListArray, item);

                                ListBox_DeleteString(context->InactiveWindowHandle, sel);
                                PvColumnsInsertItem(context->ActiveWindowHandle, ListBox_GetCount(context->ActiveWindowHandle), item);
                            }

                            count--;

                            if (sel >= count - 1)
                                sel = count - 1;

                            if (sel != LB_ERR)
                            {
                                ListBox_SetCurSel(context->InactiveWindowHandle, sel);
                            }
                        }
                    }

                    SendMessage(hwndDlg, WM_COMMAND, MAKEWPARAM(IDC_INACTIVE, LBN_SELCHANGE), (LPARAM)context->InactiveWindowHandle);
                    SendMessage(hwndDlg, WM_COMMAND, MAKEWPARAM(IDC_ACTIVE, LBN_SELCHANGE), (LPARAM)context->ActiveWindowHandle);
                }
                break;
            case IDC_HIDE:
                {
                    INT sel;
                    INT count;
                    PPH_TREENEW_COLUMN column;

                    sel = ListBox_GetCurSel(context->ActiveWindowHandle);
                    count = ListBox_GetCount(context->ActiveWindowHandle);

                    if (sel != LB_ERR)
                    {
                        if (column = PvColumnsGetItem(context->ActiveWindowHandle, sel))
                        {
                            ULONG index = PhFindItemList(context->ActiveListArray, column);

                            if (index != ULONG_MAX)
                            {
                                PVOID item = context->ActiveListArray->Items[index];

                                // Remove from active array, insert into inactive
                                PhRemoveItemsList(context->ActiveListArray, index, 1);
                                PhAddItemList(context->InactiveListArray, item);

                                // Sort inactive list with new entry
                                qsort_s(context->InactiveListArray->Items, context->InactiveListArray->Count, sizeof(ULONG_PTR), PvInactiveColumnsCompareNameTn, NULL);
                                // Find index of new entry in inactive list
                                ULONG lb_index = PhFindItemList(context->InactiveListArray, item);

                                // Delete from active list
                                ListBox_DeleteString(context->ActiveWindowHandle, sel);
                                // Add to list in the same position as the inactive list
                                PvColumnsInsertItem(context->InactiveWindowHandle, lb_index, item);

                                PvColumnsResetListBox(context->InactiveWindowHandle, 0, context->InactiveListArray, PvInactiveColumnsCompareNameTn);
                            }

                            count--;

                            if (sel >= count - 1)
                                sel = count - 1;

                            if (sel != LB_ERR)
                            {
                                ListBox_SetCurSel(context->ActiveWindowHandle, sel);
                            }
                        }
                    }

                    SendMessage(hwndDlg, WM_COMMAND, MAKEWPARAM(IDC_INACTIVE, LBN_SELCHANGE), (LPARAM)context->InactiveWindowHandle);
                    SendMessage(hwndDlg, WM_COMMAND, MAKEWPARAM(IDC_ACTIVE, LBN_SELCHANGE), (LPARAM)context->ActiveWindowHandle);
                }
                break;
            case IDC_MOVEUP:
                PvColumnsMoveActiveItem(context, hwndDlg, FALSE);
                break;
            case IDC_MOVEDOWN:
                PvColumnsMoveActiveItem(context, hwndDlg, TRUE);
                break;
            }
        }
        break;
    case WM_DRAWITEM:
        {
            LPDRAWITEMSTRUCT drawInfo = (LPDRAWITEMSTRUCT)lParam;

            if (
                drawInfo->hwndItem == context->InactiveWindowHandle ||
                drawInfo->hwndItem == context->ActiveWindowHandle
                )
            {
                HDC bufferDc;
                HBITMAP bufferBitmap;
                HBITMAP oldBufferBitmap;
                PCWSTR string;
                PPH_TREENEW_COLUMN column;
                RECT bufferRect =
                {
                    0, 0,
                    drawInfo->rcItem.right - drawInfo->rcItem.left,
                    drawInfo->rcItem.bottom - drawInfo->rcItem.top
                };
                BOOLEAN isSelected = (drawInfo->itemState & ODS_SELECTED) == ODS_SELECTED;
                BOOLEAN isFocused = (drawInfo->itemState & ODS_FOCUS) == ODS_FOCUS;

                if (drawInfo->itemID == LB_ERR)
                    break;

                if (!(column = PvColumnsGetItem(drawInfo->hwndItem, drawInfo->itemID)))
                    break;

                string = column->Text;

                bufferDc = CreateCompatibleDC(drawInfo->hDC);
                bufferBitmap = PhCreateDIBSection(drawInfo->hDC, PHBF_TOPDOWNDIB, bufferRect.right, bufferRect.bottom, NULL);

                oldBufferBitmap = SelectBitmap(bufferDc, bufferBitmap);
                SelectFont(bufferDc, context->ControlFont);
                SetBkMode(bufferDc, TRANSPARENT);

                if (isSelected || isFocused)
                {
                    FillRect(bufferDc, &bufferRect, context->BrushHot);
                    //FrameRect(bufferDc, &bufferRect, PhGetStockBrush(BLACK_BRUSH));
                    SetTextColor(bufferDc, context->TextColor);
                }
                else
                {
                    FillRect(bufferDc, &bufferRect, context->BrushNormal);
                    //FrameRect(bufferDc, &bufferRect, GetSysColorBrush(COLOR_HIGHLIGHTTEXT));
                    SetTextColor(bufferDc, context->TextColor);
                }

                bufferRect.left += 5;
                DrawText(
                    bufferDc,
                    string,
                    -1,
                    &bufferRect,
                    DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOCLIP
                    );
                bufferRect.left -= 5;

                BitBlt(
                    drawInfo->hDC,
                    drawInfo->rcItem.left,
                    drawInfo->rcItem.top,
                    drawInfo->rcItem.right,
                    drawInfo->rcItem.bottom,
                    bufferDc,
                    0,
                    0,
                    SRCCOPY
                    );

                SelectBitmap(bufferDc, oldBufferBitmap);
                DeleteBitmap(bufferBitmap);
                DeleteDC(bufferDc);

                return TRUE;
            }
        }
        break;
    }

    return FALSE;
}
