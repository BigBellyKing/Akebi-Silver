#pragma once

namespace core::crash
{

    // Logs fatal exceptions as they are raised, before the game's own crash reporter takes over.
    void install();
    void uninstall();

} // namespace core::crash
