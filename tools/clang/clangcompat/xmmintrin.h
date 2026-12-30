/* clang-cl replacement for the XDK's xmmintrin.h, for H2C's mixed vc71 + clang build.
   The XDK declares the SSE intrinsics as external functions that only vc71 knows how to
   expand; clang would call them. Here each one is the single SSE instruction vc71 emits.
   __m128 stays a 16-byte aligned *struct* holding m128_f32[4], as in the XDK, so C++
   names that mention it (__m128 *, __m128 &) mangle the same as vc71's. Based on
   halo2-decompiled port/compat/xmmintrin.h, cut down to x86 only. */
#ifndef _INCLUDED_MM2
#define _INCLUDED_MM2
#define H2C_CLANG_XMMINTRIN 1

#ifndef _MMINTRIN_H_INCLUDED
#include <mmintrin.h>
#endif
#if !defined(_INC_MALLOC) && __has_include(<malloc.h>)   /* (the XDK has it; upstream's port/compat does not - clangcl_port2) */
#include <malloc.h>
#endif

/* each intrinsic is one instruction, rounded by itself: never fused */
#pragma clang fp contract(off)

typedef float h2c_v4sf __attribute__((__vector_size__(16)));
typedef int h2c_v4si __attribute__((__vector_size__(16)));

typedef struct __m128
{
	union
	{
		float m128_f32[4];
		h2c_v4sf h2c_v;
	};
} __m128;

#define H2C_MM static __inline__ __attribute__((__always_inline__, __nodebug__))

H2C_MM __m128 h2c_m128(h2c_v4sf v) { __m128 r; r.h2c_v = v; return r; }
H2C_MM h2c_v4sf h2c_v(__m128 a) { return a.h2c_v; }
H2C_MM h2c_v4si h2c_vi(__m128 a) { return (h2c_v4si)a.h2c_v; }
H2C_MM __m128 h2c_m128i(h2c_v4si v) { return h2c_m128((h2c_v4sf)v); }
/* the instruction itself: clang 21 has no built-in call for it; elements 1-3 kept */
H2C_MM h2c_v4sf h2c_sqrtss(h2c_v4sf a) { __asm__("sqrtss %0, %0" : "+x"(a)); return a; }

/* four-wide arithmetic */
H2C_MM __m128 _mm_add_ps(__m128 a, __m128 b) { return h2c_m128(a.h2c_v + b.h2c_v); }
H2C_MM __m128 _mm_sub_ps(__m128 a, __m128 b) { return h2c_m128(a.h2c_v - b.h2c_v); }
H2C_MM __m128 _mm_mul_ps(__m128 a, __m128 b) { return h2c_m128(a.h2c_v * b.h2c_v); }
H2C_MM __m128 _mm_div_ps(__m128 a, __m128 b) { return h2c_m128(a.h2c_v / b.h2c_v); }
/* on a tie or NaN min and max take the second operand, as the instructions do */
H2C_MM __m128 _mm_min_ps(__m128 a, __m128 b) { return h2c_m128(__builtin_ia32_minps(a.h2c_v, b.h2c_v)); }
H2C_MM __m128 _mm_max_ps(__m128 a, __m128 b) { return h2c_m128(__builtin_ia32_maxps(a.h2c_v, b.h2c_v)); }

/* element 0 only; elements 1-3 from the first operand */
H2C_MM __m128 _mm_add_ss(__m128 a, __m128 b) { a.m128_f32[0] += b.m128_f32[0]; return a; }
H2C_MM __m128 _mm_sub_ss(__m128 a, __m128 b) { a.m128_f32[0] -= b.m128_f32[0]; return a; }
H2C_MM __m128 _mm_mul_ss(__m128 a, __m128 b) { a.m128_f32[0] *= b.m128_f32[0]; return a; }
H2C_MM __m128 _mm_div_ss(__m128 a, __m128 b) { a.m128_f32[0] /= b.m128_f32[0]; return a; }
H2C_MM __m128 _mm_sqrt_ss(__m128 a) { return h2c_m128(h2c_sqrtss(a.h2c_v)); }
/* the processor's own estimates, as vc71's rsqrtss / rcpss */
H2C_MM __m128 _mm_rsqrt_ss(__m128 a) { return h2c_m128(__builtin_ia32_rsqrtss(a.h2c_v)); }
H2C_MM __m128 _mm_rcp_ss(__m128 a) { return h2c_m128(__builtin_ia32_rcpss(a.h2c_v)); }

/* comparisons: all ones where true */
H2C_MM __m128 _mm_cmplt_ps(__m128 a, __m128 b) { return h2c_m128(__builtin_ia32_cmpltps(a.h2c_v, b.h2c_v)); }
H2C_MM __m128 _mm_cmple_ps(__m128 a, __m128 b) { return h2c_m128(__builtin_ia32_cmpleps(a.h2c_v, b.h2c_v)); }
H2C_MM __m128 _mm_cmpgt_ps(__m128 a, __m128 b) { return h2c_m128(__builtin_ia32_cmpltps(b.h2c_v, a.h2c_v)); }
H2C_MM __m128 _mm_cmpge_ps(__m128 a, __m128 b) { return h2c_m128(__builtin_ia32_cmpleps(b.h2c_v, a.h2c_v)); }
H2C_MM int _mm_movemask_ps(__m128 a) { return __builtin_ia32_movmskps(a.h2c_v); }

