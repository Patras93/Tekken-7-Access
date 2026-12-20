#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <string>

// V3.20.8 SAFE: immediate ULTIMATE TEKKEN BOWL menu cursor model.
//
// All caller RVAs below were verified in the supplied tekken.zip. They are
// filters inside hooks that are already installed by TekkenAccessibility;
// this module does not install a hook of its own.
namespace BowlMenuCursor {

constexpr std::uintptr_t RVA_MAIN_SELECT_RETURN = 0x0045A74A;
constexpr std::uintptr_t RVA_SUB_SELECT_RETURN  = 0x0045A7FA;
constexpr std::uintptr_t RVA_MAIN_TEXT_RETURN   = 0x0045BCAE;
constexpr std::uintptr_t RVA_SUB_TEXT_RETURN_A  = 0x0045A95D;
constexpr std::uintptr_t RVA_SUB_TEXT_RETURN_B  = 0x0045AAAD;

constexpr int MAIN_COUNT = 14;
constexpr int SUB_COUNT = 10;

struct Cache {
    std::uintptr_t owner=0;
    std::array<std::wstring,MAIN_COUNT> main{};
    std::array<std::wstring,SUB_COUNT> sub{};

    void Reset() {
        owner=0;
        for(auto& s:main) s.clear();
        for(auto& s:sub) s.clear();
    }

    void Bind(std::uintptr_t nextOwner) {
        if(nextOwner && owner!=nextOwner) {
            Reset();
            owner=nextOwner;
        }
    }
};

inline Cache cache;

inline int ParseIndexAfterPrefix(const char* path,const char* prefix,int limit) {
    if(!path||!prefix||limit<=0) return -1;
    const std::size_t n=std::strlen(prefix);
    if(std::strncmp(path,prefix,n)!=0) return -1;
    const char* p=path+n;
    if(*p<'0'||*p>'9') return -1;
    unsigned value=0;
    while(*p>='0'&&*p<='9') {
        value=value*10u+static_cast<unsigned>(*p-'0');
        if(value>=static_cast<unsigned>(limit)) return -1;
        ++p;
    }
    // Exact native menu fields/clips end immediately after the numeric index.
    // This intentionally rejects the renderer's *_Glow companion fields.
    if(*p!='\0') return -1;
    return static_cast<int>(value);
}

inline int MainTextIndex(const char* path) {
    return ParseIndexAfterPrefix(path,"$Main",MAIN_COUNT);
}
inline int SubTextIndex(const char* path) {
    return ParseIndexAfterPrefix(path,"$Sub",SUB_COUNT);
}
inline int MainAnimationIndex(const char* path) {
    return ParseIndexAfterPrefix(path,"Menu_mc.MainMenu_mc.Main",MAIN_COUNT);
}
inline int SubAnimationIndex(const char* path) {
    return ParseIndexAfterPrefix(path,"Menu_mc.SubMenu_mc.SubMenu_Base_mc.Sub",SUB_COUNT);
}

inline bool Capture(std::uintptr_t caller,std::uintptr_t owner,const char* path,
                    const std::wstring& label) {
    if(!owner||label.empty()) return false;
    int index=-1;
    bool main=false;
    if(caller==RVA_MAIN_TEXT_RETURN) {
        index=MainTextIndex(path);
        main=true;
    } else if(caller==RVA_SUB_TEXT_RETURN_A || caller==RVA_SUB_TEXT_RETURN_B) {
        index=SubTextIndex(path);
    } else {
        return false;
    }
    if(index<0) return false;
    cache.Bind(owner);
    if(main) cache.main[static_cast<std::size_t>(index)]=label;
    else cache.sub[static_cast<std::size_t>(index)]=label;
    return true;
}

inline std::wstring Selected(std::uintptr_t caller,std::uintptr_t owner,
                             const char* path,const char* state) {
    if(!owner||!path||!state||std::strcmp(state,"Select")!=0) return {};
    if(cache.owner!=owner) return {};
    if(caller==RVA_MAIN_SELECT_RETURN) {
        const int index=MainAnimationIndex(path);
        return index>=0 ? cache.main[static_cast<std::size_t>(index)] : std::wstring{};
    }
    if(caller==RVA_SUB_SELECT_RETURN) {
        const int index=SubAnimationIndex(path);
        return index>=0 ? cache.sub[static_cast<std::size_t>(index)] : std::wstring{};
    }
    return {};
}

inline void Reset() { cache.Reset(); }

} // namespace BowlMenuCursor
