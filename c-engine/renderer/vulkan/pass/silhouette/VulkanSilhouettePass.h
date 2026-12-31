#pragma once

#include "ecs/system/System.h"

namespace engine {
/* WoW-style occlusion silhouette with a majority-occlusion gate.
 *
 * Runs after the composite pass and re-draws the scenes' silhouette entities
 * (see rendererSetSilhouetteEntity) into the composite color buffer. An
 * entity-only depth pre-pass and a GPU reduction measure how much of the
 * registered geometry is hidden by scene depth. Hidden fragments write flat
 * black over the occluder only when strictly more than half of the projected
 * geometry is occluded; visible fragments keep their normal shaded pixel. */
class VulkanSilhouettePass : public System {
public:
    VulkanSilhouettePass();
    void added() override;
    void removed() override;
    void preUpdate() override;
    void update() override;
    void postUpdate() override;
};

extern VulkanSilhouettePass vulkanSilhouettePass;
}  // namespace engine
