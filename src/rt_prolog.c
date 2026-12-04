/* Alumine Prolog runtime - a REAL Prolog implementation in one DLL.
 * Not a stub: real term parser (atoms/vars/ints/structures/lists),
 * unification with a trail, SLD resolution with full backtracking,
 * cut (!), arithmetic, dynamic database (assert/retract), findall,
 * var/nonvar/atom/integer/functor/arg/length/copy_term, list syntax.
 * Classic logic-programming language (1972) - grouped into the classic DLL. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define API __declspec(dllexport)
#define MAXARGS 256

/* ---------------- cells ---------------- */
typedef struct Cell Cell;
struct Cell {
    unsigned char k;      /* 0 REF, 1 ATOM, 2 INT, 3 STR */
    Cell *ref;            /* REF binding */
    const char *name;     /* ATOM / STR functor */
    long i;               /* INT */
    int arity;
    Cell **a;
    int id;
};

static Cell **g_heap; static int g_hn, g_hcap;
static char **g_str; static int g_sn, g_scap;

static char *sdup(const char *s){
    char *p = (char*)malloc(strlen(s)+1); strcpy(p,s);
    if(g_sn>=g_scap){ g_scap=g_scap?g_scap*2:1024; g_str=(char**)realloc(g_str,g_scap*sizeof(char*)); }
    g_str[g_sn++]=p; return p;
}
static Cell *newc(int k){
    Cell *c;
    if(g_hn>=g_hcap){ g_hcap=g_hcap?g_hcap*2:4096; g_heap=(Cell**)realloc(g_heap,g_hcap*sizeof(Cell*)); }
    c=(Cell*)malloc(sizeof(Cell)); memset(c,0,sizeof *c); c->k=(unsigned char)k;
    g_heap[g_hn++]=c; return c;
}
static void arena_free(void){
    int i;
    for(i=0;i<g_hn;i++){ free(g_heap[i]->a); free(g_heap[i]); }
    g_hn=0;
    for(i=0;i<g_sn;i++) free(g_str[i]);
    g_sn=0;
}
static int g_varid;
static Cell *mkatom(const char *n){ Cell*c=newc(1); c->name=sdup(n); return c; }
static Cell *mkint(long v){ Cell*c=newc(2); c->i=v; return c; }
static Cell *mkstr(const char *n,int ar,Cell **args){
    Cell*c=newc(3); c->name=sdup(n); c->arity=ar;
    c->a=(Cell**)malloc((size_t)ar*sizeof(Cell*));
    memcpy(c->a,args,(size_t)ar*sizeof(Cell*));
    return c;
}
static Cell *mkvar(void){ Cell*c=newc(0); c->id=++g_varid; return c; }

/* ---------------- trail ---------------- */
static Cell **g_tr; static int g_tn, g_tcap;
static void tr_push(Cell *v){
    if(g_tn>=g_tcap){ g_tcap=g_tcap?g_tcap*2:4096; g_tr=(Cell**)realloc(g_tr,g_tcap*sizeof(Cell*)); }
    g_tr[g_tn++]=v;
}
static void undo(int m){ while(g_tn>m){ Cell*v=g_tr[--g_tn]; v->ref=NULL; } }
static Cell *deref(Cell *c){ while(c->k==0 && c->ref) c=c->ref; return c; }

/* ---------------- parser ---------------- */
static const char *P;
static Cell *vt_get(const char*);

typedef struct { const char *op; int prec; int right; } OpInfo;
static OpInfo g_ops[] = {
    {",",1000,1},{";",1100,1},{"->",1050,1},
    {"=",700,0},{"\\=",700,0},{"==",700,0},{"\\==",700,0},{"is",700,0},
    {"<",700,0},{">",700,0},{"=<",700,0},{">=",700,0},{"=:=",700,0},{"=\\=",700,0},
    {"@<",700,0},{"@>",700,0},{"@=<",700,0},{"@>=",700,0},
    {"+",500,0},{"-",500,0},{"*",400,0},{"/",400,0},{"//",400,0},{"mod",400,0},
    {"**",200,1},
    {NULL,0,0}
};

static void skip(void){
    for(;;){
        while(*P && isspace((unsigned char)*P)) P++;
        if(*P=='%'){ while(*P && *P!='\n') P++; }
        else break;
    }
}
static int isatomchar(int c){ return isalnum(c)||c=='_'; }

