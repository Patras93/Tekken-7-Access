#pragma once
#include "ModLanguage.h"
#include "CombatPositionReader.h"
#include <cstdint>
#include <string>

namespace RoundWinReader {
// Verified against the supported TekkenGame-Win64-Shipping.exe.
// Native caller 0x00307190 loads the table at VA 0x1434CD500, iterates
// exactly two records with a 0xF0-byte stride and treats dword +0x00 as the
// number of visible round-win markers. For each player it calls 0x004C5850
// with markIndex = 0 .. count-1. 0x004C5850 later converts logical player
// index to the current display side before invoking _root.TurnWinMarkOn.
constexpr uintptr_t RVA_ROUND_WIN_TABLE = 0x034CD500;
constexpr uintptr_t ROUND_WIN_STRIDE = 0xF0;
constexpr uintptr_t OFF_WIN_COUNT = 0x00;
constexpr int MAX_NATIVE_WIN_MARKERS = 5;

struct Counts {
    int p1=0;
    int p2=0;
    bool valid=false;
};

inline bool ValidCount(int value) {
    return value>=0 && value<=MAX_NATIVE_WIN_MARKERS;
}

inline int CountFromMarkIndex(int markIndex) {
    return (markIndex>=0 && markIndex<MAX_NATIVE_WIN_MARKERS) ? markIndex+1 : -1;
}

inline std::wstring Describe(const Counts& counts) {
    if(!counts.valid || !ValidCount(counts.p1) || !ValidCount(counts.p2))
        return T7_TEXT(L"Round score unavailable.",L"Nie można odczytać wyniku rund.");
    const std::wstring en=L"Round score. 1P: "+std::to_wstring(counts.p1)+L". 2P: "+std::to_wstring(counts.p2)+L".";
    const std::wstring pl=L"Wynik rund. Gracz 1: "+std::to_wstring(counts.p1)+L". Gracz 2: "+std::to_wstring(counts.p2)+L".";
    return ModLanguage::Span(en,pl);
}

#ifdef _WIN32
inline bool ReadCounts(uintptr_t moduleBase,Counts& out) {
    out={};
    if(!moduleBase) return false;

    // Refuse stale menu-time values. The same verified battle identity guard
    // used by the combat position reader must be live before score data is used.
    uintptr_t context=0,fighter1=0,fighter2=0;
    if(!CombatPositionReader::ReadFighterPointers(moduleBase,context,fighter1,fighter2))
        return false;

    int p1=-1,p2=-1;
    if(!CombatPositionReader::Read(moduleBase+RVA_ROUND_WIN_TABLE+OFF_WIN_COUNT,p1) ||
       !CombatPositionReader::Read(moduleBase+RVA_ROUND_WIN_TABLE+ROUND_WIN_STRIDE+OFF_WIN_COUNT,p2))
        return false;
    if(!ValidCount(p1)||!ValidCount(p2)) return false;
    if(!CombatPositionReader::VerifyFighterPointers(moduleBase,context,fighter1,fighter2))
        return false;

    out={p1,p2,true};
    return true;
}
#else
inline bool ReadCounts(uintptr_t,Counts& out) { out={}; return false; }
#endif
}
