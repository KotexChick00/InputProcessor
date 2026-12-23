#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <map>
#include <utility>

namespace Editor
{
    class TextureLibrary;

    // The cubemap of a SkyboxComponent, loaded through the TextureLibrary: either one "Single Image" (a 4:3 / 3:4
    // cross or a 2:1 panorama, its layout recognized automatically) or one image per face. The faces are applied once
    // all six are chosen; until then they wait here and the current cubemap stays. Only the root node's skybox is
    // drawn: the Status line says whether this one is.
    class SkyboxInspector : public ComponentInspector<CoreEngine::SkyboxComponent>
    {
    public:
        explicit SkyboxInspector(TextureLibrary& textures)
            : mTextures(textures)
        {
        }

        const char* GetName() const override { return "Skybox"; }
        void Add(CoreEngine::Node& node) override;
        void Remove(CoreEngine::Node& node) override;
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node& node, const PropertyChange& change) override;

    private:
        // The id of a node and its generation: a newer node may get the id of a deleted one.
        using NodeKey = std::pair<CoreEngine::ECS::EntityID, uint32_t>;

        static NodeKey GetKey(const CoreEngine::Node& node);
        // The faces shown for the node: the ones waiting to be applied, else those of its cubemap.
        CoreEngine::CubemapTextureFiles GetFaces(const CoreEngine::Node& node) const;
        // The path of one face field ("Right", "Left", ...), null for another field.
        static std::string* GetFacePath(CoreEngine::CubemapTextureFiles& faces, const std::string& field);

    private:
        TextureLibrary& mTextures; // Owned by the EditorApplication
        std::map<NodeKey, CoreEngine::CubemapTextureFiles> mPendingFaces; // Not all six chosen yet
    };
}
