#include "../CoreTests.hpp"
#include "../CoreTestHelpers.hpp"

using namespace CoreEngine;

// A light actor at position (TransformComponent).
template <typename TLight, typename... Args>
static TLight* AddLightAt(const glm::vec3& position, Args&&... args)
{
    ECS::Actor actor = ECS::CreateActor();
    actor.AddComponent<TransformComponent>()->SetPosition(position);
    TLight* light = actor.AddComponent<TLight>(std::forward<Args>(args)...);
    light->CastShadows = true;
    return light;
}

static constexpr float ShadowSpotDistances[] = {4.f, 1.f, 3.f, 2.f};
static constexpr float ShadowPointDistances[] = {5.f, 1.f, 3.f};

// One directional light, four spot lights and three point lights that cast shadows, plus a point light that doesn't.
static void AddShadowSlotLights()
{
    AddLightAt<DirectionalLightComponent>(glm::vec3(0.f, 50.f, 0.f));
    for (const float distance : ShadowSpotDistances)
    {
        AddLightAt<SpotLightComponent>(glm::vec3(distance, 0.f, 0.f));
    }
    for (const float distance : ShadowPointDistances)
    {
        AddLightAt<PointLightComponent>(glm::vec3(0.f, 0.f, distance));
    }
    // Lights without CastShadows never get a slot
    AddLightAt<PointLightComponent>(glm::vec3(0.f, 0.f, .5f))->CastShadows = false;
}

// Shadow slots of LightManager::BuildLightBlock, in component order: the directional lights get an atlas tile per cascade,
// then the spot lights one each, the point lights a cubemap. Every light of the block that casts shadows gets its maps.
static void TestLightBlockShadowSlots()
{
    LightManager& lightManager = LightManager::GetInstance();
    lightManager.Clear();
    AddShadowSlotLights();

    LightBlockData lightBlock = {};
    ShadowCasterList casters;
    lightManager.BuildLightBlock(lightBlock, casters);

    CHECK(lightBlock.Counts.x == 1 && lightBlock.Counts.y == 4 && lightBlock.Counts.z == 4);
    CHECK(casters.MapCount == 5 && casters.PointMapCount == 3);
    CHECK(lightBlock.Directional[0].Shadow.x == 0.f && lightBlock.Directional[0].Shadow.z == 4.f);
    CHECK(casters.Maps[0].Type == ShadowCasterType::Directional && casters.Maps[0].TileCount == 4);
    for (int index = 0; index < 4; ++index)
    {
        const ShadowCaster& caster = casters.Maps[1 + index];
        CHECK(lightBlock.Spot[index].Shadow.x == static_cast<float>(4 + index));
        CHECK(
            caster.Type == ShadowCasterType::Spot && caster.Slot == 4 + index &&
            NearlyEqual(caster.Position.x, ShadowSpotDistances[index])
        );
    }
    for (int index = 0; index < 3; ++index)
    {
        const ShadowCaster& caster = casters.PointMaps[index];
        CHECK(lightBlock.Point[index].Shadow.x == static_cast<float>(index));
        CHECK(
            caster.Type == ShadowCasterType::Point && caster.Slot == index &&
            NearlyEqual(caster.Position.z, ShadowPointDistances[index])
        );
    }
    CHECK(lightBlock.Point[3].Shadow.x == NO_SHADOW_SLOT); // Without CastShadows
    CHECK(NearlyEqual(lightBlock.Point[1].Shadow.y, PointLightComponent().ShadowBias));
    lightManager.Clear();
    ECS::Shutdown();
}

static void TestLightBlockShadowSlotsFull()
{
    LightManager& lightManager = LightManager::GetInstance();
    lightManager.Clear();
    AddShadowSlotLights();
    LightBlockData lightBlock = {};
    ShadowCasterList casters;
    // As many lights as the block holds: each one still has a map of its own
    for (int index = 1; index < MAX_DIRECTIONAL_LIGHTS; ++index)
    {
        AddLightAt<DirectionalLightComponent>(glm::vec3(0.f));
    }
    for (int index = 4; index < MAX_SPOT_LIGHTS; ++index)
    {
        AddLightAt<SpotLightComponent>(glm::vec3(0.f));
    }
    for (int index = 4; index < MAX_POINT_LIGHTS; ++index)
    {
        AddLightAt<PointLightComponent>(glm::vec3(0.f));
    }
    lightManager.BuildLightBlock(lightBlock, casters);
    CHECK(
        casters.MapCount == MAX_DIRECTIONAL_LIGHTS + MAX_SPOT_LIGHTS && casters.PointMapCount == MAX_POINT_LIGHTS - 1
    );
    CHECK(lightBlock.Directional[MAX_DIRECTIONAL_LIGHTS - 1].Shadow.x == 12.f);
    CHECK(lightBlock.Spot[MAX_SPOT_LIGHTS - 1].Shadow.x == static_cast<float>(MAX_SHADOW_MAPS - 1));
    CHECK(lightBlock.Point[MAX_POINT_LIGHTS - 1].Shadow.x == static_cast<float>(MAX_POINT_LIGHTS - 2));
    lightManager.Clear();
    ECS::Shutdown();
}

