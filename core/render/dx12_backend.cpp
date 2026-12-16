#include "pch.h"

#include "core/render/backend.h"

#include "core/log.h"

#include <backends/imgui_impl_dx12.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace core::render
{
    namespace
    {

        constexpr UINT framesInFlight = 3;
        constexpr UINT srvHeapSize = 64;

        class SrvAllocator
        {
            public:
            void create(ID3D12DescriptorHeap* heap, UINT increment)
            {
                m_heap = heap;
                m_increment = increment;
                m_free.clear();
                for (UINT i = srvHeapSize; i-- > 0;)
                    m_free.push_back(i);
            }

            void allocate(D3D12_CPU_DESCRIPTOR_HANDLE* cpu, D3D12_GPU_DESCRIPTOR_HANDLE* gpu)
            {
                IM_ASSERT(!m_free.empty());
                const UINT index = m_free.back();
                m_free.pop_back();
                cpu->ptr = m_heap->GetCPUDescriptorHandleForHeapStart().ptr +
                           static_cast<SIZE_T>(index) * m_increment;
                gpu->ptr = m_heap->GetGPUDescriptorHandleForHeapStart().ptr +
                           static_cast<UINT64>(index) * m_increment;
            }

            void release(D3D12_CPU_DESCRIPTOR_HANDLE cpu)
            {
                m_free.push_back(static_cast<UINT>(
                    (cpu.ptr - m_heap->GetCPUDescriptorHandleForHeapStart().ptr) / m_increment));
            }

            private:
            ID3D12DescriptorHeap* m_heap = nullptr;
            UINT m_increment = 0;
            std::vector<UINT> m_free;
        };

        class Dx12Backend final : public Backend
        {
            public:
            explicit Dx12Backend(ID3D12CommandQueue* (*findQueue)(IDXGISwapChain*))
                : m_findQueue(findQueue)
            {
            }
            Dx12Backend(const Dx12Backend&) = delete;
            Dx12Backend& operator=(const Dx12Backend&) = delete;

            ~Dx12Backend() override
            {
                waitForGpu();
                if (m_imguiReady) ImGui_ImplDX12_Shutdown();
                if (m_fenceEvent) CloseHandle(m_fenceEvent);
            }

            bool prepare(IDXGISwapChain* swapChain, const DXGI_SWAP_CHAIN_DESC& desc) override
            {
                if (!m_device && !createDevice(swapChain)) return false;
                if (!m_queue)
                {
                    m_queue = m_findQueue(swapChain);
                    if (!m_queue) return false;
                }
                if (m_imguiReady && desc.BufferDesc.Format == m_format) return true;

                if (m_imguiReady)
                {
                    waitForGpu();
                    ImGui_ImplDX12_Shutdown();
                    m_imguiReady = false;
                }
                m_format = desc.BufferDesc.Format;

                ImGui_ImplDX12_InitInfo info;
                info.Device = m_device.Get();
                info.CommandQueue = m_queue.Get();
                info.NumFramesInFlight = static_cast<int>(framesInFlight);
                info.RTVFormat = m_format;
                info.DSVFormat = DXGI_FORMAT_UNKNOWN;
                info.UserData = this;
                info.SrvDescriptorHeap = m_srvHeap.Get();
                info.SrvDescriptorAllocFn = [](ImGui_ImplDX12_InitInfo* init,
                                               D3D12_CPU_DESCRIPTOR_HANDLE* cpu,
                                               D3D12_GPU_DESCRIPTOR_HANDLE* gpu)
                { static_cast<Dx12Backend*>(init->UserData)->m_srvAllocator.allocate(cpu, gpu); };
                info.SrvDescriptorFreeFn = [](ImGui_ImplDX12_InitInfo* init,
                                              D3D12_CPU_DESCRIPTOR_HANDLE cpu,
                                              D3D12_GPU_DESCRIPTOR_HANDLE)
                { static_cast<Dx12Backend*>(init->UserData)->m_srvAllocator.release(cpu); };
                m_imguiReady = ImGui_ImplDX12_Init(&info);
                LOG_INFO("DX12 renderer {} (format {})",
                         m_imguiReady ? "ready" : "failed",
                         static_cast<int>(m_format));
                return m_imguiReady;
            }

            void newFrame() override
            {
                ImGui_ImplDX12_NewFrame();
            }

            void render(IDXGISwapChain* swapChain, ImDrawData* drawData) override
            {
                Frame& frame = m_frames[m_frameIndex++ % framesInFlight];
                waitForFence(frame.fenceValue);

                // Back buffers are fetched per frame so no reference outlives Present
                // (ResizeBuffers would fail).
                ComPtr<IDXGISwapChain3> swapChain3;
                ComPtr<ID3D12Resource> backBuffer;
                if (FAILED(swapChain->QueryInterface(IID_PPV_ARGS(&swapChain3))) ||
                    FAILED(swapChain3->GetBuffer(swapChain3->GetCurrentBackBufferIndex(),
                                                 IID_PPV_ARGS(&backBuffer))))
                    return;

                const D3D12_CPU_DESCRIPTOR_HANDLE rtv =
                    m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
                m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, rtv);

                frame.allocator->Reset();
                m_commandList->Reset(frame.allocator.Get(), nullptr);

                D3D12_RESOURCE_BARRIER barrier{};
                barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                barrier.Transition.pResource = backBuffer.Get();
                barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
                barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
                barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
                m_commandList->ResourceBarrier(1, &barrier);

                ID3D12DescriptorHeap* heaps[] = {m_srvHeap.Get()};
                m_commandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
                m_commandList->SetDescriptorHeaps(1, heaps);
                ImGui_ImplDX12_RenderDrawData(drawData, m_commandList.Get());

                std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
                m_commandList->ResourceBarrier(1, &barrier);
                m_commandList->Close();

                ID3D12CommandList* lists[] = {m_commandList.Get()};
                m_queue->ExecuteCommandLists(1, lists);
                m_queue->Signal(m_fence.Get(), ++m_fenceValue);
                frame.fenceValue = m_fenceValue;
            }

            void onResize() override
            {
                waitForGpu();
            }

            private:
            struct Frame
            {
                ComPtr<ID3D12CommandAllocator> allocator;
                UINT64 fenceValue = 0;
            };

            bool createDevice(IDXGISwapChain* swapChain)
            {
                if (FAILED(swapChain->GetDevice(IID_PPV_ARGS(&m_device)))) return false;

                D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{};
                rtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
                rtvDesc.NumDescriptors = 1;

                D3D12_DESCRIPTOR_HEAP_DESC srvDesc{};
                srvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
                srvDesc.NumDescriptors = srvHeapSize;
                srvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;

                if (FAILED(m_device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&m_rtvHeap))) ||
                    FAILED(m_device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(&m_srvHeap))))
                    return fail("descriptor heaps");
                m_srvAllocator.create(m_srvHeap.Get(),
                                      m_device->GetDescriptorHandleIncrementSize(
                                          D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV));

                for (Frame& frame : m_frames)
                {
                    if (FAILED(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                                IID_PPV_ARGS(&frame.allocator))))
                        return fail("command allocator");
                }
                if (FAILED(m_device->CreateCommandList(0,
                                                       D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                       m_frames[0].allocator.Get(),
                                                       nullptr,
                                                       IID_PPV_ARGS(&m_commandList))))
                    return fail("command list");
                m_commandList->Close();

                if (FAILED(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence))))
                    return fail("fence");
                m_fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
                return m_fenceEvent != nullptr;
            }

            bool fail(std::string_view what)
            {
                LOG_ERROR("DX12 renderer: failed to create {}", what);
                m_device.Reset();
                return false;
            }

            void waitForFence(UINT64 value)
            {
                if (m_fence && m_fence->GetCompletedValue() < value &&
                    SUCCEEDED(m_fence->SetEventOnCompletion(value, m_fenceEvent)))
                    WaitForSingleObject(m_fenceEvent, 1000);
            }

            void waitForGpu()
            {
                if (!m_queue || !m_fence) return;
                m_queue->Signal(m_fence.Get(), ++m_fenceValue);
                waitForFence(m_fenceValue);
            }

            ID3D12CommandQueue* (*m_findQueue)(IDXGISwapChain*);
            ComPtr<ID3D12Device> m_device;
            ComPtr<ID3D12CommandQueue> m_queue;
            ComPtr<ID3D12DescriptorHeap> m_rtvHeap;
            ComPtr<ID3D12DescriptorHeap> m_srvHeap;
            SrvAllocator m_srvAllocator;
            std::array<Frame, framesInFlight> m_frames;
            std::size_t m_frameIndex = 0;
            ComPtr<ID3D12GraphicsCommandList> m_commandList;
            ComPtr<ID3D12Fence> m_fence;
            HANDLE m_fenceEvent = nullptr;
            UINT64 m_fenceValue = 0;
            DXGI_FORMAT m_format = DXGI_FORMAT_UNKNOWN;
            bool m_imguiReady = false;
        };

    } // namespace

    std::unique_ptr<Backend> createDx12Backend(ID3D12CommandQueue* (*findQueue)(IDXGISwapChain*))
    {
        return std::make_unique<Dx12Backend>(findQueue);
    }

} // namespace core::render
