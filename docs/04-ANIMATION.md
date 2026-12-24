# 04 — Hệ thống Animation

Tài liệu này mô tả hệ thống Animation trong `Core/Systems/Animation/`: nó gồm những gì, tính ra giá trị thế nào, chạy lúc nào trong một frame, dùng từ code và từ Editor ra sao. Cấu trúc chung của engine nằm ở [02-KIEN-TRUC-MA-NGUON.md](02-KIEN-TRUC-MA-NGUON.md).

Animation ở đây là **keyframe trên thuộc tính của component**: vị trí, góc xoay, tỉ lệ, màu và cường độ đèn, màu vật liệu, góc nhìn camera. Animation xương cũng đi theo đường này: clip đổi transform của các node khớp, còn mesh đi theo khớp nhờ skinning ([tài liệu 02](02-KIEN-TRUC-MA-NGUON.md#skinning)).

## Mục lục

1. [Bức tranh chung](#1-bức-tranh-chung)
2. [Thuộc tính animate được](#2-thuộc-tính-animate-được)
3. [Clip, track và key](#3-clip-track-và-key)
4. [Máy trạng thái](#4-máy-trạng-thái)
5. [Chuyển mượt giữa hai state](#5-chuyển-mượt-giữa-hai-state)
6. [Thứ tự trong một frame](#6-thứ-tự-trong-một-frame)
7. [Dùng từ code](#7-dùng-từ-code)
8. [Dùng trong Editor](#8-dùng-trong-editor)
9. [Mở rộng](#9-mở-rộng)
10. [Test](#10-test)
11. [Giới hạn đã biết](#11-giới-hạn-đã-biết)

---

## 1. Bức tranh chung

```mermaid
flowchart LR
    subgraph Asset["Dữ liệu dùng chung"]
        CT["AnimatorController<br/>parameter, state, transition,<br/>thư viện clip"]
        CL["AnimationClip<br/>wrap mode, độ dài"]
        TR["AnimationTrack của T<br/>đường dẫn node + thuộc tính"]
        KF["Keyframe của T<br/>Time, Value, Interpolation"]
        CT --> CL --> TR --> KF
    end
    AC["AnimatorComponent<br/>trên node gốc của nhân vật"]
    REG["AnimatablePropertyRegistry<br/>tên → thuộc tính"]
    SYS["AnimationSystem"]
    COMP["Component của node<br/>Transform, đèn, vật liệu, camera"]
    AC -- "Shared" --> CT
    SYS -- "FixedStep, SampleFrame" --> AC
    TR -- "mượn" --> REG
    AC -- "ghi giá trị" --> COMP
```

| Lớp | Vai trò |
|---|---|
| `AnimatablePropertyRegistry` | singleton, biết mọi thuộc tính animate được theo tên, như `"Transform.Position"` |
| `AnimationClip` | một động tác có tên: nhiều track và cách phát khi hết clip |
| `IAnimationTrack` / `AnimationTrack<T>` | các key của **một** thuộc tính trên **một** node |
| `AnimatorController` | máy trạng thái: parameter, state, transition và thư viện clip |
| `AnimatorComponent` | phát một controller trên một node; giữ state hiện tại và giá trị parameter **của riêng nó** |
| `AnimationSystem` | chạy mọi `AnimatorComponent` đang bật |

Controller và clip được giữ bằng `Shared<T>`, nên nhiều nhân vật dùng chung một controller mà mỗi nhân vật vẫn ở state khác nhau.

## 2. Thuộc tính animate được

Các thuộc tính có sẵn được đăng ký trong `Property/BuiltInAnimatableProperties.cpp`:

| Tên | Kiểu | Ghi chú |
|---|---|---|
| `Transform.Position`, `Transform.Scale` | `glm::vec3` | tọa độ cục bộ của node |
| `Transform.Rotation` | `glm::quat` | luôn quay theo cung ngắn nhất |
| `Transform.RotationEuler` | `glm::vec3` | radian; quay được hơn nửa vòng (0 → 2π là một vòng đủ), cả với key ghi bằng Add Key |
| `DirectionalLight.Color`, `PointLight.Color`, `SpotLight.Color` | `ColorRGBA` | |
| `DirectionalLight.Intensity`, `PointLight.Intensity`, `SpotLight.Intensity` | `float` | |
| `PointLight.Range`, `SpotLight.Range` | `float` | |
| `SpotLight.InnerConeAngle`, `SpotLight.OuterConeAngle` | `float` | |
| `Material.Ambient`, `Material.Diffuse`, `Material.Specular` | `ColorRGBA` | chỉ có tác dụng với `PhongMaterialData` |
| `Material.Shininess` | `float` | như trên |
| `Material.BaseColor` | `ColorRGBA` | chỉ có tác dụng với `PbrMaterialData`; màu tuyến tính |
| `Material.Emissive` | `ColorRGBA` | cả hai loại vật liệu; Phong: màu đã mã hóa gamma, PBR: màu tuyến tính |
| `Material.Metallic`, `Material.Roughness`, `Material.EmissiveStrength` | `float` | chỉ có tác dụng với `PbrMaterialData` |
| `Camera.FovY` | `float` | đặt camera về phép chiếu phối cảnh |

Thuộc tính `Material.*` chỉ có trên vật liệu đúng loại: Add Track của Editor không liệt kê thuộc tính Phong trên vật liệu PBR, và ngược lại. Đó là điều kiện tùy chọn đưa cho `Register`.

Mỗi thuộc tính là một `ComponentProperty<TComponent, T>` giữ một cặp hàm đọc/ghi. Track chỉ biết thuộc tính qua interface, nên clip, máy trạng thái và Editor không cần biết `TransformComponent` hay đèn là gì.

## 3. Clip, track và key

### Track tìm node bằng đường dẫn

Một track trỏ tới node bằng tên các node con cách nhau bởi `/`, tính từ node mang `AnimatorComponent`: `"Body/Arm"` là con `Arm` của con `Body`; chuỗi rỗng là chính node đó. Node hoặc component không tồn tại thì track đó được bỏ qua, các track khác vẫn chạy. Hệ quả: trong code, **đổi tên hoặc đổi cha của node làm track trỏ tới nó mất tác dụng**, trừ khi đổi luôn đường dẫn bằng `AnimationClip::SetTrackPath`.

Editor làm việc đó (`Editor/Animation/TrackTargets`): đổi tên hay đổi cha của node thì các track tự đổi đường dẫn theo. Khi không còn đường dẫn nào tới node:

- **Đổi tên** bị từ chối (tên có `/`, hoặc trùng với một node anh em nên track sẽ trỏ nhầm node), thanh trạng thái báo lý do.
- **Đổi cha** vẫn được làm, ví dụ kéo node ra khỏi cây của animator. Thanh trạng thái báo số track mất node.

### Giá trị giữa hai key

Với hai key liền nhau tại `t₀` và `t₁`:

```
s  = (t − t₀) / (t₁ − t₀)          tiến độ trong đoạn, 0..1
s' = Interpolation(s)              kiểu nội suy của key đầu đoạn
giá trị = Lerp(a, b, s')
```

Trước key đầu và sau key cuối, giá trị giữ nguyên bằng key đó.

| `KeyInterpolationSpec` | s' | Cảm giác |
|---|---|---|
| `Step` | 0 | giữ nguyên rồi nhảy tại key sau |
| `Linear` | s | tốc độ đều |
| `EaseIn` | s³ | chậm rồi nhanh |
| `EaseOut` | 1 − (1 − s)³ | nhanh rồi chậm |
| `EaseInOut` | 4s³ khi s < 0,5; ngược lại 1 − (2 − 2s)³ / 2 | chậm ở hai đầu |

`Lerp` phụ thuộc kiểu giá trị (`AnimationValueTraits<T>`):

- `float`, `vec2`, `vec3`, `vec4`, `ColorRGBA`: `a + (b − a)·s'` theo từng thành phần.
- `quat`: `slerp`. Nội suy từng thành phần sẽ cho quaternion không còn độ dài 1 và tốc độ quay không đều.
- `bool`: giữ `a` cho tới khi s' = 1, tức mọi kiểu nội suy đều thành `Step`.

### Thời gian trong clip

`AnimationClip::GetDuration()` là `Length` nếu được đặt, nếu không (0) thì là thời điểm key cuối cùng của mọi track. `WrapTime` đổi thời gian đã trôi qua `t` thành thời gian trong clip dài `D`:

| `AnimationWrapMode` | Thời gian trong clip |
|---|---|
| `Once` | min(t, D): dừng ở khung cuối |
| `Loop` | t mod D |
| `PingPong` | u = t mod 2D; u nếu u ≤ D, ngược lại 2D − u |

## 4. Máy trạng thái

Mỗi state phát một clip với `Speed` riêng. State **thêm đầu tiên** là state mặc định (đổi bằng `SetDefaultState`).

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Run : Speed Greater 0.1
    Run --> Idle : Speed Less 0.1
    Idle --> Jump : trigger Jump
    Jump --> Idle : Exit Time 1
```

### Parameter và điều kiện

Parameter có bốn kiểu: `Float`, `Int`, `Bool`, `Trigger`. `Trigger` là một bool tự về `false` khi transition dùng nó được kích hoạt.

| `AnimatorConditionSpec` | Đạt khi | Editor cho dùng với |
|---|---|---|
| `Greater`, `Less` | giá trị lớn hơn / nhỏ hơn `Threshold` | Float, Int |
| `Equals`, `NotEqual` | bằng / khác `Threshold` (sai số 10⁻⁵) | Int |
| `If` | giá trị là `true` | Bool, Trigger |
| `IfNot` | giá trị là `false` | Bool |

### Khi nào một transition được kích hoạt

Tất cả điều dưới đây phải đúng:

1. Transition có ít nhất một điều kiện **hoặc** bật `HasExitTime`. Không có cả hai thì nó không bao giờ chạy (Editor vẽ mũi tên màu đỏ).
2. Nếu bật `HasExitTime`: clip của state nguồn đã phát tới `ExitTime`. Đây là thời gian chuẩn hóa: 1 là hết clip. Với clip lặp, giá trị dưới 1 đạt **mỗi vòng một lần**; từ 1 trở lên chỉ đạt **một lần**.
3. Mọi điều kiện đều đạt.

Thứ tự xét: các transition từ **Any State** trước (trừ transition dẫn tới chính state hiện tại), rồi tới transition của state hiện tại theo thứ tự trong danh sách; cái đầu tiên đạt thì chạy. Trong lúc đang chuyển, không transition nào khác được xét.

State không có clip, hoặc clip dài 0 giây, có thời gian chuẩn hóa luôn bằng 1, nên `HasExitTime` với `ExitTime` = 1 rời khỏi nó ngay bước đầu tiên.

### Sửa controller khi đang chạy

Thêm hay xóa state, parameter, transition làm `GetVersion()` tăng, và mỗi animator tự gắn lại (`Rebind`) ở lần cập nhật kế tiếp: giữ state hiện tại theo `AnimatorState::Id` (chỉ số bị dồn khi một state đứng trước nó bị xóa; state hiện tại bị xóa thì về state mặc định), giữ giá trị của parameter còn cùng tên và kiểu. Lần chuyển đang chạy cũng đi tiếp từ chỗ đang dở; chỉ khi state đích bị xóa thì nó bị hủy và animator ở lại state cũ, còn khi state cũ bị xóa thì animator sang thẳng state đích. Nếu sửa thẳng qua tham chiếu (như danh sách `Transitions` của một state) thì gọi `MarkChanged()`.

## 5. Chuyển mượt giữa hai state

Transition có `Duration` (mặc định 0,25 giây; 0 là đổi ngay). Trong khoảng đó cả hai clip cùng chạy và giá trị được trộn:

```
w = thời gian đã chuyển / Duration          0..1
giá trị = Lerp(clip nguồn, clip đích, w)
```

Hai clip có thể không animate cùng thuộc tính. Các track được ghép theo cặp (đường dẫn, thuộc tính):

| Thuộc tính có trong | Trong lúc chuyển |
|---|---|
| cả hai clip | trộn hai giá trị |
| chỉ clip đích | trộn từ **giá trị lúc bắt đầu chuyển** (được chụp lại) sang clip đích |
| chỉ clip nguồn | tiếp tục chạy theo clip nguồn |

## 6. Thứ tự trong một frame

`AnimationSystem` có ưu tiên `Medium` và phụ thuộc `ScriptSystem`, nên script đặt parameter trước, animator đọc sau, rồi `RendererSystem` vẽ.

```mermaid
sequenceDiagram
    participant A as Application
    participant SC as ScriptSystem
    participant AN as AnimationSystem
    participant C as AnimatorComponent
    participant R as RendererSystem
    loop 0..n bước cố định
        A->>SC: OnFixedUpdate
        A->>AN: OnFixedUpdate
        AN->>C: FixedStep: tăng thời gian, xét transition
    end
    A->>SC: OnUpdate
    A->>AN: OnUpdate
    AN->>C: SampleFrame: tính giá trị, ghi vào component
    A->>R: OnUpdate: vẽ
```

Tách làm hai có lý do: **logic** (đổi state, dùng trigger) chạy ở bước cố định nên kết quả không phụ thuộc FPS; **hình ảnh** được tính mỗi frame để chuyển động mượt.

`SampleFrame` lấy mẫu tại thời gian của state cộng **phần dư** `Time::GetFixedRemainder()` (nhân với các tốc độ), không cộng `dt` của `OnUpdate`: `dt` là thời gian thật của cả frame, phần lớn đã được các bước cố định tính rồi, nên cộng nó làm chuyển động giật và chạy trước thời gian thật. Test `AnimationFollowsRealTime` giữ điều này ở 30, 60 và 144 FPS.

Animator đang tạm dừng **không ghi** vào component, nên các thuộc tính đó sửa tay được. Ngoại lệ: nó ghi đúng một lần sau `SetTime`, đổi state hoặc gắn lại controller. `PreviewClip` ghi ngay khi được gọi. Animator đã dừng, hoặc chưa chạy lần nào, không ghi gì.

Trước lần đầu ghi vào một thuộc tính, animator nhớ giá trị đang có của nó (`AnimatedValueBackup`). `Stop()` trả lại mọi giá trị đã nhớ, kể cả của những thuộc tính chỉ có trong state đã rời đi hoặc do `PreviewClip` ghi; `IsPosing()` cho biết animator có đang giữ giá trị nào không. Nhiều animator cùng ghi một thuộc tính của một node thì dùng chung một giá trị nhớ, là giá trị trước khi bất kỳ animator nào ghi; nó chỉ được trả lại khi animator cuối cùng còn giữ nó dừng. Vì vậy:

- Sửa tay một thuộc tính đang được animate trong lúc chạy, tạm dừng hoặc xem thử thì chỗ sửa đó mất khi `Stop`. Trong Editor nó cũng không thành một bước Undo.
- `SwapSceneValues()` tạm tráo tư thế với các giá trị đã nhớ, gọi lần nữa thì tráo lại. Lịch sử của Editor dùng nó để đọc cảnh như khi không có animation.
- Giá trị được nhớ và trả lại nguyên từng chữ số. Component giữ phép quay bằng quaternion, nên đọc `Transform.RotationEuler` rồi ghi lại thì lệch ở những chữ số cuối. Vì vậy khi track ghi góc Euler, animator nhớ `Transform.Rotation` (`AnimatablePropertyRegistry::SetStored`). Quaternion lại không nói được góc Euler nào đã có (0° hay 360°), nên nó nhớ kèm `Transform.RotationEuler` (`SetCompanion`): trả góc trước, rồi trả đúng quaternion.
- Node bị hủy giữa chừng thì được bỏ qua. Id của entity được dùng lại, nên node được nhận ra bằng id cùng số thế hệ (`EntityManager::GetGeneration`).
- Hủy `AnimatorComponent` thì không trả lại gì; gọi `Stop()` trước nếu cần.

| Lệnh của `AnimatorComponent` | Tác dụng |
|---|---|
| `Play()` / `Pause()` | chạy tiếp / tạm dừng tại chỗ |
| `Stop()` | dừng, về state mặc định tại thời điểm 0, parameter về giá trị mặc định, thuộc tính về giá trị trước khi animation ghi vào |
| `Play("Run")` | nhảy ngay tới state |
| `CrossFade("Run", 0.3f)` | chuyển mượt tới state trong 0,3 giây; nếu đang chuyển dở thì hòa tiếp từ tư thế đang thấy, không nhảy tới cuối lần chuyển cũ |
| `SetTime(t)` | đặt thời gian của state hiện tại |
| `SetSpeed(x)` | tốc độ chung, không âm |

`PlayOnStart` (mặc định bật) cho animator tự chạy từ bước cố định đầu tiên.

## 7. Dùng từ code

Ví dụ: nhân vật nhấp nhô khi đứng yên và nhảy khi nhấn Space. Node gốc có con `Body`, `Body` có con `Arm`.

```cpp
#include <Input/InputCodes.hpp>
#include <Input/KeyboardInput.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Script/Script.hpp>

using namespace CoreEngine;

Shared<AnimatorController> MakeHeroController()
{
    Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Hero");
    controller->AddParameter("Jump", AnimatorParameterSpec::Trigger);

    // Đứng yên: nhấp nhô lên xuống mãi.
    Shared<AnimationClip> idle = controller->CreateClip("Idle", AnimationWrapMode::PingPong);
    AnimationTrack<glm::vec3>* bob = idle->AddTrack<glm::vec3>("", "Transform.Position");
    bob->AddKey(0.f, glm::vec3(0.f), KeyInterpolationSpec::EaseInOut);
    bob->AddKey(1.f, glm::vec3(0.f, 0.1f, 0.f));

    // Nhảy: lên chậm dần, xuống nhanh dần; tay giơ lên cùng lúc.
    Shared<AnimationClip> jump = controller->CreateClip("Jump", AnimationWrapMode::Once);
    AnimationTrack<glm::vec3>* leap = jump->AddTrack<glm::vec3>("", "Transform.Position");
    leap->AddKey(0.f, glm::vec3(0.f), KeyInterpolationSpec::EaseOut);
    leap->AddKey(0.4f, glm::vec3(0.f, 1.5f, 0.f), KeyInterpolationSpec::EaseIn);
    leap->AddKey(0.8f, glm::vec3(0.f));
    AnimationTrack<glm::vec3>* arm = jump->AddTrack<glm::vec3>("Body/Arm", "Transform.RotationEuler");
    arm->AddKey(0.f, glm::vec3(0.f));
    arm->AddKey(0.4f, glm::vec3(glm::radians(-120.f), 0.f, 0.f));
    arm->AddKey(0.8f, glm::vec3(0.f));

    controller->AddState("Idle", idle); // State đầu tiên là state mặc định
    controller->AddState("Jump", jump);
    const size_t idleState = controller->FindState("Idle");
    const size_t jumpState = controller->FindState("Jump");

    AnimatorTransition* takeOff = controller->AddTransition(idleState, jumpState);
    takeOff->Duration = 0.1f;
    takeOff->AddCondition(AnimatorConditionSpec::If, "Jump");

    AnimatorTransition* land = controller->AddTransition(jumpState, idleState);
    land->HasExitTime = true; // ExitTime = 1: khi clip Jump chạy hết
    return controller;
}

class JumpScript : public Script
{
public:
    explicit JumpScript(KeyboardInput& keyboard)
        : mKeyboard(keyboard)
    {
    }

protected:
    void OnUpdate(float) override
    {
        if (mKeyboard.CheckIsSinglePressed(KeyboardKey::Space))
        {
            GetComponent<AnimatorComponent>()->SetTrigger("Jump");
        }
    }

private:
    KeyboardInput& mKeyboard;
};
```

Gắn vào node trong `OnInitClient`:

```cpp
hero->AddComponent<AnimatorComponent>(MakeHeroController());
ScriptComponent::AddTo<JumpScript>(hero->GetActor(), *GetInput().KeyboardInput);
```

Điều cần nhớ:

- `AddTransition` trả con trỏ chỉ có hiệu lực tới lần thay đổi cấu trúc tiếp theo của controller. Cấu hình xong một transition rồi mới thêm cái khác.
- `AddTrack<T>` trả `nullptr` nếu tên thuộc tính sai hoặc không đúng kiểu `T`.
- Đặt sai tên hoặc sai kiểu parameter thì hàm trả `false` và ghi cảnh báo, không ném ngoại lệ.
- Track `Transform.Position` ở đường dẫn rỗng ghi đè vị trí của chính node nhân vật. Muốn vừa di chuyển nhân vật vừa có animation, đặt `AnimatorComponent` trên node con.

## 8. Dùng trong Editor

Bật khung dưới cùng bằng **View > Animation**. Khung có hai thẻ, cùng làm việc với animator của node đang chọn, hoặc của node cha gần nhất có animator. Chưa có thì bấm **Add Animator**: animator mới có một state `Idle` với clip rỗng và ở trạng thái dừng.

**Thẻ Animator** (máy trạng thái):

| Phần | Thao tác |
|---|---|
| Trái | `Play`/`Pause`, `Stop`; thêm, xóa, đổi tên parameter. Khi đang chạy, sửa giá trị ở đây là đặt thẳng vào animator để thử transition |
| Giữa (đồ thị) | chuột phải: `Create State`, `Make Transition`, `Set as Default State`, `Delete State`, `Delete Transition`; kéo ô để sắp xếp; giữ chuột giữa, hoặc Alt + chuột trái từ vùng trống, để dịch; nhấp đúp state để mở clip của nó. State mặc định màu cam, transition không bao giờ chạy màu đỏ |
| Phải | thuộc tính của thứ đang chọn: controller và giá trị mặc định của parameter, state (`Clip`, `Speed`, `Wrap Mode`), hoặc transition (`Has Exit Time`, `Exit Time`, `Duration`, điều kiện) |

**Thẻ Animation** (clip):

1. Chọn clip, hoặc tạo bằng `New`; đặt `Wrap` và `Length`.
2. Chọn node cần animate trong Hierarchy, bấm `Add Track` và chọn thuộc tính. Key đầu tiên được ghi ngay bằng giá trị hiện tại.
3. Kéo thanh thời gian tới chỗ khác, chỉnh node bằng gizmo hoặc Inspector, rồi bấm `Add Key`.
4. Kéo hình thoi để dời key (làm tròn 0,01 giây; kéo qua key khác được, thả đúng chỗ của key khác thì nó dừng ở vị trí ngay trước đó), chọn `Interpolation` cho key.
5. `Preview` phát riêng clip này, không qua máy trạng thái; `Stop` kết thúc.

Xem animation không sửa cảnh. `Preview`, kéo thanh thời gian, bấm vào một key và `Play` chỉ cho thấy tư thế của clip; node trở về giá trị của cảnh khi bấm `Stop`, khi chuyển sang clip hoặc animator khác, và khi ẩn khung. Xuất cảnh hoặc kéo node sang cha khác cũng dừng mọi animator trước, nên file luôn nhận giá trị của cảnh. Ở bước 3, giá trị vừa chỉnh nằm lại trong key; không bấm `Add Key` thì nó mất khi `Stop`.

Mọi chỗ sửa clip, track, key, state, transition, điều kiện và parameter đều hoàn tác được (`Ctrl+Z`). Undo dừng việc xem trước, và kéo một key từ lúc nhấn đến lúc thả là một bước ([tài liệu 02](02-KIEN-TRUC-MA-NGUON.md#undo-và-redo)).

Transition mới tạo trong Editor **bật sẵn `Has Exit Time`**, nên nó tự chuyển khi clip chạy hết. Muốn chỉ chuyển theo điều kiện thì bỏ tick ô này sau khi thêm điều kiện.

## 9. Mở rộng

**Animate một trường mới** của component: đăng ký một lần khi khởi động, không sửa gì trong engine.

```cpp
AnimatablePropertyRegistry::GetInstance().Register<FadeComponent, float>(
    "Fade.Amount",
    [](const FadeComponent& fade) { return fade.Amount; },
    [](FadeComponent& fade, float value) { fade.Amount = value; });
```

Thuộc tính mới tự xuất hiện trong menu `Add Track` của Editor. Tên đã dùng thì `Register` trả `nullptr` và ghi cảnh báo. Đọc rồi ghi lại phải giữ nguyên component. Nếu thuộc tính chỉ là một dạng khác của giá trị component đang giữ (như góc Euler của quaternion) thì đăng ký cả thuộc tính của giá trị gốc và gọi `SetStored(tên dạng khác, tên giá trị gốc)`; nếu không, `Stop` trả lại một giá trị hơi lệch.

**Animate một kiểu giá trị mới**: thêm đặc tả `AnimationValueTraits<T>` có hàm `Lerp`. Thiếu nó thì **lỗi biên dịch** ngay tại chỗ dùng.

**Thêm kiểu nội suy**: thêm giá trị vào `KeyInterpolationSpec`, viết lớp kế thừa `IKeyInterpolation`, thêm nhánh trong `KeyInterpolationFactory`, thêm nhãn trong `AnimationEditing::GetInterpolationNames` (đúng thứ tự của enum).

**Thêm loại điều kiện**: tương tự với `AnimatorConditionSpec`, `IAnimatorCondition`, `AnimatorConditionFactory`, và hai hàm `GetConditionSpecNames`, `GetAllowedConditionSpecs` của `AnimationEditing`.

Code của Editor mà hủy node phải gọi `WxEditorWindow::NodeRemoving(node)` **trước**, để hai panel không giữ node đã giải phóng. Code sửa clip hoặc máy trạng thái thì sửa xong gọi `NotifyComponentsChanged(tên bước)`, để thành một bước Undo; dữ liệu mới của controller, state, transition hay clip phải có mặt trong `Editor/History/ControllerRecord`, của track thì trong `AnimationTrack::IsSameAs` (trường mới của `Keyframe` được so sẵn).

## 10. Test

| Bộ test | Phần Animation |
|---|---|
| `test_animation` (không cần cửa sổ) | nội suy, track, registry, clip, điều kiện, máy trạng thái, parameter, chuyển mượt, thứ tự script trước animation, chuyển động khớp thời gian thật, `Stop` trả lại giá trị cũ |
| `test_editor` (không cần cửa sổ) | nhóm `AnimationEditing`, `AnimatorSelection`, `TrackTargets`, `ControllerRecord`, `SceneHistory` |
| `test_wx_integration` (cần màn hình và OpenGL 4.1) | `EditorSceneApplication`: xem animation không sửa cảnh; kéo key, sửa clip và máy trạng thái qua hai panel thật, rồi Undo và Redo |

```sh
ctest --preset vcpkg-debug -R animation
```

Hình vẽ của đồ thị và thanh thời gian không có test tự động: kiểm bằng cách chạy Editor.

## 11. Giới hạn đã biết

- **Skin chỉ đọc từ glTF/GLB** ([tài liệu 02](02-KIEN-TRUC-MA-NGUON.md#skinning)): model FBX, DAE có xương hiện ở tư thế gốc và đứng yên, vì animation của định dạng ngoài glTF cũng chưa được đọc. Chưa có morph target.
- **Mới lưu được một phần ra đĩa**: File > Export Scene ghi các track vị trí, góc xoay và tỉ lệ của clip vào file glTF ([tài liệu 02](02-KIEN-TRUC-MA-NGUON.md#exporter-gltf)). Track khác và máy trạng thái (tham số, điều kiện, transition, tốc độ) mất khi đóng chương trình.
- **Không có** blend tree, nhiều lớp (layer), sự kiện trong clip.
- Không ngắt được một lần chuyển đang dở bằng transition khác; chỉ `Play(state)` và `CrossFade` từ code làm được.
