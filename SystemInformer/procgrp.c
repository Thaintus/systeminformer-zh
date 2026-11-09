/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2015
 *
 */

#include <phapp.h>
#include <procgrp.h>

#include <procprv.h>
#include <proctree.h>
#include <phsettings.h>
#include <srvprv.h>
#include <netprv.h>
#include <settings.h>
#include <lsasup.h>

typedef struct _PHP_APPLICATION_INSTALL
{
    PPH_STRING Directory;
    PPH_STRING Name;
} PHP_APPLICATION_INSTALL, *PPHP_APPLICATION_INSTALL;

typedef struct _PHP_APPLICATION_IDENTITY
{
    PPH_STRING Key;
    PPH_STRING Name;
    PPH_STRING Directory;
    BOOLEAN SharedHost;
    BOOLEAN Renderer;
} PHP_APPLICATION_IDENTITY, *PPHP_APPLICATION_IDENTITY;

typedef struct _PHP_APPLICATION_GROUP_ENTRY
{
    PPH_STRING Key;
    PPH_PROCESS_GROUP Group;
} PHP_APPLICATION_GROUP_ENTRY, *PPHP_APPLICATION_GROUP_ENTRY;

// This catalog and the grouping snapshots are owned by the main window thread
static PPH_LIST PhpApplicationInstalls;
static ULONGLONG PhpApplicationCatalogTick;
static PPH_LIST PhpApplicationGroupSnapshot;
static PPH_HASHTABLE PhpApplicationProcessIndex;

static BOOLEAN PhpApplicationPathContains(
    _In_ PPH_STRING Directory,
    _In_ PPH_STRING FileName
    )
{
    SIZE_T length = Directory->Length / sizeof(WCHAR);

    return length && FileName->Length > Directory->Length &&
        _wcsnicmp(Directory->Buffer, FileName->Buffer, length) == 0 &&
        FileName->Buffer[length] == L'\\';
}

static BOOLEAN PhpIsBroadApplicationDirectory(_In_ PPH_STRING Directory)
{
    static PCWSTR broadNames[] =
    {
        L"Windows", L"System32", L"SysWOW64", L"Program Files", L"Program Files (x86)",
        L"Common Files", L"Users", L"ProgramData", L"AppData", L"Local", L"Roaming",
        L"Programs", L"Applications", L"Apps", L"Tools", L"Downloads", L"Desktop",
        L"Documents", L"Temp", L"bin"
    };
    PPH_STRING name;
    BOOLEAN broad = Directory->Length <= 3 * sizeof(WCHAR);

    name = PhGetBaseName(Directory);
    for (ULONG i = 0; i < RTL_NUMBER_OF(broadNames); i++)
    {
        if (PhEqualString2(name, broadNames[i], TRUE))
        {
            broad = TRUE;
            break;
        }
    }
    PhDereferenceObject(name);
    return broad;
}

static PPH_STRING PhpNormalizeApplicationDirectory(_In_ PPH_STRING Value)
{
    PPH_STRING expanded = PhExpandEnvironmentStrings(&Value->sr);
    PH_STRINGREF directory;
    PPH_STRING result = NULL;

    if (!expanded)
        return NULL;

    directory = expanded->sr;
    while (directory.Length && (directory.Buffer[0] == L' ' || directory.Buffer[0] == L'"'))
    {
        directory.Buffer++;
        directory.Length -= sizeof(WCHAR);
    }
    while (directory.Length && (directory.Buffer[directory.Length / sizeof(WCHAR) - 1] == L' ' ||
        directory.Buffer[directory.Length / sizeof(WCHAR) - 1] == L'"' ||
        directory.Buffer[directory.Length / sizeof(WCHAR) - 1] == L'/' ||
        directory.Buffer[directory.Length / sizeof(WCHAR) - 1] == L'\\'))
        directory.Length -= sizeof(WCHAR);

    if (directory.Length)
    {
        result = PhCreateString2(&directory);
        for (SIZE_T i = 0; i < result->Length / sizeof(WCHAR); i++)
        {
            if (result->Buffer[i] == L'/')
                result->Buffer[i] = L'\\';
        }
        if (!PATH_IS_WIN32_DRIVE_PREFIX(&result->sr) || PhpIsBroadApplicationDirectory(result))
            PhClearReference(&result);
    }
    PhDereferenceObject(expanded);
    return result;
}

