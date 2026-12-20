#pragma once
#include "ModLanguage.h"
#include <cstddef>
#include <string>

namespace AttackDataSummarySpeech {
inline std::wstring Compose(int side,
                            const std::wstring* labels,
                            const std::wstring* values,
                            std::size_t count=5) {
    if (side < 0 || side > 1 || !labels || !values || count==0)
        return L"";

    std::wstring speech=T7_TEXT(L"Attack data, ",L"Dane ataku, ");
    speech+=side==0 ? T7_TEXT(L"left",L"lewo")
                    : T7_TEXT(L"right",L"prawo");

    bool any=false;
    for (std::size_t i=0;i<count;i++) {
        if (values[i].empty())
            continue;
        speech+=L". ";
        if (!labels[i].empty()) {
            speech+=labels[i];
            speech+=L": ";
        }
        speech+=values[i];
        any=true;
    }
    return any?speech:L"";
}
}
