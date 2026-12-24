# Bộ đọc Assimp theo kịp bộ đọc glTF: kế hoạch triển khai

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** File model không phải glTF mở trong Editor có camera, animation, skin, emissive và vật liệu PBR như file glTF.

**Architecture:** `AssimpSceneImporter` giữ việc đọc file, cây node và mesh; mỗi phần mới là một lớp đọc riêng trong cùng thư mục,
ghi vào `ImportedScene` sẵn có. `ModelNodeBuilder` không đổi trừ emissive của Phong. E1 thêm emissive cho Phong từ `Core/`
tới Editor và glTF export.

**Tech Stack:** C++20, Assimp (vcpkg 6.0.6), stb, OpenGL 4.1, wxWidgets.

**Spec:** `docs/superpowers/specs/2026-12-24-assimp-parity-design.md`

## Global Constraints

- Không thêm thư viện. Tầng `Core/` ← `Domain/` ← `Editor/`; `Domain/` dùng tab và ngoặc K&R, `Core/`/`Editor/` Allman 4 dấu cách.
- Mọi thứ bị bỏ qua có dòng trong `ImportedScene::Warnings` (qua `Warn`).
- Sửa hành vi của test đã có: viết bản `_temp_` trước (quy tắc trong `CLAUDE.md`), sửa bản gốc và xóa `_temp_` trước khi commit.
- Phong có emissive đen phải cho hình y như trước.
- Không push. Mỗi task một commit, kết thúc bằng `Co-Authored-By: Claude Sonnet 5.6 <noreply@anthropic.com>`.
- Trước mỗi commit: clang-format (tệp mới: cả tệp; tệp cũ: chỉ dòng đã sửa) và `pwsh tools/tidy.ps1`.
- Đổi luật trong `CLAUDE.md` là commit riêng ở Task 8.

**Lệnh build và test** (dùng cho mọi task):

```powershell
& "D:\Visual Studio\18\Community\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
cmake -S . -B build/vcpkg-debug
cmake --build build/vcpkg-debug
build/vcpkg-debug/test_engine_logic SceneImport
ctest --test-dir build/vcpkg-debug --output-on-failure
```

Trước Task 1: build và chạy `ctest` một lần, ghi lại test nào đã lỗi sẵn.

Thêm tệp `.cpp` thì chạy `py msvc/generate.py` và commit các tệp trong `msvc/` cùng task.

## Review Focus

1. File FBX thật đơn vị cm có skin (`Wolf_One`): ma trận bind không được scale theo thì nhân vật nổ tung. Task 3.
2. DAE có hai node trùng tên: animation và bone trỏ theo tên, phải lấy node đầu và cảnh báo, không im lặng. Task 2.
3. Mở FBX/DAE có skin và animation rồi Export glTF: export phải thành công. Task 3.
4. Map metallic/roughness nhúng trong file (không có đường dẫn): vẫn ghép và export được. Task 7.
5. FBX Phong cũ có map ở `ReflectionFactor`: không được thành kim loại. Task 7.

---

### Task 1: Camera

**Files:**
- Create: `Domain/Model/Importers/AssimpModelImporter/AssimpCommon.hpp`, `AssimpCameraReader.hpp`, `AssimpCameraReader.cpp`
- Modify: `.../AssimpSceneImporter.cpp` (`ImportScene`, `ReportSkippedParts`), `.../AssimpSceneImporter.hpp` (comment đầu lớp)
- Test: `tests/engine_logic/AssimpCameraTests.cpp` (mới, `GetAssimpCameraTests()`), `EngineLogicTests.hpp`, `tests/test_engine_logic.cpp`

**Interfaces:**
- Produces, `AssimpCommon.hpp`, namespace `Model`:
  - `using NodeIndices = std::unordered_map<std::string, int>;`
  - `NodeIndices IndexNodes(const aiNode& root, ImportedScene& result);` — số thứ tự duyệt trước, trùng với thứ tự `ProcessNode`
    thêm node; tên trùng giữ node đầu.
  - `bool IsFbx(const aiScene& scene);` — thay phần đọc metadata trong `ConeAngleToHalfAngle`.
