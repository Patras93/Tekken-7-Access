#include "ModLanguage.h"
#include "CustomizationEvents.h"
#include "LeaderboardReader.h"
#include "LeaderboardCharacterReader.h"
#include "SpeechBatch.h"
#include "RankAnnouncements.h"
#include "SessionResults.h"
#include "LobbyReader.h"
#include "BowlNavigationReader.h"
#include "OnlineVersusLoadingReader.h"
#include "VersusLoadingReader.h"
#include "CombatPositionReader.h"
#include "CombatOrientationReader.h"
#include "CombatStateReader.h"
#pragma once
#include "DescriptionReader.h"
#include <mutex>
namespace DescriptionRuntime {
static std::mutex gMutex;
static DescriptionReader::Page gPage;
static bool gAutomatic=true;
static bool Matches(const char* path) {
    if(!path) return false;
    const char* prefixes[]={"$help","$button_help","$viewer_help_"};
    for(const auto* p:prefixes) if(std::strncmp(path,p,std::strlen(p))==0) return true;
    const char* exact[]={"$InfoText0","$InfoText1","$InfoText2","$MessageText","$RuleText",
        "$Player1_Warning","$Player2_Warning","$Player1_Text0","$Player1_Text1",
        "$Player1_Text2","$Player1_Text3","$Player2_Text0","$Player2_Text1",
        "$Player2_Text2","$Player2_Text3"};
    for(const auto* p:exact) if(std::strcmp(path,p)==0) return true;
    return false;
}
static bool Capture(uintptr_t caller,void* movie,const char* path,const char* raw,bool localized) {
    if(!movie || !path) return false;
    bool accepted=Matches(path);
    struct Route {uintptr_t caller;const char* path;};
    static const Route extra[]={
        {0x00463509,"$TextP2"},
        {0x00477B94,"$Message1"},
        {0x00477C0C,"$Message2"},
        {0x0047F4D8,"$Message1"},
        {0x0047F550,"$Message2"},
        {0x00542ADD,"$big_win_message2_s"},
        {0x00542C84,"$big_win_message2_s"},
        {0x004634CD,"$TextP2"},
        {0x004634E2,"$TextP1"},
        {0x00463532,"$Text"},
        {0x005401B3,"$big_win_message1_s"},
        {0x00540388,"$big_win_message2_s"},
        {0x00540564,"$big_win_message2_s"},
        {0x005406EE,"$big_win_message1_s"},
        {0x00540ACD,"$big_win_message2_s"},
        {0x00540C98,"$big_win_message1_s"},
        {0x00540D43,"$small_win_message2_s"},
        {0x00540D66,"$small_win_message2_s"},
        {0x00540D94,"$small_win_message3_s"},
        {0x00540FFB,"$big_win_message1_s"},
        {0x00541120,"$big_win_message2_s"},
        {0x00541332,"$big_win_message2_s"},
        {0x0054140B,"$big_win_message2_s"},
        {0x005414E0,"$big_win_message1_s"},
        {0x005416CF,"$big_win_message1_s"},
        {0x005417AC,"$big_win_message1_s"},
        {0x005418AB,"$big_win_message1_s"},
        {0x00541ACA,"$big_win_message1_s"},
        {0x00541BAA,"$big_win_message1_s"},
        {0x00541F73,"$big_win_message2_s"},
        {0x0054214E,"$small_win_message3_s"},
        {0x0054217A,"$small_win_message2_s"},
        {0x005423B8,"$big_win_message2_s"},
        {0x0054259E,"$big_win_message1_s"},
        {0x00542823,"$small_win_message3_s"},
        {0x0054284F,"$small_win_message2_s"},
        {0x005429F0,"$big_win_message1_s"},
        {0x00544E2A,"$big_win_button_help"},
    };
    for(const auto& r:extra) if(caller==r.caller && std::strcmp(path,r.path)==0) accepted=true;
    if(!accepted) return false;
    auto text=FocusedUi::Text(raw,localized);
    std::lock_guard<std::mutex> guard(gMutex);
    gPage.Put((uintptr_t)movie,path,text,GetTickCount64());
    return true;
}
static void ObserveState(void* movie,const char* path,const char* state) {
    if(!path||!state) return;
    StoryNarrative::State((uintptr_t)movie,path,state);
    LeaderboardReader::State((uintptr_t)movie,path,state);
    LeaderboardCharacterReader::State((uintptr_t)movie,path,state);
    const bool root=std::strcmp(path,"_root")==0;
    if(root && std::strcmp(state,"End")==0)VersusLoadingReader::Close((uintptr_t)movie);
    if(root && std::strcmp(state,"End")==0)OnlineVersusLoadingReader::Close((uintptr_t)movie);
    if(root && std::strcmp(state,"End")==0)CustomizationEvents::Close((uintptr_t)movie);
    if(root && std::strcmp(state,"End")==0){PracticeCommandList::Close(movie);SessionResults::Close(movie);LobbyReader::Close(movie);RankAnnouncements::Close(movie);HealthReader::Close(movie);HudEvents::Close(movie);}
    std::lock_guard<std::mutex> guard(gMutex);
    if(root && std::strcmp(state,"End")==0 && gPage.movie==(uintptr_t)movie) {
        gPage.Reset();
    } else if(root && std::strcmp(state,"Start")==0) {
        gPage.Reset((uintptr_t)movie);
    } else if((std::strcmp(state,"Select")==0||std::strcmp(state,"Normal_Select")==0)
              && gPage.movie!=(uintptr_t)movie) {
        gPage.Reset((uintptr_t)movie);
    }
}
static bool Foreground() {
    DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    return pid==GetCurrentProcessId();
}
// Called by the plugin's existing initialization thread, never the game's input loop.
static void Run() {
    bool previous[12]={};
    ModLanguage::ToggleKey languageKey;
    for(;;) {
        // V3.20.7: keep the normal 40-ms cadence, but let Bowl navigation
        // wake this same worker immediately instead of waiting for the next poll.
        BowlNavigationReader::WaitForWork(40);
        const bool foreground=Foreground();
        if(languageKey.Poll(foreground,(GetAsyncKeyState(VK_CONTROL)&0x8000)!=0,
                           (GetAsyncKeyState(VK_SHIFT)&0x8000)!=0,(GetAsyncKeyState(VK_MENU)&0x8000)!=0,
                           (GetAsyncKeyState('L')&0x8000)!=0)){
            const bool saved=LanguageRuntime::Toggle();
            T7Speech::LanguageChanged(saved);
            continue;
        }
        const bool modifiers=foreground && (GetAsyncKeyState(VK_CONTROL)&0x8000)
                                             && (GetAsyncKeyState(VK_SHIFT)&0x8000);
        std::wstring speech;bool interrupt=false;
        {
            std::lock_guard<std::mutex> guard(gMutex);
            for(int i=0;i<12;++i) {
                const bool down=modifiers && (GetAsyncKeyState(VK_F1+i)&0x8000);
                if(down && !previous[i]) {
                    interrupt=true;
                    if(i==0) {speech=StoryNarrative::Read();if(speech.empty())speech=gPage.All();if(speech.empty())speech=T7_TEXT(L"No descriptions on this screen.",L"Brak opisów na bieżącym ekranie.");}
                    if(i==1) {speech=StoryNarrative::Read(1);if(speech.empty())speech=gPage.Step(1);}
                    if(i==2) {speech=StoryNarrative::Read(-1);if(speech.empty())speech=gPage.Step(-1);}
                    if(i==3) {gAutomatic=!gAutomatic;StoryNarrative::SetAutomatic(gAutomatic);speech=gAutomatic?T7_TEXT(L"Automatic descriptions on.",L"Automatyczne opisy włączone."):T7_TEXT(L"Automatic descriptions off.",L"Automatyczne opisy wyłączone.");}
                    if(i==4) speech=HealthReader::Snapshot(GetTickCount64());
                    if(i==5) speech=HealthReader::Toggle();
                    if(i==6)speech=HudEvents::Snapshot(GetTickCount64());
                    if(i==7)speech=HudEvents::Toggle();
                    if(i==8)speech=SessionResults::All();
                    if(i==9)speech=CombatPositionReader::Snapshot((uintptr_t)GetModuleHandleW(nullptr),(GetAsyncKeyState(VK_MENU)&0x8000)!=0);
                    if(i==10)speech=CombatOrientationReader::Toggle((uintptr_t)GetModuleHandleW(nullptr));
                    if(i==11 && (GetAsyncKeyState(VK_MENU)&0x8000)) speech=CombatStateReader::Toggle();
                    else if(i==11){
                        speech=CombatStateReader::Snapshot((uintptr_t)GetModuleHandleW(nullptr));
                        const auto timerScore=HudEvents::TimerScoreSnapshot(GetTickCount64());
                        if(!timerScore.empty()){
                            if(!speech.empty())speech+=L". ";
                            speech+=timerScore;
                        }
                    }
                    gPage.pending=false;
                }
                previous[i]=down;
            }

        }
        if(!foreground||!interrupt){
            const auto customization=CustomizationEvents::Flush(GetTickCount64(),foreground);
            if(!customization.empty()){speech=customization;interrupt=true;}
        }
        if(!foreground||!interrupt){
            const auto onlineVs=OnlineVersusLoadingReader::FlushDirectSpeech(GetTickCount64(),foreground,T7_TEXT(L" versus ",L" kontra "));
            if(!onlineVs.empty()){speech=onlineVs;interrupt=true;}
        }
        if(!foreground||!interrupt){
            const auto bowl=BowlNavigationReader::Flush(GetTickCount64(),foreground);
            if(!bowl.empty()){speech=bowl;interrupt=true;}
        }
        if(!foreground||!interrupt){
            const auto character=LeaderboardCharacterReader::Flush(GetTickCount64(),foreground);
            if(!character.empty()){speech=character;interrupt=true;}
        }
        if(!foreground||!interrupt){
            const auto leaderboard=LeaderboardReader::Flush(GetTickCount64(),foreground);
            if(!leaderboard.empty()){speech=leaderboard;interrupt=true;}
        }
        if(!foreground||!interrupt){
            const auto lobby=LobbyReader::Flush(foreground);
            if(!lobby.empty()){speech=lobby;interrupt=true;}
        }
        if(!foreground||!interrupt){
            const auto rooms=SessionResults::Flush(foreground);
            if(!rooms.empty()){speech=rooms;interrupt=true;}
        }
        if(speech.empty()){
            std::lock_guard<std::mutex> guard(gMutex);
            speech=gPage.Flush(GetTickCount64(),foreground && gAutomatic);
            if(ModLanguage::Render(speech).size()>1200)speech=T7_TEXT(L"Long description. Control Shift F1 reads all; F2 and F3 browse.",L"Długi opis. Ctrl+Shift+F1 czyta całość; F2 i F3 przeglądają fragmenty.");
        }
        const auto health=HealthReader::Flush(GetTickCount64(),foreground);
        const auto hud=HudEvents::Flush(foreground);
        auto ranks=RankAnnouncements::Flush(foreground);
        const uintptr_t combatBase=(uintptr_t)GetModuleHandleW(nullptr);
        const uint64_t combatNow=GetTickCount64();
#ifdef T7_ROOM_PRESENCE
        const auto presence=PlayerMatchSessionRoom::FlushPresence(foreground);
        if(!presence.empty()){
            if(!ranks.empty())ranks+=L". ";
            ranks+=presence;
        }
#endif
        const auto orientation=CombatOrientationReader::Flush(combatBase,combatNow,foreground);
        const auto downChange=CombatStateReader::Flush(combatBase,combatNow,foreground);
        for(const auto* extra:{&orientation,&downChange}) if(!extra->empty()){
            if(!ranks.empty())ranks+=L". ";
            ranks+=*extra;
        }
        SpeechBatch::Deliver(speech,interrupt,health,hud,ranks,Foreground(),T7Speech::SayInterrupt,T7Speech::SayAppend);

    }
}
}
