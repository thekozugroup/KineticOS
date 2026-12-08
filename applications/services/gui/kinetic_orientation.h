/**
 * @file kinetic_orientation.h
 * GUI: KineticOS global wide flag.
 *
 * Set by the launcher when it switches between portrait and wide. Views marked
 * adaptive (see view_set_adaptive) are dispatched horizontal while the flag is set.
 */

#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Set the global wide flag
 *
 * @param      wide  true for the wide (horizontal) layout
 */
void kinetic_orientation_set_wide(bool wide);

/** Read the global wide flag
 *
 * @return     true if the wide (horizontal) layout is active
 */
bool kinetic_orientation_is_wide(void);

#ifdef __cplusplus
}
#endif
