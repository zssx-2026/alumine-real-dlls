/* Alumine Python runtime wrapper - loads official CPython 3.11 (python311.dll).
 * Captures output by rebinding sys.stdout to a temp file at the Python level,
 * robust regardless of prior CRT/Win32 handle state in the process. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <string.h>
#include <stdlib.h>
#define API
typedef void (*fn_setpath)(const wchar_t*);
typedef void (*fn_init)(void);
typedef int (*fn_run)(const char*);
static HMODULE py;
static fn_setpath p_setpath;
static fn_init p_init;
static fn_run p_run;
static int anchor;
static int inited;
static int load_py(void){
    if(py)return 1;
    HMODULE selfmod=NULL;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,(LPCWSTR)&anchor,&selfmod);
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(selfmod,self,MAX_PATH);
    wchar_t *slash=wcsrchr(self,L'\\'); if(slash)*slash=0;
    wchar_t dll[MAX_PATH]; wsprintfW(dll,L"%s\\python311.dll",self);
    py=LoadLibraryExW(dll,NULL,LOAD_WITH_ALTERED_SEARCH_PATH);
    if(!py)return 0;
    p_setpath=(fn_setpath)GetProcAddress(py,"Py_SetPath");
    p_init=(fn_init)GetProcAddress(py,"Py_Initialize");
    p_run=(fn_run)GetProcAddress(py,"PyRun_SimpleString");
    if(!p_init||!p_run)return 0;
    if(p_setpath){
        wchar_t path[MAX_PATH*2];
        wsprintfW(path,L"%s\\python311.zip;%s",self,self);
        p_setpath(path);
    }
    return 1;
}
API const char *lang_python(void){ return "Python"; }
API int run_python(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    if(!load_py())return -2;
    if(!inited){
        SetStdHandle(STD_INPUT_HANDLE,(HANDLE)_get_osfhandle(0));
        SetStdHandle(STD_OUTPUT_HANDLE,(HANDLE)_get_osfhandle(1));
        SetStdHandle(STD_ERROR_HANDLE,(HANDLE)_get_osfhandle(2));
        p_init(); inited=1;
    }
    char path[MAX_PATH]; GetTempFileNameA(".","alp",0,path);
    for(char *q=path;*q;q++)if(*q=='\\')*q='/';
    size_t need=strlen(path)+strlen(code)+256;
    char *snippet=(char*)malloc(need);
    snprintf(snippet,need,
        "import sys\n"
        "sys.stdout=open(r'%s','w',encoding='utf-8')\n"
        "sys.stderr=sys.stdout\n"
        "%s\n"
        "sys.stdout.flush()\n", path, code);
    int r=p_run(snippet);
    free(snippet);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    return r==0?0:-1;
}
