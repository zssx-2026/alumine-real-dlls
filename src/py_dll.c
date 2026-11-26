/* Alumine Python DLL - loads the official CPython 3.11 runtime (python311.dll)
 * shipped alongside, and executes real Python code. */
#include <windows.h>
#include <stdio.h>
#include <io.h>

#define API __declspec(dllexport)

typedef void (*fn_setpath)(const wchar_t*);
typedef void (*fn_init)(void);
typedef int (*fn_run)(const char*);
typedef int (*fn_final)(void);

static HMODULE py;
static fn_setpath p_setpath;
static fn_init p_init;
static fn_run p_run;
static fn_final p_final;

static int anchor;
static int load_py(void){
    if(py)return 1;
    HMODULE selfmod=NULL;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,(LPCWSTR)&anchor,&selfmod);
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(selfmod, self, MAX_PATH);
    wchar_t *slash=wcsrchr(self,L'\\'); if(slash)*slash=0;
    wchar_t dll[MAX_PATH]; wsprintfW(dll,L"%s\\python311.dll",self);
    py=LoadLibraryExW(dll,NULL,LOAD_WITH_ALTERED_SEARCH_PATH);
    if(!py)return 0;
    p_setpath=(fn_setpath)GetProcAddress(py,"Py_SetPath");
    p_init=(fn_init)GetProcAddress(py,"Py_Initialize");
    p_run=(fn_run)GetProcAddress(py,"PyRun_SimpleString");
    p_final=(fn_final)GetProcAddress(py,"Py_Finalize");
    if(!p_init||!p_run)return 0;
    if(p_setpath){
        wchar_t path[MAX_PATH*2];
        wsprintfW(path,L"%s\\python311.zip;%s",self,self);
        p_setpath(path);
    }
    return 1;
}
static int inited;

API const char *AlumineLanguage(void){ return "Python"; }

API int AlumineRun(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    if(!load_py())return -2;
    int saved=_dup(1);
    HANDLE oldout=GetStdHandle(STD_OUTPUT_HANDLE);
    char path[MAX_PATH]; GetTempFileNameA(".","alp",0,path);
    freopen(path,"w",stdout);
    SetStdHandle(STD_OUTPUT_HANDLE,(HANDLE)_get_osfhandle(1));
    SetStdHandle(STD_ERROR_HANDLE,(HANDLE)_get_osfhandle(2));
    if(!inited){ p_init(); inited=1; }
    int r=p_run(code);
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    SetStdHandle(STD_OUTPUT_HANDLE,oldout);
    return r==0?0:-1;
}
