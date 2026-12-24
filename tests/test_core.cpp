// Headless test program for the CoreEngine module (Core/).
//
// Covers: EventDispatcher, Logger, Time, Memory allocators, Wx input state machines
// and the Application loop (driven by an injected fake window + fake renderer platform, so no
// display or OpenGL context is needed).
//
// Usage:
//   test_core            run every test
//   test_core <filter>   run only tests whose name contains <filter> (e.g. "Memory")

#ifdef NDEBUG
    #undef NDEBUG
#endif

#include "ExitOnFailure.hpp"
#include <Application/Application.hpp>
#include <Event/EventDispatcher.hpp>
#include <Input/Wx/WxKeyboardInput.hpp>
#include <Input/Wx/WxMouseInput.hpp>
#include <Logger/Logger.hpp>
#include <Memory/LinearAllocator.hpp>
#include <Memory/StackAllocator.hpp>
#include <Memory/PoolAllocator.hpp>
#include <Memory/MemoryManager.hpp>
#include <Memory/MemoryChunkManager.hpp>
#include <Time/Time.hpp>
#include <Scene/Node.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <Systems/Script/ScriptComponent.hpp>
#include <Systems/Script/ScriptSystem.hpp>
#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Environment/BrdfLut.hpp>
#include <Systems/Renderer/Environment/IrradianceSH.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/CubeMapLayoutChain.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/EquirectangularLayoutHandler.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/HorizontalCrossLayoutHandler.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/ViewFrustum.hpp>
#include <Systems/Renderer/Shadow/ShadowCascades.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>
#include <Systems/Renderer/Skinning/JointComponent.hpp>
#include <Systems/Renderer/Skinning/SkinPose.hpp>
#include <Systems/Renderer/Skinning/SkinnedMeshComponent.hpp>
#include <algorithm>
#include <functional>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace CoreEngine;

// -----------------------------------------------------------------------------
// Minimal test harness
// -----------------------------------------------------------------------------

static int sChecks = 0;
static int sFailures = 0;

#define CHECK(expr)                                                                         \
    do                                                                                      \
    {                                                                                       \
        ++sChecks;                                                                          \
        if (!(expr))                                                                        \
        {                                                                                   \
            ++sFailures;                                                                    \
            std::cerr << "    FAILED: " #expr " (" << __FILE__ << ":" << __LINE__ << ")\n"; \
        }                                                                                   \
    } while (0)

#define CHECK_THROWS(ExceptionType, expr)                                       \
    do                                                                          \
    {                                                                           \
        bool thrown = false;                                                    \
        try                                                                     \
        {                                                                       \
            expr;                                                               \
        }                                                                       \
        catch (const ExceptionType&)                                            \
        {                                                                       \
            thrown = true;                                                      \
        }                                                                       \
        ++sChecks;                                                              \
        if (!thrown)                                                            \
        {                                                                       \
            ++sFailures;                                                        \
            std::cerr << "    FAILED: expected " #ExceptionType " from " #expr  \
                      << " (" << __FILE__ << ":" << __LINE__ << ")\n";          \
        }                                                                       \
    } while (0)

static bool NearlyEqual(float a, float b, float epsilon = 1e-4f)
{
    return std::fabs(a - b) <= epsilon;
}

static bool IsAligned(const void* address, uintptr_t alignment)
{
    return (reinterpret_cast<uintptr_t>(address) & (alignment - 1)) == 0;
}

// -----------------------------------------------------------------------------
// EventDispatcher
// -----------------------------------------------------------------------------

static void TestEventDispatcher()
{
    EventDispatcher dispatcher;

    // Notifying an event type nobody listens to is a no-op.
    dispatcher.Notify(MouseScrollEventContext(1.0, 2.0));

    std::vector<std::string> calls;
    dispatcher.AddEventListener<WindowResizeEventContext>([&](const WindowResizeEventContext& e)
    {
        calls.push_back("resize:" + std::to_string(e.GetWidth()) + "x" + std::to_string(e.GetHeight()));
        return false;
    });
    dispatcher.AddEventListener<WindowResizeEventContext>([&](const WindowResizeEventContext&)
    {
        calls.push_back("resize-second");
        return false;
    });

    dispatcher.Notify(WindowResizeEventContext(640, 480));
    CHECK(calls.size() == 2);
    CHECK(calls.size() == 2 && calls[0] == "resize:640x480");
    CHECK(calls.size() == 2 && calls[1] == "resize-second");

    // A listener returning true stops propagation to the following listeners.
    int keyFirst = 0, keySecond = 0;
    dispatcher.AddEventListener<KeyBoardKeyEventContext>([&](const KeyBoardKeyEventContext& e)
    {
        ++keyFirst;
        return e.GetKey() == KeyboardKey::Escape;
    });
    dispatcher.AddEventListener<KeyBoardKeyEventContext>([&](const KeyBoardKeyEventContext&)
    {
        ++keySecond;
        return false;
    });

    dispatcher.Notify(KeyBoardKeyEventContext(KeyboardKey::A, KeyboardKeyState::Pressed));
    CHECK(keyFirst == 1 && keySecond == 1);
    dispatcher.Notify(KeyBoardKeyEventContext(KeyboardKey::Escape, KeyboardKeyState::Pressed));
    CHECK(keyFirst == 2 && keySecond == 1);

    // Events of different types are routed independently.
    calls.clear();
    dispatcher.Notify(MouseButtonEventContext(MouseButton::ButtonLeft, MouseButtonState::Pressed));
    CHECK(calls.empty());
    CHECK(keyFirst == 2);
}

// -----------------------------------------------------------------------------
// Logger
// -----------------------------------------------------------------------------

struct LogRecord
{
    LogLevel Level;
    std::string Message;
};

class CaptureLogger : public ILoggerImplentation
{
public:
    explicit CaptureLogger(std::vector<LogRecord>* records)
        : mRecords(records)
    {
    }

    void Log(LogLevel level, std::string_view message, const std::source_location&) override
    {
        mRecords->push_back({level, std::string(message)});
    }

private:
    std::vector<LogRecord>* mRecords;
};

static void TestLogger()
{
    // Logging without an implementation must be a silent no-op.
    Logger::SetEngineImplementation(nullptr);
    Logger::SetClientImplementation(nullptr);
    IP_ENGINE_ERROR("nobody listens {}", 1);
    IP_CLIENT_ERROR("nobody listens {}", 2);

    std::vector<LogRecord> engineRecords;
    std::vector<LogRecord> clientRecords;
    Logger::SetEngineImplementation(new CaptureLogger(&engineRecords));
    Logger::SetClientImplementation(new CaptureLogger(&clientRecords));

    IP_ENGINE_WARN("value = {}, name = {}", 42, "core");
    IP_ENGINE_CRITICAL("fatal");
    IP_CLIENT_ERROR("client {}", 3.5);

    CHECK(engineRecords.size() == 2);
    CHECK(clientRecords.size() == 1);
    if (engineRecords.size() == 2)
    {
        CHECK(engineRecords[0].Level == LogLevel::Warning);
        CHECK(engineRecords[0].Message == "value = 42, name = core");
        CHECK(engineRecords[1].Level == LogLevel::Critical);
    }
    if (clientRecords.size() == 1)
    {
        CHECK(clientRecords[0].Level == LogLevel::Error);
        CHECK(clientRecords[0].Message == "client 3.5");
    }

    // TRACE/DEBUG are active in this build because NDEBUG is undefined.
    IP_ENGINE_TRACE("trace");
    IP_ENGINE_DEBUG("debug");
    CHECK(engineRecords.size() == 4);

    Logger::SetEngineImplementation(nullptr);
    Logger::SetClientImplementation(nullptr);
}

// -----------------------------------------------------------------------------
// Time
// -----------------------------------------------------------------------------

static void TestTime()
{
    Time* time = Time::GetInstance();
    CHECK(time == Time::GetInstance());

    time->SetTimeNow(12.5f);
    time->SetDeltaTime(0.016f);
    time->SetTimeScale(0.5f);
    CHECK(NearlyEqual(time->GetTimeNow(), 12.5f));
    CHECK(NearlyEqual(time->GetDeltaTime(), 0.016f));
    CHECK(NearlyEqual(time->GetTimeScale(), 0.5f));

    time->SetTimeScale(1.0f);

    // Fixed steps: FixedUpdate runs until the fixed time catches up; what is left is GetFixedRemainder. The delta
    // time of Update is the frame's real time, set by the Application: StepFixed leaves it alone.
    std::vector<float> steps;
    auto record = [&steps](float fixedDeltaTime) { steps.push_back(fixedDeltaTime); };
    time->SetFixedDeltaTime(0.02f);
    time->SetFixedTime(0.f);
    time->SetDeltaTime(0.05f);

    time->SetTimeNow(0.05f);
    CHECK(time->StepFixed(0.3333f, record) == 2);
    CHECK(steps.size() == 2 && NearlyEqual(steps[0], 0.02f) && NearlyEqual(steps[1], 0.02f));
    CHECK(NearlyEqual(time->GetFixedTime(), 0.04f, 1e-5f));
    CHECK(NearlyEqual(time->GetFixedRemainder(), 0.01f, 1e-5f));
    CHECK(NearlyEqual(time->GetDeltaTime(), 0.05f, 1e-5f));

    // The remainder carries over to the next frame.
    time->SetTimeNow(0.065f);
    CHECK(time->StepFixed(0.3333f, record) == 1);
    CHECK(NearlyEqual(time->GetFixedRemainder(), 0.005f, 1e-5f));

    // A frame shorter than the step: no FixedUpdate, the remainder grows.
    time->SetTimeNow(0.07f);
    CHECK(time->StepFixed(0.3333f, record) == 0);
    CHECK(NearlyEqual(time->GetFixedRemainder(), 0.01f, 1e-5f));

    // A long stall catches up at most maxFrameDeltaTime (16 steps), not the whole second (50 steps).
    time->SetTimeNow(1.07f);
    CHECK(time->StepFixed(0.3333f, record) == 16);
    CHECK(time->GetFixedRemainder() >= 0.f && time->GetFixedRemainder() < 0.02f);
    CHECK(NearlyEqual(time->GetDeltaTime(), 0.05f, 1e-5f));

    time->SetTimeNow(0.f);
    time->SetFixedTime(0.f);
    time->SetDeltaTime(0.f);
    time->SetFixedRemainder(0.f);
}

// -----------------------------------------------------------------------------
// Memory allocators
// -----------------------------------------------------------------------------

static void TestLinearAllocator()
{
    LinearAllocator allocator(256);

    void* first = allocator.Allocate(10, 16);
    void* second = allocator.Allocate(32, 16);
    void* third = allocator.Allocate(4, 4);
    CHECK(first && second && third);
    CHECK(IsAligned(first, 16));
    CHECK(IsAligned(second, 16));
    CHECK(IsAligned(third, 4));

    // Allocations never overlap and grow upwards.
    auto a = reinterpret_cast<uintptr_t>(first);
    auto b = reinterpret_cast<uintptr_t>(second);
    auto c = reinterpret_cast<uintptr_t>(third);
    CHECK(b >= a + 10);
    CHECK(c >= b + 32);

    // Memory is writable across the whole block.
    std::memset(second, 0xAB, 32);
    CHECK(static_cast<unsigned char*>(second)[31] == 0xAB);

    // Requests larger than the remaining space fail without corrupting state.
    CHECK(allocator.Allocate(1024, 8) == nullptr);
    CHECK(allocator.Allocate(8, 8) != nullptr);

    // Clear resets the allocator to its first address.
    allocator.Clear();
    CHECK(allocator.Allocate(10, 16) == first);
}

static void TestStackAllocator()
{
    StackAllocator allocator(512);

    void* bottom = allocator.Allocate(32, 8);
    void* top = allocator.Allocate(16, 16);
    CHECK(bottom && top);
    CHECK(IsAligned(bottom, 8));
    CHECK(IsAligned(top, 16));
    CHECK(reinterpret_cast<uintptr_t>(top) >= reinterpret_cast<uintptr_t>(bottom) + 32);

    // LIFO: freeing the top and allocating the same shape reuses the same slot.
    allocator.Free(top);
    void* topAgain = allocator.Allocate(16, 16);
    CHECK(topAgain == top);

    // Unwinding the whole stack returns to the bottom slot.
    allocator.Free(topAgain);
    allocator.Free(bottom);
    CHECK(allocator.Allocate(32, 8) == bottom);

    // Out of memory returns nullptr.
    CHECK(allocator.Allocate(4096, 8) == nullptr);

    allocator.Clear();
    CHECK(allocator.Allocate(32, 8) == bottom);
}

static void TestMemoryManager()
{
    MemoryConfiguration config;
    config.LinearAllocateSize = 256;
    config.StackAllocateSize = 512;
    MemoryManager manager(config);

    // Per-frame memory is reset by Update().
    void* frameMemory = manager.AllocateOnPerframe(32, 16);
    CHECK(frameMemory && IsAligned(frameMemory, 16));
    manager.Update();
    CHECK(manager.AllocateOnPerframe(32, 16) == frameMemory);

    // LIFO frees unwind the stack completely.
    void* a = manager.AllocateOnStack(32, 8);
    void* b = manager.AllocateOnStack(16, 16);
    CHECK(a && b);
    manager.FreeOnStack(b);
    manager.FreeOnStack(a);
    manager.DetectMemoryLeak(); // no warning
    CHECK(manager.AllocateOnStack(32, 8) == a);
    manager.FreeOnStack(a);

    // Out-of-order free is deferred until everything above it is freed.
    a = manager.AllocateOnStack(32, 8);
    b = manager.AllocateOnStack(16, 16);
    void* c = manager.AllocateOnStack(24, 8);
    CHECK(a && b && c);
    manager.FreeOnStack(b);                       // deferred: c is still alive
    manager.DetectMemoryLeak(); // warns: a and c (b is pending)
    void* d = manager.AllocateOnStack(8, 8);
    CHECK(reinterpret_cast<uintptr_t>(d) >= reinterpret_cast<uintptr_t>(c) + 24);
    manager.FreeOnStack(d);
    manager.FreeOnStack(c);                       // releases c, then pending b
    manager.DetectMemoryLeak(); // warns: a
    CHECK(manager.AllocateOnStack(16, 16) == b);  // b's slot is free again
    manager.FreeOnStack(b);
    manager.FreeOnStack(a);
    manager.DetectMemoryLeak(); // no warning

    // Unfreed allocation is reported, ClearOnStack drops it.
    CHECK(manager.AllocateOnStack(64, 8) == a);
    manager.DetectMemoryLeak(); // warns: a
    manager.ClearOnStack();
    manager.DetectMemoryLeak(); // no warning

    // Clear resets both allocators.
    manager.AllocateOnPerframe(16, 8);
    manager.AllocateOnStack(16, 8);
    manager.Clear();
    manager.DetectMemoryLeak(); // no warning
    CHECK(manager.AllocateOnPerframe(32, 16) == frameMemory);
    CHECK(manager.AllocateOnStack(32, 8) == a);
    manager.FreeOnStack(a);
}

