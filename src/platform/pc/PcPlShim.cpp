// PC (LeviLamina) implementation of the pl:: launcher API surface.
// Backed by: ll::io logger, buffered draw commands consumed by the UI flush
// hook (PcUiRender.cpp), a Win32 low-level mouse hook, and WinHTTP.

#include "pl/Mod.hpp"
#include "pl/Logger.hpp"
#include "pl/ModMenu.hpp"
#include "pl/ModMenuConfig.hpp"
#include "pl/Input.hpp"
#include "pl/Platform.hpp"
#include "PcShimInternal.hpp"

#include "modules/ModuleRegistry.hpp"

#include <ll/api/io/Logger.h>
#include <ll/api/io/LoggerRegistry.h>
#include <ll/api/mod/NativeMod.h>

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

ll::io::Logger& pcLogger() {
    static auto logger = ll::io::LoggerRegistry::getInstance().getOrCreate("BedrockTools");
    return *logger;
}

std::string toUtf8(std::string_view text) { return std::string{text}; }

// ---- draw command buffer -----------------------------------------------------------------------

std::mutex gDrawMutex;
std::unordered_map<std::string, std::vector<pl::modmenu::DrawCommand>> gDrawCommands;
std::unordered_map<std::string, std::vector<pl::modmenu::HudEditorElement>> gHudEditor;
std::atomic<pl::modmenu::HudSurfaceSize> gHudSurfaceSize;

struct RegisteredImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;
};
std::mutex gImageMutex;
std::unordered_map<std::string, RegisteredImage> gImages;

// ---- module descriptor registry (feeds the PC keybind poller + future menu) ----

struct ConfigItem {
    std::string key;
    std::string displayName;
    pl::modmenu::ConfigType type = pl::modmenu::ConfigType::Toggle;
    std::string defaultValue;
    std::string minValue;
    std::string maxValue;
    std::string dependsOn;
};

struct ModuleDescriptor {
    std::string id;
    std::string title;
    std::string description;
    std::string modId;
    bool defaultEnabled = false;
    bool hideInHudEditor = false;
    void (*onToggle)(std::string_view, bool) = nullptr;
    void (*onConfigChanged)(std::string_view, std::string_view, std::string_view) = nullptr;
    void (*onKeybind)(std::string_view, std::string_view, bool) = nullptr;
    std::vector<ConfigItem> configItems;
};

struct ButtonDescriptor {
    std::string id;
    std::string title;
    std::string moduleId;
    std::string modId;
    std::string label;
    void (*onEvent)(std::string_view, pl::modmenu::ButtonEvent, float) = nullptr;
};

std::mutex gRegistryMutex;
std::unordered_map<std::string, ModuleDescriptor> gModules;
std::unordered_map<std::string, ButtonDescriptor> gButtons;

struct ModuleBuilderImpl {
    ModuleDescriptor data;
};

struct ButtonBuilderImpl {
    ButtonDescriptor data;
};

} // namespace

namespace pl::mod {

ModContext& pcContext() {
    static ModContext context = [] {
        auto* mod = ll::mod::NativeMod::current();
        if (!mod) return ModContext{"bedrocktools", {}, {}};
        return ModContext{mod->getName(), mod->getDataDir(), mod->getDataDir()};
    }();
    return context;
}

} // namespace pl::mod

namespace pl::log {

Logger& Logger::getOrCreate(std::string_view name) {
    static std::unordered_map<std::string, Logger> loggers;
    static std::mutex mutex;
    std::lock_guard lock(mutex);
    auto [it, inserted] = loggers.try_emplace(std::string{name});
    if (inserted) it->second.mName = std::string{name};
    return it->second;
}

void Logger::write(const char* level, std::string_view message) {
    auto& logger = pcLogger();
    const std::string text{message};
    if (std::strcmp(level, "info") == 0) logger.info(text);
    else if (std::strcmp(level, "warn") == 0) logger.warn(text);
    else logger.error(text);
}

} // namespace pl::log

