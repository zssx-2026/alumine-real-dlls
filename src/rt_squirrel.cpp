/* internal Squirrel runtime wrapper (real Squirrel VM, C++) */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <stdarg.h>
#include <string.h>
#include "squirrel.h"
#include "sqstdmath.h"
#include "sqstdstring.h"
#define API
static void sq_print(HSQUIRRELVM v, const SQChar *s, ...){
    va_list ap; va_start(ap,s); vfprintf(stdout,s,ap); va_end(ap);
}
static void sq_err(HSQUIRRELVM v, const SQChar *s, ...){
    va_list ap; va_start(ap,s); vfprintf(stderr,s,ap); va_end(ap);
}
extern "C" const char *lang_squirrel(void){ return "Squirrel"; }
extern "C" int run_squirrel(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    HSQUIRRELVM v=sq_open(1024);
    int ok=0;
    if(v){
        sq_setprintfunc(v,sq_print,sq_err);
        sq_pushroottable(v);
        sqstd_register_mathlib(v);
        sqstd_register_stringlib(v);
        sq_pop(v,1);
        if(SQ_SUCCEEDED(sq_compilebuffer(v,code,(SQInteger)strlen(code),"main",SQTrue))){
            sq_pushroottable(v);
            ok = SQ_SUCCEEDED(sq_call(v,1,SQFalse,SQTrue));
            sq_pop(v,1);
        }
        sq_close(v);
    }
    return ok?0:-1;
}