static void TestMemoryChunkManager()
{
    MemoryChunkManagerConfiguration config;
    config.StackAllocateSize = 1024;
    config.BlockSize = 24;
    config.MaxBlockCountPerChunk = 2;
    config.BlockAlignment = 16;
    MemoryChunkManager manager(config);
    CHECK(manager.GetChunkCount() == 0);

    // The first chunk is created on demand and holds MaxBlockCountPerChunk blocks.
    void* first = manager.Allocate();
    void* second = manager.Allocate();
    CHECK(first && second && first != second);
    CHECK(IsAligned(first, 16) && IsAligned(second, 16));
    CHECK(manager.GetChunkCount() == 1);

    // A full chunk makes the manager create a new one.
    void* third = manager.Allocate();
    void* fourth = manager.Allocate();
    CHECK(third && fourth && third != fourth);
    CHECK(third != first && third != second);
    CHECK(manager.GetChunkCount() == 2);

    // Blocks are writable without touching their neighbours.
    void* blocks[] = {first, second, third, fourth};
    for (size_t i = 0; i < 4; ++i) std::memset(blocks[i], static_cast<int>(0x20 + i), 24);
    for (size_t i = 0; i < 4; ++i) CHECK(static_cast<unsigned char*>(blocks[i])[23] == 0x20 + i);

    // Free finds the owning chunk, and the freed block is reused before a new chunk is made.
    manager.Free(first);
    CHECK(manager.Allocate() == first);
    CHECK(manager.GetChunkCount() == 2);

    // Unknown addresses and nullptr are ignored (an error is logged for the former).
    int notOwned = 0;
    manager.Free(&notOwned);
    manager.Free(nullptr);

    // Freeing a block of the second chunk goes to that chunk.
    manager.Free(fourth);
    CHECK(manager.Allocate() == fourth);
    CHECK(manager.GetChunkCount() == 2);

    // Clear destroys every chunk; new chunks are created again on demand.
    manager.Clear();
    CHECK(manager.GetChunkCount() == 0);
    CHECK(manager.Allocate() != nullptr);
    CHECK(manager.GetChunkCount() == 1);

    // When the stack can't hold another chunk, Allocate returns nullptr.
    MemoryChunkManagerConfiguration smallConfig = config;
    smallConfig.StackAllocateSize = 128; // room for one MemoryChunk object only (x64)
    MemoryChunkManager smallManager(smallConfig);
    CHECK(smallManager.Allocate() && smallManager.Allocate());
    CHECK(smallManager.Allocate() == nullptr);
    CHECK(smallManager.GetChunkCount() == 1);
}

static void TestPoolAllocator()
{
    constexpr size_t BlockCount = 4;
    PoolAllocator pool(24, BlockCount, 16);
    CHECK(pool.GetBlockSize() == 24);
    CHECK(pool.GetBlockCount() == BlockCount);
    CHECK(pool.GetFreeBlockCount() == BlockCount);

    // Every block is distinct, aligned, ascending and at least one stride (32 bytes) apart.
    void* blocks[BlockCount] = {};
    for (size_t i = 0; i < BlockCount; ++i)
    {
        blocks[i] = pool.Allocate(24, 16);
        CHECK(blocks[i] != nullptr);
        CHECK(IsAligned(blocks[i], 16));
        if (i > 0) CHECK(reinterpret_cast<uintptr_t>(blocks[i]) >= reinterpret_cast<uintptr_t>(blocks[i - 1]) + 32);
    }
    CHECK(pool.GetFreeBlockCount() == 0);

    // Blocks are fully writable without touching their neighbours.
    for (size_t i = 0; i < BlockCount; ++i) std::memset(blocks[i], static_cast<int>(0x10 + i), 24);
    for (size_t i = 0; i < BlockCount; ++i)
    {
        CHECK(static_cast<unsigned char*>(blocks[i])[0] == 0x10 + i);
        CHECK(static_cast<unsigned char*>(blocks[i])[23] == 0x10 + i);
    }

    // Exhausted pool returns nullptr; smaller requests and weaker alignments still fit a block.
    CHECK(pool.Allocate(8, 8) == nullptr);

    // Blocks can be freed in any order; the most recently freed block is reused first.
    pool.Free(blocks[1]);
    pool.Free(blocks[3]);
    CHECK(pool.GetFreeBlockCount() == 2);
    CHECK(pool.Allocate(8, 4) == blocks[3]);
    CHECK(pool.Allocate(24, 16) == blocks[1]);
    CHECK(pool.GetFreeBlockCount() == 0);

    // Freeing nullptr is a no-op.
    pool.Free(nullptr);
    CHECK(pool.GetFreeBlockCount() == 0);

    // Clear returns every block, handed out again from the first one.
    pool.Clear();
    CHECK(pool.GetFreeBlockCount() == BlockCount);
    CHECK(pool.Allocate(1, 1) == blocks[0]);

    // Tiny blocks still hold the free-list pointer, and the default alignment is respected.
    PoolAllocator tinyPool(1, 3);
    void* a = tinyPool.Allocate(1, 1);
    void* b = tinyPool.Allocate(1, 1);
    CHECK(a && b && a != b);
    CHECK(IsAligned(a, alignof(std::max_align_t)) && IsAligned(b, alignof(std::max_align_t)));
    CHECK(reinterpret_cast<uintptr_t>(b) - reinterpret_cast<uintptr_t>(a) >= sizeof(void*));

    // Contains only accepts addresses inside the allocator's own memory.
    int notOwned = 0;
    CHECK(pool.Contains(blocks[0]) && pool.Contains(blocks[BlockCount - 1]));
    CHECK(tinyPool.Contains(a) && !pool.Contains(a));
    CHECK(!pool.Contains(&notOwned));
}

// -----------------------------------------------------------------------------
// Input (wx backends are pure state machines, no wx event loop required)
// -----------------------------------------------------------------------------

static void TestWxKeyboardInput()
{
    WxKeyboardInput keyboard;
    CHECK(keyboard.GetKeyState(KeyboardKey::A) == KeyState::None);
    CHECK(keyboard.CheckIsReleased(KeyboardKey::A));

    keyboard.NotifyKeyDown('A');
    CHECK(keyboard.CheckIsHeld(KeyboardKey::A));
    CHECK(keyboard.CheckIsSinglePressed(KeyboardKey::A));
    CHECK(keyboard.GetKeyState(KeyboardKey::A) == KeyState::Pressed);
    CHECK(!keyboard.CheckIsHeld(KeyboardKey::B));

    keyboard.Update(); // next frame: still held, no longer "just" pressed
    CHECK(keyboard.CheckIsHeld(KeyboardKey::A));
    CHECK(!keyboard.CheckIsSinglePressed(KeyboardKey::A));

    keyboard.NotifyKeyUp('A');
    CHECK(!keyboard.CheckIsHeld(KeyboardKey::A));
    CHECK(keyboard.GetKeyState(KeyboardKey::A) == KeyState::Released);

    keyboard.Update(); // Released lasts a single frame
    CHECK(keyboard.GetKeyState(KeyboardKey::A) == KeyState::None);

    // Digits map too, unknown codes are ignored.
    keyboard.NotifyKeyDown('7');
    CHECK(keyboard.CheckIsHeld(KeyboardKey::Seven));
    keyboard.NotifyKeyDown(0x7FFFFF);
    CHECK(!keyboard.CheckIsHeld(KeyboardKey::Unknow));
}

static void TestWxMouseInput()
{
    WxMouseInput mouse;
    CHECK(mouse.GetMouseButtonState(MouseButton::ButtonLeft) == MouseButtonState::None);
    CHECK(NearlyEqual(mouse.GetPositionX(), 0.0f) && NearlyEqual(mouse.GetPositionY(), 0.0f));

    mouse.NotifyButtonDown(MouseButton::ButtonRight);
    mouse.SetPosition(100.0f, 50.0f);
    mouse.SetDelta(3.0f, -4.0f);
    mouse.SetScroll(0.0f, 1.0f);
    CHECK(mouse.CheckIsHeld(MouseButton::ButtonRight));
    CHECK(mouse.CheckIsSinglePressed(MouseButton::ButtonRight));
    CHECK(mouse.GetMouseButtonState(MouseButton::ButtonRight) == MouseButtonState::Pressed);
    CHECK(!mouse.CheckIsHeld(MouseButton::ButtonLeft));

    mouse.Update(); // deltas and scroll are per-frame, position persists
    CHECK(!mouse.CheckIsSinglePressed(MouseButton::ButtonRight));
    CHECK(mouse.CheckIsHeld(MouseButton::ButtonRight));
    CHECK(NearlyEqual(mouse.GetDeltaX(), 0.0f) && NearlyEqual(mouse.GetDeltaY(), 0.0f));
    CHECK(NearlyEqual(mouse.GetScrollY(), 0.0f));
    CHECK(NearlyEqual(mouse.GetPositionX(), 100.0f) && NearlyEqual(mouse.GetPositionY(), 50.0f));

    mouse.NotifyButtonUp(MouseButton::ButtonRight);
    CHECK(mouse.GetMouseButtonState(MouseButton::ButtonRight) == MouseButtonState::Released);
    mouse.Update();
    CHECK(mouse.GetMouseButtonState(MouseButton::ButtonRight) == MouseButtonState::None);

    // ButtonLeft/Right/Middle are aliases of Button1/2/3.
    mouse.NotifyButtonDown(MouseButton::Button3);
    CHECK(mouse.CheckIsHeld(MouseButton::ButtonMiddle));
}

// -----------------------------------------------------------------------------
// Application loop with injected fake window / renderer
// -----------------------------------------------------------------------------

// Observations survive the fakes: Application owns (and deletes) injected objects.
struct ApplicationProbe
{
    std::vector<std::string> Lifecycle;
    WindowConfiguration InitConfig{};
    int SwapCount = 0;
    int EndFrameCount = 0;
    int ConfigCalls = 0;
    RendererConfiguration LastRendererConfig{};
};

class FakeRendererCommand : public BaseRendererCommand
{
public:
    void ClearBuffers(ClearBufferMasks) override { }
    void Draw(RenderMode, unsigned int, unsigned int) override { }
    void DrawIndex(RenderMode, unsigned int, unsigned int) override { }
    void SetViewport(unsigned int, unsigned int, unsigned int, unsigned int) override { }
    void SetAlphaToCoverage(bool) override { }
};

class FakeRendererPlatform : public IRendererPlatform
{
public:
    explicit FakeRendererPlatform(ApplicationProbe* probe)
        : mProbe(probe)
    {
    }

    ~FakeRendererPlatform() override { mProbe->Lifecycle.push_back("renderer-destroyed"); }

    BaseRendererCommand* GetRendererCommand() override { return &mCommand; }
    BaseResourceManager* GetResourceManager() override { return nullptr; }
    BaseFrameBufferManager* GetFrameBufferManager() override { return nullptr; }

    void ApplyConfiguration(const RendererConfiguration& configuration) override
    {
        mProbe->LastRendererConfig = configuration;
        ++mProbe->ConfigCalls;
    }

    void ApplyRenderStates(const DepthOptions&, const StencilOptions&, const BlendOptions&, const CullFaceOptions&) override { }
    ShaderSources GetDefaultShaderSources(DefaultShaderType) const override { return {}; }
    Unique<ISoftShadowStrategy> CreateSoftShadowStrategy(SoftShadowSpec) const override { return nullptr; }

private:
    ApplicationProbe* mProbe;
    FakeRendererCommand mCommand;
};

class FakeWindow : public IWindow
{
public:
    explicit FakeWindow(ApplicationProbe* probe)
        : mProbe(probe)
    {
    }

    ~FakeWindow() override { mProbe->Lifecycle.push_back("window-destroyed"); }

    void Init(const WindowConfiguration& config) override
    {
        mProbe->InitConfig = config;
        mProbe->Lifecycle.push_back("window-init");
    }

    // Frame 1 emits one of every raw window event; frame 2 presses a key through the polling path.
    void PollEvents() override
    {
        ++mFrame;
        if (mFrame == 1)
        {
            if (mResize) mResize({800, 600});
            if (mKeyboard) mKeyboard({WindowKeyboardKey::A, WindowKeyboardKeyState::Pressed});
            if (mMouseButton) mMouseButton({WindowMouseButton::Button2, WindowMouseButtonState::Released});
            if (mScroll) mScroll({1.5, -2.0});
            if (mMouseMove) mMouseMove({10.0, 20.0});
        }
        else if (mFrame == 2)
        {
            mKeyboardInput.NotifyKeyDown('W');
        }
    }

    void SwapBuffers() override { ++mProbe->SwapCount; }
    bool CheckShouldClose() override { return mClosed; }

    void Close() override
    {
        mClosed = true;
        mProbe->Lifecycle.push_back("window-close");
    }

    void OnMouseMoveEventCallback(std::function<void(const WindowMouseMoveEventContext&)> callback) override { mMouseMove = callback; }
    void OnMouseButtonEventCallback(std::function<void(const WindowMouseButtonEventContext&)> callback) override { mMouseButton = callback; }
    void OnKeyboardEventCallback(std::function<void(const WindowKeyboardKeyEventContext&)> callback) override { mKeyboard = callback; }
    void OnMouseSrollEventCallback(std::function<void(const WindowMouseScrollEventContext&)> callback) override { mScroll = callback; }
    void OnWindowReiszeEventCallback(std::function<void(const WindowSizeEventContext&)> callback) override { mResize = callback; }

    InputState GetInput() const override
    {
        return {const_cast<WxKeyboardInput*>(&mKeyboardInput), const_cast<WxMouseInput*>(&mMouseInput)};
    }

    // Deterministic clock: every query advances 50 ms, so the FPS limiter never sleeps.
    float GetCurrentSeconds() override
    {
        mClock += 0.05f;
        return mClock;
    }

    void Accept(IWindowVisitor*) override { }

    void EndFrame() override
    {
        ++mProbe->EndFrameCount;
        mKeyboardInput.Update();
        mMouseInput.Update();
    }

private:
    ApplicationProbe* mProbe;
    int mFrame = 0;
    bool mClosed = false;
    float mClock = 0.0f;
    WxKeyboardInput mKeyboardInput;
    WxMouseInput mMouseInput;

    std::function<void(const WindowMouseMoveEventContext&)> mMouseMove;
    std::function<void(const WindowMouseButtonEventContext&)> mMouseButton;
    std::function<void(const WindowKeyboardKeyEventContext&)> mKeyboard;
    std::function<void(const WindowMouseScrollEventContext&)> mScroll;
    std::function<void(const WindowSizeEventContext&)> mResize;
};

class TestApplication : public Application
{
public:
    TestApplication(ApplicationConfiguration& config, ApplicationProbe* probe)
        : Application(config)
        , mProbe(probe)
    {
    }

    int InitCalls = 0;
    int LoopFrames = 0;
    int ShutdownCalls = 0;
    std::vector<std::string> Events;
    bool SawPolledKey = false;
    bool SawJustPressed = false;
    bool RendererAvailable = false;
    float FirstDeltaTime = -1.0f;
    float FirstFixedRemainder = -1.0f;

    void OnInitClient() override
    {
        ++InitCalls;
        // Engine test: the client API doesn't expose the RendererSystem, look it up in the SystemManager.
        RendererSystem* renderer = ECS::SystemManager::GetInstance().GetSystem<RendererSystem>();
        RendererAvailable = renderer != nullptr && renderer->GetRendererCommand() != nullptr;

        auto* dispatcher = GetEventDispatcher();
        dispatcher->AddEventListener<WindowResizeEventContext>([this](const WindowResizeEventContext& e)
        {
            Events.push_back("resize " + std::to_string(e.GetWidth()) + "x" + std::to_string(e.GetHeight()));
            return false;
        });
        dispatcher->AddEventListener<KeyBoardKeyEventContext>([this](const KeyBoardKeyEventContext& e)
        {
            bool ok = e.GetKey() == KeyboardKey::A && e.GetState() == KeyboardKeyState::Pressed;
            Events.push_back(ok ? "key A pressed" : "key unexpected");
            return false;
        });
        dispatcher->AddEventListener<MouseButtonEventContext>([this](const MouseButtonEventContext& e)
        {
            bool ok = e.GetButton() == MouseButton::ButtonRight && e.GetButtonState() == MouseButtonState::Released;
            Events.push_back(ok ? "mouse right released" : "mouse unexpected");
            return false;
        });
        dispatcher->AddEventListener<MouseScrollEventContext>([this](const MouseScrollEventContext& e)
        {
            Events.push_back("scroll " + std::to_string(e.GetDeltaX()) + " " + std::to_string(e.GetDeltaY()));
            return false;
        });
    }

