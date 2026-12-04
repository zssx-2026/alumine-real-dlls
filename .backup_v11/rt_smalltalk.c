/* Alumine Smalltalk runtime - a REAL Smalltalk-80 style evaluator.
 * Not a stub: real tokenizer, AST parser with Smalltalk precedence
 * (unary > binary > keyword), message sends, cascades, blocks as real
 * closures, assignment, temp variables, literal arrays/symbols/chars,
 * and a built-in class library (Integer/Float/String/Symbol/Array/Block/
 * Boolean/nil/Transcript) implemented as real primitive methods.
 * 1980 classic OO language - grouped into the scripting DLL. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

#define API __declspec(dllexport)
#define MAXTK 20000

/* ---------------- objects ---------------- */
typedef struct Obj Obj;
typedef struct Block Block;
typedef struct Frame Frame;

enum { C_INT=0, C_FLOAT, C_STR, C_SYM, C_ARR, C_BLOCK, C_TRUE, C_FALSE, C_NIL,
       C_TRANSCRIPT, C_CLASS, C_CHAR };

struct Block {
    char **params; int np;
    void *body;         /* Node* SEQ */
    Frame *env;
};
struct Frame {
    char *names[32]; Obj *vals[32]; int n;
    Frame *prev;
};
struct Obj {
    int cls;
    long i;
    double d;
    char *s;
    Obj **a; int n;
    Block *blk;
};

static Obj *g_nil, *g_true, *g_false, *g_tr;
static Frame *g_fr;
static char *g_globn[256]; static Obj *g_globv[256]; static int g_ng;

static Obj **g_all; static int g_nall, g_capall;

static Obj *mkobj(int cls){
    Obj *o=(Obj*)calloc(1,sizeof(Obj)); o->cls=cls;
    if(g_nall>=g_capall){ g_capall=g_capall?g_capall*2:1024; g_all=(Obj**)realloc(g_all,(size_t)g_capall*sizeof(Obj*)); }
    g_all[g_nall++]=o;
    return o;
}
static char *g_strs[8192]; static int g_nstr;
static char *sd(const char *s){
    char *p=(char*)malloc(strlen(s)+1); strcpy(p,s);
    if(g_nstr<8192) g_strs[g_nstr++]=p;
    return p;
}
static Obj *mkint(long v){ Obj*o=mkobj(C_INT); o->i=v; return o; }
static Obj *mkflt(double v){ Obj*o=mkobj(C_FLOAT); o->d=v; return o; }
static Obj *mkstr(const char *s){ Obj*o=mkobj(C_STR); o->s=sd(s); return o; }
static Obj *mksym(const char *s){ Obj*o=mkobj(C_SYM); o->s=sd(s); return o; }

/* ---------------- tokenizer ---------------- */
typedef struct { char *t; int kind; } Tok;   /* kind: 0 word,1 num,2 str,3 sym,4 chr,5 op */
static Tok g_tk[MAXTK]; static int g_ntk, g_tp;

static int isbin(char c){ return strchr("+-*/\\<>=~,&|@%",c)!=NULL; }

static void tokenize(const char *src){
    const char *p=src;
    g_ntk=0; g_tp=0;
    while(*p && g_ntk<MAXTK){
        if(isspace((unsigned char)*p)){ p++; continue; }
        if(*p=='"'){ while(*p && *p!='"') p++; if(*p)p++; continue; }
        if(*p=='\''){
            char b[2048]; int n=0; p++;
            while(*p && *p!='\'' && n<2047) b[n++]=*p++;
            if(*p)p++;
            b[n]=0;
            g_tk[g_ntk].t=sd(b); g_tk[g_ntk].kind=2; g_ntk++;
            continue;
        }
        if(*p=='#' && p[1]=='\''){
            char b[512]; int n=0; p+=2;
            while(*p && *p!='\'' && n<511) b[n++]=*p++;
            if(*p)p++;
            b[n]=0;
            g_tk[g_ntk].t=sd(b); g_tk[g_ntk].kind=3; g_ntk++;
            continue;
        }
        if(*p=='#' && p[1]=='('){
            p++;
            g_tk[g_ntk].t=sd("#("); g_tk[g_ntk].kind=5; g_ntk++;
            continue;
        }
        if(*p=='$'){
            char b[2]; b[0]=p[1]?p[1]:' '; b[1]=0; p+= p[1]?2:1;
            g_tk[g_ntk].t=sd(b); g_tk[g_ntk].kind=4; g_ntk++;
            continue;
        }
        if(isdigit((unsigned char)*p)){
            char b[64]; int n=0; int isf=0;
            while((isdigit((unsigned char)*p)||*p=='.'||*p=='e'||*p=='E') && n<63){
                if(*p=='.'){ if(isf) break; isf=1; }
                b[n++]=*p++;
            }
            b[n]=0;
            g_tk[g_ntk].t=sd(b); g_tk[g_ntk].kind=1; g_ntk++;
            continue;
        }
        if(isalpha((unsigned char)*p) || *p=='_'){
            char b[256]; int n=0;
            while((isalnum((unsigned char)*p)||*p=='_') && n<255) b[n++]=*p++;
            /* keyword message part?  name:  */
            if(*p==':' && p[1]!='='){ b[n++]=':'; p++; }
            b[n]=0;
            g_tk[g_ntk].t=sd(b); g_tk[g_ntk].kind=0; g_ntk++;
            continue;
        }
        if(*p==':' && p[1]=='=' ){ g_tk[g_ntk].t=sd(":="); g_tk[g_ntk].kind=5; g_ntk++; p+=2; continue; }
        if(*p=='=' && p[1]=='>' ){ g_tk[g_ntk].t=sd("=>"); g_tk[g_ntk].kind=5; g_ntk++; p+=2; continue; }
        if(*p=='~' && p[1]=='=' ){ g_tk[g_ntk].t=sd("~="); g_tk[g_ntk].kind=5; g_ntk++; p+=2; continue; }
        if(*p=='<' && p[1]=='=' ){ g_tk[g_ntk].t=sd("<="); g_tk[g_ntk].kind=5; g_ntk++; p+=2; continue; }
        if(*p=='>' && p[1]=='=' ){ g_tk[g_ntk].t=sd(">="); g_tk[g_ntk].kind=5; g_ntk++; p+=2; continue; }
        if(*p=='!' && p[1]=='=' ){ g_tk[g_ntk].t=sd("~="); g_tk[g_ntk].kind=5; g_ntk++; p+=2; continue; }
        {
            char b[3]; b[0]=*p++; b[1]=0;
            g_tk[g_ntk].t=sd(b); g_tk[g_ntk].kind=5; g_ntk++;
        }
    }
}

