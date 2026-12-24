# PLY test files

From [assimp/assimp](https://github.com/assimp/assimp), `test/models/PLY/`, unchanged. License: `LICENSE-assimp.txt` (BSD 3-Clause).

- `cube.ply`: ASCII, six quads, `float32`/`uint8` type names, `vertex_index`, lines that end in spaces.
- `cube_binary.ply`: binary little-endian, written by VCGlib.
- `cube_binary_header_with_RN_newline.ply`: binary data that begins with the bytes of `\r\n`.
- `cube_binary_starts_with_nl.ply`: binary data that begins with the byte of `\n`.
- `float-color.ply`: ASCII, `float` vertex colors with alpha.
- `issue623.ply`: broken on purpose: it declares a list for every vertex that its rows do not have, so it is refused.
- `points.ply`: ASCII, colored points with normals and no face.

From [mikedh/trimesh](https://github.com/mikedh/trimesh), `models/`, unchanged. License: `LICENSE-trimesh.md` (MIT).

- `cube_blender_uv.ply`: ASCII from Blender 2.82, quads with `s t`.
- `cube_blender_uv_meshlab.ply`: the same cube saved by MeshLab (VCGlib), binary with `texture_u texture_v`.
- `multi.ply`: ASCII from Blender 4.3, one quad with `s t` and `uchar` colors.
- `tet.ply`: binary little-endian, a tetrahedron.
