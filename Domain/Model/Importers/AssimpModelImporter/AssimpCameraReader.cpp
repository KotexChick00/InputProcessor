#include "AssimpCameraReader.hpp"
#include <glm/gtc/quaternion.hpp>
#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <utility>

namespace Model {
	namespace {
		constexpr float DefaultAspectRatio = 16.0f / 9.0f; // khi file không nêu, để đổi góc ngang sang góc dọc

		// nullopt khi engine không vẽ được góc nhìn này. clipUnit: số mét của một đơn vị của mặt cắt.
		std::optional<ImportedCamera> ToCamera(const aiCamera& source, bool isFbx, float clipUnit) {
			// FBX cho nửa góc nhìn ngang, các định dạng khác cho cả góc.
			const float half = isFbx ? source.mHorizontalFOV : source.mHorizontalFOV / 2.0f;
			const float aspect = source.mAspect > 0.0f ? source.mAspect : DefaultAspectRatio;

			ImportedCamera camera;
			camera.FovY = 2.0f * std::atan(std::tan(half) / aspect);
			camera.AspectRatio = source.mAspect > 0.0f ? source.mAspect : 0.0f;
			camera.NearClip = source.mClipPlaneNear * clipUnit;
			camera.FarClip = source.mClipPlaneFar * clipUnit;
			// Viết ngược phép so để NaN cũng bị loại. ImportedCamera coi FarClip 0 là không giới hạn, còn Assimp thì không.
			const bool canBeDrawn = camera.FovY >= glm::radians(1.0f) && camera.FarClip > camera.NearClip;
			if (!canBeDrawn || !camera.IsValid()) return std::nullopt;
			return camera;
		}

		// Phép quay đưa hướng nhìn -Z, +Y hướng lên về hướng của camera trong node; nullopt khi hai hướng đó không tạo
		// được một hệ trục.
		std::optional<glm::quat> ToRotation(const aiCamera& source) {
			const glm::vec3 direction(source.mLookAt.x, source.mLookAt.y, source.mLookAt.z);
			const glm::vec3 up(source.mUp.x, source.mUp.y, source.mUp.z);
			if (!(glm::length(glm::cross(direction, up)) > 1e-6f)) return std::nullopt;
			return glm::quatLookAt(glm::normalize(direction), glm::normalize(up));
		}

		bool IsNoRotation(const glm::quat& rotation) {
			return glm::length(glm::vec3(rotation.x, rotation.y, rotation.z)) < 1e-6f && rotation.w > 0.0f;
		}

		// Camera của FBX ghi độ dài theo đơn vị của file, mà aiProcess_GlobalScale không đổi camera.
		float FbxMetersPerUnit(const aiScene& scene) {
			float centimeters = 0.0f;
			if (scene.mMetaData && scene.mMetaData->Get("UnitScaleFactor", centimeters) && centimeters > 0.0f)
				return centimeters / 100.0f;
			return 1.0f;
		}

		// Assimp để <unit meter> của COLLADA ở transform của node gốc (cùng phép xoay trục), nên mặt cắt của camera còn
		// theo đơn vị của file. Vị trí của camera là trong node, đã chịu scale đó.
		float ColladaMetersPerUnit(const aiScene& scene) {
			if (!IsSourceFormat(scene, "Collada") || !scene.mRootNode) return 1.0f;
			const aiMatrix4x4& root = scene.mRootNode->mTransformation;
			const float meters = aiVector3D(root.a1, root.b1, root.c1).Length();
			return meters > 0.0f ? meters : 1.0f;
		}
	}

	void AssimpCameraReader::Read(const aiScene& scene, const NodeIndices& nodes, ImportedScene& result) {
		const bool isFbx = IsFbx(scene);
		const float positionUnit = isFbx ? FbxMetersPerUnit(scene) : 1.0f;
		const float clipUnit = isFbx ? positionUnit : ColladaMetersPerUnit(scene);
		// Assimp đưa vị trí camera của 3DS vào cả node lẫn mPosition (ra xa gấp đôi), và mặt cắt gần là 0 khi file
		// không ghi: không đọc camera nào của định dạng này.
		const bool is3ds = IsSourceFormat(scene, "Discreet 3DS");
		for (unsigned int i = 0; i < scene.mNumCameras; i++) {
			const aiCamera& source = *scene.mCameras[i];
			const std::string name = source.mName.C_Str();
			if (is3ds) {
				result.Warn(std::format("camera '{}' is not read: the cameras of a 3DS file are not read", name));
				continue;
			}
			const std::optional<int> found = LookUpNode(nodes, name, result);
			if (!found) {
				result.Warn(std::format("camera '{}' is not on any node and is not read", name));
				continue;
			}
			const int index = *found;
			const std::optional<ImportedCamera> camera = ToCamera(source, isFbx, clipUnit);
			const std::optional<glm::quat> rotation = ToRotation(source);
			if (!camera || !rotation) {
				result.Warn(
					std::format("the camera of node '{}' has a view that can't be drawn and is not read", name)
				);
				continue;
			}

			const glm::vec3 position =
				glm::vec3(source.mPosition.x, source.mPosition.y, source.mPosition.z) * positionUnit;
			if (IsNoRotation(*rotation) && glm::length(position) < 1e-6f) {
				ImportedNode& node = result.Nodes[index];
				if (node.Camera) {
					result.Warn(std::format("node '{}' has more than one camera, only the first one is read", name));
				} else {
					node.Camera = camera;
				}
				continue;
			}
			ImportedNode child;
			child.Name = name;
			child.Parent = index;
			child.Position = position;
			child.Rotation = *rotation;
			child.Camera = camera;
			result.Nodes.push_back(std::move(child));
		}
	}
}
