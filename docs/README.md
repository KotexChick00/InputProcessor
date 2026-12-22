# Tài liệu InputProcessor

| Tài liệu | Nội dung | Đọc khi |
|---|---|---|
| [01 — Lý thuyết nền tảng](01-LY-THUYET-NEN-TANG.md) | vòng lặp game, ECS, sắp xếp topo, cây cảnh và ma trận, đường ống đồ họa, chiếu sáng Phong, trong suốt, UV, bộ nhớ, sự kiện, nhập model, chọn bằng tia, gizmo | muốn hiểu **vì sao** code viết như vậy |
| [02 — Kiến trúc và luồng mã nguồn](02-KIEN-TRUC-MA-NGUON.md) | phân tầng, bản đồ thư mục, vòng đời, một frame, các module, Editor, test, công thức mở rộng, quy ước; kèm 16 sơ đồ Mermaid | muốn biết **cái gì nằm ở đâu** và thêm tính năng ra sao |
| [03 — Toán học và vật lý nền tảng](03-TOAN-HOC-VA-VAT-LY-NEN-TANG.md) | vector, ma trận, quaternion, phép chiếu, giao tia, tham số hóa; quang học (nghịch đảo bình phương, Lambert, Phong), trộn alpha, động học; có chứng minh và ví dụ số | cần chứng minh/công thức và biết mô hình bỏ qua những gì |
| [04 — Hệ thống Animation](04-ANIMATION.md) | clip, track, key, nội suy, máy trạng thái, chuyển mượt, thứ tự trong frame, ví dụ code, cách dùng hai panel trong Editor, mở rộng, giới hạn và lỗi đã biết | làm animation từ code hay Editor, hoặc sửa hệ thống này |
| [sua-loi-input-wx.md](sua-loi-input-wx.md) | báo cáo lỗi input wx (có ngày, giữ làm lịch sử) | cần lịch sử lỗi |

Các tài liệu khác ở thư mục gốc:

- [README.md](../README.md): cách build, chạy và điều khiển.
- [CLAUDE.md](../CLAUDE.md): quy tắc thiết kế, quy ước mã và quy trình commit (luật bắt buộc).
- [claude-changelog.md](../claude-changelog.md): lịch sử thay đổi của các quy tắc.
- [BAN-GIAO.md](../BAN-GIAO.md): trạng thái các nhánh, việc còn lại, phần đã và chưa kiểm tra.

## Đọc theo thứ tự nào

1. Mới vào dự án: README gốc (build và chạy) → mục 1–4 của tài liệu 02 → mục 1–5 của tài liệu 01.
2. Sửa renderer hoặc vật liệu: mục 5–8 của tài liệu 01, mục 7 của tài liệu 02.
3. Sửa phần nhập model: mục 7–8 và 11 của tài liệu 01, mục 10 của tài liệu 02.
4. Cần hiểu công thức: tài liệu 03 (phần A cho toán, phần B cho vật lý và các giới hạn của mô hình).
5. Sửa Editor: mục 12–13 của tài liệu 01, mục 11 của tài liệu 02 và mục 6 của tài liệu 03.
6. Làm animation: tài liệu 04 (mục 1–6 để hiểu, mục 7 dùng từ code, mục 8 dùng trong Editor).

## Giữ tài liệu đúng với code

Tài liệu tham chiếu tên lớp, hàm và đường dẫn thật. Khi đổi tên, di chuyển hay xóa chúng, cập nhật tài liệu trong cùng commit. Sơ đồ Mermaid kiểm tra cú pháp được bằng gói `mermaid` (`mermaid.parse`) trước khi commit.
