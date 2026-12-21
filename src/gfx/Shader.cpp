#include "gfx/Shader.h"
#include "core/Log.h"
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>
#include <glm/gtc/type_ptr.hpp>

namespace kese {
namespace {

std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        logError("无法打开文件：%s", path.string().c_str());
        return {};
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// 处理 #include "file.glsl"，路径相对于当前着色器所在目录
std::string resolveIncludes(const std::string& source, const std::filesystem::path& dir, int depth) {
    if (depth > 4) {
        logError("着色器 include 嵌套过深：%s", dir.string().c_str());
        return source;
    }
    std::istringstream input(source);
    std::ostringstream output;
    std::string line;
    while (std::getline(input, line)) {
        std::string trimmed = line;
        const size_t first = trimmed.find_first_not_of(" \t");
        if (first != std::string::npos) trimmed = trimmed.substr(first);
        if (trimmed.rfind("#include \"", 0) == 0) {
            const size_t begin = trimmed.find('"') + 1;
            const size_t end = trimmed.find('"', begin);
            if (end != std::string::npos) {
                const std::string name = trimmed.substr(begin, end - begin);
                const auto path = dir / name;
                const std::string included = readFile(path);
                output << resolveIncludes(included, path.parent_path(), depth + 1) << "\n";
                continue;
            }
        }
        output << line << "\n";
    }
    return output.str();
}

GLuint compile(GLenum type, const std::string& source, const std::string& tag) {
    const GLuint shader = glCreateShader(type);
    const char* src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(static_cast<size_t>(len > 1 ? len : 1));
        glGetShaderInfoLog(shader, len, nullptr, log.data());
        logError("着色器编译失败 [%s]\n%s", tag.c_str(), log.data());
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

} // namespace

bool Shader::loadFromFiles(const std::string& vertexPath, const std::string& fragmentPath) {
    destroy();
    const std::filesystem::path vsPath(vertexPath);
    std::string vsSource = resolveIncludes(readFile(vsPath), vsPath.parent_path(), 0);
    std::string fsPathStr = fragmentPath;
    const std::filesystem::path fsPath(fragmentPath);
    std::string fsSource = resolveIncludes(readFile(fsPath), fsPath.parent_path(), 0);

    const std::string tag = vsPath.filename().string() + " + " + fsPath.filename().string();
    if (vsSource.empty() || fsSource.empty()) return false;

    const GLuint vs = compile(GL_VERTEX_SHADER, vsSource, tag);
    if (!vs) return false;
    const GLuint fs = compile(GL_FRAGMENT_SHADER, fsSource, tag);
    if (!fs) {
        glDeleteShader(vs);
        return false;
    }

    const GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(static_cast<size_t>(len > 1 ? len : 1));
        glGetProgramInfoLog(program, len, nullptr, log.data());
        logError("着色器链接失败 [%s]\n%s", tag.c_str(), log.data());
        glDeleteProgram(program);
        return false;
    }

    mId = program;
    mUniforms.clear();
    logInfo("着色器就绪：%s", tag.c_str());
    return true;
}

void Shader::destroy() {
    if (mId) glDeleteProgram(mId);
    mId = 0;
    mUniforms.clear();
}

void Shader::use() const { glUseProgram(mId); }

GLint Shader::uniform(const char* name) {
    auto it = mUniforms.find(name);
    if (it != mUniforms.end()) return it->second;
    const GLint loc = glGetUniformLocation(mId, name);
    mUniforms.emplace(name, loc);
    return loc;
}

void Shader::setInt(const char* name, int v) { glUniform1i(uniform(name), v); }
void Shader::setFloat(const char* name, float v) { glUniform1f(uniform(name), v); }
void Shader::setVec2(const char* name, const glm::vec2& v) { glUniform2fv(uniform(name), 1, glm::value_ptr(v)); }
void Shader::setVec3(const char* name, const glm::vec3& v) { glUniform3fv(uniform(name), 1, glm::value_ptr(v)); }
void Shader::setVec4(const char* name, const glm::vec4& v) { glUniform4fv(uniform(name), 1, glm::value_ptr(v)); }
void Shader::setMat4(const char* name, const glm::mat4& m) {
    glUniformMatrix4fv(uniform(name), 1, GL_FALSE, glm::value_ptr(m));
}

} // namespace kese
