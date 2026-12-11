/* Compiled as part of the native runtime library: host checks cannot masquerade
 * as a successful AROS PPC64 build. Backend API checks may compile individual
 * files against a different SDK, without this definition or target claim.
 */
#ifdef SCR_REQUIRE_AROS_PPC64
#if !defined(__AROS__) || (!defined(__powerpc64__) && !defined(__ppc64__) && !defined(__PPC64__))
#error "A real AROS PPC64 compiler and SDK are required"
#endif
#include <exec/types.h>
_Static_assert(sizeof(void *)==8 && sizeof(APTR)==8,"AROS PPC64 pointer ABI required");
_Static_assert(sizeof(ULONG)==4,"AROS ULONG must remain 32 bits");
#endif
typedef int scr_target_translation_unit;
