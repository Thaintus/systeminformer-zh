/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     jxy-s   2021
 *
 */

#pragma once

#ifndef PH_NOTIFTOAST_H
#define PH_NOTIFTOAST_H

EXTERN_C_START

VOID
NTAPI
PhUninitializeToastRuntime(VOID);

// Uses the shared toast pump. The callback receives at most one event.
// The caller owns Context if the request fails.
_Must_inspect_result_
HRESULT
NTAPI
PhShowToastStringRef(
    _In_ PPH_STRINGREF ApplicationId,
    _In_ PPH_STRINGREF ToastXml,
    _In_opt_ ULONG TimeoutMilliseconds,
    _In_opt_ PPH_TOAST_CALLBACK ToastCallback,
    _In_opt_ PVOID Context
    );

EXTERN_C_END

#endif
