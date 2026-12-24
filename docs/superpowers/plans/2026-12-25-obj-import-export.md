# OBJ importer và exporter: kế hoạch hiện thực

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Engine tự đọc OBJ và MTL, ghi OBJ, MTL và ảnh; `.obj` không còn qua Assimp.

**Architecture:** `ObjReader`, `MtlReader`, `ObjWriter` chỉ biết byte và `ObjDocument`/`ObjMaterial`. `ObjSceneImporter`/`ObjSceneExporter` nối chúng với `ImportedScene`. Phần nạp ảnh, đặt tên ảnh và ghép metallic-roughness chuyển lên `Formats/` để dùng chung.

**Tech Stack:** C++20, glm, stb, CMake + vcpkg, không thêm dependency.

**Spec:** `docs/superpowers/specs/2026-12-25-obj-import-export-design.md`

## Global Constraints

- Không thêm dependency. `Domain/` không biết `Editor/`. `Formats/` không include gì của `Fallback/`.
- `Domain/`: namespace `Model`, tab, ngoặc K&R; `Editor/`: Allman, `namespace Editor`; test theo tệp lân cận.
- Chuỗi cảnh báo và log bằng tiếng Anh, comment bằng tiếng Việt như tệp lân cận.
- 1 đơn vị là 1 m, trục giữ nguyên, Y lên, cả đọc và ghi.
- Ghi lỗi thì file cũ còn nguyên. Không bỏ gì khi đọc hoặc ghi mà không cảnh báo, trừ danh sách im lặng của spec (comment, `Ka`, `map_Ka`, `map_Ns`, `disp`, `refl`, `Ni`, `Tf`, `illum`, `sharpness`, `-blendu`, `-blendv`, `-cc`, `-boost`, `-texres`).
- Test mới dùng `assert`, thêm vào danh sách cuối tệp; tệp mới thêm hàm vào `EngineLogicTests.hpp` và `main()`.
- Sửa test cũ theo quy tắc `_temp_` của `CLAUDE.md`; không commit test `_temp_`.
- Trước mỗi commit: `clang-format` (tệp mới: cả tệp; tệp cũ: dòng sửa), `pwsh tools/tidy.ps1` 0 lỗi. Commit chứa dòng `Co-Authored-By`. Không push, không đổi nhánh.
- Build trong Developer PowerShell: `cmake --preset vcpkg-debug; cmake --build --preset vcpkg-debug`.
- Thư mục mới: thêm `Domain/Model/Formats/Obj/*.cpp` vào `CMakeLists.txt` và `msvc/generate.py`. Thêm tệp: `py msvc/generate.py`.

## Review Focus

1. Dòng có tab và khoảng trắng thừa cuối dòng (`f 1 2 3   `): đọc như thường (Task 2).
2. `mtllib` hoặc ảnh ghi đường dẫn tuyệt đối của máy khác: tìm được file cùng tên cạnh model (Task 4).
3. Tên vật liệu có dấu cách: `usemtl` khớp `newmtl` (Task 4).
4. `-o -0.5 0 0 a.png`: số âm không bị hiểu là tùy chọn, tên file đúng (Task 2).
5. Hai vật liệu chỉ khác ảnh: khi ghi không bị gộp làm một (Task 6).

---

### Task 1: Chuyển mã ảnh dùng chung lên `Formats/`

**Files:**
- Move: `Domain/Model/Fallback/Assimp/MetallicRoughnessPacker.{hpp,cpp}` → `Domain/Model/Formats/`
- Move: `Domain/Model/Formats/Gltf/GltfImageFile.{hpp,cpp}` → `Domain/Model/Formats/ImageFile.{hpp,cpp}`
- Modify: `AssimpMaterialReader.{hpp,cpp}`, `GltfSceneExporter.cpp`, include trong `tests/engine_logic/AssimpPbrTests.cpp`

**Interfaces (Produces):**

