#include "pch.h"

#include <CppUnitTest.h>
#include <winrt/Shared1.h> // generated file from Shared1 project

#include <winrt/Shared2.h>
#include "..\Shared2\DeviceResourcesInterop.h"
#include <d3dx12/d3dx12.h>
#include "MainWindow.g.h"

using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

using winrt::UnitTestApp1::MainWindow;
using winrt::Windows::Foundation::IAsyncAction;

class MainWindowTests : public TestClass<MainWindowTests> {
    MainWindow window{nullptr};

  public:
    TEST_METHOD_INITIALIZE(Initialize) {
        window = nullptr; // todo: add assignment?
    }
    TEST_METHOD_CLEANUP(Cleanup) {
        window = nullptr; // Cleanup logic if needed
    }

    TEST_METHOD(TestWindowIsNull) {
        Assert::IsTrue(window == nullptr);
    }
};

using winrt::Shared1::BasicItem;
using winrt::Shared1::BasicViewModel;

class BasicViewModelTests : public TestClass<BasicViewModelTests> {
    BasicViewModel viewmodel{}; // test with default-consructed instance

  public:
    TEST_METHOD(TestNoLogFolder) {
        try {
            // CreateLogFolderAsync is required for this ViewModel
            std::ignore = viewmodel.GetLogFolderPath();
        } catch (const winrt::hresult_error& ex) {
            Logger::WriteMessage(ex.message().c_str());
            return; // expected failure
        }
        Assert::Fail(L"GetLogFolder must throw expected exception");
    }

    TEST_METHOD(TestNotEmpty) {
        auto items = viewmodel.Items();
        Assert::IsTrue(items.Size() > 0, L"ViewModel should have initialized items");
    }

    TEST_METHOD(TestBasicViewModelLogFolder) {
        // Initially log folder should be null
        auto folder = viewmodel.GetLogFolder();
        Assert::IsTrue(folder == nullptr, L"Log folder should initially be null");

        // Test CreateLogFolderAsync (can't easily test async in unit test, but we can verify it doesn't crash)
        try {
            IAsyncAction action = viewmodel.CreateLogFolderAsync();
            Assert::IsTrue(action != nullptr);

            action.get(); // Wait for completion
        } catch (const winrt::hresult_error& ex) {
            Assert::Fail(ex.message().c_str());
        }
    }
};

class DeviceResourcesTests : public TestClass<DeviceResourcesTests> {
    using DeviceResources = winrt::Shared2::DeviceResources;
    using PixelFormat = winrt::Windows::Graphics::DirectX::DirectXPixelFormat;
    using Native = ::Shared2::Interop::IDeviceResourcesNative;

    static void ClearFrame(DeviceResources const& resources) {
        Assert::IsTrue(resources.Prepare());
        {
            winrt::com_ptr<ID3D12GraphicsCommandList> commands;
            D3D12_CPU_DESCRIPTOR_HANDLE target{};
            winrt::check_hresult(resources.as<Native>()->GetFrame(commands.put(), &target));
            const float color[]{0, 0.2f, 0.4f, 1};
            commands->ClearRenderTargetView(target, color, 0, nullptr);
        }
        Assert::IsTrue(resources.Present());
    }

    template <typename Action>
    static void ExpectInvalidState(Action action) {
        try {
            action();
        } catch (winrt::hresult_error const& error) {
            Assert::AreEqual(E_NOT_VALID_STATE, static_cast<HRESULT>(error.code()));
            return;
        }
        Assert::Fail(L"Expected E_NOT_VALID_STATE.");
    }

  public:
    TEST_METHOD(ValidateFrameOrder) {
        DeviceResources resources;
        ExpectInvalidState([&] { resources.Prepare(); });
        ExpectInvalidState([&] { resources.Present(); });
        resources.Resize({64, 32});
        Assert::IsTrue(resources.Prepare());
        ExpectInvalidState([&] { resources.Prepare(); });
        ExpectInvalidState([&] { resources.Resize({32, 16}); });
        ExpectInvalidState([&] { resources.RecreateDevice(); });
        ExpectInvalidState([&] { resources.WaitForGpu(); });
        Assert::IsTrue(resources.Present());
        auto native = resources.as<Native>();
        winrt::com_ptr<ID3D12GraphicsCommandList> commands;
        D3D12_CPU_DESCRIPTOR_HANDLE target{};
        Assert::AreEqual(E_NOT_VALID_STATE, native->GetFrame(commands.put(), &target));
        Assert::IsNull(commands.get());
    }

