# OBJ importer và exporter của engine

Ngày: 2026-12-25. Trạng thái: hướng và phạm vi đã duyệt, chờ duyệt spec.

## Mục đích

Đợt thứ ba của lộ trình STL, PLY, OBJ, FBX: engine tự đọc và ghi OBJ cùng MTL, Assimp chỉ còn là fallback. OBJ giữ được nhiều hơn PLY (tên đối tượng, nhiều mesh, vật liệu, texture), nên là định dạng trao đổi phổ biến nhất với Blender, MeshLab và các kho model.

## Phạm vi

Làm:

- Đọc `.obj` và các file `.mtl` nó trỏ tới; `.obj` không còn qua Assimp.
- Ghi `.obj`, `.mtl` và ảnh texture từ cảnh hoặc từ node đang chọn.
- Chuyển phần ghép ảnh metallic-roughness và phần nạp ảnh để ghi file thành mã dùng chung.

Không làm:

- Đường cong, mặt cong (`cstype`, `curv`, `surf`, `vp`); vẽ `l` và `p`.
- Dời, co hay xoay texture (`-o`, `-s`, `-t`).
- Màu `#MRGB` của ZBrush.
- Chọn đơn vị hoặc trục, khi đọc và khi ghi: 1 đơn vị là 1 m, trục giữ nguyên, Y lên.
- Giữ cây node cha con khi ghi: OBJ không có.

Không được xảy ra:

- File OBJ đang mở được nay không mở được, trừ file hỏng nêu ở mục "Đọc" (kể cả file có nhiều vật liệu hơn giới hạn entity).
- Ghi lỗi làm mất file cũ.
- Một thứ trong cảnh bị bỏ khi ghi, hoặc một thứ trong file bị bỏ khi đọc, mà không có cảnh báo. Ngoại lệ khi đọc, bỏ im lặng: comment; `Ka`, `map_Ka`, `map_Ns`, `disp`, `refl` (luật "Model importers" đã nêu); `Ni`, `Tf`, `illum`, `sharpness`; tùy chọn `-blendu`, `-blendv`, `-cc`, `-boost`, `-texres`.

Khác với hiện nay (Assimp):

- Đỉnh trùng được gộp, nên số đỉnh giảm.
- Mesh không có vật liệu có màu trắng, như STL và PLY.
- `map_Bump` là ảnh có màu được dùng làm normal map. Hiện nay nó bị bỏ kèm cảnh báo "a bump map".

## Khảo sát

