# PLY importer và exporter: kế hoạch hiện thực

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Engine tự đọc PLY (ASCII, binary LE/BE) và ghi PLY binary; `.ply` không còn qua Assimp.

**Architecture:** `PlyReader`/`PlyWriter` chỉ biết byte và `PlyDocument`. `PlySceneImporter`/`PlySceneExporter` nối chúng với `ImportedScene`. Phần gộp mesh, đơn vị và trục tách khỏi `StlSceneExporter` để hai exporter dùng chung.

**Tech Stack:** C++20, glm, CMake + vcpkg, không thêm dependency.

**Spec:** `docs/superpowers/specs/2026-12-24-ply-import-export-design.md`

## Global Constraints

- Không thêm dependency. `Domain/` không biết `Editor/`.
- `Domain/`: namespace `Model`, tab, ngoặc K&R; `Editor/`: Allman, `namespace Editor`; test theo tệp lân cận.
- Chuỗi cảnh báo và log bằng tiếng Anh, comment bằng tiếng Việt như tệp lân cận.
- Đơn vị trong engine là mét, Y lên; không đổi cỡ hay trục file PLY của chương trình khác.
- Ghi lỗi thì file cũ còn nguyên. Không bỏ gì khi đọc hoặc ghi mà không cảnh báo (trừ `comment`, `obj_info`).
- Test mới dùng `assert`, thêm vào danh sách cuối tệp; tệp mới thêm hàm vào `EngineLogicTests.hpp` và `main()`.
- Sửa test cũ theo quy tắc `_temp_` của `CLAUDE.md`; không commit test `_temp_`.
- Trước mỗi commit: `clang-format` (tệp mới: cả tệp; tệp cũ: dòng sửa), `pwsh tools/tidy.ps1` 0 lỗi. Commit chứa dòng `Co-Authored-By`. Không push.
- Build trong Developer PowerShell: `cmake --preset vcpkg-debug; cmake --build --preset vcpkg-debug`.
- Thêm tệp hay thư mục: sửa `CMakeLists.txt` và `msvc/generate.py` như nhau, rồi `py msvc/generate.py`.

## Review Focus

1. BOM UTF-8 trước `ply`: đọc được (Task 3).
2. Byte thừa sau element cuối: đọc được, có cảnh báo (Task 3).
3. `face` khai báo trước `vertex`: đọc được, chỉ số vẫn được kiểm (Task 5).
4. Chỉ có `red green`, thiếu `blue`: không lấy màu, có cảnh báo (Task 5).
5. `comment TextureFile` chứa tên không phải UTF-8: không ném lỗi (Task 5).

---

### Task 1: Tách phần dùng chung khỏi STL

**Files:**
- Create: `Domain/Model/Formats/MeshExportOptions.hpp`, `MeshFlattener.{hpp,cpp}`, `AsciiNumber.hpp`, `ReadFileBytes.hpp`
- Modify: `Domain/Model/Formats/Stl/StlSceneExporter.{hpp,cpp}`, `StlReader.cpp`, `StlSceneImporter.cpp`

**Interfaces (Produces):**

```cpp
// MeshExportOptions.hpp
enum class LengthUnit { Meter, Millimeter };
enum class UpAxis { Y, Z };
struct MeshExportOptions { LengthUnit Unit = LengthUnit::Millimeter; UpAxis Up = UpAxis::Z; };
inline glm::vec3 ToFileSpace(const glm::vec3& value, const MeshExportOptions& options);   // mét, Y lên → file
inline glm::vec3 ToEngineSpace(const glm::vec3& value, const MeshExportOptions& options); // chiều ngược

// MeshFlattener.hpp
struct FlatMesh {
	const ImportedNode* Node = nullptr;
	const ImportedMesh* Mesh = nullptr;
	std::vector<glm::vec3> Positions; // một cho mỗi đỉnh, toạ độ cảnh (khớp đã tính nếu có skin)
	std::vector<glm::mat3> Linear;    // phần 3x3 của ma trận mỗi đỉnh
	std::vector<std::array<unsigned int, 3>> Triangles; // đã đảo chiều khi ma trận lật hình
};
std::vector<bool> FindShownNodes(const ImportedScene& scene);
size_t CountShownMeshes(const ImportedScene& scene);
std::vector<FlatMesh> FlattenMeshes(const ImportedScene& scene); // ném FlattenError : std::runtime_error

// AsciiNumber.hpp: nhận "+1", "1,5"; quá lớn → ±inf, quá nhỏ → 0; rỗng khi không phải số
std::optional<double> ParseNumber(std::string_view token);

// ReadFileBytes.hpp
std::vector<std::byte> ReadFileBytes(const std::filesystem::path& path); // ném FileError
```

