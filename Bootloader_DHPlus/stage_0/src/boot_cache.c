#include "boot_cache.h"

/*
 * TODO:
 * Add LEON3-specific data-cache flush and instruction-cache invalidate here.
 *

*/

void boot_cache_sync_before_jump(void)
{
    /*
     * Temporary not implemented

     * Final implementation should flush D-cache and invalidate I-cache before
     * jumping to the selected image.
    */
}