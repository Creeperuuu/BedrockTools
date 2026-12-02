#pragma once

// PC implementation of pl::memory signature resolution.
// Android ARM64 byte patterns do not apply to the Windows x64 client; on PC the
// port resolves everything through LeviLamina's symbol provider (PDB-derived)
// and MSVC vftable symbols, so pattern scanning is a no-op that resolves nothing
// and callers fall back to their vtable / typed paths.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace pl::memory {

inline std::map<std::string, std::uintptr_t>
resolveSignatures(const std::vector<std::string>& patterns, const char* /*library*/) {
    return {};
}

} // namespace pl::memory