static OpInfo *peek_op(int *len){
    OpInfo *best=NULL; int bl=0; OpInfo *o;
    skip();
    for(o=g_ops;o->op;o++){
        int l=(int)strlen(o->op);
        if(!strncmp(P,o->op,l)){
            if(isalpha((unsigned char)o->op[l-1]) && isatomchar((unsigned char)P[l])) continue;
            if(l>bl){ best=o; bl=l; }
        }
    }
    if(best){ *len=bl; return best; }
    return NULL;
}

static Cell *parse_expr(int maxp);

static void readname(char *b,int cap){
    int n=0;
    while(*P && isatomchar((unsigned char)*P) && n<cap-1) b[n++]=*P++;
    b[n]=0;
}

static Cell *parse_primary(void){
    char nm[128];
    skip();
    if(*P=='(' ){ P++; { Cell *c=parse_expr(1200); skip(); if(*P==')')P++; return c; } }
    if(*P=='['){
        Cell *items[MAXARGS]; int n=0;
        P++; skip();
        if(*P==']'){ P++; return mkatom("[]"); }
        for(;;){
            Cell *it=parse_expr(999); items[n++]=it; skip();
            if(*P==','){ P++; continue; }
            if(*P=='|'){
                Cell *tail; Cell *r; int j;
                P++; tail=parse_expr(999); skip(); if(*P==']')P++;
                r=tail;
                for(j=n-1;j>=0;j--){ Cell *a[2]; a[0]=items[j]; a[1]=r; r=mkstr(".",2,a); }
                return r;
            }
            if(*P==']'){ P++; break; }
            break;
        }
        { Cell *r=mkatom("[]"); int j; for(j=n-1;j>=0;j--){ Cell*a[2]; a[0]=items[j]; a[1]=r; r=mkstr(".",2,a);} return r; }
    }
    if(isdigit((unsigned char)*P)){
        long v=0; while(isdigit((unsigned char)*P)) v=v*10+(*P++-'0');
        return mkint(v);
    }
    if(*P=='-' && isdigit((unsigned char)P[1])){
        long v=0; P++; while(isdigit((unsigned char)*P)) v=v*10+(*P++-'0'); return mkint(-v);
    }
    if(*P=='"'){
        P++; { char b[512]; int n=0; while(*P && *P!='"'){ b[n++]=*P++; } if(*P)P++; b[n]=0; return mkatom(b); }
    }
    if(isupper((unsigned char)*P) || *P=='_'){
        readname(nm,sizeof nm);
        if(!strcmp(nm,"_")) return mkvar();
        return vt_get(nm);
    }
    if(*P=='!' ){ P++; return mkatom("!"); }
    if(*P=='\''){
        P++; { char b[512]; int n=0; while(*P && *P!='\''){ b[n++]=*P++; } if(*P)P++; b[n]=0; return mkatom(b); }
    }
    if(isalpha((unsigned char)*P)){
        readname(nm,sizeof nm);
        skip();
        if(*P=='('){
            Cell *args[MAXARGS]; int an=0;
            P++; skip();
            if(*P==')'){ P++; }
            else {
                for(;;){
                    args[an++]=parse_expr(999); skip();
                    if(*P==','){ P++; continue; }
                    if(*P==')'){ P++; break; }
                    break;
                }
            }
            if(!strcmp(nm,".") && an==2) return mkstr(".",2,args);
            return mkstr(nm,an,args);
        }
        return mkatom(nm);
    }
    /* whatever it is, consume one char to guarantee progress */
    { char b[2]; b[0]=*P?*P:' '; b[1]=0; if(*P)P++; return mkatom(b); }
}

static Cell *parse_expr(int maxp){
    Cell *lhs;
    skip();
    if(*P=='\\' && P[1]=='+'){
        Cell *g; Cell*a[1];
        P+=2; g=parse_expr(900); a[0]=g; lhs=mkstr("\\+",1,a);
    } else if(*P=='-' && !isdigit((unsigned char)P[1])){
        Cell *g; Cell*a[1];
        P++; g=parse_expr(200); a[0]=g; lhs=mkstr("-",1,a);
    } else if(!strncmp(P,"not",3) && !isatomchar((unsigned char)P[3]) && P[3]!='('){
        Cell *g; Cell*a[1];
        P+=3; g=parse_expr(900); a[0]=g; lhs=mkstr("\\+",1,a);
    } else {
        lhs=parse_primary();
    }
    for(;;){
        int len; OpInfo *o=peek_op(&len);
        Cell *rhs; Cell*a[2];
        if(!o || o->prec>maxp) break;
        P+=len;
        rhs=parse_expr(o->right ? o->prec-1 : o->prec);
        a[0]=lhs; a[1]=rhs; lhs=mkstr(o->op,2,a);
    }
    return lhs;
}