static BOOLEAN NTAPI PhpEnumerateApplicationInstall(
    _In_ HANDLE RootDirectory,
    _In_ PVOID Information,
    _In_opt_ PVOID Context
    )
{
    PKEY_BASIC_INFORMATION information = Information;
    PH_STRINGREF keyName;
    HANDLE keyHandle;
    PPH_STRING name;
    PPH_STRING location;
    PPH_STRING directory = NULL;

    keyName.Buffer = information->Name;
    keyName.Length = information->NameLength;
    if (!NT_SUCCESS(PhOpenKey(&keyHandle, KEY_QUERY_VALUE, RootDirectory, &keyName, 0)))
        return TRUE;

    name = PhQueryRegistryStringZ(keyHandle, L"DisplayName");
    location = PhQueryRegistryStringZ(keyHandle, L"InstallLocation");
    if (!PhIsNullOrEmptyString(location))
        directory = PhpNormalizeApplicationDirectory(location);
    PhClearReference(&location);

    // Many installers only publish the executable in DisplayIcon
    if (!directory && !PhIsNullOrEmptyString(name))
    {
        location = PhQueryRegistryStringZ(keyHandle, L"DisplayIcon");
        if (!PhIsNullOrEmptyString(location))
        {
            PH_STRINGREF icon = location->sr;
            PPH_STRING iconPath;
            PPH_STRING parent;

            if (icon.Length && icon.Buffer[0] == L'"')
            {
                icon.Buffer++;
                icon.Length -= sizeof(WCHAR);
                for (SIZE_T i = 0; i < icon.Length / sizeof(WCHAR); i++)
                {
                    if (icon.Buffer[i] == L'"')
                    {
                        icon.Length = i * sizeof(WCHAR);
                        break;
                    }
                }
            }
            else
            {
                for (SIZE_T i = icon.Length / sizeof(WCHAR); i != 0; i--)
                {
                    if (icon.Buffer[i - 1] == L',')
                    {
                        icon.Length = (i - 1) * sizeof(WCHAR);
                        break;
                    }
                }
            }
            iconPath = PhCreateString2(&icon);
            parent = PhGetBaseDirectory(iconPath);
            if (parent)
            {
                directory = PhpNormalizeApplicationDirectory(parent);
                PhDereferenceObject(parent);
            }
            PhDereferenceObject(iconPath);
        }
        PhClearReference(&location);
    }

    if (directory && !PhIsNullOrEmptyString(name))
    {
        PPHP_APPLICATION_INSTALL install = PhAllocate(sizeof(PHP_APPLICATION_INSTALL));

        install->Directory = directory;
        install->Name = name;
        PhAddItemList((PPH_LIST)Context, install);
    }
    else
    {
        PhClearReference(&directory);
        PhClearReference(&name);
    }

    NtClose(keyHandle);
    return TRUE;
}

VOID PhInvalidateApplicationGroupCatalog(VOID)
{
    PhInvalidateApplicationGroupSnapshot();
    if (PhpApplicationInstalls)
    {
        for (ULONG i = 0; i < PhpApplicationInstalls->Count; i++)
        {
            PPHP_APPLICATION_INSTALL install = PhpApplicationInstalls->Items[i];

            PhDereferenceObject(install->Directory);
            PhDereferenceObject(install->Name);
            PhFree(install);
        }
        PhClearReference(&PhpApplicationInstalls);
    }
    PhpApplicationCatalogTick = 0;
}

static VOID PhpRefreshApplicationGroupCatalog(VOID)
{
    static PCWSTR uninstallKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
    HANDLE roots[] = { PH_KEY_LOCAL_MACHINE, PH_KEY_CURRENT_USER };
    ACCESS_MASK views[] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
    ULONGLONG tick = GetTickCount64();

    if (PhpApplicationInstalls && tick - PhpApplicationCatalogTick < 60000)
        return;

    PhInvalidateApplicationGroupCatalog();
    PhpApplicationInstalls = PhCreateList(64);
    for (ULONG i = 0; i < RTL_NUMBER_OF(roots); i++)
    {
        for (ULONG j = 0; j < RTL_NUMBER_OF(views); j++)
        {
            HANDLE keyHandle;

            if (NT_SUCCESS(PhOpenKeyZ(&keyHandle, KEY_ENUMERATE_SUB_KEYS | views[j], roots[i], uninstallKey, 0)))
            {
                PhEnumerateKey(keyHandle, KeyBasicInformation, PhpEnumerateApplicationInstall, PhpApplicationInstalls);
                NtClose(keyHandle);
            }
        }
    }
    PhpApplicationCatalogTick = tick;
}

static BOOLEAN PhpIsApplicationHelperDirectory(_In_ PPH_STRING Name)
{
    static PCWSTR helperNames[] =
    {
        L"bin", L"x64", L"x86", L"amd64", L"arm64", L"win32", L"win64",
        L"resources", L"helpers", L"helper", L"services", L"service", L"current",
        L"application", L"app", L"browser", L"runtime"
    };
    SIZE_T start = 0;
    BOOLEAN version = FALSE;

    for (ULONG i = 0; i < RTL_NUMBER_OF(helperNames); i++)
    {
        if (PhEqualString2(Name, helperNames[i], TRUE))
            return TRUE;
    }
    if (_wcsnicmp(Name->Buffer, L"app-", 4) == 0)
        start = 4;
    for (SIZE_T i = start; i < Name->Length / sizeof(WCHAR); i++)
    {
        WCHAR c = Name->Buffer[i];

        if (c >= L'0' && c <= L'9')
            version = TRUE;
        else if (c != L'.' && c != L'-')
            return FALSE;
    }
    return version;
}

static PPHP_APPLICATION_INSTALL PhpFindApplicationInstall(_In_ PPH_STRING FileName)
{
    PPHP_APPLICATION_INSTALL install = NULL;

    for (ULONG i = 0; i < PhpApplicationInstalls->Count; i++)
    {
        PPHP_APPLICATION_INSTALL candidate = PhpApplicationInstalls->Items[i];

        if (PhpApplicationPathContains(candidate->Directory, FileName) &&
            (!install || candidate->Directory->Length > install->Directory->Length))
            install = candidate;
    }
    return install;
}

