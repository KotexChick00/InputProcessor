#include "../CoreTests.hpp"
#include "../CoreTestHelpers.hpp"

using namespace CoreEngine;

// -----------------------------------------------------------------------------
// Skybox: cubemap layouts (chain of responsibility) and the scene's skybox
// -----------------------------------------------------------------------------

class FakeCubeMap : public ICubeMap
{
public:
    void Config(const CubeMapConfiguration&) override { }
    void SetCubeMap(const std::string&, IShader*) override { }
    void SetCubeMap(const std::string&, unsigned int, IShader*) override { }
    CubeMapID GetCubeMapId() const override { return 1; }
    bool IsLinear() const override { return false; }
    bool ReadFaces(unsigned int, CubeMapHdrFaces&) const override { return false; }
};

// Records the faces the layout handlers create a cubemap from.
class FakeCubeMapResources : public BaseResourceManager
{
public:
    IVertexBuffer* GetVertexBuffer(VertexBufferID) override { return nullptr; }
    IIndexBuffer* GetIndexBuffer(IndexBufferID) override { return nullptr; }
    IShader* GetShader(ShaderID) override { return nullptr; }
    ITexture* GetTexture(TextureID) override { return nullptr; }
    ICubeMap* GetCubeMap(CubeMapID) override { return nullptr; }
    IUniformBuffer* GetUniformBuffer(UniformBufferID) override { return nullptr; }
    IVertexBuffer* CreateVertexBuffer() override { return nullptr; }
    IIndexBuffer* CreateIndexBuffer() override { return nullptr; }
    IShader* CreateShaderFromSources(const std::string&, const std::string&) override { return nullptr; }
    IShader* CreateShaderFromFiles(const std::string&, const std::string&) override { return nullptr; }
    ITexture* CreateTexture(const std::string&, TextureColorSpace, const TextureConfiguration&) override
    {
        return nullptr;
    }
    ITexture* CreateTextureFromMemory(
        const unsigned char*, unsigned int, TextureColorSpace, const TextureConfiguration&
    ) override
    {
        return nullptr;
    }
    ICubeMap* CreateCubeMap(const CubemapTextureFiles&) override { return nullptr; }
    ICubeMap* CreateCubeMapFromFile(const std::string&) override { return nullptr; }
    IUniformBuffer* CreateUniformBuffer() override { return nullptr; }
    ICubeMap* CreateCubeMapFromHdrFaces(const CubeMapHdrFaces&) override { return nullptr; }
    ICubeMap* CreatePrefilteredCubeMap(ICubeMap&) override { return nullptr; }
    ITexture* CreateFloatTexture(unsigned int, unsigned int, const float*) override { return nullptr; }

    ICubeMap* CreateCubeMapFromFaces(const CubeMapFaceImages& faces) override
    {
        ++CreateCount;
        LastFaces = faces;
        return faces.IsValid() ? &CubeMap : nullptr;
    }

    FakeCubeMap CubeMap;
    CubeMapFaceImages LastFaces;
    int CreateCount = 0;
};

// An RGB image of tiles x tilesY tiles of tileSize pixels, each tile filled with the value TileValue(column, row).
static std::vector<unsigned char> MakeTiledImage(int tilesX, int tilesY, int tileSize)
{
    std::vector<unsigned char> pixels(static_cast<size_t>(tilesX * tileSize * tilesY * tileSize * 3));
    const int width = tilesX * tileSize;
    for (int y = 0; y < tilesY * tileSize; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            unsigned char* pixel = &pixels[static_cast<size_t>(y * width + x) * 3];
            pixel[0] = static_cast<unsigned char>(10 * (x / tileSize) + (y / tileSize)); // Tile id
            pixel[1] = static_cast<unsigned char>(x % tileSize);                         // Column in the tile
            pixel[2] = static_cast<unsigned char>(y % tileSize);                         // Row in the tile
        }
    }
    return pixels;
}

// Every pixel of the face comes from tile (column, row), at the same place in the tile (or turned by 180 degrees).
static bool FaceIsTile(const CubeMapFaceImages& faces, CubeMapFace face, int column, int row, bool rotate180)
{
    const std::vector<unsigned char>& pixels = faces.GetFace(face);
    const int size = faces.Size;
    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            const unsigned char* pixel = &pixels[static_cast<size_t>(y * size + x) * 3];
            const int expectedX = rotate180 ? size - 1 - x : x;
            const int expectedY = rotate180 ? size - 1 - y : y;
            if (pixel[0] != 10 * column + row || pixel[1] != expectedX || pixel[2] != expectedY)
            {
                return false;
            }
        }
    }
    return true;
}