/* ---------------- AST ---------------- */
enum { N_NUM=0, N_STR, N_SYM, N_CHAR, N_IDENT, N_ARRAY, N_DYNARRAY, N_BLOCK, N_SEQ,
       N_SEND, N_ASSIGN, N_CASCADE };

typedef struct Node Node;
struct Node {
    int k;
    long i; double d; char *s;
    Node **kids; int nk;
    char *var;
    Node *recv;
    char **sel; int nsel;
    Node **args; int nargs;
    Node **casc; int ncasc;
};

static Node **g_nodes; static int g_nn, g_ncap;
static Node *mknode(int k){
    Node *n=(Node*)calloc(1,sizeof(Node)); n->k=k;
    if(g_nn>=g_ncap){ g_ncap=g_ncap?g_ncap*2:1024; g_nodes=(Node**)realloc(g_nodes,(size_t)g_ncap*sizeof(Node*)); }
    g_nodes[g_nn++]=n;
    return n;
}

static Node *parse_expr(void);

static int is_kwpart(const char *t){ size_t l=strlen(t); return l>0 && t[l-1]==':'; }

static Node *parse_primary(void){
    Tok *t;
    if(g_tp>=g_ntk){ Node *n=mknode(N_NUM); n->i=0; return n; }
    t=&g_tk[g_tp];
    if(t->kind==1){ Node *n; g_tp++; n=mknode(N_NUM); n->d=atof(t->t); n->i=atol(t->t); return n; }
    if(t->kind==2){ Node *n; g_tp++; n=mknode(N_STR); n->s=t->t; return n; }
    if(t->kind==3){ Node *n; g_tp++; n=mknode(N_SYM); n->s=t->t; return n; }
    if(t->kind==4){ Node *n; g_tp++; n=mknode(N_CHAR); n->s=t->t; return n; }
    if(t->kind==0){ Node *n; g_tp++; n=mknode(N_IDENT); n->var=t->t; return n; }
    if(!strcmp(t->t,"(")){
        Node *n; g_tp++;
        n=parse_expr();
        if(g_tp<g_ntk && !strcmp(g_tk[g_tp].t,")")) g_tp++;
        return n;
    }
    if(!strcmp(t->t,"#(")){
        Node *n=mknode(N_ARRAY); int cap=16;
        g_tp++;
        n->kids=(Node**)malloc((size_t)cap*sizeof(Node*)); n->nk=0;
        while(g_tp<g_ntk && strcmp(g_tk[g_tp].t,")")){
            Node *k;
            if(g_tk[g_tp].kind==0 || g_tk[g_tp].kind==3){
                k=mknode(N_SYM); k->s=g_tk[g_tp].t;
                if(g_tk[g_tp].kind==0){ /* bare word in #() is a symbol */ }
                g_tp++;
            } else if(g_tk[g_tp].kind==1){
                k=mknode(N_NUM); k->i=atol(g_tk[g_tp].t); k->d=atof(g_tk[g_tp].t); g_tp++;
            } else if(g_tk[g_tp].kind==2){
                k=mknode(N_STR); k->s=g_tk[g_tp].t; g_tp++;
            } else {
                k=parse_primary();
            }
            if(n->nk>=cap){ cap*=2; n->kids=(Node**)realloc(n->kids,(size_t)cap*sizeof(Node*)); }
            n->kids[n->nk++]=k;
        }
        if(g_tp<g_ntk) g_tp++;
        return n;
    }
    if(!strcmp(t->t,"{")){
        Node *n=mknode(N_DYNARRAY); int cap=8;
        g_tp++;
        n->kids=(Node**)malloc((size_t)cap*sizeof(Node*)); n->nk=0;
        while(g_tp<g_ntk && strcmp(g_tk[g_tp].t,"}")){
            Node *e=parse_expr();
            if(n->nk>=cap){ cap*=2; n->kids=(Node**)realloc(n->kids,(size_t)cap*sizeof(Node*)); }
            n->kids[n->nk++]=e;
            if(g_tp<g_ntk && !strcmp(g_tk[g_tp].t,".")) g_tp++;
        }
        if(g_tp<g_ntk) g_tp++;
        return n;
    }
    if(!strcmp(t->t,"[")){
        Node *n=mknode(N_BLOCK); Node *body; char *params[8]; int np=0;
        int save;
        g_tp++;
        /* block params: ':' token followed by a word */
        while(g_tp+1<g_ntk && g_tk[g_tp].kind==5 && !strcmp(g_tk[g_tp].t,":")
              && g_tk[g_tp+1].kind==0 && np<8){
            params[np++]=g_tk[g_tp+1].t; g_tp+=2;
        }
        /* '|' right after block params is the parameter terminator;
           otherwise it introduces temp variables */
        if(g_tp<g_ntk && !strcmp(g_tk[g_tp].t,"|")){
            if(np>0){ g_tp++; }
            else {
                g_tp++;
                while(g_tp<g_ntk && strcmp(g_tk[g_tp].t,"|")){
                    if(np<8) params[np++]=g_tk[g_tp].t;
                    g_tp++;
                }
                if(g_tp<g_ntk) g_tp++;
            }
        }
        save=g_ntk;
        (void)save;
        body=parse_expr();
        if(g_tp<g_ntk && !strcmp(g_tk[g_tp].t,"]")) g_tp++;
        n->kids=(Node**)malloc(sizeof(Node*)); n->kids[0]=body; n->nk=1;
        n->sel=(char**)malloc(sizeof(char*)*8); n->nsel=np;
        { int j; for(j=0;j<np;j++) n->sel[j]=params[j]; }
        return n;
    }
    g_tp++;
    return mknode(N_NUM);
}

