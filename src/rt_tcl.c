/* Alumine Tcl runtime wrapper - embeds the real JimTcl interpreter. */
#include "jim.h"
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <string.h>
#define API
extern int Jim_InitStaticExtensions(Jim_Interp *interp);

API const char *lang_tcl(void){ return "Tcl"; }

API int run_tcl(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","alt",0,path);
    freopen(path,"w",stdout);
    Jim_Interp *interp=Jim_CreateInterp();
    int ok=0;
    if(interp){
        Jim_RegisterCoreCommands(interp);
        Jim_InitStaticExtensions(interp);
        Jim_SetVariableStrWithStr(interp,"argv0","alumine");
        Jim_SetVariableStrWithStr(interp,"tcl_interactive","0");
        ok = (Jim_Eval(interp,code) == JIM_OK);
        Jim_FreeInterp(interp);
    }
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return ok?0:-1;
}
