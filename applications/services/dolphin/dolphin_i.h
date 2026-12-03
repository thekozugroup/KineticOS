#pragma once

#include <furi.h>

#include <core/pubsub.h>

#include "dolphin.h"

struct Dolphin {
    FuriPubSub* pubsub;
};
