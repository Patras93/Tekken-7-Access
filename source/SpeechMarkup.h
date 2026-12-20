#pragma once
#include <string>
#include <cwctype>
namespace SpeechMarkup {
// Remove paired Scaleform font markup, never arbitrary angle-bracket text.
inline std::wstring Clean(std::wstring text) {
    size_t pos=0;
    while((pos=text.find(L"<",pos))!=std::wstring::npos) {
        const size_t end=text.find(L'>',pos+1);
        if(end==std::wstring::npos) break;
        auto tag=text.substr(pos+1,end-pos-1);
        for(auto& c:tag)c=(wchar_t)towlower(c);
        if(tag.compare(0,5,L"font ")!=0 || tag.find(L"color")==std::wstring::npos) {++pos;continue;}
        size_t close=end+1;
        for(;close<text.size();++close) {
            if(text[close]!=L'<')continue;
            auto candidate=text.substr(close,7);
            for(auto& c:candidate)c=(wchar_t)towlower(c);
            if(candidate==L"</font>")break;
        }
        if(close==text.size()){++pos;continue;}
        const size_t closeStart=close>0 && text[close-1]==L'\\'?close-1:close;
        text.erase(closeStart,close+7-closeStart);
        const size_t openStart=pos>0 && text[pos-1]==L'\\'?pos-1:pos;
        text.erase(openStart,end+1-openStart);
        pos=openStart;
    }
    return text;
}
}
