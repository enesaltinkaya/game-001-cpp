#include "azgaar/AzgaarAgents.h"

#include "ecs/Ecs.h"
#include "ecs/system/camera/CameraComponent.h"
#include "ecs/system/camera/CameraSystem.h"
#include "ecs/system/window/WindowSystem.h"
#include "rmlui/wrapper/src/crmlui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace game {
namespace {

void* document = nullptr;
void* model = nullptr;

float labelX[AZGAAR_AGENT_LABEL_CAP];
float labelY[AZGAAR_AGENT_LABEL_CAP];
float labelAlpha[AZGAAR_AGENT_LABEL_CAP];
char* labelText[AZGAAR_AGENT_LABEL_CAP];
char labelTextBuffer[AZGAAR_AGENT_LABEL_CAP][256];

struct LabelCandidate {
    u32 index;
    u32 priority;
    u32 sourceId;
    float distance;
    float screenX;
    float screenY;
};

}  // namespace

void AzgaarAgentGuiSystem::added() {
    document = rmlNewDocument("gui/azgaarAgents/agents.html");
    model = rmlCreateModel("azgaarAgents");
    for (u32 i = 0; i < AZGAAR_AGENT_LABEL_CAP; ++i) {
        labelX[i] = -1000.0f;
        labelY[i] = -1000.0f;
        labelAlpha[i] = 0.0f;
        labelText[i] = labelTextBuffer[i];
        labelTextBuffer[i][0] = '\0';

        char name[16];
        std::snprintf(name, sizeof(name), "a%uX", i);
        rmlBindFloat(model, name, &labelX[i]);
        std::snprintf(name, sizeof(name), "a%uY", i);
        rmlBindFloat(model, name, &labelY[i]);
        std::snprintf(name, sizeof(name), "a%uA", i);
        rmlBindFloat(model, name, &labelAlpha[i]);
        std::snprintf(name, sizeof(name), "a%uT", i);
        rmlBindCharPointer(model, name, &labelText[i]);
    }
    rmlLoadDocument(document);
    rmlShowDocumentWithoutFocus(document);
}

void AzgaarAgentGuiSystem::removed() {
    if (document) rmlUnloadDocument(document);
    if (model) rmlUnloadModel(model);
    document = nullptr;
    model = nullptr;
}

void AzgaarAgentGuiSystem::update() {
    for (u32 i = 0; i < AZGAAR_AGENT_LABEL_CAP; ++i) {
        labelX[i] = -1000.0f;
        labelY[i] = -1000.0f;
        labelAlpha[i] = 0.0f;
        labelTextBuffer[i][0] = '\0';
    }

    // Fetch the full debug resident bound before applying the eight-label
    // distance/priority selection; a normal-sized fetch can starve later labels.
    AzgaarAgentLabel labels[AZGAAR_AGENT_MAX_RESIDENT_DEBUG];
    const u32 labelCount = azgaarAgentsGetLabels(labels, AZGAAR_AGENT_MAX_RESIDENT_DEBUG);
    engine::Entity* cameraEntity = engine::cameraGetEntity();
    engine::Camera* camera = cameraEntity
                                 ? getComponent(cameraEntity->scene, engine::Camera, cameraEntity->id)
                                 : nullptr;
    if (camera && engine::window.width > 0 && engine::window.height > 0) {
        double anchor[3] = {};
        if (camera->worldAnchorValid) {
            for (u32 c = 0; c < 3u; ++c) anchor[c] = camera->worldAnchorAbs[c];
        } else {
            for (u32 c = 0; c < 3u; ++c) {
                anchor[c] = static_cast<double>(camera->cameraUbo.worldAnchor[c]) +
                            static_cast<double>(camera->cameraUbo.worldAnchorResidual[c]);
            }
        }

        std::vector<LabelCandidate> candidates;
        candidates.reserve(labelCount);
        for (u32 i = 0; i < labelCount; ++i) {
            const AzgaarAgentLabel& label = labels[i];
            vec4 relative = {static_cast<float>(label.position[0] - anchor[0]),
                             static_cast<float>(label.position[1] - anchor[1]),
                             static_cast<float>(label.position[2] - anchor[2]),
                             1.0f};
            vec4 clip;
            glm_mat4_mulv(camera->cameraUbo.viewProjectionNoJitterRender, relative, clip);
            if (clip[3] <= 0.0f) continue;
            const float ndcX = clip[0] / clip[3];
            const float ndcY = clip[1] / clip[3];
            if (ndcX < -1.0f || ndcX > 1.0f || ndcY < -1.0f || ndcY > 1.0f) continue;

            LabelCandidate candidate = {};
            candidate.index = i;
            candidate.priority = label.priority;
            candidate.sourceId = label.sourceId;
            candidate.distance = label.distance;
            candidate.screenX = (ndcX * 0.5f + 0.5f) * static_cast<float>(engine::window.width);
            candidate.screenY = (0.5f - ndcY * 0.5f) * static_cast<float>(engine::window.height);
            candidates.push_back(candidate);
        }
        std::sort(candidates.begin(), candidates.end(), [](const LabelCandidate& a,
                                                            const LabelCandidate& b) {
            if (a.priority != b.priority) return a.priority < b.priority;
            if (a.distance != b.distance) return a.distance < b.distance;
            return a.sourceId < b.sourceId;
        });

        const u32 count = static_cast<u32>(std::min<size_t>(candidates.size(),
                                                             AZGAAR_AGENT_LABEL_CAP));
        for (u32 i = 0; i < count; ++i) {
            const LabelCandidate& candidate = candidates[i];
            const AzgaarAgentLabel& label = labels[candidate.index];
            labelX[i] = candidate.screenX - 80.0f;
            labelY[i] = candidate.screenY;
            labelAlpha[i] = std::clamp((AZGAAR_AGENT_STREAM_RADIUS_M - label.distance) / 100.0f,
                                       0.0f,
                                       1.0f);
            std::snprintf(labelTextBuffer[i], sizeof(labelTextBuffer[i]), "%s", label.text);
        }
    }
    if (model) rmlUpdateDirtyAll(model);
}

}  // namespace game
