//
//  SCRenderInterp.h
//  libRealSpace
//
//  The simulation ticks at a fixed 25.6 Hz (GameTimer::SIM_DT); the renderer draws at the display rate. Before each
//  tick the exact state of everything drawn in motion (aircraft, ground objects, weapons, debris) is saved; after
//  the frame's ticks the state shown is the blend between the state before the last tick and the state after it
//  (GameTimer::simAlpha), and the exact state is put back before anything else reads it.
//
#pragma once

#include <unordered_map>
#include <vector>

class SCRenderInterp {
public:
    // a move longer than this in one tick is a teleport (autopilot jump, placement): drawn where it is
    static constexpr float TELEPORT = 2000.0f;

    struct PlaneState {
        float x, y, z, yaw, pitch, roll, azimuthf, elevationf, twist;
    };
    struct ObjectState {
        Vector3D position;
        uint16_t azymuth;
    };
    struct PointState {
        float x, y, z;
    };

    // the exact state before a tick: becomes "previous"
    void beginTick(SCPlane *player, SCMission *mission, const std::vector<SCSimulatedObject *> &extra) {
        prev_planes.clear();
        prev_objects.clear();
        prev_points.clear();
        this->collect(player, mission, extra, prev_planes, prev_objects, prev_points);
        have_prev = true;
    }

    // after the frame's ticks: saves the exact state and shows the blend at alpha
    void apply(SCPlane *player, SCMission *mission, const std::vector<SCSimulatedObject *> &extra, float alpha) {
        restore();
        if (!have_prev) {
            return;
        }
        cur_planes.clear();
        cur_objects.clear();
        cur_points.clear();
        this->collect(player, mission, extra, cur_planes, cur_objects, cur_points);
        for (auto &it : cur_planes) {
            auto p = prev_planes.find(it.first);
            if (p == prev_planes.end()) {
                continue;
            }
            const PlaneState &a = p->second;
            const PlaneState &b = it.second;
            if (dist(a.x, a.y, a.z, b.x, b.y, b.z) > TELEPORT) {
                continue;
            }
            SCPlane *plane = it.first;
            plane->x = lerp(a.x, b.x, alpha);
            plane->y = lerp(a.y, b.y, alpha);
            plane->z = lerp(a.z, b.z, alpha);
            plane->yaw = lerpAngle(a.yaw, b.yaw, alpha, 3600.0f);
            plane->pitch = lerpAngle(a.pitch, b.pitch, alpha, 3600.0f);
            plane->roll = lerpAngle(a.roll, b.roll, alpha, 3600.0f);
            plane->azimuthf = lerpAngle(a.azimuthf, b.azimuthf, alpha, 3600.0f);
            plane->elevationf = lerpAngle(a.elevationf, b.elevationf, alpha, 3600.0f);
            plane->twist = lerpAngle(a.twist, b.twist, alpha, 3600.0f);
        }
        for (auto &it : cur_objects) {
            auto p = prev_objects.find(it.first);
            if (p == prev_objects.end()) {
                continue;
            }
            const ObjectState &a = p->second;
            const ObjectState &b = it.second;
            if ((b.position - a.position).Length() > TELEPORT) {
                continue;
            }
            it.first->position = a.position + (b.position - a.position) * alpha;
            it.first->azymuth = (uint16_t) lroundf(lerpAngle((float) a.azymuth, (float) b.azymuth, alpha, 360.0f));
        }
        for (auto &it : cur_points) {
            auto p = prev_points.find(it.first);
            if (p == prev_points.end()) {
                continue;
            }
            const PointState &a = p->second;
            const PointState &b = it.second;
            if (dist(a.x, a.y, a.z, b.x, b.y, b.z) > TELEPORT) {
                continue;
            }
            it.first->x = lerp(a.x, b.x, alpha);
            it.first->y = lerp(a.y, b.y, alpha);
            it.first->z = lerp(a.z, b.z, alpha);
        }
        applied = true;
    }

