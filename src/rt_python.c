/* Alumine Python engine -- a self-contained Python 3 interpreter in C.
 *
 * Replaces the CPython dependency: no python311.dll, no interpreter
 * bootstrap, no GIL handshake. A program is tokenized, parsed into an AST and
 * executed in-process, so a one-line program costs microseconds instead of
 * tens of milliseconds.
 *
 * Covered: indentation-based blocks, int/float/str/bool/None, lists, tuples,
 * dicts, full operator precedence (incl. ** right-assoc), comparisons and
 * chained logic, if/elif/else, while, for-in, def with defaults, return /
 * break / continue / pass, recursion and closures, subscripts (index and
 * slice), attribute calls, and the usual builtins plus list/dict/str methods.
 */
#if defined(_WIN32)
#include <windows.h>
#define API __declspec(dllexport)
#else
#define API
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

/* ============================ arena ============================ */
typedef struct ABlock { struct ABlock *next; size_t used, cap; char data[1]; } ABlock;
static ABlock *g_ab;

static void *amalloc(size_t n){
    ABlock *b = g_ab;
    n = (n + 15) & ~(size_t)15;
    if(!b || b->used + n > b->cap){
        size_t cap = 1u << 20;
        if(n > cap) cap = n;
        b = (ABlock*)malloc(sizeof(ABlock) + cap);
        if(!b) return NULL;
        b->next = g_ab; b->used = 0; b->cap = cap;
        g_ab = b;
    }
    {
        void *p = b->data + b->used;
        b->used += n;
        return p;
    }
}
static char *astr(const char *s){
    size_t n = strlen(s);
    char *p = (char*)amalloc(n + 1);
    memcpy(p, s, n + 1);
    return p;
}
static char *astrn(const char *s, size_t n){
    char *p = (char*)amalloc(n + 1);
    memcpy(p, s, n); p[n] = 0;
    return p;
}
static void arena_reset(void){
    while(g_ab){ ABlock *n = g_ab->next; free(g_ab); g_ab = n; }
    g_ab = NULL;
}

/* ============================ values ============================ */
enum { P_NONE, P_BOOL, P_INT, P_FLOAT, P_STR, P_LIST, P_TUPLE, P_DICT, P_FUNC, P_BUILTIN, P_CLASS, P_INSTANCE };

typedef struct PObj PObj;
typedef struct Node Node;
typedef struct Env Env;

struct PObj {
    int t;
    long i;
    double d;
    char *s;
    PObj **items; int n, cap;                 /* list / tuple */
    char **keys; PObj **vals; int dn, dcap;   /* dict */
    char *fname;
    char **params; PObj **defvals; int np, hasvar;   /* function */
    Node *body; Env *env;
    int bid;
    PObj *cls;                                       /* instance -> class */
    char *vname;                                     /* *args parameter name */
};

struct Env {
    Env *parent;
    char **names; PObj **vals; int n, cap;
};

static PObj *g_none, *g_true, *g_false;

static PObj *pnew(int t){
    PObj *o = (PObj*)amalloc(sizeof(PObj));
    memset(o, 0, sizeof *o);
    o->t = t;
    return o;
}
static PObj *pint(long v){ PObj *o = pnew(P_INT); o->i = v; o->d = (double)v; return o; }
static PObj *pflt(double v){ PObj *o = pnew(P_FLOAT); o->d = v; o->i = (long)v; return o; }
static PObj *pstr(const char *s){ PObj *o = pnew(P_STR); o->s = astr(s); return o; }
static PObj *pstrn(const char *s, size_t n){ PObj *o = pnew(P_STR); o->s = astrn(s, n); return o; }
static PObj *pboolv(int b){ return b ? g_true : g_false; }
static PObj *plist(void){
    PObj *o = pnew(P_LIST);
    o->items = (PObj**)amalloc(sizeof(PObj*) * 8);
    o->cap = 8;
    return o;
}
static void list_push(PObj *l, PObj *v){
    if(l->n >= l->cap){
        int nc = l->cap ? l->cap * 2 : 8;
        PObj **ni = (PObj**)amalloc(sizeof(PObj*) * (size_t)nc);
        if(l->items) memcpy(ni, l->items, sizeof(PObj*) * (size_t)l->n);
        l->items = ni; l->cap = nc;
    }
    l->items[l->n++] = v;
}
static PObj *pdict(void){
    PObj *o = pnew(P_DICT);
    o->keys = (char**)amalloc(sizeof(char*) * 8);
    o->vals = (PObj**)amalloc(sizeof(PObj*) * 8);
    o->dcap = 8;
    return o;
}
static void dict_set(PObj *d, const char *k, PObj *v){
    int i;
    for(i = 0; i < d->dn; i++) if(!strcmp(d->keys[i], k)){ d->vals[i] = v; return; }
    if(d->dn >= d->dcap){
        int nc = d->dcap * 2;
        char **nk = (char**)amalloc(sizeof(char*) * (size_t)nc);
        PObj **nv = (PObj**)amalloc(sizeof(PObj*) * (size_t)nc);
        memcpy(nk, d->keys, sizeof(char*) * (size_t)d->dn);
        memcpy(nv, d->vals, sizeof(PObj*) * (size_t)d->dn);
        d->keys = nk; d->vals = nv; d->dcap = nc;
    }
    d->keys[d->dn] = astr(k); d->vals[d->dn] = v; d->dn++;
}
static PObj *dict_get(PObj *d, const char *k){
    int i;
    for(i = 0; i < d->dn; i++) if(!strcmp(d->keys[i], k)) return d->vals[i];
    return NULL;
}
static PObj *mk_tuple(void){ PObj *t = plist(); t->t = P_TUPLE; return t; }
static PObj *mk_builtin(int id){ PObj *b = pnew(P_BUILTIN); b->bid = id; return b; }
static PObj *class_lookup(PObj *cls, const char *name){
    int guard = 0;
    while(cls && guard++ < 32){
        PObj *v = dict_get(cls, name);
        if(v) return v;
        cls = cls->cls;
    }
    return NULL;
}
static double numv(PObj *o){ return (o->t == P_FLOAT) ? o->d : (double)o->i; }
static int truthy(PObj *o){
    if(!o) return 0;
    switch(o->t){
        case P_NONE: return 0;
        case P_BOOL: case P_INT: return o->i != 0;
        case P_FLOAT: return o->d != 0.0;
        case P_STR: return o->s && o->s[0];
        case P_LIST: case P_TUPLE: return o->n > 0;
        case P_DICT: return o->dn > 0;
        default: return 1;
    }
}
static PObj *call_bound(PObj *recv, PObj *fn, PObj **args, int na, char **kwn, PObj **kwv, int nkw);
static PObj *class_lookup(PObj *cls, const char *name);
static int g_in_str = 0;
static char *pstr_of(PObj *o){
    char buf[256];
    if(!o) return astr("None");
    switch(o->t){
        case P_NONE: return astr("None");
        case P_BOOL: return astr(o->i ? "True" : "False");
        case P_INT: snprintf(buf, sizeof buf, "%ld", o->i); return astr(buf);
        case P_FLOAT:
            snprintf(buf, sizeof buf, "%g", o->d);
            if(!strchr(buf, '.') && !strchr(buf, 'e') && !strchr(buf, 'n') && !strchr(buf, 'i')){
                size_t l = strlen(buf);
                if(l + 2 < sizeof buf){ buf[l] = '.'; buf[l+1] = '0'; buf[l+2] = 0; }
            }
            return astr(buf);
        case P_STR: return o->s ? o->s : astr("");
        case P_CLASS: snprintf(buf, sizeof buf, "<class %s>", o->s ? o->s : "?"); return astr(buf);
        case P_INSTANCE: {
            if(o->cls && !g_in_str){
                PObj *m = class_lookup(o->cls, "__str__");
                if(m){
                    PObj *r;
                    g_in_str = 1;
                    r = call_bound(o, m, NULL, 0, NULL, NULL, 0);
                    g_in_str = 0;
                    if(r && r->t == P_STR) return r->s ? r->s : "";
                }
            }
            snprintf(buf, sizeof buf, "<%s object>", (o->cls && o->cls->s) ? o->cls->s : "object");
            return astr(buf);
        }
        case P_LIST: case P_TUPLE: {
            size_t cap = 64, len = 0;
            char *r = (char*)amalloc(cap);
            int i;
            r[0] = 0;
            r[len++] = (o->t == P_LIST) ? '[' : '(';
            r[len] = 0;
            for(i = 0; i < o->n; i++){
                char *e = pstr_of(o->items[i]);
                size_t el = strlen(e);
                int isstr = (o->items[i]->t == P_STR);
                while(len + el + 8 > cap){
                    char *nr = (char*)amalloc(cap * 2);
                    memcpy(nr, r, len + 1); r = nr; cap *= 2;
                }
                if(isstr) r[len++] = '\'';
                memcpy(r + len, e, el); len += el;
                if(isstr) r[len++] = '\'';
                r[len] = 0;
                if(i + 1 < o->n){ r[len++] = ','; r[len++] = ' '; r[len] = 0; }
            }
            if(o->t == P_LIST) r[len++] = ']';
            else { r[len++] = ')'; if(o->n == 1) r[len++] = ','; }
            r[len] = 0;
            return r;
        }
        case P_DICT: {
            size_t cap = 64, len = 0;
            char *r = (char*)amalloc(cap);
            int i;
            r[len++] = '{'; r[len] = 0;
            for(i = 0; i < o->dn; i++){
                char *k = o->keys[i], *v = pstr_of(o->vals[i]);
                size_t kl = strlen(k), vl = strlen(v);
                while(len + kl + vl + 12 > cap){
                    char *nr = (char*)amalloc(cap * 2);
                    memcpy(nr, r, len + 1); r = nr; cap *= 2;
                }
                r[len++] = '\''; memcpy(r + len, k, kl); len += kl; r[len++] = '\'';
                r[len++] = ':'; r[len++] = ' ';
                memcpy(r + len, v, vl); len += vl; r[len] = 0;
                if(i + 1 < o->dn){ r[len++] = ','; r[len++] = ' '; r[len] = 0; }
            }
            r[len++] = '}'; r[len] = 0;
            return r;
        }
        case P_FUNC: snprintf(buf, sizeof buf, "<function %", o->fname ? o->fname : "?"); return astr(buf);
        case P_BUILTIN: snprintf(buf, sizeof buf, "<built-in function %d>", o->bid); return astr(buf);
    }
    return astr("?");
}

/* ============================ tokens ============================ */
enum { T_EOF, T_NAME, T_NUM, T_STR, T_FSTR, T_NL, T_INDENT, T_DEDENT, T_OP };

typedef struct { int t; char *s; long i; double d; int isflt; } Tok;

#define MAXTOK 30000
static Tok g_tk[MAXTOK];
static int g_ntk, g_tp;

static int is_id0(int c){ return isalpha(c) || c == '_'; }
static int is_id(int c){ return isalnum(c) || c == '_'; }

static void add_tok(int t, const char *s, size_t n, long iv, double dv, int isflt){
    if(g_ntk >= MAXTOK) return;
    g_tk[g_ntk].t = t;
    g_tk[g_ntk].s = s ? astrn(s, n) : NULL;
    g_tk[g_ntk].i = iv;
    g_tk[g_ntk].d = dv;
    g_tk[g_ntk].isflt = isflt;
    g_ntk++;
}

