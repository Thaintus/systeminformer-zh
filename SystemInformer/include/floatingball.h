/*
 * This file is part of System Informer.
 */

#ifndef PH_FLOATINGBALL_H
#define PH_FLOATINGBALL_H

// Diameter in logical pixels at 96 DPI; rendering applies the monitor scale.
#define PH_FLOATING_BALL_MIN_SIZE 56
#define PH_FLOATING_BALL_MAX_SIZE 84
#define PH_FLOATING_BALL_DEFAULT_SIZE 84

typedef enum _PH_FLOATINGBALL_METRIC
{
    PhFloatingBallMetricCpu,
    PhFloatingBallMetricMemory,
    PhFloatingBallMetricIoRead,
    PhFloatingBallMetricIoWrite,
    PhFloatingBallMetricProcesses,
    PhFloatingBallMetricNone,
    PhFloatingBallMetricMax
} PH_FLOATINGBALL_METRIC;

VOID PhInitializeFloatingBall(VOID);
VOID PhUninitializeFloatingBall(VOID);
BOOLEAN PhIsFloatingBallEnabled(VOID);
VOID PhSetFloatingBallEnabled(_In_ BOOLEAN Enabled);
VOID PhSaveFloatingBallSettings(VOID);
VOID PhApplyFloatingBallSettings(VOID);
// Main UI thread only; resize an existing ball without committing settings.
VOID PhPreviewFloatingBallSize(_In_ ULONG Size);

#endif
