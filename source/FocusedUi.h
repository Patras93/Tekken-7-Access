#include "ModLanguage.h"
#include "AttackDataEvents.h"
#include "NavigationContext.h"
#include "StoryNarrative.h"
#include "LeaderboardReader.h"
#include "RoomNameConfirmReader.h"
#pragma once
#ifndef T7_BOWL_MENU_EXTERNAL
namespace BowlMenuAccessibility {
inline bool HandleAnimation(uintptr_t,void*,const char*,const char*) { return false; }
}
#endif
#ifndef T7_PAUSE_MENU_EXTERNAL
namespace PauseMenu {
inline bool HandleAnimation(uintptr_t,void*,const char*,const char*) { return false; }
}
#endif
#ifndef T7_ROOM_OPTIONS_EXTERNAL
namespace RoomOptionsAccessibility { inline bool Animation(uintptr_t,void*,const char*,const char*){return false;} }
#endif
// Text utilities and state are deliberately independent of game memory.
namespace FocusedUi {
static std::wstring Text(const char* s,bool localized=true) {
    if (!s || !*s) return L"";
    auto text=localized ? T7Loc::Resolve(s) : T7Loc::ToWide(s);
    if (text.empty()) text=T7Loc::ToWide(s);
    std::wstring out;
    for (size_t i=0;i<text.size();++i) {
        if (text[i]==L'<') {
            auto end=text.find(L'>',i+1);
            if (end!=std::wstring::npos) {
                // Game glyph tokens contain input information, unlike HTML styling.
                // Keep their identifier audible rather than silently deleting it.
                if (text.compare(i,2,L"<#")==0)
                    out+=L" symbol "+text.substr(i+2,end-i-2)+L" ";
                if (text.compare(i,3,L"<br")==0) out+=L". ";
                i=end; continue;
            }
        }
        if (text.compare(i,6,L"&nbsp;")==0) { out+=L' ';i+=5;continue; }
        if (text.compare(i,5,L"&amp;")==0) { out+=L'&';i+=4;continue; }
        if (text.compare(i,6,L"&quot;")==0) { out+=L'"';i+=5;continue; }
        out+=text[i];
    }
    return out;
}
static int Index(const char* s,const char* prefix,const char* suffix,int max) {
    if (!s || !prefix) return -1;
    const size_t n=std::strlen(prefix);
    if (std::strncmp(s,prefix,n)) return -1;
    const char* p=s+n;
    if (*p<'0'||*p>'9') return -1;
    int value=0;
    while (*p>='0'&&*p<='9') {
        value=value*10+(*p++-'0');
        if (value>max) return -1;
    }
    return std::strcmp(p,suffix)==0 ? value : -1;
}
static void Append(std::wstring& to,const std::wstring& value) {
    if (value.empty() || to==value) return;
    if (!to.empty()) to+=L", ";
    to+=value;
}
}

