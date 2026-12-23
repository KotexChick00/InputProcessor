#pragma once
#include <Systems/Animation/StateMachine/AnimatorParameter.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <glm/glm.hpp>
#include <functional>
#include <initializer_list>
#include <string>
#include <vector>
#include <wx/string.h>

class wxPropertyGrid;
class wxPGProperty;

namespace Editor
{
    // Units shown after the values (UTF-8). Quantities are in SI units; an angle is in radians in the code and in degrees
    // here (a unit accepted for use with the SI). A field without a unit is a plain number.
    namespace PropertyUnit
    {
        inline constexpr const char* Meter = "m";
        inline constexpr const char* Second = "s";
        inline constexpr const char* Degree = "\xC2\xB0";
        inline constexpr const char* Radian = "rad";
        inline constexpr const char* Candela = "cd";
        inline constexpr const char* Lux = "lx";
        inline constexpr const char* ExposureValue = "EV"; // Steps of a factor of 2, not an SI unit
        inline constexpr const char* Texel = "texel";      // A count
    }

    // Largest light intensity a field takes: above the sun (about 100 000 lx) and the lights exported by Blender (54 cd per watt)
    inline constexpr double MaxLightIntensity = 1000000.0;

    // Adds the fields of one component under its category of the inspector's wxPropertyGrid. Every property is
    // named "<prefix>.<label>" (names must be unique in the grid); the inspector finds the field back from the label
    // (PropertyChange::Field). Floats use a spin editor that can also be dragged with the mouse.
    class PropertyBuilder
    {
    public:
        PropertyBuilder(wxPropertyGrid& grid, wxPGProperty* category, std::string prefix);
        // Adds the category too, at the end of the grid.
        PropertyBuilder(wxPropertyGrid& grid, const wxString& title, const std::string& prefix);

        // A parent with X, Y, Z children. unit (PropertyUnit) is shown after the value.
        wxPGProperty* AddVec3(const char* label, const glm::vec3& value, double step = 0.1, const char* unit = "");
        wxPGProperty* AddFloat(const char* label, double value, double step = 0.1, double minimum = -1e9, double maximum = 1e9, const char* unit = "");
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
        void MakeSpin(wxPGProperty* property, double step, const char* unit);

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

    // Binds a property to the edit that writes its new value back: a field is shown and written in one place, and nothing
    // has to find it again by its name. The property owns its edit.
    class PropertyEdit
    {
    public:
        // property: the changed one, holding the new value. Returns true when the edit changed the structure of what the
        // panel shows (for the Animator panel: the animator must rebind).
        using Function = std::function<bool(const wxPGProperty& property)>;

        static void Bind(wxPGProperty* property, Function edit);
        // Empty when the property has none.
        static Function Get(const wxPGProperty& property);

        // The merge key of the step an edit of field makes (EditorApplication::CommitEdit): a value changed notch by
        // notch is one step. Empty for a switch or a choice: changed and changed back would be a step that does nothing.
        static std::string GetMergeKey(const wxPGProperty& property, const std::string& field);
    };
}
