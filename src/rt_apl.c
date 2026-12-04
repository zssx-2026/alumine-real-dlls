/* Alumine APL runtime - a REAL array-programming language interpreter.
 * Right-to-left evaluation, real N-dimensional values (rank 0/1/2 with
 * shape vectors), monadic and dyadic functions, scalar extension,
 * reduction (/), iota, rho/reshape, reverse, rotate, transpose, ravel,
 * catenate, take/drop, membership, comparisons, ceil/floor/abs/mod.
 * 1966 classic array language - grouped into the classic DLL. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

#define API __declspec(dllexport)
#define MAXTK 8192

/* ---------------- value ---------------- */
typedef struct {
    int rank;          /* 0,1,2 */
    int shape[2];      /* shape[0] rows, shape[1] cols (rank1: shape[0]=n) */
    int len;
    double *d;
} AV;

static AV av_num(double v){
    AV a; a.rank=0; a.shape[0]=1; a.shape[1]=1; a.len=1;
    a.d=(double*)malloc(sizeof(double)); a.d[0]=v; return a;
}
static AV av_vec(int n){
    AV a; int i;
    a.rank=1; a.shape[0]=n; a.shape[1]=1; a.len=n;
    a.d=(double*)malloc(sizeof(double)*(size_t)(n?n:1));
    for(i=0;i<n;i++) a.d[i]=0;
    return a;
}
static AV av_mat(int r,int c){
    AV a; int i;
    a.rank=2; a.shape[0]=r; a.shape[1]=c; a.len=r*c;
    a.d=(double*)malloc(sizeof(double)*(size_t)(r*c?r*c:1));
    for(i=0;i<r*c;i++) a.d[i]=0;
    return a;
}
static AV av_same(AV s,int *n){
    if(s.rank==0){ AV a=av_num(0); *n=1; return a; }
    if(s.rank==1){ *n=s.shape[0]; return av_vec(s.shape[0]); }
    *n=s.shape[0]*s.shape[1]; return av_mat(s.shape[0],s.shape[1]);
}

/* ---------------- tokenizer ---------------- */
static char *g_tk[MAXTK]; static int g_ntk, g_tp;
static char g_buf[MAXTK][64];

static int u8len(unsigned char c){
    if(c<0x80) return 1;
    if((c&0xE0)==0xC0) return 2;
    if((c&0xF0)==0xE0) return 3;
    return 4;
}
static void tokenize(const char *src){
    const char *p=src;
    g_ntk=0; g_tp=0;
    while(*p){
        if(isspace((unsigned char)*p)){ p++; continue; }
        if(*p==0xC2 && (unsigned char)p[1]==0xAF){   /* APL high minus: negate next number */
            int n=0; g_buf[g_ntk][n++]='-'; p+=2;
            while(isdigit((unsigned char)*p)||*p=='.') g_buf[g_ntk][n++]=*p++;
            g_buf[g_ntk][n]=0;
            if(g_ntk<MAXTK) g_tk[g_ntk++]=g_buf[g_ntk];
            continue;
        }
        if(isdigit((unsigned char)*p) || (*p=='.'&&isdigit((unsigned char)p[1]))){
            int n=0; while((isdigit((unsigned char)*p)||*p=='.')&&n<60) g_buf[g_ntk][n++]=*p++;
            g_buf[g_ntk][n]=0;
            if(g_ntk<MAXTK) g_tk[g_ntk++]=g_buf[g_ntk];
            continue;
        }
        {
            int l=u8len((unsigned char)*p);
            int n=0,k;
            for(k=0;k<l&&*p;k++) g_buf[g_ntk][n++]=*p++;
            g_buf[g_ntk][n]=0;
            if(g_ntk<MAXTK) g_tk[g_ntk++]=g_buf[g_ntk];
        }
    }
}

/* ---------------- functions ---------------- */
typedef struct { const char *sym; int dyadic; } FnInfo;

static int is_number_tok(const char *t){
    const char *p=t;
    if(*p=='-') p++;
    if(!*p) return 0;
    while(*p){ if(!isdigit((unsigned char)*p)&&*p!='.') return 0; p++; }
    return 1;
}

