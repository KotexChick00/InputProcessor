#include "../EditorTests.hpp"
#include "../EditorTestHelpers.hpp"

using namespace CoreEngine;
using namespace Editor;

// -----------------------------------------------------------------------------
// ViewportPicker
// -----------------------------------------------------------------------------

// Two cubes in front of a camera. The far one is created first.
struct TwoCubes
{
    glm::vec2 Viewport{800.0f, 600.0f};
    Unique<Node> Root = Node::Create("Scene");
    const CameraComponent& Camera =
        *MakeCamera(*Root, glm::vec3(0, 0, 10), glm::vec3(0), Viewport.x / Viewport.y)->GetComponent<CameraComponent>();
    Node* FarCube = MakeCube(*Root, "Far", glm::vec3(0, 0, -5));
    Node* NearCube = MakeCube(*Root, "Near", glm::vec3(0));
    glm::vec2 Center = Viewport * 0.5f;
};

static void TestViewportPicker()
{
    {
        const TwoCubes scene;
        const auto& [viewport, root, camera, farCube, nearCube, center] = scene;

        CHECK(
            NearlyEqual(ToScreen(camera, glm::vec3(0), viewport).x, center.x) &&
            NearlyEqual(ToScreen(camera, glm::vec3(0), viewport).y, center.y)
        );
        CHECK(ViewportPicker::Pick(*root, camera, center, viewport) == nearCube);
        CHECK(ViewportPicker::Pick(*root, camera, glm::vec2(5.0f, 5.0f), viewport) == nullptr);

        // A disabled mesh can't be picked, an empty viewport picks nothing.
        nearCube->GetComponent<MeshComponent>()->SetEnabled(false);
        CHECK(ViewportPicker::Pick(*root, camera, center, viewport) == farCube);
        nearCube->GetComponent<MeshComponent>()->SetEnabled(true);
        CHECK(ViewportPicker::Pick(*root, camera, center, glm::vec2(0.0f)) == nullptr);
    }
    ECS::Shutdown();
}

static void TestViewportPickerTransforms()
{
    {
        const TwoCubes scene;
        const auto& [viewport, root, camera, farCube, nearCube, center] = scene;

        // The box follows the node's translation and scale (tested in the node's own space).
        const glm::vec2 right = ToScreen(camera, glm::vec3(1.5f, 0, 0), viewport);
        CHECK(ViewportPicker::Pick(*root, camera, right, viewport) == nullptr);
        nearCube->GetComponent<TransformComponent>()->SetScale(glm::vec3(4.0f, 1.0f, 1.0f));
        CHECK(ViewportPicker::Pick(*root, camera, right, viewport) == nearCube);
        // A mesh flattened by a scale of 0 is picked where it is drawn, not everywhere.
        nearCube->GetComponent<TransformComponent>()->SetScale(glm::vec3(1.0f, 1.0f, 0.0f));
        CHECK(ViewportPicker::Pick(*root, camera, center, viewport) == nearCube);
        CHECK(ViewportPicker::Pick(*root, camera, glm::vec2(5.0f, 5.0f), viewport) == nullptr);
        nearCube->GetComponent<TransformComponent>()->SetScale(1.0f);
        nearCube->GetComponent<TransformComponent>()->SetPosition(glm::vec3(3.0f, 0, 0));
        CHECK(
            ViewportPicker::Pick(*root, camera, ToScreen(camera, glm::vec3(3.0f, 0, 0), viewport), viewport) == nearCube
        );
        CHECK(ViewportPicker::Pick(*root, camera, center, viewport) == farCube);

        // A child follows its parent.
        Node* parent = root->CreateChild("Parent");
        parent->AddComponent<TransformComponent>(glm::vec3(0.0f, 2.0f, 0.0f));
        Node* child = MakeCube(*parent, "Child", glm::vec3(0.0f, 1.0f, 0.0f));
        CHECK(
            ViewportPicker::Pick(*root, camera, ToScreen(camera, glm::vec3(0.0f, 3.0f, 0.0f), viewport), viewport) ==
            child
        );
    }
    ECS::Shutdown();
}

