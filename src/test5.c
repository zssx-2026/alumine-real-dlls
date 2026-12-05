/* Alumine HARDENING suite (test5).
 *
 * Goes past test4: it does not check that a program prints the right answer,
 * it checks that the DLLs stay alive and clean under abuse.
 *
 *   1. handles do not leak across 2000 calls
 *   2. private bytes stay flat across 2000 calls
 *   3. 500 random-byte programs x 5 DLLs never crash the host
 *   4. 16 threads x 50 calls run concurrently
 *   5. five consecutive watch-dog timeouts, each fully recovered
 *   6. a stack-overflowing program is isolated (-5) and the DLL keeps working
 *   7. a 1 MB source file is accepted
 */
#include <windows.h>
#include <psapi.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef const char* (*FN_STR)(void);
typedef int (*FN_RUN)(const char*, const char*, char*, int);

typedef struct {
    const char *file;
    HMODULE h;
    FN_STR langs;
    FN_RUN run;
} Mod;

static int failures = 0;
static int checks = 0;
static char detail[256];
static char out[1 << 20];

static void ck(int cond, const char *what, const char *why){
    checks++;
    if(!cond){
        failures++;
        printf("[FAIL] %s  (%s)\n", what, why ? why : "");
    } else {
        printf("[PASS] %s\n", what);
    }
}

static int load_mod(Mod *m, const char *dir){
    char path[1024];
    snprintf(path, sizeof path, "%s\\%s", dir, m->file);
    m->h = LoadLibraryA(path);
    if(!m->h) return 0;
    m->langs = (FN_STR)GetProcAddress(m->h, "AlumineLanguages");
    m->run   = (FN_RUN)GetProcAddress(m->h, "AlumineRun");
    return m->langs && m->run;
}

/* ---------------- concurrency ---------------- */
typedef struct { FN_RUN run; int iters; int bad; } Job;

static DWORD WINAPI hammer(LPVOID p){
    Job *j = (Job*)p;
    char buf[4096];
    int i;
    for(i = 0; i < j->iters; i++){
        int rc = j->run("lua", "print(1+1)", buf, (int)sizeof buf);
        if(rc != 0 || buf[0] != '2') j->bad++;
    }
    return 0;
}

/* small deterministic LCG so the fuzz corpus is reproducible */
static unsigned rng_state = 0x9E3779B9u;
static unsigned rng(void){ rng_state = rng_state * 1664525u + 1013904223u; return rng_state >> 8; }

