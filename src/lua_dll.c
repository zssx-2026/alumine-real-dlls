/* Alumine Lua DLL - embeds the real Lua 5.4 interpreter. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

#define API __declspec(dllexport)

API const char *AlumineLanguage(void){ return "Lua"; }

API int AlumineRun(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","alu",0,path);
    freopen(path,"w",stdout);
    lua_State *L=luaL_newstate();
    luaL_openlibs(L);
    int r=luaL_dostring(L,code);
    if(r!=LUA_OK){ fprintf(stderr,"%s\n",lua_tostring(L,-1)); }
    lua_close(L);
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return r==LUA_OK?0:-1;
}
