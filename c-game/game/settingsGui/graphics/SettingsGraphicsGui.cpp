#include "SettingsGraphicsGui.h"
#include "ecs/system/System.h"
#include "ecs/system/lua/LuaSystem.h"
#include "futuretask/FutureTask.h"
#include "renderer/Renderer.h"
#include "renderer/gui/rmlui/GuiManagerRmlUi.h"
#include "renderer/vulkan/pass/ao/VulkanAOPass.h"
#include "renderer/vulkan/pass/bloom/VulkanBloomPass.h"
#include "renderer/vulkan/pass/dof/VulkanDofPass.h"
#include "renderer/vulkan/pass/lens/VulkanLensPass.h"
#include "renderer/vulkan/pass/shadow/VulkanShadowPass.h"
#include "renderer/vulkan/pass/ssr/VulkanSsrPass.h"
#include "renderer/vulkan/pass/contact_shadow/VulkanContactShadowPass.h"
#include "renderer/vulkan/pass/volumetric/VulkanVolumetricPass.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"
#include "rmlui/wrapper/src/crmlui.h"
#include "settings/Settings.h"
#include "../SettingsGui.h"
#include <stdio.h>

namespace game {
static void syncAAUi(void);
static void persistLensSettings(void* _);
static void persistDofSettings(void* _);
static void applyAntiAliasingLater(void* _);
static void flushPendingTasks(void);

SettingsGraphicsGui settingsGraphicsGui;

SettingsGraphicsGui::SettingsGraphicsGui() : engine::System("settingsGraphicsGui") {}

static void* document;
static void* model;

static engine::RendererUpscalerMode upscalerMode;
static char lensParamsDisabled;
static float lensGrainPercent;
static float lensChromAbPercent;
static float lensVignettePercent;
static char dofParamsDisabled;
static float dofQuality;
static int antiAliasingTaskKey = -1;
static int lensTaskKey         = -1;
static int dofTaskKey          = -1;

/* Debounce graphics-settings applies so a burst of input applies once. */
static constexpr double SETTINGS_APPLY_DEBOUNCE_MS = 100.0;

static const char* upscalerNames[] = {
    "Off",
    "Native",
    "Quality",
    "Balanced",
    "Performance",
    "Ultra Performance",
};
static const char* fogModeNames[] = {
    "Off",
    "Fog",
};
static const char* shadowQualityNames[] = {
    "Off",
    "Low",
    "Medium",
    "High",
};
static char* antiAliasingLabel;
static char* shadowsLabel;
static char* ssrLabel;
static char* aoLabel;
static char* bloomLabel;
static char* lensLabel;
static char* dofLabel;
static char* contactShadowLabel;
static char* fogLabel;
static int   fogMode;
static char antiAliasingLabelText[64];
static char shadowsLabelText[16];
static char ssrLabelText[16];
static char aoLabelText[16];
static char bloomLabelText[16];
static char lensLabelText[16];
static char dofLabelText[16];
static char contactShadowLabelText[16];
static char fogLabelText[16];
static int antiAliasingPrev(void* _);
static int antiAliasingNext(void* _);
static int toggleLens(void* _);
static int lensParamChange(void* _);
static int toggleDof(void* _);
static int dofParamChange(void* _);
static int graphicsClose(void* _);
static int toggleShadows(void* _);
static int toggleSsr(void* _);
static int toggleAo(void* _);
static int toggleBloom(void* _);
static int toggleContactShadow(void* _);
static int toggleFog(void* _);

void SettingsGraphicsGui::added() {
    engine::luaRegisterFunction("antiAliasingPrev", antiAliasingPrev);
    engine::luaRegisterFunction("antiAliasingNext", antiAliasingNext);
    engine::luaRegisterFunction("graphicsClose", graphicsClose);
    engine::luaRegisterFunction("toggleShadows", toggleShadows);
    engine::luaRegisterFunction("toggleSsr", toggleSsr);
    engine::luaRegisterFunction("toggleAo", toggleAo);
    engine::luaRegisterFunction("toggleBloom", toggleBloom);
    engine::luaRegisterFunction("toggleLens", toggleLens);
    engine::luaRegisterFunction("lensParamChange", lensParamChange);
    engine::luaRegisterFunction("toggleDof", toggleDof);
    engine::luaRegisterFunction("dofParamChange", dofParamChange);
    engine::luaRegisterFunction("toggleContactShadow", toggleContactShadow);
    engine::luaRegisterFunction("toggleFog", toggleFog);
    /* Read live renderer state rather than stale settings values so that
     * changes made via the debug GUI (or elsewhere) are reflected. */
    upscalerMode = engine::rendererGetUpscalerMode();
    fogMode      = (int)utils::settingsGetDouble("fogMode");
    if (fogMode < 0 || fogMode > 1) fogMode = 1;
    lensGrainPercent    = engine::vulkanLensPassGetGrain() * 100.0f;
    lensChromAbPercent  = engine::vulkanLensPassGetChromAb() * 100.0f;
    lensVignettePercent = engine::vulkanLensPassGetVignette() * 100.0f;
    lensParamsDisabled  = engine::vulkanLensPassIsDisabled();
    dofQuality          = (float)engine::vulkanDofPassGetQuality();
    dofParamsDisabled   = engine::vulkanDofPassIsDisabled();
    syncAAUi();

    document = rmlNewDocument("gui/settings/graphics/graphics.html");
    model    = rmlCreateModel("graphics");
    rmlBind(model, "antiAliasingLabel", &antiAliasingLabel);
    rmlBindBool(model, "lensParamsDisabled", &lensParamsDisabled);
    rmlBindFloat(model, "lensGrainPercent", &lensGrainPercent);
    rmlBindFloat(model, "lensChromAbPercent", &lensChromAbPercent);
    rmlBindFloat(model, "lensVignettePercent", &lensVignettePercent);
    rmlBindBool(model, "dofParamsDisabled", &dofParamsDisabled);
    rmlBindFloat(model, "dofQuality", &dofQuality);
    rmlBind(model, "shadowsLabel", &shadowsLabel);
    rmlBind(model, "ssrLabel", &ssrLabel);
    rmlBind(model, "aoLabel", &aoLabel);
    rmlBind(model, "bloomLabel", &bloomLabel);
    rmlBind(model, "lensLabel", &lensLabel);
    rmlBind(model, "dofLabel", &dofLabel);
    rmlBind(model, "contactShadowLabel", &contactShadowLabel);
    rmlBind(model, "fogLabel", &fogLabel);
    rmlLoadDocument(document);
    rmlShowDocument(document);
}

void SettingsGraphicsGui::removed() {
    /* Flush pending debounced settings before the GUI goes away. */
    flushPendingTasks();
    rmlUnloadDocument(document);
    rmlUnloadModel(model);
    document = nullptr;
    model    = nullptr;
}

static void syncAAUi(void) {
    /* Advanced settings.json values remain visible until a preset is chosen. */
    const char* label = upscalerNames[upscalerMode];
    if (upscalerMode == engine::RENDERER_UPSCALER_OFF && engine::rendererIsTAAEnabled()) {
        label = "TAA";
    }
    snprintf(antiAliasingLabelText, sizeof(antiAliasingLabelText), "%s", label);
    antiAliasingLabel = antiAliasingLabelText;

    snprintf(shadowsLabelText, sizeof(shadowsLabelText), "%s",
             shadowQualityNames[engine::vulkanShadowPassGetQuality()]);
    shadowsLabel = shadowsLabelText;
    snprintf(ssrLabelText, sizeof(ssrLabelText), "%s", engine::vulkanSsrPassIsDisabled() ? "Off" : "On");
    ssrLabel = ssrLabelText;
    snprintf(aoLabelText, sizeof(aoLabelText), "%s", engine::vulkanAOPassIsDisabled() ? "Off" : "On");
    aoLabel = aoLabelText;
    snprintf(bloomLabelText, sizeof(bloomLabelText), "%s", engine::vulkanBloomPassIsDisabled() ? "Off" : "On");
    bloomLabel = bloomLabelText;
    snprintf(contactShadowLabelText, sizeof(contactShadowLabelText), "%s", engine::vulkanContactShadowPassIsDisabled() ? "Off" : "On");
    contactShadowLabel = contactShadowLabelText;
    snprintf(lensLabelText, sizeof(lensLabelText), "%s", engine::vulkanLensPassIsDisabled() ? "Off" : "On");
    lensLabel = lensLabelText;
    snprintf(dofLabelText, sizeof(dofLabelText), "%s", engine::vulkanDofPassIsDisabled() ? "Off" : "On");
    dofLabel = dofLabelText;
    snprintf(fogLabelText, sizeof(fogLabelText), "%s", fogModeNames[fogMode]);
    fogLabel = fogLabelText;
}

static void applyAntiAliasingLater(void* _) {
    antiAliasingTaskKey = -1;

    engine::rendererSetUpscalerProvider(engine::RENDERER_UPSCALER_PROVIDER_DITTO);
    engine::rendererSetUpscalerMode(upscalerMode);
    engine::rendererSetAAMode(engine::AA_OFF);
    upscalerMode = engine::rendererGetUpscalerMode();
    syncAAUi();

    utils::settingsSetDouble("upscalerProvider",
                             engine::RENDERER_UPSCALER_PROVIDER_DITTO);
    utils::settingsSetDouble("upscalerMode", static_cast<double>(upscalerMode));
    utils::settingsSetBool("taaEnabled", false);
    utils::settingsWrite();

    engine::rendererApplyRenderScale();
    if (model) {
        rmlUpdateDirtyAll(model);
    }
}

static void cycleAntiAliasing(int direction) {
    static const engine::RendererUpscalerMode modes[] = {
        engine::RENDERER_UPSCALER_NATIVE_AA,
        engine::RENDERER_UPSCALER_QUALITY,
        engine::RENDERER_UPSCALER_OFF,
    };
    int cur = upscalerMode == engine::RENDERER_UPSCALER_NATIVE_AA ? 0
             : upscalerMode == engine::RENDERER_UPSCALER_QUALITY ? 1
             : 2;
    cur = (cur + direction + 3) % 3;
    upscalerMode = modes[cur];
}

int antiAliasingPrev(void* _) {
    cycleAntiAliasing(-1);
    syncAAUi();
    rmlUpdateDirtyAll(model);
    if (antiAliasingTaskKey != -1) {
        utils::futureTaskRemove(antiAliasingTaskKey);
    }
    antiAliasingTaskKey = utils::futureTaskAdd(SETTINGS_APPLY_DEBOUNCE_MS, applyAntiAliasingLater, nullptr);
    return 0;
}

int antiAliasingNext(void* _) {
    cycleAntiAliasing(1);
    syncAAUi();
    rmlUpdateDirtyAll(model);
    if (antiAliasingTaskKey != -1) {
        utils::futureTaskRemove(antiAliasingTaskKey);
    }
    antiAliasingTaskKey = utils::futureTaskAdd(SETTINGS_APPLY_DEBOUNCE_MS, applyAntiAliasingLater, nullptr);
    return 0;
}

static void flushPendingTasks(void) {
    if (antiAliasingTaskKey != -1) {
        utils::futureTaskRemove(antiAliasingTaskKey);
        applyAntiAliasingLater(nullptr);
    }
    if (lensTaskKey != -1) {
        utils::futureTaskRemove(lensTaskKey);
        persistLensSettings(nullptr);
    }
    if (dofTaskKey != -1) {
        utils::futureTaskRemove(dofTaskKey);
        persistDofSettings(nullptr);
    }
}

int graphicsClose(void* _) {
    utils::futureTaskAddNoParam(0, settingsGuiShow);
    engine::guiManagerRemoveGuiNextFrame(&settingsGraphicsGui);
    return 0;
}

static void syncEffectLabels(void) {
    snprintf(shadowsLabelText, sizeof(shadowsLabelText), "%s",
             shadowQualityNames[engine::vulkanShadowPassGetQuality()]);
    shadowsLabel = shadowsLabelText;
    snprintf(lensLabelText, sizeof(lensLabelText), "%s", engine::vulkanLensPassIsDisabled() ? "Off" : "On");
    lensLabel = lensLabelText;
    snprintf(dofLabelText, sizeof(dofLabelText), "%s", engine::vulkanDofPassIsDisabled() ? "Off" : "On");
    dofLabel = dofLabelText;
    snprintf(ssrLabelText, sizeof(ssrLabelText), "%s", engine::vulkanSsrPassIsDisabled() ? "Off" : "On");
    ssrLabel = ssrLabelText;
    snprintf(aoLabelText, sizeof(aoLabelText), "%s", engine::vulkanAOPassIsDisabled() ? "Off" : "On");
    aoLabel = aoLabelText;
    snprintf(bloomLabelText, sizeof(bloomLabelText), "%s", engine::vulkanBloomPassIsDisabled() ? "Off" : "On");
    bloomLabel = bloomLabelText;
    snprintf(contactShadowLabelText, sizeof(contactShadowLabelText), "%s", engine::vulkanContactShadowPassIsDisabled() ? "Off" : "On");
    contactShadowLabel = contactShadowLabelText;
    snprintf(fogLabelText, sizeof(fogLabelText), "%s", fogModeNames[fogMode]);
    fogLabel = fogLabelText;
}

static void persistEffectSettings(void) {
    utils::settingsSetInt("shadowQuality", (int)engine::vulkanShadowPassGetQuality());
    /* Keep the legacy on/off key in sync; startup reads it once to migrate
     * old settings files that predate the quality levels. */
    utils::settingsSetBool("shadowsDisabled",
                           engine::vulkanShadowPassGetQuality() == engine::SHADOW_QUALITY_OFF);
    utils::settingsSetBool("ssrDisabled", engine::vulkanSsrPassIsDisabled());
    utils::settingsSetBool("aoDisabled", engine::vulkanAOPassIsDisabled());
    utils::settingsSetBool("bloomDisabled", engine::vulkanBloomPassIsDisabled());
    utils::settingsSetBool("contactShadowDisabled", engine::vulkanContactShadowPassIsDisabled());
    utils::settingsSetDouble("fogMode", static_cast<double>(fogMode));
    utils::settingsWrite();

    /* Apply fog mode to engine */
    engine::VulkanFogData fog = engine::vulkanResourceGetFogData();
    switch (fogMode) {
        case 0: /* Off */
            fog.fogType = 0;
            engine::vulkanVolumetricPassSetDisabled(1);
            break;
        case 1: /* On (exponential fog + god-rays) */
            fog.fogType = 2;
            engine::vulkanVolumetricPassSetDisabled(0);
            break;
    }
    engine::vulkanResourceSetFogData(fog);
}

int toggleShadows(void* _) {
    /* Cycle the quality level: off -> low -> medium -> high -> off. */
    int q = (int)engine::vulkanShadowPassGetQuality() + 1;
    if (q >= engine::SHADOW_QUALITY_COUNT) q = 0;
    engine::vulkanShadowPassSetQuality((engine::ShadowQuality)q);
    syncEffectLabels();
    rmlUpdateDirtyAll(model);
    persistEffectSettings();
    return 0;
}

int toggleSsr(void* _) {
    engine::vulkanSsrPassSetDisabled(!engine::vulkanSsrPassIsDisabled());
    syncEffectLabels();
    rmlUpdateDirtyAll(model);
    persistEffectSettings();
    return 0;
}

int toggleAo(void* _) {
    engine::vulkanAOPassSetDisabled(!engine::vulkanAOPassIsDisabled());
    syncEffectLabels();
    rmlUpdateDirtyAll(model);
    persistEffectSettings();
    return 0;
}

int toggleBloom(void* _) {
    engine::vulkanBloomPassSetDisabled(!engine::vulkanBloomPassIsDisabled());
    syncEffectLabels();
    rmlUpdateDirtyAll(model);
    persistEffectSettings();
    return 0;
}

static void persistLensSettings(void* _) {
    lensTaskKey = -1;

    /* Read the bound slider values here (debounced), not in the change
     * handler — RMLUI writes the fresh value back only while processing
     * the 'change' event (same caveat as the CAS slider). */
    engine::vulkanLensPassSetGrain(lensGrainPercent / 100.0f);
    engine::vulkanLensPassSetChromAb(lensChromAbPercent / 100.0f);
    engine::vulkanLensPassSetVignette(lensVignettePercent / 100.0f);

    utils::settingsSetDouble("lensGrain", static_cast<double>(lensGrainPercent));
    utils::settingsSetDouble("lensChromAb", static_cast<double>(lensChromAbPercent));
    utils::settingsSetDouble("lensVignette", static_cast<double>(lensVignettePercent));
    utils::settingsWrite();

    if (model) {
        rmlUpdateDirtyAll(model);
    }
}

int toggleLens(void* _) {
    engine::vulkanLensPassSetDisabled(!engine::vulkanLensPassIsDisabled());
    utils::settingsSetBool("lensEnabled", !engine::vulkanLensPassIsDisabled());
    utils::settingsWrite();
    lensParamsDisabled = engine::vulkanLensPassIsDisabled();
    syncEffectLabels();
    rmlUpdateDirtyAll(model);
    return 0;
}

int lensParamChange(void* _) {
    if (lensTaskKey != -1) {
        utils::futureTaskRemove(lensTaskKey);
    }
    lensTaskKey = utils::futureTaskAdd(SETTINGS_APPLY_DEBOUNCE_MS, persistLensSettings, nullptr);
    return 0;
}

static void persistDofSettings(void* _) {
    dofTaskKey = -1;

    /* Read the bound slider value here (debounced), not in the change
     * handler — RMLUI writes the fresh value back only while processing
     * the 'change' event (same caveat as the lens sliders). Focus distance
     * is game-driven (camera-to-player), so only quality is user-facing. */
    engine::vulkanDofPassSetQuality((int)dofQuality);

    utils::settingsSetDouble("dofQuality", static_cast<double>(dofQuality));
    utils::settingsWrite();

    if (model) {
        rmlUpdateDirtyAll(model);
    }
}

int toggleDof(void* _) {
    engine::vulkanDofPassSetDisabled(!engine::vulkanDofPassIsDisabled());
    utils::settingsSetBool("dofEnabled", !engine::vulkanDofPassIsDisabled());
    utils::settingsWrite();
    dofParamsDisabled = engine::vulkanDofPassIsDisabled();
    syncEffectLabels();
    rmlUpdateDirtyAll(model);
    return 0;
}

int dofParamChange(void* _) {
    if (dofTaskKey != -1) {
        utils::futureTaskRemove(dofTaskKey);
    }
    dofTaskKey = utils::futureTaskAdd(SETTINGS_APPLY_DEBOUNCE_MS, persistDofSettings, nullptr);
    return 0;
}

int toggleContactShadow(void* _) {
    engine::vulkanContactShadowPassSetDisabled(!engine::vulkanContactShadowPassIsDisabled());
    syncEffectLabels();
    rmlUpdateDirtyAll(model);
    persistEffectSettings();
    return 0;
}

int toggleFog(void* _) {
    fogMode = (fogMode + 1) % 2;
    syncEffectLabels();
    rmlUpdateDirtyAll(model);
    persistEffectSettings();
    return 0;
}

}  // namespace game
