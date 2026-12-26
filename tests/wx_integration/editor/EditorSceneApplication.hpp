#pragma once
#include "../../ActiveAssert.hpp"
#include <Application/Application.hpp>
#include <Editor/Animation/AnimationEditing.hpp>
#include <Editor/EditorApplication.hpp>
#include <Editor/History/ControllerRecord.hpp>
#include <Editor/Inspectors/AnimatorInspector.hpp>
#include <Editor/Panels/AnimationPanel.hpp>
#include <Editor/Panels/AnimatorGraphCtrl.hpp>
#include <Editor/Panels/AnimatorPanel.hpp>
#include <Editor/Panels/HierarchyPanel.hpp>
#include <Editor/Panels/InspectorPanel.hpp>
#include <Editor/Panels/TimelineCtrl.hpp>
#include <Editor/Viewport/ViewportPicker.hpp>
#include <Editor/Window/WxEditorViewportCanvas.hpp>
#include <Editor/Window/WxEditorWindow.hpp>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimationTrack.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/Skinning/JointComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <wx/accel.h>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/eventfilter.h>
#include <wx/frame.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/modalhook.h>
#include <wx/msgdlg.h>
#include <wx/notebook.h>
#include <wx/propgrid/propgrid.h>
#include <wx/spinctrl.h>
#include <wx/textctrl.h>
#include <wx/textdlg.h>
#include <wx/toplevel.h>
#include <wx/treectrl.h>
#ifdef __WXMSW__
    #include <wx/msw/wrapwin.h>
#endif
#include <array>
#include <cmath>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// The Editor's window with the answer to its question given by the test: a dialog would wait for a click.
class AnsweringEditorWindow : public Editor::WxEditorWindow
{
public:
    bool Answer = false; // true: throw the scene away
    int Questions = 0;
    std::array<unsigned char, 4> CenterPixel{}; // Of the viewport, in the last frame drawn

    void SwapBuffers() override
    {
        std::array<GLint, 4> viewport{};
        glGetIntegerv(GL_VIEWPORT, viewport.data());
        glReadPixels(viewport[2] / 2, viewport[3] / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, CenterPixel.data());
        WxEditorWindow::SwapBuffers();
    }

protected:
    bool AskDiscardScene() override
    {
        ++Questions;
        return Answer;
    }
};

// Answers the dialogs and the popup menus of the panels, which would wait for the user: OK with Text, Yes, and the menu
// item called Item.
class PanelAnswers : public wxModalDialogHook, public wxEventFilter
{
public:
    PanelAnswers()
    {
        Register();
        wxEvtHandler::AddFilter(this);
    }
    ~PanelAnswers() override { wxEvtHandler::RemoveFilter(this); }

    wxString Text;
    wxString Item;

    int FilterEvent(wxEvent& event) override
    {
#ifdef __WXMSW__
        if (event.GetEventType() == wxEVT_MENU_OPEN && !Item.empty())
        {
            const wxMenu* menu = static_cast<wxMenuEvent&>(event).GetMenu();
            const int id = menu->FindItem(Item);
            assert(id != wxNOT_FOUND);
            Item.clear();
            wxCommandEvent chosen(wxEVT_MENU, id);
            menu->GetInvokingWindow()->ProcessWindowEvent(chosen);
            ::EndMenu();
        }
#endif
        return Event_Skip;
    }

protected:
    int Enter(wxDialog* dialog) override
    {
        if (auto* question = dynamic_cast<wxTextEntryDialog*>(dialog))
        {
            question->SetValue(Text);
            return wxID_OK;
        }
        return dynamic_cast<wxMessageDialog*>(dialog) != nullptr ? wxID_YES : wxID_NONE;
    }
};

// What the user made stays the way it was made: a new node doesn't land inside the selected one, watching an animation
// doesn't move anything, and a changed scene isn't thrown away without a question. Works through the menus and buttons.
// The panels are rebuilt between two frames, so every step waits a few of them for the one before.
class EditorSceneApplication : public Editor::EditorApplication
{
public:
    EditorSceneApplication(CoreEngine::ApplicationConfiguration& config, AnsweringEditorWindow& window)
        : EditorApplication(config, window)
        , mAnswers(&window)
    { }