- Produces: `class AssimpCameraReader { public: static void Read(const aiScene& scene, const NodeIndices& nodes, ImportedScene& result); };`

- [ ] **Step 1: Viết test**

`SceneImportCameraCollada` (file thật): ghi `cam.dae`:

```xml
<?xml version="1.0" encoding="utf-8"?>
<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">
<asset><unit meter="1"/><up_axis>Y_UP</up_axis></asset>
<library_cameras><camera id="cam" name="cam"><optics><technique_common><perspective>
<xfov>90</xfov><aspect_ratio>2</aspect_ratio><znear>0.5</znear><zfar>50</zfar>
</perspective></technique_common></optics></camera></library_cameras>
<library_geometries><geometry id="g"><mesh>
<source id="p"><float_array id="pa" count="9">0 0 0 1 0 0 0 1 0</float_array><technique_common>
<accessor source="#pa" count="3" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<vertices id="v"><input semantic="POSITION" source="#p"/></vertices>
<triangles count="1"><input semantic="VERTEX" source="#v" offset="0"/><p>0 1 2</p></triangles>
</mesh></geometry></library_geometries>
<library_visual_scenes><visual_scene id="s">
<node id="eye" name="eye"><translate>0 0 5</translate><instance_camera url="#cam"/></node>
<node id="tri" name="tri"><instance_geometry url="#g"/></node>
</visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#s"/></scene>
</COLLADA>
```

```cpp
const auto& eye = Find(*scene, "eye"); // helper trong tệp test: node theo tên
assert(eye.Camera && FloatEqual(eye.Camera->FovY, 0.92730f, 1e-3f));
assert(FloatEqual(eye.Camera->NearClip, 0.5f) && FloatEqual(eye.Camera->FarClip, 50.0f));
assert(!eye.Camera->HasFixedAspectRatio && !HasWarning(*scene, "camera"));
```

`SceneImportCameraFbx` (file thật, ASCII): ghi `cam.fbx`:

```
; FBX 7.4.0 project file
FBXHeaderExtension:  { FBXVersion: 7400 }
GlobalSettings:  { Properties70:  { P: "UnitScaleFactor", "double", "Number", "",1 } }
Objects:  {
	NodeAttribute: 100, "NodeAttribute::eye", "Camera" {
		Properties70:  {
			P: "FieldOfView", "FieldOfView", "", "A",90
			P: "AspectWidth", "double", "Number", "",200
			P: "AspectHeight", "double", "Number", "",100
			P: "NearPlane", "double", "Number", "",50
			P: "FarPlane", "double", "Number", "",5000
		}
		TypeFlags: "Camera"
	}
	Model: 200, "Model::eye", "Camera" { Properties70:  { P: "Lcl Translation", "Lcl Translation", "", "A",0,0,500 } }
	Geometry: 300, "Geometry::tri", "Mesh" {
		Vertices: *9 { a: 0,0,0,100,0,0,0,100,0 }
		PolygonVertexIndex: *3 { a: 0,1,-3 }
	}
	Model: 400, "Model::tri", "Mesh" { }
}
Connections:  { C: "OO",200,0
	C: "OO",100,200
	C: "OO",400,0
	C: "OO",300,400 }
```

```cpp
const int eye = IndexOf(*scene, "eye");
assert(!scene->Nodes[eye].Camera);
const auto child = std::ranges::find_if(scene->Nodes, [&](const ImportedNode& n) { return n.Parent == eye && n.Camera; });
assert(child != scene->Nodes.end());
assert(Vec3Equal(child->Rotation * glm::vec3(0, 0, -1), {1, 0, 0}));
assert(FloatEqual(child->Camera->FovY, 0.92730f, 1e-3f));
assert(FloatEqual(child->Camera->NearClip, 0.5f) && FloatEqual(child->Camera->FarClip, 50.0f));
assert(Vec3Equal(scene->Nodes[eye].Position, {0, 0, 5}));
```

`SceneImportCameraCases` (dựng `aiScene` trong test, gọi thẳng `AssimpCameraReader::Read`):

