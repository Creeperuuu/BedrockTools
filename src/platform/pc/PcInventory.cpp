// PC implementation of InventoryAccess using typed LeviLamina headers instead
// of Android inventory offsets: walks the player's container slots and matches
// item identifiers through ItemStackBase::getRawNameId.

#include "core/InventoryAccess.hpp"

#include <bedrocktools/sdk/world/Actor.hpp>

#include "mc/world/actor/player/Player.h"
#include "mc/world/actor/player/Inventory.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/item/ItemStackBase.h"
#include "mc/world/item/Item.h"
#include "mc/world/inventory/FillingContainer.h"

#include <algorithm>

namespace bedrocktools::core {

InventoryAccess& InventoryAccess::get() {
    static InventoryAccess access;
    return access;
}

void InventoryAccess::initialize() {
    // Typed headers resolve everything; the Android offhand signature hook is
    // not needed on PC.
}

int InventoryAccess::countStack(const void* stack, std::string_view identifierPart) const {
    if (!stack || identifierPart.empty()) return 0;
    auto* itemStack = reinterpret_cast<const ::ItemStack*>(stack);
    try {
        if (itemStack->mCount == 0 || !itemStack->mItem) return 0;
        const auto rawName = itemStack->getRawNameId();
        if (rawName.find(identifierPart) != std::string::npos) return itemStack->mCount;
        const auto description = itemStack->getDescriptionId();
        if (description.find(identifierPart) != std::string::npos) return itemStack->mCount;
    } catch (...) {
    }
    return 0;
}

int InventoryAccess::countItems(const sdk::Player* player, std::string_view identifierPart) const {
    if (!player || identifierPart.empty()) return 0;
    auto* typedPlayer = reinterpret_cast<const ::Player*>(player);
    int total = 0;
    try {
        auto& inventory = typedPlayer->getInventory();
        const int size = inventory.getContainerSize();
        for (int slot = 0; slot < size; ++slot) {
            const auto& stack = inventory.getItem(slot);
            total += countStack(&stack, identifierPart);
        }
    } catch (...) {
    }
    return total;
}

} // namespace bedrocktools::core
