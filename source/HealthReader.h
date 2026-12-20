#pragma once
#include "ModLanguage.h"
#include "CombatPositionReader.h"
#include <mutex>
namespace HealthReader {
struct Player {int current=0,maximum=0;uint64_t seen=0;bool valid=false;};
static std::mutex gMutex;
// V2.87: native SetHealth identifies a display side. Keep authoritative
// health samples by logical player whenever the already-verified fighter
// orientation is readable. A separate side-only cache is retained only as a
// safe fallback for brief periods where orientation cannot be resolved.
static Player gLogicalPlayers[2];
static Player gSidePlayers[2];
static void* gMovie=nullptr;
static bool gPendingLogical[2]={false,false};
static bool gPendingSide[2]={false,false};
static uint64_t gChanged=0;
static bool gAutomatic=true;
static int Percent(int current,int maximum){return (int)((int64_t)current*100/maximum);}
static int Band(int p){return p==0?0:p<=10?1:p<=25?2:p<=50?3:p<100?4:5;}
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
    if(side==CombatPositionReader::Side::Left)return 0;
    if(side==CombatPositionReader::Side::Right)return 1;
    return -1;
}
inline std::wstring Describe(int side,const Player& p,const CombatPositionReader::SidePair* sides=nullptr) {
    std::wstring prefix;
    const int player=sides?PlayerForDisplaySide(side,*sides):-1;
    if(player>=0) {
        if(player==0) prefix=T7_TEXT(L"1P, ",L"Gracz 1, ");
        else prefix=T7_TEXT(L"2P, ",L"Gracz 2, ");
    }
    prefix+=side==0?T7_TEXT(L"left: ",L"lewa strona: "):T7_TEXT(L"right: ",L"prawa strona: ");
    return prefix+std::to_wstring(Percent(p.current,p.maximum))+T7_TEXT(L" percent health",L" procent zdrowia");
}
inline std::wstring DescribePlayer(int player,const Player& p,const CombatPositionReader::SidePair* sides=nullptr) {
    std::wstring prefix=player==0?T7_TEXT(L"1P",L"Gracz 1"):T7_TEXT(L"2P",L"Gracz 2");
    const int side=sides?DisplaySideForPlayer(player,*sides):-1;
    if(side==0)prefix+=T7_TEXT(L", left",L", lewa strona");
    else if(side==1)prefix+=T7_TEXT(L", right",L", prawa strona");
    prefix+=L": ";
    return prefix+std::to_wstring(Percent(p.current,p.maximum))+T7_TEXT(L" percent health",L" procent zdrowia");
}
#ifdef _WIN32
inline bool CurrentSides(CombatPositionReader::SidePair& sides) {
    return CombatPositionReader::ReadSidePair((uintptr_t)GetModuleHandleW(nullptr),sides);
}
#else
inline bool CurrentSides(CombatPositionReader::SidePair& sides) { sides={}; return false; }
#endif
inline std::wstring DescribeCurrent(int side,const Player& p) {
    CombatPositionReader::SidePair sides;
    return CurrentSides(sides)?Describe(side,p,&sides):Describe(side,p,nullptr);
}
inline void ResetCaches() {
    for(auto& p:gLogicalPlayers)p={};
    for(auto& p:gSidePlayers)p={};
    for(auto& p:gPendingLogical)p=false;
    for(auto& p:gPendingSide)p=false;
    gChanged=0;
}
inline void Bind(void* movie) {
    if(movie==gMovie)return;
    gMovie=movie;
    ResetCaches();
}
inline void UpdateSlot(Player& p,bool& pending,int current,int maximum,uint64_t now) {
    const int band=Band(Percent(current,maximum));
    const bool warning=p.valid && band<Band(Percent(p.current,p.maximum)) && band<=3;
    const bool healed=p.valid && (current>p.current || maximum!=p.maximum);
    p={current,maximum,now,true};
    if(warning){pending=true;gChanged=now;}
    // Regeneration/new round or a value back above the warning bands must
    // discard an obsolete warning from the same logical owner.
    if(band>3||healed)pending=false;
}
// Testable core. When sides is valid, the display-side sample is immediately
// bound to logical P1/P2. Without orientation it is deliberately kept in the
// side-only fallback cache and is never guessed into a logical player later.
inline void UpdateResolved(void* movie,int current,int maximum,int side,uint64_t now,const CombatPositionReader::SidePair* sides) {
    if(!movie||side<0||side>1||maximum<=0||current<0||current>maximum) return;
    std::lock_guard<std::mutex> guard(gMutex);
    Bind(movie);
    const int player=sides?PlayerForDisplaySide(side,*sides):-1;
    if(player>=0) {
        // As soon as orientation is trustworthy again, discard every queued
        // side-only warning. Its logical owner was unknown when it was queued,
        // so carrying it across a possible side swap could misidentify a player.
        for(auto& pending:gPendingSide)pending=false;
        UpdateSlot(gLogicalPlayers[player],gPendingLogical[player],current,maximum,now);
        // The same write also refreshes the current side cache, but side cache
        // warnings are disabled here to avoid duplicate speech.
        gSidePlayers[side]={current,maximum,now,true};
    } else {
        UpdateSlot(gSidePlayers[side],gPendingSide[side],current,maximum,now);
    }
}
static void Update(void* movie,int current,int maximum,int side,uint64_t now) {
    CombatPositionReader::SidePair sides;
    const bool haveSides=CurrentSides(sides);
    UpdateResolved(movie,current,maximum,side,now,haveSides?&sides:nullptr);
}
static std::wstring SnapshotResolved(uint64_t now,const CombatPositionReader::SidePair* sides) {
    std::wstring result;
    bool haveLogical=false;
    for(int player=0;player<2;++player) if(gLogicalPlayers[player].valid) {
        haveLogical=true;
        if(!result.empty())result+=L". ";
        result+=DescribePlayer(player,gLogicalPlayers[player],sides);
        if(now-gLogicalPlayers[player].seen>5000)result+=T7_TEXT(L", last read ",L", ostatni odczyt ")+ModLanguage::SecondsAgo((unsigned)((now-gLogicalPlayers[player].seen)/1000));
    }
    // Do not mix stale side samples into a logical snapshot. Side-only data is
    // used only when no logical ownership has been established yet.
    if(!haveLogical) for(int side=0;side<2;++side) if(gSidePlayers[side].valid) {
        if(!result.empty())result+=L". ";
        result+=Describe(side,gSidePlayers[side],nullptr);
        if(now-gSidePlayers[side].seen>5000)result+=T7_TEXT(L", last read ",L", ostatni odczyt ")+ModLanguage::SecondsAgo((unsigned)((now-gSidePlayers[side].seen)/1000));
    }
    return result.empty()?T7_TEXT(L"No health data.",L"Brak danych o zdrowiu."):result;
}
static std::wstring Snapshot(uint64_t now) {
    std::lock_guard<std::mutex> guard(gMutex);
    CombatPositionReader::SidePair sides;
    const bool haveSides=CurrentSides(sides);
    return SnapshotResolved(now,haveSides?&sides:nullptr);
}
static std::wstring FlushResolved(uint64_t now,bool foreground,const CombatPositionReader::SidePair* sides) {
    if(now-gChanged<200)return L"";
    std::wstring s;
    for(int player=0;player<2;++player) if(gPendingLogical[player]) {
        if(!s.empty())s+=L". ";
        s+=DescribePlayer(player,gLogicalPlayers[player],sides);
        gPendingLogical[player]=false;
    }
    for(int side=0;side<2;++side) if(gPendingSide[side]) {
        if(!s.empty())s+=L". ";
        s+=Describe(side,gSidePlayers[side],nullptr);
        gPendingSide[side]=false;
    }
    return foreground && gAutomatic?s:L"";
}
static std::wstring Flush(uint64_t now,bool foreground) {
    std::lock_guard<std::mutex> guard(gMutex);
    CombatPositionReader::SidePair sides;
    const bool haveSides=CurrentSides(sides);
    return FlushResolved(now,foreground,haveSides?&sides:nullptr);
}
static std::wstring Toggle() {
    std::lock_guard<std::mutex> guard(gMutex);gAutomatic=!gAutomatic;
    for(auto& p:gPendingLogical)p=false;
    for(auto& p:gPendingSide)p=false;
    return gAutomatic?T7_TEXT(L"Health announcements on.",L"Komunikaty o zdrowiu włączone."):T7_TEXT(L"Health announcements off.",L"Komunikaty o zdrowiu wyłączone.");
}
static void Close(void* movie) {
    std::lock_guard<std::mutex> guard(gMutex);
    if(movie==gMovie){gMovie=nullptr;ResetCaches();}
}
}
namespace HealthHook {
using Fn=uintptr_t(__fastcall*)(void*,int,int,int);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static uintptr_t __fastcall Detour(void* self,int current,int maximum,int side) {
    const auto result=gOriginal(self,current,maximum,side);
    // Native 0x4C6930 reads the same self+0x20 movie and sends three numeric
    // arguments to _root.SetHealth: display side, current health, maximum.
    if(self) HealthReader::Update(*(void**)((BYTE*)self+0x20),current,maximum,side,GetTickCount64());
    return result;
}
static bool Install() {
    static const BYTE expected[]={0x4C,0x8B,0xDC,0x55,0x53,0x56,0x41,0x54,
        0x41,0x56,0x41,0x57,0x49,0x8D,0x6B,0xA1};
    if(!Patch::Install(gHook,0x4C6930,(void*)&Detour,expected,16))return false;
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);return true;
}
}
