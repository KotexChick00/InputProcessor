#include "../CoreTests.hpp"
#include "../CoreTestHelpers.hpp"
#include <array>

using namespace CoreEngine;

// -----------------------------------------------------------------------------
// Skinning
// -----------------------------------------------------------------------------

// A strip of 6 vertices on two joints: joint 0 at the origin, joint 1 one meter above it. The vertices of the bottom row
// follow joint 0, those of the top row joint 1, those between both by halves.
struct SkinRig
{
    Unique<Node> Root;
    Node* Joint0 = nullptr;
    Node* Joint1 = nullptr;
    Node* MeshNode = nullptr;
    Shared<const Skin> SkinData;
    MeshData Data;

    SkinRig()
        : Root(Node::Create("Root"))
    {
        Root->AddComponent<TransformComponent>();
        Joint0 = Root->CreateChild("Joint0");
        Joint0->AddComponent<TransformComponent>();
        Joint1 = Joint0->CreateChild("Joint1");
        Joint1->AddComponent<TransformComponent>(glm::vec3(0.f, 1.f, 0.f));

        auto skin = std::make_shared<Skin>();
        skin->InverseBindMatrices = {glm::mat4(1.f), glm::translate(glm::mat4(1.f), glm::vec3(0.f, -1.f, 0.f))};
        SkinData = skin;
        Joint0->AddComponent<JointComponent>()->AddBinding({SkinData, 0});
        Joint1->AddComponent<JointComponent>()->AddBinding({SkinData, 1});

        for (int row = 0; row < 3; ++row)
        {
            for (const float x : {-.5f, .5f})
            {
                Data.Positions.emplace_back(x, static_cast<float>(row), 0.f);
                Data.JointIndices.emplace_back(row == 2 ? 1.f : 0.f, row == 1 ? 1.f : 0.f, 0.f, 0.f);
                Data.JointWeights.emplace_back(row == 1 ? .5f : 1.f, row == 1 ? .5f : 0.f, 0.f, 0.f);
            }
        }
        Data.Indices = {0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4};

        MeshNode = Root->CreateChild("Mesh");
        MeshNode->AddComponent<TransformComponent>();
        MeshNode->AddComponent<MeshComponent>(Data);
        MeshNode->AddComponent<SkinnedMeshComponent>(SkinData);
    }

    glm::mat4 MeshWorld() const { return MeshNode->GetComponent<TransformComponent>()->GetModelMatrix(); }
    SkinPalette Palette() const { return SkinPose::Collect().GetPalette(*SkinData, MeshWorld()); }
    const MeshComponent& Mesh() const { return *MeshNode->GetComponent<MeshComponent>(); }

    void TurnJoint1() const
    {
        Joint1->GetComponent<TransformComponent>()->SetRotation(
            glm::angleAxis(glm::half_pi<float>(), glm::vec3(0.f, 0.f, 1.f))
        );
    }
};

// What the vertex shader does, on the CPU. An index past the skin takes the mesh node's matrix.
static glm::vec3 SkinVertex(const MeshData& data, size_t vertex, const SkinPalette& palette, const glm::mat4& meshWorld)
{
    glm::vec4 result(0.f);
    for (int influence = 0; influence < 4; ++influence)
    {
        const auto index = static_cast<size_t>(data.JointIndices[vertex][influence]);
        const glm::mat4& joint = index < palette.JointMatrices.size() ? palette.JointMatrices[index] : meshWorld;
        result += data.JointWeights[vertex][influence] * (joint * glm::vec4(data.Positions[vertex], 1.f));
    }
    return glm::vec3(result);
}

static bool NearlyEqualVectors(const glm::vec3& a, const glm::vec3& b)
{
    return NearlyEqual(a.x, b.x) && NearlyEqual(a.y, b.y) && NearlyEqual(a.z, b.z);
}

static bool Contains(const WorldBox& box, const glm::vec3& point)
{
    return glm::all(glm::lessThanEqual(glm::abs(point - box.Center), box.HalfSize + glm::vec3(1e-3f)));
}

