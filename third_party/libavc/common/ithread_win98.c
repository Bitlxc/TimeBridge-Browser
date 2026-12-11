#include <windows.h>
#include "ih264_typedefs.h"
#include "ithread.h"

UWORD32 ithread_get_handle_size(void) { return sizeof(HANDLE); }
UWORD32 ithread_get_mutex_lock_size(void) { return sizeof(CRITICAL_SECTION); }
WORD32 ithread_get_mutex_struct_size(void) { return sizeof(CRITICAL_SECTION); }
UWORD32 ithread_get_sem_struct_size(void) { return sizeof(HANDLE); }
UWORD32 ithread_get_cond_size(void) { return sizeof(HANDLE); }
WORD32 ithread_get_cond_struct_size(void) { return sizeof(HANDLE); }

WORD32 ithread_create(void *handle, void *attribute, void *start, void *arg)
{
    HANDLE thread;
    (void)attribute;
    thread = CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)start, arg, 0, NULL);
    if (!thread) return -1;
    *(HANDLE *)handle = thread;
    return 0;
}

WORD32 ithread_join(void *handle, void **result)
{
    DWORD wait_result;
    (void)result;
    wait_result = WaitForSingleObject(*(HANDLE *)handle, INFINITE);
    CloseHandle(*(HANDLE *)handle);
    return wait_result == WAIT_OBJECT_0 ? 0 : -1;
}

WORD32 ithread_mutex_init(void *mutex)
{
    InitializeCriticalSection((CRITICAL_SECTION *)mutex);
    return 0;
}

WORD32 ithread_mutex_destroy(void *mutex)
{
    DeleteCriticalSection((CRITICAL_SECTION *)mutex);
    return 0;
}

WORD32 ithread_mutex_lock(void *mutex)
{
    EnterCriticalSection((CRITICAL_SECTION *)mutex);
    return 0;
}

WORD32 ithread_mutex_unlock(void *mutex)
{
    LeaveCriticalSection((CRITICAL_SECTION *)mutex);
    return 0;
}

void ithread_yield(void) { Sleep(0); }
void ithread_sleep(UWORD32 seconds) { Sleep(seconds * 1000u); }
void ithread_msleep(UWORD32 milliseconds) { Sleep(milliseconds); }
void ithread_usleep(UWORD32 microseconds) { Sleep((microseconds + 999u) / 1000u); }
void ithread_exit(void *result) { ExitThread((DWORD)(ULONG_PTR)result); }
void ithread_set_name(CHAR *name) { (void)name; }
WORD32 ithread_set_affinity(WORD32 core_id) { (void)core_id; return 0; }

WORD32 ithread_sem_init(void *sem, WORD32 process_shared, UWORD32 value)
{
    HANDLE h;
    (void)process_shared;
    h = CreateSemaphore(NULL, (LONG)value, 0x7fffffff, NULL);
    if (!h) return -1;
    *(HANDLE *)sem = h;
    return 0;
}

WORD32 ithread_sem_post(void *sem)
{
    return ReleaseSemaphore(*(HANDLE *)sem, 1, NULL) ? 0 : -1;
}

WORD32 ithread_sem_wait(void *sem)
{
    return WaitForSingleObject(*(HANDLE *)sem, INFINITE) == WAIT_OBJECT_0 ? 0 : -1;
}

WORD32 ithread_sem_destroy(void *sem)
{
    return CloseHandle(*(HANDLE *)sem) ? 0 : -1;
}

WORD32 ithread_cond_init(void *cond)
{
    HANDLE h = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (!h) return -1;
    *(HANDLE *)cond = h;
    return 0;
}

WORD32 ithread_cond_destroy(void *cond)
{
    return CloseHandle(*(HANDLE *)cond) ? 0 : -1;
}

WORD32 ithread_cond_wait(void *cond, void *mutex)
{
    (void)cond;
    (void)mutex;
    return -1;
}

WORD32 ithread_cond_signal(void *cond)
{
    return SetEvent(*(HANDLE *)cond) ? 0 : -1;
}

WORD32 ithread_cond_broadcast(void *cond)
{
    return SetEvent(*(HANDLE *)cond) ? 0 : -1;
}