    bool checked = false;

    void OnLoopClient() override
    {
        EditorApplication::OnLoopClient();
        constexpr int FramesPerStep = 5;
        if (checked || ++mFrame % FramesPerStep != 0)
        {
            return;
        }
        static const std::vector<void (EditorSceneApplication::*)()> Steps = {
            &EditorSceneApplication::CheckCreateMenu,
            &EditorSceneApplication::CheckDoubleClickPresses,
            &EditorSceneApplication::CheckQuestionBeforeLosingTheScene,
            &EditorSceneApplication::CheckWhatChangesTheScene,
            &EditorSceneApplication::ChangeFieldInInspector,
            &EditorSceneApplication::MakeNodeWithSkybox,
            &EditorSceneApplication::ChooseOneSkyboxFace,
            &EditorSceneApplication::ReuseIdOfNodeWithSkybox,
            &EditorSceneApplication::CheckSkyboxFacesOfDeletedNode,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::StopPreview,
            &EditorSceneApplication::LeavePreview,
            &EditorSceneApplication::ComeBack,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::HidePreview,
            &EditorSceneApplication::StartStateMachine,
            &EditorSceneApplication::StopStateMachine,
            &EditorSceneApplication::ExportWhilePlaying,
            &EditorSceneApplication::CheckExportedPose,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::RemoveAnimator,
            &EditorSceneApplication::MakeAnimatedArm,
            &EditorSceneApplication::RenameAnimatedNodes,
            &EditorSceneApplication::TypeNameNoTrackFinds,
            &EditorSceneApplication::CheckRefusedName,
            &EditorSceneApplication::ReparentAnimatedNodes,
            &EditorSceneApplication::CheckUndoNodes,
            &EditorSceneApplication::CheckUndoMenuLabels,
            &EditorSceneApplication::CheckUndoGizmoDrag,
            &EditorSceneApplication::CheckClickOnGizmoIsNoStep,
            &EditorSceneApplication::CheckInterruptedGizmoDrag,
            &EditorSceneApplication::CheckUndoRefusedWhileDragging,
            &EditorSceneApplication::ShowCube,
            &EditorSceneApplication::CheckUndoInspector,
            &EditorSceneApplication::CheckUndoAddComponent,
            &EditorSceneApplication::ShowCube,
            &EditorSceneApplication::CheckUndoHalfTypedValue,
            &EditorSceneApplication::ShowNewCube,
            &EditorSceneApplication::CheckRemovedNodeTakesNoValue,
            &EditorSceneApplication::ShowCube,
            &EditorSceneApplication::CheckUndoInTextField,
            &EditorSceneApplication::CheckUndoAfterTextField,
            &EditorSceneApplication::ShowCube,
            &EditorSceneApplication::CheckUndoAfterGridField,
            &EditorSceneApplication::ShowCube,
            &EditorSceneApplication::CheckUndoTwiceInTextField,
            &EditorSceneApplication::ShowCube,
            &EditorSceneApplication::CheckUndoTwiceInGridField,
            &EditorSceneApplication::ShowSavedCube,
            &EditorSceneApplication::CheckHalfTypedValueIsAsked,
            &EditorSceneApplication::ShowSavedCube,
            &EditorSceneApplication::CheckHalfTypedNameIsAsked,
            &EditorSceneApplication::ShowSavedCube,
            &EditorSceneApplication::CheckHalfTypedValueIsExported,
            &EditorSceneApplication::CheckUndoImport,
            &EditorSceneApplication::CheckModelIsDrawn,
            &EditorSceneApplication::CheckUndoneModelIsNotDrawn,
            &EditorSceneApplication::CheckRedoneModelIsDrawn,
            &EditorSceneApplication::CheckUndoToExport,
            &EditorSceneApplication::CheckExportOverSavedFile,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::CheckUndoWhilePreviewing,
            &EditorSceneApplication::CheckPreviewStaysStopped,
            &EditorSceneApplication::CheckHistoryClearedByNewScene,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::CheckLookingIsNoStep,
            &EditorSceneApplication::CheckUndoKeyDrag,
            &EditorSceneApplication::CheckUndoKeyPastAnother,
            &EditorSceneApplication::CheckKeyDraggedNowhere,
            &EditorSceneApplication::CheckDoubleClickDragsKey,
            &EditorSceneApplication::CheckInterruptedKeyDrag,
            &EditorSceneApplication::CheckUndoAddKey,
            &EditorSceneApplication::CheckUndoClipLength,
            &EditorSceneApplication::CheckUndoShownClip,
            &EditorSceneApplication::CheckUndoClipSteps,
            &EditorSceneApplication::CheckUndoSelectedState,
            &EditorSceneApplication::CheckSelectionFollowsState,
            &EditorSceneApplication::CheckUndoWhileDraggingState,
            &EditorSceneApplication::CheckUndoWhileLinking,
            &EditorSceneApplication::CheckUndoStateSteps,
            &EditorSceneApplication::CheckUndoSameFieldOfTwoAnimators,
            &EditorSceneApplication::ShowNewCamera,
            &EditorSceneApplication::CheckUndoChoiceChangedBack,
            &EditorSceneApplication::CheckSelectionFollowsTransition,
            &EditorSceneApplication::CheckSelectionFollowsTrack,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::ForgetAnimatorSteps,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::CheckUndoWithNothingKeepsPreview,
            &EditorSceneApplication::CheckEnterInSpinFields,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::CheckGraphPan,
            &EditorSceneApplication::CheckNoEnabledBoxForJoint,
        };
        const size_t step = static_cast<size_t>(mFrame / FramesPerStep) - 1;
        (this->*Steps[step])();
        if (step + 1 == Steps.size())
        {
            checked = true;
            RequestClose(); // The program's own request asks nothing, although the scene has changed
        }
    }

private:
    // The second press of a fast double click, which Windows sends as a double-click event.
    void CheckDoubleClickPresses()
    {
        auto* canvas = FindWindow<Editor::WxEditorViewportCanvas>(GetFrame());
        wxMouseEvent press(wxEVT_RIGHT_DCLICK);
        press.SetPosition(wxPoint(10, 10));
        canvas->ProcessWindowEvent(press);
        assert(mAnswers->GetMouse().CheckIsHeld(CoreEngine::MouseButton::Button2));
        wxMouseEvent release(wxEVT_RIGHT_UP);
        release.SetPosition(wxPoint(10, 10));
        canvas->ProcessWindowEvent(release);
        LoopWithMouse();
    }

