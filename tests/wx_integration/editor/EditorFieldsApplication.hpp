#pragma once
#include "EditorTestApplication.hpp"
#include <Editor/Panels/InspectorPanel.hpp>
#include <Editor/Panels/LightingPanel.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/glm.hpp>
#include <cmath>
#include <string>

// Every field of the Inspector and of the Lighting pane writes the value it shows: a field changed in the grid, as if
// the user had typed it, is read back from the component or the LightManager.
class EditorFieldsApplication : public EditorTestApplication
{
public:
    using EditorTestApplication::EditorTestApplication;

protected:
    std::vector<std::function<void()>> GetSteps() override
    {
        return {
            [this]() { SelectNewNode(); },
            [this]() { AddComponent("Material"); },
            [this]() { CheckPhongFields(); },
            [this]() { CheckPhongTextures(); },
            [this]() { SelectNewNode(); },
            [this]() { AddComponent("Material"); },
            [this]() { UsePbr(); },
            [this]() { CheckPbrFields(); },
            [this]() { CheckPbrTextures(); },
            [this]() { SelectNewNode(); },
            [this]() { AddComponent("Render States"); },
            [this]() { CheckRenderStateFields(); },
            [this]() { SelectNewNode(); },
            [this]() { AddComponent("Directional Light"); },
            [this]() { CheckDirectionalLightFields(); },
            [this]() { SelectNewNode(); },
            [this]() { AddComponent("Point Light"); },
            [this]() { CheckPointLightFields(); },
            [this]() { SelectNewNode(); },
            [this]() { AddComponent("Spot Light"); },
            [this]() { CheckSpotLightFields(); },
            [this]() { CheckSpotAnglesFollow(); },
            [this]() { CheckSpotAnglesShown(); },
            [this]() { SelectNewNode(); },
            [this]() { AddComponent("Camera"); },
            [this]() { CheckCameraFields(); },
            [this]() { CheckRotationField(); },
            [this]() { CheckDisplayFields(); },
            [this]() { CheckShadowFields(); },
            [this]() { CheckShadowRadiiFollowChoice(); },
        };
    }

private:
    // A new empty node, selected. The Inspector shows it from the next step on.
    void SelectNewNode()
    {
        NewScene();
        mNode = CreateNode(Editor::NodePreset::Empty, nullptr);
    }

    // With the values the Inspector's Add Component gives it.
    void AddComponent(const std::string& component)
    {
        GetPanel<Editor::InspectorPanel>().AddComponent(component);
        assert(GetUndoName() == "Add " + component);
    }

    static wxPropertyGrid& GetInspectorGrid()
    {
        auto* grid = FindChild<wxPropertyGrid>(&GetPanel<Editor::InspectorPanel>());
        assert(grid);
        return *grid;
    }

    static wxPropertyGrid& GetLightingGrid()
    {
        auto* grid = FindChild<wxPropertyGrid>(&GetPanel<Editor::LightingPanel>());
        assert(grid);
        return *grid;
    }

    static wxPGProperty& GetField(wxPropertyGrid& grid, const std::string& name)
    {
        wxPGProperty* field = grid.GetPropertyByName(name);
        assert(field);
        return *field;
    }

    static void Change(wxPropertyGrid& grid, const std::string& name, const wxVariant& value)
    {
        grid.ChangePropertyValue(&GetField(grid, name), value);
    }

    static wxVariant Colour(int red, int green, int blue)
    {
        wxVariant value;
        value << wxColour(red, green, blue);
        return value;
    }

    // A field of the Inspector: the step it makes is named after it.
    static void Edit(const std::string& component, const std::string& field, const wxVariant& value)
    {
        Change(GetInspectorGrid(), component + "." + field, value);
        assert(GetUndoName() == "Change " + component + " " + field);
    }

    static bool IsNear(float a, float b) { return std::abs(a - b) < 1e-4f; }

    static bool IsColour(const CoreEngine::ColorRGBA& color, int red, int green, int blue)
    {
        return IsNear(color.Red, red / 255.0f) && IsNear(color.Green, green / 255.0f) &&
            IsNear(color.Blue, blue / 255.0f);
    }