`FlattenMeshes` chỉ ném khi một **tam giác** dùng chỉ số ngoài khoảng hoặc đỉnh không hữu hạn (đỉnh không dùng tới thì không), và khi không còn tam giác nào; giữ nguyên ba câu lỗi của `StlSceneExporter`.

`StlSceneExporter.hpp` giữ tên cũ bằng `using StlExportOptions = MeshExportOptions; using StlLengthUnit = LengthUnit; using StlUpAxis = UpAxis;`. Đổi tên không đổi hành vi nên test cũ không phải sửa.

- [ ] **Step 1:** Chạy `test_engine_logic Stl` và `test_editor Model`, ghi lại kết quả đạt làm mốc.
- [ ] **Step 2:** Chuyển mã sang tệp mới; `Triangulator` của STL dùng `FlattenMeshes`, `ParseNumber`, `ReadFileBytes` (đổi lỗi thành `StlError` tại chỗ gọi khi cần giữ câu lỗi).
- [ ] **Step 3:** Build, chạy lại hai lệnh ở Step 1. Expected: đạt, không sửa test nào.
- [ ] **Step 4:** Commit `Refactor: Tách phần gộp mesh và đọc số khỏi STL`.

---

### Task 2: Số mesh đã ghi và cảnh báo cho định dạng chỉ giữ hình khối

**Files:**
- Modify: `Editor/Scene/ModelExport.cpp`, `Domain/Model/NodeTreeReader.cpp`, `tests/editor/ModelExportTests.cpp`

**Interfaces (Consumes):** `CountShownMeshes`.

- [ ] **Step 1:** Viết test.

```cpp
static void TestModelExportShapeOnlyReport() {
	// cube hiện, sphere có MeshComponent bị tắt, một animator có clip đổi vị trí và một state thừa
	const ModelExportResult stl = ModelExport::Save((folder / "a.stl").string(), *root, TextureLibrary());
	CHECK(stl.MeshCount == 1);
	CHECK(!HasWarningContaining(stl, "only the clips"));
	CHECK(HasWarningContaining(stl, "its animator is not exported"));
	const ModelExportResult glb = ModelExport::Save((folder / "a.glb").string(), *root, TextureLibrary());
	CHECK(glb.MeshCount == 2);
	CHECK(HasWarningContaining(glb, "only the clips"));
}
```

- [ ] **Step 2:** Chạy `test_editor ModelExportShapeOnlyReport`. Expected: FAIL ở `MeshCount == 1`.
- [ ] **Step 3:** `ModelExport::Save` dùng `CountShownMeshes` khi `!HoldsScene()`. Trong `NodeTreeReader`, khi `SkinExport::Pose`: câu "the state machine…" thành "its animator is not exported"; bỏ hai câu "its clips are exported next to those of another animator…" và "it is transparent, so its alpha cutoff is not exported".
- [ ] **Step 4:** Chạy `test_editor ModelExport`, `test_engine_logic NodeTree`. Expected: đạt.
- [ ] **Step 5:** Commit `Fix: Xuất STL báo đúng số mesh và không nhắc clip đã ghi`.

---

### Task 3: `PlyReader`

**Files:**
- Create: `Domain/Model/Formats/Ply/PlyDocument.hpp`, `PlyError.hpp`, `PlyReader.{hpp,cpp}`
- Create: `tests/engine_logic/PlyTestFiles.hpp`, `tests/engine_logic/PlyImportTests.cpp`
- Modify: `tests/engine_logic/EngineLogicTests.hpp`, `tests/test_engine_logic.cpp`, `CMakeLists.txt`, `msvc/generate.py` (thêm `Domain/Model/Formats/Ply/*.cpp`)

**Interfaces (Produces):**

