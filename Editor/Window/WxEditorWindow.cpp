#include <Editor/Window/WxEditorViewportCanvas.hpp>
#include <Editor/Window/WxEditorWindow.hpp>
#include <Editor/EditorApplication.hpp>
#include <Editor/Panels/HierarchyPanel.hpp>
#include <Editor/Panels/InspectorPanel.hpp>
#include <Editor/Panels/LightingPanel.hpp>
#include <Editor/Panels/AnimatorPanel.hpp>
#include <Editor/Panels/AnimationPanel.hpp>
#include <Editor/Scene/ModelExport.hpp>
#include <Editor/Scene/NodePresets.hpp>
#include <Window/IWindowVisitor.hpp>
#include <Logger/Logger.hpp>

#include <wx/wx.h>
#include <wx/aui/aui.h>
#include <wx/evtloop.h>
#include <wx/tglbtn.h>
#include <wx/notebook.h>
#include <wx/choicdlg.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <stdexcept>

namespace Editor
{
    namespace
    {
        // Required by wxWidgets when no host wxApp exists (wxEntryStart needs an app object).
        class WxEditorApp : public wxApp
        {
        public:
            bool OnInit() override { return true; }
        };

        enum MenuID
        {
            ID_OpenModel = wxID_HIGHEST + 1,
            ID_ExportScene,
            ID_ExportSelected,
            ID_Rename,
            ID_Delete,
            ID_Focus,
            ID_ResetCamera,
            ID_ShowGrid,
            ID_ShowLighting,
            ID_ShowAnimation,
            ID_ToolFirst, // Move, Rotate, Scale (GizmoMode order)
            ID_ToolLast = ID_ToolFirst + 2,
            ID_CreateFirst, // One ID per NodePreset from here
        };

        // Width in pixels of the right status bar field (FPS and frame time); the message field takes the rest
        constexpr int FrameStatisticsFieldWidth = 200;

        const char* const ControlsHelp = "Viewport: RMB + mouse look, WASD move, Q/E down/up, Shift faster | MMB orbit, Shift + MMB pan, "
                                         "wheel zoom | LMB select / drag handles (Ctrl snaps) | W move, E rotate, R scale, F focus, Del delete";
        const char* const ModelWildcard = "3D models (*.gltf;*.glb;*.fbx;*.obj;*.dae;*.3ds;*.stl;*.ply)|*.gltf;*.glb;*.fbx;*.obj;*.dae;*.3ds;*.stl;*.ply|All files (*.*)|*.*";
        // ModelExport::Resolve takes the index of a type in this order
        const char* const ExportWildcard =
            "glTF Binary (*.glb)|*.glb|glTF (*.gltf)|*.gltf|"
            "STL for 3D printing, mm, Z up (*.stl)|*.stl|STL, m, Y up (*.stl)|*.stl|"
            "PLY, m, Y up (*.ply)|*.ply|PLY, mm, Z up (*.ply)|*.ply|"
            "OBJ, m, Y up (*.obj)|*.obj";
        const char* const ToolLabels[3] = {"Move (W)", "Rotate (E)", "Scale (R)"};
    }

    WxEditorWindow::WxEditorWindow()
        : mKeyboard(std::make_unique<WxEditorKeyboardInput>())
        , mMouse(std::make_unique<WxEditorMouseInput>())
    {
    }

    WxEditorWindow::~WxEditorWindow()
    {
        mEditor = nullptr;
        if (mAui)
        {
            mAui->UnInit();
            mAui.reset();
        }
        delete mGLContext;
        mGLContext = nullptr;
        if (mFrame)
        {
            // Queued refreshes would run on a deleted window.
            mFrame->DeletePendingEvents();
            mFrame->Destroy(); // Also destroys the canvas and the panels
            mFrame = nullptr;
            mCanvas = nullptr;
            mHierarchy = nullptr;
            mInspector = nullptr;
            mLighting = nullptr;
            mAnimationBook = nullptr;
            mAnimator = nullptr;
            mAnimation = nullptr;
        }
        mEventLoopActivator.reset();
        mEventLoop.reset();
        if (mOwnsWxApp)
        {
            wxTheApp->OnExit();
            wxEntryCleanup();
            mOwnsWxApp = false;
        }
    }

