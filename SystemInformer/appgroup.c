/* Shared application headers for the service, connection and disk detail views */
#include <phapp.h>
#include <procgrp.h>
#include <colmgr.h>
#include <phplug.h>
#include <emenu.h>
#include <cpysave.h>
#include <math.h>

typedef struct _PHP_APPLICATION_TREE_GROUP
{
    PH_TREENEW_NODE Node;
    PPH_STRING Key;
    PPH_STRING Name;
    PPH_STRING Label;
    PPH_LIST Children;
    PPH_LIST Values;
    ULONG ValueCount;
    ULONG LabelCount;
    ULONG PopupDepth;
} PHP_APPLICATION_TREE_GROUP, *PPHP_APPLICATION_TREE_GROUP;

typedef struct _PH_APPLICATION_TREE_GROUPING
{
    PH_APPLICATION_TREE_CONFIG Config;
    PPH_HASHTABLE Groups;
    PPH_LIST Roots;
    PPH_HASHTABLE Index;
    ULONG SortColumn;
    PH_SORT_ORDER SortOrder;
    PCWSTR LabelPattern;
    BOOLEAN ForwardingRoot;
    BOOLEAN Destroying;
    BOOLEAN ResourceColumnsShown;
} PH_APPLICATION_TREE_GROUPING;

static PPH_LIST PhpApplicationTreeViews;
static PPH_OBJECT_TYPE PhpApplicationTreeGroupingType;
static VOID NTAPI PhpDeleteApplicationTreeGroupingObject(_In_ PVOID Object, _In_ ULONG Flags);

static VOID PhpClearApplicationTreeValues(_In_ PPHP_APPLICATION_TREE_GROUP Group)
{
    for (ULONG i = 0; i < Group->ValueCount; i++)
    {
        PPH_APPLICATION_GROUP_VALUE value = Group->Values->Items[i];

        PhClearReference(&value->String);
    }
    Group->ValueCount = 0;
}

static VOID PhpDestroyApplicationTreeGroup(_In_ PPHP_APPLICATION_TREE_GROUP Group)
{
    PhpClearApplicationTreeValues(Group);
    if (Group->Values)
    {
        for (ULONG i = 0; i < Group->Values->Count; i++)
            PhFree(Group->Values->Items[i]);
        PhDereferenceObject(Group->Values);
    }

    PhClearReference(&Group->Label);
    PhDereferenceObject(Group->Key);
    PhDereferenceObject(Group->Name);
    PhDereferenceObject(Group->Children);
    PhFree(Group);
}

static PPH_STRING PhpFormatApplicationTreeValue(_In_ PPH_APPLICATION_GROUP_VALUE Value)
{
    PH_FORMAT format[2];

    if (Value->Type == PhApplicationGroupValueNone)
        return NULL;
    if (!Value->Available)
        return PhCreateString(PhLocalizeString(L"N/A"));

    switch (Value->Type)
    {
    case PhApplicationGroupValueCount:
        PhInitFormatI64UGroupDigits(&format[0], Value->Integer);
        return PhFormat(format, 1, 0);
    case PhApplicationGroupValueSize:
        return PhFormatSize(Value->Integer, ULONG_MAX);
    case PhApplicationGroupValueRate:
        PhInitFormatSize(&format[0], Value->Integer);
        PhInitFormatS(&format[1], L"/s");
        return PhFormat(format, 2, 0);
    case PhApplicationGroupValuePercent:
        PhInitFormatF(&format[0], Value->Decimal * 100, 2);
        PhInitFormatC(&format[1], L'%');
        return PhFormat(format, 2, 0);
    case PhApplicationGroupValueDecimal:
        PhInitFormatF(&format[0], Value->Decimal, 2);
        return PhFormat(format, 1, 0);
    default:
        return NULL;
    }
}

