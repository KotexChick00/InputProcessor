#pragma once
#include <pch.h>
#include <ECS/ComponentManager.hpp>
#include <Systems/Renderer/IRendererPlatform.hpp>
#include <Systems/Renderer/LightData.hpp>
#include <Systems/Renderer/ViewFrustum.hpp>
#include <Systems/Renderer/Shadow/ShadowCascades.hpp>
#include <Systems/Renderer/Shadow/ShadowCaster.hpp>
#include <Systems/Renderer/Shadow/ShadowSettings.hpp>
#include <Systems/Renderer/Skinning/SkinBuffers.hpp>
#include <glm/glm.hpp>

namespace CoreEngine
{
    class MeshComponent;
    class CameraComponent;
    class IMaterialData;

    // Shadow pass of the RendererSystem (which owns it): draws the depth of the scene seen by each light that got a
    // shadow map this frame (LightManager::BuildLightBlock), and binds the maps for the lit shaders.
    // - Directional/spot lights: tiles of a depth atlas (IFrameDepthBuffer) of 2x2 tiles, then 4x2, 4x3, 4x4 and 6x4 as
    //   more are needed. A tile is ShadowSettings::AtlasSize / 2 wide, so a shadow keeps its details however many lights
    //   there are, unless the atlas would pass 16384 texels. A directional light has a tile per cascade
    //   (ShadowCascades.hpp): each covers a slice of what the main camera sees, up to DirectionalDistance from it
    //   (orthographic); a spot light has one for its cone (perspective).
    // - Point lights: a cubemap each of a depth cubemap array (IFrameDepthCubeBuffer, ShadowSettings::PointMapSize), its
    //   6 faces drawn one after the other, storing the distance to the light divided by its range.
    // Only the enabled, opaque MeshComponents whose MeshConfigComponent doesn't turn CastShadows off are drawn, each one
    // only in the maps it can reach (ViewFrustum).
    // A material with an alpha cutoff (IMaterialData::ApplyShadowMaterial) casts the shadow of its opaque part only.
    // The framebuffers are created on the first need, and recreated when their size setting changes or when more lights
    // need a map (not when there are fewer, so a light turned off and on doesn't recreate them); one that can't be created
    // is tried again only when the size setting changes or fewer lights need a map, not every frame. They are freed with
    // the ShadowRenderer (the GL context is still current then).
    class ShadowRenderer
    {
    public:
        // platform: borrowed, outlives the ShadowRenderer.
        explicit ShadowRenderer(IRendererPlatform* platform);
        ~ShadowRenderer();

        ShadowRenderer(const ShadowRenderer&) = delete;
        ShadowRenderer& operator=(const ShadowRenderer&) = delete;

        // Compiles the depth shaders. False when they don't compile: Render then drops every shadow.
        bool Init();

        // Draws the shadow maps of the casters and writes ShadowMatrices, ShadowTiles and Counts.w in the LightBlock.
        // A light whose map couldn't be created loses its slot (lit without a shadow). Leaves the window's
        // framebuffer bound with the viewport set back to viewport; the caller restores its render states. skins: the
        // joint matrices of this frame, by which the skinned meshes cast the shadow of their pose.
        void Render(
            const ShadowCasterList& casters,
            LightBlockData& lightBlock,
            ECS::ComponentView<MeshComponent>& meshes,
            const SkinBuffers& skins,
            const CameraComponent* camera,
            const ShadowSettings& settings,
            const ViewPortOptions& viewport
        );

        // Points the shader's shadow samplers (ShaderUniforms.hpp) at their texture units and binds the maps there.
        // The samplers are set even without a map, so they never share a unit with a sampler of another type.
        void BindForShader(IShader* shader);

    private:
        // A mesh that casts shadows this frame: what every map needs of it, looked up once.
        struct CasterMesh
        {
            const MeshComponent* Mesh;
            const IMaterialData* Material; // Null without one
            IUniformBuffer* Joints;        // Its JointBlock, null when it isn't skinned
            glm::mat4 Model;
            WorldBox Bounds;
        };

        // Fills mCasterMeshes, mCasterBounds and mReceiverBounds, uploading the dirty meshes.
        void CollectMeshes(ECS::ComponentView<MeshComponent>& meshes, const SkinBuffers& skins);
        // The spheres of the camera's slices, one per cascade.
        std::array<BoundingSphere, MAX_SHADOW_CASCADES> GetCascadeSpheres(
            const CameraComponent* camera, const ShadowSettings& settings
        ) const;
        void RenderAtlas(const ShadowCasterList& casters, LightBlockData& lightBlock, const CameraComponent* camera, const ShadowSettings& settings);
        void RenderPointMaps(const ShadowCasterList& casters, LightBlockData& lightBlock, const ShadowSettings& settings);
        // Draws the mCasterMeshes that lightSpace sees with the bound depth shader (uLightSpace, and uModel per mesh).
        void DrawCasters(IShader* shader, const glm::mat4& lightSpace);

        // World to the light's clip space.
        static glm::mat4 GetSpotMatrix(const ShadowCaster& caster);

        // The framebuffers at the settings' sizes with room for the maps (recreated when they don't fit). Null when they
        // can't be created. GetAtlas also sets mAtlasColumns, mAtlasRows and mAtlasTileSize (smaller than asked for when
        // the atlas would be too wide).
        IFrameDepthBuffer* GetAtlas(unsigned int requestedTileSize, int tileCount);
        IFrameDepthCubeBuffer* GetPointMaps(unsigned int size, int mapCount);

        // The lights of the type lose their shadow map: lit without a shadow.
        static void DropShadows(LightBlockData& lightBlock, bool atlasLights, bool pointLights);

    private:
        IRendererPlatform* mPlatform;         // Borrowed
        IShader* mDepthShader = nullptr;      // Owned by the resource manager
        IShader* mPointDepthShader = nullptr; // Owned by the resource manager
        Unique<IFrameDepthBuffer> mAtlas;
        // Size of the atlas; without one, the size that could not be created (0: none was asked for)
        unsigned int mAtlasRequestedTileSize = 0; // Texels per side of a tile, as the settings ask
        unsigned int mAtlasTileSize = 0;          // As made
        int mAtlasColumns = 0;
        int mAtlasRows = 0;
        Unique<IFrameDepthCubeBuffer> mPointMaps;
        // Size of the cubemaps; without them, the size that could not be created (0: none was asked for)
        unsigned int mPointMapSize = 0; // Texels per side of a face
        unsigned int mPointCubeCount = 0;
        std::vector<CasterMesh> mCasterMeshes; // Rebuilt every frame (reused, no allocation)
        std::vector<WorldBox> mCasterBounds;   // Of the mCasterMeshes, what a cascade reaches back to
        std::vector<WorldBox> mReceiverBounds; // Of the meshes that show shadows, what the cascades cover
        bool mFailureLogged = false;
    };
}
