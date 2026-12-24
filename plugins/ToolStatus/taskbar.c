/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     dmex    2020-2026
 *
 */

#include "toolstatus.h"

volatile PH_TASKBAR_ICON TaskbarListIconType = TASKBAR_ICON_NONE;
volatile BOOLEAN TaskbarMainWndExiting = FALSE;
static PH_QUEUED_LOCK TaskbarEventLock = PH_QUEUED_LOCK_INIT;
static HANDLE TaskbarEventHandle = NULL;

static VOID TaskbarDrawCpuUsage(
    _In_ PPH_ICON_BITMAP Bitmap,
    _In_ PPH_PLUGIN_SYSTEM_STATISTICS Statistics
    )
{
    LONG width = Bitmap->Width;
    LONG height = Bitmap->Height;
    HDC hdc = Bitmap->Hdc;
    COLORREF kColor = PhGetIntegerSetting(SETTING_COLOR_CPU_KERNEL);
    COLORREF uColor = PhGetIntegerSetting(SETTING_COLOR_CPU_USER);
    COLORREF kbColor = PhHalveColorBrightness(kColor);
    COLORREF ubColor = PhHalveColorBrightness(uColor);
    FLOAT k = Statistics->CpuKernelUsage;
    FLOAT u = Statistics->CpuUserUsage;
    LONG kl = (LONG)(k * height);
    LONG ul = (LONG)(u * height);
    RECT rect;
    HBRUSH dcBrush;
    HPEN dcPen;
    POINT points[2];

    dcBrush = PhGetStockBrush(DC_BRUSH);
    dcPen = PhGetStockPen(DC_PEN);
    rect.left = 0;
    rect.top = 0;
    rect.right = width;
    rect.bottom = height;
    SelectBrush(hdc, dcBrush);
    SetDCBrushColor(hdc, RGB(0x00, 0x00, 0x00));
    FillRect(hdc, &rect, dcBrush);

    // Draw the base line.
    if (kl + ul == 0)
    {
        SelectPen(hdc, dcPen);
        SetDCPenColor(hdc, uColor);
        points[0].x = 0;
        points[0].y = height - 1;
        points[1].x = width;
        points[1].y = height - 1;
        Polyline(hdc, points, 2);
    }
    else
    {
        rect.left = 0;
        rect.top = height - ul - kl;
        rect.right = width;
        rect.bottom = height - kl;
        SelectBrush(hdc, dcBrush);
        SetDCBrushColor(hdc, ubColor);
        FillRect(hdc, &rect, dcBrush);

        points[0].x = 0;
        points[0].y = height - 1 - ul - kl;
        if (points[0].y < 0) points[0].y = 0;
        points[1].x = width;
        points[1].y = points[0].y;
        SelectPen(hdc, dcPen);
        SetDCPenColor(hdc, uColor);
        Polyline(hdc, points, 2);

        if (kl != 0)
        {
            rect.left = 0;
            rect.top = height - kl;
            rect.right = width;
            rect.bottom = height;
            SelectBrush(hdc, dcBrush);
            SetDCBrushColor(hdc, kbColor);
            FillRect(hdc, &rect, dcBrush);

            points[0].x = 0;
            points[0].y = height - 1 - kl;
            if (points[0].y < 0) points[0].y = 0;
            points[1].x = width;
            points[1].y = points[0].y;
            SelectPen(hdc, dcPen);
            SetDCPenColor(hdc, kColor);
            Polyline(hdc, points, 2);
        }
    }
}

