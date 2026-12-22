#include <Model/AnimationTrackReader.hpp>
#include <Systems/Animation/AnimationTrack.hpp>
#include <Systems/Animation/Property/IAnimatableProperty.hpp>

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace Model {
	namespace {
		using CoreEngine::AnimationTrack;
		using CoreEngine::KeyInterpolationSpec;

		// Giây. Bước nhảy giữa hai key Linear dài chừng này; hai key phải cách nhau hơn 0,0001 s để AnimationTrack::AddKey không
		// gộp chúng khi mở lại file.
		constexpr float JumpDuration = 0.0005f;
		constexpr float MinKeySpacing = 0.0002f;

		// Số khoảng Linear thay cho đoạn từ key tới key sau nó.
		template <typename T>
		int CountSamples(const AnimationTrack<T>& track, size_t key, bool isEuler) {
			constexpr float SamplesPerEase = 64.0f; // lệch dưới 0,04% độ lớn của chuyển động
			constexpr float MaxAngle = glm::pi<float>() / 32.0f; // quaternion chỉ biết đường ngắn nhất
			constexpr float MaxSamples = 4096.0f;
			// NOLINTNEXTLINE(misc-const-correctness): bản dùng cho glm::quat không đổi nó
			float count = track.GetKeyInterpolation(key) == KeyInterpolationSpec::Linear ? 1.0f : SamplesPerEase;
			if constexpr (std::is_same_v<T, glm::vec3>) {
				if (isEuler) {
					const glm::vec3 turn = glm::abs(track.GetKey(key + 1).Value - track.GetKey(key).Value);
					count = std::max(count, std::ceil(std::max({ turn.x, turn.y, turn.z }) / MaxAngle));
				}
			}
			const float duration = track.GetKeyTime(key + 1) - track.GetKeyTime(key);
			return static_cast<int>(
				std::clamp(std::min(count, std::floor(duration / MinKeySpacing)), 1.0f, MaxSamples)
			);
		}

		template <typename T, typename TConvert>
		ImportedAnimationChannel ReadKeys(
			const AnimationTrack<T>& track, float length, bool isEuler, TConvert convert
		) {
			const size_t keyCount = track.GetKeyCount();
			const KeyInterpolationSpec first = track.GetKeyInterpolation(0);
			bool isUniform = true; // key cuối không bắt đầu đoạn nào nên kiểu của nó không quan trọng
			for (size_t i = 1; i + 1 < keyCount; ++i) isUniform = isUniform && track.GetKeyInterpolation(i) == first;
			const bool isStep = isUniform && first == KeyInterpolationSpec::Step;
			const bool isLinear = isUniform && first == KeyInterpolationSpec::Linear && !isEuler;

			ImportedAnimationChannel result;
			result.Interpolation = isStep ? AnimationInterpolation::Step : AnimationInterpolation::Linear;
			for (size_t i = 0; i < keyCount; ++i) {
				const float start = track.GetKeyTime(i);
				result.Times.push_back(start);
				if (isStep || isLinear || i + 1 == keyCount) continue;
				const float end = track.GetKeyTime(i + 1), duration = end - start;
				if (track.GetKeyInterpolation(i) == KeyInterpolationSpec::Step) {
					if (duration > 2.0f * JumpDuration) result.Times.push_back(end - JumpDuration);
					continue;
				}
				const int count = CountSamples(track, i, isEuler);
				for (int k = 1; k < count; ++k)
					result.Times.push_back(start + duration * static_cast<float>(k) / static_cast<float>(count));
			}
			if (length > 0.0f) {
				while (!result.Times.empty() && result.Times.back() > length - MinKeySpacing) result.Times.pop_back();
				result.Times.push_back(length);
			}
			result.Values.reserve(result.Times.size());
			for (const float time : result.Times) result.Values.push_back(convert(track.Evaluate(time)));
			return result;
		}

		glm::vec4 ToVector(const glm::quat& rotation) {
			return { rotation.x, rotation.y, rotation.z, rotation.w };
		}
	}

	std::optional<ImportedAnimationChannel> AnimationTrackReader::Read(
		const CoreEngine::IAnimationTrack& track, float length
	) {
		const std::string& property = track.GetProperty()->GetName();
		std::optional<ImportedAnimationChannel> result;
		if (property == "Transform.Rotation") {
			result = ReadKeys(static_cast<const AnimationTrack<glm::quat>&>(track), length, false, ToVector);
			result->Property = AnimatedProperty::Rotation;
			return result;
		}
		const bool isEuler = property == "Transform.RotationEuler";
		if (!isEuler && property != "Transform.Position" && property != "Transform.Scale") return std::nullopt;
		result = ReadKeys(
			static_cast<const AnimationTrack<glm::vec3>&>(track), length, isEuler, [&](const glm::vec3& value) {
				return isEuler ? ToVector(glm::quat(value)) : glm::vec4(value, 0.0f);
			}
		);
		if (isEuler) result->Property = AnimatedProperty::Rotation;
		else result->Property = property == "Transform.Scale" ? AnimatedProperty::Scale : AnimatedProperty::Position;
		return result;
	}
}