static void tokenize(const char *src){
    const char *p = src;
    int indents[64]; int nind = 0;
    int depth = 0;
    int line_start = 1;
    indents[0] = 0;
    g_ntk = 0; g_tp = 0;
    while(*p){
        /* indentation is meaningful only at a real physical line start */
        if(line_start && depth == 0){
            int col = 0;
            const char *q = p;
            while(*q == ' ' || *q == '\t'){ col += (*q == '\t') ? 4 : 1; q++; }
            if(*q == '#' || *q == '\n' || *q == '\r' || *q == 0){
                while(*q && *q != '\n') q++;
                if(*q == '\n') q++;
                p = q;
                continue;                 /* still at line start */
            }
            if(col > indents[nind]){
                if(nind < 63){ indents[++nind] = col; add_tok(T_INDENT, NULL, 0, 0, 0, 0); }
            } else {
                while(nind > 0 && col < indents[nind]){ nind--; add_tok(T_DEDENT, NULL, 0, 0, 0, 0); }
            }
            p = q;
            line_start = 0;
        }
        if(!*p) break;
        if(*p == ' ' || *p == '\t'){ p++; continue; }
        if(*p == '#'){ while(*p && *p != '\n') p++; continue; }
        if(*p == '\n'){
            if(depth == 0){ add_tok(T_NL, NULL, 0, 0, 0, 0); line_start = 1; }
            p++;
            continue;
        }
        if(*p == '\r'){ p++; continue; }
        if(*p == '\\' && p[1] == '\n'){ p += 2; continue; }

        if((*p == 'f' || *p == 'F') && (p[1] == '"' || p[1] == '\'')){
            char quote = p[1];
            char fbuf[16384]; int fn = 0;
            p += 2;
            while(*p && *p != quote && fn < 16383){
                if(*p == '\\' && p[1]){
                    p++;
                    switch(*p){
                        case 'n': fbuf[fn++] = '\n'; break;
                        case 't': fbuf[fn++] = '\t'; break;
                        case '\\': fbuf[fn++] = '\\'; break;
                        default: fbuf[fn++] = *p; break;
                    }
                    p++;
                    continue;
                }
                fbuf[fn++] = *p++;
            }
            fbuf[fn] = 0;
            if(*p == quote) p++;
            add_tok(T_FSTR, fbuf, (size_t)fn, 0, 0, 0);
            continue;
        }
        if(*p == '"' || *p == '\''){
            char quote = *p++;
            char buf[16384]; int n = 0;
            while(*p && *p != quote && n < 16383){
                if(*p == '\\' && p[1]){
                    p++;
                    switch(*p){
                        case 'n': buf[n++] = '\n'; break;
                        case 't': buf[n++] = '\t'; break;
                        case 'r': buf[n++] = '\r'; break;
                        case '\\': buf[n++] = '\\'; break;
                        case '\'': buf[n++] = '\''; break;
                        case '"': buf[n++] = '"'; break;
                        default: buf[n++] = *p; break;
                    }
                    p++;
                } else buf[n++] = *p++;
            }
            if(*p == quote) p++;
            add_tok(T_STR, buf, (size_t)n, 0, 0, 0);
            continue;
        }
        if(isdigit((unsigned char)*p)){
            char buf[64]; int n = 0; int isflt = 0;
            while(isdigit((unsigned char)*p) && n < 63) buf[n++] = *p++;
            if(*p == '.' && isdigit((unsigned char)p[1])){
                isflt = 1; buf[n++] = '.'; p++;
                while(isdigit((unsigned char)*p) && n < 63) buf[n++] = *p++;
            }
            if(*p == 'e' || *p == 'E'){
                const char *save = p; int m = n;
                buf[n++] = *p++;
                if(*p == '+' || *p == '-') buf[n++] = *p++;
                if(isdigit((unsigned char)*p)){ isflt = 1; while(isdigit((unsigned char)*p) && n < 63) buf[n++] = *p++; }
                else { p = save; n = m; }
            }
            buf[n] = 0;
            add_tok(T_NUM, buf, (size_t)n, atol(buf), atof(buf), isflt);
            continue;
        }
        if(is_id0((unsigned char)*p)){
            char buf[256]; int n = 0;
            while(is_id((unsigned char)*p) && n < 255) buf[n++] = *p++;
            buf[n] = 0;
            add_tok(T_NAME, buf, (size_t)n, 0, 0, 0);
            continue;
        }
        {
            static const char *ops2[] = {"==","!=","<=",">=","**","//","+=","-=","*=","/=","%=",0};
            int i, matched = 0;
            for(i = 0; ops2[i]; i++){
                if(!strncmp(p, ops2[i], 2)){
                    add_tok(T_OP, ops2[i], 2, 0, 0, 0); p += 2; matched = 1; break;
                }
            }
            if(matched) continue;
            {
                char c = *p++;
                if(c == '(' || c == '[' || c == '{') depth++;
                if(c == ')' || c == ']' || c == '}') depth--;
                add_tok(T_OP, &c, 1, 0, 0, 0);
            }
        }
    }
    if(g_ntk && g_tk[g_ntk-1].t != T_NL) add_tok(T_NL, NULL, 0, 0, 0, 0);
    while(nind > 0){ nind--; add_tok(T_DEDENT, NULL, 0, 0, 0, 0); }
    add_tok(T_EOF, NULL, 0, 0, 0, 0);
}

/* ============================ AST ============================ */
enum {
    N_NUM, N_STR, N_NAME, N_BOOL, N_NONE,
    N_BIN, N_UN, N_CMP, N_AND, N_OR, N_NOT,
    N_CALL, N_INDEX, N_SLICE, N_ATTR, N_LIST, N_TUPLE, N_DICT,
    N_ASSIGN, N_AUG, N_IF, N_WHILE, N_FOR, N_DEF, N_RETURN,
    N_BREAK, N_CONTINUE, N_PASS, N_EXPR, N_BLOCK,
    N_LISTCOMP, N_DICTCOMP, N_FSTR, N_CLASS, N_TRY, N_RAISE, N_IMPORT
};

struct Node {
    int k;
    long i; double d; char *s;
    Node *a, *b, *c, *e_;
    Node **kids; int n;
};

static Node *mk(int k){
    Node *n = (Node*)amalloc(sizeof(Node));
    memset(n, 0, sizeof *n);
    n->k = k;
    return n;
}
static Node *mk1(int k, Node *a){ Node *n = mk(k); n->a = a; return n; }

/* ============================ parser ============================ */
static Node *parse_expr(void);
static Node *parse_expr_nt(void);
static Node *parse_suite(void);

static Tok *cur(void){ return &g_tk[g_tp]; }
static int is_op(const char *s){ return cur()->t == T_OP && cur()->s && !strcmp(cur()->s, s); }
static int is_name(const char *s){ return cur()->t == T_NAME && cur()->s && !strcmp(cur()->s, s); }
static void expect_op(const char *s){ if(is_op(s)) g_tp++; }
static void skip_nl(void){ while(cur()->t == T_NL) g_tp++; }

static void push_kid(Node *n, Node *k){
    Node **nk = (Node**)amalloc(sizeof(Node*) * (size_t)(n->n + 1));
    if(n->kids) memcpy(nk, n->kids, sizeof(Node*) * (size_t)n->n);
    nk[n->n++] = k;
    n->kids = nk;
}

static Node *parse_atom(void){
    Tok *t = cur();
    if(t->t == T_NUM){
        Node *n = mk(N_NUM);
        n->i = t->i; n->d = t->d;
        n->s = t->isflt ? astr("f") : NULL;
        g_tp++;
        return n;
    }
    if(t->t == T_STR){ Node *n = mk(N_STR); n->s = t->s; g_tp++; return n; }
    if(t->t == T_FSTR){ Node *n = mk(N_FSTR); n->s = t->s; g_tp++; return n; }
    if(t->t == T_NAME){
        if(!strcmp(t->s, "lambda")){
            /* lambda params ": " expression  -> a function node */
            Node *n = mk(N_DEF);
            int cap = 8;
            n->s = astr("<lambda>");
            n->kids = (Node**)amalloc(sizeof(Node*) * (size_t)cap);
            n->n = 0;
            g_tp++;
            while(!is_op(":") && cur()->t != T_EOF){
                Node *p = mk(N_NAME);
                if(cur()->t == T_NAME){ p->s = cur()->s; g_tp++; }
                if(is_op("=")){ g_tp++; p->a = parse_expr(); }
                if(n->n >= cap){
                    Node **nk;
                    cap *= 2;
                    nk = (Node**)amalloc(sizeof(Node*) * (size_t)cap);
                    memcpy(nk, n->kids, sizeof(Node*) * (size_t)n->n);
                    n->kids = nk;
                }
                n->kids[n->n++] = p;
                if(is_op(",")){ g_tp++; continue; }
                break;
            }
            expect_op(":");
            {
                Node *blk = mk(N_BLOCK);
                Node *ret = mk(N_RETURN);
                ret->a = parse_expr();
                push_kid(blk, ret);
                n->b = blk;
            }
            return n;
        }
        if(!strcmp(t->s, "True")){ Node *n = mk(N_BOOL); n->i = 1; g_tp++; return n; }
        if(!strcmp(t->s, "False")){ Node *n = mk(N_BOOL); n->i = 0; g_tp++; return n; }
        if(!strcmp(t->s, "None")){ g_tp++; return mk(N_NONE); }
        {
            Node *n = mk(N_NAME);
            n->s = t->s;
            g_tp++;
            return n;
        }
    }
    if(is_op("(")){
        Node *n;
        g_tp++;
        if(is_op(")")){ g_tp++; return mk(N_TUPLE); }
        n = parse_expr();
        if(is_op(",")){
            Node *tup = mk(N_TUPLE);
            push_kid(tup, n);
            while(is_op(",")){ g_tp++; if(is_op(")")) break; push_kid(tup, parse_expr()); }
            expect_op(")");
            return tup;
        }
        expect_op(")");
        return n;
    }
    if(is_op("[")){
        Node *n = mk(N_LIST);
        g_tp++;
        if(is_op("]")){ g_tp++; return n; }
        {
            Node *first = parse_expr();
            if(is_name("for")){
                /* [expr for var in iterable if cond] */
                Node *c = mk(N_LISTCOMP);
                c->a = first;
                g_tp++;
                if(cur()->t == T_NAME){ c->s = cur()->s; g_tp++; }
                if(is_name("in")) g_tp++;
                c->b = parse_expr_nt();
                if(is_name("if")){ g_tp++; c->c = parse_expr_nt(); }
                expect_op("]");
                return c;
            }
            push_kid(n, first);
        }
        while(is_op(",")){
            g_tp++;
            if(is_op("]")) break;
            push_kid(n, parse_expr());
        }
        expect_op("]");
        return n;
    }
    if(is_op("{")){
        Node *n = mk(N_DICT);
        g_tp++;
        if(is_op("}")){ g_tp++; return n; }
        {
            Node *k = parse_expr();
            expect_op(":");
            {
                Node *v = parse_expr();
                if(is_name("for")){
                    /* {k: v for var in iterable if cond} */
                    Node *c = mk(N_DICTCOMP);
                    c->a = k; c->b = v;
                    g_tp++;
                    if(cur()->t == T_NAME){ c->s = cur()->s; g_tp++; }
                    if(is_name("in")) g_tp++;
                    c->c = parse_expr_nt();
                    if(is_name("if")){ g_tp++; c->e_ = parse_expr_nt(); }
                    expect_op("}");
                    return c;
                }
                push_kid(n, k);
                push_kid(n, v);
            }
        }
        while(is_op(",")){
            g_tp++;
            if(is_op("}")) break;
            {
                Node *k2 = parse_expr();
                expect_op(":");
                push_kid(n, k2);
                push_kid(n, parse_expr());
            }
        }
        expect_op("}");
        return n;
    }
    g_tp++;
    return mk(N_NONE);
}

