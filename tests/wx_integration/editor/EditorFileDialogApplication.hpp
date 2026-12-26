#pragma once
#include "EditorTestApplication.hpp"
#include <wx/choicdlg.h>
#include <wx/dnd.h>
#include <wx/filedlg.h>
#include <wx/modalhook.h>
#include <wx/msgdlg.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

// Answers every dialog of File > Open Model and File > Export, which would wait for the user, and notes what was asked.
class FileDialogAnswers : public wxModalDialogHook
{
public:
    FileDialogAnswers() { Register(); }

    std::optional<std::string> Path; // For the file dialog, UTF-8; none: Cancel
    int Filter = 0;                  // The format chosen in the save dialog
    std::optional<int> Scene;        // For "Open which one?"; none: Cancel
    int Reply = wxID_YES;            // To a question
    int FileDialogs = 0;
    std::vector<std::string> Messages; // Of the message boxes, in order

protected:
    int Enter(wxDialog* dialog) override
    {
        if (auto* file = dynamic_cast<wxFileDialog*>(dialog))
        {
            ++FileDialogs;
            if (!Path)
            {
                return wxID_CANCEL;
            }
            file->SetPath(wxString::FromUTF8(Path->c_str()));
            file->SetFilterIndex(Filter);
            return wxID_OK;
        }
        if (auto* message = dynamic_cast<wxMessageDialog*>(dialog))
        {
            Messages.push_back(message->GetMessage().utf8_string());
            return Reply;
        }
        if (auto* choice = dynamic_cast<wxSingleChoiceDialog*>(dialog))
        {
            if (!Scene)
            {
                return wxID_CANCEL;
            }
            // The dialog reads its list box when OK is pressed, which the hook stands in for
            choice->SetSelection(*Scene);
            return wxID_OK;
        }
        return wxID_CANCEL;
    }
};

// File > Export Scene and Export Selected Node with their questions, File > Open Model, and files dropped on the window.
class EditorFileDialogApplication : public EditorTestApplication
{
public:
    using EditorTestApplication::EditorTestApplication;

protected:
    std::vector<std::function<void()>> GetSteps() override
    {
        return {
            [this]() { MakeScene(); },
            [this]() { CheckExportFormats(); },
            [this]() { CheckCancelledExport(); },
            [this]() { CheckAddedExtension(); },
            [this]() { CheckCompanionQuestion(); },
            [this]() { CheckExportFailure(); },
            [this]() { CheckExportSelected(); },
            [this]() { CheckOpenModel(); },
            [this]() { CheckSceneChoice(); },
            [this]() { CheckDroppedFiles(); },
        };
    }

private:
    static std::filesystem::path GetFolder()
    {
        return std::filesystem::temp_directory_path() / "ip_editor_dialog_check";
    }

    static std::string GetPath(const std::string& name) { return (GetFolder() / name).string(); }

