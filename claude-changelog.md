# claude-changelog.md

Ghi lại mọi thay đổi của luật trong `CLAUDE.md` theo từng commit, để biết một luật được thêm ở đâu, đổi ở đâu và đổi từ gì sang gì.

## Cách ghi (cũng là một luật của `CLAUDE.md`)

- Mỗi commit làm thay đổi `CLAUDE.md` (thêm, đổi hoặc bỏ một luật) phải thêm một mục vào file này **trong cùng commit**.
- Mỗi mục có: loại thay đổi, commit gốc của luật (commit đã thêm luật đó), và bảng so sánh **Trước** (commit đang có luật) với **Sau** (commit đổi luật).
- Trước khi thêm một luật, đối chiếu nó với các luật khác. Luật nào mâu thuẫn thì sửa ngay trong cùng thay đổi và ghi vào mục đó.
- Thay đổi luật là một commit riêng gồm `CLAUDE.md` và `claude-changelog.md` cùng nhau, tách khỏi commit code của tính năng. Commit code làm trước, sau khi đã build và test; commit luật làm sau.
- Thay đổi chỉ là mô tả (không đổi luật) vẫn ghi, nhưng đánh dấu là "mô tả".
- Mục mới nhất nằm trên cùng. Hash của commit chứa mục đó ghi là "commit này" cho tới khi commit xong, sau đó có thể thay bằng hash thật.

## Bảng tra nhanh: luật nào được thêm ở đâu, đổi ở đâu

| Luật | Thêm ở | Đổi ở |
|---|---|---|
| Tôn trọng thiết kế gốc của nhánh AnTruong-Claude (mục "Design principle") | `ba81bb0` | commit này |
| Phân tầng `Core/` ← `Domain/` ← `Editor/` | `ba81bb0` (khi đó chỉ có `Core/`, `Domain/`, Editor là tool trên `Core/`) | commit này |
| Chỉ Editor (tool) được dùng `SystemManager::GetSystem<T>()` | `ba81bb0` | commit này (giới hạn vào đúng hai chỗ) |
| Quy ước đặt tên/định dạng/namespace ("Coding rules") | `ffcf4ad` (AnTruong204) | commit này (làm rõ phạm vi theo thư mục) |
| Editor chỉ chạm hệ thống ở `TextureLibrary` (sau đó thêm `GridGizmo`) | `58d28d1` (AnTruong204) | commit này (ghi rõ `ImportModel` đi qua `TextureLibrary`) |
| `test_editor` là nơi đặt logic Editor | `b17b4b4` | commit này (mô tả: thêm `ModelImport`, `NodeBounds`) |
| Đổi luật phải ghi vào `claude-changelog.md` | commit này | chưa có |
| Commit luật tách riêng khỏi commit code | commit này | chưa có |

---

## Commit này (chưa có hash): làm hết mâu thuẫn giữa các luật, thêm changelog

Loại: **đổi luật** (4 luật), **thêm luật** (3), **sửa mô tả** (3).

### 1. Truy cập hệ thống của Editor

Luật gốc thêm ở `58d28d1`; bị nới ở bản nháp chưa commit (đã hoàn lại, không bao giờ vào lịch sử git); `ba81bb0` thêm câu "Only the Editor ... may use `SystemManager`".

| | Trước (`b17b4b4`) | Sau (commit này) |
|---|---|---|
| Mục "Editor" | `TextureLibrary` và `GridGizmo` là "the only places the Editor, as a tool, reaches a system". | Vẫn là "the only two places". Thêm: phần còn lại của Editor cần resource manager thì hỏi `TextureLibrary::GetResourceManager()` (ví dụ `EditorApplication::ImportModel`), không tự gọi `SystemManager`. |
| Mục "Design principle" | "Only the Editor, as a tool, may use `SystemManager::GetSystem<T>()`." (rộng hơn mục Editor: cho phép mọi chỗ trong Editor) | Giới hạn vào đúng hai chỗ mà mục Editor liệt kê; chỗ mới cần đi qua bước "nói trước, cập nhật file này". |

Mâu thuẫn đã sửa: hai câu trên cùng nói về một việc nhưng một câu cho phép "mọi chỗ của Editor", câu kia chỉ "hai chỗ".

Thay đổi code đi kèm (commit riêng `905902a`): thêm `TextureLibrary::GetResourceManager()`; `ImportModel` dùng nó thay cho `SystemManager`.

### 2. Phân tầng thư mục

| | Trước (`ba81bb0`) | Sau (commit này) |
|---|---|---|
| Quan hệ phụ thuộc | "`Core/` knows nothing about `Domain/` or `Editor/`; `Domain/` may use `Core/`; the Editor is a tool on top of `Core/`." | Chuỗi `Core/` ← `Domain/` ← `Editor/`. `Domain/` không dùng `Editor/`. Editor được dùng `Domain/` **chỉ** để import model, qua `Editor/Scene/ModelImport`. |

Mâu thuẫn đã sửa: luật cũ không cho phép Editor dùng `Domain/`, nhưng `ModelImport` (File > Open Model) dùng `AssimpSceneImporter` và `ModelNodeBuilder` của `Domain/`. Chọn sửa luật vì import model là việc của `Domain/` (importer), còn Editor chỉ là nơi gọi; chép importer vào Editor sẽ tạo đường import thứ hai.

### 3. Quy ước đặt tên, định dạng và namespace theo thư mục

| | Trước (`ba81bb0`) | Sau (commit này) |
|---|---|---|
| Mục "Design principle" | "Follow the existing conventions (single namespace `CoreEngine`, ...)" áp dụng cho mọi tính năng. | Theo quy ước của **thư mục đang sửa**: `Core/` dùng `CoreEngine`, `Domain/` dùng namespace và style riêng, `Editor/` dùng `namespace Editor`. Các quy ước chung (`Unique`/`Shared`, factory, `IP_*`, tên hàm input) vẫn áp dụng mọi nơi. |
| Mục "Coding rules" | "`Core/` follows these rules" và "Everything in `namespace CoreEngine`." | Nói rõ phạm vi: luật này là của `Core/`; `Editor/` theo cùng luật nhưng dùng `namespace Editor`; `Domain/` giữ style hiện có (tab, K&R, `Model` / `Domain::Camera::...`), file mới trong `Domain/` theo style file bên cạnh, không reformat file cũ. |

Mâu thuẫn đã sửa: luật "single namespace `CoreEngine`" mâu thuẫn với `namespace Editor` và `namespace Model` đang tồn tại và được chính `CLAUDE.md` mô tả.

### 4. Ngoại lệ cho "không thêm đường song song"

| | Trước (`ba81bb0`) | Sau (commit này) |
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
- Mục `test_editor` nhắc `ModelImport`, `NodeBounds` và File > Open Model (`Ctrl+O`): phần này thêm trong lúc làm tính năng, gộp vào commit này.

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
| Câu về các nguồn được biên dịch | "**Only Wx/OpenGL/SpdLog sources are compiled**; `Core/Input/GLFW`, `Core/Window/GLFW` and `Core/UI/Imgui` are not in the build." | Câu bị cụt ở dấu `;`. Được hoàn thiện ở commit này. |
