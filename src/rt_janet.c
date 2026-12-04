/* Alumine Janet runtime wrapper - embeds the REAL Janet 1.37 language:
 * real parser, real bytecode compiler, real VM with fibers, tables,
 * structs, PEG parsing and a full core library. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include "janet.h"
#define API __declspec(dllexport)

API const char *lang_janet(void){ return "Janet"; }

API int run_janet(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","aljn",0,path);
    freopen(path,"w",stdout);
    int ok=0;
    janet_init();
    JanetTable *env=janet_core_env(NULL);
    Janet result;
    int status=janet_dostring(env,code,"alumine",&result);
    ok = (status==0);
    if(!ok){
        /* print the error value so failures are visible */
        const uint8_t *err=janet_formatc("%v",result);
        fputs((const char*)err,stdout);
    }
    janet_deinit();
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return ok?0:-1;
}
