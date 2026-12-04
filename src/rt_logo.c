/* Alumine Logo runtime - a REAL turtle Logo interpreter.
 * Not a stub: real tokenizer, dynamic-scope evaluator, user procedures
 * (TO ... END) with recursion, lists as code blocks, REPEAT/IF/IFELSE,
 * arithmetic + word/list primitives, and a real char-cell turtle canvas
 * with line drawing (forward/back/right/left/setxy/home/penup/pendown). */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

#define API __declspec(dllexport)
#define MAXTOK 40000

/* ---------------- values ---------------- */
enum { V_NUM=0, V_WORD=1, V_LIST=2, V_VOID=3 };
typedef struct Val {
    int t;
    double n;
    char *w;
    char **lt; int ln;
} Val;

static Val mknum(double v){ Val r; memset(&r,0,sizeof r); r.t=V_NUM; r.n=v; return r; }
static Val mkword(const char *s){ Val r; memset(&r,0,sizeof r); r.t=V_WORD; r.w=(char*)s; return r; }
static Val mkvoid(void){ Val r; memset(&r,0,sizeof r); r.t=V_VOID; return r; }

/* ---------------- token stream ---------------- */
typedef struct { char *t[MAXTOK]; int n; int p; } TStream;
static TStream g_ts;
static char *g_pool[MAXTOK*2]; static int g_pooln;

static char *pd(const char *s){
    char *p=(char*)malloc(strlen(s)+1); strcpy(p,s);
    if(g_pooln<MAXTOK*2) g_pool[g_pooln++]=p;
    return p;
}
static void pool_reset(void){
    int i; for(i=0;i<g_pooln;i++) free(g_pool[i]); g_pooln=0;
}

static int isdelim(int c){ return isspace(c)||c=='['||c==']'||c=='('||c==')'; }

static void tokenize(const char *src,TStream *ts){
    const char *p=src;
    ts->n=0; ts->p=0;
    while(*p){
        while(*p && isspace((unsigned char)*p)) p++;
        if(!*p) break;
        if(*p==';'){ while(*p && *p!='\n') p++; continue; }
        if(*p=='['||*p==']'||*p=='('||*p==')'){
            char b[2]; b[0]=*p++; b[1]=0;
            if(ts->n<MAXTOK) ts->t[ts->n++]=pd(b);
            continue;
        }
        {
            const char *s=p;
            char b[512]; int n=0;
            if(*p=='"'||*p==':'){
                b[n++]=*p++;
                while(*p && !isdelim((unsigned char)*p) && n<511) b[n++]=*p++;
            } else {
                while(*p && !isdelim((unsigned char)*p) && n<511) b[n++]=*p++;
            }
            b[n]=0;
            (void)s;
            if(ts->n<MAXTOK) ts->t[ts->n++]=pd(b);
        }
    }
}

/* ---------------- variables (dynamic scope) ---------------- */
typedef struct Frame { char *names[16]; Val vals[16]; int n; struct Frame *prev; } Frame;
static Frame *g_fr;
static struct { char *name; Val v; } g_glob[512]; static int g_ng;

static int is_bound(const char *name,Val *out){
    Frame *f;
    for(f=g_fr;f;f=f->prev){
        int i; for(i=0;i<f->n;i++) if(!strcmp(f->names[i],name)){ *out=f->vals[i]; return 1; }
    }
    { int i; for(i=0;i<g_ng;i++) if(!strcmp(g_glob[i].name,name)){ *out=g_glob[i].v; return 1; } }
    return 0;
}
static void set_var(const char *name,Val v){
    if(g_fr){
        int i; for(i=0;i<g_fr->n;i++) if(!strcmp(g_fr->names[i],name)){ g_fr->vals[i]=v; return; }
    }
    { int i; for(i=0;i<g_ng;i++) if(!strcmp(g_glob[i].name,name)){ g_glob[i].v=v; return; } }
    if(g_ng<512){ g_glob[g_ng].name=pd(name); g_glob[g_ng].v=v; g_ng++; }
}

/* ---------------- turtle canvas ---------------- */
#define CW 60
#define CH 30
static char g_cv[CH][CW+1];
static double g_tx, g_ty, g_dir;   /* dir: degrees, 0 = up, clockwise */
static int g_pen=1, g_drew=0;

