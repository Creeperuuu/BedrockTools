// PC implementation of the Colored Lights feature.
//
// The Android build scans subchunk palettes through raw vtable indices and
// rewrites vertex colors from a Tessellator hook. On the PC client the same
// effect is produced with typed hooks: the vertex commit (Tessellator::vertex)
// is tinted live while a chunk section builds, emitters are read through
// BlockSource/LevelChunk typed accessors, and mesh rebuilds are requested
// through LevelRenderer::_setAllDirty.

#include "../modules/visual/coloredlights/ColoredLightsFeature.hpp"
#include "core/TerrainBuild.hpp"

#include "mc/client/renderer/Tessellator.h"
#include "mc/client/renderer/chunks/RenderChunkCoordinator.h"
#include "mc/client/renderer/game/LevelRenderer.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/chunk/LevelChunk.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"

#include <ll/api/memory/Hook.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bedrocktools::feature::coloredlights {
namespace {

using Clock = std::chrono::steady_clock;
using sdk::BlockPos;
using sdk::Vec3;

enum class LightColor : std::uint8_t { Redstone, Soul, Sea, Warm, Purple, Green, Pale, Count };
constexpr auto colorCount = static_cast<std::size_t>(LightColor::Count);
constexpr std::array<std::uint32_t, colorCount - 1> defaultColors{
    0xFF321F, 0x438DFF, 0x59D7FF, 0xFFB45C, 0xB970FF, 0x72F29A
};

constexpr int sectionSize = 16;
constexpr int gridStep = 2;
constexpr int gridSide = sectionSize / gridStep + 1;
constexpr int gridSize = gridSide * gridSide * gridSide;

struct Lighting {
    float strength = 0.85f;
    float radiusScale = 1.0f;
    bool throughWalls = true;
    std::array<Vec3, colorCount> colors{};
};

struct Emitter {
    int emission = 0;
    LightColor color = LightColor::Warm;
    bool operator==(const Emitter&) const = default;
};

struct Blend {
    float r = 0;
    float g = 0;
    float b = 0;
    float amount = 0;
};

struct LightSample {
    float r = 0;
    float g = 0;
    float b = 0;
    float weight = 0;
    float saturation = 0;

    void add(Vec3 color, float remaining, int emission, float transmission) {
        const float contribution = remaining * transmission;
        r += color.x * contribution;
        g += color.y * contribution;
        b += color.z * contribution;
        weight += contribution;
        saturation = std::max(saturation, contribution / static_cast<float>(emission));
    }