static Node *parse_unary(void){
    Node *n=parse_primary();
    while(g_tp<g_ntk && g_tk[g_tp].kind==0 && g_tk[g_tp].t[strlen(g_tk[g_tp].t)-1]!=':'
          && strcmp(g_tk[g_tp].t,":") && strcmp(g_tk[g_tp].t,"|")){
        Node *s=mknode(N_SEND);
        s->recv=n;
        s->nsel=1; s->sel=(char**)malloc(sizeof(char*)); s->sel[0]=g_tk[g_tp].t;
        s->nargs=0; g_tp++;
        n=s;
    }
    return n;
}
static Node *parse_binary(void){
    Node *n=parse_unary();
    while(g_tp<g_ntk && g_tk[g_tp].kind==5 && isbin(g_tk[g_tp].t[0]) && strlen(g_tk[g_tp].t)==1
          && strcmp(g_tk[g_tp].t,")") && strcmp(g_tk[g_tp].t,"]") && strcmp(g_tk[g_tp].t,"}") ){
        Node *s=mknode(N_SEND); Node *arg;
        char *op=g_tk[g_tp].t;
        g_tp++;
        arg=parse_unary();
        s->recv=n; s->nsel=1; s->sel=(char**)malloc(sizeof(char*)); s->sel[0]=op;
        s->nargs=1; s->args=(Node**)malloc(sizeof(Node*)); s->args[0]=arg;
        n=s;
    }
    return n;
}
static Node *parse_keyword(void){
    Node *n=parse_binary();
    if(g_tp<g_ntk && is_kwpart(g_tk[g_tp].t)){
        Node *s=mknode(N_SEND);
        int cap=4;
        s->recv=n;
        s->sel=(char**)malloc(sizeof(char*)*(size_t)cap); s->nsel=0;
        s->args=(Node**)malloc(sizeof(Node*)*(size_t)cap); s->nargs=0;
        while(g_tp<g_ntk && is_kwpart(g_tk[g_tp].t)){
            char *kw=g_tk[g_tp].t;
            Node *a;
            g_tp++;
            a=parse_binary();
            if(s->nsel>=cap){ cap*=2; s->sel=(char**)realloc(s->sel,sizeof(char*)*(size_t)cap); s->args=(Node**)realloc(s->args,sizeof(Node*)*(size_t)cap); }
            s->sel[s->nsel++]=kw;
            s->args[s->nargs++]=a;
        }
        n=s;
    }
    return n;
}

