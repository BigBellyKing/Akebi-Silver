#include "pch.h"

#include "core/feature/feature.h"

namespace core
{

    Feature::Feature(FeatureInfo info)
        : m_info(std::move(info))
        , m_enabled(configPath("enabled"), false)
        , m_toggleKey(configPath("hotkey"), {},
                      [this]
                      {
                          if (m_info.toggleable) setEnabled(!m_enabled.get());
                      })
    {
    }

    std::string Feature::configPath(std::string_view key) const
    {
        return std::format("/features/{}/{}/{}",
                           m_info.configSection.empty() ? m_info.section : m_info.configSection,
                           m_info.id,
                           key);
    }

} // namespace core
