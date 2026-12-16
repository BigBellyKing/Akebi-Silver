#pragma once

#include "core/config/config.h"

#include <functional>
#include <string>

namespace core
{

    struct Hotkey
    {
        int vk = 0;
        bool ctrl = false;
        bool shift = false;
        bool alt = false;

        bool empty() const
        {
            return vk == 0;
        }
        std::string toString() const;
        bool operator==(const Hotkey&) const = default;
    };

    NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Hotkey, vk, ctrl, shift, alt)

    class HotkeyField
    {
        public:
        HotkeyField(std::string path, Hotkey defaultKey, std::function<void()> onPressed);
        ~HotkeyField();
        HotkeyField(const HotkeyField&) = delete;
        HotkeyField& operator=(const HotkeyField&) = delete;

        Field<Hotkey>& key()
        {
            return m_key;
        }
        const Field<Hotkey>& key() const
        {
            return m_key;
        }

        private:
        friend bool dispatchKeyDown(int vk);

        Field<Hotkey> m_key;
        std::function<void()> m_onPressed;
    };

    // Window thread. Returns true when the key was consumed by an active capture.
    bool dispatchKeyDown(int vk);

    void beginHotkeyCapture(HotkeyField& field);
    void cancelHotkeyCapture();
    bool isCapturingHotkey(const HotkeyField& field);

} // namespace core
