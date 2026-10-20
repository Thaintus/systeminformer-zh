/*
 * Copyright (c) 2022 Winsider Seminars & Solutions, Inc.  All rights reserved.
 *
 * This file is part of System Informer.
 *
 * Authors:
 *
 *     wj32    2010-2016
 *
 */

#include "tests.h"
#include <stdlib.h>

int __cdecl wmain(int argc, wchar_t *argv[])
{
    NTSTATUS status;

    // Keep unattended test failures in the captured log instead of a modal CRT
    // dialog; this changes only the test process's reporting behavior.
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);

    status = PhInitializePhLib(L"phlib-test");
    assert(NT_SUCCESS(status));

    Test_basesup();
    Test_avltree();
    Test_format();
    Test_util();
    Test_localization();
    puts("All phlib tests completed, including localization.");

    return 0;
}