| Camera đưa vào | Kết quả |
|---|---|
| không FBX, `mHorizontalFOV = π/2`, `mAspect = 0` | `FovY = 2·atan(1 / (16/9))`, `AspectRatio == 0` |
| `mClipPlaneFar <= mClipPlaneNear` | không có camera, cảnh báo chứa `view that can't be drawn` |
| `mHorizontalFOV = 0.01` | như trên |
| tên không khớp node nào | cảnh báo chứa `is not on any node` |
| hai camera cùng node, cả hai nhìn −Z | giữ camera đầu, cảnh báo chứa `more than one camera` |

`SceneImportCameraFlattened`: `ImportScene(cam.dae, 1)` → `Flattened`, cảnh báo chứa `1 camera(s) are not read`.

3DS đi cùng nhánh "không FBX" (góc Assimp đưa ra là cả góc). Repo không có file 3DS nào có camera, nên phần này chỉ được kiểm
qua trường hợp `aiScene` ở bảng trên.

- [ ] **Step 2: Chạy, thấy lỗi** — `build/vcpkg-debug/test_engine_logic SceneImportCamera` (không biên dịch được: chưa có lớp).

- [ ] **Step 3: Hiện thực**

- Góc: `half = IsFbx ? fov : fov / 2`; `FovY = 2·atan(tan(half) / (mAspect > 0 ? mAspect : 16/9))`; `FovY < glm::radians(1)` là không
  hợp lệ; còn lại dùng `ImportedCamera::IsValid()`.
- Hướng: `quatLookAt(normalize(mLookAt), normalize(mUp))`. Xoay khác đơn vị hoặc `mPosition` khác 0 → thêm `ImportedNode` con
  cuối `result.Nodes`, tên bằng tên camera.
- FBX: nhân near/far với `UnitScaleFactor / 100` (metadata kiểu `float`).
- `ImportScene`: cộng `scene->mNumCameras` vào `entityCount`; bỏ dòng cảnh báo camera trong `ReportSkippedParts`; khi
  Flattened cảnh báo `{} camera(s) are not read, because the nodes are merged into one`, không gọi reader.

- [ ] **Step 4: Chạy lại, PASS**; chạy cả `test_engine_logic`.
- [ ] **Step 5: Commit** `Feat: Đọc camera của file model qua Assimp`

### Task 2: Animation

**Files:**
- Create: `.../AssimpAnimationReader.hpp/.cpp`
- Modify: `.../AssimpSceneImporter.cpp`, `.../AssimpCommon.hpp` (`IndexNodes` cảnh báo tên trùng khi file có animation hoặc bone)
- Test: `tests/engine_logic/AssimpAnimationTests.cpp` (mới, `GetAssimpAnimationTests()`)

**Interfaces:**
- Consumes: `NodeIndices`, `IndexNodes`.
- Produces: `class AssimpAnimationReader { public: static void Read(const aiScene& scene, const NodeIndices& nodes, ImportedScene& result); };`

- [ ] **Step 1: Viết test**

`SceneImportAnimationCollada`: `cam.dae` của Task 1, bỏ camera, thêm node `<node id="arm" name="arm"><translate sid="location">0 0 0</translate></node>` và:

```xml
<library_animations><animation id="a" name="wave">
<source id="in"><float_array id="ina" count="2">0 1</float_array><technique_common><accessor source="#ina" count="2"><param name="TIME" type="float"/></accessor></technique_common></source>
<source id="out"><float_array id="outa" count="6">0 0 0 0 2 0</float_array><technique_common><accessor source="#outa" count="2" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<source id="ip"><Name_array id="ipa" count="2">LINEAR LINEAR</Name_array><technique_common><accessor source="#ipa" count="2"><param name="INTERPOLATION" type="name"/></accessor></technique_common></source>
<sampler id="sm"><input semantic="INPUT" source="#in"/><input semantic="OUTPUT" source="#out"/><input semantic="INTERPOLATION" source="#ip"/></sampler>
<channel source="#sm" target="arm/location"/>
</animation></library_animations>
```

