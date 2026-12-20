#pragma once
#include <array>
#include <string>
#include <mutex>
#include <cstdint>
#include <cstring>
namespace LeaderboardCharacterReader {
struct Cache {
    uintptr_t movie=0;
    std::array<std::wstring,63> names{};
    int selected=-1;
    bool active=false,pending=false;
    uint64_t changed=0;
    void Begin(uintptr_t m){*this=Cache{};movie=m;}
    void Put(uintptr_t m,int index,const std::wstring& text){
        if(movie==m&&index>=0&&index<63)names[index]=text;
    }
    void Move(uintptr_t m,int column,int row,uint64_t now){
        if(!active||movie!=m)return;
        int index=(column>=0&&column<9&&row>=0&&row<7)?row*9+column:-1;
        if(index>=0&&names[index].empty())index=-1;
        if(index!=selected){selected=index;pending=index>=0;changed=now;}
    }
    void Open(uintptr_t m,int column,int row,uint64_t now){if(movie!=m)return;active=true;selected=-1;Move(m,column,row,now);}
    std::wstring Flush(uint64_t now,bool foreground){
        if(!foreground){pending=false;return {};}
        if(!pending)return {};
        if(now<changed||now-changed>1000){pending=false;return {};}
        if(now-changed<40)return {};
        pending=false;return active&&selected>=0?names[selected]:L"";
    }
};
inline std::mutex mutex;
inline Cache cache;
inline bool Matches(uintptr_t caller){return caller==0x4DD09E||caller==0x4DD0D0;}
inline bool Capture(uintptr_t caller,uintptr_t movie,const char* path,const std::wstring& text){
    if(!Matches(caller)||!path||std::strncmp(path,"$chara_name_",12))return false;
    const char* s=path+12;
    if(std::strlen(s)!=2||s[0]<'0'||s[0]>'9'||s[1]<'0'||s[1]>'9')return false;
    const int index=(s[0]-'0')*10+s[1]-'0';if(index>=63)return false;
    std::lock_guard<std::mutex> lock(mutex);cache.Put(movie,index,text);return true;
}
inline void Begin(uintptr_t movie){std::lock_guard<std::mutex> lock(mutex);cache.Begin(movie);}
inline void Open(uintptr_t movie,int col,int row,uint64_t now){std::lock_guard<std::mutex> lock(mutex);cache.Open(movie,col,row,now);}
inline void Move(uintptr_t movie,int col,int row,uint64_t now){std::lock_guard<std::mutex> lock(mutex);cache.Move(movie,col,row,now);}
inline void State(uintptr_t movie,const char* path,const char* state){
    if(!path||!state)return;
    std::lock_guard<std::mutex> lock(mutex);
    if(movie==cache.movie&&(!std::strcmp(path,"Character_Select_mc")||!std::strcmp(path,"_root"))&&!std::strcmp(state,"End"))cache=Cache{};
    else if(!std::strcmp(path,"_root")&&!std::strcmp(state,"Start"))cache=Cache{};
}
inline std::wstring Flush(uint64_t now,bool foreground){std::lock_guard<std::mutex> lock(mutex);return cache.Flush(now,foreground);}
}
