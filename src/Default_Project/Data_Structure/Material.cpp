#include "Material.h"

void Material::Use() {
	glUseProgram(shaderProgram);

	for (const auto& pair : boolUniforms) {
		if (pair.second.loc != -1) glUniform1i(pair.second.loc, pair.second.value);
	}

	for (const auto& pair : intUniforms) {
		if (pair.second.loc != -1) glUniform1i(pair.second.loc, pair.second.value);
	}

	for (const auto& pair : floatUniforms) {
		if (pair.second.loc != -1) glUniform1f(pair.second.loc, pair.second.value);
	}

	for (const auto& pair : vec2Uniforms) {
		if (pair.second.loc != -1) glUniform2f(pair.second.loc, pair.second.value.x, pair.second.value.y);
	}

	for (const auto& pair : vec3Uniforms) {
		if (pair.second.loc != -1) glUniform3f(pair.second.loc, pair.second.value.x, pair.second.value.y, pair.second.value.z);
	}

	for (const auto& pair : vec4Uniforms) {
		if (pair.second.loc != -1) glUniform4f(pair.second.loc, pair.second.value.x, pair.second.value.y, pair.second.value.z, pair.second.value.w);
	}

	GLuint texUnit = 0;
	bool hasValidTexture = false;

	for (const auto& pair : textureUniforms) {
		if (pair.second.value == nullptr || pair.second.loc == -1) continue;

		pair.second.value->Bind(texUnit);
		glUniform1i(pair.second.loc, texUnit);
		texUnit++;
		hasValidTexture = true;
	}

	if (useTextureLoc != -1) {
		glUniform1i(useTextureLoc, hasValidTexture ? 1 : 0);
	}
}

void Material::SetBool(const string& name, bool value) {
	auto it = boolUniforms.find(name);
	if (it != boolUniforms.end()) it->second.value = value;
	else boolUniforms[name] = { glGetUniformLocation(shaderProgram, name.c_str()), value };
}

void Material::SetInt(const string& name, int value) {
	auto it = intUniforms.find(name);
	if (it != intUniforms.end()) it->second.value = value;
	else intUniforms[name] = { glGetUniformLocation(shaderProgram, name.c_str()), value };
}

void Material::SetFloat(const string& name, float value) {
	auto it = floatUniforms.find(name);
	if (it != floatUniforms.end()) it->second.value = value;
	else floatUniforms[name] = { glGetUniformLocation(shaderProgram, name.c_str()), value };
}

void Material::SetVec2(const string& name, const vec2& value) {
	auto it = vec2Uniforms.find(name);
	if (it != vec2Uniforms.end()) it->second.value = value;
	else vec2Uniforms[name] = { glGetUniformLocation(shaderProgram, name.c_str()), value };
}

void Material::SetVec3(const string& name, const vec3& value) {
	auto it = vec3Uniforms.find(name);
	if (it != vec3Uniforms.end()) it->second.value = value;
	else vec3Uniforms[name] = { glGetUniformLocation(shaderProgram, name.c_str()), value };
}

void Material::SetVec4(const string& name, const vec4& value) {
	auto it = vec4Uniforms.find(name);
	if (it != vec4Uniforms.end()) it->second.value = value;
	else vec4Uniforms[name] = { glGetUniformLocation(shaderProgram, name.c_str()), value };
}

void Material::SetTexture(const string& name, Texture* texture) {
	if (texture == nullptr) {
		textureUniforms.erase(name);
		return;
	}
	auto it = textureUniforms.find(name);
	if (it != textureUniforms.end()) it->second.value = texture;
	else textureUniforms[name] = { glGetUniformLocation(shaderProgram, name.c_str()), texture };
}

bool Material::GetBool(const string& name) {
	auto it = boolUniforms.find(name);
	return (it != boolUniforms.end()) ? it->second.value : false;
}

int Material::GetInt(const string& name) {
	auto it = intUniforms.find(name);
	return (it != intUniforms.end()) ? it->second.value : 0;
}

float Material::GetFloat(const string& name) {
	auto it = floatUniforms.find(name);
	return (it != floatUniforms.end()) ? it->second.value : 0.0f;
}

vec2 Material::GetVec2(const string& name) {
	auto it = vec2Uniforms.find(name);
	return (it != vec2Uniforms.end()) ? it->second.value : vec2(0.0f);
}

vec3 Material::GetVec3(const string& name) {
	auto it = vec3Uniforms.find(name);
	return (it != vec3Uniforms.end()) ? it->second.value : vec3(0.0f);
}

vec4 Material::GetVec4(const string& name) {
	auto it = vec4Uniforms.find(name);
	return (it != vec4Uniforms.end()) ? it->second.value : vec4(1.0f);
}

Texture* Material::GetTexture(const string& name) {
	auto it = textureUniforms.find(name);
	return (it != textureUniforms.end()) ? it->second.value : nullptr;
}