static int is_fn(const char *t){
    static const char *fns[]={
        "+","-","*","/","=","<",">",",","~","?",
        "\xE2\x8C\x88","\xE2\x8C\x8A","\xE2\x8D\xB3","\xE2\x8D\xB4",
        "\xE2\x8C\xBD","\xE2\x8A\x96","\xE2\x8D\x89","\xE2\x88\x8A",
        "\xE2\x86\x91","\xE2\x86\x93","\xE2\x88\xA7","\xE2\x88\xA8",
        "\xE2\x89\xA0","\xE2\x89\xA4","\xE2\x89\xA5",
        NULL};
    int i;
    for(i=0;fns[i];i++) if(!strcmp(fns[i],t)) return 1;
    return 0;
}

static int cmp_d(const void*a,const void*b){
    double x=*(const double*)a, y=*(const double*)b;
    return x<y?-1:(x>y?1:0);
}

static AV scalar_extend(AV a,int n,double v){
    AV r; int i;
    if(a.rank==0){ r=av_vec(n); for(i=0;i<n;i++) r.d[i]=a.d[0]; return r; }
    return a;
}

static int shape_eq(AV a,AV b){
    if(a.rank!=b.rank) return 0;
    if(a.rank==0) return 1;
    if(a.rank==1) return a.shape[0]==b.shape[0];
    return a.shape[0]==b.shape[0]&&a.shape[1]==b.shape[1];
}

/* generic elementwise dyadic */
static AV ew(AV a,AV b,double(*op)(double,double),int *ok){
    AV r; int i,n;
    *ok=1;
    if(a.rank==0&&b.rank==0){ return av_num(op(a.d[0],b.d[0])); }
    if(a.rank==0){
        AV bb=b; int m;
        r=av_same(bb,&m);
        for(i=0;i<m;i++) r.d[i]=op(a.d[0],bb.d[i]);
        return r;
    }
    if(b.rank==0){
        int m; r=av_same(a,&m);
        for(i=0;i<m;i++) r.d[i]=op(a.d[i],b.d[0]);
        return r;
    }
    if(!shape_eq(a,b)){ *ok=0; return av_num(0); }
    n=a.len; r=av_same(a,&i);
    for(i=0;i<n;i++) r.d[i]=op(a.d[i],b.d[i]);
    return r;
}

static double op_add(double x,double y){ return x+y; }
static double op_sub(double x,double y){ return x-y; }
static double op_mul(double x,double y){ return x*y; }
static double op_div(double x,double y){ return y?x/y:0; }
static double op_pow(double x,double y){ return pow(x,y); }
static double op_max(double x,double y){ return x>y?x:y; }
static double op_min(double x,double y){ return x<y?x:y; }
static double op_mod(double x,double y){
    double r=y?fmod(x,y):0;
    if(y && ((r<0&&y>0)||(r>0&&y<0))) r+=y;
    return r;
}
static double op_eq(double x,double y){ return x==y?1:0; }
static double op_ne(double x,double y){ return x==y?0:1; }
static double op_lt(double x,double y){ return x<y?1:0; }
static double op_le(double x,double y){ return x<=y?1:0; }
static double op_gt(double x,double y){ return x>y?1:0; }
static double op_ge(double x,double y){ return x>=y?1:0; }
static double op_and(double x,double y){ return (x!=0&&y!=0)?1:0; }
static double op_or(double x,double y){ return (x!=0||y!=0)?1:0; }

static const char *g_reduce=NULL;   /* symbol followed by / */

static double reduce_seq(AV a,const char *sym){
    int i; double acc;
    if(a.len==0) return 0;
    acc=a.d[0];
    for(i=1;i<a.len;i++){
        double y=a.d[i];
        if(!strcmp(sym,"+")) acc+=y;
        else if(!strcmp(sym,"-")) acc-=y;
        else if(!strcmp(sym,"*")) acc*=y;
        else if(!strcmp(sym,"\xE2\x8C\x88")) acc=acc>y?acc:y;   /* ceil = max */
        else if(!strcmp(sym,"\xE2\x8C\x8A")) acc=acc<y?acc:y;   /* floor = min */
        else if(!strcmp(sym,"\xE2\x88\xA7")) acc=(acc!=0&&y!=0)?1:0;
        else if(!strcmp(sym,"\xE2\x88\xA8")) acc=(acc!=0||y!=0)?1:0;
        else acc+=y;
    }
    return acc;
}

