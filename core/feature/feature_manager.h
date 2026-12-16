#pragma once

#include "core/feature/feature.h"

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace core::features
{

    struct Section
    {
        std::string id;
        std::string name;
        const char* icon = "";
    };

    // Registration happens once during startup, before the render and game hooks run.
    void addSection(Section section);
    Feature& add(std::unique_ptr<Feature> feature);

    template <class T, class... Args>
    T& add(Args&&... args)
    {
        return static_cast<T&>(add(std::make_unique<T>(std::forward<Args>(args)...)));
    }

    const std::vector<Section>& sections();
    const std::vector<std::unique_ptr<Feature>>& all();

    // Queue work for the game thread; it runs at the start of the next tick.
    void post(std::function<void()> task);

    // Game thread.
    void tick();

    // Disables every active feature on the game thread. Returns false when the game thread did not
    // respond in time.
    bool stop(std::chrono::milliseconds timeout);
    void clear();

} // namespace core::features
