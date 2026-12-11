// Headless test program for the CoreEngine module (Core/).
//
// Covers: EventDispatcher, Logger, Time, Memory allocators, Wx input state machines, animation
// and the Application loop (driven by an injected fake window + fake renderer platform, so no
// display or OpenGL context is needed).
//
// Usage:
//   test_core            run every test
//   test_core <filter>   run only tests whose name contains <filter> (e.g. "Memory")

#ifdef NDEBUG
    #undef NDEBUG
#endif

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
#include <Systems/Renderer/Resource/CubeMapLayout/CubeMapLayoutChain.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/EquirectangularLayoutHandler.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/HorizontalCrossLayoutHandler.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Animation/AnimationSystem.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Animation/AnimationClip.hpp>
#include <Systems/Animation/Interpolation/KeyInterpolationFactory.hpp>
#include <Systems/Animation/Property/AnimatablePropertyRegistry.hpp>
#include <Systems/Animation/StateMachine/Condition/AnimatorConditionFactory.hpp>
#include <Systems/Animation/StateMachine/Condition/GreaterCondition.hpp>
#include <algorithm>
#include <functional>
#include <glm/gtc/constants.hpp>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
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

// -----------------------------------------------------------------------------
// Animation
// -----------------------------------------------------------------------------

static void TestKeyInterpolation()
{
    const IKeyInterpolation& step = KeyInterpolationFactory::Get(KeyInterpolationSpec::Step);
    const IKeyInterpolation& linear = KeyInterpolationFactory::Get(KeyInterpolationSpec::Linear);
    const IKeyInterpolation& easeIn = KeyInterpolationFactory::Get(KeyInterpolationSpec::EaseIn);
    const IKeyInterpolation& easeOut = KeyInterpolationFactory::Get(KeyInterpolationSpec::EaseOut);
    const IKeyInterpolation& easeInOut = KeyInterpolationFactory::Get(KeyInterpolationSpec::EaseInOut);

    // Step keeps the first key for the whole segment.
    CHECK(NearlyEqual(step.Evaluate(0.f), 0.f));
    CHECK(NearlyEqual(step.Evaluate(0.99f), 0.f));

    // The others go from 0 to 1.
    for (const IKeyInterpolation* interpolation : {&linear, &easeIn, &easeOut, &easeInOut})
    {
        CHECK(NearlyEqual(interpolation->Evaluate(0.f), 0.f));
        CHECK(NearlyEqual(interpolation->Evaluate(1.f), 1.f));
    }
    CHECK(NearlyEqual(linear.Evaluate(0.5f), 0.5f));
    CHECK(NearlyEqual(easeIn.Evaluate(0.5f), 0.125f));
    CHECK(NearlyEqual(easeOut.Evaluate(0.5f), 0.875f));
    CHECK(NearlyEqual(easeInOut.Evaluate(0.25f), 0.0625f));
    CHECK(NearlyEqual(easeInOut.Evaluate(0.5f), 0.5f));
    CHECK(NearlyEqual(easeInOut.Evaluate(0.75f), 0.9375f));

    // EaseInOut: both halves meet in the middle with the same slope (3).
    const float h = 1e-3f;
    const float leftSlope = (easeInOut.Evaluate(0.5f) - easeInOut.Evaluate(0.5f - h)) / h;
    const float rightSlope = (easeInOut.Evaluate(0.5f + h) - easeInOut.Evaluate(0.5f)) / h;
    CHECK(NearlyEqual(leftSlope, 3.f, 1e-2f));
    CHECK(NearlyEqual(rightSlope, 3.f, 1e-2f));
}

