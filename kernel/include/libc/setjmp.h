#ifndef COS_LIBC_SETJMP_H
#define COS_LIBC_SETJMP_H

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned int jmp_buf[6];

int  setjmp(jmp_buf env) __attribute__((returns_twice));
void longjmp(jmp_buf env, int val) __attribute__((noreturn));

#ifdef __cplusplus
}
#endif

#endif
