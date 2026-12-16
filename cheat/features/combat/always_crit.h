#pragma once

#include "cheat/features/combat/attribute_boost.h"

namespace cheat::features
{

    class AlwaysCrit final : public core::Feature
    {
        public:
        AlwaysCrit();

        void onEnable() override;
        void onTick(float deltaSeconds) override;
        void onDisable() override;

        private:
        AttributeBoost m_chance{"Always Crit", SDK::ESPAttributeType::ATK_CriticalChance};
    };

} // namespace cheat::features
