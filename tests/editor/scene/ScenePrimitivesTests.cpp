#include "../EditorTests.hpp"
#include "../EditorTestHelpers.hpp"

using namespace CoreEngine;
using namespace Editor;

// -----------------------------------------------------------------------------
// MeshPrimitives
// -----------------------------------------------------------------------------

static void CheckPrimitive(
    PrimitiveShape shape, const glm::vec3& expectedMin, const glm::vec3& expectedMax, bool closedSolid
)
{
    const MeshData mesh = MeshPrimitives::Make(shape);
    const size_t vertexCount = mesh.GetVertexCount();
    CHECK(GetPrimitiveShapeName(shape) != nullptr && std::string_view(GetPrimitiveShapeName(shape)) != "Unknown");
    CHECK(mesh.IsValid() && vertexCount > 0);
    CHECK(
        mesh.Normals.size() == vertexCount && mesh.TextureCoordinates.size() == vertexCount &&
        mesh.Colors.size() == vertexCount
    );
    CHECK(!mesh.Indices.empty() && mesh.Indices.size() % 3 == 0);

    glm::vec3 minimum(std::numeric_limits<float>::max());
    glm::vec3 maximum(std::numeric_limits<float>::lowest());
    for (const glm::vec3& position : mesh.Positions)
    {
        minimum = glm::min(minimum, position);
        maximum = glm::max(maximum, position);
    }
    CHECK(NearlyEqual(minimum, expectedMin) && NearlyEqual(maximum, expectedMax));

    int badNormals = 0;
    for (const glm::vec3& normal : mesh.Normals)
    {
        badNormals += NearlyEqual(glm::length(normal), 1.0f) ? 0 : 1;
    }
    CHECK(badNormals == 0);

    // Counter-clockwise seen from outside: the face normal points away from the center (solids) or up (plane),
    // and agrees with the vertex normals.
    int wrongWinding = 0;
    int wrongNormals = 0;
    for (size_t i = 0; i + 2 < mesh.Indices.size(); i += 3)
    {
        const unsigned int ia = mesh.Indices[i];
        const unsigned int ib = mesh.Indices[i + 1];
        const unsigned int ic = mesh.Indices[i + 2];
        const glm::vec3 faceNormal =
            glm::cross(mesh.Positions[ib] - mesh.Positions[ia], mesh.Positions[ic] - mesh.Positions[ia]);
        if (glm::length(faceNormal) < 1e-6f)
        {
            // Degenerate triangle at a pole of the sphere: its area is float noise (sin(pi) isn't exactly 0), so its
            // direction means nothing. The smallest real triangle is about 1e-3.
            continue;
        }
        const glm::vec3 centroid = (mesh.Positions[ia] + mesh.Positions[ib] + mesh.Positions[ic]) / 3.0f;
        if (closedSolid ? glm::dot(faceNormal, centroid) < -1e-6f
                        : glm::dot(glm::normalize(faceNormal), glm::vec3(0, 1, 0)) < 0.99f)
        {
            ++wrongWinding;
        }
        for (unsigned int index : {ia, ib, ic})
        {
            wrongNormals += glm::dot(glm::normalize(faceNormal), mesh.Normals[index]) > 0.0f ? 0 : 1;
        }
    }
    CHECK(wrongWinding == 0);
    CHECK(wrongNormals == 0);
}

static void TestMeshPrimitives()
{
    CheckPrimitive(PrimitiveShape::Cube, glm::vec3(-0.5f), glm::vec3(0.5f), true);
    CheckPrimitive(PrimitiveShape::Plane, glm::vec3(-0.5f, 0.0f, -0.5f), glm::vec3(0.5f, 0.0f, 0.5f), false);
    CheckPrimitive(PrimitiveShape::Sphere, glm::vec3(-0.5f), glm::vec3(0.5f), true);
    CheckPrimitive(PrimitiveShape::Cylinder, glm::vec3(-0.5f), glm::vec3(0.5f), true);

    // Make() dispatches to the shape, and every shape is a different mesh.
    CHECK(MeshPrimitives::Make(PrimitiveShape::Cube).GetVertexCount() == MeshPrimitives::MakeCube().GetVertexCount());
    CHECK(MeshPrimitives::Make(PrimitiveShape::Plane).GetVertexCount() == MeshPrimitives::MakePlane().GetVertexCount());
    CHECK(MeshPrimitives::MakeSphere(8, 4).GetVertexCount() < MeshPrimitives::MakeSphere(32, 16).GetVertexCount());
    CHECK(MeshPrimitives::MakeSphere(8, 4).IsValid() && MeshPrimitives::MakeCylinder(6).IsValid());
}

