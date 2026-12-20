#pragma once
#include "ModLanguage.h"
#include <cstdint>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>
#ifdef _WIN32
#include <windows.h>
#endif

namespace CombatPositionReader {
// Confirmed against the supplied TekkenGame-Win64-Shipping.exe.
// GetFighterOrgPos (0x002531E0) guards on 0x034CE030, resolves a fighter
// through the pointer table at 0x034E9970, then reads +E0/+E4/+E8.
//
// Build D.2 adds side/orientation using the game's reflected PlayerOnRightSide
// path.  PlayerOnRightSide wrapper 0x0067A940 calls native 0x0024B650;
// native 0x0024B650 resolves the fighter through 0x00759120 and returns true
// exactly when dword [fighter+0x14D4] == 1.  Resolver 0x00759120 indexes the
// same fighter table at 0x034E9970, so no coordinate heuristic is required.
constexpr uintptr_t RVA_BATTLE_CONTEXT = 0x034CE030;
constexpr uintptr_t RVA_FIGHTER_TABLE  = 0x034E9970;
constexpr uintptr_t OFF_E0 = 0xE0;
constexpr uintptr_t OFF_E4 = 0xE4;
constexpr uintptr_t OFF_E8 = 0xE8;
constexpr uintptr_t OFF_SIDE = 0x14D4;
constexpr float NATIVE_SCALE = 0.1f;

struct Vec3 {
    float x=0.0f;
    float y=0.0f;
    float z=0.0f;
    bool valid=false;
};

enum class Side : int {
    Unknown=-1,
    Left=0,
    Right=1
};

struct SidePair {
    Side p1=Side::Unknown;
    Side p2=Side::Unknown;
    bool valid() const {
        return (p1==Side::Left && p2==Side::Right) ||
               (p1==Side::Right && p2==Side::Left);
    }
};

struct FightIdentity {
    uintptr_t context=0;
    uintptr_t fighter1=0;
    uintptr_t fighter2=0;
    bool valid() const { return context && fighter1 && fighter2 && fighter1!=fighter2; }
};

inline bool operator==(const FightIdentity& a,const FightIdentity& b) {
    return a.context==b.context && a.fighter1==b.fighter1 && a.fighter2==b.fighter2;
}
inline bool operator!=(const FightIdentity& a,const FightIdentity& b) { return !(a==b); }

inline bool operator==(const SidePair& a,const SidePair& b) {
    return a.p1==b.p1 && a.p2==b.p2;
}
inline bool operator!=(const SidePair& a,const SidePair& b) { return !(a==b); }

inline Side DecodeSide(int raw) {
    if(raw==0) return Side::Left;
    if(raw==1) return Side::Right;
    return Side::Unknown;
}

inline std::wstring OrientationText(const SidePair& sides) {
    if(!sides.valid())
        return T7_TEXT(L"Side orientation unavailable.",L"Nie można odczytać orientacji stron.");
    if(sides.p1==Side::Left)
        return T7_TEXT(L"1P is on the left. 2P is on the right.",
                       L"Gracz 1 jest po lewej. Gracz 2 jest po prawej.");
    return T7_TEXT(L"1P is on the right. 2P is on the left.",
                   L"Gracz 1 jest po prawej. Gracz 2 jest po lewej.");
}

inline std::wstring SideChangeText(const SidePair& sides) {
    if(!sides.valid()) return L"";
    if(sides.p1==Side::Left)
        return T7_TEXT(L"Side change. 1P left. 2P right.",
                       L"Zmiana stron. Gracz 1 po lewej. Gracz 2 po prawej.");
    return T7_TEXT(L"Side change. 1P right. 2P left.",
                   L"Zmiana stron. Gracz 1 po prawej. Gracz 2 po lewej.");
}

inline bool FiniteReasonable(float v) {
    // This is corruption protection, not a gameplay boundary.
    return std::isfinite(v) && std::fabs(v) < 100000000.0f;
}

inline Vec3 Decode(float rawE0,float rawE4,float rawE8) {
    if(!FiniteReasonable(rawE0)||!FiniteReasonable(rawE4)||!FiniteReasonable(rawE8)) return {};
    Vec3 v;
    // Native GetFighterOrgPos output order from 0x002531E0:
    // X = +E8 * 0.1, Y = -(+E0) * 0.1, Z = +E4 * 0.1.
    v.x=rawE8*NATIVE_SCALE;
    v.y=-rawE0*NATIVE_SCALE;
    v.z=rawE4*NATIVE_SCALE;
    v.valid=FiniteReasonable(v.x)&&FiniteReasonable(v.y)&&FiniteReasonable(v.z);
    return v;
}

inline float PlanarDistance(const Vec3& a,const Vec3& b) {
    if(!a.valid||!b.valid) return -1.0f;
    const double dx=(double)a.x-(double)b.x;
    const double dy=(double)a.y-(double)b.y;
    const double d=std::sqrt(dx*dx+dy*dy);
    return std::isfinite(d) && d<100000000.0 ? (float)d : -1.0f;
}

inline std::wstring Number(float value,bool polish) {
    std::wostringstream ss;
    ss.setf(std::ios::fixed);
    ss<<std::setprecision(1)<<value;
    auto s=ss.str();
    if(polish) for(auto& ch:s) if(ch==L'.') ch=L',';
    return s;
}

inline std::wstring DescribeBrief(const Vec3& p1,const Vec3& p2,const SidePair& sides={}) {
    const float distance=PlanarDistance(p1,p2);
    if(distance<0.0f) return T7_TEXT(L"Combat position unavailable.",L"Nie można odczytać pozycji w walce.");
    std::wstring out=ModLanguage::Span(L"Distance "+Number(distance,false)+L".",L"Odległość "+Number(distance,true)+L".");
    if(sides.valid()) out+=sides.p1==Side::Left
        ? T7_TEXT(L" 1P left. 2P right.",L" 1P po lewej. 2P po prawej.")
        : T7_TEXT(L" 1P right. 2P left.",L" 1P po prawej. 2P po lewej.");
    else out+=T7_TEXT(L" Sides unavailable.",L" Strony niedostępne.");
    return out;
}

inline std::wstring Describe(const Vec3& p1,const Vec3& p2,const SidePair& sides={}) {
    const float distance=PlanarDistance(p1,p2);
    if(distance<0.0f) return T7_TEXT(L"Combat position unavailable.",L"Nie można odczytać pozycji w walce.");
    std::wstring en=L"Distance "+Number(distance,false)+
        L". 1P: X "+Number(p1.x,false)+L", Y "+Number(p1.y,false)+L", Z "+Number(p1.z,false)+
        L". 2P: X "+Number(p2.x,false)+L", Y "+Number(p2.y,false)+L", Z "+Number(p2.z,false)+L".";
    std::wstring pl=L"Odległość między graczami: "+Number(distance,true)+
        L". Gracz 1: X "+Number(p1.x,true)+L", Y "+Number(p1.y,true)+L", Z "+Number(p1.z,true)+
        L". Gracz 2: X "+Number(p2.x,true)+L", Y "+Number(p2.y,true)+L", Z "+Number(p2.z,true)+L".";
    if(sides.valid()) {
        if(sides.p1==Side::Left) {
            en+=L" 1P is on the left. 2P is on the right.";
            pl+=L" Gracz 1 jest po lewej. Gracz 2 jest po prawej.";
        } else {
            en+=L" 1P is on the right. 2P is on the left.";
            pl+=L" Gracz 1 jest po prawej. Gracz 2 jest po lewej.";
        }
    }
    return ModLanguage::Span(en,pl);
}

#ifdef _WIN32
inline bool ReadExact(uintptr_t address,void* out,size_t size) {
    if(!address||!out||!size) return false;
    SIZE_T got=0;
    return ::ReadProcessMemory(::GetCurrentProcess(),reinterpret_cast<LPCVOID>(address),out,size,&got)!=FALSE && got==size;
}

template<class T>
inline bool Read(uintptr_t address,T& out) {
    return ReadExact(address,&out,sizeof(T));
}

inline bool ReadFighterPointers(uintptr_t moduleBase,uintptr_t& context,uintptr_t& fighter1,uintptr_t& fighter2) {
    context=fighter1=fighter2=0;
    if(!moduleBase) return false;
    if(!Read(moduleBase+RVA_BATTLE_CONTEXT,context)||!context) return false;
    if(!Read(moduleBase+RVA_FIGHTER_TABLE,fighter1) ||
       !Read(moduleBase+RVA_FIGHTER_TABLE+sizeof(uintptr_t),fighter2) ||
       !fighter1 || !fighter2 || fighter1==fighter2) return false;
    return true;
}

inline bool VerifyFighterPointers(uintptr_t moduleBase,uintptr_t context,uintptr_t fighter1,uintptr_t fighter2) {
    uintptr_t verifyContext=0,verify1=0,verify2=0;
    return Read(moduleBase+RVA_BATTLE_CONTEXT,verifyContext) && verifyContext==context &&
           Read(moduleBase+RVA_FIGHTER_TABLE,verify1) && verify1==fighter1 &&
           Read(moduleBase+RVA_FIGHTER_TABLE+sizeof(uintptr_t),verify2) && verify2==fighter2;
}

inline bool ReadFighter(uintptr_t fighter,Vec3& out) {
    if(!fighter) return false;
    struct RawOrigin { float e0,e4,e8; } raw{};
    static_assert(OFF_E4==OFF_E0+4 && OFF_E8==OFF_E0+8,"fighter origin fields must be contiguous");
    if(!Read(fighter+OFF_E0,raw)) return false;
    out=Decode(raw.e0,raw.e4,raw.e8);
    return out.valid;
}

inline bool ReadSidePair(uintptr_t moduleBase,SidePair& sides,FightIdentity* identity=nullptr) {
    sides={};
    if(identity) *identity={};
    uintptr_t context=0,fighter1=0,fighter2=0;
    if(!ReadFighterPointers(moduleBase,context,fighter1,fighter2)) return false;
    int raw1=-1,raw2=-1;
    if(!Read(fighter1+OFF_SIDE,raw1)||!Read(fighter2+OFF_SIDE,raw2)) return false;
    if(!VerifyFighterPointers(moduleBase,context,fighter1,fighter2)) return false;
    sides.p1=DecodeSide(raw1);
    sides.p2=DecodeSide(raw2);
    if(identity) *identity={context,fighter1,fighter2};
    return sides.valid();
}

inline std::wstring Snapshot(uintptr_t moduleBase,bool detailed=false) {
    if(!moduleBase) return T7_TEXT(L"Combat position unavailable.",L"Nie można odczytać pozycji w walce.");

    uintptr_t battleContext=0,fighter1=0,fighter2=0;
    if(!ReadFighterPointers(moduleBase,battleContext,fighter1,fighter2))
        return T7_TEXT(L"Combat position unavailable.",L"Nie można odczytać pozycji w walce.");

    Vec3 p1,p2;
    if(!ReadFighter(fighter1,p1)||!ReadFighter(fighter2,p2))
        return T7_TEXT(L"Combat position unavailable.",L"Nie można odczytać pozycji w walce.");

    int rawSide1=-1,rawSide2=-1;
    const bool haveRawSides=Read(fighter1+OFF_SIDE,rawSide1)&&Read(fighter2+OFF_SIDE,rawSide2);

    // Reject a snapshot if the battle object changed while the fields were read.
    if(!VerifyFighterPointers(moduleBase,battleContext,fighter1,fighter2))
        return T7_TEXT(L"Combat position unavailable.",L"Nie można odczytać pozycji w walce.");

    SidePair sides;
    if(haveRawSides) {
        sides.p1=DecodeSide(rawSide1);
        sides.p2=DecodeSide(rawSide2);
        if(!sides.valid()) sides={};
    }
    return detailed?Describe(p1,p2,sides):DescribeBrief(p1,p2,sides);
}
#else
inline bool ReadSidePair(uintptr_t,SidePair& sides,FightIdentity* identity=nullptr) { sides={}; if(identity)*identity={}; return false; }
inline std::wstring Snapshot(uintptr_t,bool=false) {
    return T7_TEXT(L"Combat position unavailable.",L"Nie można odczytać pozycji w walce.");
}
#endif
}
