#pragma once
// Phần đọc chữ mà ObjReader và MtlReader dùng chung.
#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Model {
	// Dòng đã được cắt ở CR và LF, nên hai ký tự đó không tính.
	inline bool IsObjSpace(char character) {
		return character == ' ' || character == '\t' || character == '\f' || character == '\v';
	}

	inline std::string_view TrimObjText(std::string_view text) {
		while (!text.empty() && IsObjSpace(text.front())) text.remove_prefix(1);
		while (!text.empty() && IsObjSpace(text.back())) text.remove_suffix(1);
		return text;
	}

	// Cắt từ đầu tiên khỏi text; rỗng khi hết.
	inline std::string_view NextObjWord(std::string_view& text) {
		text = TrimObjText(text);
		size_t end = 0;
		while (end < text.size() && !IsObjSpace(text[end])) ++end;
		const std::string_view word = text.substr(0, end);
		text.remove_prefix(end);
		return word;
	}

	// Chữ lấy từ file để đưa vào cảnh báo: ngắn, và chỉ ASCII vì file không chắc là UTF-8.
	inline std::string QuoteObjText(std::string_view text) {
		std::string quoted(text.substr(0, 32));
		std::ranges::replace_if(quoted, [](char character) { return character < ' ' || character > '~'; }, '?');
		return quoted;
	}

	// Thêm một cảnh báo chưa có. Số loại có hạn: trong file không phải OBJ, mỗi dòng có thể là một "từ khóa" mới.
	inline void AddObjWarning(std::vector<std::string>& warnings, std::string message) {
		constexpr size_t MaxWarnings = 64;
		if (warnings.size() > MaxWarnings || std::ranges::find(warnings, message) != warnings.end()) return;
		if (warnings.size() == MaxWarnings) message = "there are more warnings, which are not listed";
		warnings.push_back(std::move(message));
	}

	// Các dòng của file: bỏ BOM và comment, nối dòng kết thúc bằng "\" với dòng sau.
	class ObjLines {
	public:
		explicit ObjLines(std::span<const std::byte> bytes)
			: mText(reinterpret_cast<const char*>(bytes.data()), bytes.size()) {
			if (mText.starts_with("\xEF\xBB\xBF")) mPosition = 3; // UTF-8 BOM
		}

		// false khi hết file. line đã cắt khoảng trắng hai đầu, có thể rỗng, và chỉ dùng được tới lần gọi sau.
		bool Next(std::string_view& line) {
			if (mPosition >= mText.size()) return false;
			mJoined.clear();
			while (true) {
				std::string_view part = TrimObjText(WithoutComment(NextPhysicalLine()));
				const bool isContinued = part.ends_with('\\');
				if (!isContinued && mJoined.empty()) {
					line = part;
					return true;
				}
				if (isContinued) part.remove_suffix(1);
				mJoined += part;
				if (!isContinued || mPosition >= mText.size()) {
					line = TrimObjText(mJoined);
					return true;
				}
				mJoined += ' ';
			}
		}

	private:
		std::string_view NextPhysicalLine() {
			const size_t end = std::min(mText.find_first_of("\r\n", mPosition), mText.size());
			const std::string_view line = mText.substr(mPosition, end - mPosition);
			mPosition = end;
			if (mPosition < mText.size() && mText[mPosition] == '\r') ++mPosition;
			if (mPosition < mText.size() && mText[mPosition] == '\n') ++mPosition;
			return line;
		}

		// "#" chỉ mở comment ở đầu dòng hoặc sau khoảng trắng, nên tên chứa "#" không bị cắt.
		static std::string_view WithoutComment(std::string_view line) {
			for (size_t at = line.find('#'); at != std::string_view::npos; at = line.find('#', at + 1)) {
				if (at == 0 || IsObjSpace(line[at - 1])) return line.substr(0, at);
			}
			return line;
		}

		std::string_view mText;
		size_t mPosition = 0;
		std::string mJoined;
	};
}