static PPHP_APPLICATION_INSTALL PhpFindHostedServiceApplication(_In_ PPH_PROCESS_ITEM Item)
{
    PPHP_APPLICATION_INSTALL owner = NULL;
    ULONG key = 0;
    PPH_SERVICE_ITEM service;

    PhAcquireQueuedLockShared(&Item->ServiceListLock);
    if (Item->ServiceList)
    {
        while (PhEnumPointerList(Item->ServiceList, &key, &service))
        {
            PPH_STRING fileName;
            PPHP_APPLICATION_INSTALL install;

            if (PhIsNullOrEmptyString(service->FileName))
            {
                owner = NULL;
                break;
            }
            fileName = PhGetFileName(service->FileName);
            install = PhpFindApplicationInstall(fileName);
            PhDereferenceObject(fileName);
            if (!install || (owner && !PhEqualString(owner->Directory, install->Directory, TRUE)))
            {
                owner = NULL;
                break;
            }
            owner = install;
        }
    }
    PhReleaseQueuedLockShared(&Item->ServiceListLock);
    return owner;
}

static PPH_STRING PhpGetSharedHostImagePath(_In_ PPH_STRING FileName)
{
    PPH_STRING path = PhCreateString2(&FileName->sr);
    SIZE_T length;
    SIZE_T component;
    BOOLEAN absolute = FALSE;

    for (SIZE_T i = 0; i < path->Length / sizeof(WCHAR); i++)
    {
        if (path->Buffer[i] == L'/')
            path->Buffer[i] = L'\\';
    }

    if (PhStartsWithString2(path, L"\\??\\", FALSE) || PhStartsWithString2(path, L"\\\\?\\", FALSE))
    {
        PhMoveReference(&path, PhCreateStringEx(path->Buffer + 4, path->Length - 4 * sizeof(WCHAR)));
        if (PhStartsWithString2(path, L"UNC\\", TRUE))
            PhMoveReference(&path, PhConcatStrings2(L"\\\\", path->Buffer + 4));
    }

    length = path->Length / sizeof(WCHAR);
    if (!length || path->Buffer[length - 1] == L'\\')
        goto Failure;

    if (PATH_IS_WIN32_DRIVE_PREFIX(&path->sr))
    {
        absolute = TRUE;
    }
    else if (PhStartsWithString2(path, L"\\\\", FALSE))
    {
        // A UNC image needs a server, share and file, not a local device namespace
        component = PhFindCharInString(path, 2, L'\\');
        if (component != SIZE_MAX && component > 2 &&
            !(component == 3 && (path->Buffer[2] == L'.' || path->Buffer[2] == L'?')))
        {
            SIZE_T next = PhFindCharInString(path, component + 1, L'\\');

            absolute = next != SIZE_MAX && next > component + 1 && next < length - 1;
        }
    }
    else if (PhStartsWithString2(path, L"\\Device\\", TRUE))
    {
        component = PhFindCharInString(path, 8, L'\\');
        absolute = component != SIZE_MAX && component > 8 && component < length - 1;
    }
    else if (PhStartsWithString2(path, L"\\SystemRoot\\", TRUE))
    {
        absolute = TRUE;
    }

    // Do not let path conversion resolve a relative name against our own process
    if (!absolute)
        goto Failure;

    PhMoveReference(&path, PhGetFileName(path));
    if (PATH_IS_WIN32_DRIVE_PREFIX(&path->sr) || PhStartsWithString2(path, L"\\\\", FALSE))
    {
        PPH_STRING fullPath;

        if (!NT_SUCCESS(PhGetFullPath(path->Buffer, &fullPath, NULL)))
            goto Failure;
        PhMoveReference(&path, fullPath);
    }

    length = path->Length / sizeof(WCHAR);
    if (!length || path->Buffer[length - 1] == L'\\')
        goto Failure;

    return path;

Failure:
    PhDereferenceObject(path);
    return NULL;
}

static VOID PhpSetSharedHostDisplayIdentity(
    _In_ PPH_PROCESS_ITEM Item,
    _Inout_ PPHP_APPLICATION_IDENTITY Identity
    )
{
    PPH_STRING fileName;
    PPH_STRING sid;
    PPH_STRING name;

    if (!Item->Sid || !(fileName = PhpGetSharedHostImagePath(Item->FileName)))
        return;
    if (!(sid = PhSidToStringSid(Item->Sid)))
    {
        PhDereferenceObject(fileName);
        return;
    }

    // This is a display bucket, not evidence of application ownership
    PhMoveReference(&Identity->Key, PhFormatString(L"host-image:%lu:%s:%s",
        Item->SessionId, sid->Buffer, fileName->Buffer));
    name = PhGetBaseName(fileName);
    PhMoveReference(&Identity->Name, PhFormatString(PhLocalizeString(L"%s (shared host)"), name->Buffer));
    PhDereferenceObject(name);
    PhDereferenceObject(sid);
    PhDereferenceObject(fileName);
}

