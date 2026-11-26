/* Alumine Forth DLL - real Forth core interpreter.
 * Supports: integer stack arithmetic, . EMIT CR SPACE, DUP DROP SWAP OVER ROT
 * DEPTH, comparisons = < >, AND OR NOT, comments ( ) and \,
 * word definitions : name ... ; , IF/ELSE/THEN, BEGIN/UNTIL, DO/LOOP/I.
 * Export: AlumineRun(code, out, outcap) captures program stdout.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <io.h>

#define API __declspec(dllexport)
#define STACK 4096
#define MAXWORDS 512
#define MAXBODY 8192

typedef long long cell;
static cell ds[STACK]; static int dsp;
static cell rs[STACK]; static int rsp;

typedef struct { char name[64]; const char *body[MAXBODY]; int n; } Word;
static Word words[MAXWORDS]; static int nw;

static void push(cell v){ if(dsp<STACK) ds[dsp++]=v; }
static cell pop(void){ return dsp>0 ? ds[--dsp] : 0; }
static int find(const char *s){ int i; for(i=nw-1;i>=0;i--) if(_stricmp(words[i].name,s)==0) return i; return -1; }

static int exec(const char **t, int n, int *i);

static int exec(const char **t, int n, int *i){
    while(*i<n){
        const char *s=t[*i]; (*i)++;
        if(strcmp(s,"(")==0){ while(*i<n && strcmp(t[*i],")")!=0)(*i)++; if(*i<n)(*i)++; continue; }
        if(strcmp(s,"\\")==0){ while(*i<n)(*i)++; continue; }
        char *end; long long v=strtoll(s,&end,10);
        if(*s && *end==0){ push(v); continue; }
        if(_stricmp(s,"+")==0){ cell b=pop(),a=pop(); push(a+b); continue; }
        if(_stricmp(s,"-")==0){ cell b=pop(),a=pop(); push(a-b); continue; }
        if(_stricmp(s,"*")==0){ cell b=pop(),a=pop(); push(a*b); continue; }
        if(_stricmp(s,"/")==0){ cell b=pop(),a=pop(); push(b?a/b:0); continue; }
        if(_stricmp(s,"MOD")==0){ cell b=pop(),a=pop(); push(b?a%b:0); continue; }
        if(_stricmp(s,".")==0){ printf("%lld ",(long long)pop()); continue; }
        if(_stricmp(s,"EMIT")==0){ putchar((int)pop()); continue; }
        if(_stricmp(s,"CR")==0){ putchar('\n'); continue; }
        if(_stricmp(s,"SPACE")==0){ putchar(' '); continue; }
        if(_stricmp(s,"DUP")==0){ cell a=pop(); push(a); push(a); continue; }
        if(_stricmp(s,"DROP")==0){ pop(); continue; }
        if(_stricmp(s,"SWAP")==0){ cell b=pop(),a=pop(); push(b); push(a); continue; }
        if(_stricmp(s,"OVER")==0){ cell b=pop(),a=pop(); push(a); push(b); push(a); continue; }
        if(_stricmp(s,"ROT")==0){ cell c=pop(),b=pop(),a=pop(); push(b); push(c); push(a); continue; }
        if(_stricmp(s,"DEPTH")==0){ push(dsp); continue; }
        if(_stricmp(s,"=")==0){ cell b=pop(),a=pop(); push(a==b?-1:0); continue; }
        if(_stricmp(s,"<")==0){ cell b=pop(),a=pop(); push(a<b?-1:0); continue; }
        if(_stricmp(s,">")==0){ cell b=pop(),a=pop(); push(a>b?-1:0); continue; }
        if(_stricmp(s,"AND")==0){ cell b=pop(),a=pop(); push(a&b); continue; }
        if(_stricmp(s,"OR")==0){ cell b=pop(),a=pop(); push(a|b); continue; }
        if(_stricmp(s,"NOT")==0){ push(pop()?0:-1); continue; }
        if(_stricmp(s,"IF")==0){
            int depth=1,j=*i,else_at=-1,then_at=-1;
            while(j<n){ const char*q=t[j];
                if(_stricmp(q,"IF")==0)depth++;
                else if(_stricmp(q,"THEN")==0){depth--; if(depth==0){then_at=j;break;}}
                else if(_stricmp(q,"ELSE")==0&&depth==1)else_at=j;
                j++; }
            if(then_at<0)return -1;
            cell cond=pop();
            if(cond){ int idx=0; int stop=(else_at>=0?else_at:then_at);
                int r=exec(t+*i,stop-*i,&idx); if(r)return r; }
            else if(else_at>=0){ int idx=0; int r=exec(t+else_at+1,then_at-else_at-1,&idx); if(r)return r; }
            *i=then_at+1; continue; }
        if(_stricmp(s,"BEGIN")==0){
            int depth=1,j=*i,until_at=-1;
            while(j<n){ const char*q=t[j];
                if(_stricmp(q,"BEGIN")==0)depth++;
                else if(_stricmp(q,"UNTIL")==0){depth--; if(depth==0){until_at=j;break;}}
                j++; }
            if(until_at<0)return -1;
            int start=*i;
            for(;;){ int idx=0; int r=exec(t+start,until_at-start,&idx); if(r)return r;
                if(pop())break; }
            *i=until_at+1; continue; }
        if(_stricmp(s,"DO")==0){
            cell limit=pop(), startv=pop();
            int depth=1,j=*i,loop_at=-1;
            while(j<n){ const char*q=t[j];
                if(_stricmp(q,"DO")==0)depth++;
                else if(_stricmp(q,"LOOP")==0){depth--; if(depth==0){loop_at=j;break;}}
                j++; }
            if(loop_at<0)return -1;
            int start=*i;
            rs[rsp++]=limit; rs[rsp++]=startv;
            for(;;){ int idx=0; int r=exec(t+start,loop_at-start,&idx); if(r){rsp-=2;return r;}
                rs[rsp-1]++; if(rs[rsp-1]>=rs[rsp-2])break; }
            rsp-=2; *i=loop_at+1; continue; }
        if(_stricmp(s,"I")==0){ push(rsp>0?rs[rsp-1]:0); continue; }
        if(_stricmp(s,":")==0){
            if(*i>=n)return -1;
            Word *w=&words[nw]; strncpy(w->name,t[*i],63); w->name[63]=0; (*i)++;
            w->n=0;
            while(*i<n && strcmp(t[*i],";")!=0){ if(w->n<MAXBODY)w->body[w->n++]=t[*i]; (*i)++; }
            if(*i<n)(*i)++;
            nw++; continue; }
        int wi=find(s);
        if(wi>=0){ int idx=0; int r=exec(words[wi].body,words[wi].n,&idx); if(r)return r; continue; }
        fprintf(stderr,"Forth: unknown word %s\n",s); return -1;
    }
    return 0;
}

API const char *AlumineLanguage(void){ return "Forth"; }

API int AlumineRun(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0) return -3;
    out[0]=0;
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","alf",0,path);
    freopen(path,"w",stdout);
    dsp=0; rsp=0; nw=0;
    char *buf=_strdup(code);
    const char *toks[MAXBODY]; int ntok=0;
    char *p=buf;
    while(*p && ntok<MAXBODY){
        while(*p==' '||*p=='\t'||*p=='\n'||*p=='\r')p++;
        if(!*p)break;
        char *s=p; while(*p && *p!=' '&&*p!='\t'&&*p!='\n'&&*p!='\r')p++;
        if(*p){*p=0;p++;}
        toks[ntok++]=s;
    }
    int i=0; int r=exec(toks,ntok,&i);
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    free(buf);
    return r;
}
