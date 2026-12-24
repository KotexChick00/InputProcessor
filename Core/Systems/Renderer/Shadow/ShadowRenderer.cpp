#include <Systems/Renderer/Shadow/ShadowRenderer.hpp>
#include <Systems/Renderer/ShaderUniforms.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <Logger/Logger.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace CoreEngine
{
    // The atlas is a grid of tiles, one per slot: the first of these with room for them. ShadowSettings::AtlasSize is
    // the side of the first one; a tile of a wider grid shrinks when it has to, to stay within MAX_ATLAS_SIDE.
    struct AtlasGrid
    {
        int Columns;
        int Rows;
    };
    static constexpr AtlasGrid ATLAS_GRIDS[] = {{2, 2}, {4, 2}, {4, 3}, {4, 4}, {6, 4}};
    // The texels a side of a texture can have in any Opengl 4.1.
    static constexpr unsigned int MAX_ATLAS_SIDE = 16384;
    // Half the side of the area around the origin a directional light covers without a camera.
    static constexpr float NO_CAMERA_RADIUS = 15.f;
    CORE_STATIC_ASSERT(std::rbegin(ATLAS_GRIDS)->Columns* std::rbegin(ATLAS_GRIDS)->Rows >= MAX_SHADOW_MAPS, "The shadow atlas needs a tile per shadow map!");

    // Near plane of the spot and point light projections.
    static constexpr float SHADOW_NEAR_PLANE = .05f;
    // Widest spot cone a perspective projection can take.
    static constexpr float MAX_SPOT_FIELD_OF_VIEW = glm::radians(170.f);

    // Direction and up vector of each cubemap face (+X, -X, +Y, -Y, +Z, -Z), as Opengl samples them.
    static const glm::vec3 CUBE_FACE_DIRECTIONS[CUBE_FACE_COUNT] = {
        {1.f, 0.f, 0.f}, {-1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {0.f, -1.f, 0.f}, {0.f, 0.f, 1.f}, {0.f, 0.f, -1.f}};
    static const glm::vec3 CUBE_FACE_UPS[CUBE_FACE_COUNT] = {
        {0.f, -1.f, 0.f}, {0.f, -1.f, 0.f}, {0.f, 0.f, 1.f}, {0.f, 0.f, -1.f}, {0.f, -1.f, 0.f}, {0.f, -1.f, 0.f}};

    // The entity's T when it has one and it is enabled, else null.
    template <typename T>
    static const T* GetEnabledComponent(ECS::EntityID entityID)
    {
        const T* component = ECS::ComponentManager::GetInstance().GetComponentByEntityID<T>(entityID);
        return component != nullptr && component->IsEnabled() ? component : nullptr;
    }

    ShadowRenderer::ShadowRenderer(IRendererPlatform* platform)
        : mPlatform(platform)
    {
        CORE_ASSERT(mPlatform != nullptr && "The ShadowRenderer needs a platform!");
    }

    ShadowRenderer::~ShadowRenderer()
    {
        // The framebuffer manager is still alive: the RendererSystem is destroyed before the platform
        mAtlas.reset();
        mPointMaps.reset();
    }

    bool ShadowRenderer::Init()
    {
        BaseResourceManager* resourceManager = mPlatform->GetResourceManager();
        if (resourceManager == nullptr || mPlatform->GetFrameBufferManager() == nullptr)
        {
            return false;
        }

        const ShaderSources depthSources = mPlatform->GetDefaultShaderSources(DefaultShaderType::ShadowDepth);
        const ShaderSources pointDepthSources = mPlatform->GetDefaultShaderSources(DefaultShaderType::PointShadowDepth);
        if (depthSources.Vertex != nullptr && depthSources.Fragment != nullptr)
        {
            mDepthShader = resourceManager->CreateShaderFromSources(depthSources.Vertex, depthSources.Fragment);
        }
        if (pointDepthSources.Vertex != nullptr && pointDepthSources.Fragment != nullptr)
        {
            mPointDepthShader = resourceManager->CreateShaderFromSources(pointDepthSources.Vertex, pointDepthSources.Fragment);
        }
        if (mDepthShader == nullptr || mPointDepthShader == nullptr)
        {
            IP_ENGINE_ERROR("ShadowRenderer: failed to create the shadow depth shaders, the lights won't cast shadows");
            return false;
        }
        for (IShader* shader : {mDepthShader, mPointDepthShader})
        {
            if (shader->HasUniformBlock(SHADER_UNIFORM_JOINT_BLOCK))
            {
                shader->SetUniformBuffer(SHADER_UNIFORM_JOINT_BLOCK, JOINT_BLOCK_BINDING_POINT);
            }
        }
        return true;
    }

    void ShadowRenderer::Render(
        const ShadowCasterList& casters,
        LightBlockData& lightBlock,
        ECS::ComponentView<MeshComponent>& meshes,
        const SkinBuffers& skins,
        const CameraComponent* camera,
        const ShadowSettings& settings,
        const ViewPortOptions& viewport
    )
    {
        lightBlock.Counts.w = 0;
        if (casters.Empty())
        {
            return;
        }

        // Every depth pass tests and writes depth, without blending or culling (both faces cast shadows)
        DepthOptions depthOptions;
        depthOptions.Enabled = true;
        depthOptions.PassFunc = DepthPassFunc::Less;
        depthOptions.Operation = DepthOperation::ReadAndWrite;
        mPlatform->ApplyRenderStates(depthOptions, StencilOptions{}, BlendOptions{}, CullFaceOptions{});

        CollectMeshes(meshes, skins);
        RenderAtlas(casters, lightBlock, camera, settings);
        RenderPointMaps(casters, lightBlock, settings);

        if (mDepthShader != nullptr)
        {
            mDepthShader->Unuse();
        }
        // Back to the window's framebuffer
        if (mAtlas != nullptr)
        {
            mAtlas->Unbind();
        }
        else if (mPointMaps != nullptr)
        {
            mPointMaps->Unbind();
        }
        mPlatform->GetRendererCommand()->SetViewport(viewport.X, viewport.Y, viewport.Width, viewport.Height);
    }

    void ShadowRenderer::RenderAtlas(const ShadowCasterList& casters, LightBlockData& lightBlock, const CameraComponent* camera, const ShadowSettings& settings)
    {
        if (casters.MapCount == 0)
        {
            return;
        }

        const unsigned int requestedTileSize = settings.AtlasSize / static_cast<unsigned int>(ATLAS_GRIDS[0].Columns);
        IFrameDepthBuffer* atlas = mDepthShader != nullptr && mPointDepthShader != nullptr
            ? GetAtlas(requestedTileSize, casters.TileCount)
            : nullptr;
        if (atlas == nullptr)
        {
            DropShadows(lightBlock, true, false);
            return;
        }

        BaseRendererCommand* command = mPlatform->GetRendererCommand();
        const glm::vec2 tileScale(1.f / static_cast<float>(mAtlasColumns), 1.f / static_cast<float>(mAtlasRows));
        const ViewPortSize atlasSize = atlas->GetViewPortSize();

        atlas->Bind();
        command->SetViewport(0, 0, atlasSize.Width, atlasSize.Height);
        command->ClearBuffers(ClearBufferMasks::Depth);

        const std::array<BoundingSphere, MAX_SHADOW_CASCADES> spheres = GetCascadeSpheres(camera, settings);
        const unsigned int tileSize = mAtlasTileSize;
        // The tile of a slot, ready to be drawn: its place in the atlas goes to the LightBlock
        const auto useTile = [&](int slot, const glm::mat4& lightSpace) {
            const int column = slot % mAtlasColumns;
            const int row = slot / mAtlasColumns;
            lightBlock.ShadowMatrices[slot] = lightSpace;
            lightBlock.ShadowTiles[slot] = glm::vec4(glm::vec2(column, row) * tileScale, tileScale);
            command->SetViewport(column * tileSize, row * tileSize, tileSize, tileSize);
        };

        for (int index = 0; index < casters.MapCount; ++index)
        {
            const ShadowCaster& caster = casters.Maps[index];
            if (caster.Type == ShadowCasterType::Directional)
            {
                mDepthShader->Use();
                for (int cascade = 0; cascade < caster.TileCount; ++cascade)
                {
                    const glm::mat4 lightSpace =
                        FitDirectionalCascade(spheres[cascade], caster.Direction, tileSize, mCasterBounds);
                    useTile(caster.Slot + cascade, lightSpace);
                    DrawCasters(mDepthShader, lightSpace);
                }
                continue;
            }

            // A spot stores its distance divided by its range like a point light: the perspective depth is too
            // non-linear for a constant bias (0.005 of it is meters away from the light)
            const glm::mat4 lightSpace = GetSpotMatrix(caster);
            mPointDepthShader->Use();
            mPointDepthShader->SetUniform3f(
                SHADER_UNIFORM_LIGHT_POSITION, caster.Position.x, caster.Position.y, caster.Position.z
            );
            mPointDepthShader->SetUniform1f(SHADER_UNIFORM_FAR_PLANE, std::max(caster.Range, SHADOW_NEAR_PLANE * 2.f));
            useTile(caster.Slot, lightSpace);
            DrawCasters(mPointDepthShader, lightSpace);
        }
        lightBlock.Counts.w = casters.TileCount;
    }

    void ShadowRenderer::RenderPointMaps(const ShadowCasterList& casters, LightBlockData& lightBlock, const ShadowSettings& settings)
    {
        if (casters.PointMapCount == 0)
        {
            return;
        }
        IFrameDepthCubeBuffer* pointMaps = mPointDepthShader != nullptr ? GetPointMaps(settings.PointMapSize, casters.PointMapCount) : nullptr;
        if (pointMaps == nullptr)
        {
            DropShadows(lightBlock, false, true);
            return;
        }

        BaseRendererCommand* command = mPlatform->GetRendererCommand();
        mPointDepthShader->Use();

        for (int index = 0; index < casters.PointMapCount; ++index)
        {
            const ShadowCaster& caster = casters.PointMaps[index];
            const float range = std::max(caster.Range, SHADOW_NEAR_PLANE * 2.f);
            const glm::mat4 projection = glm::perspective(glm::radians(90.f), 1.f, SHADOW_NEAR_PLANE, range);
            mPointDepthShader->SetUniform3f(SHADER_UNIFORM_LIGHT_POSITION, caster.Position.x, caster.Position.y, caster.Position.z);
            mPointDepthShader->SetUniform1f(SHADER_UNIFORM_FAR_PLANE, range);

            for (unsigned int face = 0; face < CUBE_FACE_COUNT; ++face)
            {
                pointMaps->BindFace(static_cast<unsigned int>(caster.Slot), face);
                command->SetViewport(0, 0, settings.PointMapSize, settings.PointMapSize);
                command->ClearBuffers(ClearBufferMasks::Depth);

                const glm::mat4 lightSpace = projection * glm::lookAt(caster.Position, caster.Position + CUBE_FACE_DIRECTIONS[face], CUBE_FACE_UPS[face]);
                DrawCasters(mPointDepthShader, lightSpace);
            }
        }
    }

    void ShadowRenderer::CollectMeshes(ECS::ComponentView<MeshComponent>& meshes, const SkinBuffers& skins)
    {
        mCasterMeshes.clear();
        mCasterBounds.clear();
        mReceiverBounds.clear();
        for (MeshComponent& mesh : meshes)
        {
            if (mesh.IsDirty())
            {
                mesh.UploadToGPU(mPlatform->GetResourceManager());
            }
            if (!mesh.IsUploaded())
            {
                continue;
            }

            const TransformComponent* transform = GetEnabledComponent<TransformComponent>(mesh.GetOwner());
            const MeshMaterialComponent* material = GetEnabledComponent<MeshMaterialComponent>(mesh.GetOwner());
            // The joints of a skinned mesh place it, not its own transform
            const SkinnedDraw* skinned = skins.Find(mesh);
            const glm::mat4 model =
                skinned == nullptr && transform != nullptr ? transform->GetModelMatrix() : glm::mat4(1.f);
            const WorldBox bounds = skinned != nullptr
                ? skinned->Bounds
                : WorldBox::FromMesh(model, mesh.GetBoundsCenter(), mesh.GetBoundsHalfSize());
            // Shadows show on the lit shaders, and on a shader of its own that reads the atlas
            if (material != nullptr &&
                (material->GetShader() == nullptr || material->GetShader()->HasUniform(SHADER_UNIFORM_SHADOW_ATLAS)))
            {
                mReceiverBounds.push_back(bounds);
            }

            const MeshConfigComponent* config = GetEnabledComponent<MeshConfigComponent>(mesh.GetOwner());
            if (config != nullptr && (config->BlendOptions.Enabled || !config->CastShadows))
            {
                continue;
            }
            CasterMesh caster;
            caster.Mesh = &mesh;
            caster.Material = material != nullptr ? material->GetMaterialData() : nullptr;
            caster.Joints = skinned != nullptr ? skinned->Joints : nullptr;
            caster.Model = model;
            caster.Bounds = bounds;
            mCasterMeshes.push_back(caster);
            mCasterBounds.push_back(bounds);
        }
    }

    std::array<BoundingSphere, MAX_SHADOW_CASCADES> ShadowRenderer::GetCascadeSpheres(
        const CameraComponent* camera, const ShadowSettings& settings
    ) const
    {
        std::array<BoundingSphere, MAX_SHADOW_CASCADES> spheres{};
        if (camera == nullptr)
        {
            spheres.fill({glm::vec3(0.f), NO_CAMERA_RADIUS});
            return spheres;
        }

        const glm::mat4 view = camera->GetViewMatrix();
        const glm::mat4& projection = camera->GetProjectionMatrix();
        const float nearClip = camera->GetNearClip();
        const float farClip = std::max(std::min(camera->GetFarClip(), settings.DirectionalDistance), nearClip + .01f);
        const DepthRange range = FitShadowDepthRange(view, mReceiverBounds, nearClip, farClip);
        // An orthographic view has pixels of the same size at every depth: even slices
        const float lambda =
            camera->GetProjection() == CameraProjection::Orthographic ? 0.f : settings.CascadeSplitLambda;
        const std::array<float, MAX_SHADOW_CASCADES> splits =
            ComputeCascadeSplits(range, settings.CascadeCount, lambda);

        float previous = range.Near;
        for (int cascade = 0; cascade < settings.CascadeCount; ++cascade)
        {
            spheres[cascade] = GetSliceSphere(view, projection, {previous, splits[cascade]});
            previous = splits[cascade];
        }
        return spheres;
    }

    void ShadowRenderer::DrawCasters(IShader* shader, const glm::mat4& lightSpace)
    {
        BaseRendererCommand* command = mPlatform->GetRendererCommand();
        const ViewFrustum frustum(lightSpace);
        shader->SetUniformMatrix4fv(SHADER_UNIFORM_LIGHT_SPACE, glm::value_ptr(lightSpace));

        for (const CasterMesh& caster : mCasterMeshes)
        {
            if (!frustum.Intersects(caster.Bounds))
            {
                continue;
            }
            shader->SetUniformMatrix4fv(SHADER_UNIFORM_MODEL, glm::value_ptr(caster.Model));
            if (caster.Joints != nullptr)
            {
                caster.Joints->BindLocation(JOINT_BLOCK_BINDING_POINT);
            }
            shader->SetUniform1i(SHADER_UNIFORM_SKINNED, caster.Joints != nullptr ? 1 : 0);

            // Alpha test: off unless the material turns it on (the previous mesh's must not stay)
            shader->SetUniform1f(SHADER_UNIFORM_SHADOW_ALPHA_CUTOFF, 0.f);
            if (caster.Material != nullptr)
            {
                caster.Material->ApplyShadowMaterial(shader);
            }

            caster.Mesh->GetVertexBuffer()->Bind();
            caster.Mesh->GetIndexBuffer()->Bind();
            command->DrawIndex(RenderMode::Triangles, static_cast<unsigned int>(caster.Mesh->GetIndexCount()));
            caster.Mesh->GetIndexBuffer()->UnBind();
            caster.Mesh->GetVertexBuffer()->UnBind();
        }
    }

    glm::mat4 ShadowRenderer::GetSpotMatrix(const ShadowCaster& caster)
    {
        const float fieldOfView = glm::clamp(caster.OuterConeAngle * 2.f, glm::radians(1.f), MAX_SPOT_FIELD_OF_VIEW);
        const float range = std::max(caster.Range, SHADOW_NEAR_PLANE * 2.f);
        const glm::mat4 view =
            glm::lookAt(caster.Position, caster.Position + caster.Direction, GetLightUp(caster.Direction));
        return glm::perspective(fieldOfView, 1.f, SHADOW_NEAR_PLANE, range) * view;
    }

    IFrameDepthBuffer* ShadowRenderer::GetAtlas(unsigned int requestedTileSize, int tileCount)
    {
        if (mAtlas != nullptr && mAtlasRequestedTileSize == requestedTileSize &&
            mAtlasColumns * mAtlasRows >= tileCount)
        {
            return mAtlas.get();
        }

        const AtlasGrid* grid =
            std::find_if(std::begin(ATLAS_GRIDS), std::end(ATLAS_GRIDS) - 1, [tileCount](const AtlasGrid& candidate) {
                return candidate.Columns * candidate.Rows >= tileCount;
            });
        if (mAtlas == nullptr && mAtlasRequestedTileSize == requestedTileSize &&
            mAtlasColumns * mAtlasRows <= grid->Columns * grid->Rows)
        {
            return nullptr; // It failed at this size or a smaller one: not again every frame
        }

        mAtlasRequestedTileSize = requestedTileSize;
        mAtlasColumns = grid->Columns;
        mAtlasRows = grid->Rows;
        mAtlasTileSize = std::min(
            requestedTileSize, MAX_ATLAS_SIDE / static_cast<unsigned int>(std::max(mAtlasColumns, mAtlasRows))
        );
        const unsigned int width = mAtlasTileSize * static_cast<unsigned int>(mAtlasColumns);
        const unsigned int height = mAtlasTileSize * static_cast<unsigned int>(mAtlasRows);
        mAtlas.reset(); // Its memory first: both may not fit together
        mAtlas.reset(mPlatform->GetFrameBufferManager()->CreateDepthFrameBuffer(width, height));
        if (mAtlas == nullptr && !mFailureLogged)
        {
            IP_ENGINE_ERROR("ShadowRenderer: failed to create the {}x{} shadow atlas", width, height);
            mFailureLogged = true;
        }
        return mAtlas.get();
    }

    IFrameDepthCubeBuffer* ShadowRenderer::GetPointMaps(unsigned int size, int mapCount)
    {
        const unsigned int cubeCount = static_cast<unsigned int>(mapCount);
        if (mPointMaps != nullptr && mPointMaps->GetViewPortSize().Width == size && mPointMaps->GetCubeCount() >= cubeCount)
        {
            return mPointMaps.get();
        }
        if (mPointMaps == nullptr && mPointMapSize == size && mPointCubeCount <= cubeCount)
        {
            return nullptr; // It failed at this size or a smaller one: not again every frame
        }

        mPointMapSize = size;
        mPointCubeCount = cubeCount;
        mPointMaps.reset(); // Its memory first: both may not fit together
        mPointMaps.reset(mPlatform->GetFrameBufferManager()->CreateDepthCubeFrameBuffer(size, cubeCount));
        if (mPointMaps == nullptr && !mFailureLogged)
        {
            IP_ENGINE_ERROR("ShadowRenderer: failed to create {} point shadow cubemaps of {}x{}", cubeCount, size, size);
            mFailureLogged = true;
        }
        return mPointMaps.get();
    }

    void ShadowRenderer::BindForShader(IShader* shader)
    {
        if (shader->HasUniform(SHADER_UNIFORM_SHADOW_ATLAS))
        {
            if (mAtlas != nullptr)
            {
                mAtlas->GetDepthAttachment()->SetTexture(SHADER_UNIFORM_SHADOW_ATLAS, SHADOW_ATLAS_TEXTURE_UNIT, shader);
            }
            else
            {
                shader->SetUniform1i(SHADER_UNIFORM_SHADOW_ATLAS, static_cast<int>(SHADOW_ATLAS_TEXTURE_UNIT));
            }
        }
        if (mAtlas != nullptr && shader->HasUniform(SHADER_UNIFORM_SHADOW_TEXEL_SIZE))
        {
            const ViewPortSize atlasSize = mAtlas->GetViewPortSize();
            shader->SetUniform2f(SHADER_UNIFORM_SHADOW_TEXEL_SIZE, 1.f / static_cast<float>(atlasSize.Width), 1.f / static_cast<float>(atlasSize.Height));
        }

        if (shader->HasUniform(SHADER_UNIFORM_POINT_SHADOW_MAPS))
        {
            if (mPointMaps != nullptr)
            {
                mPointMaps->GetDepthAttachment()->SetTexture(SHADER_UNIFORM_POINT_SHADOW_MAPS, POINT_SHADOW_TEXTURE_UNIT, shader);
            }
            else
            {
                shader->SetUniform1i(SHADER_UNIFORM_POINT_SHADOW_MAPS, static_cast<int>(POINT_SHADOW_TEXTURE_UNIT));
            }
        }
    }

    void ShadowRenderer::DropShadows(LightBlockData& lightBlock, bool atlasLights, bool pointLights)
    {
        if (atlasLights)
        {
            for (int index = 0; index < lightBlock.Counts.x; ++index)
            {
                lightBlock.Directional[index].Shadow.x = NO_SHADOW_SLOT;
            }
            for (int index = 0; index < lightBlock.Counts.z; ++index)
            {
                lightBlock.Spot[index].Shadow.x = NO_SHADOW_SLOT;
            }
            lightBlock.Counts.w = 0;
        }
        if (pointLights)
        {
            for (int index = 0; index < lightBlock.Counts.y; ++index)
            {
                lightBlock.Point[index].Shadow.x = NO_SHADOW_SLOT;
            }
        }
    }
}
