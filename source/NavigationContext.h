#pragma once
#include "ModLanguage.h"
#include <string>

// Speech-only navigation context derived exclusively from native game indices/counts.
// No menu names or semantics are invented here.
namespace NavigationContext {
inline std::wstring Position(int zeroBased,int count) {
    if (zeroBased<0 || count<=0 || zeroBased>=count) return L"";
    return L", "+std::to_wstring(zeroBased+1)+T7_TEXT(L" of ",L" z ")+std::to_wstring(count);
}
inline void Append(std::wstring& speech,int zeroBased,int count) {
    const auto p=Position(zeroBased,count);
    if (!p.empty()) speech+=p;
}
}