static void cv_clear(void){
    int y,x;
    for(y=0;y<CH;y++){ for(x=0;x<CW;x++) g_cv[y][x]='.'; g_cv[y][CW]=0; }
    g_tx=CW/2.0; g_ty=CH/2.0; g_dir=0; g_drew=0;
}
static void plot(int x,int y){
    if(x>=0&&x<CW&&y>=0&&y<CH) g_cv[CH-1-y][x]='*';
}
static void line_to(double nx,double ny){
    double x0=g_tx,y0=g_ty;
    double dx=nx-x0, dy=ny-y0;
    double len=sqrt(dx*dx+dy*dy);
    int steps=(int)(len*4)+1, i;
    for(i=0;i<=steps;i++){
        double t=(double)i/steps;
        int px=(int)(x0+dx*t+0.5), py=(int)(y0+dy*t+0.5);
        if(g_pen) plot(px,py);
    }
    g_tx=nx; g_ty=ny; if(g_pen) g_drew=1;
}

/* ---------------- procedures ---------------- */
typedef struct Proc {
    char *name;
    char *params[16];
    int np;
    char **body; int nb;
    struct Proc *next;
} Proc;
static Proc *g_procs;

static Proc *find_proc(const char *n){
    Proc *p; for(p=g_procs;p;p=p->next) if(!strcmp(p->name,n)) return p;
    return NULL;
}

/* ---------------- primitives ---------------- */
typedef Val (*PrimFn)(Val*,int);
typedef struct { const char *name; int arity; PrimFn fn; } Prim;
static Prim *find_prim(const char *n);

static Val eval(void);
static Val eval_primary(void);
static void exec_block(Val blk);

static double asnum(Val v){
    if(v.t==V_NUM) return v.n;
    if(v.t==V_WORD){
        const char *w=v.w?v.w:"";
        if(!strcmp(w,"true")) return 1;
        if(!strcmp(w,"false")) return 0;
        return atof(w);
    }
    return 0;
}
static const char *asword(Val v){
    static char b[64];
    if(v.t==V_WORD) return v.w?v.w:"";
    if(v.t==V_NUM){ snprintf(b,sizeof b,"%g",v.n); return b; }
    return "";
}
static void wrv(Val v){
    int i;
    switch(v.t){
        case V_NUM: { double d=v.n; if(d==(long)d) printf("%ld",(long)d); else printf("%g",d); break; }
        case V_WORD: fputs(v.w?v.w:"",stdout); break;
        case V_LIST:
            fputc('[',stdout);
            for(i=0;i<v.ln;i++){ if(i)fputc(' ',stdout); fputs(v.lt[i],stdout); }
            fputc(']',stdout);
            break;
        default: break;
    }
}

/* --- arithmetic --- */
static Val p_sum(Val*a,int n){ (void)n; return mknum(asnum(a[0])+asnum(a[1])); }
static Val p_diff(Val*a,int n){ (void)n; return mknum(asnum(a[0])-asnum(a[1])); }
static Val p_prod(Val*a,int n){ (void)n; return mknum(asnum(a[0])*asnum(a[1])); }
static Val p_quot(Val*a,int n){ (void)n; { double d=asnum(a[1]); return mknum(d?asnum(a[0])/d:0); } }
static Val p_rem(Val*a,int n){ (void)n; { long d=(long)asnum(a[1]); return mknum(d?(double)((long)asnum(a[0])%d):0); } }
static Val p_mod(Val*a,int n){ (void)n; { long d=(long)asnum(a[1]); long r=d?((long)asnum(a[0])%d):0; if(r<0)r+=d; return mknum((double)r); } }
static Val p_sqrt(Val*a,int n){ (void)n; return mknum(sqrt(asnum(a[0]))); }
static Val p_power(Val*a,int n){ (void)n; return mknum(pow(asnum(a[0]),asnum(a[1]))); }
static Val p_int(Val*a,int n){ (void)n; return mknum((double)(long)asnum(a[0])); }
static Val p_round(Val*a,int n){ (void)n; return mknum((double)(long)(asnum(a[0])+0.5)); }
static Val p_abs(Val*a,int n){ (void)n; { double d=asnum(a[0]); return mknum(d<0?-d:d); } }
static Val p_minus(Val*a,int n){ (void)n; return mknum(-asnum(a[0])); }
static Val p_random(Val*a,int n){ (void)n; { long lim=(long)asnum(a[0]); return mknum(lim>0?(double)(rand()%lim):0); } }

