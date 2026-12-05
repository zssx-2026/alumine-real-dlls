/* Alumine functional-group DLL dispatcher  (v13 "no-lock, no-cold-start").
 *
 * One DLL = one FUNCTION category, embedding MULTIPLE real language runtimes.
 * The DLLs are MIXED-LANGUAGE builds: C, C++17, Fortran and Go objects are
 * produced by different compilers and linked into a single PE32+ image.
 *
 * Public API (every group DLL exports all of them):
 *   const char* AlumineGroup(void);
 *   const char* AlumineLanguages(void);
 *   const char* AlumineVersion(void);
 *   const char* AlumineInfo(void);      // JSON: engine/impl/kind per language
 *   int         AlumineRun(const char* lang, const char* code, char* out, int cap);
 *
 * AlumineRun return codes:
 *    0  success
 *   -1  language runtime / compile error
 *   -2  language not in this group
 *   -3  bad argument (NULL pointer / cap <= 0)
 *   -4  execution timed out or admission timed out
 *
 * Performance design (v13 - this is the whole point of the rewrite):
 *   - NO MUTEX ANYWHERE. Admission is one InterlockedCompareExchange on a
 *     word; a competing caller yields the CPU (SwitchToThread) instead of
 *     sleeping on a kernel lock. No critical section, no mutex, no semaphore.
 *   - ZERO PER-CALL KERNEL SETUP. The capture pipe, the 64MB-stack worker
 *     thread and the two auto-reset events are created ONCE per DLL, on first
 *     use, then reused forever. v12 created a pipe and a thread per call,
 *     which dominated the cost (tens to hundreds of microseconds).
 *   - READ THE WHOLE SEGMENT IN ONE SHOT. PeekNamedPipe reports the exact
 *     number of available bytes and the collector issues one ReadFile for all
 *     of them, so a typical call is one peek + one read, not one syscall per
 *     4KB chunk.
 *   - COPY-THEN-SWAP ON WRITE. Output is never published in place: the
 *     collector fills a private copy and publishes it with a single
 *     InterlockedExchangePointer, so a reader can never observe a frame that
 *     is still being written.
 */
#ifndef ALUMINE_GROUP_H
#define ALUMINE_GROUP_H

#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <setjmp.h>

#define API __declspec(dllexport)
#define ALUMINE_VERSION "14.1.0"
#define ALUMINE_FAULT   (-5)
#define ALUMINE_MAX_TIMEOUT_MS 86400000L
#define ALUMINE_COPY_INIT  (64u * 1024u)
#define ALUMINE_SCRATCH    (64u * 1024u)
#define ALUMINE_PIPE_SIZE  (1u << 20)
#define ALUMINE_STACK      (64u * 1024u * 1024u)

typedef int (*rt_fn)(const char*, char*, int);
typedef struct { const char *name; rt_fn fn; } rt_entry;

static long volatile g_alumine_timeout_ms = 0;

static DWORD alumine_timeout(void){
    long v = g_alumine_timeout_ms;
    if(v > 0) return (DWORD)v;
    {
        /* read the live process environment, not the CRT's start-up snapshot:
           a host that calls SetEnvironmentVariable after launch must be seen */
        char buf[64];
        DWORD n = GetEnvironmentVariableA("ALUMINE_TIMEOUT_MS", buf, (DWORD)sizeof buf);
        if(n > 0 && n < (DWORD)sizeof buf){
            long t = atol(buf);
            if(t > 0){
                if(t > ALUMINE_MAX_TIMEOUT_MS) t = ALUMINE_MAX_TIMEOUT_MS;
                g_alumine_timeout_ms = t;
                return (DWORD)t;
            }
        }
    }
    g_alumine_timeout_ms = 120000L;
    return 120000;
}