```cpp
assert(scene->Animations.size() == 1 && scene->Animations[0].Wrap == AnimationWrap::Loop);
const auto& position = Channel(scene->Animations[0], IndexOf(*scene, "arm"), AnimatedProperty::Position); // helper của test
assert(position.Times.size() == 2 && FloatEqual(position.Times[1], 1.0f));
assert(Vec3Equal(glm::vec3(position.Values[1]), {0, 2, 0}));
```

`SceneImportAnimationKeys` (`aiScene` dựng trong test):

| Đưa vào | Kết quả |
|---|---|
| `mTicksPerSecond = 30`, key tick 0, 15 | thời gian 0, 0.5 |
| `mTicksPerSecond = 0`, key tick 25 | 1.0 |
| tick −20, −10, 10 (tps 10) | thời gian 0 (giá trị của −10), 1.0 |
| hai key tick 5 | một key, giá trị của key sau |
| `aiAnimInterpolation_Step` | `AnimationInterpolation::Step` |
| quaternion (w 2, 0, 0, 0) | `Values` = (0, 0, 0, 1) |
| giá trị NaN | clip không được thêm, cảnh báo chứa `is not read` |
| channel trỏ tên lạ | cảnh báo chứa `moves a node that is not in the scene` |
| hai channel cùng node | giữ cái đầu, cảnh báo chứa `twice` |
| chỉ `mMorphMeshChannels` | không có clip, cảnh báo chứa `morph targets` |
| hai `aiAnimation` tên rỗng | tên `animations[0]`, `animations[1]` |

`SceneImportAnimationBuild`: dựng file DAE trên qua `ModelNodeBuilder`, `PoseModel(*model, "wave", 1.0f)`, node `arm` ở (0, 2, 0);
animator có `GetPlayOnStart() == false`.

`SceneImportAnimationDuplicateNames`: hai node DAE cùng `name="arm"` → channel trỏ node đầu, cảnh báo chứa `two nodes are named`.

`SceneImportAnimationFlattened`: `maxEntities = 1` → cảnh báo `1 animation(s) are not read`.

- [ ] **Step 2: Chạy, thấy lỗi.**
- [ ] **Step 3: Hiện thực** theo bảng. Mỗi `aiNodeAnim` cho tối đa ba `ImportedAnimationChannel`, mảng key rỗng thì bỏ.
  `Read` đặt trước khi trả `mResult`; bỏ cảnh báo `animation(s) are not read` cũ.
- [ ] **Step 4: PASS.** Mở thử `Wolf_One_fbx7.4_binary.fbx` trong một assert của test: `!scene->Animations.empty()`.
- [ ] **Step 5: Commit** `Feat: Đọc animation của file model qua Assimp`

### Task 3: Skin

**Files:**
- Create: `.../AssimpSkinReader.hpp/.cpp`
- Modify: `.../AssimpSceneImporter.cpp/.hpp` (`ProcessNode`, `ProcessMesh`)
- Test: `tests/engine_logic/AssimpSkinTests.cpp` (mới, `GetAssimpSkinTests()`)

**Interfaces:**
- Consumes: `NodeIndices`.
- Produces:

```cpp
class AssimpSkinReader {
public:
	AssimpSkinReader(const NodeIndices& nodes, ImportedScene& result);
	// Số trong result.Skins, -1 khi mesh không có bone hoặc skin không dùng được. joints/weights: một phần tử mỗi đỉnh của mesh.
	int Read(const aiMesh& mesh, std::vector<glm::vec4>& joints, std::vector<glm::vec4>& weights);
};
```

- `ProcessMesh` nhận thêm `AssimpSkinReader* skins` (nullptr khi Flattened).

- [ ] **Step 1: Viết test**

`SceneImportSkinWeights` (`aiMesh` dựng trong test, 3 đỉnh, 5 node khớp):

