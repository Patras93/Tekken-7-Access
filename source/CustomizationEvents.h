#pragma once
#include <cstdint>
#include <mutex>
#include <string>
#include "ModLanguage.h"

// Native dispatcher 0x46DF20, one-based table 0x46F9F4.
// Copy cursor is event 22 (0x46E82B), NOT the normal outfit cursor 18.
// Only copy integer payloads here. No speech, localization, or game calls.
namespace CustomizationEvents {
struct Selection {
    int kind=0,a=-1,b=-1,part=-1;
    bool operator==(const Selection& x) const {
        return kind==x.kind && a==x.a && b==x.b && part==x.part;
    }
};
struct Tracker {
    uintptr_t owner=0;
    bool palette=false,copy=false,pending=false;
    int mode=0,x=-1,y=-1,gx=-1,gy=-1,saved=-1,part=-1;
    uint64_t first=0,changed=0;
    Selection current;
    void Clear() {pending=false;current={};}
    void Select(Selection s,uint64_t now) {
        if(s==current)return;
        current=s;if(!pending)first=now;changed=now;pending=true;
    }
    void Event(uintptr_t movie,int e,int a,int b,uint64_t now) {
        if(!movie)return;
        if(owner!=movie){*this=Tracker{};owner=movie;}
        if(e==1||e==2||e==6||e==40){palette=copy=false;Clear();return;}
        if(e==13||e==14){Clear();return;}
        if(e==15||e==16){Select({e},now);return;}
        if(e==20){copy=true;Select({20},now);return;}
        if(e==21){copy=false;Clear();return;}
        if(e==22){if(copy&&a>=0&&a<5&&b>=0&&b<2)Select({22,a,b},now);return;}
        // A normal outfit move or screen close invalidates pending popup speech.
        if(e==18){if(!copy)Clear();return;}
        if(e==41){
            if(palette)return; // repeated redraw must not reset valid positions
            palette=true;mode=0;x=y=gx=gy=saved=part=-1;Clear();
        }
        if(e==55){palette=false;Clear();return;}
        if(!palette)return;
        switch(e){
        case 41:break;
        case 42:case 51:mode=1;break;
        case 43:case 44:case 50:mode=0;break;
        case 52:mode=2;break;
        case 45:if(a<0||a>4096||b<0||b>4096)return;mode=1;gx=a;gy=b;break;
        case 46:if(a<0||a>=8||b<0||b>=9)return;mode=0;x=a;y=b;break;
        case 48:if(a<0||a>=15)return;mode=2;saved=a;break;
        case 53:if(a<0||a>=64)return;part=a;break;
        default:return;
        }
        Select({100+mode,mode==0?x:mode==1?gx:saved,mode==0?y:mode==1?gy:-1,part},now);
    }
    Selection Take(uint64_t now,bool foreground) {
        if(!foreground){Clear();return {};}
        if(!pending)return {};
        if(now-changed>1000){Clear();return {};}
        if(now-changed<60 && now-first<200)return {};
        pending=false;return current;
    }
};
static std::wstring Format(const Selection& s){
    if(s.kind==15)return T7_TEXT(L"Copy",L"Kopiuj");
    if(s.kind==16)return T7_TEXT(L"Delete",L"Usuń");
    if(s.kind==20)return T7_TEXT(L"Copy outfit. Select destination.",L"Kopiowanie stroju. Wybierz miejsce docelowe.");
    if(s.kind==22)return std::wstring(T7_TEXT(L"Copy destination. Slot ",L"Miejsce docelowe kopiowania. Slot "))+std::to_wstring(s.a+5*s.b+1)+T7_TEXT(L" of 10",L" z 10");
    std::wstring text;
    if(s.kind==100){
        text=T7_TEXT(L"Swatches",L"Próbki kolorów");
        if(s.a>=0&&s.b>=0)text=std::wstring(T7_TEXT(L"Swatch ",L"Próbka "))+std::to_wstring(s.a+8*s.b+1)+T7_TEXT(L" of 72, column ",L" z 72, kolumna ")+std::to_wstring(s.a+1)+T7_TEXT(L", row ",L", wiersz ")+std::to_wstring(s.b+1);
    }
    if(s.kind==101){
        text=T7_TEXT(L"Gradient",L"Gradient");
        if(s.a>=0&&s.b>=0)text+=std::wstring(T7_TEXT(L", horizontal ",L", pozycja pozioma "))+std::to_wstring(s.a)+T7_TEXT(L", vertical ",L", pionowa ")+std::to_wstring(s.b);
    }
    if(s.kind==102){
        text=T7_TEXT(L"Saved colors",L"Zapisane kolory");
        if(s.a>=0)text=std::wstring(T7_TEXT(L"Saved color ",L"Zapisany kolor "))+std::to_wstring(s.a+1)+T7_TEXT(L" of 15",L" z 15");
    }
    if(!text.empty()&&s.part>=0)text+=std::wstring(T7_TEXT(L". Color area ",L". Obszar kolorowania "))+std::to_wstring(s.part+1);
    return text;
}
static std::mutex mutex;
static Tracker tracker;
static unsigned depth=0;
static void Close(uintptr_t movie){
    std::lock_guard<std::mutex> lock(mutex);
    if(tracker.owner==movie)tracker=Tracker{};
}
static void Begin(uintptr_t movie,int event,int a,int b,uint64_t now){
    std::lock_guard<std::mutex> lock(mutex);++depth;tracker.Event(movie,event,a,b,now);
}
static void End(){std::lock_guard<std::mutex> lock(mutex);if(depth)--depth;}
static std::wstring Flush(uint64_t now,bool foreground){
    Selection selection;
    {std::lock_guard<std::mutex> lock(mutex);if(depth)return {};selection=tracker.Take(now,foreground);}
    return Format(selection);
}
}
