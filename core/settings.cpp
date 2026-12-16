#include "pch.h"

#include "core/settings.h"

#include "core/core.h"
#include "core/feature/feature_manager.h"
#include "core/log.h"
#include "core/ui/menu.h"
#include "core/ui/notify.h"
#include "core/ui/widgets.h"

#include <fonts/IconsFontAwesome6.h>
#include <misc/cpp/imgui_stdlib.h>

namespace core::settings
{
    namespace
    {

        class General final : public Feature
        {
            public:
            General()
                : Feature({.id = "general",
                           .name = "General",
                           .section = sectionId,
                           .toggleable = false})
            {
                log::setConsoleVisible(m_console);
            }

            void drawMenu() override
            {
                ui::hotkey("Menu key", m_menuKey);
                // ui::hotkey("Unload key", m_unloadKey);
                ui::toggle("Block game input", m_blockInput);
                ui::toggle("Notifications", m_notifications);
                if (ui::toggle("Show console", m_console)) log::setConsoleVisible(m_console);
            }

            HotkeyField m_menuKey{
                configPath("menu_key"), {.vk = VK_INSERT}, [] { ui::menu::toggle(); }};
            // No unload shortcut for the manually mapped build.
            // HotkeyField m_unloadKey{configPath("unload_key"), {}, [] { requestUnload(); }};
            Field<bool> m_blockInput{configPath("block_input"), true};
            Field<bool> m_notifications{configPath("notifications"), true};
            Field<bool> m_console{configPath("console"), true};
        };

        class Overlay final : public Feature
        {
            public:
            Overlay()
                : Feature({.id = "overlay",
                           .name = "Overlay",
                           .section = sectionId,
                           .toggleable = false})
            {
            }

            void drawMenu() override
            {
                ui::toggle("Active feature list", m_status);
                ui::toggle("FPS counter", m_fps);
            }

            Field<bool> m_status{configPath("status"), true};
            Field<bool> m_fps{configPath("fps"), false};
        };

        class Profiles final : public Feature
        {
            public:
            Profiles()
                : Feature({.id = "profiles",
                           .name = "Profiles",
                           .section = sectionId,
                           .toggleable = false})
            {
            }

            void drawMenu() override
            {
                const std::string active = config::activeProfile();
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::BeginCombo("##profiles", active.c_str()))
                {
                    for (const std::string& name : config::profiles())
                    {
                        if (ImGui::Selectable(name.c_str(), name == active) && name != active)
                        {
                            if (config::loadProfile(name))
                                ui::notify::push(ui::notify::Type::success,
                                                 std::format("Profile '{}' loaded", name));
                            else
                                ui::notify::push(
                                    ui::notify::Type::error,
                                    "Check the profile file and resolve any unsaved changes.");
                        }
                    }
                    ImGui::EndCombo();
                }

                if (config::changedOnDisk())
                {
                    ImGui::TextWrapped("Autosave paused. Reload the file to discard local changes, "
                                       "or save under a new name.");
                    if (ImGui::Button("Reload profile from disk"))
                    {
                        if (config::reloadProfile())
                            ui::notify::push(ui::notify::Type::success, "Profile reloaded");
                        else
                            ui::notify::push(ui::notify::Type::error,
                                             "Missing or invalid profile. Local settings kept.");
                    }
                }
                const float buttonWidth = ImGui::CalcTextSize(ICON_FA_FLOPPY_DISK "  Save as").x +
                                          ImGui::GetStyle().FramePadding.x * 2.0f;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - buttonWidth -
                                        ImGui::GetStyle().ItemSpacing.x);
                ImGui::InputTextWithHint("##name", "New profile name", &m_newName);
                ImGui::SameLine();
                if (ImGui::Button(ICON_FA_FLOPPY_DISK "  Save as"))
                {
                    if (config::saveProfileAs(m_newName))
                    {
                        ui::notify::push(ui::notify::Type::success,
                                         std::format("Profile '{}' saved", m_newName));
                        m_newName.clear();
                    }
                    else
                    {
                        ui::notify::push(ui::notify::Type::error,
                                         "Could not save. Choose a new name with letters, digits, "
                                         "spaces, - or _");
                    }
                }
            }

            private:
            std::string m_newName;
        };

        General* g_general = nullptr;
        Overlay* g_overlay = nullptr;

    } // namespace

    void registerFeatures()
    {
        features::addSection({.id = sectionId, .name = "Settings", .icon = ICON_FA_GEAR});
        g_general = &features::add<General>();
        g_overlay = &features::add<Overlay>();
        features::add<Profiles>();
    }

    Hotkey menuKey()
    {
        return g_general ? g_general->m_menuKey.key().get() : Hotkey{};
    }

    bool blockInput()
    {
        return !g_general || g_general->m_blockInput;
    }

    bool showStatusOverlay()
    {
        return g_overlay && g_overlay->m_status;
    }

    bool showFpsOverlay()
    {
        return g_overlay && g_overlay->m_fps;
    }

    bool showNotifications()
    {
        return !g_general || g_general->m_notifications;
    }

} // namespace core::settings
