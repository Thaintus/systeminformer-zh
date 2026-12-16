/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2010-2011
 *     dmex    2019-2026
 *
 */

#include "exttools.h"
#include "etwmon.h"

/**
 * Callback for process provider updates.
 *
 * \param Parameter The update event parameters.
 * \param Context Unused.
 */
_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI EtEtwProcessesUpdatedCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    );

/**
 * Callback for network item provider updates.
 *
 * \param Parameter The update event parameters.
 * \param Context Unused.
 */
_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI EtEtwNetworkItemsUpdatedCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    );

/**
 * Updates the internal process information cache.
 */
VOID EtpUpdateProcessInformation(
    VOID
    );

BOOLEAN EtDiskCountersEnabled = FALSE;
static PH_CALLBACK_REGISTRATION EtpProcessesUpdatedCallbackRegistration;
static PH_CALLBACK_REGISTRATION EtpNetworkItemsUpdatedCallbackRegistration;
static PPH_HASHTABLE EtpThreadProcessTable = NULL;
static PH_QUEUED_LOCK EtpThreadProcessTableLock = PH_QUEUED_LOCK_INIT;

ULONG EtpDiskReadRaw;
ULONG EtpDiskWriteRaw;
ULONG EtpNetworkReceiveRaw;
ULONG EtpNetworkSendRaw;

ULONG EtDiskReadCount;
ULONG EtDiskWriteCount;
ULONG EtNetworkReceiveCount;
ULONG EtNetworkSendCount;

PH_UINT32_DELTA EtDiskReadDelta;
PH_UINT32_DELTA EtDiskWriteDelta;
PH_UINT32_DELTA EtNetworkReceiveDelta;
PH_UINT32_DELTA EtNetworkSendDelta;

PH_UINT32_DELTA EtDiskReadCountDelta;
PH_UINT32_DELTA EtDiskWriteCountDelta;
PH_UINT32_DELTA EtNetworkReceiveCountDelta;
PH_UINT32_DELTA EtNetworkSendCountDelta;

PH_CIRCULAR_BUFFER_ULONG EtDiskReadHistory;
PH_CIRCULAR_BUFFER_ULONG EtDiskWriteHistory;
PH_CIRCULAR_BUFFER_ULONG EtNetworkReceiveHistory;
PH_CIRCULAR_BUFFER_ULONG EtNetworkSendHistory;
PH_CIRCULAR_BUFFER_ULONG EtMaxDiskHistory; // ID of max. disk usage process
PH_CIRCULAR_BUFFER_ULONG EtMaxNetworkHistory; // ID of max. network usage process
#ifdef PH_RECORD_MAX_USAGE
PH_CIRCULAR_BUFFER_ULONG64 PhMaxDiskUsageHistory;
PH_CIRCULAR_BUFFER_ULONG64 PhMaxNetworkUsageHistory;
#endif

/**
 * Initializes ETW statistics collection.
 */
