/* Original polygon sorting uses bounded scratch beyond the small Shell stack.
 * Test programs use the same explicit AROS startup stack as the application.
 */
#include <exec/types.h>
ULONG __stack = 131072;
