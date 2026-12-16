#pragma once

namespace cheat::features::mount
{
    SDK::ASPGameCharacterBase* currentHorse();
    SDK::UHorseRidingGameplayComp* gameplay(SDK::ASPGameCharacterBase* horse);

    // Track per-instance values. A new value supplied by the game becomes the baseline.
    class ScaledValue
    {
        public:
        void apply(float& value, float factor);
        void restore(float& value);

        private:
        float m_original{};
        float m_written{};
        bool m_active{};
    };
} // namespace cheat::features::mount
