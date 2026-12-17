#include "pch.h"

#include "core/render/renderer.h"

#include "core/input.h"
#include "core/log.h"
#include "core/memory/hook.h"
#include "core/render/backend.h"
#include "core/ui/menu.h"
#include "core/ui/theme.h"

#include <backends/imgui_impl_win32.h>
#include <d3d11.h>
#include <wrl/client.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

using Microsoft::WRL::ComPtr;

namespace core::render
{
    namespace
    {

        constexpr std::size_t presentIndex = 8;
        constexpr std::size_t resizeBuffersIndex = 13;
        constexpr std::size_t present1Index = 22;
        constexpr std::size_t executeCommandListsIndex = 10;
        constexpr std::size_t maxQueues = 8;
        constexpr int queueScanFrames = 120;
        constexpr std::size_t queueScanBytes = 0x800;

        using PresentFn = HRESULT(WINAPI*)(IDXGISwapChain*, UINT, UINT);
        using Present1Fn = HRESULT(WINAPI*)(IDXGISwapChain1*, UINT, UINT,
                                            const DXGI_PRESENT_PARAMETERS*);
        using ResizeBuffersFn = HRESULT(WINAPI*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT,
                                                 UINT);
        using ExecuteCommandListsFn = void(WINAPI*)(ID3D12CommandQueue*, UINT,
                                                    ID3D12CommandList* const*);

        HWND g_window = nullptr;
        std::function<void()> g_onFrame;
        std::string g_iniPath;

        std::mutex g_frameMutex;
        std::unique_ptr<Backend> g_backend;
        bool g_contextReady = false;
        bool g_failed = false;

        PresentFn g_present = nullptr;
        Present1Fn g_present1 = nullptr;
        ResizeBuffersFn g_resizeBuffers = nullptr;
        ExecuteCommandListsFn g_executeCommandLists = nullptr;

        std::array<std::atomic<ID3D12CommandQueue*>, maxQueues> g_queues{};
        std::atomic<bool> g_queueChosen{false};
        int g_queueScanAttempts = 0;
        // Not thread_local: manually mapped images get no static TLS.
        std::atomic<DWORD> g_presentThread{0};
        bool g_frameErrorLogged = false;

        // Present1 may route through Present internally; render once per frame.
        bool enterPresent()
        {
            const DWORD self = GetCurrentThreadId();
            return g_presentThread.exchange(self) != self;
        }

        bool readPointers(const void* base, std::size_t count, std::uintptr_t* out)
        {
            __try
            {
                std::memcpy(out, base, count * sizeof(std::uintptr_t));
                return true;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return false;
            }
        }

        // The swap chain keeps a pointer to the queue it presents on; match it against queues seen
        // in ExecuteCommandLists.
        ID3D12CommandQueue* findQueue(IDXGISwapChain* swapChain)
        {
            std::array<std::uintptr_t, queueScanBytes / sizeof(std::uintptr_t)> words{};
            if (readPointers(swapChain, words.size(), words.data()))
            {
                for (const auto& slot : g_queues)
                {
                    ID3D12CommandQueue* queue = slot.load();
                    if (queue && std::ranges::find(
                                     words, reinterpret_cast<std::uintptr_t>(queue)) != words.end())
                    {
                        g_queueChosen = true;
                        return queue;
                    }
                }
            }

            // Falls back to the first direct queue seen.
            if (++g_queueScanAttempts >= queueScanFrames && g_queues[0].load())
            {
                LOG_WARNING("Swap chain queue not found by scan, using first direct queue");
                g_queueChosen = true;
                return g_queues[0].load();
            }
            return nullptr;
        }

        void WINAPI executeCommandListsDetour(ID3D12CommandQueue* queue, UINT count,
                                              ID3D12CommandList* const* lists)
        {
            hook::InFlight inFlight;
            if (!g_queueChosen.load(std::memory_order_relaxed) &&
                queue->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT)
            {
                for (auto& slot : g_queues)
                {
                    ID3D12CommandQueue* expected = nullptr;
                    if (slot.compare_exchange_strong(expected, queue) || expected == queue) break;
                }
            }
            g_executeCommandLists(queue, count, lists);
        }

