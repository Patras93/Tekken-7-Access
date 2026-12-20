#pragma once
#include <cstddef>
#include <cstring>
#include <cstdint>
namespace SubtitleReader {
struct State { int phase=3; bool visible=false; int handle=-1; };
inline bool Arrived(const State& before,const State& after) {
    return after.phase==2 && after.visible && after.handle!=-1 &&
        !(before.phase==2 && before.visible);
}
// The native MSVC string has a 16-byte SSO buffer and size/capacity at +16/+24.
inline bool CopyText(const unsigned char* object,char* out,size_t outSize) {
    if(!object || !out || !outSize)return false;
    out[0]=0;
    size_t length=0,capacity=0;
    std::memcpy(&length,object+0x20,8);
    std::memcpy(&capacity,object+0x28,8);
    if(!length || length>=outSize || length>8192 || length>capacity)return false;
    const char* text=reinterpret_cast<const char*>(object+0x10);
    if(capacity>=16)std::memcpy(&text,object+0x10,8);
    else if(capacity!=15)return false;
    if(!text)return false;
    std::memcpy(out,text,length);out[length]=0;
    return std::strlen(out)==length && !std::strstr(out,"<#invsub>");
}
}
