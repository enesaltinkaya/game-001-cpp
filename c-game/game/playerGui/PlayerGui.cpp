#include "PlayerGui.h"
#include "Utils.h"
#include "azgaar/AzgaarWorld.h"
#include "loadingAzgaar/LoadingAzgaar.h"
#include "ecs/system/System.h"
#include "player/Player.h"
#include "renderer/gui/rmlui/GuiManagerRmlUi.h"
#include "rmlui/wrapper/src/crmlui.h"
#include <cmath>
#include <cfloat>

namespace game {

PlayerGui playerGui;

PlayerGui::PlayerGui() : engine::System("playerGui") {}

static void* document;
static void* model;
static float posX, posY, posZ;

// One stable char* per text row (RMLUI binds the pointer, the buffer stays).
static char* cellText;
static char  cellTextBuf[32];
static char* heightText;
static char  heightTextBuf[64];
static char* biomeText;
static char  biomeTextBuf[64];
static char* climateText;
static char  climateTextBuf[96];
static char* zoneText;
static char  zoneTextBuf[128];
static char* burgText;
static char  burgTextBuf[128];

static const char* burgGroupNames[AZGAAR_BURG_GROUP_COUNT] = {
    "capital", "city", "town", "village", "hamlet",
    "fort", "monastery", "caravanserai", "trading post",
};

static void worldToMap(const AzgaarWorld* world, float wx, float wz, float* outMapX, float* outMapY) {
    *outMapX = ((-wx) / static_cast<float>(world->metersPerPixel)) + static_cast<float>(world->widthPx) * 0.5f;
    *outMapY = ((-wz) / static_cast<float>(world->metersPerPixel)) + static_cast<float>(world->heightPx) * 0.5f;
}

// Closest burg by world-space distance (regardless of footprint, unlike
// azgaarSettlementsNearest) so the panel always shows the nearest town.
static const AzgaarSettlement* nearestBurg(const AzgaarWorld* world, float wx, float wz) {
    const AzgaarSettlement* best = nullptr;
    float bestD2 = FLT_MAX;
    for (const AzgaarSettlement& s : world->settlements) {
        float dx = s.wx - wx;
        float dz = s.wz - wz;
        float d2 = dx * dx + dz * dz;
        if (d2 < bestD2) {
            bestD2 = d2;
            best   = &s;
        }
    }
    return best;
}

void PlayerGui::added() {
    document = rmlNewDocument("gui/player/player.html");
    model    = rmlCreateModel("player");
    cellText   = cellTextBuf;
    heightText = heightTextBuf;
    biomeText  = biomeTextBuf;
    climateText = climateTextBuf;
    zoneText   = zoneTextBuf;
    burgText   = burgTextBuf;

    rmlBindFloat(model, "posX", &posX);
    rmlBindFloat(model, "posY", &posY);
    rmlBindFloat(model, "posZ", &posZ);
    rmlBindCharPointer(model, "cellText", &cellText);
    rmlBindCharPointer(model, "heightText", &heightText);
    rmlBindCharPointer(model, "biomeText", &biomeText);
    rmlBindCharPointer(model, "climateText", &climateText);
    rmlBindCharPointer(model, "zoneText", &zoneText);
    rmlBindCharPointer(model, "burgText", &burgText);

    rmlLoadDocument(document);
    rmlShowDocument(document);
}

void PlayerGui::removed() {
    rmlUnloadDocument(document);
    rmlUnloadModel(model);
    document = nullptr;
}

void PlayerGui::update() {
    static double lastShown;
    double now = utils::millies();
    if (now <= lastShown + 50) return;

    vec3 pos;
    if (!playerGetPosition(pos)) return;

    posX = pos[0];
    posY = pos[1];
    posZ = pos[2];

    snprintf(cellTextBuf, sizeof(cellTextBuf), "n/a");
    snprintf(heightTextBuf, sizeof(heightTextBuf), "n/a");
    snprintf(biomeTextBuf, sizeof(biomeTextBuf), "n/a");
    snprintf(climateTextBuf, sizeof(climateTextBuf), "n/a");
    snprintf(zoneTextBuf, sizeof(zoneTextBuf), "n/a");
    snprintf(burgTextBuf, sizeof(burgTextBuf), "n/a");

    const AzgaarWorld* world = loadingAzgaarGetWorld();
    if (world && world->metersPerPixel > 0.0) {
        float mapX = 0.0f;
        float mapY = 0.0f;
        worldToMap(world, posX, posZ, &mapX, &mapY);

        // Height + heightmap cell id.
        u32 cellIndex = (u32)-1;
        float h = azgaarWorldSampleHeightCell(world, mapX, mapY, &cellIndex);
        if (cellIndex != (u32)-1) {
            snprintf(cellTextBuf, sizeof(cellTextBuf), "%u", cellIndex);
        }
        snprintf(heightTextBuf, sizeof(heightTextBuf), "%.1f m (h=%.0f)",
                 azgaarHeightToMeters(world, h), h);

        // Biome + climate (blurred grids, nearest-cell fallback).
        AzgaarClimateSample climate;
        azgaarWorldSampleClimate(world, mapX, mapY, &climate);
        const char* biomeName = "none";
        if (climate.biome < static_cast<u32>(world->biomes.size())) {
            biomeName = world->biomes[climate.biome].name;
        }
        snprintf(biomeTextBuf, sizeof(biomeTextBuf), "%s (%u)", biomeName, climate.biome);
        snprintf(climateTextBuf, sizeof(climateTextBuf), "%.0f C, prec %.0f, coast %+.0f",
                 climate.temperature, climate.precipitation, climate.coastCells);

        // Political zone (province / state) + pack cell id.
        AzgaarZoneInfo zone;
        u32 packCellIndex = (u32)-1;
        azgaarWorldSampleZone(world, mapX, mapY, &zone, &packCellIndex);
        snprintf(zoneTextBuf, sizeof(zoneTextBuf), "%s / %s (pack %u)",
                 zone.provinceName[0] ? zone.provinceName : "-",
                 zone.stateName[0] ? zone.stateName : "-",
                 packCellIndex);

        // Nearest burg: name, group, population, distance; "(inside)" when
        // the player stands within the settlement footprint.
        const AzgaarSettlement* burg = nearestBurg(world, posX, posZ);
        if (burg) {
            float dist = std::sqrt((burg->wx - posX) * (burg->wx - posX) +
                                   (burg->wz - posZ) * (burg->wz - posZ));
            const char* group = burg->group < AZGAAR_BURG_GROUP_COUNT
                                    ? burgGroupNames[burg->group]
                                    : "?";
            snprintf(burgTextBuf, sizeof(burgTextBuf), "%s [%s] pop %.1fk, %dm%s",
                     burg->name, group, burg->populationK,
                     static_cast<int>(dist + 0.5f),
                     dist <= burg->radiusM + 30.0f ? " (inside)" : "");
        } else {
            snprintf(burgTextBuf, sizeof(burgTextBuf), "none");
        }
    }

    lastShown = now;
    rmlUpdateDirtyAll(model);
}

void playerGuiToggle(void) {
    if (document) {
        engine::guiManagerRemoveGuiNextFrame(&playerGui);
    } else {
        engine::guiManagerAddGuiNextFrame(&playerGui);
    }
}
}  // namespace game
