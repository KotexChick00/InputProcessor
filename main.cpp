// CoreEngine demo: a small 3D scene built from ECS components and drawn by the engine.
//
//   TransformComponent     - position / rotation / scale, sent by the renderer as uModel / uNormalMatrix
//   MeshComponent          - local-space geometry (cubes, ground), uploaded and drawn by the engine
//   MeshMaterialComponent  - PhongMaterialData on the shared Phong shader; without one a mesh is drawn with its
//                            vertex colors (the light markers, and every cube while M is toggled)
//   MeshConfigComponent    - render states for one mesh: the glass cubes blend, so they are drawn after the
//                            opaque meshes, from the farthest to the nearest
//   CameraComponent        - orbit camera, the CameraManager's main camera, placed by its TransformComponent
//   *LightComponent        - a directional sun, three orbiting point lights and a sweeping spot light
//   Node                   - a robot built as a tree of nodes: the arms are children of the spinning robot,
//                            so they follow it while swinging around their own shoulders
//
//   Script                 - the animations, the orbit camera and the keyboard controls: the client's logic,
//                            attached to actors (ScriptComponent), reading and changing their components
//
// The client never sees the engine's systems: it sets the renderer up in the ApplicationConfiguration, builds
// the scene in OnInitClient and attaches scripts; the engine runs the scripts every frame, then draws.

#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <Input/InputCodes.hpp>
#include <Input/InputState.hpp>
#include <Input/KeyboardInput.hpp>
#include <Input/MouseInput.hpp>
#include <Logger/Logger.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshData.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Script/Script.hpp>
#include <Systems/Script/ScriptComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace ECS = CoreEngine::ECS;
using CoreEngine::CameraComponent;
using CoreEngine::ColorRGBA;
using CoreEngine::KeyboardKey;
using CoreEngine::DirectionalLightComponent;
using CoreEngine::PointLightComponent;
using CoreEngine::SpotLightComponent;
using CoreEngine::MeshComponent;
using CoreEngine::MeshData;
using CoreEngine::MeshMaterialComponent;
using CoreEngine::Node;
using CoreEngine::PhongMaterialData;
using CoreEngine::Script;
using CoreEngine::ScriptComponent;
using CoreEngine::TransformComponent;

namespace
{
    constexpr float Pi = 3.14159265f;
    const glm::quat IdentityRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

    // =========================================================================
    // Meshes (local space, centered on the origin)
    // =========================================================================

    // Unit cube with 4 vertices per face, so every face has its own normal. colors[face] tints each face.
    MeshData MakeCube(const ColorRGBA (&colors)[6])
    {
        // Outward normal and one in-plane axis per face; the other axis is cross(normal, axis).
        static const glm::vec3 Normals[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        static const glm::vec3 Axes[6] = {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {-1, 0, 0}};
        static const glm::vec2 Uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};

        MeshData mesh;
        for (int face = 0; face < 6; ++face)
        {
            const glm::vec3 normal = Normals[face];
            const glm::vec3 u = Axes[face] * 0.5f;
            const glm::vec3 v = glm::cross(normal, Axes[face]) * 0.5f;
            const glm::vec3 center = normal * 0.5f;
            const glm::vec3 corners[4] = {center - u - v, center + u - v, center + u + v, center - u + v};
            const unsigned int first = static_cast<unsigned int>(mesh.Positions.size());

            for (int corner = 0; corner < 4; ++corner)
            {
                mesh.Positions.push_back(corners[corner]);
                mesh.Normals.push_back(normal);
                mesh.TextureCoordinates.push_back(Uvs[corner]);
                mesh.Colors.push_back(colors[face]);
            }

            // Counter-clockwise seen from outside
            for (unsigned int index : {0u, 1u, 2u, 0u, 2u, 3u})
            {
                mesh.Indices.push_back(first + index);
            }
        }
        return mesh;
    }

    MeshData MakeCube(const ColorRGBA& color)
    {
        const ColorRGBA colors[6] = {color, color, color, color, color, color};
        return MakeCube(colors);
    }

    // Square of size x size on the XZ plane, facing +Y.
    MeshData MakeGround(float size, const ColorRGBA& color)
    {
        const float half = size * 0.5f;
        MeshData mesh;
        mesh.Positions = {{-half, 0, half}, {half, 0, half}, {half, 0, -half}, {-half, 0, -half}};
        mesh.Normals.assign(4, glm::vec3(0, 1, 0));
        mesh.TextureCoordinates = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        mesh.Colors.assign(4, color);
        mesh.Indices = {0, 1, 2, 0, 2, 3};
        return mesh;
    }

