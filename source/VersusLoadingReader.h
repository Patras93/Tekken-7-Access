#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <mutex>
namespace VersusLoadingReader {
constexpr std::uintptr_t RVA_MAKUAI_CHARACTER_NAME_RETURN = 0x004D4646;
struct State {
    std::uintptr_t owner=0;
    std::wstring sides[2],lastPairKey;
    bool seen[2]={false,false};
};
struct Pair {std::wstring first,second;bool ready=false;};
inline State state;
inline std::mutex mutex;
inline void Reset(){std::lock_guard<std::mutex> lock(mutex);state={};}
inline void Begin(std::uintptr_t owner){std::lock_guard<std::mutex> lock(mutex);state={};state.owner=owner;}
inline void Close(std::uintptr_t owner){std::lock_guard<std::mutex> lock(mutex);if(state.owner==owner)state={};}
inline Pair Capture(std::uintptr_t caller,std::uintptr_t owner,const char* path,
                    const std::wstring& finalDisplayName){
    Pair result;
    if(caller!=RVA_MAKUAI_CHARACTER_NAME_RETURN||!owner||!path)return result;
    const int side=std::strcmp(path,"$playername_L")==0?0:std::strcmp(path,"$playername_R")==0?1:-1;
    if(side<0)return result;
    std::lock_guard<std::mutex> lock(mutex);
    if(state.owner!=owner){state={};state.owner=owner;}
    if(finalDisplayName.empty()){state.sides[side].clear();state.seen[0]=state.seen[1]=false;return result;}
    state.sides[side]=finalDisplayName;state.seen[side]=true;
    if(!state.seen[0]||!state.seen[1])return result;
    state.seen[0]=state.seen[1]=false;
    const auto key=state.sides[0]+L"\x1f"+state.sides[1];
    if(key==state.lastPairKey)return result;
    state.lastPairKey=key;
    result.first=state.sides[0];result.second=state.sides[1];result.ready=true;
    return result;
}
}
