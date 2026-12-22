# Kế hoạch: importer và exporter glTF/GLB

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `.gltf` và `.glb` được đọc và ghi bằng code của dự án; cảnh trong Editor xuất ra rồi mở lại vẫn như cũ.

**Architecture:** Tầng file (`GltfDocument`, `GltfReader`, `GltfAccessorReader`, `GltfWriter`) không biết engine. Tầng cảnh (`GltfSceneImporter`, `GltfSceneExporter`) đổi giữa `GltfDocument` và `ImportedScene`. `NodeTreeReader` là chiều ngược của `ModelNodeBuilder`.

**Tech Stack:** C++20, RapidJSON 2025-02-26 (vcpkg), glm, stb, MikkTSpace qua `MeshTangentGenerator`.

**Spec:** [2026-12-22-gltf-importer-exporter-design.md](../specs/2026-12-22-gltf-importer-exporter-design.md)

## Global Constraints

- Không sửa `Core/Systems/Renderer/`, không sửa worktree khác, không push, không mở PR.
- Không tải file và không thêm thư viện nào ngoài `rapidjson`.
- RapidJSON, Assimp, stb chỉ được include trong `.cpp`.
- `Domain/`: tab, ngoặc K&R, namespace `Model`. `Editor/`: 4 dấu cách, Allman, namespace `Editor`.
- Test cũ bị ảnh hưởng theo quy trình `_temp_`; không commit test `_temp_`.
- Trước mỗi commit: clang-tidy trên file `.cpp` sắp commit, clang-format cho file trong `Core/`, đủ năm bộ test đạt.
- Lỗi tìm ra phải báo kèm nguyên nhân và dẫn chứng (`file:dòng`, số liệu).
- Thêm hoặc bỏ file: sửa danh sách trong `CMakeLists.txt` và `msvc/generate.py`, configure lại, chạy `py msvc/generate.py`.
- Commit message kiểu của repo (`Feat:`, `Fix:`, `Docs:`, tiếng Việt), kết thúc bằng `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`.

**Configure** (x64 Developer PowerShell, `VCPKG_ROOT` là `D:\Visual Studio\18\Community\VC\vcpkg`):

```powershell
cmake --preset vcpkg-debug -DVCPKG_INSTALLED_DIR=D:/InputProcessor/.claude/worktrees/merge-perf-2252013-cc23c6/build/vcpkg-debug/vcpkg_installed -DVCPKG_MANIFEST_INSTALL=OFF
```

**Build:** `cmake --build --preset vcpkg-debug`. **Test:** `ctest --preset vcpkg-debug`. **Một nhóm:** `build/vcpkg-debug/test_engine_logic <tên>`.

**clang-tidy:**

```powershell
& "D:\Visual Studio\18\Community\VC\Tools\Llvm\x64\bin\clang-tidy.exe" -p build/vcpkg-debug <file.cpp>
```

## Review Focus

1. Đường dẫn có dấu tiếng Việt và dấu cách (model, `.bin`, ảnh): đọc và ghi được. Test ở Task 7.
2. Xuất đè lên file đang mở, ảnh nằm cùng thư mục: ảnh không hỏng, file cũ còn nguyên nếu xuất thất bại. Test ở Task 7.
3. Thiếu ảnh: model vẫn mở, có cảnh báo. Thiếu `.bin`: từ chối, lỗi nêu tên file. Test ở Task 4.
4. Hai ảnh khác thư mục nhưng trùng tên: xuất thành hai file khác nhau. Test ở Task 7.
5. Cảnh chỉ có đèn: xuất và mở lại được. Cảnh trống: từ chối, không tạo file. Test ở Task 7.

---

### Task 1: Đọc file `.gltf`/`.glb` thành `GltfDocument`

**Files:**
- Create: `Domain/Model/Gltf/GltfDocument.hpp`, `GltfError.hpp`, `GltfUri.hpp/.cpp`, `GltfReader.hpp/.cpp`
- Modify: `vcpkg.json` (thêm `"rapidjson"`), `CMakeLists.txt` (`find_path(RAPIDJSON_INCLUDE_DIR rapidjson/document.h REQUIRED)`, include `PRIVATE` cho `engine`, glob `Domain/Model/Gltf/*.cpp` và `Domain/Model/Importers/*.cpp`), `msvc/generate.py`
- Test: `tests/test_engine_logic.cpp`

**Interfaces — Produces:**

