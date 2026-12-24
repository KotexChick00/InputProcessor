# STL importer và exporter: kế hoạch hiện thực

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Engine tự đọc STL (ASCII, binary) và ghi STL binary dùng được cho in 3D; `.stl` không còn qua Assimp.

**Architecture:** `StlReader`/`StlWriter` chỉ biết byte và `StlDocument`. `StlSceneImporter`/`StlSceneExporter` nối chúng với `ImportedScene`. Exporter được chọn qua `SceneExporterFactory`; phần ghi file an toàn tách khỏi exporter glTF thành `PendingFiles`.

**Tech Stack:** C++20, glm, CMake + vcpkg, không thêm dependency.

**Spec:** `docs/superpowers/specs/2026-12-24-stl-import-export-design.md`

## Global Constraints

- Không thêm dependency. `Domain/` không biết `Editor/`.
- `Domain/`: namespace `Model`, tab, ngoặc K&R (`Domain/.clang-format`); `Editor/`: Allman, `namespace Editor`.
- Chuỗi cảnh báo và log bằng tiếng Anh, comment bằng tiếng Việt như tệp lân cận.
- Đơn vị trong engine là mét; không đổi cỡ file STL của chương trình khác.
- Ghi lỗi thì file cũ còn nguyên. Không bỏ gì khi ghi mà không cảnh báo.
- Test mới dùng `assert`, thêm vào danh sách cuối tệp; tệp mới thêm hàm vào `EngineLogicTests.hpp` và `main()`.
- Sửa test cũ theo quy tắc `_temp_` của `CLAUDE.md`; không commit test `_temp_`.
- Trước mỗi commit: `clang-format` (tệp mới: cả tệp; tệp cũ: dòng sửa), `pwsh tools/tidy.ps1` 0 lỗi. Commit chứa dòng `Co-Authored-By`. Không push.
- Build trong Developer PowerShell: `cmake --preset vcpkg-debug; cmake --build --preset vcpkg-debug`.
- Thêm tệp hay thư mục: sửa `CMakeLists.txt` và `msvc/generate.py` như nhau, rồi `py msvc/generate.py`.

## Review Focus

1. File ASCII có UTF-8 BOM trước `solid`: đọc được (Task 2).
2. File ASCII ghi `facet` không kèm `normal`: đọc được, normal tính từ đỉnh (Task 2).
3. Node có scale 0 khi ghi: normal `(0,0,0)`, không NaN (Task 4).
4. Ghi một node con đang chọn: đúng vị trí trong cảnh (Task 5).
5. Ghi đè file đã có: không để lại `.tmp`, `.old` (Task 4).

---

### Task 1: Tách `PendingFiles`

**Files:**
- Create: `Domain/Model/Formats/PendingFiles.hpp`, `Domain/Model/Formats/PendingFiles.cpp`
- Modify: `Domain/Model/Formats/Gltf/GltfSceneExporter.cpp` (bỏ `FindFreeName`, `PendingFiles`), `CMakeLists.txt`, `msvc/generate.py` (thêm `Domain/Model/Formats/*.cpp`)

**Interfaces (Produces):**

```cpp
namespace Model {
	class FileError : public std::runtime_error { /* explicit FileError(const std::string&) */ };
	class PendingFiles { // như lớp hiện có
		void CreateFolder(const std::filesystem::path& folder);
		void Add(const std::filesystem::path& target, std::span<const std::byte> bytes);
		void Commit();
	};
}
```

- [ ] **Step 1:** Chạy `build/vcpkg-debug/test_engine_logic GltfExport`, ghi lại kết quả đạt làm mốc.
- [ ] **Step 2:** Chuyển nguyên hai phần sang tệp mới; `GltfError` trong chúng thành `FileError`. `ExportScene` đã bắt `std::exception` nên không đổi. Test nào chờ `GltfError` từ việc ghi file thì làm theo quy tắc `_temp_`.
- [ ] **Step 3:** Build, chạy `test_engine_logic GltfExport` và `test_editor ModelExport`. Expected: đạt.
- [ ] **Step 4:** Commit `Refactor: Tách PendingFiles khỏi exporter glTF`.

---

### Task 2: `StlReader`