```cpp
enum class PlyType { Int8, Uint8, Int16, Uint16, Int32, Uint32, Float32, Float64 };
enum class PlyFormat { Ascii, BinaryLittleEndian, BinaryBigEndian };
struct PlyProperty {
	std::string Name;
	PlyType Type = PlyType::Float32;      // kiểu giá trị, hay kiểu mỗi mục của list
	std::optional<PlyType> CountType;     // có: thuộc tính là list
	std::vector<double> Values;           // list: các mục nối tiếp nhau
	std::vector<std::uint32_t> Offsets;   // chỉ list: Count + 1 vị trí trong Values
};
struct PlyElement {
	std::string Name;
	size_t Count = 0;
	std::vector<PlyProperty> Properties;
	const PlyProperty* Find(std::string_view name) const;
};
struct PlyDocument {
	PlyFormat Format = PlyFormat::Ascii;
	std::vector<std::string> Comments; // phần sau "comment "
	std::vector<PlyElement> Elements;
	std::vector<std::string> Warnings;
};
class PlyError : public std::runtime_error;
class PlyReader { public: static PlyDocument Read(std::span<const std::byte> bytes); }; // ném PlyError
```

`PlyTestFiles.hpp` (không dùng `PlyWriter`): `std::string Ply(std::string format, std::string elements, std::string data)` ghép `ply\nformat <format> 1.0\n…end_header\n`; `template <class T> void Append(std::string&, T value, bool isBigEndian)`; `Model::PlyDocument ReadPly(const std::string&)`; `bool IsPlyRefused(const std::string&)`; `bool SameElements(const PlyDocument&, const PlyDocument&)`.

- [ ] **Step 1:** Viết test.

```cpp
static const std::string OneTriangle =
	"element vertex 3\nproperty float x\nproperty float y\nproperty float z\n"
	"element face 1\nproperty list uchar int vertex_indices\n";
static const std::string OneTriangleAscii = "0 0 0\n1 0 0\n0 1 0\n3 0 1 2\n";

static void TestPlyImportEncodings() {
	const auto ascii = ReadPly(Ply("ascii", OneTriangle, OneTriangleAscii));
	assert(ascii.Elements.size() == 2 && ascii.Elements[0].Find("x")->Values[1] == 1.0);
	assert(ascii.Elements[1].Find("vertex_indices")->Offsets == (std::vector<std::uint32_t>{ 0, 3 }));
	for (const bool isBig : { false, true }) {
		const auto binary = ReadPly(Ply(isBig ? "binary_big_endian" : "binary_little_endian", OneTriangle, BinaryTriangle(isBig)));
		assert(SameElements(binary, ascii));
	}
}
static void TestPlyImportHeader() {
	// mọi tên kiểu của hai bộ: element 0 phần tử với 16 thuộc tính; kiểm Type từng cái
	// cùng file với "\r\n" và "\r" thay "\n" (cả ascii lẫn binary): SameElements
	// BOM trước "ply": đọc được
	// byte thừa sau element cuối: đọc được, Warnings không rỗng
	// ascii: dòng trống, "+1", "1,5" đọc được; giá trị thừa cuối dòng và dòng header lạ: cảnh báo
}
static void TestPlyImportRefused() {
	const std::string good = Ply("binary_little_endian", OneTriangle, BinaryTriangle(false));
	for (size_t length = 0; length < good.size(); ++length) assert(IsPlyRefused(good.substr(0, length)));
	assert(IsPlyRefused(Ply("ascii", "element vertex 4000000000\nproperty float x\n", "0\n")));
	assert(IsPlyRefused(Ply("ascii", "element vertex 2\n", "")));                       // không có thuộc tính
	assert(IsPlyRefused(Ply("ascii", "element vertex 1\nproperty half x\n", "0\n")));    // kiểu lạ
	assert(IsPlyRefused(Ply("ascii", "element face 1\nproperty list char int vertex_indices\n", "-1\n")));
	assert(IsPlyRefused(Ply("ascii", "element vertex 1\nproperty float x\nproperty float y\n", "0\n"))); // thiếu giá trị
	assert(IsPlyRefused("plyx\n") && IsPlyRefused("ply\nformat ascii 2.0\nend_header\n"));
}
```

