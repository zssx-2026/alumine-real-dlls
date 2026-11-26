/* Alumine SCRIPTING group DLL: 8 real language runtimes in ONE dll.
 * Lua + JavaScript + Scheme + Python + Wren + Squirrel + Tcl + Ruby(mruby)
 * grouped by function = general scripting. */
#include "group.h"
extern int run_lua(const char*,char*,int);
extern int run_javascript(const char*,char*,int);
extern int run_scheme(const char*,char*,int);
extern int run_python(const char*,char*,int);
extern int run_wren(const char*,char*,int);
extern int run_squirrel(const char*,char*,int);
extern int run_tcl(const char*,char*,int);
extern int run_ruby(const char*,char*,int);
static const rt_entry tab[]={
    {"lua",run_lua},{"javascript",run_javascript},{"scheme",run_scheme},
    {"python",run_python},{"wren",run_wren},{"squirrel",run_squirrel},
    {"tcl",run_tcl},{"ruby",run_ruby},{0,0}
};
API const char *AlumineGroup(void){ return "scripting"; }
API const char *AlumineLanguages(void){ return "lua,javascript,scheme,python,wren,squirrel,tcl,ruby"; }
API int AlumineRun(const char *lang,const char *code,char *out,int cap){ return dispatch(tab,lang,code,out,cap); }
