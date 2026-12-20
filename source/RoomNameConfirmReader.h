#pragma once
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>

namespace RoomNameConfirmReader {
// SwfDialogInputText constructor 0x4A0CB0 stores these paths at +0x90/+0x98.
// Labels come from the native renderer, never from an assumed Yes/No order.
constexpr const char* BUTTON0="Win_ConfirmText_Area_mc.Win_ConfirmText_mc.Button0";
constexpr const char* BUTTON1="Win_ConfirmText_Area_mc.Win_ConfirmText_mc.Button1";
constexpr const char* WINDOW="Win_ConfirmText_Area_mc";

struct Cache {
    uintptr_t owner=0;
    std::wstring labels[2];
    std::wstring question[2];
    std::wstring entered;
    int selected=-1;
    bool visible=false;
    bool questionPending=false;
    std::wstring last;

    void Reset(uintptr_t next=0) {
        owner=next; labels[0].clear(); labels[1].clear();
        question[0].clear(); question[1].clear(); entered.clear();
        selected=-1; visible=false; questionPending=false; last.clear();
    }
    std::wstring Current() {
        if(!visible || selected<0 || selected>1 || labels[selected].empty()) return {};
        std::wstring text=labels[selected];
        text+=selected==0?L", 1 / 2":L", 2 / 2";
        if(text==last) return {};
        last=text;
        if(!questionPending) return text;
        questionPending=false;
        std::wstring result;
        auto append=[&](const std::wstring& part) {
            if(part.empty()) return;
            if(!result.empty()) {
                const wchar_t end=result.back();
                result+=(end==L'.'||end==L'?'||end==L'!')?L" ":L". ";
            }
            result+=part;
        };
        append(question[0]); append(entered); append(question[1]); append(text);
        return result;
    }
    std::wstring Capture(uintptr_t caller,uintptr_t movie,const char* path,
                         const std::wstring& value) {
        if(!movie || !path) return {};
        // Every native text rebuild begins a fresh InputText screen, even
        // if Scaleform reuses the same movie and the same prompt.
        const bool prompt=caller==0x4A157E || caller==0x4A167B ||
                          caller==0x4A177F || caller==0x4A1883;
        if(prompt && std::strcmp(path,"$Text")==0) {Reset(movie);return {};}
        if(movie!=owner) return {};
        // Native confirmation has two localized fragments around the entered
        // name. These are different fields from the input screen's $Text.
        const bool confirm1=caller==0x4A15D6 || caller==0x4A16D3 ||
                            caller==0x4A17D7 || caller==0x4A18DB;
        const bool confirm2=caller==0x4A15FD || caller==0x4A16FA ||
                            caller==0x4A17FE || caller==0x4A1902;
        if(confirm1 && std::strcmp(path,"$ConfirmText1")==0) {question[0]=value;return {};}
        if(confirm2 && std::strcmp(path,"$ConfirmText2")==0) {question[1]=value;return {};}
        // Shared text setter: 0x4A1077 updates this name immediately before
        // the confirmation Start at 0x4A10A5. The other two returns update it
        // on cancellation/acceptance. Preserve literal user text here.
        if((caller==0x4A107C || caller==0x4A1255 || caller==0x4A143E) &&
           std::strcmp(path,"$ConfirmInputText")==0) {entered=value;return {};}
        const bool first=caller==0x4A1655 || caller==0x4A1752 ||
                         caller==0x4A1856 || caller==0x4A195A;
        int index=-1;
        if(first && std::strcmp(path,"$Button1")==0) index=0;
        if(caller==0x4A1981 && std::strcmp(path,"$Button2")==0) index=1;
        if(index<0) return {};
        labels[index]=value;
        return selected==index?Current():std::wstring{};
    }
    std::wstring State(uintptr_t caller,uintptr_t movie,const char* path,
                       const char* state,bool animation) {
        if(!movie || movie!=owner || !path || !state) return {};
        if(animation) {
            if(std::strcmp(path,WINDOW)!=0) return {};
            // Native exec switches from the input area to confirmation here.
            if(caller==0x4A10AA && std::strcmp(state,"Start")==0) {
                if(!visible) {visible=true;questionPending=true;last.clear();}
                return Current();
            }
            if((caller==0x4A12FF || caller==0x4A1455) && std::strcmp(state,"End")==0) {
                visible=false;questionPending=false;last.clear();
            }
            return {};
        }
        // Cancellation resets self+0x2C/+0x30 to 1 before this Normal event.
        // Preserve that native reset so reopening cannot announce an old Yes.
        if(caller==0x4A127A && std::strcmp(path,BUTTON0)==0 && std::strcmp(state,"Normal")==0) {
            selected=1;return {};
        }
        if((caller==0x4A129B || caller==0x4A132F) &&
           (std::strcmp(path,BUTTON0)==0 || std::strcmp(path,BUTTON1)==0) &&
           std::strcmp(state,"Decide")==0) {
            visible=false;questionPending=false;last.clear();return {};
        }
        if(std::strcmp(state,"Select")!=0) return {};
        int index=-1;
        if(caller==0x4A1160 && std::strcmp(path,BUTTON0)==0) index=0;
        if((caller==0x4A118C || caller==0x4A0EA8) && std::strcmp(path,BUTTON1)==0) index=1;
        if(index<0) return {};
        selected=index;
        // The initial Select is rendered during InputText construction;
        // cache it without announcing an invisible confirmation panel.
        return Current();
    }
};

inline std::mutex gMutex;
inline Cache gCache;
inline std::wstring Capture(uintptr_t caller,uintptr_t movie,const char* path,const std::wstring& text) {
    std::lock_guard<std::mutex> lock(gMutex);
    return gCache.Capture(caller,movie,path,text);
}
inline std::wstring State(uintptr_t caller,uintptr_t movie,const char* path,const char* state,bool animation) {
    std::lock_guard<std::mutex> lock(gMutex);
    return gCache.State(caller,movie,path,state,animation);
}
}
