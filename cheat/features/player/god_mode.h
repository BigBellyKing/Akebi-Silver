#pragma once

#include "cheat/features/player/body_state_hold.h"
#include "cheat/features/register.h"

namespace cheat::features
{

    class GodMode final : public core::Feature
    {
        public:
        GodMode()
            : Feature({
                  .id = "god_mode",
                  .name = "God Mode",
                  .section = sections::player,
                  .description = "Prevents damage to your active character.",
              })
        {
        }

        void onTick(float) override
        {
            m_invincible.sync(true);
        }
        void onDisable() override
        {
            m_invincible.releaseFielded();
        }
        void onIdle() override
        {
            m_invincible.sync(false);
        }

        private:
        BodyStateHold m_invincible{"God Mode",
                                   SDK::ECharacterBodyState::Invincible,
                                   &SDK::USPNPCDebugSystem::ExecuteSetPlayerInvincible};
    };

} // namespace cheat::features
