/* H2C, for the build on upstream's port headers (clangcl_port2.py: this folder is searched first): <math.h> with the
   Microsoft C library's declarations of the console's era, in the form its math.h gives them, so that a game file built
   without the XDK compiles to the same object as with it. Upstream's port/compat/math.h is written for its own float
   step (sqrt as a macro evaluated in double, its own float overloads) and changes the code clang makes in about 60 files.
   This is the plain C/C++ library interface: double functions, their float and long double forms as inline calls of
   the double ones, and the C++ overloads. Then tools/clang/clangcompat/math.h adds the x87 sin/cos/atan2 (it reads
   the next <math.h>, upstream's, which the guard below makes empty). */
#ifndef H2C_PORTINC_MATH_H
#define H2C_PORTINC_MATH_H
#define PORT_MATH_H 1               /* (upstream's port/compat/math.h: not read) */

#ifdef __cplusplus
extern "C" {
#endif

struct _exception { int type; char *name; double arg1, arg2, retval; };
#ifndef __cplusplus
struct _complex { double x, y; };
#endif

#define _DOMAIN     1
#define _SING       2
#define _OVERFLOW   3
#define _UNDERFLOW  4
#define _TLOSS      5
#define _PLOSS      6
extern double _HUGE;
#define HUGE_VAL _HUGE

int     __cdecl abs(int);
double  __cdecl acos(double);
double  __cdecl asin(double);
double  __cdecl atan(double);
double  __cdecl atan2(double, double);
double  __cdecl cos(double);
double  __cdecl cosh(double);
double  __cdecl exp(double);
double  __cdecl fabs(double);
double  __cdecl fmod(double, double);
long    __cdecl labs(long);
double  __cdecl log(double);
double  __cdecl log10(double);
double  __cdecl pow(double, double);
double  __cdecl sin(double);
double  __cdecl sinh(double);
double  __cdecl tan(double);
double  __cdecl tanh(double);
double  __cdecl sqrt(double);
double  __cdecl atof(const char *);
double  __cdecl ceil(double);
double  __cdecl floor(double);
double  __cdecl frexp(double, int *);
double  __cdecl _hypot(double, double);
double  __cdecl ldexp(double, int);
int     __cdecl _matherr(struct _exception *);
double  __cdecl modf(double, double *);

#ifndef __cplusplus
#define acosf(x)    ((float)acos((double)(x)))
#define asinf(x)    ((float)asin((double)(x)))
#define atanf(x)    ((float)atan((double)(x)))
#define atan2f(x,y) ((float)atan2((double)(x), (double)(y)))
#define ceilf(x)    ((float)ceil((double)(x)))
#define cosf(x)     ((float)cos((double)(x)))
#define coshf(x)    ((float)cosh((double)(x)))
#define expf(x)     ((float)exp((double)(x)))
#define fabsf(x)    ((float)fabs((double)(x)))
#define floorf(x)   ((float)floor((double)(x)))
#define fmodf(x,y)  ((float)fmod((double)(x), (double)(y)))
#define logf(x)     ((float)log((double)(x)))
#define log10f(x)   ((float)log10((double)(x)))
#define powf(x,y)   ((float)pow((double)(x), (double)(y)))
#define sinf(x)     ((float)sin((double)(x)))
#define sinhf(x)    ((float)sinh((double)(x)))
#define sqrtf(x)    ((float)sqrt((double)(x)))
#define tanf(x)     ((float)tan((double)(x)))
#define tanhf(x)    ((float)tanh((double)(x)))
#else
inline long double acosl(long double _X) { return (acos((double)_X)); }
inline long double asinl(long double _X) { return (asin((double)_X)); }
inline long double atanl(long double _X) { return (atan((double)_X)); }
inline long double atan2l(long double _X, long double _Y) { return (atan2((double)_X, (double)_Y)); }
inline long double ceill(long double _X) { return (ceil((double)_X)); }
inline long double cosl(long double _X) { return (cos((double)_X)); }
inline long double coshl(long double _X) { return (cosh((double)_X)); }
inline long double expl(long double _X) { return (exp((double)_X)); }
inline long double fabsl(long double _X) { return (fabs((double)_X)); }
inline long double floorl(long double _X) { return (floor((double)_X)); }
inline long double fmodl(long double _X, long double _Y) { return (fmod((double)_X, (double)_Y)); }
inline long double frexpl(long double _X, int *_Y) { return (frexp((double)_X, _Y)); }
inline long double ldexpl(long double _X, int _Y) { return (ldexp((double)_X, _Y)); }
inline long double logl(long double _X) { return (log((double)_X)); }
inline long double log10l(long double _X) { return (log10((double)_X)); }
inline long double modfl(long double _X, long double *_Y)
	{ double _Di, _Df = modf((double)_X, &_Di); *_Y = (long double)_Di; return (_Df); }
inline long double powl(long double _X, long double _Y) { return (pow((double)_X, (double)_Y)); }
inline long double sinl(long double _X) { return (sin((double)_X)); }
inline long double sinhl(long double _X) { return (sinh((double)_X)); }
inline long double sqrtl(long double _X) { return (sqrt((double)_X)); }
inline long double tanl(long double _X) { return (tan((double)_X)); }
inline long double tanhl(long double _X) { return (tanh((double)_X)); }
inline float frexpf(float _X, int *_Y) { return ((float)frexp((double)_X, _Y)); }
inline float ldexpf(float _X, int _Y) { return ((float)ldexp((double)_X, _Y)); }
inline float acosf(float _X) { return ((float)acos((double)_X)); }
inline float asinf(float _X) { return ((float)asin((double)_X)); }
inline float atanf(float _X) { return ((float)atan((double)_X)); }
inline float atan2f(float _X, float _Y) { return ((float)atan2((double)_X, (double)_Y)); }
inline float ceilf(float _X) { return ((float)ceil((double)_X)); }
inline float cosf(float _X) { return ((float)cos((double)_X)); }
inline float coshf(float _X) { return ((float)cosh((double)_X)); }
inline float expf(float _X) { return ((float)exp((double)_X)); }
inline float fabsf(float _X) { return ((float)fabs((double)_X)); }
inline float floorf(float _X) { return ((float)floor((double)_X)); }
inline float fmodf(float _X, float _Y) { return ((float)fmod((double)_X, (double)_Y)); }
inline float logf(float _X) { return ((float)log((double)_X)); }
inline float log10f(float _X) { return ((float)log10((double)_X)); }
inline float modff(float _X, float *_Y)
	{ double _Di, _Df = modf((double)_X, &_Di); *_Y = (float)_Di; return ((float)_Df); }
inline float powf(float _X, float _Y) { return ((float)pow((double)_X, (double)_Y)); }
inline float sinf(float _X) { return ((float)sin((double)_X)); }
inline float sinhf(float _X) { return ((float)sinh((double)_X)); }
inline float sqrtf(float _X) { return ((float)sqrt((double)_X)); }
inline float tanf(float _X) { return ((float)tan((double)_X)); }
inline float tanhf(float _X) { return ((float)tanh((double)_X)); }
#endif

#ifdef __cplusplus
}

