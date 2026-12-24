# Skinning cho glTF: thiết kế

Ngày 2026-12-24, trên `master` ở `4952e11`. Trạng thái: **chờ duyệt, chưa viết mã**.

## Mục đích

Mở một mô hình glTF có khung xương thì thấy nó chuyển động theo clip, thay vì đứng ở tư thế bind. Phần chuyển động của node đã có (`AnimatorComponent`); còn thiếu việc đỉnh đi theo khớp.

**Trong đợt này:** đọc `skins`, `JOINTS_0`, `WEIGHTS_0`; skinning trên GPU; bóng đổ, culling, picking, khung chọn theo tư thế; Undo; xuất lại glTF.

**Không làm:** skin của FBX/DAE (Assimp), morph target, dual quaternion, `JOINTS_1` (quá 4 khớp một đỉnh), sửa trọng số hay dựng khung xương trong Editor, va chạm.

## Quy tắc lấy từ đặc tả glTF 2.0 (mục Skins, Skinned Mesh Attributes)

- Vị trí đỉnh = Σ wᵢ · (ma trận thế giới của khớp jᵢ) · (inverse bind matrix jᵢ) · đỉnh.
- Transform của node chứa mesh skin **bị bỏ qua**. Hệ quả: trong Editor, kéo node đó không làm mô hình dịch đi; phải kéo node gốc của mô hình.
- Không có `inverseBindMatrices` thì mọi ma trận là đơn vị.
- Trọng số không âm; chỉ số khớp nhỏ hơn số khớp của skin.
- Chiều mặt trước theo dấu định thức của gốc khung xương, không theo node mesh.

## Cách làm

### Tính skinning ở đâu

| Cách | Được | Mất |
|---|---|---|
| **GPU, vertex shader (chọn)** | Nhanh, đỉnh gốc không đổi nên Undo và `ShareMeshData` giữ nguyên | Phải sửa shader lit, vertex color và hai shader bóng |
| CPU, nạp lại vertex buffer mỗi frame | Không sửa shader, picking chính xác sẵn | Chậm với mesh lớn, phải giữ hai bản đỉnh |
| Transform feedback | Skinning một lần cho mọi pass | Thêm loại buffer và đường vẽ mới; OpenGL 4.1 không có compute shader |

Ma trận khớp đặt trong uniform buffer (std140, `mat4[256]` = 16 KB, đúng mức tối thiểu OpenGL bảo đảm). Cách khác là texture buffer, không giới hạn số khớp nhưng phải thêm một loại tài nguyên mới. Skin quá 256 khớp: cảnh báo, mesh giữ tư thế bind.

### Mesh tìm khớp bằng gì

| Cách | Được | Mất |
|---|---|---|
| Đường dẫn tên node, như track animation | Đã có tiền lệ | Đổi tên, đổi cha, xóa đều phải sửa đường dẫn |
| Giữ `ECS::Actor` của khớp | Đơn giản | Undo tạo lại node thì tham chiếu hỏng |
| **`JointComponent` trên node khớp (chọn)** | Đổi tên, đổi cha, Undo không phải sửa gì | Mỗi frame duyệt mọi `JointComponent` |

`Skin` là tài sản dùng chung (`Shared<const Skin>`, chứa inverse bind matrix), giống `AnimatorController`. `SkinnedMeshComponent` giữ con trỏ tới `Skin`. `JointComponent` giữ danh sách `(skin, chỉ số khớp)`, vì một node có thể thuộc nhiều skin. Khớp bị xóa: ô của nó dùng ma trận thế giới của node mesh, nên đỉnh đứng ở tư thế bind thay vì co về gốc tọa độ.

### Bounds

Lúc nạp mesh, tính một hộp cho mỗi khớp từ các đỉnh nó có trọng số. Mỗi frame biến đổi các hộp theo ma trận khớp rồi gộp lại. Đỉnh sau skinning là tổ hợp lồi của các điểm nằm trong những hộp đó, nên hộp gộp luôn chứa nó (khi trọng số không âm và tổng bằng 1). Culling, bóng đổ, thứ tự vẽ trong suốt, picking, khung chọn và Focus dùng hộp này.

## Tổ chức mã

Giữ thiết kế hiện tại: không thêm system, `Core/` không biết `Domain/`.

### `Core/`

