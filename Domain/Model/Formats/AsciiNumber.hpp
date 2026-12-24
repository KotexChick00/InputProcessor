#pragma once
#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace Model {
	// Một số trong file chữ, không phụ thuộc locale. Nhận dấu "+" và dấu phẩy thập phân. Rỗng khi không phải số, hoặc
	// ngoài khoảng của double.
	inline std::optional<double> ParseNumber(std::string_view token) {
		std::string_view digits = token.starts_with('+') ? token.substr(1) : token;
		std::string withPoint;
		if (digits.find(',') != std::string_view::npos) {
			withPoint = digits;
			std::ranges::replace(withPoint, ',', '.');
			digits = withPoint;
		}
		double value = 0.0;
		const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
		if (error != std::errc() || end != digits.data() + digits.size()) return std::nullopt;
		return value;
	}

	// Số ngoài khoảng của float thành vô cực (quá nhỏ thì thành 0), không phải hành vi không xác định.
	inline float NarrowToFloat(double value) {
		if (std::abs(value) > std::numeric_limits<float>::max()) {
			const float infinity = std::numeric_limits<float>::infinity();
			return value > 0.0 ? infinity : -infinity;
		}
		return static_cast<float>(value);
	}
}
