#pragma once
#include "DescriptionReader.h"
#include <mutex>
#include <cstring>
#include <cwctype>
namespace StoryNarrative {
static std::mutex mutex;
static DescriptionReader::Page page;
static int kind=-1;
static std::wstring last;
static bool automatic=true;
static int cursor=-1;
static bool cursorPolish=false;
inline std::vector<std::wstring> Fragments(const std::wstring& text) {
    std::vector<std::wstring> parts;
    size_t begin=0;
    while(begin<text.size()) {
        while(begin<text.size() && iswspace(text[begin]))++begin;
        if(begin==text.size())break;
        size_t end=(std::min)(begin+400,text.size());
        if(end<text.size()) {
            size_t boundary=end;
            while(boundary>begin && !iswspace(text[boundary]))--boundary;
            if(boundary>begin)end=boundary;
            else if(text[end-1]>=0xD800 && text[end-1]<=0xDBFF)--end;
        }
        // Prefer a sentence break in the latter half of the fragment.
        for(size_t i=end;i>begin+200;--i) {
            if((text[i-1]==L'.'||text[i-1]==L'!'||text[i-1]==L'?') &&
               (i==text.size()||iswspace(text[i]))) {end=i;break;}
        }
        parts.push_back(text.substr(begin,end-begin));
        begin=end;
    }
    return parts;
}
inline void SetAutomatic(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex);
    automatic=enabled;
}
inline bool Automatic() {
    std::lock_guard<std::mutex> lock(mutex);
    return automatic;
}
inline bool Put(uintptr_t owner,int type,const std::wstring& text) {
    std::lock_guard<std::mutex> lock(mutex);
    if(!owner)return false;
    if(page.movie!=owner || kind!=type){page.Reset(owner);kind=type;last.clear();cursor=-1;}
    const bool changed=last!=text;
    if(changed)cursor=-1;
    last=text;
    page.Put(owner,"narrative",text,0);
    page.pending=false;
    return changed && !text.empty() && automatic;
}
inline std::wstring Read(int direction=0) {
    std::lock_guard<std::mutex> lock(mutex);
    if(!direction)return page.All();
    const bool polish=ModLanguage::polish.load();
    if(cursorPolish!=polish){cursor=-1;cursorPolish=polish;}
    const auto parts=Fragments(ModLanguage::Render(page.All(),polish));
    if(parts.empty())return L"";
    const int count=(int)parts.size();
    cursor=cursor<0?(direction<0?count-1:0):(cursor+(direction<0?-1:1)+count)%count;
    return std::to_wstring(cursor+1)+T7_TEXT(L" of ",L" z ")+std::to_wstring(count)+L". "+parts[cursor];
}
inline void State(uintptr_t owner,const char* path,const char* state) {
    if(!path||!state||std::strcmp(path,"_root")!=0)return;
    std::lock_guard<std::mutex> lock(mutex);
    if(std::strcmp(state,"Start")==0 || (std::strcmp(state,"End")==0 && page.movie==owner)) {
        page.Reset();last.clear();kind=-1;cursor=-1;
    }
}
}
