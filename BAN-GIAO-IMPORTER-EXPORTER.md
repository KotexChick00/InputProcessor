# Bàn giao: phần còn thiếu của importer và exporter glTF

Cập nhật: 2026-12-22. Code được đối chiếu ở commit `7b890f5`, nhánh `claude/gltf-importer-exporter-16622f` (cắt từ `cc6377c`). Số dòng trong file này là của commit đó.

Đọc trước: `CLAUDE.md` (luật làm việc), [thiết kế importer và exporter](docs/superpowers/specs/2026-12-22-gltf-importer-exporter-design.md), [docs/02](docs/02-KIEN-TRUC-MA-NGUON.md) (mục "Importer glTF riêng" và "Exporter glTF"). Phần PBR, UV, skin và morph dựa trên [BAN-GIAO-GLTF.md](BAN-GIAO-GLTF.md).

## 1. Hiện trạng

**Đã có:** đọc và ghi `.gltf`, `.glb` không qua Assimp; cây node, hình học, normal, tangent, màu đỉnh, vật liệu Phong, texture, ba kiểu alpha, đèn, animation của node, camera, node ẩn; Editor mở bằng File > Open Model (chọn được scene), xuất bằng File > Export Scene hoặc Export Selected Node.

**Đã kiểm:**

- Đọc được cả 113 file mẫu của Khronos.
- 252 file do exporter ghi ra: glTF Validator 2.0.0-dev.3.10 báo 0 lỗi, 8 cảnh báo; file gốc của Khronos cũng cho đúng các loại cảnh báo đó. Đây là tự kiểm, không phải chứng nhận của Khronos.
- Năm bộ test đạt; clang-tidy sạch theo cấu hình của nhánh `claude/strange-torvalds-be9d51`.

**Chưa kiểm:** thao tác bằng tay trong cửa sổ Editor sau A2 đến A7 (phát animation, xem node ẩn, hai menu xuất, hộp thoại chọn scene); build trên Linux với gói `rapidjson-dev`.

**Nhánh:** đã gộp vào `claude/merge-importer-exporter-clang-389bab` (`427d7cc`), chưa push, theo quyết định của chủ repo.

## 2. Danh sách việc

Cột "File mẫu" là số file có dùng tính năng đó, trên 113 file mẫu của Khronos.

| Mã | Việc | File mẫu | Phải sửa `Core/Systems/Renderer/`? | Ưu tiên |
|---|---|---|---|---|
| A1 | Không ghi lặp dữ liệu dùng chung khi xuất | xem mục 3 | Không | **Đã xong** |
| A2 | Nhập animation của node | 21 có animation, 7 file đủ chỉ với việc này | Không | **Đã xong** |
| A3 | Xuất animation của node | | Không | **Đã xong** |
| A4 | Nhập và xuất camera | 9 | Không | **Đã xong** |
| A5 | Vật bị ẩn (`KHR_node_visibility`) | 3 | Không | **Đã xong** |
| A6 | Xuất riêng một node | | Không | **Đã xong** |
| A7 | Chọn scene khi file có nhiều scene | 1 | Không | **Đã xong** |
| B1 | Vật liệu PBR | 38 metallic-roughness, 33 emissive, 20 occlusion | Có | Cao nhất |
| B2 | Bộ UV thứ hai, `KHR_texture_transform` | 3 và 6 | Có | Cao |
| B3 | Skin | 7 | Có | Vừa |
| B4 | Morph target | 4 | Có | Vừa |
| B5 | Điểm và đường | 2 | Có | Thấp |
| B6 | Giữ tên vật liệu | 89 | Có, một trường | Thấp |
| C | Draco, meshopt, WebP, KTX2 | xem mục 5 | Không, nhưng cần thêm thư viện | Chờ chủ repo |

Nhóm A làm được ngay. Nhóm B đụng `Core/Systems/Renderer/`, nơi một phiên khác đã nhận việc: hỏi chủ repo trước khi sửa. Tới commit trên, chưa nhánh nào trên máy có shader hay vật liệu PBR.

Mỗi việc là một đợt commit riêng.

## 3. Nhóm A: làm được ngay

### A1. Không ghi lặp dữ liệu dùng chung khi xuất

