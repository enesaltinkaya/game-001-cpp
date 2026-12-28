#pragma once

namespace engine {
struct Texture {
    utils::Image image;
    utils::String name;
    void* backendImg;
    int id;  // also poolIndex into global vulkan texture array
    bool nearest;
    u32 refCount;
};

// Primary lookup: returns existing texture, or tries to load from pak by name, or nullptr.
Texture* getTextureByName(const char* name);
Texture* getTextureById(u32 id);

// For embedded glTF textures (data not in paks).  Pass genMips = false for
// textures that already carry their own mip chain (KTX2 with tile-local mips).
Texture* createTextureFromData(const char* name, const u8* data, u64 size, const char* mime, bool nonColor,
                               bool genMips = true);

// For generated raw RGBA8 pixels (no PNG round trip).
Texture* createTextureFromRgba(const char* name, const u8* rgba, u32 width, u32 height, bool nonColor);

// Removes a runtime texture from the manager's name/id maps and hands it to the
// caller (render thread only).  Used for runtime-generated textures that are
// evicted under memory pressure (impostor atlases): the caller retires the
// bindless pool slot and frees the texture via textureManagerFreeDetached.
// Returns nullptr when the id is unknown.
Texture* textureManagerDetach(u32 id);

// Destroys a texture returned by textureManagerDetach: releases its GPU image,
// its name and the struct itself.  Render thread only.
void textureManagerFreeDetached(Texture* texture);

void textureManagerInit();
void textureManagerDestroy();
}  // namespace engine