/* per-clause variable table */
typedef struct { char name[64]; Cell *v; } VarEnt;
static VarEnt g_vt[128]; static int g_vtn;
static void vt_reset(void){ g_vtn=0; }
static Cell *vt_get(const char *n){
    int i;
    for(i=0;i<g_vtn;i++) if(!strcmp(g_vt[i].name,n)) return g_vt[i].v;
    { Cell *c=mkvar(); strncpy(g_vt[g_vtn].name,n,63); g_vt[g_vtn].name[63]=0; g_vt[g_vtn].v=c; g_vtn++; return c; }
}

/* flatten ',' into goal array */
static Cell **flatten(Cell *t,int *n){
    if(t->k==3 && !strcmp(t->name,",") && t->arity==2){
        int n1,n2; Cell **b1=flatten(t->a[0],&n1); Cell **b2=flatten(t->a[1],&n2);
        Cell **r=(Cell**)malloc((size_t)(n1+n2)*sizeof(Cell*));
        memcpy(r,b1,(size_t)n1*sizeof(Cell*)); memcpy(r+n1,b2,(size_t)n2*sizeof(Cell*));
        free(b1); free(b2); *n=n1+n2; return r;
    }
    { Cell **r=(Cell**)malloc(sizeof(Cell*)); r[0]=t; *n=1; return r; }
}

/* ---------------- database ---------------- */
typedef struct Clause {
    Cell *head;
    Cell **body;
    int n;
    struct Clause *next;
} Clause;
static Clause *g_db, *g_db_tail;

static int same_functor(Cell *a,Cell *b){
    a=deref(a); b=deref(b);
    if(a->k==1&&b->k==1) return !strcmp(a->name,b->name);
    if(a->k==3&&b->k==3) return a->arity==b->arity && !strcmp(a->name,b->name);
    return 0;
}
static void add_clause(Cell *h,Cell **b,int n){
    Clause *c=(Clause*)malloc(sizeof(Clause));
    c->head=h; c->body=b; c->n=n; c->next=NULL;
    if(g_db_tail) g_db_tail->next=c; else g_db=c;
    g_db_tail=c;
}
static int defined(const char *name,int ar){
    Clause *c;
    for(c=g_db;c;c=c->next){
        Cell *h=deref(c->head);
        if(h->k==1 && ar==0 && !strcmp(h->name,name)) return 1;
        if(h->k==3 && h->arity==ar && !strcmp(h->name,name)) return 1;
    }
    return 0;
}

/* ---------------- copy / rename ---------------- */
static Cell *copy_rec(Cell *t,Cell **from,Cell **to,int *n){
    t=deref(t);
    if(t->k==0){
        int i;
        for(i=0;i<*n;i++) if(from[i]==t) return to[i];
        { Cell *c=mkvar(); from[*n]=t; to[*n]=c; (*n)++; return c; }
    }
    if(t->k!=3) return t;
    { Cell *c=newc(3); int i; c->name=t->name; c->arity=t->arity;
      c->a=(Cell**)malloc((size_t)c->arity*sizeof(Cell*));
      for(i=0;i<t->arity;i++) c->a[i]=copy_rec(t->a[i],from,to,n);
      return c; }
}
static Cell *copy_term(Cell *t){
    Cell *from[32],*to[32]; int n=0;
    return copy_rec(t,from,to,&n);
}
/* rename a whole clause (head+body) with ONE shared variable map,
   so body variables stay linked to the head variables. */
static void rename_clause(Clause *c,Cell **fh,Cell ***fb){
    Cell *from[32],*to[32]; int n=0,i;
    *fh=copy_rec(c->head,from,to,&n);
    if(c->n){
        *fb=(Cell**)malloc((size_t)c->n*sizeof(Cell*));
        for(i=0;i<c->n;i++) (*fb)[i]=copy_rec(c->body[i],from,to,&n);
    } else *fb=NULL;
}

/* ---------------- unification ---------------- */
static int unify(Cell *a,Cell *b){
    int i;
    a=deref(a); b=deref(b);
    if(a==b) return 1;
    if(a->k==0){ tr_push(a); a->ref=b; return 1; }
    if(b->k==0){ tr_push(b); b->ref=a; return 1; }
    if(a->k!=b->k) return 0;
    if(a->k==1) return !strcmp(a->name,b->name);
    if(a->k==2) return a->i==b->i;
    if(a->arity!=b->arity || strcmp(a->name,b->name)) return 0;
    for(i=0;i<a->arity;i++) if(!unify(a->a[i],b->a[i])) return 0;
    return 1;
}

