#pragma once
#include <array>
#include <string>
#include <cstring>
#include <cstdint>
namespace TreasureReader {
struct Reader {
    uintptr_t movie=0;
    std::string root;
    std::array<std::wstring,3> boxes{};
    void Reset(){movie=0;root.clear();boxes={};}
    bool Capture(uintptr_t caller,uintptr_t owner,const char* path,const char* state){
        if(caller!=0x53D6CC||!owner||!path||!state)return false;
        const std::string full(path);
        for(int count=1;count<=3;++count){
            const auto prefix="_root.Lightning_"+std::to_string(count)+"_mc";
            for(int box=1;box<=count;++box){
                if(full!=prefix+".Box_"+std::to_string(box)+"_mc.TreasureBox_0_mc")continue;
                if(movie!=owner||root!=prefix){Reset();movie=owner;root=prefix;}
                const char* valid[]={"Normal","Red","Silver","Gold","Rainbow"};
                for(auto v:valid)if(!std::strcmp(state,v)){
                    boxes[box-1]=std::wstring(v,v+std::strlen(v));return true;
                }
                boxes[box-1].clear();return true;
            }
        }
        return false;
    }
    std::wstring Start(uintptr_t caller,uintptr_t owner,const char* path,const char* state){
        if(caller!=0x53D740||!path||!state||std::strcmp(state,"Start")||owner!=movie||root!=path)return {};
        std::wstring speech;
        for(const auto& box:boxes)if(!box.empty()){if(!speech.empty())speech+=L". ";speech+=box;}
        Reset();return speech;
    }
};
}
