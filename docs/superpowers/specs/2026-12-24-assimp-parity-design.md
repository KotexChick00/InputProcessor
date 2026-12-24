# Thiết kế: bộ đọc Assimp theo kịp bộ đọc glTF

Ngày 2026-12-24. Chờ duyệt.

## Mục đích

File model không phải glTF (FBX, DAE, OBJ, 3DS...) mở trong Editor phải có những gì file glTF đã có: animation chạy được,
nhân vật có skin biến dạng theo xương, camera của file, màu và map phát sáng, vật liệu PBR khi file có dữ liệu đó.

## Mục tiêu, không phải mục tiêu

Mục tiêu (phạm vi B):

1. Camera phối cảnh.
2. Animation vị trí, góc xoay, tỉ lệ của node.
3. Skin.
4. Emissive cho vật liệu Phong (E1) và PBR.
5. Vật liệu PBR metallic-roughness, kèm occlusion.

Không làm:

- Morph target (cả hai bộ đọc đều không đọc).
- Trạng thái ẩn của node: Assimp không đưa ra `Visibility` của FBX.
- Camera trực giao của FBX và DAE: Assimp không đưa ra, chúng được đọc thành camera phối cảnh và không báo được.
- Thay Assimp bằng thư viện khác.
- Đường cũ `AssimpModelImporter`.

Thất bại nếu: model FBX, OBJ đang hiển thị đúng mà sau thay đổi trông khác (trừ chỗ file có emissive hay metallic).

## Ràng buộc

- Giữ tầng `Core/` ← `Domain/` ← `Editor/`. `ModelNodeBuilder` đã dựng animator, skin, joint, camera: phần đó không đổi.
- Mọi thứ bị bỏ qua phải có dòng trong `ImportedScene::Warnings`.
- Không thêm thư viện. stb đã có (`GltfImageFile.cpp` giải mã và ghi PNG).
- Sửa test đã có theo quy tắc `_temp_` trong `CLAUDE.md`.
- Mã Assimp đã đọc là 6.0.4, bản vcpkg cài là 6.0.6: mỗi hành vi nêu dưới đây phải có test xác nhận.

## Hướng tiếp cận

| Hướng | Được | Mất |
|---|---|---|
| **1. Mở rộng `AssimpSceneImporter` (chọn)** | Không thêm thư viện, mọi định dạng cùng một đường | Phải xử lý khác biệt giữa các định dạng |
| 2. Đọc FBX bằng ufbx (MIT) | FBX chính xác hơn | Thêm thư viện và bộ đọc thứ ba; DAE, OBJ, 3DS vẫn phải làm như hướng 1 |
| 3. Assimp xuất glTF rồi `GltfSceneImporter` đọc | Ít mã mới | Mất dữ liệu qua hai lần đổi |

Emissive cho Phong:

| Cách | Được | Mất |
|---|---|---|
| **E1. Thêm màu và map emissive cho Phong (chọn)** | Hầu hết file giữ được emissive | Đụng shader, Inspector, animation, export |
| E2. Chỉ PBR có emissive | Ít việc | Hầu hết file vẫn mất emissive |
| E3. File có emissive thành PBR | Không đổi Phong | Model trông khác, mất highlight |

## Tổ chức mã

`Domain/Model/Importers/AssimpModelImporter/` (`Domain/`: tab, ngoặc K&R):

| Tệp | Việc |
|---|---|
| `AssimpSceneImporter.cpp` (sửa) | Đọc file, cây node, mesh, gọi các phần dưới |
| `AssimpCameraReader` (mới) | `aiCamera` → `ImportedCamera` |
| `AssimpAnimationReader` (mới) | `aiAnimation` → `ImportedAnimation` |
| `AssimpSkinReader` (mới) | `aiBone` → `ImportedSkin`, mảng joint và trọng số của mesh |
| `AssimpMaterialReader` (mới) | Phần vật liệu và texture chuyển từ importer sang |
| `MetallicRoughnessPacker` (mới) | Ghép hai ảnh thành một |

Ngoài thư mục đó, E1 sửa: `PhongMaterialData`, `PhongShaderUniforms.hpp`, shader Phong trong `OpenglDefaultShaders.hpp`,
`BuiltInAnimatableProperties.cpp` (`Core/`); `ImportedScene.hpp`, `ModelNodeBuilder`, `NodeTreeReader`, `GltfDocument.hpp`,
`GltfReader`, `GltfWriter`, `GltfSceneImporter`, `GltfSceneExporter` (`Domain/`); `MaterialInspector` (`Editor/`).

Sau khi thêm tệp: chạy lại configure và `py msvc/generate.py`.

## Camera