static PPH_APPLICATION_GROUP_VALUE PhpQueryApplicationTreeValue(
    _In_ PPH_APPLICATION_TREE_GROUPING Grouping,
    _In_ PPHP_APPLICATION_TREE_GROUP Group,
    _In_ ULONG Column
    )
{
    PPH_APPLICATION_GROUP_VALUE value;

    for (ULONG i = 0; i < Group->ValueCount; i++)
    {
        value = Group->Values->Items[i];
        if (value->Column == Column)
            return value;
    }

    // Reuse the slots, never the previous sample or its display string.
    if (!Group->Values)
        Group->Values = PhCreateList(4);
    if (Group->ValueCount == Group->Values->Count)
        PhAddItemList(Group->Values, PhAllocate(sizeof(PH_APPLICATION_GROUP_VALUE)));
    value = Group->Values->Items[Group->ValueCount++];
    memset(value, 0, sizeof(PH_APPLICATION_GROUP_VALUE));
    value->Column = Column;
    value->Available = TRUE;
    if (Column < Grouping->Config.NativeColumnCount)
    {
        if (Grouping->Config.ValueCallback)
            Grouping->Config.ValueCallback(Group->Children, value, Grouping->Config.Context);
    }
    else if (Grouping->Config.ColumnManager)
    {
        PH_TREENEW_COLUMN column;

        if (TreeNew_GetColumn(Grouping->Config.TreeHandle, Column, &column) && column.Context)
        {
            PPH_CM_COLUMN pluginColumn = column.Context;
            PH_PLUGIN_APPLICATION_GROUP_VALUE query;

            memset(&query, 0, sizeof(query));
            query.SubId = pluginColumn->SubId;
            query.View = Grouping->Config.View;
            query.Nodes = Group->Children;
            PhInvokeCallback(PhGetPluginCallback(pluginColumn->Plugin, PluginCallbackApplicationGroupValue), &query);
            value->Type = query.Type;
            value->Integer = query.Integer;
            value->Decimal = query.Decimal;
            value->Available = query.Available;
        }
    }
    if (value->Type == PhApplicationGroupValueText && !value->Available)
    {
        PhMoveReference(&value->String, PhCreateString(PhLocalizeString(L"N/A")));
    }
    else if (value->Type != PhApplicationGroupValueText)
    {
        if ((value->Type == PhApplicationGroupValuePercent || value->Type == PhApplicationGroupValueDecimal) &&
            !isfinite(value->Decimal))
        {
            value->Available = FALSE;
            value->Decimal = 0;
        }
        // 数值排序只缓存采样值，显示单元格时再分配格式化文本
        PhClearReference(&value->String);
    }
    return value;
}

static int __cdecl PhpCompareApplicationTreeGroups(
    _In_ PVOID Context,
    _In_ const void *A,
    _In_ const void *B
    )
{
    PPH_APPLICATION_TREE_GROUPING grouping = Context;
    PPHP_APPLICATION_TREE_GROUP a = *(PPHP_APPLICATION_TREE_GROUP *)A;
    PPHP_APPLICATION_TREE_GROUP b = *(PPHP_APPLICATION_TREE_GROUP *)B;
    LONG result = 0;

    if (grouping->SortOrder != NoSortOrder && grouping->SortColumn != grouping->Config.NameColumn)
    {
        PPH_APPLICATION_GROUP_VALUE av = PhpQueryApplicationTreeValue(grouping, a, grouping->SortColumn);
        PPH_APPLICATION_GROUP_VALUE bv = PhpQueryApplicationTreeValue(grouping, b, grouping->SortColumn);

        result = intcmp(av->Type, bv->Type);
        if (!result && av->Available != bv->Available)
            result = av->Available ? 1 : -1;
        if (!result && av->Available)
        {
            switch (av->Type)
            {
            case PhApplicationGroupValueCount:
            case PhApplicationGroupValueSize:
            case PhApplicationGroupValueRate:
                result = uint64cmp(av->Integer, bv->Integer);
                break;
            case PhApplicationGroupValuePercent:
            case PhApplicationGroupValueDecimal:
                result = singlecmp(av->Decimal, bv->Decimal);
                break;
            case PhApplicationGroupValueText:
                result = PhCompareStringWithNull(av->String, bv->String, TRUE);
                break;
            }
        }
    }
    if (!result)
        result = PhCompareString(a->Name, b->Name, TRUE);
    if (!result)
        result = PhCompareString(a->Key, b->Key, TRUE);
    return PhModifySort(result, grouping->SortOrder);
}