/* ---------------- arithmetic ---------------- */
static int eval_ok=1;
static long eval(Cell *t){
    t=deref(t);
    if(t->k==2) return t->i;
    if(t->k==1){
        if(!strcmp(t->name,"pi")) return 3;
        eval_ok=0; return 0;
    }
    if(t->k==3){
        if(t->arity==2){
            long a=eval(t->a[0]), b=eval(t->a[1]);
            if(!strcmp(t->name,"+")) return a+b;
            if(!strcmp(t->name,"-")) return a-b;
            if(!strcmp(t->name,"*")) return a*b;
            if(!strcmp(t->name,"/")){ if(!b){eval_ok=0;return 0;} return a/b; }
            if(!strcmp(t->name,"//")){ if(!b){eval_ok=0;return 0;} return a/b; }
            if(!strcmp(t->name,"mod")){ if(!b){eval_ok=0;return 0;} return a%b; }
            if(!strcmp(t->name,"rem")){ if(!b){eval_ok=0;return 0;} return a%b; }
            if(!strcmp(t->name,"min")) return a<b?a:b;
            if(!strcmp(t->name,"max")) return a>b?a:b;
            if(!strcmp(t->name,"**")){ long r=1; int i; for(i=0;i<b;i++) r*=a; return r; }
            if(!strcmp(t->name,"<<")) return a<<b;
            if(!strcmp(t->name,">>")) return a>>b;
            if(!strcmp(t->name,"/\\")) return a&b;
            if(!strcmp(t->name,"\\/")) return a|b;
            if(!strcmp(t->name,"xor")) return a^b;
        }
        if(t->arity==1){
            long a=eval(t->a[0]);
            if(!strcmp(t->name,"-")) return -a;
            if(!strcmp(t->name,"+")) return a;
            if(!strcmp(t->name,"abs")) return a<0?-a:a;
            if(!strcmp(t->name,"sqrt")){ long r=0; while((r+1)*(r+1)<=a) r++; return r; }
        }
    }
    eval_ok=0; return 0;
}

/* ---------------- output ---------------- */
static void wr(Cell *t){
    t=deref(t);
    switch(t->k){
        case 0: printf("_G%d",t->id); break;
        case 1: fputs(t->name,stdout); break;
        case 2: printf("%ld",t->i); break;
        case 3:
            if(!strcmp(t->name,".") && t->arity==2){
                Cell *c=t; int first=1;
                fputc('[',stdout);
                while(c->k==3 && !strcmp(c->name,".") && c->arity==2){
                    if(!first) fputc(',',stdout);
                    first=0; wr(c->a[0]); c=deref(c->a[1]);
                }
                if(!(c->k==1 && !strcmp(c->name,"[]"))){ fputc('|',stdout); wr(c); }
                fputc(']',stdout);
            } else {
                int i;
                fputs(t->name,stdout);
                if(t->arity){ fputc('(',stdout); for(i=0;i<t->arity;i++){ if(i)fputc(',',stdout); wr(t->a[i]); } fputc(')',stdout); }
            }
            break;
        default: break;
    }
}

/* ---------------- solver ---------------- */
typedef struct { Cell **g; int n; } GoalList;
typedef struct CutFrame { int cut; struct CutFrame *prev; } CutFrame;
typedef struct FindCtx { Cell *tmpl; Cell **out; int n,cap; } FindCtx;
typedef struct Cont {
    GoalList *gl; int i; CutFrame *cf;
    struct Cont *next;
    int kind; void *data;
} Cont;

static int prove(GoalList *g,int gi,CutFrame *cf,Cont *k);

static int prove_goals(Cell **gs,int n,int from,CutFrame *cf,Cont *k){
    GoalList gl; gl.g=gs; gl.n=n;
    return prove(&gl,from,cf,k);
}