static void TestLightBlockShadowSlotsOff()
{
    LightManager& lightManager = LightManager::GetInstance();
    lightManager.Clear();
    AddShadowSlotLights();
    LightBlockData lightBlock = {};
    ShadowCasterList casters;
    // Shadows off: every light is lit without a shadow
    ShadowSettings settings = lightManager.GetShadowSettings();
    settings.Enabled = false;
    lightManager.SetShadowSettings(settings);
    lightManager.BuildLightBlock(lightBlock, casters);
    CHECK(casters.Empty());
    CHECK(
        lightBlock.Directional[0].Shadow.x == NO_SHADOW_SLOT && lightBlock.Spot[1].Shadow.x == NO_SHADOW_SLOT &&
        lightBlock.Point[1].Shadow.x == NO_SHADOW_SLOT
    );
    settings.Enabled = true;
    lightManager.SetShadowSettings(settings);
    lightManager.Clear();
    ECS::Shutdown();
}

static void TestLightBlockShadowSlotsClampedSettings()
{
    LightManager& lightManager = LightManager::GetInstance();
    ShadowSettings settings = lightManager.GetShadowSettings();
    // The settings are clamped to the supported values
    settings.AtlasSize = 3000;
    settings.PointMapSize = 100000;
    settings.PcfKernelRadius = 9;
    settings.DirectionalDistance = 0.f;
    lightManager.SetShadowSettings(settings);
    CHECK(lightManager.GetShadowSettings().AtlasSize == 2048);
    CHECK(lightManager.GetShadowSettings().PointMapSize == 2048);
    CHECK(lightManager.GetShadowSettings().PcfKernelRadius == 3);
    CHECK(lightManager.GetShadowSettings().DirectionalDistance >= 1.f);
}

static void TestLightBlockShadowSlotsCascadeSettings()
{
    LightManager& lightManager = LightManager::GetInstance();
    lightManager.Clear();
    for (int index = 0; index < MAX_DIRECTIONAL_LIGHTS; ++index)
    {
        AddLightAt<DirectionalLightComponent>(glm::vec3(0.f, 50.f, 0.f));
    }
    AddLightAt<SpotLightComponent>(glm::vec3(1.f, 0.f, 0.f));
    LightBlockData lightBlock = {};
    ShadowCasterList casters;
    ShadowSettings settings = lightManager.GetShadowSettings();
    // The cascade settings are clamped, and one cascade takes one tile
    settings.Enabled = true;
    settings.CascadeCount = 9;
    settings.CascadeSplitLambda = 2.f;
    lightManager.SetShadowSettings(settings);
    CHECK(lightManager.GetShadowSettings().CascadeCount == MAX_SHADOW_CASCADES);
    CHECK(lightManager.GetShadowSettings().CascadeSplitLambda == 1.f);
    settings.CascadeCount = 0;
    lightManager.SetShadowSettings(settings);
    CHECK(lightManager.GetShadowSettings().CascadeCount == 1);
    lightManager.BuildLightBlock(lightBlock, casters);
    CHECK(lightBlock.Directional[1].Shadow.x == 1.f && lightBlock.Directional[1].Shadow.z == 1.f);
    CHECK(lightBlock.Spot[0].Shadow.x == static_cast<float>(MAX_DIRECTIONAL_LIGHTS));

    lightManager.Clear();
    ECS::Shutdown();
}

