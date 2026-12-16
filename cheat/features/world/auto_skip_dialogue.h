#pragma once

#include "cheat/features/umg.h"

#include <cppsdk/SDK/UMG_Scenario_Dialogue_classes.hpp>

namespace cheat::features
{

    // Runs the dialogue's own next-line button, so choices stay with the player.
    class AutoSkipDialogue final : public core::Feature
    {
        public:
        AutoSkipDialogue();

        void drawMenu() override;
        void onTick(float deltaSeconds) override;
        void onDisable() override;

        private:
        using Clock = std::chrono::steady_clock;

        core::Field<float> m_interval{configPath("interval"), 0.2f};

        // Game thread.
        std::vector<sdk::WeakObject<SDK::UUMG_Scenario_Dialogue_C>> m_dialogues;
        Clock::time_point m_nextScan;
        Clock::time_point m_nextPress;
        bool m_logged = false;
    };

} // namespace cheat::features
