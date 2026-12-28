#include "TextureManager.h"
#include "renderer/Renderer.h"

namespace engine {
static std::unordered_map<std::string, Texture*> textureMap;
static std::unordered_map<u32, Texture*> textureIdMap;
static utils::Thread textureLock = {.mutex = PTHREAD_MUTEX_INITIALIZER};

struct TextureCreateInfo {
    const char* path = nullptr;
    const u8* data = nullptr;
    u64 size = 0;
    const char* mime = nullptr;
    const char* name = nullptr;
    bool nonColor = false;
    bool genMips = true;
};

#define createTexture(...) internalCreateTexture(TextureCreateInfo{__VA_ARGS__})

static Texture* internalCreateTexture(TextureCreateInfo info) {
    const char* key = info.path ? info.path : info.name;
    // debug("loading texture: %s", info.path);

    // Check if already loaded
    utils::threadLock(&textureLock);
    auto it = textureMap.find(key);
    if (it != textureMap.end()) {
        Texture* existing = it->second;
        existing->refCount++;
        utils::threadUnlock(&textureLock);
        return existing;
    }

    // Reserve slot so other threads see this key is being loaded
    Texture* texture = new Texture{};
    textureMap[key] = texture;
    utils::threadUnlock(&textureLock);

    // Heavy work: decode image + GPU upload (no lock needed)
    if (info.path) {
        texture->image = utils::imageLoad(info.path);
        utils::stringPrintf(&texture->name, info.path);
    } else {
        texture->image = utils::imageLoadFromData(info.data, info.size, info.mime);
        utils::stringPrintf(&texture->name, info.name);
    }

    rendererUploadTexture(texture, info.nonColor, info.genMips);

    // Register by id
    utils::threadLock(&textureLock);
    if (textureIdMap.contains(texture->id)) {
        utils::terminate("textureId %d for \"%s\" exists", texture->id, key);
    }

    textureIdMap[texture->id] = texture;
    texture->refCount++;
    utils::threadUnlock(&textureLock);

    return texture;
}

Texture* getTextureByName(const char* name) {
    utils::threadLock(&textureLock);
    auto it = textureMap.find(name);
    if (it != textureMap.end()) {
        Texture* t = it->second;
        utils::threadUnlock(&textureLock);
        return t;
    }
    utils::threadUnlock(&textureLock);

    // Try loading from pak.  KTX2 files carry their own mip chain (ignored by
    // the loader when present); PNG/JPG files do not, so let the upload
    // generate one — without it every minified PNG (the grass-card textures)
    // point-samples its base level and shimmers.
    if (utils::dataManagerFileExists(name)) {
        return createTexture(.path = name, .genMips = 1);
    }

    return nullptr;
}

Texture* getTextureById(u32 id) {
    utils::threadLock(&textureLock);
    auto it = textureIdMap.find(id);
    Texture* t = it != textureIdMap.end() ? it->second : nullptr;
    utils::threadUnlock(&textureLock);
    return t;
}

Texture* createTextureFromData(const char* name,
                                const u8* data,
                                u64 size,
                                const char* mime,
                                bool nonColor,
                                bool genMips) {
    return createTexture(.data     = data,
                         .size     = size,
                         .mime     = mime,
                         .name     = name,
                         .nonColor = nonColor,
                         .genMips  = genMips);
}

Texture* createTextureFromRgba(const char* name,
                               const u8* rgba,
                               u32 width,
                               u32 height,
                               bool nonColor) {
    if (!name || !rgba || width == 0 || height == 0) return nullptr;

    utils::threadLock(&textureLock);
    auto it = textureMap.find(name);
    if (it != textureMap.end()) {
        Texture* existing = it->second;
        existing->refCount++;
        utils::threadUnlock(&textureLock);
        return existing;
    }

    // Reserve slot so other threads see this key is being loaded
    Texture* texture = new Texture{};
    textureMap[name] = texture;
    utils::threadUnlock(&textureLock);

    const u64 size      = static_cast<u64>(width) * height * 4u;
    texture->image      = {};
    texture->image.data = malloc(size);
    if (!texture->image.data) {
        utils::threadLock(&textureLock);
        textureMap.erase(name);
        utils::threadUnlock(&textureLock);
        delete texture;
        return nullptr;
    }
    memcpy(texture->image.data, rgba, size);
    texture->image.size     = size;
    texture->image.width    = static_cast<int>(width);
    texture->image.height   = static_cast<int>(height);
    texture->image.channels = 4;
    texture->image.depth    = 1;
    texture->image.mips     = 1;
    texture->image.isRaw    = true;
    utils::stringPrintf(&texture->name, name);

    rendererUploadTexture(texture, nonColor, true);

    utils::threadLock(&textureLock);
    if (textureIdMap.contains(texture->id)) {
        utils::terminate("textureId %d for \"%s\" exists", texture->id, name);
    }
    textureIdMap[texture->id] = texture;
    texture->refCount++;
    utils::threadUnlock(&textureLock);

    return texture;
}

Texture* textureManagerDetach(u32 id) {
    utils::threadLock(&textureLock);
    auto it = textureIdMap.find(id);
    if (it == textureIdMap.end()) {
        utils::threadUnlock(&textureLock);
        return nullptr;
    }
    Texture* texture = it->second;
    textureIdMap.erase(it);
    for (auto nameIt = textureMap.begin(); nameIt != textureMap.end(); ++nameIt) {
        if (nameIt->second == texture) {
            textureMap.erase(nameIt);
            break;
        }
    }
    utils::threadUnlock(&textureLock);
    return texture;
}

void textureManagerFreeDetached(Texture* texture) {
    if (!texture) return;
    rendererDestroyTexture(texture);
    utils::stringDestroy(&texture->name);
    delete texture;
}

void textureManagerDestroy(void) {
    for (const auto& entry : textureMap) {
        Texture* texture = entry.second;
        rendererDestroyTexture(texture);
        utils::stringDestroy(&texture->name);
        delete texture;
    }
}

static void loadTextureWork(void* arg) {
    const char* path  = static_cast<const char*>(arg);
    createTexture(.path = path, .genMips = 0);
}

void textureManagerInit() {
    double elapsed = utils::elapsedBegin();

    std::vector<utils::String> ktxFiles = utils::dataManagerListFiles(".ktx2");
    utils::info("textureManager: found %d ktx2 files in paks", static_cast<i32>(ktxFiles.size()));

    for (i32 i = 0, s = static_cast<i32>(ktxFiles.size()); i < s; i++) {
        utils::threadPoolAddWork(NULL, loadTextureWork, ktxFiles[i].data);
    }

    utils::threadPoolWait(NULL);

    for (i32 i = 0, s = static_cast<i32>(ktxFiles.size()); i < s; i++) {
        utils::stringDestroy(&ktxFiles[i]);
    }

    elapsed = utils::elapsedEnd(elapsed);
    utils::info("textureManager: preloaded %d textures in %.02f ms", static_cast<i32>(textureMap.size()), elapsed);
}
}  // namespace engine