    TEST_METHOD(RejectInvalidBufferCount) {
        for (auto count : {1u, 4u}) {
            Assert::ExpectException<winrt::hresult_invalid_argument>([=] {
                DeviceResources resources(PixelFormat::B8G8R8A8UIntNormalized, PixelFormat::D32Float, count, false);
            });
        }
        Assert::ExpectException<winrt::hresult_invalid_argument>(
            [] { DeviceResources resources(PixelFormat::Unknown, PixelFormat::D32Float, 2, false); });
    }

    TEST_METHOD(ResizeAfterRendering) {
        DeviceResources resources(PixelFormat::B8G8R8A8UIntNormalized, PixelFormat::D32Float, 3, false);
        resources.Resize({64, 32});
        for (int frame = 0; frame < 4; ++frame)
            ClearFrame(resources);
        Assert::ExpectException<winrt::hresult_invalid_argument>([&] { resources.Resize({0, 32}); });
        Assert::ExpectException<winrt::hresult_invalid_argument>([&] { resources.Resize({-1, 32}); });
        Assert::ExpectException<winrt::hresult_invalid_argument>([&] { resources.Resize({INT_MAX, 32}); });
        Assert::AreEqual(64, resources.OutputSize().Width);
        resources.Resize({32, 16});
        ClearFrame(resources);
        Assert::AreEqual(32, resources.OutputSize().Width);
        Assert::AreEqual(16, resources.OutputSize().Height);
    }