VOID EtEtwStatisticsInitialization(
    VOID
    )
{
    PhInitializeCircularBuffer_ULONG(&EtDiskReadHistory, PhGetIntegerSetting(SETTING_SAMPLE_COUNT));
    // All histories use the same effective capacity, including power-of-two rounding.
    EtSampleCount = EtDiskReadHistory.Size;
    PhInitializeCircularBuffer_ULONG(&EtDiskWriteHistory, EtSampleCount);
    PhInitializeCircularBuffer_ULONG(&EtNetworkReceiveHistory, EtSampleCount);
    PhInitializeCircularBuffer_ULONG(&EtNetworkSendHistory, EtSampleCount);
    PhInitializeCircularBuffer_ULONG(&EtMaxDiskHistory, EtSampleCount);
    PhInitializeCircularBuffer_ULONG(&EtMaxNetworkHistory, EtSampleCount);
#ifdef PH_RECORD_MAX_USAGE
    PhInitializeCircularBuffer_ULONG64(&PhMaxDiskUsageHistory, EtSampleCount);
    PhInitializeCircularBuffer_ULONG64(&PhMaxNetworkUsageHistory, EtSampleCount);
#endif

    if (EtWindowsVersion >= WINDOWS_10_RS3 && !PhIsExecutingInWow64())
    {
        EtDiskCountersEnabled = !!PhGetIntegerSetting(SETTING_NAME_ENABLE_DISKPERFCOUNTERS);
    }

    EtEtwMonitorInitialization();

    PhRegisterCallback(
        PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent),
        EtEtwProcessesUpdatedCallback,
        NULL,
        &EtpProcessesUpdatedCallbackRegistration
        );

    if (EtEtwEnabled)
    {
        PhRegisterCallback(
            PhGetGeneralCallback(GeneralCallbackNetworkProviderUpdatedEvent),
            EtEtwNetworkItemsUpdatedCallback,
            NULL,
            &EtpNetworkItemsUpdatedCallbackRegistration
            );
    }
}

/**
 * Uninitializes ETW statistics collection.
 */
VOID EtEtwStatisticsUninitialization(
    VOID
    )
{
    EtEtwMonitorUninitialization();

    // PhSvc skips initialization. Disk counters still register process updates without ETW.
    if (EtpProcessesUpdatedCallbackRegistration.Function)
        PhUnregisterCallback(PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent), &EtpProcessesUpdatedCallbackRegistration);

    if (EtpNetworkItemsUpdatedCallbackRegistration.Function)
    {
        PhUnregisterCallback(PhGetGeneralCallback(GeneralCallbackNetworkProviderUpdatedEvent), &EtpNetworkItemsUpdatedCallbackRegistration);

        PhAcquireQueuedLockExclusive(&EtpThreadProcessTableLock);
        PhClearReference(&EtpThreadProcessTable);
        PhReleaseQueuedLockExclusive(&EtpThreadProcessTableLock);
    }
}

// EXTENDEDTOOLS_INTERFACE
BOOLEAN EtLookupProcessIoStatistics(
    _In_ HANDLE ProcessId,
    _Out_ PEXTENDEDTOOLS_PROCESS_IO Statistics
    )
{
    PPH_PROCESS_ITEM processItem;
    PET_PROCESS_BLOCK block;

    if (!(processItem = PhReferenceProcessItem(ProcessId)))
        return FALSE;

    block = EtGetProcessBlock(processItem);

    memset(Statistics, 0, sizeof(EXTENDEDTOOLS_PROCESS_IO));
    Statistics->EtwEnabled = EtEtwEnabled;
    Statistics->DiskCountersEnabled = EtDiskCountersEnabled;
    Statistics->HaveSample = block->HaveDiskSample;

    Statistics->DiskReadBytes = block->DiskReadRaw;
    Statistics->DiskWriteBytes = block->DiskWriteRaw;
    Statistics->NetworkReceiveBytes = block->NetworkReceiveRaw;
    Statistics->NetworkSendBytes = block->NetworkSendRaw;

    Statistics->DiskReadCount = block->DiskReadCount;
    Statistics->DiskWriteCount = block->DiskWriteCount;
    Statistics->NetworkReceiveCount = block->NetworkReceiveCount;
    Statistics->NetworkSendCount = block->NetworkSendCount;

    Statistics->DiskReadBytesDelta = block->DiskReadRawDelta.Delta;
    Statistics->DiskWriteBytesDelta = block->DiskWriteRawDelta.Delta;
    Statistics->NetworkReceiveBytesDelta = block->NetworkReceiveRawDelta.Delta;
    Statistics->NetworkSendBytesDelta = block->NetworkSendRawDelta.Delta;

    Statistics->DiskReadCountDelta = block->DiskReadDelta.Delta;
    Statistics->DiskWriteCountDelta = block->DiskWriteDelta.Delta;
    Statistics->NetworkReceiveCountDelta = block->NetworkReceiveDelta.Delta;
    Statistics->NetworkSendCountDelta = block->NetworkSendDelta.Delta;

    Statistics->DiskTotalBytesDeltaPeak = block->DiskTotalRawDeltaMax;
    Statistics->NetworkTotalBytesDeltaPeak = block->NetworkTotalRawDeltaMax;

    PhDereferenceObject(processItem);

    return TRUE;
}


