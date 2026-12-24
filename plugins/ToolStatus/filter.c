/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2010-2013
 *     dmex    2011-2023
 *
 */

#include "toolstatus.h"
#include <verify.h>

BOOLEAN SearchWordMatchStringRefCallback(
    _In_ PCPH_STRINGREF Text
    )
{
    return PhSearchControlMatch(SearchMatchHandle, Text);
}

static BOOLEAN SearchMatchesString(_In_opt_ PPH_STRING Text)
{
    return !PhIsNullOrEmptyString(Text) && PhSearchControlMatch(SearchMatchHandle, &Text->sr);
}

static BOOLEAN SearchMatchesVerifyResult(_In_ ULONG Result)
{
    // Preserve the existing search tokens, independent of the display language.
    switch (Result)
    {
    case VrUnknown: return FALSE;
    case VrNoSignature: return PhSearchControlMatchZ(SearchMatchHandle, L"NoSignature");
    case VrTrusted: return PhSearchControlMatchZ(SearchMatchHandle, L"Trusted");
    case VrExpired: return PhSearchControlMatchZ(SearchMatchHandle, L"Expired");
    case VrRevoked: return PhSearchControlMatchZ(SearchMatchHandle, L"Revoked");
    case VrDistrust: return PhSearchControlMatchZ(SearchMatchHandle, L"Distrust");
    case VrSecuritySettings: return PhSearchControlMatchZ(SearchMatchHandle, L"SecuritySettings");
    case VrBadSignature: return PhSearchControlMatchZ(SearchMatchHandle, L"BadSignature");
    default: return PhSearchControlMatchZ(SearchMatchHandle, L"Unknown");
    }
}

static BOOLEAN SearchMatchesServiceItem(_In_ PPH_SERVICE_ITEM Service)
{
    return SearchMatchesString(Service->Name) ||
        SearchMatchesString(Service->DisplayName) ||
        SearchMatchesString(Service->FileName) ||
        (Service->ProcessId && PhSearchControlMatchLongHintZ(SearchMatchHandle, Service->ProcessIdString));
}

// Consume the two references returned by the shared application identity helpers
static BOOLEAN SearchApplicationName(_In_opt_ PPH_STRING Key, _In_opt_ PPH_STRING Name)
{
    BOOLEAN match = SearchMatchesString(Name);

    PhClearReference(&Key);
    PhClearReference(&Name);
    return match;
}

static BOOLEAN ServiceTreeFilterMatch(
    _In_ PPH_TREENEW_NODE Node,
    _In_opt_ PVOID Context
    );

