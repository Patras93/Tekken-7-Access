#pragma once
#include "ModLanguage.h"
#include <cstddef>
#include <string>

namespace FrameDataSpeech {
inline std::wstring Compose(int player,
                            const std::wstring* labels,
                            const std::wstring* values,
                            std::size_t count=4) {
    if (player < 0 || player > 1 || !labels || !values || count==0)
        return L"";

    std::wstring speech;
    bool any=false;
    for (std::size_t i=0;i<count;i++) {
        if (values[i].empty())
            continue;
        if (!any) {
            speech=T7_TEXT(L"Frame data, player ",L"Dane klatkowe, gracz ")+
                   std::to_wstring(player+1);
        }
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