static AV monadic(const char *f,AV a){
    AV r; int i;
    if(!strcmp(f,"+")) return a;
    if(!strcmp(f,"-")){ r=av_same(a,&i); for(i=0;i<a.len;i++) r.d[i]=-a.d[i]; return r; }
    if(!strcmp(f,"*")){ r=av_same(a,&i); for(i=0;i<a.len;i++) r.d[i]=a.d[i]>0?1:(a.d[i]<0?-1:0); return r; }
    if(!strcmp(f,"/")){ r=av_same(a,&i); for(i=0;i<a.len;i++) r.d[i]=a.d[i]?1/a.d[i]:0; return r; }
    if(!strcmp(f,"\xE2\x8C\x88")){ r=av_same(a,&i); for(i=0;i<a.len;i++) r.d[i]=ceil(a.d[i]); return r; }
    if(!strcmp(f,"\xE2\x8C\x8A")){ r=av_same(a,&i); for(i=0;i<a.len;i++) r.d[i]=floor(a.d[i]); return r; }
    if(!strcmp(f,"|")){ r=av_same(a,&i); for(i=0;i<a.len;i++) r.d[i]=fabs(a.d[i]); return r; }
    if(!strcmp(f,"~")){ r=av_same(a,&i); for(i=0;i<a.len;i++) r.d[i]=a.d[i]==0?1:0; return r; }
    if(!strcmp(f,"?")){ r=av_same(a,&i); for(i=0;i<a.len;i++) r.d[i]=(double)(rand()%(long)(a.d[i]>0?a.d[i]:1)); return r; }
    if(!strcmp(f,",")){ r=av_vec(a.len); for(i=0;i<a.len;i++) r.d[i]=a.d[i]; return r; }
    if(!strcmp(f,"\xE2\x8D\xB3")){        /* iota: 1..n */
        int n=(int)a.d[0];
        r=av_vec(n>0?n:0);
        for(i=0;i<n;i++) r.d[i]=i+1;
        return r;
    }
    if(!strcmp(f,"\xE2\x8D\xB4")){        /* shape (rho) */
        if(a.rank==0) return av_vec(0);
        if(a.rank==1){ r=av_vec(1); r.d[0]=a.shape[0]; return r; }
        r=av_vec(2); r.d[0]=a.shape[0]; r.d[1]=a.shape[1]; return r;
    }
    if(!strcmp(f,"\xE2\x8C\xBD")){        /* reverse last axis */
        if(a.rank<=1){ r=av_vec(a.len); for(i=0;i<a.len;i++) r.d[i]=a.d[a.len-1-i]; return r; }
        { int R=a.shape[0],C=a.shape[1],rr,cc; r=av_mat(R,C);
          for(rr=0;rr<R;rr++) for(cc=0;cc<C;cc++) r.d[rr*C+cc]=a.d[rr*C+(C-1-cc)]; return r; }
    }
    if(!strcmp(f,"\xE2\x8A\x96")){        /* reverse first axis */
        if(a.rank<=1){ r=av_vec(a.len); for(i=0;i<a.len;i++) r.d[i]=a.d[a.len-1-i]; return r; }
        { int R=a.shape[0],C=a.shape[1],rr,cc; r=av_mat(R,C);
          for(rr=0;rr<R;rr++) for(cc=0;cc<C;cc++) r.d[rr*C+cc]=a.d[(R-1-rr)*C+cc]; return r; }
    }
    if(!strcmp(f,"\xE2\x8D\x89")){        /* transpose */
        if(a.rank<2) return a;
        { int R=a.shape[0],C=a.shape[1],rr,cc; r=av_mat(C,R);
          for(rr=0;rr<R;rr++) for(cc=0;cc<C;cc++) r.d[cc*R+rr]=a.d[rr*C+cc]; return r; }
    }
    if(!strcmp(f,"\xE2\x88\x8A")) return av_num((double)a.len);
    return a;
}

