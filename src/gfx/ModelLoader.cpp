#include "gfx/ModelLoader.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <sstream>

namespace kese {
namespace {

struct ObjIndex {
    int v = -1;
    int vt = -1;
    int vn = -1;
};

ObjIndex parseIndexToken(const std::string& token, int vCount, int vtCount, int vnCount) {
    ObjIndex out;
    int part = 0;
    std::string cur;
    const auto flush = [&]() {
        if (!cur.empty()) {
            const int raw = std::atoi(cur.c_str());
            const int resolved = raw >= 0 ? raw - 1 : -1;   // 负索引在下面按“倒数”解析
            if (part == 0) {
                out.v = raw > 0 ? resolved : (raw < 0 ? vCount + raw : -1);
            } else if (part == 1) {
                out.vt = raw > 0 ? resolved : (raw < 0 ? vtCount + raw : -1);
            } else if (part == 2) {
                out.vn = raw > 0 ? resolved : (raw < 0 ? vnCount + raw : -1);
            }
        }
        cur.clear();
        ++part;
    };
    for (char c : token) {
        if (c == '/') {
            flush();
        } else {
            cur.push_back(c);
        }
    }
    flush();
    return out;
}

glm::vec3 faceNormal(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
    const glm::vec3 n = glm::cross(b - a, c - a);
    const float len = glm::length(n);
    if (len < 1.0e-12f) return glm::vec3(0.0f, 1.0f, 0.0f);
    return n / len;
}

} // namespace

float ModelData::length() const {
    const glm::vec3 s = size();
    return std::max(s.x, std::max(s.y, s.z));
}

bool loadObjModel(const std::string& path, ModelData& out, std::string* error) {
    out = ModelData{};
    std::ifstream file(path);
    if (!file) {
        if (error) *error = "打不开模型文件：" + path;
        return false;
    }

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> uvs;
    ModelMeshData mesh;

    std::string line;
    int lineNo = 0;
    while (std::getline(file, line)) {
        ++lineNo;
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "v") {
            glm::vec3 p(0.0f);
            ss >> p.x >> p.y >> p.z;
            positions.push_back(p);
        } else if (tag == "vn") {
            glm::vec3 n(0.0f, 1.0f, 0.0f);
            ss >> n.x >> n.y >> n.z;
            normals.push_back(n);
        } else if (tag == "vt") {
            glm::vec2 uv(0.0f);
            ss >> uv.x >> uv.y;
            uvs.push_back(uv);
        } else if (tag == "f") {
            std::vector<ObjIndex> face;
            std::string token;
            while (ss >> token) {
                const ObjIndex idx = parseIndexToken(token, static_cast<int>(positions.size()),
                                                    static_cast<int>(uvs.size()),
                                                    static_cast<int>(normals.size()));
                if (idx.v < 0 || idx.v >= static_cast<int>(positions.size())) {
                    if (error) {
                        *error = "第 " + std::to_string(lineNo) + " 行面索引越界：" + token;
                    }
                    return false;
                }
                face.push_back(idx);
            }
            if (face.size() < 3) continue;
            // 扇形三角化；缺法线时用面法线，保证低模也有正确明暗
            for (size_t k = 1; k + 1 < face.size(); ++k) {
                const ObjIndex tri[3] = {face[0], face[k], face[k + 1]};
                glm::vec3 p[3];
                glm::vec3 n[3];
                glm::vec2 uv[3];
                for (int i = 0; i < 3; ++i) {
                    p[i] = positions[static_cast<size_t>(tri[i].v)];
                    n[i] = (tri[i].vn >= 0 && tri[i].vn < static_cast<int>(normals.size()))
                               ? normals[static_cast<size_t>(tri[i].vn)]
                               : glm::vec3(0.0f);
                    uv[i] = (tri[i].vt >= 0 && tri[i].vt < static_cast<int>(uvs.size()))
                                ? uvs[static_cast<size_t>(tri[i].vt)]
                                : glm::vec2(0.0f);
                }
                if (glm::dot(n[0], n[0]) < 1.0e-12f) {
                    const glm::vec3 fn = faceNormal(p[0], p[1], p[2]);
                    n[0] = n[1] = n[2] = fn;
                }
                for (int i = 0; i < 3; ++i) {
                    ModelVertex vtx;
                    vtx.pos = p[i];
                    const float nl = glm::length(n[i]);
                    vtx.normal = nl > 1.0e-6f ? n[i] / nl : glm::vec3(0.0f, 1.0f, 0.0f);
                    vtx.uv = uv[i];
                    mesh.vertices.push_back(vtx);
                }
                ++out.triangleCount;
            }
        }
    }

    if (mesh.vertices.empty()) {
        if (error) *error = "模型里没有可用三角面：" + path;
        return false;
    }
    for (size_t i = 0; i < mesh.vertices.size(); ++i) mesh.indices.push_back(static_cast<uint32_t>(i));

    glm::vec3 mn(std::numeric_limits<float>::max());
    glm::vec3 mx(-std::numeric_limits<float>::max());
    for (const ModelVertex& v : mesh.vertices) {
        mn = glm::min(mn, v.pos);
        mx = glm::max(mx, v.pos);
    }
    out.boundsMin = mn;
    out.boundsMax = mx;
    out.meshes.push_back(std::move(mesh));
    out.name = path;
    return out.valid();
}

void normalizeModel(ModelData& model) {
    if (!model.valid()) return;
    const glm::vec3 center = (model.boundsMin + model.boundsMax) * 0.5f;
    const float len = model.length();
    const float scale = len > 1.0e-6f ? 1.0f / len : 1.0f;
    for (ModelMeshData& mesh : model.meshes) {
        for (ModelVertex& v : mesh.vertices) {
            v.pos = (v.pos - center) * scale;
        }
    }
    model.boundsMin = (model.boundsMin - center) * scale;
    model.boundsMax = (model.boundsMax - center) * scale;
    model.normalized = true;
}

} // namespace kese
