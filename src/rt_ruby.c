/* Alumine Ruby runtime wrapper - embeds the REAL mruby 3.3 VM (libmruby.a). */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include "mruby.h"
#include "mruby/compile.h"
#include "mruby/string.h"
#define API

/* mingw win32-thread toolchains lack clock_gettime; provide it for mruby-time */
#ifndef CLOCK_REALTIME
#define CLOCK_REALTIME 0
#endif
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 1
#endif
int clock_gettime(int clk_id, struct timespec *ts){
    if(clk_id==CLOCK_MONOTONIC){
        LARGE_INTEGER f,c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c);
        ts->tv_sec=(time_t)(c.QuadPart/f.QuadPart);
        ts->tv_nsec=(long)((c.QuadPart%f.QuadPart)*1000000000LL/f.QuadPart);
        return 0;
    }
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    unsigned long long t=((unsigned long long)ft.dwHighDateTime<<32)|ft.dwLowDateTime;
    t-=116444736000000000ULL;              /* 1601 -> 1970 */
    ts->tv_sec=(time_t)(t/10000000ULL);
    ts->tv_nsec=(long)((t%10000000ULL)*100);
    return 0;
}

API const char *lang_ruby(void){ return "Ruby"; }

API int run_ruby(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","alr",0,path);
    freopen(path,"w",stdout);
    int ok=0;
    mrb_state *mrb=mrb_open();
    if(mrb && mrb->exc==NULL){
        mrb_load_string(mrb,code);
        ok = (mrb->exc==NULL);
        if(!ok){
            /* print the exception message to stderr */
            mrb_print_error(mrb);
        }
    }
    if(mrb)mrb_close(mrb);
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return ok?0:-1;
}