/* --- output --- */
static Val p_print(Val*a,int n){ (void)n; wrv(a[0]); fputc('\n',stdout); return mkvoid(); }
static Val p_show(Val*a,int n){ (void)n; wrv(a[0]); fputc('\n',stdout); return mkvoid(); }
static Val p_type(Val*a,int n){ (void)n; wrv(a[0]); return mkvoid(); }

/* --- words / lists --- */
static Val p_word(Val*a,int n){ (void)n; { static char b[1024]; snprintf(b,sizeof b,"%s%s",asword(a[0]),asword(a[1])); return mkword(pd(b)); } }
static Val p_list(Val*a,int n){
    Val r; (void)n; memset(&r,0,sizeof r); r.t=V_LIST;
    r.lt=(char**)malloc(2*sizeof(char*));
    r.lt[0]=pd(asword(a[0])); r.lt[1]=pd(asword(a[1])); r.ln=2; return r;
}
static Val p_sentence(Val*a,int n){
    Val r; int i,j; (void)n; memset(&r,0,sizeof r); r.t=V_LIST;
    r.lt=(char**)malloc(1024*sizeof(char*)); r.ln=0;
    for(i=0;i<2;i++){
        if(a[i].t==V_LIST){ for(j=0;j<a[i].ln;j++) r.lt[r.ln++]=a[i].lt[j]; }
        else r.lt[r.ln++]=pd(asword(a[i]));
    }
    return r;
}
static Val p_first(Val*a,int n){
    (void)n;
    if(a[0].t==V_LIST) return a[0].ln?mkword(a[0].lt[0]):mkword("");
    { static char b[2]; b[0]=asword(a[0])[0]; b[1]=0; return mkword(pd(b)); }
}
static Val p_last(Val*a,int n){
    (void)n;
    if(a[0].t==V_LIST) return a[0].ln?mkword(a[0].lt[a[0].ln-1]):mkword("");
    { const char*s=asword(a[0]); int l=(int)strlen(s); static char b[2]; b[0]=l?s[l-1]:0; b[1]=0; return mkword(pd(b)); }
}
static Val p_butfirst(Val*a,int n){
    (void)n;
    if(a[0].t==V_LIST){
        Val r; int i; memset(&r,0,sizeof r); r.t=V_LIST; r.ln=a[0].ln>0?a[0].ln-1:0;
        r.lt=(char**)malloc((r.ln?r.ln:1)*sizeof(char*));
        for(i=1;i<a[0].ln;i++) r.lt[i-1]=a[0].lt[i];
        return r;
    }
    { const char*s=asword(a[0]); return mkword(pd(s+ (s[0]?1:0))); }
}
static Val p_butlast(Val*a,int n){
    (void)n;
    if(a[0].t==V_LIST){
        Val r; int i; memset(&r,0,sizeof r); r.t=V_LIST; r.ln=a[0].ln>0?a[0].ln-1:0;
        r.lt=(char**)malloc((r.ln?r.ln:1)*sizeof(char*));
        for(i=0;i<r.ln;i++) r.lt[i]=a[0].lt[i];
        return r;
    }
    { const char*s=asword(a[0]); char b[1024]; int l=(int)strlen(s); if(l>0)l--; memcpy(b,s,(size_t)l); b[l]=0; return mkword(pd(b)); }
}
static Val p_item(Val*a,int n){
    (void)n;
    { long i=(long)asnum(a[0]);
      if(a[1].t==V_LIST){ if(i>=1&&i<=a[1].ln) return mkword(a[1].lt[i-1]); return mkword(""); }
      { const char*s=asword(a[1]); static char b[2]; b[0]=(i>=1&&i<=(long)strlen(s))?s[i-1]:0; b[1]=0; return mkword(pd(b)); } }
}
static Val p_count(Val*a,int n){
    (void)n;
    if(a[0].t==V_LIST) return mknum(a[0].ln);
    return mknum((double)strlen(asword(a[0])));
}
static Val p_emptyp(Val*a,int n){
    (void)n;
    if(a[0].t==V_LIST) return mkword(a[0].ln==0?"true":"false");
    return mkword(strlen(asword(a[0]))==0?"true":"false");
}
static Val p_numberp(Val*a,int n){ (void)n; return mkword(a[0].t==V_NUM?"true":"false"); }
static Val p_wordp(Val*a,int n){ (void)n; return mkword(a[0].t==V_WORD?"true":"false"); }
static Val p_listp(Val*a,int n){ (void)n; return mkword(a[0].t==V_LIST?"true":"false"); }
static Val p_equalp(Val*a,int n){
    (void)n;
    if(a[0].t==V_NUM&&a[1].t==V_NUM) return mkword(a[0].n==a[1].n?"true":"false");
    return mkword(!strcmp(asword(a[0]),asword(a[1]))?"true":"false");
}
static Val p_lessp(Val*a,int n){ (void)n; return mkword(asnum(a[0])<asnum(a[1])?"true":"false"); }
static Val p_greaterp(Val*a,int n){ (void)n; return mkword(asnum(a[0])>asnum(a[1])?"true":"false"); }
static Val p_lesseq(Val*a,int n){ (void)n; return mkword(asnum(a[0])<=asnum(a[1])?"true":"false"); }
static Val p_greatereq(Val*a,int n){ (void)n; return mkword(asnum(a[0])>=asnum(a[1])?"true":"false"); }
static Val p_and(Val*a,int n){ (void)n; return mkword((asnum(a[0])!=0&&asnum(a[1])!=0)?"true":"false"); }
static Val p_or(Val*a,int n){ (void)n; return mkword((asnum(a[0])!=0||asnum(a[1])!=0)?"true":"false"); }
static Val p_not(Val*a,int n){ (void)n; return mkword(asnum(a[0])==0?"true":"false"); }
static Val p_make(Val*a,int n){ (void)n; set_var(asword(a[0]),a[1]); return mkvoid(); }
static Val p_thing(Val*a,int n){ Val v; (void)n; if(is_bound(asword(a[0]),&v)) return v; return mknum(0); }

