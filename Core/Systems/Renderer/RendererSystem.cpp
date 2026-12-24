#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/Environment/BrdfLut.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/ShaderUniforms.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/MeshData.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <ECS/ComponentManager.hpp>
#include <Application/GlobalMemoryManager.hpp>
#include <Logger/Logger.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace CoreEngine
{
    // View position without a camera, matching the shaders' default uViewPosition.
    static const glm::vec3 DEFAULT_VIEW_POSITION = glm::vec3(0.f, 0.f, 1.f);
    // The skybox cube: 12 triangles
    static constexpr unsigned int SKYBOX_INDEX_COUNT = 36;
    // Faces of the skybox the irradiance is projected from: nine coefficients need no more
    static constexpr unsigned int IRRADIANCE_FACE_SIZE = 64;
    static constexpr unsigned int BRDF_LUT_SIZE = 64;
    static constexpr unsigned int BRDF_LUT_SAMPLE_COUNT = 256;

    // The entity's T when it has one and it is enabled, else null.
    template <typename T>
    static const T* GetEnabledComponent(ECS::EntityID entityID)
    {
        const T* component = ECS::ComponentManager::GetInstance().GetComponentByEntityID<T>(entityID);
        return component != nullptr && component->IsEnabled() ? component : nullptr;
    }

    RendererSystem::RendererSystem(IRendererPlatform* platform)
        : ISystem(ECS::ESystemPriority::Last)
        , mPlatform(platform)
    {
        CORE_ASSERT(mPlatform != nullptr && "The RendererSystem needs a platform!");
    }

    RendererSystem::~RendererSystem() = default;

    void RendererSystem::Config(RendererConfiguration configuration)
    {
        mConfiguration = configuration;
        mPlatform->ApplyConfiguration(mConfiguration);
        IP_ENGINE_TRACE("RendererSystem configured");
    }

    void RendererSystem::OnUpdate(float deltaTime)
    {
        ECS::ComponentManager& components = ECS::ComponentManager::GetInstance();
        ECS::ComponentView<MeshComponent> meshes = components.GetEnabledComponents<MeshComponent>();
        mDrawnMeshCount = 0;
        mCulledMeshCount = 0;
        const SkyboxComponent* skybox = SkyboxComponent::GetSceneSkybox();
        // Every frame starts cleared with the configured ClearBufferColor, even when there is nothing to draw.
        if ((meshes.Empty() && skybox == nullptr) || !CreateDefaultResources())
        {
            GetRendererCommand()->ClearBuffers(ClearBufferMasks::Color | ClearBufferMasks::Depth);
            return;
        }

        // The platform holds the renderer's states (Config) between draws: a MeshConfigComponent only affects
        // the draw of its own mesh (DrawMesh restores the renderer's states right after it).

        DrawState state;
        // No material in the scene: skip the per-mesh MeshMaterialComponent lookup.
        state.HasMaterials = !components.GetEnabledComponents<MeshMaterialComponent>().Empty();
        // The main camera, with its aspect ratio following the viewport unless it opted out.
        state.Camera = CameraManager::GetInstance().GetMainCamera();
        if (state.Camera != nullptr && state.Camera->IsAspectRatioFromViewport())
        {
            state.Camera->SetViewportSize(mConfiguration.ViewPortOptions.Width, mConfiguration.ViewPortOptions.Height);
        }
        // Before the shadow maps, which draw the skinned meshes too
        mSkins.BindIdentity(*GetResourceManager());
        mSkins.Update(meshes, *GetResourceManager());
        UpdateEnvironment(skybox);
        UpdateSoftShadowStrategy(LightManager::GetInstance().GetShadowSettings());
        UploadLights(meshes, state.Camera);
        mFrameUniformShaders.clear();

        // Bound after the shadow maps were drawn, which leaves the window's framebuffer bound
        IFrameMultisampleBuffer* sceneTarget = GetSceneTarget();
        if (sceneTarget != nullptr)
        {
            sceneTarget->Bind();
        }
        state.IsMultisampled = sceneTarget != nullptr;
        GetRendererCommand()->ClearBuffers(ClearBufferMasks::Color | ClearBufferMasks::Depth);

        // The sky first, behind everything drawn after it
        if (skybox != nullptr)
        {
            DrawSkybox(*skybox, state);
        }

        // Group 1: the opaque meshes, drawn right away. The transparent ones (at most one per MeshConfigComponent)
        // are put aside with their distance to the camera.
        TransparentDraw* transparentDraws = AllocateTransparentDraws(components.GetComponentCount<MeshConfigComponent>());
        size_t transparentCount = 0;
        // Without a camera the shaders get identity matrices, so the view is the clip cube itself
        const ViewFrustum view(
            state.Camera != nullptr
                ? state.Camera->GetProjectionMatrix() * state.Camera->GetViewMatrix()
                : glm::mat4(1.f)
        );
        for (MeshComponent& mesh : meshes)
        {
            if (IsOutsideView(mesh, view, state))
            {
                ++mCulledMeshCount;
                continue;
            }
            const MeshConfigComponent* config = GetEnabledComponent<MeshConfigComponent>(mesh.GetOwner());
            if (config != nullptr && config->BlendOptions.Enabled && transparentDraws != nullptr)
            {
                transparentDraws[transparentCount++] = {&mesh, config, GetSortDistance(mesh, state.Camera)};
                continue;
            }
            DrawMesh(mesh, config, state);
        }

        // Group 2: the transparent meshes by their config's RenderOrder, then from the farthest to the nearest, so
        // each one blends over what is behind it.
        std::sort(transparentDraws, transparentDraws + transparentCount, [](const TransparentDraw& first, const TransparentDraw& second) {
            if (first.Config->RenderOrder != second.Config->RenderOrder)
            {
                return first.Config->RenderOrder < second.Config->RenderOrder;
            }
            return first.Distance > second.Distance;
        });
        for (size_t index = 0; index < transparentCount; ++index)
        {
            DrawMesh(*transparentDraws[index].Mesh, transparentDraws[index].Config, state);
        }

        if (state.BoundShader != nullptr)
        {
            state.BoundShader->Unuse();
        }
        if (sceneTarget != nullptr)
        {
            sceneTarget->Resolve();
        }
    }

    IFrameMultisampleBuffer* RendererSystem::GetSceneTarget()
    {
        const ViewPortOptions& viewport = mConfiguration.ViewPortOptions;
        const unsigned int width = viewport.X + viewport.Width;
        const unsigned int height = viewport.Y + viewport.Height;
        const unsigned int samples = mConfiguration.SampleCount;
        if (width == mSceneTargetWidth && height == mSceneTargetHeight && samples == mSceneTargetSamples)
        {
            return mSceneTarget.get();
        }
        mSceneTargetWidth = width;
        mSceneTargetHeight = height;
        mSceneTargetSamples = samples;

        mSceneTarget.reset(); // Its memory first: both may not fit together
        BaseFrameBufferManager* manager = mPlatform->GetFrameBufferManager();
        if (samples <= 1 || width == 0 || height == 0 || manager == nullptr)
        {
            return nullptr;
        }
        mSceneTarget.reset(manager->CreateMultisampleFrameBuffer(width, height, samples));
        if (mSceneTarget == nullptr)
        {
            IP_ENGINE_WARN("RendererSystem: no multisample framebuffer, the scene is drawn without MSAA");
        }
        return mSceneTarget.get();
    }

    void RendererSystem::DrawMesh(MeshComponent& mesh, const MeshConfigComponent* config, DrawState& state)
    {
        if (mesh.IsDirty())
        {
            mesh.UploadToGPU(GetResourceManager());
        }
        if (!mesh.IsUploaded())
        {
            return;
        }
        ++mDrawnMeshCount;

        // No (or a disabled) MeshMaterialComponent: the vertex color shader, no material.
        // Otherwise its shader (the shared lit shader of its MaterialData when it has none) with its MaterialData.
        const MeshMaterialComponent* material = state.HasMaterials ? GetEnabledComponent<MeshMaterialComponent>(mesh.GetOwner()) : nullptr;

        IShader* shader = mVertexColorShader;
        if (material != nullptr)
        {
            shader =
                material->GetShader() != nullptr ? material->GetShader() : mLitShaders.Get(material->GetMaterialData());
        }
        BindShader(shader, state);
        // Every mesh may have its own material, even with the same shader
        if (material != nullptr && material->GetMaterialData() != nullptr)
        {
            material->GetMaterialData()->ApplyMaterial(shader);
        }
        const SkinnedDraw* skinned = mSkins.Find(mesh);
        if (skinned != nullptr)
        {
            skinned->Joints->BindLocation(JOINT_BLOCK_BINDING_POINT);
        }
        // Set for every mesh: the shader keeps the previous mesh's flag otherwise
        if (state.BoundHasSkinned)
        {
            shader->SetUniform1i(SHADER_UNIFORM_SKINNED, skinned != nullptr ? 1 : 0);
        }
        ApplyTransform(mesh, skinned != nullptr, state);

        // No config: the renderer's states, with or without one the front face of a mirrored mesh is turned around.
        CullFaceOptions cullFaceOptions = config != nullptr ? config->CullFaceOptions : mConfiguration.CullFaceOptions;
        const bool isMirrored = cullFaceOptions.Enabled && (skinned != nullptr ? skinned->Mirrored : IsMirrored(mesh));
        if (isMirrored)
        {
            // The model matrix (or the skeleton) turns the winding around: what was the front must stay the front
            cullFaceOptions.CullFaceDirection = cullFaceOptions.CullFaceDirection == CullFaceDirection::ClockWise
                ? CullFaceDirection::CounterClockWise
                : CullFaceDirection::ClockWise;
        }

        const bool hasOwnStates = config != nullptr || isMirrored;
        if (hasOwnStates)
        {
            DepthOptions depthOptions = config != nullptr ? config->DepthOptions : mConfiguration.DepthOptions;
            // A blending mesh tests depth but doesn't write it, so the transparent meshes behind it (drawn before)
            // aren't hidden by it.
            if (config != nullptr && config->BlendOptions.Enabled)
            {
                depthOptions.Operation = DepthOperation::ReadOnly;
            }
            mPlatform->ApplyRenderStates(
                depthOptions,
                config != nullptr ? config->StencilOptions : mConfiguration.StencilOptions,
                config != nullptr ? config->BlendOptions : mConfiguration.BlendOptions,
                cullFaceOptions
            );
        }

        // A cutout's edge: the alpha its shader outputs covers samples. A blending mesh uses that alpha to blend instead.
        const bool alphaToCoverage = state.IsMultisampled && state.BoundHasAlphaToCoverage && material != nullptr &&
            material->GetMaterialData() != nullptr && material->GetMaterialData()->HasAlphaTest() &&
            !(config != nullptr ? config->BlendOptions : mConfiguration.BlendOptions).Enabled;
        if (state.BoundHasAlphaToCoverage)
        {
            shader->SetUniform1i(SHADER_UNIFORM_ALPHA_TO_COVERAGE, alphaToCoverage ? 1 : 0);
        }
        if (alphaToCoverage)
        {
            GetRendererCommand()->SetAlphaToCoverage(true);
        }

        mesh.GetVertexBuffer()->Bind();
        mesh.GetIndexBuffer()->Bind();
        GetRendererCommand()->DrawIndex(RenderMode::Triangles, static_cast<unsigned int>(mesh.GetIndexCount()));
        mesh.GetIndexBuffer()->UnBind();
        mesh.GetVertexBuffer()->UnBind();

        if (alphaToCoverage)
        {
            GetRendererCommand()->SetAlphaToCoverage(false);
        }
        if (hasOwnStates)
        {
            ApplyDefaultRenderStates(); // Only this draw uses these states
        }
    }

    void RendererSystem::DrawSkybox(const SkyboxComponent& skybox, DrawState& state)
    {
        if (mSkyboxShader == nullptr || mSkyboxVertexBuffer == nullptr || mSkyboxIndexBuffer == nullptr)
        {
            return;
        }

        BindShader(mSkyboxShader, state); // View/Projection of the main camera
        // An orthographic camera looks along parallel lines, which all meet a sky infinitely far away at one point:
        // the sky alone is drawn as seen through the camera's field of view.
        if (state.Camera != nullptr && state.Camera->GetProjection() == CameraProjection::Orthographic)
        {
            // The sky's cube is 1 to sqrt(3) from the camera
            const glm::mat4 projection =
                glm::perspective(state.Camera->GetFovY(), state.Camera->GetAspectRatio(), 0.1f, 10.f);
            mSkyboxShader->SetUniformMatrix4fv(SHADER_UNIFORM_PROJECTION, glm::value_ptr(projection));
        }
        skybox.CubeMap->SetCubeMap(SHADER_UNIFORM_SKYBOX, SKYBOX_TEXTURE_UNIT, mSkyboxShader);
        if (mSkyboxShader->HasUniform(SHADER_UNIFORM_SKYBOX_LINEAR))
        {
            mSkyboxShader->SetUniform1i(SHADER_UNIFORM_SKYBOX_LINEAR, skybox.CubeMap->IsLinear() ? 1 : 0);
        }

        // Seen from inside: no culling; no depth, so the scene covers it
        mPlatform->ApplyRenderStates(DepthOptions{}, StencilOptions{}, BlendOptions{}, CullFaceOptions{});
        mSkyboxVertexBuffer->Bind();
        mSkyboxIndexBuffer->Bind();
        GetRendererCommand()->DrawIndex(RenderMode::Triangles, SKYBOX_INDEX_COUNT);
        mSkyboxIndexBuffer->UnBind();
        mSkyboxVertexBuffer->UnBind();
        ApplyDefaultRenderStates();
    }

    void RendererSystem::BindShader(IShader* shader, DrawState& state)
    {
        if (shader == state.BoundShader)
        {
            return;
        }

        shader->Use();
        state.BoundShader = shader;
        state.BoundHasModel = shader->HasUniform(SHADER_UNIFORM_MODEL);
        state.BoundHasNormalMatrix = shader->HasUniform(SHADER_UNIFORM_NORMAL_MATRIX);
        state.BoundHasAlphaToCoverage = shader->HasUniform(SHADER_UNIFORM_ALPHA_TO_COVERAGE);
        state.BoundHasSkinned = shader->HasUniform(SHADER_UNIFORM_SKINNED);

        // A program keeps its uniforms: the camera and the LightBlock binding are set once per frame per shader.
        if (std::find(mFrameUniformShaders.begin(), mFrameUniformShaders.end(), shader) == mFrameUniformShaders.end())
        {
            ApplyCamera(shader, state.Camera);
            ApplyToneMapping(shader, state.Camera);
            ApplyLightBlock(shader);
            if (shader->HasUniformBlock(SHADER_UNIFORM_JOINT_BLOCK))
            {
                shader->SetUniformBuffer(SHADER_UNIFORM_JOINT_BLOCK, JOINT_BLOCK_BINDING_POINT);
            }
            ApplyShadows(shader);
            ApplyEnvironment(shader);
            mFrameUniformShaders.push_back(shader);
        }
    }

    void RendererSystem::UpdateEnvironment(const SkyboxComponent* skybox)
    {
        mEnvironment = nullptr;
        const EnvironmentSettings& settings = LightManager::GetInstance().GetEnvironmentSettings();
        mEnvironmentIntensity = std::max(settings.Intensity, 0.f);
        if (!settings.Enabled || skybox == nullptr)
        {
            return;
        }

        const auto [entry, isNew] = mEnvironments.try_emplace(skybox->CubeMap->GetSerial());
        Environment& environment = entry->second;
        if (isNew)
        {
            CubeMapHdrFaces faces;
            if (skybox->CubeMap->ReadFaces(IRRADIANCE_FACE_SIZE, faces))
            {
                environment.Irradiance = ProjectIrradiance(faces);
                environment.Prefiltered = GetResourceManager()->CreatePrefilteredCubeMap(*skybox->CubeMap);
            }
            if (mBrdfLut == nullptr)
            {
                const std::vector<float> lut = CreateBrdfLut(BRDF_LUT_SIZE, BRDF_LUT_SAMPLE_COUNT);
                mBrdfLut = GetResourceManager()->CreateFloatTexture(BRDF_LUT_SIZE, BRDF_LUT_SIZE, lut.data());
            }
            if (environment.Prefiltered == nullptr || mBrdfLut == nullptr)
            {
                IP_ENGINE_WARN("RendererSystem: the skybox gives no light, the PBR materials keep the ambient");
            }
        }
        if (environment.Prefiltered != nullptr && mBrdfLut != nullptr)
        {
            mEnvironment = &environment;
        }
    }

    void RendererSystem::ApplyEnvironment(IShader* shader)
    {
        if (!shader->HasUniform(SHADER_UNIFORM_ENVIRONMENT))
        {
            return;
        }

        // The samplers always have their own units: two types of sampler on one unit make every draw fail
        shader->SetUniform1i(SHADER_UNIFORM_PREFILTERED_MAP, static_cast<int>(PREFILTERED_TEXTURE_UNIT));
        shader->SetUniform1i(SHADER_UNIFORM_BRDF_LUT, static_cast<int>(BRDF_LUT_TEXTURE_UNIT));
        shader->SetUniform1i(SHADER_UNIFORM_ENVIRONMENT, mEnvironment != nullptr ? 1 : 0);
        if (mEnvironment == nullptr)
        {
            return;
        }

        shader->SetUniform1f(SHADER_UNIFORM_ENVIRONMENT_INTENSITY, mEnvironmentIntensity);
        shader->SetUniform1f(SHADER_UNIFORM_PREFILTERED_MAX_LEVEL, static_cast<float>(PREFILTERED_LEVEL_COUNT - 1));
        for (size_t index = 0; index < mEnvironment->Irradiance.size(); ++index)
        {
            const glm::vec3& term = mEnvironment->Irradiance[index];
            const std::string name = std::string(SHADER_UNIFORM_IRRADIANCE) + "[" + std::to_string(index) + "]";
            shader->SetUniform3f(name, term.x, term.y, term.z);
        }
        mEnvironment->Prefiltered->SetCubeMap(SHADER_UNIFORM_PREFILTERED_MAP, PREFILTERED_TEXTURE_UNIT, shader);
        mBrdfLut->SetTexture(SHADER_UNIFORM_BRDF_LUT, BRDF_LUT_TEXTURE_UNIT, shader);
    }

    void RendererSystem::ApplyCamera(IShader* shader, const CameraComponent* camera)
    {
        // Without a camera: identity, as if the positions were already in clip space.
        static const glm::mat4 IDENTITY = glm::mat4(1.f);
        const glm::mat4 view = camera != nullptr ? camera->GetViewMatrix() : IDENTITY;
        const glm::mat4& projection = camera != nullptr ? camera->GetProjectionMatrix() : IDENTITY;
        const glm::vec3 viewPosition = camera != nullptr ? camera->GetPosition() : DEFAULT_VIEW_POSITION;

        // Only the uniforms the shader declares, so a custom shader without them doesn't log every frame.
        if (shader->HasUniform(SHADER_UNIFORM_VIEW))
        {
            shader->SetUniformMatrix4fv(SHADER_UNIFORM_VIEW, glm::value_ptr(view));
        }
        if (shader->HasUniform(SHADER_UNIFORM_PROJECTION))
        {
            shader->SetUniformMatrix4fv(SHADER_UNIFORM_PROJECTION, glm::value_ptr(projection));
        }
        if (shader->HasUniform(SHADER_UNIFORM_VIEW_POSITION))
        {
            shader->SetUniform3f(SHADER_UNIFORM_VIEW_POSITION, viewPosition.x, viewPosition.y, viewPosition.z);
        }
        if (shader->HasUniform(SHADER_UNIFORM_VIEW_DIRECTION))
        {
            // The third row of the view matrix is the camera's back axis in world space.
            const bool isOrthographic = camera != nullptr && camera->GetProjection() == CameraProjection::Orthographic;
            const glm::vec3 toViewer = isOrthographic ? glm::vec3(view[0][2], view[1][2], view[2][2]) : glm::vec3(0.f);
            shader->SetUniform3f(SHADER_UNIFORM_VIEW_DIRECTION, toViewer.x, toViewer.y, toViewer.z);
        }
    }

    void RendererSystem::ApplyToneMapping(IShader* shader, const CameraComponent* camera)
    {
        if (shader->HasUniform(SHADER_UNIFORM_EXPOSURE))
        {
            shader->SetUniform1f(SHADER_UNIFORM_EXPOSURE, camera != nullptr ? glm::exp2(camera->GetExposure()) : 1.f);
        }
        if (shader->HasUniform(SHADER_UNIFORM_TONE_MAPPING))
        {
            shader->SetUniform1i(SHADER_UNIFORM_TONE_MAPPING, static_cast<int>(LightManager::GetInstance().GetToneMapping()));
        }
    }

    void RendererSystem::ApplyTransform(const MeshComponent& mesh, bool isSkinned, const DrawState& state)
    {
        if (!state.BoundHasModel && !state.BoundHasNormalMatrix)
        {
            return;
        }

        // Set for every mesh: the shader keeps the previous mesh's matrices otherwise.
        static const glm::mat4 IDENTITY_MODEL = glm::mat4(1.f);
        static const glm::mat3 IDENTITY_NORMAL = glm::mat3(1.f);
        const TransformComponent* transform =
            isSkinned ? nullptr : GetEnabledComponent<TransformComponent>(mesh.GetOwner());

        if (state.BoundHasModel)
        {
            const glm::mat4& model = transform != nullptr ? transform->GetModelMatrix() : IDENTITY_MODEL;
            state.BoundShader->SetUniformMatrix4fv(SHADER_UNIFORM_MODEL, glm::value_ptr(model));
        }
        if (state.BoundHasNormalMatrix)
        {
            const glm::mat3& normalMatrix = transform != nullptr ? transform->GetNormalMatrix() : IDENTITY_NORMAL;
            state.BoundShader->SetUniformMatrix3fv(SHADER_UNIFORM_NORMAL_MATRIX, glm::value_ptr(normalMatrix));
        }
    }

    RendererSystem::TransparentDraw* RendererSystem::AllocateTransparentDraws(size_t count)
    {
        if (count == 0)
        {
            return nullptr;
        }

        // Rebuilt every frame: per-frame memory, released by the Application at the start of the next frame.
        GlobalMemoryManager* globalMemoryManager = GlobalMemoryManager::GetInstance();
        if (globalMemoryManager->IsInitialized())
        {
            void* memory = globalMemoryManager->GetMemoryManager()->AllocateOnPerframe(sizeof(TransparentDraw) * count, alignof(TransparentDraw));
            if (memory != nullptr)
            {
                return static_cast<TransparentDraw*>(memory);
            }
        }

        mTransparentFallback.resize(count);
        return mTransparentFallback.data();
    }

    float RendererSystem::GetSortDistance(const MeshComponent& mesh, const CameraComponent* camera) const
    {
        glm::vec3 center = mesh.GetBoundsCenter();
        if (const SkinnedDraw* skinned = mSkins.Find(mesh))
        {
            center = skinned->Bounds.Center;
        }
        else if (const TransformComponent* transform = GetEnabledComponent<TransformComponent>(mesh.GetOwner()))
        {
            center = glm::vec3(transform->GetModelMatrix() * glm::vec4(center, 1.f));
        }
        // Along the parallel view lines of an orthographic camera only the depth says what is in front.
        if (camera != nullptr && camera->GetProjection() == CameraProjection::Orthographic)
        {
            return -(camera->GetViewMatrix() * glm::vec4(center, 1.f)).z;
        }
        const glm::vec3 offset = center - (camera != nullptr ? camera->GetPosition() : DEFAULT_VIEW_POSITION);
        return glm::dot(offset, offset);
    }

    bool RendererSystem::IsOutsideView(const MeshComponent& mesh, const ViewFrustum& view, const DrawState& state) const
    {
        // A shader of its own may put the vertices anywhere: only the built-in ones are known to follow the bounds
        if (state.HasMaterials)
        {
            const MeshMaterialComponent* material = GetEnabledComponent<MeshMaterialComponent>(mesh.GetOwner());
            if (material != nullptr && material->GetShader() != nullptr)
            {
                return false;
            }
        }

        if (const SkinnedDraw* skinned = mSkins.Find(mesh))
        {
            return !view.Intersects(skinned->Bounds);
        }
        const TransformComponent* transform = GetEnabledComponent<TransformComponent>(mesh.GetOwner());
        const glm::mat4 model = transform != nullptr ? transform->GetModelMatrix() : glm::mat4(1.f);
        return !view.Intersects(WorldBox::FromMesh(model, mesh.GetBoundsCenter(), mesh.GetBoundsHalfSize()));
    }

    bool RendererSystem::IsMirrored(const MeshComponent& mesh)
    {
        const TransformComponent* transform = GetEnabledComponent<TransformComponent>(mesh.GetOwner());
        return transform != nullptr && glm::determinant(glm::mat3(transform->GetModelMatrix())) < 0.f;
    }

    void RendererSystem::ApplyLightBlock(IShader* shader)
    {
        // Only a shader that declares the block, so a custom shader without it doesn't log every frame.
        if (mLightBuffer != nullptr && shader->HasUniformBlock(SHADER_UNIFORM_LIGHT_BLOCK))
        {
            shader->SetUniformBuffer(SHADER_UNIFORM_LIGHT_BLOCK, LIGHT_BLOCK_BINDING_POINT);
        }
    }

    void RendererSystem::UploadLights(ECS::ComponentView<MeshComponent>& meshes, const CameraComponent* camera)
    {
        if (mLightBuffer == nullptr)
        {
            return;
        }

        LightManager& lightManager = LightManager::GetInstance();
        lightManager.BuildLightBlock(mLightBlock, mShadowCasters);
        if (mShadowRenderer != nullptr)
        {
            mShadowRenderer->Render(
                mShadowCasters,
                mLightBlock,
                meshes,
                mSkins,
                camera,
                lightManager.GetShadowSettings(),
                mConfiguration.ViewPortOptions
            );
            ApplyDefaultRenderStates();
        }
        else
        {
            // No shadow pass: every light is lit without a shadow
            for (int index = 0; index < mLightBlock.Counts.x; ++index)
            {
                mLightBlock.Directional[index].Shadow.x = NO_SHADOW_SLOT;
            }
            for (int index = 0; index < mLightBlock.Counts.y; ++index)
            {
                mLightBlock.Point[index].Shadow.x = NO_SHADOW_SLOT;
            }
            for (int index = 0; index < mLightBlock.Counts.z; ++index)
            {
                mLightBlock.Spot[index].Shadow.x = NO_SHADOW_SLOT;
            }
            mLightBlock.Counts.w = 0;
        }
        mLightBuffer->SetData(&mLightBlock, sizeof(LightBlockData), UniformBufferRenderMode::Dynamic);
        mLightBuffer->BindLocation(LIGHT_BLOCK_BINDING_POINT);
    }

    void RendererSystem::ApplyShadows(IShader* shader)
    {
        if (mShadowRenderer != nullptr)
        {
            mShadowRenderer->BindForShader(shader);
        }
        if (mSoftShadowStrategy != nullptr && (shader == mLitShaders.Phong || shader == mLitShaders.Pbr))
        {
            mSoftShadowStrategy->ApplyUniforms(shader);
        }
    }

    void RendererSystem::SetSoftShadowStrategy(Unique<ISoftShadowStrategy> strategy)
    {
        mCustomShadowStrategy = std::move(strategy);
        mUsingCustomShadowStrategy = mCustomShadowStrategy != nullptr;
        if (!mUsingCustomShadowStrategy)
        {
            mSoftShadowStrategy.reset(); // Back to the settings' strategy on the next frame
        }
    }

    void RendererSystem::UpdateSoftShadowStrategy(const ShadowSettings& settings)
    {
        if (mCustomShadowStrategy != nullptr)
        {
            // A strategy of SetSoftShadowStrategy: compiled once, then kept until another one is given
            if (const LitShaders shaders = CreateLitShaders(*mCustomShadowStrategy); shaders.AreCompiled())
            {
                mLitShaders = shaders;
                mSoftShadowStrategy = std::move(mCustomShadowStrategy);
            }
            else
            {
                IP_ENGINE_ERROR(
                    "RendererSystem: the lit shaders don't compile with the given shadow strategy, it is ignored"
                );
                mCustomShadowStrategy.reset();
                mUsingCustomShadowStrategy = false;
                mSoftShadowStrategy.reset();
            }
        }

        if (!mUsingCustomShadowStrategy && (mSoftShadowStrategy == nullptr || settings.SoftShadow != mSoftShadowSpec))
        {
            // Not retried every frame when it fails: the current shader stays until the setting changes again
            mSoftShadowSpec = settings.SoftShadow;
            Unique<ISoftShadowStrategy> strategy = mPlatform->CreateSoftShadowStrategy(settings.SoftShadow);
            const size_t specIndex = static_cast<size_t>(settings.SoftShadow);
            if (strategy != nullptr && specIndex < std::size(mLitShadersPerSpec))
            {
                LitShaders& shaders = mLitShadersPerSpec[specIndex];
                if (!shaders.AreCompiled())
                {
                    shaders = CreateLitShaders(*strategy);
                }
                if (shaders.AreCompiled())
                {
                    mLitShaders = shaders;
                    mSoftShadowStrategy = std::move(strategy);
                }
            }
        }

        if (mSoftShadowStrategy != nullptr)
        {
            mSoftShadowStrategy->Configure(settings);
        }
    }

    IShader* RendererSystem::LitShaders::Get(const IMaterialData* materialData) const
    {
        const bool isPbr = materialData != nullptr && materialData->GetDefaultShaderType() == DefaultShaderType::Pbr;
        return isPbr ? Pbr : Phong;
    }

    RendererSystem::LitShaders RendererSystem::CreateLitShaders(const ISoftShadowStrategy& strategy)
    {
        return {CreateLitShader(DefaultShaderType::Phong, strategy), CreateLitShader(DefaultShaderType::Pbr, strategy)};
    }

    IShader* RendererSystem::CreateLitShader(DefaultShaderType type, const ISoftShadowStrategy& strategy)
    {
        const ShaderSources sources = mPlatform->GetDefaultShaderSources(type);
        BaseResourceManager* resourceManager = GetResourceManager();
        if (sources.Vertex == nullptr || sources.Fragment == nullptr || resourceManager == nullptr)
        {
            return nullptr;
        }

        std::string fragment = sources.Fragment;
        const std::pair<const char*, const char*> replacements[] = {
            {SHADER_SAMPLE_SHADOW_MARKER, strategy.GetSampleShadowSource()},
            {SHADER_SAMPLE_POINT_SHADOW_MARKER, strategy.GetSamplePointShadowSource()}};
        for (const auto& [marker, source] : replacements)
        {
            const size_t position = fragment.find(marker);
            if (position != std::string::npos && source != nullptr)
            {
                fragment.replace(position, std::strlen(marker), source);
            }
        }
        return resourceManager->CreateShaderFromSources(sources.Vertex, fragment);
    }

    void RendererSystem::ApplyDefaultRenderStates()
    {
        mPlatform->ApplyRenderStates(mConfiguration.DepthOptions, mConfiguration.StencilOptions, mConfiguration.BlendOptions, mConfiguration.CullFaceOptions);
    }

    bool RendererSystem::CreateDefaultResources()
    {
        if (mDefaultResourcesCreated)
        {
            return mVertexColorShader != nullptr && mLitShaders.AreCompiled();
        }

        mDefaultResourcesCreated = true; // Don't retry shaders that didn't compile
        if (BaseResourceManager* resourceManager = GetResourceManager())
        {
            mLightBuffer = resourceManager->CreateUniformBuffer();
            if (mLightBuffer != nullptr)
            {
                mLightBuffer->Allocate(sizeof(LightBlockData));
            }
            else
            {
                IP_ENGINE_ERROR("RendererSystem: failed to create the light buffer, meshes will only get the ambient");
            }
        }

        mVertexColorShader = CreateDefaultShader(DefaultShaderType::VertexColor);
        // The lit shaders are compiled with a shadow strategy's functions
        UpdateSoftShadowStrategy(LightManager::GetInstance().GetShadowSettings());

        mShadowRenderer = std::make_unique<ShadowRenderer>(mPlatform);
        if (!mShadowRenderer->Init())
        {
            mShadowRenderer.reset(); // No shadows, the scene is still drawn
        }
        mSkyboxShader = CreateDefaultShader(DefaultShaderType::Skybox);
        if (mSkyboxShader != nullptr)
        {
            CreateSkyboxCube(GetResourceManager());
        }
        else
        {
            IP_ENGINE_WARN("RendererSystem: no skybox shader, the SkyboxComponents won't be drawn");
        }
        if (mVertexColorShader == nullptr || !mLitShaders.AreCompiled())
        {
            IP_ENGINE_ERROR("RendererSystem: failed to create the default shaders, meshes won't be drawn");
            return false;
        }
        return true;
    }

    void RendererSystem::CreateSkyboxCube(BaseResourceManager* resourceManager)
    {
        static float POSITIONS[] = {
            -1.f, -1.f, -1.f, 1.f, -1.f, -1.f, 1.f, 1.f, -1.f, -1.f, 1.f, -1.f, // Back (z = -1)
            -1.f, -1.f, 1.f, 1.f, -1.f, 1.f, 1.f, 1.f, 1.f, -1.f, 1.f, 1.f};    // Front (z = 1)
        static unsigned int INDICES[SKYBOX_INDEX_COUNT] = {
            0, 1, 2, 2, 3, 0, // -Z
            4, 6, 5, 6, 4, 7, // +Z
            0, 3, 7, 7, 4, 0, // -X
            1, 5, 6, 6, 2, 1, // +X
            3, 2, 6, 6, 7, 3, // +Y
            0, 4, 5, 5, 1, 0  // -Y
        };

        if (resourceManager == nullptr)
        {
            return;
        }
        mSkyboxVertexBuffer.reset(resourceManager->CreateVertexBuffer());
        mSkyboxIndexBuffer.reset(resourceManager->CreateIndexBuffer());
        if (mSkyboxVertexBuffer == nullptr || mSkyboxIndexBuffer == nullptr)
        {
            IP_ENGINE_ERROR("RendererSystem: failed to create the skybox cube, the SkyboxComponents won't be drawn");
            mSkyboxVertexBuffer.reset();
            mSkyboxIndexBuffer.reset();
            return;
        }
        mSkyboxVertexBuffer->SetData(MESH_POSITION_LOCATION, POSITIONS, static_cast<unsigned int>(sizeof(POSITIONS)), 3, static_cast<unsigned int>(3 * sizeof(float)));
        mSkyboxIndexBuffer->SetData(INDICES, static_cast<unsigned int>(sizeof(INDICES)));
    }

    IShader* RendererSystem::CreateDefaultShader(DefaultShaderType type)
    {
        ShaderSources sources = mPlatform->GetDefaultShaderSources(type);
        BaseResourceManager* resourceManager = GetResourceManager();
        if (sources.Vertex == nullptr || sources.Fragment == nullptr || resourceManager == nullptr)
        {
            return nullptr;
        }
        return resourceManager->CreateShaderFromSources(sources.Vertex, sources.Fragment);
    }
}
