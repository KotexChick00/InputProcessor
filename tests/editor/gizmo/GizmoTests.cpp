#include "../EditorTests.hpp"
#include "../EditorTestHelpers.hpp"

using namespace CoreEngine;
using namespace Editor;

// Same rotation, component by component (a quaternion and its negative are the same rotation). Not by the dot product,
// which is all but flat for close rotations: above 0.9999 are rotations up to 1.6 degrees apart.
static bool SameRotation(const glm::quat& a, const glm::quat& b)
{
    const float sign = glm::dot(a, b) < 0.0f ? -1.0f : 1.0f;
    const glm::vec4 difference(a.x - sign * b.x, a.y - sign * b.y, a.z - sign * b.z, a.w - sign * b.w);
    return glm::all(glm::lessThan(glm::abs(difference), glm::vec4(1e-4f)));
}

// -----------------------------------------------------------------------------
// TransformGizmo
// -----------------------------------------------------------------------------

// What the gizmo tests below rely on: a rotation half a degree off is not the same rotation.
static void TestSameRotation()
{
    const glm::vec3 axis(0.0f, 0.0f, 1.0f);
    const glm::quat turn = glm::angleAxis(glm::radians(40.0f), axis);
    CHECK(SameRotation(turn, turn));
    CHECK(SameRotation(turn, -turn)); // The same rotation
    CHECK(!SameRotation(turn, glm::angleAxis(glm::radians(40.5f), axis)));
    CHECK(!SameRotation(turn, glm::angleAxis(glm::radians(41.5f), axis)));
}

// A camera looking at a node at the origin, a gizmo, and where the middle of its red arrow is on the screen.
struct GizmoScene
{
    glm::vec2 Viewport{800.0f, 800.0f};
    glm::vec2 FarAway{5.0f, 5.0f};
    Unique<Node> Root = Node::Create("Scene");
    const CameraComponent& Camera =
        *MakeCamera(*Root, glm::vec3(0, 0, 10), glm::vec3(0), 1.0f)->GetComponent<CameraComponent>();
    Node* Target = Root->CreateChild("Target");
    Node* WithoutTransform = Root->CreateChild("Plain");
    TransformGizmo Gizmo;
    float Size = TransformGizmo::GetScreenScale(Camera, glm::vec3(0));
    glm::vec2 Center = ToScreen(Camera, glm::vec3(0), Viewport);
    glm::vec2 Grab = (Center + ToScreen(Camera, glm::vec3(Size, 0, 0), Viewport)) * 0.5f;

    GizmoScene()
    {
        Target->AddComponent<TransformComponent>();
        Gizmo.Create(RendererConfiguration());
    }
};

static void TestTransformGizmo()
{
    {
        GizmoScene scene;
        auto& [viewport, farAway, root, camera, target, withoutTransform, gizmo, size, center, grab] = scene;

        CHECK(
            GetEditorMeshes().size() == 10 && CountEnabledEditorMeshes() == 0
        ); // 3 arrows, 3 scale arrows, 3 rings, 1 cube

        // Size on screen: perspective grows with the distance, orthographic follows the view height.
        CHECK(NearlyEqual(size, 10.0f * std::tan(glm::radians(30.0f)) * 0.2f));
        CHECK(TransformGizmo::GetScreenScale(camera, glm::vec3(0, 0, -10)) > size);
        {
            Node* orthographic = MakeCamera(*root, glm::vec3(0, 0, 10), glm::vec3(0), 1.0f);
            orthographic->GetComponent<CameraComponent>()->SetOrthographic(8.0f, 0.1f, 100.0f);
            CHECK(NearlyEqual(
                TransformGizmo::GetScreenScale(*orthographic->GetComponent<CameraComponent>(), glm::vec3(0)), 0.8f
            ));
        }

        // Handles shown for the mode, none without a node or a TransformComponent.
        gizmo.Update(target, camera, farAway, viewport);
        CHECK(gizmo.GetMode() == GizmoMode::Translate && CountEnabledEditorMeshes() == 3);
        gizmo.SetMode(GizmoMode::Rotate);
        gizmo.Update(target, camera, farAway, viewport);
        CHECK(CountEnabledEditorMeshes() == 3);
        gizmo.SetMode(GizmoMode::Scale);
        gizmo.Update(target, camera, farAway, viewport);
        CHECK(CountEnabledEditorMeshes() == 4); // 3 scale arrows + the center cube
        gizmo.Update(nullptr, camera, farAway, viewport);
        CHECK(CountEnabledEditorMeshes() == 0);
        gizmo.Update(withoutTransform, camera, farAway, viewport);
        CHECK(CountEnabledEditorMeshes() == 0);
        CHECK(!gizmo.BeginDrag(farAway)); // Nothing under the mouse
    }
    ECS::Shutdown();
}

