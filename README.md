# InputProcessor — engine 3D (ECS) và Editor cảnh

## Tổng quan

Tài liệu chi tiết nằm trong [`docs/`](docs/README.md): [lý thuyết nền tảng](docs/01-LY-THUYET-NEN-TANG.md), [kiến trúc, luồng mã nguồn kèm sơ đồ](docs/02-KIEN-TRUC-MA-NGUON.md), [toán học, vật lý nền tảng](docs/03-TOAN-HOC-VA-VAT-LY-NEN-TANG.md) và [hệ thống Animation](docs/04-ANIMATION.md).

Có hai chương trình chạy trên ECS của engine: `Editor` (target `Editor`, thư mục `Editor/`) là nơi mở và xem model, đọc glTF/GLB, FBX, OBJ...; `DomainDemo` (`main.cpp`) là cảnh mẫu dựng bằng các component (khối, đèn, robot bằng cây `Node`), không mở model. Chọn target `Editor` để mở mô hình của bạn.

Ứng dụng dùng backend wxWidgets làm nền window/input duy nhất, qua các interface window/input/application có sẵn. Một vòng lặp của engine dispatch sự kiện wx, cập nhật camera, render, reset input rồi swap buffers. Backend GLFW cũ đã bị xóa hoàn toàn khỏi repo (cả `Core/Window/GLFW` lẫn `Core/Input/GLFW`).

Trong Editor, menu **File → Open Model... (Ctrl+O)** dùng hộp thoại hệ thống để chọn model (`.gltf`, `.glb`, `.fbx`, `.obj`, `.dae`, `.3ds`, `.stl`, `.ply`); model được thêm vào cảnh thành một cây node mới và Editor căn camera vào nó. File glTF có nhiều scene thì Editor hỏi mở scene nào. Mở lỗi thì cảnh hiện tại được giữ nguyên.

Menu **File → Export Scene... (Ctrl+E)** ghi cả cảnh ra `.glb` (một file), `.gltf` (kèm `.bin` và thư mục `_textures`), `.stl`, `.ply` hoặc `.obj`. File glTF mở lại trong Editor vẫn như cũ. STL chỉ giữ hình khối: chọn **STL for 3D printing** (mm, trục Z lên) hoặc **STL, m, Y up**. PLY giữ hình khối, normal, UV và màu đỉnh (màu nền của vật liệu được nhân vào màu đỉnh): chọn **PLY, m, Y up** hoặc **PLY, mm, Z up**. OBJ (**OBJ, m, Y up**) ghi kèm file `.mtl` và ảnh texture trong thư mục `_textures`: giữ tên node và texture (tên vật liệu trong `.mtl` đặt theo node đầu tiên dùng vật liệu đó), không giữ cây node. Thanh trạng thái báo những gì không ghi được. Khi file xuất là file mới mà file hay thư mục đi kèm (`.mtl`, `.bin`, `_textures`) đã có, Editor hỏi trước khi ghi đè. **File → Export Selected Node... (Ctrl+Shift+E)** chỉ ghi node đang chọn và cây con của nó, ở đúng chỗ của nó trong cảnh. Clip của animator được ghi khi nó đổi vị trí, góc xoay hay tỉ lệ. Skybox, script, máy trạng thái và track khác của animator không được ghi, thanh trạng thái sẽ báo khi cảnh có chúng.

glTF/GLB, STL, PLY và OBJ (kèm MTL) được đọc bằng importer của dự án (`GltfSceneImporter`, `StlSceneImporter`, `PlySceneImporter`, `ObjSceneImporter`), định dạng khác bằng Assimp (`AssimpSceneImporter`); tất cả đi qua `ModelNodeBuilder`. Đọc được: mesh, transform của node, normal, UV, vertex color, màu base color, vật liệu PBR metallic-roughness (của glTF, kèm occlusion, emissive và `KHR_materials_unlit`; của định dạng khác khi file có hệ số metallic hoặc map metalness/roughness), màu specular, độ bóng, emissive và texture diffuse/specular/normal của vật liệu Phong (file ngoài hoặc PNG/JPEG nhúng; đường dẫn texture gãy, hay gặp ở FBX, được tìm lại theo tên file cạnh model hoặc trong thư mục `textures`), đèn, camera, skin (khung xương), animation của node, trạng thái ẩn của node (`KHR_node_visibility`, chỉ từ glTF/GLB), và `alphaMode` của glTF (`OPAQUE`, `MASK` với `alphaCutoff`, `BLEND`). Vật liệu PBR được chiếu sáng theo PBR (kèm ánh sáng từ skybox khi cảnh có), vật liệu còn lại theo Phong. Skin được vẽ và xuất lại được ra glTF; chưa đọc morph target và texture opacity. Chỉ tam giác được vẽ: điểm và đường trong file bị bỏ qua.

