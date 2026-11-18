// CoreEngine demo: a small 3D scene built from ECS components and drawn by the RendererSystem.
//
//   TransformComponent     - position / rotation / scale, sent by the renderer as uModel / uNormalMatrix
//   MeshComponent          - local-space geometry (cubes, ground), uploaded and drawn by the RendererSystem
//   MeshMaterialComponent  - PhongMaterialData on the shared Phong shader; without one a mesh is drawn with its
//                            vertex colors (the light markers, and every cube while M is toggled)
//   MeshConfigComponent    - render states for one mesh: the glass cubes blend, so they are drawn after the
//                            opaque meshes, from the farthest to the nearest
//   CameraComponent        - orbit camera, the CameraManager's main camera, placed by its TransformComponent
//   LightComponent         - a directional sun, three orbiting point lights and a sweeping spot light
//   Node                   - a robot built as a tree of nodes: the arms are children of the spinning robot,
//                            so they follow it while swinging around their own shoulders
//
// The client only creates the systems and the scene in OnInitClient. Every frame the Application runs
// OnLoopClient, then the ECS systems (ECS::Update), then the RendererSystem clears the frame and draws.

#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <Event/EventContext.hpp>
#include <Input/InputCodes.hpp>
#include <Input/InputState.hpp>
#include <Input/KeyboardInput.hpp>
#include <Input/MouseInput.hpp>
#include <Logger/Logger.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/LightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshData.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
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
using CoreEngine::LightComponent;
using CoreEngine::MeshComponent;
using CoreEngine::MeshData;
using CoreEngine::MeshMaterialComponent;
using CoreEngine::Node;
using CoreEngine::PhongMaterialData;
using CoreEngine::RendererSystem;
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
    // Demo components (plain data, read by the demo systems)
    // =========================================================================

    // Rotates the actor's TransformComponent.
    struct Spin : public ECS::IComponent
    {
        explicit Spin(const glm::vec3& speed)
            : Speed(speed)
        {
        }

        glm::vec3 Speed; // Radians per second around the local X and Y axes
    };

    // Moves the actor's TransformComponent on a circle around the origin (the point lights).
    struct Orbit : public ECS::IComponent
    {
        Orbit(float radius, float height, float speed, float angle)
            : Radius(radius)
            , Height(height)
            , Speed(speed)
            , Angle(angle)
        {
        }

        float Radius;
        float Height;
        float Speed; // Radians per second
        float Angle;
    };

    // Swings the forward of the actor's TransformComponent around the vertical axis (the spot light).
    struct SpotSweep : public ECS::IComponent
    {
        float Angle = 0.0f;
        float Speed = 0.8f; // Radians per second
        float Tilt = 0.6f;  // How far from straight down the cone points
    };

    // Orbit camera state, applied to the TransformComponent of the same actor (the CameraComponent reads it).
    struct CameraOrbit : public ECS::IComponent
    {
        glm::vec3 Target = glm::vec3(0.0f, 0.5f, 0.0f);
        float Distance = 9.0f;
        float Azimuth = 0.6f;     // Around Y
        float Elevation = 0.45f;  // Above the XZ plane
        float PendingZoom = 0.0f; // Mouse wheel steps since the last frame
    };

    // =========================================================================
    // Demo systems (run by the Application every frame, before the RendererSystem)
    // =========================================================================

    class CameraControlSystem : public ECS::ISystem
    {
    public:
        explicit CameraControlSystem(const CoreEngine::InputState& input)
            : ISystem(ECS::ESystemPriority::High)
            , mInput(input)
        {
        }

        void OnUpdate(float deltaTime) override
        {
            ECS::ComponentManager& components = ECS::ComponentManager::GetInstance();
            for (CameraOrbit& orbit : components.GetEnabledComponents<CameraOrbit>())
            {
                ApplyInput(orbit, deltaTime);

                if (TransformComponent* transform = components.GetComponentByEntityID<TransformComponent>(orbit.GetOwner()))
                {
                    const glm::vec3 offset(
                        std::cos(orbit.Elevation) * std::sin(orbit.Azimuth),
                        std::sin(orbit.Elevation),
                        std::cos(orbit.Elevation) * std::cos(orbit.Azimuth));
                    transform->SetPosition(orbit.Target + offset * orbit.Distance);
                    transform->LookAt(orbit.Target);
                }
            }
        }

    private:
        // Keyboard: arrows / WASD rotate, Q / E zoom. Mouse: left drag rotates, wheel zooms.
        void ApplyInput(CameraOrbit& orbit, float deltaTime) const
        {
            float rotateX = 0.0f;
            float rotateY = 0.0f;
            float zoom = orbit.PendingZoom;

            if (CoreEngine::KeyboardInput* keyboard = mInput.KeyboardInput)
            {
                if (keyboard->CheckIsPressed(KeyboardKey::Left) || keyboard->CheckIsPressed(KeyboardKey::A))
                {
                    rotateX -= 1.5f * deltaTime;
                }
                if (keyboard->CheckIsPressed(KeyboardKey::Right) || keyboard->CheckIsPressed(KeyboardKey::D))
                {
                    rotateX += 1.5f * deltaTime;
                }
                if (keyboard->CheckIsPressed(KeyboardKey::Up) || keyboard->CheckIsPressed(KeyboardKey::W))
                {
                    rotateY += 1.0f * deltaTime;
                }
                if (keyboard->CheckIsPressed(KeyboardKey::Down) || keyboard->CheckIsPressed(KeyboardKey::S))
                {
                    rotateY -= 1.0f * deltaTime;
                }
                if (keyboard->CheckIsPressed(KeyboardKey::Q))
                {
                    zoom += 4.0f * deltaTime;
                }
                if (keyboard->CheckIsPressed(KeyboardKey::E))
                {
                    zoom -= 4.0f * deltaTime;
                }
            }

            if (CoreEngine::MouseInput* mouse = mInput.MouseInput)
            {
                if (mouse->CheckIsPressed(CoreEngine::MouseButton::Button1))
                {
                    rotateX += mouse->GetDeltaX() * 0.008f;
                    rotateY += mouse->GetDeltaY() * 0.008f;
                }
            }

            orbit.Azimuth += rotateX;
            orbit.Elevation = std::clamp(orbit.Elevation + rotateY, -0.2f, 1.45f);
            orbit.Distance = std::clamp(orbit.Distance * std::pow(0.9f, zoom), 2.5f, 30.0f);
            orbit.PendingZoom = 0.0f;
        }

    private:
        const CoreEngine::InputState& mInput; // Owned by the Application
    };

    class SpinSystem : public ECS::ISystem
    {
    public:
        void OnUpdate(float deltaTime) override
        {
            ECS::ComponentManager& components = ECS::ComponentManager::GetInstance();
            for (Spin& spin : components.GetEnabledComponents<Spin>())
            {
                if (TransformComponent* transform = components.GetComponentByEntityID<TransformComponent>(spin.GetOwner()))
                {
                    transform->Rotate(spin.Speed.y * deltaTime, glm::vec3(0.0f, 1.0f, 0.0f));
                    transform->Rotate(spin.Speed.x * deltaTime, glm::vec3(1.0f, 0.0f, 0.0f));
                }
            }
        }
    };

    class OrbitSystem : public ECS::ISystem
    {
    public:
        void OnUpdate(float deltaTime) override
        {
            ECS::ComponentManager& components = ECS::ComponentManager::GetInstance();
            for (Orbit& orbit : components.GetEnabledComponents<Orbit>())
            {
                orbit.Angle += orbit.Speed * deltaTime;
                if (TransformComponent* transform = components.GetComponentByEntityID<TransformComponent>(orbit.GetOwner()))
                {
                    transform->SetPosition(glm::vec3(std::cos(orbit.Angle) * orbit.Radius, orbit.Height, std::sin(orbit.Angle) * orbit.Radius));
                }
            }
        }
    };

    class SpotSweepSystem : public ECS::ISystem
    {
    public:
        void OnUpdate(float deltaTime) override
        {
            ECS::ComponentManager& components = ECS::ComponentManager::GetInstance();
            for (SpotSweep& sweep : components.GetEnabledComponents<SpotSweep>())
            {
                sweep.Angle += sweep.Speed * deltaTime;
                if (TransformComponent* transform = components.GetComponentByEntityID<TransformComponent>(sweep.GetOwner()))
                {
                    transform->SetForward(glm::vec3(std::cos(sweep.Angle) * sweep.Tilt, -1.0f, std::sin(sweep.Angle) * sweep.Tilt));
                }
            }
        }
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
            ConfigureRenderer();
            CreateSystems();
            CreateScene();
            SubscribeEvents();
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
            if (keyboard != nullptr && keyboard->CheckIsPressed(KeyboardKey::Escape))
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

        void ConfigureRenderer()
        {
            RendererSystem* renderer = GetRenderer();
            CoreEngine::RendererConfiguration config = renderer->GetConfig();
            config.ClearBufferColor = {0.05f, 0.06f, 0.09f, 1.0f};
            config.DepthOptions.Enabled = true;
            config.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
            config.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
            renderer->Config(config);

            CoreEngine::LightManager::GetInstance().SetAmbient(ColorRGBA(0.12f, 0.12f, 0.15f));
        }

        // Only registers the systems (AddSystem calls OnCreate); the Application updates them every frame.
        void CreateSystems()
        {
            ECS::SystemManager& systems = ECS::SystemManager::GetInstance();
            systems.AddSystem<CameraControlSystem>(GetInput());
            systems.AddSystem<SpinSystem>();
            systems.AddSystem<OrbitSystem>();
            systems.AddSystem<SpotSweepSystem>();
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
            robot->AddComponent<Spin>(glm::vec3(0.0f, 0.5f, 0.0f));

            AddPhongMesh(robot->CreateChild("Torso"), glm::vec3(0.0f, 1.3f, 0.0f), glm::vec3(1.0f, 1.4f, 0.6f), ColorRGBA(0.8f, 0.8f, 0.85f));
            AddPhongMesh(robot->CreateChild("Head"), glm::vec3(0.0f, 2.35f, 0.0f), glm::vec3(0.55f), ColorRGBA(0.95f, 0.75f, 0.3f));

            for (float side : {-1.0f, 1.0f})
            {
                Node* shoulder = robot->CreateChild(side < 0.0f ? "ArmLeft" : "ArmRight");
                shoulder->AddComponent<TransformComponent>(glm::vec3(side * 0.7f, 1.9f, 0.0f));
                shoulder->AddComponent<Spin>(glm::vec3(side * 1.2f, 0.0f, 0.0f));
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
            mMaterials.push_back(node->GetActor());
        }

        void CreateCamera()
        {
            ECS::Actor camera = ECS::CreateActor();
            camera.AddComponent<TransformComponent>(); // Placed by the CameraControlSystem
            camera.AddComponent<CameraComponent>()->SetPerspective(glm::radians(50.0f), 0.1f, 100.0f);
            camera.AddComponent<CameraOrbit>();
            CoreEngine::CameraManager::GetInstance().SetMainCamera(camera.GetID());
        }

        void CreateLights()
        {
            // Sun
            mSun = ECS::CreateActor();
            mSun.AddComponent<TransformComponent>()->SetForward(glm::vec3(-0.4f, -1.0f, -0.3f));
            mSun.AddComponent<LightComponent>(LightComponent::MakeDirectional(ColorRGBA(1.0f, 0.95f, 0.85f), 0.35f));

            // Point lights, each with a small unlit marker cube (a MeshComponent without a material,
            // so the vertex color shader draws it in the light's color), moved by the OrbitSystem.
            const ColorRGBA colors[3] = {{1.0f, 0.3f, 0.2f}, {0.3f, 1.0f, 0.4f}, {0.3f, 0.5f, 1.0f}};
            for (int index = 0; index < 3; ++index)
            {
                ECS::Actor light = ECS::CreateActor();
                light.AddComponent<TransformComponent>(glm::vec3(0.0f), IdentityRotation, glm::vec3(0.15f));
                light.AddComponent<MeshComponent>(MakeCube(colors[index]));
                light.AddComponent<Orbit>(3.8f, 1.4f + 0.4f * index, 0.7f + 0.25f * index, index * 2.0f * Pi / 3.0f);
                light.AddComponent<LightComponent>(LightComponent::MakePoint(colors[index], 6.0f, 7.0f));
                mPointLights.push_back(light);
            }

            // Spot light from above, turned by the SpotSweepSystem
            mSpot = ECS::CreateActor();
            mSpot.AddComponent<TransformComponent>(glm::vec3(0.0f, 5.0f, 0.0f))->SetForward(glm::vec3(0.0f, -1.0f, 0.0f));
            mSpot.AddComponent<LightComponent>(LightComponent::MakeSpot(glm::radians(12.0f), glm::radians(20.0f), ColorRGBA(1.0f, 0.95f, 0.8f), 30.0f, 12.0f));
            mSpot.AddComponent<SpotSweep>();
        }

        // Translucent cube: color.Alpha is its opacity, blended through its MeshConfigComponent.
        void CreateGlass(const glm::vec3& position, const ColorRGBA& color, const glm::vec3& spinSpeed)
        {
            ECS::Actor glass = CreateMesh(MakeCube(ColorRGBA(1, 1, 1)), position, glm::vec3(0.8f), [&](PhongMaterialData& material)
            {
                material.Diffuse = color;
                material.Shininess = 96.0f;
            }, spinSpeed);

            CoreEngine::MeshConfigComponent* config = glass.AddComponent<CoreEngine::MeshConfigComponent>(GetRenderer()->GetConfig());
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
            mMaterials.push_back(actor);

            if (spinSpeed != glm::vec3(0.0f))
            {
                actor.AddComponent<Spin>(spinSpeed);
            }
            return actor;
        }

        // ---------------------------------------------------------------------
        // Events
        // ---------------------------------------------------------------------

        void SubscribeEvents()
        {
            GetEventDispatcher()->AddEventListener<CoreEngine::KeyBoardKeyEventContext>([this](const CoreEngine::KeyBoardKeyEventContext& e)
            {
                if (e.GetState() != CoreEngine::KeyboardKeyState::Pressed)
                {
                    return false;
                }

                switch (e.GetKey())
                {
                case KeyboardKey::One:
                    ToggleLights("Sun", {mSun});
                    return true;
                case KeyboardKey::Two:
                    ToggleLights("Point lights", mPointLights);
                    return true;
                case KeyboardKey::Three:
                    ToggleLights("Spot light", {mSpot});
                    return true;
                case KeyboardKey::M:
                    ToggleMaterials();
                    return true;
                case KeyboardKey::Space:
                    TogglePause();
                    return true;
                default:
                    return false;
                }
            });

            GetEventDispatcher()->AddEventListener<CoreEngine::MouseScrollEventContext>([](const CoreEngine::MouseScrollEventContext& e)
            {
                for (CameraOrbit& orbit : ECS::ComponentManager::GetInstance().GetEnabledComponents<CameraOrbit>())
                {
                    orbit.PendingZoom += static_cast<float>(e.GetDeltaY());
                }
                return false;
            });
        }

        // Enables or disables the LightComponents of the actors (their markers stay visible).
        static void ToggleLights(const char* name, const std::vector<ECS::Actor>& actors)
        {
            bool enabled = false;
            for (const ECS::Actor& actor : actors)
            {
                if (LightComponent* light = actor.GetComponent<LightComponent>())
                {
                    light->SetEnabled(!light->IsEnabled());
                    enabled = light->IsEnabled();
                }
            }
            IP_CLIENT_DEBUG("{} {}", name, enabled ? "on" : "off");
        }

        // A disabled MeshMaterialComponent makes the renderer fall back to the vertex color shader.
        void ToggleMaterials()
        {
            mMaterialsEnabled = !mMaterialsEnabled;
            for (const ECS::Actor& actor : mMaterials)
            {
                if (MeshMaterialComponent* material = actor.GetComponent<MeshMaterialComponent>())
                {
                    material->SetEnabled(mMaterialsEnabled);
                }
            }
            IP_CLIENT_DEBUG("Materials {}", mMaterialsEnabled ? "on" : "off");
        }

        // A disabled system is skipped by ECS::Update.
        void TogglePause()
        {
            mPaused = !mPaused;
            ECS::SystemManager& systems = ECS::SystemManager::GetInstance();
            systems.GetSystem<SpinSystem>()->SetEnabled(!mPaused);
            systems.GetSystem<OrbitSystem>()->SetEnabled(!mPaused);
            systems.GetSystem<SpotSweepSystem>()->SetEnabled(!mPaused);
            IP_CLIENT_DEBUG("Animation {}", mPaused ? "paused" : "resumed");
        }

    private:
        ECS::Actor mSun;
        ECS::Actor mSpot;
        std::vector<ECS::Actor> mPointLights;
        std::vector<ECS::Actor> mMaterials; // Actors with a MeshMaterialComponent
        Unique<Node> mSceneRoot; // Owns the robot's nodes
        bool mMaterialsEnabled = true;
        bool mPaused = false;
    };
}

int main()
{
    try
    {
        CoreEngine::ApplicationConfiguration config{1280, 720, "CoreEngine Scene Demo"};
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