// Translate along X: grab the middle of the red arrow and pull it to x = 3.
static void TestTransformGizmoTranslate()
{
    {
        GizmoScene scene;
        auto& [viewport, farAway, root, camera, target, withoutTransform, gizmo, size, center, grab] = scene;
        TransformComponent* transform = target->GetComponent<TransformComponent>();

        gizmo.SetMode(GizmoMode::Translate);
        gizmo.Update(target, camera, grab, viewport);
        CHECK(gizmo.BeginDrag(grab) && gizmo.IsDragging());
        gizmo.SetMode(GizmoMode::Rotate); // Refused while dragging
        CHECK(gizmo.GetMode() == GizmoMode::Translate);

        const glm::vec2 destination = ToScreen(camera, glm::vec3(3.0f, 0, 0), viewport);
        gizmo.Drag(destination, false);
        CHECK(NearlyEqual(transform->GetWorldPosition(), glm::vec3(3.0f - size * 0.5f, 0, 0))); // Keeps the grab offset
        gizmo.Drag(destination, true);
        CHECK(NearlyEqual(transform->GetWorldPosition(), glm::vec3(2.5f, 0, 0))); // Snapped to 0.25
        gizmo.EndDrag();
        CHECK(!gizmo.IsDragging());
        gizmo.SetMode(GizmoMode::Translate);

        // Selecting another node while dragging ends the drag.
        transform->SetPosition(glm::vec3(0));
        gizmo.Update(target, camera, grab, viewport);
        CHECK(gizmo.BeginDrag(grab) && gizmo.IsDragging());
        gizmo.Update(withoutTransform, camera, grab, viewport);
        CHECK(!gizmo.IsDragging());
    }
    ECS::Shutdown();
}

static void TestTransformGizmoRotate()
{
    {
        GizmoScene scene;
        auto& [viewport, farAway, root, camera, target, withoutTransform, gizmo, size, center, grab] = scene;
        TransformComponent* transform = target->GetComponent<TransformComponent>();

        // --- Rotate around Z: a point of the blue ring, turned a quarter ---
        gizmo.SetMode(GizmoMode::Rotate);
        transform->SetPosition(glm::vec3(0));
        const float h = size * 0.7071f;
        const glm::vec2 ringPoint = ToScreen(camera, glm::vec3(-h, h, 0), viewport);
        gizmo.Update(target, camera, ringPoint, viewport);
        CHECK(gizmo.BeginDrag(ringPoint));
        gizmo.Drag(ToScreen(camera, glm::vec3(-h, -h, 0), viewport), false); // 135 deg -> 225 deg
        CHECK(SameRotation(transform->GetWorldRotation(), glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 0, 1))));
        const glm::vec2 fortyDegrees = ToScreen(
            camera, size * glm::vec3(std::cos(glm::radians(175.0f)), std::sin(glm::radians(175.0f)), 0.0f), viewport
        );
        gizmo.Drag(fortyDegrees, true);
        CHECK(
            SameRotation(transform->GetWorldRotation(), glm::angleAxis(glm::radians(45.0f), glm::vec3(0, 0, 1)))
        ); // 40 snapped to 15 steps
        gizmo.Drag(fortyDegrees, false);
        CHECK(SameRotation(transform->GetWorldRotation(), glm::angleAxis(glm::radians(40.0f), glm::vec3(0, 0, 1))));
        gizmo.EndDrag();
    }
    ECS::Shutdown();
}

