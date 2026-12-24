// SPDX-License-Identifier: AGPL-3.0-only
// macOS only: counts what the armed thread asks of the C allocator and of the system locks, whichever
// library the call comes from (ADR 0014).
#pragma once

#ifdef __cplusplus
extern "C"
{
#endif

// Starts counting, from zero, for the calling thread.
void confineRtArm (void);
void confineRtDisarm (void);
// malloc, calloc, realloc, free and aligned allocations.
int confineRtHeapCalls (void);
// Mutexes, read-write locks and unfair locks, the try variants included.
int confineRtLockCalls (void);

#ifdef __cplusplus
}
#endif