static void TestAnimationTrack()
{
    {
        Unique<Node> root = Node::Create("Root");
        TransformComponent* transform = root->AddComponent<TransformComponent>();

        AnimationClip clip("Move");
        AnimationTrack<glm::vec3>* track = clip.AddTrack<glm::vec3>("", "Transform.Position");
        CHECK(track != nullptr);
        CHECK(clip.AddTrack<float>("", "Transform.Position") == nullptr); // Not a float property
        CHECK(Vec3Near(track->Evaluate(1.f), glm::vec3(0.f)));           // No key yet
        CHECK(!track->Apply(*root, 0.f));

        // Keys are kept sorted.
        track->AddKey(3.f, {10.f, 0.f, 0.f});
        track->AddKey(1.f, {0.f, 0.f, 0.f});
        CHECK(track->GetKeyCount() == 2);
        CHECK(NearlyEqual(track->GetKeyTime(0), 1.f));
        CHECK(NearlyEqual(track->GetEndTime(), 3.f));

        // Clamped outside the keys, interpolated in between.
        CHECK(Vec3Near(track->Evaluate(0.f), {0.f, 0.f, 0.f}));
        CHECK(Vec3Near(track->Evaluate(5.f), {10.f, 0.f, 0.f}));
        CHECK(Vec3Near(track->Evaluate(2.f), {5.f, 0.f, 0.f}));
        track->SetKeyInterpolation(0, KeyInterpolationSpec::EaseIn);
        CHECK(Vec3Near(track->Evaluate(2.f), {1.25f, 0.f, 0.f}));
        track->SetKeyInterpolation(0, KeyInterpolationSpec::Step);
        CHECK(Vec3Near(track->Evaluate(2.99f), {0.f, 0.f, 0.f}));
        CHECK(Vec3Near(track->Evaluate(3.f), {10.f, 0.f, 0.f}));

        // Moving a key re-sorts the keys.
        const size_t moved = track->SetKeyTime(0, 4.f);
        CHECK(moved == 1);
        CHECK(NearlyEqual(track->GetKeyTime(0), 3.f));
        CHECK(NearlyEqual(track->GetEndTime(), 4.f));

        // RecordKey takes the current value and replaces the key at the same time.
        transform->SetPosition({7.f, 8.f, 9.f});
        CHECK(track->RecordKey(*root, 3.f, KeyInterpolationSpec::Linear));
        CHECK(track->GetKeyCount() == 2);
        CHECK(Vec3Near(track->GetKey(0).Value, {7.f, 8.f, 9.f}));

        // Apply writes the property: halfway between (7, 8, 9) at 3 s and (0, 0, 0) at 4 s.
        transform->SetPosition(glm::vec3(0.f));
        CHECK(track->Apply(*root, 3.5f));
        CHECK(Vec3Near(transform->GetPosition(), {3.5f, 4.f, 4.5f}));

        CHECK(track->FindKey(4.f) == 1);
        CHECK(track->FindKey(1.f) == IAnimationTrack::NoKey);
        track->RemoveKey(0);
        CHECK(track->GetKeyCount() == 1);

        // A node without the component isn't written.
        Unique<Node> empty = Node::Create("Empty");
        CHECK(!track->Apply(*empty, 0.f));
        CHECK(!track->RecordKey(*empty, 0.f, KeyInterpolationSpec::Linear));
    }

    // Rotations are slerped: always unit length, constant angular speed.
    {
        AnimationClip clip;
        AnimationTrack<glm::quat>* rotation = clip.AddTrack<glm::quat>("", "Transform.Rotation");
        rotation->AddKey(0.f, glm::quat(1.f, 0.f, 0.f, 0.f));
        rotation->AddKey(1.f, glm::angleAxis(glm::radians(170.f), glm::vec3(0.f, 1.f, 0.f)));
        for (float t = 0.f; t <= 1.f; t += 0.1f)
        {
            CHECK(NearlyEqual(glm::length(rotation->Evaluate(t)), 1.f));
        }
        CHECK(NearlyEqual(glm::degrees(glm::angle(rotation->Evaluate(0.5f))), 85.f, 1e-2f));
    }
    ECS::Shutdown();
}