/**
 * Processes a disk I/O event and updates statistics.
 *
 * \param Event The disk I/O event.
 */
VOID EtProcessDiskEvent(
    _In_ PET_ETW_DISK_EVENT Event
    )
{
    PPH_PROCESS_ITEM processItem;
    PET_PROCESS_BLOCK block;

    if (Event->Type == EtEtwDiskReadType)
    {
        EtpDiskReadRaw += Event->TransferSize;
        EtDiskReadCount++;
    }
    else
    {
        EtpDiskWriteRaw += Event->TransferSize;
        EtDiskWriteCount++;
    }

    if (processItem = PhReferenceProcessItem(Event->ClientId.UniqueProcess))
    {
        block = EtGetProcessBlock(processItem);

        if (Event->Type == EtEtwDiskReadType)
        {
            block->DiskReadRaw += Event->TransferSize;
            block->DiskReadCount++;
        }
        else
        {
            block->DiskWriteRaw += Event->TransferSize;
            block->DiskWriteCount++;
        }

        PhDereferenceObject(processItem);
    }
}

PPH_NETWORK_ITEM EtpReferenceNetworkItem(
    _In_ PET_ETW_NETWORK_EVENT Event
    )
{
    PPH_NETWORK_ITEM networkItem;
    PPH_NETWORK_ITEM *networkItems;
    ULONG numberOfNetworkItems;
    ULONG bestScore;
    ULONG bestCount;
    ULONG i;

    // Keep the normal exact lookup fast. The fallback below is only needed when
    // ETW and the network provider disagree about the local address representation.
    networkItem = PhReferenceNetworkItem(
        Event->ProtocolType,
        &Event->LocalEndpoint,
        &Event->RemoteEndpoint,
        Event->ClientId.UniqueProcess
        );

    if (networkItem)
        return networkItem;

    networkItems = NULL;
    numberOfNetworkItems = 0;
    PhEnumNetworkItemsByProcessId(
        Event->ClientId.UniqueProcess,
        &networkItems,
        &numberOfNetworkItems
        );

    if (!networkItems)
        return NULL;

    bestScore = 0;
    bestCount = 0;
    networkItem = NULL;

    for (i = 0; i < numberOfNetworkItems; i++)
    {
        PPH_NETWORK_ITEM candidate = networkItems[i];
        ULONG score = 0;

        if (candidate->ProtocolType != Event->ProtocolType)
            goto Continue;

        if (candidate->LocalEndpoint.Port != Event->LocalEndpoint.Port)
            goto Continue;

        if (FlagOn(Event->ProtocolType, PH_PROTOCOL_TYPE_UDP))
        {
            // UDP tables do not expose a remote endpoint. Do not use the ETW
            // peer endpoint to distinguish sockets, but require the inventory
            // record to have the expected unconnected-UDP shape.
            if (candidate->RemoteEndpoint.Address.Type != PH_NETWORK_TYPE_NONE ||
                candidate->RemoteEndpoint.Port != 0)
            {
                goto Continue;
            }
        }
        else
        {
            if (!PhEqualIpEndpoint(&candidate->RemoteEndpoint, &Event->RemoteEndpoint))
                goto Continue;
        }

        if (candidate->LocalEndpoint.Address.Type != Event->LocalEndpoint.Address.Type)
            goto Continue;

        if (PhEqualIpAddress(
            &candidate->LocalEndpoint.Address,
            &Event->LocalEndpoint.Address
            ))
        {
            score = 2;
        }
        else if (PhIsNullIpAddress(&candidate->LocalEndpoint.Address))
        {
            score = 1;
        }
        else
        {
            goto Continue;
        }

        if (score > bestScore)
        {
            if (networkItem)
                PhDereferenceObject(networkItem);

            networkItem = candidate;
            bestScore = score;
            bestCount = 1;
            continue;
        }

        if (score == bestScore)
        {
            bestCount++;
            PhDereferenceObject(candidate);
            continue;
        }

Continue:
        PhDereferenceObject(candidate);
    }

    PhFree(networkItems);

    if (bestCount != 1)
    {
        if (networkItem)
            PhDereferenceObject(networkItem);

        return NULL;
    }

    return networkItem;
}

