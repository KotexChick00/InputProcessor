# claude-changelog.md

Ghi lại mọi thay đổi của luật trong `CLAUDE.md` theo từng commit, để biết một luật được thêm ở đâu, đổi ở đâu và đổi từ gì sang gì.

## Cách ghi (cũng là một luật của `CLAUDE.md`)

- Mỗi commit làm thay đổi `CLAUDE.md` (thêm, đổi hoặc bỏ một luật) phải thêm một mục vào file này **trong cùng commit**.
- Mỗi mục có: loại thay đổi, commit gốc của luật (commit đã thêm luật đó), và bảng so sánh **Trước** (commit đang có luật) với **Sau** (commit đổi luật).
- Trước khi thêm một luật, đối chiếu nó với các luật khác. Luật nào mâu thuẫn thì sửa ngay trong cùng thay đổi và ghi vào mục đó.
- Thay đổi luật là một commit riêng gồm `CLAUDE.md` và `claude-changelog.md` cùng nhau, tách khỏi commit code của tính năng. Commit code làm trước, sau khi đã build và test; commit luật làm sau.
- Thay đổi chỉ là mô tả (không đổi luật) vẫn ghi, nhưng đánh dấu là "mô tả".
- Mục mới nhất nằm trên cùng, trong các mục chi tiết lẫn bảng tra nhanh (bảng xếp theo lần thay đổi gần nhất).
- Mỗi lần viết "commit này" (trong mục, bảng hay câu; không tính khi chỉ nhắc tới chính cụm từ đó trong dấu ngoặc kép), phải kèm hash ngay sau, dạng `commit này (`abc1234`)`. Một commit không chứa được hash của chính nó, nên lúc viết thì ghi `commit này (hash chờ điền)`; ngay sau khi commit xong, làm một commit nhỏ chỉ thay `hash chờ điền` bằng hash thật. Commit điền hash không đổi luật, không cần mục riêng và không được viết "commit này".

## Bảng tra nhanh: luật nào được thêm ở đâu, đổi ở đâu

| Luật (xếp theo lần thay đổi gần nhất, mới nhất trên cùng) | Thêm ở | Đổi ở |
|---|---|---|
| Phần của cửa sổ Editor kiểm được tự động thì đặt trong application theo chủ đề ở `tests/wx_integration/editor/` (mục "Build & test") | commit này (`074f84a`) | commit này (`889c2ec`) (thêm `EditorSceneApplication` cho những gì đổi hoặc không được đổi cảnh), commit này (hash chờ điền) (chia theo chủ đề: thêm application cho camera, field, Hierarchy, hộp thoại file) |
| Test nằm trong folder con theo chủ đề: `tests/engine_logic/`, `core/`, `animation/`, `editor/`, `wx_integration/`; phần dùng chung cả folder ở gốc folder đó; mỗi chủ đề một tệp, thêm test vào danh sách của tệp (mục "Build & test") | `5ba8329` (khi đó chỉ `test_engine_logic`) | commit này (`a8935dc`), commit này (`ae1246d`) (folder con theo chủ đề) |
| OBJ: `.obj` đọc bằng `ObjSceneImporter`; reader và writer chỉ biết byte hoặc chữ và `ObjDocument`/`ObjMaterial`; mỗi `o` (không có thì `g`) một node; `map_Bump` ảnh màu là normal map, ảnh xám thì không; 1 đơn vị là 1 m, Y up; exporter chỉ giữ hình khối, tên node và vật liệu, làm sạch tên, nêu thứ bị bỏ qua `FindDropped`; giữ `ObjImport*`, `ObjExport*`, `MetallicRoughness*`, `ModelExport*`, `ModelImport*` đạt (mục "Design principle") | commit này (`c18cb28`) | commit này (`fa78c14`) (chỉ số `vt`, `vn` không trỏ tới đâu không còn làm file bị từ chối), commit này (`560f581`) (thêm: byte NUL cuối file, dòng `v` hỏng không từ chối file, tên trong dấu nháy, gộp node và giới hạn entity, `norm` cho normal map xám, báo tangent) |
| STL: binary khi cỡ đúng `84 + 50n`, đơn vị mét trừ file do engine ghi, exporter nêu thứ bị bỏ qua `FindDropped`; exporter chọn qua `SceneExporterFactory` và ghi qua `PendingFiles`; giữ `StlImport*`, `StlExport*` đạt (mục "Design principle") | commit này (`0f28683`) | commit này (`d76c88e`) (thêm: `HoldsScene`, mesh skin đặt đỉnh theo khớp, không đánh dấu đã lưu), commit này (`d435ea0`) (gộp mesh chuyển sang `MeshFlattener`, dùng chung với PLY), commit này (`c18cb28`) (exporter không giữ cả cảnh gồm thêm OBJ, không nhận `MeshExportOptions`), commit này (`560f581`) (thêm: `GetCompanionNames`, Editor hỏi trước khi ghi đè file đi kèm) |
| glTF/GLB đọc bằng `GltfSceneImporter`, định dạng khác bằng Assimp; chọn qua `SceneImporterFactory`; giữ `Gltf*` đạt (mục "Design principle") | commit này (`9471549`) | commit này (`19c9264`) (nêu rõ thứ gì có cảnh báo), commit này (`6c8106e`) (animation của node, camera và scene được chọn không còn bị bỏ), commit này (`0a9c9c1`) (vật liệu glTF giữ đủ metallic, roughness, occlusion, emissive; chỉ file dùng Phong mới bỏ occlusion và emissive), commit này (`5ba8329`) (importer Assimp cũng ghi `Warnings`), commit này (`6020a0d`) (map độ trong suốt, gồ ghề, phát sáng mà importer Assimp bỏ cũng có cảnh báo), commit này (`074f84a`) (thêm: màu phát sáng cũng có cảnh báo), commit này (`600a5f5`) (skin không còn bị bỏ; chỉ phần skin không đọc được mới cảnh báo), commit này (`f5ab05c`) (thêm: skin có inverse bind matrix không affine cũng bị bỏ kèm cảnh báo), commit này (`eae1b63`) (importer Assimp đọc camera, animation, skin và emissive; map emissive của specular-glossiness được đọc), commit này (`0f28683`) (thêm: `.stl` đọc bằng `StlSceneImporter`; file importer của engine từ chối không thử lại bằng Assimp), commit này (`d435ea0`) (thêm: `.ply` đọc bằng `PlySceneImporter`), commit này (`c18cb28`) (thêm: `.obj` đọc bằng `ObjSceneImporter`) |
| Skinning: `Skin` dùng chung, `SkinPose` là nguồn vị trí duy nhất của mesh skin, location 5/6, `JointBlock` binding 1, 256 khớp; giữ `SkinPose*`, `GltfImportSkin*`, `GltfExportSkin`, `ViewportPickerSkinned`, `SelectionBoundsSkinned`, `ModelImportSkin`, `SceneHistorySkin`, `SkinningApplication` đạt (mục "Design principle") | commit này (`600a5f5`) | commit này (`eae1b63`) (không còn chỉ cho glTF; giữ thêm `SceneImportSkin*`), commit này (`d76c88e`) (thêm: định dạng chỉ giữ hình khối ghi mesh theo khớp), commit này (`c18cb28`) (nêu STL, PLY, OBJ ghi mesh theo khớp) |
| Màu của vật liệu: Phong tính trên màu đã mã hóa, PBR tính tuyến tính rồi mã hóa ở cuối shader; texture mang không gian màu; cả hai không chia cho π (mục "Design principle") | commit này (`0a9c9c1`) | commit này (`5ba8329`) (thêm: cách lấy mẫu cũng thuộc khóa của cache texture, importer đưa nó vào `CreateTexture`), commit này (`eae1b63`) (thêm: ngoại lệ ghép map metallic và roughness, tối đa 16384 pixel), commit này (`c18cb28`) (ngoại lệ tự đọc ảnh gồm thêm `ObjSceneImporter`, cả map bump; packer ở `Formats/` và tách được ảnh ghép) |
| PBR đứng cạnh Phong: vật liệu glTF là `PbrMaterialData`, định dạng khác là PBR khi file có metallic hoặc map metalness/roughness, còn lại và vật liệu tạo trong Editor là `PhongMaterialData`; hai shader dùng chung GLSL về đèn, bóng, normal map (mục "Design principle") | commit này (`0a9c9c1`) | commit này (`5ba8329`) (`Shading` là variant, trường chung ở `BaseLitMaterialData`), commit này (`eae1b63`) (định dạng khác là PBR khi có metallic hoặc map metalness/roughness; emissive nằm riêng ở mỗi loại; giữ thêm `SceneImportPbr*`, `MetallicRoughnessPack`), commit này (`c18cb28`) (thêm: OBJ là PBR khi có `Pm`, `map_Pm` hoặc `map_Pr`) |
| Mô tả Editor (mục "Build & test") | `8456413` | commit này (`01c8307`) (mô tả: `SkyboxInspector`, panel Lighting, kéo thả file để mở model), commit này (75fa6c3) (mô tả: `ImportModel` đăng ký texture của model vào `TextureLibrary`), commit này (1064adc) (mô tả: panel Lighting có tone mapping và phơi sáng của camera Editor), commit này (`9471549`) (mô tả: File > Export Scene, `TextureOrigin`), commit này (`6c8106e`) (mô tả: Export Selected Node, chọn scene), commit này (`0a9c9c1`) (mô tả: `MaterialInspector` có ô cho PBR, `DisplayColor`, texture nạp theo không gian màu), commit này (`5ba8329`) (mô tả: vị trí ô trên đồ thị theo `AnimatorState::Id`, `ModelTexture`), commit này (`600a5f5`) (mô tả: inspector chỉ đọc của skin trả `CanAdd()` false), commit này (`0ca7869`) (mô tả: pan đồ thị animator bằng Alt + chuột trái), commit này (`56475cf`) (thêm: component không tắt được thì inspector trả `CanDisable()` false, panel không hiện ô Enabled), commit này (`0f28683`) (mô tả: File > Export ghi được STL qua `SceneExporterFactory`), commit này (`d435ea0`) (mô tả: File > Export ghi được PLY; fixture `stl/`, `ply/`), commit này (`c18cb28`) (mô tả: File > Export ghi được OBJ) |
| PLY: `.ply` đọc bằng `PlySceneImporter`; reader và writer chỉ biết byte và `PlyDocument`; đơn vị mét trừ file do engine ghi; exporter ghi vị trí, normal, UV, màu đỉnh, nêu thứ bị bỏ qua `FindDropped`; giữ `PlyImport*`, `PlyExport*` đạt (mục "Design principle") | commit này (`d435ea0`) | chưa có |
| Định dạng engine tự đọc, ghi ở `Domain/Model/Formats/<Format>/`; `Domain/Model/Fallback/Assimp/` chỉ là fallback (mục "Design principle", "Model importers") | commit này (`1e66cd6`) | chưa có |
| Animation, camera của file model và node ẩn của glTF: `ImportedScene` chỉ giữ dữ liệu thô, model mở ra không tự phát, kiểu nội suy bên kia không có thì lấy mẫu thành key tuyến tính, `visible: false` tắt mesh và đèn của cả cây con (mục "Design principle") | commit này (`6c8106e`) | commit này (`eae1b63`) (animation và camera của mọi định dạng; importer Assimp không lấy mẫu; giữ thêm `SceneImportCamera*`, `SceneImportAnimation*`) |
| Vệt sáng của vật liệu Phong lấy từ file, chỉ giữ mặc định khi file không có (mục "Design principle", "Phong and PBR materials") | commit này (`074f84a`) | commit này (`eae1b63`) (mô tả: `ReadHighlight` chuyển sang `AssimpMaterialReader`) |
| Importer mới không dùng `FlipUVs`; texture có đường dẫn gãy tìm theo tên file (mục "Design principle") | commit này (`ff57e6d`) | commit này (48e12ec) (thêm: `aiProcess_GlobalScale` đổi độ dài sang mét), commit này (`9471549`) (áp cho cả hai importer: `GltfMeshReader` đổi V thành `1 - V`; `ResolveTexturePath` thành `TexturePathResolver::Resolve`), commit này (`6020a0d`) (thêm: tên không phải UTF-8 đọc theo Latin-1; mesh dùng bộ UV đầu tiên có dữ liệu), commit này (`eae1b63`) (thêm: camera của FBX và COLLADA được đổi sang mét trong importer) |
| Animation (`Systems/Animation/`), `AnimationSystem` chạy sau `ScriptSystem`, `AnimatorComponent::SetParameter` (mục "Core architecture") | commit này (b038bbf) | commit này (`6c8106e`) (mô tả: xuất glTF giữ được track vị trí, góc xoay và tỉ lệ), commit này (`0a9c9c1`) (mô tả: thuộc tính `Material` của cả Phong và PBR), commit này (`6020a0d`) (mô tả: crossfade đang chạy được giữ khi controller đổi), commit này (`eae1b63`) (mô tả: `Material.Emissive` dùng cho cả hai loại vật liệu) |
| Mesh ngoài khung nhìn của camera chính không được vẽ, trừ mesh có shader riêng; bóng của nó vẫn vẽ; giữ `ViewFrustum` và `CullingApplication` đạt (mục "Core architecture", Renderer) | commit này (`2877ca2`) | chưa có |
| Mô tả Renderer (mục "Core architecture") | `a2f09f9` | commit này (`01c8307`) (mô tả: skybox, bóng, framebuffer tách ba loại, depth không stencil), commit này (0b64af1) (mô tả: vật MASK chỉ đổ bóng phần đặc), commit này (6b665bf) (mô tả: framebuffer độ sâu có stencil tùy chọn), commit này (1064adc) (mô tả: mọi đèn của `LightBlock` đều có chỗ cho bóng, atlas và mảng cubemap nở theo số đèn, `LightFrustum`, texture unit 14–15, phơi sáng và tone mapping), commit này (`0a9c9c1`) (mô tả: vật liệu tự chọn shader dựng sẵn Phong hay PBR, cả hai biên dịch theo từng kiểu lọc bóng), commit này (`2877ca2`) (mô tả: `LightFrustum` thành `ViewFrustum`, frustum culling) |
| Cảnh có skybox thì ánh sáng của nó thay ambient trên vật liệu PBR (split-sum), vật liệu đó không nhận đèn mặc định; giữ `IrradianceSH`, `BrdfLut`, `HdrPanoramaFaces`, `EnvironmentApplication` đạt; texture unit 12, 13 của môi trường (mục "Core architecture", Renderer và Colors of the materials) | commit này (`117b4d6`) | chưa có |
| Vật liệu có alpha cutoff dùng alpha-to-coverage khi vẽ đa mẫu; giữ các kiểm tra cutout của `MsaaApplication` đạt (mục "Core architecture", Material alpha) | commit này (`bc62fea`) | chưa có |
| MSAA: cảnh vẽ vào `IFrameMultisampleBuffer` rồi resolve ra cửa sổ; giữ `MsaaApplication` và `ShadowMapFailureApplication` đạt (mục "Core architecture", Renderer) | commit này (`41ad73c`) | chưa có |
| Thuộc tính chỉ là dạng khác của giá trị component đang giữ thì nối bằng `SetStored`; phần component giữ mà giá trị đó không nói được thì nối bằng `SetCompanion` (mục "Core architecture", Animation, Properties) | commit này (`44ac7ff`) | commit này (`3562788`) (thêm: `SetCompanion`) |
| Bóng đèn Directional là cascaded shadow maps: mỗi đèn một ô atlas cho mỗi cascade, ô nhỏ lại khi atlas vượt 16384 texel; giữ `ShadowCascade*` và `CascadedShadowApplication` đạt (mục "Core architecture", Renderer) | commit này (`7e8a5c3`) | chưa có |
| Xem animation không sửa cảnh: animator nhớ giá trị cũ và `Stop()` trả lại; Editor dừng animator trước khi xuất hoặc đổi cha của node (mục "Core architecture", Animation; mục "Build & test", "Editor") | commit này (`889c2ec`) | commit này (`44ac7ff`) (thêm: Undo và Redo cũng dừng animator; lần chốt tạm gỡ tư thế bằng `SwapSceneValues`), commit này (`56fbba4`) (thêm: nhiều animator dùng chung một giá trị nhớ) |
| Undo và Redo là `Editor/History`: so cảnh với bản ghi, không giữ con trỏ node hay `EntityID` trần, không include wx, `Panels`, `Window`, `EditorApplication` (mục "Build & test", "Editor") | commit này (`44ac7ff`) | chưa có |
| Loại component mới, hoặc trường mới của component, vật liệu, controller hay clip, phải có trong bản ghi của lịch sử (mục "Build & test", "Editor") | commit này (`44ac7ff`) | chưa có |
| Đổi tên hoặc đổi cha của node đi qua `TrackTargets` (mục "Build & test", "Editor") | commit này (`44ac7ff`) | chưa có |
| Giữ một entity để dùng sau thì giữ `ECS::Actor`, không giữ `EntityID` trần (mục "Core architecture", ECS) | commit này (`44ac7ff`) | chưa có |
| Chỗ sửa cảnh kết thúc bằng một lần chốt có tên (`CommitEdit`); chỉ hỏi trước khi bỏ một cảnh đã đổi (mục "Build & test", "Editor") | commit này (`889c2ec`) | commit này (`44ac7ff`) (`MarkSceneChanged()` không còn; ghi giá trị trước rồi mới chốt, mỗi lần chốt là một bước Undo) |
| Panel Animator/Animation; node phải báo `NodeRemoving` trước khi bị hủy, panel giữ animator bằng `AnimatorSelection` (mục "Editor") | commit này (b038bbf) | commit này (`5ba8329`) (thêm: mỗi loại đối tượng được chọn một lớp inspector, dùng chung `NoAnimatorPage`), commit này (`44ac7ff`) (thêm: Undo và Redo cũng báo `NodeRemoving`, qua `SceneHistory`) |
| Test Animation có executable riêng `test_animation`; `AnimationEditing`, `AnimatorSelection` là nguồn Editor của `test_editor` (mục "Build & test") | commit này (b038bbf) | commit này (`5ba8329`) (mô tả: thêm `AnimatorGraphLayout`), commit này (`44ac7ff`) (mô tả: thêm `TrackTargets`) |
| `test_editor` là nơi đặt logic Editor | `b17b4b4` | `013afc2` (mô tả: thêm `ModelImport`, `NodeBounds`), commit này (`9471549`) (mô tả: thêm `ModelExport`), commit này (`44ac7ff`) (mô tả: thêm `Editor/History`) |
| Node mới nằm ở gốc cảnh, preset có tỉ lệ 1 (mục "Build & test", "Editor") | commit này (`889c2ec`) | chưa có |
| Ô của Inspector ghi vào node đã điền vào lưới, không ghi vào node đang chọn (mục "Build & test", "Editor") | commit này (`074f84a`) | chưa có |
| Giới hạn số đèn chỉ viết ở `LightData.hpp`, shader nhận qua macro cùng tên (mục "Core architecture", Renderer) | commit này (`6020a0d`) | chưa có |
| Ô của lưới property gắn với `PropertyEdit` khi tạo, không tìm lại theo tên; chỉ `PropertyGridRebuilder` hoãn việc dựng lại lưới (mục "Build & test", "Editor") | commit này (`5ba8329`) | chưa có |
| Cách chạy từng nhóm test (`test_engine_logic` có bộ lọc tên) | có sẵn (comment tạm lời gọi trong `main()`) | commit này (`ec89b12`), commit này (`5ba8329`) (test của `test_engine_logic` nằm trong `tests/engine_logic/`, mỗi file có danh sách riêng) |
| Alpha của material: importer đọc `alphaMode`, blending chỉ cho `Blend`, `Mask` dùng `AlphaCutoff` trong shader (mục "Design principle") | commit này (`bcf8795`) | commit này (`01c8307`) (mô tả: thêm `alpha_modes_mask.gltf`), commit này (0b64af1) (thêm: shader độ sâu của bóng cũng discard theo `AlphaCutoff`), commit này (`0a9c9c1`) (áp cho cả `PbrMaterialData`; loại vật liệu mới phải có `ApplyShadowMaterial`), commit này (`5ba8329`) (`BaseLitMaterialData` cài sẵn `ApplyShadowMaterial`) |
| Xuất glTF: thứ không ghi được phải có cảnh báo, trường mới phải được cả exporter ghi và importer đọc, xuất lỗi thì file cũ còn nguyên (mục "Design principle") | commit này (`9471549`) | commit này (`19c9264`) (thêm: không ghi đè ảnh nguồn đang dùng), commit này (`6c8106e`) (thêm: `ImportedCamera`, `ImportedAnimation`; node xuất riêng giữ đúng chỗ trong cảnh), commit này (`0a9c9c1`) (thêm: vật liệu Phong luôn ghi khối trong `extras.InputProcessor`) |
| Normal map: quy ước tangent, `MeshTangentGenerator`, không dùng `aiProcess_CalcTangentSpace` (mục "Design principle") | commit này (f99313f) | commit này (`9471549`) (thêm: glTF không có normal thì tính normal phẳng và bỏ tangent của file), commit này (`0a9c9c1`) (áp cho cả shader PBR) |
| Quy ước đặt tên/định dạng/namespace ("Coding rules") | `ffcf4ad` (AnTruong204) | `013afc2` (làm rõ phạm vi theo thư mục), commit này (`e49c6b4`) (thêm: tên hằng số theo thư mục), commit này (`eb23cf5`) (thêm: clang-format cho mọi module, giới hạn 120 cột, file cũ chỉ định dạng dòng vừa sửa) |
| Chạy `tools/tidy.ps1` trước khi commit, chỉ sửa dòng vừa đổi, `NOLINT` ghi tên check và lý do (mục "Coding rules") | commit này (`e49c6b4`) | chưa có |
| Đơn vị đo theo SI: mét, giây, radian, candela, lux; ô số mới của Editor phải có `PropertyUnit` (mục "Design principle") | commit này (48e12ec) | chưa có |
| `main()` của mọi executable test gọi `ExitOnFailure()` trước tiên (mục "Build & test") | commit này (1064adc) | chưa có |
| Đèn nhập từ file: góc nón là nửa góc, FBX phải chia đôi; `range` của glTF đọc từ metadata (mục "Design principle") | commit này (1064adc) | commit này (`9471549`) (đọc thẳng từ file glTF, thêm `ImportedLight::Intensity`) |
| Mô tả vị trí fixture test: hai nhóm `models/<định dạng>/` và `features/` (mục "Build & test", "Design principle") | commit này (0215165) | commit này (1064adc) (mô tả: thêm `features/fbx/`) |
| Danh sách thư viện phụ thuộc (mục "Build & test") | `ffcf4ad` | commit này (f99313f) (mô tả: thêm MikkTSpace), commit này (`9471549`) (mô tả: thêm RapidJSON) |
| Ô thống kê khung hình và thời gian nạp model của Editor (mục "Build & test", "Editor") | commit này (b5c91cd) | chưa có |
| Không dựng lại property grid sau khi một ô combo (`AddEnum`) đổi (mục "Build & test", "Editor") | commit này (`b6e0626`) | chưa có |
| Mô tả vòng lặp `Application` (mục "Core architecture") | `ffcf4ad` | commit này (`01c8307`) (mô tả: bước FixedUpdate; ghi lỗi đã biết của `dt`), commit này (`37ff1e3`) (mô tả: bỏ lỗi đã biết, `dt` là thời gian thật, thêm `GetFixedRemainder()`) |
| Sửa code ảnh hưởng test thì viết test tạm `_temp_<WhatItChecks>`, xác nhận rồi mới sửa test gốc | `ec89b12` | commit này (`01c8307`) (tên `_temporary` thành `_temp_<WhatItChecks>`, chạy nhóm bằng bộ lọc `_temp_`) |
| Commit luật tách riêng khỏi commit code | `013afc2` | commit này (`ec89b12`) (thêm: không commit test `_temporary`), commit này (`01c8307`) (mô tả: `_temporary` thành `_temp_`) |
| Ghi chú điều kiện chạy `wx_integration`: cần display và OpenGL 4.1 (mục "Build & test") | `ffcf4ad` | commit này (`21ee250`) (mô tả: OpenGL 3.3 thành 4.1) |
| Ghi chú về target build: không có target `InputProcessor`, các target có thật và test (mục "Build & test") | `ffcf4ad` | commit này (`b0eff0d`) (mô tả: bỏ nói README nhắc target, thêm `Editor` và bốn test) |
| Ngoại lệ "đường import cũ" cho luật không thêm đường song song | `013afc2` | commit này (`ec89b12`) (bỏ phần nói về code chết), commit này (`b0eff0d`) (mô tả: `DomainDemo` không còn dùng đường cũ), commit này (`9471549`) (mô tả: code mới đi qua `SceneImporterFactory`) |
| Mỗi "commit này" trong changelog phải kèm hash; hash điền bằng commit nhỏ riêng | commit này (`753852b`) | chưa có |
| Đổi luật phải ghi vào `claude-changelog.md` | `013afc2` | `ec89b12` (thêm thứ tự), commit này (`753852b`) (thêm hash) |
| Không mang lại lớp viewer của `master` (`Domain/Scene/*`) | `ba81bb0` | commit này (`ec89b12`) (lớp đó đã bị gỡ khỏi repo) |
| Tôn trọng thiết kế gốc của nhánh AnTruong-Claude (mục "Design principle") | `ba81bb0` | `013afc2`, commit này (`ec89b12`) |
| Editor chỉ chạm hệ thống ở `TextureLibrary` (sau đó thêm `GridGizmo`) | `58d28d1` (AnTruong204) | `013afc2` (ghi rõ `ImportModel` đi qua `TextureLibrary`) |
| Chỉ Editor (tool) được dùng `SystemManager::GetSystem<T>()` | `ba81bb0` | `013afc2` (giới hạn vào đúng hai chỗ) |
| Phân tầng `Core/` ← `Domain/` ← `Editor/` | `ba81bb0` (khi đó chỉ có `Core/`, `Domain/`, Editor là tool trên `Core/`) | `013afc2`, commit này (`9471549`) (Editor được dùng `Domain/` ở thêm một chỗ: `ModelExport`; header chung cũng không được chứa RapidJSON) |