    // =========================================================================
    // Demo scripts (run by the engine's ScriptSystem every frame, before the RendererSystem draws)
    // =========================================================================

    // Rotates the actor's TransformComponent.
    class SpinScript : public Script
    {
    public:
        explicit SpinScript(const glm::vec3& speed)
            : mSpeed(speed)
        {
        }

    protected:
        void OnUpdate(float deltaTime) override
        {
            if (TransformComponent* transform = GetComponent<TransformComponent>())
            {
                transform->Rotate(mSpeed.y * deltaTime, glm::vec3(0.0f, 1.0f, 0.0f));
                transform->Rotate(mSpeed.x * deltaTime, glm::vec3(1.0f, 0.0f, 0.0f));
            }
        }

    private:
        glm::vec3 mSpeed; // Radians per second around the local X and Y axes
    };

    // Moves the actor's TransformComponent on a circle around the origin (the point lights).
    class OrbitScript : public Script
    {
    public:
        OrbitScript(float radius, float height, float speed, float angle)
            : mRadius(radius)
            , mHeight(height)
            , mSpeed(speed)
            , mAngle(angle)
        {
        }

    protected:
        void OnUpdate(float deltaTime) override
        {
            mAngle += mSpeed * deltaTime;
            if (TransformComponent* transform = GetComponent<TransformComponent>())
            {
                transform->SetPosition(glm::vec3(std::cos(mAngle) * mRadius, mHeight, std::sin(mAngle) * mRadius));
            }
        }

    private:
        float mRadius;
        float mHeight;
        float mSpeed; // Radians per second
        float mAngle;
    };

    // Swings the forward of the actor's TransformComponent around the vertical axis (the spot light).
    class SpotSweepScript : public Script
    {
    protected:
        void OnUpdate(float deltaTime) override
        {
            mAngle += mSpeed * deltaTime;
            if (TransformComponent* transform = GetComponent<TransformComponent>())
            {
                transform->SetForward(glm::vec3(std::cos(mAngle) * mTilt, -1.0f, std::sin(mAngle) * mTilt));
            }
        }

    private:
        float mAngle = 0.0f;
        float mSpeed = 0.8f; // Radians per second
        float mTilt = 0.6f;  // How far from straight down the cone points
    };

    // Orbit camera: places the actor's TransformComponent (the CameraComponent reads it) around a target.
    // Keyboard: arrows / WASD rotate, Q / E zoom. Mouse: left drag rotates, wheel zooms.
    class CameraOrbitScript : public Script
    {
    public:
        explicit CameraOrbitScript(const CoreEngine::InputState& input)
            : mInput(input)
        {
        }

    protected:
        void OnUpdate(float deltaTime) override
        {
            ApplyInput(deltaTime);

            if (TransformComponent* transform = GetComponent<TransformComponent>())
            {
                const glm::vec3 offset(
                    std::cos(mElevation) * std::sin(mAzimuth),
                    std::sin(mElevation),
                    std::cos(mElevation) * std::cos(mAzimuth));
                transform->SetPosition(mTarget + offset * mDistance);
                transform->LookAt(mTarget);
            }
        }

    private:
        void ApplyInput(float deltaTime)
        {
            float rotateX = 0.0f;
            float rotateY = 0.0f;
            float zoom = 0.0f;

            if (CoreEngine::KeyboardInput* keyboard = mInput.KeyboardInput)
            {
                if (keyboard->CheckIsHeld(KeyboardKey::Left) || keyboard->CheckIsHeld(KeyboardKey::A))
                {
                    rotateX -= 1.5f * deltaTime;
                }
                if (keyboard->CheckIsHeld(KeyboardKey::Right) || keyboard->CheckIsHeld(KeyboardKey::D))
                {
                    rotateX += 1.5f * deltaTime;
                }
                if (keyboard->CheckIsHeld(KeyboardKey::Up) || keyboard->CheckIsHeld(KeyboardKey::W))
                {
                    rotateY += 1.0f * deltaTime;
                }
                if (keyboard->CheckIsHeld(KeyboardKey::Down) || keyboard->CheckIsHeld(KeyboardKey::S))
                {
                    rotateY -= 1.0f * deltaTime;
                }
                if (keyboard->CheckIsHeld(KeyboardKey::Q))
                {
                    zoom += 4.0f * deltaTime;
                }
                if (keyboard->CheckIsHeld(KeyboardKey::E))
                {
                    zoom -= 4.0f * deltaTime;
                }
            }

            if (CoreEngine::MouseInput* mouse = mInput.MouseInput)
            {
                if (mouse->CheckIsHeld(CoreEngine::MouseButton::Button1))
                {
                    rotateX += mouse->GetDeltaX() * 0.008f;
                    rotateY += mouse->GetDeltaY() * 0.008f;
                }
                zoom += mouse->GetScrollY(); // Wheel steps of this frame
            }

            mAzimuth += rotateX;
            mElevation = std::clamp(mElevation + rotateY, -0.2f, 1.45f);
            mDistance = std::clamp(mDistance * std::pow(0.9f, zoom), 2.5f, 30.0f);
        }

