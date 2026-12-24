#include <Model/Formats/AsciiNumber.hpp>
#include <Model/Formats/Ply/PlyError.hpp>
#include <Model/Formats/Ply/PlyReader.hpp>

#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>

namespace Model {
	namespace {
		constexpr size_t MaxIndex = std::numeric_limits<std::uint32_t>::max();

		bool IsSpace(char character) {
			return character == ' ' || character == '\t' || character == '\r' || character == '\n' || character == '\f'
				|| character == '\v';
		}

		std::string_view Trim(std::string_view text) {
			while (!text.empty() && IsSpace(text.front())) text.remove_prefix(1);
			while (!text.empty() && IsSpace(text.back())) text.remove_suffix(1);
			return text;
		}

		// Cắt từ đầu tiên khỏi text; rỗng khi hết.
		std::string_view NextWord(std::string_view& text) {
			text = Trim(text);
			size_t end = 0;
			while (end < text.size() && !IsSpace(text[end])) ++end;
			const std::string_view word = text.substr(0, end);
			text.remove_prefix(end);
			return word;
		}

		PlyType ToType(std::string_view name) {
			static constexpr std::pair<std::string_view, PlyType> Names[] = { { "char", PlyType::Int8 },
				{ "int8", PlyType::Int8 },
				{ "uchar", PlyType::Uint8 },
				{ "uint8", PlyType::Uint8 },
				{ "short", PlyType::Int16 },
				{ "int16", PlyType::Int16 },
				{ "ushort", PlyType::Uint16 },
				{ "uint16", PlyType::Uint16 },
				{ "int", PlyType::Int32 },
				{ "int32", PlyType::Int32 },
				{ "uint", PlyType::Uint32 },
				{ "uint32", PlyType::Uint32 },
				{ "float", PlyType::Float32 },
				{ "float32", PlyType::Float32 },
				{ "double", PlyType::Float64 },
				{ "float64", PlyType::Float64 } };
			for (const auto& [known, type] : Names) {
				if (name == known) return type;
			}
			throw PlyError(std::format("the type '{}' is not known", name.substr(0, 32)));
		}