static BOOLEAN NTAPI PhpApplicationTreeKeyEqual(_In_ PVOID A, _In_ PVOID B)
{
    return PhEqualString(((PPH_KEY_VALUE_PAIR)A)->Key, ((PPH_KEY_VALUE_PAIR)B)->Key, TRUE);
}

static ULONG NTAPI PhpApplicationTreeKeyHash(_In_ PVOID Entry)
{
    PCPH_STRINGREF key = &((PPH_STRING)((PPH_KEY_VALUE_PAIR)Entry)->Key)->sr;

    return PhHashStringRefEx(key, TRUE, PH_STRING_HASH_X65599);
}

static VOID PhpShowApplicationTreeResourceColumns(_In_ PPH_APPLICATION_TREE_GROUPING Grouping)
{
    PPH_CM_MANAGER manager = Grouping->Config.ColumnManager;

    if (!manager || Grouping->ResourceColumnsShown || !Grouping->Config.Nodes->Count)
        return;
    Grouping->ResourceColumnsShown = TRUE;
    for (ULONG id = manager->MinId; id < manager->NextId; id++)
    {
        PH_TREENEW_COLUMN column;
        PPH_CM_COLUMN pluginColumn;
        PH_PLUGIN_APPLICATION_GROUP_VALUE query;

        if (!TreeNew_GetColumn(Grouping->Config.TreeHandle, id, &column) || column.Visible || !column.Context)
            continue;
        pluginColumn = column.Context;
        memset(&query, 0, sizeof(query));
        query.SubId = pluginColumn->SubId;
        query.View = Grouping->Config.View;
        PhInvokeCallback(PhGetPluginCallback(pluginColumn->Plugin, PluginCallbackApplicationGroupValue), &query);
        if (query.DefaultVisible)
        {
            column.Visible = TRUE;
            TreeNew_SetColumn(Grouping->Config.TreeHandle, TN_COLUMN_FLAG_VISIBLE, &column);
        }
    }
}

