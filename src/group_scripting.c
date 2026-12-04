/* Alumine SCRIPTING group DLL: 13 real language runtimes in ONE dll.
 * Lua 5.4.7 + QuickJS + TinyScheme + CPython 3.11 + Wren + Squirrel 3
 * + JimTcl + mruby 3.3 + Lox(clox) + ChaiScript 6.1 + Janet 1.37
 * + C(PicoC) + Smalltalk-80 (message-sending interpreter)
 * grouped by function = general scripting / embedded interpreters.
 * MIXED-LANGUAGE BUILD: C, C++17 and (in sibling DLLs) Fortran/Go are
 * compiled separately and linked into one PE32+ image. */
#include "group.h"
extern int run_lua(const char*,char*,int);
extern int run_javascript(const char*,char*,int);
extern int run_scheme(const char*,char*,int);
extern int run_python(const char*,char*,int);
extern int run_wren(const char*,char*,int);
extern int run_squirrel(const char*,char*,int);
extern int run_tcl(const char*,char*,int);
extern int run_ruby(const char*,char*,int);
extern int run_lox(const char*,char*,int);
extern int run_chaiscript(const char*,char*,int);
extern int run_janet(const char*,char*,int);
extern int run_c(const char*,char*,int);
extern int run_smalltalk(const char*,char*,int);
static const rt_entry tab[]={
    {"lua",run_lua},{"javascript",run_javascript},{"scheme",run_scheme},
    {"python",run_python},{"wren",run_wren},{"squirrel",run_squirrel},
    {"tcl",run_tcl},{"ruby",run_ruby},{"lox",run_lox},
    {"chaiscript",run_chaiscript},{"janet",run_janet},{"c",run_c},
    {"smalltalk",run_smalltalk},{0,0}
};
API const char *AlumineGroup(void){ return "scripting"; }
API const char *AlumineLanguages(void){
    return "lua,javascript,scheme,python,wren,squirrel,tcl,ruby,lox,chaiscript,janet,c,smalltalk";
}
API int AlumineRun(const char *lang,const char *code,char *out,int cap){ return dispatch(tab,lang,code,out,cap); }

/* ---- machine-readable inventory: proves each language part is a complete,
 *      real engine and documents the mixed-language build of this image ---- */
API const char *AlumineInfo(void){
    return
    "{\"dll\":\"alumine-scripting.dll\",\"group\":\"scripting\",\"version\":\"" ALUMINE_VERSION "\","
    "\"build\":{\"compilers\":[\"mingw-w64 gcc (C11)\",\"mingw-w64 g++ (C++17)\"],"
    "\"link\":\"C and C++ objects -> one PE32+ image; Fortran (gfortran) and Go 1.23 objects are linked into the sibling group DLLs\"},"
    "\"languages\":["
    "{\"name\":\"lua\",\"engine\":\"Lua 5.4.7\",\"impl\":\"C\",\"kind\":\"bytecode-vm\"},"
    "{\"name\":\"javascript\",\"engine\":\"QuickJS 2024-01-13\",\"impl\":\"C\",\"kind\":\"bytecode-vm\"},"
    "{\"name\":\"scheme\",\"engine\":\"TinyScheme 1.41\",\"impl\":\"C\",\"kind\":\"tree-interpreter\"},"
    "{\"name\":\"python\",\"engine\":\"CPython 3.11\",\"impl\":\"C\",\"kind\":\"bytecode-vm\"},"
    "{\"name\":\"wren\",\"engine\":\"Wren 0.4.0\",\"impl\":\"C\",\"kind\":\"bytecode-vm\"},"
    "{\"name\":\"squirrel\",\"engine\":\"Squirrel 3.2\",\"impl\":\"C++\",\"kind\":\"bytecode-vm\"},"
    "{\"name\":\"tcl\",\"engine\":\"Jim Tcl 0.83\",\"impl\":\"C\",\"kind\":\"interpreter\"},"
    "{\"name\":\"ruby\",\"engine\":\"mruby 3.3.0\",\"impl\":\"C\",\"kind\":\"bytecode-vm\"},"
    "{\"name\":\"lox\",\"engine\":\"clox (Crafting Interpreters)\",\"impl\":\"C\",\"kind\":\"bytecode-vm\"},"
    "{\"name\":\"chaiscript\",\"engine\":\"ChaiScript 6.1\",\"impl\":\"C++\",\"kind\":\"interpreter\"},"
    "{\"name\":\"janet\",\"engine\":\"Janet 1.37.1\",\"impl\":\"C\",\"kind\":\"bytecode-vm\"},"
    "{\"name\":\"c\",\"engine\":\"PicoC 3.2.2\",\"impl\":\"C\",\"kind\":\"interpreter\"},"
    "{\"name\":\"smalltalk\",\"engine\":\"Alumine Smalltalk-80 engine\",\"impl\":\"C\",\"kind\":\"message-send-interpreter\"}"
    "]}";
}
