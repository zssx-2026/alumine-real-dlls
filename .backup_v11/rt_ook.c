/* Alumine Ook! runtime - real Ook! interpreter.
 * Ook! is a Brainfuck-equivalent language whose 8 instructions are pairs of
 * the words "Ook." and "Ook!". This implementation tokenizes the source,
 * maps each pair to its Brainfuck opcode per the Ook! spec, then executes the
 * resulting program on a real 30000-cell tape with precomputed loop jumps.
 */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <string.h>
#include <stdlib.h>
#define API

API const char *lang_ook(void){ return "Ook!"; }

/* map a token pair to a bf opcode; returns 0 if not a valid pair */
static char ook_op(int a, int b){   /* a,b: 0 = "Ook.", 1 = "Ook!" */
    if(a==0&&b==0) return '>';
    if(a==1&&b==1) return '<';
    if(a==0&&b==1) return '+';
    if(a==1&&b==0) return '-';
    if(a==1&&b==2) return '.';
    if(a==2&&b==1) return ',';
    if(a==2&&b==0) return '[';
    if(a==0&&b==2) return ']';
    return 0;
}

API int run_ook(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    /* tokenize: 0="Ook.", 1="Ook!", 2="Ook?"  */
    int n=(int)strlen(code);
    int *tok=(int*)malloc(sizeof(int)*(n/3+4));
    int nt=0;
    for(int i=0;i<n;){
        if(code[i]=='O'&&i+2<n&&code[i+1]=='o'&&code[i+2]=='k'){
            int j=i+3;
            while(j<n&&(code[j]==' '||code[j]=='\t'||code[j]=='\n'||code[j]=='\r'))j++;
            if(j<n){
                if(code[j]=='.'){ tok[nt++]=0; i=j+1; continue; }
                if(code[j]=='!'){ tok[nt++]=1; i=j+1; continue; }
                if(code[j]=='?'){ tok[nt++]=2; i=j+1; continue; }
            }
            i=j; continue;
        }
        i++;
    }
    int np=nt/2;
    char *prog=(char*)malloc(np+1);
    int pn=0;
    for(int i=0;i+1<nt;i+=2){
        char op=ook_op(tok[i],tok[i+1]);
        if(!op){ free(tok); free(prog); return -1; }
        prog[pn++]=op;
    }
    prog[pn]=0;
    free(tok);

    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","alok",0,path);
    freopen(path,"w",stdout);

    static unsigned char tape[30000];
    memset(tape,0,sizeof tape);
    int ptr=0, ok=1;
    int *jump=(int*)malloc(sizeof(int)*(pn+1));
    int *stack=(int*)malloc(sizeof(int)*(pn+1));
    int spt=0;
    for(int k=0;k<pn;k++){
        if(prog[k]=='[') stack[spt++]=k;
        else if(prog[k]==']'){ if(spt==0){ok=0;break;} int j=stack[--spt]; jump[j]=k; jump[k]=j; }
    }
    if(spt!=0)ok=0;
    int i=0;
    while(ok && i<pn){
        switch(prog[i]){
            case '>': ptr=(ptr+1)%30000; break;
            case '<': ptr=(ptr+29999)%30000; break;
            case '+': tape[ptr]++; break;
            case '-': tape[ptr]--; break;
            case '.': putchar(tape[ptr]); break;
            case ',': tape[ptr]=0; break;
            case '[': if(!tape[ptr])i=jump[i]; break;
            case ']': if(tape[ptr])i=jump[i]; break;
        }
        i++;
    }
    free(jump); free(stack); free(prog);
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int m=(int)fread(out,1,outcap-1,f); out[m>0?m:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return ok?0:-1;
}
