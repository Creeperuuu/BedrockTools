// PC implementation of the UI render pass + frame pipeline.
//
// Replaces the Android EGL/glFinish based pipeline: FrameEvent is published
// from a MinecraftUIRenderContext::$flushText hook (the mechanism the Levi
// Music HUD proved out on this client), module draw commands are drained and
// rasterized through the same context, and uirender subscribers receive the
// live context + font exactly like the launcher's UiRenderPass on Android.

#include "core/UiRenderPass.hpp"
#include "PcShimInternal.hpp"

#include "modules/ModuleRegistry.hpp"

#include <bedrocktools/events/EventBus.hpp>
#include <bedrocktools/events/FrameEvent.hpp>
#include <bedrocktools/sdk/client/ClientInstance.hpp>
#include <bedrocktools/sdk/world/Actor.hpp>

#include "mc/client/game/ClientInstance.h"
#include "mc/client/gui/Font.h"
#include "mc/client/gui/TextAlignment.h"
#include "mc/client/gui/TextMeasureData.h"
#include "mc/client/gui/CaretMeasureData.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/deps/core/utility/ServiceLocator.h"
#include "mc/deps/input/RectangleArea.h"

#include <ll/api/event/EventBus.h>
#include <ll/api/event/render/UIRenderEvent.h>
#include <ll/api/memory/Hook.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <string>
#include <vector>

