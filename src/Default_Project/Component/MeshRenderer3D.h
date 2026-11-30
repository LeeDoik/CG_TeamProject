#pragma once
#include "Component.h"
#include <vector>

class Mesh;
class Material;

class MeshRenderer3D : public Component {
public:
	bool isValid = true;
	bool isWireframe = false;
	float alpha = 1.0f;		//[벽 반투명] 1이면 불투명(전과 같음). 1보다 작으면 깊이를 안 쓰고 이 비율로 섞는다. WallFade(Script)가 정한다

	Mesh* mesh;
	vector<Material*> materials;

	MeshRenderer3D(Mesh* mesh, Material* material);
	MeshRenderer3D(Mesh* mesh, const vector<Material*>& materials);

	void Render(Camera* activeCamera) override;

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);
};