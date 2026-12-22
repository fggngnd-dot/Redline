#pragma once

#include <cstddef>
#include <functional>

namespace redline {

// Splits [0, count) into runs of about `grain` and works on them on a few
// long-lived threads, the caller included; returns when all are done. For
// loops over a mesh's vertices where each one stands alone. Short loops, and
// calls made while another is running, are simply done by the caller.
void parallelRanges(size_t count, size_t grain, const std::function<void(size_t begin, size_t end)>& work);

} // namespace redline