    private:
        const CoreEngine::InputState& mInput; // Owned by the Application
        glm::vec3 mTarget = glm::vec3(0.0f, 0.5f, 0.0f);
        float mDistance = 9.0f;
        float mAzimuth = 0.6f;    // Around Y
        float mElevation = 0.45f; // Above the XZ plane
    };

    // What the demo's keys change, gathered while the scene is built.
    struct DemoActors
    {
        ECS::Actor Sun;
        ECS::Actor Spot;
        std::vector<ECS::Actor> PointLights;
        std::vector<ECS::Actor> Materials; // Actors with a MeshMaterialComponent
        std::vector<ECS::Actor> Animated;  // Actors whose scripts Space pauses (not the camera, not this script)
    };

    // Keyboard controls, only through the actors' components:
    //   1 / 2 / 3  toggle the light components of the sun / the point lights / the spot light
    //   M          toggle the MeshMaterialComponents (disabled = drawn with the vertex color shader)
    //   Space      toggle the ScriptComponents of the animated actors (disabled = their scripts pause)
    class DemoControlsScript : public Script
    {
    public:
        DemoControlsScript(const CoreEngine::InputState& input, DemoActors actors)
            : mInput(input)
            , mActors(std::move(actors))
        {
        }

    protected:
        void OnUpdate(float) override
        {
            CoreEngine::KeyboardInput* keyboard = mInput.KeyboardInput;
            if (keyboard == nullptr)
            {
                return;
            }

            if (keyboard->CheckIsSinglePressed(KeyboardKey::One))
            {
                ToggleLights<DirectionalLightComponent>("Sun", {mActors.Sun});
            }
            if (keyboard->CheckIsSinglePressed(KeyboardKey::Two))
            {
                ToggleLights<PointLightComponent>("Point lights", mActors.PointLights);
            }
            if (keyboard->CheckIsSinglePressed(KeyboardKey::Three))
            {
                ToggleLights<SpotLightComponent>("Spot light", {mActors.Spot});
            }
            if (keyboard->CheckIsSinglePressed(KeyboardKey::M))
            {
                mMaterialsEnabled = !mMaterialsEnabled;
                SetEnabled<MeshMaterialComponent>(mActors.Materials, mMaterialsEnabled);
                IP_CLIENT_DEBUG("Materials {}", mMaterialsEnabled ? "on" : "off");
            }
            if (keyboard->CheckIsSinglePressed(KeyboardKey::Space))
            {
                mPaused = !mPaused;
                SetEnabled<ScriptComponent>(mActors.Animated, !mPaused);
                IP_CLIENT_DEBUG("Animation {}", mPaused ? "paused" : "resumed");
            }
        }

    private:
        // The markers of the point lights stay visible: only their light component changes.
        template <typename T>
        static void ToggleLights(const char* name, const std::vector<ECS::Actor>& actors)
        {
            bool enabled = false;
            for (const ECS::Actor& actor : actors)
            {
                if (T* light = actor.GetComponent<T>())
                {
                    light->SetEnabled(!light->IsEnabled());
                    enabled = light->IsEnabled();
                }
            }
            IP_CLIENT_DEBUG("{} {}", name, enabled ? "on" : "off");
        }

        template <typename T>
        static void SetEnabled(const std::vector<ECS::Actor>& actors, bool enabled)
        {
            for (const ECS::Actor& actor : actors)
            {
                if (T* component = actor.GetComponent<T>())
                {
                    component->SetEnabled(enabled);
                }
            }
        }

