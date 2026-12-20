#define T7_LANGUAGE_TOKENS
#include "ModLanguage.h"
#define NOMINMAX
#pragma comment(lib, "User32.lib")
#include <Windows.h>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <string>
#include <limits>
#include <intrin.h>
#include <mutex>
#include "PatchRelocation.h"
#include "SessionRoomReader.h"
#include "RoomPresence.h"
#include "OutfitPresetReader.h"
#include "TournamentSelectionReader.h"
#include "ScreenOwnerCache.h"
#include "NavigationContext.h"
#include "BatchOwnerReentry.h"
#include "FrameDataSpeech.h"
#include "AttackDataSummarySpeech.h"
#include "SpeechRepeatGuard.h"
#include "SpeechMarkup.h"
#include "BowlNavigationReader.h"
#include "BowlMenuCursor.h"
#include "VersusLoadingReader.h"
#include "OnlineVersusLoadingReader.h"
#include "LoadingLifecycle.h"
#include "PauseMenuFastCursor.h"
#include "RoomOptionsReader.h"
#include "RoomNameConfirmReader.h"
#include "ChatHistoryReader.h"


#include "LanguageRuntime.h"

namespace T7Speech {
using NvdaTestFn   = int(__cdecl*)();
using NvdaSpeakFn  = int(__cdecl*)(const wchar_t*);
using NvdaCancelFn = int(__cdecl*)();
using TolkLoadFn   = void(__stdcall*)();
using TolkOutputFn = bool(__stdcall*)(const wchar_t*, bool);

static std::recursive_mutex gSpeechMutex;
static std::wstring gLastPrimary;
static SpeechRepeatGuard::State gRepeatGuard;
static HMODULE gNvda=nullptr, gTolk=nullptr;
static NvdaTestFn gNvdaTest=nullptr;
static NvdaSpeakFn gNvdaSpeak=nullptr;
static NvdaCancelFn gNvdaCancel=nullptr;
static TolkOutputFn gTolkOutput=nullptr;

static void Init() {
    if (!gNvda) {
        gNvda=LoadLibraryW(L"nvdaControllerClient64.dll");
        if (gNvda) {
            gNvdaTest=(NvdaTestFn)GetProcAddress(gNvda,"nvdaController_testIfRunning");
            gNvdaSpeak=(NvdaSpeakFn)GetProcAddress(gNvda,"nvdaController_speakText");
            gNvdaCancel=(NvdaCancelFn)GetProcAddress(gNvda,"nvdaController_cancelSpeech");
        }
    }
    if (!gTolk) {
        gTolk=LoadLibraryW(L"Tolk.dll");
        if (gTolk) {
            auto load=(TolkLoadFn)GetProcAddress(gTolk,"Tolk_Load");
            if (load) load();
            gTolkOutput=(TolkOutputFn)GetProcAddress(gTolk,"Tolk_Output");
        }
    }
}

static bool SuppressExact(const wchar_t* s) {
    if (!s) return false;
    return false; // Descriptions are now available through the description reader.
}

// V3.20.7: fail closed on an unresolved Quick Match/Online placeholder.
// The game can transiently send localization ids such as online_other_088
// through player/status UI while matchmaking is rebuilding the panel. NVDA
// must never speak the internal id itself; the real account-name callbacks
// that follow are still announced normally.
static bool UnresolvedOnlineOther(const std::wstring& text) {
    size_t first=0;
    while(first<text.size() && iswspace(text[first])) ++first;
    static const std::wstring prefix=L"online_other_";
    return text.compare(first,prefix.size(),prefix)==0;
}

static void Say(const wchar_t* s) {
    std::lock_guard<std::recursive_mutex> guard(gSpeechMutex);
    if (!s || !*s || SuppressExact(s)) return;
    const auto rendered=SpeechMarkup::Clean(ModLanguage::Render(s));
    if (UnresolvedOnlineOther(rendered)) return;
    gLastPrimary=s;
    if (gRepeatGuard.ShouldSuppress(rendered,GetTickCount64()))
        return;
    s=rendered.c_str();
    Init();
    if (gNvdaTest && gNvdaSpeak && gNvdaTest()==0) {
        // V251: global rapid navigation/speech. Every newly spoken game item
        // cancels stale NVDA output first, so fast clicking never queues old text.
        if (gNvdaCancel)
            gNvdaCancel();
        gNvdaSpeak(s);
        return;
    }

    // Tolk interrupt=true gives the same rapid behavior for fallback readers.
    if (gTolkOutput)
        gTolkOutput(s,true);
}

static void SayInterrupt(const wchar_t* s) {
    std::lock_guard<std::recursive_mutex> guard(gSpeechMutex);
    if (!s || !*s || SuppressExact(s)) return;
    const auto rendered=SpeechMarkup::Clean(ModLanguage::Render(s));
    if (UnresolvedOnlineOther(rendered)) return;
    gLastPrimary=s;
    if (gRepeatGuard.ShouldSuppress(rendered,GetTickCount64()))
        return;
    s=rendered.c_str();
    Init();
    if (gNvdaTest && gNvdaSpeak && gNvdaTest()==0) {
        if (gNvdaCancel)
            gNvdaCancel();
        gNvdaSpeak(s);
        return;
    }

    if (gTolkOutput)
        gTolkOutput(s,true);
}
static void SayAppend(const wchar_t* s) {
    if(!s || !*s) return;
    std::lock_guard<std::recursive_mutex> guard(gSpeechMutex);
    const auto rendered=SpeechMarkup::Clean(ModLanguage::Render(s));
    if (UnresolvedOnlineOther(rendered)) return;
    if (gRepeatGuard.ShouldSuppress(rendered,GetTickCount64()))
        return;
    s=rendered.c_str();
    Init();
    if(gNvdaTest && gNvdaSpeak && gNvdaTest()==0) {gNvdaSpeak(s);return;}
    if(gTolkOutput) gTolkOutput(s,false);
}

static void LanguageChanged(bool saved){
    std::lock_guard<std::recursive_mutex> guard(gSpeechMutex);
    auto text=std::wstring(T7_TEXT(L"English.",L"Język polski."));
    if(!saved)text+=T7_TEXT(L" Language setting could not be saved.",L" Nie udało się zapisać ustawienia języka.");
    if(!gLastPrimary.empty()){text+=L" ";text+=gLastPrimary;}
    const auto previous=gLastPrimary;
    SayInterrupt(text.c_str());gLastPrimary=previous;
}

}

namespace T7Loc {
constexpr uintptr_t RVA_MANAGER = 0x034CE9E0;
constexpr uintptr_t RVA_RESOLVE = 0x00333D90;
using ResolveFn = const char* (__fastcall*)(void*, const char*);

static uintptr_t Base() {
    return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
}

static const char* ResolveUtf8(const char* key) {
    if (!key || !*key) return "";
    uintptr_t base=Base();
    if (!base) return "";
    void* mgr=*reinterpret_cast<void**>(base+RVA_MANAGER);
    if (!mgr) return "";
    auto fn=reinterpret_cast<ResolveFn>(base+RVA_RESOLVE);
    const char* s=fn(mgr,key);
    return s?s:"";
}

static std::wstring ToWide(const char* s) {
    if (!s || !*s) return L"";
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,nullptr,0);
    UINT cp=CP_UTF8;
    DWORD flags=MB_ERR_INVALID_CHARS;
    if (n<=0) {
        cp=CP_ACP; flags=0;
        n=MultiByteToWideChar(cp,flags,s,-1,nullptr,0);
    }
    if (n<=1) return L"";
    std::wstring w((size_t)n,L'\0');
    MultiByteToWideChar(cp,flags,s,-1,w.data(),n);
    w.resize((size_t)n-1);
    return ModLanguage::Escape(w);
}

static std::wstring Resolve(const char* key) {
    return LanguageRuntime::Native(key,ToWide(ResolveUtf8(key)));
}
}

// V3.20.6: Online player-name and localization separation.
// Tekken's native row builders pass account/player names as already-final
// strings.  They must never be sent through the localization resolver.
namespace OnlinePlayerText {
static bool LooksLikeInternalKey(const char* s) {
    if(!s||!*s) return false;
    const char* prefixes[]={
        "online_","rnkm_","menu_","opt_menu_","DLC_001_",
        "tournament_","tou_"
    };
    for(const char* p:prefixes) {
        const size_t n=std::strlen(p);
        if(std::strncmp(s,p,n)==0) return true;
    }
    return false;
}

static bool LooksLikeTransientPlayerPlaceholder(const char* s) {
    return s && std::strncmp(s,"online_other_",13)==0;
}

static std::wstring RawName(const char* s) {
    // Quick Match can write online_other_### into a player-name slot while
    // the native account record is not ready. Do not cache/speak that value;
    // leaving the cache untouched lets the real nickname announce immediately
    // when the same native field is refreshed.
    if(LooksLikeTransientPlayerPlaceholder(s)) return {};
    return T7Loc::ToWide(s?s:"");
}

static std::wstring Localized(const char* s) {
    if(!s||!*s) return {};
    const std::wstring raw=T7Loc::ToWide(s);
    std::wstring resolved=T7Loc::Resolve(s);
    // Do not expose unresolved internal ids such as online_other_083.
    if((resolved.empty()||resolved==raw) && LooksLikeInternalKey(s))
        return {};
    return resolved.empty()?raw:resolved;
}

// MSVC std::string layout proven by the supplied TekkenGame EXE:
// +0x10 length, +0x18 capacity, inline bytes at +0x00 for capacity < 0x10,
// otherwise +0x00 is the heap pointer.  ReadProcessMemory keeps this helper
// fail-closed if a live online row is recycled while it is being inspected.
static bool ReadNativeStringObject(uintptr_t object,std::wstring& out) {
    out.clear();
    if(!object) return false;
    SIZE_T got=0;
    size_t size=0,capacity=0;
    if(!ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(object+0x10),&size,sizeof(size),&got) || got!=sizeof(size)) return false;
    if(!ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(object+0x18),&capacity,sizeof(capacity),&got) || got!=sizeof(capacity)) return false;
    if(size>512 || capacity<size || capacity>0x100000) return false;
    if(size==0) return true;
    uintptr_t chars=object;
    if(capacity>=0x10) {
        if(!ReadProcessMemory(GetCurrentProcess(),(LPCVOID)object,&chars,sizeof(chars),&got) || got!=sizeof(chars) || !chars) return false;
    }
    std::string raw(size,'\0');
    if(!ReadProcessMemory(GetCurrentProcess(),(LPCVOID)chars,raw.data(),size,&got) || got!=size) return false;
    out=RawName(raw.c_str());
    return !out.empty();
}
}

namespace Patch {
struct Hook {
    BYTE* target=nullptr;
    BYTE* trampoline=nullptr;
    BYTE saved[32]{};
    size_t stolen=0;
    bool installed=false;
};

static void WriteAbsJump(BYTE* at, void* to) {
    at[0]=0xFF; at[1]=0x25;
    at[2]=at[3]=at[4]=at[5]=0;
    *reinterpret_cast<uint64_t*>(at+6)=reinterpret_cast<uint64_t>(to);
}

static BYTE* AllocateNear(BYTE* target,size_t bytes) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uintptr_t gran=(uintptr_t)si.dwAllocationGranularity;
    uintptr_t center=reinterpret_cast<uintptr_t>(target)&~(gran-1);
    const uintptr_t limit=0x70000000ULL; // safely inside signed rel32 range
    for (uintptr_t d=gran; d<limit; d+=0x100000) {
        uintptr_t candidates[2]={center+d, center>d?center-d:0};
        for (uintptr_t a:candidates) {
            if (!a) continue;
            BYTE* p=(BYTE*)VirtualAlloc((void*)a,bytes,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
            if (p) return p;
        }
    }
    return nullptr;
}

static bool Commit(Hook& h,BYTE* target,BYTE* tramp,size_t stolen,void* detour,size_t trampolineBytes) {
    DWORD oldProtect=0;
    if (!VirtualProtect(target,stolen,PAGE_EXECUTE_READWRITE,&oldProtect)) {
        VirtualFree(tramp,0,MEM_RELEASE);
        return false;
    }

    WriteAbsJump(target,detour);
    for (size_t i=14;i<stolen;i++) target[i]=0x90;
    FlushInstructionCache(GetCurrentProcess(),target,stolen);

    DWORD dummy=0;
    if (!VirtualProtect(target,stolen,oldProtect,&dummy)) {
        // The patch itself is already valid. Keep the hook installed rather
        // than attempting an unsafe half-rollback with unknown page rights.
        OutputDebugStringW(L"TekkenAccessibility: warning: failed to restore hook page protection.\n");
    }

    FlushInstructionCache(GetCurrentProcess(),tramp,trampolineBytes);
    h.target=target;
    h.trampoline=tramp;
    h.stolen=stolen;
    h.installed=true;
    return true;
}

static bool Uninstall(Hook& h) {
    if (!h.installed) return true;
    if (!h.target || h.stolen<14 || h.stolen>sizeof(h.saved)) return false;

    DWORD oldProtect=0;
    if (!VirtualProtect(h.target,h.stolen,PAGE_EXECUTE_READWRITE,&oldProtect))
        return false;

    std::memcpy(h.target,h.saved,h.stolen);
    FlushInstructionCache(GetCurrentProcess(),h.target,h.stolen);

    DWORD dummy=0;
    VirtualProtect(h.target,h.stolen,oldProtect,&dummy);
    if (h.trampoline)
        VirtualFree(h.trampoline,0,MEM_RELEASE);

    h.target=nullptr;
    h.trampoline=nullptr;
    h.stolen=0;
    h.installed=false;
    std::memset(h.saved,0,sizeof(h.saved));
    return true;
}

static bool Install(
    Hook& h,
    uintptr_t rva,
    void* detour,
    const BYTE* expected,
    size_t stolen,
    bool fixRip=false,
    size_t ripDispOffset=0,
    size_t ripInstrEndOffset=0)
{
    if (h.installed) return true;
    BYTE* target=(BYTE*)GetModuleHandleW(nullptr)+rva;
    if (stolen<14 || stolen>sizeof(h.saved)) return false;
    if (std::memcmp(target,expected,stolen)!=0) return false;

    BYTE* tramp=fixRip ? AllocateNear(target,stolen+14) :
        (BYTE*)VirtualAlloc(nullptr,stolen+14,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
    if (!tramp) return false;

    std::memcpy(h.saved,target,stolen);
    std::memcpy(tramp,target,stolen);

    if (fixRip) {
        int32_t oldDisp=*reinterpret_cast<int32_t*>(target+ripDispOffset);
        intptr_t absolute=
            reinterpret_cast<intptr_t>(target+ripInstrEndOffset)+(intptr_t)oldDisp;
        intptr_t newDisp=
            absolute-reinterpret_cast<intptr_t>(tramp+ripInstrEndOffset);
        if (newDisp<std::numeric_limits<int32_t>::min() ||
            newDisp>std::numeric_limits<int32_t>::max()) {
            VirtualFree(tramp,0,MEM_RELEASE);
            return false;
        }
        *reinterpret_cast<int32_t*>(tramp+ripDispOffset)=(int32_t)newDisp;
    }

    WriteAbsJump(tramp+stolen,target+stolen);
    return Commit(h,target,tramp,stolen,detour,stolen+14);
}

// Relocate one short Jcc (70h..7Fh) whose destination is outside the stolen
// bytes. A short conditional jump cannot simply be memcpy'd into a trampoline:
// its rel8 displacement would be interpreted relative to the trampoline.
// We preserve the condition by emitting the inverse Jcc over a 14-byte absolute
// jump to the original branch target, then copy the suffix and jump back.
static bool InstallRel8Jcc(
    Hook& h,
    uintptr_t rva,
    void* detour,
    const BYTE* expected,
    size_t stolen,
    size_t branchOffset)
{
    if (h.installed) return true;
    BYTE* target=(BYTE*)GetModuleHandleW(nullptr)+rva;
    if (stolen<14 || stolen>sizeof(h.saved)) return false;
    if (branchOffset+2>stolen) return false;
    if (std::memcmp(target,expected,stolen)!=0) return false;

    const BYTE opcode=target[branchOffset];
    if (!PatchRelocation::IsShortJcc(opcode)) return false;

    const int8_t oldDisp=*reinterpret_cast<int8_t*>(target+branchOffset+1);
    BYTE* branchTarget=reinterpret_cast<BYTE*>(PatchRelocation::Rel8Target(
        reinterpret_cast<uintptr_t>(target+branchOffset),oldDisp));

    // This relocator intentionally handles branches leaving the stolen block.
    // Internal branches require instruction-by-instruction remapping instead.
    if (branchTarget>=target && branchTarget<target+stolen) return false;

    const size_t prefixBytes=branchOffset;
    const size_t suffixStart=branchOffset+2;
    const size_t suffixBytes=stolen-suffixStart;
    const size_t trampolineBytes=
        PatchRelocation::Rel8JccTrampolineSize(stolen,branchOffset);
    if (!trampolineBytes) return false;

    BYTE* tramp=(BYTE*)VirtualAlloc(
        nullptr,trampolineBytes,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
    if (!tramp) return false;

    std::memcpy(h.saved,target,stolen);
    std::memcpy(tramp,target,prefixBytes);

    // Jcc condition encodings are paired; xor 1 gives the inverse condition.
    tramp[prefixBytes]=(BYTE)PatchRelocation::InvertShortJcc(opcode);
    tramp[prefixBytes+1]=14; // skip exactly one absolute jump when condition is false
    WriteAbsJump(tramp+prefixBytes+2,branchTarget);

    BYTE* suffixDst=tramp+prefixBytes+2+14;
    if (suffixBytes)
        std::memcpy(suffixDst,target+suffixStart,suffixBytes);
    WriteAbsJump(suffixDst+suffixBytes,target+stolen);

    return Commit(h,target,tramp,stolen,detour,trampolineBytes);
}
}

// V3.20.8 SAFE: ULTIMATE TEKKEN BOWL native cursor bridge.
// The menu's own Select animation callbacks are available through the already
// installed global animation setter hook (0x453950). Labels are cached from the
// already installed shared renderer hook (0x4570E0), so fast cursor movement no
// longer waits for the later button-help/HUD redraw path.
namespace BowlMenuAccessibility {
static std::wstring gLastDirectSpeech;
static unsigned long long gLastDirectAt=0;

static bool CaptureRenderer(uintptr_t callerRva,void* movie,const char* path,const char* text) {
    if(!movie||!path||!text||!*text) return false;
    if(callerRva!=BowlMenuCursor::RVA_MAIN_TEXT_RETURN &&
       callerRva!=BowlMenuCursor::RVA_SUB_TEXT_RETURN_A &&
       callerRva!=BowlMenuCursor::RVA_SUB_TEXT_RETURN_B)
        return false;

    std::wstring label=T7Loc::Resolve(text);
    if(label.empty()) label=T7Loc::ToWide(text);
    const std::wstring raw=T7Loc::ToWide(text);
    if(label.empty()) return false;
    // Never turn an unresolved native localization id into spoken UI.
    if(label==raw && std::strncmp(text,"DLC_001_",8)==0) return false;
    return BowlMenuCursor::Capture(callerRva,reinterpret_cast<uintptr_t>(movie),path,label);
}

static bool HandleAnimation(uintptr_t callerRva,void* movie,const char* path,const char* state) {
    const std::wstring label=BowlMenuCursor::Selected(
        callerRva,reinterpret_cast<uintptr_t>(movie),path,state);
    if(label.empty()) return false;

    const unsigned long long now=GetTickCount64();
    // Same-frame Scaleform repeats must not cause duplicate NVDA output, while
    // A -> B -> A rapid cursor movement remains immediately speakable.
    if(label==gLastDirectSpeech && now>=gLastDirectAt && now-gLastDirectAt<80)
        return true;
    gLastDirectSpeech=label;
    gLastDirectAt=now;

    // Drop stale delayed Bowl help and briefly ignore secondary help redraws.
    // Player/HUD primary information remains available through the old route.
    BowlNavigationReader::DirectCursor(now,180);
    T7Speech::SayInterrupt(label.c_str());
    return true;
}

static void Reset() {
    BowlMenuCursor::Reset();
    gLastDirectSpeech.clear();
    gLastDirectAt=0;
}
}

// ============================================================
// Character Select
// ============================================================
#define T7_DESCRIPTION_READER
namespace PracticeCommandList { static void Close(void*); }
namespace DescriptionRuntime { static void ObserveState(void*,const char*,const char*); }
#include "PaletteReader.h"
#include "CustomizationEvents.h"
#include "QteReader.h"
namespace PlaySide { static bool HandleState(uintptr_t,void*,const char*,const char*,bool); }
namespace TreasureBattleBoxResult { static bool Animation(uintptr_t,void*,const char*,const char*); }
namespace PauseMenu { static bool HandleAnimation(uintptr_t,void*,const char*,const char*); }
#define T7_BOWL_MENU_EXTERNAL
#define T7_PAUSE_MENU_EXTERNAL
namespace RoomOptionsAccessibility { static bool Animation(uintptr_t,void*,const char*,const char*); }
#define T7_ROOM_OPTIONS_EXTERNAL
#include "FocusedUi.h"
#undef T7_PAUSE_MENU_EXTERNAL
#undef T7_BOWL_MENU_EXTERNAL
#include "PracticeCommandText.h"
#include "HudEvents.h"
#include "HealthReader.h"
#include "SessionResults.h"
#include "SessionRowIndex.h"
#include "LobbyReader.h"
namespace PlayerMatchSessionRoom { static std::wstring FlushPresence(bool); static void ClosePresence(uintptr_t); }
#define T7_ROOM_PRESENCE
#include "DescriptionRuntime.h"
#include "SubtitleHook.h"
#include "LeaderboardCharacterHook.h"

namespace CharacterSelect {
constexpr uintptr_t RVA_HOOK=0x00484350;
constexpr size_t STRIDE=0x440, OFF_X=0x4B0, OFF_Y=0x4B4;
constexpr int COLS=19, ROWS=4;

static const uint8_t kGrid[ROWS][COLS]={
    { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { 0xFF, 0xFF, 0x37, 0x34, 0x33, 0x31, 0x2F, 0x2D, 0x2B, 0x24, 0x2C, 0x2E, 0x30, 0x32, 0x35, 0x36, 0x38, 0xFF, 0xFF },
    { 0x1D, 0x1C, 0x03, 0x10, 0x04, 0x01, 0x17, 0x20, 0x09, 0xFE, 0x08, 0x1A, 0x16, 0x0F, 0x12, 0x05, 0x0B, 0x1E, 0x21 },
    { 0x25, 0x1F, 0x07, 0x02, 0x0A, 0x00, 0x18, 0x15, 0x06, 0xFE, 0x0D, 0x14, 0x19, 0x0C, 0x13, 0x11, 0x0E, 0x23, 0x22 }
};

struct FighterText { const char* localizationKey; const wchar_t* fallback; };
static FighterText Fighter(uint8_t id) {
    switch(id) {
    case 0x00: return FighterText{"char_00", L"Paul"};
    case 0x01: return FighterText{"char_01", L"Law"};
    case 0x02: return FighterText{"char_02", L"King"};
    case 0x03: return FighterText{"char_03", L"Yoshimitsu"};
    case 0x04: return FighterText{"char_04", L"Hwoarang"};
    case 0x05: return FighterText{"char_05", L"Ling Xiaoyu"};
    case 0x06: return FighterText{"char_06", L"Jin"};
    case 0x07: return FighterText{"char_07", L"Bryan"};
    case 0x08: return FighterText{"char_08", L"Heihachi"};
    case 0x09: return FighterText{"char_09", L"Kazuya"};
    case 0x0A: return FighterText{"char_10", L"Steve"};
    case 0x0B: return FighterText{"char_11", L"Jack-7"};
    case 0x0C: return FighterText{"char_12", L"Asuka"};
    case 0x0D: return FighterText{"char_13", L"Devil Jin"};
    case 0x0E: return FighterText{"char_14", L"Feng"};
    case 0x0F: return FighterText{"char_15", L"Lili"};
    case 0x10: return FighterText{"char_16", L"Dragunov"};
    case 0x11: return FighterText{"char_17", L"Leo"};
    case 0x12: return FighterText{"char_18", L"Lars"};
    case 0x13: return FighterText{"char_19", L"Alisa"};
    case 0x14: return FighterText{"char_20", L"Claudio"};
    case 0x15: return FighterText{"char_21", L"Katarina"};
    case 0x16: return FighterText{"char_22", L"Lucky Chloe"};
    case 0x17: return FighterText{"char_23", L"Shaheen"};
    case 0x18: return FighterText{"char_24", L"Josie"};
    case 0x19: return FighterText{"char_25", L"Gigas"};
    case 0x1A: return FighterText{"char_26", L"Kazumi"};
    case 0x1B: return FighterText{"char_26", L"Devil Kazumi"};
    case 0x1C: return FighterText{"char_27", L"Nina"};
    case 0x1D: return FighterText{"char_30", L"Master Raven"};
    case 0x1E: return FighterText{"char_31", L"Lee"};
    case 0x1F: return FighterText{"char_28", L"Bob"};
    case 0x20: return FighterText{"char_29", L"Akuma"};
    case 0x21: return FighterText{"char_36", L"Kuma"};
    case 0x22: return FighterText{"char_37", L"Panda"};
    case 0x23: return FighterText{"char_33", L"Eddy"};
    case 0x24: return FighterText{"char_35", L"Eliza"};
    case 0x25: return FighterText{"char_34", L"Miguel"};
    case 0x26: return FighterText{"char_36", L"Tekken Force Soldier"};
    case 0x27: return FighterText{"char_37", L"Young Kazuya"};
    case 0x28: return FighterText{"char_38", L"Jack-4"};
    case 0x29: return FighterText{"char_08", L"Young Heihachi"};
    case 0x2A: return FighterText{"char_40", T7_TEXT(L"Practice Dummy",L"Przeciwnik treningowy")};
    case 0x2B: return FighterText{"DLC2_002_char_41", L"Geese"};
    case 0x2C: return FighterText{"DLC_003_char_42", L"Noctis"};
    case 0x2D: return FighterText{"DLC5_chr_name_000", L"Anna"};
    case 0x2E: return FighterText{"DLC5_chr_name_001", L"Lei"};
    case 0x2F: return FighterText{"S2_002_chr_name_001", L"Marduk"};
    case 0x30: return FighterText{"S2_002_chr_name_000", L"Armor King"};
    case 0x31: return FighterText{"S2_003_chr_name_000", L"Julia Chang"};
    case 0x32: return FighterText{"S2_003_chr_name_001", L"Negan"};
    case 0x33: return FighterText{"S3_001_chr_name_000", L"Zafina"};
    case 0x34: return FighterText{"S3_002_chr_name_000", L"Ganryu"};
    case 0x35: return FighterText{"S3_002_chr_name_001", L"Leroy"};
    case 0x36: return FighterText{"S3_004_chr_name_000", L"Fahkumram"};
    case 0x37: return FighterText{"S4_001_chr_name_000", L"Kunimitsu"};
    case 0x38: return FighterText{"S4_002_chr_name_000", L"Lidia"};
    case 0xFE: return FighterText{nullptr,T7_TEXT(L"Random",L"Losowo")};
    default: return FighterText{nullptr,L""};
    }
}

using Fn=void(__fastcall*)(void*,int);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static int gLastX[2]={-999,-999}, gLastY[2]={-999,-999};
static uint8_t gLastId[2]={0xFF,0xFF};
static ScreenOwnerCache::OwnerToken gOwnerCache;

// V60 SAFE: Play Side / Battle Position in Practice is immediately followed
// by the opponent selector. Keep this as speech-only context so player 2 can
// be announced as CPU without touching any Tekken game state. Stage Select
// clears it when the character-selection flow is finished.
static bool gCpuOpponentContext=false;
static ULONGLONG gCpuOpponentContextUntil=0;

static void BeginCpuOpponentContext() {
    gCpuOpponentContext=true;
    gCpuOpponentContextUntil=GetTickCount64()+10ULL*60ULL*1000ULL;
}

static void EndCpuOpponentContext() {
    gCpuOpponentContext=false;
    gCpuOpponentContextUntil=0;
}

static bool IsCpuOpponentContext() {
    if (!gCpuOpponentContext) return false;
    if (GetTickCount64()>gCpuOpponentContextUntil) {
        EndCpuOpponentContext();
        return false;
    }
    return true;
}

// V59 SAFE: Character Select is reused across several single-player flows.
// After Play Side / Battle Position the next selector can start on exactly
// the same coordinates as a previous selection.  The old duplicate filter
// then suppresses the first announcement and can make the selector appear
// silent.  Reset only the speech cache; no game state is modified.
static void ResetSpeechCache() {
    for (int i=0;i<2;i++) {
        gLastX[i]=-999;
        gLastY[i]=-999;
        gLastId[i]=0xFF;
    }
    gOwnerCache.Reset();
}

static void __fastcall Detour(void* self,int player) {
    gOriginal(self,player);
    if (!self || player<0 || player>1) return;
    // V2.76 SAFE: a newly-created Character Select object must not inherit
    // the previous object's cursor speech cache, even when it starts on the
    // same character. This uses only the already-hooked native self pointer.
    if (gOwnerCache.Changed((uintptr_t)self)) {
        for (int i=0;i<2;i++) {
            gLastX[i]=-999;
            gLastY[i]=-999;
            gLastId[i]=0xFF;
        }
    }
    BYTE* p=(BYTE*)self+(size_t)player*STRIDE;
    int x=*reinterpret_cast<int*>(p+OFF_X);
    int y=*reinterpret_cast<int*>(p+OFF_Y);
    if (x<0||x>=COLS||y<0||y>=ROWS) return;
    // Native Character Select uses this manager and lookup at 0x484C62.
    // The lookup reads the current row table rather than a copied roster map.
    const uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    void* manager=*reinterpret_cast<void**>(base+0x034CE810);
    if(!manager)return;
    using LookupFn=int(__fastcall*)(void*,int,int,unsigned char);
    const int nativeId=reinterpret_cast<LookupFn>(base+0x00320060)(
        manager,x,y,*reinterpret_cast<unsigned char*>((BYTE*)self+0x16A));
    if(nativeId<0||nativeId>255)return;
    uint8_t id=(uint8_t)nativeId;
    if (id==0xFF) return;
    if (x==gLastX[player]&&y==gLastY[player]&&id==gLastId[player]) return;
    gLastX[player]=x; gLastY[player]=y; gLastId[player]=id;

    FighterText ft=Fighter(id);
    std::wstring name;
    if (ft.localizationKey) name=T7Loc::Resolve(ft.localizationKey);
    if (name.empty() && ft.fallback) name=ft.fallback;
    if (name.empty()) return;

    if (player==0) {
        T7Speech::SayInterrupt(name.c_str());
    } else {
        std::wstring msg;
        if (IsCpuOpponentContext())
            msg=L"CPU, "+name;
        else
            msg=name;
        T7Speech::SayInterrupt(msg.c_str());
    }
}

static bool Install() {
    static const BYTE expected[14]={0x4C, 0x8B, 0xDC, 0x55, 0x53, 0x41, 0x55, 0x49, 0x8D, 0xAB, 0x48, 0xFE, 0xFF, 0xFF};
    if (!Patch::Install(gHook,RVA_HOOK,(void*)&Detour,expected,14)) return false;
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}


// ============================================================
// Character Select SlotSelect — exact current slot state
// ============================================================
namespace CharacterSelectSlotSelect {

constexpr uintptr_t RVA_HOOK=0x00486C40;
constexpr size_t STRIDE=0x440;
constexpr size_t OFF_WINDOW_FIRST=0x4C0;
constexpr size_t OFF_CURRENT_SLOT=0x4CC;
constexpr size_t OFF_SLOT_COUNT=0x4D8;
constexpr size_t OFF_SCROLL_ANIM=0x4F4;

using Fn=void(__fastcall*)(void*,int,unsigned char,int);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static ScreenOwnerCache::OwnerToken gOwnerCache;
static OutfitPresetReader::Selection gSelection[2];
static thread_local BYTE* gActiveState=nullptr;
static thread_local int gActivePlayer=-1;

static void ResetSpeechCache() {
    for(auto& selection:gSelection)selection={};
    gOwnerCache.Reset();
}

static bool HandleSlotName(uintptr_t caller,const char* path,const char* text) {
    if(!gActiveState)return false;
    const bool empty=caller==0x004870A4;
    if(!empty && caller!=0x00486FAB)return false;
    const int panel=OutfitPresetReader::Panel(path,gActivePlayer,empty);
    if(panel<0)return false;
    const int first=*reinterpret_cast<const int*>(gActiveState+OFF_WINDOW_FIRST);
    const int scroll=*reinterpret_cast<const int*>(gActiveState+OFF_SCROLL_ANIM);
    const int count=*reinterpret_cast<const int*>(gActiveState+OFF_SLOT_COUNT);
    auto label=empty && text?T7Loc::Resolve(text):std::wstring();
    if(label.empty() && text)label=T7Loc::ToWide(text);
    gSelection[gActivePlayer].Capture(first,scroll,panel,count,label);
    return true;
}

static void __fastcall Detour(void* self,int player,unsigned char refresh,int direction) {
    const uintptr_t caller=(uintptr_t)_ReturnAddress()-(uintptr_t)GetModuleHandleW(nullptr);
    if(!self || player<0 || player>1 || (caller!=0x00482B82 && caller!=0x00485C27)){
        gOriginal(self,player,refresh,direction);
        return;
    }
    // SlotSelect is reused by multiple character-selection flows.
    if(gOwnerCache.Changed((uintptr_t)self))
        for(auto& selection:gSelection)selection={};
    auto& selection=gSelection[player];
    if(caller==0x00482B82)selection={};
    auto state=static_cast<BYTE*>(self)+player*STRIDE;
    const auto oldState=gActiveState;
    const int oldPlayer=gActivePlayer;
    gActiveState=state;
    gActivePlayer=player;
    gOriginal(self,player,refresh,direction);
    gActiveState=oldState;
    gActivePlayer=oldPlayer;
    const int slot=*reinterpret_cast<const int*>(state+OFF_CURRENT_SLOT);
    const int count=*reinterpret_cast<const int*>(state+OFF_SLOT_COUNT);
    const auto speech=selection.Read(slot,count);
    if(!speech.empty())T7Speech::SayInterrupt(speech.c_str());
}

static bool Install() {
    static const BYTE expected[17]={
        0x40,0x53,0x55,0x56,0x41,0x54,0x41,0x55,0x41,0x57,
        0x48,0x81,0xEC,0x98,0x01,0x00,0x00
    };
    if (!Patch::Install(gHook,RVA_HOOK,(void*)&Detour,expected,17))return false;
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}







// ============================================================
// V49 SAFE — Replay Result Menu static map only
// ============================================================
// Runtime stability baseline: V48 ReplayTips.
// The old V49 added a NEW trampoline at shared renderer RVA 0x004C9B40.
// This safe rebuild intentionally DOES NOT hook that renderer.
//
// Exact static facts retained for future integration into an already-existing
// safe shared hook, if/when one exists:
//   selected-option renderer return RVA: 0x0030F486
//   shared renderer RVA:               0x004C9B40
//   native cursor:                     [self+0x28]
//   previous cursor:                   [self+0x2C]
//
// No runtime code below is added for Replay Result Menu.

// ============================================================
// Replay Tips — exact native tip text
// ============================================================
namespace ReplayTipsAccessibility {

// Native method at VA 0x140315610:
//   RCX = ReplayTipsImpl*
//   EDX = native tip/mode value
//   R8  = exact tip text string
//   R9D = exact tip identifier
//
// Static code immediately:
//   [self+0x30] = EDX
//   [self+0x34] = 120
//   [self+0x38] = (EDX == 4)
//   formats R8 through "%s" into self+0x139
//   [self+0x23C] = R9D
constexpr uintptr_t RVA_SET_TIP=0x00315610;

using Fn=void(__fastcall*)(
    void* self,
    int mode,
    const char* text,
    int tipId);

static Fn gOriginal=nullptr;
static Patch::Hook gHook;

static int gLastTipId=INT_MIN;
static int gLastMode=INT_MIN;
static std::wstring gLastText;

static void __fastcall Detour(
    void* self,
    int mode,
    const char* text,
    int tipId)
{
    gOriginal(self,mode,text,tipId);

    if (!text || !*text)
        return;

    std::wstring value=T7Loc::Resolve(text);
    if (value.empty())
        value=T7Loc::ToWide(text);

    if (value.empty())
        return;

    if (tipId==gLastTipId &&
        mode==gLastMode &&
        value==gLastText)
        return;

    gLastTipId=tipId;
    gLastMode=mode;
    gLastText=value;

    T7Speech::SayInterrupt(value.c_str());
}

static bool Install() {
    // Exact first 16 bytes:
    // mov [rsp+08],rbx
    // push rdi
    // sub rsp,20h
    // cmp edx,4
    // mov [rcx+30h],edx
    //
    // Complete instructions only, no RIP-relative operand.
    static const BYTE expected[16]={
        0x48,0x89,0x5C,0x24,0x08,
        0x57,
        0x48,0x83,0xEC,0x20,
        0x83,0xFA,0x04,
        0x89,0x51,0x30
    };

    if (!Patch::Install(
        gHook,RVA_SET_TIP,(void*)&Detour,expected,16))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}


// ============================================================
// My Replays & Tips — exact ReplaySelect native cursor
// ============================================================
namespace ReplaySelectAccessibility {

// ReplaySelectImpl virtual method used by ProcessMain after the native
// absolute cursor changes. It renders the visible replay list and begins by
// using:
//   [self+0x2C] = absolute current replay index
//   [self+0x40] = native maximum replay index
// The same fields are manipulated directly by ProcessMain.
constexpr uintptr_t RVA_LIST_RENDER=0x00313F10;
constexpr size_t OFF_CURRENT=0x2C;
constexpr size_t OFF_MAX=0x40;

using Fn=void(__fastcall*)(void* self);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;

static int gLastCurrent=-999;
static int gLastMax=-999;
static ScreenOwnerCache::OwnerToken gOwnerCache;

// Exact active ReplaySelect context while the native list renderer writes
// the visible replay metadata.
static thread_local void* gActiveSelf=nullptr;

constexpr size_t OFF_CURSOR_PANEL=0x34;
constexpr size_t OFF_WINDOW_START=0x38;
constexpr size_t OFF_SCROLL_TRANSITION=0x3C;

constexpr uintptr_t RVA_DATE_RETURN=0x0030FD22;
constexpr uintptr_t RVA_PLAYER_ID_RETURN=0x0031028B;
constexpr uintptr_t RVA_STAGE_RETURN=0x00310A92;
constexpr uintptr_t RVA_FAVORITE_STATE_RETURN=0x0030FC60;

// ReplaySelect/BattleLog page and headings.
constexpr uintptr_t RVA_PAGE_COUNTER_RETURN=0x0030FFD9;
constexpr uintptr_t RVA_TITLE1_RETURN=0x00310DBB;
constexpr uintptr_t RVA_TITLE2_RETURN=0x00310E2B;
// V158 SAFE: additional screen-level BattleLog indexes.
constexpr uintptr_t RVA_BATTLE_CARD_INDEX_RETURN=0x0030FF4F;
constexpr uintptr_t RVA_STAGE_INDEX_RETURN=0x0030FF8F;
// V166 SAFE: BattleLog selected replay native mode name.
// The native function receives the same zero-based panel index used to build
// "$mode_name_%d" as index+1, matching the existing selected-panel filter.
constexpr uintptr_t RVA_MODE_NAME_RETURN=0x00310502;

// V175 SAFE LARGE BUILD: BattleLog native selected-row `$sub%d`.
// Three native list-build variants use the existing shared renderer.
constexpr uintptr_t RVA_BATTLELOG_SUB_A_RETURN=0x005350D6;
constexpr uintptr_t RVA_BATTLELOG_SUB_B_RETURN=0x00535337;
constexpr uintptr_t RVA_BATTLELOG_SUB_C_RETURN=0x005355AB;
static std::wstring gLastBattleLogSub;
static int gLastBattleLogSubPanel=-1;

static std::wstring gLastDate;
static std::wstring gLastPlayerL;
static std::wstring gLastPlayerR;
static std::wstring gLastStage;
static std::wstring gLastModeName;
static std::wstring gLastPageCounter;
static std::wstring gLastTitle1;
static std::wstring gLastTitle2;
static std::wstring gLastBattleCardIndex;
static std::wstring gLastStageIndex;
static int gLastFavorite=-1;
static bool gRowChanged=false;
static std::wstring gLastRowSpeech;

void ResetSpeechCache() {
    gLastRowSpeech.clear();
    gLastCurrent=-999;
    gLastMax=-999;
    gLastDate.clear();
    gLastPlayerL.clear();
    gLastPlayerR.clear();
    gLastStage.clear();
    gLastModeName.clear();
    gLastPageCounter.clear();
    gLastTitle1.clear();
    gLastTitle2.clear();
    gLastBattleCardIndex.clear();
    gLastStageIndex.clear();
    gLastBattleLogSub.clear();
    gLastBattleLogSubPanel=-1;
    gLastFavorite=-1;
}

static int SelectedVisiblePanel() {
    if (!gActiveSelf)
        return -1;

    BYTE* p=(BYTE*)gActiveSelf;
    int panel=*reinterpret_cast<int*>(p+OFF_CURSOR_PANEL);
    BYTE transition=*reinterpret_cast<BYTE*>(p+OFF_SCROLL_TRANSITION);

    // Exact native renderer 0x140314860:
    // selectedVisiblePanel = [self+0x34] + ([self+0x3C] != 0)
    if (transition)
        ++panel;

    return panel;
}

static bool ParseOneBasedSuffix(
    const char* path,
    const char* prefix,
    int& panelZeroBased)
{
    if (!path || !prefix)
        return false;

    size_t n=strlen(prefix);
    if (strncmp(path,prefix,n)!=0)
        return false;

    const char* p=path+n;
    int v=0;
    int digits=0;
    while (*p>='0' && *p<='9') {
        v=v*10+(*p-'0');
        ++p;
        ++digits;
    }

    if (!digits || *p!='\0' || v<=0)
        return false;

    panelZeroBased=v-1;
    return true;
}

static bool ParseFavoritePath(const char* path,int& panelZeroBased) {
    if (!path)
        return false;

    int panel=-1;
    char tail=0;
    if (sscanf_s(
        path,
        "ListArea_mc.List_mc.Panel%d.Icon_FavoriteMark_mc%c",
        &panel,
        &tail,
        1)==1 &&
        panel>=0) {
        panelZeroBased=panel;
        return true;
    }

    return false;
}

static bool IsSelectedPanel(int panel) {
    int selected=SelectedVisiblePanel();
    return selected>=0 && panel==selected;
}

static void SpeakField(
    const wchar_t* label,
    const char* text,
    std::wstring& last)
{
    auto value=text?T7Loc::ToWide(text):std::wstring();
    if(value!=last){last=std::move(value);gRowChanged=true;}
}

static bool HandleText(
    uintptr_t callerRva,
    const char* path,
    const char* text)
{
    // Screen-level ReplaySelect/BattleLog fields. These have exact native
    // caller RVAs and exact dynamic paths, so they do not need panel state.
    if (callerRva==RVA_PAGE_COUNTER_RETURN &&
        path && strcmp(path,"$page_counter")==0) {
        if (!text || !*text)
            return true;

        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastPageCounter) {
            gLastPageCounter=value;
            T7Speech::SayInterrupt(value.c_str());
        }
        return true;
    }

    if (callerRva==RVA_TITLE1_RETURN &&
        path && strcmp(path,"$title_1")==0) {
        if (!text || !*text)
            return true;

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (!value.empty() && value!=gLastTitle1) {
            gLastTitle1=value;
            T7Speech::SayInterrupt(value.c_str());
        }
        return true;
    }

    if (callerRva==RVA_TITLE2_RETURN &&
        path && strcmp(path,"$title_2")==0) {
        if (!text || !*text)
            return true;

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (!value.empty() && value!=gLastTitle2) {
            gLastTitle2=value;
            T7Speech::SayInterrupt(value.c_str());
        }
        return true;
    }

    // V158 SAFE: screen-level BattleLog indexes. These are not panel rows.
    if (callerRva==RVA_BATTLE_CARD_INDEX_RETURN &&
        path && strcmp(path,"$index_battle_card")==0) {
        if (!text || !*text)
            return true;
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastBattleCardIndex) {
            gLastBattleCardIndex=value;
            T7Speech::SayInterrupt(value.c_str());
        }
        return true;
    }

    if (callerRva==RVA_STAGE_INDEX_RETURN &&
        path && strcmp(path,"$index_stage")==0) {
        if (!text || !*text)
            return true;
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastStageIndex) {
            gLastStageIndex=value;
            T7Speech::SayInterrupt(value.c_str());
        }
        return true;
    }

    if (!gActiveSelf)
        return false;

    int panel=-1;

    if (callerRva==RVA_DATE_RETURN &&
        ParseOneBasedSuffix(path,"$date_",panel)) {
        if (IsSelectedPanel(panel))
            SpeakField(T7_TEXT(L"My Replays, date, ",L"Moje powtórki, powtórka, data, "),text,gLastDate);
        return true;
    }

    if (callerRva==RVA_PLAYER_ID_RETURN) {
        if (ParseOneBasedSuffix(path,"$player_id_l_",panel)) {
            if (IsSelectedPanel(panel))
                SpeakField(T7_TEXT(L"My Replays, left, ",L"Moje powtórki, lewy gracz, "),text,gLastPlayerL);
            return true;
        }

        if (ParseOneBasedSuffix(path,"$player_id_r_",panel)) {
            if (IsSelectedPanel(panel))
                SpeakField(T7_TEXT(L"My Replays, right, ",L"Moje powtórki, prawy gracz, "),text,gLastPlayerR);
            return true;
        }
    }

    if (callerRva==RVA_STAGE_RETURN &&
        ParseOneBasedSuffix(path,"$stage_name_",panel)) {
        if (IsSelectedPanel(panel))
            SpeakField(T7_TEXT(L"My Replays, stage, ",L"Moje powtórki, arena, "),text,gLastStage);
        return true;
    }

    // V166 SAFE: native BattleLog mode name for the selected visible panel.
    // The caller formats "$mode_name_%d" from its native zero-based panel
    // argument + 1, so ParseOneBasedSuffix maps directly back to that panel.
    if (callerRva==RVA_MODE_NAME_RETURN &&
        ParseOneBasedSuffix(path,"$mode_name_",panel)) {
        if (IsSelectedPanel(panel))
            SpeakField(T7_TEXT(L"My Replays, mode, ",L"Moje powtórki, tryb, "),text,gLastModeName);
        return true;
    }

    // V175 SAFE: selected BattleLog `$sub%d` row field.
    if ((callerRva==RVA_BATTLELOG_SUB_A_RETURN ||
         callerRva==RVA_BATTLELOG_SUB_B_RETURN ||
         callerRva==RVA_BATTLELOG_SUB_C_RETURN) &&
        ParseOneBasedSuffix(path,"$sub",panel)) {
        if (IsSelectedPanel(panel) && text && *text) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);

            if (!value.empty() &&
                (panel!=gLastBattleLogSubPanel ||
                 value!=gLastBattleLogSub)) {
                gLastBattleLogSubPanel=panel;
                gLastBattleLogSub=value;
                gRowChanged=true;
            }
        }
        return true;
    }

    return false;
}

static bool HandleState(
    uintptr_t callerRva,
    const char* path,
    const char* state)
{
    if (!gActiveSelf || callerRva!=RVA_FAVORITE_STATE_RETURN)
        return false;

    int panel=-1;
    if (!ParseFavoritePath(path,panel))
        return false;

    if (!IsSelectedPanel(panel))
        return true;

    int favorite=-1;
    if (state && strcmp(state,"Marked")==0)
        favorite=1;
    else if (state && strcmp(state,"UnMarked")==0)
        favorite=0;
    else
        return true;

    if (favorite==gLastFavorite)
        return true;

    gLastFavorite=favorite;

    gRowChanged=true;
    return true;
}

static void __fastcall Detour(void* self) {
    if (self && gOwnerCache.Changed((uintptr_t)self))
        ResetSpeechCache();

    int currentBefore=-1;
    int maxBefore=-1;
    bool selectionChanged=false;

    if (self) {
        BYTE* p=(BYTE*)self;
        currentBefore=*reinterpret_cast<int*>(p+OFF_CURRENT);
        maxBefore=*reinterpret_cast<int*>(p+OFF_MAX);
        if (maxBefore>=0 && currentBefore>=0 && currentBefore<=maxBefore)
            selectionChanged=(currentBefore!=gLastCurrent);
    }

    if (selectionChanged) {
        // V230: selected-row content must be allowed to speak again even
        // when the new replay has the same text as a previously visited row.
        gLastDate.clear();
        gLastPlayerL.clear();
        gLastPlayerR.clear();
        gLastStage.clear();
        gLastModeName.clear();
        gLastBattleLogSub.clear();
        gLastBattleLogSubPanel=-1;
        gLastFavorite=-1;
    }

    gRowChanged=selectionChanged;
    gActiveSelf=self;
    gOriginal(self);
    gActiveSelf=nullptr;

    if (!self)
        return;

    BYTE* p=(BYTE*)self;
    int current=*reinterpret_cast<int*>(p+OFF_CURRENT);
    int maxIndex=*reinterpret_cast<int*>(p+OFF_MAX);

    if (maxIndex<0 || current<0 || current>maxIndex)
        return;

    if(gRowChanged || current!=gLastCurrent || maxIndex!=gLastMax) {
        std::wstring speech;
        auto add=[&](const std::wstring& field) {
            if(field.empty())return;
            if(!speech.empty())speech+=L". ";
            speech+=field;
        };
        auto labeled=[&](const wchar_t* label,const std::wstring& value) {
            if(!value.empty())add(std::wstring(label)+value);
        };
        add(std::to_wstring(current+1)+T7_TEXT(L" of ",L" z ")+std::to_wstring(maxIndex+1));
        labeled(T7_TEXT(L"Left player: ",L"Lewy gracz: "),gLastPlayerL);
        labeled(T7_TEXT(L"Right player: ",L"Prawy gracz: "),gLastPlayerR);
        labeled(T7_TEXT(L"Stage: ",L"Arena: "),gLastStage);
        labeled(T7_TEXT(L"Date: ",L"Data: "),gLastDate);
        add(gLastModeName);
        add(gLastBattleLogSub);
        if(gLastFavorite>=0)add(gLastFavorite?T7_TEXT(L"Favorite",L"Ulubiona"):
                                             T7_TEXT(L"Not favorite",L"Nie jest ulubiona"));
        if(speech!=gLastRowSpeech) {
            gLastRowSpeech=speech;
            T7Speech::SayInterrupt(speech.c_str());
        }
    }
    gLastCurrent=current;
    gLastMax=maxIndex;
}

static bool Install() {
    // VA 0x140313F10. Exact first 18 bytes:
    //   push rbp
    //   push rbx
    //   lea rbp,[rsp-758h]
    //   sub rsp,858h
    // Complete instructions only; no RIP-relative operand in stolen bytes.
    static const BYTE expected[18]={
        0x40,0x55,
        0x53,
        0x48,0x8D,0xAC,0x24,0xA8,0xF8,0xFF,0xFF,
        0x48,0x81,0xEC,0x58,0x08,0x00,0x00
    };

    if (!Patch::Install(
        gHook,RVA_LIST_RENDER,(void*)&Detour,expected,18))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}


// ============================================================
// Gallery exact selected thumbnail/index
// ============================================================
namespace GallerySelection {

// Three native Gallery thumbnail renderers share the exact same
// selected-index field at self+0x6C0.
constexpr uintptr_t RVA_RENDER_A=0x004B4350;
constexpr uintptr_t RVA_RENDER_B=0x004B4820;
constexpr uintptr_t RVA_RENDER_C=0x004B4CF0;

constexpr size_t OFF_SELECTED_INDEX=0x6C0;
constexpr size_t OFF_CATEGORY_ID=0x4FC;

using Fn=void(__fastcall*)(void* self);

static Fn gOriginalA=nullptr;
static Fn gOriginalB=nullptr;
static Fn gOriginalC=nullptr;

static Patch::Hook gHookA;
static Patch::Hook gHookB;
static Patch::Hook gHookC;

static int gLastIndex=-999;
static int gLastCategory=-999;

// Active Gallery renderer context. The exact item price/state writes happen
// inside the native renderer call chain, so expose self only during that chain.
static thread_local void* gActiveSelf=nullptr;

static std::wstring gSelectedPrice;
static int gPriceIndex=-1;
static std::wstring gLastStateSpeech;

void ResetSpeechCache() {
    gLastIndex=-999;
    gLastCategory=-999;
    gSelectedPrice.clear();
    gPriceIndex=-1;
    gLastStateSpeech.clear();
}

constexpr uintptr_t RVA_PRICE_SETTER_RETURN=0x004B3D92;
constexpr uintptr_t RVA_STATE_RETURN_A=0x004B45A3;
constexpr uintptr_t RVA_STATE_RETURN_B=0x004B4A77;
constexpr uintptr_t RVA_STATE_RETURN_C=0x004B4F43;

constexpr size_t OFF_PAGE=0x6E4;

static bool ParsePanelFromThumbPath(const char* path,int& panelZeroBased) {
    if (!path)
        return false;

    const char* p=strstr(path,"Thumb_");
    if (!p)
        return false;
    p+=6;

    int v=0;
    int digits=0;
    while (*p>='0' && *p<='9') {
        v=v*10+(*p-'0');
        ++p;
        ++digits;
    }
    if (!digits || v<=0)
        return false;

    panelZeroBased=v-1;
    return true;
}

static bool ParsePanelFromPricePath(const char* path,int& panelZeroBased) {
    if (!path || strncmp(path,"$price_",7)!=0)
        return false;

    const char* p=path+7;
    int v=0;
    int digits=0;
    while (*p>='0' && *p<='9') {
        v=v*10+(*p-'0');
        ++p;
        ++digits;
    }
    if (!digits || *p!='\0' || v<=0)
        return false;

    panelZeroBased=v-1;
    return true;
}

static int AbsoluteFromPanel(int panelZeroBased) {
    if (!gActiveSelf || panelZeroBased<0)
        return -1;

    BYTE* p=(BYTE*)gActiveSelf;
    int page=*reinterpret_cast<int*>(p+OFF_PAGE);
    if (page<0)
        return -1;

    // Exact native renderer:
    //   EBX = [self+0x6E4] * 5
    //   item = EBX + panelZeroBased
    return page*5+panelZeroBased;
}

static bool HandlePrice(
    uintptr_t callerRva,
    const char* path,
    const char* text)
{
    if (callerRva!=RVA_PRICE_SETTER_RETURN || !gActiveSelf)
        return false;

    int panel=-1;
    if (!ParsePanelFromPricePath(path,panel))
        return false;

    int absolute=AbsoluteFromPanel(panel);
    int selected=*reinterpret_cast<int*>(
        (BYTE*)gActiveSelf+OFF_SELECTED_INDEX);

    if (absolute!=selected)
        return true;

    gSelectedPrice.clear();
    gPriceIndex=selected;

    if (text && *text)
        gSelectedPrice=T7Loc::ToWide(text);

    return true;
}

static bool HandleState(
    uintptr_t callerRva,
    const char* path,
    const char* state)
{
    if (!gActiveSelf)
        return false;

    if (callerRva!=RVA_STATE_RETURN_A &&
        callerRva!=RVA_STATE_RETURN_B &&
        callerRva!=RVA_STATE_RETURN_C)
        return false;

    int panel=-1;
    if (!ParsePanelFromThumbPath(path,panel))
        return false;

    int absolute=AbsoluteFromPanel(panel);
    int selected=*reinterpret_cast<int*>(
        (BYTE*)gActiveSelf+OFF_SELECTED_INDEX);

    if (absolute!=selected)
        return true;

    if (!state || !*state)
        return true;

    std::wstring nativeState=T7Loc::ToWide(state);
    // V185 native-only: selected is the game's real selected index and
    // state is the exact state token written by Tekken. Do not translate
    // or invent labels around either value.
    std::wstring speech;
    if (!nativeState.empty()) speech+=nativeState;
    if (gPriceIndex==selected && !gSelectedPrice.empty()) {
        if (!speech.empty()) speech+=L", ";
        speech+=gSelectedPrice;
    }

    if (speech==gLastStateSpeech)
        return true;

    gLastStateSpeech=speech;
    T7Speech::SayInterrupt(speech.c_str());
    return true;
}

static void PrepareSelection(void* self) {
    if (!self)
        return;

    BYTE* p=(BYTE*)self;
    int selected=*reinterpret_cast<int*>(p+OFF_SELECTED_INDEX);
    int category=*reinterpret_cast<int*>(p+OFF_CATEGORY_ID);
    if (selected<0 || selected>100000)
        return;

    if (selected!=gLastIndex || category!=gLastCategory) {
        gLastIndex=selected;
        gLastCategory=category;

        // V230: allow selected native price/state to speak again when moving
        // between items/categories, including equal repeated values.
        gSelectedPrice.clear();
        gPriceIndex=-1;
        gLastStateSpeech.clear();
    }
}

static void __fastcall DetourA(void* self) {
    PrepareSelection(self);
    gActiveSelf=self;
    gOriginalA(self);
    gActiveSelf=nullptr;
}

static void __fastcall DetourB(void* self) {
    PrepareSelection(self);
    gActiveSelf=self;
    gOriginalB(self);
    gActiveSelf=nullptr;
}

static void __fastcall DetourC(void* self) {
    PrepareSelection(self);
    gActiveSelf=self;
    gOriginalC(self);
    gActiveSelf=nullptr;
}

static bool InstallOne(
    Patch::Hook& hook,
    uintptr_t rva,
    void* detour,
    Fn& original)
{
    // Exact first 20 bytes shared by all three functions:
    // mov rax,rsp
    // mov [rax+10],rbx
    // mov [rax+18],rbp
    // mov [rax+20],rsi
    // push rdi
    // push r12
    // push r13
    static const BYTE expected[20]={
        0x48,0x8B,0xC4,
        0x48,0x89,0x58,0x10,
        0x48,0x89,0x68,0x18,
        0x48,0x89,0x70,0x20,
        0x57,
        0x41,0x54,
        0x41,0x55
    };

    if (!Patch::Install(hook,rva,detour,expected,20))
        return false;

    original=reinterpret_cast<Fn>(hook.trampoline);
    return true;
}

static bool Install() {
    bool ok=true;
    ok&=InstallOne(
        gHookA,RVA_RENDER_A,(void*)&DetourA,gOriginalA);
    ok&=InstallOne(
        gHookB,RVA_RENDER_B,(void*)&DetourB,gOriginalB);
    ok&=InstallOne(
        gHookC,RVA_RENDER_C,(void*)&DetourC,gOriginalC);
    return ok;
}
}


// ============================================================
// V250.2 GLOBAL CONTENT-ONLY POLICY
// Suppress native contextual descriptions/help prose before any older/newer
// shared-renderer handler can speak it. Dialog alerts and story content are
// deliberately NOT suppressed.
// ============================================================
namespace ContentOnlyGlobalPolicy {

static bool Suppress(const char* path) {
    if (!path || !*path)
        return false;

    // Contextual help / explanation families.
    if (strncmp(path,"$button_help",12)==0)
        return true;
    if (strncmp(path,"$viewer_help_",13)==0)
        return true;
    if (strncmp(path,"$help",5)==0)
        return true;

    // Information-bar explanatory text.
    if (strcmp(path,"$InfoText0")==0 ||
        strcmp(path,"$InfoText1")==0 ||
        strcmp(path,"$InfoText2")==0)
        return true;

    // Standalone explanatory title/rule text.
    if (strcmp(path,"$MessageText")==0 ||
        strcmp(path,"$RuleText")==0)
        return true;

    // Controller/help-screen warnings and prose. Commands/buttons remain.
    if (strcmp(path,"$Player1_Warning")==0 ||
        strcmp(path,"$Player2_Warning")==0 ||
        strcmp(path,"$Player1_Text0")==0 ||
        strcmp(path,"$Player1_Text1")==0 ||
        strcmp(path,"$Player1_Text2")==0 ||
        strcmp(path,"$Player1_Text3")==0 ||
        strcmp(path,"$Player2_Text0")==0 ||
        strcmp(path,"$Player2_Text1")==0 ||
        strcmp(path,"$Player2_Text2")==0 ||
        strcmp(path,"$Player2_Text3")==0)
        return true;

    return false;
}

}


// ============================================================
// Stage Select
// ============================================================
namespace StageSelect {
constexpr uintptr_t RVA_HOOK=0x0052F060;
constexpr size_t OFF_X=0x178, OFF_Y=0x17C;
constexpr int COLS=11, ROWS=3;
static const uint8_t kGrid[ROWS][COLS]={
    { 0xFE, 0x00, 0x01, 0x02, 0x35, 0x03, 0x04, 0x36, 0x05, 0x06, 0x07 },
    { 0x08, 0x09, 0x1E, 0x1F, 0x20, 0x21, 0x23, 0x24, 0x25, 0x27, 0x29 },
    { 0x28, 0x37, 0x33, 0x34, 0x38, 0x39, 0x3A, 0x3B, 0xFF, 0xFF, 0xFF }
};

// V70 SAFE: fallback stage names mirror Tekken 7 stage names.
// The stage IDs/grid are unchanged. These strings are used only when speaking
// the already-proven selected stage and are not inferred from cursor clicks.
static const wchar_t* StageName(uint8_t id) {
    switch(id) {
    case 0x00: return L"Mishima Dojo";
    case 0x01: return L"Forgotten Realm";
    case 0x02: return L"Jungle Outpost";
    case 0x03: return L"Arctic Snowfall";
    case 0x04: return L"Twilight Conflict";
    case 0x05: return L"Dragon's Nest";
    case 0x06: return L"Souq";
    case 0x07: return L"Devil's Pit";
    case 0x08: return L"Mishima Building";
    case 0x09: return L"Abandoned Temple";
    case 0x1E: return L"Duomo di Sirio";
    case 0x1F: return L"Arena";
    case 0x20: return L"G Corp. Helipad";
    case 0x21: return L"G Corp. Helipad (Night)";
    case 0x23: return L"Brimstone & Fire";
    case 0x24: return L"Precipice of Fate";
    case 0x25: return L"Violet Systems";
    case 0x27: return L"Geometric Plane";
    case 0x28: return L"Infinite Azure";
    case 0x29: return L"Kinder Gym";
    case 0x33: return L"Howard Estate";
    case 0x34: return L"Hammerhead";
    case 0x35: return L"Jungle Outpost 2";
    case 0x36: return L"Twilight Conflict 2";
    case 0x37: return L"Infinite Azure 2";
    case 0x38: return L"Last Day on Earth";
    case 0x39: return L"Cave of Enlightenment";
    case 0x3A: return L"Vermilion Gates";
    case 0x3B: return L"Island Paradise";
    case 0xFE: return T7_TEXT(L"Random",L"Losowo");
    default: return L"";
    }
}

using Fn=void(__fastcall*)(void*,void*);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static int gLastX=-999,gLastY=-999;
static uint8_t gLastId=0xFF;
static ScreenOwnerCache::OwnerToken gOwnerCache;

// V52 SAFE — exact Stage Select lock-state context.
// Reuses the already-installed shared state hook at RVA 0x00453E70.
static thread_local void* gActiveSelf=nullptr;
static int gLastLockState=-1;
static int gLastSpokenLockState=-999;

// V60 SAFE: Stage Select is also reused. Reset its duplicate-speech cache
// when a new Practice opponent flow starts, so the first arena is spoken
// even when it is the same arena as in the previous session.
static void ResetSpeechCache() {
    gLastX=-999;
    gLastY=-999;
    gLastId=0xFF;
    gLastLockState=-1;
    gLastSpokenLockState=-999;
    gOwnerCache.Reset();
}

constexpr uintptr_t RVA_LOCK_PATH=0x02859F88;

static bool HandleState(
    uintptr_t callerRva,
    const char* path,
    const char* state)
{
    (void)callerRva;

    if (!gActiveSelf || !path || !state)
        return false;

    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    const char* lockPath=
        reinterpret_cast<const char*>(base+RVA_LOCK_PATH);

    // Exact pointer identity:
    // "StageSelect_mc.StagePanel_mc.Icon_Lock_L_mc"
    if (path!=lockPath)
        return false;

    int locked=-1;
    if (strcmp(state,"On")==0)
        locked=1;
    else if (strcmp(state,"Off")==0)
        locked=0;
    else
        return true;

    // V61 SAFE: cache the exact native lock state here, but do not speak it
    // separately. StageSelect::Detour combines name, position and lock state
    // into one NVDA utterance so messages do not interrupt each other.
    gLastLockState=locked;
    return true;
}

static void __fastcall Detour(void* self,void* context) {
    // V2.76 SAFE: do this before the original call because the original can
    // emit the already-captured lock-state callback for the current tile.
    if (self && gOwnerCache.Changed((uintptr_t)self)) {
        gLastX=-999;
        gLastY=-999;
        gLastId=0xFF;
        gLastLockState=-1;
        gLastSpokenLockState=-999;
    }
    gActiveSelf=self;
    gOriginal(self,context);
    gActiveSelf=nullptr;

    // Reaching Stage Select ends the temporary Practice CPU speech context.
    CharacterSelect::EndCpuOpponentContext();

    if (!self) return;
    BYTE* p=(BYTE*)self;
    int x=*reinterpret_cast<int*>(p+OFF_X);
    int y=*reinterpret_cast<int*>(p+OFF_Y);
    if (x<0||x>=COLS||y<0||y>=ROWS) return;
    uint8_t id=kGrid[y][x];
    if (id==0xFF) return;
    // V63 SAFE: lock state is part of the spoken Stage Select state.
    // Do not suppress speech only because the cursor stayed on the same tile:
    // the native lock callback may update availability for that same tile.
    if (x==gLastX && y==gLastY && id==gLastId &&
        gLastLockState==gLastSpokenLockState) return;
    gLastX=x; gLastY=y; gLastId=id;
    gLastSpokenLockState=gLastLockState;
    const wchar_t* n=StageName(id);
    if (n && *n) {
        int position=0;
        for (int yy=0; yy<ROWS; ++yy) {
            for (int xx=0; xx<COLS; ++xx) {
                if (kGrid[yy][xx]==0xFF) continue;
                ++position;
                if (xx==x && yy==y) {
                    yy=ROWS;
                    break;
                }
            }
        }

        std::wstring speech=n;
        if (gLastLockState==1)
            speech+=T7_TEXT(L", locked",L", zablokowana");
        else if (gLastLockState==0)
            speech+=T7_TEXT(L", available",L", dostępna");
        // V250.3: Stage Select is cursor navigation, so rapid movement must
        // interrupt the previous arena name just like Character Select.
        T7Speech::SayInterrupt(speech.c_str());
    }
}

static bool Install() {
    static const BYTE expected[15]={0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18};
    if (!Patch::Install(gHook,RVA_HOOK,(void*)&Detour,expected,15)) return false;
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}

// Forward declaration for a safe Practice speech-cache reset used when a
// new Practice setup flow begins. No new hook or memory address is involved.
namespace Practice { static void ResetSpeechCache(); }

// ============================================================
// Play Side Select
// ============================================================
#include "PlaySideReader.h"
namespace PlaySide {
static PlaySideReader::Reader reader;
static bool HandleState(uintptr_t caller,void* movie,const char* path,const char* state,bool animation){
    auto speech=reader.Read(caller,(uintptr_t)movie,path,state,animation);
    if(!speech)return false;
    std::wstring spoken=speech;
    NavigationContext::Append(spoken,reader.last,2);
    if(caller==0x5159B2){
        CharacterSelect::ResetSpeechCache();
        CharacterSelectSlotSelect::ResetSpeechCache();
        CharacterSelect::BeginCpuOpponentContext();
        StageSelect::ResetSpeechCache();
        Practice::ResetSpeechCache();
        T7Speech::SayAppend(spoken.c_str());
    }else if(*speech) T7Speech::SayInterrupt(spoken.c_str());
    return true;
}
}

// ============================================================
// Practice
// ============================================================
namespace Practice {
constexpr uintptr_t RVA_MAIN_CURSOR=0x005399A0;
constexpr uintptr_t RVA_SUB_CURSOR =0x00539B90;
constexpr uintptr_t RVA_GET_SETTINGS=0x007591F0;

// V2.79 VERIFIED: native dynamic-value vector used by Practice row type 0x09.
// Exact supported EXE evidence:
//   0x140538339 reads begin/end, searches entry+0x00 for settings+0x1C,
//   0x14053A3CE repeats the search for rendering, and
//   0x14053A421 loads the displayed text pointer from entry+0x08.
// Vector entries are exactly 0x20 bytes. No new hook is required.
constexpr uintptr_t RVA_DYNAMIC09_BEGIN=0x034D6BD8;
constexpr uintptr_t RVA_DYNAMIC09_END  =0x034D6BE0;
constexpr size_t DYNAMIC09_STRIDE=0x20;
constexpr size_t DYNAMIC09_ID_OFFSET=0x00;
constexpr size_t DYNAMIC09_TEXT_OFFSET=0x08;

struct MenuRow { const char* key; uint8_t type; int fieldOffset; };
struct ValueEntry { int value; const char* key; };

static const MenuRow kPage0[] = {
    {"prc_639", 0x05, 4},
    {"prc_640", 0x06, 8},
    {"prc_649", 0x07, 12},
    {"prc_650", 0x08, 16},
    {"S3_002_prc_001", 0x29, -1},
    {"prc_651", 0x2D, -1},
    {"pause_menu_003", 0x2E, -1},
    {"S3_002_prc_000", 0x2C, -1},
    {"prc_654", 0x2F, -1},
    {"S2_003_qsel_000", 0x32, -1},
    {"versus_msg_017", 0x31, -1},
    {"pause_menu_005", 0x30, -1},
    {"pause_menu_006", 0x33, -1},
};
static const MenuRow kPage1[] = {
    {"prc_713", 0x09, 28},
    {"prc_715", 0x0A, 32},
    {"prc_716", 0x0B, 36},
    {"prc_717", 0x0C, 40},
    {"prc_718", 0x0D, 44},
    {"prc_719", 0x0E, 48},
    {"prc_651", 0x2D, -1},
    {"pause_menu_003", 0x2E, -1},
    {"S3_002_prc_000", 0x2C, -1},
    {"prc_654", 0x2F, -1},
    {"S2_003_qsel_000", 0x32, -1},
    {"versus_msg_017", 0x31, -1},
    {"pause_menu_005", 0x30, -1},
    {"pause_menu_006", 0x33, -1},
};
static const MenuRow kPage2[] = {
    {"prc_739", 0x0F, 64},
    {"prc_740", 0x10, 65},
    {"prc_741", 0x11, 66},
    {"prc_742", 0x12, 67},
    {"prc_743", 0x13, 68},
    {"prc_744", 0x14, 69},
    {"S3_002_prc_002", 0x2A, 88},
    {"S3_002_prc_003", 0x2B, 92},
    {"prc_651", 0x2D, -1},
    {"pause_menu_003", 0x2E, -1},
    {"S3_002_prc_000", 0x2C, -1},
    {"prc_654", 0x2F, -1},
    {"S2_003_qsel_000", 0x32, -1},
    {"versus_msg_017", 0x31, -1},
    {"pause_menu_005", 0x30, -1},
    {"pause_menu_006", 0x33, -1},
};

static const ValueEntry kValues_05[] = {
    {0, "prc_658"},
    {1, "prc_659"},
    {2, "prc_660"},
    {3, "prc_661"},
    {4, "prc_662"},
    {5, "prc_663"},
    {6, "prc_664"},
    {9, "prc_665"},
    {10, "prc_666"},
    {7, "prc_65"},
    {8, "prc_669"},
    {11, "prc_670"},
    {12, "prc_671"},
    {13, "prc_672"},
};
static const ValueEntry kValues_06[] = {
    {1, "prc_658"},
    {3, "prc_659"},
    {2, "prc_660"},
    {4, "prc_661"},
    {6, "prc_662"},
    {5, "prc_663"},
    {7, "prc_664"},
    {12, "prc_665"},
    {16, "prc_666"},
    {9, "prc_65"},
    {8, "prc_670"},
    {13, "prc_673"},
    {14, "prc_674"},
    {10, "prc_675"},
    {11, "prc_676"},
    {15, "prc_677"},
    {0, "prc_679"},
};
static const ValueEntry kValues_07[] = {
    {2, "prc_692"},
    {1, "prc_693"},
    {3, "prc_694"},
    {4, "prc_695"},
    {5, "prc_696"},
};
static const ValueEntry kValues_08[] = {
    {0, "prc_699"},
    {3, "prc_700"},
    {2, "prc_701"},
    {1, "prc_702"},
    {5, "prc_703"},
    {6, "prc_704"},
    {7, "prc_705"},
    {8, "prc_707"},
    {9, "prc_696"},
    {10, "prc_679"},
};
static const ValueEntry kValues_0A[] = {
    {0, "prc_728"},
    {1, "prc_729"},
    {2, "prc_730"},
    {3, "prc_731"},
};
static const ValueEntry kValues_0B[] = {
    {0, "prc_728"},
    {1, "prc_729"},
    {2, "prc_730"},
    {3, "prc_731"},
};
static const ValueEntry kValues_0C[] = {
    {0, "prc_732"},
    {1, "prc_733"},
    {2, "prc_734"},
};
static const ValueEntry kValues_0D[] = {
    {0, "prc_732"},
    {1, "prc_733"},
    {2, "prc_734"},
};
static const ValueEntry kValues_0E[] = {
    {1, "prc_735"},
    {0, "prc_736"},
};
static const ValueEntry kValues_0F[] = {
    {1, "prc_747"},
    {0, "prc_748"},
};
static const ValueEntry kValues_10[] = {
    {1, "prc_747"},
    {0, "prc_748"},
};
static const ValueEntry kValues_11[] = {
    {1, "prc_747"},
    {0, "prc_748"},
};
static const ValueEntry kValues_12[] = {
    {1, "prc_747"},
    {0, "prc_748"},
};
static const ValueEntry kValues_13[] = {
    {1, "prc_747"},
    {0, "prc_748"},
};
static const ValueEntry kValues_14[] = {
    {1, "prc_747"},
    {0, "prc_748"},
};
static const ValueEntry kValues_15[] = {
    {1, "prc_767"},
    {2, "prc_768"},
    {3, "prc_769"},
    {0, "prc_679"},
};
static const ValueEntry kValues_16[] = {
    {1, "prc_767"},
    {2, "prc_768"},
    {3, "prc_769"},
    {0, "prc_679"},
};
static const ValueEntry kValues_17[] = {
    {1, "prc_770"},
    {0, "prc_679"},
};
static const ValueEntry kValues_18[] = {
    {1, "prc_770"},
    {0, "prc_679"},
};
static const ValueEntry kValues_19[] = {
    {1, "prc_774"},
    {0, "prc_679"},
};
static const ValueEntry kValues_1A[] = {
    {1, "prc_774"},
    {0, "prc_679"},
};
static const ValueEntry kValues_1C[] = {
    {1, "prc_772"},
    {0, "prc_679"},
};
static const ValueEntry kValues_1D[] = {
    {1, "prc_772"},
    {0, "prc_679"},
};
static const ValueEntry kValues_1E[] = {
    {1, "prc_772"},
    {0, "prc_679"},
};
static const ValueEntry kValues_1F[] = {
    {1, "prc_772"},
    {0, "prc_679"},
};
static const ValueEntry kValues_25[] = {
    {1, "prc_688"},
    {0, "prc_689"},
    {2, "prc_690"},
    {3, "prc_691"},
};
static const ValueEntry kValues_26[] = {
    {0, "prc_682"},
    {1, "prc_683"},
    {2, "prc_684"},
    {3, "prc_685"},
    {4, "prc_686"},
};
static const ValueEntry kValues_27[] = {
    {1, "prc_772"},
    {0, "prc_679"},
};
static const ValueEntry kValues_28[] = {
    {1, "prc_772"},
    {0, "prc_679"},
};
static const ValueEntry kValues_2A[] = {
    {2, "S3_002_prc_005"},
    {1, "S3_002_prc_006"},
    {0, "prc_748"},
};
static const ValueEntry kValues_2B[] = {
    {2, "S3_002_prc_005"},
    {1, "S3_002_prc_006"},
    {0, "prc_748"},
};

static const MenuRow* Page(int page,size_t* count) {
    if (!count) return nullptr;
    switch(page) {
    case 0: *count=sizeof(kPage0)/sizeof(kPage0[0]); return kPage0;
    case 1: *count=sizeof(kPage1)/sizeof(kPage1[0]); return kPage1;
    case 2: *count=sizeof(kPage2)/sizeof(kPage2[0]); return kPage2;
    default: *count=0; return nullptr;
    }
}

static const ValueEntry* Values(uint8_t type,size_t* count) {
    if (!count) return nullptr;
    switch(type) {
    case 0x05: *count = sizeof(kValues_05)/sizeof(kValues_05[0]); return kValues_05;
    case 0x06: *count = sizeof(kValues_06)/sizeof(kValues_06[0]); return kValues_06;
    case 0x07: *count = sizeof(kValues_07)/sizeof(kValues_07[0]); return kValues_07;
    case 0x08: *count = sizeof(kValues_08)/sizeof(kValues_08[0]); return kValues_08;
    case 0x0A: *count = sizeof(kValues_0A)/sizeof(kValues_0A[0]); return kValues_0A;
    case 0x0B: *count = sizeof(kValues_0B)/sizeof(kValues_0B[0]); return kValues_0B;
    case 0x0C: *count = sizeof(kValues_0C)/sizeof(kValues_0C[0]); return kValues_0C;
    case 0x0D: *count = sizeof(kValues_0D)/sizeof(kValues_0D[0]); return kValues_0D;
    case 0x0E: *count = sizeof(kValues_0E)/sizeof(kValues_0E[0]); return kValues_0E;
    case 0x0F: *count = sizeof(kValues_0F)/sizeof(kValues_0F[0]); return kValues_0F;
    case 0x10: *count = sizeof(kValues_10)/sizeof(kValues_10[0]); return kValues_10;
    case 0x11: *count = sizeof(kValues_11)/sizeof(kValues_11[0]); return kValues_11;
    case 0x12: *count = sizeof(kValues_12)/sizeof(kValues_12[0]); return kValues_12;
    case 0x13: *count = sizeof(kValues_13)/sizeof(kValues_13[0]); return kValues_13;
    case 0x14: *count = sizeof(kValues_14)/sizeof(kValues_14[0]); return kValues_14;
    case 0x15: *count = sizeof(kValues_15)/sizeof(kValues_15[0]); return kValues_15;
    case 0x16: *count = sizeof(kValues_16)/sizeof(kValues_16[0]); return kValues_16;
    case 0x17: *count = sizeof(kValues_17)/sizeof(kValues_17[0]); return kValues_17;
    case 0x18: *count = sizeof(kValues_18)/sizeof(kValues_18[0]); return kValues_18;
    case 0x19: *count = sizeof(kValues_19)/sizeof(kValues_19[0]); return kValues_19;
    case 0x1A: *count = sizeof(kValues_1A)/sizeof(kValues_1A[0]); return kValues_1A;
    case 0x1C: *count = sizeof(kValues_1C)/sizeof(kValues_1C[0]); return kValues_1C;
    case 0x1D: *count = sizeof(kValues_1D)/sizeof(kValues_1D[0]); return kValues_1D;
    case 0x1E: *count = sizeof(kValues_1E)/sizeof(kValues_1E[0]); return kValues_1E;
    case 0x1F: *count = sizeof(kValues_1F)/sizeof(kValues_1F[0]); return kValues_1F;
    case 0x25: *count = sizeof(kValues_25)/sizeof(kValues_25[0]); return kValues_25;
    case 0x26: *count = sizeof(kValues_26)/sizeof(kValues_26[0]); return kValues_26;
    case 0x27: *count = sizeof(kValues_27)/sizeof(kValues_27[0]); return kValues_27;
    case 0x28: *count = sizeof(kValues_28)/sizeof(kValues_28[0]); return kValues_28;
    case 0x2A: *count = sizeof(kValues_2A)/sizeof(kValues_2A[0]); return kValues_2A;
    case 0x2B: *count = sizeof(kValues_2B)/sizeof(kValues_2B[0]); return kValues_2B;
    default: *count=0; return nullptr;
    }
}

static int PageFromRowCount(int count) {
    if (count==13) return 0;
    if (count==14) return 1;
    if (count==16) return 2;
    return -1;
}

using CursorFn=void(__fastcall*)(void*,int,int);
using GetSettingsFn=void*(__fastcall*)(void*);
static CursorFn gMainOriginal=nullptr, gSubOriginal=nullptr;
static Patch::Hook gMainHook,gSubHook;

static int gPage=-1;
static int gRow=-1;
static int gLastMainPage=-1,gLastMainRow=-1;
static std::wstring gLastMainSpeech;
static int gLastSub=-999;
static std::wstring gLastSubSpeech;
static ScreenOwnerCache::OwnerToken gMainOwnerCache;
static ScreenOwnerCache::OwnerToken gSubOwnerCache;

// V65 SAFE: clear only accessibility speech state for Practice.
// This is called when a new Practice setup flow begins so the first row/value
// is announced again even if it matches the previous Practice session.
static void ResetSpeechCache() {
    gPage=-1;
    gRow=-1;
    gLastMainPage=-1;
    gLastMainRow=-1;
    gLastMainSpeech.clear();
    gLastSub=-999;
    gLastSubSpeech.clear();
    gMainOwnerCache.Reset();
    gSubOwnerCache.Reset();
}

static void* Settings(void* practiceObject) {
    if (!practiceObject) return nullptr;
    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    auto fn=reinterpret_cast<GetSettingsFn>(base+RVA_GET_SETTINGS);
    return fn(practiceObject);
}

static int ReadValue(void* settings,const MenuRow& row) {
    if (!settings || row.fieldOffset<0) return 0;
    BYTE* p=(BYTE*)settings+row.fieldOffset;
    // These six exact Practice fields are byte-sized in the native state.
    if (row.type>=0x0F && row.type<=0x14)
        return (int)(*reinterpret_cast<uint8_t*>(p));
    return *reinterpret_cast<int*>(p);
}

static const char* KeyForValue(uint8_t type,int value) {
    size_t count=0;
    const ValueEntry* vals=Values(type,&count);
    if (!vals) return nullptr;
    for (size_t i=0;i<count;i++)
        if (vals[i].value==value) return vals[i].key;
    return nullptr;
}

template<class T>
static bool SafeReadNative(uintptr_t address,T& value) {
    if (!address) return false;
    SIZE_T got=0;
    return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<LPCVOID>(address),
                             &value,sizeof(T),&got)!=FALSE && got==sizeof(T);
}

static bool SafeReadNativeString(uintptr_t address,std::string& out) {
    out.clear();
    if (!address) return false;
    constexpr size_t kMax=512;
    for (size_t i=0;i<kMax;++i) {
        char ch=0;
        if (!SafeReadNative(address+i,ch)) { out.clear(); return false; }
        if (ch=='\0') return !out.empty();
        out.push_back(ch);
    }
    out.clear();
    return false;
}

static bool Dynamic09Bounds(uintptr_t& begin,uintptr_t& end,size_t& count) {
    begin=end=0; count=0;
    const uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    if (!base ||
        !SafeReadNative(base+RVA_DYNAMIC09_BEGIN,begin) ||
        !SafeReadNative(base+RVA_DYNAMIC09_END,end) ||
        !begin || !end || end<begin)
        return false;

    const uintptr_t bytes=end-begin;
    if ((bytes%DYNAMIC09_STRIDE)!=0) return false;
    count=(size_t)(bytes/DYNAMIC09_STRIDE);
    // Native list is small; reject absurd/corrupt ranges before iterating.
    return count>0 && count<=512;
}

static std::wstring Dynamic09TextByOrdinal(int ordinal,int* outId=nullptr) {
    if (outId) *outId=0;
    if (ordinal<0) return L"";

    uintptr_t begin=0,end=0; size_t count=0;
    if (!Dynamic09Bounds(begin,end,count) || (size_t)ordinal>=count) return L"";

    const uintptr_t entry=begin+(size_t)ordinal*DYNAMIC09_STRIDE;
    int id=0; uintptr_t textPtr=0;
    if (!SafeReadNative(entry+DYNAMIC09_ID_OFFSET,id) ||
        !SafeReadNative(entry+DYNAMIC09_TEXT_OFFSET,textPtr) || !textPtr)
        return L"";

    std::string raw;
    if (!SafeReadNativeString(textPtr,raw)) return L"";
    if (outId) *outId=id;

    std::wstring value=T7Loc::Resolve(raw.c_str());
    if (value.empty()) value=T7Loc::ToWide(raw.c_str());
    return value;
}

static std::wstring Dynamic09TextById(int wantedId) {
    uintptr_t begin=0,end=0; size_t count=0;
    if (!Dynamic09Bounds(begin,end,count)) return L"";
    for (size_t i=0;i<count;++i) {
        const uintptr_t entry=begin+i*DYNAMIC09_STRIDE;
        int id=0;
        if (!SafeReadNative(entry+DYNAMIC09_ID_OFFSET,id)) return L"";
        if (id!=wantedId) continue;
        return Dynamic09TextByOrdinal((int)i,nullptr);
    }
    return L"";
}

static std::wstring DescribeMain(void* self,int page,int rowIndex) {
    size_t count=0;
    const MenuRow* rows=Page(page,&count);
    if (!rows || rowIndex<0 || (size_t)rowIndex>=count) return L"";
    const MenuRow& row=rows[rowIndex];

    std::wstring label=T7Loc::Resolve(row.key);
    if (label.empty()) label=T7Loc::ToWide(row.key);

    if (row.fieldOffset<0) return label;

    void* settings=Settings(self);
    if (!settings) return label;
    int raw=ReadValue(settings,row);
    const char* valueKey=KeyForValue(row.type,raw);

    std::wstring value;
    if (valueKey) value=T7Loc::Resolve(valueKey);
    if (value.empty() && valueKey) value=T7Loc::ToWide(valueKey);

    // V2.79 VERIFIED: type 0x09 is not a static enum. The game searches the
    // native dynamic 0x20-byte vector for settings+0x1C and renders entry+0x08.
    // Use that exact text. Keep the old numeric fallback only if the vector is
    // temporarily unavailable during screen construction.
    if (value.empty() && row.type==0x09) {
        value=Dynamic09TextById(raw);
        if (value.empty()) {
            wchar_t b[32];
            std::swprintf(b,32,L"%d",raw);
            value=b;
        }
    }

    if (!value.empty()) {
        if (!label.empty()) return label+L", "+value;
        return value;
    }
    return label;
}

static std::wstring DescribeSub(int page,int rowIndex,int selectedOrdinal) {
    size_t rowCount=0;
    const MenuRow* rows=Page(page,&rowCount);
    if (!rows || rowIndex<0 || (size_t)rowIndex>=rowCount) return L"";
    const MenuRow& row=rows[rowIndex];

    std::wstring label=T7Loc::Resolve(row.key);
    if (label.empty()) label=T7Loc::ToWide(row.key);

    // V2.79 VERIFIED: the 0x09 submenu uses the same native dynamic vector.
    // Native 0x140538339 converts settings+0x1C to an ordinal and passes that
    // ordinal/count to the submenu logic, so selectedOrdinal maps directly to
    // the vector entry whose displayed text lives at +0x08.
    if (row.type==0x09) {
        std::wstring value=Dynamic09TextByOrdinal(selectedOrdinal,nullptr);
        if (!label.empty() && !value.empty()) return label+L", "+value;
        return !value.empty()?value:label;
    }

    size_t valueCount=0;
    const ValueEntry* vals=Values(row.type,&valueCount);
    if (!vals || selectedOrdinal<0 || (size_t)selectedOrdinal>=valueCount)
        return L"";

    std::wstring value=T7Loc::Resolve(vals[selectedOrdinal].key);
    if (value.empty()) value=T7Loc::ToWide(vals[selectedOrdinal].key);

    if (!label.empty() && !value.empty()) return label+L", "+value;
    return !value.empty()?value:label;
}

static void __fastcall MainDetour(void* self,int selectedRow,int rowCount) {
    gMainOriginal(self,selectedRow,rowCount);
    if (!self) return;

    // V2.76 SAFE: a new Practice menu object re-arms the first row/value even
    // if it opens on exactly the same page, row and value as the old object.
    if (gMainOwnerCache.Changed((uintptr_t)self)) {
        gPage=-1;
        gRow=-1;
        gLastMainPage=-1;
        gLastMainRow=-1;
        gLastMainSpeech.clear();
        gLastSub=-999;
        gLastSubSpeech.clear();
        gSubOwnerCache.Reset();
    }

    int page=PageFromRowCount(rowCount);
    if (page<0) return;
    gPage=page;
    gRow=selectedRow;

    // V62 SAFE: do not suppress the callback merely because the cursor is
    // still on the same row. Practice allows values to change with left/right
    // while the selected row remains unchanged. Rebuild the spoken description
    // and suppress only an actually identical message. This needs no new hook
    // and reads only the same already-recovered Practice settings fields.
    std::wstring msg=DescribeMain(self,page,selectedRow);
    NavigationContext::Append(msg,selectedRow,rowCount);
    const bool rowChanged=(page!=gLastMainPage || selectedRow!=gLastMainRow);
    gLastMainPage=page; gLastMainRow=selectedRow;

    // V64 SAFE: whenever the native main Practice cursor callback is active,
    // consider any value submenu closed/left.  This makes reopening the same
    // submenu at the same selected value speak its first item again instead of
    // being suppressed by the previous gLastSub index.
    gLastSub=-999;

    if (msg.empty() || (!rowChanged && msg==gLastMainSpeech)) return;
    gLastMainSpeech=msg;
    T7Speech::Say(msg.c_str());
}

static void __fastcall SubDetour(void* self,int selectedIndex,int itemCount) {
    gSubOriginal(self,selectedIndex,itemCount);
    if (!self || gPage<0 || gRow<0) return;

    // V2.76 SAFE: reopening a newly-created value submenu at the same ordinal
    // must speak the first value again. No game state is modified.
    if (gSubOwnerCache.Changed((uintptr_t)self)) {
        gLastSub=-999;
        gLastSubSpeech.clear();
    }
    std::wstring msg=DescribeSub(gPage,gRow,selectedIndex);
    NavigationContext::Append(msg,selectedIndex,itemCount);
    if (msg.empty()) return;

    // V64 SAFE: compare both index and complete spoken text.  This keeps
    // duplicate filtering while allowing a changed localized/value string
    // at the same ordinal to be announced.
    if (selectedIndex==gLastSub && msg==gLastSubSpeech) return;
    gLastSub=selectedIndex;
    gLastSubSpeech=msg;
    T7Speech::Say(msg.c_str());
}

static bool Install() {
    static const BYTE expectedMain[16]={0x48, 0x89, 0x5C, 0x24, 0x20, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x50};
    if (!Patch::Install(
        gMainHook,RVA_MAIN_CURSOR,(void*)&MainDetour,
        expectedMain,16))
        return false;
    gMainOriginal=reinterpret_cast<CursorFn>(gMainHook.trampoline);

    // First 17 bytes contain one RIP-relative MOV:
    //   48 8B 05 BF DE F7 02
    // beginning at offset 10, disp32 at 13, instruction ends at 17.
    // Patch::Install relocates that displacement in a near trampoline.
    static const BYTE expectedSub[17]={0x40, 0x55, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x58, 0x48, 0x8B, 0x05, 0xBF, 0xDE, 0xF7, 0x02};
    if (!Patch::Install(
        gSubHook,RVA_SUB_CURSOR,(void*)&SubDetour,
        expectedSub,17,true,13,17)) {
        Patch::Uninstall(gMainHook);
        gMainOriginal=nullptr;
        return false;
    }
    gSubOriginal=reinterpret_cast<CursorFn>(gSubHook.trampoline);
    return true;
}
}


// ============================================================
// V75 SAFE — native screen-entry cache resets
// ============================================================
namespace OnlineRootMenu { void ResetSpeechCache(); }
namespace OnlineSubMenu { void ResetSpeechCache(); }
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// V245 SAFE: Player Match Search/Room option-name families
// ============================================================
#include "PlayerMatchSearchOptions.h"

// ============================================================
// V248 VERY HUGE — current-package-only exact native content batch
// Evidence: only the current TekkenGame-Win64-Shipping.exe and current source.
// No new hook. Reuses shared renderer 0x1404570E0 and setter 0x140458250.
// Glow, visual-state and live network telemetry fields are excluded.
// ============================================================
namespace V248VeryHugeCurrentOnlyAccessibility {

struct Field {
    uintptr_t caller;
    const char* path;
};

static const Field kRendererFields[]={
    {0x0030A128,"$DT_TkpItem_L"},
    {0x0030A192,"$DT_TkpItem_R"},
    {0x0045A4B7,"$stage1"},
    {0x0045A4DA,"$stage2"},
    {0x00463509,"$TextP2"},
    {0x0046E00B,"$mode_name"},
    {0x00477B6D,"$Player1"},
    {0x00477B94,"$Message1"},
    {0x00477BE5,"$Player2"},
    {0x00477C0C,"$Message2"},
    {0x0047F4B1,"$Player1"},
    {0x0047F4D8,"$Message1"},
    {0x0047F529,"$Player2"},
    {0x0047F550,"$Message2"},
    {0x0048B9B1,"$chara_name"},
    {0x0048BA43,"$str_1p"},
    {0x004D5F3C,"$title_R"},
    {0x00516442,"$chara_name"},
    {0x005164D1,"$str_1p"},
    {0x0051B01B,"$title1"},
    {0x0051B042,"$title2"},
    {0x0052C9CE,"$c0"},
    {0x0052C9F5,"$c1"},
    {0x0052CA1C,"$c2"},
    {0x0052CA43,"$c3"},
    {0x0052CA6A,"$c4"},
    {0x0052CA91,"$c5"},
    {0x0052CCB7,"$t1"},
    {0x0052CD03,"$t2"},
    {0x0054035A,"$big_win_title"},
    {0x005403AF,"$big_win_button"},
    {0x00540DC7,"$small_win_title"},
    {0x00540E05,"$small_win_button"},
    {0x00541041,"$sp_sho"},
    {0x005410BA,"$big_win_title"},
    {0x00541147,"$big_win_button"},
    {0x005414A7,"$big_win_title"},
    {0x00541507,"$big_win_button"},
    {0x00541847,"$big_win_title"},
    {0x005418D2,"$big_win_button"},
    {0x00542346,"$big_win_title"},
    {0x005423DF,"$big_win_button"},
    {0x00542AB9,"$big_win_title"},
    {0x00542ADD,"$big_win_message2_s"},
    {0x00542B04,"$big_win_button"},
    {0x00542C84,"$big_win_message2_s"},

    // V249 VERY HUGE residual — exact current-package renderer callsites.
    // Dynamic families are matched by the native formatted path only.
    {0x0046B966,"$t1"},
    {0x0046BA00,"$t2"},
    {0x0046BDF5,"$t2"},
    {0x0046C255,"$t2"},
    {0x00472E1F,"$chara_name_%02d"},
    {0x00472F4C,"$slot_%02d"},
    {0x00472F99,"$empty%02d"},
    {0x0048F15D,"$help%d"},
    {0x004F5CA5,"$PlayerNum"},
    {0x0052CEEE,"$v4"},
    {0x00539E7B,"$menu%d"},
    {0x0053B725,"$navi%d"},

    // V250 VERY HUGE: remaining exact clear/result dynamic families.
    {0x004A59F1,"$clear_ce_p_cr_%d"},
    {0x004A5B04,"$clear_ce_p_c_c_%d"},
    {0x004A5CCB,"$clear_ce_p_cr_%d"},
    {0x004A5EFE,"$clear_ce_p_c_c_%d"},
    {0x004A60A5,"$clear_ce_p_cr_%d"},

    // V253 VERY HUGE — exact families recovered from the CURRENT EXE.
    // Existing shared renderer only; no new hook.
    {0x0049A0CD,"$Player%d_Type"},
    {0x0049A47D,"$Player%d_OperationType14"},
    {0x00507225,"$ShogoText_%02d"},
    {0x004CC5A5,"$bgm%d"},
    {0x004CC8F9,"$mylist%d_%d"},
};

static const Field kSetterFields[]={
    {0x0030A157,"$DT_TkpValue_L"},
    {0x0030A1C1,"$DT_TkpValue_R"},
    {0x004634CD,"$TextP2"},
    {0x004634E2,"$TextP1"},
    {0x00463532,"$Text"},
    {0x0047229C,"$money"},
    {0x004754B3,"$item_count"},
    {0x00489450,"$input"},
    {0x004B382E,"$item_total_num"},
    {0x004D5F7C,"$title_R"},
    {0x005401B3,"$big_win_message1_s"},
    {0x00540320,"$sp_sho"},
    {0x00540388,"$big_win_message2_s"},
    {0x00540564,"$big_win_message2_s"},
    {0x005406EE,"$big_win_message1_s"},
    {0x0054089C,"$sp_sho"},
    {0x00540ACD,"$big_win_message2_s"},
    {0x00540C98,"$big_win_message1_s"},
    {0x00540D43,"$small_win_message2_s"},
    {0x00540D66,"$small_win_message2_s"},
    {0x00540D94,"$small_win_message3_s"},
    {0x00540FFB,"$big_win_message1_s"},
    {0x00541074,"$sp_sho"},
    {0x00541120,"$big_win_message2_s"},
    {0x00541332,"$big_win_message2_s"},
    {0x0054140B,"$big_win_message2_s"},
    {0x0054146D,"$sp_sho"},
    {0x005414E0,"$big_win_message1_s"},
    {0x005416CF,"$big_win_message1_s"},
    {0x005417AC,"$big_win_message1_s"},
    {0x0054180D,"$sp_sho"},
    {0x005418AB,"$big_win_message1_s"},
    {0x00541ACA,"$big_win_message1_s"},
    {0x00541BAA,"$big_win_message1_s"},
    {0x00541C71,"$sp_sho"},
    {0x00541F73,"$big_win_message2_s"},
    {0x0054214E,"$small_win_message3_s"},
    {0x0054217A,"$small_win_message2_s"},
    {0x0054230C,"$sp_sho"},
    {0x005423B8,"$big_win_message2_s"},
    {0x0054259E,"$big_win_message1_s"},
    {0x00542823,"$small_win_message3_s"},
    {0x0054284F,"$small_win_message2_s"},
    {0x005429F0,"$big_win_message1_s"},
    {0x00542A7F,"$sp_sho"},

    // V249 VERY HUGE residual — exact current-package setter callsites.
    {0x0046C39A,"$c%d"},
    {0x0048E9D9,"$title%d"},
    {0x0048EAAC,"$cmd%d"},
    {0x00518587,"$title%d"},
    {0x0051872C,"$cmd%d"},
    {0x005187FF,"$num%d"},
    {0x0053341E,"$Time"},
    {0x00544E2A,"$big_win_button_help"},
    {0x00544E8A,"$big_win_page"},

    // V250 VERY HUGE: remaining exact profile player-name dynamic writer.
    {0x004DB589,"$playerName_%02d"},

    // V253 VERY HUGE — exact CURRENT-EXE setter families.
    // Existing shared setter only; no new hook.
    {0x0050F802,"$Victory%d"},
    {0x0050F968,"$Shogo%d"},
    {0x00506BB7,"$ShogoPrice_%02d"},
};

static std::wstring gRendererLast[sizeof(kRendererFields)/sizeof(kRendererFields[0])];
static std::wstring gSetterLast[sizeof(kSetterFields)/sizeof(kSetterFields[0])];
static std::wstring gLastGlobalSpeech;
static BatchOwnerReentry::Table gOwnerTable;
void ResetSpeechCache();
static void BindOwner(void* owner){
    if(gOwnerTable.Changed(0,(uintptr_t)owner)) ResetSpeechCache();
}


static std::wstring NativeText(const char* text) {
    if (!text || !*text) return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty()) value=T7Loc::ToWide(text);
    return value;
}

static bool MatchNativePath(const char* actual,const char* pattern) {
    if (!actual || !pattern) return false;

    // V253: exact native pattern matcher supporting one or more decimal
    // placeholders (%d, %02d, %1d). This is required by current-EXE paths
    // such as $mylist%d_%d and remains backward-compatible with V249/V250.
    const char* a=actual;
    const char* p=pattern;

    while (*p) {
        if (*p!='%') {
            if (*a!=*p) return false;
            ++a; ++p;
            continue;
        }

        int token=0;
        if (strncmp(p,"%02d",4)==0) token=4;
        else if (strncmp(p,"%1d",3)==0) token=3;
        else if (strncmp(p,"%d",2)==0) token=2;
        else return false;

        if (*a<'0' || *a>'9') return false;
        while (*a>='0' && *a<='9') ++a;
        p+=token;
    }

    return *a=='\0';
}

static bool IsDescriptivePath(const char* path) {
    if (!path) return false;

    // V250.1 content-only policy: explanatory/help/message prose is silent
    // everywhere in this current-package generic batch. Keep actual option
    // names, values, character/player names, commands and navigation content.
    if (strcmp(path,"$Text")==0 ||
        strcmp(path,"$TextP1")==0 ||
        strcmp(path,"$TextP2")==0 ||
        strcmp(path,"$Message1")==0 ||
        strcmp(path,"$Message2")==0 ||
        strcmp(path,"$big_win_message1_s")==0 ||
        strcmp(path,"$big_win_message2_s")==0 ||
        strcmp(path,"$small_win_message2_s")==0 ||
        strcmp(path,"$small_win_message3_s")==0 ||
        strcmp(path,"$big_win_button_help")==0)
        return true;

    // Native indexed help prose.
    if (strncmp(path,"$help",5)==0)
        return true;

    return false;
}

static bool HandleFields(const Field* fields,size_t count,std::wstring* last,
                         uintptr_t callerRva,const char* path,const char* text,void* owner) {
    if (!path) return false;
    for (size_t i=0;i<count;++i) {
        if (callerRva!=fields[i].caller || !MatchNativePath(path,fields[i].path))
            continue;

        BindOwner(owner);

        // Consume the exact native route but do not send descriptive prose
        // to NVDA. This prevents fallback handlers from speaking it later.
        if (IsDescriptivePath(path))
            return true;

        std::wstring speech=NativeText(text);
        if (speech.empty()) return true;
        if (last[i]==speech || gLastGlobalSpeech==speech) {
            last[i]=speech;
            return true;
        }
        last[i]=speech;
        gLastGlobalSpeech=speech;
        T7Speech::Say(speech.c_str());
        return true;
    }
    return false;
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    return HandleFields(kRendererFields,
        sizeof(kRendererFields)/sizeof(kRendererFields[0]),
        gRendererLast,callerRva,path,text,owner);
}
bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    return HandleFields(kSetterFields,
        sizeof(kSetterFields)/sizeof(kSetterFields[0]),
        gSetterLast,callerRva,path,text,owner);
}
void ResetSpeechCache() {
    for (auto& v:gRendererLast) v.clear();
    for (auto& v:gSetterLast) v.clear();
    gLastGlobalSpeech.clear();
}
}

// V244 SAFE VERY HUGE: customization + input text + native c/v blocks
// ============================================================
namespace V248VeryHugeCurrentOnlyAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner);
bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner);
void ResetSpeechCache();
}
namespace CustomizationInputHugeAccessibility {

struct Field {
    uintptr_t caller;
    const char* path;
    int group;
    int slot;
    int size;
};

static const Field kRendererFields[]={
    // Customization native content.
    {0x0047234F,"$parts_name",0,0,2},
    {0x00472372,"$parts_name2",0,1,2},

    {0x0047460A,"$item_name",1,0,2},
    {0x00474650,"$item_name",1,0,2},
    {0x00474674,"$item_name2",1,1,2},

    {0x00474AE8,"$item_name",2,0,2},
    {0x00474B0E,"$item_name2",2,1,2},
    {0x00474B39,"$item_name",2,0,2},
    {0x00474C98,"$waza_command",3,0,2},
    {0x00474CBB,"$waza_command2",3,1,2},

    // Complete native c0..c8 block.
    {0x004B9819,"$c0",4,0,9},
    {0x004B9840,"$c1",4,1,9},
    {0x004B9867,"$c2",4,2,9},
    {0x004B988E,"$c3",4,3,9},
    {0x004B98B5,"$c4",4,4,9},
    {0x004B98DC,"$c5",4,5,9},
    {0x004B9903,"$c6",4,6,9},
    {0x004B992A,"$c7",4,7,9},
    {0x004B9951,"$c8",4,8,9},

    // Native title/value block; glow fields intentionally omitted.
    {0x004B9B27,"$t1",5,0,2},
    {0x004B9B73,"$t2",5,1,2},
    {0x004B9DB9,"$v1",6,0,5},
    {0x004B9E3E,"$v3",6,2,5},
    {0x004B9EBA,"$v4",6,3,5},
    {0x004B9F1C,"$v7",6,4,5}
};

static const Field kSetterFields[]={
    // Customization write variants.
    {0x00473098,"$posessions",7,0,1},
    {0x004744CF,"$waza_command",8,0,2},
    {0x004745AC,"$waza_command2",8,1,2},
    {0x0047463B,"$item_name2",9,1,2},
    {0x0047476F,"$item_name",9,0,2},
    {0x00474845,"$item_name2",9,1,2},
    {0x0047498D,"$waza_command",10,0,2},
    {0x00474A66,"$waza_command2",10,1,2},
    {0x00474B68,"$item_name2",11,1,2},
    {0x00474BC2,"$item_name",11,0,2},
    {0x00474BEF,"$item_name2",11,1,2},
    {0x00474D88,"$item_name",12,0,2},
    {0x00474E60,"$item_name2",12,1,2},

    // Native input text/confirmation alternate write routes.
    {0x004A0EFC,"$InputText",13,0,2},
    {0x004A1043,"$InputText",13,0,2},
    {0x004A121E,"$InputText",13,0,2},
    {0x004A1407,"$InputText",13,0,2},
    {0x004A15AF,"$InputText",13,0,2},
    {0x004A162E,"$ConfirmInputText",13,1,2},
    {0x004A16AC,"$InputText",13,0,2},
    {0x004A172B,"$ConfirmInputText",13,1,2},
    {0x004A17B0,"$InputText",13,0,2},
    {0x004A182F,"$ConfirmInputText",13,1,2},
    {0x004A18B4,"$InputText",13,0,2},
    {0x004A1933,"$ConfirmInputText",13,1,2},

    // Network values.
    {0x004BFA79,"$RTT_R",14,0,2},
    {0x004BFACD,"$Delay_R",14,1,2},

    // Native value block setters.
    {0x004B9E00,"$v2",6,1,5},
    {0x004B9E7D,"$v3",6,2,5}
};

static std::wstring gValues[15][9];
static std::wstring gLastSpeech[15];
static BatchOwnerReentry::Table gOwnerTable;
void ResetSpeechCache();
static void BindOwner(void* owner){
    if(gOwnerTable.Changed(0,(uintptr_t)owner)) ResetSpeechCache();
}


static std::wstring NativeText(const char* text) {
    if (!text || !*text) return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty()) value=T7Loc::ToWide(text);
    return value;
}

static bool HandleMap(const Field* fields,size_t count,
                      uintptr_t callerRva,const char* path,const char* text,void* owner) {
    if (!path) return false;

    for (size_t i=0;i<count;++i) {
        const Field& f=fields[i];
        if (callerRva!=f.caller || strcmp(path,f.path)!=0)
            continue;

        BindOwner(owner);
        gValues[f.group][f.slot]=NativeText(text);

        // V247.5: RTT/Delay are live network telemetry fields. During an
        // online fight Tekken refreshes them continuously; speaking each
        // changed value creates an endless ping announcement loop.
        // Keep the native values cached/consumed but never auto-speak this
        // telemetry pair during gameplay.
        if (f.group==14)
            return true;

        // For paired/grouped fields, announce on the native final slot.
        if (f.slot==f.size-1 || f.size==1) {
            std::wstring speech;
            for (int n=0;n<f.size;++n) {
                if (gValues[f.group][n].empty()) continue;
                if (!speech.empty()) speech+=L", ";
                speech+=gValues[f.group][n];
            }
            if (!speech.empty() && speech!=gLastSpeech[f.group]) {
                gLastSpeech[f.group]=speech;
                T7Speech::Say(speech.c_str());
            }
        }
        return true;
    }
    return false;
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    return HandleMap(kRendererFields,
        sizeof(kRendererFields)/sizeof(kRendererFields[0]),
        callerRva,path,text,owner);
}

bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    return HandleMap(kSetterFields,
        sizeof(kSetterFields)/sizeof(kSetterFields[0]),
        callerRva,path,text,owner);
}

void ResetSpeechCache() {
    for (int g=0;g<15;++g) {
        gLastSpeech[g].clear();
        for (int i=0;i<9;++i)
            gValues[g][i].clear();
    }
}

}

// ============================================================
// V244 SAFE VERY HUGE: 54 exact customization/input/network/c-v routes.
// Existing shared renderer/setter only; no new hook.
// ============================================================
// V243 SAFE VERY HUGE: complete P1/P2 native command/text block + viewer help
// ============================================================
namespace ControllerAndViewerHelpHugeAccessibility {

struct PlayerField {
    uintptr_t caller;
    const char* path;
    int player;
    int slot;
};

static const PlayerField kPlayerFields[]={
    // P1 — native number/warning/button, 13 commands, 2 operations, 4 texts, check.
    {0x00498A0D,"$Player1_Num",0,0},
    {0x00498A6B,"$Player1_Warning",0,1},
    {0x00498A9A,"$Player1_Button",0,2},
    {0x00498B85,"$Player1_Command0",0,3},
    {0x00498BB4,"$Player1_Command1",0,4},
    {0x00498BE3,"$Player1_Command2",0,5},
    {0x00498C12,"$Player1_Command3",0,6},
    {0x00498C41,"$Player1_Command4",0,7},
    {0x00498C70,"$Player1_Command5",0,8},
    {0x00498C9F,"$Player1_Command6",0,9},
    {0x00498CCE,"$Player1_Command7",0,10},
    {0x00498CFD,"$Player1_Command8",0,11},
    {0x00498D2C,"$Player1_Command9",0,12},
    {0x00498D5B,"$Player1_Command10",0,13},
    {0x00498D8A,"$Player1_Command11",0,14},
    {0x00498DB9,"$Player1_Command12",0,15},
    {0x00498DE8,"$Player1_Operation13",0,16},
    {0x00498E17,"$Player1_Operation14",0,17},
    {0x00498E46,"$Player1_Text0",0,18},
    {0x00498E75,"$Player1_Text1",0,19},
    {0x00498EA4,"$Player1_Text2",0,20},
    {0x00498ED3,"$Player1_Text3",0,21},
    {0x00498F02,"$Player1_Check",0,22},

    // P2 — same native structure.
    {0x00498AC9,"$Player2_Num",1,0},
    {0x00498B27,"$Player2_Warning",1,1},
    {0x00498B56,"$Player2_Button",1,2},
    {0x00498F31,"$Player2_Command0",1,3},
    {0x00498F60,"$Player2_Command1",1,4},
    {0x00498F8F,"$Player2_Command2",1,5},
    {0x00498FBE,"$Player2_Command3",1,6},
    {0x00498FED,"$Player2_Command4",1,7},
    {0x0049901C,"$Player2_Command5",1,8},
    {0x0049904B,"$Player2_Command6",1,9},
    {0x0049907A,"$Player2_Command7",1,10},
    {0x004990A9,"$Player2_Command8",1,11},
    {0x004990D8,"$Player2_Command9",1,12},
    {0x00499107,"$Player2_Command10",1,13},
    {0x00499136,"$Player2_Command11",1,14},
    {0x00499165,"$Player2_Command12",1,15},
    {0x00499194,"$Player2_Operation13",1,16},
    {0x004991C3,"$Player2_Operation14",1,17},
    {0x004991F2,"$Player2_Text0",1,18},
    {0x00499221,"$Player2_Text1",1,19},
    {0x00499250,"$Player2_Text2",1,20},
    {0x0049927F,"$Player2_Text3",1,21},
    {0x004992AE,"$Player2_Check",1,22}
};

static const uintptr_t kViewerHelpSetterReturns[]={
    0x0046D804,
    0x004758EA,0x0047597F,0x004759EF,0x00475AB5,
    0x00475B3D,0x00475BCE,0x00475C47,0x00475CCB,
    0x00475D3C,0x00475DF0,0x00475E66,0x00475ED2
};

static std::wstring gPlayerValues[2][23];
static std::wstring gLastPlayerBlock[2];
static std::wstring gLastTitle;
static std::wstring gLastViewerHelp[32];
static BatchOwnerReentry::Table gOwnerTable;
void ResetSpeechCache();
static void BindOwner(void* owner){
    if(gOwnerTable.Changed(0,(uintptr_t)owner)) ResetSpeechCache();
}


static std::wstring NativeText(const char* text) {
    if (!text || !*text) return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty()) value=T7Loc::ToWide(text);
    return value;
}

static void SpeakPlayerBlock(int player) {
    if (player<0 || player>1) return;
    std::wstring speech;
    for (int i=0;i<23;++i) {
        if (gPlayerValues[player][i].empty()) continue;
        if (!speech.empty()) speech+=L", ";
        speech+=gPlayerValues[player][i];
    }
    if (speech.empty() || speech==gLastPlayerBlock[player])
        return;
    gLastPlayerBlock[player]=speech;
    T7Speech::Say(speech.c_str());
}

static int ParseViewerHelpIndex(const char* path) {
    if (!path) return -1;
    int n=-1; char tail=0;
    if (sscanf_s(path,"$viewer_help_%02d%c",&n,&tail,1)==1 &&
        n>=0 && n<32)
        return n;
    return -1;
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    if (!path) return false;

    // Native block title. Glow duplicate is intentionally ignored.
    if (callerRva==0x004989AF && strcmp(path,"$Title")==0) {
        BindOwner(owner);
        std::wstring v=NativeText(text);
        if (!v.empty() && v!=gLastTitle) {
            gLastTitle=v;
            T7Speech::Say(v.c_str());
        }
        return true;
    }

    for (const auto& f:kPlayerFields) {
        if (callerRva!=f.caller || strcmp(path,f.path)!=0)
            continue;
        BindOwner(owner);
        gPlayerValues[f.player][f.slot]=NativeText(text);

        // Native writer order ends with Check, so emit a complete content block there.
        if (f.slot==22)
            SpeakPlayerBlock(f.player);
        return true;
    }

    return false;
}

bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    int idx=ParseViewerHelpIndex(path);
    if (idx<0)
        return false;

    bool exact=false;
    for (uintptr_t r:kViewerHelpSetterReturns) {
        if (callerRva==r) {
            exact=true;
            break;
        }
    }
    if (!exact)
        return false;

    BindOwner(owner);
    std::wstring v=NativeText(text);
    if (!v.empty() && v!=gLastViewerHelp[idx]) {
        gLastViewerHelp[idx]=v;
        T7Speech::Say(v.c_str());
    }
    return true;
}

void ResetSpeechCache() {
    for (int p=0;p<2;++p) {
        gLastPlayerBlock[p].clear();
        for (int i=0;i<23;++i)
            gPlayerValues[p][i].clear();
    }
    gLastTitle.clear();
    for (int i=0;i<32;++i)
        gLastViewerHelp[i].clear();
}

}

// ============================================================
// V243 SAFE VERY HUGE: 47 P1/P2 native fields + 13 viewer-help writer routes.
// Existing shared renderer/setter only; no new hook.
// ============================================================
// V242 SAFE VERY HUGE: online/tournament exact native reliability batch
// ============================================================
namespace OnlineTournamentReliabilityBatchAccessibility {

static std::wstring gLastFixed[6];
static std::wstring gLastResult;
static std::wstring gPlayer[8];
static std::wstring gRanking[8];
static std::wstring gFightMoney[8];
static std::wstring gLastRow[8];
static BatchOwnerReentry::Table gOwnerTable;
void ResetSpeechCache();
static void BindOwner(void* owner){
    if(gOwnerTable.Changed(0,(uintptr_t)owner)) ResetSpeechCache();
}


static std::wstring NativeText(const char* text) {
    if (!text || !*text) return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty()) value=T7Loc::ToWide(text);
    return value;
}

static int ParseIndexed(const char* path,const char* fmt) {
    if (!path) return -1;
    int n=-1; char tail=0;
    if (sscanf_s(path,fmt,&n,&tail,1)!=1) return -1;
    if (n>=1 && n<=8) return n-1;
    return -1;
}

static void SpeakRow(int i) {
    if (i<0 || i>=8) return;
    std::wstring speech;
    auto append=[&](const std::wstring& v) {
        if (v.empty()) return;
        if (!speech.empty()) speech+=L", ";
        speech+=v;
    };
    append(gRanking[i]);
    append(gPlayer[i]);
    append(gFightMoney[i]);
    if (!speech.empty() && speech!=gLastRow[i]) {
        gLastRow[i]=speech;
        T7Speech::Say(speech.c_str());
    }
}

static bool FixedRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    struct F { uintptr_t r; const char* p; int slot; };
    static const F f[]={
        {0x004E544F,"$Title1",0},
        {0x004E5476,"$Title2",1},
        {0x004E549D,"$PanelName0",2},
        {0x004E54C4,"$Button",3},
        {0x005158AC,"$Text",4}
    };
    for (const auto& x:f) {
        if (callerRva!=x.r || strcmp(path,x.p)!=0) continue;
        BindOwner(owner);
        std::wstring v=NativeText(text);
        if (!v.empty() && v!=gLastFixed[x.slot]) {
            gLastFixed[x.slot]=v;
            T7Speech::Say(v.c_str());
        }
        return true;
    }
    return false;
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    if (!path) return false;
    if (FixedRenderer(callerRva,path,text,owner))
        return true;

    // Tournament Result alternate exact native renderer branches.
    if (callerRva==0x004EE627 && strcmp(path,"$Result")==0) {
        BindOwner(owner);
        std::wstring v=NativeText(text);
        if (!v.empty() && v!=gLastResult) {
            gLastResult=v;
            T7Speech::Say(v.c_str());
        }
        return true;
    }

    if (callerRva==0x004EE697) {
        BindOwner(owner);
        int i=ParseIndexed(path,"$PlayerName%d%c");
        if (i<0) return false;
        gPlayer[i]=OnlinePlayerText::RawName(text);
        SpeakRow(i);
        return true;
    }

    if (callerRva==0x004EE6EB) {
        BindOwner(owner);
        int i=ParseIndexed(path,"$RankingNum%d%c");
        if (i<0) return false;
        gRanking[i]=NativeText(text);
        SpeakRow(i);
        return true;
    }

    if (callerRva==0x004EEA1C) {
        BindOwner(owner);
        int i=ParseIndexed(path,"$FightMoney%d%c");
        if (i<0) return false;
        gFightMoney[i]=NativeText(text);
        SpeakRow(i);
        return true;
    }

    return false;
}

bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    if (!path) return false;

    if (callerRva==0x00514288 && strcmp(path,"$Password")==0) {
        BindOwner(owner);
        std::wstring v=NativeText(text);
        if (!v.empty() && v!=gLastFixed[5]) {
            gLastFixed[5]=v;
            T7Speech::Say(v.c_str());
        }
        return true;
    }

    // Tournament Result alternate exact native setter branches.
    if (callerRva==0x004EE645 && strcmp(path,"$Result")==0) {
        BindOwner(owner);
        std::wstring v=NativeText(text);
        if (!v.empty() && v!=gLastResult) {
            gLastResult=v;
            T7Speech::Say(v.c_str());
        }
        return true;
    }

    if (callerRva==0x004EE6B5) {
        BindOwner(owner);
        int i=ParseIndexed(path,"$PlayerName%d%c");
        if (i<0) return false;
        gPlayer[i]=OnlinePlayerText::RawName(text);
        SpeakRow(i);
        return true;
    }

    if (callerRva==0x004EE709) {
        BindOwner(owner);
        int i=ParseIndexed(path,"$RankingNum%d%c");
        if (i<0) return false;
        gRanking[i]=NativeText(text);
        SpeakRow(i);
        return true;
    }

    if (callerRva==0x004EEA4E) {
        BindOwner(owner);
        int i=ParseIndexed(path,"$FightMoney%d%c");
        if (i<0) return false;
        gFightMoney[i]=NativeText(text);
        SpeakRow(i);
        return true;
    }

    return false;
}

void ResetSpeechCache() {
    for (int i=0;i<6;++i) gLastFixed[i].clear();
    gLastResult.clear();
    for (int i=0;i<8;++i) {
        gPlayer[i].clear();
        gRanking[i].clear();
        gFightMoney[i].clear();
        gLastRow[i].clear();
    }
}

}

// ============================================================
// V242 SAFE VERY HUGE: 14 exact online/tournament writer routes.
// Existing shared renderer/setter only; no new hook.
// ============================================================
// V241 SAFE VERY HUGE: residual exact native fields
// ============================================================
namespace ResidualExactNativeBatchAccessibility {

struct Field {
    uintptr_t caller;
    const char* path;
    int group;
    int slot;
    int groupSize;
};

// Exact renderer fields through existing shared renderer 0x1404570E0.
static const Field kRendererFields[]={
    // Profile/right-side native information blocks.
    {0x004D4598,"$language_R",0,0,3},
    {0x004D48B6,"$wartime_career_R",0,1,3},
    {0x004D48E9,"$player_info_R",0,2,3},

    {0x004D4B8C,"$wartime_career_R",1,0,3},
    {0x004D4BD0,"$language_R",1,1,3},
    {0x004D4C04,"$player_info_R",1,2,3},

    // Character/profile native text.
    // Indexed character-filter names are collected by LeaderboardCharacterReader.

    // Native Shogo text branches.
    {0x00506798,"$ShogoText",3,0,1},
    {0x00506A9D,"$ShogoText",4,0,1},

    // Additional exact native option values.
    {0x004F71CA,"$OptionValue4",5,0,1},
    {0x00512488,"$PanelValue2",6,0,1}
};

// Exact setter fields through existing shared setter 0x140458250.
static const Field kSetterFields[]={
    // Stage number is written by three exact native branches.
    {0x004D5000,"$stage_no",7,0,1},
    {0x004D50B7,"$stage_no",8,0,1},
    {0x004D5194,"$stage_no",9,0,1},

    // Native player/character names.
    {0x004DB651,"$playerName_%02d",10,0,1},
    {0x004DBB55,"$charaName",11,0,1},

    // Leaderboard/profile native text fields.
    {0x004DDBD0,"$text_04",12,0,7},
    {0x004DDC12,"$text_06",12,1,7},
    {0x004DDC54,"$text_07",12,2,7},
    {0x004DDC96,"$text_08",12,3,7},
    {0x004DDCD8,"$text_09",12,4,7},
    {0x004DDD1A,"$text_10",12,5,7},
    {0x004DDD5C,"$text_11",12,6,7},

    // Native Shogo text setter branches.
    {0x00506755,"$ShogoText",13,0,1},
    {0x00506A50,"$ShogoText",14,0,1}
};

static std::wstring gGroupValues[15][7];
static std::wstring gLastSpeech[15];
static BatchOwnerReentry::Table gOwnerTable;
void ResetSpeechCache();
static void BindOwner(void* owner){
    if(gOwnerTable.Changed(0,(uintptr_t)owner)) ResetSpeechCache();
}


static std::wstring NativeText(const char* text) {
    if (!text || !*text) return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty()) value=T7Loc::ToWide(text);
    return value;
}

static bool Handle(const Field* fields,size_t count,
                   uintptr_t callerRva,const char* path,const char* text,void* owner) {
    if (!path)
        return false;

    for (size_t i=0;i<count;++i) {
        const Field& f=fields[i];
        if (callerRva!=f.caller || strcmp(path,f.path)!=0)
            continue;

        BindOwner(owner);
        std::wstring value=NativeText(text);
        gGroupValues[f.group][f.slot]=value;

        // Grouped native blocks are emitted only when their last field arrives.
        if (f.slot==f.groupSize-1) {
            std::wstring speech;
            for (int n=0;n<f.groupSize;++n) {
                if (gGroupValues[f.group][n].empty()) continue;
                if (!speech.empty()) speech+=L", ";
                speech+=gGroupValues[f.group][n];
            }
            if (!speech.empty() && speech!=gLastSpeech[f.group]) {
                gLastSpeech[f.group]=speech;
                T7Speech::Say(speech.c_str());
            }
        }
        return true;
    }
    return false;
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    return Handle(kRendererFields,
        sizeof(kRendererFields)/sizeof(kRendererFields[0]),
        callerRva,path,text,owner);
}

bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    return Handle(kSetterFields,
        sizeof(kSetterFields)/sizeof(kSetterFields[0]),
        callerRva,path,text,owner);
}

void ResetSpeechCache() {
    for (int g=0;g<15;++g) {
        gLastSpeech[g].clear();
        for (int i=0;i<7;++i)
            gGroupValues[g][i].clear();
    }
}

}

// ============================================================
// V241 SAFE VERY HUGE: 25 residual exact native fields.
// Existing shared renderer/setter only; no new hook.
// ============================================================
// V240 SAFE VERY HUGE: 59 native option/category/value fields
// ============================================================

namespace RoomOptionsAccessibility {
static RoomOptionsReader::Cache gCache;
static std::mutex gMutex;
using CursorFn=void(__fastcall*)(void*,int);
static CursorFn gOriginal=nullptr;
static Patch::Hook gHook;
static void Speak(const std::wstring& speech) {
    if(!speech.empty())T7Speech::SayInterrupt(speech.c_str());
}
static bool Capture(uintptr_t caller,void* movie,const char* path,const char* text) {
    if(caller!=RoomOptionsReader::LABELS_HOST && caller!=RoomOptionsReader::LABELS_GUEST &&
       caller!=RoomOptionsReader::VALUE_HOST && caller!=RoomOptionsReader::VALUE_GUEST)return false;
    auto value=text?T7Loc::Resolve(text):std::wstring();
    if(value.empty()&&text)value=T7Loc::ToWide(text);
    std::wstring speech;bool handled=false;
    {
        std::lock_guard<std::mutex> lock(gMutex);
        handled=gCache.Label((uintptr_t)movie,caller,path,value);
        if(!handled&&gCache.Value((uintptr_t)movie,caller,path,value)){
            handled=true;speech=gCache.Refresh((uintptr_t)movie);
        }
    }
    Speak(speech);return handled;
}
static void __fastcall Cursor(void* self,int row) {
    gOriginal(self,row);
    if(!self)return;
    auto bytes=static_cast<BYTE*>(self);
    auto movie=*reinterpret_cast<void**>(bytes+0x20);
    const int count=*reinterpret_cast<int*>(bytes+RoomOptionsReader::COUNT_OFFSET);
    std::wstring speech;
    {
        std::lock_guard<std::mutex> lock(gMutex);
        speech=gCache.Select((uintptr_t)movie,row,count);
    }
    Speak(speech);
}
static bool Animation(uintptr_t caller,void* movie,const char* path,const char* state) {
    if(caller==0x00510B1D && state && std::strcmp(state,"HideWindow")==0)
        PlayerMatchSessionRoom::ClosePresence((uintptr_t)movie);
    std::wstring speech;bool close=RoomOptionsReader::ShouldClose(caller,state);
    {
        std::lock_guard<std::mutex> lock(gMutex);
        if(close)gCache.Suspend((uintptr_t)movie);
        else speech=gCache.Entry((uintptr_t)movie,caller,path,state);
    }
    Speak(speech);
    return close||!speech.empty();
}
static bool Install() {
    static const BYTE expected[15]={
        0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x6C,0x24,0x10,
        0x48,0x89,0x74,0x24,0x18
    };
    if(!Patch::Install(gHook,RoomOptionsReader::CURSOR_RVA,(void*)&Cursor,expected,15))return false;
    gOriginal=reinterpret_cast<CursorFn>(gHook.trampoline);return true;
}
}


namespace ChatHistoryAccessibility {
using ArgsFn=bool(__fastcall*)(void*,const char*,void*,const void*,unsigned);
using SimpleFn=bool(__fastcall*)(void*,const char*,void*);
static ArgsFn gArgsOriginal=nullptr;
static SimpleFn gSimpleOriginal=nullptr;
static Patch::Hook gArgsHook,gSimpleHook;
static ChatHistoryReader::Cache gCache;
static std::mutex gMutex;
static bool ReadMemory(uintptr_t address,void* buffer,size_t bytes) {
    SIZE_T actual=0;
    return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),buffer,bytes,&actual)&&actual==bytes;
}
static bool __fastcall Args(void* movie,const char* method,void* result,const void* args,unsigned count) {
    const uintptr_t caller=(uintptr_t)_ReturnAddress()-(uintptr_t)GetModuleHandleW(nullptr);
    const bool ok=gArgsOriginal(movie,method,result,args,count);
    if(!ok||!ChatHistoryReader::IsAdd(caller,method,count))return ok;
    std::string sender,message;
    if(!ChatHistoryReader::ReadAddArguments((uintptr_t)args,count,ReadMemory,sender,message))return ok;
    const auto name=T7Loc::ToWide(sender.c_str()),text=T7Loc::ToWide(message.c_str());
    std::lock_guard<std::mutex> lock(gMutex);
    gCache.Add((uintptr_t)movie,name,text);
    return ok;
}
static bool __fastcall Simple(void* movie,const char* method,void* result) {
    const uintptr_t caller=(uintptr_t)_ReturnAddress()-(uintptr_t)GetModuleHandleW(nullptr);
    const bool ok=gSimpleOriginal(movie,method,result);
    if(!ok)return ok;
    const int direction=ChatHistoryReader::ScrollDirection(caller,method);
    const bool clear=ChatHistoryReader::IsClear(caller,method);
    if(!direction&&!clear)return ok;
    std::wstring speech;
    {
        std::lock_guard<std::mutex> lock(gMutex);
        if(clear)gCache.Clear((uintptr_t)movie);
        else speech=gCache.Scroll((uintptr_t)movie,direction);
    }
    if(!speech.empty())T7Speech::SayInterrupt(speech.c_str());
    return ok;
}
static bool Install() {
    static const BYTE expected[15]={
        0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x6C,0x24,0x10,
        0x48,0x89,0x74,0x24,0x18
    };
    if(!Patch::Install(gArgsHook,ChatHistoryReader::ADD_INVOKE_RVA,(void*)&Args,expected,15))return false;
    gArgsOriginal=reinterpret_cast<ArgsFn>(gArgsHook.trampoline);
    if(!Patch::Install(gSimpleHook,ChatHistoryReader::SIMPLE_INVOKE_RVA,(void*)&Simple,expected,15)){
        Patch::Uninstall(gArgsHook);gArgsOriginal=nullptr;return false;
    }
    gSimpleOriginal=reinterpret_cast<SimpleFn>(gSimpleHook.trampoline);return true;
}
}

namespace LargeNativeOptionBatchAccessibility {

struct OptionField {
    uintptr_t caller;
    const char* path;
    int group;
    int slot;
    int groupSize;
};

static const OptionField kOptionFields[]={
    // Group 0: native OptionName2_0..5
    {0x004F47C1,"$OptionName2_0",0,0,6},
    {0x004F47E8,"$OptionName2_1",0,1,6},
    {0x004F480F,"$OptionName2_2",0,2,6},
    {0x004F4836,"$OptionName2_3",0,3,6},
    {0x004F485D,"$OptionName2_4",0,4,6},
    {0x004F4884,"$OptionName2_5",0,5,6},

    // Group 1: OptionName0..6
    {0x004F5D20,"$OptionName0",1,0,7},
    {0x004F5D47,"$OptionName1",1,1,7},
    {0x004F5D6E,"$OptionName2",1,2,7},
    {0x004F5D95,"$OptionName3",1,3,7},
    {0x004F5DBC,"$OptionName4",1,4,7},
    {0x004F5DE3,"$OptionName5",1,5,7},
    {0x004F5E0A,"$OptionName6",1,6,7},

    // Group 2: OptionName0..4
    {0x004F5E9B,"$OptionName0",2,0,5},
    {0x004F5EC2,"$OptionName1",2,1,5},
    {0x004F5EE9,"$OptionName2",2,2,5},
    {0x004F5F10,"$OptionName3",2,3,5},
    {0x004F5F37,"$OptionName4",2,4,5},

    // Group 3: OptionName0..6
    {0x004F5FC8,"$OptionName0",3,0,7},
    {0x004F5FEF,"$OptionName1",3,1,7},
    {0x004F6016,"$OptionName2",3,2,7},
    {0x004F603D,"$OptionName3",3,3,7},
    {0x004F6064,"$OptionName4",3,4,7},
    {0x004F608B,"$OptionName5",3,5,7},
    {0x004F60B2,"$OptionName6",3,6,7},

    // Group 4: OptionName0..7
    {0x004F6143,"$OptionName0",4,0,8},
    {0x004F616A,"$OptionName1",4,1,8},
    {0x004F6191,"$OptionName2",4,2,8},
    {0x004F61B8,"$OptionName3",4,3,8},
    {0x004F61DF,"$OptionName4",4,4,8},
    {0x004F6206,"$OptionName5",4,5,8},
    {0x004F622D,"$OptionName6",4,6,8},
    {0x004F6254,"$OptionName7",4,7,8},

    // Group 5: OptionName0..6
    {0x004F62E5,"$OptionName0",5,0,7},
    {0x004F630C,"$OptionName1",5,1,7},
    {0x004F6333,"$OptionName2",5,2,7},
    {0x004F635A,"$OptionName3",5,3,7},
    {0x004F6381,"$OptionName4",5,4,7},
    {0x004F63A8,"$OptionName5",5,5,7},
    {0x004F63CF,"$OptionName6",5,6,7},

    // Group 6: OptionName0..3
    {0x004F6460,"$OptionName0",6,0,4},
    {0x004F6487,"$OptionName1",6,1,4},
    {0x004F64AE,"$OptionName2",6,2,4},
    {0x004F64D5,"$OptionName3",6,3,4},

    // Group 7: OptionName0..5
    {0x004F6566,"$OptionName0",7,0,6},
    {0x004F658D,"$OptionName1",7,1,6},
    {0x004F65B4,"$OptionName2",7,2,6},
    {0x004F65DB,"$OptionName3",7,3,6},
    {0x004F6602,"$OptionName4",7,4,6},
    {0x004F6629,"$OptionName5",7,5,6},

    // Group 8: OptionName0..3
    {0x004F66BA,"$OptionName0",8,0,4},
    {0x004F66E1,"$OptionName1",8,1,4},
    {0x004F6708,"$OptionName2",8,2,4},
    {0x004F672F,"$OptionName3",8,3,4}
};

static std::wstring gGroupValues[9][8];
static std::wstring gLastGroupSpeech[9];
static std::wstring gLastCategory[3];
static std::wstring gLastValue4;
static std::wstring gLastValue2;
static std::wstring gRoomPanelNames6[6];
static std::wstring gRoomPanelNames3[3];
static std::wstring gLastRoomOptionSpeech4;
static std::wstring gLastRoomOptionSpeech2;
static BatchOwnerReentry::Table gOwnerTable;
void ResetSpeechCache();
static void BindOwner(void* owner){
    if(gOwnerTable.Changed(0,(uintptr_t)owner)) ResetSpeechCache();
}


static std::wstring NativeText(const char* text) {
    if (!text || !*text) return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty()) value=T7Loc::ToWide(text);
    return value;
}

static void SpeakGroup(int group,int groupSize) {
    if (group<0 || group>=9) return;
    std::wstring speech;
    for (int i=0;i<groupSize && i<8;++i) {
        if (gGroupValues[group][i].empty()) continue;
        if (!speech.empty()) speech+=L", ";
        speech+=gGroupValues[group][i];
    }
    if (speech.empty() || speech==gLastGroupSpeech[group])
        return;
    gLastGroupSpeech[group]=speech;
    T7Speech::Say(speech.c_str());
}

static bool HandleCategory(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    if (!path || strcmp(path,"$CategoryText")!=0)
        return false;
    int slot=-1;
    if (callerRva==0x00505E90) slot=0;
    else if (callerRva==0x00506112) slot=1;
    else if (callerRva==0x00506273) slot=2;
    if (slot<0) return false;

    BindOwner(owner);
    std::wstring value=NativeText(text);
    if (!value.empty() && value!=gLastCategory[slot]) {
        gLastCategory[slot]=value;
        T7Speech::Say(value.c_str());
    }
    return true;
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    if (!path)
        return false;

    if (HandleCategory(callerRva,path,text,owner))
        return true;

    // Read the popup's native cursor instead of announcing a background value.
    if(RoomOptionsAccessibility::Capture(callerRva,owner,path,text))return true;

    for (const auto& field:kOptionFields) {
        if (callerRva!=field.caller || strcmp(path,field.path)!=0)
            continue;

        BindOwner(owner);
        gGroupValues[field.group][field.slot]=NativeText(text);

        // Native code writes each block in deterministic slot order.
        // Speak only when its final field arrives to avoid NVDA interruption spam.
        if (field.slot==field.groupSize-1)
            SpeakGroup(field.group,field.groupSize);
        return true;
    }

    return false;
}

void ResetSpeechCache() {
    for (int g=0;g<9;++g) {
        gLastGroupSpeech[g].clear();
        for (int i=0;i<8;++i)
            gGroupValues[g][i].clear();
    }
    for (int i=0;i<3;++i) gLastCategory[i].clear();
    gLastValue4.clear();
    gLastValue2.clear();
    for (auto& v:gRoomPanelNames6) v.clear();
    for (auto& v:gRoomPanelNames3) v.clear();
    gLastRoomOptionSpeech4.clear();
    gLastRoomOptionSpeech2.clear();
}

}

// ============================================================
// V240 SAFE VERY HUGE: 59 confirmed native option/category/value fields.
// Existing shared renderer only; no new hook.
// ============================================================
// V239 SAFE LARGE: Profile rank/character statistics list
// ============================================================
namespace ProfileRankListAccessibility {

// Exact existing shared-writer returns recovered from the supplied EXE.
// The native function iterates exactly 12 rows (0..11).
constexpr uintptr_t RVA_TITLE1_RENDER_RETURN=0x0051D01F; // $title1
constexpr uintptr_t RVA_TITLE2_RENDER_RETURN=0x0051D046; // $title2

constexpr uintptr_t RVA_LIST_NO_SETTER_RETURN=0x0051EB23;
constexpr uintptr_t RVA_CHAR_NAME_RENDER_RETURN=0x0051EBD0;
constexpr uintptr_t RVA_WIN_SETTER_RETURN=0x0051EDD4;
constexpr uintptr_t RVA_WIN_PERCENT_SETTER_RETURN=0x0051EF20;
constexpr uintptr_t RVA_USAGE_RATE_SETTER_RETURN=0x0051F06C;

static std::wstring gTitle1;
static std::wstring gTitle2;
static std::wstring gLastTitleSpeech;

static std::wstring gListNo[12];
static std::wstring gCharName[12];
static std::wstring gWins[12];
static std::wstring gWinPercent[12];
static std::wstring gUsageRate[12];
static bool gUsageSeen[12]={};
static int gUsageSeenCount=0;
static bool gInitialBlockSpoken=false;
static std::wstring gLastRowSpeech[12];
static BatchOwnerReentry::Table gOwnerTable;
void ResetSpeechCache();
static void BindOwner(void* owner){
    if(gOwnerTable.Changed(0,(uintptr_t)owner)) ResetSpeechCache();
}


static std::wstring NativeText(const char* text) {
    if (!text || !*text) return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty()) value=T7Loc::ToWide(text);
    return value;
}

static int ParseOneBasedOrZeroBased(const char* path,
                                    const char* fmtOn,
                                    const char* fmtOff) {
    if (!path) return -1;
    int n=-1;
    char tail=0;
    if (sscanf_s(path,fmtOn,&n,&tail,1)==1 ||
        sscanf_s(path,fmtOff,&n,&tail,1)==1) {
        // Native loop formats index+1 for these rank-list paths.
        if (n>=1 && n<=12) return n-1;
        if (n>=0 && n<12) return n;
    }
    return -1;
}

static std::wstring BuildRow(int index) {
    if (index<0 || index>=12) return L"";
    std::wstring speech;
    auto append=[&](const std::wstring& value) {
        if (value.empty()) return;
        if (!speech.empty()) speech+=L", ";
        speech+=value;
    };
    append(gListNo[index]);
    append(gCharName[index]);
    append(gWins[index]);
    append(gWinPercent[index]);
    append(gUsageRate[index]);
    return speech;
}

static void SpeakInitialBlockIfReady() {
    if (gInitialBlockSpoken || gUsageSeenCount<12)
        return;

    std::wstring speech;
    for (int i=0;i<12;++i) {
        std::wstring row=BuildRow(i);
        if (row.empty()) continue;
        if (!speech.empty()) speech+=L". ";
        speech+=row;
        gLastRowSpeech[i]=row;
    }

    gInitialBlockSpoken=true;
    if (!speech.empty())
        T7Speech::SayInterrupt(speech.c_str());
}

static void SpeakChangedRow(int index) {
    if (!gInitialBlockSpoken || index<0 || index>=12)
        return;
    std::wstring row=BuildRow(index);
    if (row.empty() || row==gLastRowSpeech[index])
        return;
    gLastRowSpeech[index]=row;
    T7Speech::SayInterrupt(row.c_str());
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    if (!path) return false;

    if (callerRva==RVA_TITLE1_RENDER_RETURN &&
        strcmp(path,"$title1")==0) {
        BindOwner(owner);
        gTitle1=NativeText(text);
        return true;
    }

    if (callerRva==RVA_TITLE2_RENDER_RETURN &&
        strcmp(path,"$title2")==0) {
        BindOwner(owner);
        gTitle2=NativeText(text);
        std::wstring speech;
        if (!gTitle1.empty()) speech+=gTitle1;
        if (!gTitle2.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=gTitle2;
        }
        if (!speech.empty() && speech!=gLastTitleSpeech) {
            gLastTitleSpeech=speech;
            T7Speech::SayInterrupt(speech.c_str());
        }
        return true;
    }

    if (callerRva==RVA_CHAR_NAME_RENDER_RETURN) {
        int index=ParseOneBasedOrZeroBased(
            path,"$rank_chara_name_on%d%c","$rank_chara_name_off%d%c");
        if (index<0) return false;
        BindOwner(owner);
        gCharName[index]=NativeText(text);
        SpeakChangedRow(index);
        return true;
    }

    return false;
}

bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    if (!path) return false;

    int index=-1;

    if (callerRva==RVA_LIST_NO_SETTER_RETURN) {
        index=ParseOneBasedOrZeroBased(
            path,"$rank_list_no_on%d%c","$rank_list_no_off%d%c");
        if (index<0) return false;
        BindOwner(owner);
        gListNo[index]=NativeText(text);
        SpeakChangedRow(index);
        return true;
    }

    if (callerRva==RVA_WIN_SETTER_RETURN) {
        index=ParseOneBasedOrZeroBased(
            path,"$win_on%d%c","$win_off%d%c");
        if (index<0) return false;
        BindOwner(owner);
        gWins[index]=NativeText(text);
        SpeakChangedRow(index);
        return true;
    }

    if (callerRva==RVA_WIN_PERCENT_SETTER_RETURN) {
        index=ParseOneBasedOrZeroBased(
            path,"$win_percentage_on%d%c","$win_percentage_off%d%c");
        if (index<0) return false;
        BindOwner(owner);
        gWinPercent[index]=NativeText(text);
        SpeakChangedRow(index);
        return true;
    }

    if (callerRva==RVA_USAGE_RATE_SETTER_RETURN) {
        index=ParseOneBasedOrZeroBased(
            path,"$fighter_usage_rate_on%d%c","$fighter_usage_rate_off%d%c");
        if (index<0) return false;
        BindOwner(owner);
        gUsageRate[index]=NativeText(text);
        if (!gUsageSeen[index]) {
            gUsageSeen[index]=true;
            ++gUsageSeenCount;
        }
        if (!gInitialBlockSpoken)
            SpeakInitialBlockIfReady();
        else
            SpeakChangedRow(index);
        return true;
    }

    return false;
}

void ResetSpeechCache() {
    gTitle1.clear();
    gTitle2.clear();
    gLastTitleSpeech.clear();
    for (int i=0;i<12;++i) {
        gListNo[i].clear();
        gCharName[i].clear();
        gWins[i].clear();
        gWinPercent[i].clear();
        gUsageRate[i].clear();
        gUsageSeen[i]=false;
        gLastRowSpeech[i].clear();
    }
    gUsageSeenCount=0;
    gInitialBlockSpoken=false;
}

}

// ============================================================
// V239 SAFE LARGE: Profile 12-row rank/character statistics coverage.
// Existing shared renderer/setter only; no new hook.
// ============================================================
// V238 SAFE LARGE: Playing Stats — per-stage native names + win rates
// ============================================================
namespace PlayingStatsStageAccessibility {

constexpr uintptr_t RVA_STAGE_NAME_RENDERER_RETURN=0x00520D8C;
constexpr uintptr_t RVA_STAGE_WINRATE_SETTER_RETURN=0x00520F50;

static std::wstring gStageName[64];
static std::wstring gWinRate[64];
static std::wstring gLastSpeech;
static BatchOwnerReentry::Table gOwnerTable;
void ResetSpeechCache();
static void BindOwner(void* owner){
    if(gOwnerTable.Changed(0,(uintptr_t)owner)) ResetSpeechCache();
}


static std::wstring NativeText(const char* text) {
    if (!text || !*text) return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty()) value=T7Loc::ToWide(text);
    return value;
}

static int ParseIndex(const char* path,const char* fmt) {
    if (!path) return -1;
    int index=-1;
    char tail=0;
    if (sscanf_s(path,fmt,&index,&tail,1)==1 && index>=0 && index<64)
        return index;
    return -1;
}

static void SpeakPairIfReady(int index) {
    if (index<0 || index>=64 || gStageName[index].empty() || gWinRate[index].empty())
        return;

    std::wstring speech=gStageName[index];
    speech+=L", ";
    speech+=gWinRate[index];

    if (speech==gLastSpeech)
        return;

    gLastSpeech=speech;
    T7Speech::Say(speech.c_str());
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    if (callerRva!=RVA_STAGE_NAME_RENDERER_RETURN)
        return false;

    int index=ParseIndex(path,"$StageName%d%c");
    if (index<0)
        return false;

    BindOwner(owner);
    gStageName[index]=NativeText(text);
    SpeakPairIfReady(index);
    return true;
}

bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    if (callerRva!=RVA_STAGE_WINRATE_SETTER_RETURN)
        return false;

    int index=ParseIndex(path,"$WinRate%d%c");
    if (index<0)
        return false;

    BindOwner(owner);
    gWinRate[index]=NativeText(text);
    SpeakPairIfReady(index);
    return true;
}

void ResetSpeechCache() {
    for (int i=0;i<64;++i) {
        gStageName[i].clear();
        gWinRate[i].clear();
    }
    gLastSpeech.clear();
}

}

// V237 SAFE LARGE: Playing Stats — native PanelValue10..16
// ============================================================
namespace PlayingStatsPanelValuesAccessibility {

// Exact paths and existing shared-setter returns recovered from the supplied EXE.
// No new hook; all seven calls already pass through 0x140458250.
struct Field {
    uintptr_t caller;
    const char* path;
};

static const Field kFields[7]={
    {0x005214B7,"$PanelValue10"},
    {0x00521612,"$PanelValue11"},
    {0x0052176D,"$PanelValue12"},
    {0x005218C8,"$PanelValue13"},
    {0x00521A25,"$PanelValue14"},
    {0x00521A92,"$PanelValue15"},
    {0x00521ADE,"$PanelValue16"}
};

static std::wstring gValues[7];
static bool gSeen[7]={};
static int gSeenCount=0;
static bool gInitialSpoken=false;
static std::wstring gLastSpeech;
static BatchOwnerReentry::Table gOwnerTable;
void ResetSpeechCache();
static void BindOwner(void* owner){
    if(gOwnerTable.Changed(0,(uintptr_t)owner)) ResetSpeechCache();
}


static std::wstring NativeText(const char* text) {
    if (!text || !*text) return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty()) value=T7Loc::ToWide(text);
    return value;
}

static void SpeakInitialBlock() {
    if (gInitialSpoken || gSeenCount<7)
        return;

    std::wstring speech;
    for (int i=0;i<7;++i) {
        if (gValues[i].empty()) continue;
        if (!speech.empty()) speech+=L", ";
        speech+=gValues[i];
    }

    gInitialSpoken=true;
    if (speech.empty() || speech==gLastSpeech)
        return;

    gLastSpeech=speech;
    T7Speech::Say(speech.c_str());
}

bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner) {
    if (!path)
        return false;

    int index=-1;
    for (int i=0;i<7;++i) {
        if (callerRva==kFields[i].caller &&
            strcmp(path,kFields[i].path)==0) {
            index=i;
            break;
        }
    }
    if (index<0)
        return false;

    BindOwner(owner);
    std::wstring value=NativeText(text);
    bool changed=(value!=gValues[index]);
    gValues[index]=value;

    if (!gSeen[index]) {
        gSeen[index]=true;
        ++gSeenCount;
    }

    if (!gInitialSpoken) {
        SpeakInitialBlock();
        return true;
    }

    // Live refresh after initial population: read only changed native content.
    if (changed && !value.empty() && value!=gLastSpeech) {
        gLastSpeech=value;
        T7Speech::Say(value.c_str());
    }
    return true;
}

void ResetSpeechCache() {
    for (int i=0;i<7;++i) {
        gValues[i].clear();
        gSeen[i]=false;
    }
    gSeenCount=0;
    gInitialSpoken=false;
    gLastSpeech.clear();
}

}

// ============================================================
// V237 SAFE LARGE: Playing Stats PanelValue10..16 coverage.
// Existing shared setter only; no new hook.
// ============================================================
// V236 SAFE LARGE: Player Match Session Room values/timer coverage.
// Existing shared renderer/setter only; no new hook.
// ============================================================
// V235 SAFE LARGE: Tournament Result text coverage expansion.
// EXE + Collected_UI + tkdata.bin, existing shared writers only.
// ============================================================
// V234 SAFE: English Wins / Losses labels for proven Leaderboard Stats field.
// ============================================================
// V233.3 HOTFIX: shared Result Total cache is used by both
// PlayerMatchSessionList renderer and PlayerInformation setter.
// Keep it at global translation-unit scope so both namespaces can access it.
static std::wstring gLastResultTotalTitle;
static std::wstring gLastResultTotalValue;
static void* gLastResultTotalMovie=nullptr;
static void BindResultTotalMovie(void* movie) {
    if (!movie || movie==gLastResultTotalMovie) return;
    gLastResultTotalMovie=movie;
    gLastResultTotalTitle.clear();
    gLastResultTotalValue.clear();
}

namespace PlayerMatchSessionList {
void ResetRankedSpeechCache();
void ResetCharacterSelectSpeechCache();
void ResetFlowSpeechCache();
void ResetGallerySharedSpeechCache();
}
namespace ReplaySelectAccessibility { void ResetSpeechCache(); }
namespace PlayerInformation { void ResetRankedSpeechCache(); }
namespace GraphicsOptions { void ResetSpeechCache(); }
namespace SoundOptions { void ResetSpeechCache(); }
namespace GameOptions { void ResetSpeechCache(); }
namespace GallerySelection { void ResetSpeechCache(); }
namespace CharacterCustomizeRarity { void ResetSpeechCache(); }
namespace ControllerSetupAccessibility { void ResetSpeechCache(); }
namespace ButtonMappingAccessibility {
bool CacheOperationLabel(uintptr_t callerRva,void* movie,const char* path,const char* text);
bool CacheMappedValue(uintptr_t callerRva,void* movie,const char* path,const char* text);
bool HandleState(uintptr_t callerRva,void* movie,const char* path,const char* state);
void ResetSpeechCache();
}
namespace OnlineTournamentCongratulationsAccessibility {
bool HandleText(uintptr_t callerRva,const char* path,const char* text);
void ResetSpeechCache();
}
namespace PlayerMatchSessionRoomExtraAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
bool HandleText(uintptr_t callerRva,const char* path,const char* text);
void ResetSpeechCache();
}
namespace PlayingStatsPanelValuesAccessibility {
bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner);
void ResetSpeechCache();
}
namespace PlayingStatsStageAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner);
bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner);
void ResetSpeechCache();
}
namespace ProfileRankListAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner);
bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner);
void ResetSpeechCache();
}
namespace LargeNativeOptionBatchAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner);
void ResetSpeechCache();
}
namespace ResidualExactNativeBatchAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner);
bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner);
void ResetSpeechCache();
}
namespace OnlineTournamentReliabilityBatchAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner);
bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner);
void ResetSpeechCache();
}
namespace ControllerAndViewerHelpHugeAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner);
bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner);
void ResetSpeechCache();
}
namespace CustomizationInputHugeAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text,void* owner);
bool HandleText(uintptr_t callerRva,const char* path,const char* text,void* owner);
void ResetSpeechCache();
}

namespace OnlineTournamentResultAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
bool HandleText(uintptr_t callerRva,const char* path,const char* text);
void ResetSpeechCache();
}
namespace OnlineTournamentCreateAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
bool HandleText(uintptr_t callerRva,const char* path,const char* text);
bool HandleState(uintptr_t callerRva,const char* path,const char* state);
void ResetSpeechCache();
}
namespace OnlineTournamentExchangeAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
bool HandleText(uintptr_t callerRva,const char* path,const char* text);
void ResetSpeechCache();
}
namespace OnlineTournamentObiAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
bool HandleText(uintptr_t callerRva,const char* path,const char* text);
void ResetSpeechCache();
}
namespace OnlineTournamentBracketPrizeAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
bool HandleText(uintptr_t callerRva,const char* path,const char* text);
void ResetSpeechCache();
}
namespace OnlineTournamentBracketTimerAccessibility {
bool HandleText(uintptr_t callerRva,const char* path,const char* text);
void ResetSpeechCache();
}
namespace OnlineTournamentBracketTitleAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
void ResetSpeechCache();
}
namespace OnlineTournamentSessionListAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
bool HandleText(uintptr_t callerRva,const char* path,const char* text);
bool HandleCustomName(uintptr_t callerRva,const char* path,const char* text);
bool Install();
void ResetSpeechCache();
}
namespace NativeOptionCommandAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
bool HandleSetter(uintptr_t callerRva,const char* path,const char* text);
void ResetSpeechCache();
}

// ============================================================
// V218 SAFE: native left/right option-command panel.
// ============================================================
namespace NativeOptionCommandAccessibility {

struct FieldMap {
    uintptr_t caller;
    const char* path;
    const wchar_t* label;
};

// Exact direct calls recovered from the supplied Tekken 7 executable.
// We deliberately do not invent a screen name: only native left/right,
// option, command and value identities are spoken.
static const FieldMap kRendererFields[]={
    {0x0047B565,"$Title_L",       T7_TEXT(L"Left title",L"Lewy tytuł")},
    {0x0047B58C,"$OptionName_L0", T7_TEXT(L"Left option 1",L"Lewa opcja 1")},
    {0x0047B5B3,"$OptionName_L1", T7_TEXT(L"Left option 2",L"Lewa opcja 2")},
    {0x0047B5DA,"$Command_L3",    T7_TEXT(L"Left command 4",L"Lewa komenda 4")},
    {0x0047B601,"$Title_R",       T7_TEXT(L"Right title",L"Prawy tytuł")},
    {0x0047B628,"$OptionName_R0", T7_TEXT(L"Right option 1",L"Prawa opcja 1")},
    {0x0047B64F,"$OptionName_R1", T7_TEXT(L"Right option 2",L"Prawa opcja 2")},
    {0x0047B676,"$Command_R3",    T7_TEXT(L"Right command 4",L"Prawa komenda 4")},
    {0x0047B69D,"$Command_L2",    T7_TEXT(L"Left command 3",L"Lewa komenda 3")},

    {0x0047BAA5,"$Title_L",       T7_TEXT(L"Left title",L"Lewy tytuł")},
    {0x0047BACC,"$OptionName_L0", T7_TEXT(L"Left option 1",L"Lewa opcja 1")},
    {0x0047BAF3,"$OptionName_L1", T7_TEXT(L"Left option 2",L"Lewa opcja 2")},
    {0x0047BB1A,"$OptionName_L2", T7_TEXT(L"Left option 3",L"Lewa opcja 3")},
    {0x0047BB41,"$Command_L4",    T7_TEXT(L"Left command 5",L"Lewa komenda 5")},
    {0x0047BB68,"$Title_R",       T7_TEXT(L"Right title",L"Prawy tytuł")},
    {0x0047BB8F,"$OptionName_R0", T7_TEXT(L"Right option 1",L"Prawa opcja 1")},
    {0x0047BBB6,"$OptionName_R1", T7_TEXT(L"Right option 2",L"Prawa opcja 2")},
    {0x0047BBDD,"$OptionName_R2", T7_TEXT(L"Right option 3",L"Prawa opcja 3")},
    {0x0047BC04,"$Command_R3",    T7_TEXT(L"Right command 4",L"Prawa komenda 4")},
    {0x0047BC2B,"$Command_L3",    T7_TEXT(L"Left command 4",L"Lewa komenda 4")},
    {0x0047C0B2,"$OptionValue_R0",T7_TEXT(L"Right option value 1",L"Prawa wartość opcji 1")},
    {0x0047C66A,"$OptionValue_R2",T7_TEXT(L"Right option value 3",L"Prawa wartość opcji 3")},
    {0x0047C6CD,"$OptionValue_R2",T7_TEXT(L"Right option value 3",L"Prawa wartość opcji 3")}
};

static const FieldMap kSetterFields[]={
    {0x0047BE2A,"$OptionValue_R1",T7_TEXT(L"Right option value 2",L"Prawa wartość opcji 2")},
    {0x0047C5D2,"$OptionValue_R1",T7_TEXT(L"Right option value 2",L"Prawa wartość opcji 2")}
};

static std::wstring gLastSpeech;

static std::wstring NativeText(const char* text) {
    if (!text || !*text) return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty()) value=T7Loc::ToWide(text);
    return value;
}

static bool HandleMap(const FieldMap* fields,size_t count,
                      uintptr_t callerRva,const char* path,const char* text) {
    if (!path) return false;

    for (size_t i=0;i<count;++i) {
        const FieldMap& f=fields[i];
        if (callerRva!=f.caller || strcmp(path,f.path)!=0)
            continue;

        std::wstring value=NativeText(text);
        if (value.empty())
            return true;

        std::wstring speech=value;

        if (speech!=gLastSpeech) {
            gLastSpeech=speech;
            T7Speech::Say(speech.c_str());
        }
        return true;
    }
    return false;
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text) {
    return HandleMap(kRendererFields,_countof(kRendererFields),
                     callerRva,path,text);
}

bool HandleSetter(uintptr_t callerRva,const char* path,const char* text) {
    return HandleMap(kSetterFields,_countof(kSetterFields),
                     callerRva,path,text);
}

void ResetSpeechCache() {
    gLastSpeech.clear();
}

}

// ============================================================
// V192 SAFE LARGE BUILD: Online Tournament Session List complete text layer + sort regression fix
// ============================================================
namespace OnlineTournamentSessionListAccessibility {

// E.1 keeps the existing shared text writers and adds one byte-verified
// native cursor hook at 0x004F02B0 so only Tekken's selected row is spoken.
// Row text still comes exclusively through renderer 0x004570E0 and setter
// 0x00458250; the cursor hook contributes only the proven selected index.
// Collected_UI/SW_UI_OnlineTournament_SessionList exposes the real title,
// option/sort, language and row text widgets. Exact EXE caller RVAs below
// isolate this screen so similarly named fields on other screens stay silent.
constexpr uintptr_t RVA_TITLE1_RENDER_RETURN=0x004F2839;
constexpr uintptr_t RVA_TITLE2_RENDER_RETURN=0x004F2887;
constexpr uintptr_t RVA_SORTNAME_RENDER_RETURN=0x004F28D5;
constexpr uintptr_t RVA_SORTVALUENAME_RENDER_RETURN=0x004F28FC;
constexpr uintptr_t RVA_SORTVALUE0_RENDER_RETURN=0x004F2923;
constexpr uintptr_t RVA_SORTVALUE1_RENDER_RETURN=0x004F294A;
constexpr uintptr_t RVA_SORTVALUE2_RENDER_RETURN=0x004F2971;
constexpr uintptr_t RVA_SORTVALUE3_RENDER_RETURN=0x004F2998;
constexpr uintptr_t RVA_SORTVALUE4_RENDER_RETURN=0x004F29BF;
constexpr uintptr_t RVA_ELIMINATION_RENDER_RETURN=0x004F2E6B;
constexpr uintptr_t RVA_RULE_SETTER_RETURN=0x004F2FC4;
constexpr uintptr_t RVA_BATTLETIME_SETTER_RETURN=0x004F329E;
constexpr uintptr_t RVA_REWARD_SETTER_RETURN=0x004F3307;
constexpr uintptr_t RVA_PLAYERNAME_SETTER_RETURN=0x004F35F6;
constexpr uintptr_t RVA_LANGUAGE_RENDER_RETURN=0x004F371B;
// User-created tournament session names use the already-hooked custom-name
// writer 0x00457DD0. Exact return after the call in the 7-row builder.
constexpr uintptr_t RVA_SESSIONNAME_CUSTOM_RETURN=0x004F2E15;

// E.1: exact native 7-row Tournament Session List cursor.
// 0x004F02B0 loops Panel0..Panel6 and writes Select to the requested row,
// Normal to every other row. EDX is therefore the proven visible-row index.
constexpr uintptr_t RVA_CURSOR=0x004F02B0;
using CursorFn=void(__fastcall*)(void* self,int selectedPanel);
static CursorFn gCursorOriginal=nullptr;
static Patch::Hook gCursorHook;
static TournamentSelectionReader::Tracker gSelection;
static uintptr_t gCursorOwner=0;

static std::wstring gTitle1;
static std::wstring gTitle2;
static std::wstring gSortName;
static std::wstring gSortValueName;
static std::wstring gSortValue[5];
static std::wstring gLastHeaderSummary;
static std::wstring gSessionName[7];
static std::wstring gElimination[7];
static std::wstring gRule[7];
static std::wstring gBattleTime[7];
static std::wstring gReward[7];
static std::wstring gPlayerName[7];
static std::wstring gLanguage[7];
// V3.20.18 SAFE: icon-only Tournament Session List metadata read from the
// same native record selected by Tekken. tekken.zip proves record stride
// 0xE0, connection at +0x28 and area at +0xA8.
static std::wstring gConnection[7];
static std::wstring gArea[7];
static std::wstring gLastSummary[7];

static int ParseIndexedPath(const char* path,const char* fmt) {
    if (!path || !fmt) return -1;
    int n=-1;
    char tail=0;
    if (sscanf_s(path,fmt,&n,&tail,1)!=1)
        return -1;
    return (n>=0 && n<=6) ? n : -1;
}

static std::wstring NativeText(const char* text) {
    if (!text || !*text) return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty()) value=T7Loc::ToWide(text);
    return value;
}

static void SpeakHeaderSummary() {
    std::wstring speech;
    auto appendLabeled=[&](const wchar_t* label,const std::wstring& value) {
        if (value.empty()) return;
        if (!speech.empty()) speech+=L". ";
        if (label && *label) { speech+=label; speech+=L": "; }
        speech+=value;
    };

    // V209: these are the same nine native fields V200 labeled in the
    // older generic block. The V192 handler consumes them first, so the
    // labels must live here to have runtime effect.
    appendLabeled(T7_TEXT(L"Screen",L"Ekran"),gTitle1);
    appendLabeled(T7_TEXT(L"Mode",L"Tryb"),gTitle2);
    appendLabeled(T7_TEXT(L"Sort",L"Sortowanie"),gSortName);
    appendLabeled(T7_TEXT(L"Value name",L"Nazwa wartości"),gSortValueName);
    for (int i=0;i<5;++i) {
        std::wstring label=T7_TEXT(L"Sort value ",L"Wartość sortowania ");
        label+=std::to_wstring(i+1);
        appendLabeled(label.c_str(),gSortValue[i]);
    }

    if (speech.empty() || speech==gLastHeaderSummary) return;
    gLastHeaderSummary=speech;
    T7Speech::Say(speech.c_str());
}

static void SpeakSummary(int row,bool force=false) {
    if (row<0 || row>6) return;

    // Language is the final proven accessible text write in each native row.
    // Wait for it so NVDA receives one coherent row instead of refresh spam.
    if (gSessionName[row].empty() && gPlayerName[row].empty()) return;

    std::wstring speech;
    auto appendLabeled=[&](const wchar_t* label,const std::wstring& v) {
        if (v.empty()) return;
        if (!speech.empty()) speech+=L". ";
        if (label && *label) { speech+=label; speech+=L": "; }
        speech+=v;
    };
    appendLabeled(T7_TEXT(L"Session",L"Sesja"),gSessionName[row]);
    appendLabeled(T7_TEXT(L"Player",L"Gracz"),gPlayerName[row]);
    appendLabeled(T7_TEXT(L"Elimination",L"Eliminacja"),gElimination[row]);
    appendLabeled(T7_TEXT(L"Rule",L"Zasada"),gRule[row]);
    appendLabeled(T7_TEXT(L"Battle time",L"Czas walki"),gBattleTime[row]);
    appendLabeled(T7_TEXT(L"Reward",L"Nagroda"),gReward[row]);
    appendLabeled(T7_TEXT(L"Language",L"Język"),gLanguage[row]);
    // These strings already contain their semantic labels, matching the
    // existing Ranked / Player Match Online wording.
    appendLabeled(nullptr,gConnection[row]);
    appendLabeled(nullptr,gArea[row]);
    NavigationContext::Append(speech,row,7);

    if (speech.empty() || (!force && speech==gLastSummary[row])) return;
    gLastSummary[row]=speech;
    T7Speech::SayInterrupt(speech.c_str());
}

bool HandleRenderer(uintptr_t callerRva,
                    const char* path,
                    const char* text) {
    std::wstring value=NativeText(text);

    if (callerRva==RVA_TITLE1_RENDER_RETURN && path && strcmp(path,"$Title1")==0) {
        if (!value.empty()) gTitle1=value;
        return true;
    }
    if (callerRva==RVA_TITLE2_RENDER_RETURN && path && strcmp(path,"$Title2")==0) {
        if (!value.empty()) gTitle2=value;
        return true;
    }
    if (callerRva==RVA_SORTNAME_RENDER_RETURN && path && strcmp(path,"$SortName")==0) {
        if (!value.empty()) gSortName=value;
        return true;
    }
    if (callerRva==RVA_SORTVALUENAME_RENDER_RETURN && path && strcmp(path,"$SortValueName")==0) {
        if (!value.empty()) gSortValueName=value;
        return true;
    }
    const uintptr_t sortReturns[5]={RVA_SORTVALUE0_RENDER_RETURN,RVA_SORTVALUE1_RENDER_RETURN,
                                    RVA_SORTVALUE2_RENDER_RETURN,RVA_SORTVALUE3_RENDER_RETURN,
                                    RVA_SORTVALUE4_RENDER_RETURN};
    const char* sortPaths[5]={"$SortValue0","$SortValue1","$SortValue2","$SortValue3","$SortValue4"};
    for (int i=0;i<5;++i) {
        if (callerRva==sortReturns[i] && path && strcmp(path,sortPaths[i])==0) {
            if (!value.empty()) gSortValue[i]=value;
            if (i==4) SpeakHeaderSummary();
            return true;
        }
    }

    if (callerRva==RVA_ELIMINATION_RENDER_RETURN) {
        int row=ParseIndexedPath(path,"$Elimination%d%c");
        if (row<0) return false;
        if (!value.empty()) gElimination[row]=value;
        return true;
    }

    if (callerRva==RVA_LANGUAGE_RENDER_RETURN) {
        int row=ParseIndexedPath(path,"$Language%d%c");
        if (row<0) return false;
        if (!value.empty()) gLanguage[row]=value;
        // Row builders refresh all seven panels. Speak only the one Tekken's
        // native cursor marks as selected; otherwise NVDA would read all rows.
        if (gSelection.IsSelected(row)) SpeakSummary(row,false);
        return true;
    }

    return false;
}

bool HandleText(uintptr_t callerRva,
                const char* path,
                const char* text) {
    const char* fmt=nullptr;
    std::wstring* bucket=nullptr;
    if (callerRva==RVA_RULE_SETTER_RETURN) {
        fmt="$Rule%d%c"; bucket=gRule;
    } else if (callerRva==RVA_BATTLETIME_SETTER_RETURN) {
        fmt="$BattleTime%d%c"; bucket=gBattleTime;
    } else if (callerRva==RVA_REWARD_SETTER_RETURN) {
        fmt="$Reward%d%c"; bucket=gReward;
    } else if (callerRva==RVA_PLAYERNAME_SETTER_RETURN) {
        fmt="$PlayerName%d%c"; bucket=gPlayerName;
    } else {
        return false;
    }

    int row=ParseIndexedPath(path,fmt);
    if (row<0) return false;

    std::wstring value=(callerRva==RVA_PLAYERNAME_SETTER_RETURN)
        ? OnlinePlayerText::RawName(text)
        : NativeText(text);
    if (!value.empty()) bucket[row]=value;
    return true;
}

bool HandleCustomName(uintptr_t callerRva,
                      const char* path,
                      const char* text) {
    if (callerRva!=RVA_SESSIONNAME_CUSTOM_RETURN)
        return false;

    int row=ParseIndexedPath(path,"$SessionName%d%c");
    if (row<0)
        return false;

    // SessionName is user-entered room text, not a localization key.
    // Keep it on the custom-name path and never resolve it as rnkm_/menu_* data.
    std::wstring value=T7Loc::ToWide(text ? text : "");
    if (!value.empty())
        gSessionName[row]=value;
    return true;
}

template<class T>
static bool SafeRead(const void* address,T& value) {
    if(!address) return false;
    SIZE_T got=0;
    return ReadProcessMemory(GetCurrentProcess(),address,&value,sizeof(T),&got)!=0 &&
           got==sizeof(T);
}

static bool CacheSelectedNativeMeta(void* self,int visibleRow) {
    if(!self || visibleRow<0 || visibleRow>6) return false;

    // Clear first so a transient invalid object cannot leak metadata from the
    // previous session into the newly selected Tournament row.
    gConnection[visibleRow].clear();
    gArea[visibleRow].clear();

    const BYTE* base=reinterpret_cast<const BYTE*>(self);
    void* movie=nullptr;
    int count=0;
    int selectedRecord=-1;
    const BYTE* records=nullptr;
    if(!SafeRead(base+0x20,movie) || !SafeRead(base+0x480,count) ||
       !SafeRead(base+0x484,selectedRecord) || !SafeRead(base+0x510,records))
        return false;
    if(!movie || !records || count<=0 || count>1024 ||
       selectedRecord<0 || selectedRecord>=count)
        return false;

    // Native proof from tekken.zip:
    // - 0x004F07C4 uses self+0x484 directly as the selected record index;
    // - records are self+0x510 with stride 0xE0;
    // - 0x004F2D87 reads connection at record+0x28 (0..5);
    // - 0x004F378B reads area at record+0xA8 (1..8).
    const BYTE* rec=records+(size_t)selectedRecord*0xE0;
    int connection=-1;
    int area=-1;
    const bool haveConnection=SafeRead(rec+0x28,connection);
    const bool haveArea=SafeRead(rec+0xA8,area);
    if(haveConnection)
        gConnection[visibleRow]=LobbyReader::ConnectionText(connection);
    if(haveArea)
        gArea[visibleRow]=LobbyReader::AreaText(area);
    return !gConnection[visibleRow].empty() || !gArea[visibleRow].empty();
}

static void __fastcall CursorDetour(void* self,int selectedPanel) {
    gCursorOriginal(self,selectedPanel);
    const uintptr_t owner=(uintptr_t)self;
    if (owner && owner!=gCursorOwner) {
        gCursorOwner=owner;
        gSelection.Reset();
        gLastHeaderSummary.clear();
        for (auto& v:gLastSummary) v.clear();
        for (auto& v:gConnection) v.clear();
        for (auto& v:gArea) v.clear();
    }
    // Refresh icon-only metadata on every native cursor callback. This matters
    // when the absolute Tournament record changes while the visible cursor
    // stays on the same edge row during scrolling.
    CacheSelectedNativeMeta(self,selectedPanel);
    const bool changed=gSelection.Select(selectedPanel);
    // The absolute record or its icons may change at an unchanged visible row.
    // Compare the complete refreshed speech, not only the visible cursor index.
    if (gSelection.selected>=0)
        SpeakSummary(gSelection.selected,changed);
}

bool Install() {
    // VA 0x1404F02B0: four complete 5-byte MOV instructions.
    // No relative operands are copied into the trampoline.
    static const BYTE expected[20]={
        0x48,0x89,0x5C,0x24,0x08,
        0x48,0x89,0x6C,0x24,0x10,
        0x48,0x89,0x74,0x24,0x18,
        0x48,0x89,0x7C,0x24,0x20
    };
    if(!Patch::Install(gCursorHook,RVA_CURSOR,(void*)&CursorDetour,expected,20))
        return false;
    gCursorOriginal=reinterpret_cast<CursorFn>(gCursorHook.trampoline);
    return true;
}

void ResetSpeechCache() {
    gSelection.Reset();
    gCursorOwner=0;
    gTitle1.clear();
    gTitle2.clear();
    gSortName.clear();
    gSortValueName.clear();
    for (auto& value:gSortValue) value.clear();
    gLastHeaderSummary.clear();
    for (int i=0;i<7;++i) {
        gSessionName[i].clear();
        gElimination[i].clear();
        gRule[i].clear();
        gBattleTime[i].clear();
        gReward[i].clear();
        gPlayerName[i].clear();
        gLanguage[i].clear();
        gConnection[i].clear();
        gArea[i].clear();
        gLastSummary[i].clear();
    }
}

}

// ============================================================
// V188 SAFE: Online Tournament Single/Double — native TournamentName
// ============================================================
namespace OnlineTournamentBracketTitleAccessibility {

// No new hook.
// Exact constructor in this EXE:
//   self+0x60 -> "$TournamentName"
// The native writer at 0x004E94C0 has a branch that passes this exact
// field through the already-hooked shared renderer 0x004570E0.
// Exact renderer return RVA: 0x004E94F8.
// Collected_UI confirms the Single/Double tournament title area exposes
// the real DT_Title field. V188 speaks only the game's supplied value.
constexpr uintptr_t RVA_TOURNAMENT_NAME_RENDER_RETURN=0x004E94F8;

static std::wstring gLastTournamentName;

bool HandleRenderer(uintptr_t callerRva,
                    const char* path,
                    const char* text) {
    if (callerRva!=RVA_TOURNAMENT_NAME_RENDER_RETURN ||
        !path || strcmp(path,"$TournamentName")!=0)
        return false;

    if (!text || !*text)
        return true;

    std::wstring value=T7Loc::Resolve(text);
    if (value.empty())
        value=T7Loc::ToWide(text);
    if (value.empty() || value==gLastTournamentName)
        return true;

    gLastTournamentName=value;
    T7Speech::Say(value.c_str());
    return true;
}

void ResetSpeechCache() {
    gLastTournamentName.clear();
}

}

// ============================================================
// V187 SAFE: Online Tournament Single/Double — native Timer
// ============================================================
namespace OnlineTournamentBracketTimerAccessibility {

// Triple-source proof:
// Collected_UI:
//   SW_UI_OnlineTournament_Single / Double -> DT_Timer
// tkdata.bin:
//   ...DT_Timer -> $Timer
//   ...DT_Timer_Glow... -> $TimerGlow
// Exact EXE:
//   self+0x70 -> $Timer
//   self+0x78 -> $TimerGlow
// Native writer calls the already-hooked setter 0x00458250.
// Exact non-glow return RVA is 0x004E9454.

constexpr uintptr_t RVA_TIMER_SETTER_RETURN=0x004E9454;

static std::wstring gLastTimer;

bool HandleText(uintptr_t callerRva,
                const char* path,
                const char* text) {
    if (callerRva!=RVA_TIMER_SETTER_RETURN ||
        !path || strcmp(path,"$Timer")!=0)
        return false;

    if (!text || !*text)
        return true;

    std::wstring value=T7Loc::ToWide(text);
    if (value.empty() || value==gLastTimer)
        return true;

    gLastTimer=value;
    T7Speech::Say(value.c_str());
    return true;
}

void ResetSpeechCache() {
    gLastTimer.clear();
}

}

namespace OnlineTournamentBracketPlayersAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
bool HandleText(uintptr_t callerRva,const char* path,const char* text);
void ResetSpeechCache();
}
namespace OnlineTournamentBracketAcqRoundAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
bool HandleText(uintptr_t callerRva,const char* path,const char* text);
void ResetSpeechCache();
}
namespace OnlineTournamentBracketRoundsAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
void ResetSpeechCache();
}
namespace OptionsLicenseAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
bool HandleText(uintptr_t callerRva,const char* path,const char* text);
void ResetSpeechCache();
}
namespace PlayerMatchCreateSessionAccessibility {
bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text);
bool HandleText(uintptr_t callerRva,const char* path,const char* text);
bool HandleState(uintptr_t callerRva,const char* path,const char* state);
bool InstallCursorHook();
void ResetSpeechCache();
}

// ============================================================
// Main Menu
// ============================================================
namespace MainMenu {
constexpr uintptr_t RVA_HOOK=0x004CE3D0;

using Fn=void(__fastcall*)(void*,int);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static ScreenOwnerCache::Selection gSelectionCache;

// Exact top-level localization-key order recovered from this EXE.
// The SWF has 14 technical Main slots, but this build's real top-level
// menu table contains 11 entries.
static const char* kKeys[11]={
    "story_menu_132",          // The Mishima Saga
    "menu_main_12",            // Online
    "menu_main_19",            // Offline
    "S3_002_rep_000",          // My Replays & Tips
    "menu_main_26",            // Customization
    "menu_main_30",            // Gallery
    "menu_main_32",            // Options
    "menu_main_31",            // Player Information
    "menu_main_35",            // Store
    "DLC_001_minigame_096",    // Ultimate Tekken Bowl
    "menu_main_37"             // Quit the game
};

static const wchar_t* kFallback[11]={
    T7_TEXT(L"The Mishima Saga",L"Saga rodu Mishima"),
    T7_TEXT(L"Online",L"Gra sieciowa"),
    T7_TEXT(L"Offline",L"Gra lokalna"),
    T7_TEXT(L"My Replays & Tips",L"Moje powtórki i wskazówki"),
    T7_TEXT(L"Customization",L"Personalizacja"),
    T7_TEXT(L"Gallery",L"Galeria"),
    T7_TEXT(L"Options",L"Ustawienia"),
    T7_TEXT(L"Player Information",L"Informacje o graczu"),
    T7_TEXT(L"Store",L"Sklep"),
    L"Ultimate Tekken Bowl",
    T7_TEXT(L"Quit the game",L"Zakończ grę")
};

static void __fastcall Detour(void* self,int selectedIndex) {
    gOriginal(self,selectedIndex);

    if (selectedIndex<0 || selectedIndex>=11) return;
    if (!gSelectionCache.Accept((uintptr_t)self,selectedIndex)) return;

    // V3.20.13 SAFE: arm/disarm the Online VS opponent cache only from
    // the native top-level Online transition. Online record readers can also
    // arm it later, so Quick Match remains safe if this transition is missed.
    if (selectedIndex==1) OnlineVersusLoadingReader::EnterOnline(GetTickCount64());
    else OnlineVersusLoadingReader::Reset();

    // V75 SAFE: this is a real transition of Tekken 7's native
    // top-level selected index, not an input/click heuristic.
    if (selectedIndex==1) {
        OnlineRootMenu::ResetSpeechCache();
        OnlineSubMenu::ResetSpeechCache();
        PlayerMatchSessionList::ResetRankedSpeechCache();
        PlayerMatchSessionList::ResetCharacterSelectSpeechCache();
        PlayerMatchSessionList::ResetFlowSpeechCache();
        PlayerMatchSessionRoomExtraAccessibility::ResetSpeechCache();
        PlayerInformation::ResetRankedSpeechCache();
        PlayingStatsPanelValuesAccessibility::ResetSpeechCache();
        PlayingStatsStageAccessibility::ResetSpeechCache();
        ProfileRankListAccessibility::ResetSpeechCache();
        LargeNativeOptionBatchAccessibility::ResetSpeechCache();
        ResidualExactNativeBatchAccessibility::ResetSpeechCache();
        OnlineTournamentReliabilityBatchAccessibility::ResetSpeechCache();
        ControllerAndViewerHelpHugeAccessibility::ResetSpeechCache();
        CustomizationInputHugeAccessibility::ResetSpeechCache();
        V248VeryHugeCurrentOnlyAccessibility::ResetSpeechCache();
        OnlineTournamentCongratulationsAccessibility::ResetSpeechCache();
        OnlineTournamentResultAccessibility::ResetSpeechCache();
        OnlineTournamentCreateAccessibility::ResetSpeechCache();
        OnlineTournamentExchangeAccessibility::ResetSpeechCache();
        OnlineTournamentObiAccessibility::ResetSpeechCache();
        OnlineTournamentBracketPrizeAccessibility::ResetSpeechCache();
        OnlineTournamentBracketTimerAccessibility::ResetSpeechCache();
        OnlineTournamentBracketTitleAccessibility::ResetSpeechCache();
        OnlineTournamentSessionListAccessibility::ResetSpeechCache();
    NativeOptionCommandAccessibility::ResetSpeechCache();
        OnlineTournamentBracketPlayersAccessibility::ResetSpeechCache();
        OnlineTournamentBracketAcqRoundAccessibility::ResetSpeechCache();
        OnlineTournamentBracketRoundsAccessibility::ResetSpeechCache();
        PlayerMatchCreateSessionAccessibility::ResetSpeechCache();
        PlayerMatchSearchOptionsAccessibility::ResetSpeechCache();
    } else if (selectedIndex==2) {
        PlayerMatchSessionList::ResetCharacterSelectSpeechCache();
    } else if (selectedIndex==3) {
        ReplaySelectAccessibility::ResetSpeechCache();
    } else if (selectedIndex==4) {
        PlayerInformation::ResetRankedSpeechCache();
        CharacterCustomizeRarity::ResetSpeechCache();
    } else if (selectedIndex==5) {
        GallerySelection::ResetSpeechCache();
        PlayerMatchSessionList::ResetGallerySharedSpeechCache();
    } else if (selectedIndex==6) {
        GraphicsOptions::ResetSpeechCache();
        SoundOptions::ResetSpeechCache();
        GameOptions::ResetSpeechCache();
        ControllerSetupAccessibility::ResetSpeechCache();
        ButtonMappingAccessibility::ResetSpeechCache();
        OptionsLicenseAccessibility::ResetSpeechCache();
    }

    std::wstring text=T7Loc::Resolve(kKeys[selectedIndex]);
    if (text.empty()) text=kFallback[selectedIndex];
    if (!text.empty()) {
        NavigationContext::Append(text,selectedIndex,11);
        T7Speech::SayInterrupt(text.c_str());
    }
}

static bool Install() {
    // Exact prologue:
    // 48 89 5C 24 08
    // 48 89 6C 24 18
    // 48 89 74 24 20
    // 15 complete bytes; no RIP-relative instruction.
    static const BYTE expected[15]={
        0x48,0x89,0x5C,0x24,0x08,
        0x48,0x89,0x6C,0x24,0x18,
        0x48,0x89,0x74,0x24,0x20
    };
    if (!Patch::Install(gHook,RVA_HOOK,(void*)&Detour,expected,15))
        return false;
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// Offline submenu inside SwfMainMenu
// ============================================================
namespace OfflineMenu {
constexpr uintptr_t RVA_HOOK=0x004CE5B0;
constexpr size_t OFF_MODE=0x4B4;

using Fn=void(__fastcall*)(void*,int);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static ScreenOwnerCache::ModeSelection gSelectionCache;

static const char* kOfflineKeys[4]={
    "menu_main_21",
    "menu_main_22",
    "menu_main_23",
    "menu_main_24"
};

// V78 SAFE: exact Options submenu table from this Tekken 7 EXE.
// Native SwfMainMenu state table maps top-level Options (index 6)
// to state/mode 7. The native setup branch for mode 7 creates
// exactly 8 submenu entries with these localization keys.
static const char* kOptionsKeys[8]={
    "opt_menu_00",
    "opt_menu_18",
    "opt_menu_26",
    "opt_menu_192",
    "opt_menu_47",
    "opt_menu_118",
    "opt_menu_138",
    "opt_menu_139"
};

// V252 CURRENT-SOURCE GLOBAL ACCESSIBILITY:
// exact additional SwfMainMenu branches from the current EXE setup switch.
// mode 4 creates exactly two native rows: menu_main_27, menu_main_28.
// mode 10 creates exactly two native rows: menu_main_36, menu_main_80.
// Reuses the existing RVA 0x004CE5B0 cursor hook; no new hook.
static const char* kMode4Keys[2]={
    "menu_main_27",
    "menu_main_28"
};

static const char* kMode10Keys[2]={
    "menu_main_36",
    "menu_main_80"
};

static void __fastcall Detour(void* self,int selectedIndex) {
    gOriginal(self,selectedIndex);
    if (!self) return;

    int mode=*reinterpret_cast<int*>((BYTE*)self+OFF_MODE);

    // The same proven native SwfMainMenu submenu renderer is used by
    // multiple top-level categories. Current-EXE proof now covers
    // modes 2, 4, 7 and 10.
    if (mode!=2 && mode!=4 && mode!=7 && mode!=10) {
        gSelectionCache.Reset();
        return;
    }

    const char* key=nullptr;
    if (mode==2) {
        if (selectedIndex<0 || selectedIndex>=4) return;
        key=kOfflineKeys[selectedIndex];
    } else if (mode==4) {
        if (selectedIndex<0 || selectedIndex>=2) return;
        key=kMode4Keys[selectedIndex];
    } else if (mode==7) {
        if (selectedIndex<0 || selectedIndex>=8) return;
        key=kOptionsKeys[selectedIndex];
    } else if (mode==10) {
        if (selectedIndex<0 || selectedIndex>=2) return;
        key=kMode10Keys[selectedIndex];
    }

    if (!gSelectionCache.Accept((uintptr_t)self,mode,selectedIndex)) return;

    std::wstring spoken=T7Loc::Resolve(key);
    if (spoken.empty()) spoken=T7Loc::ToWide(key);

    // V113 SAFE: the eighth native Options entry (opt_menu_139) maps,
    // through SwfMainMenu's own mode-7 state table, to state 15.
    // The native state-specific help/description table maps state 15
    // to localization key opt_menu_101.  Speak the game's resolved
    // text directly; do not invent a semantic label for either key.
    if (mode==7 && selectedIndex==7) {
        std::wstring nativeStateText=T7Loc::Resolve("opt_menu_101");
        if (nativeStateText.empty())
            nativeStateText=T7Loc::ToWide("opt_menu_101");

        if (!nativeStateText.empty() && nativeStateText!=spoken) {
            if (!spoken.empty())
                spoken+=L". ";
            spoken+=nativeStateText;
        }
    }

    std::wstring speech=spoken;
    const int nativeCount=(mode==2?4:(mode==7?8:2));
    NavigationContext::Append(speech,selectedIndex,nativeCount);
    T7Speech::SayInterrupt(speech.c_str());
}

static bool Install() {
    static const BYTE expected[15]={
        0x48,0x89,0x5C,0x24,0x08,
        0x48,0x89,0x6C,0x24,0x18,
        0x48,0x89,0x74,0x24,0x20
    };
    if (!Patch::Install(gHook,RVA_HOOK,(void*)&Detour,expected,15))
        return false;
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}

// ============================================================
// Online root menu
// ============================================================
// V81 SAFE: Online SetOption — native selected row + value
// ============================================================
// V94 SAFE: Player Match -> Create Session
// Native SW_UI_Online_SetOption branch, no new hook.
// ============================================================
namespace PlayerMatchCreateSessionAccessibility {

// Exact Create Session branch in this EXE:
//   $Title1  <- "menu_main_15"   renderer return 0x004E5277
//   $Title2  <- "session_msg_000" renderer return 0x004E529E
//   $PanelName0..9                renderer return 0x004E535A
//   $Button  <- "session_msg_004" renderer return 0x004E53C5
//
// Native value helper formats "$PanelValue%d" and uses either:
//   shared setter   0x00458250 -> return 0x004E34FD
//   shared renderer 0x004570E0 -> return 0x004E351E
//
// During native initialization the game populates all values and then
// explicitly sets self+0x1CC = 0 before calling its cursor routine.
// Therefore panel 0 is the native initial selection. V94 only uses this
// proven initialization fact; it does not count clicks or infer input.

constexpr uintptr_t RVA_TITLE1_RENDER_RETURN=0x004E5277;
constexpr uintptr_t RVA_TITLE2_RENDER_RETURN=0x004E529E;
constexpr uintptr_t RVA_PANEL_NAME_RENDER_RETURN=0x004E535A;
constexpr uintptr_t RVA_BUTTON_RENDER_RETURN=0x004E53C5;
constexpr uintptr_t RVA_VALUE_SETTER_RETURN=0x004E34FD;
constexpr uintptr_t RVA_VALUE_RENDER_RETURN=0x004E351E;
// V245: native option-selection state update inside the same
// SW_UI_Online_SetOption class. The selected entry receives the native
// Blue state; non-selected entries receive White.
constexpr uintptr_t RVA_SELECTED_STATE_RETURN=0x004E3483;

// V247: exact native Create Session navigation handler.
// It updates self+0x1CC from the game's own navigation input.
constexpr uintptr_t RVA_CURSOR_HANDLER=0x004E45F0;
constexpr size_t OFF_SELECTED_INDEX=0x1CC;
using CursorFn=void(__fastcall*)(void* self,void* input);
static CursorFn gCursorOriginal=nullptr;
static Patch::Hook gCursorHook;

static bool gActive=false;
static bool gInitialPopulationDone=false;
static bool gInitialSpoken=false;
static bool gSeenValue[10]={};
static int gSeenCount=0;
static std::wstring gTitle;
static std::wstring gTitle1;
static std::wstring gTitle2;
static std::wstring gNames[10];
static std::wstring gValues[10];
static std::wstring gButton;
static std::wstring gLastSpeech;
static int gLastSelected=-1;

static std::wstring NativeText(const char* text) {
    if (!text || !*text)
        return L"";

    // This helper is used for proven localization keys on the License screen.
    // Avoid speaking internal keys such as opt_menu_138 if localization is not ready.
    return T7Loc::Resolve(text);
}

static int ParseIndexed(const char* path,const char* fmt) {
    if (!path) return -1;
    int n=-1;
    char tail=0;
    if (sscanf_s(path,fmt,&n,&tail,1)!=1)
        return -1;
    return (n>=0 && n<10) ? n : -1;
}

static void SpeakRow(int index,bool includeTitle) {
    if (index<0 || index>=11)
        return;

    // Native Create Session setup stores 11 selectable entries:
    // Panel0..Panel9 followed by the native $Button at index 10.
    if (index==10) {
        if (gButton.empty())
            return;

        std::wstring speech=gButton;
        NavigationContext::Append(speech,index,11);
        if (speech==gLastSpeech)
            return;

        gLastSpeech=speech;
        T7Speech::Say(speech.c_str());
        return;
    }

    if (gNames[index].empty())
        return;

    std::wstring speech;
    if (includeTitle && !gTitle.empty()) {
        speech=gTitle;
        speech+=L". ";
    }

    speech+=gNames[index];

    if (!gValues[index].empty()) {
        speech+=L", ";
        speech+=gValues[index];
    }

    NavigationContext::Append(speech,index,11);

    if (speech.empty() || speech==gLastSpeech)
        return;

    gLastSpeech=speech;
    T7Speech::Say(speech.c_str());
}

static bool HandleValue(uintptr_t callerRva,const char* path,const char* text) {
    if (!gActive)
        return false;

    if (callerRva!=RVA_VALUE_SETTER_RETURN &&
        callerRva!=RVA_VALUE_RENDER_RETURN)
        return false;

    int index=ParseIndexed(path,"$PanelValue%d%c");
    if (index<0)
        return false;

    gValues[index]=NativeText(text);

    // Initial native population touches every panel. Do not flood NVDA.
    if (!gInitialPopulationDone) {
        if (!gSeenValue[index]) {
            gSeenValue[index]=true;
            ++gSeenCount;
        }

        // The executable explicitly initializes the cursor to panel 0.
        // V95 waits for the exact native $Button render when possible so
        // entry is announced as one coherent message instead of several
        // NVDA interruptions. Keep a fallback once all values are loaded.
        if (gSeenCount>=10) {
            gInitialPopulationDone=true;

            if (!gInitialSpoken) {
                std::wstring speech;
                if (!gTitle.empty()) {
                    speech=gTitle;
                    speech+=L". ";
                }

                if (!gNames[0].empty()) {
                    speech+=gNames[0];
                }

                if (!gValues[0].empty()) {
                    if (!speech.empty()) speech+=L", ";
                    speech+=gValues[0];
                }

                NavigationContext::Append(speech,0,11);

                if (!gButton.empty()) {
                    if (!speech.empty()) speech+=L". ";
                    speech+=gButton;
                }

                if (!speech.empty() && speech!=gLastSpeech) {
                    gLastSpeech=speech;
                    T7Speech::Say(speech.c_str());
                }
                gInitialSpoken=true;
            }
        }

        return true;
    }

    // V261: a refresh may populate unselected or dependent fields.
    // The end of the native input handler speaks the final selected row.
    return true;
}

static int ParsePanelPath(const char* path) {
    if (!path) return -1;
    const char* p=strstr(path,"Panel");
    if (!p) return -1;
    int n=-1;
    if (sscanf_s(p,"Panel%d",&n)!=1)
        return -1;
    return (n>=0 && n<10) ? n : -1;
}

bool HandleState(uintptr_t callerRva,const char* path,const char* state) {
    if (!gActive || callerRva!=RVA_SELECTED_STATE_RETURN || !state)
        return false;

    int index=ParsePanelPath(path);
    if (index<0)
        return false;

    // Exact native branch: Blue is chosen by CMOVE for the selected row;
    // White is the non-selected state.
    if (strcmp(state,"Blue")!=0)
        return true;

    // V247.2: do not speak from this state callback.
    // The true cursor hook owns navigation speech now, preventing
    // duplicate/looped announcements from multiple native callbacks.
    return true;
}

static void __fastcall CursorDetour(void* self,void* input) {
    // Both Player Match search setup modes use this same per-frame handler.
    // The former 0x510E10 hook observed session results, not setup options.
    const bool search=PlayerMatchSearchOptionsAccessibility::IsSearchMode(self);
    gCursorOriginal(self,input);
    if (search) {
        PlayerMatchSearchOptionsAccessibility::ObserveCursor(self);
        return;
    }
    if (!self || !gActive)
        return;

    int index=*reinterpret_cast<int*>((BYTE*)self+OFF_SELECTED_INDEX);
    if (index<0 || index>=11)
        return;

    // V247.2: this native handler can run repeatedly while the cursor
    // remains on the same row. Speak only on a real selection change.
    if (*reinterpret_cast<int*>((BYTE*)self+0x1C4)!=11)return;
    if (index!=gLastSelected) {
        gLastSelected=index;
        gLastSpeech.clear();
    }
    // SpeakRow deduplicates unchanged values, including repeated frames.
    SpeakRow(index,false);
}

bool InstallCursorHook() {
    static const BYTE expected[15]={
        0x40,0x53,
        0x56,
        0x48,0x83,0xEC,0x38,
        0x48,0x8B,0xF2,
        0x4C,0x89,0x74,0x24,0x30
    };
    if (!Patch::Install(gCursorHook,RVA_CURSOR_HANDLER,
                       (void*)&CursorDetour,expected,15))
        return false;
    gCursorOriginal=reinterpret_cast<CursorFn>(gCursorHook.trampoline);
    return true;
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text) {
    if (!path)
        return false;

    // V182 SAFE: keep the native primary title instead of discarding it.
    // Native order is Title1 first, then Title2. Title1 uniquely carries
    // menu_main_15 for this Create Session branch.
    if (callerRva==RVA_TITLE1_RENDER_RETURN &&
        strcmp(path,"$Title1")==0) {
        if (!text || strcmp(text,"menu_main_15")!=0)
            return false;

        ResetSpeechCache();
        gTitle1=NativeText(text);
        return true;
    }

    if (callerRva==RVA_TITLE2_RENDER_RETURN &&
        strcmp(path,"$Title2")==0) {

        // Exact Create Session branch discriminator from this EXE.
        if (!text || strcmp(text,"session_msg_000")!=0)
            return false;

        gActive=true;
        gTitle2=NativeText(text);

        gTitle=gTitle1;
        if (!gTitle2.empty()) {
            if (!gTitle.empty()) gTitle+=L". ";
            gTitle+=gTitle2;
        }
        return true;
    }

    if (!gActive)
        return false;

    if (callerRva==RVA_PANEL_NAME_RENDER_RETURN) {
        int index=ParseIndexed(path,"$PanelName%d%c");
        if (index>=0) {
            gNames[index]=NativeText(text);
            return true;
        }
    }

    if (callerRva==RVA_BUTTON_RENDER_RETURN &&
        strcmp(path,"$Button")==0) {
        gButton=NativeText(text);

        // V95 SAFE: $Button is the final proven fixed text field of the
        // exact Create Session branch. At this point the native title and
        // PanelName0..9 population have already completed.
        // Speak one coherent entry summary using the EXE-proven initial
        // selection (panel 0), plus the native action button.
        // V96 SAFE: the fixed button can be rendered before the native
        // PanelValue0..9 population has finished. Cache it here, but do
        // not consume the one-shot initial announcement until all ten
        // native values are known. This prevents Panel0 from being spoken
        // without its actual game value.
        if (gInitialPopulationDone &&
            !gInitialSpoken && !gNames[0].empty()) {
            std::wstring speech;
            if (!gTitle.empty()) {
                speech=gTitle;
                speech+=L". ";
            }

            speech+=gNames[0];

            if (!gValues[0].empty()) {
                speech+=L", ";
                speech+=gValues[0];
            }

            NavigationContext::Append(speech,0,11);

            if (!gButton.empty()) {
                speech+=L". ";
                speech+=gButton;
            }

            if (!speech.empty() && speech!=gLastSpeech) {
                gLastSpeech=speech;
                T7Speech::Say(speech.c_str());
            }
            gInitialSpoken=true;
        }

        return true;
    }

    return HandleValue(callerRva,path,text);
}

bool HandleText(uintptr_t callerRva,const char* path,const char* text) {
    return HandleValue(callerRva,path,text);
}

void ResetSpeechCache() {
    gActive=false;
    gInitialPopulationDone=false;
    gInitialSpoken=false;
    gSeenCount=0;
    gTitle.clear();
    gTitle1.clear();
    gTitle2.clear();
    gButton.clear();
    gLastSpeech.clear();
    gLastSelected=-1;

    for (int i=0;i<10;i++) {
        gSeenValue[i]=false;
        gNames[i].clear();
        gValues[i].clear();
    }
}

}

// ============================================================
// V91 SAFE: Online Tournament Exchange — native dialog text
// ============================================================
namespace OnlineTournamentExchangeAccessibility {

// No new hook. Reuses the already-installed shared renderer 0x004570E0.
//
// Exact SwfOnlineTournamentExchange native field storage:
//   self+0x3F0 -> $Message
//   self+0x3F8 -> $Message2
//   self+0x400 -> $Button1
//   self+0x408 -> $Button2
//   self+0x410 -> $Button3
//
// Exact existing-renderer return RVAs proven in this EXE:
//   $Button1: 0x004EB399
//   $Button2: 0x004EB3C3
//   $Button3: 0x004EB3ED
//   $Message: 0x004EB4DF
//   $Message: 0x004EAB82
//   $Message: 0x004EAF27
//   $Message2:0x004EB7F5
//
// Additional render paths in the same class can use helper functions,
// but V91 intentionally accepts only the exact native fields above.

static std::wstring gMessage;
static std::wstring gMessage2;
static std::wstring gButtons[3];
static std::wstring gLastSpeech;
static std::wstring gPlayerNames[8];
static std::wstring gLastPlayerSpeech;

static std::wstring NativeText(const char* text) {
    if (!text || !*text)
        return L"";

    // This exact field carries the localization key opt_menu_138.
    // Do not expose the internal key if the native resolver is unavailable.
    return T7Loc::Resolve(text);
}

static void SpeakCurrent(const std::wstring& primary) {
    if (primary.empty())
        return;

    std::wstring speech;
    speech+=primary;

    // Append the game-rendered button labels already available for this
    // dialog. Do not invent button meanings or ordering beyond the exact
    // $Button1/$Button2/$Button3 fields.
    bool haveButton=false;
    for (int i=0;i<3;i++) {
        if (gButtons[i].empty())
            continue;
        if (!speech.empty()) speech+= haveButton ? L", " : L". ";
        speech+=gButtons[i];
        haveButton=true;
    }

    if (speech==gLastSpeech)
        return;

    gLastSpeech=speech;
    T7Speech::Say(speech.c_str());
}

static int ParsePlayerNameIndex(const char* path) {
    if (!path) return -1;
    int n=-1;
    char tail=0;
    if (sscanf_s(path,"$PlayerName%d%c",&n,&tail,1)!=1)
        return -1;
    return (n>=1 && n<=8) ? (n-1) : -1;
}

static bool CacheAndSpeakPlayerName(uintptr_t callerRva,
                                    const char* path,
                                    const char* text) {
    // Exact native SwfOnlineTournamentExchange player-name update helper:
    //   renderer 0x004570E0 -> return 0x004EB8C0
    //   setter   0x00458250 -> return 0x004EB8E4
    if (callerRva!=0x004EB8C0 && callerRva!=0x004EB8E4)
        return false;

    int index=ParsePlayerNameIndex(path);
    if (index<0)
        return false;

    // $PlayerName is already the final account name in the native helper.
    // Resolving it as a localization id can turn a nickname into an internal
    // key such as online_other_083.
    std::wstring value=OnlinePlayerText::RawName(text);

    // Ignore the native empty placeholder used while the dialog is built.
    if (value.empty() || value==L"-") {
        gPlayerNames[index]=value;
        return true;
    }

    gPlayerNames[index]=value;

    // Position comes from the exact native field name ($PlayerName1..8),
    // not from click/input counting.
    std::wstring speech=value;

    if (speech!=gLastPlayerSpeech) {
        gLastPlayerSpeech=speech;
        T7Speech::Say(speech.c_str());
    }

    return true;
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text) {
    if (!path)
        return false;

    // V93: the native helper may choose renderer or setter depending on
    // its own boolean. Handle the renderer branch here.
    if (CacheAndSpeakPlayerName(callerRva,path,text))
        return true;

    if (callerRva==0x004EB399 && strcmp(path,"$Button1")==0) {
        gButtons[0]=NativeText(text);
        return true;
    }

    if (callerRva==0x004EB3C3 && strcmp(path,"$Button2")==0) {
        gButtons[1]=NativeText(text);
        return true;
    }

    if (callerRva==0x004EB3ED && strcmp(path,"$Button3")==0) {
        gButtons[2]=NativeText(text);
        return true;
    }

    if ((callerRva==0x004EB4DF ||
         callerRva==0x004EAB82 ||
         callerRva==0x004EAF27) &&
        strcmp(path,"$Message")==0) {

        gMessage=NativeText(text);
        SpeakCurrent(gMessage);
        return true;
    }

    if (callerRva==0x004EB7F5 && strcmp(path,"$Message2")==0) {
        gMessage2=NativeText(text);
        SpeakCurrent(gMessage2);
        return true;
    }

    return false;
}

bool HandleText(uintptr_t callerRva,const char* path,const char* text) {
    // V93: setter branch of the same exact native player-name helper.
    return CacheAndSpeakPlayerName(callerRva,path,text);
}

void ResetSpeechCache() {
    gMessage.clear();
    gMessage2.clear();
    for (auto& s:gButtons)
        s.clear();
    for (auto& s:gPlayerNames)
        s.clear();
    gLastSpeech.clear();
    gLastPlayerSpeech.clear();
}

}

// ============================================================
// V102 SAFE: Online Tournament Obi — native call/start text
// ============================================================
namespace OnlineTournamentObiAccessibility {

constexpr uintptr_t RVA_COMMON_RENDER_RETURN=0x004EBE91;
constexpr uintptr_t RVA_COMMON_SETTER_RETURN=0x004EBEBC;
constexpr uintptr_t RVA_COMMON_ADD_SETTER_RETURN=0x004EBEEC;
constexpr uintptr_t RVA_START_RENDER_RETURN=0x004EBF21;
constexpr uintptr_t RVA_ADD_RENDER_RETURN=0x004EBF4B;

// V103 SAFE: native numeric Fight Money writer 0x1404EBF60
// stores the formatted value to self+0xA0 -> "$FightMoney"
// through the already-hooked shared setter 0x140458250.
constexpr uintptr_t RVA_FIGHT_MONEY_SETTER_RETURN=0x004EBFD6;

static std::wstring gCommonCall;
static std::wstring gCommonAdd;
static std::wstring gStartCall;
static std::wstring gStartAdd;
static std::wstring gFightMoney;
static std::wstring gLastSpeech;
static std::wstring gLastFightMoneySpeech;

static std::wstring NativeText(const char* text) {
    if (!text || !*text)
        return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty())
        value=T7Loc::ToWide(text);
    return value;
}

static void SpeakPair(const std::wstring& first,
                      const std::wstring& second) {
    if (first.empty() && second.empty())
        return;

    std::wstring speech;
    speech+=first;
    if (!second.empty()) {
        if (!speech.empty())
            speech+=L". ";
        speech+=second;
    }

    if (speech.empty() || speech==gLastSpeech)
        return;

    gLastSpeech=speech;
    T7Speech::Say(speech.c_str());
}

bool HandleRenderer(uintptr_t callerRva,
                    const char* path,
                    const char* text) {
    if (!path)
        return false;

    if (callerRva==RVA_COMMON_RENDER_RETURN &&
        strcmp(path,"$CommonCall")==0) {
        gCommonCall=NativeText(text);
        return true;
    }

    if (callerRva==RVA_START_RENDER_RETURN &&
        strcmp(path,"$StartCall")==0) {
        gStartCall=NativeText(text);
        return true;
    }

    if (callerRva==RVA_ADD_RENDER_RETURN &&
        strcmp(path,"$CommonCallAdd")==0) {
        gCommonAdd=NativeText(text);
        SpeakPair(gCommonCall,gCommonAdd);
        return true;
    }

    if (callerRva==RVA_ADD_RENDER_RETURN &&
        strcmp(path,"$StartCallAdd")==0) {
        gStartAdd=NativeText(text);
        SpeakPair(gStartCall,gStartAdd);
        return true;
    }

    return false;
}

bool HandleText(uintptr_t callerRva,
                const char* path,
                const char* text) {
    if (!path)
        return false;

    if (callerRva==RVA_COMMON_SETTER_RETURN &&
        strcmp(path,"$CommonCall")==0) {
        gCommonCall=NativeText(text);
        return true;
    }

    if (callerRva==RVA_COMMON_ADD_SETTER_RETURN &&
        strcmp(path,"$CommonCallAdd")==0) {
        gCommonAdd=NativeText(text);
        SpeakPair(gCommonCall,gCommonAdd);
        return true;
    }

    // V103 SAFE: exact native Fight Money field/value.
    // The label token comes directly from Tekken 7's "$FightMoney"
    // field identity; the value is the game's own formatted text.
    if (callerRva==RVA_FIGHT_MONEY_SETTER_RETURN &&
        strcmp(path,"$FightMoney")==0) {

        gFightMoney=NativeText(text);
        if (gFightMoney.empty())
            return true;

        std::wstring speech;
        speech+=gFightMoney;

        if (speech!=gLastFightMoneySpeech) {
            gLastFightMoneySpeech=speech;
            T7Speech::Say(speech.c_str());
        }
        return true;
    }

    return false;
}

void ResetSpeechCache() {
    gCommonCall.clear();
    gCommonAdd.clear();
    gStartCall.clear();
    gStartAdd.clear();
    gFightMoney.clear();
    gLastSpeech.clear();
    gLastFightMoneySpeech.clear();
}

}

// ============================================================
// V104 SAFE: Tournament bracket — native Prize Money amount
// ============================================================
namespace OnlineTournamentBracketPrizeAccessibility {

// No new hook.
//
// Exact bracket field from this EXE:
//   self+0x68 -> "$PrizeMoneyAmount"
//
// Native formatter/writer:
//   RVA 0x004E9270
//
// It reads the exact field path from self+0x68 and then chooses one of
// the two already-hooked shared text functions:
//   renderer 0x004570E0 -> return 0x004E92D8
//   setter   0x00458250 -> return 0x004E930A
//
// The caller at 0x004E824A initializes this field with native text "0".
// Later updates use the same exact writer. V104 accepts only the exact
// return RVA + exact field path.

constexpr uintptr_t RVA_PRIZE_RENDER_RETURN=0x004E92D8;
constexpr uintptr_t RVA_PRIZE_SETTER_RETURN=0x004E930A;

static std::wstring gLastSpeech;

static std::wstring NativeText(const char* text) {
    if (!text || !*text)
        return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty())
        value=T7Loc::ToWide(text);
    return value;
}

static bool Handle(uintptr_t callerRva,
                   const char* path,
                   const char* text) {
    if (!path || strcmp(path,"$PrizeMoneyAmount")!=0)
        return false;

    if (callerRva!=RVA_PRIZE_RENDER_RETURN &&
        callerRva!=RVA_PRIZE_SETTER_RETURN)
        return false;

    std::wstring value=NativeText(text);
    if (value.empty())
        return true;

    // "Prize Money" comes directly from the game's native field identity
    // "$PrizeMoneyAmount"; the amount itself is exact game-rendered text.
    std::wstring speech;
    speech+=value;

    if (speech!=gLastSpeech) {
        gLastSpeech=speech;
        T7Speech::Say(speech.c_str());
    }

    return true;
}

bool HandleRenderer(uintptr_t callerRva,
                    const char* path,
                    const char* text) {
    return Handle(callerRva,path,text);
}

bool HandleText(uintptr_t callerRva,
                const char* path,
                const char* text) {
    return Handle(callerRva,path,text);
}

void ResetSpeechCache() {
    gLastSpeech.clear();
}

}

// ============================================================
// V105 SAFE: Tournament bracket — native player names
// ============================================================
namespace OnlineTournamentBracketPlayersAccessibility {

// No new hook.
//
// Exact native helper:
//   RVA 0x004E9210
//
// It indexes the constructor's exact field table:
//   self+0xE0 + index*8 -> $PlayerName1..$PlayerName28
//
// Then it writes the supplied game text through one of the already
// installed shared functions:
//   renderer 0x004570E0 -> return 0x004E9240
//   setter   0x00458250 -> return 0x004E9264
//
// During initial bracket construction the fields are filled with the
// native placeholder "-". V105 ignores that placeholder and speaks only
// actual non-empty player-name updates.

constexpr uintptr_t RVA_PLAYER_RENDER_RETURN=0x004E9240;
constexpr uintptr_t RVA_PLAYER_SETTER_RETURN=0x004E9264;

static std::wstring gPlayerNames[28];
static std::wstring gLastSpeech;

static std::wstring NativeText(const char* text) {
    if (!text || !*text)
        return L"";

    std::wstring value=T7Loc::Resolve(text);
    if (value.empty())
        value=T7Loc::ToWide(text);
    return value;
}

static int ParsePlayerIndex(const char* path) {
    if (!path)
        return -1;

    int n=-1;
    char tail=0;
    if (sscanf_s(path,"$PlayerName%d%c",&n,&tail,1)!=1)
        return -1;

    return (n>=1 && n<=28) ? (n-1) : -1;
}

static bool Handle(uintptr_t callerRva,
                   const char* path,
                   const char* text) {
    if (callerRva!=RVA_PLAYER_RENDER_RETURN &&
        callerRva!=RVA_PLAYER_SETTER_RETURN)
        return false;

    int index=ParsePlayerIndex(path);
    if (index<0)
        return false;

    std::wstring value=NativeText(text);
    gPlayerNames[index]=value;

    // Native bracket initialization uses "-" as the empty slot marker.
    if (value.empty() || value==L"-")
        return true;

    // Position is taken from the exact native field identity
    // $PlayerName1..$PlayerName28, not from input or click counting.
    std::wstring speech=value;

    if (speech!=gLastSpeech) {
        gLastSpeech=speech;
        T7Speech::Say(speech.c_str());
    }

    return true;
}

bool HandleRenderer(uintptr_t callerRva,
                    const char* path,
                    const char* text) {
    return Handle(callerRva,path,text);
}

bool HandleText(uintptr_t callerRva,
                const char* path,
                const char* text) {
    return Handle(callerRva,path,text);
}

void ResetSpeechCache() {
    for (auto& value:gPlayerNames)
        value.clear();
    gLastSpeech.clear();
}

}

// ============================================================
// V106 SAFE: Tournament bracket — native AcqRoundNum fields
// ============================================================
namespace OnlineTournamentBracketAcqRoundAccessibility {

// No new hook.
//
// Exact native helper:
//   RVA 0x004E9070
//
// It indexes the constructor's exact native field table:
//   self+0x1C0 + index*8 -> $AcqRoundNum1..$AcqRoundNum28
//
// The helper writes supplied game text through either:
//   renderer 0x004570E0 -> return 0x004E90A0
//   setter   0x00458250 -> return 0x004E90C4
//
// The executable proves these are real native fields and values.
// However, the user-facing semantic label represented by "AcqRoundNum"
// is not proven from localization in this build. Per project rules, V106
// therefore leaves the native field name raw instead of inventing a
// translation or meaning.

constexpr uintptr_t RVA_ACQ_RENDER_RETURN=0x004E90A0;
constexpr uintptr_t RVA_ACQ_SETTER_RETURN=0x004E90C4;

static std::wstring gValues[28];
static std::wstring gLastSpeech;

static std::wstring NativeText(const char* text) {
    if (!text || !*text)
        return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty())
        value=T7Loc::ToWide(text);
    return value;
}

static int ParseIndex(const char* path) {
    if (!path)
        return -1;

    int n=-1;
    char tail=0;
    if (sscanf_s(path,"$AcqRoundNum%d%c",&n,&tail,1)!=1)
        return -1;

    return (n>=1 && n<=28) ? (n-1) : -1;
}

static bool Handle(uintptr_t callerRva,
                   const char* path,
                   const char* text) {
    if (callerRva!=RVA_ACQ_RENDER_RETURN &&
        callerRva!=RVA_ACQ_SETTER_RETURN)
        return false;

    int index=ParseIndex(path);
    if (index<0)
        return false;

    std::wstring value=NativeText(text);
    gValues[index]=value;

    if (value.empty() || value==L"-")
        return true;

    // User-facing semantics remain unverified, so expose only the
    // proven bracket slot position instead of leaking Tekken's internal
    // Scaleform token "$AcqRoundNumN".
    std::wstring speech=value;

    if (speech!=gLastSpeech) {
        gLastSpeech=speech;
        T7Speech::Say(speech.c_str());
    }

    return true;
}

bool HandleRenderer(uintptr_t callerRva,
                    const char* path,
                    const char* text) {
    return Handle(callerRva,path,text);
}

bool HandleText(uintptr_t callerRva,
                const char* path,
                const char* text) {
    return Handle(callerRva,path,text);
}

void ResetSpeechCache() {
    for (auto& value:gValues)
        value.clear();
    gLastSpeech.clear();
}

}

// ============================================================
// V107 SAFE: Tournament bracket — native round names
// ============================================================
namespace OnlineTournamentBracketRoundsAccessibility {

// No new hook.
//
// Exact constructor field table:
//   self+0xA0 -> $RoundName1
//   self+0xA8 -> $RoundName2
//   ...
//   self+0xD8 -> $RoundName8
//
// Native initial rendering uses the already-hooked shared renderer
// 0x004570E0 in one of two proven loops:
//
// 8-round branch:
//   calls 0x004570E0 at 0x004E831F
//   exact return RVA 0x004E8324
//
// 4-round branch:
//   calls 0x004570E0 at 0x004E839F
//   exact return RVA 0x004E83A4
//
// The values passed to these fields are native Tekken 7 localization
// keys (for example tom_msg_186, tom_msg_188, tom_msg_191, etc.).
// V107 resolves exactly those game keys and combines the completed
// native loop into one utterance so NVDA is not flooded by 4/8 rapid
// successive calls.

constexpr uintptr_t RVA_ROUNDS_8_RETURN=0x004E8324;
constexpr uintptr_t RVA_ROUNDS_4_RETURN=0x004E83A4;

static std::wstring gRoundNames[8];
static bool gSeen[8]={};
static int gSeenCount=0;
static int gExpected=0;
static std::wstring gLastSpeech;

static std::wstring NativeText(const char* text) {
    if (!text || !*text)
        return L"";

    std::wstring value=T7Loc::Resolve(text);
    if (value.empty())
        value=T7Loc::ToWide(text);
    return value;
}

static int ParseRoundIndex(const char* path) {
    if (!path)
        return -1;

    int n=-1;
    char tail=0;
    if (sscanf_s(path,"$RoundName%d%c",&n,&tail,1)!=1)
        return -1;

    return (n>=1 && n<=8) ? (n-1) : -1;
}

static void SpeakIfComplete() {
    if (gExpected<=0 || gSeenCount<gExpected)
        return;

    std::wstring speech;
    for (int i=0;i<gExpected;i++) {
        if (gRoundNames[i].empty())
            continue;

        if (!speech.empty())
            speech+=L". ";
        speech+=gRoundNames[i];
    }

    if (speech.empty() || speech==gLastSpeech)
        return;

    gLastSpeech=speech;
    T7Speech::Say(speech.c_str());
}

bool HandleRenderer(uintptr_t callerRva,
                    const char* path,
                    const char* text) {
    int expected=0;
    if (callerRva==RVA_ROUNDS_8_RETURN)
        expected=8;
    else if (callerRva==RVA_ROUNDS_4_RETURN)
        expected=4;
    else
        return false;

    int index=ParseRoundIndex(path);
    if (index<0 || index>=expected)
        return false;

    // A branch change means a fresh native bracket population.
    if (gExpected!=expected) {
        gExpected=expected;
        gSeenCount=0;
        for (int i=0;i<8;i++) {
            gSeen[i]=false;
            gRoundNames[i].clear();
        }
        gLastSpeech.clear();
    }

    gRoundNames[index]=NativeText(text);

    if (!gSeen[index]) {
        gSeen[index]=true;
        ++gSeenCount;
    }

    // Native loops visit the complete set of fields in order. Speak only
    // after the whole proven branch has populated, preventing NVDA speech
    // interruption from the rapid per-field renderer calls.
    SpeakIfComplete();
    return true;
}

void ResetSpeechCache() {
    gSeenCount=0;
    gExpected=0;
    for (int i=0;i<8;i++) {
        gSeen[i]=false;
        gRoundNames[i].clear();
    }
    gLastSpeech.clear();
}

}

// ============================================================
// V108 SAFE: Options — native License screen title
// ============================================================
namespace OptionsLicenseAccessibility {

// No new hook.
//
// Exact native screen setup function:
//   RVA 0x0049B430
//
// The same function proves the screen identity by loading:
//   "Rep_OPT_LICENSE_0"
//
// Exact title writes through already-hooked shared renderer 0x004570E0:
//   "$t2"  <- "opt_menu_138"
//     call at 0x0049B4C0 -> exact return 0x0049B4C5
//   "$t2g" <- "opt_menu_138"
//     call at 0x0049B4E7 -> exact return 0x0049B4EC
//
// "$t2g" is the glow duplicate of the same native title. V108 accepts
// both exact paths/returns but suppresses duplicate speech.

constexpr uintptr_t RVA_TITLE_RETURN=0x0049B4C5;
constexpr uintptr_t RVA_TITLE_GLOW_RETURN=0x0049B4EC;
// Native function 0x0049AE00 builds the localized EULA, and screen setup
// 0x0049B430 writes that final combined string directly to `$license` through
// the already-hooked shared setter 0x00458250. Exact return: 0x0049B772.
constexpr uintptr_t RVA_BODY_SETTER_RETURN=0x0049B772;

static std::wstring gLastSpeech;
static std::wstring gLastBody;
static uint64_t gGeneration=0;
static uint64_t gBodyGeneration=~0ULL;

// V109 audit evidence retained in BUILD_B_AUDIT.txt: native helper 0x0049AE00
// resolves the seven license_msg_* parts. Build B does not reconstruct them
// in the speech layer; it reads Tekken's final `$license` string instead.
static std::wstring NativeText(const char* text) {
    if (!text || !*text)
        return L"";

    std::wstring value=T7Loc::Resolve(text);
    if (value.empty())
        value=T7Loc::ToWide(text);
    return value;
}

bool HandleRenderer(uintptr_t callerRva,
                    const char* path,
                    const char* text) {
    if (!path)
        return false;

    bool exact=false;
    if (callerRva==RVA_TITLE_RETURN &&
        strcmp(path,"$t2")==0)
        exact=true;

    if (callerRva==RVA_TITLE_GLOW_RETURN &&
        strcmp(path,"$t2g")==0)
        exact=true;

    if (!exact)
        return false;

    // The EXE writes exactly opt_menu_138 here. Keep the guard so this
    // handler cannot accidentally speak another screen reusing a field.
    if (!text || strcmp(text,"opt_menu_138")!=0)
        return true;

    std::wstring speech=NativeText(text);
    if (speech.empty())
        return true;

    // Primary $t2 is the real screen construction write. It starts a new
    // generation so an identical `$license` body is allowed to speak again
    // after the user leaves and reopens the License screen. `$t2g` is only
    // the visual glow duplicate.
    if (callerRva==RVA_TITLE_RETURN) {
        ++gGeneration;
        gLastSpeech=speech;
        T7Speech::Say(speech.c_str());
        return true;
    }

    if (speech==gLastSpeech)
        return true;

    gLastSpeech=speech;
    T7Speech::Say(speech.c_str());
    return true;
}

bool HandleText(uintptr_t callerRva,
                const char* path,
                const char* text) {
    if (callerRva!=RVA_BODY_SETTER_RETURN ||
        !path || strcmp(path,"$license")!=0)
        return false;

    // R8 is already the final concatenated localized EULA text created by
    // Tekken's native helper. Do not reinterpret it as a localization key.
    std::wstring body=T7Loc::ToWide(text);
    if (body.empty()) return true;

    if (gBodyGeneration==gGeneration && body==gLastBody)
        return true;

    gLastBody=body;
    gBodyGeneration=gGeneration;
    T7Speech::Say(body.c_str());
    return true;
}

void ResetSpeechCache() {
    gLastSpeech.clear();
    gLastBody.clear();
    gGeneration=0;
    gBodyGeneration=~0ULL;
}

}

// ============================================================
// ============================================================
// V193 SAFE LARGE BUILD: Tournament speech coherence across four screens
// ============================================================
// V84 SAFE: Online Tournament Congratulations
// ============================================================
// ============================================================
// V236 SAFE LARGE: Player Match Session Room — native panel values + timer
// ============================================================
namespace PlayerMatchSessionRoomExtraAccessibility {

// Triple-source / executable proof:
// The Player Match Session Room builds seven native $PanelValue%d paths.
// Each value is rendered through the already-hooked shared renderer
// 0x1404570E0. Exact returns, in native panel order:
static const uintptr_t kPanelValueReturns[7]={
    0x00514715,0x0051479D,0x005147E5,0x0051482D,
    0x00514875,0x005148BD,0x00514905
};

// Same class has exact timer paths:
//   $Timer      -> existing shared setter return 0x00514A60
//   $Timer_Glow -> existing shared setter return 0x00514A9B
// Glow is only a visual duplicate and is consumed without speech.
constexpr uintptr_t RVA_TIMER_SETTER_RETURN=0x00514A60;
constexpr uintptr_t RVA_TIMER_GLOW_SETTER_RETURN=0x00514A9B;

static std::wstring gPanelValues[7];
static bool gPanelSeen[7]={};
static int gPanelSeenCount=0;
static bool gInitialPanelBlockSpoken=false;
static std::wstring gLastPanelSpeech;
static std::wstring gLastTimerSpeech;

static std::wstring NativeText(const char* text) {
    if (!text || !*text) return L"";
    std::wstring value=T7Loc::Resolve(text);
    if (value.empty()) value=T7Loc::ToWide(text);
    return value;
}

static int ParsePanelValue(const char* path) {
    if (!path) return -1;
    int n=-1;
    char tail=0;
    if (sscanf_s(path,"$PanelValue%d%c",&n,&tail,1)!=1)
        return -1;
    return (n>=0 && n<=6) ? n : -1;
}

static void SpeakInitialPanelBlock() {
    if (gInitialPanelBlockSpoken || gPanelSeenCount<7)
        return;

    std::wstring speech;
    for (int i=0;i<7;++i) {
        if (gPanelValues[i].empty()) continue;
        if (!speech.empty()) speech+=L", ";
        speech+=gPanelValues[i];
    }

    gInitialPanelBlockSpoken=true;
    if (speech.empty() || speech==gLastPanelSpeech)
        return;

    gLastPanelSpeech=speech;
    T7Speech::Say(speech.c_str());
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text) {
    int expected=-1;
    for (int i=0;i<7;++i) {
        if (callerRva==kPanelValueReturns[i]) {
            expected=i;
            break;
        }
    }
    if (expected<0)
        return false;

    int index=ParsePanelValue(path);
    if (index<0 || index!=expected)
        return false;

    std::wstring value=NativeText(text);
    bool changed=(value!=gPanelValues[index]);
    gPanelValues[index]=value;

    if (!gPanelSeen[index]) {
        gPanelSeen[index]=true;
        ++gPanelSeenCount;
    }

    if (!gInitialPanelBlockSpoken) {
        SpeakInitialPanelBlock();
        return true;
    }

    // After initial population, announce only the native value that changed.
    // No generated field label or click-derived position is added.
    if (changed && !value.empty() && value!=gLastPanelSpeech) {
        gLastPanelSpeech=value;
        T7Speech::Say(value.c_str());
    }
    return true;
}

bool HandleText(uintptr_t callerRva,const char* path,const char* text) {
    if (!path)
        return false;

    if (callerRva==RVA_TIMER_GLOW_SETTER_RETURN &&
        strcmp(path,"$Timer_Glow")==0) {
        return true;
    }

    if (callerRva!=RVA_TIMER_SETTER_RETURN ||
        strcmp(path,"$Timer")!=0)
        return false;

    std::wstring value=NativeText(text);
    if (value.empty())
        return true;

    if (value!=gLastTimerSpeech) {
        gLastTimerSpeech=value;
        T7Speech::Say(value.c_str());
    }
    return true;
}

void ResetSpeechCache() {
    for (int i=0;i<7;++i) {
        gPanelValues[i].clear();
        gPanelSeen[i]=false;
    }
    gPanelSeenCount=0;
    gInitialPanelBlockSpoken=false;
    gLastPanelSpeech.clear();
    gLastTimerSpeech.clear();
}

}

namespace OnlineTournamentCongratulationsAccessibility {

// Exact shared-text-setter return RVAs from native
// SwfOnlineTournamentCongratulations code.
constexpr uintptr_t RVA_TITLE_SETTER_RETURN=0x004E994E;
constexpr uintptr_t RVA_FIGHT_MONEY_SETTER_RETURN=0x004E9B3C;

static std::wstring gTitle;
static std::wstring gFightMoney;
static std::wstring gLastSpeech;

static void SpeakIfReady() {
    if (gTitle.empty() || gFightMoney.empty())
        return;

    // V193: identify the native numeric reward explicitly.
    std::wstring speech=gTitle;
    if (!speech.empty() && !gFightMoney.empty()) speech+=L", ";
    speech+=gFightMoney;

    if (speech==gLastSpeech)
        return;

    gLastSpeech=speech;
    T7Speech::Say(speech.c_str());
}

bool HandleText(uintptr_t callerRva,const char* path,const char* value) {
    if (!path)
        return false;

    if (callerRva==RVA_TITLE_SETTER_RETURN && strcmp(path,"$Title")==0) {
        gTitle=value ? T7Loc::ToWide(value) : L"";
        SpeakIfReady();
        return true;
    }

    if (callerRva==RVA_FIGHT_MONEY_SETTER_RETURN &&
        strcmp(path,"$FightMoney")==0) {
        gFightMoney=value ? T7Loc::ToWide(value) : L"";
        SpeakIfReady();
        return true;
    }

    return false;
}

void ResetSpeechCache() {
    gTitle.clear();
    gFightMoney.clear();
    gLastSpeech.clear();
}

}

// ============================================================
// V85 SAFE: Online Tournament Result — native result text
// ============================================================
namespace OnlineTournamentResultAccessibility {

// V85 exact native result field.
constexpr uintptr_t RVA_RESULT_SETTER_RETURN=0x004EDCB7;

// V235 SAFE: exact existing-writer fields recovered from the supplied EXE.
// Constructor mapping:
//   self+0x858 -> $Timer
//   self+0x860 -> $TimerGlow
//   self+0x888 -> $TournamentName
//   self+0x918..0x950 -> $Position1..$Position8
// Existing shared writer returns:
//   $Timer setter:              0x004EEC00
//   $TimerGlow setter:          0x004EEC32 (cache only; visual duplicate)
//   $TournamentName renderer:   0x004EED06
//   $Position1..8 renderer:     0x004EEB11
constexpr uintptr_t RVA_TIMER_SETTER_RETURN=0x004EEC00;
constexpr uintptr_t RVA_TIMER_GLOW_SETTER_RETURN=0x004EEC32;
constexpr uintptr_t RVA_TOURNAMENT_NAME_RENDER_RETURN=0x004EED06;
constexpr uintptr_t RVA_POSITION_RENDER_RETURN=0x004EEB11;

// V86: exact native SwfOnlineTournamentResult row-rendering region.
// The existing shared text setter is reused; no new hook is installed.
constexpr uintptr_t RVA_ROW_SETTER_MIN=0x004EDD3C;
constexpr uintptr_t RVA_ROW_SETTER_MAX=0x004EDE0E;

static std::wstring gLastSpeech;
static std::wstring gLastTimerSpeech;
static std::wstring gLastTournamentName;
static std::wstring gPlayerName[8];
static std::wstring gRankingNum[8];
static std::wstring gPosition[8];
static std::wstring gFightMoney[8];
static std::wstring gLastRowSpeech[8];

static int ParseOneBased(const char* path,const char* fmt) {
    if (!path) return -1;
    int n=-1;
    char tail=0;
    if (sscanf_s(path,fmt,&n,&tail,1)!=1)
        return -1;
    return (n>=1 && n<=8) ? (n-1) : -1;
}

static void SpeakRowIfReady(int index) {
    if (index<0 || index>=8)
        return;

    if (gPlayerName[index].empty() &&
        gRankingNum[index].empty() &&
        gFightMoney[index].empty())
        return;

    // V193: one coherent, position-aware result row.
    std::wstring speech;
    if (!gRankingNum[index].empty()) { if (!speech.empty()) speech+=L", "; speech+=gRankingNum[index]; }
    if (!gPlayerName[index].empty()) { if (!speech.empty()) speech+=L", "; speech+=gPlayerName[index]; }
    if (!gPosition[index].empty()) { if (!speech.empty()) speech+=L", "; speech+=gPosition[index]; }
    if (!gFightMoney[index].empty()) { if (!speech.empty()) speech+=L", "; speech+=gFightMoney[index]; }

    if (speech.empty() || speech==gLastRowSpeech[index])
        return;

    gLastRowSpeech[index]=speech;
    T7Speech::Say(speech.c_str());
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* value) {
    if (!path)
        return false;

    if (callerRva==RVA_TOURNAMENT_NAME_RENDER_RETURN &&
        strcmp(path,"$TournamentName")==0) {
        std::wstring native=value ? T7Loc::Resolve(value) : L"";
        if (native.empty() && value) native=T7Loc::ToWide(value);
        if (native.empty())
            return true;
        if (native!=gLastTournamentName) {
            gLastTournamentName=native;
            T7Speech::Say(native.c_str());
        }
        return true;
    }

    if (callerRva==RVA_POSITION_RENDER_RETURN) {
        int index=ParseOneBased(path,"$Position%d%c");
        if (index<0)
            return false;
        gPosition[index]=value ? T7Loc::ToWide(value) : L"";
        return true;
    }

    return false;
}

bool HandleText(uintptr_t callerRva,const char* path,const char* value) {
    if (!path)
        return false;

    // V235: exact native Tournament Result timer. $TimerGlow carries the
    // same numeric content for a visual glow layer, so cache/consume it
    // without producing duplicate speech.
    if ((callerRva==RVA_TIMER_SETTER_RETURN && strcmp(path,"$Timer")==0) ||
        (callerRva==RVA_TIMER_GLOW_SETTER_RETURN && strcmp(path,"$TimerGlow")==0)) {
        std::wstring native=value ? T7Loc::ToWide(value) : L"";
        if (native.empty())
            return true;
        if (callerRva==RVA_TIMER_SETTER_RETURN && native!=gLastTimerSpeech) {
            gLastTimerSpeech=native;
            T7Speech::Say(native.c_str());
        }
        return true;
    }

    // V85: final tournament result/outcome text.
    if (callerRva==RVA_RESULT_SETTER_RETURN &&
        strcmp(path,"$Result")==0) {
        std::wstring native=value ? T7Loc::ToWide(value) : L"";
        if (native.empty())
            return true;
        std::wstring speech;
        speech+=native;

        if (speech==gLastSpeech)
            return true;

        gLastSpeech=speech;
        T7Speech::Say(speech.c_str());
        return true;
    }

    // V86: accept only exact Tournament Result row field paths and only
    // from the native row-rendering block in SwfOnlineTournamentResult.
    if (callerRva<RVA_ROW_SETTER_MIN || callerRva>RVA_ROW_SETTER_MAX)
        return false;

    int index=ParseOneBased(path,"$PlayerName%d%c");
    if (index>=0) {
        gPlayerName[index]=value ? T7Loc::ToWide(value) : L"";
        return true;
    }

    index=ParseOneBased(path,"$RankingNum%d%c");
    if (index>=0) {
        gRankingNum[index]=value ? T7Loc::ToWide(value) : L"";
        return true;
    }

    index=ParseOneBased(path,"$FightMoney%d%c");
    if (index>=0) {
        gFightMoney[index]=value ? T7Loc::ToWide(value) : L"";
        // Fight Money is the last of the three shared-setter fields in
        // the native per-player row render, so speak the completed row.
        SpeakRowIfReady(index);
        return true;
    }

    return false;
}

void ResetSpeechCache() {
    gLastSpeech.clear();
    gLastTimerSpeech.clear();
    gLastTournamentName.clear();
    for (int i=0;i<8;i++) {
        gPlayerName[i].clear();
        gRankingNum[i].clear();
        gPosition[i].clear();
        gFightMoney[i].clear();
        gLastRowSpeech[i].clear();
    }
}

}

// ============================================================
// V88 SAFE: Create Tournament — native option name + selected value
// ============================================================
namespace OnlineTournamentCreateAccessibility {

// Native Create Tournament / Tournament Dialog code paths.
// No new hooks: reuse shared state setter 0x00453E70 and
// shared renderer 0x004570E0.
constexpr uintptr_t RVA_SELECTED_STATE_RETURN=0x00533262;

// Native option-name render loops in two Tournament Dialog variants.
constexpr uintptr_t RVA_NAME_RENDER_RETURN_A=0x005344FA;
constexpr uintptr_t RVA_NAME_RENDER_RETURN_B=0x0053437A;

// Native selected option-value renderer.
// self+0x17C is passed as the %d index for $CreateOptionValue%d.
constexpr uintptr_t RVA_SELECTED_VALUE_RENDER_RETURN=0x005332AE;

// V92: exact native Create Tournament summary fields.
// These calls already pass through the existing shared renderer/setter.
constexpr uintptr_t RVA_CREATE_BUTTON_RENDER_RETURN=0x0053452C;
constexpr uintptr_t RVA_RULE_TEXT_RENDER_RETURN=0x00534553;
constexpr uintptr_t RVA_TIME_TEXT_RENDER_RETURN=0x0053457A;
constexpr uintptr_t RVA_TIME_SETTER_RETURN=0x005345AB;

static std::wstring gNames[9];
static int gSelected=-1;
static std::wstring gLastSpeech;
static std::wstring gCreateButton;
static std::wstring gRuleText;
static std::wstring gTimeText;
static std::wstring gTimeValue;
static std::wstring gLastSummarySpeech;

static int ParseIndexedField(const char* path,const char* fmt,int maxIndex) {
    if (!path) return -1;
    int n=-1;
    char tail=0;
    if (sscanf_s(path,fmt,&n,&tail,1)!=1)
        return -1;
    return (n>=0 && n<=maxIndex) ? n : -1;
}

static int ParsePanelIndex(const char* path) {
    if (!path) return -1;

    const char* p=strstr(path,"Panel");
    if (!p) return -1;

    int n=-1;
    if (sscanf_s(p,"Panel%d",&n)!=1)
        return -1;

    return (n>=0 && n<=8) ? n : -1;
}

static std::wstring NativeText(const char* text) {
    if (!text || !*text)
        return L"";

    std::wstring value=T7Loc::Resolve(text);
    if (value.empty())
        value=T7Loc::ToWide(text);
    return value;
}

bool HandleState(uintptr_t callerRva,const char* path,const char* state) {
    (void)state;

    if (callerRva!=RVA_SELECTED_STATE_RETURN)
        return false;

    int n=ParsePanelIndex(path);
    if (n<0)
        return false;

    gSelected=n;
    return true;
}

bool HandleRenderer(uintptr_t callerRva,const char* path,const char* text) {
    if (!path)
        return false;

    // V92: exact final Create Tournament screen fields.
    if (callerRva==RVA_CREATE_BUTTON_RENDER_RETURN &&
        strcmp(path,"$CreateButton")==0) {
        gCreateButton=NativeText(text);
        return true;
    }

    if (callerRva==RVA_RULE_TEXT_RENDER_RETURN &&
        strcmp(path,"$RuleText")==0) {
        gRuleText=NativeText(text);
        return true;
    }

    if (callerRva==RVA_TIME_TEXT_RENDER_RETURN &&
        strcmp(path,"$TimeText")==0) {
        gTimeText=NativeText(text);
        return true;
    }

    // Initial/native option-name population.
    if (callerRva==RVA_NAME_RENDER_RETURN_A ||
        callerRva==RVA_NAME_RENDER_RETURN_B) {

        int n=ParseIndexedField(path,"$CreateOptionName%d%c",8);
        if (n<0)
            return false;

        gNames[n]=NativeText(text);
        return true;
    }

    // Live native value for the row selected by Tekken itself.
    if (callerRva!=RVA_SELECTED_VALUE_RENDER_RETURN)
        return false;

    int n=ParseIndexedField(path,"$CreateOptionValue%d%c",8);
    if (n<0)
        return false;

    // Require agreement with the native selected-panel callback.
    if (gSelected>=0 && n!=gSelected)
        return true;

    std::wstring value=NativeText(text);
    if (value.empty())
        return true;

    std::wstring speech;
    if (!gNames[n].empty()) {
        speech+=gNames[n];
        speech+=L", ";
    }
    speech+=value;

    if (speech==gLastSpeech)
        return true;

    gSelected=n;
    gLastSpeech=speech;
    T7Speech::Say(speech.c_str());
    return true;
}

bool HandleText(uintptr_t callerRva,const char* path,const char* text) {
    if (callerRva!=RVA_TIME_SETTER_RETURN ||
        !path || strcmp(path,"$Time")!=0)
        return false;

    gTimeValue=NativeText(text);
    if (gTimeValue.empty())
        return true;

    // Native render order is:
    // $CreateButton -> $RuleText -> $TimeText -> $Time.
    // Speak only at the final $Time write so NVDA gets one coherent summary.
    std::wstring speech;
    if (!gRuleText.empty()) {
        speech+=L", ";
        speech+=gRuleText;
    }

    if (!gTimeText.empty()) {
        if (!speech.empty()) speech+=L", ";
        speech+=gTimeText;
    }

    if (!gTimeValue.empty()) {
        if (!speech.empty()) speech+=L", ";
        speech+=gTimeValue;
    }

    if (!gCreateButton.empty()) {
        if (!speech.empty()) speech+=L". ";
        speech+=gCreateButton;
    }

    if (speech.empty() || speech==gLastSummarySpeech)
        return true;

    gLastSummarySpeech=speech;
    T7Speech::Say(speech.c_str());
    return true;
}

void ResetSpeechCache() {
    for (auto& s:gNames)
        s.clear();
    gSelected=-1;
    gLastSpeech.clear();
    gCreateButton.clear();
    gRuleText.clear();
    gTimeText.clear();
    gTimeValue.clear();
    gLastSummarySpeech.clear();
}

}

// ============================================================
namespace OnlineRootMenu {
constexpr uintptr_t RVA_HOOK=0x004DE250;
constexpr size_t OFF_COUNT=0x314;

using Fn=void(__fastcall*)(void*,int);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static ScreenOwnerCache::Selection gSelectionCache;

void ResetSpeechCache() {
    gSelectionCache.Reset();
}

static const char* kKeys[4]={
    "menu_main_14",
    "menu_main_15",
    "menu_main_17",
    "leadb_msg_000"
};

// V73 SAFE: English fallbacks use Tekken 7's own menu names.
// Tekken localization remains primary; these are used only if the native
// resolver unexpectedly returns an empty string.
static const wchar_t* kFallback[4]={
    T7_TEXT(L"Ranked Match",L"Walka rankingowa"),
    T7_TEXT(L"Player Match",L"Walka z graczami"),
    T7_TEXT(L"Tournament",L"Turniej"),
    T7_TEXT(L"Leaderboards",L"Rankingi")
};

static void __fastcall Detour(void* self,int selectedIndex) {
    gOriginal(self,selectedIndex);
    if (!self) return;

    int count=*reinterpret_cast<int*>((BYTE*)self+OFF_COUNT);
    if (count!=4) {
        gSelectionCache.Reset();
        return;
    }

    if (selectedIndex<0 || selectedIndex>=4) return;
    if (!gSelectionCache.Accept((uintptr_t)self,selectedIndex)) return;

    std::wstring text=T7Loc::Resolve(kKeys[selectedIndex]);
    if (text.empty()) text=kFallback[selectedIndex];
    if (!text.empty()) {
        NavigationContext::Append(text,selectedIndex,count);
        T7Speech::Say(text.c_str());
    }
}

static bool Install() {
    static const BYTE expected[15]={
        0x48,0x89,0x5C,0x24,0x08,
        0x48,0x89,0x6C,0x24,0x10,
        0x48,0x89,0x74,0x24,0x18
    };
    if (!Patch::Install(gHook,RVA_HOOK,(void*)&Detour,expected,15))
        return false;
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}

// ============================================================
// Online secondary submenu
// ============================================================
namespace OnlineSubMenu {
constexpr uintptr_t RVA_HOOK=0x004DE300;
constexpr size_t OFF_MODE=0x30C;
constexpr size_t OFF_COUNT=0x318;

using Fn=void(__fastcall*)(void*,int);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static ScreenOwnerCache::ModeSelection gSelectionCache;

void ResetSpeechCache() {
    gSelectionCache.Reset();
}

static const char* kMode1[3]={
    "online_92",
    "online_94",
    "online_93"
};

static const char* kMode2[3]={
    "tom_msg_257",
    "tom_msg_258",
    "tom_msg_259"
};

// V73 SAFE: fallback names verified against Tekken 7's Online UI.
// The native localization keys above remain the source of truth.
static const wchar_t* kMode1Fallback[3]={
    T7_TEXT(L"Quick Match",L"Szybka walka"),
    T7_TEXT(L"Create Session",L"Utwórz pokój"),
    T7_TEXT(L"Search Session",L"Szukaj pokoi")
};

static const wchar_t* kMode2Fallback[3]={
    T7_TEXT(L"Quick Tournament",L"Szybki turniej"),
    T7_TEXT(L"Search Tournaments",L"Szukaj turniejów"),
    T7_TEXT(L"Create Tournament",L"Utwórz turniej")
};

static const char* KeyFor(int mode,int index) {
    if (index<0 || index>=3) return nullptr;
    if (mode==1) return kMode1[index];
    if (mode==2) return kMode2[index];
    return nullptr;
}

static void __fastcall Detour(void* self,int selectedIndex) {
    gOriginal(self,selectedIndex);
    if (!self) return;

    BYTE* p=(BYTE*)self;
    int mode=*reinterpret_cast<int*>(p+OFF_MODE);
    int count=*reinterpret_cast<int*>(p+OFF_COUNT);

    if (count!=3) {
        gSelectionCache.Reset();
        return;
    }

    const char* key=KeyFor(mode,selectedIndex);
    if (!key) return;

    if (!gSelectionCache.Accept((uintptr_t)self,mode,selectedIndex)) return;

    std::wstring text=T7Loc::Resolve(key);
    if (text.empty()) {
        if (mode==1) text=kMode1Fallback[selectedIndex];
        else if (mode==2) text=kMode2Fallback[selectedIndex];
    }
    if (!text.empty()) {
        NavigationContext::Append(text,selectedIndex,count);
        T7Speech::Say(text.c_str());
    }
}

static bool Install() {
    static const BYTE expected[15]={
        0x48,0x89,0x5C,0x24,0x08,
        0x48,0x89,0x6C,0x24,0x10,
        0x48,0x89,0x74,0x24,0x18
    };
    if (!Patch::Install(gHook,RVA_HOOK,(void*)&Detour,expected,15))
        return false;
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// Graphics Options — exact primary list
// ============================================================
namespace GraphicsOptions {
constexpr uintptr_t RVA_HOOK=0x004BDFF0;
constexpr size_t OFF_PAGE=0xA4;
constexpr size_t OFF_SELECTED=0xA8;

// V100 SAFE: exact native page-0 label table used by renderer
// 0x1404BD490. This replaces the older 0x0343D870 table, which is
// referenced elsewhere and is not the native page-0 option-label source.
constexpr uintptr_t RVA_PRIMARY_KEYS=0x0282BDA0;
constexpr int PRIMARY_COUNT=13;

using Fn=void(__fastcall*)(void*,int);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
using ValueFn=void(__fastcall*)(void*,int,int);
static ValueFn gValueOriginal=nullptr;
static Patch::Hook gValueHook;
static int gLastPage=-999;
static int gLastIndex=-999;
static std::wstring gLastSpoken;
static void* gLastOwner=nullptr;

void ResetSpeechCache() {
    gLastPage=-999;
    gLastIndex=-999;
    gLastSpoken.clear();
    gLastOwner=nullptr;
}

static const char* PrimaryKey(int index) {
    if (index<0 || index>=PRIMARY_COUNT) return nullptr;
    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);

    // Exact native page-0 labels from 0x1404BD490:
    // 0 opt_menu_120
    // 1 opt_menu_119
    // 2 opt_menu_121
    // 3 opt_menu_292
    // 4 opt_menu_122
    // 5 opt_menu_123
    // 6 opt_menu_124
    // 7 opt_menu_125
    // 8 opt_menu_126
    // 9 opt_menu_127
    // 10 opt_menu_128
    // 11 opt_menu_129
    // 12 opt_menu_49
    auto table=reinterpret_cast<const char* const*>(base+RVA_PRIMARY_KEYS);
    return table[index];
}

static std::wstring ResolveOrRaw(const char* key) {
    if (!key || !*key) return L"";
    std::wstring w=T7Loc::Resolve(key);
    if (w.empty()) w=T7Loc::ToWide(key);
    return w;
}

static std::wstring ValueFor(void* self,int row) {
    if (!self) return L"";
    BYTE* p=(BYTE*)self;

    static const char* row0[3]={
        "opt_menu_131","opt_menu_132","opt_menu_133"
    };
    static const char* binary[2]={
        "opt_menu_46","opt_menu_81"
    };
    static const char* row4[5]={
        "opt_menu_134","opt_menu_135","opt_menu_136","opt_menu_137","opt_menu_202"
    };
    static const char* row6[3]={
        "opt_menu_46","opt_menu_134","opt_menu_136"
    };
    static const char* quality4[4]={
        "opt_menu_134","opt_menu_135","opt_menu_136","opt_menu_137"
    };

    auto dwordAt=[&](size_t off)->int {
        return *reinterpret_cast<int*>(p+off);
    };
    auto keyFrom=[&](const char* const* arr,int count,int v)->std::wstring {
        if (v<0 || v>=count) return L"";
        return ResolveOrRaw(arr[v]);
    };

    switch(row) {
    case 0:
        return keyFrom(row0,3,dwordAt(0xB0));

    case 1: {
        BYTE* begin=*reinterpret_cast<BYTE**>(p+0x50);
        BYTE* end=*reinterpret_cast<BYTE**>(p+0x58);
        int idx=dwordAt(0xB4);
        if (!begin || !end || end<begin || idx<0) return L"";
        ptrdiff_t bytes=end-begin;
        if (bytes<0 || (bytes%0x14)!=0) return L"";
        int count=(int)(bytes/0x14);
        if (idx>=count) return L"";
        BYTE* rec=begin+(ptrdiff_t)idx*0x14;
        int width=*reinterpret_cast<int*>(rec+0x00);
        int height=*reinterpret_cast<int*>(rec+0x04);
        if (width<=0 || height<=0) return L"";
        return std::to_wstring(width)+L" x "+std::to_wstring(height);
    }

    case 2:
        return keyFrom(binary,2,dwordAt(0xB8));
    case 3:
        return keyFrom(binary,2,dwordAt(0xBC));

    case 4:
        return keyFrom(row4,5,dwordAt(0xC0));

    case 5: {
        int v=dwordAt(0xC4);
        if (v<0 || v>30) return L"";
        return std::to_wstring(50+v*5);
    }

    case 6:
        return keyFrom(row6,3,dwordAt(0xC8));

    case 7:
        return keyFrom(quality4,4,dwordAt(0xCC));
    case 8:
        return keyFrom(quality4,4,dwordAt(0xD0));
    case 9:
        return keyFrom(quality4,4,dwordAt(0xD4));
    case 10:
        return keyFrom(quality4,4,dwordAt(0xD8));

    case 11:
        return keyFrom(binary,2,dwordAt(0xDC));

    case 12:
        return L"";
    }
    return L"";
}

// V99 SAFE: exact native page-1 list record.
//
// 0x1404BD490 computes:
//   actualIndex = self+0xAC + visibleRow
// and calls 0x1404BBE20 for that record.
// 0x1404BBE20 reads a 0x14-byte record from self+0x50:
//   +0x00 width
//   +0x04 height
// then formats both values through the game's opt_menu_130 text.
//
// We read the same native record directly; no input counting and no
// additional hook are needed.
static bool Page1Resolution(
    void* self,
    int visibleRow,
    int& actualIndex,
    int& count,
    int& width,
    int& height)
{
    if (!self || visibleRow<0 || visibleRow>=14)
        return false;

    BYTE* p=(BYTE*)self;
    BYTE* begin=*reinterpret_cast<BYTE**>(p+0x50);
    BYTE* end=*reinterpret_cast<BYTE**>(p+0x58);

    if (!begin || !end || end<begin)
        return false;

    ptrdiff_t bytes=end-begin;
    if (bytes<0 || (bytes%0x14)!=0)
        return false;

    count=(int)(bytes/0x14);
    int scroll=*reinterpret_cast<int*>(p+0xAC);
    actualIndex=scroll+visibleRow;

    if (count<=0 ||
        scroll<0 ||
        actualIndex<0 ||
        actualIndex>=count)
        return false;

    BYTE* rec=begin+(ptrdiff_t)actualIndex*0x14;
    width=*reinterpret_cast<int*>(rec+0x00);
    height=*reinterpret_cast<int*>(rec+0x04);

    if (width<=0 || height<=0)
        return false;

    return true;
}

static void SpeakSelection(int page,int index,const std::wstring& body,const char* titleKey){
    if(body.empty())return;
    if(page==gLastPage&&index==gLastIndex&&body==gLastSpoken)return;
    std::wstring speech;
    if(page!=gLastPage){speech=ResolveOrRaw(titleKey);if(!speech.empty())speech+=L". ";}
    speech+=body;
    gLastPage=page;gLastIndex=index;gLastSpoken=body;
    T7Speech::Say(speech.c_str());
}
static void ReadSelection(void* self) {
    if(!self)return;
    if (self!=gLastOwner) {
        gLastOwner=self;
        gLastPage=-999;
        gLastIndex=-999;
        gLastSpoken.clear();
    }
    BYTE* p=(BYTE*)self;
    int page=*reinterpret_cast<int*>(p+OFF_PAGE);
    int index=*reinterpret_cast<int*>(p+OFF_SELECTED);
    if(page==0&&index>=0&&index<PRIMARY_COUNT){
        const char* key=PrimaryKey(index);if(!key||!*key)return;
        auto body=ResolveOrRaw(key);auto value=ValueFor(self,index);
        if(!value.empty()){if(!body.empty())body+=L", ";body+=value;}
        NavigationContext::Append(body,index,PRIMARY_COUNT);
        SpeakSelection(page,index,body,"opt_menu_118");
    }else if(page==2&&index>=0&&index<3){
        static const char* keys[]={"opt_menu_131","opt_menu_132","opt_menu_133"};
        auto body=ResolveOrRaw(keys[index]);
        NavigationContext::Append(body,index,3);
        SpeakSelection(page,index,body,"opt_menu_336");
    }else if(page==1&&index>=0&&index<14){
        int actual,count,width,height;
        if(Page1Resolution(self,index,actual,count,width,height)){
            auto body=std::to_wstring(width)+L" x "+std::to_wstring(height)+L", "+std::to_wstring(actual+1)+T7_TEXT(L" of ",L" z ")+std::to_wstring(count);
            SpeakSelection(page,index,body,"opt_menu_335");
        }else{
            if(page!=gLastPage){auto title=ResolveOrRaw("opt_menu_335");if(!title.empty())T7Speech::Say(title.c_str());}
            gLastPage=page;gLastIndex=index;gLastSpoken.clear();
        }
    }
}

static void __fastcall Detour(void* self,int pageArg) {
    gOriginal(self,pageArg);
    ReadSelection(self);
}

// The native value renderer is also called after left/right changes. The
// old selection hook only updates page/cursor decorations. Read only the
// selected row after the game has rendered it; bulk refreshes stay quiet.
static void __fastcall ValueDetour(void* self,int pageArg,int row) {
    gValueOriginal(self,pageArg,row);
    if (!self) return;
    BYTE* p=static_cast<BYTE*>(self);
    if (pageArg!=*reinterpret_cast<int*>(p+OFF_PAGE) ||
        row!=*reinterpret_cast<int*>(p+OFF_SELECTED)) return;
    ReadSelection(self);
}

static bool Install() {
    static const BYTE expected[18]={
        0x40,0x53,
        0x48,0x83,0xEC,0x20,
        0x48,0x8B,0xD9,
        0x83,0xEA,0x01,
        0x0F,0x84,0x95,0x00,0x00,0x00
    };

    if (!Patch::Install(gHook,RVA_HOOK,(void*)&Detour,expected,18,true,14,18))
        return false;
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    // 0x1404BD650: three arguments, whole instructions, no relocation.
    static const BYTE valueExpected[18]={
        0x48,0x89,0x5C,0x24,0x10,
        0x48,0x89,0x74,0x24,0x20,
        0x57,0x48,0x81,0xEC,0x70,0x01,0x00,0x00
    };
    if (!Patch::Install(gValueHook,0x004BD650,(void*)&ValueDetour,valueExpected,18))
        return false;
    gValueOriginal=reinterpret_cast<ValueFn>(gValueHook.trampoline);
    return true;
}
}


// ============================================================
// Practice Command List — exact selected command
// ============================================================
namespace PracticeCommandList {
constexpr uintptr_t RVA_HOOK=0x0048E720;
constexpr size_t OFF_SET_INDEX=0x188;
constexpr size_t SET_STRIDE=0x60;
constexpr size_t OFF_RECORD_BEGIN=0x80;
constexpr size_t OFF_RECORD_END=0x88;
constexpr size_t OFF_SELECTED=0x9C;
constexpr size_t RECORD_STRIDE=0x20;

using Fn=void(__fastcall*)(void*,int,int*,int);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static int gLastSet=-999;
static int gLastIndex=-999;
static std::wstring gLastText;
static void* gMovie=nullptr;
static void Close(void* movie){
    if(movie==gMovie){gMovie=nullptr;gLastSet=-999;gLastIndex=-999;gLastText.clear();}
}


static std::wstring ResolveOrRaw(const char* s) {
    if (!s || !*s) return L"";
    std::wstring w=T7Loc::Resolve(s);
    if (w.empty()) w=T7Loc::ToWide(s);
    return w;
}

static void SpeakCurrent(void* self) {
    if (!self) return;
    BYTE* p=(BYTE*)self;
    void* movie=*reinterpret_cast<void**>(p+0x180);
    if(movie!=gMovie){gMovie=movie;gLastSet=-999;gLastIndex=-999;gLastText.clear();}


    int setIndex=*reinterpret_cast<int*>(p+OFF_SET_INDEX);
    // Native code uses this as an index into 0x60-byte per-set state.
    // Keep a conservative guard before doing the same.
    if (setIndex<0 || setIndex>15) return;

    BYTE* set=p+(size_t)setIndex*SET_STRIDE;

    BYTE* begin=*reinterpret_cast<BYTE**>(set+OFF_RECORD_BEGIN);
    BYTE* end=*reinterpret_cast<BYTE**>(set+OFF_RECORD_END);
    int selected=*reinterpret_cast<int*>(set+OFF_SELECTED);

    if (!begin || !end || end<begin || selected<0) return;
    ptrdiff_t bytes=end-begin;
    if (bytes<0 || (bytes%(ptrdiff_t)RECORD_STRIDE)!=0) return;
    int count=(int)(bytes/(ptrdiff_t)RECORD_STRIDE);
    if (selected>=count) return;

    BYTE* rec=begin+(ptrdiff_t)selected*RECORD_STRIDE;

    // Exact fields used by native selected-command renderer:
    // +0x00 -> $name_cmd
    // +0x08 -> $command
    // +0x14 -> $command_num (signed 16-bit)
    const char* nameRaw=*reinterpret_cast<const char**>(rec+0x00);
    const char* commandRaw=*reinterpret_cast<const char**>(rec+0x08);
    int number=(int)*reinterpret_cast<int16_t*>(rec+0x14);

    std::wstring name=ResolveOrRaw(nameRaw);
    std::wstring command=PracticeCommandText::Decode(ResolveOrRaw(commandRaw));

    // Native Command List renderer adds these exact semantic tags
    // from record flags:
    //
    // +0x17 != 0 -> append <#difficulty> exactly +0x18 times
    // +0x1B != 0 -> append <#power>
    // +0x1C != 0 -> append <#screw>   (Tailspin / Screw Attack)
    // +0x1E != 0 -> append <#homing>
    // +0x1F != 0 -> append <#wallbound>
    //
    // V2.80 correction: native helper 0x1404C9870 returns <#screw> here.
    // The independent <#rs> token belongs to the right-stick glyph.
    int difficultyCount=0;
    if (*(rec+0x17)!=0)
        difficultyCount=(int)*(rec+0x18);

    bool isPower=*(rec+0x1B)!=0;

    // VERIFIED: record+0x1C emits the native <#screw> property tag via
    // helper 0x1404C9870. The supported EXE's formatter table maps screw>
    // to $ART_SCREW, while rs> maps separately to $RS (right stick).
    bool isTailspin=*(rec+0x1C)!=0;

    bool isHoming=*(rec+0x1E)!=0;
    bool isWallBound=*(rec+0x1F)!=0;

    std::wstring text=std::to_wstring(selected+1)+T7_TEXT(L" of ",L" z ")+std::to_wstring(count);

    if (!name.empty()) {
        if (!text.empty()) text+=L", ";
        text+=name;
    }
    if (!command.empty() && command!=name) {
        if (!text.empty()) text+=L", ";
        text+=command;
    }

    if (difficultyCount>0) {
        if (!text.empty()) text+=L", ";
        text+=T7_TEXT(L"Difficulty ",L"Poziom trudności ")+std::to_wstring(difficultyCount);
    }
    if (isPower) {
        if (!text.empty()) text+=L", ";
        text+=L"Power Crush";
    }
    if (isTailspin) {
        if (!text.empty()) text+=L", ";
        text+=T7_TEXT(L"Tailspin",L"Obrót w powietrzu");
    }
    if (isHoming) {
        if (!text.empty()) text+=L", ";
        text+=T7_TEXT(L"Homing",L"Atak śledzący");
    }
    if (isWallBound) {
        if (!text.empty()) text+=L", ";
        text+=T7_TEXT(L"Wall Bound",L"Odbicie od ściany");
    }

    if (text.empty()) return;

    if (setIndex==gLastSet && selected==gLastIndex && text==gLastText) return;
    gLastSet=setIndex;
    gLastIndex=selected;
    gLastText=text;
    T7Speech::SayInterrupt(text.c_str());
}

static void __fastcall Detour(void* self,int selectedArg,int* scrollBase,int updateFlag) {
    gOriginal(self,selectedArg,scrollBase,updateFlag);
    SpeakCurrent(self);
}

static bool Install() {
    // Exact first 16 bytes of 0x14048E720.
    // All are complete instructions and none is RIP-relative.
    static const BYTE expected[16]={
        0x48,0x89,0x5C,0x24,0x20,
        0x55,0x56,0x57,
        0x41,0x54,
        0x41,0x55,
        0x41,0x56,
        0x41,0x57
    };
    if (!Patch::Install(gHook,RVA_HOOK,(void*)&Detour,expected,16))
        return false;
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// Pause Menu — exact native selection
// ============================================================
namespace PauseMenu {
constexpr uintptr_t RVA_HOOK=0x004F4A00;
constexpr size_t OFF_MOVIE=0x20;
constexpr size_t OFF_ROW_PATHS=0x50;
constexpr size_t OFF_MODE=0x458;
constexpr size_t OFF_ACTION=0x460;
constexpr size_t OFF_COUNT=0x46C;
constexpr size_t OFF_CURSOR=0x474;

using Fn=void(__fastcall*)(void*,void*);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static int gLastMode=-999;
static int gLastAction=-999;
static int gLastCursor=-999;
static ScreenOwnerCache::OwnerToken gOwnerCache;
// Set only while the already-hooked PauseMenu function is executing. The
// existing global animation hook can then identify the exact native Select
// event without adding a second pause-menu hook.
static thread_local void* gActiveSelf=nullptr;

static const char* KeyForModeAction(int mode,int action) {
    // Exact mapping from native helper 0x1404F6990.
    switch(action) {
    case 0:
        return mode==8 ? "DLC_001_minigame_121" : "pause_menu_012";
    case 1:
        return "pause_menu_019";
    case 2:
        return "pause_menu_020";
    case 3:
        return "pause_menu_013";
    case 4:
        return "opt_menu_58";
    case 5:
        return "opt_menu_69";
    case 6:
        return "opt_menu_352";
    case 7:
        return nullptr;
    case 8:
        return "S2_003_qsel_001";
    case 9:
        return "pause_menu_018";
    case 10:
        return mode==4 ? "pause_menu_033" : "pause_menu_016";
    case 11:
        return "versus_msg_018";
    case 12:
        if (mode==4) return "tre_btl_024";
        if (mode==8) return "DLC_001_minigame_138";
        return "pause_menu_017";
    case 13:
        return "online_641";
    default:
        return nullptr;
    }
}

static const char* KeyFor(void* self) {
    if (!self) return nullptr;
    BYTE* p=(BYTE*)self;
    int mode=*reinterpret_cast<int*>(p+OFF_MODE);
    int action=*reinterpret_cast<int*>(p+OFF_ACTION);
    return KeyForModeAction(mode,action);
}

// V3.20.15 SAFE: every verified Pause Menu mode speaks at the native Select
// animation, before the large PauseMenu input function and Scaleform redraw
// can delay NVDA. This reuses StoryAnimationHook (RVA 0x00453950) and the
// existing PauseMenu hook; no new hook/thread is installed. Mode 7 is left on
// the legacy fallback because native helper 0x004F3F20 has no action table for it.
static bool HandleAnimation(uintptr_t callerRva,void* movie,const char* path,const char* state) {
    void* self=gActiveSelf;
    if(!self) return false;

    BYTE* p=(BYTE*)self;
    const int mode=*reinterpret_cast<int*>(p+OFF_MODE);
    if(!PauseMenuFastCursor::IsPauseSelect(callerRva,state,mode))
        return false;

    PauseMenuFastCursor::NativeModeTable modeTable{};
    if(!PauseMenuFastCursor::TableForMode(mode,modeTable))
        return false;

    // Fail closed unless the animation callback belongs to this exact pause
    // movie and to the row currently selected by the native cursor.
    void* expectedMovie=*reinterpret_cast<void**>(p+OFF_MOVIE);
    if(!movie || movie!=expectedMovie)
        return false;

    const int cursor=*reinterpret_cast<int*>(p+OFF_CURSOR);
    const int count=*reinterpret_cast<int*>(p+OFF_COUNT);
    if(cursor<0 || cursor>=count || count<=0 || count>modeTable.maxRows)
        return false;

    const char* expectedPath=*reinterpret_cast<const char**>(p+OFF_ROW_PATHS+(size_t)cursor*sizeof(void*));
    if(!path || !expectedPath || std::strcmp(path,expectedPath)!=0)
        return false;

    const uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    if(!base) return false;
    const int* table=reinterpret_cast<const int*>(base+modeTable.rva);
    const int action=PauseMenuFastCursor::ActionFromNativeTable(
        table,cursor,count,modeTable.maxRows);
    if(action<0) return false;

    const char* key=KeyForModeAction(mode,action);
    if(!key || !*key) return true;
    std::wstring text=T7Loc::Resolve(key);
    if(text.empty()) text=T7Loc::ToWide(key);
    if(text.empty()) return true;

    // Keep the legacy post-original route as a fallback, but mark this exact
    // state consumed so it cannot repeat the immediate announcement.
    gLastMode=mode;
    gLastAction=action;
    gLastCursor=cursor;
    T7Speech::SayInterrupt(text.c_str());
    return true;
}

static void __fastcall Detour(void* self,void* inputCtx) {
    // V2.76 SAFE: Pause/Practice pause screens can be reconstructed while
    // starting on the same native action/cursor. V3.20.10 performs the same
    // owner reset before native execution so the immediate Select path shares it.
    // Bind/reset before entering the native function so an immediate Select
    // callback cannot be erased by the legacy post-original owner reset.
    if (self && gOwnerCache.Changed((uintptr_t)self)) {
        gLastMode=-999;
        gLastAction=-999;
        gLastCursor=-999;
    }

    void* previousActive=gActiveSelf;
    gActiveSelf=self;
    gOriginal(self,inputCtx);
    gActiveSelf=previousActive;
    if (!self) return;

    BYTE* p=(BYTE*)self;
    int mode=*reinterpret_cast<int*>(p+OFF_MODE);
    int action=*reinterpret_cast<int*>(p+OFF_ACTION);
    int cursor=*reinterpret_cast<int*>(p+OFF_CURSOR);

    if (mode==gLastMode && action==gLastAction && cursor==gLastCursor)
        return;
    gLastMode=mode;
    gLastAction=action;
    gLastCursor=cursor;

    const char* key=KeyFor(self);
    if (!key || !*key) return;

    std::wstring text=T7Loc::Resolve(key);
    if (text.empty()) text=T7Loc::ToWide(key);
    if (!text.empty()) {
        T7Speech::SayInterrupt(text.c_str());
    }
}

static bool Install() {
    // Exact prologue of 0x1404F4A00:
    // 40 53 55 56 57 41 55 41 56 41 57 48 83 EC 30
    static const BYTE expected[15]={
        0x40,0x53,0x55,0x56,0x57,
        0x41,0x55,0x41,0x56,0x41,0x57,
        0x48,0x83,0xEC,0x30
    };
    if (!Patch::Install(gHook,RVA_HOOK,(void*)&Detour,expected,15))
        return false;
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// Sound Options — exact native six-row list
// ============================================================
namespace SoundOptions {
// V2.72 hotfix: use the native Sound Options input/update routine rather
// than the one-shot list renderer.  This keeps a single dedicated hook,
// but places it on the function that actually processes cursor and value
// changes for SW_UI_Option_Sound.
constexpr uintptr_t RVA_HOOK=0x0052D0B0;
constexpr size_t OFF_SELECTED=0x44;
constexpr size_t OFF_VALUE0=0x48;
constexpr uintptr_t RVA_KEYS=0x028595F8;
constexpr uintptr_t RVA_TOGGLE_KEYS=0x02859480;
constexpr uintptr_t RVA_VALUE_COUNTS=0x02859640;
constexpr int ROW_COUNT=6;

using Fn=void(__fastcall*)(void*,void*);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static int gLastIndex=-999;
static std::wstring gLastText;
static void* gLastOwner=nullptr;

void ResetSpeechCache() {
    gLastIndex=-999;
    gLastText.clear();
    gLastOwner=nullptr;
}

static const char* KeyFor(int index) {
    if (index<0 || index>=ROW_COUNT) return nullptr;
    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    auto table=reinterpret_cast<const char* const*>(base+RVA_KEYS);
    return table[index];
}

static int ValueFor(void* self,int index) {
    if (!self || index<0 || index>=ROW_COUNT-1) return -1;
    // Current EXE native layout used by 0x14052CE20 and the input handler:
    //   self+0x44       selected row
    //   self+0x48..58   values for rows 0..4
    // Row 5 is the action entry and has no value.
    return *reinterpret_cast<int*>((BYTE*)self+OFF_VALUE0+(size_t)index*4);
}

static int ValueCountFor(int index) {
    if (index<0 || index>=ROW_COUNT-1) return 0;
    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    auto counts=reinterpret_cast<const int*>(base+RVA_VALUE_COUNTS);
    const int count=counts[index];
    // Current native table is 11,11,11,11,2. Keep a conservative guard
    // in case the wrong executable is ever loaded.
    return (count>0 && count<=64) ? count : 0;
}

static std::wstring ValueText(int index,int value) {
    if (index<0 || index>=ROW_COUNT-1 || value<0) return L"";

    // The input routine at 0x52D0B0 uses the table at 0x2859640 as
    // value-counts, then subtracts one before comparing the current value.
    // Current EXE: 11,11,11,11,2 -> four volume sliders are 0..10 and the
    // final toggle is 0..1.  The separate 10,7,7,7,1 table contains the
    // reset/default values, NOT the maxima.
    const int count=ValueCountFor(index);
    if (count<=0 || value>=count) return L"";

    if (index<4) return std::to_wstring(value);

    // Row 4 is a two-state native option.  The exact game's own keys are
    // stored at 0x2859480: value 0/1 -> opt_menu_46 / opt_menu_81.
    if (index==4) {
        uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
        auto table=reinterpret_cast<const char* const*>(base+RVA_TOGGLE_KEYS);
        const char* key=table[value];
        if (!key || !*key) return L"";
        std::wstring text=T7Loc::Resolve(key);
        if (text.empty()) text=T7Loc::ToWide(key);
        return text;
    }

    return L"";
}

static void SpeakCurrent(void* self) {
    if (!self) return;

    if (self!=gLastOwner) {
        gLastOwner=self;
        gLastIndex=-999;
        gLastText.clear();
    }

    int index=*reinterpret_cast<int*>((BYTE*)self+OFF_SELECTED);
    if (index<0 || index>=ROW_COUNT) return;

    const char* key=KeyFor(index);
    if (!key || !*key) return;

    std::wstring label=T7Loc::Resolve(key);
    if (label.empty()) label=T7Loc::ToWide(key);

    std::wstring text=label;
    const int value=ValueFor(self,index);
    const std::wstring valueText=ValueText(index,value);
    if (!valueText.empty()) {
        if (!text.empty()) text+=L", ";
        text+=valueText;
    }
    if (text.empty()) return;
    NavigationContext::Append(text,index,ROW_COUNT);

    if (index==gLastIndex && text==gLastText) return;
    gLastIndex=index;
    gLastText=text;
    T7Speech::Say(text.c_str());
}

static void __fastcall Detour(void* self,void* inputCtx) {
    gOriginal(self,inputCtx);
    // The native routine has now applied the current input, so both the
    // selected row and its final value are read from the real game state.
    SpeakCurrent(self);
}

static bool Install() {
    // Exact first 20 bytes of the current game's Sound Options input routine
    // at 0x14052D0B0. All copied instructions are complete and contain no
    // RIP-relative operand.
    static const BYTE expected[20]={
        0x48,0x89,0x5C,0x24,0x10,
        0x48,0x89,0x6C,0x24,0x18,
        0x48,0x89,0x74,0x24,0x20,
        0x57,
        0x41,0x54,
        0x41,0x55
    };
    if (!Patch::Install(gHook,RVA_HOOK,(void*)&Detour,expected,20))
        return false;
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// Standard Dialog — exact message + selected button
// ============================================================
namespace StandardDialog {

constexpr uintptr_t RVA_MESSAGE_HOOK = 0x0049F290;
constexpr uintptr_t RVA_BUTTON_HOOK  = 0x0049F010;

using MessageFn = void(__fastcall*)(void*, const char*);
using ButtonFn  = void(__fastcall*)(void*, int);

static MessageFn gMessageOriginal=nullptr;
static ButtonFn  gButtonOriginal=nullptr;
static Patch::Hook gMessageHook;
static Patch::Hook gButtonHook;

static void* gOwner=nullptr;
static bool gFirstAnswer=false;
// True only while the hooked native message function is executing its
// original body. The shared renderer can use this to consume the same
// initial Steam $message without speaking it a second time.
static thread_local unsigned gMessageOriginalDepth=0;
static std::wstring gLastMessage;
static int gLastButton=-999;
static std::wstring gLastButtonText;

static int DialogCount(void* self) {
    if (!self) return 0;
    BYTE* p=(BYTE*)self;
    BYTE* begin=*reinterpret_cast<BYTE**>(p+0x00);
    BYTE* end=*reinterpret_cast<BYTE**>(p+0x08);
    if (!begin || !end || end<begin) return 0;
    ptrdiff_t bytes=end-begin;
    if (bytes<0 || (bytes%0x20)!=0) return 0;
    const int count=(int)(bytes/0x20);
    return (count>0 && count<=64) ? count : 0;
}

static const char* ReadDialogString(void* self,int index) {
    if (!self || index<0) return nullptr;

    BYTE* p=(BYTE*)self;
    BYTE* begin=*reinterpret_cast<BYTE**>(p+0x00);
    BYTE* end=*reinterpret_cast<BYTE**>(p+0x08);
    if (!begin || !end || end<begin) return nullptr;

    ptrdiff_t bytes=end-begin;
    if (bytes<0 || (bytes%0x20)!=0) return nullptr;
    int count=(int)(bytes/0x20);
    if (index>=count) return nullptr;

    BYTE* rec=begin+(size_t)index*0x20;

    // Exact string-object layout used by the native dialog renderer:
    // +0x18 >= 0x10 -> +0x00 is heap pointer
    // +0x18 <  0x10 -> characters are stored inline at +0x00.
    size_t capacity=*reinterpret_cast<size_t*>(rec+0x18);
    const char* str=(capacity>=0x10)
        ? *reinterpret_cast<const char**>(rec+0x00)
        : reinterpret_cast<const char*>(rec+0x00);

    return (str && *str) ? str : nullptr;
}

static void __fastcall MessageDetour(void* self,const char* key) {
    ++gMessageOriginalDepth;
    gMessageOriginal(self,key);
    --gMessageOriginalDepth;

    if (!key || !*key) return;

    // Native 0x14049F290 passes the same RDX key to the standard
    // Tekken text renderer for $message.
    std::wstring text=T7Loc::Resolve(key);
    if (text.empty()) text=T7Loc::ToWide(key);
    if (text.empty()) return;
    // Explicit native message assignment starts a fresh question, even if identical.
    gOwner=self;
    gFirstAnswer=true;

    gLastMessage=text;
    gLastButton=-999;
    gLastButtonText.clear();
    T7Speech::SayInterrupt(text.c_str());
}

static void __fastcall ButtonDetour(void* self,int selectedIndex) {
    gButtonOriginal(self,selectedIndex);

    if(self!=gOwner){gOwner=self;gLastButton=-999;gLastButtonText.clear();gFirstAnswer=false;}
    const char* raw=ReadDialogString(self,selectedIndex);
    if (!raw || !*raw) return;

    // Button entries are already prepared/localized by the dialog model.
    std::wstring text=T7Loc::ToWide(raw);
    if (text.empty()) return;
    NavigationContext::Append(text,selectedIndex,DialogCount(self));

    if (selectedIndex==gLastButton && text==gLastButtonText) return;
    gLastButton=selectedIndex;
    gLastButtonText=text;
    if(gFirstAnswer){gFirstAnswer=false;T7Speech::SayAppend(text.c_str());}
    else T7Speech::SayInterrupt(text.c_str());
}

static bool InsideMessageOriginal() { return gMessageOriginalDepth!=0; }

static bool Install() {
    // 0x14049F290
    static const BYTE msgExpected[16]={
        0x48,0x83,0xEC,0x38,
        0x48,0x85,0xD2,
        0x74,0x2B,
        0x48,0x8B,0x89,0x88,0x00,0x00,0x00
    };

    // 0x14049F010
    static const BYTE btnExpected[18]={
        0x40,0x53,0x55,0x57,
        0x48,0x81,0xEC,0xB0,0x00,0x00,0x00,
        0x48,0x8B,0x05,0x3E,0x8A,0x01,0x03
    };

    // The stolen message prologue contains JE +2Bh at offset 7. It must be
    // relocated; memcpy would make it branch relative to the trampoline.
    if (!Patch::InstallRel8Jcc(
        gMessageHook,RVA_MESSAGE_HOOK,(void*)&MessageDetour,
        msgExpected,16,7))
        return false;
    gMessageOriginal=reinterpret_cast<MessageFn>(gMessageHook.trampoline);

    if (!Patch::Install(
        gButtonHook,RVA_BUTTON_HOOK,(void*)&ButtonDetour,
        btnExpected,18,true,14,18)) {
        Patch::Uninstall(gMessageHook);
        gMessageOriginal=nullptr;
        return false;
    }
    gButtonOriginal=reinterpret_cast<ButtonFn>(gButtonHook.trampoline);
    return true;
}
}



// ============================================================
// Rematch / post-match menu — exact native five-row selection
// ============================================================
namespace RematchMenu {

constexpr uintptr_t RVA_HOOK=0x00528870;
constexpr size_t OFF_CURRENT=0x28;
constexpr size_t OFF_PREVIOUS=0x2C;

using Fn=void(__fastcall*)(void*,void*);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static int gLast=-999;
static std::wstring gLastText;
static ScreenOwnerCache::OwnerToken gOwnerCache;

static const char* KeyFor(int index) {
    // Exact five visible rows created by native SwfRematchMenu code.
    switch(index) {
    case 0: return "versus_msg_008";
    case 1: return "S2_003_qsel_000";
    case 2: return "versus_msg_017";
    case 3: return "pause_menu_005";
    case 4: return "pause_menu_006";
    default:return nullptr;
    }
}

static void __fastcall Detour(void* self,void* inputCtx) {
    gOriginal(self,inputCtx);
    if (!self) return;
    if (gOwnerCache.Changed((uintptr_t)self)) {
        gLast=-999;
        gLastText.clear();
    }

    int current=*reinterpret_cast<int*>((BYTE*)self+OFF_CURRENT);
    if (current<0 || current>4) return;

    const char* key=KeyFor(current);
    if (!key || !*key) return;

    std::wstring text=T7Loc::Resolve(key);
    if (text.empty()) text=T7Loc::ToWide(key);
    if (text.empty()) return;
    NavigationContext::Append(text,current,5);

    if (current==gLast && text==gLastText) return;
    gLast=current;
    gLastText=text;
    T7Speech::SayInterrupt(text.c_str());
}

static bool Install() {
    // Exact first 19 bytes of VA 0x140528870.
    // The final copied instruction is RIP-relative and is relocated.
    static const BYTE expected[19]={
        0x48,0x89,0x5C,0x24,0x18,
        0x55,0x56,0x57,
        0x48,0x83,0xEC,0x60,
        0x48,0x8B,0x05,0xDD,0xF1,0xF8,0x02
    };
    if (!Patch::Install(
        gHook,RVA_HOOK,(void*)&Detour,expected,19,
        true,15,19))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// Game Options — exact native nine-row menu + current values
// ============================================================
namespace GameOptions {

constexpr uintptr_t RVA_HOOK=0x004B9FD0;
constexpr size_t OFF_SELECTED=0x44;
constexpr size_t OFF_VALUES=0x48;

constexpr uintptr_t RVA_LABELS=0x0282AED0;
constexpr uintptr_t RVA_ROW0_VALUES=0x0282AC68;
constexpr uintptr_t RVA_ROW1_VALUES=0x0282AC88;
constexpr uintptr_t RVA_ROW2_VALUES=0x0282ACB0;
constexpr uintptr_t RVA_ROW3_VALUES=0x0282ACD8;
constexpr uintptr_t RVA_ROW3_SPECIAL=0x0282AD00;
constexpr uintptr_t RVA_ROW4_VALUES=0x0282AD08;
constexpr uintptr_t RVA_ROW5_VALUES=0x0282AD18;
constexpr uintptr_t RVA_ROW6_VALUES=0x0282AD28;
constexpr uintptr_t RVA_ROW7_VALUES=0x0282AD38;

using Fn=void(__fastcall*)(void*,void*);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static int gLastRow=-999;
static int gLastValue=-999;
static std::wstring gLastText;
static void* gLastOwner=nullptr;

void ResetSpeechCache() {
    gLastRow=-999;
    gLastValue=-999;
    gLastText.clear();
    gLastOwner=nullptr;
}

static const char* PtrAt(uintptr_t rva,int index) {
    if (index<0) return nullptr;
    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    auto table=reinterpret_cast<const char* const*>(base+rva);
    return table[index];
}

static std::wstring ExactValueText(int row,int value) {
    const char* s=nullptr;
    bool localized=false;

    switch(row) {
    case 0:
        if (value>=0 && value<4) s=PtrAt(RVA_ROW0_VALUES,value);
        break;
    case 1:
        if (value>=0 && value<5) {
            s=PtrAt(RVA_ROW1_VALUES,value);
            localized=true;
        }
        break;
    case 2:
        if (value>=0 && value<5) s=PtrAt(RVA_ROW2_VALUES,value);
        break;
    case 3:
        if (value>=0 && value<5) s=PtrAt(RVA_ROW3_VALUES,value);
        else if (value==5) {
            s=*reinterpret_cast<const char**>(
                (uintptr_t)GetModuleHandleW(nullptr)+RVA_ROW3_SPECIAL);
            localized=true;
        }
        break;
    case 4:
        if (value>=0 && value<2) {
            s=PtrAt(RVA_ROW4_VALUES,value);
            localized=true;
        }
        break;
    case 5:
        if (value>=0 && value<2) {
            s=PtrAt(RVA_ROW5_VALUES,value);
            localized=true;
        }
        break;
    case 6:
        if (value>=0 && value<2) {
            s=PtrAt(RVA_ROW6_VALUES,value);
            localized=true;
        }
        break;
    case 7:
        if (value>=0 && value<2) {
            s=PtrAt(RVA_ROW7_VALUES,value);
            localized=true;
        }
        break;
    default:
        break;
    }

    if (!s || !*s) return L"";
    if (localized) {
        std::wstring w=T7Loc::Resolve(s);
        if (!w.empty()) return w;
    }
    return T7Loc::ToWide(s);
}

static void Speak(void* self) {
    if (!self) return;

    if (self!=gLastOwner) {
        gLastOwner=self;
        gLastRow=-999;
        gLastValue=-999;
        gLastText.clear();
    }

    int row=*reinterpret_cast<int*>((BYTE*)self+OFF_SELECTED);
    if (row<0 || row>8) return;

    const char* key=PtrAt(RVA_LABELS,row);
    if (!key || !*key) return;

    std::wstring label=T7Loc::Resolve(key);
    if (label.empty()) label=T7Loc::ToWide(key);
    if (label.empty()) return;

    int value=-1;
    std::wstring valueText;
    if (row<8) {
        value=*reinterpret_cast<int*>(
            (BYTE*)self+OFF_VALUES+(size_t)row*4);
        valueText=ExactValueText(row,value);
    }

    std::wstring text=label;
    if (!valueText.empty()) {
        text+=L", ";
        text+=valueText;
    }

    NavigationContext::Append(text,row,9);
    if (row==gLastRow && value==gLastValue && text==gLastText) return;
    gLastRow=row;
    gLastValue=value;
    gLastText=text;
    T7Speech::Say(text.c_str());
}

static void __fastcall Detour(void* self,void* inputCtx) {
    gOriginal(self,inputCtx);
    Speak(self);
}

static bool Install() {
    // VA 0x1404B9FD0. First 23 bytes are complete instructions.
    // No RIP-relative instruction is present in the stolen sequence.
    static const BYTE expected[23]={
        0x48,0x89,0x5C,0x24,0x18,
        0x55,0x56,0x57,
        0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,
        0x48,0x81,0xEC,0x80,0x00,0x00,0x00
    };
    if (!Patch::Install(
        gHook,RVA_HOOK,(void*)&Detour,expected,23))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// Player Information — exact native $PlayerName text path
// ============================================================

// ============================================================
// Player Information ranks — exact RankStruct.bin ID mapping
// ============================================================
namespace RankInformation {

constexpr uintptr_t RVA_RANK_ASSET_BUILDER=0x0032A420;
constexpr uintptr_t CALLER_PLAYERINFO_RANK=0x005078A8;
constexpr uintptr_t CALLER_PLAYERINFO_OFFLINE_RANK=0x005078EE;

// Ranked Result -> Rank Gauge exact rank asset builder return addresses.
constexpr uintptr_t CALLER_RANKGAUGE_CURRENT=0x00529CA1;
constexpr uintptr_t CALLER_RANKGAUGE_PREVIOUS=0x00529CDD;
constexpr uintptr_t CALLER_RANKGAUGE_NEXT=0x00529D69;

using Fn=void*(__fastcall*)(void* manager,void* outString,int rankId);

static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static int gRankId=-1;
static int gOfflineRankId=-1;
static uint64_t gGeneration=0;
static int gRankGaugeCurrent=-1;
static int gRankGaugePrevious=-1;
static int gRankGaugeNext=-1;
static std::wstring gLastRankGaugeSpeech;

static const char* const kRankKeys[47]={
        "dan_00",
        "dan_01",
        "dan_02",
        "dan_03",
        "dan_04",
        "dan_05",
        "dan_06",
        "dan_07",
        "dan_08",
        "dan_09",
        "dan_10",
        "dan_11",
        "dan_12",
        "dan_46",
        "dan_13",
        "dan_14",
        "dan_16",
        "dan_17",
        "dan_18",
        "dan_19",
        "dan_47",
        "dan_21",
        "dan_23",
        "dan_24",
        "dan_48",
        "dan_25",
        "dan_26",
        "dan_28",
        "dan_49",
        "dan_29",
        "dan_30",
        "dan_31",
        "dan_32",
        "dan_33",
        "dan_34",
        "dan_35",
        "dan_36",
        "dan_37",
        "dan_38",
        "dan_39",
        "dan_40",
        "dan_41",
        "dan_42",
        "dan_43",
        "dan_44",
        "dan_45",
        "S4_000_rankname_000"
};

static const char* const kRankFallback[47]={
        "nyumonsei",
        "9kyu",
        "8kyu",
        "7kyu",
        "6kyu",
        "5kyu",
        "4kyu",
        "3kyu",
        "2kyu",
        "1kyu",
        "shodan",
        "2dan",
        "3dan",
        "musha",
        "shihan",
        "kaiden",
        "meijin",
        "garou",
        "mouko",
        "orochi",
        "oniguma",
        "gouken",
        "maken",
        "mekken",
        "gokuken",
        "shura",
        "rasetsu",
        "ragou",
        "rasen",
        "genbu",
        "byakko",
        "seiryu",
        "suzaku",
        "kentei",
        "butei",
        "seitei",
        "koutei",
        "fujin",
        "raijin",
        "kijin",
        "ryujin",
        "kenou",
        "tekkenou",
        "tekkenshin",
        "shintekkenshin",
        "tekkenshinten",
        "tekkenshinmetsu"
};

static std::wstring NameFor(int id) {
    if (id<0 || id>=47) return L"";
    const char* key=kRankKeys[id];
    if (key && *key) {
        std::wstring w=T7Loc::Resolve(key);
        if (!w.empty()) return w;
    }
    return T7Loc::ToWide(kRankFallback[id]);
}

static int RankId() { return gRankId; }
static int OfflineRankId() { return gOfflineRankId; }
static uint64_t Generation() { return gGeneration; }

static void* __fastcall Detour(void* manager,void* outString,int rankId) {
    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    uintptr_t caller=(uintptr_t)_ReturnAddress();
    uintptr_t callerRva=(caller>=base)?(caller-base):0;

    // Capture before original returns; R8D is exactly the rank ID
    // used by native Player Information to build the rank asset.
    if (callerRva==CALLER_PLAYERINFO_RANK) {
        gRankId=rankId;
        gOfflineRankId=-1;
        ++gGeneration;
    } else if (callerRva==CALLER_PLAYERINFO_OFFLINE_RANK) {
        gOfflineRankId=rankId;

    }

    return gOriginal(manager,outString,rankId);
}

// Native gauge initialization builds both players' assets, then selects self+0x10.
// Capture the displayed player's record after that selection, using the actual movie.
using GaugeFn=uintptr_t(__fastcall*)(void*,void*);
static GaugeFn gGaugeOriginal=nullptr;
static Patch::Hook gGaugeHook;
static void CaptureGauge(void* self){
    if(!self)return;
    auto data=(BYTE*)self;
    void* movie=*(void**)data;
    RankAnnouncements::BeginGauge(movie);
    const int side=*(int*)(data+0x10);
    if(!movie||side<0||side>1)return;
    const int rank=*(int*)(data+side*0x38+0x30);
    if(rank<0||rank>=47)return;
    RankAnnouncements::Put(movie,0,NameFor(rank));
    if(rank>10)RankAnnouncements::Put(movie,1,NameFor(rank-1));
    if(rank<46)RankAnnouncements::Put(movie,2,NameFor(rank+1));
    return;
}
static uintptr_t __fastcall GaugeDetour(void* self,void* context){
    auto result=gGaugeOriginal(self,context);CaptureGauge(self);return result;
}
static bool InstallGauge(){
    static const BYTE expected[]={0x48,0x89,0x5C,0x24,0x18,0x48,0x89,0x6C,0x24,0x20,0x56,0x57,0x41,0x56};
    if(!Patch::Install(gGaugeHook,0x529BD0,(void*)&GaugeDetour,expected,14))return false;
    gGaugeOriginal=reinterpret_cast<GaugeFn>(gGaugeHook.trampoline);return true;
}
static bool Install() {
    // VA 0x14032A420: exactly 14 bytes, all complete instructions.
    static const BYTE expected[14]={
        0x40,0x53,
        0x55,
        0x56,
        0x57,
        0x41,0x56,
        0x48,0x81,0xEC,0xC0,0x00,0x00,0x00
    };

    const bool gaugeOk=InstallGauge();
    if (!Patch::Install(
        gHook,RVA_RANK_ASSET_BUILDER,(void*)&Detour,expected,14))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return gaugeOk;
}
}



// ============================================================
// Character Customization item count — exact native "%d / %d"
// ============================================================
namespace CharacterCustomizeItemCount {

constexpr uintptr_t RVA_HOOK=0x00475340;

using Fn=void(__fastcall*)(void* self,int zeroBasedIndex,int totalCount);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;

static int gCurrent=0;
static int gTotal=0;
static uint64_t gGeneration=0;

static int Current() { return gCurrent; }
static int Total() { return gTotal; }
static uint64_t Generation() { return gGeneration; }

// V3.10.1: this renderer is hot.  Its `self` identity is not a safe screen
// lifetime token and must never advance speech generation by itself.
// Generation changes only with the native semantic index/count below.

static void __fastcall Detour(void* self,int zeroBasedIndex,int totalCount) {
    // The native function formats exactly:
    //   "%d / %d"
    // using (zeroBasedIndex + 1) and totalCount,
    // then writes it to "$item_count".
    if (zeroBasedIndex>=0 && totalCount>0 && zeroBasedIndex<totalCount) {
        int current=zeroBasedIndex+1;
        if (current!=gCurrent || totalCount!=gTotal) {
            gCurrent=current;
            gTotal=totalCount;
            ++gGeneration;
        }
    }

    gOriginal(self,zeroBasedIndex,totalCount);
}

static std::wstring Suffix() {
    if (gCurrent<=0 || gTotal<=0 || gCurrent>gTotal)
        return L"";

    const auto position=L", "+std::to_wstring(gCurrent)+T7_TEXT(L" of ",L" z ")+std::to_wstring(gTotal);
    return position;
}

static bool Install() {
    // VA 0x140475340
    // First 17 bytes are complete instructions:
    //   mov r11,rsp
    //   sub rsp,4B8h
    //   mov rax,[rip+...]
    // The last instruction is RIP-relative and is relocated.
    static const BYTE expected[17]={
        0x4C,0x8B,0xDC,
        0x48,0x81,0xEC,0xB8,0x04,0x00,0x00,
        0x48,0x8B,0x05,0x0F,0x27,0x04,0x03
    };

    if (!Patch::Install(
        gHook,RVA_HOOK,(void*)&Detour,expected,17,
        true,13,17))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// Character Customization selected item — exact native render map
// ============================================================
namespace CharacterCustomizeSelectedItem {

constexpr uintptr_t RVA_LIST_RENDER=0x00474210;
constexpr uintptr_t RVA_ITEM_RENDER=0x00475010;

using ListFn=void(__fastcall*)(void* self,void* listData,int rowOffset,int selectedAbsolute);
using ItemFn=void(__fastcall*)(
    void* self,
    void* itemData,
    int iconIndex,
    int nativeState,
    int nativeValue,
    int arg6,
    unsigned char arg7,
    unsigned char arg8);

static ListFn gListOriginal=nullptr;
static ItemFn gItemOriginal=nullptr;
static Patch::Hook gListHook;
static Patch::Hook gItemHook;

static int gSelectedIcon=0;       // 1..25 native dynamic field number
static int gNativeState=-1;
static uint64_t gGeneration=0;

static const wchar_t* StateName(int state) {
    // Exact native branches in VA 0x140475270..0x14047530E:
    // 3 -> Equip
    // 5 -> Lock
    // 6 -> New
    // 7 -> Store + Lock
    // other values -> Off / no semantic badge
    switch (state) {
        case 3: return T7_TEXT(L"Equip",L"Załóż");
        case 5: return T7_TEXT(L"Lock",L"Blokada");
        case 6: return T7_TEXT(L"New",L"Nowe");
        case 7: return T7_TEXT(L"Store, Lock",L"Sklep, blokada");
        default:return L"";
    }
}

static std::wstring StateSuffix() {
    const wchar_t* state=StateName(gNativeState);
    if (!state || !*state)
        return L"";

    std::wstring out=T7_TEXT(L", state ",L", stan ");
    out+=state;
    return out;
}

static uint64_t Generation() { return gGeneration; }

// V3.10.1: do not use the per-render `self` pointer as a speech owner.
// Generation changes only when selected icon/native state really changes.

static bool IsSelectedPricePath(const char* path) {
    if (!path || gSelectedIcon<1 || gSelectedIcon>25)
        return false;

    char expected[32]{};
    sprintf_s(expected,"$price_%02d",gSelectedIcon);
    return strcmp(path,expected)==0;
}

static void __fastcall ListDetour(
    void* self,void* listData,int rowOffset,int selectedAbsolute)
{
    // Native renderer computes its first icon's absolute item index as:
    //   start = self->f0 * 5
    // and, when self+0x118 != 0, includes one buffered row above:
    //   start -= 5
    //
    // The renderer then loops iconIndex 0..24.
    int selectedIcon=0;
    if (self) {
        const BYTE* p=reinterpret_cast<const BYTE*>(self);
        int scroll=*reinterpret_cast<const int*>(p+0xF0);
        bool buffered=*(p+0x118)!=0;

        int start=scroll*5-(buffered?5:0);
        int relative=selectedAbsolute-start;
        if (relative>=0 && relative<25)
            selectedIcon=relative+1;
    }

    if (selectedIcon!=gSelectedIcon) {
        gSelectedIcon=selectedIcon;
        gNativeState=-1;
        ++gGeneration;
    }

    CustomizationAccessibility::SelectItem(self,selectedAbsolute,selectedIcon);
    gListOriginal(self,listData,rowOffset,selectedAbsolute);
}

static void __fastcall ItemDetour(
    void* self,
    void* itemData,
    int iconIndex,
    int nativeState,
    int nativeValue,
    int arg6,
    unsigned char arg7,
    unsigned char arg8)
{
    if (iconIndex+1==gSelectedIcon && nativeState!=gNativeState) {
        gNativeState=nativeState;
        ++gGeneration;
    }

    CustomizationAccessibility::ItemState(iconIndex,nativeState);
    gItemOriginal(
        self,itemData,iconIndex,nativeState,
        nativeValue,arg6,arg7,arg8);
}

static bool Install() {
    // VA 0x140474210 — 14 complete bytes, no RIP-relative operand.
    static const BYTE listExpected[14]={
        0x48,0x89,0x54,0x24,0x10,
        0x53,
        0x56,
        0x57,
        0x41,0x55,
        0x48,0x83,0xEC,0x68
    };

    // VA 0x140475010 — 14 complete bytes, no RIP-relative operand.
    static const BYTE itemExpected[14]={
        0x48,0x89,0x5C,0x24,0x10,
        0x48,0x89,0x74,0x24,0x20,
        0x55,
        0x57,
        0x41,0x54
    };

    if (!Patch::Install(
        gListHook,RVA_LIST_RENDER,(void*)&ListDetour,
        listExpected,14))
        return false;

    gListOriginal=reinterpret_cast<ListFn>(gListHook.trampoline);

    if (!Patch::Install(
        gItemHook,RVA_ITEM_RENDER,(void*)&ItemDetour,
        itemExpected,14)) {
        Patch::Uninstall(gListHook);
        gListOriginal=nullptr;
        return false;
    }

    gItemOriginal=reinterpret_cast<ItemFn>(gItemHook.trampoline);
    return true;
}
}



// ============================================================
// Player Match Session List — exact selected panel + session name
// ============================================================
namespace RankedMatchListAccessibility {
int SelectedPanel();
uint64_t Generation();
bool IsSelectedPlayerNamePath(const char* path);
bool IsSelectedWinPath(const char* path);
bool IsSelectedShogoPath(const char* path);
bool IsSelectedLanguagePath(const char* path);
bool Install();
}

namespace PlayerMatchSessionRoom {
bool CaptureSetter(uintptr_t callerRva,void* movie,const char* path,const char* text);
bool CaptureRenderer(uintptr_t callerRva,void* movie,const char* path,const char* text);
bool Install();
}


// ============================================================
// Ranked Result Rank Gauge — exact Promotion state
// ============================================================

// ============================================================
// Ranked post-match Revenge / rematch messages
// ============================================================

// ============================================================
// Ranked post-match Revenge — exact final composed message
// ============================================================
namespace RevengeFinalMessage {

constexpr uintptr_t RVA_RENDERER=0x0049E910;
constexpr uintptr_t CALLER_BRANCH_A=0x0052BF38;
constexpr uintptr_t CALLER_BRANCH_B=0x0052C06F;

using Fn=void(__fastcall*)(void* movie,const char* text,int arg3,unsigned char arg4,int arg5);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;

static std::wstring gLast;
static void* gLastMovie=nullptr;

static std::wstring StripTags(const std::wstring& input) {
    std::wstring out;
    out.reserve(input.size());

    bool inTag=false;
    for (wchar_t ch:input) {
        if (ch==L'<') {
            inTag=true;
            continue;
        }
        if (ch==L'>') {
            inTag=false;
            continue;
        }
        if (!inTag)
            out.push_back(ch);
    }

    // Collapse repeated spaces created by removed markup.
    std::wstring clean;
    clean.reserve(out.size());
    bool lastSpace=false;
    for (wchar_t ch:out) {
        bool space=(ch==L' ' || ch==L'\t' || ch==L'\r' || ch==L'\n');
        if (space) {
            if (!lastSpace && !clean.empty())
                clean.push_back(L' ');
            lastSpace=true;
        } else {
            clean.push_back(ch);
            lastSpace=false;
        }
    }
    while (!clean.empty() && clean.back()==L' ')
        clean.pop_back();

    return clean;
}

static void __fastcall Detour(
    void* movie,const char* text,int arg3,unsigned char arg4,int arg5)
{
    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    uintptr_t caller=(uintptr_t)_ReturnAddress();
    uintptr_t callerRva=(caller>=base)?(caller-base):0;

    if ((callerRva==CALLER_BRANCH_A ||
         callerRva==CALLER_BRANCH_B) &&
        text && *text) {

        if (movie && movie!=gLastMovie) {
            gLastMovie=movie;
            gLast.clear();
        }

        std::wstring finalText=StripTags(T7Loc::ToWide(text));

        if (!finalText.empty() && finalText!=gLast) {
            gLast=finalText;
            std::wstring speech;
            speech+=finalText;
            T7Speech::Say(speech.c_str());
        }
    }

    gOriginal(movie,text,arg3,arg4,arg5);
}

static bool Install() {
    // VA 0x14049E910
    // First 16 bytes are complete instructions:
    // push rbp
    // push rbx
    // push rsi
    // push rdi
    // push r12
    // push r13
    // push r14
    // push r15
    // mov rbp,rsp
    static const BYTE expected[16]={
        0x40,0x55,
        0x53,
        0x56,
        0x57,
        0x41,0x54,
        0x41,0x55,
        0x41,0x56,
        0x41,0x57,
        0x48,0x8B,0xEC
    };

    if (!Patch::Install(
        gHook,RVA_RENDERER,(void*)&Detour,
        expected,16))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}


namespace RevengeMessages {

constexpr uintptr_t RVA_RESOLVE=0x00333D90;
constexpr uintptr_t CALLER_MESSAGE_095=0x0052BEE9;
constexpr uintptr_t CALLER_MESSAGE_096=0x0052C020;

// SwfRevenge routes rnkm_msg_104/100/105 through thunk 0x1402A1970,
// which tail-jumps to native renderer 0x14049E8A0. That renderer calls
// the localization resolver at 0x14049E8CE.
constexpr uintptr_t CALLER_REVENGE_RENDERER_RESOLVE=0x0049E8D3;

using Fn=const char*(__fastcall*)(void* manager,const char* key);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;

static std::wstring gLast095;
static std::wstring gLast096;
static std::wstring gLast104;
static std::wstring gLast100;
static std::wstring gLast105;

static const char* __fastcall Detour(void* manager,const char* key) {
    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    uintptr_t caller=(uintptr_t)_ReturnAddress();
    uintptr_t callerRva=(caller>=base)?(caller-base):0;

    const char* result=gOriginal(manager,key);

    if (!result || !*result)
        return result;

    if (callerRva==CALLER_REVENGE_RENDERER_RESOLVE && key) {
        std::wstring text=T7Loc::ToWide(result);

        if (strcmp(key,"rnkm_msg_104")==0) {
            if (!text.empty() && text!=gLast104) {
                gLast104=text;
                T7Speech::Say(text.c_str());
            }
            return result;
        }

        if (strcmp(key,"rnkm_msg_100")==0) {
            if (!text.empty() && text!=gLast100) {
                gLast100=text;
                T7Speech::Say(text.c_str());
            }
            return result;
        }

        if (strcmp(key,"rnkm_msg_105")==0) {
            if (!text.empty() && text!=gLast105) {
                gLast105=text;
                T7Speech::Say(text.c_str());
            }
            return result;
        }
    }

    if (callerRva==CALLER_MESSAGE_095 &&
        key && strcmp(key,"rnkm_msg_095")==0) {
        std::wstring text=T7Loc::ToWide(result);
        if (!text.empty() && text!=gLast095) {
            gLast095=text;
            T7Speech::Say(text.c_str());
        }
    } else if (callerRva==CALLER_MESSAGE_096 &&
               key && strcmp(key,"rnkm_msg_096")==0) {
        std::wstring text=T7Loc::ToWide(result);
        if (!text.empty() && text!=gLast096) {
            gLast096=text;
            T7Speech::Say(text.c_str());
        }
    }

    return result;
}

static bool Install() {
    // VA 0x140333D90
    // 16 complete bytes:
    // 40 53                push rbx
    // 48 83 EC 50          sub rsp,50h
    // 48 8B 05 xx xx xx xx mov rax,[rip+disp32]
    // 48 33 C4             xor rax,rsp
    //
    // RIP-relative MOV displacement starts at byte 9 and the
    // instruction ends at byte 13. Patch::Install relocates it.
    static const BYTE expected[16]={
        0x40,0x53,
        0x48,0x83,0xEC,0x50,
        0x48,0x8B,0x05,0xC3,0x3C,0x18,0x03,
        0x48,0x33,0xC4
    };

    if (!Patch::Install(
        gHook,RVA_RESOLVE,(void*)&Detour,
        expected,16,
        true,9,13))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}


namespace RankPromotion {

constexpr uintptr_t RVA_UPDATE=0x0052A7F0;

using Fn=void(__fastcall*)(void* self,void* arg2);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;

static int gLastPromotionState=-1;
static int gLastDemotionState=-1;
static ScreenOwnerCache::OwnerToken gOwnerCache;

static void __fastcall Detour(void* self,void* arg2) {
    gOriginal(self,arg2);

    if (!self)
        return;
    if (gOwnerCache.Changed((uintptr_t)self)) {
        gLastPromotionState=-1;
        gLastDemotionState=-1;
    }

    const unsigned char* p=
        reinterpret_cast<const unsigned char*>(self);

    const unsigned char promotion=p[0xD0];
    const unsigned char demotion=p[0xD2];

    const int promotionState=promotion?1:0;
    const int demotionState=demotion?1:0;

    if (promotionState!=gLastPromotionState) {
        gLastPromotionState=promotionState;
        if (promotion)
            T7Speech::Say(T7_TEXT(L"Promotion",L"Awans"));
    }

    if (demotionState!=gLastDemotionState) {
        gLastDemotionState=demotionState;
        if (demotion)
            T7Speech::Say(T7_TEXT(L"Demotion",L"Spadek rangi"));
    }
}

static bool Install() {
    // VA 0x14052A7F0
    // 16 complete bytes:
    // mov [rsp+08],rbx
    // push rdi
    // sub rsp,30h
    // mov eax,[rcx+0D8h]
    static const BYTE expected[16]={
        0x48,0x89,0x5C,0x24,0x08,
        0x57,
        0x48,0x83,0xEC,0x30,
        0x8B,0x81,0xD8,0x00,0x00,0x00
    };

    if (!Patch::Install(
        gHook,RVA_UPDATE,(void*)&Detour,
        expected,16))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// Result screen Fight Money detail rows — exact 5-row mapping
// ============================================================
namespace ResultFightMoneyDetails {

static const uintptr_t kTitlePathRva[5]={
    0x02857AE0,0x02857AF0,0x02857B00,0x02857B10,0x02857B20
};

static const uintptr_t kValuePathRva[5]={
    0x02857B30,0x02857B40,0x02857B50,0x02857B60,0x02857B70
};

// Exact returns after native renderer 0x1404570E0.
static const uintptr_t kTitleRendererReturn[5]={
    0x0052B5ED, // DetailTitle1
    0x0052AECD, // DetailTitle2
    0x0052B24D, // DetailTitle3
    0x0052B08D, // DetailTitle4
    0x0052ACDD  // DetailTitle5
};

static const uintptr_t kValueRendererReturn[5]={
    0x0052B6A7, // DetailValue1
    0x0052AF87, // DetailValue2
    0x0052B307, // DetailValue3
    0x0052B147, // DetailValue4
    0x0052AD9A  // DetailValue5
};

// Exact returns after alternate native setter 0x140458250.
static const uintptr_t kTitleSetterReturn[5]={
    0x0052B60B, // DetailTitle1
    0x0052AEEB, // DetailTitle2
    0x0052B26B, // DetailTitle3
    0x0052B0AB, // DetailTitle4
    0x0052ACFB  // DetailTitle5
};

static const uintptr_t kValueSetterReturn[5]={
    0x0052B6D4, // DetailValue1
    0x0052AFB4, // DetailValue2
    0x0052B334, // DetailValue3
    0x0052B174, // DetailValue4
    0x0052ADC7  // DetailValue5
};

static std::wstring gTitle[5];
static std::wstring gLastSpeech[5];
static void* gMovie=nullptr;

static void Bind(void* movie) {
    if (!movie || movie==gMovie) return;
    gMovie=movie;
    for (auto& x:gTitle) x.clear();
    for (auto& x:gLastSpeech) x.clear();
}

static int Match(
    uintptr_t callerRva,
    const char* path,
    const uintptr_t* returns,
    const uintptr_t* paths)
{
    if (!path)
        return -1;

    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    for (int i=0;i<5;i++) {
        if (callerRva==returns[i] &&
            path==reinterpret_cast<const char*>(base+paths[i]))
            return i;
    }
    return -1;
}

static bool Handle(
    void* movie,
    uintptr_t callerRva,
    const char* path,
    const char* text,
    bool renderer)
{
    const uintptr_t* titleReturns=
        renderer?kTitleRendererReturn:kTitleSetterReturn;
    const uintptr_t* valueReturns=
        renderer?kValueRendererReturn:kValueSetterReturn;

    int row=Match(callerRva,path,titleReturns,kTitlePathRva);
    if (row>=0) {
        Bind(movie);
        if (!text || !*text)
            return true;

        std::wstring title=T7Loc::Resolve(text);
        if (title.empty())
            title=T7Loc::ToWide(text);

        if (!title.empty())
            gTitle[row]=title;

        // Title is cached. The paired value call immediately after it
        // produces the single combined NVDA announcement.
        return true;
    }

    row=Match(callerRva,path,valueReturns,kValuePathRva);
    if (row>=0) {
        Bind(movie);
        if (!text || !*text)
            return true;

        std::wstring value=T7Loc::ToWide(text);
        if (value.empty())
            return true;

        std::wstring speech;
        if (!gTitle[row].empty()) {
            speech=gTitle[row];
            speech+=L", ";
            speech+=value;
        } else {
            speech=value;
        }

        if (speech!=gLastSpeech[row]) {
            gLastSpeech[row]=speech;
            T7Speech::Say(speech.c_str());
        }
        return true;
    }

    return false;
}
}


static std::wstring OnlineCharacterName(int id){
    if(id<0||id>0x38)return L"";
    auto f=CharacterSelect::Fighter((uint8_t)id);
    auto name=f.localizationKey?T7Loc::Resolve(f.localizationKey):L"";
    if(name.empty()&&f.fallback)name=f.fallback;
    return name;
}


// ============================================================
// V3.20.13 SAFE — direct Online VS fighter pair
// tekken.zip proves this helper is called exactly once from SwfMakuai init
// (call at 0x004D42F7). At helper entry, native fighter IDs are already stored
// at self+0x110 and self+0x1D8 (second side = +0xC8 stride).
// This is the one new hook in V3.20.13; existing shared text setters do not
// receive the Makuai owner and therefore cannot access these native IDs.
// ============================================================
namespace OnlineVersusMakuaiDirect {
constexpr uintptr_t RVA_MAKUAI_SETUP=0x004D55F0;
constexpr uintptr_t OFF_MOVIE=0x38;
constexpr uintptr_t OFF_LEFT_FIGHTER=0x110;
constexpr uintptr_t OFF_RIGHT_FIGHTER=0x1D8;
using Fn=void(__fastcall*)(void* self,void* context);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
constexpr uintptr_t RVA_NATIVE_NAMES_MANAGER=0x034CE7F8;
constexpr uintptr_t RVA_NATIVE_FIGHTER_KEY=0x0031E480;
constexpr uintptr_t RVA_END_ANIMATION=0x004557F0;
using EndFn=uintptr_t(__fastcall*)(void*,const char*,const char*);
static EndFn gEndOriginal=nullptr;
static Patch::Hook gEndHook;

static uintptr_t __fastcall EndDetour(void* movie,const char* path,const char* state) {
    const uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    const uintptr_t caller=(uintptr_t)_ReturnAddress();
    LoadingLifecycle::End(caller>=base?caller-base:0,(uintptr_t)movie,path,state);
    return gEndOriginal(movie,path,state);
}

static std::wstring NativeName(int id) {
    const uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    void* manager=nullptr;SIZE_T got=0;
    if(!ReadProcessMemory(GetCurrentProcess(),(void*)(base+RVA_NATIVE_NAMES_MANAGER),
                          &manager,sizeof(manager),&got)||got!=sizeof(manager))return {};
    using NameFn=const char*(__fastcall*)(void*,int);
    return LoadingLifecycle::Name(id,manager,
        reinterpret_cast<NameFn>(base+RVA_NATIVE_FIGHTER_KEY),T7Loc::Resolve);
}


template<class T>
static bool ReadSelf(void* self,uintptr_t off,T& out) {
    if(!self) return false;
    SIZE_T got=0;
    return ReadProcessMemory(GetCurrentProcess(),
        reinterpret_cast<const BYTE*>(self)+off,&out,sizeof(out),&got)!=FALSE && got==sizeof(out);
}

static void __fastcall Detour(void* self,void* context) {
    // V3.20.16 SAFE: SwfMakuai is shared by Online and Offline battle VS/loading.
    // Read the same native fighter IDs for every Makuai owner instead of
    // discarding the pair when Online mode is not armed. The already-existing
    // delayed worker still delivers one paced announcement after redraw settles.
    uintptr_t movie=0;
    int leftId=-1,rightId=-1;
    if(ReadSelf(self,OFF_MOVIE,movie) && movie)LoadingLifecycle::Begin(movie);
    if(movie &&
       ReadSelf(self,OFF_LEFT_FIGHTER,leftId) &&
       ReadSelf(self,OFF_RIGHT_FIGHTER,rightId) &&
       leftId>=0 && leftId<=0x38 && rightId>=0 && rightId<=0x38) {
        const auto left=NativeName(leftId);
        const auto right=NativeName(rightId);
        if(!left.empty() && !right.empty()) {
            std::wstring speech=left;
            speech+=L". ";
            speech+=T7_TEXT(L"Versus ",L"Kontra ");
            speech+=right;
            speech+=L".";
            uintptr_t leftNick=0,rightNick=0;
            ReadSelf(self,0x118,leftNick);
            ReadSelf(self,0x1E0,rightNick);
            OnlineVersusLoadingReader::QueueDirectSpeech(
                movie,leftId,rightId,speech,GetTickCount64(),leftNick,rightNick,left,right);
        }
    }
    gOriginal(self,context);
}

static bool Install() {
    static const BYTE expected[20]={
        0x40,0x55,0x53,0x57,0x41,0x54,0x41,0x55,0x41,0x56,
        0x41,0x57,0x48,0x8D,0xAC,0x24,0xD0,0xFE,0xFF,0xFF
    };
    // Verified 18-byte whole-instruction prologue; no relative operand.
    static const BYTE endExpected[18]={0x40,0x55,0x56,0x57,0x41,0x57,0x48,0x8D,0x6C,0x24,0x88,0x48,0x81,0xEC,0x78,0x01,0x00,0x00};
    if(!Patch::Install(gEndHook,RVA_END_ANIMATION,(void*)&EndDetour,endExpected,18))return false;
    gEndOriginal=reinterpret_cast<EndFn>(gEndHook.trampoline);
    if(!Patch::Install(gHook,RVA_MAKUAI_SETUP,(void*)&Detour,expected,20)) {
        Patch::Uninstall(gEndHook);gEndOriginal=nullptr;return false;
    }
    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}
namespace PlayerMatchSessionList {

constexpr uintptr_t RVA_CURSOR_RENDERER=0x00509980;
constexpr uintptr_t RVA_TEXT_RENDERER=0x004570E0;
constexpr uintptr_t RVA_SESSIONNAME_RETURN=0x0050CDE0;

// V111 SAFE: Player Match Session List host-language text.
// Exact native renderer calls in the session-row builder.
constexpr uintptr_t RVA_SESSION_HOST_LANGUAGE_RETURN=0x0050D42E;
constexpr uintptr_t RVA_SESSION_HOST_LANGUAGE_GLOW_RETURN=0x0050D461;

// Player Match Session Room writes its selected member title/shogo
// through this same native renderer.
constexpr uintptr_t RVA_ROOM_SHOGO_RETURN_A=0x00528514;
constexpr uintptr_t RVA_ROOM_SHOGO_RETURN_B=0x00528540;

// Session Room language text goes through the same native renderer.
// The adjacent "$Language%d_Glow" field is intentionally ignored to
// avoid duplicate speech.
constexpr uintptr_t RVA_ROOM_LANGUAGE_RETURN=0x00528628;

// Ranked Match Challenger: one opponent only, so no panel filter is needed.
// Exact language write through the same native renderer.
constexpr uintptr_t RVA_RANKED_CHALLENGER_LANGUAGE_RETURN=0x005231D7;

// V115 SAFE: Ranked Match Challenger native constructor fields.
// These four fields are rendered consecutively through the already-hooked
// shared renderer 0x004570E0.  The renderer receives Tekken localization
// keys directly; V115 resolves them through the game's own resolver and
// speaks one combined utterance after $Button2 to avoid NVDA interruption.
constexpr uintptr_t RVA_RANKED_CHALLENGER_TITLE_RETURN=0x00524764;
constexpr uintptr_t RVA_RANKED_CHALLENGER_MESSAGE1_RETURN=0x0052478B;
constexpr uintptr_t RVA_RANKED_CHALLENGER_BUTTON1_RETURN=0x005247B2;
constexpr uintptr_t RVA_RANKED_CHALLENGER_BUTTON2_RETURN=0x005247D9;

// Ranked Match MatchList headings.
// Exact native calls use localization keys:
//   $Title1 <- menu_main_14
//   $Title2 <- rnkm_msg_002
constexpr uintptr_t RVA_RANKED_TITLE1_RETURN=0x00525A22;
constexpr uintptr_t RVA_RANKED_TITLE2_RETURN=0x00525A49;

// V213 SAFE NEW: native left/right rank text fields.
// Reverse-engineered call uses existing shared renderer 0x1404570E0.
// Exact renderer return is shared by the branch-selected $Rank_L/$Rank_R path.
constexpr uintptr_t RVA_NATIVE_RANK_LR_RETURN=0x004C2B64;
static std::wstring gLastNativeRankL;
static std::wstring gLastNativeRankR;

// V216 SAFE NEW: previously unread native UI values.
// Exact direct calls to the already-hooked shared renderer 0x1404570E0.
constexpr uintptr_t RVA_CUSTOMIZE_ITEMNAME_RETURN=0x00505B47;
constexpr uintptr_t RVA_PLAYSIDE_LEFT_RETURN=0x00515810;
constexpr uintptr_t RVA_PLAYSIDE_LEFT_EFFECT_RETURN=0x00515837;
constexpr uintptr_t RVA_PLAYSIDE_RIGHT_RETURN=0x0051585E;
constexpr uintptr_t RVA_PLAYSIDE_RIGHT_EFFECT_RETURN=0x00515885;
static std::wstring gLastCustomizeNativeItemName;
static std::wstring gLastPlayingStatsRight;
static std::wstring gLastPlayingStatsRightEffect;

// V217 SAFE NEW: additional native fields through shared renderer 0x1404570E0.
constexpr uintptr_t RVA_NATIVE_PLAYERNAME_L_RETURN=0x0047FFCF;
constexpr uintptr_t RVA_NATIVE_PLAYERNAME_R_RETURN=0x0047FFE4;
constexpr uintptr_t RVA_NATIVE_WINS_R_RETURN=0x0048001F;
constexpr uintptr_t RVA_NATIVE_CHARA_NAME_RETURN=0x0051B6F9;
static std::wstring gLastNativePlayerNameL;
static std::wstring gLastNativePlayerNameR;
static std::wstring gLastNativeWinsR;
static std::wstring gLastNativeCharaName;
static int gLastNativeCharaSlot=-1;

// V116 SAFE: native fixed dialog rendered by the already-hooked shared
// renderer 0x004570E0. Exact native constructor sequence:
//   $Button  <- com_ok
//   $Message <- S2_003_ESRB_000
constexpr uintptr_t RVA_NATIVE_ESRB_DIALOG_BUTTON_RETURN=0x0049F449;
constexpr uintptr_t RVA_NATIVE_ESRB_DIALOG_MESSAGE_RETURN=0x0049F46F;

// V120 SAFE: Ultimate Tekken Bowl native button-help text.
// The same game localization key DLC_001_minigame_129 is rendered through
// the already-hooked shared renderer for left/right button-help fields.
// V126 SAFE: SW_UI_Dialog_IconHelp native save/load alert content.
// Exact shared-renderer calls in the native constructor.
constexpr uintptr_t RVA_ICONHELP_MESSAGE_RETURN=0x0052C37F;
constexpr uintptr_t RVA_ICONHELP_MESSAGE2_RETURN=0x0052C3A5;
constexpr uintptr_t RVA_ICONHELP_MESSAGE3_RETURN=0x0052C3CB;
constexpr uintptr_t RVA_ICONHELP_BUTTON_RETURN=0x0052C3F1;

// V127 SAFE: dynamic native dialog messages.
// SW_UI_Dialog_Steam and SW_UI_Dialog_Image both pass their already-built
// message text through the existing shared renderer into `$message`.
constexpr uintptr_t RVA_DIALOG_STEAM_MESSAGE_RETURN=0x0049F2C4;
// V130 SAFE: the same Steam `$message` is also refreshed through the
// already-hooked shared text setter 0x00458250.
constexpr uintptr_t RVA_DIALOG_STEAM_MESSAGE_SETTER_RETURN=0x0049F30E;
constexpr uintptr_t RVA_DIALOG_IMAGE_MESSAGE_RETURN=0x004A0BC4;

// V131 SAFE: SW_UI_Dialog_InputText native static prompt/confirmation/button fields.
constexpr uintptr_t RVA_INPUTTEXT_TEXT_A_RETURN=0x004A157E;
constexpr uintptr_t RVA_INPUTTEXT_CONFIRM1_A_RETURN=0x004A15D6;
constexpr uintptr_t RVA_INPUTTEXT_CONFIRM2_A_RETURN=0x004A15FD;
constexpr uintptr_t RVA_INPUTTEXT_BUTTON1_A_RETURN=0x004A1655;
constexpr uintptr_t RVA_INPUTTEXT_TEXT_B_RETURN=0x004A167B;
constexpr uintptr_t RVA_INPUTTEXT_CONFIRM1_B_RETURN=0x004A16D3;
constexpr uintptr_t RVA_INPUTTEXT_CONFIRM2_B_RETURN=0x004A16FA;
constexpr uintptr_t RVA_INPUTTEXT_BUTTON1_B_RETURN=0x004A1752;
constexpr uintptr_t RVA_INPUTTEXT_TEXT_C_RETURN=0x004A177F;
constexpr uintptr_t RVA_INPUTTEXT_CONFIRM1_C_RETURN=0x004A17D7;
constexpr uintptr_t RVA_INPUTTEXT_CONFIRM2_C_RETURN=0x004A17FE;
constexpr uintptr_t RVA_INPUTTEXT_BUTTON1_C_RETURN=0x004A1856;
constexpr uintptr_t RVA_INPUTTEXT_TEXT_D_RETURN=0x004A1883;
constexpr uintptr_t RVA_INPUTTEXT_CONFIRM1_D_RETURN=0x004A18DB;
constexpr uintptr_t RVA_INPUTTEXT_CONFIRM2_D_RETURN=0x004A1902;
constexpr uintptr_t RVA_INPUTTEXT_BUTTON1_D_RETURN=0x004A195A;
constexpr uintptr_t RVA_INPUTTEXT_BUTTON2_RETURN=0x004A1981;

// V132 SAFE: live typed text update.
// SwfDialogInputText writes the current native input buffer to `$InputText`
// through the already-hooked shared setter 0x00458250.
constexpr uintptr_t RVA_INPUTTEXT_LIVE_TEXT_SETTER_RETURN=0x004A20E0;

// V174 SAFE: SW_UI_ChatWindow live native input text.
// Empty/reset writes use a separate caller and are intentionally ignored.
constexpr uintptr_t RVA_CHATWINDOW_LIVE_INPUT_RETURN=0x004897E7;
static std::wstring gLastChatWindowInput;

// V141 SAFE: live native `$ConfirmInputText` updates in three dialog branches.
constexpr uintptr_t RVA_CONFIRM_INPUTTEXT_LIVE_A_RETURN=0x004A107C;
constexpr uintptr_t RVA_CONFIRM_INPUTTEXT_LIVE_B_RETURN=0x004A1255;
constexpr uintptr_t RVA_CONFIRM_INPUTTEXT_LIVE_C_RETURN=0x004A143E;

// ============================================================
// ============================================================
// V196 SAFE HUGE BUILD: 24 contextual speech improvements
// Option Windows + Leaderboard + Story + JukeBox + Tekken Bowl
// Existing proven native fields only; no new hooks.
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// ============================================================
// V233.3 HOTFIX: fix C2065 by moving Result Total cache to shared scope.
// ============================================================
// V233.2 HOTFIX: fix C2065 result-total cache declarations.
// ============================================================
// V233.1 HOTFIX: Current rank is announced in English.
// ============================================================
// V233 SAFE FOCUSED BUILD: Rank Gauge previous/next rank context.
// Speaks only Previous rank and Next rank; current rank remains internal.
// No new hooks/RVAs.
// ============================================================
// V232 SAFE VERY HUGE BUILD: comprehensive stale-cache reset expansion.
// Fixes V231 duplicate result-cache declarations and resets Replay, Gallery,
// session/room and unlock/banner speech on real screen-flow entry.
// No new hooks/RVAs.
// ============================================================
// V231 SAFE VERY HUGE BUILD: stale-cache coverage expansion.
// More proven native-field caches are reset on real screen entry.
// No new hooks/RVAs.
// ============================================================
// V230.1 HOTFIX: fix C2064 lambda-call arity mismatches introduced by
// content-only cleanup. Keeps all V230 functionality.
// ============================================================
// V230 SAFE VERY HUGE BUILD: selection re-announcement reliability.
// Fixes real blind-navigation gaps where equal/revisited native values could
// be suppressed by stale caches. No new hooks/RVAs.
// ============================================================
// V229 SAFE VERY HUGE BUILD: command-list + dead-label cleanup.
// Removes generated command numbering and strips obsolete label metadata
// from content-only aggregators. No new hooks/RVAs.
// ============================================================
// V228 SAFE VERY HUGE BUILD: deep residual speech audit.
// Removes generated wording missed by earlier content-only passes.
// No new hooks/RVAs.
// ============================================================
// V227 SAFE VERY HUGE BUILD: third content-only completion batch.
// Removes another large set of generated navigation/field wording from
// already-proven native paths. No new hooks or RVAs.
// ============================================================
// V226.1 HOTFIX: Steam/Image dialogs speak native message only.
// ============================================================
// V226 SAFE HUGE BUILD: second global content-only completion batch.
// Removes remaining generated navigation/field boilerplate from many
// already-proven native accessibility paths. No new hooks/RVAs.
// ============================================================
// V225.2 HOTFIX: News speaks native content only.
// Large/small panel and title/body labels remain internal matching metadata.
// ============================================================
// V225 SAFE HUGE BUILD: global content-only completion pass.
// Large batch removing remaining generated screen, field, button and
// positional boilerplate while retaining native content/state.
// ============================================================
// V224 SAFE: content-only composite cleanup.
// Removes the remaining generated labels from grouped Profile, Online
// Player List, frame-data and similar multi-value announcements.
// ============================================================
// V223 SAFE: content-only speech policy.
// Removes generated screen/field/position boilerplate from single-value
// announcements. Native/localized content is spoken directly.
// ============================================================
// V222 SAFE: further high-frequency speech shortening.
// Title-message and Information Bar fields speak only native text.
// Main Menu speaks only the selected menu item without position boilerplate.
// ============================================================
// V221 SAFE: shorter high-frequency speech for faster NVDA navigation.
// Standard dialog buttons speak only their text; Character Select speaks
// only character names (CPU prefix is retained only for CPU opponent context).
// ============================================================
// V220 SAFE HUGE BUILD: Profile/Player Information blind-navigation completion pass.
// Proven existing fields only; no new hooks/RVAs.
// ============================================================
// V219 SAFE HUGE BUILD: one new native field + broad proven-screen context pass.
// Existing shared hooks only; no guessed screen semantics.
// ============================================================
// V218 SAFE HUGE BUILD: native left/right option-command panel.
// 15 previously unread native field types, 25 exact writer callsites.
// Existing shared renderer/setter only. No new hooks.
// ============================================================
// V217 SAFE HUGE BUILD: 4 new native fields + 14 blind-navigation repairs.
// Existing shared renderer only; no new hooks or guessed hook RVAs.
// ============================================================
// V216 SAFE HUGE BUILD: genuinely new native UI fields + coverage repairs.
// Existing shared renderer only; no new hooks.
// ============================================================
// V215 SAFE HUGE BUILD: blind-first screen identity and speech repairs.
// Existing proven native routes only. No new hook / no guessed RVA.
// ============================================================
// V214 SAFE HUGE BUILD: 22 coverage repairs and blind-navigation fixes.
// Existing proven native paths only; no new hook.
// ============================================================
// V213 SAFE HUGE BUILD: new native rank fields + coverage repairs.
// Goal: close real blind-access gaps using existing hooks only.
// ============================================================
// V212 SAFE HUGE BUILD: 22 screen/position/action context improvements.
// Offline/Options, Tournament flow, Result details, Replay, Practice,
// Gallery and customization state. Existing hooks only.
// ============================================================
// V211 SAFE HUGE BUILD: 24 navigation/state structure improvements.
// Play Side, Gallery, Button Mapping, Controller Setup, Create Session,
// Rank flows, Replay favorite state, Customization rarity, Revenge final.
// Existing hooks only; no new hooks.
// ============================================================
// V210 SAFE HUGE BUILD: 28 navigation/context accessibility improvements.
// Main/Online/Pause/Options/Dialogs/Practice/Customization/Revenge.
// Existing hooks only; no new hooks.
// ============================================================
// V209 SAFE: activate 9 Tournament Session labels in the live V192 handler.
// Fixes V200 shadowing. Existing hooks only.
// ============================================================
// V208 SAFE HUGE BUILD: 6 genuinely new Gallery native fields.
// Existing shared renderer only. No new hooks.
// ============================================================
// V207.1 HOTFIX: namespace qualification for V207 renderer-side fields.
// Fixes MSVC C2065 errors. No logic/RVA/hook changes.
// ============================================================
// V207 SAFE HUGE BUILD: 12 genuinely new Profile / Playing Stats fields
// Existing renderer/setter hooks only. No new hooks.
// ============================================================
// V206 SAFE HUGE BUILD: genuinely new native fields
// News + Options player-count + Customization overview + Result RankExp.
// Existing renderer/setter hooks only.
// ============================================================
// V205 SAFE HUGE BUILD: remove technical speech leakage
// Tournament bracket + native selection context. Existing hooks only.
// ============================================================
// V204 SAFE HUGE BUILD: remaining native group context audit
// Ranked Challenger + Bowl Results + Playing Stats + ESRB.
// Existing hooks only.
// ============================================================
// V203 SAFE HUGE BUILD: proven single-field semantic audit
// Character Select + Treasure + Result + Ranked + Story + Profile + Bowl.
// Existing hooks only.
// ============================================================
// V202 SAFE HUGE BUILD: Profile per-character statistics semantics
// 21 exact native fields receive labels derived from their proven field names.
// Existing hooks only.
// ============================================================
// V201 SAFE HUGE BUILD: remaining fixed-dialog/profile structure audit
// Profile + Room dialogs + InputText + IconHelp + Practice Counter.
// Existing hooks only.
// ============================================================
// V200 SAFE HUGE BUILD: fixed dialog/list structure audit
// Session sort + EULA controls + Password/Input/IconHelp + Ranked headings.
// Existing hooks only.
// ============================================================
// V199 SAFE HUGE BUILD: fixed-screen semantic structure audit
// Online Player List + Tournament Create + Player Match + Replay.
// No new hooks.
// ============================================================
// V198 SAFE HUGE BUILD: remaining proven contextual speech audit
// Dialogs + Story + Information + Bowl + Ranked.
// Existing hooks only.
// ============================================================
// V197 SAFE HUGE BUILD: 22 contextual accessibility improvements
// BattleLog + Gallery + Leaderboard + Options + text-entry feedback.
// Existing hooks only.
// ============================================================
// V195 SAFE HUGE BUILD: 27 accessibility speech improvements
// Profile + Player Information + Leaderboard Stats + Practice
// No new hooks; only already-proven native fields/callers are changed.
// ============================================================
// V194 SAFE LARGE BUILD: Practice readability layer (no new hooks)
// V142 SAFE: SW_UI_AttackData native text-value writes that already pass
// through the shared setter. Field names are kept exactly as native UI paths.
constexpr uintptr_t RVA_ATTACKDATA_VALUE_RETURNS[] = {
    0x0044C19F,
    0x0044D82C, 0x0044D86D,
    0x0044D9EF, 0x0044DA30,
    0x0044DBC2, 0x0044DC03,
    0x0044DD06, 0x0044DD47,
    0x0044DDD6, 0x0044DE17
};

// V176 SAFE HUGE BUILD: native Practice command/counter-attack detail fields.
// These setters/renderers are already covered by the installed shared hooks.
// Field names remain exactly as Tekken exposes them; no semantics are invented.
constexpr uintptr_t RVA_PRACTICE_COMMAND_SETTER_RETURNS[] = {
    0x0048AA5F, // $command
    0x0048AB81, // $command
    0x0048C748, // $command
    0x0048D696, // $cmd_counter_attack_l
    0x0048D6FF, // $cmd_counter_attack_l
    0x0048D73B, // $cmd_counter_attack_l
    0x0048D932, // $cmd_counter_attack_l
    0x0048DA08, // $cmd_tips
    0x0048DA46, // $damage_cmd
    0x0048F4F2, // $command
    0x0048F671, // $mark_cmd
    0x0048F6DD, // $command_num
    0x0048F85E  // $damage_cmd
};

constexpr uintptr_t RVA_PRACTICE_COUNTER_NAME_RENDER_RETURNS[] = {
    0x0048D4F5,
    0x0048D5D4,
    0x0048D63D,
    0x0048DADD,
    0x0048DB7B,
    0x0048DC19,
    0x0048DD07,
    0x0048DDA5
};

// V143 SAFE: SW_UI_PlayingStats native labels and actual displayed values.
// Labels are localized by the existing shared renderer; values are written
// through the existing shared text setter after the game formats them.
constexpr uintptr_t RVA_PLAYINGSTATS_CHARACTER_LABEL_RETURN=0x0051512F;
constexpr uintptr_t RVA_PLAYINGSTATS_STAGE_LABEL_RETURN=0x00515155;
constexpr uintptr_t RVA_PLAYINGSTATS_WORLD_LABEL_RETURN=0x0051517B;
constexpr uintptr_t RVA_PLAYINGSTATS_CHARACTER_VALUE_RETURN=0x00514E19;
constexpr uintptr_t RVA_PLAYINGSTATS_WORLD_VALUE_RETURN=0x00515059;
constexpr uintptr_t RVA_PLAYINGSTATS_STAGE_VALUE_RETURN=0x00515399;

// V207 SAFE: additional native Playing Stats title fields.
constexpr uintptr_t RVA_PLAYINGSTATS_TITLE_L_PATH=0x02850948;
constexpr uintptr_t RVA_PLAYINGSTATS_TITLE_R_PATH=0x02850970;
constexpr uintptr_t RVA_PLAYINGSTATS_TITLE_L_RETURN=0x005151CD;
constexpr uintptr_t RVA_PLAYINGSTATS_TITLE_R_RETURN=0x005151F3;

// V207 SAFE: Profile three native character-name slots.
constexpr uintptr_t RVA_PROFILE_CHARA_NAME1_PATH=0x02851FE8;
constexpr uintptr_t RVA_PROFILE_CHARA_NAME2_PATH=0x02852000;
constexpr uintptr_t RVA_PROFILE_CHARA_NAME3_PATH=0x02852018;
constexpr uintptr_t RVA_PROFILE_CHARA_NAME1_RETURN=0x0051D70F;
constexpr uintptr_t RVA_PROFILE_CHARA_NAME2_RETURN=0x0051D732;
constexpr uintptr_t RVA_PROFILE_CHARA_NAME3_RETURN=0x0051D755;

static std::wstring gLastPlayingStatsTitleL,gLastPlayingStatsTitleR;
static std::wstring gLastProfileCharaName1,gLastProfileCharaName2,gLastProfileCharaName3;

// V144 SAFE: Story Mode movie/chapter title.
// The game passes the actual native chapter-title string directly to the
// already-hooked shared renderer.
constexpr uintptr_t RVA_STORY_CHAPTER_TITLE_RETURN=0x0052FCF4;
static std::wstring gLastStoryChapterTitle;

// V145 SAFE: SW_UI_InformationBar native info text.
// We do NOT hook the InformationBar functions themselves (0x004C9B40 /
// 0x004C9BA0). Their text already reaches our existing shared renderer/setter.
constexpr uintptr_t RVA_INFOBAR_RENDER_RETURN=0x004C9B89;
constexpr uintptr_t RVA_INFOBAR_SETTER_RETURN=0x004C9BF3;
static std::wstring gLastInformationBarSpeech;

// V146 SAFE: Story Mode episode prologue text.
// Both initialization and live/page updates use the already-hooked shared setter.
constexpr uintptr_t RVA_STORY_PROLOGUE_INIT_RETURN=0x003E074B;
constexpr uintptr_t RVA_STORY_PROLOGUE_UPDATE_RETURN=0x003E13A0;
static std::wstring gLastStoryPrologueSpeech;

// V147 SAFE: Story Mode episode/chapter native text renderers.
// These paths are generated by the game and the displayed text comes from
// its own episode data/localization arrays.
constexpr uintptr_t RVA_STORY_EP_CHAPTER_MAIN_RETURN=0x004A500A;
constexpr uintptr_t RVA_STORY_EP_CHAPTER_CHAR_RETURN=0x004A53BA;
static std::wstring gLastStoryEpisodeChapterSpeech;

// V148 SAFE: Player Information native highest-rank and character-name fields.
// The game resolves the actual rank/character text before calling the already
// hooked shared renderer. Both _off and _on fields are native UI variants.
constexpr uintptr_t RVA_PLAYERINFO_HIGHEST_RANK_OFF_RETURN=0x0051FADB;
constexpr uintptr_t RVA_PLAYERINFO_HIGHEST_RANK_ON_RETURN=0x0051FB0D;
constexpr uintptr_t RVA_PLAYERINFO_CHARA_NAME_OFF_RETURN=0x0051FB3B;
constexpr uintptr_t RVA_PLAYERINFO_CHARA_NAME_ON_RETURN=0x0051FB69;
static std::wstring gLastPlayerInfoRank;
static std::wstring gLastPlayerInfoCharacter;

// V149 SAFE: SW_UI_Information_Blink one-shot native message.
// The game resolves com_25 itself and renders it into $Message through the
// already-hooked shared renderer.
constexpr uintptr_t RVA_INFORMATION_BLINK_MESSAGE_RETURN=0x0044F2DF;
static std::wstring gLastInformationBlinkSpeech;

// V150 SAFE: SW_UI_Profile native play-time title/value.
// Both title variants are rendered from Tekken's own Prof_menu_15 localization
// and the actual play-time string is written later through the existing setter.
constexpr uintptr_t RVA_PROFILE_TITLE1_RETURN=0x00521F63;
constexpr uintptr_t RVA_PROFILE_TITLE2_RETURN=0x00521F8A;
constexpr uintptr_t RVA_PROFILE_PLAY_TIME_RETURN=0x005225F9;
static std::wstring gProfilePlayTimeLabel;
static std::wstring gLastProfilePlayTimeSpeech;

// V167 SAFE SCREEN BATCH: additional native SW_UI_Profile ranked-match summary.
constexpr uintptr_t RVA_PROFILE_RANKED_WIN_COUNT_RETURN=0x00520389;
constexpr uintptr_t RVA_PROFILE_RANKED_WIN_PERCENT_RETURN=0x00520461;
constexpr uintptr_t RVA_PROFILE_RANKED_WINS_COUNT_RETURN=0x005204FE;
static std::wstring gProfileRankedWinCount;
static std::wstring gProfileRankedWinPercent;
static std::wstring gProfileRankedWinsCount;
static std::wstring gLastProfileRankedSummary;

// V168 SAFE SCREEN BATCH: SW_UI_Profile native current/highest rank pairs.
// Tekken renders separate off/on visual copies; V168 consumes only the
// non-glow native fields and combines each pair to avoid duplicate speech.
constexpr uintptr_t RVA_PROFILE_RANK_OFF_RETURN=0x0051D7D7;
constexpr uintptr_t RVA_PROFILE_HIGHEST_RANK_OFF_RETURN=0x0051D809;
constexpr uintptr_t RVA_PROFILE_RANK_ON_RETURN=0x0051D83B;
constexpr uintptr_t RVA_PROFILE_HIGHEST_RANK_ON_RETURN=0x0051D86D;
static std::wstring gProfileRankCurrent;
static std::wstring gProfileRankHighest;
static std::wstring gLastProfileRankPairSpeech;

// V169 SAFE LARGE PROFILE BATCH: native scalar summaries for Arcade,
// Tournament, Treasure Battle, Quick Match and Player Match.
constexpr uintptr_t RVA_PROFILE_ARCADE_WIN_COUNT_RETURN=0x0051FF7D;
constexpr uintptr_t RVA_PROFILE_TOURNAMENT_COUNT_RETURN=0x005200C2;
constexpr uintptr_t RVA_PROFILE_TOURNAMENT_VICTORY_RETURN=0x0052015F;
constexpr uintptr_t RVA_PROFILE_TREASURE_WIN_COUNT_RETURN=0x00520227;
constexpr uintptr_t RVA_PROFILE_TREASURE_WINS_COUNT_RETURN=0x005202D0;
constexpr uintptr_t RVA_PROFILE_QUICK_WIN_COUNT_RETURN=0x005205B7;
constexpr uintptr_t RVA_PROFILE_QUICK_WIN_PERCENT_RETURN=0x005206CF;
constexpr uintptr_t RVA_PROFILE_QUICK_WINS_COUNT_RETURN=0x0052076C;
constexpr uintptr_t RVA_PROFILE_PLAYER_WIN_COUNT_RETURN=0x00520825;
constexpr uintptr_t RVA_PROFILE_PLAYER_WIN_PERCENT_RETURN=0x005208C7;
constexpr uintptr_t RVA_PROFILE_PLAYER_WINS_COUNT_RETURN=0x00520964;

static std::wstring gProfileArcadeWinCount;
static std::wstring gProfileTournamentCount;
static std::wstring gProfileTournamentVictory;
static std::wstring gProfileTreasureWinCount;
static std::wstring gProfileTreasureWinsCount;
static std::wstring gProfileQuickWinCount;
static std::wstring gProfileQuickWinPercent;
static std::wstring gProfileQuickWinsCount;
static std::wstring gProfilePlayerWinCount;
static std::wstring gProfilePlayerWinPercent;
static std::wstring gProfilePlayerWinsCount;
static std::wstring gLastProfileArcadeSpeech;
static std::wstring gLastProfileTournamentSpeech;
static std::wstring gLastProfileTreasureSpeech;
static std::wstring gLastProfileQuickSpeech;
static std::wstring gLastProfilePlayerSpeech;

// V170 SAFE VERY LARGE PROFILE BATCH: per-character/per-mode statistics.
// All 21 fields are final game-built strings sent through existing shared
// setter 0x140458250. No statistics are reconstructed by the mod.
constexpr uintptr_t RVA_PROFILE_CHARA_ARCADE_WIN_COUNT_RETURN=0x0051D907;
constexpr uintptr_t RVA_PROFILE_CHARA_ARCADE_WIN_PER_RETURN=0x0051DA3A;
constexpr uintptr_t RVA_PROFILE_ARCADE_USAGE_RATE_RETURN=0x0051DB6D;
constexpr uintptr_t RVA_PROFILE_CHARA_TREASURE_WIN_COUNT_RETURN=0x0051DC39;
constexpr uintptr_t RVA_PROFILE_CHARA_TREASURE_WIN_PER_RETURN=0x0051DD6C;
constexpr uintptr_t RVA_PROFILE_CHARA_TREASURE_USAGE_RATE_RETURN=0x0051DE9F;
constexpr uintptr_t RVA_PROFILE_RANKED_WIN_COUNT_DETAIL_RETURN=0x0051DF6B;
constexpr uintptr_t RVA_PROFILE_RANKED_WIN_PERCENT_DETAIL_RETURN=0x0051E09E;
constexpr uintptr_t RVA_PROFILE_RANKED_MAX_CONSEC_RETURN=0x0051E1CC;
constexpr uintptr_t RVA_PROFILE_RANKED_USAGE_RATE_RETURN=0x0051E25B;
constexpr uintptr_t RVA_PROFILE_QUICK_WIN_COUNT_DETAIL_RETURN=0x0051E2D8;
constexpr uintptr_t RVA_PROFILE_QUICK_WIN_PERCENT_DETAIL_RETURN=0x0051E36A;
constexpr uintptr_t RVA_PROFILE_QUICK_MAX_CONSEC_RETURN=0x0051E3F7;
constexpr uintptr_t RVA_PROFILE_QUICK_USAGE_RATE_RETURN=0x0051E489;
constexpr uintptr_t RVA_PROFILE_PLAYER_WIN_COUNT_DETAIL_RETURN=0x0051E509;
constexpr uintptr_t RVA_PROFILE_PLAYER_WIN_PERCENT_DETAIL_RETURN=0x0051E59B;
constexpr uintptr_t RVA_PROFILE_PLAYER_MAX_CONSEC_RETURN=0x0051E628;
constexpr uintptr_t RVA_PROFILE_PLAYER_USAGE_RATE_RETURN=0x0051E6BA;
constexpr uintptr_t RVA_PROFILE_TOURNAMENT_NUM_DETAIL_RETURN=0x0051E747;
constexpr uintptr_t RVA_PROFILE_TOURNAMENT_VICTORY_DETAIL_RETURN=0x0051E7D4;
constexpr uintptr_t RVA_PROFILE_TOURNAMENT_USAGE_RATE_RETURN=0x0051E866;

static std::wstring gProfileDetailArcade1,gProfileDetailArcade2,gProfileDetailArcade3;
static std::wstring gProfileDetailTreasure1,gProfileDetailTreasure2,gProfileDetailTreasure3;
static std::wstring gProfileDetailRanked1,gProfileDetailRanked2,gProfileDetailRanked3,gProfileDetailRanked4;
static std::wstring gProfileDetailQuick1,gProfileDetailQuick2,gProfileDetailQuick3,gProfileDetailQuick4;
static std::wstring gProfileDetailPlayer1,gProfileDetailPlayer2,gProfileDetailPlayer3,gProfileDetailPlayer4;
static std::wstring gProfileDetailTournament1,gProfileDetailTournament2,gProfileDetailTournament3;
static std::wstring gLastProfileDetailArcadeSpeech,gLastProfileDetailTreasureSpeech;
static std::wstring gLastProfileDetailRankedSpeech,gLastProfileDetailQuickSpeech;
static std::wstring gLastProfileDetailPlayerSpeech,gLastProfileDetailTournamentSpeech;

// V171 SAFE LARGE PROFILE/PLAYING-STATS SCREEN BATCH:
// two native page titles and sixteen native panel titles.
// All are native localization keys rendered through existing shared renderer
// 0x1404570E0. They are cached and announced as grouped native headings.
constexpr uintptr_t RVA_PROFILE_STATS_PAGE_TITLE1_RETURN=0x00521062;
constexpr uintptr_t RVA_PROFILE_STATS_PAGE_TITLE2_RETURN=0x00521089;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE1_RETURN=0x005210B0;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE2_RETURN=0x005210D7;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE3_RETURN=0x005210FE;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE4_RETURN=0x00521125;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE5_RETURN=0x0052114C;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE6_RETURN=0x00521173;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE7_RETURN=0x0052119A;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE8_RETURN=0x005211C1;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE9_RETURN=0x005211E8;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE10_RETURN=0x0052120F;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE11_RETURN=0x00521236;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE12_RETURN=0x0052125D;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE13_RETURN=0x00521284;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE14_RETURN=0x005212AB;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE15_RETURN=0x005212D2;
constexpr uintptr_t RVA_PROFILE_STATS_PANEL_TITLE16_RETURN=0x005212F9;
static std::wstring gProfileStatsTitles[18];
static std::wstring gLastProfileStatsHeadingSpeech;

// V178 SAFE LARGE BUILD: Profile sort titles + Playing Stats total.
constexpr uintptr_t RVA_PROFILE_SORT_TITLE_RETURN=0x0051F351;
constexpr uintptr_t RVA_PROFILE_STATS_TOTAL_RETURN=0x00521320;
static std::wstring gProfileSortOffTitle;
static std::wstring gProfileSortOnTitle;
static std::wstring gLastProfileSortSpeech;
static std::wstring gLastProfileStatsTotal;

// V151 SAFE: JukeBox playlist native status/name.
// Status text is rendered by Tekken into $status_playlist; the actual playlist
// name is written into $name_playlist through the already-hooked shared setter.
constexpr uintptr_t RVA_JUKEBOX_STATUS_A_RETURN=0x004CA224;
constexpr uintptr_t RVA_JUKEBOX_STATUS_B_RETURN=0x004CA27C;
constexpr uintptr_t RVA_JUKEBOX_NAME_RETURN=0x004CA2AD;
static std::wstring gLastJukeBoxStatus;
static std::wstring gLastJukeBoxName;

// V152 SAFE: JukeBox current Tekken-series/category name.
// The game resolves the current selected BGM category into $tekken_name and
// sends it through the already-hooked shared renderer.
constexpr uintptr_t RVA_JUKEBOX_TEKKEN_NAME_RETURN=0x004CCC1E;
static std::wstring gLastJukeBoxTekkenName;

// V153 SAFE: SW_UI_ChapterTitle native chapter number.
// Tekken formats the current chapter number with its own story_menu_003 key
// and writes the final text into $chapter_num via the existing shared setter.
constexpr uintptr_t RVA_CHAPTER_TITLE_NUMBER_RETURN=0x0052FDAA;
static std::wstring gLastChapterNumberSpeech;

// V154 SAFE: SW_UI_Leaderboard_Stats native player identity and first stat.
// The stats detail panel writes its selected player's display identity and the
// game's first formatted statistic through the already-hooked shared setter.
constexpr uintptr_t RVA_LEADERBOARD_STATS_PLAYER_RETURN=0x004DD7BA;
constexpr uintptr_t RVA_LEADERBOARD_STATS_TEXT01_RETURN=0x004DD861;
static std::wstring gLastLeaderboardStatsPlayer;
static std::wstring gLastLeaderboardStatsText01;

// V155 SAFE: additional Leaderboard Stats fields with native format semantics.
constexpr uintptr_t RVA_LEADERBOARD_STATS_TEXT04_RETURN=0x004DD913; // nocontest1:%d
constexpr uintptr_t RVA_LEADERBOARD_STATS_TEXT06_RETURN=0x004DD955; // nocontest2:%d
constexpr uintptr_t RVA_LEADERBOARD_STATS_TEXT11_RETURN=0x004DDB7D; // win:%u lose:%u
static std::wstring gLastLeaderboardStatsText04;
static std::wstring gLastLeaderboardStatsText06;
static std::wstring gLastLeaderboardStatsText11;

// V165 SAFE SCREEN BATCH: remaining SW_UI_Leaderboard_Stats native fields.
// Semantics of text_07..text_10 are not named beyond what the game exposes,
// so V165 keeps the native field names instead of inventing labels.
constexpr uintptr_t RVA_LEADERBOARD_STATS_TEXT07_RETURN=0x004DD9A8;
constexpr uintptr_t RVA_LEADERBOARD_STATS_TEXT08_RETURN=0x004DDA37;
constexpr uintptr_t RVA_LEADERBOARD_STATS_TEXT09_RETURN=0x004DDAD4;
constexpr uintptr_t RVA_LEADERBOARD_STATS_TEXT10_RETURN=0x004DDB34;
static std::wstring gLeaderboardStatsText07;
static std::wstring gLeaderboardStatsText08;
static std::wstring gLeaderboardStatsText09;
static std::wstring gLeaderboardStatsText10;
static std::wstring gLastLeaderboardStatsExtraSpeech;

// V165 SAFE SCREEN BATCH: Player Match branch of SW_UI_Online_PlayerList.
// The game renders three native column labels using $PanelName0..2.
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_PM_HEADER_RETURN=0x004E519A;
static std::wstring gOnlinePlayerListPmHeader0;
static std::wstring gOnlinePlayerListPmHeader1;
static std::wstring gOnlinePlayerListPmHeader2;
static std::wstring gLastOnlinePlayerListPmHeaderSpeech;

// V156 SAFE: Windows-specific Options native title.
// SW_UI_Option_Windows renders opt_menu_118 into $t1 through the existing
// shared renderer. The glow duplicate $t1g is intentionally ignored.
constexpr uintptr_t RVA_OPTION_WINDOWS_TITLE_RETURN=0x004BC5B1;
static std::wstring gLastOptionWindowsTitle;

// V159/V178 SAFE: SW_UI_Online_PlayerList native primary/secondary titles.
// Different native branches use $Title1/$Title2 with their own localization
// keys. V178 caches Title1 and V183 aggregates the complete fixed screen.
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_TITLE1_RANKED_A_RETURN=0x004E569E;
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_TITLE1_RANKED_B_RETURN=0x004E5567;
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_TITLE1_PLAYERMATCH_RETURN=0x004E5105;
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_TITLE2_RANKED_A_RETURN=0x004E56C5;
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_TITLE2_RANKED_B_RETURN=0x004E558E;
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_TITLE2_PLAYERMATCH_RETURN=0x004E512C;
static std::wstring gOnlinePlayerListTitle1;
static std::wstring gLastOnlinePlayerListTitle2;
static std::wstring gLastOnlinePlayerListCombinedTitleSpeech;
static std::wstring gLastOnlinePlayerListScreenSpeech; // V183 full fixed screen block

// V160 SAFE: SW_UI_Online_PlayerList native action button.
// Ranked variants use rnkm_msg_015; Player Match uses session_msg_092.
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_BUTTON_RANKED_A_RETURN=0x004E573A;
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_BUTTON_RANKED_B_RETURN=0x004E5603;
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_BUTTON_PLAYERMATCH_RETURN=0x004E5205;
static std::wstring gLastOnlinePlayerListButton;

// V161 SAFE BATCH: several native UI fields, all through existing shared renderer.
constexpr uintptr_t RVA_TITLE_MESSAGE_RETURN=0x00532981;          // SW_UI_Title $MessageText <- com_25
constexpr uintptr_t RVA_STORY_OPTION_HELP_RETURN=0x0052FAD4;      // SW_UI_StoryMode_Option $help
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_HEADER0_A_RETURN=0x004E56EC; // $PanelName0 <- rnkm_msg_018
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_HEADER1_A_RETURN=0x004E5713; // $PanelName1 <- rnkm_msg_019
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_HEADER0_B_RETURN=0x004E55B5; // $PanelName0 <- rnkm_msg_018
constexpr uintptr_t RVA_ONLINE_PLAYERLIST_HEADER1_B_RETURN=0x004E55DC; // $PanelName1 <- rnkm_msg_019
static std::wstring gLastTitleMessage;
static std::wstring gLastStoryOptionHelp;
static std::wstring gOnlinePlayerListHeader0;
static std::wstring gOnlinePlayerListHeader1;
static std::wstring gLastOnlinePlayerListHeaderSpeech;

// V162 SAFE BATCH: SW_UI_PictureStory native chapter/story text.
// All paths use existing shared renderer/setter; no PictureStory hook is added.
constexpr uintptr_t RVA_PICTURESTORY_CHAPTER_RENDER_RETURN=0x004F765F;
constexpr uintptr_t RVA_PICTURESTORY_CHAPTER_EMPTY_RETURN=0x004F768B;
constexpr uintptr_t RVA_PICTURESTORY_STORY_INIT_RETURN=0x004F81B5;
constexpr uintptr_t RVA_PICTURESTORY_STORY_LIVE_RETURN=0x004F831A;
static std::wstring gLastPictureStoryChapter;
static std::wstring gLastPictureStoryText;

// V163 SAFE BATCH: additional native Option/Versus fields through existing shared paths.
constexpr uintptr_t RVA_OPTION_WINDOWS_BATTLE_MODE_RETURN=0x004C0A63; // $BattleModeText
constexpr uintptr_t RVA_OPTION_WINDOWS_STAGE_COUNT_RETURN=0x004C1634; // $StageCount <- btl_stg_count formatted
constexpr uintptr_t RVA_OPTION_WINDOWS_BATTLE_TIMER_RETURN=0x004C16C0; // $BattleTimer <- native timer text
static std::wstring gLastOptionWindowsBattleMode;
static std::wstring gLastOptionWindowsStageCount;
static std::wstring gLastOptionWindowsBattleTimer;

// V172 SAFE SCREEN BATCH: Option Windows native practice/network diagnostics.
// All values are final game-built display strings routed through the existing
// shared setter 0x140458250. No game state is reconstructed.
constexpr uintptr_t RVA_OPTION_WINDOWS_PRACTICE_TIMER_RETURN=0x004C0EE9;
constexpr uintptr_t RVA_OPTION_WINDOWS_RTT_RETURN=0x004BF89F;
constexpr uintptr_t RVA_OPTION_WINDOWS_DELAY_RETURN=0x004BF8F3;
constexpr uintptr_t RVA_OPTION_WINDOWS_ROLLBACK_RETURN=0x004BFB21;
static std::wstring gLastOptionWindowsPracticeTimer;
static std::wstring gOptionWindowsRtt;
static std::wstring gOptionWindowsDelay;
static std::wstring gOptionWindowsRollback;
static std::wstring gLastOptionWindowsNetworkSpeech;

// V177 SAFE LARGE BUILD: Tournament Session List + Player Match Session List
// fixed native sort/header fields. All calls use existing shared renderer
// 0x1404570E0; no list-selection hook is added.

// Tournament Session List
constexpr uintptr_t RVA_TOUR_SESSION_TITLE1_RETURN=0x004F2839;
constexpr uintptr_t RVA_TOUR_SESSION_TITLE2_RETURN=0x004F2887;
constexpr uintptr_t RVA_TOUR_SESSION_SORT_NAME_RETURN=0x004F28D5;
constexpr uintptr_t RVA_TOUR_SESSION_SORT_VALUE_NAME_RETURN=0x004F28FC;
constexpr uintptr_t RVA_TOUR_SESSION_SORT0_RETURN=0x004F2923;
constexpr uintptr_t RVA_TOUR_SESSION_SORT1_RETURN=0x004F294A;
constexpr uintptr_t RVA_TOUR_SESSION_SORT2_RETURN=0x004F2971;
constexpr uintptr_t RVA_TOUR_SESSION_SORT3_RETURN=0x004F2998;
constexpr uintptr_t RVA_TOUR_SESSION_SORT4_RETURN=0x004F29BF;
static std::wstring gTournamentSessionFixed[9];
static std::wstring gLastTournamentSessionFixedSpeech;

// Player Match Session List sort block
constexpr uintptr_t RVA_PM_SESSION_SORT_NAME_RETURN=0x0050C825;
constexpr uintptr_t RVA_PM_SESSION_SORT_VALUE_NAME_RETURN=0x0050C84C;
constexpr uintptr_t RVA_PM_SESSION_SORT0_RETURN=0x0050C873;
constexpr uintptr_t RVA_PM_SESSION_SORT1_RETURN=0x0050C89A;
constexpr uintptr_t RVA_PM_SESSION_SORT2_RETURN=0x0050C8C1;
constexpr uintptr_t RVA_PM_SESSION_SORT3_RETURN=0x0050C8E8;
constexpr uintptr_t RVA_PM_SESSION_SORT4_RETURN=0x0050C90F;
constexpr uintptr_t RVA_PM_SESSION_SORT5_RETURN=0x0050C936;
static std::wstring gPlayerMatchSessionSort[8];
static std::wstring gLastPlayerMatchSessionSortSpeech;

// V180 SAFE LARGE BUILD: fixed native screen titles across three online screens.
// All use the already-hooked shared renderer 0x1404570E0.

// Player Match Session List
constexpr uintptr_t RVA_PM_SESSION_TITLE1_RETURN=0x0050C789; // menu_main_15 -> $Title1
constexpr uintptr_t RVA_PM_SESSION_TITLE2_RETURN=0x0050C7D7; // session_msg_115 -> $Title2
static std::wstring gPmSessionTitle1;
static std::wstring gPmSessionTitle2;
static std::wstring gLastPmSessionTitleSpeech;

// Player Match Session Room / room screen
constexpr uintptr_t RVA_PM_ROOM_TITLE1_RETURN=0x00514556; // menu_main_15 -> $Title1
constexpr uintptr_t RVA_PM_ROOM_TITLE2_RETURN=0x005145A4; // session_msg_139 -> $Title2
static std::wstring gPmRoomScreenTitle1;
static std::wstring gLastPmRoomScreenTitleSpeech;

// Online Tournament create/mode screen
constexpr uintptr_t RVA_TOUR_CREATE_TITLE1_RETURN=0x00534232; // menu_main_17 -> $Title1
constexpr uintptr_t RVA_TOUR_CREATE_TITLE2_MODE259_RETURN=0x005342E4; // tom_msg_259 -> $Title2
constexpr uintptr_t RVA_TOUR_CREATE_TITLE2_MODE258_RETURN=0x00534459; // tom_msg_258 -> $Title2
constexpr uintptr_t RVA_TOUR_CREATE_TITLE2_MODE257_RETURN=0x00534649; // tom_msg_257 -> $Title2
static std::wstring gTournamentCreateTitle1;
static std::wstring gTournamentCreateTitle2;
static std::wstring gLastTournamentCreateTitleSpeech;

// V181 SAFE LARGE BUILD: additional fixed Tournament Create fields for
// native mode branches that are distinct from the V92 final-create branch.
// All calls use the existing shared renderer 0x1404570E0.
constexpr uintptr_t RVA_TOUR_MODE259_CREATE_BUTTON_RETURN=0x005343AC; // online_556 -> $CreateButton
constexpr uintptr_t RVA_TOUR_MODE259_RULE_TEXT_RETURN=0x005343D3;    // tom_msg_075 -> $RuleText
constexpr uintptr_t RVA_TOUR_MODE257_OPTION0_RETURN=0x00534697;      // tom_msg_062 -> $CreateOptionName0
constexpr uintptr_t RVA_TOUR_MODE257_CREATE_BUTTON_RETURN=0x005346BE; // online_556 -> $CreateButton
constexpr uintptr_t RVA_TOUR_MODE257_RULE_TEXT_RETURN=0x005346E5;     // tom_msg_075 -> $RuleText

static std::wstring gTourMode259CreateButton;
static std::wstring gLastTourMode259Summary;
static std::wstring gTourMode257Option0;
static std::wstring gTourMode257CreateButton;
static std::wstring gLastTourMode257Summary;

// V164 SAFE SCREEN BATCH: SW_UI_LeaderBoard native controls/state.
// Uses only already-hooked shared renderer/setter paths. Old V82 hook 0x004DB2D0
// remains disabled and is not restored.
constexpr uintptr_t RVA_LEADERBOARD_MYTOP_BTN_RETURN=0x004DCC31;
constexpr uintptr_t RVA_LEADERBOARD_CHARA_BTN_RETURN=0x004DCC62;
constexpr uintptr_t RVA_LEADERBOARD_ALLFRIEND_BTN_RETURN=0x004DCC94;
constexpr uintptr_t RVA_LEADERBOARD_SCORETYPE_RENDER_RETURN=0x004DB9F0;
constexpr uintptr_t RVA_LEADERBOARD_SCORETYPE_SET_RETURN=0x004DBA36;
constexpr uintptr_t RVA_LEADERBOARD_AREANAME_RETURN=0x004DB255;
constexpr uintptr_t RVA_LEADERBOARD_MYTOP_VALUE_RETURN=0x004DD3C8;
constexpr uintptr_t RVA_LEADERBOARD_ALLFRIEND_VALUE_RETURN=0x004DD248;
constexpr uintptr_t RVA_LEADERBOARD_CHARA_SPECIAL_RETURN=0x004DBBA2;

// V175 SAFE LARGE BUILD: regular native Leaderboard character-name branch.
constexpr uintptr_t RVA_LEADERBOARD_CHARA_NORMAL_RETURN=0x004DBC12;
static std::wstring gLeaderboardMyTopBtn;
static std::wstring gLeaderboardCharaBtn;
static std::wstring gLeaderboardAllFriendBtn;
static std::wstring gLastLeaderboardControlSpeech;
static std::wstring gLastLeaderboardScoreType;
static std::wstring gLastLeaderboardAreaName;
static std::wstring gLastLeaderboardMyTopValue;
static std::wstring gLastLeaderboardAllFriendValue;
static std::wstring gLastLeaderboardCharaName;

static std::wstring gPlayingStatsCharacterLabel;
static std::wstring gPlayingStatsStageLabel;
static std::wstring gPlayingStatsWorldLabel;
static std::wstring gLastPlayingStatsSpeech;

// V133 SAFE: Player Match Session Room native sub-dialog.
// These exact fields are rendered through the already-hooked shared renderer.
constexpr uintptr_t RVA_PM_ROOM_SUB_MESSAGE_RETURN=0x0051380B;
constexpr uintptr_t RVA_PM_ROOM_SUB_SELECT_RETURN=0x00513AA4;
constexpr uintptr_t RVA_PM_ROOM_SUB_OK_RETURN=0x00513ACB;
constexpr uintptr_t RVA_PM_ROOM_SUB_CANCEL_RETURN=0x00513AF2;

// V137 SAFE: Player Match Session Room password dialog discovered via tkdata.bin.
// Speak only the native prompt and button. Never speak the actual $Password value.
constexpr uintptr_t RVA_PM_ROOM_PASSWORD_TEXT_RETURN=0x0051424D;
constexpr uintptr_t RVA_PM_ROOM_PASSWORD_BUTTON_RETURN=0x005142AF;

// V138 SAFE: Practice Counterattack native setup labels discovered from
// tkdata.bin resource SW_UI_Practice_Counterattack.bin.
// All five fields are written through the already-hooked shared text setter.
constexpr uintptr_t RVA_PRC_COUNTER_INFO_RETURN=0x00516575;
constexpr uintptr_t RVA_PRC_COUNTER_START1_RETURN=0x0051661D;
constexpr uintptr_t RVA_PRC_COUNTER_DIFFICULTY1_RETURN=0x005166C5;
constexpr uintptr_t RVA_PRC_COUNTER_START2_RETURN=0x0051676D;
constexpr uintptr_t RVA_PRC_COUNTER_DIFFICULTY2_RETURN=0x00516815;
static std::wstring gPrcCounterInfo;
static std::wstring gPrcCounterStart1;
static std::wstring gPrcCounterDifficulty1;
static std::wstring gPrcCounterStart2;
static std::wstring gLastPrcCounterSpeech;

// V139 SAFE: native Practice Frame Data Display.
// Labels use existing shared renderer, values use existing shared text setter.
// Two return paths exist for each numeric field depending on the game's update branch.
constexpr uintptr_t RVA_FRAME_NUMBER1_A_RETURN=0x005193D9;
constexpr uintptr_t RVA_FRAME_NUMBER2_A_RETURN=0x005194A1;
constexpr uintptr_t RVA_FRAME_NUMBER3_A_RETURN=0x0051963E;
constexpr uintptr_t RVA_FRAME_NUMBER4_A_RETURN=0x00519928;
constexpr uintptr_t RVA_FRAME_NUMBER1_B_RETURN=0x00519AC7;
constexpr uintptr_t RVA_FRAME_NUMBER2_B_RETURN=0x00519BAE;
constexpr uintptr_t RVA_FRAME_NUMBER3_B_RETURN=0x00519D5D;
constexpr uintptr_t RVA_FRAME_NUMBER4_B_RETURN=0x0051A057;

constexpr uintptr_t RVA_FRAME_ITEM1_RETURN=0x0051995F;
constexpr uintptr_t RVA_FRAME_ITEM2_RETURN=0x00519996;
constexpr uintptr_t RVA_FRAME_ITEM3_RETURN=0x005199CD;
constexpr uintptr_t RVA_FRAME_ITEM4_RETURN=0x00519A04;

// V140 SAFE: native EULA dialog buttons.
// Region/state branch selects the game's own localization keys.
// Build B: main EULA body is read from the proven final `$license` setter at 0x0049B772.
constexpr uintptr_t RVA_EULA_BUTTON1_RETURN=0x004A7E34;
constexpr uintptr_t RVA_EULA_BUTTON1_ALT_RETURN=0x004A7E57; // V173: alternate native EULA state
constexpr uintptr_t RVA_EULA_BUTTON2_RETURN=0x004A7E7E;
static std::wstring gEulaButton1;
static std::wstring gLastEulaButtonSpeech;

static std::wstring gFrameLabels[2][4];
static std::wstring gFrameValues[2][4];
static std::wstring gLastFrameSpeech[2];

static std::wstring gPmRoomPasswordPrompt;
static std::wstring gLastPmRoomPasswordSpeech;

// V134 SAFE: SW_UI_Option native category labels.
// One loop renders $c0..$c2 from the game's own localization keys:
// opt_menu_225, opt_menu_97, opt_menu_49.
constexpr uintptr_t RVA_OPTIONS_CATEGORY_LABEL_RETURN=0x004A2ED0;

// V135 SAFE: two native SW_UI_Option value fields.
// The game indexes its own localization-key tables from actual state
// at self+0x130 and self+0x134, then renders to $v0 / $v1.
constexpr uintptr_t RVA_OPTIONS_VALUE0_RETURN=0x004A32C3;
constexpr uintptr_t RVA_OPTIONS_VALUE1_RETURN=0x004A32F2;

// V136 SAFE: native SW_UI_Option title fields.
// The game renders menu_main_32 -> $t1 and pause_01 -> $t2.
// Glow duplicates $t1g/$t2g are intentionally ignored.
constexpr uintptr_t RVA_OPTIONS_TITLE1_RETURN=0x004A2DE2;
constexpr uintptr_t RVA_OPTIONS_TITLE2_RETURN=0x004A2E30;
static std::wstring gOptionsTitle1;
static std::wstring gLastOptionsTitleSpeech;

static std::wstring gLastOptionsValue0;
static std::wstring gLastOptionsValue1;

static std::wstring gLastOptionsCategoryLabel;

static std::wstring gPmRoomSubMessage;
static std::wstring gPmRoomSubSelect;
static std::wstring gPmRoomSubOk;
static std::wstring gLastPmRoomSubSpeech;

static std::wstring gInputTextPrompt;
static std::wstring gInputTextConfirm1;
static std::wstring gInputTextConfirm2;
static std::wstring gInputTextButton1;
static std::wstring gLastInputTextSpeech;
static std::wstring gLastInputTextLiveValue;
static std::wstring gLastConfirmInputTextLiveValue;
static std::wstring gLastAttackDataSpeech;
static std::wstring gLastPracticeCommandSpeech;

// V194 SAFE LARGE BUILD: readable Practice/Attack Data speech layer.
// Values still come only from Tekken's native shared-setter writes.
static std::wstring gAttackDataValues[2][5];
static std::wstring gAttackDataLastSummary[2];

// V129: keep caches per native dialog class. A single shared cache could
// incorrectly suppress a legitimate identical message when switching
// from SW_UI_Dialog_Steam to SW_UI_Dialog_Image (or vice versa).
static std::wstring gLastSteamDialogMessage;
static std::wstring gLastImageDialogMessage;

static std::wstring gIconHelpMessage;
static std::wstring gIconHelpMessage2;
static std::wstring gIconHelpMessage3;
static std::wstring gLastIconHelpSpeech;

constexpr uintptr_t RVA_BOWL_BUTTON_HELP_RETURN_A=0x00282115;
constexpr uintptr_t RVA_BOWL_BUTTON_HELP_RETURN_B=0x0028217E;

// V123 SAFE: additional native Ultimate Tekken Bowl button-help slots.
// These exact renderer returns expose DLC_001_minigame_051 and
// DLC_001_minigame_129 in the game's own $button_help_disp_* fields.
constexpr uintptr_t RVA_BOWL_BUTTON_HELP_051_SLOT2_RETURN=0x0027DE4D;
constexpr uintptr_t RVA_BOWL_BUTTON_HELP_129_SLOT1_RETURN=0x0027DE82;
constexpr uintptr_t RVA_BOWL_BUTTON_HELP_051_SLOT1_RETURN=0x0027DF7E;
constexpr uintptr_t RVA_BOWL_BUTTON_HELP_129_SLOT0_RETURN=0x0027DFB3;

// V124 SAFE: native non-display button-help slots used by the same Bowl UI.
// Exact existing-renderer calls; no extra detour.
constexpr uintptr_t RVA_BOWL_BUTTON_HELP_RAW_051_SLOT2_RETURN=0x0027E1C1;
constexpr uintptr_t RVA_BOWL_BUTTON_HELP_RAW_129_SLOT1_RETURN=0x0027E1F6;
constexpr uintptr_t RVA_BOWL_BUTTON_HELP_RAW_051_SLOT1_RETURN=0x0027E2E4;
constexpr uintptr_t RVA_BOWL_BUTTON_HELP_RAW_129_SLOT0_RETURN=0x0027E319;

// V125 SAFE: additional native Bowl help keys proven in adjacent UI branches.
// 127/129/128 form one three-slot help set; 051/053 another two-slot set.
constexpr uintptr_t RVA_BOWL_HELP_127_DISP_RETURN=0x00282EB9;
constexpr uintptr_t RVA_BOWL_HELP_129_DISP_RETURN=0x00282EEE;
constexpr uintptr_t RVA_BOWL_HELP_128_DISP_RETURN=0x00282F23;
constexpr uintptr_t RVA_BOWL_HELP_051_DISP2_RETURN=0x00283064;
constexpr uintptr_t RVA_BOWL_HELP_053_DISP_RETURN=0x00283099;
constexpr uintptr_t RVA_BOWL_HELP_051_RAW2_RETURN=0x0028318A;
constexpr uintptr_t RVA_BOWL_HELP_053_RAW_RETURN=0x002831BF;
constexpr uintptr_t RVA_BOWL_HELP_127_RAW_RETURN=0x002832B0;
constexpr uintptr_t RVA_BOWL_HELP_129_RAW_RETURN=0x002832E5;
constexpr uintptr_t RVA_BOWL_HELP_128_RAW_RETURN=0x0028331A;

static std::wstring gLastBowlButtonHelp;

// V121 SAFE: Ultimate Tekken Bowl native result-detail labels.
// DetailNum3 branch renders 149/150/151; DetailNum2 renders 150/152.
// All calls use the already-installed shared renderer 0x004570E0.
constexpr uintptr_t RVA_BOWL_RESULT_149_RETURN=0x00286AE2;
constexpr uintptr_t RVA_BOWL_RESULT_150A_RETURN=0x00286B18;
constexpr uintptr_t RVA_BOWL_RESULT_151_RETURN=0x00286B4E;
constexpr uintptr_t RVA_BOWL_RESULT_150B_RETURN=0x0028699A;
constexpr uintptr_t RVA_BOWL_RESULT_152_RETURN=0x002869D0;

static std::wstring gBowlResult149;
static std::wstring gBowlResult150;
static std::wstring gBowlResult151;
static std::wstring gBowlResult152;
static std::wstring gLastBowlResultSpeech;

// Result screen exact total Fight Money fields.
// Constructor SwfResultScreen stores:
//   self+0x28 -> "$TotalTitle"
//   self+0x30 -> "$TotalValue"
constexpr uintptr_t RVA_RESULT_TOTAL_TITLE_PATH=0x02857B80;
constexpr uintptr_t RVA_RESULT_TOTAL_VALUE_PATH=0x02857B90;

// Native 0x1404570E0 call variants.
constexpr uintptr_t RVA_RESULT_TOTAL_TITLE_RENDER_RETURN=0x0052B40D;
constexpr uintptr_t RVA_RESULT_TOTAL_VALUE_RENDER_RETURN=0x0052B4D0;

// Gallery exact overview fields through the same native renderer.
constexpr uintptr_t RVA_GALLERY_MODE_NAME_PATH=0x02828AE8;
constexpr uintptr_t RVA_GALLERY_MONEY_TITLE_PATH=0x02828B10;
constexpr uintptr_t RVA_GALLERY_MOVIE_PATH=0x0282840C;
constexpr uintptr_t RVA_GALLERY_ILLUST_PATH=0x02828B78;
constexpr uintptr_t RVA_GALLERY_ITEM_TOTAL_PATH=0x02828C10;

constexpr uintptr_t RVA_GALLERY_MODE_NAME_RETURN=0x004B1C43;
constexpr uintptr_t RVA_GALLERY_MONEY_TITLE_RETURN=0x004B1C6D;
constexpr uintptr_t RVA_GALLERY_MOVIE_RETURN=0x004B1C9F;
constexpr uintptr_t RVA_GALLERY_ILLUST_RETURN=0x004B1CC9;
constexpr uintptr_t RVA_GALLERY_ITEM_TOTAL_RETURN=0x004B1CF3;

// V208 SAFE: additional native Gallery fields, exact shared-renderer returns.
constexpr uintptr_t RVA_GALLERY_COMPLETE_RETURN=0x004B3245;
constexpr uintptr_t RVA_GALLERY_ITEM_TOTAL_NUM_RETURN=0x004B340E;
constexpr uintptr_t RVA_GALLERY_MONEY_NUM_RETURN=0x004B3650;
constexpr uintptr_t RVA_GALLERY_AR_TEXT_RETURN=0x004B39B2;
constexpr uintptr_t RVA_GALLERY_AR_MONEY_RETURN=0x004B39FB;
constexpr uintptr_t RVA_GALLERY_PACK_PRICE_RETURN=0x004B3B90;
static std::wstring gLastGalleryComplete,gLastGalleryItemTotalNum;
static std::wstring gLastGalleryMoneyNum,gLastGalleryArText;
static std::wstring gLastGalleryArMoney,gLastGalleryPackPrice;

// V206 SAFE: native News screen fields through existing renderer 0x1404570E0.
constexpr uintptr_t RVA_NEWS_L_TITLE_PATH=0x02832D28;
constexpr uintptr_t RVA_NEWS_L_BODY_PATH=0x02832D48;
constexpr uintptr_t RVA_NEWS_S_TITLE_PATH=0x02832D68;
constexpr uintptr_t RVA_NEWS_S_BODY_PATH=0x02832D88;
constexpr uintptr_t RVA_NEWS_L_TITLE_RETURN=0x004D2B3F;
constexpr uintptr_t RVA_NEWS_L_BODY_RETURN=0x004D2B66;
constexpr uintptr_t RVA_NEWS_S_TITLE_RETURN=0x004D2B8D;

// V252 current-EXE alternate native News branches.
constexpr uintptr_t RVA_NEWS_L_TITLE_RETURN_A=0x004D2A01;
constexpr uintptr_t RVA_NEWS_L_BODY_RETURN_A =0x004D2A28;
constexpr uintptr_t RVA_NEWS_S_TITLE_RETURN_A=0x004D2A4F;
constexpr uintptr_t RVA_NEWS_L_TITLE_RETURN_B=0x004D2AA0;
constexpr uintptr_t RVA_NEWS_L_BODY_RETURN_B =0x004D2AC7;
constexpr uintptr_t RVA_NEWS_S_TITLE_RETURN_B=0x004D2AEE;
constexpr uintptr_t RVA_NEWS_S_BODY_RETURN=0x004D2BB4;

// V206 SAFE: two exact $PlayerNum fields through existing renderer.
constexpr uintptr_t RVA_PLAYER_NUM_PATH=0x028451B8;
constexpr uintptr_t RVA_PLAYER_NUM2_PATH=0x028451E8;
constexpr uintptr_t RVA_PLAYER_NUM_RETURN=0x004F5C6D;
constexpr uintptr_t RVA_PLAYER_NUM2_RETURN=0x004F5CCC;

static std::wstring gLastNewsLTitle,gLastNewsLBody,gLastNewsSTitle,gLastNewsSBody;
static std::wstring gLastPlayerNum,gLastPlayerNum2;

using CursorFn=void(__fastcall*)(void* self,int selectedPanel);
using TextFn=void(__fastcall*)(
    void* movie,
    const char* path,
    const char* text,
    int arg4,
    int arg5,
    int arg6);

static CursorFn gCursorOriginal=nullptr;
static TextFn gTextOriginal=nullptr;
static Patch::Hook gCursorHook;
static Patch::Hook gTextHook;

static int gSelectedPanel=-1;
static uint64_t gGeneration=0;
static std::wstring gLastSessionName;
static uint64_t gLastSessionGeneration=~0ULL;
static std::wstring gSessionNameByPanel[11];
static std::wstring gLastSessionHostLanguage;
static uint64_t gLastSessionHostLanguageGeneration=~0ULL;
static std::wstring gLastRankedShogo;
static uint64_t gLastRankedShogoGeneration=~0ULL;
static std::wstring gLastRankedLanguage;
static uint64_t gLastRankedLanguageGeneration=~0ULL;
static std::wstring gLastRankedChallengerLanguage;
static std::wstring gRankedChallengerTitle;
static std::wstring gRankedChallengerMessage1;
static std::wstring gRankedChallengerButton1;
static std::wstring gRankedChallengerButton2;
static std::wstring gLastRankedChallengerIntroSpeech;
static std::wstring gLastRankedTitle1;
static std::wstring gLastRankedTitle2;
static std::wstring gLastRankedMatchListHeadingSpeech; // V184

// V116 fixed native dialog cache.
static std::wstring gNativeEsrbDialogButton;
static std::wstring gLastNativeEsrbDialogSpeech;

// ============================================================
// V3.10 VERY HUGE: owner-aware re-entry for legacy exact-native screen families.
// These fields predate the newer per-namespace owner tables.  Bind only on
// exact caller RVAs already recovered from this EXE; reset only that family's
// duplicate-speech state when the Scaleform movie changes.
// ============================================================
static BatchOwnerReentry::Table gLegacyFamilyOwners;
enum : size_t {
    LEGACY_STORY=0,
    LEGACY_PLAYING_STATS=1,
    LEGACY_PROFILE=2,
    LEGACY_JUKEBOX=3,
    LEGACY_BOWL=4,
    LEGACY_NEWS=5
};

static bool LegacyContains(uintptr_t caller,const uintptr_t* values,size_t count) {
    for (size_t i=0;i<count;++i) if (caller==values[i]) return true;
    return false;
}

static void ResetLegacyStoryFamily() {
    gLastStoryChapterTitle.clear();
    gLastStoryPrologueSpeech.clear();
    gLastStoryEpisodeChapterSpeech.clear();
    gLastStoryOptionHelp.clear();
    gLastPictureStoryChapter.clear();
    gLastPictureStoryText.clear();
    gLastChapterNumberSpeech.clear();
}

static void ResetLegacyPlayingStatsFamily() {
    gPlayingStatsCharacterLabel.clear();
    gPlayingStatsStageLabel.clear();
    gPlayingStatsWorldLabel.clear();
    gLastPlayingStatsSpeech.clear();
    gLastPlayingStatsTitleL.clear();
    gLastPlayingStatsTitleR.clear();
}

static void ResetLegacyProfileFamily() {
    gLastProfileCharaName1.clear();
    gLastProfileCharaName2.clear();
    gLastProfileCharaName3.clear();
    gProfilePlayTimeLabel.clear();
    gLastProfilePlayTimeSpeech.clear();
    gProfileRankedWinCount.clear();
    gProfileRankedWinPercent.clear();
    gProfileRankedWinsCount.clear();
    gLastProfileRankedSummary.clear();
    gProfileRankCurrent.clear();
    gProfileRankHighest.clear();
    gLastProfileRankPairSpeech.clear();
    gProfileArcadeWinCount.clear();
    gProfileTournamentCount.clear();
    gProfileTournamentVictory.clear();
    gProfileTreasureWinCount.clear();
    gProfileTreasureWinsCount.clear();
    gProfileQuickWinCount.clear();
    gProfileQuickWinPercent.clear();
    gProfileQuickWinsCount.clear();
    gProfilePlayerWinCount.clear();
    gProfilePlayerWinPercent.clear();
    gProfilePlayerWinsCount.clear();
    gLastProfileArcadeSpeech.clear();
    gLastProfileTournamentSpeech.clear();
    gLastProfileTreasureSpeech.clear();
    gLastProfileQuickSpeech.clear();
    gLastProfilePlayerSpeech.clear();
    gProfileDetailArcade1.clear(); gProfileDetailArcade2.clear(); gProfileDetailArcade3.clear();
    gProfileDetailTreasure1.clear(); gProfileDetailTreasure2.clear(); gProfileDetailTreasure3.clear();
    gProfileDetailRanked1.clear(); gProfileDetailRanked2.clear(); gProfileDetailRanked3.clear(); gProfileDetailRanked4.clear();
    gProfileDetailQuick1.clear(); gProfileDetailQuick2.clear(); gProfileDetailQuick3.clear(); gProfileDetailQuick4.clear();
    gProfileDetailPlayer1.clear(); gProfileDetailPlayer2.clear(); gProfileDetailPlayer3.clear(); gProfileDetailPlayer4.clear();
    gProfileDetailTournament1.clear(); gProfileDetailTournament2.clear(); gProfileDetailTournament3.clear();
    gLastProfileDetailArcadeSpeech.clear(); gLastProfileDetailTreasureSpeech.clear();
    gLastProfileDetailRankedSpeech.clear(); gLastProfileDetailQuickSpeech.clear();
    gLastProfileDetailPlayerSpeech.clear(); gLastProfileDetailTournamentSpeech.clear();
    for (auto& v:gProfileStatsTitles) v.clear();
    gLastProfileStatsHeadingSpeech.clear();
    gProfileSortOffTitle.clear();
    gProfileSortOnTitle.clear();
    gLastProfileSortSpeech.clear();
    gLastProfileStatsTotal.clear();
}

static void ResetLegacyJukeBoxFamily() {
    gLastJukeBoxStatus.clear();
    gLastJukeBoxName.clear();
    gLastJukeBoxTekkenName.clear();
}

static void ResetLegacyBowlFamily() {
    BowlNavigationReader::Reset();
    BowlMenuAccessibility::Reset();
    gLastBowlButtonHelp.clear();
    gBowlResult149.clear();
    gBowlResult150.clear();
    gBowlResult151.clear();
    gBowlResult152.clear();
    gLastBowlResultSpeech.clear();
}

static void ResetLegacyNewsFamily() {
    gLastNewsLTitle.clear();
    gLastNewsLBody.clear();
    gLastNewsSTitle.clear();
    gLastNewsSBody.clear();
}

static void BindLegacyFamilyOwner(uintptr_t callerRva,void* movie) {
    if (!movie) return;
    const uintptr_t story[]={
        RVA_STORY_CHAPTER_TITLE_RETURN,RVA_STORY_PROLOGUE_INIT_RETURN,RVA_STORY_PROLOGUE_UPDATE_RETURN,
        RVA_STORY_EP_CHAPTER_MAIN_RETURN,RVA_STORY_EP_CHAPTER_CHAR_RETURN,RVA_STORY_OPTION_HELP_RETURN,
        RVA_PICTURESTORY_CHAPTER_RENDER_RETURN,RVA_PICTURESTORY_CHAPTER_EMPTY_RETURN,
        RVA_PICTURESTORY_STORY_INIT_RETURN,RVA_PICTURESTORY_STORY_LIVE_RETURN,RVA_CHAPTER_TITLE_NUMBER_RETURN
    };
    const uintptr_t playing[]={
        RVA_PLAYINGSTATS_CHARACTER_LABEL_RETURN,RVA_PLAYINGSTATS_STAGE_LABEL_RETURN,RVA_PLAYINGSTATS_WORLD_LABEL_RETURN,
        RVA_PLAYINGSTATS_CHARACTER_VALUE_RETURN,RVA_PLAYINGSTATS_WORLD_VALUE_RETURN,RVA_PLAYINGSTATS_STAGE_VALUE_RETURN,
        RVA_PLAYINGSTATS_TITLE_L_RETURN,RVA_PLAYINGSTATS_TITLE_R_RETURN
    };
    const uintptr_t profile[]={
        RVA_PROFILE_CHARA_NAME1_RETURN,RVA_PROFILE_CHARA_NAME2_RETURN,RVA_PROFILE_CHARA_NAME3_RETURN,
        RVA_PROFILE_TITLE1_RETURN,RVA_PROFILE_TITLE2_RETURN,RVA_PROFILE_PLAY_TIME_RETURN,
        RVA_PROFILE_RANKED_WIN_COUNT_RETURN,RVA_PROFILE_RANKED_WIN_PERCENT_RETURN,RVA_PROFILE_RANKED_WINS_COUNT_RETURN,
        RVA_PROFILE_RANK_OFF_RETURN,RVA_PROFILE_HIGHEST_RANK_OFF_RETURN,RVA_PROFILE_RANK_ON_RETURN,RVA_PROFILE_HIGHEST_RANK_ON_RETURN,
        RVA_PROFILE_ARCADE_WIN_COUNT_RETURN,RVA_PROFILE_TOURNAMENT_COUNT_RETURN,RVA_PROFILE_TOURNAMENT_VICTORY_RETURN,
        RVA_PROFILE_TREASURE_WIN_COUNT_RETURN,RVA_PROFILE_TREASURE_WINS_COUNT_RETURN,
        RVA_PROFILE_QUICK_WIN_COUNT_RETURN,RVA_PROFILE_QUICK_WIN_PERCENT_RETURN,RVA_PROFILE_QUICK_WINS_COUNT_RETURN,
        RVA_PROFILE_PLAYER_WIN_COUNT_RETURN,RVA_PROFILE_PLAYER_WIN_PERCENT_RETURN,RVA_PROFILE_PLAYER_WINS_COUNT_RETURN,
        RVA_PROFILE_CHARA_ARCADE_WIN_COUNT_RETURN,RVA_PROFILE_CHARA_ARCADE_WIN_PER_RETURN,RVA_PROFILE_ARCADE_USAGE_RATE_RETURN,
        RVA_PROFILE_CHARA_TREASURE_WIN_COUNT_RETURN,RVA_PROFILE_CHARA_TREASURE_WIN_PER_RETURN,RVA_PROFILE_CHARA_TREASURE_USAGE_RATE_RETURN,
        RVA_PROFILE_RANKED_WIN_COUNT_DETAIL_RETURN,RVA_PROFILE_RANKED_WIN_PERCENT_DETAIL_RETURN,RVA_PROFILE_RANKED_MAX_CONSEC_RETURN,RVA_PROFILE_RANKED_USAGE_RATE_RETURN,
        RVA_PROFILE_QUICK_WIN_COUNT_DETAIL_RETURN,RVA_PROFILE_QUICK_WIN_PERCENT_DETAIL_RETURN,RVA_PROFILE_QUICK_MAX_CONSEC_RETURN,RVA_PROFILE_QUICK_USAGE_RATE_RETURN,
        RVA_PROFILE_PLAYER_WIN_COUNT_DETAIL_RETURN,RVA_PROFILE_PLAYER_WIN_PERCENT_DETAIL_RETURN,RVA_PROFILE_PLAYER_MAX_CONSEC_RETURN,RVA_PROFILE_PLAYER_USAGE_RATE_RETURN,
        RVA_PROFILE_TOURNAMENT_NUM_DETAIL_RETURN,RVA_PROFILE_TOURNAMENT_VICTORY_DETAIL_RETURN,RVA_PROFILE_TOURNAMENT_USAGE_RATE_RETURN,
        RVA_PROFILE_STATS_PAGE_TITLE1_RETURN,RVA_PROFILE_STATS_PAGE_TITLE2_RETURN,
        RVA_PROFILE_STATS_PANEL_TITLE1_RETURN,RVA_PROFILE_STATS_PANEL_TITLE2_RETURN,RVA_PROFILE_STATS_PANEL_TITLE3_RETURN,RVA_PROFILE_STATS_PANEL_TITLE4_RETURN,
        RVA_PROFILE_STATS_PANEL_TITLE5_RETURN,RVA_PROFILE_STATS_PANEL_TITLE6_RETURN,RVA_PROFILE_STATS_PANEL_TITLE7_RETURN,RVA_PROFILE_STATS_PANEL_TITLE8_RETURN,
        RVA_PROFILE_STATS_PANEL_TITLE9_RETURN,RVA_PROFILE_STATS_PANEL_TITLE10_RETURN,RVA_PROFILE_STATS_PANEL_TITLE11_RETURN,RVA_PROFILE_STATS_PANEL_TITLE12_RETURN,
        RVA_PROFILE_STATS_PANEL_TITLE13_RETURN,RVA_PROFILE_STATS_PANEL_TITLE14_RETURN,RVA_PROFILE_STATS_PANEL_TITLE15_RETURN,RVA_PROFILE_STATS_PANEL_TITLE16_RETURN,
        RVA_PROFILE_SORT_TITLE_RETURN,RVA_PROFILE_STATS_TOTAL_RETURN
    };
    const uintptr_t jukebox[]={RVA_JUKEBOX_STATUS_A_RETURN,RVA_JUKEBOX_STATUS_B_RETURN,RVA_JUKEBOX_NAME_RETURN,RVA_JUKEBOX_TEKKEN_NAME_RETURN};
    const uintptr_t bowl[]={
        RVA_BOWL_BUTTON_HELP_RETURN_A,RVA_BOWL_BUTTON_HELP_RETURN_B,
        RVA_BOWL_BUTTON_HELP_051_SLOT2_RETURN,RVA_BOWL_BUTTON_HELP_129_SLOT1_RETURN,RVA_BOWL_BUTTON_HELP_051_SLOT1_RETURN,RVA_BOWL_BUTTON_HELP_129_SLOT0_RETURN,
        RVA_BOWL_BUTTON_HELP_RAW_051_SLOT2_RETURN,RVA_BOWL_BUTTON_HELP_RAW_129_SLOT1_RETURN,RVA_BOWL_BUTTON_HELP_RAW_051_SLOT1_RETURN,RVA_BOWL_BUTTON_HELP_RAW_129_SLOT0_RETURN,
        RVA_BOWL_HELP_127_DISP_RETURN,RVA_BOWL_HELP_129_DISP_RETURN,RVA_BOWL_HELP_128_DISP_RETURN,RVA_BOWL_HELP_051_DISP2_RETURN,RVA_BOWL_HELP_053_DISP_RETURN,
        RVA_BOWL_HELP_051_RAW2_RETURN,RVA_BOWL_HELP_053_RAW_RETURN,RVA_BOWL_HELP_127_RAW_RETURN,RVA_BOWL_HELP_129_RAW_RETURN,RVA_BOWL_HELP_128_RAW_RETURN,
        RVA_BOWL_RESULT_149_RETURN,RVA_BOWL_RESULT_150A_RETURN,RVA_BOWL_RESULT_151_RETURN,RVA_BOWL_RESULT_150B_RETURN,RVA_BOWL_RESULT_152_RETURN
    };
    const uintptr_t news[]={
        RVA_NEWS_L_TITLE_RETURN,RVA_NEWS_L_BODY_RETURN,RVA_NEWS_S_TITLE_RETURN,RVA_NEWS_S_BODY_RETURN,
        RVA_NEWS_L_TITLE_RETURN_A,RVA_NEWS_L_BODY_RETURN_A,RVA_NEWS_S_TITLE_RETURN_A,
        RVA_NEWS_L_TITLE_RETURN_B,RVA_NEWS_L_BODY_RETURN_B,RVA_NEWS_S_TITLE_RETURN_B
    };

    size_t slot=BatchOwnerReentry::Table::kSlots;
    if (LegacyContains(callerRva,story,sizeof(story)/sizeof(story[0]))) slot=LEGACY_STORY;
    else if (LegacyContains(callerRva,playing,sizeof(playing)/sizeof(playing[0]))) slot=LEGACY_PLAYING_STATS;
    else if (LegacyContains(callerRva,profile,sizeof(profile)/sizeof(profile[0]))) slot=LEGACY_PROFILE;
    else if (LegacyContains(callerRva,jukebox,sizeof(jukebox)/sizeof(jukebox[0]))) slot=LEGACY_JUKEBOX;
    else if (LegacyContains(callerRva,bowl,sizeof(bowl)/sizeof(bowl[0]))) slot=LEGACY_BOWL;
    else if (LegacyContains(callerRva,news,sizeof(news)/sizeof(news[0]))) slot=LEGACY_NEWS;
    if (slot>=BatchOwnerReentry::Table::kSlots || !gLegacyFamilyOwners.Changed(slot,(uintptr_t)movie)) return;

    switch(slot) {
    case LEGACY_STORY: ResetLegacyStoryFamily(); break;
    case LEGACY_PLAYING_STATS: ResetLegacyPlayingStatsFamily(); break;
    case LEGACY_PROFILE: ResetLegacyProfileFamily(); break;
    case LEGACY_JUKEBOX: ResetLegacyJukeBoxFamily(); break;
    case LEGACY_BOWL: ResetLegacyBowlFamily(); break;
    case LEGACY_NEWS: ResetLegacyNewsFamily(); break;
    default: break;
    }
}

void ResetRankedSpeechCache() {
    gLegacyFamilyOwners.ResetAll();
    gLastRankedChallengerLanguage.clear();
    gRankedChallengerTitle.clear();
    gRankedChallengerMessage1.clear();
    gRankedChallengerButton1.clear();
    gRankedChallengerButton2.clear();
    gLastRankedChallengerIntroSpeech.clear();
    gLastRankedTitle1.clear();
    gLastRankedTitle2.clear();
    gLastRankedMatchListHeadingSpeech.clear();
    gLastNativeRankL.clear();
    gLastNativeRankR.clear();
    gLastCustomizeNativeItemName.clear();
    gLastPlayingStatsRight.clear();
    gLastPlayingStatsRightEffect.clear();
    gLastNativePlayerNameL.clear();
    gLastNativePlayerNameR.clear();
    gLastNativeWinsR.clear();
    gLastNativeCharaName.clear();
    gLastNativeCharaSlot=-1;
    // V230: Character Select/history caches are reset through the
    // dedicated helper below on native Online/Offline flow entry.
    gOptionsTitle1.clear();
    gLastOptionsTitleSpeech.clear();
    gLastOptionsValue0.clear();
    gLastOptionsValue1.clear();
    gLastOptionsCategoryLabel.clear();
    gEulaButton1.clear();
    gLastEulaButtonSpeech.clear();
    for (int p=0;p<2;p++) {
        for (int i=0;i<4;i++) {
            gFrameLabels[p][i].clear();
            gFrameValues[p][i].clear();
        }
        gLastFrameSpeech[p].clear();
    }
    gPrcCounterInfo.clear();
    gPrcCounterStart1.clear();
    gPrcCounterDifficulty1.clear();
    gPrcCounterStart2.clear();
    gLastPrcCounterSpeech.clear();
    gPmRoomPasswordPrompt.clear();
    gLastPmRoomPasswordSpeech.clear();
    gPmRoomSubMessage.clear();
    gPmRoomSubSelect.clear();
    gPmRoomSubOk.clear();
    gLastPmRoomSubSpeech.clear();
    gInputTextPrompt.clear();
    gInputTextConfirm1.clear();
    gInputTextConfirm2.clear();
    gInputTextButton1.clear();
    gLastInputTextSpeech.clear();
    gLastInputTextLiveValue.clear();
    gLastChatWindowInput.clear();
    gLastConfirmInputTextLiveValue.clear();
    gLastAttackDataSpeech.clear();
    gLastPracticeCommandSpeech.clear();
    for (int side=0;side<2;side++) {
        for (auto& v:gAttackDataValues[side]) v.clear();
        gAttackDataLastSummary[side].clear();
    }
    gPlayingStatsCharacterLabel.clear();
    gPlayingStatsStageLabel.clear();
    gPlayingStatsWorldLabel.clear();
    gLastPlayingStatsSpeech.clear();
    gLastPlayingStatsTitleL.clear();
    gLastPlayingStatsTitleR.clear();
    gLastProfileCharaName1.clear();
    gLastProfileCharaName2.clear();
    gLastProfileCharaName3.clear();
    gLastStoryChapterTitle.clear();
    gLastInformationBarSpeech.clear();
    gLastStoryPrologueSpeech.clear();
    gLastStoryEpisodeChapterSpeech.clear();
    gLastPlayerInfoRank.clear();
    gLastPlayerInfoCharacter.clear();
    gLastInformationBlinkSpeech.clear();
    gProfilePlayTimeLabel.clear();
    gLastProfilePlayTimeSpeech.clear();
    gProfileRankedWinCount.clear();
    gProfileRankedWinPercent.clear();
    gProfileRankedWinsCount.clear();
    gLastProfileRankedSummary.clear();
    gProfileRankCurrent.clear();
    gProfileRankHighest.clear();
    gLastProfileRankPairSpeech.clear();
    gProfileArcadeWinCount.clear();
    gProfileTournamentCount.clear();
    gProfileTournamentVictory.clear();
    gProfileTreasureWinCount.clear();
    gProfileTreasureWinsCount.clear();
    gProfileQuickWinCount.clear();
    gProfileQuickWinPercent.clear();
    gProfileQuickWinsCount.clear();
    gProfilePlayerWinCount.clear();
    gProfilePlayerWinPercent.clear();
    gProfilePlayerWinsCount.clear();
    gLastProfileArcadeSpeech.clear();
    gLastProfileTournamentSpeech.clear();
    gLastProfileTreasureSpeech.clear();
    gLastProfileQuickSpeech.clear();
    gLastProfilePlayerSpeech.clear();
    gProfileDetailArcade1.clear(); gProfileDetailArcade2.clear(); gProfileDetailArcade3.clear();
    gProfileDetailTreasure1.clear(); gProfileDetailTreasure2.clear(); gProfileDetailTreasure3.clear();
    gProfileDetailRanked1.clear(); gProfileDetailRanked2.clear(); gProfileDetailRanked3.clear(); gProfileDetailRanked4.clear();
    gProfileDetailQuick1.clear(); gProfileDetailQuick2.clear(); gProfileDetailQuick3.clear(); gProfileDetailQuick4.clear();
    gProfileDetailPlayer1.clear(); gProfileDetailPlayer2.clear(); gProfileDetailPlayer3.clear(); gProfileDetailPlayer4.clear();
    gProfileDetailTournament1.clear(); gProfileDetailTournament2.clear(); gProfileDetailTournament3.clear();
    gLastProfileDetailArcadeSpeech.clear(); gLastProfileDetailTreasureSpeech.clear();
    gLastProfileDetailRankedSpeech.clear(); gLastProfileDetailQuickSpeech.clear();
    gLastProfileDetailPlayerSpeech.clear(); gLastProfileDetailTournamentSpeech.clear();
    for (int i=0;i<18;++i) gProfileStatsTitles[i].clear();
    gLastProfileStatsHeadingSpeech.clear();
    gProfileSortOffTitle.clear();
    gProfileSortOnTitle.clear();
    gLastProfileSortSpeech.clear();
    gLastProfileStatsTotal.clear();
    gLastJukeBoxStatus.clear();
    gLastJukeBoxName.clear();
    gLastJukeBoxTekkenName.clear();
    gLastChapterNumberSpeech.clear();
    gLastLeaderboardStatsPlayer.clear();
    gLastLeaderboardStatsText01.clear();
    gLastLeaderboardStatsText04.clear();
    gLastLeaderboardStatsText06.clear();
    gLastLeaderboardStatsText11.clear();
    gLeaderboardStatsText07.clear();
    gLeaderboardStatsText08.clear();
    gLeaderboardStatsText09.clear();
    gLeaderboardStatsText10.clear();
    gLastLeaderboardStatsExtraSpeech.clear();
    gOnlinePlayerListPmHeader0.clear();
    gOnlinePlayerListPmHeader1.clear();
    gOnlinePlayerListPmHeader2.clear();
    gLastOnlinePlayerListPmHeaderSpeech.clear();
    gLastOptionWindowsTitle.clear();
    gOnlinePlayerListTitle1.clear();
    gLastOnlinePlayerListTitle2.clear();
    gLastOnlinePlayerListCombinedTitleSpeech.clear();
    gLastOnlinePlayerListScreenSpeech.clear();
    gLastOnlinePlayerListButton.clear();
    gLastTitleMessage.clear();
    gLastStoryOptionHelp.clear();
    gOnlinePlayerListHeader0.clear();
    gOnlinePlayerListHeader1.clear();
    gLastOnlinePlayerListHeaderSpeech.clear();
    gLastPictureStoryChapter.clear();
    gLastPictureStoryText.clear();
    gLastOptionWindowsBattleMode.clear();
    gLastOptionWindowsStageCount.clear();
    gLastOptionWindowsBattleTimer.clear();
    gLastOptionWindowsPracticeTimer.clear();
    gOptionWindowsRtt.clear();
    gOptionWindowsDelay.clear();
    gOptionWindowsRollback.clear();
    gLastOptionWindowsNetworkSpeech.clear();
    gLeaderboardMyTopBtn.clear();
    gLeaderboardCharaBtn.clear();
    gLeaderboardAllFriendBtn.clear();
    gLastLeaderboardControlSpeech.clear();
    gLastLeaderboardScoreType.clear();
    gLastLeaderboardAreaName.clear();
    gLastLeaderboardMyTopValue.clear();
    gLastLeaderboardAllFriendValue.clear();
    gLastLeaderboardCharaName.clear();
    for (auto& s:gTournamentSessionFixed) s.clear();
    gLastTournamentSessionFixedSpeech.clear();
    for (auto& s:gPlayerMatchSessionSort) s.clear();
    gLastPlayerMatchSessionSortSpeech.clear();
    gPmSessionTitle1.clear();
    gPmSessionTitle2.clear();
    gLastPmSessionTitleSpeech.clear();
    gPmRoomScreenTitle1.clear();
    gLastPmRoomScreenTitleSpeech.clear();
    gTournamentCreateTitle1.clear();
    gTournamentCreateTitle2.clear();
    gLastTournamentCreateTitleSpeech.clear();
    gTourMode259CreateButton.clear();
    gLastTourMode259Summary.clear();
    gTourMode257Option0.clear();
    gTourMode257CreateButton.clear();
    gLastTourMode257Summary.clear();
    gLastSteamDialogMessage.clear();
    gLastImageDialogMessage.clear();
    gIconHelpMessage.clear();
    gIconHelpMessage2.clear();
    gIconHelpMessage3.clear();
    gLastIconHelpSpeech.clear();
    BowlNavigationReader::Reset();
    gLastBowlButtonHelp.clear();
    gBowlResult149.clear();
    gBowlResult150.clear();
    gBowlResult151.clear();
    gBowlResult152.clear();
    gLastBowlResultSpeech.clear();
    gNativeEsrbDialogButton.clear();
    gLastNativeEsrbDialogSpeech.clear();
}

static std::wstring gLastGalleryMode;
static std::wstring gLastGalleryMoneyTitle;
static std::wstring gLastGalleryMovie;
static std::wstring gLastGalleryIllust;
static std::wstring gLastGalleryItemTotal;

void ResetGallerySharedSpeechCache() {
    gLastGalleryMode.clear();
    gLastGalleryMoneyTitle.clear();
    gLastGalleryMovie.clear();
    gLastGalleryIllust.clear();
    gLastGalleryItemTotal.clear();
}

// Character Select exact player information fields are handled by this
// shared text-renderer hook, so declarations must live in this namespace
// and appear before TextDetour.
constexpr uintptr_t RVA_CS_PLAYERNAME_L_PATH=0x0281AC58;
constexpr uintptr_t RVA_CS_PLAYERNAME_R_PATH=0x0281AC68;
constexpr uintptr_t RVA_CS_WINS_L_PATH=0x0281AC08;
constexpr uintptr_t RVA_CS_WINS_R_PATH=0x0281ACE0;
constexpr uintptr_t RVA_CS_PLAYERNAME_RETURN=0x00481B4A;
constexpr uintptr_t RVA_CS_WINS_RETURN=0x00481C53;

static std::wstring gLastCsPlayerNameL;
static std::wstring gLastCsPlayerNameR;
static std::wstring gLastCsWinsL;
static std::wstring gLastCsWinsR;

// V51 SAFE — Character Select History exact aggregate fields.
constexpr uintptr_t RVA_CS_HISTORY_WINS1_PATH=0x0281A268;
constexpr uintptr_t RVA_CS_HISTORY_WINS2_PATH=0x0281A3B0;
constexpr uintptr_t RVA_CS_HISTORY_DRAW_PATH=0x0281A4B0;

constexpr uintptr_t RVA_CS_HISTORY_WINS1_RETURN=0x00481227;
constexpr uintptr_t RVA_CS_HISTORY_WINS2_RETURN=0x0048153B;
constexpr uintptr_t RVA_CS_HISTORY_DRAW_RETURN=0x0048184B;

static std::wstring gLastCsHistoryWins1;
static std::wstring gLastCsHistoryWins2;
static std::wstring gLastCsHistoryDraw;

void ResetCharacterSelectSpeechCache() {
    gLastCsPlayerNameL.clear();
    gLastCsPlayerNameR.clear();
    gLastCsWinsL.clear();
    gLastCsWinsR.clear();
    gLastCsHistoryWins1.clear();
    gLastCsHistoryWins2.clear();
    gLastCsHistoryDraw.clear();
}

// V54 SAFE — Treasure Battle / Banner exact unlock message.
// SwfBanner::exec writes localization key unlock_msg_017
// into $small_win_message3_s through the already-stable shared text path.
constexpr uintptr_t RVA_TREASURE_UNLOCK_MESSAGE_PATH=0x0285F210;
constexpr uintptr_t RVA_TREASURE_UNLOCK_MESSAGE_RETURN=0x005421A1;
static std::wstring gLastTreasureUnlockMessage;

// V55 SAFE — Treasure Battle / Banner exact title.
// Native code resolves unlock_msg_014 and writes it to $small_win_title.
constexpr uintptr_t RVA_TREASURE_UNLOCK_TITLE_PATH=0x02860900;
constexpr uintptr_t RVA_TREASURE_UNLOCK_TITLE_RETURN=0x005420F1;
static std::wstring gLastTreasureUnlockTitle;

// V56 SAFE — Treasure Battle / Banner second exact unlock message.
// In native branch EBX == 2, unlock_msg_017 is written to
// $small_win_message2_s through the already-stable shared text path.
constexpr uintptr_t RVA_TREASURE_UNLOCK_MESSAGE2_PATH=0x02860928;
constexpr uintptr_t RVA_TREASURE_UNLOCK_MESSAGE2_RETURN=0x0054211D;
static std::wstring gLastTreasureUnlockMessage2;

// V57 SAFE — Treasure Battle / Banner exact button text.
// Native code writes localization key com_ok to $small_win_button.
constexpr uintptr_t RVA_TREASURE_BANNER_BUTTON_PATH=0x0285F270;
constexpr uintptr_t RVA_TREASURE_BANNER_BUTTON_RETURN=0x005421E9;
static std::wstring gLastTreasureBannerButton;

// V58 SAFE — exact SW_UI_Dialog_Unlock small-window fields.
// Wrapper VA 0x140542950 passes unlock_msg_026 / unlock_msg_027
// into native dialog renderer VA 0x140542770.
constexpr uintptr_t RVA_UNLOCK_DIALOG_TITLE_PATH=0x02860500;
constexpr uintptr_t RVA_UNLOCK_DIALOG_TITLE_RETURN=0x005427CA;
constexpr uintptr_t RVA_UNLOCK_DIALOG_MESSAGE2_PATH=0x02860520;
constexpr uintptr_t RVA_UNLOCK_DIALOG_MESSAGE2_RETURN=0x005427F2;
constexpr uintptr_t RVA_UNLOCK_DIALOG_MESSAGE3_PATH=0x028605B8;
constexpr uintptr_t RVA_UNLOCK_DIALOG_MESSAGE3_RETURN=0x00542872;

// V117 SAFE: exact native SW_UI_Dialog_Unlock confirmation button.
// Native renderer writes localization key com_ok to $small_win_button
// through the already-installed shared renderer 0x004570E0.
constexpr uintptr_t RVA_UNLOCK_DIALOG_BUTTON_PATH=0x02860620;
constexpr uintptr_t RVA_UNLOCK_DIALOG_BUTTON_RETURN=0x005428BA;

// V118 SAFE: big unlock-window native fields.
// Exact native sequence in the unlock renderer:
//   unlock_msg_003 -> $big_win_title      via shared renderer 0x004570E0
//   dynamic native text -> $big_win_message2_s via shared setter 0x00458250
//   com_ok -> $big_win_button            via shared renderer 0x004570E0
constexpr uintptr_t RVA_BIG_UNLOCK_TITLE_PATH=0x0285F3F8;
constexpr uintptr_t RVA_BIG_UNLOCK_TITLE_RETURN=0x005408D6;
constexpr uintptr_t RVA_BIG_UNLOCK_MESSAGE2_PATH=0x0285F408;
constexpr uintptr_t RVA_BIG_UNLOCK_MESSAGE2_RETURN=0x00540904;
constexpr uintptr_t RVA_BIG_UNLOCK_BUTTON_PATH=0x0285F420;
constexpr uintptr_t RVA_BIG_UNLOCK_BUTTON_RETURN=0x0054092B;

// V119 SAFE: second native big unlock-window variant.
// Same native semantics, distinct exact UI paths and call sites.
constexpr uintptr_t RVA_BIG_UNLOCK2_TITLE_PATH=0x0285FDC0;
constexpr uintptr_t RVA_BIG_UNLOCK2_TITLE_RETURN=0x00541CAB;
constexpr uintptr_t RVA_BIG_UNLOCK2_MESSAGE2_PATH=0x0285FDE8;
constexpr uintptr_t RVA_BIG_UNLOCK2_MESSAGE2_RETURN=0x00541D35;
constexpr uintptr_t RVA_BIG_UNLOCK2_BUTTON_PATH=0x0285FE08;
constexpr uintptr_t RVA_BIG_UNLOCK2_BUTTON_RETURN=0x00541D5C;

static std::wstring gLastUnlockDialogTitle;
static std::wstring gLastUnlockDialogMessage;
static std::wstring gLastUnlockDialogButton;
static std::wstring gLastBigUnlockTitle;
static std::wstring gLastBigUnlockButton;
static std::wstring gLastBigUnlock2Title;
static std::wstring gLastBigUnlock2Button;

void ResetFlowSpeechCache() {
    gLastSessionName.clear();
    gLastSessionGeneration=~0ULL;
    for (auto& roomName:gSessionNameByPanel)
        roomName.clear();
    gLastSessionHostLanguage.clear();
    gLastSessionHostLanguageGeneration=~0ULL;
    gLastRankedShogo.clear();
    gLastRankedShogoGeneration=~0ULL;
    gLastRankedLanguage.clear();
    gLastRankedLanguageGeneration=~0ULL;
    gLastTreasureUnlockMessage.clear();
    gLastTreasureUnlockTitle.clear();
    gLastTreasureUnlockMessage2.clear();
    gLastTreasureBannerButton.clear();
    gLastUnlockDialogTitle.clear();
    gLastUnlockDialogMessage.clear();
    gLastUnlockDialogButton.clear();
    gLastBigUnlockTitle.clear();
    gLastBigUnlockButton.clear();
    gLastBigUnlock2Title.clear();
    gLastBigUnlock2Button.clear();
}

static int SelectedPanel() { return gSelectedPanel; }
static uint64_t Generation() { return gGeneration; }

static bool IsSelectedPath(const char* path,const char* format) {
    if (!path || !format || gSelectedPanel<0 || gSelectedPanel>10)
        return false;

    char expected[64]{};
    sprintf_s(expected,format,gSelectedPanel);
    return strcmp(path,expected)==0;
}

static bool IsSelectedSessionPath(const char* path) {
    return IsSelectedPath(path,"$SessionName%d");
}

static bool IsSelectedHostPath(const char* path) {
    return IsSelectedPath(path,"$HostPlayerName%d");
}

static bool IsSelectedHostLanguagePath(const char* path) {
    return IsSelectedPath(path,"$HostLanguage%d");
}

static bool IsSelectedHostLanguageGlowPath(const char* path) {
    return IsSelectedPath(path,"$HostLanguage%d_Glow");
}

static void __fastcall CursorDetour(void* self,int selectedPanel) {
    gCursorOriginal(self,selectedPanel);

    SessionResults::Select(*reinterpret_cast<void**>((uintptr_t)self+0x20),selectedPanel);
    {
        const auto selected=SessionResults::SelectedCharacter();
        // Empty/ambiguous selection must invalidate the previous opponent.
        OnlineVersusLoadingReader::RememberOpponent(
                OnlineVersusLoadingReader::SourceKind::PlayerMatchSearch,
                selected.movie,selected.row,selected.character,GetTickCount64());
    }
    gSelectedPanel=selectedPanel;
    ++gGeneration;
}


static void __fastcall TextDetour(
    void* movie,
    const char* path,
    const char* text,
    int arg4,
    int arg5,
    int arg6)
{
    gTextOriginal(movie,path,text,arg4,arg5,arg6);

    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    uintptr_t caller=(uintptr_t)_ReturnAddress();
    uintptr_t callerRva=(caller>=base)?(caller-base):0;
    if(CharacterSelectSlotSelect::HandleSlotName(callerRva,path,text))return;

    {
        auto confirmation=RoomNameConfirmReader::Capture(callerRva,(uintptr_t)movie,path,FocusedUi::Text(text,true));
        if(!confirmation.empty())T7Speech::SayInterrupt(confirmation.c_str());
    }
    BindLegacyFamilyOwner(callerRva,movie);
    if(LeaderboardCharacterReader::Matches(callerRva)&&LeaderboardCharacterReader::Capture(callerRva,(uintptr_t)movie,path,FocusedUi::Text(text,true)))return;
    if(LeaderboardReader::MatchesCaller(callerRva)&&LeaderboardReader::Capture(callerRva,(uintptr_t)movie,path,FocusedUi::Text(text,true),GetTickCount64()))return;
    if(LobbyReader::Capture(callerRva,movie,path,text,true))return;
    if(SessionResults::Capture(callerRva,movie,path,text,true))return;
    // E.1: genuine 6-player Player Match Session Room text routes.
    // These returns are isolated to the native 0x50Fxxx room-row builder.
    if(PlayerMatchSessionRoom::CaptureRenderer(callerRva,movie,path,text))return;

    // V3.20.8: cache native Bowl menu labels. This is observation-only and
    // deliberately falls through so existing renderer readers keep behaving.
    BowlMenuAccessibility::CaptureRenderer(callerRva,movie,path,text);

    if (StoryAccessibility::HandleText(callerRva,movie,path,text,true) ||
        CustomizationAccessibility::HandleText(callerRva,movie,path,text,true))
        return;

    // V256: retain descriptions and speak them after the selected item.
    if (DescriptionRuntime::Capture(callerRva,movie,path,text,true))
        return;

    // V218 SAFE: native left/right option-command panel.
    if (NativeOptionCommandAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V112 SAFE: Button Mapping native Operation1..4 labels.
    // These four fields are rendered by Tekken itself through this already-
    // installed shared renderer and correspond 1:1 to Panel25..Panel28.
    if (ButtonMappingAccessibility::CacheOperationLabel(
        callerRva,movie,path,text))
        return;

    // V88 SAFE: Create Tournament native option names + selected value.
    if (OnlineTournamentCreateAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V245 SAFE: Player Match Search/Room native option-name families.
    if (PlayerMatchSearchOptionsAccessibility::HandleRenderer(
        callerRva,path,text,movie))
        return;

    // V248 VERY HUGE: current-package-only exact native content routes.
    if (V248VeryHugeCurrentOnlyAccessibility::HandleRenderer(
        callerRva,path,text,movie))
        return;

    // V244 SAFE VERY HUGE: customization and native c/v blocks.
    if (CustomizationInputHugeAccessibility::HandleRenderer(
        callerRva,path,text,movie))
        return;

    // V243 SAFE VERY HUGE: complete P1/P2 native command/text block.
    if (ControllerAndViewerHelpHugeAccessibility::HandleRenderer(
        callerRva,path,text,movie))
        return;

    // V242 SAFE VERY HUGE: online/tournament exact native renderer routes.
    if (OnlineTournamentReliabilityBatchAccessibility::HandleRenderer(
        callerRva,path,text,movie))
        return;

    // V241 SAFE VERY HUGE: residual exact native renderer fields.
    if (ResidualExactNativeBatchAccessibility::HandleRenderer(
        callerRva,path,text,movie))
        return;

    // V240 SAFE VERY HUGE: large native option/category/value batch.
    if (LargeNativeOptionBatchAccessibility::HandleRenderer(
        callerRva,path,text,movie))
        return;

    // V239 SAFE: Profile rank/character statistics list.
    if (ProfileRankListAccessibility::HandleRenderer(
        callerRva,path,text,movie))
        return;

    // V238 SAFE: Playing Stats per-stage native stage names.
    if (PlayingStatsStageAccessibility::HandleRenderer(
        callerRva,path,text,movie))
        return;

    // V236 SAFE: Player Match Session Room native values.
    if (PlayerMatchSessionRoomExtraAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V235 SAFE: Tournament Result native tournament name and position fields.
    if (OnlineTournamentResultAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V91 SAFE: Tournament Exchange native messages + buttons.
    if (OnlineTournamentExchangeAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V102 SAFE: Tournament Obi native call/start text.
    if (OnlineTournamentObiAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V104 SAFE: Tournament bracket native prize-money amount.
    if (OnlineTournamentBracketPrizeAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V188 SAFE: Single/Double tournament native title/name.
    if (OnlineTournamentBracketTitleAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V189 SAFE: Tournament Session List native elimination rows.
    if (OnlineTournamentSessionListAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V105 SAFE: Tournament bracket native player-name updates.
    if (OnlineTournamentBracketPlayersAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V106 SAFE: Tournament bracket native AcqRoundNum fields.
    if (OnlineTournamentBracketAcqRoundAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V107 SAFE: Tournament bracket native round names.
    if (OnlineTournamentBracketRoundsAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V108 SAFE: native Options License screen title.
    if (OptionsLicenseAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V94 SAFE: Player Match -> Create Session native labels/values.
    if (PlayerMatchCreateSessionAccessibility::HandleRenderer(
        callerRva,path,text))
        return;

    // V111 SAFE: Player Match Session List — native language of host for
    // the row selected by Tekken's existing native cursor.
    if ((callerRva==RVA_SESSION_HOST_LANGUAGE_RETURN &&
         IsSelectedHostLanguagePath(path)) ||
        (callerRva==RVA_SESSION_HOST_LANGUAGE_GLOW_RETURN &&
         IsSelectedHostLanguageGlowPath(path))) {

        if (!text || !*text)
            return;

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);
        if (value.empty())
            return;

        // _Glow is the visual duplicate of the same native string.
        if (callerRva==RVA_SESSION_HOST_LANGUAGE_GLOW_RETURN)
            return;

        uint64_t generation=Generation();
        if (value==gLastSessionHostLanguage &&
            generation==gLastSessionHostLanguageGeneration)
            return;

        gLastSessionHostLanguage=value;
        gLastSessionHostLanguageGeneration=generation;

        std::wstring speech=value;
        T7Speech::Say(speech.c_str());
        return;
    }

    // V55 SAFE: Treasure Battle exact native unlock/banner title.
    const char* treasureUnlockTitlePath=
        reinterpret_cast<const char*>(
            base+RVA_TREASURE_UNLOCK_TITLE_PATH);

    if (callerRva==RVA_TREASURE_UNLOCK_TITLE_RETURN &&
        path==treasureUnlockTitlePath) {

        if (!text || !*text)
            return;

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (value.empty() || value==gLastTreasureUnlockTitle)
            return;

        gLastTreasureUnlockTitle=value;

        T7Speech::Say(value.c_str());
        return;
    }




    // V58 SAFE: exact native SW_UI_Dialog_Unlock title.
    const char* unlockDialogTitlePath=
        reinterpret_cast<const char*>(
            base+RVA_UNLOCK_DIALOG_TITLE_PATH);

    if (callerRva==RVA_UNLOCK_DIALOG_TITLE_RETURN &&
        path==unlockDialogTitlePath) {
        if (!text || !*text) return;

        // Build B: title is the first proven write of the small unlock
        // dialog. Treat it as a fresh dialog lifecycle so an identical
        // unlock popup is readable when opened again.
        gLastUnlockDialogTitle.clear();
        gLastUnlockDialogMessage.clear();
        gLastUnlockDialogButton.clear();

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (value.empty()) return;

        gLastUnlockDialogTitle=value;
        T7Speech::Say(value.c_str());
        return;
    }

    // V58 SAFE: exact native SW_UI_Dialog_Unlock message.
    const char* unlockDialogMessage2Path=
        reinterpret_cast<const char*>(
            base+RVA_UNLOCK_DIALOG_MESSAGE2_PATH);
    const char* unlockDialogMessage3Path=
        reinterpret_cast<const char*>(
            base+RVA_UNLOCK_DIALOG_MESSAGE3_PATH);

    if ((callerRva==RVA_UNLOCK_DIALOG_MESSAGE2_RETURN &&
         path==unlockDialogMessage2Path) ||
        (callerRva==RVA_UNLOCK_DIALOG_MESSAGE3_RETURN &&
         path==unlockDialogMessage3Path)) {
        if (!text || !*text) return;

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (value.empty() || value==gLastUnlockDialogMessage) return;

        gLastUnlockDialogMessage=value;
        T7Speech::Say(value.c_str());
        return;
    }

    // V119 SAFE: second native big unlock-window title.
    const char* bigUnlock2TitlePath=
        reinterpret_cast<const char*>(base+RVA_BIG_UNLOCK2_TITLE_PATH);

    if (callerRva==RVA_BIG_UNLOCK2_TITLE_RETURN &&
        path==bigUnlock2TitlePath) {
        if (!text || !*text)
            return;

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (value.empty() || value==gLastBigUnlock2Title)
            return;

        gLastBigUnlock2Title=value;
        T7Speech::Say(value.c_str());
        return;
    }

    // V119 SAFE: second native big unlock-window confirmation button.
    const char* bigUnlock2ButtonPath=
        reinterpret_cast<const char*>(base+RVA_BIG_UNLOCK2_BUTTON_PATH);

    if (callerRva==RVA_BIG_UNLOCK2_BUTTON_RETURN &&
        path==bigUnlock2ButtonPath) {
        if (!text || !*text)
            return;

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (value.empty() || value==gLastBigUnlock2Button)
            return;

        gLastBigUnlock2Button=value;
        T7Speech::Say(value.c_str());
        return;
    }

    // V118 SAFE: big unlock-window native title.
    const char* bigUnlockTitlePath=
        reinterpret_cast<const char*>(base+RVA_BIG_UNLOCK_TITLE_PATH);

    if (callerRva==RVA_BIG_UNLOCK_TITLE_RETURN &&
        path==bigUnlockTitlePath) {
        if (!text || !*text)
            return;

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (value.empty() || value==gLastBigUnlockTitle)
            return;

        gLastBigUnlockTitle=value;
        T7Speech::Say(value.c_str());
        return;
    }

    // V118 SAFE: big unlock-window native confirmation button.
    const char* bigUnlockButtonPath=
        reinterpret_cast<const char*>(base+RVA_BIG_UNLOCK_BUTTON_PATH);

    if (callerRva==RVA_BIG_UNLOCK_BUTTON_RETURN &&
        path==bigUnlockButtonPath) {
        if (!text || !*text)
            return;

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (value.empty() || value==gLastBigUnlockButton)
            return;

        gLastBigUnlockButton=value;
        T7Speech::Say(value.c_str());
        return;
    }

    // V117 SAFE: exact native SW_UI_Dialog_Unlock confirmation button.
    const char* unlockDialogButtonPath=
        reinterpret_cast<const char*>(
            base+RVA_UNLOCK_DIALOG_BUTTON_PATH);

    if (callerRva==RVA_UNLOCK_DIALOG_BUTTON_RETURN &&
        path==unlockDialogButtonPath) {
        if (!text || !*text)
            return;

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (value.empty() || value==gLastUnlockDialogButton)
            return;

        gLastUnlockDialogButton=value;

        T7Speech::Say(value.c_str());
        return;
    }

    // V57 SAFE: Treasure Battle exact native banner button text.
    const char* treasureBannerButtonPath=
        reinterpret_cast<const char*>(
            base+RVA_TREASURE_BANNER_BUTTON_PATH);

    if (callerRva==RVA_TREASURE_BANNER_BUTTON_RETURN &&
        path==treasureBannerButtonPath) {

        if (!text || !*text)
            return;

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (value.empty() || value==gLastTreasureBannerButton)
            return;

        gLastTreasureBannerButton=value;

        T7Speech::Say(value.c_str());
        return;
    }

    // V56 SAFE: Treasure Battle exact native second unlock/banner message.
    const char* treasureUnlockMessage2Path=
        reinterpret_cast<const char*>(
            base+RVA_TREASURE_UNLOCK_MESSAGE2_PATH);

    if (callerRva==RVA_TREASURE_UNLOCK_MESSAGE2_RETURN &&
        path==treasureUnlockMessage2Path) {

        if (!text || !*text)
            return;

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (value.empty() || value==gLastTreasureUnlockMessage2)
            return;

        gLastTreasureUnlockMessage2=value;

        T7Speech::Say(value.c_str());
        return;
    }

    // V54 SAFE: Treasure Battle exact native unlock/banner message.
    const char* treasureUnlockPath=
        reinterpret_cast<const char*>(
            base+RVA_TREASURE_UNLOCK_MESSAGE_PATH);

    if (callerRva==RVA_TREASURE_UNLOCK_MESSAGE_RETURN &&
        path==treasureUnlockPath) {

        if (!text || !*text)
            return;

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (value.empty() || value==gLastTreasureUnlockMessage)
            return;

        gLastTreasureUnlockMessage=value;

        T7Speech::Say(value.c_str());
        return;
    }

    // My Replays exact selected replay metadata.
    if (ReplaySelectAccessibility::HandleText(callerRva,path,text))
        return;

    // Gallery exact selected-item price.
    if (GallerySelection::HandlePrice(callerRva,path,text))
        return;

    // Character Select exact player names.
    const char* csPlayerNameL=
        reinterpret_cast<const char*>(base+RVA_CS_PLAYERNAME_L_PATH);
    const char* csPlayerNameR=
        reinterpret_cast<const char*>(base+RVA_CS_PLAYERNAME_R_PATH);
    const char* csWinsL=
        reinterpret_cast<const char*>(base+RVA_CS_WINS_L_PATH);
    const char* csWinsR=
        reinterpret_cast<const char*>(base+RVA_CS_WINS_R_PATH);

    if (callerRva==RVA_CS_PLAYERNAME_RETURN &&
        (path==csPlayerNameL || path==csPlayerNameR) &&
        text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty()) {
            std::wstring* last=(path==csPlayerNameL)?
                &gLastCsPlayerNameL:&gLastCsPlayerNameR;

            if (value!=*last) {
                *last=value;
                T7Speech::Say(value.c_str());
            }
        }
        return;
    }

    if (callerRva==RVA_CS_WINS_RETURN &&
        (path==csWinsL || path==csWinsR) &&
        text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty()) {
            std::wstring* last=(path==csWinsL)?
                &gLastCsWinsL:&gLastCsWinsR;

            if (value!=*last) {
                *last=value;
                T7Speech::Say(value.c_str());
            }
        }
        return;
    }


    // Character Select History: exact native aggregate left wins,
    // right wins and draw text fields.
    const char* csHistoryWins1=
        reinterpret_cast<const char*>(base+RVA_CS_HISTORY_WINS1_PATH);
    const char* csHistoryWins2=
        reinterpret_cast<const char*>(base+RVA_CS_HISTORY_WINS2_PATH);
    const char* csHistoryDraw=
        reinterpret_cast<const char*>(base+RVA_CS_HISTORY_DRAW_PATH);

    auto speakHistory=[&](
        const char* raw,
        std::wstring& last)
    {
        if (!raw || !*raw)
            return;

        std::wstring value=T7Loc::Resolve(raw);
        if (value.empty())
            value=T7Loc::ToWide(raw);

        if (value.empty() || value==last)
            return;

        last=value;
        T7Speech::Say(value.c_str());
    };

    if (callerRva==RVA_CS_HISTORY_WINS1_RETURN &&
        path==csHistoryWins1) {
        speakHistory(text,
            gLastCsHistoryWins1);
        return;
    }

    if (callerRva==RVA_CS_HISTORY_WINS2_RETURN &&
        path==csHistoryWins2) {
        speakHistory(text,
            gLastCsHistoryWins2);
        return;
    }

    if (callerRva==RVA_CS_HISTORY_DRAW_RETURN &&
        path==csHistoryDraw) {
        speakHistory(text,
            gLastCsHistoryDraw);
        return;
    }

    // Result screen Fight Money detail rows.
    if (ResultFightMoneyDetails::Handle(
        movie,callerRva,path,text,true))
        return;

    // Result screen: exact TotalTitle/TotalValue through native
    // renderer 0x1404570E0.
    const char* resultTotalTitlePath=
        reinterpret_cast<const char*>(base+RVA_RESULT_TOTAL_TITLE_PATH);
    const char* resultTotalValuePath=
        reinterpret_cast<const char*>(base+RVA_RESULT_TOTAL_VALUE_PATH);

    if (callerRva==RVA_RESULT_TOTAL_TITLE_RENDER_RETURN &&
        path==resultTotalTitlePath && text && *text) {
        BindResultTotalMovie(movie);
        std::wstring title=T7Loc::Resolve(text);
        if (title.empty())
            title=T7Loc::ToWide(text);

        if (!title.empty())
            gLastResultTotalTitle=title;
        return;
    }

    if (callerRva==RVA_RESULT_TOTAL_VALUE_RENDER_RETURN &&
        path==resultTotalValuePath && text && *text) {
        BindResultTotalMovie(movie);
        std::wstring value=T7Loc::ToWide(text);
        if (value.empty())
            return;

        std::wstring speech;
        if (!gLastResultTotalTitle.empty()) {
            speech+=gLastResultTotalTitle;
            speech+=L", ";
        }
        speech+=value;

        if (speech!=gLastResultTotalValue) {
            gLastResultTotalValue=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // V206 SAFE: native News large/small title and body.
    {
        const char* newsLTitle=reinterpret_cast<const char*>(base+RVA_NEWS_L_TITLE_PATH);
        const char* newsLBody =reinterpret_cast<const char*>(base+RVA_NEWS_L_BODY_PATH);
        const char* newsSTitle=reinterpret_cast<const char*>(base+RVA_NEWS_S_TITLE_PATH);
        const char* newsSBody =reinterpret_cast<const char*>(base+RVA_NEWS_S_BODY_PATH);

        const wchar_t* label=nullptr;
        std::wstring* last=nullptr;
        if ((callerRva==RVA_NEWS_L_TITLE_RETURN ||
             callerRva==RVA_NEWS_L_TITLE_RETURN_A ||
             callerRva==RVA_NEWS_L_TITLE_RETURN_B) && path==newsLTitle) {
            label=T7_TEXT(L"News",L"Aktualności"); last=&gLastNewsLTitle;
        } else if ((callerRva==RVA_NEWS_L_BODY_RETURN ||
                    callerRva==RVA_NEWS_L_BODY_RETURN_A ||
                    callerRva==RVA_NEWS_L_BODY_RETURN_B) && path==newsLBody) {
            label=T7_TEXT(L"News",L"Aktualności"); last=&gLastNewsLBody;
        } else if ((callerRva==RVA_NEWS_S_TITLE_RETURN ||
                    callerRva==RVA_NEWS_S_TITLE_RETURN_A ||
                    callerRva==RVA_NEWS_S_TITLE_RETURN_B) && path==newsSTitle) {
            label=T7_TEXT(L"News",L"Aktualności"); last=&gLastNewsSTitle;
        } else if (callerRva==RVA_NEWS_S_BODY_RETURN && path==newsSBody) {
            label=T7_TEXT(L"News",L"Aktualności"); last=&gLastNewsSBody;
        }

        if (last && text && *text) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            if (!value.empty() && value!=*last) {
                *last=value;
                T7Speech::Say(value.c_str());
            }
            return;
        }
    }

    // V206 SAFE: exact native player-count labels.
    {
        const char* playerNum=reinterpret_cast<const char*>(base+RVA_PLAYER_NUM_PATH);
        const char* playerNum2=reinterpret_cast<const char*>(base+RVA_PLAYER_NUM2_PATH);
        std::wstring* last=nullptr;
        const wchar_t* label=nullptr;
        if (callerRva==RVA_PLAYER_NUM_RETURN && path==playerNum) {
            last=&gLastPlayerNum; label=T7_TEXT(L"Players, field 1",L"Gracze, pole 1");
        } else if (callerRva==RVA_PLAYER_NUM2_RETURN && path==playerNum2) {
            last=&gLastPlayerNum2; label=T7_TEXT(L"Players, field 2",L"Gracze, pole 2");
        }
        if (last && text && *text) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            if (!value.empty() && value!=*last) {
                *last=value;
                T7Speech::Say(value.c_str());
            }
            return;
        }
    }

    // V208 SAFE: additional exact native Gallery fields.
    // Exact caller RVA plus exact field name; all arrive through the
    // already-installed shared renderer 0x1404570E0.
    if (path && text && *text) {
        std::wstring* last=nullptr;
        const wchar_t* label=nullptr;

        if (callerRva==RVA_GALLERY_COMPLETE_RETURN &&
            strcmp(path,"$complete")==0) {
            last=&gLastGalleryComplete; label=T7_TEXT(L"Gallery, completion",L"Galeria, ukończenie");
        } else if (callerRva==RVA_GALLERY_ITEM_TOTAL_NUM_RETURN &&
                   strcmp(path,"$item_total_num")==0) {
            last=&gLastGalleryItemTotalNum; label=T7_TEXT(L"Gallery, item count",L"Galeria, liczba elementów");
        } else if (callerRva==RVA_GALLERY_MONEY_NUM_RETURN &&
                   strcmp(path,"$money_num")==0) {
            last=&gLastGalleryMoneyNum; label=T7_TEXT(L"Gallery, Fight Money",L"Galeria, pieniądze");
        } else if (callerRva==RVA_GALLERY_AR_TEXT_RETURN &&
                   strcmp(path,"$ar_text")==0) {
            last=&gLastGalleryArText; label=T7_TEXT(L"Gallery, AR",L"Galeria, AR");
        } else if (callerRva==RVA_GALLERY_AR_MONEY_RETURN &&
                   strcmp(path,"$ar_money")==0) {
            last=&gLastGalleryArMoney; label=T7_TEXT(L"Gallery, AR Fight Money",L"Galeria, AR, pieniądze");
        } else if (callerRva==RVA_GALLERY_PACK_PRICE_RETURN &&
                   strcmp(path,"$pack_price")==0) {
            last=&gLastGalleryPackPrice; label=T7_TEXT(L"Gallery, bundle price",L"Galeria, cena pakietu");
        }

        if (last) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            if (!value.empty() && value!=*last) {
                *last=value;
                T7Speech::Say(value.c_str());
            }
            return;
        }
    }

    // Gallery overview. Exact field identity + exact native return.
    const char* galleryModePath=
        reinterpret_cast<const char*>(base+RVA_GALLERY_MODE_NAME_PATH);
    const char* galleryMoneyTitlePath=
        reinterpret_cast<const char*>(base+RVA_GALLERY_MONEY_TITLE_PATH);
    const char* galleryMoviePath=
        reinterpret_cast<const char*>(base+RVA_GALLERY_MOVIE_PATH);
    const char* galleryIllustPath=
        reinterpret_cast<const char*>(base+RVA_GALLERY_ILLUST_PATH);
    const char* galleryItemTotalPath=
        reinterpret_cast<const char*>(base+RVA_GALLERY_ITEM_TOTAL_PATH);

    if (callerRva==RVA_GALLERY_MODE_NAME_RETURN &&
        path==galleryModePath && text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastGalleryMode) {
            gLastGalleryMode=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    if (callerRva==RVA_GALLERY_MONEY_TITLE_RETURN &&
        path==galleryMoneyTitlePath && text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastGalleryMoneyTitle) {
            gLastGalleryMoneyTitle=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    if (callerRva==RVA_GALLERY_MOVIE_RETURN &&
        path==galleryMoviePath && text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastGalleryMovie) {
            gLastGalleryMovie=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    if (callerRva==RVA_GALLERY_ILLUST_RETURN &&
        path==galleryIllustPath && text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastGalleryIllust) {
            gLastGalleryIllust=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    if (callerRva==RVA_GALLERY_ITEM_TOTAL_RETURN &&
        path==galleryItemTotalPath && text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastGalleryItemTotal) {
            gLastGalleryItemTotal=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V115 SAFE: Ranked Match Challenger constructor text.
    // Exact native order:
    //   $Title    <- rnkm_msg_048 OR rnkm_msg_060 (native branch)
    //   $Message1 <- rnkm_msg_061
    //   $Button1  <- rnkm_msg_115
    //   $Button2  <- rnkm_msg_117
    // All four calls go through the already-installed shared renderer.
    auto resolveRankedNativeKey=[](const char* key)->std::wstring {
        if (!key || !*key)
            return {};
        std::wstring value=T7Loc::Resolve(key);
        if (value.empty())
            value=T7Loc::ToWide(key);
        return value;
    };

    if (callerRva==RVA_RANKED_CHALLENGER_TITLE_RETURN &&
        path && strcmp(path,"$Title")==0) {
        gRankedChallengerTitle=resolveRankedNativeKey(text);
        return;
    }

    if (callerRva==RVA_RANKED_CHALLENGER_MESSAGE1_RETURN &&
        path && strcmp(path,"$Message1")==0) {
        gRankedChallengerMessage1=resolveRankedNativeKey(text);
        return;
    }

    if (callerRva==RVA_RANKED_CHALLENGER_BUTTON1_RETURN &&
        path && strcmp(path,"$Button1")==0) {
        gRankedChallengerButton1=resolveRankedNativeKey(text);
        return;
    }

    if (callerRva==RVA_RANKED_CHALLENGER_BUTTON2_RETURN &&
        path && strcmp(path,"$Button2")==0) {
        gRankedChallengerButton2=resolveRankedNativeKey(text);

        std::wstring speech;
        auto appendPart=[&speech](const std::wstring& part) {
            if (part.empty())
                return;
            if (!speech.empty())
                speech+=L". ";
            
            speech+=part;
        };

        appendPart(gRankedChallengerTitle);
        appendPart(gRankedChallengerMessage1);
        appendPart(gRankedChallengerButton1);
        appendPart(gRankedChallengerButton2);

        if (!speech.empty() &&
            speech!=gLastRankedChallengerIntroSpeech) {
            gLastRankedChallengerIntroSpeech=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // V121 SAFE: Ultimate Tekken Bowl native result-detail labels.
    if (path && text && *text) {
        auto bowlNativeText=[&]() -> std::wstring {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty())
                value=T7Loc::ToWide(text);
            return value;
        };

        auto isEither=[&](const char* a,const char* b) -> bool {
            return strcmp(path,a)==0 || strcmp(path,b)==0;
        };

        if (callerRva==RVA_BOWL_RESULT_149_RETURN &&
            isEither("$l_name2","$r_name2")) {
            gBowlResult149=bowlNativeText();
            return;
        }

        if (callerRva==RVA_BOWL_RESULT_150A_RETURN &&
            isEither("$l_name1","$r_name1")) {
            gBowlResult150=bowlNativeText();
            return;
        }

        if (callerRva==RVA_BOWL_RESULT_151_RETURN &&
            isEither("$l_name0","$r_name0")) {
            gBowlResult151=bowlNativeText();

            std::wstring speech;
            auto add=[&](const wchar_t* label,const std::wstring& value) {
                if (value.empty()) return;
                if (!speech.empty()) speech+=L". ";
                 speech+=value;
            };
            add(T7_TEXT(L"Result, field 3",L"Wynik, pole 3"),gBowlResult149);
            add(T7_TEXT(L"Result, field 2",L"Wynik, pole 2"),gBowlResult150);
            add(T7_TEXT(L"Result, field 1",L"Wynik, pole 1"),gBowlResult151);

            if (!speech.empty() && speech!=gLastBowlResultSpeech) {
                gLastBowlResultSpeech=speech;
                T7Speech::Say(speech.c_str());
            }
            return;
        }

        if (callerRva==RVA_BOWL_RESULT_150B_RETURN &&
            isEither("$l_name1","$r_name1")) {
            gBowlResult150=bowlNativeText();
            return;
        }

        if (callerRva==RVA_BOWL_RESULT_152_RETURN &&
            (strcmp(path,"$l_name0")==0 || strcmp(path,"$r_name1")==0)) {
            gBowlResult152=bowlNativeText();

            std::wstring speech;
            if (!gBowlResult150.empty()) {
            speech=gBowlResult150;
        }
        if (!gBowlResult152.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=gBowlResult152;
        }

            if (!speech.empty() && speech!=gLastBowlResultSpeech) {
                gLastBowlResultSpeech=speech;
                T7Speech::Say(speech.c_str());
            }
            return;
        }
    }

    // V165 SAFE SCREEN BATCH: Player Match Online Player List headers.
    if (callerRva==RVA_ONLINE_PLAYERLIST_PM_HEADER_RETURN &&
        path && text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (strcmp(path,"$PanelName0")==0) {
            if (!value.empty()) gOnlinePlayerListPmHeader0=value;
            return;
        }
        if (strcmp(path,"$PanelName1")==0) {
            if (!value.empty()) gOnlinePlayerListPmHeader1=value;
            return;
        }
        if (strcmp(path,"$PanelName2")==0) {
            if (!value.empty()) gOnlinePlayerListPmHeader2=value;
            // V183: defer until native $Button, the final fixed field.
            return;
        }
    }

    // V181 SAFE LARGE BUILD: Tournament mode 259 fixed actions/help.
    if (callerRva==RVA_TOUR_MODE259_CREATE_BUTTON_RETURN &&
        path && strcmp(path,"$CreateButton")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        gTourMode259CreateButton=value;
        return;
    }

    if (callerRva==RVA_TOUR_MODE259_RULE_TEXT_RETURN &&
        path && strcmp(path,"$RuleText")==0 &&
        text && *text) {
        std::wstring rule=T7Loc::Resolve(text);
        if (rule.empty()) rule=T7Loc::ToWide(text);

        std::wstring speech;
        if (!gTournamentCreateTitle1.empty()) { speech=gTournamentCreateTitle1; }
        if (!gTournamentCreateTitle2.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=gTournamentCreateTitle2;
        }
        if (!gTourMode259CreateButton.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=gTourMode259CreateButton;
        }
        if (!rule.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=rule;
        }
        if (!speech.empty() && speech!=gLastTourMode259Summary) {
            gLastTourMode259Summary=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // V181 SAFE LARGE BUILD: Tournament mode 257 fixed option/action/help.
    if (callerRva==RVA_TOUR_MODE257_OPTION0_RETURN &&
        path && strcmp(path,"$CreateOptionName0")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        gTourMode257Option0=value;
        return;
    }

    if (callerRva==RVA_TOUR_MODE257_CREATE_BUTTON_RETURN &&
        path && strcmp(path,"$CreateButton")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        gTourMode257CreateButton=value;
        return;
    }

    if (callerRva==RVA_TOUR_MODE257_RULE_TEXT_RETURN &&
        path && strcmp(path,"$RuleText")==0 &&
        text && *text) {
        std::wstring rule=T7Loc::Resolve(text);
        if (rule.empty()) rule=T7Loc::ToWide(text);

        std::wstring speech;
        if (!gTournamentCreateTitle1.empty()) { speech=gTournamentCreateTitle1; }
        if (!gTournamentCreateTitle2.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=gTournamentCreateTitle2;
        }
        if (!gTourMode257Option0.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=gTourMode257Option0;
        }
        if (!gTourMode257CreateButton.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=gTourMode257CreateButton;
        }
        if (!rule.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=rule;
        }
        if (!speech.empty() && speech!=gLastTourMode257Summary) {
            gLastTourMode257Summary=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // V180 SAFE LARGE BUILD: Player Match Session List native title pair.
    if (callerRva==RVA_PM_SESSION_TITLE1_RETURN &&
        path && strcmp(path,"$Title1")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        gPmSessionTitle1=value;
        return;
    }

    if (callerRva==RVA_PM_SESSION_TITLE2_RETURN &&
        path && strcmp(path,"$Title2")==0 &&
        text && *text) {
        gPmSessionTitle2=T7Loc::Resolve(text);
        if (gPmSessionTitle2.empty()) gPmSessionTitle2=T7Loc::ToWide(text);
        return;
    }

    // V180 SAFE LARGE BUILD: Player Match room screen native title pair.
    if (callerRva==RVA_PM_ROOM_TITLE1_RETURN &&
        path && strcmp(path,"$Title1")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        gPmRoomScreenTitle1=value;
        return;
    }

    if (callerRva==RVA_PM_ROOM_TITLE2_RETURN &&
        path && strcmp(path,"$Title2")==0 &&
        text && *text) {
        std::wstring title2=T7Loc::Resolve(text);
        if (title2.empty()) title2=T7Loc::ToWide(text);

        std::wstring speech;
        if (!gPmRoomScreenTitle1.empty()) {
            speech=gPmRoomScreenTitle1;
        }
        if (!title2.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=title2;
        }
        if (!speech.empty() && speech!=gLastPmRoomScreenTitleSpeech) {
            gLastPmRoomScreenTitleSpeech=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // V180 SAFE LARGE BUILD: Tournament create/mode title pair.
    if (callerRva==RVA_TOUR_CREATE_TITLE1_RETURN &&
        path && strcmp(path,"$Title1")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        gTournamentCreateTitle1=value;
        return;
    }

    if ((callerRva==RVA_TOUR_CREATE_TITLE2_MODE259_RETURN ||
         callerRva==RVA_TOUR_CREATE_TITLE2_MODE258_RETURN ||
         callerRva==RVA_TOUR_CREATE_TITLE2_MODE257_RETURN) &&
        path && strcmp(path,"$Title2")==0 &&
        text && *text) {
        gTournamentCreateTitle2=T7Loc::Resolve(text);
        if (gTournamentCreateTitle2.empty())
            gTournamentCreateTitle2=T7Loc::ToWide(text);

        // V182: modes 257/259 have later fixed fields handled by V181,
        // so defer speech and include the full native title in one summary.
        // Mode 258 keeps the V180 title announcement because its later
        // V92 summary lives in a separate legacy flow.
        if (callerRva!=RVA_TOUR_CREATE_TITLE2_MODE258_RETURN)
            return;

        std::wstring speech;
        if (!gTournamentCreateTitle1.empty()) speech=gTournamentCreateTitle1;
        if (!gTournamentCreateTitle2.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=gTournamentCreateTitle2;
        }
        if (!speech.empty() && speech!=gLastTournamentCreateTitleSpeech) {
            gLastTournamentCreateTitleSpeech=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // V177 SAFE LARGE BUILD: Tournament Session List fixed title/sort block.
    if (path && text && *text) {
        int slot=-1;
        const char* expectedPath=nullptr;

        if (callerRva==RVA_TOUR_SESSION_TITLE1_RETURN) {
            slot=0; expectedPath="$Title1";
        } else if (callerRva==RVA_TOUR_SESSION_TITLE2_RETURN) {
            slot=1; expectedPath="$Title2";
        } else if (callerRva==RVA_TOUR_SESSION_SORT_NAME_RETURN) {
            slot=2; expectedPath="$SortName";
        } else if (callerRva==RVA_TOUR_SESSION_SORT_VALUE_NAME_RETURN) {
            slot=3; expectedPath="$SortValueName";
        } else if (callerRva==RVA_TOUR_SESSION_SORT0_RETURN) {
            slot=4; expectedPath="$SortValue0";
        } else if (callerRva==RVA_TOUR_SESSION_SORT1_RETURN) {
            slot=5; expectedPath="$SortValue1";
        } else if (callerRva==RVA_TOUR_SESSION_SORT2_RETURN) {
            slot=6; expectedPath="$SortValue2";
        } else if (callerRva==RVA_TOUR_SESSION_SORT3_RETURN) {
            slot=7; expectedPath="$SortValue3";
        } else if (callerRva==RVA_TOUR_SESSION_SORT4_RETURN) {
            slot=8; expectedPath="$SortValue4";
        }

        if (slot>=0 && expectedPath && strcmp(path,expectedPath)==0) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            gTournamentSessionFixed[slot]=value;

            if (slot==8) {
                static const wchar_t* kLabels[9]={
                    T7_TEXT(L"Screen",L"Ekran"),T7_TEXT(L"Mode",L"Tryb"),T7_TEXT(L"Sort",L"Sortowanie"),T7_TEXT(L"Value name",L"Nazwa wartości"),
                    T7_TEXT(L"Sort value 1",L"Wartość sortowania 1"),T7_TEXT(L"Sort value 2",L"Wartość sortowania 2"),
                    T7_TEXT(L"Sort value 3",L"Wartość sortowania 3"),T7_TEXT(L"Sort value 4",L"Wartość sortowania 4"),
                    T7_TEXT(L"Sort value 5",L"Wartość sortowania 5")
                };
                std::wstring speech;
                for (int i=0;i<9;++i) {
                    if (gTournamentSessionFixed[i].empty()) continue;
                    if (!speech.empty()) speech+=L". ";
                    speech+=gTournamentSessionFixed[i];
                }
                if (!speech.empty() &&
                    speech!=gLastTournamentSessionFixedSpeech) {
                    gLastTournamentSessionFixedSpeech=speech;
                    T7Speech::Say(speech.c_str());
                }
            }
            return;
        }
    }

    // V177 SAFE LARGE BUILD: Player Match Session List fixed sort block.
    if (path && text && *text) {
        int slot=-1;
        const char* expectedPath=nullptr;

        if (callerRva==RVA_PM_SESSION_SORT_NAME_RETURN) {
            slot=0; expectedPath="$SortName";
        } else if (callerRva==RVA_PM_SESSION_SORT_VALUE_NAME_RETURN) {
            slot=1; expectedPath="$SortValueName";
        } else if (callerRva==RVA_PM_SESSION_SORT0_RETURN) {
            slot=2; expectedPath="$SortValue0";
        } else if (callerRva==RVA_PM_SESSION_SORT1_RETURN) {
            slot=3; expectedPath="$SortValue1";
        } else if (callerRva==RVA_PM_SESSION_SORT2_RETURN) {
            slot=4; expectedPath="$SortValue2";
        } else if (callerRva==RVA_PM_SESSION_SORT3_RETURN) {
            slot=5; expectedPath="$SortValue3";
        } else if (callerRva==RVA_PM_SESSION_SORT4_RETURN) {
            slot=6; expectedPath="$SortValue4";
        } else if (callerRva==RVA_PM_SESSION_SORT5_RETURN) {
            slot=7; expectedPath="$SortValue5";
        }

        if (slot>=0 && expectedPath && strcmp(path,expectedPath)==0) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            gPlayerMatchSessionSort[slot]=value;

            if (slot==7) {
                std::wstring speech;
                auto add=[&](const wchar_t* label,const std::wstring& v) {
                    if (v.empty()) return;
                    if (!speech.empty()) speech+=L". ";
                     speech+=v;
                };
                add(T7_TEXT(L"Screen",L"Ekran"),gPmSessionTitle1);
                add(T7_TEXT(L"Mode",L"Tryb"),gPmSessionTitle2);
                static const wchar_t* kSortLabels[8]={
                    T7_TEXT(L"Sort",L"Sortowanie"),T7_TEXT(L"Value name",L"Nazwa wartości"),
                    T7_TEXT(L"Sort value 1",L"Wartość sortowania 1"),T7_TEXT(L"Sort value 2",L"Wartość sortowania 2"),
                    T7_TEXT(L"Sort value 3",L"Wartość sortowania 3"),T7_TEXT(L"Sort value 4",L"Wartość sortowania 4"),
                    T7_TEXT(L"Sort value 5",L"Wartość sortowania 5"),T7_TEXT(L"Sort value 6",L"Wartość sortowania 6")
                };
                for (int i=0;i<8;++i) add(kSortLabels[i],gPlayerMatchSessionSort[i]);
                if (!speech.empty() &&
                    speech!=gLastPlayerMatchSessionSortSpeech) {
                    gLastPlayerMatchSessionSortSpeech=speech;
                    gLastPmSessionTitleSpeech=speech;
                    T7Speech::Say(speech.c_str());
                }
            }
            return;
        }
    }

    // V164 SAFE SCREEN BATCH: SW_UI_LeaderBoard top control labels.
    // Cache the first two and speak all three together when the third arrives,
    // reducing NVDA self-interruption during screen construction.
    if (callerRva==RVA_LEADERBOARD_MYTOP_BTN_RETURN &&
        path && strcmp(path,"$myRankOrTopBTN")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty()) gLeaderboardMyTopBtn=value;
        return;
    }
    if (callerRva==RVA_LEADERBOARD_CHARA_BTN_RETURN &&
        path && strcmp(path,"$charaNameBTN")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty()) gLeaderboardCharaBtn=value;
        return;
    }
    if (callerRva==RVA_LEADERBOARD_ALLFRIEND_BTN_RETURN &&
        path && strcmp(path,"$allOrFriendBTN")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty()) gLeaderboardAllFriendBtn=value;

        std::wstring speech;
        if (!gLeaderboardMyTopBtn.empty()) speech=gLeaderboardMyTopBtn;
        if (!gLeaderboardCharaBtn.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=gLeaderboardCharaBtn;
        }
        if (!gLeaderboardAllFriendBtn.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=gLeaderboardAllFriendBtn;
        }
        if (!speech.empty() && speech!=gLastLeaderboardControlSpeech) {
            gLastLeaderboardControlSpeech=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // V164: native score type, including both renderer and setter branches.
    if ((callerRva==RVA_LEADERBOARD_SCORETYPE_RENDER_RETURN ||
         callerRva==RVA_LEADERBOARD_SCORETYPE_SET_RETURN) &&
        path && strcmp(path,"$scoreType")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastLeaderboardScoreType) {
            gLastLeaderboardScoreType=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V164: native leaderboard area/region name.
    if (callerRva==RVA_LEADERBOARD_AREANAME_RETURN &&
        path && strcmp(path,"$areaName")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastLeaderboardAreaName) {
            gLastLeaderboardAreaName=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V164: live My Rank / Top filter value.
    if (callerRva==RVA_LEADERBOARD_MYTOP_VALUE_RETURN &&
        path && strcmp(path,"$myRankOrTop")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastLeaderboardMyTopValue) {
            gLastLeaderboardMyTopValue=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V164: live All / Friends filter value.
    if (callerRva==RVA_LEADERBOARD_ALLFRIEND_VALUE_RETURN &&
        path && strcmp(path,"$allOrFriend")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastLeaderboardAllFriendValue) {
            gLastLeaderboardAllFriendValue=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V175 SAFE: normal Leaderboard character name resolved by Tekken.
    if (callerRva==RVA_LEADERBOARD_CHARA_NORMAL_RETURN &&
        path && strcmp(path,"$charaName")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastLeaderboardCharaName) {
            gLastLeaderboardCharaName=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V164: one proven native character-name branch (special/all-character state).
    if (callerRva==RVA_LEADERBOARD_CHARA_SPECIAL_RETURN &&
        path && strcmp(path,"$charaName")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastLeaderboardCharaName) {
            gLastLeaderboardCharaName=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V172 SAFE: SW_UI_Option_Windows native practice/network diagnostics.
    if (callerRva==RVA_OPTION_WINDOWS_PRACTICE_TIMER_RETURN &&
        path && strcmp(path,"$PracticeTimer")==0 &&
        text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastOptionWindowsPracticeTimer) {
            gLastOptionWindowsPracticeTimer=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    if (callerRva==RVA_OPTION_WINDOWS_RTT_RETURN &&
        path && strcmp(path,"$RTT_L")==0 &&
        text && *text) {
        gOptionWindowsRtt=T7Loc::ToWide(text);
        return;
    }

    if (callerRva==RVA_OPTION_WINDOWS_DELAY_RETURN &&
        path && strcmp(path,"$Delay_L")==0 &&
        text && *text) {
        gOptionWindowsDelay=T7Loc::ToWide(text);
        return;
    }

    if (callerRva==RVA_OPTION_WINDOWS_ROLLBACK_RETURN &&
        path && strcmp(path,"$Rollbk_L")==0 &&
        text && *text) {
        gOptionWindowsRollback=T7Loc::ToWide(text);

        std::wstring speech;
        auto append=[&](const wchar_t* label,const std::wstring& value) {
            if (value.empty()) return;
            if (!speech.empty()) speech+=L". ";
            
            speech+=value;
        };
        append(L"Option Windows, RTT",gOptionWindowsRtt);
        append(T7_TEXT(L"Delay",L"Opóźnienie"),gOptionWindowsDelay);
        append(L"Rollback",gOptionWindowsRollback);

        if (!speech.empty() && speech!=gLastOptionWindowsNetworkSpeech) {
            gLastOptionWindowsNetworkSpeech=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // V163 SAFE BATCH: native battle-mode label selected by Tekken.
    if (callerRva==RVA_OPTION_WINDOWS_BATTLE_MODE_RETURN &&
        path && strcmp(path,"$BattleModeText")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastOptionWindowsBattleMode) {
            gLastOptionWindowsBattleMode=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V163 SAFE BATCH: native stage-count text.
    // The game formats the value with localization key btl_stg_count before
    // writing it into $StageCount.
    if (callerRva==RVA_OPTION_WINDOWS_STAGE_COUNT_RETURN &&
        path && strcmp(path,"$StageCount")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastOptionWindowsStageCount) {
            gLastOptionWindowsStageCount=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V163 SAFE BATCH: native battle timer display text.
    if (callerRva==RVA_OPTION_WINDOWS_BATTLE_TIMER_RETURN &&
        path && strcmp(path,"$BattleTimer")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastOptionWindowsBattleTimer) {
            gLastOptionWindowsBattleTimer=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V162 SAFE BATCH: SW_UI_PictureStory native chapter title.
    // The empty-title setter branch is consumed without speech so stale text
    // is not announced when Tekken intentionally clears the field.
    if (callerRva==RVA_PICTURESTORY_CHAPTER_RENDER_RETURN &&
        path && strcmp(path,"$chapter_title")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastPictureStoryChapter) {
            gLastPictureStoryChapter=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }
    if (callerRva==RVA_PICTURESTORY_CHAPTER_EMPTY_RETURN &&
        path && strcmp(path,"$chapter_title")==0) {
        gLastPictureStoryChapter.clear();
        return;
    }

    // V162 SAFE BATCH: SW_UI_PictureStory story/body text.
    // Initial clear is ignored; live game-provided body text is spoken only
    // when non-empty and changed.
    if (callerRva==RVA_PICTURESTORY_STORY_INIT_RETURN &&
        path && strcmp(path,"$story")==0) {
        if (!text || !*text) {
            gLastPictureStoryText.clear();
            return;
        }
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastPictureStoryText) {
            gLastPictureStoryText=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }
    if (callerRva==RVA_PICTURESTORY_STORY_LIVE_RETURN &&
        path && strcmp(path,"$story")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastPictureStoryText) {
            gLastPictureStoryText=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V161 SAFE BATCH: native SW_UI_Title one-shot message.
    if (callerRva==RVA_TITLE_MESSAGE_RETURN &&
        path && strcmp(path,"$MessageText")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastTitleMessage) {
            gLastTitleMessage=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V161 SAFE BATCH: native Story Mode Option contextual help.
    if (callerRva==RVA_STORY_OPTION_HELP_RETURN &&
        path && strcmp(path,"$help")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastStoryOptionHelp) {
            gLastStoryOptionHelp=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V161 SAFE BATCH: Ranked Online Player List column headers.
    // Cache the first header and speak both together when the second arrives,
    // avoiding two rapid NVDA interruptions.
    if ((callerRva==RVA_ONLINE_PLAYERLIST_HEADER0_A_RETURN ||
         callerRva==RVA_ONLINE_PLAYERLIST_HEADER0_B_RETURN) &&
        path && strcmp(path,"$PanelName0")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty()) gOnlinePlayerListHeader0=value;
        return;
    }
    if ((callerRva==RVA_ONLINE_PLAYERLIST_HEADER1_A_RETURN ||
         callerRva==RVA_ONLINE_PLAYERLIST_HEADER1_B_RETURN) &&
        path && strcmp(path,"$PanelName1")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty()) gOnlinePlayerListHeader1=value;
        // V183: defer until native $Button, the final fixed field.
        return;
    }

    // V183 SAFE LARGE BUILD: SW_UI_Online_PlayerList complete fixed block.
    // In all three native branches $Button is rendered after Title1, Title2
    // and the fixed PanelName headers, so it is the safe aggregation point.
    if ((callerRva==RVA_ONLINE_PLAYERLIST_BUTTON_RANKED_A_RETURN ||
         callerRva==RVA_ONLINE_PLAYERLIST_BUTTON_RANKED_B_RETURN ||
         callerRva==RVA_ONLINE_PLAYERLIST_BUTTON_PLAYERMATCH_RETURN) &&
        path && strcmp(path,"$Button")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        gLastOnlinePlayerListButton=value;

        std::wstring speech;
        auto append=[&](const std::wstring& s) {
            if (s.empty()) return;
            if (!speech.empty()) speech+=L". ";
            speech+=s;
        };

        auto appendLabeled=[&](const wchar_t* label,const std::wstring& v) {
            if (v.empty()) return;
            append(v);
        };
        appendLabeled(T7_TEXT(L"Screen",L"Ekran"),gOnlinePlayerListTitle1);
        appendLabeled(T7_TEXT(L"Mode",L"Tryb"),gLastOnlinePlayerListTitle2);

        if (callerRva==RVA_ONLINE_PLAYERLIST_BUTTON_PLAYERMATCH_RETURN) {
            appendLabeled(T7_TEXT(L"Column 1",L"Kolumna 1"),gOnlinePlayerListPmHeader0);
            appendLabeled(T7_TEXT(L"Column 2",L"Kolumna 2"),gOnlinePlayerListPmHeader1);
            appendLabeled(T7_TEXT(L"Column 3",L"Kolumna 3"),gOnlinePlayerListPmHeader2);
        } else {
            appendLabeled(T7_TEXT(L"Column 1",L"Kolumna 1"),gOnlinePlayerListHeader0);
            appendLabeled(T7_TEXT(L"Column 2",L"Kolumna 2"),gOnlinePlayerListHeader1);
        }

        appendLabeled(T7_TEXT(L"Action",L"Akcja"),value);

        if (!speech.empty() && speech!=gLastOnlinePlayerListScreenSpeech) {
            gLastOnlinePlayerListScreenSpeech=speech;
            // Keep legacy caches synchronized so older duplicate guards
            // cannot immediately repeat subsets of the same screen.
            gLastOnlinePlayerListCombinedTitleSpeech=speech;
            gLastOnlinePlayerListHeaderSpeech=speech;
            gLastOnlinePlayerListPmHeaderSpeech=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // V178 SAFE: native primary + secondary Online Player List titles.
    if ((callerRva==RVA_ONLINE_PLAYERLIST_TITLE1_RANKED_A_RETURN ||
         callerRva==RVA_ONLINE_PLAYERLIST_TITLE1_RANKED_B_RETURN ||
         callerRva==RVA_ONLINE_PLAYERLIST_TITLE1_PLAYERMATCH_RETURN) &&
        path && strcmp(path,"$Title1")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        gOnlinePlayerListTitle1=value;

        // V183: new native screen population begins here.
        gLastOnlinePlayerListTitle2.clear();
        gOnlinePlayerListHeader0.clear();
        gOnlinePlayerListHeader1.clear();
        gOnlinePlayerListPmHeader0.clear();
        gOnlinePlayerListPmHeader1.clear();
        gOnlinePlayerListPmHeader2.clear();
        gLastOnlinePlayerListButton.clear();
        gLastOnlinePlayerListScreenSpeech.clear();
        return;
    }

    if ((callerRva==RVA_ONLINE_PLAYERLIST_TITLE2_RANKED_A_RETURN ||
         callerRva==RVA_ONLINE_PLAYERLIST_TITLE2_RANKED_B_RETURN ||
         callerRva==RVA_ONLINE_PLAYERLIST_TITLE2_PLAYERMATCH_RETURN) &&
        path && strcmp(path,"$Title2")==0 &&
        text && *text) {
        std::wstring title2=T7Loc::Resolve(text);
        if (title2.empty()) title2=T7Loc::ToWide(text);
        gLastOnlinePlayerListTitle2=title2;
        // V183: defer until native $Button after fixed headers.
        return;
    }

    // V156 SAFE: SW_UI_Option_Windows native title.
    if (callerRva==RVA_OPTION_WINDOWS_TITLE_RETURN &&
        path && strcmp(path,"$t1")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastOptionWindowsTitle) {
            gLastOptionWindowsTitle=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V152 SAFE: JukeBox current Tekken-series/category name.
    if (callerRva==RVA_JUKEBOX_TEKKEN_NAME_RETURN &&
        path && strcmp(path,"$tekken_name")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastJukeBoxTekkenName) {
            gLastJukeBoxTekkenName=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V151 SAFE: JukeBox native playlist status.
    if (path && text && *text &&
        ((callerRva==RVA_JUKEBOX_STATUS_A_RETURN ||
          callerRva==RVA_JUKEBOX_STATUS_B_RETURN) &&
         strcmp(path,"$status_playlist")==0)) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastJukeBoxStatus) {
            gLastJukeBoxStatus=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V178 SAFE: Profile sort titles rendered by Tekken.
    if (callerRva==RVA_PROFILE_SORT_TITLE_RETURN &&
        path && text && *text &&
        (strcmp(path,"$sort_option_off_title")==0 ||
         strcmp(path,"$sort_option_on_title")==0)) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);

        if (strcmp(path,"$sort_option_off_title")==0) {
            gProfileSortOffTitle=value;
            return;
        }

        gProfileSortOnTitle=value;
        std::wstring speech;
        if (!gProfileSortOffTitle.empty()) { speech=gProfileSortOffTitle; }
        if (!gProfileSortOnTitle.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=gProfileSortOnTitle;
        }
        if (!speech.empty() && speech!=gLastProfileSortSpeech) {
            gLastProfileSortSpeech=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // V178 SAFE: Profile / Playing Stats `$Total` label.
    if (callerRva==RVA_PROFILE_STATS_TOTAL_RETURN &&
        path && strcmp(path,"$Total")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastProfileStatsTotal) {
            gLastProfileStatsTotal=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

        // V171 SAFE LARGE PROFILE/PLAYING-STATS SCREEN BATCH.
    // Map exact native caller + exact native field to one of 18 heading slots.
    int profileStatsTitleSlot=-1;
    if (callerRva==RVA_PROFILE_STATS_PAGE_TITLE1_RETURN &&
        path && strcmp(path,"$PageTitle1")==0) profileStatsTitleSlot=0;
    else if (callerRva==RVA_PROFILE_STATS_PAGE_TITLE2_RETURN &&
             path && strcmp(path,"$PageTitle2")==0) profileStatsTitleSlot=1;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE1_RETURN &&
             path && strcmp(path,"$PanelTitle1")==0) profileStatsTitleSlot=2;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE2_RETURN &&
             path && strcmp(path,"$PanelTitle2")==0) profileStatsTitleSlot=3;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE3_RETURN &&
             path && strcmp(path,"$PanelTitle3")==0) profileStatsTitleSlot=4;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE4_RETURN &&
             path && strcmp(path,"$PanelTitle4")==0) profileStatsTitleSlot=5;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE5_RETURN &&
             path && strcmp(path,"$PanelTitle5")==0) profileStatsTitleSlot=6;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE6_RETURN &&
             path && strcmp(path,"$PanelTitle6")==0) profileStatsTitleSlot=7;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE7_RETURN &&
             path && strcmp(path,"$PanelTitle7")==0) profileStatsTitleSlot=8;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE8_RETURN &&
             path && strcmp(path,"$PanelTitle8")==0) profileStatsTitleSlot=9;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE9_RETURN &&
             path && strcmp(path,"$PanelTitle9")==0) profileStatsTitleSlot=10;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE10_RETURN &&
             path && strcmp(path,"$PanelTitle10")==0) profileStatsTitleSlot=11;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE11_RETURN &&
             path && strcmp(path,"$PanelTitle11")==0) profileStatsTitleSlot=12;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE12_RETURN &&
             path && strcmp(path,"$PanelTitle12")==0) profileStatsTitleSlot=13;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE13_RETURN &&
             path && strcmp(path,"$PanelTitle13")==0) profileStatsTitleSlot=14;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE14_RETURN &&
             path && strcmp(path,"$PanelTitle14")==0) profileStatsTitleSlot=15;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE15_RETURN &&
             path && strcmp(path,"$PanelTitle15")==0) profileStatsTitleSlot=16;
    else if (callerRva==RVA_PROFILE_STATS_PANEL_TITLE16_RETURN &&
             path && strcmp(path,"$PanelTitle16")==0) profileStatsTitleSlot=17;

    if (profileStatsTitleSlot>=0 && text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty()) gProfileStatsTitles[profileStatsTitleSlot]=value;

        // The native renderer writes the headings in deterministic order.
        // Announce one combined block only after the last PanelTitle arrives
        // so NVDA does not interrupt 18 consecutive heading announcements.
        if (profileStatsTitleSlot==17) {
            std::wstring speech;
            for (int i=0;i<18;++i) {
                if (gProfileStatsTitles[i].empty()) continue;
                if (!speech.empty()) speech+=L". ";
                speech+=gProfileStatsTitles[i];
            }
            if (!speech.empty() && speech!=gLastProfileStatsHeadingSpeech) {
                gLastProfileStatsHeadingSpeech=speech;
                T7Speech::Say(speech.c_str());
            }
        }
        return;
    }

    // V170 SAFE VERY LARGE PROFILE BATCH: per-mode native statistics.
    auto speakProfileDetail=[&](std::wstring& last,const wchar_t* section,
                                const wchar_t* la,const std::wstring& a,
                                const wchar_t* lb,const std::wstring& b,
                                const wchar_t* lc,const std::wstring& c,
                                const wchar_t* ld=L"",const std::wstring& d=std::wstring()) {
        std::wstring speech;
        auto append=[&](const wchar_t* label,const std::wstring& value) {
            if (value.empty()) return;
            if (!speech.empty()) speech+=L". ";
             speech+=value;
        };
        append(la,a); append(lb,b); append(lc,c); append(ld,d);
        if (!speech.empty() && speech!=last) {
            last=speech;
            T7Speech::Say(speech.c_str());
        }
    };

    if (callerRva==RVA_PROFILE_CHARA_ARCADE_WIN_COUNT_RETURN &&
        path && strcmp(path,"$chara_arcade_win_count")==0 && text && *text) {
        gProfileDetailArcade1=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_CHARA_ARCADE_WIN_PER_RETURN &&
        path && strcmp(path,"$chara_arcade_win_per")==0 && text && *text) {
        gProfileDetailArcade2=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_ARCADE_USAGE_RATE_RETURN &&
        path && strcmp(path,"$arcade_battle_fighter_usage_rate")==0 && text && *text) {
        gProfileDetailArcade3=T7Loc::ToWide(text);
        speakProfileDetail(gLastProfileDetailArcadeSpeech,T7_TEXT(L"Arcade",L"Tryb Arcade"),
                           T7_TEXT(L"Wins",L"Wygrane"),gProfileDetailArcade1,T7_TEXT(L"Win rate",L"Procent wygranych"),gProfileDetailArcade2,
                           T7_TEXT(L"Character usage",L"Użycie postaci"),gProfileDetailArcade3);
        return;
    }

    if (callerRva==RVA_PROFILE_CHARA_TREASURE_WIN_COUNT_RETURN &&
        path && strcmp(path,"$chara_treasure_win_count")==0 && text && *text) {
        gProfileDetailTreasure1=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_CHARA_TREASURE_WIN_PER_RETURN &&
        path && strcmp(path,"$chara_treasure_win_per")==0 && text && *text) {
        gProfileDetailTreasure2=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_CHARA_TREASURE_USAGE_RATE_RETURN &&
        path && strcmp(path,"$chara_treasure_fighter_usage_rate")==0 && text && *text) {
        gProfileDetailTreasure3=T7Loc::ToWide(text);
        speakProfileDetail(gLastProfileDetailTreasureSpeech,T7_TEXT(L"Treasure Battle",L"Walka o skarby"),
                           T7_TEXT(L"Wins",L"Wygrane"),gProfileDetailTreasure1,T7_TEXT(L"Win rate",L"Procent wygranych"),gProfileDetailTreasure2,
                           T7_TEXT(L"Character usage",L"Użycie postaci"),gProfileDetailTreasure3);
        return;
    }

    if (callerRva==RVA_PROFILE_RANKED_WIN_COUNT_DETAIL_RETURN &&
        path && strcmp(path,"$ranked_match_win_count")==0 && text && *text) {
        gProfileDetailRanked1=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_RANKED_WIN_PERCENT_DETAIL_RETURN &&
        path && strcmp(path,"$ranked_match_win_percentage")==0 && text && *text) {
        gProfileDetailRanked2=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_RANKED_MAX_CONSEC_RETURN &&
        path && strcmp(path,"$ranked_match_maxConsecWins")==0 && text && *text) {
        gProfileDetailRanked3=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_RANKED_USAGE_RATE_RETURN &&
        path && strcmp(path,"$ranked_match_fighter_usage_rate")==0 && text && *text) {
        gProfileDetailRanked4=T7Loc::ToWide(text);
        speakProfileDetail(gLastProfileDetailRankedSpeech,T7_TEXT(L"Ranked Match",L"Walka rankingowa"),
                           T7_TEXT(L"Wins",L"Wygrane"),gProfileDetailRanked1,T7_TEXT(L"Win rate",L"Procent wygranych"),gProfileDetailRanked2,
                           T7_TEXT(L"Best win streak",L"Maksymalna seria zwycięstw"),gProfileDetailRanked3,T7_TEXT(L"Character usage",L"Użycie postaci"),gProfileDetailRanked4);
        return;
    }

    if (callerRva==RVA_PROFILE_QUICK_WIN_COUNT_DETAIL_RETURN &&
        path && strcmp(path,"$quick_match_win_count")==0 && text && *text) {
        gProfileDetailQuick1=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_QUICK_WIN_PERCENT_DETAIL_RETURN &&
        path && strcmp(path,"$quick_match_win_percentage")==0 && text && *text) {
        gProfileDetailQuick2=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_QUICK_MAX_CONSEC_RETURN &&
        path && strcmp(path,"$quick_match_maxConsecWins")==0 && text && *text) {
        gProfileDetailQuick3=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_QUICK_USAGE_RATE_RETURN &&
        path && strcmp(path,"$quick_match_fighter_usage_rate")==0 && text && *text) {
        gProfileDetailQuick4=T7Loc::ToWide(text);
        speakProfileDetail(gLastProfileDetailQuickSpeech,T7_TEXT(L"Quick Match",L"Szybka walka"),
                           T7_TEXT(L"Wins",L"Wygrane"),gProfileDetailQuick1,T7_TEXT(L"Win rate",L"Procent wygranych"),gProfileDetailQuick2,
                           T7_TEXT(L"Best win streak",L"Maksymalna seria zwycięstw"),gProfileDetailQuick3,T7_TEXT(L"Character usage",L"Użycie postaci"),gProfileDetailQuick4);
        return;
    }

    if (callerRva==RVA_PROFILE_PLAYER_WIN_COUNT_DETAIL_RETURN &&
        path && strcmp(path,"$player_match_win_count")==0 && text && *text) {
        gProfileDetailPlayer1=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_PLAYER_WIN_PERCENT_DETAIL_RETURN &&
        path && strcmp(path,"$player_match_win_percentage")==0 && text && *text) {
        gProfileDetailPlayer2=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_PLAYER_MAX_CONSEC_RETURN &&
        path && strcmp(path,"$player_match_maxConsecWins")==0 && text && *text) {
        gProfileDetailPlayer3=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_PLAYER_USAGE_RATE_RETURN &&
        path && strcmp(path,"$player_match_fighter_usage_rate")==0 && text && *text) {
        gProfileDetailPlayer4=T7Loc::ToWide(text);
        speakProfileDetail(gLastProfileDetailPlayerSpeech,T7_TEXT(L"Player Match",L"Walka z graczami"),
                           T7_TEXT(L"Wins",L"Wygrane"),gProfileDetailPlayer1,T7_TEXT(L"Win rate",L"Procent wygranych"),gProfileDetailPlayer2,
                           T7_TEXT(L"Best win streak",L"Maksymalna seria zwycięstw"),gProfileDetailPlayer3,T7_TEXT(L"Character usage",L"Użycie postaci"),gProfileDetailPlayer4);
        return;
    }

    if (callerRva==RVA_PROFILE_TOURNAMENT_NUM_DETAIL_RETURN &&
        path && strcmp(path,"$online_tournament_num")==0 && text && *text) {
        gProfileDetailTournament1=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_TOURNAMENT_VICTORY_DETAIL_RETURN &&
        path && strcmp(path,"$online_tournament_victory")==0 && text && *text) {
        gProfileDetailTournament2=T7Loc::ToWide(text); return;
    }
    if (callerRva==RVA_PROFILE_TOURNAMENT_USAGE_RATE_RETURN &&
        path && strcmp(path,"$online_tournament_fighter_usage_rate")==0 && text && *text) {
        gProfileDetailTournament3=T7Loc::ToWide(text);
        speakProfileDetail(gLastProfileDetailTournamentSpeech,T7_TEXT(L"Online Tournament",L"Turniej sieciowy"),
                           T7_TEXT(L"Tournaments",L"Turnieje"),gProfileDetailTournament1,T7_TEXT(L"Wins",L"Wygrane"),gProfileDetailTournament2,
                           T7_TEXT(L"Character usage",L"Użycie postaci"),gProfileDetailTournament3);
        return;
    }

    // V169 SAFE LARGE PROFILE BATCH: additional native game-mode summaries.
    auto speakProfileGroup=[&](std::wstring& last,
                               const std::wstring& a,
                               const std::wstring& b=std::wstring(),
                               const std::wstring& c=std::wstring()) {
        std::wstring speech;
        auto append=[&](const std::wstring& s) {
            if (s.empty()) return;
            if (!speech.empty()) speech+=L". ";
            speech+=s;
        };
        append(a); append(b); append(c);
        if (!speech.empty() && speech!=last) {
            last=speech;
            T7Speech::Say(speech.c_str());
        }
    };

    // V195: accessibility labels for already-proven native Profile values.
    auto speakProfileLabeled=[&](std::wstring& last,
                                 const wchar_t* section,
                                 const wchar_t* la,const std::wstring& a,
                                 const wchar_t* lb=L"",const std::wstring& b=std::wstring(),
                                 const wchar_t* lc=L"",const std::wstring& c=std::wstring()) {
        std::wstring speech;
        auto append=[&](const wchar_t* label,const std::wstring& value) {
            if (value.empty()) return;
            if (!speech.empty()) speech+=L". ";
            
            speech+=value;
        };
        append(la,a); append(lb,b); append(lc,c);
        if (!speech.empty() && speech!=last) {
            last=speech;
            T7Speech::Say(speech.c_str());
        }
    };

    if (callerRva==RVA_PROFILE_ARCADE_WIN_COUNT_RETURN &&
        path && strcmp(path,"$arcade_win_count")==0 && text && *text) {
        gProfileArcadeWinCount=T7Loc::ToWide(text);
        speakProfileLabeled(gLastProfileArcadeSpeech,L"Player Information, Arcade",
                            T7_TEXT(L"Wins",L"Wygrane"),gProfileArcadeWinCount);
        return;
    }

    if (callerRva==RVA_PROFILE_TOURNAMENT_COUNT_RETURN &&
        path && strcmp(path,"$online_tournament_count")==0 && text && *text) {
        gProfileTournamentCount=T7Loc::ToWide(text);
        return;
    }
    if (callerRva==RVA_PROFILE_TOURNAMENT_VICTORY_RETURN &&
        path && strcmp(path,"$online_tournament_victory_count")==0 && text && *text) {
        gProfileTournamentVictory=T7Loc::ToWide(text);
        speakProfileLabeled(gLastProfileTournamentSpeech,T7_TEXT(L"Player Information, Online Tournament",L"Profil gracza, turnieje sieciowe"),
                            T7_TEXT(L"Tournaments",L"Turnieje"),gProfileTournamentCount,
                            T7_TEXT(L"Wins",L"Wygrane"),gProfileTournamentVictory);
        return;
    }

    if (callerRva==RVA_PROFILE_TREASURE_WIN_COUNT_RETURN &&
        path && strcmp(path,"$treasure_battle_win_cnt")==0 && text && *text) {
        gProfileTreasureWinCount=T7Loc::ToWide(text);
        return;
    }
    if (callerRva==RVA_PROFILE_TREASURE_WINS_COUNT_RETURN &&
        path && strcmp(path,"$treasure_battle_wins_cnt")==0 && text && *text) {
        gProfileTreasureWinsCount=T7Loc::ToWide(text);
        speakProfileLabeled(gLastProfileTreasureSpeech,L"Player Information, Treasure Battle",
                            T7_TEXT(L"Wins",L"Wygrane"),gProfileTreasureWinCount,
                            T7_TEXT(L"Win streak",L"Seria zwycięstw"),gProfileTreasureWinsCount);
        return;
    }

    if (callerRva==RVA_PROFILE_QUICK_WIN_COUNT_RETURN &&
        path && strcmp(path,"$quick_match_win_cnt")==0 && text && *text) {
        gProfileQuickWinCount=T7Loc::ToWide(text);
        return;
    }
    if (callerRva==RVA_PROFILE_QUICK_WIN_PERCENT_RETURN &&
        path && strcmp(path,"$quick_match_win_rercentage")==0 && text && *text) {
        gProfileQuickWinPercent=T7Loc::ToWide(text);
        return;
    }
    if (callerRva==RVA_PROFILE_QUICK_WINS_COUNT_RETURN &&
        path && strcmp(path,"$quick_match_wins_cnt")==0 && text && *text) {
        gProfileQuickWinsCount=T7Loc::ToWide(text);
        speakProfileLabeled(gLastProfileQuickSpeech,L"Player Information, Quick Match",
                            T7_TEXT(L"Wins",L"Wygrane"),gProfileQuickWinCount,
                            T7_TEXT(L"Win rate",L"Procent wygranych"),gProfileQuickWinPercent,
                            T7_TEXT(L"Win streak",L"Seria zwycięstw"),gProfileQuickWinsCount);
        return;
    }

    if (callerRva==RVA_PROFILE_PLAYER_WIN_COUNT_RETURN &&
        path && strcmp(path,"$player_match_win_cnt")==0 && text && *text) {
        gProfilePlayerWinCount=T7Loc::ToWide(text);
        return;
    }
    if (callerRva==RVA_PROFILE_PLAYER_WIN_PERCENT_RETURN &&
        path && strcmp(path,"$player_match_win_rercentage")==0 && text && *text) {
        gProfilePlayerWinPercent=T7Loc::ToWide(text);
        return;
    }
    if (callerRva==RVA_PROFILE_PLAYER_WINS_COUNT_RETURN &&
        path && strcmp(path,"$player_match_wins_cnt")==0 && text && *text) {
        gProfilePlayerWinsCount=T7Loc::ToWide(text);
        speakProfileLabeled(gLastProfilePlayerSpeech,L"Player Information, Player Match",
                            T7_TEXT(L"Wins",L"Wygrane"),gProfilePlayerWinCount,
                            T7_TEXT(L"Win rate",L"Procent wygranych"),gProfilePlayerWinPercent,
                            T7_TEXT(L"Win streak",L"Seria zwycięstw"),gProfilePlayerWinsCount);
        return;
    }

    // V168 SAFE SCREEN BATCH: Profile current/highest rank.
    // Both off/on visual variants contain the same native rank data. Dedupe
    // across all four callers and speak a pair once both values are available.
    if ((callerRva==RVA_PROFILE_RANK_OFF_RETURN ||
         callerRva==RVA_PROFILE_RANK_ON_RETURN) &&
        path &&
        (strcmp(path,"$rank_off")==0 || strcmp(path,"$rank_on")==0) &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty()) gProfileRankCurrent=value;
        return;
    }
    if ((callerRva==RVA_PROFILE_HIGHEST_RANK_OFF_RETURN ||
         callerRva==RVA_PROFILE_HIGHEST_RANK_ON_RETURN) &&
        path &&
        (strcmp(path,"$highest_rank_off")==0 || strcmp(path,"$highest_rank_on")==0) &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty()) gProfileRankHighest=value;

        if (!gProfileRankCurrent.empty() && !gProfileRankHighest.empty()) {
            std::wstring speech;
            speech+=gProfileRankCurrent;
            speech+=L". ";
            speech+=gProfileRankHighest;
            if (speech!=gLastProfileRankPairSpeech) {
                gLastProfileRankPairSpeech=speech;
                T7Speech::Say(speech.c_str());
            }
        }
        return;
    }

    // V167 SAFE SCREEN BATCH: SW_UI_Profile native ranked-match summary.
    if (callerRva==RVA_PROFILE_RANKED_WIN_COUNT_RETURN &&
        path && strcmp(path,"$ranked_match_win_cnt")==0 && text && *text) {
        gProfileRankedWinCount=T7Loc::ToWide(text);
        return;
    }
    if (callerRva==RVA_PROFILE_RANKED_WIN_PERCENT_RETURN &&
        path && strcmp(path,"$ranked_match_win_rercentage")==0 && text && *text) {
        gProfileRankedWinPercent=T7Loc::ToWide(text);
        return;
    }
    if (callerRva==RVA_PROFILE_RANKED_WINS_COUNT_RETURN &&
        path && strcmp(path,"$ranked_match_wins_cnt")==0 && text && *text) {
        gProfileRankedWinsCount=T7Loc::ToWide(text);
        std::wstring speech;
        auto append=[&](const wchar_t* label,const std::wstring& value) {
            if (value.empty()) return;
            if (!speech.empty()) speech+=L". ";
            speech+=value;
        };
        append(T7_TEXT(L"Wins",L"Wygrane"),gProfileRankedWinCount);
        append(T7_TEXT(L"Win rate",L"Procent wygranych"),gProfileRankedWinPercent);
        append(T7_TEXT(L"Win streak",L"Seria zwycięstw"),gProfileRankedWinsCount);
        if (!speech.empty() && speech!=gLastProfileRankedSummary) {
            gLastProfileRankedSummary=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

// V150 SAFE: SW_UI_Profile native play-time label.
    if (path && text && *text &&
        ((callerRva==RVA_PROFILE_TITLE1_RETURN && strcmp(path,"$title1")==0) ||
         (callerRva==RVA_PROFILE_TITLE2_RETURN && strcmp(path,"$title2")==0))) {
        std::wstring label=T7Loc::Resolve(text);
        if (label.empty()) label=T7Loc::ToWide(text);
        if (!label.empty())
            gProfilePlayTimeLabel=label;
        return;
    }

    // V149 SAFE: native one-shot Information Blink message.
    if (callerRva==RVA_INFORMATION_BLINK_MESSAGE_RETURN &&
        path && strcmp(path,"$Message")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastInformationBlinkSpeech) {
            gLastInformationBlinkSpeech=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V148 SAFE: Player Information highest rank / character name.
    if (path && text && *text) {
        bool isRank=
            (callerRva==RVA_PLAYERINFO_HIGHEST_RANK_OFF_RETURN &&
             strcmp(path,"$pl_highest_rank_off")==0) ||
            (callerRva==RVA_PLAYERINFO_HIGHEST_RANK_ON_RETURN &&
             strcmp(path,"$pl_highest_rank_on")==0);

        bool isCharacter=
            (callerRva==RVA_PLAYERINFO_CHARA_NAME_OFF_RETURN &&
             strcmp(path,"$chara_name_off")==0) ||
            (callerRva==RVA_PLAYERINFO_CHARA_NAME_ON_RETURN &&
             strcmp(path,"$chara_name_on")==0);

        if (isRank || isCharacter) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);

            std::wstring& last=isRank ? gLastPlayerInfoRank : gLastPlayerInfoCharacter;
            if (!value.empty() && value!=last) {
                last=value;
                T7Speech::Say(value.c_str());
            }
            return;
        }
    }

    // V147 SAFE: Story Mode episode/chapter names.
    if (path && text && *text &&
        (callerRva==RVA_STORY_EP_CHAPTER_MAIN_RETURN ||
         callerRva==RVA_STORY_EP_CHAPTER_CHAR_RETURN)) {
        bool nativePath=false;
        if (callerRva==RVA_STORY_EP_CHAPTER_MAIN_RETURN &&
            std::strncmp(path,"$ep_chapter_",12)==0 &&
            std::strncmp(path,"$ep_chapter_ch_",15)!=0)
            nativePath=true;
        if (callerRva==RVA_STORY_EP_CHAPTER_CHAR_RETURN &&
            std::strncmp(path,"$ep_chapter_ch_",15)==0)
            nativePath=true;

        if (nativePath) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            if (!value.empty() && value!=gLastStoryEpisodeChapterSpeech) {
                gLastStoryEpisodeChapterSpeech=value;
                T7Speech::Say(value.c_str());
            }
            return;
        }
    }

    // V145 SAFE: SW_UI_InformationBar localized/native text.
    if (callerRva==RVA_INFOBAR_RENDER_RETURN &&
        path && text && *text &&
        (strcmp(path,"$InfoText0")==0 ||
         strcmp(path,"$InfoText1")==0 ||
         strcmp(path,"$InfoText2")==0)) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastInformationBarSpeech) {
            gLastInformationBarSpeech=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V144 SAFE: native Story Mode chapter/movie title.
    if (callerRva==RVA_STORY_CHAPTER_TITLE_RETURN &&
        path && strcmp(path,"$chapter_title")==0 &&
        text && *text) {
        std::wstring title=T7Loc::ToWide(text);
        if (!title.empty() && title!=gLastStoryChapterTitle) {
            gLastStoryChapterTitle=title;
            T7Speech::Say(title.c_str());
        }
        return;
    }

    // V176 SAFE HUGE BUILD: native Practice counter-attack name labels.
    if (path && text && *text &&
        strcmp(path,"$name_counter_attack_l")==0) {
        bool matched=false;
        for (uintptr_t r : RVA_PRACTICE_COUNTER_NAME_RENDER_RETURNS) {
            if (callerRva==r) { matched=true; break; }
        }
        if (matched) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            if (!value.empty()) {
                std::wstring speech;
                speech+=value;
                if (speech!=gLastPracticeCommandSpeech) {
                    gLastPracticeCommandSpeech=speech;
                    T7Speech::Say(speech.c_str());
                }
            }
            return;
        }
    }

    // V143 SAFE: native Playing Stats labels.
    if (path && text && *text) {
        if (callerRva==RVA_PLAYINGSTATS_CHARACTER_LABEL_RETURN &&
            strcmp(path,"$Character_WinRate")==0) {
            std::wstring v=T7Loc::Resolve(text);
            if (v.empty()) v=T7Loc::ToWide(text);
            gPlayingStatsCharacterLabel=v;
            return;
        }
        if (callerRva==RVA_PLAYINGSTATS_STAGE_LABEL_RETURN &&
            strcmp(path,"$Stage_WinRate")==0) {
            std::wstring v=T7Loc::Resolve(text);
            if (v.empty()) v=T7Loc::ToWide(text);
            gPlayingStatsStageLabel=v;
            return;
        }
        if (callerRva==RVA_PLAYINGSTATS_WORLD_LABEL_RETURN &&
            strcmp(path,"$World_WinRate")==0) {
            std::wstring v=T7Loc::Resolve(text);
            if (v.empty()) v=T7Loc::ToWide(text);
            gPlayingStatsWorldLabel=v;
            return;
        }
    }

    // V140 SAFE: native EULA dialog buttons.
    if (path && text && *text) {
        if ((callerRva==RVA_EULA_BUTTON1_RETURN ||
             callerRva==RVA_EULA_BUTTON1_ALT_RETURN) &&
            strcmp(path,"$b1")==0) {
            // First native button write starts a fresh EULA button block.
            // Reset dedupe so reopening the same EULA reads the controls again.
            gLastEulaButtonSpeech.clear();
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            gEulaButton1=value;
            return;
        }

        if (callerRva==RVA_EULA_BUTTON2_RETURN &&
            strcmp(path,"$b2")==0) {
            std::wstring button2=T7Loc::Resolve(text);
            if (button2.empty()) button2=T7Loc::ToWide(text);

            std::wstring speech;
            if (!gEulaButton1.empty()) { speech=gEulaButton1; }
            if (!button2.empty()) {
                if (!speech.empty()) speech+=L". ";
                speech+=button2;
            }

            if (!speech.empty() && speech!=gLastEulaButtonSpeech) {
                gLastEulaButtonSpeech=speech;
                T7Speech::Say(speech.c_str());
            }
            return;
        }
    }

    // V139 SAFE: native Practice Frame Data labels.
    // Dynamic paths are generated by the game as $p1_item_N / $p2_item_N.
    if (path && text && *text &&
        (callerRva==RVA_FRAME_ITEM1_RETURN ||
         callerRva==RVA_FRAME_ITEM2_RETURN ||
         callerRva==RVA_FRAME_ITEM3_RETURN ||
         callerRva==RVA_FRAME_ITEM4_RETURN)) {
        int player=-1, item=-1;
        if (std::strlen(path)==10 &&
            path[0]=='$' && path[1]=='p' &&
            (path[2]=='1' || path[2]=='2') &&
            std::strncmp(path+3,"_item_",6)==0 &&
            path[9]>='1' && path[9]<='4') {
            player=path[2]-'1';
            item=path[9]-'1';
        }

        if (player>=0 && item>=0) {
            std::wstring label=T7Loc::Resolve(text);
            if (label.empty()) label=T7Loc::ToWide(text);
            gFrameLabels[player][item]=label;
            return;
        }
    }

    // V137 SAFE: Player Match Session Room password dialog.
    // Intentionally do not announce $Password itself.
    if (path && text && *text) {
        if (callerRva==RVA_PM_ROOM_PASSWORD_TEXT_RETURN &&
            strcmp(path,"$PasswordText")==0) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            gPmRoomPasswordPrompt=value;
            return;
        }

        if (callerRva==RVA_PM_ROOM_PASSWORD_BUTTON_RETURN &&
            strcmp(path,"$Password_Button")==0) {
            std::wstring button=T7Loc::Resolve(text);
            if (button.empty()) button=T7Loc::ToWide(text);

            std::wstring speech;
            if (!gPmRoomPasswordPrompt.empty()) { speech=gPmRoomPasswordPrompt; }
            if (!button.empty()) {
                if (!speech.empty()) speech+=L". ";
                speech+=button;
            }

            if (!speech.empty() && speech!=gLastPmRoomPasswordSpeech) {
                gLastPmRoomPasswordSpeech=speech;
                T7Speech::Say(speech.c_str());
            }
            return;
        }
    }

    // V136 SAFE: native SW_UI_Option title pair.
    if (path && text && *text) {
        if (callerRva==RVA_OPTIONS_TITLE1_RETURN &&
            strcmp(path,"$t1")==0) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            if (!value.empty()) gOptionsTitle1=value;
            return;
        }

        if (callerRva==RVA_OPTIONS_TITLE2_RETURN &&
            strcmp(path,"$t2")==0) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);

            std::wstring speech;
            if (!gOptionsTitle1.empty()) { speech=gOptionsTitle1; }
            if (!value.empty()) {
                if (!speech.empty()) speech+=L". ";
                speech+=value;
            }

            if (!speech.empty() && speech!=gLastOptionsTitleSpeech) {
                gLastOptionsTitleSpeech=speech;
                T7Speech::Say(speech.c_str());
            }
            return;
        }
    }

    // V135 SAFE: native SW_UI_Option values from actual game state.
    if (path && text && *text) {
        std::wstring* last=nullptr;
        if (callerRva==RVA_OPTIONS_VALUE0_RETURN && strcmp(path,"$v0")==0)
            last=&gLastOptionsValue0;
        else if (callerRva==RVA_OPTIONS_VALUE1_RETURN && strcmp(path,"$v1")==0)
            last=&gLastOptionsValue1;

        if (last) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            if (!value.empty() && value!=*last) {
                *last=value;
                T7Speech::Say(value.c_str());
            }
            return;
        }
    }

    // V134 SAFE: native SW_UI_Option category labels ($c0..$c2).
    if (callerRva==RVA_OPTIONS_CATEGORY_LABEL_RETURN &&
        path && text && *text &&
        path[0]=='$' && path[1]=='c' &&
        path[2]>='0' && path[2]<='2' && path[3]=='\0') {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);

        if (!value.empty() && value!=gLastOptionsCategoryLabel) {
            gLastOptionsCategoryLabel=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V133 SAFE: Player Match Session Room native sub-dialog.
    if (path && text && *text) {
        auto pmSubNative=[&]() -> std::wstring {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            return value;
        };

        if (callerRva==RVA_PM_ROOM_SUB_MESSAGE_RETURN &&
            strcmp(path,"$SubMessageText")==0) {
            gPmRoomSubMessage=pmSubNative();
            gPmRoomSubSelect.clear();
            gPmRoomSubOk.clear();
            return;
        }

        if (callerRva==RVA_PM_ROOM_SUB_SELECT_RETURN &&
            strcmp(path,"$SubSelectText")==0) {
            gPmRoomSubSelect=pmSubNative();
            return;
        }

        if (callerRva==RVA_PM_ROOM_SUB_OK_RETURN &&
            strcmp(path,"$SubOkText")==0) {
            gPmRoomSubOk=pmSubNative();
            return;
        }

        if (callerRva==RVA_PM_ROOM_SUB_CANCEL_RETURN &&
            strcmp(path,"$SubCancelText")==0) {
            std::wstring cancel=pmSubNative();
            std::wstring speech;
            auto append=[&](const std::wstring& part) {
                if (part.empty()) return;
                if (!speech.empty()) speech+=L". ";
                 speech+=part;
            };
            append(gPmRoomSubMessage);
            append(gPmRoomSubSelect);
            append(gPmRoomSubOk);
            append(cancel);

            if (!speech.empty() && speech!=gLastPmRoomSubSpeech) {
                gLastPmRoomSubSpeech=speech;
                T7Speech::Say(speech.c_str());
            }
            return;
        }
    }

    // V131 SAFE: native SW_UI_Dialog_InputText static labels/buttons.
    if (path && text && *text) {
        auto inputTextNative=[&]() -> std::wstring {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            return value;
        };

        if ((callerRva==RVA_INPUTTEXT_TEXT_A_RETURN ||
             callerRva==RVA_INPUTTEXT_TEXT_B_RETURN ||
             callerRva==RVA_INPUTTEXT_TEXT_C_RETURN ||
             callerRva==RVA_INPUTTEXT_TEXT_D_RETURN) &&
            strcmp(path,"$Text")==0) {
            // Build B: this is the first proven field of a freshly built
            // SW_UI_Dialog_InputText branch.  Reset speech de-duplication
            // here so reopening the same prompt is spoken again.  Without
            // this, an identical dialog could be completely silent on its
            // second opening.
            gLastInputTextSpeech.clear();
            gLastInputTextLiveValue.clear();
            gLastConfirmInputTextLiveValue.clear();
            gInputTextPrompt=inputTextNative();
            gInputTextConfirm1.clear();
            gInputTextConfirm2.clear();
            gInputTextButton1.clear();
            return;
        }

        if ((callerRva==RVA_INPUTTEXT_CONFIRM1_A_RETURN ||
             callerRva==RVA_INPUTTEXT_CONFIRM1_B_RETURN ||
             callerRva==RVA_INPUTTEXT_CONFIRM1_C_RETURN ||
             callerRva==RVA_INPUTTEXT_CONFIRM1_D_RETURN) &&
            strcmp(path,"$ConfirmText1")==0) {
            gInputTextConfirm1=inputTextNative();
            return;
        }

        if ((callerRva==RVA_INPUTTEXT_CONFIRM2_A_RETURN ||
             callerRva==RVA_INPUTTEXT_CONFIRM2_B_RETURN ||
             callerRva==RVA_INPUTTEXT_CONFIRM2_C_RETURN ||
             callerRva==RVA_INPUTTEXT_CONFIRM2_D_RETURN) &&
            strcmp(path,"$ConfirmText2")==0) {
            gInputTextConfirm2=inputTextNative();
            return;
        }

        if ((callerRva==RVA_INPUTTEXT_BUTTON1_A_RETURN ||
             callerRva==RVA_INPUTTEXT_BUTTON1_B_RETURN ||
             callerRva==RVA_INPUTTEXT_BUTTON1_C_RETURN ||
             callerRva==RVA_INPUTTEXT_BUTTON1_D_RETURN) &&
            strcmp(path,"$Button1")==0) {
            gInputTextButton1=inputTextNative();
            return;
        }

        if (callerRva==RVA_INPUTTEXT_BUTTON2_RETURN &&
            strcmp(path,"$Button2")==0) {
            std::wstring button2=inputTextNative();
            std::wstring speech;
            auto append=[&](const std::wstring& part) {
                if (part.empty()) return;
                if (!speech.empty()) speech+=L". ";
                 speech+=part;
            };
            append(gInputTextPrompt);
            append(gInputTextConfirm1);
            append(gInputTextConfirm2);
            append(gInputTextButton1);
            append(button2);

            if (!speech.empty() && speech!=gLastInputTextSpeech) {
                gLastInputTextSpeech=speech;
                T7Speech::Say(speech.c_str());
            }
            return;
        }
    }

    // V127 SAFE: native dynamic Steam/Image dialog messages.
    if ((callerRva==RVA_DIALOG_STEAM_MESSAGE_RETURN ||
         callerRva==RVA_DIALOG_IMAGE_MESSAGE_RETURN) &&
        path && strcmp(path,"$message")==0 &&
        text && *text) {

        // R8 is already the final dynamic message supplied by the game.
        // Resolve only if it happens to be a localization key; otherwise
        // preserve the game's exact text.
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        std::wstring* last=
            (callerRva==RVA_DIALOG_STEAM_MESSAGE_RETURN)
                ? &gLastSteamDialogMessage
                : &gLastImageDialogMessage;

        // Build B: the initial Steam renderer call occurs inside
        // StandardDialog::MessageDetour's original function.  StandardDialog
        // speaks that exact assignment immediately after the original returns,
        // so consume/cache the renderer copy here instead of speaking twice.
        // The separate Steam setter refresh remains active for later changes.
        if (callerRva==RVA_DIALOG_STEAM_MESSAGE_RETURN &&
            StandardDialog::InsideMessageOriginal()) {
            *last=value;
            return;
        }

        if (!value.empty() && value!=*last) {
            *last=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V126 SAFE: native SW_UI_Dialog_IconHelp save/load alert.
    // The game itself renders save_msg_050/055_a/052 and com_ok into these fields.
    if (path && text && *text) {
        auto nativeIconHelpText=[&]() -> std::wstring {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty())
                value=T7Loc::ToWide(text);
            return value;
        };

        if (callerRva==RVA_ICONHELP_MESSAGE_RETURN &&
            strcmp(path,"$Message")==0) {
            // Build B: $Message is the first native field in this fixed
            // IconHelp construction sequence.  A new construction must be
            // allowed to speak even when every string is identical to the
            // previous alert.
            gLastIconHelpSpeech.clear();
            gIconHelpMessage2.clear();
            gIconHelpMessage3.clear();
            gIconHelpMessage=nativeIconHelpText();
            return;
        }

        if (callerRva==RVA_ICONHELP_MESSAGE2_RETURN &&
            strcmp(path,"$Message2")==0) {
            gIconHelpMessage2=nativeIconHelpText();
            return;
        }

        if (callerRva==RVA_ICONHELP_MESSAGE3_RETURN &&
            strcmp(path,"$Message3")==0) {
            gIconHelpMessage3=nativeIconHelpText();
            return;
        }

        if (callerRva==RVA_ICONHELP_BUTTON_RETURN &&
            strcmp(path,"$Button")==0) {
            std::wstring button=nativeIconHelpText();
            std::wstring speech;
            auto add=[&](const wchar_t* label,const std::wstring& v) {
                if (v.empty()) return;
                if (!speech.empty()) speech+=L". ";
                 speech+=v;
            };
            add(T7_TEXT(L"Help 1",L"Pomoc 1"),gIconHelpMessage);
            add(T7_TEXT(L"Help 2",L"Pomoc 2"),gIconHelpMessage2);
            add(T7_TEXT(L"Help 3",L"Pomoc 3"),gIconHelpMessage3);
            add(T7_TEXT(L"Action",L"Akcja"),button);

            if (!speech.empty() && speech!=gLastIconHelpSpeech) {
                gLastIconHelpSpeech=speech;
                T7Speech::Say(speech.c_str());
            }
            return;
        }
    }

    // V125 SAFE: additional native Ultimate Tekken Bowl help sets.
    if ((callerRva==RVA_BOWL_HELP_127_DISP_RETURN ||
         callerRva==RVA_BOWL_HELP_129_DISP_RETURN ||
         callerRva==RVA_BOWL_HELP_128_DISP_RETURN ||
         callerRva==RVA_BOWL_HELP_051_DISP2_RETURN ||
         callerRva==RVA_BOWL_HELP_053_DISP_RETURN ||
         callerRva==RVA_BOWL_HELP_051_RAW2_RETURN ||
         callerRva==RVA_BOWL_HELP_053_RAW_RETURN ||
         callerRva==RVA_BOWL_HELP_127_RAW_RETURN ||
         callerRva==RVA_BOWL_HELP_129_RAW_RETURN ||
         callerRva==RVA_BOWL_HELP_128_RAW_RETURN) &&
        path && text && *text &&
        (strcmp(path,"$button_help_disp_L_2")==0 ||
         strcmp(path,"$button_help_disp_R_2")==0 ||
         strcmp(path,"$button_help_disp_L_1")==0 ||
         strcmp(path,"$button_help_disp_R_1")==0 ||
         strcmp(path,"$button_help_disp_L_0")==0 ||
         strcmp(path,"$button_help_disp_R_0")==0 ||
         strcmp(path,"$button_help_L_2")==0 ||
         strcmp(path,"$button_help_R_2")==0 ||
         strcmp(path,"$button_help_L_1")==0 ||
         strcmp(path,"$button_help_R_1")==0 ||
         strcmp(path,"$button_help_L_0")==0 ||
         strcmp(path,"$button_help_R_0")==0)) {

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (value.empty() || value==gLastBowlButtonHelp)
            return;

        gLastBowlButtonHelp=value;
        BowlNavigationReader::Put(value,false,GetTickCount64());
        return;
    }

    // V124 SAFE: Ultimate Tekken Bowl native non-display button-help slots.
    if ((callerRva==RVA_BOWL_BUTTON_HELP_RAW_051_SLOT2_RETURN ||
         callerRva==RVA_BOWL_BUTTON_HELP_RAW_129_SLOT1_RETURN ||
         callerRva==RVA_BOWL_BUTTON_HELP_RAW_051_SLOT1_RETURN ||
         callerRva==RVA_BOWL_BUTTON_HELP_RAW_129_SLOT0_RETURN) &&
        path && text && *text &&
        (strcmp(path,"$button_help_L_2")==0 ||
         strcmp(path,"$button_help_R_2")==0 ||
         strcmp(path,"$button_help_L_1")==0 ||
         strcmp(path,"$button_help_R_1")==0 ||
         strcmp(path,"$button_help_L_0")==0 ||
         strcmp(path,"$button_help_R_0")==0)) {

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (value.empty() || value==gLastBowlButtonHelp)
            return;

        gLastBowlButtonHelp=value;
        BowlNavigationReader::Put(value,false,GetTickCount64());
        return;
    }

    // V123 SAFE: additional Ultimate Tekken Bowl native button-help slots.
    if ((callerRva==RVA_BOWL_BUTTON_HELP_051_SLOT2_RETURN ||
         callerRva==RVA_BOWL_BUTTON_HELP_129_SLOT1_RETURN ||
         callerRva==RVA_BOWL_BUTTON_HELP_051_SLOT1_RETURN ||
         callerRva==RVA_BOWL_BUTTON_HELP_129_SLOT0_RETURN) &&
        path && text && *text &&
        (strcmp(path,"$button_help_disp_L_2")==0 ||
         strcmp(path,"$button_help_disp_R_2")==0 ||
         strcmp(path,"$button_help_disp_L_1")==0 ||
         strcmp(path,"$button_help_disp_R_1")==0 ||
         strcmp(path,"$button_help_disp_L_0")==0 ||
         strcmp(path,"$button_help_disp_R_0")==0)) {

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (value.empty() || value==gLastBowlButtonHelp)
            return;

        gLastBowlButtonHelp=value;
        BowlNavigationReader::Put(value,false,GetTickCount64());
        return;
    }

    // V120 SAFE: Ultimate Tekken Bowl native button-help text.
    if ((callerRva==RVA_BOWL_BUTTON_HELP_RETURN_A ||
         callerRva==RVA_BOWL_BUTTON_HELP_RETURN_B) &&
        path && text && *text &&
        (strcmp(path,"$button_help_disp_L_0")==0 ||
         strcmp(path,"$button_help_disp_R_0")==0 ||
         strcmp(path,"$button_help_L_0")==0 ||
         strcmp(path,"$button_help_R_0")==0)) {

        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (value.empty() || value==gLastBowlButtonHelp)
            return;

        gLastBowlButtonHelp=value;
        BowlNavigationReader::Put(value,false,GetTickCount64());
        return;
    }

    // V116 SAFE: fixed native dialog fields rendered through the same
    // shared renderer. The game passes localization keys directly.
    if (callerRva==RVA_NATIVE_ESRB_DIALOG_BUTTON_RETURN &&
        path && strcmp(path,"$Button")==0 &&
        text && *text) {
        gNativeEsrbDialogButton=T7Loc::Resolve(text);
        if (gNativeEsrbDialogButton.empty())
            gNativeEsrbDialogButton=T7Loc::ToWide(text);
        return;
    }

    if (callerRva==RVA_NATIVE_ESRB_DIALOG_MESSAGE_RETURN &&
        path && strcmp(path,"$Message")==0 &&
        text && *text) {
        std::wstring message=T7Loc::Resolve(text);
        if (message.empty())
            message=T7Loc::ToWide(text);

        if (message.empty())
            return;

        std::wstring speech;
        speech+=message;
        if (!gNativeEsrbDialogButton.empty()) {
            speech+=L". ";
            speech+=gNativeEsrbDialogButton;
        }

        if (speech!=gLastNativeEsrbDialogSpeech) {
            gLastNativeEsrbDialogSpeech=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // V217 SAFE NEW: exact native left/right player names.
    if (callerRva==RVA_NATIVE_PLAYERNAME_L_RETURN &&
        path && strcmp(path,"$playername_l")==0 && text && *text) {
        // V3.20.7: this is a final account-name field. Quick Match can
        // transiently feed online_other_### here while the opponent panel is
        // rebuilding; never cache/speak that placeholder as a player name.
        std::wstring value=OnlinePlayerText::RawName(text);
        if (!value.empty() && value!=gLastNativePlayerNameL) {
            gLastNativePlayerNameL=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }
    if (callerRva==RVA_NATIVE_PLAYERNAME_R_RETURN &&
        path && strcmp(path,"$playername_r")==0 && text && *text) {
        std::wstring value=OnlinePlayerText::RawName(text);
        if (!value.empty() && value!=gLastNativePlayerNameR) {
            gLastNativePlayerNameR=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V217 SAFE NEW: exact native right-player wins field.
    if (callerRva==RVA_NATIVE_WINS_R_RETURN &&
        path && strcmp(path,"$wins_r")==0 && text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastNativeWinsR) {
            gLastNativeWinsR=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V217 SAFE NEW: exact dynamic native character-name field.
    if (callerRva==RVA_NATIVE_CHARA_NAME_RETURN &&
        path && text && *text) {
        int slot=-1; char tail=0;
        if (sscanf_s(path,"$chara_name%d%c",&slot,&tail,1)==1 && slot>=0 && slot<100) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            if (!value.empty() &&
                (value!=gLastNativeCharaName || slot!=gLastNativeCharaSlot)) {
                gLastNativeCharaName=value;
                gLastNativeCharaSlot=slot;
                T7Speech::Say(value.c_str());
            }
            return;
        }
    }

    // V216 SAFE NEW: Character Customize native $ItemName.
    // The exact return 0x00505B47 sits in the same native customization
    // flow as the already-proven V206 item-total writer.
    if (callerRva==RVA_CUSTOMIZE_ITEMNAME_RETURN &&
        path && strcmp(path,"$ItemName")==0 && text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastCustomizeNativeItemName) {
            gLastCustomizeNativeItemName=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // These are static Play Side labels and their visual effect copies, not player stats.
    // Speak only the selected side from the exact native animation events.
    // V3.10 audit: these four native calls belong to SW_UI_PlaySideSelect,
    // not Playing Stats. They duplicate the already-accessible selected-side
    // state, so keep them silent and use the corrected symbolic names.
    if(path && ((callerRva==RVA_PLAYSIDE_LEFT_RETURN && !strcmp(path,"$Left")) ||
        (callerRva==RVA_PLAYSIDE_LEFT_EFFECT_RETURN && !strcmp(path,"$Left_Effect")) ||
        (callerRva==RVA_PLAYSIDE_RIGHT_RETURN && !strcmp(path,"$Right")) ||
        (callerRva==RVA_PLAYSIDE_RIGHT_EFFECT_RETURN && !strcmp(path,"$Right_Effect")))) return;

    // V268: rank updates wait for the UI text batch and never cancel names.
    if(callerRva==RVA_NATIVE_RANK_LR_RETURN && path &&
       (strcmp(path,"$Rank_L")==0||strcmp(path,"$Rank_R")==0)){
        auto value=T7Loc::Resolve(text?text:"");
        if(value.empty())value=T7Loc::ToWide(text?text:"");
        RankAnnouncements::Put(movie,strcmp(path,"$Rank_L")==0?3:4,value);
        return;
    }

    // V184 SAFE: Ranked Match MatchList native title pair.
    // Do not prepend invented labels such as "Nagłówek" / "Informacja".
    // Tekken renders Title1 first and Title2 second, so Title2 is the
    // aggregation point for one native announcement.
    if (callerRva==RVA_RANKED_TITLE1_RETURN &&
        path && strcmp(path,"$Title1")==0 &&
        text && *text) {
        gLastRankedTitle1=T7Loc::Resolve(text);
        if (gLastRankedTitle1.empty())
            gLastRankedTitle1=T7Loc::ToWide(text);
        gLastRankedTitle2.clear();
        gLastRankedMatchListHeadingSpeech.clear();
        return;
    }

    if (callerRva==RVA_RANKED_TITLE2_RETURN &&
        path && strcmp(path,"$Title2")==0 &&
        text && *text) {
        gLastRankedTitle2=T7Loc::Resolve(text);
        if (gLastRankedTitle2.empty())
            gLastRankedTitle2=T7Loc::ToWide(text);

        std::wstring speech;
        if (!gLastRankedTitle1.empty()) { speech=gLastRankedTitle1; }
        if (!gLastRankedTitle2.empty()) {
            if (!speech.empty()) speech+=L". ";
            speech+=gLastRankedTitle2;
        }

        if (!speech.empty() && speech!=gLastRankedMatchListHeadingSpeech) {
            gLastRankedMatchListHeadingSpeech=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // Ranked Match Challenger language. This screen represents one
    // challenger only. Exact native field is "$Language".
    if (callerRva==RVA_RANKED_CHALLENGER_LANGUAGE_RETURN &&
        path && strcmp(path,"$Language")==0) {
        if (!text || !*text)
            return;

        std::wstring language=T7Loc::ToWide(text);
        if (language.empty() ||
            language==gLastRankedChallengerLanguage)
            return;

        gLastRankedChallengerLanguage=language;
        std::wstring speech;
        speech+=language;
        T7Speech::Say(speech.c_str());
        return;
    }

    // Ranked MatchList language. The native code resolves the opponent's
    // language index and writes the final localized language text into
    // "$Language%d". The glow duplicate is ignored.
    if (callerRva==RVA_ROOM_LANGUAGE_RETURN &&
        RankedMatchListAccessibility::IsSelectedLanguagePath(path)) {
        if (!text || !*text)
            return;

        std::wstring language=T7Loc::ToWide(text);
        if (language.empty())
            return;

        uint64_t generation=RankedMatchListAccessibility::Generation();
        if (language==gLastRankedLanguage &&
            generation==gLastRankedLanguageGeneration)
            return;

        gLastRankedLanguage=language;
        gLastRankedLanguageGeneration=generation;

        std::wstring speech;
        speech+=language;
        T7Speech::Say(speech.c_str());
        return;
    }

    // Ranked MatchList title/shogo. Native code has two exact branches:
    // one for a resolved title and one for the empty/default path.
    if ((callerRva==RVA_ROOM_SHOGO_RETURN_A ||
         callerRva==RVA_ROOM_SHOGO_RETURN_B) &&
        RankedMatchListAccessibility::IsSelectedShogoPath(path)) {
        if (!text || !*text)
            return;

        std::wstring shogo=T7Loc::ToWide(text);
        if (shogo.empty())
            return;

        uint64_t generation=RankedMatchListAccessibility::Generation();
        if (shogo==gLastRankedShogo &&
            generation==gLastRankedShogoGeneration)
            return;

        gLastRankedShogo=shogo;
        gLastRankedShogoGeneration=generation;

        std::wstring speech;
        speech+=shogo;
        T7Speech::Say(speech.c_str());
        return;
    }

    if (callerRva!=RVA_SESSIONNAME_RETURN ||
        !IsSelectedSessionPath(path) ||
        !text || !*text)
        return;

    std::wstring name=T7Loc::ToWide(text);
    if (name.empty())
        return;

    uint64_t generation=Generation();
    if (name==gLastSessionName &&
        generation==gLastSessionGeneration)
        return;

    gLastSessionName=name;
    gLastSessionGeneration=generation;
    if (gSelectedPanel>=0 && gSelectedPanel<=10)
        gSessionNameByPanel[gSelectedPanel]=name;

    std::wstring speech;
    speech+=name;

    // Native cursor renderer exposes exactly Panel0..Panel10.
    NavigationContext::Append(speech,gSelectedPanel,11);

    T7Speech::Say(speech.c_str());
}

static Patch::Hook gCustomNameHook;
using CustomNameFn=uintptr_t(__fastcall*)(void*,const char*,uintptr_t,const char*,bool,bool,int,bool,bool);
static CustomNameFn gCustomNameOriginal=nullptr;
static uintptr_t __fastcall CustomNameDetour(void* movie,const char* path,uintptr_t style,const char* text,bool a,bool b,int c,bool d,bool e){
    const uintptr_t caller=(uintptr_t)_ReturnAddress()-(uintptr_t)GetModuleHandleW(nullptr);
    const auto result=gCustomNameOriginal(movie,path,style,text,a,b,c,d,e);
    SessionResults::Capture(caller,movie,path,text,false);
    OnlineTournamentSessionListAccessibility::HandleCustomName(caller,path,text);
    return result;
}
static Patch::Hook gRowsHook;
using RowsFn=uintptr_t(__fastcall*)(void*,int);
static RowsFn gRowsOriginal=nullptr;
static uintptr_t __fastcall RowsDetour(void* self,int direction){
    const int first=*reinterpret_cast<int*>((BYTE*)self+0x740);
    SessionResults::Begin(*reinterpret_cast<void**>((uintptr_t)self+0x20));
    const auto result=gRowsOriginal(self,direction);
    const auto p=(BYTE*)self;
    const int count=*reinterpret_cast<int*>(p+0x730);
    const BYTE* records=*reinterpret_cast<BYTE**>(p+0x7C8);
    if(records&&count>0&&count<=10000){
        for(int i=0;i<11&&i<count;++i){
            const int record=SessionRowIndex::Record(count,first,direction,i);
            if(record<0)continue;
            const auto rec=records+static_cast<size_t>(record)*0xD8;
            const int connection=*reinterpret_cast<const int*>(rec+0x28); // native PingIcon_00..05
            const int character=*reinterpret_cast<const int*>(rec+0x9C);
            const int rank=*reinterpret_cast<const int*>(rec+0xA0);
            const int area=*reinterpret_cast<const int*>(rec+0xA8); // native Rep_CMN_AREA_ICON1..8
            // tekken.zip EXE: the real host/account name is the native
            // std::string at record+0x78, immediately before the color state.
            std::wstring hostName;
            if(OnlinePlayerText::ReadNativeStringObject((uintptr_t)(rec+0x78),hostName))
                SessionResults::HostName(*reinterpret_cast<void**>(p+0x20),i,hostName);
            SessionResults::Identity(*reinterpret_cast<void**>(p+0x20),i,OnlineCharacterName(character),RankInformation::NameFor(rank));
            SessionResults::Connection(*reinterpret_cast<void**>(p+0x20),i,connection);
            SessionResults::Area(*reinterpret_cast<void**>(p+0x20),i,area);
        }
    }
    SessionResults::End();
    {
        const auto selected=SessionResults::SelectedCharacter();
        // Empty/ambiguous selection must invalidate the previous opponent.
        OnlineVersusLoadingReader::RememberOpponent(
                OnlineVersusLoadingReader::SourceKind::PlayerMatchSearch,
                selected.movie,selected.row,selected.character,GetTickCount64());
    }
    return result;
}
static bool Install() {
    static const BYTE customExpected[19]={0x4C,0x8B,0xDC,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x81,0xEC,0xE0,0x04,0x00,0x00};
    if(!Patch::Install(gCustomNameHook,0x00457DD0,(void*)&CustomNameDetour,customExpected,19))return false;
    gCustomNameOriginal=reinterpret_cast<CustomNameFn>(gCustomNameHook.trampoline);
    static const BYTE rowsExpected[15]={0x48,0x89,0x5C,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7C,0x24,0x20};
    if(!Patch::Install(gRowsHook,0x0050CC20,(void*)&RowsDetour,rowsExpected,15)){
        Patch::Uninstall(gCustomNameHook);
        gCustomNameOriginal=nullptr;
        return false;
    }
    gRowsOriginal=reinterpret_cast<RowsFn>(gRowsHook.trampoline);
    // VA 0x140509980
    // Four complete 5-byte MOV instructions.
    static const BYTE cursorExpected[20]={
        0x48,0x89,0x5C,0x24,0x08,
        0x48,0x89,0x6C,0x24,0x10,
        0x48,0x89,0x74,0x24,0x18,
        0x48,0x89,0x7C,0x24,0x20
    };

    // VA 0x1404570E0
    // push r12/r13/r14/r15 + sub rsp,4D8h.
    static const BYTE textExpected[15]={
        0x41,0x54,
        0x41,0x55,
        0x41,0x56,
        0x41,0x57,
        0x48,0x81,0xEC,0xD8,0x04,0x00,0x00
    };

    if (!Patch::Install(
        gCursorHook,RVA_CURSOR_RENDERER,(void*)&CursorDetour,
        cursorExpected,20)) {
        Patch::Uninstall(gRowsHook);
        Patch::Uninstall(gCustomNameHook);
        gRowsOriginal=nullptr;
        gCustomNameOriginal=nullptr;
        return false;
    }

    gCursorOriginal=reinterpret_cast<CursorFn>(gCursorHook.trampoline);

    if (!Patch::Install(
        gTextHook,RVA_TEXT_RENDERER,(void*)&TextDetour,
        textExpected,15)) {
        Patch::Uninstall(gCursorHook);
        Patch::Uninstall(gRowsHook);
        Patch::Uninstall(gCustomNameHook);
        gCursorOriginal=nullptr;
        gRowsOriginal=nullptr;
        gCustomNameOriginal=nullptr;
        return false;
    }

    gTextOriginal=reinterpret_cast<TextFn>(gTextHook.trampoline);
    return true;
}
}



// ============================================================
// Ranked Match MatchList — exact selected opponent + 10-row data
// NOTE: V2.72 historically mislabeled these native 0x5258D0/0x528000
// functions as Player Match Session Room. EXE reverse-engineering confirms
// they belong to SW_UI_RankMatch_MatchList.
// ============================================================
namespace RankedMatchListAccessibility {

constexpr uintptr_t RVA_CURSOR_RENDERER=0x005258D0;
constexpr uintptr_t RVA_PLAYERNAME_SETTER_RETURN=0x0052812F;

using CursorFn=void(__fastcall*)(void* self,int selectedPanel);
static CursorFn gCursorOriginal=nullptr;
static Patch::Hook gCursorHook;

static int gSelectedPanel=-1;
static uint64_t gGeneration=0;

int SelectedPanel() { return gSelectedPanel; }
uint64_t Generation() { return gGeneration; }

static bool IsSelectedPath(const char* path,const char* format) {
    if (!path || !format || gSelectedPanel<0 || gSelectedPanel>9)
        return false;

    char expected[64]{};
    sprintf_s(expected,format,gSelectedPanel);
    return strcmp(path,expected)==0;
}

bool IsSelectedPlayerNamePath(const char* path) {
    return IsSelectedPath(path,"$PlayerName%d");
}

bool IsSelectedWinPath(const char* path) {
    return IsSelectedPath(path,"$WinText%d");
}

bool IsSelectedShogoPath(const char* path) {
    return IsSelectedPath(path,"$ShogoText%d");
}

bool IsSelectedLanguagePath(const char* path) {
    return IsSelectedPath(path,"$Language%d");
}

static void __fastcall CursorDetour(void* self,int selectedPanel) {
    gCursorOriginal(self,selectedPanel);
    LobbyReader::Select(*reinterpret_cast<void**>((BYTE*)self+0x20),selectedPanel);
    {
        const auto selected=LobbyReader::SelectedCharacter();
        // Empty/ambiguous selection must invalidate the previous opponent.
        OnlineVersusLoadingReader::RememberOpponent(
                OnlineVersusLoadingReader::SourceKind::RankedOrQuickMatch,
                selected.movie,selected.row,selected.character,GetTickCount64());
    }

    if (selectedPanel<0 || selectedPanel>9)
        return;

    if (selectedPanel!=gSelectedPanel) {
        gSelectedPanel=selectedPanel;
        ++gGeneration;
    }
}

static Patch::Hook gRowsHook;
using RowsFn=uintptr_t(__fastcall*)(void*);
static RowsFn gRowsOriginal=nullptr;
static uintptr_t __fastcall RowsDetour(void* self){
    LobbyReader::Begin(*reinterpret_cast<void**>((BYTE*)self+0x20));
    const auto r=gRowsOriginal(self);
    const auto p=(BYTE*)self;
    const int count=*reinterpret_cast<int*>(p+0x378);
    const BYTE* records=*reinterpret_cast<BYTE**>(p+0x400);
    if(records&&count>0&&count<=10000){
        for(int i=0;i<10&&i<count;++i){
            const auto rec=records+(size_t)i*0x70;
            const int connection=*reinterpret_cast<const int*>(rec+0x00); // native PingIcon_00..05
            const int character=*reinterpret_cast<const int*>(rec+0x34);
            const int rank=*reinterpret_cast<const int*>(rec+0x38);
            const int area=*reinterpret_cast<const int*>(rec+0x44); // native Rep_CMN_AREA_ICON1..8
            // tekken.zip EXE 0x1405280ED..12F reads the final player name
            // from the MSVC std::string at record+0x08.
            std::wstring playerName;
            if(OnlinePlayerText::ReadNativeStringObject((uintptr_t)(rec+0x08),playerName))
                LobbyReader::PlayerName(*reinterpret_cast<void**>(p+0x20),i,playerName);
            LobbyReader::Identity(*reinterpret_cast<void**>(p+0x20),i,OnlineCharacterName(character),RankInformation::NameFor(rank));
            LobbyReader::Connection(*reinterpret_cast<void**>(p+0x20),i,connection);
            LobbyReader::Area(*reinterpret_cast<void**>(p+0x20),i,area);
        }
    }
    LobbyReader::End();
    {
        const auto selected=LobbyReader::SelectedCharacter();
        // Empty/ambiguous selection must invalidate the previous opponent.
        OnlineVersusLoadingReader::RememberOpponent(
                OnlineVersusLoadingReader::SourceKind::RankedOrQuickMatch,
                selected.movie,selected.row,selected.character,GetTickCount64());
    }
    return r;
}
static bool Install() {
    static const BYTE rowsExpected[20]={0x48,0x89,0x5C,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x56,0x48,0x8D,0xAC,0x24,0x40,0xF7,0xFF,0xFF};
    if(!Patch::Install(gRowsHook,0x00528000,(void*)&RowsDetour,rowsExpected,20))return false;
    gRowsOriginal=reinterpret_cast<RowsFn>(gRowsHook.trampoline);
    // VA 0x1405258D0
    // Four complete 5-byte MOV instructions.
    static const BYTE expected[20]={
        0x48,0x89,0x5C,0x24,0x08,
        0x48,0x89,0x6C,0x24,0x10,
        0x48,0x89,0x74,0x24,0x18,
        0x48,0x89,0x7C,0x24,0x20
    };

    if (!Patch::Install(
        gCursorHook,RVA_CURSOR_RENDERER,(void*)&CursorDetour,
        expected,20)) {
        Patch::Uninstall(gRowsHook);
        gRowsOriginal=nullptr;
        return false;
    }

    gCursorOriginal=reinterpret_cast<CursorFn>(gCursorHook.trampoline);
    return true;
}

}


// ============================================================
// Player Match Session Room — genuine 6-player room lobby
// ============================================================
namespace PlayerMatchSessionRoom {

constexpr uintptr_t RVA_CURSOR=0x0050FD30;
constexpr uintptr_t RVA_PLAYERNAME_SETTER_RETURN=0x0050F3B4;
constexpr uintptr_t RVA_WINS_SETTER_RETURN=0x0050F6C7;
constexpr uintptr_t RVA_WINRATE_SETTER_RETURN=0x0050F90D;
constexpr uintptr_t RVA_SHOGO_EMPTY_SETTER_RETURN=0x0050F968;
constexpr uintptr_t RVA_SHOGO_RENDERER_RETURN=0x0050F9D7;
constexpr uintptr_t RVA_LANGUAGE_RENDERER_RETURN=0x0050FA97;

using CursorFn=void(__fastcall*)(void* self,int selectedPanel);
static CursorFn gCursorOriginal=nullptr;
static Patch::Hook gCursorHook;
static SessionRoomReader::Cache gCache;
static std::mutex gMutex;
static std::wstring gLastSpeech;
static uint64_t gLastSpeechGeneration=~0ULL;
static void* gActiveSelf=nullptr;
static uintptr_t gActiveMovie=0;
static bool CacheNativeIdentity(void* self,int selectedPanel,bool speak);

static std::wstring CleanText(const char* text,bool localized) {
    const char* raw=text?text:"";
    if(!localized) return FocusedUi::Text(raw,false);
    auto value=FocusedUi::Text(raw,true);
    const auto key=T7Loc::ToWide(raw);
    if(OnlinePlayerText::LooksLikeInternalKey(raw) && value==key)
        return {};
    return value;
}

static void SpeakSelectedLocked(bool force=false) {
    const int row=gCache.selected;
    if(row<0||row>=6) return;
    const auto speech=gCache.RowText(row);
    if(speech.empty()) return;
    if(!force && speech==gLastSpeech && gLastSpeechGeneration==gCache.generation)
        return;
    gLastSpeech=speech;
    gLastSpeechGeneration=gCache.generation;
    T7Speech::SayInterrupt(speech.c_str());
}

static void PutText(void* movie,int row,SessionRoomReader::Field field,
                    const char* text,bool localized,bool finalField=false) {
    if(row<0||row>=6) return;
    const auto value=(field==SessionRoomReader::Player)
        ? OnlinePlayerText::RawName(text)
        : CleanText(text,localized);
    // A non-empty Online placeholder is not an empty player slot. Ignore it
    // so the real cached nickname survives until the native account refresh.
    if(field==SessionRoomReader::Player && text && *text && value.empty()) return;
    std::lock_guard<std::mutex> guard(gMutex);
    gCache.Put((uintptr_t)movie,row,field,value);
    if(finalField && row==gCache.selected)
        SpeakSelectedLocked(false);
}

bool CaptureSetter(uintptr_t callerRva,void* movie,const char* path,const char* text) {
    if(!path) return false;
    int row=-1;
    if(callerRva==RVA_PLAYERNAME_SETTER_RETURN) {
        row=SessionRoomReader::Index(path,"$PlayerName");
        if(row<0) return false;
        PutText(movie,row,SessionRoomReader::Player,text,false);
        return true;
    }
    if(callerRva==RVA_WINS_SETTER_RETURN) {
        row=SessionRoomReader::Index(path,"$Wins");
        if(row<0) return false;
        PutText(movie,row,SessionRoomReader::Wins,text,false);
        return true;
    }
    if(callerRva==RVA_WINRATE_SETTER_RETURN) {
        row=SessionRoomReader::Index(path,"$WinRate");
        if(row<0) return false;
        PutText(movie,row,SessionRoomReader::WinRate,text,false);
        return true;
    }
    if(callerRva==RVA_SHOGO_EMPTY_SETTER_RETURN) {
        row=SessionRoomReader::Index(path,"$Shogo");
        if(row<0) return false;
        // Empty/default title is a real state: clear the cached title so a
        // previous occupant's title cannot leak into a newly selected slot.
        PutText(movie,row,SessionRoomReader::Title,text,false);
        return true;
    }
    return false;
}

bool CaptureRenderer(uintptr_t callerRva,void* movie,const char* path,const char* text) {
    if(!path) return false;
    int row=-1;
    if(callerRva==RVA_SHOGO_RENDERER_RETURN) {
        row=SessionRoomReader::Index(path,"$Shogo");
        if(row<0) return false;
        PutText(movie,row,SessionRoomReader::Title,text,true);
        return true;
    }
    if(callerRva==RVA_LANGUAGE_RENDERER_RETURN) {
        row=SessionRoomReader::Index(path,"$Language");
        if(row<0) return false;
        // Language is the last proven text write in the native row builder.
        // Refresh icon-only identity fields from the same native record before
        // speaking, so a player changing in-place cannot inherit old rank/area.
        PutText(movie,row,SessionRoomReader::Language,text,true,false);
        bool selected=false;
        {
            std::lock_guard<std::mutex> guard(gMutex);
            selected=(row==gCache.selected);
        }
        bool refreshed=false;
        if(selected && gActiveSelf && (uintptr_t)movie==gActiveMovie)
            refreshed=CacheNativeIdentity(gActiveSelf,row,true);
        if(!refreshed && selected) {
            std::lock_guard<std::mutex> guard(gMutex);
            SpeakSelectedLocked(false);
        }
        return true;
    }
    return false;
}

template<class T>
static bool SafeRead(const void* address,T& value) {
    if(!address) return false;
    SIZE_T got=0;
    return ReadProcessMemory(GetCurrentProcess(),address,&value,sizeof(T),&got)!=0 &&
           got==sizeof(T);
}

static RoomPresence::Tracker gPresence;
static std::wstring gPresenceQueue;
static ULONGLONG gPresenceAt=0;
using RosterFn=void(__fastcall*)(void*);
static RosterFn gRosterOriginal=nullptr;
static Patch::Hook gRosterHook;

static void ClosePresence(uintptr_t movie) {
    std::lock_guard<std::mutex> lock(gMutex);
    if(movie!=gPresence.owner)return;
    gPresence={};
    gPresenceQueue.clear();
}

static std::wstring FlushPresence(bool active) {
    std::lock_guard<std::mutex> lock(gMutex);
    if(!active || GetTickCount64()-gPresenceAt>1000)gPresenceQueue.clear();
    std::wstring speech;
    speech.swap(gPresenceQueue);
    return speech;
}

static void __fastcall RosterDetour(void* self) {
    gRosterOriginal(self);
    if(!self)return;
    auto bytes=static_cast<const BYTE*>(self);
    void* movie=nullptr;
    int count=0;
    uintptr_t records=0,end=0;
    if(!SafeRead(bytes+0x20,movie) || !movie ||
       !SafeRead(bytes+0x450,count) || count<0 || count>6)return;
    if(!count){ClosePresence((uintptr_t)movie);return;}
    if(!SafeRead(bytes+0x558,records) || !SafeRead(bytes+0x560,end) ||
       !records || end<records || end-records!=static_cast<uintptr_t>(count)*0x60)return;
    RoomPresence::Names names;
    for(int row=0;row<count;++row) {
        const auto record=records+row*0x60;
        if(!SafeRead(reinterpret_cast<const void*>(record),names[row].id) ||
           !OnlinePlayerText::ReadNativeStringObject(record+0x10,names[row].name) ||
           names[row].name.empty())return;
    }
    std::lock_guard<std::mutex> lock(gMutex);
    if(gPresence.owner!=(uintptr_t)movie)gPresenceQueue.clear();
    const auto speech=gPresence.Update((uintptr_t)movie,names);
    if(speech.empty() || !DescriptionRuntime::Foreground())return;
    if(!gPresenceQueue.empty())gPresenceQueue+=L" ";
    gPresenceQueue+=speech;
    gPresenceAt=GetTickCount64();
}

static bool CacheNativeIdentity(void* self,int selectedPanel,bool speak) {
    if(!self||selectedPanel<0||selectedPanel>=6) return false;
    const BYTE* p=reinterpret_cast<const BYTE*>(self);
    void* movie=nullptr;
    int count=0;
    const BYTE* records=nullptr;
    if(!SafeRead(p+0x20,movie) || !SafeRead(p+0x450,count) ||
       !SafeRead(p+0x558,records)) return false;
    if(!movie||!records||count<=0||count>6||selectedPanel>=count) return false;

    const BYTE* rec=records+(size_t)selectedPanel*0x60;
    int connection=0,character=0,rank=0,area=0;
    if(!SafeRead(rec+0x04,connection) || !SafeRead(rec+0x38,character) ||
       !SafeRead(rec+0x3C,rank) || !SafeRead(rec+0x58,area)) return false;

    gActiveSelf=self;
    gActiveMovie=(uintptr_t)movie;

    const auto characterName=OnlineCharacterName(character);
    const auto rankName=RankInformation::NameFor(rank);
    const auto connectionText=LobbyReader::ConnectionText(connection);
    const auto areaText=LobbyReader::AreaText(area);
    // tekken.zip EXE 0x14050F36A..3B4 passes the room member name from
    // the native std::string at record+0x10 to $PlayerName%d. Read the same
    // field directly so the row keeps the real account name even if another
    // localized UI field is refreshed immediately afterwards.
    std::wstring playerName;
    OnlinePlayerText::ReadNativeStringObject((uintptr_t)(rec+0x10),playerName);

    std::lock_guard<std::mutex> guard(gMutex);
    gCache.Bind((uintptr_t)movie);
    if(!playerName.empty())
        gCache.Put((uintptr_t)movie,selectedPanel,SessionRoomReader::Player,playerName);
    gCache.Put((uintptr_t)movie,selectedPanel,SessionRoomReader::Character,characterName);
    gCache.Put((uintptr_t)movie,selectedPanel,SessionRoomReader::Rank,rankName);
    gCache.Put((uintptr_t)movie,selectedPanel,SessionRoomReader::Connection,connectionText);
    gCache.Put((uintptr_t)movie,selectedPanel,SessionRoomReader::Area,areaText);
    if(speak) SpeakSelectedLocked(false);
    return true;
}

static void __fastcall CursorDetour(void* self,int selectedPanel) {
    gCursorOriginal(self,selectedPanel);
    if(!self) return;
    const BYTE* p=reinterpret_cast<const BYTE*>(self);
    void* movie=nullptr;
    int count=0;
    if(!SafeRead(p+0x20,movie) || !SafeRead(p+0x450,count) || !movie) {
        std::lock_guard<std::mutex> guard(gMutex);
        gCache.Select(0,-1);
        gLastSpeech.clear();
        gLastSpeechGeneration=~0ULL;
        gActiveSelf=nullptr;
        gActiveMovie=0;
        return;
    }
    const int valid=(selectedPanel>=0 && selectedPanel<6 &&
                     count>0 && count<=6 && selectedPanel<count)
                    ? selectedPanel : -1;
    {
        std::lock_guard<std::mutex> guard(gMutex);
        if(selectedPanel>=0 && selectedPanel<6 && valid<0)
            gCache.ClearRow((uintptr_t)movie,selectedPanel);
        const bool changed=gCache.Select((uintptr_t)movie,valid);
        if(changed) {
            gLastSpeech.clear();
            gLastSpeechGeneration=~0ULL;
        }
    }
    if(valid>=0) CacheNativeIdentity(self,valid,true);
}

bool Install() {
    // VA 0x14050FD30 — genuine SW_UI_PlayerMatch_SessionRoom cursor.
    // Four complete 5-byte MOV instructions, no relative operands.
    static const BYTE expected[20]={
        0x48,0x89,0x5C,0x24,0x08,
        0x48,0x89,0x6C,0x24,0x10,
        0x48,0x89,0x74,0x24,0x18,
        0x48,0x89,0x7C,0x24,0x20
    };
    if(!Patch::Install(gCursorHook,RVA_CURSOR,(void*)&CursorDetour,expected,20))
        return false;
    gCursorOriginal=reinterpret_cast<CursorFn>(gCursorHook.trampoline);
    static const BYTE rosterExpected[18]={
        0x40,0x55,0x57,0x48,0x8D,0xAC,0x24,0x88,0xF7,0xFF,0xFF,
        0x48,0x81,0xEC,0x78,0x09,0x00,0x00
    };
    if(!Patch::Install(gRosterHook,0x0050F1F0,(void*)&RosterDetour,rosterExpected,18))
        return false;
    gRosterOriginal=reinterpret_cast<RosterFn>(gRosterHook.trampoline);
    return true;
}

} // namespace PlayerMatchSessionRoom


namespace PlayerInformation {

constexpr uintptr_t RVA_TEXT_SETTER=0x00458250;
constexpr uintptr_t RVA_PLAYERNAME_PATH=0x0284B600;

// Exact Character Customize "$item_name" resources that are passed to
// the same native text setter (0x140458250), not the alternate renderer.
constexpr uintptr_t RVA_CUS_ITEM_NAME_A=0x02815E38;
constexpr uintptr_t RVA_CUS_ITEM_NAME_B=0x02815EE0;
constexpr uintptr_t RVA_CUS_ITEM_NAME_C=0x02816130;
constexpr uintptr_t RVA_CUS_MONEY=0x02815894;

// Exact return address after Character Customize writes the dynamically
// formatted "$price_%02d" field through native setter 0x140458250.
constexpr uintptr_t RVA_CUS_PRICE_SETTER_RETURN=0x00475200;

// Player Match Session List host name is dynamically formatted as
// "$HostPlayerName%d" and written through this same native setter.
constexpr uintptr_t RVA_PM_SESSION_HOST_RETURN=0x0050D15C;

// Player Match Session Room member name is dynamically formatted as
// "$PlayerName%d" and sent through this shared native setter.
constexpr uintptr_t RVA_PM_ROOM_PLAYERNAME_RETURN=0x0052812F;

// Player Match Session Room wins text:
constexpr uintptr_t RVA_PM_ROOM_WINTEXT_RETURN=0x00528493;

// Ranked Match Challenger disconnect field.
constexpr uintptr_t RVA_RANKED_CHALLENGER_DISCONNECT_PATH=0x02854A48;
constexpr uintptr_t RVA_RANKED_CHALLENGER_DISCONNECT_RETURN=0x0052338C;

// V114 SAFE: Ranked Match Challenger native secondary message.
// SwfRankMatchChallanger.cpp builds the localized text from rnkm_msg_062
// and writes it to exact native field "$Message2" through the already
// hooked shared setter 0x00458250.
constexpr uintptr_t RVA_RANKED_CHALLENGER_MESSAGE2_PATH=0x02854A90;
constexpr uintptr_t RVA_RANKED_CHALLENGER_MESSAGE2_RETURN=0x00523F16;
// V128 SAFE: later native refresh of the same $Message2 field.
// The game passes the already-built dynamic challenger text to the same setter.
constexpr uintptr_t RVA_RANKED_CHALLENGER_MESSAGE2_REFRESH_RETURN=0x005248EE;

// V118 SAFE: big unlock-window dynamic second message.
// Exact native setter call in the same big unlock renderer.
constexpr uintptr_t RVA_BIG_UNLOCK_MESSAGE2_PATH=0x0285F408;
constexpr uintptr_t RVA_BIG_UNLOCK_MESSAGE2_RETURN=0x00540904;

// V119 SAFE: second big unlock-window dynamic second message.
constexpr uintptr_t RVA_BIG_UNLOCK2_MESSAGE2_PATH=0x0285FDE8;
constexpr uintptr_t RVA_BIG_UNLOCK2_MESSAGE2_RETURN=0x00541D35;

// V122 SAFE: Ultimate Tekken Bowl native player-name fields.
// CTkBowlResult uses the already-hooked shared setter 0x00458250.
constexpr uintptr_t RVA_BOWL_PLAYER_NAME_10_PIN_PATH=0x004A6010;
constexpr uintptr_t RVA_BOWL_PLAYER_NAME_10_PIN_RETURN=0x00288985;
constexpr uintptr_t RVA_BOWL_PLAYER_NAME_PARTY_PATH=0x004A5FF8;
constexpr uintptr_t RVA_BOWL_PLAYER_NAME_PARTY_RETURN=0x002889C0;

// V179 SAFE LARGE BUILD: additional native Bowl player-info fields and
// one native online Fight Money field, all through existing setter 0x140458250.
constexpr uintptr_t RVA_BOWL_HUD_PLAYERNAME_RETURN=0x00506CCE;
constexpr uintptr_t RVA_BOWL_HUD_USERNAME_RETURN=0x00506D07;
constexpr uintptr_t RVA_BOWL_HUD_FIGHTMONEY_RETURN=0x00506D69;
constexpr uintptr_t RVA_BOWL_PLAYERINFO_PLAYERNAME_RETURN=0x00507C28;
constexpr uintptr_t RVA_ONLINE_FIGHTMONEY_RETURN=0x004FEAC6;

static std::wstring gBowlHudPlayerName;
static std::wstring gBowlHudUserName;
static std::wstring gBowlHudFightMoney;
static std::wstring gLastBowlHudPlayerInfoSpeech;
static std::wstring gLastBowlPlayerInfoPlayerName;
static std::wstring gLastOnlineFightMoney;

// Ranked result Rank Gauge exact text field.
constexpr uintptr_t RVA_RANK_GAUGE_EXP_PATH=0x028579E0;
constexpr uintptr_t RVA_RANK_GAUGE_EXP_RETURN=0x00529B34;

// V206 SAFE: a second proven Result rank-progress field, exact "$RankExp".
// Native writer at 0x140529992 calls existing setter 0x140458250.
constexpr uintptr_t RVA_RESULT_RANK_EXP_PATH=0x02857998;
constexpr uintptr_t RVA_RESULT_RANK_EXP_RETURN=0x00529997;

// V206 SAFE: Customization overview native fields through existing setter.
constexpr uintptr_t RVA_CTM_MODE_TEXT_PATH=0x02846138;
constexpr uintptr_t RVA_CTM_PLAYER_INFO_TEXT_PATH=0x02846160;
constexpr uintptr_t RVA_CTM_HUD_TEXT_PATH=0x02846180;
constexpr uintptr_t RVA_CTM_FIGHT_MONEY_TEXT_PATH=0x028461B0;
constexpr uintptr_t RVA_CTM_ITEM_TOTAL_PATH=0x028461C0;
constexpr uintptr_t RVA_CTM_MODE_TEXT_RETURN=0x00505015;
constexpr uintptr_t RVA_CTM_PLAYER_INFO_TEXT_RETURN=0x005050CE;
constexpr uintptr_t RVA_CTM_HUD_TEXT_RETURN=0x00505187;
constexpr uintptr_t RVA_CTM_FIGHT_MONEY_TEXT_RETURN=0x00505240;
constexpr uintptr_t RVA_CTM_ITEM_TOTAL_RETURN=0x00505C48;
// V219 SAFE NEW: exact native "$Wins" setter call.
constexpr uintptr_t RVA_NATIVE_WINS_RETURN=0x00504017;
static std::wstring gLastNativeWins;

// V207 SAFE: additional native Profile scalar fields through existing setter.
constexpr uintptr_t RVA_PROFILE_FIGHT_MONEY_PATH=0x028528F8;
constexpr uintptr_t RVA_PROFILE_TOTAL_FIGHT_MONEY_PATH=0x02852908;
constexpr uintptr_t RVA_PROFILE_BATTLE_NUM_PATH=0x02852978;
constexpr uintptr_t RVA_PROFILE_GALLERY_CMP_PATH=0x02852998;
constexpr uintptr_t RVA_PROFILE_STORY_CMP_PATH=0x02852A08;
constexpr uintptr_t RVA_PROFILE_EPISODE_CMP_PATH=0x02852A58;
constexpr uintptr_t RVA_PROFILE_TEKKENPOWER_PATH=0x02852C60;

constexpr uintptr_t RVA_PROFILE_FIGHT_MONEY_RETURN=0x0051F6FC;
constexpr uintptr_t RVA_PROFILE_TOTAL_FIGHT_MONEY_RETURN=0x0051F7BE;
constexpr uintptr_t RVA_PROFILE_BATTLE_NUM_RETURN=0x0051F903;
constexpr uintptr_t RVA_PROFILE_GALLERY_CMP_RETURN=0x0051FA49;
constexpr uintptr_t RVA_PROFILE_STORY_CMP_RETURN=0x0051FC97;
constexpr uintptr_t RVA_PROFILE_EPISODE_CMP_RETURN=0x0051FE60;
constexpr uintptr_t RVA_PROFILE_TEKKENPOWER_RETURN=0x00520639;

// Result screen exact total Fight Money fields through the alternate
// native setter 0x140458250.
constexpr uintptr_t RVA_RESULT_TOTAL_TITLE_PATH=0x02857B80;
constexpr uintptr_t RVA_RESULT_TOTAL_VALUE_PATH=0x02857B90;
constexpr uintptr_t RVA_RESULT_TOTAL_TITLE_SETTER_RETURN=0x0052B42B;
constexpr uintptr_t RVA_RESULT_TOTAL_VALUE_SETTER_RETURN=0x0052B4FD;

using Fn=void(__fastcall*)(
    void* movie,
    const char* path,
    const char* text,
    unsigned char arg4,
    unsigned char arg5,
    int arg6,
    unsigned char arg7,
    unsigned char arg8);

static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static std::wstring gLastSpeech;
static uint64_t gLastGeneration=~0ULL;
static std::wstring gLastCustomizeItem;
static uint64_t gLastCustomizeCountGeneration=~0ULL;
static std::wstring gLastCustomizeMoney;
static std::wstring gLastCustomizePrice;
static uint64_t gLastCustomizePriceGeneration=~0ULL;
static uint64_t gLastCustomizeItemStateGeneration=~0ULL;
static std::wstring gLastSessionHost;
static uint64_t gLastSessionHostGeneration=~0ULL;
static std::wstring gLastRankedPlayer;
static uint64_t gLastRankedPlayerGeneration=~0ULL;
static std::wstring gLastRankedWins;
static uint64_t gLastRankedWinsGeneration=~0ULL;
static std::wstring gLastRankedDisconnect;
static std::wstring gLastRankedMessage2;
static std::wstring gLastBigUnlockMessage2;
static std::wstring gLastBigUnlock2Message2;
static std::wstring gLastBowlPlayerName10Pin;
static std::wstring gLastBowlPlayerNameParty;
static std::wstring gLastRankGaugeExp;
static std::wstring gLastResultRankExp;
static std::wstring gLastCtmModeText,gLastCtmPlayerInfoText,gLastCtmHudText;
static std::wstring gLastCtmFightMoneyText,gLastCtmItemTotal;
static std::wstring gLastProfileFightMoney,gLastProfileTotalFightMoney;
static std::wstring gLastProfileBattleNum,gLastProfileGalleryCmp;
static std::wstring gLastProfileStoryCmp,gLastProfileEpisodeCmp;
static std::wstring gLastProfileTekkenPower;

// V3.10 VERY HUGE: keep legacy shared-setter duplicate caches scoped to the
// actual Scaleform movie that owns the Profile/Bowl family. Exact native
// caller RVAs select the family; unrelated shared-setter traffic cannot reset it.
static BatchOwnerReentry::Table gLegacySetterOwners;
constexpr std::size_t LEGACY_SETTER_PROFILE=0;
constexpr std::size_t LEGACY_SETTER_BOWL=1;

static bool LegacySetterContains(uintptr_t callerRva,const uintptr_t* values,std::size_t count) {
    for(std::size_t i=0;i<count;++i) if(callerRva==values[i]) return true;
    return false;
}

static void ResetLegacyProfileSetterFamily() {
    gLastProfileFightMoney.clear();
    gLastProfileTotalFightMoney.clear();
    gLastProfileBattleNum.clear();
    gLastProfileGalleryCmp.clear();
    gLastProfileStoryCmp.clear();
    gLastProfileEpisodeCmp.clear();
    gLastProfileTekkenPower.clear();
}

static void ResetLegacyBowlSetterFamily() {
    BowlNavigationReader::Reset();
    BowlMenuAccessibility::Reset();
    gLastBowlPlayerName10Pin.clear();
    gLastBowlPlayerNameParty.clear();
    gBowlHudPlayerName.clear();
    gBowlHudUserName.clear();
    gBowlHudFightMoney.clear();
    gLastBowlHudPlayerInfoSpeech.clear();
    gLastBowlPlayerInfoPlayerName.clear();
}

static void BindLegacySetterOwner(uintptr_t callerRva,void* movie) {
    if(!movie) return;
    static const uintptr_t kProfile[]={
        RVA_PROFILE_FIGHT_MONEY_RETURN,RVA_PROFILE_TOTAL_FIGHT_MONEY_RETURN,
        RVA_PROFILE_BATTLE_NUM_RETURN,RVA_PROFILE_GALLERY_CMP_RETURN,
        RVA_PROFILE_STORY_CMP_RETURN,RVA_PROFILE_EPISODE_CMP_RETURN,
        RVA_PROFILE_TEKKENPOWER_RETURN
    };
    static const uintptr_t kBowl[]={
        RVA_BOWL_PLAYER_NAME_10_PIN_RETURN,RVA_BOWL_PLAYER_NAME_PARTY_RETURN,
        RVA_BOWL_HUD_PLAYERNAME_RETURN,RVA_BOWL_HUD_USERNAME_RETURN,
        RVA_BOWL_HUD_FIGHTMONEY_RETURN,RVA_BOWL_PLAYERINFO_PLAYERNAME_RETURN
    };
    const auto owner=reinterpret_cast<std::uintptr_t>(movie);
    if(LegacySetterContains(callerRva,kProfile,sizeof(kProfile)/sizeof(kProfile[0]))) {
        if(gLegacySetterOwners.Changed(LEGACY_SETTER_PROFILE,owner))
            ResetLegacyProfileSetterFamily();
    } else if(LegacySetterContains(callerRva,kBowl,sizeof(kBowl)/sizeof(kBowl[0]))) {
        if(gLegacySetterOwners.Changed(LEGACY_SETTER_BOWL,owner))
            ResetLegacyBowlSetterFamily();
    }
}

void ResetRankedSpeechCache() {
    gLegacySetterOwners.ResetAll();
    BowlNavigationReader::Reset();
    BowlMenuAccessibility::Reset();
    gLastRankedDisconnect.clear();
    gLastRankedMessage2.clear();
    gLastBigUnlockMessage2.clear();
    gLastBigUnlock2Message2.clear();
    gLastBowlPlayerName10Pin.clear();
    gLastBowlPlayerNameParty.clear();
    gBowlHudPlayerName.clear();
    gBowlHudUserName.clear();
    gBowlHudFightMoney.clear();
    gLastBowlHudPlayerInfoSpeech.clear();
    gLastBowlPlayerInfoPlayerName.clear();
    gLastOnlineFightMoney.clear();
    gLastRankGaugeExp.clear();
    gLastResultRankExp.clear();
    gLastCtmModeText.clear();
    gLastCtmPlayerInfoText.clear();
    gLastCtmHudText.clear();
    gLastCtmFightMoneyText.clear();
    gLastCtmItemTotal.clear();
    gLastNativeWins.clear();
    gLastProfileFightMoney.clear();
    gLastProfileTotalFightMoney.clear();
    gLastProfileBattleNum.clear();
    gLastProfileGalleryCmp.clear();
    gLastProfileStoryCmp.clear();
    gLastProfileEpisodeCmp.clear();
    gLastProfileTekkenPower.clear();
    gLastCustomizeItem.clear();
    gLastCustomizeMoney.clear();
    gLastCustomizePrice.clear();
    gLastCustomizeCountGeneration=~0ULL;
    gLastCustomizePriceGeneration=~0ULL;
    gLastCustomizeItemStateGeneration=~0ULL;
    gLastSessionHost.clear();
    gLastSessionHostGeneration=~0ULL;
    gLastRankedPlayer.clear();
    gLastRankedPlayerGeneration=~0ULL;
    gLastRankedWins.clear();
    gLastRankedWinsGeneration=~0ULL;
    gLastResultTotalTitle.clear();
    gLastResultTotalValue.clear();
}
static void __fastcall Detour(
    void* movie,
    const char* path,
    const char* text,
    unsigned char arg4,
    unsigned char arg5,
    int arg6,
    unsigned char arg7,
    unsigned char arg8)
{
    gOriginal(movie,path,text,arg4,arg5,arg6,arg7,arg8);

    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    const char* exactPlayerNamePath=
        reinterpret_cast<const char*>(base+RVA_PLAYERNAME_PATH);

    const char* customizeA=
        reinterpret_cast<const char*>(base+RVA_CUS_ITEM_NAME_A);
    const char* customizeB=
        reinterpret_cast<const char*>(base+RVA_CUS_ITEM_NAME_B);
    const char* customizeC=
        reinterpret_cast<const char*>(base+RVA_CUS_ITEM_NAME_C);
    const char* customizeMoney=
        reinterpret_cast<const char*>(base+RVA_CUS_MONEY);

    uintptr_t caller=(uintptr_t)_ReturnAddress();
    uintptr_t callerRva=(caller>=base)?(caller-base):0;
    if(ReplaySelectAccessibility::HandleText(callerRva,path,text))return;
    if(CharacterSelectSlotSelect::HandleSlotName(callerRva,path,text))return;

    {
        auto confirmation=RoomNameConfirmReader::Capture(callerRva,(uintptr_t)movie,path,T7Loc::ToWide(text?text:""));
        if(!confirmation.empty())T7Speech::SayInterrupt(confirmation.c_str());
    }
    // V3.20.13 SAFE: Online SwfMakuai uses these same $playername_L/R
    // writes for account names. If an opponent character was proven by an
    // existing native Online record reader, announce that cached character
    // once per loading-screen owner and claim the route so account nicknames
    // can never be paired as fighter names by the offline V3.20.9 collector.
    if(callerRva==VersusLoadingReader::RVA_MAKUAI_CHARACTER_NAME_RETURN &&
       movie) {
        if(OnlineVersusLoadingReader::IsMakuaiPlayerNamePath(path)){
            const int side=std::strcmp(path,"$playername_R")==0?1:0;
            OnlineVersusLoadingReader::ObserveDisplayedNickname(
                (uintptr_t)movie,side,(uintptr_t)text,OnlinePlayerText::RawName(text));
        }
        const auto online=OnlineVersusLoadingReader::Capture(
            callerRva,path,reinterpret_cast<std::uintptr_t>(movie),GetTickCount64());
        if(online.handled) {
            if(online.ready) {
                std::wstring speech=T7_TEXT(L"Opponent: ",L"Przeciwnik: ");
                speech+=online.opponent;
                T7Speech::SayInterrupt(speech.c_str());
            }
            return;
        }

        // V3.20.16 SAFE: the direct Makuai helper now covers Offline as well.
        // Suppress the older setter-based offline collector for that same owner
        // so the paced direct pair is never duplicated by the immediate path.
        if(OnlineVersusLoadingReader::IsDirectMakuaiOwner(
               reinterpret_cast<std::uintptr_t>(movie)))
            return;

        // V3.20.9 SAFE fallback: keep the old final localized setter collector
        // for any unexpected Makuai owner that the direct helper did not see.
        const auto pair=VersusLoadingReader::Capture(
            callerRva,reinterpret_cast<std::uintptr_t>(movie),path,T7Loc::ToWide(text));
        if(pair.ready) {
            std::wstring speech=pair.first;
            speech+=T7_TEXT(L" versus ",L" kontra ");
            speech+=pair.second;
            T7Speech::SayInterrupt(speech.c_str());
        }
        return;
    }

    PlayerMatchSessionList::BindLegacyFamilyOwner(callerRva,movie);
    BindLegacySetterOwner(callerRva,movie);
    if(LeaderboardReader::MatchesCaller(callerRva)&&LeaderboardReader::Capture(callerRva,(uintptr_t)movie,path,FocusedUi::Text(text,false),GetTickCount64()))return;
    if(LobbyReader::Capture(callerRva,movie,path,text,false))return;
    if(SessionResults::Capture(callerRva,movie,path,text,false))return;
    // E.1: genuine Player Match Session Room final setter routes.
    if(PlayerMatchSessionRoom::CaptureSetter(callerRva,movie,path,text))return;

    if (StoryAccessibility::HandleText(callerRva,movie,path,text,false) ||
        CustomizationAccessibility::HandleText(callerRva,movie,path,text,false))
        return;

    // V256: final text descriptions use the same page reader.
    if (DescriptionRuntime::Capture(callerRva,movie,path,text,false))
        return;

    if (PlayerMatchSearchOptionsAccessibility::HandleText(
        callerRva,path,text,movie))
        return;

    // V218 SAFE: native left/right option-command panel values.
    if (NativeOptionCommandAccessibility::HandleSetter(
        callerRva,path,text))
        return;

    // Build B: exact final License/EULA body `$license` uses the dedicated
    // lifecycle-aware handler before the generic setter batch.
    if (OptionsLicenseAccessibility::HandleText(callerRva,path,text))
        return;

    // V248 VERY HUGE: current-package-only exact native setter routes.
    if (V248VeryHugeCurrentOnlyAccessibility::HandleText(
        callerRva,path,text,movie))
        return;

    // V244 SAFE VERY HUGE: customization/input/network setter routes.
    if (CustomizationInputHugeAccessibility::HandleText(
        callerRva,path,text,movie))
        return;

    // V243 SAFE VERY HUGE: exact native viewer-help setter routes.
    if (ControllerAndViewerHelpHugeAccessibility::HandleText(
        callerRva,path,text,movie))
        return;

    // V242 SAFE VERY HUGE: online/tournament exact native setter routes.
    if (OnlineTournamentReliabilityBatchAccessibility::HandleText(
        callerRva,path,text,movie))
        return;

    // V241 SAFE VERY HUGE: residual exact native setter fields.
    if (ResidualExactNativeBatchAccessibility::HandleText(
        callerRva,path,text,movie))
        return;

    // V239 SAFE: Profile rank/character statistics values.
    if (ProfileRankListAccessibility::HandleText(
        callerRva,path,text,movie))
        return;

    // V238 SAFE: Playing Stats per-stage native win rates.
    if (PlayingStatsStageAccessibility::HandleText(
        callerRva,path,text,movie))
        return;

    // V237 SAFE: Playing Stats native PanelValue10..16.
    if (PlayingStatsPanelValuesAccessibility::HandleText(
        callerRva,path,text,movie))
        return;

    // V236 SAFE: Player Match Session Room native timer.
    if (PlayerMatchSessionRoomExtraAccessibility::HandleText(
        callerRva,path,text))
        return;

    // V92 SAFE: Create Tournament final native time field.
    if (OnlineTournamentCreateAccessibility::HandleText(
        callerRva,path,text))
        return;

    // V93 SAFE: Tournament Exchange native player-name updates.
    if (OnlineTournamentExchangeAccessibility::HandleText(
        callerRva,path,text))
        return;

    // V102 SAFE: Tournament Obi native setter branch.
    if (OnlineTournamentObiAccessibility::HandleText(
        callerRva,path,text))
        return;

    // V104 SAFE: Tournament bracket native prize-money amount.
    if (OnlineTournamentBracketPrizeAccessibility::HandleText(
        callerRva,path,text))
        return;

    // V187 SAFE: Single/Double tournament native timer.
    if (OnlineTournamentBracketTimerAccessibility::HandleText(
        callerRva,path,text))
        return;

    // V190 SAFE LARGE BUILD: Tournament Session List native row values.
    if (OnlineTournamentSessionListAccessibility::HandleText(
        callerRva,path,text))
        return;

    // V105 SAFE: Tournament bracket native player-name updates.
    if (OnlineTournamentBracketPlayersAccessibility::HandleText(
        callerRva,path,text))
        return;

    // V106 SAFE: Tournament bracket native AcqRoundNum fields.
    if (OnlineTournamentBracketAcqRoundAccessibility::HandleText(
        callerRva,path,text))
        return;

    // V94 SAFE: Player Match -> Create Session native value updates.
    if (PlayerMatchCreateSessionAccessibility::HandleText(
        callerRva,path,text))
        return;

    // V84 SAFE: Tournament Congratulations title + Fight Money.
    if (OnlineTournamentCongratulationsAccessibility::HandleText(
        callerRva,path,text))
        return;

    // V85 SAFE: Tournament Result native result text.
    if (OnlineTournamentResultAccessibility::HandleText(
        callerRva,path,text))
        return;

    // V80 SAFE: Button Mapping native mapped-value cache.
    // This does not speak during the 24-row refresh loop; it only stores
    // Tekken 7's already-rendered localized action text for the row.
    if (ButtonMappingAccessibility::CacheMappedValue(
        callerRva,movie,path,text))
        return;

    // Result screen Fight Money detail rows.
    if (ResultFightMoneyDetails::Handle(
        movie,callerRva,path,text,false))
        return;

    // Result screen: exact TotalTitle/TotalValue through alternate
    // native setter 0x140458250.
    const char* resultTotalTitlePath=
        reinterpret_cast<const char*>(base+RVA_RESULT_TOTAL_TITLE_PATH);
    const char* resultTotalValuePath=
        reinterpret_cast<const char*>(base+RVA_RESULT_TOTAL_VALUE_PATH);

    if (callerRva==RVA_RESULT_TOTAL_TITLE_SETTER_RETURN &&
        path==resultTotalTitlePath && text && *text) {
        BindResultTotalMovie(movie);
        std::wstring title=T7Loc::Resolve(text);
        if (title.empty())
            title=T7Loc::ToWide(text);

        if (!title.empty())
            gLastResultTotalTitle=title;
        return;
    }

    if (callerRva==RVA_RESULT_TOTAL_VALUE_SETTER_RETURN &&
        path==resultTotalValuePath && text && *text) {
        BindResultTotalMovie(movie);
        std::wstring value=T7Loc::ToWide(text);
        if (value.empty())
            return;

        std::wstring speech;
        if (!gLastResultTotalTitle.empty()) {
            speech=gLastResultTotalTitle;
            speech+=L", ";
        }
        speech+=value;

        if (speech!=gLastResultTotalValue) {
            gLastResultTotalValue=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // V207 SAFE: exact native Profile scalar fields.
    {
        const char* fightMoney=
            reinterpret_cast<const char*>(base+RVA_PROFILE_FIGHT_MONEY_PATH);
        const char* totalFightMoney=
            reinterpret_cast<const char*>(base+RVA_PROFILE_TOTAL_FIGHT_MONEY_PATH);
        const char* battleNum=
            reinterpret_cast<const char*>(base+RVA_PROFILE_BATTLE_NUM_PATH);
        const char* galleryCmp=
            reinterpret_cast<const char*>(base+RVA_PROFILE_GALLERY_CMP_PATH);
        const char* storyCmp=
            reinterpret_cast<const char*>(base+RVA_PROFILE_STORY_CMP_PATH);
        const char* episodeCmp=
            reinterpret_cast<const char*>(base+RVA_PROFILE_EPISODE_CMP_PATH);
        const char* tekkenPower=
            reinterpret_cast<const char*>(base+RVA_PROFILE_TEKKENPOWER_PATH);

        std::wstring* last=nullptr;
        const wchar_t* label=nullptr;

        if (callerRva==RVA_PROFILE_FIGHT_MONEY_RETURN && path==fightMoney) {
            last=&gLastProfileFightMoney; label=T7_TEXT(L"Fight Money",L"Pieniądze");
        } else if (callerRva==RVA_PROFILE_TOTAL_FIGHT_MONEY_RETURN && path==totalFightMoney) {
            last=&gLastProfileTotalFightMoney; label=T7_TEXT(L"Total Fight Money earned",L"Profil gracza, łącznie zdobyte pieniądze");
        } else if (callerRva==RVA_PROFILE_BATTLE_NUM_RETURN && path==battleNum) {
            last=&gLastProfileBattleNum; label=T7_TEXT(L"Total battles",L"Profil gracza, łączna liczba walk");
        } else if (callerRva==RVA_PROFILE_GALLERY_CMP_RETURN && path==galleryCmp) {
            last=&gLastProfileGalleryCmp; label=T7_TEXT(L"Gallery completion",L"Profil gracza, ukończenie galerii");
        } else if (callerRva==RVA_PROFILE_STORY_CMP_RETURN && path==storyCmp) {
            last=&gLastProfileStoryCmp; label=T7_TEXT(L"Story completion",L"Profil gracza, ukończenie fabuły");
        } else if (callerRva==RVA_PROFILE_EPISODE_CMP_RETURN && path==episodeCmp) {
            last=&gLastProfileEpisodeCmp; label=T7_TEXT(L"Episode completion",L"Profil gracza, ukończenie epizodów postaci");
        } else if (callerRva==RVA_PROFILE_TEKKENPOWER_RETURN && path==tekkenPower) {
            last=&gLastProfileTekkenPower; label=T7_TEXT(L"Tekken Power",L"Profil gracza, Tekken Power");
        }

        if (last && text && *text) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            if (!value.empty() && value!=*last) {
                *last=value;
                T7Speech::Say(value.c_str());
            }
            return;
        }
    }

    // V206 SAFE: exact Result "$RankExp" field through the existing setter.
    const char* resultRankExpPath=
        reinterpret_cast<const char*>(base+RVA_RESULT_RANK_EXP_PATH);
    if (callerRva==RVA_RESULT_RANK_EXP_RETURN &&
        path==resultRankExpPath && text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastResultRankExp) {
            gLastResultRankExp=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V219 SAFE NEW: exact native $Wins value through existing setter.
    // Screen semantics beyond the native field name are intentionally not guessed.
    if (callerRva==RVA_NATIVE_WINS_RETURN &&
        path && strcmp(path,"$Wins")==0 && text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastNativeWins) {
            gLastNativeWins=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V206 SAFE: Customization overview labels and totals.
    {
        const char* modePath=reinterpret_cast<const char*>(base+RVA_CTM_MODE_TEXT_PATH);
        const char* playerInfoPath=reinterpret_cast<const char*>(base+RVA_CTM_PLAYER_INFO_TEXT_PATH);
        const char* hudPath=reinterpret_cast<const char*>(base+RVA_CTM_HUD_TEXT_PATH);
        const char* moneyPath=reinterpret_cast<const char*>(base+RVA_CTM_FIGHT_MONEY_TEXT_PATH);
        const char* totalPath=reinterpret_cast<const char*>(base+RVA_CTM_ITEM_TOTAL_PATH);

        std::wstring* last=nullptr;
        const wchar_t* label=nullptr;
        if (callerRva==RVA_CTM_MODE_TEXT_RETURN && path==modePath) {
            last=&gLastCtmModeText; label=T7_TEXT(L"Customization, mode",L"Personalizacja, tryb");
        } else if (callerRva==RVA_CTM_PLAYER_INFO_TEXT_RETURN && path==playerInfoPath) {
            last=&gLastCtmPlayerInfoText; label=T7_TEXT(L"Customization, player information",L"Personalizacja, informacje gracza");
        } else if (callerRva==RVA_CTM_HUD_TEXT_RETURN && path==hudPath) {
            last=&gLastCtmHudText; label=L"Customization, HUD";
        } else if (callerRva==RVA_CTM_FIGHT_MONEY_TEXT_RETURN && path==moneyPath) {
            last=&gLastCtmFightMoneyText; label=L"Customization, Fight Money";
        } else if (callerRva==RVA_CTM_ITEM_TOTAL_RETURN && path==totalPath) {
            last=&gLastCtmItemTotal; label=T7_TEXT(L"Customization, item count",L"Personalizacja, liczba elementów");
        }

        if (last && text && *text) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            if (!value.empty() && value!=*last) {
                *last=value;
                T7Speech::Say(value.c_str());
            }
            return;
        }
    }

    // Ranked result Rank Gauge progress text.
    const char* rankGaugeExpPath=
        reinterpret_cast<const char*>(base+RVA_RANK_GAUGE_EXP_PATH);

    if (callerRva==RVA_RANK_GAUGE_EXP_RETURN &&
        path==rankGaugeExpPath) {
        if (!text || !*text)
            return;

        std::wstring value=T7Loc::ToWide(text);
        if (value.empty() || value==gLastRankGaugeExp)
            return;

        gLastRankGaugeExp=value;

        // V214: exact field and caller prove the Result RankPromotion screen.
        T7Speech::Say(value.c_str());
        return;
    }

    // V139 SAFE: native Practice Frame Data numeric/current values.
    // Dynamic paths are $p1_number_N / $p2_number_N. Speech is emitted only
    // after number_4 so one complete player snapshot reaches NVDA.
    if (path && text &&
        (callerRva==PlayerMatchSessionList::RVA_FRAME_NUMBER1_A_RETURN ||
         callerRva==PlayerMatchSessionList::RVA_FRAME_NUMBER2_A_RETURN ||
         callerRva==PlayerMatchSessionList::RVA_FRAME_NUMBER3_A_RETURN ||
         callerRva==PlayerMatchSessionList::RVA_FRAME_NUMBER4_A_RETURN ||
         callerRva==PlayerMatchSessionList::RVA_FRAME_NUMBER1_B_RETURN ||
         callerRva==PlayerMatchSessionList::RVA_FRAME_NUMBER2_B_RETURN ||
         callerRva==PlayerMatchSessionList::RVA_FRAME_NUMBER3_B_RETURN ||
         callerRva==PlayerMatchSessionList::RVA_FRAME_NUMBER4_B_RETURN)) {
        int player=-1, item=-1;
        if (std::strlen(path)==12 &&
            path[0]=='$' && path[1]=='p' &&
            (path[2]=='1' || path[2]=='2') &&
            std::strncmp(path+3,"_number_",8)==0 &&
            path[11]>='1' && path[11]<='4') {
            player=path[2]-'1';
            item=path[11]-'1';
        }

        if (player>=0 && item>=0) {
            std::wstring value=T7Loc::ToWide(text);
            PlayerMatchSessionList::gFrameValues[player][item]=value;

            if (item==3) {
                // V194: identify which native p1/p2 frame-data block is spoken.
                // V2.82: the game already rendered four native labels into
                // $p1_item_N / $p2_item_N. Preserve those labels in speech
                // instead of announcing an ambiguous bare sequence of numbers.
                const std::wstring speech=FrameDataSpeech::Compose(
                    player,
                    PlayerMatchSessionList::gFrameLabels[player],
                    PlayerMatchSessionList::gFrameValues[player],
                    4);

                if (!speech.empty() &&
                    speech!=PlayerMatchSessionList::gLastFrameSpeech[player]) {
                    PlayerMatchSessionList::gLastFrameSpeech[player]=speech;
                    T7Speech::Say(speech.c_str());
                }
            }
            return;
        }
    }

    // V138 SAFE: Practice Counterattack native setup labels.
    // The game has already built the final native text before this setter call.
    if (path && text && *text) {
        auto prcCounterValue=[&]() -> std::wstring {
            return T7Loc::ToWide(text);
        };

        if (callerRva==PlayerMatchSessionList::RVA_PRC_COUNTER_INFO_RETURN &&
            strcmp(path,"$prc_606")==0) {
            PlayerMatchSessionList::gPrcCounterInfo=prcCounterValue();
            PlayerMatchSessionList::gPrcCounterStart1.clear();
            PlayerMatchSessionList::gPrcCounterDifficulty1.clear();
            PlayerMatchSessionList::gPrcCounterStart2.clear();
            return;
        }

        if (callerRva==PlayerMatchSessionList::RVA_PRC_COUNTER_START1_RETURN &&
            strcmp(path,"$cmd_start_1")==0) {
            PlayerMatchSessionList::gPrcCounterStart1=prcCounterValue();
            return;
        }

        if (callerRva==PlayerMatchSessionList::RVA_PRC_COUNTER_DIFFICULTY1_RETURN &&
            strcmp(path,"$set_difficulty_1")==0) {
            PlayerMatchSessionList::gPrcCounterDifficulty1=prcCounterValue();
            return;
        }

        if (callerRva==PlayerMatchSessionList::RVA_PRC_COUNTER_START2_RETURN &&
            strcmp(path,"$cmd_start_2")==0) {
            PlayerMatchSessionList::gPrcCounterStart2=prcCounterValue();
            return;
        }

        if (callerRva==PlayerMatchSessionList::RVA_PRC_COUNTER_DIFFICULTY2_RETURN &&
            strcmp(path,"$set_difficulty_2")==0) {
            std::wstring difficulty2=prcCounterValue();
            std::wstring speech;
            auto append=[&](const std::wstring& part) {
                if (part.empty()) return;
                if (!speech.empty()) speech+=L". ";
                 speech+=part;
            };
            append(PlayerMatchSessionList::gPrcCounterInfo);
            append(PlayerMatchSessionList::gPrcCounterStart1);
            append(PlayerMatchSessionList::gPrcCounterDifficulty1);
            append(PlayerMatchSessionList::gPrcCounterStart2);
            append(difficulty2);

            if (!speech.empty() &&
                speech!=PlayerMatchSessionList::gLastPrcCounterSpeech) {
                PlayerMatchSessionList::gLastPrcCounterSpeech=speech;
                T7Speech::Say(speech.c_str());
            }
            return;
        }
    }

    // V165 SAFE SCREEN BATCH: remaining Leaderboard Stats native values.
    // Cache text_07..text_09 and speak the group when text_10 arrives. This
    // avoids four immediate NVDA interruptions while preserving native field
    // identities instead of inventing semantic labels.
    if (callerRva==PlayerMatchSessionList::RVA_LEADERBOARD_STATS_TEXT07_RETURN &&
        path && strcmp(path,"$text_07")==0 && text && *text) {
        PlayerMatchSessionList::gLeaderboardStatsText07=T7Loc::ToWide(text);
        return;
    }
    if (callerRva==PlayerMatchSessionList::RVA_LEADERBOARD_STATS_TEXT08_RETURN &&
        path && strcmp(path,"$text_08")==0 && text && *text) {
        PlayerMatchSessionList::gLeaderboardStatsText08=T7Loc::ToWide(text);
        return;
    }
    if (callerRva==PlayerMatchSessionList::RVA_LEADERBOARD_STATS_TEXT09_RETURN &&
        path && strcmp(path,"$text_09")==0 && text && *text) {
        PlayerMatchSessionList::gLeaderboardStatsText09=T7Loc::ToWide(text);
        return;
    }
    if (callerRva==PlayerMatchSessionList::RVA_LEADERBOARD_STATS_TEXT10_RETURN &&
        path && strcmp(path,"$text_10")==0 && text && *text) {
        PlayerMatchSessionList::gLeaderboardStatsText10=T7Loc::ToWide(text);

        std::wstring speech;
        auto appendField=[&](const wchar_t* name,const std::wstring& value) {
            if (value.empty()) return;
            if (!speech.empty()) speech+=L". ";
            speech+=value;
        };
        appendField(T7_TEXT(L"Stat 7",L"Statystyka 7"),PlayerMatchSessionList::gLeaderboardStatsText07);
        appendField(T7_TEXT(L"Stat 8",L"Statystyka 8"),PlayerMatchSessionList::gLeaderboardStatsText08);
        appendField(T7_TEXT(L"Stat 9",L"Statystyka 9"),PlayerMatchSessionList::gLeaderboardStatsText09);
        appendField(T7_TEXT(L"Stat 10",L"Statystyka 10"),PlayerMatchSessionList::gLeaderboardStatsText10);

        if (!speech.empty() &&
            speech!=PlayerMatchSessionList::gLastLeaderboardStatsExtraSpeech) {
            PlayerMatchSessionList::gLastLeaderboardStatsExtraSpeech=speech;
            T7Speech::Say(speech.c_str());
        }
        return;
    }

    // V155 SAFE: additional native Leaderboard Stats values.
    if (callerRva==PlayerMatchSessionList::RVA_LEADERBOARD_STATS_TEXT04_RETURN &&
        path && strcmp(path,"$text_04")==0 && text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=PlayerMatchSessionList::gLastLeaderboardStatsText04) {
            PlayerMatchSessionList::gLastLeaderboardStatsText04=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }
    if (callerRva==PlayerMatchSessionList::RVA_LEADERBOARD_STATS_TEXT06_RETURN &&
        path && strcmp(path,"$text_06")==0 && text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=PlayerMatchSessionList::gLastLeaderboardStatsText06) {
            PlayerMatchSessionList::gLastLeaderboardStatsText06=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }
    if (callerRva==PlayerMatchSessionList::RVA_LEADERBOARD_STATS_TEXT11_RETURN &&
        path && strcmp(path,"$text_11")==0 && text && *text) {
        // Native semantics at this exact writer are proven by the game format:
        // win:%u lose:%u.  V234 gives those two values explicit English labels.
        unsigned int wins=0;
        unsigned int losses=0;
        if (sscanf_s(text,"win:%u lose:%u",&wins,&losses)==2) {
            std::wstring value=T7_TEXT(L"Wins, ",L"Wygrane, ");
            value+=std::to_wstring(wins);
            value+=T7_TEXT(L", Losses, ",L", Przegrane, ");
            value+=std::to_wstring(losses);

            if (value!=PlayerMatchSessionList::gLastLeaderboardStatsText11) {
                PlayerMatchSessionList::gLastLeaderboardStatsText11=value;
                T7Speech::Say(value.c_str());
            }
        } else {
            std::wstring value=T7Loc::ToWide(text);
            if (!value.empty() && value!=PlayerMatchSessionList::gLastLeaderboardStatsText11) {
                PlayerMatchSessionList::gLastLeaderboardStatsText11=value;
                T7Speech::Say(value.c_str());
            }
        }
        return;
    }

    // V154 SAFE: SW_UI_Leaderboard_Stats selected-player identity.
    if (callerRva==PlayerMatchSessionList::RVA_LEADERBOARD_STATS_PLAYER_RETURN &&
        path && strcmp(path,"$playerName")==0 &&
        text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=PlayerMatchSessionList::gLastLeaderboardStatsPlayer) {
            PlayerMatchSessionList::gLastLeaderboardStatsPlayer=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V154 SAFE: first native formatted statistic in Leaderboard Stats.
    if (callerRva==PlayerMatchSessionList::RVA_LEADERBOARD_STATS_TEXT01_RETURN &&
        path && strcmp(path,"$text_01")==0 &&
        text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=PlayerMatchSessionList::gLastLeaderboardStatsText01) {
            PlayerMatchSessionList::gLastLeaderboardStatsText01=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V153 SAFE: SW_UI_ChapterTitle native chapter number.
    if (callerRva==PlayerMatchSessionList::RVA_CHAPTER_TITLE_NUMBER_RETURN &&
        path && strcmp(path,"$chapter_num")==0 &&
        text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=PlayerMatchSessionList::gLastChapterNumberSpeech) {
            PlayerMatchSessionList::gLastChapterNumberSpeech=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V151 SAFE: JukeBox actual playlist name.
    if (callerRva==PlayerMatchSessionList::RVA_JUKEBOX_NAME_RETURN &&
        path && strcmp(path,"$name_playlist")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty()) value=T7Loc::ToWide(text);
        if (!value.empty() && value!=PlayerMatchSessionList::gLastJukeBoxName) {
            PlayerMatchSessionList::gLastJukeBoxName=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V150 SAFE: SW_UI_Profile actual play-time value.
    if (callerRva==PlayerMatchSessionList::RVA_PROFILE_PLAY_TIME_RETURN &&
        path && strcmp(path,"$play_time")==0 &&
        text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty()) {
            std::wstring speech=value;
            if (speech!=PlayerMatchSessionList::gLastProfilePlayTimeSpeech) {
                PlayerMatchSessionList::gLastProfilePlayTimeSpeech=speech;
                T7Speech::Say(speech.c_str());
            }
        }
        return;
    }

    // V146 SAFE: native Story Mode episode prologue text.
    if (path && text &&
        (callerRva==PlayerMatchSessionList::RVA_STORY_PROLOGUE_INIT_RETURN ||
         callerRva==PlayerMatchSessionList::RVA_STORY_PROLOGUE_UPDATE_RETURN) &&
        strcmp(path,"$prologue_text")==0) {
        std::wstring value=T7Loc::ToWide(text);
        if (value.empty()) {
            PlayerMatchSessionList::gLastStoryPrologueSpeech.clear();
            return;
        }
        if (value!=PlayerMatchSessionList::gLastStoryPrologueSpeech) {
            PlayerMatchSessionList::gLastStoryPrologueSpeech=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V145 SAFE: SW_UI_InformationBar final/native text writes.
    if (callerRva==PlayerMatchSessionList::RVA_INFOBAR_SETTER_RETURN &&
        path && text &&
        (strcmp(path,"$InfoText0")==0 ||
         strcmp(path,"$InfoText1")==0 ||
         strcmp(path,"$InfoText2")==0)) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() &&
            value!=PlayerMatchSessionList::gLastInformationBarSpeech) {
            PlayerMatchSessionList::gLastInformationBarSpeech=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V207 SAFE: native Playing Stats left/right titles.
    if (path && text && *text) {
        const char* titleL=
            reinterpret_cast<const char*>(base+PlayerMatchSessionList::RVA_PLAYINGSTATS_TITLE_L_PATH);
        const char* titleR=
            reinterpret_cast<const char*>(base+PlayerMatchSessionList::RVA_PLAYINGSTATS_TITLE_R_PATH);

        std::wstring* last=nullptr;
        const wchar_t* label=nullptr;
        if (callerRva==PlayerMatchSessionList::RVA_PLAYINGSTATS_TITLE_L_RETURN && path==titleL) {
            last=&PlayerMatchSessionList::gLastPlayingStatsTitleL;
            label=T7_TEXT(L"Playing Stats, left",L"Statystyki gry, lewy panel");
        } else if (callerRva==PlayerMatchSessionList::RVA_PLAYINGSTATS_TITLE_R_RETURN && path==titleR) {
            last=&PlayerMatchSessionList::gLastPlayingStatsTitleR;
            label=T7_TEXT(L"Playing Stats, right",L"Statystyki gry, prawy panel");
        }

        if (last) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            if (!value.empty() && value!=*last) {
                *last=value;
                T7Speech::Say(value.c_str());
            }
            return;
        }
    }

    // V207 SAFE: Profile's three exact native character-name fields.
    if (path && text && *text) {
        const char* c1=reinterpret_cast<const char*>(base+PlayerMatchSessionList::RVA_PROFILE_CHARA_NAME1_PATH);
        const char* c2=reinterpret_cast<const char*>(base+PlayerMatchSessionList::RVA_PROFILE_CHARA_NAME2_PATH);
        const char* c3=reinterpret_cast<const char*>(base+PlayerMatchSessionList::RVA_PROFILE_CHARA_NAME3_PATH);

        std::wstring* last=nullptr;
        int slot=0;
        if (callerRva==PlayerMatchSessionList::RVA_PROFILE_CHARA_NAME1_RETURN && path==c1) {
            last=&PlayerMatchSessionList::gLastProfileCharaName1; slot=1;
        } else if (callerRva==PlayerMatchSessionList::RVA_PROFILE_CHARA_NAME2_RETURN && path==c2) {
            last=&PlayerMatchSessionList::gLastProfileCharaName2; slot=2;
        } else if (callerRva==PlayerMatchSessionList::RVA_PROFILE_CHARA_NAME3_RETURN && path==c3) {
            last=&PlayerMatchSessionList::gLastProfileCharaName3; slot=3;
        }

        if (last) {
            std::wstring value=T7Loc::Resolve(text);
            if (value.empty()) value=T7Loc::ToWide(text);
            if (!value.empty() && value!=*last) {
                *last=value;
                T7Speech::Say(value.c_str());
            }
            return;
        }
    }

    // V143 SAFE: native Playing Stats displayed values.
    if (path && text) {
        const std::wstring* label=nullptr;
        bool match=false;

        if (callerRva==PlayerMatchSessionList::RVA_PLAYINGSTATS_CHARACTER_VALUE_RETURN &&
            (strcmp(path,"$Character_WinRate_Num_L")==0 ||
             strcmp(path,"$Character_WinRate_Num_R")==0)) {
            label=&PlayerMatchSessionList::gPlayingStatsCharacterLabel;
            match=true;
        } else if (callerRva==PlayerMatchSessionList::RVA_PLAYINGSTATS_STAGE_VALUE_RETURN &&
                   (strcmp(path,"$Stage_WinRate_Num_L")==0 ||
                    strcmp(path,"$Stage_WinRate_Num_R")==0)) {
            label=&PlayerMatchSessionList::gPlayingStatsStageLabel;
            match=true;
        } else if (callerRva==PlayerMatchSessionList::RVA_PLAYINGSTATS_WORLD_VALUE_RETURN &&
                   (strcmp(path,"$World_WinRate_Num_L")==0 ||
                    strcmp(path,"$World_WinRate_Num_R")==0)) {
            label=&PlayerMatchSessionList::gPlayingStatsWorldLabel;
            match=true;
        }

        if (match) {
            std::wstring value=T7Loc::ToWide(text);
            if (!value.empty()) {
                std::wstring speech=value;

                if (speech!=PlayerMatchSessionList::gLastPlayingStatsSpeech) {
                    PlayerMatchSessionList::gLastPlayingStatsSpeech=speech;
                    T7Speech::Say(speech.c_str());
                }
            }
            return;
        }
    }

    // V194 SAFE LARGE BUILD: readable native Practice command/counter-attack values.
    // Same V176 proven callers and exact native fields; no new hook.
    if (path && text) {
        bool matched=false;
        for (uintptr_t r : PlayerMatchSessionList::RVA_PRACTICE_COMMAND_SETTER_RETURNS) {
            if (callerRva==r) { matched=true; break; }
        }

        if (matched && *text) {
            const wchar_t* label=nullptr;
            if (strcmp(path,"$command")==0) label=T7_TEXT(L"Command",L"Ruch");
            else if (strcmp(path,"$cmd_counter_attack_l")==0) label=T7_TEXT(L"Counterattack",L"Kontratak");
            else if (strcmp(path,"$cmd_tips")==0) label=T7_TEXT(L"Tip",L"Wskazówka");
            else if (strcmp(path,"$damage_cmd")==0) label=T7_TEXT(L"Command damage",L"Obrażenia ruchu");
            else if (strcmp(path,"$mark_cmd")==0) label=T7_TEXT(L"Command marker",L"Znacznik ruchu");
            else if (strcmp(path,"$command_num")==0) label=T7_TEXT(L"Command number",L"Numer ruchu");

            if (label) {
                std::wstring value=T7Loc::Resolve(text);
                if (value.empty()) value=T7Loc::ToWide(text);
                if (!value.empty()) {
                    std::wstring speech=value;
                    if (speech!=PlayerMatchSessionList::gLastPracticeCommandSpeech) {
                        PlayerMatchSessionList::gLastPracticeCommandSpeech=speech;
                        T7Speech::Say(speech.c_str());
                    }
                }
                return;
            }
        }
    }

    // V194 SAFE LARGE BUILD: coherent SW_UI_AttackData summary.
    // The EXE proves five exact native field families, each formatted with %s
    // ($TotalDamage_%s, $MaxComboDamage_%s, $Damage_%s, $HitCombo_%s,
    //  $ComboDamage_%s).  V194 translates only those proven field identities
    // into accessibility labels and groups L/R values to avoid NVDA spam.
    if (path && text) {
        bool attackReturn=false;
        for (uintptr_t r : PlayerMatchSessionList::RVA_ATTACKDATA_VALUE_RETURNS) {
            if (callerRva==r) { attackReturn=true; break; }
        }

        if (attackReturn) {
            static const char* kPrefixes[5] = {
                "$TotalDamage_", "$MaxComboDamage_", "$Damage_",
                "$HitCombo_", "$ComboDamage_"
            };
            int metric=-1;
            const char* suffix=nullptr;
            for (int i=0;i<5;i++) {
                size_t n=std::strlen(kPrefixes[i]);
                if (std::strncmp(path,kPrefixes[i],n)==0 &&
                    std::strstr(path,"_Glow")==nullptr) {
                    metric=i; suffix=path+n; break;
                }
            }

            int side=-1;
            if (suffix && strcmp(suffix,"L")==0) side=0;
            else if (suffix && strcmp(suffix,"R")==0) side=1;

            if (metric>=0 && side>=0) {
                std::wstring value=T7Loc::ToWide(text);
                PlayerMatchSessionList::gAttackDataValues[side][metric]=value;

                // V2.83: ComboDamage is the final proven metric family. Speak one
                // coherent snapshot there, but preserve the native Attack Data labels
                // instead of announcing an ambiguous bare sequence of numbers.
                // SW_UI_AttackData setup 0x0044D500 loads prc_573..prc_577 in
                // the same proven order as the five native path families above.
                if (metric==4 && !value.empty()) {
                    static const char* kLabelKeys[5] = {
                        "prc_573", "prc_574", "prc_575", "prc_576", "prc_577"
                    };
                    static const wchar_t* kFallbackLabels[5] = {
                        T7_TEXT(L"total damage",L"całkowite obrażenia"),
                        T7_TEXT(L"max combo damage",L"maksymalne obrażenia kombo"),
                        T7_TEXT(L"damage",L"obrażenia"),
                        T7_TEXT(L"hits",L"liczba trafień"),
                        T7_TEXT(L"combo damage",L"obrażenia kombo")
                    };
                    std::wstring labels[5];
                    for (int i=0;i<5;i++) {
                        labels[i]=T7Loc::Resolve(kLabelKeys[i]);
                        if (labels[i].empty()) labels[i]=kFallbackLabels[i];
                    }
                    const std::wstring speech=AttackDataSummarySpeech::Compose(
                        side, labels, PlayerMatchSessionList::gAttackDataValues[side], 5);
                    if (!speech.empty() &&
                        speech!=PlayerMatchSessionList::gAttackDataLastSummary[side]) {
                        PlayerMatchSessionList::gAttackDataLastSummary[side]=speech;
                        PlayerMatchSessionList::gLastAttackDataSpeech=speech;
                        T7Speech::Say(speech.c_str());
                    }
                }
                return;
            }
        }
    }

    // V141 SAFE: live native confirmation text entered in
    // SW_UI_Dialog_InputText. Use only the game's real $ConfirmInputText
    // buffers sent to the already-hooked shared setter.
    if (path &&
        (callerRva==PlayerMatchSessionList::RVA_CONFIRM_INPUTTEXT_LIVE_A_RETURN ||
         callerRva==PlayerMatchSessionList::RVA_CONFIRM_INPUTTEXT_LIVE_B_RETURN ||
         callerRva==PlayerMatchSessionList::RVA_CONFIRM_INPUTTEXT_LIVE_C_RETURN) &&
        strcmp(path,"$ConfirmInputText")==0 &&
        text) {
        std::wstring value=T7Loc::ToWide(text);
        if (value!=PlayerMatchSessionList::gLastConfirmInputTextLiveValue) {
            PlayerMatchSessionList::gLastConfirmInputTextLiveValue=value;
            if (!value.empty()) {
                T7Speech::Say(value.c_str());
            }
        }
        return;
    }

    // V174 SAFE: SW_UI_ChatWindow live native input.
    // This is the game-built current chat string sent through the existing
    // shared setter. The separate empty/reset branch is intentionally ignored.
    if (callerRva==PlayerMatchSessionList::RVA_CHATWINDOW_LIVE_INPUT_RETURN &&
        path && strcmp(path,"$input")==0 &&
        text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() &&
            value!=PlayerMatchSessionList::gLastChatWindowInput) {
            PlayerMatchSessionList::gLastChatWindowInput=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V132 SAFE: live native text entered in SW_UI_Dialog_InputText.
    if (callerRva==PlayerMatchSessionList::RVA_INPUTTEXT_LIVE_TEXT_SETTER_RETURN &&
        path && strcmp(path,"$InputText")==0 &&
        text) {
        std::wstring value=T7Loc::ToWide(text);

        // Speak only a real changed non-empty native value. Empty writes are
        // retained in the cache but not given an invented replacement label.
        if (value!=PlayerMatchSessionList::gLastInputTextLiveValue) {
            PlayerMatchSessionList::gLastInputTextLiveValue=value;
            if (!value.empty()) {
                T7Speech::Say(value.c_str());
            }
        }
        return;
    }

    // V130 SAFE: SW_UI_Dialog_Steam native dynamic "$message" refresh.
    if (callerRva==PlayerMatchSessionList::RVA_DIALOG_STEAM_MESSAGE_SETTER_RETURN &&
        path && strcmp(path,"$message")==0 &&
        text && *text) {
        std::wstring value=T7Loc::Resolve(text);
        if (value.empty())
            value=T7Loc::ToWide(text);

        if (!value.empty() &&
            value!=PlayerMatchSessionList::gLastSteamDialogMessage) {
            PlayerMatchSessionList::gLastSteamDialogMessage=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V114 SAFE: Ranked Match Challenger native "$Message2".
    // The game itself resolves rnkm_msg_062 before calling this shared
    // setter, so speak the final native text exactly as supplied.
    const char* rankedMessage2Path=
        reinterpret_cast<const char*>(
            base+RVA_RANKED_CHALLENGER_MESSAGE2_PATH);

    if ((callerRva==RVA_RANKED_CHALLENGER_MESSAGE2_RETURN ||
         callerRva==RVA_RANKED_CHALLENGER_MESSAGE2_REFRESH_RETURN) &&
        path==rankedMessage2Path) {
        if (!text || !*text)
            return;

        std::wstring value=T7Loc::ToWide(text);
        if (value.empty() || value==gLastRankedMessage2)
            return;

        gLastRankedMessage2=value;
        T7Speech::Say(value.c_str());
        return;
    }

    // V179 SAFE LARGE BUILD: Ultimate Tekken Bowl HUD/player-info block.
    if (callerRva==RVA_BOWL_HUD_PLAYERNAME_RETURN &&
        path && strcmp(path,"$PlayerName")==0 &&
        text && *text) {
        gBowlHudPlayerName=T7Loc::ToWide(text);
        return;
    }

    if (callerRva==RVA_BOWL_HUD_USERNAME_RETURN &&
        path && strcmp(path,"$UserName")==0 &&
        text && *text) {
        gBowlHudUserName=T7Loc::ToWide(text);
        return;
    }

    if (callerRva==RVA_BOWL_HUD_FIGHTMONEY_RETURN &&
        path && strcmp(path,"$FightMoney")==0 &&
        text && *text) {
        gBowlHudFightMoney=T7Loc::ToWide(text);

        std::wstring speech;
        auto append=[&](const wchar_t* label,const std::wstring& value) {
            if (value.empty()) return;
            if (!speech.empty()) speech+=L". ";
            
            speech+=value;
        };
        append(T7_TEXT(L"Player",L"Gracz"),gBowlHudPlayerName);
        append(T7_TEXT(L"User",L"Użytkownik"),gBowlHudUserName);
        append(T7_TEXT(L"Fight Money",L"Pieniądze"),gBowlHudFightMoney);

        if (!speech.empty() && speech!=gLastBowlHudPlayerInfoSpeech) {
            gLastBowlHudPlayerInfoSpeech=speech;
            BowlNavigationReader::Put(speech,true,GetTickCount64());
        }
        return;
    }

    // V179 SAFE: another Bowl player-info screen writes native `$PlayerName`.
    if (callerRva==RVA_BOWL_PLAYERINFO_PLAYERNAME_RETURN &&
        path && strcmp(path,"$PlayerName")==0 &&
        text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastBowlPlayerInfoPlayerName) {
            gLastBowlPlayerInfoPlayerName=value;
            BowlNavigationReader::Put(value,true,GetTickCount64());
        }
        return;
    }

    // V179 SAFE: online native Fight Money field.
    if (callerRva==RVA_ONLINE_FIGHTMONEY_RETURN &&
        path && strcmp(path,"$FightMoney")==0 &&
        text && *text) {
        std::wstring value=T7Loc::ToWide(text);
        if (!value.empty() && value!=gLastOnlineFightMoney) {
            gLastOnlineFightMoney=value;
            T7Speech::Say(value.c_str());
        }
        return;
    }

    // V122 SAFE: Ultimate Tekken Bowl native player-name fields.
    const char* bowlPlayerName10PinPath=
        reinterpret_cast<const char*>(base+RVA_BOWL_PLAYER_NAME_10_PIN_PATH);
    const char* bowlPlayerNamePartyPath=
        reinterpret_cast<const char*>(base+RVA_BOWL_PLAYER_NAME_PARTY_PATH);

    if (callerRva==RVA_BOWL_PLAYER_NAME_10_PIN_RETURN &&
        path==bowlPlayerName10PinPath) {
        if (!text || !*text)
            return;

        std::wstring value=T7Loc::ToWide(text);
        if (value.empty() || value==gLastBowlPlayerName10Pin)
            return;

        gLastBowlPlayerName10Pin=value;
        BowlNavigationReader::Put(value,true,GetTickCount64());
        return;
    }

    if (callerRva==RVA_BOWL_PLAYER_NAME_PARTY_RETURN &&
        path==bowlPlayerNamePartyPath) {
        if (!text || !*text)
            return;

        std::wstring value=T7Loc::ToWide(text);
        if (value.empty() || value==gLastBowlPlayerNameParty)
            return;

        gLastBowlPlayerNameParty=value;
        BowlNavigationReader::Put(value,true,GetTickCount64());
        return;
    }

    // V119 SAFE: second big unlock-window native dynamic second message.
    const char* bigUnlock2Message2Path=
        reinterpret_cast<const char*>(base+RVA_BIG_UNLOCK2_MESSAGE2_PATH);

    if (callerRva==RVA_BIG_UNLOCK2_MESSAGE2_RETURN &&
        path==bigUnlock2Message2Path) {
        if (!text || !*text)
            return;

        std::wstring value=T7Loc::ToWide(text);
        if (value.empty() || value==gLastBigUnlock2Message2)
            return;

        gLastBigUnlock2Message2=value;
        T7Speech::Say(value.c_str());
        return;
    }

    // V118 SAFE: big unlock-window native dynamic second message.
    const char* bigUnlockMessage2Path=
        reinterpret_cast<const char*>(base+RVA_BIG_UNLOCK_MESSAGE2_PATH);

    if (callerRva==RVA_BIG_UNLOCK_MESSAGE2_RETURN &&
        path==bigUnlockMessage2Path) {
        if (!text || !*text)
            return;

        std::wstring value=T7Loc::ToWide(text);
        if (value.empty() || value==gLastBigUnlockMessage2)
            return;

        gLastBigUnlockMessage2=value;
        T7Speech::Say(value.c_str());
        return;
    }

    // Ranked Match Challenger disconnect field. Single challenger;
    // exact path pointer identity plus exact caller.
    const char* rankedDisconnectPath=
        reinterpret_cast<const char*>(
            base+RVA_RANKED_CHALLENGER_DISCONNECT_PATH);

    if (callerRva==RVA_RANKED_CHALLENGER_DISCONNECT_RETURN &&
        path==rankedDisconnectPath) {
        if (!text || !*text)
            return;

        std::wstring value=T7Loc::ToWide(text);
        if (value.empty() || value==gLastRankedDisconnect)
            return;

        gLastRankedDisconnect=value;

        T7Speech::Say(value.c_str());
        return;
    }

    // Ranked Match MatchList: exact selected opponent win text.
    if (callerRva==RVA_PM_ROOM_WINTEXT_RETURN &&
        RankedMatchListAccessibility::IsSelectedWinPath(path)) {
        if (!text || !*text)
            return;

        std::wstring wins=T7Loc::ToWide(text);
        if (wins.empty())
            return;

        uint64_t generation=RankedMatchListAccessibility::Generation();
        if (wins==gLastRankedWins &&
            generation==gLastRankedWinsGeneration)
            return;

        gLastRankedWins=wins;
        gLastRankedWinsGeneration=generation;

        std::wstring speech;
        speech+=wins;
        T7Speech::Say(speech.c_str());
        return;
    }

    // Ranked Match MatchList: exact selected opponent/player name.
    if (callerRva==RVA_PM_ROOM_PLAYERNAME_RETURN &&
        RankedMatchListAccessibility::IsSelectedPlayerNamePath(path)) {
        if (!text || !*text)
            return;

        std::wstring player=T7Loc::ToWide(text);
        if (player.empty())
            return;

        uint64_t generation=RankedMatchListAccessibility::Generation();
        if (player==gLastRankedPlayer &&
            generation==gLastRankedPlayerGeneration)
            return;

        gLastRankedPlayer=player;
        gLastRankedPlayerGeneration=generation;

        std::wstring speech;
        speech+=player;
        NavigationContext::Append(speech,RankedMatchListAccessibility::SelectedPanel(),10);

        T7Speech::Say(speech.c_str());
        return;
    }

    // Player Match Session List: exact selected host/player name.
    if (callerRva==RVA_PM_SESSION_HOST_RETURN &&
        PlayerMatchSessionList::IsSelectedHostPath(path)) {
        if (!text || !*text)
            return;

        std::wstring host=T7Loc::ToWide(text);
        if (host.empty())
            return;

        uint64_t generation=PlayerMatchSessionList::Generation();
        if (host==gLastSessionHost &&
            generation==gLastSessionHostGeneration)
            return;

        gLastSessionHost=host;
        gLastSessionHostGeneration=generation;

        std::wstring speech;
        speech+=host;
        NavigationContext::Append(speech,PlayerMatchSessionList::SelectedPanel(),11);
        T7Speech::Say(speech.c_str());
        return;
    }

    // Character Customize item price.
    // The path itself is dynamically formatted as "$price_%02d",
    // so this uses the exact native call-site identity instead of
    // guessing from the string contents.
    if (callerRva==RVA_CUS_PRICE_SETTER_RETURN &&
        CharacterCustomizeSelectedItem::IsSelectedPricePath(path)) {
        if (!text || !*text)
            return;

        std::wstring price=T7Loc::ToWide(text);
        if (price.empty())
            return;

        uint64_t generation=
            CharacterCustomizeSelectedItem::Generation();

        std::wstring speech;
        speech+=price;
        speech+=CharacterCustomizeSelectedItem::StateSuffix();

        if (speech==gLastCustomizePrice &&
            generation==gLastCustomizePriceGeneration)
            return;

        gLastCustomizePrice=price;
        gLastCustomizePriceGeneration=generation;
        T7Speech::Say(speech.c_str());
        return;
    }

    // Character Customize money. Native code prepares the final
    // currency string and sends it to the exact "$money" resource.
    if (path==customizeMoney) {
        if (!text || !*text)
            return;

        std::wstring money=T7Loc::ToWide(text);
        if (money.empty() || money==gLastCustomizeMoney)
            return;

        gLastCustomizeMoney=money;
        std::wstring speech;
        speech+=money;
        T7Speech::Say(speech.c_str());
        return;
    }

    // Character Customize: these exact resource identities are the
    // "$item_name" paths that native Character Customize sends to
    // 0x140458250 with R8 pointing at the prepared item text.
    if (path==customizeA || path==customizeB || path==customizeC) {
        if (!text || !*text)
            return;

        std::wstring item=T7Loc::ToWide(text);
        if (item.empty())
            return;

        uint64_t countGeneration=
            CharacterCustomizeItemCount::Generation();

        std::wstring speech;
        speech+=item;
        speech+=CharacterCustomizeItemCount::Suffix();
        speech+=CharacterCustomizeSelectedItem::StateSuffix();

        uint64_t stateGeneration=
            CharacterCustomizeSelectedItem::Generation();

        if (speech==gLastCustomizeItem &&
            countGeneration==gLastCustomizeCountGeneration &&
            stateGeneration==gLastCustomizeItemStateGeneration)
            return;

        gLastCustomizeItem=speech;
        gLastCustomizeCountGeneration=countGeneration;
        gLastCustomizeItemStateGeneration=stateGeneration;
        T7Speech::Say(speech.c_str());
        return;
    }

    // Player Information: use pointer identity, not merely
    // "$PlayerName" string equality.
    if (path!=exactPlayerNamePath || !text || !*text)
        return;

    std::wstring name=T7Loc::ToWide(text);
    if (name.empty())
        return;

    std::wstring speech;
    speech+=name;

    std::wstring rank=RankInformation::NameFor(RankInformation::RankId());
    if (!rank.empty()) {
        if (!speech.empty()) speech+=L", ";
        speech+=rank;
    }

    std::wstring offline=
        RankInformation::NameFor(RankInformation::OfflineRankId());
    if (!offline.empty()) {
        if (!speech.empty()) speech+=L", ";
        speech+=offline;
    }

    uint64_t generation=RankInformation::Generation();
    if (speech==gLastSpeech && generation==gLastGeneration)
        return;

    gLastSpeech=speech;
    gLastGeneration=generation;
    T7Speech::Say(speech.c_str());
}

static bool Install() {
    // VA 0x140458250. First 15 bytes are three complete MOV instructions.
    static const BYTE expected[15]={
        0x48,0x89,0x5C,0x24,0x08,
        0x48,0x89,0x6C,0x24,0x10,
        0x48,0x89,0x74,0x24,0x18
    };

    if (!Patch::Install(
        gHook,RVA_TEXT_SETTER,(void*)&Detour,expected,15))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// Character Customization categories / parts — exact native map
// ============================================================
namespace CharacterCustomizeCategory {

constexpr uintptr_t RVA_HOOK=0x00472310;
constexpr uintptr_t RVA_TABLE=0x0343D5F0;

using Fn=void(__fastcall*)(void* self,int index);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;
static int gLastIndex=-999;
static std::wstring gLastText;

static const char* KeyFor(int index) {
    if (index<0 || index>=20)
        return nullptr;

    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    auto table=reinterpret_cast<const char* const*>(base+RVA_TABLE);
    return table[index];
}

static void __fastcall Detour(void* self,int index) {
    gOriginal(self,index);
    if (!self) return;

    const char* key=KeyFor(index);
    if (!key || !*key)
        return;

    std::wstring text=T7Loc::Resolve(key);
    if (text.empty())
        text=T7Loc::ToWide(key);
    if (text.empty())
        return;
    NavigationContext::Append(text,index,20);

    if (index==gLastIndex && text==gLastText)
        return;

    gLastIndex=index;
    gLastText=text;
    T7Speech::Say(text.c_str());
}

static bool Install() {
    // VA 0x140472310, 16 complete bytes:
    // mov [rsp+8],rbx
    // push rdi
    // sub rsp,30h
    // movsxd rax,edx
    // mov rdi,rcx
    static const BYTE expected[16]={
        0x48,0x89,0x5C,0x24,0x08,
        0x57,
        0x48,0x83,0xEC,0x30,
        0x48,0x63,0xC2,
        0x48,0x8B,0xF9
    };

    if (!Patch::Install(
        gHook,RVA_HOOK,(void*)&Detour,expected,16))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// Character Customization character select — exact fighter-name resolver
// ============================================================
namespace CharacterCustomizeCharacterSelect {

constexpr uintptr_t RVA_FIGHTER_NAME_RESOLVER=0x0031E480;
constexpr uintptr_t CALLER_CUSTOMIZE_CHARACTER_NAME=0x00472DFF;

using Fn=const char*(__fastcall*)(void* manager,int fighterId);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;

static int gLastFighterId=-999;
static std::wstring gLastName;

static const char* __fastcall Detour(void* manager,int fighterId) {
    const char* key=gOriginal(manager,fighterId);

    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    uintptr_t caller=(uintptr_t)_ReturnAddress();
    uintptr_t callerRva=(caller>=base)?(caller-base):0;

    // Only the exact Character Customize call that immediately fills
    // "$chara_name_%02d" is accepted.
    if (callerRva!=CALLER_CUSTOMIZE_CHARACTER_NAME)
        return key;

    if (!key || !*key)
        return key;

    std::wstring name=T7Loc::Resolve(key);
    if (name.empty())
        name=T7Loc::ToWide(key);
    if (name.empty())
        return key;

    // V3.10.1 regression fix: this exact call is the native batch that fills
    // `$chara_name_%02d`.  Speaking here reads the roster during population
    // and can repeat on redraw.  The already-existing CustomizationAccessibility
    // cache + native cursor events speak only the actually selected fighter.
    gLastFighterId=fighterId;
    gLastName=name;
    return key;
}

static bool Install() {
    // VA 0x14031E480
    // First 14 bytes are complete instructions:
    //   mov [rsp+8],rbx
    //   push rdi
    //   sub rsp,20h
    //   mov ebx,edx
    //   xor edx,edx
    static const BYTE expected[14]={
        0x48,0x89,0x5C,0x24,0x08,
        0x57,
        0x48,0x83,0xEC,0x20,
        0x8B,0xDA,
        0x33,0xD2
    };

    if (!Patch::Install(
        gHook,RVA_FIGHTER_NAME_RESOLVER,(void*)&Detour,expected,14))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// V3.20.4/3.20.5 SAFE — Character Customization fighter + outfit-slot cursor
// ============================================================
// V2.88 live behavior proved that the native Character Customization dispatcher
// can provide selected-fighter speech. Later builds attached palette, copy/delete
// and broad re-entry work to the same dispatcher and live tests eventually showed
// an unusable speech/input flood. V3.20.4 restored only the fighter path.
// V3.20.5 adds one more verified event to that SAME safe hook: outfit-slot cursor 18.
//
// Re-verified from tekken.zip / TekkenGame-Win64-Shipping.exe:
//   RVA 0x0046DF20 is the Character Customization event dispatcher.
//   Event 6 -> RVA 0x0046E2DA -> fighter column/row at self+0xB0 / self+0xB4.
//   Event 18 -> RVA 0x0046E788 -> outfit column/row at self+0xB8 / self+0xBC.
//
// Keep the legacy combined module disabled. V3.20.19 captures bounded integer
// events for deferred speech; no speech or localization is called before the game.
namespace CharacterCustomizeCharacterCursorSafe {

constexpr uintptr_t RVA_EVENT_DISPATCH=0x0046DF20;
constexpr int EVENT_OUTFIT_SLOT_CURSOR=18;

using Fn=void(__fastcall*)(void* self,void* context,void* eventRecord);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;

static void* gSlotMovie=nullptr;
static int gLastOutfitSlot=-999;
static std::wstring gLastOutfitSlotText;

static bool IsCharacterSpeechEvent(int nativeEvent) {
    // Event 6 is the verified fighter cursor position update. 1/2 provide one
    // initial announcement when the cached roster is already available. Event
    // 5 is intentionally excluded because it is only a visual/select-state path.
    return nativeEvent==1 || nativeEvent==2 || nativeEvent==6;
}

static void SpeakOutfitSlot(void* self,int nativeEvent) {
    if (nativeEvent!=EVENT_OUTFIT_SLOT_CURSOR || !self)
        return;

    // tekken.zip / supported EXE: event 18 lands at RVA 0x0046E788. The game
    // itself stores the selected 5x2 cursor position here after moving
    // CharaSlot_Select_mc.Cursor_mc. Read only those native post-dispatch fields.
    const int column=*reinterpret_cast<const int*>((const BYTE*)self+0xB8);
    const int row=*reinterpret_cast<const int*>((const BYTE*)self+0xBC);
    if (column<0 || column>=5 || row<0 || row>=2)
        return;

    void* movie=*reinterpret_cast<void**>((BYTE*)self+0x20);
    if (movie && movie!=gSlotMovie) {
        gSlotMovie=movie;
        gLastOutfitSlot=-999;
        gLastOutfitSlotText.clear();
    }

    const int visibleSlot=column + 5*row + 1;

    // tekken.zip / supported EXE constructor RVA 0x00472EB5..0x00472F50:
    // it creates Slot_01..Slot_10, writes $slot_01..$slot_10 and resolves
    // chasel_msg_002..chasel_msg_011 respectively. Use that exact native key.
    char key[32]{};
    sprintf_s(key,"chasel_msg_%03d",visibleSlot+1);
    std::wstring text=T7Loc::Resolve(key);
    if (text.empty())
        return;

    if (visibleSlot==gLastOutfitSlot && text==gLastOutfitSlotText)
        return;

    gLastOutfitSlot=visibleSlot;
    gLastOutfitSlotText=text;
    T7Speech::Say(text.c_str());
}

static void __fastcall Detour(void* self,void* context,void* eventRecord) {
    const int nativeEvent=eventRecord
        ? *reinterpret_cast<const int*>(eventRecord)
        : -1;

    // Both fighter event 6 and outfit-slot event 18 write final native cursor
    // coordinates in the original dispatcher; their speech remains after it.
    // Copy only verified integer payloads before the game can reuse the record.
    int a=0,b=0;
    if(eventRecord && (nativeEvent==22||nativeEvent==45||nativeEvent==46||nativeEvent==48||nativeEvent==53)) {
        a=*reinterpret_cast<const int*>((const BYTE*)eventRecord+8);
        if(nativeEvent==22||nativeEvent==45||nativeEvent==46)
            b=*reinterpret_cast<const int*>((const BYTE*)eventRecord+12);
    }
    const uintptr_t movie=self?reinterpret_cast<uintptr_t>(*reinterpret_cast<void**>((BYTE*)self+0x20)):0;
    CustomizationEvents::Begin(movie,nativeEvent,a,b,GetTickCount64());
    gOriginal(self,context,eventRecord);
    CustomizationEvents::End();

    if (IsCharacterSpeechEvent(nativeEvent))
        CustomizationAccessibility::AfterEvent(self,nativeEvent);

    // Existing outfit speech is unchanged. New numeric events are consumed
    // separately by the accessibility worker; the legacy module stays disabled.
    SpeakOutfitSlot(self,nativeEvent);
}

static bool Install() {
    // VA 0x14046DF20, re-verified against tekken.zip.
    // Complete 16-byte instruction boundary, no RIP-relative operand.
    static const BYTE expected[16]={
        0x48,0x89,0x5C,0x24,0x20,
        0x55,
        0x56,
        0x57,
        0x48,0x8D,0xAC,0x24,0x70,0xFF,0xFF,0xFF
    };

    if (!Patch::Install(
        gHook,RVA_EVENT_DISPATCH,(void*)&Detour,expected,16))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// Character Customization costume-slot select — exact 5x2 cursor map
// ============================================================
namespace CharacterCustomizeSlotSelect {

constexpr uintptr_t RVA_EVENT_DISPATCH=0x0046DF20;
constexpr int EVENT_SLOT_CURSOR_MOVE=18;

using Fn=void(__fastcall*)(void* self,void* context,void* eventRecord);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;

static bool gCopyMode=false;
static int gPopupChoice=0;
static int gLastSlot=-999;
static std::wstring gLastText;

static void __fastcall Detour(void* self,void* context,void* eventRecord) {
    const int nativeEvent=eventRecord ? *reinterpret_cast<const int*>(eventRecord) : -1;
    PaletteReader::Before(self,nativeEvent);
    CustomizationAccessibility::BeginEvent(self,nativeEvent);
    gOriginal(self,context,eventRecord);
    CustomizationAccessibility::AfterEvent(self,nativeEvent);
    int paletteA=0,paletteB=0;
    if(eventRecord && (nativeEvent==45||nativeEvent==46||nativeEvent==48||nativeEvent==53)) {
        paletteA=*reinterpret_cast<const int*>((const BYTE*)eventRecord+8);
        if(nativeEvent==45||nativeEvent==46)paletteB=*reinterpret_cast<const int*>((const BYTE*)eventRecord+12);
    }
    PaletteReader::After(nativeEvent,paletteA,paletteB);
    // SW_UI_CharacterCustomize sprite 381: COPY above DELETE.
    // Cursor sprite 379 Select_Menu_01 aligns with COPY; 02 with DELETE.
    if(nativeEvent==1||nativeEvent==2||nativeEvent==13||nativeEvent==14)gPopupChoice=0;
    if(nativeEvent==15||nativeEvent==16){
        if(gPopupChoice!=nativeEvent){
            gPopupChoice=nativeEvent;
            std::wstring popup=nativeEvent==15?T7_TEXT(L"Copy",L"Kopiuj"):T7_TEXT(L"Delete",L"Usuń");
            NavigationContext::Append(popup,nativeEvent==15?0:1,2);
            T7Speech::SayInterrupt(popup.c_str());
        }
    }
    if(nativeEvent==20) {
        gCopyMode=true;gLastSlot=-999;gLastText.clear();
        T7Speech::SayInterrupt(T7_TEXT(L"Copy outfit. Select destination.",L"Kopiowanie stroju. Wybierz miejsce docelowe."));
    }
    if(nativeEvent==21||nativeEvent==1||nativeEvent==2) {
        gCopyMode=false;gLastSlot=-999;gLastText.clear();
    }

    if (!self || !eventRecord)
        return;

    const BYTE* ev=reinterpret_cast<const BYTE*>(eventRecord);
    int eventType=*reinterpret_cast<const int*>(ev+0x00);

    // Jump-table entry 17 (event value 18) lands at VA 0x14046E788.
    // That native case reads:
    //   [event+0x08] = column
    //   [event+0x0C] = row
    // moves CharaSlot_Select_mc.Cursor_mc and stores them in:
    //   self+0xB8 = column
    //   self+0xBC = row
    if (eventType!=EVENT_SLOT_CURSOR_MOVE)
        return;

    int column=*reinterpret_cast<const int*>(ev+0x08);
    int row=*reinterpret_cast<const int*>(ev+0x0C);

    if (column<0 || column>=5 || row<0 || row>=2)
        return;

    // Native popup code independently proves the same slot layout:
    //   visibleSlot = column + 1 + 5*row
    // (VA 0x14046E638 / 0x14046E6AF / 0x14046E6EE / 0x14046E72D)
    int zeroBased=column + 5*row;
    int visibleSlot=zeroBased + 1;

    // During screen construction Tekken fills:
    //   $slot_01 -> chasel_msg_002
    //   ...
    //   $slot_10 -> chasel_msg_011
    // Therefore localization-number = visibleSlot + 1.
    char key[32]{};
    sprintf_s(key,"chasel_msg_%03d",visibleSlot+1);

    std::wstring text=T7Loc::Resolve(key);
    if (text.empty())
        text=T7Loc::ToWide(key);
    if (text.empty())
        return;

    if(gCopyMode)text=T7_TEXT(L"Copy destination. ",L"Miejsce docelowe kopiowania. ")+text;
    NavigationContext::Append(text,zeroBased,10);
    if (visibleSlot==gLastSlot && text==gLastText)
        return;

    gLastSlot=visibleSlot;
    gLastText=text;
    T7Speech::Say(text.c_str());
}

static bool Install() {
    // VA 0x14046DF20
    // First 16 bytes are complete instructions:
    //   mov [rsp+20h],rbx
    //   push rbp
    //   push rsi
    //   push rdi
    //   lea rbp,[rsp-90h]
    // No RIP-relative operand is present.
    static const BYTE expected[16]={
        0x48,0x89,0x5C,0x24,0x20,
        0x55,
        0x56,
        0x57,
        0x48,0x8D,0xAC,0x24,0x70,0xFF,0xFF,0xFF
    };

    if (!Patch::Install(
        gHook,RVA_EVENT_DISPATCH,(void*)&Detour,expected,16))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}



// ============================================================
// V53 SAFE — Treasure Battle result exact native box state speech
// ============================================================
#include "TreasureReader.h"
namespace TreasureBattleBoxResult {
static TreasureReader::Reader reader;
static bool HandleState(uintptr_t caller,void* movie,const char* path,const char* state){
    return reader.Capture(caller,(uintptr_t)movie,path,state);
}
static bool Animation(uintptr_t caller,void* movie,const char* path,const char* state){
    if(caller!=0x53D740)return false;
    auto speech=reader.Start(caller,(uintptr_t)movie,path,state);
    if(!speech.empty())T7Speech::SayAppend(speech.c_str());
    return true;
}
}

// V80 SAFE: Button Mapping — native selected row + mapped action
// ============================================================
namespace ButtonMappingAccessibility {

// Existing shared text setter 0x00458250:
// native Button Mapping refresh loop writes exactly 24 mapped values
// and returns here after each call.
constexpr uintptr_t RVA_MAPPED_VALUE_SETTER_RETURN=0x00468D96;

// Existing shared state setter 0x00453E70:
// native cursor update applies "Select" to the newly selected panel and
// returns here.
constexpr uintptr_t RVA_SELECT_STATE_RETURN=0x00464A01;

// V112 SAFE: native Button Mapping operation labels.
// SwfButtonMapping stores:
//   self+0x4B0 -> "$Operation1"
//   self+0x4B8 -> "$Operation2"
//   self+0x4C0 -> "$Operation3"
//   self+0x4C8 -> "$Operation4"
// and immediately after them:
//   self+0x4D0 -> Panel25
//   self+0x4D8 -> Panel26
//   self+0x4E0 -> Panel27
//   self+0x4E8 -> Panel28
// Native setup function renders the operation fields through the already-
// hooked renderer 0x004570E0 using opt_menu_203..206.
constexpr uintptr_t RVA_OPERATION1_RENDER_RETURN=0x00468B6A;
constexpr uintptr_t RVA_OPERATION2_RENDER_RETURN=0x00468B91;
constexpr uintptr_t RVA_OPERATION3_RENDER_RETURN=0x00468BB8;
constexpr uintptr_t RVA_OPERATION4_RENDER_RETURN=0x00468BDF;

static std::wstring gMappedValue[24];
static std::wstring gOperationLabel[4];
static int gLastSelected=-999;
static std::wstring gLastSpeech;
static void* gOwner=nullptr;

// Exact keys written by the native Button Mapping setup function to
// $Operation1..$Operation4.  These are also the semantics of selectable
// Panel25..Panel28 and provide a safe native fallback if the cursor state
// arrives before the renderer cache has populated.
static const char* kOperationKeys[4]={
    "opt_menu_203","opt_menu_204","opt_menu_205","opt_menu_206"
};

// Exact native UI identities from SwfButtonMapping constructor.
// Index order is the game's own array order at self+0x110.
// These are not inferred from input presses.
static const wchar_t* kNativeButtonNames[28]={
    T7_TEXT(L"D-pad Up",L"Krzyżak w górę"),          // BTN_ARROW_KEY_8
    T7_TEXT(L"D-pad Down",L"Krzyżak w dół"),        // BTN_ARROW_KEY_2
    T7_TEXT(L"D-pad Left",L"Krzyżak w lewo"),        // BTN_ARROW_KEY_4
    T7_TEXT(L"D-pad Right",L"Krzyżak w prawo"),       // BTN_ARROW_KEY_6
    L"A",                 // BTN_A
    L"B",                 // BTN_B
    L"X",                 // BTN_X
    L"Y",                 // BTN_Y
    T7_TEXT(L"Select",L"Wybierz"),            // BTN_SELECT
    T7_TEXT(L"View",L"Widok"),              // BTN_VIEW
    L"LB",                // BTN_LB
    L"RB",                // BTN_RB
    L"LT",                // BTN_LT
    L"RT",                // BTN_RT
    T7_TEXT(L"Left Stick Up",L"Lewy drążek w górę"),     // BTN_ARROW_LS_8
    T7_TEXT(L"Left Stick Down",L"Lewy drążek w dół"),   // BTN_ARROW_LS_2
    T7_TEXT(L"Left Stick Left",L"Lewy drążek w lewo"),   // BTN_ARROW_LS_4
    T7_TEXT(L"Left Stick Right",L"Lewy drążek w prawo"),  // BTN_ARROW_LS_6
    T7_TEXT(L"Right Stick Up",L"Prawy drążek w górę"),    // BTN_ARROW_RS_8
    T7_TEXT(L"Right Stick Down",L"Prawy drążek w dół"),  // BTN_ARROW_RS_2
    T7_TEXT(L"Right Stick Left",L"Prawy drążek w lewo"),  // BTN_ARROW_RS_4
    T7_TEXT(L"Right Stick Right",L"Prawy drążek w prawo"), // BTN_ARROW_RS_6
    T7_TEXT(L"Left Stick Press",L"Naciśnięcie lewego drążka"),  // BTN_ARROW_LS_5
    T7_TEXT(L"Right Stick Press",L"Naciśnięcie prawego drążka"), // BTN_ARROW_RS_5
    L"$Operation1",
    L"$Operation2",
    L"$Operation3",
    L"$Operation4"
};

static int ParseValuePath(const char* path) {
    if (!path) return -1;

    int n=-1;
    char tail=0;
    if (sscanf_s(path,"$ButtonValue%d%c",&n,&tail,1)!=1)
        return -1;

    if (n<1 || n>24)
        return -1;
    return n-1;
}

static void BindOwner(void* movie) {
    if (!movie || movie==gOwner) return;
    gOwner=movie;
    gLastSelected=-999;
    gLastSpeech.clear();
    for (auto& value:gMappedValue) value.clear();
    for (auto& label:gOperationLabel) label.clear();
}

static int ParseSelectedPanelPath(const char* path) {
    if (!path) return -1;

    int n=-1;
    char tail=0;
    if (sscanf_s(
            path,
            "_root.ListArea2_mc.List2_mc.Panel%d%c",
            &n,&tail,1)!=1)
        return -1;

    // V110 SAFE: native cursor handles Panel1..Panel28.
    // Panel25..28 are proven selectable native UI objects. Their
    // user-facing semantics are still unverified, so V110 exposes
    // their exact raw object identities only.
    if (n<1 || n>28)
        return -1;
    return n-1;
}

bool CacheOperationLabel(
    uintptr_t callerRva,
    void* movie,
    const char* path,
    const char* text)
{
    BindOwner(movie);
    int index=-1;
    const char* expectedPath=nullptr;

    switch (callerRva) {
    case RVA_OPERATION1_RENDER_RETURN:
        index=0; expectedPath="$Operation1"; break;
    case RVA_OPERATION2_RENDER_RETURN:
        index=1; expectedPath="$Operation2"; break;
    case RVA_OPERATION3_RENDER_RETURN:
        index=2; expectedPath="$Operation3"; break;
    case RVA_OPERATION4_RENDER_RETURN:
        index=3; expectedPath="$Operation4"; break;
    default:
        return false;
    }

    if (!path || strcmp(path,expectedPath)!=0)
        return false;

    if (!text || !*text) {
        gOperationLabel[index].clear();
        return true;
    }

    // `text` is a proven localization key (opt_menu_203..206), not final
    // display text. Never cache/speak the raw technical key when the native
    // resolver is temporarily unavailable. A later renderer/update can fill it.
    std::wstring label=T7Loc::Resolve(text);
    gOperationLabel[index]=label;
    return true;
}

bool CacheMappedValue(
    uintptr_t callerRva,
    void* movie,
    const char* path,
    const char* text)
{
    if (callerRva!=RVA_MAPPED_VALUE_SETTER_RETURN)
        return false;

    BindOwner(movie);
    int index=ParseValuePath(path);
    if (index<0)
        return false;

    // Native refresh function 0x00468C80 prepares the final displayed
    // mapping string before calling shared setter 0x00458250.
    if (!text || !*text) {
        gMappedValue[index].clear();
        return true;
    }

    gMappedValue[index]=T7Loc::ToWide(text);
    return true;
}

bool HandleState(
    uintptr_t callerRva,
    void* movie,
    const char* path,
    const char* state)
{
    if (callerRva!=RVA_SELECT_STATE_RETURN)
        return false;

    BindOwner(movie);

    if (!state || strcmp(state,"Select")!=0)
        return false;

    int index=ParseSelectedPanelPath(path);
    if (index<0)
        return false;

    std::wstring speech;
    if (index>=24 && index<28) {
        const int operation=index-24;
        speech=gOperationLabel[operation];
        if (speech.empty()) {
            speech=T7Loc::Resolve(kOperationKeys[operation]);
            // Do not expose the internal Scaleform token ($OperationN) or
            // localization key if native localization is temporarily unavailable.
            if (speech.empty()) return true;
        }
    } else {
        speech=kNativeButtonNames[index];
    }

    if (index<24 && !gMappedValue[index].empty()) {
        speech+=L", ";
        speech+=gMappedValue[index];
    }
    NavigationContext::Append(speech,index,28);

    if (index==gLastSelected && speech==gLastSpeech)
        return true;

    gLastSelected=index;
    gLastSpeech=speech;
    T7Speech::Say(speech.c_str());
    return true;
}

void ResetSpeechCache() {
    gLastSelected=-999;
    gLastSpeech.clear();
    gOwner=nullptr;
    for (auto& value:gMappedValue)
        value.clear();
    for (auto& label:gOperationLabel)
        label.clear();
}

}

// ============================================================
// V79 SAFE: Controller Setup — exact native selected operation
// ============================================================
namespace ControllerSetupAccessibility {

// Existing shared state setter RVA 0x00453E70 is reused.
// These are exact return RVAs inside native Controller Setup selection
// renderer 0x00491FC0 when it applies the "Select" state.
//
// player 1, selected index 0
constexpr uintptr_t RVA_SELECT_P1_ZERO=0x00492068;
// player 2, selected index 0
constexpr uintptr_t RVA_SELECT_P2_ZERO=0x00492092;
// player 1, selected index 1..18
constexpr uintptr_t RVA_SELECT_P1_OTHER=0x004920C3;
// player 2, selected index 1..18
constexpr uintptr_t RVA_SELECT_P2_OTHER=0x004920ED;

static int gLastIndex[2]={-999,-999};
static std::wstring gLastSpeech[2];
static void* gOwner=nullptr;

// Exact localization keys rendered by native Controller Setup setup code.
// Native calls at 0x00498B80..0x004992A9 write:
//   Command0..12, Operation13..14, Text0..3
// for both players using the same keys.
static const char* kEntryKeys[19]={
    "opt_menu_207",
    "opt_menu_208",
    "opt_menu_209",
    "opt_menu_210",
    "opt_menu_212",
    "opt_menu_211",
    "opt_menu_213",
    "opt_menu_214",
    "opt_menu_215",
    "opt_menu_216",
    "opt_menu_217",
    "opt_menu_218",
    "story_menu_126",
    "opt_menu_265",
    "S2_001_combo_006",
    "opt_menu_203",
    "opt_menu_204",
    "opt_menu_205",
    "opt_menu_206"
};

// Native Controller Setup setup code renders these exact player labels.
static const char* kPlayerKeys[2]={
    "chasel_msg_034",
    "chasel_msg_035"
};

static bool ParsePanelPath(const char* path,int& player,int& index) {
    if (!path) return false;

    int n=-1;
    char tail=0;

    if (sscanf_s(
            path,
            "ListArea1_mc.List1_mc.Panel%d.PanelBase_mc%c",
            &n,&tail,1)==1) {
        if (n<0 || n>=19) return false;
        player=0;
        index=n;
        return true;
    }

    n=-1;
    tail=0;
    if (sscanf_s(
            path,
            "ListArea2_mc.List2_mc.Panel%d.PanelBase_mc%c",
            &n,&tail,1)==1) {
        if (n<0 || n>=19) return false;
        player=1;
        index=n;
        return true;
    }

    return false;
}

static bool IsExactSelectCaller(uintptr_t callerRva,int player,int index) {
    if (player==0)
        return index==0 ?
            callerRva==RVA_SELECT_P1_ZERO :
            callerRva==RVA_SELECT_P1_OTHER;

    return index==0 ?
        callerRva==RVA_SELECT_P2_ZERO :
        callerRva==RVA_SELECT_P2_OTHER;
}

bool HandleState(
    uintptr_t callerRva,
    void* movie,
    const char* path,
    const char* state)
{
    // Only the native selected-state transition is spoken.
    if (!state || strcmp(state,"Select")!=0)
        return false;

    int player=-1;
    int index=-1;
    if (!ParsePanelPath(path,player,index))
        return false;

    if (!IsExactSelectCaller(callerRva,player,index))
        return false;

    if (movie && movie!=gOwner) {
        gOwner=movie;
        gLastIndex[0]=gLastIndex[1]=-999;
        gLastSpeech[0].clear();
        gLastSpeech[1].clear();
    }

    // kEntryKeys are confirmed localization keys. Do not leak an internal
    // opt_menu_/story_menu_ token to NVDA if localization is not ready yet.
    std::wstring entry=T7Loc::Resolve(kEntryKeys[index]);
    if (entry.empty())
        return true;

    // The current EXE renders distinct native player labels for the two
    // Controller Setup columns: chasel_msg_034 / chasel_msg_035.  V2.72
    // already carried these exact keys but never used them, making identical
    // rows ambiguous to a blind player. Prefix the selected operation with
    // the game's own player label; no new hook or inferred wording is needed.
    // Do not expose the technical localization key if native resolution is
    // temporarily unavailable; in that case keep the proven operation text.
    std::wstring playerLabel=T7Loc::Resolve(kPlayerKeys[player]);

    std::wstring speech;
    if (!playerLabel.empty()) {
        speech=playerLabel;
        speech+=L", ";
    }
    speech+=entry;
    NavigationContext::Append(speech,index,19);

    if (index==gLastIndex[player] && speech==gLastSpeech[player])
        return true;

    gLastIndex[player]=index;
    gLastSpeech[player]=speech;
    T7Speech::Say(speech.c_str());
    return true;
}

void ResetSpeechCache() {
    gLastIndex[0]=gLastIndex[1]=-999;
    gLastSpeech[0].clear();
    gLastSpeech[1].clear();
    gOwner=nullptr;
}

}

// ============================================================
// Character Customization rarity — exact native Rarity_%02d state
// ============================================================
namespace CharacterCustomizeRarity {

constexpr uintptr_t RVA_STATE_SETTER=0x00453E70;
constexpr uintptr_t RVA_RETURN_ITEM_RARITY=0x00474C32;
constexpr uintptr_t RVA_RETURN_COLOR_RARITY=0x00474C47;

using Fn=void(__fastcall*)(void* movie,const char* path,const char* state);
static Fn gOriginal=nullptr;
static Patch::Hook gHook;

static std::wstring gLastSpeech;
static uintptr_t gLastCaller=0;

void ResetSpeechCache() {
    gLastSpeech.clear();
    gLastCaller=0;
}

static bool ParseRarity(const char* state,int& value) {
    if (!state)
        return false;

    int v=-1;
    if (sscanf_s(state,"Rarity_%d",&v)!=1)
        return false;

    if (v<0 || v>99)
        return false;

    value=v;
    return true;
}

static void __fastcall Detour(void* movie,const char* path,const char* state) {
    gOriginal(movie,path,state);

    uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
    uintptr_t caller=(uintptr_t)_ReturnAddress();
    uintptr_t callerRva=(caller>=base)?(caller-base):0;

    {
        auto confirmation=RoomNameConfirmReader::State(callerRva,(uintptr_t)movie,path,state,false);
        if(!confirmation.empty())T7Speech::SayInterrupt(confirmation.c_str());
    }
    if(PlaySide::HandleState(callerRva,movie,path,state,false)) return;
    if(QteReader::Handle(callerRva,movie,path,state)) return;
    DescriptionRuntime::ObserveState(movie,path,state);
    if (StoryAccessibility::HandleState(callerRva,movie,path,state,false))
        return;

    // V245 SAFE: Player Match Create Session native selected option row.
    if (PlayerMatchCreateSessionAccessibility::HandleState(
        callerRva,path,state))
        return;

    // V88 SAFE: Create Tournament native selected option row.
    if (OnlineTournamentCreateAccessibility::HandleState(
        callerRva,path,state))
        return;

    // V80 SAFE: Button Mapping exact native selected row.
    if (ButtonMappingAccessibility::HandleState(callerRva,movie,path,state))
        return;

    // V79 SAFE: Controller Setup exact native selected row.
    if (ControllerSetupAccessibility::HandleState(callerRva,movie,path,state))
        return;

    // My Replays exact favorite state.
    if (ReplaySelectAccessibility::HandleState(callerRva,path,state))
        return;

    // Gallery exact selected-item state.
    if (GallerySelection::HandleState(callerRva,path,state))
        return;

    // V52 SAFE: Stage Select exact lock icon state.
    if (StageSelect::HandleState(callerRva,path,state))
        return;

    // V53 SAFE: Treasure Battle exact native treasure-box state.
    if (TreasureBattleBoxResult::HandleState(callerRva,movie,path,state))
        return;

    if (callerRva!=RVA_RETURN_ITEM_RARITY &&
        callerRva!=RVA_RETURN_COLOR_RARITY)
        return;

    int rarity=0;
    if (!ParseRarity(state,rarity))
        return;

    // V231 content-only: keep the proven visual rarity state handled,
    // but do not announce a bare synthetic number parsed from Rarity_N.
    gLastSpeech=std::to_wstring(rarity);
    gLastCaller=callerRva;
}

static bool Install() {
    // VA 0x140453E70.
    // First 20 bytes are complete instructions:
    //   mov [rsp+18h],rbx
    //   push rbp
    //   push rsi
    //   push rdi
    //   lea rbp,[rsp-80h]
    //   sub rsp,180h
    // No RIP-relative operand is present.
    static const BYTE expected[20]={
        0x48,0x89,0x5C,0x24,0x18,
        0x55,
        0x56,
        0x57,
        0x48,0x8D,0x6C,0x24,0x80,
        0x48,0x81,0xEC,0x80,0x01,0x00,0x00
    };

    if (!Patch::Install(
        gHook,RVA_STATE_SETTER,(void*)&Detour,expected,20))
        return false;

    gOriginal=reinterpret_cast<Fn>(gHook.trampoline);
    return true;
}
}


#include "InitStatus.h"
static DWORD WINAPI InitThread(LPVOID) {
    Sleep(1500);
    LanguageRuntime::Init();
    T7Speech::Init();

    InitStatus::Report status;
    // Each hook verifies exact original bytes before patching.
    // A mismatch means "do not patch this screen" rather than guessing.
    status.Add(T7_TEXT(L"Character Select",L"Wybór postaci"),CharacterSelect::Install());
    status.Add(T7_TEXT(L"Character outfits",L"Stroje postaci"),CharacterSelectSlotSelect::Install());
    status.Add(T7_TEXT(L"Gallery",L"Galeria"),GallerySelection::Install());
    status.Add(T7_TEXT(L"Replay tips",L"Wskazówki do powtórek"),ReplayTipsAccessibility::Install());
    status.Add(T7_TEXT(L"Replays",L"Powtórki"),ReplaySelectAccessibility::Install());
    status.Add(T7_TEXT(L"Stage Select",L"Wybór areny"),StageSelect::Install());
    // Play Side uses the existing shared animation/state hooks.
    status.Add(T7_TEXT(L"Practice",L"Trening"),Practice::Install());
    status.Add(T7_TEXT(L"Main Menu",L"Menu główne"),MainMenu::Install());
    status.Add(T7_TEXT(L"Offline Menu",L"Menu gry lokalnej"),OfflineMenu::Install());
    status.Add(T7_TEXT(L"Online Menu",L"Menu gry sieciowej"),OnlineRootMenu::Install());
    status.Add(T7_TEXT(L"Online options",L"Ustawienia gry sieciowej"),OnlineSubMenu::Install());
    status.Add(T7_TEXT(L"VS characters",L"Postacie na ekranie VS"),OnlineVersusMakuaiDirect::Install());
    status.Add(T7_TEXT(L"Graphics options",L"Ustawienia grafiki"),GraphicsOptions::Install());
    status.Add(T7_TEXT(L"Command List",L"Lista ruchów"),PracticeCommandList::Install());
    status.Add(T7_TEXT(L"Pause Menu",L"Menu pauzy"),PauseMenu::Install());
    status.Add(T7_TEXT(L"Sound options",L"Ustawienia dźwięku"),SoundOptions::Install());
    status.Add(T7_TEXT(L"Dialogs",L"Okna dialogowe"),StandardDialog::Install());
    status.Add(T7_TEXT(L"Rematch",L"Rewanż"),RematchMenu::Install());
    status.Add(T7_TEXT(L"Game options",L"Ustawienia gry"),GameOptions::Install());
    status.Add(T7_TEXT(L"Ranks",L"Rangi"),RankInformation::Install());
    status.Add(T7_TEXT(L"Customization item count",L"Liczba przedmiotów personalizacji"),CharacterCustomizeItemCount::Install());
    status.Add(T7_TEXT(L"Customization items",L"Przedmioty personalizacji"),CharacterCustomizeSelectedItem::Install());
    status.Add(T7_TEXT(L"Rematch result",L"Wynik rewanżu"),RevengeFinalMessage::Install());
    status.Add(T7_TEXT(L"Rematch messages",L"Komunikaty rewanżu"),RevengeMessages::Install());
    status.Add(T7_TEXT(L"Rank changes",L"Zmiany rangi"),RankPromotion::Install());
    status.Add(T7_TEXT(L"Session search",L"Wyszukiwanie pokoi"),PlayerMatchSessionList::Install());
    status.Add(T7_TEXT(L"Ranked opponent list",L"Lista przeciwników rankingowych"),RankedMatchListAccessibility::Install());
    status.Add(T7_TEXT(L"Room lobby",L"Poczekalnia"),PlayerMatchSessionRoom::Install());
    status.Add(T7_TEXT(L"Room options",L"Opcje pokoju"),RoomOptionsAccessibility::Install());
    status.Add(T7_TEXT(L"Chat history",L"Historia czatu"),ChatHistoryAccessibility::Install());
    status.Add(T7_TEXT(L"Tournament session cursor",L"Kursor listy turniejów"),OnlineTournamentSessionListAccessibility::Install());
    status.Add(T7_TEXT(L"Player Information",L"Informacje o graczu"),PlayerInformation::Install());
    status.Add(T7_TEXT(L"Customization categories",L"Kategorie personalizacji"),CharacterCustomizeCategory::Install());
    // V3.20.5: keep the V3.20.4 safe fighter reader and add ONLY native outfit-slot
    // cursor event 18 inside the same already-installed hook. The full
    // CharacterCustomizeSlotSelect installer stays disabled: no PaletteReader,
    // copy/delete popup logic, or second dispatcher hook is enabled.
    status.Add(T7_TEXT(L"Customization character and outfit cursor",L"Kursor postaci i slotu stroju personalizacji"),CharacterCustomizeCharacterCursorSafe::Install());
    status.Add(T7_TEXT(L"Item rarity and UI states",L"Rzadkość przedmiotów i stany interfejsu"),CharacterCustomizeRarity::Install());
    status.Add(T7_TEXT(L"UI selection announcements",L"Odczyt wyboru w interfejsie"),StoryAnimationHook::Install());
    status.Add(T7_TEXT(L"Subtitles",L"Napisy dialogowe"),SubtitleHook::Install());
    status.Add(T7_TEXT(L"Leaderboard character filter",L"Filtr postaci rankingu"),LeaderboardCharacterHook::Install());
    status.Add(T7_TEXT(L"Health",L"Zdrowie"),HealthHook::Install());
    status.Add(T7_TEXT(L"Battle HUD",L"Informacje podczas walki"),HudInvokeHook::Install());

    // V247: exact Player Match cursor handlers.
    status.Add(T7_TEXT(L"Create Room",L"Utwórz pokój"),PlayerMatchCreateSessionAccessibility::InstallCursorHook());

    const auto message=status.Message();
    OutputDebugStringW(ModLanguage::Render(message).c_str());
    T7Speech::Say(message.c_str());
    DescriptionRuntime::Run();
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE hinst,DWORD reason,LPVOID) {
    if (reason==DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinst);
        HANDLE h=CreateThread(nullptr,0,InitThread,nullptr,0,nullptr);
        if (h) CloseHandle(h);
    }
    return TRUE;
}
