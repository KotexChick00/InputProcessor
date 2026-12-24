#include <Editor/Inspectors/MaterialInspector.hpp>
#include <Editor/Assets/TextureLibrary.hpp>
#include <Editor/Inspectors/DisplayColor.hpp>
#include <array>

namespace Editor
{
    using CoreEngine::BaseLitMaterialData;
    using CoreEngine::MeshMaterialComponent;
    using CoreEngine::PbrMaterialData;
    using CoreEngine::PhongMaterialData;
    using CoreEngine::TextureColorSpace;

    namespace
    {
        const char* const ImageWildcard = "Images (*.png;*.jpg;*.jpeg;*.bmp;*.tga)|*.png;*.jpg;*.jpeg;*.bmp;*.tga|All files (*.*)|*.*";

        // A texture field of a PbrMaterialData and what its image holds.
        struct PbrTextureField
        {
            const char* Label;
            CoreEngine::ITexture* PbrMaterialData::* Texture;
            TextureColorSpace ColorSpace;
        };

        constexpr std::array<PbrTextureField, 5> PbrTextureFields{{
            {"Base Color Texture", &PbrMaterialData::BaseColorTexture, TextureColorSpace::Srgb},
            {"Metallic Roughness Texture", &PbrMaterialData::MetallicRoughnessTexture, TextureColorSpace::Linear},
            {"Normal Texture", &PbrMaterialData::NormalTexture, TextureColorSpace::Linear},
            {"Occlusion Texture", &PbrMaterialData::OcclusionTexture, TextureColorSpace::Linear},
            {"Emissive Texture", &PbrMaterialData::EmissiveTexture, TextureColorSpace::Srgb},
        }};

        constexpr double MaxEmissiveStrength = 10000.0;
    }

    void MaterialInspector::Add(CoreEngine::Node& node)
    {
        node.AddComponent<MeshMaterialComponent>()->EmplaceMaterialData<PhongMaterialData>().Diffuse = CoreEngine::ColorRGBA(0.8f, 0.8f, 0.8f);
    }