static VOID PhpRebuildApplicationTreeGroups(_In_ PPH_APPLICATION_TREE_GROUPING Grouping)
{
    PH_HASHTABLE_ENUM_CONTEXT enumerator;
    PPH_KEY_VALUE_PAIR entry;
    PCWSTR pattern;

    PhpShowApplicationTreeResourceColumns(Grouping);

    // Let the native view sort only its canonical records, never our synthetic headers
    if (Grouping->SortOrder != NoSortOrder)
    {
        PH_TREENEW_GET_CHILDREN children = { 0 };

        Grouping->ForwardingRoot = TRUE;
        Grouping->Config.NativeCallback(Grouping->Config.TreeHandle, TreeNewGetChildren, &children, NULL,
            Grouping->Config.Context);
        Grouping->ForwardingRoot = FALSE;
    }

    PhClearHashtable(Grouping->Index);
    PhClearList(Grouping->Roots);
    PhBeginEnumHashtable(Grouping->Groups, &enumerator);
    while (entry = PhNextEnumHashtable(&enumerator))
    {
        PPHP_APPLICATION_TREE_GROUP group = entry->Value;

        PhClearList(group->Children);
        PhpClearApplicationTreeValues(group);
    }

    for (ULONG i = 0; i < Grouping->Config.Nodes->Count; i++)
    {
        PPH_TREENEW_NODE node = Grouping->Config.Nodes->Items[i];
        PPH_STRING key = NULL;
        PPH_STRING name = NULL;
        PH_KEY_VALUE_PAIR lookup;
        PPHP_APPLICATION_TREE_GROUP group;

        if (!node->Visible || PhFindItemSimpleHashtable2(Grouping->Index, node))
            continue;
        Grouping->Config.IdentityCallback(node, &key, &name, Grouping->Config.Context);
        if (!key || !name)
        {
            PH_TREENEW_GET_CELL_TEXT cell = { 0 };

            cell.Node = node;
            cell.Id = Grouping->Config.NameColumn;
            Grouping->Config.NativeCallback(Grouping->Config.TreeHandle, TreeNewGetCellText, &cell, NULL,
                Grouping->Config.Context);
            PhMoveReference(&key, PhFormatString(L"record:%p", node));
            PhMoveReference(&name, PhCreateString2(&cell.Text));
        }

        lookup.Key = key;
        lookup.Value = NULL;
        entry = PhAddEntryHashtableEx(Grouping->Groups, &lookup, NULL);
        if (entry->Value)
        {
            group = entry->Value;
            if (group->Label && !PhEqualString(group->Name, name, FALSE))
                PhClearReference(&group->Label);
            PhMoveReference(&group->Name, name);
            PhDereferenceObject(key);
        }
        else
        {
            group = PhAllocateZero(sizeof(PHP_APPLICATION_TREE_GROUP));
            PhInitializeTreeNewNode(&group->Node);
            group->Node.Expanded = FALSE;
            group->Key = key;
            group->Name = name;
            group->Children = PhCreateList(4);
            entry->Value = group;
        }
        PhAddItemList(group->Children, node);
        PhAddItemSimpleHashtable(Grouping->Index, node, group);
        if (node->Selected)
            group->Node.Expanded = TRUE;
    }

    switch (Grouping->Config.View)
    {
    case PhApplicationGroupServices: pattern = PhLocalizeString(L"%s (%lu services)"); break;
    case PhApplicationGroupNetwork: pattern = PhLocalizeString(L"%s (%lu connections)"); break;
    default: pattern = PhLocalizeString(L"%s (%lu files)"); break;
    }

    PhBeginEnumHashtable(Grouping->Groups, &enumerator);
    while (entry = PhNextEnumHashtable(&enumerator))
    {
        PPHP_APPLICATION_TREE_GROUP group = entry->Value;

        // Keep a disappearing header through the current TreeNew restructure.
        // A nested message loop can rebuild the tree while its menu is open.
        if (!group->Children->Count && !group->Node.Visible && !group->PopupDepth)
        {
            // Removal marks the current slot free without moving subsequent entries.
            if (PhRemoveEntryHashtable(Grouping->Groups, entry))
            {
                PhpDestroyApplicationTreeGroup(group);
                continue;
            }
        }

        group->Node.Visible = group->Children->Count != 0;
        PhAddItemSimpleHashtable(Grouping->Index, &group->Node, group);
        if (!group->Node.Visible)
        {
            group->Node.Selected = FALSE;
            PhClearReference(&group->Label);
            if (group->Children->AllocatedCount > 4)
                PhResizeList(group->Children, 4);
            continue;
        }
        if (!group->Label || group->LabelCount != group->Children->Count || Grouping->LabelPattern != pattern)
        {
            group->LabelCount = group->Children->Count;
            PhMoveReference(&group->Label, PhFormatString(pattern, group->Name->Buffer, group->LabelCount));
        }
        PhAddItemList(Grouping->Roots, group);
    }
    Grouping->LabelPattern = pattern;
    qsort_s(Grouping->Roots->Items, Grouping->Roots->Count, sizeof(PVOID), PhpCompareApplicationTreeGroups, Grouping);
}

