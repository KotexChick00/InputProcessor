#pragma once
#include <Event/EventContext.hpp>
#include <Window/IWindow.hpp>
#include <Window/WindowPlatformFactory.hpp>
#include <Systems/Renderer/IRendererPlatform.hpp>
#include <Input/InputState.hpp>
#include <Time/Time.hpp>
#include <Event/EventDispatcher.hpp>
#include <Application/GlobalMemoryManager.hpp>
#include <pch.h>

namespace CoreEngine
{
    enum class CORE_API RenderAPI
    {
        Opengl,
        DirectX,
        Vulkan,
        Injection // This will tell the application that the configuration will use the Injected RenderAPI
    };

    struct CORE_API ApplicationConfiguration
    {
        unsigned int Width;
        unsigned int Height;
        const char* Title;

        unsigned int MaxFPS = 60;
        // Step of FixedUpdate in seconds (Unity's default fixedDeltaTime). Each frame runs FixedUpdate until it
        // catches up with the real time, then Update with the frame's real time; what is left after the fixed steps
        // is Time::GetFixedRemainder().
        float FixedDeltaTime = 0.02f;
        // At most this much time is caught up by the fixed steps in one frame (Unity's "Maximum Allowed Timestep"),
        // and at most this is passed to Update: after a long stall (breakpoint, window drag) the rest is dropped
        // instead of running hundreds of steps or moving objects by a whole second.
        float MaxFrameDeltaTime = 0.3333f;

        CoreEngine::WindowPlatformSpec WindowPlatformSpec = WindowPlatformSpec::Wx;
        IWindow* InjectedWindow = nullptr; // If WindowPlatformSpec is Injection

        CoreEngine::RenderAPI RenderAPI = RenderAPI::Opengl;
        IRendererPlatform* InjectedRendererPlatform = nullptr; // If RenderAPI is Injection (ownership is taken)

        // Clear color and render states of the frame. ViewPortOptions follows the window size.
        RendererConfiguration RendererConfig;

        GlobalMemoryConfiguration GlobalMemoryConfig;
    };

    class RendererSystem;

    class CORE_API Application
    {
    public:
        virtual ~Application() = default;

        void Run();
        void RequestClose() { mCloseRequested = true; }

        // Client
        virtual void OnInitClient() { }
        virtual void OnLoopClient() { }
        virtual void OnShutdownClient() { }

        // Client API. The client never sees the engine's systems: it builds the scene (actors, components) in
        // OnInitClient and puts its logic in scripts (Systems/Script/Script.hpp).
        CORE_FORCE_INLINE const ApplicationConfiguration& GetConfiguration() const { return mConfig; }
        CORE_FORCE_INLINE Time* GetTime() const { return Time::GetInstance(); }
        CORE_FORCE_INLINE const InputState& GetInput() const { return mInputState; }
        CORE_FORCE_INLINE EventDispatcher* GetEventDispatcher() const { return (EventDispatcher*)&mEventDispatcher; }
        CORE_FORCE_INLINE GlobalMemoryManager* GetGlobalMemoryManager() const { return GlobalMemoryManager::GetInstance(); }

    protected:
        Application(ApplicationConfiguration& configuration);

    private:
        // False (logged) when a step fails; Run then shuts down what was set up and throws.
        bool Init();
        void BeginLoop();
        // Runs SystemManager::FixedUpdate until the fixed time catches up with the frame, and sets the delta time
        // to the remainder.
        void RunFixedUpdates();
        void EndLoop();
        // Also safe after a failed Init: every step checks what exists.
        void Shutdown();

        void SetupLogger();
        // False without a window, or when it was closed while opening.
        bool SetupWindow();
        void SetupEvents();
        // Creates the graphics API platform (mRendererPlatform). False when it is unavailable.
        bool SetupRenderer();
        // Registers every engine system (the ScriptSystem, then the RendererSystem drawing with mRendererPlatform)
        // and initializes the SystemManager. False when a system can't be created or the order has a cycle.
        bool SetupSystems();
        void SetupMemory();

    private:
        ApplicationConfiguration mConfig;
        bool mCloseRequested = false;
        Unique<IWindow> mWindow = nullptr;
        Unique<IRendererPlatform> mRendererPlatform = nullptr; // Lent to the RendererSystem, outlives the components
        RendererSystem* mRenderer = nullptr;                   // Owned by the SystemManager, for the viewport on resize

        EventDispatcher mEventDispatcher;
        InputState mInputState;

    private:
        static KeyboardKey ToApplicationKeyboardKey(WindowKeyboardKey key);
        static KeyboardKeyState ToApplicationKeyboardKeyState(WindowKeyboardKeyState keyState);
        static MouseButton ToApplicationMouseButton(WindowMouseButton mouseButton);
        static MouseButtonState ToApplicationMouseButtonState(WindowMouseButtonState mouseButtonState);
    };
}
