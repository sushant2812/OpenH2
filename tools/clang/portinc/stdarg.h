/* stdarg.h for the port build (H2C tools/clang/portinc, ahead of clang's own headers): variable arguments the way the
   console's x86 headers give them - plain macros stepping a char pointer over 4-byte argument slots - in place of
   clang's __builtin_va_* forms. Same values; this keeps the code the same as the XDK-header build's (unicode_string_format
   and the other printf-style wrappers differed only here). va_list is char *, as clang's own is on this target, so
   no name changes. */
#ifndef PORT_STDARG_H
#define PORT_STDARG_H 1
#define _INC_STDARG

#ifndef _VA_LIST_DEFINED
typedef char *va_list;
#define _VA_LIST_DEFINED
#endif

#ifdef __cplusplus
#define _ADDRESSOF(v) (&reinterpret_cast<const char &>(v))
#else
#define _ADDRESSOF(v) (&(v))
#endif

/* an argument's slot: its size rounded up to whole ints */
#define _INTSIZEOF(n) ((sizeof(n) + sizeof(int) - 1) & ~(sizeof(int) - 1))

#define va_start(ap, v) ((ap) = (va_list)_ADDRESSOF(v) + _INTSIZEOF(v))
#define va_arg(ap, t) (*(t *)(((ap) += _INTSIZEOF(t)) - _INTSIZEOF(t)))
#define va_end(ap) ((ap) = (va_list)0)

#endif /* PORT_STDARG_H */
