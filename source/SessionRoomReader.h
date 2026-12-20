#pragma once
#include "ModLanguage.h"
#include <array>
#include <string>
#include <cstdint>

namespace SessionRoomReader {

enum Field {
    Player=0,
    Wins,
    WinRate,
    Title,
    Language,
    Character,
    Rank,
    Connection,
    Area,
    FieldCount
};

inline int Index(const char* path,const char* prefix,int max=5) {
    if(!path||!prefix) return -1;
    const size_t n=std::char_traits<char>::length(prefix);
    if(std::char_traits<char>::compare(path,prefix,n)!=0) return -1;
    const char* p=path+n;
    if(*p<'0'||*p>'9') return -1;
    int v=0;
    while(*p>='0'&&*p<='9') {
        v=v*10+(*p-'0');
        ++p;
        if(v>max) return -1;
    }
    return *p=='\0' ? v : -1;
}

struct Cache {
    uintptr_t movie=0;
    int selected=-1;
    uint64_t generation=0;
    std::array<std::array<std::wstring,FieldCount>,6> rows{};

    void Reset(uintptr_t newMovie=0) {
        movie=newMovie;
        selected=-1;
        generation=0;
        for(auto& r:rows) for(auto& v:r) v.clear();
    }
    void Bind(uintptr_t newMovie) {
        if(movie!=newMovie) Reset(newMovie);
    }
    bool Select(uintptr_t newMovie,int row) {
        Bind(newMovie);
        const int next=(row>=0&&row<6)?row:-1;
        if(next==selected) return false;
        selected=next;
        ++generation;
        return true;
    }
    bool Put(uintptr_t newMovie,int row,Field field,const std::wstring& value) {
        if(row<0||row>=6||field<0||field>=FieldCount) return false;
        Bind(newMovie);
        if(rows[row][field]==value) return false;
        rows[row][field]=value;
        return true;
    }
    void ClearRow(uintptr_t newMovie,int row) {
        if(row<0||row>=6) return;
        Bind(newMovie);
        for(auto& value:rows[row]) value.clear();
    }
    std::wstring RowText(int row) const {
        if(row<0||row>=6) return {};
        const auto& r=rows[row];
        std::wstring out;
        auto add=[&](const wchar_t* label,const std::wstring& value) {
            if(value.empty()) return;
            if(!out.empty()) out+=L". ";
            if(label&&*label){out+=label;out+=L": ";}
            out+=value;
        };
        add(T7_TEXT(L"Player",L"Gracz"),r[Player]);
        add(T7_TEXT(L"Character",L"Postać"),r[Character]);
        add(T7_TEXT(L"Rank",L"Ranga"),r[Rank]);
        add(T7_TEXT(L"Wins",L"Wygrane"),r[Wins]);
        add(T7_TEXT(L"Win rate",L"Procent wygranych"),r[WinRate]);
        add(T7_TEXT(L"Title",L"Tytuł"),r[Title]);
        add(T7_TEXT(L"Language",L"Język"),r[Language]);
        add(nullptr,r[Connection]);
        add(nullptr,r[Area]);
        return out;
    }
};

} // namespace SessionRoomReader