**Đã xong** (test `GltfExportSharedData`). Hai file trong bảng dưới xuất ra còn 248 852 và 90 368 byte, với 26 và 2 accessor vị trí. Cả bộ mẫu xuất ra `.glb` giảm từ 301,8 MB xuống 237,7 MB, validator vẫn 0 lỗi. Khác với đề nghị bên dưới: hai mesh khác tên không gộp làm một, vì gộp sẽ làm mất tên mà không báo; chúng vẫn dùng chung accessor. Chưa làm: bỏ `TANGENT` khi vật liệu không có normal map. Phần còn lại của mục này là mô tả trước khi sửa.

**Trước khi sửa.** `ToPrimitive` (`GltfSceneExporter.cpp:158`) luôn gọi `AddAccessor` (`:242`) cho mọi mesh, kể cả khi dữ liệu đã được ghi. File gốc dùng chung accessor hoặc mesh thì file xuất ra phình lên:

| File mẫu | Gốc | Xuất lại |
|---|---|---|
| `MetalRoughSpheresNoTextures.glb` (123 primitive, 26 accessor vị trí) | 291 316 byte | 19 008 840 byte |
| `AnisotropyStrengthTest.glb` (50 primitive, 2 accessor vị trí) | 94 444 byte | 3 205 280 byte |

**Cần làm.**

- Khi thêm accessor, tìm accessor đã có cùng nội dung byte, số phần tử, kiểu và vai trò. Dùng bảng băm rồi so lại từng byte; không chỉ tin mã băm.
- Mesh có cùng danh sách primitive thì dùng lại `GltfMesh` cũ. `GltfPrimitive` đã có `operator==`.
- Nên xét thêm: không ghi `TANGENT` khi vật liệu không có normal map. Validator báo tangent thừa ở 121 trên 208 file xuất lại từ bộ mẫu. Importer tự tính lại tangent khi thiếu, nên chỉ mất tangent riêng của tác giả ở những mesh không dùng tới nó.

**Bẫy.**

- `ToPrimitive` ghi `Min`/`Max` vào `mDocument.Accessors.back()` (`:171-172`). Khi accessor được dùng lại, phần tử cuối không còn là nó: phải ghi theo chỉ số.
- Quả cầu bán kính 1 có mảng vị trí trùng mảng normal. Đưa vai trò vào khóa so sánh để hai mảng này không bị gộp.
- Tên mesh lấy theo tên node nên khác nhau: so mesh thì bỏ qua tên. `CastMeshShadows` nằm ở node, không ảnh hưởng.

**Xong khi.** Có test xuất hai node cùng hình học, khác vật liệu, và file chỉ có một accessor vị trí; `GltfExport*` vẫn đạt; hai file trong bảng xuất ra không có nhiều accessor vị trí hơn bản gốc (26 và 2); validator vẫn 0 lỗi.

### A2. Nhập animation của node

**Đã xong** (test `GltfImportAnimation*`, file `tests/assets/features/gltf/animation.gltf`). Theo đề nghị 2 và 3 ở mục 7: không tự phát, `CUBICSPLINE` lấy mẫu thành `LINEAR`. Với cả 21 file mẫu có animation, transform của node ở 41 thời điểm mỗi clip khớp với giá trị tính thẳng từ dữ liệu file theo công thức của đặc tả (lệch nhiều nhất 0,00087, ở `InterpolationTest`). Chưa xem bằng mắt trong Editor. Khác với mô tả bên dưới: việc chống trùng tên nằm ở `ModelNodeBuilder`, vì chỉ nơi này biết các node con nó tự thêm. Phần còn lại của mục này là mô tả trước khi sửa.

**Trước khi sửa.** `GltfReader.cpp:494` chỉ đếm số animation; `GltfSceneImporter.cpp:175` cảnh báo rồi bỏ. Engine đã phát được keyframe vị trí, góc xoay và tỉ lệ (`AnimatorComponent`, `Transform.Position`, `Transform.Rotation`, `Transform.Scale`).

**Cần làm.**