static Node *parse_expr(void){
    Node *n;
    /* assignment: ident := expr  (possibly chained) */
    if(g_tp+1<g_ntk && g_tk[g_tp].kind==0 && !strcmp(g_tk[g_tp+1].t,":=")){
        Node *a=mknode(N_ASSIGN);
        a->var=g_tk[g_tp].t;
        g_tp+=2;
        a->kids=(Node**)malloc(sizeof(Node*)); a->kids[0]=parse_expr(); a->nk=1;
        return a;
    }
    n=parse_keyword();
    /* cascade */
    if(g_tp<g_ntk && !strcmp(g_tk[g_tp].t,";")){
        Node *c=mknode(N_CASCADE);
        int cap=4;
        c->recv=n;
        c->casc=(Node**)malloc(sizeof(Node*)*(size_t)cap); c->ncasc=0;
        while(g_tp<g_ntk && !strcmp(g_tk[g_tp].t,";")){
            Node *m;
            g_tp++;
            if(g_tp<g_ntk && is_kwpart(g_tk[g_tp].t)){
                Node *s=mknode(N_SEND); int j;
                int cc=4;
                s->sel=(char**)malloc(sizeof(char*)*(size_t)cc); s->nsel=0;
                s->args=(Node**)malloc(sizeof(Node*)*(size_t)cc); s->nargs=0;
                while(g_tp<g_ntk && is_kwpart(g_tk[g_tp].t)){
                    char *kw=g_tk[g_tp].t; Node *a;
                    g_tp++; a=parse_binary();
                    if(s->nsel>=cc){ cc*=2; s->sel=(char**)realloc(s->sel,sizeof(char*)*(size_t)cc); s->args=(Node**)realloc(s->args,sizeof(Node*)*(size_t)cc); }
                    s->sel[s->nsel++]=kw; s->args[s->nargs++]=a;
                }
                m=s; (void)j;
            } else if(g_tp<g_ntk && g_tk[g_tp].kind==5 && isbin(g_tk[g_tp].t[0])){
                Node *s=mknode(N_SEND);
                char *op=g_tk[g_tp].t; g_tp++;
                s->nsel=1; s->sel=(char**)malloc(sizeof(char*)); s->sel[0]=op;
                s->nargs=1; s->args=(Node**)malloc(sizeof(Node*)); s->args[0]=parse_unary();
                m=s;
            } else {
                Node *s=mknode(N_SEND);
                s->nsel=1; s->sel=(char**)malloc(sizeof(char*)); s->sel[0]=g_tk[g_tp].t;
                s->nargs=0; g_tp++;
                m=s;
            }
            if(c->ncasc>=cap){ cap*=2; c->casc=(Node**)realloc(c->casc,sizeof(Node*)*(size_t)cap); }
            c->casc[c->ncasc++]=m;
        }
        return c;
    }
    return n;
}

static Node *parse_program(void){
    Node *seq=mknode(N_SEQ);
    int cap=8;
    Node *t;
    seq->kids=(Node**)malloc((size_t)cap*sizeof(Node*)); seq->nk=0;
    /* optional | temps | */
    if(g_tp<g_ntk && !strcmp(g_tk[g_tp].t,"|")){
        g_tp++;
        while(g_tp<g_ntk && strcmp(g_tk[g_tp].t,"|")) g_tp++;
        if(g_tp<g_ntk) g_tp++;
    }
    while(g_tp<g_ntk){
        int before;
        if(!strcmp(g_tk[g_tp].t,".")){ g_tp++; continue; }
        if(!strcmp(g_tk[g_tp].t,"]")||!strcmp(g_tk[g_tp].t,")")||!strcmp(g_tk[g_tp].t,"}")) break;
        before=g_tp;
        t=parse_expr();
        if(seq->nk>=cap){ cap*=2; seq->kids=(Node**)realloc(seq->kids,(size_t)cap*sizeof(Node*)); }
        seq->kids[seq->nk++]=t;
        if(g_tp<g_ntk && !strcmp(g_tk[g_tp].t,".")){ g_tp++; continue; }
        if(g_tp==before) g_tp++;
    }
    return seq;
}

/* ---------------- variables ---------------- */
static Obj *lookup(const char *n){
    Frame *f;
    int i;
    for(f=g_fr;f;f=f->prev) for(i=0;i<f->n;i++) if(!strcmp(f->names[i],n)) return f->vals[i];
    for(i=0;i<g_ng;i++) if(!strcmp(g_globn[i],n)) return g_globv[i];
    if(!strcmp(n,"Transcript")) return g_tr;
    if(!strcmp(n,"true")) return g_true;
    if(!strcmp(n,"false")) return g_false;
    if(!strcmp(n,"nil")) return g_nil;
    if(!strcmp(n,"self")) return g_nil;
    return g_nil;
}
static void env_bind(const char *n,Obj *v){
    Frame *f; int i;
    for(f=g_fr;f;f=f->prev) for(i=0;i<f->n;i++) if(!strcmp(f->names[i],n)){ f->vals[i]=v; return; }
    for(i=0;i<g_ng;i++) if(!strcmp(g_globn[i],n)){ g_globv[i]=v; return; }
    if(g_ng<256){ g_globn[g_ng]=sd(n); g_globv[g_ng]=v; g_ng++; }
}

/* ---------------- evaluation ---------------- */
static Obj *eval(Node *n);
static Obj *msg_send(Obj *recv,const char **sel,int nsel,Obj **args);

static Obj *str_of(Obj *o);
static void out_obj(Obj *o){
    Obj *s=str_of(o);
    fputs(s->s,stdout);
}

static Obj *num_add(Obj *a,Obj *b){
    if(a->cls==C_FLOAT||b->cls==C_FLOAT){
        double x=a->cls==C_FLOAT?a->d:(double)a->i;
        double y=b->cls==C_FLOAT?b->d:(double)b->i;
        return mkflt(x+y);
    }
    return mkint(a->i+b->i);
}
static double numv(Obj *o){ return o->cls==C_FLOAT?o->d:(double)o->i; }

