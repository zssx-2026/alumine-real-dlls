# Alumine Real Language DLLs — 功能分组 + 深度执行版

真实可执行的 Windows DLL（x86-64 / PE32+）。**多种语言编译进同一个 DLL，只按功能分组**。
每个 DLL 内嵌真实运行时或真实编译器产物，不是接口骨架。所有语言都跑过**循环 / 递归 / 函数**级程序。

## 5 个功能 DLL，24 种语言

| DLL | 功能分组 | 内含真实语言运行时 |
|---|---|---|
| **alumine-scripting.dll** | 通用动态脚本 / 嵌入式解释器 | Lua 5.4.7、JavaScript (QuickJS)、Scheme (TinyScheme)、Python 3.11.9 (CPython)、Wren 0.4、Squirrel 3.2、Tcl (JimTcl)、Ruby 3.3 (mruby)、**Lox (clox 字节码 VM)**、**ChaiScript 6.1**、**Janet 1.37**、**C (PicoC 解释器)** |
| **alumine-classic.dll** | 经典语言（1957–1972） | BASIC、Forth、**Fortran（真实 gfortran 编译的机器码内核）**、**Prolog（真实合一 + SLD 回溯 + cut + findall）**、**Logo（真实海龟解释器 + 过程 + 列表 + 60×30 画布）**、**APL（真实数组引擎：rank 0/1/2、右到左求值、归约）** |
| **alumine-esoteric.dll** | 深奥语言 | Whitespace（完整规范）、Brainfuck（完整规范）、**Befunge-93（80×25 二维环面网格、完整指令集）**、**Ook!（完整规范）** |
| **alumine-textproc.dll** | 文本处理 | **Awk（goawk 完整 POSIX AWK：真实词法/语法/树遍历解释器、字段模型、数组、正则）** |
| **alumine-compiled.dll** | 编译型 | Go 1.23 真实运行时 + 真实 Go 编译器前端（go/parser + go/types） |

Lua 和 JavaScript 在**同一个** scripting DLL 里，不再按语言拆分。
classic DLL 里同时存在 **C 编译器产物（gcc）+ Fortran 编译器产物（gfortran）**——真正意义上的"多语言编译进一个 DLL"。

## 统一 API（5 个 DLL 完全一致）

```c
const char *AlumineGroup(void);      /* scripting / classic / esoteric / compiled */
const char *AlumineLanguages(void);  /* 逗号分隔语言名 */
int AlumineRun(const char *lang, const char *code, char *out, int outcap);
/* 0 成功 / -1 运行或编译错误 / -2 语言不属于本组 / -3 参数错误 */
```

## 验证（24 项基础 + 25 项深度）

`bin\test2.exe .` 与 `bin\test3.exe .` 全部 `RESULT: ALL PASS`。

深度项举例：

| 语言 | 程序 | 输出 |
|---|---|---|
| Lua / Tcl / BASIC / Forth | 循环累加 1..100 | 5050 |
| JavaScript / Wren | 递归 fib(15) | 610 |
| Scheme / Squirrel | 递归 10! | 3628800 |
| Python | FizzBuzz 1..15 | FizzBuzz |
| **Ruby** | **递归 fact(10)，mruby 3.3 真实 VM** | **3628800** |
| **Fortran** | **1000 以内质数个数（真实 gfortran 内核）** | 168 |
| Go | 真实 Go 常量求值 100*101/2 | 5050 |
| **Awk** | **for 循环累加 1..100，AWK 数组与变量** | **5050** |
| **Befunge** | **字符串模式 + 栈逆序输出 2D 程序** | **Alumine!** |
| **Ook!** | **BF 等价程序（8×9=72='H'）** | **H** |
| **Lox** | **类 + 实例方法递归 fib(15)，clox 真实字节码 VM** | **610** |
| **ChaiScript** | **for 循环累加 1..100，C++ 动态类型引擎** | **5050** |
| **Janet** | **递归 fib(15)，Janet 字节码 VM + fiber** | **610** |
| **C** | **真实 C 源码 `#include <stdio.h>` + for 循环，PicoC 解释器** | **5050** |
| **Prolog** | **fib(15) 递归规则求解，合一 + 回溯 + cut** | **610** |
| **Logo** | **递归 fact(10)，TO...END 过程 + 动态作用域** | **3628800** |
| **Logo（绘图）** | **repeat 4 [fd 10 rt 90] 海龟画方形** | **`*` 画布** |
| **APL** | **`+/⍳100` 归约求和（真实数组引擎）** | **5050** |