    static wxFrame* GetFrame()
    {
        auto* frame = dynamic_cast<wxFrame*>(wxTopLevelWindows.GetFirst()->GetData());
        assert(frame && frame->GetMenuBar());
        return frame;
    }

    static void ChooseMenu(const wxString& menu, const wxString& item, bool isChecked = false)
    {
        const int id = GetFrame()->GetMenuBar()->FindMenuItem(menu, item);
        assert(id != wxNOT_FOUND);
        wxCommandEvent event(wxEVT_MENU, id);
        event.SetInt(isChecked ? 1 : 0);
        GetFrame()->ProcessWindowEvent(event);
    }

    // The first window of the type below parent that fits.
    template <typename T>
    static T* FindWindow(wxWindow* parent, const std::function<bool(const T&)>& fits = [](const T&) { return true; })
    {
        if (T* found = dynamic_cast<T*>(parent); found != nullptr && fits(*found))
        {
            return found;
        }
        for (wxWindow* child : parent->GetChildren())
        {
            if (T* found = FindWindow<T>(child, fits))
            {
                return found;
            }
        }
        return nullptr;
    }

    template <typename TPanel>
    static void PressButton(const wxString& label)
    {
        wxWindow* panel = FindWindow<TPanel>(GetFrame());
        assert(panel);
        auto* button = FindWindow<wxButton>(panel, [&label](const wxButton& b) { return b.GetLabel() == label; });
        assert(button);
        wxCommandEvent event(wxEVT_BUTTON, button->GetId());
        event.SetEventObject(button);
        button->ProcessWindowEvent(event);
    }