```cpp
// ImageFile.hpp
struct ImageFile {
	std::string Name; // tên file UTF-8, đuôi đúng với MimeType
	std::string MimeType;
	std::shared_ptr<const std::vector<unsigned char>> Bytes;
	static ImageFile Load(const ImportedTexture& texture); // ném FileError
};
// Các ảnh sẽ ghi vào một thư mục texture (rỗng: ảnh được nhúng, không có ảnh nguồn nào phải giữ).
class ImageFolder {
public:
	ImageFolder(const std::filesystem::path& folder, const std::vector<ImportedTexture>& textures);
	// Ảnh trùng byte dùng lại; tên trùng (không phân biệt hoa thường), hoặc trùng ảnh nguồn khác đang ở trong thư mục,
	// được thêm _1, _2. Trả về chỉ số trong Images(). source: ImportedTexture::Source của ảnh.
	int Add(ImageFile image, const std::string& source);
	const std::vector<ImageFile>& Images() const;
};
```

Logic của `ImageFolder` là `DocumentBuilder::AddImage`, `mSourcesInFolder` và `FoldFileName` đang có. `STB_IMAGE_WRITE_IMPLEMENTATION` đi theo `ImageFile.cpp`. `GltfImageFile` thôi ném `GltfError`; `ExportScene` đã bắt `std::exception`.

- [ ] **Step 1:** Chạy `test_engine_logic Gltf`, `test_engine_logic MetallicRoughness`, `test_editor ModelExport`, ghi số đạt làm mốc.
- [ ] **Step 2:** Chuyển tệp, đổi tên, cho `DocumentBuilder` dùng `ImageFolder`; `py msvc/generate.py`.
- [ ] **Step 3:** Build, chạy lại ba lệnh. Expected: số đạt như mốc, không sửa test case nào.
- [ ] **Step 4:** Commit `Refactor: Chuyển mã ảnh và ghép metallic-roughness lên Formats`.

---

### Task 2: Đọc OBJ và MTL thành dữ liệu thô

**Files:**
- Create: `Domain/Model/Formats/Obj/{ObjDocument.hpp,ObjError.hpp,ObjReader.hpp,ObjReader.cpp,MtlReader.hpp,MtlReader.cpp}`
- Create: `tests/engine_logic/ObjImportTests.cpp`; Modify: `EngineLogicTests.hpp`, `tests/test_engine_logic.cpp`, `CMakeLists.txt`, `msvc/generate.py`

**Interfaces (Produces):**

```cpp
// ObjDocument.hpp
struct ObjCorner { std::uint32_t Position = 0; std::int32_t Coordinate = -1, Normal = -1; }; // chỉ số từ 0, đã kiểm
struct ObjFace { std::uint32_t First = 0, Count = 0, Object = 0, Group = 0, Material = 0, Smoothing = 0; };
struct ObjDocument {
	std::vector<glm::vec3> Positions;
	std::vector<glm::vec3> Colors; // rỗng khi không đỉnh nào có màu; không thì cùng cỡ Positions, đỉnh không màu là trắng
	std::vector<bool> IsColored;   // cùng cỡ Colors
	std::vector<glm::vec2> Coordinates;
	std::vector<glm::vec3> Normals;
	std::vector<ObjCorner> Corners;
	std::vector<ObjFace> Faces;    // cả mặt dưới 3 đỉnh
	std::vector<std::string> Objects{ "" }, Groups{ "" }, Materials{ "" }; // byte của file; chỉ số 0: chưa đặt
	bool HasObjects = false, HasGroups = false;
	std::vector<std::string> Libraries; // phần còn lại của mỗi dòng mtllib
	std::vector<std::string> Warnings;  // không lặp
};
struct ObjTexture { std::string File; bool Clamp = false; float BumpScale = 1.0f; };
struct ObjMaterial {
	std::string Name;
	std::optional<glm::vec3> Diffuse, Specular, Emissive;
	std::optional<float> Shininess, Dissolve, Transparency, Metallic, Roughness;
	std::optional<ObjTexture> DiffuseMap, SpecularMap, EmissiveMap, NormalMap, BumpMap, MetallicMap, RoughnessMap;
};
// ObjReader.hpp
struct ObjReader { static ObjDocument Read(std::span<const std::byte> bytes); }; // ném ObjError
// MtlReader.hpp: thêm vật liệu vào cuối materials; tên đã có thì giữ bản đầu
struct MtlReader {
	static void Read(std::span<const std::byte> bytes, std::vector<ObjMaterial>& materials, std::vector<std::string>& warnings);
};
```

- [ ] **Step 1:** Viết test `ObjImportReader`, `ObjImportReaderRefused`, `ObjImportMtlReader`:

```cpp
const auto document = Read("\xEF\xBB\xBF# c\r\nv 0 0 0\r\nv 1 0 0 1 0 0\r\nv 0 1 0\nv 1 1 0\rvt 0.5\nvn 0 0 1\n"
                           "o a b\ng g1\nusemtl my paint\ns 2\nf 1/1/1 \\\n2//1\t3   \nf -4 -3 -1 4\ns off\nf 1 2 5\nv 2 2 2\n");
assert(document.Positions.size() == 5 && document.Coordinates[0] == glm::vec2(0.5f, 0.0f));
assert(document.IsColored[1] && !document.IsColored[0] && document.Colors[0] == glm::vec3(1.0f));
assert(document.Faces.size() == 3 && document.Faces[0].Count == 3 && document.Faces[1].Count == 4);
assert(document.Corners[0].Coordinate == 0 && document.Corners[1].Coordinate == -1 && document.Corners[1].Normal == 0);
assert(document.Corners[3].Position == 0 && document.Corners[5].Position == 3); // chỉ số âm
assert(document.Corners.back().Position == 4);                                  // trỏ tới đỉnh khai báo sau
assert(document.Objects[document.Faces[0].Object] == "a b" && document.Materials[document.Faces[0].Material] == "my paint");
assert(document.Faces[0].Smoothing == 2 && document.Faces[2].Smoothing == 0);
// Từ khóa không đọc, mỗi từ một cảnh báo; call và csh không chạy
assert(Read("v 0 0 0\nl 1 1\nl 1 1\ncall x.obj\nzz 1\n").Warnings.size() == 3);
// Từ chối: ném ObjError
for (const char* bad : {"", "# only\n", "v 0 0\n", "v a 0 0\n", "v 0 0 0\nf 0 1 1\n", "v 0 0 0\nf 1 1 2\n",
                        "v 0 0 0\nf -2 1 1\n", "v 0 0 0\nf 1.5 1 1\n", "v 0 0 0\nf 1/1 1 1\n"}) assert(IsRefused(bad));
assert(IsRefused(std::string("v 0 0 0\n\0", 9)));
```

MTL:

```cpp
std::vector<Model::ObjMaterial> materials;
std::vector<std::string> warnings;
ReadMtl("newmtl my paint\nKd 0.5\nKs 1 0 0\nNs 10\nd -halo 0.4\nPm 0\nmap_Kd -clamp on -o -0.5 0 0 my tex.png\n"
        "bump -bm 2 b.png\nnorm n.png\nKa spectral a.rfl\nmap_d a.png\nnewmtl my paint\nKd 1\n", materials, warnings);
assert(materials.size() == 1 && *materials[0].Diffuse == glm::vec3(0.5f) && *materials[0].Dissolve == 0.4f);
assert(materials[0].DiffuseMap->File == "my tex.png" && materials[0].DiffuseMap->Clamp);
assert(materials[0].BumpMap->BumpScale == 2.0f && materials[0].NormalMap->File == "n.png" && *materials[0].Metallic == 0.0f);
// cảnh báo: -o, d -halo, map_d, vật liệu trùng tên; Ka im lặng
assert(warnings.size() == 4);
```

`Kd spectral f.rfl` và `Ks xyz 1 1 1` cho cảnh báo và để trống. `map_Kd` không có tên file: bỏ, cảnh báo.

- [ ] **Step 2:** Build `test_engine_logic`. Expected: lỗi biên dịch vì chưa có `ObjReader.hpp`.
- [ ] **Step 3:** Hiện thực theo mục "Đọc" của spec: nối dòng `\`, comment `#` chỉ ở đầu dòng hoặc sau khoảng trắng, số bằng `ParseNumber`/`NarrowToFloat`, chỉ số âm đổi ngay tại dòng, chỉ số dương kiểm sau khi đọc hết.
- [ ] **Step 4:** `test_engine_logic ObjImport`. Expected: đạt.
- [ ] **Step 5:** Commit `Feat: Đọc file OBJ và MTL`.

---

### Task 3: `ObjSceneImporter`: node, mesh, hình học

**Files:**
- Create: `Domain/Model/Formats/Obj/ObjSceneImporter.{hpp,cpp}`; Modify: `ObjImportTests.cpp`

**Interfaces (Consumes):** `ObjReader::Read`, `TriangulatePolygon(corners, &isTooLarge)`, `MeshTangentGenerator::Generate`, `NameToUtf8`, `ReadFileBytes`.

