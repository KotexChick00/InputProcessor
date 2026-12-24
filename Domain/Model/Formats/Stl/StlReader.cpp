#include <Model/Formats/Stl/StlError.hpp>
#include <Model/Formats/Stl/StlReader.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>

namespace Model {
	namespace {
		constexpr size_t HeaderSize = 80;
		constexpr size_t FirstTriangle = HeaderSize + sizeof(std::uint32_t);
		constexpr size_t TriangleSize = 50; // normal, 3 đỉnh (12 float) và 2 byte thuộc tính

		bool IsSpace(char character) {
			return character == ' ' || character == '\t' || character == '\r' || character == '\n' || character == '\f'
				|| character == '\v';
		}

		bool IsKeyword(std::string_view token, std::string_view keyword) {
			return std::ranges::equal(token, keyword, [](char first, char second) {
				return (first >= 'A' && first <= 'Z' ? static_cast<char>(first - 'A' + 'a') : first) == second;
			});
		}

		// Lấy từng từ của file ASCII.
		class Tokens {
		public:
			explicit Tokens(std::string_view text)
				: mText(text) {
				if (mText.starts_with("\xEF\xBB\xBF")) mText.remove_prefix(3); // UTF-8 BOM
			}

			// Rỗng khi hết file.
			std::string_view Next() {
				while (mPosition < mText.size() && IsSpace(mText[mPosition])) ++mPosition;
				const size_t start = mPosition;
				while (mPosition < mText.size() && !IsSpace(mText[mPosition])) ++mPosition;
				return mText.substr(start, mPosition - start);
			}

			// Phần còn lại của dòng đang đọc, bỏ khoảng trắng hai đầu.
			std::string_view RestOfLine() {
				const size_t end = std::min(mText.find_first_of("\r\n", mPosition), mText.size());
				std::string_view rest = mText.substr(mPosition, end - mPosition);
				mPosition = end;
				while (!rest.empty() && IsSpace(rest.front())) rest.remove_prefix(1);
				while (!rest.empty() && IsSpace(rest.back())) rest.remove_suffix(1);
				return rest;
			}

		private:
			std::string_view mText;
			size_t mPosition = 0;
		};

		// Bắt đầu bằng "solid" và có một dòng sau mở đầu bằng "facet" hoặc "endsolid": header của file binary cũng được
		// bắt đầu bằng "solid".
		bool IsAscii(std::string_view text) {
			Tokens tokens(text);
			if (!IsKeyword(tokens.Next(), "solid")) return false;
			for (size_t line = text.find_first_of("\r\n"); line != std::string_view::npos;
				line = text.find_first_of("\r\n", line + 1)) {
				const std::string_view first = Tokens(text.substr(line + 1, 64)).Next();
				if (IsKeyword(first, "facet") || IsKeyword(first, "endsolid")) return true;
			}
			return false;
		}

		void Expect(Tokens& tokens, std::string_view keyword) {
			const std::string_view token = tokens.Next();
			if (!IsKeyword(token, keyword)) {
				throw StlError(
					token.empty() ? std::format("the file ends where '{}' is expected", keyword)
								  : std::format("'{}' is expected, not '{}'", keyword, token.substr(0, 32))
				);
			}
		}

		// Đọc qua double: số ngoài khoảng của float thành 0 hoặc vô cực, không làm hỏng cả file. Dấu phẩy thập phân được
		// nhận như trước đây qua Assimp.
		float ReadNumber(Tokens& tokens) {
			const std::string_view token = tokens.Next();
			std::string_view digits = token.starts_with('+') ? token.substr(1) : token;
			std::string withPoint;
			if (digits.find(',') != std::string_view::npos) {
				withPoint = digits;
				std::ranges::replace(withPoint, ',', '.');
				digits = withPoint;
			}
			double value = 0.0;
			const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
			if (error != std::errc() || end != digits.data() + digits.size()) {
				throw StlError(std::format("'{}' is not a number", token.substr(0, 32)));
			}
			if (std::abs(value) > std::numeric_limits<float>::max()) {
				const float infinity = std::numeric_limits<float>::infinity();
				return value > 0.0 ? infinity : -infinity;
			}
			return static_cast<float>(value);
		}

		glm::vec3 ReadVector(Tokens& tokens) {
			const float x = ReadNumber(tokens);
			const float y = ReadNumber(tokens);
			const float z = ReadNumber(tokens);
			return { x, y, z };
		}

		// Đọc phần sau từ "facet".
		StlTriangle ReadFacet(Tokens& tokens) {
			StlTriangle triangle;
			std::string_view token = tokens.Next();
			if (IsKeyword(token, "normal")) { // có chương trình không ghi normal
				triangle.Normal = ReadVector(tokens);
				token = tokens.Next();
			}
			if (!IsKeyword(token, "outer")) throw StlError("'outer loop' is expected after 'facet'");
			Expect(tokens, "loop");
			for (glm::vec3& vertex : triangle.Vertices) {
				Expect(tokens, "vertex");
				vertex = ReadVector(tokens);
			}
			Expect(tokens, "endloop");
			Expect(tokens, "endfacet");
			return triangle;
		}

