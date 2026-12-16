#pragma once

#include <unordered_map>

namespace cheat::features
{
    class LootRange final : public core::Feature
    {
        public:
        LootRange();
        void drawMenu() override;
        void onTick(float) override;
        void onDisable() override;
        float interactionDistance(SDK::AInteractingActor* actor) const;
        static bool isCollectable(SDK::AInteractingActor* actor);

        private:
        struct Distance
        {
            float original{}, written{};
            bool changed{};
            void update(float& value, float requested);
            void restore(float& value) const;
        };
        struct Pickup
        {
            sdk::WeakObject<SDK::AInteractingActor> actor;
            int key{};
            bool cacheEnabled{};
            bool resumeDistanceTick{};
            bool seen{}, checked{};
            Distance radial, horizontal, managerRadial, managerHorizontal;
            sdk::WeakObject<SDK::UInteractingCondition_UIAction_Angle> prompt;
            Distance showDistance;
            void updatePrompt(SDK::UInteractingObjectStateFlowLoader* loader, float reach);
            void restorePrompt();
            void restore(SDK::FInterActingObjectInfo* info);
        };

        core::Field<float> m_meters{configPath("prompt_meters"), 5.0f};
        sdk::WeakObject<SDK::UInteractingObjectManager> m_manager;
        std::unordered_map<SDK::AInteractingActor*, Pickup> m_pickups;
        std::atomic<int> m_count{0};
        float m_reach{};
        int m_logged{}, m_checked{};
    };
} // namespace cheat::features
