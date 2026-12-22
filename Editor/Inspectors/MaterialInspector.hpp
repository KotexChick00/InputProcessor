#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>

namespace Editor
{
    class TextureLibrary;

    // The PhongMaterialData of the MeshMaterialComponent (default Phong shader): colors, opacity, shininess, and the
    // diffuse / specular / normal textures (image files, loaded through the TextureLibrary; clear the path to remove one).
    // The diffuse texture is multiplied by the Diffuse color, so keep it white to see the image as it is. The normal
    // texture is a tangent space normal map (Y up, the OpenGL convention), Normal Scale its strength.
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
        TextureLibrary& mTextures; // Owned by the EditorApplication
    };
}
