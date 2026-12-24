#include "CoreTests.hpp"
#include "CoreTestHelpers.hpp"

using namespace CoreEngine;

// The id of a destroyed entity comes back for another one: the actors kept from before must not reach it.
static void TestActorOfDestroyedEntity()
{
    ECS::Shutdown(); // No other id waits to be used again
    ECS::Actor destroyed = ECS::CreateActor();
    destroyed.AddComponent<TransformComponent>();
    ECS::Actor copy = destroyed;
    ECS::DestroyActor(destroyed);
    CHECK(!copy.IsValid());

    ECS::Actor newer = ECS::CreateActor();
    newer.AddComponent<TransformComponent>()->SetPosition({7, 7, 7});
    CHECK(newer.GetID() == copy.GetID()); // The id is used again
    CHECK(newer.IsValid() && !copy.IsValid());
    CHECK(copy != newer && ECS::GetActor(newer.GetID()) == newer);

    CHECK(copy.GetComponent<TransformComponent>() == nullptr);
    CHECK(!copy.HasComponent<TransformComponent>() && !copy.IsComponentEnabled<TransformComponent>());
    copy.DisableComponent<TransformComponent>();
    CHECK(newer.IsComponentEnabled<TransformComponent>());
    copy.RemoveComponent<TransformComponent>();
    CHECK(newer.HasComponent<TransformComponent>());
    copy.Destroy();
    CHECK(newer.IsValid());

    // Nor after everything was cleared and the ids start from 0 again.
    ECS::Shutdown();
    const ECS::Actor first = ECS::CreateActor();
    CHECK(first.GetID() == newer.GetID() && first.IsValid() && !newer.IsValid());
    ECS::Shutdown();
}

static void TestNodeHierarchy()
{
    ECS::EntityManager& entities = ECS::EntityManager::GetInstance();
    {
        Unique<Node> root = Node::Create("Root");
        Node* body = root->CreateChild("Body");
        Node* armLeft = body->CreateChild("ArmLeft");
        Node* armRight = body->CreateChild("ArmRight");
        Node* hand = armLeft->CreateChild("Hand");

        CHECK(root->IsRoot() && !body->IsRoot());
        CHECK(body->GetParent() == root.get() && armLeft->GetParent() == body);
        CHECK(hand->GetRoot() == root.get());
        CHECK(body->GetChildCount() == 2 && body->GetChild(0) == armLeft && body->GetChild(1) == armRight);
        CHECK(body->GetChild(2) == nullptr);
        CHECK(root->FindChild("Hand") == nullptr);
        CHECK(root->FindChild("Hand", true) == hand);
        CHECK(
            root->IsAncestorOf(hand) && body->IsAncestorOf(hand) && !hand->IsAncestorOf(body) &&
            !body->IsAncestorOf(body)
        );
        CHECK(Node::FromEntity(armRight->GetEntityID()) == armRight);
        CHECK(entities.GetAliveCount() == 5);

        // The id of a destroyed node comes back for another one, but not with the same generation.
        const ECS::EntityID oldID = root->CreateChild("Old")->GetEntityID();
        const uint32_t oldGeneration = entities.GetGeneration(oldID);
        root->DestroyChild(root->FindChild("Old"));
        const Node* reused = root->CreateChild("New");
        CHECK(reused->GetEntityID() == oldID && entities.GetGeneration(oldID) != oldGeneration);
        root->DestroyChild(root->FindChild("New"));

        // Pre-order traversal in child order.
        std::vector<std::string> order;
        root->Traverse([&order](Node& node) { order.push_back(node.GetName()); });
        CHECK((order == std::vector<std::string>{"Root", "Body", "ArmLeft", "Hand", "ArmRight"}));

        // Cycles, null parent and moving a root are refused.
        CHECK(!body->SetParent(hand));
        CHECK(!body->SetParent(body));
        CHECK(!body->SetParent(nullptr));
        CHECK(!root->SetParent(body));
        CHECK(hand->GetParent() == armLeft && body->GetParent() == root.get());

        // Re-parenting moves the whole subtree.
        CHECK(armLeft->SetParent(armRight));
        CHECK(body->GetChildCount() == 1 && armRight->GetChild(0) == armLeft && hand->GetRoot() == root.get());

        // Detach / AddChild hand the ownership back and forth.
        Unique<Node> detached = armRight->Detach();
        CHECK(detached.get() == armRight && armRight->IsRoot() && body->GetChildCount() == 0);
        CHECK(root->Detach() == nullptr);
        CHECK(root->AddChild(std::move(detached)) == armRight && armRight->GetParent() == root.get());

        // Destroying a node destroys its subtree.
        const ECS::EntityID armLeftID = armLeft->GetEntityID();
        const ECS::EntityID handID = hand->GetEntityID();
        root->DestroyChild(armRight);
        CHECK(!entities.IsAlive(armLeftID) && !entities.IsAlive(handID));
        CHECK(root->GetChildCount() == 1 && entities.GetAliveCount() == 2);
    }
    // The root released its whole tree.
    CHECK(entities.GetAliveCount() == 0);
    ECS::Shutdown();
}

