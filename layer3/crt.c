/* H2Classic: C++ runtime helpers the SDK compiler's code expects by name */
#include "h2n.h"
#include <malloc.h>
#include <emmintrin.h>
/* memcmp, for the layer and the game alike: the toolchain's own (zig's compiler_rt) compares one byte at a time, and the
   picture code's checks of what changed (the vertex cache's copies, the render thread's copies of the constants and the
   vertex program, the shader lookups) went through it - a sixth of the game's thread and an eighth of the render
   thread in a profile (scripts/profile.py). 16 bytes a step here (SSE2); the result is the same: the difference of the
   first two bytes that differ, as unsigned chars. */
int __cdecl memcmp(const void *a, const void *b, size_t n)
{
	const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b;
	while (n >= 16)
	{
		unsigned m = (unsigned)_mm_movemask_epi8(_mm_cmpeq_epi8(_mm_loadu_si128((const __m128i *)p), _mm_loadu_si128((const __m128i *)q)));
		if (m != 0xffffu) { unsigned i = (unsigned)__builtin_ctz(~m); return (int)p[i] - (int)q[i]; }
		p += 16; q += 16; n -= 16;
	}
	while (n >= 4)
	{
		unsigned x, y;
		__builtin_memcpy(&x, p, 4); __builtin_memcpy(&y, q, 4);
		if (x != y) break;
		p += 4; q += 4; n -= 4;
	}
	for (; n; n--, p++, q++) if (*p != *q) return (int)*p - (int)*q;
	return 0;
}
int __cdecl bcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n) != 0; }   /* (what the compiler may make of memcmp(...) == 0) */
/* every block the layer hands the game is 16-byte aligned and zeroed: Havok carves its own blocks out of what it is
   given and reads them with aligned SSE instructions, as it can on the console */
void *__cdecl h2n_calloc(unsigned size)
{
	void *p = _aligned_malloc(size ? size : 1, 16);
	if (p) memset(p, 0, size ? size : 1);
	return p;
}
void __cdecl h2n_free(void *address) { if (address) _aligned_free(address); }
void *__cdecl h2n_new(unsigned size) __asm__("??2@YAPAXI@Z");
void *__cdecl h2n_new(unsigned size) { return h2n_calloc(size); }
void __cdecl h2n_delete(void *p) __asm__("??3@YAXPAX@Z");
void __cdecl h2n_delete(void *p) { h2n_free(p); }
/* C++14 sized delete: clang calls operator delete(void *, size_t) where vc71 calls operator delete(void *).
   The size is not needed: the same free */
void __cdecl h2n_delete_sized(void *p, unsigned size) __asm__("??3@YAXPAXI@Z");
void __cdecl h2n_delete_sized(void *p, unsigned size) { (void)size; h2n_free(p); }
/* array new/delete: clang calls operator new[] / delete[] where vc71 calls operator new / delete (the game's arrays
   are plain long/short ones: no cookie, so the same allocation) */
void *__cdecl h2n_new_array(unsigned size) __asm__("??_U@YAPAXI@Z");
void *__cdecl h2n_new_array(unsigned size) { return h2n_calloc(size); }
void __cdecl h2n_delete_array(void *p) __asm__("??_V@YAXPAX@Z");
void __cdecl h2n_delete_array(void *p) { h2n_free(p); }
void __cdecl h2n_delete_array_sized(void *p, unsigned size) __asm__("??_V@YAXPAXI@Z");
void __cdecl h2n_delete_array_sized(void *p, unsigned size) { (void)size; h2n_free(p); }
typedef void (__thiscall *member_function)(void *);
void __stdcall h2n_vector_constructor(void *p, unsigned size, int count, member_function construct, member_function destruct)
	__asm__("??_L@YGXPAXIHP6EX0@Z1@Z");
void __stdcall h2n_vector_constructor(void *p, unsigned size, int count, member_function construct, member_function destruct)
{
	(void)destruct;
	for (int i = 0; i < count; i++) construct((char *)p + i * size);
}
void __stdcall h2n_vector_destructor(void *p, unsigned size, int count, member_function destruct) __asm__("??_M@YGXPAXIHP6EX0@Z@Z");
void __stdcall h2n_vector_destructor(void *p, unsigned size, int count, member_function destruct)
{
	for (int i = count - 1; i >= 0; i--) destruct((char *)p + i * size);
}

/* the XDK's interlocked functions under the names tools/clang/xdk_shim.h gives them: the XDK declares them with a
   signature clang's builtins refuse, so a clang build of the layer's C++ files (xdsound) calls these */
long __stdcall h2n_xdk_interlocked_increment(long volatile *p) __asm__("_xdk_InterlockedIncrement@4");
long __stdcall h2n_xdk_interlocked_increment(long volatile *p) { return __sync_add_and_fetch(p, 1); }
long __stdcall h2n_xdk_interlocked_decrement(long volatile *p) __asm__("_xdk_InterlockedDecrement@4");
long __stdcall h2n_xdk_interlocked_decrement(long volatile *p) { return __sync_sub_and_fetch(p, 1); }
long __stdcall h2n_xdk_interlocked_exchange(long volatile *p, long v) __asm__("_xdk_InterlockedExchange@8");
long __stdcall h2n_xdk_interlocked_exchange(long volatile *p, long v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
long __stdcall h2n_xdk_interlocked_exchange_add(long volatile *p, long v) __asm__("_xdk_InterlockedExchangeAdd@8");
long __stdcall h2n_xdk_interlocked_exchange_add(long volatile *p, long v) { return __sync_fetch_and_add(p, v); }
long __stdcall h2n_xdk_interlocked_compare_exchange(long volatile *p, long v, long comparand)
	__asm__("_xdk_InterlockedCompareExchange@12");
long __stdcall h2n_xdk_interlocked_compare_exchange(long volatile *p, long v, long comparand)
{
	return __sync_val_compare_and_swap(p, comparand, v);
}

/* the plain vector destructor iterator (??_I; ??_M above is the exception-handling one): vc71 objects call it for
   arrays of objects with destructors (c_postgame_statistics_list's), and the clang build of main_menu no longer brings one;
   vc71's main_menu defines one, so this copy is weak */
void __stdcall h2n_vector_destructor_plain(void *p, unsigned size, int count, member_function destruct) __asm__("??_I@YGXPAXIHP6EX0@Z@Z")
	__attribute__((weak));   /* weak: a vc71 game object that defines it wins */
void __stdcall h2n_vector_destructor_plain(void *p, unsigned size, int count, member_function destruct)
{
	for (int i = count - 1; i >= 0; i--) destruct((char *)p + i * size);
}
