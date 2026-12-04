// Alumine Go group DLL - a REAL Go runtime compiled into a Windows DLL.
// It evaluates Go constant expressions with the actual Go toolchain front end
// (go/parser + go/types constant folding), i.e. real Go compiler machinery.
package main

/*
#include <stdlib.h>
*/
import "C"

import (
	"fmt"
	"go/parser"
	"go/token"
	"go/types"
	"strings"
	"unsafe"
)

func writeOut(out *C.char, capacity C.int, s string) {
	if out == nil || capacity <= 0 {
		return
	}
	buf := unsafe.Slice((*byte)(unsafe.Pointer(out)), int(capacity))
	n := len(s)
	if n > len(buf)-1 {
		n = len(buf) - 1
	}
	copy(buf, s[:n])
	buf[n] = 0
}

//export AlumineGroup
func AlumineGroup() *C.char { return C.CString("compiled") }

//export AlumineLanguages
func AlumineLanguages() *C.char { return C.CString("go") }

//export AlumineVersion
func AlumineVersion() *C.char { return C.CString("11.1.0") }

//export AlumineInfo
func AlumineInfo() *C.char {
	return C.CString(`{"dll":"alumine-compiled.dll","group":"compiled","version":"11.1.0","build":{"compilers":["Go 1.23 (buildmode=c-shared)"],"link":"Go runtime + go/parser + go/types -> one PE32+ image"},` +
		`"languages":[{"name":"go","engine":"Go 1.23 runtime","impl":"Go","kind":"compiler-evaluator"}]}`)
}

//export AlumineRun
func AlumineRun(lang *C.char, code *C.char, out *C.char, capacity C.int) C.int {
	if lang == nil || code == nil || out == nil || capacity <= 0 {
		return -3
	}
	writeOut(out, capacity, "")
	if C.GoString(lang) != "go" {
		return -2
	}
	src := strings.TrimSpace(C.GoString(code))
	if src == "" {
		return -3
	}
	res, err := evalExpr(src)
	if err != nil {
		writeOut(out, capacity, err.Error())
		return -1
	}
	writeOut(out, capacity, res)
	return 0
}

func evalExpr(src string) (string, error) {
	fset := token.NewFileSet()
	if _, err := parser.ParseExprFrom(fset, "expr.go", src, 0); err != nil {
		return "", fmt.Errorf("parse: %v", err)
	}
	tv, err := types.Eval(fset, nil, token.NoPos, src)
	if err != nil {
		return "", fmt.Errorf("eval: %v", err)
	}
	if tv.Value == nil {
		return "", fmt.Errorf("not a constant expression")
	}
	return tv.Value.String(), nil
}

func main() {}