static Node *parse_postfix(void){
    Node *n = parse_atom();
    for(;;){
        if(is_op("(")){
            Node *call = mk(N_CALL);
            call->a = n;
            g_tp++;
            while(!is_op(")") && cur()->t != T_EOF){
                if(cur()->t == T_NAME && g_tk[g_tp+1].t == T_OP && g_tk[g_tp+1].s
                   && !strcmp(g_tk[g_tp+1].s, "=")
                   && !(g_tk[g_tp+2].t == T_OP && g_tk[g_tp+2].s && !strcmp(g_tk[g_tp+2].s, "="))){
                    Node *kw = mk(N_ASSIGN);
                    kw->s = cur()->s;
                    g_tp += 2;
                    kw->a = parse_expr();
                    kw->i = 1;   /* keyword marker */
                    push_kid(call, kw);
                } else {
                    push_kid(call, parse_expr());
                }
                if(is_op(",")){ g_tp++; continue; }
                break;
            }
            expect_op(")");
            n = call;
            continue;
        }
        if(is_op("[")){
            g_tp++;
            {
                Node *ix = mk(N_INDEX);
                ix->a = n;
                if(is_op(":")){
                    Node *s = mk(N_SLICE);
                    s->a = n;
                    g_tp++;
                    s->b = is_op(":") || is_op("]") ? NULL : parse_expr();
                    if(is_op(":")){
                        g_tp++;
                        s->c = is_op("]") ? NULL : parse_expr();
                    }
                    expect_op("]");
                    n = s;
                    continue;
                }
                ix->b = parse_expr();
                if(is_op(":")){
                    Node *s = mk(N_SLICE);
                    s->a = n;
                    s->b = ix->b;
                    g_tp++;
                    s->c = is_op(":") || is_op("]") ? NULL : parse_expr();
                    expect_op("]");
                    n = s;
                    continue;
                }
                expect_op("]");
                n = ix;
                continue;
            }
        }
        if(is_op(".")){
            Node *at = mk(N_ATTR);
            at->a = n;
            g_tp++;
            if(cur()->t == T_NAME){ at->s = cur()->s; g_tp++; }
            n = at;
            continue;
        }
        break;
    }
    return n;
}

static Node *parse_unary_power(void);

static Node *parse_power(void){
    Node *base = parse_postfix();
    if(is_op("**")){
        Node *n = mk(N_BIN);
        n->s = astr("**");
        n->a = base;
        g_tp++;
        n->b = parse_unary_power();
        return n;
    }
    return base;
}

static Node *parse_unary_power(void){
    if(is_op("-") || is_op("+") || is_op("~")){
        Node *n = mk(N_UN);
        n->s = cur()->s;
        g_tp++;
        n->a = parse_unary_power();
        return n;
    }
    return parse_power();
}

static Node *parse_unary(void){
    if(is_op("-") || is_op("+") || is_op("~")){
        Node *n = mk(N_UN);
        n->s = cur()->s;
        g_tp++;
        n->a = parse_unary();
        return n;
    }
    if(is_name("not")){
        Node *n = mk(N_NOT);
        g_tp++;
        n->a = parse_unary();
        return n;
    }
    return parse_power();
}

static Node *parse_term(void){
    Node *n = parse_unary();
    while(is_op("*") || is_op("/") || is_op("//") || is_op("%")){
        char *op = cur()->s;
        Node *b = mk(N_BIN);
        g_tp++;
        b->s = op; b->a = n; b->b = parse_unary();
        n = b;
    }
    return n;
}

static Node *parse_arith(void){
    Node *n = parse_term();
    while(is_op("+") || is_op("-")){
        char *op = cur()->s;
        Node *b = mk(N_BIN);
        g_tp++;
        b->s = op; b->a = n; b->b = parse_term();
        n = b;
    }
    return n;
}

static Node *parse_cmp(void){
    Node *n = parse_arith();
    for(;;){
        const char *op = NULL;
        if(is_op("==") || is_op("!=") || is_op("<") || is_op(">") || is_op("<=") || is_op(">=")) op = cur()->s;
        else if(is_name("in")) op = "in";
        else if(is_name("is")){
            if(g_tk[g_tp+1].t == T_NAME && g_tk[g_tp+1].s && !strcmp(g_tk[g_tp+1].s, "not")){ g_tp++; op = "is not"; }
            else op = "is";
        }
        else if(is_name("not") && g_tk[g_tp+1].t == T_NAME && g_tk[g_tp+1].s && !strcmp(g_tk[g_tp+1].s, "in")){ g_tp++; op = "not in"; }
        if(!op) break;
        {
            Node *b = mk(N_CMP);
            b->s = (char*)op;
            g_tp++;
            b->a = n; b->b = parse_arith();
            n = b;
        }
    }
    return n;
}

static Node *parse_not(void){
    if(is_name("not")){
        Node *n = mk(N_NOT);
        g_tp++;
        n->a = parse_not();
        return n;
    }
    return parse_cmp();
}

static Node *parse_and(void){
    Node *n = parse_not();
    while(is_name("and")){
        Node *b = mk(N_AND);
        g_tp++;
        b->a = n; b->b = parse_not();
        n = b;
    }
    return n;
}

/* expression without the trailing conditional: used where "if" introduces a
   filter or a statement, not a `x if c else y` */
static Node *parse_expr_nt(void){
    Node *n = parse_and();
    while(is_name("or")){
        Node *b = mk(N_OR);
        g_tp++;
        b->a = n; b->b = parse_and();
        n = b;
    }
    return n;
}

static Node *parse_expr(void){
    Node *n = parse_expr_nt();
    /* conditional expression:  x if cond else y */
    if(is_name("if")){
        Node *t = mk(N_IF);
        g_tp++;
        t->a = parse_expr();
        if(is_name("else")){
            g_tp++;
            t->b = n;
            t->c = parse_expr();
        } else {
            t->b = n;
        }
        return t;
    }
    return n;
}

/* ---------- statements ---------- */
static Node *parse_block(void){
    Node *b = mk(N_BLOCK);
    while(cur()->t != T_EOF && cur()->t != T_DEDENT){
        int before = g_tp;
        Node *s = NULL;
        if(is_name("if")){
            Node *n = mk(N_IF);
            Node *tail = n;
            g_tp++;
            n->a = parse_expr();
            expect_op(":");
            n->b = parse_suite();
            while(is_name("elif")){
                Node *e = mk(N_IF);
                g_tp++;
                e->a = parse_expr();
                expect_op(":");
                e->b = parse_suite();
                tail->c = e; tail = e;
            }
            if(is_name("else")){
                Node *e;
                g_tp++;
                expect_op(":");
                e = parse_suite();
                tail->c = e;
            }
            s = n;
        } else if(is_name("while")){
            Node *n = mk(N_WHILE);
            g_tp++;
            n->a = parse_expr();
            expect_op(":");
            n->b = parse_suite();
            s = n;
        } else if(is_name("for")){
            Node *n = mk(N_FOR);
            g_tp++;
            if(cur()->t == T_NAME){ n->s = cur()->s; g_tp++; }
            while(is_op(",")){
                Node *vn = mk(N_NAME);
                g_tp++;
                if(cur()->t == T_NAME){ vn->s = cur()->s; g_tp++; }
                push_kid(n, vn);
            }
            if(is_name("in")) g_tp++;
            n->a = parse_expr_nt();
            expect_op(":");
            n->b = parse_suite();
            s = n;
        } else if(is_name("def")){
            Node *n = mk(N_DEF);
            int cap = 8;
            g_tp++;
            if(cur()->t == T_NAME){ n->s = cur()->s; g_tp++; }
            expect_op("(");
            n->kids = (Node**)amalloc(sizeof(Node*) * (size_t)cap);
            n->n = 0;
            while(!is_op(")") && cur()->t != T_EOF){
                Node *p = mk(N_NAME);
                if(is_op("*")){ g_tp++; p->i = 1; }
                if(cur()->t == T_NAME){ p->s = cur()->s; g_tp++; }
                if(is_op("=")){ g_tp++; p->a = parse_expr(); }
                if(n->n >= cap){
                    cap *= 2;
                    {
                        Node **nk = (Node**)amalloc(sizeof(Node*) * (size_t)cap);
                        memcpy(nk, n->kids, sizeof(Node*) * (size_t)n->n);
                        n->kids = nk;
                    }
                }
                n->kids[n->n++] = p;
                if(is_op(",")){ g_tp++; continue; }
                break;
            }
            expect_op(")");
            expect_op(":");
            n->b = parse_suite();
            s = n;
        } else if(is_name("class")){
            Node *n = mk(N_CLASS);
            g_tp++;
            if(cur()->t == T_NAME){ n->s = cur()->s; g_tp++; }
            if(is_op("(")){
                Node *bases = mk(N_TUPLE);
                g_tp++;
                while(!is_op(")") && cur()->t != T_EOF){
                    Node *b = mk(N_NAME);
                    if(cur()->t == T_NAME){ b->s = cur()->s; g_tp++; push_kid(bases, b); }
                    else g_tp++;
                    if(is_op(",")){ g_tp++; continue; }
                    break;
                }
                g_tp++;
                n->a = bases;
            }
            expect_op(":");
            n->b = parse_suite();
            s = n;
        } else if(is_name("try")){
            Node *n = mk(N_TRY);
            g_tp++;
            expect_op(":");
            n->a = parse_suite();
            if(is_name("except")){
                g_tp++;
                if(is_op("(")){ while(!is_op(")") && cur()->t != T_EOF) g_tp++; g_tp++; }
                else if(cur()->t == T_NAME) g_tp++;
                if(is_name("as")){ g_tp++; if(cur()->t == T_NAME) g_tp++; }
                expect_op(":");
                n->b = parse_suite();
            }
            if(is_name("finally")){
                g_tp++;
                expect_op(":");
                n->c = parse_suite();
            }
            s = n;
        } else if(is_name("raise")){
            Node *n = mk(N_RAISE);
            g_tp++;
            if(cur()->t != T_NL && cur()->t != T_EOF && cur()->t != T_DEDENT) n->a = parse_expr();
            s = n;
        } else if(is_name("return")){
            Node *n = mk(N_RETURN);
            g_tp++;
            if(cur()->t != T_NL && cur()->t != T_EOF && cur()->t != T_DEDENT) n->a = parse_expr();
            s = n;
        } else if(is_name("break")){ s = mk(N_BREAK); g_tp++; }
        else if(is_name("continue")){ s = mk(N_CONTINUE); g_tp++; }
        else if(is_name("pass")){ s = mk(N_PASS); g_tp++; }
        else if(is_name("global") || is_name("nonlocal")){
            g_tp++;
            while(cur()->t == T_NAME) g_tp++;
            s = mk(N_PASS);
        } else if(is_name("import") || is_name("from")){
            Node *n = mk(N_IMPORT);
            g_tp++;
            if(cur()->t == T_NAME){ n->s = cur()->s; g_tp++; }
            while(is_op(".")){
                Node *sub = mk(N_NAME);
                g_tp++;
                if(cur()->t == T_NAME){ sub->s = cur()->s; g_tp++; if(!n->a) n->a = sub; else push_kid(n, sub); }
            }
            while(cur()->t != T_NL && cur()->t != T_EOF && cur()->t != T_DEDENT){
                if(cur()->t == T_NAME && cur()->s && !strcmp(cur()->s, "as")){ g_tp++; if(cur()->t == T_NAME){ n->s = cur()->s; g_tp++; } continue; }
                g_tp++;
            }
            s = n;
        } else {
            Node *e = parse_expr();
            if(is_op(",")){
                Node *t = mk(N_TUPLE);
                push_kid(t, e);
                while(is_op(",")){
                    g_tp++;
                    if(is_op("=")) break;
                    push_kid(t, parse_expr());
                }
                e = t;
            }
            if(is_op("=")){
                Node *as = mk(N_ASSIGN);
                as->a = e;
                g_tp++;
                as->b = parse_expr();
                if(is_op(",")){
                    Node *rt = mk(N_TUPLE);
                    push_kid(rt, as->b);
                    while(is_op(",")){
                        g_tp++;
                        if(cur()->t == T_NL || cur()->t == T_EOF || cur()->t == T_DEDENT) break;
                        push_kid(rt, parse_expr());
                    }
                    as->b = rt;
                }
                s = as;
            } else if(is_op("+=") || is_op("-=") || is_op("*=") || is_op("/=") || is_op("%=")){
                Node *as = mk(N_AUG);
                as->s = astrn(cur()->s, strlen(cur()->s) - 1);
                as->a = e;
                g_tp++;
                as->b = parse_expr();
                s = as;
            } else {
                s = mk1(N_EXPR, e);
            }
        }
        if(s) push_kid(b, s);
        skip_nl();
        if(g_tp == before) g_tp++;
    }
    return b;
}

