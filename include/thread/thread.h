/*
 * thread.h - Cross-platform thread and synchronization primitives for the C Libraries Framework
 *
 * Features:
 *   - Thread creation, joining, detaching, and identification
 *   - Mutex for mutual exclusion
 *   - Condition variables for thread coordination
 *   - Read-write locks for reader-writer synchronization
 *   - Barriers for thread synchronization
 *   - Cross-platform compatibility (Windows and POSIX)
 *
 * Usage Examples:
 *   @code
 *   Thread t = DEFAULT_INITIALIZATION;
 *   thread_create_1(&t, my_function, data);
 *   thread_join_1(&t);
 *
 *   ThreadMutex m = DEFAULT_INITIALIZATION;
 *   thread_mutex_init(&m);
 *   thread_mutex_lock(&m);
 *   // critical section
 *   thread_mutex_unlock(&m);
 *   thread_mutex_uninit(&m);
 *   @endcode
 *
 * Error Handling:
 *   - Every function validates its non-nullable pointer arguments first and
 *     returns a Result by value; OS failures are mapped through result_from_os.
 *
 * Thread Safety:
 *   - Reentrant. Functions operate on caller-owned primitives; the caller is
 *     responsible for the lifetime of each object passed in.
 *
 * Memory Management:
 *   - Primitives are caller-allocated (stack or embedded). thread_create_2
 *     allocates a small per-thread argument record internally and frees it
 *     inside the started thread; callers never see that allocation.
 *
 * Performance Characteristics:
 *   - Thin wrappers over the native primitives; O(1) plus the underlying
 *     OS call cost.
 *
 * Dependencies:
 *   - <stdlib.h>, <error/error.h>, <result.h>; Windows: <process.h>;
 *     POSIX: <pthread.h>, <sched.h>, <sys/time.h>, <time.h>, <unistd.h>
 *
 * See thread.c for implementation details.
 */

#ifndef THREAD_H
#define THREAD_H

#include <stdlib.h>

#include <error/error.h>
#include <result.h>

#ifdef OS_WINDOWS
    #include <process.h>
#else
    #include <pthread.h>
    #include <sched.h>
    #include <sys/time.h>
    #include <time.h>
    #include <unistd.h>
#endif

/*==============================================================================
 * MARK: - Type Definitions
 *============================================================================*/

typedef struct {
#ifdef OS_WINDOWS
    HANDLE native_handle;
#else
    pthread_t native_handle;
#endif
} Thread;

typedef struct {
#ifdef OS_WINDOWS
    CRITICAL_SECTION native_handle;
#else
    pthread_mutex_t native_handle;
#endif
} ThreadMutex;

typedef struct {
#ifdef OS_WINDOWS
    CONDITION_VARIABLE native_handle;
#else
    pthread_cond_t native_handle;
#endif
} ThreadCond;

typedef struct {
#ifdef OS_WINDOWS
    SRWLOCK native_handle;
#else
    pthread_rwlock_t native_handle;
#endif
} ThreadRWLock;

typedef struct {
#if defined(OS_WINDOWS) || !defined(PTHREAD_BARRIER_SERIAL_THREAD)
    // Barrier implementation for Windows
    struct {
        ThreadMutex mutex;
        ThreadCond  cond;
        USize       size;
        USize       capacity;
        USize       generation;
    } native_handle;
#else
    pthread_barrier_t native_handle;
#endif
} ThreadBarrier;

#ifdef OS_WINDOWS
typedef DWORD ThreadId;
#else
typedef pthread_t ThreadId;
#endif

#define RESULT_THREAD_BARRIER_SERIAL_CODE result_make(RESULT_CATEGORY_IO, 0, RESULT_FLAG_TRANSIENT)

/**
 * @brief Thread callback function type
 * @param data User-provided data passed to the thread function
 * @return Exit code, surfaced by thread_join_2 (matches thread_exit's value)
 */
typedef void* (*FpThreadCallback)(void *const data);

/**
 * @brief Thread attributes structure
 */
typedef struct {
#ifdef OS_WINDOWS
    struct {
        ISize   stack_size;
        bool    detach;
    } native_handle;
#else
    pthread_attr_t native_handle;
#endif
} ThreadAttr;

/*==============================================================================
 * MARK: - Barrier Operations
 *============================================================================*/

