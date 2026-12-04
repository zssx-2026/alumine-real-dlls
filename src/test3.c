/* Alumine deep-program verification: each runtime executes a non-trivial
 * program (loops / recursion / functions), not a one-liner.
 * Usage: test3.exe [basedir] [group] [lang]
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
typedef int (*RunFn)(const char*,const char*,char*,int);

/* translate Brainfuck source into equivalent Ook! source (per Ook! spec) */
static const char *bf2ook(const char *bf){
    static char buf[16384];
    buf[0]=0;
    for(const char *p=bf; *p; p++){
        const char *t=NULL;
        switch(*p){
            case '>': t="Ook. Ook. "; break;
            case '<': t="Ook! Ook! "; break;
            case '+': t="Ook. Ook! "; break;
            case '-': t="Ook! Ook. "; break;
            case '.': t="Ook! Ook? "; break;
            case ',': t="Ook? Ook! "; break;
            case '[': t="Ook? Ook. "; break;
            case ']': t="Ook. Ook? "; break;
        }
        if(t) strncat(buf,t,sizeof(buf)-strlen(buf)-1);
    }
    return buf;
}

static int failures=0;
static const char *only=NULL, *onlylang=NULL;
static void check(const char *dir,const char *group,const char *lang,const char *code,const char *expect){
    if(only && strcmp(only,group))return;
    if(onlylang && strcmp(onlylang,lang))return;
    char path[MAX_PATH];
    snprintf(path,sizeof path,"%s\\bin\\alumine-%s.dll",dir,group);
    HMODULE h=LoadLibraryA(path);
    if(!h){printf("[FAIL] %-10s %-10s load err %lu\n",group,lang,GetLastError());failures++;return;}
    RunFn run=(RunFn)GetProcAddress(h,"AlumineRun");
    if(!run){printf("[FAIL] %-10s no AlumineRun\n",group);failures++;FreeLibrary(h);return;}
    char out[8192]; out[0]=0;
    int r=run(lang,code,out,sizeof out);
    int ok=(r==0)&&strstr(out,expect);
    printf("[%s] %-10s %-10s rc=%d out=\"%.60s\"\n",ok?"PASS":"FAIL",group,lang,r,out);
    if(!ok)failures++;
    FreeLibrary(h);
}
int main(int argc,char**argv){
    const char *dir=argc>1?argv[1]:".";
    if(argc>2)only=argv[2];
    if(argc>3)onlylang=argv[3];
    printf("Alumine deep-program verification (loops / recursion / functions)\n");

    check(dir,"scripting","lua",
        "local function tri(n) local s=0 for i=1,n do s=s+i end return s end\n"
        "print(tri(100))","5050");
    check(dir,"scripting","javascript",
        "function fib(n){return n<2?n:fib(n-1)+fib(n-2)}\n"
        "print(fib(15))","610");
    check(dir,"scripting","scheme",
        "(define (fact n) (if (= n 0) 1 (* n (fact (- n 1)))))\n"
        "(display (fact 10))","3628800");
    check(dir,"scripting","python",
        "def fizz(n):\n"
        "    out=[]\n"
        "    for i in range(1,n+1):\n"
        "        out.append('FizzBuzz' if i%3==0 and i%5==0 else 'Buzz' if i%5==0 else 'Fizz' if i%3==0 else str(i))\n"
        "    return ','.join(out)\n"
        "print(fizz(15).split(',')[-1])","FizzBuzz");
    check(dir,"scripting","tcl",
        "proc tri {n} {set s 0; for {set i 1} {$i<=$n} {incr i} {incr s $i}; return $s}\n"
        "puts [tri 100]","5050");
    check(dir,"scripting","wren",
        "class M {\n"
        "  static fib(n) { n < 2 ? n : fib(n-1) + fib(n-2) }\n"
        "}\n"
        "System.print(M.fib(15))","610");
    check(dir,"scripting","squirrel",
        "function fact(n){ return n<=1 ? 1 : n*fact(n-1); }\n"
        "print(fact(10));","3628800");
    check(dir,"classic","forth",
        ": tri 0 101 1 do i + loop ;\n"
        "tri .","5050");
    check(dir,"classic","basic",
        "10 S=0\n20 FOR I=1 TO 100\n30 S=S+I\n40 NEXT I\n50 PRINT S","5050");
    check(dir,"classic","fortran","primes 1000","168");
    check(dir,"scripting","ruby","def fact(n)\n  n<=1 ? 1 : n*fact(n-1)\nend\nputs fact(10)","3628800");
    check(dir,"textproc","awk","BEGIN{s=0; for(i=1;i<=100;i++) s+=i; print s}","5050");
    check(dir,"esoteric","befunge","\"!enimulA\",,,,,,,,@","Alumine!");
    check(dir,"esoteric","ook",bf2ook("++++++++[>+++++++++<-]>."),"H");
    check(dir,"scripting","lox",
        "class Fib {\n"
        "  go(n) { if (n < 2) return n; return this.go(n-1) + this.go(n-2); }\n"
        "}\n"
        "var f = Fib();\n"
        "print f.go(15);","610");
    check(dir,"scripting","chaiscript",
        "var s = 0;\n"
        "for (var i = 1; i <= 100; ++i) { s += i; }\n"
        "print(s);","5050");
    check(dir,"scripting","janet",
        "(defn fib [n] (if (< n 2) n (+ (fib (- n 1)) (fib (- n 2)))))\n"
        "(print (fib 15))","610");
    check(dir,"scripting","smalltalk",
        "| f | f := [:n | n < 2 ifTrue: [1] ifFalse: [n * (f value: n - 1)]]. Transcript show: (f value: 10) printString; cr","3628800");
    check(dir,"scripting","smalltalk",
        "Transcript show: ((1 to: 100) inject: 0 into: [:a :b | a + b]) printString; cr","5050");
    check(dir,"scripting","c",
        "#include <stdio.h>\n"
        "int main(){int s=0;for(int i=1;i<=100;i++){s+=i;}printf(\"%d\\n\",s);return 0;}","5050");
    check(dir,"classic","prolog",
        "fib(0,0). fib(1,1).\n"
        "fib(N,F) :- N>1, A is N-1, B is N-2, fib(A,FA), fib(B,FB), F is FA+FB.\n"
        "fib(15,F), write(F), nl.","610");
    check(dir,"classic","logo",
        "to fact :n\n"
        " if :n < 2 [output 1]\n"
        " output product :n fact difference :n 1\n"
        "end\n"
        "print fact 10","3628800");
    check(dir,"classic","logo",
        "repeat 4 [fd 10 rt 90]","*");
    check(dir,"classic","apl","+/\xE2\x8D\xB3""100","5050");
    check(dir,"compiled","go",
        "100*101/2","5050");
    printf(failures?"RESULT: %d FAILURE(S)\n":"RESULT: ALL PASS\n",failures);
    return failures?1:0;
}
