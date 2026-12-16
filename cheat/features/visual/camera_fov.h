#pragma once

namespace cheat::features
{

    // The engine's locked FOV replaces the view's after the camera pipeline has run, so it is
    // kept at the game's own FOV plus the offset.
    class CameraFov final : public core::Feature
    {
        public:
        CameraFov();

        void drawMenu() override;
        std::string statusText() const override;

        void onTick(float deltaSeconds) override;
        void onDisable() override;

        private:
        core::Field<float> m_offset{configPath("offset"), 15.0f};

        // Game thread.
        const SDK::APlayerCameraManager* m_camera = nullptr;
        float m_locked = 0.0f;
        bool m_logged = false;
    };

} // namespace cheat::features
