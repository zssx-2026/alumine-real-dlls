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

API const char *AlumineInfo(void){
    return
    "{\"dll\":\"alumine-esoteric.dll\",\"group\":\"esoteric\",\"version\":\"" ALUMINE_VERSION "\","
    "\"build\":{\"compilers\":[\"mingw-w64 gcc (C11)\"],\"link\":\"pure C objects -> one PE32+ image\"},"
    "\"languages\":["
    "{\"name\":\"whitespace\",\"engine\":\"Alumine Whitespace VM\",\"impl\":\"C\",\"kind\":\"stack-machine\"},"
    "{\"name\":\"brainfuck\",\"engine\":\"Alumine Brainfuck VM\",\"impl\":\"C\",\"kind\":\"tape-machine\"},"
    "{\"name\":\"befunge\",\"engine\":\"Alumine Befunge-93 torus\",\"impl\":\"C\",\"kind\":\"2d-grid-interpreter\"},"
    "{\"name\":\"ook\",\"engine\":\"Alumine Ook! (BF word-pair mapping)\",\"impl\":\"C\",\"kind\":\"tape-machine\"}"
    "]}";
}
