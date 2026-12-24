#pragma once
// Cảnh báo về hình học mà các importer tự viết (PLY, OBJ) dùng chung.

namespace Model {
	inline constexpr const char* NoFacesWarning = "there are no faces: a point cloud can't be drawn";
	inline constexpr const char* ShortFacesWarning = "faces with fewer than three vertices are skipped";
	inline constexpr const char* NonFiniteFacesWarning = "faces with a vertex that is not a finite number are skipped";
	inline constexpr const char* UnusedVerticesWarning = "vertices that no face uses are not read";
	inline constexpr const char* FanSplitWarning =
		"concave faces with too many corners are split as a fan: they may come out wrong";
}