```cpp
struct GltfDocument {
	int Scene = -1;
	std::vector<GltfScene> Scenes;           // Name, Nodes
	std::vector<GltfNode> Nodes;             // Name, Children, Mesh, Light, optional<mat4> Matrix, Translation, Rotation, Scale, CastMeshShadows, CastLightShadows
	std::vector<GltfMesh> Meshes;            // Name, Primitives{ map<string,int> Attributes, Indices, Material, Mode, HasMorphTargets }
	std::vector<GltfAccessor> Accessors;     // BufferView, ByteOffset, ComponentType, Normalized, Count, Type, optional<GltfSparse>, Min, Max
	std::vector<GltfBufferView> BufferViews; // Buffer, ByteOffset, ByteLength, ByteStride, Target
	std::vector<GltfBuffer> Buffers;         // Uri, Data
	std::vector<GltfMaterial> Materials;     // PBR metallic-roughness, normal, occlusion, emissive, alpha, DoubleSided, optional<GltfSpecularGlossiness>, optional<GltfPhongExtras>
	std::vector<GltfTexture> Textures;       // Sampler, Source
	std::vector<GltfSampler> Samplers;       // MagFilter, MinFilter (0 = không nêu), WrapS, WrapT (10497)
	std::vector<GltfImage> Images;           // Name, Uri, MimeType, BufferView
	std::vector<GltfLight> Lights;           // Name, Type, Color, Intensity, optional<float> Range, InnerConeAngle (0), OuterConeAngle (pi/4)
	std::vector<std::string> ExtensionsUsed, ExtensionsRequired;
	size_t SkinCount = 0, AnimationCount = 0, CameraCount = 0;
};
// GltfTextureInfo: Index (-1), TexCoord (0), Scale (1: normal scale hoặc occlusion strength), optional<GltfTextureTransform>
// GltfPhongExtras: Ambient, Specular (vec3), Shininess, SpecularTexture (GltfTextureInfo)
// Chỉ số là int, -1 = không có. Offset, độ dài, Count là uint64_t.

class GltfReader {
public:
	static GltfDocument ReadFile(const std::filesystem::path& file); // ném GltfError
	static GltfDocument Read(std::span<const unsigned char> bytes, const std::filesystem::path& directory);
};

class GltfUri {
public:
	static bool IsDataUri(std::string_view uri);
	static std::vector<unsigned char> DecodeData(std::string_view uri);       // ném GltfError khi base64 sai
	static std::optional<std::filesystem::path> ToRelativePath(std::string_view uri); // nullopt khi bị từ chối
	static std::string Encode(std::string_view utf8Path);
};
```

- [ ] **Step 1: Viết test `GltfUri`**

```cpp
assert(!GltfUri::ToRelativePath("http://a/b.png") && !GltfUri::ToRelativePath("file:///c:/a.png"));
assert(!GltfUri::ToRelativePath("C:/a.png") && !GltfUri::ToRelativePath("/etc/a") && !GltfUri::ToRelativePath("//host/s/a.png"));
assert(!GltfUri::ToRelativePath("\\\\host\\s\\a.png") && !GltfUri::ToRelativePath("%5C%5Chost%5Cs%5Ca.png")); // kiểm cả sau khi giải mã
assert(GltfUri::ToRelativePath("../textures/a%20b.png") == std::filesystem::path("../textures/a b.png"));
assert(GltfUri::ToRelativePath("textures\\a.png") == std::filesystem::path("textures/a.png"));
assert(GltfUri::ToRelativePath(GltfUri::Encode("\xE1\xBA\xA3nh g.png")) == std::filesystem::path(u8"\u1ea3nh g.png"));
assert(GltfUri::DecodeData("data:application/octet-stream;base64,AAEC") == (std::vector<unsigned char>{ 0, 1, 2 }));
```

- [ ] **Step 2: Viết test `GltfReaderReadsFixtures`**

`lights.gltf`: 5 node, 4 node gốc, 3 đèn, `Lights[1].Range == 8`, `!Lights[2].Range`, buffer 68 byte. `embedded.glb`: 1 ảnh với `BufferView == 3`, buffer không rỗng. `Fox.gltf`: `SkinCount == 1`, `AnimationCount == 3`. `alpha_modes_mask.gltf`: material 2 là MASK, cutoff 0.3.

- [ ] **Step 3: Viết test `GltfReaderRejects`**

Mỗi trường hợp phải ném `GltfError`: `invalid.gltf`; chuỗi rỗng; `asset.version` "1.0"; thiếu `asset`; `.glb` có phần đầu ghi độ dài lớn hơn file; `.glb` version 3; chunk đầu không phải JSON; `bufferView` vượt buffer; `byteOffset` 18446744073709551615; `mesh: 99`; `mesh: "a"`; hai node cùng một con; node là con của chính nó; node gốc của scene có cha; `.bin` ngắn hơn `byteLength`; `.bin` không tồn tại (thông báo chứa tên file). `extensionsRequired` không xét ở đây (Task 4).