static BOOLEAN ProcessTreeFilterMatch(
    _In_ PPH_TREENEW_NODE Node,
    _In_opt_ PVOID Context
    )
{
    PPH_PROCESS_ITEM item = ((PPH_PROCESS_NODE)Node)->ProcessItem;
    PCPH_STRINGREF priority;

    if (SearchMatchesString(item->ProcessName) ||
        SearchMatchesString(item->FileName) ||
        SearchMatchesString(item->CommandLine) ||
        SearchMatchesString(item->VersionInfo.CompanyName) ||
        SearchMatchesString(item->VersionInfo.FileDescription) ||
        SearchMatchesString(item->VersionInfo.FileVersion) ||
        SearchMatchesString(item->VersionInfo.ProductName) ||
        SearchMatchesString(item->UserName) ||
        (item->IntegrityString && PhSearchControlMatch(SearchMatchHandle, item->IntegrityString)) ||
        SearchMatchesString(item->VerifySignerName) ||
        SearchMatchesString(item->PackageFullName))
    {
        return TRUE;
    }

    if (PH_IS_REAL_PROCESS_ID(item->ProcessId) &&
        ((item->ProcessIdString[0] && PhSearchControlMatchLongHintZ(SearchMatchHandle, item->ProcessIdString)) ||
        (item->ProcessIdHexString[0] && PhSearchControlMatchLongHintZ(SearchMatchHandle, item->ProcessIdHexString))))
    {
        return TRUE;
    }

    if (PhIsApplicationGroupingEnabled())
    {
        PPH_STRING key;
        PPH_STRING name;

        if (PhGetProcessApplicationIdentity(item, &key, &name) && SearchApplicationName(key, name))
            return TRUE;
    }

    priority = PhGetProcessPriorityClassString(item->PriorityClass);
    if ((priority && PhSearchControlMatch(SearchMatchHandle, priority)) || SearchMatchesVerifyResult(item->VerifyResult))
        return TRUE;

    if (item->ElevationType != TokenElevationTypeDefault)
    {
        switch (item->ElevationType)
        {
        case TokenElevationTypeLimited:
            if (PhSearchControlMatchZ(SearchMatchHandle, L"Limited"))
                return TRUE;
            break;
        case TokenElevationTypeFull:
            if (PhSearchControlMatchZ(SearchMatchHandle, L"Full"))
                return TRUE;
            break;
        default:
            if (PhSearchControlMatchZ(SearchMatchHandle, L"Unknown"))
                return TRUE;
            break;
        }
    }

    if (item->IsBeingDebugged && PhSearchControlMatchZ(SearchMatchHandle, L"IsBeingDebugged"))
    {
        return TRUE;
    }

    if (item->IsDotNet && PhSearchControlMatchZ(SearchMatchHandle, L"IsDotNet"))
    {
        return TRUE;
    }

    if (item->IsElevated && PhSearchControlMatchZ(SearchMatchHandle, L"IsElevated"))
    {
        return TRUE;
    }

    if (item->IsInJob && PhSearchControlMatchZ(SearchMatchHandle, L"IsInJob"))
    {
        return TRUE;
    }

    if (item->IsInSignificantJob && PhSearchControlMatchZ(SearchMatchHandle, L"IsInSignificantJob"))
    {
        return TRUE;
    }

    if (item->IsPacked && PhSearchControlMatchZ(SearchMatchHandle, L"IsPacked"))
    {
        return TRUE;
    }

    if (item->IsSuspended && PhSearchControlMatchZ(SearchMatchHandle, L"IsSuspended"))
    {
        return TRUE;
    }

    if (item->IsWow64Process && PhSearchControlMatchZ(SearchMatchHandle, L"IsWow64"))
    {
        return TRUE;
    }

    if (item->IsImmersive && PhSearchControlMatchZ(SearchMatchHandle, L"IsImmersive"))
    {
        return TRUE;
    }

    if (item->IsPackagedProcess && PhSearchControlMatchZ(SearchMatchHandle, L"IsPackagedProcess"))
    {
        return TRUE;
    }

    if (item->IsProtectedProcess && PhSearchControlMatchZ(SearchMatchHandle, L"IsProtectedProcess"))
    {
        return TRUE;
    }

    if (item->IsSecureProcess && PhSearchControlMatchZ(SearchMatchHandle, L"IsSecureProcess"))
    {
        return TRUE;
    }

    if (item->IsSubsystemProcess && PhSearchControlMatchZ(SearchMatchHandle, L"IsPicoProcess"))
    {
        return TRUE;
    }

    if (item->ServiceList)
    {
        PPH_SERVICE_ITEM *services;
        PPH_SERVICE_ITEM service;
        ULONG count = 0;
        ULONG key = 0;
        BOOLEAN matched = FALSE;

        // Keep the snapshot alive, but do not hold the provider lock while
        // matching or looking up a service's application and hosting process.
        PhAcquireQueuedLockShared(&item->ServiceListLock);
        if (!item->ServiceList->Count)
        {
            PhReleaseQueuedLockShared(&item->ServiceListLock);
            return FALSE;
        }

        services = PhAllocateStack(sizeof(PPH_SERVICE_ITEM) * item->ServiceList->Count);
        if (services)
        {
            while (PhEnumPointerList(item->ServiceList, &key, &service))
                services[count++] = PhReferenceObject(service);
        }
        PhReleaseQueuedLockShared(&item->ServiceListLock);

        if (!services)
            return FALSE;

        for (ULONG i = 0; i < count; i++)
        {
            PPH_SERVICE_NODE node;

            service = services[i];
            if (SearchMatchesServiceItem(service) ||
                (!PtrToUlong(Context) && (node = PhFindServiceNode(service)) &&
                ServiceTreeFilterMatch(&node->Node, UlongToPtr(TRUE))))
            {
                matched = TRUE;
                break;
            }
        }

        PhDereferenceObjects(services, count);
        PhFreeStack(services);
        return matched;
    }

    return FALSE;
}