    void OnLoopClient() override
    {
        ++LoopFrames;
        if (LoopFrames == 1) FirstDeltaTime = GetTime()->GetDeltaTime();
        if (LoopFrames == 1) FirstFixedRemainder = GetTime()->GetFixedRemainder();

        const InputState& input = GetInput();
        if (input.KeyboardInput && input.KeyboardInput->CheckIsHeld(KeyboardKey::W))
        {
            SawPolledKey = true;
            if (LoopFrames == 2) SawJustPressed = input.KeyboardInput->CheckIsSinglePressed(KeyboardKey::W);
        }

        if (LoopFrames == 3) RequestClose();
    }

    void OnShutdownClient() override
    {
        ++ShutdownCalls;
        mProbe->Lifecycle.push_back("client-shutdown");
    }

private:
    ApplicationProbe* mProbe;
};

static ApplicationConfiguration MakeInjectedConfiguration(ApplicationProbe* probe)
{
    ApplicationConfiguration config{320, 240, "Core Test"};
    config.MaxFPS = 60;
    config.WindowPlatformSpec = WindowPlatformSpec::Injection;
    config.InjectedWindow = new FakeWindow(probe);
    config.RenderAPI = RenderAPI::Injection;
    config.InjectedRendererPlatform = new FakeRendererPlatform(probe);
    return config;
}

static void TestWxInputTapWithinOneFrame()
{
    // A key pressed and released within one frame (fast tap or low FPS) still counts as "just pressed".
    WxKeyboardInput keyboard;
    keyboard.NotifyKeyDown('2');
    keyboard.NotifyKeyUp('2');
    CHECK(keyboard.CheckIsSinglePressed(KeyboardKey::Two));
    CHECK(!keyboard.CheckIsHeld(KeyboardKey::Two));
    CHECK(keyboard.GetKeyState(KeyboardKey::Two) == KeyState::Released);
    keyboard.Update(); // only for one frame
    CHECK(!keyboard.CheckIsSinglePressed(KeyboardKey::Two));
    CHECK(keyboard.GetKeyState(KeyboardKey::Two) == KeyState::None);

    // OS auto-repeat sends more key-downs while held: not a new press.
    keyboard.NotifyKeyDown('2');
    CHECK(keyboard.CheckIsSinglePressed(KeyboardKey::Two));
    keyboard.Update();
    keyboard.NotifyKeyDown('2');
    CHECK(!keyboard.CheckIsSinglePressed(KeyboardKey::Two) && keyboard.CheckIsHeld(KeyboardKey::Two));
    // Released and pressed again within one frame: a new press.
    keyboard.NotifyKeyUp('2');
    keyboard.NotifyKeyDown('2');
    CHECK(keyboard.CheckIsSinglePressed(KeyboardKey::Two) && keyboard.CheckIsHeld(KeyboardKey::Two));
    keyboard.Update();
    CHECK(!keyboard.CheckIsSinglePressed(KeyboardKey::Two));
    CHECK(!keyboard.CheckIsSinglePressed(KeyboardKey::Three));

    WxMouseInput mouse;
    mouse.NotifyButtonDown(MouseButton::ButtonLeft);
    mouse.NotifyButtonUp(MouseButton::ButtonLeft);
    CHECK(mouse.CheckIsSinglePressed(MouseButton::ButtonLeft));
    CHECK(!mouse.CheckIsHeld(MouseButton::ButtonLeft));
    CHECK(mouse.GetMouseButtonState(MouseButton::ButtonLeft) == MouseButtonState::Released);
    mouse.Update();
    CHECK(!mouse.CheckIsSinglePressed(MouseButton::ButtonLeft));
    mouse.NotifyButtonDown(MouseButton::ButtonLeft);
    mouse.Update();
    mouse.NotifyButtonDown(MouseButton::ButtonLeft); // repeated event while held
    CHECK(!mouse.CheckIsSinglePressed(MouseButton::ButtonLeft));
    CHECK(!mouse.CheckIsSinglePressed(MouseButton::ButtonRight));
}

static void TestApplicationLoop()
{
    ApplicationProbe probe;
    ApplicationConfiguration config = MakeInjectedConfiguration(&probe);
    TestApplication app(config, &probe);
    app.Run();

    // Window received the configured size/title.
    CHECK(probe.InitConfig.Width == 320 && probe.InitConfig.Height == 240);
    CHECK(probe.InitConfig.Title == "Core Test");

    // Loop ran exactly until RequestClose(), with one EndFrame/SwapBuffers per completed frame.
    CHECK(app.InitCalls == 1);
    CHECK(app.LoopFrames == 3);
    CHECK(app.ShutdownCalls == 1);
    CHECK(probe.EndFrameCount == 3);
    CHECK(probe.SwapCount == 3);
    CHECK(app.RendererAvailable);

    // Delta time comes from the window clock (one 50 ms tick per BeginLoop; 50 ms > 1/60 s, so no wait): Update gets
    // the frame's real time, the 0.02 s fixed steps take 40 ms of it and the 10 ms left is GetFixedRemainder.
    CHECK(NearlyEqual(app.FirstDeltaTime, 0.05f, 1e-3f));
    CHECK(NearlyEqual(app.FirstFixedRemainder, 0.01f, 1e-3f));

    // Raw window events are translated into engine events, in emission order.
    std::vector<std::string> expected = {"resize 800x600", "key A pressed", "mouse right released",
                                         "scroll " + std::to_string(1.5) + " " + std::to_string(-2.0)};
    CHECK(app.Events == expected);

    // Polled input flows through GetInput(), and EndFrame advances the state machine.
    CHECK(app.SawPolledKey);
    CHECK(app.SawJustPressed);

    // Initial viewport = window size; resize events update the renderer viewport.
    CHECK(probe.ConfigCalls >= 2);
    CHECK(probe.LastRendererConfig.ViewPortOptions.Width == 800);
    CHECK(probe.LastRendererConfig.ViewPortOptions.Height == 600);

    // Shutdown order: client hook, renderer released before the window is closed, then window freed.
    std::vector<std::string> lifecycle = {"window-init", "client-shutdown", "renderer-destroyed", "window-close", "window-destroyed"};
    CHECK(probe.Lifecycle == lifecycle);
}

static void TestApplicationRejectsInvalidConfiguration()
{
    ApplicationProbe probe;

    ApplicationConfiguration zeroSize{0, 240, "Invalid"};
    zeroSize.WindowPlatformSpec = WindowPlatformSpec::Injection;
    zeroSize.RenderAPI = RenderAPI::Injection;
    TestApplication zeroSizeApp(zeroSize, &probe);
    CHECK_THROWS(std::invalid_argument, zeroSizeApp.Run());

    ApplicationConfiguration noTitle{320, 240, nullptr};
    noTitle.WindowPlatformSpec = WindowPlatformSpec::Injection;
    noTitle.RenderAPI = RenderAPI::Injection;
    TestApplication noTitleApp(noTitle, &probe);
    CHECK_THROWS(std::invalid_argument, noTitleApp.Run());

    ApplicationConfiguration zeroFps{320, 240, "Invalid"};
    zeroFps.MaxFPS = 0;
    zeroFps.WindowPlatformSpec = WindowPlatformSpec::Injection;
    zeroFps.RenderAPI = RenderAPI::Injection;
    TestApplication zeroFpsApp(zeroFps, &probe);
    CHECK_THROWS(std::invalid_argument, zeroFpsApp.Run());

    ApplicationConfiguration zeroFixedStep{320, 240, "Invalid"};
    zeroFixedStep.FixedDeltaTime = 0.f;
    zeroFixedStep.WindowPlatformSpec = WindowPlatformSpec::Injection;
    zeroFixedStep.RenderAPI = RenderAPI::Injection;
    TestApplication zeroFixedStepApp(zeroFixedStep, &probe);
    CHECK_THROWS(std::invalid_argument, zeroFixedStepApp.Run());

    // Validation happens before any client hook or window work.
    CHECK(zeroSizeApp.InitCalls == 0 && noTitleApp.InitCalls == 0 && zeroFpsApp.InitCalls == 0 && zeroFixedStepApp.InitCalls == 0);
    CHECK(probe.Lifecycle.empty());
}

// -----------------------------------------------------------------------------
// Scene nodes
// -----------------------------------------------------------------------------

static bool Vec3Near(const glm::vec3& a, const glm::vec3& b, float epsilon = 1e-4f)
{
    return glm::length(a - b) <= epsilon;
}

// The id of a destroyed entity comes back for another one: the actors kept from before must not reach it.
static void TestActorOfDestroyedEntity()
{
    ECS::Shutdown(); // No other id waits to be used again
    ECS::Actor destroyed = ECS::CreateActor();
    destroyed.AddComponent<TransformComponent>();
    ECS::Actor copy = destroyed;
    ECS::DestroyActor(destroyed);
    CHECK(!copy.IsValid());

    ECS::Actor newer = ECS::CreateActor();
    newer.AddComponent<TransformComponent>()->SetPosition({7, 7, 7});
    CHECK(newer.GetID() == copy.GetID()); // The id is used again
    CHECK(newer.IsValid() && !copy.IsValid());
    CHECK(copy != newer && ECS::GetActor(newer.GetID()) == newer);

    CHECK(copy.GetComponent<TransformComponent>() == nullptr);
    CHECK(!copy.HasComponent<TransformComponent>() && !copy.IsComponentEnabled<TransformComponent>());
    copy.DisableComponent<TransformComponent>();
    CHECK(newer.IsComponentEnabled<TransformComponent>());
    copy.RemoveComponent<TransformComponent>();
    CHECK(newer.HasComponent<TransformComponent>());
    copy.Destroy();
    CHECK(newer.IsValid());

    // Nor after everything was cleared and the ids start from 0 again.
    ECS::Shutdown();
    const ECS::Actor first = ECS::CreateActor();
    CHECK(first.GetID() == newer.GetID() && first.IsValid() && !newer.IsValid());
    ECS::Shutdown();
}

static void TestNodeHierarchy()
{
    ECS::EntityManager& entities = ECS::EntityManager::GetInstance();
    {
        Unique<Node> root = Node::Create("Root");
        Node* body = root->CreateChild("Body");
        Node* armLeft = body->CreateChild("ArmLeft");
        Node* armRight = body->CreateChild("ArmRight");
        Node* hand = armLeft->CreateChild("Hand");

        CHECK(root->IsRoot() && !body->IsRoot());
        CHECK(body->GetParent() == root.get() && armLeft->GetParent() == body);
        CHECK(hand->GetRoot() == root.get());
        CHECK(body->GetChildCount() == 2 && body->GetChild(0) == armLeft && body->GetChild(1) == armRight);
        CHECK(body->GetChild(2) == nullptr);
        CHECK(root->FindChild("Hand") == nullptr);
        CHECK(root->FindChild("Hand", true) == hand);
        CHECK(root->IsAncestorOf(hand) && body->IsAncestorOf(hand) && !hand->IsAncestorOf(body) && !body->IsAncestorOf(body));
        CHECK(Node::FromEntity(armRight->GetEntityID()) == armRight);
        CHECK(entities.GetAliveCount() == 5);

        // The id of a destroyed node comes back for another one, but not with the same generation.
        const ECS::EntityID oldID = root->CreateChild("Old")->GetEntityID();
        const uint32_t oldGeneration = entities.GetGeneration(oldID);
        root->DestroyChild(root->FindChild("Old"));
        const Node* reused = root->CreateChild("New");
        CHECK(reused->GetEntityID() == oldID && entities.GetGeneration(oldID) != oldGeneration);
        root->DestroyChild(root->FindChild("New"));

        // Pre-order traversal in child order.
        std::vector<std::string> order;
        root->Traverse([&order](Node& node) { order.push_back(node.GetName()); });
        CHECK((order == std::vector<std::string>{"Root", "Body", "ArmLeft", "Hand", "ArmRight"}));

        // Cycles, null parent and moving a root are refused.
        CHECK(!body->SetParent(hand));
        CHECK(!body->SetParent(body));
        CHECK(!body->SetParent(nullptr));
        CHECK(!root->SetParent(body));
        CHECK(hand->GetParent() == armLeft && body->GetParent() == root.get());

        // Re-parenting moves the whole subtree.
        CHECK(armLeft->SetParent(armRight));
        CHECK(body->GetChildCount() == 1 && armRight->GetChild(0) == armLeft && hand->GetRoot() == root.get());

        // Detach / AddChild hand the ownership back and forth.
        Unique<Node> detached = armRight->Detach();
        CHECK(detached.get() == armRight && armRight->IsRoot() && body->GetChildCount() == 0);
        CHECK(root->Detach() == nullptr);
        CHECK(root->AddChild(std::move(detached)) == armRight && armRight->GetParent() == root.get());

        // Destroying a node destroys its subtree.
        const ECS::EntityID armLeftID = armLeft->GetEntityID();
        const ECS::EntityID handID = hand->GetEntityID();
        root->DestroyChild(armRight);
        CHECK(!entities.IsAlive(armLeftID) && !entities.IsAlive(handID));
        CHECK(root->GetChildCount() == 1 && entities.GetAliveCount() == 2);
    }
    // The root released its whole tree.
    CHECK(entities.GetAliveCount() == 0);
    ECS::Shutdown();
}

static void TestNodeTransform()
{
    const float halfPi = glm::half_pi<float>();
    {
        Unique<Node> root = Node::Create("Root");
        Node* body = root->CreateChild("Body");
        Node* arm = body->CreateChild("Arm");
        TransformComponent* bodyTransform = body->AddComponent<TransformComponent>(glm::vec3(5.f, 0.f, 0.f));
        TransformComponent* armTransform = arm->AddComponent<TransformComponent>(glm::vec3(1.f, 0.f, 0.f));

        // The child follows the parent's position, rotation and scale.
        CHECK(Vec3Near(armTransform->GetPosition(), {1.f, 0.f, 0.f}));
        CHECK(Vec3Near(armTransform->GetWorldPosition(), {6.f, 0.f, 0.f}));

        bodyTransform->SetRotationEuler({0.f, halfPi, 0.f});
        CHECK(Vec3Near(armTransform->GetWorldPosition(), {5.f, 0.f, -1.f}));
        CHECK(Vec3Near(armTransform->GetForward(), {-1.f, 0.f, 0.f}));

        bodyTransform->SetRotation(glm::quat(1.f, 0.f, 0.f, 0.f));
        bodyTransform->SetScale(2.f);
        CHECK(Vec3Near(armTransform->GetWorldPosition(), {7.f, 0.f, 0.f}));
        bodyTransform->SetScale(1.f);

        // World setters write the local values that give the world ones.
        armTransform->SetWorldPosition({0.f, 3.f, 0.f});
        CHECK(Vec3Near(armTransform->GetPosition(), {-5.f, 3.f, 0.f}));
        armTransform->SetPosition({1.f, 0.f, 0.f});

        // A node without a TransformComponent in between acts as identity.
        Node* group = root->CreateChild("Group");
        CHECK(arm->SetParent(group, false));
        CHECK(Vec3Near(armTransform->GetWorldPosition(), {1.f, 0.f, 0.f}));
        Node* inner = group->CreateChild("Inner");
        CHECK(arm->SetParent(inner, false));
        group->AddComponent<TransformComponent>(glm::vec3(0.f, 10.f, 0.f));
        CHECK(Vec3Near(armTransform->GetWorldPosition(), {1.f, 10.f, 0.f}));

        // keepWorldTransform keeps the world position, otherwise the local one is kept.
        bodyTransform->SetRotationEuler({0.f, halfPi, 0.f});
        CHECK(arm->SetParent(body, true));
        CHECK(Vec3Near(armTransform->GetWorldPosition(), {1.f, 10.f, 0.f}));
        CHECK(Vec3Near(armTransform->GetForward(), {0.f, 0.f, -1.f}));
        CHECK(arm->SetParent(group, false));
        CHECK(Vec3Near(armTransform->GetWorldPosition(), armTransform->GetPosition() + glm::vec3(0.f, 10.f, 0.f)));

        // A disabled parent transform is skipped, and the cache notices it.
        group->GetComponent<TransformComponent>()->Disable();
        CHECK(Vec3Near(armTransform->GetWorldPosition(), armTransform->GetPosition()));

        // The world matrix holds the scale and the normal matrix follows it.
        bodyTransform->SetRotation(glm::quat(1.f, 0.f, 0.f, 0.f));
        bodyTransform->SetScale({2.f, 1.f, 1.f});
        CHECK(arm->SetParent(body, false));
        armTransform->SetPosition({1.f, 0.f, 0.f});
        armTransform->SetRotation(glm::quat(1.f, 0.f, 0.f, 0.f)); // Turned by the keepWorldTransform above
        const glm::mat4& model = armTransform->GetModelMatrix();
        CHECK(Vec3Near(glm::vec3(model[3]), {7.f, 0.f, 0.f}));
        CHECK(NearlyEqual(glm::length(glm::vec3(model[0])), 2.f));

        // SetWorldMatrix decomposes back to the same world matrix.
        const glm::mat4 world = armTransform->GetModelMatrix();
        Unique<Node> detached = arm->Detach(true);
        CHECK(Vec3Near(armTransform->GetPosition(), {7.f, 0.f, 0.f}));
        CHECK(Vec3Near(armTransform->GetScale(), {2.f, 1.f, 1.f}));
        CHECK(Vec3Near(glm::vec3(armTransform->GetModelMatrix()[0]), glm::vec3(world[0])));
    }
    ECS::Shutdown();
}