// A solid is closed: every edge is shared by two triangles running it in opposite directions. Positions are compared
// exactly, because an exported file (STL) has nothing but them to join its triangles.
static void CheckClosed(const MeshData& mesh)
{
    using Point = std::array<float, 3>;
    std::map<std::pair<Point, Point>, int> edges;
    for (size_t i = 0; i + 2 < mesh.Indices.size(); i += 3)
    {
        std::array<Point, 3> corners{};
        for (size_t corner = 0; corner < 3; ++corner)
        {
            const glm::vec3& position = mesh.Positions[mesh.Indices[i + corner]];
            corners[corner] = {position.x, position.y, position.z};
        }
        // A triangle collapsed at a pole of the sphere has no edge of its own.
        if (corners[0] == corners[1] || corners[1] == corners[2] || corners[2] == corners[0])
        {
            continue;
        }
        for (size_t corner = 0; corner < 3; ++corner)
        {
            ++edges[{corners[corner], corners[(corner + 1) % 3]}];
        }
    }

    int openEdges = 0;
    for (const auto& [edge, uses] : edges)
    {
        const auto opposite = edges.find({edge.second, edge.first});
        openEdges += opposite != edges.end() && opposite->second == uses ? 0 : 1;
    }
    CHECK(!edges.empty());
    CHECK(openEdges == 0);
}

static void TestMeshPrimitivesClosed()
{
    CheckClosed(MeshPrimitives::MakeCube());
    CheckClosed(MeshPrimitives::MakeSphere());
    CheckClosed(MeshPrimitives::MakeSphere(7, 5));
    CheckClosed(MeshPrimitives::MakeCylinder());
    CheckClosed(MeshPrimitives::MakeCylinder(13));
}

// A normal map picked in the Inspector works on the primitives: they have tangents along their texture coordinates.
static void TestMeshPrimitivesTangents()
{
    for (const PrimitiveShape shape :
         {PrimitiveShape::Cube, PrimitiveShape::Plane, PrimitiveShape::Sphere, PrimitiveShape::Cylinder})
    {
        const MeshData mesh = MeshPrimitives::Make(shape);
        CHECK(mesh.IsValid() && mesh.Tangents.size() == mesh.GetVertexCount());
        if (mesh.Tangents.size() != mesh.GetVertexCount())
        {
            continue;
        }

        int wrongTangents = 0;
        for (size_t i = 0; i + 2 < mesh.Indices.size(); i += 3)
        {
            const unsigned int corners[3] = {mesh.Indices[i], mesh.Indices[i + 1], mesh.Indices[i + 2]};
            const glm::vec3 edge1 = mesh.Positions[corners[1]] - mesh.Positions[corners[0]];
            const glm::vec3 edge2 = mesh.Positions[corners[2]] - mesh.Positions[corners[0]];
            const glm::vec2 uv1 = mesh.TextureCoordinates[corners[1]] - mesh.TextureCoordinates[corners[0]];
            const glm::vec2 uv2 = mesh.TextureCoordinates[corners[2]] - mesh.TextureCoordinates[corners[0]];
            const float area = uv1.x * uv2.y - uv2.x * uv1.y;
            if (glm::length(glm::cross(edge1, edge2)) < 1e-6f || std::fabs(area) < 1e-10f)
            {
                continue; // Degenerate triangle at a pole of the sphere
            }
            const glm::vec3 alongU = (edge1 * uv2.y - edge2 * uv1.y) / area;
            const glm::vec3 alongV = (edge2 * uv1.x - edge1 * uv2.x) / area;
            for (unsigned int index : corners)
            {
                const glm::vec3 tangent(mesh.Tangents[index]);
                const glm::vec3 bitangent = glm::cross(mesh.Normals[index], tangent) * mesh.Tangents[index].w;
                const bool correct = NearlyEqual(glm::length(tangent), 1.0f) && glm::dot(tangent, alongU) > 0.0f &&
                    glm::dot(bitangent, alongV) > 0.0f;
                wrongTangents += correct ? 0 : 1;
            }
        }
        CHECK(wrongTangents == 0);
    }
}

// -----------------------------------------------------------------------------
// NodePresets
// -----------------------------------------------------------------------------

// A scene with one node of each preset, named after it.
static Unique<Node> MakeSceneOfPresets()
{
    Unique<Node> root = Node::Create("Scene");
    for (int i = 0; i < static_cast<int>(NodePreset::Count); ++i)
    {
        const NodePreset preset = static_cast<NodePreset>(i);
        NodePresets::Apply(*root->CreateChild(GetNodePresetName(preset)), preset);
    }
    return root;
}