        bool createContext()
        {
            ImGui::CreateContext();
            ImGuiIO& io = ImGui::GetIO();
            io.IniFilename = g_iniPath.empty() ? nullptr : g_iniPath.c_str();
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
            ui::theme::apply();
            ui::theme::loadFonts();
            return ImGui_ImplWin32_Init(g_window);
        }

        void onPresent(IDXGISwapChain* swapChain)
        {
            std::scoped_lock lock(g_frameMutex);
            if (g_failed) return;

            DXGI_SWAP_CHAIN_DESC desc{};
            if (FAILED(swapChain->GetDesc(&desc)) || desc.OutputWindow != g_window) return;

            if (!g_backend)
            {
                ComPtr<ID3D12Device> d3d12;
                ComPtr<ID3D11Device> d3d11;
                if (SUCCEEDED(swapChain->GetDevice(IID_PPV_ARGS(&d3d12))))
                    g_backend = createDx12Backend(&findQueue);
                else if (SUCCEEDED(swapChain->GetDevice(IID_PPV_ARGS(&d3d11))))
                    g_backend = createDx11Backend();
                else
                {
                    LOG_ERROR("Swap chain device is neither D3D11 nor D3D12");
                    g_failed = true;
                    return;
                }
            }
            if (!g_contextReady)
            {
                g_contextReady = createContext();
                if (!g_contextReady)
                {
                    g_failed = true;
                    return;
                }
            }
            if (!g_backend->prepare(swapChain, desc)) return;

            {
                std::scoped_lock inputLock(input::imguiMutex());
                auto& io = ImGui::GetIO();
                io.MouseDrawCursor = ui::menu::isOpen();
                if (io.MouseDrawCursor)
                    io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
                else
                    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
                input::drainInputMessages();
                g_backend->newFrame();
                ImGui_ImplWin32_NewFrame();
                ImGui::NewFrame();
            }
            try
            {
                g_onFrame();
            }
            catch (const std::exception& e)
            {
                // Logged once so a per-frame failure cannot flood the log.
                if (!std::exchange(g_frameErrorLogged, true))
                    LOG_ERROR("Frame failed: {}", e.what());
            }
            ImGui::Render();
            g_backend->render(swapChain, ImGui::GetDrawData());
        }

        HRESULT WINAPI presentDetour(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags)
        {
            hook::InFlight inFlight;
            const bool outer = enterPresent();
            if (outer && !(flags & DXGI_PRESENT_TEST)) onPresent(swapChain);
            const HRESULT result = g_present(swapChain, syncInterval, flags);
            if (outer) g_presentThread = 0;
            return result;
        }

        HRESULT WINAPI present1Detour(IDXGISwapChain1* swapChain, UINT syncInterval, UINT flags,
                                      const DXGI_PRESENT_PARAMETERS* parameters)
        {
            hook::InFlight inFlight;
            const bool outer = enterPresent();
            if (outer && !(flags & DXGI_PRESENT_TEST)) onPresent(swapChain);
            const HRESULT result = g_present1(swapChain, syncInterval, flags, parameters);
            if (outer) g_presentThread = 0;
            return result;
        }

        // The game releases the back buffers here; flush pending overlay GPU work first or it
        // faults on references to freed resources.
        HRESULT WINAPI resizeBuffersDetour(IDXGISwapChain* swapChain, UINT bufferCount, UINT width,
                                           UINT height, DXGI_FORMAT newFormat, UINT flags)
        {
            hook::InFlight inFlight;
            {
                std::scoped_lock lock(g_frameMutex);
                if (g_backend) g_backend->onResize();
            }
            return g_resizeBuffers(swapChain, bufferCount, width, height, newFormat, flags);
        }

        struct DummyWindow
        {
            DummyWindow()
            {
                WNDCLASSEXW windowClass{sizeof(windowClass)};
                windowClass.lpfnWndProc = DefWindowProcW;
                windowClass.hInstance = GetModuleHandleW(nullptr);
                windowClass.lpszClassName = L"AkebiSilverDummy";
                RegisterClassExW(&windowClass);
                handle = CreateWindowExW(0,
                                         windowClass.lpszClassName,
                                         L"",
                                         WS_OVERLAPPEDWINDOW,
                                         0,
                                         0,
                                         64,
                                         64,
                                         nullptr,
                                         nullptr,
                                         windowClass.hInstance,
                                         nullptr);
            }
            ~DummyWindow()
            {
                if (handle) DestroyWindow(handle);
                UnregisterClassW(L"AkebiSilverDummy", GetModuleHandleW(nullptr));
            }
            DummyWindow(const DummyWindow&) = delete;
            DummyWindow& operator=(const DummyWindow&) = delete;