- [ ] **Step 4: Chạy, thấy lỗi biên dịch vì chưa có class**

- [ ] **Step 5: Viết code**

Cờ RapidJSON: `kParseIterativeFlag | kParseFullPrecisionFlag | kParseValidateEncodingFlag`. Mọi giá trị đi qua hàm kiểm kiểu, sai kiểu thì ném `GltfError` nêu đường dẫn (`meshes[2].primitives[0].indices`). Số nguyên viết `2.0` được nhận. Bỏ qua BOM UTF-8. Khóa lạ và chunk lạ thì bỏ qua. `scene` không có thì lấy scene 0; không có scene nào thì mọi node không cha là gốc.

- [ ] **Step 6: Chạy `test_engine_logic Gltf`, đạt; chạy `ctest`, 5/5 đạt**

### Task 2: `GltfAccessorReader`

**Files:** Create: `Domain/Model/Gltf/GltfAccessorReader.hpp/.cpp`. Test: `tests/test_engine_logic.cpp`

**Interfaces — Consumes:** `GltfDocument`. **Produces:**

```cpp
class GltfAccessorReader {
public:
	explicit GltfAccessorReader(const GltfDocument& document);
	std::vector<float> ReadFloats(int accessor, GltfAccessorType expected) const; // Count * số thành phần; ném GltfError
	std::vector<unsigned int> ReadIndices(int accessor) const;                    // SCALAR không dấu, không normalized
	static int GetComponentCount(GltfAccessorType type);
	static int GetComponentSize(GltfComponentType type);
};
```

- [ ] **Step 1: Viết test `GltfAccessorValues`** (dựng `GltfDocument` trong bộ nhớ)

| Dữ liệu | Kết quả |
|---|---|
| `UNSIGNED_BYTE` normalized 0, 255 | 0, 1 |
| `BYTE` normalized -128, -127, 127 | -1, -1, 1 |
| `UNSIGNED_SHORT` normalized 65535 | 1 |
| `SHORT` normalized -32768 | -1 |
| `SHORT` không normalized -5 | -5 |
| `VEC3 FLOAT` với `byteStride` 16 | bỏ qua 4 byte đệm |
| Sparse: gốc 1,2,3; chỉ số 1; giá trị 9 | 1, 9, 3 |
| Không có `bufferView`, `Count` 3, sparse chỉ số 2 giá trị 7 | 0, 0, 7 |

- [ ] **Step 2: Viết test `GltfAccessorBounds`**

Phải ném `GltfError`: phần tử cuối vượt `bufferView` đúng 1 byte; `Count` 2^63 với stride 4; `Count` 0; `byteStride` nhỏ hơn cỡ phần tử; chỉ số sparse bằng `Count`; chỉ số sparse không tăng dần; không có `bufferView` và `Count` 2^24 + 1; sai kiểu (`VEC2` thay cho `VEC3`); chỉ số kiểu `FLOAT`.

- [ ] **Step 3: Chạy, thấy lỗi biên dịch; viết code; chạy lại, đạt**

Đọc từng thành phần bằng `memcpy`, vì offset trong file hỏng có thể không canh hàng.

- [ ] **Step 4: Commit** — `Feat: Đọc file glTF và GLB thành GltfDocument, có kiểm biên` (Task 1 và 2)

### Task 3: Bổ sung `ImportedScene`, dùng chung cách tìm texture

**Files:**
- Create: `Domain/Model/Importers/TexturePathResolver.hpp/.cpp`
- Modify: `Domain/Model/ImportedScene.hpp`, `ImportedLight.hpp`, `ModelNodeBuilder.cpp`, `Importers/AssimpModelImporter/AssimpSceneImporter.hpp/.cpp`
- Test: `tests/test_engine_logic.cpp`

**Interfaces — Produces:**

```cpp
struct ImportedTexture {
	CoreEngine::ITexture* Texture = nullptr;                          // mượn
	std::string Source;                                               // đường dẫn file, hoặc "embedded image N"
	std::shared_ptr<const std::vector<unsigned char>> EmbeddedBytes;  // null khi Source là file
	CoreEngine::TextureConfiguration Sampler;
};
// ImportedScene:    std::vector<ImportedTexture> Textures; std::vector<std::string> Warnings;
// ImportedMaterial: glm::vec3 Ambient{ 1.0f };
// ImportedMesh:     bool CastShadows = true;
// ImportedLight:    float Intensity = 1.0f; bool CastShadows = false;

class TexturePathResolver {
public:
	static std::string Resolve(const std::filesystem::path& directory, const std::string& name); // thân của ResolveTexturePath hiện nay
};
```