    static CoreEngine::TransformComponent& GetTransform(const CoreEngine::Node& node)
    {
        return *const_cast<CoreEngine::Node&>(node).GetComponent<CoreEngine::TransformComponent>();
    }

    static bool IsAt(const CoreEngine::Node& node, float x)
    {
        return std::abs(GetTransform(node).GetPosition().x - x) < 1e-3f;
    }

    // Whether File > New Scene asks first. The scene stays when it does.
    bool AsksBeforeNewScene()
    {
        const int before = mAnswers->Questions;
        mAnswers->Answer = false;
        ChooseMenu("File", "New Scene");
        return mAnswers->Questions == before + 1;
    }

    // ----- New nodes -----

    void CheckCreateMenu();

    // ----- Questions -----

    void CheckQuestionBeforeLosingTheScene();
    bool AsksAfter(const std::function<void(CoreEngine::Node&)>& edit);
    glm::vec2 PressArrow(CoreEngine::Node& node);
    void MoveMouse(const glm::vec2& position);
    void ReleaseMouse();
    void LoopWithMouse();
    void DragArrow(CoreEngine::Node& node, float pixels);
    void CheckWhatChangesTheScene();
    void ChangeFieldInInspector();

    // ----- Reused ids -----

    static wxPGProperty& GetInspectorField(const wxString& label);
    void MakeNodeWithSkybox();
    void ChooseOneSkyboxFace();
    void ReuseIdOfNodeWithSkybox();

    // The new node has the id of the deleted one, not its faces.
    void CheckSkyboxFacesOfDeletedNode() { assert(GetInspectorField("Right").GetValueAsString().empty()); }

    // ----- Animations -----

    void MakeAnimatedNode();
    void StartPreview();
    void StopPreview();
    void LeavePreview();
    void ComeBack();
    void HidePreview();
    void StartStateMachine() { PressButton<Editor::AnimatorPanel>("Play"); }

    void StopStateMachine();
    void ExportWhilePlaying();
    void CheckExportedPose();
    void RemoveAnimator();

    // ----- Names of animated nodes -----

    void MakeAnimatedArm();
    bool IsArmAnimated();
    static std::string GetStatusText() { return GetFrame()->GetStatusBar()->GetStatusText().utf8_string(); }

    void RenameAnimatedNodes();
    void TypeNameNoTrackFinds();
    void CheckRefusedName();
    void ReparentAnimatedNodes();

    // ----- Undo and Redo -----

    static const wxMenuItem& GetHistoryItem(int id);

    // The step that Edit > Undo names, "" when there is none.
    static std::string GetUndoName() { return GetStepName(wxID_UNDO, "Undo"); }
    static std::string GetRedoName() { return GetStepName(wxID_REDO, "Redo"); }

    static std::string GetStepName(int id, const std::string& command);
    static void PressUndo() { SendCommand(wxID_UNDO); }
    static void PressRedo() { SendCommand(wxID_REDO); }

    static void SendCommand(int id);
    void ForgetAnimatorSteps();
    void CheckUndoWithNothingKeepsPreview();
    void CheckUndoNodes();
    void CheckUndoMenuLabels();
    void CheckUndoGizmoDrag();
    void CheckClickOnGizmoIsNoStep();
    void CheckInterruptedGizmoDrag();
    void CheckUndoRefusedWhileDragging();
    void ShowCube();
    void CheckUndoInspector();
    void CheckUndoAddComponent();
    static wxTextCtrl& EditPositionX();
    void CheckUndoHalfTypedValue();
    void ShowNewCube();
    void ShowNewCamera();
    void CheckUndoChoiceChangedBack();
    void CheckRemovedNodeTakesNoValue();
    static void Type(wxTextCtrl& field, const wxString& text);
    void CheckUndoInTextField();
    void CheckUndoAfterTextField();
    void CheckUndoAfterGridField();
    void CheckUndoTwiceInTextField();
    void CheckUndoTwiceInGridField();
    void ShowSavedCube();
    void CheckHalfTypedValueIsAsked();
    void CheckHalfTypedNameIsAsked();
    void CheckHalfTypedValueIsExported();
    void CheckUndoImport();
    void CheckModelIsDrawn();
    void CheckUndoneModelIsNotDrawn();
    void CheckRedoneModelIsDrawn() { assert(mAnswers->CenterPixel == mPixel); }