    TEST_METHOD(ClearColorReachesBackBuffer) {
        DeviceResources resources;
        resources.Resize({16, 8});
        auto native = resources.as<Native>();
        winrt::com_ptr<ID3D12Device> device;
        winrt::com_ptr<ID3D12CommandQueue> queue;
        winrt::com_ptr<IDXGISwapChain3> chain;
        winrt::check_hresult(native->GetDevice(device.put()));
        winrt::check_hresult(native->GetCommandQueue(queue.put()));
        winrt::check_hresult(native->GetSwapChain(chain.put()));
        winrt::com_ptr<ID3D12Resource> target;
        winrt::check_hresult(chain->GetBuffer(chain->GetCurrentBackBufferIndex(), IID_PPV_ARGS(target.put())));
        ClearFrame(resources);
        resources.WaitForGpu();

        auto desc = target->GetDesc();
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
        UINT64 bytes{};
        device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, nullptr, nullptr, &bytes);
        auto buffer = CD3DX12_RESOURCE_DESC::Buffer(bytes);
        CD3DX12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE_READBACK);
        winrt::com_ptr<ID3D12Resource> readback;
        winrt::check_hresult(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer,
                                                             D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                             IID_PPV_ARGS(readback.put())));
        winrt::com_ptr<ID3D12CommandAllocator> allocator;
        winrt::check_hresult(
            device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(allocator.put())));
        winrt::com_ptr<ID3D12GraphicsCommandList> commands;
        winrt::check_hresult(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.get(), nullptr,
                                                       IID_PPV_ARGS(commands.put())));
        D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            target.get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE);
        commands->ResourceBarrier(1, &barrier);
        CD3DX12_TEXTURE_COPY_LOCATION destination(readback.get(), footprint);
        CD3DX12_TEXTURE_COPY_LOCATION source(target.get(), 0);
        commands->CopyTextureRegion(&destination, 0, 0, 0, &source, nullptr);
        std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
        commands->ResourceBarrier(1, &barrier);
        winrt::check_hresult(commands->Close());
        ID3D12CommandList* lists[]{commands.get()};
        queue->ExecuteCommandLists(1, lists);
        resources.WaitForGpu();
        void* data{};
        D3D12_RANGE readRange{0, static_cast<SIZE_T>(bytes)};
        winrt::check_hresult(readback->Map(0, &readRange, &data));
        const auto pixel = static_cast<unsigned char const*>(data) + footprint.Offset;
        const bool correct = pixel[0] == 102 && pixel[1] == 51 && pixel[2] == 0 && pixel[3] == 255;
        D3D12_RANGE noWrites{};
        readback->Unmap(0, &noWrites);
        Assert::IsTrue(correct, L"Expected the BGRA clear color in GPU readback memory.");
    }

    TEST_METHOD(RecreateReleasesAndReacquiresClientResources) {
        DeviceResources resources;
        resources.Resize({64, 32});
        auto native = resources.as<Native>();
        winrt::com_ptr<ID3D12Device> device;
        winrt::com_ptr<IDXGISwapChain3> chain;
        winrt::check_hresult(native->GetDevice(device.put()));
        winrt::check_hresult(native->GetSwapChain(chain.put()));
        int lost = 0, restored = 0;
        bool notificationsValid = true;
        auto lostRevoker = resources.DeviceLost(winrt::auto_revoke, [&](auto const&, auto const&) {
            ++lost;
            device = nullptr;
            chain = nullptr;
            notificationsValid &= native->GetSwapChain(chain.put()) == E_NOT_VALID_STATE;
        });
        auto restoredRevoker = resources.DeviceRestored(winrt::auto_revoke, [&](auto const&, auto const&) {
            ++restored;
            notificationsValid &= SUCCEEDED(native->GetDevice(device.put()));
            notificationsValid &= SUCCEEDED(native->GetSwapChain(chain.put()));
            notificationsValid &= lost == restored;
        });
        for (int attempt = 0; attempt < 2; ++attempt) {
            ClearFrame(resources);
            resources.RecreateDevice();
            Assert::IsNotNull(device.get());
            Assert::IsNotNull(chain.get());
            Assert::AreEqual(64, resources.OutputSize().Width);
            ClearFrame(resources);
        }
        Assert::AreEqual(2, lost);
        Assert::AreEqual(2, restored);
        Assert::IsTrue(notificationsValid);
    }

    TEST_METHOD(ResizeFailureIsNotReportedAsReady) {
        DeviceResources resources;
        resources.Resize({32, 16});
        auto native = resources.as<Native>();
        winrt::com_ptr<IDXGISwapChain3> chain;
        winrt::check_hresult(native->GetSwapChain(chain.put()));
        winrt::com_ptr<ID3D12Resource> retainedBuffer;
        winrt::check_hresult(chain->GetBuffer(0, IID_PPV_ARGS(retainedBuffer.put())));
        try {
            resources.Resize({64, 32});
            Assert::Fail(L"Resize must fail while a client retains a back buffer.");
        } catch (winrt::hresult_error const& error) {
            Assert::AreEqual(DXGI_ERROR_INVALID_CALL, static_cast<HRESULT>(error.code()));
        }
        ExpectInvalidState([&] { resources.Prepare(); });
        ExpectInvalidState([&] { std::ignore = resources.OutputSize(); });
        retainedBuffer = nullptr;
        resources.Resize({32, 16});
        ClearFrame(resources);
    }

    TEST_METHOD(RecoverAfterD3D12DeviceRemoval) {
        for (int operation = 0; operation < 3; ++operation) {
            DeviceResources resources;
            resources.Resize({32, 16});
            auto native = resources.as<Native>();
            winrt::com_ptr<ID3D12Device> device;
            winrt::check_hresult(native->GetDevice(device.put()));
            auto removable = device.as<ID3D12Device5>();
            int restored = 0;
            auto lostRevoker = resources.DeviceLost(winrt::auto_revoke, [&](auto const&, auto const&) {
                removable = nullptr;
                device = nullptr;
            });
            auto restoredRevoker =
                resources.DeviceRestored(winrt::auto_revoke, [&](auto const&, auto const&) { ++restored; });
            if (operation == 1)
                Assert::IsTrue(resources.Prepare());
            removable->RemoveDevice();
            if (operation == 0)
                Assert::IsFalse(resources.Prepare(), L"Recovery must not return an open frame.");
            else if (operation == 1)
                Assert::IsFalse(resources.Present(), L"A removed-device frame was not presented.");
            else
                resources.Resize({64, 32});
            Assert::AreEqual(1, restored, L"Expected one recovery attempt.");
            ClearFrame(resources);
            Assert::AreEqual(operation == 2 ? 64 : 32, resources.OutputSize().Width);
        }
    }
};
