/* Alumine C interpreter wrapper - embeds the REAL PicoC interpreter:
 * a genuine C lexer, recursive-descent C parser, type system, expression
 * evaluator and runtime with pointers, structs, arrays and a C stdlib.
 * This runs real C source code, it does not shell out to a compiler. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <string.h>
#include "picoc.h"
#include "interpreter.h"
#define API

API const char *lang_c(void){ return "C"; }

API int run_c(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;

    static Picoc pc;
    int ok=1;
    if(PicocPlatformSetExitPoint(&pc)){
        /* a ProgramFail longjmp landed here */
        ok=0;
        PicocCleanup(&pc);
    } else {
        PicocInitialize(&pc, 262144);
        PicocParse(&pc,"alumine.c",code,(int)strlen(code),TRUE,TRUE,FALSE,FALSE);
        if(VariableDefined(&pc, TableStrRegister(&pc,"main")))
            PicocCallMain(&pc,0,NULL);
        PicocCleanup(&pc);
    }
    return ok?0:-1;
}