    private:
        const CoreEngine::InputState& mInput; // Owned by the Application
        DemoActors mActors;
        bool mMaterialsEnabled = true;
        bool mPaused = false;
    };

    // =========================================================================
    // Application
    // =========================================================================

    class SceneDemo : public CoreEngine::Application
    {
    public:
        explicit SceneDemo(CoreEngine::ApplicationConfiguration& config)
            : Application(config)
        {
        }

        void OnInitClient() override
        {
            PrintControls();
            CoreEngine::LightManager::GetInstance().SetAmbient(ColorRGBA(0.12f, 0.12f, 0.15f));
            CreateScene();
            CreateControls();
            IP_CLIENT_DEBUG("Scene demo initialized");
        }

        // Nodes are released before the Application shuts the ECS down.
        void OnShutdownClient() override
        {
            mSceneRoot.reset();
        }

        void OnLoopClient() override
        {
            CoreEngine::KeyboardInput* keyboard = GetInput().KeyboardInput;
            if (keyboard != nullptr && keyboard->CheckIsHeld(KeyboardKey::Escape))
            {
                RequestClose();
            }
        }

    private:
        static void PrintControls()
        {
            std::cout << "CoreEngine scene demo controls\n"
                      << "  Left drag / Arrows / WASD   orbit the camera\n"
                      << "  Mouse wheel / Q / E         zoom\n"
                      << "  1 / 2 / 3                   toggle the sun / the point lights / the spot light\n"
                      << "                              (with every light off, the LightManager's default light is used)\n"
                      << "  M                           toggle the cubes' materials (off = vertex color shader)\n"
                      << "  Space                       pause / resume the animation\n"
                      << "  Escape                      quit\n";
        }

        // ---------------------------------------------------------------------
        // Scene
        // ---------------------------------------------------------------------

        void CreateScene()
        {
            CreateCamera();

            // Glass cubes, created before the opaque meshes on purpose: the renderer still draws them last,
            // from the farthest to the nearest (their MeshConfigComponent enables blending).
            CreateGlass(glm::vec3(-1.0f, 1.6f, 1.2f), ColorRGBA(0.6f, 0.85f, 1.0f, 0.35f), glm::vec3(0.2f, -0.4f, 0.0f));
            CreateGlass(glm::vec3(1.2f, 1.3f, 2.4f), ColorRGBA(1.0f, 0.6f, 0.8f, 0.3f), glm::vec3(-0.3f, 0.3f, 0.0f));

            // Ground
            CreateMesh(MakeGround(14.0f, ColorRGBA(1, 1, 1)), glm::vec3(0.0f), glm::vec3(1.0f), [](PhongMaterialData& material)
            {
                material.Diffuse = ColorRGBA(0.55f, 0.55f, 0.6f);
                material.Specular = ColorRGBA(0.1f, 0.1f, 0.1f);
                material.Shininess = 8.0f;
            });

            // Phong cubes: same shader, different MaterialData
            CreateCube(glm::vec3(-2.5f, 0.5f, 0.0f), ColorRGBA(0.9f, 0.25f, 0.2f), 64.0f, glm::vec3(0.0f, 0.6f, 0.0f));
            CreateCube(glm::vec3(0.0f, 0.75f, -1.5f), ColorRGBA(0.2f, 0.7f, 0.3f), 8.0f, glm::vec3(0.4f, 0.9f, 0.0f), 1.5f);
            CreateCube(glm::vec3(2.5f, 0.5f, 0.5f), ColorRGBA(0.25f, 0.4f, 0.95f), 128.0f, glm::vec3(0.0f, -0.5f, 0.0f));

            // Rainbow cube: the Phong shader multiplying the vertex colors (UseVertexColor)
            const ColorRGBA rainbow[6] = {{1, 0.2f, 0.2f}, {0.2f, 1, 0.2f}, {0.2f, 0.4f, 1}, {1, 1, 0.2f}, {1, 0.3f, 1}, {0.2f, 1, 1}};
            CreateMesh(MakeCube(rainbow), glm::vec3(0.0f, 0.6f, 2.2f), glm::vec3(1.2f), [](PhongMaterialData& material)
            {
                material.UseVertexColor = true;
                material.Shininess = 32.0f;
            }, glm::vec3(0.3f, 0.7f, 0.0f));

            CreateRobot(glm::vec3(-4.0f, 0.0f, -3.0f));
            CreateLights();
        }

