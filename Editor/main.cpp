// CoreEngine Editor: builds a scene with Nodes and components, edited in the Hierarchy and Inspector panels, and drawn
// by the engine in the viewport. The editor has its own window (WxEditorWindow, written for the editor rather than the
// engine's WxWindow) given to the Application as its InjectedWindow.

#include <Editor/EditorApplication.hpp>
#include <Editor/Window/WxEditorWindow.hpp>
#include <iostream>
#include <stdexcept>

#ifdef _WIN32
// On a machine with two graphics cards, the NVIDIA and AMD drivers look for these names in the export table of the .exe
// and then run OpenGL on the discrete card. They must stay in this file: the linker drops them from a static library.
extern "C"
{
    __declspec(dllexport) unsigned long NvOptimusEnablement = 1;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

int main()
{
    try
    {
        CoreEngine::ApplicationConfiguration config{1600, 900, "CoreEngine Editor"};
        config.RendererConfig.ClearBufferColor = {0.17f, 0.18f, 0.2f, 1.0f};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;

        // Owned by the Application from here; the editor keeps a borrowed reference.
        auto* window = new Editor::WxEditorWindow();
        config.WindowPlatformSpec = CoreEngine::WindowPlatformSpec::Injection;
        config.InjectedWindow = window;

        Editor::EditorApplication editor(config, *window);
        editor.Run();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << "\n";
        return 1;
    }
    return 0;
}