/**
 * @brief Initialize a thread barrier
 * @param self Pointer to barrier to initialize
 * @param count Number of threads to wait for
 * @return Result indicating success or error
 */
Result thread_barrier_init(ThreadBarrier *const self, USize const count);

/**
 * @brief Wait at a thread barrier
 * @param self Pointer to barrier to wait at
 * @return Result indicating success or error
 */
Result thread_barrier_wait(ThreadBarrier *const self);

/**
 * @brief Destroy a thread barrier
 * @param self Pointer to barrier to destroy
 * @return Result indicating success or error
 */
Result thread_barrier_uninit(ThreadBarrier *const self);

/*==============================================================================
 * MARK: - Condition Variable Operations
 *============================================================================*/

/**
 * @brief Initialize a condition variable
 * @param self Pointer to condition variable to initialize
 * @return Result indicating success or error
 */
Result thread_cond_init(ThreadCond *const self);

/**
 * @brief Wait on a condition variable
 * @param self Pointer to condition variable
 * @param mutex Pointer to associated mutex (must be locked)
 * @return Result indicating success or error
 */
Result thread_cond_mutex_wait(ThreadCond *const self, ThreadMutex *const mutex);
Result thread_cond_rwlock_wait(ThreadCond *const self, ThreadRWLock *const rwlock);

/**
 * @brief Wait on a condition variable with timeout
 * @param self Pointer to condition variable
 * @param mutex Pointer to associated mutex (must be locked)
 * @param ms Timeout in milliseconds
 * @return Result indicating success or error
 */
Result thread_cond_mutex_timedwait(ThreadCond *const self, ThreadMutex *const mutex, ISize const ms);
Result thread_cond_rwlock_timedwait(ThreadCond *const self, ThreadRWLock *const rwlock, ISize const ms);

/**
 * @brief Signal a condition variable (wake one waiter)
 * @param self Pointer to condition variable
 * @return Result indicating success or error
 */
Result thread_cond_wake(ThreadCond *const self);

/**
 * @brief Broadcast a condition variable (wake all waiters)
 * @param self Pointer to condition variable
 * @return Result indicating success or error
 */
Result thread_cond_wake_all(ThreadCond *const self);

/**
 * @brief Destroy a condition variable
 * @param self Pointer to condition variable to destroy
 * @return Result indicating success or error
 */
Result thread_cond_uninit(ThreadCond *const self);

/*==============================================================================
 * MARK: - Mutex Operations
 *============================================================================*/

/**
 * @brief Initialize a mutex
 * @param self Pointer to mutex to initialize
 * @return Result indicating success or error
 */
Result thread_mutex_init(ThreadMutex *const self);

/**
 * @brief Lock a mutex (blocking)
 * @param self Pointer to mutex to lock
 * @return Result indicating success or error
 */
Result thread_mutex_lock(ThreadMutex *const self);

/**
 * @brief Try to lock a mutex (non-blocking)
 * @param self Pointer to mutex to try-lock
 * @return Result indicating success or error
 */
Result thread_mutex_lock_try(ThreadMutex *const self);

/**
 * @brief Unlock a mutex
 * @param self Pointer to mutex to unlock
 * @return Result indicating success or error
 */
Result thread_mutex_unlock(ThreadMutex *const self);

/**
 * @brief Destroy a mutex
 * @param self Pointer to mutex to destroy
 * @return Result indicating success or error
 */
Result thread_mutex_uninit(ThreadMutex *const self);

/*==============================================================================
 * MARK: - Read-Write Lock Operations
 *============================================================================*/

/**
 * @brief Initialize a read-write lock
 * @param self Pointer to read-write lock to initialize
 * @return Result indicating success or error
 */
Result thread_rwlock_init(ThreadRWLock *const self);

/**
 * @brief Acquire read lock
 * @param self Pointer to read-write lock
 * @return Result indicating success or error
 */
Result thread_rwlock_read_lock(ThreadRWLock *const self);

/**
 * @brief Try to acquire read lock (non-blocking)
 * @param self Pointer to read-write lock
 * @return Result indicating success or error
 */
Result thread_rwlock_read_lock_try(ThreadRWLock *const self);

/**
 * @brief Acquire write lock
 * @param self Pointer to read-write lock
 * @return Result indicating success or error
 */
Result thread_rwlock_write_lock(ThreadRWLock *const self);