---

## commit này (hash chờ điền): test của Editor chia theo chủ đề trong `wx_integration/editor/`

Loại: **đổi luật** (mục "Build & test"). Luật gốc: `074f84a`, đổi gần nhất ở `889c2ec`.

Commit code đi kèm (làm trước): `a6007f7`.

| | Trước (`889c2ec`) | Sau (commit này (hash chờ điền)) |
|---|---|---|
| Kiểm tự động một phần của cửa sổ Editor | `EditorWindowApplication` (panel, camera) hoặc `EditorSceneApplication` (đổi cảnh) | application theo chủ đề trong `tests/wx_integration/editor/`: thêm `EditorCameraApplication`, `EditorFieldsApplication`, `EditorHierarchyApplication`, `EditorFileDialogApplication`; nêu cả `EditorCommandApplication` |
| `test_wx_integration` chạy gì của Editor (mô tả) | `EditorWindowApplication`, `EditorSceneApplication` | các application của `wx_integration/editor/`; những application chạy theo từng bước dùng chung `EditorTestApplication` |

Đối chiếu: luật "mỗi lớp `*Application` một file" và "file mới vào folder con theo chủ đề" không đổi; các luật nêu `EditorSceneApplication` phải đạt vẫn giữ.

---

## commit này (`ae1246d`): test xếp vào folder con theo chủ đề

Loại: **đổi luật** (mục "Build & test"). Luật gốc: `5ba8329`, đổi gần nhất ở `a8935dc`.

Commit code đi kèm (làm trước): `5b5a978`.

| | Trước (`a8935dc`) | Sau (commit này (`ae1246d`)) |
|---|---|---|
| Vị trí file test trong `engine_logic/`, `core/`, `animation/`, `editor/` | nằm thẳng trong folder | trong folder con theo chủ đề (`engine_logic/`: theo định dạng hay lĩnh vực; ba folder còn lại: theo phần mã nguồn được test) |
| Phần dùng chung | trong folder | chung cả folder ở gốc folder, chung một chủ đề ở folder con |
| `wx_integration/` | các ứng dụng nằm thẳng trong folder | `application/`, `editor/`, `renderer/` |
| File test mới | chưa nói đặt đâu | vào folder con của chủ đề đó |

Đối chiếu: luật `_temp_` (test tạm nằm cùng file với test gốc), bộ lọc theo tên và luật "mỗi lớp `*Application` một file" không đổi.

---

## commit này (`560f581`): sửa các lỗi nhỏ của OBJ, hỏi trước khi ghi đè file đi kèm

Loại: **đổi luật** (mục "Design principle": "OBJ", "Exporters"). Luật gốc: "OBJ" `c18cb28`, "Exporters" `0f28683`.

Commit code đi kèm (làm trước): `eece1e9`, `16e4e61`.

| | Trước (`fa78c14`) | Sau (commit này (`560f581`)) |
|---|---|---|
| Byte NUL ở cuối file | file bị từ chối | được bỏ qua; byte NUL chỗ khác vẫn từ chối |
| Dòng `v` thiếu số hoặc có chữ | file bị từ chối | giữ chỗ là đỉnh không hữu hạn, có cảnh báo, mặt dùng nó bị bỏ (`vt`, `vn` không đổi) |
| `+-1` làm chỉ số | được đọc như một số | không phải số nguyên, file bị từ chối |
| File chỉ có mặt dưới ba đỉnh | chưa nói (mã từ chối) | mở như file không có mặt |
| Cảnh quá `maxEntities` | chưa nói | gộp một node; vẫn quá thì từ chối |
| `vn` bằng 0 hay không hữu hạn | chưa nói (thay im lặng) | thay, một cảnh báo |
| Tên trong dấu nháy kép | chưa nói (không tìm thấy) | tìm không nháy khi không có file đúng tên đã ghi |
| `Ns` từ 0 trở xuống, `Tr` khi đã có `d` | chưa nói | nêu là bỏ im lặng |
| Ghi normal map là ảnh xám | chưa nói (`map_Bump`, mở lại bị bỏ) | `norm` |
| Tangent của mesh có normal map khi ghi OBJ | chưa nói (không cảnh báo) | `FindDropped` nêu |
| File, thư mục ghi cạnh file được chọn | chưa nói | exporter nêu ở `GetCompanionNames`; Editor hỏi trước khi ghi đè thứ đã có khi file được chọn là file mới hoặc tên không theo tên nó; giữ thêm `*ExportCompanionNames`, `ModelExportReplaced` |

Đối chiếu: "Model importers" (file bị importer của engine từ chối không thử lại bằng Assimp), "glTF export" và luật Editor về lịch sử không đổi.

---

## commit này (`fa78c14`): OBJ có chỉ số `vt`, `vn` không tồn tại vẫn mở được

Loại: **đổi luật** (mục "Design principle": "OBJ"). Luật gốc: `c18cb28`.

Commit code đi kèm (làm trước): `8ea50b2`.

| | Trước (`c18cb28`) | Sau (commit này (`fa78c14`)) |
|---|---|---|
| Mặt trỏ tới `vt` hoặc `vn` mà file không có | cả file bị từ chối (`ObjError`) | góc được đọc như không ghi chỉ số đó, cả file một cảnh báo |
| Chỉ số vị trí sai, chỉ số không phải số nguyên | cả file bị từ chối | không đổi |

Đối chiếu: các luật khác của "OBJ" (góc không có `vt`, `vn`) và "Model importers" không đổi.

---

## commit này (`c18cb28`): OBJ importer và exporter của engine

Loại: **thêm luật** (mục "Design principle": "OBJ") và **đổi luật** ("Model importers", "Exporters", "Phong and PBR materials", "Colors of the materials", "Skinning"), kèm mô tả (mục "Build & test", "Editor").

Commit code đi kèm (làm trước): `b5a3168`, `f7ca5c2`, `4656fde`, `7a0c977`, `77692ec`, `320b3a8`, `a3ff9af`, `b2c0ed7`, `a59806d`, `3cddd22`, `e72a6fa`.

