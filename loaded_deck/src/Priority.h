#pragma once

namespace deck {
// Ask Windows to let the game go ahead of programs working in the background
// (a render, a recording), so they don't steal the middle of a frame.
void goAheadOfBackgroundWork();
} // namespace deck
