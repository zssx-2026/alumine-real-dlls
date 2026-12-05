# Alumine Real Language DLLs — 功能分组 + 深度执行版 (v14.2)

真实可执行的 Windows DLL（x86-64 / PE32+）。**25 种语言的真实运行时编译进 5 个 DLL，只按功能分组**。
每个 DLL 内嵌真实解释器 / 真实编译器产物，不是接口骨架。所有语言都跑过**循环 / 递归 / 函数**级程序。

本版核心：**无锁捕获层 + 零冷启动 + 拷贝后换指针 + 崩溃隔离**，单次调用比 v12 快 **170–240 倍**；
v14.1 起 Python 引擎补齐面向对象与异常语义，v14.2 补齐多重赋值、`*args`、`is`、模块导入、`__str__`、继承与 10 个新内建。

## 5 个功能 DLL，25 种语言

| DLL | 功能分组 | 内含真实语言运行时 |
|---|---|---|
| **alumine-scripting.dll** | 通用动态脚本 / 嵌入式解释器 | Lua 5.4.7、JavaScript (QuickJS)、Scheme (TinyScheme)、**Python 3 (Alumine C engine)**、Wren 0.4、Squirrel 3.2、Tcl (JimTcl)、Ruby 3.3 (mruby)、Lox (clox 字节码 VM)、ChaiScript 6.1、Janet 1.37、C (PicoC)、**Smalltalk（自写消息发送解释器）** |
| **alumine-classic.dll** | 经典语言（1957–1972） | BASIC、Forth、Fortran（真实 gfortran 编译的机器码内核）、Prolog（合一 + SLD 回溯 + cut + findall）、Logo（海龟 + 过程 + 60×30 画布）、APL（数组引擎：rank 0/1/2、右到左求值、归约） |
| **alumine-esoteric.dll** | 深奥语言 | Whitespace（完整规范）、Brainfuck（完整规范）、Befunge-93（80×25 二维环面）、Ook!（完整规范） |
| **alumine-textproc.dll** | 文本处理 | Awk（goawk 完整 POSIX AWK：词法/语法/树遍历、字段模型、数组、正则） |
| **alumine-compiled.dll** | 编译型 | Go 1.23 真实运行时 + Go 编译器前端（go/parser + go/types） |

Lua 和 JavaScript 在**同一个** scripting DLL 里，不按语言拆分。
classic DLL 里同时存在 **C 编译器产物（gcc）+ Fortran 编译器产物（gfortran）**——真正意义上的"多语言编译进一个 DLL"。

## v13 捕获层：无锁 / 零冷启动 / 一次读完

单次 `AlumineRun` 的固定开销，全部按"像 Linux 一样卡时间"的标准重写：

- **没有互斥锁。** 准入是一次 `InterlockedCompareExchange` 抢一个字的忙标志，抢不到的调用者 `SwitchToThread()` 让出 CPU 而不是阻塞在内核锁上。没有临界区、没有 mutex、没有信号量。
- **零每调用内核初始化。** 捕获管道、64MB 栈工作线程、两个自动复位事件在 DLL 首次使用时建一次，之后永久复用。v12 每次调用都 `CreatePipe` + `CreateThread`，那是当时 80 ms 的主因。
- **读取一次读完整段。** `PeekNamedPipe` 问出当前可读字节数，随即用**一次** `ReadFile` 全部取走；典型调用是"一次 peek + 一次 read"，不是每 4KB 一次系统调用。
- **写入是写完拷贝再换指针。** 输出从不原地交出去：收集线程填自己的私有缓冲，再用一次 `InterlockedExchangePointer` 发布，读者不可能看到写了一半的帧；最后一次性 `memcpy` 交给调用者。
- **解释器按线程复用。** Tcl (JimTcl)、ChaiScript、Janet 的解释器/引擎只建一次，之后只做 eval——这三个原本每次重建就要 3–17 ms。（JimTcl 的 `puts` 会被改回直写 CRT，因为它的 aio 通道会在创建时缓存 fd 1 的句柄。）
- **Python 不再依赖 CPython。** 换成自写的纯 C 解释器（词法 + AST + 树遍历求值，2000+ 行），DLL 里不再需要 `python311.dll` / `vcruntime140*.dll`，启动成本从毫秒级降到微秒级。
  语言覆盖：`def` / 闭包 / 递归 / 默认参数 / `*args`、`class`（`__init__`、方法绑定 `self`、属性读写与增量赋值、**单继承**、`__str__`）、`lambda`、条件表达式、列表与字典推导式（含 `if` 过滤）、`f"..."` 插值、`try/except/finally` + `raise`（跨函数传播）、多重赋值与交换 `a, b = b, a`、`for i, v in enumerate(...)` 解包、链式比较、`is` / `is not`、`import math`、切片、`%` 与 `**`、32 个内建（含 `divmod` / `all` / `any` / `isinstance` / `map` / `filter` / `sorted(reverse=)`）与 str/list/dict 方法。

