#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>

namespace kese {

// 与 Mesh::Vertex 同布局（pos / normal / uv），但刻意不依赖 glad：
// 这样模型解析可以在没有 GL 上下文的自检里跑。
struct ModelVertex {
    glm::vec3 pos{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
};

// 一个可上传的子网格（OBJ 没有材质分组时只有 1 个）
struct ModelMeshData {
    std::vector<ModelVertex> vertices;
    std::vector<uint32_t> indices;
};

// CPU 侧模型数据：解析结果 + 归一化后的包围盒
struct ModelData {
    std::string name;
    std::vector<ModelMeshData> meshes;
    glm::vec3 boundsMin{0.0f};
    glm::vec3 boundsMax{0.0f};
    int triangleCount = 0;
    bool normalized = false;   // 是否已按最长轴缩放到 1（模型轴心对齐原点）

    bool valid() const { return triangleCount > 0 && !meshes.empty(); }
    glm::vec3 size() const { return boundsMax - boundsMin; }
    float length() const;
};

// 解析 Wavefront OBJ：v / vn / vt / f（含负索引与多边形扇形三角化）。
// 缺法线时按面法线补齐；缺 UV 时给 (0,0)。texture 只用到顶点位置/法线。
bool loadObjModel(const std::string& path, ModelData& out, std::string* error = nullptr);

// 把模型平移到包围盒中心，并把最长轴缩放到 1（武器长度归一化，摆位与换枪不用逐把调尺度）
void normalizeModel(ModelData& model);

} // namespace kese