namespace StoryAccessibility {
static void* gMovie=nullptr;
static std::wstring gNames[2][2][6]; // main/episode, ordinary/page-transition, native slot
static bool gCleared[2][2][6]={};
static int gBranch=-1,gLayer=0,gIndex=-1;
static std::wstring gLast,gDifficultyLast,gNarrativeLast,gChapterTitle,gChapterNumber;
static int gDifficulty=-1;
static void Reset() {
    gMovie=nullptr;gBranch=-1;gLayer=0;gIndex=-1;gLast.clear();
    gDifficulty=-1;gDifficultyLast.clear();gNarrativeLast.clear();
    gChapterTitle.clear();gChapterNumber.clear();
    for (auto& branch:gNames) for (auto& layer:branch) for (auto& s:layer) s.clear();
    std::memset(gCleared,0,sizeof(gCleared));
}
static void Bind(void* movie) { if (movie!=gMovie) { Reset(); gMovie=movie; } }
static void SpeakSelection() {
    if (gBranch<0||gBranch>1||gIndex<0||gIndex>=6) return;
    const auto& name=gNames[gBranch][gLayer][gIndex];
    if (name.empty()) return;
    std::wstring text=(gBranch==0 ? T7_TEXT(L"The Mishima Saga, ",L"Saga rodu Mishima, ") : T7_TEXT(L"Character episodes, ",L"Epizody postaci, "))+name;
    if(gCleared[gBranch][gLayer][gIndex]) text+=T7_TEXT(L", completed",L", ukończono");
    // V3.10: each native Story branch/layer exposes exactly six photo slots.
    NavigationContext::Append(text,gIndex,6);
    const auto identity=std::to_wstring(gBranch)+L":"+std::to_wstring(gLayer)+L":"+std::to_wstring(gIndex)+L":"+text;
    if (identity==gLast) return;
    gLast=identity;
    T7Speech::SayInterrupt(text.c_str());
}
static bool Photo(const char* path,int& branch,int& layer,int& index) {
    const char* prefixes[]={"_root.MainStory_mc.Photo_","_root.CharaEpisode_mc.Photo_"};
    for (int b=0;b<2;++b) for (int l=0;l<2;++l) {
        int n=FocusedUi::Index(path,prefixes[b],l ? "_Change_mc" : "_mc",6);
        if (n>=1) { branch=b;layer=l;index=n-1;return true; }
    }
    return false;
}
static bool HandleState(uintptr_t caller,void* movie,const char* path,const char* state,bool animation) {
    if (!path||!state) return false;
    if (animation && caller==0x4A3A85 && std::strcmp(path,"_root")==0 && std::strcmp(state,"Start")==0) {
        Reset();gMovie=movie;return true;
    }
    if (animation && caller==0x4A4129 && std::strcmp(path,"_root")==0 && std::strcmp(state,"End")==0) {
        Reset();return true;
    }
    if (!animation && caller==0x52FA92) {
        int n=FocusedUi::Index(path,"_root.StoryMode_Option_mc.Menu_mc.Row_","_mc",4);
        if (n<1) return false;
        if (std::strcmp(state,"Select")==0) gDifficulty=n-1;
        return true;
    }
    if (animation && caller==0x52F586 && std::strcmp(state,"Start")==0 && std::strcmp(path,"_root.StoryMode_Option_mc")==0) {
        gDifficultyLast.clear();gDifficulty=-1;return true;
    }
    // Only the native Story functions and exact photo paths are accepted.
    if (caller<0x4A3800 || caller>0x4A6200) return false;
    if(!animation) {
        const char* prefixes[]={"_root.MainStory_mc.Photo_","_root.CharaEpisode_mc.Photo_"};
        for(int b=0;b<2;++b) for(int l=0;l<2;++l) {
            int n=FocusedUi::Index(path,prefixes[b],l?"_Change_mc.Clear_mc":"_mc.Clear_mc",6);
            if(n<1) continue;
            Bind(movie);
            gCleared[b][l][n-1]=std::strcmp(state,"On")==0;
            if(b==gBranch&&l==gLayer&&n-1==gIndex) SpeakSelection();
            return true;
        }
    }
    int b,l,i;
    if (!Photo(path,b,l,i)) return false;
    const bool selected=std::strcmp(state,animation ? "Normal_Select" : "Select")==0;
    if (!selected) return true;
    Bind(movie);
    gBranch=b;gLayer=l;gIndex=i;
    // Direct cursor animations use already populated cells. The state
    // loop sets Select BEFORE refreshing the cell's text: wait for text.
    if (animation) SpeakSelection();
    return true;
}
static bool HandleText(uintptr_t caller,void* movie,const char* path,const char* raw,bool localized) {
    if (!path) return false;
    struct Route { uintptr_t r; const char* prefix; int branch,layer; };
    static const Route routes[]={
        {0x4A4E86,"$ms_chapter_",0,0},{0x4A5236,"$ms_chapter_ch_",0,1},
        {0x4A500A,"$ep_chapter_",1,0},{0x4A53BA,"$ep_chapter_ch_",1,1}
    };
    for (const auto& r:routes) if (caller==r.r) {
        const int index=FocusedUi::Index(path,r.prefix,"",6);
        if (index<1) return false;
        Bind(movie);
        auto text=FocusedUi::Text(raw,localized);
        if(text!=gNames[r.branch][r.layer][index-1]) gCleared[r.branch][r.layer][index-1]=false;
        gNames[r.branch][r.layer][index-1]=text;
        if (gBranch==r.branch && gLayer==r.layer && gIndex==index-1) SpeakSelection();
        return true;
    }
    if(caller>=0x4A5900&&caller<0x4A6100&&std::strncmp(path,"$clear_",7)==0)
        return true; // The selected cell announces its completion badge above.
    if (caller==0x52FAD4 && std::strcmp(path,"$help")==0) {
        auto text=FocusedUi::Text(raw,localized);
        if (text.empty()) { gDifficultyLast.clear();return true; }
        if (gDifficulty>=0) text=T7_TEXT(L"Option ",L"Opcja ")+std::to_wstring(gDifficulty+1)+L". "+text;
        if (text!=gDifficultyLast) { gDifficultyLast=text;T7Speech::SayInterrupt(text.c_str()); }
        return true;
    }
    if (caller==0x52FCF4 && std::strcmp(path,"$chapter_title")==0) {
        gChapterTitle=FocusedUi::Text(raw,localized);gChapterNumber.clear();return true;
    }
    if (caller==0x52FDAA && std::strcmp(path,"$chapter_num")==0) {
        gChapterNumber=FocusedUi::Text(raw,false);
        auto text=gChapterNumber;FocusedUi::Append(text,gChapterTitle);
        if(StoryNarrative::Put((uintptr_t)movie,2,text)) T7Speech::SayInterrupt(text.c_str());
        return true;
    }
    const bool prologue=(caller==0x3E074B||caller==0x3E13A0)&&std::strcmp(path,"$prologue_text")==0;
    const bool picture=(caller==0x4F81B5||caller==0x4F831A)&&std::strcmp(path,"$story")==0;
    if (prologue||picture) {
        auto text=FocusedUi::Text(raw,localized);
        if (StoryNarrative::Put((uintptr_t)movie,prologue?0:1,text)) T7Speech::SayInterrupt(text.c_str());
        return true;
    }
    return false;
}
}