    static std::string GetImage(const char* name) { return std::string(TEST_ASSET_DIR) + "/features/textures/" + name; }

    // ----- Material -----

    CoreEngine::PhongMaterialData& GetPhong() const
    {
        auto* data =
            mNode->GetComponent<CoreEngine::MeshMaterialComponent>()
                ->GetMaterialDataAs<CoreEngine::PhongMaterialData>();
        assert(data);
        return *data;
    }

    CoreEngine::PbrMaterialData& GetPbr() const
    {
        auto* data =
            mNode->GetComponent<CoreEngine::MeshMaterialComponent>()->GetMaterialDataAs<CoreEngine::PbrMaterialData>();
        assert(data);
        return *data;
    }

    void CheckPhongFields()
    {
        Edit("Material", "Diffuse", Colour(10, 20, 30));
        Edit("Material", "Opacity", 0.25);
        assert(IsColour(GetPhong().Diffuse, 10, 20, 30) && GetPhong().Diffuse.Alpha == 0.25f);
        Edit("Material", "Diffuse", Colour(40, 50, 60)); // The color keeps the opacity
        assert(IsColour(GetPhong().Diffuse, 40, 50, 60) && GetPhong().Diffuse.Alpha == 0.25f);
        Edit("Material", "Ambient", Colour(1, 2, 3));
        Edit("Material", "Specular", Colour(4, 5, 6));
        Edit("Material", "Shininess", 128.0);
        Edit("Material", "Emissive", Colour(7, 8, 9));
        Edit("Material", "Use Vertex Color", true);
        Edit("Material", "Normal Scale", 2.0);
        const CoreEngine::PhongMaterialData& material = GetPhong();
        assert(IsColour(material.Ambient, 1, 2, 3) && IsColour(material.Specular, 4, 5, 6));
        assert(IsColour(material.Emissive, 7, 8, 9) && material.Shininess == 128.0f);
        assert(material.UseVertexColor && material.NormalScale == 2.0f);
        assert(Undo() && GetPhong().NormalScale == 1.0f);
    }

    // Each texture field fills its own slot.
    void CheckPhongTextures()
    {
        Editor::TextureLibrary& textures = GetTextureLibrary();
        Change(GetInspectorGrid(), "Material.Diffuse Texture", wxString(GetImage("texture.png")));
        assert(GetPhong().DiffuseTexture == textures.Load(GetImage("texture.png")) && GetPhong().DiffuseTexture);
        assert(!GetPhong().SpecularTexture && !GetPhong().EmissiveTexture && !GetPhong().NormalTexture);
        const std::pair<const char*, CoreEngine::ITexture * CoreEngine::PhongMaterialData::*> fields[] = {
            {"Material.Specular Texture", &CoreEngine::PhongMaterialData::SpecularTexture},
            {"Material.Emissive Texture", &CoreEngine::PhongMaterialData::EmissiveTexture},
            {"Material.Normal Texture", &CoreEngine::PhongMaterialData::NormalTexture},
        };
        for (const auto& [name, slot] : fields)
        {
            Change(GetInspectorGrid(), name, wxString(GetImage("orientation.png")));
            assert(GetPhong().*slot == textures.Load(GetImage("orientation.png")));
        }

        // A file that can't be loaded leaves no texture, and so does an empty field
        Change(GetInspectorGrid(), "Material.Diffuse Texture", wxString("no such image.png"));
        assert(!GetPhong().DiffuseTexture);
        Change(GetInspectorGrid(), "Material.Specular Texture", wxString());
        assert(!GetPhong().SpecularTexture && GetPhong().EmissiveTexture);
    }

    void UsePbr()
    {
        mNode->GetComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PbrMaterialData>();
        NotifyComponentsChanged("Use PBR");
    }

