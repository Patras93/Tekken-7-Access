#pragma once
#include <cstdint>
#include <cstring>

// V3.20.15 SAFE: immediate Pause Menu cursor model for all native modes
// whose cursor->action table is verified in tekken.zip.
//
// tekken.zip verification:
// - SwfPauseMenu input/navigation function: RVA 0x004F4A00
// - every normal cursor change calls the already-hooked global animation
//   setter RVA 0x00453950 with native state "Select" and returns at
//   RVA 0x004F4AD1
// - native helper RVA 0x004F3F20 maps mode + cursor to action using:
//     mode 0 -> RVA 0x02845B48, 8 int32 rows
//     mode 1 -> RVA 0x02845B68, 6 int32 rows
//     mode 2 -> RVA 0x02845B80, 8 int32 rows
//     mode 3 -> RVA 0x02845BA0, 8 int32 rows
//     mode 4 -> RVA 0x02845BC0, 8 int32 rows
//     mode 5 -> RVA 0x02845BE0, 4 int32 rows
//     mode 6 -> RVA 0x02845BF0, 6 int32 rows
//     mode 7 -> no action-table branch (native helper returns immediately)
//     mode 8 -> RVA 0x02845C08, 4 int32 rows
//
// This helper installs no hook. It only filters an event already visible to
// StoryAnimationHook and safely reads the game's own verified action table.
// Mode 7 intentionally remains on the legacy post-original fallback because
// tekken.zip does not provide a cursor->action table for it.
namespace PauseMenuFastCursor {

constexpr std::uintptr_t RVA_PAUSE_SELECT_RETURN = 0x004F4AD1;

struct NativeModeTable {
    std::uintptr_t rva;
    int maxRows;
};

inline bool TableForMode(int mode, NativeModeTable& out) {
    switch(mode) {
    case 0: out={0x02845B48,8}; return true;
    case 1: out={0x02845B68,6}; return true;
    case 2: out={0x02845B80,8}; return true;
    case 3: out={0x02845BA0,8}; return true;
    case 4: out={0x02845BC0,8}; return true;
    case 5: out={0x02845BE0,4}; return true;
    case 6: out={0x02845BF0,6}; return true;
    case 8: out={0x02845C08,4}; return true;
    default: out={0,0}; return false;
    }
}

inline bool IsPauseSelect(std::uintptr_t caller,const char* state,int mode) {
    NativeModeTable table{};
    return caller==RVA_PAUSE_SELECT_RETURN &&
           state && std::strcmp(state,"Select")==0 &&
           TableForMode(mode,table);
}

inline int ActionFromNativeTable(const int* table,int cursor,int count,int maxRows) {
    if(!table || maxRows<=0 || count<=0 || count>maxRows ||
       cursor<0 || cursor>=count)
        return -1;
    return table[cursor];
}

// Backward-compatible V3.20.10 names used by older regression tests.
constexpr std::uintptr_t RVA_TREASURE_SELECT_RETURN = RVA_PAUSE_SELECT_RETURN;
constexpr std::uintptr_t RVA_TREASURE_ACTION_TABLE  = 0x02845BC0;
constexpr int TREASURE_MODE = 4;
constexpr int MAX_TREASURE_ROWS = 8;

inline bool IsTreasureSelect(std::uintptr_t caller,const char* state,int mode) {
    return mode==TREASURE_MODE && IsPauseSelect(caller,state,mode);
}

inline int ActionFromNativeTable(const int* table,int cursor,int count) {
    return ActionFromNativeTable(table,cursor,count,MAX_TREASURE_ROWS);
}

} // namespace PauseMenuFastCursor