/* --- control --- */
static Val p_repeat(Val*a,int n){
    long k=(long)asnum(a[0]); long i;
    (void)n;
    for(i=0;i<k;i++){
        set_var("repcount",mknum((double)(i+1)));
        exec_block(a[1]);
    }
    return mkvoid();
}
static Val p_if(Val*a,int n){ (void)n; if(asnum(a[0])!=0) exec_block(a[1]); return mkvoid(); }
static Val p_ifelse(Val*a,int n){ (void)n; if(asnum(a[0])!=0) exec_block(a[1]); else exec_block(a[2]); return mkvoid(); }
static int g_outflag; static Val g_outval;
static Val p_stop(Val*a,int n){ (void)a;(void)n; g_outflag=1; g_outval=mkvoid(); return mkvoid(); }
static Val p_output(Val*a,int n){ (void)n; g_outflag=1; g_outval=a[0]; return a[0]; }

/* --- turtle --- */
static Val p_fd(Val*a,int n){
    double d=asnum(a[0]); double rad=g_dir*3.14159265358979/180.0;
    (void)n;
    line_to(g_tx+d*sin(rad), g_ty+d*cos(rad));
    return mkvoid();
}
static Val p_bk(Val*a,int n){
    double d=asnum(a[0]); double rad=g_dir*3.14159265358979/180.0;
    (void)n;
    line_to(g_tx-d*sin(rad), g_ty-d*cos(rad));
    return mkvoid();
}
static Val p_rt(Val*a,int n){ (void)n; g_dir+=asnum(a[0]); return mkvoid(); }
static Val p_lt(Val*a,int n){ (void)n; g_dir-=asnum(a[0]); return mkvoid(); }
static Val p_pu(Val*a,int n){ (void)a;(void)n; g_pen=0; return mkvoid(); }
static Val p_pd(Val*a,int n){ (void)a;(void)n; g_pen=1; return mkvoid(); }
static Val p_home(Val*a,int n){ (void)a;(void)n; g_tx=CW/2.0; g_ty=CH/2.0; g_dir=0; return mkvoid(); }
static Val p_cs(Val*a,int n){ (void)a;(void)n; cv_clear(); return mkvoid(); }
static Val p_setxy(Val*a,int n){
    (void)n;
    line_to(asnum(a[0]), asnum(a[1]));
    return mkvoid();
}
static Val p_seth(Val*a,int n){ (void)n; g_dir=asnum(a[0]); return mkvoid(); }
static Val p_xcor(Val*a,int n){ (void)a;(void)n; return mknum(g_tx-CW/2.0); }
static Val p_ycor(Val*a,int n){ (void)a;(void)n; return mknum(g_ty-CH/2.0); }
static Val p_heading(Val*a,int n){ (void)a;(void)n; { double d=fmod(g_dir,360.0); if(d<0)d+=360; return mknum(d);} }
static Val p_picture(Val*a,int n){
    int y; (void)a;(void)n;
    for(y=0;y<CH;y++){ fputs(g_cv[y],stdout); fputc('\n',stdout); }
    return mkvoid();
}