    // The pickers show gamma encoded colors, the material holds linear ones.
    void CheckPbrFields()
    {
        const auto isLinear = [](const CoreEngine::ColorRGBA& color, int red, int green, int blue) {
            const auto linear = [](int channel) {
                return std::pow(channel / 255.0f, 2.2f);
            };
            return IsNear(color.Red, linear(red)) && IsNear(color.Green, linear(green)) &&
                IsNear(color.Blue, linear(blue));
        };
        Edit("Material", "Base Color", Colour(128, 64, 255));
        Edit("Material", "Opacity", 0.5);
        Edit("Material", "Metallic", 0.75);
        Edit("Material", "Roughness", 0.125);
        Edit("Material", "Emissive", Colour(0, 128, 0));
        Edit("Material", "Emissive Strength", 5.0);
        Edit("Material", "Unlit", true);
        Edit("Material", "Use Vertex Color", true);
        Edit("Material", "Normal Scale", 0.5);
        Edit("Material", "Occlusion Strength", 0.25);
        const CoreEngine::PbrMaterialData& material = GetPbr();
        assert(isLinear(material.BaseColor, 128, 64, 255) && material.BaseColor.Alpha == 0.5f);
        assert(isLinear(material.Emissive, 0, 128, 0));
        assert(material.Metallic == 0.75f && material.Roughness == 0.125f && material.EmissiveStrength == 5.0f);
        assert(material.Unlit && material.UseVertexColor);
        assert(material.NormalScale == 0.5f && material.OcclusionStrength == 0.25f);
    }

    // Color images are loaded as sRGB, images of numbers as linear.
    void CheckPbrTextures()
    {
        using CoreEngine::PbrMaterialData;
        using CoreEngine::TextureColorSpace;
        struct Field
        {
            const char* Name;
            CoreEngine::ITexture* PbrMaterialData::* Slot;
            TextureColorSpace ColorSpace;
        };
        const std::string image = GetImage("orientation.png");
        for (const Field& field :
             {Field{"Material.Base Color Texture", &PbrMaterialData::BaseColorTexture, TextureColorSpace::Srgb},
              Field{"Material.Metallic Roughness Texture",
                    &PbrMaterialData::MetallicRoughnessTexture,
                    TextureColorSpace::Linear},
              Field{"Material.Normal Texture", &PbrMaterialData::NormalTexture, TextureColorSpace::Linear},
              Field{"Material.Occlusion Texture", &PbrMaterialData::OcclusionTexture, TextureColorSpace::Linear},
              Field{"Material.Emissive Texture", &PbrMaterialData::EmissiveTexture, TextureColorSpace::Srgb}})
        {
            assert(!(GetPbr().*field.Slot));
            Change(GetInspectorGrid(), field.Name, wxString(image));
            assert(GetPbr().*field.Slot != nullptr);
            assert(GetPbr().*field.Slot == GetTextureLibrary().Load(image, field.ColorSpace));
        }
    }

    // ----- Render states -----

    void CheckRenderStateFields()
    {
        const auto& config = *mNode->GetComponent<CoreEngine::MeshConfigComponent>();
        for (const bool value : {true, false, true})
        {
            Change(GetInspectorGrid(), "Render States.Transparent", value);
            Change(GetInspectorGrid(), "Render States.Depth Test", value);
            Change(GetInspectorGrid(), "Render States.Depth Write", value);
            Change(GetInspectorGrid(), "Render States.Cull Back Faces", value);
            Change(GetInspectorGrid(), "Render States.Cast Shadows", value);
            assert(config.BlendOptions.Enabled == value && config.DepthOptions.Enabled == value);
            assert((config.DepthOptions.Operation == CoreEngine::DepthOperation::ReadAndWrite) == value);
            assert(config.CullFaceOptions.Enabled == value && config.CastShadows == value);
        }
        assert(config.BlendOptions.SourceFactorRGBFunc == CoreEngine::BlendRGBFactorFunc::SourceAlpha);
        assert(config.BlendOptions.DestinationFactorRGBFunc == CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha);
        assert(config.CullFaceOptions.CullFaceMode == CoreEngine::CullFaceMode::Back);
    }

    // ----- Lights -----