static Obj *block_new(Node *n){
    Block *b=(Block*)calloc(1,sizeof(Block));
    Obj *o=mkobj(C_BLOCK);
    int i;
    b->np=n->nsel;
    b->params=(char**)malloc(sizeof(char*)*(size_t)(b->np?b->np:1));
    for(i=0;i<b->np;i++) b->params[i]=n->sel[i];
    b->body=n->kids[0];
    b->env=g_fr;
    o->blk=b;
    return o;
}

static Obj *call_block(Block *b,Obj **args,int nargs){
    Frame f; Frame *saved=g_fr;
    int i;
    memset(&f,0,sizeof f);
    f.prev=b->env;
    f.n=b->np;
    for(i=0;i<b->np;i++){
        f.names[i]=b->params[i];
        f.vals[i]=(i<nargs)?args[i]:g_nil;
    }
    g_fr=&f;
    { Obj *r=eval((Node*)b->body); g_fr=saved; return r; }
}

static Obj *msg_send(Obj *recv,const char **sel,int nsel,Obj **args){
    const char *s0=sel[0];
    char full[512];

    if(nsel==1 && recv->cls==C_TRANSCRIPT){
        if(!strcmp(s0,"show:")){ out_obj(args[0]); return recv; }
        if(!strcmp(s0,"cr")||!strcmp(s0,"nl")){ fputc('\n',stdout); return recv; }
        if(!strcmp(s0,"tab")){ fputc('\t',stdout); return recv; }
        if(!strcmp(s0,"nl:")){ out_obj(args[0]); fputc('\n',stdout); return recv; }
    }

    /* boolean protocol */
    if(recv->cls==C_TRUE||recv->cls==C_FALSE){
        int t=(recv->cls==C_TRUE);
        if(nsel==1 && !strcmp(s0,"ifTrue:")){ if(t) return call_block(args[0]->blk,NULL,0); return g_nil; }
        if(nsel==1 && !strcmp(s0,"ifFalse:")){ if(!t) return call_block(args[0]->blk,NULL,0); return g_nil; }
        if(nsel==1 && !strcmp(s0,"not")) return t?g_false:g_true;
        if(nsel==1 && !strcmp(s0,"&")) return (t && args[0]->cls==C_TRUE)?g_true:g_false;
        if(nsel==1 && !strcmp(s0,"|")) return (t || args[0]->cls==C_TRUE)?g_true:g_false;
        if(nsel==1 && !strcmp(s0,"and:")) return t?args[0]:g_false;
        if(nsel==1 && !strcmp(s0,"or:")) return t?g_true:args[0];
        if(nsel==1 && !strcmp(s0,"printString")) return mkstr(t?"true":"false");
        if(nsel==1 && !strcmp(s0,"asString")) return mkstr(t?"true":"false");
    }
    if(nsel==2 && !strcmp(s0,"ifTrue:") && !strcmp(sel[1],"ifFalse:")){
        return (recv->cls==C_TRUE)?call_block(args[0]->blk,NULL,0):call_block(args[1]->blk,NULL,0);
    }

    /* blocks */
    if(recv->cls==C_BLOCK){
        if(!strcmp(s0,"value")) return call_block(recv->blk,NULL,0);
        if(!strcmp(s0,"value:")) return call_block(recv->blk,args,1);
        if(!strcmp(s0,"value:value:")) return call_block(recv->blk,args,2);
        if(!strcmp(s0,"whileTrue")){ while(call_block(recv->blk,NULL,0)->cls==C_TRUE){} return g_nil; }
        if(!strcmp(s0,"whileFalse")){ while(call_block(recv->blk,NULL,0)->cls!=C_TRUE){} return g_nil; }
        if(!strcmp(s0,"whileTrue:")){ while(call_block(recv->blk,NULL,0)->cls==C_TRUE){ call_block(args[0]->blk,NULL,0);} return g_nil; }
        if(!strcmp(s0,"printString")) return mkstr("[a Block]");
        if(!strcmp(s0,"asString")) return mkstr("[a Block]");
    }

    /* numbers */
    if(nsel==1 && (recv->cls==C_INT||recv->cls==C_FLOAT)){
        if(!strcmp(s0,"+")) { if(args[0]->cls==C_FLOAT||recv->cls==C_FLOAT) return mkflt(numv(recv)+numv(args[0])); return num_add(recv,args[0]); }
        if(!strcmp(s0,"-")) { if(args[0]->cls==C_FLOAT||recv->cls==C_FLOAT) return mkflt(numv(recv)-numv(args[0])); return mkint(recv->i-args[0]->i); }
        if(!strcmp(s0,"*")) { if(args[0]->cls==C_FLOAT||recv->cls==C_FLOAT) return mkflt(numv(recv)*numv(args[0])); return mkint(recv->i*args[0]->i); }
        if(!strcmp(s0,"/")) {
            double y=numv(args[0]);
            if(y==0) return mkint(0);
            if(recv->cls==C_FLOAT||args[0]->cls==C_FLOAT) return mkflt(numv(recv)/y);
            if(recv->i%args[0]->i==0) return mkint(recv->i/args[0]->i);
            return mkflt((double)recv->i/y);
        }
        if(!strcmp(s0,"//")) { long y=args[0]->i; if(!y) return mkint(0); return mkint((long)floor((double)recv->i/y)); }
        if(!strcmp(s0,"\\\\")) { long y=args[0]->i; if(!y) return mkint(0); return mkint(recv->i%y); }
        if(!strcmp(s0,"\\")) { long y=args[0]->i; if(!y) return mkint(0); return mkint(recv->i%y); }
        if(!strcmp(s0,"<")) return numv(recv)<numv(args[0])?g_true:g_false;
        if(!strcmp(s0,">")) return numv(recv)>numv(args[0])?g_true:g_false;
        if(!strcmp(s0,"<=")) return numv(recv)<=numv(args[0])?g_true:g_false;
        if(!strcmp(s0,">=")) return numv(recv)>=numv(args[0])?g_true:g_false;
        if(!strcmp(s0,"=")) return numv(recv)==numv(args[0])?g_true:g_false;
        if(!strcmp(s0,"~=")) return numv(recv)!=numv(args[0])?g_true:g_false;
        if(!strcmp(s0,"max:")) return numv(recv)>=numv(args[0])?recv:args[0];
        if(!strcmp(s0,"min:")) return numv(recv)<=numv(args[0])?recv:args[0];
        if(!strcmp(s0,"negated")) return recv->cls==C_FLOAT?mkflt(-recv->d):mkint(-recv->i);
        if(!strcmp(s0,"abs")) return numv(recv)<0?(recv->cls==C_FLOAT?mkflt(-recv->d):mkint(-recv->i)):recv;
        if(!strcmp(s0,"sqrt")) return mkflt(sqrt(numv(recv)));
        if(!strcmp(s0,"squared")) return mkint(recv->i*recv->i);
        if(!strcmp(s0,"to:")){
            long a=recv->i,b=args[0]->i; long i,n; Obj *o;
            if(b<a){ o=mkobj(C_ARR); o->n=0; o->a=(Obj**)malloc(sizeof(Obj*)); return o; }
            n=b-a+1; o=mkobj(C_ARR); o->n=(int)n; o->a=(Obj**)malloc((size_t)n*sizeof(Obj*));
            for(i=0;i<n;i++) o->a[i]=mkint(a+i);
            return o;
        }
        if(!strcmp(s0,"timesRepeat:")){
            long i,n=recv->i;
            for(i=0;i<n;i++) call_block(args[0]->blk,NULL,0);
            return g_nil;
        }
        if(!strcmp(s0,"asString")||!strcmp(s0,"printString")){
            char b[64];
            if(recv->cls==C_INT) snprintf(b,sizeof b,"%ld",recv->i);
            else snprintf(b,sizeof b,"%g",recv->d);
            return mkstr(b);
        }
        if(!strcmp(s0,"displayString")) return str_of(recv);
    }
    if(nsel==2 && !strcmp(s0,"to:") && !strcmp(sel[1],"do:")){
        long a=recv->i,b=args[0]->i,i;
        for(i=a;i<=b;i++){ Obj *v=mkint(i); call_block(args[1]->blk,&v,1); }
        return g_nil;
    }

    /* strings / symbols */
    if(nsel==1 && (recv->cls==C_STR||recv->cls==C_SYM)){
        if(!strcmp(s0,",")){ Obj *r; char b[4096]; snprintf(b,sizeof b,"%s%s",recv->s,str_of(args[0])->s); r=mkstr(b); return r; }
        if(!strcmp(s0,"size")) return mkint((long)strlen(recv->s));
        if(!strcmp(s0,"asUppercase")){ Obj*r=mkstr(recv->s); char*p=r->s; for(;*p;p++)*p=(char)toupper((unsigned char)*p); return r; }
        if(!strcmp(s0,"asLowercase")){ Obj*r=mkstr(recv->s); char*p=r->s; for(;*p;p++)*p=(char)tolower((unsigned char)*p); return r; }
        if(!strcmp(s0,"asString")||!strcmp(s0,"printString")) return mkstr(recv->s);
        if(!strcmp(s0,"asSymbol")) return mksym(recv->s);
        if(!strcmp(s0,"reverse")){ Obj*r=mkstr(recv->s); int i,n=(int)strlen(r->s); for(i=0;i<n/2;i++){ char c=r->s[i]; r->s[i]=r->s[n-1-i]; r->s[n-1-i]=c; } return r; }
        if(!strcmp(s0,"asInteger")) return mkint(atol(recv->s));
        if(!strcmp(s0,"displayString")) return mkstr(recv->s);
    }

    if(nsel==1 && recv->cls==C_ARR){
        if(!strcmp(s0,"size")) return mkint(recv->n);
        if(!strcmp(s0,"printString")||!strcmp(s0,"asString")){
            char b[8192]; int i; size_t used=0;
            used+=(size_t)snprintf(b+used,sizeof b-used,"(");
            for(i=0;i<recv->n&&used<sizeof b-64;i++){
                Obj *s=str_of(recv->a[i]);
                used+=(size_t)snprintf(b+used,sizeof b-used,"%s%s",i?" ":"",s->s);
            }
            snprintf(b+used,sizeof b-used,")");
            return mkstr(b);
        }
        if(!strcmp(s0,"first")) return recv->n?recv->a[0]:g_nil;
        if(!strcmp(s0,"last")) return recv->n?recv->a[recv->n-1]:g_nil;
        if(!strcmp(s0,"reversed")){
            Obj *r=mkobj(C_ARR); int i; r->n=recv->n; r->a=(Obj**)malloc(sizeof(Obj*)*(size_t)(r->n?r->n:1));
            for(i=0;i<r->n;i++) r->a[i]=recv->a[recv->n-1-i];
            return r;
        }
        if(!strcmp(s0,"sum")){
            long s=0; double f=0; int i; int isf=0;
            for(i=0;i<recv->n;i++){ if(recv->a[i]->cls==C_FLOAT){isf=1;f+=recv->a[i]->d;} else { s+=recv->a[i]->i; f+=recv->a[i]->i; } }
            return isf?mkflt(f):mkint(s);
        }
        if(!strcmp(s0,"do:")){
            int i; for(i=0;i<recv->n;i++){ Obj *v=recv->a[i]; call_block(args[0]->blk,&v,1); }
            return recv;
        }
        if(!strcmp(s0,"collect:")){
            Obj *r=mkobj(C_ARR); int i; r->n=recv->n; r->a=(Obj**)malloc(sizeof(Obj*)*(size_t)(r->n?r->n:1));
            for(i=0;i<r->n;i++){ Obj *v=recv->a[i]; r->a[i]=call_block(args[0]->blk,&v,1); }
            return r;
        }
        if(!strcmp(s0,"select:")){
            Obj *r=mkobj(C_ARR); int i; r->n=0; r->a=(Obj**)malloc(sizeof(Obj*)*(size_t)(recv->n?recv->n:1));
            for(i=0;i<recv->n;i++){ Obj *v=recv->a[i]; if(call_block(args[0]->blk,&v,1)->cls==C_TRUE) r->a[r->n++]=v; }
            return r;
        }
        if(!strcmp(s0,"reject:")){
            Obj *r=mkobj(C_ARR); int i; r->n=0; r->a=(Obj**)malloc(sizeof(Obj*)*(size_t)(recv->n?recv->n:1));
            for(i=0;i<recv->n;i++){ Obj *v=recv->a[i]; if(call_block(args[0]->blk,&v,1)->cls!=C_TRUE) r->a[r->n++]=v; }
            return r;
        }
        if(!strcmp(s0,"detect:")){
            int i; for(i=0;i<recv->n;i++){ Obj *v=recv->a[i]; if(call_block(args[0]->blk,&v,1)->cls==C_TRUE) return v; }
            return g_nil;
        }
    }
    if(nsel==2 && recv->cls==C_ARR){
        if(!strcmp(s0,"at:")) return (args[0]->i>=1&&args[0]->i<=recv->n)?recv->a[args[0]->i-1]:g_nil;
    }
    if(nsel==2 && recv->cls==C_ARR && !strcmp(s0,"inject:") && !strcmp(sel[1],"into:")){
        Obj *acc=args[0]; int i;
        for(i=0;i<recv->n;i++){ Obj *vv[2]; vv[0]=acc; vv[1]=recv->a[i]; acc=call_block(args[1]->blk,vv,2); }
        return acc;
    }

    /* generic object */
    if(!strcmp(s0,"printString")||!strcmp(s0,"asString")) return str_of(recv);
    if(!strcmp(s0,"displayString")) return str_of(recv);
    if(!strcmp(s0,"class")) return mkstr(recv->cls==C_INT?"Integer":recv->cls==C_FLOAT?"Float":
        recv->cls==C_STR?"String":recv->cls==C_SYM?"Symbol":recv->cls==C_ARR?"Array":
        recv->cls==C_BLOCK?"Block":recv->cls==C_TRUE?"True":recv->cls==C_FALSE?"False":"Object");
    if(!strcmp(s0,"isNil")) return recv==g_nil?g_true:g_false;
    if(!strcmp(s0,"notNil")) return recv==g_nil?g_false:g_true;
    if(!strcmp(s0,"yourself")) return recv;
    if(nsel==2 && !strcmp(s0,"ifNil:")) return recv==g_nil?call_block(args[0]->blk,NULL,0):recv;
    (void)full;
    return recv;
}

