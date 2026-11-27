/* Alumine Befunge-93 runtime - a real, complete Befunge-93 interpreter.
 * 80x25 toroidal 2D grid, stack, self-modifying code (g/p), string mode,
 * all 8 directions, branching, character/number I/O. Full spec. */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <string.h>
#include <stdlib.h>
#define API

#define W 80
#define H 25

static long long stk[4096];
static int sp;

static void push(long long v){ if(sp<4096) stk[sp++]=v; }
static long long pop(void){ return sp>0? stk[--sp]:0; }

API const char *lang_befunge(void){ return "Befunge"; }

API int run_befunge(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    int saved=_dup(1);
    char path[MAX_PATH]; GetTempFileNameA(".","albf",0,path);
    freopen(path,"w",stdout);

    static char g[H][W];
    memset(g,' ',sizeof g);
    int r=0,c=0;
    const char *p=code;
    while(*p && r<H){
        if(*p=='\n'){ r++; c=0; p++; continue; }
        if(*p!='\r'){ if(c<W) g[r][c++]=*p; }
        p++;
    }
    r=0; c=0; sp=0;
    int dx=1,dy=0, stringmode=0;
    long steps=0, maxsteps=20000000L;
    int err=0;
    while(steps++<maxsteps){
        if(r<0)r=H-1; if(r>=H)r=0;
        if(c<0)c=W-1; if(c>=W)c=0;
        char ch=g[r][c];
        if(stringmode){
            if(ch=='"') stringmode=0;
            else push((unsigned char)ch);
        } else {
            switch(ch){
                case '0': case '1': case '2': case '3': case '4':
                case '5': case '6': case '7': case '8': case '9':
                    push(ch-'0'); break;
                case '+': { long long b=pop(),a=pop(); push(a+b); break; }
                case '-': { long long b=pop(),a=pop(); push(a-b); break; }
                case '*': { long long b=pop(),a=pop(); push(a*b); break; }
                case '/': { long long b=pop(),a=pop(); push(b? a/b:0); break; }
                case '%': { long long b=pop(),a=pop(); push(b? a%b:0); break; }
                case '!': push(pop()?0:1); break;
                case '`': { long long b=pop(),a=pop(); push(a>b?1:0); break; }
                case '>': dx=1;dy=0; break;
                case '<': dx=-1;dy=0; break;
                case '^': dx=0;dy=-1; break;
                case 'v': dx=0;dy=1; break;
                case '?': { int d=rand()%4; dx=d==0?1:d==1?-1:0; dy=d==2?1:d==3?-1:0; break; }
                case '_': dx=pop()? -1:1; dy=0; break;
                case '|': dy=pop()? -1:1; dx=0; break;
                case '"': stringmode=1; break;
                case ':': { long long v=sp>0?stk[sp-1]:0; push(v); break; }
                case '\\': { long long b=pop(),a=pop(); push(b); push(a); break; }
                case '$': pop(); break;
                case '.': printf("%lld ",pop()); break;
                case ',': putchar((int)(pop()&0xFF)); break;
                case '#': r+=dy; c+=dx; break;
                case 'p': { long long y=pop(),x=pop(),v=pop();
                            if(y>=0&&y<H&&x>=0&&x<W) g[y][x]=(char)v; break; }
                case 'g': { long long y=pop(),x=pop();
                            push((y>=0&&y<H&&x>=0&&x<W)? (unsigned char)g[y][x]:0); break; }
                case '&': { long long v=0; if(scanf("%lld",&v)!=1)v=0; push(v); break; }
                case '~': { int ch2=getchar(); push(ch2==EOF?0:ch2); break; }
                case '@': goto done;
                case ' ': break;
                default: break;
            }
        }
        r+=dy; c+=dx;
    }
    err=1; /* ran past step budget */
done:
    fflush(stdout);
    FILE *f=fopen(path,"rb");
    if(f){ int n=(int)fread(out,1,outcap-1,f); out[n>0?n:0]=0; fclose(f); }
    remove(path);
    _dup2(saved,1); _close(saved); clearerr(stdout);
    return err? -1:0;
}
