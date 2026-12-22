# Bàn giao: nhánh Animation và đo hiệu năng (InputProcessor)

Cập nhật: 2026-12-22. Luật làm việc nằm ở `CLAUDE.md`, lịch sử luật ở `claude-changelog.md`; đọc hai file đó trước khi sửa code.

## 1. Tóm tắt

- Đo hiệu năng (FPS và thời gian nạp model trên thanh trạng thái Editor) **đã vào `master`** qua [PR 22](https://github.com/KotexChick00/InputProcessor/pull/22), merge commit `6bfe3f0`.
- Hệ thống Animation xong phần code và test, đã gộp vào `claude/editor-frame-statistics` bằng merge commit `b77e2ce`. Phần gộp này **chỉ có trên máy, chưa push**, theo quyết định của chủ repo.
- Xung đột với `master` đã gỡ xong. Việc còn lại: chủ repo quyết định push và mở PR (mục 4).

## 2. Các nhánh

| Nhánh | Commit | Trên GitHub | Trạng thái |
|---|---|---|---|
| `master` | `6bfe3f0` | có | Đã có đo hiệu năng. Bản `master` ở máy còn ở `3bb4f0d`, cần cập nhật |
| `claude/animation-system` | `28f0fe3`, sau đó là commit file này | **không** | Đã gộp vào `claude/editor-frame-statistics`, không cần làm tiếp |
| `claude/editor-frame-statistics` | `b77e2ce`, sau đó là commit cập nhật file này | chỉ tới `55a8e4b` (phần của PR 22) | **Nhánh làm tiếp**, có cả hai chức năng, gộp vào `master` không xung đột |
| `claude/editor-perf-metrics` | `61892d7` | có | Bản gộp cũ của cả hai chức năng, PR 21 đã đóng. Không còn cần, trừ khi muốn xem lịch sử cũ |
| `claude/merge-perf-2252013-cc23c6` | `61892d7` | không | Cùng commit với nhánh trên |

`claude/editor-frame-statistics` đang được checkout ở worktree `D:\InputProcessor\.claude\worktrees\merge-perf-2252013-cc23c6`. Xóa worktree không mất nhánh, nhưng mất các file chưa commit. Nhánh `2252013/AnTruong-Claude` (`0ed94ce`) đã nằm trọn trong `claude/animation-system`.

## 3. Nhánh Animation có gì

Nền là hệ thống Animation của `2252013/AnTruong-Claude` (clip, keyframe, state machine kiểu Unity Animator, panel Animator và Animation). Các thay đổi thêm sau khi gộp:

| Commit | Nội dung |
|---|---|
| `69ea0c3` | Panel Animation dùng `Time::GetDeltaTime`, bỏ đồng hồ riêng |
| `e56c952` | Kéo thanh thời gian không còn dựng lại Inspector mỗi lần di chuột (nguyên nhân tụt hiệu năng khi kéo nhanh) |
| `7ac5509` | Tách test Animation thành executable `test_animation` |
| `98ea0cb` | Hàm trợ giúp điều kiện chuyển sang `Editor/Animation/AnimationEditing`, có test |
| `6277361` | `AnimatorSelection` dùng chung cho hai panel; `NodeRemoving` báo trước khi hủy node, tránh dùng node đã giải phóng |
| `f89eec7` | Bốn `switch` theo kiểu tham số thành `SetParameter`, `AddParameter`, `ReadParameter` |
| `b038bbf`, `0cc6ef4` | Luật tương ứng trong `CLAUDE.md` và changelog |
| `28f0fe3` | Ô Trigger tự bỏ tick khi trigger reset, kể cả khi dòng đang được chọn |

## 4. Việc tiếp theo

1. Chủ repo click thử các mục chưa kiểm tra ở mục 6.
2. Khi chủ repo đồng ý, push `claude/editor-frame-statistics` và mở PR mới vào `master` (PR 22 đã đóng sau khi merge, không dùng lại được).
3. Nếu `master` có thêm commit trước lúc đó, gộp `origin/master` vào nhánh rồi build và test lại. Hai file `msvc/*.filters` là file sinh tự động: khi xung đột, lấy một bên rồi chạy `py msvc/generate.py`.

## 5. Build và test

Mở **x64** Developer PowerShell và đặt `VCPKG_ROOT`; shell x86 làm CMake báo lỗi với wxWidgets.

```powershell
cmake --preset vcpkg-debug
```

```powershell
cmake --build --preset vcpkg-debug
```

```powershell
ctest --preset vcpkg-debug
```

Bộ `wx_integration` cần màn hình và OpenGL 4.1; bốn bộ còn lại thì không.

## 6. Đã kiểm tra

Trên `b77e2ce` (đã có cả hai chức năng), bản MSVC Debug:

- 5/5 bộ test đạt: `core`, `animation`, `engine_logic`, `editor`, `wx_integration`.
- Mở Editor: ô FPS trên thanh trạng thái và panel Animation cùng hiện, cảnh trống chạy 60 FPS (mức trần mặc định).

Trước khi gộp, trên nhánh Animation:

- Chủ repo tự chạy và xác nhận đúng: xóa node đang chỉnh, xóa node cha, File > New, đổi giữa hai model có Animator, kéo thanh thời gian / Preview / Add Key. Các bước này chạy trước khi tách nhánh.
- Chạy trong Editor trước `28f0fe3`: điều kiện Float, Int, Bool, Trigger chuyển state đúng; Parameter Defaults của Float, Int, Bool được khôi phục khi Stop.
- Bản sửa Trigger: kiểm bằng code tạm đổi giá trị qua sự kiện của lưới (đã bỏ trước khi commit).

Chưa kiểm tra:

- Click chuột thật vào ô Trigger sau bản sửa: bấm Play, tick Trigger, ô phải tự bỏ tick; tick lại một lần thì trigger bắn tiếp.
- Thời gian nạp model trên thanh trạng thái, và dùng panel Animation trên bản gộp (mới mở Editor xem, chưa thao tác).
- So sánh hiệu năng khi có và không có animator: chưa đo.

## 7. Cần biết khi làm tiếp

- Controller và clip **chỉ nằm trong bộ nhớ**, chưa có chức năng lưu: đóng Editor là mất.
- Transition tạo mới bật sẵn `Has Exit Time`, nên có thể tự chuyển state khi clip chạy hết. Muốn chỉ chuyển theo điều kiện thì bỏ tick ô này.
- Trong `AnimatorPanel::UpdateParameterValues`, dòng Float hoặc Int đang chọn cố ý không được cập nhật, để không ghi đè số đang gõ.
- Nơi nào hủy node phải gọi `WxEditorWindow::NodeRemoving(node)` trước.
- Thư mục gốc `D:\InputProcessor` đang ở `claude/editor-perf-metrics` và có file chưa theo dõi (`.agents/`, `skills-lock.json`, một số fixture trong `tests/assets`). Chưa rõ có cần giữ không; hỏi chủ repo trước khi dọn.