static void TestNodeTransform()
{
    const float halfPi = glm::half_pi<float>();
    {
        Unique<Node> root = Node::Create("Root");
        Node* body = root->CreateChild("Body");
        Node* arm = body->CreateChild("Arm");
        TransformComponent* bodyTransform = body->AddComponent<TransformComponent>(glm::vec3(5.f, 0.f, 0.f));
        TransformComponent* armTransform = arm->AddComponent<TransformComponent>(glm::vec3(1.f, 0.f, 0.f));

        // The child follows the parent's position, rotation and scale.
        CHECK(Vec3Near(armTransform->GetPosition(), {1.f, 0.f, 0.f}));
        CHECK(Vec3Near(armTransform->GetWorldPosition(), {6.f, 0.f, 0.f}));

        bodyTransform->SetRotationEuler({0.f, halfPi, 0.f});
        CHECK(Vec3Near(armTransform->GetWorldPosition(), {5.f, 0.f, -1.f}));
        CHECK(Vec3Near(armTransform->GetForward(), {-1.f, 0.f, 0.f}));

        bodyTransform->SetRotation(glm::quat(1.f, 0.f, 0.f, 0.f));
        bodyTransform->SetScale(2.f);
        CHECK(Vec3Near(armTransform->GetWorldPosition(), {7.f, 0.f, 0.f}));
        bodyTransform->SetScale(1.f);

        // World setters write the local values that give the world ones.
        armTransform->SetWorldPosition({0.f, 3.f, 0.f});
        CHECK(Vec3Near(armTransform->GetPosition(), {-5.f, 3.f, 0.f}));
        armTransform->SetPosition({1.f, 0.f, 0.f});

        // A node without a TransformComponent in between acts as identity.
        Node* group = root->CreateChild("Group");
        CHECK(arm->SetParent(group, false));
        CHECK(Vec3Near(armTransform->GetWorldPosition(), {1.f, 0.f, 0.f}));
        Node* inner = group->CreateChild("Inner");
        CHECK(arm->SetParent(inner, false));
        group->AddComponent<TransformComponent>(glm::vec3(0.f, 10.f, 0.f));
        CHECK(Vec3Near(armTransform->GetWorldPosition(), {1.f, 10.f, 0.f}));

        // keepWorldTransform keeps the world position, otherwise the local one is kept.
        bodyTransform->SetRotationEuler({0.f, halfPi, 0.f});
        CHECK(arm->SetParent(body, true));
        CHECK(Vec3Near(armTransform->GetWorldPosition(), {1.f, 10.f, 0.f}));
        CHECK(Vec3Near(armTransform->GetForward(), {0.f, 0.f, -1.f}));
        CHECK(arm->SetParent(group, false));
        CHECK(Vec3Near(armTransform->GetWorldPosition(), armTransform->GetPosition() + glm::vec3(0.f, 10.f, 0.f)));

        // A disabled parent transform is skipped, and the cache notices it.
        group->GetComponent<TransformComponent>()->Disable();
        CHECK(Vec3Near(armTransform->GetWorldPosition(), armTransform->GetPosition()));

        // The world matrix holds the scale and the normal matrix follows it.
        bodyTransform->SetRotation(glm::quat(1.f, 0.f, 0.f, 0.f));
        bodyTransform->SetScale({2.f, 1.f, 1.f});
        CHECK(arm->SetParent(body, false));
        armTransform->SetPosition({1.f, 0.f, 0.f});
        armTransform->SetRotation(glm::quat(1.f, 0.f, 0.f, 0.f)); // Turned by the keepWorldTransform above
        const glm::mat4& model = armTransform->GetModelMatrix();
        CHECK(Vec3Near(glm::vec3(model[3]), {7.f, 0.f, 0.f}));
        CHECK(NearlyEqual(glm::length(glm::vec3(model[0])), 2.f));

        // SetWorldMatrix decomposes back to the same world matrix.
        const glm::mat4 world = armTransform->GetModelMatrix();
        Unique<Node> detached = arm->Detach(true);
        CHECK(Vec3Near(armTransform->GetPosition(), {7.f, 0.f, 0.f}));
        CHECK(Vec3Near(armTransform->GetScale(), {2.f, 1.f, 1.f}));
        CHECK(Vec3Near(glm::vec3(armTransform->GetModelMatrix()[0]), glm::vec3(world[0])));
    }
    ECS::Shutdown();
}