PPH_APPLICATION_TREE_GROUPING NTAPI PhCreateApplicationTreeGrouping(_In_ PPH_APPLICATION_TREE_CONFIG Config)
{
    PPH_APPLICATION_TREE_GROUPING grouping;

    if (!PhpApplicationTreeGroupingType)
        PhpApplicationTreeGroupingType = PhCreateObjectType(L"ApplicationTreeGrouping", 0, PhpDeleteApplicationTreeGroupingObject);
    grouping = PhCreateObjectZero(sizeof(PH_APPLICATION_TREE_GROUPING), PhpApplicationTreeGroupingType);

    grouping->Config = *Config;
    grouping->Groups = PhCreateHashtable(sizeof(PH_KEY_VALUE_PAIR), PhpApplicationTreeKeyEqual,
        PhpApplicationTreeKeyHash, 20);
    grouping->Roots = PhCreateList(20);
    grouping->Index = PhCreateSimpleHashtable(100);
    if (!PhpApplicationTreeViews)
        PhpApplicationTreeViews = PhCreateList(4);
    PhAddItemList(PhpApplicationTreeViews, grouping);
    return grouping;
}

VOID NTAPI PhDeleteApplicationTreeGrouping(_In_ PPH_APPLICATION_TREE_GROUPING Grouping)
{
    ULONG index = PhFindItemList(PhpApplicationTreeViews, Grouping);

    if (index != ULONG_MAX)
        PhRemoveItemList(PhpApplicationTreeViews, index);
    if (!PhpApplicationTreeViews->Count)
        PhClearReference(&PhpApplicationTreeViews);
    Grouping->Destroying = TRUE;
    PhDereferenceObject(Grouping);
}

static VOID NTAPI PhpDeleteApplicationTreeGroupingObject(_In_ PVOID Object, _In_ ULONG Flags)
{
    PPH_APPLICATION_TREE_GROUPING Grouping = Object;

    PH_HASHTABLE_ENUM_CONTEXT enumerator;
    PPH_KEY_VALUE_PAIR entry;

    PhBeginEnumHashtable(Grouping->Groups, &enumerator);
    while (entry = PhNextEnumHashtable(&enumerator))
        PhpDestroyApplicationTreeGroup(entry->Value);
    PhDereferenceObject(Grouping->Groups);
    PhDereferenceObject(Grouping->Roots);
    PhDereferenceObject(Grouping->Index);
}

VOID PhRefreshApplicationTreeGroupings(VOID)
{
    if (!PhpApplicationTreeViews)
        return;
    for (ULONG i = 0; i < PhpApplicationTreeViews->Count; i++)
    {
        PPH_APPLICATION_TREE_GROUPING grouping = PhpApplicationTreeViews->Items[i];

        grouping->ResourceColumnsShown = FALSE;

        // Empty group headers are already deselected during the rebuild.
        for (ULONG j = 0; j < grouping->Roots->Count; j++)
            ((PPHP_APPLICATION_TREE_GROUP)grouping->Roots->Items[j])->Node.Selected = FALSE;
        for (ULONG j = 0; j < grouping->Config.Nodes->Count; j++)
            ((PPH_TREENEW_NODE)grouping->Config.Nodes->Items[j])->Selected = FALSE;
        TreeNew_SetFocusNode(grouping->Config.TreeHandle, NULL);
        TreeNew_NodesStructured(grouping->Config.TreeHandle);
    }
}

VOID NTAPI PhExpandApplicationTreeNode(
    _In_opt_ PPH_APPLICATION_TREE_GROUPING Grouping,
    _In_ PPH_TREENEW_NODE Node
    )
{
    PPHP_APPLICATION_TREE_GROUP group;

    if (!Grouping || !PhIsApplicationGroupingEnabled())
        return;
    group = PhFindItemSimpleHashtable2(Grouping->Index, Node);
    if (group && &group->Node != Node && group->Node.Visible && !group->Node.Expanded)
        TreeNew_SetNodeExpanded(Grouping->Config.TreeHandle, &group->Node, TRUE);
}

