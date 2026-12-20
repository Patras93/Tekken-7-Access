#pragma once
#include "CombatPositionReader.h"

namespace RageIdentityTracker {
struct Event {
    int player=-1;
    int state=-1;      // 0 ended/inactive, 1 active
    int eventSide=-1;  // native HUD side when the event fired
    bool valid=false;
};

inline int PlayerForDisplaySide(int side,const CombatPositionReader::SidePair& sides) {
    if(side<0||side>1||!sides.valid()) return -1;
    const auto wanted=side==0?CombatPositionReader::Side::Left:CombatPositionReader::Side::Right;
    if(sides.p1==wanted) return 0;
    if(sides.p2==wanted) return 1;
    return -1;
}

inline int DisplaySideForPlayer(int player,const CombatPositionReader::SidePair& sides) {
    if(player<0||player>1||!sides.valid()) return -1;
    const auto side=player==0?sides.p1:sides.p2;
    if(side==CombatPositionReader::Side::Left) return 0;
    if(side==CombatPositionReader::Side::Right) return 1;
    return -1;
}

class Tracker {
    int state_[2]={-1,-1};
public:
    void Reset(){state_[0]=state_[1]=-1;}
    int State(int player) const {return player>=0&&player<2?state_[player]:-1;}

    // Native RageOn/RageOff arguments identify a display side. Resolve that
    // side through the already-verified PlayerOnRightSide data before changing
    // logical player state. This makes a pure HUD redraw during a cross-up
    // silent: left-off/right-on does not become a fake P2-off/P1-on transition
    // when the logical fighters' Rage states did not actually change.
    bool ObserveDisplaySide(int displaySide,bool on,bool initialize,
                            const CombatPositionReader::SidePair& sides,Event& out) {
        out={};
        const int player=PlayerForDisplaySide(displaySide,sides);
        if(player<0) return false;
        const int previous=state_[player];
        state_[player]=(int)on;
        if(initialize) return false;
        if(previous==(int)on) return false;
        // Preserve the mod's existing behavior: an initial active transition is
        // useful, while an initial inactive state is baseline only.
        if(!on && previous!=1) return false;
        out={player,(int)on,displaySide,true};
        return true;
    }
};
}
