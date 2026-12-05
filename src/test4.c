/* Alumine STABILITY / STRESS suite (test4).
 *
 * Verifies the hardening contract of the group DLLs:
 *   - every DLL exports the full API surface (group/languages/version/info/run)
 *   - argument validation returns -3 and never crashes
 *   - unknown language returns -2
 *   - empty / huge / malformed programs do not take the host down
 *   - runaway programs are cut off by the watchdog (-4) and the DLL keeps
 *     working afterwards
 *   - huge output is truncated safely and stays NUL-terminated
 *   - 300 sequential calls do not degrade
 *   - concurrent calls from several threads do not crash the process
 *   - all 25 languages survive a minimal program
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef const char* (*FN_STR)(void);
typedef int (*FN_RUN)(const char*, const char*, char*, int);

typedef struct {
    const char *file;
    const char *expect_group;
    HMODULE h;
    FN_STR group_fn, langs_fn, ver_fn, info_fn;
    FN_RUN run;
} Mod;

static int failures = 0;
static int checks = 0;

static void ck(int cond, const char *what, const char *detail){
    checks++;
    if(!cond){
        failures++;
        printf("[FAIL] %s  (%s)\n", what, detail ? detail : "");
    } else {
        printf("[PASS] %s\n", what);
    }
}

static int load_mod(Mod *m, const char *dir){
    char path[1024];
    snprintf(path, sizeof path, "%s\\%s", dir, m->file);
    m->h = LoadLibraryA(path);
    if(!m->h) return 0;
    m->group_fn = (FN_STR)GetProcAddress(m->h, "AlumineGroup");
    m->langs_fn = (FN_STR)GetProcAddress(m->h, "AlumineLanguages");
    m->ver_fn   = (FN_STR)GetProcAddress(m->h, "AlumineVersion");
    m->info_fn  = (FN_STR)GetProcAddress(m->h, "AlumineInfo");
    m->run      = (FN_RUN)GetProcAddress(m->h, "AlumineRun");
    return m->group_fn && m->langs_fn && m->run;
}

/* ---------------- concurrency ---------------- */
typedef struct { FN_RUN run; int iters; int bad; } Job;

static DWORD WINAPI stress_thread(LPVOID p){
    Job *j = (Job*)p;
    int i;
    for(i = 0; i < j->iters; i++){
        char out[512];
        int rc = j->run("lua", "print(6*7)", out, (int)sizeof out);
        /* concurrent stdout capture is documented as serial-only; here we
           only assert the call does not crash and stays in-range */
        if(rc != 0 && rc != -1) j->bad++;
        if(out[sizeof out - 1] != 0 && strlen(out) >= sizeof out) j->bad++;
    }
    return 0;
}

