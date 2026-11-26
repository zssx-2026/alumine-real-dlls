/* Alumine JavaScript DLL - embeds the real QuickJS ECMAScript engine. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include "quickjs.h"

#define API __declspec(dllexport)

static JSValue js_print(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv){
    int i;
    for(i=0;i<argc;i++){
        const char *s=JS_ToCString(ctx,argv[i]);
        if(s){ fputs(s,stdout); JS_FreeCString(ctx,s); }
        if(i+1<argc)fputc(' ',stdout);
    }
    fputc('\n',stdout);
    return JS_UNDEFINED;
}

API const char *AlumineLanguage(void){ return "JavaScript"; }

API int AlumineRun(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","ajs",0,path);
    freopen(path,"w",stdout);
    JSRuntime *rt=JS_NewRuntime();
    JSContext *ctx=JS_NewContext(rt);
    JSValue global=JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx,global,"print",JS_NewCFunction(ctx,js_print,"print",1));
    JS_SetPropertyStr(ctx,global,"console",JS_NewObject(ctx));
    JSValue console=JS_GetPropertyStr(ctx,global,"console");
    JS_SetPropertyStr(ctx,console,"log",JS_NewCFunction(ctx,js_print,"log",1));
    JS_FreeValue(ctx,console);
    JS_FreeValue(ctx,global);
    JSValue r=JS_Eval(ctx,code,strlen(code),"<input>",JS_EVAL_TYPE_GLOBAL);
    int ok=!JS_IsException(r);
    if(!ok){ JSValue e=JS_GetException(ctx); const char *s=JS_ToCString(ctx,e); if(s){fprintf(stderr,"%s\n",s);JS_FreeCString(ctx,s);} JS_FreeValue(ctx,e); }
    JS_FreeValue(ctx,r);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return ok?0:-1;
}
