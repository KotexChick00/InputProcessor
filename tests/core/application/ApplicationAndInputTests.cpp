#include "../CoreTests.hpp"
#include "../CoreTestHelpers.hpp"

using namespace CoreEngine;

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
    { }

    ~FakeRendererPlatform() override { mProbe->Lifecycle.push_back("renderer-destroyed"); }

    BaseRendererCommand* GetRendererCommand() override { return &mCommand; }
    BaseResourceManager* GetResourceManager() override { return nullptr; }
    BaseFrameBufferManager* GetFrameBufferManager() override { return nullptr; }

    void ApplyConfiguration(const RendererConfiguration& configuration) override
    {
        mProbe->LastRendererConfig = configuration;
        ++mProbe->ConfigCalls;
    }

    void ApplyRenderStates(
        const DepthOptions&, const StencilOptions&, const BlendOptions&, const CullFaceOptions&
    ) override
    { }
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
    { }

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

    void OnMouseMoveEventCallback(std::function<void(const WindowMouseMoveEventContext&)> callback) override
    {
        mMouseMove = callback;
    }
    void OnMouseButtonEventCallback(std::function<void(const WindowMouseButtonEventContext&)> callback) override
    {
        mMouseButton = callback;
    }
    void OnKeyboardEventCallback(std::function<void(const WindowKeyboardKeyEventContext&)> callback) override
    {
        mKeyboard = callback;
    }
    void OnMouseSrollEventCallback(std::function<void(const WindowMouseScrollEventContext&)> callback) override
    {
        mScroll = callback;
    }
    void OnWindowReiszeEventCallback(std::function<void(const WindowSizeEventContext&)> callback) override
    {
        mResize = callback;
    }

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
    { }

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
        dispatcher->AddEventListener<WindowResizeEventContext>([this](const WindowResizeEventContext& e) {
            Events.push_back("resize " + std::to_string(e.GetWidth()) + "x" + std::to_string(e.GetHeight()));
            return false;
        });
        dispatcher->AddEventListener<KeyBoardKeyEventContext>([this](const KeyBoardKeyEventContext& e) {
            bool ok = e.GetKey() == KeyboardKey::A && e.GetState() == KeyboardKeyState::Pressed;
            Events.push_back(ok ? "key A pressed" : "key unexpected");
            return false;
        });
        dispatcher->AddEventListener<MouseButtonEventContext>([this](const MouseButtonEventContext& e) {
            bool ok = e.GetButton() == MouseButton::ButtonRight && e.GetButtonState() == MouseButtonState::Released;
            Events.push_back(ok ? "mouse right released" : "mouse unexpected");
            return false;
        });
        dispatcher->AddEventListener<MouseScrollEventContext>([this](const MouseScrollEventContext& e) {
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
    std::vector<std::string> expected = {
        "resize 800x600",
        "key A pressed",
        "mouse right released",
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
    std::vector<std::string> lifecycle = {
        "window-init", "client-shutdown", "renderer-destroyed", "window-close", "window-destroyed"};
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
    CHECK(
        zeroSizeApp.InitCalls == 0 && noTitleApp.InitCalls == 0 && zeroFpsApp.InitCalls == 0 &&
        zeroFixedStepApp.InitCalls == 0
    );
    CHECK(probe.Lifecycle.empty());
}

// The camera controls read the delta: the sum of the moves of one frame, without a jump at the first position.
static void TestWxMouseMoveDelta()
{
    WxMouseInput mouse;
    mouse.MoveTo(100.f, 50.f); // The pointer enters: nothing to measure from
    CHECK(mouse.GetDeltaX() == 0.f && mouse.GetDeltaY() == 0.f);
    CHECK(mouse.GetPositionX() == 100.f && mouse.GetPositionY() == 50.f);

    mouse.MoveTo(110.f, 45.f);
    mouse.MoveTo(115.f, 60.f);
    CHECK(mouse.GetDeltaX() == 15.f && mouse.GetDeltaY() == 10.f);

    mouse.Update();
    CHECK(mouse.GetDeltaX() == 0.f && mouse.GetDeltaY() == 0.f);
    mouse.MoveTo(120.f, 60.f); // Measured from the last position of the frame before
    CHECK(mouse.GetDeltaX() == 5.f && mouse.GetDeltaY() == 0.f);
}

class ThrowingApplication : public Application
{
public:
    explicit ThrowingApplication(ApplicationConfiguration& config)
        : Application(config)
    { }

    int LoopFrames = 0;
    int ShutdownCalls = 0;
    ECS::Actor Created;
    bool CreatedAliveAtShutdown = false;

    void OnInitClient() override { Created = ECS::CreateActor(); }
    void OnLoopClient() override
    {
        if (++LoopFrames == 2)
        {
            throw std::runtime_error("client failure");
        }
    }
    void OnShutdownClient() override
    {
        ++ShutdownCalls;
        CreatedAliveAtShutdown = Created.IsValid();
    }
};

// An exception of the client's loop still shuts everything down, in order, and reaches the caller.
static void TestApplicationClientException()
{
    ApplicationProbe probe;
    ApplicationConfiguration config = MakeInjectedConfiguration(&probe);
    ThrowingApplication app(config);
    CHECK_THROWS(std::runtime_error, app.Run());

    CHECK(app.LoopFrames == 2 && app.ShutdownCalls == 1);
    CHECK(probe.EndFrameCount == 1 && probe.SwapCount == 1);
    CHECK(app.CreatedAliveAtShutdown && !app.Created.IsValid());
    CHECK(ECS::SystemManager::GetInstance().GetSystemCount() == 0);
    CHECK(
        (probe.Lifecycle ==
         std::vector<std::string>{"window-init", "renderer-destroyed", "window-close", "window-destroyed"})
    );
}

std::vector<TestCase> GetApplicationAndInputTests()
{
    return {
        {"WxKeyboardInput", TestWxKeyboardInput},
        {"WxMouseInput", TestWxMouseInput},
        {"WxInputTapWithinOneFrame", TestWxInputTapWithinOneFrame},
        {"ApplicationLoop", TestApplicationLoop},
        {"ApplicationRejectsInvalidConfiguration", TestApplicationRejectsInvalidConfiguration},
        {"WxMouseMoveDelta", TestWxMouseMoveDelta},
        {"ApplicationClientException", TestApplicationClientException},
    };
}
