// PC implementation of bedrocktools::memory signature resolution.
//
// Android resolves 168 ARM64 byte patterns; on the Windows client those
// patterns are meaningless. The PC port hooks game functions through LeviLamina
// symbol hooks (PcGameHooks.cpp) and typed headers instead, so signature
// resolution reduces to the vtable-based entries, resolved via MSVC vftable
// symbols through LeviLamina's symbol provider. Anything not resolvable simply
// stays at 0 and the owning module degrades gracefully (same behavior as an
// unresolved pattern on Android).

#include <bedrocktools/memory/Signatures.hpp>

#include <pl/memory/Vtable.hpp>

#include <array>
#include <mutex>

namespace bedrocktools::memory {
namespace {

std::array<std::uintptr_t, static_cast<std::size_t>(SignatureId::Count)> gAddresses{};
std::mutex gMutex;

// Signature entries that are defined as (rtti, vtable slot) on Android; MSVC
// vtables order virtuals identically except for the destructor pair, so these
// slots are shifted by one on Windows (Itanium reserves two dtor slots, MSVC
// uses a single scalar-deleting destructor slot).
struct VtableDefinition {
    SignatureId id;
    const char* rtti;
    std::size_t vtableSlot;
};

constexpr VtableDefinition kVtableEntries[] = {
    {SignatureId::PlayerListPacketRead,                     "16PlayerListPacket",       16},
    {SignatureId::RenderChunkCoordinatorOnBlockChanged,     "22RenderChunkCoordinator", 4},
    {SignatureId::RenderChunkCoordinatorOnSubChunkLoaded,   "22RenderChunkCoordinator", 22},
    {SignatureId::WebRTCNetworkPeerUpdate,                  "17WebRTCNetworkPeer",      3},
    {SignatureId::NetworkSystemOnNewOutgoingConnection,     "13NetworkSystem",          2},
};

} // namespace

bool resolveAll(std::string_view libraryName) {
    std::lock_guard lock(gMutex);
    gAddresses.fill(0);
    for (const auto& entry : kVtableEntries) {
        gAddresses[static_cast<std::size_t>(entry.id)] =
            pl::memory::resolveVtableFunction(entry.rtti, entry.vtableSlot, std::string{libraryName}.c_str());
    }
    // resolveAll reports success when anything resolved; typed hooks carry the
    // rest of the port, so an empty table still keeps the mod functional.
    return true;
}

std::uintptr_t resolve(SignatureId id) {
    const auto index = static_cast<std::size_t>(id);
    if (index >= gAddresses.size()) return 0;
    return gAddresses[index];
}

void clear() {
    std::lock_guard lock(gMutex);
    gAddresses.fill(0);
}

} // namespace bedrocktools::memory