1. `GltfDocument`: thay `AnimationCount` bằng cấu trúc animation, channel và sampler. `GltfReader` đọc và kiểm mọi chỉ số.
2. `ImportedScene`: thêm danh sách animation. Mỗi channel giữ chỉ số node trong `Nodes`, thuộc tính, cách nội suy, mảng thời gian (giây) và mảng giá trị. Không đưa lớp animation của `Core/` vào `ImportedScene`.
3. `ModelNodeBuilder::Build`: tạo một `AnimatorController` trên node gốc của model. Mỗi animation là một clip và một state; state đầu là mặc định.
4. Phần không đọc được (`weights`, `KHR_animation_pointer`) vẫn phải có cảnh báo.

**Bẫy.**

- Track tìm node theo đường dẫn tên, cách nhau bởi `/` (`AnimationClip.cpp:116`), và `FindChild` lấy node đầu tiên trùng tên. glTF cho phép node anh em trùng tên và tên có `/`. Vì vậy importer phải đặt tên không trùng giữa các node anh em và bỏ `/` khỏi tên. Node không tên đã được đặt là `nodes[i]` nên không trùng. Không file mẫu nào có animation mà lại trùng tên hay có `/`, nên phải tự viết file để kiểm.
- `ModelNodeBuilder` tự thêm node con cho mesh nhiều phần và cho đèn. Các tên này cũng phải tính vào việc chống trùng.
- `AnimationTrack::AddKey` gộp hai key cách nhau không quá 0,0001 giây (`AnimationTrack.hpp:100`).
- `KeyInterpolationSpec` không có cubic spline. Trong bộ mẫu chỉ `InterpolationTest` dùng `CUBICSPLINE`. Xem quyết định 3 ở mục 7.
- `AnimatorComponent` mặc định tự phát khi bắt đầu, và ghi đè transform khi đang phát. Xem quyết định 2.
- Model bị gộp thành một node (`Flattened`) thì không còn node để chuyển động: cảnh báo và bỏ animation.

**Xong khi.** Bảy file chỉ có chuyển động của node chạy đúng trong Editor: `AnimatedCube`, `AnimatedTriangle`, `BoxAnimated`, `CesiumMilkTruck`, `InterpolationTest`, `MeshoptCubeTest`, `VirtualCity`. Có test cho tên trùng, tên có `/`, `STEP`, và file hỏng (mở rộng `GltfImportDamagedFiles`).

### A3. Xuất animation của node

**Đã xong** (test `NodeTreeAnimation*`, `GltfExportAnimationProblems`). `AnimationTrackReader` đổi track thành channel, `NodeTreeReader` tìm node đích, `GltfSceneExporter` và `GltfWriter` ghi ra. Với 113 file mẫu của Khronos, cảnh mở ra, xuất lại rồi mở lại giữ nguyên node, component và ma trận thế giới của mọi node ở 21 thời điểm của mỗi clip; validator báo 0 lỗi, 0 cảnh báo. Ngoài yêu cầu bên dưới: hai animator trong một cảnh bị cảnh báo, vì khi mở lại chỉ còn một. Phần còn lại của mục này là mô tả trước khi sửa.

**Trước khi sửa.** `NodeTreeReader.cpp:96` chỉ cảnh báo là animator không được xuất. Editor không có cách lưu nào khác, nên clip mất khi đóng chương trình.

**Cần làm.**

- `NodeTreeReader` đổi clip của `AnimatorController` thành animation của `ImportedScene` (cấu trúc ở A2); `GltfSceneExporter` và `GltfWriter` ghi ra.
- Chỉ ghi ba thuộc tính của Transform. `Transform.RotationEuler` đổi sang quaternion. Track khác (màu, cường độ đèn, vật liệu, góc nhìn) phải có cảnh báo.
- State machine (tham số, điều kiện, transition) không có chỗ trong glTF: cảnh báo.
- Cách lặp của clip ghi vào `extras.InputProcessor`, và importer đọc lại.

**Bẫy.**

- Engine đặt cách nội suy cho từng key, còn glTF đặt cho cả sampler. Track trộn nhiều kiểu, hoặc dùng `EaseIn`, `EaseOut`, `EaseInOut`, phải lấy mẫu thành `LINEAR`.
- Khi thể hiện một bước nhảy bằng hai key `LINEAR` sát nhau, khoảng cách phải lớn hơn 0,0001 giây, nếu không A2 sẽ gộp chúng khi mở lại.
- glTF đòi thời gian tăng ngặt, và accessor thời gian phải có `min`/`max`.

