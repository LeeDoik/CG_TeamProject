#include "MeshRenderer3D.h"
#include "Mesh.h"
#include "Material.h"
#include "Object.h"
#include "Transform.h"
#include "Camera.h"
#include "Light.h"
#include "ViewTransition.h"
#include <unordered_map>
#include <gl/glew.h>
#include <gl/glm/gtc/type_ptr.hpp>
using namespace std;
using namespace glm;

extern map<string, Mesh*> meshChache;
extern map<string, Material*> materialChache;

namespace {
	constexpr int kMaxLights = 10; // Standard_fragment.glsl의 MAX_LIGHTS와 같은 배열 크기

	struct LightUniformLocs {
		GLint type = -1;
		GLint color = -1;
		GLint direction = -1;
		GLint position = -1;
		GLint radius = -1;
		GLint cutOff = -1;
		GLint outerCutOff = -1;
	};

	struct ShaderUniformCache {
		GLint modelLoc = -1;
		GLint colorLoc = -1;
		GLint viewLoc = -1;
		GLint projLoc = -1;
		GLint viewPosLoc = -1;
		GLint numLightsLoc = -1;
		GLint unfoldLoc = -1;
		LightUniformLocs lights[kMaxLights];
	};

	const ShaderUniformCache& GetShaderUniformCache(GLuint program) {
		static unordered_map<GLuint, ShaderUniformCache> cache;
		auto it = cache.find(program);
		if (it != cache.end()) return it->second;

		ShaderUniformCache entry;
		entry.modelLoc = glGetUniformLocation(program, "model");
		entry.colorLoc = glGetUniformLocation(program, "tColor");
		entry.viewLoc = glGetUniformLocation(program, "view");
		entry.projLoc = glGetUniformLocation(program, "proj");
		entry.viewPosLoc = glGetUniformLocation(program, "viewPos");
		entry.numLightsLoc = glGetUniformLocation(program, "numLights");
		entry.unfoldLoc = glGetUniformLocation(program, "unfold");

		for (int l = 0; l < kMaxLights; ++l) {
			string base = "lights[" + to_string(l) + "].";
			entry.lights[l].type = glGetUniformLocation(program, (base + "type").c_str());
			entry.lights[l].color = glGetUniformLocation(program, (base + "color").c_str());
			entry.lights[l].direction = glGetUniformLocation(program, (base + "direction").c_str());
			entry.lights[l].position = glGetUniformLocation(program, (base + "position").c_str());
			entry.lights[l].radius = glGetUniformLocation(program, (base + "radius").c_str());
			entry.lights[l].cutOff = glGetUniformLocation(program, (base + "cutOff").c_str());
			entry.lights[l].outerCutOff = glGetUniformLocation(program, (base + "outerCutOff").c_str());
		}

		return cache.emplace(program, entry).first->second;
	}

	//[Game] 메시 상자(로컬 minPos~maxPos)가 월드에서 차지하는 x 범위. 책 펼침 순서(플레이어에서 가까운 것부터)에 쓴다
	//  중심의 x ± 반폭. 반폭은 회전·크기가 들어간 행렬의 x 줄 절댓값과 상자 반 크기를 곱해 더한다(축 정렬 상자 공식)
	void WorldXRange(const mat4& M, vec3 lo, vec3 hi, float& xMin, float& xMax) {
		vec3 half = (hi - lo) * 0.5f;
		float centerX = (M * vec4((lo + hi) * 0.5f, 1.0f)).x;
		float halfX = std::abs(M[0][0]) * half.x + std::abs(M[1][0]) * half.y + std::abs(M[2][0]) * half.z;
		xMin = centerX - halfX;
		xMax = centerX + halfX;
	}
}

MeshRenderer3D::MeshRenderer3D(Mesh* mesh, Material* material) : mesh(mesh) {
	this->materials.push_back(material);
}

MeshRenderer3D::MeshRenderer3D(Mesh* mesh, const vector<Material*>& materials)
	: mesh(mesh), materials(materials) {}