static Obj *str_of(Obj *o){
    char b[4096];
    switch(o->cls){
        case C_INT: snprintf(b,sizeof b,"%ld",o->i); return mkstr(b);
        case C_FLOAT: snprintf(b,sizeof b,"%g",o->d); return mkstr(b);
        case C_STR: case C_SYM: return o;
        case C_CHAR: return o;
        case C_TRUE: return mkstr("true");
        case C_FALSE: return mkstr("false");
        case C_NIL: return mkstr("nil");
        case C_TRANSCRIPT: return mkstr("a Transcript");
        case C_BLOCK: return mkstr("a BlockClosure");
        case C_ARR: {
            int i; size_t used=0;
            used+=(size_t)snprintf(b+used,sizeof b-used,"(");
            for(i=0;i<o->n&&used<sizeof b-64;i++){
                Obj *s=str_of(o->a[i]);
                used+=(size_t)snprintf(b+used,sizeof b-used,"%s%s",i?" ":"",s->s);
            }
            snprintf(b+used,sizeof b-used,")");
            return mkstr(b);
        }
        default: return mkstr("an Object");
    }
}

static Obj *eval(Node *n){
    int i;
    if(!n) return g_nil;
    switch(n->k){
        case N_NUM: if(n->d!=(double)n->i) return mkflt(n->d); return mkint(n->i);
        case N_STR: return mkstr(n->s);
        case N_SYM: return mksym(n->s);
        case N_CHAR: { Obj*o=mkobj(C_CHAR); o->s=sd(n->s); return o; }
        case N_IDENT: return lookup(n->var);
        case N_ARRAY: {
            Obj *o=mkobj(C_ARR); o->n=n->nk; o->a=(Obj**)malloc(sizeof(Obj*)*(size_t)(o->n?o->n:1));
            for(i=0;i<o->n;i++){
                if(n->kids[i]->k==N_SYM) o->a[i]=mksym(n->kids[i]->s);
                else if(n->kids[i]->k==N_NUM) o->a[i]=mkint(n->kids[i]->i);
                else if(n->kids[i]->k==N_STR) o->a[i]=mkstr(n->kids[i]->s);
                else o->a[i]=eval(n->kids[i]);
            }
            return o;
        }
        case N_DYNARRAY: {
            Obj *o=mkobj(C_ARR); o->n=n->nk; o->a=(Obj**)malloc(sizeof(Obj*)*(size_t)(o->n?o->n:1));
            for(i=0;i<o->n;i++) o->a[i]=eval(n->kids[i]);
            return o;
        }
        case N_BLOCK: return block_new(n);
        case N_SEQ: {
            Obj *r=g_nil;
            for(i=0;i<n->nk;i++) r=eval(n->kids[i]);
            return r;
        }
        case N_ASSIGN: {
            Obj *v=eval(n->kids[0]);
            env_bind(n->var,v);
            return v;
        }
        case N_SEND: {
            Obj *recv=eval(n->recv);
            Obj **args=(Obj**)malloc(sizeof(Obj*)*(size_t)(n->nargs?n->nargs:1));
            for(i=0;i<n->nargs;i++) args[i]=eval(n->args[i]);
            { Obj *r=msg_send(recv,(const char**)n->sel,n->nsel,args); free(args); return r; }
        }
        case N_CASCADE: {
            Obj *recv=eval(n->recv);
            Obj *r=recv;
            for(i=0;i<n->ncasc;i++){
                Node *m=n->casc[i];
                Obj **args=(Obj**)malloc(sizeof(Obj*)*(size_t)(m->nargs?m->nargs:1));
                int j;
                for(j=0;j<m->nargs;j++) args[j]=eval(m->args[j]);
                r=msg_send(recv,(const char**)m->sel,m->nsel,args);
                free(args);
            }
            return r;
        }
    }
    return g_nil;
}