static BOOLEAN TaskbarDrawHistory(
    _In_ PPH_ICON_BITMAP Bitmap,
    _In_ PH_TASKBAR_ICON Type,
    _In_ PPH_PLUGIN_SYSTEM_STATISTICS Statistics
    )
{
    PH_GRAPH_DRAW_INFO drawInfo = { 0 };
    ULONG capacity = PH_GRAPH_DATA_COUNT((ULONG)Bitmap->Width, 2);
    ULONG stride = ALIGN_UP_BY(capacity, 8);
    ULONG lines = Type == TASKBAR_ICON_IO_HISTORY ? 3 : Type == TASKBAR_ICON_CPU_HISTORY ? 2 : 1;
    PFLOAT data;
    COLORREF color1;
    COLORREF color2 = 0;
    BOOLEAN transparent;

    drawInfo.Width = Bitmap->Width;
    drawInfo.Height = Bitmap->Height;
    drawInfo.Step = 2;

    // The I/O graph also needs scratch space for the "other" series.
    data = PhAllocateStack(sizeof(FLOAT) * stride * lines);
    if (!data)
        return FALSE;

    drawInfo.LineData1 = data;

    switch (Type)
    {
    case TASKBAR_ICON_CPU_HISTORY:
        drawInfo.Flags = PH_GRAPH_USE_LINE_2;
        drawInfo.LineData2 = data + stride;
        drawInfo.LineDataCount = min(capacity, min(Statistics->CpuKernelHistory->Count, Statistics->CpuUserHistory->Count));
        PhCopyCircularBuffer_FLOAT(Statistics->CpuKernelHistory, data, drawInfo.LineDataCount);
        PhCopyCircularBuffer_FLOAT(Statistics->CpuUserHistory, drawInfo.LineData2, drawInfo.LineDataCount);
        color1 = PhGetIntegerSetting(SETTING_COLOR_CPU_KERNEL);
        color2 = PhGetIntegerSetting(SETTING_COLOR_CPU_USER);
        break;
    case TASKBAR_ICON_IO_HISTORY:
        {
            ULONG count = min(capacity, Statistics->IoReadHistory->Count);
            PFLOAT scratch = data + 2 * stride;
            FLOAT scale;

            count = min(count, min(Statistics->IoOtherHistory->Count, Statistics->IoWriteHistory->Count));
            drawInfo.Flags = PH_GRAPH_USE_LINE_2;
            drawInfo.LineData2 = data + stride;
            drawInfo.LineDataCount = count;
            PhCopyConvertCircularBufferULONG64(Statistics->IoReadHistory, data, count);
            PhCopyConvertCircularBufferULONG64(Statistics->IoWriteHistory, drawInfo.LineData2, count);
            PhCopyConvertCircularBufferULONG64(Statistics->IoOtherHistory, scratch, count);
            PhAddMemorySingles(data, scratch, count);
            scale = PhAddPlusMaxMemorySingles(data, drawInfo.LineData2, count);
            scale = max(scale, 1024.0f * 1024.0f);
            PhDivideSinglesBySingle(data, scale, count);
            PhDivideSinglesBySingle(drawInfo.LineData2, scale, count);
            color1 = PhGetIntegerSetting(SETTING_COLOR_IO_READ_OTHER);
            color2 = PhGetIntegerSetting(SETTING_COLOR_IO_WRITE);
        }
        break;
    case TASKBAR_ICON_COMMIT_HISTORY:
    case TASKBAR_ICON_PHYSICAL_HISTORY:
        {
            BOOLEAN commit = Type == TASKBAR_ICON_COMMIT_HISTORY;
            PPH_CIRCULAR_BUFFER_ULONG history = commit ? Statistics->CommitHistory : Statistics->PhysicalHistory;
            FLOAT limit = commit ? (FLOAT)Statistics->Performance->CommitLimit : (FLOAT)PhSystemBasicInformation.NumberOfPhysicalPages;

            if (limit > 0)
            {
                drawInfo.LineDataCount = min(capacity, history->Count);
                PhCopyConvertCircularBufferULONG(history, data, drawInfo.LineDataCount);
                PhDivideSinglesBySingle(data, limit, drawInfo.LineDataCount);
            }
            color1 = commit ? PhGetIntegerSetting(SETTING_COLOR_PRIVATE) : PhGetIntegerSetting(SETTING_COLOR_PHYSICAL);
        }
        break;
    default:
        PhFreeStack(data);
        return FALSE;
    }

    transparent = PhSiSetGraphStyleColors(&drawInfo, color1, color2, PhGraphSurfaceIcon);
    PhDrawGraphDirect(Bitmap->Hdc, Bitmap->Bits, &drawInfo);
    if (transparent)
        PhBitmapSetAlpha(Bitmap->Bits, drawInfo.Width, drawInfo.Height);

    PhFreeStack(data);
    return TRUE;
}

