/* H2C: after upstream's port/compat/msvc.h, for the mixed vc71 + clang build. msvc.h makes __assume a call to
   port_assume_reached when its condition is a constant false; vc71 and plain clang treat it as a hint only. */
#ifdef __assume
#undef __assume
#endif

/* the XDK's names for upstream's type tags and device tables */
#include "port_names.h"
