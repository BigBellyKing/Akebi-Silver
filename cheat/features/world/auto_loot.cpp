#include "pch.h"

#include "cheat/features/world/auto_loot.h"

#include "cheat/features/register.h"
#include "cheat/features/umg.h"
#include "cheat/features/world/loot_kind.h"
#include "cheat/features/world/loot_range.h"
#include "core/ui/menu.h"
#include <limits>

namespace cheat::features
{
    namespace
    {
        using namespace std::chrono_literals;
        using loot::Kind;
        using Row = SDK::UUMG_Common_InteractingObject_C;

        struct Prompt
        {
            sdk::WeakObject<SDK::UUniFallView> list;
            int index;
            sdk::WeakObject<Row> row;
            std::string text;
        };

        // Match an entire visible action, never a substring of an NPC name or dialogue.
        std::string promptText(const SDK::USPRichTextBlock* block)
        {
            if (!block || !block->IsVisible()) return {};
            const auto value = umg::readText(block->Text);
            if (!value) return {};
            const int size = WideCharToMultiByte(CP_UTF8,
                                                 WC_ERR_INVALID_CHARS,
                                                 value->data(),
                                                 static_cast<int>(value->size()),
                                                 nullptr,
                                                 0,
                                                 nullptr,
                                                 nullptr);
            if (!size) return {};
            std::string text(size, '\0');
            WideCharToMultiByte(CP_UTF8,
                                WC_ERR_INVALID_CHARS,
                                value->data(),
                                static_cast<int>(value->size()),
                                text.data(),
                                size,
                                nullptr,
                                nullptr);
            // Rich text may wrap an item name in a styling tag.
            std::string plain;
            bool tag = false;
            for (char c : text)
            {
                if (c == '<')
                    tag = true;
                else if (c == '>')
                    tag = false;
                else if (!tag)
                    plain.push_back(c);
            }
            const auto first = plain.find_first_not_of(" \t\r\n");
            if (tag || first == std::string::npos) return {};
            return plain.substr(first, plain.find_last_not_of(" \t\r\n") - first + 1);
        }

        // Read the currently displayed index, not a pooled widget left over from
        // another prompt. The same index and widget must still agree before dispatch.
        Row* displayedRow(SDK::UUniFallView* list, int index)
        {
            if (!list || list->IsRefreshPending() || index < 0 || index >= list->GetListItems() ||
                !list->BP_IsItemVisible(index))
                return nullptr;
            auto* entry = list->GetEntryWidgetFromItem(index);
            if (!entry || !entry->Class || entry->Class->Name != Row::StaticName()) return nullptr;
            auto* row = static_cast<Row*>(entry);
            auto* button = row->Button_Item;
            if (!row->IsVisible() || !button || !button->bEnableInteraction ||
                !button->GetIsEnabled() || !umg::visibleRoot(button))
                return nullptr;
            return row;
        }

        std::string rowText(Row* row)
        {
            auto text = promptText(row->TextBlock_Action);
            // Some rows split the pickup verb and item name between two text blocks.
            // Never substitute a secondary label for a non-loot action such as Talk.
            if (!text.empty() && text != "Collect" && text != "Pick up" && text != "Pick Up" &&
                text != "Gather")
                return text;
            auto name = promptText(row->Txt_scroll);
            if (name.empty()) name = promptText(row->SPRichTextBlock_114);
            return name.empty() ? text : name;
        }

        bool matchesPrompt(std::string_view text, Kind kind, const esp::ObjectClass& object,
                           const esp::CollectionLabel* item)
        {
            if (kind == Kind::none || object.isLore || text.empty()) return false;
            if (kind == Kind::chest && text == "Open Chest") return true;
            if (text == "Rummage" || text == "Open Crate") return kind == Kind::crate;
            // A generic action by itself cannot identify which object it belongs to.
            if (text == "Talk" || text == "Read" || text == "View" || text == "Open" ||
                text == "Interact" || text == "Collect" || text == "Pick up" || text == "Pick Up" ||
                text == "Gather")
                return false;
            return text == object.name || (item && (text == item->name || text == item->label));
        }
    } // namespace

