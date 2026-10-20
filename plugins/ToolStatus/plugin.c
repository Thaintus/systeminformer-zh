/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2010-2016
 *     dmex    2011-2023
 *
 */

#include "toolstatus.h"
#include <toolstatusintf.h>

ULONG_PTR PluginInterfaceGetSearchMatchHandle(
    VOID
    );

VOID PluginInterfaceRegisterTabSearch(
    _In_ LONG TabIndex,
    _In_ PCPH_STRINGREF BannerText
    );

PTOOLSTATUS_TAB_INFO PluginInterfaceRegisterTabInfo(
    _In_ LONG TabIndex,
    _In_opt_ PCPH_STRINGREF BannerText
    );

typedef struct _TOOLSTATUS_TAB_ENTRY
{
    TOOLSTATUS_TAB_INFO Info;
    PPH_MAIN_TAB_PAGE Page;
} TOOLSTATUS_TAB_ENTRY, *PTOOLSTATUS_TAB_ENTRY;

static PPH_LIST TabInfoList = NULL;
static PH_CALLBACK_DECLARE(PluginInterfaceSearchChangedEvent);

CONST TOOLSTATUS_INTERFACE PluginInterface =
{
    TOOLSTATUS_INTERFACE_VERSION,
    PluginInterfaceGetSearchMatchHandle,
    SearchWordMatchStringRefCallback,
    PluginInterfaceRegisterTabSearch,
    &PluginInterfaceSearchChangedEvent,
    PluginInterfaceRegisterTabInfo,
    ToolbarRegisterGraph
};

VOID PluginInterfaceInitialize(
    VOID
    )
{
    TabInfoList = PhCreateList(3);
}

ULONG_PTR PluginInterfaceGetSearchMatchHandle(
    VOID
    )
{
    return SearchMatchHandle;
}

VOID PluginInterfaceInvokeSearchChangedEvent(
    _In_ ULONG_PTR Context
    )
{
    PhInvokeCallback(&PluginInterfaceSearchChangedEvent, (PVOID)Context);
}

VOID PluginInterfaceRegisterTabSearch(
    _In_ LONG TabIndex,
    _In_ PCPH_STRINGREF BannerText
    )
{
    PluginInterfaceRegisterTabInfo(TabIndex, BannerText);
}

PTOOLSTATUS_TAB_INFO PluginInterfaceRegisterTabInfo(
    _In_ LONG TabIndex,
    _In_opt_ PCPH_STRINGREF BannerText
    )
{
    PTOOLSTATUS_TAB_ENTRY entry;
    PPH_MAIN_TAB_PAGE page = SystemInformer_GetTabPage(TabIndex);

    for (ULONG i = 0; i < TabInfoList->Count; i++)
    {
        entry = TabInfoList->Items[i];
        if (page ? entry->Page == page : !entry->Page && entry->Info.Index == (ULONG)TabIndex)
        {
            entry->Info.Index = TabIndex;
            entry->Info.BannerText = BannerText;
            return &entry->Info;
        }
    }

    // Keep published tab information at a stable address for the process lifetime. (dmex)
    entry = PhAllocateZero(sizeof(TOOLSTATUS_TAB_ENTRY));
    entry->Page = page;
    entry->Info.Index = TabIndex;
    entry->Info.BannerText = BannerText;
    PhAddItemList(TabInfoList, entry);
    return &entry->Info;
}

PTOOLSTATUS_TAB_INFO FindTabInfo(
    _In_ LONG TabIndex
    )
{
    PPH_MAIN_TAB_PAGE page = SystemInformer_GetTabPage(TabIndex);

    for (ULONG i = 0; i < TabInfoList->Count; i++)
    {
        PTOOLSTATUS_TAB_ENTRY entry = TabInfoList->Items[i];

        if (page ? entry->Page == page : !entry->Page && entry->Info.Index == (ULONG)TabIndex)
        {
            entry->Info.Index = TabIndex;
            return &entry->Info;
        }
    }

    return NULL;
}

HWND GetTabIndexTreeNewHandle(
    _In_ LONG TabIndex
    )
{
    PTOOLSTATUS_TAB_INFO tabInfo;

    if ((tabInfo = FindTabInfo(TabIndex)) && tabInfo->GetTreeNewHandle)
    {
        return tabInfo->GetTreeNewHandle();
    }

    return NULL;
}

PPH_STRING GetTabIndexBannerText(
    _In_ LONG TabIndex,
    _In_opt_ PCPH_STRINGREF AppendString
    )
{
    PTOOLSTATUS_TAB_INFO tabInfo;

    if ((tabInfo = FindTabInfo(TabIndex)) && tabInfo->BannerText)
    {
        PH_STRINGREF displayText = PhLocalizeStringRef(tabInfo->BannerText);

        if (AppendString)
            return PhConcatStringRef2(&displayText, AppendString);
        else
            return PhCreateString2(&displayText);
    }

    return NULL;
}
