#pragma once
#include <Model/ImportedCamera.hpp>
#include <Model/ImportedLight.hpp>
#include <Systems/Renderer/Components/MeshData.hpp>
#include <Systems/Renderer/Resource/ITexture.hpp>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace Model {
	// Cách alpha của vật liệu được dùng (theo alphaMode của glTF).
	enum class AlphaMode {
		Opaque, // bỏ qua alpha, vẽ đặc
		Mask,   // pixel có alpha < AlphaCutoff bị bỏ, không blending
		Blend   // blending theo alpha
	};

	// Mặt nào của tam giác được vẽ (theo doubleSided của glTF).
	enum class FaceSides {
		Unspecified, // định dạng không nêu (FBX, OBJ...): vẽ cả hai mặt, chiếu sáng theo normal của file
		Single,      // bỏ mặt sau
		Double       // vẽ cả hai mặt, mặt sau được chiếu sáng với normal lật lại
	};

	// Phần chỉ vật liệu Phong có: định dạng không có metallic-roughness (FBX, OBJ...), và file glTF do engine xuất từ vật
	// liệu Phong.
	struct ImportedPhong {
		glm::vec3 Ambient{ 1.0f };
		glm::vec3 Specular{ 0.3f };
		float Shininess = 32.0f;
		CoreEngine::ITexture* SpecularTexture = nullptr;
		glm::vec3 Emissive{ 0.0f }; // đã mã hóa gamma, thành phần được lớn hơn 1
		CoreEngine::ITexture* EmissiveTexture = nullptr; // nhân với Emissive
	};

	// Phần chỉ vật liệu PBR có (metallic-roughness của glTF), mặc định như đặc tả. Texture (nếu có) nhân với các số này.
	struct ImportedPbr {
		float Metallic = 1.0f;
		float Roughness = 1.0f;
		CoreEngine::ITexture* MetallicRoughnessTexture = nullptr; // roughness ở kênh G, metallic ở kênh B
		glm::vec3 Emissive{ 0.0f }; // màu tuyến tính
		float EmissiveStrength = 1.0f; // nhân với Emissive, được lớn hơn 1
		CoreEngine::ITexture* EmissiveTexture = nullptr;
		CoreEngine::ITexture* OcclusionTexture = nullptr; // độ che khuất ở kênh R
		float OcclusionStrength = 1.0f; // 0: bỏ qua OcclusionTexture
		bool IsUnlit = false; // hiện nguyên màu nền, không nhận sáng
	};

	// Vật liệu của một mesh trong file model (tương ứng PhongMaterialData hoặc PbrMaterialData của ECS). Texture thuộc
	// resource manager của renderer (mượn, không sở hữu), nullptr nếu không có; nguồn của chúng ở ImportedScene::Textures.
	struct ImportedMaterial {
		glm::vec4 BaseColor{ 1.0f }; // Phong: màu khuếch tán đã mã hóa gamma. Pbr: tuyến tính
		CoreEngine::ITexture* BaseColorTexture = nullptr; // nhân với BaseColor
		// glTF: lấy từ alphaMode. Định dạng khác (FBX, OBJ...) không có khoá này: Blend nếu opacity < 1, ngược lại Opaque.
		AlphaMode Alpha = AlphaMode::Opaque;
		float AlphaCutoff = 0.5f; // chỉ dùng khi Alpha == Mask
		FaceSides Sides = FaceSides::Unspecified;
		// Normal map (tangent space, trục Y theo chiều V tăng như glTF/OpenGL); NormalScale nhân vào X và Y của nó.
		CoreEngine::ITexture* NormalTexture = nullptr;
		float NormalScale = 1.0f;
		// Cách vật liệu được chiếu sáng, kèm các trường chỉ cách đó dùng.
		std::variant<ImportedPhong, ImportedPbr> Shading;
	};

	// Một texture mà các vật liệu của file dùng, đủ để ghi lại nó ra file khác: ITexture không cho đọc lại điểm ảnh hay cách
	// lấy mẫu.
	struct ImportedTexture {
		CoreEngine::ITexture* Texture = nullptr; // thuộc resource manager
		// Đường dẫn file đã tìm được (TexturePathResolver), hoặc nhãn của ảnh nhúng trong file model ("embedded image 0": không
		// chứa ký tự cấm trong tên file, để ô chọn file của Editor hiện được).
		std::string Source;
		// Nội dung gốc (PNG, JPEG...) của ảnh nhúng trong file model; nullptr khi Source là đường dẫn file.
		std::shared_ptr<const std::vector<unsigned char>> EmbeddedBytes;
		CoreEngine::TextureConfiguration Sampler;
	};

	// Một mesh của node: hình học theo toạ độ cục bộ của node, sẵn sàng đưa vào MeshComponent.
	struct ImportedMesh {
		std::string Name;
		CoreEngine::MeshData Data;
		ImportedMaterial Material;
		bool HasVertexColors = false;
		bool CastShadows = true;
		int Skin = -1; // chỉ số trong ImportedScene::Skins; -1: mesh cứng
	};

	// Bộ khớp mà các mesh được skin đi theo (MeshData::JointIndices là chỉ số trong Joints).
	struct ImportedSkin {
		std::string Name;
		std::vector<int> Joints; // chỉ số trong ImportedScene::Nodes
		std::vector<glm::mat4> InverseBindMatrices; // một ma trận mỗi khớp
	};

	// true: TRS đọc ra từ matrix (ghép lại thành recomposed) làm mất một phần của nó, tức matrix có shear. Mỗi cột của phần
	// 3x3 được so theo độ dài của chính nó (tỉ lệ của trục đó), nên node rất nhỏ và rất lớn được xét như nhau; số hạng thứ
	// hai là nhiễu làm tròn của ma trận float, cho cột gần bằng 0. Vị trí được chép nguyên nên không so.
	inline bool IsShearDropped(const glm::mat4& matrix, const glm::mat4& recomposed) {
		const float longest = std::max(
			{ glm::length(glm::vec3(matrix[0])), glm::length(glm::vec3(matrix[1])), glm::length(glm::vec3(matrix[2])) }
		);
		for (int column = 0; column < 3; ++column) {
			const float tolerance = 1e-4f * glm::length(glm::vec3(matrix[column])) + 1e-6f * longest;
			// Viết ngược phép so để NaN (ma trận có số quá lớn) cũng tính là khác.
			if (!(glm::length(recomposed[column] - matrix[column]) <= tolerance)) return true;
		}
		return !(std::fabs(recomposed[3][3] - matrix[3][3]) <= 1e-4f); // hàng cuối của ma trận
	}

	// Một node của file model, giữ nguyên transform cục bộ (không áp vào đỉnh).
	struct ImportedNode {
		std::string Name;
		int Parent = -1; // chỉ số node cha trong ImportedScene::Nodes, -1 = node gốc

		// Transform cục bộ so với node cha (TRS tách từ ma trận của file).
		glm::vec3 Position{ 0.0f };
		glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
		glm::vec3 Scale{ 1.0f };
		// true: ma trận gốc có shear mà TRS không biểu diễn được, shear bị bỏ.
		bool HasShear = false;

		bool IsVisible = true; // false: mesh và đèn của node này và của mọi node con không hiện

		std::vector<ImportedMesh> Meshes;
		// Đèn gắn với node, vị trí/hướng theo toạ độ cục bộ của node.
		std::vector<ImportedLight> Lights;
		std::optional<ImportedCamera> Camera;
	};

	enum class AnimatedProperty {
		Position,
		Rotation,
		Scale
	};

	enum class AnimationInterpolation {
		Step, // giữ giá trị của key trước tới key sau
		Linear // đi thẳng giữa hai key; góc xoay quay đều theo đường ngắn nhất
	};

	// Chuyển động của một thuộc tính trong transform cục bộ của một node.
	struct ImportedAnimationChannel {
		int Node = 0; // chỉ số trong ImportedScene::Nodes
		AnimatedProperty Property = AnimatedProperty::Position;
		AnimationInterpolation Interpolation = AnimationInterpolation::Linear;
		std::vector<float> Times; // giây, tăng ngặt, không âm
		std::vector<glm::vec4>
			Values; // mỗi key một giá trị: Position (mét) và Scale ở xyz, Rotation là quaternion x, y, z, w dài 1
	};

	// Khi phát tới cuối.
	enum class AnimationWrap {
		Once, // dừng ở tư thế cuối
		Loop, // phát lại từ đầu
		PingPong // phát ngược lại, rồi lại xuôi
	};

	struct ImportedAnimation {
		std::string Name;
		AnimationWrap Wrap = AnimationWrap::Loop; // file không nêu: Loop
		std::vector<ImportedAnimationChannel> Channels; // mỗi thuộc tính của một node có tối đa một channel
	};

	// Kết quả đọc file theo cây node. Node cha luôn đứng trước node con trong Nodes.
	struct ImportedScene {
		std::vector<ImportedNode> Nodes;
		std::vector<ImportedSkin> Skins; // rỗng khi Flattened
		// true: file quá nhiều node nên đã gộp thành 1 node với đỉnh/đèn theo toạ độ thế giới.
		bool Flattened = false;
		// Rỗng khi Flattened: không còn node để chuyển động.
		std::vector<ImportedAnimation> Animations;
		// Các texture mà vật liệu trong Nodes dùng, mỗi texture một lần.
		std::vector<ImportedTexture> Textures;
		// Những gì file có mà không được đọc hoặc không thể hiện được, để báo cho người dùng (xem Warn).
		std::vector<std::string> Warnings;

		// Thêm một câu vào Warnings; mỗi câu chỉ có một lần dù nhiều mesh hay vật liệu cùng gặp.
		void Warn(const std::string& message) {
			if (std::find(Warnings.begin(), Warnings.end(), message) == Warnings.end()) Warnings.push_back(message);
		}

		size_t CountMeshes() const {
			size_t count = 0;
			for (const ImportedNode& node : Nodes) count += node.Meshes.size();
			return count;
		}
	};

	// Hỏi người dùng muốn đọc scene nào của một file có nhiều scene. names: tên của từng scene; defaultScene: scene mà file
	// muốn hiện. Trả về chỉ số trong names, hoặc nullopt khi người dùng không muốn mở file nữa.
	using SceneChooser =
		std::function<std::optional<size_t>(const std::vector<std::string>& names, size_t defaultScene)>;

	class ISceneImporter {
	public:
		virtual ~ISceneImporter() = default;
		// nullptr nếu không đọc được file.
		// Nếu số entity cần để dựng cây (node + mesh + đèn) vượt maxEntities thì gộp thành 1 node (Flattened)
		// để không vượt giới hạn component của ECS.
		virtual std::unique_ptr<ImportedScene> ImportScene(const char* file, size_t maxEntities) = 0;
	};
}