    void CheckDirectionalLightFields()
    {
        const auto& light = *mNode->GetComponent<CoreEngine::DirectionalLightComponent>();
        Edit("Directional Light", "Color", Colour(10, 20, 30));
        Edit("Directional Light", "Intensity", 100000.0);
        Edit("Directional Light", "Cast Shadows", false);
        Edit("Directional Light", "Shadow Bias", 0.5);
        assert(IsColour(light.Color, 10, 20, 30) && light.Intensity == 100000.0f);
        assert(!light.CastShadows && light.ShadowBias == 0.5f);
        Edit("Directional Light", "Enabled", false);
        assert(!light.IsEnabled());
    }

    void CheckPointLightFields()
    {
        const auto& light = *mNode->GetComponent<CoreEngine::PointLightComponent>();
        Edit("Point Light", "Color", Colour(30, 20, 10));
        Edit("Point Light", "Intensity", 54.0);
        Edit("Point Light", "Range", 2.5);
        Edit("Point Light", "Cast Shadows", false);
        Edit("Point Light", "Shadow Bias", 0.25);
        assert(IsColour(light.Color, 30, 20, 10) && light.Intensity == 54.0f && light.Range == 2.5f);
        assert(!light.CastShadows && light.ShadowBias == 0.25f);
    }

    const CoreEngine::SpotLightComponent& GetSpot() const
    {
        return *mNode->GetComponent<CoreEngine::SpotLightComponent>();
    }

    void CheckSpotLightFields()
    {
        Edit("Spot Light", "Color", Colour(1, 2, 3));
        Edit("Spot Light", "Intensity", 7.0);
        Edit("Spot Light", "Range", 20.0);
        Edit("Spot Light", "Inner Angle", 10.0);
        Edit("Spot Light", "Outer Angle", 40.0);
        Edit("Spot Light", "Cast Shadows", false);
        Edit("Spot Light", "Shadow Bias", 0.125);
        assert(IsColour(GetSpot().Color, 1, 2, 3) && GetSpot().Intensity == 7.0f && GetSpot().Range == 20.0f);
        assert(IsNear(GetSpot().InnerConeAngle, glm::radians(10.0f)));
        assert(IsNear(GetSpot().OuterConeAngle, glm::radians(40.0f)));
        assert(!GetSpot().CastShadows && GetSpot().ShadowBias == 0.125f);
    }

    // An inner angle past the outer one takes it along.
    void CheckSpotAnglesFollow()
    {
        Edit("Spot Light", "Inner Angle", 60.0);
        assert(IsNear(GetSpot().InnerConeAngle, glm::radians(60.0f)));
        assert(IsNear(GetSpot().OuterConeAngle, glm::radians(60.0f)));
    }

    // The grid was rebuilt to show it; the other way round works the same.
    void CheckSpotAnglesShown()
    {
        const double shown = GetField(GetInspectorGrid(), "Spot Light.Outer Angle").GetValue().GetDouble();
        assert(std::abs(shown - 60.0) < 1e-3);
        Edit("Spot Light", "Outer Angle", 5.0);
        assert(IsNear(GetSpot().InnerConeAngle, glm::radians(5.0f)));
        assert(IsNear(GetSpot().OuterConeAngle, glm::radians(5.0f)));
    }

    // ----- Camera and transform -----

    void CheckCameraFields()
    {
        const auto& camera = *mNode->GetComponent<CoreEngine::CameraComponent>();
        Edit("Camera", "Field Of View", 90.0);
        Edit("Camera", "Near", 0.5);
        Edit("Camera", "Far", 50.0);
        Edit("Camera", "Size", 4.0);
        Edit("Camera", "Exposure", -2.0);
        assert(camera.GetProjection() == CoreEngine::CameraProjection::Perspective);
        assert(IsNear(camera.GetFovY(), glm::radians(90.0f)) && camera.GetOrthographicHeight() == 4.0f);
        assert(camera.GetNearClip() == 0.5f && camera.GetFarClip() == 50.0f && camera.GetExposure() == -2.0f);

        Edit("Camera", "Projection", 1);
        assert(camera.GetProjection() == CoreEngine::CameraProjection::Orthographic);
        Edit("Camera", "Size", 6.0);
        Edit("Camera", "Projection", 0);
        assert(IsNear(camera.GetFovY(), glm::radians(90.0f)) && camera.GetOrthographicHeight() == 6.0f);

        // The far plane stays behind the near one
        Edit("Camera", "Near", 80.0);
        assert(camera.GetNearClip() == 80.0f && camera.GetFarClip() > camera.GetNearClip());
    }