    Blend blend(float strength) const {
        if (weight < 0.015f) return {};
        const float amount = std::min(1.0f, saturation * strength);
        const float scale = amount / weight;
        return {r * scale, g * scale, b * scale, amount};
    }
};

std::uint32_t parseColor(std::string_view text, std::uint32_t fallback) {
    if (text.starts_with('#')) text.remove_prefix(1);
    if (text.size() != 6 && text.size() != 8) return fallback;
    std::uint32_t result = 0;
    for (const char ch : text) {
        result <<= 4;
        if (ch >= '0' && ch <= '9') result |= ch - '0';
        else if (ch >= 'a' && ch <= 'f') result |= ch - 'a' + 10;
        else if (ch >= 'A' && ch <= 'F') result |= ch - 'A' + 10;
        else return fallback;
    }
    return text.size() == 8 ? result >> 8 : result;
}

Vec3 unpackColor(std::uint32_t color) {
    return {((color >> 16) & 0xFF) / 255.0f, ((color >> 8) & 0xFF) / 255.0f, (color & 0xFF) / 255.0f};
}

std::atomic_bool active{false};
std::shared_ptr<const Lighting> settings;
std::atomic<Clock::duration::rep> rebuildAfter{0};
std::atomic<int> cacheGeneration{0};

Emitter getEmitter(const ::Block* block) {
    if (!block) return {};
    try {
        const auto emission = static_cast<int>(block->getBlockType().mLightEmission.value);
        if (emission <= 0 || emission > 15) return {};
        const auto& fullName = block->getTypeName();
        if (fullName.size() > 256) return {};
        std::string_view name{fullName};
        const auto separator = name.find(':');
        if (separator != std::string_view::npos) name.remove_prefix(separator + 1);
        const auto has = [name](std::string_view part) { return name.find(part) != std::string_view::npos; };
        if (name == "light_block") return {};
        if (has("redstone_torch") || has("redstone_lamp") || has("redstone_ore")) return {emission, LightColor::Redstone};
        if (has("soul_torch") || has("soul_lantern") || has("soul_campfire") || name == "soul_fire") return {emission, LightColor::Soul};
        if (name == "sea_lantern" || name == "conduit" || has("sea_pickle")) return {emission, LightColor::Sea};
        if (has("copper_torch") || has("copper_lantern") || has("verdant_froglight") || name == "glow_lichen"
            || has("cave_vines") || has("end_portal_frame")) return {emission, LightColor::Green};
        if (has("pearlescent_froglight") || has("amethyst") || has("portal") || has("respawn_anchor") || has("sculk")) return {emission, LightColor::Purple};
        if (name == "end_rod" || name == "beacon") return {emission, LightColor::Pale};
        return {emission, LightColor::Warm};
    } catch (...) {
        return {};
    }
}

int gap(int position, int minimum, int maximum) {
    return std::max({minimum - position, position - maximum, 0});
}

std::size_t gridIndex(int x, int y, int z) { return (y * gridSide + z) * gridSide + x; }

// Light grid for one section: samples at gridStep spacing with a reach margin.
class LightField {
public:
    LightField(BlockPos origin, const Lighting& config) : mOrigin(origin), mSettings(config) {}

    void add(BlockPos sourceMin, BlockPos sourceMax, Emitter emitter) {
        const int reach = static_cast<int>(std::ceil(emitter.emission * mSettings.radiusScale));
        const auto& color = mSettings.colors[static_cast<std::size_t>(emitter.color)];
        const float inverseScale = 1.0f / mSettings.radiusScale;
        const auto lower = [this, reach](int low, int base) {
            return std::clamp((low - base - reach) / gridStep, 0, gridSide - 1);
        };
        const auto upper = [this, reach](int high, int base) {
            return std::clamp((high + 1 - base + reach) / gridStep, 0, gridSide - 1);
        };
        for (int y = lower(sourceMin.y, mOrigin.y); y <= upper(sourceMax.y, mOrigin.y); ++y) {
            const int worldY = mOrigin.y + y * gridStep;
            const int dy = gap(worldY, sourceMin.y, sourceMax.y + 1);
            if (dy >= reach) continue;
            for (int z = lower(sourceMin.z, mOrigin.z); z <= upper(sourceMax.z, mOrigin.z); ++z) {
                const int worldZ = mOrigin.z + z * gridStep;
                const int yz = dy + gap(worldZ, sourceMin.z, sourceMax.z + 1);
                if (yz >= reach) continue;
                for (int x = lower(sourceMin.x, mOrigin.x); x <= upper(sourceMax.x, mOrigin.x); ++x) {
                    const int worldX = mOrigin.x + x * gridStep;
                    const int distance = yz + gap(worldX, sourceMin.x, sourceMax.x + 1);
                    if (distance >= reach) continue;
                    const float remaining = emitter.emission - distance * inverseScale;
                    mLit = true;
                    mSamples[gridIndex(x, y, z)].add(color, remaining, emitter.emission, 1.0f);
                }
            }
        }
    }

    bool finish() {
        if (!mLit) return false;
        for (std::size_t index = 0; index < mSamples.size(); ++index) {
            mBlends[index] = mSamples[index].blend(mSettings.strength);
        }
        return true;
    }