static void TestTransformGizmoScale()
{
    {
        GizmoScene scene;
        auto& [viewport, farAway, root, camera, target, withoutTransform, gizmo, size, center, grab] = scene;
        TransformComponent* transform = target->GetComponent<TransformComponent>();

        // --- Scale: the center cube scales uniformly, an arrow one axis ---
        gizmo.SetMode(GizmoMode::Scale);
        transform->SetRotation(glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        transform->SetScale(1.0f);
        gizmo.Update(target, camera, center, viewport);
        CHECK(gizmo.BeginDrag(center));
        gizmo.Drag(center + glm::vec2(100.0f, 0.0f), false);
        CHECK(NearlyEqual(transform->GetScale(), glm::vec3(2.0f)));
        gizmo.Drag(center + glm::vec2(-500.0f, 0.0f), false);
        CHECK(NearlyEqual(transform->GetScale(), glm::vec3(0.01f), 1e-4f)); // Never zero or negative
        gizmo.EndDrag();

        transform->SetScale(1.0f);
        gizmo.Update(target, camera, grab, viewport);
        CHECK(gizmo.BeginDrag(grab));
        gizmo.Drag(
            ToScreen(camera, glm::vec3(2.0f * size, 0, 0), viewport), false
        ); // The mouse is 4 times farther along the axis than at the grab
        CHECK(NearlyEqual(transform->GetScale(), glm::vec3(4.0f, 1.0f, 1.0f)));
        gizmo.EndDrag();
    }
    ECS::Shutdown();
}

static void TestTransformGizmoScaledParent()
{
    {
        GizmoScene scene;
        auto& [viewport, farAway, root, camera, target, withoutTransform, gizmo, size, center, grab] = scene;

        // --- A child of a scaled and moved parent: the node still goes where the mouse says (world space) ---
        Node* parent = root->CreateChild("Parent");
        parent->AddComponent<TransformComponent>(
            glm::vec3(1.0f, 0.0f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), glm::vec3(2.0f)
        );
        Node* child = parent->CreateChild("Child");
        TransformComponent* childTransform =
            child->AddComponent<TransformComponent>(glm::vec3(0.5f, 0.0f, 0.0f)); // World (2, 0, 0)
        CHECK(NearlyEqual(childTransform->GetWorldPosition(), glm::vec3(2.0f, 0, 0)));

        gizmo.SetMode(GizmoMode::Translate);
        const float childSize = TransformGizmo::GetScreenScale(camera, glm::vec3(2.0f, 0, 0));
        const glm::vec2 childGrab =
            (ToScreen(camera, glm::vec3(2.0f, 0, 0), viewport) +
             ToScreen(camera, glm::vec3(2.0f + childSize, 0, 0), viewport)) *
            0.5f;
        gizmo.Update(child, camera, childGrab, viewport);
        CHECK(gizmo.BeginDrag(childGrab));
        gizmo.Drag(ToScreen(camera, glm::vec3(5.0f, 0, 0), viewport), false);
        CHECK(NearlyEqual(childTransform->GetWorldPosition(), glm::vec3(5.0f - childSize * 0.5f, 0, 0)));
        CHECK(
            NearlyEqual(childTransform->GetPosition().x, (childTransform->GetWorldPosition().x - 1.0f) / 2.0f)
        ); // Local = inverse of the parent
        gizmo.EndDrag();
    }
    ECS::Shutdown();
}

// -----------------------------------------------------------------------------
// SelectionBoundsGizmo / LightGizmo
// -----------------------------------------------------------------------------

static void GetBounds(const MeshComponent& mesh, glm::vec3& minimum, glm::vec3& maximum)
{
    minimum = glm::vec3(std::numeric_limits<float>::max());
    maximum = glm::vec3(std::numeric_limits<float>::lowest());
    for (const glm::vec3& position : mesh.GetMeshData().Positions)
    {
        minimum = glm::min(minimum, position);
        maximum = glm::max(maximum, position);
    }
}

static void TestSelectionBoundsGizmo()
{
    const glm::vec2 viewport(800.0f, 600.0f);
    {
        Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, glm::vec3(0, 0, 10), glm::vec3(0), viewport.x / viewport.y);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();

        SelectionBoundsGizmo gizmo;
        gizmo.Create(RendererConfiguration());
        const std::vector<MeshComponent*> meshes = GetEditorMeshes();
        CHECK(meshes.size() == 1 && !meshes[0]->IsEnabled());
        const MeshComponent& bounds = *meshes[0];
        const float tolerance = 0.05f; // The edges are tubes about 1 pixel wide
        glm::vec3 minimum;
        glm::vec3 maximum;

        // A node with a mesh: its own box, turned and scaled with it (12 edges of 8 vertices).
        Node* cube = MakeCube(*root, "Cube", glm::vec3(1.0f, 0.0f, 0.0f));
        cube->GetComponent<TransformComponent>()->SetScale(glm::vec3(2.0f, 1.0f, 1.0f));
        gizmo.Update(cube, camera, viewport);
        CHECK(bounds.IsEnabled() && bounds.GetVertexCount() == 96 && bounds.GetIndexCount() == 288);
        GetBounds(bounds, minimum, maximum);
        CHECK(
            NearlyEqual(minimum, glm::vec3(0.0f, -0.5f, -0.5f), tolerance) &&
            NearlyEqual(maximum, glm::vec3(2.0f, 0.5f, 0.5f), tolerance)
        );

        // A group (an imported model's root): the world box around the meshes below it.
        Node* group = root->CreateChild("Group");
        group->AddComponent<TransformComponent>(glm::vec3(0.0f, 1.0f, 0.0f));
        MakeCube(*group, "Left", glm::vec3(-3.0f, 0.0f, 0.0f));
        MakeCube(*group, "Right", glm::vec3(3.0f, 0.0f, 0.0f));
        gizmo.Update(group, camera, viewport);
        CHECK(bounds.IsEnabled());
        GetBounds(bounds, minimum, maximum);
        CHECK(
            NearlyEqual(minimum, glm::vec3(-3.5f, 0.5f, -0.5f), tolerance) &&
            NearlyEqual(maximum, glm::vec3(3.5f, 1.5f, 0.5f), tolerance)
        );

        // Nothing to bound: hidden.
        gizmo.Update(nullptr, camera, viewport);
        CHECK(!bounds.IsEnabled());
        gizmo.Update(group, camera, viewport);
        CHECK(bounds.IsEnabled());
        gizmo.Update(group, camera, glm::vec2(800.0f, 0.0f));
        CHECK(!bounds.IsEnabled());
        Node* empty = root->CreateChild("Empty");
        gizmo.Update(empty, camera, viewport);
        CHECK(!bounds.IsEnabled());
        gizmo.Update(cube, camera, viewport);
        cube->GetComponent<MeshComponent>()->SetEnabled(false);
        gizmo.Update(cube, camera, viewport);
        CHECK(!bounds.IsEnabled());
    }
    ECS::Shutdown();
}