**Xong khi.** Test vòng kín: cảnh có clip, xuất rồi nhập lại, lấy mẫu ở nhiều thời điểm cho cùng transform; validator 0 lỗi.

### A4. Nhập và xuất camera

**Đã xong** (test `GltfImportCameras`, `NodeTreeCameras`, file `tests/assets/features/gltf/cameras.gltf`). Với cả 33 camera của bộ mẫu Khronos, tích ma trận chiếu và ma trận nhìn của `CameraComponent` khớp với giá trị tính thẳng từ số trong file theo công thức của đặc tả (lệch tương đối nhiều nhất 6,9e-05, ở `NodePerformanceTest`); xuất rồi mở lại giữ nguyên các số. Chưa xem bằng mắt: Editor không có lệnh nhìn qua camera của cảnh. `aspectRatio` của file được giữ làm số nhưng khung nhìn quyết định tỉ lệ khi vẽ. Phần còn lại của mục này là mô tả trước khi sửa.

**Trước khi sửa.** `GltfReader.cpp:495` chỉ đếm, `GltfSceneImporter.cpp:177` cảnh báo; chiều xuất cảnh báo ở `NodeTreeReader.cpp:96`. Engine đã có `CameraComponent` với phối cảnh và trực giao.

**Cần làm.** Thêm camera vào `GltfDocument`, `GltfNode`, `ImportedNode`, rồi nối ở `GltfReader`, `GltfSceneImporter`, `ModelNodeBuilder`, `NodeTreeReader`, `GltfSceneExporter`, `GltfWriter`. Hướng nhìn của glTF là -Z và +Y là hướng lên, giống engine, nên không phải xoay.

**Bẫy.**

- `ymag` của camera trực giao là nửa chiều cao; `SetOrthographic` nhận cả chiều cao.
- `zfar` không bắt buộc với camera phối cảnh. Đặt một hằng số "không giới hạn" dùng chung cho hai chiều, như `UnlimitedLightRange`.
- Độ phơi sáng (`GetExposure`, EV) không có chỗ trong glTF: ghi vào `extras.InputProcessor`.
- Khi chưa ai chọn camera chính, `CameraManager::GetMainCamera` lấy camera đang bật đầu tiên. Editor đã chọn camera riêng (`EditorApplication.cpp:89`) nên không bị ảnh hưởng; chương trình khác dùng `ModelNodeBuilder` thì có thể bị.
- Model bị gộp thành một node: cảnh báo và bỏ camera.

**Xong khi.** `Cameras` (có cả hai loại) và `Duck` mở ra đúng góc nhìn; vòng kín giữ nguyên các số.

### A5. Vật bị ẩn (`KHR_node_visibility`)

**Đã xong** (test `GltfImportNodeVisibility`, `NodeTreeVisibility`, file `tests/assets/features/gltf/visibility.gltf`). Với cả 113 file mẫu Khronos, số mesh và đèn đang bật, bị tắt sau khi mở khớp với số đếm thẳng từ `visible` trong file; ba file có dùng extension là `CubeVisibility`, `LightVisibility` và `NodeVisibilityTest`. Xuất rồi mở lại giữ nguyên. Animation bật tắt `visible` (`KHR_animation_pointer`) vẫn chưa đọc. Chưa xem bằng mắt trong Editor.

**Trước khi sửa.** Vật có `visible: false` vẫn hiện. Chỉ có cảnh báo khi file đặt extension này trong `extensionsRequired` (`GltfSceneImporter.cpp:35`, `:166`).

**Cần làm.** Đọc `visible` của node, truyền xuống mọi node con, rồi tắt `MeshComponent` và component đèn của các node bị ẩn. `Node` không có trạng thái ẩn hiện, chỉ từng component có `SetEnabled`.

**Bẫy.** Exporter hiện bỏ component bị tắt và có cảnh báo. Muốn vòng kín thì phải ghi chúng cùng `visible: false`; nhưng `visible` ẩn cả node con, còn tắt component thì không, nên mesh bị tắt phải ra một node con riêng.

**Xong khi.** `NodeVisibilityTest` đúng. `CubeVisibility` và `LightVisibility` đổi trạng thái bằng `KHR_animation_pointer`, nên chỉ đúng ở thời điểm đầu.