    Blend at(float x, float y, float z) const {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)
            || x < -1.0f || y < -1.0f || z < -1.0f || x > 17.0f || y > 17.0f || z > 17.0f) return {};
        const float gx = std::clamp(x / gridStep, 0.0f, static_cast<float>(gridSide - 1));
        const float gy = std::clamp(y / gridStep, 0.0f, static_cast<float>(gridSide - 1));
        const float gz = std::clamp(z / gridStep, 0.0f, static_cast<float>(gridSide - 1));
        const int x0 = std::min(static_cast<int>(gx), gridSide - 2);
        const int y0 = std::min(static_cast<int>(gy), gridSide - 2);
        const int z0 = std::min(static_cast<int>(gz), gridSide - 2);
        const float fx = gx - x0;
        const float fy = gy - y0;
        const float fz = gz - z0;
        const auto mix = [](const Blend& first, const Blend& second, float amount) {
            return Blend{
                first.r + (second.r - first.r) * amount,
                first.g + (second.g - first.g) * amount,
                first.b + (second.b - first.b) * amount,
                first.amount + (second.amount - first.amount) * amount
            };
        };
        const Blend lowerFront = mix(mBlends[gridIndex(x0, y0, z0)], mBlends[gridIndex(x0 + 1, y0, z0)], fx);
        const Blend lowerBack = mix(mBlends[gridIndex(x0, y0, z0 + 1)], mBlends[gridIndex(x0 + 1, y0, z0 + 1)], fx);
        const Blend upperFront = mix(mBlends[gridIndex(x0, y0 + 1, z0)], mBlends[gridIndex(x0 + 1, y0 + 1, z0)], fx);
        const Blend upperBack = mix(mBlends[gridIndex(x0, y0 + 1, z0 + 1)], mBlends[gridIndex(x0 + 1, y0 + 1, z0 + 1)], fx);
        return mix(mix(lowerFront, lowerBack, fz), mix(upperFront, upperBack, fz), fy);
    }

private:
    BlockPos mOrigin;
    const Lighting& mSettings;
    bool mLit = false;
    std::array<LightSample, gridSize> mSamples{};
    std::array<Blend, gridSize> mBlends{};
};

// Emitter cache: one LightField per section, built once and reused across
// chunk rebuilds until settings change or a block edit invalidates it.
struct CacheKeyHash {
    std::size_t operator()(const BlockPos& pos) const noexcept {
        const auto hash = static_cast<std::uint64_t>(
            (static_cast<std::uint64_t>(static_cast<std::uint32_t>(pos.x)) << 32)
            ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(pos.y)) << 16)
            ^ static_cast<std::uint64_t>(static_cast<std::uint32_t>(pos.z)));
        return static_cast<std::size_t>(hash * 0x9E3779B97F4A7C15ull >> 32);
    }
};

struct CacheKeyEqual {
    bool operator()(const BlockPos& a, const BlockPos& b) const noexcept { return a.x == b.x && a.y == b.y && a.z == b.z; }
};

struct SectionCache {
    std::mutex mutex;
    int generation = 0;
    std::unordered_map<BlockPos, std::shared_ptr<const LightField>, CacheKeyHash, CacheKeyEqual> fields;
};

SectionCache& sectionCache() {
    static SectionCache cache;
    return cache;
}

