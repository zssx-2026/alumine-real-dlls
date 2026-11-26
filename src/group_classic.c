/* Alumine CLASSIC group DLL: BASIC + Forth + Fortran
 * Classic-era languages (1957-1970). Fortran is compiled by real gfortran
 * into machine code linked right here. */
#include "group.h"
extern int run_basic(const char*,char*,int);
extern int run_forth(const char*,char*,int);
extern int run_fortran(const char*,char*,int);
static const rt_entry tab[]={
    {"basic",run_basic},{"forth",run_forth},{"fortran",run_fortran},{0,0}
};
API const char *AlumineGroup(void){ return "classic"; }
API const char *AlumineLanguages(void){ return "basic,forth,fortran"; }
API int AlumineRun(const char *lang,const char *code,char *out,int cap){ return dispatch(tab,lang,code,out,cap); }