static void TestViewportPickerRays()
{
    {
        const TwoCubes scene;
        const auto& [viewport, root, camera, farCube, nearCube, center] = scene;

        // Rays and projection.
        glm::vec3 origin;
        glm::vec3 direction;
        CHECK(!ViewportPicker::GetMouseRay(camera, center, glm::vec2(0.0f, 100.0f), origin, direction));
        CHECK(ViewportPicker::GetMouseRay(camera, center, viewport, origin, direction));
        CHECK(NearlyEqual(glm::length(direction), 1.0f) && NearlyEqual(direction, glm::vec3(0, 0, -1)));

        const glm::vec3 point(1.0f, 2.0f, -3.0f);
        CHECK(ViewportPicker::GetMouseRay(camera, ToScreen(camera, point, viewport), viewport, origin, direction));
        CHECK(glm::length(glm::cross(point - origin, direction)) < 1e-2f); // The ray passes through the point
        glm::vec2 screen;
        CHECK(!ViewportPicker::WorldToScreen(camera, glm::vec3(0, 0, 20), viewport, screen)); // Behind the camera
    }
    ECS::Shutdown();
}

// A flat mesh (the ground plane) is hit seen from above; a mesh without a TransformComponent sits at the origin.
static void TestViewportPickerFlatMesh()
{
    const glm::vec2 viewport(800.0f, 600.0f);
    {
        Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, glm::vec3(0, 5, 5), glm::vec3(0), viewport.x / viewport.y);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();
        Node* ground = root->CreateChild("Ground");
        NodePresets::Apply(*ground, NodePreset::Plane);
        CHECK(ViewportPicker::Pick(*root, camera, viewport * 0.5f, viewport) == ground);

        Node* plain = root->CreateChild("Plain");
        plain->AddComponent<MeshComponent>(MeshPrimitives::MakeCube());
        ground->GetComponent<MeshComponent>()->SetEnabled(false);
        CHECK(ViewportPicker::Pick(*root, camera, viewport * 0.5f, viewport) == plain);
    }
    ECS::Shutdown();
}

// With the camera in the box of a room, what is in the room is picked; the room only where nothing else is hit.
static void TestViewportPickerFromInside()
{
    const glm::vec2 viewport(800.0f, 600.0f);
    {
        const Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, glm::vec3(0, 0, 5), glm::vec3(0), viewport.x / viewport.y);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();
        const Node* room = MakeCube(*root, "Room", glm::vec3(0));
        room->GetComponent<TransformComponent>()->SetScale(20.0f);
        const Node* chair = MakeCube(*root, "Chair", glm::vec3(0));

        CHECK(ViewportPicker::Pick(*root, camera, viewport * 0.5f, viewport) == chair);
        CHECK(ViewportPicker::Pick(*root, camera, glm::vec2(5.0f, 5.0f), viewport) == room);
    }
    ECS::Shutdown();
}

static void TestFrameStatistics()
{
    FrameStatistics statistics(0.5f);

    // Nothing is reported before the interval is covered.
    CHECK(!statistics.AddFrame(0.1f));
    CHECK(statistics.GetFramesPerSecond() == 0.0f);
    CHECK(!statistics.AddFrame(0.1f));
    CHECK(!statistics.AddFrame(0.1f));
    CHECK(!statistics.AddFrame(0.1f));

    // 5 frames of 0.1 s: 10 FPS, 100 ms.
    CHECK(statistics.AddFrame(0.1f));
    CHECK(NearlyEqual(statistics.GetFramesPerSecond(), 10.0f, 0.01f));
    CHECK(NearlyEqual(statistics.GetFrameMilliseconds(), 100.0f, 0.01f));
    CHECK(statistics.Format() == "10.0 FPS (100.00 ms)");

    // The next report starts from zero; frames of different length are averaged by total time.
    CHECK(!statistics.AddFrame(0.25f));
    CHECK(statistics.AddFrame(0.25f));
    CHECK(NearlyEqual(statistics.GetFramesPerSecond(), 4.0f, 0.01f));

    // A long frame alone covers the interval; a negative one is ignored.
    CHECK(!statistics.AddFrame(-1.0f));
    CHECK(statistics.AddFrame(2.0f));
    CHECK(NearlyEqual(statistics.GetFrameMilliseconds(), 2000.0f, 0.01f));

    // Zero-length frames never divide by zero.
    FrameStatistics idle(0.0f);
    CHECK(!idle.AddFrame(0.0f));
    CHECK(idle.GetFramesPerSecond() == 0.0f);
}

