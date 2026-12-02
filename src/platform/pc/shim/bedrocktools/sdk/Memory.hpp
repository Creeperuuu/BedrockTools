#pragma once

// PC implementation of the sdk memory helpers: x86-64 call decoding and
// VirtualProtect based memory patching replace the POSIX/ARM64 originals.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace bedrocktools::sdk {

// Name kept from the Android port; on x86-64 it follows an E8 rel32 call.
inline std::uintptr_t followArm64Call(std::uintptr_t address) {
    if (!address) return 0;
    auto* bytes = reinterpret_cast<const std::uint8_t*>(address);
    if (bytes[0] == 0xE8) {
        std::int32_t relative = 0;
        std::memcpy(&relative, bytes + 1, sizeof(relative));
        return address + 5 + static_cast<std::uintptr_t>(static_cast<std::intptr_t>(relative));
    }
    return 0;
}

inline bool makeWritableExecutable(void* address, std::size_t size) {
    if (!address || size == 0) return false;
    DWORD oldProtect = 0;
    return VirtualProtect(address, size, PAGE_EXECUTE_READWRITE, &oldProtect) != 0;
}

inline bool patchMemory(void* address, const void* data, std::size_t size) {
    if (!address || !data || size == 0) return false;
    DWORD oldProtect = 0;
    if (!VirtualProtect(address, size, PAGE_EXECUTE_READWRITE, &oldProtect)) return false;
    std::memcpy(address, data, size);
    DWORD restore = 0;
    VirtualProtect(address, size, oldProtect, &restore);
    FlushInstructionCache(GetCurrentProcess(), address, size);
    return true;
}

template <class T>
T& field(void* object, std::size_t offset) {
    return *reinterpret_cast<T*>(reinterpret_cast<std::uintptr_t>(object) + offset);
}

template <class T>
const T& field(const void* object, std::size_t offset) {
    return *reinterpret_cast<const T*>(reinterpret_cast<std::uintptr_t>(object) + offset);
}

template <class Return, class... Args>
Return virtualCall(void* instance, std::size_t index, Args&&... args) {
    auto table = *reinterpret_cast<void***>(instance);
    auto function = reinterpret_cast<Return (*)(void*, Args...)>(table[index]);
    return function(instance, std::forward<Args>(args)...);
}

} // namespace bedrocktools::sdk
