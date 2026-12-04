/* Alumine Tcl runtime wrapper - embeds the real JimTcl interpreter.
 * The interpreter is built once per worker thread and then reused: creating
 * it, registering the core commands and loading the static extensions costs
 * milliseconds, which used to dominate the per-call time completely. */
#include "jim.h"
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <string.h>
#define API
extern int Jim_InitStaticExtensions(Jim_Interp *interp);

API const char *lang_tcl(void){ return "Tcl"; }

__declspec(thread) static Jim_Interp *t_alumine_jim;

/* JimTcl's built-in "puts" goes through its aio channel, and that channel
 * caches the OS handle of fd 1 when the interpreter is created. Since the
 * capture pipe is swapped per call, a cached interpreter would keep writing
 * into the very first pipe. This replacement writes straight through the C
 * runtime, which always follows the current fd 1. */
static int alumine_tcl_puts(Jim_Interp *interp, int argc, Jim_Obj *const *argv){
    int i = 1, nonewline = 0;
    if(i < argc && !strcmp(Jim_String(argv[i]), "-nonewline")){ nonewline = 1; i++; }
    for(; i < argc; i++){
        fputs(Jim_String(argv[i]), stdout);
        if(i + 1 < argc) fputc(' ', stdout);
    }
    if(!nonewline) fputc('\n', stdout);
    fflush(stdout);
    return JIM_OK;
}

static Jim_Interp *alumine_jim(void){
    if(!t_alumine_jim){
        Jim_Interp *i = Jim_CreateInterp();
        if(i){
            Jim_RegisterCoreCommands(i);
            Jim_InitStaticExtensions(i);
            Jim_SetVariableStrWithStr(i, "argv0", "alumine");
            Jim_SetVariableStrWithStr(i, "tcl_interactive", "0");
            Jim_CreateCommand(i, "puts", alumine_tcl_puts, NULL, NULL);
        }
        t_alumine_jim = i;
    }
    return t_alumine_jim;
}

API int run_tcl(const char *code, char *out, int outcap){
    Jim_Interp *interp;
    int ok;
    if(!code || !out || outcap <= 0) return -3;
    out[0] = 0;
    interp = alumine_jim();
    if(!interp) return -1;
    ok = (Jim_Eval(interp, code) == JIM_OK);
    fflush(stdout);
    return ok ? 0 : -1;
}
