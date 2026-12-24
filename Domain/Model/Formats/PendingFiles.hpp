#pragma once
#include <cstddef>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace Model {
	// Không ghi được file. Exporter bắt nó, ghi log rồi trả về thất bại.
	class FileError : public std::runtime_error {
	public:
		explicit FileError(const std::string& message)
			: std::runtime_error(message) {}
	};

	// Các file được ghi ra tên tạm trước, rồi mới thay file cũ khi mọi file đã ghi xong. Ném FileError khi không ghi được; khi
	// đó, hoặc khi không gọi Commit, mọi file cũ được trả lại như trước.
	class PendingFiles {
	public:
		PendingFiles() = default;
		PendingFiles(const PendingFiles&) = delete;
		PendingFiles& operator=(const PendingFiles&) = delete;
		~PendingFiles();

		void CreateFolder(const std::filesystem::path& folder);
		void Add(const std::filesystem::path& target, std::span<const std::byte> bytes);
		void Commit();

	private:
		struct File {
			std::filesystem::path Temporary;
			std::filesystem::path Target;
			std::filesystem::path Backup; // bản sao của file cũ; rỗng khi không có
			bool IsReplaced = false;
		};

		std::vector<File> mFiles;
		std::filesystem::path mNewFolder;
		bool mIsCommitted = false;
	};
}