namespace pl::modmenu {

void submitDrawCommands(std::string_view moduleId, std::span<const DrawCommand> commands) {
    std::vector<DrawCommand> copy{commands.begin(), commands.end()};
    std::lock_guard lock(gDrawMutex);
    gDrawCommands[std::string{moduleId}] = std::move(copy);
}

void submitHudEditorElements(std::string_view moduleId, std::span<const HudEditorElement> elements) {
    std::vector<HudEditorElement> copy{elements.begin(), elements.end()};
    std::lock_guard lock(gDrawMutex);
    gHudEditor[std::string{moduleId}] = std::move(copy);
}

std::vector<DrawCommand> takeDrawCommands(const std::string& moduleId) {
    std::vector<DrawCommand> result;
    std::lock_guard lock(gDrawMutex);
    auto it = gDrawCommands.find(moduleId);
    if (it != gDrawCommands.end()) {
        result = std::move(it->second);
        gDrawCommands.erase(it);
    }
    return result;
}

HudSurfaceSize getHudSurfaceSize() { return gHudSurfaceSize.load(std::memory_order_acquire); }

void setHudSurfaceSize(HudSurfaceSize size) { gHudSurfaceSize.store(size, std::memory_order_release); }

void clearDrawCommands() {
    std::lock_guard lock(gDrawMutex);
    gDrawCommands.clear();
    gHudEditor.clear();
}

void setModuleEnabled(std::string_view moduleId, bool enabled) {
    auto* module = ModuleRegistry::get().find(moduleId);
    if (module) module->setMasterEnabled(enabled);
}

void unregisterButton(std::string_view buttonId) {
    std::lock_guard lock(gRegistryMutex);
    gButtons.erase(std::string{buttonId});
}

bool registerImage(std::string_view key, const std::uint8_t* rgba, int width, int height) {
    if (!rgba || width <= 0 || height <= 0) return false;
    RegisteredImage image;
    image.width  = width;
    image.height = height;
    image.rgba.assign(rgba, rgba + static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    std::lock_guard lock(gImageMutex);
    gImages[std::string{key}] = std::move(image);
    return true;
}

RegisteredImage findImage(const std::string& key) {
    std::lock_guard lock(gImageMutex);
    auto it = gImages.find(key);
    return it == gImages.end() ? RegisteredImage{} : it->second;
}

void registerFont(const char* /*name*/, const std::vector<unsigned char>& /*font*/) {
    // The PC renderer always uses the game's own font; bundled fonts ignored.
}

// ---- ModuleBuilder -----------------------------------------------------------------------------

ModuleBuilder::ModuleBuilder(std::string id, std::string_view title)
    : mImpl(new ModuleBuilderImpl{}) {
    mImpl->data.id = std::move(id);
    mImpl->data.title = toUtf8(title);
}

ModuleBuilder& ModuleBuilder::description(std::string_view text) {
    mImpl->data.description = toUtf8(text);
    return *this;
}
ModuleBuilder& ModuleBuilder::modId(std::string_view id) {
    mImpl->data.modId = toUtf8(id);
    return *this;
}
ModuleBuilder& ModuleBuilder::defaultEnabled(bool enabled) {
    mImpl->data.defaultEnabled = enabled;
    return *this;
}
ModuleBuilder& ModuleBuilder::hideInHudEditor(bool hide) {
    mImpl->data.hideInHudEditor = hide;
    return *this;
}
ModuleBuilder& ModuleBuilder::onToggle(void (*callback)(std::string_view, bool)) {
    mImpl->data.onToggle = callback;
    return *this;
}
ModuleBuilder& ModuleBuilder::onConfigChanged(void (*callback)(std::string_view, std::string_view, std::string_view)) {
    mImpl->data.onConfigChanged = callback;
    return *this;
}
ModuleBuilder& ModuleBuilder::onKeybind(void (*callback)(std::string_view, std::string_view, bool)) {
    mImpl->data.onKeybind = callback;
    return *this;
}
ModuleBuilder& ModuleBuilder::config(
    std::string_view key,
    std::string_view displayName,
    ConfigType type,
    std::string_view defaultValue,
    std::string_view minValue,
    std::string_view maxValue,
    std::string_view dependsOn
) {
    ConfigItem item;
    item.key          = toUtf8(key);
    item.displayName  = toUtf8(displayName);
    item.type         = type;
    item.defaultValue = toUtf8(defaultValue);
    item.minValue     = toUtf8(minValue);
    item.maxValue     = toUtf8(maxValue);
    item.dependsOn    = toUtf8(dependsOn);
    mImpl->data.configItems.push_back(std::move(item));
    return *this;
}
bool ModuleBuilder::registerModule() {
    std::lock_guard lock(gRegistryMutex);
    gModules[mImpl->data.id] = mImpl->data;
    return true;
}

// ---- ButtonBuilder -----------------------------------------------------------------------------

ButtonBuilder::ButtonBuilder(std::string_view id, std::string_view title)
    : mImpl(new ButtonBuilderImpl{}) {
    mImpl->data.id    = toUtf8(id);
    mImpl->data.title = toUtf8(title);
}
ButtonBuilder& ButtonBuilder::moduleId(std::string_view id) {
    mImpl->data.moduleId = toUtf8(id);
    return *this;
}
ButtonBuilder& ButtonBuilder::modId(std::string_view id) {
    mImpl->data.modId = toUtf8(id);
    return *this;
}
ButtonBuilder& ButtonBuilder::label(std::string_view text) {
    mImpl->data.label = toUtf8(text);
    return *this;
}
ButtonBuilder& ButtonBuilder::behavior(ButtonBehavior) { return *this; }
ButtonBuilder& ButtonBuilder::defaultVisible(bool) { return *this; }
ButtonBuilder& ButtonBuilder::stylePreset(ButtonStylePreset) { return *this; }
ButtonBuilder& ButtonBuilder::styleColors(std::uint32_t, std::uint32_t, std::uint32_t) { return *this; }
ButtonBuilder& ButtonBuilder::sizeScale(float, float) { return *this; }
ButtonBuilder& ButtonBuilder::svgIcon(std::string_view) { return *this; }
ButtonBuilder& ButtonBuilder::activeSvgIcon(std::string_view) { return *this; }
ButtonBuilder& ButtonBuilder::onEvent(void (*callback)(std::string_view, ButtonEvent, float)) {
    mImpl->data.onEvent = callback;
    return *this;
}
bool ButtonBuilder::registerButton() {
    std::lock_guard lock(gRegistryMutex);
    gButtons[mImpl->data.id] = mImpl->data;
    return true;
}

} // namespace pl::modmenu

namespace pl::input {

namespace {
MouseHandler gHandler = nullptr;
void* gUserData = nullptr;

LRESULT CALLBACK mouseHookProc(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION && gHandler) {
        const auto* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        MouseEvent event;
        switch (wParam) {
        case WM_LBUTTONDOWN: event = MouseEvent{0, true}; break;
        case WM_LBUTTONUP: event = MouseEvent{0, false}; break;
        case WM_RBUTTONDOWN: event = MouseEvent{1, true}; break;
        case WM_RBUTTONUP: event = MouseEvent{1, false}; break;
        case WM_MBUTTONDOWN: event = MouseEvent{2, true}; break;
        case WM_MBUTTONUP: event = MouseEvent{2, false}; break;
        default: event = MouseEvent{-1, false}; break;
        }
        if (event.button >= 0) {
            if (gHandler(gUserData, event)) return 1; // consumed
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}
} // namespace

void registerMouseCallback(MouseHandler handler, void* userData) {
    static bool installed = false;
    gHandler  = handler;
    gUserData = userData;
    if (!installed) {
        installed = true;
        SetWindowsHookExW(WH_MOUSE_LL, mouseHookProc, GetModuleHandleW(nullptr), 0);
    }
}

} // namespace pl::input

namespace pl::platform {

HttpResponse httpGet(const std::string& url, int timeoutMs) {
    HttpResponse response;
    // Parse scheme://host[:port]/path
    std::string host = url;
    std::string path = "/";
    bool https = true;
    const auto schemeEnd = url.find("://");
    if (schemeEnd != std::string::npos) {
        https = url.compare(0, schemeEnd, "https") == 0;
        host = url.substr(schemeEnd + 3);
    }
    const auto pathStart = host.find('/');
    if (pathStart != std::string::npos) {
        path = host.substr(pathStart);
        host = host.substr(0, pathStart);
    }
    int port = https ? 443 : 80;
    const auto portStart = host.find(':');
    if (portStart != std::string::npos) {
        port = std::atoi(host.c_str() + portStart + 1);
        host = host.substr(0, portStart);
    }

    HINTERNET session = WinHttpOpen(L"BedrockTools", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return response;
    HINTERNET connect = WinHttpConnect(
        session,
        std::wstring(host.begin(), host.end()).c_str(),
        static_cast<INTERNET_PORT>(port),
        0
    );
    if (!connect) {
        WinHttpCloseHandle(session);
        return response;
    }
    const std::wstring requestPath(path.begin(), path.end());
    HINTERNET request = WinHttpOpenRequest(
        connect,
        L"GET",
        requestPath.c_str(),
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        https ? WINHTTP_FLAG_SECURE : 0
    );
    if (!request) {
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return response;
    }
    const int timeout = timeoutMs > 0 ? timeoutMs : 6000;
    WinHttpSetOption(request, WINHTTP_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    WinHttpSetOption(request, WINHTTP_OPTION_SEND_TIMEOUT, &timeout, sizeof(timeout));
    WinHttpSetOption(request, WINHTTP_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));

    if (WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, nullptr) &&
        WinHttpReceiveResponse(request, nullptr)) {
        DWORD statusCode = 0;
        DWORD size = sizeof(statusCode);
        wchar_t retryHeader[256]{};
        DWORD retrySize = sizeof(retryHeader);
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &statusCode, &size, nullptr)) {
            response.status = static_cast<int>(statusCode);
        }
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_RAW_HEADERS_CRLF, L"Retry-After", retryHeader, &retrySize, nullptr)) {
            std::wstring wide(retryHeader);
            response.retryAfter.assign(wide.begin(), wide.end());
        }
        for (;;) {
            DWORD available = 0;
            if (!WinHttpQueryDataAvailable(request, &available) || available == 0) break;
            std::vector<char> chunk(available);
            DWORD read = 0;
            if (!WinHttpReadData(request, chunk.data(), available, &read) || read == 0) break;
            response.body.append(chunk.data(), read);
            if (response.body.size() > (8u << 20)) break; // 8 MB cap
        }
    }
    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return response;
}