    void WxEditorWindow::Init(const CoreEngine::WindowConfiguration& config)
    {
        if (!wxTheApp)
        {
            wxApp::SetInstance(new WxEditorApp());
            int argc = 0;
            char** argv = nullptr;
            if (!wxEntryStart(argc, argv))
            {
                throw std::runtime_error("Failed to initialize wxWidgets");
            }
            mOwnsWxApp = true;
            if (!wxTheApp->CallOnInit())
            {
                throw std::runtime_error("Failed to initialize the wxApp");
            }
        }
        if (!wxEventLoopBase::GetActive())
        {
            mEventLoop = std::make_unique<wxEventLoop>();
            mEventLoopActivator = std::make_unique<wxEventLoopActivator>(mEventLoop.get());
        }

        mFrame = new wxFrame(nullptr, wxID_ANY, wxString::FromUTF8(config.Title.c_str()));
        mFrame->SetClientSize(static_cast<int>(config.Width), static_cast<int>(config.Height));
        mFrame->Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& event)
        {
            // The Application ends its loop, releases the GPU resources, then deletes this window.
            if (!event.CanVeto() || ConfirmDiscardScene())
            {
                Close();
            }
            if (event.CanVeto())
            {
                event.Veto();
            }
        });

        wxGLAttributes display;
        display.PlatformDefaults().RGBA().DoubleBuffer().Depth(24).Stencil(8).EndList();
        if (!wxGLCanvas::IsDisplaySupported(display))
        {
            throw std::runtime_error("Required OpenGL display format is unavailable");
        }

        mAui = std::make_unique<wxAuiManager>(mFrame);
        mCanvas = new WxEditorViewportCanvas(*this, mFrame, display);
        mHierarchy = new HierarchyPanel(mFrame);
        mInspector = new InspectorPanel(mFrame);
        mLighting = new LightingPanel(mFrame);
        mAnimationBook = new wxNotebook(mFrame, wxID_ANY);
        mAnimator = new AnimatorPanel(mAnimationBook);
        mAnimation = new AnimationPanel(mAnimationBook);
        mAnimationBook->AddPage(mAnimator, "Animator", true);
        mAnimationBook->AddPage(mAnimation, "Animation");
        // Double click on a state of the graph: edit its clip.
        mAnimator->SetOpenClipCallback([this](const Shared<CoreEngine::AnimationClip>& clip)
        {
            mAnimation->ShowClip(clip);
            mAnimationBook->SetSelection(1);
        });
        mAui->AddPane(CreateToolBar(), wxAuiPaneInfo().Name("Tools").Top().CaptionVisible(false).PaneBorder(false).Floatable(false).Movable(false).Gripper(false).Resizable(false).CloseButton(false));
        mAui->AddPane(mCanvas, wxAuiPaneInfo().Name("Viewport").CenterPane());
        mAui->AddPane(mHierarchy, wxAuiPaneInfo().Name("Hierarchy").Caption("Hierarchy").Left().BestSize(260, -1).MinSize(180, 120).CloseButton(false));
        mAui->AddPane(mInspector, wxAuiPaneInfo().Name("Inspector").Caption("Inspector").Right().Position(0).BestSize(360, -1).MinSize(260, 120).CloseButton(false));
        // Under the Inspector, shown / hidden by View > Lighting
        mAui->AddPane(mLighting, wxAuiPaneInfo().Name("Lighting").Caption("Lighting").Right().Position(1).BestSize(360, 260).MinSize(260, 120).CloseButton(false));
        // Under the viewport, shown / hidden by View > Animation
        mAui->AddPane(mAnimationBook, wxAuiPaneInfo().Name("Animation").Caption("Animation").Bottom().BestSize(-1, 300).MinSize(400, 160).CloseButton(false));
        CreateMenuBar();
        // Two fields: the message, and the frame statistics (EditorApplication::OnLoopClient)
        mFrame->CreateStatusBar(2);
        const int statusWidths[] = { -1, FrameStatisticsFieldWidth };
        mFrame->SetStatusWidths(2, statusWidths);
        mFrame->SetStatusText(ControlsHelp);
        mAui->Update();

        wxGLContextAttrs context;
        context.PlatformDefaults().CoreProfile().OGLVersion(4, 1).ForwardCompatible().EndList();
        mGLContext = new wxGLContext(mCanvas, nullptr, &context);
        if (!mGLContext->IsOK())
        {
            throw std::runtime_error("Failed to create the OpenGL 4.1 Core context");
        }

        // Larger than the screen: maximized instead, so the title and menu bars stay visible.
        const wxRect workArea = wxGetClientDisplayRect();
        if (mFrame->GetSize().x > workArea.width || mFrame->GetSize().y > workArea.height)
        {
            mFrame->Maximize();
        }
        else
        {
            mFrame->Centre();
        }
        mFrame->Show();
        mCanvas->SetFocus();
        if (!mCanvas->SetCurrent(*mGLContext) || !gladLoadGL())
        {
            throw std::runtime_error("Failed to load the OpenGL functions");
        }
        mStartTime = std::chrono::steady_clock::now();
    }

    void WxEditorWindow::CreateMenuBar()
    {
        auto* file = new wxMenu();
        file->Append(wxID_NEW, "&New Scene\tCtrl+N");
        file->Append(ID_OpenModel, "&Open Model...\tCtrl+O");
        file->Append(ID_ExportScene, "&Export Scene...\tCtrl+E");
        file->Append(ID_ExportSelected, "Export &Selected Node...\tCtrl+Shift+E");
        file->AppendSeparator();
        file->Append(wxID_EXIT, "E&xit");

        // No accelerators for Del / F2 / F: they would be taken from the text fields of the panels.
        auto* edit = new wxMenu();
        edit->Append(wxID_UNDO, "&Undo\tCtrl+Z");
        edit->Append(wxID_REDO, "&Redo\tCtrl+Y");
        edit->AppendSeparator();
        edit->Append(ID_Rename, "&Rename (F2 in Hierarchy)");
        edit->Append(ID_Delete, "&Delete (Del)");

        auto* create = new wxMenu();
        for (int preset = 0; preset < static_cast<int>(NodePreset::Count); ++preset)
        {
            create->Append(ID_CreateFirst + preset, GetNodePresetName(static_cast<NodePreset>(preset)));
            if (static_cast<NodePreset>(preset) == NodePreset::Cylinder)
            {
                create->AppendSeparator();
            }
        }

        auto* tools = new wxMenu();
        for (int tool = 0; tool < 3; ++tool)
        {
            tools->AppendRadioItem(ID_ToolFirst + tool, ToolLabels[tool]);
        }

        auto* view = new wxMenu();
        view->Append(ID_Focus, "&Focus Selected (F)");
        view->Append(ID_ResetCamera, "&Reset Camera");
        view->AppendSeparator();
        view->AppendCheckItem(ID_ShowGrid, "Show &Grid")->Check(true);
        view->AppendCheckItem(ID_ShowLighting, "&Lighting")->Check(true);
        view->AppendCheckItem(ID_ShowAnimation, "&Animation")->Check(true);

        auto* menuBar = new wxMenuBar();
        menuBar->Append(file, "&File");
        menuBar->Append(edit, "&Edit");
        menuBar->Append(create, "&Create");
        menuBar->Append(tools, "&Tools");
        menuBar->Append(view, "&View");
        mFrame->SetMenuBar(menuBar);
        mFrame->Bind(wxEVT_MENU, &WxEditorWindow::OnMenu, this);

        // Model files dropped on the window are opened like File > Open Model.
        mFrame->DragAcceptFiles(true);
        mFrame->Bind(wxEVT_DROP_FILES, [this](wxDropFilesEvent& event)
        {
            if (mEditor == nullptr)
            {
                return;
            }
            for (int i = 0; i < event.GetNumberOfFiles(); ++i)
            {
                mEditor->ImportModel(event.GetFiles()[i].utf8_string());
            }
        });
    }

    wxWindow* WxEditorWindow::CreateToolBar()
    {
        auto* bar = new wxPanel(mFrame);
        auto* sizer = new wxBoxSizer(wxHORIZONTAL);
        for (int tool = 0; tool < 3; ++tool)
        {
            wxToggleButton* button = new wxToggleButton(bar, ID_ToolFirst + tool, ToolLabels[tool]);
            button->Bind(wxEVT_TOGGLEBUTTON, [this, tool](wxCommandEvent&)
            {
                if (mEditor != nullptr)
                {
                    mEditor->SetGizmoMode(static_cast<GizmoMode>(tool));
                }
                else
                {
                    ShowGizmoMode(GizmoMode::Translate);
                }
            });
            mToolButtons[tool] = button;
            sizer->Add(button, 0, wxALL, 3);
        }
        bar->SetSizerAndFit(sizer);
        return bar;
    }

    void WxEditorWindow::ShowGizmoMode(GizmoMode mode)
    {
        const int selected = static_cast<int>(mode);
        for (int tool = 0; tool < 3; ++tool)
        {
            if (mToolButtons[tool] != nullptr)
            {
                mToolButtons[tool]->SetValue(tool == selected);
            }
        }
        if (mFrame != nullptr && mFrame->GetMenuBar() != nullptr)
        {
            mFrame->GetMenuBar()->Check(ID_ToolFirst + selected, true);
        }
    }

    void WxEditorWindow::OnMenu(wxCommandEvent& event)
    {
        const int id = event.GetId();
        if (id == wxID_EXIT)
        {
            mFrame->Close(); // Asks like the close button
            return;
        }
        if (id == ID_ShowLighting)
        {
            mAui->GetPane("Lighting").Show(event.IsChecked());
            mAui->Update();
            return;
        }
        if (id == ID_ShowAnimation)
        {
            mAui->GetPane("Animation").Show(event.IsChecked());
            mAui->Update();
            if (!event.IsChecked())
            {
                mAnimation->EndPreview(); // Its Stop button is gone
            }
            return;
        }
        if (mEditor == nullptr)
        {
            return;
        }
        if (id == wxID_UNDO || id == wxID_REDO)
        {
            StepHistory(id == wxID_REDO);
            return;
        }
        FinishDrag(); // The keys of a command work while the mouse drags something

        if (id == wxID_NEW)
        {
            if (ConfirmDiscardScene())
            {
                mEditor->NewScene();
            }
        }
        else if (id == ID_OpenModel)
        {
            wxFileDialog dialog(mFrame, "Open Model", wxEmptyString, wxEmptyString, ModelWildcard, wxFD_OPEN | wxFD_FILE_MUST_EXIST);
            if (dialog.ShowModal() == wxID_OK)
            {
                const wxString path = dialog.GetPath();
                if (!mEditor->ImportModel(std::string(path.ToUTF8().data())))
                {
                    wxMessageBox(wxString::Format("Couldn't open '%s'. See the log for details.", path), "Open Model", wxOK | wxICON_WARNING, mFrame);
                }
            }
        }
        else if (id == ID_ExportScene)
        {
            ShowExportDialog(false);
        }
        else if (id == ID_ExportSelected)
        {
            ShowExportDialog(true);
        }
        else if (id == ID_Rename)
        {
            mHierarchy->BeginRename(mEditor->GetSelected());
        }
        else if (id == ID_Delete)
        {
            mEditor->DeleteNode(mEditor->GetSelected());
        }
        else if (id == ID_Focus)
        {
            mEditor->FocusSelected();
        }
        else if (id == ID_ResetCamera)
        {
            mEditor->ResetCamera();
        }
        else if (id == ID_ShowGrid)
        {
            mEditor->SetGridVisible(event.IsChecked());
        }
        else if (id >= ID_ToolFirst && id <= ID_ToolLast)
        {
            mEditor->SetGizmoMode(static_cast<GizmoMode>(id - ID_ToolFirst));
        }
        else if (id >= ID_CreateFirst && id < ID_CreateFirst + static_cast<int>(NodePreset::Count))
        {
            mEditor->CreateNode(static_cast<NodePreset>(id - ID_CreateFirst), nullptr);
        }
    }

    void WxEditorWindow::StepHistory(bool redo)
    {
        // Text that is still being typed is taken back by its own field. Once the scene has it, the field isn't
        // "modified" any more, although it could go on undoing.
        auto* text = dynamic_cast<wxTextCtrl*>(wxWindow::FindFocus());
        if (text != nullptr && text->IsModified() && (redo ? text->CanRedo() : text->CanUndo()))
        {
            // It knows a single step: a second Undo would bring the typed text back, which is what Redo is for
            const bool isUndone = text == mUndoneField && text->GetValue().utf8_string() == mUndoneText;
            if (isUndone == redo)
            {
                redo ? text->Redo() : text->Undo();
                mUndoneField = redo ? nullptr : text;
                mUndoneText = text->GetValue().utf8_string();
                return;
            }
        }
        redo ? mEditor->Redo() : mEditor->Undo();
    }

    void WxEditorWindow::ShowHistory(const std::string& undoName, const std::string& redoName)
    {
        // Never disabled: a disabled item would keep its keys from the text fields
        const auto show = [this](int id, const wxString& command, wxString name, const wxString& keys) {
            name.Replace("\t", " "); // The keys come after the first tab
            wxMenuItem* item = mFrame->GetMenuBar()->FindItem(id);
            item->SetItemLabel((command + " " + wxControl::EscapeMnemonics(name)).Trim() + "\t" + keys);
        };
        show(wxID_UNDO, "&Undo", wxString::FromUTF8(undoName), "Ctrl+Z");
        show(wxID_REDO, "&Redo", wxString::FromUTF8(redoName), "Ctrl+Y");
    }

    bool WxEditorWindow::ConfirmDiscardScene()
    {
        if (mEditor == nullptr)
        {
            return true;
        }
        FinishDrag(); // It may be the only edit
        FinishEditing();
        return !mEditor->IsSceneChanged() || AskDiscardScene();
    }

    bool WxEditorWindow::AskDiscardScene()
    {
        return wxMessageBox(
                   "The scene has changes that are not in an exported file. Discard them?",
                   "Discard Scene",
                   wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION,
                   mFrame
               ) == wxYES;
    }

    std::optional<size_t> WxEditorWindow::AskForScene(const std::vector<std::string>& names, size_t defaultScene)
    {
        wxArrayString choices;
        for (const std::string& name : names)
        {
            choices.Add(wxString::FromUTF8(name.c_str()));
        }
        wxSingleChoiceDialog dialog(mFrame, "This file has several scenes. Open which one?", "Open Model", choices);
        dialog.SetSelection(static_cast<int>(defaultScene));
        if (dialog.ShowModal() != wxID_OK)
        {
            return std::nullopt;
        }
        return static_cast<size_t>(dialog.GetSelection());
    }

    void WxEditorWindow::ShowExportDialog(bool onlySelected)
    {
        const CoreEngine::Node* selected = mEditor->GetSelected();
        if (onlySelected && selected == nullptr)
        {
            SetStatusText("Select the node to export first");
            return;
        }
        const wxString title = onlySelected ? "Export Selected Node" : "Export Scene";
        const std::string name = onlySelected ? ModelExport::GetFileName(selected->GetName()) : "scene";
        wxFileDialog dialog(
            mFrame,
            title,
            wxEmptyString,
            wxString::FromUTF8(name.c_str()),
            ExportWildcard,
            wxFD_SAVE | wxFD_OVERWRITE_PROMPT
        );
        if (dialog.ShowModal() != wxID_OK)
        {
            return;
        }
        const std::string chosen(dialog.GetPath().ToUTF8().data());
        const ModelExport::Target target = ModelExport::Resolve(chosen, dialog.GetFilterIndex());
        const std::string& file = target.File;
        const wxString path = wxString::FromUTF8(file.c_str());
        // The dialog asked before replacing the file it knows of, not the one with the extension added.
        if (file != chosen && wxFileExists(path) &&
            wxMessageBox(
                wxString::Format("'%s' already exists. Replace it?", path), title, wxYES_NO | wxICON_QUESTION, mFrame
            ) != wxYES)
        {
            return;
        }
        // Nor did it ask about the files and folders written beside it (the .mtl of an .obj, the .bin of a .gltf...).
        const std::vector<std::string> replaced = ModelExport::FindReplaced(file);
        if (!replaced.empty())
        {
            wxString names;
            for (const std::string& name : replaced)
            {
                // A folder stays: only the files of the same names in it are overwritten.
                const wxString entry = wxString::FromUTF8(name.c_str());
                const bool isFolder = wxDirExists(wxFileName(path).GetPathWithSep() + entry);
                names += "\n" + (isFolder ? "files in the folder " + entry : entry);
            }
            if (wxMessageBox(
                    wxString::Format("Exporting to '%s' may replace:\n%s\n\nExport anyway?", path, names),
                    title,
                    wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION,
                    mFrame
                ) != wxYES)
            {
                return;
            }
        }
        if (!(onlySelected ? mEditor->ExportSelected(file, target.Mesh) : mEditor->ExportScene(file, target.Mesh)))
        {
            wxMessageBox(
                wxString::Format("Couldn't export '%s'. See the log for details.", path),
                title,
                wxOK | wxICON_WARNING,
                mFrame
            );
        }
    }

    void WxEditorWindow::PollEvents()
    {
        wxTheApp->ProcessPendingEvents();
        wxEventLoopBase* loop = wxEventLoopBase::GetActive();
        while (!mShouldClose && loop && loop->Pending())
        {
            loop->Dispatch();
        }
        wxTheApp->ProcessIdle();
        if (mCanvas && mGLContext)
        {
            mCanvas->SetCurrent(*mGLContext);
        }
    }

    void WxEditorWindow::SwapBuffers()
    {
        if (mCanvas && mGLContext)
        {
            mCanvas->SwapBuffers();
        }
    }

    void WxEditorWindow::OnMouseMoveEventCallback(std::function<void(const CoreEngine::WindowMouseMoveEventContext&)> callback)
    {
        mMouseMoveCallback = std::move(callback);
    }

    void WxEditorWindow::OnMouseButtonEventCallback(std::function<void(const CoreEngine::WindowMouseButtonEventContext&)> callback)
    {
        mMouseButtonCallback = std::move(callback);
    }

    void WxEditorWindow::OnKeyboardEventCallback(std::function<void(const CoreEngine::WindowKeyboardKeyEventContext&)> callback)
    {
        mKeyboardCallback = std::move(callback);
    }

    void WxEditorWindow::OnMouseSrollEventCallback(std::function<void(const CoreEngine::WindowMouseScrollEventContext&)> callback)
    {
        mMouseScrollCallback = std::move(callback);
    }

    void WxEditorWindow::OnWindowReiszeEventCallback(std::function<void(const CoreEngine::WindowSizeEventContext&)> callback)
    {
        mResizeCallback = std::move(callback);
        if (mCanvas && mResizeCallback)
        {
            const wxSize size = mCanvas->GetFramebufferSize();
            mResizeCallback({static_cast<unsigned int>(size.x), static_cast<unsigned int>(size.y)});
        }
    }

    CoreEngine::InputState WxEditorWindow::GetInput() const
    {
        return {mKeyboard.get(), mMouse.get()};
    }

    float WxEditorWindow::GetCurrentSeconds()
    {
        return std::chrono::duration<float>(std::chrono::steady_clock::now() - mStartTime).count();
    }

    void WxEditorWindow::Accept(CoreEngine::IWindowVisitor* visitor)
    {
        visitor->Visit(this);
    }

    void WxEditorWindow::EndFrame()
    {
        mKeyboard->Update();
        mMouse->Update();
    }

    void WxEditorWindow::AttachEditor(EditorApplication* editor)
    {
        mEditor = editor;
        mHierarchy->SetEditor(editor);
        mInspector->SetEditor(editor);
        mLighting->SetEditor(editor);
        mAnimator->SetEditor(editor);
        mAnimation->SetEditor(editor);
        RefreshScene();
    }

    void WxEditorWindow::DetachEditor()
    {
        mEditor = nullptr;
        if (mHierarchy)
        {
            mHierarchy->SetEditor(nullptr);
        }
        if (mInspector)
        {
            mInspector->SetEditor(nullptr);
        }
        if (mLighting)
        {
            mLighting->SetEditor(nullptr);
        }
        if (mAnimator)
        {
            mAnimator->SetEditor(nullptr);
        }
        if (mAnimation)
        {
            mAnimation->SetEditor(nullptr);
        }
    }

    void WxEditorWindow::RefreshScene()
    {
        if (mSceneRefreshQueued || mFrame == nullptr)
        {
            return;
        }
        // Deferred: the request may come from a tree or grid event whose control is still being used.
        mSceneRefreshQueued = true;
        mFrame->CallAfter([this]()
        {
            mSceneRefreshQueued = false;
            mHierarchy->Rebuild();
            mInspector->Rebuild();
            mAnimator->Rebuild();
            mAnimation->Rebuild();
        });
    }

    void WxEditorWindow::RefreshSelection()
    {
        if (mHierarchy)
        {
            mHierarchy->ShowSelection();
        }
        RefreshInspector();
    }

    void WxEditorWindow::RefreshInspector()
    {
        if (mInspectorRefreshQueued || mFrame == nullptr)
        {
            return;
        }
        mInspectorRefreshQueued = true;
        mFrame->CallAfter([this]()
        {
            mInspectorRefreshQueued = false;
            mInspector->Rebuild();
            mAnimator->Rebuild();
            mAnimation->Rebuild();
        });
    }

    void WxEditorWindow::NodeRemoving(const CoreEngine::Node& node)
    {
        if (mInspector != nullptr)
        {
            mInspector->NodeRemoving(node);
        }
        if (mAnimator != nullptr)
        {
            mAnimator->NodeRemoving(node);
            mAnimation->NodeRemoving(node);
        }
    }

    void WxEditorWindow::FinishEditing()
    {
        mInspector->FinishEditing();
        mAnimator->FinishEditing();
    }

    bool WxEditorWindow::IsDraggingKey() const
    {
        return mAnimation->IsDraggingKey();
    }

    void WxEditorWindow::FinishDrag()
    {
        mEditor->FinishDrag();
        mAnimation->FinishDrag();
    }

    void WxEditorWindow::TickAnimationPanels(float frameTime)
    {
        if (mAnimator == nullptr || !mAui->GetPane("Animation").IsShown())
        {
            return;
        }
        mAnimator->Tick();
        mAnimation->Tick(frameTime);
    }

    void WxEditorWindow::SetStatusText(const std::string& text)
    {
        if (mFrame)
        {
            mFrame->SetStatusText(wxString::FromUTF8(text.c_str()));
        }
    }

    void WxEditorWindow::SetFrameStatisticsText(const std::string& text)
    {
        if (mFrame)
        {
            mFrame->SetStatusText(wxString::FromUTF8(text.c_str()), 1);
        }
    }

    glm::vec2 WxEditorWindow::GetViewportSize() const
    {
        if (mCanvas == nullptr)
        {
            return glm::vec2(0.0f);
        }
        const wxSize size = mCanvas->GetClientSize();
        return glm::vec2(static_cast<float>(size.x), static_cast<float>(size.y));
    }

    void WxEditorWindow::DispatchMouseMove(const CoreEngine::WindowMouseMoveEventContext& context)
    {
        if (mMouseMoveCallback)
        {
            mMouseMoveCallback(context);
        }
    }

    void WxEditorWindow::DispatchMouseButton(const CoreEngine::WindowMouseButtonEventContext& context)
    {
        if (mMouseButtonCallback)
        {
            mMouseButtonCallback(context);
        }
    }

    void WxEditorWindow::DispatchKeyboard(const CoreEngine::WindowKeyboardKeyEventContext& context)
    {
        if (mKeyboardCallback)
        {
            mKeyboardCallback(context);
        }
    }

    void WxEditorWindow::DispatchMouseScroll(const CoreEngine::WindowMouseScrollEventContext& context)
    {
        if (mMouseScrollCallback)
        {
            mMouseScrollCallback(context);
        }
    }

    void WxEditorWindow::DispatchResize(const CoreEngine::WindowSizeEventContext& context)
    {
        if (mResizeCallback)
        {
            mResizeCallback(context);
        }
    }
}