static void TestLightGizmo()
{
    const glm::vec2 viewport(800.0f, 600.0f);
    {
        Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, glm::vec3(0, 0, 10), glm::vec3(0), viewport.x / viewport.y);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();

        LightGizmo gizmo;
        gizmo.Create(RendererConfiguration());
        const std::vector<MeshComponent*> meshes = GetEditorMeshes();
        CHECK(meshes.size() == 1 && !meshes[0]->IsEnabled());
        const MeshComponent& rays = *meshes[0];
        const TransformComponent* gizmoTransform =
            ECS::ComponentManager::GetInstance().GetComponentByEntityID<TransformComponent>(rays.GetOwner());
        CHECK(gizmoTransform != nullptr);

        Node* sun = root->CreateChild("Sun");
        NodePresets::Apply(*sun, NodePreset::DirectionalLight);
        Node* bulb = root->CreateChild("Bulb");
        NodePresets::Apply(*bulb, NodePreset::PointLight);
        Node* spot = root->CreateChild("Spot");
        NodePresets::Apply(*spot, NodePreset::SpotLight);
        Node* cube = MakeCube(*root, "Cube", glm::vec3(0));

        // Directional and spot lights have a direction to show; the gizmo sits on the light and points like it.
        gizmo.Update(sun, camera);
        CHECK(rays.IsEnabled());
        CHECK(
            NearlyEqual(gizmoTransform->GetWorldPosition(), sun->GetComponent<TransformComponent>()->GetWorldPosition())
        );
        CHECK(NearlyEqual(gizmoTransform->GetForward(), sun->GetComponent<TransformComponent>()->GetForward()));
        gizmo.Update(spot, camera);
        CHECK(rays.IsEnabled() && NearlyEqual(gizmoTransform->GetForward(), glm::vec3(0.0f, -1.0f, 0.0f)));

        // Under a mirrored parent the rays follow the light, not only its rotation.
        Node* mirrored = root->CreateChild("Mirrored");
        mirrored->AddComponent<TransformComponent>()->SetScale(glm::vec3(1.0f, -1.0f, 1.0f));
        CHECK(spot->SetParent(mirrored, false));
        gizmo.Update(spot, camera);
        CHECK(NearlyEqual(gizmoTransform->GetForward(), glm::vec3(0.0f, 1.0f, 0.0f)));

        // A point light has no direction, other nodes are no light, a disabled light shows nothing.
        gizmo.Update(bulb, camera);
        CHECK(!rays.IsEnabled());
        gizmo.Update(cube, camera);
        CHECK(!rays.IsEnabled());
        gizmo.Update(nullptr, camera);
        CHECK(!rays.IsEnabled());
        gizmo.Update(sun, camera);
        CHECK(rays.IsEnabled());
        sun->GetComponent<DirectionalLightComponent>()->SetEnabled(false);
        gizmo.Update(sun, camera);
        CHECK(!rays.IsEnabled());
    }
    ECS::Shutdown();
}

