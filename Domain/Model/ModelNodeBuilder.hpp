#pragma once
#include <Model/ImportedScene.hpp>
#include <Scene/Node.hpp>

#include <string>

namespace Model {
	// Dựng cây Node của engine từ ImportedScene: mỗi node của file thành một Node có TransformComponent
	// (transform cục bộ), mesh thành MeshComponent + MeshMaterialComponent (Phong), đèn thành
	// Directional/Point/SpotLightComponent, camera thành CameraComponent.
	//
	// - Node có đúng 1 mesh: mesh nằm ngay trên Node đó. Nhiều mesh: mỗi mesh là một Node con.
	// - Node có đúng 1 đèn đã thẳng hàng với -Z và đặt tại gốc node: đèn nằm trên Node đó. Ngược lại mỗi đèn
	//   là một Node con có vị trí/hướng riêng.
	// - Mesh có Alpha == AlphaMode::Blend được thêm MeshConfigComponent bật blending.
	// - Mesh có Sides == FaceSides::Single được thêm MeshConfigComponent bỏ mặt sau (cull).
	// - Mesh có CastShadows == false được thêm MeshConfigComponent tắt đổ bóng.
	// - Node có IsVisible == false: MeshComponent và component đèn của nó và của mọi node con bị tắt.
	// - Camera nằm trên Node của nó và được bật. Khi chưa ai gọi CameraManager::SetMainCamera, renderer vẽ bằng camera đang bật
	//   đầu tiên, nên chương trình dùng camera riêng phải chọn nó làm camera chính.
	// - Có animation: node gốc của model có AnimatorComponent, mỗi animation là một clip và một state (không tự phát).
	//   Node chuyển động (và các node cha của nó) được đổi tên khi tên trùng với node anh em hoặc có dấu '/'.
	class ModelNodeBuilder {
	public:
		// Tạo cây dưới parent, trả về node gốc của model (đặt tên rootName nếu không rỗng).
		// nullptr nếu scene rỗng. Texture của vật liệu thuộc resource manager, không do Node sở hữu.
		static CoreEngine::Node* Build(const ImportedScene& scene, CoreEngine::Node& parent, const std::string& rootName = std::string());
	};
}