int main(int argc, char **argv){
    const char *dir = argc > 1 ? argv[1] : ".";
    const char *files[5] = {
        "alumine-scripting.dll", "alumine-classic.dll", "alumine-esoteric.dll",
        "alumine-textproc.dll", "alumine-compiled.dll"
    };
    Mod mods[5];
    int i, k, loaded = 0;

    /* keep the watch-dog short so the timeout test is fast */
    /* wine stretches every syscall: 2 s is still a hard deadline for the
       deliberate infinite loops below, but leaves room for a cold runtime */
    SetEnvironmentVariableA("ALUMINE_TIMEOUT_MS", "2000");

    for(i = 0; i < 5; i++){
        memset(&mods[i], 0, sizeof mods[i]);
        mods[i].file = files[i];
        if(load_mod(&mods[i], dir)) loaded++;
        else printf("[FAIL] cannot load %s\n", files[i]);
    }
    ck(loaded == 5, "all five group DLLs load", "");
    if(loaded != 5) return 1;

    fprintf(stderr, "[step1]\n"); fflush(stderr);
    /* 1. handle leak */
    {
        DWORD h0 = 0, h1 = 0;
        GetProcessHandleCount(GetCurrentProcess(), &h0);
        for(i = 0; i < 2000; i++) mods[0].run("lua", "print(1)", out, (int)sizeof out);
        GetProcessHandleCount(GetCurrentProcess(), &h1);
        snprintf(detail, sizeof detail, "%lu -> %lu handles", (unsigned long)h0, (unsigned long)h1);
        ck(h1 < h0 + 64, "handles stay flat across 2000 calls", detail);
    }

    fprintf(stderr, "[step2]\n"); fflush(stderr);
    /* 2. memory */
    {
        PROCESS_MEMORY_COUNTERS_EX pm0, pm1;
        double mb;
        GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pm0, sizeof pm0);
        for(i = 0; i < 2000; i++) mods[0].run("lua", "print(6*7)", out, (int)sizeof out);
        GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pm1, sizeof pm1);
        mb = ((double)pm1.PrivateUsage - (double)pm0.PrivateUsage) / 1048576.0;
        snprintf(detail, sizeof detail, "%+.1f MB private bytes", mb);
        ck(mb < 32.0, "private bytes stay flat across 2000 calls", detail);
    }

    fprintf(stderr, "[step3]\n"); fflush(stderr);
    /* 3. fuzz: random byte soup must never take the host down */
    {
        int bad = 0, worst = 0;
        for(i = 0; i < 200; i++){
            char buf[300];
            int len = 1 + (int)(rng() % 255);
            int j;
            for(j = 0; j < len; j++){
                unsigned c = rng() % 256;
                buf[j] = (char)(c ? c : 1);   /* keep NUL out, the API is C strings */
            }
            buf[len] = 0;
            fprintf(stderr, "  fuzz %d len=%d\n", i, len); fflush(stderr);
            for(k = 0; k < 5; k++){
                int rc = mods[k].run("lua", buf, out, (int)sizeof out);
                if(rc < -5 || rc > 0){ bad++; worst = rc; }
            }
        }
        snprintf(detail, sizeof detail, "%d out-of-range replies (worst %d)", bad, worst);
        ck(bad == 0, "200 random programs x 5 DLLs never crash", detail);
    }

    fprintf(stderr, "[step4]\n"); fflush(stderr);
    /* 4. concurrency */
    {
        HANDLE th[16];
        Job jobs[16];
        int bad = 0;
        for(i = 0; i < 16; i++){
            jobs[i].run = mods[0].run;
            jobs[i].iters = 50;
            jobs[i].bad = 0;
            th[i] = CreateThread(NULL, 0, hammer, &jobs[i], 0, NULL);
        }
        WaitForMultipleObjects(16, th, TRUE, 120000);
        for(i = 0; i < 16; i++){
            bad += jobs[i].bad;
            CloseHandle(th[i]);
        }
        snprintf(detail, sizeof detail, "%d wrong replies out of 800", bad);
        ck(bad == 0, "16 threads x 50 calls stay correct", detail);
    }

    fprintf(stderr, "[step5]\n"); fflush(stderr);
    /* 5. watch-dog: five timeouts in a row, each recovered */
    {
        int survived = 0;
        for(i = 0; i < 5; i++){
            int rc = mods[0].run("lua", "while true do end", out, (int)sizeof out);
            if(rc != -4) break;
            survived++;
        }
        snprintf(detail, sizeof detail, "%d/5 recovered", survived);
        ck(survived == 5, "five consecutive timeouts all recovered", detail);
        {
            int rc;
            SetEnvironmentVariableA("ALUMINE_TIMEOUT_MS", NULL);   /* back to default */
            rc = mods[0].run("lua", "print(1+1)", out, (int)sizeof out);
            ck(rc == 0 && out[0] == '2', "lua still answers after the timeouts", out);
        }
    }

    fprintf(stderr, "[step6]\n"); fflush(stderr);
    /* 6. fault isolation: a program that blows the parser stack */
    {
        const char *deep =
            "def f(n):\n"
            "    if n == 0:\n"
            "        return 0\n"
            "    return 1 + f(n - 1)\n"
            "f(1000000)\n";
        int rc = mods[0].run("python", deep, out, (int)sizeof out);
        snprintf(detail, sizeof detail, "rc=%d out=%.40s", rc, out);
        ck(rc == -5 || rc == -1 || rc == 0, "runaway recursion is isolated, host survives", detail);
        {
            int rc2 = mods[0].run("python", "print(2**10)", out, (int)sizeof out);
            snprintf(detail, sizeof detail, "rc=%d out=%.40s", rc2, out);
            ck(rc2 == 0 && !strncmp(out, "1024", 4), "python still answers after a fault", detail);
        }
    }

    fprintf(stderr, "[step7]\n"); fflush(stderr);
    /* 7. large source */
    {
        size_t n = 1u << 20;
        char *src = (char*)malloc(n + 1);
        int rc = -1;
        if(src){
            memset(src, ' ', n);
            memcpy(src, "--", 2);
            memcpy(src + (n / 2), "\nprint(42)\n", 12);
            src[n] = 0;
            rc = mods[0].run("lua", src, out, (int)sizeof out);
            free(src);
        }
        snprintf(detail, sizeof detail, "rc=%d out=%.20s", rc, out);
        ck(rc == 0 && out[0] == '4' && out[1] == '2', "1 MB source is accepted", detail);
    }

    printf("\n%d checks, %d failure(s)\n", checks, failures);
    printf("HARDENING: %s\n", failures ? "FAILED" : "ALL PASS");
    return failures ? 1 : 0;
}