void MeshRenderer3D::Render(Camera* activeCamera) {
	if (mesh == nullptr || materials.empty()) return;

	Transform* transform = gameObject->GetComponent<Transform>();
	const auto& lights = gameObject->ctx.lights;

	//[Game] 책 펼침 연출: 그릴 위치에만 곱하는 눌림 행렬(깊이 z만 누른다). Transform·충돌 상자는 그대로다
	float xMin, xMax;
	WorldXRange(transform->worldMatrix, mesh->minPos, mesh->maxPos, xMin, xMax);
	mat4 unfold = ViewTransition::UnfoldMatrixFor(activeCamera, gameObject, xMin, xMax);

	//[벽 반투명] alpha < 1(카메라를 가리는 블록, WallFade가 정함)이면 뒤가 비쳐 보이게 섞어 그린다
	//  셰이더 출력 색(퐁 조명 결과)은 그대로 두고, 섞는 비율만 상수 알파(glBlendColor)로 준다: 화면 = 블록 색 × alpha + 뒤 색 × (1 - alpha)
	//  깊이는 쓰지 않는다. DrawScene이 불투명 물체·스프라이트를 다 그린 뒤에 카메라에서 먼 것부터 이 블록들을 부른다
	const bool faded = alpha < 1.0f;
	if (faded) {
		glEnable(GL_BLEND);
		glBlendColor(0.0f, 0.0f, 0.0f, alpha);
		glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
		glDepthMask(GL_FALSE);
	}

	// VAO는 메쉬 단위로 1회만 바인딩
	mesh->Bind();
	GLuint lastShaderProgram = 0;

	for (size_t i = 0; i < mesh->subMeshes.size(); ++i) {
		const SubMesh& subMesh = mesh->subMeshes[i];
		if (subMesh.indexCount <= 0) continue;

		Material* material = (i < materials.size()) ? materials[i] : materials.back();
		if (material == nullptr) continue;

		material->Use();
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, subMesh.EBO);

		const ShaderUniformCache& uCache = GetShaderUniformCache(material->shaderProgram);
		if (uCache.unfoldLoc != -1) glUniformMatrix4fv(uCache.unfoldLoc, 1, GL_FALSE, value_ptr(unfold));

		// 같은 셰이더를 쓰는 서브메쉬끼리는 카메라·광원 유니폼을 한 번만 전송
		if (material->shaderProgram != lastShaderProgram) {
			lastShaderProgram = material->shaderProgram;

			if (activeCamera != nullptr) {
				if (uCache.viewLoc != -1)
					glUniformMatrix4fv(uCache.viewLoc, 1, GL_FALSE, value_ptr(activeCamera->GetViewMatrix()));
				if (uCache.projLoc != -1)
					glUniformMatrix4fv(uCache.projLoc, 1, GL_FALSE, value_ptr(activeCamera->GetProjectionMatrix()));

				Transform* camTr = activeCamera->gameObject->GetComponent<Transform>();
				if (uCache.viewPosLoc != -1 && camTr != nullptr)
					glUniform3fv(uCache.viewPosLoc, 1, value_ptr(camTr->worldPosition));
			}

			int numLights = 0;
			for (Light* sceneLight : lights) {
				if (numLights == kMaxLights) break;
				Transform* lightTr = sceneLight->gameObject->GetComponent<Transform>();
				if (lightTr == nullptr) continue;

				vec3 lightPos = vec3(lightTr->worldMatrix[3]);
				if (sceneLight->lightType == LightType::Point) {
					// 책을 눌러도 x는 그대로다. 반경이 메시의 x 범위에 닿지 않으면 배열 한 칸도 쓰지 않는다.
					float r = sceneLight->radius;
					if (r <= 0.0f || sceneLight->intensity <= 0.0f || lightPos.x + r < xMin || lightPos.x - r > xMax) continue;
					float half = sceneLight->unfoldHalfWidth;
					mat4 lightUnfold = ViewTransition::UnfoldMatrixFor(activeCamera, sceneLight->gameObject, lightPos.x - half, lightPos.x + half);
					lightPos = vec3(lightUnfold * vec4(lightPos, 1.0f));
				}

				const LightUniformLocs& lLoc = uCache.lights[numLights++];
				int typeInt = static_cast<int>(sceneLight->lightType);
				vec3 finalLightColor = vec3(sceneLight->lightColor) * sceneLight->intensity;

				if (lLoc.type != -1) glUniform1i(lLoc.type, typeInt);
				if (lLoc.color != -1) glUniform3fv(lLoc.color, 1, value_ptr(finalLightColor));
				if (sceneLight->lightType != LightType::Point && lLoc.direction != -1) {
					vec3 lightDir = normalize(vec3(lightTr->worldMatrix * vec4(0.0f, 0.0f, -1.0f, 0.0f)));
					glUniform3fv(lLoc.direction, 1, value_ptr(lightDir));
				}

				if (sceneLight->lightType == LightType::Spot || sceneLight->lightType == LightType::Point) {
					if (lLoc.position != -1) glUniform3fv(lLoc.position, 1, value_ptr(lightPos));
					if (lLoc.radius != -1) glUniform1f(lLoc.radius, sceneLight->radius);

					if (sceneLight->lightType == LightType::Spot) {
						if (lLoc.cutOff != -1) glUniform1f(lLoc.cutOff, glm::cos(glm::radians(sceneLight->cutOff)));
						if (lLoc.outerCutOff != -1) glUniform1f(lLoc.outerCutOff, glm::cos(glm::radians(sceneLight->outerCutOff)));
					}
				}
			}
			if (uCache.numLightsLoc != -1) glUniform1i(uCache.numLightsLoc, numLights);
		}

		// Pass1 : 외곽선 렌더링 처리
		if (material->isOutline) {
			mat4 outlineMatrix = transform->worldMatrix;
			outlineMatrix = glm::scale(outlineMatrix, vec3{ 1.5f });
			if (uCache.modelLoc != -1) glUniformMatrix4fv(uCache.modelLoc, 1, GL_FALSE, value_ptr(outlineMatrix));
			if (uCache.colorLoc != -1) glUniform4f(uCache.colorLoc, 0.0f, 0.0f, 0.0f, 1.0f);
			glDrawElements(GL_TRIANGLES, subMesh.indexCount, GL_UNSIGNED_INT, 0);

			vec4 originalColor = material->GetVec4("tColor");
			if (uCache.colorLoc != -1) glUniform4f(uCache.colorLoc, originalColor.r, originalColor.g, originalColor.b, originalColor.a);
		}

		// Pass2 : 서브메쉬 데이터 그리기
		if (uCache.modelLoc != -1) glUniformMatrix4fv(uCache.modelLoc, 1, GL_FALSE, value_ptr(transform->worldMatrix));
		if (isValid) {
			glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
			glDrawElements(GL_TRIANGLES, subMesh.indexCount, GL_UNSIGNED_INT, 0);
		}
		if (isWireframe) {
			glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
			glDrawElements(GL_TRIANGLES, subMesh.indexCount, GL_UNSIGNED_INT, 0);
			glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
		}
	}

	glBindVertexArray(0);

	if (faded) {
		glDepthMask(GL_TRUE);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glDisable(GL_BLEND);
	}
}