std::shared_ptr<const LightField> buildField(BlockSource& region, BlockPos origin, const Lighting& config) {
    LightField field(origin, config);
    const int reach = static_cast<int>(std::ceil(15.0f * config.radiusScale));
    const auto separation = [](int current, int low, int high) {
        return std::max({low - current - sectionSize, current - high, 0});
    };
    const int firstY = std::max(region.minHeight() >> 4, (origin.y - reach) >> 4);
    const int lastY = std::min((region.maxHeight() - 1) >> 4, (origin.y + sectionSize + reach) >> 4);
    const int firstX = (origin.x - reach) >> 4;
    const int lastX = (origin.x + sectionSize + reach) >> 4;
    const int firstZ = (origin.z - reach) >> 4;
    const int lastZ = (origin.z + sectionSize + reach) >> 4;
    for (int z = firstZ; z <= lastZ; ++z) {
        for (int x = firstX; x <= lastX; ++x) {
            const int baseX = x * sectionSize;
            const int baseZ = z * sectionSize;
            const int horizontalGap = separation(baseX, origin.x, origin.x + sectionSize)
                                    + separation(baseZ, origin.z, origin.z + sectionSize);
            if (horizontalGap >= reach) continue;
            auto* chunk = region.chunk({x, z});
            if (!chunk) continue;
            for (int y = firstY; y <= lastY; ++y) {
                const int baseY = y * sectionSize;
                if (horizontalGap + separation(baseY, origin.y, origin.y + sectionSize) >= reach) continue;
                // Sample the section at gridStep resolution through the typed
                // block accessor (the PC equivalent of the palette scan).
                for (int ly = 0; ly < sectionSize; ly += gridStep) {
                    for (int lz = 0; lz < sectionSize; lz += gridStep) {
                        for (int lx = 0; lx < sectionSize; lx += gridStep) {
                            try {
                                const auto& block = chunk->getBlock(::ChunkBlockPos{lx, ly, lz, 0});
                                const auto emitter = getEmitter(&block);
                                if (emitter.emission == 0) continue;
                                const BlockPos position{baseX + lx, baseY + ly, baseZ + lz};
                                field.add(position, position, emitter);
                            } catch (...) {
                            }
                        }
                    }
                }
            }
        }
    }
    field.finish();
    return std::make_shared<const LightField>(std::move(field));
}

std::shared_ptr<const LightField> fieldFor(BlockSource& region, BlockPos origin, const Lighting& config) {
    auto& cache = sectionCache();
    const int generation = cacheGeneration.load(std::memory_order_acquire);
    {
        std::lock_guard lock(cache.mutex);
        if (cache.generation == generation) {
            if (auto it = cache.fields.find(origin); it != cache.fields.end()) return it->second;
        } else {
            cache.fields.clear();
            cache.generation = generation;
        }
    }
    auto built = buildField(region, origin, config);
    std::lock_guard lock(cache.mutex);
    cache.fields[origin] = built;
    return built;
}

void invalidateCache() { cacheGeneration.fetch_add(1, std::memory_order_acq_rel); }

// Vertex tint hook: runs while TerrainBuild marks a chunk build in progress.
const Lighting* activeLighting() {
    if (!active.load(std::memory_order_acquire)) return nullptr;
    auto lighting = std::atomic_load_explicit(&settings, std::memory_order_acquire);
    return lighting && lighting->strength > 0.001f ? lighting.get() : nullptr;
}

void tintVertex(::Tessellator& tessellator, float x, float y, float z) {
    const auto* lighting = activeLighting();
    if (!lighting) return;
    const auto* build = core::terrain::current();
    if (!build || !build->builder || !build->geometry) return;
    auto* region = build->builder->region();
    if (!region) return;
    try {
        const auto field = fieldFor(*region, build->geometry->position(), *lighting);
        const auto blend = field->at(x, y, z);
        if (blend.amount <= 0.001f) return;
        auto& packed = tessellator.mNextColor;
        if (!packed.has_value()) return;
        const auto value = packed.value();
        const auto keep = 1.0f - blend.amount;
        const auto channel = [keep](float base, float color) {
            return static_cast<std::uint32_t>(std::clamp(base * (keep + color) + 0.5f, 0.0f, 255.0f));
        };
        const auto red = static_cast<float>(value & 0xFF);
        const auto green = static_cast<float>((value >> 8) & 0xFF);
        const auto blue = static_cast<float>((value >> 16) & 0xFF);
        packed = (value & 0xFF000000u) | (channel(blue, blend.b) << 16) | (channel(green, blend.g) << 8)
               | channel(red, blend.r);
    } catch (...) {
    }
}

