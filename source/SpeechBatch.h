#pragma once
#include <string>
namespace SpeechBatch {
template<class Interrupt,class Append>
void Deliver(const std::wstring& primary,bool interrupt,const std::wstring& health,
             const std::wstring& hud,const std::wstring& ranks,bool active,
             Interrupt cancelAndSpeak,Append append){
    if(!active)return;
    if(!primary.empty()){if(interrupt)cancelAndSpeak(primary.c_str());else append(primary.c_str());}
    std::wstring supplemental;
    for(const auto* s:{&health,&hud,&ranks})if(!s->empty()){
        if(!supplemental.empty())supplemental+=L". ";supplemental+=*s;
    }
    if(!supplemental.empty())append(supplemental.c_str());
}
}
