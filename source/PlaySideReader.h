#include "ModLanguage.h"
#pragma once
#include <cstdint>
#include <cstring>
namespace PlaySideReader {
struct Reader {
    uintptr_t movie=0;
    int last=-1;
    // Initial selection is sent through gotoAndStop; cursor changes through gotoAndPlay.
    const wchar_t* Read(uintptr_t caller,uintptr_t owner,const char* path,const char* state,bool animation){
        if(!owner||!path||!state||std::strcmp(path,"_root.Main_mc"))return nullptr;
        const bool initial=caller==0x5159B2&&!animation;
        if(!initial&&!(caller==0x515B29&&animation))return nullptr;
        int side=-1;
        if(!std::strcmp(state,initial?"Select_L":"Select_L_Start"))side=0;
        if(!std::strcmp(state,initial?"Select_R":"Select_R_Start"))side=1;
        if(side<0)return nullptr;
        if(initial||movie!=owner){movie=owner;last=-1;}
        if(last==side)return L"";
        last=side;return side==0?T7_TEXT(L"Left",L"Lewo"):T7_TEXT(L"Right",L"Prawo");
    }
};
}