**Interfaces (Produces):**

```cpp
class ObjSceneImporter : public ISceneImporter {
public:
	explicit ObjSceneImporter(CoreEngine::BaseResourceManager* resources = nullptr); // nullptr: bỏ qua texture
	std::unique_ptr<ImportedScene> ImportScene(const char* file, size_t maxEntities) override; // nullptr, có log, khi hỏng
};
```

Test dùng `ImportObj(obj, extraFiles = {}, resources = nullptr, maxEntities = 1000)`: ghi vào thư mục tạm bằng `WriteModelFiles`, file `model.obj`.

- [ ] **Step 1:** Viết test:

`ObjImportGrouping`
```cpp
// không có o, g: một node gốc "model" giữ mesh
assert(plain->Nodes.size() == 1 && plain->Nodes[0].Name == "model" && plain->CountMeshes() == 1);
// "o A" (usemtl m1, m2), "o B", "o A" lần nữa, một mặt trước "o": gốc + A + B
assert(objects->Nodes.size() == 3 && objects->Nodes[0].Meshes.size() == 1 && objects->Nodes[1].Parent == 0);
assert(objects->Nodes[IndexOf(*objects, "A")].Meshes.size() == 2);
assert(objects->Nodes[IndexOf(*objects, "A")].Meshes[0].Name == "m1");
// chỉ có g thì g là node; có cả o và g thì o, kèm cảnh báo "groups"
assert(IndexOf(*groups, "G") > 0 && HasWarning(*both, "groups inside objects"));
// maxEntities = 2: một node, Flattened, một mesh mỗi vật liệu
assert(flat->Flattened && flat->Nodes.size() == 1 && flat->Nodes[0].Meshes.size() == 2);
```

`ObjImportGeometry`
```cpp
// hai tam giác chung cạnh, có vn: đỉnh dùng chung được giữ
assert(data.Positions.size() == 4 && data.Indices.size() == 6);
// không vn, không s: normal phẳng, hai mặt gập không chung đỉnh
assert(flat.Positions.size() == 6);
// s 1: chung đỉnh, normal cạnh chung là trung bình hai mặt
assert(smooth.Positions.size() == 4 && Vec3Equal(smooth.Normals[shared], glm::normalize(a + b)));
// vn bằng 0 được tính lại; đa giác lõm giữ diện tích; mặt 2 đỉnh bị bỏ có cảnh báo
// có vt: góc thiếu vt nhận (0,0), có Tangents
// đỉnh có màu: HasVertexColors, đỉnh không màu trắng
// NaN hoặc 1e39: mặt dùng nó bị bỏ, cảnh báo; đám mây điểm: CountMeshes() == 0, cảnh báo "point cloud"
// không còn mặt nào sau khi bỏ NaN, file rỗng, file không tồn tại: nullptr
// tên đối tượng "ch\xE9o" (Latin-1) thành "chéo"; đường dẫn file tiếng Việt mở được
// vật liệu mặc định: ImportedPhong, BaseColor == vec4(1), Sides == Unspecified
```

Mỗi dòng comment trên là một trường hợp phải viết thành `assert` trong test.

- [ ] **Step 2:** Build. Expected: lỗi biên dịch.
- [ ] **Step 3:** Hiện thực theo "Node và mesh" và "Hình học". Khóa gộp đỉnh: (`v`, `vt`, `vn` hoặc nhóm làm mượt), `std::unordered_map`; góc phẳng không vào bảng. Normal làm mượt cộng dồn theo (đỉnh, nhóm), trọng số diện tích. Vật liệu ở task này: tên theo `usemtl`, giá trị mặc định.
- [ ] **Step 4:** `test_engine_logic ObjImport`. Expected: đạt.
- [ ] **Step 5:** Commit `Feat: Engine tự đọc hình học OBJ`.

---

### Task 4: Vật liệu và texture khi đọc

**Files:**
- Modify: `ObjSceneImporter.cpp`, `Domain/Model/Formats/ImageFile.{hpp,cpp}`, `ObjImportTests.cpp`

**Interfaces (Consumes):** `MtlReader::Read`, `TexturePathResolver::Resolve`, `MetallicRoughnessPacker::{Pack,CanRead}`.