- [ ] **Step 1: Viết test `SceneImportTextureOrigins`** (chạy `AssimpSceneImporter`)

`embedded.glb`: một mục, `Source == "embedded image 0"`, `EmbeddedBytes` bắt đầu bằng `89 50 4E 47`. `texture_wrap.gltf`: 6 mục; mục của `file_clamp_s` có `WrapSMethod == ClampToEdge` và `EmbeddedBytes == nullptr`.

- [ ] **Step 2: Viết test `ModelNodeBuilderLightAndShadow`**

`ImportedLight` với `Color {1, 0.5, 0}`, `Intensity 0.8`, `CastShadows true` thành đèn có `Color.Red == 1`, `Intensity == 0.8`, `CastShadows`. `Color {3, 3, 2.7}`, `Intensity 1` thành `Intensity 3` như cũ. `ImportedMesh::CastShadows == false` tạo `MeshConfigComponent` có `CastShadows == false`, `CullFaceOptions.Enabled == false`, `BlendOptions.Enabled == false`. `Ambient {0.2, 0.3, 0.4}` vào `PhongMaterialData::Ambient`.

- [ ] **Step 3: Chạy, thấy không đạt; viết code; chạy lại, đạt; `ctest` 5/5 đạt**

Với mesh cần config chỉ vì bóng, các trạng thái khác giữ mặc định của `RendererConfiguration()`, độ sâu `ReadAndWrite`.

### Task 4: `GltfSceneImporter`

**Files:** Create: `Domain/Model/Gltf/GltfSceneImporter.hpp/.cpp`. Test: `tests/test_engine_logic.cpp`

**Interfaces — Consumes:** Task 1, 2, 3. **Produces:**

```cpp
class GltfSceneImporter : public ISceneImporter {
public:
	explicit GltfSceneImporter(CoreEngine::BaseResourceManager* resourceManager); // null: bỏ qua texture
	std::unique_ptr<ImportedScene> ImportScene(const char* file, size_t maxEntities) override; // file là UTF-8; null (có log) khi lỗi
};
```

- [ ] **Step 1: Viết test `GltfImportGeometry`** (file viết vào thư mục tạm bằng `WriteModelFiles`)

- Quad hai tam giác, 4 đỉnh dùng chung, gập 90 độ, không có `NORMAL`: 6 đỉnh, mỗi normal vuông góc với mặt của nó.
- Có `TANGENT` mà không có `NORMAL`: `TANGENT` của file bị bỏ.
- Strip 4 đỉnh thành chỉ số `0 1 2, 1 3 2`; fan 4 đỉnh thành `1 2 0, 2 3 0` (thứ tự trong đặc tả).
- `POINTS` cùng một mesh với `TRIANGLES`: một mesh, `Warnings` có một mục nhắc điểm hoặc đường.
- `COLOR_0` kiểu `VEC3 UNSIGNED_BYTE` normalized: alpha bằng 1.
- Chỉ số bằng số đỉnh: trả null.

- [ ] **Step 2: Viết test `GltfImportNodes`**

- `matrix` có `scale (-2, 3, 4)`, xoay 90 độ quanh Y, dịch `(1, 2, 3)`: ghép lại TRS bằng ma trận gốc, sai số 1e-5.
- `shear.gltf`: `Nodes[0].HasShear`.
- `lights.gltf`: 6 node, `Nodes[0].Parent == -1`; đèn "Sun" có `Color {1, 1, 0.9}`, `Intensity 3`.
- File chỉ có một node đèn, không có mesh: mở được.
- Không có node nào: trả null.

- [ ] **Step 3: Viết test `GltfImportExtensions`**

Bản sao `triangle.gltf` thêm `extensionsRequired`: `KHR_draco_mesh_compression`, `EXT_meshopt_compression`, `ACME_unknown` trả null; `KHR_materials_unlit`, `KHR_texture_transform` mở được, `Warnings` nêu tên extension; `KHR_mesh_quantization`, `KHR_lights_punctual` mở được, `Warnings` rỗng.

- [ ] **Step 4: Viết test `GltfImportTextures`**

