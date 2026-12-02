#pragma once

// PC (LeviLamina / Windows) implementation of the pl:: launcher API surface.
// On Android these headers come from the preloader package; on Windows this
// shim directory takes their place (xmake adds it first on the include path).

#include <filesystem>
#include <string>

namespace pl::mod {

class ModContext {
public:
    ModContext() = default;
    ModContext(std::string id, std::filesystem::path configDir, std::filesystem::path resourceDir)
        : mId(std::move(id)),
          mConfigDir(std::move(configDir)),
          mResourceDir(std::move(resourceDir)) {}

    const std::string& id() const { return mId; }
    const std::filesystem::path& configDir() const { return mConfigDir; }
    const std::filesystem::path& resourceDir() const { return mResourceDir; }
    // Android-specific; always null on PC.
    void* javaVm() const { return nullptr; }

private:
    std::string mId;
    std::filesystem::path mConfigDir;
    std::filesystem::path mResourceDir;
};

// Filled in by PcPlShim.cpp from the LeviLamina NativeMod (data dir / resource dir).
ModContext& pcContext();

} // namespace pl::mod

#include "ll/api/mod/RegisterHelper.h"

// pl::mod::ModContext&-taking entry points are adapted to the LL RegisterHelper
// contract (methods without arguments) through a thin forwarding type.
#define PL_REGISTER_MOD(Type, Instance)                                                                   \
    namespace pl_register_detail {                                                                        \
    struct Type##PcAdapter {                                                                              \
        bool load() { return (Instance).load(pl::mod::pcContext()); }                                     \
        bool enable() { return (Instance).enable(pl::mod::pcContext()); }                                 \
        bool disable() { return (Instance).disable(pl::mod::pcContext()); }                               \
        bool unload() { return (Instance).unload(pl::mod::pcContext()); }                                 \
    };                                                                                                    \
    struct Type##PcAdapterHolder {                                                                        \
        Type##PcAdapter adapter;                                                                          \
        static Type##PcAdapterHolder& get() {                                                             \
            static Type##PcAdapterHolder holder;                                                          \
            return holder;                                                                                \
        }                                                                                                 \
    };                                                                                                    \
    }                                                                                                     \
    LL_REGISTER_MOD(pl_register_detail::Type##PcAdapter, pl_register_detail::Type##PcAdapterHolder::get().adapter)
