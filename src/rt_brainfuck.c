/* internal Brainfuck runtime wrapper (real full-spec interpreter) */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <string.h>
#define API
API const char *lang_brainfuck(void){ return "Brainfuck"; }
API int run_brainfuck(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","alb",0,path);
    freopen(path,"w",stdout);
    static unsigned char tape[30000];
    memset(tape,0,sizeof tape);
    int p=0, i=0, n=(int)strlen(code), ok=1;
    /* precompute loop jumps */
    int *jump=(int*)malloc((n+1)*sizeof(int));
    int *stack=(int*)malloc((n+1)*sizeof(int)); int sp=0;
    for(int k=0;k<n;k++){
        if(code[k]=='['){stack[sp++]=k;}
        else if(code[k]==']'){ if(sp==0){ok=0;break;} int j=stack[--sp]; jump[j]=k; jump[k]=j; }
    }
    if(sp!=0)ok=0;
    while(ok && i<n){
        char c=code[i];
        switch(c){
            case '>': p=(p+1)%30000; break;
            case '<': p=(p+29999)%30000; break;
            case '+': tape[p]++; break;
            case '-': tape[p]--; break;
            case '.': putchar(tape[p]); break;
            case ',': tape[p]=0; break;
            case '[': if(!tape[p])i=jump[i]; break;
            case ']': if(tape[p])i=jump[i]; break;
        }
        i++;
    }
    free(jump); free(stack);
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int m=(int)fread(out,1,outcap-1,f); out[m>0?m:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return ok?0:-1;
}
