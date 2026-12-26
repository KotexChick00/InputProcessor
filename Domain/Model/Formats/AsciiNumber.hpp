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
		if (token.starts_with("+-")) return std::nullopt; // bỏ "+" thì from_chars đọc được, nhưng hai dấu không phải số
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

	// Như ParseNumber, nhưng số mà chương trình khác ghi không làm cả file bị từ chối: ngoài khoảng của double thành
	// vô cực hay 0, và "1.#QNAN", "-1.#IND", "1.#INF" (cách MSVC cũ in NaN và vô cực).
	inline std::optional<double> ParseLenientNumber(std::string_view word) {
		if (const std::optional<double> value = ParseNumber(word)) return value;
		if (word.starts_with("+-")) return std::nullopt;
		const std::string_view digits = word.starts_with('+') ? word.substr(1) : word;
		const bool isNegative = digits.starts_with('-');
		const std::string_view magnitude = digits.substr(isNegative ? 1 : 0);
		const double infinity = std::numeric_limits<double>::infinity();
		if (magnitude.starts_with("1.#")) {
			std::string_view kind = magnitude.substr(3);
			while (kind.ends_with('0')) kind.remove_suffix(1);
			if (kind == "INF") return isNegative ? -infinity : infinity;
			if (kind == "IND" || kind == "QNAN" || kind == "SNAN") return std::numeric_limits<double>::quiet_NaN();
			return std::nullopt;
		}
		double value = 0.0;
		const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
		if (error != std::errc::result_out_of_range || end != digits.data() + digits.size()) return std::nullopt;
		const size_t exponent = magnitude.find_first_of("eE");
		const bool isTiny = exponent != std::string_view::npos
			? magnitude.substr(exponent + 1).starts_with('-')
			: magnitude.starts_with("0.");
		if (isTiny) return 0.0;
		return isNegative ? -infinity : infinity;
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
