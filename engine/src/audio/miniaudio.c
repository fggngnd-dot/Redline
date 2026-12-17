// The miniaudio implementation (the header is downloaded by cmake/Dependencies.cmake).
// Only playback is used: leave out decoding, encoding, recording and the
// high-level engine, which keeps the build quick.
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "miniaudio.h"
