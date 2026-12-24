#pragma once
#include "common.h"
#include <functional>

namespace kedu {
// Instances must be created, used and destroyed from one COM MTA worker.
// A caller supplied guard is checked immediately before every scroll action.
using Guard = std::function<bool(HWND)>;
struct Health {
    unsigned scrolls = 0, matches = 0, indexed = 0, available = 0;
    int result = 0;
    bool byClass = false;
};
class Bridge {
    struct Inner;
    std::unique_ptr<Inner> d;
public:
    explicit Bridge(Guard guard);
    ~Bridge();
    Snapshot run(const Request& request);
    Health health() const;
};
}
