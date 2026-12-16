#pragma once

namespace cheat::features
{

    // One-shot debug actions on the monsters the battle system has cached.
    class BattleActions final : public core::Feature
    {
        public:
        BattleActions();

        void drawMenu() override;

        private:
        static void killAll();
        static void stunAll();

        core::HotkeyField m_killKey{configPath("kill_key"), {}, &BattleActions::killAll};
        core::HotkeyField m_stunKey{configPath("stun_key"), {}, &BattleActions::stunAll};
    };

} // namespace cheat::features