    void MaterialInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const auto* component = node.GetComponent<MeshMaterialComponent>();
        if (const auto* phong = component->GetMaterialDataAs<PhongMaterialData>())
        {
            PopulatePhong(builder, *phong);
        }
        else if (const auto* pbr = component->GetMaterialDataAs<PbrMaterialData>())
        {
            PopulatePbr(builder, *pbr);
        }
        else
        {
            builder.AddReadOnly("Data", "Not a Phong or PBR material");
        }
    }

    void MaterialInspector::PopulatePhong(PropertyBuilder& builder, const PhongMaterialData& material) const
    {
        builder.AddColour("Diffuse", material.Diffuse);
        builder.AddFloat("Opacity", material.Diffuse.Alpha, 0.05, 0.0, 1.0);
        builder.AddColour("Ambient", material.Ambient);
        builder.AddColour("Specular", material.Specular);
        builder.AddFloat("Shininess", material.Shininess, 4.0, 1.0, 1024.0);
        builder.AddColour("Emissive", material.Emissive);
        builder.AddBool("Use Vertex Color", material.UseVertexColor);
        builder.AddFile("Diffuse Texture", mTextures.GetPath(material.DiffuseTexture), ImageWildcard);
        builder.AddFile("Specular Texture", mTextures.GetPath(material.SpecularTexture), ImageWildcard);
        builder.AddFile("Emissive Texture", mTextures.GetPath(material.EmissiveTexture), ImageWildcard);
        builder.AddFile("Normal Texture", mTextures.GetPath(material.NormalTexture), ImageWildcard);
        builder.AddFloat("Normal Scale", material.NormalScale, 0.1, 0.0, 10.0);
    }

    void MaterialInspector::PopulatePbr(PropertyBuilder& builder, const PbrMaterialData& material) const
    {
        builder.AddColour("Base Color", DisplayColor::FromLinear(material.BaseColor));
        builder.AddFloat("Opacity", material.BaseColor.Alpha, 0.05, 0.0, 1.0);
        builder.AddFloat("Metallic", material.Metallic, 0.05, 0.0, 1.0);
        builder.AddFloat("Roughness", material.Roughness, 0.05, 0.0, 1.0);
        builder.AddColour("Emissive", DisplayColor::FromLinear(material.Emissive));
        builder.AddFloat("Emissive Strength", material.EmissiveStrength, 0.1, 0.0, MaxEmissiveStrength);
        builder.AddBool("Unlit", material.Unlit);
        builder.AddBool("Use Vertex Color", material.UseVertexColor);
        for (const PbrTextureField& field : PbrTextureFields)
        {
            builder.AddFile(field.Label, mTextures.GetPath(material.*field.Texture), ImageWildcard);
        }
        builder.AddFloat("Normal Scale", material.NormalScale, 0.1, 0.0, 10.0);
        builder.AddFloat("Occlusion Strength", material.OcclusionStrength, 0.05, 0.0, 1.0);
    }

    bool MaterialInspector::Apply(CoreEngine::Node& node, const PropertyChange& change)
    {
        auto* component = node.GetComponent<MeshMaterialComponent>();
        if (auto* lit = component->GetMaterialDataAs<BaseLitMaterialData>();
            lit != nullptr && ApplyShared(*lit, change))
        {
            return false;
        }
        if (auto* phong = component->GetMaterialDataAs<PhongMaterialData>())
        {
            return ApplyPhong(*phong, change);
        }
        auto* pbr = component->GetMaterialDataAs<PbrMaterialData>();
        return pbr != nullptr && ApplyPbr(*pbr, change);
    }

    bool MaterialInspector::ApplyShared(BaseLitMaterialData& material, const PropertyChange& change)
    {
        const wxPGProperty& property = *change.FieldProperty;
        if (change.Field == "Use Vertex Color")
        {
            material.UseVertexColor = PropertyReader::ReadBool(property);
        }
        else if (change.Field == "Normal Scale")
        {
            material.NormalScale = PropertyReader::ReadFloat(property);
        }
        else
        {
            return false;
        }
        return true;
    }

    bool MaterialInspector::ApplyPbr(PbrMaterialData& material, const PropertyChange& change)
    {
        const wxPGProperty& property = *change.FieldProperty;
        for (const PbrTextureField& field : PbrTextureFields)
        {
            if (change.Field == field.Label)
            {
                // A file that can't be loaded leaves no texture; the rebuild shows what is actually used.
                material.*field.Texture = mTextures.Load(PropertyReader::ReadString(property), field.ColorSpace);
                return true;
            }
        }
        if (change.Field == "Base Color")
        {
            material.BaseColor = DisplayColor::ToLinear(PropertyReader::ReadColour(property, material.BaseColor.Alpha));
        }
        else if (change.Field == "Opacity")
        {
            material.BaseColor.Alpha = PropertyReader::ReadFloat(property);
        }
        else if (change.Field == "Metallic")
        {
            material.Metallic = PropertyReader::ReadFloat(property);
        }
        else if (change.Field == "Roughness")
        {
            material.Roughness = PropertyReader::ReadFloat(property);
        }
        else if (change.Field == "Emissive")
        {
            material.Emissive = DisplayColor::ToLinear(PropertyReader::ReadColour(property, material.Emissive.Alpha));
        }
        else if (change.Field == "Emissive Strength")
        {
            material.EmissiveStrength = PropertyReader::ReadFloat(property);
        }
        else if (change.Field == "Unlit")
        {
            material.Unlit = PropertyReader::ReadBool(property);
        }
        else if (change.Field == "Occlusion Strength")
        {
            material.OcclusionStrength = PropertyReader::ReadFloat(property);
        }
        return false;
    }

    bool MaterialInspector::ApplyPhong(PhongMaterialData& material, const PropertyChange& change)
    {
        const wxPGProperty& property = *change.FieldProperty;
        if (change.Field == "Diffuse")
        {
            material.Diffuse = PropertyReader::ReadColour(property, material.Diffuse.Alpha);
        }
        else if (change.Field == "Opacity")
        {
            material.Diffuse.Alpha = PropertyReader::ReadFloat(property);
        }
        else if (change.Field == "Ambient")
        {
            material.Ambient = PropertyReader::ReadColour(property, material.Ambient.Alpha);
        }
        else if (change.Field == "Specular")
        {
            material.Specular = PropertyReader::ReadColour(property, material.Specular.Alpha);
        }
        else if (change.Field == "Shininess")
        {
            material.Shininess = PropertyReader::ReadFloat(property);
        }
        else if (change.Field == "Emissive")
        {
            material.Emissive = PropertyReader::ReadColour(property, material.Emissive.Alpha);
        }
        else if (change.Field == "Diffuse Texture" || change.Field == "Specular Texture" ||
                 change.Field == "Emissive Texture" || change.Field == "Normal Texture")
        {
            // A file that can't be loaded leaves no texture; the rebuild shows what is actually used.
            CoreEngine::ITexture* texture = mTextures.Load(PropertyReader::ReadString(property));
            if (change.Field == "Diffuse Texture")
            {
                material.DiffuseTexture = texture;
            }
            else if (change.Field == "Specular Texture")
            {
                material.SpecularTexture = texture;
            }
            else if (change.Field == "Emissive Texture")
            {
                material.EmissiveTexture = texture;
            }
            else
            {
                material.NormalTexture = texture;
            }
            return true;
        }
        return false;
    }
}
