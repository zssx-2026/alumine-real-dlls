# Alumine Real Language DLLs — 按功能合并版

真实可执行的多语言 Windows DLL（x86-64 / PE32+）。**多种语言编译进同一个 DLL，只按功能分组**，
不再一种语言一个 DLL。每个 DLL 内嵌多个**真实运行时 / 真实解释器**，不是接口骨架。

## 功能分组（3 个 DLL，10 种真实语言）

| DLL | 功能分组 | 内含语言（真实运行时） |
|---|---|---|
| alumine-scripting.dll | 通用动态脚本 | Lua 5.4.7、JavaScript(QuickJS)、Scheme(TinyScheme)、Python(CPython 3.11.9)、Wren 0.4、Squirrel 3.2 |
| alumine-classic.dll | 经典 / 教学 / 栈 | BASIC(行号子集)、Forth(核心子集) |
| alumine-esoteric.dll | 深奥语言 | Whitespace(完整规范)、Brainfuck(完整规范) |

Lua 和 JavaScript 现在在**同一个** scripting DLL 里。

## 统一 API（每个 DLL 相同）

```c
const char *AlumineGroup(void);        /* 功能组名: scripting / classic / esoteric */
const char *AlumineLanguages(void);    /* 逗号分隔语言名 */
int AlumineRun(const char *lang, const char *code, char *out, int outcap);
/* 执行指定语言代码，捕获 stdout 到 out；0 成功 / -1 运行错误 / -2 语言不在本组 / -3 参数错 */
```

## 实测（Windows x64，wine64 直接 LoadLibrary 执行）

```
[PASS] scripting  lua        print(1+2)                 -> 3
[PASS] scripting  javascript print(6*7)                 -> 42
[PASS] scripting  scheme     (display (+ 1 2))          -> 3
[PASS] scripting  wren       System.print(6*7)          -> 42
[PASS] scripting  squirrel   print(6*7);                -> 42
[PASS] scripting  python     print(2**10)               -> 1024
[PASS] classic    forth      3 4 + .                    -> 7
[PASS] classic    basic      10 PRINT 6*7               -> 42
[PASS] esoteric   whitespace push 7 + outnum            -> 7
[PASS] esoteric   brainfuck  ++++++[->+++++++++<]>+.    -> 7
RESULT: ALL PASS
```

**诚实说明：** 仅对上述 10 种语言提供真实执行。其余语言没有可用 Windows 可嵌入运行时或存在
ABI/GC 冲突，本仓库不声称支持、也不放空壳 DLL。

## 目录

- `bin/` 3 个功能 DLL + Python 运行时（python311.dll / python311.zip / vcruntime140*.dll）+ `test2.exe`
- `src/` 分组 dispatcher + 各语言 wrapper + 自写解释器源码
- `third_party/` Lua / QuickJS / TinyScheme / Wren / Squirrel 上游源码
- `build2.sh` 一键交叉编译（mingw-w64 gcc + g++）
- `VERIFICATION.txt` 真实运行验证记录

## 快速验证

把 `bin/` 放到任意路径，在其父目录运行 `bin\test2.exe .`，预期 `RESULT: ALL PASS`。

## 调用示例

```c
HMODULE h = LoadLibraryA("bin\\alumine-scripting.dll");
int (*run)(const char*,const char*,char*,int) = (void*)GetProcAddress(h,"AlumineRun");
char out[4096];
run("lua",        "print(1+2)",   out, sizeof out);  /* "3\n"  */
run("javascript", "print(6*7)",   out, sizeof out);  /* "42\n" */
run("python",     "print(2**10)", out, sizeof out);  /* "1024\n" */
```

Python 需与 python311.dll / python311.zip / vcruntime140*.dll 同目录（bin 已含）。

## 重新编译

需要 `x86_64-w64-mingw32-gcc` 与 `x86_64-w64-mingw32-g++`。运行 `bash build2.sh`。

## 许可

wrapper / dispatcher / 自写解释器：MIT。上游运行时各自许可：Lua MIT、QuickJS MIT、TinyScheme BSD、
CPython PSF、Wren MIT、Squirrel MIT。