// keepWorldTransform also holds for a node without a TransformComponent: what is below it stays where it is.
static void TestReparentWithoutTransform()
{
    {
        const Unique<Node> root = Node::Create("Root");
        Node* target = root->CreateChild("Target");
        target->AddComponent<TransformComponent>(glm::vec3(10.f, 0.f, 0.f));
        Node* group = root->CreateChild("Group");
        Node* inner = group->CreateChild("Inner"); // Neither has a transform
        TransformComponent* child =
            inner->CreateChild("Child")->AddComponent<TransformComponent>(glm::vec3(1.f, 0.f, 0.f));
        TransformComponent* sibling =
            group->CreateChild("Sibling")->AddComponent<TransformComponent>(glm::vec3(0.f, 2.f, 0.f));
        const auto isInPlace = [&] {
            return Vec3Near(child->GetWorldPosition(), {1.f, 0.f, 0.f}) &&
                Vec3Near(sibling->GetWorldPosition(), {0.f, 2.f, 0.f});
        };

        CHECK(group->SetParent(target, true));
        CHECK(isInPlace());
        Unique<Node> detached = group->Detach(true);
        CHECK(isInPlace());
        CHECK(target->AddChild(std::move(detached), true) == group);
        CHECK(isInPlace());
    }
    ECS::Shutdown();
}

// A scale of 0 makes a matrix without an inverse: nothing may turn into NaN.
static void TestTransformZeroScale()
{
    const auto isFinite = [](const glm::vec3& v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    };
    {
        const Unique<Node> root = Node::Create("Root");
        Node* flat = root->CreateChild("Flat");
        TransformComponent* flatTransform = flat->AddComponent<TransformComponent>();
        flatTransform->SetScale({1.f, 0.f, 1.f});

        // The flattened surface still has its normal, of length 1 (the lit shaders take a tiny one for "no normals").
        CHECK(Vec3Near(flatTransform->GetNormalMatrix() * glm::vec3(0.f, 1.f, 0.f), {0.f, 1.f, 0.f}));
        flatTransform->SetScale({0.001f, 0.f, 0.001f});
        CHECK(Vec3Near(flatTransform->GetNormalMatrix() * glm::vec3(0.f, 1.f, 0.f), {0.f, 1.f, 0.f}));
        flatTransform->SetScale(glm::vec3(0.f));
        CHECK(isFinite(flatTransform->GetNormalMatrix() * glm::vec3(0.f, 1.f, 0.f)));
        flatTransform->SetScale({1.f, 0.f, 1.f});

        // No local values give a wanted world position under a flattened parent: they stay as they are.
        Node* child = root->CreateChild("Child");
        TransformComponent* childTransform = child->AddComponent<TransformComponent>(glm::vec3(2.f, 3.f, 4.f));
        CHECK(child->SetParent(flat, true));
        CHECK(Vec3Near(childTransform->GetPosition(), {2.f, 3.f, 4.f}));
        CHECK(Vec3Near(childTransform->GetScale(), glm::vec3(1.f)));
        childTransform->SetWorldPosition({9.f, 9.f, 9.f});
        CHECK(Vec3Near(childTransform->GetPosition(), {2.f, 3.f, 4.f}));

        // The same under a turned node of a flattened parent: the determinant is only nearly 0 there.
        childTransform->SetRotationEuler({0.3f, 0.5f, 0.7f});
        childTransform->SetScale({1.f, 2.f, 3.f});
        Node* grandchild = child->CreateChild("Grandchild");
        TransformComponent* grandTransform = grandchild->AddComponent<TransformComponent>(glm::vec3(1.f, 0.f, 0.f));
        grandTransform->SetWorldPosition({9.f, 9.f, 9.f});
        CHECK(Vec3Near(grandTransform->GetPosition(), {1.f, 0.f, 0.f}));

        flatTransform->SetScale(1.f);
        CHECK(isFinite(childTransform->GetWorldPosition()) && isFinite(grandTransform->GetWorldPosition()));
        CHECK(Vec3Near(childTransform->GetWorldPosition(), {2.f, 3.f, 4.f}));

        // A zero axis gives no rotation.
        const glm::quat rotation = childTransform->GetRotation();
        childTransform->Rotate(1.f, glm::vec3(0.f));
        CHECK(Vec3Near(childTransform->GetRotation() * glm::vec3(1.f, 0.f, 0.f), rotation * glm::vec3(1.f, 0.f, 0.f)));
    }
    ECS::Shutdown();
}

// Lights shine and cameras look along the axes of the model matrix, as the meshes beside them are drawn: also under a
// parent with a mirroring or non-uniform scale.
// The Euler angles written are read back, also where the quaternion alone gives others (a yaw beyond 90 degrees).
static void TestTransformRotationEuler()
{
    TransformComponent transform;
    const auto shows = [&transform](const glm::vec3& degrees) {
        const glm::vec3 difference = glm::degrees(transform.GetRotationEuler()) - degrees;
        return glm::all(glm::lessThan(glm::abs(difference), glm::vec3(0.01f)));
    };
    for (const glm::vec3& degrees : {
             glm::vec3(0.f, 120.f, 0.f),
             glm::vec3(0.f, 270.f, 0.f),
             glm::vec3(0.f, 360.f, 0.f),
             glm::vec3(-200.f, 95.f, 450.f),
         })
    {
        transform.SetRotationEuler(glm::radians(degrees));
        CHECK(shows(degrees));
    }

    // A rotation set another way reads as the angles nearest to the last written ones
    transform.SetRotationEuler(glm::radians(glm::vec3(0.f, 120.f, 0.f)));
    transform.SetRotation(glm::angleAxis(glm::radians(130.f), glm::vec3(0.f, 1.f, 0.f)));
    CHECK(shows({0.f, 130.f, 0.f}));
    // and going back to the written rotation gives the written angles again
    transform.SetRotationEuler(glm::radians(glm::vec3(0.f, 270.f, 0.f)));
    const glm::quat written = transform.GetRotation();
    transform.SetRotation(glm::angleAxis(glm::radians(10.f), glm::vec3(1.f, 0.f, 0.f)));
    transform.SetRotation(written);
    CHECK(shows({0.f, 270.f, 0.f}));
}

// A rotation turned little by little (a gizmo drag, Rotate in a script) adds up in the angles, past half a turn and
// through a yaw of 90 degrees, where x and z turn around one axis.
static void TestTransformRotationEulerFollows()
{
    for (const float tilt : {0.f, 30.f})
    {
        TransformComponent transform;
        const glm::quat tilted = glm::angleAxis(glm::radians(tilt), glm::vec3(1.f, 0.f, 0.f));
        transform.SetRotation(tilted);
        float largestError = 0.f;
        for (int step = 1; step <= 720; ++step)
        {
            const float yaw = static_cast<float>(step);
            transform.SetRotation(glm::angleAxis(glm::radians(yaw), glm::vec3(0.f, 1.f, 0.f)) * tilted);
            const glm::vec3 difference = glm::degrees(transform.GetRotationEuler()) - glm::vec3(tilt, yaw, 0.f);
            largestError =
                std::max({largestError, std::abs(difference.x), std::abs(difference.y), std::abs(difference.z)});
        }
        std::cout << "    tilt " << tilt << ": largest error " << largestError << " degrees\n";
        CHECK(largestError < 0.1f);
    }

    TransformComponent transform;
    for (int step = 0; step < 100; ++step)
    {
        transform.Rotate(glm::radians(-2.f), {0.f, 1.f, 0.f});
    }
    CHECK(std::abs(glm::degrees(transform.GetRotationEuler().y) + 200.f) < 0.1f);
}

static void TestTransformDirections()
{
    const auto axis = [](const TransformComponent& transform, const glm::vec3& local) {
        return glm::normalize(glm::mat3(transform.GetModelMatrix()) * local);
    };
    {
        const Unique<Node> root = Node::Create("Root");
        Node* parent = root->CreateChild("Parent");
        TransformComponent* parentTransform = parent->AddComponent<TransformComponent>();
        TransformComponent* child = parent->CreateChild("Child")->AddComponent<TransformComponent>();

        parentTransform->SetScale({1.f, 1.f, -1.f});
        CHECK(Vec3Near(child->GetForward(), {0.f, 0.f, 1.f}));

        parentTransform->SetScale({4.f, 1.f, 1.f});
        child->SetRotationEuler({0.f, glm::radians(45.f), 0.f});
        CHECK(Vec3Near(child->GetForward(), axis(*child, {0.f, 0.f, -1.f})));
        CHECK(Vec3Near(child->GetRight(), axis(*child, {1.f, 0.f, 0.f})));
        CHECK(Vec3Near(child->GetUp(), axis(*child, {0.f, 1.f, 0.f})));

        // What is set is what is read back.
        const glm::vec3 wanted = glm::normalize(glm::vec3(1.f, 0.f, -1.f));
        child->SetForward(wanted);
        CHECK(Vec3Near(child->GetForward(), wanted));
        CHECK(Vec3Near(child->GetUp(), {0.f, 1.f, 0.f}));

        // A turned, mirrored and stretched parent, and a child with negative scales of its own.
        parentTransform->SetRotationEuler({0.3f, 0.5f, 0.7f});
        parentTransform->SetScale({-2.f, 3.f, 0.5f});
        child->SetPosition({1.f, 2.f, 3.f});
        child->SetScale({1.f, -1.f, -2.f});
        const glm::vec3 target(4.f, -5.f, 6.f);
        child->LookAt(target);
        const glm::vec3 toTarget = glm::normalize(target - child->GetWorldPosition());
        CHECK(Vec3Near(child->GetForward(), toTarget));
        // Up stays in the plane of the forward and the wanted up, on the side of the latter.
        CHECK(NearlyEqual(glm::dot(child->GetUp(), glm::cross(toTarget, glm::vec3(0.f, 1.f, 0.f))), 0.f));
        CHECK(child->GetUp().y > 0.f);

        // A huge parent scale doesn't lose the up.
        parentTransform->SetRotation(glm::quat(1.f, 0.f, 0.f, 0.f));
        parentTransform->SetScale(glm::vec3(1e5f));
        child->SetScale(glm::vec3(1.f));
        child->SetForward({1.f, 0.f, 0.f});
        CHECK(Vec3Near(child->GetForward(), {1.f, 0.f, 0.f}));
        CHECK(Vec3Near(child->GetUp(), {0.f, 1.f, 0.f}));

        // Flattened by a scale of 0, the matrix gives no directions: the rotations do, as before, and a camera still
        // gets a forward and an up that aren't parallel.
        parentTransform->SetScale({1.f, 0.f, 1.f});
        child->SetRotationEuler({glm::radians(45.f), 0.f, 0.f});
        CHECK(Vec3Near(child->GetForward(), child->GetWorldRotation() * glm::vec3(0.f, 0.f, -1.f)));
        CHECK(NearlyEqual(glm::dot(child->GetForward(), child->GetUp()), 0.f));
        child->SetForward(wanted);
        CHECK(Vec3Near(child->GetForward(), wanted));
    }
    ECS::Shutdown();
}

// -----------------------------------------------------------------------------
// Entry point
// -----------------------------------------------------------------------------

struct TestCase
{
    const char* Name;
    void (*Run)();
};

// Records the callbacks of a script in a shared log.
class RecordingScript : public Script
{
public:
    RecordingScript(std::string name, std::vector<std::string>* log)
        : mName(std::move(name))
        , mLog(log)
    {
    }

    int Updates = 0;
    std::function<void(RecordingScript&)> OnUpdateAction;

protected:
    void OnCreate() override { mLog->push_back(mName + " create"); }
    void OnFixedUpdate(float) override { mLog->push_back(mName + " fixed"); }
    void OnUpdate(float) override
    {
        ++Updates;
        mLog->push_back(mName + " update");
        if (OnUpdateAction)
        {
            OnUpdateAction(*this);
        }
    }
    void OnDestroy() override { mLog->push_back(mName + " destroy"); }

private:
    std::string mName;
    std::vector<std::string>* mLog;
};

class OtherScript : public Script
{
};

static void TestScripts()
{
    std::vector<std::string> log;
    ScriptSystem system;

    ECS::Actor actor = ECS::CreateActor();
    RecordingScript* first = ScriptComponent::AddTo<RecordingScript>(actor, "A", &log);
    RecordingScript* second = ScriptComponent::AddTo<RecordingScript>(actor, "B", &log);
    ScriptComponent* scripts = actor.GetComponent<ScriptComponent>();
    CHECK(scripts != nullptr && scripts->GetScriptCount() == 2);
    CHECK(first->GetActor() == actor && scripts->GetScript<RecordingScript>() == first);
    CHECK(scripts->GetScript<OtherScript>() == nullptr);
    CHECK(log.empty()); // OnCreate waits for the first update

    system.OnUpdate(0.1f);
    CHECK((log == std::vector<std::string>{"A create", "A update", "B create", "B update"}));

    // A disabled script is skipped; a disabled ScriptComponent pauses all of its scripts.
    log.clear();
    second->SetEnabled(false);
    system.OnUpdate(0.1f);
    CHECK((log == std::vector<std::string>{"A update"}));
    second->SetEnabled(true);
    scripts->SetEnabled(false);
    system.OnUpdate(0.1f);
    CHECK(first->Updates == 2 && second->Updates == 1);
    scripts->SetEnabled(true);

    // Removing a script while updating: it stops at once and is deleted after the update.
    // A script added while updating starts on the next frame.
    log.clear();
    first->OnUpdateAction = [scripts, &log](RecordingScript& self)
    {
        self.OnUpdateAction = nullptr;
        scripts->RemoveScript(&self);
        scripts->AddScript<RecordingScript>("C", &log);
    };
    system.OnUpdate(0.1f);
    CHECK((log == std::vector<std::string>{"A update", "A destroy", "B update"}));
    CHECK(scripts->GetScriptCount() == 2);
    log.clear();
    system.OnUpdate(0.1f);
    CHECK((log == std::vector<std::string>{"B update", "C create", "C update"}));

    // A script that never ran gets no OnDestroy.
    ECS::Actor idle = ECS::CreateActor();
    ScriptComponent::AddTo<RecordingScript>(idle, "Idle", &log);
    log.clear();
    ECS::DestroyActor(idle);
    CHECK(log.empty());

    // Destroying the actor destroys its scripts.
    ECS::DestroyActor(actor);
    CHECK((log == std::vector<std::string>{"B destroy", "C destroy"}));

    // FixedUpdate runs before Update; OnCreate runs once, on whichever comes first.
    ECS::Actor fixed = ECS::CreateActor();
    ScriptComponent::AddTo<RecordingScript>(fixed, "E", &log);
    log.clear();
    system.OnFixedUpdate(0.02f);
    system.OnFixedUpdate(0.02f);
    system.OnUpdate(0.01f);
    CHECK((log == std::vector<std::string>{"E create", "E fixed", "E fixed", "E update"}));
    ECS::DestroyActor(fixed);

    // The system's OnDestroy (ECS::Shutdown) runs OnDestroy once, while the components still exist.
    ECS::Actor last = ECS::CreateActor();
    ScriptComponent::AddTo<RecordingScript>(last, "D", &log);
    system.OnUpdate(0.1f);
    log.clear();
    system.OnDestroy();
    CHECK((log == std::vector<std::string>{"D destroy"}));
    ECS::Shutdown();
    CHECK((log == std::vector<std::string>{"D destroy"}));
}

