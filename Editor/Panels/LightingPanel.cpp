#include <Editor/EditorApplication.hpp>
#include <Editor/Inspectors/PropertyHelpers.hpp>
#include <Editor/Panels/LightingPanel.hpp>
#include <Systems/Renderer/LightData.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <wx/propgrid/propgrid.h>
#include <wx/sizer.h>

namespace Editor
{
    using CoreEngine::ShadowSettings;
    using CoreEngine::SoftShadowSpec;

    namespace
    {
        // Choices of the size enums, and the sizes they stand for
        constexpr std::array<unsigned int, 4> AtlasSizes = {1024, 2048, 4096, 8192};
        constexpr std::array<unsigned int, 4> PointMapSizes = {256, 512, 1024, 2048};

        template <size_t Count>
        int FindSizeIndex(const std::array<unsigned int, Count>& sizes, unsigned int size)
        {
            const auto found = std::find(sizes.begin(), sizes.end(), size);
            return found != sizes.end() ? static_cast<int>(std::distance(sizes.begin(), found)) : 0;
        }

        template <size_t Count>
        unsigned int GetSizeAt(const std::array<unsigned int, Count>& sizes, int index)
        {
            return sizes[std::clamp(index, 0, static_cast<int>(Count) - 1)];
        }
    }

    LightingPanel::LightingPanel(wxWindow* parent) : wxPanel(parent, wxID_ANY)
    {
        wxPropertyGrid::RegisterAdditionalEditors(); // Spin editors
        mGrid = new wxPropertyGrid(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxPG_DEFAULT_STYLE | wxPG_SPLITTER_AUTO_CENTER);

        auto* sizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(mGrid, 1, wxEXPAND);
        SetSizer(sizer);

        mGrid->Bind(wxEVT_PG_CHANGED, &LightingPanel::OnPropertyChanged, this);
    }

    LightingPanel::~LightingPanel() = default;

    void LightingPanel::SetEditor(EditorApplication* editor)
    {
        mEditor = editor;
        Rebuild();
    }

    void LightingPanel::Rebuild()
    {
        mGrid->Freeze();
        mGrid->Clear();
        if (mEditor != nullptr)
        {
            wxPGProperty* environment = mGrid->Append(new wxPropertyCategory("Environment", "Category.Environment"));
            PropertyBuilder environmentBuilder(*mGrid, environment, "Environment");
            environmentBuilder.AddColour("Ambient", mEditor->GetAmbient());
            // With a skybox in the scene, its light stands in for the ambient on the PBR materials
            const CoreEngine::EnvironmentSettings& sky = mEditor->GetEnvironmentSettings();
            environmentBuilder.AddBool("Sky Lighting", sky.Enabled);
            environmentBuilder.AddFloat("Sky Intensity", sky.Intensity, 0.1, 0.0, 100.0);

            wxPGProperty* display = mGrid->Append(new wxPropertyCategory("Display", "Category.Display"));
            PropertyBuilder displayBuilder(*mGrid, display, "Display");
            displayBuilder.AddEnum("Tone Mapping", {"None", "Reinhard"}, static_cast<int>(mEditor->GetToneMapping()));
            displayBuilder.AddFloat("Viewport Exposure", mEditor->GetViewportExposure(), 0.1, -10.0, 10.0, PropertyUnit::ExposureValue);

            const ShadowSettings& settings = mEditor->GetShadowSettings();
            wxPGProperty* shadows = mGrid->Append(new wxPropertyCategory("Shadows", "Category.Shadows"));
            PropertyBuilder shadowBuilder(*mGrid, shadows, "Shadows");
            shadowBuilder.AddBool("Enabled", settings.Enabled);
            shadowBuilder.AddEnum("Soft Shadow", {"Hard", "PCF"}, static_cast<int>(settings.SoftShadow));
            wxPGProperty* kernel = shadowBuilder.AddFloat("PCF Kernel Radius", settings.PcfKernelRadius, 1.0, 0.0, 3.0, PropertyUnit::Texel);
            wxPGProperty* disk = shadowBuilder.AddFloat("Point PCF Disk Radius", settings.PointPcfDiskRadius, 0.002, 0.0, 1.0, PropertyUnit::Radian);
            shadowBuilder.AddEnum("Atlas Size", {"1024", "2048", "4096", "8192"}, FindSizeIndex(AtlasSizes, settings.AtlasSize));
            shadowBuilder.AddEnum("Point Map Size", {"256", "512", "1024", "2048"}, FindSizeIndex(PointMapSizes, settings.PointMapSize));
            shadowBuilder.AddFloat(
                "Directional Distance", settings.DirectionalDistance, 10.0, 1.0, 100000.0, PropertyUnit::Meter
            );
            shadowBuilder.AddFloat("Cascades", settings.CascadeCount, 1.0, 1.0, CoreEngine::MAX_SHADOW_CASCADES);
            shadowBuilder.AddFloat("Cascade Split Lambda", settings.CascadeSplitLambda, 0.05, 0.0, 1.0);

            // The radii only matter to PCF
            const bool pcf = settings.SoftShadow == SoftShadowSpec::PCF;
            kernel->Enable(pcf);
            disk->Enable(pcf);
            mGrid->ExpandAll();
        }
        mGrid->Thaw();
    }