| | Trước | Sau (commit này (`c18cb28`)) |
|---|---|---|
| File `.obj` | (`9471549`) đọc bằng Assimp | đọc bằng `ObjSceneImporter`, không qua Assimp |
| Đọc OBJ | chưa có | mỗi `o` (không có thì `g`) một node; `map_Bump` ảnh màu là normal map, ảnh xám thì không; 1 đơn vị là 1 m, Y up; thứ không đọc được cảnh báo, trừ danh sách bỏ im lặng |
| Ghi OBJ | chưa có | `.obj`, `.mtl`, ảnh trong `<tên>_textures/`; chỉ ghi mét, Y up; làm sạch tên để đọc lại đúng; thứ bị bỏ nêu qua `FindDropped`; giữ `ObjImport*`, `ObjExport*`, `MetallicRoughness*`, `ModelExport*`, `ModelImport*` đạt |
| Exporter không giữ cả cảnh (`HoldsScene` false) | (`d435ea0`) STL và PLY, chỉ giữ hình khối, nhận `MeshExportOptions` | thêm OBJ, giữ cả vật liệu, không nhận `MeshExportOptions` |
| Mesh skin khi xuất | (`d76c88e`) định dạng chỉ giữ hình khối ghi theo khớp | STL, PLY, OBJ ghi theo khớp |
| Ai quyết vật liệu là PBR | (`eae1b63`) `AssimpMaterialReader` | thêm `ObjSceneImporter`: có `Pm`, `map_Pm` hoặc `map_Pr` |
| Importer tự đọc file ảnh | (`eae1b63`) một ngoại lệ: `AssimpMaterialReader` ghép map metallic và roughness | hai ngoại lệ: ghép map (`AssimpMaterialReader`, `ObjSceneImporter`); `ObjSceneImporter` đọc map bump để biết là ảnh màu hay ảnh xám |
| `MetallicRoughnessPacker` | (`eae1b63`) `Domain/Model/Fallback/Assimp/`, chỉ ghép | `Domain/Model/Formats/`, ghép và tách, cùng giới hạn 16384 pixel |
| Map bị bỏ mà `AssimpSceneImporter` cảnh báo | (`6020a0d`) độ trong suốt, gồ ghề của vật liệu OBJ hoặc FBX | của vật liệu FBX (OBJ không còn qua Assimp) |
| Mô tả | Editor xuất glTF, STL hoặc PLY | xuất glTF, STL, PLY hoặc OBJ |

Đối chiếu: "Importer conventions" (file không ghi đơn vị thì 1 đơn vị là 1 m; tên không phải UTF-8 đọc theo Latin-1; không lật V) vẫn đúng. "Phong and PBR materials": OBJ theo cùng luật vệt sáng với `AssimpMaterialReader` khi có đủ `Ks` và `Ns`. "Material alpha", "Normal maps" không đổi.

---

## commit này (`d435ea0`): PLY importer và exporter của engine

Loại: **thêm luật** và **đổi luật** (mục "Design principle": "Model importers", "PLY", "STL", "Exporters"), kèm mô tả (mục "Build & test").

Commit code đi kèm (làm trước): `626d450`, `f727741`, `660e976`, `13afddb`, `939c5b8`, `194b5bc`, `6a9ed8f`, `adf37a3`.

| | Trước | Sau (commit này (`d435ea0`)) |
|---|---|---|
| File `.ply` | (`0f28683`) đọc bằng Assimp | đọc bằng `PlySceneImporter`, không qua Assimp |
| Đọc, ghi PLY | chưa có | `PlyReader`/`PlyWriter` chỉ biết byte và `PlyDocument`; đọc ASCII và binary, ghi binary little-endian; đơn vị mét trừ file do engine ghi; giữ `PlyImport*`, `PlyExport*`, `ModelExport*`, `ModelImport*` đạt |
| Gộp mesh của exporter hình khối | (`0f28683`) nằm trong `StlSceneExporter` | `MeshFlattener` và `MeshExportOptions`, STL và PLY dùng chung |
| Exporter chỉ giữ hình khối | (`d76c88e`) STL | STL và PLY |
| Mô tả | Editor xuất glTF hoặc STL; fixture `gltf/`, `glb/`, `fbx/` | xuất glTF, STL hoặc PLY; thêm `stl/`, `ply/` |

Đối chiếu: "Importer conventions" (file không ghi đơn vị thì 1 đơn vị là 1 m; không lật V) vẫn đúng, file do engine ghi được đổi ngược về mét như STL.

---

## commit này (`d76c88e`): xuất chỉ giữ hình khối và mesh skin

Loại: **đổi luật** (mục "Design principle": "Exporters", "Skinning").

Commit code đi kèm (làm trước): `7160145`.

| | Trước | Sau (commit này (`d76c88e`)) |
|---|---|---|
| Exporter chỉ giữ hình khối | chưa có | `HoldsScene` trả `false`: mesh skin được đặt đỉnh theo khớp (`SkinExport::Pose`), xuất không đánh dấu cảnh là đã lưu |
| Mesh skin có khớp ngoài phần xuất | (`9471549`) mọi lần xuất ghi mesh không skin (tư thế bind), kèm cảnh báo | chỉ glTF như vậy; định dạng chỉ giữ hình khối ghi theo khớp |

Đối chiếu: luật "vị trí của mesh skin có một nguồn là `SkinPose::Collect()`, gọi một lần mỗi lượt duyệt" vẫn đúng.

---

## commit này (`0f28683`): STL importer và exporter của engine

Loại: **thêm luật** (mục "Design principle": "STL", "Exporters") và **đổi luật** ("Model importers", "Importer conventions"), **đổi mô tả** (mục "Build & test", "Editor").

Commit code đi kèm (làm trước): `198f385`, `028156e`, `0fabdae`, `d74074a`, `a6b75ee`, `1c6c928`.

| | Trước | Sau (commit này (`0f28683`)) |
|---|---|---|
| Ai đọc `.stl` | (`9471549`) `AssimpSceneImporter`, như mọi định dạng không phải glTF | `StlSceneImporter` |
| Thử lại bằng Assimp | (`9471549`) chỉ nói file glTF bị từ chối thì không | file mà một importer của engine từ chối thì không |
| Quy ước STL | chưa có | binary khi cỡ đúng `84 + 50n`; đơn vị là mét trừ file do engine ghi; chỉ ghi binary; thứ bị bỏ nêu qua `FindDropped`; giữ `StlImport*`, `StlExport*`, `ModelExport*`, `ModelImport*` đạt |
| Chọn exporter, ghi file | chưa có | qua `SceneExporterFactory`, ghi qua `PendingFiles` |
| Mô tả File > Export | (`9471549`) `GltfSceneExporter` | `SceneExporterFactory`: glTF hoặc STL |

Đối chiếu: luật đơn vị "file không ghi đơn vị (OBJ, STL, PLY, 3DS) thì 1 đơn vị là 1 m" vẫn đúng; ngoại lệ là file STL do engine ghi, vì header của nó nêu đơn vị.

---

## commit này (`1e66cd6`): thư mục định dạng của engine và Assimp fallback

Loại: **thêm luật** và **đổi mô tả** đường dẫn (mục "Design principle", "Model importers").

Commit code đi kèm (làm trước): `27f110a`.

| | Trước | Sau (commit này (`1e66cd6`)) |
|---|---|---|
| Thư mục glTF | (`9471549`) `Domain/Model/Gltf/` | `Domain/Model/Formats/Gltf/` |
| Thư mục bộ đọc Assimp | `Domain/Model/Importers/AssimpModelImporter/` | `Domain/Model/Fallback/Assimp/` |
| Chỗ của định dạng engine tự làm | không quy định | `Domain/Model/Formats/<Format>/`; Assimp chỉ là fallback cho định dạng engine không hỗ trợ |

Đối chiếu: luật "file glTF mà importer từ chối không được thử lại bằng Assimp" vẫn đúng; fallback theo định dạng, không theo lỗi đọc.

---

## commit này (`eae1b63`): bộ đọc Assimp theo kịp bộ đọc glTF

Loại: **đổi luật** (mục "Design principle": "Model importers", "Animations, cameras and hidden nodes", "Importer conventions", "Phong and PBR materials", "Colors of the materials", danh sách test đi cùng, "Skinning") và **đổi mô tả** (mục "Core architecture", Animation).

Commit code đi kèm (làm trước): `f158ab5`, `a5ae810`, `30ea91e`, `f14680e`, `673bc51`, `5c3cb1b`, `8574c30`, `bfae9c0`, `7ca19dc`, `af07df7`.

| | Trước | Sau (commit này (`eae1b63`)) |
|---|---|---|
| Thứ importer bỏ kèm cảnh báo | (`9471549`, lần đổi gần nhất `f5ab05c`) ví dụ của `AssimpSceneImporter`: animation và skin của FBX, map trong suốt, gồ ghề, phát sáng và màu phát sáng của OBJ/FBX; không cảnh báo map occlusion và emissive của file glTF specular-glossiness | ví dụ: morph target, đèn ambient và area, map trong suốt và gồ ghề, map specular của vật liệu PBR; chỉ còn map occlusion của specular-glossiness là không cảnh báo (emissive được đọc) |
| Animation và camera | (`6c8106e`) luật của file glTF | của mọi file model; `AssimpSceneImporter` không lấy mẫu: kênh toàn key Step giữ Step, còn lại đọc thành Linear; node ẩn vẫn chỉ của glTF |
| Test của animation và camera | (`6c8106e`) `GltfImportAnimation*`, `GltfImportCameras`, `GltfImportNodeVisibility`, `GltfImportChooseScene`, `ModelImport*` | thêm `SceneImportCamera*`, `SceneImportAnimation*` |
| Đổi đơn vị | (`48e12ec`) `aiProcess_GlobalScale` đổi, không scale ở chỗ nào khác | thêm ngoại lệ: `AssimpCameraReader` đổi sang mét vị trí và mặt cắt của camera FBX, mặt cắt của camera COLLADA |
| Vật liệu của định dạng ngoài glTF | (`0a9c9c1`) luôn là `PhongMaterialData` | `PbrMaterialData` khi file có hệ số metallic, map metalness hay map roughness (chỉ hệ số roughness, hay map `ReflectionFactor` của FBX, thì không tính) |
| Trường chung của hai loại vật liệu | (`0a9c9c1`, lần đổi gần nhất `5ba8329`) ở `ImportedMaterial` và `BaseLitMaterialData` | trừ màu và map emissive: mỗi loại giữ riêng, vì Phong mã hóa gamma còn PBR tuyến tính |
| Nơi đọc vệt sáng của Phong | (`074f84a`) `AssimpSceneImporter` (`ReadHighlight`) | `AssimpMaterialReader` |
| Importer không tự đọc file ảnh | (`0a9c9c1`) không có ngoại lệ | ngoại lệ: map metallic và roughness không chung một ảnh (hai file, hoặc chỉ có một trong hai map) được `AssimpMaterialReader` đọc và `MetallicRoughnessPacker` ghép thành một PNG nhúng; ảnh ghép quá 16384 pixel một cạnh thì cảnh báo, không dùng map nào |
| Test của vật liệu | (`0a9c9c1`) danh sách `Gltf*`, `AnimatablePbrMaterial`, `DisplayColor`, hai ứng dụng wx; model FBX và OBJ trông như trước | thêm `SceneImportPbr*`, `MetallicRoughnessPack`; "trông như trước" áp cho model FBX, OBJ không có emissive hay metallic |
| Skinning | (`600a5f5`) chỉ glTF | mọi định dạng đọc được skin; giữ thêm `SceneImportSkin*` |
| Mô tả `Material.*` của animation | (`0a9c9c1`) mỗi trường chỉ trên loại vật liệu của nó | trừ `Material.Emissive`: một thuộc tính cho cả hai |

Đối chiếu: các câu "mọi định dạng khác là Phong", "Skinning ... glTF only" và "an importer reads no image file itself" mâu thuẫn với mã mới, đã sửa cùng chỗ. Luật "`Core/` chỉ biết `AlphaCutoff`", luật tầng và luật export glTF vẫn đúng; không thấy luật nào khác mâu thuẫn.

---

## commit này (`56475cf`): component không tắt được thì không có ô Enabled

Loại: **đổi luật** (mục "Editor", câu về inspector).

Commit code đi kèm (làm trước): `6bc0b05`.

| | Trước | Sau (commit này (`56475cf`)) |
|---|---|---|
| Ô Enabled trong Inspector | (`8456413`) component nào cũng có | component không có gì để tắt thì inspector trả `CanDisable()` false và không có ô (`JointInspector`) |

Đối chiếu: đi cùng luật `CanAdd()` của inspector; không thấy luật nào mâu thuẫn. Sửa kèm: hàng glTF của bảng tra nhanh được đưa lên đúng thứ tự (đổi ở `f5ab05c`).

---

## commit này (`f5ab05c`): skin có inverse bind matrix không affine

Loại: **đổi luật** (mục "Design principle", câu về thứ importer bỏ).

Commit code đi kèm (làm trước): `247adbc`.

| | Trước | Sau (commit này (`f5ab05c`)) |
|---|---|---|
| Skin bị importer bỏ (mesh giữ tư thế bind, có cảnh báo) | (`600a5f5`) quá 256 khớp hay có khớp ngoài scene | thêm: có inverse bind matrix mà hàng thứ tư khác 0 0 0 1 quá sai số làm tròn (1e-4) |

Đối chiếu: luật "check every index, offset and size of the file" vẫn giữ (ma trận thiếu hay không hữu hạn vẫn làm cả file bị từ chối); không thấy luật nào khác mâu thuẫn.

---

## commit này (`0ca7869`): pan đồ thị animator bằng Alt + chuột trái

Loại: **đổi mô tả** (mục "Editor").

Commit code đi kèm (làm trước): `409b881`.

| | Trước | Sau (commit này (`0ca7869`)) |
|---|---|---|
| Cách pan đồ thị máy trạng thái | (`8456413`) kéo chuột giữa | kéo chuột giữa, hoặc Alt + chuột trái từ vùng trống |

---

## commit này (`600a5f5`): skinning cho glTF

Loại: **thêm luật** (mục "Design principle") và **đổi mô tả** (câu về importer, mục "Editor").

Commit code đi kèm (làm trước): `a83c7e4`, `4b4bdef`, `78e9b22`, `bdb5774`, `a24ae8d`.

| | Trước | Sau (commit này (`600a5f5`)) |
|---|---|---|
| Mesh có khung xương | không có luật: skin của file bị bỏ | `Skin` dùng chung, `JointComponent` và `SkinnedMeshComponent`; vị trí của mesh skin chỉ lấy từ `SkinPose`; location 5/6, `JointBlock` binding 1, tối đa 256 khớp |
| Câu về thứ importer bỏ | (`9471549`) bỏ toàn bộ skin, kèm cảnh báo | chỉ bỏ `JOINTS_1`, skin quá 256 khớp hay có khớp ngoài scene, và skin của model bị gộp |
| Inspector của component mới | (`8456413`) mọi inspector đã đăng ký đều có trong menu thêm component | component không có nghĩa khi thêm tay thì inspector trả `CanAdd()` false |

Đối chiếu: luật "A new component kind gets an `IComponentInspector`" được sửa cùng chỗ; không thấy luật nào khác mâu thuẫn.

---

## commit này (`a8935dc`): tách test_core, test_animation, test_editor theo chủ đề

Loại: **đổi luật** (mục "Build & test").

Commit gốc của luật bố cục test: `5ba8329`. Commit code đi kèm (làm trước): `90bf9ee`.

| | Trước | Sau (commit này (`a8935dc`)) |
|---|---|---|
| Nơi đặt test của `test_core`, `test_animation`, `test_editor` | (`5ba8329`) mỗi chương trình một tệp `tests/test_<tên>.cpp` | tệp đó chỉ còn `main()`; test ở `tests/<tên>/`, mỗi chủ đề một tệp, phần dùng chung ở `<Tên>TestHelpers.hpp` |
| Harness `CHECK` | chép trong từng tệp | `tests/TestHarness.hpp` |
| Thêm một test | chỉ `tests/engine_logic/` có luật danh sách theo tệp | áp cho cả bốn thư mục; tệp mới thêm hàm vào `*Tests.hpp` và `main()` |

Đối chiếu: luật test tạm `_temp_` ("trong cùng tệp") vẫn đúng. Không thấy luật nào khác mâu thuẫn.

---

## commit này (`2877ca2`): view frustum culling cho camera

Loại: **đổi thiết kế** và **thêm luật** (mục "Core architecture", Renderer).

Commit gốc của mô tả Renderer: `a2f09f9`. Commit code đi kèm (làm trước): `612e23b`.

| | Trước | Sau (commit này (`2877ca2`)) |
|---|---|---|
| Mesh ngoài khung nhìn của camera | (`a2f09f9`) mọi mesh được bật đều được vẽ | không vẽ khi hộp bao nằm hẳn ngoài; mesh có shader riêng vẫn luôn vẽ; lượt vẽ bóng không đổi |
| Lớp kiểm khung nhìn (mô tả) | (`1064adc`) `LightFrustum` trong `Shadow/`, chỉ cho bóng | `ViewFrustum` trong `Systems/Renderer/`, cho cả bóng và camera |
| Test phải giữ đạt | không có | `ViewFrustum`, `CullingApplication` |