// The default light stands in only where the scene has no light at all: turning the lights of a scene off leaves it dark.
static void TestDefaultLightOnlyWithoutLights()
{
    LightManager& lightManager = LightManager::GetInstance();
    lightManager.Clear();
    LightBlockData lightBlock = {};
    ShadowCasterList casters;

    lightManager.BuildLightBlock(lightBlock, casters);
    CHECK(lightBlock.Counts.x == 1 && lightBlock.Ambient.w == 1.f);

    {
        const auto check = [&](auto* light) {
            light->SetEnabled(false);
            lightBlock = {};
            lightManager.BuildLightBlock(lightBlock, casters);
            CHECK(lightBlock.Counts.x + lightBlock.Counts.y + lightBlock.Counts.z == 0 && lightBlock.Ambient.w == 0.f);
            ECS::Shutdown();
        };
        check(AddLightAt<DirectionalLightComponent>(glm::vec3(0.f)));
        check(AddLightAt<PointLightComponent>(glm::vec3(0.f)));
        check(AddLightAt<SpotLightComponent>(glm::vec3(0.f)));
    }
}

// A mesh is skipped in a shadow map only when no point of it can be drawn there: checked on random boxes, moved by random
// matrices, against the clip space position of points all over each box.
static void TestShadowCascadeSplits()
{
    const DepthRange range{1.f, 100.f};

    const auto uniform = ComputeCascadeSplits(range, 4, 0.f);
    CHECK(NearlyEqual(uniform[0], 25.75f) && NearlyEqual(uniform[1], 50.5f) && NearlyEqual(uniform[2], 75.25f));
    CHECK(uniform[3] == 100.f);

    const auto logarithmic = ComputeCascadeSplits(range, 4, 1.f);
    CHECK(
        NearlyEqual(logarithmic[0], 3.1623f, 1e-3f) && NearlyEqual(logarithmic[1], 10.f, 1e-3f) &&
        NearlyEqual(logarithmic[2], 31.623f, 1e-2f)
    );
    CHECK(logarithmic[3] == 100.f);

    const auto single = ComputeCascadeSplits(range, 1, .5f);
    CHECK(single[0] == 100.f && single[3] == 100.f);

    // No logarithm without a positive near depth (an orthographic camera can start behind itself)
    const auto fromZero = ComputeCascadeSplits({0.f, 100.f}, 4, 1.f);
    CHECK(NearlyEqual(fromZero[0], 25.f) && NearlyEqual(fromZero[1], 50.f));
}

static void TestShadowSliceSphere()
{
    const DepthRange slice{5.f, 20.f};
    const glm::mat4 projections[] = {
        glm::perspective(glm::radians(60.f), 2.f, .1f, 100.f), glm::ortho(-8.f, 8.f, -4.f, 4.f, .1f, 100.f)};
    const glm::mat4 view = glm::lookAt(glm::vec3(3.f, 4.f, 5.f), glm::vec3(-2.f, 0.f, -7.f), glm::vec3(0.f, 1.f, 0.f));
    const glm::mat4 turned =
        glm::lookAt(glm::vec3(-9.f, 1.f, 2.f), glm::vec3(4.f, -3.f, 6.f), glm::vec3(0.f, 1.f, 0.f));
    for (const glm::mat4& projection : projections)
    {
        const BoundingSphere sphere = GetSliceSphere(view, projection, slice);
        const glm::mat4 toWorld = glm::inverse(projection * view);
        float farthest = 0.f;
        for (const float depth : {slice.Near, slice.Far})
        {
            const glm::vec4 clip = projection * glm::vec4(0.f, 0.f, -depth, 1.f);
            for (const glm::vec2 corner :
                 {glm::vec2(-1.f, -1.f), glm::vec2(1.f, -1.f), glm::vec2(1.f, 1.f), glm::vec2(-1.f, 1.f)})
            {
                const glm::vec4 world = toWorld * glm::vec4(corner, clip.z / clip.w, 1.f);
                farthest = std::max(farthest, glm::length(glm::vec3(world) / world.w - sphere.Center));
            }
        }
        // Holds the whole slice, and no larger than it has to be to do so
        CHECK(farthest <= sphere.Radius * 1.001f);
        CHECK(farthest >= sphere.Radius * .999f);
        CHECK(GetSliceSphere(turned, projection, slice).Radius == sphere.Radius);
    }
}

