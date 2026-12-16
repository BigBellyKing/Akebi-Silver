#pragma once

namespace cheat::features
{
    class Cinematics final : public core::Feature
    {
        public:
        Cinematics();
        void drawMenu() override;
        void onTick(float) override;
        void onDisable() override;

        private:
        void restore();
        core::Field<bool> m_video{configPath("video"), true};
        core::Field<float> m_speed{configPath("speed"), 6.0f};
        sdk::WeakObject<SDK::USPMediaPlayerHandle> m_media;
        sdk::WeakObject<SDK::USPBScenarioSequenceTemplateControl> m_sequence;
        int m_sequenceId = -1;
        int m_videoId = -1;
        float m_original = 1.0f;
        float m_written = 0.0f;
    };
} // namespace cheat::features
