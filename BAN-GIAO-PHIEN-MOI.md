# Bàn giao cho phiên mới (23/12/2026)

## 1. Tình trạng

- `origin/master` ở `4fb70ff`, đã gồm [KotexChick00/InputProcessor#27](https://github.com/KotexChick00/InputProcessor/pull/27) (Undo/Redo của Editor, phép so sánh số thực S1 đến S4), PR #28 và #29 (các lỗi nền và cascaded shadow maps). `master` cục bộ có thể cũ hơn: so với `origin/master`.
- **MSAA nằm trên nhánh `claude/busy-blackwell-f6db3f`** (worktree `.claude/worktrees/busy-blackwell-f6db3f`), tạo từ `origin/master`, **chưa push, chưa mở PR**.
- Năm bộ test đạt trên Windows (bản Debug), `tools/tidy.ps1` không còn lỗi trên các dòng đã đổi. Repo không có CI.
- Nhánh `claude/input-rounding` (`3668973`, làm tròn số người dùng nhập về 0,01) tách riêng theo yêu cầu, chỉ có ở máy, chưa push. Khi gộp có thể xung đột ở `EditorSceneApplication.hpp`, `PropertyHelpers` và `docs/02`.

### Đã xong trước nhánh này

- L6 (tỉ lệ bằng 0), L14 (cắt mặt của mesh lật gương), T6 (hướng đèn, camera), T2 và T3 (skybox và hướng nhìn với camera trực giao), T4 và N8 (góc Euler): xem `RA-SOAT-LOGIC.md`.
- Cascaded shadow maps cho đèn Directional (sửa T5): [tài liệu 02](docs/02-KIEN-TRUC-MA-NGUON.md), mục Bóng. Chủ repo đã xem trong Editor: bóng không rung.
- Undo/Redo: [BAN-GIAO-UNDO-REDO.md](BAN-GIAO-UNDO-REDO.md) và [RA-SOAT-SO-SANH.md](RA-SOAT-SO-SANH.md).

### Trên nhánh này: MSAA (mục 5.4)

Thiết kế ở [tài liệu 02](docs/02-KIEN-TRUC-MA-NGUON.md), mục MSAA; luật ở `CLAUDE.md` (Renderer và Material alpha).

| Commit | Nội dung |
|---|---|
| `b2d55df` | Cảnh vẽ vào `IFrameMultisampleBuffer` (mặc định 4 mẫu, `RendererConfiguration::SampleCount`) rồi resolve ra cửa sổ |
| `0ccdabf` | Resolve hai bước, qua một buffer `RGBA8` một mẫu |
| `35a9793` | Alpha-to-coverage làm mịn mép cắt của vật liệu MASK |
| `41ad73c`, `5051cbe`, `bc62fea`, `2d31898` | Luật, `claude-changelog.md` và điền hash |

Đã xem trong Editor: cạnh khối lập phương mịn, `alpha_modes_mask.gltf` mép đĩa mịn, `alpha_modes.gltf` (BLEND) vẫn mờ dần đúng.

Cài đặt tham khảo (MIT, không chép mã): three.js `WebGLTextures.js`, Godot `render_scene_buffers_gles3.cpp`.

## 2. Chưa làm

| Việc | Ghi chú |
|---|---|
| Push và mở PR cho nhánh MSAA | Chờ chủ repo yêu cầu |
| Thử resolve sang cửa sổ khác `RGBA8` | Máy Windows này không tạo được cửa sổ 10 bit, nên bước hai chưa có test thất bại trước khi sửa; sửa dựa theo đặc tả OpenGL |
| Chạy trên Linux | Chưa chạy lần nào |
| Mép MSAA hơi tối | Resolve lấy trung bình màu đã mã hóa gamma. Muốn đúng cần framebuffer tuyến tính; hợp làm cùng image-based lighting hoặc HDR |
| Xem model Khronos và FBX, OBJ sau khi sửa shader lit | `CLAUDE.md` (vật liệu PBR) yêu cầu; commit `35a9793` chỉ đổi alpha xuất ra, chưa xem |
| Bấm thử bằng tay các sửa đổi của PR #27 đến #29 | Ngoài bóng, mới chạy qua test; xem thêm mục 6 của `BAN-GIAO-UNDO-REDO.md` |
| Kiểm độc lập các commit sau `1047297` | Lần kiểm độc lập trước chỉ gồm Undo/Redo |
| Tên state bị từ chối khi ô còn mở, bấm Edit > Undo | Cảnh báo hiện rồi bước trước vẫn bị hoàn tác (`Editor/Inspectors/AnimatorStateInspector.cpp:37`) |
| `test_wx_integration` thỉnh thoảng thất bại | `tests/wx_integration/InputApplication.hpp:215` đọc độ dời chuột, chuột thật lướt qua cửa sổ test làm nó khác 0. Chưa sửa |
| Các mục chưa đánh dấu đã sửa trong [RA-SOAT-LOGIC.md](RA-SOAT-LOGIC.md) | L4, L5, L9 đến L13, L15 đến L19, T7 đến T12, N5 đến N7, N9 đến N15. Viết ở commit `d7a66dc`, chưa kiểm lại trên mã hiện tại |
| Hai animator dùng chung controller; id trần trong `CameraManager` | Chủ repo yêu cầu bỏ qua |

## 3. Việc tiếp theo

Tài liệu cơ sở của chủ repo là *Real-Time Rendering*, ấn bản 4 (tệp PDF trong `Downloads`). Số trang dưới đây là trang in, bằng số trang của tệp PDF trừ 21.

Thứ tự tính năng chủ repo đã chốt:

1. ~~Cascaded shadow maps~~ (mục 7.4, trang 242).
2. ~~MSAA~~ (mục 5.4).
3. **Image-based lighting cho PBR** (mục 10.5, 10.6). T3 đã sửa nên không còn vướng. Hai mục này chưa được đọc.
4. View frustum culling (mục 19.4). Chưa được đọc.

Sách không bàn animation và modeling.

## 4. Cách làm việc chủ repo yêu cầu

- Trả lời bằng tiếng Việt.
- Tính năng mới: tìm 2 đến 3 cài đặt tham khảo (chỉ MIT, Apache-2.0, BSD, zlib), đề xuất, chờ đồng ý rồi mới viết mã.
- Viết test thấy thất bại trước, rồi mới sửa. Báo nguyên nhân kèm dẫn chứng tệp:dòng.
- Xong mỗi mục: chạy năm bộ test, clang-format trên các dòng đã đổi, `tools/tidy.ps1`; cập nhật tài liệu.
- Commit riêng từng mục, hỏi trước khi commit, không push nếu chủ repo không yêu cầu.
- Đổi luật trong `CLAUDE.md` thì ghi `claude-changelog.md`, commit riêng (xem `CLAUDE.md`).

## 5. Khi build và chạy test

Trong PowerShell:

```powershell
& "D:\Visual Studio\18\Community\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
$env:VCPKG_ROOT = "D:\Visual Studio\18\Community\VC\vcpkg"
cmake --build --preset vcpkg-debug
ctest --preset vcpkg-debug
```

- Dòng `'vswhere.exe' is not recognized` khi mở Developer Shell là vô hại.
- `test_wx_integration` cần màn hình; thất bại ở `InputApplication.hpp:215` thì chạy lại.
- Test Enter ở ô Length và Time chỉ chạy trên Windows.
- Thêm hay bớt tệp mã thì chạy `py msvc/generate.py`. Nó ghi lại cả các project không đổi nội dung (khác ký tự xuống dòng): trả các tệp đó về bằng `git checkout --`.
- Công cụ điều khiển máy không thao tác được hộp thoại mở tệp đang ở thư mục dưới `.claude`: muốn mở model mẫu trong Editor thì chép nó (cùng `textures/`) sang thư mục tạm.
