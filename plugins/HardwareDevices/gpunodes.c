/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     dmex    2018-2026
 *
 */

#include "devices.h"

#define GRAPH_PADDING 5
static RECT NormalGraphTextMargin = { 5, 5, 5, 5 };
static RECT NormalGraphTextPadding = { 3, 3, 3, 3 };

INT_PTR CALLBACK GraphicsDeviceNodesDlgProc(
    _In_ HWND WindowHandle,
    _In_ UINT WindowMessage,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    );

_Function_class_(PH_GRAPH_MESSAGE_CALLBACK)
BOOLEAN GraphicsDeviceNodesMessageCallback(
    _In_ HWND WindowHandle,
    _In_ ULONG Message,
    _In_ PVOID Parameter1,
    _In_ PVOID Parameter2,
    _In_ PVOID Context
    );

_Function_class_(USER_THREAD_START_ROUTINE)
NTSTATUS EtpGpuNodesDialogThreadStart(
    _In_ PDV_GPU_SYSINFO_CONTEXT Context
    )
{
    BOOL result;
    HWND windowHandle;
    MSG message;
    PH_AUTO_POOL autoPool;

    PhInitializeAutoPool(&autoPool);

    // The previous dialog thread (if any) completed the rundown before exiting; re-arm it.
    PhInitializeRundownProtection(&Context->NodeWindowRundown);

    windowHandle = PhCreateDialog(
        PluginInstance->DllBase,
        MAKEINTRESOURCE(IDD_GPUDEVICE_NODES),
        NULL,
        GraphicsDeviceNodesDlgProc,
        Context
        );

    WritePointerRelease(&Context->NodeWindowHandle, windowHandle);
    PhSetEvent(&Context->NodeWindowInitializedEvent);

    // A failed creation has no window to post WM_QUIT.
    while (windowHandle && (result = GetMessage(&message, NULL, 0, 0)))
    {
        if (result == INT_ERROR)
            break;

        if (!IsDialogMessage(windowHandle, &message))
        {
            TranslateMessage(&message);
            DispatchMessage(&message);
        }

        PhDrainAutoPool(&autoPool);
    }

    PhDeleteAutoPool(&autoPool);

    if (windowHandle)
    {
        // Publish availability for the next dialog only after all posters have left.
        PhWaitForRundownProtection(&Context->NodeWindowRundown);
        WritePointerRelease(&Context->NodeWindowHandle, NULL);
    }

    PhDereferenceObject(Context);

    return STATUS_SUCCESS;
}

VOID GraphicsDeviceNodesGetGraphRect(
    _In_ PDV_GPU_NODES_WINDOW_CONTEXT Context,
    _In_ HWND WindowHandle,
    _In_ ULONG Index,
    _Out_ PRECT GraphRect
    )
{
    RECT clientRect;
    LONG numberOfRows;
    LONG numberOfColumns;
    LONG row;
    LONG column;
    LONG cellWidth;
    LONG cellHeight;

    numberOfRows = (LONG)sqrt(Context->NumberOfNodes);
    numberOfColumns = ((LONG)Context->NumberOfNodes + numberOfRows - 1) / numberOfRows;
    row = (LONG)Index / numberOfColumns;
    column = (LONG)Index % numberOfColumns;

    PhGetClientRect(WindowHandle, &clientRect);
    cellWidth = (clientRect.right - Context->LayoutMargin.left - Context->LayoutMargin.right - GRAPH_PADDING * (numberOfColumns - 1)) / numberOfColumns;
    cellHeight = (clientRect.bottom - Context->LayoutMargin.top - Context->LayoutMargin.bottom - GRAPH_PADDING * (numberOfRows - 1)) / numberOfRows;

    GraphRect->left = Context->LayoutMargin.left + (cellWidth + GRAPH_PADDING) * column;
    GraphRect->top = Context->LayoutMargin.top + (cellHeight + GRAPH_PADDING) * row;
    GraphRect->right = GraphRect->left + cellWidth;
    GraphRect->bottom = GraphRect->top + cellHeight;

    // Give the last row and column the remaining space; the size we calculated might be off
    // by a few pixels due to integer division.
    if (column == numberOfColumns - 1)
        GraphRect->right = clientRect.right - Context->LayoutMargin.right;
    if (row == numberOfRows - 1)
        GraphRect->bottom = clientRect.bottom - Context->LayoutMargin.bottom;
}