| Nguồn | License | Ghi chú |
|---|---|---|
| [tinyobjloader](https://github.com/tinyobjloader/tinyobjloader) | MIT | Đọc OBJ và MTL, một header, 3915 star, commit cuối 12/2026 |
| [fast_obj](https://github.com/thisistherk/fast_obj) | MIT | Chỉ đọc, một header C, 776 star, commit cuối 06/2025 |
| [rapidobj](https://github.com/guybrush77/rapidobj) | MIT | Chỉ đọc, C++17 đa luồng, 227 star, commit cuối 10/2026 |
| [So sánh các parser OBJ (Aras Pranckevičius, 2022)](https://aras-p.info/blog/2022/05/14/comparing-obj-parse-libraries/) | | Số đo tốc độ |

Tài liệu:

- [Paul Bourke: OBJ](https://paulbourke.net/dataformats/obj/), bản chép đặc tả của Alias|Wavefront
- [Paul Bourke: MTL](https://paulbourke.net/dataformats/mtl/) (1995), không có từ khóa PBR
- [Paul Bourke: màu theo đỉnh](https://paulbourke.net/dataformats/obj/colour.html): `v x y z r g b` nằm ngoài đặc tả
- [Wikipedia: Wavefront .obj file](https://en.wikipedia.org/wiki/Wavefront_.obj_file): các từ khóa PBR `Pr`, `Pm`, `map_Pr`, `map_Pm`
- [Library of Congress: OBJ](https://loc.gov/preservation/digital/formats/fdd/fdd000507.shtml)

Blender đọc `bump` và `map_Bump` làm normal map ([`obj_import_file_reader.cc`](https://github.com/blender/blender/blob/main/source/blender/io/wavefront_obj/importer/obj_import_file_reader.cc); mã GPL, chỉ xem hành vi). Đặc tả MTL thì coi `bump` là độ cao.

## Các hướng đã xét

1. **Tự viết đọc và ghi (chọn).** Cùng khuôn với STL, PLY và glTF, tự kiểm được mọi chỉ số, cảnh báo được đúng thứ bị bỏ, không thêm dependency. Nhiều mã nhất, chủ yếu ở MTL.
2. **tinyobjloader để đọc.** Parser đã chín, đọc được từ khóa PBR, nhưng thêm dependency và phần ghi vẫn phải tự viết.
3. **Giữ Assimp đọc, chỉ viết ghi.** Ít việc nhất, nhưng Assimp không lui về làm fallback và normal map của file Blender vẫn mất.

## Tổ chức mã

| Tệp | Nội dung |
|---|---|
| `Domain/Model/Formats/Obj/ObjDocument.hpp` | dữ liệu thô: vị trí, màu, UV, normal, mặt, nhóm, vật liệu |
| `Domain/Model/Formats/Obj/ObjError.hpp` | lỗi nội bộ, như `PlyError` |
| `Domain/Model/Formats/Obj/ObjReader.{hpp,cpp}` | byte → `ObjDocument`; không biết gì về engine |
| `Domain/Model/Formats/Obj/MtlReader.{hpp,cpp}` | byte → danh sách vật liệu thô và tùy chọn texture |
| `Domain/Model/Formats/Obj/ObjWriter.{hpp,cpp}` | `ObjDocument` và vật liệu → chữ của `.obj`, `.mtl` |
| `Domain/Model/Formats/Obj/ObjSceneImporter.{hpp,cpp}` | `ISceneImporter` |
| `Domain/Model/Formats/Obj/ObjMaterialBuilder.{hpp,cpp}` | `mtllib`, `usemtl` → `ImportedMaterial` |
| `Domain/Model/Formats/Obj/ObjSceneExporter.{hpp,cpp}` | `ISceneExporter` |
| `Domain/Model/Formats/MetallicRoughnessPacker.{hpp,cpp}` | chuyển từ `Fallback/Assimp/`; thêm chiều ngược lại: tách ảnh đã ghép thành hai ảnh xám |
| `Domain/Model/Formats/ImageFile.{hpp,cpp}` | chuyển từ `Gltf/GltfImageFile`; ném `FileError` thay cho `GltfError` |

Sửa:

- `SceneImporterFactory`: `SceneImporterSpec::Obj` cho `.obj`. File bị từ chối không thử lại bằng Assimp.
- `SceneExporterFactory`: `SceneExporterSpec::Obj`.
- `GltfSceneExporter`, `AssimpMaterialReader`: dùng mã đã chuyển.
- `Editor/Scene/ModelExport`: `Resolve` thêm loại file OBJ ở cuối danh sách; `AddExtension` giữ đuôi `.obj`.
- `WxEditorWindow`: `ExportWildcard` thêm `OBJ, m, Y up (*.obj)` ở cuối.
- `CMakeLists.txt`, `msvc/generate.py`: thêm `Domain/Model/Formats/Obj/*.cpp`.

`ObjSceneExporter::HoldsScene` trả `false`: mesh skin được đặt theo khớp (`SkinExport::Pose`) và xuất OBJ không được tính là đã lưu cảnh.

## Đọc

### File OBJ

- Chữ, dòng kết thúc bằng LF, CRLF hoặc CR. BOM UTF-8 được bỏ qua. `\` cuối dòng nối với dòng sau.
- `#` ở đầu dòng hoặc sau khoảng trắng mở comment, nên tên chứa `#` không bị cắt.
- Số đọc bằng `ParseNumber` (`AsciiNumber.hpp`): không phụ thuộc locale, nhận `+` và dấu phẩy thập phân.
- Tên không phải UTF-8 được đọc theo Latin-1.
- `v`: 3 số là vị trí; 4 số có `w` (bỏ, cảnh báo khi khác 1); 6 số trở lên là vị trí và màu, số thừa bị bỏ, có cảnh báo. Màu kẹp vào 0..1.
- `vt u [v [w]]`: `v` thiếu là 0, `w` bỏ qua. `vn x y z`.
- `f`: `v`, `v/vt`, `v//vn`, `v/vt/vn`. Chỉ số từ 1; số âm tính từ cuối danh sách tại dòng đó. Chỉ số dương được trỏ tới phần tử khai báo sau, miễn là có trong file. Chỉ số `vt` hay `vn` không trỏ tới phần tử nào (0, ngoài khoảng, số âm quá đầu danh sách) được đọc như góc không ghi nó; cả file một cảnh báo.
- `p`, `l`, đường và mặt cong: không đọc, có cảnh báo.
- `call`, `csh`: không bao giờ thực hiện, có cảnh báo.
- Chữ thừa sau `s <n>` hay `s off`: bỏ, cảnh báo.
- Từ khóa lạ: bỏ, cảnh báo một lần cho mỗi từ khóa. Chữ của file đưa vào cảnh báo giữ UTF-8 (byte khác đọc theo Latin-1), tối đa 32 byte, ký tự điều khiển thành `?`.

Từ chối file khi:

- Không có đỉnh nào đọc được.
- Có byte NUL (file nhị phân hoặc UTF-16); byte NUL ở cuối file thì được bỏ qua.
- Dòng `vt`, `vn` thiếu số hoặc có chỗ không phải số. Dòng `v` như vậy không từ chối file: nó giữ chỗ trong danh sách là một đỉnh không hữu hạn, có cảnh báo, và mặt dùng nó bị bỏ.
- Chỉ số đỉnh bằng 0 hoặc ngoài khoảng; chỉ số của `v`, `vt` hay `vn` không phải số nguyên (`+-1` không phải số nguyên).
- Cần nhiều entity hơn `maxEntities` kể cả khi đã gộp một node.
- Hơn `UINT32_MAX` phần tử hoặc chỉ số.

Đỉnh có tọa độ NaN hoặc vô cực: bỏ các mặt dùng nó, cảnh báo; không còn mặt nào thì từ chối. File có đỉnh mà không có mặt nào (đám mây điểm), hoặc chỉ có mặt dưới 3 đỉnh: mở được, một node không có mesh, cảnh báo.

### Node và mesh

- File có `o` thì mỗi `o` là một node; không có thì mỗi `g` là một node. Phần còn lại của dòng là tên. Tên lặp lại là cùng một node.
- File có cả `o` và `g`: nhóm trong đối tượng không được giữ, có cảnh báo.
- Có node đặt tên: node gốc mang tên file (không đuôi), các node đó là con; mặt nằm trước tên đầu tiên thuộc node gốc. Không có: một node gốc giữ mọi mesh.
- Trong một node, mỗi vật liệu là một mesh, theo thứ tự dùng lần đầu; mesh mang tên vật liệu. `usemtl` còn hiệu lực qua `o` và `g`.
- Trong một mesh, hai góc dùng chung đỉnh khi cùng `v`, `vt` và normal: cùng `vn`, hoặc cùng nhóm làm mượt. Góc của mặt có normal phẳng không gộp với mặt khác.
- Cảnh cần nhiều entity hơn `maxEntities`: gộp thành một node, mỗi vật liệu một mesh, `Flattened`, cảnh báo. Vẫn quá (nhiều vật liệu hơn giới hạn): từ chối, nêu số cần và giới hạn.

### Hình học

- Mặt hơn 3 đỉnh chia bằng `PolygonTriangulator`. Mặt dưới 3 đỉnh bị bỏ, cảnh báo.
- Góc có `vn` dùng nó sau khi chuẩn hóa. Góc không có `vn`, hoặc `vn` bằng 0 hay không hữu hạn: trong nhóm làm mượt `s n` (n khác 0), normal là trung bình theo diện tích của các mặt cùng nhóm dùng đỉnh đó; `s off`, `s 0` hoặc không có `s` thì normal phẳng. `vn` bằng 0 hay không hữu hạn bị thay: cả file một cảnh báo.
- Trong mesh có UV, góc không có `vt` nhận (0, 0).
- UV có gốc dưới-trái, dùng như file ghi.
- Mesh có màu khi có đỉnh mang màu; đỉnh không mang màu là trắng. Vật liệu PBR thì màu đỉnh được giải mã gamma (2,2).
- Có UV thì tạo tangent bằng `MeshTangentGenerator`.

### File MTL

- `mtllib`: thử cả phần còn lại của dòng làm một tên file (tên có dấu cách), không có thì tách theo khoảng trắng. Tìm bằng `TexturePathResolver::Resolve` trong thư mục của `.obj`. Nhiều dòng và nhiều tên đều đọc; vật liệu trùng tên lấy bản đầu, có cảnh báo. Đoạn `..` đi qua thư mục không có thật thì cả dòng không phải một đường dẫn.
- Tên trong một cặp dấu nháy kép (`mtllib`, `map_*`) được tìm không nháy khi không có file mang đúng tên đã ghi; trong nháy được có dấu cách.
- Không tìm được `.mtl`: cảnh báo. Khi đó thử `<tên file obj>.mtl`, như Assimp đang làm.
- `usemtl` trỏ tới vật liệu không có: vật liệu mặc định, cảnh báo.
- Màu `Kd`, `Ks`, `Ke`: một hoặc ba số (một số là xám). Dạng `spectral`, `xyz`: không đọc, cảnh báo.

Vật liệu là Phong, trừ khi có `Pm`, `map_Pm` hoặc `map_Pr` thì là PBR.

| Từ khóa | Thành |
|---|---|
| `Kd`, `map_Kd` | `BaseColor` (không có `Kd`: trắng), `BaseColorTexture` |
| `d`, `Tr` | alpha của `BaseColor` (`Tr` = 1 − `d`; có cả hai thì theo `d`); nhỏ hơn 1 thì `Blend`. `d -halo`: lấy số, cảnh báo |
| `Ks`, `Ns`, `map_Ks` | Phong, cùng luật với `AssimpMaterialReader`: chỉ thay mặc định khi có cả `Ks` và `Ns`; `Ks` đen mà có `map_Ks` thì giữ màu mặc định; `Ns` 0 giữ số mũ mặc định |
| `Ke`, `map_Ke` | emissive; có map mà `Ke` đen hoặc không có thì `Ke` là trắng |
| `norm`, `map_Kn` | `NormalTexture` |
| `bump`, `map_Bump`, `map_bump` | ảnh có màu: `NormalTexture`; ảnh xám: không dùng, cảnh báo. Đã có `norm` hoặc `map_Kn` thì theo chúng |
| `Pm`, `Pr` | `Metallic` (mặc định 0), `Roughness` (mặc định 1) |
| `map_Pm`, `map_Pr` | ghép bằng `MetallicRoughnessPacker`; map thay cho hệ số. Cùng một ảnh: coi là đã ghép (G, B) |

Có cảnh báo: `map_d`, `decal`, `Pc`, `Pcr`, `Ps`, `aniso`, `anisor`, `map_Ps`, `map_RMA`, `map_ORM`; `Pr` khi vật liệu vẫn là Phong; `map_Ks` khi vật liệu là PBR.

**Ảnh xám** là ảnh mà trung bình trên mọi điểm ảnh của (kênh lớn nhất − kênh nhỏ nhất) trong R, G, B nhỏ hơn 8. Normal map có kênh B cao hơn hẳn R và G nên không lọt vào.

**Dòng texture:** `map_X [tùy chọn] tên`. Mỗi tùy chọn có số đối số cố định, riêng `-o`, `-s`, `-t` nhận một tới ba số; phần còn lại của dòng là tên file, được có dấu cách.

- `-clamp on`: sampler kẹp mép (`on`, `off` không phân biệt hoa thường). `-bm`: `NormalScale` khi ảnh làm normal map.
- `-o`, `-s`, `-t`, `-mm` khác mặc định, `-imfchan`, `-type`: không áp dụng, cảnh báo.
- Tên tìm bằng `TexturePathResolver::Resolve` trong thư mục của `.mtl`. Ảnh không đọc được, hoặc đường dẫn là thư mục: cảnh báo, không có texture.
- `map_Pm`, `map_Pr` là cùng một ảnh khi chỉ cùng một file (`MR.png` và `mr.png` trên Windows). Hai map khác `-clamp` chỉ dùng được sampler của `map_Pm`, có cảnh báo. Ảnh ghép không tạo được thì mỗi vật liệu cần nó được nêu tên.
- Không gian màu: `map_Kd` và `map_Ke` của PBR là `Srgb`, còn lại `Linear`.

Mặt nào được vẽ (`Sides`) để `Unspecified`.

## Ghi

Mỗi mesh đang hiện được đưa về tọa độ cảnh bằng `MeshFlattener`. Các file: `<tên>.obj`, `<tên>.mtl`, ảnh trong `<tên>_textures/` như glTF. Mọi file ghi qua `PendingFiles`.

- Đầu file: `# InputProcessor OBJ, unit: m, up: Y`, rồi `mtllib <tên>.mtl`. Comment không được importer dùng.
- Mỗi node một `o`; mỗi mesh một `usemtl`. Tên node trùng được thêm `.001`, `.002`, để mở lại không gộp làm một; tên rỗng là `object`; ký tự xuống dòng và `#` sau khoảng trắng được thay bằng `_`.
- `v x y z`; khi có mesh mang vertex color thì mọi đỉnh ghi thêm `r g b` (mesh không có màu ghi trắng). Màu đã mã hóa gamma (vật liệu PBR: mã hóa trước).
- `vt` chỉ cho mesh có UV, `vn` chỉ cho mesh có normal; dạng của `f` chọn theo từng mesh.
- Normal biến đổi như PLY. Ma trận lật hình thì đảo chiều (`MeshFlattener` làm sẵn).
- Số ghi bằng `std::to_chars` (ngắn nhất mà đọc lại đúng), không phụ thuộc locale.

MTL: vật liệu giống nhau ghi một lần; tên lấy theo tên mesh, không có thì `material_N`, không trùng nhau.

| Phong | PBR |
|---|---|
| `Kd`, `Ks`, `Ns`, `Ke`, `d`, `illum 2` | `Kd`, `Pm`, `Pr`, `Ke` (đã nhân `EmissiveStrength`), `d` |
| `map_Kd`, `map_Ks`, `map_Ke` | `map_Kd`, `map_Ke` |
| `map_Bump -bm <NormalScale>` | `map_Bump -bm <NormalScale>`, `map_Pm`, `map_Pr` |

- Normal map là ảnh xám được ghi `norm -bm <NormalScale>`, vì `map_Bump` ảnh xám được đọc là bản đồ độ cao.

- `map_Pm`, `map_Pr` là hai ảnh xám tách từ ảnh đã ghép, đã nhân sẵn hệ số (vì khi đọc, map thay cho hệ số).
- Sampler kẹp mép ghi `-clamp on`.
- Ảnh: PNG và JPEG giữ nguyên byte, loại khác đổi sang PNG. Ảnh mà cảnh còn đọc từ thư mục texture không bị ảnh khác ghi đè (như glTF).

Hộp chọn file chỉ hỏi về `.obj`. Trước khi xuất, Editor hỏi thêm về `.mtl` và thư mục `_textures` đã có khi `.obj` là file mới, hoặc khi tên chúng không theo tên nó (`#a.obj` ghi `_a.mtl`); No thì không xuất gì. `.bin` và `_textures` của `.gltf` theo cùng luật (`ISceneExporter::GetCompanionNames`, `ModelExport::FindReplaced`).

Thất bại (file cũ còn nguyên): không có mesh nào đang hiện; đỉnh sau biến đổi không hữu hạn; chỉ số ngoài khoảng; ảnh của một texture không đọc được hoặc không biết nguồn; không ghi được file.

Cảnh báo, mỗi loại một lần: mesh và node bị ẩn; cây node cha con; occlusion; unlit; `Mask` và cutoff; `Blend` khi alpha của màu nền là 1; mặt một phía; vertex alpha; sampler lặp gương hoặc bộ lọc khác mặc định; đèn; camera; animation; skin (ghi ở tư thế hiện tại); tangent của mesh có normal map (được tạo lại khi mở file).

## Test

Test mới ở `tests/engine_logic/ObjImportTests.cpp` và `ObjExportTests.cpp`, file mẫu dựng trong thư mục tạm.

### `ObjImport*`

- Bốn dạng của `f`; chỉ số âm; trỏ tới phần tử khai báo sau; dòng nối `\`; LF, CRLF, CR; BOM.
- `o`, `g`, cả hai, không có; tên lặp; `usemtl` qua nhóm; gộp đỉnh.
- Normal từ file, theo nhóm làm mượt, phẳng; đa giác lồi và lõm; màu đỉnh.
- Từng dòng của bảng vật liệu; Phong và PBR; `map_Bump` ảnh màu và ảnh xám; tùy chọn texture; tên có dấu cách; `mtllib` nhiều tên.
- Ngoại biên: file rỗng; chỉ có comment; byte NUL; thiếu số; chỉ số đỉnh 0 và ngoài khoảng; chỉ số `vt`, `vn` không trỏ tới đâu; số rất lớn; NaN; đám mây điểm; mặt 2 đỉnh; thiếu `.mtl`; vật liệu không có; ảnh không có; tên không phải UTF-8; đường dẫn tiếng Việt; `call` và `csh`; vượt `maxEntities`.
- `spider.obj`: số mesh, số tam giác, vật liệu và texture giống `AssimpSceneImporter`.

### `ObjExport*`

- Ghi rồi đọc lại: vị trí, normal, UV, màu, tên, vật liệu Phong và PBR, texture.
- Transform của node cha; scale âm; node ẩn; mesh skin; nhiều mesh có và không có UV, màu, normal; tên trùng; hai ảnh cùng tên file.
- Đích là thư mục, tọa độ vô cực, ảnh mất: thất bại, file cũ nguyên, không còn file tạm.
- Đủ cảnh báo; đường dẫn tiếng Việt; Assimp đọc lại được.

### Editor

`ModelExport*`: chọn loại file và gõ đuôi `.obj`; xuất rồi mở lại giữ cỡ và hướng.

### Test cũ đổi hành vi

Theo luật `_temp_` của CLAUDE.md:

- `TestSceneImporterFactorySpec`: `a.glb.obj` không còn là Assimp.
- `ModelImport` với các model mẫu: số đỉnh của `obj/spider.obj`, và phép so số đỉnh giữa FBX, OBJ, STL.
- `ModelExportDialogChoice`: số bộ lọc ngoài khoảng cho `.obj` thay vì `.ply`.

Các test đang gọi thẳng `AssimpSceneImporter` với file `.obj` giữ nguyên, vì Assimp vẫn là fallback.

### Kiểm bằng mắt

Trong Editor: mở `spider.obj`, xuất, mở lại và so hình; một model PBR có normal map đi một vòng tương tự. Mở file xuất ra trong Blender hoặc MeshLab khi máy có.

Muốn thêm file mẫu từ bên ngoài thì xin phép tải trước.

## Để người viết mã quyết

Cấu trúc bên trong `ObjDocument`, cách chia hàm và câu chữ của các cảnh báo.

## Luật cần cập nhật (commit riêng, sau mã)

- "Model importers": `.obj` do `ObjSceneImporter` đọc.
- Luật mới cho OBJ: cách chia node, luật `map_Bump`, chỉ ghi mét, Y up; giữ `ObjImport*`, `ObjExport*`, `ModelExport*`, `ModelImport*` đạt.
- "Colors of the materials": thêm ngoại lệ thứ hai cho việc importer tự đọc file ảnh (phân biệt normal map với bump map).
- "Phong and PBR materials": `MetallicRoughnessPacker` không còn ở `Fallback/Assimp/`.