**Files:**
- Create: `Domain/Model/Formats/Stl/StlDocument.hpp`, `StlError.hpp`, `StlReader.hpp`, `StlReader.cpp`
- Create: `tests/engine_logic/StlTestFiles.hpp`, `tests/engine_logic/StlImportTests.cpp`
- Modify: `tests/engine_logic/EngineLogicTests.hpp`, `tests/test_engine_logic.cpp`, `CMakeLists.txt`, `msvc/generate.py`

**Interfaces (Produces):**

```cpp
struct StlTriangle { glm::vec3 Normal{ 0.0f }; std::array<glm::vec3, 3> Vertices{}; std::uint16_t Attribute = 0; };
struct StlSolid { std::string Name; std::vector<StlTriangle> Triangles; };
struct StlDocument {
	bool IsBinary = false;
	std::string Header; // 80 byte của file binary, rỗng với ASCII
	std::vector<StlSolid> Solids;
	std::vector<std::string> Warnings;
};
class StlError : public std::runtime_error;
class StlReader { public: static StlDocument Read(std::span<const std::byte> bytes); }; // ném StlError
```

`StlTestFiles.hpp`: `std::string BinaryStl(const std::vector<Model::StlTriangle>&, std::string header = "test")`, tự ghép byte, **không** dùng `StlWriter`; `bool IsRefused(const std::string& bytes)` (true khi `Read` ném `StlError`).

- [ ] **Step 1:** Viết test.

```cpp
static void TestStlImportDetection() {
	const Model::StlTriangle one{ {0,0,1}, { glm::vec3{0,0,0}, {1,0,0}, {0,1,0} }, 0 };
	auto read = [](const std::string& bytes) { return Model::StlReader::Read(AsBytes(bytes)); };
	assert(read(BinaryStl({ one })).IsBinary);
	assert(read(BinaryStl({ one }, "solid made by CAD")).IsBinary);
	const auto padded = read(BinaryStl({ one }) + std::string(7, '\0'));
	assert(padded.IsBinary && padded.Solids[0].Triangles.size() == 1 && !padded.Warnings.empty());
	assert(IsRefused(""));
	assert(IsRefused(std::string(83, '\0')));
	assert(IsRefused(BinaryStl({})));                                        // n = 0
	assert(IsRefused(BinaryStl({ one }).substr(0, 120)));                    // thiếu byte
	std::string huge = BinaryStl({ one });
	huge.replace(80, 4, "\xFF\xFF\xFF\xFF", 4);
	assert(IsRefused(huge));                                                 // không cấp phát theo n
}
```

`AsBytes` cho `std::span<const std::byte>` đặt trong `StlTestFiles.hpp` dưới tên `StlBytes` (tên `AsBytes` đã có trong `GltfTestFiles.hpp` với kiểu khác); dùng `StlBytes` ở test trên.

```cpp
static void TestStlImportAscii() {
	const std::string text =
		"\xEF\xBB\xBFSOLID my part\r\n\tFACET NORMAL 0 0 1\r\n OUTER LOOP\r\n"
		"  VERTEX +1.0 0 0\r\n  VERTEX 1.5e-3 1 0\r\n  VERTEX -1 0 0\r\n ENDLOOP\r\n ENDFACET\r\nENDSOLID my part\r\n"
		"solid\nfacet\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\n"; // thiếu endsolid
	const auto document = Model::StlReader::Read(StlBytes(text));
	assert(!document.IsBinary && document.Solids.size() == 2);
	assert(document.Solids[0].Name == "my part" && document.Solids[1].Name.empty());
	assert(FloatEqual(document.Solids[0].Triangles[0].Vertices[1].x, 0.0015f, 1e-7f));
	assert(document.Solids[1].Triangles[0].Normal == glm::vec3(0.0f));
	assert(!document.Warnings.empty());
}
```

`TestStlImportAsciiRefused`: `IsRefused` cho facet 2 đỉnh, facet 4 đỉnh, hết file giữa facet, `vertex a b c`, `solid x\nendsolid x\n`, một đoạn HTML.

Danh sách: `StlImportDetection`, `StlImportAscii`, `StlImportAsciiRefused`.