Engine có hệ thống animation riêng: keyframe trên thuộc tính của component (vị trí, góc xoay, tỉ lệ, đèn, vật liệu, camera), phát bằng máy trạng thái kiểu Unity Animator. Tạo và sửa trong Editor ở khung **View → Animation**, hoặc bằng code; xem [docs/04-ANIMATION.md](docs/04-ANIMATION.md). Animation của node trong file model (glTF, FBX, DAE...) được đọc thành clip (bấm Play để xem). File → Export Scene ghi clip của node trở lại; máy trạng thái (tham số, transition) chưa lưu được ra file.

Thanh trạng thái của Editor hiện FPS và thời gian mỗi frame; sau khi mở model nó hiện thời gian nạp.

Phần camera dùng nguyên namespace `Domain::Camera::OrbitCamera`, `InputMap` và state machine của nhánh `feat/domain` (`35c6905`). Các TODO bàn phím được hoàn thành trong `States/OrbitingState.cpp`, `PanningState.cpp` và `DollyingState.cpp`; không còn controller riêng ở `Domain/Camera/`.

`Application::GetInput()` trả về tham chiếu tới input được lưu trong application, để controller không giữ tham chiếu tới một giá trị tạm. Resource manager dùng tên header chuẩn `IResourceManager.hpp` và giữ cả factory framebuffer của nhóm lẫn API upload texture nhúng cho GLB.

`examples/gltf_viewer.cpp` là viewer cũ trước khi có ECS, không còn được build, giữ lại để tham khảo.

## Kiến trúc scene (ECS)

ECS lõi nằm ở `Core/ECS/` (entity, component, system, không phụ thuộc `Domain`). Nội dung scene là cây `Node` (`Core/Scene/`), mỗi node mang các component (transform, mesh, vật liệu, đèn, camera, script, animator) và được `RendererSystem` vẽ. Model đọc từ file được `Domain/Model` biến thành cây `Node` (importer do `SceneImporterFactory` chọn → `ModelNodeBuilder`); Editor nạp model bằng File > Open Model. Mô tả chi tiết và các quy tắc thiết kế nằm trong `CLAUDE.md`.

Lớp viewer cũ của nhánh `master` (`Domain/Scene/`: `SceneLoader`, `ViewState`, `ViewerController` và các system riêng) đã bị gỡ; muốn xem lại thì dùng lịch sử git.

## Build dùng chung cho VS Code và Visual Studio

Dùng `CMakePresets.json` ở thư mục gốc làm cấu hình build chung. Không cần sửa đường dẫn thư viện trong IDE. CMake chọn generator theo máy; build preset chọn đúng Debug/Release cả khi generator có nhiều cấu hình. CMake cần phiên bản 3.21 trở lên và compiler C++20 hỗ trợ `std::format` (GCC 13+, hoặc MSVC của Visual Studio 2022 trở lên).

### Windows: chuẩn bị một lần

Cài workload **Desktop development with C++** và thành phần CMake trong Visual Studio hoặc Visual Studio Build Tools. Người dùng VS Code chỉ cần Build Tools để có cùng compiler MSVC với đồng đội dùng Visual Studio.

Nếu chưa có vcpkg, chạy trong PowerShell:

```powershell
git clone https://github.com/microsoft/vcpkg C:\dev\vcpkg
C:\dev\vcpkg\bootstrap-vcpkg.bat
$env:VCPKG_ROOT = 'C:\dev\vcpkg'
[Environment]::SetEnvironmentVariable('VCPKG_ROOT', $env:VCPKG_ROOT, 'User')
```

Nếu đã có vcpkg, đặt `VCPKG_ROOT` bằng đường dẫn thư mục đó. Mở lại IDE sau khi đặt biến môi trường. CMake sẽ cài các thư viện theo `vcpkg.json` và baseline đã khóa trong `vcpkg-configuration.json` khi configure lần đầu; cần internet và có thể mất thời gian.

