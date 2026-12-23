#include <Editor/Inspectors/PropertyHelpers.hpp>
#include <wx/propgrid/propgrid.h>
#include <wx/propgrid/props.h>
#include <wx/propgrid/advprops.h>
#include <algorithm>
#include <cmath>

namespace Editor
{
    namespace
    {
        class EditData : public wxClientData
        {
        public:
            explicit EditData(PropertyEdit::Function edit)
                : Edit(std::move(edit))
            { }

            PropertyEdit::Function Edit;
        };
    }

    PropertyBuilder::PropertyBuilder(wxPropertyGrid& grid, wxPGProperty* category, std::string prefix)
        : mGrid(grid)
        , mCategory(category)
        , mPrefix(std::move(prefix))
    {
    }

    PropertyBuilder::PropertyBuilder(wxPropertyGrid& grid, const wxString& title, const std::string& prefix)
        : PropertyBuilder(grid, grid.Append(new wxPropertyCategory(title, "Category." + prefix)), prefix)
    { }

    wxPGProperty* PropertyBuilder::Append(wxPGProperty* property)
    {
        return mGrid.AppendIn(mCategory, property);
    }

    void PropertyBuilder::MakeSpin(wxPGProperty* property, double step, const char* unit)
    {
        mGrid.SetPropertyEditor(property, wxPGEditor_SpinCtrl);
        property->SetAttribute(wxPG_ATTR_SPINCTRL_STEP, step);
        property->SetAttribute(wxPG_ATTR_SPINCTRL_MOTION, true); // Drag the spin buttons to scrub the value
        property->SetAttribute(wxPG_FLOAT_PRECISION, 3);
        if (*unit != '\0')
        {
            property->SetAttribute(wxPG_ATTR_UNITS, wxString::FromUTF8(unit));
        }
    }

    wxPGProperty* PropertyBuilder::AddVec3(const char* label, const glm::vec3& value, double step, const char* unit)
    {
        wxPGProperty* parent = Append(new wxStringProperty(label, mPrefix + "." + label, wxS("<composed>")));
        const char* const axes[3] = {"X", "Y", "Z"};
        for (int axis = 0; axis < 3; ++axis)
        {
            wxPGProperty* child = mGrid.AppendIn(parent, new wxFloatProperty(axes[axis], wxPG_LABEL, value[axis]));
            MakeSpin(child, step, unit);
        }
        // Only the children are edited (the composed text would round the values).
        mGrid.SetPropertyReadOnly(parent, true, wxPGPropertyValuesFlags::DontRecurse);
        return parent;
    }

    wxPGProperty* PropertyBuilder::AddFloat(const char* label, double value, double step, double minimum, double maximum, const char* unit)
    {
        wxPGProperty* property = Append(new wxFloatProperty(label, mPrefix + "." + label, value));
        MakeSpin(property, step, unit);
        property->SetAttribute(wxPG_ATTR_MIN, minimum);
        property->SetAttribute(wxPG_ATTR_MAX, maximum);
        return property;
    }

    wxPGProperty* PropertyBuilder::AddParameter(const char* label, const CoreEngine::AnimatorParameterValue& value)
    {
        switch (value.Type)
        {
        case CoreEngine::AnimatorParameterSpec::Float:
            return AddFloat(label, value.Float);
        case CoreEngine::AnimatorParameterSpec::Int:
            return AddFloat(label, value.Int, 1.0);
        case CoreEngine::AnimatorParameterSpec::Bool:
        case CoreEngine::AnimatorParameterSpec::Trigger:
            break;
        }
        return AddBool(label, value.Bool);
    }

    wxPGProperty* PropertyBuilder::AddBool(const char* label, bool value)
    {
        wxPGProperty* property = Append(new wxBoolProperty(label, mPrefix + "." + label, value));
        property->SetAttribute(wxPG_BOOL_USE_CHECKBOX, true);
        return property;
    }

    wxPGProperty* PropertyBuilder::AddColour(const char* label, const CoreEngine::ColorRGBA& value)
    {
        auto toByte = [](float channel)
        {
            return static_cast<unsigned char>(std::clamp(channel, 0.0f, 1.0f) * 255.0f + 0.5f);
        };
        const wxColour colour(toByte(value.Red), toByte(value.Green), toByte(value.Blue));
        return Append(new wxColourProperty(label, mPrefix + "." + label, colour));
    }

