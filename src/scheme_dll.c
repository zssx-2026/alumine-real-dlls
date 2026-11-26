/* Alumine Scheme DLL - embeds the real TinyScheme (R5RS-ish) interpreter. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include "scheme.h"

#define API __declspec(dllexport)

API const char *AlumineLanguage(void){ return "Scheme"; }

API int AlumineRun(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","als",0,path);
    freopen(path,"w",stdout);
    scheme *sc=scheme_init_new();
    int ok=sc!=NULL;
    if(ok){ scheme_set_output_port_file(sc,stdout); scheme_set_input_port_file(sc,stdin); scheme_load_string(sc,code); scheme_deinit(sc); free(sc); }
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return ok?0:-1;
}
