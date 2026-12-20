#include "ModLanguage.h"
#pragma once
#include <array>
#include <string>
#include <mutex>
namespace RankAnnouncements {
struct Group {
    uintptr_t movie=0;
    std::array<std::wstring,5> values{};
    std::array<bool,5> pending{};
    unsigned long long changed=0;
    void Put(uintptr_t m,int field,const std::wstring& value,unsigned long long now){
        if(field<0||field>=5)return;
        if(movie!=m){*this=Group{};movie=m;}
        if(values[field]==value)return;
        values[field]=value;pending[field]=true;changed=now;
    }
    std::wstring Flush(unsigned long long now,bool active){
        if(now-changed<350)return {};
        static const wchar_t* labels[]={T7_TEXT(L"Current: ",L"Obecna: "),T7_TEXT(L"Previous: ",L"Poprzednia: "),T7_TEXT(L"Next: ",L"Następna: "),T7_TEXT(L"Left: ",L"Lewa strona: "),T7_TEXT(L"Right: ",L"Prawa strona: ")};
        std::wstring out;
        for(int i=0;i<5;++i){
            if(active&&pending[i]&&!values[i].empty()){if(!out.empty())out+=L". ";out+=labels[i]+values[i];}
            pending[i]=false;
        }
        return out;
    }
};
inline Group gauge,hud;
inline std::mutex mutex;
inline void BeginGauge(void* movie){
    std::lock_guard<std::mutex> lock(mutex);
    gauge=Group{};gauge.movie=(uintptr_t)movie;
}
inline void Put(void* movie,int field,const std::wstring& value){
    std::lock_guard<std::mutex> lock(mutex);
    (field<3?gauge:hud).Put((uintptr_t)movie,field,value,GetTickCount64());
}
inline void Close(void* movie){
    std::lock_guard<std::mutex> lock(mutex);
    if(gauge.movie==(uintptr_t)movie)gauge=Group{};
    if(hud.movie==(uintptr_t)movie)hud=Group{};
}
inline std::wstring Flush(bool active){
    std::lock_guard<std::mutex> lock(mutex);
    auto a=gauge.Flush(GetTickCount64(),active),b=hud.Flush(GetTickCount64(),active);
    return a.empty()?b:b.empty()?a:a+L". "+b;
}
}
