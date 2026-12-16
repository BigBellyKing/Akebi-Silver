#pragma once

#include "core/config/config.h"
#include "core/config/hotkey.h"

#include <atomic>
#include <string>
#include <string_view>

namespace core
{

    struct FeatureInfo
    {
        std::string id;
        std::string name;
        std::string section;
        // Preserve saved settings when a feature moves between tabs.
        std::string configSection{};
        std::string description;
        bool toggleable = true;
    };

    // UI hooks run on the render thread and must only touch Fields; game state belongs to the
    // game-thread hooks (onEnable/onDisable/onTick) or to work queued with features::post().
    class Feature
    {
        public:
        explicit Feature(FeatureInfo info);
        virtual ~Feature() = default;
        Feature(const Feature&) = delete;
        Feature& operator=(const Feature&) = delete;

        const FeatureInfo& info() const
        {
            return m_info;
        }
        bool isEnabled() const
        {
            return m_info.toggleable ? m_enabled.get() : !m_faulted.load();
        }
        void setEnabled(bool enabled)
        {
            m_enabled.set(enabled);
        }
        Field<bool>& enabledField()
        {
            return m_enabled;
        }
        HotkeyField& toggleKey()
        {
            return m_toggleKey;
        }

        virtual void drawMenu() {}
        virtual void drawOverlay() {}
        virtual std::string statusText() const
        {
            return m_info.name;
        }

        virtual void onEnable() {}
        virtual void onDisable() {}
        virtual void onTick([[maybe_unused]] float deltaSeconds) {}
        // Every tick while the feature is off, for state that can only be given back later.
        virtual void onIdle() {}

        protected:
        std::string configPath(std::string_view key) const;

        private:
        friend class FeatureRunner;

        FeatureInfo m_info;
        Field<bool> m_enabled;
        HotkeyField m_toggleKey;
        bool m_active = false;
        bool m_idleFaulted = false;
        std::atomic<bool> m_faulted{false};
    };

} // namespace core
