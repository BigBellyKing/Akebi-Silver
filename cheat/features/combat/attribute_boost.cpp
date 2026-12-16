#include "pch.h"

#include "cheat/features/combat/attribute_boost.h"

#include "cheat/features/combat/battle.h"
#include "core/ui/notify.h"

#include <cmath>

namespace cheat::features
{
    namespace
    {

        using Clock = std::chrono::steady_clock;

        constexpr std::chrono::milliseconds stepInterval{250};
        // Debug commands can be queued, so their effect is awaited for this many steps.
        constexpr int debugSettleChecks = 8;
        constexpr int maxMisses = 3;
        constexpr int maxUnexplained = 2;
        constexpr int noteLimit = 24;
        // The smallest change the debug command can make, sent once to learn what it does.
        constexpr double probeValue = 1.0;
        constexpr double minGain = 1e-3;
        constexpr double maxGain = 1e5;

        double slackFor(double desired, double original)
        {
            return 0.005 * std::max(std::abs(desired), std::abs(original)) + 1e-9;
        }

        bool isUnchanged(double before, double after)
        {
            return std::abs(after - before) <= 1e-9 * std::max(1.0, std::abs(before));
        }

        // The debug command takes whole numbers, possibly in a coarser unit than the attribute.
        std::optional<double> scaleOf(double change, double value)
        {
            for (const double scale : {1.0, 10.0, 100.0, 1000.0, 10000.0})
            {
                const double expected = value * scale;
                if (std::abs(change - expected) <= std::max(1.0, 0.01 * std::abs(expected)))
                    return scale;
            }
            return std::nullopt;
        }

        bool debugCommandPresent()
        {
            static const bool present = battle::has<SDK::USPNPCDebugSystem>(
                "SPNPCDebugSystem", "ExecuteChangePlayerAttribute");
            return present;
        }

    } // namespace

    AttributeBoost::AttributeBoost(std::string label, SDK::ESPAttributeType type)
        : m_label(std::move(label))
        , m_type(type)
    {
    }

    template <class... Args>
    void AttributeBoost::note(std::format_string<Args...> text, Args&&... args)
    {
        if (m_notes >= noteLimit) return;
        ++m_notes;
        LOG_INFO("{}: {}", m_label, std::format(text, std::forward<Args>(args)...));
    }

    void AttributeBoost::hold(const Target& target)
    {
        m_releasing = false;
        const Clock::time_point now = Clock::now();
        if (now < m_nextStep) return;
        m_nextStep = now + stepInterval;
        run(&target);
    }

    void AttributeBoost::release()
    {
        m_warned = false;
        m_notes = 0;
        if (m_entries.empty() || std::exchange(m_releasing, true)) return;
        keepReleasing();
    }

    // Posted again every tick while characters are left: benched ones can only be reached by
    // the debug command once they are fielded, and onTick does not run for a disabled feature.
    void AttributeBoost::keepReleasing()
    {
        if (!m_releasing) return;
        if (const Clock::time_point now = Clock::now(); now >= m_nextStep)
        {
            m_nextStep = now + stepInterval;
            run(nullptr);
        }
        if (m_entries.empty())
        {
            m_releasing = false;
            return;
        }
        core::features::post([this] { keepReleasing(); });
    }

    void AttributeBoost::run(const Target* target)
    {
        std::erase_if(m_entries, [](const Entry& entry) { return !entry.character; });
        const SDK::USPRoleManagerSystem* manager = battle::roleManager();
        if (!manager) return;

        // Entering or leaving a fight can rebuild attributes, so failed changes get new tries.
        const bool inFight = manager->IsInFight();
        if (std::exchange(m_inFight, inFight) != inFight)
        {
            for (Entry& entry : m_entries)
                entry.misses = 0;
        }

        if (target)
        {
            const bool viaScript = battle::scriptAttributes() != nullptr;
            for (SDK::ASPGameCharacterBase* character : battle::party())
                track(*character, viaScript);
        }
        const SDK::ASPGameCharacterBase* fielded = manager->Ca_GetCurrentCharacter();
        for (Entry& entry : m_entries)
        {
            if (SDK::ASPGameCharacterBase* character = entry.character.get())
                step(entry, *character, target, character == fielded);
        }
        if (!target) std::erase_if(m_entries, [](const Entry& entry) { return entry.finished; });
    }

    void AttributeBoost::track(SDK::ASPGameCharacterBase& character, bool viaScript)
    {
        const auto known = std::ranges::find_if(
            m_entries, [&](const Entry& entry) { return entry.character == &character; });
        if (known != m_entries.end())
        {
            known->finished = false;
            return;
        }

        std::optional<double> original;
        if (viaScript || debugCommandPresent()) original = read(character, viaScript);
        if (!original)
        {
            if (std::exchange(m_warned, true)) return;
            LOG_WARNING("{}: attribute {} is out of reach: no script component, and the debug "
                        "command is {} with no attribute bridge to read it back",
                        m_label,
                        battle::attributeId(m_type),
                        debugCommandPresent() ? "present" : "missing");
            core::ui::notify::push(core::ui::notify::Type::warning,
                                   std::format("{}: not available here, see the log", m_label));
            return;
        }
        m_entries.push_back({.character = &character,
                             .viaScript = viaScript,
                             .original = *original,
                             .gain = m_gain});
        note("{} starts at {:.2f}, through the {}",
             character.GetName(),
             *original,
             viaScript ? "script component" : "debug system");
    }

