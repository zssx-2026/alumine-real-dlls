/* Alumine micro-benchmark: per-call latency of every embedded language.
 * Measures wall-clock microseconds per AlumineRun call (min / avg / p99),
 * which is the number that matters for "压榨性能" work: it exposes the
 * fixed guard-layer cost (thread + temp file + lock) separately from each
 * runtime's own start-up cost. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef int (*FN_RUN)(const char*, const char*, char*, int);
typedef const char* (*FN_STR)(void);

static double now_us(void){
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1e6 / (double)f.QuadPart;
}

static int cmp_double(const void *a, const void *b){
    double x = *(const double*)a, y = *(const double*)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

typedef struct { const char *file; FN_STR langs; FN_RUN run; } Mod;

static int has_lang(const char *csv, const char *name){
    const char *p = csv;
    size_t n = strlen(name);
    while(*p){
        const char *q = strchr(p, ',');
        size_t len = q ? (size_t)(q - p) : strlen(p);
        if(len == n && !strncmp(p, name, n)) return 1;
        if(!q) break;
        p = q + 1;
    }
    return 0;
}

int main(int argc, char **argv){
    const char *dir = argc > 1 ? argv[1] : ".";
    Mod mods[5];
    const char *files[5] = {"alumine-scripting.dll","alumine-classic.dll","alumine-esoteric.dll","alumine-textproc.dll","alumine-compiled.dll"};
    const char *names[] = {"lua","javascript","scheme","python","wren","squirrel","tcl","ruby","lox","chaiscript","janet","c","smalltalk","basic","forth","fortran","prolog","logo","apl","whitespace","brainfuck","befunge","ook","awk","go"};
    const char *progs[] = {"print(1)","print(1)","(display 1)","print(1)","System.print(1)","print(1);","puts 1","puts 1","print 1;","print(1);","(print 1)","int main(){return 0;}","Transcript show: 1 printString","10 PRINT 1","1 .","sum 1","write(1)","print 1","1","   \t\n","+.",  "1.@","Ook. Ook! Ook! Ook? ","BEGIN{print 1}","1"};
    int iters[25];
    int i, k, nm = 5, nl = 25;
    char path[1024];

    for(i = 0; i < nm; i++){
        snprintf(path, sizeof path, "%s\\%s", dir, files[i]);
        mods[i].file = files[i];
        mods[i].langs = NULL; mods[i].run = NULL;
        {
            HMODULE h = LoadLibraryA(path);
            if(h){
                mods[i].langs = (FN_STR)GetProcAddress(h, "AlumineLanguages");
                mods[i].run = (FN_RUN)GetProcAddress(h, "AlumineRun");
            } else printf("!! cannot load %s\n", files[i]);
        }
    }
    for(i = 0; i < nl; i++)
        iters[i] = (!strcmp(names[i],"python") || !strcmp(names[i],"go") || !strcmp(names[i],"fortran")) ? 20 : 120;

    printf("%-12s %10s %10s %10s %8s\n", "language", "min us", "avg us", "p99 us", "n");
    printf("------------------------------------------------------------\n");
    for(i = 0; i < nl; i++){
        Mod *m = NULL;
        double *t;
        int n = iters[i], j, okrun = 1;
        for(k = 0; k < nm; k++){
            if(mods[k].langs && has_lang(mods[k].langs(), names[i])){ m = &mods[k]; break; }
        }
        if(!m || !m->run){ printf("%-12s %10s\n", names[i], "MISSING"); continue; }
        {
            char warm[8192];
            m->run(names[i], progs[i], warm, (int)sizeof warm);
        }
        t = (double*)malloc(sizeof(double) * (size_t)n);
        for(j = 0; j < n; j++){
            char out[8192];
            double a, b;
            int rc;
            a = now_us();
            rc = m->run(names[i], progs[i], out, (int)sizeof out);
            b = now_us();
            if(rc != 0){ okrun = 0; }
            t[j] = b - a;
        }
        qsort(t, (size_t)n, sizeof(double), cmp_double);
        {
            double sum = 0;
            for(j = 0; j < n; j++) sum += t[j];
            printf("%-12s %10.1f %10.1f %10.1f %8d%s\n", names[i], t[0], sum / n, t[(int)(n * 0.99) < n ? (int)(n * 0.99) : n - 1], n, okrun ? "" : "  (rc!=0)");
        }
        free(t);
    }
    return 0;
}