// Two systems recording their updates and destruction in a shared log.
template <int TId>
class RecordingSystem : public ECS::ISystem
{
public:
    explicit RecordingSystem(std::vector<std::string>* log)
        : mLog(log)
    {
    }

    void OnFixedUpdate(float) override { mLog->push_back("fixed " + std::to_string(TId)); }
    void OnUpdate(float) override { mLog->push_back("update " + std::to_string(TId)); }
    void OnDestroy() override { mLog->push_back("destroy " + std::to_string(TId)); }

private:
    std::vector<std::string>* mLog;
};

static void TestSystemManagerLifecycle()
{
    ECS::SystemManager& systems = ECS::SystemManager::GetInstance();
    std::vector<std::string> log;

    // Init builds the order: 1 depends on 0, so 0 runs first; Shutdown destroys the dependents first.
    systems.AddSystem<RecordingSystem<1>>(&log);
    systems.AddSystem<RecordingSystem<0>>(&log);
    systems.AddDependency<RecordingSystem<1>, RecordingSystem<0>>();
    CHECK(systems.Init() && !systems.HasDependencyCycle());
    systems.FixedUpdate(0.02f);
    systems.Update(0.1f);
    CHECK((log == std::vector<std::string>{"fixed 0", "fixed 1", "update 0", "update 1"}));

    // A disabled system gets neither.
    log.clear();
    systems.GetSystem<RecordingSystem<0>>()->SetEnabled(false);
    systems.FixedUpdate(0.02f);
    systems.Update(0.1f);
    CHECK((log == std::vector<std::string>{"fixed 1", "update 1"}));
    log.clear();
    systems.Shutdown();
    CHECK((log == std::vector<std::string>{"destroy 1", "destroy 0"}));
    CHECK(systems.GetSystemCount() == 0);

    // A dependency cycle makes Init fail; Shutdown still destroys the systems stuck in it.
    log.clear();
    systems.AddSystem<RecordingSystem<0>>(&log);
    systems.AddSystem<RecordingSystem<1>>(&log);
    systems.AddDependency<RecordingSystem<0>, RecordingSystem<1>>();
    systems.AddDependency<RecordingSystem<1>, RecordingSystem<0>>();
    CHECK(!systems.Init() && systems.HasDependencyCycle());
    systems.FixedUpdate(0.02f);
    systems.Update(0.1f);
    CHECK(log.empty());
    systems.Shutdown();
    CHECK(log.size() == 2 && systems.GetSystemCount() == 0);
}

// -----------------------------------------------------------------------------
// Skybox: cubemap layouts (chain of responsibility) and the scene's skybox
// -----------------------------------------------------------------------------

class FakeCubeMap : public ICubeMap
{
public:
    void Config(const CubeMapConfiguration&) override { }
    void SetCubeMap(const std::string&, IShader*) override { }
    void SetCubeMap(const std::string&, unsigned int, IShader*) override { }
    CubeMapID GetCubeMapId() const override { return 1; }
    bool IsLinear() const override { return false; }
    bool ReadFaces(unsigned int, CubeMapHdrFaces&) const override { return false; }
};

// Records the faces the layout handlers create a cubemap from.
class FakeCubeMapResources : public BaseResourceManager
{
public:
    IVertexBuffer* GetVertexBuffer(VertexBufferID) override { return nullptr; }
    IIndexBuffer* GetIndexBuffer(IndexBufferID) override { return nullptr; }
    IShader* GetShader(ShaderID) override { return nullptr; }
    ITexture* GetTexture(TextureID) override { return nullptr; }
    ICubeMap* GetCubeMap(CubeMapID) override { return nullptr; }
    IUniformBuffer* GetUniformBuffer(UniformBufferID) override { return nullptr; }
    IVertexBuffer* CreateVertexBuffer() override { return nullptr; }
    IIndexBuffer* CreateIndexBuffer() override { return nullptr; }
    IShader* CreateShaderFromSources(const std::string&, const std::string&) override { return nullptr; }
    IShader* CreateShaderFromFiles(const std::string&, const std::string&) override { return nullptr; }
    ITexture* CreateTexture(const std::string&, TextureColorSpace, const TextureConfiguration&) override
    {
        return nullptr;
    }
    ITexture* CreateTextureFromMemory(
        const unsigned char*, unsigned int, TextureColorSpace, const TextureConfiguration&
    ) override
    {
        return nullptr;
    }
    ICubeMap* CreateCubeMap(const CubemapTextureFiles&) override { return nullptr; }
    ICubeMap* CreateCubeMapFromFile(const std::string&) override { return nullptr; }
    IUniformBuffer* CreateUniformBuffer() override { return nullptr; }
    ICubeMap* CreateCubeMapFromHdrFaces(const CubeMapHdrFaces&) override { return nullptr; }
    ICubeMap* CreatePrefilteredCubeMap(ICubeMap&) override { return nullptr; }
    ITexture* CreateFloatTexture(unsigned int, unsigned int, const float*) override { return nullptr; }

    ICubeMap* CreateCubeMapFromFaces(const CubeMapFaceImages& faces) override
    {
        ++CreateCount;
        LastFaces = faces;
        return faces.IsValid() ? &CubeMap : nullptr;
    }

    FakeCubeMap CubeMap;
    CubeMapFaceImages LastFaces;
    int CreateCount = 0;
};

// An RGB image of tiles x tilesY tiles of tileSize pixels, each tile filled with the value TileValue(column, row).
static std::vector<unsigned char> MakeTiledImage(int tilesX, int tilesY, int tileSize)
{
    std::vector<unsigned char> pixels(static_cast<size_t>(tilesX * tileSize * tilesY * tileSize * 3));
    const int width = tilesX * tileSize;
    for (int y = 0; y < tilesY * tileSize; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            unsigned char* pixel = &pixels[static_cast<size_t>((y * width + x) * 3)];
            pixel[0] = static_cast<unsigned char>(10 * (x / tileSize) + (y / tileSize)); // Tile id
            pixel[1] = static_cast<unsigned char>(x % tileSize);                         // Column in the tile
            pixel[2] = static_cast<unsigned char>(y % tileSize);                         // Row in the tile
        }
    }
    return pixels;
}

// Every pixel of the face comes from tile (column, row), at the same place in the tile (or turned by 180 degrees).
static bool FaceIsTile(const CubeMapFaceImages& faces, CubeMapFace face, int column, int row, bool rotate180)
{
    const std::vector<unsigned char>& pixels = faces.GetFace(face);
    const int size = faces.Size;
    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            const unsigned char* pixel = &pixels[static_cast<size_t>((y * size + x) * 3)];
            const int expectedX = rotate180 ? size - 1 - x : x;
            const int expectedY = rotate180 ? size - 1 - y : y;
            if (pixel[0] != 10 * column + row || pixel[1] != expectedX || pixel[2] != expectedY)
            {
                return false;
            }
        }
    }
    return true;
}

static void TestCubeMapLayoutChain()
{
    const Unique<ICubeMapLayoutHandler> chain = CubeMapLayoutChain::CreateDefault();
    FakeCubeMapResources resources;
    const int tile = 8;

    // Horizontal cross (4:3)
    {
        const std::vector<unsigned char> pixels = MakeTiledImage(4, 3, tile);
        const CubeMapSourceImage image{pixels.data(), 4 * tile, 3 * tile, 3};
        CHECK(chain->Handle(image, resources) == &resources.CubeMap);
        const CubeMapFaceImages& faces = resources.LastFaces;
        CHECK(faces.Size == tile && faces.Channels == 3 && faces.IsValid());
        CHECK(FaceIsTile(faces, CubeMapFace::PositiveX, 2, 1, false));
        CHECK(FaceIsTile(faces, CubeMapFace::NegativeX, 0, 1, false));
        CHECK(FaceIsTile(faces, CubeMapFace::PositiveY, 1, 0, false));
        CHECK(FaceIsTile(faces, CubeMapFace::NegativeY, 1, 2, false));
        CHECK(FaceIsTile(faces, CubeMapFace::PositiveZ, 1, 1, false));
        CHECK(FaceIsTile(faces, CubeMapFace::NegativeZ, 3, 1, false));
    }

    // Vertical cross (3:4): the -Z tile at the bottom is upside down
    {
        const std::vector<unsigned char> pixels = MakeTiledImage(3, 4, tile);
        const CubeMapSourceImage image{pixels.data(), 3 * tile, 4 * tile, 3};
        CHECK(chain->Handle(image, resources) == &resources.CubeMap);
        const CubeMapFaceImages& faces = resources.LastFaces;
        CHECK(faces.Size == tile && faces.IsValid());
        CHECK(FaceIsTile(faces, CubeMapFace::PositiveX, 2, 1, false));
        CHECK(FaceIsTile(faces, CubeMapFace::NegativeX, 0, 1, false));
        CHECK(FaceIsTile(faces, CubeMapFace::PositiveY, 1, 0, false));
        CHECK(FaceIsTile(faces, CubeMapFace::NegativeY, 1, 2, false));
        CHECK(FaceIsTile(faces, CubeMapFace::PositiveZ, 1, 1, false));
        CHECK(FaceIsTile(faces, CubeMapFace::NegativeZ, 1, 3, true));
    }

    // Equirectangular panorama (2:1): white sky, black ground
    {
        const int width = 64;
        const int height = 32;
        std::vector<unsigned char> pixels(static_cast<size_t>(width * height), 0);
        for (int y = 0; y < height / 2; ++y)
        {
            std::fill(pixels.begin() + y * width, pixels.begin() + (y + 1) * width, static_cast<unsigned char>(255));
        }
        const CubeMapSourceImage image{pixels.data(), width, height, 1};
        CHECK(chain->Handle(image, resources) == &resources.CubeMap);
        const CubeMapFaceImages& faces = resources.LastFaces;
        CHECK(faces.Size == width / 4 && faces.Channels == 1 && faces.IsValid());
        const std::vector<unsigned char>& top = faces.GetFace(CubeMapFace::PositiveY);
        const std::vector<unsigned char>& bottom = faces.GetFace(CubeMapFace::NegativeY);
        CHECK(std::all_of(top.begin(), top.end(), [](unsigned char value) { return value == 255; }));
        CHECK(std::all_of(bottom.begin(), bottom.end(), [](unsigned char value) { return value == 0; }));
        // A side face: sky in its top row, ground in its bottom row
        const std::vector<unsigned char>& front = faces.GetFace(CubeMapFace::PositiveZ);
        CHECK(front.front() == 255 && front.back() == 0);
    }

    // The face directions follow the cubemap convention: each face center looks down its axis.
    CHECK(Vec3Near(glm::normalize(EquirectangularLayoutHandler::GetFaceDirection(CubeMapFace::PositiveX, 1, 1, 3)), glm::vec3(1, 0, 0)));
    CHECK(Vec3Near(glm::normalize(EquirectangularLayoutHandler::GetFaceDirection(CubeMapFace::NegativeY, 1, 1, 3)), glm::vec3(0, -1, 0)));
    CHECK(Vec3Near(glm::normalize(EquirectangularLayoutHandler::GetFaceDirection(CubeMapFace::NegativeZ, 1, 1, 3)), glm::vec3(0, 0, -1)));

    // No handler for a square image, nor for an empty one: the resource manager isn't asked.
    {
        resources.CreateCount = 0;
        const std::vector<unsigned char> pixels(static_cast<size_t>(16 * 16 * 3), 0);
        CHECK(chain->Handle({pixels.data(), 16, 16, 3}, resources) == nullptr);
        CHECK(chain->Handle({nullptr, 64, 32, 3}, resources) == nullptr);
        CHECK(resources.CreateCount == 0);
    }

    // A single handler doesn't pass a layout it can't handle to anybody.
    {
        HorizontalCrossLayoutHandler alone;
        const std::vector<unsigned char> pixels = MakeTiledImage(3, 4, tile);
        CHECK(alone.Handle({pixels.data(), 3 * tile, 4 * tile, 3}, resources) == nullptr);
        CHECK(alone.GetNext() == nullptr && chain->GetNext() != nullptr);
    }
}

// A sky whose color is its world direction (each component from -1..1 to 0..255).
static void WriteSkyColor(const glm::vec3& worldDirection, unsigned char* rgb)
{
    const glm::vec3 unit = glm::normalize(worldDirection);
    for (int channel = 0; channel < 3; ++channel)
    {
        rgb[channel] = static_cast<unsigned char>(std::clamp(std::floor((unit[channel] + 1.f) * 127.5f + 0.5f), 0.f, 255.f));
    }
}

// The same sky as a panorama and as a horizontal cross gives the same faces: the panorama is in world directions,
// the cross is drawn from inside with Right on the right of Front, and both meet through GetCubeMapDirection (the
// world is right-handed and looks down -Z, cubemap images are left-handed).
static void TestCubeMapLayoutsAgree()
{
    // The convention: Front (+Z face) is ahead (-Z), Right (+X face) on the right (+X), the mirror is its own inverse.
    CHECK(Vec3Near(GetCubeMapDirection(glm::vec3(0, 0, -1)), glm::vec3(0, 0, 1)));
    CHECK(Vec3Near(GetCubeMapDirection(glm::vec3(1, 0, 0)), glm::vec3(1, 0, 0)));
    CHECK(Vec3Near(GetCubeMapDirection(GetCubeMapDirection(glm::vec3(0.2f, -0.5f, 0.7f))), glm::vec3(0.2f, -0.5f, 0.7f)));

    const Unique<ICubeMapLayoutHandler> chain = CubeMapLayoutChain::CreateDefault();
    FakeCubeMapResources resources;
    const int size = 16;

    // Panorama: the center of each pixel at its longitude (0 at +X, towards +Z) and latitude
    const int width = 4 * size;
    const int height = 2 * size;
    std::vector<unsigned char> panorama(static_cast<size_t>(width * height * 3));
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const float longitude = ((static_cast<float>(x) + 0.5f) / static_cast<float>(width) - 0.5f) * glm::two_pi<float>();
            const float latitude = (0.5f - (static_cast<float>(y) + 0.5f) / static_cast<float>(height)) * glm::pi<float>();
            const glm::vec3 direction(std::cos(latitude) * std::cos(longitude), std::sin(latitude), std::cos(latitude) * std::sin(longitude));
            WriteSkyColor(direction, &panorama[static_cast<size_t>((y * width + x) * 3)]);
        }
    }
    CHECK(chain->Handle({panorama.data(), width, height, 3}, resources) == &resources.CubeMap);
    const CubeMapFaceImages fromPanorama = resources.LastFaces;

    // Horizontal cross: each face's tile (as the cross handler reads them) shows the world direction the skybox
    // samples it from
    const int tiles[CUBE_MAP_FACE_COUNT][2] = {{2, 1}, {0, 1}, {1, 0}, {1, 2}, {1, 1}, {3, 1}}; // +X -X +Y -Y +Z -Z
    std::vector<unsigned char> cross(static_cast<size_t>(4 * size * 3 * size * 3), 0);
    for (size_t face = 0; face < CUBE_MAP_FACE_COUNT; ++face)
    {
        for (int row = 0; row < size; ++row)
        {
            for (int column = 0; column < size; ++column)
            {
                const glm::vec3 cubeDirection = EquirectangularLayoutHandler::GetFaceDirection(static_cast<CubeMapFace>(face), column, row, size);
                const int x = tiles[face][0] * size + column;
                const int y = tiles[face][1] * size + row;
                WriteSkyColor(GetCubeMapDirection(cubeDirection), &cross[static_cast<size_t>((y * 4 * size + x) * 3)]);
            }
        }
    }
    CHECK(chain->Handle({cross.data(), 4 * size, 3 * size, 3}, resources) == &resources.CubeMap);
    const CubeMapFaceImages& fromCross = resources.LastFaces;

    // Same faces, up to the bilinear sampling of the panorama (a mirrored face differs by up to 255)
    CHECK(fromPanorama.Size == size && fromCross.Size == size);
    int largestDifference = 0;
    for (size_t face = 0; face < CUBE_MAP_FACE_COUNT; ++face)
    {
        for (size_t index = 0; index < fromCross.Faces[face].size(); ++index)
        {
            largestDifference = std::max(largestDifference, std::abs(static_cast<int>(fromPanorama.Faces[face][index]) - static_cast<int>(fromCross.Faces[face][index])));
        }
    }
    CHECK(largestDifference <= 3);
}