void setClipboardText(const std::string& text) {
    if (!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    const auto size = static_cast<SIZE_T>(text.size() + 1);
    auto* buffer = GlobalAlloc(GMEM_MOVEABLE, size);
    if (buffer) {
        auto* locked = static_cast<char*>(GlobalLock(buffer));
        if (locked) {
            std::memcpy(locked, text.c_str(), size);
            GlobalUnlock(buffer);
            SetClipboardData(CF_TEXT, buffer);
        } else {
            GlobalFree(buffer);
        }
    }
    CloseClipboard();
}

} // namespace pl::platform

// ---- ConfigSchemaBuilder ------------------------------------------------------------------------

namespace pl::modmenu {

struct ConfigSchemaBuilder::Impl {
    std::string defaultCategory;
    struct Category {
        std::string id;
        std::string title;
        std::string description;
    };
    std::vector<Category> categories;
    std::vector<ConfigNodeV2> nodes;
};

ConfigSchemaBuilder::ConfigSchemaBuilder() : mImpl(new Impl{}) {}
ConfigSchemaBuilder::~ConfigSchemaBuilder() { delete mImpl; }
ConfigSchemaBuilder::ConfigSchemaBuilder(ConfigSchemaBuilder&& other) noexcept : mImpl(other.mImpl) { other.mImpl = new Impl{}; }
ConfigSchemaBuilder& ConfigSchemaBuilder::operator=(ConfigSchemaBuilder&& other) noexcept {
    std::swap(mImpl, other.mImpl);
    return *this;
}

ConfigSchemaBuilder& ConfigSchemaBuilder::defaultCategory(std::string_view id) {
    mImpl->defaultCategory = toUtf8(id);
    return *this;
}

ConfigSchemaBuilder& ConfigSchemaBuilder::category(std::string_view id, std::string_view title, std::string_view description) {
    Impl::Category category;
    category.id          = toUtf8(id);
    category.title       = toUtf8(title);
    category.description = toUtf8(description);
    mImpl->categories.push_back(std::move(category));
    return *this;
}

ConfigSchemaBuilder& ConfigSchemaBuilder::node(ConfigNodeV2 nodeValue) {
    mImpl->nodes.push_back(std::move(nodeValue));
    return *this;
}

std::string ConfigSchemaBuilder::toJson() const {
    std::string json = "{\"defaultCategory\":\"" + mImpl->defaultCategory + "\",\"categories\":[";
    for (std::size_t i = 0; i < mImpl->categories.size(); ++i) {
        if (i) json += ",";
        json += "{\"id\":\"" + mImpl->categories[i].id + "\",\"title\":\"" + mImpl->categories[i].title +
                "\",\"description\":\"" + mImpl->categories[i].description + "\"}";
    }
    json += "],\"nodes\":[";
    for (std::size_t i = 0; i < mImpl->nodes.size(); ++i) {
        if (i) json += ",";
        json += "{\"id\":\"" + mImpl->nodes[i].id + "\",\"type\":\"" + std::to_string(static_cast<int>(mImpl->nodes[i].type)) + "\"}";
    }
    json += "]}";
    return json;
}

void setConfigSchemaJson(std::string_view moduleId, std::string_view json) {
    static std::mutex mutex;
    static std::unordered_map<std::string, std::string> schemas;
    std::lock_guard lock(mutex);
    schemas[std::string{moduleId}] = std::string{json};
}

} // namespace pl::modmenu
