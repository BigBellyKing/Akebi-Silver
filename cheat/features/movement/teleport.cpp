#include "pch.h"

#include "cheat/features/movement/teleport.h"

#include "cheat/features/register.h"
#include "cheat/features/visual/esp_names.h"
#include "core/ui/notify.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fonts/IconsFontAwesome6.h>
#include <misc/cpp/imgui_stdlib.h>

namespace cheat::features
{
    namespace
    {

        constexpr float dismountTimeout = 5.0f;
        // Keeps the character in place while the target area streams in, so it does not fall
        // through terrain that is not loaded yet.
        constexpr float minHoldSeconds = 0.5f;
        constexpr float maxHoldSeconds = 8.0f;
        constexpr const wchar_t* debugCaller = L"AkebiSilverTeleport";

        std::int64_t currentMapId()
        {
            auto* resetPoints = sdk::getSystem<SDK::USPResetPointSystem>();
            return resetPoints ? resetPoints->MapID : 0;
        }

        SDK::USPRoleManagerSystem& roleManager()
        {
            auto* roleManager = sdk::getSystem<SDK::USPRoleManagerSystem>();
            if (!roleManager) throw std::runtime_error("No player character");
            return *roleManager;
        }

        SDK::USPCommonMoveComponent* movement(const SDK::USPRoleManagerSystem& roleManager)
        {
            return sdk::findComponent<SDK::USPCommonMoveComponent>(
                roleManager.Ca_GetCurrentCharacter());
        }

        // Positions are feet locations, the form CorrectionLocation takes.
        SavedPosition toSaved(std::string name, const SDK::USPRoleManagerSystem& roleManager)
        {
            const SDK::FTransform transform = roleManager.Qm_GetPlayerCharacterTransform();
            const SDK::USPCommonMoveComponent* move = movement(roleManager);
            const SDK::FVector location =
                move ? move->GetCharacterFeetLocation() : transform.Translation;
            const SDK::FQuat& rotation = transform.Rotation;
            return {
                .name = std::move(name),
                .mapId = currentMapId(),
                .location = {location.X, location.Y, location.Z},
                .rotation = {rotation.X, rotation.Y, rotation.Z, rotation.W},
            };
        }

        SDK::FTransform toTransform(const SavedPosition& position)
        {
            SDK::FTransform transform{};
            transform.Rotation.X = position.rotation[0];
            transform.Rotation.Y = position.rotation[1];
            transform.Rotation.Z = position.rotation[2];
            transform.Rotation.W = position.rotation[3];
            transform.Translation = {
                position.location[0], position.location[1], position.location[2]};
            transform.Scale3D = {1.0, 1.0, 1.0};
            return transform;
        }

        float iconButtonWidth(const char* icon)
        {
            return ImGui::CalcTextSize(icon).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        }

    } // namespace

    void to_json(nlohmann::json& json, const SavedPosition& p)
    {
        json = {{"name", p.name},
                {"mapId", p.mapId},
                {"location", p.location},
                {"rotation", p.rotation}};
    }

    void from_json(const nlohmann::json& json, SavedPosition& p)
    {
        if (!json.at("mapId").is_number_integer() || !json.at("location").is_array() ||
            json.at("location").size() != 3 ||
            (json.contains("rotation") &&
             (!json.at("rotation").is_array() || json.at("rotation").size() != 4)))
            throw std::invalid_argument("Invalid position format");
        p.name = json.value("name", std::string("Position"));
        p.mapId = json.at("mapId").get<std::int64_t>();
        p.location = json.at("location").get<std::array<double, 3>>();
        p.rotation = json.value("rotation", std::array<double, 4>{0, 0, 0, 1});
        if (p.mapId <= 0 || p.name.find('\0') != std::string::npos ||
            !std::ranges::all_of(p.location, [](double v) { return std::isfinite(v); }) ||
            !std::ranges::all_of(p.rotation,
                                 [](double v) { return std::isfinite(v) && std::abs(v) <= 1.001; }))
            throw std::invalid_argument("Invalid position data");
    }