static void TestSelectionBoundsSkinned()
{
    {
        const glm::vec2 viewport(800.0f, 600.0f);
        const Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, {0, 1.5f, 10}, {0, 1.5f, 0}, viewport.x / viewport.y);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();
        SelectionBoundsGizmo gizmo;
        gizmo.Create(RendererConfiguration());
        const MeshComponent& bounds = *GetEditorMeshes().front();
        // Whether the selection box and the box the camera frames are both that one
        const auto isBoundedBy = [&](const Node& node, const glm::vec3& low, const glm::vec3& high) {
            const float tolerance = 0.05f; // The edges are tubes about 1 pixel wide
            glm::vec3 minimum;
            glm::vec3 maximum;
            if (!NodeBounds::GetWorldBounds(node, minimum, maximum) || !NearlyEqual(minimum, low) ||
                !NearlyEqual(maximum, high))
            {
                return false;
            }
            gizmo.Update(&node, camera, viewport);
            if (!bounds.IsEnabled())
            {
                return false;
            }
            GetBounds(bounds, minimum, maximum);
            return NearlyEqual(minimum, low, tolerance) && NearlyEqual(maximum, high, tolerance);
        };
        const SkinnedStrip strip = MakeSkinnedStrip(*root);
        const glm::vec3 bindLow(-.5f, 0, 0);
        const glm::vec3 bindHigh(.5f, 3, 0);
        const glm::vec3 posedLow(-2, 0, 0);
        const glm::vec3 posedHigh(.5f, 1.5f, 0);
        CHECK(isBoundedBy(*strip.Mesh, bindLow, bindHigh) && isBoundedBy(*strip.Model, bindLow, bindHigh));
        strip.Turn(90);
        CHECK(isBoundedBy(*strip.Mesh, posedLow, posedHigh) && isBoundedBy(*strip.Model, posedLow, posedHigh));
        strip.Turn(0);

        // The pose of an animation, and none of it left after Stop
        AnimatorComponent* animator = AnimationEditing::AddDefaultAnimator(*strip.Model);
        AnimationClip& clip = *animator->GetController()->GetClips().front();
        clip.AddTrack<glm::vec3>("Joint0/Joint1", "Transform.RotationEuler")->AddKey(0, {0, 0, glm::half_pi<float>()});
        animator->PreviewClip(clip, 0);
        CHECK(isBoundedBy(*strip.Model, posedLow, posedHigh));
        animator->Stop();
        CHECK(isBoundedBy(*strip.Model, bindLow, bindHigh));

        // With a shader of its own the mesh is drawn in its bind pose, by its node
        strip.Turn(90);
        strip.Mesh->GetComponent<TransformComponent>()->SetPosition({0, 0, 0});
        strip.Mesh->AddComponent<MeshMaterialComponent>()->SetShader(GetPlaceholder<IShader>());
        CHECK(isBoundedBy(*strip.Mesh, bindLow, bindHigh));
    }
    ECS::Shutdown();
}