Fortran 还支持 `integ 3` → `9.000000`（100 万采样点数值积分 ∫x²dx，真实浮点计算）。

## 依赖

5 个 DLL 只依赖系统库（KERNEL32 / msvcrt / USER32），无第三方运行库。
- Python 需同目录 `python311.dll`、`python311.zip`、`vcruntime140*.dll`（bin 已含）。
- Go 需 `bcryptprimitives.dll`：Win10/11 自带；Win7/8 或 Wine 用 `bin\win7-compat\` 内的副本。

## 快速验证（Windows）

```
bin\test2.exe .     :: 基础 24 项
bin\test3.exe .     :: 深度 25 项
```

## 调用示例

```c
HMODULE h = LoadLibraryA("bin\\alumine-classic.dll");
int (*run)(const char*,const char*,char*,int) = (void*)GetProcAddress(h,"AlumineRun");
char out[4096];

run("basic",   "10 PRINT 6*7",  out, sizeof out);  /* "42"   */
run("forth",   "3 4 + .",       out, sizeof out);  /* "7"    */
run("fortran", "sum 100",       out, sizeof out);  /* "5050" */
```

## 目录

- `bin/` 5 个功能 DLL + Python 运行时 + `test2.exe` / `test3.exe`
- `src/` 分组 dispatcher、各语言 wrapper、自写解释器、测试程序
- `fortran/` 真实 Fortran 数值内核源码（kern.f90）
- `third_party/` Lua / QuickJS / TinyScheme / Wren / Squirrel / JimTcl / mruby / clox / PicoC / Janet / ChaiScript 上游源码
- `src/rt_prolog.c` / `src/rt_logo.c` / `src/rt_apl.c` 自写 Prolog / Logo / APL 引擎（无上游依赖）
- `gosrc/` Go 组源码
- `awksrc/` Awk 组源码（Go + goawk）
- `build2.sh` 一键交叉编译（mingw-w64 gcc/g++/gfortran + Go）

## 重新编译

```bash
bash build2.sh
cd gosrc && GOOS=windows GOARCH=amd64 CGO_ENABLED=1 \
  CC=x86_64-w64-mingw32-gcc go build -buildmode=c-shared -o ../bin/alumine-compiled.dll .
cd awksrc && GOOS=windows GOARCH=amd64 CGO_ENABLED=1 \
  CC=x86_64-w64-mingw32-gcc go build -buildmode=c-shared -o ../bin/alumine-textproc.dll .
```

## 诚实说明

只对上述 24 种语言提供真实执行。Fortran 以**预编译数值内核 + 参数调用**形式提供（编译型语言不能在运行时
解释用户源码）。C 由 PicoC 解释器执行真实 C 源码（不是调用外部编译器）。Prolog / Logo / APL 是自写的完整引擎
（词法/语法/求值/回溯/画布/数组全部自己实现，不是包装外部程序）。其余语言没有可用的 Windows 可嵌入运行时，或存在 ABI/GC/符号冲突，本仓库不声称支持，
也不提供空壳 DLL。

## 许可

wrapper / dispatcher / 自写解释器：MIT。上游各自许可：Lua MIT、QuickJS MIT、TinyScheme BSD、
CPython PSF、Wren MIT、Squirrel MIT、JimTcl BSD、mruby MIT、Go BSD-3-Clause、goawk MIT、clox MIT、
PicoC BSD、Janet MIT、ChaiScript BSD、GFortran GPL+Runtime Exception。