- `texture_wrap.gltf`: 6 texture, wrap như `SceneImportTextureWrap`.
- Sampler `minFilter 9728`, `magFilter 9728`: `Sampler.MinFilter == Nearest`, `MagFilter == Nearest`, tạo qua `CreateTextureFromMemory`.
- Ảnh không tồn tại (*Review Focus 3*): cảnh khác null, `DiffuseTexture == nullptr`, `Warnings` chứa tên ảnh. `.bin` không tồn tại: trả null.
- URI ảnh `//host/share/texture.png` với `texture.png` nằm cạnh model: nạp file cạnh model.
- `KHR_materials_pbrSpecularGlossiness` không có `pbrMetallicRoughness`: `BaseColor` là `diffuseFactor`, `DiffuseTexture` khác null.

- [ ] **Step 5: Viết test `GltfImportDamagedFiles`**

Với `embedded.glb`, `shared-image.glb`, `lights.gltf`, `normal_map.gltf`: nhập bản cắt cụt ở mọi độ dài, và bản đổi từng byte (XOR `0xFF`, và XOR `0x01`). Mỗi lần nhập trả về null hoặc cảnh mà mọi `MeshData::IsValid()`. Resource manager trong test chấp nhận mọi byte ảnh.

- [ ] **Step 6: Chạy, thấy không đạt; viết code**

Số entity = node + số primitive của từng node + đèn (đếm cả primitive duy nhất, để `embedded.glb` với `maxEntities` 1 vẫn bị gộp như test hiện có). Gốc phụ thêm vào tính là một node. Bảng filter: 9728 `Nearest`, 9729 `BiLinear`, 9984 `NearestMimapNearest`, 9985 `BiLinearMimapNearest`, 9986 `NearestMimapBiLinear`, 9987 và không nêu `BiLinearMimapBiLinear`. `ImportScene` bắt `GltfError` và `std::bad_alloc`, ghi `IP_ENGINE_ERROR`.

- [ ] **Step 7: Chạy `test_engine_logic GltfImport`, đạt; `ctest` 5/5 đạt**

- [ ] **Step 8: Cập nhật `docs/02` mục 2 và 10, rồi commit** — `Feat: Importer glTF/GLB riêng (GltfSceneImporter)` (Task 3 và 4)

### Task 5: Chuyển Editor và test sang importer mới

**Files:**
- Create: `Domain/Model/Importers/SceneImporterFactory.hpp/.cpp`
- Modify: `Editor/Scene/ModelImport.hpp/.cpp`, `Editor/EditorApplication.cpp` (dòng trạng thái), `tests/test_engine_logic.cpp`, `tests/test_editor.cpp`, `tests/test_wx_integration.cpp:853`

**Interfaces — Produces:**

```cpp
enum class SceneImporterSpec { Gltf, Assimp };
class SceneImporterFactory {
public:
	static SceneImporterSpec GetSpec(const std::string& file); // theo đuôi file, không phân biệt hoa thường
	static std::unique_ptr<ISceneImporter> Create(SceneImporterSpec spec, CoreEngine::BaseResourceManager* resources);
};
// ModelImportResult: std::vector<std::string> Warnings;
```

- [ ] **Step 1: Viết test `SceneImporterFactorySpec`**: `a.gltf`, `a.GLB`, `D:/m\xC3\xB4/a.glb` là `Gltf`; `a.fbx`, `a`, `gltf` là `Assimp`.

- [ ] **Step 2: Viết factory, chạy test, đạt**

- [ ] **Step 3: Viết bản `_temp_UsesGltfImporter` của 13 test** `SceneImport*` dùng file glTF: `KeepsGeometry`, `TextureCoordinates`, `TextureFallback`, `AlphaMode`, `AlphaBlending`, `TextureWrap`, `DoubleSided`, `FlattenMirroredWinding`, `NormalMap`, `TangentsOfModels`, `LightRange`, `LengthsInMeters`, `BuildsNodeTree`; và của phần dùng `AssimpSceneImporter` trong `test_wx_integration`. Bản sao chỉ đổi `Model::AssimpSceneImporter` thành lớp trợ giúp trong test:

```cpp
class FileSceneImporter : public Model::ISceneImporter {
public:
	explicit FileSceneImporter(CoreEngine::BaseResourceManager* resources) : mResources(resources) {}
	std::unique_ptr<Model::ImportedScene> ImportScene(const char* file, size_t maxEntities) override {
		return Model::SceneImporterFactory::Create(Model::SceneImporterFactory::GetSpec(file ? file : ""), mResources)->ImportScene(file, maxEntities);
	}
private:
	CoreEngine::BaseResourceManager* mResources;
};
```

- [ ] **Step 4: Chạy `test_engine_logic _temp_`.** Chỗ nào không đạt thì tìm nguyên nhân trong `GltfSceneImporter`, không sửa kỳ vọng của test.

