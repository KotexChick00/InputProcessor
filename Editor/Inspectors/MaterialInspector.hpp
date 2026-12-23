#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>

namespace Editor
{
    class TextureLibrary;

    // The material data of the MeshMaterialComponent, for the two default shaders: a PhongMaterialData (what Add makes, and
    // the models of most formats) or a PbrMaterialData (glTF models). The textures are image files, loaded through the
    // TextureLibrary; clear the path to remove one. The diffuse or base color texture is multiplied by the color, so keep it
    // white to see the image as it is. The normal texture is a tangent space normal map (Y up, the OpenGL convention),
    // Normal Scale its strength. The colors of a PbrMaterialData are linear and shown as DisplayColor.
    class MaterialInspector : public ComponentInspector<CoreEngine::MeshMaterialComponent>
    {
    public:
        explicit MaterialInspector(TextureLibrary& textures)
            : mTextures(textures)
        {
        }

        const char* GetName() const override { return "Material"; }
        void Add(CoreEngine::Node& node) override;
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node& node, const PropertyChange& change) override;

    private:
        void PopulatePhong(PropertyBuilder& builder, const CoreEngine::PhongMaterialData& material) const;
        void PopulatePbr(PropertyBuilder& builder, const CoreEngine::PbrMaterialData& material) const;
        // The fields both kinds have; false when the field isn't one of them.
        static bool ApplyShared(CoreEngine::BaseLitMaterialData& material, const PropertyChange& change);
        bool ApplyPhong(CoreEngine::PhongMaterialData& material, const PropertyChange& change);
        bool ApplyPbr(CoreEngine::PbrMaterialData& material, const PropertyChange& change);

    private:
        TextureLibrary& mTextures; // Owned by the EditorApplication
    };
}
