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
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","alpc",0,path);
    freopen(path,"w",stdout);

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
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return ok?0:-1;
}
