#pragma once
#include "ModLanguage.h"
#include <array>
#include <mutex>
#include <cstring>
#include <cstdint>
namespace LeaderboardReader {
struct Row {std::wstring name,place,score;};
static std::mutex mutex;
static uintptr_t owner=0;
static std::array<Row,13> rows;
static int selected=-1;
static std::wstring last,filters[5],pendingFilter;
static bool pending=false;
static uint64_t changedAt=0;
inline bool MatchesCaller(uintptr_t caller){
    for(auto r:{0x4DB651u,0x4DB589u,0x4DB741u,0x4DB971u,0x4DB9F0u,0x4DBA36u,0x4DB255u,0x4DD3C8u,0x4DD248u,0x4DBB55u,0x4DBBA2u,0x4DBC12u})if(caller==r)return true;
    return false;
}
inline void Reset(){owner=0;rows={};selected=-1;last.clear();pending=false;pendingFilter.clear();for(auto& f:filters)f.clear();}
inline void Bind(uintptr_t movie){if(movie!=owner){Reset();owner=movie;}}
inline int Index(const char* path,const char* prefix,bool padded){
    if(!path)return -1;
    size_t n=std::strlen(prefix);if(std::strncmp(path,prefix,n))return -1;
    const char* s=path+n;int value=0,digits=0;
    while(*s>='0' && *s<='9' && digits<3){value=value*10+*s++-'0';++digits;}
    return *s || !digits || (padded&&digits!=2) || value>12?-1:value;
}
inline bool Capture(uintptr_t caller,uintptr_t movie,const char* path,const std::wstring& value,uint64_t now){
    if(!movie||!path)return false;
    int field=-1,index=-1;
    if(caller==0x4DB651||caller==0x4DB589){field=0;index=Index(path,"$playerName_",true);}
    if(caller==0x4DB741){field=1;index=Index(path,"$rankNum_",true);}
    if(caller==0x4DB971){field=2;index=Index(path,"$point_",true);}
    if(index>=0){
        std::lock_guard<std::mutex> lock(mutex);Bind(movie);
        auto& row=rows[index];auto& target=field==0?row.name:field==1?row.place:row.score;
        if(target!=value){target=value;if(field==0&&value.empty())row={};if(index==selected){pending=true;changedAt=now;}}
        return true;
    }
    struct Filter {uintptr_t caller;const char* path;int index;};
    const Filter routes[]={{0x4DB9F0,"$scoreType",0},{0x4DBA36,"$scoreType",0},{0x4DB255,"$areaName",1},{0x4DD3C8,"$myRankOrTop",2},{0x4DD248,"$allOrFriend",3},{0x4DBB55,"$charaName",4},{0x4DBBA2,"$charaName",4},{0x4DBC12,"$charaName",4}};
    for(auto& r:routes)if(caller==r.caller&&!std::strcmp(path,r.path)){
        std::lock_guard<std::mutex> lock(mutex);Bind(movie);
        if(filters[r.index]!=value){if(!filters[r.index].empty()){rows={};last.clear();}filters[r.index]=value;pendingFilter.clear();for(const auto& f:filters)if(!f.empty()){if(!pendingFilter.empty())pendingFilter+=L", ";pendingFilter+=f;}pending=true;changedAt=now;}
        return true;
    }
    return false;
}
inline bool Animation(uintptr_t caller,uintptr_t movie,const char* path,const char* state,uint64_t now){
    if(caller!=0x4DB364 || !movie || !state || std::strcmp(state,"Select1"))return false;
    int index=Index(path,"ListArea_mc.List_mc.Panel",false);if(index<0)return false;
    std::lock_guard<std::mutex> lock(mutex);Bind(movie);
    if(selected!=index){selected=index;last.clear();pending=true;changedAt=now;}
    return true;
}
inline void State(uintptr_t movie,const char* path,const char* state){
    if(!path||!state)return;
    std::lock_guard<std::mutex> lock(mutex);
    if((!std::strcmp(path,"_root")&&(!std::strcmp(state,"Start")||(!std::strcmp(state,"End")&&owner==movie))) ||
       (owner&&owner!=movie&&(!std::strcmp(state,"Select")||!std::strcmp(state,"Normal_Select"))))Reset();
}
inline std::wstring Flush(uint64_t now,bool foreground){
    std::lock_guard<std::mutex> lock(mutex);
    if(!foreground){pending=false;pendingFilter.clear();return L"";}
    if(!pending||now<changedAt||now-changedAt<60)return L"";
    pending=false;
    if(now-changedAt>1000){pendingFilter.clear();return L"";}
    std::wstring text=std::move(pendingFilter);pendingFilter.clear();
    if(selected>=0){const auto& r=rows[selected];if(!r.name.empty()){
        std::wstring row=r.name;
        if(!r.place.empty())row+=L", "+std::wstring(T7_TEXT(L"place ",L"miejsce "))+r.place;
        if(!r.score.empty())row+=L", "+r.score;
        if(row!=last){last=row;if(!text.empty())text+=L". ";text+=row;}
    }else last.clear();}
    return text;
}
}
