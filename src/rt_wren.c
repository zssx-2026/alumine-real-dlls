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
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","alw",0,path);
    freopen(path,"w",stdout);
    WrenConfiguration cfg; wrenInitConfiguration(&cfg);
    cfg.writeFn=wren_write;
    WrenVM *vm=wrenNewVM(&cfg);
    WrenInterpretResult r= vm? wrenInterpret(vm,"main",code): WREN_RESULT_COMPILE_ERROR;
    if(vm)wrenFreeVM(vm);
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return r==WREN_RESULT_SUCCESS?0:-1;
}