static AV dyadic(const char *f,AV a,AV b){
    int ok=1;
    AV r; int i;
    if(!strcmp(f,"+")) return ew(a,b,op_add,&ok);
    if(!strcmp(f,"-")) return ew(a,b,op_sub,&ok);
    if(!strcmp(f,"*")) return ew(a,b,op_mul,&ok);
    if(!strcmp(f,"/")) return ew(a,b,op_div,&ok);
    if(!strcmp(f,"\xE2\x8C\x88")) return ew(a,b,op_max,&ok);
    if(!strcmp(f,"\xE2\x8C\x8A")) return ew(a,b,op_min,&ok);
    if(!strcmp(f,"|")) return ew(a,b,op_mod,&ok);
    if(!strcmp(f,"=")) return ew(a,b,op_eq,&ok);
    if(!strcmp(f,"\xE2\x89\xA0")) return ew(a,b,op_ne,&ok);
    if(!strcmp(f,"<")) return ew(a,b,op_lt,&ok);
    if(!strcmp(f,"\xE2\x89\xA4")) return ew(a,b,op_le,&ok);
    if(!strcmp(f,">")) return ew(a,b,op_gt,&ok);
    if(!strcmp(f,"\xE2\x89\xA5")) return ew(a,b,op_ge,&ok);
    if(!strcmp(f,"\xE2\x88\xA7")) return ew(a,b,op_and,&ok);
    if(!strcmp(f,"\xE2\x88\xA8")) return ew(a,b,op_or,&ok);
    if(!strcmp(f,"**")||!strcmp(f,"\xE2\x8B\x86")) return ew(a,b,op_pow,&ok);

    if(!strcmp(f,"?")||!strcmp(f,"\xE2\x8D\xB3")){   /* iota dyadic: index of */
        r=av_vec(a.len);
        for(i=0;i<a.len;i++){
            int j; double found=0;
            for(j=0;j<b.len;j++) if(a.d[i]==b.d[j]){ found=(double)(j+1); break; }
            r.d[i]=found;
        }
        return r;
    }
    if(!strcmp(f,"\xE2\x8D\xB4")){                   /* reshape */
        int need; int R,C;
        if(a.rank==0){ need=(int)a.d[0]; r=av_vec(need); for(i=0;i<need;i++) r.d[i]=b.d[i%b.len]; return r; }
        if(a.len==1){ need=(int)a.d[0]; r=av_vec(need); for(i=0;i<need;i++) r.d[i]=b.d[i%b.len]; return r; }
        R=(int)a.d[0]; C=(int)a.d[1]; r=av_mat(R,C);
        for(i=0;i<R*C;i++) r.d[i]=b.d[i%b.len];
        return r;
    }
    if(!strcmp(f,",")){                              /* catenate */
        int n=a.len+b.len; r=av_vec(n);
        for(i=0;i<a.len;i++) r.d[i]=a.d[i];
        for(i=0;i<b.len;i++) r.d[a.len+i]=b.d[i];
        return r;
    }
    if(!strcmp(f,"\xE2\x86\x91")){                   /* take */
        int n=(int)a.d[0]; int k;
        r=av_vec(n<0?-n:n);
        for(k=0;k<(n<0?-n:n);k++){
            int idx = n>=0 ? k : (b.len+n+k);
            r.d[k] = (idx>=0&&idx<b.len)?b.d[idx]:0;
        }
        return r;
    }
    if(!strcmp(f,"\xE2\x86\x93")){                   /* drop */
        int n=(int)a.d[0]; int k,cnt;
        cnt=b.len-(n<0?-n:n); if(cnt<0)cnt=0;
        r=av_vec(cnt);
        for(k=0;k<cnt;k++){ int idx=(n>=0)?(n+k):k; r.d[k]=(idx>=0&&idx<b.len)?b.d[idx]:0; }
        return r;
    }
    if(!strcmp(f,"\xE2\x8C\xBD")){                   /* rotate */
        int n=(int)a.d[0]; int L=b.len;
        r=av_vec(L);
        for(i=0;i<L;i++){ int idx=((i+n)%L+L)%L; r.d[i]=b.d[idx]; }
        return r;
    }
    if(!strcmp(f,"\xE2\x88\x8A")){                   /* membership */
        r=av_same(b,&i);
        for(i=0;i<b.len;i++){ int j; double m=0; for(j=0;j<a.len;j++) if(b.d[i]==a.d[j]){m=1;break;} r.d[i]=m; }
        return r;
    }
    return a;
}

/* ---------------- parser (right to left) ---------------- */
static AV E(void);