    Teleport::Teleport()
        : Feature({
              .id = "teleport",
              .name = "Teleport",
              .section = sections::teleport,
              .configSection = sections::movement,
              .description = "Save and revisit locations on this map. Dismounts first.",
              .toggleable = false,
          })
    {
    }

    void Teleport::drawMenu()
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        const std::vector<SavedPosition> positions = m_positions.get();

        const auto map = m_map.load();
        if (core::config::changedOnDisk())
        {
            ImGui::TextWrapped("Profile file changed. Autosave and routes are paused. Reload "
                               "discards unsaved changes to the entire profile.");
            if (ImGui::Button("Reload profile"))
            {
                if (!core::config::reloadProfile())
                    core::ui::notify::push(core::ui::notify::Type::error,
                                           "Invalid or missing profile. Current positions kept.");
                return;
            }
        }
        if (map > 0)
            ImGui::TextDisabled("Map %lld", static_cast<long long>(map));
        else
            ImGui::TextDisabled("Waiting for map");
        ImGui::SameLine();
        ImGui::Checkbox("Show other maps", &m_allMaps);

        constexpr const char* saveLabel = ICON_FA_LOCATION_DOT "  Save";
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - iconButtonWidth(saveLabel) -
                                style.ItemSpacing.x);
        ImGui::InputTextWithHint("##name", "Position name", &m_nameInput);
        ImGui::SameLine();
        ImGui::BeginDisabled(!map);
        if (core::ui::accentButton(saveLabel))
        {
            std::string name = m_nameInput.empty()
                                   ? std::format("Position {}", positions.size() + 1)
                                   : std::exchange(m_nameInput, {});
            core::features::post([this, name = std::move(name)] { saveCurrent(name); });
            m_filter.clear();
        }
        ImGui::EndDisabled();

        if (positions.empty()) ImGui::TextDisabled("No saved positions");

        if (!positions.empty())
        {
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##filter", "Search saved positions", &m_filter);
        }
        const float buttonsWidth = iconButtonWidth(ICON_FA_COPY) + style.ItemSpacing.x +
                                   iconButtonWidth(ICON_FA_LOCATION_ARROW) +
                                   iconButtonWidth(ICON_FA_ELLIPSIS) + style.ItemSpacing.x;
        const float buttonsX =
            ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - buttonsWidth;
        bool matched = false;
        for (std::size_t i = 0; i < positions.size(); ++i)
        {
            const SavedPosition& position = positions[i];
            const bool local = map && esp::mapOf(position.mapId) == esp::mapOf(map);
            if (!local && !m_allMaps) continue;
            if (!m_filter.empty() &&
                std::ranges::search(position.name,
                                    m_filter,
                                    [](unsigned char a, unsigned char b)
                                    { return std::tolower(a) == std::tolower(b); })
                    .empty())
                continue;
            matched = true;
            ImGui::PushID(static_cast<int>(i));
            ImGui::AlignTextToFramePadding();
            const auto start = ImGui::GetCursorScreenPos();
            ImGui::PushClipRect(
                start,
                {start.x + ImGui::GetContentRegionAvail().x - buttonsWidth - style.ItemSpacing.x,
                 start.y + ImGui::GetFrameHeight()},
                true);
            if (local)
                ImGui::TextUnformatted(position.name.c_str());
            else
                ImGui::TextDisabled("%s", position.name.c_str());
            ImGui::PopClipRect();
            ImGui::SetItemTooltip("%s\nMap %lld   %.0f, %.0f, %.0f",
                                  position.name.c_str(),
                                  static_cast<long long>(position.mapId),
                                  position.location[0],
                                  position.location[1],
                                  position.location[2]);
            ImGui::SameLine(buttonsX);
            if (ImGui::Button(ICON_FA_COPY))
                ImGui::SetClipboardText(std::format("{}, {}, {}",
                                                    position.location[0],
                                                    position.location[1],
                                                    position.location[2])
                                            .c_str());
            ImGui::SetItemTooltip("Copy coordinates");
            ImGui::SameLine();
            ImGui::BeginDisabled(!local);
            if (ImGui::Button(ICON_FA_LOCATION_ARROW))
                core::features::post(
                    [this, position]
                    {
                        if (std::ranges::count(m_positions.get(), position)) request(position);
                    });
            ImGui::EndDisabled();
            ImGui::SetItemTooltip("%s", local ? "Teleport" : "Saved on another map");
            ImGui::SameLine();
            if (ImGui::Button(ICON_FA_ELLIPSIS))
            {
                m_selected = position;
                m_rename = position.name;
                ImGui::OpenPopup("position");
            }
            ImGui::SetItemTooltip("Edit route or delete");
            if (ImGui::BeginPopup("position"))
            {
                if (!m_selected || *m_selected != position)
                    ImGui::CloseCurrentPopup();
                else
                {
                    ImGui::SetNextItemWidth(170.0f);
                    ImGui::InputText("##rename", &m_rename);
                    if (ImGui::MenuItem("Rename",
                                        nullptr,
                                        false,
                                        !m_rename.empty() && m_rename != position.name))
                    {
                        core::features::post(
                            [this, i, position, name = m_rename]
                            {
                                auto saved = m_positions.get();
                                if (i >= saved.size() || saved[i] != position)
                                    throw std::runtime_error("Position changed");
                                saved[i].name = name;
                                m_positions.set(std::move(saved));
                            });
                    }
                    if (ImGui::MenuItem("Load coordinates", nullptr, false, local))
                        m_coordinates = position.location;
                    if (ImGui::MenuItem("Move earlier", nullptr, false, local))
                        core::features::post([this, i, position] { edit(i, position, -1); });
                    if (ImGui::MenuItem("Move later", nullptr, false, local))
                        core::features::post([this, i, position] { edit(i, position, 1); });
                    if (ImGui::BeginMenu("Delete"))
                    {
                        if (ImGui::MenuItem("Confirm delete"))
                            core::features::post([this, i, position] { edit(i, position, 0); });
                        ImGui::EndMenu();
                    }
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }

        if (!matched && !positions.empty()) ImGui::TextDisabled("No matching positions");

        constexpr const char* goLabel = ICON_FA_LOCATION_ARROW "  Go";
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - iconButtonWidth(goLabel) -
                                style.ItemSpacing.x);
        ImGui::InputScalarN("##coordinates",
                            ImGuiDataType_Double,
                            m_coordinates.data(),
                            3,
                            nullptr,
                            nullptr,
                            "%.0f");
        ImGui::SetItemTooltip("X, Y, Z on the current map");
        ImGui::SameLine();
        if (ImGui::Button(goLabel))
            core::features::post([this, at = m_coordinates]
                                 { teleportTo({at[0], at[1], at[2]}, "Coordinates"); });

        ImGui::BeginDisabled(!m_hasUndo);
        if (ImGui::Button(ICON_FA_ROTATE_LEFT "  Undo last teleport", {-FLT_MIN, 0.0f}))
        {
            core::features::post(
                [this]
                {
                    if (m_undo) request(*m_undo);
                });
        }
        ImGui::EndDisabled();
    }

    void Teleport::saveCurrent(std::string name)
    {
        std::vector<SavedPosition> positions = m_positions.get();
        auto& roles = roleManager();
        if (!currentMapId() || !roles.Ca_GetCurrentCharacter())
            throw std::runtime_error("Waiting for the player and map");
        auto saved = toSaved(std::move(name), roles);
        if (std::ranges::find(positions, saved) != positions.end())
            throw std::runtime_error("Position already saved");
        positions.push_back(std::move(saved));
        m_positions.set(std::move(positions));
    }

    void Teleport::edit(std::size_t index, const SavedPosition& expected, int direction)
    {
        auto positions = m_positions.get();
        if (index >= positions.size() || positions[index] != expected)
            throw std::runtime_error("List changed. Select the position again.");
        if (!direction)
            positions.erase(positions.begin() + index);
        else
        {
            auto next = static_cast<std::ptrdiff_t>(index) + direction;
            while (next >= 0 && next < std::ssize(positions) &&
                   esp::mapOf(positions[next].mapId) != esp::mapOf(expected.mapId))
                next += direction;
            if (next < 0 || next >= std::ssize(positions)) return;
            std::swap(positions[index], positions[next]);
        }
        m_positions.set(std::move(positions));
    }

    void Teleport::teleportTo(const SDK::FVector& location, std::string name)
    {
        request({.name = std::move(name),
                 .mapId = currentMapId(),
                 .location = {location.X, location.Y, location.Z}});
    }

    std::vector<SavedPosition> Teleport::stopsOnCurrentMap() const
    {
        std::vector<SavedPosition> stops = m_positions.get();
        std::erase_if(stops,
                      [map = currentMapId()](const SavedPosition& stop)
                      { return !map || esp::mapOf(stop.mapId) != esp::mapOf(map); });
        return stops;
    }

    void Teleport::request(SavedPosition target)
    {
        if (!std::ranges::all_of(target.location,
                                 [](double value) { return std::isfinite(value); }))
            throw std::runtime_error("Invalid teleport coordinates");
        if (m_pending) throw std::runtime_error("Teleport already in progress");
        if (target.mapId <= 0 || esp::mapOf(target.mapId) != esp::mapOf(currentMapId()))
            throw std::runtime_error(std::format("'{}' was saved on another map", target.name));
        m_pending = std::move(target);
        m_pendingSeconds = 0.0f;
        m_heldSeconds = 0.0f;
        m_dismountRequested = false;
        m_moved = false;
    }

    void Teleport::onTick(float deltaSeconds)
    {
        const auto map = currentMapId();
        const auto profile = core::config::activeProfile();
        if (esp::mapOf(m_map.exchange(map)) != esp::mapOf(map) || profile != m_profile)
        {
            if (!m_profile.empty()) m_pending.reset();
            m_profile = profile;
            m_undo.reset();
            m_hasUndo = false;
        }
        if (!m_pending) return;

        auto* roleManager = sdk::getSystem<SDK::USPRoleManagerSystem>();
        m_pendingSeconds += deltaSeconds;
        if (!roleManager || esp::mapOf(m_pending->mapId) != esp::mapOf(map) ||
            m_pendingSeconds > (m_moved ? dismountTimeout + maxHoldSeconds : dismountTimeout))
        {
            m_pending.reset();
            core::ui::notify::push(core::ui::notify::Type::error, "Teleport interrupted");
            return;
        }

        if (roleManager->Vr_IsRidingState())
        {
            if (!std::exchange(m_dismountRequested, true)) roleManager->QuickGetOffVehicle();
            return;
        }
        SDK::USPCommonMoveComponent* move = movement(*roleManager);
        if (!move) return;

        if (!m_moved)
        {
            m_undo = toSaved("Undo", *roleManager);
            m_hasUndo = true;
            m_moved = true;
        }
        const SDK::FTransform target = toTransform(*m_pending);
        move->CorrectionLocation(debugCaller, target.Translation, true, false, true);

        m_heldSeconds += deltaSeconds;
        auto* transmit = sdk::getSystem<SDK::USPTransmitSystem>();
        const bool streamed = !transmit || transmit->IsLocationStreamingCompletedInWP(target);
        if ((streamed && m_heldSeconds >= minHoldSeconds) || m_heldSeconds >= maxHoldSeconds)
            m_pending.reset();
    }

} // namespace cheat::features
