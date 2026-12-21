#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>

namespace kese {

// GLSL 程序封装：支持 #include "xxx.glsl"，uniform 位置按名字缓存
class Shader {
public:
    bool loadFromFiles(const std::string& vertexPath, const std::string& fragmentPath);
    void destroy();

    void use() const;
    GLuint id() const { return mId; }
    bool valid() const { return mId != 0; }

    GLint uniform(const char* name);
    void setInt(const char* name, int v);
    void setFloat(const char* name, float v);
    void setVec2(const char* name, const glm::vec2& v);
    void setVec3(const char* name, const glm::vec3& v);
    void setVec4(const char* name, const glm::vec4& v);
    void setMat4(const char* name, const glm::mat4& m);

private:
    GLuint mId = 0;
    std::unordered_map<std::string, GLint> mUniforms;
};

} // namespace kese
