#include "ModLanguage.h"
#pragma once
#include <vector>
#include <string>
#include <cstdint>
#include <algorithm>

// Copies text only; never retains or dereferences native UI objects.
namespace DescriptionReader {
struct Field { std::string path; std::wstring text; };
class Page {
public:
    uintptr_t movie=0;
    std::vector<Field> fields;
    std::wstring lastAuto;
    uint64_t changed=0;
    int cursor=-1;
    bool pending=false;
    void Reset(uintptr_t id=0) {
        movie=id;fields.clear();lastAuto.clear();changed=0;cursor=-1;pending=false;
    }
    void Put(uintptr_t id,const std::string& path,const std::wstring& text,uint64_t now) {
        if(movie!=id) Reset(id);
        auto it=std::find_if(fields.begin(),fields.end(),[&](const Field& f){return f.path==path;});
        if(text.empty()) {
            if(it!=fields.end()) { fields.erase(it);cursor=-1;pending=true;changed=now; }
            return;
        }
        if(it!=fields.end() && it->text==text) return;
        if(it!=fields.end()) it->text=text;
        else { if(fields.size()==128) fields.erase(fields.begin());fields.push_back({path,text}); }
        changed=now;pending=true;cursor=-1;
    }
    std::wstring All() const {
        std::wstring result;
        std::vector<std::wstring> seen;
        for(const auto& f:fields) {
            if(std::find(seen.begin(),seen.end(),f.text)!=seen.end()) continue;
            seen.push_back(f.text);
            if(!result.empty()) result+=L". ";result+=f.text;
        }
        return result;
    }
    std::wstring Step(int direction) {
        if(fields.empty()) return T7_TEXT(L"No descriptions on this screen.",L"Brak opisów na bieżącym ekranie.");
        const int n=(int)fields.size();
        cursor=cursor<0?(direction<0?n-1:0):(cursor+direction+n)%n;
        return std::to_wstring(cursor+1)+T7_TEXT(L" of ",L" z ")+std::to_wstring(n)+L". "+fields[cursor].text;
    }
    std::wstring Flush(uint64_t now,bool enabled) {
        if(!pending || now-changed<350) return L"";
        pending=false;
        const auto s=All();
        if(!enabled || s==lastAuto) return L"";
        lastAuto=s;return s;
    }
};
}
