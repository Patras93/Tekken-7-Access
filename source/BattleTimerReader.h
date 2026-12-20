#pragma once
#include <cstdint>

namespace BattleTimerReader {
// Native _root.SetBattleTime supplies an integer second value.  These are
// accessibility announcement thresholds only; no game state is inferred from
// them.  V2.90 fills the previously silent final 3-2-1 countdown.
inline bool IsAnnouncementSecond(int seconds) {
    switch (seconds) {
    case 30:
    case 10:
    case 5:
    case 3:
    case 2:
    case 1:
    case 0:
        return true;
    default:
        return false;
    }
}

inline bool ShouldAnnounce(int previous,int current) {
    if (previous<0 || current<0 || current>=previous)
        return false;
    return IsAnnouncementSecond(current);
}

inline bool IsTimerReset(int previous,int current) {
    return (current==-1) || (previous>=0 && current>previous);
}
}