		// Như ParseNumber, nhưng số mà chương trình khác ghi không làm cả file bị từ chối: ngoài khoảng của double thành
		// vô cực hay 0, và "1.#QNAN", "-1.#IND", "1.#INF" (cách MSVC cũ in NaN và vô cực).
		std::optional<double> ParsePlyNumber(std::string_view word) {
			if (const std::optional<double> value = ParseNumber(word)) return value;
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

		class Parser {
		public:
			Parser(std::string_view bytes, const PlyPropertyFilter& isWanted)
				: mText(bytes)
				, mIsWanted(isWanted) {}

			PlyDocument Read() {
				ReadHeader();
				for (PlyElement& element : mResult.Elements) ReadElement(element);
				const std::string_view rest = mText.substr(mPosition);
				const bool hasRest = mResult.Format == PlyFormat::Ascii ? !Trim(rest).empty() : !rest.empty();
				if (hasRest) Warn("there is data after the last element");
				return std::move(mResult);
			}

		private:
			void Warn(const std::string& message) {
				if (std::ranges::find(mResult.Warnings, message) == mResult.Warnings.end()) {
					mResult.Warnings.push_back(message);
				}
			}

			// Dòng kế của header, không kèm ký tự xuống dòng.
			std::string_view NextHeaderLine() {
				const size_t end = mText.find_first_of("\r\n", mPosition);
				if (end == std::string_view::npos) throw PlyError("the header has no 'end_header'");
				const std::string_view line = mText.substr(mPosition, end - mPosition);
				mPosition = end + 1;
				// Khi dòng kết thúc bằng CR, LF đứng sau "end_header" đã là dữ liệu.
				if (mText[end] == '\r' && !mIsCarriageReturnOnly && mPosition < mText.size()
					&& mText[mPosition] == '\n') {
					++mPosition;
				}
				return line;
			}

			void ReadHeader() {
				if (mText.starts_with("\xEF\xBB\xBF")) mPosition = 3; // UTF-8 BOM
				const size_t end = mText.find_first_of("\r\n", mPosition);
				if (end == std::string_view::npos || Trim(mText.substr(mPosition, end - mPosition)) != "ply") {
					throw PlyError("it is not a PLY file");
				}
				mIsCarriageReturnOnly = mText[end] == '\r' && (end + 1 >= mText.size() || mText[end + 1] != '\n');
				NextHeaderLine();

				bool hasFormat = false;
				while (true) {
					std::string_view rest = Trim(NextHeaderLine());
					const std::string_view whole = rest;
					const std::string_view keyword = NextWord(rest);
					if (keyword == "end_header") break;
					if (keyword.empty() || keyword == "obj_info") continue;
					if (keyword == "comment") {
						mResult.Comments.emplace_back(Trim(rest));
					} else if (keyword == "format") {
						ReadFormat(rest);
						hasFormat = true;
					} else if (keyword == "element") {
						ReadElementLine(rest);
					} else if (keyword == "property") {
						ReadPropertyLine(rest);
					} else {
						Warn(std::format("the header line '{}' is not known and is skipped", whole.substr(0, 64)));
					}
				}
				if (!hasFormat) throw PlyError("the header has no 'format'");
				for (const PlyElement& element : mResult.Elements) {
					if (element.Count > 0 && element.Properties.empty()) {
						throw PlyError("element '" + element.Name + "' has no properties");
					}
				}
			}

			void ReadFormat(std::string_view rest) {
				const std::string_view format = NextWord(rest);
				const std::string_view version = NextWord(rest);
				if (format == "ascii") mResult.Format = PlyFormat::Ascii;
				else if (format == "binary_little_endian") mResult.Format = PlyFormat::BinaryLittleEndian;
				else if (format == "binary_big_endian") mResult.Format = PlyFormat::BinaryBigEndian;
				else throw PlyError(std::format("the format '{}' is not known", format.substr(0, 32)));
				if (version != "1.0") throw PlyError("only version 1.0 of the format is read");
			}

			void ReadElementLine(std::string_view rest) {
				PlyElement element;
				element.Name = NextWord(rest);
				const std::string_view count = NextWord(rest);
				const auto [end, error] = std::from_chars(count.data(), count.data() + count.size(), element.Count);
				if (element.Name.empty() || error != std::errc() || end != count.data() + count.size()) {
					throw PlyError("an 'element' line of the header is wrong");
				}
				mResult.Elements.push_back(std::move(element));
			}

			void ReadPropertyLine(std::string_view rest) {
				if (mResult.Elements.empty()) throw PlyError("a property comes before the first element");
				PlyProperty property;
				std::string_view type = NextWord(rest);
				if (type == "list") {
					property.CountType = ToType(NextWord(rest));
					type = NextWord(rest);
				}
				property.Type = ToType(type);
				property.Name = NextWord(rest);
				if (property.Name.empty()) throw PlyError("a property has no name");
				mResult.Elements.back().Properties.push_back(std::move(property));
			}

			// Số byte ít nhất một phần tử chiếm trong file.
			size_t MinimumSize(const PlyElement& element) const {
				if (mResult.Format == PlyFormat::Ascii) return 2 * element.Properties.size(); // "0 "
				size_t size = 0;
				for (const PlyProperty& property : element.Properties) {
					size += PlyTypeSize(property.CountType.value_or(property.Type));
				}
				return size;
			}

			void ReadElement(PlyElement& element) {
				std::vector<bool> isKept;
				isKept.reserve(element.Properties.size());
				for (const PlyProperty& property : element.Properties) {
					isKept.push_back(!mIsWanted || mIsWanted(element.Name, property.Name));
				}
				if (element.Count == 0) {
					for (size_t p = 0; p < element.Properties.size(); ++p) {
						if (isKept[p] && element.Properties[p].CountType) element.Properties[p].Offsets.push_back(0);
					}
					return;
				}
				// So với phần còn lại của file trước khi cấp phát; file chữ có thể thiếu dấu xuống dòng cuối.
				if (element.Count > MaxIndex
					|| element.Count > (mText.size() - mPosition + 1) / std::max<size_t>(MinimumSize(element), 1)) {
					throw PlyError("the file is too short for element '" + element.Name + "'");
				}
				for (size_t p = 0; p < element.Properties.size(); ++p) {
					PlyProperty& property = element.Properties[p];
					if (!isKept[p]) continue;
					if (property.CountType) {
						property.Offsets.reserve(element.Count + 1);
						property.Offsets.push_back(0);
					} else {
						property.Values.reserve(element.Count);
					}
				}
				for (size_t i = 0; i < element.Count; ++i) {
					if (mResult.Format == PlyFormat::Ascii) ReadAsciiItem(element, isKept);
					else ReadBinaryItem(element, isKept);
				}
			}

			// Số mục của một list, đã kiểm là số nguyên không âm và danh sách không vượt giới hạn.
			static size_t ListLength(const PlyProperty& property, double count) {
				if (!(count >= 0.0 && count == std::floor(count))) {
					throw PlyError("list '" + property.Name + "' has a wrong count");
				}
				if (count > static_cast<double>(MaxIndex - property.Values.size())) {
					throw PlyError("list '" + property.Name + "' is too long");
				}
				return static_cast<size_t>(count);
			}

			// Mỗi phần tử một dòng; dòng trống được bỏ qua.
			std::string_view NextDataLine() {
				while (mPosition < mText.size()) {
					const size_t end = std::min(mText.find_first_of("\r\n", mPosition), mText.size());
					const std::string_view line = Trim(mText.substr(mPosition, end - mPosition));
					mPosition = std::min(end + 1, mText.size());
					if (!line.empty()) return line;
				}
				throw PlyError("the file ends before the last element");
			}

			static double ReadAsciiValue(std::string_view& line, PlyType type) {
				const std::string_view word = NextWord(line);
				if (word.empty()) throw PlyError("a line has too few values");
				const std::optional<double> value = ParsePlyNumber(word);
				if (!value) throw PlyError(std::format("'{}' is not a number", word.substr(0, 32)));
				// Cùng giá trị như đọc từ file nhị phân.
				return type == PlyType::Float32 ? static_cast<double>(NarrowToFloat(*value)) : *value;
			}

			static void SkipAsciiValue(std::string_view& line) {
				if (NextWord(line).empty()) throw PlyError("a line has too few values");
			}

			void ReadAsciiItem(PlyElement& element, const std::vector<bool>& isKept) {
				std::string_view line = NextDataLine();
				for (size_t p = 0; p < element.Properties.size(); ++p) {
					PlyProperty& property = element.Properties[p];
					if (!property.CountType) {
						if (isKept[p]) property.Values.push_back(ReadAsciiValue(line, property.Type));
						else SkipAsciiValue(line);
						continue;
					}
					const size_t length = ListLength(property, ReadAsciiValue(line, *property.CountType));
					if (!isKept[p]) {
						for (size_t i = 0; i < length; ++i) SkipAsciiValue(line);
						continue;
					}
					for (size_t i = 0; i < length; ++i) {
						property.Values.push_back(ReadAsciiValue(line, property.Type));
					}
					property.Offsets.push_back(static_cast<std::uint32_t>(property.Values.size()));
				}
				if (!Trim(line).empty()) Warn("values at the end of a line are skipped");
			}

			template <class T> T Take() {
				if (mText.size() - mPosition < sizeof(T)) throw PlyError("the file ends before the last element");
				std::array<char, sizeof(T)> raw{};
				std::memcpy(raw.data(), mText.data() + mPosition, sizeof(T));
				mPosition += sizeof(T);
				if ((mResult.Format == PlyFormat::BinaryBigEndian) != (std::endian::native == std::endian::big)) {
					std::ranges::reverse(raw);
				}
				return std::bit_cast<T>(raw);
			}

			double ReadBinaryValue(PlyType type) {
				switch (type) {
				case PlyType::Int8:    return Take<std::int8_t>();
				case PlyType::Uint8:   return Take<std::uint8_t>();
				case PlyType::Int16:   return Take<std::int16_t>();
				case PlyType::Uint16:  return Take<std::uint16_t>();
				case PlyType::Int32:   return Take<std::int32_t>();
				case PlyType::Uint32:  return Take<std::uint32_t>();
				case PlyType::Float32: return Take<float>();
				case PlyType::Float64: return Take<double>();
				}
				throw PlyError("a property has no type");
			}

			void Skip(size_t size) {
				if (mText.size() - mPosition < size) throw PlyError("the file ends before the last element");
				mPosition += size;
			}

			void ReadBinaryItem(PlyElement& element, const std::vector<bool>& isKept) {
				for (size_t p = 0; p < element.Properties.size(); ++p) {
					PlyProperty& property = element.Properties[p];
					if (!property.CountType) {
						if (isKept[p]) property.Values.push_back(ReadBinaryValue(property.Type));
						else Skip(PlyTypeSize(property.Type));
						continue;
					}
					const size_t length = ListLength(property, ReadBinaryValue(*property.CountType));
					if (length > (mText.size() - mPosition) / PlyTypeSize(property.Type)) {
						throw PlyError("list '" + property.Name + "' is longer than the file");
					}
					if (!isKept[p]) {
						Skip(length * PlyTypeSize(property.Type));
						continue;
					}
					for (size_t i = 0; i < length; ++i) {
						property.Values.push_back(ReadBinaryValue(property.Type));
					}
					property.Offsets.push_back(static_cast<std::uint32_t>(property.Values.size()));
				}
			}

			std::string_view mText;
			const PlyPropertyFilter& mIsWanted;
			size_t mPosition = 0;
			bool mIsCarriageReturnOnly = false;
			PlyDocument mResult;
		};
	}

	PlyDocument PlyReader::Read(std::span<const std::byte> bytes, const PlyPropertyFilter& isWanted) {
		return Parser({ reinterpret_cast<const char*>(bytes.data()), bytes.size() }, isWanted).Read();
	}
}
