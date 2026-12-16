#pragma once

#include <string>

namespace core::ui::notify
{

    enum class Type
    {
        info,
        success,
        warning,
        error
    };

    // Thread-safe.
    void push(Type type, std::string text);

    void draw();

} // namespace core::ui::notify
