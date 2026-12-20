#pragma once
#include "CombatPositionReader.h"
#include "ModLanguage.h"
#include <cstdint>
#include <mutex>
#include <string>

namespace CombatStateReader {
// V2.74: exact fighter-state fields confirmed against the supplied
// TekkenGame-Win64-Shipping.exe.
//
// IsDown2 wrapper 0x006774E0 -> native 0x00254320.
// Native code resolves a fighter and tests dword [fighter+0x428]:
//   state -= 13; test state, 0xFFFFFFF9; sete
// Therefore the native predicate is true exactly for 13,15,17,19.
//
// IsRage wrapper 0x00677D50 -> native 0x00254820.
// Native code returns byte [fighter+0x781] != 0.
//
// GetNormalizedHP wrapper 0x00674D10 -> native 0x00253C40.
// Native code converts dword [fighter+0x1508] to float and multiplies by
// 0.01. Other supplied-EXE game code compares the same field with 0x64,
// confirming its native 0..100 percentage scale.
constexpr uintptr_t OFF_DOWN_STATE = 0x428;
constexpr uintptr_t OFF_RAGE       = 0x781;
constexpr uintptr_t OFF_HP_PERCENT = 0x1508;

inline bool IsDownState(int rawState) {
    return rawState==13 || rawState==15 || rawState==17 || rawState==19;
}

inline bool IsValidHpPercent(int hp) {
    return hp>=0 && hp<=100;
}

struct FighterState {
    bool valid=false;
    bool down=false;
    bool rage=false;
    int hpPercent=-1;
};

inline int DisplaySideForPlayer(int player,const CombatPositionReader::SidePair& sides) {
    if(player<0||player>1||!sides.valid()) return -1;
    const auto side=player==0?sides.p1:sides.p2;
    if(side==CombatPositionReader::Side::Left) return 0;
    if(side==CombatPositionReader::Side::Right) return 1;
    return -1;
}

inline std::wstring PlayerLabel(int player,const CombatPositionReader::SidePair* sides=nullptr) {
    std::wstring who=player==0
        ? T7_TEXT(L"1P",L"Gracz 1")
        : T7_TEXT(L"2P",L"Gracz 2");
    const int side=sides?DisplaySideForPlayer(player,*sides):-1;
    if(side==0) who+=T7_TEXT(L", left",L", lewa strona");
    else if(side==1) who+=T7_TEXT(L", right",L", prawa strona");
    return who;
}

inline std::wstring DescribeOne(int player,const FighterState& state,const CombatPositionReader::SidePair* sides=nullptr) {
    if(!state.valid)
        return player==0
            ? T7_TEXT(L"1P combat state unavailable.",L"Nie można odczytać stanu gracza 1.")
            : T7_TEXT(L"2P combat state unavailable.",L"Nie można odczytać stanu gracza 2.");

    std::wstring result=PlayerLabel(player,sides)+L": ";
    if(IsValidHpPercent(state.hpPercent))
        result+=T7_TEXT(L"health ",L"zdrowie ")+std::to_wstring(state.hpPercent)+T7_TEXT(L" percent",L" procent");
    else
        result+=T7_TEXT(L"health unavailable",L"zdrowie niedostępne");
    result+=state.down
        ? T7_TEXT(L", down",L", powalony")
        : T7_TEXT(L", not down",L", nie jest powalony");
    result+=state.rage
        ? T7_TEXT(L", Rage",L", Rage")
        : T7_TEXT(L", no Rage",L", bez Rage");
    return result;
}

inline std::wstring Describe(const FighterState& p1,const FighterState& p2,const CombatPositionReader::SidePair* sides=nullptr) {
    if(!p1.valid && !p2.valid)
        return T7_TEXT(L"Combat state unavailable.",L"Nie można odczytać stanu walki.");
    return DescribeOne(0,p1,sides)+L". "+DescribeOne(1,p2,sides)+L".";
}

struct DownPair {
    bool valid=false;
    bool p1=false;
    bool p2=false;
    bool operator==(const DownPair& other) const {
        return valid==other.valid && p1==other.p1 && p2==other.p2;
    }
    bool operator!=(const DownPair& other) const { return !(*this==other); }
};

inline DownPair DownFromStates(const FighterState& p1,const FighterState& p2) {
    if(!p1.valid || !p2.valid) return {};
    return {true,p1.down,p2.down};
}

inline std::wstring DownChangeText(const DownPair& before,const DownPair& after,const CombatPositionReader::SidePair* sides=nullptr) {
    if(!before.valid || !after.valid) return L"";
    std::wstring out;
    auto add=[&](int player,bool down) {
        if(!out.empty()) out+=L". ";
        out+=PlayerLabel(player,sides);
        out+=down
            ? T7_TEXT(L": down",L": powalony")
            : T7_TEXT(L": down state ended",L": już nie jest powalony");
    };
    if(before.p1!=after.p1) add(0,after.p1);
    if(before.p2!=after.p2) add(1,after.p2);
    if(!out.empty()) out+=L".";
    return out;
}

class DownTracker {
public:
    bool Enabled() const { return enabled_; }
    std::wstring Toggle() {
        enabled_=!enabled_;
        Reset();
        return enabled_?T7_TEXT(L"Down announcements on.",L"Komunikaty powalenia włączone.")
                       :T7_TEXT(L"Down announcements off.",L"Komunikaty powalenia wyłączone.");
    }
    static constexpr uint64_t STABILITY_MS=80;
    static constexpr uint64_t INVALID_RESET_MS=500;

