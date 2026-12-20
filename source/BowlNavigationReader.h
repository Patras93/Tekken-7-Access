#pragma once
#include <string>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <thread>

// V3.20.7: Ultimate Tekken Bowl rapid-navigation speech coalescer.
// Game render callbacks only publish the newest native value. Put() wakes the
// already-existing accessibility worker immediately, then a tiny 3-ms settle
// window collapses same-frame Scaleform redraws. No new hook/thread is needed.
namespace BowlNavigationReader {
struct Cache {
    std::wstring primary;
    std::wstring secondary;
    std::wstring last;
    unsigned long long changed=0;

    void Reset() {
        primary.clear();
        secondary.clear();
        last.clear();
        changed=0;
    }

    void Put(const std::wstring& value,bool isPrimary,unsigned long long now) {
        if(value.empty()) return;
        auto& slot=isPrimary?primary:secondary;
        if(slot==value) return;
        slot=value;
        changed=now;
    }

    std::wstring Flush(unsigned long long now,bool active) {
        if(!active) {
            primary.clear();
            secondary.clear();
            changed=0;
            return {};
        }
        if(primary.empty()&&secondary.empty()) return {};
        std::wstring value=!primary.empty()?primary:secondary;
        primary.clear();
        secondary.clear();
        changed=0;
        if(value.empty()||value==last) return {};
        last=value;
        return value;
    }
};

inline Cache cache;
inline std::mutex mutex;
inline std::condition_variable wake;
inline unsigned long long suppressSecondaryUntil=0;
inline std::wstring deferredSecondary;
inline unsigned long long deferredSecondaryUntil=0;

inline void Put(const std::wstring& value,bool primary,unsigned long long now) {
    bool changed=false;
    {
        std::lock_guard<std::mutex> guard(mutex);
        // V3.20.8: while the user is moving the native Bowl menu cursor, the
        // later button-help redraw must not interrupt the immediate selection.
        if(!primary && now<suppressSecondaryUntil) {
            // Keep only the current cursor item's help. The normal worker can
            // release it after the user stops moving, without delaying the
            // direct selection itself.
            deferredSecondary=value;
            deferredSecondaryUntil=suppressSecondaryUntil;
            return;
        }
        if(!primary) { deferredSecondary.clear(); deferredSecondaryUntil=0; }
        const auto beforePrimary=cache.primary;
        const auto beforeSecondary=cache.secondary;
        cache.Put(value,primary,now);
        changed=(beforePrimary!=cache.primary || beforeSecondary!=cache.secondary);
    }
    if(changed) wake.notify_one();
}

inline void DirectCursor(unsigned long long now,unsigned suppressMs) {
    {
        std::lock_guard<std::mutex> guard(mutex);
        // Anything already queued belongs to an older redraw. Keep the last
        // spoken semantic value, but discard stale pending work.
        cache.primary.clear();
        cache.secondary.clear();
        cache.changed=0;
        deferredSecondary.clear();
        deferredSecondaryUntil=0;
        const unsigned long long until=now+static_cast<unsigned long long>(suppressMs);
        if(until>suppressSecondaryUntil) suppressSecondaryUntil=until;
    }
    wake.notify_one();
}
inline bool WaitForWork(unsigned timeoutMs) {
    bool pending=false;
    {
        std::unique_lock<std::mutex> lock(mutex);
        if(cache.primary.empty() && cache.secondary.empty()) {
            wake.wait_for(lock,std::chrono::milliseconds(timeoutMs),[]{
                return !cache.primary.empty() || !cache.secondary.empty();
            });
        }
        pending=!cache.primary.empty() || !cache.secondary.empty();
    }
    // One Scaleform action can write several related fields back-to-back.
    // Three milliseconds keeps only the newest value without the old 40+20 ms lag.
    if(pending) std::this_thread::sleep_for(std::chrono::milliseconds(3));
    return pending;
}
inline std::wstring Flush(unsigned long long now,bool active) {
    std::lock_guard<std::mutex> guard(mutex);
    if(!active) {
        deferredSecondary.clear();
        deferredSecondaryUntil=0;
        return cache.Flush(now,false);
    }
    if(cache.primary.empty() && cache.secondary.empty() &&
       !deferredSecondary.empty() && now>=deferredSecondaryUntil) {
        cache.secondary=deferredSecondary;
        deferredSecondary.clear();
        deferredSecondaryUntil=0;
    }
    return cache.Flush(now,true);
}
inline void Reset() {
    std::lock_guard<std::mutex> guard(mutex);
    cache.Reset();
    suppressSecondaryUntil=0;
    deferredSecondary.clear();
    deferredSecondaryUntil=0;
}
}