## commit này (`117b4d6`): ánh sáng môi trường từ skybox cho vật liệu PBR

Loại: **đổi thiết kế** và **thêm luật** (mục "Core architecture", Renderer và Colors of the materials; mục "Build & test", "Editor").

Commit gốc của mô tả Renderer: `a2f09f9`. Commit code đi kèm (làm trước): `59e7539`.

| | Trước | Sau (commit này (`117b4d6`)) |
|---|---|---|
| Ánh sáng gián tiếp của vật liệu PBR | (`a2f09f9`) ambient của cảnh, coi như môi trường một màu | cảnh có skybox thì ánh sáng của bầu trời (split-sum) thay ambient; không có skybox thì như cũ. Phong không đổi |
| Đèn mặc định (cảnh không có đèn) | (`a2f09f9`) chiếu cả Phong và PBR | vật liệu PBR đang được bầu trời chiếu thì không nhận đèn mặc định; Phong và cảnh không có skybox như cũ |
| Ảnh cubemap | chỉ ảnh 8 bit | thêm `.hdr` panorama 2:1, cubemap số thực |
| Cài đặt chung của cảnh | ambient, tone mapping, `ShadowSettings` | thêm `EnvironmentSettings` (bật/tắt, cường độ) |
| Texture unit của vật liệu | dưới unit của bóng (0..13) | dưới `FIRST_RESERVED_TEXTURE_UNIT` (0..11); 12, 13 là của môi trường |
| Test phải giữ đạt | không có | `IrradianceSH`, `BrdfLut`, `HdrPanoramaFaces`, `EnvironmentApplication` |

Đối chiếu: luật "không dựng đường vẽ song song" và "The client never sees the systems" giữ nguyên (vẫn là `RendererSystem`, cài đặt ở `LightManager`). Câu "ambient là môi trường một màu" được sửa thêm trường hợp có skybox. Luật texture unit của bóng được sửa thêm unit của môi trường. Không thấy luật nào khác mâu thuẫn.

---

## commit này (`bc62fea`): alpha-to-coverage cho vật liệu MASK, resolve MSAA hai bước

Loại: **thêm luật** (mục "Core architecture", Material alpha) và **mô tả** (Renderer).

Commit gốc của luật alpha cutoff: `bcf8795`; của mô tả MSAA: `41ad73c`. Commit code đi kèm (làm trước): `0ccdabf`, `35a9793`.

| | Trước | Sau (commit này (`bc62fea`)) |
|---|---|---|
| Mép cắt của vật liệu MASK khi vẽ đa mẫu | (`bcf8795`) `discard` theo pixel, mép răng cưa | alpha-to-coverage: shader lit xuất phần pixel nằm trên ngưỡng |
| Resolve MSAA | (`41ad73c`) một lần blit từ buffer đa mẫu ra cửa sổ | qua một buffer `RGBA8` một mẫu rồi chép ra cửa sổ |
| Test phải giữ đạt | không có cho mép cắt | các kiểm tra cutout của `MsaaApplication` |

Đối chiếu: luật "`Core/` chỉ biết cutoff, không biết `AlphaMode`" và "shader bóng cắt đúng như shader lit" giữ nguyên (shader bóng vẫn `discard`). Không thấy luật nào khác mâu thuẫn.

---

## commit này (`41ad73c`): MSAA 4x cho renderer

Loại: **đổi thiết kế** và **thêm luật** (mục "Core architecture", Renderer).

Commit gốc của mô tả Renderer: `a2f09f9`. Commit code đi kèm (làm trước): `b2d55df`.

| | Trước | Sau (commit này (`41ad73c`)) |
|---|---|---|
| Đích vẽ của cảnh | (`a2f09f9`) thẳng vào framebuffer cửa sổ, một mẫu mỗi pixel | `IFrameMultisampleBuffer` với `RendererConfiguration::SampleCount` mẫu (mặc định 4, 1 là tắt), bind sau lượt vẽ bóng, resolve ra cửa sổ ở cuối `OnUpdate`; không tạo được thì vẽ thẳng ra cửa sổ |
| Loại framebuffer | (`01c8307`) màu, độ sâu, mảng cubemap độ sâu | thêm framebuffer đa mẫu |
| Test phải giữ đạt | không có | `MsaaApplication` và `ShadowMapFailureApplication` |

Đối chiếu: luật "The client never sees the systems" và "không dựng đường vẽ song song" giữ nguyên (vẫn là `RendererSystem`). Không thấy luật nào khác mâu thuẫn.

---

## commit này (`3562788`): góc Euler nhớ cạnh quaternion được trả lại khi Stop

Loại: **thêm luật** (mục "Core architecture", Animation, Properties).

Commit gốc của luật nối bằng `SetStored`: `44ac7ff`. Commit code đi kèm (làm trước): `2a882b3`.

| | Trước | Sau (commit này (`3562788`)) |
|---|---|---|
| Component giữ nhiều hơn giá trị được nhớ | (`44ac7ff`) chỉ có `SetStored`: animator nhớ quaternion, góc Euler component nhớ cạnh nó không được trả lại | thuộc tính giữ phần còn lại được nối bằng `SetCompanion`, `Stop()` trả lại cả hai |
| Test phải giữ đạt | `AnimatorStopExactRotation` | thêm `AnimatorStopKeepsEulerAngles` |

Đối chiếu: luật "animator giữ giá trị cũ và `Stop()` trả lại hết" giữ nguyên, luật này nói rõ thêm cách làm. Không thấy luật nào khác mâu thuẫn.

---

## commit này (`7e8a5c3`): cascaded shadow maps cho đèn Directional

Loại: **đổi thiết kế** và **thêm luật** (mục "Core architecture", Renderer).

Commit gốc của mô tả bóng: `01c8307`; của luật "mọi đèn có chỗ cho bóng, ô luôn rộng `AtlasSize / 2`": `1064adc`. Commit code đi kèm (làm trước): `a3e8ede`.

| | Trước | Sau (commit này (`7e8a5c3`)) |
|---|---|---|
| Ô atlas của đèn Directional | (`1064adc`) một ô mỗi đèn, `MAX_SHADOW_MAPS = 12` | một ô mỗi cascade (1 đến `MAX_SHADOW_CASCADES = 4`), `MAX_SHADOW_MAPS = 24` |
| Cỡ ô | (`1064adc`) luôn rộng `AtlasSize / 2` | vẫn vậy, trừ khi `AtlasSize` 8192 cần hơn 16 ô: ô nhỏ lại để atlas không vượt 16384 texel |
| Vùng bóng của đèn Directional | ô vuông `DirectionalDistance` quanh vị trí camera (mục T5 của `RA-SOAT-LOGIC.md`) | các lát của khung nhìn, tới độ sâu `DirectionalDistance`, thu theo hộp bao các mesh hiện bóng |
| Test phải giữ đạt | chưa có | `ShadowCascade*`, `ShadowSliceSphere`, `ShadowDepthRange` (`test_core`), `CascadedShadowApplication` (`test_wx_integration`) |

Đối chiếu: luật "material textures stay below units 14 and 15" và luật về giới hạn đèn viết ở `LightData.hpp` giữ nguyên. Không thêm system, không thêm chỗ chạm system. Không thấy luật nào khác mâu thuẫn.

## commit này (`56fbba4`): hai animator trên một thuộc tính dùng chung giá trị nhớ

Loại: **đổi thiết kế** (mục "Core architecture", Animation).

Commit gốc của luật "`Stop()` trả lại giá trị cũ": `889c2ec`; của `SwapSceneValues`: `44ac7ff`. Commit code đi kèm (làm trước): `ddeb814`.

| | Trước | Sau (commit này (`56fbba4`)) |
|---|---|---|
| Nhiều animator ghi cùng một thuộc tính của một node | (`889c2ec`) mỗi animator nhớ riêng; animator ghi sau nhớ tư thế của animator ghi trước, nên `Stop()` để tư thế đó lại trong cảnh | dùng chung một giá trị nhớ, là giá trị trước khi bất kỳ animator nào ghi; chỉ được trả lại khi animator cuối cùng còn giữ nó dừng |
| `SwapSceneValues` | (`44ac7ff`) mỗi animator tráo bản nhớ của mình, nên lần chốt ghi tư thế của một animator vào cảnh | giá trị dùng chung chỉ được tráo một lần, dù bao nhiêu animator giữ nó |

Đối chiếu: luật "new code that writes an animated property goes through that backup" giữ nguyên. Test `AnimatorStopTwoAnimators` thuộc nhóm `AnimatorStop*` và `SceneHistoryPoseOfTwoAnimators` thuộc nhóm `SceneHistory*`, đã có trong danh sách test phải giữ đạt. Không thấy luật nào khác mâu thuẫn.

## commit này (`44ac7ff`): Undo và Redo của Editor, sửa L7 và L8

Loại: **thêm luật** (mục "Build & test", phần Editor; mục "Core architecture", ECS và Animation), **đổi luật** (mục "Build & test", phần Editor) và **mô tả**.

Commit gốc của luật "chỗ sửa cảnh phải đánh dấu cảnh đã đổi" và "xem animation không sửa cảnh": `889c2ec`; của luật `NodeRemoving`: `b038bbf`; của mô tả Editor: `8456413`. Commit code đi kèm (làm trước): `8fb5e00` (L7), `65c19b6` (L8), `74c7671`, `bfc3d99`, `8b36e7e`, `84734a8` (lịch sử), `e4fa10e`, `04a7445` (nối vào Editor).

| | Trước | Sau (commit này (`44ac7ff`)) |
|---|---|---|
| Chỗ sửa node hoặc clip kết thúc thế nào | (`889c2ec`) bằng một lệnh của `EditorApplication`, `NotifyComponentsChanged()` hoặc `MarkSceneChanged()`, để đánh dấu cảnh đã đổi | ghi giá trị trước, rồi kết thúc bằng một lệnh của `EditorApplication`, `NotifyComponentsChanged(name)` hoặc `CommitEdit(name)`; mỗi lần là một bước Undo có tên. Kéo thì chốt một lần lúc thả, sửa từng nấc thì đưa khóa gộp. `MarkSceneChanged()` không còn |
| Undo và Redo | chưa có | `Editor/History`: so cảnh với bản ghi của lần chốt trước, chỉ giữ `SceneNodeId` và bản ghi, không include wx, `Panels`, `Window` hay `EditorApplication` |
| Loại component mới | (`8456413`) có một `IComponentInspector` | có thêm một mục cùng tên trong `ComponentRecorders`; trường mới cũng phải vào bản ghi (`ComponentRecorders`, `Clone` và `IsSameAs` của vật liệu, `ControllerRecord`, `AnimationTrack::IsSameAs`) |
| Đổi tên, đổi cha của node | chưa có luật; track trỏ tới node đó ngừng chạy | đi qua `TrackTargets` để track theo node |
| Khi nào dừng animator | (`889c2ec`) trước khi đọc cảnh để giữ lại và trước khi đổi cha | trước khi xuất, Undo, Redo và đổi cha. Lần chốt không dừng mà tạm gỡ tư thế (`SwapSceneValues`), nên Add Key giữa lúc xem vẫn được |
| Ai báo `NodeRemoving` | (`b038bbf`) `DeleteNode`, `NewScene` | thêm `SceneHistory`, khi Undo hay Redo hủy node |
| Giữ một entity để dùng sau | chưa có luật; `Actor` chỉ có id nên trỏ sang vật mới nhận lại id đó | giữ `ECS::Actor`, có thêm số thế hệ (hoặc id kèm số thế hệ); không giữ `EntityID` trần. Còn một chỗ cũ chưa theo: `CameraManager`, với camera chính |
| Thuộc tính animate được chỉ là dạng khác của giá trị đang giữ | chưa có luật; `Stop()` trả lại góc quay hơi lệch | nối với thuộc tính gốc bằng `SetStored` |
| Test phải giữ đạt | chưa có cho các điều trên | `HistoryStack*`, `ComponentRecorders*`, `ControllerRecord*`, `SceneHistory*`, `TrackTargets*` (`test_editor`), `EditorSceneApplication` (`test_wx_integration`), `ActorOfDestroyedEntity` (`test_core`), `AnimatorStopExactRotation` (`test_animation`) |

Đối chiếu: luật cũ "whatever reads the scene to keep it ... stops the animators first" mâu thuẫn với lần chốt, vốn đọc cảnh ngay giữa lúc xem, nên câu đó được viết lại trong cùng thay đổi. Luật "một ô `AddEnum` đổi thì không dựng lại lưới" giữ nguyên: chốt một bước không dựng lại lưới. Luật phân tầng giữ nguyên: `Core/` chỉ có thêm chép, so và chia sẻ dữ liệu, không biết Undo là gì. Không thấy luật nào khác mâu thuẫn.

## commit này (`889c2ec`): sửa N2, N3, N4 của đợt rà soát logic

Loại: **thêm luật** (mục "Build & test", phần Editor), **đổi luật** (mục "Build & test") và **đổi thiết kế** (mục "Core architecture", Animation).

Commit gốc của mô tả Animation: `b038bbf`; của mô tả Editor: `8456413`; của luật về `EditorWindowApplication`: `074f84a`. Commit code đi kèm (làm trước): `07240a7`.

| | Trước | Sau (commit này (`889c2ec`)) |
|---|---|---|
| `AnimatorComponent::Stop()` | (`b038bbf`) về state mặc định và ghi tư thế đầu của nó thêm một lần | trả mọi thuộc tính đã ghi về giá trị trước đó (`AnimatedValueBackup`), kể cả sau `PreviewClip`; animator đã dừng không ghi gì |
| Xem animation trong Editor | chưa có luật; Preview, Play và bấm vào key ghi đè cảnh, Export lưu cả tư thế đang xem | không phải là sửa cảnh: dừng animator trước khi xuất hoặc đổi cha của node, trả lại giá trị khi đổi clip, đổi animator hoặc ẩn panel |
| Node mới | chưa có luật; thành con của node đang chọn, Plane mẫu có tỉ lệ (5, 1, 5) | nằm ở gốc cảnh, chỉ "Add Child" tạo node con; preset có tỉ lệ 1 |
| Bỏ một cảnh | chưa có luật; New Scene luôn hỏi, Exit và nút đóng không bao giờ hỏi | cả ba chỉ hỏi khi `IsSceneChanged()`; chỗ sửa node hoặc clip phải đánh dấu cảnh đã đổi, chỗ chỉ cho xem giá trị thì gọi `RefreshInspector()` |
| Kiểm cửa sổ và panel của Editor | (`074f84a`) đặt trong `EditorWindowApplication` | đặt trong đó (panel, camera) hoặc trong `EditorSceneApplication` (những gì đổi hoặc không được đổi cảnh) |
| Test phải giữ đạt khi đổi cách animator ghi | chưa có | `AnimatorStop*`, `AnimationEditingStopAnimators`, `EditorSceneApplication` |

Đối chiếu: luật "ai hủy node phải gọi `NodeRemoving` trước" giữ nguyên; `AnimatedValueBackup` không giữ con trỏ tới node mà giữ id và số thế hệ của entity, nên không cần được báo. Luật phân tầng giữ nguyên: phần nhớ giá trị nằm trong `Core/` và không biết gì về Editor. Không thấy luật nào khác mâu thuẫn.

## commit này (`074f84a`): sửa năm lỗi của đợt rà soát logic

Loại: **thêm luật** (mục "Build & test" và "Design principle", "Phong and PBR materials"), **đổi luật** (mục "Design principle", "Model importers") và **mô tả**.

Commit gốc của luật "Model importers": `9471549`; "Phong and PBR materials": `0a9c9c1`; của mô tả Editor: `8456413`. Commit code đi kèm (làm trước): `ae6bdda`.

| | Trước | Sau (commit này (`074f84a`)) |
|---|---|---|
| Ô của Inspector ghi vào node nào | chưa có luật; ghi vào node đang chọn | ghi vào node đã điền vào lưới (`mShownNode`), vì ô đang gõ dở được ghi lúc lưới đóng, khi node khác đã được chọn |
| Kiểm cửa sổ và panel của Editor | (`8456413`) chạy Editor và xem bằng mắt | phần nào kiểm được tự động thì đặt trong `EditorWindowApplication`; `test_wx_integration` được build thêm từ mã của Editor khi bật `INPUTPROCESSOR_BUILD_EDITOR` |
| Vệt sáng của vật liệu OBJ, FBX, DAE, 3DS | chưa có luật; importer Assimp luôn dùng mặc định 0,3 và 32 | lấy từ file (`ReadHighlight`), chỉ giữ mặc định khi file không có |
| Luật "Model importers": thứ importer Assimp phải báo | (`6020a0d`) map độ trong suốt, gồ ghề và phát sáng | thêm màu phát sáng |
| Test phải giữ đạt | chưa có cho hai điều trên | `SceneImportPhongHighlight`, `SceneImportEmissiveColor` |