            HWND handle = nullptr;
        };

        struct DxgiTargets
        {
            void* present = nullptr;
            void* present1 = nullptr;
            void* resizeBuffers = nullptr;
            void* executeCommandLists = nullptr;
        };

        // D3D12 first: its swap chain exposes Present1 and gives us ExecuteCommandLists for queue
        // discovery.
        bool findTargetsD3D12(HWND window, DxgiTargets& targets)
        {
            ComPtr<IDXGIFactory4> factory;
            ComPtr<ID3D12Device> device;
            ComPtr<ID3D12CommandQueue> queue;
            if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
                FAILED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))))
                return false;

            D3D12_COMMAND_QUEUE_DESC queueDesc{};
            queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
            if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue)))) return false;

            DXGI_SWAP_CHAIN_DESC1 desc{};
            desc.BufferCount = 2;
            desc.Width = 64;
            desc.Height = 64;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
            desc.SampleDesc.Count = 1;

            ComPtr<IDXGISwapChain1> swapChain;
            if (FAILED(factory->CreateSwapChainForHwnd(
                    queue.Get(), window, &desc, nullptr, nullptr, &swapChain)))
                return false;

            targets.present = hook::vtableEntry(swapChain.Get(), presentIndex);
            targets.present1 = hook::vtableEntry(swapChain.Get(), present1Index);
            targets.resizeBuffers = hook::vtableEntry(swapChain.Get(), resizeBuffersIndex);
            targets.executeCommandLists = hook::vtableEntry(queue.Get(), executeCommandListsIndex);
            return true;
        }

        bool findTargetsD3D11(HWND window, DxgiTargets& targets)
        {
            DXGI_SWAP_CHAIN_DESC desc{};
            desc.BufferCount = 1;
            desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.OutputWindow = window;
            desc.SampleDesc.Count = 1;
            desc.Windowed = TRUE;

            ComPtr<IDXGISwapChain> swapChain;
            ComPtr<ID3D11Device> device;
            if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr,
                                                     D3D_DRIVER_TYPE_HARDWARE,
                                                     nullptr,
                                                     0,
                                                     nullptr,
                                                     0,
                                                     D3D11_SDK_VERSION,
                                                     &desc,
                                                     &swapChain,
                                                     &device,
                                                     nullptr,
                                                     nullptr)))
                return false;

            targets.present = hook::vtableEntry(swapChain.Get(), presentIndex);
            targets.resizeBuffers = hook::vtableEntry(swapChain.Get(), resizeBuffersIndex);
            ComPtr<IDXGISwapChain1> swapChain1;
            if (SUCCEEDED(swapChain.As(&swapChain1)))
                targets.present1 = hook::vtableEntry(swapChain1.Get(), present1Index);
            return true;
        }

    } // namespace

    bool initialize(HWND window, const std::filesystem::path& iniFile,
                    std::function<void()> onFrame)
    {
        g_window = window;
        g_iniPath = iniFile.string();
        g_onFrame = std::move(onFrame);

        DxgiTargets targets;
        {
            const DummyWindow dummy;
            if (!dummy.handle || (!findTargetsD3D12(dummy.handle, targets) &&
                                  !findTargetsD3D11(dummy.handle, targets)))
            {
                LOG_ERROR("Failed to create a dummy swap chain");
                return false;
            }
        }

        bool ok = hook::create(targets.present, &presentDetour, g_present);
        if (targets.present1) ok &= hook::create(targets.present1, &present1Detour, g_present1);
        if (targets.resizeBuffers)
            ok &= hook::create(targets.resizeBuffers, &resizeBuffersDetour, g_resizeBuffers);
        if (targets.executeCommandLists)
            ok &= hook::create(
                targets.executeCommandLists, &executeCommandListsDetour, g_executeCommandLists);
        return ok;
    }

    void shutdown()
    {
        std::scoped_lock lock(g_frameMutex);
        g_backend.reset();
        if (g_contextReady)
        {
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext();
            g_contextReady = false;
        }
    }

} // namespace core::render