VOID GraphicsDeviceShowNodesDialog(
    _In_ PDV_GPU_SYSINFO_CONTEXT Context,
    _In_ HWND ParentWindowHandle
    )
{
    HWND windowHandle;
    ULONG nodeCount;

    PhAcquireQueuedLockShared(&Context->DeviceEntry->GpuNodesHistoryLock);
    nodeCount = Context->DeviceEntry->NumberOfNodes;
    PhReleaseQueuedLockShared(&Context->DeviceEntry->GpuNodesHistoryLock);

    if (!nodeCount)
    {
        PhShowError2(ParentWindowHandle, PhLocalizeString(L"There are no graphics nodes to display."), L"%s", L"");
        return;
    }

    if (!ReadPointerAcquire(&Context->NodeWindowHandle))
    {
        // Reconnection can change the adapter topology before WM_INITDIALOG runs.
        Context->NodeWindowNodeCount = nodeCount;
        PhReferenceObject(Context);

        // This UI thread owns the start handshake. The worker may fail before we begin waiting.
        PhResetEvent(&Context->NodeWindowInitializedEvent);
        if (!NT_SUCCESS(PhCreateThread2(EtpGpuNodesDialogThreadStart, Context)))
        {
            PhShowError2(ParentWindowHandle, PhLocalizeString(L"Unable to create the window."), L"%s", L"");
            PhDereferenceObject(Context);
            return;
        }

        PhWaitForEvent(&Context->NodeWindowInitializedEvent, NULL);
        if (!ReadPointerAcquire(&Context->NodeWindowHandle))
        {
            PhShowError2(ParentWindowHandle, PhLocalizeString(L"Unable to create the window."), L"%s", L"");
            return;
        }
    }

    // The dialog thread waits for the rundown before clearing NodeWindowHandle, so the
    // handle is stable while it is held. If the thread already exited, skip the post.
    if (PhAcquireRundownProtection(&Context->NodeWindowRundown))
    {
        windowHandle = Context->NodeWindowHandle;

        if (windowHandle)
            PostMessage(windowHandle, WM_PH_SHOW_DIALOG, 0, 0);

        PhReleaseRundownProtection(&Context->NodeWindowRundown);
    }
}

_Function_class_(PH_CALLBACK_FUNCTION)
static VOID ProcessesUpdatedCallback(
    _In_opt_ PVOID Parameter,
    _In_opt_ PVOID Context
    )
{
    PDV_GPU_NODES_WINDOW_CONTEXT context = Context;
    if (!context) return;

    //D3DKMT_HANDLE adapterHandle;
    //LUID adapterLuid;
    //
    //if (NT_SUCCESS(GraphicsOpenAdapterFromDeviceName(&adapterHandle, &adapterLuid, PhGetString(context->DeviceEntry->Id.DevicePath))))
    //{
    //    for (ULONG i = 0; i < context->DeviceEntry->NumberOfNodes; i++)
    //    {
    //        ULONG64 frequency;
    //        ULONG64 maxFrequency;
    //        ULONG64 maxFrequencyOC;
    //        ULONG voltage;
    //        ULONG voltageMax;
    //        ULONG voltageMaxOC;
    //        ULONG64 maxTransitionLatency;
    //
    //        if (NT_SUCCESS(GraphicsQueryAdapterDeviceNodePerfData(
    //            adapterHandle,
    //            i,
    //            &frequency,
    //            &maxFrequency,
    //            &maxFrequencyOC,
    //            &voltage,
    //            &voltageMax,
    //            &voltageMaxOC,
    //            &maxTransitionLatency
    //            )))
    //        {
    //            dprintf("Node %lu: frequency=%llu, maxFrequency=%llu, maxFrequencyOC=%llu, voltage=%lu, voltageMax=%lu, voltageMaxOC=%lu, maxTransitionLatency=%llu\n",
    //                i, frequency, maxFrequency, maxFrequencyOC, voltage, voltageMax, voltageMaxOC, maxTransitionLatency);
    //        }
    //    }
    //
    //    GraphicsCloseAdapterHandle(adapterHandle);
    //}

    PostMessage(context->WindowHandle, WM_PH_UPDATE_DIALOG, 0, 0);
}