namespace bedrocktools::core::uirender {
namespace {

::Font* gFrameFont = nullptr;

::Font* acquireFont(::MinecraftUIRenderContext& ctx, ::ClientInstance* client) {
    if (client) {
        try {
            auto repo = client->getMinecraftGame().getFontRepository().get().get();
            if (repo) {
                if (repo->mUIFontHandle.get().mDefaultFont) return repo->mUIFontHandle.get().mDefaultFont.get();
                if (repo->mFontHandle.get().mDefaultFont) return repo->mFontHandle.get().mDefaultFont.get();
            }
        } catch (...) {
        }
    }
    try {
        auto& dbg = ctx.mDebugTextFontHandle.get();
        if (dbg.mDefaultFont) return dbg.mDefaultFont.get();
    } catch (...) {
    }
    return nullptr;
}

::RectangleArea makeArea(float x0, float y0, float x1, float y1, float ox, float oy) noexcept {
    ::RectangleArea area{};
    area._x0 = x0 + ox;
    area._y0 = y0 + oy;
    area._x1 = x1 + ox;
    area._y1 = y1 + oy;
    return area;
}

float commandAlpha(std::uint32_t color) {
    return static_cast<float>((color >> 24) & 0xFFu) / 255.0f;
}

::mce::Color commandColor(std::uint32_t color) {
    return ::mce::Color(
        static_cast<float>((color >> 16) & 0xFFu) / 255.0f,
        static_cast<float>((color >> 8) & 0xFFu) / 255.0f,
        static_cast<float>(color & 0xFFu) / 255.0f,
        commandAlpha(color)
    );
}

constexpr float kFontUnitSize = 9.0f; // px at scale 1.0

// ---- rasterization helpers (the game context only has rect primitives) --------

void fill(::MinecraftUIRenderContext& ctx, float x0, float y0, float x1, float y1, ::mce::Color color, float ox, float oy) {
    if (x1 <= x0 || y1 <= y0) return;
    ctx.fillRectangle(makeArea(x0, y0, x1, y1, ox, oy), color, 1.0f);
}

void fillCircle(::MinecraftUIRenderContext& ctx, float cx, float cy, float radius, ::mce::Color color, float ox, float oy) {
    const int rows = std::clamp(static_cast<int>(radius * 2.0f), 4, 48);
    const float stepY = radius * 2.0f / static_cast<float>(rows);
    for (int i = 0; i < rows; ++i) {
        const float y = cy - radius + (static_cast<float>(i) + 0.5f) * stepY;
        const float dx = radius * std::sqrt(std::max(0.0f, 1.0f - std::pow((y - cy) / radius, 2.0f)));
        fill(ctx, cx - dx, y, cx + dx, y + stepY + 0.5f, color, ox, oy);
    }
}

void fillTriangle(
    ::MinecraftUIRenderContext& ctx,
    float x0, float y0,
    float x1, float y1,
    float x2, float y2,
    ::mce::Color color,
    float ox, float oy
) {
    const float minX = std::min({x0, x1, x2});
    const float maxX = std::max({x0, x1, x2});
    const int columns = std::clamp(static_cast<int>(maxX - minX), 2, 64);
    const float stepX = (maxX - minX) / static_cast<float>(columns);
    auto edge = [](float ax, float ay, float bx, float by, float px) {
        if (bx == ax) return std::make_pair(std::min(ay, by), std::max(ay, by));
        const float t = (px - ax) / (bx - ax);
        const float y = ay + (by - ay) * t;
        return std::make_pair(y, y);
    };
    for (int i = 0; i < columns; ++i) {
        const float px = minX + (static_cast<float>(i) + 0.5f) * stepX;
        auto [loA, hiA] = edge(x0, y0, x1, y1, px);
        auto [loB, hiB] = edge(x1, y1, x2, y2, px);
        auto [loC, hiC] = edge(x2, y2, x0, y0, px);
        (void)hiA; (void)hiB; (void)hiC;
        const float lo = std::min({loA, loB, loC});
        const float hi = std::max({hiA, hiB, hiC});
        fill(ctx, px, lo, px + stepX + 0.5f, hi, color, ox, oy);
    }
}

void drawLine(::MinecraftUIRenderContext& ctx, float x, float y, float dx, float dy, float thickness, ::mce::Color color, float ox, float oy) {
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length <= 0.5f) {
        fill(ctx, x - thickness, y - thickness, x + thickness, y + thickness, color, ox, oy);
        return;
    }
    const int segments = std::clamp(static_cast<int>(length), 2, 128);
    const float half = thickness * 0.5f;
    for (int i = 0; i < segments; ++i) {
        const float t0 = static_cast<float>(i) / static_cast<float>(segments);
        const float t1 = static_cast<float>(i + 1) / static_cast<float>(segments);
        const float ax = x + dx * t0;
        const float ay = y + dy * t0;
        const float bx = x + dx * t1;
        const float by = y + dy * t1;
        const float cx = (ax + bx) * 0.5f;
        const float cy = (ay + by) * 0.5f;
        // perpendicular thickness, axis-aligned rasterization
        const float nx = -dy / length * half;
        const float ny = dx / length * half;
        fillTriangle(ctx, ax, ay, bx, by, cx + nx, cy + ny, color, ox, oy);
        fillTriangle(ctx, ax, ay, cx + nx, cy + ny, cx - nx, cy - ny, color, ox, oy);
    }
}

float textWidthOf(::MinecraftUIRenderContext& ctx, const std::string& text, float scale) {
    if (!gFrameFont || text.empty()) return static_cast<float>(text.size()) * 8.0f * scale;
    try {
        return static_cast<float>(ctx.getLineLength(*gFrameFont, text, scale, false));
    } catch (...) {
        return static_cast<float>(text.size()) * 8.0f * scale;
    }
}

void drawText(
    ::MinecraftUIRenderContext& ctx,
    float x, float y, float w, float h,
    const std::string& text,
    ::mce::Color color,
    float size,
    float ox, float oy
) {
    const float scale = std::max(0.05f, size / kFontUnitSize);
    float drawX = x;
    if (w < 0.0f) { // right-align at x (Android sentinel -1)
        drawX = x - textWidthOf(ctx, text, scale);
    } else if (w == -2.0f || w == 0.0f) { // centered at x (sentinel -2)
        drawX = x - textWidthOf(ctx, text, scale) * 0.5f;
    }
    const float height = h > 0.0f ? h : kFontUnitSize * scale;
    ::TextMeasureData measure{scale, 0.0f, true, false, false, ::ui::TextAlignment::Left};
    ::CaretMeasureData caret{0, false};
    std::string copy = text;
    if (gFrameFont) {
        ctx.drawText(
            *gFrameFont,
            makeArea(drawX, y, drawX + textWidthOf(ctx, text, scale) + 2.0f, y + height + 2.0f, ox, oy),
            std::move(copy),
            color,
            1.0f,
            ::ui::TextAlignment::Left,
            measure,
            caret
        );
    } else {
        ctx.drawDebugText(
            makeArea(drawX, y, drawX + textWidthOf(ctx, text, scale) + 2.0f, y + height + 2.0f, ox, oy),
            std::move(copy),
            color,
            1.0f,
            ::ui::TextAlignment::Left,
            measure
        );
    }
}

// ---- module draw command flushing ------------------------------------------------

void flushModuleCommands(::MinecraftUIRenderContext& ctx, float ox, float oy) {
    auto& registry = ModuleRegistry::get();
    for (const auto* module : registry.modules()) {
        if (!module->enabled) continue;
        auto commands = pl::modmenu::takeDrawCommands(module->moduleId);
        for (const auto& command : commands) {
            const auto color = commandColor(command.color);
            switch (command.type) {
            case pl::modmenu::DrawCommandType::Rect:
                ctx.drawRectangle(
                    makeArea(command.x, command.y, command.x + command.w, command.y + command.h, ox, oy),
                    color,
                    1.0f,
                    static_cast<int>(std::max(1.0f, command.size))
                );
                break;
            case pl::modmenu::DrawCommandType::RectFilled:
                fill(ctx, command.x, command.y, command.x + command.w, command.y + command.h, color, ox, oy);
                break;
            case pl::modmenu::DrawCommandType::Line:
                drawLine(ctx, command.x, command.y, command.w, command.h, std::max(1.0f, command.size), color, ox, oy);
                break;
            case pl::modmenu::DrawCommandType::CircleFilled:
                fillCircle(ctx, command.x, command.y, std::max(1.0f, command.size), color, ox, oy);
                break;
            case pl::modmenu::DrawCommandType::TriangleFilled:
                fillTriangle(
                    ctx,
                    command.x, command.y,
                    command.x + command.w, command.y + command.h,
                    command.x3, command.y3,
                    color, ox, oy
                );
                break;
            case pl::modmenu::DrawCommandType::Image: {
                // Raw texture upload is not portable yet; draw a placeholder
                // tile derived from the image key so layouts stay readable.
                auto image = pl::modmenu::findImage(command.imageId);
                float width = command.w > 0.0f ? command.w : static_cast<float>(image.width);
                float height = command.h > 0.0f ? command.h : static_cast<float>(image.height);
                ::mce::Color placeholder{0.6f, 0.6f, 0.65f, color.a};
                fill(ctx, command.x, command.y, command.x + width, command.y + height, placeholder, ox, oy);
                break;
            }
            case pl::modmenu::DrawCommandType::Text:
                drawText(
                    ctx,
                    command.x, command.y, command.w, command.h,
                    std::string{command.text},
                    color,
                    command.size > 0.0f ? command.size : kFontUnitSize,
                    ox, oy
                );
                break;
            }
        }
    }
}

// ---- hook ------------------------------------------------------------------------

::ClientInstance* currentTypedClient(::MinecraftUIRenderContext& ctx) {
    try {
        return static_cast<::ClientInstance*>(ctx.mClient);
    } catch (...) {
        return nullptr;
    }
}

bool hudActive(::MinecraftUIRenderContext& ctx) {
    auto* client = currentTypedClient(ctx);
    if (!client || client->isShowingMenu() || client->isShowingPauseScreen()) return false;
    return client->getLocalPlayer() != nullptr && client->getMinecraftGame().isInGame();
}

std::atomic_bool gArmed{false};
std::atomic_bool gRenderListenerWired{false};

std::vector<Callback>& subscribers() {
    static std::vector<Callback> callbacks;
    return callbacks;
}

void wireRenderArmListener() {
    if (gRenderListenerWired.exchange(true)) return;
    auto& bus = ll::event::EventBus::getInstance();
    static auto listener = bus.emplaceListener<ll::event::render::AfterUIRenderEvent>(
        [](ll::event::render::AfterUIRenderEvent& ev) {
            try {
                gArmed.store(ev.screenView().getScreenName() == "hud_screen");
            } catch (...) {
                gArmed.store(false);
            }
        }
    );
}

LL_TYPE_INSTANCE_HOOK(
    BtFlushTextHook,
    ll::memory::HookPriority::Normal,
    ::MinecraftUIRenderContext,
    &::MinecraftUIRenderContext::$flushText,
    void,
    float deltaTime,
    ::std::optional<float> obfuscateSwitchTime
) {
    try {
        if (gArmed.load(std::memory_order_acquire) && hudActive(*this)) {
            auto  clip = getFullClippingRectangle();
            float ox = clip._x0;
            float oy = clip._y0;
            pl::modmenu::setHudSurfaceSize({clip._x1 - clip._x0, clip._y1 - clip._y0});
            gFrameFont = acquireFont(*this, currentTypedClient(*this));
            FrameEvent frameEvent;
            bedrocktools::events::bus().publish(frameEvent); // modules push draw commands into the shim
            flushModuleCommands(*this, ox, oy);
            for (auto* callback : subscribers()) callback(this, gFrameFont);
            gFrameFont = nullptr;
        } else {
            pl::modmenu::clearDrawCommands();
        }
    } catch (...) {
        gFrameFont = nullptr;
    }
    origin(deltaTime, obfuscateSwitchTime);
}

} // namespace

bool subscribe(Callback callback) {
    if (!callback) return false;
    subscribers().push_back(callback);
    return true;
}

void startRenderPipeline() {
    wireRenderArmListener();
    BtFlushTextHook::hook();
}

void stopRenderPipeline() {
    try {
        BtFlushTextHook::unhook();
    } catch (...) {
    }
    gArmed.store(false);
}

} // namespace bedrocktools::core::uirender
