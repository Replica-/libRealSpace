#include "precomp.h"
#include "SCChaseCamera.h"

// debug: SC_CHASE_DEBUG=1 traces the chase camera every frame
bool SCChaseCamera::s_debug = std::getenv("SC_CHASE_DEBUG") != nullptr;

const char *SCChaseCamera::debugLabel() const {
    return "[CHASE]";
}

bool SCChaseCamera::debugEnabled() const {
    return SCChaseCamera::s_debug;
}