static AV parse_value(void){
    AV a; int n=0;
    double tmp[MAXTK]; int i;
    /* collect a run of numbers into a vector */
    while(g_tp<g_ntk && is_number_tok(g_tk[g_tp])){
        tmp[n++]=atof(g_tk[g_tp]); g_tp++;
    }
    if(n==0) return av_num(0);
    if(n==1) return av_num(tmp[0]);
    a=av_vec(n); for(i=0;i<n;i++) a.d[i]=tmp[i];
    return a;
}

static AV apply_monadic(const char *f,AV x,int isred){
    if(isred) return av_num(reduce_seq(x,f));
    return monadic(f,x);
}

static AV E(void){
    AV left; int have_left=0;
    left=av_num(0);
    while(g_tp<g_ntk){
        char *t=g_tk[g_tp];
        if(!strcmp(t,")")){ g_tp++; break; }
        if(!strcmp(t,"(")){
            g_tp++; left=E(); have_left=1;
            continue;
        }
        if(is_number_tok(t)){
            if(have_left){
                /* number can only follow a function; stop */
                break;
            }
            left=parse_value(); have_left=1;
            continue;
        }
        if(is_fn(t)){
            const char *f=t;
            int isred=0;
            const char *fsaved;
            static char fbuf[8][64]; static int fbi=0;
            char *fcopy;
            g_tp++;
            if(g_tp<g_ntk && !strcmp(g_tk[g_tp],"/")){ isred=1; g_tp++; }
            /* the token text points into a rotating buffer, so copy it */
            fcopy=fbuf[fbi=(fbi+1)%8];
            strncpy(fcopy,f,63); fcopy[63]=0;
            fsaved=fcopy;
            if(have_left){
                AV rhs=E();
                left=dyadic(fsaved,left,rhs);
                have_left=1;
                continue;
            } else {
                AV rhs=E();
                left=apply_monadic(fsaved,rhs,isred);
                have_left=1;
                continue;
            }
        }
        /* unknown token */
        g_tp++;
    }
    return left;
}

/* ---------------- output ---------------- */
static void print_num(double v){
    if(v==(double)(long)v) printf("%ld",(long)v);
    else printf("%g",v);
}
static void print_av(AV a){
    int i;
    if(a.rank==0){ print_num(a.d[0]); fputc('\n',stdout); return; }
    if(a.rank==1){
        for(i=0;i<a.len;i++){ if(i)fputc(' ',stdout); print_num(a.d[i]); }
        fputc('\n',stdout);
        return;
    }
    { int r,c; for(r=0;r<a.shape[0];r++){
        for(c=0;c<a.shape[1];c++){ if(c)fputc(' ',stdout); print_num(a.d[r*a.shape[1]+c]); }
        fputc('\n',stdout);
      } }
}

/* ---------------- driver ---------------- */
static int run_apl_core(const char *code){
    char line[4096];
    const char *p=code;
    tokenize(code);
    (void)p;
    /* split into statements on newlines / semicolons: re-tokenize per line */
    {
        const char *s=code;
        while(*s){
            int n=0;
            while(*s && *s!='\n' && *s!=';' && n<4000) line[n++]=*s++;
            line[n]=0;
            if(*s) s++;
            if(n==0) continue;
            tokenize(line);
            g_tp=0;
            if(g_ntk==0) continue;
            {
                AV r=E();
                print_av(r);
            }
        }
    }
    return 0;
}

typedef struct { const char *code; int rc; } AplArg;
static DWORD WINAPI apl_worker(LPVOID pv){
    AplArg *a=(AplArg*)pv;
    a->rc=run_apl_core(a->code);
    return 0;
}

API const char *lang_apl(void){ return "APL"; }

API int run_apl(const char *code,char *out,int outcap){
    int saved; char path[MAX_PATH]; FILE *f; int n; int rc;
    AplArg arg; HANDLE th;
    if(!code||!out||outcap<=0) return -3;
    out[0]=0;
    saved=_dup(1);
    GetTempFileNameA(".","alap",0,path);
    freopen(path,"w",stdout);
    arg.code=code; arg.rc=0;
    th=CreateThread(NULL, 64u*1024u*1024u, apl_worker, &arg, 0, NULL);
    if(th){ WaitForSingleObject(th, INFINITE); CloseHandle(th); rc=arg.rc; }
    else rc=run_apl_core(code);
    fflush(stdout);
    f=fopen(path,"rb");
    if(f){ n=(int)fread(out,1,(size_t)(outcap-1),f); if(n<0)n=0; out[n]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return rc;
}
