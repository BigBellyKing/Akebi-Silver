#pragma once

#include <chrono>
#include <functional>
#include <optional>

namespace cheat::features
{

    // Holds a party attribute at or above a target and gives back what it added. Without a script
    // component it uses the debug command (fielded character only), probed on first use.
    class AttributeBoost
    {
        public:
        // Maps the value a character had before any change to the value to hold.
        using Target = std::function<double(double original)>;

        AttributeBoost(std::string label, SDK::ESPAttributeType type);

        // Game thread. hold() is called every tick while the boost is wanted; release() keeps
        // working on later ticks until every touched character is back.
        void hold(const Target& target);
        void release();

        private:
        enum class Command
        {
            unknown,
            add,
            set
        };

        struct Pending
        {
            double before = 0.0;
            double addedBefore = 0.0;
            double value = 0.0;
            int checksLeft = 0;
        };

        struct Entry
        {
            sdk::WeakObject<SDK::ASPGameCharacterBase> character;
            bool viaScript = false;
            double original = 0.0;
            // What this boost currently contributes, in attribute units.
            double added = 0.0;
            // Attribute units moved per unit sent, as last measured.
            double gain = 1.0;
            // A change whose effect has not been read back yet.
            std::optional<Pending> pending;
            int misses = 0;
            bool finished = false;
        };

        void run(const Target* target);
        void track(SDK::ASPGameCharacterBase& character, bool viaScript);
        void step(Entry& entry, SDK::ASPGameCharacterBase& character, const Target* target,
                  bool fielded);
        bool settle(Entry& entry, double current);
        void learnCommand(const Pending& pending, double current);
        void send(Entry& entry, SDK::ASPGameCharacterBase& character, double current,
                  double desired, double change, bool fielded);
        std::optional<double> read(SDK::ASPGameCharacterBase& character, bool viaScript) const;
        void keepReleasing();

        template <class... Args>
        void note(std::format_string<Args...> text, Args&&... args);

        std::string m_label;
        SDK::ESPAttributeType m_type;

        std::vector<Entry> m_entries;
        std::chrono::steady_clock::time_point m_nextStep;
        Command m_command = Command::unknown;
        // Attribute units per unit of an assigning debug command.
        double m_scale = 1.0;
        double m_gain = 1.0;
        int m_unexplained = 0;
        int m_notes = 0;
        bool m_inFight = false;
        bool m_releasing = false;
        bool m_warned = false;
    };

} // namespace cheat::features