static Node *parse_suite(void){
    if(cur()->t == T_NL){
        skip_nl();
        if(cur()->t == T_INDENT){
            Node *b;
            g_tp++;
            b = parse_block();
            if(cur()->t == T_DEDENT) g_tp++;
            return b;
        }
        return mk(N_BLOCK);
    }
    {
        Node *b = mk(N_BLOCK);
        if(is_name("return")){
            Node *n = mk(N_RETURN);
            g_tp++;
            if(cur()->t != T_NL && cur()->t != T_EOF && cur()->t != T_DEDENT) n->a = parse_expr();
            push_kid(b, n);
            return b;
        }
        if(is_name("break")){ g_tp++; push_kid(b, mk(N_BREAK)); return b; }
        if(is_name("continue")){ g_tp++; push_kid(b, mk(N_CONTINUE)); return b; }
        if(is_name("pass")){ g_tp++; push_kid(b, mk(N_PASS)); return b; }
        {
            Node *e = parse_expr();
            Node *s;
            if(is_op(",")){
                Node *t = mk(N_TUPLE);
                push_kid(t, e);
                while(is_op(",")){
                    g_tp++;
                    if(is_op("=")) break;
                    push_kid(t, parse_expr());
                }
                e = t;
            }
            if(is_op("=")){ s = mk(N_ASSIGN); s->a = e; g_tp++; s->b = parse_expr();
                if(is_op(",")){
                    Node *rt = mk(N_TUPLE);
                    push_kid(rt, s->b);
                    while(is_op(",")){
                        g_tp++;
                        if(cur()->t == T_NL || cur()->t == T_EOF || cur()->t == T_DEDENT) break;
                        push_kid(rt, parse_expr());
                    }
                    s->b = rt;
                }
            }
            else if(is_op("+=") || is_op("-=") || is_op("*=") || is_op("/=")){
                s = mk(N_AUG); s->s = astrn(cur()->s, strlen(cur()->s) - 1); s->a = e; g_tp++; s->b = parse_expr();
            } else s = mk1(N_EXPR, e);
            push_kid(b, s);
        }
        return b;
    }
}

static Node *parse_program(void){
    Node *b = mk(N_BLOCK);
    skip_nl();
    while(cur()->t != T_EOF){
        int before = g_tp;
        Node *blk = parse_block();
        int i;
        for(i = 0; i < blk->n; i++) push_kid(b, blk->kids[i]);
        skip_nl();
        if(g_tp == before) g_tp++;
    }
    return b;
}

/* ============================ environment ============================ */
static Env *g_globals;
static int g_sig;          /* 0 none, 1 break, 2 continue, 3 return */
static PObj *g_ret;

static Env *env_new(Env *parent){
    Env *e = (Env*)amalloc(sizeof(Env));
    e->parent = parent; e->n = 0; e->cap = 8;
    e->names = (char**)amalloc(sizeof(char*) * 8);
    e->vals = (PObj**)amalloc(sizeof(PObj*) * 8);
    return e;
}
static PObj *env_get(Env *e, const char *n){
    Env *q;
    for(q = e; q; q = q->parent){
        int i;
        for(i = 0; i < q->n; i++) if(!strcmp(q->names[i], n)) return q->vals[i];
    }
    return NULL;
}
static void env_def(Env *e, const char *n, PObj *v){
    int i;
    for(i = 0; i < e->n; i++) if(!strcmp(e->names[i], n)){ e->vals[i] = v; return; }
    if(e->n >= e->cap){
        int nc = e->cap * 2;
        char **nn = (char**)amalloc(sizeof(char*) * (size_t)nc);
        PObj **nv = (PObj**)amalloc(sizeof(PObj*) * (size_t)nc);
        memcpy(nn, e->names, sizeof(char*) * (size_t)e->n);
        memcpy(nv, e->vals, sizeof(PObj*) * (size_t)e->n);
        e->names = nn; e->vals = nv; e->cap = nc;
    }
    e->names[e->n] = astr(n); e->vals[e->n] = v; e->n++;
}
static void env_set(Env *e, const char *n, PObj *v){
    Env *q;
    for(q = e; q; q = q->parent){
        int i;
        for(i = 0; i < q->n; i++) if(!strcmp(q->names[i], n)){ q->vals[i] = v; return; }
    }
    env_def(e, n, v);
}

/* ============================ builtins ============================ */
enum {
    B_PRINT = 1, B_LEN, B_RANGE, B_STR, B_INT, B_FLOAT, B_ABS, B_MIN, B_MAX,
    B_SUM, B_SORTED, B_LIST, B_DICT, B_TUPLE, B_BOOL, B_ROUND, B_TYPE,
    B_ENUMERATE, B_ZIP, B_CHR, B_ORD, B_INPUT,
    B_DIVMOD, B_ALL, B_ANY, B_ISINSTANCE, B_MAP, B_FILTER,
    B_SQRT, B_FLOOR, B_CEIL, B_FABS
};

static int builtin_id(const char *n){
    static const char *names[] = {
        "print","len","range","str","int","float","abs","min","max",
        "sum","sorted","list","dict","tuple","bool","round","type",
        "enumerate","zip","chr","ord","input",
        "divmod","all","any","isinstance","map","filter","sqrt","floor","ceil","fabs",0
    };
    int i;
    for(i = 0; names[i]; i++) if(!strcmp(n, names[i])) return i + 1;
    return 0;
}

static int p_equal(PObj *a, PObj *b){
    if(!a || !b) return a == b;
    if((a->t == P_INT || a->t == P_FLOAT || a->t == P_BOOL) &&
       (b->t == P_INT || b->t == P_FLOAT || b->t == P_BOOL))
        return numv(a) == numv(b);
    if(a->t != b->t) return 0;
    switch(a->t){
        case P_NONE: return 1;
        case P_STR: return !strcmp(a->s ? a->s : "", b->s ? b->s : "");
        case P_LIST: case P_TUPLE: {
            int i;
            if(a->n != b->n) return 0;
            for(i = 0; i < a->n; i++) if(!p_equal(a->items[i], b->items[i])) return 0;
            return 1;
        }
        case P_DICT: {
            int i;
            if(a->dn != b->dn) return 0;
            for(i = 0; i < a->dn; i++){
                PObj *v = dict_get(b, a->keys[i]);
                if(!v || !p_equal(a->vals[i], v)) return 0;
            }
            return 1;
        }
        default: return a == b;
    }
}

static PObj *eval(Node *n, Env *env);
static PObj *call_value(PObj *f, PObj **args, int na, char **kwn, PObj **kwv, int nkw);