- [ ] **Step 2:** Build. Expected: không biên dịch được (`PlyReader` chưa có).
- [ ] **Step 3:** Hiện thực `PlyReader::Read` theo mục "Đọc" (Header, Dữ liệu) của spec. Trước khi cấp phát: số phần tử × số byte tối thiểu mỗi phần tử (ASCII: 2 byte mỗi thuộc tính) không vượt phần còn lại của file.
- [ ] **Step 4:** Chạy `test_engine_logic PlyImport`. Expected: PASS.
- [ ] **Step 5:** Commit `Feat: Đọc file PLY`.

---

### Task 4: `PolygonTriangulator`

**Files:**
- Create: `Domain/Model/Formats/PolygonTriangulator.{hpp,cpp}`
- Modify: `tests/engine_logic/PlyImportTests.cpp`

**Interfaces (Produces):**

```cpp
// Chia đa giác thành corners.size() - 2 tam giác, chỉ số trong corners, giữ chiều. Dưới 3 đỉnh: rỗng.
std::vector<std::array<std::uint32_t, 3>> TriangulatePolygon(std::span<const glm::vec3> corners);
```

- [ ] **Step 1:** Viết test.

```cpp
static void TestPlyImportPolygons() {
	// Hình mũi tên lõm trong mặt phẳng XY, diện tích 2.
	const std::vector<glm::vec3> arrow{ { 0, 0, 0 }, { 2, 1, 0 }, { 0, 2, 0 }, { 1, 1, 0 } };
	const auto triangles = Model::TriangulatePolygon(arrow);
	float area = 0;
	for (const auto& t : triangles) {
		const glm::vec3 cross = glm::cross(arrow[t[1]] - arrow[t[0]], arrow[t[2]] - arrow[t[0]]);
		assert(cross.z > 0);
		area += cross.z / 2;
	}
	assert(triangles.size() == 2 && std::abs(area - 2.0f) < 1e-5f);
	// thẳng hàng hoặc tự cắt: vẫn 2 tam giác (hình quạt), không lặp vô hạn; 2 đỉnh: rỗng
}
```

- [ ] **Step 2:** Build. Expected: không biên dịch được.
- [ ] **Step 3:** Ear clipping trên mặt phẳng chiếu theo normal Newell; không tìm được tai thì chia quạt phần còn lại.
- [ ] **Step 4:** Chạy `test_engine_logic PlyImportPolygons`. Expected: PASS.
- [ ] **Step 5:** Commit `Feat: Chia đa giác lõm thành tam giác`.

---

### Task 5: `PlySceneImporter` và factory

**Files:**
- Create: `Domain/Model/Formats/Ply/PlySceneImporter.{hpp,cpp}`
- Modify: `Domain/Model/Importers/SceneImporterFactory.{hpp,cpp}`, `tests/engine_logic/PlyImportTests.cpp`, `PlyTestFiles.hpp`

**Interfaces:**
- Consumes: `PlyReader`, `TriangulatePolygon`, `ReadFileBytes`, `ToEngineSpace`, `TexturePathResolver::Resolve`, `CoreEngine::MeshTangentGenerator::Generate`.
- Produces: `class PlySceneImporter : public ISceneImporter { explicit PlySceneImporter(CoreEngine::BaseResourceManager* resources = nullptr); }`; `SceneImporterSpec::Ply`.

`PlyTestFiles.hpp`: `ImportPly(const std::string& bytes, CoreEngine::BaseResourceManager* = nullptr, std::string folder = "ip_ply_import")`, cùng kiểu `ImportStl`.

- [ ] **Step 1:** Viết test, mỗi nhóm một hàm, theo mục "Thành `ImportedScene`" của spec:

```cpp
static void TestPlyImportScene() {
	const auto scene = ImportPly(Ply("ascii", OneTriangle, OneTriangleAscii));
	const Model::ImportedMesh& mesh = scene->Nodes.at(0).Meshes.at(0);
	assert(scene->Nodes.size() == 1 && mesh.Data.Positions.size() == 3 && !mesh.HasVertexColors);
	assert(Vec3Equal(mesh.Data.Normals.at(0), { 0, 0, 1 })); // không có normal: phẳng
	// hai tam giác chung cạnh: có normal → 4 đỉnh; không có → 6 đỉnh
	// normal (0, 0, 0) trong file: tính từ các mặt của đỉnh
	// thiếu z, hoặc 0 đỉnh: nullptr
	// face trước vertex: đọc được; chỉ số 3 khi có 3 đỉnh: nullptr; face không có list chỉ số: nullptr
	// NaN ở một đỉnh: bỏ mặt dùng nó + cảnh báo; không còn mặt: nullptr
	// đám mây điểm: 1 node, 0 mesh, 1 cảnh báo; element edge/material, quality: cảnh báo
}
static void TestPlyImportColors() {
	// uchar 255 → 1; ushort 65535 → 1; float 2.0 → 1; char âm → 0; diffuse_red…; alpha giữ, Alpha vẫn Opaque
	// chỉ red green: !HasVertexColors + cảnh báo
	// màu mặt, đỉnh không màu: đỉnh chung tách ra (6 đỉnh), mỗi tam giác đúng màu
	// màu mặt và màu đỉnh: màu đỉnh thắng + cảnh báo
}
static void TestPlyImportCoordinates() {
	// s t, u v, tx ty, texture_u texture_v cho cùng TextureCoordinates, không lật V; có UV thì có Tangents
	// texcoord theo mặt thắng UV theo đỉnh, đỉnh chung tách; list 4 số cho mặt 3 đỉnh: bỏ + cảnh báo
}
static void TestPlyImportStrips() {
	// tristrips "7 0 1 2 3 -1 4 5 6": 3 tam giác, chiều cùng phía; chỉ số lặp: tam giác suy biến bị bỏ
}
static void TestPlyImportTextureFile() {
	// ConfiguredResources: BaseColorTexture khác nullptr, Textures.size() == 1, color space Linear
	// ảnh không có: cảnh báo; hai dòng TextureFile: dùng dòng đầu + cảnh báo; tên có byte 0xE9: không ném
}
static void TestPlyImportOwnHeader() {
	// "comment InputProcessor binary PLY unit=mm up=Z", đỉnh (1000, -3000, 2000) → (1, 2, 3)
	// comment của chương trình khác: không đổi
}
static void TestPlyImportFactory() {
	// GetSpec("a.ply"), "a.PLY" == Ply; Create(Ply) là PlySceneImporter
	// đường dẫn "mô hình/model.ply" đọc được
	// cube_uv.ply: cùng bounding box, cùng tập (vị trí, normal, UV) theo tam giác như AssimpSceneImporter
}
```

- [ ] **Step 2:** Build. Expected: không biên dịch được.
- [ ] **Step 3:** Hiện thực importer; thêm `.ply` vào factory.
- [ ] **Step 4:** Chạy `test_engine_logic PlyImport`, `test_engine_logic SceneImport`, `test_editor ModelImport`. Expected: PASS (`cube_uv.ply` vẫn 1 node, 1 mesh, 24 đỉnh, 12 tam giác).
- [ ] **Step 5:** Commit `Feat: Engine tự đọc PLY`.

---

### Task 6: `PlyWriter` và `PlySceneExporter`

**Files:**
- Create: `Domain/Model/Formats/Ply/PlyWriter.{hpp,cpp}`, `PlySceneExporter.{hpp,cpp}`, `tests/engine_logic/PlyExportTests.cpp`
- Modify: `tests/engine_logic/EngineLogicTests.hpp`, `tests/test_engine_logic.cpp`

**Interfaces:**
- Consumes: `PlyDocument`, `FlattenMeshes`, `FindShownNodes`, `ToFileSpace`, `MeshExportOptions`, `PendingFiles`.
- Produces: `class PlyWriter { static std::vector<std::byte> Write(const PlyDocument&); }` (binary little-endian, bỏ qua `Format`); `class PlySceneExporter : public ISceneExporter { explicit PlySceneExporter(MeshExportOptions = {}); }` với `HoldsScene() == false`.

- [ ] **Step 1:** Viết test.