**Interfaces (Produces):** `static std::optional<bool> ImageFile::IsGray(const std::vector<unsigned char>& bytes);` — rỗng khi không giải mã được; xám khi trung bình của (max − min) trong R, G, B nhỏ hơn 8.

- [ ] **Step 1:** Viết test (ảnh thật tạo bằng `stbi_write_png_to_func`, `ConfiguredResources`):

`ObjImportMaterial`
```cpp
// mỗi dòng của bảng vật liệu trong spec
assert(phong.BaseColor == glm::vec4(0.5f, 0.25f, 1.0f, 0.4f) && phong.Alpha == Model::AlphaMode::Blend); // Kd + d
assert(FloatEqual(fromTr.BaseColor.a, 0.75f) && both.BaseColor.a == 0.4f);                               // Tr 0.25; d thắng Tr
assert(noNs.Specular == Model::ImportedPhong{}.Specular);      // Ks không có Ns
assert(onlyMap.Specular == Model::ImportedPhong{}.Specular && onlyMap.SpecularTexture);
assert(emissiveMapOnly.Emissive == glm::vec3(1.0f));
assert(clamped.Applied.WrapSMethod == CoreEngine::WrapMethod::ClampToEdge);
// không tìm thấy mtl → thử model.mtl, cảnh báo; usemtl không có → cảnh báo; tên có dấu cách khớp
// đường dẫn tuyệt đối không tồn tại ("Z:/other/tex.png", cả ở mtllib) tìm được file cùng tên cạnh model
// "mtllib a.mtl b.mtl": đọc cả hai
// ảnh hỏng: cảnh báo "can't be read", không texture; resources == nullptr: không texture, không cảnh báo
```

`ObjImportPbr`
```cpp
assert(std::holds_alternative<Model::ImportedPbr>(pm.Shading));            // Pm 0
assert(std::holds_alternative<Model::ImportedPhong>(prOnly.Shading) && HasWarning(*scene, "Pr"));
assert(pbr.Metallic == 1.0f && pbr.Roughness == 1.0f && pbr.MetallicRoughnessTexture); // map_Pm + map_Pr
assert(baseTexture.ColorSpace == CoreEngine::TextureColorSpace::Srgb);
assert(HasWarning(*scene, "specular map"));                                 // map_Ks khi PBR
// màu đỉnh của mesh PBR được giải mã: 0.5 thành pow(0.5, 2.2)
```

`ObjImportBumpMap`
```cpp
assert(colored.NormalTexture && colored.NormalScale == 2.0f);   // bump -bm 2, ảnh (128,128,255)
assert(!gray.NormalTexture && HasWarning(*scene, "bump map"));  // ảnh xám
assert(SourceOf(*scene, both.NormalTexture).ends_with("norm.png")); // norm thắng bump
```

`ObjImportSpider`: đọc `models/obj/spider.obj` bằng cả hai importer; cùng 19 mesh, 1368 tam giác, và theo từng node: cùng `BaseColor`, cùng tên file texture.

- [ ] **Step 2:** `test_engine_logic ObjImport`. Expected: các test mới fail (vật liệu còn mặc định).
- [ ] **Step 3:** Hiện thực bảng vật liệu của spec; luật `Ks`/`Ns` như `ReadHighlight` của `AssimpMaterialReader`. Mỗi vật liệu chỉ đọc một lần. `Textures` mỗi texture một mục.
- [ ] **Step 4:** Chạy lại. Expected: đạt.
- [ ] **Step 5:** Commit `Feat: Engine tự đọc vật liệu OBJ`.

---

### Task 5: Chuyển `.obj` sang importer của engine

**Files:**
- Modify: `Domain/Model/Importers/SceneImporterFactory.{hpp,cpp}`, `tests/engine_logic/SceneImportTests.cpp`, `tests/editor/ModelImportTests.cpp`

**Interfaces (Produces):** `SceneImporterSpec::Obj`.

- [ ] **Step 1:** Viết test `_temp_` (giữ test gốc):
  - `SceneImporterFactorySpec_temp_ObjHasOwnImporter`: `a.obj`, `a.OBJ`, `a.glb.obj` là `Obj`; `Create(Obj, nullptr)` là `ObjSceneImporter`.
  - `ModelImportFormats_temp_ObjVerticesAreMerged`: `spider.obj` cho 20 node, 19 mesh, 1368 tam giác, số đỉnh nhỏ hơn 4104; FBX và STL vẫn 4104.