Đối chiếu: luật "Changing anything the two rules above cover ... an FBX and an OBJ model, which look as before" vẫn giữ cho những lần sửa sau; riêng lần này hai model được phép đổi hình, vì vệt sáng của chúng trước đây sai so với file. Không thấy luật nào khác mâu thuẫn.

## commit này (`6020a0d`): sửa sau đợt review PR 24

Loại: **thêm luật** (mục "Core architecture", Renderer), **đổi luật** (mục "Design principle", "Model importers" và "Importer conventions") và **mô tả**.

Commit gốc của luật "Model importers": `9471549`; "Importer conventions": `ff57e6d`; của mô tả Animation: `b038bbf`. Commit code đi kèm (làm trước): `16f601f` (crossfade), `9f79272` (map bị bỏ qua), `6b591f8` (bộ UV), `738c172` (tên texture), `a10a1ba` (giới hạn số đèn).

| | Trước | Sau (commit này (`6020a0d`)) |
|---|---|---|
| Giới hạn số đèn | chưa có luật; mỗi giới hạn viết ở cả `LightData.hpp` lẫn GLSL, chỉ có comment nhắc phải khớp | chỉ viết ở `LightData.hpp`; hai shader có chiếu sáng nhận chúng qua macro cùng tên, không viết số trong GLSL |
| Luật "Model importers": map mà vật liệu Phong không có chỗ chứa | (`5ba8329`) không có cảnh báo | importer Assimp báo map độ trong suốt, gồ ghề và phát sáng. Không báo: occlusion và emissive của file glTF chỉ có `KHR_materials_pbrSpecularGlossiness`, phần mở rộng chỉ được liệt kê là có dùng, và các map khác của vật liệu OBJ, FBX (ambient, vốn thường lặp lại map màu; shininess, displacement, reflection) |
| Luật "Importer conventions": tên texture | (`9471549`) tên trong file được coi là UTF-8; tên khác làm cả model không mở được | tên không phải UTF-8 được đọc theo Latin-1, không ném exception |
| Luật "Importer conventions": bộ UV | chưa có luật; importer Assimp chỉ đọc kênh 0 và báo mỗi khi vật liệu nêu bộ khác | mesh có một bộ UV: `TEXCOORD_0` với glTF, kênh đầu tiên có dữ liệu với Assimp; chỉ báo khi mesh có cả bộ mà vật liệu nêu |
| Test phải giữ đạt khi đổi cờ importer hay cách tìm texture | `SceneImportLengthsInMeters`, `SceneImportTextureCoordinates`, `SceneImportTextureFallback` | thêm `SceneImportCoordinateSets`, `SceneImportTextureNameEncoding` |
| Mô tả Animation | controller đổi thì animator tự gắn lại | nêu thêm thứ được giữ: state hiện tại, crossfade đang chạy, giá trị parameter |

Đối chiếu: câu cũ của "Model importers" ("the maps a Phong material has no place for ... don't") trái với việc importer Assimp giờ báo các map đó, nên được viết lại thành danh sách những thứ không có cảnh báo. Không thấy luật nào khác mâu thuẫn.

## commit này (`5ba8329`): sửa sau đợt review PR 23

Loại: **thêm luật** (mục "Build & test", phần Editor), **đổi luật** (mục "Build & test", "Design principle") và **mô tả**.

Commit gốc của luật "Phong and PBR materials" và "Colors of the materials": `0a9c9c1`; "Model importers": `9471549`; "Material alpha": `bcf8795`; của mô tả Editor: `8456413`; của panel Animator/Animation: `b038bbf`. Commit code đi kèm (làm trước): `3a60da9` (id của state), `581fa47` (`Warnings` của importer Assimp), `97730b3` (`BaseLitMaterialData`), `bf61662` (variant của `ImportedMaterial`), `5df9ca4` (cách lấy mẫu trong `CreateTexture`), `05d87d1` (`AnimatorPanel`), `099833a` (tách file test).

| | Trước | Sau (commit này (`5ba8329`)) |
|---|---|---|
| Nơi thêm test của `test_engine_logic` | (`ec89b12`) mọi test nằm trong `tests/test_engine_logic.cpp`, liệt kê trong bảng ở `main()` | mỗi chủ đề một file trong `tests/engine_logic/`, danh sách test ở cuối file đó; `main()` chỉ chạy các danh sách. `test_wx_integration` có mỗi lớp `*Application` một file trong `tests/wx_integration/`. `assert` luôn hoạt động nhờ `tests/ActiveAssert.hpp` |
| Ô của lưới property trong `AnimatorPanel` | chưa có luật; ghi giá trị lại bằng cách tìm ô theo tên | mỗi ô gắn với `PropertyEdit` ngay khi tạo, không tìm lại ô theo tên; mỗi loại đối tượng được chọn có một lớp trong `Inspectors/` |
| Hoãn dựng lại lưới property | (`b038bbf`) hai panel tự làm theo cách của Inspector | chỉ `Panels/PropertyGridRebuilder` làm việc này; `InspectorPanel` và `AnimatorPanel` dùng chung |
| Luật "Model importers" | (`0a9c9c1`) nói về thứ importer bỏ qua, nhưng chỉ importer glTF ghi `Warnings` | importer Assimp cũng ghi `Warnings` cho thứ nó bỏ |
| Luật "Phong and PBR materials" | (`0a9c9c1`) `ImportedMaterial::Shading` cho biết loại vật liệu, trường của cả hai loại nằm chung | `Shading` là variant của `ImportedPhong` và `ImportedPbr`; trong `Core/`, trường chung nằm ở lớp cha `BaseLitMaterialData` |
| Luật "Colors of the materials" | (`0a9c9c1`) không gian màu là một phần khóa của cache texture | cách lấy mẫu (`TextureConfiguration`) cũng vậy; importer đưa cả hai vào `CreateTexture`, không tự đọc file ảnh và không đổi cách lấy mẫu của texture đã nhận |
| Luật "Material alpha" | (`0a9c9c1`) loại vật liệu mới phải cài `ApplyShadowMaterial` | `BaseLitMaterialData` cài sẵn; chỉ loại không kế thừa nó mới phải tự cài |
| Mô tả Editor | vị trí ô trên đồ thị theo chỉ số state; `TextureOrigin` gồm byte của ảnh nhúng và cách lấy mẫu | theo `AnimatorState::Id`; `ModelTexture` đi kèm `TextureOrigin`, có thêm nguồn của ảnh |
| Danh sách nguồn Editor của `test_editor` | thiếu `AnimatorGraphLayout.cpp` | đủ như `CMakeLists.txt` |

Đối chiếu với các luật khác: luật tên `_temp_` giữ nguyên, test tạm vẫn nằm cùng file với test gốc. Luật "không dựng lại property grid sau khi một ô `AddEnum` đổi" giữ nguyên cho Inspector và panel Lighting; `AnimatorPanel` dựng lại được vì `PropertyGridRebuilder` đợi ô đang sửa đóng hẳn. Không có luật nào mâu thuẫn.

---

## commit này (`0a9c9c1`): vật liệu PBR đứng cạnh Phong

Loại: **thêm luật**, **đổi luật** (mục "Design principle") và **mô tả** (mục "Build & test", "Core architecture").

Commit gốc của luật "Model importers" và "glTF export": `9471549`; "Material alpha": `bcf8795`; "Normal maps": `f99313f`; của mô tả Renderer: `a2f09f9`; mô tả Editor: `8456413`; mô tả Animation: `b038bbf`. Commit code đi kèm (làm trước): `11a5b96` (texture theo không gian màu), `45e9de9` (shader PBR và `PbrMaterialData`), `b63a552` (importer và exporter), `40b998e` (`KHR_materials_unlit`), `1d3e155` (Inspector).

| | Trước | Sau (commit này (`0a9c9c1`)) |
|---|---|---|
| Phong và PBR | chưa có luật; mọi vật liệu là Phong | vật liệu glTF là `PbrMaterialData`, trừ vật liệu có khối Phong do engine xuất và vật liệu chỉ có `KHR_materials_pbrSpecularGlossiness`; còn lại là `PhongMaterialData`. Sửa shader này không được đổi hình của shader kia |
| Màu của vật liệu | chưa có luật; mọi texture nạp nguyên số trong ảnh | màu của PBR là tuyến tính, texture màu nền và emissive nạp `Srgb`, texture khác nạp `Linear`; mã hóa ở cuối shader PBR; ambient của cảnh được giải mã trước khi dùng; không chia cho π; GLSL viết từ công thức |
| Luật "Model importers" | (`6c8106e`) map PBR mà Phong không có chỗ chứa thì bị bỏ, không cảnh báo | chỉ còn occlusion và emissive của file chỉ có specular-glossiness bị bỏ như vậy |
| Luật "glTF export" | (`6c8106e`) giá trị Phong nằm trong `extras.InputProcessor`, không nói khi nào ghi (code chỉ ghi khi khác mặc định) | vật liệu Phong luôn ghi khối đó, vì importer dựa vào nó để mở lại thành Phong |
| Luật "Material alpha" | (`0b64af1`) `Mask` đặt `PhongMaterialData::AlphaCutoff` | đặt `AlphaCutoff` của cả hai loại vật liệu; loại vật liệu mới phải cài `ApplyShadowMaterial` |
| Luật "Normal maps" | (`9471549`) nói về shader Phong | nói về cả hai shader |
| Mô tả Renderer | (`1064adc`) vật liệu không có shader riêng dùng Phong; mỗi kiểu lọc bóng một bản Phong | vật liệu tự cho biết shader dựng sẵn của nó (`IMaterialData::GetDefaultShaderType`); mỗi kiểu lọc bóng có một bản Phong và một bản PBR |
| Mô tả Editor | (`6c8106e`) chưa nói tới `MaterialInspector` | ô của Phong và của PBR, màu tuyến tính hiện dạng đã mã hóa (`DisplayColor`), ảnh nạp theo không gian màu của ô |
| Mô tả Animation | (`6c8106e`) thuộc tính `Material` của Phong | thêm thuộc tính của PBR |

Đối chiếu với các luật khác: hai loại vật liệu đi chung một đường vẽ của `RendererSystem` (cùng `MeshMaterialComponent`, cùng cách sắp xếp vật trong suốt, cùng bóng), nên không trái với luật "Don't add a parallel path". `Core/` không biết glTF: `Domain/` chọn loại vật liệu rồi điền `PbrMaterialData`. Luật "Units" giữ nguyên, vì vật liệu PBR được chiếu sáng cùng thang với Phong: 1 lx chiếu thẳng vào mặt trắng cho điểm ảnh trắng (Phong) hoặc gần trắng (PBR, 0,97). Không có luật nào mâu thuẫn.

---

## commit này (`6c8106e`): animation, camera, node ẩn, xuất riêng node và chọn scene

Loại: **đổi luật** (mục "Design principle") và **mô tả** (mục "Build & test", "Core architecture").

Commit gốc của luật "Model importers" và "glTF export": `9471549`; của mô tả Editor: `8456413`; của mô tả Animation: `b038bbf`. Commit code đi kèm (làm trước): `bd5f2bd` và `b33f27b` (animation), `c9d9a12` (camera), `5e2c903` (node ẩn), `0a59192` (xuất riêng một node), `242d0f0` (chọn scene).

| | Trước (`19c9264`) | Sau (commit này (`6c8106e`)) |
|---|---|---|
| Luật "Model importers" | animation, camera và mọi scene ngoài scene mặc định bị bỏ kèm cảnh báo | trong ba thứ đó chỉ còn bị bỏ: scene không được chọn, animation đổi thứ khác vị trí, góc xoay, tỉ lệ, camera không vẽ được; animation, camera và node ẩn của model bị gộp thành một node |
| Animation, camera, node ẩn của glTF | chưa có luật | `ImportedScene` chỉ giữ dữ liệu thô; một `AnimatorComponent` ở node gốc, không tự phát; lấy mẫu thành key tuyến tính khi bên kia không có kiểu nội suy đó; `visible: false` tắt mesh và đèn của cả cây con |
| Luật "glTF export" | trường mới của `ImportedMaterial`, `ImportedMesh`, `ImportedLight` phải được ghi và đọc lại | thêm `ImportedCamera` và `ImportedAnimation`; node xuất riêng giữ đúng chỗ trong cảnh, transform của node cha không bị gộp |
| Mô tả Editor | File > Open Model và File > Export Scene | thêm File > Export Selected Node (`Ctrl+Shift+E`) và hộp thoại chọn scene |
| Mô tả Animation | controller và clip chỉ nằm trong bộ nhớ | xuất glTF giữ được track vị trí, góc xoay và tỉ lệ của clip |

Đối chiếu với các luật khác: Editor vẫn chỉ dùng `Domain/` ở `ModelImport` và `ModelExport`; hộp thoại chọn scene nằm ở `WxEditorWindow` và được truyền xuống dưới dạng hàm, nên `Domain/` không biết tới Editor. Không có luật nào mâu thuẫn.

---

## commit này (`eb23cf5`): clang-format cho mọi module, giới hạn 120 cột

Loại: **đổi luật** (mục "Coding rules").

Commit gốc của mục "Coding rules": `ffcf4ad`. Commit cấu hình đi kèm (làm trước): `2bd84e7` (`.clang-format`, `Domain/.clang-format`, `Domain/Camera/.clang-format`, `Library/.clang-format`). Không định dạng lại code cũ.

| | Trước (`e49c6b4`) | Sau (commit này (`eb23cf5`)) |
|---|---|---|
| Nơi đặt cấu hình | chỉ có `Core/.clang-format` | chuyển lên `.clang-format` ở gốc (dùng cho `Core/`, `Editor/`, `tests/`, `main.cpp`); thêm `Domain/.clang-format` và `Domain/Camera/.clang-format` |
| Độ rộng dòng | không giới hạn (`ColumnLimit: 0`) | 120 cột, ngắt gần giống CSharpier (đối số xuống dòng, thụt một bậc, dấu đóng ngoặc ở dòng riêng); cần clang-format 22 trở lên |
| Khi nào chạy clang-format | cả file, sau khi sửa file trong `Core/` | cả file cho file mới ở mọi module; file cũ, kể cả trong `Core/`, chỉ định dạng các dòng vừa sửa (`--lines`), vì phần lớn code cũ viết khi chưa có giới hạn 120 cột |
| Mô tả style của `Domain/` | tab, ngoặc K&R | thêm: `Domain/Camera/` đặt ngoặc ở dòng mới (mô tả đúng code đang có) |

---

## commit này (`e49c6b4`): clang-tidy và tên hằng số

Loại: **thêm luật** (mục "Coding rules").

Commit gốc của mục "Coding rules": `ffcf4ad`. Commit code đi kèm (làm trước, đã chạy thử trên 102 file): `5ec7876` (`.clang-tidy`, `Core/.clang-tidy`, `Domain/.clang-tidy`, `tools/tidy.ps1`).

| | Trước (`b5c91cd`) | Sau (commit này (`e49c6b4`)) |
|---|---|---|
| Chạy clang-tidy | không nhắc tới | chạy `pwsh tools/tidy.ps1` trên file đã `git add` trước khi commit; script chỉ báo dòng vừa đổi, không dọn cảnh báo của code cũ trong commit tính năng; `bugprone-*` và `clang-analyzer-*` là lỗi, các check khác là nhắc nhở |
| Tắt cảnh báo báo nhầm | không nhắc tới | tại dòng đó, ghi tên check và lý do: `// NOLINT(check-name): reason` |
| Tên hằng số ("Naming") | không quy định | `Core/`: `UPPER_SNAKE_CASE`; nơi khác: `PascalCase`; `Domain/Camera/` giữ tiền tố `k` |
| Câu "`Editor/` follows the same naming" | giống hoàn toàn `Core/` | trừ hằng số (nếu không sửa thì mâu thuẫn với luật tên hằng số mới) |

---

## commit này (`19c9264`): cảnh báo khi nhập và ảnh nguồn khi xuất glTF

Loại: **đổi luật** (hai luật glTF ở mục "Design principle").

Commit code đi kèm (làm trước, đã build bằng MSVC, năm bộ test đạt): `606e0fa`.

