/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2010-2016
 *     dmex    2017-2022
 *
 */

#ifndef PH_PROCGRP_H
#define PH_PROCGRP_H

// begin_phapppub
typedef struct _PH_PROCESS_GROUP
{
    PPH_PROCESS_ITEM Representative; // An element of Processes (no extra reference added)
    PPH_LIST Processes; // List of PPH_PROCESS_ITEM
    HWND WindowHandle; // Window handle of representative
    PPH_STRING ApplicationKey;
    PPH_STRING ApplicationName;
} PH_PROCESS_GROUP, *PPH_PROCESS_GROUP;

typedef enum _PH_APPLICATION_GROUP_VIEW
{
    PhApplicationGroupProcesses,
    PhApplicationGroupServices,
    PhApplicationGroupNetwork,
    PhApplicationGroupDisk
} PH_APPLICATION_GROUP_VIEW;

typedef enum _PH_APPLICATION_GROUP_VALUE_TYPE
{
    PhApplicationGroupValueNone,
    PhApplicationGroupValueCount,
    PhApplicationGroupValueSize,
    PhApplicationGroupValueRate, // Bytes per second
    PhApplicationGroupValuePercent, // Fraction of one
    PhApplicationGroupValueDecimal,
    PhApplicationGroupValueText
} PH_APPLICATION_GROUP_VALUE_TYPE;

typedef struct _PH_APPLICATION_GROUP_VALUE
{
    ULONG Column;
    PH_APPLICATION_GROUP_VALUE_TYPE Type;
    ULONG64 Integer;
    FLOAT Decimal;
    PPH_STRING String; // An owned reference, released by the grouping view
    BOOLEAN Available;
} PH_APPLICATION_GROUP_VALUE, *PPH_APPLICATION_GROUP_VALUE;

typedef BOOLEAN (NTAPI *PPH_APPLICATION_TREE_IDENTITY_CALLBACK)(
    _In_ PPH_TREENEW_NODE Node,
    _Out_ PPH_STRING *Key,
    _Out_ PPH_STRING *Name,
    _In_opt_ PVOID Context
    );

typedef VOID (NTAPI *PPH_APPLICATION_TREE_VALUE_CALLBACK)(
    _In_ PPH_LIST Nodes,
    _Inout_ PPH_APPLICATION_GROUP_VALUE Value,
    _In_opt_ PVOID Context
    );

typedef struct _PH_APPLICATION_TREE_CONFIG
{
    HWND TreeHandle;
    PH_APPLICATION_GROUP_VIEW View;
    PPH_LIST Nodes; // Canonical nodes, owned by the corresponding native view
    ULONG NameColumn;
    ULONG NativeColumnCount;
    PVOID ColumnManager; // Optional native column manager
    PPH_TREENEW_CALLBACK NativeCallback;
    PPH_APPLICATION_TREE_IDENTITY_CALLBACK IdentityCallback;
    PPH_APPLICATION_TREE_VALUE_CALLBACK ValueCallback;
    PVOID Context;
} PH_APPLICATION_TREE_CONFIG, *PPH_APPLICATION_TREE_CONFIG;

typedef struct _PH_APPLICATION_TREE_GROUPING *PPH_APPLICATION_TREE_GROUPING;

// These grouping APIs are called on the main window thread
PHAPPAPI BOOLEAN NTAPI PhIsApplicationGroupingEnabled(VOID);
PHAPPAPI BOOLEAN NTAPI PhGetProcessApplicationIdentity(
    _In_ PPH_PROCESS_ITEM ProcessItem,
    _Out_ PPH_STRING *Key,
    _Out_ PPH_STRING *Name
    );
PHAPPAPI BOOLEAN NTAPI PhGetFileApplicationIdentity(
    _In_ PPH_STRING FileName,
    _Out_ PPH_STRING *Key,
    _Out_ PPH_STRING *Name
    );
PHAPPAPI BOOLEAN NTAPI PhGetServiceApplicationIdentity(
    _In_ PPH_SERVICE_ITEM ServiceItem,
    _Out_ PPH_STRING *Key,
    _Out_ PPH_STRING *Name
    );
PHAPPAPI BOOLEAN NTAPI PhGetNetworkApplicationIdentity(
    _In_ PPH_NETWORK_ITEM NetworkItem,
    _Out_ PPH_STRING *Key,
    _Out_ PPH_STRING *Name
    );
PHAPPAPI PPH_APPLICATION_TREE_GROUPING NTAPI PhCreateApplicationTreeGrouping(
    _In_ PPH_APPLICATION_TREE_CONFIG Config
    );
PHAPPAPI VOID NTAPI PhDeleteApplicationTreeGrouping(_In_ PPH_APPLICATION_TREE_GROUPING Grouping);
PHAPPAPI BOOLEAN NTAPI PhHandleApplicationTreeGrouping(
    _In_opt_ PPH_APPLICATION_TREE_GROUPING Grouping,
    _In_ PH_TREENEW_MESSAGE Message,
    _In_opt_ PVOID Parameter1,
    _In_opt_ PVOID Parameter2,
    _In_ ULONG SortColumn,
    _In_ PH_SORT_ORDER SortOrder
    );
PHAPPAPI VOID NTAPI PhExpandApplicationTreeNode(
    _In_opt_ PPH_APPLICATION_TREE_GROUPING Grouping,
    _In_ PPH_TREENEW_NODE Node
    );
// end_phapppub

typedef _Function_class_(PH_SORT_LIST_FUNCTION)
VOID NTAPI PH_SORT_LIST_FUNCTION(
    _In_ PPH_LIST List,
    _In_opt_ PVOID Context
    );
typedef PH_SORT_LIST_FUNCTION* PPH_SORT_LIST_FUNCTION;

#define PH_GROUP_PROCESSES_DONT_GROUP 0x1
#define PH_GROUP_PROCESSES_FILE_PATH 0x2
#define PH_GROUP_PROCESSES_DEFER_WINDOWS 0x4

PPH_LIST PhCreateApplicationProcessGroupList(
    _In_ PPH_LIST ProcessNodes
    );

VOID PhInvalidateApplicationGroupCatalog(VOID);
VOID PhInvalidateApplicationGroupSnapshot(VOID);
VOID PhRefreshApplicationTreeGroupings(VOID);

PPH_LIST PhCreateProcessGroupList(
    _In_opt_ PPH_SORT_LIST_FUNCTION SortListFunction, // Sort a list of PPH_PROCESS_NODE
    _In_opt_ PVOID Context,
    _In_ ULONG MaximumGroups,
    _In_ ULONG Flags
    );

VOID PhQueryProcessGroupWindows(_In_ PPH_LIST Groups);
VOID PhFreeProcessGroup(_In_ PPH_PROCESS_GROUP Group);

VOID PhFreeProcessGroupList(
    _In_ PPH_LIST List
    );

#endif
