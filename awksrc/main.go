// Alumine textproc group DLL - a REAL AWK implementation compiled into a DLL.
// This embeds goawk, a complete POSIX AWK implementation (passes the
// one-true-awk test suite): real lexer, real parser, real tree-walking
// interpreter with AWK's field/record model, arrays, regexps and builtins.
package main

/*
#include <stdlib.h>
*/
import "C"

import (
	"bytes"
	"unsafe"

	"github.com/benhoyt/goawk/interp"
	"github.com/benhoyt/goawk/parser"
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
func AlumineGroup() *C.char { return C.CString("textproc") }

//export AlumineLanguages
func AlumineLanguages() *C.char { return C.CString("awk") }

//export AlumineVersion
func AlumineVersion() *C.char { return C.CString("11.1.0") }

//export AlumineInfo
func AlumineInfo() *C.char {
	return C.CString(`{"dll":"alumine-textproc.dll","group":"textproc","version":"11.1.0","build":{"compilers":["Go 1.23 (buildmode=c-shared)"],"link":"goawk engine + Go runtime -> one PE32+ image"},` +
		`"languages":[{"name":"awk","engine":"goawk v1.32.0 (POSIX AWK)","impl":"Go","kind":"interpreter"}]}`)
}

//export AlumineRun
func AlumineRun(lang *C.char, code *C.char, out *C.char, capacity C.int) C.int {
	if lang == nil || code == nil || out == nil || capacity <= 0 {
		return -3
	}
	writeOut(out, capacity, "")
	if C.GoString(lang) != "awk" {
		return -2
	}
	src := C.GoString(code)

	prog, err := parser.ParseProgram([]byte(src), nil)
	if err != nil {
		writeOut(out, capacity, err.Error())
		return -1
	}
	var buf bytes.Buffer
	cfg := &interp.Config{
		Output:  &buf,
		Error:   &buf,
		Args:    []string{"alumine"},
		Environ: []string{},
	}
	st, err := interp.New(prog)
	if err != nil {
		writeOut(out, capacity, err.Error())
		return -1
	}
	if _, err := st.Execute(cfg); err != nil {
		writeOut(out, capacity, buf.String()+err.Error())
		return -1
	}
	writeOut(out, capacity, buf.String())
	return 0
}

func main() {}