extern "C++" {
template<class _Ty> inline _Ty _Pow_int(_Ty _X, int _Y)
{
	unsigned int _N;
	if (_Y >= 0) _N = _Y;
	else _N = -_Y;
	for (_Ty _Z = _Ty(1); ; _X *= _X)
	{
		if ((_N & 1) != 0) _Z *= _X;
		if ((_N >>= 1) == 0) return (_Y < 0 ? _Ty(1) / _Z : _Z);
	}
}
/* abs(long): upstream port_crt.h has it (the same value) */
inline double __cdecl abs(double _X) { return (fabs(_X)); }
inline double __cdecl pow(double _X, int _Y) { return (_Pow_int(_X, _Y)); }
inline double __cdecl pow(int _X, int _Y) { return (_Pow_int(_X, _Y)); }
inline float __cdecl abs(float _X) { return (fabsf(_X)); }
inline float __cdecl acos(float _X) { return (acosf(_X)); }
inline float __cdecl asin(float _X) { return (asinf(_X)); }
inline float __cdecl atan(float _X) { return (atanf(_X)); }
inline float __cdecl atan2(float _Y, float _X) { return (atan2f(_Y, _X)); }
inline float __cdecl ceil(float _X) { return (ceilf(_X)); }
inline float __cdecl cos(float _X) { return (cosf(_X)); }
inline float __cdecl cosh(float _X) { return (coshf(_X)); }
inline float __cdecl exp(float _X) { return (expf(_X)); }
inline float __cdecl fabs(float _X) { return (fabsf(_X)); }
inline float __cdecl floor(float _X) { return (floorf(_X)); }
inline float __cdecl fmod(float _X, float _Y) { return (fmodf(_X, _Y)); }
inline float __cdecl frexp(float _X, int *_Y) { return (frexpf(_X, _Y)); }
inline float __cdecl ldexp(float _X, int _Y) { return (ldexpf(_X, _Y)); }
inline float __cdecl log(float _X) { return (logf(_X)); }
inline float __cdecl log10(float _X) { return (log10f(_X)); }
inline float __cdecl modf(float _X, float *_Y) { return (modff(_X, _Y)); }
inline float __cdecl pow(float _X, float _Y) { return (powf(_X, _Y)); }
inline float __cdecl pow(float _X, int _Y) { return (_Pow_int(_X, _Y)); }
inline float __cdecl sin(float _X) { return (sinf(_X)); }
inline float __cdecl sinh(float _X) { return (sinhf(_X)); }
inline float __cdecl sqrt(float _X) { return (sqrtf(_X)); }
inline float __cdecl tan(float _X) { return (tanf(_X)); }
inline float __cdecl tanh(float _X) { return (tanhf(_X)); }
inline long double __cdecl abs(long double _X) { return (fabsl(_X)); }
inline long double __cdecl acos(long double _X) { return (acosl(_X)); }
inline long double __cdecl asin(long double _X) { return (asinl(_X)); }
inline long double __cdecl atan(long double _X) { return (atanl(_X)); }
inline long double __cdecl atan2(long double _Y, long double _X) { return (atan2l(_Y, _X)); }
inline long double __cdecl ceil(long double _X) { return (ceill(_X)); }
inline long double __cdecl cos(long double _X) { return (cosl(_X)); }
inline long double __cdecl cosh(long double _X) { return (coshl(_X)); }
inline long double __cdecl exp(long double _X) { return (expl(_X)); }
inline long double __cdecl fabs(long double _X) { return (fabsl(_X)); }
inline long double __cdecl floor(long double _X) { return (floorl(_X)); }
inline long double __cdecl fmod(long double _X, long double _Y) { return (fmodl(_X, _Y)); }
inline long double __cdecl frexp(long double _X, int *_Y) { return (frexpl(_X, _Y)); }
inline long double __cdecl ldexp(long double _X, int _Y) { return (ldexpl(_X, _Y)); }
inline long double __cdecl log(long double _X) { return (logl(_X)); }
inline long double __cdecl log10(long double _X) { return (log10l(_X)); }
inline long double __cdecl modf(long double _X, long double *_Y) { return (modfl(_X, _Y)); }
inline long double __cdecl pow(long double _X, long double _Y) { return (powl(_X, _Y)); }
inline long double __cdecl pow(long double _X, int _Y) { return (_Pow_int(_X, _Y)); }
inline long double __cdecl sin(long double _X) { return (sinl(_X)); }
inline long double __cdecl sinh(long double _X) { return (sinhl(_X)); }
inline long double __cdecl sqrt(long double _X) { return (sqrtl(_X)); }
inline long double __cdecl tan(long double _X) { return (tanl(_X)); }
inline long double __cdecl tanh(long double _X) { return (tanhl(_X)); }
}
#endif

#endif /* H2C_PORTINC_MATH_H */

#include "../clangcompat/math.h"