- Camera thuộc node trùng tên. Số entity cộng thêm cho mỗi camera trước khi so với `maxEntities`.
- Góc nhìn: `mHorizontalFOV` của FBX là nửa góc, của DAE và 3DS là cả góc (3DS: repo không có file có camera, chưa xác nhận
  được bằng file thật).
  `FovY = 2·atan(tan(nửa góc ngang) / aspect)`.
- File không ghi aspect: dùng 16:9 để đổi góc, `HasFixedAspectRatio = false`. `HasFixedAspectRatio` luôn là false.
- Camera không nhìn theo −Z với +Y hướng lên (FBX nhìn theo +X) hoặc không ở gốc node: thêm một node con tên
  `<tên camera>` mang phép xoay và vị trí đó, camera gắn vào node con.
- FBX: `ScaleProcess` không nhân near/far, importer nhân chúng với `UnitScaleFactor / 100`.
- `ImportedCamera::IsValid()` sai, hoặc hai camera trên một node: cảnh báo, giữ camera hợp lệ đầu tiên.
- Gộp một node (Flattened): không đọc camera, cảnh báo số lượng.
- Giới hạn biết trước: DAE chỉ ghi `yfov`, không ghi aspect, thì Assimp đưa ra góc sai. Góc dưới 1° coi là không hợp lệ.

## Animation

- Mỗi `aiAnimation` là một clip. Tên rỗng: `animations[i]`. Wrap: `Loop`.
- Thời gian = `mTime / mTicksPerSecond`; `mTicksPerSecond = 0` thì lấy 25.
- Channel tìm node theo tên. Node trung gian `$AssimpFbx$` giữ nguyên (đang có sẵn trong cây), channel trỏ thẳng vào chúng.
- Mỗi channel cho tối đa ba track (Position, Rotation, Scale), giữ cả track đứng yên.
- Nội suy: `Step` → `Step`, còn lại → `Linear`.
- Key âm: bỏ, nhưng nếu nó là key cuối cùng trước 0 thì đặt tại 0. Key trùng thời gian: giữ key sau. Giá trị không hữu hạn:
  bỏ cả clip, cảnh báo. Quaternion được chuẩn hóa.
- Cảnh báo: channel trỏ node không có; hai channel cùng thuộc tính một node (giữ cái đầu); animation chỉ có morph; Flattened.
- Clip không còn channel nào thì không thêm.

## Skin

- Mỗi mesh có bone cho một `ImportedSkin`; hai mesh cùng danh sách khớp và cùng ma trận dùng chung.
- Khớp là node trùng tên bone. `InverseBindMatrices` = `mOffsetMatrix`; kiểm hàng thứ tư là `0 0 0 1` như bộ đọc glTF.
- Trọng số do importer tự chọn (không dùng `aiProcess_LimitBoneWeights` để còn báo được): giữ 4 trọng số lớn nhất mỗi đỉnh,
  chuẩn hóa tổng về 1.
- Mảng joint điền trước `MeshTangentGenerator` và đi theo phép đánh số lại đỉnh đang bỏ điểm/đường.
- Cảnh báo, mesh đứng ở bind pose: hơn `MAX_SKIN_JOINTS` khớp; bone không có node; ma trận không affine hoặc không hữu hạn.
- Cảnh báo, vẫn skin: đỉnh có hơn 4 ảnh hưởng; đỉnh không có trọng số (theo khớp đầu); trọng số âm hoặc NaN (coi là 0).
- Flattened: không đọc skin, cảnh báo.

## Emissive cho Phong (E1)

- `PhongMaterialData` thêm `Emissive` (màu đã mã hóa gamma, mặc định đen) và `EmissiveTexture` (Linear). Không có hệ số
  cường độ riêng: cường độ nhân vào màu, thành phần được lớn hơn 1.
- Shader Phong cộng `Emissive × texture` trước `ToDisplay`, kể cả với mesh không có normal. Màu đen: hình không đổi.
- `ImportedPhong` thêm hai trường; `ModelNodeBuilder`, `NodeTreeReader`, `MaterialInspector` đọc và ghi chúng.
- Animation: tên `Material.Emissive` đang là của PBR, đổi thành một property dùng cho cả hai loại.
- Undo: `operator==` mặc định đã gồm trường mới; thêm vào `ComponentRecordersRoundTrip`.
- Export glTF: khối Phong trong `extras` ghi `emissive`, `emissiveTexture` (giá trị chính xác). Trường chuẩn
  `emissiveFactor` (đổi sang tuyến tính, phần lớn hơn 1 vào `KHR_materials_emissive_strength`) và `emissiveTexture` ghi thêm
  cho trình xem khác.
- Đọc glTF Phong: ưu tiên khối `extras`. File chỉ có specular-glossiness: đọc emissive chuẩn vào Phong.
- Đọc Assimp: màu từ `AI_MATKEY_COLOR_EMISSIVE` nhân `AI_MATKEY_EMISSIVE_INTENSITY` nếu có; có map mà màu đen thì lấy trắng
  (cùng cách với map specular).