Đối chiếu với luật khác: không mâu thuẫn. Câu cũ về cảnh báo nói quá: importer chưa bao giờ báo các map PBR và extension không bắt buộc.

| | Trước (`606e0fa`) | Sau (commit này (`19c9264`)) |
|---|---|---|
| Luật "Model importers" | mọi thứ trong file mà không hiện ra đều có mục trong `ImportedScene::Warnings` | liệt kê những thứ có cảnh báo; map PBR mà vật liệu Phong không có chỗ chứa và extension chỉ nằm trong `extensionsUsed` thì không |
| Luật "glTF export" | xuất lỗi thì file cũ còn nguyên | nói rõ gồm cả `.bin` và ảnh; ảnh cảnh còn đọc từ thư mục texture không bị ảnh khác ghi đè |

Sửa kèm (mô tả): mục "Cách ghi", mục 7 của lần gộp nhánh và mục luật "Cách ghi" lấy lại chữ giữ chỗ `hash chờ điền`, bị commit điền hash của `0215165` thay nhầm.

---

## commit này (`9471549`): importer và exporter glTF riêng

Loại: **thêm luật** (chọn importer, xuất glTF), **đổi luật** (phân tầng, quy ước importer, đèn nhập từ file, normal map), đều ở mục "Design principle", và **mô tả** (thư viện, Editor, `test_editor`).

Commit code đi kèm (làm trước, đã build bằng MSVC, năm bộ test đạt): `4f8164f`, `9b0fa4b`, `ddbed43`, `47265e6`, `0ef85c1`. Thiết kế: `d269528`.

Đối chiếu với luật khác: luật phân tầng và mục Editor nói `ModelImport` là chỗ duy nhất Editor dùng `Domain/`, mâu thuẫn với File > Export Scene, nên sửa cả hai trong cùng thay đổi. Luật "không thêm đường song song" không bị phạm: hai importer cho ra cùng `ImportedScene` và đi chung `ModelNodeBuilder`.

| | Trước (`d269528`) | Sau (commit này (`9471549`)) |
|---|---|---|
| Mục "Design principle", chọn importer | mọi định dạng đi qua `AssimpSceneImporter` | `.gltf`, `.glb` đi qua `GltfSceneImporter`, còn lại qua `AssimpSceneImporter`; nơi mở file hỏi `SceneImporterFactory`; file glTF bị từ chối thì không thử lại bằng Assimp; giữ `Gltf*` đạt |
| Mục "Design principle", xuất glTF | chưa có | `NodeTreeReader` rồi `GltfSceneExporter`; thứ không ghi được phải vào `Warnings`; trường mới được cả exporter ghi và importer đọc; xuất lỗi thì file cũ còn nguyên; giữ `GltfExport*`, `NodeTree*`, `ModelExport*` đạt |
| Mục "Design principle", phân tầng | Editor chỉ dùng `Domain/` để nhập model, qua `ModelImport`; không để header Assimp, wx/GL trong header chung | thêm việc xuất, qua `ModelExport`; thêm RapidJSON vào danh sách header |
| Mục "Design principle", quy ước importer | chỉ nói về Assimp; tìm texture bằng `ResolveTexturePath` | nói cho cả hai importer: `GltfMeshReader` đổi V thành `1 - V`; tìm texture bằng `TexturePathResolver::Resolve` |
| Mục "Design principle", đèn nhập từ file | `range` của glTF đọc từ metadata của Assimp | đọc thẳng từ file; thêm `ImportedLight::Intensity` (Assimp vẫn nhân cường độ vào `Color`) |
| Mục "Design principle", normal map | chưa nói tới mesh không có normal | mesh glTF không có normal: tính normal phẳng, bỏ tangent của file |
| Mục "Editor" | `ModelImport` là chỗ duy nhất dùng `Domain/` | hai chỗ: `ModelImport` và `ModelExport` (File > Export Scene, Ctrl+E); `TextureLibrary::Register` nhận thêm `TextureOrigin` |
| Mục "Build & test" | thư viện chưa có RapidJSON | thêm RapidJSON; `test_editor` biên dịch thêm `ModelExport` |

---

## commit này (48e12ec): đơn vị đo theo SI

Loại: **thêm luật** (đơn vị đo) và **đổi luật** (quy ước importer), đều ở mục "Design principle".

Commit code đi kèm (làm trước, đã build bằng MSVC, năm bộ test đạt): `958fa15`, `0ee2c3e`.

Đối chiếu với luật khác: không mâu thuẫn. Luật đèn nhập từ file (góc nón là nửa góc, `range`) giữ nguyên. Luật cũ chưa nói độ dài của engine tính bằng gì, còn hai tài liệu trong `docs/` nói khác nhau; nay cả hai nói mét.

| | Trước (`0ee2c3e`) | Sau (commit này (48e12ec)) |
|---|---|---|
| Mục "Design principle", đơn vị | chưa có | SI: mét, giây, radian (Editor hiện độ), candela cho đèn point và spot, lux cho đèn directional; ô số mới của Editor truyền `PropertyUnit`; giữ `LightApplication::CheckLightUnits` đạt |
| Mục "Design principle", quy ước importer | chỉ nói về tọa độ texture và cách tìm file texture | thêm: độ dài ra mét nhờ `aiProcess_GlobalScale`, file không ghi đơn vị thì một đơn vị là một mét, không scale model ở chỗ khác; giữ thêm `SceneImportLengthsInMeters` đạt |

---

## commit này (1064adc): đèn, bóng và tone mapping

Loại: **thêm luật** (`ExitOnFailure`, mục "Build & test"; đèn nhập từ file, mục "Design principle") và **mô tả** (Renderer, Editor, vị trí fixture).

Commit code đi kèm (làm trước, đã build bằng MSVC, năm bộ test đạt): `a000674`, `2693adf`, `03c684f`, `8dfa370`, `a7a7b38`, `fe9744a`, `bf1f492`, `43c74a7`.

Đối chiếu với luật khác: không mâu thuẫn. Phơi sáng là của camera, còn tone mapping là của cả cảnh như ambient và `ShadowSettings`, nên câu "these settings are scene-wide" của mục Editor vẫn đúng và chỉ thêm câu nói riêng về phơi sáng.

| | Trước (`43c74a7`) | Sau (commit này (1064adc)) |
|---|---|---|
| Mục "Build & test", test | không nói gì; `assert` hỏng mở hộp thoại của MSVC và chờ bấm, ctest chỉ báo "Timeout" | `main()` của mọi executable test gọi `ExitOnFailure()` (`tests/ExitOnFailure.hpp`) trước tiên |
| Mục "Build & test", fixture | `features/` có `gltf/`, `glb/` | thêm `fbx/` |
| Mục "Design principle", đèn nhập từ file | chưa có | góc nón của engine là nửa góc; FBX ghi cả góc nên importer chia đôi (`ConeAngleToHalfAngle`); `range` của glTF vào `ImportedLight::Range`, 0 là không giới hạn; giữ `SceneImportFbxSpotCone` và `SceneImportLightRange` đạt |
| Mục "Core architecture", Renderer: bóng | atlas 2x2 ô (`MAX_SHADOW_MAPS = 4`) và 2 cubemap (`MAX_POINT_SHADOW_MAPS = 2`), cấp cho đèn gần camera nhất; texture unit 13–15 | mọi đèn trong `LightBlock` đều có chỗ (12 ô atlas, 16 cubemap trong một mảng), nở theo số đèn, mỗi ô vẫn rộng `AtlasSize / 2`; mỗi mesh chỉ vẽ vào map nhìn thấy nó (`LightFrustum`); texture unit 14–15 |
| Mục "Core architecture", Renderer: màu | chưa có | phơi sáng của camera (EV) và tone mapping của cảnh (`ToneMappingSpec`), áp ở cuối shader Phong, mặc định tắt |
| Mục "Editor", panel Lighting | ambient và `ShadowSettings` | thêm tone mapping, và `Viewport Exposure` của camera Editor |

---

## commit này (f99313f): normal map

Loại: **thêm luật** (mục "Design principle") và **mô tả** (danh sách thư viện ở mục "Build & test").

Commit code đi kèm (làm trước, đã build bằng MSVC, bốn bộ test đạt): `18ec207`.

Đối chiếu với luật khác: không mâu thuẫn. Luật "Importer conventions" vẫn giữ (không `FlipUVs`); luật mới thêm một cờ Assimp không được dùng, vì lý do khác.

| | Trước (`08f6257`) | Sau (commit này (f99313f)) |
|---|---|---|
| Mục "Design principle" | không có luật về normal map; importer bật `aiProcess_CalcTangentSpace` nhưng không ai đọc tangent | tangent giữ theo file, thiếu thì `MeshTangentGenerator` (MikkTSpace) tính; không dùng `aiProcess_CalcTangentSpace` (bitangent ngược chiều V ở Assimp 6.0.6); mesh tự dựng có UV cũng phải gọi generator; pháp tuyến gốc của mesh quyết định mặt sau và độ lệch bóng; nêu test và model phải kiểm |
| Mục "Build & test", thư viện | wxWidgets, Assimp, spdlog, glm, stb | thêm MikkTSpace (vcpkg; không có package thì CMake tải) |

---

## commit này (b038bbf): hệ thống Animation và panel Animator/Animation

Loại: **thêm** (mục Animation, luật `NodeRemoving`, executable `test_animation`) và **mô tả** (thứ tự system, nguồn Editor của `test_editor`).

Commit code đi kèm (làm trước, đã build bằng MSVC, năm bộ test đạt): `d4f693c` (gộp `2252013/AnTruong-Claude`, nguồn `0ed94ce`), `69ea0c3`, `e56c952`, `7ac5509`, `98ea0cb`, `6277361`, `f89eec7`.

| | Trước (`2c72710`) | Sau (commit này (b038bbf)) |
|---|---|---|
| Mục "Core architecture", Animation | chưa có | thêm mục Animation (`Systems/Animation/`: `AnimationSystem`, property registry, clip, state machine, `AnimatorComponent` với `SetParameter(name, value)` cho mọi kiểu tham số) |
| Mục "Core architecture", Application | "`ScriptSystem`, then `RendererSystem`" | "`ScriptSystem`, then `AnimationSystem`, then `RendererSystem`"; `AnimationSystem` chạy sau `ScriptSystem` cùng mức `Medium` |
| Mục "Editor" | không nhắc panel Animation | thêm panel Animator/Animation, chạy mỗi khung hình bằng `Time::GetDeltaTime()` (`TickAnimationPanels(frameTime)`); animator là `AnimatorSelection`; ai hủy node phải gọi `WxEditorWindow::NodeRemoving(node)` trước (`DeleteNode`, `NewScene`) |
| Mục "Build & test": test | bốn test | năm test (thêm `test_animation`, `ctest --preset vcpkg-debug -R animation`, headless) |
| Mục "Build & test": nguồn Editor của `test_editor` | "`Editor/Gizmo`, `Editor/Scene` ..." | thêm `Editor/Animation/AnimationEditing.cpp`, `AnimatorSelection.cpp` |

---

## commit này (b5c91cd): thống kê khung hình và thời gian nạp model của Editor

Loại: **mô tả** (mục "Editor"; không đổi luật khác).

Commit code đi kèm (làm trước, đã build bằng MSVC, bốn bộ test đạt): `4f7c762`, `c5ed2e2`.

| | Trước (`2c72710`) | Sau (commit này (b5c91cd)) |
|---|---|---|
| Mục "Build & test", "Editor" | không nhắc thanh trạng thái | ô phải của thanh trạng thái hiện FPS và ms do `FrameStatistics` tính (logic thuần, test được); thời gian nạp model là `ModelImportResult::LoadMilliseconds` do `ModelImport::Load` đo |

---

## `2c72710`: fixture glTF/GLB thuộc nhóm tính năng

Loại: **mô tả** (không đổi luật; sửa lại mô tả của `0215165` vì glTF/GLB cũ là fixture kiểm tính năng, không phải model để xem).

Commit code đi kèm (làm trước, đã build bằng MSVC, bốn bộ test đạt): `976513a` (chuyển `models/gltf`, `models/glb` sang `features/gltf`, `features/glb`; thêm `models/glb/TestCharacter.glb`); docs `a59d825`.

| | Trước (`d6e6966`) | Sau (commit này (2c72710)) |
|---|---|---|
| Mục "Build & test" | "`models/<format>/` (every file that is a model to view: `gltf`, `glb`, ...) and `features/` (`textures/`, `skybox/`)" | "`models/<format>/` (sample models to view ... `glb`, `fbx`, ...) and `features/` (files that test the other features: `gltf/` and `glb/` fixtures, `textures/`, `skybox/`); a glTF fixture's URIs start with `../textures/`" |
| Mục "Design principle", "Material alpha" | `tests/assets/models/gltf/alpha_modes.gltf` | `tests/assets/features/gltf/alpha_modes.gltf` |

---

## `0215165`: fixture test chia hai nhóm models và features

Loại: **mô tả** (không đổi luật; đường dẫn fixture trong mục "Build & test" và "Design principle" cho đúng với thư mục mới).

Commit code đi kèm (làm trước, đã build bằng MSVC, bốn bộ test `test_core`, `test_engine_logic`, `test_editor`, `test_wx_integration` đạt): `c64e8e6` (chuyển tệp, sửa đường dẫn và URI trong glTF); docs `67ebd0a`.

| | Trước (`b2274c2`) | Sau (commit này (0215165)) |
|---|---|---|
| Mục "Build & test" | "Fixtures live in `tests/assets` (`TEST_ASSET_DIR`)." | "... in two groups: `models/<format>/` (every file that is a model to view ...) and `features/` (`textures/`, `skybox/`); the images a glTF file points to are in `features/textures/`." |
| Mục "Design principle", "Material alpha" | `tests/assets/alpha_modes.gltf`, `tests/assets/alpha_modes_mask.gltf` | `tests/assets/models/gltf/alpha_modes.gltf`, `tests/assets/models/gltf/alpha_modes_mask.gltf` |

---

## `6b665bf`: framebuffer độ sâu có stencil tùy chọn

Loại: **mô tả** (không đổi luật nào; 1 đoạn của mục "Renderer" cho đúng với code hiện tại).

Commit code đi kèm (làm trước, đã build bằng MSVC, `ctest --preset vcpkg-debug` 4/4): `14feff8` (`CreateDepthFrameBuffer(width, height, withStencil = false)`, `IFrameDepthBuffer::HasStencil()`, texture `DEPTH24_STENCIL8`); docs `9b0967a`.

| | Trước (`01c8307`) | Sau (commit này (6b665bf)) |
|---|---|---|
| Mục "Core architecture", "Renderer" | "`IFrameDepthBuffer`s (depth texture only, no stencil: drivers may reject a separate stencil renderbuffer next to a depth texture; the shadow atlas)" | "depth texture, no stencil by default: ...; `CreateDepthFrameBuffer(width, height, true)` makes one `DEPTH24_STENCIL8` texture holding both, `HasStencil()`; the shadow atlas has none". Lý do giữ mặc định không stencil không đổi: renderbuffer stencil riêng cạnh texture độ sâu có thể bị driver từ chối; bản tùy chọn dùng một texture gộp nên không gặp vấn đề đó. |

Đối chiếu với luật khác: không mâu thuẫn. Luật "Material alpha", cách ShadowRenderer dùng atlas (không stencil) và bảng framebuffer của `BaseFrameBufferManager` không đổi; stencil chưa có nơi dùng trong engine, chỉ là khả năng của framebuffer.

---

## `75fa6c3`: texture của model nhập hiện ở Inspector

Loại: **mô tả** (không đổi luật nào; 1 đoạn của mục "Editor" cho đúng với code hiện tại).

Commit code đi kèm (làm trước, đã build bằng MSVC, `test_editor Texture` và `ctest --preset vcpkg-debug` 4/4, kiểm bằng cách chạy Editor trên `textured.gltf` và `embedded.glb`): `f32b63e` (`ImportedMaterial::*TextureSource`, `ModelImportResult::Textures`, `TextureLibrary::Register`); docs `a08999b`.

| | Trước (`01c8307`) | Sau (commit này (75fa6c3)) |
|---|---|---|
| Mục "Build & test", "Editor" | "(e.g. `EditorApplication::ImportModel` passes it to the model importer for the model's textures) instead of calling the `SystemManager` itself." | Thêm: "then registers the textures the import reports, `ModelImportResult::Textures`, with `TextureLibrary::Register` so the Inspector shows where they came from". |