/**
 * @brief Try to acquire write lock (non-blocking)
 * @param self Pointer to read-write lock
 * @return Result indicating success or error
 */
Result thread_rwlock_write_lock_try(ThreadRWLock *const self);

/**
 * @brief Unlock a read-write lock
 * @param self Pointer to read-write lock
 * @return Result indicating success or error
 */
Result thread_rwlock_read_unlock(ThreadRWLock *const self);
Result thread_rwlock_write_unlock(ThreadRWLock *const self);

/**
 * @brief Destroy a read-write lock
 * @param self Pointer to read-write lock to destroy
 * @return Result indicating success or error
 */
Result thread_rwlock_uninit(ThreadRWLock *const self);

/*==============================================================================
 * MARK: - Thread Management
 *============================================================================*/

/**
 * @brief Initialize thread attributes
 * @param self Thread attributes structure to initialize
 * @return Result indicating success or error
 */
Result thread_attr_init_1(ThreadAttr *const self);
Result thread_attr_init_2(ThreadAttr *const self, ISize const stack_size);
Result thread_attr_init_3(ThreadAttr *const self, bool const detach);
Result thread_attr_init_4(ThreadAttr *const self, bool const detach, ISize const stack_size);

/**
 * @brief Set thread stack size
 * @param self Thread attributes structure
 * @param stack_size Stack size in bytes
 * @return Result indicating success or error
 */
Result thread_attr_set_stacksize(ThreadAttr *const self, ISize const stack_size);

/**
 * @brief Set thread detach state
 * @param self Thread attributes structure
 * @param detach True for detached thread, false for joinable
 * @return Result indicating success or error
 */
Result thread_attr_set_detach(ThreadAttr *const self, bool const detach);

/**
 * @brief Destroy thread attributes
 * @param self Thread attributes structure to destroy
 * @return Result indicating success or error
 */
Result thread_attr_uninit(ThreadAttr *const self);

/**
 * @brief Create a new thread
 * @param self Pointer to thread handle to initialize
 * @param cb Function to execute in the new thread
 * @param data Data to pass to the thread function
 * @return Result indicating success or error
 */
Result thread_create_1(Thread *const self, FpThreadCallback const cb, void *const data);

/**
 * @brief Create a new thread
 * @param self Pointer to thread handle to initialize
 * @param attr Thread attributes (can be NULL for defaults)
 * @param cb Function to execute in the new thread
 * @param data Data to pass to the thread function
 * @return Result indicating success or error
 */
Result thread_create_2(Thread *const self, ThreadAttr const *const attr, FpThreadCallback const cb, void *const data);

/**
 * @brief Wait for a thread to finish
 * @param self Thread to join
 * @param code Pointer to store thread result (can be NULL)
 * @return Result indicating success or error
 * @note On Windows the Thread is consumed once joined (its handle is closed);
 *       joining or detaching it again returns a STATE error.
 */
Result thread_join_1(Thread *const self);
Result thread_join_2(Thread *const self, I32 *const code);

/**
 * @brief Detach a thread (run independently)
 * @param self Thread to detach
 * @return Result indicating success or error
 * @note On Windows the Thread is consumed once detached; joining or detaching
 *       it again returns a STATE error.
 */
Result thread_detach(Thread *const self);

/**
 * @brief Get current thread ID
 * @return ThreadId of current thread
 */
ThreadId thread_get_id_1(void);
ThreadId thread_get_id_2(Thread const *const self);

/**
 * @brief Compare two threads for equality
 * @param self First thread
 * @param source Second thread
 * @return true if threads are equal, false otherwise
 */
bool thread_equal(Thread const *const self, Thread const *const source);

/**
 * @brief Yield the current thread to scheduler
 * @return true if the CPU was yielded to another thread; false if no other
 *         thread was ready to run (this is not an error)
 */
bool thread_yield(void);

/**
 * @brief Exit the current thread
 * @param result Thread exit value
 */
void thread_exit(I32 const result);

/**
 * @brief Sleep for specified milliseconds
 * @param ms Time to sleep in milliseconds (clamped to ~49 days on Windows)
 */
void thread_sleep(USize const ms);

#endif // THREAD_H
// @audited cfw style=ffe8b2cbe836 memsec=c460cc6846f5 design=c460cc6846f5