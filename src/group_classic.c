/* Alumine CLASSIC group DLL: BASIC + Forth (classic / educational / stack languages) */
#include "group.h"
extern int run_basic(const char*,char*,int);
extern int run_forth(const char*,char*,int);
static const rt_entry tab[]={
    {"basic",run_basic},{"forth",run_forth},{0,0}
};
API const char *AlumineGroup(void){ return "classic"; }
API const char *AlumineLanguages(void){ return "basic,forth"; }
API int AlumineRun(const char *lang,const char *code,char *out,int cap){ return dispatch(tab,lang,code,out,cap); }
