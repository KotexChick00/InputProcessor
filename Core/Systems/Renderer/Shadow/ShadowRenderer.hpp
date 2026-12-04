#pragma once
#include <pch.h>
#include <ECS/ComponentManager.hpp>
#include <Systems/Renderer/IRendererPlatform.hpp>
#include <Systems/Renderer/LightData.hpp>
#include <Systems/Renderer/Shadow/ShadowCaster.hpp>
#include <Systems/Renderer/Shadow/ShadowSettings.hpp>
#include <glm/glm.hpp>

namespace CoreEngine
{
    class MeshComponent;
    class CameraComponent;

    // Shadow pass of the RendererSystem (which owns it): draws the depth of the scene seen by each light that got a
    // shadow map this frame (LightManager::BuildLightBlock), and binds the maps for the lit shaders.
    // - Directional/spot lights: one tile each of a square depth atlas (IFrameDepthBuffer, ShadowSettings::AtlasSize,
    //   2x2 tiles). A directional light covers DirectionalDistance around the main camera (orthographic, snapped to
    //   the texels so the edges don't shimmer when the camera moves); a spot light its cone (perspective).
    // - Point lights: a depth cubemap each (IFrameDepthCubeBuffer, ShadowSettings::PointMapSize), its 6 faces drawn
    //   one after the other, storing the distance to the light divided by its range.
    // Only the enabled, opaque MeshComponents whose MeshConfigComponent doesn't turn CastShadows off are drawn.
    // A material with an alpha cutoff (IMaterialData::ApplyShadowMaterial) casts the shadow of its opaque part only.
    // The framebuffers are created on the first need and recreated when their size setting changes; they are freed
    // with the ShadowRenderer (the GL context is still current then).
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
        // framebuffer bound with the viewport set back to viewport; the caller restores its render states.
        void Render(const ShadowCasterList& casters, LightBlockData& lightBlock, ECS::ComponentView<MeshComponent>& meshes, const CameraComponent* camera, const ShadowSettings& settings, const ViewPortOptions& viewport);

        // Points the shader's shadow samplers (ShaderUniforms.hpp) at their texture units and binds the maps there.
        // The samplers are set even without a map, so they never share a unit with a sampler of another type.
        void BindForShader(IShader* shader);

    private:
        void RenderAtlas(const ShadowCasterList& casters, LightBlockData& lightBlock, ECS::ComponentView<MeshComponent>& meshes, const CameraComponent* camera, const ShadowSettings& settings);
        void RenderPointMaps(const ShadowCasterList& casters, LightBlockData& lightBlock, ECS::ComponentView<MeshComponent>& meshes, const ShadowSettings& settings);
        // Draws every shadow-casting mesh with the bound depth shader (uModel set per mesh).
        void DrawCasters(ECS::ComponentView<MeshComponent>& meshes, IShader* shader);

        // World to the light's clip space.
        static glm::mat4 GetDirectionalMatrix(const ShadowCaster& caster, const CameraComponent* camera, const ShadowSettings& settings, unsigned int tileSize);
        static glm::mat4 GetSpotMatrix(const ShadowCaster& caster);

        // The framebuffers at the settings' sizes (recreated when they changed). Null when they can't be created.
        IFrameDepthBuffer* GetAtlas(unsigned int size);
        IFrameDepthCubeBuffer* GetPointMap(int slot, unsigned int size);

        // The lights of the type lose their shadow map: lit without a shadow.
        static void DropShadows(LightBlockData& lightBlock, bool atlasLights, bool pointLights);

    private:
        IRendererPlatform* mPlatform;         // Borrowed
        IShader* mDepthShader = nullptr;      // Owned by the resource manager
        IShader* mPointDepthShader = nullptr; // Owned by the resource manager
        IFrameDepthBuffer* mAtlas = nullptr;  // Deleted by the destructor (or when resized)
        IFrameDepthCubeBuffer* mPointMaps[MAX_POINT_SHADOW_MAPS] = {};
        bool mFailureLogged = false;
    };
}
