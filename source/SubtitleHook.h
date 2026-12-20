#pragma once
#include "SubtitleReader.h"
namespace SubtitleHook {
using Tick=void(__fastcall*)(void*,void*);
static Patch::Hook battle,movie;
static SubtitleReader::State Snapshot(void* self) {
    SubtitleReader::State state;
    __try {
        auto p=static_cast<const unsigned char*>(self);
        state.phase=*reinterpret_cast<const int*>(p+0x44);
        state.visible=p[0x40]!=0;
        state.handle=*reinterpret_cast<const int*>(p+8);
    } __except(EXCEPTION_EXECUTE_HANDLER) { state={}; }
    return state;
}
static bool Copy(void* self,char* out,size_t size) {
    __try {return SubtitleReader::CopyText(static_cast<const unsigned char*>(self),out,size);}
    __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
static void Run(Patch::Hook& hook,void* self,void* time) {
    const auto before=Snapshot(self);
    reinterpret_cast<Tick>(hook.trampoline)(self,time);
    const auto after=Snapshot(self);
    if(!SubtitleReader::Arrived(before,after) || !DescriptionRuntime::Foreground() ||
       !StoryNarrative::Automatic())return;
    char text[8193];
    if(!Copy(self,text,sizeof(text)))return;
    auto speech=T7Loc::ToWide(text);
    if(!speech.empty())T7Speech::SayInterrupt(speech.c_str());
}
static void __fastcall Battle(void* self,void* time){Run(battle,self,time);}
static void __fastcall Movie(void* self,void* time){Run(movie,self,time);}
static bool Install() {
    const BYTE battleBytes[]={0x40,0x57,0x48,0x83,0xEC,0x20,0x48,0x8B,0xF9,0x8B,0x49,0x44,0x83,0xF9,0x03};
    const BYTE movieBytes[]={0x40,0x57,0x48,0x83,0xEC,0x30,0x83,0x79,0x44,0x03,0x48,0x8B,0xF9,0x0F,0x84,0xF9,0x01,0x00,0x00};
    const bool a=Patch::Install(battle,0x44A9F0,(void*)&Battle,battleBytes,sizeof(battleBytes));
    // Relocate the near conditional branch at +13 (disp32 at +15, end +19).
    const bool b=Patch::Install(movie,0x44A7D0,(void*)&Movie,movieBytes,sizeof(movieBytes),true,15,19);
    return a&&b;
}
}
