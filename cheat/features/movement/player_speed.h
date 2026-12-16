#pragma once

namespace cheat::features
{

    class PlayerSpeed final : public core::Feature
    {
        public:
        PlayerSpeed();

        void drawMenu() override;
        std::string statusText() const override;

        void onTick(float deltaSeconds) override;
        void onDisable() override;

        private:
        struct Original
        {
            bool combat = false;
            SDK::ESPMoveState state{};
            float maxSpeed = 0.0f;
            float maxAcceleration = 0.0f;
        };

        void track(SDK::USPCommonMoveComponent* movement);
        void write(float normalScale, float combatScale);
        void restore();

        core::Field<float> m_multiplier{configPath("multiplier"), 1.5f};
        core::Field<bool> m_inCombat{configPath("in_combat"), false};

        sdk::WeakObject<SDK::USPCommonMoveComponent> m_movement;
        std::vector<Original> m_originals;
        float m_appliedNormal = 1.0f;
        float m_appliedCombat = 1.0f;
        bool m_logged = false;
    };

} // namespace cheat::features