```cpp
// đỉnh 0: trọng số 0.4, 0.3, 0.15, 0.1, 0.05; đỉnh 1: không có; đỉnh 2: -1 và 0.5
assert(reader.Read(mesh, joints, weights) == 0);
assert(FloatEqual(weights[0].x + weights[0].y + weights[0].z + weights[0].w, 1.0f));
assert(FloatEqual(weights[0].x, 0.4f / 0.95f));
assert(joints[1] == glm::vec4(0) && weights[1] == glm::vec4(1, 0, 0, 0));
assert(FloatEqual(weights[2].x, 1.0f));
assert(HasWarning(result, "more than 4") && HasWarning(result, "no skin weight") && HasWarning(result, "negative"));
```

`SceneImportSkinRefused`: 257 bone → −1, `limit 256`; bone tên lạ → −1, `is not a node`; `mOffsetMatrix.d1 = 1` → −1,
`fourth row`; NaN trong ma trận → −1.

`SceneImportSkinShared`: hai mesh cùng danh sách bone và ma trận → cùng số, `result.Skins.size() == 1`; khác ma trận → 2.

`SceneImportSkinWolf` (file thật):

```cpp
assert(!scene->Skins.empty());
for (mesh có Skin >= 0) {
	assert(mesh.Data.JointIndices.size() == mesh.Data.GetVertexCount()); // kể cả đỉnh do MeshTangentGenerator nhân đôi
	// mỗi đỉnh: tổng trọng số 1, chỉ số khớp < số khớp của skin
}
// Tư thế bind: vị trí da = Σ w · world(khớp) · InverseBind · v. Mọi khớp nằm trong hộp bao của da nới 50%,
// và đường chéo hộp trong khoảng [0.05, 50] m.
assert(!HasWarning(*scene, "skin"));
```

`SceneImportSkinExport` (Review Focus 3): import `Wolf_One` với `ExportResources`, `ModelNodeBuilder`, rồi `NodeTreeReader` +
`GltfSceneExporter` như các test `GltfExport*`; export thành công, file mở lại có `Skins` và `Animations`.

`SceneImportSkinFlattened`: `ImportScene(Wolf, 1)` → `Skins` rỗng, cảnh báo chứa `skin(s) are not read`.

- [ ] **Step 2: Chạy, thấy lỗi.**
- [ ] **Step 3: Hiện thực**

- Gom ảnh hưởng theo đỉnh nguồn, giữ 4 lớn nhất, chuẩn hóa. Không bật `aiProcess_LimitBoneWeights`.
- `ProcessMesh` chép joint/weight theo `newIndices` cùng vòng lặp chép đỉnh, trước `MeshTangentGenerator::Generate`
  (generator đã tự chép joint khi tách đỉnh).
- Đặt `result.Skin`; bỏ cảnh báo `the skin of {} mesh(es) is not read` cũ.

- [ ] **Step 4: PASS**, chạy cả `ctest`.
- [ ] **Step 5: Commit** `Feat: Đọc skin của file model qua Assimp`

### Task 4: Tách phần vật liệu (không đổi hành vi)

**Files:**
- Create: `.../AssimpMaterialReader.hpp/.cpp`
- Modify: `.../AssimpSceneImporter.cpp/.hpp`, `.../AssimpCommon.hpp` (`unsigned int GetCoordinateSet(const aiMesh* mesh);`)

**Interfaces:**
- Produces:

```cpp
class AssimpMaterialReader {
public:
	AssimpMaterialReader(CoreEngine::BaseResourceManager* resources, const aiScene& scene, std::string directory, ImportedScene& result);
	ImportedMaterial Read(const aiMesh& mesh);
private:
	CoreEngine::ITexture* LoadTexture(const aiMesh& mesh, aiTextureType type, CoreEngine::TextureColorSpace colorSpace);
};
```

- [ ] **Step 1:** Chuyển `ProcessMaterial`, `LoadTexture`, `RecordTexture`, `ReportSkippedMaps`, `ReadHighlight`,
  `EmbeddedTextureSource`, `ToWrapMethod`, `IsIdentity` sang lớp mới. `mEmbeddedTextures` có khóa
  `(aiTexture*, TextureConfiguration, TextureColorSpace)`.
