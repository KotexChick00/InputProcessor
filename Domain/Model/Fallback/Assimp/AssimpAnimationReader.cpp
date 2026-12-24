#include "AssimpAnimationReader.hpp"
#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Model {
	namespace {
		constexpr double DefaultTicksPerSecond = 25.0; // khi file không nêu (mTicksPerSecond = 0)

		struct Key {
			float Time = 0.0f; // giây
			glm::vec4 Value{ 0.0f };
		};

		glm::vec4 ToValue(const aiVector3D& value) {
			return { value.x, value.y, value.z, 0.0f };
		}

		// Quaternion dài 0 không phải là một phép xoay: thành phép xoay đơn vị.
		glm::vec4 ToValue(const aiQuaternion& value) {
			const glm::vec4 rotation(value.x, value.y, value.z, value.w);
			const float length = glm::length(rotation);
			return length > 0.0f && std::isfinite(length) ? rotation / length : glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
		}

		bool IsFinite(const aiVector3D& value) {
			return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
		}

		bool IsFinite(const aiQuaternion& value) {
			return std::isfinite(value.w) && std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
		}

		// Thêm channel của một thuộc tính vào clip; không có key thì không thêm, thuộc tính đã có channel thì giữ cái đầu.
		// false: có thời gian hoặc giá trị không hữu hạn.
		template <typename TKey>
		bool AddChannel(
			const TKey* source,
			unsigned int count,
			double ticksPerSecond,
			int node,
			AnimatedProperty property,
			ImportedAnimation& clip,
			ImportedScene& result
		) {
			if (count == 0) return true;

			std::vector<Key> keys;
			keys.reserve(count);
			bool isStep = true;
			for (unsigned int i = 0; i < count; i++) {
				const float time = static_cast<float>(source[i].mTime / ticksPerSecond);
				if (!std::isfinite(time) || !IsFinite(source[i].mValue)) return false;
				keys.push_back({ time, ToValue(source[i].mValue) });
				isStep = isStep && source[i].mInterpolation == aiAnimInterpolation_Step;
			}
			// stable_sort: hai key cùng thời gian giữ thứ tự của file, để key sau được giữ.
			std::stable_sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) { return a.Time < b.Time; });

			const auto isSame = [&](const ImportedAnimationChannel& channel) {
				return channel.Node == node && channel.Property == property;
			};
			if (std::any_of(clip.Channels.begin(), clip.Channels.end(), isSame)) {
				result.Warn(
					std::format(
						"animation '{}' moves node '{}' twice, only the first one is read",
						clip.Name,
						result.Nodes[node].Name
					)
				);
				return true;
			}

			ImportedAnimationChannel channel;
			channel.Node = node;
			channel.Property = property;
			channel.Interpolation = isStep ? AnimationInterpolation::Step : AnimationInterpolation::Linear;
			for (const Key& key : keys) {
				// Thời gian âm không có: key cuối cùng trước 0 đặt tại 0, các key trước nó mất theo (cùng thời gian).
				const float time = std::max(key.Time, 0.0f);
				if (!channel.Times.empty() && channel.Times.back() == time) {
					channel.Values.back() = key.Value;
					continue;
				}
				channel.Times.push_back(time);
				channel.Values.push_back(key.Value);
			}
			clip.Channels.push_back(std::move(channel));
			return true;
		}

		// nullopt khi clip có giá trị không dùng được.
		std::optional<ImportedAnimation> ReadClip(
			const aiAnimation& source, std::string name, const NodeIndices& nodes, ImportedScene& result
		) {
			ImportedAnimation clip;
			clip.Name = std::move(name);
			const double ticks = source.mTicksPerSecond > 0.0 ? source.mTicksPerSecond : DefaultTicksPerSecond;
			for (unsigned int i = 0; i < source.mNumChannels; i++) {
				const aiNodeAnim& channel = *source.mChannels[i];
				const std::string target = channel.mNodeName.C_Str();
				const std::optional<int> node = LookUpNode(nodes, target, result);
				if (!node) {
					result.Warn(
						std::format("animation '{}' moves a node that is not in the scene: '{}'", clip.Name, target)
					);
					continue;
				}
				const bool isRead =
					AddChannel(
						channel.mPositionKeys,
						channel.mNumPositionKeys,
						ticks,
						*node,
						AnimatedProperty::Position,
						clip,
						result
					)
					&& AddChannel(
						channel.mRotationKeys,
						channel.mNumRotationKeys,
						ticks,
						*node,
						AnimatedProperty::Rotation,
						clip,
						result
					)
					&& AddChannel(
						channel.mScalingKeys,
						channel.mNumScalingKeys,
						ticks,
						*node,
						AnimatedProperty::Scale,
						clip,
						result
					);
				if (!isRead) return std::nullopt;
			}
			return clip;
		}
	}

	void AssimpAnimationReader::Read(const aiScene& scene, const NodeIndices& nodes, ImportedScene& result) {
		for (unsigned int i = 0; i < scene.mNumAnimations; i++) {
			const aiAnimation& source = *scene.mAnimations[i];
			std::string name = source.mName.C_Str();
			if (name.empty()) name = std::format("animations[{}]", i);
			if (source.mNumMorphMeshChannels > 0)
				result.Warn(std::format("animation '{}' moves morph targets, which are not read", name));

			std::optional<ImportedAnimation> clip = ReadClip(source, name, nodes, result);
			if (!clip) {
				result.Warn(std::format("animation '{}' has values that are not finite and is not read", name));
			} else if (!clip->Channels.empty()) {
				result.Animations.push_back(std::move(*clip));
			}
		}
	}
}