static VOID PhpGetApplicationIdentity(
    _In_ PPH_PROCESS_ITEM Item,
    _Out_ PPHP_APPLICATION_IDENTITY Identity
    )
{
    static PCWSTR sharedHosts[] =
    {
        L"svchost.exe", L"services.exe", L"dllhost.exe", L"rundll32.exe", L"taskhostw.exe",
        L"RuntimeBroker.exe", L"ApplicationFrameHost.exe", L"backgroundTaskHost.exe",
        L"msedgewebview2.exe", L"QtWebEngineProcess.exe", L"conhost.exe"
    };
    PPH_STRING fileName = NULL;
    PPH_STRING directory = NULL;
    PPH_STRING product = Item->VersionInfo.ProductName;
    PPHP_APPLICATION_INSTALL install = NULL;
    PH_STRINGREF systemRoot;
    BOOLEAN systemImage = FALSE;

    memset(Identity, 0, sizeof(PHP_APPLICATION_IDENTITY));
    Identity->Name = PhReferenceObject(Item->ProcessName);
    Identity->Key = PhFormatString(L"process:%p:%I64u", Item->ProcessId, Item->CreateTime.QuadPart);

    if (!PH_IS_REAL_PROCESS_ID(Item->ProcessId) || Item->ProcessId == SYSTEM_PROCESS_ID ||
        Item->IsSubsystemProcess || PhIsNullOrEmptyString(Item->FileName))
        return;

    for (ULONG i = 0; i < RTL_NUMBER_OF(sharedHosts); i++)
    {
        if (PhEqualString2(Item->ProcessName, sharedHosts[i], TRUE))
        {
            Identity->SharedHost = TRUE;
            Identity->Renderer = PhEqualString2(Item->ProcessName, L"msedgewebview2.exe", TRUE) ||
                PhEqualString2(Item->ProcessName, L"QtWebEngineProcess.exe", TRUE);
            if (Identity->Renderer && Item->ApplicationOwnerKey)
            {
                PhSwapReference(&Identity->Key, Item->ApplicationOwnerKey);
                PhSwapReference(&Identity->Name, Item->ApplicationOwnerName);
                Identity->Directory = PhReferenceObject(Item->ApplicationOwnerDirectory);
                Identity->SharedHost = FALSE;
            }
            if (PhEqualString2(Item->ProcessName, L"svchost.exe", TRUE))
            {
                // An entire host can be attributed only when all hosted services agree
                install = PhpFindHostedServiceApplication(Item);
                if (install)
                {
                    PhMoveReference(&Identity->Key, PhConcatStrings2(L"install:", install->Directory->Buffer));
                    PhSwapReference(&Identity->Name, install->Name);
                    Identity->Directory = PhReferenceObject(install->Directory);
                    Identity->SharedHost = FALSE;
                }
            }
            if (Identity->SharedHost)
                PhpSetSharedHostDisplayIdentity(Item, Identity);
            return;
        }
    }

    fileName = PhGetFileName(Item->FileName);
    PhGetSystemRoot(&systemRoot);
    if (fileName->Length > systemRoot.Length &&
        _wcsnicmp(fileName->Buffer, systemRoot.Buffer, systemRoot.Length / sizeof(WCHAR)) == 0 &&
        fileName->Buffer[systemRoot.Length / sizeof(WCHAR)] == L'\\')
        systemImage = TRUE;

    if (!PhIsNullOrEmptyString(Item->PackageFullName))
    {
        PhMoveReference(&Identity->Key, PhConcatStrings2(L"package:", Item->PackageFullName->Buffer));
        if (!PhIsNullOrEmptyString(product))
            PhSwapReference(&Identity->Name, product);
        goto Cleanup;
    }

    if (!systemImage)
    {
        install = PhpFindApplicationInstall(fileName);
    }

    if (install)
    {
        PhMoveReference(&Identity->Key, PhConcatStrings2(L"install:", install->Directory->Buffer));
        PhSwapReference(&Identity->Name, install->Name);
        Identity->Directory = PhReferenceObject(install->Directory);
        goto Cleanup;
    }

    directory = PhGetBaseDirectory(fileName);
    if (!systemImage && directory && !PhIsNullOrEmptyString(product) &&
        !PhIsNullOrEmptyString(Item->VersionInfo.CompanyName))
    {
        for (ULONG depth = 0; depth < 8; depth++)
        {
            PPH_STRING name = PhGetBaseName(directory);
            BOOLEAN helper = PhpIsApplicationHelperDirectory(name);
            PPH_STRING parent;

            PhDereferenceObject(name);
            if (!helper)
                break;
            parent = PhGetBaseDirectory(directory);
            if (!parent || PhpIsBroadApplicationDirectory(parent))
            {
                PhClearReference(&parent);
                break;
            }
            PhMoveReference(&directory, parent);
        }

        if (!PhpIsBroadApplicationDirectory(directory))
        {
            PhMoveReference(&Identity->Key, PhFormatString(L"product:%s|%Iu:%s|%Iu:%s", directory->Buffer,
                Item->VersionInfo.CompanyName->Length, Item->VersionInfo.CompanyName->Buffer,
                product->Length, product->Buffer));
            PhSwapReference(&Identity->Name, product);
            Identity->Directory = PhReferenceObject(directory);
            goto Cleanup;
        }
    }

    // File identity remains the conservative fallback for unregistered programs
    PhMoveReference(&Identity->Key, PhConcatStrings2(L"image:", fileName->Buffer));
    if (!systemImage && !PhIsNullOrEmptyString(Item->VersionInfo.FileDescription))
        PhSwapReference(&Identity->Name, Item->VersionInfo.FileDescription);
    if (!systemImage && directory)
        Identity->Directory = PhReferenceObject(directory);

Cleanup:
    PhClearReference(&directory);
    PhDereferenceObject(fileName);
}

