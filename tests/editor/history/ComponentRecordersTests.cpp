#include "../EditorTests.hpp"
#include "../EditorTestHelpers.hpp"

using namespace CoreEngine;
using namespace Editor;

// Checks the recorder of T. Every edit sets one field to a value that neither a new component nor the start has, so a
// field the recorder doesn't read or doesn't write fails here.
template <typename T>
static void CheckRecorder(
    const char* name, const std::vector<std::function<void(T&)>>& edits, const std::function<void(T&)>& start = {}
)
{
    const int failuresBefore = sFailures;
    const IComponentRecorder* recorder = ComponentRecorders::Find(name);
    CHECK(recorder != nullptr);
    if (recorder == nullptr)
    {
        std::cerr << "    no recorder called " << name << "\n";
        return;
    }
    CHECK(std::string(recorder->GetName()) == name);

    const Unique<Node> node = Node::Create();
    CHECK(recorder->Capture(*node) == nullptr && recorder->Matches(*node, nullptr));
    T* component = node->AddComponent<T>();
    if (start)
    {
        start(*component);
    }
    const Shared<const IComponentRecord> before = recorder->Capture(*node);
    CHECK(before != nullptr && !recorder->Matches(*node, nullptr));
    for (const std::function<void(T&)>& edit : edits)
    {
        CHECK(recorder->Matches(*node, before.get()));
        edit(*component);
        CHECK(!recorder->Matches(*node, before.get()));
        recorder->Apply(*node, before.get());
        CHECK(node->GetComponent<T>() == component); // Not made anew
    }
    CHECK(recorder->Matches(*node, before.get()));

    for (const std::function<void(T&)>& edit : edits)
    {
        edit(*component);
    }
    component->Disable();
    const Shared<const IComponentRecord> after = recorder->Capture(*node);
    node->RemoveComponent<T>();
    CHECK(!recorder->Matches(*node, after.get()));
    recorder->Apply(*node, after.get());
    component = node->GetComponent<T>();
    CHECK(component != nullptr && !component->IsEnabled() && recorder->Matches(*node, after.get()));
    if (component != nullptr)
    {
        component->Enable();
        CHECK(!recorder->Matches(*node, after.get()));
    }

    if (sFailures != failuresBefore)
    {
        std::cerr << "    in the recorder of " << name << "\n";
    }
}

static void TestComponentRecordersRoundTrip()
{
    CheckRecorder<TransformComponent>(
        "Transform",
        {
            [](TransformComponent& transform) { transform.SetPosition({1, 2, 3}); },
            [](TransformComponent& transform) { transform.SetRotationEuler({0.1f, 0.2f, 0.3f}); },
            [](TransformComponent& transform) { transform.SetScale({2, 3, 4}); },
        }
    );
    CheckRecorder<MeshComponent>(
        "Mesh",
        {
            [](MeshComponent& mesh) { mesh.SetMeshData(MakeTriangle()); },
            [](MeshComponent& mesh) { mesh.SetSharedMeshData(mesh.ShareMeshData(), false); },
        }
    );
    CheckRecorder<MeshConfigComponent>(
        "Render States",
        {
            [](MeshConfigComponent& config) { config.DepthOptions.Operation = DepthOperation::ReadOnly; },
            [](MeshConfigComponent& config) { config.StencilOptions.ReferenceValue = 5; },
            [](MeshConfigComponent& config) { config.BlendOptions.Enabled = true; },
            [](MeshConfigComponent& config) { config.CullFaceOptions.CullFaceMode = CullFaceMode::Front; },
            [](MeshConfigComponent& config) { config.RenderOrder = -1; },
            [](MeshConfigComponent& config) { config.CastShadows = false; },
        }
    );
}