    void CheckUndoToExport();
    void CheckExportOverSavedFile();
    void CheckUndoWhilePreviewing();
    void CheckPreviewStaysStopped();
    void CheckHistoryClearedByNewScene();
    void CheckLookingIsNoStep();
    void CheckGraphPan();
    void CheckNoEnabledBoxForJoint();

    // ----- Undo and Redo of animation edits -----

    CoreEngine::AnimatorController& GetController() const;
    CoreEngine::IAnimationTrack& GetTrack() const { return *GetController().GetClips().front()->GetTracks().front(); }

    float GetKeyX(size_t key) const;
    void SettlePanels();
    void ShowTab(int tab);
    void ShowClipToEdit();

    template <typename T, typename TPanel>
    static T& GetControl(const std::function<bool(const T&)>& fits = [](const T&) { return true; })
    {
        T* control = FindWindow<T>(FindWindow<TPanel>(GetFrame()), fits);
        assert(control);
        return *control;
    }

    static wxButton& GetClipButton(const wxString& label);
    static void SendMouse(wxWindow& window, wxEventType type, const wxPoint& point);
    static void SendMouseToKeys(wxEventType type, int x);
    static int ClickFirstKey();
    static int PressKeyAndDrag(int pixels);
    void CheckUndoKeyDrag();
    void CheckUndoKeyPastAnother();
    void CheckKeyDraggedNowhere();
    void CheckDoubleClickDragsKey();
    void CheckInterruptedKeyDrag();
    void CheckUndoAddKey();
    static wxSpinCtrlDouble& GetLengthField();
    void CheckUndoClipLength();
    static wxString GetShownClip() { return GetControl<wxChoice, Editor::AnimationPanel>().GetStringSelection(); }

    void CheckUndoShownClip();
    void CheckStep(const std::string& name, const std::function<void()>& edit);
    static void Choose(wxChoice& choice, int item);
    static wxChoice& GetChoiceWith(const wxString& item);
    void CheckUndoClipSteps();
    static Editor::AnimatorGraphCtrl& GetGraph();
    static void ClickGraph(const wxPoint& point);
    static void ChooseOnGraph(const wxPoint& point, const wxString& item);
    static void PressDeleteOnGraph();
    std::string GetSelectedState() const;

    // Empty places of the graph, for the states the test makes
    static wxPoint GetPlace(int place) { return wxPoint(480, 25 + 40 * place); }
    // The first state, where the graph puts it by itself
    static wxPoint GetIdlePlace() { return wxPoint(270, 78); }

    void ShowStatesToEdit();
    void CheckUndoSelectedState();
    void CheckSelectionFollowsState();
    void CheckUndoWhileDraggingState();
    void CheckUndoWhileLinking();
    size_t GetSelectedTarget() const;
    void ClickArrow(int place, size_t target) const;
    void CheckSelectionFollowsTransition();
    void CheckSelectionFollowsTrack();
    static void EnterInSpin(bool hasTooltip, const wxString& value);
    void CheckEnterInSpinFields();
    static void ChangeSelectionField(const wxString& label, const wxVariant& value);
    void CheckUndoStateSteps();
    void CheckUndoSameFieldOfTwoAnimators();
    static std::string GetFile();
    static const CoreEngine::Node* FindDescendant(const CoreEngine::Node& node, const std::string& name);

    AnsweringEditorWindow* mAnswers;
    CoreEngine::Node* mAnimated = nullptr;
    CoreEngine::Node* mOther = nullptr;
    float mBefore = 0;                     // Where the cube of ShowCube was
    std::array<unsigned char, 4> mPixel{}; // With the model in the middle of the picture
    int mFrame = 0;
};

// Định nghĩa các hàm khai báo ở trên, chia theo chủ đề.
#include "EditorSceneChecks.hpp"
#include "EditorSceneUndoChecks.hpp"
#include "EditorSceneInspectorUndoChecks.hpp"
#include "EditorSceneGraphChecks.hpp"
#include "EditorSceneClipChecks.hpp"