static void TestShadowCascadeFit()
{
    const glm::vec3 direction = glm::normalize(glm::vec3(1.f, -1.f, 0.f));
    const BoundingSphere sphere{glm::vec3(10.f, 0.f, -5.f), 8.f};
    constexpr unsigned int TileSize = 1024;

    const auto project = [](const glm::mat4& matrix, const glm::vec3& point) {
        return glm::vec3(matrix * glm::vec4(point, 1.f));
    };
    const auto isInside = [](const glm::vec3& clip) {
        return glm::all(glm::lessThanEqual(glm::abs(clip), glm::vec3(1.0001f)));
    };

    const glm::mat4 matrix = FitDirectionalCascade(sphere, direction, TileSize, {});
    for (int axis = 0; axis < 3; ++axis)
    {
        glm::vec3 offset(0.f);
        offset[axis] = sphere.Radius;
        CHECK(isInside(project(matrix, sphere.Center + offset)));
        CHECK(isInside(project(matrix, sphere.Center - offset)));
    }
    // Not much wider than the sphere
    CHECK(!isInside(project(matrix, sphere.Center + glm::vec3(0.f, 0.f, sphere.Radius * 1.1f))));

    // A caster far toward the light is kept, one beside the map doesn't stretch its depth
    const glm::vec3 farCaster = sphere.Center - direction * 200.f;
    const glm::mat4 reaching =
        FitDirectionalCascade(sphere, direction, TileSize, {WorldBox{farCaster, glm::vec3(1.f)}});
    CHECK(isInside(project(reaching, farCaster)));
    const glm::mat4 beside = FitDirectionalCascade(
        sphere, direction, TileSize, {WorldBox{farCaster + glm::vec3(0.f, 0.f, 50.f), glm::vec3(1.f)}}
    );
    CHECK(beside == matrix);

    // Moving the sphere moves the map by whole texels: a point of the world keeps its place inside its texel
    const auto texelPosition = [&](const glm::mat4& lightSpace) {
        return glm::vec2(project(lightSpace, glm::vec3(0.f))) * (TileSize * .5f);
    };
    for (const float step : {.0137f, .41f, 3.3f})
    {
        const BoundingSphere moved{sphere.Center + glm::vec3(step, step * .5f, -step), sphere.Radius};
        const glm::vec2 shift =
            texelPosition(FitDirectionalCascade(moved, direction, TileSize, {})) - texelPosition(matrix);
        CHECK(glm::all(glm::lessThan(glm::abs(shift - glm::round(shift)), glm::vec2(1e-2f))));
    }
}

static void TestShadowDepthRange()
{
    const glm::mat4 view(1.f); // At the origin, looking down -Z
    const auto boxAt = [](float depth) {
        return WorldBox{glm::vec3(0.f, 0.f, -depth), glm::vec3(1.f)};
    };

    const DepthRange range = FitShadowDepthRange(view, {boxAt(20.f), boxAt(50.f)}, .1f, 1000.f);
    CHECK(range.Near <= 19.f && range.Near > 19.f / 1.3f);
    CHECK(range.Far >= 51.f && range.Far < 51.f * 1.3f);

    // The same after a small move
    const DepthRange moved = FitShadowDepthRange(view, {boxAt(20.2f), boxAt(50.2f)}, .1f, 1000.f);
    CHECK(moved.Near == range.Near && moved.Far == range.Far);

    // Within the camera's clip depths
    const DepthRange clipped = FitShadowDepthRange(view, {boxAt(0.f), boxAt(500.f)}, .1f, 100.f);
    CHECK(clipped.Near == .1f && clipped.Far == 100.f);

    // Nothing to fit to: the whole range
    const DepthRange empty = FitShadowDepthRange(view, {}, .1f, 100.f);
    CHECK(empty.Near == .1f && empty.Far == 100.f);
    const DepthRange behind = FitShadowDepthRange(view, {boxAt(-30.f)}, .1f, 100.f);
    CHECK(behind.Near == .1f && behind.Far == 100.f);
}

