#pragma once
#include "../../ActiveAssert.hpp"
#include "ShadowApplication.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/LightData.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Renderer/ShaderUniforms.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

// The light a surface gets, against values computed by hand: a white plane seen from straight above, without ambient
// nor specular, so a pixel is the light's color times its attenuation.
class LightApplication : public CoreEngine::Application {
public:
    explicit LightApplication(CoreEngine::ApplicationConfiguration& config) : Application(config) {}
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer() { return CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>(); }

    void OnInitClient() override {
        CoreEngine::ECS::Actor viewer = CoreEngine::ECS::CreateActor();
        auto* viewerTransform = viewer.AddComponent<CoreEngine::TransformComponent>();
        viewerTransform->SetPosition(glm::vec3(0, 12, 0));
        viewerTransform->LookAt(glm::vec3(0), glm::vec3(0, 0, -1));
        mViewerTransform = viewerTransform;
        camera = viewer.AddComponent<CoreEngine::CameraComponent>();
        camera->SetOrthographic(4.0f, 0.1f, 100.0f);

        mPlane = ShadowApplication::CreateMeshActor(ShadowApplication::CreatePlane(10), glm::vec3(0));
        auto& material = mPlane.GetComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PhongMaterialData>();
        material.Specular = CoreEngine::ColorRGBA(0, 0, 0);

        CoreEngine::LightManager::GetInstance().SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));
    }

    static void Render() { GetRenderer()->OnUpdate(0.0f); }

    // The red of the pixel showing the world position in the last image drawn by Render().
    int Read(const glm::vec3& world) const {
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        const glm::vec3 screen = glm::project(world, camera->GetViewMatrix(), camera->GetProjectionMatrix(), glm::vec4(0, 0, viewport.Width, viewport.Height));
        unsigned char pixel[4] = {};
        glReadPixels(static_cast<GLint>(screen.x), static_cast<GLint>(screen.y), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        assert(glGetError() == GL_NO_ERROR);
        return pixel[0];
    }

    // A point light straight above the plane at height d gives intensity / d^2 there: with 0.5 * d^2 it is 0.5 at every
    // height, also below 1 m. Its range is far enough for the window to stay 1.
    void CheckInverseSquareFalloff() {
        CoreEngine::ECS::Actor bulb = CoreEngine::ECS::CreateActor();
        auto* transform = bulb.AddComponent<CoreEngine::TransformComponent>();
        auto* light = bulb.AddComponent<CoreEngine::PointLightComponent>(CoreEngine::ColorRGBA(1, 1, 1), 1.0f, 1000.0f);
        for (float height : {0.25f, 0.5f, 1.0f, 2.0f, 4.0f}) {
            transform->SetPosition(glm::vec3(0, height, 0));
            light->Intensity = 0.5f * height * height;
            Render();
            const int red = Read(glm::vec3(0));
            std::cout << "  point light at " << height << " m: " << red << ", expected 128\n";
            assert(std::abs(red - 128) <= 2);
        }
        light->SetEnabled(false);
    }

    // Intensities are in the units of glTF: a directional light of 0.5 lx and a point or spot light of 2 cd at 2 m (2 / 2^2
    // = 0.5 lx) light the plane the same, half of the 1 lx that shows a white surface as white.
    void CheckLightUnits() {
        CoreEngine::ECS::Actor lamp = CoreEngine::ECS::CreateActor();
        auto* transform = lamp.AddComponent<CoreEngine::TransformComponent>();
        transform->SetPosition(glm::vec3(0, 2, 0));
        transform->SetForward(glm::vec3(0, -1, 0), glm::vec3(0, 0, -1));
        const CoreEngine::ColorRGBA white(1, 1, 1);
        const auto check = [this](const char* name, auto* light) {
            Render();
            const int red = Read(glm::vec3(0));
            std::cout << "  " << name << ": " << red << ", expected 128\n";
            assert(std::abs(red - 128) <= 2);
            light->SetEnabled(false);
        };
        check("directional light of 0.5 lx", lamp.AddComponent<CoreEngine::DirectionalLightComponent>(white, 0.5f));
        check("point light of 2 cd at 2 m", lamp.AddComponent<CoreEngine::PointLightComponent>(white, 2.0f, 1000.0f));
        check("spot light of 2 cd at 2 m", lamp.AddComponent<CoreEngine::SpotLightComponent>(glm::radians(20.0f), glm::radians(30.0f), white, 2.0f, 1000.0f));
    }

    // Between its two cones a spot light fades as in the reference code of KHR_lights_punctual: the square of how far the
    // cosine of the angle is from the outer cone's to the inner cone's. The light is 4 m above the plane, pointing down.
    void CheckSpotCone() {
        const float height = 4.0f;
        CoreEngine::ECS::Actor lamp = CoreEngine::ECS::CreateActor();
        auto* transform = lamp.AddComponent<CoreEngine::TransformComponent>();
        transform->SetPosition(glm::vec3(0, height, 0));
        transform->SetForward(glm::vec3(0, -1, 0), glm::vec3(0, 0, -1));
        auto* light = lamp.AddComponent<CoreEngine::SpotLightComponent>(glm::radians(15.0f), glm::radians(30.0f), CoreEngine::ColorRGBA(1, 1, 1), 0.8f * height * height, 1000.0f);

        const auto check = [&](float degrees) {
            const float cosine = std::cos(glm::radians(degrees)), cosInner = std::cos(light->InnerConeAngle), cosOuter = std::cos(light->OuterConeAngle);
            const float fade = std::clamp((cosine - cosOuter) / std::max(cosInner - cosOuter, 0.001f), 0.0f, 1.0f);
            const int expected = static_cast<int>(std::lround(255.0f * 0.8f * cosine * cosine * cosine * fade * fade));
            const int red = Read(glm::vec3(height * std::tan(glm::radians(degrees)), 0, 0));
            std::cout << "  spot cone 15 to " << glm::degrees(light->OuterConeAngle) << " degrees, at " << degrees << ": " << red << ", expected " << expected << "\n" << std::flush;
            assert(std::abs(red - expected) <= 6);
        };
        Render();
        for (float degrees : {0.0f, 10.0f, 17.0f, 20.0f, 22.5f, 25.0f, 28.0f, 32.0f}) check(degrees);
        // Both cones the same: a sharp edge
        light->OuterConeAngle = light->InnerConeAngle;
        Render();
        for (float degrees : {0.0f, 12.0f, 18.0f}) check(degrees);
        light->SetEnabled(false);
    }

    // The blur of a point light's shadow doesn't move the shadow. The light at (-2, 4, 0) shines on a cube of 1 m standing
    // on the plane: its top edge at (0.5, 1) ends the shadow at x = 2.5 * 4 / 3 - 2 = 1.333. However wide the blur is, the
    // shadow is half as dark there, starts right at the foot of the cube, and leaves the lit side of the cube alone.
    void CheckPointShadowEdge() {
        CoreEngine::ECS::Actor cube = ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), glm::vec3(0, 0.5f, 0));
        CoreEngine::ECS::Actor bulb = CoreEngine::ECS::CreateActor();
        bulb.AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(-2, 4, 0));
        auto* light = bulb.AddComponent<CoreEngine::PointLightComponent>(CoreEngine::ColorRGBA(1, 1, 1), 15.0f, 1000.0f);
        auto& lights = CoreEngine::LightManager::GetInstance();
        const CoreEngine::ShadowSettings before = lights.GetShadowSettings();

        const float step = 0.01f;
        const auto readRow = [&](float from, float to) {
            std::vector<float> row;
            const int count = static_cast<int>((to - from) / step);
            row.reserve(count);
            for (int index = 0; index < count; ++index) row.push_back(static_cast<float>(Read(glm::vec3(from + static_cast<float>(index) * step, 0, 0))));
            return row;
        };
        // How much of the light arrives, along x on both sides of the cube
        const auto measure = [&](float from, float to) {
            light->CastShadows = false;
            Render();
            const std::vector<float> lit = readRow(from, to);
            light->CastShadows = true;
            Render();
            std::vector<float> row = readRow(from, to);
            for (size_t index = 0; index < row.size(); ++index) row[index] /= lit[index];
            return row;
        };
        bool passed = true;
        for (float radius : {0.0f, 0.01f, 0.03f}) {
            CoreEngine::ShadowSettings settings = before;
            settings.PointPcfDiskRadius = radius;
            lights.SetShadowSettings(settings);

            const std::vector<float> behind = measure(0.55f, 2.5f), front = measure(-2.5f, -0.55f);
            size_t edge = behind.size();
            while (edge > 0 && behind[edge - 1] > 0.5f) --edge;
            const float end = 0.55f + static_cast<float>(edge) * step;
            const float darkestInFront = *std::min_element(front.begin(), front.end());
            std::cout << "  point PCF disk " << radius << ": the shadow ends at " << end << ", expected 1.333; light at the foot behind the cube "
                      << behind.front() << ", expected 0; least light in front of it " << darkestInFront << ", expected 1\n" << std::flush;
            passed &= std::abs(end - 1.333f) < 0.05f && behind.front() < 0.1f && darkestInFront > 0.97f;
        }
        assert(passed);
        lights.SetShadowSettings(before);
        light->SetEnabled(false);
        cube.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
    }

    // How far the edge at z = 0.5 of the shadow around (2, 0, 0) fades, in shadow map texels (of texel meters): reads the
    // plane from the middle of the shadow to the light, in steps of a tenth of a texel.
    float MeasureShadowEdge(float texel) {
        Render();
        const int shadowed = Read(glm::vec3(2, 0, 0)), lit = Read(glm::vec3(2, 0, 1.0f));
        assert(shadowed + 60 < lit);
        float first = 1.0f, last = 0.0f;
        const int steps = static_cast<int>(10.0f / texel);
        for (int step = 0; step < steps; ++step) {
            const float z = static_cast<float>(step) * texel * 0.1f;
            const int red = Read(glm::vec3(2, 0, z));
            if (red > shadowed + 1 && red < lit - 1) {
                first = std::min(first, z);
                last = std::max(last, z);
            }
        }
        return std::max(last - first, 0.0f) / texel;
    }

    // How wide (meters) a texel of the first shadow map of the last image drawn is, read back from its LightBlock.
    static float ReadShadowTexelSize()
    {
        GLint buffer = 0;
        glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, CoreEngine::LIGHT_BLOCK_BINDING_POINT, &buffer);
        CoreEngine::LightBlockData block = {};
        glBindBuffer(GL_UNIFORM_BUFFER, static_cast<GLuint>(buffer));
        glGetBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(block), &block);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
        assert(glGetError() == GL_NO_ERROR);
        const glm::mat4& lightSpace = block.ShadowMatrices[0];
        const float uvPerMeter = 0.5f * glm::length(glm::vec3(lightSpace[0][0], lightSpace[1][0], lightSpace[2][0]));
        const float tileTexels =
            static_cast<float>(CoreEngine::LightManager::GetInstance().GetShadowSettings().AtlasSize) * 0.5f;
        return 1.0f / (uvPerMeter * tileTexels);
    }

    // PCF averages (2r + 1)^2 samples one shadow map texel apart, so the edge of a shadow fades over 2r texels. The light
    // travels along (1, -1, 0): the cube at height 2 shadows the plane at x = 2, and the edge of its shadow at z = 0.5 is
    // as long in the shadow map as on the plane. More lights with a shadow don't make the texels larger.
    void CheckPcfWidth() {
        CoreEngine::ECS::Actor cube = ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), glm::vec3(0, 2, 0));
        // Hidden under the plane, far from the camera: the cascade reaches down to it, so its texels are several pixels wide
        const CoreEngine::ECS::Actor deep =
            ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), glm::vec3(0, -30, 0));
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sun.AddComponent<CoreEngine::TransformComponent>()->SetForward(glm::normalize(glm::vec3(1, -1, 0)), glm::vec3(0, 0, 1));
        auto* light = sun.AddComponent<CoreEngine::DirectionalLightComponent>();
        light->CastShadows = true;

        auto& lights = CoreEngine::LightManager::GetInstance();
        const CoreEngine::ShadowSettings before = lights.GetShadowSettings();
        for (int radius : {0, 1, 2, 3}) {
            CoreEngine::ShadowSettings settings = before;
            settings.SoftShadow = CoreEngine::SoftShadowSpec::PCF;
            settings.PcfKernelRadius = radius;
            settings.AtlasSize = 1024; // Large texels: a light's map is half as wide as the atlas
            settings.CascadeCount = 1;
            lights.SetShadowSettings(settings);
            Render();
            const float texel = ReadShadowTexelSize();

            const float width = MeasureShadowEdge(texel);
            std::cout << "  PCF radius " << radius << ": the edge fades over " << width << " texels of " << texel
                      << " m, expected " << 2 * radius << "\n";
            assert(std::abs(width - 2.0f * radius) < 0.5f);

            // Spot lights without light, each with a shadow map: 1 + 4 maps, then 1 + 8
            for (int spotCount : {4, 8}) {
                std::vector<CoreEngine::ECS::Actor> spots;
                for (int index = 0; index < spotCount; ++index) {
                    spots.push_back(CoreEngine::ECS::CreateActor());
                    spots.back().AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(0, 5, 0));
                    auto* spot = spots.back().AddComponent<CoreEngine::SpotLightComponent>();
                    spot->Intensity = 0.0f;
                    spot->CastShadows = true;
                }
                const float widthOfMany = MeasureShadowEdge(texel);
                std::cout << "    with " << spotCount << " more shadow maps: " << widthOfMany << "\n";
                assert(std::abs(widthOfMany - width) < 0.15f);
                for (CoreEngine::ECS::Actor& spot : spots) CoreEngine::ECS::DestroyActor(spot);
            }
        }
        lights.SetShadowSettings(before);
        light->SetEnabled(false);
        cube.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
        deep.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
    }

    // Every light with CastShadows has its shadow, whatever their number: lights around a cube that all shine on it, up to
    // as many as the LightBlock holds of each type. Where the cube shadows a light, turning that light's shadow off must
    // bring back its whole light, as when it shines alone.
    void CheckEveryLightCastsItsShadow() {
        CoreEngine::ECS::Actor cube = ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), glm::vec3(0, 0.5f, 0));

        struct ShadowedLight {
            CoreEngine::ECS::IComponent* Component;
            bool* CastShadows;
            glm::vec3 InShadow;
        };
        for (const std::string type : {"directional", "spot", "point"}) {
            const int count = type == "directional" ? CoreEngine::MAX_DIRECTIONAL_LIGHTS : type == "spot" ? CoreEngine::MAX_SPOT_LIGHTS : CoreEngine::MAX_POINT_LIGHTS;
            std::vector<CoreEngine::ECS::Actor> actors;
            std::vector<ShadowedLight> lights;
            // Together they stay below 1, so nothing is cut
            const float brightness = 0.9f / static_cast<float>(count);
            for (int index = 0; index < count; ++index) {
                const float angle = glm::radians(360.0f * static_cast<float>(index) / static_cast<float>(count));
                const glm::vec3 side(std::cos(angle), 0, std::sin(angle));
                const CoreEngine::ColorRGBA white(1, 1, 1);
                actors.push_back(CoreEngine::ECS::CreateActor());
                CoreEngine::ECS::Actor& actor = actors.back();
                auto* transform = actor.AddComponent<CoreEngine::TransformComponent>();
                transform->SetPosition(side * 2.0f + glm::vec3(0, 2.5f, 0));
                transform->SetForward(glm::normalize(-side * 2.0f - glm::vec3(0, 2.0f, 0)));
                const glm::vec3 inShadow = side * -0.8f;
                if (type == "directional") {
                    auto* light = actor.AddComponent<CoreEngine::DirectionalLightComponent>(white, brightness);
                    lights.push_back({light, &light->CastShadows, inShadow});
                } else if (type == "spot") {
                    auto* light = actor.AddComponent<CoreEngine::SpotLightComponent>(glm::radians(30.0f), glm::radians(40.0f), white, brightness * 10.0f, 20.0f);
                    lights.push_back({light, &light->CastShadows, inShadow});
                } else {
                    auto* light = actor.AddComponent<CoreEngine::PointLightComponent>(white, brightness * 10.0f, 20.0f);
                    lights.push_back({light, &light->CastShadows, inShadow});
                }
            }

            for (ShadowedLight& light : lights) light.Component->SetEnabled(false);
            std::vector<int> alone;
            for (ShadowedLight& light : lights) {
                light.Component->SetEnabled(true);
                Render();
                alone.push_back(Read(light.InShadow));
                light.Component->SetEnabled(false);
            }
            for (ShadowedLight& light : lights) {
                light.Component->SetEnabled(true);
                *light.CastShadows = true;
            }
            std::cout << "  " << count << " " << type << " lights, taken by each one's shadow (its light alone):";
            bool allShadowed = true;
            for (size_t index = 0; index < lights.size(); ++index) {
                Render();
                const int shadowed = Read(lights[index].InShadow);
                *lights[index].CastShadows = false;
                Render();
                const int taken = Read(lights[index].InShadow) - shadowed;
                *lights[index].CastShadows = true;
                std::cout << " " << taken << "(" << alone[index] << ")";
                allShadowed &= alone[index] >= 5 && std::abs(taken - alone[index]) <= 2;
            }
            std::cout << "\n" << std::flush; // Before the assert
            assert(allShadowed);
            for (CoreEngine::ECS::Actor& actor : actors) CoreEngine::ECS::DestroyActor(actor);
        }
        cube.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
    }

    // Exposure and tone mapping of the lit color c (gamma encoded): (c^2.2 * 2^EV), with Reinhard x / (1 + x), then
    // ^(1/2.2). Without them every c above 1 is the same white, so what several lights add up to loses its shadows.
    void CheckToneMapping() {
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sun.AddComponent<CoreEngine::TransformComponent>()->SetForward(glm::vec3(0, -1, 0), glm::vec3(0, 0, 1));
        auto* light = sun.AddComponent<CoreEngine::DirectionalLightComponent>();
        auto& lights = CoreEngine::LightManager::GetInstance();

        struct Case { float Intensity; CoreEngine::ToneMappingSpec ToneMapping; float Exposure; int Expected; };
        const Case cases[] = {
            {0.5f, CoreEngine::ToneMappingSpec::None, 0.0f, 128}, {1.0f, CoreEngine::ToneMappingSpec::None, 0.0f, 255},
            {2.0f, CoreEngine::ToneMappingSpec::None, 0.0f, 255}, {1.0f, CoreEngine::ToneMappingSpec::None, -1.0f, 186},
            {0.5f, CoreEngine::ToneMappingSpec::None, 1.0f, 175}, {1.0f, CoreEngine::ToneMappingSpec::Reinhard, 0.0f, 186},
            {2.0f, CoreEngine::ToneMappingSpec::Reinhard, 0.0f, 233}, {4.0f, CoreEngine::ToneMappingSpec::Reinhard, 0.0f, 250},
            {2.0f, CoreEngine::ToneMappingSpec::Reinhard, -1.0f, 216}};
        for (const Case& test : cases) {
            light->Intensity = test.Intensity;
            lights.SetToneMapping(test.ToneMapping);
            camera->SetExposure(test.Exposure);
            Render();
            const int red = Read(glm::vec3(0));
            std::cout << "  light " << test.Intensity << (test.ToneMapping == CoreEngine::ToneMappingSpec::None ? ", no tone mapping" : ", Reinhard") << ", " << test.Exposure << " EV: " << red << ", expected " << test.Expected << "\n";
            assert(std::abs(red - test.Expected) <= 2);
        }
        lights.SetToneMapping(CoreEngine::ToneMappingSpec::None);
        camera->SetExposure(0.0f);
        light->SetEnabled(false);
    }

    // With the renderer's back face culling on, a mirrored mesh without a MeshConfigComponent still shows its front:
    // the model matrix turns its winding around.
    void CheckMirroredCulling()
    {
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sun.AddComponent<CoreEngine::TransformComponent>()->SetForward(glm::vec3(0, -1, 0), glm::vec3(0, 0, 1));
        auto* light = sun.AddComponent<CoreEngine::DirectionalLightComponent>();
        auto* transform = mPlane.GetComponent<CoreEngine::TransformComponent>();
        const CoreEngine::RendererConfiguration before = GetRenderer()->GetConfig();
        CoreEngine::RendererConfiguration culling = before;
        culling.CullFaceOptions.Enabled = true;
        GetRenderer()->Config(culling);

        const auto check = [this](const char* name, int expected) {
            Render();
            const int red = Read(glm::vec3(0));
            std::cout << "  culling, " << name << ": " << red << ", expected " << expected << "\n" << std::flush;
            assert(std::abs(red - expected) <= 2);
        };
        check("front face", 255);
        transform->SetScale(glm::vec3(-1, 1, 1));
        check("mirrored front face", 255);
        // Turned upside down, the camera sees the back: culled, mirrored or not
        transform->SetRotationEuler(glm::vec3(glm::radians(180.0f), 0, 0));
        check("mirrored back face", 0);
        transform->SetScale(glm::vec3(1));
        check("back face", 0);

        transform->SetRotation(glm::quat(1, 0, 0, 0));
        GetRenderer()->Config(before);
        light->SetEnabled(false);
    }

    // An orthographic camera looks along parallel lines: under a light from straight above, a plane seen from straight
    // above has the same highlight everywhere, however near the camera is.
    void CheckOrthographicViewDirection()
    {
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sun.AddComponent<CoreEngine::TransformComponent>()->SetForward(glm::vec3(0, -1, 0), glm::vec3(0, 0, 1));
        auto* light = sun.AddComponent<CoreEngine::DirectionalLightComponent>();
        const glm::vec3 viewerPosition = mViewerTransform->GetPosition();
        mViewerTransform->SetPosition(glm::vec3(0, 1, 0));
        auto* material = mPlane.GetComponent<CoreEngine::MeshMaterialComponent>();

        const auto check = [this](const char* name) {
            Render();
            const int center = Read(glm::vec3(0));
            const int side = Read(glm::vec3(1, 0, 0));
            const int corner = Read(glm::vec3(1.5f, 0, 1.5f));
            std::cout << "  orthographic highlight, " << name << ": " << center << ", " << side << ", " << corner
                      << ", expected three times the same\n"
                      << std::flush;
            assert(center > 50);
            assert(std::abs(side - center) <= 2);
            assert(std::abs(corner - center) <= 2);
        };

        light->Intensity = 0.5f;
        auto& phong = material->EmplaceMaterialData<CoreEngine::PhongMaterialData>();
        phong.Diffuse = CoreEngine::ColorRGBA(0, 0, 0);
        check("Phong");
        light->Intensity = 0.1f;
        auto& pbr = material->EmplaceMaterialData<CoreEngine::PbrMaterialData>();
        pbr.Metallic = 1.0f;
        pbr.Roughness = 0.5f;
        check("PBR");

        auto& plain = material->EmplaceMaterialData<CoreEngine::PhongMaterialData>();
        plain.Specular = CoreEngine::ColorRGBA(0, 0, 0);
        mViewerTransform->SetPosition(viewerPosition);
        light->SetEnabled(false);
    }

    // Blending meshes are drawn from the farthest to the nearest. For an orthographic camera that is by depth: a mesh
    // above another one is nearer, even when its bounds center is far to the side.
    void CheckOrthographicTransparentOrder()
    {
        const glm::vec3 viewerPosition = mViewerTransform->GetPosition();
        mViewerTransform->SetPosition(glm::vec3(0, 3, 0));
        auto* planeMesh = mPlane.GetComponent<CoreEngine::MeshComponent>();
        planeMesh->SetEnabled(false);

        const auto createBlended = [](const glm::vec3& position, const CoreEngine::ColorRGBA& color) {
            CoreEngine::MeshData data = ShadowApplication::CreatePlane(4);
            data.Colors.assign(data.Positions.size(), color);
            CoreEngine::ECS::Actor actor = CoreEngine::ECS::CreateActor();
            actor.AddComponent<CoreEngine::TransformComponent>()->SetPosition(position);
            actor.AddComponent<CoreEngine::MeshComponent>(std::move(data));
            auto* config = actor.AddComponent<CoreEngine::MeshConfigComponent>(GetRenderer()->GetConfig());
            config->BlendOptions.Enabled = true;
            config->BlendOptions.SourceFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::SourceAlpha;
            config->BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha;
            return actor;
        };
        Render();
        const int background = Read(glm::vec3(0));
        const CoreEngine::ECS::Actor upper = createBlended(glm::vec3(3.5f, 1, 0), CoreEngine::ColorRGBA(1, 0, 0, 0.5f));
        const CoreEngine::ECS::Actor lower = createBlended(glm::vec3(0), CoreEngine::ColorRGBA(0, 0, 0, 0.5f));
        Render();
        const int red = Read(glm::vec3(0));
        const int expected = 128 + background / 4;
        std::cout << "  orthographic transparent order: " << red << ", expected " << expected << "\n" << std::flush;
        assert(std::abs(red - expected) <= 3);

        upper.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
        lower.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
        planeMesh->SetEnabled(true);
        mViewerTransform->SetPosition(viewerPosition);
    }

    // A MeshConfigComponent made without the renderer's configuration tests and writes depth: it is added to change
    // one state (here CastShadows), and the mesh stays behind what is in front of it.
    void CheckDefaultMeshConfigKeepsDepth()
    {
        const glm::vec3 viewerPosition = mViewerTransform->GetPosition();
        mViewerTransform->SetPosition(glm::vec3(0, 3, 0));
        auto* planeMesh = mPlane.GetComponent<CoreEngine::MeshComponent>();
        planeMesh->SetEnabled(false);

        const auto createColored = [](float height, const CoreEngine::ColorRGBA& color) {
            CoreEngine::MeshData data = ShadowApplication::CreatePlane(4);
            data.Colors.assign(data.Positions.size(), color);
            CoreEngine::ECS::Actor actor = CoreEngine::ECS::CreateActor();
            actor.AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(0, height, 0));
            actor.AddComponent<CoreEngine::MeshComponent>(std::move(data));
            return actor;
        };
        const CoreEngine::ECS::Actor upper = createColored(1.0f, CoreEngine::ColorRGBA(1, 0, 0));
        CoreEngine::ECS::Actor lower = createColored(0.0f, CoreEngine::ColorRGBA(0, 0, 0));
        lower.AddComponent<CoreEngine::MeshConfigComponent>()->CastShadows = false;
        Render();
        const int red = Read(glm::vec3(0));
        std::cout << "  a mesh with a default configuration behind another: " << red << ", expected 255\n"
                  << std::flush;
        assert(red >= 250);

        upper.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
        lower.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
        planeMesh->SetEnabled(true);
        mViewerTransform->SetPosition(viewerPosition);
    }

    void OnLoopClient() override {
        if (checked) return;
        CheckDefaultMeshConfigKeepsDepth();
        CheckOrthographicTransparentOrder();
        CheckOrthographicViewDirection();
        CheckMirroredCulling();
        CheckInverseSquareFalloff();
        CheckLightUnits();
        CheckSpotCone();
        CheckPointShadowEdge();
        CheckPcfWidth();
        CheckToneMapping();
        CheckEveryLightCastsItsShadow();
        checked = true;
        RequestClose();
    }

private:
    CoreEngine::CameraComponent* camera = nullptr;
    CoreEngine::ECS::Actor mPlane;
    CoreEngine::TransformComponent* mViewerTransform = nullptr;
};
