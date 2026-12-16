#pragma once

#include "cheat/features/movement/teleport.h"

namespace cheat::features
{

    // Steps through Teleport's saved positions of the current map in list order. Stored as JSON in
    // the config file, which doubles as import and export.
    class TeleportRoute final : public core::Feature
    {
        public:
        explicit TeleportRoute(Teleport& teleport);

        void drawMenu() override;
        void onEnable() override;
        void onTick(float deltaSeconds) override;

        private:
        using Clock = std::chrono::steady_clock;

        void postStep(int direction);
        bool step(int direction);

        Teleport& m_teleport;
        core::Field<float> m_wait{configPath("wait"), 5.0f};
        core::Field<bool> m_loop{configPath("loop"), false};
        core::HotkeyField m_nextKey{configPath("next_key"), {}, [this] { postStep(1); }};
        core::HotkeyField m_previousKey{configPath("previous_key"), {}, [this] { postStep(-1); }};

        // Game thread.
        std::vector<SavedPosition> m_stops;
        std::string m_profile;
        std::ptrdiff_t m_stop = -1;
        Clock::time_point m_leaveAt;
        bool m_travelling = false;
    };

} // namespace cheat::features