static void TestCubeMapLayoutChain()
{
    const Unique<ICubeMapLayoutHandler> chain = CubeMapLayoutChain::CreateDefault();
    FakeCubeMapResources resources;
    const int tile = 8;

    // Horizontal cross (4:3)
    {
        const std::vector<unsigned char> pixels = MakeTiledImage(4, 3, tile);
        const CubeMapSourceImage image{pixels.data(), 4 * tile, 3 * tile, 3};
        CHECK(chain->Handle(image, resources) == &resources.CubeMap);
        const CubeMapFaceImages& faces = resources.LastFaces;
        CHECK(faces.Size == tile && faces.Channels == 3 && faces.IsValid());
        CHECK(FaceIsTile(faces, CubeMapFace::PositiveX, 2, 1, false));
        CHECK(FaceIsTile(faces, CubeMapFace::NegativeX, 0, 1, false));
        CHECK(FaceIsTile(faces, CubeMapFace::PositiveY, 1, 0, false));
        CHECK(FaceIsTile(faces, CubeMapFace::NegativeY, 1, 2, false));
        CHECK(FaceIsTile(faces, CubeMapFace::PositiveZ, 1, 1, false));
        CHECK(FaceIsTile(faces, CubeMapFace::NegativeZ, 3, 1, false));
    }
}

static void TestCubeMapLayoutChainVerticalCross()
{
    const Unique<ICubeMapLayoutHandler> chain = CubeMapLayoutChain::CreateDefault();
    FakeCubeMapResources resources;
    const int tile = 8;
    // Vertical cross (3:4): the -Z tile at the bottom is upside down
    {
        const std::vector<unsigned char> pixels = MakeTiledImage(3, 4, tile);
        const CubeMapSourceImage image{pixels.data(), 3 * tile, 4 * tile, 3};
        CHECK(chain->Handle(image, resources) == &resources.CubeMap);
        const CubeMapFaceImages& faces = resources.LastFaces;
        CHECK(faces.Size == tile && faces.IsValid());
        CHECK(FaceIsTile(faces, CubeMapFace::PositiveX, 2, 1, false));
        CHECK(FaceIsTile(faces, CubeMapFace::NegativeX, 0, 1, false));
        CHECK(FaceIsTile(faces, CubeMapFace::PositiveY, 1, 0, false));
        CHECK(FaceIsTile(faces, CubeMapFace::NegativeY, 1, 2, false));
        CHECK(FaceIsTile(faces, CubeMapFace::PositiveZ, 1, 1, false));
        CHECK(FaceIsTile(faces, CubeMapFace::NegativeZ, 1, 3, true));
    }
}

static void TestCubeMapLayoutChainPanorama()
{
    const Unique<ICubeMapLayoutHandler> chain = CubeMapLayoutChain::CreateDefault();
    FakeCubeMapResources resources;
    // Equirectangular panorama (2:1): white sky, black ground
    {
        const int width = 64;
        const int height = 32;
        std::vector<unsigned char> pixels(static_cast<size_t>(width * height), 0);
        for (int y = 0; y < height / 2; ++y)
        {
            std::fill(pixels.begin() + y * width, pixels.begin() + (y + 1) * width, static_cast<unsigned char>(255));
        }
        const CubeMapSourceImage image{pixels.data(), width, height, 1};
        CHECK(chain->Handle(image, resources) == &resources.CubeMap);
        const CubeMapFaceImages& faces = resources.LastFaces;
        CHECK(faces.Size == width / 4 && faces.Channels == 1 && faces.IsValid());
        const std::vector<unsigned char>& top = faces.GetFace(CubeMapFace::PositiveY);
        const std::vector<unsigned char>& bottom = faces.GetFace(CubeMapFace::NegativeY);
        CHECK(std::all_of(top.begin(), top.end(), [](unsigned char value) { return value == 255; }));
        CHECK(std::all_of(bottom.begin(), bottom.end(), [](unsigned char value) { return value == 0; }));
        // A side face: sky in its top row, ground in its bottom row
        const std::vector<unsigned char>& front = faces.GetFace(CubeMapFace::PositiveZ);
        CHECK(front.front() == 255 && front.back() == 0);
    }

    // The face directions follow the cubemap convention: each face center looks down its axis.
    CHECK(Vec3Near(
        glm::normalize(EquirectangularLayoutHandler::GetFaceDirection(CubeMapFace::PositiveX, 1, 1, 3)),
        glm::vec3(1, 0, 0)
    ));
    CHECK(Vec3Near(
        glm::normalize(EquirectangularLayoutHandler::GetFaceDirection(CubeMapFace::NegativeY, 1, 1, 3)),
        glm::vec3(0, -1, 0)
    ));
    CHECK(Vec3Near(
        glm::normalize(EquirectangularLayoutHandler::GetFaceDirection(CubeMapFace::NegativeZ, 1, 1, 3)),
        glm::vec3(0, 0, -1)
    ));
}

