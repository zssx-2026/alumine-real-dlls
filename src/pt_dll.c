#include <stdio.h>
#include <string.h>
#include <windows.h>
typedef int (*RUN)(const char*, const char*, char*, int);
static RUN run; static int fails, total;
static void t(const char *name, const char *code, const char *want){
    char out[8192]; int rc; out[0] = 0; total++;
    rc = run("python", code, out, sizeof out);
    while(out[0] && out[strlen(out)-1] == '\n') out[strlen(out)-1] = 0;
    if(rc != 0 || strcmp(out, want)){ fails++; printf("[FAIL] %-12s rc=%d out=[%s]\n", name, rc, out); }
}
int main(void){
    HMODULE h = LoadLibraryA("bin\\alumine-scripting.dll");
    if(!h){ printf("no dll %lu\n", GetLastError()); return 2; }
    run = (RUN)GetProcAddress(h, "AlumineRun");
    t("class", "class Foo:\n    def __init__(self, v):\n        self.v = v\n    def get(self):\n        return self.v * 2\nf = Foo(21)\nprint(f.get())", "42");
    t("inherit", "class A:\n    def hi(self):\n        return 'A'\nclass B(A):\n    pass\nprint(B().hi())", "A");
    t("dunder", "class A:\n    def __str__(self):\n        return 'Shown'\nprint(A())", "Shown");
    t("lambda-comp", "sq = lambda x: x*x\nprint([sq(n) for n in [1,2,3,4,5] if n % 2 == 1])", "[1, 9, 25]");
    t("dictcomp", "print({k: len(k) for k in ['a','bb','ccc']})", "{'a': 1, 'bb': 2, 'ccc': 3}");
    t("fstring", "name = 'world'\nn = 6\nprint(f'hello {name} {n*7}')", "hello world 42");
    t("try", "try:\n    raise 1\nexcept:\n    print('rescued')", "rescued");
    t("try-func", "def risky():\n    raise 1\ndef safe():\n    try:\n        risky()\n        return 'no'\n    except:\n        return 'yes'\nprint(safe())", "yes");
    t("multi-ass", "a, b = 10, 32\nprint(a + b)", "42");
    t("for-enum", "for i, v in enumerate(['x','y']):\n    print(i, v)", "0 x\n1 y");
    t("math", "import math\nprint(math.floor(3.9) + math.ceil(1.1))", "5");
    t("sorted-rv", "print(sorted([3,1,2], reverse=True))", "[3, 2, 1]");
    t("star-args", "def s(*a):\n    return sum(a)\nprint(s(10, 20, 12))", "42");
    printf(fails ? "DLL-PY: %d/%d FAIL\n" : "DLL-PY: %d/%d PASS\n", total-fails, total);
    return fails != 0;
}