- [ ] **Step 5: `ModelImport::Load` dùng factory và chép `Warnings`.** Dòng trạng thái thêm `, 2 warnings (see the log)` khi có cảnh báo. Chạy `ctest`: các test `ModelImport*` của `test_editor` đạt mà không sửa (số node, đỉnh, tam giác của `TestCharacter.glb` và `Fox.gltf` giữ nguyên).

- [ ] **Step 6: Đổi 13 test gốc sang `FileSceneImporter`, xóa bản `_temp_`, chạy `ctest`, 5/5 đạt**

- [ ] **Step 7: Mở Editor**, xem một file `.gltf`, một `.glb`, một `.fbx`

- [ ] **Step 8: Cập nhật `docs/02` (sơ đồ mục 10, "Mở một model" mục 11, "Thêm cách tìm texture" mục 13), rồi commit** — `Feat: Editor mở glTF/GLB bằng importer riêng`

### Task 6: `GltfWriter`

**Files:** Create: `Domain/Model/Gltf/GltfWriter.hpp/.cpp`. Test: `tests/test_engine_logic.cpp`

**Interfaces — Produces:**

```cpp
class GltfWriter {
public:
	static std::string WriteJson(const GltfDocument& document);              // có thụt dòng
	static std::vector<unsigned char> WriteGlb(const GltfDocument& document); // Buffers[0] thành chunk BIN
};
```

- [ ] **Step 1: Viết test `GltfWriterRoundTrip`**

Dựng một `GltfDocument` có mọi trường ghi được (kể cả PBR, `KHR_texture_transform`, `extras.InputProcessor`, đèn). `Read(WriteGlb(d))` và `Read(WriteJson(d))` cho lại đúng từng trường. `0.1f` xuất hiện là `0.1`. Tên `ảnh "gỗ"\n` đọc lại đúng. `WriteGlb`: độ dài chia hết cho 4, ô độ dài bằng cỡ thật, chunk JSON đệm bằng dấu cách, BIN đệm bằng 0. Document không có material thì JSON không có khóa `materials`.

- [ ] **Step 2: Chạy, thấy lỗi biên dịch; viết code; chạy lại, đạt**

Giá trị bằng mặc định của đặc tả thì không ghi. `extensionsUsed` tính từ những gì được ghi.

### Task 7: `GltfSceneExporter`

**Files:** Create: `Domain/Model/ISceneExporter.hpp`, `Domain/Model/Gltf/GltfSceneExporter.hpp/.cpp`. Test: `tests/test_engine_logic.cpp`

**Interfaces — Consumes:** `ImportedScene`, `GltfWriter`, `GltfUri::Encode`. **Produces:**

```cpp
class ISceneExporter {
public:
	virtual ~ISceneExporter() = default;
	virtual bool ExportScene(const ImportedScene& scene, const char* file) = 0; // file là UTF-8; false (có log) khi lỗi
};
class GltfSceneExporter : public ISceneExporter { /* đuôi .glb: một file; còn lại: .gltf + .bin + <tên>_textures/ */ };
```

- [ ] **Step 1: Viết test `GltfExportRoundTrip`**, cho cả `.gltf` và `.glb`

Nhập `alpha_modes.gltf`, `alpha_modes_mask.gltf`, `double_sided.gltf`, `lights.gltf`, `normal_map.gltf`, `texture_wrap.gltf`, `TestCharacter.glb`, `Wolf_One_fbx7.4_binary.fbx`; xuất; nhập lại; so từng node theo thứ tự: tên, TRS (1e-6), số đỉnh, chỉ số, vị trí (bằng nhau), normal, UV, tangent (1e-6), material (mọi trường), sampler, byte ảnh, đèn (mọi trường). Riêng `Sides` của FBX đổi từ `Unspecified` sang `Double`, vì glTF chỉ có có/không. Node nhiều mesh ghi thành một mesh glTF nhiều primitive, đặt tên theo node, nên không so tên mesh của các node đó.

- [ ] **Step 2: Viết test `GltfExportValues`**

- Material `Specular 0.5`, `Shininess 64`, `Ambient 0.2`: nhập lại đúng; JSON có `roughnessFactor` bằng `(2/66)^0.25`, sai số 1e-6.
- Material đọc từ `alpha_modes.gltf`: JSON không có `extras`.
- `Range` 1000: JSON không có `range`. Góc nón 0.5 và 0.5: góc trong nhỏ hơn góc ngoài.
- Normal dài 2: ghi ra dài 1. Vị trí `NaN`: `ExportScene` trả false, không có file nào được tạo.
- `POSITION` có `min` và `max` đúng.