static void TestCubeMapLayoutChainRejected()
{
    const Unique<ICubeMapLayoutHandler> chain = CubeMapLayoutChain::CreateDefault();
    FakeCubeMapResources resources;
    const int tile = 8;
    // No handler for a square image, nor for an empty one: the resource manager isn't asked.
    {
        resources.CreateCount = 0;
        const std::vector<unsigned char> pixels(static_cast<size_t>(16 * 16 * 3), 0);
        CHECK(chain->Handle({pixels.data(), 16, 16, 3}, resources) == nullptr);
        CHECK(chain->Handle({nullptr, 64, 32, 3}, resources) == nullptr);
        CHECK(resources.CreateCount == 0);
    }

    // A single handler doesn't pass a layout it can't handle to anybody.
    {
        HorizontalCrossLayoutHandler alone;
        const std::vector<unsigned char> pixels = MakeTiledImage(3, 4, tile);
        CHECK(alone.Handle({pixels.data(), 3 * tile, 4 * tile, 3}, resources) == nullptr);
        CHECK(alone.GetNext() == nullptr && chain->GetNext() != nullptr);
    }
}

// A sky whose color is its world direction (each component from -1..1 to 0..255).
static void WriteSkyColor(const glm::vec3& worldDirection, unsigned char* rgb)
{
    const glm::vec3 unit = glm::normalize(worldDirection);
    for (int channel = 0; channel < 3; ++channel)
    {
        rgb[channel] =
            static_cast<unsigned char>(std::clamp(std::floor((unit[channel] + 1.f) * 127.5f + 0.5f), 0.f, 255.f));
    }
}

// The same sky as a panorama and as a horizontal cross gives the same faces: the panorama is in world directions,
// the cross is drawn from inside with Right on the right of Front, and both meet through GetCubeMapDirection (the
// world is right-handed and looks down -Z, cubemap images are left-handed).
static void TestCubeMapLayoutsAgree()
{
    // The convention: Front (+Z face) is ahead (-Z), Right (+X face) on the right (+X), the mirror is its own inverse.
    CHECK(Vec3Near(GetCubeMapDirection(glm::vec3(0, 0, -1)), glm::vec3(0, 0, 1)));
    CHECK(Vec3Near(GetCubeMapDirection(glm::vec3(1, 0, 0)), glm::vec3(1, 0, 0)));
    CHECK(
        Vec3Near(GetCubeMapDirection(GetCubeMapDirection(glm::vec3(0.2f, -0.5f, 0.7f))), glm::vec3(0.2f, -0.5f, 0.7f))
    );

    const Unique<ICubeMapLayoutHandler> chain = CubeMapLayoutChain::CreateDefault();
    FakeCubeMapResources resources;
    const int size = 16;

    // Panorama: the center of each pixel at its longitude (0 at +X, towards +Z) and latitude
    const int width = 4 * size;
    const int height = 2 * size;
    std::vector<unsigned char> panorama(static_cast<size_t>(width * height * 3));
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const float longitude =
                ((static_cast<float>(x) + 0.5f) / static_cast<float>(width) - 0.5f) * glm::two_pi<float>();
            const float latitude =
                (0.5f - (static_cast<float>(y) + 0.5f) / static_cast<float>(height)) * glm::pi<float>();
            const glm::vec3 direction(
                std::cos(latitude) * std::cos(longitude), std::sin(latitude), std::cos(latitude) * std::sin(longitude)
            );
            WriteSkyColor(direction, &panorama[static_cast<size_t>(y * width + x) * 3]);
        }
    }
    CHECK(chain->Handle({panorama.data(), width, height, 3}, resources) == &resources.CubeMap);
    const CubeMapFaceImages fromPanorama = resources.LastFaces;

    // Horizontal cross: each face's tile (as the cross handler reads them) shows the world direction the skybox
    // samples it from
    const int tiles[CUBE_MAP_FACE_COUNT][2] = {{2, 1}, {0, 1}, {1, 0}, {1, 2}, {1, 1}, {3, 1}}; // +X -X +Y -Y +Z -Z
    std::vector<unsigned char> cross(static_cast<size_t>(4 * size * 3 * size * 3), 0);
    for (size_t face = 0; face < CUBE_MAP_FACE_COUNT; ++face)
    {
        for (int row = 0; row < size; ++row)
        {
            for (int column = 0; column < size; ++column)
            {
                const glm::vec3 cubeDirection =
                    EquirectangularLayoutHandler::GetFaceDirection(static_cast<CubeMapFace>(face), column, row, size);
                const int x = tiles[face][0] * size + column;
                const int y = tiles[face][1] * size + row;
                WriteSkyColor(GetCubeMapDirection(cubeDirection), &cross[static_cast<size_t>(y * 4 * size + x) * 3]);
            }
        }
    }
    CHECK(chain->Handle({cross.data(), 4 * size, 3 * size, 3}, resources) == &resources.CubeMap);
    const CubeMapFaceImages& fromCross = resources.LastFaces;

    // Same faces, up to the bilinear sampling of the panorama (a mirrored face differs by up to 255)
    CHECK(fromPanorama.Size == size && fromCross.Size == size);
    int largestDifference = 0;
    for (size_t face = 0; face < CUBE_MAP_FACE_COUNT; ++face)
    {
        for (size_t index = 0; index < fromCross.Faces[face].size(); ++index)
        {
            largestDifference = std::max(
                largestDifference,
                std::abs(
                    static_cast<int>(fromPanorama.Faces[face][index]) - static_cast<int>(fromCross.Faces[face][index])
                )
            );
        }
    }
    CHECK(largestDifference <= 3);
}

