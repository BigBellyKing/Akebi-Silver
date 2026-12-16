#pragma once

#include <d3d12.h>
#include <dxgi1_4.h>

#include <memory>

struct ImDrawData;

namespace core::render
{

    class Backend
    {
        public:
        virtual ~Backend() = default;

        // Validates (and on format change rebuilds) device objects for this swap chain. False skips
        // the frame.
        virtual bool prepare(IDXGISwapChain* swapChain, const DXGI_SWAP_CHAIN_DESC& desc) = 0;
        virtual void newFrame() = 0;
        virtual void render(IDXGISwapChain* swapChain, ImDrawData* drawData) = 0;

        // Called before the game resizes the swap chain, so no pending overlay work references the
        // back buffers being released.
        virtual void onResize() {}
    };

    std::unique_ptr<Backend> createDx11Backend();
    std::unique_ptr<Backend> createDx12Backend(ID3D12CommandQueue* (*findQueue)(IDXGISwapChain*));

} // namespace core::render