- [ ] **Step 3: Viết test `GltfExportFiles`**

- *Review Focus 1:* xuất vào `mô hình gỗ/cảnh 1.gltf` với ảnh `ảnh gỗ.png`; nhập lại có texture.
- *Review Focus 2:* xuất `.gltf` hai lần vào cùng chỗ, lần hai dùng cảnh vừa nhập lại: byte ảnh không đổi. Xuất thất bại đè lên file cũ: file cũ còn nguyên, không còn `.tmp`.
- *Review Focus 4:* `a/wood.png` và `b/wood.png` khác nội dung: hai file trong `<tên>_textures`, nhập lại đúng byte từng ảnh.
- *Review Focus 5:* cảnh chỉ có đèn: nhập lại được. `ImportedScene` rỗng: trả false, không tạo file.
- Ảnh `.bmp`: ghi thành PNG (byte đầu `89 50 4E 47`), URI đuôi `.png`.

- [ ] **Step 4: Chạy, thấy không đạt; viết code; chạy lại, đạt**

`STB_IMAGE_WRITE_IMPLEMENTATION` đặt trong `GltfSceneExporter.cpp`; gọi `stbi_set_flip_vertically_on_load(false)` trước khi giải mã. `MeshConfig` cull tương ứng `FaceSides::Single`, còn lại ghi `doubleSided` true.

### Task 8: `NodeTreeReader`

**Files:** Create: `Domain/Model/NodeTreeReader.hpp/.cpp`. Modify: `CMakeLists.txt`, `msvc/generate.py` (file nằm ngoài glob). Test: `tests/test_engine_logic.cpp`

**Interfaces — Produces:**

```cpp
class NodeTreeReader {
public:
	using TextureLookup = std::function<ImportedTexture(CoreEngine::ITexture*)>;
	// Các node con của root thành node gốc của cảnh (Parent == -1); root không được xuất.
	static ImportedScene Read(const CoreEngine::Node& root, const TextureLookup& findTexture);
};
```

- [ ] **Step 1: Viết test `NodeTreeRoundTrip`**

Dựng cây: khối hộp có material Phong (`Specular 0.5`, `Shininess 64`), node con lật `scale -1`, đèn hướng (`Color {1, 0.96, 0.9}`, `Intensity 0.8`, `CastShadows`), đèn điểm, đèn spot nằm trong node xoay, một node không có `TransformComponent`, một mesh blending, một mesh `CastShadows == false`. `Read`, xuất `.glb`, nhập, `ModelNodeBuilder::Build`: mọi ma trận thế giới, material, đèn, config bằng cây gốc; riêng `DoubleSided` của mesh không cull thành true. `Color` và `Intensity` của đèn hướng giữ đúng cặp 0.8 và `{1, 0.96, 0.9}`.

- [ ] **Step 2: Viết test `NodeTreeReaderWarnings`**: node có `CameraComponent`, `SkyboxComponent`, `ScriptComponent`, `AnimatorComponent`, hoặc mesh bị `Disable()`: mỗi loại một cảnh báo nêu tên node; mesh bị tắt không có trong kết quả.

- [ ] **Step 3: Chạy, thấy không đạt; viết code; chạy lại, đạt; `ctest` 5/5 đạt**

- [ ] **Step 4: Cập nhật `docs/02` mục 2 và 10 (chiều xuất), rồi commit** — `Feat: Exporter glTF/GLB (GltfSceneExporter, NodeTreeReader)` (Task 6, 7, 8)

### Task 9: File > Export Scene trong Editor

**Files:**
- Create: `Editor/Scene/ModelExport.hpp/.cpp`
- Modify: `Editor/Assets/TextureLibrary.hpp/.cpp`, `Editor/Scene/ModelImport.hpp/.cpp`, `Editor/EditorApplication.hpp/.cpp`, `Editor/Window/WxEditorWindow.cpp`, `CMakeLists.txt` và `msvc/generate.py` (thêm `ModelExport.cpp` cho `test_editor`)
- Test: `tests/test_editor.cpp`

**Interfaces — Produces:**

```cpp
struct TextureOrigin { Shared<const std::vector<unsigned char>> EmbeddedBytes; CoreEngine::TextureConfiguration Sampler; };
// TextureLibrary
void Register(const CoreEngine::ITexture* texture, const std::string& source, TextureOrigin origin = {});
TextureOrigin GetOrigin(const CoreEngine::ITexture* texture) const; // mặc định khi không biết
// ModelImportResult: std::vector<TextureOrigin> TextureOrigins; // cùng thứ tự với Textures

struct ModelExportResult { bool Succeeded = false; size_t NodeCount = 0; size_t MeshCount = 0; std::vector<std::string> Warnings; };
class ModelExport {
public:
    static ModelExportResult Save(const std::string& path, const CoreEngine::Node& sceneRoot, const TextureLibrary& textures);
};
bool EditorApplication::ExportScene(const std::string& path);
```