static void TestAnimatablePropertyRegistry()
{
    AnimatablePropertyRegistry& registry = AnimatablePropertyRegistry::GetInstance();
    for (const char* name : {"Transform.Position", "Transform.Rotation", "Transform.RotationEuler", "Transform.Scale", "DirectionalLight.Color", "DirectionalLight.Intensity", "PointLight.Color", "PointLight.Intensity", "PointLight.Range", "SpotLight.Color", "SpotLight.Intensity", "SpotLight.Range", "SpotLight.InnerConeAngle", "SpotLight.OuterConeAngle", "Material.Ambient", "Material.Diffuse", "Material.Specular", "Material.Shininess", "Camera.FovY"})
    {
        CHECK(registry.Find(name) != nullptr);
    }
    CHECK(registry.Find("Transform.Nope") == nullptr);
    CHECK(registry.FindAs<glm::vec3>("Transform.Position") != nullptr);
    CHECK(registry.FindAs<float>("Transform.Position") == nullptr);

    {
        Unique<Node> node = Node::Create("Prop");
        const TypedAnimatableProperty<glm::vec3>* position = registry.FindAs<glm::vec3>("Transform.Position");
        glm::vec3 value(0.f);
        CHECK(!position->IsAvailableOn(*node));
        CHECK(!position->Get(*node, value));
        CHECK(!position->Set(*node, {1.f, 2.f, 3.f}));

        node->AddComponent<TransformComponent>();
        CHECK(position->IsAvailableOn(*node));
        CHECK(position->Set(*node, {1.f, 2.f, 3.f}));
        CHECK(position->Get(*node, value));
        CHECK(Vec3Near(value, {1.f, 2.f, 3.f}));

        node->AddComponent<PointLightComponent>();
        CHECK(registry.FindAs<float>("PointLight.Intensity")->Set(*node, 4.f));
        CHECK(NearlyEqual(node->GetComponent<PointLightComponent>()->Intensity, 4.f));

        node->AddComponent<MeshMaterialComponent>();
        CHECK(registry.FindAs<ColorRGBA>("Material.Diffuse")->Set(*node, ColorRGBA(0.5f, 0.25f, 0.f)));
        CHECK(NearlyEqual(node->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>()->Diffuse.Green, 0.25f));

        // CreateTrack builds a track of the property's type.
        Unique<IAnimationTrack> track = registry.Find("PointLight.Intensity")->CreateTrack("Lamp");
        CHECK(dynamic_cast<AnimationTrack<float>*>(track.get()) != nullptr);
        CHECK(track->GetTargetPath() == "Lamp");
        CHECK(track->GetProperty() == registry.Find("PointLight.Intensity"));
    }

    // A name can only be registered once; clients add their own properties.
    const auto getScale = [](const TransformComponent& transform) { return transform.GetScale().x; };
    const auto setScale = [](TransformComponent& transform, float value) { transform.SetScale(value); };
    CHECK((registry.Register<TransformComponent, float>("Transform.Position", getScale, setScale)) == nullptr);
    if (registry.Find("Test.UniformScale") == nullptr)
    {
        CHECK((registry.Register<TransformComponent, float>("Test.UniformScale", getScale, setScale)) != nullptr);
    }
    CHECK(registry.FindAs<float>("Test.UniformScale") != nullptr);
    ECS::Shutdown();
}

static void TestAnimationClip()
{
    {
        Unique<Node> root = Node::Create("Root");
        Node* child = root->CreateChild("Child");
        Node* grand = child->CreateChild("Grand");
        TransformComponent* grandTransform = grand->AddComponent<TransformComponent>();

        CHECK(AnimationClip::ResolveTarget(*root, "") == root.get());
        CHECK(AnimationClip::ResolveTarget(*root, "Child") == child);
        CHECK(AnimationClip::ResolveTarget(*root, "Child/Grand") == grand);
        CHECK(AnimationClip::ResolveTarget(*root, "Child/Missing") == nullptr);

        AnimationClip clip("Wave", AnimationWrapMode::Loop);
        AnimationTrack<glm::vec3>* scale = clip.AddTrack<glm::vec3>("Child/Grand", "Transform.Scale");
        scale->AddKey(0.f, glm::vec3(1.f));
        scale->AddKey(2.f, glm::vec3(3.f));
        AnimationTrack<glm::vec3>* lost = clip.AddTrack<glm::vec3>("Nobody", "Transform.Scale");
        lost->AddKey(0.f, glm::vec3(5.f));
        CHECK(clip.AddTrack("", "Unknown.Property") == nullptr);
        CHECK(clip.AddTrack("Child/Grand", "Transform.Scale") == scale); // Already there
        CHECK(clip.FindTrack("Child/Grand", "Transform.Scale") == scale);
        CHECK(NearlyEqual(clip.GetDuration(), 2.f));

        // The track on a missing node is skipped.
        clip.Sample(*root, 1.f);
        CHECK(Vec3Near(grandTransform->GetScale(), glm::vec3(2.f)));

        // Wrap modes.
        CHECK(NearlyEqual(clip.WrapTime(2.5f), 0.5f));
        clip.SetWrapMode(AnimationWrapMode::Once);
        CHECK(NearlyEqual(clip.WrapTime(2.5f), 2.f));
        CHECK(NearlyEqual(clip.WrapTime(-1.f), 0.f));
        clip.SetWrapMode(AnimationWrapMode::PingPong);
        CHECK(NearlyEqual(clip.WrapTime(2.5f), 1.5f));
        CHECK(NearlyEqual(clip.WrapTime(4.5f), 0.5f));
        clip.SetLength(4.f);
        CHECK(NearlyEqual(clip.GetDuration(), 4.f));

        const uint64_t version = clip.GetVersion();
        CHECK(clip.RemoveTrack(lost));
        CHECK(clip.GetVersion() != version);
        CHECK(clip.GetTracks().size() == 1);
    }
    ECS::Shutdown();
}