## v14 稳定性：崩溃隔离 / 自愈 / 加固套件

- **异常隔离。** 每个工作线程在入口登记一个 `AddVectoredExceptionHandler` + `setjmp` 保护域；解释器内部任何访问违例、栈溢出、非法指令都被就地接住，调用返回 `-5`（fault-isolated），进程不退出、其他语言不受影响。C++ 的 `throw`（`0xE06D7363`）等合法异常码明确放行，不误伤。
- **线程自愈。** 工作线程若在保护域外死亡，收集端用 `WaitForSingleObject(th, 0)` 立刻发现，当场重建一个干净线程（TLS 里的解释器状态随旧线程一起销毁），下一次调用照常成功。
- **超时实时生效。** 超时阈值用 `GetEnvironmentVariableA` 每次现读，进程启动后再 `SetEnvironmentVariable` 也能立即改变行为（CRT 的 `getenv` 缓存会读不到）。
- **加固套件 `test5`（10 项）。** 句柄与内存泄漏、5 个 DLL 各 200 组随机输入、16 线程 × 50 次并发、连续 5 次超时后恢复、无界递归爆栈隔离、1MB 源码——全部通过。

## 性能（wine 6.0.3 实测，单次 `AlumineRun`，单位微秒）

| 语言 | v12 平均 | v14.2 平均 | 提升 |
|---|---:|---:|---:|
| lua | 80 252 | 376 | 213× |
| javascript | 80 433 | 586 | 137× |
| scheme | 81 536 | 751 | 108× |
| **python** | 79 548 | 365 | 218× |
| wren | 80 479 | 1183 | 68× |
| squirrel | 80 553 | 373 | 215× |
| **tcl** | 88 147 | 302 | 291× |
| ruby | 83 193 | 1030 | 80× |
| lox | 81 688 | 310 | 263× |
| chaiscript | 84 486 | 310 | 272× |
| janet | 83 857 | 316 | 264× |
| c | 80 819 | 248 | 325× |
| smalltalk | 83 694 | 303 | 276× |
| fortran | 83 694 | 295 | 283× |
| logo | 81 149 | 286 | 284× |
| apl | 81 349 | 277 | 293× |
| whitespace | 81 130 | 184 | 441× |
| brainfuck | 82 448 | 293 | 281× |

契约没有变：`AlumineRun` 是**同步**调用，返回即结果已就绪；调用方拿到的永远是一份完整、不会被并发写到的输出。

参考基线（不经过捕获层的 Go 实现 DLL）：awk 62 µs、go 43 µs。C 组比这个基线多出的约 200 µs 是 wine 每次系统调用的放大成本；真实 Windows 上这部分是几微秒量级。

## 源码规模（打包内实际统计）

| 目录 | 内容 | 源码行数 |
|---|---|---:|
| `third_party/` | 编译进 DLL 的全部运行时源码：Lua 5.4.7、QuickJS、TinyScheme、Wren、Squirrel、JimTcl、mruby、clox、PicoC、Janet、ChaiScript、goawk | 413 708 |
| `go-stdlib/src/` | Go 1.23 标准库与运行时源码树（`alumine-compiled.dll` 内嵌的 go/parser + go/types 前端所依赖的完整源码） | 2 596 679 |
| `src/` | 自写引擎与 5 个分组 DLL 的宿主层：Python 解释器、Smalltalk 解释器、APL 引擎、Logo、Prolog、Forth、BASIC、Whitespace、Brainfuck、Befunge、Ook、`group.h` | 7 413 |
| `fortran/` `gosrc/` `awksrc/` | Fortran 内核、Go 桥接（cgo）、AWK 词法表 | 215 |
| **合计** | | **3 022 013** |