static void TestNodePresets()
{
    {
        Unique<Node> root = Node::Create("Scene");
        std::set<std::string> names;
        for (int i = 0; i < static_cast<int>(NodePreset::Count); ++i)
        {
            const NodePreset preset = static_cast<NodePreset>(i);
            names.insert(GetNodePresetName(preset));

            Node* node = root->CreateChild(GetNodePresetName(preset));
            NodePresets::Apply(*node, preset);
            CHECK(node->HasComponent<TransformComponent>());

            const bool isPrimitive = preset == NodePreset::Cube || preset == NodePreset::Plane ||
                preset == NodePreset::Sphere || preset == NodePreset::Cylinder;
            CHECK(node->HasComponent<MeshComponent>() == isPrimitive);
            CHECK(node->HasComponent<MeshMaterialComponent>() == isPrimitive);
            // The shape is known from the mesh: it is the one MeshPrimitives makes for the preset.
            if (isPrimitive)
            {
                const PrimitiveShape shape = preset == NodePreset::Cube ? PrimitiveShape::Cube
                    : preset == NodePreset::Plane                       ? PrimitiveShape::Plane
                    : preset == NodePreset::Sphere
                    ? PrimitiveShape::Sphere
                    : PrimitiveShape::Cylinder;
                const MeshData expected = MeshPrimitives::Make(shape);
                const MeshComponent* mesh = node->GetComponent<MeshComponent>();
                CHECK(mesh->GetVertexCount() == expected.GetVertexCount());
                CHECK(mesh->GetIndexCount() == expected.GetIndexCount());
            }
            CHECK(node->HasComponent<DirectionalLightComponent>() == (preset == NodePreset::DirectionalLight));
            CHECK(node->HasComponent<PointLightComponent>() == (preset == NodePreset::PointLight));
            CHECK(node->HasComponent<SpotLightComponent>() == (preset == NodePreset::SpotLight));
            CHECK(node->HasComponent<CameraComponent>() == (preset == NodePreset::Camera));
        }
        CHECK(names.size() == static_cast<size_t>(NodePreset::Count)); // Names are unique
    }
    ECS::Shutdown();
}

static void TestNodePresetsShapes()
{
    {
        const Unique<Node> root = MakeSceneOfPresets();

        // A primitive: its own mesh and an opaque Phong material.
        Node* sphere = root->FindChild("Sphere");
        CHECK(sphere != nullptr);
        CHECK(sphere->GetComponent<MeshComponent>()->GetVertexCount() == MeshPrimitives::MakeSphere().GetVertexCount());
        const PhongMaterialData* material =
            sphere->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>();
        CHECK(material != nullptr && NearlyEqual(material->Diffuse.Alpha, 1.0f));

        // The plane is 5 m wide in its mesh, not in its scale: a scale would stretch every node placed under it.
        Node* plane = root->FindChild("Plane");
        CHECK(NearlyEqual(plane->GetComponent<TransformComponent>()->GetScale(), glm::vec3(1.0f)));
        glm::vec3 minimum;
        glm::vec3 maximum;
        CHECK(NodeBounds::GetWorldBounds(*plane, minimum, maximum));
        CHECK(NearlyEqual(minimum, glm::vec3(-2.5f, 0.0f, -2.5f)) && NearlyEqual(maximum, glm::vec3(2.5f, 0.0f, 2.5f)));
        const Node* cubeOnPlane = MakeCube(*plane, "Cube", glm::vec3(0.0f));
        CHECK(NodeBounds::GetWorldBounds(*cubeOnPlane, minimum, maximum));
        CHECK(NearlyEqual(maximum - minimum, glm::vec3(1.0f)));
    }
    ECS::Shutdown();
}

static void TestNodePresetsAim()
{
    {
        const Unique<Node> root = MakeSceneOfPresets();

        // Lights shine down; the camera looks at the middle of the scene.
        CHECK(root->FindChild("Directional Light")->GetComponent<TransformComponent>()->GetForward().y < -0.5f);
        CHECK(NearlyEqual(
            root->FindChild("Spot Light")->GetComponent<TransformComponent>()->GetForward(),
            glm::vec3(0.0f, -1.0f, 0.0f)
        ));
        const Node* camera = root->FindChild("Camera");
        CHECK(NearlyEqual(camera->GetComponent<CameraComponent>()->GetFovY(), glm::radians(60.0f)));
        CHECK(NearlyEqual(
            camera->GetComponent<TransformComponent>()->GetForward(), glm::normalize(glm::vec3(0.0f, -1.0f, -5.0f))
        ));
    }
    ECS::Shutdown();
}

static void TestNodePresetsPrimitiveColor()
{
    {
        const Unique<Node> root = Node::Create("Scene");

        // AddPrimitiveMesh with a color.
        Node* colored = root->CreateChild("Colored");
        colored->AddComponent<TransformComponent>();
        NodePresets::AddPrimitiveMesh(*colored, PrimitiveShape::Cylinder, ColorRGBA(0.1f, 0.2f, 0.3f));
        const PhongMaterialData* coloredMaterial =
            colored->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>();
        CHECK(coloredMaterial != nullptr && NearlyEqual(coloredMaterial->Diffuse.Green, 0.2f));
    }
    ECS::Shutdown();
}

