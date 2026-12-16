#pragma once

#include "sdk/game.h"

namespace sdk
{

    // Locates the engine globals, checks the engine layouts against this game build and points
    // the generated SDK at them. Call before using anything else here.
    bool initialize();

} // namespace sdk
