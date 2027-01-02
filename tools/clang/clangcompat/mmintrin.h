/* clang replacement for the MMX intrinsics the game uses (havok_sweep_box_slots: the swept box's slot masks).
   The XDK's mmintrin.h only declares them, for vc71 to expand; clang would call functions nobody defines
   (@_m_paddw@16 ...). Each one here gives the instruction's result word by word: paddw/psubw wrap at 16 bits,
   pcmpgtw is a signed compare giving 0xffff or 0, pand is a bitwise and. _m_empty is emms, as vc71 emits it. */
#include_next <mmintrin.h>
/* (with upstream's port/compat headers - clangcl_port2 - its mmintrin.h already writes these out element by element) */
#if !defined(H2C_MMINTRIN_COMPAT) && !defined(PORT_MMINTRIN_H)
#define H2C_MMINTRIN_COMPAT

static __inline __m64 h2c_m_paddw(__m64 a, __m64 b)
{
	__m64 r; for (int i = 0; i < 4; i++) r.m64_u16[i] = (unsigned short)(a.m64_u16[i] + b.m64_u16[i]); return r;
}
static __inline __m64 h2c_m_psubw(__m64 a, __m64 b)
{
	__m64 r; for (int i = 0; i < 4; i++) r.m64_u16[i] = (unsigned short)(a.m64_u16[i] - b.m64_u16[i]); return r;
}
static __inline __m64 h2c_m_pcmpgtw(__m64 a, __m64 b)
{
	__m64 r; for (int i = 0; i < 4; i++) r.m64_u16[i] = a.m64_i16[i] > b.m64_i16[i] ? 0xffff : 0; return r;
}
static __inline __m64 h2c_m_pand(__m64 a, __m64 b)
{
	__m64 r; r.m64_u64 = a.m64_u64 & b.m64_u64; return r;
}
static __inline void h2c_m_empty(void) { __asm__ __volatile__("emms"); }

#define _m_paddw h2c_m_paddw
#define _m_psubw h2c_m_psubw
#define _m_pcmpgtw h2c_m_pcmpgtw
#define _m_pand h2c_m_pand
#define _m_empty h2c_m_empty
#endif
