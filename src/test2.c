/* Alumine functional-group DLL verification (Windows x64).
 * Usage: test2.exe [basedir] [groupfilter]
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
typedef int (*RunFn)(const char*,const char*,char*,int);
typedef const char* (*StrFn)(void);
static int failures=0;
static const char *only=NULL;
static const char *onlylang=NULL;
/* translate Brainfuck source into equivalent Ook! source (per Ook! spec),
 * so the Ook! test is generated from verified BF rather than hand-typed. */
static const char *bf2ook(const char *bf){
    static char buf[16384];
    buf[0]=0;
    for(const char *p=bf; *p; p++){
        const char *t=NULL;
        switch(*p){
            case '>': t="Ook. Ook. "; break;
            case '<': t="Ook! Ook! "; break;
            case '+': t="Ook. Ook! "; break;
            case '-': t="Ook! Ook. "; break;
            case '.': t="Ook! Ook? "; break;
            case ',': t="Ook? Ook! "; break;
            case '[': t="Ook? Ook. "; break;
            case ']': t="Ook. Ook? "; break;
        }
        if(t) strncat(buf,t,sizeof(buf)-strlen(buf)-1);
    }
    return buf;
}
static void check(const char *dir,const char *group,const char *lang,const char *code,const char *expect){
    if(only && strcmp(only,group)!=0)return;
    if(onlylang && strcmp(onlylang,lang)!=0)return;
    char path[MAX_PATH];
    snprintf(path,sizeof(path),"%s\\bin\\alumine-%s.dll",dir,group);
    HMODULE h=LoadLibraryA(path);
    if(!h){printf("[FAIL] %-10s %-10s load err %lu\n",group,lang,GetLastError());failures++;return;}
    RunFn run=(RunFn)GetProcAddress(h,"AlumineRun");
    StrFn langs=(StrFn)GetProcAddress(h,"AlumineLanguages");
    if(!run){printf("[FAIL] %-10s no AlumineRun\n",group);failures++;FreeLibrary(h);return;}
    char out[8192];out[0]=0;
    int r=run(lang,code,out,sizeof out);
    int ok=(r==0)&&strstr(out,expect);
    printf("[%s] %-10s %-10s rc=%d out=\"%s\"\n",ok?"PASS":"FAIL",group,lang,r,out);
    if(!ok)failures++;
    FreeLibrary(h);
}
int main(int argc,char**argv){
    const char *dir=argc>1?argv[1]:".";
    if(argc>2)only=argv[2];
    if(argc>3)onlylang=argv[3];
    printf("Alumine functional-group DLL verification\n");
    check(dir,"scripting","lua","print(1+2)","3");
    check(dir,"scripting","javascript","print(6*7)","42");
    check(dir,"scripting","scheme","(display (+ 1 2))","3");
    check(dir,"scripting","wren","System.print(6*7)","42");
    check(dir,"scripting","squirrel","print(6*7);","42");
    check(dir,"classic","forth","3 4 + .","7");
    check(dir,"classic","basic","10 PRINT 6*7","42");
    check(dir,"esoteric","whitespace","   \t\t\t\n\t\n \t","7");
    check(dir,"esoteric","brainfuck","++++++[->+++++++++<]>+.","7");
    check(dir,"scripting","python","print(2**10)","1024");
    check(dir,"scripting","tcl","puts [expr 6*7]","42");
    check(dir,"classic","fortran","sum 100","5050");
    check(dir,"scripting","ruby","puts 6*7","42");
    check(dir,"esoteric","befunge","67*.@","42");
    check(dir,"esoteric","ook",bf2ook("++++++++[>++++++++<-]>+."),"A");
    check(dir,"textproc","awk","BEGIN{print 6*7}","42");
    check(dir,"compiled","go","1<<10 + 24","1048");
    check(dir,"classic","prolog","X is 6*7, write(X), nl.","42");
    check(dir,"classic","logo","print sum 20 22","42");
    check(dir,"classic","apl","2+3","5");
    check(dir,"scripting","lox","print 6*7;","42");
    check(dir,"scripting","chaiscript","print(6*7);","42");
    check(dir,"scripting","janet","(print (* 6 7))","42");
    check(dir,"scripting","smalltalk","Transcript show: (6*7) printString; cr","42");
    check(dir,"scripting","c",
        "#include <stdio.h>\nint main(){printf(\"%d\\n\",6*7);return 0;}","42");
    printf(failures?"RESULT: %d FAILURE(S)\n":"RESULT: ALL PASS\n",failures);
    return failures?1:0;
}