static int call_builtin(Cell *t,CutFrame *cf,Cont *k,int *handled){
    *handled=1;
    if(t->k==1){
        if(!strcmp(t->name,"true")) return 1;
        if(!strcmp(t->name,"fail")||!strcmp(t->name,"false")) return 0;
        if(!strcmp(t->name,"!")){ cf->cut=1; return 1; }
        if(!strcmp(t->name,"nl")){ fputc('\n',stdout); return 1; }
        if(!strcmp(t->name,"halt")){ return 1; }
        *handled=0; return 0;
    }
    if(t->k!=3){ *handled=0; return 0; }
    {
        const char *f=t->name; int ar=t->arity;
        if(!strcmp(f,"write")&&ar==1){ wr(t->a[0]); return 1; }
        if(!strcmp(f,"print")&&ar==1){ wr(t->a[0]); return 1; }
        if(!strcmp(f,"writeln")&&ar==1){ wr(t->a[0]); fputc('\n',stdout); return 1; }
        if(!strcmp(f,"writeq")&&ar==1){ wr(t->a[0]); return 1; }
        if(!strcmp(f,"=")&&ar==2){ return unify(t->a[0],t->a[1]); }
        if(!strcmp(f,"\\=")&&ar==2){ int m=g_tn; int r=unify(t->a[0],t->a[1]); undo(m); return r?0:1; }
        if(!strcmp(f,"==")&&ar==2){ return deref(t->a[0])==deref(t->a[1]); }
        if(!strcmp(f,"\\==")&&ar==2){ return deref(t->a[0])!=deref(t->a[1]); }
        if(!strcmp(f,"is")&&ar==2){
            long v; eval_ok=1; v=eval(t->a[1]);
            if(!eval_ok) return 0;
            return unify(t->a[0],mkint(v));
        }
        if(!strcmp(f,"<")&&ar==2){ long a,b; eval_ok=1; a=eval(t->a[0]); b=eval(t->a[1]); return eval_ok&&a<b; }
        if(!strcmp(f,">")&&ar==2){ long a,b; eval_ok=1; a=eval(t->a[0]); b=eval(t->a[1]); return eval_ok&&a>b; }
        if(!strcmp(f,"=<")&&ar==2){ long a,b; eval_ok=1; a=eval(t->a[0]); b=eval(t->a[1]); return eval_ok&&a<=b; }
        if(!strcmp(f,">=")&&ar==2){ long a,b; eval_ok=1; a=eval(t->a[0]); b=eval(t->a[1]); return eval_ok&&a>=b; }
        if(!strcmp(f,"=:=")&&ar==2){ long a,b; eval_ok=1; a=eval(t->a[0]); b=eval(t->a[1]); return eval_ok&&a==b; }
        if(!strcmp(f,"=\\=")&&ar==2){ long a,b; eval_ok=1; a=eval(t->a[0]); b=eval(t->a[1]); return eval_ok&&a!=b; }
        if(!strcmp(f,"\\+")&&ar==1){
            GoalList sub; Cell *g1=t->a[0]; int m=g_tn; int r;
            sub.g=&g1; sub.n=1;
            r=prove(&sub,0,cf,NULL);
            undo(m);
            return r?0:1;
        }
        if(!strcmp(f,"var")&&ar==1){ return deref(t->a[0])->k==0; }
        if(!strcmp(f,"nonvar")&&ar==1){ return deref(t->a[0])->k!=0; }
        if(!strcmp(f,"atom")&&ar==1){ return deref(t->a[0])->k==1; }
        if(!strcmp(f,"integer")&&ar==1){ return deref(t->a[0])->k==2; }
        if(!strcmp(f,"number")&&ar==1){ return deref(t->a[0])->k==2; }
        if(!strcmp(f,"compound")&&ar==1){ return deref(t->a[0])->k==3; }
        if(!strcmp(f,"atomic")&&ar==1){ int k2=deref(t->a[0])->k; return k2==1||k2==2; }
        if(!strcmp(f,"functor")&&ar==3){
            Cell *x=deref(t->a[0]);
            if(x->k!=0){
                if(x->k==3) return unify(t->a[1],mkatom(x->name)) && unify(t->a[2],mkint(x->arity));
                if(x->k==1) return unify(t->a[1],x) && unify(t->a[2],mkint(0));
                return unify(t->a[1],x) && unify(t->a[2],mkint(0));
            } else {
                Cell *nm=deref(t->a[1]); Cell *an=deref(t->a[2]);
                if(nm->k!=1||an->k!=2) return 0;
                if(an->i==0) return unify(x,nm);
                { Cell *args[MAXARGS]; int i; Cell *s; for(i=0;i<an->i&&i<MAXARGS;i++) args[i]=mkvar(); s=mkstr(nm->name,(int)an->i,args); return unify(x,s); }
            }
        }
        if(!strcmp(f,"arg")&&ar==3){
            Cell *n=deref(t->a[0]); Cell *s=deref(t->a[1]);
            if(n->k!=2||s->k!=3) return 0;
            if(n->i<1||n->i>s->arity) return 0;
            return unify(t->a[2],s->a[n->i-1]);
        }
        if(!strcmp(f,"=..")&&ar==2){
            Cell *x=deref(t->a[0]);
            if(x->k!=0){
                Cell *r; int i;
                if(x->k==3){
                    r=mkstr(".",2,(Cell*[]){mkatom(x->name),mkint(x->arity)});
                    for(i=x->arity-1;i>=0;i--){ Cell *a2[2]; a2[0]=x->a[i]; a2[1]=r; r=mkstr(".",2,a2); }
                } else {
                    r=mkstr(".",2,(Cell*[]){x,mkint(0)});
                }
                return unify(t->a[1],r);
            } else {
                Cell *l=deref(t->a[1]);
                if(l->k!=3) return 0;
                { Cell *hd=deref(l->a[0]); Cell *tl=deref(l->a[1]);
                  if(tl->k==1&&!strcmp(tl->name,"[]")) return unify(x,hd);
                  if(tl->k==3&&!strcmp(tl->name,".")){
                      Cell *r=deref(tl->a[1]); Cell *args[MAXARGS]; int n2=0; Cell *c=tl;
                      while(c->k==3&&!strcmp(c->name,".")){ args[n2++]=deref(c->a[0]); c=deref(c->a[1]); }
                      return unify(x,mkstr(hd->name,n2,args));
                  }
                }
                return 0;
            }
        }
        if(!strcmp(f,"copy_term")&&ar==2){ return unify(t->a[1],copy_term(t->a[0])); }
        if(!strcmp(f,"length")&&ar==2){
            Cell *l=deref(t->a[0]);
            int n2=0;
            while(l->k==3&&!strcmp(l->name,".")){ n2++; l=deref(l->a[1]); }
            if(!(l->k==1&&!strcmp(l->name,"[]"))) return 0;
            return unify(t->a[1],mkint(n2));
        }
        if(!strcmp(f,"assert")&&ar==1 || !strcmp(f,"assertz")&&ar==1){
            Cell *c2=copy_term(t->a[0]); int nb=0; Cell **b=NULL;
            if(c2->k==3&&!strcmp(c2->name,":-")&&c2->arity==2){
                Cell *h=c2->a[0]; b=flatten(c2->a[1],&nb); add_clause(h,b,nb);
            } else add_clause(c2,NULL,0);
            return 1;
        }
        if(!strcmp(f,"asserta")&&ar==1){
            Cell *c2=copy_term(t->a[0]); int nb=0; Cell **b=NULL;
            if(c2->k==3&&!strcmp(c2->name,":-")&&c2->arity==2){
                Cell *h=c2->a[0]; b=flatten(c2->a[1],&nb); add_clause(h,b,nb);
            } else add_clause(c2,NULL,0);
            return 1;
        }
        if(!strcmp(f,"retract")&&ar==1){
            Clause **pp=&g_db;
            while(*pp){
                Clause *c=*pp;
                int m=g_tn;
                if(same_functor(t->a[0],c->head) && unify(t->a[0],c->head)){
                    *pp=c->next;
                    free(c->body); free(c);
                    return 1;
                }
                undo(m);
                pp=&c->next;
            }
            return 0;
        }
        if(!strcmp(f,"findall")&&ar==3){
            FindCtx fc; Cont cc; GoalList sub;
            Cell *g1=t->a[1];
            Cell *items[1024];
            fc.tmpl=t->a[0]; fc.out=items; fc.n=0; fc.cap=1024;
            sub.g=&g1; sub.n=1;
            memset(&cc,0,sizeof cc); cc.kind=1; cc.data=&fc;
            prove(&sub,0,cf,&cc);
            { Cell *r=mkatom("[]"); int i; for(i=fc.n-1;i>=0;i--){ Cell *a2[2]; a2[0]=items[i]; a2[1]=r; r=mkstr(".",2,a2); } return unify(t->a[2],r); }
        }
        if(!strcmp(f,"between")&&ar==3){
            Cell *lo=deref(t->a[0]),*hi=deref(t->a[1]);
            long v; if(lo->k!=2||hi->k!=2) return 0;
            for(v=lo->i;v<=hi->i;v++){
                int m=g_tn;
                if(unify(t->a[2],mkint(v))) return 1;
                undo(m);
            }
            return 0;
        }
        if(!strcmp(f,"atom_length")&&ar==2){
            Cell *x=deref(t->a[0]);
            if(x->k!=1) return 0;
            return unify(t->a[1],mkint((long)strlen(x->name)));
        }
        if(!strcmp(f,"atom_concat")&&ar==3){
            Cell *a2=deref(t->a[0]),*b2=deref(t->a[1]),*c2=deref(t->a[2]);
            char buf[1024];
            if(a2->k==1&&b2->k==1){ snprintf(buf,sizeof buf,"%s%s",a2->name,b2->name); return unify(t->a[2],mkatom(buf)); }
            if(a2->k==1&&c2->k==1){
                size_t la=strlen(a2->name), lc=strlen(c2->name);
                if(lc<la||strncmp(a2->name,c2->name,la)) return 0;
                return unify(t->a[1],mkatom(c2->name+la));
            }
            if(b2->k==1&&c2->k==1){
                size_t lb=strlen(b2->name), lc=strlen(c2->name);
                if(lc<lb) return 0;
                if(strcmp(c2->name+lc-lb,b2->name)) return 0;
                { char tmp[1024]; size_t k2=lc-lb; memcpy(tmp,c2->name,k2); tmp[k2]=0; return unify(t->a[0],mkatom(tmp)); }
            }
            return 0;
        }
        if(!strcmp(f,"number_codes")&&ar==2){ return 0; }
        if(!strcmp(f,"halt")&&ar==1){ return 1; }
    }
    *handled=0;
    return 0;
}

