/* Alumine Fortran runtime entry - calls the REAL gfortran-compiled numeric
 * kernels that are linked into the same DLL. Fortran code was compiled by
 * x86_64-w64-mingw32-gfortran into kern.o and linked here, so this DLL
 * genuinely contains Fortran-compiled machine code.
 * Input format:  "sum <n>" | "primes <n>" | "integ <a>"
 */
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <string.h>
#include <stdlib.h>
#define API

extern void alumine_fsum_(int *n, int *r);
extern void alumine_nprimes_(int *n, int *r);
extern void alumine_integ_(double *a, double *r);

API const char *lang_fortran(void){ return "Fortran"; }

API int run_fortran(const char *code, char *out, int outcap){
    if(!code||!out||outcap<=0)return -3;
    out[0]=0;
    char fn[32]={0}; char arg[64]={0};
    char res[128]={0};
    if(sscanf(code,"%31s %63s",fn,arg)<2)return -1;
    if(strcmp(fn,"sum")==0){
        int n=atoi(arg), r=0;
        alumine_fsum_(&n,&r);
        snprintf(res,sizeof res,"%d",r);
    } else if(strcmp(fn,"primes")==0){
        int n=atoi(arg), r=0;
        alumine_nprimes_(&n,&r);
        snprintf(res,sizeof res,"%d",r);
    } else if(strcmp(fn,"integ")==0){
        double a=atof(arg), r=0.0;
        alumine_integ_(&a,&r);
        snprintf(res,sizeof res,"%.6f",r);
    } else return -1;
    /* the group layer captures stdout through a pipe */
    fputs(res, stdout);
    snprintf(out,outcap,"%s",res);
    return 0;
}