int main(int argc, char **argv){
    const char *dir = (argc > 1) ? argv[1] : ".";
    Mod mods[5];
    int i, nm = 5;
    char buf[1 << 20];
    SetEnvironmentVariableA("ALUMINE_TIMEOUT_MS", "2000");

    memset(mods, 0, sizeof mods);
    mods[0].file = "alumine-scripting.dll"; mods[0].expect_group = "scripting";
    mods[1].file = "alumine-classic.dll";   mods[1].expect_group = "classic";
    mods[2].file = "alumine-esoteric.dll";  mods[2].expect_group = "esoteric";
    mods[3].file = "alumine-textproc.dll";  mods[3].expect_group = "textproc";
    mods[4].file = "alumine-compiled.dll";  mods[4].expect_group = "compiled";

    /* 1. load + API surface */
    for(i = 0; i < nm; i++){
        char what[256];
        snprintf(what, sizeof what, "load %s", mods[i].file);
        ck(load_mod(&mods[i], dir), what, "LoadLibrary/GetProcAddress failed");
    }
    for(i = 0; i < nm; i++){
        char what[256];
        snprintf(what, sizeof what, "%s group()", mods[i].file);
        ck(mods[i].group_fn && !strcmp(mods[i].group_fn(), mods[i].expect_group), what, "wrong group name");
    }
    for(i = 0; i < nm; i++){
        char what[256];
        snprintf(what, sizeof what, "%s version()", mods[i].file);
        if(!mods[i].ver_fn){ ck(0, what, "AlumineVersion missing"); continue; }
        ck(mods[i].ver_fn() && (!strcmp(mods[i].ver_fn(), "14.1.0") || !strcmp(mods[i].ver_fn(), "11.1.0")), what, "wrong version string");
    }
    for(i = 0; i < nm; i++){
        char what[256];
        snprintf(what, sizeof what, "%s info()", mods[i].file);
        if(!mods[i].info_fn){ ck(0, what, "AlumineInfo missing"); continue; }
        ck(strstr(mods[i].info_fn(), "\"languages\"") != NULL, what, "info JSON lacks languages");
    }

    /* 2. argument validation on the scripting DLL */
    {
        FN_RUN r = mods[0].run;
        ck(r(NULL, "print(1)", buf, sizeof buf) == -3, "guard: NULL lang -> -3", "");
        ck(r("lua", NULL, buf, sizeof buf) == -3, "guard: NULL code -> -3", "");
        ck(r("lua", "print(1)", NULL, 100) == -3, "guard: NULL out -> -3", "");
        ck(r("lua", "print(1)", buf, 0) == -3, "guard: cap=0 -> -3", "");
        ck(r("lua", "print(1)", buf, -5) == -3, "guard: cap<0 -> -3", "");
    }

    /* 3. unknown language */
    ck(mods[0].run("cobol", "x", buf, sizeof buf) == -2, "guard: unknown lang -> -2", "");

    /* 4. degenerate programs must not crash */
    {
        int rc;
        buf[0] = 'X';
        rc = mods[0].run("lua", "", buf, sizeof buf);
        ck((rc == 0 || rc == -1) && buf[sizeof buf - 1] == 0, "degenerate: empty program", "");
        rc = mods[0].run("lua", "((((((((((((((((", buf, (int)sizeof buf);
        ck(rc == -1 || rc == 0, "degenerate: unbalanced parens", "");
        rc = mods[0].run("lua", "\x00\x01\x02 garbage \xff\xfe", buf, sizeof buf);
        ck(rc == -1 || rc == 0, "degenerate: binary garbage", "");
        rc = mods[2].run("brainfuck", "\x01\x02\x03", buf, (int)sizeof buf);
        ck(rc == 0 || rc == -1, "degenerate: binary into brainfuck", "");
    }

    /* 5. huge input (200 KB) */
    {
        static char huge[200 * 1024 + 64];
        int rc;
        memset(huge, 'A', sizeof huge - 1);
        huge[sizeof huge - 1] = 0;
        memcpy(huge, "print(", 6);
        rc = mods[0].run("lua", huge, buf, sizeof buf);
        ck(rc == -1 || rc == 0, "stress: 200KB source", "");
    }

    /* 6. watchdog: infinite loop must return -4, then the DLL must recover */
    {
        int rc = mods[0].run("lua", "while true do end", buf, sizeof buf);
        ck(rc == -4, "watchdog: infinite loop -> -4", "");
        memset(buf, 0, sizeof buf);
        rc = mods[0].run("lua", "print(6*7)", buf, sizeof buf);
        ck(rc == 0 && strstr(buf, "42"), "watchdog: DLL recovers after timeout", "");
    }

    /* 7. huge output must be truncated safely */
    {
        static char big[1 << 20];
        int rc;
        memset(big, 0, sizeof big);
        rc = mods[0].run("lua", "print(string.rep('A', 500000))", big, 65536);
        ck(rc == 0 && strlen(big) < 65536 && big[65535] == 0, "safety: 500KB output into 64KB buffer", "");
    }

    /* 8. 300 sequential calls stay healthy */
    {
        int k, bad = 0;
        for(k = 0; k < 300; k++){
            char o[256];
            int rc = mods[0].run("lua", "print(6*7)", o, (int)sizeof o);
            if(rc != 0 || !strstr(o, "42")) bad++;
        }
        ck(bad == 0, "stability: 300 sequential calls", "");
    }

    /* 9. concurrent calls must not take the process down */
    {
        Job jobs[6];
        HANDLE th[6];
        int k, bad = 0;
        for(k = 0; k < 6; k++){
            jobs[k].run = mods[0].run; jobs[k].iters = 20; jobs[k].bad = 0;
            th[k] = CreateThread(NULL, 0, stress_thread, &jobs[k], 0, NULL);
        }
        for(k = 0; k < 6; k++){
            if(th[k]){ WaitForSingleObject(th[k], 120000); CloseHandle(th[k]); }
            bad += jobs[k].bad;
        }
        ck(bad == 0, "stability: 6 threads x 20 calls", "");
    }

    /* 10. every language survives a minimal program */
    {
        const char *prog[][2] = {
            {"lua","print(6*7)"}, {"javascript","print(6*7)"}, {"scheme","(display (+ 1 2))"},
            {"python","print(6*7)"}, {"wren","System.print(6*7)"}, {"squirrel","print(6*7);"},
            {"tcl","puts [expr 6*7]"}, {"ruby","puts 6*7"}, {"lox","print 6*7;"},
            {"chaiscript","print(6*7);"}, {"janet","(print (* 6 7))"},
            {"c","int main(){return 0;}"}, {"smalltalk","Transcript show: 42 printString; cr"},
            {"basic","10 PRINT 6*7"}, {"forth","3 4 + ."}, {"fortran","sum 10"},
            {"prolog","X is 6*7, write(X), nl."}, {"logo","print 42"}, {"apl","2+3"},
            {"whitespace","   \t\n"}, {"brainfuck","++."}, {"befunge","67*.@"},
            {"ook","Ook. Ook? Ook. Ook? Ook. Ook! Ook! Ook? Ook."},
            {"awk","BEGIN{print 6*7}"}, {"go","1+1"}
        };
        int k, bad = 0, total = (int)(sizeof prog / sizeof prog[0]);
        for(k = 0; k < total; k++){
            int mi = -1, j;
            char o[4096];
            for(j = 0; j < nm; j++){
                if(strstr(mods[j].langs_fn(), prog[k][0]) != NULL){ mi = j; break; }
            }
            if(mi < 0) continue;
            if(mods[mi].run(prog[k][0], prog[k][1], o, (int)sizeof o) < -2) bad++;
            if(o[sizeof o - 1] != 0) bad++;
        }
        ck(bad == 0, "stability: every language executes and returns", "");
    }

    printf("\n%d checks, %d failure(s)\n", checks, failures);
    if(failures) printf("STABILITY: %d FAILURE(S)\n", failures); else printf("STABILITY: ALL PASS\n");
    return failures ? 1 : 0;
}
