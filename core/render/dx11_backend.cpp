#include "pch.h"

#include "core/render/backend.h"

#include "core/log.h"

#include <backends/imgui_impl_dx11.h>
#include <d3d11.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace core::render
{
    namespace
    {

        class Dx11Backend final : public Backend
        {
            public:
            Dx11Backend() = default;
            Dx11Backend(const Dx11Backend&) = delete;
            Dx11Backend& operator=(const Dx11Backend&) = delete;

            ~Dx11Backend() override
            {
                if (m_initialized) ImGui_ImplDX11_Shutdown();
            }

            bool prepare(IDXGISwapChain* swapChain, const DXGI_SWAP_CHAIN_DESC&) override
            {
                if (m_initialized) return true;
                if (FAILED(swapChain->GetDevice(IID_PPV_ARGS(&m_device)))) return false;
                m_device->GetImmediateContext(&m_context);
                m_initialized = ImGui_ImplDX11_Init(m_device.Get(), m_context.Get());
                LOG_INFO("DX11 renderer {}", m_initialized ? "ready" : "failed");
                return m_initialized;
            }

            void newFrame() override
            {
                ImGui_ImplDX11_NewFrame();
            }

            void render(IDXGISwapChain* swapChain, ImDrawData* drawData) override
            {
                // Views are created per frame so no back-buffer reference outlives Present
                // (ResizeBuffers would fail).
                ComPtr<ID3D11Texture2D> backBuffer;
                ComPtr<ID3D11RenderTargetView> view;
                if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer))) ||
                    FAILED(m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, &view)))
                    return;

                ID3D11RenderTargetView* previousViews[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
                ID3D11DepthStencilView* previousDepth = nullptr;
                m_context->OMGetRenderTargets(
                    D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, previousViews, &previousDepth);

                ID3D11RenderTargetView* target = view.Get();
                m_context->OMSetRenderTargets(1, &target, nullptr);
                ImGui_ImplDX11_RenderDrawData(drawData);

                m_context->OMSetRenderTargets(
                    D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, previousViews, previousDepth);
                for (ID3D11RenderTargetView* previous : previousViews)
                {
                    if (previous) previous->Release();
                }
                if (previousDepth) previousDepth->Release();
            }

            private:
            ComPtr<ID3D11Device> m_device;
            ComPtr<ID3D11DeviceContext> m_context;
            bool m_initialized = false;
        };

    } // namespace

    std::unique_ptr<Backend> createDx11Backend()
    {
        return std::make_unique<Dx11Backend>();
    }

} // namespace core::render
