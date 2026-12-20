#pragma once
#include <cstdint>
#include <cstddef>

// Keeps duplicate-speech caches scoped to the currently active native Scaleform movie.
// The caller owns the reset operation; this class stores only opaque owner identities.
namespace BatchOwnerReentry {
class Table {
public:
    static constexpr std::size_t kSlots=16;
    bool Changed(std::size_t slot,std::uintptr_t owner) {
        if (slot>=kSlots || !owner) return false;
        if (owners_[slot]==owner) return false;
        owners_[slot]=owner;
        return true;
    }
    void Reset(std::size_t slot) {
        if (slot<kSlots) owners_[slot]=0;
    }
    void ResetAll() {
        for (auto& o:owners_) o=0;
    }
    std::uintptr_t Owner(std::size_t slot) const {
        return slot<kSlots?owners_[slot]:0;
    }
private:
    std::uintptr_t owners_[kSlots]{};
};
}
