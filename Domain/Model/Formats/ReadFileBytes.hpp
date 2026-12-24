#pragma once
#include <Model/Formats/PendingFiles.hpp>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <vector>

namespace Model {
	// Cả file vào bộ nhớ. Ném FileError khi không mở hoặc không đọc được.
	inline std::vector<std::byte> ReadFileBytes(const std::filesystem::path& path) {
		std::ifstream stream(path, std::ios::binary | std::ios::ate);
		const std::streamoff size = stream ? static_cast<std::streamoff>(stream.tellg()) : -1;
		if (size < 0) throw FileError("the file can't be opened");
		std::vector<std::byte> bytes(static_cast<size_t>(size));
		stream.seekg(0);
		stream.read(reinterpret_cast<char*>(bytes.data()), size);
		if (!stream) throw FileError("the file can't be read");
		return bytes;
	}
}