static void TestComponentRecordersRoundTripLights()
{
    const ColorRGBA color(0.1f, 0.2f, 0.3f, 0.4f);
    CheckRecorder<DirectionalLightComponent>(
        "Directional Light",
        {
            [&](DirectionalLightComponent& light) { light.Color = color; },
            [](DirectionalLightComponent& light) { light.Intensity = 5; },
            [](DirectionalLightComponent& light) { light.CastShadows = true; },
            [](DirectionalLightComponent& light) { light.ShadowBias = 0.5f; },
        }
    );
    CheckRecorder<PointLightComponent>(
        "Point Light",
        {
            [&](PointLightComponent& light) { light.Color = color; },
            [](PointLightComponent& light) { light.Intensity = 5; },
            [](PointLightComponent& light) { light.Range = 6; },
            [](PointLightComponent& light) { light.CastShadows = true; },
            [](PointLightComponent& light) { light.ShadowBias = 0.5f; },
        }
    );
    CheckRecorder<SpotLightComponent>(
        "Spot Light",
        {
            [&](SpotLightComponent& light) { light.Color = color; },
            [](SpotLightComponent& light) { light.Intensity = 5; },
            [](SpotLightComponent& light) { light.Range = 6; },
            [](SpotLightComponent& light) { light.InnerConeAngle = 0.7f; },
            [](SpotLightComponent& light) { light.OuterConeAngle = 0.8f; },
            [](SpotLightComponent& light) { light.CastShadows = true; },
            [](SpotLightComponent& light) { light.ShadowBias = 0.5f; },
        }
    );
}

static void TestComponentRecordersRoundTripCameraAndSky()
{
    CheckRecorder<CameraComponent>(
        "Camera",
        {
            [](CameraComponent& camera) { camera.SetPerspective(1, camera.GetNearClip(), camera.GetFarClip()); },
            [](CameraComponent& camera) { camera.SetPerspective(camera.GetFovY(), 0.5f, camera.GetFarClip()); },
            [](CameraComponent& camera) { camera.SetPerspective(camera.GetFovY(), camera.GetNearClip(), 50); },
            [](CameraComponent& camera) { camera.SetOrthographic(7, camera.GetNearClip(), camera.GetFarClip()); },
            [](CameraComponent& camera) { camera.SetExposure(2); },
            [](CameraComponent& camera) { camera.SetAspectRatioFromViewport(false); },
        }
    );
    CheckRecorder<SkyboxComponent>(
        "Skybox", {[](SkyboxComponent& skybox) { skybox.CubeMap = GetPlaceholder<ICubeMap>(); }}
    );
}

static void TestComponentRecordersRoundTripAnimationAndSkin()
{
    CheckRecorder<AnimatorComponent>(
        "Animator",
        {
            [](AnimatorComponent& animator) { animator.SetController(std::make_shared<AnimatorController>()); },
            [](AnimatorComponent& animator) { animator.SetSpeed(3); },
            [](AnimatorComponent& animator) { animator.SetPlayOnStart(false); },
        }
    );
    CheckRecorder<SkinnedMeshComponent>(
        "Skinned Mesh", {[](SkinnedMeshComponent& mesh) { mesh.SetSkin(std::make_shared<Skin>()); }}
    );
    CheckRecorder<JointComponent>(
        "Joint",
        {
            [](JointComponent& joint) { joint.AddBinding({std::make_shared<Skin>(), 0}); },
            [](JointComponent& joint) { joint.AddBinding({nullptr, 3}); },
        }
    );
    CHECK(ComponentRecorders::GetAll().size() == 12); // These and the material
    CHECK(ComponentRecorders::Find("Transfor") == nullptr);
}

