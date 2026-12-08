#include "kinetic_orientation.h"

static bool kinetic_orientation_wide = false;

void kinetic_orientation_set_wide(bool wide) {
    kinetic_orientation_wide = wide;
}

bool kinetic_orientation_is_wide(void) {
    return kinetic_orientation_wide;
}