### A6. Xuất riêng một node

**Đã xong** (test `NodeTreeSingleNode` trong `test_engine_logic`; `ModelExportNode`, `ModelExportFileName` trong `test_editor`): menu File > Export Selected Node (Ctrl+Shift+E). Node giữ đúng chỗ trong cảnh (quyết định 4): node cha chỉ góp transform, thành node rỗng ở trên. Đã xuất riêng 344 node của 113 file mẫu Khronos, với model bị dời, xoay và co giãn không đều: mesh mở lại nằm đúng chỗ cũ (lệch tương đối nhiều nhất 1,1e-07). Animator của node cha không được xuất cùng, có cảnh báo. Chưa bấm thử menu và hộp thoại bằng tay.

**Trước khi sửa.** `EditorApplication::ExportScene` luôn xuất cả cảnh. `ModelExport::Save` nhận một `Node` bất kỳ, nên phần lõi đã sẵn.

**Cần làm.** Thêm lệnh xuất node đang chọn vào menu File. Phải chọn giữ vị trí trong cảnh hay đưa về gốc tọa độ: `NodeTreeReader` chỉ ghi transform cục bộ của node, không tính node cha. Xem quyết định 4.

**Xong khi.** Có test trong `test_editor` cho node nằm dưới một node cha có transform.

### A7. Chọn scene

**Đã xong** (test `GltfImportChooseScene` trong `test_engine_logic`, `ModelImportChooseScene` trong `test_editor`, file `tests/assets/features/gltf/scenes.gltf`). File có từ hai scene thì Editor hiện hộp thoại chọn scene, scene mặc định được chọn sẵn; bấm Cancel thì không mở file. Mỗi lần mở một scene; muốn có cả hai thì mở file hai lần. Cảnh báo `only scene ... is read` vẫn còn. Chưa bấm thử hộp thoại bằng tay.

**Trước khi sửa.** Importer chỉ đọc scene mặc định và cảnh báo (`GltfSceneImporter.cpp:178`). Chỉ `MultipleScenes` có nhiều scene. Chưa nên làm khi chưa có nhu cầu thật.

## 4. Nhóm B: cần renderer

Thiết kế shader, không gian màu, IBL và đơn vị texture đã có trong [BAN-GIAO-GLTF.md](BAN-GIAO-GLTF.md), mục 4 đến 6; các quyết định ở đó vẫn chờ chủ repo duyệt. Dưới đây chỉ là phần của importer và exporter.

### B1. Vật liệu PBR

**Hiện nay.** `GltfDocument`, `GltfReader` và `GltfWriter` đã đọc và ghi đủ metallic, roughness, occlusion, emissive. Dữ liệu mất ở `GltfSceneImporter::ReadMaterial` (`:285`), vì `ImportedMaterial` không có chỗ chứa. Việc mất này **không có cảnh báo**, đúng theo luật hiện tại trong `CLAUDE.md`.

**Cần làm.**

1. `ImportedMaterial`: thêm `MetallicFactor`, `RoughnessFactor`, `EmissiveFactor`, `OcclusionStrength` và ba texture.
2. Nối ở `ReadMaterial`, `ModelNodeBuilder::AddMesh`, `NodeTreeReader::ReadMaterial`, `GltfSceneExporter::ToMaterial` (`:262`). `ToMaterial` hiện đặt `metallicFactor` bằng 0 và suy `roughnessFactor` từ shininess: chỉ giữ cách này cho vật liệu Phong.
3. Importer phải nói vai trò của từng ảnh (màu là sRGB, dữ liệu là tuyến tính). Vai trò cũng phải nằm trong khóa `mTextures` của importer, vì một ảnh có thể giữ cả hai vai.
4. `KHR_materials_unlit` (4 file, 2 file bắt buộc) nên làm cùng lúc: đó là một nhánh đơn giản của shader.

**Xong khi.** `DamagedHelmet` và `MetalRoughSpheres` đúng hình, và xuất rồi mở lại không mất map nào.

### B2. Bộ UV thứ hai và `KHR_texture_transform`

**Hiện nay.** `GltfMeshReader` chỉ đọc `TEXCOORD_0`; `LoadTexture` cảnh báo rồi vẽ bằng UV gốc (`GltfSceneImporter.cpp:318`, `:320`). `GltfTextureInfo` đã giữ đủ `TexCoord` và `Transform`.