static void TestMeshDataJoints()
{
    const SkinRig rig;
    MeshData data = rig.Data;
    CHECK(data.HasJoints() && data.IsValid());

    data.JointWeights.pop_back();
    CHECK(!data.IsValid());
    data.JointWeights.clear(); // Indices alone
    CHECK(!data.IsValid() && !data.HasJoints());
    data.JointIndices.clear();
    CHECK(data.IsValid() && !data.HasJoints());
    data = rig.Data;
    data.Clear();
    CHECK(data.JointIndices.empty() && data.JointWeights.empty());

    // Two triangles with mirrored texture coordinates: the shared vertices are copied for their second tangent, and a
    // copy follows the same joints.
    MeshData mirrored;
    mirrored.Positions = {{0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {-1.f, 0.f, 0.f}};
    mirrored.Normals.assign(4, glm::vec3(0.f, 0.f, 1.f));
    mirrored.TextureCoordinates = {{0.f, 0.f}, {1.f, 0.f}, {0.f, 1.f}, {1.f, 0.f}};
    for (int index = 0; index < 4; ++index)
    {
        mirrored.JointIndices.emplace_back(static_cast<float>(index), 0.f, 0.f, 0.f);
        mirrored.JointWeights.emplace_back(1.f, 0.f, 0.f, 0.f);
    }
    mirrored.Indices = {0, 1, 2, 0, 2, 3};
    const std::vector<glm::vec3> original = mirrored.Positions;
    CHECK(MeshTangentGenerator::Generate(mirrored));
    CHECK(mirrored.GetVertexCount() > original.size() && mirrored.IsValid());
    for (size_t vertex = original.size(); vertex < mirrored.GetVertexCount(); ++vertex)
    {
        const size_t source =
            std::find(original.begin(), original.end(), mirrored.Positions[vertex]) - original.begin();
        CHECK(mirrored.JointIndices[vertex] == mirrored.JointIndices[source]);
        CHECK(mirrored.JointWeights[vertex] == mirrored.JointWeights[source]);
    }
}

static void TestSkinPosePalette()
{
    ECS::Shutdown();
    {
        SkinRig rig;
        SkinPalette palette = rig.Palette();
        CHECK(palette.JointMatrices.size() == 2);
        for (size_t vertex = 0; vertex < rig.Data.GetVertexCount(); ++vertex)
        {
            CHECK(
                NearlyEqualVectors(SkinVertex(rig.Data, vertex, palette, rig.MeshWorld()), rig.Data.Positions[vertex])
            );
        }

        rig.TurnJoint1();
        palette = rig.Palette();
        CHECK(NearlyEqualVectors(SkinVertex(rig.Data, 5, palette, rig.MeshWorld()), glm::vec3(-1.f, 1.5f, 0.f)));
        CHECK(NearlyEqualVectors(SkinVertex(rig.Data, 3, palette, rig.MeshWorld()), glm::vec3(.25f, 1.25f, 0.f)));

        // The mesh node's own transform doesn't move the joints' matrices
        rig.MeshNode->GetComponent<TransformComponent>()->SetPosition({5.f, 0.f, 0.f});
        CHECK(rig.Palette().JointMatrices == palette.JointMatrices);

        // An index the skin doesn't have is ignored, one node may be two joints, two skins may share a node
        rig.Joint0->GetComponent<JointComponent>()->AddBinding({rig.SkinData, 9});
        CHECK(rig.Palette().JointMatrices == palette.JointMatrices);
        auto other = std::make_shared<Skin>();
        other->InverseBindMatrices = {glm::mat4(1.f)};
        rig.Joint1->GetComponent<JointComponent>()->AddBinding({other, 0});
        CHECK(
            SkinPose::Collect().GetPalette(*other, rig.MeshWorld()).JointMatrices[0] ==
            rig.Joint1->GetComponent<TransformComponent>()->GetModelMatrix()
        );
        CHECK(rig.Palette().JointMatrices == palette.JointMatrices);

        // A joint that is gone takes the mesh node's matrix: its vertices stay in the bind pose
        rig.Joint0->DestroyChild(rig.Joint1);
        palette = rig.Palette();
        CHECK(palette.JointMatrices.size() == 2 && palette.JointMatrices[1] == rig.MeshWorld());
        rig.Root->DestroyChild(rig.Joint0);
        palette = rig.Palette();
        CHECK(palette.JointMatrices[0] == rig.MeshWorld() && palette.JointMatrices[1] == rig.MeshWorld());
    }
    ECS::Shutdown();
}

static void TestSkinPoseBounds()
{
    ECS::Shutdown();
    {
        SkinRig rig;
        std::seed_seq seed{1};
        std::mt19937 random(seed);
        std::uniform_real_distribution<float> unit(-1.f, 1.f);
        const auto randomVector = [&](float scale) {
            return glm::vec3(unit(random), unit(random), unit(random)) * scale;
        };
        int outside = 0;
        for (int pose = 0; pose < 200; ++pose)
        {
            for (const Node* joint : {rig.Joint0, rig.Joint1})
            {
                TransformComponent* transform = joint->GetComponent<TransformComponent>();
                transform->SetPosition(randomVector(3.f));
                transform->SetRotationEuler(randomVector(3.f));
                // Also mirrored, and now and then flattened
                transform->SetScale(pose % 20 == 0 ? glm::vec3(0.f) : randomVector(1.5f));
            }
            const SkinPalette palette = rig.Palette();
            const WorldBox box = SkinPose::GetBounds(rig.Mesh(), palette, rig.MeshWorld());
            for (size_t vertex = 0; vertex < rig.Data.GetVertexCount(); ++vertex)
            {
                outside += Contains(box, SkinVertex(rig.Data, vertex, palette, rig.MeshWorld())) ? 0 : 1;
            }
        }
        CHECK(outside == 0);
    }
    ECS::Shutdown();
}

static void TestSkinPoseBoundsJointBoxes()
{
    ECS::Shutdown();
    {
        const SkinRig rig;
        // A box per joint with vertices: a joint no vertex follows doesn't widen the bounds
        CHECK(rig.Mesh().GetJointBoxes().size() == 2);
        MeshData oneJoint = rig.Data;
        for (size_t vertex = 0; vertex < oneJoint.GetVertexCount(); ++vertex)
        {
            oneJoint.JointIndices[vertex] = glm::vec4(0.f, 1.f, 0.f, 0.f); // Joint 1 with weight 0
            oneJoint.JointWeights[vertex] = glm::vec4(1.f, 0.f, 0.f, 0.f);
        }
        rig.MeshNode->GetComponent<MeshComponent>()->SetMeshData(oneJoint);
        CHECK(rig.Mesh().GetJointBoxes().size() == 1 && rig.Mesh().GetJointBoxes()[0].Joint == 0);

        // An index past the skin takes the mesh node's matrix, in the bounds too
        rig.MeshNode->GetComponent<TransformComponent>()->SetPosition({0.f, 0.f, 4.f});
        MeshData past = rig.Data;
        past.JointIndices[0] = glm::vec4(7.f, 0.f, 0.f, 0.f);
        rig.MeshNode->GetComponent<MeshComponent>()->SetMeshData(past);
        const SkinPalette palette = rig.Palette();
        const WorldBox box = SkinPose::GetBounds(rig.Mesh(), palette, rig.MeshWorld());
        CHECK(Contains(box, glm::vec3(rig.MeshWorld() * glm::vec4(past.Positions[0], 1.f))));
    }
    ECS::Shutdown();
}

static void TestSkinPoseBoundsSmallAndRigidMesh()
{
    ECS::Shutdown();
    {
        SkinRig rig;
        // A mesh of one vertex
        MeshData point;
        point.Positions = {{0.f, 2.f, 0.f}};
        point.JointIndices = {{1.f, 0.f, 0.f, 0.f}};
        point.JointWeights = {{1.f, 0.f, 0.f, 0.f}};
        rig.MeshNode->GetComponent<MeshComponent>()->SetMeshData(point);
        const SkinPalette posed = rig.Palette();
        CHECK(Contains(
            SkinPose::GetBounds(rig.Mesh(), posed, rig.MeshWorld()), SkinVertex(point, 0, posed, rig.MeshWorld())
        ));

        // Only a skinned mesh has a posed box
        const SkinPose pose = SkinPose::Collect();
        CHECK(pose.FindWorldBox(rig.Mesh()).has_value());
        MeshData rigid = rig.Data;
        rigid.JointIndices.clear();
        rigid.JointWeights.clear();
        rig.MeshNode->GetComponent<MeshComponent>()->SetMeshData(rigid);
        CHECK(!pose.FindWorldBox(rig.Mesh()).has_value());
        rig.MeshNode->GetComponent<MeshComponent>()->SetMeshData(rig.Data);
        auto huge = std::make_shared<Skin>();
        huge->InverseBindMatrices.assign(MAX_SKIN_JOINTS + 1, glm::mat4(1.f));
        rig.MeshNode->GetComponent<SkinnedMeshComponent>()->SetSkin(huge);
        CHECK(!pose.FindWorldBox(rig.Mesh()).has_value());
        rig.MeshNode->GetComponent<SkinnedMeshComponent>()->SetSkin(nullptr);
        CHECK(!pose.FindWorldBox(rig.Mesh()).has_value());
        rig.MeshNode->RemoveComponent<SkinnedMeshComponent>();
        CHECK(!pose.FindWorldBox(rig.Mesh()).has_value());
    }
    ECS::Shutdown();
}

static void TestSkinPoseWinding()
{
    ECS::Shutdown();
    {
        const SkinRig rig;
        CHECK(!rig.Palette().Mirrored);
        rig.Root->GetComponent<TransformComponent>()->SetScale({-1.f, 1.f, 1.f});
        CHECK(rig.Palette().Mirrored);
        rig.Joint0->GetComponent<TransformComponent>()->SetScale({-1.f, 1.f, 1.f});
        CHECK(!rig.Palette().Mirrored); // Mirrored twice
    }
    ECS::Shutdown();
}

// Two top joints side by side: the lowest node above both decides the winding, not one of them
static void TestSkinPoseWindingSiblings()
{
    for (const size_t mirrored : {0, 1})
    {
        ECS::Shutdown();
        {
            const Unique<Node> root = Node::Create("Root");
            root->AddComponent<TransformComponent>();
            auto skin = std::make_shared<Skin>();
            skin->InverseBindMatrices = {glm::mat4(1.f), glm::mat4(1.f)};
            const std::array<Node*, 2> joints = {root->CreateChild("A"), root->CreateChild("B")};
            for (unsigned int i = 0; i < joints.size(); ++i)
            {
                joints[i]->AddComponent<TransformComponent>();
                joints[i]->AddComponent<JointComponent>()->AddBinding({skin, i});
            }
            joints[mirrored]->GetComponent<TransformComponent>()->SetScale({-1.f, 1.f, 1.f});
            CHECK(!SkinPose::Collect().GetPalette(*skin, glm::mat4(1.f)).Mirrored);

            root->GetComponent<TransformComponent>()->SetScale({-1.f, 1.f, 1.f});
            CHECK(SkinPose::Collect().GetPalette(*skin, glm::mat4(1.f)).Mirrored);
        }
    }
    ECS::Shutdown();
}

std::vector<TestCase> GetSkinningTests()
{
    return {
        {"MeshDataJoints", TestMeshDataJoints},
        {"SkinPosePalette", TestSkinPosePalette},
        {"SkinPoseBounds", TestSkinPoseBounds},
        {"SkinPoseBoundsJointBoxes", TestSkinPoseBoundsJointBoxes},
        {"SkinPoseBoundsSmallAndRigidMesh", TestSkinPoseBoundsSmallAndRigidMesh},
        {"SkinPoseWinding", TestSkinPoseWinding},
        {"SkinPoseWindingSiblings", TestSkinPoseWindingSiblings},
    };
}