- [ ] **Step 2:** Build, chạy `_temp_`. Expected: lỗi biên dịch vì chưa có `SceneImporterSpec::Obj`.
- [ ] **Step 3:** Thêm spec vào factory.
- [ ] **Step 4:** Chạy `_temp_`, rồi cả `test_engine_logic` và `test_editor`. Expected: `_temp_` đạt; chỉ hai test gốc trên fail. Ghi lại số đỉnh đo được của `spider.obj`.
- [ ] **Step 5:** Sửa hai test gốc theo hành vi mới với số đỉnh đo được, xóa `_temp_`, chạy lại. Expected: đạt hết.
- [ ] **Step 6:** Commit `Feat: Mở file OBJ bằng importer của engine`.

---

### Task 6: Ghi OBJ

**Files:**
- Create: `Domain/Model/Formats/Obj/{ObjWriter,ObjSceneExporter}.{hpp,cpp}`, `tests/engine_logic/ObjExportTests.cpp`
- Modify: `Domain/Model/Exporters/SceneExporterFactory.{hpp,cpp}`, `MetallicRoughnessPacker.{hpp,cpp}`, `EngineLogicTests.hpp`, `tests/test_engine_logic.cpp`

**Interfaces (Consumes):** `FlattenMeshes`, `FlatMesh::LinearOf`, `ImageFolder`, `PendingFiles`, `ObjDocument`, `ObjMaterial`.

**Interfaces (Produces):**

```cpp
struct ObjWriter {
	static std::string WriteObj(const ObjDocument& document, std::string_view library); // library: tên file .mtl
	static std::string WriteMtl(std::span<const ObjMaterial> materials);
};
struct MetallicRoughnessPacker { // thêm
	struct Maps { std::shared_ptr<const std::vector<unsigned char>> Metallic, Roughness; }; // PNG xám
	// Tách ảnh đã ghép (G roughness, B metallic), mỗi kênh nhân hệ số của nó. Rỗng khi không giải mã được.
	static std::optional<Maps> Split(const std::vector<unsigned char>& packed, float metallic, float roughness);
};
class ObjSceneExporter : public ISceneExporter { // HoldsScene() == false
public:
	bool ExportScene(const ImportedScene& scene, const char* file) override;
	std::vector<std::string> FindDropped(const ImportedScene& scene) const override;
};
// SceneExporterSpec::Obj cho ".obj"; bỏ qua MeshExportOptions
```

`ObjWriter` ghi `o` khi `Object` đổi, `usemtl` khi `Material` đổi, mọi đỉnh có màu khi `Colors` không rỗng; `WriteMtl` ghi `NormalMap`/`BumpMap` đều là `map_Bump -bm`.

- [ ] **Step 1:** Viết test (cảnh dựng trong bộ nhớ, đọc lại bằng `ObjSceneImporter` với `ExportResources`):

`ObjExportRoundTrip`
```cpp
// hai node "a", "a" và một node tên rỗng; một mesh có UV, normal, màu; một mesh không có gì
assert(ReadFileBytes(file).starts_with("# InputProcessor OBJ, unit: m, up: Y\nmtllib model.mtl\n"));
assert(IndexOf(*back, "a") > 0 && IndexOf(*back, "a.001") > 0 && IndexOf(*back, "object") > 0);
// vị trí, normal, UV, màu đỉnh đúng như đã ghi; mesh không có màu thành trắng
// node cha có transform và scale âm: vị trí theo tọa độ cảnh, chiều mặt khớp normal
// mesh skin ghi ở tư thế các khớp; tên node có xuống dòng hoặc " #" được thay bằng "_"
```

`ObjExportMaterials`
```cpp
// Phong: Kd, alpha, Ks, Ns, Ke, ba map, normal map + NormalScale, sampler kẹp mép đi một vòng
// PBR: Metallic 0.5 và ảnh ghép (G=100, B=200): đọc lại Metallic == 1, ảnh ghép có G=100, B=100
// emissive 2 x (1,0.5,0); vẫn là PBR khi Metallic 0 và không map
// hai vật liệu giống hệt ghi một "newmtl"; hai vật liệu chỉ khác ảnh ghi hai
// "newmtl" mang tên mesh, mesh không tên thì "material_N", không trùng nhau
// vertex color của mesh PBR được mã hóa khi ghi, đọc lại đúng giá trị cũ
// hai ảnh khác nhau cùng tên file ra hai file; xuất đè lên chính thư mục mà cảnh đang đọc ảnh: ảnh cũ không đổi
```