// Scaling multiplies what the node has: an uneven or mirrored scale stays uneven and mirrored.
static void TestTransformGizmoScaleKeepsProportions()
{
    const glm::vec2 viewport(800.0f, 800.0f);
    {
        const Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, {0, 0, 10}, {0, 0, 0}, 1.0f);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();
        Node* target = root->CreateChild("Target");
        TransformComponent* transform = target->AddComponent<TransformComponent>();
        transform->SetScale(glm::vec3(2.0f, 3.0f, -1.0f));

        TransformGizmo gizmo;
        gizmo.Create(RendererConfiguration());
        gizmo.SetMode(GizmoMode::Scale);

        // The center cube: 100 pixels to the right is twice the size
        const glm::vec2 center = ToScreen(camera, glm::vec3(0), viewport);
        gizmo.Update(target, camera, center, viewport);
        CHECK(gizmo.BeginDrag(center));
        gizmo.Drag(center + glm::vec2(100.0f, 0.0f), false);
        CHECK(NearlyEqual(transform->GetScale(), glm::vec3(4.0f, 6.0f, -2.0f)));
        gizmo.Drag(center + glm::vec2(23.0f, 0.0f), true); // 1.23 snaps to 1.2
        CHECK(NearlyEqual(transform->GetScale(), glm::vec3(2.4f, 3.6f, -1.2f)));
        gizmo.EndDrag();

        // The green arrow: the mouse 2.37 times as far along it as at the grab, snapped to 2.4
        transform->SetScale(glm::vec3(2.0f, 3.0f, -1.0f));
        const float size = TransformGizmo::GetScreenScale(camera, glm::vec3(0));
        const glm::vec2 grab = ToScreen(camera, {0, 0.5f * size, 0}, viewport);
        gizmo.Update(target, camera, grab, viewport);
        CHECK(gizmo.BeginDrag(grab));
        gizmo.Drag(ToScreen(camera, {0, 1.185f * size, 0}, viewport), true);
        CHECK(NearlyEqual(transform->GetScale(), glm::vec3(2.0f, 7.2f, -1.0f)));
        gizmo.EndDrag();
    }
    ECS::Shutdown();
}