// keepWorldTransform also holds for a node without a TransformComponent: what is below it stays where it is.
static void TestReparentWithoutTransform()
{
    {
        const Unique<Node> root = Node::Create("Root");
        Node* target = root->CreateChild("Target");
        target->AddComponent<TransformComponent>(glm::vec3(10.f, 0.f, 0.f));
        Node* group = root->CreateChild("Group");
        Node* inner = group->CreateChild("Inner"); // Neither has a transform
        TransformComponent* child =
            inner->CreateChild("Child")->AddComponent<TransformComponent>(glm::vec3(1.f, 0.f, 0.f));
        TransformComponent* sibling =
            group->CreateChild("Sibling")->AddComponent<TransformComponent>(glm::vec3(0.f, 2.f, 0.f));
        const auto isInPlace = [&] {
            return Vec3Near(child->GetWorldPosition(), {1.f, 0.f, 0.f}) &&
                Vec3Near(sibling->GetWorldPosition(), {0.f, 2.f, 0.f});
        };

        CHECK(group->SetParent(target, true));
        CHECK(isInPlace());
        Unique<Node> detached = group->Detach(true);
        CHECK(isInPlace());
        CHECK(target->AddChild(std::move(detached), true) == group);
        CHECK(isInPlace());
    }
    ECS::Shutdown();
}

// A scale of 0 makes a matrix without an inverse: nothing may turn into NaN.
static void TestTransformZeroScale()
{
    const auto isFinite = [](const glm::vec3& v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    };
    {
        const Unique<Node> root = Node::Create("Root");
        Node* flat = root->CreateChild("Flat");
        TransformComponent* flatTransform = flat->AddComponent<TransformComponent>();
        flatTransform->SetScale({1.f, 0.f, 1.f});

        // The flattened surface still has its normal, of length 1 (the lit shaders take a tiny one for "no normals").
        CHECK(Vec3Near(flatTransform->GetNormalMatrix() * glm::vec3(0.f, 1.f, 0.f), {0.f, 1.f, 0.f}));
        flatTransform->SetScale({0.001f, 0.f, 0.001f});
        CHECK(Vec3Near(flatTransform->GetNormalMatrix() * glm::vec3(0.f, 1.f, 0.f), {0.f, 1.f, 0.f}));
        flatTransform->SetScale(glm::vec3(0.f));
        CHECK(isFinite(flatTransform->GetNormalMatrix() * glm::vec3(0.f, 1.f, 0.f)));
        flatTransform->SetScale({1.f, 0.f, 1.f});

        // No local values give a wanted world position under a flattened parent: they stay as they are.
        Node* child = root->CreateChild("Child");
        TransformComponent* childTransform = child->AddComponent<TransformComponent>(glm::vec3(2.f, 3.f, 4.f));
        CHECK(child->SetParent(flat, true));
        CHECK(Vec3Near(childTransform->GetPosition(), {2.f, 3.f, 4.f}));
        CHECK(Vec3Near(childTransform->GetScale(), glm::vec3(1.f)));
        childTransform->SetWorldPosition({9.f, 9.f, 9.f});
        CHECK(Vec3Near(childTransform->GetPosition(), {2.f, 3.f, 4.f}));

        // The same under a turned node of a flattened parent: the determinant is only nearly 0 there.
        childTransform->SetRotationEuler({0.3f, 0.5f, 0.7f});
        childTransform->SetScale({1.f, 2.f, 3.f});
        Node* grandchild = child->CreateChild("Grandchild");
        TransformComponent* grandTransform = grandchild->AddComponent<TransformComponent>(glm::vec3(1.f, 0.f, 0.f));
        grandTransform->SetWorldPosition({9.f, 9.f, 9.f});
        CHECK(Vec3Near(grandTransform->GetPosition(), {1.f, 0.f, 0.f}));

        flatTransform->SetScale(1.f);
        CHECK(isFinite(childTransform->GetWorldPosition()) && isFinite(grandTransform->GetWorldPosition()));
        CHECK(Vec3Near(childTransform->GetWorldPosition(), {2.f, 3.f, 4.f}));

        // A zero axis gives no rotation.
        const glm::quat rotation = childTransform->GetRotation();
        childTransform->Rotate(1.f, glm::vec3(0.f));
        CHECK(Vec3Near(childTransform->GetRotation() * glm::vec3(1.f, 0.f, 0.f), rotation * glm::vec3(1.f, 0.f, 0.f)));
    }
    ECS::Shutdown();
}