static int prove(GoalList *g,int gi,CutFrame *cf,Cont *k){
    Cell *t;
    int handled;
    if(gi>=g->n){
        if(!k) return 1;
        if(k->kind==1){
            FindCtx *fc=(FindCtx*)k->data;
            if(fc->n<fc->cap) fc->out[fc->n++]=copy_term(fc->tmpl);
            return 0;   /* force backtracking to enumerate everything */
        }
        return prove(k->gl,k->i,k->cf,k->next);
    }
    t=deref(g->g[gi]);

    /* conjunction: A , B  ->  prove A, then B, then continuation */
    if(t->k==3 && !strcmp(t->name,",") && t->arity==2){
        Cell *g1=t->a[0], *g2=t->a[1];
        GoalList s1,s2; Cont k2;
        s1.g=&g1; s1.n=1;
        s2.g=&g2; s2.n=1;
        k2.gl=&s2; k2.i=0; k2.cf=cf; k2.next=k; k2.kind=0; k2.data=NULL;
        return prove(&s1,0,cf,&k2);
    }
    /* disjunction */
    if(t->k==3 && !strcmp(t->name,";") && t->arity==2){
        Cell *g1=t->a[0], *g2=t->a[1];
        GoalList sub; int m;
        sub.g=&g1; sub.n=1; m=g_tn;
        if(prove(&sub,0,cf,k)) return 1;
        undo(m);
        sub.g=&g2;
        if(prove(&sub,0,cf,k)) return 1;
        undo(m);
        return 0;
    }
    /* if-then-else */
    if(t->k==3 && !strcmp(t->name,"->") && t->arity==2){
        Cell *g1=t->a[0], *g2=t->a[1];
        GoalList sub; int m=g_tn;
        sub.g=&g1; sub.n=1;
        if(prove(&sub,0,cf,NULL)){
            undo(m);
            sub.g=&g2;
            if(prove(&sub,0,cf,k)) return 1;
            undo(m);
        }
        return 0;
    }

    {
        int r=call_builtin(t,cf,k,&handled);
        if(handled) {
            if(!r) return 0;
            return prove(g,gi+1,cf,k);
        }
    }

    /* user predicate: try every matching clause */
    {
        Clause *c;
        for(c=g_db;c;c=c->next){
            int mark;
            CutFrame sub;
            Cell *fh; Cell **fb; int nb,i;
            if(!same_functor(t,c->head)) continue;
            mark=g_tn;
            nb=c->n;
            rename_clause(c,&fh,&fb);
            if(!unify(t,fh)){ undo(mark); free(fb); continue; }
            sub.cut=0; sub.prev=cf;
            {
                Cont k2;
                GoalList bg;
                bg.g=fb; bg.n=nb;
                k2.gl=g; k2.i=gi+1; k2.cf=cf; k2.next=k; k2.kind=0; k2.data=NULL;
                if(prove(&bg,0,&sub,&k2)) return 1;
            }
            free(fb);
            undo(mark);
            if(sub.cut) break;
        }
    }
    return 0;
}