// Called only by the dialog thread. Destroy child windows before freeing their graph state.
static VOID GraphicsDeleteNodeGraphs(
    _Inout_ PDV_GPU_NODES_WINDOW_CONTEXT Context
    )
{
    ULONG count = Context->NumberOfNodes;

    Context->NumberOfNodes = 0;
    for (ULONG i = 0; i < count; i++)
    {
        if (Context->GraphHandle[i])
            DestroyWindow(Context->GraphHandle[i]);
        PhDeleteGraphState(&Context->GraphState[i]);
    }

    if (Context->NodeNameList)
    {
        PhDereferenceObjects(Context->NodeNameList->Items, Context->NodeNameList->Count);
        PhClearReference(&Context->NodeNameList);
    }

    PhFree(Context->GraphHandle);
    PhFree(Context->GraphState);
    Context->GraphHandle = NULL;
    Context->GraphState = NULL;
}

static VOID GraphicsCreateNodeGraphs(
    _Inout_ PDV_GPU_NODES_WINDOW_CONTEXT Context,
    _In_ ULONG NodeCount
    )
{
    HWND WindowHandle = Context->WindowHandle;
    ULONG numberOfRows;
    ULONG numberOfColumns;
    RECT rect;

    if (!NodeCount)
        return;

    Context->NumberOfNodes = NodeCount;
    Context->GraphHandle = PhAllocateZero(sizeof(HWND) * Context->NumberOfNodes);
    Context->GraphState = PhAllocateZero(sizeof(PH_GRAPH_STATE) * Context->NumberOfNodes);

    for (ULONG i = 0; i < Context->NumberOfNodes; i++)
    {
        PH_GRAPH_CREATEPARAMS graphCreateParams;
        RECT graphRect;

        memset(&graphCreateParams, 0, sizeof(PH_GRAPH_CREATEPARAMS));
        graphCreateParams.Size = sizeof(PH_GRAPH_CREATEPARAMS);
        graphCreateParams.Callback = GraphicsDeviceNodesMessageCallback;
        graphCreateParams.Context = Context;

        GraphicsDeviceNodesGetGraphRect(Context, WindowHandle, i, &graphRect);

        PhInitializeGraphState(&Context->GraphState[i]);
        Context->GraphHandle[i] = PhCreateWindow(
            PH_GRAPH_CLASSNAME,
            NULL,
            WS_VISIBLE | WS_CHILD | WS_BORDER | WS_CLIPSIBLINGS,
            graphRect.left,
            graphRect.top,
            graphRect.right - graphRect.left,
            graphRect.bottom - graphRect.top,
            WindowHandle,
            UlongToPtr(i),
            NULL,
            &graphCreateParams
            );
        if (!Context->GraphHandle[i])
        {
            // Drop the partial layout so the next update retries the entire node set.
            Context->NumberOfNodes = i + 1;
            GraphicsDeleteNodeGraphs(Context);
            return;
        }

        Graph_SetTooltip(Context->GraphHandle[i], TRUE);
    }

    // Calculate the minimum size.

    numberOfRows = (ULONG)sqrt(Context->NumberOfNodes);
    numberOfColumns = (Context->NumberOfNodes + numberOfRows - 1) / numberOfRows;
    Context->MinimumSize.left = 0;
    Context->MinimumSize.top = 0;
    Context->MinimumSize.right = 55;
    Context->MinimumSize.bottom = 60;
    MapDialogRect(WindowHandle, &Context->MinimumSize);
    Context->MinimumSize.right += (Context->MinimumSize.right + GRAPH_PADDING) * numberOfColumns;
    Context->MinimumSize.bottom += (Context->MinimumSize.bottom + GRAPH_PADDING) * numberOfRows;

    // On reconnection keep the placement and enlarge only if more space is needed.
    if (!IsWindowVisible(WindowHandle))
    {
        SetWindowPos(WindowHandle, NULL, 0, 0, Context->MinimumSize.right, Context->MinimumSize.bottom,
            SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOZORDER);
    }
    else if (GetWindowRect(WindowHandle, &rect) && !IsZoomed(WindowHandle) && !IsIconic(WindowHandle))
    {
        LONG width = rect.right - rect.left;
        LONG height = rect.bottom - rect.top;

        if (width < Context->MinimumSize.right || height < Context->MinimumSize.bottom)
        {
            SetWindowPos(WindowHandle, NULL, 0, 0, max(width, Context->MinimumSize.right),
                max(height, Context->MinimumSize.bottom), SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOZORDER);
        }
    }

    {
        D3DKMT_HANDLE adapterHandle;
        LUID adapterLuid;

        if (NT_SUCCESS(GraphicsOpenAdapterFromDeviceName(&adapterHandle, &adapterLuid, PhGetString(Context->DeviceEntry->Id.DevicePath))))
        {
            Context->NodeNameList = GraphicsQueryDeviceNodeList(adapterHandle, Context->NumberOfNodes);
            GraphicsCloseAdapterHandle(adapterHandle);
        }
    }
}

