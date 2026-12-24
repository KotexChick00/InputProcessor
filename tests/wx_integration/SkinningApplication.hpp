#pragma once
#include "ShadowApplication.hpp"
#include <Scene/Node.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Skinning/JointComponent.hpp>
#include <Systems/Renderer/Skinning/SkinnedMeshComponent.hpp>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <vector>

// Skinning end to end: quads that follow two joints, seen by an orthographic camera looking along -Z, 8 m high. Joint 1
// is at (0, 1, 0); turned by +90 degrees about Z it takes the quad at y 2..3 to x -2..-1, y 0.5..1.5. The mesh's own
// node stands 100 m away: only the joints may place the mesh, its bounds and its shadow.
class SkinningApplication : public CoreEngine::Application
{
public:
    explicit SkinningApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer() { return ShadowApplication::GetRenderer(); }

    struct Model
    {
        Unique<CoreEngine::Node> Root;
        CoreEngine::Node* Joint0 = nullptr;
        CoreEngine::Node* Joint1 = nullptr;
        CoreEngine::Node* MeshNode = nullptr;
        Shared<const CoreEngine::Skin> Skin;

        // Joint 1 turned about Z, in degrees.
        void Turn(float degrees) const
        {
            Joint1->GetComponent<CoreEngine::TransformComponent>()->SetRotation(
                glm::angleAxis(glm::radians(degrees), glm::vec3(0, 0, 1))
            );
        }

        CoreEngine::MeshMaterialComponent* GetMaterial() const
        {
            return MeshNode->GetComponent<CoreEngine::MeshMaterialComponent>();
        }
    };

    // A quad facing +Z from x -0.5 to 0.5 and y bottom to bottom + 1, rising by rise along +X, following the joints.
    static void AddQuad(
        CoreEngine::MeshData& data, float bottom, const glm::vec4& joints, const glm::vec4& weights, float rise = 0
    )
    {
        const auto first = static_cast<unsigned int>(data.Positions.size());
        for (const glm::vec2 corner : {glm::vec2(-.5f, 0), glm::vec2(.5f, 0), glm::vec2(.5f, 1), glm::vec2(-.5f, 1)})
        {
            data.Positions.emplace_back(corner.x, bottom + corner.y, corner.x * rise);
            data.Normals.push_back(glm::normalize(glm::vec3(-rise, 0, 1)));
            data.Colors.emplace_back(1.f, 1.f, 1.f);
            data.JointIndices.push_back(joints);
            data.JointWeights.push_back(weights);
        }
        for (const unsigned int index : {0u, 1u, 2u, 2u, 3u, 0u})
        {
            data.Indices.push_back(first + index);
        }
    }

    // y 0..1 follows joint 0, y 2..3 joint 1.
    static CoreEngine::MeshData CreateTwoQuads()
    {
        CoreEngine::MeshData data;
        AddQuad(data, 0, glm::vec4(0), glm::vec4(1, 0, 0, 0));
        AddQuad(data, 2, glm::vec4(1, 0, 0, 0), glm::vec4(1, 0, 0, 0));
        return data;
    }

    static void SetFlat(CoreEngine::MeshMaterialComponent* material)
    {
        material->GetMaterialDataAs<CoreEngine::PhongMaterialData>()->Specular = CoreEngine::ColorRGBA(0, 0, 0);
    }

    static CoreEngine::Node* CreateMeshNode(
        const Model& model, const CoreEngine::MeshData& data, const glm::vec3& position
    )
    {
        CoreEngine::Node* node = model.Root->CreateChild("Mesh");
        node->AddComponent<CoreEngine::TransformComponent>()->SetPosition(position);
        node->AddComponent<CoreEngine::MeshComponent>(data);
        SetFlat(node->AddComponent<CoreEngine::MeshMaterialComponent>());
        node->AddComponent<CoreEngine::SkinnedMeshComponent>(model.Skin);
        return node;
    }

    static Model CreateModel(const glm::vec3& position, const CoreEngine::MeshData& data)
    {
        Model model;
        model.Root = CoreEngine::Node::Create("Root");
        model.Root->AddComponent<CoreEngine::TransformComponent>()->SetPosition(position);
        model.Joint0 = model.Root->CreateChild("Joint0");
        model.Joint0->AddComponent<CoreEngine::TransformComponent>();
        model.Joint1 = model.Joint0->CreateChild("Joint1");
        model.Joint1->AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(0, 1, 0));