/**
 * Processes a network event and updates statistics.
 *
 * \param Event The network event.
 */
VOID EtProcessNetworkEvent(
    _In_ PET_ETW_NETWORK_EVENT Event
    )
{
    PPH_PROCESS_ITEM processItem;
    PET_PROCESS_BLOCK block;
    PPH_NETWORK_ITEM networkItem;
    PET_NETWORK_BLOCK networkBlock;

    if (Event->Type == EtEtwNetworkReceiveType)
    {
        EtpNetworkReceiveRaw += Event->TransferSize;
        EtNetworkReceiveCount++;
    }
    else
    {
        EtpNetworkSendRaw += Event->TransferSize;
        EtNetworkSendCount++;
    }

    // Note: We don't track ETW process events since this duplicates the process provider,
    // but this can result in the possibility of us receiving an event before the process is created.
    // 

    if (!(processItem = PhReferenceProcessItem(Event->ClientId.UniqueProcess)))
        processItem = PhReferenceProcessItem(SYSTEM_PROCESS_ID);

    if (processItem)
    {
        block = EtGetProcessBlock(processItem);

        if (Event->Type == EtEtwNetworkReceiveType)
        {
            block->NetworkReceiveRaw += Event->TransferSize;
            block->NetworkReceiveCount++;
        }
        else
        {
            block->NetworkSendRaw += Event->TransferSize;
            block->NetworkSendCount++;
        }

        PhDereferenceObject(processItem);
    }

    networkItem = EtpReferenceNetworkItem(Event);

    if (networkItem)
    {
        networkBlock = EtGetNetworkBlock(networkItem);

        if (Event->Type == EtEtwNetworkReceiveType)
        {
            networkBlock->ReceiveRaw += Event->TransferSize;
            networkBlock->ReceiveCount++;
        }
        else
        {
            networkBlock->SendRaw += Event->TransferSize;
            networkBlock->SendCount++;
        }

        PhDereferenceObject(networkItem);
    }
}

/**
 * Callback for process provider updates.
 *
 * \param Parameter The update event parameters.
 * \param Context Unused.
 */