static void TestAnimatorConditions()
{
    const Unique<IAnimatorCondition> greater = AnimatorConditionFactory::Create(AnimatorConditionSpec::Greater, "Speed", 0.1f);
    CHECK(dynamic_cast<GreaterCondition*>(greater.get()) != nullptr);
    CHECK(greater->GetSpec() == AnimatorConditionSpec::Greater);
    CHECK(greater->GetParameter() == "Speed");
    CHECK(greater->Evaluate(AnimatorParameterValue::MakeFloat(0.5f)));
    CHECK(!greater->Evaluate(AnimatorParameterValue::MakeFloat(0.1f)));

    const Unique<IAnimatorCondition> less = AnimatorConditionFactory::Create(AnimatorConditionSpec::Less, "Lives", 2.f);
    CHECK(less->Evaluate(AnimatorParameterValue::MakeInt(1)));
    CHECK(!less->Evaluate(AnimatorParameterValue::MakeInt(2)));

    const Unique<IAnimatorCondition> equals = AnimatorConditionFactory::Create(AnimatorConditionSpec::Equals, "Weapon", 3.f);
    CHECK(equals->Evaluate(AnimatorParameterValue::MakeInt(3)));
    CHECK(!equals->Evaluate(AnimatorParameterValue::MakeFloat(3.1f)));
    const Unique<IAnimatorCondition> notEqual = AnimatorConditionFactory::Create(AnimatorConditionSpec::NotEqual, "Weapon", 3.f);
    CHECK(notEqual->Evaluate(AnimatorParameterValue::MakeInt(4)));
    CHECK(!notEqual->Evaluate(AnimatorParameterValue::MakeInt(3)));

    const Unique<IAnimatorCondition> ifTrue = AnimatorConditionFactory::Create(AnimatorConditionSpec::If, "Grounded");
    const Unique<IAnimatorCondition> ifNot = AnimatorConditionFactory::Create(AnimatorConditionSpec::IfNot, "Grounded");
    CHECK(ifTrue->Evaluate(AnimatorParameterValue::MakeBool(true)));
    CHECK(!ifTrue->Evaluate(AnimatorParameterValue::MakeTrigger())); // A trigger starts unset
    CHECK(ifNot->Evaluate(AnimatorParameterValue::MakeBool(false)));

    // Transitions: all conditions must pass, plus the exit time.
    AnimatorController controller;
    controller.AddParameter("Speed", AnimatorParameterSpec::Float);
    std::vector<AnimatorParameterValue> values = {AnimatorParameterValue::MakeFloat(1.f)};
    AnimatorTransition transition(0);
    CHECK(!transition.IsValid()); // Neither conditions nor exit time: never fires
    CHECK(!transition.CanFire(controller, values, 0.f, 1.f, false));
    transition.AddCondition(AnimatorConditionSpec::Greater, "Speed", 0.5f);
    CHECK(transition.CanFire(controller, values, 0.f, 0.1f, false));
    values[0].Float = 0.f;
    CHECK(!transition.CanFire(controller, values, 0.f, 0.1f, false));
    transition.RemoveCondition(0);

    transition.HasExitTime = true;
    transition.ExitTime = 0.5f; // Looping: once per loop
    CHECK(!transition.CanFire(controller, values, 0.3f, 0.45f, true));
    CHECK(transition.CanFire(controller, values, 0.45f, 0.55f, true));
    CHECK(transition.CanFire(controller, values, 1.45f, 1.55f, true));
    CHECK(!transition.CanFire(controller, values, 1.55f, 1.6f, true));
    transition.ExitTime = 1.5f; // From 1 up: only once
    CHECK(transition.CanFire(controller, values, 1.45f, 1.55f, true));
    CHECK(!transition.CanFire(controller, values, 2.45f, 2.55f, true));
    transition.ExitTime = 1.f; // Not looping: from the end on
    CHECK(!transition.CanFire(controller, values, 0.8f, 0.9f, false));
    CHECK(transition.CanFire(controller, values, 1.2f, 1.3f, false));

    // A condition on an unknown parameter fails.
    transition.AddCondition(AnimatorConditionSpec::If, "Missing");
    CHECK(!transition.CanFire(controller, values, 1.2f, 1.3f, false));
}