// Lights shine and cameras look along the axes of the model matrix, as the meshes beside them are drawn: also under a
// parent with a mirroring or non-uniform scale.
// The Euler angles written are read back, also where the quaternion alone gives others (a yaw beyond 90 degrees).
static void TestTransformRotationEuler()
{
    TransformComponent transform;
    const auto shows = [&transform](const glm::vec3& degrees) {
        const glm::vec3 difference = glm::degrees(transform.GetRotationEuler()) - degrees;
        return glm::all(glm::lessThan(glm::abs(difference), glm::vec3(0.01f)));
    };
    for (const glm::vec3& degrees : {
             glm::vec3(0.f, 120.f, 0.f),
             glm::vec3(0.f, 270.f, 0.f),
             glm::vec3(0.f, 360.f, 0.f),
             glm::vec3(-200.f, 95.f, 450.f),
         })
    {
        transform.SetRotationEuler(glm::radians(degrees));
        CHECK(shows(degrees));
    }

    // A rotation set another way reads as the angles nearest to the last written ones
    transform.SetRotationEuler(glm::radians(glm::vec3(0.f, 120.f, 0.f)));
    transform.SetRotation(glm::angleAxis(glm::radians(130.f), glm::vec3(0.f, 1.f, 0.f)));
    CHECK(shows({0.f, 130.f, 0.f}));
    // and going back to the written rotation gives the written angles again
    transform.SetRotationEuler(glm::radians(glm::vec3(0.f, 270.f, 0.f)));
    const glm::quat written = transform.GetRotation();
    transform.SetRotation(glm::angleAxis(glm::radians(10.f), glm::vec3(1.f, 0.f, 0.f)));
    transform.SetRotation(written);
    CHECK(shows({0.f, 270.f, 0.f}));
}

// A rotation turned little by little (a gizmo drag, Rotate in a script) adds up in the angles, past half a turn and
// through a yaw of 90 degrees, where x and z turn around one axis.
static void TestTransformRotationEulerFollows()
{
    for (const float tilt : {0.f, 30.f})
    {
        TransformComponent transform;
        const glm::quat tilted = glm::angleAxis(glm::radians(tilt), glm::vec3(1.f, 0.f, 0.f));
        transform.SetRotation(tilted);
        float largestError = 0.f;
        for (int step = 1; step <= 720; ++step)
        {
            const float yaw = static_cast<float>(step);
            transform.SetRotation(glm::angleAxis(glm::radians(yaw), glm::vec3(0.f, 1.f, 0.f)) * tilted);
            const glm::vec3 difference = glm::degrees(transform.GetRotationEuler()) - glm::vec3(tilt, yaw, 0.f);
            largestError =
                std::max({largestError, std::abs(difference.x), std::abs(difference.y), std::abs(difference.z)});
        }
        std::cout << "    tilt " << tilt << ": largest error " << largestError << " degrees\n";
        CHECK(largestError < 0.1f);
    }

    TransformComponent transform;
    for (int step = 0; step < 100; ++step)
    {
        transform.Rotate(glm::radians(-2.f), {0.f, 1.f, 0.f});
    }
    CHECK(std::abs(glm::degrees(transform.GetRotationEuler().y) + 200.f) < 0.1f);
}