    static std::string ReadText(const std::string& name)
    {
        std::ifstream file(GetFolder() / name, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }

    static void WriteText(const std::string& name, const std::string& text)
    {
        std::ofstream(GetFolder() / name, std::ios::binary) << text;
    }

    static bool Exists(const std::string& name) { return std::filesystem::exists(GetFolder() / name); }

    static void Export() { ChooseMenu("File", "Export Scene..."); }

    void MakeScene()
    {
        std::filesystem::remove_all(GetFolder());
        std::filesystem::create_directories(GetFolder());
        NewScene();
        CreateNode(Editor::NodePreset::Cube, nullptr);
    }

    // The format is the one of the filter the user picked.
    void CheckExportFormats()
    {
        struct Format
        {
            int Filter;
            const char* Extension;
            const char* Start; // Of the file
            const char* Holds; // Anywhere in it
        };
        for (const Format& format :
             {Format{0, ".glb", "glTF", "JSON"},
              Format{1, ".gltf", "{", "\"asset\""},
              Format{2, ".stl", "InputProcessor binary STL", "unit=mm up=Z"},
              Format{3, ".stl", "InputProcessor binary STL", "unit=m up=Y"},
              Format{4, ".ply", "ply", "unit=m up=Y"},
              Format{5, ".ply", "ply", "unit=mm up=Z"},
              Format{6, ".obj", "#", "mtllib"}})
        {
            const std::string name = "format" + std::to_string(format.Filter) + format.Extension;
            FileDialogAnswers answers;
            answers.Path = GetPath(name);
            answers.Filter = format.Filter;
            Export();
            assert(answers.FileDialogs == 1 && answers.Messages.empty());
            const std::string text = ReadText(name);
            assert(text.starts_with(format.Start) && text.find(format.Holds) != std::string::npos);
        }
    }

    void CheckCancelledExport()
    {
        const auto count = []() {
            return std::distance(
                std::filesystem::directory_iterator(GetFolder()), std::filesystem::directory_iterator()
            );
        };
        const auto before = count();
        FileDialogAnswers answers; // NOLINT(misc-const-correctness): the hook writes into it
        Export();
        assert(answers.FileDialogs == 1 && answers.Messages.empty() && count() == before);
    }

    // The dialog asked before replacing the name it knows, not the one with the extension added.
    void CheckAddedExtension()
    {
        WriteText("part.stl", "older");
        FileDialogAnswers answers;
        answers.Path = GetPath("part");
        answers.Filter = 3;
        answers.Reply = wxID_NO;
        Export();
        assert(answers.Messages.size() == 1 && answers.Messages[0].find("part.stl") != std::string::npos);
        assert(ReadText("part.stl") == "older" && !Exists("part"));

        answers.Reply = wxID_YES;
        answers.Messages.clear();
        Export();
        assert(answers.Messages.size() == 1 && ReadText("part.stl").starts_with("InputProcessor binary STL"));
    }

    // Nor did it ask about what is written beside the chosen file.
    void CheckCompanionQuestion()
    {
        WriteText("car.mtl", "older");
        FileDialogAnswers answers;
        answers.Path = GetPath("car.obj");
        answers.Filter = 6;
        answers.Reply = wxID_NO;
        Export();
        assert(answers.Messages.size() == 1 && answers.Messages[0].find("car.mtl") != std::string::npos);
        assert(!Exists("car.obj") && ReadText("car.mtl") == "older");

        answers.Reply = wxID_YES;
        answers.Messages.clear();
        Export();
        assert(answers.Messages.size() == 1 && Exists("car.obj") && ReadText("car.mtl") != "older");

        // The model's own library, written again with it: the save dialog's question is enough
        answers.Messages.clear();
        Export();
        assert(answers.Messages.empty());
    }

    void CheckExportFailure()
    {
        WriteText("blocker", "a file, not a folder");
        FileDialogAnswers answers;
        answers.Path = GetPath("blocker/scene.glb");
        Export();
        assert(answers.Messages.size() == 1 && answers.Messages[0].starts_with("Couldn't export"));
    }

    void CheckExportSelected()
    {
        CoreEngine::Node* other = CreateNode(Editor::NodePreset::Empty, nullptr);
        assert(RenameNode(other, "Lamp"));
        FileDialogAnswers answers;
        answers.Path = GetPath("lamp.gltf");
        answers.Filter = 1;

        Select(nullptr);
        ChooseMenu("File", "Export Selected Node...");
        assert(answers.FileDialogs == 0 && !Exists("lamp.gltf"));
        assert(GetFrame()->GetStatusBar()->GetStatusText() == "Select the node to export first");

        Select(other);
        ChooseMenu("File", "Export Selected Node...");
        assert(answers.FileDialogs == 1 && answers.Messages.empty());
        const std::string text = ReadText("lamp.gltf");
        assert(text.find("\"Lamp\"") != std::string::npos && text.find("\"Cube\"") == std::string::npos);
    }

    void CheckOpenModel()
    {
        NewScene();
        FileDialogAnswers answers;
        ChooseMenu("File", "Open Model..."); // Cancelled
        assert(answers.FileDialogs == 1 && GetSceneRoot()->GetChildCount() == 0);

        answers.Path = GetPath("format0.glb");
        ChooseMenu("File", "Open Model...");
        assert(answers.Messages.empty() && GetSceneRoot()->GetChildCount() == 1 && GetSelected());

        WriteText("broken.glb", "not a model");
        answers.Path = GetPath("broken.glb");
        ChooseMenu("File", "Open Model...");
        assert(answers.Messages.size() == 1 && answers.Messages[0].starts_with("Couldn't open"));
        assert(GetSceneRoot()->GetChildCount() == 1);
    }

    // A file with several scenes asks which one.
    void CheckSceneChoice()
    {
        WriteText(
            "scenes.gltf",
            R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"name":"A","nodes":[0]},{"name":"B","nodes":[1,2]}],)"
            R"("nodes":[{"name":"InFirst"},{"name":"InSecond"},{"name":"AlsoSecond"}]})"
        );
        NewScene();
        FileDialogAnswers answers;
        answers.Path = GetPath("scenes.gltf");
        ChooseMenu("File", "Open Model..."); // No scene chosen: nothing is opened, and nothing went wrong
        assert(answers.Messages.empty() && GetSceneRoot()->GetChildCount() == 0);

        answers.Scene = 1;
        ChooseMenu("File", "Open Model...");
        // The model's own node, named after the file, holds the two nodes of the second scene
        const CoreEngine::Node* model = GetSceneRoot()->FindChild("scenes");
        assert(model && model->GetChildCount() == 2);
        assert(model->FindChild("InSecond") && model->FindChild("AlsoSecond") && !model->FindChild("InFirst"));
    }

    void CheckDroppedFiles()
    {
        NewScene();
        FileDialogAnswers answers; // NOLINT(misc-const-correctness): the hook writes into it
        const auto drop = [](std::initializer_list<std::string> paths) {
            auto* files = new wxString[paths.size()]; // The event deletes them
            int count = 0;
            for (const std::string& path : paths)
            {
                files[count++] = wxString::FromUTF8(path.c_str());
            }
            wxDropFilesEvent event(wxEVT_DROP_FILES, count, files);
            event.SetEventObject(GetFrame());
            GetFrame()->ProcessWindowEvent(event);
        };
        drop({GetPath("format0.glb"), GetPath("format6.obj")});
        assert(GetSceneRoot()->GetChildCount() == 2 && answers.Messages.empty());

        // One that can't be read doesn't stop the others
        drop({GetPath("broken.glb"), GetPath("format3.stl")});
        assert(GetSceneRoot()->GetChildCount() == 3);

        std::filesystem::remove_all(GetFolder());
    }
};
