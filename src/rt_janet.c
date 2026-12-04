/* Alumine Janet runtime wrapper - embeds the REAL Janet 1.37 language:
 * real parser, real bytecode compiler, real VM with fibers, tables, structs,
 * PEG parsing and a full core library. The VM state and the core environment
 * are built once per worker thread; janet_init/coredump loading is the
 * expensive part and is what used to cost milliseconds per call. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include "janet.h"
#define API __declspec(dllexport)

API const char *lang_janet(void){ return "Janet"; }

__declspec(thread) static int t_alumine_janet_live;
__declspec(thread) static JanetTable *t_alumine_env;

API int run_janet(const char *code, char *out, int outcap){
    Janet result;
    int status, ok;
    if(!code || !out || outcap <= 0) return -3;
    out[0] = 0;
    if(!t_alumine_janet_live){
        janet_init();
        t_alumine_janet_live = 1;
    }
    if(!t_alumine_env){
        t_alumine_env = janet_core_env(NULL);
        if(!t_alumine_env) return -1;
    }
    status = janet_dostring(t_alumine_env, code, "alumine", &result);
    ok = (status == 0);
    if(!ok){
        const uint8_t *err = janet_formatc("%v", result);
        fputs((const char*)err, stdout);
    }
    fflush(stdout);
    return ok ? 0 : -1;
}