- [ ] **Step 2:** Build. Expected: lỗi biên dịch vì chưa có `StlReader`.
- [ ] **Step 3:** Hiện thực theo mục "Đọc" của spec. Thứ tự nhận dạng: cỡ đúng `84 + 50n`; bỏ BOM và khoảng trắng, bắt đầu `solid` và có dòng sau mở đầu `facet`/`endsolid`; cỡ lớn hơn `84 + 50n` với `n > 0`; từ chối. So `n` bằng số 64 bit trước khi cấp phát. Số ASCII đọc bằng `std::from_chars`, tự bỏ dấu `+`. Từ khóa không phân biệt hoa thường. File không có tam giác: ném `StlError`.
- [ ] **Step 4:** `test_engine_logic StlImport`. Expected: đạt.
- [ ] **Step 5:** Commit `Feat: Đọc file STL ASCII và binary`.

---

### Task 3: `StlSceneImporter`

**Files:**
- Create: `Domain/Model/Formats/Stl/StlSceneImporter.hpp`, `.cpp`
- Modify: `Domain/Model/Importers/SceneImporterFactory.{hpp,cpp}`, `Domain/Model/Utf8Path.hpp`, `tests/engine_logic/StlImportTests.cpp`, `tests/editor/ModelImportTests.cpp`

**Interfaces:**
- Consumes: `StlReader::Read`, `StlDocument`.
- Produces: `class StlSceneImporter : public ISceneImporter`; `SceneImporterSpec::Stl`; `inline std::string Model::NameToUtf8(std::string_view)` (UTF-8 hợp lệ thì giữ nguyên, không thì đọc theo Latin-1).

- [ ] **Step 1:** Viết test (`ImportStl(bytes, folder, maxEntities)` trong `StlTestFiles.hpp` ghi file tạm rồi gọi importer).

`StlImportScene`:
- một tam giác binary normal `(0,0,0)` → 1 node, 1 mesh, 3 đỉnh, `Indices == {0,1,2}`, normal `(0,0,1)`, không UV, tangent, color; `Material.Shading` là `ImportedPhong`, `BaseColor == (1,1,1,1)`;
- tam giác suy biến normal 0 → `(0,0,1)`;
- một tam giác có NaN và một tốt → 1 tam giác, có cảnh báo; chỉ có NaN → `nullptr`;
- ASCII hai solid `a` và không tên, thêm một solid rỗng → 3 node, tên con `a` và `solid 2`, có cảnh báo;
- cùng file với `maxEntities = 2` → `Flattened`, 1 node, 1 mesh, 2 tam giác;
- tên solid byte `caf\xE9` → `café` (UTF-8); đường dẫn có chữ tiếng Việt mở được.

`StlImportColors`:
- VisCAM: attribute `0x801F` → lam `(0,0,1)`; `0xFC00` → đỏ; tam giác `0x0000` trong cùng mesh → trắng; `BaseColor` trắng;
- Materialise, header `"COLOR=\xFF\x00\x00\xFF"`: tam giác `0x001F` → đỏ (bit 15 = 0 là màu riêng), tam giác `0x8000` → đỏ của header;
- Materialise, mọi tam giác `0x8000` → không vertex color, `BaseColor == (1,0,0,1)`;
- header có `MATERIAL=` → có cảnh báo.

`StlImportOwnHeader`: header `InputProcessor binary STL unit=mm up=Z`, đỉnh `(1000, -3000, 2000)` → `(1, 2, 3)`; cùng đỉnh với header khác → giữ nguyên.

`StlImportMatchesAssimp`: `Spider_binary.stl` đọc bằng `StlSceneImporter` và `AssimpSceneImporter`: cùng số đỉnh, từng vị trí và normal bằng nhau (`Vec3Equal`).

- [ ] **Step 2:** Build. Expected: lỗi biên dịch.
- [ ] **Step 3:** Hiện thực theo mục "Thành `ImportedScene`" và "Màu" của spec. `.stl` trong `SceneImporterFactory` (không phân biệt hoa thường). `StlError` được bắt, log, trả `nullptr`.
- [ ] **Step 4:** `test_engine_logic Stl` và `SceneImport` đạt.
- [ ] **Step 5:** `test_editor ModelImportFormats` fail vì `Spider_binary.stl` còn 1 node. Thêm `TestModelImportFormats_temp_StlSingleSolidIsOneNode` (dòng bảng `{"stl/Spider_binary.stl", 1, 1, 4104, 1368}`), chạy `test_editor _temp_`. Expected: đạt.
- [ ] **Step 6:** Báo người dùng và chờ xác nhận hành vi mới; rồi sửa test gốc, xóa bản `_temp_`, chạy `ctest --preset vcpkg-debug`. Expected: 5/5.
- [ ] **Step 7:** Commit `Feat: Engine tự đọc STL, không qua Assimp`.