/* bitwise */
H2C_MM __m128 _mm_and_ps(__m128 a, __m128 b) { return h2c_m128i(h2c_vi(a) & h2c_vi(b)); }
H2C_MM __m128 _mm_or_ps(__m128 a, __m128 b) { return h2c_m128i(h2c_vi(a) | h2c_vi(b)); }
H2C_MM __m128 _mm_xor_ps(__m128 a, __m128 b) { return h2c_m128i(h2c_vi(a) ^ h2c_vi(b)); }
H2C_MM __m128 _mm_andnot_ps(__m128 a, __m128 b) { return h2c_m128i(~h2c_vi(a) & h2c_vi(b)); }

/* shuffle: a macro, the instruction needs i as a constant */
#define _MM_SHUFFLE(fp3, fp2, fp1, fp0) (((fp3) << 6) | ((fp2) << 4) | ((fp1) << 2) | ((fp0)))
#define _mm_shuffle_ps(a, b, i) h2c_m128(__builtin_ia32_shufps(h2c_v(a), h2c_v(b), (i)))

/* setting elements; _mm_set_ps lists them from element 3 down to 0 */
H2C_MM __m128 _mm_setzero_ps(void) { __m128 r = {{{0.0f, 0.0f, 0.0f, 0.0f}}}; return r; }
H2C_MM __m128 _mm_set_ss(float x) { __m128 r = {{{x, 0.0f, 0.0f, 0.0f}}}; return r; }
H2C_MM __m128 _mm_set1_ps(float x) { __m128 r = {{{x, x, x, x}}}; return r; }
H2C_MM __m128 _mm_set_ps1(float x) { return _mm_set1_ps(x); }
H2C_MM __m128 _mm_set_ps(float e3, float e2, float e1, float e0) { __m128 r = {{{e0, e1, e2, e3}}}; return r; }
H2C_MM __m128 _mm_setr_ps(float e0, float e1, float e2, float e3) { __m128 r = {{{e0, e1, e2, e3}}}; return r; }

/* loads and stores; _ps forms need 16-byte aligned addresses, as the instructions do */
H2C_MM __m128 _mm_load_ps(float const *p) { return h2c_m128(*(h2c_v4sf const *)p); }
H2C_MM __m128 _mm_load_ss(float const *p) { return _mm_set_ss(*p); }
H2C_MM __m128 _mm_load_ps1(float const *p) { return _mm_set1_ps(*p); }
H2C_MM void _mm_store_ps(float *p, __m128 a) { *(h2c_v4sf *)p = a.h2c_v; }
H2C_MM void _mm_store_ss(float *p, __m128 a) { *p = a.m128_f32[0]; }
H2C_MM float _mm_cvtss_f32(__m128 a) { return a.m128_f32[0]; }

/* prefetch: the XDK's hint numbers, mapped to clang's locality */
#define _MM_HINT_T0 1
#define _MM_HINT_T1 2
#define _MM_HINT_T2 3
#define _MM_HINT_NTA 0
#define _mm_prefetch(p, h) __builtin_prefetch((p), 0, (h) == 1 ? 3 : (h) == 2 ? 2 : (h) == 3 ? 1 : 0)

/* _mm_getcsr and _mm_setcsr are clang's own built-in calls on x86 */

#define _MM_ALIGN16 __declspec(align(16))
#define _MM_TRANSPOSE4_PS(row0, row1, row2, row3) { \
	__m128 tmp3, tmp2, tmp1, tmp0; \
	tmp0 = _mm_shuffle_ps((row0), (row1), 0x44); \
	tmp2 = _mm_shuffle_ps((row0), (row1), 0xEE); \
	tmp1 = _mm_shuffle_ps((row2), (row3), 0x44); \
	tmp3 = _mm_shuffle_ps((row2), (row3), 0xEE); \
	(row0) = _mm_shuffle_ps(tmp0, tmp1, 0x88); \
	(row1) = _mm_shuffle_ps(tmp0, tmp1, 0xDD); \
	(row2) = _mm_shuffle_ps(tmp2, tmp3, 0x88); \
	(row3) = _mm_shuffle_ps(tmp2, tmp3, 0xDD); }

#define _MM_EXCEPT_MASK 0x003f
#define _MM_MASK_MASK 0x1f80
#define _MM_ROUND_MASK 0x6000
#define _MM_ROUND_NEAREST 0x0000
#define _MM_ROUND_DOWN 0x2000
#define _MM_ROUND_UP 0x4000
#define _MM_ROUND_TOWARD_ZERO 0x6000
#define _MM_FLUSH_ZERO_MASK 0x8000
#define _MM_FLUSH_ZERO_ON 0x8000
#define _MM_FLUSH_ZERO_OFF 0x0000
#define _MM_SET_ROUNDING_MODE(mode) _mm_setcsr((_mm_getcsr() & ~_MM_ROUND_MASK) | (mode))
#define _MM_GET_ROUNDING_MODE() (_mm_getcsr() & _MM_ROUND_MASK)
#define _MM_SET_FLUSH_ZERO_MODE(mode) _mm_setcsr((_mm_getcsr() & ~_MM_FLUSH_ZERO_MASK) | (mode))

/* back to the game's own arithmetic: float_unit.py tells it apart by the contraction flag (upstream compat/msvc.h) */
#pragma clang fp contract(fast)
#undef H2C_MM
#endif /* _INCLUDED_MM2 */