        // Robot
        //   Torso, Head          meshes placed in the robot's space
        //   ArmLeft / ArmRight   shoulder pivots swinging around X (Spin)
        //     Mesh               the arm, hanging below its shoulder
        // The robot spins around Y: every child node follows it.
        void CreateRobot(const glm::vec3& position)
        {
            mSceneRoot = Node::Create("Scene");
            Node* robot = mSceneRoot->CreateChild("Robot");
            robot->AddComponent<TransformComponent>(position);
            Animate<SpinScript>(robot->GetActor(), glm::vec3(0.0f, 0.5f, 0.0f));

            AddPhongMesh(robot->CreateChild("Torso"), glm::vec3(0.0f, 1.3f, 0.0f), glm::vec3(1.0f, 1.4f, 0.6f), ColorRGBA(0.8f, 0.8f, 0.85f));
            AddPhongMesh(robot->CreateChild("Head"), glm::vec3(0.0f, 2.35f, 0.0f), glm::vec3(0.55f), ColorRGBA(0.95f, 0.75f, 0.3f));

            for (float side : {-1.0f, 1.0f})
            {
                Node* shoulder = robot->CreateChild(side < 0.0f ? "ArmLeft" : "ArmRight");
                shoulder->AddComponent<TransformComponent>(glm::vec3(side * 0.7f, 1.9f, 0.0f));
                Animate<SpinScript>(shoulder->GetActor(), glm::vec3(side * 1.2f, 0.0f, 0.0f));
                AddPhongMesh(shoulder->CreateChild("Mesh"), glm::vec3(0.0f, -0.5f, 0.0f), glm::vec3(0.25f, 1.0f, 0.25f), ColorRGBA(0.3f, 0.55f, 0.9f));
            }
        }

        // Gives the node a TransformComponent (local to its parent), a cube mesh and a Phong material.
        void AddPhongMesh(Node* node, const glm::vec3& position, const glm::vec3& scale, const ColorRGBA& color)
        {
            node->AddComponent<TransformComponent>(position, IdentityRotation, scale);
            node->AddComponent<MeshComponent>(MakeCube(ColorRGBA(1, 1, 1)));
            PhongMaterialData& material = node->AddComponent<MeshMaterialComponent>()->EmplaceMaterialData<PhongMaterialData>();
            material.Diffuse = color;
            material.Shininess = 48.0f;
            mActors.Materials.push_back(node->GetActor());
        }

        void CreateCamera()
        {
            ECS::Actor camera = ECS::CreateActor();
            camera.AddComponent<TransformComponent>(); // Placed by its CameraOrbitScript
            camera.AddComponent<CameraComponent>()->SetPerspective(glm::radians(50.0f), 0.1f, 100.0f);
            ScriptComponent::AddTo<CameraOrbitScript>(camera, GetInput());
            CoreEngine::CameraManager::GetInstance().SetMainCamera(camera.GetID());
        }

        void CreateLights()
        {
            // Sun
            mActors.Sun = ECS::CreateActor();
            mActors.Sun.AddComponent<TransformComponent>()->SetForward(glm::vec3(-0.4f, -1.0f, -0.3f));
            mActors.Sun.AddComponent<DirectionalLightComponent>(ColorRGBA(1.0f, 0.95f, 0.85f), 0.35f);

            // Point lights, each with a small unlit marker cube (a MeshComponent without a material,
            // so the vertex color shader draws it in the light's color), moved by an OrbitScript.
            const ColorRGBA colors[3] = {{1.0f, 0.3f, 0.2f}, {0.3f, 1.0f, 0.4f}, {0.3f, 0.5f, 1.0f}};
            for (int index = 0; index < 3; ++index)
            {
                ECS::Actor light = ECS::CreateActor();
                light.AddComponent<TransformComponent>(glm::vec3(0.0f), IdentityRotation, glm::vec3(0.15f));
                light.AddComponent<MeshComponent>(MakeCube(colors[index]));
                Animate<OrbitScript>(light, 3.8f, 1.4f + 0.4f * index, 0.7f + 0.25f * index, index * 2.0f * Pi / 3.0f);
                light.AddComponent<PointLightComponent>(colors[index], 6.0f, 7.0f);
                mActors.PointLights.push_back(light);
            }

            // Spot light from above, turned by a SpotSweepScript
            mActors.Spot = ECS::CreateActor();
            mActors.Spot.AddComponent<TransformComponent>(glm::vec3(0.0f, 5.0f, 0.0f))->SetForward(glm::vec3(0.0f, -1.0f, 0.0f));
            mActors.Spot.AddComponent<SpotLightComponent>(glm::radians(12.0f), glm::radians(20.0f), ColorRGBA(1.0f, 0.95f, 0.8f), 30.0f, 12.0f);
            Animate<SpotSweepScript>(mActors.Spot);
        }

