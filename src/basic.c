/* Alumine BASIC DLL - real line-numbered BASIC interpreter.
 * Supports: PRINT (strings/expr, ; and ,), LET, IF..THEN, GOTO, GOSUB/RETURN,
 * FOR/NEXT [STEP], END, REM, ':' statement separator, numeric variables,
 * + - * / MOD, comparisons, AND OR NOT, ABS INT SQR RND, parentheses.
 * Export: AlumineRun(code, out, outcap) captures program stdout.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <io.h>

#define API __declspec(dllexport)
#define MAXLINES 2048
#define MAXVARS 256

typedef struct { int num; char text[512]; } Line;
static Line lines[MAXLINES]; static int nl;
typedef struct { char name[32]; double val; } Var;
static Var vars[MAXVARS]; static int nv;
static int gosub[256]; static int ng;
static struct { char name[32]; double limit, step; int line; } forstk[64]; static int nf;

static double *getvar(const char *n){
    int i; for(i=0;i<nv;i++) if(_stricmp(vars[i].name,n)==0) return &vars[i].val;
    if(nv<MAXVARS){ strncpy(vars[nv].name,n,31); vars[nv].name[31]=0; vars[nv].val=0; return &vars[nv++].val; }
    return &vars[0].val;
}

static const char *p;
static double expr(int prec);

static void skipws(void){ while(*p==' '||*p=='\t')p++; }

static double primary(void){
    skipws();
    if(*p=='('){ p++; double v=expr(0); skipws(); if(*p==')')p++; return v; }
    if(*p=='-'){ p++; return -primary(); }
    if(*p=='+'){ p++; return primary(); }
    if(isdigit((unsigned char)*p)||*p=='.'){ char *e; double v=strtod(p,&e); p=e; return v; }
    if(isalpha((unsigned char)*p)){
        char name[32]; int i=0;
        while((isalnum((unsigned char)*p)||*p=='$')&&i<31) name[i++]=*p++;
        name[i]=0;
        skipws();
        if(_stricmp(name,"ABS")==0){ skipws(); if(*p=='(')p++; double v=expr(0); skipws(); if(*p==')')p++; return fabs(v); }
        if(_stricmp(name,"INT")==0){ skipws(); if(*p=='(')p++; double v=expr(0); skipws(); if(*p==')')p++; return floor(v); }
        if(_stricmp(name,"SQR")==0){ skipws(); if(*p=='(')p++; double v=expr(0); skipws(); if(*p==')')p++; return sqrt(v); }
        if(_stricmp(name,"RND")==0){ skipws(); if(*p=='(')p++; double v=expr(0); skipws(); if(*p==')')p++; (void)v; return (double)rand()/RAND_MAX; }
        if(_stricmp(name,"NOT")==0){ return expr(6)==0?1:0; }
        return *getvar(name);
    }
    return 0;
}

static double expr(int prec){
    double v=primary();
    for(;;){
        skipws();
        char op[3]={0,0,0};
        if(*p=='<'&&p[1]=='>'){op[0]='<';op[1]='>';}
        else if(*p=='<'&&p[1]=='='){op[0]='<';op[1]='=';}
        else if(*p=='>'&&p[1]=='='){op[0]='>';op[1]='=';}
        else if(*p=='<'||*p=='>'||*p=='='){op[0]=*p;}
        else if(*p=='+'||*p=='-'||*p=='*'||*p=='/'){op[0]=*p;}
        else if(isalpha((unsigned char)*p)){
            char w[8]; int i=0; const char *q=p;
            while(isalpha((unsigned char)*q)&&i<7)w[i++]=*q++; w[i]=0;
            if(_stricmp(w,"AND")==0){op[0]='&';}
            else if(_stricmp(w,"OR")==0){op[0]='|';}
            else if(_stricmp(w,"MOD")==0){op[0]='%';}
            else break;
            p=q;
        }
        else break;
        int pr = (op[0]=='|')?1:(op[0]=='&')?2:(op[0]=='='||op[0]=='<')?3:(op[0]=='+'||op[0]=='-')?4:5;
        if(pr<prec)break;
        if(op[1])p+=2; else if(op[0]=='&'||op[0]=='|'||op[0]=='%'){} else p++;
        double r=expr(pr+1);
        switch(op[0]){
            case '+':v+=r;break; case '-':v-=r;break; case '*':v*=r;break;
            case '/':v=r?v/r:0;break; case '%':v=(long long)v%(long long)(r?r:1);break;
            case '=':v=(v==r);break; case '<': if(op[1]=='>')v=(v!=r); else if(op[1]=='=')v=(v<=r); else v=(v<r); break;
            case '>': if(op[1]=='=')v=(v>=r); else v=(v>r); break;
            case '&':v=(v!=0&&r!=0);break; case '|':v=(v!=0||r!=0);break;
        }
    }
    return v;
}

static int findline(int num){ int i; for(i=0;i<nl;i++) if(lines[i].num==num) return i; return -1; }

static void do_print(void){
    int newline=1;
    for(;;){
        skipws();
        if(*p==0||*p==':'||_strnicmp(p,"ELSE",4)==0)break;
        if(*p=='"'){ p++; while(*p&&*p!='"'){ putchar(*p); p++; } if(*p)p++; }
        else if(*p==';'){ p++; newline=1; continue; }
        else if(*p==','){ p++; putchar('\t'); newline=1; continue; }
        else { double v=expr(0); printf("%g ",v); }
        skipws();
        if(*p==';'){ p++; newline=0; }
        else if(*p==','){ p++; putchar('\t'); newline=0; }
        else { newline=1; break; }
    }
    if(newline)putchar('\n');
}

/* execute one statement; returns 1 if control flow changed (pc set), 0 normal, -1 end */
static int stmt(int *pc){
    skipws();
    if(*p==0) return 0;
    if(_strnicmp(p,"REM",3)==0){ p+=3; while(*p&&*p!=':')p++; return 0; }
    if(_strnicmp(p,"PRINT",5)==0||*p=='?'){ p+= (*p=='?')?1:5; do_print(); return 0; }
    if(_strnicmp(p,"LET",3)==0){ p+=3; }
    if(_strnicmp(p,"IF",2)==0){
        p+=2; double c=expr(0); skipws();
        if(_strnicmp(p,"THEN",4)==0){ p+=4; skipws();
            if(c!=0){
                if(isdigit((unsigned char)*p)){ char *e; int n=(int)strtol(p,&e,10); p=e; int idx=findline(n); if(idx>=0){*pc=idx;return 1;} return 0; }
                return stmt(pc); }
            else { /* skip to ':' or end */ while(*p&&*p!=':')p++; return 0; }
        }
        return 0;
    }
    if(_strnicmp(p,"GOTO",4)==0){ p+=4; skipws(); char *e; int n=(int)strtol(p,&e,10); p=e; int idx=findline(n); if(idx>=0){*pc=idx;return 1;} return -1; }
    if(_strnicmp(p,"GOSUB",5)==0){ p+=5; skipws(); char *e; int n=(int)strtol(p,&e,10); p=e; int idx=findline(n); if(idx>=0&&ng<256){ gosub[ng++]=*pc+1; *pc=idx; return 1; } return -1; }
    if(_strnicmp(p,"RETURN",6)==0){ p+=6; if(ng>0){ *pc=gosub[--ng]; return 1; } return -1; }
    if(_strnicmp(p,"FOR",3)==0){
        p+=3; skipws(); char name[32]; int i=0; while(isalnum((unsigned char)*p)&&i<31)name[i++]=*p++; name[i]=0;
        skipws(); if(*p=='=')p++; double a=expr(0); skipws();
        double b=0,s=1;
        if(_strnicmp(p,"TO",2)==0){ p+=2; b=expr(0); skipws(); if(_strnicmp(p,"STEP",4)==0){ p+=4; s=expr(0); } }
        if(nf<64){ strncpy(forstk[nf].name,name,31); forstk[nf].limit=b; forstk[nf].step=s; forstk[nf].line=*pc; nf++; }
        *getvar(name)=a; return 0;
    }
    if(_strnicmp(p,"NEXT",4)==0){
        p+=4; skipws(); char name[32]; int i=0; while(isalnum((unsigned char)*p)&&i<31)name[i++]=*p++; name[i]=0;
        int k=nf-1; if(name[0]){ for(k=nf-1;k>=0;k--) if(_stricmp(forstk[k].name,name)==0)break; }
        if(k>=0){ double *v=getvar(forstk[k].name); *v+=forstk[k].step;
            if((forstk[k].step>0&&*v<=forstk[k].limit)||(forstk[k].step<0&&*v>=forstk[k].limit)){ *pc=forstk[k].line; return 1; }
            nf=k; }
        return 0;
    }
    if(_strnicmp(p,"END",3)==0||_strnicmp(p,"STOP",4)==0){ return -1; }
    /* assignment */
    if(isalpha((unsigned char)*p)){
        char name[32]; int i=0; while((isalnum((unsigned char)*p)||*p=='$')&&i<31)name[i++]=*p++; name[i]=0;
        skipws(); if(*p=='='){ p++; double v=expr(0); *getvar(name)=v; return 0; }
    }
    /* unknown: skip to ':' */
    while(*p&&*p!=':')p++;
    return 0;
}

