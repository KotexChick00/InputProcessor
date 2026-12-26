#include "ActiveAssert.hpp"
#include "ExitOnFailure.hpp"
#include "wx_integration/application/InputApplication.hpp"
#include "wx_integration/renderer/ShadowApplication.hpp"
#include "wx_integration/renderer/CascadedShadowApplication.hpp"
#include "wx_integration/renderer/ShadowMapFailureApplication.hpp"
#include "wx_integration/renderer/LightApplication.hpp"
#include "wx_integration/renderer/GltfMaterialApplication.hpp"
#include "wx_integration/renderer/TextureColorSpaceApplication.hpp"
#include "wx_integration/renderer/TextureSamplerApplication.hpp"
#include "wx_integration/renderer/NormalMapApplication.hpp"
#include "wx_integration/renderer/PbrMaterialApplication.hpp"
#include "wx_integration/renderer/EnvironmentApplication.hpp"
#include "wx_integration/renderer/SkyboxApplication.hpp"
#include "wx_integration/renderer/MsaaApplication.hpp"
#include "wx_integration/renderer/CullingApplication.hpp"
#include "wx_integration/renderer/SkinningApplication.hpp"
#include "wx_integration/application/ResizeApplication.hpp"
#include "wx_integration/application/LifecycleApplication.hpp"
#include "wx_integration/application/GpuReleaseApplication.hpp"
#include "wx_integration/application/InputEventApplication.hpp"
#ifdef INPUTPROCESSOR_BUILD_EDITOR
    #include "wx_integration/editor/EditorSceneApplication.hpp"
    #include "wx_integration/editor/EditorWindowApplication.hpp"
    #include "wx_integration/editor/EditorCommandApplication.hpp"
    #include "wx_integration/editor/EditorCameraApplication.hpp"
    #include "wx_integration/editor/EditorFieldsApplication.hpp"
    #include "wx_integration/editor/EditorHierarchyApplication.hpp"
    #include "wx_integration/editor/EditorFileDialogApplication.hpp"
#endif
#include <cstdlib>
#include <iostream>

#ifdef INPUTPROCESSOR_BUILD_EDITOR
// One of the Editor's applications that work through a list of steps, in its real window.
template <typename TApplication>
static void CheckEditor(const char* title)
{
    CoreEngine::ApplicationConfiguration config{1100, 700, title};
    config.RendererConfig.DepthOptions.Enabled = true;
    config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
    config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
    auto* window = new Editor::WxEditorWindow(); // The application takes ownership
    config.WindowPlatformSpec = CoreEngine::WindowPlatformSpec::Injection;
    config.InjectedWindow = window;
    TApplication app(config, *window);
    app.Run();
    assert(app.checked);
}
#endif

int main() {
    ExitOnFailure();
    // The debug build of wxWidgets also reports its failed checks in a dialog
    wxSetAssertHandler([](const wxString& file, int line, const wxString& function, const wxString& condition, const wxString& message) {
        std::cerr << file.utf8_string() << ":" << line << ": wxWidgets check failed in " << function.utf8_string() << ": " << condition.utf8_string() << " " << message.utf8_string() << "\n";
        std::abort();
    });
    // Recreating the application exercises wxApp, renderer and GL resource lifetimes.
    for (int run = 0; run < 2; ++run) {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx integration check"};
        config.MaxFPS = 100;
        auto* window = new TrackingWindow();
        config.WindowPlatformSpec = CoreEngine::WindowPlatformSpec::Injection;
        config.InjectedWindow = window;
        InputApplication app(config, window, run == 1);
        app.Run();
        assert(app.frames == 3 && app.stopped);
    }

    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx shadow check"};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        ShadowApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx cascaded shadow check"};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        CascadedShadowApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx shadow map failure check"};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        auto* platform = new OversizedRendererPlatform(); // The application takes ownership
        config.RenderAPI = CoreEngine::RenderAPI::Injection;
        config.InjectedRendererPlatform = platform;
        ShadowMapFailureApplication app(config, platform);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx light check"};
        config.RendererConfig.ClearBufferColor = {0, 0, 0, 1};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        LightApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx glTF material check"};
        config.RendererConfig.ClearBufferColor = {0, 0, 0, 1};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        GltfMaterialApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx texture color space check"};
        TextureColorSpaceApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx texture sampler check"};
        TextureSamplerApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx normal map check"};
        config.RendererConfig.ClearBufferColor = {0, 0, 0, 1};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        NormalMapApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx PBR material check"};
        config.RendererConfig.ClearBufferColor = {0, 0, 0, 1};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        PbrMaterialApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx skybox check"};
        SkyboxApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx environment check"};
        EnvironmentApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx MSAA check"};
        config.RendererConfig.ClearBufferColor = {0, 0, 0, 1};
        MsaaApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx frustum culling check"};
        config.RendererConfig.ClearBufferColor = {0, 0, 0, 1};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        CullingApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx skinning check"};
        config.RendererConfig.ClearBufferColor = {0, 0, 0, 1};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        config.RendererConfig.CullFaceOptions.Enabled = true;
        SkinningApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx resize check"};
        config.RendererConfig.ClearBufferColor = {0, 0, 1, 1};
        ResizeApplication app(config);
        app.Run();
        assert(app.checked);
    }
    for (const LifecycleEnd end :
         {LifecycleEnd::NoRendererPlatform, LifecycleEnd::ThrowInInit, LifecycleEnd::ThrowInLoop, LifecycleEnd::Close})
    {
        LifecycleApplication::Check(end);
    }
    GpuReleaseApplication::Check();
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx input event check"};
        InputEventApplication app(config);
        app.Run();
        assert(app.checked);
    }
#ifdef INPUTPROCESSOR_BUILD_EDITOR
    {
        CoreEngine::ApplicationConfiguration config{1100, 700, "wx editor command check"};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        auto* window = new Editor::WxEditorWindow(); // The application takes ownership
        config.WindowPlatformSpec = CoreEngine::WindowPlatformSpec::Injection;
        config.InjectedWindow = window;
        EditorCommandApplication app(config, *window);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{1100, 700, "wx editor window check"};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        auto* window = new Editor::WxEditorWindow(); // The application takes ownership
        config.WindowPlatformSpec = CoreEngine::WindowPlatformSpec::Injection;
        config.InjectedWindow = window;
        EditorWindowApplication app(config, *window);
        app.Run();
        assert(app.checked);
    }
    CheckEditor<EditorCameraApplication>("wx editor camera check");
    CheckEditor<EditorFieldsApplication>("wx editor fields check");
    CheckEditor<EditorHierarchyApplication>("wx editor hierarchy check");
    CheckEditor<EditorFileDialogApplication>("wx editor file dialog check");
    {
        CoreEngine::ApplicationConfiguration config{1100, 700, "wx editor scene check"};
        auto* window = new AnsweringEditorWindow(); // The application takes ownership
        config.WindowPlatformSpec = CoreEngine::WindowPlatformSpec::Injection;
        config.InjectedWindow = window;
        EditorSceneApplication app(config, *window);
        app.Run();
        assert(app.checked);
    }
#endif
    std::cout
        << "wx application/input/resize/embedded texture/close/shadow/light/glTF material/texture color space/"
           "texture sampler/normal map/PBR material/skybox/environment/MSAA/frustum culling/skinning/resize/lifecycle/GPU release/input events/editor command/"
           "editor window/editor camera/editor fields/editor hierarchy/editor file dialog/editor scene integration PASS\n";
}
