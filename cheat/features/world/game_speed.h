#pragma once

namespace cheat::features
{

    // Through the engine's global time dilation.
    class GameSpeed final : public core::Feature
    {
        public:
        GameSpeed();

        void drawMenu() override;
        std::string statusText() const override;

        void onTick(float deltaSeconds) override;
        void onDisable() override;

        private:
        void restore();

        core::Field<float> m_speed{configPath("speed"), 2.0f};
        core::Field<bool> m_pauseInFight{configPath("pause_in_fight"), true};

        // Game thread; 0 when nothing is applied.
        float m_written = 0.0f;
    };

} // namespace cheat::features
