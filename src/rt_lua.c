/* Alumine Lua DLL - embeds the real Lua 5.4 interpreter. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

#define API

API const char *lang_lua(void){ return "Lua"; }

API int run_lua(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    lua_State *L=luaL_newstate();
    luaL_openlibs(L);
    int r=luaL_dostring(L,code);
    if(r!=LUA_OK){ fprintf(stderr,"%s\n",lua_tostring(L,-1)); }
    lua_close(L);
    return r==LUA_OK?0:-1;
}