static PPH_TREENEW_NODE PhpApplicationMessageNode(_In_ PH_TREENEW_MESSAGE Message, _In_opt_ PVOID Parameter)
{
    if (!Parameter)
        return NULL;
    switch (Message)
    {
    case TreeNewIsLeaf: return ((PPH_TREENEW_IS_LEAF)Parameter)->Node;
    case TreeNewGetCellText: return ((PPH_TREENEW_GET_CELL_TEXT)Parameter)->Node;
    case TreeNewGetNodeColor: return ((PPH_TREENEW_GET_NODE_COLOR)Parameter)->Node;
    case TreeNewGetNodeFont: return ((PPH_TREENEW_GET_NODE_FONT)Parameter)->Node;
    case TreeNewGetNodeIcon: return ((PPH_TREENEW_GET_NODE_ICON)Parameter)->Node;
    case TreeNewGetCellTooltip: return ((PPH_TREENEW_GET_CELL_TOOLTIP)Parameter)->Node;
    case TreeNewCustomDraw: return ((PPH_TREENEW_CUSTOM_DRAW)Parameter)->Node;
    case TreeNewNodeExpanding:
    case TreeNewNodeSelecting: return Parameter;
    case TreeNewLeftClick:
    case TreeNewRightClick:
    case TreeNewMiddleClick:
    case TreeNewLeftDoubleClick:
    case TreeNewRightDoubleClick: return ((PPH_TREENEW_MOUSE_EVENT)Parameter)->Node;
    case TreeNewContextMenu: return ((PPH_TREENEW_CONTEXT_MENU)Parameter)->Node;
    default: return NULL;
    }
}

