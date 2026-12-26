# Bàn giao: importer và exporter STL, PLY, OBJ (26/12/2026)

## 1. Tình trạng

- Nhánh `claude/assimp-popular-formats-e84d5d`, tách từ `master`, đã push lên `origin`. Chưa mở PR, chưa merge.
- Lần chạy cuối (commit `6f54dab`, Windows, preset `vcpkg-debug`): `ctest` 5/5 qua, không còn test `_temp_`.
- Mục tiêu của đợt việc: Assimp đang phải lo quá nhiều định dạng, nên engine tự đọc và ghi các định dạng phổ biến, Assimp chỉ còn là phương án dự phòng.

## 2. Đã làm

| Phần | Nội dung | Spec và kế hoạch (trong `docs/superpowers/`) |
|---|---|---|
| Tổ chức thư mục | Định dạng của engine ở `Domain/Model/Formats/<Định dạng>/`, Assimp ở `Domain/Model/Fallback/Assimp/` | |
| STL | Đọc ASCII và binary, ghi binary | `2026-12-24-stl-import-export` |
| PLY | Đọc ASCII và binary (hai kiểu), ghi `binary_little_endian` | `2026-12-24-ply-import-export` |
| OBJ | Đọc OBJ và MTL, ghi OBJ kèm MTL và thư mục texture | `2026-12-25-obj-import-export` |

Luật hành vi của từng định dạng ở `CLAUDE.md` (mục STL, PLY, OBJ, Exporters) và lịch sử sửa luật ở `claude-changelog.md`.

## 3. Quyết định nên biết trước khi sửa (OBJ)

Các quyết định dưới đây do người làm tự chốt khi sửa lỗi, chủ repo chưa duyệt từng cái.

| Quyết định | Rủi ro nếu sai |
|---|---|
| Model vẫn vượt giới hạn entity sau khi gộp thì bị từ chối, kèm thông báo | Model trước đây mở được nhờ phần dự phòng 64 entity nay bị từ chối |
| Dòng `v` hỏng: vẫn mở, bỏ mặt dùng nó. Dòng `vt`, `vn` hỏng: vẫn từ chối | File loại sau vẫn không mở được |
| Khi xuất chỉ hỏi về file đi kèm nếu file chính chưa có, hoặc tên file đi kèm không theo tên file chính | `.mtl` dùng chung bị thay khi xuất lại mà không hỏi |
| Chỉ cảnh báo mất tangent khi vật liệu có normal map | Mesh không có normal map mất tangent mà không báo |
| Normal map là ảnh xám được ghi thành `norm` | Chương trình khác có thể bỏ qua `norm` |

Chủ repo đã quyết: chỉ số `vt`, `vn` không trỏ tới đâu thì file vẫn mở, kèm cảnh báo.

## 4. Còn để lại

- `a.obj` và `a.gltf` dùng chung thư mục `a_textures`. Xuất đè lên `a.gltf` đã có có thể thay ảnh của `a.obj` mà không hỏi. Hướng sửa: `ModelExport::FindReplaced` nêu cả thư mục khi có file `.obj` hoặc `.gltf` cùng tên.
- Đường dẫn `mtllib` không có ngoặc kép, tên file có dấu cách và đường dẫn có `..` đi qua thư mục không tồn tại bị tách thành nhiều tên: mất vật liệu (có cảnh báo), trừ khi có `<tên>.mtl`.
- Phép kiểm "mesh bị gộp" khi xuất OBJ vẫn đọc lại và tách ảnh thêm một lần (chỉ tốn thời gian).

## 5. Chưa kiểm

- Hộp hỏi ghi đè file đi kèm khi xuất (`WxEditorWindow::ShowExportDialog`) chưa được bấm thử và không có test tự động cho chính hộp thoại. Cách thử: tạo sẵn một file `car.mtl`, thêm một khối hộp trong Editor, File > Export Scene thành `car.obj` cùng thư mục; phải có câu hỏi, chọn No thì không file nào được ghi.
- File OBJ do engine xuất chưa được mở bằng chương trình khác (Blender, MeshLab).
- Lần kiểm bằng mắt trong Editor (`spider.obj`, `NormalTangentTest`) làm trước các sửa đổi cuối, chỉ ở góc nhìn mặc định.
- Chưa build và chạy test đợt này trên Linux.

## 6. Việc tiếp theo

- Mở PR vào `master` khi chủ repo muốn.
- FBX: chủ repo đã chọn `ufbx` (đọc) và `ufbx-write` (ghi), chưa bắt đầu. Theo quy tắc của chủ repo: tìm mã mẫu, tài liệu và giấy phép, trình hướng làm rồi chờ duyệt trước khi thêm thư viện hay viết mã.

## 7. Build và test

Chạy từ Developer PowerShell, có `VCPKG_ROOT`:

```powershell
cmake --preset vcpkg-debug
```

```powershell
cmake --build --preset vcpkg-debug
```

```powershell
ctest --preset vcpkg-debug
```

Nhóm test theo định dạng: `build/vcpkg-debug/test_engine_logic` với bộ lọc `StlImport`, `PlyImport`, `ObjImport`, `ObjExport`...; `test_editor` với `ModelImport`, `ModelExport`.