### VS Code

1. Mở thư mục gốc chứa `CMakeLists.txt`; cài hai extension được đề xuất: **C/C++** và **CMake Tools**.
2. Chạy **CMake: Select Configure Preset**, chọn `vcpkg-debug` trên Windows hoặc `debug` khi đã có thư viện hệ thống.
3. Chạy **CMake: Configure**, rồi **CMake: Build**.
4. Chạy **CMake: Set Launch/Debug Target**, chọn `Editor` (hoặc `DomainDemo` cho cảnh mẫu); chạy **CMake: Debug** hoặc **CMake: Run Without Debugging**.

Thư mục `.vscode/` không còn được theo dõi trong repo, nên IntelliSense và cấu hình debug do mỗi người tự đặt. Cả `Editor` lẫn `DomainDemo` đều không nhận đối số; mở model bằng **Ctrl+O** trong Editor.

### Visual Studio

Mở **File → Open → Folder** và chọn thư mục dự án, rồi chọn preset `vcpkg-debug`. Sau khi configure xong, chọn target `Editor` (hoặc `DomainDemo`) làm startup item, build và chạy bằng F5/Ctrl+F5. Editor khởi động với cảnh trống; mở model bằng Ctrl+O.

Đây là đường build dùng chung với VS Code. Project `.slnx` riêng vẫn được giữ cho ai dùng cấu hình project truyền thống; project đó chỉ chạy với Visual Studio đã cài đúng toolset `v145`. Nếu không có toolset này, mở thư mục bằng CMake như trên để dùng compiler hiện có.

### Terminal

Trong Developer PowerShell / x64 Native Tools Command Prompt trên Windows:

```sh
cmake --preset vcpkg-debug
cmake --build --preset vcpkg-debug
ctest --preset vcpkg-debug
```

Thay `vcpkg-debug` bằng `vcpkg-release` để build Release. Các preset `debug`/`release` dùng thư viện hệ thống; có thể ghi tùy chỉnh riêng của máy trong `CMakeUserPresets.json` (đã được gitignore).

Trên Ubuntu 24.04, cài dependency rồi dùng preset hệ thống:

```sh
sudo apt install cmake g++ libwxgtk3.2-dev libassimp-dev libglm-dev libspdlog-dev libstb-dev libgl-dev
cmake --preset debug
cmake --build --preset debug
```

MikkTSpace (thư viện tính tangent cho normal map) không nằm trong danh sách trên: CMake tự tải mã nguồn của nó khi configure lần đầu; cần internet.

GLAD dùng source có sẵn trong `Library/Glad`. CMake ưu tiên các target wxWidgets từ vcpkg để liên kết đúng Debug/Release; thư viện hệ thống được tìm qua `wx-config`.

## Chạy