    wxPGProperty* PropertyBuilder::AddEnum(const char* label, std::initializer_list<const char*> choices, int index)
    {
        wxPGChoices values;
        int value = 0;
        for (const char* choice : choices)
        {
            values.Add(choice, value++);
        }
        return Append(new wxEnumProperty(label, mPrefix + "." + label, values, index));
    }

    wxPGProperty* PropertyBuilder::AddEnum(const char* label, const std::vector<std::string>& choices, int index)
    {
        wxPGChoices values;
        int value = 0;
        for (const std::string& choice : choices)
        {
            values.Add(wxString::FromUTF8(choice), value++);
        }
        return Append(new wxEnumProperty(label, mPrefix + "." + label, values, index));
    }

    wxPGProperty* PropertyBuilder::AddString(const char* label, const std::string& value)
    {
        return Append(new wxStringProperty(label, mPrefix + "." + label, wxString::FromUTF8(value)));
    }

    wxPGProperty* PropertyBuilder::AddReadOnly(const char* label, const wxString& value)
    {
        wxPGProperty* property = Append(new wxStringProperty(label, mPrefix + "." + label, value));
        mGrid.SetPropertyReadOnly(property);
        return property;
    }

    wxPGProperty* PropertyBuilder::AddFile(const char* label, const std::string& path, const wxString& wildcard)
    {
        wxPGProperty* property = Append(new wxFileProperty(label, mPrefix + "." + label, wxString::FromUTF8(path)));
        property->SetAttribute(wxPG_FILE_WILDCARD, wildcard);
        property->SetAttribute(wxPG_DIALOG_TITLE, wxString("Choose ") + label);
        return property;
    }

    glm::vec3 PropertyReader::ReadVec3(const wxPGProperty& property)
    {
        glm::vec3 value(0.0f);
        for (unsigned int axis = 0; axis < 3 && axis < property.GetChildCount(); ++axis)
        {
            value[axis] = ReadFloat(*property.Item(axis));
        }
        return value;
    }

    float PropertyReader::ReadFloat(const wxPGProperty& property)
    {
        return static_cast<float>(property.GetValue().GetDouble());
    }

    bool PropertyReader::ReadBool(const wxPGProperty& property)
    {
        return property.GetValue().GetBool();
    }

    CoreEngine::AnimatorParameterValue PropertyReader::ReadParameter(const wxPGProperty& property, CoreEngine::AnimatorParameterSpec type)
    {
        switch (type)
        {
        case CoreEngine::AnimatorParameterSpec::Float:
            return CoreEngine::AnimatorParameterValue::MakeFloat(ReadFloat(property));
        case CoreEngine::AnimatorParameterSpec::Int:
            return CoreEngine::AnimatorParameterValue::MakeInt(static_cast<int>(std::lround(ReadFloat(property))));
        case CoreEngine::AnimatorParameterSpec::Bool:
            return CoreEngine::AnimatorParameterValue::MakeBool(ReadBool(property));
        case CoreEngine::AnimatorParameterSpec::Trigger:
            break;
        }
        CoreEngine::AnimatorParameterValue trigger = CoreEngine::AnimatorParameterValue::MakeTrigger();
        trigger.Bool = ReadBool(property);
        return trigger;
    }

    int PropertyReader::ReadEnum(const wxPGProperty& property)
    {
        return static_cast<int>(property.GetValue().GetLong());
    }

    std::string PropertyReader::ReadString(const wxPGProperty& property)
    {
        wxString text = property.GetValue().GetString();
        text.Trim().Trim(false);
        return text.utf8_string();
    }

    CoreEngine::ColorRGBA PropertyReader::ReadColour(const wxPGProperty& property, float alpha)
    {
        wxColour colour;
        colour << property.GetValue();
        return CoreEngine::ColorRGBA(colour.Red() / 255.0f, colour.Green() / 255.0f, colour.Blue() / 255.0f, alpha);
    }

    void PropertyEdit::Bind(wxPGProperty* property, Function edit)
    {
        property->SetClientObject(new EditData(std::move(edit)));
    }

    PropertyEdit::Function PropertyEdit::Get(const wxPGProperty& property)
    {
        const auto* data = dynamic_cast<const EditData*>(property.GetClientObject());
        return data != nullptr ? data->Edit : Function();
    }

    std::string PropertyEdit::GetMergeKey(const wxPGProperty& property, const std::string& field)
    {
        const bool isChoice =
            property.GetValueType() == "bool" || dynamic_cast<const wxEnumProperty*>(&property) != nullptr;
        return isChoice ? std::string() : field;
    }
}