/* ---------- methods ---------- */
static PObj *call_method(PObj *r, const char *name, PObj **args, int na){
    if(!r) r = g_none;
    if(r->t == P_STR){
        const char *s = r->s ? r->s : "";
        if(!strcmp(name, "upper")){
            char *b = astr(s); size_t i;
            for(i = 0; b[i]; i++) b[i] = (char)toupper((unsigned char)b[i]);
            return pstr(b);
        }
        if(!strcmp(name, "lower")){
            char *b = astr(s); size_t i;
            for(i = 0; b[i]; i++) b[i] = (char)tolower((unsigned char)b[i]);
            return pstr(b);
        }
        if(!strcmp(name, "strip")){
            const char *a = s, *e = s + strlen(s);
            while(*a && isspace((unsigned char)*a)) a++;
            while(e > a && isspace((unsigned char)e[-1])) e--;
            return pstrn(a, (size_t)(e - a));
        }
        if(!strcmp(name, "split")){
            PObj *l = plist();
            if(na > 0 && args[0]->t == P_STR){
                const char *sep = args[0]->s;
                const char *q = s, *hit;
                size_t sl = strlen(sep);
                if(!sl){ list_push(l, pstr(s)); return l; }
                while((hit = strstr(q, sep)) != NULL){
                    list_push(l, pstrn(q, (size_t)(hit - q)));
                    q = hit + sl;
                }
                list_push(l, pstr(q));
            } else {
                const char *q = s;
                while(*q){
                    const char *st;
                    while(*q && isspace((unsigned char)*q)) q++;
                    if(!*q) break;
                    st = q;
                    while(*q && !isspace((unsigned char)*q)) q++;
                    list_push(l, pstrn(st, (size_t)(q - st)));
                }
            }
            return l;
        }
        if(!strcmp(name, "join")){
            if(na > 0 && args[0]->t == P_LIST){
                size_t cap = 64, len = 0;
                char *b = (char*)amalloc(cap);
                int i;
                b[0] = 0;
                for(i = 0; i < args[0]->n; i++){
                    char *e = pstr_of(args[0]->items[i]);
                    size_t el = strlen(e), sl = strlen(s);
                    while(len + el + sl + 2 > cap){
                        char *nb = (char*)amalloc(cap * 2);
                        memcpy(nb, b, len + 1); b = nb; cap *= 2;
                    }
                    if(i){ memcpy(b + len, s, sl); len += sl; }
                    memcpy(b + len, e, el); len += el; b[len] = 0;
                }
                return pstr(b);
            }
            return pstr("");
        }
        if(!strcmp(name, "replace") && na >= 2){
            const char *from = args[0]->s ? args[0]->s : "";
            const char *to = args[1]->s ? args[1]->s : "";
            size_t fl = strlen(from), tl = strlen(to), sl = strlen(s);
            size_t cap = sl + 64, len = 0;
            char *b = (char*)amalloc(cap);
            const char *q = s;
            b[0] = 0;
            if(!fl) return pstr(s);
            while(*q){
                const char *hit = strstr(q, from);
                if(!hit){
                    size_t rl = strlen(q);
                    while(len + rl + 1 > cap){ char *nb = (char*)amalloc(cap * 2); memcpy(nb, b, len + 1); b = nb; cap *= 2; }
                    memcpy(b + len, q, rl); len += rl; b[len] = 0;
                    break;
                }
                {
                    size_t pre = (size_t)(hit - q);
                    while(len + pre + tl + 1 > cap){ char *nb = (char*)amalloc(cap * 2); memcpy(nb, b, len + 1); b = nb; cap *= 2; }
                    memcpy(b + len, q, pre); len += pre;
                    memcpy(b + len, to, tl); len += tl; b[len] = 0;
                    q = hit + fl;
                }
            }
            return pstr(b);
        }
        if(!strcmp(name, "startswith") && na >= 1) return pboolv(!strncmp(s, args[0]->s ? args[0]->s : "", strlen(args[0]->s ? args[0]->s : "")));
        if(!strcmp(name, "endswith") && na >= 1){
            size_t sl = strlen(s), al = strlen(args[0]->s ? args[0]->s : "");
            if(al > sl) return g_false;
            return pboolv(!strcmp(s + sl - al, args[0]->s ? args[0]->s : ""));
        }
        if(!strcmp(name, "find") && na >= 1){
            const char *hit = strstr(s, args[0]->s ? args[0]->s : "");
            return pint(hit ? (long)(hit - s) : -1);
        }
        if(!strcmp(name, "count") && na >= 1){
            const char *from = args[0]->s ? args[0]->s : "";
            size_t fl = strlen(from);
            long cnt = 0;
            const char *q = s;
            if(!fl) return pint(0);
            while((q = strstr(q, from)) != NULL){ cnt++; q += fl; }
            return pint(cnt);
        }
        if(!strcmp(name, "format")){
            /* minimal "{}" substitution */
            size_t cap = strlen(s) + 64, len = 0;
            char *b = (char*)amalloc(cap);
            const char *q = s; int ai = 0;
            b[0] = 0;
            while(*q){
                if(q[0] == '{' && q[1] == '}'){
                    char *v = (ai < na) ? pstr_of(args[ai++]) : astr("");
                    size_t vl = strlen(v);
                    while(len + vl + 1 > cap){ char *nb = (char*)amalloc(cap * 2); memcpy(nb, b, len + 1); b = nb; cap *= 2; }
                    memcpy(b + len, v, vl); len += vl; b[len] = 0;
                    q += 2;
                } else b[len++] = *q++;
            }
            b[len] = 0;
            return pstr(b);
        }
        return g_none;
    }
    if(r->t == P_LIST){
        if(!strcmp(name, "append") && na >= 1){ list_push(r, args[0]); return g_none; }
        if(!strcmp(name, "extend") && na >= 1 && args[0]->t == P_LIST){
            int i; for(i = 0; i < args[0]->n; i++) list_push(r, args[0]->items[i]);
            return g_none;
        }
        if(!strcmp(name, "pop")){
            long idx = (na >= 1) ? args[0]->i : (long)r->n - 1;
            PObj *v;
            int i;
            if(r->n == 0) return g_none;
            if(idx < 0) idx += r->n;
            if(idx < 0 || idx >= r->n) return g_none;
            v = r->items[idx];
            for(i = (int)idx; i + 1 < r->n; i++) r->items[i] = r->items[i+1];
            r->n--;
            return v;
        }
        if(!strcmp(name, "insert") && na >= 2){
            long idx = args[0]->i;
            int i;
            if(idx < 0) idx = 0;
            if(idx > r->n) idx = r->n;
            list_push(r, g_none);
            for(i = r->n - 1; i > (int)idx; i--) r->items[i] = r->items[i-1];
            r->items[idx] = args[1];
            return g_none;
        }
        if(!strcmp(name, "remove") && na >= 1){
            int i;
            for(i = 0; i < r->n; i++) if(p_equal(r->items[i], args[0])){
                int j; for(j = i; j + 1 < r->n; j++) r->items[j] = r->items[j+1];
                r->n--; return g_none;
            }
            return g_none;
        }
        if(!strcmp(name, "index") && na >= 1){
            int i;
            for(i = 0; i < r->n; i++) if(p_equal(r->items[i], args[0])) return pint(i);
            return pint(-1);
        }
        if(!strcmp(name, "count") && na >= 1){
            long c = 0; int i;
            for(i = 0; i < r->n; i++) if(p_equal(r->items[i], args[0])) c++;
            return pint(c);
        }
        if(!strcmp(name, "reverse")){
            int i, j;
            for(i = 0, j = r->n - 1; i < j; i++, j--){ PObj *t = r->items[i]; r->items[i] = r->items[j]; r->items[j] = t; }
            return g_none;
        }
        if(!strcmp(name, "sort")){
            int i, j;
            for(i = 0; i < r->n; i++)
                for(j = i + 1; j < r->n; j++){
                    int cmp;
                    PObj *a = r->items[i], *b = r->items[j];
                    if(a->t == P_STR || b->t == P_STR) cmp = strcmp(a->s ? a->s : "", b->s ? b->s : "");
                    else cmp = (numv(a) > numv(b)) - (numv(a) < numv(b));
                    if(cmp > 0){ PObj *t = r->items[i]; r->items[i] = r->items[j]; r->items[j] = t; }
                }
            return g_none;
        }
        return g_none;
    }
    if(r->t == P_DICT){
        if(!strcmp(name, "keys")){
            PObj *l = plist(); int i;
            for(i = 0; i < r->dn; i++) list_push(l, pstr(r->keys[i]));
            return l;
        }
        if(!strcmp(name, "values")){
            PObj *l = plist(); int i;
            for(i = 0; i < r->dn; i++) list_push(l, r->vals[i]);
            return l;
        }
        if(!strcmp(name, "items")){
            PObj *l = plist(); int i;
            for(i = 0; i < r->dn; i++){
                PObj *t = pnew(P_TUPLE);
                t->items = (PObj**)amalloc(sizeof(PObj*) * 2);
                t->items[0] = pstr(r->keys[i]); t->items[1] = r->vals[i]; t->n = 2; t->cap = 2;
                list_push(l, t);
            }
            return l;
        }
        if(!strcmp(name, "get") && na >= 1){
            PObj *v = dict_get(r, args[0]->s ? args[0]->s : "");
            if(v) return v;
            return (na >= 2) ? args[1] : g_none;
        }
        if(!strcmp(name, "pop") && na >= 1){
            const char *k = args[0]->s ? args[0]->s : "";
            int i;
            for(i = 0; i < r->dn; i++) if(!strcmp(r->keys[i], k)){
                PObj *v = r->vals[i];
                int j; for(j = i; j + 1 < r->dn; j++){ r->keys[j] = r->keys[j+1]; r->vals[j] = r->vals[j+1]; }
                r->dn--;
                return v;
            }
            return (na >= 2) ? args[1] : g_none;
        }
        return g_none;
    }
    return g_none;
}