- [ ] **Step 1: Viết test `TextureLibraryOrigin`**: đăng ký kèm byte và wrap thì `GetOrigin` trả lại đúng; texture lạ trả mặc định; `Clear` xóa hết; các kiểm tra `TextureLibraryRegister` hiện có vẫn đạt.

- [ ] **Step 2: Viết test `ModelExportScene`**: nhập `embedded.glb` và `textured.gltf` vào một cây, đăng ký texture, `Save` ra `.glb` và `.gltf`, nhập lại: cùng số node, mesh, đỉnh; ảnh nhúng cùng byte. Đường dẫn vào thư mục không tồn tại: `Succeeded == false`. Texture mà thư viện không biết nguồn: xuất được, có cảnh báo.

- [ ] **Step 3: Chạy, thấy không đạt; viết code; chạy lại, đạt**

Menu: `&Export Scene...\tCtrl+E`, dưới Open Model. Hộp thoại `wxFD_SAVE | wxFD_OVERWRITE_PROMPT`, bộ lọc `glTF Binary (*.glb)|*.glb|glTF (*.gltf)|*.gltf`; không gõ đuôi thì thêm đuôi theo bộ lọc đang chọn. Thành công: `Exported 'x.glb': 5 nodes, 3 meshes`, thêm `, 2 warnings (see the log)` khi có. Thất bại: hộp thông báo như Open Model.

- [ ] **Step 4: Kiểm trong Editor**: mở `TestCharacter.glb` và một file FBX, thêm đèn spot, xuất `.glb` rồi `.gltf`, New Scene, mở lại, so bằng mắt; kiểm `Ctrl+E` không đụng phím nào khác

- [ ] **Step 5: Cập nhật `docs/02` mục 11, `README.md` (điều khiển), rồi commit** — `Feat: Editor xuất cảnh ra glTF/GLB`

### Task 10: Kiểm với file Khronos và glTF Validator

**Files:** chương trình tạm trong thư mục scratchpad, không commit.

- [ ] **Step 1: So hai importer trên 113 model** trong `C:\Users\kotex\AppData\Local\Temp\claude\s\232716366448\scratchpad\khronos-assets\Models` (chỉ đọc): số node, mesh, đỉnh, tam giác, khung bao, số texture. Ghi lại từng khác biệt kèm nguyên nhân; khác do importer mới sai thì sửa và thêm test.

- [ ] **Step 2: Vòng kín trên 113 model**: nhập, xuất `.glb`, nhập lại, cùng số mesh, đỉnh, tam giác, khung bao.

- [ ] **Step 3: Hỏi chủ repo trước khi tải** `gltf_validator-2.0.0-dev.3.10-win64.zip` (2 320 898 byte, trang Releases của KhronosGroup/glTF-Validator). Được đồng ý thì giải nén ngoài repo và chạy trên các file xuất ở Task 7, 9 và Step 2. Đạt khi 0 lỗi. Không được đồng ý thì báo tiêu chí này chưa kiểm.

- [ ] **Step 4: Commit các bản sửa** (nếu có), mỗi lỗi một commit `Fix:` kèm test

### Task 11: Luật

**Files:** Modify: `CLAUDE.md`, `claude-changelog.md`

- [ ] **Step 1: Sửa `CLAUDE.md`**: danh sách thư viện (RapidJSON); mục Editor (`Scene/ModelExport` là chỗ thứ hai dùng `Domain/`, `TextureLibrary` nhớ byte ảnh nhúng và sampler); phân tầng; quy ước importer (glTF qua `GltfSceneImporter`, chọn bằng `SceneImporterFactory`, `TexturePathResolver`, V thành `1 - V`, không lùi về Assimp); material alpha và normal map (nguồn là `GltfSceneImporter` cho glTF); đèn (`ImportedLight::Intensity`); luật mới: đổi importer hoặc exporter phải giữ `GltfImport*`, `GltfExport*`, `NodeTree*` đạt.

- [ ] **Step 2: Thêm mục vào `claude-changelog.md`** theo "Cách ghi" ở đầu file, commit cả hai file — `Docs: Cập nhật CLAUDE.md và changelog cho importer/exporter glTF`

- [ ] **Step 3: Commit nhỏ điền hash** vào changelog