static BOOLEAN ServiceTreeFilterMatch(
    _In_ PPH_TREENEW_NODE Node,
    _In_opt_ PVOID Context
    )
{
    PPH_SERVICE_NODE serviceNode = (PPH_SERVICE_NODE)Node;
    PPH_SERVICE_ITEM item = serviceNode->ServiceItem;

    // A process search has already checked the shared service fields.
    if (!PtrToUlong(Context) && SearchMatchesServiceItem(item))
        return TRUE;

    if (PhSearchControlMatch(SearchMatchHandle, PhGetServiceTypeString(item->Type)) ||
        PhSearchControlMatch(SearchMatchHandle, PhGetServiceStateString(item->State)) ||
        PhSearchControlMatch(SearchMatchHandle, PhGetServiceStartTypeString(item->StartType)) ||
        PhSearchControlMatch(SearchMatchHandle, PhGetServiceErrorControlString(item->ErrorControl)) ||
        SearchMatchesString(item->VerifySignerName) ||
        SearchMatchesString(serviceNode->BinaryPath) ||
        SearchMatchesString(serviceNode->LoadOrderGroup) ||
        SearchMatchesString(serviceNode->Description) ||
        SearchMatchesString(serviceNode->KeyModifiedTimeText) ||
        SearchMatchesVerifyResult(item->VerifyResult))
    {
        return TRUE;
    }

    if (PhIsApplicationGroupingEnabled())
    {
        PPH_STRING key;
        PPH_STRING name;

        if (PhGetServiceApplicationIdentity(item, &key, &name) && SearchApplicationName(key, name))
            return TRUE;
    }

    if (item->ProcessId && !PtrToUlong(Context))
    {
        PPH_PROCESS_NODE process = PhFindProcessNode(item->ProcessId);

        if (process)
            return ProcessTreeFilterMatch(&process->Node, UlongToPtr(TRUE));
    }

    return FALSE;
}

static BOOLEAN NetworkTreeFilterMatch(
    _In_ PPH_TREENEW_NODE Node,
    _In_opt_ PVOID Context
    )
{
    PPH_NETWORK_NODE networkNode = (PPH_NETWORK_NODE)Node;
    PPH_NETWORK_ITEM item = networkNode->NetworkItem;
    PCPH_STRINGREF protocol;
    PPH_PROCESS_NODE process;

    if (SearchMatchesString(networkNode->ProcessNameText) ||
        SearchMatchesString(networkNode->TimeStampText) ||
        SearchMatchesString(item->ProcessName) ||
        SearchMatchesString(item->OwnerName) ||
        SearchMatchesString(item->LocalAddressString) ||
        SearchMatchesString(item->LocalHostString) ||
        SearchMatchesString(item->RemoteAddressString) ||
        SearchMatchesString(item->RemoteHostString) ||
        (item->LocalPortString[0] && PhSearchControlMatchLongHintZ(SearchMatchHandle, item->LocalPortString)) ||
        (item->RemotePortString[0] && PhSearchControlMatchLongHintZ(SearchMatchHandle, item->RemotePortString)))
    {
        return TRUE;
    }

    protocol = PhGetProtocolTypeName(item->ProtocolType);
    if (protocol && PhSearchControlMatch(SearchMatchHandle, protocol))
        return TRUE;

    if (FlagOn(item->ProtocolType, PH_PROTOCOL_TYPE_TCP))
    {
        PCPH_STRINGREF state = PhGetTcpStateName(item->State);

        if (state && PhSearchControlMatch(SearchMatchHandle, state))
            return TRUE;
    }

    if (PhIsApplicationGroupingEnabled())
    {
        PPH_STRING key;
        PPH_STRING name;

        if (PhGetNetworkApplicationIdentity(item, &key, &name) && SearchApplicationName(key, name))
            return TRUE;
    }

    process = PhFindProcessNode(item->ProcessId);
    if (!process || (item->ProcessItem && process->ProcessItem != item->ProcessItem) ||
        (item->CreateTime.QuadPart && process->ProcessItem->CreateTime.QuadPart > item->CreateTime.QuadPart))
    {
        return FALSE;
    }

    return ProcessTreeFilterMatch(&process->Node, NULL);
}

_Function_class_(PH_TN_FILTER_FUNCTION)
BOOLEAN ProcessTreeFilterCallback(
    _In_ PPH_TREENEW_NODE Node,
    _In_opt_ PVOID Context
    )
{
    if (!SearchMatchHandle)
        return TRUE;

    return PhSearchControlMatchResult(SearchMatchHandle, ProcessTreeFilterMatch(Node, Context));
}

_Function_class_(PH_TN_FILTER_FUNCTION)
BOOLEAN ServiceTreeFilterCallback(
    _In_ PPH_TREENEW_NODE Node,
    _In_opt_ PVOID Context
    )
{
    if (!SearchMatchHandle)
        return TRUE;

    return PhSearchControlMatchResult(SearchMatchHandle, ServiceTreeFilterMatch(Node, Context));
}

_Function_class_(PH_TN_FILTER_FUNCTION)
BOOLEAN NetworkTreeFilterCallback(
    _In_ PPH_TREENEW_NODE Node,
    _In_opt_ PVOID Context
    )
{
    if (!SearchMatchHandle)
        return TRUE;

    return PhSearchControlMatchResult(SearchMatchHandle, NetworkTreeFilterMatch(Node, Context));
}
