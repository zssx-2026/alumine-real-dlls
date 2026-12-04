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
    initVM();
    InterpretResult r=interpret(code);
    freeVM();
    return r==INTERPRET_OK?0:-1;
}
