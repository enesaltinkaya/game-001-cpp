#pragma once

#include "ecs/system/System.h"

namespace engine {
/* WoW-style occlusion silhouette.
 *
 * Runs after the composite pass and re-draws the scenes' silhouette entities
 * (see rendererSetSilhouetteEntity) into the composite color buffer.  Its
 * pipeline uses a reversed depth test (LESS on reverse-Z: the fragment is
 * farther than the stored depth), so only fragments hidden behind geometry
 * pass, and they write flat black over the occluder.  Visible fragments keep
 * their normal shaded pixel because they fail the reversed test. */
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