static void TestSceneSkybox()
{
    FakeCubeMap cubeMap;
    {
        Unique<Node> root = Node::Create("Root");
        Node* child = root->CreateChild("Child");
        CHECK(SkyboxComponent::GetSceneSkybox() == nullptr);

        // A child's skybox is kept but isn't the scene's.
        SkyboxComponent* childSkybox = child->AddComponent<SkyboxComponent>(&cubeMap);
        CHECK(SkyboxComponent::GetSceneSkybox() == nullptr);

        // The root's skybox is, once it has a cubemap and while it is enabled.
        SkyboxComponent* rootSkybox = root->AddComponent<SkyboxComponent>();
        CHECK(SkyboxComponent::GetSceneSkybox() == nullptr);
        rootSkybox->CubeMap = &cubeMap;
        CHECK(SkyboxComponent::GetSceneSkybox() == rootSkybox);
        rootSkybox->SetEnabled(false);
        CHECK(SkyboxComponent::GetSceneSkybox() == nullptr);
        root->RemoveComponent<SkyboxComponent>();

        // A detached child becomes a root: its skybox is drawn.
        Unique<Node> detached = child->Detach();
        CHECK(SkyboxComponent::GetSceneSkybox() == childSkybox);

        // An actor that isn't a node never gives the scene's skybox.
        detached.reset();
        ECS::Actor actor = ECS::CreateActor();
        actor.AddComponent<SkyboxComponent>(&cubeMap);
        CHECK(SkyboxComponent::GetSceneSkybox() == nullptr);
    }
    ECS::Shutdown();
}

// An environment whose texel toward a cubemap direction has the color radiance returns.
static CubeMapHdrFaces MakeEnvironment(const std::function<glm::vec3(const glm::vec3&)>& radiance)
{
    CubeMapHdrFaces faces;
    faces.Size = 64;
    for (size_t face = 0; face < CUBE_MAP_FACE_COUNT; ++face)
    {
        for (int row = 0; row < faces.Size; ++row)
        {
            for (int column = 0; column < faces.Size; ++column)
            {
                const glm::vec3 color = radiance(
                    glm::normalize(
                        EquirectangularLayoutHandler::GetFaceDirection(
                            static_cast<CubeMapFace>(face), column, row, faces.Size
                        )
                    )
                );
                faces.Faces[face].insert(faces.Faces[face].end(), {color.r, color.g, color.b});
            }
        }
    }
    return faces;
}

