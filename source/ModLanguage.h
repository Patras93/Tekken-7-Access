#pragma once
#include <string>
#include <atomic>
// Bilingual spans survive cached descriptions and never match ordinary player names.
// Tests of independent readers use English literals; integration tests enable spans.
#ifdef T7_LANGUAGE_TOKENS
#define T7_TEXT(en,pl) L"\uE000" en L"\uE001" pl L"\uE002"
#else
#define T7_TEXT(en,pl) en
#endif
namespace ModLanguage {
inline std::atomic<bool> polish{false};
inline std::wstring Escape(std::wstring s){for(auto& c:s)if(c>=0xE000&&c<=0xE002)c=L' ';return s;}
inline std::wstring Span(const std::wstring& en,const std::wstring& pl){
    return L"\uE000"+Escape(en)+L"\uE001"+Escape(pl)+L"\uE002";
}
inline std::wstring Render(const std::wstring& text,bool pl){
    std::wstring out;
    for(size_t i=0;i<text.size();){
        if(text[i]!=0xE000){if(text[i]!=0xE001&&text[i]!=0xE002)out+=text[i];++i;continue;}
        const auto middle=text.find(wchar_t(0xE001),i+1),end=text.find(wchar_t(0xE002),i+1);
        if(middle==std::wstring::npos||end==std::wstring::npos||middle>end){++i;continue;}
        out+=pl?text.substr(middle+1,end-middle-1):text.substr(i+1,middle-i-1);i=end+1;
    }
    return out;
}
inline std::wstring Render(const std::wstring& text){return Render(text,polish.load());}
inline const wchar_t* PolishSecondsForm(unsigned value,bool ago=false){
    if(value==1) return ago?L"sekundę":L"sekunda";
    const unsigned mod10=value%10,mod100=value%100;
    if(mod10>=2&&mod10<=4 && !(mod100>=12&&mod100<=14)) return L"sekundy";
    return L"sekund";
}
inline std::wstring Seconds(unsigned value){
    const std::wstring n=std::to_wstring(value);
    const std::wstring en=n+(value==1?L" second":L" seconds");
    const std::wstring pl=n+L" "+PolishSecondsForm(value,false);
    return Span(en,pl);
}
inline std::wstring SecondsAgo(unsigned value){
    const std::wstring n=std::to_wstring(value);
    const std::wstring en=n+(value==1?L" second ago":L" seconds ago");
    const std::wstring pl=n+L" "+PolishSecondsForm(value,true)+L" temu";
    return Span(en,pl);
}
struct ToggleKey {
    bool previous=false;
    bool Poll(bool foreground,bool control,bool shift,bool alt,bool key){
        const bool down=foreground&&control&&!shift&&!alt&&key;
        const bool edge=down&&!previous;previous=key;return edge;
    }
};
}