    // Degrees in the grid, radians in the component.
    void CheckRotationField()
    {
        const wxPGProperty& rotation = GetField(GetInspectorGrid(), "Transform.Rotation");
        GetInspectorGrid().ChangePropertyValue(rotation.Item(1), 90.0);
        assert(GetUndoName() == "Change Transform Rotation");
        const glm::vec3 euler = mNode->GetComponent<CoreEngine::TransformComponent>()->GetRotationEuler();
        assert(IsNear(euler.x, 0) && IsNear(euler.y, glm::half_pi<float>()) && IsNear(euler.z, 0));
    }

    // ----- Lighting pane -----

    void CheckDisplayFields()
    {
        const std::string undoName = GetUndoName();
        const auto ambient = GetAmbient();
        const auto toneMapping = GetToneMapping();
        const float exposure = GetViewportExposure();
        wxPropertyGrid& grid = GetLightingGrid();

        Change(grid, "Environment.Ambient", Colour(10, 20, 30));
        assert(IsColour(GetAmbient(), 10, 20, 30));
        for (const int choice : {1, 0, 1})
        {
            Change(grid, "Display.Tone Mapping", choice);
            assert(static_cast<int>(GetToneMapping()) == choice);
        }
        Change(grid, "Display.Viewport Exposure", 3.0);
        assert(GetViewportExposure() == 3.0f);
        assert(GetUndoName() == undoName); // Settings of the view, not of the scene

        SetAmbient(ambient);
        SetToneMapping(toneMapping);
        SetViewportExposure(exposure);
    }

    void CheckShadowFields()
    {
        mShadows = GetShadowSettings();
        wxPropertyGrid& grid = GetLightingGrid();

        Change(grid, "Shadows.Enabled", !mShadows.Enabled);
        assert(GetShadowSettings().Enabled != mShadows.Enabled);
        Change(grid, "Shadows.PCF Kernel Radius", 2.0);
        Change(grid, "Shadows.Point PCF Disk Radius", 0.25);
        Change(grid, "Shadows.Atlas Size", 2);
        Change(grid, "Shadows.Point Map Size", 3);
        Change(grid, "Shadows.Directional Distance", 250.0);
        Change(grid, "Shadows.Cascades", 2.0);
        Change(grid, "Shadows.Cascade Split Lambda", 0.25);
        const CoreEngine::ShadowSettings& settings = GetShadowSettings();
        assert(settings.PcfKernelRadius == 2 && settings.PointPcfDiskRadius == 0.25f);
        assert(settings.AtlasSize == 4096 && settings.PointMapSize == 2048);
        assert(settings.DirectionalDistance == 250.0f && settings.CascadeCount == 2);
        assert(settings.CascadeSplitLambda == 0.25f);

        Change(grid, "Shadows.Soft Shadow", 0);
        assert(GetShadowSettings().SoftShadow == CoreEngine::SoftShadowSpec::Hard);
    }

    // The radii only matter to PCF.
    void CheckShadowRadiiFollowChoice()
    {
        wxPropertyGrid& grid = GetLightingGrid();
        assert(!GetField(grid, "Shadows.PCF Kernel Radius").IsEnabled());
        assert(!GetField(grid, "Shadows.Point PCF Disk Radius").IsEnabled());
        Change(grid, "Shadows.Soft Shadow", 1);
        assert(GetShadowSettings().SoftShadow == CoreEngine::SoftShadowSpec::PCF);
        SetShadowSettings(mShadows); // The LightManager outlives this Editor
    }

    CoreEngine::Node* mNode = nullptr;
    CoreEngine::ShadowSettings mShadows;
};
