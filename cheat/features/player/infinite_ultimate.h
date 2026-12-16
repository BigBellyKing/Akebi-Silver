#pragma once

namespace cheat::features
{

    // Tops the ultimate up while in a fight.
    class InfiniteUltimate final : public core::Feature
    {
        public:
        InfiniteUltimate();

        void onTick(float deltaSeconds) override;

        private:
        // Game thread. ChargeUltimate's unit is undocumented: start with a 0-1 fraction and
        // switch to percent if a full charge does not fill it.
        float m_charge = 1.0f;
        bool m_charged = false;
    };

} // namespace cheat::features