static HICON TaskbarCreateOverlay(
    _Inout_ PPH_ICON_BITMAP Bitmap,
    _In_ PH_TASKBAR_ICON Type
    )
{
    PH_PLUGIN_SYSTEM_STATISTICS statistics;
    HBITMAP oldBitmap;
    BOOLEAN drawn = TRUE;

    PhPluginGetSystemStatistics(&statistics);
    if (!statistics.Performance)
        return NULL;

    oldBitmap = PhBeginIconBitmap(Bitmap, PhGetTaskbarDpi());
    if (!oldBitmap)
        return NULL;

    if (Type == TASKBAR_ICON_CPU_USAGE)
        TaskbarDrawCpuUsage(Bitmap, &statistics);
    else
        drawn = TaskbarDrawHistory(Bitmap, Type, &statistics);

    SelectBitmap(Bitmap->Hdc, oldBitmap);
    return drawn ? PhCreateCachedBitmapIcon(Bitmap) : NULL;
}

_Function_class_(USER_THREAD_START_ROUTINE)
static NTSTATUS NTAPI TaskbarIconUpdateThread(
    _In_opt_ PVOID Context
    )
{
    HANDLE eventHandle = Context;
    HANDLE taskbar = NULL;
    PH_ICON_BITMAP bitmap = { 0 };

    PhSetThreadName(NtCurrentThread(), L"TaskbarIconUpdateThread");

    while (!TaskbarMainWndExiting && NT_SUCCESS(NtWaitForSingleObject(eventHandle, FALSE, NULL)))
    {
        PH_TASKBAR_ICON type = TaskbarListIconType;
        HICON overlayIcon;

        if (TaskbarMainWndExiting)
            break;

        if (type == TASKBAR_ICON_NONE)
        {
            if (taskbar)
            {
                PhTaskbarListSetOverlayIcon(taskbar, MainWindowHandle, NULL, NULL);
                PhTaskbarListDestroy(taskbar);
                taskbar = NULL;
            }

            PhDeleteIconBitmap(&bitmap);
            continue;
        }

        if (!taskbar && FAILED(PhTaskbarListCreate(&taskbar)))
            continue;

        overlayIcon = TaskbarCreateOverlay(&bitmap, type);
        if (overlayIcon)
        {
            if (!TaskbarMainWndExiting && type == TaskbarListIconType)
                PhTaskbarListSetOverlayIcon(taskbar, MainWindowHandle, overlayIcon, NULL);
            DestroyIcon(overlayIcon);
        }
    }

    if (taskbar)
        PhTaskbarListDestroy(taskbar);
    PhDeleteIconBitmap(&bitmap);

    PhAcquireQueuedLockExclusive(&TaskbarEventLock);
    TaskbarEventHandle = NULL;
    NtClose(eventHandle);
    PhReleaseQueuedLockExclusive(&TaskbarEventLock);

    return STATUS_SUCCESS;
}

VOID NTAPI TaskbarInitialize(
    VOID
    )
{
    HANDLE eventHandle;

    // Called on the main thread at startup and after a display style change.
    PhAcquireQueuedLockExclusive(&TaskbarEventLock);

    if (TaskbarEventHandle)
    {
        NtSetEvent(TaskbarEventHandle, NULL);
    }
    else if (!TaskbarMainWndExiting && TaskbarListIconType != TASKBAR_ICON_NONE &&
        NT_SUCCESS(PhCreateEvent(&eventHandle, EVENT_ALL_ACCESS, SynchronizationEvent, TRUE)))
    {
        if (NT_SUCCESS(PhCreateThread2(TaskbarIconUpdateThread, eventHandle)))
            TaskbarEventHandle = eventHandle;
        else
            NtClose(eventHandle);
    }

    PhReleaseQueuedLockExclusive(&TaskbarEventLock);
}

VOID NTAPI TaskbarUpdateEvents(
    VOID
    )
{
    PhAcquireQueuedLockShared(&TaskbarEventLock);
    if (TaskbarEventHandle)
        NtSetEvent(TaskbarEventHandle, NULL);
    PhReleaseQueuedLockShared(&TaskbarEventLock);
}
