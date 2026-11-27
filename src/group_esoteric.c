/* Alumine ESOTERIC group DLL: Whitespace + Brainfuck + Befunge-93 + Ook!
 * Four real esoteric-language runtimes in one DLL. */
#include "group.h"
extern int run_whitespace(const char*,char*,int);
extern int run_brainfuck(const char*,char*,int);
extern int run_befunge(const char*,char*,int);
extern int run_ook(const char*,char*,int);
static const rt_entry tab[]={
    {"whitespace",run_whitespace},{"brainfuck",run_brainfuck},
    {"befunge",run_befunge},{"ook",run_ook},{0,0}
};
API const char *AlumineGroup(void){ return "esoteric"; }
API const char *AlumineLanguages(void){ return "whitespace,brainfuck,befunge,ook"; }
API int AlumineRun(const char *lang,const char *code,char *out,int cap){ return dispatch(tab,lang,code,out,cap); }