    // puts the exact state back (before input, the next tick, or leaving the frame)
    void restore() {
        if (!applied) {
            return;
        }
        for (auto &it : cur_planes) {
            const PlaneState &b = it.second;
            SCPlane *plane = it.first;
            plane->x = b.x;
            plane->y = b.y;
            plane->z = b.z;
            plane->yaw = b.yaw;
            plane->pitch = b.pitch;
            plane->roll = b.roll;
            plane->azimuthf = b.azimuthf;
            plane->elevationf = b.elevationf;
            plane->twist = b.twist;
        }
        for (auto &it : cur_objects) {
            it.first->position = it.second.position;
            it.first->azymuth = it.second.azymuth;
        }
        for (auto &it : cur_points) {
            it.first->x = it.second.x;
            it.first->y = it.second.y;
            it.first->z = it.second.z;
        }
        applied = false;
    }

    // a new mission, a restart, objects deleted: forget everything without touching it (the objects may be gone,
    // their pointers reused); call it only while the exact state is in place (after restore())
    void reset() {
        applied = false;
        prev_planes.clear();
        prev_objects.clear();
        prev_points.clear();
        cur_planes.clear();
        cur_objects.clear();
        cur_points.clear();
        have_prev = false;
    }

private:
    std::unordered_map<SCPlane *, PlaneState> prev_planes, cur_planes;
    std::unordered_map<MISN_PART *, ObjectState> prev_objects, cur_objects;
    std::unordered_map<SCSimulatedObject *, PointState> prev_points, cur_points;
    bool have_prev{false};
    bool applied{false};

    static float lerp(float a, float b, float t) { return a + (b - a) * t; }
    static float dist(float ax, float ay, float az, float bx, float by, float bz) {
        return sqrtf((bx - ax) * (bx - ax) + (by - ay) * (by - ay) + (bz - az) * (bz - az));
    }
    // the short way round a circle of `full` units
    static float lerpAngle(float a, float b, float t, float full) {
        float d = fmodf(b - a, full);
        if (d > full / 2.0f) {
            d -= full;
        } else if (d < -full / 2.0f) {
            d += full;
        }
        float r = a + d * t;
        if (b >= 0.0f && b < full && (r < 0.0f || r >= full)) {
            r = fmodf(r + full, full);
        }
        return r;
    }

    static void addPlane(SCPlane *p, std::unordered_map<SCPlane *, PlaneState> &planes,
                         std::unordered_map<SCSimulatedObject *, PointState> &points) {
        if (p == nullptr) {
            return;
        }
        planes[p] = {p->x, p->y, p->z, p->yaw, p->pitch, p->roll, p->azimuthf, p->elevationf, p->twist};
        for (auto w : p->weaps_object) {
            addPoint(w, points);
        }
    }
    static void addPoint(SCSimulatedObject *o, std::unordered_map<SCSimulatedObject *, PointState> &points) {
        if (o != nullptr && o->alive) {
            points[o] = {o->x, o->y, o->z};
        }
    }
    void collect(SCPlane *player, SCMission *mission, const std::vector<SCSimulatedObject *> &extra,
                 std::unordered_map<SCPlane *, PlaneState> &planes,
                 std::unordered_map<MISN_PART *, ObjectState> &objects,
                 std::unordered_map<SCSimulatedObject *, PointState> &points) {
        addPlane(player, planes, points);
        for (auto o : extra) {
            addPoint(o, points);
        }
        if (mission == nullptr) {
            return;
        }
        for (auto actor : mission->actors) {
            if (actor->plane != nullptr) {
                if (actor->plane != player) {
                    addPlane(actor->plane, planes, points);
                }
            } else if (actor->object != nullptr) {
                objects[actor->object] = {actor->object->position, actor->object->azymuth};
            }
            for (auto w : actor->weapons_shooted) {
                addPoint(w, points);
            }
        }
        for (auto d : mission->debris) {
            addPoint(d, points);
        }
    }
};
