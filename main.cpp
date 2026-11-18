// CoreEngine demo: a small 3D scene drawn by the RendererSystem from ECS components.
//
//   TransformComponent     - position / rotation / scale, sent by the renderer as uModel / uNormalMatrix,
//                            so the meshes stay in local space and spinning costs no re-upload
//   MeshComponent          - geometry (cubes, ground) uploaded and drawn by the RendererSystem
//   MeshMaterialComponent  - PhongMaterialData on the shared Phong shader; without it a mesh is drawn with
//                            its vertex colors (the light markers, and every cube while M is toggled)
//   MeshConfigComponent    - render states for one mesh only: the glass cubes blend, so the renderer draws them
//                            after the opaque meshes, sorted from the farthest to the nearest
//   CameraComponent        - orbit camera, registered as the CameraManager's main camera
//   LightComponent         - one directional sun, three orbiting point lights, one sweeping spot light,
//                            gathered by the LightManager into the LightBlock every frame

#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/LightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/glm.hpp>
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
using CoreEngine::PhongMaterialData;
using CoreEngine::TransformComponent;

namespace
{
    constexpr float Pi = 3.14159265f;

    // -------------------------------------------------------------------------
    // Meshes (local space, centered on the origin)
    // -------------------------------------------------------------------------

    // Unit cube: 4 vertices per face so every face has its own normal. colors[face] tints each face.
    MeshData MakeCube(const ColorRGBA (&colors)[6])
    {
        // Outward normal and one in-plane axis per face; the other axis is cross(normal, axis).
        static const glm::vec3 Normals[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        static const glm::vec3 Axes[6] = {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {-1, 0, 0}};

        MeshData mesh;
        for (int face = 0; face < 6; ++face)
        {
            const glm::vec3 normal = Normals[face];
            const glm::vec3 u = Axes[face] * 0.5f;
            const glm::vec3 v = glm::cross(normal, Axes[face]) * 0.5f;
            const glm::vec3 center = normal * 0.5f;
            const unsigned int first = static_cast<unsigned int>(mesh.Positions.size());

            const glm::vec3 corners[4] = {center - u - v, center + u - v, center + u + v, center - u + v};
            const glm::vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            for (int corner = 0; corner < 4; ++corner)
            {
                mesh.Positions.push_back(corners[corner]);
                mesh.Normals.push_back(normal);
                mesh.TextureCoordinates.push_back(uvs[corner]);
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

    // Square on the XZ plane facing +Y, size x size.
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

    // -------------------------------------------------------------------------
    // Demo components: plain data
    // -------------------------------------------------------------------------

    struct Spin : public ECS::IComponent
    {
        explicit Spin(const glm::vec3& speed)
            : Speed(speed)
        {
        }

        glm::vec3 Speed; // Radians per second around the local X and Y axes
    };

    // Circles around Center at Radius, used by the point lights.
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

    // Swings a spot light's direction around the vertical axis.
    struct SpotSweep : public ECS::IComponent
    {
        float Angle = 0.0f;
        float Speed = 0.8f; // Radians per second
        float Tilt = 0.6f;  // How far from straight down the cone points
    };

    // Orbit camera state, applied to the CameraComponent of the same actor.
    struct CameraOrbit : public ECS::IComponent
    {
        glm::vec3 Target = glm::vec3(0.0f, 0.5f, 0.0f);
        float Distance = 9.0f;
        float Azimuth = 0.6f;    // Around Y
        float Elevation = 0.45f; // Above the XZ plane
        float PendingZoom = 0.0f; // Mouse wheel steps since the last frame
    };

    // -------------------------------------------------------------------------
    // Demo systems
    // -------------------------------------------------------------------------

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
                // Keyboard: arrows / WASD rotate, Q/E zoom. Mouse: left drag rotates, wheel zooms.
                float rotateX = 0.0f, rotateY = 0.0f, zoom = orbit.PendingZoom;
                if (CoreEngine::KeyboardInput* keyboard = mInput.KeyboardInput)
                {
                    if (keyboard->CheckIsPressed(KeyboardKey::Left) || keyboard->CheckIsPressed(KeyboardKey::A)) rotateX -= 1.5f * deltaTime;
                    if (keyboard->CheckIsPressed(KeyboardKey::Right) || keyboard->CheckIsPressed(KeyboardKey::D)) rotateX += 1.5f * deltaTime;
                    if (keyboard->CheckIsPressed(KeyboardKey::Up) || keyboard->CheckIsPressed(KeyboardKey::W)) rotateY += 1.0f * deltaTime;
                    if (keyboard->CheckIsPressed(KeyboardKey::Down) || keyboard->CheckIsPressed(KeyboardKey::S)) rotateY -= 1.0f * deltaTime;
                    if (keyboard->CheckIsPressed(KeyboardKey::Q)) zoom += 4.0f * deltaTime;
                    if (keyboard->CheckIsPressed(KeyboardKey::E)) zoom -= 4.0f * deltaTime;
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

                if (CameraComponent* camera = components.GetComponentByEntityID<CameraComponent>(orbit.GetOwner()))
                {
                    const glm::vec3 offset(
                        std::cos(orbit.Elevation) * std::sin(orbit.Azimuth),
                        std::sin(orbit.Elevation),
                        std::cos(orbit.Elevation) * std::cos(orbit.Azimuth));
                    camera->LookAt(orbit.Target + offset * orbit.Distance, orbit.Target);
                }
            }
        }

    private:
        const CoreEngine::InputState& mInput; // Owned by the application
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
                if (LightComponent* light = components.GetComponentByEntityID<LightComponent>(sweep.GetOwner()))
                {
                    light->Direction = glm::vec3(std::cos(sweep.Angle) * sweep.Tilt, -1.0f, std::sin(sweep.Angle) * sweep.Tilt);
                }
            }
        }
    };