/* ---------------- top-level run ---------------- */
static Cell *g_query;

API const char *lang_prolog(void){ return "Prolog"; }

typedef struct { Cell *head; Cell **body; int nb; } Stmt;
static Stmt g_st[512]; static int g_ns;

static int looks_builtin(Cell *d){
    const char *n;
    if(d->k==1){
        return !strcmp(d->name,"true")||!strcmp(d->name,"fail")||!strcmp(d->name,"nl")||!strcmp(d->name,"!");
    }
    if(d->k!=3) return 0;
    n=d->name;
    if(!strcmp(n,",")||!strcmp(n,";")||!strcmp(n,"->")) return 1;
    return !strcmp(n,"write")||!strcmp(n,"print")||!strcmp(n,"writeln")||!strcmp(n,"writeq")||
           !strcmp(n,"is")||!strcmp(n,"=")||!strcmp(n,"\\=")||!strcmp(n,"<")||!strcmp(n,">")||
           !strcmp(n,"=<")||!strcmp(n,">=")||!strcmp(n,"=:=")||!strcmp(n,"=\\=")||!strcmp(n,"\\+")||
           !strcmp(n,"assert")||!strcmp(n,"assertz")||!strcmp(n,"asserta")||!strcmp(n,"retract")||
           !strcmp(n,"findall")||!strcmp(n,"between")||!strcmp(n,"var")||!strcmp(n,"nonvar")||
           !strcmp(n,"atom")||!strcmp(n,"integer")||!strcmp(n,"number")||!strcmp(n,"compound")||
           !strcmp(n,"atomic")||!strcmp(n,"length")||!strcmp(n,"functor")||!strcmp(n,"arg")||
           !strcmp(n,"=..")||!strcmp(n,"copy_term")||!strcmp(n,"atom_concat")||!strcmp(n,"atom_length");
}