// Handles that can't work do nothing: a ring seen edge-on has no angle under the mouse, a disabled transform no handles.
static void TestTransformGizmoUnusableHandles()
{
    const glm::vec2 viewport(800.0f, 800.0f);
    {
        const Unique<Node> root = Node::Create("Scene");
        const Node* frontNode = MakeCamera(*root, {0, 0, 10}, {0, 0, 0}, 1.0f);
        const Node* sideNode = MakeCamera(*root, {10, 0, 10}, {0, 0, 0}, 1.0f);
        const CameraComponent& front = *frontNode->GetComponent<CameraComponent>();
        const CameraComponent& side = *sideNode->GetComponent<CameraComponent>();
        Node* target = root->CreateChild("Target");
        TransformComponent* transform = target->AddComponent<TransformComponent>();

        TransformGizmo gizmo;
        gizmo.Create(RendererConfiguration());
        gizmo.SetMode(GizmoMode::Rotate);

        // A point of the red ring (around X), which the front camera sees as a vertical line
        const float frontSize = TransformGizmo::GetScreenScale(front, glm::vec3(0));
        const glm::vec2 edgeOn = ToScreen(front, frontSize * glm::vec3(0.0f, 0.5f, 0.866025f), viewport);
        gizmo.Update(target, front, edgeOn, viewport);
        CHECK(!gizmo.BeginDrag(edgeOn) && !gizmo.IsDragging());

        // Seen from the side the same ring turns the node: from 60 to 30 degrees off +Z is -30 around X
        const float size = TransformGizmo::GetScreenScale(side, glm::vec3(0));
        const glm::vec2 from = ToScreen(side, size * glm::vec3(0.0f, 0.5f, 0.866025f), viewport);
        gizmo.Update(target, side, from, viewport);
        CHECK(gizmo.BeginDrag(from));
        gizmo.Drag(ToScreen(side, size * glm::vec3(0.0f, 0.866025f, 0.5f), viewport), false);
        CHECK(SameRotation(transform->GetRotation(), glm::angleAxis(glm::radians(-30.0f), glm::vec3(1, 0, 0))));

        // Disabled during the drag: it ends, and nothing is written any more
        const glm::quat turned = transform->GetRotation();
        transform->SetEnabled(false);
        gizmo.Drag(from, false);
        CHECK(!gizmo.IsDragging() && SameRotation(transform->GetRotation(), turned));
        gizmo.Update(target, side, from, viewport);
        CHECK(CountEnabledEditorMeshes() == 0 && !gizmo.BeginDrag(from));
    }
    ECS::Shutdown();
}

// The rings are the world's axes: under a turned parent the node turns around them, not around the parent's.
static void TestTransformGizmoRotateUnderTurnedParent()
{
    const glm::vec2 viewport(800.0f, 800.0f);
    {
        const Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, {0, 0, 10}, {0, 0, 0}, 1.0f);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();
        Node* parent = root->CreateChild("Parent");
        const glm::quat parentTurn = glm::angleAxis(glm::half_pi<float>(), glm::vec3(1, 0, 0));
        parent->AddComponent<TransformComponent>()->SetRotation(parentTurn);
        Node* child = parent->CreateChild("Child");
        const TransformComponent* transform = child->AddComponent<TransformComponent>();

        TransformGizmo gizmo;
        gizmo.Create(RendererConfiguration());
        gizmo.SetMode(GizmoMode::Rotate);
        const float h = TransformGizmo::GetScreenScale(camera, glm::vec3(0)) * 0.7071f;
        const glm::vec2 from = ToScreen(camera, {-h, h, 0}, viewport);
        gizmo.Update(child, camera, from, viewport);
        CHECK(gizmo.BeginDrag(from));
        gizmo.Drag(ToScreen(camera, {-h, -h, 0}, viewport), false); // A quarter turn around world Z

        const glm::quat quarterZ = glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 0, 1));
        CHECK(SameRotation(transform->GetWorldRotation(), quarterZ * parentTurn));
        // In the space of a parent turned 90 degrees around X, the world's Z is the local Y
        CHECK(SameRotation(transform->GetRotation(), glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 1, 0))));
        gizmo.EndDrag();
    }
    ECS::Shutdown();
}