static void TestSceneSkybox()
{
    FakeCubeMap cubeMap;
    {
        Unique<Node> root = Node::Create("Root");
        Node* child = root->CreateChild("Child");
        CHECK(SkyboxComponent::GetSceneSkybox() == nullptr);

        // A child's skybox is kept but isn't the scene's.
        SkyboxComponent* childSkybox = child->AddComponent<SkyboxComponent>(&cubeMap);
        CHECK(SkyboxComponent::GetSceneSkybox() == nullptr);

        // The root's skybox is, once it has a cubemap and while it is enabled.
        SkyboxComponent* rootSkybox = root->AddComponent<SkyboxComponent>();
        CHECK(SkyboxComponent::GetSceneSkybox() == nullptr);
        rootSkybox->CubeMap = &cubeMap;
        CHECK(SkyboxComponent::GetSceneSkybox() == rootSkybox);
        rootSkybox->SetEnabled(false);
        CHECK(SkyboxComponent::GetSceneSkybox() == nullptr);
        root->RemoveComponent<SkyboxComponent>();

        // A detached child becomes a root: its skybox is drawn.
        Unique<Node> detached = child->Detach();
        CHECK(SkyboxComponent::GetSceneSkybox() == childSkybox);

        // An actor that isn't a node never gives the scene's skybox.
        detached.reset();
        ECS::Actor actor = ECS::CreateActor();
        actor.AddComponent<SkyboxComponent>(&cubeMap);
        CHECK(SkyboxComponent::GetSceneSkybox() == nullptr);
    }
    ECS::Shutdown();
}

// A light actor at position (TransformComponent).
template <typename TLight, typename... Args>
static TLight* AddLightAt(const glm::vec3& position, Args&&... args)
{
    ECS::Actor actor = ECS::CreateActor();
    actor.AddComponent<TransformComponent>()->SetPosition(position);
    TLight* light = actor.AddComponent<TLight>(std::forward<Args>(args)...);
    light->CastShadows = true;
    return light;
}

// Shadow slots of LightManager::BuildLightBlock, in component order: the directional lights get an atlas tile per cascade,
// then the spot lights one each, the point lights a cubemap. Every light of the block that casts shadows gets its maps.
static void TestLightBlockShadowSlots()
{
    LightManager& lightManager = LightManager::GetInstance();
    lightManager.Clear();

    AddLightAt<DirectionalLightComponent>(glm::vec3(0.f, 50.f, 0.f));
    const float spotDistances[] = {4.f, 1.f, 3.f, 2.f};
    for (float distance : spotDistances)
    {
        AddLightAt<SpotLightComponent>(glm::vec3(distance, 0.f, 0.f));
    }
    const float pointDistances[] = {5.f, 1.f, 3.f};
    for (float distance : pointDistances)
    {
        AddLightAt<PointLightComponent>(glm::vec3(0.f, 0.f, distance));
    }
    // Lights without CastShadows never get a slot
    AddLightAt<PointLightComponent>(glm::vec3(0.f, 0.f, .5f))->CastShadows = false;

    LightBlockData lightBlock = {};
    ShadowCasterList casters;
    lightManager.BuildLightBlock(lightBlock, casters);

    CHECK(lightBlock.Counts.x == 1 && lightBlock.Counts.y == 4 && lightBlock.Counts.z == 4);
    CHECK(casters.MapCount == 5 && casters.PointMapCount == 3);
    CHECK(lightBlock.Directional[0].Shadow.x == 0.f && lightBlock.Directional[0].Shadow.z == 4.f);
    CHECK(casters.Maps[0].Type == ShadowCasterType::Directional && casters.Maps[0].TileCount == 4);
    for (int index = 0; index < 4; ++index)
    {
        const ShadowCaster& caster = casters.Maps[1 + index];
        CHECK(lightBlock.Spot[index].Shadow.x == static_cast<float>(4 + index));
        CHECK(
            caster.Type == ShadowCasterType::Spot && caster.Slot == 4 + index &&
            NearlyEqual(caster.Position.x, spotDistances[index])
        );
    }
    for (int index = 0; index < 3; ++index)
    {
        const ShadowCaster& caster = casters.PointMaps[index];
        CHECK(lightBlock.Point[index].Shadow.x == static_cast<float>(index));
        CHECK(caster.Type == ShadowCasterType::Point && caster.Slot == index && NearlyEqual(caster.Position.z, pointDistances[index]));
    }
    CHECK(lightBlock.Point[3].Shadow.x == NO_SHADOW_SLOT); // Without CastShadows
    CHECK(NearlyEqual(lightBlock.Point[1].Shadow.y, PointLightComponent().ShadowBias));

    // As many lights as the block holds: each one still has a map of its own
    for (int index = 1; index < MAX_DIRECTIONAL_LIGHTS; ++index)
    {
        AddLightAt<DirectionalLightComponent>(glm::vec3(0.f));
    }
    for (int index = 4; index < MAX_SPOT_LIGHTS; ++index)
    {
        AddLightAt<SpotLightComponent>(glm::vec3(0.f));
    }
    for (int index = 4; index < MAX_POINT_LIGHTS; ++index)
    {
        AddLightAt<PointLightComponent>(glm::vec3(0.f));
    }
    lightManager.BuildLightBlock(lightBlock, casters);
    CHECK(casters.MapCount == MAX_DIRECTIONAL_LIGHTS + MAX_SPOT_LIGHTS && casters.PointMapCount == MAX_POINT_LIGHTS - 1);
    CHECK(lightBlock.Directional[MAX_DIRECTIONAL_LIGHTS - 1].Shadow.x == 12.f);
    CHECK(lightBlock.Spot[MAX_SPOT_LIGHTS - 1].Shadow.x == static_cast<float>(MAX_SHADOW_MAPS - 1));
    CHECK(lightBlock.Point[MAX_POINT_LIGHTS - 1].Shadow.x == static_cast<float>(MAX_POINT_LIGHTS - 2));

    // Shadows off: every light is lit without a shadow
    ShadowSettings settings = lightManager.GetShadowSettings();
    settings.Enabled = false;
    lightManager.SetShadowSettings(settings);
    lightManager.BuildLightBlock(lightBlock, casters);
    CHECK(casters.Empty());
    CHECK(lightBlock.Directional[0].Shadow.x == NO_SHADOW_SLOT && lightBlock.Spot[1].Shadow.x == NO_SHADOW_SLOT && lightBlock.Point[1].Shadow.x == NO_SHADOW_SLOT);

    // The settings are clamped to the supported values
    settings.AtlasSize = 3000;
    settings.PointMapSize = 100000;
    settings.PcfKernelRadius = 9;
    settings.DirectionalDistance = 0.f;
    lightManager.SetShadowSettings(settings);
    CHECK(lightManager.GetShadowSettings().AtlasSize == 2048);
    CHECK(lightManager.GetShadowSettings().PointMapSize == 2048);
    CHECK(lightManager.GetShadowSettings().PcfKernelRadius == 3);
    CHECK(lightManager.GetShadowSettings().DirectionalDistance >= 1.f);

    // The cascade settings are clamped, and one cascade takes one tile
    settings.Enabled = true;
    settings.CascadeCount = 9;
    settings.CascadeSplitLambda = 2.f;
    lightManager.SetShadowSettings(settings);
    CHECK(lightManager.GetShadowSettings().CascadeCount == MAX_SHADOW_CASCADES);
    CHECK(lightManager.GetShadowSettings().CascadeSplitLambda == 1.f);
    settings.CascadeCount = 0;
    lightManager.SetShadowSettings(settings);
    CHECK(lightManager.GetShadowSettings().CascadeCount == 1);
    lightManager.BuildLightBlock(lightBlock, casters);
    CHECK(lightBlock.Directional[1].Shadow.x == 1.f && lightBlock.Directional[1].Shadow.z == 1.f);
    CHECK(lightBlock.Spot[0].Shadow.x == static_cast<float>(MAX_DIRECTIONAL_LIGHTS));

    lightManager.Clear();
    ECS::Shutdown();
}

// The default light stands in only where the scene has no light at all: turning the lights of a scene off leaves it dark.
static void TestDefaultLightOnlyWithoutLights()
{
    LightManager& lightManager = LightManager::GetInstance();
    lightManager.Clear();
    LightBlockData lightBlock = {};
    ShadowCasterList casters;

    lightManager.BuildLightBlock(lightBlock, casters);
    CHECK(lightBlock.Counts.x == 1 && lightBlock.Ambient.w == 1.f);

    {
        const auto check = [&](auto* light) {
            light->SetEnabled(false);
            lightBlock = {};
            lightManager.BuildLightBlock(lightBlock, casters);
            CHECK(lightBlock.Counts.x + lightBlock.Counts.y + lightBlock.Counts.z == 0 && lightBlock.Ambient.w == 0.f);
            ECS::Shutdown();
        };
        check(AddLightAt<DirectionalLightComponent>(glm::vec3(0.f)));
        check(AddLightAt<PointLightComponent>(glm::vec3(0.f)));
        check(AddLightAt<SpotLightComponent>(glm::vec3(0.f)));
    }
}

// A mesh is skipped in a shadow map only when no point of it can be drawn there: checked on random boxes, moved by random
// matrices, against the clip space position of points all over each box.
static void TestShadowCascadeSplits()
{
    const DepthRange range{1.f, 100.f};

    const auto uniform = ComputeCascadeSplits(range, 4, 0.f);
    CHECK(NearlyEqual(uniform[0], 25.75f) && NearlyEqual(uniform[1], 50.5f) && NearlyEqual(uniform[2], 75.25f));
    CHECK(uniform[3] == 100.f);

    const auto logarithmic = ComputeCascadeSplits(range, 4, 1.f);
    CHECK(
        NearlyEqual(logarithmic[0], 3.1623f, 1e-3f) && NearlyEqual(logarithmic[1], 10.f, 1e-3f) &&
        NearlyEqual(logarithmic[2], 31.623f, 1e-2f)
    );
    CHECK(logarithmic[3] == 100.f);

    const auto single = ComputeCascadeSplits(range, 1, .5f);
    CHECK(single[0] == 100.f && single[3] == 100.f);

    // No logarithm without a positive near depth (an orthographic camera can start behind itself)
    const auto fromZero = ComputeCascadeSplits({0.f, 100.f}, 4, 1.f);
    CHECK(NearlyEqual(fromZero[0], 25.f) && NearlyEqual(fromZero[1], 50.f));
}

static void TestShadowSliceSphere()
{
    const DepthRange slice{5.f, 20.f};
    const glm::mat4 projections[] = {
        glm::perspective(glm::radians(60.f), 2.f, .1f, 100.f), glm::ortho(-8.f, 8.f, -4.f, 4.f, .1f, 100.f)};
    const glm::mat4 view = glm::lookAt(glm::vec3(3.f, 4.f, 5.f), glm::vec3(-2.f, 0.f, -7.f), glm::vec3(0.f, 1.f, 0.f));
    const glm::mat4 turned =
        glm::lookAt(glm::vec3(-9.f, 1.f, 2.f), glm::vec3(4.f, -3.f, 6.f), glm::vec3(0.f, 1.f, 0.f));
    for (const glm::mat4& projection : projections)
    {
        const BoundingSphere sphere = GetSliceSphere(view, projection, slice);
        const glm::mat4 toWorld = glm::inverse(projection * view);
        float farthest = 0.f;
        for (const float depth : {slice.Near, slice.Far})
        {
            const glm::vec4 clip = projection * glm::vec4(0.f, 0.f, -depth, 1.f);
            for (const glm::vec2 corner :
                 {glm::vec2(-1.f, -1.f), glm::vec2(1.f, -1.f), glm::vec2(1.f, 1.f), glm::vec2(-1.f, 1.f)})
            {
                const glm::vec4 world = toWorld * glm::vec4(corner, clip.z / clip.w, 1.f);
                farthest = std::max(farthest, glm::length(glm::vec3(world) / world.w - sphere.Center));
            }
        }
        // Holds the whole slice, and no larger than it has to be to do so
        CHECK(farthest <= sphere.Radius * 1.001f);
        CHECK(farthest >= sphere.Radius * .999f);
        CHECK(GetSliceSphere(turned, projection, slice).Radius == sphere.Radius);
    }
}

static void TestShadowCascadeFit()
{
    const glm::vec3 direction = glm::normalize(glm::vec3(1.f, -1.f, 0.f));
    const BoundingSphere sphere{glm::vec3(10.f, 0.f, -5.f), 8.f};
    constexpr unsigned int TileSize = 1024;

    const auto project = [](const glm::mat4& matrix, const glm::vec3& point) {
        return glm::vec3(matrix * glm::vec4(point, 1.f));
    };
    const auto isInside = [](const glm::vec3& clip) {
        return glm::all(glm::lessThanEqual(glm::abs(clip), glm::vec3(1.0001f)));
    };

    const glm::mat4 matrix = FitDirectionalCascade(sphere, direction, TileSize, {});
    for (int axis = 0; axis < 3; ++axis)
    {
        glm::vec3 offset(0.f);
        offset[axis] = sphere.Radius;
        CHECK(isInside(project(matrix, sphere.Center + offset)));
        CHECK(isInside(project(matrix, sphere.Center - offset)));
    }
    // Not much wider than the sphere
    CHECK(!isInside(project(matrix, sphere.Center + glm::vec3(0.f, 0.f, sphere.Radius * 1.1f))));

    // A caster far toward the light is kept, one beside the map doesn't stretch its depth
    const glm::vec3 farCaster = sphere.Center - direction * 200.f;
    const glm::mat4 reaching =
        FitDirectionalCascade(sphere, direction, TileSize, {WorldBox{farCaster, glm::vec3(1.f)}});
    CHECK(isInside(project(reaching, farCaster)));
    const glm::mat4 beside = FitDirectionalCascade(
        sphere, direction, TileSize, {WorldBox{farCaster + glm::vec3(0.f, 0.f, 50.f), glm::vec3(1.f)}}
    );
    CHECK(beside == matrix);

    // Moving the sphere moves the map by whole texels: a point of the world keeps its place inside its texel
    const auto texelPosition = [&](const glm::mat4& lightSpace) {
        return glm::vec2(project(lightSpace, glm::vec3(0.f))) * (TileSize * .5f);
    };
    for (const float step : {.0137f, .41f, 3.3f})
    {
        const BoundingSphere moved{sphere.Center + glm::vec3(step, step * .5f, -step), sphere.Radius};
        const glm::vec2 shift =
            texelPosition(FitDirectionalCascade(moved, direction, TileSize, {})) - texelPosition(matrix);
        CHECK(glm::all(glm::lessThan(glm::abs(shift - glm::round(shift)), glm::vec2(1e-2f))));
    }
}