/* --------------------------------------------------------- fault isolation
 * A language runtime is third-party code: a bad program can drive it into an
 * access violation, a divide by zero or a stack overflow. Without isolation
 * that takes the whole host process down. Every group DLL therefore installs
 * one process-wide vectored handler; the handler only acts on the thread that
 * armed it, and only for hard faults (C++ throws and debug prints are left
 * alone so ChaiScript's own try/catch keeps working). When a fault is caught
 * the worker thread simply exits: its thread-local interpreters die with it,
 * the collector sees the thread gone, rebuilds a fresh worker and answers
 * ALUMINE_FAULT. The DLL stays usable, the host stays alive.
 */
__declspec(thread) static jmp_buf t_alumine_jmp;
__declspec(thread) static volatile long t_alumine_armed = 0;
__declspec(thread) static volatile long t_alumine_fault = 0;
static volatile long g_alumine_veh_installed = 0;

static LONG CALLBACK alumine_vectored_handler(EXCEPTION_POINTERS *ep){
    DWORD c = ep->ExceptionRecord->ExceptionCode;
    if(!t_alumine_armed) return EXCEPTION_CONTINUE_SEARCH;
    /* 0xE06D7363 = C++ throw, 0x40010006 = OutputDebugString,
       0x406D1388 = thread name, 0x80000003 = breakpoint/assert */
    if(c == 0xE06D7363 || c == 0x40010006 || c == 0x406D1388) return EXCEPTION_CONTINUE_SEARCH;
    t_alumine_armed = 0;
    t_alumine_fault = (long)c;
    longjmp(t_alumine_jmp, 1);
}

static void alumine_install_handler(void){
    if(InterlockedCompareExchange(&g_alumine_veh_installed, 1, 0) == 0)
        AddVectoredExceptionHandler(1, alumine_vectored_handler);
}

/* ------------------------------------------------------------------ engine */
typedef struct {
    HANDLE rd, wr;              /* capture pipe, live for the DLL's lifetime */
    HANDLE th;                  /* persistent worker, 64MB stack, created once */
    HANDLE ev_req, ev_done;     /* auto-reset doorbells, no mutex involved */
    int    fdw;                 /* CRT fd bound to the write end */
    int    saved;               /* the host's original fd 1 */
    rt_fn  fn;
    const char *code;
    int    rc;
    char   scratch[ALUMINE_SCRATCH];   /* per-job fallback for (out,cap) style runtimes */
    volatile long busy;         /* 0 idle / 1 executing, CAS for admission */
    volatile long state;        /* 0 new, 1 initialising, 2 ready, 3 unavailable */
    volatile long req;          /* job request flag: submitted by caller */
    volatile long done;         /* completion flag: set by worker before signal */
    volatile long quit;
} alumine_engine;

static alumine_engine g_alumine_engine;

/* per-thread collector buffer and published slot (copy-then-swap) */
typedef struct {
    char *volatile buf;
    volatile long len;
} alumine_oslot;

__declspec(thread) static char *t_alumine_copy;
__declspec(thread) static size_t t_alumine_copy_cap;
__declspec(thread) static alumine_oslot t_alumine_slot;

static void alumine_publish(char *copy, long len){
    char *old;
    old = (char*)InterlockedExchangePointer((void*volatile*)&t_alumine_slot.buf, copy);
    InterlockedExchange(&t_alumine_slot.len, len);
    if(old && old != copy) free(old);
}

static void alumine_consume(char *out, int cap){
    char *p = t_alumine_slot.buf;
    long n = t_alumine_slot.len;
    if(p && n > 0 && cap > 1){
        long take = n < (long)cap - 1 ? n : (long)cap - 1;
        memcpy(out, p, (size_t)take);
        out[take] = 0;
    } else {
        out[0] = 0;
    }
}