LL_TYPE_INSTANCE_HOOK(BtVertexHook, ll::memory::HookPriority::Normal, ::Tessellator, &::Tessellator::vertex, void, float x, float y, float z) {
    if (active.load(std::memory_order_acquire)) {
        try {
            tintVertex(*this, x, y, z);
        } catch (...) {
        }
    }
    origin(x, y, z);
}

LL_TYPE_INSTANCE_HOOK(
    BtBlockChangedHook,
    ll::memory::HookPriority::Normal,
    ::RenderChunkCoordinator,
    &::RenderChunkCoordinator::$onBlockChanged,
    void,
    ::BlockSource& source,
    ::BlockPos const& pos,
    uint layer,
    ::Block const& block,
    ::Block const& oldBlock,
    int updateFlags,
    ::ActorBlockSyncMessage const* syncMsg,
    ::BlockChangedEventTarget eventTarget,
    ::Actor* blockChangeSource
) {
    origin(source, pos, layer, block, oldBlock, updateFlags, syncMsg, eventTarget, blockChangeSource);
    if (!active.load(std::memory_order_acquire) || layer != 0) return;
    const auto lighting = activeLighting();
    if (!lighting) return;
    const auto current = getEmitter(&block);
    const auto previous = getEmitter(&oldBlock);
    if (current == previous) return;
    invalidateCache();
}

} // namespace

bool install(const Settings& input) {
    if (!core::terrain::install()) return false;
    static bool hooked = false;
    if (!hooked) {
        hooked = BtVertexHook::hook() == 0 && BtBlockChangedHook::hook() == 0;
        if (!hooked) return false;
    }
    updateSettings(input);
    setActive(true);
    return true;
}

void setActive(bool enable) {
    if (active.exchange(enable, std::memory_order_acq_rel) != enable) {
        rebuildAfter.store(Clock::now().time_since_epoch().count(), std::memory_order_release);
        invalidateCache();
    }
}

void updateSettings(const Settings& input) {
    auto next = std::make_shared<Lighting>();
    next->strength = std::isfinite(input.colorIntensity) ? std::clamp(input.colorIntensity, 0.0f, 1.0f) : 0.85f;
    next->radiusScale = std::isfinite(input.lightSpread) ? std::clamp(input.lightSpread, 0.5f, 1.5f) : 1.0f;
    next->throughWalls = input.lightThroughWalls;
    const std::array<std::string_view, defaultColors.size()> custom{
        input.redstoneColor, input.soulColor, input.seaColor, input.warmColor, input.purpleColor, input.greenColor
    };
    for (std::size_t index = 0; index < defaultColors.size(); ++index) {
        next->colors[index] = unpackColor(input.customizeColors ? parseColor(custom[index], defaultColors[index]) : defaultColors[index]);
    }
    const auto cool = next->colors[static_cast<std::size_t>(LightColor::Sea)];
    next->colors[static_cast<std::size_t>(LightColor::Pale)] =
        {0.76f + cool.x * 0.24f, 0.76f + cool.y * 0.24f, 0.76f + cool.z * 0.24f};
    std::atomic_store_explicit(&settings, std::move(next), std::memory_order_release);
    invalidateCache();
    if (active.load(std::memory_order_acquire)) {
        rebuildAfter.store((Clock::now() + std::chrono::milliseconds{160}).time_since_epoch().count(), std::memory_order_release);
    }
}

void onClientInstanceUpdate(sdk::ClientInstance* clientInstance) {
    auto deadline = rebuildAfter.load(std::memory_order_acquire);
    if (!deadline || deadline > Clock::now().time_since_epoch().count()) return;
    if (!core::terrain::invalidateAll(clientInstance)) return;
    rebuildAfter.compare_exchange_strong(deadline, 0, std::memory_order_acq_rel);
}

} // namespace bedrocktools::feature::coloredlights
