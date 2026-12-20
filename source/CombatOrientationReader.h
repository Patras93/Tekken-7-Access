#pragma once
#include "CombatPositionReader.h"
#include "ModLanguage.h"
#include <cstdint>
#include <mutex>
#include <string>

namespace CombatOrientationReader {
using CombatPositionReader::SidePair;
using CombatPositionReader::FightIdentity;

class Tracker {
public:
    static constexpr uint64_t STABILITY_MS=80;
    static constexpr uint64_t INVALID_RESET_MS=500;

    bool Enabled() const { return enabled_; }

    std::wstring Toggle(const SidePair& current,const FightIdentity* identity=nullptr) {
        enabled_=!enabled_;
        candidate_={};
        candidateSince_=0;
        invalidSince_=0;
        haveStable_=false;
        stable_={};
        haveIdentity_=false;
        identity_={};
        if(!enabled_)
            return T7_TEXT(L"Automatic side change announcements off.",
                           L"Automatyczne komunikaty o zmianie stron wyłączone.");
        if(current.valid()) {
            stable_=current;
            haveStable_=true;
            if(identity && identity->valid()) { identity_=*identity; haveIdentity_=true; }
            if(current.p1==CombatPositionReader::Side::Left)
                return T7_TEXT(L"Automatic side change announcements on. 1P left, 2P right.",
                               L"Automatyczne komunikaty o zmianie stron włączone. Gracz 1 po lewej, gracz 2 po prawej.");
            return T7_TEXT(L"Automatic side change announcements on. 1P right, 2P left.",
                           L"Automatyczne komunikaty o zmianie stron włączone. Gracz 1 po prawej, gracz 2 po lewej.");
        }
        return T7_TEXT(L"Automatic side change announcements on. Side orientation unavailable.",
                       L"Automatyczne komunikaty o zmianie stron włączone. Nie można odczytać orientacji stron.");
    }

    std::wstring Observe(const SidePair& current,uint64_t now,const FightIdentity* identity=nullptr) {
        if(!enabled_) return L"";
        if(!current.valid()) {
            // Ignore short transitional states so a cross-up is not lost just because
            // the game exposes a temporary non-0/1 pair.  Sustained invalid data is
            // treated as leaving/loading a fight and clears the baseline.
            candidate_={};
            candidateSince_=0;
            if(!invalidSince_) invalidSince_=now;
            if(now-invalidSince_>=INVALID_RESET_MS) {
                haveStable_=false;
                stable_={};
                haveIdentity_=false;
                identity_={};
            }
            return L"";
        }
        invalidSince_=0;
        if(identity && identity->valid()) {
            if(!haveIdentity_ || *identity!=identity_) {
                identity_=*identity;
                haveIdentity_=true;
                stable_=current;
                haveStable_=true;
                candidate_={};
                candidateSince_=0;
                return L"";
            }
        }
        if(!haveStable_) {
            stable_=current;
            haveStable_=true;
            candidate_={};
            candidateSince_=0;
            return L"";
        }
        if(current==stable_) {
            candidate_={};
            candidateSince_=0;
            return L"";
        }
        if(current!=candidate_) {
            candidate_=current;
            candidateSince_=now;
            return L"";
        }
        if(now-candidateSince_<STABILITY_MS) return L"";
        stable_=current;
        candidate_={};
        candidateSince_=0;
        return CombatPositionReader::SideChangeText(stable_);
    }

    void ResetObservation() {
        haveStable_=false;
        stable_={};
        candidate_={};
        candidateSince_=0;
        invalidSince_=0;
        haveIdentity_=false;
        identity_={};
    }

private:
    bool enabled_=false;
    bool haveStable_=false;
    SidePair stable_{};
    SidePair candidate_{};
    uint64_t candidateSince_=0;
    uint64_t invalidSince_=0;
    bool haveIdentity_=false;
    FightIdentity identity_{};
};

static std::mutex gMutex;
static Tracker gTracker;

inline std::wstring Toggle(uintptr_t moduleBase) {
    SidePair sides; FightIdentity identity;
    CombatPositionReader::ReadSidePair(moduleBase,sides,&identity);
    std::lock_guard<std::mutex> guard(gMutex);
    return gTracker.Toggle(sides,&identity);
}

inline std::wstring Flush(uintptr_t moduleBase,uint64_t now,bool foreground) {
    std::lock_guard<std::mutex> guard(gMutex);
    if(!foreground) { gTracker.ResetObservation(); return L""; }
    if(!gTracker.Enabled()) return L"";
    SidePair sides; FightIdentity identity;
    CombatPositionReader::ReadSidePair(moduleBase,sides,&identity);
    return gTracker.Observe(sides,now,&identity);
}

inline void ResetObservation() {
    std::lock_guard<std::mutex> guard(gMutex);
    gTracker.ResetObservation();
}
}