Đối chiếu với luật khác: không mâu thuẫn. `Domain/` vẫn không biết `TextureLibrary` (importer chỉ ghi nguồn texture vào `ImportedMaterial`); Editor vẫn chỉ tới hệ thống ở `TextureLibrary` và `GridGizmo` (không thêm chỗ mới); luật "Importer conventions" không đổi.

---

## `0b64af1`: vật MASK đổ bóng đúng hình

Loại: **đổi luật** (1: "Material alpha"), **mô tả** (1: Renderer).

Commit code đi kèm (làm trước, đã build bằng MSVC, `ctest --preset vcpkg-debug` 4/4 và kiểm bằng mắt trong Editor trên `alpha_modes_mask.gltf` và `alpha_modes.gltf`): `80e9fa7` (hai shader độ sâu của bóng thử alpha, `IMaterialData::ApplyShadowMaterial`); docs `63b8964`.

### 1. Alpha của material: bóng

| | Trước (`bcf8795`, các lần sửa sau) | Sau (commit này (0b64af1)) |
|---|---|---|
| Mục "Design principle", "Material alpha" | "`Mask` sets `PhongMaterialData::AlphaCutoff` and the default Phong shader discards the pixels below it; `Opaque` ignores alpha." Kiểm bằng `alpha_modes.gltf` (BLEND) và `alpha_modes_mask.gltf` (MASK). Không nói về bóng; shader độ sâu không thử alpha nên vật MASK đổ bóng hình vuông (lỗi đã biết sau merge). | Thêm: các shader độ sâu của bóng cũng discard (`ShadowRenderer` gọi `IMaterialData::ApplyShadowMaterial` mỗi mesh, `PhongMaterialData` ghi các uniform `SHADER_UNIFORM_SHADOW_ALPHA_*`): vật MASK chỉ đổ bóng phần đặc, không bao giờ hình vuông. Đổi shader độ sâu phải giữ các kiểm tra alpha cutoff của `ShadowApplication` (`test_wx_integration`) và kiểm trong Editor trên `alpha_modes_mask.gltf` với một đèn đổ bóng. |

### 2. Renderer (mô tả)

| | Trước (`01c8307`) | Sau (commit này (0b64af1)) |
|---|---|---|
| Mục "Core architecture", "Renderer" | "`ShadowRenderer` draws them before the scene (meshes that are opaque and whose `MeshConfigComponent::CastShadows` isn't off)" | Thêm: "a material with an alpha cutoff casts the shadow of its opaque part only". |

Đối chiếu với luật khác: không mâu thuẫn. Luật "`Core/` chỉ biết cutoff, không biết `AlphaMode`" vẫn đúng (`ApplyShadowMaterial` chỉ dùng `AlphaCutoff`, `Diffuse.Alpha`, màu đỉnh, texture); luật "một bộ sắp xếp blending" không liên quan (mesh blending vẫn không đổ bóng).

---

## `b6e0626`: không dựng lại property grid sau khi ô combo đổi

Loại: **thêm luật** (1).

Commit code đi kèm (làm trước, đã build bằng MSVC và kiểm bằng cách chạy Editor, như luật hiện có cho panel/inspector): `635d042` (sửa crash khi đổi ô combo: `LightingPanel` cập nhật tại chỗ, `CameraInspector` hiện cả hai ô); docs `56e8a63`.

| | Trước (chưa có luật) | Sau (commit này (`b6e0626`)) |
|---|---|---|
| Mục "Build & test", "Editor" | Không nói gì; `InspectorPanel` dựng lại grid khi `Apply` trả `true`, kể cả từ ô combo (Camera > Projection), `LightingPanel` dựng lại sau mọi thay đổi. Hai chỗ này làm Editor crash (có từ `8456413`, ghi ở Resolve 8.6 của merge `18e9147`). | "A change of a choice (`AddEnum`) field never rebuilds a property grid": `IComponentInspector::Apply` trả false cho ô đó (hiện đủ mọi ô thay vì đổi bộ ô), `LightingPanel` cập nhật tại chỗ; kèm lý do (xóa grid khi combo còn sống làm nó vẽ danh sách lựa chọn đã giải phóng). |

Đối chiếu với luật khác: không mâu thuẫn. Luật "inspector cho loại component mới" vẫn giữ (inspector mới tuân thủ luật này nếu có ô `AddEnum`); luật "panel kiểm bằng cách chạy Editor" không đổi, nên luật mới chưa có test tự động (thêm target test có cửa sổ cho panel là việc có thể làm sau).

---

## `37ff1e3`: `dt` của `Update` sau khi sửa lỗi

Loại: **mô tả** (không đổi luật nào; 1 đoạn cho đúng với code hiện tại).

Commit code đi kèm (làm trước, đã build bằng MSVC, `test_core` 20/20, `ctest --preset vcpkg-debug` 4/4): `61fb49d` (`Update` nhận thời gian thật của frame, phần dư sang `Time::GetFixedRemainder()`); docs `24cba58`.

| | Trước (`01c8307`) | Sau (commit này (`37ff1e3`)) |
|---|---|---|
| Mục "Core architecture", "Application" | "Known bug (from `421acf4`, ...): `dt` ... is currently the remainder `now - fixedTime` ...; the fix gives `Update` the real frame time and moves the remainder to `GetFixedRemainder()`. Don't write new code that relies on `dt` being the remainder." | "`dt` (`Time::GetDeltaTime()`) is the frame's real time (since the previous frame, at most `MaxFrameDeltaTime`); what is left after the fixed steps (0 ≤ r < `FixedDeltaTime`) is `Time::GetFixedRemainder()`, for interpolating between two fixed states." |

Đối chiếu với luật khác: không mâu thuẫn. Ví dụ tên test tạm `ApplicationLoop_temp_UpdateGetsFrameTime` (mục "Changing code that has tests") chính là bản tạm đã dùng cho commit code này.

---

## `01c8307`: luật sau merge `2252013/AnTruong-Claude`

Loại: **đổi luật** (1: mục 1), **mô tả** (5: mục 2 đến 6), cộng một chỗ sửa trong chính file này (mục 7).

Commit code đi kèm (làm trước, đã build bằng MSVC và chạy `ctest --preset vcpkg-debug`: core, engine_logic, wx_integration, editor đều pass): merge `18e9147` (`2252013/AnTruong-Claude` vào `integration/merge-AnTruong-Claude`, mỗi resolve ghi trong message của nó) và commit docs `a5eb625`.

### 1. Tên test tạm

| | Trước (`ec89b12`) | Sau (commit này (`01c8307`)) |
|---|---|---|
| Mục "Build & test", "Changing code that has tests" | Test tạm có hậu tố `_temporary` (hàm `TestXxx_temporary`, tên trong bảng `Xxx_temporary`). | Test tạm tên `_temp_<WhatItChecks>` theo test gốc (hàm `TestXxx_temp_<WhatItChecks>`, bảng `Xxx_temp_<WhatItChecks>`, vd `ApplicationLoop_temp_UpdateGetsFrameTime`): phần sau `_temp_` (PascalCase) nói hành vi mới mà test kiểm, nên chỉ nhìn tên là biết vì sao nó có. Mọi test tạm của một chương trình chạy bằng bộ lọc `_temp_`. |
| Mục "Design principle", "Commits" | "A code commit never contains a `_temporary` test." | "A code commit never contains a `_temp_` test." (khớp tên mới) |

Lý do: khi merge (resolve 3) có năm test tạm cùng lúc; hậu tố chung `_temporary` không nói test nào kiểm gì, và không chạy riêng được cả nhóm.

### 2. Vòng lặp `Application` (mô tả)

| | Trước (`ffcf4ad`, các lần sửa sau) | Sau (commit này (`01c8307`)) |
|---|---|---|
| Mục "Core architecture", "Application" | `BeginLoop` → `OnLoopClient` → `SystemManager::Update(dt)` → `EndLoop`. | Thêm `RunFixedUpdates` sau `BeginLoop` (`Time::StepFixed`, `FixedDeltaTime` mặc định 0.02 s và phải > 0, bù tối đa `MaxFrameDeltaTime` 0.3333 s mỗi frame); `ISystem` và `Script` có `OnFixedUpdate`. Ghi rõ **lỗi đã biết** (từ `421acf4`): `dt` hiện là phần dư `now - fixedTime`, không phải thời gian thật của frame; bản sửa (commit riêng) đưa phần dư sang `GetFixedRemainder()`. Không viết code mới dựa vào việc `dt` là phần dư. |

Bản gộp tự động của `CLAUDE.md` hai nhánh mô tả phần dư như hành vi đúng ("like Unity"); câu đó không được giữ.

### 3. Renderer (mô tả)

| | Trước (`a2f09f9`, các lần sửa sau) | Sau (commit này (`01c8307`)) |
|---|---|---|
| Mục "Core architecture", "Renderer" | Vẽ mesh, camera, đèn; `BaseFrameBufferManager` không nói tạo gì; framebuffer tên `OpenglColorFrameBuffer`, `OpenglDepthFrameBuffer` (tên không còn đúng). | Thêm skybox (chỉ của Node gốc, bố cục một ảnh qua `Resource/CubeMapLayout/`), bóng (`Shadow/`, cấp ô atlas/cubemap, `ShadowSettings` chung trong `LightManager`, `ISoftShadowStrategy`, texture unit 13–15), ba loại framebuffer (`IFrameColorBuffer`, `IFrameDepthBuffer` **không stencil**, `IFrameDepthCubeBuffer`), tên lớp đúng `OpenglFrameColorBuffer`, `OpenglFrameDepthBuffer`, `OpenglFrameDepthCubeBuffer`. |

Framebuffer độ sâu không có stencil vì resolve 5 của merge đã bỏ renderbuffer stencil riêng (driver có thể từ chối tổ hợp đó).

### 4. Editor (mô tả)

| | Trước (`8456413`, các lần sửa sau) | Sau (commit này (`01c8307`)) |
|---|---|---|
| Mục "Build & test", "Editor" | Inspector mới đăng ký trong `InspectorPanel::SetEditor`. | Thêm ví dụ `SkyboxInspector` (nạp cubemap qua `TextureLibrary`); panel Lighting chỉnh ambient và `ShadowSettings` qua `EditorApplication` tới singleton `LightManager` (không phải system), là cấu hình chung của cả cảnh. |

### 5. Mở model bằng kéo thả (mô tả)

| | Trước (`013afc2`) | Sau (commit này (`01c8307`)) |
|---|---|---|
| Mục "Build & test", dòng về `test_editor` | "File > Open Model (`Ctrl+O`) adds a model to the scene as a tree of Nodes" | Thêm: "or a model file dropped on the window" (kéo thả của 2252013, nay đi qua `ImportModel` của integration, resolve 1). |

### 6. Alpha của material (mô tả)

| | Trước (`bcf8795`) | Sau (commit này (`01c8307`)) |
|---|---|---|
| Mục "Design principle", "Material alpha" | Kiểm bằng `tests/assets/alpha_modes.gltf` "(BLEND, and a MASK copy)": bản MASK chưa có trong repo. | Kiểm bằng `alpha_modes.gltf` (BLEND) và `tests/assets/alpha_modes_mask.gltf` (MASK, `alphaCutoff` 0.3), thêm ở resolve 1. |

### 7. Sửa trong `claude-changelog.md`

Mục "Cách ghi" ghi chữ giữ chỗ khi viết là `` `commit này (`b0eff0d`)` ``: một commit điền hash trước đây (cho `b0eff0d`) đã thay nhầm cả chữ giữ chỗ trong câu của luật. Trả lại đúng chữ giữ chỗ `hash chờ điền` như luật trong `CLAUDE.md` (mục "Design principle"). Không đổi luật. Từ nay commit điền hash chỉ thay các ô của mục mới và bảng tra nhanh.

Đối chiếu với luật khác: không mâu thuẫn. Luật "chạm hệ thống" không đổi (panel Lighting không gọi `SystemManager`); luật "không thêm đường song song" vẫn giữ (`ShadowRenderer` do `RendererSystem` sở hữu, không phải system riêng); luật phân tầng không đổi.

---

## `21ee250`: ghi chú yêu cầu OpenGL của test wx

Loại: **mô tả** (không đổi luật nào; 1 ghi chú cho đúng với code hiện tại).

Commit code đi kèm: `0f22ff9` (nâng OpenGL tối thiểu lên 4.1: GLAD, context của `WxWindow` và Editor, `test_wx_integration`). Ghi chú sai từ khi commit code đó đổi mức tối thiểu từ 3.3 lên 4.1.

| | Trước (bản gần nhất của ghi chú) | Sau (commit này (`21ee250`)) |
|---|---|---|
| Ghi chú điều kiện chạy `wx_integration`, mục "Build & test" | (`ffcf4ad`) `# needs a display + OpenGL 3.3` | `# needs a display + OpenGL 4.1` |

Đối chiếu với luật khác: không mâu thuẫn. Không có luật nào đổi nên không ảnh hưởng luật "chạm hệ thống", "phân tầng" hay "commit code trước, commit luật sau".

---

## `b0eff0d`: sửa hai ghi chú lỗi thời trong CLAUDE.md

Loại: **mô tả** (không đổi luật nào; 2 ghi chú cho đúng với code hiện tại).

Commit code đi kèm: không có. Hai ghi chú sai từ trước vì code đã đổi (`DomainDemo` không còn gọi `RenderModel`/`AssimpModelImporter`; README đã được viết lại và không còn nhắc target `InputProcessor`).

| | Trước (bản gần nhất của ghi chú) | Sau (commit này (`b0eff0d`)) |
|---|---|---|
| Ghi chú về target build, mục "Build & test" | (`ffcf4ad`) "README mentions an `InputProcessor` target ... only defines `engine`, `DomainDemo` and the two tests. Check before you rely on it." | Không có target `InputProcessor` (`examples/gltf_viewer.cpp` không được build); các target thật là `engine`, `DomainDemo`, `Editor`, bốn test; `DomainDemo` và Editor không nhận đối số. |
| Ngoại lệ "đường import cũ", mục "Design principle" | (`ec89b12`) Đường cũ "is still used by `DomainDemo` (`main.cpp`) and the older tests". | Đường cũ không còn được `DomainDemo` hay Editor dùng; chỉ `test_engine_logic`, `test_wx_integration` và `examples/gltf_viewer.cpp` (không build) còn dùng. Phần luật (code mới đi qua `AssimpSceneImporter` → `ModelNodeBuilder`; đường cũ để di chuyển rồi gỡ, không mở rộng) giữ nguyên. |

Đối chiếu với luật khác: không mâu thuẫn. Không có luật nào đổi nên không ảnh hưởng luật "chạm hệ thống", "phân tầng" hay "commit code trước, commit luật sau".

---

## `bcf8795`: quy ước alpha của material

Loại: **thêm luật** (1 luật: "Material alpha" trong mục "Design principle" của `CLAUDE.md`).

Commit code đi kèm (commit riêng, làm trước): `3e63790` (importer đọc `alphaMode`), `3e0d853` (`ModelNodeBuilder` chỉ blending cho `Blend`), `0b95414` (`AlphaCutoff` trong `PhongMaterialData` và shader).

| | Trước (`ff57e6d`, bản gần nhất của mục "Design principle") | Sau (commit này (`bcf8795`)) |
|---|---|---|
| Nguồn của alpha | Không có luật. Blending bật khi `BaseColor.a < 0.999`, alpha trong texture bị bỏ (lông sói hiện thành khối trắng), glTF `OPAQUE` với alpha nhỏ hơn 1 vẫn bị blending sai đặc tả. | Importer đọc `alphaMode`/`alphaCutoff` vào `ImportedMaterial` (`Opaque`, `Mask`, `Blend`); định dạng không có khoá này: `Blend` khi opacity < 1. Alpha trong texture không tự bật blending. |
| Cách vẽ theo chế độ | Chỉ có blending. | `Blend`: `MeshConfigComponent` blending, depth chỉ đọc. `Mask`: `PhongMaterialData::AlphaCutoff`, shader `discard` pixel dưới ngưỡng. `Opaque`: bỏ qua alpha. |
| Sắp xếp vật trong suốt | Đã có trong `RendererSystem` nhưng chưa được ghi thành luật. | Ghi rõ: sắp xếp là việc của `RendererSystem` (`RenderOrder`, rồi xa đến gần), không thêm cái thứ hai. |
| Ranh giới `Core/` và `Domain/` | Không nói. | `Core/` chỉ biết ngưỡng `AlphaCutoff`, không biết `AlphaMode` (nằm ở `Domain/`), đúng luật phân tầng. |

