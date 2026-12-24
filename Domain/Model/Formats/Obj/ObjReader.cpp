#include <Model/Formats/AsciiNumber.hpp>
#include <Model/Formats/Obj/ObjError.hpp>
#include <Model/Formats/Obj/ObjReader.hpp>
#include <Model/Formats/Obj/ObjText.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <unordered_map>

namespace Model {
	namespace {
		// Giới hạn số phần tử, theo kiểu của chỉ số trong ObjCorner và ObjFace.
		constexpr size_t MaxPositions = std::numeric_limits<std::uint32_t>::max();
		constexpr size_t MaxAttributes = std::numeric_limits<std::int32_t>::max(); // vt và vn

		// Danh sách tên của o, g hay usemtl.
		class Names {
		public:
			explicit Names(std::vector<std::string>& list)
				: mList(list) {}

			// 0 khi tên rỗng.
			std::uint32_t IndexOf(std::string_view name) {
				if (name.empty()) return 0;
				const auto [at, isNew] =
					mIndices.try_emplace(std::string(name), static_cast<std::uint32_t>(mList.size()));
				if (isNew) mList.emplace_back(name);
				return at->second;
			}

		private:
			std::vector<std::string>& mList;
			std::unordered_map<std::string, std::uint32_t> mIndices;
		};

		class Parser {
		public:
			ObjDocument Read(std::span<const std::byte> bytes) {
				// Byte NUL ở cuối file (bộ đệm ghi thừa) không đáng gì.
				while (!bytes.empty() && bytes.back() == std::byte{ 0 }) bytes = bytes.first(bytes.size() - 1);
				if (std::ranges::find(bytes, std::byte{ 0 }) != bytes.end()) {
					throw ObjError("it is not a text file");
				}
				ObjLines lines(bytes);
				std::string_view line;
				while (lines.Next(line)) ReadLine(line);

				if (!mHasPosition) throw ObjError("it has no vertex");
				if (mHighestPosition > mResult.Positions.size()) ThrowMissingPosition();
				if (mHighestCoordinate > mResult.Coordinates.size() || mHighestNormal > mResult.Normals.size()) {
					DropMissingAttributes();
				}
				if (mHasMissingAttribute) {
					Warn("texture coordinates or normals that a face names but the file does not have are not used");
				}
				return std::move(mResult);
			}

		private:
			void Warn(std::string message) { AddObjWarning(mResult.Warnings, std::move(message)); }

			void ReadLine(std::string_view rest) {
				const std::string_view keyword = NextObjWord(rest);
				if (keyword.empty()) return;
				if (keyword == "v") {
					ReadPosition(rest);
				} else if (keyword == "vt") {
					ReadCoordinate(rest);
				} else if (keyword == "vn") {
					ReadNormal(rest);
				} else if (keyword == "f") {
					ReadFace(rest);
				} else if (keyword == "o") {
					mObject = mObjects.IndexOf(TrimObjText(rest));
					mResult.HasObjects |= mObject != 0;
				} else if (keyword == "g") {
					mGroup = mGroups.IndexOf(TrimObjText(rest));
					mResult.HasGroups |= mGroup != 0;
				} else if (keyword == "usemtl") {
					mMaterial = mMaterials.IndexOf(TrimObjText(rest));
				} else if (keyword == "s") {
					ReadSmoothing(rest);
				} else if (keyword == "mtllib") {
					const std::string_view library = TrimObjText(rest);
					if (!library.empty()) mResult.Libraries.emplace_back(library);
				} else if (keyword == "call" || keyword == "csh") {
					Warn(std::format("'{}' lines are never run", keyword));
				} else {
					Warn(std::format("'{}' lines are not read", QuoteObjText(keyword)));
				}
			}

			// Các số của một dòng v, vt hay vn: N số đầu vào values, count là số lượng có trên dòng. Trả về từ đầu tiên
			// không phải số (đọc dừng ở đó), rỗng khi không có.
			template <size_t N>
			static std::string_view ReadNumbers(std::string_view rest, std::array<float, N>& values, size_t& count) {
				count = 0;
				for (std::string_view word = NextObjWord(rest); !word.empty(); word = NextObjWord(rest)) {
					const std::optional<double> number = ParseLenientNumber(word);
					if (!number) return word;
					if (count < N) values[count] = NarrowToFloat(*number);
					++count;
				}
				return {};
			}

