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
    // The atlas is a grid of tiles, one per slot: the first of these with room for the maps. ShadowSettings::AtlasSize is
    // the side of the first one. The widest is within the 16384 texels Opengl 4.1 guarantees at the largest AtlasSize.
    struct AtlasGrid
    {
        int Columns;
        int Rows;
    };
    static constexpr AtlasGrid ATLAS_GRIDS[] = {{2, 2}, {4, 2}, {4, 3}};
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

    // An up vector that isn't parallel to direction.
    static glm::vec3 GetUpFor(const glm::vec3& direction)
    {
        return glm::abs(direction.y) > .99f ? glm::vec3(0.f, 0.f, 1.f) : glm::vec3(0.f, 1.f, 0.f);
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
        return true;
    }

    void ShadowRenderer::Render(const ShadowCasterList& casters, LightBlockData& lightBlock, ECS::ComponentView<MeshComponent>& meshes, const CameraComponent* camera, const ShadowSettings& settings, const ViewPortOptions& viewport)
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

        CollectCasterMeshes(meshes);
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

        const unsigned int tileSize = settings.AtlasSize / static_cast<unsigned int>(ATLAS_GRIDS[0].Columns);
        IFrameDepthBuffer* atlas = mDepthShader != nullptr && mPointDepthShader != nullptr ? GetAtlas(tileSize, casters.MapCount) : nullptr;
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

        for (int index = 0; index < casters.MapCount; ++index)
        {
            const ShadowCaster& caster = casters.Maps[index];
            const int column = caster.Slot % mAtlasColumns;
            const int row = caster.Slot / mAtlasColumns;
            const bool isSpot = caster.Type == ShadowCasterType::Spot;

            const glm::mat4 lightSpace = isSpot ? GetSpotMatrix(caster) : GetDirectionalMatrix(caster, camera, settings, tileSize);
            lightBlock.ShadowMatrices[caster.Slot] = lightSpace;
            lightBlock.ShadowTiles[caster.Slot] = glm::vec4(glm::vec2(column, row) * tileScale, tileScale);

            // A spot stores its distance divided by its range like a point light: the perspective depth is too
            // non-linear for a constant bias (0.005 of it is meters away from the light)
            IShader* shader = isSpot ? mPointDepthShader : mDepthShader;
            shader->Use();
            if (isSpot)
            {
                shader->SetUniform3f(SHADER_UNIFORM_LIGHT_POSITION, caster.Position.x, caster.Position.y, caster.Position.z);
                shader->SetUniform1f(SHADER_UNIFORM_FAR_PLANE, std::max(caster.Range, SHADOW_NEAR_PLANE * 2.f));
            }

            command->SetViewport(column * tileSize, row * tileSize, tileSize, tileSize);
            DrawCasters(shader, lightSpace);
        }
        lightBlock.Counts.w = casters.MapCount;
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

    void ShadowRenderer::CollectCasterMeshes(ECS::ComponentView<MeshComponent>& meshes)
    {
        mCasterMeshes.clear();
        for (MeshComponent& mesh : meshes)
        {
            const MeshConfigComponent* config = GetEnabledComponent<MeshConfigComponent>(mesh.GetOwner());
            if (config != nullptr && (config->BlendOptions.Enabled || !config->CastShadows))
            {
                continue;
            }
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
            CasterMesh caster;
            caster.Mesh = &mesh;
            caster.Material = material != nullptr ? material->GetMaterialData() : nullptr;
            caster.Model = transform != nullptr ? transform->GetModelMatrix() : glm::mat4(1.f);
            caster.Bounds = WorldBox::FromMesh(caster.Model, mesh.GetBoundsCenter(), mesh.GetBoundsHalfSize());
            mCasterMeshes.push_back(caster);
        }
    }

    void ShadowRenderer::DrawCasters(IShader* shader, const glm::mat4& lightSpace)
    {
        BaseRendererCommand* command = mPlatform->GetRendererCommand();
        const LightFrustum frustum(lightSpace);
        shader->SetUniformMatrix4fv(SHADER_UNIFORM_LIGHT_SPACE, glm::value_ptr(lightSpace));

        for (const CasterMesh& caster : mCasterMeshes)
        {
            if (!frustum.Intersects(caster.Bounds))
            {
                continue;
            }
            shader->SetUniformMatrix4fv(SHADER_UNIFORM_MODEL, glm::value_ptr(caster.Model));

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

    glm::mat4 ShadowRenderer::GetDirectionalMatrix(const ShadowCaster& caster, const CameraComponent* camera, const ShadowSettings& settings, unsigned int tileSize)
    {
        const float distance = settings.DirectionalDistance;
        const glm::vec3 direction = caster.Direction;
        const glm::vec3 up = GetUpFor(direction);

        // Center on the camera, snapped to whole texels in the light's view so the shadow edges stay still
        glm::vec3 center = camera != nullptr ? camera->GetPosition() : glm::vec3(0.f);
        const glm::mat4 lightRotation = glm::lookAt(glm::vec3(0.f), direction, up);
        const float texelSize = distance / static_cast<float>(std::max(tileSize, 1u));
        glm::vec4 lightCenter = lightRotation * glm::vec4(center, 1.f);
        lightCenter.x = glm::floor(lightCenter.x / texelSize) * texelSize;
        lightCenter.y = glm::floor(lightCenter.y / texelSize) * texelSize;
        center = glm::vec3(glm::inverse(lightRotation) * lightCenter);

        const float halfSize = distance * .5f;
        const glm::mat4 view = glm::lookAt(center - direction * distance, center, up);
        const glm::mat4 projection = glm::ortho(-halfSize, halfSize, -halfSize, halfSize, 0.f, distance * 2.f);
        return projection * view;
    }

    glm::mat4 ShadowRenderer::GetSpotMatrix(const ShadowCaster& caster)
    {
        const float fieldOfView = glm::clamp(caster.OuterConeAngle * 2.f, glm::radians(1.f), MAX_SPOT_FIELD_OF_VIEW);
        const float range = std::max(caster.Range, SHADOW_NEAR_PLANE * 2.f);
        const glm::mat4 view = glm::lookAt(caster.Position, caster.Position + caster.Direction, GetUpFor(caster.Direction));
        return glm::perspective(fieldOfView, 1.f, SHADOW_NEAR_PLANE, range) * view;
    }

    IFrameDepthBuffer* ShadowRenderer::GetAtlas(unsigned int tileSize, int mapCount)
    {
        if (mAtlas != nullptr && mAtlasTileSize == tileSize && mAtlasColumns * mAtlasRows >= mapCount)
        {
            return mAtlas.get();
        }

        const AtlasGrid* grid = std::find_if(std::begin(ATLAS_GRIDS), std::end(ATLAS_GRIDS) - 1, [mapCount](const AtlasGrid& candidate) { return candidate.Columns * candidate.Rows >= mapCount; });
        if (mAtlas == nullptr && mAtlasTileSize == tileSize && mAtlasColumns * mAtlasRows <= grid->Columns * grid->Rows)
        {
            return nullptr; // It failed at this size or a smaller one: not again every frame
        }

        mAtlasTileSize = tileSize;
        mAtlasColumns = grid->Columns;
        mAtlasRows = grid->Rows;
        const unsigned int width = tileSize * static_cast<unsigned int>(mAtlasColumns);
        const unsigned int height = tileSize * static_cast<unsigned int>(mAtlasRows);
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