static BOOLEAN NTAPI PhpApplicationGroupEqual(_In_ PVOID Entry1, _In_ PVOID Entry2)
{
    return PhEqualString(((PPHP_APPLICATION_GROUP_ENTRY)Entry1)->Key,
        ((PPHP_APPLICATION_GROUP_ENTRY)Entry2)->Key, TRUE);
}

static ULONG NTAPI PhpApplicationGroupHash(_In_ PVOID Entry)
{
    PCPH_STRINGREF key = &((PPHP_APPLICATION_GROUP_ENTRY)Entry)->Key->sr;
    ULONG hash = 0;

    // 哈希与相等比较都忽略大小写，避免同一路径被分到不同桶
    for (SIZE_T i = 0; i < key->Length / sizeof(WCHAR); i++)
        hash = 65599 * hash + PhUpcaseUnicodeChar(key->Buffer[i]);
    return hash;
}

static PPH_LIST PhpCreateApplicationProcessGroupList(_In_ PPH_LIST ProcessNodes, _In_ BOOLEAN IncludeHidden)
{
    PPH_LIST groups = PhCreateList(40);
    PPH_HASHTABLE index;
    PPH_HASHTABLE nodeIndex;
    PPH_HASHTABLE members;
    PHP_APPLICATION_IDENTITY *identities;

    PhpRefreshApplicationGroupCatalog();
    identities = PhAllocateZero(sizeof(PHP_APPLICATION_IDENTITY) * max(ProcessNodes->Count, 1));
    nodeIndex = PhCreateSimpleHashtable(max(ProcessNodes->Count, 1));
    members = PhCreateSimpleHashtable(max(ProcessNodes->Count, 1));
    index = PhCreateHashtable(sizeof(PHP_APPLICATION_GROUP_ENTRY), PhpApplicationGroupEqual, PhpApplicationGroupHash,
        max(ProcessNodes->Count, 1));

    for (ULONG i = 0; i < ProcessNodes->Count; i++)
    {
        PPH_PROCESS_NODE node = ProcessNodes->Items[i];

        PhpGetApplicationIdentity(node->ProcessItem, &identities[i]);
        PhAddItemSimpleHashtable(nodeIndex, node, &identities[i]);
    }

    // A shared renderer is attributed only through a verified live parent chain
    for (ULONG i = 0; i < ProcessNodes->Count; i++)
    {
        PPH_PROCESS_NODE node = ProcessNodes->Items[i];
        PPH_PROCESS_NODE child = node;
        PPH_PROCESS_NODE parent = node->Parent;

        if (!identities[i].Renderer)
            continue;

        for (ULONG depth = 0; parent && depth < 32; depth++)
        {
            PPHP_APPLICATION_IDENTITY owner = PhFindItemSimpleHashtable2(nodeIndex, parent);

            if (!owner || parent->ProcessItem->CreateTime.QuadPart > child->ProcessItem->CreateTime.QuadPart ||
                parent->ProcessId != child->ProcessItem->ParentProcessId ||
                parent->ProcessItem->SessionId != child->ProcessItem->SessionId ||
                !parent->ProcessItem->Sid || !child->ProcessItem->Sid ||
                !PhEqualSid(parent->ProcessItem->Sid, child->ProcessItem->Sid))
                break;

            if (!owner->SharedHost)
            {
                // Do not attach a renderer to a generic OS launcher
                if (owner->Directory)
                {
                    PhSwapReference(&identities[i].Key, owner->Key);
                    PhSwapReference(&identities[i].Name, owner->Name);
                    PhSwapReference(&identities[i].Directory, owner->Directory);
                    identities[i].SharedHost = FALSE;
                    PhSwapReference(&node->ProcessItem->ApplicationOwnerKey, owner->Key);
                    PhSwapReference(&node->ProcessItem->ApplicationOwnerName, owner->Name);
                    PhSwapReference(&node->ProcessItem->ApplicationOwnerDirectory, owner->Directory);
                }
                break;
            }
            child = parent;
            parent = parent->Parent;
        }
    }

    for (ULONG i = 0; i < ProcessNodes->Count; i++)
    {
        PPH_PROCESS_NODE node = ProcessNodes->Items[i];
        PPH_PROCESS_ITEM item = node->ProcessItem;
        PHP_APPLICATION_GROUP_ENTRY lookup;
        PPHP_APPLICATION_GROUP_ENTRY entry;
        PPH_PROCESS_GROUP group;

        if ((!IncludeHidden && !node->Node.Visible) || PH_IS_FAKE_PROCESS_ID(item->ProcessId) || item->ProcessId == SYSTEM_IDLE_PROCESS_ID ||
            (item->State & PH_PROCESS_ITEM_REMOVED) || node->ShState.State == RemovingItemState)
            continue;
        if (PhFindItemSimpleHashtable2(members, item))
            continue;
        PhAddItemSimpleHashtable(members, item, item);

        lookup.Key = identities[i].Key;
        entry = PhFindEntryHashtable(index, &lookup);
        if (!entry)
        {
            group = PhAllocateZero(sizeof(PH_PROCESS_GROUP));
            group->Processes = PhCreateList(4);
            group->Representative = item;
            group->ApplicationKey = PhReferenceObject(identities[i].Key);
            group->ApplicationName = PhReferenceObject(identities[i].Name);
            lookup.Group = group;
            PhAddEntryHashtable(index, &lookup);
            PhAddItemList(groups, group);
        }
        else
        {
            group = entry->Group;
        }

        PhAddItemList(group->Processes, PhReferenceObject(item));
        if (item->CreateTime.QuadPart < group->Representative->CreateTime.QuadPart)
        {
            group->Representative = item;
            PhSwapReference(&group->ApplicationName, identities[i].Name);
        }
    }

    for (ULONG i = 0; i < ProcessNodes->Count; i++)
    {
        PhClearReference(&identities[i].Key);
        PhClearReference(&identities[i].Name);
        PhClearReference(&identities[i].Directory);
    }
    PhFree(identities);
    PhDereferenceObject(nodeIndex);
    PhDereferenceObject(members);
    PhDereferenceObject(index);
    return groups;
}

