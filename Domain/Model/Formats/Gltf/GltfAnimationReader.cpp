#include <Model/Formats/Gltf/GltfAccessorReader.hpp>
#include <Model/Formats/Gltf/GltfAnimationReader.hpp>
#include <Model/Formats/Gltf/GltfError.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace Model {
	namespace {
		void CheckTimes(const std::vector<float>& times, int accessor) {
			// Viết ngược phép so để NaN cũng bị từ chối.
			bool valid = times.front() >= 0.0f && std::isfinite(times.back());
			for (size_t i = 1; valid && i < times.size(); ++i) valid = times[i] > times[i - 1];
			if (!valid) {
				throw GltfError(
					std::format("accessors[{}]: the times of its keys are not increasing from 0", accessor)
				);
			}
		}

		// Quaternion dài 0 không phải là một phép xoay: thành phép xoay đơn vị.
		glm::vec4 NormalizeRotation(const glm::vec4& rotation) {
			const float length = glm::length(rotation);
			return length > 0.0f && std::isfinite(length) ? rotation / length : glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
		}

		// Mỗi key của CUBICSPLINE là ba giá trị liền nhau: tiếp tuyến vào, giá trị, tiếp tuyến ra (đặc tả, phụ lục C.5).
		void SampleCubicSpline(
			const std::vector<float>& times, const std::vector<glm::vec4>& values, ImportedAnimationChannel& result
		) {
			// 120 mẫu mỗi giây dày hơn tốc độ khung hình; đoạn dài thì 32 mẫu đã lệch chưa tới 0,1% độ lớn của chuyển động.
			constexpr float SamplesPerSecond = 120.0f, MaxSamplesPerSegment = 32.0f;
			for (size_t key = 0; key + 1 < times.size(); ++key) {
				const float duration = times[key + 1] - times[key];
				const int count =
					static_cast<int>(std::clamp(std::ceil(duration * SamplesPerSecond), 1.0f, MaxSamplesPerSegment));
				const glm::vec4 start = values[3 * key + 1], outTangent = duration * values[3 * key + 2];
				const glm::vec4 inTangent = duration * values[3 * key + 3], end = values[3 * key + 4];
				for (int i = 0; i < count; ++i) {
					const float t = static_cast<float>(i) / static_cast<float>(count), t2 = t * t, t3 = t2 * t;
					result.Times.push_back(times[key] + t * duration);
					result.Values.push_back(
						(2.0f * t3 - 3.0f * t2 + 1.0f) * start + (t3 - 2.0f * t2 + t) * outTangent
						+ (3.0f * t2 - 2.0f * t3) * end + (t3 - t2) * inTangent
					);
				}
			}
			result.Times.push_back(times.back());
			result.Values.push_back(values[values.size() - 2]);
		}
	}

	ImportedAnimationChannel GltfAnimationReader::Read(
		const GltfDocument& document, const GltfAnimationSampler& sampler, AnimatedProperty property
	) {
		const GltfAccessorReader accessors(document);
		std::vector<float> times = accessors.ReadFloats(sampler.Input, GltfAccessorType::Scalar);
		CheckTimes(times, sampler.Input);

		const bool isRotation = property == AnimatedProperty::Rotation;
		const std::vector<float> numbers =
			accessors.ReadFloats(sampler.Output, isRotation ? GltfAccessorType::Vec4 : GltfAccessorType::Vec3);
		const size_t width = isRotation ? 4 : 3;
		std::vector<glm::vec4> values(numbers.size() / width, glm::vec4(0.0f));
		for (size_t i = 0; i < numbers.size(); ++i) {
			values[i / width][static_cast<glm::length_t>(i % width)] = numbers[i];
		}
		const bool isCubic = sampler.Interpolation == GltfInterpolation::CubicSpline;
		const size_t needed = isCubic ? times.size() * 3 : times.size();
		if (values.size() != needed) {
			throw GltfError(
				std::format("accessors[{}]: it has {} values, {} are needed", sampler.Output, values.size(), needed)
			);
		}

		ImportedAnimationChannel result;
		result.Property = property;
		result.Interpolation = sampler.Interpolation == GltfInterpolation::Step
			? AnimationInterpolation::Step
			: AnimationInterpolation::Linear;
		if (isCubic) {
			SampleCubicSpline(times, values, result);
		} else {
			result.Times = std::move(times);
			result.Values = std::move(values);
		}
		for (glm::vec4& value : result.Values) {
			for (glm::length_t i = 0; i < 4; ++i) {
				if (!std::isfinite(value[i])) {
					throw GltfError(std::format("accessors[{}]: it has values that are not finite", sampler.Output));
				}
			}
			if (isRotation) value = NormalizeRotation(value);
		}
		return result;
	}
}
