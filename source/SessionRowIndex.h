#pragma once
#include <cstdint>
namespace SessionRowIndex {
// Native 0x50CCB0: [self+0x740] - (direction > 0) + panel,
// then signed remainder by [self+0x730]. Direction is NOT a row offset.
inline int Record(int count,int first,int direction,int panel){
    if(count<=0||count>10000||panel<0||panel>=11||panel>=count)return -1;
    const int64_t index=static_cast<int64_t>(first)-(direction>0?1:0)+panel;
    const int64_t record=index%count;
    return record<0?-1:static_cast<int>(record);
}
}