BOOLEAN NTAPI PhHandleApplicationTreeGrouping(
    _In_opt_ PPH_APPLICATION_TREE_GROUPING Grouping,
    _In_ PH_TREENEW_MESSAGE Message,
    _In_opt_ PVOID Parameter1,
    _In_opt_ PVOID Parameter2,
    _In_ ULONG SortColumn,
    _In_ PH_SORT_ORDER SortOrder
    )
{
    PPH_TREENEW_NODE node;
    PPHP_APPLICATION_TREE_GROUP group;

    if (!Grouping || Grouping->Destroying || Grouping->ForwardingRoot || !PhIsApplicationGroupingEnabled())
        return FALSE;
    Grouping->SortColumn = SortColumn;
    Grouping->SortOrder = SortOrder;

    if (Message == TreeNewGetChildren)
    {
        PPH_TREENEW_GET_CHILDREN children = Parameter1;

        if (!children->Node)
        {
            PhpRebuildApplicationTreeGroups(Grouping);
            children->Children = (PPH_TREENEW_NODE *)Grouping->Roots->Items;
            children->NumberOfChildren = Grouping->Roots->Count;
        }
        else
        {
            group = PhFindItemSimpleHashtable2(Grouping->Index, children->Node);
            if (group && &group->Node == children->Node)
            {
                children->Children = (PPH_TREENEW_NODE *)group->Children->Items;
                children->NumberOfChildren = group->Children->Count;
            }
            else
            {
                children->Children = NULL;
                children->NumberOfChildren = 0;
            }
        }
        return TRUE;
    }

    if (Message == TreeNewReorderBegin || Message == TreeNewReorderOver || Message == TreeNewReorderCommit)
    {
        ((PPH_TREENEW_REORDER_EVENT)Parameter1)->Allow = FALSE;
        return TRUE;
    }

    node = PhpApplicationMessageNode(Message, Parameter1);
    if (!node)
        return FALSE;
    group = PhFindItemSimpleHashtable2(Grouping->Index, node);
    if (!group || &group->Node != node)
        return FALSE;

    switch (Message)
    {
    case TreeNewIsLeaf:
        ((PPH_TREENEW_IS_LEAF)Parameter1)->IsLeaf = group->Children->Count == 0;
        break;
    case TreeNewGetCellText:
        {
            PPH_TREENEW_GET_CELL_TEXT cell = Parameter1;

            if (cell->Id == Grouping->Config.NameColumn)
                cell->Text = PhGetStringRef(group->Label);
            else
            {
                PPH_APPLICATION_GROUP_VALUE value = PhpQueryApplicationTreeValue(Grouping, group, cell->Id);

                if (value->Type != PhApplicationGroupValueText && !value->String)
                    value->String = PhpFormatApplicationTreeValue(value);
                cell->Text = PhGetStringRef(value->String);
            }
        }
        break;
    case TreeNewGetNodeIcon:
        {
            PH_TREENEW_GET_NODE_ICON icon = *(PPH_TREENEW_GET_NODE_ICON)Parameter1;

            if (group->Children->Count)
            {
                icon.Node = group->Children->Items[0];
                Grouping->Config.NativeCallback(Grouping->Config.TreeHandle, Message, &icon, Parameter2,
                    Grouping->Config.Context);
                ((PPH_TREENEW_GET_NODE_ICON)Parameter1)->Icon = icon.Icon;
            }
        }
        break;
    case TreeNewGetCellTooltip:
        {
            PPH_TREENEW_GET_CELL_TOOLTIP tooltip = Parameter1;

            tooltip->Text = PhGetStringRef(group->Label);
            if (tooltip->Column && tooltip->Column->Id != Grouping->Config.NameColumn)
            {
                PPH_APPLICATION_GROUP_VALUE value = PhpQueryApplicationTreeValue(Grouping, group, tooltip->Column->Id);

                if (value->Type != PhApplicationGroupValueNone && !value->Available)
                    PhInitializeStringRef(&tooltip->Text,
                        PhLocalizeString(L"Statistics are unavailable. Check monitoring settings and access permissions."));
            }
            tooltip->Unfolding = FALSE;
        }
        break;
    case TreeNewLeftDoubleClick:
        TreeNew_SetNodeExpanded(Grouping->Config.TreeHandle, &group->Node, !group->Node.Expanded);
        break;
    case TreeNewContextMenu:
        {
            PPH_TREENEW_CONTEXT_MENU contextMenu = Parameter1;
            PPH_EMENU menu = PhCreateEMenu();
            PPH_EMENU_ITEM item;

            PhReferenceObject(Grouping);
            group->PopupDepth++;
            PhInsertEMenuItem(menu, PhCreateEMenuItem(0, 1,
                group->Node.Expanded ? PhLocalizeString(L"Collapse") : PhLocalizeString(L"Expand"), NULL, NULL), ULONG_MAX);
            PhInsertEMenuItem(menu, PhCreateEMenuItem(0, 2, PhLocalizeString(L"Copy"), NULL, NULL), ULONG_MAX);
            item = PhShowEMenu(menu, Grouping->Config.TreeHandle, PH_EMENU_SHOW_LEFTRIGHT,
                PH_ALIGN_LEFT | PH_ALIGN_TOP, contextMenu->Location.x, contextMenu->Location.y);
            if (!Grouping->Destroying && group->Node.Visible && item && item->Id == 1)
                TreeNew_SetNodeExpanded(Grouping->Config.TreeHandle, &group->Node, !group->Node.Expanded);
            else if (!Grouping->Destroying && item && item->Id == 2)
            {
                PPH_STRING text = PhGetTreeNewText(Grouping->Config.TreeHandle, 0);

                PhSetClipboardString(Grouping->Config.TreeHandle, &text->sr);
                PhDereferenceObject(text);
            }
            PhDestroyEMenu(menu);
            group->PopupDepth--;
            PhDereferenceObject(Grouping);
        }
        break;
    }
    // Header events never reach native callbacks or plugins that expect real records
    return TRUE;
}