static void TestComponentRecordersMaterial()
{
    const ColorRGBA color(0.1f, 0.2f, 0.3f, 0.4f);
    using Edit = std::function<void(MeshMaterialComponent&)>;
    // Edits a field of the material when it is of that kind
    const auto phong = [](auto edit) {
        return Edit([edit](MeshMaterialComponent& material) {
            edit(*material.GetMaterialDataAs<PhongMaterialData>());
        });
    };
    const auto pbr = [](auto edit) {
        return Edit([edit](MeshMaterialComponent& material) { edit(*material.GetMaterialDataAs<PbrMaterialData>()); });
    };
    CheckRecorder<MeshMaterialComponent>(
        "Material",
        {
            [](MeshMaterialComponent& material) { material.SetShader(GetPlaceholder<IShader>()); },
            phong([&](PhongMaterialData& data) { data.Ambient = color; }),
            phong([&](PhongMaterialData& data) { data.Diffuse = color; }),
            phong([&](PhongMaterialData& data) { data.Specular = color; }),
            phong([](PhongMaterialData& data) { data.Shininess = 5; }),
            phong([](PhongMaterialData& data) { data.DiffuseTexture = GetPlaceholder<ITexture>(); }),
            phong([](PhongMaterialData& data) { data.SpecularTexture = GetPlaceholder<ITexture>(); }),
            phong([](PhongMaterialData& data) { data.AlphaCutoff = 0.5f; }),
            phong([](PhongMaterialData& data) { data.DoubleSided = true; }),
            phong([](PhongMaterialData& data) { data.UseVertexColor = true; }),
            phong([](PhongMaterialData& data) { data.NormalTexture = GetPlaceholder<ITexture>(); }),
            phong([](PhongMaterialData& data) { data.NormalScale = 0.5f; }),
            phong([&](PhongMaterialData& data) { data.Emissive = color; }),
            phong([](PhongMaterialData& data) { data.EmissiveTexture = GetPlaceholder<ITexture>(); }),
        }
    );
    CheckRecorder<MeshMaterialComponent>(
        "Material",
        {
            pbr([&](PbrMaterialData& data) { data.BaseColor = color; }),
            pbr([](PbrMaterialData& data) { data.BaseColorTexture = GetPlaceholder<ITexture>(); }),
            pbr([](PbrMaterialData& data) { data.Metallic = 0.5f; }),
            pbr([](PbrMaterialData& data) { data.Roughness = 0.5f; }),
            pbr([](PbrMaterialData& data) { data.MetallicRoughnessTexture = GetPlaceholder<ITexture>(); }),
            pbr([&](PbrMaterialData& data) { data.Emissive = color; }),
            pbr([](PbrMaterialData& data) { data.EmissiveStrength = 0.5f; }),
            pbr([](PbrMaterialData& data) { data.EmissiveTexture = GetPlaceholder<ITexture>(); }),
            pbr([](PbrMaterialData& data) { data.OcclusionTexture = GetPlaceholder<ITexture>(); }),
            pbr([](PbrMaterialData& data) { data.OcclusionStrength = 0.5f; }),
            pbr([](PbrMaterialData& data) { data.Unlit = true; }),
            pbr([](PbrMaterialData& data) { data.AlphaCutoff = 0.5f; }),
        },
        [](MeshMaterialComponent& material) { material.EmplaceMaterialData<PbrMaterialData>(); }
    );
    // The other kind, and none
    CheckRecorder<MeshMaterialComponent>(
        "Material", {[](MeshMaterialComponent& material) { material.EmplaceMaterialData<PbrMaterialData>(); }}
    );
    CheckRecorder<MeshMaterialComponent>(
        "Material",
        {[](MeshMaterialComponent& material) { material.EmplaceMaterialData<PhongMaterialData>(); }},
        [](MeshMaterialComponent& material) { material.EmplaceMaterialData<PbrMaterialData>(); }
    );
    CheckRecorder<MeshMaterialComponent>(
        "Material", {[](MeshMaterialComponent& material) { material.SetMaterialData(nullptr); }}
    );

    // The record keeps its values, whoever edits the material: before it is given back and after
    const IComponentRecorder* recorder = ComponentRecorders::Find("Material");
    if (recorder == nullptr)
    {
        return;
    }
    const Unique<Node> node = Node::Create();
    auto* material = node->AddComponent<MeshMaterialComponent>();
    material->GetMaterialDataAs<PhongMaterialData>()->Shininess = 1;
    const Shared<const IComponentRecord> record = recorder->Capture(*node);
    for (int i = 0; i < 2; ++i)
    {
        material->GetMaterialDataAs<PhongMaterialData>()->Shininess = 2;
        recorder->Apply(*node, record.get());
        CHECK(material->GetMaterialDataAs<PhongMaterialData>()->Shininess == 1);
    }
}

static void TestComponentRecordersRemove()
{
    const Unique<Node> node = Node::Create();
    node->AddComponent<TransformComponent>();
    node->AddComponent<PointLightComponent>();
    const IComponentRecorder* recorder = ComponentRecorders::Find("Point Light");
    CHECK(recorder != nullptr);
    if (recorder != nullptr)
    {
        recorder->Apply(*node, nullptr);
        CHECK(!node->HasComponent<PointLightComponent>() && node->HasComponent<TransformComponent>());
        CHECK(recorder->Matches(*node, nullptr) && recorder->Capture(*node) == nullptr);
        recorder->Apply(*node, nullptr); // Nothing left to remove
        CHECK(recorder->Matches(*node, nullptr));
    }
}

