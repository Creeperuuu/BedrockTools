#pragma once

#include <cstddef>
#include <cstdint>
#include <new>
#include <pl/memory/Hook.hpp>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace bedrocktools::hooks {

using LibraryHandle = void*;

struct State {
    void* target;
    void* detour;
};

using Handle = State*;

inline LibraryHandle openLibrary(const char* libraryName) {
    if (!libraryName) return nullptr;
#ifdef _WIN32
    HMODULE handle = GetModuleHandleA(libraryName);
    if (handle) return handle;
    // .dll/.exe names load through LoadLibrary when not yet mapped.
    return reinterpret_cast<void*>(LoadLibraryA(libraryName));
#else
    void* handle = dlopen(libraryName, RTLD_NOW | RTLD_NOLOAD);
    return handle ? handle : dlopen(libraryName, RTLD_NOW);
#endif
}

inline int closeLibrary(LibraryHandle handle) {
    if (!handle) return 0;
#ifdef _WIN32
    (void)handle; // module handles stay loaded for the process lifetime
    return 0;
#else
    return dlclose(handle);
#endif
}

inline std::uintptr_t symbol(LibraryHandle handle, const char* name) {
    if (!handle || !name) return 0;
#ifdef _WIN32
    HMODULE module = static_cast<HMODULE>(handle);
    return reinterpret_cast<std::uintptr_t>(reinterpret_cast<void*>(GetProcAddress(module, name)));
#else
    return reinterpret_cast<std::uintptr_t>(dlsym(handle, name));
#endif
}

inline Handle install(void* target, void* detour, void** original) {
    if (!target || !detour) return nullptr;
    if (pl::memory::hook(target, detour, original) != 0) return nullptr;
    auto* state = new (std::nothrow) State{target, detour};
    if (state) return state;
    pl::memory::unhook(target, detour);
    return nullptr;
}

inline void remove(Handle hook) {
    if (!hook) return;
    pl::memory::unhook(hook->target, hook->detour);
    delete hook;
}

}