`ObjExportRefused`: cảnh không mesh hiện; đích là thư mục; tọa độ vô cực; ảnh không đọc được; texture không biết nguồn. Mỗi trường hợp: `false`, file `.obj`, `.mtl` cũ nguyên, không còn file tạm.

`ObjExportDropped`: mỗi mục của danh sách cảnh báo trong spec có một `assert` tìm nó; cảnh chỉ có một mesh đơn giản thì `FindDropped` rỗng.

`ObjExportOtherReaders`: `AssimpSceneImporter` đọc file, đúng số tam giác, vị trí, UV; đường dẫn tiếng Việt.

`MetallicRoughnessSplit`: `Split` rồi `Pack` cho lại đúng G, B đã nhân; byte rác cho rỗng.

- [ ] **Step 2:** Build. Expected: lỗi biên dịch.
- [ ] **Step 3:** Hiện thực theo mục "Ghi" của spec. Số bằng `std::to_chars` trên `float`. Thư mục ảnh `<tên>_textures`, chỉ tạo khi có ảnh; `.obj` thêm vào `PendingFiles` sau cùng.
- [ ] **Step 4:** `test_engine_logic Obj`, `test_engine_logic MetallicRoughness`. Expected: đạt.
- [ ] **Step 5:** Commit `Feat: Ghi file OBJ`.

---

### Task 7: Xuất OBJ từ Editor

**Files:**
- Modify: `Editor/Scene/ModelExport.{hpp,cpp}`, `Editor/Window/WxEditorWindow.cpp`, `Editor/EditorApplication.hpp`, `tests/editor/ModelExportTests.cpp`

**Interfaces (Consumes):** `SceneExporterSpec::Obj`.

- [ ] **Step 1:** Viết test:
  - `ModelExportDialogChoice_temp_ObjIsLastFileType`: chỉ số 6 và 99 cho `D:/scene.obj`; `D:/scene.obj` dưới bộ lọc glTF giữ đuôi.
  - `ModelExportObj` (mới): xuất node `cube` ở y = 2 ra `.obj`, mở lại: cùng khung bao, `HoldsScene == false`, `MeshCount` đúng.
- [ ] **Step 2:** `test_editor ModelExport`. Expected: `_temp_` fail (99 đang cho `.ply`); `ModelExportObj` đạt nếu `AddExtension` và factory của Task 6 đủ.
- [ ] **Step 3:** Thêm `{".obj", AsInScene}` vào cuối `ModelExport::Resolve` và `OBJ, m, Y up (*.obj)|*.obj` vào cuối `ExportWildcard`; comment của `ExportScene` nhắc `.obj`.
- [ ] **Step 4:** Chạy lại; sửa test gốc `ModelExportDialogChoice` (99 cho `.obj`), xóa `_temp_`, chạy cả `ctest --preset vcpkg-debug`. Expected: 100% đạt.
- [ ] **Step 5:** Commit `Feat: Xuất OBJ từ Editor`.

---

### Task 8: Tài liệu, kiểm bằng mắt, luật

**Files:**
- Modify: `docs/02-KIEN-TRUC-MA-NGUON.md`, `README.md`; sau cùng `CLAUDE.md`, `claude-changelog.md`

- [ ] **Step 1:** Viết OBJ vào chỗ tài liệu đang kể PLY (tìm bằng `ply` trong hai tệp). Commit `Docs: OBJ trong tài liệu`.
- [ ] **Step 2:** `ctest --preset vcpkg-debug`. Expected: 100% đạt.
- [ ] **Step 3:** Kiểm bằng mắt trong Editor: mở `spider.obj`, xuất, mở lại, so hình; làm tương tự với một model PBR có normal map. Có Blender hoặc MeshLab thì mở file xuất ra, không có thì ghi là chưa kiểm.
- [ ] **Step 4:** Commit luật riêng, theo mục "Luật cần cập nhật" của spec: `CLAUDE.md` và `claude-changelog.md` (luật trước, luật sau, `commit này (hash chờ điền)`), `Docs: Luật cho OBJ`.
- [ ] **Step 5:** Commit nhỏ điền hash: `Docs: Điền hash commit luật OBJ`.