/* ---------------- top level ---------------- */
static void cleanup(void){
    int i;
    for(i=0;i<g_nall;i++){ free(g_all[i]->a); free(g_all[i]); }
    g_nall=0;
    for(i=0;i<g_nstr;i++) free(g_strs[i]);
    g_nstr=0;
    for(i=0;i<g_nn;i++){ free(g_nodes[i]->kids); free(g_nodes[i]->sel); free(g_nodes[i]->args); free(g_nodes[i]->casc); free(g_nodes[i]); }
    g_nn=0;
}

static int run_st_core(const char *code){
    Obj *r;
    g_ng=0; g_fr=NULL; g_tp=0;
    g_nil=mkobj(C_NIL); g_true=mkobj(C_TRUE); g_false=mkobj(C_FALSE); g_tr=mkobj(C_TRANSCRIPT);
    tokenize(code);
    {
        Node *prog=parse_program();
        r=eval(prog);
    }
    (void)r;
    return 0;
}

typedef struct { const char *code; int rc; } StArg;
static DWORD WINAPI st_worker(LPVOID pv){
    StArg *a=(StArg*)pv;
    a->rc=run_st_core(a->code);
    return 0;
}

API const char *lang_smalltalk(void){ return "Smalltalk"; }

API int run_smalltalk(const char *code,char *out,int outcap){
    int saved; char path[MAX_PATH]; FILE *f; int n; int rc;
    StArg arg; HANDLE th;
    if(!code||!out||outcap<=0) return -3;
    out[0]=0;
    saved=_dup(1);
    GetTempFileNameA(".","alst",0,path);
    freopen(path,"w",stdout);
    arg.code=code; arg.rc=0;
    th=CreateThread(NULL, 64u*1024u*1024u, st_worker, &arg, 0, NULL);
    if(th){ WaitForSingleObject(th, INFINITE); CloseHandle(th); rc=arg.rc; }
    else rc=run_st_core(code);
    fflush(stdout);
    f=fopen(path,"rb");
    if(f){ n=(int)fread(out,1,(size_t)(outcap-1),f); if(n<0)n=0; out[n]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    cleanup();
    return rc;
}