// The vertices of a model are in memory once, however many steps know it.
static void TestComponentRecordersMesh()
{
    const Unique<Node> node = Node::Create();
    auto* mesh = node->AddComponent<MeshComponent>(MakeTriangle());
    const MeshData* own = &mesh->GetMeshData();
    mesh->EditMeshData([](MeshData& data) { data.Positions[1].x = 2; });
    CHECK(&mesh->GetMeshData() == own); // Nobody else has it: edited in place
    const Shared<const MeshData> shared = mesh->ShareMeshData();
    CHECK(shared.get() == own);

    const IComponentRecorder* recorder = ComponentRecorders::Find("Mesh");
    CHECK(recorder != nullptr);
    if (recorder == nullptr || shared == nullptr)
    {
        return;
    }
    const Shared<const IComponentRecord> record = recorder->Capture(*node);
    CHECK(mesh->ShareMeshData() == shared);
    mesh->EditMeshData([](MeshData& data) { data.Positions.emplace_back(0.0f, 0.0f, 8.0f); });
    CHECK(shared->Positions.size() == 3 && shared->Indices.size() == 3);
    CHECK(mesh->GetVertexCount() == 4 && mesh->GetIndexCount() == 4 && !recorder->Matches(*node, record.get()));
    CHECK(NearlyEqual(mesh->GetBoundsCenter(), {1, 0.5f, 4}));

    recorder->Apply(*node, record.get());
    CHECK(mesh->ShareMeshData() == shared && mesh->HasDefaultIndices() && mesh->IsDirty());
    CHECK(NearlyEqual(mesh->GetBoundsCenter(), {1, 0.5f, 0}) && NearlyEqual(mesh->GetBoundsHalfSize(), {1, 0.5f, 0}));

    node->RemoveComponent<MeshComponent>();
    recorder->Apply(*node, record.get());
    mesh = node->GetComponent<MeshComponent>();
    CHECK(mesh != nullptr && mesh->ShareMeshData() == shared && mesh->HasDefaultIndices());

    // Indices of the mesh's own stay as they are
    MeshData indexed = MakeTriangle();
    indexed.Indices = {2, 1, 0};
    mesh->SetMeshData(indexed);
    CHECK(shared->Indices == std::vector<unsigned int>({0, 1, 2}));
    const Shared<const IComponentRecord> indexedRecord = recorder->Capture(*node);
    node->RemoveComponent<MeshComponent>();
    recorder->Apply(*node, indexedRecord.get());
    mesh = node->GetComponent<MeshComponent>();
    CHECK(!mesh->HasDefaultIndices() && mesh->GetMeshData().Indices == indexed.Indices);
}

static void TestComponentRecordersCamera()
{
    const IComponentRecorder* recorder = ComponentRecorders::Find("Camera");
    CHECK(recorder != nullptr);
    if (recorder == nullptr)
    {
        return;
    }
    const Unique<Node> node = Node::Create();
    auto* camera = node->AddComponent<CameraComponent>();
    camera->SetOrthographic(7, 1, 20);
    camera->SetPerspective(1.2f, 1, 20);
    Shared<const IComponentRecord> record = recorder->Capture(*node);
    // The renderer writes this one, not the user
    camera->SetViewportSize(1920, 1080);
    CHECK(recorder->Matches(*node, record.get()));

    // The field that the projection doesn't use now is kept too
    for (const CameraProjection projection : {CameraProjection::Perspective, CameraProjection::Orthographic})
    {
        node->RemoveComponent<CameraComponent>();
        recorder->Apply(*node, record.get());
        camera = node->GetComponent<CameraComponent>();
        CHECK(camera->GetProjection() == projection);
        CHECK(camera->GetFovY() == 1.2f && camera->GetOrthographicHeight() == 7);
        CHECK(camera->GetNearClip() == 1 && camera->GetFarClip() == 20);
        camera->SetOrthographic(7, 1, 20);
        record = recorder->Capture(*node);
    }

    // An aspect ratio of the user's own is a value like the others
    camera->SetAspectRatioFromViewport(false);
    camera->SetAspectRatio(2);
    record = recorder->Capture(*node);
    camera->SetAspectRatio(3);
    CHECK(!recorder->Matches(*node, record.get()));
    recorder->Apply(*node, record.get());
    CHECK(camera->GetAspectRatio() == 2);
}