Đối chiếu với luật khác: không mâu thuẫn. Luật "Importer conventions" (`ff57e6d`) giữ nguyên; luật "chạm hệ thống" và "commit code trước, commit luật sau" không bị ảnh hưởng (ba commit code đứng trước commit này (`bcf8795`)).

---

## `ff57e6d`: quy ước UV và tìm texture của importer

Loại: **thêm luật** (1 luật: "Importer conventions" trong mục "Design principle" của `CLAUDE.md`).

Commit code đi kèm (commit riêng, làm trước): `7a038ea`. Bỏ `aiProcess_FlipUVs` khỏi `AssimpSceneImporter`, thêm `ResolveTexturePath`, thêm hai test `SceneImportTextureCoordinates` và `SceneImportTextureFallback`.

| | Trước (`ec89b12`, bản gần nhất có mục "Design principle" liên quan) | Sau (commit này (`ff57e6d`)) |
|---|---|---|
| Quy ước UV của importer | Không có luật. `AssimpSceneImporter` dùng `aiProcess_FlipUVs`, lật V hai lần với glTF (Assimp đã đảo V, `OpenglTexture` lại lật ảnh) nên thân sói glTF hiện đen. | UV giữ theo quy ước Assimp (gốc dưới-trái), importer không dùng `aiProcess_FlipUVs`; đổi cờ importer hay cách tìm texture phải giữ hai test mới pass và kiểm trên một model glTF, một model FBX. |
| Đường dẫn texture gãy | Không có luật. Importer ghép `thư mục model / tên` nên đường dẫn tuyệt đối của FBX bị bỏ qua và texture không nạp được. | `ResolveTexturePath` thử: đường dẫn gốc, tên file cạnh model, thư mục `textures` cạnh model; fallback mới thêm ở đó, không thêm ở nơi gọi. |
| Đường import cũ (`AssimpModelImporter`) | Giữ nguyên. | Giữ cờ riêng cho tới khi gỡ; luật mới chỉ áp dụng cho `AssimpSceneImporter`. |

Đối chiếu với luật khác: không mâu thuẫn. Luật "đường import cũ" vẫn đúng (đường cũ vẫn còn `FlipUVs` và không bị đổi trong lần này), luật "chạm hệ thống" không bị ảnh hưởng, và luật "commit code trước, commit luật sau" được giữ (`7a038ea` trước commit này (`ff57e6d`)).

---

## `753852b`: luật ghi hash cạnh "commit này"

Loại: **đổi luật** (2 luật: mục 1 và 2).

### 1. Hash đi kèm "commit này"

| | Trước (`ec89b12`) | Sau (commit này (`753852b`)) |
|---|---|---|
| Mục "Cách ghi" | "Hash của commit chứa mục đó ghi là "commit này" cho tới khi commit xong, sau đó thay bằng hash thật ở lần sửa luật kế tiếp." | Mỗi "commit này" phải kèm hash ngay sau (trừ khi chỉ nhắc tới chính cụm từ đó trong dấu ngoặc kép). Lúc viết ghi `hash chờ điền`; ngay sau khi commit, một commit nhỏ chỉ thay chỗ đó bằng hash thật. Commit điền hash không viết "commit này" và không cần mục riêng. |
| Mục "Design principle" của `CLAUDE.md` | Luật ghi changelog không nhắc tới hash. | Thêm câu tương ứng (xem mục 2). |

Áp dụng ngược: mọi chỗ cũ ghi "commit này" đã được kèm hash thật (`ec89b12` cho mục `ec89b12` và bảng tra nhanh, `013afc2` cho mục `013afc2`); câu "Được hoàn thiện ở commit này" trong mục `98fb241` đổi thành "ở `013afc2`"; tiêu đề "Commit này (chưa có hash)" đổi thành `ec89b12`.

### 2. Commit điền hash là ngoại lệ của quy tắc commit

| | Trước (`ec89b12`) | Sau (commit này (`753852b`)) |
|---|---|---|
| Mục "Commits" | "a rules change is its own commit (`CLAUDE.md` + `claude-changelog.md` together) ..." | Thêm: commit nhỏ chỉ điền hash vào changelog là ngoại lệ, chỉ sửa `claude-changelog.md`, vì nó không đổi luật. |

---

## `ec89b12`: gỡ code chết của lớp viewer master

Loại: **đổi luật** (5 luật: mục 1, 2, 3, 5, 6), **thêm luật** (1: mục 4).

Commit code đi kèm (commit riêng, làm trước): `69857f1`. Xoá `Domain/Scene/*`, `tests/test_scene.cpp`, `tests/test_scene_gl.cpp`; cập nhật `msvc/engine.vcxproj(.filters)` và `README.md`; thêm `TestSceneImportKeepsGeometry` và bộ lọc tên cho `test_engine_logic`.

### 1. Lớp viewer của `master`

| | Trước (`013afc2`) | Sau (commit này (`ec89b12`)) |
|---|---|---|
| Mục "Design principle" | "Don't bring in the `master` viewer layer (`Domain/Scene/*` ...)": lớp đó vẫn nằm trong repo (không được biên dịch). | "Don't bring back the `master` viewer layer. It was removed (...) and is only in the git history." Ý tưởng từ lớp đó vẫn được phép tái hiện trên thiết kế ECS/Node. |

### 2. Ngoại lệ "đường import cũ"

| | Trước (`013afc2`) | Sau (commit này (`ec89b12`)) |
|---|---|---|
| Mục "Known exception" | Ngoài đường `RenderModel`, câu cuối nói `Domain/Scene/*`, `tests/test_scene*.cpp` và `main_viewer_old.cpp` "không được biên dịch và không được dùng lại". | Bỏ câu cuối: các file đó đã bị xoá (hoặc không nằm trong git), không còn gì để cảnh báo. Ngoại lệ chỉ còn đường `RenderModel`/`AdsMaterial`. |

Ghi chú: `main_viewer_old.cpp` chưa bao giờ nằm trong git; nó vẫn là file cục bộ của máy bạn, chưa bị xoá.

### 3. Cách chạy từng nhóm test của `test_engine_logic`

| | Trước (`013afc2`) | Sau (commit này (`ec89b12`)) |
|---|---|---|
| Mục "Build & test" | "Each of `tests/test_engine_logic.cpp` and `tests/test_wx_integration.cpp` is its own `main()` ... To run a single group, temporarily comment out the other calls in `main()`." | `test_engine_logic` liệt kê test trong một bảng ở `main()` và nhận bộ lọc theo tên (`test_engine_logic Geometry`; bộ lọc không khớp test nào thì fail). Test mới phải thêm vào bảng đó. Chỉ `test_wx_integration` còn phải comment tạm các lời gọi khác. Thêm một dòng ví dụ vào khối lệnh. |

### 4. Luật mới: test tạm khi sửa code

| | Trước (`013afc2`) | Sau (commit này (`ec89b12`)) |
|---|---|---|
| Sửa code có test | Không có luật; test được sửa cùng lúc với code. | Khi sửa code ảnh hưởng test hiện có, không sửa test gốc trước. Viết test tạm tương đương cho hành vi mới, cùng file, hậu tố `_temporary` (hàm `TestXxx_temporary`, tên trong bảng `Xxx_temporary`); test gốc giữ nguyên. Sau khi code đã build và được xác nhận, mới cập nhật test gốc theo hành vi mới và xoá bản `_temporary`. Test `_temporary` không bao giờ được commit. Thay đổi không đụng test hiện có (code mới kèm test mới, doc, file build) thì không cần test tạm. |

Luật chỉ áp dụng từ commit này (`ec89b12`) trở đi; việc xoá `Domain/Scene` và test của nó (làm trước khi có luật) không phải theo luật này, và test bù `TestSceneImportKeepsGeometry` là test mới nên không cần bản tạm.

### 5. Bổ sung vào quy tắc commit

| | Trước (`013afc2`) | Sau (commit này (`ec89b12`)) |
|---|---|---|
| Mục "Commits" | "... the rules commit comes after the code has been built and tested." | Thêm: "A code commit never contains a `_temporary` test." (khớp với luật test tạm ở trên). |

### 6. Thứ tự trong changelog

| | Trước (`013afc2`) | Sau (commit này (`ec89b12`)) |
|---|---|---|
| Luật "record it in `claude-changelog.md`" | Không nói thứ tự; bảng tra nhanh xếp luật cũ trước, các mục chi tiết xếp mới trước (không thống nhất). | Thêm: "Newest entries go on top, in the entries and in the lookup table." Bảng tra nhanh xếp theo lần thay đổi gần nhất, mới nhất trên cùng. |

---

## `013afc2`: làm hết mâu thuẫn giữa các luật, thêm changelog

Loại: **đổi luật** (4 luật), **thêm luật** (3), **sửa mô tả** (3).

### 1. Truy cập hệ thống của Editor

Luật gốc thêm ở `58d28d1`; bị nới ở bản nháp chưa commit (đã hoàn lại, không bao giờ vào lịch sử git); `ba81bb0` thêm câu "Only the Editor ... may use `SystemManager`".

| | Trước (`b17b4b4`) | Sau (commit này (`013afc2`)) |
|---|---|---|
| Mục "Editor" | `TextureLibrary` và `GridGizmo` là "the only places the Editor, as a tool, reaches a system". | Vẫn là "the only two places". Thêm: phần còn lại của Editor cần resource manager thì hỏi `TextureLibrary::GetResourceManager()` (ví dụ `EditorApplication::ImportModel`), không tự gọi `SystemManager`. |
| Mục "Design principle" | "Only the Editor, as a tool, may use `SystemManager::GetSystem<T>()`." (rộng hơn mục Editor: cho phép mọi chỗ trong Editor) | Giới hạn vào đúng hai chỗ mà mục Editor liệt kê; chỗ mới cần đi qua bước "nói trước, cập nhật file này". |

Mâu thuẫn đã sửa: hai câu trên cùng nói về một việc nhưng một câu cho phép "mọi chỗ của Editor", câu kia chỉ "hai chỗ".

Thay đổi code đi kèm (commit riêng `905902a`): thêm `TextureLibrary::GetResourceManager()`; `ImportModel` dùng nó thay cho `SystemManager`.

### 2. Phân tầng thư mục

| | Trước (`ba81bb0`) | Sau (commit này (`013afc2`)) |
|---|---|---|
| Quan hệ phụ thuộc | "`Core/` knows nothing about `Domain/` or `Editor/`; `Domain/` may use `Core/`; the Editor is a tool on top of `Core/`." | Chuỗi `Core/` ← `Domain/` ← `Editor/`. `Domain/` không dùng `Editor/`. Editor được dùng `Domain/` **chỉ** để import model, qua `Editor/Scene/ModelImport`. |

Mâu thuẫn đã sửa: luật cũ không cho phép Editor dùng `Domain/`, nhưng `ModelImport` (File > Open Model) dùng `AssimpSceneImporter` và `ModelNodeBuilder` của `Domain/`. Chọn sửa luật vì import model là việc của `Domain/` (importer), còn Editor chỉ là nơi gọi; chép importer vào Editor sẽ tạo đường import thứ hai.

### 3. Quy ước đặt tên, định dạng và namespace theo thư mục

| | Trước (`ba81bb0`) | Sau (commit này (`013afc2`)) |
|---|---|---|
| Mục "Design principle" | "Follow the existing conventions (single namespace `CoreEngine`, ...)" áp dụng cho mọi tính năng. | Theo quy ước của **thư mục đang sửa**: `Core/` dùng `CoreEngine`, `Domain/` dùng namespace và style riêng, `Editor/` dùng `namespace Editor`. Các quy ước chung (`Unique`/`Shared`, factory, `IP_*`, tên hàm input) vẫn áp dụng mọi nơi. |
| Mục "Coding rules" | "`Core/` follows these rules" và "Everything in `namespace CoreEngine`." | Nói rõ phạm vi: luật này là của `Core/`; `Editor/` theo cùng luật nhưng dùng `namespace Editor`; `Domain/` giữ style hiện có (tab, K&R, `Model` / `Domain::Camera::...`), file mới trong `Domain/` theo style file bên cạnh, không reformat file cũ. |

Mâu thuẫn đã sửa: luật "single namespace `CoreEngine`" mâu thuẫn với `namespace Editor` và `namespace Model` đang tồn tại và được chính `CLAUDE.md` mô tả.

### 4. Ngoại lệ cho "không thêm đường song song"

| | Trước (`ba81bb0`) | Sau (commit này (`013afc2`)) |
|---|---|---|
| Luật "Don't add a parallel path" | Không có ngoại lệ, dù đường import cũ (`AssimpModelImporter` → `RenderModel`/`AdsMaterial`, có draw path riêng) vẫn tồn tại. | Thêm mục "Known exception": đường cũ còn dùng bởi `DomainDemo` và test cũ; code mới đi qua `AssimpSceneImporter` → `ModelNodeBuilder`; đường cũ sẽ được chuyển và gỡ, không mở rộng. `Domain/Scene/*`, `tests/test_scene*.cpp`, `main_viewer_old.cpp` không được biên dịch và không được dùng lại. |

Mâu thuẫn đã sửa: luật cấm đường song song nhưng repo đang có một đường song song. Ghi nó là ngoại lệ tạm thời có hướng xử lý thay vì để luật bị vi phạm im lặng.

### 5. Luật mới

- "Whenever a rule in this file is added, changed or removed, record it in `claude-changelog.md` in the same commit ..." (xem mục "Cách ghi" ở đầu file này).
- Trước khi thêm luật phải đối chiếu với các luật khác; mâu thuẫn thì sửa trong cùng thay đổi.
- Quy tắc commit: thay đổi luật (`CLAUDE.md` + `claude-changelog.md`) là một commit riêng, làm sau commit code đã build và test; không gộp vào commit code, và không commit changelog trước khi code mô tả trong đó được test.

### 6. Sửa mô tả (không đổi luật)

- Câu "**Only Wx/OpenGL/SpdLog sources are compiled**;" bị cụt sau lần merge `98fb241` (nguyên bản có liệt kê `Core/Input/GLFW`, `Core/Window/GLFW`, `Core/UI/Imgui`). Hoàn thiện câu: không có backend GLFW hay ImGui trong cây thư mục (đã kiểm tra `Core/Input`, `Core/Window`, `Core/UI`).
- Danh sách project Visual Studio thêm `Editor` và `test_editor` cho khớp `msvc/generate.py`.
- Mục `test_editor` nhắc `ModelImport`, `NodeBounds` và File > Open Model (`Ctrl+O`): phần này thêm trong lúc làm tính năng, gộp vào commit này (`013afc2`).

---

## `b17b4b4`: thêm `test_editor`

Loại: **thêm luật**.

| | Trước (`ba81bb0`) | Sau (`b17b4b4`) |
|---|---|---|
| Test Editor | Không có luật; chỉ có `test_core`, `test_engine_logic`, `test_wx_integration`. | "`tests/test_editor.cpp` is headless like `test_core` ... Put the logic of a new Editor feature there; add its `.cpp` to that list when it needs no wx." Thêm dòng `ctest -R editor`. |

## `ba81bb0`: thêm nguyên tắc tôn trọng thiết kế gốc

Loại: **thêm luật** (mục "Design principle: respect the AnTruong-Claude design").

| | Trước (`2891162`) | Sau (`ba81bb0`) |
|---|---|---|
| Tính năng mới | Không có luật về việc phải giữ thiết kế nào. | Dựng trên ECS + `Node` + `RendererSystem`; không thêm đường song song; không mang lớp viewer của `master` (`Domain/Scene/*`, nlohmann-json); giữ phân tầng; client không chạm hệ thống, chỉ Editor (tool) được dùng `SystemManager`; theo quy ước hiện có; muốn đổi thiết kế thì nói trước và cập nhật file này. |

Ghi chú: ở thời điểm này luật "Editor chạm hệ thống" và luật phân tầng chưa nhắc tới việc Editor dùng `Domain/`; đó là nguồn của các mâu thuẫn được sửa ở mục đầu tiên phía trên.

## `98fb241`: merge `2252013/AnTruong-Claude` vào `integration/merge-AnTruong-Claude`

Loại: **mô tả** (ngoài ý muốn).

| | Trước | Sau (`98fb241`) |
|---|---|---|
| Câu về các nguồn được biên dịch | "**Only Wx/OpenGL/SpdLog sources are compiled**; `Core/Input/GLFW`, `Core/Window/GLFW` and `Core/UI/Imgui` are not in the build." | Câu bị cụt ở dấu `;`. Được hoàn thiện ở `013afc2`. |