## Vật liệu PBR

Vật liệu là PBR khi có một trong: `AI_MATKEY_METALLIC_FACTOR`; map metalness; map roughness. Ngoại lệ: với FBX, map
metalness đến từ `ReflectionFactor` (vật liệu Phong cũ) không tính. Chỉ có hệ số roughness thì vẫn là Phong, vì Assimp tự
suy ra nó từ `ShininessExponent`.

| Trường | Nguồn | Khi thiếu |
|---|---|---|
| BaseColor | `BASE_COLOR`, rồi `DIFFUSE` | trắng |
| Metallic | 1 nếu có map (map thay cho hệ số), không thì hệ số của file | 0 |
| Roughness | 1 nếu có map, không thì hệ số của file | 1 |
| Emissive, EmissiveStrength | màu và cường độ emissive | đen, 1 |
| Occlusion | map `AMBIENT_OCCLUSION` | không có |

- Hệ số màu coi là tuyến tính; texture màu nền và emissive là `Srgb`, còn lại `Linear`. Không gian màu phải nằm trong khóa
  của cache ảnh nhúng (`mEmbeddedTextures`), vì một ảnh có thể được cả vật liệu Phong và PBR dùng.
- Map metallic và roughness cùng một file: dùng nguyên, coi là đã ghép (G roughness, B metallic).
- Khác file: ghép thành một PNG nhúng (G = roughness, B = metallic, kênh thiếu = 255). Khác kích thước: lấy mẫu gần nhất
  theo ảnh lớn hơn. Ảnh giải mã lỗi: cảnh báo, coi như không có map đó. Ảnh ghép ghi vào `ImportedScene::Textures` với
  `EmbeddedBytes` để export được.
- Tên khóa và ô texture cho 3ds Max Physical (`$raw.3dsMax|...`): đọc map metalness và roughness Assimp đã xếp vào đúng ô;
  không đọc các hệ số raw.

## Test

Tất cả file test là chữ, viết trong test (`WriteModelFiles`) hoặc đặt ở `tests/assets/features/`. FBX viết tay dạng ASCII.

| Phần | Trường hợp |
|---|---|
| Camera | góc nhìn FBX và DAE; FBX nhìn +X thành node con; near/far theo cm; không có aspect; view không hợp lệ; Flattened |
| Animation | đổi tick ra giây; `mTicksPerSecond = 0`; key âm và trùng; hai stack thành hai state; node không có; chỉ morph; Flattened |
| Skin | 5 ảnh hưởng; đỉnh không trọng số; hơn 256 khớp; bone không có node; hai mesh chung skin; đỉnh seam giữ joint; Flattened |
| Emissive | `Ke`; `map_Ke` với `Ke` đen; hình Phong không đổi khi đen; round-trip export; cường độ lớn hơn 1; specular-glossiness |
| PBR | `Pm`/`Pr`; chỉ `Pr` vẫn Phong; FBX chỉ có shininess vẫn Phong; chỉ metallic; chỉ roughness; khác kích thước; cùng file; thiếu ảnh |

- Test sẽ đổi (làm bản `_temp_` trước): `SceneImportEmissiveColor`, `SceneImportSkippedMaps`.
- Kiểm bằng mắt: `Wolf_One_fbx7.4_binary.fbx` phát được animation; `spider.obj`, `spider.fbx` trông như trước.

## Luật trong `CLAUDE.md` sẽ đổi

Commit riêng, ghi vào `claude-changelog.md`:

- "Vật liệu mọi định dạng khác glTF là Phong" → PBR khi file có metallic hoặc map metallic/roughness.
- Danh sách thứ bị bỏ qua của importer (animation, skin, emissive của FBX/OBJ).
- Emissive của file specular-glossiness được đọc.
- Near/far camera FBX là chỗ importer tự đổi đơn vị.

## Thứ tự làm

Camera → animation → skin → emissive → PBR. Xong mỗi phần: build, test, commit riêng.

## Để người làm tự quyết

Tên hàm, chữ trong cảnh báo, cách chia test vào tệp.

## Tài liệu và mã tham khảo

- [Assimp `glTF2Exporter.cpp`](https://github.com/assimp/assimp/blob/master/code/AssetLib/glTF2/glTF2Exporter.cpp) (BSD-3),
  [Godot 3.2 `modules/assimp`](https://github.com/godotengine/godot/tree/3.2-stable/modules/assimp) (MIT): chỉ đọc, không chép.
- [Đặc tả glTF 2.0](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html).
- *Real-Time Rendering* 4th ed., mục 4.4 (vertex blending), chương 9 (physically based shading).
- B. Burley, [Physically-Based Shading at Disney](https://disneyanimation.com/publications/physically-based-shading-at-disney),
  SIGGRAPH 2012.
