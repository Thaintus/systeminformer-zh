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

#ifndef TESTS_H
#define TESTS_H

// The test suite uses assert for both checks and calls under test, including in Release.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <ph.h>

VOID Test_plugin_error(VOID);

VOID Test_localization(
    VOID
    );

VOID Test_basesup(
    VOID
    );

VOID Test_avltree(
    VOID
    );

VOID Test_format(
    VOID
    );

VOID Test_util(
    VOID
    );

#endif
