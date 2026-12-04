/* Alumine CLASSIC group DLL: BASIC + Forth + Fortran + Prolog + Logo
 * Classic-era languages (1957-1972), all with REAL engines:
 *  - BASIC   : own tokenizer + line-numbered interpreter
 *  - Forth   : own threaded-code VM with DO/LOOP and word definitions
 *  - Fortran : real gfortran-compiled machine code kernel linked here
 *  - Prolog  : own term parser + unification + SLD resolution + cut
 *  - Logo    : own turtle interpreter with procedures, lists, 60x30 canvas
 *  - APL     : own array engine, right-to-left eval, rank 0/1/2, reduction
 */
#include "group.h"
extern int run_basic(const char*,char*,int);
extern int run_forth(const char*,char*,int);
extern int run_fortran(const char*,char*,int);
extern int run_prolog(const char*,char*,int);
extern int run_logo(const char*,char*,int);
extern int run_apl(const char*,char*,int);
static const rt_entry tab[]={
    {"basic",run_basic},{"forth",run_forth},{"fortran",run_fortran},
    {"prolog",run_prolog},{"logo",run_logo},{"apl",run_apl},{0,0}
};
API const char *AlumineGroup(void){ return "classic"; }
API const char *AlumineLanguages(void){ return "basic,forth,fortran,prolog,logo,apl"; }
API int AlumineRun(const char *lang,const char *code,char *out,int cap){ return dispatch(tab,lang,code,out,cap); }

/* ---- machine-readable inventory: C interpreters + a real gfortran-compiled
 *      numerical kernel, linked together into one PE32+ image ---- */
API const char *AlumineInfo(void){
    return
    "{\"dll\":\"alumine-classic.dll\",\"group\":\"classic\",\"version\":\"" ALUMINE_VERSION "\","
    "\"build\":{\"compilers\":[\"mingw-w64 gcc (C11)\",\"mingw-w64 gfortran (Fortran 90)\"],"
    "\"link\":\"C interpreter objects + gfortran-compiled kernel object -> one PE32+ image\"},"
    "\"languages\":["
    "{\"name\":\"basic\",\"engine\":\"Alumine BASIC\",\"impl\":\"C\",\"kind\":\"line-numbered-interpreter\"},"
    "{\"name\":\"forth\",\"engine\":\"Alumine Forth\",\"impl\":\"C\",\"kind\":\"threaded-interpreter\"},"
    "{\"name\":\"fortran\",\"engine\":\"GNU Fortran 90 machine-code kernel\",\"impl\":\"Fortran\",\"kind\":\"compiled-numerical-kernel\"},"
    "{\"name\":\"prolog\",\"engine\":\"Alumine Prolog (unification, SLD resolution, cut, findall)\",\"impl\":\"C\",\"kind\":\"logic-interpreter\"},"
    "{\"name\":\"logo\",\"engine\":\"Alumine Logo (turtle graphics, procedures, lists)\",\"impl\":\"C\",\"kind\":\"interpreter\"},"
    "{\"name\":\"apl\",\"engine\":\"Alumine APL (rank 0-2 array engine)\",\"impl\":\"C\",\"kind\":\"array-interpreter\"}"
    "]}";
}
