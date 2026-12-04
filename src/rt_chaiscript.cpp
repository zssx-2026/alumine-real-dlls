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

/* the engine builds its stdlib once per worker thread; constructing it on
   every call was ~3 ms of pure setup */
__declspec(thread) static chaiscript::ChaiScript *t_alumine_chai = 0;

extern "C" int run_chaiscript(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    int ok=0;
    try {
        if(!t_alumine_chai) t_alumine_chai = new chaiscript::ChaiScript();
        t_alumine_chai->eval(std::string(code));
        ok=1;
    } catch (const chaiscript::exception::eval_error &e) {
        fputs(e.pretty_print().c_str(), stdout);
        ok=0;
    } catch (const std::exception &e) {
        fputs(e.what(), stdout);
        ok=0;
    }
    std::cout.flush();
    return ok?0:-1;
}
