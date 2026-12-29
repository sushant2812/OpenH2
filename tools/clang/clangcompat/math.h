/* clang addition to the XDK's math.h, for H2C's mixed vc71 + clang build. After halo2-decompiled
   port/compat/math.h. vc71 builds sin, cos, atan2 and the like as the x87 instructions themselves
   (fsin, fcos, fpatan; 426 fsin and 4 library calls in our vc71 objects), and keeps a root's argument
   unrounded on x87. A C library's sin can differ in the last bit, so these do what vc71 does.
   The port_x87_ names are the ones upstream's float_rules.py knows: their results stay unrounded. */
#ifndef H2C_MATH_H
#define H2C_MATH_H

#include_next <math.h>

#if defined(__cplusplus) && defined(__i386__) && defined(__clang__)

extern "C" {
#define H2C_X87(name, arguments, code) \
	inline __attribute__((naked)) double __cdecl port_x87_##name arguments { __asm__(code "ret"); }
/* a double at a byte offset from esp: the first argument is at 4, the second at 12 */
#define H2C_X87_AT(instruction, place) instruction "l " place "(%esp)\n\t"
/* sqrt((1 - x)(1 + x)), for asin and acos through the arc tangent */
#define H2C_X87_ROOT "fld1\n\t" H2C_X87_AT("fsub", "4") "fld1\n\t" H2C_X87_AT("fadd", "4") "fmulp\n\tfsqrt\n\t"
H2C_X87(sin, (double x), H2C_X87_AT("fld", "4") "fsin\n\t")
H2C_X87(cos, (double x), H2C_X87_AT("fld", "4") "fcos\n\t")
H2C_X87(tan, (double x), H2C_X87_AT("fld", "4") "fptan\n\tfstp %st(0)\n\t")
H2C_X87(asin, (double x), H2C_X87_AT("fld", "4") H2C_X87_ROOT "fpatan\n\t")
H2C_X87(acos, (double x), H2C_X87_ROOT H2C_X87_AT("fld", "4") "fpatan\n\t")
H2C_X87(atan, (double x), H2C_X87_AT("fld", "4") "fld1\n\tfpatan\n\t")
H2C_X87(atan2, (double y, double x), H2C_X87_AT("fld", "4") H2C_X87_AT("fld", "12") "fpatan\n\t")
H2C_X87(log, (double x), "fldln2\n\t" H2C_X87_AT("fld", "4") "fyl2x\n\t")
H2C_X87(log10, (double x), "fldlg2\n\t" H2C_X87_AT("fld", "4") "fyl2x\n\t")
#undef H2C_X87
#undef H2C_X87_AT
#undef H2C_X87_ROOT
}

/* the game's calls (only a call: sin followed by a parenthesis) */
#define sin(x) port_x87_sin(x)
#define cos(x) port_x87_cos(x)
#define tan(x) port_x87_tan(x)
#define asin(x) port_x87_asin(x)
#define acos(x) port_x87_acos(x)
#define atan(x) port_x87_atan(x)
#define atan2(y, x) port_x87_atan2((y), (x))
#define log(x) port_x87_log(x)
#define log10(x) port_x87_log10(x)
#define sinf(x) ((float)port_x87_sin(x))
#define cosf(x) ((float)port_x87_cos(x))
#define tanf(x) ((float)port_x87_tan(x))
#define asinf(x) ((float)port_x87_asin(x))
#define acosf(x) ((float)port_x87_acos(x))
#define atanf(x) ((float)port_x87_atan(x))
#define atan2f(y, x) ((float)port_x87_atan2((y), (x)))
#define logf(x) ((float)port_x87_log(x))
#define log10f(x) ((float)port_x87_log10(x))

/* Under a root vc71 keeps products and sums in double: inside sqrt, local objects named dot3f and
   length_sq3f hide the game's float functions (real_math_types.h, same term order) and work in double. */
struct h2c_root_dot3f
{
	template <class A, class B> double operator()(A const *a, B const *b) const
	{
		return (double)a->i * b->i + (double)a->j * b->j + (double)a->k * b->k;
	}
};
struct h2c_root_length_sq3f
{
	template <class A> double operator()(A const *v) const
	{
		return (double)v->i * v->i + (double)v->j * v->j + (double)v->k * v->k;
	}
};
#define sqrt(x) __extension__({ _Pragma("clang fp eval_method(double)") \
	h2c_root_dot3f dot3f; \
	h2c_root_length_sq3f length_sq3f; \
	(void)dot3f; (void)length_sq3f; (sqrt)(x); })
/* vc71 uses the same instruction for both roots */
#define sqrtf(x) sqrt(x)

#endif
#endif /* H2C_MATH_H */
