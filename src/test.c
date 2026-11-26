/* Alumine real-DLL verification harness (Windows x64).
 * Loads each language DLL, executes real code, checks output.
 * Usage: test.exe [basedir]
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>

typedef int (*RunFn)(const char*, char*, int);
typedef const char* (*LangFn)(void);

static int failures=0;

static const char *only=NULL;
static void check(const char *dir, const char *name, const char *code, const char *expect){
    if(only && strcmp(only,name)!=0)return;
    char path[MAX_PATH];
    snprintf(path,sizeof(path),"%s\\bin\\alumine-%s.dll",dir,name);
    HMODULE h=LoadLibraryA(path);
    if(!h){ printf("[FAIL] %-12s load error %lu\n",name,GetLastError()); failures++; return; }
    RunFn run=(RunFn)GetProcAddress(h,"AlumineRun");
    LangFn lang=(LangFn)GetProcAddress(h,"AlumineLanguage");
    if(!run){ printf("[FAIL] %-12s no AlumineRun\n",name); failures++; FreeLibrary(h); return; }
    char out[8192]; out[0]=0;
    int r=run(code,out,sizeof(out));
    int ok = (r==0) && (strstr(out,expect)!=NULL);
    printf("[%s] %-12s (%s) rc=%d out=\"%s\"\n", ok?"PASS":"FAIL", name, lang?lang():"?", r, out);
    if(!ok)failures++;
    FreeLibrary(h);
}

int main(int argc, char **argv){
    const char *dir = argc>1?argv[1]:".";
    if(argc>2)only=argv[2];
    printf("Alumine real-language DLL verification\n");
    check(dir,"lua","print(1+2)","3");
    check(dir,"javascript","print(6*7)","42");
    check(dir,"scheme","(display (+ 1 2))","3");
    check(dir,"forth","3 4 + .","7");
    check(dir,"basic","10 PRINT 6*7","42");
    /* Whitespace: push 7, outnum */
    check(dir,"whitespace","   \t\t\t\n\t\n \t","7");
    check(dir,"python","print(2**10)","1024");
    printf(failures? "RESULT: %d FAILURE(S)\n":"RESULT: ALL PASS\n",failures);
    return failures?1:0;
}