// Idle (loop, x = 0) <-> Run (loop, x from 10 to 20 in 1 s) on Speed, Any State -> Jump (once, 0.5 s, x = 100) on
// the Jump trigger, Jump -> Idle at its end. Every transition is instant.
static Shared<AnimatorController> MakeLocomotionController()
{
    Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Locomotion");
    controller->AddParameter("Speed", AnimatorParameterSpec::Float);
    controller->AddParameter("Jump", AnimatorParameterSpec::Trigger);

    const auto makeClip = [&](const char* name, AnimationWrapMode wrapMode, float from, float to, float duration)
    {
        Shared<AnimationClip> clip = controller->CreateClip(name, wrapMode);
        AnimationTrack<glm::vec3>* track = clip->AddTrack<glm::vec3>("", "Transform.Position");
        track->AddKey(0.f, {from, 0.f, 0.f});
        track->AddKey(duration, {to, 0.f, 0.f});
        return clip;
    };
    controller->AddState("Idle", makeClip("Idle", AnimationWrapMode::Loop, 0.f, 0.f, 1.f));
    controller->AddState("Run", makeClip("Run", AnimationWrapMode::Loop, 10.f, 20.f, 1.f));
    controller->AddState("Jump", makeClip("Jump", AnimationWrapMode::Once, 100.f, 100.f, 0.5f));

    AnimatorTransition* toRun = controller->AddTransition(0, 1);
    toRun->Duration = 0.f;
    toRun->AddCondition(AnimatorConditionSpec::Greater, "Speed", 0.1f);
    AnimatorTransition* toIdle = controller->AddTransition(1, 0);
    toIdle->Duration = 0.f;
    toIdle->AddCondition(AnimatorConditionSpec::Less, "Speed", 0.1f);
    AnimatorTransition* jump = controller->AddAnyStateTransition(2);
    jump->Duration = 0.f;
    jump->AddCondition(AnimatorConditionSpec::If, "Jump");
    AnimatorTransition* land = controller->AddTransition(2, 0);
    land->Duration = 0.f;
    land->HasExitTime = true;
    land->ExitTime = 1.f;
    return controller;
}

