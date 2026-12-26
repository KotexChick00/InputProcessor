#pragma once
#include <Model/ImportedScene.hpp>
#include <Scene/Node.hpp>

#include <functional>

namespace Model {
	// Mesh có skin được đọc thế nào. Joints: kèm skin và các khớp, cho định dạng giữ được chúng. Pose: đỉnh đã đặt theo
	// các khớp, như renderer đang vẽ (khớp ở đâu trong cảnh cũng tính), thành một node gốc không transform; cho định dạng
	// chỉ giữ hình khối (normal được đổi theo; tangent thì không, vì không định dạng nào như vậy ghi nó).
	enum class SkinExport {
		Joints,
		Pose
	};

	// Chiều ngược của ModelNodeBuilder: đọc cây Node (TransformComponent, MeshComponent, vật liệu, đèn, camera, clip của AnimatorComponent)
	// thành ImportedScene, để một ISceneExporter ghi ra file.
	//
	// Skin (SkinnedMeshComponent, JointComponent) chỉ được đọc khi mọi khớp của nó nằm trong các node được đọc; nếu không, mesh
	// được ghi không có skin, kèm cảnh báo.
	//
	// Mesh và đèn bị tắt thành node ẩn. Transform, camera, vật liệu và animator bị tắt, skybox, script, máy trạng thái và track không đổi transform của animator, shader riêng, texture
	// không rõ nguồn và trạng thái vẽ mà glTF không có (depth, stencil, thứ tự vẽ) không được đọc: mỗi thứ có một mục trong
	// ImportedScene::Warnings.
	class NodeTreeReader {
	public:
		// Nguồn của một texture (ImportedTexture::Source rỗng khi không biết): ITexture không cho đọc lại điểm ảnh.
		using TextureLookup = std::function<ImportedTexture(CoreEngine::ITexture*)>;

		// Các node con của root thành node gốc của cảnh. Bản thân root chỉ thành một node khi nó mang transform, mesh, đèn hoặc camera.
		//
		// root không phải gốc của cảnh: chỉ nó và cây con của nó được đọc, ở đúng chỗ của nó trong cảnh. Mỗi node cha làm nó
		// dời, xoay hay co giãn thành một node rỗng ở trên. Không gộp chúng thành một transform, vì tỉ lệ không đều của node
		// cha có thể làm xiên node con.
		static ImportedScene Read(
			const CoreEngine::Node& root, const TextureLookup& findTexture, SkinExport skins = SkinExport::Joints
		);
	};
}
