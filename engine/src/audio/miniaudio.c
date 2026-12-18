// The miniaudio implementation (the header is downloaded by cmake/Dependencies.cmake).
// Playback and decoding (the recorded sounds are FLAC) are used: leave out encoding, recording and the
// high-level engine, which keeps the build quick.
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "miniaudio.h"
