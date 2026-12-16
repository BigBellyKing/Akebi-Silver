#pragma once

#include <optional>

namespace cheat::features
{

    // The jump cooldown is a config float on each character's special move component, and on the
    // special move manager for the grapple hook.
    class NoJumpCooldown final : public core::Feature
    {
        public:
        NoJumpCooldown();

        void drawMenu() override;
        void onTick(float deltaSeconds) override;
        void onDisable() override;

        private:
        struct Original
        {
            sdk::WeakObject<SDK::USPSpecialMoveComponent> component;
            float cooldown = 0.0f;
        };

        void applyJump();
        void applyHook(bool wanted);

        core::Field<bool> m_grappleHook{configPath("grapple_hook"), true};

        // Game thread.
        std::vector<Original> m_originals;
        std::optional<float> m_hookOriginal;
    };

} // namespace cheat::features
