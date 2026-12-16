#include "pch.h"

#include "cheat/features/combat/battle_actions.h"

#include "cheat/features/register.h"
#include "core/ui/notify.h"

#include <fonts/IconsFontAwesome6.h>

namespace cheat::features
{
    namespace
    {

        // Posted because hotkeys fire on the window thread and buttons on the render thread.
        template <class System, class Action>
        void runOn(const char* label, Action action)
        {
            core::features::post(
                [label, action]
                {
                    auto* system = sdk::getSystem<System>();
                    if (!system)
                    {
                        core::ui::notify::push(core::ui::notify::Type::warning,
                                               std::format("{}: system not available", label));
                        return;
                    }
                    action(*system);
                    core::ui::notify::push(core::ui::notify::Type::info, label);
                });
        }

    } // namespace

    BattleActions::BattleActions()
        : Feature({
              .id = "battle_actions",
              .name = "Battle Actions",
              .section = sections::combat,
              .description = "Kill or stun nearby enemies once. The server may reject kills.",
              .toggleable = false,
          })
    {
    }

    void BattleActions::drawMenu()
    {
        if (core::ui::actionButton(ICON_FA_SKULL "  Kill all monsters", m_killKey)) killAll();
        if (core::ui::actionButton(ICON_FA_BOLT "  Stun all monsters", m_stunKey)) stunAll();
    }

    void BattleActions::killAll()
    {
        runOn<SDK::USPBattleMonsterSystem>("Kill all monsters",
                                           [](auto& system) { system.KillAllCachedMonsters(); });
    }

    void BattleActions::stunAll()
    {
        runOn<SDK::USPMonsterManageSystem>("Stun all monsters",
                                           [](auto& system) { system.K2_Debug_StunToLimit(); });
    }

} // namespace cheat::features