static void TestAnimatorStateMachine()
{
    {
        Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(MakeLocomotionController());
        AnimationSystem system;
        const auto step = [&](int count)
        {
            for (int i = 0; i < count; ++i)
            {
                system.OnFixedUpdate(0.02f);
            }
            system.OnUpdate(0.f);
        };

        // PlayOnStart: the default state plays from the first update.
        step(1);
        CHECK(animator->IsPlaying());
        CHECK(animator->GetCurrentStateName() == "Idle");
        CHECK(NearlyEqual(transform->GetPosition().x, 0.f));

        // Speed > 0.1: Idle -> Run, whose clip then plays from 0.
        CHECK(animator->SetFloat("Speed", 1.f));
        step(1);
        CHECK(animator->GetCurrentStateName() == "Run");
        step(25);
        CHECK(NearlyEqual(transform->GetPosition().x, 15.f, 1e-2f));

        // Unknown name or wrong type.
        CHECK(!animator->SetFloat("Nope", 1.f));
        CHECK(!animator->SetBool("Speed", true));

        // The trigger goes through Any State (checked first) and is consumed.
        CHECK(animator->SetTrigger("Jump"));
        CHECK(animator->GetBool("Jump"));
        step(1);
        CHECK(animator->GetCurrentStateName() == "Jump");
        CHECK(!animator->GetBool("Jump"));
        CHECK(NearlyEqual(transform->GetPosition().x, 100.f));

        // Exit time 1 on the 0.5 s Once clip: back to Idle at its end.
        animator->SetFloat("Speed", 0.f);
        step(24);
        CHECK(animator->GetCurrentStateName() == "Jump");
        step(2);
        CHECK(animator->GetCurrentStateName() == "Idle");
        CHECK(NearlyEqual(transform->GetPosition().x, 0.f));

        // Play(name) switches at once.
        CHECK(animator->Play("Run"));
        system.OnUpdate(0.f);
        CHECK(NearlyEqual(transform->GetPosition().x, 10.f));
        CHECK(!animator->Play("Fly"));

        // Paused: the properties aren't written...
        animator->Pause();
        transform->SetPosition({-1.f, 0.f, 0.f});
        step(5);
        CHECK(NearlyEqual(transform->GetPosition().x, -1.f));
        // ...except once after SetTime.
        animator->SetTime(0.5f);
        step(1);
        CHECK(NearlyEqual(transform->GetPosition().x, 15.f));
        transform->SetPosition({-1.f, 0.f, 0.f});
        step(1);
        CHECK(NearlyEqual(transform->GetPosition().x, -1.f));

        // Stop: default state, default values, paused.
        animator->SetFloat("Speed", 3.f);
        animator->Stop();
        step(1);
        CHECK(!animator->IsPlaying());
        CHECK(animator->GetCurrentStateName() == "Idle");
        CHECK(NearlyEqual(animator->GetFloat("Speed"), 0.f));
        CHECK(NearlyEqual(transform->GetPosition().x, 0.f));

        // A structural change rebinds, keeping the current state and the values.
        animator->Play();
        animator->SetFloat("Speed", 0.05f);
        animator->GetController()->AddParameter("Grounded", AnimatorParameterSpec::Bool);
        step(1);
        CHECK(NearlyEqual(animator->GetFloat("Speed"), 0.05f));
        CHECK(animator->SetBool("Grounded", true));
        CHECK(animator->GetCurrentStateName() == "Idle");
    }

    // Removing a state drops the transitions to it and shifts the indices.
    {
        Shared<AnimatorController> controller = MakeLocomotionController();
        CHECK(controller->RenameParameter(0, "Velocity"));
        CHECK(controller->GetState(0)->Transitions[0].GetConditions()[0]->GetParameter() == "Velocity");
        CHECK(!controller->RenameParameter(0, "Jump")); // Taken
        CHECK(controller->RemoveState(0));             // Idle
        CHECK(controller->GetStates().size() == 2);
        CHECK(controller->GetDefaultState() == 0);
        CHECK(controller->GetState(0)->Name == "Run");
        CHECK(controller->GetState(0)->Transitions.empty()); // Run -> Idle is gone
        CHECK(controller->GetState(1)->Transitions.empty()); // Jump -> Idle too
        CHECK(controller->GetAnyStateTransitions()[0].TargetState == 1);
        CHECK(controller->GetClips().size() == 3);
        CHECK(controller->RemoveClip(controller->FindClip("Run").get()));
        CHECK(controller->GetState(0)->Clip == nullptr);
    }
    ECS::Shutdown();
}