_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI EtEtwProcessesUpdatedCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PROVIDER_UPDATED_EVENT updateEvent = Parameter;
    ULONG runCount = updateEvent->RunCount;
    ULONG64 maxDiskValue = 0;
    ULONG64 maxNetworkValue = 0;
    PET_PROCESS_BLOCK maxDiskBlock = NULL;
    PET_PROCESS_BLOCK maxNetworkBlock = NULL;
    PLIST_ENTRY listEntry;

    if (runCount < 2)
        return;

    // Since Windows 8, we no longer get the correct process/thread IDs in the
    // event headers for disk events. We need to update our process information since
    // etwmon uses our EtThreadIdToProcessId function. (wj32)
    if (EtWindowsVersion >= WINDOWS_8 && EtEtwEnabled)
        EtpUpdateProcessInformation();

    // ETW is extremely lazy when it comes to flushing buffers, so we must do it manually. (wj32)
    //EtFlushEtwSession();

    // Update global statistics.
    PhUpdateDelta(&EtDiskReadDelta, EtpDiskReadRaw);
    PhUpdateDelta(&EtDiskWriteDelta, EtpDiskWriteRaw);
    PhUpdateDelta(&EtNetworkReceiveDelta, EtpNetworkReceiveRaw);
    PhUpdateDelta(&EtNetworkSendDelta, EtpNetworkSendRaw);

    PhUpdateDelta(&EtDiskReadCountDelta, EtDiskReadCount);
    PhUpdateDelta(&EtDiskWriteCountDelta, EtDiskWriteCount);
    PhUpdateDelta(&EtNetworkReceiveCountDelta, EtNetworkReceiveCount);
    PhUpdateDelta(&EtNetworkSendCountDelta, EtNetworkSendCount);

    // Update per-process statistics.
    // Note: no lock is needed because we only ever modify the list on this same thread. (wj32)

    listEntry = EtProcessBlockListHead.Flink;

    while (listEntry != &EtProcessBlockListHead)
    {
        PET_PROCESS_BLOCK block;

        block = CONTAINING_RECORD(listEntry, ET_PROCESS_BLOCK, ListEntry);

        if (EtDiskCountersEnabled)
        {
            if (EtWindowsVersion >= WINDOWS_10_RS3)
            {
                ULONG64 diskReads = block->ProcessItem->DiskCounters.ReadOperationCount;
                ULONG64 diskWrites = block->ProcessItem->DiskCounters.WriteOperationCount;
                ULONG64 diskReadRaw = block->ProcessItem->DiskCounters.BytesRead;
                ULONG64 diskWriteRaw = block->ProcessItem->DiskCounters.BytesWritten;

                if (block->DiskReadCount < diskReads)
                    block->DiskReadCount = diskReads;
                if (block->DiskWriteCount < diskWrites)
                    block->DiskWriteCount = diskWrites;
                if (block->DiskReadRaw < diskReadRaw)
                    block->DiskReadRaw = diskReadRaw;
                if (block->DiskWriteRaw < diskWriteRaw)
                    block->DiskWriteRaw = diskWriteRaw;
            }
        }

        // Outside the disk counters setting on purpose: these are the process provider's own
        // network counters, which it reads on 24H2 whatever that setting says, and nesting them
        // here reported a real zero for every process whenever disk counters were turned off.
        if (EtWindowsVersion >= WINDOWS_11_24H2)
        {
            ULONG64 networkReadRaw = block->ProcessItem->NetworkCounters.BytesIn;
            ULONG64 networkWriteRaw = block->ProcessItem->NetworkCounters.BytesOut;

            if (block->NetworkReceiveRaw < networkReadRaw)
                block->NetworkReceiveRaw = networkReadRaw;
            if (block->NetworkSendRaw < networkWriteRaw)
                block->NetworkSendRaw = networkWriteRaw;
        }

        PhUpdateDelta(&block->DiskReadDelta, block->DiskReadCount);
        PhUpdateDelta(&block->DiskReadRawDelta, block->DiskReadRaw);
        PhUpdateDelta(&block->DiskWriteDelta, block->DiskWriteCount);
        PhUpdateDelta(&block->DiskWriteRawDelta, block->DiskWriteRaw);
        PhUpdateDelta(&block->NetworkReceiveDelta, block->NetworkReceiveCount);
        PhUpdateDelta(&block->NetworkReceiveRawDelta, block->NetworkReceiveRaw);
        PhUpdateDelta(&block->NetworkSendDelta, block->NetworkSendCount);
        PhUpdateDelta(&block->NetworkSendRawDelta, block->NetworkSendRaw);
        PhUpdateDelta(&block->FirewallAllowDelta, block->FirewallAllowCount);
        PhUpdateDelta(&block->FirewallBlockDelta, block->FirewallBlockCount);

        if (!block->HaveDiskSample)
        {
            block->DiskReadDelta.Delta = 0;
            block->DiskReadRawDelta.Delta = 0;
            block->DiskWriteDelta.Delta = 0;
            block->DiskWriteRawDelta.Delta = 0;
            block->NetworkReceiveDelta.Delta = 0;
            block->NetworkReceiveRawDelta.Delta = 0;
            block->NetworkSendDelta.Delta = 0;
            block->NetworkSendRawDelta.Delta = 0;
            block->HaveDiskSample = TRUE;
        }

        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->DiskReadCountMin, block->DiskReadCountMax, block->DiskReadCountDiff, block->DiskReadCount);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->DiskReadRawMin, block->DiskReadRawMax, block->DiskReadRawDiff, block->DiskReadRawDelta.Value);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->DiskReadRawDeltaMin, block->DiskReadRawDeltaMax, block->DiskReadRawDeltaDiff, block->DiskReadRawDelta.Delta);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->DiskWriteCountMin, block->DiskWriteCountMax, block->DiskWriteCountDiff, block->DiskWriteCount);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->DiskWriteRawMin, block->DiskWriteRawMax, block->DiskWriteRawDiff, block->DiskWriteRawDelta.Value);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->DiskWriteRawDeltaMin, block->DiskWriteRawDeltaMax, block->DiskWriteRawDeltaDiff, block->DiskWriteRawDelta.Delta);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->DiskTotalCountMin, block->DiskTotalCountMax, block->DiskTotalCountDiff, block->DiskReadCount + block->DiskWriteCount);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->DiskTotalRawMin, block->DiskTotalRawMax, block->DiskTotalRawDiff, block->DiskReadRawDelta.Value + block->DiskWriteRawDelta.Value);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->DiskTotalRawDeltaMin, block->DiskTotalRawDeltaMax, block->DiskTotalRawDeltaDiff, block->DiskReadRawDelta.Delta + block->DiskWriteRawDelta.Delta);

        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->NetworkReceiveCountMin, block->NetworkReceiveCountMax, block->NetworkReceiveCountDiff, block->NetworkReceiveCount);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->NetworkReceiveRawMin, block->NetworkReceiveRawMax, block->NetworkReceiveRawDiff, block->NetworkReceiveRawDelta.Value);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->NetworkReceiveRawDeltaMin, block->NetworkReceiveRawDeltaMax, block->NetworkReceiveRawDeltaDiff, block->NetworkReceiveRawDelta.Delta);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->NetworkSendCountMin, block->NetworkSendCountMax, block->NetworkSendCountDiff, block->NetworkSendCount);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->NetworkSendRawMin, block->NetworkSendRawMax, block->NetworkSendRawDiff, block->NetworkSendRawDelta.Value);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->NetworkSendRawDeltaMin, block->NetworkSendRawDeltaMax, block->NetworkSendRawDeltaDiff, block->NetworkSendRawDelta.Delta);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->NetworkTotalCountMin, block->NetworkTotalCountMax, block->NetworkTotalCountDiff, block->NetworkReceiveCount + block->NetworkSendCount);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->NetworkTotalRawMin, block->NetworkTotalRawMax, block->NetworkTotalRawDiff, block->NetworkReceiveRawDelta.Value + block->NetworkSendRawDelta.Value);
        ET_UPDATE_PROCESS_STATISTICS_MINMAX(block->NetworkTotalRawDeltaMin, block->NetworkTotalRawDeltaMax, block->NetworkTotalRawDeltaDiff, block->NetworkReceiveRawDelta.Delta + block->NetworkSendRawDelta.Delta);

        if (maxDiskValue < block->DiskReadRawDelta.Delta + block->DiskWriteRawDelta.Delta)
        {
            maxDiskValue = block->DiskReadRawDelta.Delta + block->DiskWriteRawDelta.Delta;
            maxDiskBlock = block;
        }

        if (maxNetworkValue < block->NetworkReceiveRawDelta.Delta + block->NetworkSendRawDelta.Delta)
        {
            maxNetworkValue = block->NetworkReceiveRawDelta.Delta + block->NetworkSendRawDelta.Delta;
            maxNetworkBlock = block;
        }

        if (runCount != 0)
        {
            block->CurrentDiskRead = block->DiskReadRawDelta.Delta;
            block->CurrentDiskWrite = block->DiskWriteRawDelta.Delta;
            block->CurrentNetworkSend = block->NetworkSendRawDelta.Delta;
            block->CurrentNetworkReceive = block->NetworkReceiveRawDelta.Delta;

            EtAddProcessHistory_ULONG64(&block->DiskReadHistory, block->CurrentDiskRead);
            EtAddProcessHistory_ULONG64(&block->DiskWriteHistory, block->CurrentDiskWrite);
            EtAddProcessHistory_ULONG64(&block->NetworkSendHistory, block->CurrentNetworkSend);
            EtAddProcessHistory_ULONG64(&block->NetworkReceiveHistory, block->CurrentNetworkReceive);
        }

        listEntry = listEntry->Flink;
    }

    // Update history buffers.

    if (runCount != 0)
    {
        PhAddItemCircularBuffer_ULONG(&EtDiskReadHistory, EtDiskReadDelta.Delta);
        PhAddItemCircularBuffer_ULONG(&EtDiskWriteHistory, EtDiskWriteDelta.Delta);
        PhAddItemCircularBuffer_ULONG(&EtNetworkReceiveHistory, EtNetworkReceiveDelta.Delta);
        PhAddItemCircularBuffer_ULONG(&EtNetworkSendHistory, EtNetworkSendDelta.Delta);

        if (maxDiskBlock)
        {
            PhAddItemCircularBuffer_ULONG(&EtMaxDiskHistory, HandleToUlong(maxDiskBlock->ProcessItem->ProcessId));
#ifdef PH_RECORD_MAX_USAGE
            PhAddItemCircularBuffer_ULONG64(&PhMaxDiskUsageHistory, maxDiskValue);
#endif
            PhReferenceProcessRecordForStatistics(maxDiskBlock->ProcessItem->Record);
        }
        else
        {
            PhAddItemCircularBuffer_ULONG(&EtMaxDiskHistory, 0);
#ifdef PH_RECORD_MAX_USAGE
            PhAddItemCircularBuffer_ULONG64(&PhMaxDiskUsageHistory, 0);
#endif
        }

        if (maxNetworkBlock)
        {
            PhAddItemCircularBuffer_ULONG(&EtMaxNetworkHistory, HandleToUlong(maxNetworkBlock->ProcessItem->ProcessId));
#ifdef PH_RECORD_MAX_USAGE
            PhAddItemCircularBuffer_ULONG64(&PhMaxNetworkUsageHistory, maxNetworkValue);
#endif
            PhReferenceProcessRecordForStatistics(maxNetworkBlock->ProcessItem->Record);
        }
        else
        {
            PhAddItemCircularBuffer_ULONG(&EtMaxNetworkHistory, 0);
#ifdef PH_RECORD_MAX_USAGE
            PhAddItemCircularBuffer_ULONG64(&PhMaxNetworkUsageHistory, 0);
#endif
        }
    }
}