| Tệp | Nội dung |
|---|---|
| Mới: `Systems/Renderer/Skinning/Skin.hpp` | Inverse bind matrix; `MAX_SKIN_JOINTS = 256` |
| Mới: `Systems/Renderer/Skinning/SkinnedMeshComponent.hpp`, `JointComponent.hpp` | Hai component ở trên |
| Mới: `Systems/Renderer/Skinning/SkinPose.hpp/.cpp` | Logic thuần: gom ma trận khớp, bounds theo tư thế, chiều mặt trước. Renderer và Editor dùng chung |
| `Components/MeshData.hpp` | `JointIndices`, `JointWeights` (`vec4`, tùy chọn), location 5 và 6; `IsValid`, `Clear` |
| `Components/MeshComponent.*` | Nạp hai thuộc tính, tính hộp từng khớp |
| `Components/MeshTangentGenerator.cpp` | `DuplicateVertex` chép cả hai mảng mới |
| `RendererSystem.*`, `Shadow/ShadowRenderer.cpp` | Một uniform buffer mỗi skin, nạp một lần mỗi frame; mesh skin vẽ với `uModel` đơn vị; bounds theo tư thế |
| `Opengl/OpenglDefaultShaders.hpp`, `ShaderUniforms.hpp` | Khối `JointBlock` (binding 1) trong bốn vertex shader, cờ `uSkinned`; một buffer đơn vị luôn được gắn để khối không bao giờ trống |

Chỉ số khớp đi vào shader dưới dạng số thực (đúng tuyệt đối với số nguyên nhỏ), nên không phải thêm API thuộc tính nguyên cho `IVertexBuffer`. Normal dùng ma trận phụ hợp chuyển vị của `mat3(skin)` để đúng khi khớp bị scale không đều. Material có shader riêng không được skinning: vẽ tư thế bind.

### `Domain/`

| Tệp | Nội dung |
|---|---|
| `Gltf/GltfDocument.hpp`, `GltfReader.cpp` | Đọc `skins`, `node.skin` |
| `Gltf/GltfMeshReader.cpp` | Đọc `JOINTS_0`, `WEIGHTS_0`; giữ chúng khi tách và bỏ đỉnh |
| `Gltf/GltfSceneImporter.cpp`, `ImportedScene.hpp` | `ImportedSkin`; cảnh báo thay cho câu "skin(s) are not read" |
| `ModelNodeBuilder.cpp` | Tạo `Skin` và gắn hai component |
| `NodeTreeReader.cpp`, `Gltf/GltfSceneExporter.cpp`, `GltfWriter.cpp` | Chiều ngược lại |

### `Editor/`

`Viewport/ViewportPicker.cpp`, `Gizmo/SelectionBoundsGizmo.cpp`, `Scene/NodeBounds.cpp` lấy bounds từ `SkinPose`. `History/ComponentRecorders` thêm hai recorder. Thêm inspector chỉ đọc cho hai component. Tệp mới thêm vào `msvc/generate.py`.

### Quy tắc trong `CLAUDE.md` phải đổi (commit riêng, sau khi build và test)

Thêm hai loại component, location 5 và 6, binding 1, giới hạn 256 khớp; sửa câu liệt kê những gì importer bỏ qua. Ghi vào `claude-changelog.md`.

## Thứ tự làm, mỗi bước một commit

1. **Dữ liệu và toán** (`MeshData`, `Skin`, component, `SkinPose`), chỉ `test_core`.
2. **Import glTF.** Export báo cảnh báo "skin chưa được ghi", để không mất dữ liệu trong im lặng.
3. **Vẽ:** shader lit, bóng đổ, culling.
4. **Editor:** picking, khung chọn, Focus, Undo, inspector.
5. **Export glTF**, mở lại phải như cũ.

## Test

Viết test trước, thấy thất bại rồi mới viết mã. Các test cũ đang chờ cảnh báo "skin" (`GltfImportTests.cpp:203`, `SceneImportTests.cpp:560`, `test_editor.cpp:3020`) được làm bản `_temp_` theo quy tắc của dự án.

### `test_core` (bước 1)

| Test | Kiểm | Ngoại biên |
|---|---|---|
| `SkinPosePalette` | Tư thế bind cho lại đỉnh gốc; một khớp xoay 90°; hai khớp 50/50 | Transform node mesh không ảnh hưởng; khớp bị xóa; skin không còn khớp nào; chỉ số ngoài `Skin`; hai skin dùng chung khớp; một node hai chỉ số |
| `SkinPoseBounds` | Hộp gộp chứa mọi đỉnh tính bằng CPU, với nhiều tư thế ngẫu nhiên (seed cố định) | Khớp không có đỉnh nào; scale 0; scale âm; mesh một đỉnh |
| `SkinPoseWinding` | Định thức âm thì đảo mặt trước | Đối xứng hai lần |
| `MeshDataJoints` | `IsValid`; sinh tangent giữ khớp và trọng số trên đỉnh nhân đôi | Mảng lệch số đỉnh; chỉ có một trong hai mảng |

### `test_engine_logic` (bước 2 và 5)

