#include <Model/Formats/PendingFiles.hpp>
#include <Model/Utf8Path.hpp>

#include <format>
#include <fstream>
#include <system_error>

namespace Model {
	namespace {
		// Tên chưa có file nào mang: file và suffix, thêm số khi cần.
		std::filesystem::path FindFreeName(const std::filesystem::path& file, const std::string& suffix) {
			std::error_code error;
			std::filesystem::path result = file;
			result += suffix;
			for (int i = 1; std::filesystem::exists(result, error); ++i) {
				result = file;
				result += std::format("{}{}", suffix, i);
			}
			return result;
		}
	}

	PendingFiles::~PendingFiles() {
		std::error_code error;
		for (const File& file : mFiles) {
			std::filesystem::remove(file.Temporary, error);
			if (mIsCommitted || !file.IsReplaced) {
				if (!file.Backup.empty()) std::filesystem::remove(file.Backup, error);
			} else if (file.Backup.empty()) {
				std::filesystem::remove(file.Target, error);
			} else {
				std::filesystem::rename(
					file.Backup, file.Target, error
				); // lỗi thì để lại bản sao: nó là dữ liệu của người dùng
			}
		}
		if (!mIsCommitted && !mNewFolder.empty())
			std::filesystem::remove(mNewFolder, error); // chỉ xoá được khi còn rỗng
	}

	void PendingFiles::CreateFolder(const std::filesystem::path& folder) {
		std::error_code error;
		if (std::filesystem::create_directory(folder, error)) mNewFolder = folder;
		if (error) throw FileError("the folder '" + PathToUtf8(folder) + "' can't be created");
	}

	void PendingFiles::Add(const std::filesystem::path& target, std::span<const std::byte> bytes) {
		if (std::filesystem::is_directory(target)) throw FileError("'" + PathToUtf8(target) + "' is a folder");
		const std::filesystem::path temporary = FindFreeName(target, ".tmp");
		std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
		if (stream) mFiles.push_back({ temporary, target, {}, false });
		stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
		stream.close();
		if (!stream) throw FileError("'" + PathToUtf8(target) + "' can't be written");
	}

	void PendingFiles::Commit() {
		for (File& file : mFiles) {
			std::error_code error;
			// Thay file có thể hỏng (chương trình khác đang mở nó, file chỉ đọc). Sau file cuối không còn gì để hỏng, nên nó
			// không cần bản sao.
			if (&file != &mFiles.back() && std::filesystem::exists(file.Target, error)) {
				file.Backup = FindFreeName(file.Target, ".old");
				std::filesystem::copy_file(file.Target, file.Backup, error);
				if (error) throw FileError("'" + PathToUtf8(file.Target) + "' can't be backed up");
			}
			std::filesystem::rename(file.Temporary, file.Target, error);
			if (error) throw FileError("'" + PathToUtf8(file.Target) + "' can't be replaced");
			file.IsReplaced = true;
		}
		mIsCommitted = true;
	}
}
