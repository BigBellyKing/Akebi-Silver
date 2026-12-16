#pragma once

#include "cheat/features/movement/mount.h"

#include <array>

namespace cheat::features
{
    class MountStamina final : public core::Feature
    {
        public:
        MountStamina();
        void onTick(float) override;
        void onDisable() override;

        private:
        using Config = SDK::FStaminaRuntimeConfig;
        static constexpr std::array costs{
            &Config::StaminaSprintCost,
            &Config::FlyingStaminaBaseCost,
            &Config::FlyingStaminaClimbExtraCost,
            &Config::FlyingStaminaSprintCost,
            &Config::FlyingStaminaCostMulti,
        };
        sdk::WeakObject<SDK::UVehicleGameplayUnit_Stamina> m_unit;
        Config* m_config{}; // Identity only. Reacquire the storage before every access.
        std::array<mount::ScaledValue, costs.size()> m_costs{};
        bool m_warned{};
    };
} // namespace cheat::features