INT_PTR CALLBACK GraphicsDeviceNodesDlgProc(
    _In_ HWND WindowHandle,
    _In_ UINT WindowMessage,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam
    )
{
    PDV_GPU_NODES_WINDOW_CONTEXT context = NULL;

    if (WindowMessage == WM_INITDIALOG)
    {
        context = PhAllocateZero(sizeof(DV_GPU_NODES_WINDOW_CONTEXT));
        context->DeviceEntry = PhReferenceObject(((PDV_GPU_SYSINFO_CONTEXT)lParam)->DeviceEntry);

        PhSetWindowContext(WindowHandle, PH_WINDOW_CONTEXT_DEFAULT, context);
    }
    else
    {
        context = PhGetWindowContext(WindowHandle, PH_WINDOW_CONTEXT_DEFAULT);
    }

    if (context == NULL)
        return FALSE;

    switch (WindowMessage)
    {
    case WM_INITDIALOG:
        {
            context->WindowHandle = WindowHandle;

            PhSetApplicationWindowIcon(WindowHandle);

            PhInitializeLayoutManager(&context->LayoutManager, WindowHandle);
            context->LayoutMargin = PhAddLayoutItem(&context->LayoutManager, GetDlgItem(WindowHandle, IDC_LAYOUT), NULL, PH_ANCHOR_ALL)->Margin;

            GraphicsCreateNodeGraphs(context, ((PDV_GPU_SYSINFO_CONTEXT)lParam)->NodeWindowNodeCount);

            // Note: This dialog must be centered after all other graphs and controls have been added.
            if (PhValidWindowPlacementFromSetting(SETTING_NAME_GRAPHICS_NODES_WINDOW_POSITION))
                PhLoadWindowPlacementFromSetting(SETTING_NAME_GRAPHICS_NODES_WINDOW_POSITION, SETTING_NAME_GRAPHICS_NODES_WINDOW_SIZE, WindowHandle);
            else
                PhCenterWindow(WindowHandle, NULL);

            PhRegisterCallback(
                PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent),
                ProcessesUpdatedCallback,
                context,
                &context->ProcessesUpdatedCallbackRegistration
                );

            PhInitializeWindowTheme(WindowHandle, !!PhGetIntegerSetting(SETTING_ENABLE_THEME_SUPPORT));
        }
        break;
    case WM_DESTROY:
        {
            PhUnregisterCallback(PhGetGeneralCallback(GeneralCallbackProcessProviderUpdatedEvent), &context->ProcessesUpdatedCallbackRegistration);

            PhSaveWindowPlacementToSetting(SETTING_NAME_GRAPHICS_NODES_WINDOW_POSITION, SETTING_NAME_GRAPHICS_NODES_WINDOW_SIZE, WindowHandle);

            GraphicsDeleteNodeGraphs(context);
            PhClearReference(&context->Description);

            PhDeleteLayoutManager(&context->LayoutManager);

            if (context->DeviceEntry)
            {
                PhDereferenceObject(context->DeviceEntry);
            }

            PostQuitMessage(0);
        }
        break;
    case WM_NCDESTROY:
        {
            PhRemoveWindowContext(WindowHandle, PH_WINDOW_CONTEXT_DEFAULT);
            PhFree(context);
        }
        break;
    case WM_SIZE:
        {
            HDWP deferHandle;
            RECT graphRect;

            if (!(context->GraphState && context->GraphHandle))
                break;

            for (ULONG i = 0; i < context->NumberOfNodes; i++)
            {
                context->GraphState[i].Valid = FALSE;
                context->GraphState[i].TooltipIndex = ULONG_MAX;
            }

            PhLayoutManagerLayout(&context->LayoutManager);

            deferHandle = BeginDeferWindowPos(context->NumberOfNodes);

            for (ULONG i = 0; i < context->NumberOfNodes; i++)
            {
                if (!context->GraphHandle[i])
                    continue;

                GraphicsDeviceNodesGetGraphRect(context, WindowHandle, i, &graphRect);

                deferHandle = DeferWindowPos(
                    deferHandle,
                    context->GraphHandle[i],
                    NULL,
                    graphRect.left,
                    graphRect.top,
                    graphRect.right - graphRect.left,
                    graphRect.bottom - graphRect.top,
                    SWP_NOACTIVATE | SWP_NOZORDER
                    );
            }

            EndDeferWindowPos(deferHandle);
        }
        break;
    case WM_SIZING:
        {
            PhResizingMinimumSize((PRECT)lParam, wParam, context->MinimumSize.right, context->MinimumSize.bottom);
        }
        break;
    case WM_COMMAND:
        {
            switch (GET_WM_COMMAND_ID(wParam, lParam))
            {
            case IDCANCEL:
                DestroyWindow(WindowHandle);
                break;
            }
        }
        break;
    case WM_PH_SHOW_DIALOG:
        {
            for (ULONG i = 0; i < context->NumberOfNodes; i++)
            {
                if (context->GraphState)
                {
                    context->GraphState[i].Valid = FALSE;
                    context->GraphState[i].TooltipIndex = ULONG_MAX;
                }

                if (context->GraphHandle && context->GraphHandle[i])
                {
                    Graph_Draw(context->GraphHandle[i]);
                }
            }

            if (IsMinimized(WindowHandle))
                ShowWindow(WindowHandle, SW_RESTORE);
            else
                ShowWindow(WindowHandle, SW_SHOW);
            PhUpdateWindow(WindowHandle);

            SetForegroundWindow(WindowHandle);
        }
        break;
    case WM_PH_UPDATE_DIALOG:
        {
            ULONG nodeCount;

            PhAcquireQueuedLockShared(&context->DeviceEntry->GpuNodesHistoryLock);
            nodeCount = context->DeviceEntry->NumberOfNodes;
            PhReleaseQueuedLockShared(&context->DeviceEntry->GpuNodesHistoryLock);

            // Rebuild outside the history lock. Child creation can request graph data synchronously.
            if (nodeCount != context->NumberOfNodes)
            {
                GraphicsDeleteNodeGraphs(context);
                GraphicsCreateNodeGraphs(context, nodeCount);
            }

            for (ULONG i = 0; i < context->NumberOfNodes; i++)
            {
                if (context->GraphState)
                {
                    context->GraphState[i].Valid = FALSE;
                    context->GraphState[i].TooltipIndex = ULONG_MAX;
                }

                if (context->GraphHandle && context->GraphHandle[i])
                {
                    Graph_MoveGrid(context->GraphHandle[i], 1);
                    Graph_Draw(context->GraphHandle[i]);
                    Graph_UpdateTooltip(context->GraphHandle[i]);
                    PhInvalidateRect(context->GraphHandle[i], NULL, FALSE);
                }
            }
        }
        break;
    case WM_CTLCOLORBTN:
        return HANDLE_WM_CTLCOLORBTN(WindowHandle, wParam, lParam, PhWindowThemeControlColor);
    case WM_CTLCOLORDLG:
        return HANDLE_WM_CTLCOLORDLG(WindowHandle, wParam, lParam, PhWindowThemeControlColor);
    case WM_CTLCOLORSTATIC:
        return HANDLE_WM_CTLCOLORSTATIC(WindowHandle, wParam, lParam, PhWindowThemeControlColor);
    }

    return FALSE;
}

