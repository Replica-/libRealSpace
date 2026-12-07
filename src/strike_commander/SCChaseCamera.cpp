#include "precomp.h"
#include "SCChaseCamera.h"

bool SCChaseCamera::s_debug = false;

const char *SCChaseCamera::debugLabel() const {
    return "[CHASE]";
}

bool SCChaseCamera::debugEnabled() const {
    return SCChaseCamera::s_debug;
}

// F2 on STRIKE.EXE's own screenshots (MISN-1A, scripts/run_original.ps1): on the runway the camera stands about 30
// behind and 14 above the F-16 and looks 13 degrees down, the jet low in the picture and the horizon high; in flight
// the jet is in the middle. Both fit a camera that looks at the point as far ahead of the jet, along its nose, as
// the camera stands behind it (2 x size): in flight that point is on the same line as the jet.
Vector3D SCChaseCamera::aimPosition(const Vector3D &subjectPos) const {
    if (this->subject == nullptr) {
        return subjectPos;
    }
    return subjectPos + SCOrbitCamera::actorForward(this->subject) * this->dist;
}
