#include <Model/Formats/Gltf/GltfError.hpp>
#include <Model/Formats/Gltf/GltfUri.hpp>

#include <cstdint>
#include <system_error>

namespace Model {
	namespace {
		int HexDigit(char character) {
			if (character >= '0' && character <= '9') return character - '0';
			if (character >= 'a' && character <= 'f') return character - 'a' + 10;
			if (character >= 'A' && character <= 'F') return character - 'A' + 10;
			return -1;
		}

		int Base64Digit(char character) {
			if (character >= 'A' && character <= 'Z') return character - 'A';
			if (character >= 'a' && character <= 'z') return character - 'a' + 26;
			if (character >= '0' && character <= '9') return character - '0' + 52;
			if (character == '+') return 62;
			if (character == '/') return 63;
			return -1;
		}

		// Dấu % không đứng trước hai chữ số hex được giữ nguyên: có file ghi thẳng "100%.png".
		std::string DecodePercent(std::string_view text) {
			std::string result;
			result.reserve(text.size());
			for (size_t i = 0; i < text.size(); ++i) {
				if (text[i] == '%' && text.size() - i > 2) {
					const int high = HexDigit(text[i + 1]), low = HexDigit(text[i + 2]);
					if (high >= 0 && low >= 0) {
						result += static_cast<char>(high * 16 + low);
						i += 2;
						continue;
					}
				}
				result += text[i];
			}
			return result;
		}
	}

	bool GltfUri::IsDataUri(std::string_view uri) {
		return uri.starts_with("data:");
	}

	std::vector<unsigned char> GltfUri::DecodeData(std::string_view uri) {
		constexpr std::string_view Marker = ";base64,";
		const size_t marker = uri.find(Marker);
		if (!IsDataUri(uri) || marker == std::string_view::npos) throw GltfError("a data URI is not base64");
		std::string_view text = uri.substr(marker + Marker.size());
		for (int padding = 0; padding < 2 && text.ends_with('='); ++padding) text.remove_suffix(1);
		if (text.size() % 4 == 1) throw GltfError("the base64 data of a data URI is cut short");

		std::vector<unsigned char> result;
		result.reserve(text.size() / 4 * 3 + 2);
		uint32_t bits = 0;
		int bitCount = 0;
		for (const char character : text) {
			const int digit = Base64Digit(character);
			if (digit < 0) throw GltfError("a data URI has a character that is not base64");
			bits = (bits << 6) | static_cast<uint32_t>(digit);
			bitCount += 6;
			if (bitCount >= 8) {
				bitCount -= 8;
				result.push_back(static_cast<unsigned char>(bits >> bitCount));
			}
		}
		return result;
	}

	std::optional<std::filesystem::path> GltfUri::ToRelativePath(std::string_view uri) {
		// Kiểm trên chuỗi đã giải mã, để "%5C%5Chost" không lọt qua.
		std::string text = DecodePercent(uri);
		for (char& character : text) {
			if (character == '\\') character = '/';
			// Dấu ":" có trong scheme ("http:"), ổ đĩa ("C:") và luồng phụ của NTFS ("a.png:x").
			if (character == ':' || static_cast<unsigned char>(character) < 0x20) return std::nullopt;
		}
		if (text.empty() || text.front() == '/') return std::nullopt;
		try {
			return std::filesystem::path(std::u8string(text.begin(), text.end()));
		}
		catch (const std::system_error&) {
			return std::nullopt; // không phải UTF-8
		}
	}

	std::string GltfUri::Encode(std::string_view utf8Path) {
		constexpr std::string_view Unreserved = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~/";
		constexpr std::string_view Hex = "0123456789ABCDEF";
		std::string result;
		result.reserve(utf8Path.size());
		for (const char character : utf8Path) {
			if (Unreserved.find(character) != std::string_view::npos) {
				result += character;
				continue;
			}
			const auto byte = static_cast<unsigned char>(character);
			result += { '%', Hex[byte >> 4], Hex[byte & 15] };
		}
		return result;
	}
}