/**
 * Callback for network item provider updates.
 *
 * \param Parameter The update event parameters.
 * \param Context Unused.
 */
_Function_class_(PH_CALLBACK_FUNCTION)
VOID NTAPI EtEtwNetworkItemsUpdatedCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PPH_PROVIDER_UPDATED_EVENT updateEvent = Parameter;
    PLIST_ENTRY listEntry;

    // ETW is flushed in the processes-updated callback above. This may cause us the network
    // blocks to all fall one update interval behind, however.

    // Update per-connection statistics.
    // Note: no lock is needed because we only ever modify the list on this same thread.

    listEntry = EtNetworkBlockListHead.Flink;

    while (listEntry != &EtNetworkBlockListHead)
    {
        PET_NETWORK_BLOCK block;
        PH_UINT64_DELTA oldDeltas[4];

        block = CONTAINING_RECORD(listEntry, ET_NETWORK_BLOCK, ListEntry);

        memcpy(oldDeltas, block->Deltas, sizeof(block->Deltas));

        PhUpdateDelta(&block->ReceiveDelta, block->ReceiveCount);
        PhUpdateDelta(&block->ReceiveRawDelta, block->ReceiveRaw);
        PhUpdateDelta(&block->SendDelta, block->SendCount);
        PhUpdateDelta(&block->SendRawDelta, block->SendRaw);

        if (!block->HaveFirstSample)
        {
            block->ReceiveDelta.Delta = 0;
            block->ReceiveRawDelta.Delta = 0;
            block->SendDelta.Delta = 0;
            block->SendRawDelta.Delta = 0;
            block->HaveFirstSample = TRUE;
        }

        if (memcmp(oldDeltas, block->Deltas, sizeof(block->Deltas)))
        {
            // Values have changed. Invalidate the network node.
            PhAcquireQueuedLockExclusive(&block->TextCacheLock);
            memset(block->TextCacheValid, 0, sizeof(block->TextCacheValid));
            PhReleaseQueuedLockExclusive(&block->TextCacheLock);
        }

        listEntry = listEntry->Flink;
    }
}