namespace CustomizationAccessibility {
static void* gMovie=nullptr;
static std::wstring gCharacters[64],gLastCharacter;
static std::wstring gName,gName2,gPrice,gCount,gBadge,gCategory,gLastItem,gPlayerName,gPlayerTotal,gLastPlayer;
static int gIcon=0,gSelectedAbsolute=-1;
static void* gList=nullptr;
static void ResetItems() {
    gName.clear();gName2.clear();gPrice.clear();gCount.clear();gBadge.clear();gLastItem.clear();
}
static void BeginEvent(void* self,int type) {
    if (!self) return;
    if (type==1||type==2) {
        auto movie=*reinterpret_cast<void**>((BYTE*)self+0x20);
        // V3.10.1 regression fix: Start/re-entry events may be replayed while
        // the same Scaleform movie is alive.  Do not clear deduplication on
        // every event, otherwise the immediately following cursor redraw is
        // announced forever.  A true movie change still re-arms the screen.
        if(movie!=gMovie) {
            for(auto& n:gCharacters) n.clear();
            gMovie=movie;
            gLastCharacter.clear();
            ResetItems();
            gCategory.clear();
            gList=nullptr;
            gSelectedAbsolute=-1;
        }
    }
}
static void AfterEvent(void* self,int type) {
    if (!self || (type!=1&&type!=2&&type!=5&&type!=6)) return;
    const BYTE* p=(BYTE*)self;
    if (*reinterpret_cast<void* const*>(p+0x20)!=gMovie) return;
    const int col=*reinterpret_cast<const int*>(p+0xB0);
    const int row=*reinterpret_cast<const int*>(p+0xB4);
    const int count=*reinterpret_cast<const int*>(p+0x128);
    if(col<0||col>=8||row<0||row>=8||count<1||count>64) return;
    const int index=col+8*row;
    if (index>=count||gCharacters[index].empty()) return;
    auto text=gCharacters[index];
    auto identity=std::to_wstring(index)+L":"+text;
    if(identity==gLastCharacter) return;
    gLastCharacter=identity;T7Speech::SayInterrupt(text.c_str());
}
static void SelectItem(void* list,int absolute,int icon) {
    if (list!=gList||absolute!=gSelectedAbsolute) { ResetItems();gList=list;gSelectedAbsolute=absolute; }
    gIcon=icon;
}
static void SpeakItem() {
    if(gName.empty()) return;
    auto text=gName;
    FocusedUi::Append(text,gName2);FocusedUi::Append(text,gPrice);
    FocusedUi::Append(text,gCount);FocusedUi::Append(text,gBadge);
    if(text==gLastItem) return;
    gLastItem=text;T7Speech::SayInterrupt(text.c_str());
}
static void ItemState(int icon,int state) {
    if (icon+1!=gIcon) return;
    switch(state) {
    case 3:gBadge=T7_TEXT(L"Equipped",L"Założone");break;
    case 5:gBadge=T7_TEXT(L"Locked",L"Zablokowane");break;
    case 6:gBadge=T7_TEXT(L"New",L"Nowe");break;
    case 7:gBadge=T7_TEXT(L"Available to buy, locked",L"Dostępne do kupienia, zablokowane");break;
    default:gBadge.clear();break;
    }
}
static bool HandleText(uintptr_t caller,void* movie,const char* path,const char* raw,bool localized) {
    if(!path) return false;
    if(caller==0x472E1F) {
        int n=FocusedUi::Index(path,"$chara_name_","",63);
        if(n<0) return false;
        // V3.20.4: the native roster renderer can repopulate $chara_name_00..
        // repeatedly while the same Character Customization movie remains alive.
        // Refreshing the cached names is fine, but n==0 must NOT clear the last
        // announced fighter because that re-arms identical cursor speech on every
        // redraw. Only a real movie change re-arms fighter speech.
        if(movie!=gMovie) {
            for(auto& entry:gCharacters) entry.clear();
            gMovie=movie;
            gLastCharacter.clear();
        } else if(n==0) {
            for(auto& entry:gCharacters) entry.clear();
        }
        gCharacters[n]=FocusedUi::Text(raw,localized);return true;
    }
    if(caller>=0x4743D0&&caller<0x474E80) {
        const bool first=std::strcmp(path,"$item_name")==0;
        const bool second=std::strcmp(path,"$item_name2")==0;
        if(first||second) {
            auto text=FocusedUi::Text(raw,localized);
            if(first) { if(text!=gName) gName2.clear();gName=text; } else gName2=text;
            SpeakItem();return true;
        }
        // Command fields remain handled by the existing command readers.
    }
    if(caller==0x475200) {
        const int n=FocusedUi::Index(path,"$price_","",25);
        if(n<1) return false;
        if(n==gIcon) { auto value=FocusedUi::Text(raw,false);gPrice=value.empty()?L"":T7_TEXT(L"Price: ",L"Cena: ")+value;SpeakItem(); }
        return true;
    }
    if(caller==0x4754B3&&std::strcmp(path,"$item_count")==0) {
        gCount=FocusedUi::Text(raw,false);SpeakItem();return true;
    }
    if((caller==0x47234F||caller==0x472372)&&
       (std::strcmp(path,"$parts_name")==0||std::strcmp(path,"$parts_name2")==0)) {
        auto text=FocusedUi::Text(raw,localized);
        if(!text.empty()&&text!=gCategory) { gCategory=text;ResetItems(); }
        return true; // Existing category hook announces its native selection once.
    }
    if(caller>=0x505900&&caller<0x505B80&&std::strcmp(path,"$ItemName")==0) {
        auto text=FocusedUi::Text(raw,localized);
        if(text!=gPlayerName) gPlayerTotal.clear();
        gPlayerName=text;
        if(!text.empty()&&text!=gLastPlayer) {gLastPlayer=text;T7Speech::SayInterrupt(text.c_str());}
        return true;
    }
    if(caller==0x505C48&&std::strcmp(path,"$ItemTotal")==0) {
        gPlayerTotal=FocusedUi::Text(raw,false);
        auto text=gPlayerName;FocusedUi::Append(text,gPlayerTotal);
        if(!gPlayerName.empty()&&text!=gLastPlayer) {gLastPlayer=text;T7Speech::SayInterrupt(text.c_str());}
        return true;
    }
    return false;
}
}