**Cần làm.** Thêm bộ UV thứ hai vào `MeshData` và số bộ UV cùng transform cho từng texture của vật liệu, rồi ghi lại khi xuất.

**Bẫy.** Engine dùng V ngược với file (`1 - V`), nên offset, góc xoay và tỉ lệ phải đổi theo. Test đang khẳng định hai cảnh báo này ở `test_engine_logic.cpp:2042-2044`.

**Xong khi.** `MultiUVTest`, `TextureTransformTest`, `TextureTransformMultiTest` đúng.

### B3. Skin

**Hiện nay.** Chỉ đếm và cảnh báo (`GltfSceneImporter.cpp:176`). Cần có A2 trước.

**Cần làm ở importer.** Đọc `skins`, `inverseBindMatrices`, `JOINTS_0`, `WEIGHTS_0`; xuất ngược lại. Phần skinning trong shader, kể cả shader bóng, cần thiết kế riêng.

**Bẫy.**

- `MeshTangentGenerator::DuplicateVertex` nhân đôi đỉnh nhưng chỉ chép vị trí, UV, màu và normal. Thêm thuộc tính mới vào `MeshData` mà quên chỗ này thì mảng khớp xương lệch với đỉnh.
- `GltfMeshReader` bỏ đỉnh không dùng và tách đỉnh khi file thiếu normal: thuộc tính mới phải đi cùng.
- Khớp xương là node, nên yêu cầu tên không trùng ở A2 cũng áp dụng.

**Xong khi.** `SimpleSkin`, `RiggedSimple`, `RiggedFigure`, `CesiumMan`, `Fox`, `BrainStem`, `RecursiveSkeletons` đúng.

### B4. Morph target

`GltfReader.cpp:275` chỉ ghi nhận là có. Cần đọc các mảng chênh lệch, `weights` của mesh và node, và channel `weights` của animation; engine cần một thuộc tính animate được cho trọng số. Bẫy nhân đôi đỉnh giống B3. Xong khi `SimpleMorph`, `AnimatedMorphCube`, `MorphPrimitivesTest`, `MorphStressTest` đúng.

### B5. Điểm và đường

Importer bỏ và cảnh báo (`GltfSceneImporter.cpp:262`), vì renderer chỉ vẽ tam giác. `SceneImportMixedPrimitives` và `SceneImportWithoutTriangles` đang khẳng định việc bỏ này. Xong khi `MeshPrimitiveModes` và `PrimitiveModeNormalsTest` đúng.

### B6. Giữ tên vật liệu

`ImportedMaterial` không có tên, và component vật liệu cũng không, nên xuất ra không còn tên. Cần một trường tên ở `MeshMaterialComponent` hoặc `IMaterialData`, rồi nối ở cả hai importer, `ModelNodeBuilder`, `NodeTreeReader` và exporter.

## 5. Nhóm C: cần thêm thư viện

Phải có chủ repo đồng ý trước khi thêm. Giấy phép đã xem trên GitHub ngày 2026-12-22.