		bool IsFacetPart(std::string_view token) {
			for (const std::string_view keyword : { "normal", "outer", "loop", "vertex", "endloop", "endfacet" }) {
				if (IsKeyword(token, keyword)) return true;
			}
			return false;
		}

		StlDocument ReadAscii(std::string_view text) {
			StlDocument document;
			Tokens tokens(text);
			std::string_view token = tokens.Next();
			bool hasUnknownLines = false;
			while (IsKeyword(token, "solid")) {
				StlSolid& solid = document.Solids.emplace_back();
				solid.Name = tokens.RestOfLine();
				for (token = tokens.Next(); !token.empty(); token = tokens.Next()) {
					if (IsKeyword(token, "facet")) {
						solid.Triangles.push_back(ReadFacet(tokens));
						continue;
					}
					if (IsKeyword(token, "endsolid") || IsKeyword(token, "solid")) break;
					if (IsFacetPart(token)) {
						throw StlError(std::format("'facet' or 'endsolid' is expected, not '{}'", token));
					}
					tokens.RestOfLine(); // color, chú thích... mà chương trình khác chèn vào
					hasUnknownLines = true;
				}
				if (token.empty()) {
					document.Warnings.push_back("'endsolid' is missing at the end of the file");
					break;
				}
				if (IsKeyword(token, "solid")) {
					document.Warnings.emplace_back("'endsolid' is missing before the next solid");
					continue;
				}
				tokens.RestOfLine();
				token = tokens.Next();
			}
			if (hasUnknownLines) {
				document.Warnings.emplace_back("lines between the facets that are not STL are ignored");
			}
			if (!token.empty() && !IsKeyword(token, "solid")) {
				document.Warnings.push_back("the text after the last solid is ignored");
			}
			return document;
		}

		std::uint32_t ReadUint32(std::span<const std::byte> bytes, size_t offset) {
			std::uint32_t value = 0;
			for (size_t i = 0; i < sizeof(value); ++i) {
				value |= static_cast<std::uint32_t>(bytes[offset + i]) << (8 * i);
			}
			return value;
		}

		glm::vec3 ReadBinaryVector(std::span<const std::byte> bytes, size_t offset) {
			glm::vec3 result;
			for (int i = 0; i < 3; ++i) {
				const std::uint32_t bits = ReadUint32(bytes, offset + 4 * static_cast<size_t>(i));
				std::memcpy(&result[i], &bits, sizeof(bits));
			}
			return result;
		}

		// count đã được so với cỡ file.
		StlDocument ReadBinary(std::span<const std::byte> bytes, std::uint32_t count) {
			if (count > std::numeric_limits<std::uint32_t>::max() / 3) throw StlError("it has too many triangles");

			StlDocument document;
			document.IsBinary = true;
			document.Header.assign(reinterpret_cast<const char*>(bytes.data()), HeaderSize);
			StlSolid& solid = document.Solids.emplace_back();
			solid.Triangles.resize(count);
			size_t offset = FirstTriangle;
			for (StlTriangle& triangle : solid.Triangles) {
				triangle.Normal = ReadBinaryVector(bytes, offset);
				for (size_t i = 0; i < 3; ++i) {
					triangle.Vertices[i] = ReadBinaryVector(bytes, offset + 12 * (i + 1));
				}
				triangle.Attribute = static_cast<std::uint16_t>(
					static_cast<unsigned int>(bytes[offset + 48]) | static_cast<unsigned int>(bytes[offset + 49]) << 8
				);
				offset += TriangleSize;
			}
			return document;
		}

		StlDocument ReadEither(std::span<const std::byte> bytes) {
			const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
			std::uint32_t count = 0;
			std::uint64_t binarySize = 0; // 0: file quá ngắn để là binary
			if (bytes.size() >= FirstTriangle) {
				count = ReadUint32(bytes, HeaderSize);
				binarySize = FirstTriangle + static_cast<std::uint64_t>(count) * TriangleSize;
			}

			if (binarySize == bytes.size()) return ReadBinary(bytes, count);
			if (IsAscii(text)) return ReadAscii(text);
			if (binarySize != 0 && binarySize < bytes.size() && count > 0) {
				StlDocument document = ReadBinary(bytes, count);
				document.Warnings.push_back(
					std::format("the file has {} bytes after its last triangle", bytes.size() - binarySize)
				);
				return document;
			}
			throw StlError("it is neither an ASCII nor a binary STL file, or it is cut off");
		}
	}

	StlDocument StlReader::Read(std::span<const std::byte> bytes) {
		StlDocument document = ReadEither(bytes);
		if (std::ranges::all_of(document.Solids, [](const StlSolid& solid) { return solid.Triangles.empty(); })) {
			throw StlError("it has no triangles");
		}
		return document;
	}
}
