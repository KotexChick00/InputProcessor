# Thiết kế: importer và exporter glTF/GLB tự viết

Ngày: 2026-12-22. Nhánh: `claude/gltf-importer-exporter-16622f`, cắt từ `claude/gltf-khronos-conformance-444b0b` (`cc6377c`).

Chủ repo đã xem bản tóm tắt trong phiên và đổi một điểm: đọc/ghi JSON bằng RapidJSON. Các phần khác giữ như bản tóm tắt.

## 1. Mục đích

Dự án có importer và exporter riêng cho `.gltf` và `.glb`, thay phần glTF của Assimp.

**Xong nghĩa là:**

- `.gltf` và `.glb` mở trong Editor qua importer mới; mọi test `SceneImport*` hiện có vẫn đạt.
- Một cảnh xuất được ra cả hai định dạng, mở lại vẫn cùng hình học, transform, material, texture và đèn.
- File xuất không có lỗi trong Khronos glTF Validator.
- Năm bộ test đạt.

**Không làm ở đây:** skin, animation, morph target, camera, điểm và đường, nhiều scene trong một file, Draco, meshopt, PBR, xuất riêng một node, gộp mesh trùng nhau khi xuất.

**Không được:** sửa `Core/Systems/Renderer/` (phiên khác đang sửa), thêm đường nhập song song trong Editor, mở rộng đường cũ `AssimpModelImporter`.

## 2. Các cách đã cân nhắc

| Quyết định | Chọn | Không chọn, vì sao |
|---|---|---|
| JSON | RapidJSON (MIT), chủ repo chọn | Tự viết: thêm code phải kiểm với file hỏng. nlohmann-json: phải tải, từng bị gỡ khỏi repo |
| Exporter nhận gì | `ImportedScene`, kèm bộ đổi cây `Node` thành `ImportedScene` | Duyệt thẳng cây `Node`: exporter dính với ECS, khó test riêng |
| Khi importer mới từ chối file | Báo lỗi | Lùi về Assimp: che lỗi của importer mới |
| Giữ dữ liệu ảnh nhúng | Nhớ byte gốc lúc nhập | Đọc ngược từ GPU: phải sửa renderer, mất file JPEG gốc |

