#pragma once
#include "LeaderboardCharacterReader.h"
namespace LeaderboardCharacterHook {
static Patch::Hook openHook,cursorHook;
using OpenFn=void(__fastcall*)(void*);
using CursorFn=void(__fastcall*)(void*,int,int);
struct Snapshot {uintptr_t movie=0;int col=-1,row=-1;};
static Snapshot Read(void* self){
    Snapshot out;
    __try {auto p=(const BYTE*)self;out.movie=*reinterpret_cast<const uintptr_t*>(p+0x20);out.col=*reinterpret_cast<const int*>(p+0x2C);out.row=*reinterpret_cast<const int*>(p+0x30);}
    __except(EXCEPTION_EXECUTE_HANDLER){out={};}
    return out;
}
static void __fastcall Open(void* self){
    const auto before=Read(self);LeaderboardCharacterReader::Begin(before.movie);
    reinterpret_cast<OpenFn>(openHook.trampoline)(self);
    const auto after=Read(self);
    LeaderboardCharacterReader::Open(after.movie,after.col,after.row,GetTickCount64());
}
static void __fastcall Cursor(void* self,int column,int row){
    reinterpret_cast<CursorFn>(cursorHook.trampoline)(self,column,row);
    const auto state=Read(self);
    LeaderboardCharacterReader::Move(state.movie,state.col,state.row,GetTickCount64());
}
static bool Install(){
    const BYTE a[]={0x48,0x89,0x5C,0x24,0x10,0x48,0x89,0x6C,0x24,0x18,0x48,0x89,0x74,0x24,0x20};
    const BYTE b[]={0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xEC,0x20};
    if(!Patch::Install(openHook,0x4DCF40,(void*)&Open,a,sizeof(a)))return false;
    if(!Patch::Install(cursorHook,0x4DB260,(void*)&Cursor,b,sizeof(b))){Patch::Uninstall(openHook);return false;}
    return true;
}
}
