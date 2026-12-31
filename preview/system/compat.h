/* What the C library of emscripten does not declare. */
#ifndef KAHAF_DEMO_COMPAT_H
#define KAHAF_DEMO_COMPAT_H
#define RENAME_NOREPLACE 1
int renameat2(int a,const char *from,int b,const char *to,unsigned flags);
#endif
