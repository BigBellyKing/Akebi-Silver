#pragma once

#include <Windows.h>

#include <optional>

namespace core::input
{
    // Preserve a game-supplied constraint relative to its client area. A game
    // requesting the entire client should still get the entire client after resize.
    struct CursorRestore
    {
        RECT client{};
        std::optional<RECT> clip;
        std::optional<POINT> position;
        bool released = false;

        void remember(const RECT* requested, RECT bounds)
        {
            client = bounds;
            released = !requested;
            clip.reset();
            if (!requested)
            {
                position.reset();
                return;
            }
            if (requested->left >= bounds.left && requested->top >= bounds.top &&
                requested->right <= bounds.right && requested->bottom <= bounds.bottom &&
                requested->right > requested->left && requested->bottom > requested->top)
                clip = *requested;
        }

        std::optional<RECT> restore(RECT bounds) const
        {
            if ((released && !position) || bounds.right <= bounds.left ||
                bounds.bottom <= bounds.top)
                return {};
            if (!clip || client.right - client.left != bounds.right - bounds.left ||
                client.bottom - client.top != bounds.bottom - bounds.top)
                return bounds;
            const LONG dx = bounds.left - client.left;
            const LONG dy = bounds.top - client.top;
            return RECT{clip->left + dx, clip->top + dy, clip->right + dx, clip->bottom + dy};
        }
    };
} // namespace core::input
