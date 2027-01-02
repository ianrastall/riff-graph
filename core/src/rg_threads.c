#include "rg_threads.h"

#define MOST 16

// The calling thread works too, so the job gets done even if no other thread can be started.
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <process.h>

typedef struct task { void (*work)(void *); void *job; } task;

static unsigned __stdcall run(void *p) {
    const task *t = p;
    t->work(t->job);
    return 0;
}

long rg_next(volatile long *counter) { return InterlockedIncrement(counter) - 1; }

void rg_in_parallel(void (*work)(void *), void *job, int threads) {
    task t = {work, job};
    HANDLE started[MOST];
    DWORD count = 0;
    while ((int)count < threads - 1 && count < MOST) {
        const uintptr_t h = _beginthreadex(NULL, 0, run, &t, 0, NULL);
        if (!h) break;
        started[count++] = (HANDLE)h;
    }
    work(job);
    for (DWORD i = 0; i < count; ++i) {
        WaitForSingleObject(started[i], INFINITE);
        CloseHandle(started[i]);
    }
}
#else
long rg_next(volatile long *counter) { return (*counter)++; } // one thread only, here

void rg_in_parallel(void (*work)(void *), void *job, int threads) {
    (void)threads;
    work(job);
}
#endif