_Function_class_(PH_GRAPH_MESSAGE_CALLBACK)
BOOLEAN GraphicsDeviceNodesMessageCallback(
    _In_ HWND WindowHandle,
    _In_ ULONG Message,
    _In_ PVOID Parameter1,
    _In_ PVOID Parameter2,
    _In_ PVOID Context
    )
{
    PDV_GPU_NODES_WINDOW_CONTEXT context = (PDV_GPU_NODES_WINDOW_CONTEXT)Context;

    switch (Message)
    {
    case GCN_GETDRAWINFO:
        {
            PPH_GRAPH_GETDRAWINFO getDrawInfo = (PPH_GRAPH_GETDRAWINFO)Parameter1;
            PPH_GRAPH_DRAW_INFO drawInfo = getDrawInfo->DrawInfo;
            PDV_GPU_ENTRY entry = context->DeviceEntry;
            ULONG index = GetDlgCtrlID(WindowHandle);
            PPH_GRAPH_STATE graphState;
            FLOAT gpu = 0;
            LONG dpiValue;

            if (!context->GraphState || !context->GraphHandle || index >= context->NumberOfNodes)
                break;

            graphState = &context->GraphState[index];
            dpiValue = PhGetWindowDpi(context->WindowHandle);
            drawInfo->Flags = PH_GRAPH_USE_GRID_X | PH_GRAPH_USE_GRID_Y | (GraphicsEnableScaleText ? PH_GRAPH_LABEL_MAX_Y : 0);
            PhSiSetColorsGraphDrawInfo(drawInfo, PhGetIntegerSetting(SETTING_COLOR_CPU_KERNEL), 0, dpiValue);

            PhAcquireQueuedLockShared(&entry->GpuNodesHistoryLock);
            if (context->NumberOfNodes != entry->NumberOfNodes || !entry->GpuNodesHistory)
            {
                PhReleaseQueuedLockShared(&entry->GpuNodesHistoryLock);
                drawInfo->LineDataCount = 0;
                drawInfo->LineData1 = NULL;
                drawInfo->Text.Buffer = NULL;
                drawInfo->Text.Length = 0;
                graphState->Valid = FALSE;
                break;
            }

            PhGraphStateGetDrawInfo(graphState, getDrawInfo, entry->GpuNodesHistory[index].Count);

            if (!graphState->Valid && drawInfo->LineDataCount)
                PhCopyCircularBuffer_FLOAT(&entry->GpuNodesHistory[index], graphState->Data1, drawInfo->LineDataCount);

            if (GraphicsGraphShowText && entry->GpuNodesHistory[index].Count)
                gpu = PhGetItemCircularBuffer_FLOAT(&entry->GpuNodesHistory[index], 0);

            PhReleaseQueuedLockShared(&entry->GpuNodesHistoryLock);

            if (!graphState->Valid)
            {
                {
                    FLOAT max = 0;

                    for (ULONG ii = 0; ii < drawInfo->LineDataCount; ii++)
                    {
                        FLOAT data = graphState->Data1[ii]; // HACK

                        if (max < data)
                            max = data;
                    }

                    if (GraphicsEnableScaleGraph)
                    {
                        if (max != 0)
                        {
                            PhDivideSinglesBySingle(graphState->Data1, max, drawInfo->LineDataCount);
                        }
                    }

                    if (GraphicsEnableScaleText)
                    {
                        drawInfo->LabelYFunction = PhSiDoubleLabelYFunction;
                        drawInfo->LabelYFunctionParameter = max;
                    }
                }

                graphState->Valid = TRUE;
            }

            if (GraphicsGraphShowText)
            {
                HDC hdc;
                PPH_STRING engineName = NULL;

                if (context->NodeNameList)
                {
                    engineName = context->NodeNameList->Items[index];
                }

                if (!PhIsNullOrEmptyString(engineName))
                {
                    PH_FORMAT format[4];

                    // %.2f%% (%s)
                    PhInitFormatF(&format[0], gpu * 100, 2);
                    PhInitFormatS(&format[1], L"% (");
                    PhInitFormatSR(&format[2], engineName->sr);
                    PhInitFormatC(&format[3], L')');

                    PhMoveReference(&graphState->Text, PhFormat(format, RTL_NUMBER_OF(format), 0));
                }
                else
                {
                    PH_FORMAT format[4];

                    // %.2f%% (Node %lu)
                    PhInitFormatF(&format[0], gpu * 100, 2);
                    PhInitFormatS(&format[1], PhLocalizeString(L"% (Node "));
                    PhInitFormatU(&format[2], index);
                    PhInitFormatC(&format[3], L')');

                    PhMoveReference(&graphState->Text, PhFormat(format, RTL_NUMBER_OF(format), 0));
                }

                hdc = Graph_GetBufferedContext(WindowHandle);
                PhSetGraphText(
                    hdc,
                    drawInfo,
                    &graphState->Text->sr,
                    &NormalGraphTextMargin,
                    &NormalGraphTextPadding,
                    PH_ALIGN_TOP | PH_ALIGN_LEFT
                    );
            }
            else
            {
                drawInfo->Text.Buffer = NULL;
            }
        }
        break;
    case GCN_GETTOOLTIPTEXT:
        {
            PPH_GRAPH_GETTOOLTIPTEXT getTooltipText = (PPH_GRAPH_GETTOOLTIPTEXT)Parameter1;

            if (getTooltipText->Index < getTooltipText->TotalCount)
            {
                ULONG index = GetDlgCtrlID(WindowHandle);
                PPH_GRAPH_STATE graphState;

                if (!context->GraphState || index >= context->NumberOfNodes)
                    break;

                graphState = &context->GraphState[index];

                if (graphState->TooltipIndex != getTooltipText->Index)
                {
                    PDV_GPU_ENTRY entry = context->DeviceEntry;
                    FLOAT gpu;
                    PPH_STRING engineName = NULL;

                    PhAcquireQueuedLockShared(&entry->GpuNodesHistoryLock);
                    if (context->NumberOfNodes != entry->NumberOfNodes || !entry->GpuNodesHistory ||
                        getTooltipText->Index >= entry->GpuNodesHistory[index].Count)
                    {
                        PhReleaseQueuedLockShared(&entry->GpuNodesHistoryLock);
                        break;
                    }

                    gpu = PhGetItemCircularBuffer_FLOAT(&entry->GpuNodesHistory[index], getTooltipText->Index);
                    PhReleaseQueuedLockShared(&entry->GpuNodesHistoryLock);

                    if (context->NodeNameList)
                    {
                        engineName = context->NodeNameList->Items[index];
                    }

                    if (PhIsNullOrEmptyString(context->Description))
                    {
                        // Prefer the adapter name, fall back to the "GPU N" section text
                        // rather than showing a placeholder. (dmex)
                        PhMoveReference(&context->Description, GraphicsDeviceGetName(context->DeviceEntry));

                        if (PhIsNullOrEmptyString(context->Description))
                        {
                            PhMoveReference(&context->Description, GraphicsDeviceGetAdapterDescription(
                                context->DeviceEntry->Id.DevicePath
                                ));
                        }
                    }

                    graphState->TooltipIndex = getTooltipText->Index;

                    if (!PhIsNullOrEmptyString(engineName) && !PhIsNullOrEmptyString(context->Description))
                    {
                        PH_FORMAT format[9];

                        // %.2f%%\nNode %lu (%s) on %s\n%s
                        PhInitFormatF(&format[0], gpu * 100, 2);
                        PhInitFormatS(&format[1], PhLocalizeString(L"%\nNode "));
                        PhInitFormatU(&format[2], index);
                        PhInitFormatS(&format[3], L" (");
                        PhInitFormatSR(&format[4], engineName->sr);
                        PhInitFormatS(&format[5], PhLocalizeStringContext(L"device-node", L") on "));
                        PhInitFormatSR(&format[6], context->Description->sr);
                        PhInitFormatC(&format[7], L'\n');
                        PhInitFormatSR(&format[8], PH_AUTO_T(PH_STRING, PhGetStatisticsTimeString(NULL, getTooltipText->Index))->sr);

                        PhMoveReference(&graphState->TooltipText, PhFormat(format, RTL_NUMBER_OF(format), 0));
                    }
                    else if (!PhIsNullOrEmptyString(context->Description))
                    {
                        PH_FORMAT format[7];

                        // %.2f%%\nNode %lu on %s\n%s
                        PhInitFormatF(&format[0], gpu * 100, 2);
                        PhInitFormatS(&format[1], PhLocalizeString(L"%\nNode "));
                        PhInitFormatU(&format[2], index);
                        PhInitFormatS(&format[3], PhLocalizeStringContext(L"device-node", L" on "));
                        PhInitFormatSR(&format[4], context->Description->sr);
                        PhInitFormatC(&format[5], L'\n');
                        PhInitFormatSR(&format[6], PH_AUTO_T(PH_STRING, PhGetStatisticsTimeString(NULL, getTooltipText->Index))->sr);

                        PhMoveReference(&graphState->TooltipText, PhFormat(format, RTL_NUMBER_OF(format), 0));
                    }
                    else
                    {
                        PH_FORMAT format[5];

                        // %.2f%%\nNode %lu\n%s
                        PhInitFormatF(&format[0], gpu * 100, 2);
                        PhInitFormatS(&format[1], PhLocalizeString(L"%\nNode "));
                        PhInitFormatU(&format[2], index);
                        PhInitFormatC(&format[3], L'\n');
                        PhInitFormatSR(&format[4], PH_AUTO_T(PH_STRING, PhGetStatisticsTimeString(NULL, getTooltipText->Index))->sr);

                        PhMoveReference(&graphState->TooltipText, PhFormat(format, RTL_NUMBER_OF(format), 0));
                    }
                }

                getTooltipText->Text = PhGetStringRef(graphState->TooltipText);
            }
        }
        break;
    case GCN_MOUSEEVENT:
        {
            PPH_GRAPH_MOUSEEVENT mouseEvent = (PPH_GRAPH_MOUSEEVENT)Parameter1;
            PPH_PROCESS_RECORD record = NULL;

            if (mouseEvent->Message == WM_LBUTTONDBLCLK)
            {
                //if (PhGetIntegerSetting(SETTING_NAME_SHOWSYSINFOGRAPH))
                //{
                //    PhShowSystemInformationDialog(L"CPU");
                //}
                //else
                //{
                //    if (mouseEvent->Index < mouseEvent->TotalCount)
                //    {
                //        record = PhSipReferenceMaxCpuRecord(mouseEvent->Index);
                //    }
                //
                //    if (record)
                //    {
                //        PhShowProcessRecordDialog(MainWindowHandle, record);
                //        PhDereferenceProcessRecord(record);
                //    }
                //}
            }
            else if (mouseEvent->Message == WM_RBUTTONUP)
            {
                //ShowCustomizeMenu(WindowHandle);
            }
        }
        break;
    }

    return TRUE;
}
