/* Alumine Scheme DLL - embeds the real TinyScheme (R5RS-ish) interpreter. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include "scheme.h"

#define API

API const char *lang_scheme(void){ return "Scheme"; }

API int run_scheme(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    scheme *sc=scheme_init_new();
    int ok=sc!=NULL;
    if(ok){ scheme_set_output_port_file(sc,stdout); scheme_set_input_port_file(sc,stdin); scheme_load_string(sc,code); scheme_deinit(sc); free(sc); }
    return ok?0:-1;
}