    // LightComponents keep their own position: put them where their actor's TransformComponent is.
    class LightFollowSystem : public ECS::ISystem
    {
    public:
        void OnUpdate(float) override
        {
            ECS::ComponentManager& components = ECS::ComponentManager::GetInstance();
            for (LightComponent& light : components.GetAllComponents<LightComponent>())
            {
                if (const TransformComponent* transform = components.GetComponentByEntityID<TransformComponent>(light.GetOwner()))
                {
                    light.Position = transform->GetPosition();
                }
            }
        }
    };

    // -------------------------------------------------------------------------
    // Application
    // -------------------------------------------------------------------------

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

        void OnLoopClient() override
        {
            CoreEngine::KeyboardInput* keyboard = GetInput().KeyboardInput;
            if (keyboard && keyboard->CheckIsPressed(KeyboardKey::Escape))
            {
                RequestClose();
            }

            // The RendererSystem draws after this, into a cleared frame.
            GetRenderer()->GetRendererCommand()->ClearBuffers(CoreEngine::ClearBufferMasks::Color | CoreEngine::ClearBufferMasks::Depth);
            ECS::Update(GetTime()->GetDeltaTime());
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
            CoreEngine::RendererConfiguration config = GetRenderer()->GetConfig();
            config.ClearBufferColor = {0.05f, 0.06f, 0.09f, 1.0f};
            config.DepthOptions.Enabled = true;
            config.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
            config.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
            GetRenderer()->Config(config);

            CoreEngine::LightManager::GetInstance().SetAmbient(ColorRGBA(0.12f, 0.12f, 0.15f));
        }

        void CreateSystems()
        {
            ECS::SystemManager& systems = ECS::SystemManager::GetInstance();
            systems.AddSystem<CameraControlSystem>(GetInput());
            systems.AddSystem<SpinSystem>();
            systems.AddSystem<OrbitSystem>();
            systems.AddSystem<SpotSweepSystem>();
            systems.AddSystem<LightFollowSystem>();

            // The point lights follow their actor once OrbitSystem moved it.
            systems.AddDependency<LightFollowSystem, OrbitSystem>();
        }

        void CreateScene()
        {
            // Camera
            ECS::Actor camera = ECS::CreateActor();
            camera.AddComponent<CameraComponent>()->SetPerspective(glm::radians(50.0f), 0.1f, 100.0f);
            camera.AddComponent<CameraOrbit>();
            CoreEngine::CameraManager::GetInstance().SetMainCamera(camera.GetID());

            // Glass cubes, created before the opaque meshes on purpose: the renderer still draws them after,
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

            CreateLights();
        }

        void CreateLights()
        {
            // Sun
            mSun = ECS::CreateActor();
            mSun.AddComponent<LightComponent>(LightComponent::MakeDirectional(glm::vec3(-0.4f, -1.0f, -0.3f), ColorRGBA(1.0f, 0.95f, 0.85f), 0.35f));

            // Point lights: each one carries a small unlit marker cube (MeshComponent without a material,
            // so the vertex color shader draws it in the light's color).
            const ColorRGBA colors[3] = {{1.0f, 0.3f, 0.2f}, {0.3f, 1.0f, 0.4f}, {0.3f, 0.5f, 1.0f}};
            for (int index = 0; index < 3; ++index)
            {
                ECS::Actor light = ECS::CreateActor();
                light.AddComponent<TransformComponent>(glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), glm::vec3(0.15f));
                light.AddComponent<MeshComponent>(MakeCube(colors[index]));
                light.AddComponent<Orbit>(3.8f, 1.4f + 0.4f * index, 0.7f + 0.25f * index, index * 2.0f * Pi / 3.0f);
                light.AddComponent<LightComponent>(LightComponent::MakePoint(glm::vec3(0.0f), colors[index], 6.0f, 7.0f));
                mPointLights.push_back(light);
            }

            // Spot light from above, sweeping around
            mSpot = ECS::CreateActor();
            mSpot.AddComponent<LightComponent>(LightComponent::MakeSpot(glm::vec3(0.0f, 5.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), glm::radians(12.0f), glm::radians(20.0f), ColorRGBA(1.0f, 0.95f, 0.8f), 30.0f, 12.0f));
            mSpot.AddComponent<SpotSweep>();
        }

        // Translucent cube: color.Alpha is its opacity, blended by its MeshConfigComponent.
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

        // Actor with a TransformComponent, its local-space mesh and a MeshMaterialComponent whose PhongMaterialData is set up by setupMaterial.
        template <typename TSetup>
        ECS::Actor CreateMesh(const MeshData& local, const glm::vec3& position, const glm::vec3& scale, TSetup&& setupMaterial, const glm::vec3& spinSpeed = glm::vec3(0.0f))
        {
            ECS::Actor actor = ECS::CreateActor();
            actor.AddComponent<TransformComponent>(position, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), scale);
            actor.AddComponent<MeshComponent>(local);

            MeshMaterialComponent* material = actor.AddComponent<MeshMaterialComponent>(); // Null shader: the shared Phong shader
            setupMaterial(material->EmplaceMaterialData<PhongMaterialData>());
            mMaterials.push_back(actor);

            if (spinSpeed != glm::vec3(0.0f))
            {
                actor.AddComponent<Spin>(spinSpeed);
            }
            return actor;
        }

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
                    Toggle("Sun", {mSun});
                    return true;
                case KeyboardKey::Two:
                    Toggle("Point lights", mPointLights);
                    return true;
                case KeyboardKey::Three:
                    Toggle("Spot light", {mSpot});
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

        // Enables or disables the LightComponents of the actors (the markers stay visible).
        static void Toggle(const char* name, const std::vector<ECS::Actor>& actors)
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