static void TestShadowDepthRange()
{
    const glm::mat4 view(1.f); // At the origin, looking down -Z
    const auto boxAt = [](float depth) {
        return WorldBox{glm::vec3(0.f, 0.f, -depth), glm::vec3(1.f)};
    };

    const DepthRange range = FitShadowDepthRange(view, {boxAt(20.f), boxAt(50.f)}, .1f, 1000.f);
    CHECK(range.Near <= 19.f && range.Near > 19.f / 1.3f);
    CHECK(range.Far >= 51.f && range.Far < 51.f * 1.3f);

    // The same after a small move
    const DepthRange moved = FitShadowDepthRange(view, {boxAt(20.2f), boxAt(50.2f)}, .1f, 1000.f);
    CHECK(moved.Near == range.Near && moved.Far == range.Far);

    // Within the camera's clip depths
    const DepthRange clipped = FitShadowDepthRange(view, {boxAt(0.f), boxAt(500.f)}, .1f, 100.f);
    CHECK(clipped.Near == .1f && clipped.Far == 100.f);

    // Nothing to fit to: the whole range
    const DepthRange empty = FitShadowDepthRange(view, {}, .1f, 100.f);
    CHECK(empty.Near == .1f && empty.Far == 100.f);
    const DepthRange behind = FitShadowDepthRange(view, {boxAt(-30.f)}, .1f, 100.f);
    CHECK(behind.Near == .1f && behind.Far == 100.f);
}

static void TestViewFrustum()
{
    std::seed_seq seed{7}; // The same boxes on every run
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> unit(-1.f, 1.f);
    const auto randomVector = [&](float scale) { return glm::vec3(unit(random), unit(random), unit(random)) * scale; };

    const glm::mat4 view = glm::lookAt(glm::vec3(1.f, 5.f, 2.f), glm::vec3(0.f), glm::vec3(0.f, 1.f, 0.f));
    const glm::mat4 projections[] = {glm::perspective(glm::radians(90.f), 1.f, .05f, 8.f), glm::ortho(-4.f, 4.f, -4.f, 4.f, 0.f, 12.f)};
    for (const glm::mat4& projection : projections)
    {
        const glm::mat4 lightSpace = projection * view;
        const ViewFrustum frustum(lightSpace);
        int keptCount = 0;
        int skippedCount = 0;
        int wronglySkippedCount = 0;
        for (int index = 0; index < 2000; ++index)
        {
            // Rotated, scaled (also mirrored) and sheared
            glm::mat4 model = glm::translate(glm::mat4(1.f), randomVector(12.f));
            model = glm::rotate(model, unit(random) * 3.f, glm::normalize(randomVector(1.f) + glm::vec3(0.f, 0.f, 1.5f)));
            model = glm::scale(model, randomVector(1.5f));
            model[1] += model[0] * unit(random);
            const glm::vec3 center = randomVector(1.f);
            const glm::vec3 halfSize = glm::abs(randomVector(1.f));

            bool visible = false;
            for (int point = 0; point < 125 && !visible; ++point)
            {
                const glm::vec3 corner = glm::vec3(point % 5, point / 5 % 5, point / 25) * .5f - 1.f;
                const glm::vec4 clip = lightSpace * model * glm::vec4(center + corner * halfSize, 1.f);
                visible = glm::all(glm::lessThanEqual(glm::abs(glm::vec3(clip)), glm::vec3(clip.w)));
            }
            const bool kept = frustum.Intersects(WorldBox::FromMesh(model, center, halfSize));
            keptCount += kept ? 1 : 0;
            skippedCount += kept ? 0 : 1;
            wronglySkippedCount += visible && !kept ? 1 : 0;
        }
        CHECK(wronglySkippedCount == 0);
        CHECK(keptCount > 100 && skippedCount > 1000); // Most of the boxes are away from the light
    }

    // Around the light, but behind it or beyond its range
    const ViewFrustum down(
        glm::perspective(glm::radians(90.f), 1.f, .05f, 8.f) *
        glm::lookAt(glm::vec3(0.f), glm::vec3(0.f, -1.f, 0.f), glm::vec3(0.f, 0.f, 1.f))
    );
    CHECK(down.Intersects({glm::vec3(0.f, -4.f, 0.f), glm::vec3(.5f)}));
    CHECK(!down.Intersects({glm::vec3(0.f, 4.f, 0.f), glm::vec3(.5f)}));
    CHECK(!down.Intersects({glm::vec3(0.f, -9.f, 0.f), glm::vec3(.5f)}));
    CHECK(down.Intersects({glm::vec3(0.f, 4.f, 0.f), glm::vec3(20.f)})); // The light is inside it
}

// The tone mapping is a setting of the scene, the exposure one of the camera: both off by default, and the exposure
// survives a change of projection.
static void TestToneMappingSettings()
{
    LightManager& lightManager = LightManager::GetInstance();
    lightManager.Clear();
    CHECK(lightManager.GetToneMapping() == ToneMappingSpec::None);
    lightManager.SetToneMapping(ToneMappingSpec::Reinhard);
    CHECK(lightManager.GetToneMapping() == ToneMappingSpec::Reinhard);
    lightManager.Clear();
    CHECK(lightManager.GetToneMapping() == ToneMappingSpec::None);

    CameraComponent camera;
    CHECK(camera.GetExposure() == 0.f);
    camera.SetExposure(-1.5f);
    camera.SetOrthographic(4.f, .1f, 10.f);
    camera.SetPerspective(1.f, .1f, 10.f);
    CHECK(camera.GetExposure() == -1.5f);
}

// An environment whose texel toward a cubemap direction has the color radiance returns.
static CubeMapHdrFaces MakeEnvironment(const std::function<glm::vec3(const glm::vec3&)>& radiance)
{
    CubeMapHdrFaces faces;
    faces.Size = 64;
    for (size_t face = 0; face < CUBE_MAP_FACE_COUNT; ++face)
    {
        for (int row = 0; row < faces.Size; ++row)
        {
            for (int column = 0; column < faces.Size; ++column)
            {
                const glm::vec3 color = radiance(
                    glm::normalize(
                        EquirectangularLayoutHandler::GetFaceDirection(
                            static_cast<CubeMapFace>(face), column, row, faces.Size
                        )
                    )
                );
                faces.Faces[face].insert(faces.Faces[face].end(), {color.r, color.g, color.b});
            }
        }
    }
    return faces;
}

static bool AreClose(const glm::vec3& first, const glm::vec3& second, float tolerance)
{
    return glm::all(glm::lessThanEqual(glm::abs(first - second), glm::vec3(tolerance)));
}

static void TestIrradianceSH()
{
    const glm::vec3 directions[] = {
        {1.f, 0.f, 0.f},
        {-1.f, 0.f, 0.f},
        {0.f, 1.f, 0.f},
        {0.f, -1.f, 0.f},
        {0.f, 0.f, 1.f},
        {0.f, 0.f, -1.f},
        glm::normalize(glm::vec3(1.f, 2.f, -3.f))};

    // One color from every direction: a white surface reflects exactly it, whichever way it faces
    const glm::vec3 color(2.f, 0.5f, 0.25f);
    const IrradianceSH uniform = ProjectIrradiance(MakeEnvironment([&](const glm::vec3&) { return color; }));
    for (const glm::vec3& direction : directions)
    {
        CHECK(AreClose(EvaluateIrradiance(uniform, direction), color, 0.001f));
    }

    // A white sky over a black ground: exactly (1 + cos) / 2 of the sky (10.6.2)
    const IrradianceSH sky = ProjectIrradiance(MakeEnvironment([](const glm::vec3& direction) {
        return glm::vec3(direction.y > 0.f ? 1.f : 0.f);
    }));
    for (const glm::vec3& direction : directions)
    {
        CHECK(AreClose(EvaluateIrradiance(sky, direction), glm::vec3(0.5f + 0.5f * direction.y), 0.02f));
    }

    // Light from one side only reaches the surfaces that face it, on every axis (no swapped coefficients)
    for (int axis = 0; axis < 3; ++axis)
    {
        const IrradianceSH side = ProjectIrradiance(MakeEnvironment([axis](const glm::vec3& direction) {
            return glm::vec3(direction[axis] > 0.f ? 1.f : 0.f);
        }));
        glm::vec3 toward(0.f);
        toward[axis] = 1.f;
        CHECK(AreClose(EvaluateIrradiance(side, toward), glm::vec3(1.f), 0.02f));
        CHECK(AreClose(EvaluateIrradiance(side, -toward), glm::vec3(0.f), 0.02f));
    }

    CHECK(AreClose(EvaluateIrradiance(ProjectIrradiance(CubeMapHdrFaces()), {0.f, 1.f, 0.f}), glm::vec3(0.f), 0.f));
}

// The integral of IntegrateBrdf done the slow way, over a regular grid of light directions, with the same
// microfacet BRDF as the PBR shader (GGX, height-correlated Smith, Schlick).
static glm::vec2 IntegrateBrdfByGrid(float cosView, float roughness)
{
    const double alpha2 = std::pow(static_cast<double>(roughness), 4.0);
    const double cosV = cosView;
    const glm::dvec3 view(std::sqrt(1.0 - cosV * cosV), 0.0, cosV);
    constexpr int ThetaSteps = 800;
    constexpr int PhiSteps = 800;
    const double pi = glm::pi<double>();
    const double dTheta = 0.5 * pi / ThetaSteps;
    const double dPhi = 2.0 * pi / PhiSteps;
    glm::dvec2 sum(0.0);
    for (int i = 0; i < ThetaSteps; ++i)
    {
        const double theta = (i + 0.5) * dTheta;
        const double cosL = std::cos(theta);
        for (int j = 0; j < PhiSteps; ++j)
        {
            const double phi = (j + 0.5) * dPhi;
            const glm::dvec3 light(std::sin(theta) * std::cos(phi), std::sin(theta) * std::sin(phi), cosL);
            const glm::dvec3 halfVector = glm::normalize(light + view);
            const double spread = halfVector.z * halfVector.z * (alpha2 - 1.0) + 1.0;
            const double distribution = alpha2 / (pi * spread * spread);
            const double visibility = 0.5 /
                (cosL * std::sqrt(alpha2 + cosV * cosV * (1.0 - alpha2)) +
                 cosV * std::sqrt(alpha2 + cosL * cosL * (1.0 - alpha2)));
            const double grazing = std::pow(1.0 - glm::dot(view, halfVector), 5.0);
            const double weight = distribution * visibility * cosL * std::sin(theta) * dTheta * dPhi;
            sum += weight * glm::dvec2(1.0 - grazing, grazing);
        }
    }
    return glm::vec2(sum);
}

static void TestBrdfLut()
{
    // A mirror seen head on reflects F0: everything goes to the F0 factor
    const glm::vec2 mirror = IntegrateBrdf(1.f, 0.045f, 256);
    CHECK(std::abs(mirror.x - 1.f) < 0.01f && std::abs(mirror.y) < 0.01f);

    const glm::vec2 cases[] = {{0.5f, 0.5f}, {0.9f, 0.3f}, {0.2f, 0.8f}, {0.7f, 1.f}}; // cosView, roughness
    for (const glm::vec2& value : cases)
    {
        const glm::vec2 expected = IntegrateBrdfByGrid(value.x, value.y);
        const glm::vec2 actual = IntegrateBrdf(value.x, value.y, 1024);
        CHECK(std::abs(actual.x - expected.x) < 0.01f);
        CHECK(std::abs(actual.y - expected.y) < 0.01f);
    }

    const std::vector<float> table = CreateBrdfLut(16, 256);
    CHECK(table.size() == 16u * 16u * 2u);
    if (table.size() != 16u * 16u * 2u)
    {
        return;
    }
    // Columns go with cosView, rows with roughness, at the texel centers
    const glm::vec2 texel = IntegrateBrdf((3.f + 0.5f) / 16.f, (10.f + 0.5f) / 16.f, 256);
    CHECK(table[(10 * 16 + 3) * 2] == texel.x && table[(10 * 16 + 3) * 2 + 1] == texel.y);
    // No entry reflects more than it receives
    for (size_t index = 0; index < table.size(); index += 2)
    {
        CHECK(table[index] >= 0.f && table[index + 1] >= 0.f && table[index] + table[index + 1] <= 1.001f);
    }
}

// A panorama in linear light gives the faces of the 8 bit one, without rounding or clamping to 0..1.
static void TestHdrPanoramaFaces()
{
    constexpr int WIDTH = 64;
    constexpr int HEIGHT = 32;
    std::vector<unsigned char> bytes;
    std::vector<float> floats;
    for (int row = 0; row < HEIGHT; ++row)
    {
        for (int column = 0; column < WIDTH; ++column)
        {
            for (const int value : {column * 4, row * 8, (column + row) * 2})
            {
                bytes.push_back(static_cast<unsigned char>(value));
                floats.push_back(static_cast<float>(value) / 16.f); // Up to 15.75
            }
        }
    }

    const EquirectangularLayoutHandler handler;
    FakeCubeMapResources resources;
    CHECK(handler.Handle(CubeMapSourceImage{bytes.data(), WIDTH, HEIGHT, 3}, resources) != nullptr);
    const CubeMapHdrFaces faces = EquirectangularLayoutHandler::CreateHdrFaces(floats.data(), WIDTH, HEIGHT);
    CHECK(faces.IsValid() && faces.Size == 16);
    if (faces.IsValid() && faces.Size == resources.LastFaces.Size)
    {
        for (size_t face = 0; face < CUBE_MAP_FACE_COUNT; ++face)
        {
            bool isClose = true;
            for (size_t index = 0; index < faces.Faces[face].size(); ++index)
            {
                const float expected = static_cast<float>(resources.LastFaces.Faces[face][index]) / 16.f;
                isClose = isClose && std::abs(faces.Faces[face][index] - expected) <= 0.5f / 16.f + 1e-4f;
            }
            CHECK(isClose);
        }
    }

    CHECK(!EquirectangularLayoutHandler::CreateHdrFaces(floats.data(), HEIGHT, HEIGHT).IsValid());
    CHECK(!EquirectangularLayoutHandler::CreateHdrFaces(nullptr, WIDTH, HEIGHT).IsValid());
}

// -----------------------------------------------------------------------------
// Skinning
// -----------------------------------------------------------------------------

// A strip of 6 vertices on two joints: joint 0 at the origin, joint 1 one meter above it. The vertices of the bottom row
// follow joint 0, those of the top row joint 1, those between both by halves.
struct SkinRig
{
    Unique<Node> Root;
    Node* Joint0 = nullptr;
    Node* Joint1 = nullptr;
    Node* MeshNode = nullptr;
    Shared<const Skin> SkinData;
    MeshData Data;