PPH_LIST PhCreateApplicationProcessGroupList(_In_ PPH_LIST ProcessNodes)
{
    return PhpCreateApplicationProcessGroupList(ProcessNodes, FALSE);
}

BOOLEAN NTAPI PhIsApplicationGroupingEnabled(VOID)
{
    return !!PhGetIntegerSetting(SETTING_GROUP_SAME_PROCESSES);
}

VOID PhInvalidateApplicationGroupSnapshot(VOID)
{
    PhClearReference(&PhpApplicationProcessIndex);
    if (PhpApplicationGroupSnapshot)
    {
        PhFreeProcessGroupList(PhpApplicationGroupSnapshot);
        PhpApplicationGroupSnapshot = NULL;
    }
}

BOOLEAN NTAPI PhGetProcessApplicationIdentity(
    _In_ PPH_PROCESS_ITEM ProcessItem,
    _Out_ PPH_STRING *Key,
    _Out_ PPH_STRING *Name
    )
{
    PPH_PROCESS_GROUP group;

    *Key = NULL;
    *Name = NULL;
    if (!ProcessItem)
        return FALSE;

    if (!PhpApplicationGroupSnapshot)
    {
        PPH_LIST nodes = PhDuplicateProcessNodeList();

        PhpApplicationGroupSnapshot = PhpCreateApplicationProcessGroupList(nodes, TRUE);
        PhpApplicationProcessIndex = PhCreateSimpleHashtable(max(nodes->Count, 1));
        PhDereferenceObject(nodes);
        for (ULONG i = 0; i < PhpApplicationGroupSnapshot->Count; i++)
        {
            PPH_PROCESS_GROUP application = PhpApplicationGroupSnapshot->Items[i];

            for (ULONG j = 0; j < application->Processes->Count; j++)
                PhAddItemSimpleHashtable(PhpApplicationProcessIndex, application->Processes->Items[j], application);
        }
    }

    group = PhFindItemSimpleHashtable2(PhpApplicationProcessIndex, ProcessItem);
    if (group)
    {
        *Key = PhReferenceObject(group->ApplicationKey);
        *Name = PhReferenceObject(group->ApplicationName);
    }
    else
    {
        PHP_APPLICATION_IDENTITY identity;

        PhpGetApplicationIdentity(ProcessItem, &identity);
        *Key = identity.Key;
        *Name = identity.Name;
        PhClearReference(&identity.Directory);
    }
    return TRUE;
}

BOOLEAN NTAPI PhGetFileApplicationIdentity(
    _In_ PPH_STRING FileName,
    _Out_ PPH_STRING *Key,
    _Out_ PPH_STRING *Name
    )
{
    PH_PROCESS_ITEM item;
    PHP_APPLICATION_IDENTITY identity;
    PPH_STRING path;
    PH_STRINGREF systemRoot;
    BOOLEAN systemFile;

    PhpRefreshApplicationGroupCatalog();
    memset(&item, 0, sizeof(item));
    item.ProcessId = UlongToHandle(1);
    item.FileName = FileName;
    item.ProcessName = PhGetBaseName(FileName);
    path = PhGetFileName(FileName);
    PhGetSystemRoot(&systemRoot);
    systemFile = path->Length > systemRoot.Length &&
        _wcsnicmp(path->Buffer, systemRoot.Buffer, systemRoot.Length / sizeof(WCHAR)) == 0 &&
        path->Buffer[systemRoot.Length / sizeof(WCHAR)] == L'\\';
    if (!systemFile && !PhpFindApplicationInstall(path))
        PhInitializeImageVersionInfoCached(&item.VersionInfo, FileName, FALSE, TRUE);
    PhpGetApplicationIdentity(&item, &identity);
    *Key = identity.Key;
    *Name = identity.Name;
    PhClearReference(&identity.Directory);
    PhDeleteImageVersionInfo(&item.VersionInfo);
    PhDereferenceObject(item.ProcessName);
    PhDereferenceObject(path);
    return !identity.SharedHost;
}