static bool AreClose(const glm::vec3& first, const glm::vec3& second, float tolerance)
{
    return glm::all(glm::lessThanEqual(glm::abs(first - second), glm::vec3(tolerance)));
}

static void TestIrradianceSH()
{
    const glm::vec3 directions[] = {
        {1.f, 0.f, 0.f},
        {-1.f, 0.f, 0.f},
        {0.f, 1.f, 0.f},
        {0.f, -1.f, 0.f},
        {0.f, 0.f, 1.f},
        {0.f, 0.f, -1.f},
        glm::normalize(glm::vec3(1.f, 2.f, -3.f))};

    // One color from every direction: a white surface reflects exactly it, whichever way it faces
    const glm::vec3 color(2.f, 0.5f, 0.25f);
    const IrradianceSH uniform = ProjectIrradiance(MakeEnvironment([&](const glm::vec3&) { return color; }));
    for (const glm::vec3& direction : directions)
    {
        CHECK(AreClose(EvaluateIrradiance(uniform, direction), color, 0.001f));
    }

    // A white sky over a black ground: exactly (1 + cos) / 2 of the sky (10.6.2)
    const IrradianceSH sky = ProjectIrradiance(MakeEnvironment([](const glm::vec3& direction) {
        return glm::vec3(direction.y > 0.f ? 1.f : 0.f);
    }));
    for (const glm::vec3& direction : directions)
    {
        CHECK(AreClose(EvaluateIrradiance(sky, direction), glm::vec3(0.5f + 0.5f * direction.y), 0.02f));
    }

    // Light from one side only reaches the surfaces that face it, on every axis (no swapped coefficients)
    for (int axis = 0; axis < 3; ++axis)
    {
        const IrradianceSH side = ProjectIrradiance(MakeEnvironment([axis](const glm::vec3& direction) {
            return glm::vec3(direction[axis] > 0.f ? 1.f : 0.f);
        }));
        glm::vec3 toward(0.f);
        toward[axis] = 1.f;
        CHECK(AreClose(EvaluateIrradiance(side, toward), glm::vec3(1.f), 0.02f));
        CHECK(AreClose(EvaluateIrradiance(side, -toward), glm::vec3(0.f), 0.02f));
    }

    CHECK(AreClose(EvaluateIrradiance(ProjectIrradiance(CubeMapHdrFaces()), {0.f, 1.f, 0.f}), glm::vec3(0.f), 0.f));
}

// The integral of IntegrateBrdf done the slow way, over a regular grid of light directions, with the same
// microfacet BRDF as the PBR shader (GGX, height-correlated Smith, Schlick).
static glm::vec2 IntegrateBrdfByGrid(float cosView, float roughness)
{
    const double alpha2 = std::pow(static_cast<double>(roughness), 4.0);
    const double cosV = cosView;
    const glm::dvec3 view(std::sqrt(1.0 - cosV * cosV), 0.0, cosV);
    constexpr int ThetaSteps = 800;
    constexpr int PhiSteps = 800;
    const double pi = glm::pi<double>();
    const double dTheta = 0.5 * pi / ThetaSteps;
    const double dPhi = 2.0 * pi / PhiSteps;
    glm::dvec2 sum(0.0);
    for (int i = 0; i < ThetaSteps; ++i)
    {
        const double theta = (i + 0.5) * dTheta;
        const double cosL = std::cos(theta);
        for (int j = 0; j < PhiSteps; ++j)
        {
            const double phi = (j + 0.5) * dPhi;
            const glm::dvec3 light(std::sin(theta) * std::cos(phi), std::sin(theta) * std::sin(phi), cosL);
            const glm::dvec3 halfVector = glm::normalize(light + view);
            const double spread = halfVector.z * halfVector.z * (alpha2 - 1.0) + 1.0;
            const double distribution = alpha2 / (pi * spread * spread);
            const double visibility = 0.5 /
                (cosL * std::sqrt(alpha2 + cosV * cosV * (1.0 - alpha2)) +
                 cosV * std::sqrt(alpha2 + cosL * cosL * (1.0 - alpha2)));
            const double grazing = std::pow(1.0 - glm::dot(view, halfVector), 5.0);
            const double weight = distribution * visibility * cosL * std::sin(theta) * dTheta * dPhi;
            sum += weight * glm::dvec2(1.0 - grazing, grazing);
        }
    }
    return glm::vec2(sum);
}