// The default scene: a ground, a cube, a sphere and a sun.
static void TestNodePresetsDefaultScene()
{
    {
        Unique<Node> root = Node::Create("Scene");
        NodePresets::CreateDefaultScene(*root);
        CHECK(root->GetChildCount() == 4);
        CHECK(root->GetChild(0)->GetName() == "Ground" && root->GetChild(1)->GetName() == "Cube");
        CHECK(root->GetChild(2)->GetName() == "Sphere" && root->GetChild(3)->GetName() == "Directional Light");
        CHECK(NearlyEqual(
            root->GetChild(0)->GetComponent<TransformComponent>()->GetScale(), glm::vec3(20.0f, 1.0f, 20.0f)
        ));
        CHECK(NearlyEqual(
            root->GetChild(1)->GetComponent<TransformComponent>()->GetPosition(), glm::vec3(-1.0f, 0.5f, 0.0f)
        ));
        CHECK(root->GetChild(3)->HasComponent<DirectionalLightComponent>());
    }
    ECS::Shutdown();
}

// -----------------------------------------------------------------------------
// NodeBounds / ModelImport (File > Open Model)
// -----------------------------------------------------------------------------

static void TestNodeBounds()
{
    {
        Unique<Node> root = Node::Create("Scene");
        glm::vec3 minimum(7.0f);
        glm::vec3 maximum(7.0f);

        // Nothing to bound: the outputs stay as they were.
        CHECK(!NodeBounds::GetWorldBounds(*root, minimum, maximum));
        CHECK(NearlyEqual(minimum, glm::vec3(7.0f)) && NearlyEqual(maximum, glm::vec3(7.0f)));

        // A moved and scaled cube.
        Node* cube = MakeCube(*root, "Cube", glm::vec3(1.0f, 2.0f, 3.0f));
        cube->GetComponent<TransformComponent>()->SetScale(2.0f);
        CHECK(NodeBounds::GetWorldBounds(*cube, minimum, maximum));
        CHECK(NearlyEqual(minimum, glm::vec3(0.0f, 1.0f, 2.0f)) && NearlyEqual(maximum, glm::vec3(2.0f, 3.0f, 4.0f)));

        // Turned 45 degrees around Y: every vertex is placed, so the box is the turned cube's box.
        cube->GetComponent<TransformComponent>()->SetScale(1.0f);
        cube->GetComponent<TransformComponent>()->SetRotationEuler(glm::vec3(0.0f, glm::radians(45.0f), 0.0f));
        CHECK(NodeBounds::GetWorldBounds(*cube, minimum, maximum));
        CHECK(
            NearlyEqual(minimum.x, 1.0f - 0.70711f) && NearlyEqual(maximum.z, 3.0f + 0.70711f) &&
            NearlyEqual(maximum.y, 2.5f)
        );

        // A group is bounded by the meshes below it (and its own transform), a disabled mesh doesn't count.
        Node* group = root->CreateChild("Group");
        group->AddComponent<TransformComponent>(glm::vec3(0.0f, 10.0f, 0.0f));
        MakeCube(*group, "A", glm::vec3(-2.0f, 0.0f, 0.0f));
        Node* hidden = MakeCube(*group, "B", glm::vec3(50.0f, 0.0f, 0.0f));
        hidden->GetComponent<MeshComponent>()->SetEnabled(false);
        MakeCube(*group, "C", glm::vec3(2.0f, 0.0f, 0.0f));
        CHECK(NodeBounds::GetWorldBounds(*group, minimum, maximum));
        CHECK(
            NearlyEqual(minimum, glm::vec3(-2.5f, 9.5f, -0.5f)) && NearlyEqual(maximum, glm::vec3(2.5f, 10.5f, 0.5f))
        );
        CHECK(!NodeBounds::GetWorldBounds(*root->CreateChild("Empty"), minimum, maximum));
    }
    ECS::Shutdown();
}

std::vector<TestCase> GetScenePrimitivesTests()
{
    return {
        {"MeshPrimitives", TestMeshPrimitives},
        {"MeshPrimitivesClosed", TestMeshPrimitivesClosed},
        {"MeshPrimitivesTangents", TestMeshPrimitivesTangents},
        {"NodePresets", TestNodePresets},
        {"NodePresetsShapes", TestNodePresetsShapes},
        {"NodePresetsAim", TestNodePresetsAim},
        {"NodePresetsPrimitiveColor", TestNodePresetsPrimitiveColor},
        {"NodePresetsDefaultScene", TestNodePresetsDefaultScene},
        {"NodeBounds", TestNodeBounds},
    };
}