    std::wstring Observe(const DownPair& current,uint64_t now,const CombatPositionReader::FightIdentity* identity=nullptr,const CombatPositionReader::SidePair* sides=nullptr) {
        if(!enabled_) return L"";
        if(!current.valid) {
            candidate_={};
            candidateSince_=0;
            if(!invalidSince_) invalidSince_=now;
            if(now-invalidSince_>=INVALID_RESET_MS) {
                haveStable_=false;
                stable_={};
                haveIdentity_=false;
                identity_={};
            }
            return L"";
        }
        invalidSince_=0;
        if(identity && identity->valid()) {
            if(!haveIdentity_ || *identity!=identity_) {
                identity_=*identity;
                haveIdentity_=true;
                stable_=current;
                haveStable_=true;
                candidate_={};
                candidateSince_=0;
                return L"";
            }
        }
        if(!haveStable_) {
            stable_=current;
            haveStable_=true;
            candidate_={};
            candidateSince_=0;
            return L"";
        }
        if(current==stable_) {
            candidate_={};
            candidateSince_=0;
            return L"";
        }
        if(current!=candidate_) {
            candidate_=current;
            candidateSince_=now;
            return L"";
        }
        if(now-candidateSince_<STABILITY_MS) return L"";
        const DownPair before=stable_;
        stable_=current;
        candidate_={};
        candidateSince_=0;
        return DownChangeText(before,stable_,sides);
    }

    void Reset() {
        haveStable_=false;
        stable_={};
        candidate_={};
        candidateSince_=0;
        invalidSince_=0;
        haveIdentity_=false;
        identity_={};
    }
private:
    bool enabled_=true;
    bool haveStable_=false;
    DownPair stable_{};
    DownPair candidate_{};
    uint64_t candidateSince_=0;
    uint64_t invalidSince_=0;
    bool haveIdentity_=false;
    CombatPositionReader::FightIdentity identity_{};
};

#ifdef _WIN32
inline bool ReadFighterState(uintptr_t fighter,FighterState& out) {
    out={};
    if(!fighter) return false;
    int rawDown=0;
    unsigned char rawRage=0;
    int hp=0;
    if(!CombatPositionReader::Read(fighter+OFF_DOWN_STATE,rawDown) ||
       !CombatPositionReader::Read(fighter+OFF_RAGE,rawRage) ||
       !CombatPositionReader::Read(fighter+OFF_HP_PERCENT,hp))
        return false;
    // Invalid HP is treated as a torn/stale fighter snapshot rather than
    // being clamped into a believable value.
    if(!IsValidHpPercent(hp)) return false;
    out.valid=true;
    out.down=IsDownState(rawDown);
    out.rage=rawRage!=0;
    out.hpPercent=hp;
    return true;
}

inline bool ReadPair(uintptr_t moduleBase,FighterState& p1,FighterState& p2,CombatPositionReader::FightIdentity* identity=nullptr,CombatPositionReader::SidePair* sides=nullptr) {
    p1={};p2={};
    if(identity) *identity={};
    if(sides) *sides={};
    uintptr_t context=0,fighter1=0,fighter2=0;
    if(!CombatPositionReader::ReadFighterPointers(moduleBase,context,fighter1,fighter2))
        return false;
    FighterState a,b;
    if(!ReadFighterState(fighter1,a) || !ReadFighterState(fighter2,b))
        return false;
    int rawSide1=-1,rawSide2=-1;
    const bool haveSides=CombatPositionReader::Read(fighter1+CombatPositionReader::OFF_SIDE,rawSide1) &&
                         CombatPositionReader::Read(fighter2+CombatPositionReader::OFF_SIDE,rawSide2);
    if(!CombatPositionReader::VerifyFighterPointers(moduleBase,context,fighter1,fighter2))
        return false;
    p1=a;p2=b;
    if(identity) *identity={context,fighter1,fighter2};
    if(sides && haveSides) {
        sides->p1=CombatPositionReader::DecodeSide(rawSide1);
        sides->p2=CombatPositionReader::DecodeSide(rawSide2);
        if(!sides->valid()) *sides={};
    }
    return true;
}

inline std::wstring Snapshot(uintptr_t moduleBase) {
    FighterState p1,p2; CombatPositionReader::SidePair sides;
    if(!moduleBase || !ReadPair(moduleBase,p1,p2,nullptr,&sides))
        return T7_TEXT(L"Combat state unavailable.",L"Nie można odczytać stanu walki.");
    return Describe(p1,p2,sides.valid()?&sides:nullptr);
}

static std::mutex gDownMutex;
static DownTracker gDownTracker;

inline std::wstring Toggle() {
    std::lock_guard<std::mutex> guard(gDownMutex);
    return gDownTracker.Toggle();
}

inline std::wstring Flush(uintptr_t moduleBase,uint64_t now,bool foreground) {
    std::lock_guard<std::mutex> guard(gDownMutex);
    if(!foreground || !moduleBase) { gDownTracker.Reset(); return L""; }
    if(!gDownTracker.Enabled()) return L"";
    FighterState p1,p2; CombatPositionReader::FightIdentity identity; CombatPositionReader::SidePair sides;
    if(!ReadPair(moduleBase,p1,p2,&identity,&sides))
        return gDownTracker.Observe({},now);
    return gDownTracker.Observe(DownFromStates(p1,p2),now,&identity,sides.valid()?&sides:nullptr);
}

inline void ResetObservation() {
    std::lock_guard<std::mutex> guard(gDownMutex);
    gDownTracker.Reset();
}
#else
inline std::wstring Toggle() { return L""; }
inline std::wstring Snapshot(uintptr_t) {
    return T7_TEXT(L"Combat state unavailable.",L"Nie można odczytać stanu walki.");
}
inline std::wstring Flush(uintptr_t,uint64_t,bool) { return L""; }
inline void ResetObservation() {}
#endif

}