- [ ] **Step 2:** `build/vcpkg-debug/test_engine_logic SceneImport` PASS, không sửa test nào.
- [ ] **Step 3: Commit** `Refactor: Tách phần đọc vật liệu khỏi AssimpSceneImporter`

### Task 5: Emissive của Phong trong engine và Editor

**Files:**
- Modify: `Core/Systems/Renderer/Material/PhongMaterialData.hpp/.cpp`, `PhongShaderUniforms.hpp`,
  `Core/Systems/Renderer/Opengl/OpenglDefaultShaders.hpp`, `Core/Systems/Animation/Property/BuiltInAnimatableProperties.cpp`,
  `Editor/Inspectors/MaterialInspector.cpp`
- Test: `tests/animation/AnimatablePropertyTests.cpp`, `tests/editor/ComponentRecordersTests.cpp`,
  `tests/wx_integration/PbrMaterialApplication.hpp`

**Interfaces:**
- Produces: `PhongMaterialData::Emissive` (`ColorRGBA`, mặc định `(0, 0, 0)`, mã hóa gamma),
  `PhongMaterialData::EmissiveTexture` (`ITexture*`); uniform `uMaterial.Emissive`, `uMaterial.HasEmissiveTexture`,
  `uMaterial.EmissiveTexture`; property `Material.Emissive` dùng cho cả Phong và PBR.

- [ ] **Step 1: Viết test**
  - `AnimatablePropertyOfOtherMaterial_temp_EmissiveOnBothKinds`: trên Phong, `Material.Emissive` `isAvailable`, ba property PBR
    còn lại thì không; `Set` ghi vào `PhongMaterialData::Emissive`.
  - `ComponentRecordersRoundTrip_temp_PhongEmissive`: bản chép của bảng Phong thêm
    `phong([&](PhongMaterialData& data) { data.Emissive = color; })` và `data.EmissiveTexture = GetPlaceholder<ITexture>()`.
  - `PbrMaterialApplication::CheckPhongEmissive()` (mới, gọi cạnh `CheckByHand`): Phong `Diffuse` đen, `Specular` đen,
    `Emissive (0.5, 0.25, 0)`, sun 1 lx → `Check("phong emissive", RenderAndRead(), {128, 64, 0})`; đặt `Emissive` đen → `{0, 0, 0}`;
    mesh không normal với `Emissive (0.5, 0, 0)` → `{128, 0, 0}`.
- [ ] **Step 2: Chạy, thấy lỗi.**
- [ ] **Step 3: Hiện thực**
  - Shader: `vec3 emissive = uMaterial.Emissive.rgb` (nhân texture nếu có). Mesh không normal: `baseColor.rgb + emissive`.
    Mesh thường: `color += emissive` trước `ToDisplay`.
  - `ApplyOwnMaterial` gửi ba uniform, texture qua `SetOptionalTexture`.
  - Property: một hàm đăng ký riêng, đọc/ghi trên Phong hoặc PBR.
  - Inspector Phong: `AddColour("Emissive")`, `AddFile("Emissive Texture")`; `ApplyPhong` xử lý cả hai, không đổi gamma.
- [ ] **Step 4: PASS** (`ctest`, gồm `wx_integration`); sửa hai test gốc, xóa `_temp_`, chạy lại.
- [ ] **Step 5: Commit** `Feat: Vật liệu Phong có màu và map emissive`

### Task 6: Emissive qua nhập, dựng cảnh và glTF

**Files:**
- Modify: `Domain/Model/ImportedScene.hpp`, `ModelNodeBuilder.cpp` (`CreatePhong`), `NodeTreeReader.cpp` (`ReadPhong`),
  `Gltf/GltfDocument.hpp`, `Gltf/GltfReader.cpp`, `Gltf/GltfWriter.cpp`, `Gltf/GltfSceneImporter.cpp` (`ReadPhong`),
  `Gltf/GltfSceneExporter.cpp` (`AddPhong`), `.../AssimpMaterialReader.cpp`
- Test: `tests/engine_logic/GltfExportTests.cpp`, `GltfMaterialTests.cpp`, `SceneImportMaterialTests.cpp`