    void LightingPanel::OnPropertyChanged(wxPropertyGridEvent& event)
    {
        wxPGProperty* property = event.GetProperty();
        if (mEditor == nullptr || property == nullptr)
        {
            return;
        }

        // The field is the property right under its category (a colour's components
        // belong to it)
        wxPGProperty* field = property;
        while (field->GetParent() != nullptr && !field->GetParent()->IsCategory() && !field->GetParent()->IsRoot())
        {
            field = field->GetParent();
        }
        const std::string label = field->GetLabel().utf8_string();

        if (label == "Ambient")
        {
            mEditor->SetAmbient(PropertyReader::ReadColour(*field));
            return;
        }
        if (label == "Sky Lighting" || label == "Sky Intensity")
        {
            CoreEngine::EnvironmentSettings sky = mEditor->GetEnvironmentSettings();
            if (label == "Sky Lighting")
            {
                sky.Enabled = PropertyReader::ReadBool(*field);
            }
            else
            {
                sky.Intensity = PropertyReader::ReadFloat(*field);
            }
            mEditor->SetEnvironmentSettings(sky);
            return;
        }
        if (label == "Tone Mapping")
        {
            mEditor->SetToneMapping(static_cast<CoreEngine::ToneMappingSpec>(PropertyReader::ReadEnum(*field)));
            return;
        }
        if (label == "Viewport Exposure")
        {
            mEditor->SetViewportExposure(PropertyReader::ReadFloat(*field));
            return;
        }

        ShadowSettings settings = mEditor->GetShadowSettings();
        if (label == "Enabled")
        {
            settings.Enabled = PropertyReader::ReadBool(*field);
        }
        else if (label == "Soft Shadow")
        {
            settings.SoftShadow = static_cast<SoftShadowSpec>(PropertyReader::ReadEnum(*field));
        }
        else if (label == "PCF Kernel Radius")
        {
            settings.PcfKernelRadius = static_cast<int>(std::lround(PropertyReader::ReadFloat(*field)));
        }
        else if (label == "Point PCF Disk Radius")
        {
            settings.PointPcfDiskRadius = PropertyReader::ReadFloat(*field);
        }
        else if (label == "Atlas Size")
        {
            settings.AtlasSize = GetSizeAt(AtlasSizes, PropertyReader::ReadEnum(*field));
        }
        else if (label == "Point Map Size")
        {
            settings.PointMapSize = GetSizeAt(PointMapSizes, PropertyReader::ReadEnum(*field));
        }
        else if (label == "Directional Distance")
        {
            settings.DirectionalDistance = PropertyReader::ReadFloat(*field);
        }
        else if (label == "Cascades")
        {
            settings.CascadeCount = static_cast<int>(std::lround(PropertyReader::ReadFloat(*field)));
        }
        else if (label == "Cascade Split Lambda")
        {
            settings.CascadeSplitLambda = PropertyReader::ReadFloat(*field);
        }
        else
        {
            return;
        }
        mEditor->SetShadowSettings(settings);

        // Show the values as stored and which fields apply; not from inside the
        // event, and without rebuilding the grid
        CallAfter([this]() { RefreshShadowValues(); });
    }

    void LightingPanel::RefreshShadowValues()
    {
        if (mEditor == nullptr || mGrid->GetPropertyByName("Shadows.Enabled") == nullptr)
        {
            return;
        }

        const ShadowSettings& settings = mEditor->GetShadowSettings();
        mGrid->SetPropertyValue("Shadows.Enabled", settings.Enabled);
        mGrid->SetPropertyValue("Shadows.Soft Shadow", static_cast<int>(settings.SoftShadow));
        mGrid->SetPropertyValue("Shadows.PCF Kernel Radius", static_cast<double>(settings.PcfKernelRadius));
        mGrid->SetPropertyValue("Shadows.Point PCF Disk Radius", static_cast<double>(settings.PointPcfDiskRadius));
        mGrid->SetPropertyValue("Shadows.Atlas Size", FindSizeIndex(AtlasSizes, settings.AtlasSize));
        mGrid->SetPropertyValue("Shadows.Point Map Size", FindSizeIndex(PointMapSizes, settings.PointMapSize));
        mGrid->SetPropertyValue("Shadows.Directional Distance", static_cast<double>(settings.DirectionalDistance));
        mGrid->SetPropertyValue("Shadows.Cascades", static_cast<double>(settings.CascadeCount));
        mGrid->SetPropertyValue("Shadows.Cascade Split Lambda", static_cast<double>(settings.CascadeSplitLambda));

        // The radii only matter to PCF
        const bool pcf = settings.SoftShadow == SoftShadowSpec::PCF;
        mGrid->EnableProperty("Shadows.PCF Kernel Radius", pcf);
        mGrid->EnableProperty("Shadows.Point PCF Disk Radius", pcf);
    }
}
