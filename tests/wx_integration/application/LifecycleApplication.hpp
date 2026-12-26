#pragma once
#include "../../ActiveAssert.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Script/ScriptComponent.hpp>
#include <Window/Wx/WxWindow.hpp>
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// What happened to one application and its window, which are both gone when it is checked.
struct LifecycleLog
{
    std::vector<std::string> Events;
    std::string Frames; // The middle pixel of every frame shown: 'r' red, 'g' green
    int WindowCloses = 0;
    int WindowsDestroyed = 0;

    // A run of fixed steps counts once: how many there are depends on the time the frame took.
    void Add(const std::string& event)
    {
        if (event != "fixed" || Events.empty() || Events.back() != "fixed")
        {
            Events.push_back(event);
        }
    }
};

class LifecycleWindow : public CoreEngine::WxWindow
{
public:
    explicit LifecycleWindow(LifecycleLog& log)
        : mLog(log)
    { }
    ~LifecycleWindow() override { ++mLog.WindowsDestroyed; }

    void Close() override
    {
        ++mLog.WindowCloses;
        WxWindow::Close();
    }

    void SwapBuffers() override
    {
        std::array<GLint, 4> viewport{};
        glGetIntegerv(GL_VIEWPORT, viewport.data());
        unsigned char pixel[4] = {};
        glReadPixels(viewport[2] / 2, viewport[3] / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        const bool red = pixel[0] > 240 && pixel[1] < 15;
        const bool green = pixel[1] > 240 && pixel[0] < 15;
        mLog.Frames += red ? 'r' : green ? 'g' : '?';
        mLog.Add("swap");
        WxWindow::SwapBuffers();
    }

private:
    LifecycleLog& mLog;
};

static void PaintMesh(CoreEngine::MeshComponent& mesh, const CoreEngine::ColorRGBA& color)
{
    mesh.EditMeshData([&color](CoreEngine::MeshData& data) { data.Colors.assign(data.Positions.size(), color); });
}

// Paints its mesh green in every Update.
class LifecycleScript : public CoreEngine::Script
{
public:
    explicit LifecycleScript(LifecycleLog& log)
        : mLog(log)
    { }
    void OnCreate() override { mLog.Add("create"); }
    void OnFixedUpdate(float) override { mLog.Add("fixed"); }
    void OnUpdate(float) override
    {
        mLog.Add("update");
        PaintMesh(*GetComponent<CoreEngine::MeshComponent>(), CoreEngine::ColorRGBA(0.f, 1.f, 0.f));
    }
    // At shutdown the components and the GL context are still there
    void OnDestroy() override
    {
        const CoreEngine::MeshComponent* mesh = GetComponent<CoreEngine::MeshComponent>();
        assert(mesh != nullptr && mesh->IsUploaded());
        assert(glIsBuffer(mesh->GetIndexBuffer()->GetIndexBufferId()) == GL_TRUE);
        mLog.Add("destroy");
    }

private:
    LifecycleLog& mLog;
};

// How an application ends.
enum class LifecycleEnd
{
    NoRendererPlatform,
    ThrowInInit,
    ThrowInLoop,
    Close
};

// The order of a frame and of the shutdown with a real window and context, also when Init fails or the client throws:
// the window is closed and freed once, the scripts end once, and nothing is left for the next application.
class LifecycleApplication : public CoreEngine::Application
{
public:
    LifecycleApplication(CoreEngine::ApplicationConfiguration& config, LifecycleLog& log, LifecycleEnd end)
        : Application(config)
        , mLog(log)
        , mEnd(end)
    { }

