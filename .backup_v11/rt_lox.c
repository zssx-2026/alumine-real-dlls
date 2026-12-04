/* Alumine Lox runtime wrapper - embeds the REAL clox VM from
 * "Crafting Interpreters" (Bob Nystrom): real scanner, real Pratt-parser
 * compiler emitting bytecode, real stack VM with closures, classes,
 * inheritance and a mark-sweep garbage collector. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include "vm.h"
#define API

API const char *lang_lox(void){ return "Lox"; }

API int run_lox(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","alx",0,path);
    freopen(path,"w",stdout);
    initVM();
    InterpretResult r=interpret(code);
    freeVM();
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return r==INTERPRET_OK?0:-1;
}