**Interfaces:**
- Produces: `ImportedPhong::Emissive` (`glm::vec3{0}`, gamma), `ImportedPhong::EmissiveTexture`;
  `GltfPhongExtras::Emissive` (`glm::vec3{0}`), `GltfPhongExtras::EmissiveTexture`; khóa extras `emissive`, `emissiveTexture`.

- [ ] **Step 1: Viết test**
  - `SceneImportEmissiveColor_temp_EmissiveIsRead`: cùng file `lamps.obj`; `scene->Warnings.empty()`; `bulb` có
    `Emissive (1, 0.5, 0)`; `wall` đen; `screen` có `EmissiveTexture` và `Emissive (1, 1, 1)`.
  - `SceneImportSkippedMaps_temp_EmissiveMapIsRead`: `Warnings.size() == 2`, `lamp` có `EmissiveTexture` và `Emissive (1, 1, 1)`
    (file không có `Ke`: màu đen + có map → trắng).
  - `GltfExportPhongEmissive`: Phong `Emissive (2, 0.5, 0)` + texture → export → `emissiveFactor` = `(1, pow(0.25, 2.2), 0)` sau khi
    chia, `emissiveStrength` = `pow(2, 2.2)`; mở lại được Phong, `Emissive (2, 0.5, 0)` đúng từng số (từ extras).
  - `GltfMaterialGlossEmissive`: file chỉ có specular-glossiness, `emissiveFactor [0.25, 0, 0]` → Phong `Emissive.r = pow(0.25, 1/2.2)`.
- [ ] **Step 2: Chạy, thấy lỗi.**
- [ ] **Step 3: Hiện thực**
  - Xuất: tuyến tính = `pow(max(c, 0), 2.2)`; chia phần lớn hơn 1 sang `EmissiveStrength` như `AddMetallicRoughness`.
  - `GltfWriter`: ghi hai khóa trong khối extras, tính `KHR_texture_transform` cho texture mới. `GltfReader`: đọc, thiếu thì đen.
  - Assimp: `COLOR_EMISSIVE × EMISSIVE_INTENSITY`; texture `EMISSIVE` rồi `EMISSION_COLOR`, `Linear` cho Phong; màu đen + map → trắng.
    Bỏ hai cảnh báo emissive cũ.
- [ ] **Step 4: PASS**; sửa test gốc, xóa `_temp_`; chạy cả `ctest`.
- [ ] **Step 5: Commit** `Feat: Đọc và xuất emissive của vật liệu Phong`

### Task 7: Vật liệu PBR

**Files:**
- Create: `.../MetallicRoughnessPacker.hpp/.cpp`
- Modify: `.../AssimpMaterialReader.hpp/.cpp`
- Test: `tests/engine_logic/AssimpPbrTests.cpp` (mới, `GetAssimpPbrTests()`)

**Interfaces:**
- Consumes: `AssimpMaterialReader`, `IsFbx`.
- Produces:

```cpp
// Trong AssimpMaterialReader.hpp.
bool IsMetallicRoughness(const aiMaterial& material, bool isFbx);
// PNG RGB: R = 255, G = roughness, B = metallic. nullptr cho một đầu vào: kênh đó là 255. Trả nullptr khi một ảnh đưa vào
// không giải mã được.
struct MetallicRoughnessPacker {
	static std::shared_ptr<const std::vector<unsigned char>> Pack(
		const std::vector<unsigned char>* metallic, const std::vector<unsigned char>* roughness);
};
```

- [ ] **Step 1: Viết test**

`SceneImportPbrDetection` (`aiMaterial::AddProperty`):

| Thuộc tính | `isFbx` | Kết quả |
|---|---|---|
| metallic factor 0 | false | true |
| chỉ roughness factor | true và false | false |
| map `METALNESS` | false | true |
| map `DIFFUSE_ROUGHNESS` | false | true |
| map `METALNESS` trùng `$raw.ReflectionFactor\|file` | true | false (Review Focus 5) |
| không gì | false | false |

