#include "pch.h"

#include "core/ui/notify.h"

#include "core/ui/theme.h"

#include <fonts/IconsFontAwesome6.h>

namespace core::ui::notify
{
    namespace
    {

        using Clock = std::chrono::steady_clock;
        constexpr float lifetime = 4.0f;
        constexpr float fadeTime = 0.25f;
        constexpr std::size_t maxVisible = 6;

        struct Toast
        {
            Type type;
            std::string text;
            Clock::time_point created;
        };

        std::mutex g_mutex;
        std::vector<Toast> g_toasts;

        const char* iconFor(Type type)
        {
            switch (type)
            {
            case Type::success:
                return ICON_FA_CIRCLE_CHECK;
            case Type::warning:
                return ICON_FA_TRIANGLE_EXCLAMATION;
            case Type::error:
                return ICON_FA_CIRCLE_XMARK;
            default:
                return ICON_FA_CIRCLE_INFO;
            }
        }

        ImU32 colorFor(Type type)
        {
            switch (type)
            {
            case Type::success:
                return theme::success;
            case Type::warning:
                return theme::warning;
            case Type::error:
                return theme::accent;
            default:
                return theme::textMuted;
            }
        }

    } // namespace

    void push(Type type, std::string text)
    {
        std::scoped_lock lock(g_mutex);
        g_toasts.push_back({type, std::move(text), Clock::now()});
        if (g_toasts.size() > maxVisible) g_toasts.erase(g_toasts.begin());
    }

    void draw()
    {
        std::vector<Toast> toasts;
        {
            std::scoped_lock lock(g_mutex);
            std::erase_if(
                g_toasts,
                [](const Toast& toast)
                { return Clock::now() - toast.created > std::chrono::duration<float>(lifetime); });
            toasts = g_toasts;
        }
        if (toasts.empty()) return;

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        constexpr float width = 320.0f;
        constexpr float margin = 16.0f;
        float y = viewport->WorkPos.y + viewport->WorkSize.y - margin;

        for (std::size_t i = toasts.size(); i-- > 0;)
        {
            const Toast& toast = toasts[i];
            const float age = std::chrono::duration<float>(Clock::now() - toast.created).count();
            const float alpha =
                ImMin(ImSaturate(age / fadeTime), ImSaturate((lifetime - age) / fadeTime));

            ImGui::SetNextWindowBgAlpha(0.95f * alpha);
            ImGui::SetNextWindowPos({viewport->WorkPos.x + viewport->WorkSize.x - margin, y},
                                    ImGuiCond_Always,
                                    {1.0f, 1.0f});
            ImGui::SetNextWindowSize({width, 0.0f});
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14.0f, 10.0f});

            const std::string id = std::format("##toast{}", i);
            constexpr ImGuiWindowFlags flags =
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                ImGuiWindowFlags_AlwaysAutoResize;
            if (ImGui::Begin(id.c_str(), nullptr, flags))
            {
                ImDrawList* drawList = ImGui::GetWindowDrawList();
                const ImVec2 pos = ImGui::GetWindowPos();
                const ImVec2 size = ImGui::GetWindowSize();
                drawList->AddRectFilled(pos,
                                        {pos.x + 3.0f, pos.y + size.y},
                                        theme::withAlpha(colorFor(toast.type), alpha),
                                        ImGui::GetStyle().WindowRounding,
                                        ImDrawFlags_RoundCornersLeft);

                ImGui::PushStyleColor(ImGuiCol_Text, colorFor(toast.type));
                ImGui::TextUnformatted(iconFor(toast.type));
                ImGui::PopStyleColor();
                ImGui::SameLine();
                ImGui::PushTextWrapPos(width - 14.0f);
                ImGui::TextUnformatted(toast.text.c_str());
                ImGui::PopTextWrapPos();

                const float remaining = ImSaturate(1.0f - age / lifetime);
                drawList->AddRectFilled(
                    {pos.x + 3.0f, pos.y + size.y - 2.0f},
                    {pos.x + 3.0f + (size.x - 3.0f) * remaining, pos.y + size.y},
                    theme::withAlpha(colorFor(toast.type), 0.6f * alpha));
                y -= size.y + 8.0f;
            }
            ImGui::End();
            ImGui::PopStyleVar(2);
        }
    }

} // namespace core::ui::notify
