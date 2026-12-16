#pragma once

#include <optional>

namespace cheat::features
{

    // Holds a day period and weather through the time-of-day system's own setter.
    class TimeOfDay final : public core::Feature
    {
        public:
        TimeOfDay();

        void drawMenu() override;
        void onTick(float deltaSeconds) override;
        void onDisable() override;

        private:
        struct Setting
        {
            int period = 0;
            int weather = 0;

            bool operator==(const Setting&) const = default;
        };

        core::Field<int> m_period{configPath("period"), 1};
        core::Field<int> m_weather{configPath("weather"), 0};

        // Game thread.
        std::optional<Setting> m_original;
        std::optional<Setting> m_logged;
        std::chrono::steady_clock::time_point m_nextApply;
    };

} // namespace cheat::features
