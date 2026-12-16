#include "pch.h"

#include "core/input.h"

#include "core/config/hotkey.h"
#include "core/log.h"
#include "core/memory/hook.h"
#include "core/ui/menu.h"

#include <backends/imgui_impl_win32.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam,
                                                             LPARAM lParam);

namespace core::input
{
    namespace
    {

        HWND g_window = nullptr;
        WNDPROC g_originalWndProc = nullptr;
        std::function<bool()> g_shouldBlock;
        std::mutex g_imguiMutex;
        std::atomic<bool> g_passthrough{false};
        UINT g_taskMessage = 0;
        std::array<std::atomic<bool>, 256> g_keysDown{};
        std::atomic<void (*)()> g_windowTask{nullptr};

        decltype(&ClipCursor) g_clipCursor = nullptr;
        decltype(&SetCursorPos) g_setCursorPos = nullptr;

        struct QueuedMessage
        {
            HWND hwnd;
            UINT msg;
            WPARAM wParam;
            LPARAM lParam;
        };
        std::mutex g_queueMutex;
        std::vector<QueuedMessage> g_messageQueue;

        bool blocking()
        {
            return ui::menu::isOpen() && g_shouldBlock && g_shouldBlock();
        }

        int keyFromMessage(UINT msg, WPARAM wParam, LPARAM lParam)
        {
            switch (msg)
            {
            case WM_KEYDOWN:
            case WM_SYSKEYDOWN:
                return (lParam & (1 << 30)) ? 0 : static_cast<int>(wParam);
            case WM_MBUTTONDOWN:
                return VK_MBUTTON;
            case WM_XBUTTONDOWN:
                return GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;
            default:
                return 0;
            }
        }

        void trackKeyboard(UINT msg, WPARAM wParam)
        {
            switch (msg)
            {
            case WM_KEYDOWN:
            case WM_SYSKEYDOWN:
            case WM_KEYUP:
            case WM_SYSKEYUP:
                if (wParam < g_keysDown.size())
                    g_keysDown[wParam] = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
                break;
            case WM_KILLFOCUS:
                for (auto& key : g_keysDown)
                    key = false;
                break;
            default:
                break;
            }
        }

        bool isReleaseMessage(UINT msg)
        {
            switch (msg)
            {
            case WM_KEYUP:
            case WM_SYSKEYUP:
            case WM_LBUTTONUP:
            case WM_RBUTTONUP:
            case WM_MBUTTONUP:
            case WM_XBUTTONUP:
                return true;
            default:
                return false;
            }
        }

        bool isInputMessage(UINT msg)
        {
            return (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) ||
                   (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || msg == WM_INPUT;
        }

        // ImGui's Win32 handler calls SetCapture/ReleaseCapture; running it inside the game's own
        // WndProc dispatch corrupts the game's mouse-capture state. Queue the messages and replay
        // them on the render thread, where the capture calls are inert.
        bool forwardToImGui(UINT msg)
        {
            return (isInputMessage(msg) && msg != WM_INPUT) || msg == WM_SETFOCUS ||
                   msg == WM_KILLFOCUS;
        }

        LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
        {
            if (msg == g_taskMessage && g_taskMessage != 0)
            {
                if (void (*task)() = g_windowTask.exchange(nullptr)) task();
                return 0;
            }

            trackKeyboard(msg, wParam);
            if (const int vk = keyFromMessage(msg, wParam, lParam); vk != 0 && dispatchKeyDown(vk))
                return 0;

            if (forwardToImGui(msg))
            {
                std::scoped_lock lock(g_queueMutex);
                g_messageQueue.push_back({hwnd, msg, wParam, lParam});
            }

            // Releases always reach the game so keys held when the menu opened do not stick.
            if (blocking() && isInputMessage(msg) && !isReleaseMessage(msg))
            {
                if (msg == WM_INPUT) return DefWindowProcW(hwnd, msg, wParam, lParam);
                return 0;
            }
            if (msg == WM_SETCURSOR && ui::menu::isOpen() && LOWORD(lParam) == HTCLIENT)
                return TRUE;

            return CallWindowProcW(g_originalWndProc, hwnd, msg, wParam, lParam);
        }

        LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
        {
            hook::InFlight inFlight;
            if (g_passthrough) return CallWindowProcW(g_originalWndProc, hwnd, msg, wParam, lParam);
            try
            {
                return handleMessage(hwnd, msg, wParam, lParam);
            }
            catch (const std::exception& e)
            {
                LOG_ERROR("Window message 0x{:X} failed: {}", msg, e.what());
                return DefWindowProcW(hwnd, msg, wParam, lParam);
            }
        }

        BOOL WINAPI clipCursorDetour(const RECT* rect)
        {
            hook::InFlight inFlight;
            return g_clipCursor(ui::menu::isOpen() ? nullptr : rect);
        }

        BOOL WINAPI setCursorPosDetour(int x, int y)
        {
            hook::InFlight inFlight;
            if (ui::menu::isOpen()) return TRUE;
            return g_setCursorPos(x, y);
        }

    } // namespace

    bool initialize(HWND window, std::function<bool()> shouldBlockInput)
    {
        g_window = window;
        g_shouldBlock = std::move(shouldBlockInput);
        g_taskMessage = RegisterWindowMessageW(L"AkebiSilver.Task");

        // The game re-locks and re-centers the cursor every frame while it owns the mouse.
        hook::create(reinterpret_cast<void*>(&ClipCursor), &clipCursorDetour, g_clipCursor);
        hook::create(reinterpret_cast<void*>(&SetCursorPos), &setCursorPosDetour, g_setCursorPos);

        g_originalWndProc = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&wndProc)));
        if (!g_originalWndProc)
        {
            LOG_ERROR("Failed to subclass window: {}", GetLastError());
            return false;
        }
        return true;
    }

    bool shutdown()
    {
        g_passthrough = true;
        if (!g_originalWndProc) return true;
        if (reinterpret_cast<WNDPROC>(GetWindowLongPtrW(g_window, GWLP_WNDPROC)) != &wndProc)
        {
            LOG_ERROR("Window procedure was subclassed after ours; it cannot be restored safely");
            return false;
        }
        SetWindowLongPtrW(g_window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_originalWndProc));
        return true;
    }

    bool isKeyDown(int vk)
    {
        return vk >= 0 && static_cast<std::size_t>(vk) < g_keysDown.size() && g_keysDown[vk];
    }

    void drainInputMessages()
    {
        if (!ImGui::GetCurrentContext()) return;
        std::vector<QueuedMessage> messages;
        {
            std::scoped_lock lock(g_queueMutex);
            messages.swap(g_messageQueue);
        }
        for (const QueuedMessage& m : messages)
            ImGui_ImplWin32_WndProcHandler(m.hwnd, m.msg, m.wParam, m.lParam);
    }

    void postToWindowThread(void (*task)())
    {
        if (!g_windowTask.exchange(task) && !PostMessageW(g_window, g_taskMessage, 0, 0))
            g_windowTask = nullptr;
    }

    std::mutex& imguiMutex()
    {
        return g_imguiMutex;
    }

} // namespace core::input
