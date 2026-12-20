#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <mutex>

// V3.20.14 SAFE
// Online VS/loading opponent cache and paced direct-pair delivery. This module installs no hook. It receives
// character names already decoded from native Online records by the existing
// Ranked/Player Match readers, then consumes the already-hooked SwfMakuai
// $playername_L/$playername_R setter only as a one-shot loading-screen signal.
namespace OnlineVersusLoadingReader {

constexpr std::uintptr_t RVA_MAKUAI_PLAYERNAME_RETURN = 0x004D4646;
constexpr unsigned long long MAX_OPPONENT_AGE_MS = 180000ULL;
constexpr unsigned long long DIRECT_PAIR_SETTLE_MS = 1100ULL;
constexpr unsigned long long MAX_DIRECT_AGE_MS = 5000ULL;

enum class SourceKind : int {
    None = 0,
    RankedOrQuickMatch = 1,
    PlayerMatchSearch = 2
};

struct CaptureResult {
    bool handled = false;
    bool ready = false;
    std::wstring opponent;
};

struct State {
    bool onlineMode = false;
    SourceKind source = SourceKind::None;
    std::uintptr_t sourceOwner = 0;
    int sourceRow = -1;
    std::wstring opponent;
    std::uint64_t generation = 0;
    unsigned long long armedAt = 0;
    std::uintptr_t spokenMakuaiOwner = 0;
    std::uint64_t spokenGeneration = ~0ULL;
    std::uintptr_t directMakuaiOwner = 0;
    int directLeftId = -1;
    int directRightId = -1;
    std::uint64_t directSourceGeneration = 0;
    std::wstring pendingDirectSpeech;
    std::uintptr_t nicknamePointers[2]{};
    std::wstring directFighters[2];
    std::wstring displayedNicknames[2];
    unsigned long long pendingDirectReadyAt = 0;
    unsigned long long pendingDirectQueuedAt = 0;
};

inline State state;
inline std::mutex stateMutex;

// Locked helpers never invoke game functions, localization, or speech.
inline void ClearPendingLocked() {
    state.pendingDirectSpeech.clear();
    for(int side=0;side<2;++side){
        state.nicknamePointers[side]=0;
        state.directFighters[side].clear();
        state.displayedNicknames[side].clear();
    }
    state.pendingDirectReadyAt=0;
    state.pendingDirectQueuedAt=0;
}
inline void ForgetOpponentLocked() {
    state.source=SourceKind::None;
    state.sourceOwner=0;
    state.sourceRow=-1;
    state.opponent.clear();
    state.armedAt=0;
    ++state.generation;
    state.spokenMakuaiOwner=0;
    state.spokenGeneration=~0ULL;
}

inline void Close(std::uintptr_t movie) {
    if(!movie)return;
    std::lock_guard<std::mutex> lock(stateMutex);
    if(state.sourceOwner==movie)ForgetOpponentLocked();
    if(state.directMakuaiOwner==movie) {
        ClearPendingLocked();
        state.directMakuaiOwner=0;
        state.directLeftId=state.directRightId=-1;
        if(state.generation==state.directSourceGeneration)ForgetOpponentLocked();
    }
    if(state.spokenMakuaiOwner==movie && state.spokenGeneration==state.generation)
        ForgetOpponentLocked();
    // Keep Online mode armed: account-name fields are never fighter names.
}

inline void Reset() {
    std::lock_guard<std::mutex> lock(stateMutex);
    state = State{};
}

// The verified constructor helper runs once per new Makuai screen. Reset
// deduplication even for reused addresses; preserve the source-to-VS handoff.
inline void BeginLoading(std::uintptr_t movie) {
    if(!movie)return;
    std::lock_guard<std::mutex> lock(stateMutex);
    ClearPendingLocked();
    state.directMakuaiOwner=0;
    state.directLeftId=state.directRightId=-1;
    state.spokenMakuaiOwner=0;
    state.spokenGeneration=~0ULL;
}

inline void EnterOnline(unsigned long long now) {
    std::lock_guard<std::mutex> lock(stateMutex);
    state = State{};
    state.onlineMode = true;
    state.armedAt = now;
}

inline bool IsOnlineMode() {
    std::lock_guard<std::mutex> lock(stateMutex);
    return state.onlineMode;
}

inline bool IsDirectMakuaiOwner(std::uintptr_t makuaiOwner) {
    std::lock_guard<std::mutex> lock(stateMutex);
    return makuaiOwner && state.directMakuaiOwner==makuaiOwner;
}

inline bool MarkDirectPairLocked(std::uintptr_t makuaiOwner,int leftId,int rightId) {
    // V3.20.16 SAFE: the direct SwfMakuai helper is shared by Online and
    // Offline battle loading. Do not gate direct-pair dedupe on Online mode.
    if(!makuaiOwner || leftId<0 || rightId<0) return false;
    if(state.directMakuaiOwner==makuaiOwner && state.directLeftId==leftId && state.directRightId==rightId) return false;
    state.directMakuaiOwner=makuaiOwner;
    state.directLeftId=leftId;
    state.directRightId=rightId;
    state.directSourceGeneration=state.generation;
    return true;
}

inline bool MarkDirectPairSpoken(std::uintptr_t makuaiOwner,int leftId,int rightId) {
    std::lock_guard<std::mutex> lock(stateMutex);
    return MarkDirectPairLocked(makuaiOwner,leftId,rightId);
}

// V3.20.14 SAFE: SwfMakuai is created before several loading-screen text
// writes finish. Queue the already-proven native fighter pair and let the
// existing accessibility worker speak it after a short settle period. This
// keeps the pair out of the hot hook and makes it the last primary loading
// announcement instead of letting later redraw text immediately interrupt it.
inline bool QueueDirectSpeech(std::uintptr_t makuaiOwner,int leftId,int rightId,
                              const std::wstring& speech,unsigned long long now,
                              std::uintptr_t leftNick=0,std::uintptr_t rightNick=0,
                              const std::wstring& left={},const std::wstring& right={}) {
    std::lock_guard<std::mutex> lock(stateMutex);
    if(speech.empty() || !MarkDirectPairLocked(makuaiOwner,leftId,rightId))
        return false;
    ClearPendingLocked();
    state.pendingDirectSpeech=speech;
    if(state.onlineMode){
        state.nicknamePointers[0]=leftNick;
        state.nicknamePointers[1]=rightNick;
        state.directFighters[0]=left;
        state.directFighters[1]=right;
    }
    state.pendingDirectReadyAt=now+DIRECT_PAIR_SETTLE_MS;
    state.pendingDirectQueuedAt=now;
    return true;
}

inline void ObserveDisplayedNickname(std::uintptr_t movie,int side,std::uintptr_t text,
                                     const std::wstring& nickname) {
    std::lock_guard<std::mutex> lock(stateMutex);
    if(side<0 || side>1 || movie!=state.directMakuaiOwner || state.pendingDirectSpeech.empty())return;
    state.displayedNicknames[side]=text && text==state.nicknamePointers[side]?nickname:std::wstring();
}

inline std::wstring FlushDirectSpeech(unsigned long long now,bool active,const wchar_t* versus=L" versus ") {
    std::lock_guard<std::mutex> lock(stateMutex);
    if(!active || (!state.pendingDirectSpeech.empty() && now>=state.pendingDirectQueuedAt &&
       now-state.pendingDirectQueuedAt>MAX_DIRECT_AGE_MS)) {
        ClearPendingLocked();
        return {};
    }
    // The worker may have sampled time just before the producer took the lock.
    // Such a sample waits for the next poll instead of discarding the new pair.
    if(state.pendingDirectSpeech.empty() || now<state.pendingDirectQueuedAt || now<state.pendingDirectReadyAt)
        return {};
    auto out=state.pendingDirectSpeech;
    if(!state.displayedNicknames[0].empty() || !state.displayedNicknames[1].empty()){
        auto describe=[](int side){
            const auto& nick=state.displayedNicknames[side];
            return nick.empty()?state.directFighters[side]:nick+L", "+state.directFighters[side];
        };
        out=describe(0)+versus+describe(1)+L".";
    }
    ClearPendingLocked();
    return out;
}

inline bool IsMakuaiPlayerNamePath(const char* path) {
    return path &&
        (std::strcmp(path,"$playername_L")==0 ||
         std::strcmp(path,"$playername_R")==0);
}

inline bool RememberOpponent(SourceKind source,
                             std::uintptr_t owner,
                             int row,
                             const std::wstring& opponent,
                             unsigned long long now) {
    std::lock_guard<std::mutex> lock(stateMutex);
    if(source==SourceKind::None || !owner)
        return false;
    if(row<0 || opponent.empty()) {
        // A new owner of the same list family also invalidates old selection.
        // An empty refresh of an unrelated list must not erase a newer source.
        if(state.source==source)ForgetOpponentLocked();
        return false;
    }

    // Reaching one of these native readers is itself proof that we are in an
    // Online flow, even if Main Menu was not observed during this process run.
    state.onlineMode = true;
    const bool changed = state.source!=source ||
                         state.sourceOwner!=owner ||
                         state.sourceRow!=row ||
                         state.opponent!=opponent;
    if(changed) {
        state.source=source;
        state.sourceOwner=owner;
        state.sourceRow=row;
        state.opponent=opponent;
        ++state.generation;
        state.spokenMakuaiOwner=0;
        state.spokenGeneration=~0ULL;
    }
    state.armedAt=now;
    return changed;
}

inline CaptureResult Capture(std::uintptr_t caller,
                             const char* path,
                             std::uintptr_t makuaiOwner,
                             unsigned long long now) {
    std::lock_guard<std::mutex> lock(stateMutex);
    CaptureResult out{};
    if(caller!=RVA_MAKUAI_PLAYERNAME_RETURN ||
       !IsMakuaiPlayerNamePath(path) || !makuaiOwner)
        return out;

    // When Online mode is active, this caller carries account names in
    // $playername_L/R. Claim the route even when no opponent is ready so the
    // offline pair collector can never misread two account names as fighters.
    if(!state.onlineMode)
        return out;
    out.handled=true;

    // V3.20.14 direct Makuai reader already queued both fighters from the
    // native VS object. Suppress the later account-name setter/cache fallback.
    if(state.directMakuaiOwner==makuaiOwner)
        return out;

    if(state.opponent.empty() || now<state.armedAt ||
       now-state.armedAt>MAX_OPPONENT_AGE_MS)
        return out;

    if(state.spokenMakuaiOwner==makuaiOwner &&
       state.spokenGeneration==state.generation)
        return out;

    state.spokenMakuaiOwner=makuaiOwner;
    state.spokenGeneration=state.generation;
    out.ready=true;
    out.opponent=state.opponent;
    return out;
}

} // namespace OnlineVersusLoadingReader
