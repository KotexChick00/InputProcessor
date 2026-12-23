# Bàn giao cho phiên mới (23/12/2026)

## 1. Tình trạng

- [KotexChick00/InputProcessor#27](https://github.com/KotexChick00/InputProcessor/pull/27) đã gộp vào `master` (`181df27`). Các sửa lỗi nền và cascaded shadow maps đã gộp qua PR #28 và #29. MSAA làm trên nhánh `claude/busy-blackwell-f6db3f`, chưa push.
- PR #28 và #29 đã sửa L6 (tỉ lệ bằng 0), L14 (cắt mặt của mesh lật gương), T6 (hướng đèn, camera), T2 và T3 (skybox và hướng nhìn với camera trực giao), T4 và N8 (góc Euler), xem `RA-SOAT-LOGIC.md`.
- Đã thêm cascaded shadow maps cho đèn Directional (sửa T5): [tài liệu 02](docs/02-KIEN-TRUC-MA-NGUON.md), mục Bóng. Chủ repo đã xem trong Editor: bóng không rung.
- Đã thêm MSAA 4x (mục 5.4): [tài liệu 02](docs/02-KIEN-TRUC-MA-NGUON.md), mục MSAA. Mép của vật liệu MASK được làm mịn bằng alpha-to-coverage. Còn lại: mới chạy trên Windows, resolve sang cửa sổ khác `RGBA8` chưa thử được.
- PR #27 gồm Undo/Redo của Editor, việc sửa phép so sánh số thực (S1 đến S4) và các lỗi nhỏ của Undo/Redo. Chi tiết ở [BAN-GIAO-UNDO-REDO.md](BAN-GIAO-UNDO-REDO.md) và [RA-SOAT-SO-SANH.md](RA-SOAT-SO-SANH.md).
- Năm bộ test đạt trên Windows (bản Debug), `tools/tidy.ps1` không còn lỗi trên các dòng đã đổi. Repo không có CI.
- `master` cục bộ có thể cũ hơn `origin/master`: so với `origin/master`.
- Nhánh `claude/input-rounding` (`3668973`, làm tròn số người dùng nhập về 0,01) tách riêng theo yêu cầu, chỉ có ở máy, chưa push, không nằm trong PR này. Khi gộp có thể xung đột ở `EditorSceneApplication.hpp`, `PropertyHelpers` và `docs/02`.

## 2. Chưa làm

| Việc | Ghi chú |
|---|---|
| Bấm thử bằng tay trong Editor | Các sửa đổi mới chỉ chạy qua test; xem thêm mục 6 của `BAN-GIAO-UNDO-REDO.md` |
| Kiểm độc lập các commit sau `1047297` | Lần kiểm độc lập trước chỉ gồm Undo/Redo |
| Tên state bị từ chối khi ô còn mở, bấm Edit > Undo | Cảnh báo hiện rồi bước trước vẫn bị hoàn tác (`Editor/Inspectors/AnimatorStateInspector.cpp:37`) |
| Các mục chưa đánh dấu đã sửa trong [RA-SOAT-LOGIC.md](RA-SOAT-LOGIC.md) | L4, L5, L9 đến L13, L15 đến L19, T7 đến T12, N5 đến N7, N9 đến N15. Viết ở commit `d7a66dc`, chưa kiểm lại trên mã hiện tại |
| Hai animator dùng chung controller; id trần trong `CameraManager` | Chủ repo yêu cầu bỏ qua |

## 3. Thứ tự sửa (chủ repo đã chốt: L6, L14, T6, T2, T3, T4)

Tài liệu cơ sở của chủ repo là *Real-Time Rendering*, ấn bản 4 (Akenine-Möller, Haines, Hoffman). Số trang dưới đây là trang in, bằng số trang của tệp PDF trừ 21.

Sửa lỗi nền trước:

1. Biến đổi: ~~L6~~, ~~L14~~, ~~T6~~ (đã sửa; định thức 3×3 âm là phép lật gương, trang 63).
2. Camera trực giao: ~~T2~~ (đã sửa; skybox đi theo người xem và không đổi hình dạng, trang 548), ~~T3~~ (đã sửa; đường chiếu song song, trang 93).
3. ~~T4~~ (đã sửa, chủ repo chọn lưu góc Euler đã gõ cạnh quaternion): góc Euler ngoài ±90° không lấy lại được từ ma trận (trang 73); quaternion nội suy ổn định (trang 76).

Sau đó thêm tính năng: ~~cascaded shadow maps~~ (đã làm; mục 7.4, trang 242), ~~MSAA~~ (đã làm; mục 5.4), image-based lighting cho PBR (10.5, 10.6; cần T3 trước), view frustum culling (19.4). Các mục 10.5, 10.6 và 19.4 chưa được đọc. Sách không bàn animation và modeling.

## 4. Cách làm việc chủ repo yêu cầu

- Mỗi lỗi: viết test thấy thất bại trước, rồi mới sửa. Báo nguyên nhân kèm dẫn chứng tệp:dòng.
- Xong mỗi mục: chạy năm bộ test, clang-format trên các dòng đã đổi, `tools/tidy.ps1`; cập nhật tài liệu.
- Commit riêng từng mục, hỏi trước khi commit, không push nếu chủ repo không yêu cầu.
- Đổi luật trong `CLAUDE.md` thì ghi `claude-changelog.md`, commit riêng (xem `CLAUDE.md`).

## 5. Khi chạy test

- Build trong Developer PowerShell (x64) có `VCPKG_ROOT`, preset `vcpkg-debug`.
- `test_wx_integration` cần màn hình. `InputApplication.hpp:215` có thể thất bại khi chuột thật lướt qua cửa sổ test: chạy lại.
- Test Enter ở ô Length và Time chỉ chạy trên Windows.
