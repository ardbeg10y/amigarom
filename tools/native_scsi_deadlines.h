/* Original native WD/NCR deadline control ABI. AROS Public License 1.1.
 * Private commands, not a standard AmigaOS scsi.device interface.
 * Pass this fixed versioned structure in io_Data, io_Length=sizeof(struct).
 * GET returns effective milliseconds. SET accepts 20..120000 ms per class;
 * zero selects the 2000 ms default. Settings belong to the opened unit and
 * affect subsequently executed hardware commands, including each retry.
 */
#ifndef AMIGAROM_SCSI_DEADLINES_H
#define AMIGAROM_SCSI_DEADLINES_H
#include <exec/types.h>
#define NSCMD_GETDEADLINES 0x8001
#define NSCMD_SETDEADLINES 0x8002
#define NS_DEADLINE_VERSION 1
#define NS_DEADLINE_DEFAULT 2000UL
#define NS_DEADLINE_MIN 20UL
#define NS_DEADLINE_MAX 120000UL
struct NativeSCSIDeadlines {
    ULONG version;
    ULONG read_ms,write_ms,flush_ms;
};
#endif