    static void Check(LifecycleEnd end)
    {
        LifecycleLog log;
        CoreEngine::ApplicationConfiguration config{320, 240, "wx lifecycle check"};
        config.MaxFPS = 100;
        config.FixedDeltaTime = 0.001f; // Every frame has fixed steps: it takes 10 ms
        config.WindowPlatformSpec = CoreEngine::WindowPlatformSpec::Injection;
        config.InjectedWindow = new LifecycleWindow(log); // The application takes ownership
        if (end == LifecycleEnd::NoRendererPlatform)
        {
            config.RenderAPI = CoreEngine::RenderAPI::Injection; // And injects none
        }

        std::string thrown;
        {
            LifecycleApplication app(config, log, end);
            try
            {
                app.Run();
            }
            catch (const std::logic_error& error)
            {
                thrown = error.what();
            }
            catch (const std::runtime_error&)
            {
                thrown = "runtime error";
            }
        }

        std::cout << "  lifecycle " << static_cast<int>(end) << ":";
        for (const std::string& event : log.Events)
        {
            std::cout << " " << event;
        }
        std::cout << " | " << log.Frames << "\n";

        assert(log.WindowCloses == 1 && log.WindowsDestroyed == 1);
        assert(CoreEngine::ECS::EntityManager::GetInstance().GetAliveCount() == 0);
        assert(CoreEngine::ECS::SystemManager::GetInstance().GetSystemCount() == 0);

        using Events = std::vector<std::string>;
        switch (end)
        {
        case LifecycleEnd::NoRendererPlatform:
            // No client hook runs for an application that never was initialized
            assert(thrown == "runtime error" && log.Events.empty() && log.Frames.empty());
            break;
        case LifecycleEnd::ThrowInInit:
            // The script never ran, so it isn't destroyed
            assert(thrown == "init" && (log.Events == Events{"init", "client shutdown"}));
            break;
        case LifecycleEnd::ThrowInLoop:
            assert(thrown == "loop" && log.Frames == "gg");
            assert((
                log.Events ==
                Events{
                    "init",
                    "create",
                    "fixed",
                    "loop",
                    "update",
                    "swap",
                    "fixed",
                    "loop",
                    "update",
                    "swap",
                    "fixed",
                    "loop",
                    "client shutdown",
                    "destroy"}
            ));
            break;
        case LifecycleEnd::Close:
            // The client paints red and the script green, before the picture is drawn. Disabled in frames 3 and 4
            assert(thrown.empty() && log.Frames == "ggrrgg");
            assert((
                log.Events ==
                Events{
                    "init",   "create", "fixed",           "loop",   "update", "swap",
                    "fixed",  "loop",   "update",          "swap",   "fixed",  "loop",
                    "swap", // Disabled by the client, after the fixed steps
                    "loop",   "swap",
                    "loop", // Enabled again, after the fixed steps
                    "update", "swap",   "fixed",
                    "loop", // Asks to close: the frame is still finished
                    "update", "swap",   "client shutdown", "destroy"}
            ));
            break;
        }
    }

    void OnInitClient() override
    {
        mLog.Add("init");
        CoreEngine::MeshData quad;
        quad.Positions = {{-1.f, -1.f, 0.f}, {1.f, -1.f, 0.f}, {1.f, 1.f, 0.f}, {-1.f, 1.f, 0.f}};
        quad.Colors.assign(4, CoreEngine::ColorRGBA(1.f, 0.f, 0.f));
        quad.Indices = {0, 1, 2, 0, 2, 3};
        mActor = CoreEngine::ECS::CreateActor();
        mActor.AddComponent<CoreEngine::MeshComponent>(std::move(quad));
        CoreEngine::ScriptComponent::AddTo<LifecycleScript>(mActor, mLog);
        if (mEnd == LifecycleEnd::ThrowInInit)
        {
            throw std::logic_error("init");
        }
    }

    void OnLoopClient() override
    {
        mLog.Add("loop");
        ++mFrame;
        PaintMesh(*mActor.GetComponent<CoreEngine::MeshComponent>(), CoreEngine::ColorRGBA(1.f, 0.f, 0.f));
        if (mEnd == LifecycleEnd::ThrowInLoop && mFrame == 3)
        {
            throw std::logic_error("loop");
        }
        auto* scripts = mActor.GetComponent<CoreEngine::ScriptComponent>();
        if (mFrame == 3)
        {
            scripts->SetEnabled(false);
        }
        if (mFrame == 5)
        {
            scripts->SetEnabled(true);
        }
        if (mFrame == 6)
        {
            RequestClose();
        }
        assert(mFrame <= 6);
    }

    void OnShutdownClient() override { mLog.Add("client shutdown"); }

private:
    LifecycleLog& mLog;
    LifecycleEnd mEnd;
    CoreEngine::ECS::Actor mActor;
    int mFrame = 0;
};
