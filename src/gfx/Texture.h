#pragma once
#include <glad/glad.h>
#include <cstdint>
#include <string>
#include <vector>

namespace kese {

// CPU 侧图像（RGBA8，行 0 在上），解码不依赖 GL 上下文
struct ImageData {
    int width = 0;
    int height = 0;
    int channels = 0;
    std::vector<unsigned char> pixels;

    bool valid() const { return width > 0 && height > 0 && !pixels.empty(); }
};

// PNG / JPG / TGA 解码（stb_image，public domain）
bool loadImageFile(const std::string& path, ImageData& out, std::string* error = nullptr);

// GL 贴图：白色 1x1 作为“无贴图”时的默认采样，保证旧平色路径完全不变
class Texture {
public:
    bool createFromImage(const ImageData& image, bool nearest = false, bool mipmap = false);
    bool createWhite();
    void destroy();
    GLuint id() const { return mId; }
    int width() const { return mWidth; }
    int height() const { return mHeight; }
    bool valid() const { return mId != 0; }

private:
    GLuint mId = 0;
    int mWidth = 0;
    int mHeight = 0;
};

} // namespace kese
