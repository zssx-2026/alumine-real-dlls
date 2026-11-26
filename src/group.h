/* Alumine functional-group DLL dispatcher.
 * One DLL = one FUNCTION category, embedding MULTIPLE real language runtimes.
 * Unified API:
 *   const char* AlumineGroup(void);
 *   const char* AlumineLanguages(void);
 *   int AlumineRun(const char* lang, const char* code, char* out, int cap);
 */
#ifndef ALUMINE_GROUP_H
#define ALUMINE_GROUP_H
#include <string.h>
#define API __declspec(dllexport)
typedef int (*rt_fn)(const char*, char*, int);
typedef struct { const char *name; rt_fn fn; } rt_entry;
static int dispatch(const rt_entry *tab, const char *lang, const char *code, char *out, int cap){
    if(!lang||!code||!out||cap<=0)return -3;
    for(const rt_entry *e=tab; e->name; e++){
        if(strcmp(e->name,lang)==0)return e->fn(code,out,cap);
    }
    return -2;
}
#endif