        auto skin = std::make_shared<CoreEngine::Skin>();
        skin->InverseBindMatrices = {glm::mat4(1.f), glm::translate(glm::mat4(1.f), glm::vec3(0, -1, 0))};
        model.Skin = skin;
        model.Joint0->AddComponent<CoreEngine::JointComponent>()->AddBinding({model.Skin, 0});
        model.Joint1->AddComponent<CoreEngine::JointComponent>()->AddBinding({model.Skin, 1});

        model.MeshNode = CreateMeshNode(model, data, glm::vec3(100, 0, 0));
        return model;
    }

    void OnInitClient() override
    {
        CoreEngine::ECS::Actor camera = CoreEngine::ECS::CreateActor();
        camera.AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(0, 0, 10));
        camera.AddComponent<CoreEngine::CameraComponent>()->SetOrthographic(8, .1f, 50);

        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        mSun = sun.AddComponent<CoreEngine::TransformComponent>();
        mSun->SetForward(glm::vec3(0, 0, -1), glm::vec3(0, 1, 0));
        mDirectional = sun.AddComponent<CoreEngine::DirectionalLightComponent>();

        CoreEngine::ECS::Actor bulb = CoreEngine::ECS::CreateActor();
        bulb.AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(-2.25f, .8f, 1));
        mPoint = bulb.AddComponent<CoreEngine::PointLightComponent>(CoreEngine::ColorRGBA(1, 1, 1), 20.0f, 20.0f);
        mPoint->CastShadows = true;
        mPoint->SetEnabled(false);

        CoreEngine::LightManager::GetInstance().SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));
    }

    // Draws the scene now and returns the red of the pixel showing the world position.
    int RenderAndRead(const glm::vec3& world)
    {
        GetRenderer()->OnUpdate(0.0f);
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        const CoreEngine::CameraComponent* camera = CoreEngine::CameraManager::GetInstance().GetMainCamera();
        const glm::vec3 screen = glm::project(
            world,
            camera->GetViewMatrix(),
            camera->GetProjectionMatrix(),
            glm::vec4(0, 0, viewport.Width, viewport.Height)
        );
        unsigned char pixel[4] = {};
        glReadPixels(
            static_cast<GLint>(screen.x), static_cast<GLint>(screen.y), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel
        );
        assert(glGetError() == GL_NO_ERROR);
        return pixel[0];
    }

    void CheckDrawn(const char* what, const glm::vec3& world)
    {
        const int value = RenderAndRead(world);
        std::cout << "  " << what << ": drawn " << value << "\n";
        assert(value > 100);
    }

    void CheckEmpty(const char* what, const glm::vec3& world)
    {
        const int value = RenderAndRead(world);
        std::cout << "  " << what << ": empty " << value << "\n";
        assert(value < 10);
    }

    // The posed quads are where the joints put them, and nothing is left where the bind pose was.
    void CheckPose(const char* what)
    {
        CheckDrawn(what, glm::vec3(0, .5f, 0));
        CheckDrawn(what, glm::vec3(-1.5f, 1, 0));
        CheckDrawn(what, glm::vec3(1.75f, -.75f, 0)); // Half joint 0, half joint 1, over all four influences
        CheckEmpty(what, glm::vec3(0, 2.5f, 0));
        CheckEmpty(what, glm::vec3(0, -2.5f, 0));
    }

    void CheckShaders()
    {
        CoreEngine::MeshData data = CreateTwoQuads();
        AddQuad(data, -3, glm::vec4(0, 1, 0, 1), glm::vec4(.25f));
        mModels.push_back(CreateModel(glm::vec3(0), data));
        const Model& model = mModels.back();
        model.Turn(90);
        CheckPose("Phong");

        auto pbr = std::make_unique<CoreEngine::PbrMaterialData>();
        pbr->Metallic = 0;
        pbr->Roughness = 1;
        model.GetMaterial()->SetMaterialData(std::move(pbr));
        CheckPose("PBR");

        model.MeshNode->RemoveComponent<CoreEngine::MeshMaterialComponent>();
        CheckPose("vertex color");
    }

    // How much brighter the point is with the shadows off than on.
    int ShadowContrast(const glm::vec3& world)
    {
        auto& lights = CoreEngine::LightManager::GetInstance();
        CoreEngine::ShadowSettings settings = lights.GetShadowSettings();
        settings.Enabled = true;
        lights.SetShadowSettings(settings);
        const int shadowed = RenderAndRead(world);
        settings.Enabled = false;
        lights.SetShadowSettings(settings);
        return RenderAndRead(world) - shadowed;
    }

    void CheckShadow(const char* light, const glm::vec3& posed, const glm::vec3& bind)
    {
        const int underPose = ShadowContrast(posed);
        const int underBind = ShadowContrast(bind);
        std::cout << "  " << light << " shadow: under the pose " << underPose << ", under the bind pose " << underBind
                  << "\n";
        assert(underPose > 60);
        assert(std::abs(underBind) < 10);
    }

    // The mesh casts its shadow on a ground 1 m behind it from where the joints put it.
    void CheckShadows()
    {
        mModels.clear();
        mModels.push_back(CreateModel(glm::vec3(0), CreateTwoQuads()));
        mModels.back().Turn(90);
        CoreEngine::ECS::Actor ground = CoreEngine::ECS::CreateActor();
        ground.AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(0, 0, -1));
        CoreEngine::MeshData plane;
        plane.Positions = {{-6, -5, 0}, {6, -5, 0}, {6, 5, 0}, {-6, 5, 0}};
        plane.Normals.assign(4, glm::vec3(0, 0, 1));
        plane.Indices = {0, 1, 2, 2, 3, 0};
        ground.AddComponent<CoreEngine::MeshComponent>(std::move(plane));
        SetFlat(ground.AddComponent<CoreEngine::MeshMaterialComponent>());

        mSun->SetForward(glm::normalize(glm::vec3(1, 0, -1)), glm::vec3(0, 1, 0));
        mDirectional->CastShadows = true;
        CheckShadow("directional", glm::vec3(-.75f, 1.2f, -1), glm::vec3(1, 2.5f, -1));

        mDirectional->SetEnabled(false);
        mPoint->SetEnabled(true);
        CheckShadow("point", glm::vec3(-.75f, 1.2f, -1), glm::vec3(2.25f, 3.6f, -1));

        mPoint->SetEnabled(false);
        mDirectional->SetEnabled(true);
        mDirectional->CastShadows = false;
        mSun->SetForward(glm::vec3(0, 0, -1), glm::vec3(0, 1, 0));
        ground.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
    }

    // Culling follows the joints: the view is 5.33 m to each side.
    void CheckCulling()
    {
        CoreEngine::MeshData data;
        AddQuad(data, 2, glm::vec4(1, 0, 0, 0), glm::vec4(1, 0, 0, 0));
        mModels.clear();
        mModels.push_back(CreateModel(glm::vec3(6.5f, 0, 0), data));
        const Model& model = mModels.back();
        model.Turn(90);
        CheckDrawn("bind pose outside, posed inside", glm::vec3(5, 1, 0));
        assert(GetRenderer()->GetDrawnMeshCount() == 1);

        model.Root->GetComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(-4.5f, 0, 0));
        GetRenderer()->OnUpdate(0.0f);
        std::cout << "  bind pose inside, posed outside: culled " << GetRenderer()->GetCulledMeshCount() << "\n";
        assert(GetRenderer()->GetDrawnMeshCount() == 0 && GetRenderer()->GetCulledMeshCount() == 1);
    }

    // A tilted quad lit head on: its brightness says which way its normal points after the joints moved it.
    void CheckLambert(const char* what, float cosine)
    {
        const int expected = static_cast<int>(std::lround(255.f * cosine));
        const int value = RenderAndRead(glm::vec3(0, 2.5f, 0));
        std::cout << "  " << what << ": " << value << ", expected " << expected << "\n";
        assert(std::abs(value - expected) <= 3);
    }

    // A mirrored skeleton keeps its front faces, and a joint scaled unevenly bends the normal the right way.
    void CheckNormals()
    {
        CoreEngine::MeshData data;
        AddQuad(data, 2, glm::vec4(1, 0, 0, 0), glm::vec4(1, 0, 0, 0), 1); // Its normal is (-1, 0, 1) / sqrt(2)
        mModels.clear();
        mModels.push_back(CreateModel(glm::vec3(0), data));
        const Model& model = mModels.back();
        CheckLambert("bind pose", 1.f / std::sqrt(2.f));

        auto* root = model.Root->GetComponent<CoreEngine::TransformComponent>();
        root->SetScale(glm::vec3(-1, 1, 1));
        CheckLambert("mirrored skeleton", 1.f / std::sqrt(2.f));
        // The surface becomes z = 3x: its normal is (-3, 0, 1) / sqrt(10)
        model.Joint1->GetComponent<CoreEngine::TransformComponent>()->SetScale(glm::vec3(1, 1, 3));
        CheckLambert("mirrored, uneven joint scale", 1.f / std::sqrt(10.f));
        root->SetScale(glm::vec3(1));
        CheckLambert("uneven joint scale", 1.f / std::sqrt(10.f));
    }

    // Each skin has its own matrices, and a mesh without a skin drawn after them isn't moved by any.
    void CheckTwoModels()
    {
        mModels.clear();
        mModels.push_back(CreateModel(glm::vec3(-2, 0, 0), CreateTwoQuads()));
        mModels.back().Turn(90);
        mModels.push_back(CreateModel(glm::vec3(2, 0, 0), CreateTwoQuads()));
        mModels.back().Turn(-90);

        CoreEngine::MeshData strip;
        strip.Positions = {{-.5f, -.25f, 0}, {.5f, -.25f, 0}, {.5f, .25f, 0}, {-.5f, .25f, 0}};
        strip.Normals.assign(4, glm::vec3(0, 0, 1));
        strip.Indices = {0, 1, 2, 2, 3, 0};
        const CoreEngine::ECS::Actor rigid = ShadowApplication::CreateMeshActor(std::move(strip), glm::vec3(0, -3.5f, 0));
        SetFlat(rigid.GetComponent<CoreEngine::MeshMaterialComponent>());

        CheckDrawn("first model", glm::vec3(-3.5f, 1, 0));
        CheckDrawn("second model", glm::vec3(3.5f, 1, 0));
        CheckEmpty("first model's quad with the second's pose", glm::vec3(-.5f, 1, 0));
        CheckEmpty("second model's quad with the first's pose", glm::vec3(.5f, 1, 0));
        CheckDrawn("mesh without a skin", glm::vec3(0, -3.5f, 0));
        CheckEmpty("around the mesh without a skin", glm::vec3(0, -2.8f, 0));
        rigid.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
    }

    // A joint that is gone leaves its vertices where the mesh's own node stands: two meshes of one skin, each at its own.
    void CheckMissingJoint()
    {
        mModels.clear();
        mModels.push_back(CreateModel(glm::vec3(0), CreateTwoQuads()));
        Model& model = mModels.back();
        model.MeshNode->GetComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(-3, 0, 0));
        CreateMeshNode(model, CreateTwoQuads(), glm::vec3(3, 0, 0));
        model.Joint1->RemoveComponent<CoreEngine::JointComponent>();
        CheckDrawn("joint gone, first mesh", glm::vec3(-3, 2.5f, 0));
        CheckDrawn("joint gone, second mesh", glm::vec3(3, 2.5f, 0));
    }

    // The scene is emptied while a skin is drawn, then built again.
    void CheckRebuiltScene()
    {
        mModels.clear();
        GetRenderer()->OnUpdate(0.0f);
        mModels.push_back(CreateModel(glm::vec3(0), CreateTwoQuads()));
        mModels.back().Turn(-90);
        CheckDrawn("rebuilt scene", glm::vec3(1.5f, 1, 0));
        CheckEmpty("rebuilt scene", glm::vec3(-1.5f, 1, 0));
    }

    void OnLoopClient() override
    {
        if (checked)
        {
            return;
        }
        assert(GetRenderer() != nullptr);

        CheckShaders();
        CheckShadows();
        CheckCulling();
        CheckNormals();
        CheckTwoModels();
        CheckMissingJoint();
        CheckRebuiltScene();

        checked = true;
        RequestClose();
    }

    void OnShutdownClient() override { mModels.clear(); }

private:
    std::vector<Model> mModels;
    CoreEngine::TransformComponent* mSun = nullptr;
    CoreEngine::DirectionalLightComponent* mDirectional = nullptr;
    CoreEngine::PointLightComponent* mPoint = nullptr;
};
