#pragma once
#include <Systems/Animation/StateMachine/AnimatorParameter.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <glm/glm.hpp>
#include <initializer_list>
#include <string>
#include <vector>
#include <wx/string.h>

class wxPropertyGrid;
class wxPGProperty;

namespace Editor
{
    // Adds the fields of one component under its category of the inspector's wxPropertyGrid. Every property is
    // named "<prefix>.<label>" (names must be unique in the grid); the inspector finds the field back from the label
    // (PropertyChange::Field). Floats use a spin editor that can also be dragged with the mouse.
    class PropertyBuilder
    {
    public:
        PropertyBuilder(wxPropertyGrid& grid, wxPGProperty* category, std::string prefix);

        // A parent with X, Y, Z children.
        wxPGProperty* AddVec3(const char* label, const glm::vec3& value, double step = 0.1);
        wxPGProperty* AddFloat(const char* label, double value, double step = 0.1, double minimum = -1e9, double maximum = 1e9);
        wxPGProperty* AddBool(const char* label, bool value);
        // The property that edits an animator parameter: a number field (steps of 1 for an Int) or a checkbox (Bool, Trigger).
        wxPGProperty* AddParameter(const char* label, const CoreEngine::AnimatorParameterValue& value);
        // RGB only; the alpha is edited apart where it matters.
        wxPGProperty* AddColour(const char* label, const CoreEngine::ColorRGBA& value);
        wxPGProperty* AddEnum(const char* label, std::initializer_list<const char*> choices, int index);
        // Choices known at run time (names of states, parameters, clips).
        wxPGProperty* AddEnum(const char* label, const std::vector<std::string>& choices, int index);
        // An editable text field.
        wxPGProperty* AddString(const char* label, const std::string& value);
        wxPGProperty* AddReadOnly(const char* label, const wxString& value);
        // A file path with a "..." browse button; wildcard as in wxFileDialog. Empty text means no file.
        wxPGProperty* AddFile(const char* label, const std::string& path, const wxString& wildcard);

    private:
        wxPGProperty* Append(wxPGProperty* property);
        void MakeSpin(wxPGProperty* property, double step);

    private:
        wxPropertyGrid& mGrid;
        wxPGProperty* mCategory;
        std::string mPrefix;
    };

    // A change of a property of one inspector: Field is the label of the top property under the category
    // ("Position" also for its X / Y / Z children), FieldProperty that top property.
    struct PropertyChange
    {
        std::string Field;
        wxPGProperty* FieldProperty = nullptr;
    };

    class PropertyReader
    {
    public:
        static glm::vec3 ReadVec3(const wxPGProperty& property);
        static float ReadFloat(const wxPGProperty& property);
        static bool ReadBool(const wxPGProperty& property);
        // The value of an animator parameter of the given type: a number (an Int rounded), or a bool for a Bool or Trigger.
        static CoreEngine::AnimatorParameterValue ReadParameter(const wxPGProperty& property, CoreEngine::AnimatorParameterSpec type);
        static int ReadEnum(const wxPGProperty& property);
        // UTF-8, trimmed.
        static std::string ReadString(const wxPGProperty& property);
        // Keeps alpha.
        static CoreEngine::ColorRGBA ReadColour(const wxPGProperty& property, float alpha = 1.0f);
    };
}
