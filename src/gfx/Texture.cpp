#include "gfx/Texture.h"

#include "core/Log.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

namespace kese {

bool loadImageFile(const std::string& path, ImageData& out, std::string* error) {
    out = ImageData{};
    int w = 0;
    int h = 0;
    int comp = 0;
    // 强制 4 通道：图标是带透明通道的 PNG，统一成 RGBA 便于上传
    stbi_uc* data = stbi_load(path.c_str(), &w, &h, &comp, 4);
    if (!data) {
        if (error) *error = std::string("贴图解码失败：") + path + "（" + stbi_failure_reason() + "）";
        return false;
    }
    out.width = w;
    out.height = h;
    out.channels = 4;
    out.pixels.assign(data, data + static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    stbi_image_free(data);
    return out.valid();
}

bool Texture::createFromImage(const ImageData& image, bool nearest, bool mipmap) {
    if (!image.valid()) return false;
    destroy();
    glGenTextures(1, &mId);
    glBindTexture(GL_TEXTURE_2D, mId);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.width, image.height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 image.pixels.data());
    // 调色板贴图（3–6 px 宽）必须最近邻采样，线性过滤会把相邻色块糊在一起
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    nearest ? GL_NEAREST : (mipmap ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
    if (mipmap && !nearest) {
        // V1.10.39：武器图集缩小采样用 mipmap，否则细纹在远处会闪烁
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    mWidth = image.width;
    mHeight = image.height;
    return mId != 0;
}

bool Texture::createWhite() {
    destroy();
    const unsigned char white[4] = {255, 255, 255, 255};
    glGenTextures(1, &mId);
    glBindTexture(GL_TEXTURE_2D, mId);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    mWidth = 1;
    mHeight = 1;
    return mId != 0;
}

void Texture::destroy() {
    if (mId) glDeleteTextures(1, &mId);
    mId = 0;
    mWidth = 0;
    mHeight = 0;
}

} // namespace kese
