/* test only: the XDK declares the Interlocked functions its own way; give them other names so clang's builtins don't clash */
#define _InterlockedIncrement xdk_InterlockedIncrement
#define _InterlockedDecrement xdk_InterlockedDecrement
#define _InterlockedExchange xdk_InterlockedExchange
#define _InterlockedExchangeAdd xdk_InterlockedExchangeAdd
#define _InterlockedCompareExchange xdk_InterlockedCompareExchange