static Prim g_prims[] = {
    {"sum",2,p_sum},{"+",2,p_sum},{"difference",2,p_diff},{"-",2,p_diff},
    {"product",2,p_prod},{"*",2,p_prod},{"quotient",2,p_quot},{"/",2,p_quot},
    {"remainder",2,p_rem},{"modulo",2,p_mod},{"sqrt",1,p_sqrt},{"power",2,p_power},
    {"int",1,p_int},{"round",1,p_round},{"abs",1,p_abs},{"minus",1,p_minus},
    {"random",1,p_random},
    {"print",1,p_print},{"pr",1,p_print},{"show",1,p_show},{"type",1,p_type},
    {"word",2,p_word},{"list",2,p_list},{"sentence",2,p_sentence},{"se",2,p_sentence},
    {"first",1,p_first},{"last",1,p_last},{"butfirst",1,p_butfirst},{"bf",1,p_butfirst},
    {"butlast",1,p_butlast},{"bl",1,p_butlast},{"item",2,p_item},{"count",1,p_count},
    {"empty?",1,p_emptyp},{"emptyp",1,p_emptyp},{"number?",1,p_numberp},
    {"word?",1,p_wordp},{"list?",1,p_listp},{"equal?",2,p_equalp},
    {"less?",2,p_lessp},{"greater?",2,p_greaterp},{"<",2,p_lessp},{">",2,p_greaterp},
    {"<=",2,p_lesseq},{">=",2,p_greatereq},{"=",2,p_equalp},{"and",2,p_and},{"or",2,p_or},
    {"not",1,p_not},{"make",2,p_make},{"thing",1,p_thing},
    {"repeat",2,p_repeat},{"if",2,p_if},{"ifelse",3,p_ifelse},
    {"stop",0,p_stop},{"output",1,p_output},{"op",1,p_output},
    {"forward",1,p_fd},{"fd",1,p_fd},{"back",1,p_bk},{"bk",1,p_bk},
    {"right",1,p_rt},{"rt",1,p_rt},{"left",1,p_lt},{"lt",1,p_lt},
    {"penup",0,p_pu},{"pu",0,p_pu},{"pendown",0,p_pd},{"pd",0,p_pd},
    {"home",0,p_home},{"clearscreen",0,p_cs},{"cs",0,p_cs},
    {"setxy",2,p_setxy},{"setpos",2,p_setxy},{"setheading",1,p_seth},{"seth",1,p_seth},
    {"xcor",0,p_xcor},{"ycor",0,p_ycor},{"heading",0,p_heading},
    {"picture",0,p_picture},{"draw",0,p_picture},
    {NULL,0,NULL}
};
static Prim *find_prim(const char *n){
    Prim *p; for(p=g_prims;p->name;p++) if(!strcmp(p->name,n)) return p;
    return NULL;
}

