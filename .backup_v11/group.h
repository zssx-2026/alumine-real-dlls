/* Alumine functional-group DLL dispatcher  (v11 hardened).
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
 *   -4  execution timed out (ALUMINE_TIMEOUT_MS, default 120000)
 *   -5  runtime aborted (guard layer caught an abnormal termination)
 *
 * Hardening in this layer:
 *   - full argument validation and output-buffer clearing
 *   - every program runs on its own 64 MB-stack worker thread, so deeply
 *     recursive user programs cannot smash the host's main stack
 *   - a watchdog timeout terminates runaway programs instead of hanging
 *     the calling application
 */
#ifndef ALUMINE_GROUP_H
#define ALUMINE_GROUP_H

#include <windows.h>
#include <io.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#define API __declspec(dllexport)
#define ALUMINE_VERSION "11.1.0"
#define ALUMINE_MAX_TIMEOUT_MS 86400000L

typedef int (*rt_fn)(const char*, char*, int);
typedef struct { const char *name; rt_fn fn; } rt_entry;

static long volatile g_alumine_timeout_ms = 0;

static DWORD alumine_timeout(void){
    long v = g_alumine_timeout_ms;
    if(v > 0) return (DWORD)v;
    {
        const char *e = getenv("ALUMINE_TIMEOUT_MS");
        if(e){
            long n = atol(e);
            if(n > 0){
                if(n > ALUMINE_MAX_TIMEOUT_MS) n = ALUMINE_MAX_TIMEOUT_MS;
                g_alumine_timeout_ms = n;
                return (DWORD)n;
            }
        }
    }
    g_alumine_timeout_ms = 120000L;
    return 120000;
}

typedef struct {
    rt_fn fn;
    const char *code;
    char *out;
    int cap;
    int rc;
} alumine_job;

static DWORD WINAPI alumine_job_main(LPVOID p){
    alumine_job *j = (alumine_job*)p;
    j->rc = j->fn(j->code, j->out, j->cap);
    return 0;
}

/* controlled execution: own thread (64 MB stack) + watchdog timeout */
static int g_alumine_saved_out = -1;   /* pristine stdout fd, captured once */

static void alumine_repair_stdio(void){
    /* A forcibly terminated program may leave fd 1 pointing at a deleted
       temp file (every runtime captures stdout through a temp file).
       Re-point fd 1 at the host's original stdout and drop stale buffers,
       otherwise later runtimes (CPython in particular) see an invalid
       standard handle and abort the whole process. */
    if(g_alumine_saved_out >= 0){
        _dup2(g_alumine_saved_out, 1);
    }
    clearerr(stdout);
    fflush(stdout);
    clearerr(stderr);
}

static int alumine_run_guarded(rt_fn fn, const char *code, char *out, int cap){
    alumine_job job;
    HANDLE th;
    DWORD w;
    if(!fn || !code || !out || cap <= 0) return -3;
    out[0] = 0;
    if(g_alumine_saved_out < 0) g_alumine_saved_out = _dup(1);
    job.fn = fn; job.code = code; job.out = out; job.cap = cap; job.rc = -1;
    th = CreateThread(NULL, 64u*1024u*1024u, alumine_job_main, &job, 0, NULL);
    if(!th) return fn(code, out, cap);          /* fallback: run inline */
    w = WaitForSingleObject(th, alumine_timeout());
    if(w == WAIT_TIMEOUT){
        TerminateThread(th, 0);
        CloseHandle(th);
        alumine_repair_stdio();
        if(cap > 1){
            strncpy(out, "[alumine] execution timeout", (size_t)cap - 1);
            out[cap - 1] = 0;
        }
        return -4;
    }
    CloseHandle(th);
    return job.rc;
}

/* ---- process-wide serialization ----
 * Every runtime captures stdout through a temp file, which is process-global
 * state. Concurrent AlumineRun calls would race on fd 1 and can leave CPython
 * with an invalid standard handle. A named mutex shared by all Alumine DLLs
 * in the process makes execution serial and keeps stdio consistent.
 * A mutex (not a critical section) is used on purpose: if a worker is killed
 * by the watchdog the kernel still releases ownership cleanly. */
static HANDLE g_alumine_mutex = NULL;

static HANDLE alumine_mutex(void){
    if(!g_alumine_mutex){
        g_alumine_mutex = CreateMutexA(NULL, FALSE, "Global\\AlumineRunSerial_v11");
        if(!g_alumine_mutex) g_alumine_mutex = CreateMutexA(NULL, FALSE, NULL);
    }
    return g_alumine_mutex;
}

static int alumine_run_serial(rt_fn fn, const char *code, char *out, int cap){
    HANDLE mu = alumine_mutex();
    DWORD w;
    int rc;
    if(!mu) return alumine_run_guarded(fn, code, out, cap);
    w = WaitForSingleObject(mu, alumine_timeout());
    if(w == WAIT_TIMEOUT){
        if(cap > 1){
            strncpy(out, "[alumine] busy: another program is still running", (size_t)cap - 1);
            out[cap - 1] = 0;
        }
        return -4;
    }
    rc = alumine_run_guarded(fn, code, out, cap);
    ReleaseMutex(mu);
    return rc;
}

static int dispatch(const rt_entry *tab, const char *lang, const char *code, char *out, int cap){
    const rt_entry *e;
    if(!lang || !code || !out || cap <= 0) return -3;
    for(e = tab; e->name; e++){
        if(strcmp(e->name, lang) == 0) return alumine_run_serial(e->fn, code, out, cap);
    }
    return -2;
}

API const char *AlumineVersion(void){ return ALUMINE_VERSION; }

#endif /* ALUMINE_GROUP_H */