// V2.81 VERIFIED: Practice Attack Data event indicators.
//
// SW_UI_AttackData's native path-format table contains, in order:
//   AttackData_%s_mc.CleanHit_%s_mc
//   AttackData_%s_mc.CounterHit_%s_mc
//   AttackData_%s_mc.WallHit_%s_mc
//   AttackData_%s_mc.Punish_%s_mc
// Exact native trigger helpers 0x0044E280 / 0x0044E8C0 /
// 0x0044EDE0 / 0x0044ED40 select L/R, choose the matching per-side path,
// load the literal state "Start", and tail-jump to the already-hooked
// animation setter 0x00453950. Screen construction uses On/Off, so accepting
// only Start prevents false announcements while opening Practice.
namespace AttackDataAnimationAccessibility {
static std::wstring FallbackLabel(AttackDataEvents::Metric metric) {
    switch(metric) {
    case AttackDataEvents::Metric::CleanHit:
        return T7_TEXT(L"Clean Hit",L"Czyste trafienie");
    case AttackDataEvents::Metric::CounterHit:
        return T7_TEXT(L"Counter Hit",L"Kontra");
    case AttackDataEvents::Metric::WallHit:
        return T7_TEXT(L"Wall Hit",L"Uderzenie o ścianę");
    case AttackDataEvents::Metric::Punish:
        return T7_TEXT(L"Punish",L"Kara");
    }
    return L"";
}

static bool Handle(void* movie,const char* path,const char* state) {
    (void)movie;
    AttackDataEvents::Event event;
    if(!AttackDataEvents::ParseStart(path,state,event))
        return false;

    std::wstring label=T7Loc::Resolve(AttackDataEvents::LocalizationKey(event.metric));
    if(label.empty())
        label=FallbackLabel(event.metric);
    if(label.empty())
        return true;

    std::wstring speech=event.side==0 ? T7_TEXT(L"Left",L"Lewo")
                                      : T7_TEXT(L"Right",L"Prawo");
    speech+=L", ";
    speech+=label;
    T7Speech::SayInterrupt(speech.c_str());
    return true;
}
}