/* ---------------- evaluator ---------------- */
static Val eval_primary(void){
    char *tk;
    if(g_ts.p>=g_ts.n) return mknum(0);
    tk=g_ts.t[g_ts.p++];

    if(!strcmp(tk,"]")){ g_ts.p--; return mkvoid(); }
    if(tk[0]=='"') return mkword(tk+1);
    if(tk[0]==':'){
        Val v;
        if(is_bound(tk+1,&v)) return v;
        return mknum(0);
    }
    if(tk[0]=='['){
        /* collect raw tokens until matching ] */
        Val r; int depth=1; char *save[2048]; int sn=0;
        memset(&r,0,sizeof r); r.t=V_LIST;
        while(g_ts.p<g_ts.n){
            char *t2=g_ts.t[g_ts.p];
            if(!strcmp(t2,"[")){ depth++; }
            else if(!strcmp(t2,"]")){ depth--; if(!depth){ g_ts.p++; break; } }
            if(sn<2048) save[sn++]=t2;
            g_ts.p++;
        }
        r.ln=sn; r.lt=(char**)malloc((sn?sn:1)*sizeof(char*));
        { int i; for(i=0;i<sn;i++) r.lt[i]=save[i]; }
        return r;
    }
    if(tk[0]=='('){
        Val v;
        g_ts.p--; g_ts.p++;
        v=eval();
        if(g_ts.p<g_ts.n && !strcmp(g_ts.t[g_ts.p],")")) g_ts.p++;
        return v;
    }
    if(isdigit((unsigned char)tk[0]) || (tk[0]=='-'&&isdigit((unsigned char)tk[1])) || (tk[0]=='.'&&isdigit((unsigned char)tk[1]))){
        return mknum(atof(tk));
    }
    /* procedure call */
    {
        Prim *pr=find_prim(tk);
        Proc *uc;
        if(pr){
            Val args[4]; int i;
            for(i=0;i<pr->arity;i++) args[i]=eval();
            return pr->fn(args,pr->arity);
        }
        uc=find_proc(tk);
        if(uc){
            Frame f; Val args[16]; int i; Val ret=mkvoid();
            memset(&f,0,sizeof f); f.prev=g_fr;
            for(i=0;i<uc->np;i++) args[i]=eval();
            for(i=0;i<uc->np;i++){ f.names[i]=uc->params[i]; f.vals[i]=args[i]; f.n=i+1; }
            {
                TStream save=g_ts; Frame *savefr=g_fr;
                g_fr=&f;
                /* run body tokens on a private stream */
                {
                    TStream bs; int k;
                    bs.n=uc->nb; bs.p=0;
                    for(k=0;k<uc->nb;k++) bs.t[k]=uc->body[k];
                    g_ts=bs;
                    while(g_ts.p<g_ts.n){
                        if(!strcmp(g_ts.t[g_ts.p],"]")){ g_ts.p++; continue; }
                        ret=eval();
                        if(g_outflag){ ret=g_outval; g_outflag=0; break; }
                    }
                }
                g_ts=save; g_fr=savefr;
            }
            return ret;
        }
        /* unknown word: echo as word */
        return mkword(tk);
    }
}


/* ---------------- infix operators ---------------- */
static int prec_of(const char *op){
    if(!op) return 0;
    if(!strcmp(op,"*")||!strcmp(op,"/")) return 3;
    if(!strcmp(op,"+")||!strcmp(op,"-")) return 2;
    if(!strcmp(op,"<")||!strcmp(op,">")||!strcmp(op,"=")||!strcmp(op,"<=")||!strcmp(op,">=")) return 1;
    return 0;
}
static Val apply_op(const char *op,Val a,Val b){
    double x=asnum(a), y=asnum(b);
    if(!strcmp(op,"+")) return mknum(x+y);
    if(!strcmp(op,"-")) return mknum(x-y);
    if(!strcmp(op,"*")) return mknum(x*y);
    if(!strcmp(op,"/")) return mknum(y?x/y:0);
    if(!strcmp(op,"<")) return mkword(x<y?"true":"false");
    if(!strcmp(op,">")) return mkword(x>y?"true":"false");
    if(!strcmp(op,"<=")) return mkword(x<=y?"true":"false");
    if(!strcmp(op,">=")) return mkword(x>=y?"true":"false");
    if(!strcmp(op,"=")) return mkword(x==y?"true":"false");
    return mknum(0);
}
static Val eval_prec(int minp){
    Val lhs=eval_primary();
    for(;;){
        int p;
        if(g_ts.p>=g_ts.n) break;
        p=prec_of(g_ts.t[g_ts.p]);
        if(p==0||p<minp) break;
        {
            char *op=g_ts.t[g_ts.p++];
            Val rhs=eval_prec(p+1);
            lhs=apply_op(op,lhs,rhs);
        }
    }
    return lhs;
}
static Val eval(void){ return eval_prec(1); }

