#pragma once

#include "core/config/hotkey.h"

namespace core::settings
{

    inline constexpr const char* sectionId = "settings";

    void registerFeatures();

    Hotkey menuKey();
    bool blockInput();
    bool showStatusOverlay();
    bool showFpsOverlay();
    bool showNotifications();

} // namespace core::settings