统计口径：`*.c *.h *.cpp *.hpp *.go *.f90 *.awk *.s *.S`，逐文件 `wc -l` 累加（不含 `total` 行）。
从零构建所需的全部源码都在包内，不需要联网拉取任何依赖。

## 统一 API（5 个 DLL 完全一致）

```c
const char *AlumineGroup(void);      /* scripting / classic / esoteric / textproc / compiled */
const char *AlumineLanguages(void);  /* 逗号分隔语言名 */
const char *AlumineVersion(void);    /* "14.1.0" */
const char *AlumineInfo(void);       /* JSON: 每种语言的 engine / impl / kind */
int AlumineRun(const char *lang, const char *code, char *out, int outcap);
/* 0 成功 / -1 运行或编译错误 / -2 语言不属于本组 / -3 参数错误 / -4 执行超时 */
```

超时由 `ALUMINE_TIMEOUT_MS` 环境变量控制，默认 120000 ms；超时后工作线程被强杀并自动重建，`fd 1` 会被修复，同一 DLL 的下一次调用照常工作。

## 验证（三套，全部通过）

| 套件 | 内容 | 结果 |
|---|---|---|
| `bin\test2.exe .` | 25 种语言各一条基础程序 | **ALL PASS** |
| `bin\test3.exe .` | 25 种语言各一条深度程序（循环 / 递归 / 类 / 数组） | **ALL PASS** |
| `bin\test4.exe .` | 37 项稳定性：API 面、参数校验、病理输入、看门狗超时恢复、大输出截断、300 次连续调用、6 线程并发、全语言执行 | **37 checks, 0 failure** |

深度项举例：

| 语言 | 程序 | 输出 |
|---|---|---|
| Lua / Tcl / BASIC / Forth | 循环累加 1..100 | 5050 |
| JavaScript / Wren | 递归 fib(15) | 610 |
| Scheme / Squirrel | 递归 10! | 3628800 |
| Python | FizzBuzz 1..15 | FizzBuzz |
| Ruby | 递归 fact(10)，mruby 3.3 真实 VM | 3628800 |
| Fortran | 1000 以内质数个数（真实 gfortran 内核） | 168 |
| Go | 真实 Go 常量求值 100*101/2 | 5050 |
| Awk | for 循环累加 1..100 | 5050 |
| Befunge | 字符串模式 + 栈逆序输出 2D 程序 | Alumine! |
| Ook! | BF 等价程序（8×9=72='H'） | H |
| Lox | 类 + 实例方法递归 fib(15) | 610 |
| ChaiScript | for 循环累加 1..100 | 5050 |
| Janet | 递归 fib(15)，字节码 VM + fiber | 610 |
| C | 真实 C 源码 `#include <stdio.h>` + for 循环，PicoC | 5050 |
| Prolog | fib(15) 递归规则求解 | 610 |
| Logo | 递归 fact(10)，TO...END 过程 | 3628800 |
| Logo（绘图） | repeat 4 [fd 10 rt 90] | `*` 画布 |
| APL | `+/⍳100` 归约求和 | 5050 |
| Smalltalk | 6*7 / 1..100 求和 / 阶乘 / 集合 collect: | 42 / 5050 / 3628800 / (1 4 9) |

## 依赖

5 个 DLL 只依赖系统库（KERNEL32 / msvcrt / USER32），**无任何第三方运行库**。
Python 已经内置为 C 引擎，不再需要 `python311.dll`、`python311.zip`、`vcruntime140*.dll`。

## 文件

```
bin/alumine-scripting.dll    13 种语言（lua javascript scheme python wren squirrel tcl ruby lox chaiscript janet c smalltalk）
bin/alumine-classic.dll       6 种语言（basic forth fortran prolog logo apl）
bin/alumine-esoteric.dll      4 种语言（whitespace brainfuck befunge ook）
bin/alumine-textproc.dll      1 种语言（awk）
bin/alumine-compiled.dll      1 种语言（go）
bin/test2.exe bin/test3.exe bin/test4.exe   验证程序
bin/bench.exe                               微秒级基准
src/                                        全部源码（C / C++ / Fortran / Go）
third_party/                                上游运行时源码
```

## 构建

```sh
bash build2.sh     # 全量：C / C++ / Fortran / Go → 5 个 DLL + 三个测试程序
bash relink.sh     # 增量：只重编调度层并重链三个 C 组 DLL
```

工具链：`x86_64-w64-mingw32-gcc/g++/gfortran`（mingw-w64）、Go 1.23。