Tham khảo cách làm, không chép code: [cgltf](https://github.com/jkuhlmann/cgltf), [tinygltf](https://github.com/syoyo/tinygltf), [fastgltf](https://github.com/spnda/fastgltf) (đều MIT).

## 3. RapidJSON

- Bản đang có trên máy: `2025-02-26`, do Assimp kéo theo qua vcpkg. Khai báo thêm `"rapidjson"` trong `vcpkg.json`; không phải tải gì mới.
- CMake tìm bằng `find_path(RAPIDJSON_INCLUDE_DIR rapidjson/document.h REQUIRED)`, giống GLM và stb. Chỉ có header, include `PRIVATE` cho `engine`. Trên Linux dùng thư viện hệ thống thì cần gói `rapidjson-dev` (chưa kiểm).
- Chỉ include trong `.cpp`, không đưa vào header dùng chung.
- Cờ đọc: `kParseIterativeFlag | kParseFullPrecisionFlag | kParseValidateEncodingFlag`. Đã thử trên máy với g++ 16.2: 5 triệu dấu `[` lồng nhau trả lỗi chứ không tràn stack; UTF-8 sai, `NaN`, `1e999`, dữ liệu thừa và file cụt đều báo lỗi. Vì vậy không cần tự giới hạn độ sâu JSON.
- Các hàm `GetInt()`, `GetString()`... của RapidJSON chỉ `assert` khi sai kiểu. Mọi lần đọc giá trị phải đi qua hàm kiểm kiểu của ta.
- Khi ghi, số thực đi qua `std::to_chars` rồi `RawValue`: `0.1f` ra `0.1` (ghi bằng `Double` sẽ ra `0.10000000149011612`), đọc lại vẫn đúng từng bit.

## 4. Các phần và vị trí

Tất cả trong `Domain/Model/`, namespace `Model`, theo kiểu của `Domain/` (tab, ngoặc K&R).

| File | Việc |
|---|---|
| `Gltf/GltfDocument.hpp` | Struct đúng theo JSON của glTF (accessor, bufferView, mesh, node, material...), không biết engine |
| `Gltf/GltfError.hpp` | `GltfError : std::runtime_error`, dùng bên trong; importer và exporter bắt nó |
| `Gltf/GltfUri.hpp/.cpp` | Lọc URI, giải mã `%xx`, base64, data URI |
| `Gltf/GltfReader.hpp/.cpp` | File hoặc byte thành `GltfDocument`; tách chunk `.glb`; nạp buffer |
| `Gltf/GltfAccessorReader.hpp/.cpp` | Đọc accessor thành `float`/`uint32_t`, có kiểm biên |
| `Gltf/GltfSceneImporter.hpp/.cpp` | `GltfDocument` thành `ImportedScene` (`ISceneImporter`) |
| `Gltf/GltfWriter.hpp/.cpp` | `GltfDocument` thành byte `.gltf` hoặc `.glb` |
| `Gltf/GltfSceneExporter.hpp/.cpp` | `ImportedScene` thành file (`ISceneExporter`) |
| `Importers/TexturePathResolver.hpp/.cpp` | `ResolveTexturePath` tách khỏi `AssimpSceneImporter.cpp`, hai importer dùng chung |
| `Importers/SceneImporterFactory.hpp/.cpp` | Chọn importer theo đuôi file |
| `ISceneExporter.hpp` | Interface của exporter |
| `NodeTreeReader.hpp/.cpp` | Cây `Node` thành `ImportedScene`, ngược với `ModelNodeBuilder` |

Editor thêm `Scene/ModelExport`, lệnh `EditorApplication::ExportScene` và menu File > Export Scene. `ModelExport` là chỗ thứ hai Editor dùng `Domain/`, nên `CLAUDE.md` phải sửa.

Tên `GltfModelFormatHandler` thuộc đường cũ, giữ nguyên và không dùng lại.

**Chọn importer:** `.gltf`, `.glb` (không phân biệt hoa thường) đi qua `GltfSceneImporter`; đuôi khác đi qua `AssimpSceneImporter`. `GltfReader` nhận ra `.glb` bằng 4 byte đầu, không bằng đuôi file.

## 5. Thay đổi ở `ImportedScene` (chỉ thêm, không đổi tên trường cũ)

- `ImportedScene::Textures`: mỗi `ITexture` một mục gồm nguồn, byte ảnh nhúng (rỗng nếu là file ngoài) và `TextureConfiguration`. Cần vì `ITexture` không cho đọc lại wrap, filter hay điểm ảnh.
- `ImportedScene::Warnings`: những gì file có mà ta bỏ qua.
- `ImportedMaterial::Ambient` (mặc định 1): Inspector cho sửa giá trị này.
- `ImportedMesh::CastShadows`, `ImportedLight::CastShadows`.
- `ImportedLight::Intensity` (mặc định 1): `Color * Intensity` là cường độ thật. Assimp vẫn gộp vào `Color` như cũ; importer mới tách riêng, nên đèn mở lại có đúng màu và cường độ như trước khi xuất.

**Cho phiên PBR:** `ImportedMaterial` sẽ cần `MetallicFactor`, `RoughnessFactor`, `EmissiveFactor`, `OcclusionStrength`, ba texture (metallic-roughness, occlusion, emissive), và theo từng texture: bộ UV cùng transform. `GltfDocument` đã đọc và ghi các trường này; chỉ còn nối vào `ImportedMaterial`.

## 6. Importer

**Hình học**

- Accessor: `BYTE`, `UNSIGNED_BYTE`, `SHORT`, `UNSIGNED_SHORT`, `UNSIGNED_INT`, `FLOAT`; `normalized`; `byteStride`; sparse; không có `bufferView` thì là số 0.
- `TRIANGLES`, `TRIANGLE_STRIP`, `TRIANGLE_FAN` thành danh sách tam giác. Điểm và đường bị bỏ, có cảnh báo. Đỉnh không tam giác nào dùng thì bỏ.
- Thiếu `NORMAL`: tính normal phẳng, tách đỉnh dùng chung, bỏ `TANGENT` của file (đúng đặc tả).
- `V` thành `1 - V`. `TANGENT` giữ nguyên cả `w`. Thiếu tangent thì gọi `MeshTangentGenerator`.
- Đọc `TEXCOORD_0` và `COLOR_0`.

**Cây node**

- Một node gốc thì dùng luôn; nhiều node gốc thì thêm một node cha, như Assimp đang làm (`ModelNodeBuilder` cần đúng một gốc).
- Node có TRS thì dùng thẳng. Node có `matrix` thì tách TRS; có shear thì bỏ shear và đặt `HasShear`.
- Đèn lấy tên của node chứa nó, như hiện nay.
- Mesh nhiều primitive: tên `<mesh>-<số thứ tự>`, như hiện nay.
- Số entity cần (node + primitive + đèn) vượt `maxEntities` thì gộp thành một node theo tọa độ thế giới; node lật thì đảo thứ tự đỉnh.

**Material**

- `baseColorFactor`, `baseColorTexture`, `normalTexture` và `scale`, `alphaMode`, `alphaCutoff`, `doubleSided`.
- `KHR_materials_pbrSpecularGlossiness`: lấy `diffuseTexture`, `specularGlossinessTexture`; `diffuseFactor` khi không có `pbrMetallicRoughness`.
- Sampler: wrap và filter. Hai cách lấy mẫu trên cùng một ảnh là hai `ITexture`. File ngoài với sampler mặc định vẫn qua `CreateTexture(path)` để dùng chung với Editor.
- Khác hiện nay: không dùng `specularTexture` của `KHR_materials_specular` nữa. Dữ liệu của nó nằm ở kênh alpha, còn Phong đọc RGB. Chờ PBR.

**`extensionsRequired`**

| Nhóm | Xử lý |
|---|---|
| `KHR_lights_punctual`, `KHR_mesh_quantization` | Hỗ trợ |
| `KHR_materials_*`, `KHR_texture_transform`, `KHR_node_visibility`, `KHR_animation_pointer` | Mở, kèm cảnh báo: hình có thể khác tác giả muốn |
| Còn lại (Draco, meshopt, extension lạ) | Từ chối, nêu tên extension |

Đặc tả yêu cầu từ chối cả nhóm giữa. Ta mở vì 8 trong 113 model mẫu của Khronos thuộc nhóm này, và Assimp 6.0.6 hiện chỉ từ chối Draco (`glTF2Asset.inl:2156`), nên từ chối sẽ là một bước lùi.

## 7. Exporter

**`NodeTreeReader`** đọc các node con của gốc cảnh (bản thân gốc cảnh của Editor không có transform). Component bị tắt thì không xuất, kèm cảnh báo. Camera, skybox, script, animator không xuất, kèm cảnh báo.

**Material Phong sang glTF**

| Engine | glTF |
|---|---|
| `Diffuse`, `DiffuseTexture` | `baseColorFactor`, `baseColorTexture` |
| `NormalTexture`, `NormalScale` | `normalTexture` |
| `Shininess` *n* | `metallicFactor` 0, `roughnessFactor` = (2 / (*n* + 2))^¼, là giá trị gần đúng |
| Blending bật | `BLEND` |
| `AlphaCutoff` > 0 | `MASK` |
| Có bỏ mặt sau (cull) | `doubleSided` false, còn lại true. Vật tạo trong Editor hoặc nhập từ FBX vẽ cả hai mặt nên thành true; mở lại chỉ khác cách chiếu sáng mặt sau |

**`extras`**: chỉ ghi khi khác giá trị importer tự đặt, nên file glTF mở ra rồi xuất lại không bị thêm gì.

```json
"extras": { "InputProcessor": { "ambient": [1, 1, 1], "specular": [0.5, 0.5, 0.5], "shininess": 64, "specularTexture": { "index": 2 } } }
```

`castShadows` nằm trong `extras.InputProcessor` của node, gồm `mesh` và `light`. Chương trình khác bỏ qua `extras`.

**Đèn:** `color`, `intensity` ghi thẳng. `Range` từ 1000 m trở lên là "không giới hạn" nên không ghi `range`. Góc nón được đưa về 0 ≤ trong < ngoài ≤ π/2.

**File ra**

- `.glb`: một file, nhúng tất cả.
- `.gltf`: `<tên>.gltf`, `<tên>.bin`, `<tên>_textures/<ảnh>`.
- Ảnh PNG và JPEG chép nguyên byte, nhận dạng bằng byte đầu. Loại khác đổi sang PNG bằng `stb_image_write` (đã có trong gói stb).
- Mỗi file ghi ra bản `.tmp` rồi đổi tên; file `.gltf` đổi tên sau cùng.

**Cho file hợp lệ:** `POSITION` có `min`/`max`; normal và tangent được chuẩn hóa về độ dài 1; quaternion chuẩn hóa; màu đỉnh kẹp trong [0, 1]; không ghi mảng rỗng; dữ liệu canh theo 4 byte. Số `NaN` hay vô cực làm việc xuất thất bại, nêu tên node.

## 8. File không tin cậy

- Offset và độ dài dùng `uint64_t`, so theo dạng `offset <= size && length <= size - offset` để không tràn số.
- Mọi chỉ số (accessor, bufferView, mesh, node, material, texture, đỉnh) được kiểm trước khi dùng. Sai thì từ chối cả file, nêu chỗ sai.
- Accessor không có `bufferView`: tối đa 2^24 phần tử, để file vài byte không đòi hàng GB.
- Cây node: mỗi node tối đa một cha, không có vòng; duyệt không đệ quy.
- URI: nhận data URI và đường dẫn tương đối (`..` được phép, fixture đang dùng). Từ chối URI có scheme, đường dẫn tuyệt đối và đường dẫn mạng, vì Windows gửi thông tin đăng nhập khi mở `\\máy\...`. Với ảnh, URI bị từ chối thì tìm theo tên file cạnh model; với buffer thì từ chối file.
- Ảnh thiếu hoặc hỏng: bỏ texture đó, có cảnh báo, model vẫn mở.

## 9. Điều người dùng cần biết

- Mở một model PBR rồi xuất sẽ mất metallic-roughness, occlusion và emissive, cho tới khi phiên PBR nối các trường ở mục 5. Skin và animation cũng mất.
- Lúc mở, thanh trạng thái báo số cảnh báo; chi tiết nằm trong log.
- Byte ảnh nhúng được giữ trong RAM suốt phiên Editor, bằng kích thước ảnh trong file.

## 10. Kiểm

- Test mới trong `test_engine_logic` (đọc, ghi, vòng kín) và `test_editor` (`ModelExport`, `TextureLibrary`).
- 13 trong 17 test `SceneImport*` dùng file glTF: chuyển sang `SceneImporterFactory` theo quy trình `_temp_`.
- File hỏng: cắt cụt ở mọi độ dài và đổi từng byte của các fixture nhỏ; importer phải trả về cảnh hoặc null, không treo và không crash.
- So với Assimp trên 113 model Khronos trong thư mục tạm bằng một chương trình tạm, không đưa vào repo.
- glTF Validator `2.0.0-dev.3.10` (`gltf_validator-2.0.0-dev.3.10-win64.zip`, 2 320 898 byte, từ GitHub của Khronos, Apache-2.0): chỉ tải khi chủ repo đồng ý, đặt ngoài repo. Kết quả ghi là "tự kiểm", không ghi là được Khronos chứng nhận.
- Mở Editor kiểm tay: một file glTF, một file FBX, xuất rồi mở lại.
