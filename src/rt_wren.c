/* internal Wren runtime wrapper (real Wren VM) */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include "wren.h"
#define API
static void wren_write(WrenVM *vm, const char *text){ fputs(text, stdout); }
API const char *lang_wren(void){ return "Wren"; }
API int run_wren(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    WrenConfiguration cfg; wrenInitConfiguration(&cfg);
    cfg.writeFn=wren_write;
    WrenVM *vm=wrenNewVM(&cfg);
    WrenInterpretResult r= vm? wrenInterpret(vm,"main",code): WREN_RESULT_COMPILE_ERROR;
    if(vm)wrenFreeVM(vm);
    return r==WREN_RESULT_SUCCESS?0:-1;
}