| Tính năng | Hiện nay | Thư viện | Giấy phép |
|---|---|---|---|
| Draco (`KHR_draco_mesh_compression`) | Từ chối file nếu bắt buộc | [google/draco](https://github.com/google/draco) | Apache-2.0 |
| Meshopt (`EXT_meshopt_compression`, `KHR_meshopt_compression`) | Từ chối file nếu bắt buộc | [zeux/meshoptimizer](https://github.com/zeux/meshoptimizer) | MIT |
| Ảnh WebP (`EXT_texture_webp`) | Từ chối file nếu bắt buộc; nếu không thì dùng ảnh PNG/JPEG dự phòng, không có thì bỏ texture và cảnh báo | [libwebp](https://github.com/webmproject/libwebp) | BSD-3-Clause |
| Ảnh KTX2 (`KHR_texture_basisu`) | Như WebP | [basis_universal](https://github.com/BinomialLLC/basis_universal) | Apache-2.0 |

Bộ mẫu đang có trên máy không có file nào bắt buộc dùng bốn thứ này, nên muốn làm phải tìm thêm file để kiểm.

## 6. Không làm, và giới hạn đã chấp nhận

- **Vật liệu mở rộng** (transmission, volume, clearcoat, sheen, iridescence, anisotropy...): ngoài phạm vi của `BAN-GIAO-GLTF.md`. File vẫn mở được.
- **Skybox và script:** glTF không có chỗ chứa. Muốn lưu trọn cảnh thì cần định dạng dự án riêng, không phải glTF.
- **Ambient, specular, specular map của Phong** nằm trong `extras.InputProcessor`, nên chương trình khác không thấy. Hết ý nghĩa khi có B1.
- **Tầm đèn** từ 1000 m trở lên được ghi là không giới hạn.
- **Mesh không có normal** được vẽ không chiếu sáng trong engine, nhưng được chiếu sáng sau khi xuất rồi mở lại.
- **`.bin` và ảnh cũ** của một cảnh cùng tên bị thay mà không hỏi riêng; hộp thoại chỉ hỏi về file chính.

## 7. Quyết định cần chủ repo trả lời

| # | Câu hỏi | Đề nghị |
|---|---|---|
| 1 | Có báo khi file mất map PBR không, trong lúc chờ B1? Luật hiện tại trong `CLAUDE.md` nói không, nên đổi là phải sửa luật | Có, một cảnh báo cho mỗi file |
| 2 | Mở model có animation thì tự phát không? | Không: tắt Play On Start, người dùng bấm Play. Đang phát thì không sửa tay transform được |
| 3 | `CUBICSPLINE`: lấy mẫu thành key `LINEAR`, hay thêm tangent vào `Keyframe`? | Lấy mẫu, vì chỉ 1 trên 113 file dùng |
| 4 | Xuất riêng một node: giữ vị trí trong cảnh hay đưa về gốc tọa độ? | Giữ vị trí trong cảnh |
| 5 | Có thêm thư viện nào ở mục 5 không? | Chưa, cho tới khi gặp file thật cần |

## 8. Thứ tự đề xuất

1. A1 đến A7 (đã xong).
2. B1 và B2, khi phiên renderer xong phần shader.
3. B3, B4 (cần một thiết kế riêng), rồi các việc còn lại.

## 9. Luật và cách kiểm

**Luật riêng của việc này** (ngoài `CLAUDE.md`):

- Không push, không mở PR, không tải file, không thêm thư viện khi chủ repo chưa đồng ý.
- Thứ gì bị bỏ phải có trong `Warnings`; file không ghi đúng được thì không ghi.
- Mỗi trường mới của `ImportedMaterial`, `ImportedMesh`, `ImportedLight`, `ImportedCamera`, `ImportedAnimation` phải ghi được và đọc lại được.
- `CLAUDE.md` đang liệt kê skin, morph target, điểm và đường là thứ importer bỏ qua. Làm xong việc nào thì sửa câu đó, kèm `claude-changelog.md`, trong commit riêng.

**Lệnh** (x64 Developer PowerShell, đã đặt `VCPKG_ROOT`):

```powershell
cmake --build --preset vcpkg-debug
```

```powershell
ctest --preset vcpkg-debug
```

```powershell
build/vcpkg-debug/test_engine_logic Gltf
```

**Test liên quan:** `Gltf*`, `NodeTree*`, `SceneImport*` trong `test_engine_logic`; `ModelImport*` và `ModelExport*` trong `test_editor`.

**Công cụ tạm trên máy.** Các file này nằm trong thư mục tạm, có thể bị dọn, và không thuộc repo:

- 113 model mẫu: `C:\Users\kotex\AppData\Local\Temp\claude\s\232716366448\scratchpad\khronos-assets\Models`. Nguồn và commit ghi ở mục 7 của `BAN-GIAO-GLTF.md`.
- Chương trình đọc, so với Assimp, xuất rồi đọc lại cả bộ mẫu: `C:\Users\kotex\AppData\Local\Temp\claude\s\741373021630\scratchpad\khronos\check.cpp`, chạy bằng `run.ps1 -Build` cạnh đó.
- glTF Validator: `C:\Users\kotex\AppData\Local\Temp\claude\s\741373021630\scratchpad\validator-dl\unpacked\gltf_validator.exe`. Chạy với một thư mục thì nó kiểm mọi file glTF trong đó.