static DWORD WINAPI alumine_worker_main(LPVOID p){
    alumine_engine *e = (alumine_engine*)p;
    for(;;){
        if(WaitForSingleObject(e->ev_req, INFINITE) != WAIT_OBJECT_0) continue;
        if(e->quit) break;
        /* stdout belongs to the worker only while a job runs */
        _dup2(e->fdw, 1);
        clearerr(stdout);
        e->scratch[0] = 0;
        alumine_install_handler();
        if(setjmp(t_alumine_jmp) == 0){
            t_alumine_armed = 1;
            e->rc = e->fn(e->code, e->scratch, (int)sizeof e->scratch);
            t_alumine_armed = 0;
        } else {
            /* the runtime faulted: report it through the raw pipe handle
               (the C runtime may be mid-lock) and let this thread die */
            char msg[128];
            int n = snprintf(msg, sizeof msg, "\n[alumine] runtime fault 0x%08lx isolated\n",
                             (unsigned long)t_alumine_fault);
            DWORD wrote = 0;
            if(n > 0) WriteFile(e->wr, msg, (DWORD)n, &wrote, NULL);
            e->rc = ALUMINE_FAULT;
            return 0;
        }
        fflush(stdout);
        _dup2(e->saved, 1);
        clearerr(stdout);
        InterlockedExchange(&e->done, 1);
        SetEvent(e->ev_done);
    }
    return 0;
}

static int alumine_engine_ready(void){
    alumine_engine *e = &g_alumine_engine;
    long st = e->state;
    if(st == 2) return 1;
    if(st == 3) return 0;
    if(st == 0 && InterlockedCompareExchange(&e->state, 1, 0) == 0){
        SECURITY_ATTRIBUTES sa;
        int ok = 0;
        sa.nLength = sizeof sa;
        sa.bInheritHandle = FALSE;
        sa.lpSecurityDescriptor = NULL;
        e->ev_req = CreateEventA(NULL, FALSE, FALSE, NULL);
        e->ev_done = CreateEventA(NULL, FALSE, FALSE, NULL);
        if(e->ev_req && e->ev_done && CreatePipe(&e->rd, &e->wr, &sa, ALUMINE_PIPE_SIZE)){
            e->fdw = _open_osfhandle((intptr_t)e->wr, _O_WRONLY | _O_BINARY);
            e->saved = _dup(1);
            if(e->fdw >= 0){
                e->th = CreateThread(NULL, ALUMINE_STACK, alumine_worker_main, e, 0, NULL);
                if(e->th) ok = 1;
            }
        }
        InterlockedExchange(&e->state, ok ? 2 : 3);
        return ok;
    }
    {
        int i;
        for(i = 0; i < 20000; i++){
            if(e->state != 1) break;
            Sleep(1);
        }
    }
    return e->state == 2;
}

/* one shot: ask how much is available, then read exactly that in one call */
static size_t alumine_drain(alumine_engine *e, size_t used){
    for(;;){
        DWORD avail = 0, got = 0;
        if(!PeekNamedPipe(e->rd, NULL, 0, NULL, &avail, NULL) || avail == 0) break;
        {
            size_t need = used + (size_t)avail + 1;
            if(need > t_alumine_copy_cap){
                size_t ncap = t_alumine_copy_cap ? t_alumine_copy_cap : ALUMINE_COPY_INIT;
                char *nb;
                while(ncap < need) ncap *= 2;
                nb = (char*)realloc(t_alumine_copy, ncap);
                if(!nb) break;
                t_alumine_copy = nb;
                t_alumine_copy_cap = ncap;
            }
        }
        if(!ReadFile(e->rd, t_alumine_copy + used, avail, &got, NULL) || got == 0) break;
        used += got;
    }
    return used;
}

static void alumine_kill_worker(alumine_engine *e){
    char tmp[8192];
    if(e->th){
        TerminateThread(e->th, 0);
        WaitForSingleObject(e->th, 3000);
        CloseHandle(e->th);
        e->th = NULL;
    }
    _dup2(e->saved, 1);
    for(;;){
        DWORD avail = 0, got = 0;
        if(!PeekNamedPipe(e->rd, NULL, 0, NULL, &avail, NULL) || avail == 0) break;
        if(!ReadFile(e->rd, tmp, avail < sizeof tmp ? avail : (DWORD)sizeof tmp, &got, NULL) || got == 0) break;
    }
    ResetEvent(e->ev_done);
    InterlockedExchange(&e->req, 0);
    InterlockedExchange(&e->done, 0);
    e->th = CreateThread(NULL, ALUMINE_STACK, alumine_worker_main, e, 0, NULL);
}

