/* Alumine Whitespace DLL - full Whitespace interpreter (stack, arithmetic,
 * heap, flow control with labels/call/jump/jz/jn/ret/end, character & numeric
 * I/O). Only Space/Tab/LF are significant.
 * Export: AlumineRun(code, out, outcap) captures program stdout.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <io.h>

#define API __declspec(dllexport)
#define STK 65536
#define HEAP 65536
#define LAB 4096

static long long st[STK]; static int sp;
static struct { long long a,v; } heap[HEAP]; static int nh;
static struct { long long id; int pos; } lab[LAB]; static int nl;
static char *src; static int pc, len;

static void push(long long v){ if(sp<STK)st[sp++]=v; }
static long long pop(void){ return sp>0?st[--sp]:0; }
static char nx(void){ return pc<len?src[pc++]:0; }

static long long readnum(void){
    char s=nx(); long long v=0; char c;
    while((c=nx())!='\n'&&c){ v=v*2+(c=='\t'); }
    return s=='\t'?-v:v;
}
static long long readlab(void){
    long long v=0; char c;
    while((c=nx())!='\n'&&c){ v=v*2+(c=='\t'); }
    return v;
}
static int findlab(long long id){ int i; for(i=0;i<nl;i++)if(lab[i].id==id)return lab[i].pos; return -1; }
static void store(long long a,long long v){ int i; for(i=0;i<nh;i++)if(heap[i].a==a){heap[i].v=v;return;} if(nh<HEAP){heap[nh].a=a;heap[nh].v=v;nh++;} }
static long long retrieve(long long a){ int i; for(i=0;i<nh;i++)if(heap[i].a==a)return heap[i].v; return 0; }

API const char *AlumineLanguage(void){ return "Whitespace"; }

API int AlumineRun(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","alw",0,path);
    freopen(path,"w",stdout);
    sp=0; nh=0; nl=0; pc=0;
    len=(int)strlen(code);
    src=malloc(len+1); int n=0;
    for(int i=0;i<len;i++){ char c=code[i]; if(c==' '||c=='\t'||c=='\n')src[n++]=c; }
    len=n;
    int guard=0;
    while(pc<len&&guard++<10000000){
        char imp=nx();
        if(imp==' '){
            char a=nx();
            if(a==' ')push(readnum());
            else if(a=='\n'){ char b=nx(); if(b==' '){long long v=pop();push(v);push(v);} else if(b=='\t'){long long x=pop(),y=pop();push(x);push(y);} else if(b=='\n')pop(); }
            else if(a=='\t'){ char b=nx(); if(b==' '){long long k=readnum(); push(k<sp?st[sp-1-k]:0);} else if(b=='\n'){long long k=readnum(); long long top=pop(); while(k-->0&&sp>0)pop(); push(top);} }
        } else if(imp=='\t'){
            char a=nx();
            if(a==' '){ char b=nx(),c=nx(); long long y=pop(),x=pop();
                if(b==' '&&c==' ')push(x+y); else if(b==' '&&c=='\t')push(x-y); else if(b==' '&&c=='\n')push(x*y);
                else if(b=='\t'&&c==' ')push(y?x/y:0); else if(b=='\t'&&c=='\t')push(y?x%y:0); }
            else if(a=='\t'){ char b=nx(); if(b==' '){long long v=pop(),a2=pop();store(a2,v);} else if(b=='\t'){push(retrieve(pop()));} }
            else if(a=='\n'){ char b=nx(),c=nx();
                if(b==' '&&c==' ')putchar((int)pop());
                else if(b==' '&&c=='\t')printf("%lld",pop());
                else if(b=='\t'&&c==' '){int ch=getchar(); store(pop(),ch);}
                else if(b=='\t'&&c=='\t'){long long v=0;scanf("%lld",&v);store(pop(),v);} }
        } else if(imp=='\n'){
            char a=nx(),b=nx();
            if(a==' '&&b==' '){ long long id=readlab(); if(nl<LAB){lab[nl].id=id;lab[nl].pos=pc;nl++;} }
            else if(a==' '&&b=='\t'){ long long id=readlab(); int t=findlab(id); push(pc); if(t>=0)pc=t; }
            else if(a==' '&&b=='\n'){ long long id=readlab(); int t=findlab(id); if(t>=0)pc=t; }
            else if(a=='\t'&&b==' '){ long long v=pop(); long long id=readlab(); int t=findlab(id); if(v==0&&t>=0)pc=t; }
            else if(a=='\t'&&b=='\t'){ long long v=pop(); long long id=readlab(); int t=findlab(id); if(v<0&&t>=0)pc=t; }
            else if(a=='\t'&&b=='\n'){ pc=(int)pop(); }
            else if(a=='\n'&&b=='\n'){ break; }
        }
    }
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int k=(int)fread(out,1,outcap-1,f); out[k>0?k:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    free(src);
    return 0;
}
