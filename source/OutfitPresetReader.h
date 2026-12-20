#pragma once
#include "ModLanguage.h"
#include <cstring>
#include <map>
#include <string>

namespace OutfitPresetReader {
inline int Panel(const char* path,int player,bool empty) {
    if(!path || player<0 || player>1)return -1;
    const char* prefix=empty?(player?"$EmptyText_R":"$EmptyText_L"):(player?"$Slot_R":"$Slot_L");
    const auto length=std::strlen(prefix);
    if(std::strncmp(path,prefix,length)!=0)return -1;
    const auto index=path[length];
    return index>='0' && index<='4' && !path[length+1]?index-'0':-1;
}

struct Selection {
    std::map<int,std::wstring> labels;
    std::wstring last;

    void Capture(int first,int scroll,int panel,int count,const std::wstring& label) {
        if(first<0 || first>=count || panel<0 || panel>4)return;
        const auto absolute=static_cast<long long>(first)-(scroll>0?1:0)+panel;
        if(absolute>=0 && absolute<count)labels[static_cast<int>(absolute)]=label;
    }

    std::wstring Read(int slot,int count) {
        if(slot<0 || slot>=count){last.clear();return {};}
        std::wstring speech=T7_TEXT(L"Outfit ",L"Strój ")+std::to_wstring(slot+1);
        const auto label=labels.find(slot);
        if(label!=labels.end() && !label->second.empty())speech+=L". "+label->second;
        if(speech==last)return {};
        last=speech;
        return speech;
    }
};
}
