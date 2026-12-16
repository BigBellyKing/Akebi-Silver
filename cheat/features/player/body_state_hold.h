#pragma once

#include <optional>

namespace cheat::features
{

    // The debug system's invincible and super-armor switches put a counted hold on one body
    // state of the fielded character, under a key of their own. The count is read back from
    // the character on every tick: one hold is taken while the feature is on, and every hold is
    // given back while it is off, in the tick a character that still carries one is fielded.
    class BodyStateHold
    {
        public:
        using Setter = void (SDK::USPNPCDebugSystem::*)(bool);

        BodyStateHold(std::string name, SDK::ECharacterBodyState state, Setter setter);

        // Game thread, every tick.
        void sync(bool held);
        // For disable and unload, after which the next tick may not come.
        void releaseFielded();

        private:
        // Compared only, never dereferenced.
        struct Moment
        {
            const SDK::AActor* character = nullptr;
            bool inFight = false;
            bool held = false;

            bool operator==(const Moment&) const = default;
        };

        std::optional<int> holds(const SDK::ASPGameCharacterBase& character) const;
        void set(SDK::ASPGameCharacterBase& character, bool held, std::optional<int> before);

        std::string m_name;
        SDK::ECharacterBodyState m_state;
        Setter m_setter;

        // The last call the count did not answer. It is repeated only for another character or
        // fight state, so that a call landing elsewhere cannot stack.
        Moment m_unanswered;
        int m_logged = 0;
        bool m_counted = false;
    };

} // namespace cheat::features
