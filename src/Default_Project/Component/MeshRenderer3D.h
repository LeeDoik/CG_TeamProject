#pragma once
#include "Component.h"
#include <vector>

class Mesh;
class Material;

class MeshRenderer3D : public Component {
public:
	bool isValid = true;
	bool isWireframe = false;
	float alpha = 1.0f;		// WallFade가 가리는 벽의 불투명도를 정한다.

	Mesh* mesh;
	vector<Material*> materials;

	MeshRenderer3D(Mesh* mesh, Material* material);
	MeshRenderer3D(Mesh* mesh, const vector<Material*>& materials);

	void Render(Camera* activeCamera) override;

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);
};