static void TestAnimatorCrossFade()
{
    {
        Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Fade");
        // A: x = 0 and scale 2 (only in A). B: x = 10 and the light's intensity 5 (only in B).
        Shared<AnimationClip> a = controller->CreateClip("A");
        a->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.f, glm::vec3(0.f));
        a->AddTrack<glm::vec3>("", "Transform.Scale")->AddKey(0.f, glm::vec3(2.f));
        a->SetLength(1.f);
        Shared<AnimationClip> b = controller->CreateClip("B");
        b->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.f, {10.f, 0.f, 0.f});
        b->AddTrack<float>("Lamp", "PointLight.Intensity")->AddKey(0.f, 5.f);
        b->SetLength(1.f);
        controller->AddState("A", a);
        controller->AddState("B", b);

        Unique<Node> root = Node::Create("Root");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        PointLightComponent* light = root->CreateChild("Lamp")->AddComponent<PointLightComponent>(ColorRGBA(1.f, 1.f, 1.f), 1.f);
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        AnimationSystem system;
        system.OnFixedUpdate(0.02f);
        system.OnUpdate(0.f);
        CHECK(NearlyEqual(transform->GetScale().x, 2.f));

        CHECK(animator->CrossFade("B", 0.2f));
        CHECK(animator->IsInTransition());
        CHECK(animator->GetNextState() == 1);

        // Halfway through: the shared track is mixed, the light fades from the value it had (1), the track only in
        // A keeps playing A.
        for (int i = 0; i < 5; ++i)
        {
            system.OnFixedUpdate(0.02f);
        }
        system.OnUpdate(0.f);
        CHECK(NearlyEqual(animator->GetTransitionProgress(), 0.5f, 1e-3f));
        CHECK(NearlyEqual(transform->GetPosition().x, 5.f, 1e-3f));
        CHECK(NearlyEqual(light->Intensity, 3.f, 1e-3f));
        CHECK(NearlyEqual(transform->GetScale().x, 2.f));
        // The frame's remainder moves the blend on smoothly.
        system.OnUpdate(0.02f);
        CHECK(NearlyEqual(transform->GetPosition().x, 6.f, 1e-3f));

        // At the end, the destination becomes the current state.
        for (int i = 0; i < 6; ++i)
        {
            system.OnFixedUpdate(0.02f);
        }
        system.OnUpdate(0.f);
        CHECK(!animator->IsInTransition());
        CHECK(animator->GetCurrentStateName() == "B");
        CHECK(NearlyEqual(transform->GetPosition().x, 10.f));
        CHECK(NearlyEqual(light->Intensity, 5.f));
    }
    ECS::Shutdown();
}

// Sets the Speed parameter in every fixed step (before the AnimationSystem runs).
class SpeedScript : public Script
{
protected:
    void OnFixedUpdate(float) override { GetComponent<AnimatorComponent>()->SetFloat("Speed", 1.f); }
};

