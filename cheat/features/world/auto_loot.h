#pragma once

#include "cheat/features/visual/esp_names.h"
#include <cppsdk/SDK/UMG_BigWorld_InteractingObject_MultiList_classes.hpp>
#include <cppsdk/SDK/UMG_Common_InteractingObject_classes.hpp>
#include <vector>

namespace cheat::features
{
    class LootRange;
    class AutoLoot final : public core::Feature
    {
        public:
        explicit AutoLoot(LootRange& range);
        void drawMenu() override;
        void onTick(float) override;
        void onDisable() override;

        private:
        using Clock = std::chrono::steady_clock;
        using List = SDK::UUMG_BigWorld_InteractingObject_MultiList_C;
        struct Click
        {
            sdk::WeakObject<SDK::AInteractingActor> actor;
            sdk::WeakObject<SDK::UUMG_Common_InteractingObject_C> row;
            std::string text;
        };
        LootRange& m_range;
        core::Field<bool> m_crates{configPath("crates"), true};
        core::Field<bool> m_pickups{configPath("pickups"), true};
        core::Field<bool> m_resources{configPath("resources"), false};
        core::Field<bool> m_chests{configPath("chests"), false};
        std::vector<Click> m_clicked;
        std::shared_ptr<esp::NameLoader> m_names = esp::NameLoader::shared();
        std::vector<sdk::WeakObject<List>> m_lists;
        Clock::time_point m_widgetScan{};
        int m_promptLogs = 0;
        int m_scanLogs = 0;
        int m_logs = 0;
        int m_gateLogs = 0;
    };
} // namespace cheat::features