API const char *AlumineLanguage(void){ return "BASIC"; }

API int AlumineRun(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","alb",0,path);
    freopen(path,"w",stdout);
    nl=0; nv=0; ng=0; nf=0;
    const char *q=code;
    while(*q&&nl<MAXLINES){
        while(*q=='\n'||*q=='\r'||*q==' '||*q=='\t')q++;
        if(!*q)break;
        const char *ls=q; while(*q&&*q!='\n'&&*q!='\r')q++;
        int len=(int)(q-ls);
        char tmp[512]; if(len>511)len=511; memcpy(tmp,ls,len); tmp[len]=0;
        char *e; int num=(int)strtol(tmp,&e,10);
        if(e!=tmp){ lines[nl].num=num; strncpy(lines[nl].text,e,511); lines[nl].text[511]=0; nl++; }
    }
    /* sort by line number */
    int i,j; for(i=0;i<nl;i++)for(j=i+1;j<nl;j++)if(lines[j].num<lines[i].num){Line t=lines[i];lines[i]=lines[j];lines[j]=t;}
    int pc=0; int guard=0;
    while(pc>=0&&pc<nl&&guard++<1000000){
        p=lines[pc].text;
        int flow=0;
        for(;;){
            skipws();
            if(*p==0)break;
            int r=stmt(&pc);
            if(r==1){flow=1;break;}
            if(r==-1){flow=2;break;}
            skipws();
            if(*p==':'){p++;continue;}
            break;
        }
        if(flow==2)break;
        if(!flow)pc++;
    }
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return 0;
}