```cpp
static void TestPlyExportRoundTrip() {
	Model::ImportedScene scene = Triangle(); // có normal, UV, vertex color
	scene.Nodes[0].Position = { 1, 2, 3 };
	for (const Model::MeshExportOptions options : { Model::MeshExportOptions{}, MetersYUp }) {
		const std::string bytes = ExportPly(scene, options);
		assert(bytes.find("format binary_little_endian 1.0") != std::string::npos);
		const auto read = ImportPly(bytes);
		// vị trí đã dời, normal, UV, màu (sai số 1/255), thứ tự đỉnh: giống scene
	}
}
static void TestPlyExportColumns() {
	// mesh có và không có UV: s t có, mesh thiếu ghi 0 0
	// một mesh thiếu normal: không có cột nx + cảnh báo
	// BaseColor trắng, không vertex color: không có cột red
	// Phong (0.5, 0.5, 0.5) → 128; PBR 0.5 tuyến tính → 186; BaseColor × màu đỉnh
}
static void TestPlyExportTransforms() {
	// node cha dời và quay; scale âm (chiều vẫn hướng ra); shear; scale 0 (normal 0, không NaN)
	// node ẩn không ghi; mesh skin theo tư thế khớp
}
static void TestPlyExportRefused() {
	// không có mesh đang hiện; đích là thư mục; tọa độ vô cực: false, file cũ nguyên, không còn file tạm
}
static void TestPlyExportDropped() {
	// cảnh đủ thứ: đúng một câu cho mỗi loại trong mục "Ghi" của spec; tam giác mặc định: rỗng
}
static void TestPlyExportOtherReaders() {
	// đường dẫn tiếng Việt; AssimpSceneImporter đọc lại được, cùng số tam giác
}
```

- [ ] **Step 2:** Build. Expected: không biên dịch được.
- [ ] **Step 3:** Hiện thực theo mục "Ghi" của spec. Câu cảnh báo bắt đầu bằng "PLY ".
- [ ] **Step 4:** Chạy `test_engine_logic Ply`. Expected: PASS.
- [ ] **Step 5:** Commit `Feat: Ghi file PLY`.

---

### Task 7: Factory xuất và Editor

**Files:**
- Modify: `Domain/Model/Exporters/SceneExporterFactory.{hpp,cpp}`, `Editor/Scene/ModelExport.{hpp,cpp}`, `Editor/EditorApplication.{hpp,cpp}`, `Editor/Window/WxEditorWindow.cpp`, `tests/editor/ModelExportTests.cpp`

**Interfaces (Produces):** `SceneExporterSpec::Ply`; `Create(SceneExporterSpec spec, const MeshExportOptions& mesh = {})`; `ModelExport::Save`, `EditorApplication::ExportScene/ExportSelected` nhận `const Model::MeshExportOptions&`.

- [ ] **Step 1:** Viết test.

```cpp
static void TestModelExportPly() {
	CHECK(ModelExport::AddExtension("a.ply", ".glb") == "a.ply");
	for (const Model::MeshExportOptions options : { Model::MeshExportOptions{}, MetersYUp }) {
		// cube preset đặt ở (0, 2, 0): Save .ply, ModelImport::Load lại → cùng bounds, cùng 12 tam giác
	}
}
```

- [ ] **Step 2:** Chạy `test_editor ModelExportPly`. Expected: FAIL ở `AddExtension`.
- [ ] **Step 3:** Thêm spec vào factory. Trong `WxEditorWindow`: `ExportWildcard` thêm `PLY, m, Y up (*.ply)|*.ply|PLY, mm, Z up (*.ply)|*.ply`; `extensions` thêm `".ply", ".ply"`; bộ lọc thứ 4 và 5 (chỉ số 3, 4) dùng m, Y up.
- [ ] **Step 4:** Chạy `ctest --preset vcpkg-debug`. Expected: 5/5 đạt.
- [ ] **Step 5:** Commit `Feat: Xuất PLY từ Editor`.

---

### Task 8: Tài liệu, luật, kiểm bằng mắt

**Files:** `docs/02-KIEN-TRUC-MA-NGUON.md`, `README.md`, `CLAUDE.md`, `claude-changelog.md`

- [ ] **Step 1:** docs/02 và README: PLY đọc, ghi, tổ chức tệp. Commit `Docs: PLY trong tài liệu`.
- [ ] **Step 2:** Luật theo mục "Luật cần cập nhật" của spec, cộng đoạn Editor của `CLAUDE.md` ("glTF or STL" thành "glTF, STL or PLY"). Commit `Docs: Luật cho PLY` (chỉ `CLAUDE.md` + `claude-changelog.md`), rồi commit điền hash.
- [ ] **Step 3:** Kiểm bằng mắt trong Editor: xuất cube, sphere có màu ở cả hai bộ lọc, mở lại, so hình và cỡ. Mở trong MeshLab hoặc Blender nếu máy có; chưa làm thì báo rõ.