| Test | Kiểm | Ngoại biên |
|---|---|---|
| `GltfImportSkin` | Khớp, inverse bind matrix, chỉ số `uint8`/`uint16`, trọng số `float`/`unorm8`/`unorm16` | Không có inverse bind matrix; hai mesh chung một skin; khớp không có clip |
| `GltfImportSkinWeights` | Trọng số float tổng khác 1 được chuẩn hóa | Toàn 0 (gán 1 cho khớp đầu, cảnh báo); âm (đưa về 0, cảnh báo); NaN |
| `GltfImportSkinRefused` | Từ chối file hỏng | Chỉ số khớp quá lớn với trọng số khác 0; `JOINTS_0` không có `WEIGHTS_0`; accessor ma trận sai kiểu hay thiếu phần tử; khớp trỏ ngoài `nodes`; danh sách khớp trùng |
| `GltfImportSkinWarnings` | Vẫn mở được, có cảnh báo | `JOINTS_1`; hơn 256 khớp; node có `skin` mà mesh không có `JOINTS_0`; cảnh bị gộp một node; mesh có `JOINTS_0` mà node không có `skin` (không cảnh báo) |
| `GltfImportDamagedFiles` (mở rộng) | Cắt và sửa bậy phần skin không làm chương trình sập | |
| `GltfExportSkin` | Xuất rồi mở lại: khớp, ma trận, trọng số, tư thế như cũ | Khớp đã bị xóa; xuất riêng node mesh khi khớp nằm ngoài (cảnh báo); mesh có mảng khớp mà không có `Skin` |

### `test_editor` (bước 4)

| Test | Kiểm |
|---|---|
| `ModelImportSkin` | Component được tạo đúng; mở một mô hình hai lần thì hai bộ độc lập |
| `ViewportPickerSkinned` | Bấm trúng tư thế đang thấy, trượt chỗ tư thế bind đã rời đi |
| `SelectionBoundsSkinned` | Khung và Focus theo tư thế |
| `ComponentRecordersRoundTrip` (mở rộng) | Hai component mới |
| `SceneHistorySkin` | Xóa khớp rồi Undo: mesh tạo dáng lại; đổi tên, đổi cha khớp: vẫn gắn; Undo khi animator đang chạy |

### `test_wx_integration` (bước 3)

`SkinningApplication`, đọc pixel một dải hai khớp:

- Tư thế xoay hiện đúng chỗ, chỗ tư thế bind để trống; Phong, PBR và vertex color.
- Bóng đổ theo tư thế (đèn định hướng và đèn điểm).
- Culling: tư thế nằm trong khung còn tư thế bind ngoài khung thì vẫn vẽ, và ngược lại.
- Khớp scale âm không bị cull mất mặt trước; khớp scale không đều cho normal đúng.
- Hai mô hình cùng lúc không lấy nhầm ma trận của nhau; mesh không skin vẽ sau mesh skin không đổi pixel.

### Kiểm bằng mắt

So với glTF Sample Viewer: `Fox` (đã có trong `tests/assets`), và `SimpleSkin`, `RiggedSimple`, `RiggedFigure`, `CesiumMan`, `BrainStem`, `RecursiveSkeletons` (phải tải từ `KhronosGroup/glTF-Sample-Assets`, giấy phép riêng từng mô hình; tôi sẽ hỏi trước khi tải). Đo thêm thời gian frame trước và sau với `BrainStem`.

## Mã tham khảo

Số sao và ngày push lấy ngày 2026-12-24. Đề xuất: **tự viết** theo công thức của đặc tả, không thêm thư viện, không chép mã.

| Repo | Sao | Push cuối | Giấy phép | Cách làm |
|---|---|---|---|---|
| [KhronosGroup/glTF-Sample-Renderer](https://github.com/KhronosGroup/glTF-Sample-Renderer) | 102 | 2026-12-20 | Apache-2.0 | Ma trận khớp và ma trận normal trong float texture, skinning ở vertex shader |
| [guillaumeblanc/ozz-animation](https://github.com/guillaumeblanc/ozz-animation) | 3476 | 2026-08-01 | MIT | Thư viện lấy mẫu và trộn animation, skinning CPU; dự án đã có phần animation |
| [JoeyDeVries/LearnOpenGL](https://github.com/JoeyDeVries/LearnOpenGL) | 12724 | 2024-08-06 | CC BY-NC 4.0, **không chép** | Mảng uniform `mat4` |

Tutorial 38 của ogldev cũng là GPL v3, **không chép**.

## Đọc thêm

- *Real-Time Rendering* 4th ed., mục 4.4 (vertex blending), tr. 84–87.
- [Đặc tả glTF 2.0, mục Skins](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#skins).
- Lewis, Cordner, Fong, *Pose Space Deformation*, 2000, doi:10.1145/344779.344862.
- Kavan và cộng sự, dual quaternion skinning, 2008, doi:10.1145/1409625.1409627.
- Le, Hodgins, 2016, doi:10.1145/2897824.2925959.