---

### Task 4: `StlWriter` và `StlSceneExporter`

**Files:**
- Create: `Domain/Model/Formats/Stl/StlWriter.{hpp,cpp}`, `StlSceneExporter.{hpp,cpp}`, `tests/engine_logic/StlExportTests.cpp`
- Modify: `Domain/Model/ISceneExporter.hpp`, `tests/engine_logic/EngineLogicTests.hpp`, `tests/test_engine_logic.cpp`

**Interfaces:**
- Consumes: `PendingFiles`, `StlTriangle`, `StlReader` (test).
- Produces:

```cpp
// ISceneExporter: những thứ trong scene mà định dạng này không giữ được, mỗi loại một câu.
virtual std::vector<std::string> FindDropped(const ImportedScene& scene) const { return {}; }

class StlWriter { public: static std::vector<std::byte> Write(const std::string& header, std::span<const StlTriangle> triangles); };

enum class StlLengthUnit { Meter, Millimeter };
enum class StlUpAxis { Y, Z };
struct StlExportOptions { StlLengthUnit Unit = StlLengthUnit::Millimeter; StlUpAxis Up = StlUpAxis::Z; };
class StlSceneExporter : public ISceneExporter {
public:
	explicit StlSceneExporter(StlExportOptions options = {});
	bool ExportScene(const ImportedScene& scene, const char* file) override;
	std::vector<std::string> FindDropped(const ImportedScene& scene) const override;
};
```

- [ ] **Step 1:** Viết test. Cảnh dựng trực tiếp bằng `ImportedScene`, một mesh một tam giác `(0,0,0) (1,0,0) (0,1,0)`.

`StlExportUnitsAndAxis`:
- mặc định, node ở `(1,2,3)`: đỉnh đầu trong file là `(1000, -3000, 2000)`, normal `(0,-1,0)`, header `InputProcessor binary STL unit=mm up=Z`, cỡ file `84 + 50`;
- `{Meter, Y}`: đỉnh đầu `(1,2,3)`, normal `(0,0,1)`;
- cả hai đọc lại bằng `StlSceneImporter` → đỉnh `(1,2,3)`, normal `(0,0,1)`.

`StlExportTransforms`:
- node cha dời `(10,0,0)`, con scale 2 → đỉnh ở đúng chỗ;
- scale `(-1,1,1)`: tích có hướng từ thứ tự đỉnh trong file cùng hướng với normal ghi, và là `(0,0,1)` (`{Meter, Y}`);
- cha xoay 45°, scale `(2,1,1)` → đỉnh bằng tích ma trận;
- scale 0 → ghi được, normal `(0,0,0)`;
- node `IsVisible = false` có con: cả hai không được ghi;
- mesh skin, một khớp đã xoay 90° quanh Z, `InverseBindMatrices` đơn vị, trọng số `(1,0,0,0)`, node mesh có transform khác: đỉnh theo khớp.

`StlExportRefused` (ghi lên file đã có nội dung `old`): không mesh; chỉ mesh ẩn; đỉnh vô cực; đích là thư mục → `false`, file còn `old`, thư mục không có `.tmp`.

`StlExportOverwrite`: ghi hai lần → thư mục chỉ có một file.

`StlExportDropped`: cảnh đủ vật liệu đỏ, vertex color, đèn, camera, animation, skin, mesh ẩn, hai mesh → `FindDropped` trả đúng 8 câu; cảnh một mesh mặc định → rỗng.

`StlExportReadByAssimp`: ghi `{Meter, Y}` cảnh hai mesh, đọc bằng `AssimpSceneImporter` → 2 tam giác, vị trí và normal như đã tính.

- [ ] **Step 2:** Build. Expected: lỗi biên dịch.
- [ ] **Step 3:** Hiện thực theo mục "Ghi" của spec.

```cpp
// world[i] = world[cha] * T * R * S (cha luôn đứng trước); hiện = hiện của cha && IsVisible.
// Ma trận của đỉnh: world[node]; mesh có Skin >= 0: tổng trọng số của world[khớp] * InverseBind (bỏ world[node]).
// Sau ma trận: trục Z thì (x, y, z) -> (x, -z, y); mm thì nhân 1000.0 bằng double; rồi mới về float.
// Định thức ma trận của đỉnh đầu tam giác < 0: đổi chỗ đỉnh 2 và 3.
// Normal = normalize(cross(v1 - v0, v2 - v0)), (0,0,0) khi độ dài bằng 0.
```