Component* MeshRenderer3D::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	if (props.contains("mesh") == false || props.contains("materials") == false) {
		cout << obj->name << " 오브젝트의 MeshRenderer3D 컴포넌트에 mesh와 materials 속성이 필요합니다." << endl;
		return nullptr;
	}

	vector<Material*> loadedMaterials;

	for (const auto& matData : props["materials"]) {
		string matKey = matData.is_string() ? matData.get<string>() : matData.value("name", "");
		if (matKey.empty() || materialChache.find(matKey) == materialChache.end()) {
			cout << obj->name << " 오브젝트의 Material을 찾을 수 없습니다: " << matKey << endl;
			continue;
		}

		Material* material = materialChache[matKey];

		if (matData.is_object()) {
			if (matData.contains("boolUniforms")) {
				for (auto& [key, val] : matData["boolUniforms"].items()) {
					material->SetBool(key, val);
				}
			}
			if (matData.contains("intUniforms")) {
				for (auto& [key, val] : matData["intUniforms"].items()) {
					material->SetInt(key, val);
				}
			}
			if (matData.contains("floatUniforms")) {
				for (auto& [key, val] : matData["floatUniforms"].items()) {
					material->SetFloat(key, val);
				}
			}
			if (matData.contains("vec2Uniforms")) {
				for (auto& [key, val] : matData["vec2Uniforms"].items()) {
					material->SetVec2(key, vec2(val[0], val[1]));
				}
			}
			if (matData.contains("vec3Uniforms")) {
				for (auto& [key, val] : matData["vec3Uniforms"].items()) {
					material->SetVec3(key, vec3(val[0], val[1], val[2]));
				}
			}
			if (matData.contains("vec4Uniforms")) {
				for (auto& [key, val] : matData["vec4Uniforms"].items()) {
					material->SetVec4(key, vec4(val[0], val[1], val[2], val[3]));
				}
			}
		}

		loadedMaterials.push_back(material);
	}

	MeshRenderer3D* meshRenderer = obj->AddComponent<MeshRenderer3D>(meshChache[props["mesh"]], loadedMaterials);

	if (props.contains("isWireframe")) meshRenderer->isWireframe = props["isWireframe"];

	return meshRenderer;
}

REGISTER_COMPONENT(MeshRenderer3D)