    AutoLoot::AutoLoot(LootRange& range)
        : Feature({
              .id = "auto_loot",
              .name = "Auto Loot",
              .section = sections::world,
              .description = "Collects visible loot on foot. Rummage is for crates only.",
          })
        , m_range(range)
    {
    }

    void AutoLoot::drawMenu()
    {
        core::ui::toggle("Food and drinks", m_pickups);
        core::ui::toggle("Crates", m_crates);
        core::ui::toggle("Auto Chest", m_chests);
        ImGui::SetItemTooltip("Chests only. Safes and postboxes stay manual.");
        core::ui::toggle("Materials and drops", m_resources);
        ImGui::SetItemTooltip("Known gathering items, flowers and loot drops.");
    }

    void AutoLoot::onTick(float)
    {
        // A crate prompt may only last a few frames. Sample it on every game tick.
        m_names->update();
        if (core::ui::menu::isOpen() || (GetAsyncKeyState('F') & 0x8000)) return;
        auto* roles = sdk::getSystem<SDK::USPRoleManagerSystem>();
        auto* player = roles ? roles->Ca_GetCurrentCharacter() : nullptr;
        auto* objects = sdk::getSystem<SDK::UInteractingObjectManager>();
        if (!player || !objects || roles->IsInFight() || roles->Vr_IsRidingState()) return;
        auto* filter = sdk::getSystem<SDK::UInputHubMessageFilterSystem>();
        if (!filter || filter->IsAbsorbingState) return;
        const auto mode = filter->GetSPInputStateForPlayControl();
        if (mode != SDK::ESPInputStateForPlayControl::Normal &&
            mode != SDK::ESPInputStateForPlayControl::Normal_Alt)
        {
            if (m_gateLogs++ < 3)
                LOG_INFO("Auto Loot: waiting for exploration, input state {}",
                         static_cast<unsigned>(mode));
            return;
        }
        const auto origin = player->K2_GetActorLocation();
        const auto names = m_names->names();
        const bool pickups = m_pickups.get();
        const bool chests = m_chests.get();
        const bool crates = m_crates.get();
        const bool resources = m_resources.get();
        if (!pickups && !chests && !crates && !resources) return;

        // Only discovery walks all engine objects. Cached lists are read every tick.
        const auto now = Clock::now();
        if (now >= m_widgetScan ||
            (!m_lists.empty() &&
             std::ranges::none_of(m_lists, [](const auto& panel) { return panel.get(); })))
        {
            m_lists = umg::findWidgets<List>();
            m_widgetScan = now + 1500ms;
        }
        std::vector<Prompt> prompts;
        for (const auto& weak : m_lists)
        {
            auto* panel = weak.get();
            auto* list = panel ? panel->UniFallView_Interacting : nullptr;
            if (!list || !panel->IsVisible() || !umg::visibleRoot(list) || list->IsRefreshPending())
                continue;
            const int count = list->GetListItems();
            if (count <= 0 || count > 128)
            {
                if (m_scanLogs < 6 && list->EntryWidgetPool.ActiveWidgets.Num() > 0)
                {
                    ++m_scanLogs;
                    LOG_INFO("Auto Loot: skipped list with {} indexed entries, {} pooled",
                             count,
                             list->EntryWidgetPool.ActiveWidgets.Num());
                }
                continue;
            }
            const auto before = prompts.size();
            int visible = 0;
            for (int i = 0; i < count; ++i)
            {
                auto* row = displayedRow(list, i);
                if (!row) continue;
                ++visible;
                auto text = rowText(row);
                const int clicks = row->Button_Item->OnClicked.InvocationList.Num();
                if (m_promptLogs < 12)
                {
                    ++m_promptLogs;
                    LOG_INFO(
                        "Auto Loot: row {} of {}, action '{}', clicks {}", i, count, text, clicks);
                }
                if (!text.empty() && clicks > 0) prompts.push_back({list, i, row, std::move(text)});
            }
            if (prompts.size() == before && m_scanLogs < 6)
            {
                ++m_scanLogs;
                LOG_INFO("Auto Loot: {} indexed entries, {} pooled, {} visible enabled rows, no "
                         "named click target",
                         count,
                         list->EntryWidgetPool.ActiveWidgets.Num(),
                         visible);
            }
        }
        // Click a given button once per appearance. A new or returning prompt is
        // eligible immediately, even on the frame following a different pickup.
        std::erase_if(
            m_clicked,
            [&](const Click& click)
            {
                auto* actor = click.actor.get();
                if (!actor || actor->bHidden || actor->bInDestroyState) return true;
                if (actor->InteractingObjectCurrentStateIndex != 0)
                {
                    LOG_INFO("Auto Loot: instance {} changed from ready to state {}",
                             actor->InteractingObjectInstanceID,
                             actor->InteractingObjectCurrentStateIndex);
                    return true;
                }
                return std::ranges::none_of(
                    prompts,
                    [&](const Prompt& prompt)
                    { return click.row.get() == prompt.row.get() && click.text == prompt.text; });
            });
        std::erase_if(prompts,
                      [&](const Prompt& prompt)
                      {
                          return std::ranges::any_of(
                              m_clicked,
                              [&](const Click& click)
                              { return click.row.get() == prompt.row.get(); });
                      });
        if (prompts.empty()) return;

        double best = std::numeric_limits<double>::infinity();
        SDK::AInteractingActor* target = nullptr;
        const Prompt* selected = nullptr;
        for (const auto& entry : objects->InteractingObjectInfoMap)
        {
            const auto& info = entry.Value();
            auto* actor = info.InteractingObjectActor;
            if (!LootRange::isCollectable(actor) || actor->bHidden || actor->bInDestroyState ||
                info.InteractingObjectState == SDK::EInteractingObjectState::Closed ||
                actor->InteractingObjectCurrentStateIndex != 0)
                continue;
            const auto location = actor->K2_GetActorLocation();
            const double distance = (location - origin).Magnitude();
            if (!(distance <= m_range.interactionDistance(actor)) || distance >= best) continue;

            const auto className = actor->Class->GetName();
            const auto kind = loot::classify(className);
            const bool enabled =
                (kind == Kind::chest && chests) || (kind == Kind::crate && crates) ||
                (kind == Kind::food && pickups) || (kind == Kind::resource && resources);
            if (!enabled) continue;
            if (std::ranges::any_of(
                    m_clicked, [actor](const Click& click) { return click.actor.get() == actor; }))
                continue;

            const auto object = esp::classifyObject(className);
            const auto bound =
                names ? names->bind(className, actor->InteractingObjectTypeID, location)
                      : esp::Names::Bound{};
            const auto* item =
                bound.exact && bound.collection && bound.collection->actorClass == className
                    ? bound.collection
                    : nullptr;
            for (const auto& prompt : prompts)
            {
                if (!matchesPrompt(prompt.text, kind, object, item)) continue;
                selected = &prompt;
                best = distance;
                target = actor;
                break;
            }
        }
        if (!selected || !target) return;
        auto* list = selected->list.get();
        if (!list || !umg::visibleRoot(list)) return;
        auto* row = displayedRow(list, selected->index);
        if (!row || selected->row.get() != row || rowText(row) != selected->text ||
            row->Button_Item->OnClicked.InvocationList.Num() == 0)
            return;

        const int id = target->InteractingObjectInstanceID;
        m_clicked.push_back({target, row, selected->text});
        const int handlers = umg::fire(row->Button_Item->OnClicked);
        if (m_logs++ < 24)
            LOG_INFO("Auto Loot: '{}' matched instance {} at {:.1f} m, {} click handlers",
                     selected->text,
                     id,
                     best / 100.0,
                     handlers);
    }

    void AutoLoot::onDisable()
    {
        m_lists.clear();
        m_scanLogs = 0;
        m_widgetScan = {};
        m_promptLogs = 0;
        m_clicked.clear();
        m_logs = 0;
        m_gateLogs = 0;
    }
} // namespace cheat::features
