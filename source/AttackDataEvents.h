#pragma once
#include <cstring>
#include <cstdio>

namespace AttackDataEvents {

enum class Metric {
    CleanHit=0,
    CounterHit=1,
    WallHit=2,
    Punish=3
};

struct Event {
    int side=-1; // 0 = native L, 1 = native R
    Metric metric=Metric::CleanHit;
};

inline const char* NativeName(Metric metric) {
    switch(metric) {
    case Metric::CleanHit: return "CleanHit";
    case Metric::CounterHit: return "CounterHit";
    case Metric::WallHit: return "WallHit";
    case Metric::Punish: return "Punish";
    }
    return "";
}

inline const char* LocalizationKey(Metric metric) {
    // SW_UI_AttackData setup renders these keys in the same exact native
    // metric order as the path-format table: CleanHit, CounterHit, WallHit,
    // Punish.
    switch(metric) {
    case Metric::CleanHit: return "prc_578";
    case Metric::CounterHit: return "prc_579";
    case Metric::WallHit: return "prc_580";
    case Metric::Punish: return "prc_581";
    }
    return "";
}

inline bool ParseStart(const char* path,const char* state,Event& out) {
    out=Event{};
    if(!path || !state || std::strcmp(state,"Start")!=0)
        return false;

    static const Metric metrics[]={
        Metric::CleanHit, Metric::CounterHit, Metric::WallHit, Metric::Punish
    };
    static const char* sides[]={"L","R"};

    char expected[96]{};
    for(int side=0;side<2;++side) {
        for(Metric metric:metrics) {
            std::snprintf(expected,sizeof(expected),
                          "AttackData_%s_mc.%s_%s_mc",
                          sides[side],NativeName(metric),sides[side]);
            if(std::strcmp(path,expected)==0) {
                out.side=side;
                out.metric=metric;
                return true;
            }
        }
    }
    return false;
}

} // namespace AttackDataEvents
