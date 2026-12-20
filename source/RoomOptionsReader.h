#pragma once
#include <cstdint>
#include <string>
#include <array>
#include <cstring>

// Native SessionRoom options popup:
// labels: 0050E7CA ($PanelName0..5) / 0050E90A ($PanelName0..2)
// values: 0050E82C ($PanelValue4) / 0050E96C ($PanelValue2)
// cursor: 0050F030(self, selected); native count is self+03EC.
// This cache accepts the real cursor and count, never counts key presses.
namespace RoomOptionsReader {
constexpr std::uintptr_t LABELS_HOST=0x0050E7CA;
constexpr std::uintptr_t LABELS_GUEST=0x0050E90A;
constexpr std::uintptr_t VALUE_HOST=0x0050E82C;
constexpr std::uintptr_t VALUE_GUEST=0x0050E96C;
constexpr std::uintptr_t CURSOR_RVA=0x0050F030;
constexpr std::size_t COUNT_OFFSET=0x3EC;
// Native builder sets popup root to Off when returning to base details;
// native accept sets that same root to Decide; room exit hides main root.
inline bool ShouldClose(std::uintptr_t caller,const char* state) {
    if(!state)return false;
    return (caller==0x0050EBD0 && std::strcmp(state,"Off")==0) ||
           (caller==0x0050EDFE && std::strcmp(state,"Decide")==0) ||
           (caller==0x00510B1D && std::strcmp(state,"HideWindow")==0);
}

inline int Index(const char* path,const char* prefix,int limit) {
    if(!path||!prefix)return -1;
    while(*prefix){if(*path++!=*prefix++)return -1;}
    if(*path<'0'||*path>'9')return -1;
    const int row=*path++-'0';
    return *path==0&&row<limit?row:-1;
}
struct Cache {
    std::uintptr_t owner=0;
    int capacity=0,count=0,selected=-1;
    bool open=false;
    std::array<std::wstring,6> labels,values;
    std::wstring last;
    int lastRow=-1;
    void Close(std::uintptr_t movie=0) {
        if(movie&&movie!=owner)return;
        owner=0;capacity=0;count=0;selected=-1;open=false;
        labels={};values={};last.clear();lastRow=-1;
    }
    void Suspend(std::uintptr_t movie) {
        if(movie!=owner)return;
        open=false;selected=-1;last.clear();lastRow=-1;
    }
    void Begin(std::uintptr_t movie,int slots) {
        Close();
        if(!movie||(slots!=3&&slots!=6))return;
        owner=movie;capacity=slots;count=slots;
    }
    bool Label(std::uintptr_t movie,std::uintptr_t caller,const char* path,const std::wstring& value) {
        const int slots=caller==LABELS_HOST?6:caller==LABELS_GUEST?3:0;
        if(!slots)return false;
        const int row=Index(path,"$PanelName",slots);
        if(row<0)return false;
        // Each native popup population writes row zero first. Start a fresh
        // generation even if the game reuses the same movie allocation.
        if(row==0||owner!=movie||capacity!=slots)Begin(movie,slots);
        if(!owner)return true;
        labels[row]=value;
        return true;
    }
    bool Value(std::uintptr_t movie,std::uintptr_t caller,const char* path,const std::wstring& value) {
        const int slots=caller==VALUE_HOST?6:caller==VALUE_GUEST?3:0;
        const int row=slots==6?4:2;
        if(!slots||Index(path,"$PanelValue",6)!=row)return false;
        if(owner==movie&&capacity==slots)values[row]=value;
        return true;
    }
    std::wstring Current() const {
        if(!open||selected<0||selected>=count||selected>=capacity||labels[selected].empty())return {};
        auto speech=labels[selected];
        if(!values[selected].empty())speech+=L", "+values[selected];
        return speech;
    }
    std::wstring Emit() {
        auto speech=Current();
        if(speech.empty()||(lastRow==selected&&last==speech))return {};
        lastRow=selected;last=speech;
        return speech;
    }
    std::wstring Select(std::uintptr_t movie,int row,int nativeCount) {
        if(movie!=owner||!owner||nativeCount<1||nativeCount>capacity||row<0||row>=nativeCount){
            open=false;selected=-1;last.clear();lastRow=-1;
            return {};
        }
        open=true;count=nativeCount;selected=row;
        return Emit();
    }
    std::wstring Entry(std::uintptr_t movie,std::uintptr_t caller,const char* path,const char* state) {
        // Native popup builder 0050EBA9 uses self+0xB8+selected*8,
        // then Select through 00453950, returning at 0050EBB3.
        // These exact Panel0..5 literal paths are the native pointer array.
        if(caller!=0x0050EBB3||!state||std::strcmp(state,"Select")!=0)return {};
        const int row=Index(path,"ListArea_mc.ListChange_mc.List_mc.Panel",6);
        if(row<0)return {};
        // capacity validates captured label storage only; no inferred count
        // is spoken. The direct cursor callback supplies active native count.
        return Select(movie,row,capacity);
    }
    std::wstring Refresh(std::uintptr_t movie) {
        return movie==owner?Emit():std::wstring();
    }
};
}