    SkinRig()
        : Root(Node::Create("Root"))
    {
        Root->AddComponent<TransformComponent>();
        Joint0 = Root->CreateChild("Joint0");
        Joint0->AddComponent<TransformComponent>();
        Joint1 = Joint0->CreateChild("Joint1");
        Joint1->AddComponent<TransformComponent>(glm::vec3(0.f, 1.f, 0.f));

        auto skin = std::make_shared<Skin>();
        skin->InverseBindMatrices = {glm::mat4(1.f), glm::translate(glm::mat4(1.f), glm::vec3(0.f, -1.f, 0.f))};
        SkinData = skin;
        Joint0->AddComponent<JointComponent>()->AddBinding({SkinData, 0});
        Joint1->AddComponent<JointComponent>()->AddBinding({SkinData, 1});

        for (int row = 0; row < 3; ++row)
        {
            for (const float x : {-.5f, .5f})
            {
                Data.Positions.emplace_back(x, static_cast<float>(row), 0.f);
                Data.JointIndices.emplace_back(row == 2 ? 1.f : 0.f, row == 1 ? 1.f : 0.f, 0.f, 0.f);
                Data.JointWeights.emplace_back(row == 1 ? .5f : 1.f, row == 1 ? .5f : 0.f, 0.f, 0.f);
            }
        }
        Data.Indices = {0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4};

        MeshNode = Root->CreateChild("Mesh");
        MeshNode->AddComponent<TransformComponent>();
        MeshNode->AddComponent<MeshComponent>(Data);
        MeshNode->AddComponent<SkinnedMeshComponent>(SkinData);
    }

    glm::mat4 MeshWorld() const { return MeshNode->GetComponent<TransformComponent>()->GetModelMatrix(); }
    SkinPalette Palette() const { return SkinPose::Collect().GetPalette(*SkinData, MeshWorld()); }
    const MeshComponent& Mesh() const { return *MeshNode->GetComponent<MeshComponent>(); }

    void TurnJoint1() const
    {
        Joint1->GetComponent<TransformComponent>()->SetRotation(
            glm::angleAxis(glm::half_pi<float>(), glm::vec3(0.f, 0.f, 1.f))
        );
    }
};

// What the vertex shader does, on the CPU. An index past the skin takes the mesh node's matrix.
static glm::vec3 SkinVertex(const MeshData& data, size_t vertex, const SkinPalette& palette, const glm::mat4& meshWorld)
{
    glm::vec4 result(0.f);
    for (int influence = 0; influence < 4; ++influence)
    {
        const auto index = static_cast<size_t>(data.JointIndices[vertex][influence]);
        const glm::mat4& joint = index < palette.JointMatrices.size() ? palette.JointMatrices[index] : meshWorld;
        result += data.JointWeights[vertex][influence] * (joint * glm::vec4(data.Positions[vertex], 1.f));
    }
    return glm::vec3(result);
}

static bool NearlyEqualVectors(const glm::vec3& a, const glm::vec3& b)
{
    return NearlyEqual(a.x, b.x) && NearlyEqual(a.y, b.y) && NearlyEqual(a.z, b.z);
}

static bool Contains(const WorldBox& box, const glm::vec3& point)
{
    return glm::all(glm::lessThanEqual(glm::abs(point - box.Center), box.HalfSize + glm::vec3(1e-3f)));
}

static void TestMeshDataJoints()
{
    const SkinRig rig;
    MeshData data = rig.Data;
    CHECK(data.HasJoints() && data.IsValid());

    data.JointWeights.pop_back();
    CHECK(!data.IsValid());
    data.JointWeights.clear(); // Indices alone
    CHECK(!data.IsValid() && !data.HasJoints());
    data.JointIndices.clear();
    CHECK(data.IsValid() && !data.HasJoints());
    data = rig.Data;
    data.Clear();
    CHECK(data.JointIndices.empty() && data.JointWeights.empty());

    // Two triangles with mirrored texture coordinates: the shared vertices are copied for their second tangent, and a
    // copy follows the same joints.
    MeshData mirrored;
    mirrored.Positions = {{0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {-1.f, 0.f, 0.f}};
    mirrored.Normals.assign(4, glm::vec3(0.f, 0.f, 1.f));
    mirrored.TextureCoordinates = {{0.f, 0.f}, {1.f, 0.f}, {0.f, 1.f}, {1.f, 0.f}};
    for (int index = 0; index < 4; ++index)
    {
        mirrored.JointIndices.emplace_back(static_cast<float>(index), 0.f, 0.f, 0.f);
        mirrored.JointWeights.emplace_back(1.f, 0.f, 0.f, 0.f);
    }
    mirrored.Indices = {0, 1, 2, 0, 2, 3};
    const std::vector<glm::vec3> original = mirrored.Positions;
    CHECK(MeshTangentGenerator::Generate(mirrored));
    CHECK(mirrored.GetVertexCount() > original.size() && mirrored.IsValid());
    for (size_t vertex = original.size(); vertex < mirrored.GetVertexCount(); ++vertex)
    {
        const size_t source =
            std::find(original.begin(), original.end(), mirrored.Positions[vertex]) - original.begin();
        CHECK(mirrored.JointIndices[vertex] == mirrored.JointIndices[source]);
        CHECK(mirrored.JointWeights[vertex] == mirrored.JointWeights[source]);
    }
}

static void TestSkinPosePalette()
{
    ECS::Shutdown();
    {
        SkinRig rig;
        SkinPalette palette = rig.Palette();
        CHECK(palette.JointMatrices.size() == 2);
        for (size_t vertex = 0; vertex < rig.Data.GetVertexCount(); ++vertex)
        {
            CHECK(
                NearlyEqualVectors(SkinVertex(rig.Data, vertex, palette, rig.MeshWorld()), rig.Data.Positions[vertex])
            );
        }

        rig.TurnJoint1();
        palette = rig.Palette();
        CHECK(NearlyEqualVectors(SkinVertex(rig.Data, 5, palette, rig.MeshWorld()), glm::vec3(-1.f, 1.5f, 0.f)));
        CHECK(NearlyEqualVectors(SkinVertex(rig.Data, 3, palette, rig.MeshWorld()), glm::vec3(.25f, 1.25f, 0.f)));

        // The mesh node's own transform doesn't move the joints' matrices
        rig.MeshNode->GetComponent<TransformComponent>()->SetPosition({5.f, 0.f, 0.f});
        CHECK(rig.Palette().JointMatrices == palette.JointMatrices);

        // An index the skin doesn't have is ignored, one node may be two joints, two skins may share a node
        rig.Joint0->GetComponent<JointComponent>()->AddBinding({rig.SkinData, 9});
        CHECK(rig.Palette().JointMatrices == palette.JointMatrices);
        auto other = std::make_shared<Skin>();
        other->InverseBindMatrices = {glm::mat4(1.f)};
        rig.Joint1->GetComponent<JointComponent>()->AddBinding({other, 0});
        CHECK(
            SkinPose::Collect().GetPalette(*other, rig.MeshWorld()).JointMatrices[0] ==
            rig.Joint1->GetComponent<TransformComponent>()->GetModelMatrix()
        );
        CHECK(rig.Palette().JointMatrices == palette.JointMatrices);

        // A joint that is gone takes the mesh node's matrix: its vertices stay in the bind pose
        rig.Joint0->DestroyChild(rig.Joint1);
        palette = rig.Palette();
        CHECK(palette.JointMatrices.size() == 2 && palette.JointMatrices[1] == rig.MeshWorld());
        rig.Root->DestroyChild(rig.Joint0);
        palette = rig.Palette();
        CHECK(palette.JointMatrices[0] == rig.MeshWorld() && palette.JointMatrices[1] == rig.MeshWorld());
    }
    ECS::Shutdown();
}

static void TestSkinPoseBounds()
{
    ECS::Shutdown();
    {
        SkinRig rig;
        std::seed_seq seed{1};
        std::mt19937 random(seed);
        std::uniform_real_distribution<float> unit(-1.f, 1.f);
        const auto randomVector = [&](float scale) {
            return glm::vec3(unit(random), unit(random), unit(random)) * scale;
        };
        int outside = 0;
        for (int pose = 0; pose < 200; ++pose)
        {
            for (const Node* joint : {rig.Joint0, rig.Joint1})
            {
                TransformComponent* transform = joint->GetComponent<TransformComponent>();
                transform->SetPosition(randomVector(3.f));
                transform->SetRotationEuler(randomVector(3.f));
                // Also mirrored, and now and then flattened
                transform->SetScale(pose % 20 == 0 ? glm::vec3(0.f) : randomVector(1.5f));
            }
            const SkinPalette palette = rig.Palette();
            const WorldBox box = SkinPose::GetBounds(rig.Mesh(), palette, rig.MeshWorld());
            for (size_t vertex = 0; vertex < rig.Data.GetVertexCount(); ++vertex)
            {
                outside += Contains(box, SkinVertex(rig.Data, vertex, palette, rig.MeshWorld())) ? 0 : 1;
            }
        }
        CHECK(outside == 0);

        // A box per joint with vertices: a joint no vertex follows doesn't widen the bounds
        CHECK(rig.Mesh().GetJointBoxes().size() == 2);
        MeshData oneJoint = rig.Data;
        for (size_t vertex = 0; vertex < oneJoint.GetVertexCount(); ++vertex)
        {
            oneJoint.JointIndices[vertex] = glm::vec4(0.f, 1.f, 0.f, 0.f); // Joint 1 with weight 0
            oneJoint.JointWeights[vertex] = glm::vec4(1.f, 0.f, 0.f, 0.f);
        }
        rig.MeshNode->GetComponent<MeshComponent>()->SetMeshData(oneJoint);
        CHECK(rig.Mesh().GetJointBoxes().size() == 1 && rig.Mesh().GetJointBoxes()[0].Joint == 0);

        // An index past the skin takes the mesh node's matrix, in the bounds too
        rig.MeshNode->GetComponent<TransformComponent>()->SetPosition({0.f, 0.f, 4.f});
        MeshData past = rig.Data;
        past.JointIndices[0] = glm::vec4(7.f, 0.f, 0.f, 0.f);
        rig.MeshNode->GetComponent<MeshComponent>()->SetMeshData(past);
        const SkinPalette palette = rig.Palette();
        const WorldBox box = SkinPose::GetBounds(rig.Mesh(), palette, rig.MeshWorld());
        CHECK(Contains(box, glm::vec3(rig.MeshWorld() * glm::vec4(past.Positions[0], 1.f))));

        // A mesh of one vertex
        MeshData point;
        point.Positions = {{0.f, 2.f, 0.f}};
        point.JointIndices = {{1.f, 0.f, 0.f, 0.f}};
        point.JointWeights = {{1.f, 0.f, 0.f, 0.f}};
        rig.MeshNode->GetComponent<MeshComponent>()->SetMeshData(point);
        const SkinPalette posed = rig.Palette();
        CHECK(Contains(
            SkinPose::GetBounds(rig.Mesh(), posed, rig.MeshWorld()), SkinVertex(point, 0, posed, rig.MeshWorld())
        ));

        // Only a skinned mesh has a posed box
        const SkinPose pose = SkinPose::Collect();
        CHECK(pose.FindWorldBox(rig.Mesh()).has_value());
        MeshData rigid = rig.Data;
        rigid.JointIndices.clear();
        rigid.JointWeights.clear();
        rig.MeshNode->GetComponent<MeshComponent>()->SetMeshData(rigid);
        CHECK(!pose.FindWorldBox(rig.Mesh()).has_value());
        rig.MeshNode->GetComponent<MeshComponent>()->SetMeshData(rig.Data);
        auto huge = std::make_shared<Skin>();
        huge->InverseBindMatrices.assign(MAX_SKIN_JOINTS + 1, glm::mat4(1.f));
        rig.MeshNode->GetComponent<SkinnedMeshComponent>()->SetSkin(huge);
        CHECK(!pose.FindWorldBox(rig.Mesh()).has_value());
        rig.MeshNode->GetComponent<SkinnedMeshComponent>()->SetSkin(nullptr);
        CHECK(!pose.FindWorldBox(rig.Mesh()).has_value());
        rig.MeshNode->RemoveComponent<SkinnedMeshComponent>();
        CHECK(!pose.FindWorldBox(rig.Mesh()).has_value());
    }
    ECS::Shutdown();
}

static void TestSkinPoseWinding()
{
    ECS::Shutdown();
    {
        const SkinRig rig;
        CHECK(!rig.Palette().Mirrored);
        rig.Root->GetComponent<TransformComponent>()->SetScale({-1.f, 1.f, 1.f});
        CHECK(rig.Palette().Mirrored);
        rig.Joint0->GetComponent<TransformComponent>()->SetScale({-1.f, 1.f, 1.f});
        CHECK(!rig.Palette().Mirrored); // Mirrored twice
    }
    ECS::Shutdown();
}

int main(int argc, char** argv)
{
    ExitOnFailure();
    const TestCase tests[] = {
        {"EventDispatcher", TestEventDispatcher},
        {"Logger", TestLogger},
        {"Time", TestTime},
        {"LinearAllocator", TestLinearAllocator},
        {"StackAllocator", TestStackAllocator},
        {"PoolAllocator", TestPoolAllocator},
        {"MemoryManager", TestMemoryManager},
        {"MemoryChunkManager", TestMemoryChunkManager},
        {"WxKeyboardInput", TestWxKeyboardInput},
        {"WxMouseInput", TestWxMouseInput},
        {"WxInputTapWithinOneFrame", TestWxInputTapWithinOneFrame},
        {"ApplicationLoop", TestApplicationLoop},
        {"ApplicationRejectsInvalidConfiguration", TestApplicationRejectsInvalidConfiguration},
        {"ActorOfDestroyedEntity", TestActorOfDestroyedEntity},
        {"NodeHierarchy", TestNodeHierarchy},
        {"NodeTransform", TestNodeTransform},
        {"ReparentWithoutTransform", TestReparentWithoutTransform},
        {"TransformZeroScale", TestTransformZeroScale},
        {"TransformRotationEuler", TestTransformRotationEuler},
        {"TransformRotationEulerFollows", TestTransformRotationEulerFollows},
        {"TransformDirections", TestTransformDirections},
        {"Scripts", TestScripts},
        {"SystemManagerLifecycle", TestSystemManagerLifecycle},
        {"CubeMapLayoutChain", TestCubeMapLayoutChain},
        {"CubeMapLayoutsAgree", TestCubeMapLayoutsAgree},
        {"SceneSkybox", TestSceneSkybox},
        {"LightBlockShadowSlots", TestLightBlockShadowSlots},
        {"DefaultLightOnlyWithoutLights", TestDefaultLightOnlyWithoutLights},
        {"ShadowCascadeSplits", TestShadowCascadeSplits},
        {"ShadowSliceSphere", TestShadowSliceSphere},
        {"ShadowCascadeFit", TestShadowCascadeFit},
        {"ShadowDepthRange", TestShadowDepthRange},
        {"ViewFrustum", TestViewFrustum},
        {"MeshDataJoints", TestMeshDataJoints},
        {"SkinPosePalette", TestSkinPosePalette},
        {"SkinPoseBounds", TestSkinPoseBounds},
        {"SkinPoseWinding", TestSkinPoseWinding},
        {"ToneMappingSettings", TestToneMappingSettings},
        {"IrradianceSH", TestIrradianceSH},
        {"BrdfLut", TestBrdfLut},
        {"HdrPanoramaFaces", TestHdrPanoramaFaces},
    };

    std::string_view filter = argc > 1 ? argv[1] : "";
    int ran = 0;
    for (const TestCase& test : tests)
    {
        if (!filter.empty() && std::string_view(test.Name).find(filter) == std::string_view::npos) continue;

        int failuresBefore = sFailures;
        std::cout << "[ RUN  ] " << test.Name << "\n";
        try
        {
            test.Run();
        }
        catch (const std::exception& e)
        {
            ++sFailures;
            std::cerr << "    FAILED: unexpected exception: " << e.what() << "\n";
        }
        std::cout << (sFailures == failuresBefore ? "[  OK  ] " : "[ FAIL ] ") << test.Name << "\n";
        ++ran;
    }

    if (ran == 0)
    {
        std::cerr << "No test matches filter '" << filter << "'\n";
        return 1;
    }

    std::cout << "\n" << ran << " test(s), " << sChecks << " check(s), " << sFailures << " failure(s)\n";
    return sFailures == 0 ? 0 : 1;
}
