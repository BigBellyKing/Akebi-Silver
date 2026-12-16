#pragma once

#include "cheat/features/umg.h"

#include <cppsdk/SDK/UMG_Common_Btn_Primary_Dark_classes.hpp>
#include <cppsdk/SDK/UMG_Common_Btn_Skip_classes.hpp>
#include <cppsdk/SDK/UMG_Scenario_Description_classes.hpp>
#include <cppsdk/SDK/UMG_Scenario_DialogueB_classes.hpp>

namespace cheat::features
{

    // Runs the game's own Skip button and confirms its summary popup, so scenes the game does not
    // let you skip stay unskipped.
    class AutoSkipCutscene final : public core::Feature
    {
        public:
        AutoSkipCutscene();

        void onTick(float deltaSeconds) override;
        void onDisable() override;

        private:
        using Clock = std::chrono::steady_clock;

        bool confirmPopup();
        bool pressSkip();
        void revealSkip();

        // Game thread.
        std::vector<sdk::WeakObject<SDK::UUMG_Common_Btn_Skip_C>> m_skipButtons;
        std::vector<sdk::WeakObject<SDK::UUMG_Scenario_Description_C>> m_popups;
        std::vector<sdk::WeakObject<SDK::UUMG_Scenario_DialogueB_C>> m_cinematics;
        Clock::time_point m_nextScan;
        Clock::time_point m_nextPress;
        bool m_loggedSkip = false;
        bool m_loggedConfirm = false;
    };

} // namespace cheat::features
