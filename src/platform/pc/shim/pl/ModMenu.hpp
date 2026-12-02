#pragma once

// PC (LeviLamina) implementation of the pl::modmenu launcher API.
// The Android launcher consumes draw commands and builder registrations; on PC
// the shim buffers draw commands and a PC frame renderer draws them through the
// game's MinecraftUIRenderContext (the proven Levi Music / template pipeline).

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pl::modmenu {

enum class DrawCommandType {
    Text,
    Rect,
    Line,
    RectFilled,
    CircleFilled,
    TriangleFilled,
    Image,
};

struct DrawCommand {
    DrawCommandType type = DrawCommandType::Rect;
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    float x3 = 0.0f; // triangle third vertex / rounded-rect corner radius
    float y3 = 0.0f;
    std::uint32_t color = 0xFFFFFFFF; // 0xAARRGGBB
    float size = 0.0f;                // line thickness / circle radius / font size
    std::string_view text;
    std::string imageId;
};

struct HudSurfaceSize {
    float width = 0.0f;
    float height = 0.0f;
};

enum class ConfigType {
    Toggle,
    SliderInt,
    SliderFloat,
    Keybind,
    Radio,
    Color,
    Text,
    Button,
};

// HUD editor (Android launcher feature). Registered elements are ignored on PC
// for now; the API surface is kept so modules compile unchanged.
enum HudSnapFlags {
    HudSnapNone = 0,
    HudSnapGrid = 1,
    HudSnapElements = 2,
    HudSnapScreenCenter = 4,
};

struct HudEditorElement {
    std::string elementId;
    std::string displayName;
    std::string positionKeyX;
    std::string positionKeyY;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    float gridSize = 0.0f;
    float snapThreshold = 0.0f;
    float gridGap = 0.0f;
    int snapFlags = 0;
};

enum class ButtonEvent {
    StateChanged,
    Pressed,
    Released,
};

enum class ButtonBehavior {
    Toggle,
    Momentary,
};

enum class ButtonStylePreset {
    Keycap,
    Accent,
};

class ModuleBuilder {
public:
    ModuleBuilder(std::string id, std::string_view title);
    ModuleBuilder& description(std::string_view text);
    ModuleBuilder& modId(std::string_view id);
    ModuleBuilder& defaultEnabled(bool enabled);
    ModuleBuilder& hideInHudEditor(bool hide);
    ModuleBuilder& onToggle(void (*callback)(std::string_view moduleId, bool enabled));
    ModuleBuilder& onConfigChanged(void (*callback)(std::string_view moduleId, std::string_view key, std::string_view value));
    ModuleBuilder& onKeybind(void (*callback)(std::string_view moduleId, std::string_view key, bool isDown));
    ModuleBuilder& config(
        std::string_view key,
        std::string_view displayName,
        ConfigType type,
        std::string_view defaultValue = {},
        std::string_view minValue = {},
        std::string_view maxValue = {},
        std::string_view dependsOn = {}
    );
    bool registerModule();

private:
    friend class ModuleBuilderAccess;
    struct Impl;
    Impl* mImpl;
};

class ButtonBuilder {
public:
    ButtonBuilder(std::string_view id, std::string_view title);
    ButtonBuilder& moduleId(std::string_view id);
    ButtonBuilder& modId(std::string_view id);
    ButtonBuilder& label(std::string_view text);
    ButtonBuilder& behavior(ButtonBehavior behavior);
    ButtonBuilder& defaultVisible(bool visible);
    ButtonBuilder& stylePreset(ButtonStylePreset preset);
    ButtonBuilder& styleColors(std::uint32_t background, std::uint32_t foreground, std::uint32_t active);
    ButtonBuilder& sizeScale(float scaleX, float scaleY);
    ButtonBuilder& svgIcon(std::string_view svg);
    ButtonBuilder& activeSvgIcon(std::string_view svg);
    ButtonBuilder& onEvent(void (*callback)(std::string_view id, ButtonEvent event, float value));
    bool registerButton();

private:
    struct Impl;
    Impl* mImpl;
};

// Draw pipeline ------------------------------------------------------------------

// Buffers the commands for this frame; the PC renderer consumes and clears them
// from inside the UI flush hook.
void submitDrawCommands(std::string_view moduleId, std::span<const DrawCommand> commands);
inline void submitDrawCommands(std::string_view moduleId, const std::vector<DrawCommand>& commands) {
    submitDrawCommands(moduleId, std::span<const DrawCommand>{commands.data(), commands.size()});
}

void submitHudEditorElements(std::string_view moduleId, std::span<const HudEditorElement> elements);
inline void submitHudEditorElements(std::string_view moduleId, const std::vector<HudEditorElement>& elements) {
    submitHudEditorElements(moduleId, std::span<const HudEditorElement>{elements.data(), elements.size()});
}

HudSurfaceSize getHudSurfaceSize();

void setModuleEnabled(std::string_view moduleId, bool enabled);
void unregisterButton(std::string_view buttonId);

// RGBA images: registered but drawn as placeholder rectangles on the PC port
// (the game's texture APIs are not stable enough for raw upload yet).
bool registerImage(std::string_view key, const std::uint8_t* rgba, int width, int height);
void registerFont(const char* name, const void* fontData);

} // namespace pl::modmenu