static void TestAnimationSystem()
{
    {
        ECS::SystemManager& systems = ECS::SystemManager::GetInstance();
        systems.Shutdown();
        systems.AddSystem<ScriptSystem>();
        systems.AddSystem<AnimationSystem>();
        systems.AddDependency<AnimationSystem, ScriptSystem>();
        CHECK(systems.Init());

        Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        Shared<AnimatorController> controller = MakeLocomotionController();
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        ScriptComponent::AddTo<SpeedScript>(root->GetActor());

        // The script ran first in this step, so the animator already sees Speed = 1.
        systems.FixedUpdate(0.02f);
        systems.Update(0.f);
        CHECK(animator->GetCurrentStateName() == "Run");
        CHECK(NearlyEqual(transform->GetPosition().x, 10.f));

        // A disabled animator isn't updated.
        animator->SetEnabled(false);
        transform->SetPosition(glm::vec3(0.f));
        systems.FixedUpdate(0.02f);
        systems.Update(0.f);
        CHECK(NearlyEqual(transform->GetPosition().x, 0.f));
        animator->SetEnabled(true);

        // PreviewClip applies a clip at once without touching the state machine.
        animator->Pause();
        animator->PreviewClip(*controller->FindClip("Jump"), 0.f);
        CHECK(NearlyEqual(transform->GetPosition().x, 100.f));
        CHECK(animator->GetCurrentStateName() == "Run");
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
    ITexture* CreateTexture(const std::string&) override { return nullptr; }
    ITexture* CreateTextureFromMemory(const unsigned char*, unsigned int) override { return nullptr; }
    ICubeMap* CreateCubeMap(const CubemapTextureFiles&) override { return nullptr; }
    ICubeMap* CreateCubeMapFromFile(const std::string&) override { return nullptr; }
    IUniformBuffer* CreateUniformBuffer() override { return nullptr; }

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

// Shadow slots of LightManager::BuildLightBlock: directional first, then the nearest spot lights share the
// MAX_SHADOW_MAPS atlas tiles; the nearest point lights get the MAX_POINT_SHADOW_MAPS cubemaps.
static void TestLightBlockShadowSlots()
{
    LightManager& lightManager = LightManager::GetInstance();
    lightManager.Clear();
    const glm::vec3 viewPosition(0.f);

    AddLightAt<DirectionalLightComponent>(glm::vec3(0.f, 50.f, 0.f));
    // Spot lights at 4, 1, 3, 2 from the camera: the 3 nearest get the tiles left
    const float spotDistances[] = {4.f, 1.f, 3.f, 2.f};
    for (float distance : spotDistances)
    {
        AddLightAt<SpotLightComponent>(glm::vec3(distance, 0.f, 0.f));
    }
    // Point lights at 5, 1, 3: the 2 nearest get a cubemap
    const float pointDistances[] = {5.f, 1.f, 3.f};
    for (float distance : pointDistances)
    {
        AddLightAt<PointLightComponent>(glm::vec3(0.f, 0.f, distance));
    }
    // Lights without CastShadows never get a slot
    AddLightAt<PointLightComponent>(glm::vec3(0.f, 0.f, .5f))->CastShadows = false;

    LightBlockData lightBlock = {};
    ShadowCasterList casters;
    lightManager.BuildLightBlock(lightBlock, casters, viewPosition);

    CHECK(lightBlock.Counts.x == 1 && lightBlock.Counts.y == 4 && lightBlock.Counts.z == 4);
    CHECK(casters.MapCount == MAX_SHADOW_MAPS && casters.PointMapCount == MAX_POINT_SHADOW_MAPS);
    CHECK(lightBlock.Directional[0].Shadow.x == 0.f);
    CHECK(casters.Maps[0].Type == ShadowCasterType::Directional);
    // Spot order in the block follows the components: distances 4, 1, 3, 2
    CHECK(lightBlock.Spot[0].Shadow.x == NO_SHADOW_SLOT); // The farthest
    CHECK(lightBlock.Spot[1].Shadow.x == 1.f);
    CHECK(lightBlock.Spot[3].Shadow.x == 2.f);
    CHECK(lightBlock.Spot[2].Shadow.x == 3.f);
    CHECK(casters.Maps[1].Type == ShadowCasterType::Spot && NearlyEqual(casters.Maps[1].Position.x, 1.f));
    // Points: distances 5, 1, 3, then 0.5 without CastShadows
    CHECK(lightBlock.Point[0].Shadow.x == NO_SHADOW_SLOT);
    CHECK(lightBlock.Point[1].Shadow.x == 0.f);
    CHECK(lightBlock.Point[2].Shadow.x == 1.f);
    CHECK(lightBlock.Point[3].Shadow.x == NO_SHADOW_SLOT);
    CHECK(casters.PointMaps[0].Type == ShadowCasterType::Point && NearlyEqual(casters.PointMaps[0].Position.z, 1.f));
    CHECK(NearlyEqual(lightBlock.Point[1].Shadow.y, PointLightComponent().ShadowBias));

    // Shadows off: every light is lit without a shadow
    ShadowSettings settings = lightManager.GetShadowSettings();
    settings.Enabled = false;
    lightManager.SetShadowSettings(settings);
    lightManager.BuildLightBlock(lightBlock, casters, viewPosition);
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

    lightManager.Clear();
    ECS::Shutdown();
}

int main(int argc, char** argv)
{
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
        {"NodeHierarchy", TestNodeHierarchy},
        {"NodeTransform", TestNodeTransform},
        {"Scripts", TestScripts},
        {"SystemManagerLifecycle", TestSystemManagerLifecycle},
        {"CubeMapLayoutChain", TestCubeMapLayoutChain},
        {"CubeMapLayoutsAgree", TestCubeMapLayoutsAgree},
        {"SceneSkybox", TestSceneSkybox},
        {"LightBlockShadowSlots", TestLightBlockShadowSlots},
        {"KeyInterpolation", TestKeyInterpolation},
        {"AnimationTrack", TestAnimationTrack},
        {"AnimatablePropertyRegistry", TestAnimatablePropertyRegistry},
        {"AnimationClip", TestAnimationClip},
        {"AnimatorConditions", TestAnimatorConditions},
        {"AnimatorStateMachine", TestAnimatorStateMachine},
        {"AnimatorCrossFade", TestAnimatorCrossFade},
        {"AnimationSystem", TestAnimationSystem},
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