// A flat box has four edges of length zero, which have no direction: they are left out, not drawn as NaN.
static void TestSelectionBoundsFlatMesh()
{
    const glm::vec2 viewport(800.0f, 600.0f);
    {
        const Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, {0, 5, 10}, {0, 0, 0}, viewport.x / viewport.y);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();
        SelectionBoundsGizmo gizmo;
        gizmo.Create(RendererConfiguration());
        const MeshComponent& bounds = *GetEditorMeshes().front();

        Node* plane = root->CreateChild("Plane");
        NodePresets::Apply(*plane, NodePreset::Plane);
        const Node* squashed = MakeCube(*root, "Squashed", glm::vec3(0));
        squashed->GetComponent<TransformComponent>()->SetScale(glm::vec3(1.0f, 1.0f, 0.0f));
        for (const Node* node : {static_cast<const Node*>(plane), squashed})
        {
            gizmo.Update(node, camera, viewport);
            CHECK(bounds.IsEnabled() && bounds.GetVertexCount() == 64 && bounds.GetIndexCount() == 192);
            bool finite = true;
            for (const glm::vec3& position : bounds.GetMeshData().Positions)
            {
                finite = finite && !glm::any(glm::isnan(position)) && !glm::any(glm::isinf(position));
            }
            CHECK(finite);
        }
    }
    ECS::Shutdown();
}

// A light without a TransformComponent is at the origin shining down -Z, whatever light was shown before.
static void TestLightGizmoWithoutTransform()
{
    {
        const Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, {0, 0, 10}, {0, 0, 0}, 1.0f);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();
        LightGizmo gizmo;
        gizmo.Create(RendererConfiguration());
        const MeshComponent& rays = *GetEditorMeshes().front();
        const TransformComponent* gizmoTransform =
            ECS::ComponentManager::GetInstance().GetComponentByEntityID<TransformComponent>(rays.GetOwner());

        Node* spot = root->CreateChild("Spot");
        NodePresets::Apply(*spot, NodePreset::SpotLight); // At (0, 4, 0), shining down
        gizmo.Update(spot, camera);
        Node* bare = root->CreateChild("Bare");
        bare->AddComponent<DirectionalLightComponent>();
        gizmo.Update(bare, camera);
        CHECK(rays.IsEnabled());
        CHECK(NearlyEqual(gizmoTransform->GetWorldPosition(), glm::vec3(0)));
        CHECK(NearlyEqual(gizmoTransform->GetForward(), glm::vec3(0, 0, -1)));
    }
    ECS::Shutdown();
}

std::vector<TestCase> GetGizmoTests()
{
    return {
        {"SameRotation", TestSameRotation},
        {"TransformGizmo", TestTransformGizmo},
        {"TransformGizmoTranslate", TestTransformGizmoTranslate},
        {"TransformGizmoRotate", TestTransformGizmoRotate},
        {"TransformGizmoScale", TestTransformGizmoScale},
        {"TransformGizmoScaledParent", TestTransformGizmoScaledParent},
        {"SelectionBoundsGizmo", TestSelectionBoundsGizmo},
        {"LightGizmo", TestLightGizmo},
        {"SelectionBoundsSkinned", TestSelectionBoundsSkinned},
        {"TransformGizmoScaleKeepsProportions", TestTransformGizmoScaleKeepsProportions},
        {"TransformGizmoUnusableHandles", TestTransformGizmoUnusableHandles},
        {"TransformGizmoRotateUnderTurnedParent", TestTransformGizmoRotateUnderTurnedParent},
        {"SelectionBoundsFlatMesh", TestSelectionBoundsFlatMesh},
        {"LightGizmoWithoutTransform", TestLightGizmoWithoutTransform},
    };
}