/**
 * Updates the internal process information cache.
 */
VOID EtpUpdateProcessInformation(
    VOID
    )
{
    PVOID processes;
    PPH_HASHTABLE table = NULL;
    PPH_HASHTABLE oldTable;

    // This callback runs after the process provider publishes its snapshot. Only the IDs
    // are needed by the ETW thread, so release the full snapshot before publishing.
    if (PhDuplicateProcessInformation(&processes) || NT_SUCCESS(PhEnumProcesses(&processes)))
    {
        PH_PLUGIN_SYSTEM_STATISTICS statistics;
        PSYSTEM_PROCESS_INFORMATION process = PH_FIRST_PROCESS(processes);

        PhPluginGetSystemStatistics(&statistics);
        table = PhCreateSimpleHashtable(statistics.NumberOfThreads);

        do
        {
            // The idle thread view can assign per-CPU display IDs that overlap real TIDs.
            if (process->UniqueProcessId == SYSTEM_IDLE_PROCESS_ID)
            {
                if (process->NumberOfThreads)
                    PhAddItemSimpleHashtable(table, NULL, SYSTEM_IDLE_PROCESS_ID);
                continue;
            }

            for (ULONG i = 0; i < process->NumberOfThreads; i++)
                PhAddItemSimpleHashtable(table, process->Threads[i].ClientId.UniqueThread, process->UniqueProcessId);
        } while (process = PH_NEXT_PROCESS(process));

        PhFree(processes);
    }

    PhAcquireQueuedLockExclusive(&EtpThreadProcessTableLock);
    oldTable = EtpThreadProcessTable;
    EtpThreadProcessTable = table;
    PhReleaseQueuedLockExclusive(&EtpThreadProcessTableLock);

    if (oldTable)
        PhDereferenceObject(oldTable);
}

/**
 * Converts a thread ID to its corresponding process ID using the cached process information.
 *
 * \param ThreadId The thread ID to look up.
 * \return The corresponding process ID, or SYSTEM_PROCESS_ID if not found.
 */
HANDLE EtThreadIdToProcessId(
    _In_ HANDLE ThreadId
    )
{
    HANDLE processId = SYSTEM_PROCESS_ID;

    PhAcquireQueuedLockShared(&EtpThreadProcessTableLock);

    if (EtpThreadProcessTable)
    {
        // The idle process has a NULL ID, distinct from an unknown thread.
        PHANDLE entry = PhFindItemSimpleHashtable(EtpThreadProcessTable, ThreadId);

        if (entry)
            processId = *entry;
    }

    PhReleaseQueuedLockShared(&EtpThreadProcessTableLock);

    return processId;
}