			// Của dòng vt, vn: chữ không phải số thì từ chối file.
			template <size_t N>
			static size_t RequireNumbers(std::string_view rest, std::array<float, N>& values) {
				size_t count = 0;
				const std::string_view bad = ReadNumbers(rest, values, count);
				if (!bad.empty()) throw ObjError(std::format("'{}' is not a number", QuoteObjText(bad)));
				return count;
			}

			template <class T> static void CheckRoom(const std::vector<T>& list, size_t limit) {
				if (list.size() >= limit) throw ObjError("the file has too many elements");
			}

			void ReadPosition(std::string_view rest) {
				std::array<float, 6> values{};
				size_t count = 0;
				if (ReadNumbers(rest, values, count).empty() && count >= 3) {
					mHasPosition = true;
					if (count == 4 && values[3] != 1.0f) Warn("the weight of a vertex is not applied");
					if (count == 5 || count > 6) Warn("extra values on a 'v' line are skipped");
				} else {
					// Giữ chỗ trong danh sách, để chỉ số của các đỉnh sau không lệch: đỉnh không hữu hạn, mặt dùng nó bị bỏ.
					Warn(
						"a 'v' line without three numbers or with something else is not read, so faces that use it are "
						"skipped"
					);
					values.fill(std::numeric_limits<float>::quiet_NaN());
					count = 3;
				}
				CheckRoom(mResult.Positions, MaxPositions);
				mResult.Positions.emplace_back(values[0], values[1], values[2]);

				const bool isColored = count >= 6;
				if (!isColored && mResult.Colors.empty()) return;
				glm::vec3 color(1.0f);
				if (isColored) {
					for (int i = 0; i < 3; ++i) {
						const float channel = values[3 + i];
						if (std::isnan(channel)) Warn("a vertex color that is not a number is read as white");
						else color[i] = std::clamp(channel, 0.0f, 1.0f);
					}
				}
				// Đỉnh có màu đầu tiên: các đỉnh trước nó là trắng.
				mResult.Colors.resize(mResult.Positions.size() - 1, glm::vec3(1.0f));
				mResult.IsColored.resize(mResult.Positions.size() - 1, false);
				mResult.Colors.push_back(color);
				mResult.IsColored.push_back(isColored);
			}

			void ReadCoordinate(std::string_view rest) {
				std::array<float, 3> values{};
				const size_t count = RequireNumbers(rest, values);
				if (count < 1) throw ObjError("a 'vt' line has no number");
				if (count > 3) Warn("extra values on a 'vt' line are skipped");
				CheckRoom(mResult.Coordinates, MaxAttributes);
				mResult.Coordinates.emplace_back(values[0], values[1]);
			}

			void ReadNormal(std::string_view rest) {
				std::array<float, 3> values{};
				const size_t count = RequireNumbers(rest, values);
				if (count < 3) throw ObjError("a 'vn' line has too few numbers");
				if (count > 3) Warn("extra values on a 'vn' line are skipped");
				CheckRoom(mResult.Normals, MaxAttributes);
				mResult.Normals.emplace_back(values[0], values[1], values[2]);
			}

			// Chỉ số của file (từ 1, số âm tính từ cuối danh sách đang có count phần tử) thành chỉ số từ 0. Rỗng khi số
			// nguyên đó không trỏ tới đâu: 0, trước đầu danh sách, hoặc quá limit. Số dương có thể trỏ tới phần tử khai
			// báo sau: highest giữ số lớn nhất để kiểm khi đọc xong.
			static std::optional<size_t> ReadIndex(std::string_view text, size_t count, size_t limit, size_t& highest) {
				// "+-1" giữ nguyên dấu "+", nên from_chars không đọc được.
				const std::string_view digits =
					text.starts_with('+') && !text.starts_with("+-") ? text.substr(1) : text;
				std::int64_t index = 0;
				const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), index);
				if (error == std::errc::invalid_argument || end != digits.data() + digits.size()) {
					throw ObjError(std::format("'{}' is not an index", QuoteObjText(text)));
				}
				if (error == std::errc::result_out_of_range || index == 0) return std::nullopt;
				if (index < 0) {
					if (index < -static_cast<std::int64_t>(count)) return std::nullopt;
					return count - static_cast<size_t>(-index);
				}
				if (static_cast<std::uint64_t>(index) > limit) return std::nullopt;
				highest = std::max(highest, static_cast<size_t>(index));
				return static_cast<size_t>(index) - 1;
			}