static void TestBrdfLut()
{
    // A mirror seen head on reflects F0: everything goes to the F0 factor
    const glm::vec2 mirror = IntegrateBrdf(1.f, 0.045f, 256);
    CHECK(std::abs(mirror.x - 1.f) < 0.01f && std::abs(mirror.y) < 0.01f);

    const glm::vec2 cases[] = {{0.5f, 0.5f}, {0.9f, 0.3f}, {0.2f, 0.8f}, {0.7f, 1.f}}; // cosView, roughness
    for (const glm::vec2& value : cases)
    {
        const glm::vec2 expected = IntegrateBrdfByGrid(value.x, value.y);
        const glm::vec2 actual = IntegrateBrdf(value.x, value.y, 1024);
        CHECK(std::abs(actual.x - expected.x) < 0.01f);
        CHECK(std::abs(actual.y - expected.y) < 0.01f);
    }

    const std::vector<float> table = CreateBrdfLut(16, 256);
    CHECK(table.size() == 16u * 16u * 2u);
    if (table.size() != 16u * 16u * 2u)
    {
        return;
    }
    // Columns go with cosView, rows with roughness, at the texel centers
    const glm::vec2 texel = IntegrateBrdf((3.f + 0.5f) / 16.f, (10.f + 0.5f) / 16.f, 256);
    CHECK(table[(10 * 16 + 3) * 2] == texel.x && table[(10 * 16 + 3) * 2 + 1] == texel.y);
    // No entry reflects more than it receives
    for (size_t index = 0; index < table.size(); index += 2)
    {
        CHECK(table[index] >= 0.f && table[index + 1] >= 0.f && table[index] + table[index + 1] <= 1.001f);
    }
}

// A panorama in linear light gives the faces of the 8 bit one, without rounding or clamping to 0..1.
static void TestHdrPanoramaFaces()
{
    constexpr int WIDTH = 64;
    constexpr int HEIGHT = 32;
    std::vector<unsigned char> bytes;
    std::vector<float> floats;
    for (int row = 0; row < HEIGHT; ++row)
    {
        for (int column = 0; column < WIDTH; ++column)
        {
            for (const int value : {column * 4, row * 8, (column + row) * 2})
            {
                bytes.push_back(static_cast<unsigned char>(value));
                floats.push_back(static_cast<float>(value) / 16.f); // Up to 15.75
            }
        }
    }

    const EquirectangularLayoutHandler handler;
    FakeCubeMapResources resources;
    CHECK(handler.Handle(CubeMapSourceImage{bytes.data(), WIDTH, HEIGHT, 3}, resources) != nullptr);
    const CubeMapHdrFaces faces = EquirectangularLayoutHandler::CreateHdrFaces(floats.data(), WIDTH, HEIGHT);
    CHECK(faces.IsValid() && faces.Size == 16);
    if (faces.IsValid() && faces.Size == resources.LastFaces.Size)
    {
        for (size_t face = 0; face < CUBE_MAP_FACE_COUNT; ++face)
        {
            bool isClose = true;
            for (size_t index = 0; index < faces.Faces[face].size(); ++index)
            {
                const float expected = static_cast<float>(resources.LastFaces.Faces[face][index]) / 16.f;
                isClose = isClose && std::abs(faces.Faces[face][index] - expected) <= 0.5f / 16.f + 1e-4f;
            }
            CHECK(isClose);
        }
    }

    CHECK(!EquirectangularLayoutHandler::CreateHdrFaces(floats.data(), HEIGHT, HEIGHT).IsValid());
    CHECK(!EquirectangularLayoutHandler::CreateHdrFaces(nullptr, WIDTH, HEIGHT).IsValid());
}

std::vector<TestCase> GetSkyboxAndEnvironmentTests()
{
    return {
        {"CubeMapLayoutChain", TestCubeMapLayoutChain},
        {"CubeMapLayoutChainVerticalCross", TestCubeMapLayoutChainVerticalCross},
        {"CubeMapLayoutChainPanorama", TestCubeMapLayoutChainPanorama},
        {"CubeMapLayoutChainRejected", TestCubeMapLayoutChainRejected},
        {"CubeMapLayoutsAgree", TestCubeMapLayoutsAgree},
        {"SceneSkybox", TestSceneSkybox},
        {"IrradianceSH", TestIrradianceSH},
        {"BrdfLut", TestBrdfLut},
        {"HdrPanoramaFaces", TestHdrPanoramaFaces},
    };
}
