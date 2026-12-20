#include "ModLanguage.h"
#include "BattleTimerReader.h"
#include "RoundWinReader.h"
#include "RageIdentityTracker.h"
#pragma once
#include <mutex>
#include <cmath>
#include <vector>
#include <algorithm>
namespace HudEvents {
static std::mutex gMutex;
static void* gMovie=nullptr;
static int gTime=-2,gRage[2]={-1,-1},gWin[2]={-1,-1};
static int gAnnouncedRoundWins[2]={0,0};
static int gFallbackRoundWins[2]={0,0};
static int gAnnouncedFallbackWins[2]={0,0};
static bool gRoundDirty=false;
static uint64_t gTimeSeen=0;
static bool gAutomatic=true;
static std::vector<std::wstring> gPending;
static RageIdentityTracker::Tracker gRageIdentity;
struct PendingRage { int player=-1,state=-1,eventSide=-1; };
static PendingRage gPendingPlayerRage[2];
static int gPendingSideRage[2]={-1,-1};
static void Bind(void* movie) {
    if(movie==gMovie)return;
    gMovie=movie;gTime=-2;gTimeSeen=0;
    for(auto& x:gRage)x=-1;for(auto& x:gWin)x=-1;
    for(auto& x:gAnnouncedRoundWins)x=0;for(auto& x:gFallbackRoundWins)x=0;for(auto& x:gAnnouncedFallbackWins)x=0;
    gRageIdentity.Reset();
    for(auto& x:gPendingPlayerRage)x={};
    for(auto& x:gPendingSideRage)x=-1;
    gRoundDirty=false;gPending.clear();
}
static void Close(void* movie) {
    std::lock_guard<std::mutex> lock(gMutex);
    if(movie==gMovie)Bind(nullptr);
}
static std::wstring Side(int side){return side==0?T7_TEXT(L"Left",L"Lewo"):T7_TEXT(L"Right",L"Prawo");}
#ifdef _WIN32
inline bool CurrentSides(CombatPositionReader::SidePair& sides) {
    return CombatPositionReader::ReadSidePair((uintptr_t)GetModuleHandleW(nullptr),sides);
}
#else
inline bool CurrentSides(CombatPositionReader::SidePair& sides) { sides={}; return false; }
#endif
inline std::wstring RagePrefix(int player,int side) {
    if(player<0) {
        if(side==0||side==1) return Side(side);
        return T7_TEXT(L"Unknown side",L"Nieznana strona");
    }
    std::wstring prefix=player==0?T7_TEXT(L"1P, ",L"Gracz 1, "):T7_TEXT(L"2P, ",L"Gracz 2, ");
    if(side==0)prefix+=T7_TEXT(L"left",L"lewa strona");
    else if(side==1)prefix+=T7_TEXT(L"right",L"prawa strona");
    return prefix;
}
inline std::wstring RageText(int player,int side,bool on,bool snapshot=false) {
    if(snapshot) return RagePrefix(player,side)+(on?T7_TEXT(L": Rage active",L": Rage aktywny"):T7_TEXT(L": Rage inactive",L": Rage nieaktywny"));
    return RagePrefix(player,side)+(on?T7_TEXT(L": Rage active.",L": Rage aktywny."):T7_TEXT(L": Rage ended.",L": Rage zakończony."));
}
static void Queue(const std::wstring& s){if(gPending.size()==8)gPending.erase(gPending.begin());gPending.push_back(s);}
static void Timer(void* movie,int seconds,uint64_t now) {
    if(!movie||seconds< -1||seconds>99)return;
    std::lock_guard<std::mutex> lock(gMutex);Bind(movie);
    if(seconds!=gTime) {
        // Native -1 is the no-limit display. Never count it as time running out.
        if(BattleTimerReader::ShouldAnnounce(gTime,seconds))
            Queue(T7_TEXT(L"Time: ",L"Czas: ")+ModLanguage::Seconds((unsigned)seconds)+L".");
        // A timer increase/no-limit transition is a native timer reset; old
        // countdown messages are stale and must never leak into the next round.
        if(BattleTimerReader::IsTimerReset(gTime,seconds))
            gPending.erase(std::remove_if(gPending.begin(),gPending.end(),[](const std::wstring& s){return s.rfind(T7_TEXT(L"Time: ",L"Czas: "),0)==0;}),gPending.end());
        gTime=seconds;
    }
    gTimeSeen=now;
}
static void Rage(void* movie,int side,bool on,bool initialize=false) {
    if(!movie||side<0||side>1)return;
    std::lock_guard<std::mutex> lock(gMutex);Bind(movie);
    if(initialize){gWin[side]=-1;gPendingSideRage[side]=-1;}

    CombatPositionReader::SidePair sides;
    const bool haveSides=CurrentSides(sides);
    RageIdentityTracker::Event logicalEvent;
    if(haveSides){
        if(initialize){
            const int player=RageIdentityTracker::PlayerForDisplaySide(side,sides);
            if(player>=0)gPendingPlayerRage[player]={};
        }
        if(gRageIdentity.ObserveDisplaySide(side,on,initialize,sides,logicalEvent) && logicalEvent.valid)
            gPendingPlayerRage[logicalEvent.player]={logicalEvent.player,logicalEvent.state,logicalEvent.eventSide};
    } else if(gRage[side]!=(int)on && !initialize && (on||gRage[side]==1)) {
        // Orientation may be temporarily unavailable during HUD construction.
        // Preserve the old side-only speech as a safe fallback.
        gPendingSideRage[side]=(int)on;
    }
    gRage[side]=on;
}

static void Win(void* movie,int side,int mark) {
    if(!movie||side<0||side>1)return;
    const int count=RoundWinReader::CountFromMarkIndex(mark);
    if(count<0)return;
    std::lock_guard<std::mutex> lock(gMutex);Bind(movie);
    gWin[side]=mark;
    if(count>gFallbackRoundWins[side])gFallbackRoundWins[side]=count;
    // _root.TurnWinMarkOn is a redraw primitive. Native 0x00307190 can
    // invoke it for every marker 0..wins-1, so speech is deferred until
    // Flush() and resolved from the authoritative native P1/P2 count table.
    gRoundDirty=true;
}
static std::wstring TimerScoreSnapshot(uint64_t now) {
    std::lock_guard<std::mutex> lock(gMutex);
    std::wstring s;
    if(gTime>=-1){
        s=gTime==-1?T7_TEXT(L"No time limit",L"Bez limitu czasu")
                   :T7_TEXT(L"Time: ",L"Czas: ")+ModLanguage::Seconds((unsigned)gTime);
        if(now-gTimeSeen>5000)
            s+=T7_TEXT(L", last read ",L", ostatni odczyt ")+
               ModLanguage::SecondsAgo((unsigned)((now-gTimeSeen)/1000));
    }
#ifdef _WIN32
    RoundWinReader::Counts counts;
    if(RoundWinReader::ReadCounts((uintptr_t)GetModuleHandleW(nullptr),counts)){
        if(!s.empty())s+=L". ";
        s+=RoundWinReader::Describe(counts);
    }
#endif
    return s;
}

static std::wstring Snapshot(uint64_t now) {
    std::lock_guard<std::mutex> lock(gMutex);std::wstring s;
    if(gTime>=-1){s=gTime==-1?T7_TEXT(L"No time limit",L"Bez limitu czasu"):T7_TEXT(L"Time: ",L"Czas: ")+ModLanguage::Seconds((unsigned)gTime);
        if(now-gTimeSeen>5000)s+=T7_TEXT(L", last read ",L", ostatni odczyt ")+ModLanguage::SecondsAgo((unsigned)((now-gTimeSeen)/1000));}
    CombatPositionReader::SidePair sides;
    const bool haveSides=CurrentSides(sides);
    bool usedLogical=false;
    if(haveSides){
        for(int player=0;player<2;++player){
            const int side=RageIdentityTracker::DisplaySideForPlayer(player,sides);
            int state=gRageIdentity.State(player);
            // If orientation was briefly unavailable when an earlier HUD write
            // arrived, the display-side cache can still provide a safe current
            // snapshot once P1/P2 orientation is readable again.
            if(state<0 && side>=0 && gRage[side]>=0)state=gRage[side];
            if(state<0)continue;
            if(!s.empty())s+=L". ";
            s+=RageText(player,side,state==1,true);
            usedLogical=true;
        }
    }
    if(!usedLogical)for(int i=0;i<2;++i)if(gRage[i]>=0){
        if(!s.empty())s+=L". ";
        s+=RageText(-1,i,gRage[i]==1,true);
    }
#ifdef _WIN32
    RoundWinReader::Counts counts;
    if(RoundWinReader::ReadCounts((uintptr_t)GetModuleHandleW(nullptr),counts)){
        if(!s.empty())s+=L". ";
        s+=RoundWinReader::Describe(counts);
    }
#endif
    return s.empty()?T7_TEXT(L"No timer, Rage or round-score data.",L"Brak danych o czasie, Rage i wyniku rund."):s;
}
static std::wstring Flush(bool foreground) {
    std::lock_guard<std::mutex> lock(gMutex);std::wstring s;
    if(foreground && gAutomatic)for(const auto& x:gPending){if(!s.empty())s+=L" ";s+=x;}
    gPending.clear();

    CombatPositionReader::SidePair sides;
    const bool haveSides=CurrentSides(sides);
    for(auto& event:gPendingPlayerRage)if(event.state>=0){
        int side=event.eventSide;
        if(haveSides){
            const int current=RageIdentityTracker::DisplaySideForPlayer(event.player,sides);
            if(current>=0)side=current;
        }
        if(foreground && gAutomatic){if(!s.empty())s+=L" ";s+=RageText(event.player,side,event.state==1,false);}
        event={};
    }
    for(int side=0;side<2;++side)if(gPendingSideRage[side]>=0){
        if(foreground && gAutomatic){if(!s.empty())s+=L" ";s+=RageText(-1,side,gPendingSideRage[side]==1,false);}
        gPendingSideRage[side]=-1;
    }

    if(gRoundDirty){
        std::wstring roundSpeech;
        bool haveNativeCounts=false;
#ifdef _WIN32
        RoundWinReader::Counts counts;
        if(RoundWinReader::ReadCounts((uintptr_t)GetModuleHandleW(nullptr),counts)){
            haveNativeCounts=true;
            const bool changed=counts.p1!=gAnnouncedRoundWins[0] || counts.p2!=gAnnouncedRoundWins[1];
            gAnnouncedRoundWins[0]=counts.p1;gAnnouncedRoundWins[1]=counts.p2;
            if(changed)roundSpeech=RoundWinReader::Describe(counts);
        }
#endif
        if(!haveNativeCounts){
            // Safe fallback if the direct table is temporarily unavailable:
            // keep only the highest marker seen per display side in this redraw.
            for(int side=0;side<2;++side)if(gFallbackRoundWins[side]>0){
                const int count=gFallbackRoundWins[side];
                if(count==gAnnouncedFallbackWins[side])continue;
                gAnnouncedFallbackWins[side]=count;
                if(!roundSpeech.empty())roundSpeech+=L" ";
                roundSpeech+=Side(side)+T7_TEXT(L": round-win markers ",L": znaczniki wygranych rund ")+std::to_wstring(count)+L".";
            }
        }
        for(auto& x:gFallbackRoundWins)x=0;gRoundDirty=false;
        if(foreground && gAutomatic && !roundSpeech.empty()){if(!s.empty())s+=L" ";s+=roundSpeech;}
    }
    return s;
}
static std::wstring Toggle(){std::lock_guard<std::mutex> lock(gMutex);gAutomatic=!gAutomatic;gPending.clear();for(auto& x:gPendingPlayerRage)x={};for(auto& x:gPendingSideRage)x=-1;return gAutomatic?T7_TEXT(L"Timer, Rage and round announcements on.",L"Komunikaty o czasie, Rage i rundach włączone."):T7_TEXT(L"Timer, Rage and round announcements off.",L"Komunikaty o czasie, Rage i rundach wyłączone.");}
// Native GFx argument: 48-byte record; type at 24 and numeric payload at 32.
static bool Integer(const void* args,unsigned count,unsigned index,int& value) {
    if(!args||count>3||index>=count)return false;
    auto p=(const BYTE*)args+48*index;unsigned type=0;std::memcpy(&type,p+24,4);
    if(type==3){std::memcpy(&value,p+32,4);return true;}
    if(type==4){unsigned v;std::memcpy(&v,p+32,4);if(v>2147483647u)return false;value=(int)v;return true;}
    if(type==5){double v;std::memcpy(&v,p+32,8);if(!std::isfinite(v)||v< -2147483648.0||v>2147483647.0||std::floor(v)!=v)return false;value=(int)v;return true;}
    return false;
}
static void Observe(uintptr_t caller,void* movie,const char* path,const void* args,unsigned count,uint64_t now) {
    if(!path)return;
    int a=0,b=0;
    if(caller==0x4C2C6E && std::strcmp(path,"_root.SetBattleTime")==0 && count==1 && Integer(args,count,0,a))Timer(movie,a,now);
    if(caller==0x4C388C && count==1 &&
       (std::strcmp(path,"_root.RageOn")==0||std::strcmp(path,"_root.RageEnd")==0||std::strcmp(path,"_root.RageOff")==0) && Integer(args,count,0,a))
        Rage(movie,a,std::strcmp(path,"_root.RageOn")==0);
    if(caller==0x4C57FC && count==1 && std::strcmp(path,"_root.RageOff")==0 && Integer(args,count,0,a))Rage(movie,a,false,true);
    if(caller==0x4C594E && std::strcmp(path,"_root.TurnWinMarkOn")==0 && count==3 && Integer(args,count,0,a)&&Integer(args,count,1,b))Win(movie,a,b);
}
}
namespace HudInvokeHook {
using Fn=uintptr_t(__fastcall*)(void*,const char*,const void*,unsigned);
static Fn gDirect=nullptr,gQueued=nullptr;
static Patch::Hook gDirectHook,gQueuedHook;
static uintptr_t __fastcall Direct(void* movie,const char* path,const void* args,unsigned count) {
    const auto caller=(uintptr_t)_ReturnAddress()-(uintptr_t)GetModuleHandleW(nullptr);
    const auto result=gDirect(movie,path,args,count);
    if(result)HudEvents::Observe(caller,movie,path,args,count,GetTickCount64());
    return result;
}
static uintptr_t __fastcall Queued(void* movie,const char* path,const void* args,unsigned count) {
    const auto caller=(uintptr_t)_ReturnAddress()-(uintptr_t)GetModuleHandleW(nullptr);
    const auto result=gQueued(movie,path,args,count);
    HudEvents::Observe(caller,movie,path,args,count,GetTickCount64());return result;
}
static bool Install() {
    static const BYTE direct[]={0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x6C,0x24,0x10,0x48,0x89,0x74,0x24,0x18};
    static const BYTE queued[]={0x48,0x89,0x5C,0x24,0x10,0x48,0x89,0x6C,0x24,0x18,0x56,0x57,0x41,0x56};
    if(!Patch::Install(gDirectHook,0x450EB0,(void*)&Direct,direct,15))return false;
    gDirect=(Fn)gDirectHook.trampoline;
    if(!Patch::Install(gQueuedHook,0x450F90,(void*)&Queued,queued,14))return false;
    gQueued=(Fn)gQueuedHook.trampoline;return true;
}
}