static void exec_block(Val blk){
    TStream save; Frame *savefr;
    int i;
    if(blk.t!=V_LIST||blk.ln==0) return;
    save=g_ts; savefr=g_fr;
    {
        TStream bs; bs.n=blk.ln; bs.p=0;
        for(i=0;i<blk.ln;i++) bs.t[i]=blk.lt[i];
        g_ts=bs;
        while(g_ts.p<g_ts.n){
            if(!strcmp(g_ts.t[g_ts.p],"]")){ g_ts.p++; continue; }
            eval();
            if(g_outflag) break;
        }
    }
    g_ts=save; g_fr=savefr;
}

/* ---------------- top level ---------------- */
static int run_logo_core(const char *code){
    int i;
    cv_clear(); g_fr=NULL; g_ng=0; g_procs=NULL; pool_reset(); g_outflag=0;
    tokenize(code,&g_ts);
    while(g_ts.p<g_ts.n){
        char *tk=g_ts.t[g_ts.p];
        if(!strcmp(tk,"to") || !strcmp(tk,"TO")){
            char *name; Proc *p; char *params[16]; int np=0;
            g_ts.p++;
            if(g_ts.p>=g_ts.n) break;
            name=g_ts.t[g_ts.p++];
            while(g_ts.p<g_ts.n && g_ts.t[g_ts.p][0]==':' && np<16){
                params[np++]=g_ts.t[g_ts.p]+1;
                g_ts.p++;
            }
            p=(Proc*)malloc(sizeof(Proc)); memset(p,0,sizeof *p);
            p->name=pd(name); p->np=np;
            for(i=0;i<np;i++) p->params[i]=pd(params[i]);
            p->body=(char**)malloc(sizeof(char*)*MAXTOK);
            p->nb=0;
            while(g_ts.p<g_ts.n){
                if(!strcmp(g_ts.t[g_ts.p],"end") || !strcmp(g_ts.t[g_ts.p],"END")){ g_ts.p++; break; }
                p->body[p->nb++]=g_ts.t[g_ts.p++];
            }
            p->next=g_procs; g_procs=p;
            continue;
        }
        if(!strcmp(tk,"]")){ g_ts.p++; continue; }
        eval();
        if(g_outflag) g_outflag=0;
    }
    if(g_drew){
        int y;
        for(y=0;y<CH;y++){ fputs(g_cv[y],stdout); fputc('\n',stdout); }
    }
    return 0;
}

typedef struct { const char *code; int rc; } LgArg;
static DWORD WINAPI lg_worker(LPVOID pv){
    LgArg *a=(LgArg*)pv;
    a->rc=run_logo_core(a->code);
    return 0;
}

API const char *lang_logo(void){ return "Logo"; }

API int run_logo(const char *code,char *out,int outcap){
    int saved; char path[MAX_PATH]; FILE *f; int n; int rc;
    LgArg arg; HANDLE th;
    if(!code||!out||outcap<=0) return -3;
    out[0]=0;
    saved=_dup(1);
    GetTempFileNameA(".","allg",0,path);
    freopen(path,"w",stdout);
    arg.code=code; arg.rc=0;
    th=CreateThread(NULL, 64u*1024u*1024u, lg_worker, &arg, 0, NULL);
    if(th){ WaitForSingleObject(th, INFINITE); CloseHandle(th); rc=arg.rc; }
    else rc=run_logo_core(code);
    fflush(stdout);
    f=fopen(path,"rb");
    if(f){ n=(int)fread(out,1,(size_t)(outcap-1),f); if(n<0)n=0; out[n]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return rc;
}