// Story changes tabs and moves focus using the animation setter. This is
// separate from the already hooked state setter (0x453E70).
namespace StoryAnimationHook {
using Fn=uintptr_t(__fastcall*)(void*,const char*,const char*);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static uintptr_t __fastcall Detour(void* movie,const char* path,const char* state) {
    const uintptr_t caller=(uintptr_t)_ReturnAddress()-(uintptr_t)GetModuleHandleW(nullptr);

    // V3.20.15 SAFE: all verified Pause Menu modes are latency-sensitive and
    // are announced BEFORE Scaleform runs the selected-row animation. The
    // native PauseMenu code has already updated self+0x474 at this call site.
    // Non-pause consumers keep the stable post-original ordering.
    const bool pausePreHandled=PauseMenu::HandleAnimation(caller,movie,path,state);

    const auto result=gOriginal(movie,path,state);
    {
        auto confirmation=RoomNameConfirmReader::State(caller,(uintptr_t)movie,path,state,true);
        if(!confirmation.empty())T7Speech::SayInterrupt(confirmation.c_str());
    }
    if(RoomOptionsAccessibility::Animation(caller,movie,path,state))return result;
    if(AttackDataAnimationAccessibility::Handle(movie,path,state)) return result;
    // V3.20.8: Bowling uses this existing global animation setter for its
    // immediate native cursor Select event. No additional hook is installed.
    if(BowlMenuAccessibility::HandleAnimation(caller,movie,path,state)) return result;
    // If a verified Pause Select was already spoken before Scaleform, do not
    // run its handler a second time. Failed pre-validation is retried after the
    // original call as a fail-safe. Mode 7 naturally stays on this fallback.
    if(pausePreHandled) return result;
    if(PauseMenu::HandleAnimation(caller,movie,path,state)) return result;
#ifdef T7_DESCRIPTION_READER
    if(LeaderboardReader::Animation(caller,(uintptr_t)movie,path,state,GetTickCount64())) return result;
    if(QteReader::Handle(caller,movie,path,state)) return result;
    if(PlaySide::HandleState(caller,movie,path,state,true)) return result;
    if(TreasureBattleBoxResult::Animation(caller,movie,path,state)) return result;
    DescriptionRuntime::ObserveState(movie,path,state);
#endif
    if(caller==0x48DF9E && state && std::strcmp(state,"End")==0)PracticeCommandList::Close(movie);
    StoryAccessibility::HandleState(caller,movie,path,state,true);
    return result;
}
static bool Install() {
    static const BYTE expected[20]={0x48,0x89,0x5C,0x24,0x18,0x55,0x56,0x57,
        0x48,0x8D,0x6C,0x24,0x80,0x48,0x81,0xEC,0x80,0x01,0x00,0x00};
    if(!Patch::Install(gHook,0x453950,(void*)&Detour,expected,20)) return false;
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);return true;
}
}