static void TestTransformDirections()
{
    const auto axis = [](const TransformComponent& transform, const glm::vec3& local) {
        return glm::normalize(glm::mat3(transform.GetModelMatrix()) * local);
    };
    {
        const Unique<Node> root = Node::Create("Root");
        Node* parent = root->CreateChild("Parent");
        TransformComponent* parentTransform = parent->AddComponent<TransformComponent>();
        TransformComponent* child = parent->CreateChild("Child")->AddComponent<TransformComponent>();

        parentTransform->SetScale({1.f, 1.f, -1.f});
        CHECK(Vec3Near(child->GetForward(), {0.f, 0.f, 1.f}));

        parentTransform->SetScale({4.f, 1.f, 1.f});
        child->SetRotationEuler({0.f, glm::radians(45.f), 0.f});
        CHECK(Vec3Near(child->GetForward(), axis(*child, {0.f, 0.f, -1.f})));
        CHECK(Vec3Near(child->GetRight(), axis(*child, {1.f, 0.f, 0.f})));
        CHECK(Vec3Near(child->GetUp(), axis(*child, {0.f, 1.f, 0.f})));

        // What is set is what is read back.
        const glm::vec3 wanted = glm::normalize(glm::vec3(1.f, 0.f, -1.f));
        child->SetForward(wanted);
        CHECK(Vec3Near(child->GetForward(), wanted));
        CHECK(Vec3Near(child->GetUp(), {0.f, 1.f, 0.f}));

        // A turned, mirrored and stretched parent, and a child with negative scales of its own.
        parentTransform->SetRotationEuler({0.3f, 0.5f, 0.7f});
        parentTransform->SetScale({-2.f, 3.f, 0.5f});
        child->SetPosition({1.f, 2.f, 3.f});
        child->SetScale({1.f, -1.f, -2.f});
        const glm::vec3 target(4.f, -5.f, 6.f);
        child->LookAt(target);
        const glm::vec3 toTarget = glm::normalize(target - child->GetWorldPosition());
        CHECK(Vec3Near(child->GetForward(), toTarget));
        // Up stays in the plane of the forward and the wanted up, on the side of the latter.
        CHECK(NearlyEqual(glm::dot(child->GetUp(), glm::cross(toTarget, glm::vec3(0.f, 1.f, 0.f))), 0.f));
        CHECK(child->GetUp().y > 0.f);

        // A huge parent scale doesn't lose the up.
        parentTransform->SetRotation(glm::quat(1.f, 0.f, 0.f, 0.f));
        parentTransform->SetScale(glm::vec3(1e5f));
        child->SetScale(glm::vec3(1.f));
        child->SetForward({1.f, 0.f, 0.f});
        CHECK(Vec3Near(child->GetForward(), {1.f, 0.f, 0.f}));
        CHECK(Vec3Near(child->GetUp(), {0.f, 1.f, 0.f}));

        // Flattened by a scale of 0, the matrix gives no directions: the rotations do, as before, and a camera still
        // gets a forward and an up that aren't parallel.
        parentTransform->SetScale({1.f, 0.f, 1.f});
        child->SetRotationEuler({glm::radians(45.f), 0.f, 0.f});
        CHECK(Vec3Near(child->GetForward(), child->GetWorldRotation() * glm::vec3(0.f, 0.f, -1.f)));
        CHECK(NearlyEqual(glm::dot(child->GetForward(), child->GetUp()), 0.f));
        child->SetForward(wanted);
        CHECK(Vec3Near(child->GetForward(), wanted));
    }
    ECS::Shutdown();
}

std::vector<TestCase> GetNodeAndTransformTests()
{
    return {
        {"ActorOfDestroyedEntity", TestActorOfDestroyedEntity},
        {"NodeHierarchy", TestNodeHierarchy},
        {"NodeTransform", TestNodeTransform},
        {"ReparentWithoutTransform", TestReparentWithoutTransform},
        {"TransformZeroScale", TestTransformZeroScale},
        {"TransformRotationEuler", TestTransformRotationEuler},
        {"TransformRotationEulerFollows", TestTransformRotationEulerFollows},
        {"TransformDirections", TestTransformDirections},
    };
}
