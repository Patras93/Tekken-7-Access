#pragma once
#include <cstdint>

namespace TournamentSelectionReader {

struct Tracker {
    int selected=-1;
    uint64_t generation=0;

    void Reset() {
        selected=-1;
        generation=0;
    }

    bool Select(int row) {
        const int next=(row>=0 && row<7)?row:-1;
        if(next==selected) return false;
        selected=next;
        ++generation;
        return true;
    }

    bool IsSelected(int row) const {
        return row>=0 && row<7 && row==selected;
    }
};

} // namespace TournamentSelectionReader