    void AttributeBoost::step(Entry& entry, SDK::ASPGameCharacterBase& character,
                              const Target* target, bool fielded)
    {
        const std::optional<double> value = read(character, entry.viaScript);
        if (!value) return;
        const double current = *value;
        if (entry.pending && !settle(entry, current)) return;

        const double desired =
            target ? std::max((*target)(entry.original), entry.original) : entry.original;
        const double slack = slackFor(desired, entry.original);
        // Above the target only the part this boost no longer needs is taken back, so buffs
        // of the game's own stay.
        double change = 0.0;
        if (current > desired)
            change = -std::clamp(entry.added - (desired - entry.original), 0.0, current - desired);
        else if (target)
            change = desired - current;

        const bool settled = std::abs(change) <= slack;
        if (!settled && entry.misses < maxMisses && m_unexplained < maxUnexplained)
        {
            send(entry, character, current, desired, change, fielded);
            return;
        }
        if (target) return;
        note("{} released at {:.2f}, started at {:.2f}{}",
             character.GetName(),
             current,
             entry.original,
             settled ? "" : "; the rest could not be taken back");
        entry.finished = true;
    }

    // False while the effect of the last change may still arrive.
    bool AttributeBoost::settle(Entry& entry, double current)
    {
        Pending& pending = *entry.pending;
        if (isUnchanged(pending.before, current))
        {
            if (--pending.checksLeft > 0) return false;
            note("sending {:.2f} had no effect, value stays {:.2f}", pending.value, current);
            entry.added = pending.addedBefore;
            entry.pending.reset();
            if (++entry.misses == maxMisses && !std::exchange(m_warned, true))
                core::ui::notify::push(
                    core::ui::notify::Type::warning,
                    std::format("{}: the game ignored the change, see the log", m_label));
            return true;
        }

        const double moved = current - pending.before;
        if (!entry.viaScript && m_command == Command::unknown) learnCommand(pending, current);
        if (!entry.viaScript && m_command == Command::set)
        {
            const double assigned = pending.value * m_scale;
            entry.added =
                std::clamp(current - entry.original, 0.0, std::max(assigned - entry.original, 0.0));
        }
        else
        {
            const double gain = moved / pending.value;
            if (gain >= minGain && gain <= maxGain) entry.gain = m_gain = gain;
            entry.added = std::max(pending.addedBefore + moved, 0.0);
        }
        note("sent {:.2f}: {:.2f} -> {:.2f}, of which {:.2f} is its own",
             pending.value,
             pending.before,
             current,
             entry.added);
        entry.misses = 0;
        entry.pending.reset();
        return true;
    }

    // An assignment lands on a round multiple of the value sent; anything else that moved the
    // way the value points is an addition.
    void AttributeBoost::learnCommand(const Pending& pending, double current)
    {
        const double moved = current - pending.before;
        const std::optional<double> assigned = scaleOf(current, pending.value);
        if (assigned && !scaleOf(moved, pending.value))
        {
            m_command = Command::set;
            m_scale = *assigned;
        }
        else if (moved * pending.value > 0.0)
            m_command = Command::add;
        else
        {
            ++m_unexplained;
            LOG_WARNING("{}: debug command with {:.2f} moved the value from {:.2f} to {:.2f}, "
                        "which is neither an addition nor an assignment",
                        m_label,
                        pending.value,
                        pending.before,
                        current);
            return;
        }
        note("the debug command {} values: {:.2f} sent, {:.2f} -> {:.2f}",
             m_command == Command::add ? "adds" : "assigns",
             pending.value,
             pending.before,
             current);
    }

    void AttributeBoost::send(Entry& entry, SDK::ASPGameCharacterBase& character, double current,
                              double desired, double change, bool fielded)
    {
        Pending pending{.before = current, .addedBefore = entry.added, .checksLeft = 1};
        if (entry.viaScript)
        {
            SDK::USPBluePrintComponentBase* script = battle::scriptAttributes();
            if (!script) return;
            pending.value = change / entry.gain;
            script->AddAttributeValue(&character, battle::attributeId(m_type), pending.value);
        }
        else
        {
            // The debug command acts on the fielded character only.
            SDK::USPNPCDebugSystem* debug = fielded ? battle::debugSystem() : nullptr;
            if (!debug) return;
            if (m_command == Command::set)
                pending.value = std::round(desired / m_scale);
            else if (m_command == Command::add)
                pending.value = std::round(change / entry.gain);
            else if (change > 0.0)
                pending.value = probeValue;
            if (m_command != Command::set && pending.value == 0.0)
            {
                ++entry.misses;
                return;
            }
            pending.checksLeft = debugSettleChecks;
            debug->ExecuteChangePlayerAttribute(m_type, static_cast<float>(pending.value));
        }
        entry.pending = pending;
    }

    std::optional<double> AttributeBoost::read(SDK::ASPGameCharacterBase& character,
                                               bool viaScript) const
    {
        if (!viaScript) return battle::readAttribute(&character, m_type);
        SDK::USPBluePrintComponentBase* script = battle::scriptAttributes();
        if (!script) return std::nullopt;
        return script->GetAttributeValue(&character, battle::attributeId(m_type));
    }

} // namespace cheat::features