Trên Windows, mở `InputProcessor.slnx` trong Visual Studio, build rồi chạy `Editor` hoặc `DomainDemo`; executable Debug nằm trong `x64\Debug\` (`Editor.exe`, `DomainDemo.exe`). Với CMake, executable nằm trong `build/vcpkg-debug/` (generator Ninja) hoặc `build/vcpkg-debug/Debug/` (generator Visual Studio); target `Editor` nằm sau tuỳ chọn `INPUTPROCESSOR_BUILD_EDITOR`.

```sh
./build/debug/Editor        # mở rồi nạp model bằng Ctrl+O
./build/debug/DomainDemo    # cảnh mẫu, không nhận đối số
```

Cả hai chương trình đều không nhận đường dẫn model hay tuỳ chọn dòng lệnh.

Điều khiển trong viewport của Editor (cũng hiện ở thanh trạng thái):

| Thao tác | Điều khiển |
|---|---|
| Mở model | Menu File → Open Model... hoặc Ctrl+O |
| Xuất cảnh | Menu File → Export Scene... hoặc Ctrl+E |
| Xuất riêng node đang chọn | Menu File → Export Selected Node... hoặc Ctrl+Shift+E |
| Hoàn tác / làm lại | Menu Edit → Undo hoặc Ctrl+Z; Edit → Redo hoặc Ctrl+Y |
| Nhìn quanh / bay | Giữ chuột phải kéo để nhìn, W/A/S/D di chuyển, Q/E xuống/lên, Shift nhanh hơn |
| Xoay quanh điểm nhìn | Giữ chuột giữa và kéo |
| Dịch chuyển (pan) | Shift + chuột giữa |
| Zoom | Cuộn chuột |
| Chọn / kéo tay cầm | Chuột trái (Ctrl để snap) |
| Công cụ Move / Rotate / Scale | W / E / R |
| Căn camera vào vật đang chọn | F |
| Xoá node đang chọn | Del |

Node tạo từ menu Create nằm ở gốc cảnh; muốn tạo node con thì chuột phải vào node cha trong Hierarchy → Add Child. New Scene, Exit và nút đóng cửa sổ chỉ hỏi khi cảnh có chỗ sửa chưa xuất ra file.

### Thư viện camera `Domain/Camera`

Hai đoạn dưới nói về thư viện camera `Domain/Camera` (`OrbitCamera`, `InputMap`, state machine). Hiện chỉ các test và `examples/gltf_viewer.cpp` (không còn được build) dùng nó; Editor dùng `EditorCameraScript` riêng, còn `DomainDemo` có camera và điều khiển riêng trong `main.cpp`.

Các phím và nút được bind qua `InputMap`, có thể đổi bằng `GetInputMap().BindAction(...)`. State machine giữ quy tắc mỗi thời điểm một gesture dùng mouse delta; gesture vừa nhấn có thể giành quyền, gesture còn giữ được tiếp tục sau khi gesture hiện tại kết thúc. Bàn phím dùng delta time; di chuột không giữ nút không được tính là kéo khi đang điều khiển bằng phím.

Camera được căn theo bounding box của vertex đã áp dụng transform node; giới hạn zoom và clipping thay đổi theo kích thước mô hình. Resize cập nhật viewport và aspect ratio; mất focus/capture xóa các phím/nút đang giữ.

## Kiểm thử

```sh
ctest --preset debug
```

Các test GUI cần display và OpenGL 4.1. Trên Linux CI không có display:

```sh
GDK_BACKEND=x11 xvfb-run -a ctest --preset debug
```

Bộ kiểm thử bao gồm:

- Camera/state: xoay, pan, dolly bằng bàn phím, rebind, chuyển gesture, thả phím, reset sau fit, giới hạn zoom, projection và viewport bằng 0.
- Input: pressed/held/released/just-pressed và reset delta/scroll theo frame.
- Đọc GLTF thật: data URI, buffer/texture ngoài, GLB với PNG nhúng, transform node, file lỗi/không tồn tại, đuôi viết hoa và handler không có fallback, texture dùng chung và import lặp lại.
- Tích hợp wx: event input qua cửa sổ thật, resize, mất focus, upload texture nhúng, yêu cầu đóng qua API, nút đóng cửa sổ và mở lại ứng dụng; input ổn định cho controller và framebuffer màu của nhóm. Menu File: item Open/Exit tồn tại, menu event Open đi hết đường dialog (giả lập) → callback → `EventDispatcher`.
- Importer và cây node: hình học tương đương giữa cây và bản gộp phẳng, quy ước UV, tìm lại texture có đường dẫn gãy, `alphaMode` và blending, wrap mode, `doubleSided`, normal map, điểm/đường lẫn trong mesh, alpha màu diffuse của COLLADA (`test_engine_logic`); logic Editor và công cụ trên model nạp từ file (`test_editor`, chạy không cần display).
- Animation: nội suy, track, clip, máy trạng thái, chuyển mượt, `Stop` trả lại giá trị cũ (`test_animation`, chạy không cần display).

Các fixture nhỏ trong `tests/assets` chia hai nhóm: `models/<định dạng>/` (model mẫu để xem, mỗi định dạng một thư mục) và `features/` (tệp kiểm tính năng khác: glTF/GLB cho alpha, đèn, shear, texture; ảnh; skybox). Một phần lấy từ `test/models` của Assimp (giấy phép từng tệp chưa kiểm); không cần tải model khi build.

Bản Debug trên Windows (MSVC, preset `vcpkg-debug`) đã build và đạt cả năm bộ test tại `35268b7`. Các phiên bản cũ đã chạy trên Linux; bản hiện tại chưa build lại trên Linux và chưa build Release. Các cấu hình IDE không chứa đường dẫn riêng của máy phát triển.