        // Translucent cube: color.Alpha is its opacity, blended through its MeshConfigComponent.
        void CreateGlass(const glm::vec3& position, const ColorRGBA& color, const glm::vec3& spinSpeed)
        {
            ECS::Actor glass = CreateMesh(MakeCube(ColorRGBA(1, 1, 1)), position, glm::vec3(0.8f), [&](PhongMaterialData& material)
            {
                material.Diffuse = color;
                material.Shininess = 96.0f;
            }, spinSpeed);

            CoreEngine::MeshConfigComponent* config = glass.AddComponent<CoreEngine::MeshConfigComponent>(GetConfiguration().RendererConfig);
            config->BlendOptions.Enabled = true;
            config->BlendOptions.SourceFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::SourceAlpha;
            config->BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha;
            config->BlendOptions.SourceAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::One;
            config->BlendOptions.DestinationAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::OneMinusSourceAlpha;
        }

        // Cube with a plain Phong material, spinning when spinSpeed isn't zero.
        void CreateCube(const glm::vec3& position, const ColorRGBA& color, float shininess, const glm::vec3& spinSpeed, float scale = 1.0f)
        {
            CreateMesh(MakeCube(ColorRGBA(1, 1, 1)), position, glm::vec3(scale), [&](PhongMaterialData& material)
            {
                material.Diffuse = color;
                material.Shininess = shininess;
            }, spinSpeed);
        }

        // Actor with a TransformComponent, its local-space mesh and a MeshMaterialComponent (the shared Phong
        // shader) whose PhongMaterialData is filled by setupMaterial; it also spins when spinSpeed isn't zero.
        template <typename TSetup>
        ECS::Actor CreateMesh(const MeshData& local, const glm::vec3& position, const glm::vec3& scale, TSetup&& setupMaterial, const glm::vec3& spinSpeed = glm::vec3(0.0f))
        {
            ECS::Actor actor = ECS::CreateActor();
            actor.AddComponent<TransformComponent>(position, IdentityRotation, scale);
            actor.AddComponent<MeshComponent>(local);

            MeshMaterialComponent* material = actor.AddComponent<MeshMaterialComponent>();
            setupMaterial(material->EmplaceMaterialData<PhongMaterialData>());
            mActors.Materials.push_back(actor);

            if (spinSpeed != glm::vec3(0.0f))
            {
                Animate<SpinScript>(actor, spinSpeed);
            }
            return actor;
        }

        // Attaches the animation script to the actor and remembers it for the pause key.
        template <typename T, typename... Args>
        void Animate(ECS::Actor actor, Args&&... args)
        {
            ScriptComponent::AddTo<T>(actor, std::forward<Args>(args)...);
            mActors.Animated.push_back(actor);
        }

        // An actor of its own for the keyboard controls, created once the scene is complete.
        void CreateControls()
        {
            ScriptComponent::AddTo<DemoControlsScript>(ECS::CreateActor(), GetInput(), mActors);
        }

    private:
        DemoActors mActors;      // Handed to the DemoControlsScript
        Unique<Node> mSceneRoot; // Owns the robot's nodes
    };
}

#ifdef _WIN32
// On a machine with two graphics cards, the NVIDIA and AMD drivers look for these names in the export table of the .exe
// and then run OpenGL on the discrete card. They must stay in this file: the linker drops them from a static library.
extern "C"
{
    __declspec(dllexport) unsigned long NvOptimusEnablement = 1;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

int main()
{
    try
    {
        CoreEngine::ApplicationConfiguration config{1280, 720, "CoreEngine Scene Demo"};
        config.RendererConfig.ClearBufferColor = {0.05f, 0.06f, 0.09f, 1.0f};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        SceneDemo demo(config);
        demo.Run();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << "\n";
        return 1;
    }
    return 0;
}