			[[noreturn]] static void ThrowMissingPosition() {
				throw ObjError("a face uses a vertex that the file does not have");
			}

			// Chỉ số vt hay vn của một góc; -1 khi nó không trỏ tới đâu, góc được đọc như không ghi.
			std::int32_t ReadAttribute(std::string_view text, size_t count, size_t& highest) {
				const std::optional<size_t> index = ReadIndex(text, count, MaxAttributes, highest);
				if (index) return static_cast<std::int32_t>(*index);
				mHasMissingAttribute = true;
				return -1;
			}

			// vt, vn được trỏ trước khi khai báo chỉ kiểm được khi đã đọc xong.
			void DropMissingAttributes() {
				const auto drop = [this](std::int32_t& index, size_t count) {
					if (index < 0 || static_cast<size_t>(index) < count) return;
					index = -1;
					mHasMissingAttribute = true;
				};
				for (ObjCorner& corner : mResult.Corners) {
					drop(corner.Coordinate, mResult.Coordinates.size());
					drop(corner.Normal, mResult.Normals.size());
				}
			}

			// v, v/vt, v//vn hoặc v/vt/vn.
			ObjCorner ReadCorner(std::string_view word) {
				const size_t first = word.find('/');
				const size_t second = first == std::string_view::npos ? first : word.find('/', first + 1);
				if (second != std::string_view::npos && word.find('/', second + 1) != std::string_view::npos) {
					throw ObjError("a corner of a face has too many '/'");
				}
				ObjCorner corner;
				const std::optional<size_t> position =
					ReadIndex(word.substr(0, first), mResult.Positions.size(), MaxPositions, mHighestPosition);
				if (!position) ThrowMissingPosition();
				corner.Position = static_cast<std::uint32_t>(*position);
				if (first == std::string_view::npos) return corner;
				const std::string_view coordinate = word.substr(first + 1, second - first - 1);
				if (!coordinate.empty()) {
					corner.Coordinate = ReadAttribute(coordinate, mResult.Coordinates.size(), mHighestCoordinate);
				}
				if (second == std::string_view::npos) return corner;
				const std::string_view normal = word.substr(second + 1);
				if (!normal.empty()) {
					corner.Normal = ReadAttribute(normal, mResult.Normals.size(), mHighestNormal);
				}
				return corner;
			}

			void ReadFace(std::string_view rest) {
				ObjFace face;
				face.First = static_cast<std::uint32_t>(mResult.Corners.size());
				face.Object = mObject;
				face.Group = mGroup;
				face.Material = mMaterial;
				face.Smoothing = mSmoothing;
				for (std::string_view word = NextObjWord(rest); !word.empty(); word = NextObjWord(rest)) {
					CheckRoom(mResult.Corners, MaxPositions);
					mResult.Corners.push_back(ReadCorner(word));
				}
				face.Count = static_cast<std::uint32_t>(mResult.Corners.size()) - face.First;
				CheckRoom(mResult.Faces, MaxPositions);
				mResult.Faces.push_back(face);
			}

			void ReadSmoothing(std::string_view rest) {
				const std::string_view word = NextObjWord(rest);
				mSmoothing = 0;
				if (word != "off") {
					std::uint32_t group = 0;
					const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), group);
					if (error != std::errc() || end != word.data() + word.size()) {
						Warn("an 's' line that is not a number or 'off' is read as 'off'");
						return;
					}
					mSmoothing = group;
				}
				if (!TrimObjText(rest).empty()) Warn("extra words on an 's' line are skipped");
			}

			ObjDocument mResult;
			Names mObjects{ mResult.Objects };
			Names mGroups{ mResult.Groups };
			Names mMaterials{ mResult.Materials };
			std::uint32_t mObject = 0;
			std::uint32_t mGroup = 0;
			std::uint32_t mMaterial = 0;
			std::uint32_t mSmoothing = 0;
			// Chỉ số dương lớn nhất mà các mặt dùng.
			size_t mHighestPosition = 0;
			size_t mHighestCoordinate = 0;
			size_t mHighestNormal = 0;
			bool mHasMissingAttribute = false; // có góc trỏ tới vt hay vn mà file không có
			bool mHasPosition = false; // có dòng "v" đọc được
		};
	}

	ObjDocument ObjReader::Read(std::span<const std::byte> bytes) {
		return Parser().Read(bytes);
	}
}
