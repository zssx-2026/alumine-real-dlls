/* Alumine ChaiScript runtime wrapper - embeds the REAL ChaiScript 6.1
 * engine (header-only C++): real lexer/parser, AST evaluator, dynamic
 * type system, first-class functions, lambdas, classes and methods. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <string>
#include <iostream>
#include <chaiscript/chaiscript.hpp>
#include <chaiscript/chaiscript_stdlib.hpp>
#define API __declspec(dllexport)

extern "C" const char *lang_chaiscript(void){ return "ChaiScript"; }

extern "C" int run_chaiscript(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","alch",0,path);
    freopen(path,"w",stdout);
    int ok=0;
    try {
        chaiscript::ChaiScript chai;
        chai.eval(std::string(code));
        ok=1;
    } catch (const chaiscript::exception::eval_error &e) {
        fputs(e.pretty_print().c_str(), stdout);
        ok=0;
    } catch (const std::exception &e) {
        fputs(e.what(), stdout);
        ok=0;
    }
    std::cout.flush();
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return ok?0:-1;
}