/* ---------- builtin dispatch ---------- */
static PObj *call_builtin(int bid, PObj **args, int na, PObj **kwv, char **kwn, int nkw){
    switch(bid){
        case B_PRINT: {
            const char *sep = " ", *end = "\n";
            int i;
            for(i = 0; i < nkw; i++){
                if(!strcmp(kwn[i], "sep") && kwv[i]->t == P_STR) sep = kwv[i]->s;
                if(!strcmp(kwn[i], "end") && kwv[i]->t == P_STR) end = kwv[i]->s;
            }
            for(i = 0; i < na; i++){
                char *s = pstr_of(args[i]);
                if(i) fputs(sep, stdout);
                fputs(s, stdout);
            }
            fputs(end, stdout);
            return g_none;
        }
        case B_LEN:
            if(na < 1) return pint(0);
            if(args[0]->t == P_STR) return pint((long)strlen(args[0]->s ? args[0]->s : ""));
            if(args[0]->t == P_LIST || args[0]->t == P_TUPLE) return pint(args[0]->n);
            if(args[0]->t == P_DICT) return pint(args[0]->dn);
            return pint(0);
        case B_RANGE: {
            PObj *l = plist();
            long a = 0, b = 0, step = 1, v;
            if(na == 1){ b = args[0]->i; }
            else if(na >= 2){ a = args[0]->i; b = args[1]->i; if(na >= 3) step = args[2]->i; }
            if(step == 0) step = 1;
            for(v = a; (step > 0) ? (v < b) : (v > b); v += step){
                list_push(l, pint(v));
                if(l->n > 1000000) break;
            }
            return l;
        }
        case B_STR: return pstr(na ? pstr_of(args[0]) : "");
        case B_INT:
            if(na < 1) return pint(0);
            if(args[0]->t == P_STR) return pint(atol(args[0]->s));
            if(args[0]->t == P_FLOAT) return pint((long)args[0]->d);
            return pint(args[0]->i);
        case B_FLOAT:
            if(na < 1) return pflt(0);
            if(args[0]->t == P_STR) return pflt(atof(args[0]->s));
            return pflt(numv(args[0]));
        case B_ABS: return (na < 1) ? pint(0) : (args[0]->t == P_FLOAT ? pflt(fabs(args[0]->d)) : pint(labs(args[0]->i)));
        case B_MIN: {
            PObj *best; int i;
            if(na == 1 && (args[0]->t == P_LIST || args[0]->t == P_TUPLE)){
                if(!args[0]->n) return g_none;
                best = args[0]->items[0];
                for(i = 1; i < args[0]->n; i++) if(numv(args[0]->items[i]) < numv(best)) best = args[0]->items[i];
                return best;
            }
            if(!na) return g_none;
            best = args[0];
            for(i = 1; i < na; i++) if(numv(args[i]) < numv(best)) best = args[i];
            return best;
        }
        case B_MAX: {
            PObj *best; int i;
            if(na == 1 && (args[0]->t == P_LIST || args[0]->t == P_TUPLE)){
                if(!args[0]->n) return g_none;
                best = args[0]->items[0];
                for(i = 1; i < args[0]->n; i++) if(numv(args[0]->items[i]) > numv(best)) best = args[0]->items[i];
                return best;
            }
            if(!na) return g_none;
            best = args[0];
            for(i = 1; i < na; i++) if(numv(args[i]) > numv(best)) best = args[i];
            return best;
        }
        case B_SUM: {
            double s = 0; int i, anyfloat = 0;
            if(na < 1) return pint(0);
            if(args[0]->t == P_LIST || args[0]->t == P_TUPLE){
                for(i = 0; i < args[0]->n; i++){
                    if(args[0]->items[i]->t == P_FLOAT) anyfloat = 1;
                    s += numv(args[0]->items[i]);
                }
            } else s = numv(args[0]);
            return anyfloat ? pflt(s) : pint((long)s);
        }
        case B_SORTED: {
            PObj *l = plist(); int i;
            if(na >= 1){
                if(args[0]->t == P_LIST || args[0]->t == P_TUPLE){
                    for(i = 0; i < args[0]->n; i++) list_push(l, args[0]->items[i]);
                    call_method(l, "sort", NULL, 0);
                    if(nkw > 0){
                        int rv = 0, k;
                        for(k = 0; k < nkw; k++) if(kwn[k] && !strcmp(kwn[k], "reverse")) rv = truthy(kwv[k]);
                        if(rv){ int a2, b2; for(a2 = 0, b2 = l->n - 1; a2 < b2; a2++, b2--){ PObj *tmp = l->items[a2]; l->items[a2] = l->items[b2]; l->items[b2] = tmp; } }
                    }
                }
            }
            return l;
        }
        case B_DIVMOD: {
            double x = na > 0 ? numv(args[0]) : 0, y = na > 1 ? numv(args[1]) : 1;
            PObj *t = mk_tuple();
            long q, r;
            if(y == 0) return t;
            q = (long)(x / y); r = (long)(x - (double)q * y);
            list_push(t, pint(q)); list_push(t, pint(r));
            return t;
        }
        case B_ALL: {
            int i;
            if(na < 1 || !args[0]) return pboolv(1);
            for(i = 0; i < args[0]->n; i++) if(!truthy(args[0]->items[i])) return pboolv(0);
            return pboolv(1);
        }
        case B_ANY: {
            int i;
            if(na < 1 || !args[0]) return pboolv(0);
            for(i = 0; i < args[0]->n; i++) if(truthy(args[0]->items[i])) return pboolv(1);
            return pboolv(0);
        }
        case B_ISINSTANCE: {
            if(na < 2) return pboolv(0);
            if(args[1]->t == P_BUILTIN){
                switch(args[1]->bid){
                    case B_INT: return pboolv(args[0]->t == P_INT || args[0]->t == P_BOOL);
                    case B_FLOAT: return pboolv(args[0]->t == P_FLOAT);
                    case B_STR: return pboolv(args[0]->t == P_STR);
                    case B_LIST: return pboolv(args[0]->t == P_LIST);
                    case B_TUPLE: return pboolv(args[0]->t == P_TUPLE);
                    case B_DICT: return pboolv(args[0]->t == P_DICT);
                    case B_BOOL: return pboolv(args[0]->t == P_BOOL);
                    default: return pboolv(0);
                }
            }
            if(args[1]->t == P_CLASS && args[1]->s){
                static const char *tns[] = {"NoneType","bool","int","float","str","list","tuple","dict","function","builtin","class","object"};
                const char *t = tns[args[0]->t];
                if(!strcmp(t, args[1]->s)) return pboolv(1);
                if(!strcmp(args[1]->s, "int") && args[0]->t == P_BOOL) return pboolv(1);
                {
                    PObj *c = args[0]->cls;
                    int guard = 0;
                    while(c && guard++ < 32){ if(c == args[1]) return pboolv(1); c = c->cls; }
                }
            }
            return pboolv(0);
        }
        case B_MAP: {
            PObj *l = plist(); int i;
            if(na >= 2 && args[1]){
                for(i = 0; i < args[1]->n; i++){
                    PObj *a1[1]; a1[0] = args[1]->items[i];
                    list_push(l, call_value(args[0], a1, 1, NULL, NULL, 0));
                }
            }
            return l;
        }
        case B_FILTER: {
            PObj *l = plist(); int i;
            if(na >= 2 && args[1]){
                for(i = 0; i < args[1]->n; i++){
                    PObj *a1[1]; a1[0] = args[1]->items[i];
                    if(truthy(call_value(args[0], a1, 1, NULL, NULL, 0))) list_push(l, args[1]->items[i]);
                }
            }
            return l;
        }
        case B_SQRT: return pflt(na > 0 ? sqrt(numv(args[0])) : 0);
        case B_FLOOR: return pint(na > 0 ? (long)floor(numv(args[0])) : 0);
        case B_CEIL: return pint(na > 0 ? (long)ceil(numv(args[0])) : 0);
        case B_FABS: return pflt(na > 0 ? fabs(numv(args[0])) : 0);
        case B_LIST: {
            PObj *l = plist();
            if(na >= 1 && (args[0]->t == P_LIST || args[0]->t == P_TUPLE || args[0]->t == P_STR)){
                int i;
                if(args[0]->t == P_STR){
                    const char *s = args[0]->s ? args[0]->s : "";
                    while(*s){ char b[2]; b[0] = *s++; b[1] = 0; list_push(l, pstr(b)); }
                } else for(i = 0; i < args[0]->n; i++) list_push(l, args[0]->items[i]);
            }
            return l;
        }
        case B_DICT: return pdict();
        case B_TUPLE: {
            PObj *t = pnew(P_TUPLE);
            if(na >= 1 && (args[0]->t == P_LIST || args[0]->t == P_TUPLE)){
                t->items = (PObj**)amalloc(sizeof(PObj*) * (size_t)(args[0]->n ? args[0]->n : 1));
                memcpy(t->items, args[0]->items, sizeof(PObj*) * (size_t)args[0]->n);
                t->n = args[0]->n; t->cap = args[0]->n;
            }
            return t;
        }
        case B_BOOL: return pboolv(na ? truthy(args[0]) : 0);
        case B_ROUND: {
            if(na >= 2) {
                double v = numv(args[0]);
                int nd = (int)args[1]->i, i;
                for(i = 0; i < nd; i++) v *= 10.0;
                v = (double)(long)(v + (v >= 0 ? 0.5 : -0.5));
                for(i = 0; i < nd; i++) v /= 10.0;
                return pflt(v);
            }
            return pint(na ? (long)(numv(args[0]) + 0.5) : 0);
        }
        case B_TYPE: {
            static const char *tn[] = {"NoneType","bool","int","float","str","list","tuple","dict","function","builtin","class","object"};
            if(na < 1) return pstr("NoneType");
            return pstr(tn[args[0]->t]);
        }
        case B_ENUMERATE: {
            PObj *l = plist(); int i;
            if(na >= 1 && (args[0]->t == P_LIST || args[0]->t == P_TUPLE)){
                for(i = 0; i < args[0]->n; i++){
                    PObj *t = pnew(P_TUPLE);
                    t->items = (PObj**)amalloc(sizeof(PObj*) * 2);
                    t->items[0] = pint(i); t->items[1] = args[0]->items[i];
                    t->n = 2; t->cap = 2;
                    list_push(l, t);
                }
            }
            return l;
        }
        case B_ZIP: {
            PObj *l = plist(); int i, minn = 1 << 30, j;
            for(i = 0; i < na; i++) if(args[i]->n < minn) minn = args[i]->n;
            if(minn == (1 << 30)) minn = 0;
            for(i = 0; i < minn; i++){
                PObj *t = pnew(P_TUPLE);
                t->items = (PObj**)amalloc(sizeof(PObj*) * (size_t)na);
                for(j = 0; j < na; j++) t->items[j] = args[j]->items[i];
                t->n = na; t->cap = na;
                list_push(l, t);
            }
            return l;
        }
        case B_CHR: { char b[2]; b[0] = (char)(na ? args[0]->i : 0); b[1] = 0; return pstr(b); }
        case B_ORD: return pint(na && args[0]->s ? (long)(unsigned char)args[0]->s[0] : 0);
        case B_INPUT: return pstr("");
    }
    return g_none;
}

/* ---------- calling ---------- */
static PObj *call_bound(PObj *recv, PObj *fn, PObj **args, int na, char **kwn, PObj **kwv, int nkw){
    PObj *all[33];
    int i, n2 = na < 31 ? na : 31;
    all[0] = recv;
    for(i = 0; i < n2; i++) all[i + 1] = args[i];
    return call_value(fn, all, n2 + 1, kwn, kwv, nkw);
}

static PObj *call_value(PObj *f, PObj **args, int na, char **kwn, PObj **kwv, int nkw){
    if(!f) return g_none;
    if(f->t == P_BUILTIN) return call_builtin(f->bid, args, na, kwv, kwn, nkw);
    if(f->t == P_CLASS){
        PObj *inst = pnew(P_INSTANCE);
        PObj *init;
        inst->cls = f;
        inst->keys = (char**)amalloc(sizeof(char*) * 4);
        inst->vals = (PObj**)amalloc(sizeof(PObj*) * 4);
        inst->dcap = 4;
        init = class_lookup(f, "__init__");
        if(init) call_bound(inst, init, args, na, kwn, kwv, nkw);
        return inst;
    }
    if(f->t == P_FUNC){
        Env *local = env_new(f->env);
        int i;
        for(i = 0; i < f->np; i++){
            PObj *v = g_none;
            if(i < na) v = args[i];
            else if(f->defvals && f->defvals[i]) v = f->defvals[i];
            env_def(local, f->params[i], v);
        }
        if(f->hasvar){
            PObj *rest = plist();
            for(i = f->np; i < na; i++) list_push(rest, args[i]);
            env_def(local, f->vname ? f->vname : "args", rest);
        }
        {
            int save = g_sig;
            PObj *savev = g_ret;
            PObj *r;
            g_sig = 0; g_ret = NULL;
            eval(f->body, local);
            if(g_sig == 4){ r = g_none; }   /* let the caller's try/except see it */
            else {
                r = (g_sig == 3 && g_ret) ? g_ret : g_none;
                g_sig = save; g_ret = savev;
            }
            return r;
        }
    }
    return g_none;
}

/* ============================ evaluation ============================ */
static PObj *make_func(Node *n, Env *env){
    PObj *f = pnew(P_FUNC);
    int cnt = n->n, i, np = 0;
    f->fname = n->s ? n->s : astr("<lambda>");
    f->params = (char**)amalloc(sizeof(char*) * (size_t)(cnt ? cnt : 1));
    f->defvals = (PObj**)amalloc(sizeof(PObj*) * (size_t)(cnt ? cnt : 1));
    memset(f->defvals, 0, sizeof(PObj*) * (size_t)(cnt ? cnt : 1));
    for(i = 0; i < cnt; i++){
        Node *p = n->kids[i];
        if(p->i == 1){ f->hasvar = 1; f->vname = p->s; continue; }
        f->params[np] = p->s ? p->s : astr("_");
        f->defvals[np] = p->a ? eval(p->a, env) : NULL;
        np++;
    }
    f->np = np;
    f->body = n->b;
    f->env = env;
    return f;
}

static int contains(PObj *c, PObj *v){
    if(!c) return 0;
    if(c->t == P_STR){
        if(!v || v->t != P_STR) return 0;
        return strstr(c->s ? c->s : "", v->s ? v->s : "") != NULL;
    }
    if(c->t == P_LIST || c->t == P_TUPLE){
        int i;
        for(i = 0; i < c->n; i++) if(p_equal(c->items[i], v)) return 1;
        return 0;
    }
    if(c->t == P_DICT){
        if(!v) return 0;
        return dict_get(c, v->t == P_STR ? v->s : pstr_of(v)) != NULL;
    }
    return 0;
}


/* printf-style "%" formatting for strings */
static PObj *pstr_format(const char *fmt, PObj *arg){
    size_t cap = strlen(fmt) + 128, len = 0;
    char *r = (char*)amalloc(cap);
    const char *q = fmt;
    PObj *items[16]; int nitems = 0, ai = 0;
    r[0] = 0;
    if(arg && arg->t == P_TUPLE){
        int i;
        for(i = 0; i < arg->n && i < 16; i++) items[nitems++] = arg->items[i];
    } else if(arg) items[nitems++] = arg;
    while(*q){
        if(*q == '%' && q[1]){
            char tmp[512];
            q++;
            if(*q == '%'){ tmp[0] = '%'; tmp[1] = 0; q++; }
            else {
                char spec;
                while(*q && strchr("-+0 #", *q)) q++;
                while(isdigit((unsigned char)*q)) q++;
                if(*q == '.'){ q++; while(isdigit((unsigned char)*q)) q++; }
                spec = *q ? *q++ : 's';
                {
                    PObj *v = (ai < nitems) ? items[ai++] : g_none;
                    if(spec == 'd' || spec == 'i') snprintf(tmp, sizeof tmp, "%ld", (long)numv(v));
                    else if(spec == 'f' || spec == 'F') snprintf(tmp, sizeof tmp, "%f", numv(v));
                    else if(spec == 'g') snprintf(tmp, sizeof tmp, "%g", numv(v));
                    else if(spec == 'x') snprintf(tmp, sizeof tmp, "%lx", (long)numv(v));
                    else if(spec == 'o') snprintf(tmp, sizeof tmp, "%lo", (long)numv(v));
                    else snprintf(tmp, sizeof tmp, "%s", pstr_of(v));
                }
            }
            {
                size_t tl = strlen(tmp);
                while(len + tl + 1 > cap){
                    char *nr = (char*)amalloc(cap * 2);
                    memcpy(nr, r, len + 1); r = nr; cap *= 2;
                }
                memcpy(r + len, tmp, tl); len += tl; r[len] = 0;
            }
        } else {
            if(len + 2 > cap){ char *nr = (char*)amalloc(cap * 2); memcpy(nr, r, len + 1); r = nr; cap *= 2; }
            r[len++] = *q++; r[len] = 0;
        }
    }
    return pstr(r);
}

