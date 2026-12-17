#include "redline/GL.h"
#include "redline/Log.h"

#define RL_GL_DEFINE(ret, name, params) PFN_rlgl_##name rlgl_##name = nullptr;
RL_GL_FUNCTIONS(RL_GL_DEFINE)
#undef RL_GL_DEFINE

namespace redline::gl {

bool loadFunctions(ProcLoader loader)
{
    bool ok = true;
#define RL_GL_LOAD(ret, name, params)                                                   \
    rlgl_##name = reinterpret_cast<PFN_rlgl_##name>(loader("gl" #name));                \
    if (!rlgl_##name) {                                                                 \
        log::error("OpenGL function gl" #name " is not available from the driver");    \
        ok = false;                                                                     \
    }
    RL_GL_FUNCTIONS(RL_GL_LOAD)
#undef RL_GL_LOAD
    return ok;
}

} // namespace redline::gl
