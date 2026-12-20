#pragma once
#include <cstdint>
#include <string>

// V3.20 whole-mod NVDA/Tolk safety net.
//
// Individual UI readers still own their semantic duplicate caches. This guard
// exists only as a last line of defence against a runaway redraw/callback loop
// that reaches the speech backend with the exact same rendered text over and
// over. Two rapid identical announcements are deliberately allowed so normal
// semantic re-entry is not turned into a one-shot cache. The third and later
// identical attempts are suppressed while the stream remains active. A quiet
// gap or any different text immediately re-arms speech.
namespace SpeechRepeatGuard {

constexpr std::uint64_t QUIET_RESET_MS = 1500;
constexpr unsigned SUPPRESS_FROM_REPEAT = 3;

class State {
public:
    bool ShouldSuppress(const std::wstring& text,std::uint64_t nowMs) {
        if (text.empty())
            return false;

        if (mText!=text || nowMs<mLastAttemptMs ||
            nowMs-mLastAttemptMs>QUIET_RESET_MS) {
            mText=text;
            mLastAttemptMs=nowMs;
            mRepeatCount=1;
            return false;
        }

        mLastAttemptMs=nowMs;
        if (mRepeatCount<0xFFFFFFFFu)
            ++mRepeatCount;
        return mRepeatCount>=SUPPRESS_FROM_REPEAT;
    }

    void Reset() {
        mText.clear();
        mLastAttemptMs=0;
        mRepeatCount=0;
    }

    unsigned RepeatCount() const { return mRepeatCount; }

private:
    std::wstring mText;
    std::uint64_t mLastAttemptMs=0;
    unsigned mRepeatCount=0;
};

}