Câu cảnh báo: `STL holds no materials or textures`, `... vertex colors`, `... lights`, `... cameras`, `... animations`, `a skinned mesh is written in the pose of its joints`, `hidden meshes are not written`, `STL has no scene tree: the meshes are written as one solid without names`. Vật liệu "mặc định" là `ImportedMaterial{}` không texture.

- [ ] **Step 4:** `test_engine_logic Stl` và `GltfExport` đạt.
- [ ] **Step 5:** Commit `Feat: Ghi STL binary cho in 3D và theo engine`.

---

### Task 5: Factory và Editor

**Files:**
- Create: `Domain/Model/Exporters/SceneExporterFactory.{hpp,cpp}`
- Modify: `Editor/Scene/ModelExport.{hpp,cpp}`, `Editor/EditorApplication.{hpp,cpp}`, `Editor/Window/WxEditorWindow.cpp`, `tests/editor/ModelExportTests.cpp`, `CMakeLists.txt`, `msvc/generate.py`

**Interfaces:**
- Consumes: `GltfSceneExporter`, `StlSceneExporter`, `StlExportOptions`, `FindDropped`.
- Produces:

```cpp
enum class SceneExporterSpec { Gltf, Stl };
class SceneExporterFactory {
public:
	static std::optional<SceneExporterSpec> GetSpec(const std::string& file); // .gltf .glb .stl, không phân biệt hoa thường
	static std::unique_ptr<ISceneExporter> Create(SceneExporterSpec spec, const StlExportOptions& stl = {});
};
// Thêm tham số cuối `const Model::StlExportOptions& stl = {}` cho:
// ModelExport::Save, EditorApplication::ExportScene, ExportSelected (và Export nội bộ).
```

- [ ] **Step 1:** Viết test.
- `ModelExportAddExtensionStl`: `AddExtension("D:/scene", ".stl") == "D:/scene.stl"`; `AddExtension("D:/a.STL", ".glb") == "D:/a.STL"`.
- `ModelExportStl`: node con `lamp` (preset Cube) dưới node cha dời `(10,0,-4)`; `Save` chỉ node `lamp` ra `.stl` → `Succeeded`, `MeshCount == 1`; `ModelImport::Load` lại → tâm khung bao ở đúng chỗ trong cảnh; `Warnings` của cảnh có vật liệu preset khác mặc định chứa câu `materials`.
- [ ] **Step 2:** Build. Expected: lỗi biên dịch.
- [ ] **Step 3:** `Save`: spec theo `GetSpec(path)`, `nullopt` thì glTF như cũ; thêm `FindDropped` vào `Warnings` trước khi log. Sửa comment "glTF" của `ModelExport`. `ExportWildcard` thêm `STL for 3D printing, mm, Z up (*.stl)` (chỉ số 2, `{Millimeter, Z}`) và `STL, m, Y up (*.stl)` (chỉ số 3, `{Meter, Y}`); đuôi theo chỉ số `.glb .gltf .stl .stl`.
- [ ] **Step 4:** `ctest --preset vcpkg-debug`. Expected: 5/5.
- [ ] **Step 5:** Commit `Feat: File > Export ghi được STL`.

---

### Task 6: Tài liệu, luật, kiểm bằng mắt

**Files:** `docs/02-KIEN-TRUC-MA-NGUON.md`, `README.md`, `CLAUDE.md`, `claude-changelog.md`

- [ ] **Step 1:** Cập nhật `docs/02` (thư mục mới, luồng ghi) và `README.md` (xuất STL, hai lựa chọn). Commit `Docs: STL importer và exporter`.
- [ ] **Step 2:** `CLAUDE.md` theo mục "Luật cần cập nhật" của spec, cộng `PendingFiles` và `SceneExporterFactory`; ghi `claude-changelog.md`; commit luật riêng, rồi commit điền hash (chỉ thay ở dòng của mục mới).
- [ ] **Step 3:** Người dùng kiểm trong Editor theo mục "Kiểm bằng mắt" của spec, gồm mở file in 3D trong PrusaSlicer hoặc Cura. Chưa làm thì ghi rõ là chưa kiểm.