static PObj *eval_bin(const char *op, PObj *a, PObj *b){
    if(!a) a = g_none;
    if(!b) b = g_none;
    if(!strcmp(op, "+")){
        if(a->t == P_STR || b->t == P_STR){
            char *sa = pstr_of(a), *sb = pstr_of(b);
            size_t la = strlen(sa), lb = strlen(sb);
            char *r = (char*)amalloc(la + lb + 1);
            memcpy(r, sa, la); memcpy(r + la, sb, lb + 1);
            return pstr(r);
        }
        if(a->t == P_LIST && b->t == P_LIST){
            PObj *l = plist(); int i;
            for(i = 0; i < a->n; i++) list_push(l, a->items[i]);
            for(i = 0; i < b->n; i++) list_push(l, b->items[i]);
            return l;
        }
        {
            int fl = (a->t == P_FLOAT || b->t == P_FLOAT);
            double r = numv(a) + numv(b);
            return fl ? pflt(r) : pint((long)r);
        }
    }
    if(!strcmp(op, "-")){
        int fl = (a->t == P_FLOAT || b->t == P_FLOAT);
        double r = numv(a) - numv(b);
        return fl ? pflt(r) : pint((long)r);
    }
    if(!strcmp(op, "*")){
        if(a->t == P_STR && b->t == P_INT){
            long n = b->i, i;
            size_t sl = strlen(a->s ? a->s : "");
            char *r = (char*)amalloc(sl * (size_t)(n > 0 ? n : 0) + 1);
            r[0] = 0;
            for(i = 0; i < n; i++) memcpy(r + sl * (size_t)i, a->s ? a->s : "", sl);
            r[sl * (size_t)(n > 0 ? n : 0)] = 0;
            return pstr(r);
        }
        if(a->t == P_LIST && b->t == P_INT){
            PObj *l = plist(); long i, k;
            for(k = 0; k < b->i; k++) for(i = 0; i < a->n; i++) list_push(l, a->items[i]);
            return l;
        }
        {
            int fl = (a->t == P_FLOAT || b->t == P_FLOAT);
            double r = numv(a) * numv(b);
            return fl ? pflt(r) : pint((long)r);
        }
    }
    if(!strcmp(op, "/")){
        double d = numv(b);
        if(d == 0) return pflt(0);
        return pflt(numv(a) / d);
    }
    if(!strcmp(op, "//")){
        double d = numv(b);
        if(d == 0) return pint(0);
        return pint((long)floor(numv(a) / d));
    }
    if(!strcmp(op, "%")){
        if(a->t == P_STR) return pstr_format(a->s ? a->s : "", b);
        {
            long d = (long)numv(b);
            if(!d) return pint(0);
            return pint((long)numv(a) % d);
        }
    }
    if(!strcmp(op, "**")){
        double r = pow(numv(a), numv(b));
        if((a->t != P_FLOAT) && (b->t != P_FLOAT) && (numv(b) >= 0)) return pint((long)r);
        return pflt(r);
    }
    return g_none;
}