// A skinned mesh is picked where its joints put it, not where its bind pose or its own node are.
static void TestViewportPickerSkinned()
{
    const glm::vec2 viewport(800.0f, 600.0f);
    {
        const Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, {0, 1.5f, 10}, {0, 1.5f, 0}, viewport.x / viewport.y);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();
        const SkinnedStrip strip = MakeSkinnedStrip(*root);
        const auto pick = [&](const glm::vec3& point) {
            return ViewportPicker::Pick(*root, camera, ToScreen(camera, point, viewport), viewport);
        };

        CHECK(pick({0, 2.5f, 0}) == strip.Mesh);
        strip.Turn(90);
        CHECK(pick({-1.5f, 1, 0}) == strip.Mesh);
        CHECK(pick({0, 2.5f, 0}) == nullptr);
        // Without the skin the mesh is where its node is
        strip.Mesh->GetComponent<SkinnedMeshComponent>()->Disable();
        CHECK(pick({-1.5f, 1, 0}) == nullptr);
    }
    ECS::Shutdown();
}

// The box that is picked is the turned one, not the box around it along the world's axes.
static void TestViewportPickerTurnedAndBehind()
{
    const glm::vec2 viewport(800.0f, 800.0f);
    {
        const Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, {0, 0, 10}, {0, 0, 0}, 1.0f);
        CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();
        const Node* cube = MakeCube(*root, "Cube", glm::vec3(0));
        cube->GetComponent<TransformComponent>()->SetRotationEuler({0, 0, glm::radians(45.0f)});
        const auto pick = [&](const glm::vec3& point) {
            return ViewportPicker::Pick(*root, camera, ToScreen(camera, point, viewport), viewport);
        };

        // Seen from the front a diamond with its corners 0.707 from the middle
        CHECK(pick({0, 0.65f, 0.5f}) == cube);
        CHECK(pick({0.6f, 0.6f, 0}) == nullptr);

        // Behind the camera: the line of the ray meets it, the ray doesn't
        const glm::vec2 corner(100.0f, 100.0f);
        glm::vec3 origin;
        glm::vec3 direction;
        CHECK(ViewportPicker::GetMouseRay(camera, corner, viewport, origin, direction));
        MakeCube(*root, "Behind", origin - direction * 5.0f);
        CHECK(ViewportPicker::Pick(*root, camera, corner, viewport) == nullptr);

        // Orthographic: the rays are parallel, so a far cube is where its x and y say
        camera.SetOrthographic(8.0f, 0.1f, 100.0f);
        const Node* distant = MakeCube(*root, "Far", {2, 0, -20});
        CHECK(pick({2, 0, 0}) == distant);
    }
    ECS::Shutdown();
}

std::vector<TestCase> GetViewportTests()
{
    return {
        {"FrameStatistics", TestFrameStatistics},
        {"ViewportPicker", TestViewportPicker},
        {"ViewportPickerTransforms", TestViewportPickerTransforms},
        {"ViewportPickerRays", TestViewportPickerRays},
        {"ViewportPickerFlatMesh", TestViewportPickerFlatMesh},
        {"ViewportPickerFromInside", TestViewportPickerFromInside},
        {"ViewportPickerSkinned", TestViewportPickerSkinned},
        {"ViewportPickerTurnedAndBehind", TestViewportPickerTurnedAndBehind},
    };
}