BOOLEAN NTAPI PhGetNetworkApplicationIdentity(
    _In_ PPH_NETWORK_ITEM NetworkItem,
    _Out_ PPH_STRING *Key,
    _Out_ PPH_STRING *Name
    )
{
    PPH_PROCESS_ITEM process = NetworkItem->ProcessItem;

    *Key = NULL;
    *Name = NULL;
    // The retained object and connection timestamp reject a reused PID
    if (process && !(process->State & PH_PROCESS_ITEM_REMOVED) &&
        (!NetworkItem->CreateTime.QuadPart || process->CreateTime.QuadPart <= NetworkItem->CreateTime.QuadPart))
    {
        if (PhGetProcessApplicationIdentity(process, Key, Name))
        {
            PhSwapReference(&NetworkItem->ApplicationKey, *Key);
            PhSwapReference(&NetworkItem->ApplicationName, *Name);
            return TRUE;
        }
    }
    if (NetworkItem->ApplicationKey)
    {
        *Key = PhReferenceObject(NetworkItem->ApplicationKey);
        *Name = PhReferenceObject(NetworkItem->ApplicationName);
        return TRUE;
    }
    *Key = PhFormatString(L"connection:%p", NetworkItem);
    if (!PhIsNullOrEmptyString(NetworkItem->ProcessName))
        *Name = PhReferenceObject(NetworkItem->ProcessName);
    else
        *Name = PhFormatString(PhLocalizeString(L"Unknown process (%u)"), HandleToUlong(NetworkItem->ProcessId));
    return TRUE;
}

BOOLEAN NTAPI PhGetServiceApplicationIdentity(
    _In_ PPH_SERVICE_ITEM service,
    _Out_ PPH_STRING *Key,
    _Out_ PPH_STRING *Name
    )
{
    PPH_PROCESS_ITEM process = service->ProcessId ? PhReferenceProcessItem(service->ProcessId) : NULL;

    *Key = NULL;
    *Name = NULL;
    if (process)
    {
        BOOLEAN hostsService = FALSE;
        ULONG key = 0;
        PPH_SERVICE_ITEM hosted;

        PhAcquireQueuedLockShared(&process->ServiceListLock);
        if (process->ServiceList)
        {
            while (PhEnumPointerList(process->ServiceList, &key, &hosted))
            {
                if (PhEqualString(hosted->Name, service->Name, TRUE))
                {
                    hostsService = TRUE;
                    break;
                }
            }
        }
        PhReleaseQueuedLockShared(&process->ServiceListLock);
        if (hostsService && !(process->State & PH_PROCESS_ITEM_REMOVED))
            PhGetProcessApplicationIdentity(process, Key, Name);
        PhDereferenceObject(process);
        if (*Key)
            return TRUE;
    }

    if (!PhIsNullOrEmptyString(service->FileName) && PhGetFileApplicationIdentity(service->FileName, Key, Name))
        return TRUE;
    PhMoveReference(Key, PhConcatStrings2(L"service:", service->Name->Buffer));
    PhSwapReference(Name, PhIsNullOrEmptyString(service->DisplayName) ? service->Name : service->DisplayName);
    return TRUE;
}


typedef struct _PHP_PROCESS_DATA
{
    PPH_PROCESS_NODE Process;
    HWND WindowHandle;
} PHP_PROCESS_DATA, *PPHP_PROCESS_DATA;

PPH_LIST PhpCreateProcessDataList(
    _In_ PPH_LIST Processes
    )
{
    PPH_LIST processDataList;
    ULONG i;

    processDataList = PhCreateList(Processes->Count);

    for (i = 0; i < Processes->Count; i++)
    {
        PPH_PROCESS_NODE process = Processes->Items[i];
        PPHP_PROCESS_DATA processData;

        if (PH_IS_FAKE_PROCESS_ID(process->ProcessId) || process->ProcessId == SYSTEM_IDLE_PROCESS_ID)
            continue;

        processData = PhAllocate(sizeof(PHP_PROCESS_DATA));
        memset(processData, 0, sizeof(PHP_PROCESS_DATA));
        processData->Process = process;
        PhAddItemList(processDataList, processData);
    }

    return processDataList;
}

VOID PhpDestroyProcessDataList(
    _In_ PPH_LIST List
    )
{
    ULONG i;

    for (i = 0; i < List->Count; i++)
    {
        PPHP_PROCESS_DATA processData = List->Items[i];
        PhFree(processData);
    }

    PhDereferenceObject(List);
}

VOID PhpProcessDataListToHashtable(
    _In_ PPH_LIST List,
    _Out_ PPH_HASHTABLE *Hashtable
    )
{
    PPH_HASHTABLE hashtable;
    ULONG i;

    hashtable = PhCreateSimpleHashtable(List->Count);

    for (i = 0; i < List->Count; i++)
    {
        PPHP_PROCESS_DATA processData = List->Items[i];
        PhAddItemSimpleHashtable(hashtable, processData->Process->ProcessId, processData);
    }

    *Hashtable = hashtable;
}

typedef struct _QUERY_WINDOWS_CONTEXT
{
    PPH_HASHTABLE ProcessDataHashtable;
} QUERY_WINDOWS_CONTEXT, *PQUERY_WINDOWS_CONTEXT;