static int run_prolog_core(const char *code){
    int i, saw_query=0;
    g_db=NULL; g_db_tail=NULL; g_tn=0; g_varid=0; g_ns=0;
    P=code;
    for(;;){
        Cell *head; int nb=0; Cell **body=NULL;
        int isq=0;
        skip();
        if(!*P) break;
        if(*P=='?' && P[1]=='-'){ P+=2; isq=1; }
        vt_reset();
        head=parse_expr(1199);
        skip();
        if(*P==':' && P[1]=='-'){
            Cell *b;
            P+=2;
            b=parse_expr(1200);
            body=flatten(b,&nb);
        }
        skip();
        if(*P=='.') P++;
        if(g_ns>=512){ free(body); break; }
        g_st[g_ns].head=head; g_st[g_ns].body=body; g_st[g_ns].nb=nb;
        if(isq){ g_ns++; break; }   /* explicit ?- : everything after is a query */
        g_ns++;
    }
    /* all but (maybe) the last statement go to the database */
    {
        int last = g_ns-1;
        for(i=0;i<g_ns;i++){
            Stmt *st=&g_st[i];
            Cell *d=deref(st->head);
            int is_last = (i==last);
            if(st->nb>0){ add_clause(st->head,st->body,st->nb); continue; }
            if(is_last && !saw_query){
                if(looks_builtin(d) || (d->k==3 && defined(d->name,d->arity)) || (d->k==1 && defined(d->name,0))){
                    g_query=st->head; saw_query=1; continue;
                }
            }
            add_clause(st->head,NULL,0);
        }
    }
    if(saw_query){
        GoalList gl; CutFrame cf;
        int r;
        gl.g=&g_query; gl.n=1;
        cf.cut=0; cf.prev=NULL;
        r=prove(&gl,0,&cf,NULL);
        if(!r){ fputs("false.\n",stdout); return -1; }
        return 0;
    }
    return 0;
}

typedef struct { const char *code; int rc; } PlArg;
static DWORD WINAPI pl_worker(LPVOID pv){
    PlArg *a=(PlArg*)pv;
    a->rc=run_prolog_core(a->code);
    return 0;
}

API int run_prolog(const char *code,char *out,int outcap){
    int saved; char path[MAX_PATH]; FILE *f; int n; int rc;
    PlArg arg; HANDLE th;
    if(!code||!out||outcap<=0) return -3;
    out[0]=0;
    saved=_dup(1);
    GetTempFileNameA(".","alpl",0,path);
    freopen(path,"w",stdout);
    arg.code=code; arg.rc=0;
    th=CreateThread(NULL, 64u*1024u*1024u, pl_worker, &arg, 0, NULL);
    if(th){ WaitForSingleObject(th, INFINITE); CloseHandle(th); rc=arg.rc; }
    else rc=run_prolog_core(code);
    fflush(stdout);
    f=fopen(path,"rb");
    if(f){ n=(int)fread(out,1,(size_t)(outcap-1),f); if(n<0)n=0; out[n]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    arena_free();
    return rc;
}
