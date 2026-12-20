#pragma once
#include "ModLanguage.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

namespace RoomPresence {
struct Member {
    std::uint16_t id=0;
    std::wstring name;
    bool operator==(const Member& other) const { return id==other.id && name==other.name; }
};
using Names = std::array<Member,6>;

struct Tracker {
    std::uintptr_t owner=0;
    Names previous{};

    std::wstring Update(std::uintptr_t movie,const Names& names) {
        if(!movie || movie!=owner) {
            owner=movie;
            previous=names;
            return {};
        }
        std::wstring speech;
        auto announce=[&](const Names& from,const Names& other,const wchar_t* suffix) {
            for(auto it=from.begin();it!=from.end();++it) {
                if(it->name.empty() || std::find(from.begin(),it,*it)!=it ||
                   std::find(other.begin(),other.end(),*it)!=other.end()) continue;
                if(!speech.empty()) speech+=L" ";
                speech+=it->name;
                speech+=suffix;
            }
        };
        announce(previous,names,T7_TEXT(L" left the room.",L" opuszcza pokój."));
        announce(names,previous,T7_TEXT(L" joined the room.",L" dołącza do pokoju."));
        previous=names;
        return speech;
    }
};
}
