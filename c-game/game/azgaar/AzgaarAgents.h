#pragma once

#include "azgaar/AzgaarJourney.h"
#include "ecs/system/System.h"

namespace game {

constexpr u32 AZGAAR_AGENT_MAX_RESIDENT = 24u;
// Debug mode retains every deferred marker/good placeholder. The reference
// map has 408 markers and 71 goods; 512 also leaves room for existing agents.
constexpr u32 AZGAAR_AGENT_MAX_RESIDENT_DEBUG = 512u;
constexpr u32 AZGAAR_AGENT_MAX_RENDERED = 8u;
constexpr u32 AZGAAR_AGENT_LABEL_CAP = 8u;
constexpr float AZGAAR_AGENT_STREAM_RADIUS_M = 512.0f;

struct AzgaarAgentLabel {
    double position[3];
    float distance;
    u32 sourceId;
    u32 priority;
    char text[256];
};

// Returns the current streamed label snapshots, copied into out. The snapshots
// are replaced by the agent system's next update; no pointers into agent storage
// are exposed to the GUI.
u32 azgaarAgentsGetLabels(AzgaarAgentLabel* out, u32 cap);

class AzgaarAgentsSystem : public engine::System {
public:
    AzgaarAgentsSystem();
    void added() override;
    void removed() override;
    void update() override;
};

class AzgaarAgentGuiSystem : public engine::System {
public:
    AzgaarAgentGuiSystem();
    void added() override;
    void removed() override;
    void update() override;
};

extern AzgaarAgentsSystem azgaarAgentsSystem;
extern AzgaarAgentGuiSystem azgaarAgentGui;

}  // namespace game