static void TestViewFrustum()
{
    std::seed_seq seed{7}; // The same boxes on every run
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> unit(-1.f, 1.f);
    const auto randomVector = [&](float scale) {
        return glm::vec3(unit(random), unit(random), unit(random)) * scale;
    };

    const glm::mat4 view = glm::lookAt(glm::vec3(1.f, 5.f, 2.f), glm::vec3(0.f), glm::vec3(0.f, 1.f, 0.f));
    const glm::mat4 projections[] = {
        glm::perspective(glm::radians(90.f), 1.f, .05f, 8.f), glm::ortho(-4.f, 4.f, -4.f, 4.f, 0.f, 12.f)};
    for (const glm::mat4& projection : projections)
    {
        const glm::mat4 lightSpace = projection * view;
        const ViewFrustum frustum(lightSpace);
        int keptCount = 0;
        int skippedCount = 0;
        int wronglySkippedCount = 0;
        for (int index = 0; index < 2000; ++index)
        {
            // Rotated, scaled (also mirrored) and sheared
            glm::mat4 model = glm::translate(glm::mat4(1.f), randomVector(12.f));
            model =
                glm::rotate(model, unit(random) * 3.f, glm::normalize(randomVector(1.f) + glm::vec3(0.f, 0.f, 1.5f)));
            model = glm::scale(model, randomVector(1.5f));
            model[1] += model[0] * unit(random);
            const glm::vec3 center = randomVector(1.f);
            const glm::vec3 halfSize = glm::abs(randomVector(1.f));

            bool visible = false;
            for (int point = 0; point < 125 && !visible; ++point)
            {
                const glm::vec3 corner = glm::vec3(point % 5, point / 5 % 5, point / 25) * .5f - 1.f;
                const glm::vec4 clip = lightSpace * model * glm::vec4(center + corner * halfSize, 1.f);
                visible = glm::all(glm::lessThanEqual(glm::abs(glm::vec3(clip)), glm::vec3(clip.w)));
            }
            const bool kept = frustum.Intersects(WorldBox::FromMesh(model, center, halfSize));
            keptCount += kept ? 1 : 0;
            skippedCount += kept ? 0 : 1;
            wronglySkippedCount += visible && !kept ? 1 : 0;
        }
        CHECK(wronglySkippedCount == 0);
        CHECK(keptCount > 100 && skippedCount > 1000); // Most of the boxes are away from the light
    }

    // Around the light, but behind it or beyond its range
    const ViewFrustum down(
        glm::perspective(glm::radians(90.f), 1.f, .05f, 8.f) *
        glm::lookAt(glm::vec3(0.f), glm::vec3(0.f, -1.f, 0.f), glm::vec3(0.f, 0.f, 1.f))
    );
    CHECK(down.Intersects({glm::vec3(0.f, -4.f, 0.f), glm::vec3(.5f)}));
    CHECK(!down.Intersects({glm::vec3(0.f, 4.f, 0.f), glm::vec3(.5f)}));
    CHECK(!down.Intersects({glm::vec3(0.f, -9.f, 0.f), glm::vec3(.5f)}));
    CHECK(down.Intersects({glm::vec3(0.f, 4.f, 0.f), glm::vec3(20.f)})); // The light is inside it
}

// The tone mapping is a setting of the scene, the exposure one of the camera: both off by default, and the exposure
// survives a change of projection.
static void TestToneMappingSettings()
{
    LightManager& lightManager = LightManager::GetInstance();
    lightManager.Clear();
    CHECK(lightManager.GetToneMapping() == ToneMappingSpec::None);
    lightManager.SetToneMapping(ToneMappingSpec::Reinhard);
    CHECK(lightManager.GetToneMapping() == ToneMappingSpec::Reinhard);
    lightManager.Clear();
    CHECK(lightManager.GetToneMapping() == ToneMappingSpec::None);

    CameraComponent camera;
    CHECK(camera.GetExposure() == 0.f);
    camera.SetExposure(-1.5f);
    camera.SetOrthographic(4.f, .1f, 10.f);
    camera.SetPerspective(1.f, .1f, 10.f);
    CHECK(camera.GetExposure() == -1.5f);
}

std::vector<TestCase> GetLightAndShadowTests()
{
    return {
        {"LightBlockShadowSlots", TestLightBlockShadowSlots},
        {"LightBlockShadowSlotsFull", TestLightBlockShadowSlotsFull},
        {"LightBlockShadowSlotsOff", TestLightBlockShadowSlotsOff},
        {"LightBlockShadowSlotsClampedSettings", TestLightBlockShadowSlotsClampedSettings},
        {"LightBlockShadowSlotsCascadeSettings", TestLightBlockShadowSlotsCascadeSettings},
        {"DefaultLightOnlyWithoutLights", TestDefaultLightOnlyWithoutLights},
        {"ShadowCascadeSplits", TestShadowCascadeSplits},
        {"ShadowSliceSphere", TestShadowSliceSphere},
        {"ShadowCascadeFit", TestShadowCascadeFit},
        {"ShadowDepthRange", TestShadowDepthRange},
        {"ViewFrustum", TestViewFrustum},
        {"ToneMappingSettings", TestToneMappingSettings},
    };
}
