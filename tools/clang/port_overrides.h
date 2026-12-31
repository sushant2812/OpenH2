/* H2C: after upstream's port/compat/msvc.h, for the mixed vc71 + clang build. msvc.h makes __assume a call to
   port_assume_reached when its condition is a constant false; vc71 and plain clang treat it as a hint only. */
#ifdef __assume
#undef __assume
#endif

/* the XDK's names for upstream's type tags and device tables */
#include "port_names.h"

/* msvc.h reads `T()` as plain `T` for five classes (`new T()` must not clear them, as vc71 does not). The stand-in
   callers tools/build.py generates copy-construct them (`T(*(T *)p)`) and call their destructors (`~T()`), which no
   macro can tell apart (4 files fail). Undone here, so these build as with the XDK's headers (clang clears them, as the
   tested clang builds do). Whether that clearing shows (upstream: the Havok block size, two tables in the network's
   shutdown) is a question for the files that new these classes. */
#ifdef __cplusplus
#undef c_havok_processor_clock
#undef c_havok_array_service
#undef last_object_3101c0
#undef c_simulation_event_dispatcher
#undef c_entry_table
#endif

/* string.h makes every memcpy of a constant size a forward copy of its own (as vc71's rep movsd copies, which an
   overlapping copy upward relies on: upstream names visible_geometry_reset in render_visibility_lists, a file still
   vc71 here). The XDK-header clang build has clang's own copy; read first and undone, so the two builds are the same
   objects. (A clang render_visibility_lists would want it back.) */
#include <string.h>
#undef memcpy
