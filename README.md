# Alumine Real Language DLLs

真实可执行的多语言 Windows DLL 集合（x86-64 / PE32+）。每个 DLL 内嵌一个**真实运行时或真实解释器**，
不是接口骨架。统一导出两个 C 接口：

```c
int  AlumineRun(const char *code, char *out, int outcap);  /* 执行代码，捕获 stdout 到 out；0 成功 / -1 运行错误 / -2 未实现 / -3 参数错 */
const char *AlumineLanguage(void);                          /* 返回语言名 */
```

## 已实现并实测的语言（7 个，按功能拆分 DLL）

| DLL | 语言 | 内嵌真实运行时 | 实测样本 | 输出 |
|---|---|---|---|---|
| alumine-lua.dll | Lua 5.4.7 | 官方 Lua 源码编译 | `print(1+2)` | `3` |
| alumine-javascript.dll | JavaScript (ES2023) | QuickJS 2024-01-13 | `print(6*7)` | `42` |
| alumine-scheme.dll | Scheme (R5RS 子集) | TinyScheme 1.41 | `(display (+ 1 2))` | `3` |
| alumine-python.dll | Python 3.11.9 | 官方 CPython embeddable | `print(2**10)` | `1024` |
| alumine-forth.dll | Forth (核心子集) | 自写真实解释器 | `3 4 + .` | `7 ` |
| alumine-basic.dll | BASIC (行号子集) | 自写真实解释器 | `10 PRINT 6*7` | `42 ` |
| alumine-whitespace.dll | Whitespace (完整规范) | 自写真实解释器 | push 7 + outnum | `7` |

**诚实说明：** 本仓库只对上述 7 种语言提供真实执行。其余语言（此前清单中的数百种）**没有**可用的
Windows 可嵌入运行时或存在 ABI/GC 冲突，本仓库**不**声称支持它们，也不提供空壳 DLL。

## 目录

- `bin/` 预编译 DLL + Python 运行时（python311.dll / python311.zip / vcruntime140*.dll）+ `test.exe` 验证程序
- `src/` 全部 wrapper 与自写解释器源码（C）
- `third_party/` Lua / QuickJS / TinyScheme 上游源码（用于复现编译）
- `build.sh` 一键交叉编译脚本（mingw-w64）
- `VERIFICATION.txt` 真实运行验证记录

## 快速验证（Windows）

把 `bin/` 整个目录放到任意路径，运行：

```
test.exe <bin所在父目录>
```

或直接在 `bin` 的父目录运行 `bin\test.exe .`。预期 `RESULT: ALL PASS`。

## 调用示例（C / 任意可 LoadLibrary 的语言）

```c
HMODULE h = LoadLibraryA("bin\\alumine-lua.dll");
int (*run)(const char*,char*,int) = (void*)GetProcAddress(h,"AlumineRun");
char out[4096];
run("print(1+2)", out, sizeof out);   /* out == "3\n" */
```

Python DLL 需与 `python311.dll`、`python311.zip`、`vcruntime140*.dll` 同目录（bin 已含）。

## 重新编译

需要 `x86_64-w64-mingw32-gcc`（mingw-w64）。运行 `bash build.sh`。

## 许可

wrapper 与自写解释器：MIT。上游运行时各自许可：Lua MIT、QuickJS MIT、TinyScheme BSD-style、CPython PSF。
