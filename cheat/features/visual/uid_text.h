#pragma once

#include <cppsdk/SDK/UMG_Common_BottomPlayerInfo_classes.hpp>

namespace cheat::features
{
    class UidText final : public core::Feature
    {
        public:
        UidText();
        void drawMenu() override;
        void onTick(float) override;
        void onDisable() override;

        private:
        using Widget = SDK::UUMG_Common_BottomPlayerInfo_C;
        struct Display
        {
            sdk::WeakObject<Widget> widget;
            sdk::WeakObject<SDK::USPTextBlock> label;
            std::wstring original;
            std::wstring applied;
            std::chrono::steady_clock::time_point retryAfter{};
        };

        void restore(Display& display);
        void reset();
        core::Field<std::string> m_text{configPath("text"), {}};
        std::vector<Display> m_displays;
        std::chrono::steady_clock::time_point m_scan{};
        std::chrono::steady_clock::time_point m_next{};
        enum class Status
        {
            idle,
            waiting,
            active,
            invalid,
            failed
        };
        std::atomic<Status> m_status{Status::idle};
        std::string m_source;
        std::wstring m_wanted;
    };
} // namespace cheat::features