static PObj *eval(Node *n, Env *env){
    if(!n) return g_none;
    switch(n->k){
        case N_NUM: return n->s ? pflt(n->d) : pint(n->i);
        case N_STR: return pstrn(n->s ? n->s : "", n->s ? strlen(n->s) : 0);
        case N_BOOL: return pboolv(n->i != 0);
        case N_NONE: return g_none;
        case N_NAME: {
            PObj *v = env_get(env, n->s);
            if(v) return v;
            {
                int bid = builtin_id(n->s);
                if(bid){ PObj *b = pnew(P_BUILTIN); b->bid = bid; return b; }
            }
            return g_none;
        }
        case N_BLOCK: {
            int i;
            PObj *r = g_none;
            for(i = 0; i < n->n; i++){
                r = eval(n->kids[i], env);
                if(g_sig) return r;
            }
            return r;
        }
        case N_EXPR: return eval(n->a, env);
        case N_BIN: return eval_bin(n->s, eval(n->a, env), eval(n->b, env));
        case N_UN: {
            PObj *v = eval(n->a, env);
            if(n->s[0] == '-') return (v->t == P_FLOAT) ? pflt(-v->d) : pint(-v->i);
            if(n->s[0] == '+') return v;
            return pint(~v->i);
        }
        case N_NOT: return pboolv(!truthy(eval(n->a, env)));
        case N_AND: {
            PObj *a = eval(n->a, env);
            if(!truthy(a)) return a;
            return eval(n->b, env);
        }
        case N_OR: {
            PObj *a = eval(n->a, env);
            if(truthy(a)) return a;
            return eval(n->b, env);
        }
        case N_CMP: {
            PObj *a = eval(n->a, env), *b = eval(n->b, env);
            const char *op = n->s;
            if(!strcmp(op, "==")) return pboolv(p_equal(a, b));
            if(!strcmp(op, "!=")) return pboolv(!p_equal(a, b));
            if(!strcmp(op, "in")) return pboolv(contains(b, a));
            if(!strcmp(op, "not in")) return pboolv(!contains(b, a));
            if(!strcmp(op, "is")) return pboolv(a == b || p_equal(a, b));
            if(!strcmp(op, "is not")) return pboolv(!(a == b || p_equal(a, b)));
            {
                int c;
                if(a->t == P_STR || b->t == P_STR) c = strcmp(pstr_of(a), pstr_of(b));
                else { double x = numv(a), y = numv(b); c = (x > y) - (x < y); }
                if(!strcmp(op, "<")) return pboolv(c < 0);
                if(!strcmp(op, ">")) return pboolv(c > 0);
                if(!strcmp(op, "<=")) return pboolv(c <= 0);
                if(!strcmp(op, ">=")) return pboolv(c >= 0);
            }
            return g_false;
        }
        case N_LISTCOMP: {
            PObj *it = eval(n->b, env);
            PObj *l = plist();
            Env *sub = env_new(env);
            int i;
            if(!it || !n->s) return l;
            for(i = 0; i < it->n; i++){
                env_def(sub, n->s, it->items[i]);
                if(n->c && !truthy(eval(n->c, sub))) continue;
                list_push(l, eval(n->a, sub));
            }
            return l;
        }
        case N_DICTCOMP: {
            PObj *it = eval(n->c, env);
            PObj *d = pdict();
            Env *sub = env_new(env);
            int i;
            if(!it || !n->s) return d;
            for(i = 0; i < it->n; i++){
                env_def(sub, n->s, it->items[i]);
                if(n->e_ && !truthy(eval(n->e_, sub))) continue;
                dict_set(d, pstr_of(eval(n->a, sub)), eval(n->b, sub));
            }
            return d;
        }
        case N_LIST: {
            PObj *l = plist(); int i;
            for(i = 0; i < n->n; i++) list_push(l, eval(n->kids[i], env));
            return l;
        }
        case N_TUPLE: {
            PObj *t = pnew(P_TUPLE);
            if(n->n){
                int i;
                t->items = (PObj**)amalloc(sizeof(PObj*) * (size_t)n->n);
                for(i = 0; i < n->n; i++) t->items[i] = eval(n->kids[i], env);
                t->n = n->n; t->cap = n->n;
            }
            return t;
        }
        case N_DICT: {
            PObj *d = pdict(); int i;
            for(i = 0; i + 1 < n->n; i += 2){
                PObj *k = eval(n->kids[i], env);
                dict_set(d, pstr_of(k), eval(n->kids[i+1], env));
            }
            return d;
        }
        case N_INDEX: {
            PObj *c = eval(n->a, env);
            PObj *ix = eval(n->b, env);
            if(!c) return g_none;
            if(c->t == P_LIST || c->t == P_TUPLE){
                long i = ix->i;
                if(i < 0) i += c->n;
                if(i < 0 || i >= c->n) return g_none;
                return c->items[i];
            }
            if(c->t == P_STR){
                long i = ix->i;
                long L = (long)strlen(c->s ? c->s : "");
                if(i < 0) i += L;
                if(i < 0 || i >= L) return pstr("");
                return pstrn(c->s + i, 1);
            }
            if(c->t == P_DICT){
                PObj *v = dict_get(c, ix->t == P_STR ? ix->s : pstr_of(ix));
                return v ? v : g_none;
            }
            return g_none;
        }
        case N_SLICE: {
            PObj *c = eval(n->a, env);
            long L, a = 0, b;
            long i, j;
            if(!c) return g_none;
            L = (c->t == P_STR) ? (long)strlen(c->s ? c->s : "") : (long)c->n;
            b = L;
            if(n->b){ a = eval(n->b, env)->i; if(a < 0) a += L; if(a < 0) a = 0; if(a > L) a = L; }
            if(n->c){ b = eval(n->c, env)->i; if(b < 0) b += L; if(b > L) b = L; }
            if(b < a) b = a;
            if(c->t == P_STR){
                char *r = (char*)amalloc((size_t)(b - a) + 1);
                memcpy(r, (c->s ? c->s : "") + a, (size_t)(b - a));
                r[b - a] = 0;
                return pstr(r);
            }
            if(c->t == P_LIST || c->t == P_TUPLE){
                PObj *l = plist();
                for(j = a; j < b; j++) list_push(l, c->items[j]);
                if(c->t == P_TUPLE) l->t = P_TUPLE;
                return l;
            }
            (void)i;
            return g_none;
        }
        case N_FSTR: {
            const char *rp = n->s ? n->s : "";
            char fb[8192]; int fn = 0;
            while(*rp && fn < 8180){
                if(rp[0] == '{' && rp[1] == '{'){ fb[fn++] = '{'; rp += 2; continue; }
                if(rp[0] == '}' && rp[1] == '}'){ fb[fn++] = '}'; rp += 2; continue; }
                if(*rp == '{'){
                    const char *ep = rp + 1; int depth = 1;
                    while(*ep && depth){ if(*ep == '{') depth++; else if(*ep == '}') depth--; if(depth) ep++; }
                    {
                        size_t L = (size_t)(ep - rp - 1);
                        char expr[1024];
                        PObj *v;
                        Tok *save; int sntk, stp;
                        if(L > 1023) L = 1023;
                        memcpy(expr, rp + 1, L); expr[L] = 0;
                        save = (Tok*)amalloc(sizeof(Tok) * (size_t)(g_ntk > 0 ? g_ntk : 1));
                        if(g_ntk > 0) memcpy(save, g_tk, sizeof(Tok) * (size_t)g_ntk);
                        sntk = g_ntk; stp = g_tp;
                        tokenize(astrn(expr, L));
                        v = eval(parse_expr(), env);
                        if(sntk > 0) memcpy(g_tk, save, sizeof(Tok) * (size_t)sntk);
                        g_ntk = sntk; g_tp = stp;
                        {
                            char *sv = pstr_of(v);
                            while(*sv && fn < 8180) fb[fn++] = *sv++;
                        }
                    }
                    rp = (*ep == '}') ? ep + 1 : ep;
                    continue;
                }
                fb[fn++] = *rp++;
            }
            fb[fn] = 0;
            return pstr(fb);
        }
        case N_ATTR: {
            PObj *r = eval(n->a, env);
            if(r && r->t == P_INSTANCE){
                PObj *v = dict_get(r, n->s ? n->s : "");
                if(v) return v;
                v = dict_get(r->cls, n->s ? n->s : "");
                if(v) return v;
            }
            if(r && (r->t == P_CLASS || r->t == P_DICT)){
                PObj *v = dict_get(r, n->s ? n->s : "");
                if(v) return v;
            }
            return g_none;
        }
        case N_CALL: {
            Node *f = n->a;
            PObj *args[32]; char *kwn[16]; PObj *kwv[16];
            int na = 0, nkw = 0, i;
            for(i = 0; i < n->n; i++){
                Node *nd = n->kids[i];
                if(nd->k == N_ASSIGN && nd->i == 1){
                    if(nkw < 16){ kwn[nkw] = nd->s; kwv[nkw] = eval(nd->a, env); nkw++; }
                } else if(na < 32) args[na++] = eval(nd, env);
            }
            if(f->k == N_ATTR){
                PObj *recv = eval(f->a, env);
                if(recv && recv->t == P_INSTANCE){
                    PObj *m = class_lookup(recv->cls, f->s ? f->s : "");
                    if(m) return call_bound(recv, m, args, na, kwn, kwv, nkw);
                    m = dict_get(recv, f->s ? f->s : "");
                    if(m && m->t == P_FUNC) return call_bound(recv, m, args, na, kwn, kwv, nkw);
                    return g_none;
                }
                if(recv && recv->t == P_CLASS){
                    PObj *m = class_lookup(recv, f->s ? f->s : "");
                    if(m) return call_value(m, args, na, kwn, kwv, nkw);
                    return g_none;
                }
                if(recv && recv->t == P_DICT){
                    PObj *m = dict_get(recv, f->s ? f->s : "");
                    if(m && (m->t == P_FUNC || m->t == P_BUILTIN)) return call_value(m, args, na, kwn, kwv, nkw);
                    /* otherwise it is a dict method: get / keys / items ... */
                }
                return call_method(recv, f->s ? f->s : "", args, na);
            }
            {
                PObj *fv = eval(f, env);
                return call_value(fv, args, na, kwn, kwv, nkw);
            }
        }
        case N_ASSIGN: {
            PObj *v = eval(n->b, env);
            if(n->a->k == N_NAME){ env_set(env, n->a->s, v); return v; }
            if(n->a->k == N_TUPLE){
                int i;
                for(i = 0; i < n->a->n; i++){
                    PObj *item = g_none;
                    Node *tgt = n->a->kids[i];
                    if(v && (v->t == P_LIST || v->t == P_TUPLE) && i < v->n) item = v->items[i];
                    else if(v && v->t == P_STR){ char cb[2]; cb[0] = (v->s && v->s[i]) ? v->s[i] : 0; cb[1] = 0; item = pstr(cb); }
                    if(tgt->k == N_NAME) env_set(env, tgt->s, item);
                }
                return v;
            }
            if(n->a->k == N_ATTR){
                PObj *o = eval(n->a->a, env);
                if(o && (o->t == P_INSTANCE || o->t == P_CLASS)) dict_set(o, n->a->s ? n->a->s : "", v);
                return v;
            }
            if(n->a->k == N_DEF && n->a->s){ env_set(env, n->a->s, eval(n->a, env)); return v; }
            if(n->a->k == N_INDEX){
                PObj *c = eval(n->a->a, env);
                PObj *ix = eval(n->a->b, env);
                if(c && (c->t == P_LIST)){
                    long i = ix->i;
                    if(i < 0) i += c->n;
                    if(i >= 0 && i < c->n) c->items[i] = v;
                } else if(c && c->t == P_DICT){
                    dict_set(c, ix->t == P_STR ? ix->s : pstr_of(ix), v);
                }
                return v;
            }
            return v;
        }
        case N_AUG: {
            PObj *cur = eval(n->a, env);
            PObj *rhs = eval(n->b, env);
            PObj *v = eval_bin(n->s, cur, rhs);
            if(n->a->k == N_NAME) env_set(env, n->a->s, v);
            else if(n->a->k == N_ATTR){
                PObj *o = eval(n->a->a, env);
                if(o && (o->t == P_INSTANCE || o->t == P_CLASS)) dict_set(o, n->a->s ? n->a->s : "", v);
            }
            else if(n->a->k == N_INDEX){
                PObj *c = eval(n->a->a, env);
                PObj *ix = eval(n->a->b, env);
                if(c && c->t == P_LIST){
                    long i = ix->i;
                    if(i < 0) i += c->n;
                    if(i >= 0 && i < c->n) c->items[i] = v;
                } else if(c && c->t == P_DICT){
                    dict_set(c, ix->t == P_STR ? ix->s : pstr_of(ix), v);
                }
            }
            return v;
        }
        case N_IF: {
            if(truthy(eval(n->a, env))) return eval(n->b, env);
            if(n->c){
                Node *e = n->c;
                if(e->k == N_IF) return eval(e, env);
                return eval(e, env);
            }
            return g_none;
        }
        case N_WHILE: {
            long guard = 0;
            while(truthy(eval(n->a, env))){
                eval(n->b, env);
                if(g_sig == 1){ g_sig = 0; break; }
                if(g_sig == 2){ g_sig = 0; continue; }
                if(g_sig == 3) return g_ret;
                if(g_sig == 4) return g_none;
                if(++guard > 20000000L) break;
            }
            return g_none;
        }
        case N_FOR: {
            PObj *it = eval(n->a, env);
            long i, guard = 0;
            if(!it) return g_none;
            if(it->t == P_DICT){
                for(i = 0; i < it->dn; i++){
                    env_set(env, n->s, pstr(it->keys[i]));
                    eval(n->b, env);
                    if(g_sig == 1){ g_sig = 0; break; }
                    if(g_sig == 2){ g_sig = 0; continue; }
                    if(g_sig == 3) return g_ret;
                    if(g_sig == 4) return g_none;
                }
                return g_none;
            }
            if(it->t == P_STR){
                long L = (long)strlen(it->s ? it->s : "");
                for(i = 0; i < L; i++){
                    env_set(env, n->s, pstrn((it->s ? it->s : "") + i, 1));
                    eval(n->b, env);
                    if(g_sig == 1){ g_sig = 0; break; }
                    if(g_sig == 2){ g_sig = 0; continue; }
                    if(g_sig == 3) return g_ret;
                    if(g_sig == 4) return g_none;
                }
                return g_none;
            }
            for(i = 0; i < it->n; i++){
                if(n->n > 0){
                    PObj *item = it->items[i];
                    int k;
                    if(item && (item->t == P_LIST || item->t == P_TUPLE)){
                        env_set(env, n->s, item->n > 0 ? item->items[0] : g_none);
                        for(k = 0; k < n->n; k++)
                            env_set(env, n->kids[k]->s, (k + 1 < item->n) ? item->items[k + 1] : g_none);
                    } else env_set(env, n->s, item);
                } else env_set(env, n->s, it->items[i]);
                eval(n->b, env);
                if(g_sig == 1){ g_sig = 0; break; }
                if(g_sig == 2){ g_sig = 0; continue; }
                if(g_sig == 3) return g_ret;
                if(g_sig == 4) return g_none;
                if(++guard > 20000000L) break;
            }
            return g_none;
        }
        case N_DEF: {
            PObj *f = make_func(n, env);
            env_def(env, n->s ? n->s : "_", f);
            return f;
        }
        case N_CLASS: {
            PObj *cls = pnew(P_CLASS);
            Env *cenv = env_new(env);
            int i;
            cls->s = n->s ? n->s : astr("object");
            if(n->a && n->a->k == N_TUPLE && n->a->n > 0 && n->a->kids[0]->s)
                cls->cls = env_get(env, n->a->kids[0]->s);
            cls->keys = (char**)amalloc(sizeof(char*) * 8);
            cls->vals = (PObj**)amalloc(sizeof(PObj*) * 8);
            cls->dcap = 8;
            if(n->b) eval(n->b, cenv);
            for(i = 0; i < cenv->n; i++) dict_set(cls, cenv->names[i], cenv->vals[i]);
            env_def(env, cls->s, cls);
            return cls;
        }
        case N_TRY: {
            int save = g_sig;
            g_sig = 0;
            eval(n->a, env);
            if(g_sig == 4){
                g_sig = 0;
                if(n->b) eval(n->b, env);
            }
            if(n->c && g_sig == 0) eval(n->c, env);
            if(g_sig == 0) g_sig = save;
            return g_none;
        }
        case N_IMPORT: {
            const char *m = n->s ? n->s : "";
            if(!strcmp(m, "math")){
                PObj *mod = pdict();
                dict_set(mod, "sqrt", mk_builtin(B_SQRT));
                dict_set(mod, "floor", mk_builtin(B_FLOOR));
                dict_set(mod, "ceil", mk_builtin(B_CEIL));
                dict_set(mod, "fabs", mk_builtin(B_FABS));
                dict_set(mod, "pi", pflt(3.14159265358979323846));
                dict_set(mod, "e", pflt(2.71828182845904523536));
                env_def(env, "math", mod);
                return mod;
            }
            env_def(env, m, pdict());
            return g_none;
        }
        case N_RAISE:
            if(n->a) eval(n->a, env);
            g_sig = 4;
            return g_none;
        case N_RETURN:
            g_ret = n->a ? eval(n->a, env) : g_none;
            g_sig = 3;
            return g_ret;
        case N_BREAK: g_sig = 1; return g_none;
        case N_CONTINUE: g_sig = 2; return g_none;
        case N_PASS: return g_none;
    }
    return g_none;
}

/* ============================ driver ============================ */
API const char *lang_python(void){ return "Python 3 (Alumine C engine)"; }

API int run_python(const char *code, char *out, int outcap){
    Node *prog;
    if(!code || !out || outcap <= 0) return -3;
    out[0] = 0;
    arena_reset();
    g_sig = 0; g_ret = NULL;
    g_none = pnew(P_NONE);
    g_true = pnew(P_BOOL); g_true->i = 1;
    g_false = pnew(P_BOOL); g_false->i = 0;
    g_globals = env_new(NULL);
    tokenize(code);
    if(getenv("PYDEBUG")){
        int z;
        for(z = 0; z < g_ntk; z++){
            const char *ts = g_tk[z].s;
            fprintf(stderr, "<%s%s>", ts ? ts : "",
                    g_tk[z].t == T_NL ? "NL" : g_tk[z].t == T_INDENT ? "IND" :
                    g_tk[z].t == T_DEDENT ? "DED" : g_tk[z].t == T_EOF ? "EOF" : "");
        }
        fprintf(stderr, "\n");
    }
    prog = parse_program();
    eval(prog, g_globals);
    fflush(stdout);
    arena_reset();
    return 0;
}
