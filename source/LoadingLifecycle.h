#pragma once
#include <cstdint>
#include <cstring>
#include "OnlineVersusLoadingReader.h"
#include "VersusLoadingReader.h"
namespace LoadingLifecycle {
constexpr uintptr_t RVA_END_RETURN=0x004D53EA;
inline void Begin(uintptr_t movie){
    if(!movie)return;
    OnlineVersusLoadingReader::BeginLoading(movie);
    VersusLoadingReader::Begin(movie);
}
inline bool End(uintptr_t caller,uintptr_t movie,const char* path,const char* state){
    if(caller!=RVA_END_RETURN||!movie||!path||!state||
       std::strcmp(path,"Makuai_mc")||std::strcmp(state,"End"))return false;
    OnlineVersusLoadingReader::Close(movie);
    VersusLoadingReader::Close(movie);
    return true;
}
// Use the native localization key, including story variants. Unresolved keys
// are never spoken or replaced with an unrelated handwritten roster entry.
template<class Resolver,class Localizer>
std::wstring Name(int id,void* manager,Resolver resolve,Localizer localize){
    if(id<0||id>0x38||!manager)return {};
    const char* key=resolve(manager,id);
    if(!key||!*key)return {};
    auto name=localize(key);
    if(name==std::wstring(key,key+std::strlen(key)))return {};
    return name;
}
}
