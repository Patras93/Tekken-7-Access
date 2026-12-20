#include "ModLanguage.h"
#pragma once
// Native SW_UI_QTE_XBOX: command write precedes Start/Success/Failed.
namespace QteReader {
static void* gMovie=nullptr;
static std::wstring gCommand;
static bool Handle(uintptr_t caller,void* movie,const char* path,const char* state) {
    if(!path||!state) return false;
    if(caller==0x52288B && std::strcmp(path,"CommandArea_mc.CommandBase_ADD_mc")==0) {
        gMovie=movie;gCommand.clear();
        if(std::strcmp(state,"Y")==0) gCommand=L"Y";
        if(std::strcmp(state,"X")==0) gCommand=L"X";
        if(std::strcmp(state,"RB")==0) gCommand=L"RB";
        if(std::strcmp(state,"Right")==0) gCommand=T7_TEXT(L"Right direction",L"Kierunek w prawo");
        return true;
    }
    if(std::strcmp(path,"CommandArea_mc")!=0) return false;
    if(caller==0x522976 && std::strcmp(state,"Off")==0) {
        gMovie=nullptr;gCommand.clear();return true;
    }
    if(caller==0x52293C && std::strcmp(state,"Start")==0) {
        auto speech=std::wstring(L"QTE. ");
        speech+=(gMovie==movie && !gCommand.empty())?gCommand:T7_TEXT(L"Unrecognized command icon",L"Nierozpoznana ikona polecenia");
        gCommand.clear();
        T7Speech::SayInterrupt(speech.c_str());return true;
    }
    if(caller==0x522902 && std::strcmp(state,"Success")==0) {
        gMovie=nullptr;gCommand.clear();T7Speech::SayInterrupt(T7_TEXT(L"QTE. Success.",L"QTE. Sukces."));return true;
    }
    if(caller==0x5228C1 && std::strcmp(state,"Failed")==0) {
        gMovie=nullptr;gCommand.clear();T7Speech::SayInterrupt(T7_TEXT(L"QTE. Failed.",L"QTE. Niepowodzenie."));return true;
    }
    return false;
}
}
