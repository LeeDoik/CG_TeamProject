#pragma once
#include "Texture.h"
#include <unordered_map>
#include <string>
#include <gl/glew.h>
#include <gl/glm/glm.hpp>
using namespace std;
using namespace glm;

class Material {
private:
	template <typename T>
	struct UniformEntry {
		GLint loc = -1;
		T value{};
	};

	GLint useTextureLoc = -1;

public:
	GLuint shaderProgram;

	// 타입별 Uniform 변수 + 캐싱된 location 저장
	unordered_map<string, UniformEntry<bool>> boolUniforms;
	unordered_map<string, UniformEntry<int>> intUniforms;
	unordered_map<string, UniformEntry<float>> floatUniforms;
	unordered_map<string, UniformEntry<vec2>> vec2Uniforms;
	unordered_map<string, UniformEntry<vec3>> vec3Uniforms;
	unordered_map<string, UniformEntry<vec4>> vec4Uniforms;
	unordered_map<string, UniformEntry<Texture*>> textureUniforms;

	// Pass 제어 변수
	bool isOutline = false;

	Material(GLuint programID) : shaderProgram(programID) {
		useTextureLoc = glGetUniformLocation(shaderProgram, "useTexture");
		SetVec4("tColor", vec4(1.0f, 1.0f, 1.0f, 1.0f));
	}

	void Use();

	void SetBool(const string& name, bool value);
	void SetInt(const string& name, int value);
	void SetFloat(const string& name, float value);
	void SetVec2(const string& name, const vec2& value);
	void SetVec3(const string& name, const vec3& value);
	void SetVec4(const string& name, const vec4& value);
	void SetTexture(const string& name, Texture* texture);

	bool GetBool(const string& name);
	int GetInt(const string& name);
	float GetFloat(const string& name);
	vec2 GetVec2(const string& name);
	vec3 GetVec3(const string& name);
	vec4 GetVec4(const string& name);
	Texture* GetTexture(const string& name);
};