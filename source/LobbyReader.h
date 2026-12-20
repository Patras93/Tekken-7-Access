#pragma once
#include "ModLanguage.h"
#include <array>
#include <string>
#include <mutex>
#include <cstring>
namespace LobbyReader {
struct Cache {
    uintptr_t movie=0;
    int selected=-1;
    bool selectionObserved=false;
    std::array<std::array<std::wstring,8>,10> rows{};
    decltype(rows) before{};
    bool building=false;
    bool pending=false;
    unsigned long long changed=0;
    void Reset(uintptr_t m=0){*this=Cache{};movie=m;}
    void Begin(uintptr_t m,unsigned long long now){
        if(movie!=m)Reset(m);
        before=rows;rows={};building=true;
    }
    void End(unsigned long long now){
        building=false;
        if(selected>=0&&selected<10&&before[selected]!=rows[selected]){pending=true;changed=now;}
    }
    void Select(uintptr_t m,int i,unsigned long long now){
        if(movie!=m)Reset(m);
        selectionObserved=true;
        if(i==selected)return;
        selected=(i>=0&&i<10)?i:-1;pending=true;changed=now;
    }
    void Put(uintptr_t m,int i,int field,const std::wstring& value,unsigned long long now){
        if(i<0||i>=10||field<0||field>7)return;
        if(movie!=m)Reset(m);
        if(rows[i][field]==value)return;
        rows[i][field]=value;
        if(i==selected&&!building){pending=true;changed=now;}
    }
    std::wstring Row(int i)const{
        if(i<0||i>=10||rows[i][0].empty())return {};
        std::wstring s;
        auto add=[&](const wchar_t* label,const std::wstring& value){
            if(value.empty())return;
            if(!s.empty())s+=L". ";
            if(label&&*label){s+=label;s+=L": ";}
            s+=value;
        };
        add(T7_TEXT(L"Player",L"Gracz"),rows[i][0]);
        add(T7_TEXT(L"Character",L"Postać"),rows[i][4]);
        add(T7_TEXT(L"Rank",L"Ranga"),rows[i][5]);
        add(nullptr,rows[i][6]);
        add(nullptr,rows[i][7]);
        add(T7_TEXT(L"Wins",L"Wygrane"),rows[i][1]);
        add(T7_TEXT(L"Title",L"Tytuł"),rows[i][2]);
        add(T7_TEXT(L"Language",L"Język"),rows[i][3]);
        return s;
    }
    std::wstring Flush(unsigned long long now,bool active){
        if(!active){pending=false;return {};}
        if(!pending)return {};
        if(now<changed||now-changed>1000){pending=false;return {};}
        if(building||now-changed<40)return {};
        pending=false;return Row(selected);
    }
};
inline Cache cache;
inline std::mutex mutex;
inline int Index(const char* path,const char* prefix){
    if(!path||std::strncmp(path,prefix,std::strlen(prefix)))return -1;
    const char* p=path+std::strlen(prefix);
    if(!*p)return -1;
    int i=0;for(;*p;++p){if(*p<'0'||*p>'9')return -1;i=i*10+*p-'0';if(i>9)return -1;}
    return i;
}
inline bool LooksLikeOnlineLocalizationKey(const char* text){
    if(!text||!*text)return false;
    const char* prefixes[]={"online_","rnkm_","menu_","opt_menu_","DLC_001_"};
    for(const auto* p:prefixes)if(std::strncmp(text,p,std::strlen(p))==0)return true;
    return false;
}
inline std::wstring CaptureValue(const char* text,bool localized){
    const char* raw=text?text:"";
    auto value=FocusedUi::Text(raw,localized);
    if(localized&&LooksLikeOnlineLocalizationKey(raw)){
        const std::wstring key(raw,raw+std::strlen(raw));
        if(value==key)return {};
    }
    return value;
}
inline bool Capture(uintptr_t caller,void* movie,const char* path,const char* text,bool localized){
    int field=-1;const char* prefix="";
    if(!localized&&caller==0x52812F){field=0;prefix="$PlayerName";}
    if(!localized&&caller==0x528493){field=1;prefix="$WinText";}
    if(localized&&(caller==0x528514||caller==0x528540)){field=2;prefix="$ShogoText";}
    if(localized&&caller==0x528628){field=3;prefix="$Language";}
    if(field<0)return false;
    const int i=Index(path,prefix);if(i<0)return false;
    auto value=CaptureValue(text,localized);
    std::lock_guard<std::mutex> guard(mutex);
    cache.Put((uintptr_t)movie,i,field,value,GetTickCount64());return true;
}
inline void Begin(void* movie){std::lock_guard<std::mutex> guard(mutex);cache.Begin((uintptr_t)movie,GetTickCount64());}
inline void PlayerName(void* movie,int row,const std::wstring& name){
    std::lock_guard<std::mutex> guard(mutex);
    cache.Put((uintptr_t)movie,row,0,name,GetTickCount64());
}
inline void Identity(void* movie,int row,const std::wstring& character,const std::wstring& rank){
    std::lock_guard<std::mutex> guard(mutex);
    cache.Put((uintptr_t)movie,row,4,character,GetTickCount64());
    cache.Put((uintptr_t)movie,row,5,rank,GetTickCount64());
}
inline std::wstring ConnectionText(int nativeLevel){
    if(nativeLevel<0||nativeLevel>5)return {};
    return T7_TEXT(L"Connection quality ",L"Jakość połączenia ")+std::to_wstring(nativeLevel+1)+T7_TEXT(L" of 6",L" z 6");
}
inline void Connection(void* movie,int row,int nativeLevel){
    const auto value=ConnectionText(nativeLevel);if(value.empty())return;
    std::lock_guard<std::mutex> guard(mutex);
    cache.Put((uintptr_t)movie,row,6,value,GetTickCount64());
}

inline std::wstring AreaText(int nativeArea){
    if(nativeArea<1||nativeArea>8)return {};
    return T7_TEXT(L"Area ",L"Obszar ")+std::to_wstring(nativeArea)+T7_TEXT(L" of 8",L" z 8");
}
inline void Area(void* movie,int row,int nativeArea){
    const auto value=AreaText(nativeArea);if(value.empty())return;
    std::lock_guard<std::mutex> guard(mutex);
    cache.Put((uintptr_t)movie,row,7,value,GetTickCount64());
}
inline void End(){std::lock_guard<std::mutex> guard(mutex);cache.End(GetTickCount64());}
inline void Select(void* movie,int i){std::lock_guard<std::mutex> guard(mutex);cache.Select((uintptr_t)movie,i,GetTickCount64());}
struct CharacterSelection {
    uintptr_t movie=0;
    int row=-1;
    std::wstring character;
};
inline CharacterSelection SelectedCharacter(){
    std::lock_guard<std::mutex> guard(mutex);
    CharacterSelection out{};
    out.movie=cache.movie;
    if(cache.building)return out;
    auto take=[&](int row)->bool{
        if(row<0||row>=10||cache.rows[row][4].empty())return false;
        out.movie=cache.movie;out.row=row;out.character=cache.rows[row][4];return true;
    };
    if(take(cache.selected))return out;
    // Once a cursor event was observed, another row is never a substitute.
    if(cache.selectionObserved)return out;
    // Quick/automatic matchmaking can populate one opponent before a native
    // cursor callback. Accept only a unique character row; never guess when
    // multiple candidates are present.
    int only=-1;
    for(int i=0;i<10;++i)if(!cache.rows[i][4].empty()){if(only>=0)return out;only=i;}
    take(only);return out;
}
inline void Close(void* movie){std::lock_guard<std::mutex> guard(mutex);if(cache.movie==(uintptr_t)movie)cache.Reset();}
inline std::wstring Flush(bool active){std::lock_guard<std::mutex> guard(mutex);return cache.Flush(GetTickCount64(),active);}
}