`SceneImportPbrObj` (OBJ, `ExportResources`):

| Vật liệu MTL | Kết quả |
|---|---|
| `Pm 0.25`, `Pr 0.5`, `Kd 0.5 0.5 0.5`, `Ke 1 0 0` | `ImportedPbr`, 0.25, 0.5, BaseColor 0.5, Emissive (1,0,0) |
| chỉ `Pr 0.5` | `ImportedPhong` |
| chỉ `map_Pm` | Metallic 1, Roughness 1, ảnh ghép G = 255 |
| chỉ `map_Pr` | Metallic 0, Roughness 1, ảnh ghép B = 255 |
| `map_Pm` và `map_Pr` cùng file | `MetallicRoughnessTexture` từ chính file đó, không có ảnh nhúng |
| `map_Pm` trỏ file không có | cảnh báo chứa `can't be read`, vẫn PBR |

`map_Kd` của vật liệu PBR: `ConfiguredTexture::ColorSpace == Srgb`; cùng ảnh đó ở vật liệu Phong: `Linear`, hai texture khác nhau.

`MetallicRoughnessPack` (PNG tạo bằng `stbi_write_png_to_func` trong test):

```cpp
// metallic 2x2 xám 200, roughness 4x4 xám 50 → 4x4, mọi pixel (255, 50, 200)
// metallic nullptr → B = 255; byte rác → nullptr
```

`SceneImportPbrPackedExport` (Review Focus 4): hai map khác file → `Textures` có một mục `EmbeddedBytes`, `Source` chứa
`metallic roughness`; dựng cây rồi export glTF thành công, mở lại có `MetallicRoughnessTexture`. Thêm ca `aiScene` dựng trong
test có hai map là ảnh nhúng (`*0`, `*1`) cho cùng kết quả.

- [ ] **Step 2: Chạy, thấy lỗi.**
- [ ] **Step 3: Hiện thực** theo bảng "Vật liệu PBR" của spec.
  - Map phải ghép thì không nạp thành texture riêng: chỉ đọc byte (ảnh nhúng, hoặc file tìm qua `TexturePathResolver`) rồi
    `CreateTextureFromMemory` cho ảnh ghép. Đọc không được: cảnh báo `the image '{}' can't be read`.
  - Packer: `stbi_load_from_memory` 1 kênh, `stbi_set_flip_vertically_on_load(false)`, lấy mẫu gần nhất theo ảnh lớn hơn,
    `stbi_write_png_to_func` (implementation đã có trong `GltfImageFile.cpp` và `OpenglTexture.cpp`, không định nghĩa lại).
  - `Occlusion`: map `AMBIENT_OCCLUSION`. `EmissiveStrength`: `EMISSIVE_INTENSITY` hoặc 1. Texture emissive và màu nền `Srgb`.
  - `AlphaMode`, `Sides`, normal map: như nhánh Phong.
- [ ] **Step 4: PASS**, chạy cả `ctest`.
- [ ] **Step 5: Commit** `Feat: File model có metallic-roughness mở thành vật liệu PBR`

### Task 8: Kiểm bằng mắt và luật

**Files:** `CLAUDE.md`, `claude-changelog.md`

- [ ] **Step 1:** Mở `build/vcpkg-debug/Editor.exe`: `Wolf_One` phát được clip trong tab Animation, lưới không vỡ;
  `models/obj/spider.obj` và `models/fbx/spider.fbx` trông như bản build từ `master`. Ghi lại kết quả.
- [ ] **Step 2:** Sửa `CLAUDE.md` theo mục "Luật trong `CLAUDE.md` sẽ đổi" của spec (mục "Model importers", "Phong and PBR
  materials", "Importer conventions", cùng danh sách test phải giữ PASS thêm `SceneImportCamera*`, `SceneImportAnimation*`,
  `SceneImportSkin*`, `SceneImportPbr*`). Ghi `claude-changelog.md`: luật trước, sau, commit đã đưa luật vào.
- [ ] **Step 3: Commit** `Docs: Luật cho bộ đọc Assimp mới`, rồi commit nhỏ điền hash.
