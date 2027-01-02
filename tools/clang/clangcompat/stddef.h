/* clang: the XDK's stddef.h, with offsetof as clang's builtin. The XDK's offsetof is &((s *)0)->m: for a member of a
   class's second (or later) base, clang's constant evaluator converts the null pointer to that base and keeps it
   null, so the base's offset is lost (c_havok_contact_threshold_listener's field_4 came out 4, not 0xc); vc71 adds it.
   __builtin_offsetof gives vc71's value in every case. */
#include_next <stddef.h>
#undef offsetof
#define offsetof(s, m) __builtin_offsetof(s, m)