// An animation gives a rotation back through SetRotation, which normalizes it again: that isn't an edit.
static void TestComponentRecordersRotation()
{
    const IComponentRecorder* recorder = ComponentRecorders::Find("Transform");
    CHECK(recorder != nullptr);
    if (recorder == nullptr)
    {
        return;
    }
    const Unique<Node> node = Node::Create();
    auto* transform = node->AddComponent<TransformComponent>();
    transform->SetRotationEuler({0.3f, -1.1f, 2.0f});
    const glm::quat rotation = transform->GetRotation();
    const Shared<const IComponentRecord> record = recorder->Capture(*node);
    for (int i = 0; i < 100; ++i)
    {
        transform->SetRotation(transform->GetRotation());
    }
    CHECK(recorder->Matches(*node, record.get()));
    transform->SetRotation(-rotation);
    CHECK(recorder->Matches(*node, record.get()));
    transform->SetRotation(rotation);
    transform->Rotate(glm::radians(0.01f), {0, 1, 0});
    CHECK(!recorder->Matches(*node, record.get()));

    // The Inspector shows thousandths of a degree, so one more of them is an edit, whatever the rotation
    int missed = 0;
    for (int i = 0; i < 3000; ++i)
    {
        glm::vec3 degrees(
            static_cast<float>(i % 360) - 180, static_cast<float>(i % 179) - 89, static_cast<float>(i % 77)
        );
        transform->SetRotationEuler(glm::radians(degrees));
        const Shared<const IComponentRecord> shown = recorder->Capture(*node);
        degrees[i % 3] += 0.001f;
        transform->SetRotationEuler(glm::radians(degrees));
        missed += recorder->Matches(*node, shown.get()) ? 1 : 0;
    }
    CHECK(missed == 0);
}

// A full turn leaves the rotation as it was and is still an edit of the angles, which Undo gives back.
static void TestComponentRecordersEulerTurns()
{
    const IComponentRecorder* recorder = ComponentRecorders::Find("Transform");
    CHECK(recorder != nullptr);
    if (recorder == nullptr)
    {
        return;
    }
    const Unique<Node> node = Node::Create();
    auto* transform = node->AddComponent<TransformComponent>();
    const Shared<const IComponentRecord> before = recorder->Capture(*node);
    transform->SetRotationEuler({0.0f, glm::radians(360.0f), 0.0f});
    CHECK(!recorder->Matches(*node, before.get()));
    const Shared<const IComponentRecord> turned = recorder->Capture(*node);
    recorder->Apply(*node, before.get());
    CHECK(glm::length(transform->GetRotationEuler()) < 0.001f);
    recorder->Apply(*node, turned.get());
    CHECK(std::abs(glm::degrees(transform->GetRotationEuler().y) - 360.0f) < 0.01f);
    CHECK(recorder->Matches(*node, turned.get()));
}

std::vector<TestCase> GetComponentRecordersTests()
{
    return {
        {"ComponentRecordersRoundTrip", TestComponentRecordersRoundTrip},
        {"ComponentRecordersRoundTripLights", TestComponentRecordersRoundTripLights},
        {"ComponentRecordersRoundTripCameraAndSky", TestComponentRecordersRoundTripCameraAndSky},
        {"ComponentRecordersRoundTripAnimationAndSkin", TestComponentRecordersRoundTripAnimationAndSkin},
        {"ComponentRecordersMaterial", TestComponentRecordersMaterial},
        {"ComponentRecordersRemove", TestComponentRecordersRemove},
        {"ComponentRecordersMesh", TestComponentRecordersMesh},
        {"ComponentRecordersCamera", TestComponentRecordersCamera},
        {"ComponentRecordersRotation", TestComponentRecordersRotation},
        {"ComponentRecordersEulerTurns", TestComponentRecordersEulerTurns},
    };
}
