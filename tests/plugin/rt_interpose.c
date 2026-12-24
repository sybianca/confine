// SPDX-License-Identifier: AGPL-3.0-only
// dyld interposing: every image that calls one of these functions gets ours instead, except this
// library, whose own calls still reach the system. No thread-local storage here: reaching it for the
// first time allocates, inside the function that counts allocations.
#include "rt_interpose.h"

#include <os/lock.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>

static atomic_int armed;
static pthread_t armedThread;
static atomic_int heapCalls;
static atomic_int lockCalls;

static void count (atomic_int* counter)
{
    if (atomic_load (&armed) && pthread_equal (pthread_self(), armedThread))
        atomic_fetch_add (counter, 1);
}

void confineRtArm (void)
{
    armedThread = pthread_self();
    atomic_store (&heapCalls, 0);
    atomic_store (&lockCalls, 0);
    atomic_store (&armed, 1);
}

void confineRtDisarm (void) { atomic_store (&armed, 0); }
int confineRtHeapCalls (void) { return atomic_load (&heapCalls); }
int confineRtLockCalls (void) { return atomic_load (&lockCalls); }

static void* countedMalloc (size_t size)
{
    count (&heapCalls);
    return malloc (size);
}

static void* countedCalloc (size_t n, size_t size)
{
    count (&heapCalls);
    return calloc (n, size);
}

static void* countedRealloc (void* p, size_t size)
{
    count (&heapCalls);
    return realloc (p, size);
}

static void countedFree (void* p)
{
    if (p != NULL)
        count (&heapCalls);
    free (p);
}

static int countedPosixMemalign (void** p, size_t alignment, size_t size)
{
    count (&heapCalls);
    return posix_memalign (p, alignment, size);
}

static void* countedAlignedAlloc (size_t alignment, size_t size)
{
    count (&heapCalls);
    return aligned_alloc (alignment, size);
}

static int countedMutexLock (pthread_mutex_t* m)
{
    count (&lockCalls);
    return pthread_mutex_lock (m);
}

static int countedMutexTryLock (pthread_mutex_t* m)
{
    count (&lockCalls);
    return pthread_mutex_trylock (m);
}

static int countedReadLock (pthread_rwlock_t* l)
{
    count (&lockCalls);
    return pthread_rwlock_rdlock (l);
}

static int countedWriteLock (pthread_rwlock_t* l)
{
    count (&lockCalls);
    return pthread_rwlock_wrlock (l);
}

static void countedUnfairLock (os_unfair_lock_t l)
{
    count (&lockCalls);
    os_unfair_lock_lock (l);
}

static bool countedUnfairTryLock (os_unfair_lock_t l)
{
    count (&lockCalls);
    return os_unfair_lock_trylock (l);
}

#define INTERPOSE(replacement, original)                                                   \
    __attribute__ ((used)) static struct                                                   \
    {                                                                                      \
        const void* with;                                                                  \
        const void* replaced;                                                              \
    } interpose_##original __attribute__ ((section ("__DATA,__interpose"))) = { (const void*) &replacement, \
                                                                                (const void*) &original };

INTERPOSE (countedMalloc, malloc)
INTERPOSE (countedCalloc, calloc)
INTERPOSE (countedRealloc, realloc)
INTERPOSE (countedFree, free)
INTERPOSE (countedPosixMemalign, posix_memalign)
INTERPOSE (countedAlignedAlloc, aligned_alloc)
INTERPOSE (countedMutexLock, pthread_mutex_lock)
INTERPOSE (countedMutexTryLock, pthread_mutex_trylock)
INTERPOSE (countedReadLock, pthread_rwlock_rdlock)
INTERPOSE (countedWriteLock, pthread_rwlock_wrlock)
INTERPOSE (countedUnfairLock, os_unfair_lock_lock)
INTERPOSE (countedUnfairTryLock, os_unfair_lock_trylock)
