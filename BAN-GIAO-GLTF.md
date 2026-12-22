# Bàn giao: xem file glTF đạt tiêu chuẩn của Khronos

Cập nhật: 2026-12-22. Code được đối chiếu ở commit `398ad19`, nhánh `claude/animation-normal-map`. Bước 0 đã xong phần đọc và thiết kế; đang chờ chủ repo trả lời mục 6.

**Từ đó đến nay** (`7bda84d`, nhánh `claude/merge-importer-exporter-clang-389bab`): importer glTF không còn qua Assimp; animation của node, `CUBICSPLINE` và camera trong file đã đọc được. PBR (bước 1 và 2) và `KHR_materials_unlit` đã xong trên nhánh `claude/pbr-gltf-importer-exporter-e8f175`; kết quả và lựa chọn của chủ repo ở mục B1 của [BAN-GIAO-IMPORTER-EXPORTER.md](BAN-GIAO-IMPORTER-EXPORTER.md). Khác với đề nghị ở mục 6: GLSL tự viết theo công thức, không chuyển thể code của Khronos, và BRDF không chia cho π. Còn lại: bước 3 (B2), bước 4 (IBL) trở đi. Số dòng và mục 3 dưới đây chưa được cập nhật theo.

Đọc trước: `CLAUDE.md` (luật làm việc), [BAN-GIAO.md](BAN-GIAO.md) (tình trạng các nhánh, cách build), [docs/02-KIEN-TRUC-MA-NGUON.md](docs/02-KIEN-TRUC-MA-NGUON.md) (kiến trúc).

## 1. Mục tiêu

Editor mở một file glTF 2.0 và hiển thị đúng như trình xem tham chiếu của Khronos. "Đạt" được đo bằng hai mức:

- **Mức A, hình ảnh:** tự chụp 21 ảnh của bộ kiểm 3D Commerce Viewer Certification và đạt ngưỡng ở mục 2.
- **Mức B, phần lõi glTF 2.0:** hiển thị đúng các file mẫu của Khronos liệt kê ở mục 5, gồm cả skin, morph target, animation, camera, điểm và đường.

Tài liệu của Khronos nói trình xem muốn được chứng nhận cần hiển thị mọi khả năng nêu trong đặc tả glTF 2.0, nên mức B cũng thuộc tiêu chuẩn, không phải phần thêm.

**Ngoài phạm vi:**

- Nộp hồ sơ chứng nhận thật. Việc đó cần công ty ký thỏa thuận với Khronos và trả phí hằng năm. Vì vậy chỉ được ghi "đạt bộ kiểm công khai khi tự kiểm", không được ghi "đã được Khronos chứng nhận".
- Phần mở rộng ngoài `KHR_texture_transform`: Draco, KTX2, WebP, clearcoat, transmission, sheen và các phần khác.
- Lưu cảnh, undo, Play mode, vật lý.

## 2. Tiêu chí của Khronos

Nguồn, đã đọc bản gốc ngày 2026-12-22:

- Kho [KhronosGroup/3DC-Certification](https://github.com/KhronosGroup/3DC-Certification), tài liệu V1.1.1, commit `b72468a7a5` (2022-03-03).
- [Đặc tả glTF 2.0](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html).
- Mã nguồn trình xem mẫu [3DC-Sample-Viewer](https://github.com/KhronosGroup/3DC-Sample-Viewer), commit `3d58511882` (2021-06-18), và bộ vẽ nó dùng, [glTF-Sample-Viewer](https://github.com/KhronosGroup/glTF-Sample-Viewer) bản 1.0.7, commit `9e097edbf9` (2021-06-01).

**Khả năng bắt buộc**

- Vật liệu PBR metallic-roughness theo shader chuẩn của glTF hoặc rất gần nó.
- Chiếu sáng bằng ảnh môi trường (IBL) đọc từ file `.hdr`.
- Trong suốt (`BLEND`), sắp xếp theo chiều sâu đúng.
- Nhiều hơn một bộ UV.
- `KHR_texture_transform`.
- Camera lấy vị trí, hướng và góc nhìn từ file glTF; chỉnh được độ phơi sáng.
- Dựng hình thời gian thực (rasterization), không dùng path tracing.

**Cách chụp**

- Ảnh PNG 1024 × 1024, RGB 24 bit, nền trắng `0xFFFFFF`. Ảnh môi trường chỉ chiếu sáng, không hiện làm nền.
- IBL mặc định là `Neutral.hdr`, quay sao cho khe hẹp giữa hai tấm lụa nằm ở hướng trước của trình xem (nhiều trình xem phải quay 92 hoặc -92 độ).
- Hiệu chỉnh theo thứ tự: vật thang xám trước, sau đó tới khối lập phương và quả cầu.

| Model | Số ảnh | Kiểm cái gì |
|---|---|---|
| AnalyticalCubes | 1 | Bảng màu sRGB, các hàng metallic và roughness |
| AnalyticalGrayscale | 1 | Thang xám, dùng để chỉnh độ sáng đầu ra |
| AnalyticalSpheres | 4 | Như khối lập phương, dưới bốn IBL (Neutral, Cannon, Street, Studio) |
| GreenChair | 3 | `KHR_texture_transform`, normal map trên vải |
| Mixer | 3 | Kim loại và nhựa, phản chiếu |
| Shoe | 3 | Normal map, thay đổi metallic và roughness |
| TennisRacquet | 3 | Alpha blend của dây vợt; normal, occlusion, metallic-roughness |
| WickerChair | 3 | Alpha `BLEND`, thứ tự chiều sâu, tangent của đệm; riêng camera2 có phơi sáng +1 |

**Ngưỡng**

- Vật phân tích (cubes, grayscale, spheres): giá trị sRGB lệch tối đa 5% so với ảnh tham chiếu.
- Mọi ảnh: SSIM **lớn hơn** 0.7 và PSNR **lớn hơn** 20. Đúng bằng ngưỡng cũng không đạt: `evaluation.py` so `ssim > 0.70`, `psnr > 20.0`. Ảnh không qua ngưỡng bị đánh dấu để người xem lại.
- Ảnh tham chiếu là `models/<Model>/rr-*.png`; công cụ so sánh là `evaluation/evaluation.py` (Python 3, cần `scikit-image`, `numpy`, `sewar`, `reportlab`).
- `evaluation.py` **không chấm** tiêu chí 5%: nó chỉ xuất ảnh đánh dấu các điểm lệch quá 0.05 (dòng 86). Phải tự viết phép đo này cho ba vật phân tích.
- `evaluation.py` không chạy được nguyên trạng trên máy này: dòng 36 gọi `structural_similarity(..., multichannel=True)`, tham số đã bị bỏ từ scikit-image 0.20.0, còn máy chỉ có Python 3.13. Cần một bản sao đổi tham số đó thành `channel_axis=-1`.

**Điểm tài liệu không nêu hoặc tự mâu thuẫn**

- Phần chữ ghi 18 ảnh, bảng liệt kê 21. Dùng bảng. Tài liệu cách chụp cũng ghi "sáu" model bán lẻ, trong khi chỉ có năm.
- Không nêu tone mapping, khử răng cưa và đèn thường. Mã nguồn trình xem mẫu trả lời các điểm này (bảng dưới). Chưa có bằng chứng ảnh tham chiếu được chụp bằng đúng phiên bản đó, nên phải kiểm lại bằng AnalyticalGrayscale.
- Camera của ba vật phân tích **có** trong file: mỗi file `.gltf` chứa camera `Generated Camera` (`yfov` 0.8), và bộ kiểm yêu cầu dùng camera này. Không phải tự tính.

**Cấu hình của trình xem mẫu**

| Mục | Giá trị |
|---|---|
| Khung vẽ | 1024 × 1024, tỉ lệ của khung thay cho `aspectRatio` trong file; không khử răng cưa; nền trắng, không vẽ ảnh môi trường |
| Tone mapping | Không có (`LINEAR`) |
| Phơi sáng | Nhân `2^EV`; EV bằng 0, riêng WickerChair camera2 bằng 1 |
| Mã hóa đầu ra | `pow(x, 1/2.2)`, không phải công thức sRGB từng đoạn. Hai công thức lệch nhau nhiều nhất 3,35% (ở mức 16/255), đã gần hết ngân sách 5% ở vùng tối |
| Texture màu | `SRGB8_ALPHA8`, GPU tự giải mã; lọc dị hướng ở mức tối đa |
| Blend | `SRC_ALPHA, ONE_MINUS_SRC_ALPHA`, sau khi đã mã hóa màu; sắp xếp theo độ sâu tâm của primitive. Bản hiện tại của Khronos (`glTF-Sample-Renderer`, commit `e7d11c9d02`) đã đổi: vẽ tuyến tính vào framebuffer dấu phẩy động rồi mới mã hóa |
| Đèn thường | Bật, nhưng tám model không chứa đèn nào, nên chỉ có IBL |
| IBL mặc định | `Neutral`, quay 90° (`+Z`) |
| Cubemap môi trường | 256² mỗi mặt, `RGBA32F`, có mipmap, lọc liền các mặt |
| Lọc khuếch tán (Lambert) | 2048 mẫu, 256² |
| Lọc phản chiếu (GGX) | 1024 mẫu, 5 mức mip, độ nhám = mip / 4 |
| Bảng BRDF | 1024², 512 mẫu |
| Bù năng lượng | Tán xạ nhiều lần theo Fdez-Agüera |

**Về tám model:** chỉ dùng `TEXCOORD_0` và tam giác, không có tangent, skin hay animation. GreenChair *bắt buộc* `KHR_texture_transform`, và có vật liệu mà base color, metallic-roughness, normal có transform còn occlusion thì không. Vậy transform phải lưu theo từng texture, không theo vật liệu.

**Điểm đáng nhớ trong đặc tả glTF 2.0**

- `baseColorTexture` và `emissiveTexture` mã hóa sRGB, nên giải mã sang tuyến tính trước khi nội suy. Normal, occlusion và metallic-roughness là dữ liệu tuyến tính.
- Thiếu normal thì bắt buộc tính normal phẳng và bỏ tangent của file. Thiếu tangent thì tính bằng MikkTSpace (đặc tả ghi là cách mặc định). Project đã làm cả hai.
- Nên hỗ trợ ít nhất hai bộ UV, một bộ màu, một bộ `JOINTS`/`WEIGHTS`; nên hỗ trợ ít nhất tám thuộc tính morph.
- Wrap mode bắt buộc theo file (đã làm); filter nên theo file (chưa làm).

## 3. Hiện trạng

**Đã đạt, phải giữ:** cây node và TRS, `alphaMode` ba kiểu, `doubleSided`, wrap mode, normal map với tangent MikkTSpace, màu đỉnh, texture nhúng và texture ngoài, bóng đổ, vị trí, hướng, màu, nghịch đảo bình phương và `range` của đèn `KHR_lights_punctual`.

| Thiếu | Dẫn chứng |
|---|---|
| PBR metallic-roughness | Shader mặc định là Phong: phần specular trong hàm `Shade`, `OpenglDefaultShaders.hpp:254`; `ImportedMaterial` chỉ có specular và shininess |
| sRGB, HDR, tone mapping | `OpenglTexture::Upload` luôn dùng `GL_RGBA8`; không có `GL_SRGB`; shader Phong có phơi sáng (`CameraComponent::SetExposure`) và tone mapping Reinhard tùy chọn, nhưng vẫn chiếu sáng trên màu đã mã hóa; scene vẽ thẳng vào framebuffer mặc định |
| IBL | Skybox chỉ là hình nền; ambient là một màu. Không có `stbi_loadf`, nên file `.hdr` chọn trong Inspector chỉ được đọc ở 8 bit |
| Emissive, occlusion, metallic, roughness | `AssimpSceneImporter::ProcessMaterial` chỉ đọc base color, specular và normal |
| UV thứ hai, texture transform, filter | `ProcessMesh` chỉ đọc `mTextureCoords[0]`; `LoadTexture` bỏ qua `uvIndex`, transform và filter |
| Skin, morph target, animation, camera | Importer không đọc `mBones`, `mAnimMeshes`, `mAnimations`, `mCameras` |
| Điểm và đường | `RenderMode` chỉ có `Triangles` (`RendererPrimitives.hpp:23`); importer bỏ các mặt không có ba đỉnh |
| Lọc cubemap liền các mặt | Không nơi nào bật `GL_TEXTURE_CUBE_MAP_SEAMLESS`. WebGL2 luôn lọc liền, nên IBL ở mip thấp sẽ lộ đường nối nếu không bật |
| Khử răng cưa | `wxGLAttributes` ở `WxEditorWindow.cpp:132` và `WxWindow.cpp:423` không bật multisample |

## 4. Bẫy kỹ thuật đã biết

**Texture và màu**

- `OpenglResourceManager::CreateTexture` dùng chung một texture cho mỗi đường dẫn. Một ảnh có thể vừa là màu (sRGB) vừa là dữ liệu (tuyến tính), nên không gian màu phải nằm trong khóa của bộ nhớ đệm. `mSampledTextures` của importer cũng vậy.
- `OpenglShader::SetUniformTexture` cấp đơn vị texture xoay vòng trong khoảng 0–13 và chỉ bind `GL_TEXTURE_2D`. Texture IBL (hai cubemap và một bảng BRDF) cần đơn vị cố định, và vòng cấp phải tránh các đơn vị đó. Đơn vị 14 và 15 là của bóng đổ.
- Khi chuyển sang tính màu tuyến tính, blending và màu người dùng chọn trong Inspector cũng đổi. Cần chốt màu trong Inspector là sRGB hay tuyến tính.
- Cubemap thuận tay trái, thế giới thuận tay phải: shader skybox lấy mẫu với `-z` (`GetCubeMapDirection` trong `CubeMapImageTypes.hpp`). IBL phải dùng cùng quy ước.
- Cảnh không có đèn được `LightManager` thêm một đèn hướng mặc định (`LightManager.cpp:193-195`). Khi có IBL phải tắt đèn đó, nếu không ảnh sáng hơn tham chiếu.
- Sampler cubemap chưa gán đơn vị sẽ trỏ về đơn vị 0 và đụng `sampler2D` ở đó. Sampler IBL phải luôn được gán đơn vị riêng, như `ShadowRenderer::BindForShader` đang làm.

**Shader và bóng**

- `RendererSystem` dùng shader Phong cho mọi vật liệu không có shader riêng, và `CreatePhongShader` chèn hàm lọc bóng vào đó. Shader PBR cần đi qua cùng bước này.
- Skin và morph phải áp dụng cả trong shader bóng (`ShadowDepth`, `PointShadowDepth`), nếu không bóng đứng yên khi nhân vật cử động.
- Khung bao và chọn vật bằng chuột tính từ đỉnh gốc, chưa tính skin hay morph.

**Assimp 6.0.6**

- Khóa cần dùng: `aiTextureType_METALNESS` và `aiTextureType_DIFFUSE_ROUGHNESS` (cùng một ảnh), `aiTextureType_LIGHTMAP` (occlusion), `aiTextureType_EMISSIVE`, `AI_MATKEY_METALLIC_FACTOR`, `AI_MATKEY_ROUGHNESS_FACTOR`, `AI_MATKEY_COLOR_EMISSIVE`, `AI_MATKEY_GLTF_TEXTURE_STRENGTH`, `AI_MATKEY_UVWSRC`, `AI_MATKEY_UVTRANSFORM`, `AI_MATKEY_GLTF_MAPPINGFILTER_MAG` và `_MIN`.
- `KHR_texture_transform` bị Assimp đổi sang quy ước của nó: xoay quanh tâm ảnh, dịch trước khi co giãn, trục V đảo. Không dùng thẳng các số đó như số trong file glTF.
- Animation `CUBICSPLINE` được giữ thành bộ ba khóa (tangent vào, giá trị, tangent ra), theo mã nguồn ở thẻ `v6.0.6` (`glTF2Importer.cpp`).
- Tầm của đèn nằm ở metadata `PBR_LightRange` của node (`glTF2Importer.cpp:1398-1400`), không nằm trong `aiLight`.
- `KeyInterpolationSpec` có Step và Linear, chưa có cubic spline.

**Test sẽ bị ảnh hưởng**

- `test_wx_integration` so màu điểm ảnh trong `ShadowApplication`, `GltfMaterialApplication`, `NormalMapApplication`; đổi cách tính màu sẽ làm chúng đổi kết quả.
- `SceneImportMixedPrimitives` và `SceneImportWithoutTriangles` khẳng định điểm và đường bị bỏ.
- Khi sửa phải theo quy trình `_temp_` trong `CLAUDE.md`.

## 5. Thứ tự làm đề xuất

Mỗi bước là một commit riêng, có test, và Editor vẫn chạy được sau từng bước.

| Bước | Nội dung | Xong khi |
|---|---|---|
| 0 | Nghiên cứu, thiết kế, xin duyệt (mục 6) | Chủ repo đồng ý phương án |
| 1 (xong) | Màu tuyến tính: texture sRGB theo vai trò, khung shader PBR với màu nền, mã hóa đầu ra (nơi mã hóa chọn ở mục 6) | `TextureEncodingTest`, `TextureLinearInterpolationTest`, `VertexColorTest` đúng |
| 2 (xong) | PBR metallic-roughness, emissive, occlusion | `MetalRoughSpheres`, `MetalRoughSpheresNoTextures`, các file `Compare*` tương ứng, `DamagedHelmet` đúng |
| 3 | UV thứ hai, `KHR_texture_transform`, filter | `MultiUVTest`, `TextureTransformTest`, `TextureTransformMultiTest`, `TextureSettingsTest` đúng |
| 4 | IBL từ `.hdr`, phơi sáng, nền một màu, tắt đèn mặc định khi có IBL | `EnvironmentTest` đúng |
| 5 | Đọc camera trong file, chụp ảnh 1024 × 1024, chạy bộ kiểm 21 ảnh | Đạt ngưỡng ở mục 2: hết mức A |
| 6 | Animation của node, skin, morph target, `CUBICSPLINE` | `BoxAnimated`, `InterpolationTest`, `SimpleSkin`, `RiggedFigure`, `RecursiveSkeletons`, `CesiumMan`, `Fox`, `SimpleMorph`, `MorphPrimitivesTest`, `MorphStressTest` đúng |
| 7 | Điểm và đường | `MeshPrimitiveModes`, `PrimitiveModeNormalsTest` đúng: hết mức B |

Kiểm thêm để tránh hỏng phần cũ: `AlphaBlendModeTest`, `CompareAlphaCoverage`, `NormalTangentTest`, `NormalTangentMirrorTest`, `NegativeScaleTest`, `OrientationTest`, `SimpleSparseAccessor`, và ít nhất một model FBX, một model OBJ.

## 6. Phương án, chờ chủ repo duyệt

Phần PBR đứng cạnh Phong và luồng màu B đã được duyệt và làm xong (xem đầu file). Phần còn lại, gồm IBL, chưa được duyệt: không viết code trước khi có trả lời cho các quyết định ở cuối mục.

### 6.1. Cách làm có sẵn

| Kho | Giấy phép | Commit gần nhất | Cách làm |
|---|---|---|---|
| [KhronosGroup/glTF-Sample-Renderer](https://github.com/KhronosGroup/glTF-Sample-Renderer), tách từ glTF-Sample-Viewer | Apache-2.0 | 2026-12-20 | Bộ vẽ tham chiếu. GLSL ES 3.00; lọc IBL trên GPU lúc nạp ảnh `.hdr` |
| [SaschaWillems/Vulkan-glTF-PBR](https://github.com/SaschaWillems/Vulkan-glTF-PBR) | MIT | 2026-11-27 | C++, Vulkan. Công thức theo bản mẫu cũ của Khronos; tự sinh bảng BRDF, irradiance 64² và cubemap phản chiếu. Có tone mapping Uncharted 2, nên màu khác ảnh tham chiếu. Chưa có morph target |
| [google/filament](https://github.com/google/filament) | Apache-2.0 | 2026-12-18 | Engine C++ hoàn chỉnh, chạy OpenGL 4.1. Lọc IBL trước bằng công cụ `cmgen`. Dùng nó là thay cả renderer |

Đã xem và không chọn: [Nadrin/PBR](https://github.com/Nadrin/PBR) (MIT, OpenGL 4.5, dừng từ 2020), [HybridRenderingEngine](https://github.com/Angelo1211/HybridRenderingEngine) (MIT, OpenGL 4.5, tác giả đã ngừng bảo trì).

**Đề nghị:** chuyển thể phần GLSL cần dùng (BRDF, lọc IBL, bảng BRDF) từ bản 1.0.7 của Khronos, ghi nguồn và giấy phép trong chú thích. Đó là công thức của trình xem mẫu 3D Commerce, nên có cơ hội khớp cao nhất. Không thêm thư viện: `stb` trong project đã đọc được `.hdr`.

### 6.2. Thiết kế đề nghị

**PBR bên cạnh Phong.** Thêm `PbrMaterialData : IMaterialData` và `DefaultShaderType::Pbr`; vật liệu tự cho biết nó dùng shader dựng sẵn nào. File glTF dùng PBR; FBX, OBJ và vật liệu tạo trong Editor vẫn dùng Phong. Phần GLSL về đèn và bóng tách ra dùng chung cho hai shader. Phương án thay hẳn Phong gọn hơn về lâu dài, nhưng đổi màu mọi cảnh cũ và phải sửa mọi nơi dùng `PhongMaterialData` (Inspector, thuộc tính animation, preset, `main.cpp`, bốn bộ test).

**Luồng màu.**

| Phương án | Được | Mất |
|---|---|---|
| B (đề nghị): shader PBR tính tuyến tính, rồi phơi sáng và mã hóa ở cuối shader, vẽ vào framebuffer hiện có | Trùng cách của trình xem 3D Commerce, kể cả blend. Phong, gizmo, lưới và skybox giữ nguyên | Blend trong không gian đã mã hóa, khác bản hiện tại của Khronos: màu sRGB 0,1 với alpha 50% trên nền trắng cho 0,55 thay vì 0,74 |
| A: vẽ vào framebuffer `RGBA16F`, mã hóa ở một bước cuối | Blend đúng vật lý, giống bản hiện tại của Khronos; dễ thêm hậu kỳ | Gizmo, lưới, skybox, màu nền, Phong và mọi test đọc điểm ảnh đều phải sửa |

Công thức mã hóa là `pow(x, 1/2.2)` để khớp ảnh tham chiếu. Hệ số màu của vật liệu PBR lưu tuyến tính như trong file; ô chọn màu trong Inspector hiện sRGB.

**Texture.** Không gian màu là tham số khi tạo và là một phần khóa của cả hai bộ nhớ đệm. Bộ UV, ma trận transform và filter lưu theo từng texture.

**IBL.** Resource manager tạo tài nguyên môi trường từ `.hdr`: đọc bằng `stbi_loadf`, lọc một lần trên GPU với các số ở mục 2. Cài đặt môi trường (ảnh, cường độ, góc quay) thuộc cả cảnh, đặt trong `LightManager` cạnh ambient và `ShadowSettings`, chỉnh ở pane Lighting. `SkyboxComponent` vẫn chỉ là hình nền. Không có ảnh môi trường thì PBR coi ambient là môi trường một màu, nên kim loại không bị đen. Phơi sáng là một giá trị EV trên `CameraComponent`.

**Texture unit.** Giữ nguyên các đơn vị đang dùng, thêm đơn vị cố định ở trên:

| Đơn vị | Dùng cho |
|---|---|
| 0–13 | Texture của vật liệu, cấp xoay vòng (không đổi) |
| 14–15 | Bóng đổ (không đổi) |
| 16–18 | IBL: irradiance, cubemap phản chiếu, bảng BRDF |
| 19–20 | Để dành cho skin và morph target |

OpenGL 4.1 bảo đảm ít nhất 80 đơn vị tính chung và 16 sampler cho mỗi tầng shader. Shader PBR dùng 10: 5 của vật liệu, 3 của IBL, 2 của bóng.

**Skin và morph target** chưa chốt ở đây; trình riêng trước bước 6.

### 6.3. Ảnh hưởng

- **Test đổi, theo quy trình `_temp_`:** `GltfMaterialApplication` và các phép kiểm vật liệu glTF trong `test_engine_logic`, `test_editor`; ở bước 7 là `SceneImportMixedPrimitives` và `SceneImportWithoutTriangles`.
- **Test dự kiến giữ nguyên với phương án B:** `ShadowApplication` và `NormalMapApplication`. Chưa chạy thử để xác nhận.
- **Luật trong `CLAUDE.md` phải sửa** (commit riêng, kèm `claude-changelog.md`, sau khi code đã test):
  - Đoạn Renderer: shader và vật liệu PBR, texture unit, IBL, phơi sáng.
  - Đoạn Editor: pane Lighting có thêm môi trường.
  - Importer conventions: không gian màu, bộ UV, texture transform.
  - Material alpha và Normal maps: áp dụng cho cả shader PBR.

### 6.4. Ba quyết định

1. **Duyệt phương án ở 6.2:** PBR bên cạnh Phong, luồng màu B, IBL là cài đặt của cả cảnh, chuyển thể GLSL của Khronos (Apache-2.0).
2. **Tải bộ kiểm 3DC-Certification.** Chưa có trên máy, khoảng 320 MB, tải vào thư mục ngoài repo. Cả tám model ghi CC BY 4.0 (ba vật phân tích: Copyright 2020 Amazon); GreenChair kèm bảo lưu riêng của IKEA. Bốn file `.hdr` (khoảng 96 MB) không có trong danh sách giấy phép nào. Vì vậy không đưa bộ này vào repo.
3. **Cách tính SSIM và PSNR.** Đề nghị: cài các gói Python của `evaluation.py` trong một venv ngoài repo và chạy bản sao đã sửa một tham số, để số đo so được với công cụ của Khronos. Cách khác: tự tính trong C++, không cài gì, nhưng phải tự chứng minh công thức khớp. Phép đo 5% thì tự viết trong cả hai trường hợp.

## 7. File có sẵn trên máy

- `D:\InputProcessor\tests\assets\features\khronos`: năm file mẫu của Khronos do chủ repo đặt (AlphaBlendModeTest, BoxTextured, Fox, NormalTangentTest, TextureSettingsTest). Chưa được git theo dõi, nên không có trong worktree khác.
- `C:\Users\kotex\AppData\Local\Temp\claude\s\232716366448\scratchpad\khronos-assets\Models`: 113 model của [glTF-Sample-Assets](https://github.com/KhronosGroup/glTF-Sample-Assets), commit `6927e3f720516e33929f0361d564a2c075f4b3d2`, khoảng 293 MB. Có đủ các file nêu ở mục 5. Đây là thư mục tạm, có thể bị dọn.
- `C:\Users\kotex\AppData\Local\Temp\claude\s\232716366448\scratchpad\harness\khronos_check.cpp`: chương trình tạm nạp model qua `ModelImport`, đối chiếu số mesh, đỉnh, tam giác rồi chụp ảnh. `build_run.ps1` cạnh đó cho thấy cách biên dịch. Có thể lấy làm mẫu cho chương trình chụp 21 ảnh.

## 8. Build, test, git

- Build và test theo mục 5 của [BAN-GIAO.md](BAN-GIAO.md): x64 Developer PowerShell, `VCPKG_ROOT` là `D:\Visual Studio\18\Community\VC\vcpkg` (thư mục `D:\vcpkg` có trên máy nhưng không dùng được). Để khỏi build lại thư viện, thêm khi configure: `-DVCPKG_INSTALLED_DIR=D:/InputProcessor/.claude/worktrees/merge-perf-2252013-cc23c6/build/vcpkg-debug/vcpkg_installed -DVCPKG_MANIFEST_INSTALL=OFF`. Ở `398ad19`, 5/5 bộ test đạt trên bản MSVC Debug; bản Release và bản Linux chưa build.
- Làm trên nhánh riêng cắt từ `claude/animation-normal-map`, không commit vào nhánh đó.
- Trước mỗi commit: chạy clang-format cho file trong `Core/` và clang-tidy cho phần sắp commit.
- Không push và không mở PR khi chủ repo chưa yêu cầu.
- Mỗi lỗi tìm ra phải báo kèm nguyên nhân và dẫn chứng (`file:dòng`, số liệu).
- Đổi luật trong `CLAUDE.md` là một commit riêng, đi cùng `claude-changelog.md`.
