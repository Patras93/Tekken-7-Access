#include "ModLanguage.h"
#pragma once
namespace PaletteReader {
// Event numbers are one-based: native dispatcher decrements the event type
// before indexing its jump table at 0x46F9F4.
static thread_local int gDepth=0;
static void* gSelf=nullptr;
static bool gActive=false;
static int gMode=0,gX=0,gY=0,gGradX=0,gGradY=0,gCustom=0,gPart=-1;
static std::wstring gLast;
static std::wstring Current() {
    std::wstring s=T7_TEXT(L"Color palette. ",L"Paleta kolorów. ");
    if(gMode==0){
        const int number=gY*8+gX+1;
        s+=T7_TEXT(L"Swatch ",L"Próbka ")+std::to_wstring(number)+T7_TEXT(L" of 72, column ",L" z 72, kolumna ")+std::to_wstring(gX+1)+T7_TEXT(L", row ",L", wiersz ")+std::to_wstring(gY+1);
    }
    if(gMode==1)s+=T7_TEXT(L"Gradient, horizontal ",L"Gradient, pozycja pozioma ")+std::to_wstring(gGradX)+T7_TEXT(L", vertical ",L", pionowa ")+std::to_wstring(gGradY);
    if(gMode==2)s+=T7_TEXT(L"Saved color ",L"Zapisany kolor ")+std::to_wstring(gCustom+1)+T7_TEXT(L" of 15",L" z 15");
    if(gPart>=0)s+=T7_TEXT(L". Color area ",L". Obszar kolorowania ")+std::to_wstring(gPart+1);
    return s;
}
static void Before(void* self,int type) {
    ++gDepth;
    if(self!=gSelf || type==41 || type==1 || type==2){gSelf=self;gActive=type==41;gMode=0;gX=gY=gGradX=gGradY=gCustom=0;gPart=-1;gLast.clear();}
}
static void After(int type,int a,int b) {
    if(gActive) {
        switch(type) {
        case 42:case 51:gMode=1;break;
        case 43:case 50:gMode=0;break;
        case 52:gMode=2;break;
        case 45:if(a>=0&&a<=4096&&b>=0&&b<=4096){gMode=1;gGradX=a;gGradY=b;}break;
        case 46:if(a>=0&&a<8&&b>=0&&b<9){gMode=0;gX=a;gY=b;}break;
        case 48:if(a>=0&&a<15){gMode=2;gCustom=a;}break;
        case 53:if(a>=0&&a<64)gPart=a;break;
        case 55:gActive=false;gLast.clear();break;
        }
    }
    if(gDepth>0)--gDepth;
    if(gDepth==0&&gActive) {
        const auto s=Current();
        if(s!=gLast){gLast=s;T7Speech::SayInterrupt(s.c_str());}
    }
}
}