_Function_class_(PH_WINDOW_ENUM_CALLBACK)
BOOLEAN CALLBACK PhpQueryWindowsEnumWindowsProc(
    _In_ HWND WindowHandle,
    _In_opt_ PVOID Context
    )
{
    PQUERY_WINDOWS_CONTEXT context = (PQUERY_WINDOWS_CONTEXT)Context;
    CLIENT_ID clientId;
    PPHP_PROCESS_DATA processData;
    HWND parentWindow;

    if (!IsWindowVisible(WindowHandle))
        return TRUE;
    if (!NT_SUCCESS(PhGetWindowClientId(WindowHandle, &clientId)))
        return TRUE;

    processData = PhFindItemSimpleHashtable2(context->ProcessDataHashtable, clientId.UniqueProcess);

    if (!processData || processData->WindowHandle)
        return TRUE;

    parentWindow = GetParent(WindowHandle);

    if (!(parentWindow && IsWindowVisible(parentWindow)) && // Skip windows with a visible parent
        PhGetWindowTextEx(WindowHandle, PH_GET_WINDOW_TEXT_INTERNAL | PH_GET_WINDOW_TEXT_LENGTH_ONLY, NULL) != 0) // Skip windows with no title
    {
        processData->WindowHandle = WindowHandle;
    }

    return TRUE;
}

PPH_LIST PhCreateProcessGroupList(
    _In_opt_ PPH_SORT_LIST_FUNCTION SortListFunction,
    _In_opt_ PVOID Context,
    _In_ ULONG MaximumGroups,
    _In_ ULONG Flags
    )
{
    PPH_LIST processList = PhDuplicateProcessNodeList();
    PPH_LIST processDataList;
    PPH_HASHTABLE processDataHashtable;
    QUERY_WINDOWS_CONTEXT queryWindowsContext;
    PPH_LIST processGroupList;

    if (SortListFunction)
        SortListFunction(processList, Context);

    if (PhGetIntegerSetting(SETTING_GROUP_SAME_PROCESSES) && !(Flags & PH_GROUP_PROCESSES_DONT_GROUP))
    {
        processGroupList = PhCreateApplicationProcessGroupList(processList);
    }
    else
    {
        processGroupList = PhCreateList(10);
        for (ULONG i = 0; i < processList->Count && processGroupList->Count < MaximumGroups; i++)
        {
            PPH_PROCESS_NODE node = processList->Items[i];
            PPH_PROCESS_ITEM item = node->ProcessItem;
            PPH_PROCESS_GROUP group;

            if (!node->Node.Visible || PH_IS_FAKE_PROCESS_ID(item->ProcessId) || item->ProcessId == SYSTEM_IDLE_PROCESS_ID ||
                (item->State & PH_PROCESS_ITEM_REMOVED) || node->ShState.State == RemovingItemState)
                continue;
            group = PhAllocateZero(sizeof(PH_PROCESS_GROUP));
            group->Representative = item;
            group->Processes = PhCreateList(1);
            PhAddItemList(group->Processes, PhReferenceObject(item));
            PhAddItemList(processGroupList, group);
        }
    }

    processDataList = PhpCreateProcessDataList(processList);
    PhpProcessDataListToHashtable(processDataList, &processDataHashtable);
    queryWindowsContext.ProcessDataHashtable = processDataHashtable;
    PhEnumChildWindows(NULL, PhpQueryWindowsEnumWindowsProc, &queryWindowsContext);

    for (ULONG i = 0; i < processGroupList->Count; i++)
    {
        PPH_PROCESS_GROUP group = processGroupList->Items[i];

        for (ULONG j = 0; j < group->Processes->Count; j++)
        {
            PPH_PROCESS_ITEM item = group->Processes->Items[j];
            PPHP_PROCESS_DATA data = PhFindItemSimpleHashtable2(processDataHashtable, item->ProcessId);

            if (data && data->WindowHandle)
            {
                group->WindowHandle = data->WindowHandle;
                group->Representative = item;
                break;
            }
        }
    }

    // Rank all application totals before limiting a mini-monitor to its top N
    if (processGroupList->Count > MaximumGroups)
    {
        PPH_LIST excess = PhCreateList(processGroupList->Count - MaximumGroups);

        PhInsertItemsList(excess, 0, &processGroupList->Items[MaximumGroups], processGroupList->Count - MaximumGroups);
        processGroupList->Count = MaximumGroups;
        PhFreeProcessGroupList(excess);
    }

    PhDereferenceObject(processList);
    PhDereferenceObject(processDataHashtable);
    PhpDestroyProcessDataList(processDataList);
    return processGroupList;
}

VOID PhFreeProcessGroupList(
    _In_ PPH_LIST List
    )
{
    for (ULONG i = 0; i < List->Count; i++)
    {
        PPH_PROCESS_GROUP processGroup = List->Items[i];

        PhDereferenceObjects(processGroup->Processes->Items, processGroup->Processes->Count);
        PhClearReference(&processGroup->Processes);
        PhClearReference(&processGroup->ApplicationKey);
        PhClearReference(&processGroup->ApplicationName);
        PhFree(processGroup);
    }

    PhClearList(List);
    PhDereferenceObject(List);
}