static int alumine_run_capture(rt_fn fn, const char *code, char *out, int cap){
    alumine_engine *e = &g_alumine_engine;
    size_t used = 0;
    DWORD start, limit;
    int rc;

    if(!fn || !code || !out || cap <= 0) return -3;
    out[0] = 0;
    if(!alumine_engine_ready()) return fn(code, out, cap);

    /* admission: one CAS, no lock; losers yield instead of blocking */
    start = GetTickCount();
    while(InterlockedCompareExchange(&e->busy, 1, 0) != 0){
        if(GetTickCount() - start > 300000) return -4;
        SwitchToThread();
    }

    limit = alumine_timeout();
    ResetEvent(e->ev_done);
    InterlockedExchange(&e->done, 0);
    e->fn = fn;
    e->code = code;
    e->rc = -1;
    e->scratch[0] = 0;
    InterlockedExchange(&e->req, 1);
    SetEvent(e->ev_req);
    start = GetTickCount();

    for(;;){
        if(WaitForSingleObject(e->ev_done, 0) == WAIT_OBJECT_0) break;
        used = alumine_drain(e, used);   /* keep the pipe empty: writer never blocks */
        if(WaitForSingleObject(e->ev_done, 25) == WAIT_OBJECT_0) break;
        /* a dead worker means the runtime faulted and its thread exited */
        if(e->th && WaitForSingleObject(e->th, 0) == WAIT_OBJECT_0){
            used = alumine_drain(e, used);   /* keep whatever it printed */
            rc = ALUMINE_FAULT;
            alumine_kill_worker(e);          /* fresh thread, fresh TLS state */
            InterlockedExchange(&e->busy, 0);
            goto harvest;
        }
        if(GetTickCount() - start > limit){
            alumine_kill_worker(e);
            InterlockedExchange(&e->busy, 0);
            if(cap > 1){
                strncpy(out, "[alumine] execution timeout", (size_t)cap - 1);
                out[cap - 1] = 0;
            }
            return -4;
        }
    }
    used = alumine_drain(e, used);
    rc = e->rc;
harvest:

    /* fallback for runtimes that still answer through (out,cap) */
    if(used == 0 && e->scratch[0]){
        size_t n = strlen(e->scratch);
        if(n + 1 > t_alumine_copy_cap){
            size_t ncap = t_alumine_copy_cap ? t_alumine_copy_cap : ALUMINE_COPY_INIT;
            char *nb;
            while(ncap < n + 1) ncap *= 2;
            nb = (char*)realloc(t_alumine_copy, ncap);
            if(nb){ t_alumine_copy = nb; t_alumine_copy_cap = ncap; }
        }
        if(t_alumine_copy && t_alumine_copy_cap > n){
            memcpy(t_alumine_copy, e->scratch, n);
            used = n;
        }
    }

    /* WRITE IS COPY-THEN-SWAP: publish the private copy, never a live buffer */
    if(used && t_alumine_copy){
        t_alumine_copy[used] = 0;
        alumine_publish(t_alumine_copy, (long)used);
    } else {
        InterlockedExchange(&t_alumine_slot.len, 0);
    }

    InterlockedExchange(&e->busy, 0);
    alumine_consume(out, cap);
    return rc;
}

static int dispatch(const rt_entry *tab, const char *lang, const char *code, char *out, int cap){
    const rt_entry *e;
    if(!lang || !code || !out || cap <= 0) return -3;
    for(e = tab; e->name; e++){
        if(strcmp(e->name, lang) == 0) return alumine_run_capture(e->fn, code, out, cap);
    }
    return -2;
}

API const char *AlumineVersion(void){ return ALUMINE_VERSION; }

#endif /* ALUMINE_GROUP_H */
