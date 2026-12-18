#include "precomp.h"
#include "SCSimulatedObject.h"
#include "SCTrig.h"
#include "SCAIBrain.h"
#include "../engine/gametimer.h"
#include <climits>
#define GRAVITY 9.8f
#define DRAG_COEFFICIENT 0.010f  // Coefficient de traînée
#define CROSS_SECTIONAL_AREA 0.10f  // Section transversale (m^2)

SCSimulatedObject::SCSimulatedObject() {             

    this->elevationf = 0.0f;
    this->vx = 0.0f;
    this->vy = 0.0f;
    this->vz = 0.0f;

    this->azimuthf = 0.0f;
    this->elevationf = 0.0f;

    this->smoke_set.init(&RSSmokeSet::getInstance(), 0, (uint32_t)(uintptr_t)this);
}
SCSimulatedObject::~SCSimulatedObject() {

}

// bounding radius of a model from its box (the original reads the model's radius, model +10h)
static float boxRadius(RSEntity *entity) {
    if (entity == nullptr) {
        return 0.0f;
    }
    BoudingBox *bb = entity->GetBoudingBpx();
    if (bb == nullptr) {
        return 0.0f;
    }
    Vector3D corner = {(std::max)(fabsf(bb->min.x), fabsf(bb->max.x)), (std::max)(fabsf(bb->min.y), fabsf(bb->max.y)),
                       (std::max)(fabsf(bb->min.z), fabsf(bb->max.z))};
    return corner.Length();
}

// MISS body tick loc_42A8B..loc_42B18: when the tracked object's TRGT byte (model +11h) is above 1 (not an aircraft:
// ground targets 2, decoys 4), the aim point is raised by 1/8 of that object's radius (model +8 -> +10h).
static float aimRaise(RSEntity *entity) {
    if (entity == nullptr || entity->target_type <= 1) {
        return 0.0f;
    }
    return boxRadius(entity) / 8.0f;
}

void SCSimulatedObject::detonateBlast(const Vector3D &at) {
    if (this->blast_done || this->is_simulated || this->obj == nullptr || this->mission == nullptr ||
        this->obj->entity_type != EntityType::missiles || this->obj->explos == nullptr) {
        return;
    }
    this->blast_done = true;
    this->mission->areaBlast(at, this->obj->explos->x, this->obj->explos->y, this->shooter, nullptr,
                              EntityType::missiles, this->obj->explos->objct);
}

void SCSimulatedObject::Render() {

    Vector3D position = { this->x, this->y, this->z };
    Vector3D orientaton = { this->azimuthf, this->elevationf, 0.0f };
    
    Renderer.drawModel(this->obj, position, orientaton);

    this->smoke_set.render(Renderer.camera.getPosition());
}

void SCSimulatedObject::GetPosition(Vector3D *position) {
    position->x = this->x;
    position->y = this->y;
    position->z = this->z;
}
// Fonction pour convertir les coordonnées polaires en coordonnées cartésiennes
Vector3D polarToCartesian(float speed, float phi, float theta) {
    Vector3D v;
    v.x = speed * sinf(theta) * cosf(phi);
    v.y = speed * sinf(theta) * sinf(phi);
    v.z = speed * cosf(theta);
    return v;
}
#define EPSILON 1e-10 // Tolérance pour les très petits nombres
// Fonction pour convertir les coordonnées cartésiennes en coordonnées polaires
void cartesianToPolar(Vector3D v, float *phi, float *theta) {
    *phi = atan2f(v.x, v.z);
    *theta = acosf(v.y / sqrtf(v.x * v.x + v.y * v.y + v.z * v.z));
}

// Calcul de la norme d'un vecteur
// STRIKE.EXE's vector length (sub_5828E), used by the missile code for its boost cutoff, lead time and fuse distance:
// max + 11/32 mid + 1/4 min of the absolute components (exact along an axis, up to about 8% short on diagonals).
static float approxLength(const Vector3D &v) {
    float a = std::fabs(v.x), b = std::fabs(v.y), c = std::fabs(v.z);
    if (a < b) std::swap(a, b);
    if (b < c) std::swap(b, c);
    if (a < b) std::swap(a, b);
    return a + b * 11.0f / 32.0f + c / 4.0f;
}

// Steering step of the MISS update (sub_42738) and of the GBMB update (sub_41BEF), with the original's fixed-point
// angles (SCTrig): the aim point in the body frame (x right, y nose, z up, 8.8) gives the roll atan(x / z)
// (sub_54B0A), moved by 180 degrees when z <= 0 (+ when x > 0, - otherwise); the frame rolls by it (sub_570C5). The
// pitch is atan(z / y) in the rolled frame (missile: sub_54B0A; guided bomb: z / y divided first, then sub_54ADE),
// 180 - |pitch| when y < 0, and only the upward turn is held to turn rate x frame time (sub_56EC3). Each rotation
// uses the quarter-degree cos / sin tables and is skipped under 0.219 degree (38h).
// The engine's earlier steering, exact floating-point angles: kept for comparison runs (SC_FLOAT_STEER=1)
static void steerFloat(Vector3D &nose, Vector3D &up, Vector3D delta, float max_turn_deg) {
    Vector3D right = nose.CrossProduct(&up);
    float roll = atan2f(delta.DotProduct(&right), delta.DotProduct(&up));
    up = up * cosf(roll) + right * sinf(roll);
    float forward = delta.DotProduct(&nose);
    float normal = delta.DotProduct(&up);
    float pitch = (float) M_PI_2;
    if (forward != 0.0f) {
        pitch = atanf(normal / forward);
    } else if (normal < 0.0f) {
        pitch = (float) -M_PI_2;
    }
    if (forward < 0.0f) {
        pitch = (float) M_PI - std::fabs(pitch);
    }
    float max_pitch = max_turn_deg * (float) M_PI / 180.0f;
    if (pitch > max_pitch) {
        pitch = max_pitch;
    }
    Vector3D old_nose = nose;
    nose = nose * cosf(pitch) + up * sinf(pitch);
    up = up * cosf(pitch) - old_nose * sinf(pitch);
    nose.Normalize();
    right = nose.CrossProduct(&up);
    right.Normalize();
    up = right.CrossProduct(&nose);
    up.Normalize();
}

static void steerFixed(Vector3D &nose, Vector3D &up, Vector3D delta, float max_turn_deg, bool bomb) {
    static const bool float_steer = std::getenv("SC_FLOAT_STEER") != nullptr;
    if (float_steer) {
        steerFloat(nose, up, delta, max_turn_deg);
        return;
    }
    Vector3D right = nose.CrossProduct(&up);
    int32_t x = SCTrig::toFixed(delta.DotProduct(&right));
    int32_t z = SCTrig::toFixed(delta.DotProduct(&up));
    int32_t roll = SCTrig::atan2xy88(x, z);
    if (z <= 0) {
        roll += x > 0 ? 0xB400 : -0xB400;
    }
    if (SCTrig::rotates(roll)) {
        float c = SCTrig::toFloat(SCTrig::cos88(roll));
        float s = SCTrig::toFloat(SCTrig::sin88(roll));
        Vector3D new_up = up * c + right * s;
        Vector3D new_right = right * c - up * s;
        up = new_up;
        right = new_right;
        up.Normalize();
        right = nose.CrossProduct(&up);
        right.Normalize();
        up = right.CrossProduct(&nose);
        up.Normalize();
    }
    int32_t y = SCTrig::toFixed(delta.DotProduct(&nose));
    z = SCTrig::toFixed(delta.DotProduct(&up));
    int32_t pitch;
    if (bomb) {
        if (y == 0) {
            pitch = (z < 0 ? -90 : 90) * 256;
        } else {
            int64_t ratio = ((int64_t) z * 256) / y;
            if (ratio > INT32_MAX) {
                ratio = INT32_MAX;
            } else if (ratio < -INT32_MAX) {
                ratio = -INT32_MAX;
            }
            pitch = SCTrig::atanRatio88((int32_t) ratio);
        }
    } else {
        pitch = SCTrig::atan2xy88(z, y);
    }
    if (y < 0) {
        pitch = 0xB400 - (pitch < 0 ? -pitch : pitch);
    }
    int32_t max_pitch = SCTrig::toFixed(max_turn_deg);
    // The original tests the 38h dead zone inside sub_56EC3, after the turn limit. Its arctangent never answers less
    // than a quarter degree (0x40 > 38h), so at the frame rates STRIKE.EXE ran at the dead zone never acted; it only
    // bites once turn rate x frame time drops under 0.219 degree (AGM-65D above 41 frames/s, SA-2 / SA-6 above 55).
    // The engine steps the missiles at the display's frame rate (SCPlane::tps, 60 and more), where that would stop
    // the Maverick and the SAMs from ever turning, so the dead zone is tested on the commanded angle.
    bool pitch_rotates = SCTrig::rotates(pitch);
    if (pitch > max_pitch) {
        pitch = max_pitch;
    }
    if (pitch_rotates && pitch != 0) {
        // The seg213 tables step by a quarter degree, so the original's sine of anything under 40h is 0: a clamped
        // turn below a quarter degree per frame does not move the nose. Only frame rates above the original's reach
        // such steps (AGM-65D 9 deg/s above 36 frames/s); they rotate by the exact angle instead of not at all.
        float c;
        float s;
        if ((pitch < 0 ? -pitch : pitch) < 0x40) {
            float radians = SCTrig::toFloat(pitch) * (float) M_PI / 180.0f;
            c = cosf(radians);
            s = sinf(radians);
        } else {
            c = SCTrig::toFloat(SCTrig::cos88(pitch));
            s = SCTrig::toFloat(SCTrig::sin88(pitch));
        }
        Vector3D old_nose = nose;
        nose = nose * c + up * s;
        up = up * c - old_nose * s;
    }
    nose.Normalize();
    right = nose.CrossProduct(&up);
    right.Normalize();
    up = right.CrossProduct(&nose);
    up.Normalize();
}

// The engine's axes are (x east, y up, z south); the original's (x east, y north, z up).
static void toOriginal88(int32_t out[3], const Vector3D &v) {
    out[0] = (int32_t) lroundf(v.x * 256.0f);
    out[1] = (int32_t) lroundf(-v.z * 256.0f);
    out[2] = (int32_t) lroundf(v.y * 256.0f);
}

static Vector3D fromOriginal88(const int32_t v[3]) {
    return {(float) v[0] / 256.0f, (float) v[2] / 256.0f, (float) -v[1] / 256.0f};
}

// True unless SC_MISS_FLOAT asks for the engine's earlier MISS update (float vectors, fixed-point angles), for
// comparison runs.
static bool missFixedEnabled() {
    static const bool miss_float = std::getenv("SC_MISS_FLOAT") != nullptr;
    return !miss_float;
}

// The original's MISS frame (GOG sub_42738 steering, then sub_42632 boost / sub_42A1B cruise) in its own integers
// (SCMissFixed), stepped every kFrameStep88 / 256 s of the engine's time. The first call takes the engine's launch
// attitude and velocity. aim_delta is target - missile and aim_velocity the target's velocity (m/s, engine axes).
Vector3D SCSimulatedObject::stepMissFixed(Vector3D velocity, Vector3D &nose, Vector3D &up, float delta_time,
                                          bool steering, const Vector3D &aim_delta, const Vector3D &aim_velocity) {
    auto *miss = this->obj->dynn_miss;
    if (!this->miss_fixed_ready) {
        Vector3D n = nose;
        Vector3D u = up;
        n.Normalize();
        u.Normalize();
        float rn[3] = {n.x, -n.z, n.y};
        float ru[3] = {u.x, -u.z, u.y};
        float rr[3] = {rn[1] * ru[2] - rn[2] * ru[1], rn[2] * ru[0] - rn[0] * ru[2], rn[0] * ru[1] - rn[1] * ru[0]};
        for (int i = 0; i < 3; i++) {
            this->miss_matrix.r[0][i] = (int32_t) lroundf(rr[i] * 256.0f);
            this->miss_matrix.r[1][i] = (int32_t) lroundf(rn[i] * 256.0f);
            this->miss_matrix.r[2][i] = (int32_t) lroundf(ru[i] * 256.0f);
        }
        toOriginal88(this->miss_velocity, velocity);
        this->miss_fixed_ready = true;
        this->miss_fixed_time = 0.0f;
    }
    SCMissFixed::Params p{(int32_t) lroundf(miss->turn_degre_per_sec * 256.0f),
                          (int32_t) lroundf(miss->velovity_m_per_sec * 256.0f),
                          (int32_t) lroundf(miss->acceleration * 256.0f),
                          (int32_t) lroundf(miss->cruise_lateral * 256.0f),
                          (int32_t) lroundf(miss->cruise_normal * 256.0f)};
    const float frame_time = (float) SCMissFixed::kFrameStep88 / 256.0f;
    this->miss_fixed_time += delta_time;
    while (this->miss_fixed_time >= frame_time) {
        this->miss_fixed_time -= frame_time;
        if (steering) {
            int32_t d[3];
            int32_t tv[3];
            toOriginal88(d, aim_delta);
            toOriginal88(tv, aim_velocity);
            SCMissFixed::steer(this->miss_matrix, this->miss_velocity, d, tv, p, SCMissFixed::kFrameStep88);
        }
        bool cruising = SCMissFixed::thrust(this->miss_matrix, this->miss_velocity, this->no_thrust, p,
                                            SCMissFixed::kFrameStep88);
        if (cruising && !this->no_thrust && !this->is_simulated) {
            printf("MISSILE %s t=%.2fs end of boost: cruise at %.1f m/s\n", this->obj->name.c_str(),
                   (float) this->run_iterations / (float) this->tps, miss->velovity_m_per_sec);
        }
        this->no_thrust = cruising;
    }
    nose = fromOriginal88(this->miss_matrix.r[1]);
    up = fromOriginal88(this->miss_matrix.r[2]);
    nose.Normalize();
    up.Normalize();
    return fromOriginal88(this->miss_velocity);
}

std::tuple<Vector3D, Vector3D> SCSimulatedObject::ComputeTrajectory(float tps) {
    this->tps = tps;
    float deltaTime = 1.0f / (float)tps;
    Vector3D position = {this->x, this->y, this->z};
    Vector3D velocity = {this->vx * tps, this->vy * tps, this->vz * tps};
    Vector3D world_up = {0.0f, 1.0f, 0.0f};

    auto *miss = this->obj->dynn_miss;
    float phi = 0.0f;
    float theta = 0.0f;
    if (this->run_iterations == 0) {
        this->launch_target = this->target;
        cartesianToPolar(velocity, &phi, &theta);
        this->azimuthf = phi - (float)M_PI_2;
        this->elevationf = (float)M_PI_2 - theta;
        this->missile_roll = 0.0f;
        if (this->shooter->plane == nullptr) {
            velocity = {0.0f, 0.0f, 0.0f};
        }
    }
    float heading = this->azimuthf + (float)M_PI_2;
    Vector3D nose = {cosf(this->elevationf) * sinf(heading), sinf(this->elevationf),
                     cosf(this->elevationf) * cosf(heading)};
    Vector3D level_right = nose.CrossProduct(&world_up);
    level_right.Normalize();
    Vector3D level_up = level_right.CrossProduct(&nose);
    Vector3D up = level_up * cosf(this->missile_roll) + level_right * sinf(this->missile_roll);
    Vector3D right = nose.CrossProduct(&up);

    bool has_target = this->target != nullptr || this->decoy_target != nullptr;
    if (missFixedEnabled() && (has_target || !this->no_thrust)) {
        Vector3D aim_delta;
        Vector3D aim_velocity;
        bool steering = has_target && this->guidance;
        if (steering) {
            Vector3D aim;
            if (this->target != nullptr) {
                aim = this->target->object->position;
                aim.y += aimRaise(this->target->object->entity);
                if (this->target->plane != nullptr) {
                    aim_velocity = this->target->plane->worldVelocity();
                }
            } else {
                aim = {this->decoy_target->x, this->decoy_target->y + aimRaise(this->decoy_target->obj),
                       this->decoy_target->z};
                aim_velocity =
                    Vector3D(this->decoy_target->vx, this->decoy_target->vy, this->decoy_target->vz) * (float) tps;
            }
            aim_delta = aim - position;
        }
        velocity = this->stepMissFixed(velocity, nose, up, deltaTime, steering, aim_delta, aim_velocity);
        right = nose.CrossProduct(&up);
        right.Normalize();
    } else {
        // the engine's earlier floating-point MISS update (SC_MISS_FLOAT, kept for comparison runs), and the
        // unguided fall of a cruising missile that lost its target
        this->miss_fixed_ready = false;
        if (has_target && this->guidance) {
        Vector3D aim;
        Vector3D aim_velocity;
        if (this->target != nullptr) {
            aim = this->target->object->position;
            aim.y += aimRaise(this->target->object->entity);
            if (this->target->plane != nullptr) {
                aim_velocity = this->target->plane->worldVelocity();
            }
        } else {
            aim = {this->decoy_target->x, this->decoy_target->y + aimRaise(this->decoy_target->obj),
                   this->decoy_target->z};
            aim_velocity = Vector3D(this->decoy_target->vx, this->decoy_target->vy, this->decoy_target->vz) * (float)tps;
        }
        Vector3D delta = aim - position;
        float dist = approxLength(delta);
        float speed = approxLength(velocity);
        float lead = 1.0f;
        if (speed != 0.0f) {
            lead = dist / speed;
        }
        if (lead > 1.0f) {
            lead = 1.0f;
        }
        delta = delta + aim_velocity * lead;

        steerFixed(nose, up, delta, miss->turn_degre_per_sec * deltaTime, false);
        right = nose.CrossProduct(&up);
        right.Normalize();
    }

    Vector3D cruise = right * miss->cruise_lateral + nose * miss->velovity_m_per_sec + up * miss->cruise_normal;
    if (!this->no_thrust) {
        if (approxLength(velocity) < miss->velovity_m_per_sec) {
            float along = velocity.DotProduct(&nose) + miss->acceleration * deltaTime;
            velocity = nose * along;
        } else {
            velocity = cruise;
            this->no_thrust = true;
        }
    } else if (has_target) {
        velocity = cruise;
    } else {
        velocity.y -= 9.797f * deltaTime; // dword_6FFD7
        nose = velocity;
        nose.Normalize();
        right = nose.CrossProduct(&up);
        up = right.CrossProduct(&nose);
        up.Normalize();
    }
    }

    cartesianToPolar(nose, &phi, &theta);
    this->azimuthf = phi - (float)M_PI_2;
    this->elevationf = (float)M_PI_2 - theta;
    level_right = nose.CrossProduct(&world_up);
    level_right.Normalize();
    level_up = level_right.CrossProduct(&nose);
    this->missile_roll = atan2f(up.DotProduct(&level_right), up.DotProduct(&level_up));

    if (!this->is_simulated && this->run_iterations % (std::max)(1, (int) lroundf(tps)) == 0) {
        if (this->run_iterations == 0) {
            printf("MISSILE %s fuse=%d exte=%.1f life=%d\n", this->obj->name.c_str(), (int)this->obj->missile_fuse_radius,
                   this->obj->exte_radius, (int)this->obj->missile_flight_time);
        }
        float target_d = -1.0f;
        if (this->target != nullptr && this->target->object != nullptr) {
            target_d = (this->target->object->position - position).Length();
        }
        printf("MISSILE %s t=%.1fs speed=%.1f %s target=%s pos (%.0f %.0f %.0f) d %.0f\n", this->obj->name.c_str(),
               (float)this->run_iterations / (float)tps, velocity.Length(), this->no_thrust ? "cruise" : "boost",
               this->target != nullptr ? this->target->actor_name.c_str() : (this->decoy_target != nullptr ? "decoy" : "none"),
               position.x, position.y, position.z, target_d);
    }
    this->run_iterations++;
    Vector3D step = velocity * deltaTime;
    position = position + step;
    return {position, step};
}

SCMissionActors *SCSimulatedObject::clearedCollision() {
    if (this->is_simulated || !this->alive || this->shooter == nullptr || this->mission == nullptr) {
        return nullptr;
    }
    Vector3D pos = {this->x, this->y, this->z};
    if (!this->launcher_clear) {
        if (this->shooter->object == nullptr) {
            return nullptr;
        }
        Vector3D launcher = this->shooter->plane != nullptr ? this->shooter->plane->position
                                                            : this->shooter->object->position;
        // sub_5828E distance against (r_launcher + r_missile) << 2, r = the model's +10h, its EXTE bounding radius
        // (loc_42B29); a model without EXTE falls back to its box
        auto radius = [](RSEntity *e) {
            return e != nullptr && e->exte_radius > 0.0f ? e->exte_radius : boxRadius(e);
        };
        float clearance = 4.0f * (radius(this->shooter->object->entity) + radius(this->obj));
        if (approxLength(pos - launcher) <= clearance) {
            return nullptr;
        }
        this->launcher_clear = true;
        printf("MISSILE %s clear of %s at %.1f (4 x (%.1f + %.1f))\n", this->obj->name.c_str(),
               this->shooter->actor_name.c_str(), approxLength(pos - launcher),
               radius(this->shooter->object->entity), radius(this->obj));
    }
    for (auto actor : this->mission->actors) {
        if (actor == this->target || actor->object == nullptr || actor->object->entity == nullptr ||
            !actor->object->alive || actor->is_destroyed || (!actor->is_active && actor != this->mission->player)) {
            continue;
        }
        BoudingBox *bb = actor->object->entity->GetBoudingBpx();
        if (bb == nullptr) {
            continue;
        }
        Vector3D c = actor->plane != nullptr ? Vector3D(actor->plane->x, actor->plane->y, actor->plane->z)
                                              : actor->object->position;
        if (pos.x >= c.x + bb->min.x && pos.x <= c.x + bb->max.x && pos.y >= c.y + bb->min.y &&
            pos.y <= c.y + bb->max.y && pos.z >= c.z + bb->min.z && pos.z <= c.z + bb->max.z) {
            printf("MISSILE %s from %s strikes %s#%d on its way\n", this->obj->name.c_str(),
                   this->shooter->actor_name.c_str(), actor->actor_name.c_str(), actor->actor_id);
            return actor;
        }
    }
    return nullptr;
}

bool SCSimulatedObject::CheckCollision(SCMissionActors *entity) {
    BoudingBox *bb{nullptr};
    Vector3D position = { this->x, this->y, this->z };
    Vector3D targetPos = {
        static_cast<float>(entity->object->position.x),
        static_cast<float>(entity->object->position.y),
        static_cast<float>(entity->object->position.z)
    };
    const float distanceThreshold = 50.0f; // Seuil de distance pour la collision
    if (entity->team_id == this->shooter->team_id) {
        return false;
    }
    if (entity == shooter) {
        return false;
    }
    if (entity->is_destroyed) {
        return false;
    }
    if (entity->object->alive == false) {
        return false;
    }
    bb = entity->object->entity->GetBoudingBpx();
    if (bb != nullptr) {
        if (this->x >= targetPos.x + bb->min.x && this->x <= targetPos.x + bb->max.x &&
            this->y >= targetPos.y+bb->min.y && this->y   <= targetPos.y + bb->max.y &&
            this->z >= targetPos.z+bb->min.z && this->z <= targetPos.z + bb->max.z) {
            // Collision detected: mark both objects as not alive and update score.
            return true;
        }
    }
    float distance = (targetPos - position).Length();
    if (distance < distanceThreshold) {
        return true;
    }
    return false;
}
bool SCSimulatedObject::contactWith(SCMissionActors *entity, const Vector3D &p0, const Vector3D &p1, float dt) {
    if (entity == nullptr || entity == this->shooter || entity->is_destroyed || entity->object == nullptr ||
        !entity->object->alive || entity->object->entity == nullptr ||
        (!entity->is_active && entity != this->mission->player)) {
        return false;
    }
    float own_radius = this->obj->exte_radius > 0.0f ? this->obj->exte_radius : boxRadius(this->obj);
    RSEntity *model = entity->object->entity;
    float target_radius = model->exte_radius > 0.0f ? model->exte_radius : boxRadius(model);
    float reach = own_radius + target_radius;
    Vector3D t1 = entity->plane != nullptr ? entity->plane->position : entity->object->position;
    Vector3D t0 = t1;
    if (entity->plane != nullptr) {
        t0 = t1 - entity->plane->worldVelocity() * dt;
    }
    if (this->mission != nullptr && !this->mission->broadPhasePair(p1, own_radius, t1, target_radius)) {
        return false;
    }
    Vector3D r0 = p0 - t0;
    Vector3D r1 = p1 - t1;
    if (r1.Length() < reach) {
        return true;
    }
    Vector3D move = r1 - r0;
    float mm = move.DotProduct(&move);
    if (mm <= 0.0f) {
        return false;
    }
    float s = -r0.DotProduct(&move) / mm;
    if (s <= 0.0f || s >= 1.0f) {
        return false;
    }
    return (r0 + move * s).Length() < reach;
}

void SCSimulatedObject::Simulate(float tps) {
    if (!this->alive) {
        return;
    }
    Vector3D position, velocity;
    const Vector3D step_start = {this->x, this->y, this->z};
    if (this->obj->dynn_miss != nullptr) {
        Vector3D current = {this->x, this->y, this->z};
        if ((float)(this->run_iterations + 1) / (float)tps >= (float)this->obj->missile_flight_time) {
            if (!this->is_simulated) {
                this->mission->explosions.push_back(new SCExplosion(this->obj->explos->objct, current));
                this->mission->playEffect(SoundEffectIds::EXPLOSION_1, current);
                this->detonateBlast(current);
            }
            this->alive = false;
            if (this->target != nullptr) {
                this->target->weapon_shooted_at_me = nullptr;
            }
            return;
        }
        bool target_active = this->target != nullptr && (this->target->is_active || this->target == this->mission->player);
        if (this->target != nullptr && (!target_active || !this->target->object->alive)) {
            this->target->weapon_shooted_at_me = nullptr;
            this->target = nullptr;
        }
        if (this->decoy_target != nullptr && !this->decoy_target->alive) {
            this->decoy_target = nullptr;
        }
        if (!this->is_simulated && this->obj->wdat->weapon_aspec != 0 && (this->run_iterations + 1) % 5 == 0) {
            float heading = this->azimuthf + (float)M_PI_2;
            Vector3D nose = {cosf(this->elevationf) * sinf(heading), sinf(this->elevationf),
                             cosf(this->elevationf) * cosf(heading)};
            Vector3D own_velocity = Vector3D(this->vx, this->vy, this->vz) * (float)tps;
            SCSimulatedObject *decoy = nullptr;
            SCMissionActors *chosen = SCPlane::SeekerChoose(this->obj, this->target, this->decoy_target, this->mission,
                                                            current, nose, own_velocity, &decoy);
            if (this->target != nullptr && this->target != chosen) {
                if (chosen == nullptr && decoy == nullptr) {
                    Vector3D tp = this->target->plane != nullptr ? this->target->plane->position
                                                                 : this->target->object->position;
                    Vector3D d = tp - current;
                    printf("SEEKER %s lost %s: aspec %d distance %.0f range %d angle %.1f cone %d nose (%.2f %.2f %.2f)\n",
                           this->obj->name.c_str(), this->target->actor_name.c_str(), this->obj->wdat->weapon_aspec,
                           d.Length(), this->obj->wdat->target_range, nose.AngleBetween(d),
                           this->obj->wdat->tracking_cone, nose.x, nose.y, nose.z);
                }
                this->target->weapon_shooted_at_me = nullptr;
            }
            this->target = chosen;
            this->decoy_target = decoy;
            this->guidance = this->target != nullptr || this->decoy_target != nullptr;
        }
        if (this->decoy_target != nullptr && !this->is_simulated) {
            Vector3D decoy_position = {this->decoy_target->x, this->decoy_target->y, this->decoy_target->z};
            if (approxLength(decoy_position - current) < (float)this->obj->missile_fuse_radius) {
                this->mission->explosions.push_back(new SCExplosion(this->obj->explos->objct, current));
                this->mission->playEffect(SoundEffectIds::EXPLOSION_1, current);
                this->alive = false;
                this->detonateBlast(current);
                return;
            }
        }
        if (this->target != nullptr && !this->is_simulated) {
            Vector3D target_position = {this->target->object->position.x, this->target->object->position.y,
                                        this->target->object->position.z};
            // proximity fuse (loc_42458): strict "<" on the approximate distance. The update then only reports the
            // missile dead, as when its life runs out: it bursts where it is and its explosion object does the
            // damage through the collision pass (areaBlast). A direct hit is a contact (contactWith), not the fuse.
            if (approxLength(target_position - current) < (float)this->obj->missile_fuse_radius) {
                this->mission->explosions.push_back(new SCExplosion(this->obj->explos->objct, current));
                this->mission->playEffect(SoundEffectIds::EXPLOSION_1, current);
                this->alive = false;
                this->target->weapon_shooted_at_me = nullptr;
                printf("MISSILE %s fuse burst at %.0f from %s#%d\n", this->obj->name.c_str(),
                       (target_position - current).Length(), this->target->actor_name.c_str(), this->target->actor_id);
                this->detonateBlast(current);
                return;
            }
        }
    }
    std::tie(position, velocity) = this->ComputeTrajectory(tps);
    if (this->target != nullptr) {
        this->target->weapon_shooted_at_me = this;
        if (this->target->object->alive == false) {
            this->target->weapon_shooted_at_me = nullptr;
            this->target = nullptr;
        }
    }
    if (this->target != nullptr && !this->is_simulated) {
        // a missile is in the collision pass only once clear of its launcher (loc_42B29)
        bool contact = this->obj->dynn_miss != nullptr
                           ? this->launcher_clear && this->contactWith(this->target, step_start, position,
                                               1.0f / (float) tps)
                           : this->CheckCollision(this->target);
        if (contact) {
            if (std::getenv("SC_DAMAGE_LOG") != nullptr) {
                Vector3D tp = this->target->plane != nullptr ? this->target->plane->position
                                                             : this->target->object->position;
                printf("MISSILE contact: target %.1f m from the step's start, %.1f from its end, object %.1f\n",
                       (tp - step_start).Length(), (tp - position).Length(),
                       (this->target->object->position - step_start).Length());
            }
            // GOG's collision pass runs on the moved objects (sub_221F2 before sub_500A6): the missile meets its
            // target at the end of its step, and its explosion object (the blast, onGettingHit) starts there. Left at
            // the step's start, the blast went off 35-55 m back and did no damage (MISN-4C: the original's first
            // Sidewinder blast took 16 of the F-16's 139, COCKPIT, the pilot's slot to 4 of 5).
            this->x = position.x;
            this->y = position.y;
            this->z = position.z;
            auto hit_event = std::make_unique<MissionEventActorHit>();
            hit_event->attacker = this->shooter;
            hit_event->target = this->target;
            hit_event->weapon = this;
            hit_event->mission = this->mission;
            MessageBus::getInstance().publish(std::move(hit_event));
            return;
        }
    } else if (this->obj->dynn_miss == nullptr) {
        // (a missile with no target strikes things only by contact, in clearedCollision)
        for (auto entity: this->mission->actors) {
            if (this->CheckCollision(entity)) {
                auto hit_event = std::make_unique<MissionEventActorHit>();
                hit_event->attacker = this->shooter;
                hit_event->target = entity;
                hit_event->weapon = this;
                hit_event->mission = this->mission;
                MessageBus::getInstance().publish(std::move(hit_event));
                this->alive = false;
                if (this->target != nullptr) {
                    this->target->weapon_shooted_at_me = nullptr;
                }
                if (entity->object->alive == true) {
                    this->mission->explosions.push_back(new SCExplosion(this->obj->explos->objct, position));
                    this->mission->playEffect(SoundEffectIds::EXPLOSION_1, position);
                }
                break;
            }
        }
    }
    if (SCMissionActors *struck = this->clearedCollision()) {
        auto hit_event = std::make_unique<MissionEventActorHit>();
        hit_event->attacker = this->shooter;
        hit_event->target = struck;
        hit_event->weapon = this;
        hit_event->mission = this->mission;
        MessageBus::getInstance().publish(std::move(hit_event));
        this->alive = false;
        if (this->target != nullptr) {
            this->target->weapon_shooted_at_me = nullptr;
        }
        Vector3D at = {this->x, this->y, this->z};
        this->mission->explosions.push_back(new SCExplosion(this->obj->explos->objct, at));
        this->mission->playEffect(SoundEffectIds::EXPLOSION_1, at);
        return;
    }
    float dist;
    Vector3D pos = {
        this->x,
        this->y,
        this->z
    };
    if (this->shooter->plane != nullptr) {
        dist = (this->shooter->plane->position - pos).Length();
    } else {
        dist = (this->shooter->object->position - pos).Length();
    }

    // Traînée du chunk SMOK, du point d'émission de cette image vers celui de l'image précédente.
    float dt = 1.0f / (float)tps;
    if (dist > 30 && this->no_thrust == false && this->obj->smoke.present) {
        if (this->smoke_set.getModel() != this->obj->smoke.type) {
            this->smoke_set.setModel(this->obj->smoke.type);
        }
        Vector3D orientation = {
            this->azimuthf,
            this->elevationf,
            0.0f
        };
        Vector3D local = {
            this->obj->smoke.x,
            this->obj->smoke.y,
            this->obj->smoke.z
        };
        this->smoke_set.spawnAlongSegment(smokeEmissionPoint(position, orientation, local),
                                          smokeEmissionPoint(pos, orientation, local), dt);
    }
    this->smoke_set.update(dt);

    float azimut = 0.0f;
    float elevation = 0.0f;
    if (this->obj->dynn_miss == nullptr) {
        cartesianToPolar(velocity, &azimut, &elevation);
        this->azimuthf = (float)(azimut - M_PI_2);
        this->elevationf = (float)(M_PI_2-elevation);
    }
    this->vx = velocity.x;
    this->vy = velocity.y;
    this->vz = velocity.z;
    this->last_px = this->x;
    this->last_py = this->y;
    this->last_pz = this->z;
    this->x = position.x;
    this->y = position.y;
    this->z = position.z;

    Vector3D length_vect = { this->x - this->last_px, this->y - this->last_py, this->z - this->last_pz };
    this->distance += length_vect.Length();
    if (this->y < this->mission->area->getY(this->x, this->z)) {
        if (!this->is_simulated) {
            this->mission->explosions.push_back(new SCExplosion(this->obj->explos->objct, position));
            this->mission->playEffect(SoundEffectIds::EXPLOSION_1, position);
            this->detonateBlast(position);
            if (this->obj->dynn_miss == nullptr) {
                for (auto entity: this->mission->actors) {
                    if (this->CheckCollision(entity)) {
                        auto hit_event = std::make_unique<MissionEventActorHit>();
                        hit_event->attacker = this->shooter;
                        hit_event->target = entity;
                        hit_event->weapon = this;
                        hit_event->mission = this->mission;
                        MessageBus::getInstance().publish(std::move(hit_event));
                    }
                }
            }
            // (a missile that meets the terrain only bursts: its explosion object's blast is the damage)
        }
        this->alive = false;
        if (this->target != nullptr) {
            this->target->weapon_shooted_at_me = nullptr;
        }
    }
}
std::tuple<Vector3D, Vector3D> GunSimulatedObject::ComputeTrajectory(float tps) {
    float deltaTime = 1.0f / static_cast<float>(tps);
    Vector3D position = { this->x, this->y, this->z };
    Vector3D velocity = { this->vx, this->vy, this->vz };

    // GOG's gun round (TRCR INFO, read live in MISN-4B: doc/decomp/MISN-4B.md). Each frame, the think (58D5:0F6A):
    // the life timer (+3Ch, starts at the TRCR life) counts down by the frame step and the round ends below 0; the
    // jitter (+40h, starts at the TRCR start jitter) grows by (end - start) x step / life (the dynamics' +6Eh: 4 a
    // frame for the 20 mm's 0.2 -> 1.0 m over 2 s); the velocity (58D5:0E4C) gains gravity (DS:2D8F, -2508 = -9.8
    // m/s^2) x step and loses floor(v x 7/256) whatever the step. Then the move (58D5:1116): velocity x step plus
    // random(2 s) - s on each axis (1/256 m). No other drag, no lift; a round flies about 1.4 km in its 2 s.
    if (this->obj != nullptr && this->obj->entity_type == EntityType::tracer && this->obj->tracer_info != nullptr &&
        this->obj->tracer_info->lifetime > 0.0f) {
        const auto *info = this->obj->tracer_info;
        if (!this->trcr_started) {
            this->trcr_started = true;
            this->trcr_timer = info->lifetime;
            this->trcr_jitter = info->start_jitter * 256.0f;
            this->trcr_growth = (info->end_jitter - info->start_jitter) * 256.0f / info->lifetime;
        }
        this->trcr_timer -= deltaTime;
        if (this->trcr_timer < 0.0f) {
            this->alive = false;
            return {position, velocity};
        }
        this->trcr_jitter += this->trcr_growth * deltaTime;
        // 7/256 a frame, and the original draws ORIGINAL_FPS / ORIGINAL_CLOCK_RATE (22.5) frames a game second: the
        // dumped rounds lose speed at that pace (e^-0.6 a second), and the 1376 m/s ones stop near 1650 m as measured.
        const float frames = deltaTime * GameTimer::ORIGINAL_FPS / GameTimer::ORIGINAL_CLOCK_RATE;
        velocity.y += -2508.0f / 256.0f * deltaTime;
        velocity = velocity * powf(1.0f - 7.0f / 256.0f, frames);
        auto jitter = [this]() {
            int32_t s = (int32_t) this->trcr_jitter;
            if (s <= 0) {
                return 0.0f;
            }
            return (float) ((std::rand() % (2 * s)) - s) / 256.0f;
        };
        position = position + velocity * deltaTime + Vector3D{jitter(), jitter(), jitter()};
        this->run_iterations++;
        return {position, velocity};
    }
    // Calcul de la force de gravité (en utilisant la constante GRAVITY et le poids de l'objet)
    //
    if (this->weight == 0) {
        this->weight = 0.2f;
    }
    // Durandal: DURD dynamics class (update loc_421A7, phases sub_42016 / sub_42127), scripted, no gravity, no
    // drag. DURAND.IFF's DURD chunk is "1300 | -9358" (sub_A014E: range word, then a dword read as an integer and
    // shifted to 24.8, so vt = -9358 m/s). First step: vz is clamped to <= 0, t1 = 2 * 1300 / |v|, ah = -|v| / t1
    // (the horizontal speed loses |v| over t1, about 1300 m), av1 = -(4/3) h / t1^2, and if vt < vz1 = av1 * t1,
    // av2 = -3 (vt^2 - vz1^2) / (2h). h is sub_378CA at the launcher's position (dynamics +45h = bomb +57h): the
    // ground ELEVATION there, not the height above it. Each step the timer runs first; while it is under t1 the
    // horizontal velocity changes by dir * ah * dt and vz by av1 * dt (floor vt); the step that reaches t1 only
    // switches phase; after it vx = vy = 0 and vz changes by av2 * dt (floor vt), so the bomb plunges.
    // The bomb's own tick (loc_41AAF) runs before that: where the ground elevation under the bomb is 30 m or less
    // it sets the world velocity to (0, 344, 0) (SC +y = engine -z) and skips the dynamics, which also keeps the
    // profile from ever dividing by a near-zero h. All of this is read literally from the code.
    if (this->obj != nullptr && this->obj->wdat != nullptr && this->obj->wdat->weapon_id == ID_DURANDAL) {
        const float vt = -9358.0f;
        bool has_area = this->mission != nullptr && this->mission->area != nullptr;
        float ground = has_area ? this->mission->area->getY(position.x, position.z) : 0.0f;
        if (ground <= 30.0f) {
            velocity = {0.0f, 0.0f, -344.0f};
            position = position + velocity * deltaTime;
            this->run_iterations++;
            return { position, velocity };
        }
        if (!this->durd_started) {
            this->durd_started = true;
            if (velocity.y > 0.0f) {
                velocity.y = 0.0f;
            }
            float hs = sqrtf(velocity.x * velocity.x + velocity.z * velocity.z);
            float sp = (std::max)(1.0f, velocity.Length());
            this->durd_dir_x = hs > 0.0f ? velocity.x / hs : 0.0f;
            this->durd_dir_z = hs > 0.0f ? velocity.z / hs : 0.0f;
            float lx = position.x;
            float lz = position.z;
            if (this->shooter != nullptr && this->shooter->plane != nullptr) {
                lx = this->shooter->plane->x;
                lz = this->shooter->plane->z;
            }
            float h = has_area ? this->mission->area->getY(lx, lz) : ground;
            h = (std::max)(1.0f, h);
            this->durd_t1 = 2.0f * 1300.0f / sp;
            this->durd_ah = -sp / this->durd_t1;
            this->durd_av1 = -(4.0f / 3.0f) * h / (this->durd_t1 * this->durd_t1);
            float vz1 = this->durd_av1 * this->durd_t1;
            this->durd_av2 = vt < vz1 ? -3.0f * (vt * vt - vz1 * vz1) / (2.0f * h) : 0.0f;
            this->durd_time = 0.0f;
            this->durd_phase2 = false;
        }
        if (this->durd_phase2) {
            velocity.x = 0.0f;
            velocity.z = 0.0f;
            if (velocity.y > vt) {
                velocity.y = (std::max)(vt, velocity.y + this->durd_av2 * deltaTime);
            }
        } else {
            this->durd_time += deltaTime;
            if (this->durd_time < this->durd_t1) {
                velocity.x += this->durd_dir_x * this->durd_ah * deltaTime;
                velocity.z += this->durd_dir_z * this->durd_ah * deltaTime;
                if (velocity.y > vt) {
                    velocity.y = (std::max)(vt, velocity.y + this->durd_av1 * deltaTime);
                }
            } else {
                this->durd_phase2 = true;
            }
        }
        position = position + velocity * deltaTime;
        this->run_iterations++;
        return { position, velocity };
    }
    // Dumb bombs (Mk82, Mk20: launch class 9 with an ATMO chunk) move with the AGRV dynamics class (sub_47211):
    // a = (0, -9.797, 0) - (Catmo * q / m) * v_hat, q = 0.5 * rho(altitude) * |v|^2, rho from AIRDENS.TBL, Catmo
    // the store's ATMO value (Mk82 0.0977), m its DYNM value (223). One Euler step per tick, velocity first
    // (sub_46300, then sub_3D31D). An Mk82 released level at 200 m/s from 1000 m lands about 570 m shorter than
    // without drag; the engine's generic drag below made it almost drag-free.
    if (this->obj != nullptr && this->obj->wdat != nullptr && this->obj->wdat->launch_class == 9 &&
        this->obj->drag_coefficient > 0.0f && this->obj->weight_in_kg > 0) {
        static RSAirdens bomb_airdens;
        if (!bomb_airdens.isLoaded()) {
            TreEntry *airdens_entry = AssetManager::getInstance().GetEntryByName("..\\..\\DATA\\AIRDENS.TBL");
            if (airdens_entry != nullptr) {
                bomb_airdens.initFromRam(airdens_entry->data, airdens_entry->size);
            }
        }
        Vector3D acceleration = {0.0f, -9.797f, 0.0f};
        float speed = velocity.Length();
        if (speed > EPSILON && bomb_airdens.isLoaded()) {
            // rho = AIRDENS.TBL value / 1024 (sea level 1322 -> 1.291), sub_46DA3
            float q = 0.5f * (bomb_airdens.rawAt(position.y) / 1024.0f) * speed * speed;
            acceleration = acceleration - velocity * ((this->obj->drag_coefficient * q / (float) this->obj->weight_in_kg) / speed);
        }
        velocity = velocity + acceleration * deltaTime;
        position = position + velocity * deltaTime;
        this->run_iterations++;
        return { position, velocity };
    }
    Vector3D gravity_force = { 0.0f, -this->weight * GRAVITY , 0.0f };

    // Calcul de la force de frottement (drag) avec une densité d'air standard (1.225 kg/m^3)
    float speed = velocity.Length();
    Vector3D drag_force = { 0.0f, 0.0f, 0.0f };
    if (speed > EPSILON) {
        float air_density = 1.225f;
        float drag_magnitude = 0.005f * air_density * speed * speed * DRAG_COEFFICIENT * CROSS_SECTIONAL_AREA;
        drag_force = velocity * (-drag_magnitude / speed);
    }

    // Calcul de l'accélération à partir des forces appliquées (a = F/m)
    
    Vector3D acceleration = (gravity_force + drag_force) * (1.0f / this->weight);

    // Mise à jour de la vitesse et de la position en tenant compte du temps écoulé
    velocity = velocity + acceleration * deltaTime;
    position = position + velocity * deltaTime;
    this->run_iterations++;
    return { position, velocity };
}
std::tuple<Vector3D, Vector3D> GunSimulatedObject::ComputeTrajectoryUntilGround(float tps) {

    Vector3D position{0,0,0};
    Vector3D velocity{0,0,0};
    Vector3D oldpos{0,0,0};
    std::tie(position, velocity) = this->ComputeTrajectory(tps);
    int cpt_iteration = 0;
    while (this->alive && position.y > this->mission->area->getY(position.x, position.z) == true &&
           cpt_iteration < 100000) {
        oldpos = position;
        std::tie(position, velocity) = this->ComputeTrajectory(tps);
        this->x = position.x;
        this->y = position.y;
        this->z = position.z;
        this->vx = velocity.x;
        this->vy = velocity.y;
        this->vz = velocity.z;
        if (oldpos.x == position.x && oldpos.y == position.y && oldpos.z == position.z && cpt_iteration>1000) {
            printf("should not happen\n");
            break;
        }
        cpt_iteration++;
    }
    return { position, velocity };
}
/**
 * Gun round against one actor: the round's path over the last tick is tested against the actor's box (the box ignores
 * the actor's heading, as in the player's collision test). Before, any round passing within 50 m of an actor hit it.
 * EASY GUN HITS (byte_72359, sub_3F8C0+0xFB3): when the player fires the gun at an aircraft farther than 31.25 x its
 * size, the original flags the aircraft's shape (+0Ch) for its simple collision; here the round is then tested against
 * the bounding sphere around the box, a larger target.
 */
/**
 * A gun round against an aircraft's EXTE parts (collision pass sub_441DC -> sub_44071 -> sub_38DE6). The round's
 * model (20MM.IFF, also 23MM) has EXTE radius 0 and one 'L' part, a line (vtable 1BB6h, built by sub_392F2 with
 * centre 0 and radius 0). The pair setup sub_44DB9 gives the line the object's motion over one frame (method 44h,
 * through the part method 10h, sub_9C7DF). The objects have already moved (sub_221F2 runs before sub_500A6), so the
 * line runs from the round's position along its next step. In the engine's terms: the step just taken, from its
 * start.
 * - The object pass first needs the approximate distance (sub_5828E) between the two under the sum of their EXTE
 *   radii, here the aircraft's.
 * - Each of the aircraft's parts, in file order, then needs:
 *   - the approximate distance from the line's start to the part's centre within the part's radius (a box: the
 *     length of its half sizes, sub_9C42F);
 *   - the fine test: line against box sub_39B29 (the segment crosses the box); line against sphere loc_39397 (the
 *     line passes within the radius).
 * - The first part that passes is touched, and its name is the zone. When none does, the round flies on.
 */
static float approxLength(float x, float y, float z) {
    float a[3] = {fabsf(x), fabsf(y), fabsf(z)};
    std::sort(a, a + 3);
    return a[2] + a[1] * 11.0f / 32.0f + a[0] / 4.0f;
}

bool GunSimulatedObject::partTest(SCMissionActors *entity, Vector3D a, Vector3D b) {
    RSEntity *model = entity->object->entity;
    if (approxLength(a.x, a.y, a.z) > model->exte_radius) {
        return false;
    }
    // model frame: x along the nose, y up, z = nose x up (the right wing)
    Vector3D nose = entity->plane->forward;
    Vector3D up = entity->plane->upAxis();
    Vector3D right = nose.CrossProduct(&up);
    float s[3] = {a.DotProduct(&nose), a.DotProduct(&up), a.DotProduct(&right)};
    float e[3] = {b.DotProduct(&nose), b.DotProduct(&up), b.DotProduct(&right)};
    float d[3] = {e[0] - s[0], e[1] - s[1], e[2] - s[2]};
    for (const auto &part : model->exte_parts) {
        if (part.type != 'B' && part.type != 'S') {
            continue;
        }
        float centre[3];
        float half[3];
        for (int k = 0; k < 3; k++) {
            centre[k] = (part.min[k] + part.max[k]) * 0.5f;
            half[k] = (part.max[k] - part.min[k]) * 0.5f;
        }
        float radius = part.type == 'S' ? part.radius : sqrtf(half[0] * half[0] + half[1] * half[1] + half[2] * half[2]);
        float rel[3] = {s[0] - centre[0], s[1] - centre[1], s[2] - centre[2]};
        if (approxLength(rel[0], rel[1], rel[2]) > radius) {
            continue;
        }
        bool touched = true;
        if (part.type == 'S') {
            // the line's distance from the centre: |c| sin(angle between the line and the centre)
            float len2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
            float t = len2 > 0.0f ? -(rel[0] * d[0] + rel[1] * d[1] + rel[2] * d[2]) / len2 : 0.0f;
            float px = rel[0] + d[0] * t, py = rel[1] + d[1] * t, pz = rel[2] + d[2] * t;
            touched = sqrtf(px * px + py * py + pz * pz) < radius;
        } else {
            float t0 = 0.0f, t1 = 1.0f;
            for (int k = 0; k < 3 && touched; k++) {
                if (fabsf(d[k]) < 1e-6f) {
                    touched = s[k] >= part.min[k] && s[k] <= part.max[k];
                    continue;
                }
                float ta = (part.min[k] - s[k]) / d[k];
                float tb = (part.max[k] - s[k]) / d[k];
                if (ta > tb) {
                    std::swap(ta, tb);
                }
                t0 = (std::max)(t0, ta);
                t1 = (std::min)(t1, tb);
                touched = t0 <= t1;
            }
        }
        if (touched) {
            this->hit_part_known = true;
            this->hit_part = part.name;
            // the step in the target's frame, as tu20_hits.py prints the original's (right, nose, up)
            printf("GUN HIT %s on %s step right %.1f..%.1f nose %.1f..%.1f up %.1f..%.1f\n", entity->actor_name.c_str(),
                   part.name.c_str(), s[2], e[2], s[0], e[0], s[1], e[1]);
            return true;
        }
    }
    return false;
}

/**
 * A store against an object, the original's object pair test (sub_441DC -> sub_44071 -> sub_38DE6), run once per
 * frame on the positions after the move, with no sweep:
 * - the object test: the approximate distance (sub_5828E) between the two within the sum of their EXTE radii;
 * - each side's parts: its EXTE parts in file order, or, without parts, one sphere of its EXTE radius (BIGSPHER,
 *   sub_38D89). With no parts on either side the object test alone is the contact (sub_44071 +0DBh);
 * - for each of the store's parts, each of the object's parts in file order: the approximate distance between the
 *   two part centres within the sum of the part radii (a box: the length of its half sizes, sub_9C42F), then the
 *   part methods by double dispatch (box vtable 1BCAh, sphere 1BA2h):
 *   - box / box (loc_397E4, sub_39933 both ways): one of the 12 edges of either box crosses the other box (each
 *     edge taken into the other's frame and run through the segment test sub_39B29 by sub_3A1C6);
 *   - box / sphere (loc_3969F): the sphere's centre, in the box's frame, inside the box widened by the radius;
 *   - sphere / sphere: the centre test alone.
 * - The first pair that passes is the contact; the object's part is the zone (sub_9C9A0).
 * Frames: an aircraft by its nose / up / right axes; another object by the renderer's rotation (heading 360 -
 * azymuth + 90 degrees about y); the store by its velocity, nose along the motion.
 */
namespace {
float dot3(const Vector3D &a, const Vector3D &b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

struct PartFrame {
    Vector3D origin{0.0f, 0.0f, 0.0f};
    Vector3D axis[3]{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    void toLocal(const Vector3D &w, float out[3]) const {
        Vector3D d = w - this->origin;
        for (int k = 0; k < 3; k++) {
            out[k] = dot3(d, this->axis[k]);
        }
    }
    Vector3D toWorld(const float p[3]) const {
        return this->origin + this->axis[0] * p[0] + this->axis[1] * p[1] + this->axis[2] * p[2];
    }
};

void partCentre(const RSEntity::ExtePart &part, float c[3], float &radius) {
    float sq = 0.0f;
    for (int k = 0; k < 3; k++) {
        c[k] = (part.min[k] + part.max[k]) * 0.5f;
        float h = (part.max[k] - part.min[k]) * 0.5f;
        sq += h * h;
    }
    radius = part.type == 'S' ? part.radius : sqrtf(sq);
}

// the segment s-e (in the box's frame) crosses the box or lies in it (sub_39B29)
bool segmentInBox(const float s[3], const float e[3], const RSEntity::ExtePart &box) {
    float t0 = 0.0f, t1 = 1.0f;
    for (int k = 0; k < 3; k++) {
        float d = e[k] - s[k];
        if (fabsf(d) < 1e-6f) {
            if (s[k] < box.min[k] || s[k] > box.max[k]) {
                return false;
            }
            continue;
        }
        float ta = (box.min[k] - s[k]) / d;
        float tb = (box.max[k] - s[k]) / d;
        if (ta > tb) {
            std::swap(ta, tb);
        }
        t0 = (std::max)(t0, ta);
        t1 = (std::min)(t1, tb);
        if (t0 > t1) {
            return false;
        }
    }
    return true;
}

// sub_39933: one of a's 12 edges crosses box b
bool edgesCross(const RSEntity::ExtePart &a, const PartFrame &fa, const RSEntity::ExtePart &b, const PartFrame &fb) {
    for (int axis = 0; axis < 3; axis++) {
        int u = (axis + 1) % 3;
        int v = (axis + 2) % 3;
        for (int i = 0; i < 2; i++) {
            for (int j = 0; j < 2; j++) {
                float p0[3], p1[3];
                p0[axis] = a.min[axis];
                p1[axis] = a.max[axis];
                p0[u] = p1[u] = i == 0 ? a.min[u] : a.max[u];
                p0[v] = p1[v] = j == 0 ? a.min[v] : a.max[v];
                float s[3], e[3];
                fb.toLocal(fa.toWorld(p0), s);
                fb.toLocal(fa.toWorld(p1), e);
                if (segmentInBox(s, e, b)) {
                    return true;
                }
            }
        }
    }
    return false;
}

// the part methods (double dispatch): box / box, box / sphere, sphere / sphere
bool partsTouch(const RSEntity::ExtePart &a, const PartFrame &fa, const RSEntity::ExtePart &b, const PartFrame &fb) {
    if (a.type == 'B' && b.type == 'B') {
        return edgesCross(a, fa, b, fb) || edgesCross(b, fb, a, fa);
    }
    if (a.type == 'S' && b.type == 'S') {
        return true;
    }
    const RSEntity::ExtePart &box = a.type == 'B' ? a : b;
    const RSEntity::ExtePart &ball = a.type == 'B' ? b : a;
    const PartFrame &box_frame = a.type == 'B' ? fa : fb;
    const PartFrame &ball_frame = a.type == 'B' ? fb : fa;
    float c[3], r;
    partCentre(ball, c, r);
    float p[3];
    box_frame.toLocal(ball_frame.toWorld(c), p);
    for (int k = 0; k < 3; k++) {
        if (p[k] < box.min[k] - r || p[k] > box.max[k] + r) {
            return false;
        }
    }
    return true;
}

RSEntity::ExtePart bigSphere(float radius) {
    RSEntity::ExtePart part;
    part.type = 'S';
    part.name = "";
    part.radius = radius;
    return part;
}
} // namespace

void SCSimulatedObject::updateStoreFrame(const Vector3D &velocity) {
    if (!this->store_frame_set) {
        // at release the store hangs in its launcher's frame
        this->store_frame_set = true;
        if (this->shooter != nullptr && this->shooter->plane != nullptr) {
            Vector3D nose = this->shooter->plane->forward;
            Vector3D up = this->shooter->plane->upAxis();
            this->store_nose = nose;
            this->store_up = up;
            this->store_right = nose.CrossProduct(&up);
        } else {
            Vector3D flat = {velocity.x, 0.0f, velocity.z};
            this->store_right = flat.Length() > 1e-3f ? Vector3D{-flat.z, 0.0f, flat.x} : Vector3D{0.0f, 0.0f, 1.0f};
        }
    }
    float speed = velocity.Length();
    if (speed <= 1e-6f) {
        return;
    }
    // sub_57660: row 1 (the nose) is given; row 2 (up) = row 0 x row 1, row 0 (right) = row 1 x row 2, normalised
    Vector3D nose = velocity * (1.0f / speed);
    Vector3D right = this->store_right;
    Vector3D up = right.CrossProduct(&nose);
    float up_len = up.Length();
    if (up_len <= 1e-6f) {
        // the velocity along the old right axis: the rebuild has no up; keep the previous frame
        return;
    }
    up = up * (1.0f / up_len);
    right = nose.CrossProduct(&up);
    this->store_nose = nose;
    this->store_up = up;
    this->store_right = right;
}

bool SCSimulatedObject::partContact(SCMissionActors *entity, const Vector3D &position, const Vector3D &velocity) {
    if (entity == nullptr || entity == this->shooter || entity->is_destroyed || entity->object == nullptr ||
        !entity->object->alive || entity->object->entity == nullptr ||
        (!entity->is_active && entity != this->mission->player)) {
        return false;
    }
    RSEntity *own = this->obj;
    RSEntity *model = entity->object->entity;
    float own_radius = own->exte_radius > 0.0f ? own->exte_radius : boxRadius(own);
    float target_radius = model->exte_radius > 0.0f ? model->exte_radius : boxRadius(model);

    PartFrame target_frame;
    if (entity->plane != nullptr) {
        target_frame.origin = entity->plane->position;
        target_frame.axis[0] = entity->plane->forward;
        target_frame.axis[1] = entity->plane->upAxis();
        target_frame.axis[2] = target_frame.axis[0].CrossProduct(&target_frame.axis[1]);
    } else {
        target_frame.origin = entity->object->position;
        // the renderer's rotation: about y by the heading, then about z by the pitch, then about x by -roll
        float heading = (360.0f - (float) entity->object->azymuth + 90.0f) * (float) M_PI / 180.0f;
        float pitch = (float) (int16_t) entity->object->pitch * (float) M_PI / 180.0f;
        float roll = -(float) (int16_t) entity->object->roll * (float) M_PI / 180.0f;
        float ch = cosf(heading), sh = sinf(heading), cp = cosf(pitch), sp = sinf(pitch);
        float cr = cosf(roll), sr = sinf(roll);
        auto rotate = [&](float x, float y, float z) {
            float x1 = x, y1 = y * cr - z * sr, z1 = y * sr + z * cr;      // Rx(roll)
            float x2 = x1 * cp - y1 * sp, y2 = x1 * sp + y1 * cp, z2 = z1; // Rz(pitch)
            return Vector3D{x2 * ch + z2 * sh, y2, -x2 * sh + z2 * ch};     // Ry(heading)
        };
        target_frame.axis[0] = rotate(1.0f, 0.0f, 0.0f);
        target_frame.axis[1] = rotate(0.0f, 1.0f, 0.0f);
        target_frame.axis[2] = rotate(0.0f, 0.0f, 1.0f);
    }
    if (this->mission != nullptr &&
        !this->mission->broadPhasePair(position, own_radius, target_frame.origin, target_radius)) {
        return false;
    }
    Vector3D gap = position - target_frame.origin;
    if (approxLength(gap.x, gap.y, gap.z) > own_radius + target_radius) {
        return false;
    }
    this->hit_part_known = false;
    this->hit_part.clear();
    if (own->exte_parts.empty() && model->exte_parts.empty()) {
        this->hit_part_known = true;
        return true;
    }

    // the store's own frame (updateStoreFrame, run by the store's update each step)
    if (!this->store_frame_set) {
        this->updateStoreFrame(velocity);
    }
    PartFrame own_frame;
    own_frame.origin = position;
    own_frame.axis[0] = this->store_nose;
    own_frame.axis[1] = this->store_up;
    own_frame.axis[2] = this->store_right;

    std::vector<RSEntity::ExtePart> own_parts = own->exte_parts;
    if (own_parts.empty()) {
        own_parts.push_back(bigSphere(own_radius));
    }
    std::vector<RSEntity::ExtePart> target_parts = model->exte_parts;
    if (target_parts.empty()) {
        target_parts.push_back(bigSphere(target_radius));
    }
    for (const auto &a : own_parts) {
        if (a.type != 'B' && a.type != 'S') {
            continue;
        }
        float ca[3], ra;
        partCentre(a, ca, ra);
        Vector3D wa = own_frame.toWorld(ca);
        for (const auto &b : target_parts) {
            if (b.type != 'B' && b.type != 'S') {
                continue;
            }
            float cb[3], rb;
            partCentre(b, cb, rb);
            Vector3D d = wa - target_frame.toWorld(cb);
            if (approxLength(d.x, d.y, d.z) > ra + rb) {
                continue;
            }
            if (partsTouch(a, own_frame, b, target_frame)) {
                this->hit_part_known = true;
                this->hit_part = b.name;
                printf("STORE %s touches %s#%d: part %s on %s\n", own->name.c_str(), entity->actor_name.c_str(),
                       entity->actor_id, a.name.c_str(), b.name.empty() ? "(sphere)" : b.name.c_str());
                return true;
            }
        }
    }
    return false;
}

bool GunSimulatedObject::CheckGunHit(SCMissionActors *entity) {
    if (entity == nullptr || entity->object == nullptr || entity->object->entity == nullptr) {
        return false;
    }
    if (this->shooter != nullptr && (entity->team_id == this->shooter->team_id || entity == this->shooter)) {
        return false;
    }
    if (entity->is_destroyed || !entity->object->alive) {
        return false;
    }
    BoudingBox *bb = entity->object->entity->GetBoudingBpx();
    if (bb == nullptr) {
        return false;
    }
    Vector3D c = entity->plane != nullptr ? Vector3D{entity->plane->x, entity->plane->y, entity->plane->z}
                                          : Vector3D{(float) entity->object->position.x,
                                                     (float) entity->object->position.y,
                                                     (float) entity->object->position.z};
    if (this->mission != nullptr &&
        !this->mission->broadPhasePair({this->x, this->y, this->z}, this->obj != nullptr ? this->obj->exte_radius : 0.0f,
                                       c, SCMission::collisionRadius(entity->object->entity))) {
        return false;
    }
    Vector3D a = {this->last_px - c.x, this->last_py - c.y, this->last_pz - c.z};
    Vector3D b = {this->x - c.x, this->y - c.y, this->z - c.z};
    Vector3D d = b - a;
    float radius = 0.0f;
    radius = (std::max)(radius, (std::max)(fabsf((float) bb->min.x), fabsf((float) bb->max.x)));
    radius = (std::max)(radius, (std::max)(fabsf((float) bb->min.y), fabsf((float) bb->max.y)));
    radius = (std::max)(radius, (std::max)(fabsf((float) bb->min.z), fabsf((float) bb->max.z)));
    bool easy = false;
    if (entity->plane != nullptr && this->shooter != nullptr && this->mission != nullptr &&
        this->shooter == this->mission->player && this->shooter->plane != nullptr &&
        SCGameOptions::get(SCGameOptions::EASY_GUN_HITS)) {
        Vector3D sp = {this->shooter->plane->x, this->shooter->plane->y, this->shooter->plane->z};
        easy = (c - sp).Length() >= 31.25f * radius;
    }
    this->hit_part_known = false;
    this->hit_part.clear();
    if (!easy && entity->plane != nullptr && !entity->object->entity->exte_parts.empty()) {
        return this->partTest(entity, a, b);
    }
    if (easy) {
        // the flagged shape is one sphere (BIGSPHER): the zone is the FUSELAGE 50% / LWING 25% / RWING 25% split
        this->hit_part_known = true;
        // closest point of the segment to the centre
        float len2 = d.x * d.x + d.y * d.y + d.z * d.z;
        float t = len2 > 0.0f ? -(a.x * d.x + a.y * d.y + a.z * d.z) / len2 : 0.0f;
        t = (std::clamp)(t, 0.0f, 1.0f);
        Vector3D p = {a.x + d.x * t, a.y + d.y * t, a.z + d.z * t};
        if (p.Length() > radius) {
            return false;
        }
        printf("GUN HIT %s (easy, sphere %.1f m)\n", entity->actor_name.c_str(), radius);
        return true;
    }
    // segment against the box (slabs)
    float t0 = 0.0f, t1 = 1.0f;
    const float o[3] = {a.x, a.y, a.z};
    const float v[3] = {d.x, d.y, d.z};
    const float lo[3] = {(float) bb->min.x, (float) bb->min.y, (float) bb->min.z};
    const float hi[3] = {(float) bb->max.x, (float) bb->max.y, (float) bb->max.z};
    for (int i = 0; i < 3; i++) {
        if (fabsf(v[i]) < 1e-6f) {
            if (o[i] < lo[i] || o[i] > hi[i]) {
                return false;
            }
            continue;
        }
        float ta = (lo[i] - o[i]) / v[i];
        float tb = (hi[i] - o[i]) / v[i];
        if (ta > tb) {
            std::swap(ta, tb);
        }
        t0 = (std::max)(t0, ta);
        t1 = (std::min)(t1, tb);
        if (t0 > t1) {
            return false;
        }
    }
    printf("GUN HIT %s round (%.0f %.0f %.0f) <- (%.0f %.0f %.0f) target (%.0f %.0f %.0f) box (%d %d %d)..(%d %d %d)\n",
           entity->actor_name.c_str(), this->x, this->y, this->z, this->last_px, this->last_py, this->last_pz, c.x, c.y,
           c.z, (int) bb->min.x, (int) bb->min.y, (int) bb->min.z, (int) bb->max.x, (int) bb->max.y, (int) bb->max.z);
    return true;
}

void GunSimulatedObject::Simulate(float tps) {
    if (!this->alive) {
        return;
    }
    this->tps = tps;
    // A gun round starts 0.31 of a frame's move ahead of the gun port (sub_4E192) and its line is drawn 0.31 of a
    // frame's move back (sub_4EA02), so on the frame it is fired the line runs from the gun port forward. Seen in
    // the original running in DOSBox: the stream starts low on the left, at the gun. The round therefore stays
    // where it was fired for its first frame and moves from the next one.
    if (this->tracer_launch_frame) {
        this->tracer_launch_frame = false;
        if (this->obj != nullptr && this->obj->entity_type == EntityType::tracer && !this->is_simulated) {
            return;
        }
    }
    // Actualisation des attributs de l'objet
    Vector3D position;
    Vector3D velocity;
    std::tie(position, velocity) = this->ComputeTrajectory(tps);
    this->flight_time += 1.0f / static_cast<float>(tps);
    if (this->obj->entity_type == EntityType::bomb || this->obj->entity_type == EntityType::torp ||
        this->obj->entity_type == EntityType::nplm) {
        // the store update (sub_419E4) turns the store along its new velocity after the dynamics step
        this->updateStoreFrame(velocity);
    }
    float azimut = 0.0f;
    float elevation = 0.0f;
    cartesianToPolar(velocity, &azimut, &elevation);
    this->azimuthf = (float)(azimut - M_PI_2);
    this->elevationf = (float)(M_PI_2-elevation);
    this->vx = velocity.x;
    this->vy = velocity.y;
    this->vz = velocity.z;
    this->last_px = this->x;
    this->last_py = this->y;
    this->last_pz = this->z;
    this->x = position.x;
    this->y = position.y;
    this->z = position.z;

    Vector3D length_vect = { this->x - this->last_px, this->y - this->last_py, this->z - this->last_pz };
    this->distance += length_vect.Length();
    static const bool round_log = getenv("SC_ROUNDLOG") != nullptr;
    if (round_log && !this->is_simulated && this->obj->entity_type == EntityType::tracer && this->shooter != nullptr &&
        this->shooter->brain != nullptr) {
        if (this->round_target == nullptr && this->flight_time <= 1.5f / static_cast<float>(tps)) {
            this->round_target = this->shooter->brain->air_target != nullptr ? this->shooter->brain->air_target
                                                                              : this->shooter->target;
        }
        SCMissionActors *t = this->round_target;
        if (t != nullptr && t->plane != nullptr) {
            Vector3D c = {t->plane->x, t->plane->y, t->plane->z};
            Vector3D a = {this->last_px - c.x, this->last_py - c.y, this->last_pz - c.z};
            Vector3D d = length_vect;
            float len2 = d.x * d.x + d.y * d.y + d.z * d.z;
            float s = len2 > 0.0f ? -(a.x * d.x + a.y * d.y + a.z * d.z) / len2 : 0.0f;
            s = (std::clamp)(s, 0.0f, 1.0f);
            Vector3D p = {a.x + d.x * s, a.y + d.y * s, a.z + d.z * s};
            if (p.Length() < this->round_min) {
                this->round_min = p.Length();
                this->round_min_time = this->flight_time;
                // where it passed, in the target's frame: right, up, nose
                Vector3D f = t->plane->forward;
                Vector3D u = t->plane->upAxis();
                Vector3D r = f.CrossProduct(&u);
                this->round_off = {p.DotProduct(&r), p.DotProduct(&u), p.DotProduct(&f)};
            }
            if (this->round_fire_range < 0.0f && this->shooter->plane != nullptr) {
                Vector3D sp = {this->shooter->plane->x - c.x, this->shooter->plane->y - c.y,
                               this->shooter->plane->z - c.z};
                this->round_fire_range = sp.Length();
                // elevations (deg) above the line of sight shooter -> target: the shooter's nose, the round's
                // velocity relative to the target's, and the shooter's own velocity relative to the target's
                Vector3D los = {-sp.x, -sp.y, -sp.z};
                los.Normalize();
                Vector3D tv = t->plane->worldVelocity();
                Vector3D rv = Vector3D{this->vx, this->vy, this->vz} - tv;
                Vector3D sv = this->shooter->plane->worldVelocity() - tv;
                auto elev = [&los](Vector3D v) {
                    float n = v.Length();
                    if (n < 1e-3f) {
                        return 0.0f;
                    }
                    return asinf((std::clamp)(v.y / n, -1.0f, 1.0f)) * 57.2958f -
                           asinf((std::clamp)(los.y, -1.0f, 1.0f)) * 57.2958f;
                };
                this->round_fire_err = {elev(this->shooter->plane->forward), elev(rv), sv.Length()};
                this->round_fire_err.z = sv.y;  // the shooter's climb relative to the target, m/s
            }
        }
    }
    if (this->distance > this->obj->wdat->effective_range * 10.0f && this->obj->entity_type == EntityType::tracer) {
        this->alive = false;
    }
    // a BOMB object (update loc_41A59, Durandal loc_41AAF) joins the collision pass only once its arming timer (DATA
    // byte +5Fh, started at release) has run out; the terrain pass does not wait for it
    bool bomb_class = this->obj->entity_type == EntityType::bomb;
    bool armed = !bomb_class || this->flight_time >= (float) this->obj->bomb_arming_delay;
    if (!this->is_simulated && bomb_class && this->flight_time <= 1.0f / static_cast<float>(tps) + 1e-4f) {
        printf("STORE %s released: arming %d s, exte %.1f\n", this->obj->name.c_str(),
               (int) this->obj->bomb_arming_delay, this->obj->exte_radius);
    }
    // a gun round whose life ran out this step (the TRCR think) does not move or touch anything
    if (!this->is_simulated && this->alive) {
        for (auto entity: this->mission->actors) {
            if (!armed) {
                break;
            }
            // a store touches an object in the collision pass (sub_441DC): a bomb by the original's part test on its
            // position after the move (partContact), another store when their EXTE spheres meet over the step
            bool part_store = this->obj->entity_type == EntityType::bomb ||
                              this->obj->entity_type == EntityType::torp || this->obj->entity_type == EntityType::nplm;
            bool hit = this->obj->entity_type == EntityType::tracer
                           ? this->CheckGunHit(entity)
                           : part_store ? this->partContact(entity, position, velocity)
                                        : this->contactWith(entity, {this->last_px, this->last_py, this->last_pz},
                                                            position, 1.0f / (float) tps);
            if (hit) {
                auto hit_event = std::make_unique<MissionEventActorHit>();
                hit_event->attacker = this->shooter;
                hit_event->target = entity;
                hit_event->weapon = this;
                hit_event->mission = this->mission;
                MessageBus::getInstance().publish(std::move(hit_event));

                this->alive = false;
                // a store that strikes something bursts there: its explosion object's blast
                if ((this->obj->entity_type == EntityType::bomb || this->obj->entity_type == EntityType::torp ||
                     this->obj->entity_type == EntityType::nplm) &&
                    this->obj->explos != nullptr && this->obj->explos->objct != nullptr && this->obj->explos->x > 0) {
                    printf("STORE %s strikes %s#%d\n", this->obj->name.c_str(), entity->actor_name.c_str(),
                           entity->actor_id);
                    this->mission->explosions.push_back(new SCExplosion(this->obj->explos->objct, position));
                    this->mission->playEffect(SoundEffectIds::EXPLOSION_3, position);
                    this->mission->areaBlast(position, this->obj->explos->x, this->obj->explos->y, this->shooter,
                                             nullptr, EntityType::bomb, this->obj->explos->objct);
                }
                break;
            }
        }
        float impact_ground = this->mission->area->getY(this->x, this->z);
        if (this->y < impact_ground) {
            this->alive = false;
            // The original's terrain collision (store type slot +10h, sub_A089D) clamps the store to the ground
            // (pos.z = max(pos.z, ground)) before it blows up, so the blast and its radius test start on the
            // ground, not wherever under it the last step ended (a falling Durandal moves 300 m per frame).
            position.y = impact_ground;
            this->y = impact_ground;
            if (this->obj->entity_type != EntityType::tracer) {
                printf("STORE %s ground impact at (%.0f %.0f %.0f): WDAT radius %d damage %d, EXPL %s radius %d "
                       "damage %d exte %.0f\n",
                       this->obj->name.c_str(), position.x, position.y, position.z, (int) this->obj->wdat->radius,
                       (int) this->obj->wdat->damage,
                       this->obj->explos != nullptr && this->obj->explos->objct != nullptr
                           ? this->obj->explos->objct->name.c_str() : "-",
                       this->obj->explos != nullptr ? (int) this->obj->explos->x : -1,
                       this->obj->explos != nullptr ? (int) this->obj->explos->y : -1,
                       this->obj->explos != nullptr && this->obj->explos->objct != nullptr
                           ? this->obj->explos->objct->exte_radius : -1.0f);
            }
            bool blast_store = this->obj->entity_type == EntityType::bomb ||
                               this->obj->entity_type == EntityType::torp || this->obj->entity_type == EntityType::nplm;
            if (blast_store && this->obj->explos != nullptr && this->obj->explos->objct != nullptr &&
                this->obj->explos->x > 0) {
                // the terrain pair kills the store; its explosion object (EXPL: model, radius, damage, e.g. Mk82
                // GRNDEX4 75 / 350) is the blast, reaching what its EXTE sphere touches (see areaBlast)
                this->mission->areaBlast(position, this->obj->explos->x, this->obj->explos->y, this->shooter, nullptr,
                                         EntityType::bomb, this->obj->explos->objct);
            } else if (this->obj->wdat->radius > 5 && blast_store) {
                for (auto entity : this->mission->actors) {
                    float distance = entity->object->position.Distance(&position);
                    if (!entity->object->alive) {
                        continue;
                    }
                    if (distance < this->obj->wdat->radius) {
                        auto hit_event = std::make_unique<MissionEventActorHit>();
                        hit_event->attacker = this->shooter;
                        hit_event->target = entity;
                        hit_event->weapon = this;
                        hit_event->mission = this->mission;
                        MessageBus::getInstance().publish(std::move(hit_event));
                    }
                }
            }
            if (this->obj->explos != nullptr && this->obj->explos->objct != nullptr) {
                SCExplosion *explosion = new SCExplosion(this->obj->explos->objct, position);
                this->mission->explosions.push_back(explosion);
                if (this->obj->entity_type != EntityType::tracer) {
                    this->mission->playEffect(SoundEffectIds::EXPLOSION_3, position);
                }
            }
        }
    }
    if (!this->alive && !this->round_logged && this->round_target != nullptr) {
        this->round_logged = true;
        printf("ROUND %s -> %s min %.1f range %.0f fired at %.0f passed right %.1f up %.1f nose %.1f"
               " | nose %+.2f round %+.2f deg rel_climb %+.1f t %.2f\n",
               this->shooter->actor_name.c_str(), this->round_target->actor_name.c_str(), this->round_min,
               this->distance, this->round_fire_range, this->round_off.x, this->round_off.y, this->round_off.z,
               this->round_fire_err.x, this->round_fire_err.y, this->round_fire_err.z, this->round_min_time);
    }
}

void GunSimulatedObject::Render() {
    if (this->obj->vertices.size() == 0) {
        Vector3D pos = {this->x, this->y, this->z};
        Vector3D dir =  {this->vx, this->vy, this->vz};
        float speed = dir.Length();
        dir.Normalize();
        RSEntity *appearance = this->obj;
        if (appearance->tracer_color[0] < 0 || appearance->tracer_info == nullptr) {
            Vector3D color = {1.0f, 0.85f, 0.3f}; // jaune-orangé typique d'un traceur
            Renderer.drawTracer(pos, dir, 20.0f /*longueur monde*/, 1.0f /*largeur en px*/, color, 1.0f);
            return;
        }
        // tracer appearance (class 1594h, line set by sub_4EA02): from the round back to round - its move this frame
        // x TRCR +76h, in the APPR TRCR INFO's two palette colours (head, then tail)
        // "its move this frame" is a frame of the original, which runs at about 32 frames a second in DOSBox
        // (measured: 27-40 distinct frames a second in a ZMBV capture of the GOG setup, 25000 cycles). The remake's
        // frames are shorter (60 and up), which drew lines a half to a quarter as long; the line is drawn with the
        // original's frame time, or the remake's when that is longer.
        const float original_frame_time = 1.0f / 32.0f;
        float frame_time = this->tps > 0 ? (std::max)(1.0f / (float) this->tps, original_frame_time) : original_frame_time;
        float length = speed * frame_time * appearance->tracer_info->shooter_speed_part;
        if (length < 0.5f) {
            length = 0.5f;
        }
        for (int half = 0; half < 2; half++) {
            const Texel *texel = Renderer.getPalette()->GetRGBColor((uint8_t) appearance->tracer_color[half]);
            Vector3D color = {texel->r / 255.0f, texel->g / 255.0f, texel->b / 255.0f};
            Vector3D centre = pos - dir * (length * (0.25f + 0.5f * (float) half));
            Renderer.drawTracer(centre, dir, length * 0.5f, 1.0f, color, 1.0f);
        }
    } else {
        Vector3D pos = {this->x, this->y, this->z};
        Vector3D orient = {this->azimuthf, this->elevationf, 0.0f};
        RSEntity *model = this->obj;
        // Durandal: once armed (DATA byte 1, 5 s) its tick swaps in the DAPR appearance, the braking chute
        if (this->obj->dapr_appearance != nullptr && this->flight_time >= (float) this->obj->bomb_arming_delay) {
            model = this->obj->dapr_appearance;
        }
        Renderer.drawModel(model, pos, orient);
    }
}

void DumbSimulatedObject::Simulate(float tps) {
    Vector3D gravity_force = { 0.0f, -this->weight * GRAVITY, 0.0f };
    Vector3D acceleration = gravity_force * (1.0f / this->weight);
    Vector3D position = {
        this->x,
        this->y,
        this->z
    };
    Vector3D velocity= {
        this->vx,
        this->vy,
        this->vz
    };
    this->tps = tps;
    float deltaTime = 1.0f / (float)tps;
    velocity = (velocity + (acceleration * deltaTime));
    position = position + velocity;
    this->vx = velocity.x;
    this->vy = velocity.y;
    this->vz = velocity.z;
    this->x = position.x;
    this->y = position.y;
    this->z = position.z;
    this->distance -= deltaTime;
    if (this->distance < 0) {
        this->alive = false;
    }
}

void DumbSimulatedObject::Render() {
    this->fps++;
    if (this->fps > 12) {
        this->fps = 0;
        this->current_frame = (this->current_frame + 1) % this->obj->animations.size();
    }
    Renderer.drawBillboard(
        {this->x, this->y, this->z},
        this->obj->animations[this->current_frame],
        1.0f
    );
}

void AgravSimulatedObject::Simulate(float tps) {
    this->tps = tps;
    float deltaTime = 1.0f / (float)tps;
    if (!this->airdens.isLoaded()) {
        TreEntry *airdens_entry = AssetManager::getInstance().GetEntryByName("..\\..\\DATA\\AIRDENS.TBL");
        if (airdens_entry != nullptr) {
            this->airdens.initFromRam(airdens_entry->data, airdens_entry->size);
        }
    }
    Vector3D velocity = {this->vx * tps, this->vy * tps, this->vz * tps};
    float speed = velocity.Length();
    Vector3D acceleration = {0.0f, -GRAVITY, 0.0f};
    if (speed > 0.0f) {
        float dynamic_pressure = 0.5f * this->airdens.densityAt(this->y) * speed * speed;
        Vector3D direction = velocity;
        direction.Normalize();
        acceleration = acceleration - direction * (this->obj->drag_coefficient * dynamic_pressure / this->obj->weight_in_kg);
    }
    velocity = velocity + acceleration * deltaTime;
    Vector3D step = velocity * deltaTime;
    this->last_px = this->x;
    this->last_py = this->y;
    this->last_pz = this->z;
    this->x += step.x;
    this->y += step.y;
    this->z += step.z;
    this->vx = step.x;
    this->vy = step.y;
    this->vz = step.z;
    this->lifetime_left -= deltaTime;
    if (this->lifetime_left <= 0.0f) {
        this->alive = false;
    }
}

void DebrisSimulatedObject::Simulate(float tps) {
    AgravSimulatedObject::Simulate(tps);
    if (this->alive && this->mission != nullptr && this->mission->area != nullptr &&
        this->y <= this->mission->area->getY(this->x, this->z)) {
        this->alive = false;
    }
    float dt = 1.0f / (float) tps;
    // loc_4BA94: with the INFO smoke flag, a trail of the INFO smoke type from P (here) to P - velocity x dt
    // (sub_4D1C9)
    if (this->alive && this->obj != nullptr && this->obj->debris_smoke) {
        if (this->smoke_set.getModel() != this->obj->debris_smoke_type) {
            this->smoke_set.setModel(this->obj->debris_smoke_type);
        }
        Vector3D velocity = {this->vx * tps, this->vy * tps, this->vz * tps};
        this->smoke_set.emitTrail({this->x, this->y, this->z}, velocity, dt);
    }
    this->smoke_set.update(dt);
}

void DebrisSimulatedObject::Render() {
    if (this->obj == nullptr) {
        return;
    }
    if (!this->obj->animations.empty()) {
        DumbSimulatedObject::Render();
        return;
    }
    Vector3D position = {this->x, this->y, this->z};
    Vector3D orientation = {this->azimuthf, this->elevationf, 0.0f};
    Renderer.drawModel(this->obj, position, orientation);
    this->smoke_set.render(Renderer.camera.getPosition());
}

int AgravSimulatedObject::seekerSignature(int aspec) {
    if (this->obj->radar_signature == nullptr) {
        return 0;
    }
    if (aspec == 3) {
        return this->obj->radar_signature->unknown3;
    }
    if (aspec == 4) {
        return this->obj->radar_signature->unknown2;
    }
    return (int)(this->obj->radar_signature->unknown1 * this->lifetime_left / this->obj->decoy_lifetime);
}

std::tuple<Vector3D, Vector3D> GuidedBombSimulatedObject::ComputeTrajectory(float tps) {
    this->tps = tps;
    float deltaTime = 1.0f / (float)tps;
    Vector3D position = {this->x, this->y, this->z};
    Vector3D velocity = {this->vx * tps, this->vy * tps, this->vz * tps};
    Vector3D right;
    if (this->run_iterations == 0) {
        this->nose = velocity;
        this->nose.Normalize();
        this->up = {0.0f, 1.0f, 0.0f};
        right = this->nose.CrossProduct(&this->up);
        right.Normalize();
        this->up = right.CrossProduct(&this->nose);
        if (!this->airdens.isLoaded()) {
            TreEntry *airdens_entry = AssetManager::getInstance().GetEntryByName("..\\..\\DATA\\AIRDENS.TBL");
            if (airdens_entry != nullptr) {
                this->airdens.initFromRam(airdens_entry->data, airdens_entry->size);
            }
        }
    }

    if (this->target != nullptr && this->guidance) {
        // GBMB update (loc_41F2B -> sub_41B84, once): the bomb takes its launcher's velocity and keeps that speed,
        // measured with the approximate length sub_5828E, for the rest of its guided flight
        if (!this->launch_speed_set) {
            if (this->shooter != nullptr && this->shooter->plane != nullptr) {
                velocity = this->shooter->plane->worldVelocity();
            }
            this->guided_speed = approxLength(velocity);
            this->launch_speed_set = true;
            if (!this->is_simulated) {
                printf("STORE %s guided at %.1f m/s (launcher velocity %.1f %.1f %.1f)\n", this->obj->name.c_str(),
                       this->guided_speed, velocity.x, velocity.y, velocity.z);
            }
        }
        Vector3D delta = {this->target->object->position.x - position.x,
                          this->target->object->position.y - position.y,
                          this->target->object->position.z - position.z};
        // sub_41BEF: lead = approximate distance / approximate speed, at most 1 s
        float dist = approxLength(delta);
        float speed = approxLength(velocity);
        float lead = 1.0f;
        if (speed != 0.0f) {
            lead = dist / speed;
        }
        if (lead > 1.0f) {
            lead = 1.0f;
        }
        if (this->target->plane != nullptr) {
            delta = delta + this->target->plane->worldVelocity() * lead;
        }

        steerFixed(this->nose, this->up, delta, this->obj->bomb_turn_rate * deltaTime, true);
        right = this->nose.CrossProduct(&this->up);

        velocity = this->nose * this->guided_speed;
    } else {
        float speed = velocity.Length();
        Vector3D acceleration = {0.0f, -GRAVITY, 0.0f};
        if (speed > 0.0f) {
            float dynamic_pressure = 0.5f * this->airdens.densityAt(position.y) * speed * speed;
            Vector3D direction = velocity;
            direction.Normalize();
            acceleration = acceleration - direction * (this->obj->drag_coefficient * dynamic_pressure / this->obj->weight_in_kg);
        }
        velocity = velocity + acceleration * deltaTime;
        this->nose = velocity;
        this->nose.Normalize();
        right = this->nose.CrossProduct(&this->up);
        this->up = right.CrossProduct(&this->nose);
        this->up.Normalize();
    }

    this->run_iterations++;
    Vector3D step = velocity * deltaTime;
    position = position + step;
    return {position, step};
}

// A GBU-15 is a BOMB object like the Mk82 (update loc_41A59): it takes part in the collision pass only once its
// arming timer (DATA byte +5Fh, started at release by sub_9FD1C) has run out, strikes what its EXTE sphere touches
// and, like any weapon, dies on contact; the terrain pass (sub_44BD5) needs no arming. Either way its explosion
// object (EXPL) is the blast.
void GuidedBombSimulatedObject::Simulate(float tps) {
    if (!this->alive) {
        return;
    }
    if (this->run_iterations == 0 && !this->is_simulated) {
        printf("STORE %s released: arming %d s, guided %d, exte %.1f, atmo %.4f, mass %d, EXPL %s %d / %d\n",
               this->obj->name.c_str(), (int) this->obj->bomb_arming_delay, (int) this->obj->bomb_guided,
               this->obj->exte_radius, this->obj->drag_coefficient, (int) this->obj->weight_in_kg,
               this->obj->explos != nullptr && this->obj->explos->objct != nullptr
                   ? this->obj->explos->objct->name.c_str() : "-",
               this->obj->explos != nullptr ? (int) this->obj->explos->x : -1,
               this->obj->explos != nullptr ? (int) this->obj->explos->y : -1);
    }
    bool armed = (float) this->run_iterations / (float) tps >= (float) this->obj->bomb_arming_delay;
    Vector3D position;
    Vector3D velocity;
    std::tie(position, velocity) = this->ComputeTrajectory(tps);
    this->updateStoreFrame(velocity);
    if (this->target != nullptr) {
        if (this->target->object->alive == false || this->target->is_destroyed) {
            this->target->weapon_shooted_at_me = nullptr;
            this->target = nullptr;
        } else {
            this->target->weapon_shooted_at_me = this;
        }
    }
    float azimut = 0.0f;
    float elevation = 0.0f;
    cartesianToPolar(velocity, &azimut, &elevation);
    this->azimuthf = (float)(azimut - M_PI_2);
    this->elevationf = (float)(M_PI_2 - elevation);
    this->vx = velocity.x;
    this->vy = velocity.y;
    this->vz = velocity.z;
    this->last_px = this->x;
    this->last_py = this->y;
    this->last_pz = this->z;
    this->x = position.x;
    this->y = position.y;
    this->z = position.z;
    if (this->is_simulated) {
        return;
    }
    bool has_blast = this->obj->explos != nullptr && this->obj->explos->objct != nullptr && this->obj->explos->x > 0;
    if (armed) {
        for (auto entity : this->mission->actors) {
            if (!this->partContact(entity, position, velocity)) {
                continue;
            }
            auto hit_event = std::make_unique<MissionEventActorHit>();
            hit_event->attacker = this->shooter;
            hit_event->target = entity;
            hit_event->weapon = this;
            hit_event->mission = this->mission;
            MessageBus::getInstance().publish(std::move(hit_event));
            this->alive = false;
            printf("STORE %s strikes %s#%d\n", this->obj->name.c_str(), entity->actor_name.c_str(), entity->actor_id);
            if (has_blast) {
                this->mission->explosions.push_back(new SCExplosion(this->obj->explos->objct, position));
                this->mission->playEffect(SoundEffectIds::EXPLOSION_3, position);
                this->mission->areaBlast(position, this->obj->explos->x, this->obj->explos->y, this->shooter,
                                         nullptr, EntityType::bomb, this->obj->explos->objct);
            }
            break;
        }
    }
    float ground = this->mission->area->getY(this->x, this->z);
    if (this->alive && this->y < ground) {
        this->alive = false;
        // the store is clamped to the ground before it blows up (terrain collision, type slot +10h sub_A089D)
        position.y = ground;
        this->y = ground;
        printf("STORE %s ground impact at (%.0f %.0f %.0f)%s\n", this->obj->name.c_str(), position.x, position.y,
               position.z, armed ? "" : " before arming");
        if (has_blast) {
            this->mission->explosions.push_back(new SCExplosion(this->obj->explos->objct, position));
            this->mission->playEffect(SoundEffectIds::EXPLOSION_3, position);
            this->mission->areaBlast(position, this->obj->explos->x, this->obj->explos->y, this->shooter, nullptr,
                                     EntityType::bomb, this->obj->explos->objct);
        }
    }
    if (!this->alive && this->target != nullptr) {
        this->target->weapon_shooted_at_me = nullptr;
    }
}

void AgmSimulatedObject::dropTarget(const char *reason) {
    printf("AGM %s t=%.2fs cible %s perdue : %s\n", this->obj->name.c_str(), (float)this->run_iterations / (float)this->tps,
           this->target->actor_name.c_str(), reason);
    this->target->weapon_shooted_at_me = nullptr;
    this->target = nullptr;
    this->guidance = false;
}

void AgmSimulatedObject::explode(Vector3D position) {
    this->mission->explosions.push_back(new SCExplosion(this->obj->explos->objct, position));
    this->mission->playEffect(SoundEffectIds::EXPLOSION_1, position);
    this->detonateBlast(position);
}

// MissileBody_GuidanceTick_42A4E : poursuite avec anticipation (MissileBody_SteerToTarget_42738), propulsion jusqu'à la
// vitesse maximale (MissileBody_BoostPhase_42632) puis croisière dans l'axe du nez (MissileBody_SetCruiseVelocity_42A1B),
// vol balistique sans cible.
std::tuple<Vector3D, Vector3D> AgmSimulatedObject::ComputeTrajectory(float tps) {
    this->tps = tps;
    float deltaTime = 1.0f / (float)tps;
    Vector3D position = {
        this->x,
        this->y,
        this->z
    };
    Vector3D velocity = {
        this->vx * tps,
        this->vy * tps,
        this->vz * tps
    };
    Vector3D world_up = {
        0.0f,
        1.0f,
        0.0f
    };
    auto *miss = this->obj->dynn_miss;
    float phi = 0.0f;
    float theta = 0.0f;
    if (this->run_iterations == 0) {
        this->launch_target = this->target;
        cartesianToPolar(velocity, &phi, &theta);
        this->azimuthf = phi - (float)M_PI_2;
        this->elevationf = (float)M_PI_2 - theta;
        this->missile_roll = 0.0f;
        printf("AGM %s lancement : vitesse %.1f m/s, vitesse maximale %.1f m/s -> %s, cible %s\n",
               this->obj->name.c_str(), velocity.Length(), miss->velovity_m_per_sec,
               velocity.Length() < miss->velovity_m_per_sec ? "propulsion" : "croisière immédiate",
               this->target != nullptr ? this->target->actor_name.c_str() : "aucune");
    }
    float heading = this->azimuthf + (float)M_PI_2;
    Vector3D nose = {
        cosf(this->elevationf) * sinf(heading),
        sinf(this->elevationf),
        cosf(this->elevationf) * cosf(heading)
    };
    Vector3D level_right = nose.CrossProduct(&world_up);
    level_right.Normalize();
    Vector3D level_up = level_right.CrossProduct(&nose);
    Vector3D up = level_up * cosf(this->missile_roll) + level_right * sinf(this->missile_roll);
    Vector3D right = nose.CrossProduct(&up);

    if (missFixedEnabled() && (this->target != nullptr || !this->no_thrust)) {
        // same MISS update (sub_42738 steering, sub_42632 / sub_42A1B thrust) as the air-to-air missiles, in the
        // original's integers
        Vector3D aim_delta;
        Vector3D aim_velocity;
        bool steering = this->target != nullptr && this->guidance;
        if (steering) {
            Vector3D aim = this->target->object->position;
            aim.y += aimRaise(this->target->object->entity);
            aim_delta = aim - position;
            if (this->target->plane != nullptr) {
                aim_velocity = this->target->plane->worldVelocity();
            }
        }
        velocity = this->stepMissFixed(velocity, nose, up, deltaTime, steering, aim_delta, aim_velocity);
        right = nose.CrossProduct(&up);
        right.Normalize();
    } else {
    // the engine's earlier floating-point update (SC_MISS_FLOAT), and the unguided fall without a target
    this->miss_fixed_ready = false;
    if (this->target != nullptr && this->guidance) {
        Vector3D aim = this->target->object->position;
        aim.y += aimRaise(this->target->object->entity);
        Vector3D delta = aim - position;
        float dist = approxLength(delta);
        float speed = approxLength(velocity);
        float lead = 1.0f;
        if (speed != 0.0f) {
            lead = dist / speed;
        }
        if (lead > 1.0f) {
            lead = 1.0f;
        }
        if (this->target->plane != nullptr) {
            delta = delta + this->target->plane->worldVelocity() * lead;
        }
        // same MISS steering (sub_42738) as the air-to-air missiles
        steerFixed(nose, up, delta, miss->turn_degre_per_sec * deltaTime, false);
        right = nose.CrossProduct(&up);
        right.Normalize();
    }

    Vector3D cruise = right * miss->cruise_lateral + nose * miss->velovity_m_per_sec + up * miss->cruise_normal;
    if (!this->no_thrust) {
        if (approxLength(velocity) < miss->velovity_m_per_sec) {
            float along = velocity.DotProduct(&nose) + miss->acceleration * deltaTime;
            velocity = nose * along;
        } else {
            velocity = cruise;
            this->no_thrust = true;
            printf("AGM %s t=%.2fs fin de la propulsion : croisière à %.1f m/s\n", this->obj->name.c_str(),
                   (float)this->run_iterations / (float)tps, miss->velovity_m_per_sec);
        }
    } else if (this->target != nullptr) {
        velocity = cruise;
    } else {
        velocity.y -= 9.797f * deltaTime; // dword_6FFD7
        nose = velocity;
        nose.Normalize();
        right = nose.CrossProduct(&up);
        up = right.CrossProduct(&nose);
        up.Normalize();
    }
    }

    cartesianToPolar(nose, &phi, &theta);
    this->azimuthf = phi - (float)M_PI_2;
    this->elevationf = (float)M_PI_2 - theta;
    level_right = nose.CrossProduct(&world_up);
    level_right.Normalize();
    level_up = level_right.CrossProduct(&nose);
    this->missile_roll = atan2f(up.DotProduct(&level_right), up.DotProduct(&level_up));

    if (this->run_iterations % (std::max)(1, (int) lroundf(tps)) == 0 && this->target != nullptr) {
        Vector3D delta = this->target->object->position - position;
        printf("AGM %s t=%.1fs vitesse %.1f m/s %s cible %s à %.0f m, %.1f° du nez\n", this->obj->name.c_str(),
               (float)this->run_iterations / (float)tps, velocity.Length(), this->no_thrust ? "croisière" : "propulsion",
               this->target->actor_name.c_str(), delta.Length(), nose.AngleBetween(delta));
    }
    this->run_iterations++;
    Vector3D step = velocity * deltaTime;
    position = position + step;
    return { position, step };
}

// Missile_UpdateSeekerAndFuse_42458 : durée de vol, chercheur une image sur 5 (aspect 5 : cible gardée à target_range
// au plus et dans le cône tracking_cone du nez), touché ; traînée allumée pendant tout le vol
// (SmokeTrail_EnableIfModelHasSmok_3D566 au lancement).
void AgmSimulatedObject::Simulate(float tps) {
    if (!this->alive) {
        return;
    }
    this->tps = tps;
    Vector3D current = {
        this->x,
        this->y,
        this->z
    };
    if ((float)(this->run_iterations + 1) / (float)tps >= (float)this->obj->missile_flight_time) {
        printf("AGM %s t=%.2fs fin de la durée de vol (%d s)\n", this->obj->name.c_str(),
               (float)this->run_iterations / (float)tps, this->obj->missile_flight_time);
        if (!this->is_simulated) {
            this->explode(current);
        }
        this->alive = false;
        if (this->target != nullptr) {
            this->target->weapon_shooted_at_me = nullptr;
        }
        return;
    }
    if (this->target != nullptr) {
        bool target_active = this->target->is_active || this->target == this->mission->player;
        if (!target_active) {
            this->dropTarget("cible inactive");
        } else if (!this->target->object->alive) {
            this->dropTarget("cible détruite");
        }
    }
    if (!this->is_simulated && this->target != nullptr && (this->run_iterations + 1) % 5 == 0) {
        float heading = this->azimuthf + (float)M_PI_2;
        Vector3D nose = {
            cosf(this->elevationf) * sinf(heading),
            sinf(this->elevationf),
            cosf(this->elevationf) * cosf(heading)
        };
        Vector3D own_velocity = Vector3D(this->vx, this->vy, this->vz) * (float)tps;
        SCSimulatedObject *decoy = nullptr;
        SCMissionActors *chosen =
            SCPlane::SeekerChoose(this->obj, this->target, nullptr, this->mission, current, nose, own_velocity, &decoy);
        if (chosen == nullptr) {
            Vector3D delta = this->target->object->position - current;
            char reason[160];
            snprintf(reason, sizeof(reason), "chercheur, %.0f m (portée %u m), %.1f° du nez (cône %u°)", delta.Length(),
                     this->obj->wdat->target_range, nose.AngleBetween(delta),
                     this->obj->wdat->tracking_cone);
            this->dropTarget(reason);
        }
    }
    this->guidance = this->target != nullptr;

    // proximity fuse (MISS update loc_42458, same class as the air-to-air missiles): the missile bursts, no hit
    if (this->target != nullptr && !this->is_simulated && this->obj->missile_fuse_radius > 0 &&
        approxLength(this->target->object->position - current) < (float) this->obj->missile_fuse_radius) {
        printf("AGM %s t=%.2fs fuse burst at %.0f from %s\n", this->obj->name.c_str(),
               (float)this->run_iterations / (float)tps, (this->target->object->position - current).Length(),
               this->target->actor_name.c_str());
        this->explode(current);
        this->alive = false;
        this->target->weapon_shooted_at_me = nullptr;
        return;
    }

    Vector3D position;
    Vector3D velocity;
    std::tie(position, velocity) = this->ComputeTrajectory(tps);
    if (this->target != nullptr) {
        this->target->weapon_shooted_at_me = this;
    }
    if (this->target != nullptr && !this->is_simulated) {
        // direct hit = contact of the EXTE spheres over the step (collision pass), once clear of the launcher
        if (this->launcher_clear && this->contactWith(this->target, current, position, 1.0f / (float) tps)) {
            printf("AGM %s t=%.2fs touche %s\n", this->obj->name.c_str(), (float)this->run_iterations / (float)tps,
                   this->target->actor_name.c_str());
            auto hit_event = std::make_unique<MissionEventActorHit>();
            hit_event->attacker = this->shooter;
            hit_event->target = this->target;
            hit_event->weapon = this;
            hit_event->mission = this->mission;
            MessageBus::getInstance().publish(std::move(hit_event));
            return;
        }
    }
    // (with no target a Maverick strikes things only by contact, in clearedCollision)
    if (SCMissionActors *struck = this->clearedCollision()) {
        auto hit_event = std::make_unique<MissionEventActorHit>();
        hit_event->attacker = this->shooter;
        hit_event->target = struck;
        hit_event->weapon = this;
        hit_event->mission = this->mission;
        MessageBus::getInstance().publish(std::move(hit_event));
        this->alive = false;
        if (this->target != nullptr) {
            this->target->weapon_shooted_at_me = nullptr;
        }
        this->explode(Vector3D(this->x, this->y, this->z));
        return;
    }
    float dist = (this->shooter->plane->position - current).Length();
    float dt = 1.0f / (float)tps;
    if (dist > 30 && this->obj->smoke.present) {
        if (this->smoke_set.getModel() != this->obj->smoke.type) {
            this->smoke_set.setModel(this->obj->smoke.type);
        }
        Vector3D orientation = {
            this->azimuthf,
            this->elevationf,
            0.0f
        };
        Vector3D local = {
            this->obj->smoke.x,
            this->obj->smoke.y,
            this->obj->smoke.z
        };
        this->smoke_set.spawnAlongSegment(smokeEmissionPoint(position, orientation, local),
                                          smokeEmissionPoint(current, orientation, local), dt);
    }
    this->smoke_set.update(dt);

    this->vx = velocity.x;
    this->vy = velocity.y;
    this->vz = velocity.z;
    this->last_px = this->x;
    this->last_py = this->y;
    this->last_pz = this->z;
    this->x = position.x;
    this->y = position.y;
    this->z = position.z;
    Vector3D length_vect = {
        this->x - this->last_px,
        this->y - this->last_py,
        this->z - this->last_pz
    };
    this->distance += length_vect.Length();
    if (this->y < this->mission->area->getY(this->x, this->z)) {
        SCMissionActors *aimed = this->launch_target;
        if (aimed != nullptr && aimed->object != nullptr) {
            Vector3D off = position - aimed->object->position;
            printf("AGM %s t=%.2fs impact au sol, %.0f m from %s#%d (dx %.0f dy %.0f dz %.0f)\n",
                   this->obj->name.c_str(), (float)this->run_iterations / (float)tps, off.Length(),
                   aimed->actor_name.c_str(), aimed->actor_id, off.x, off.y, off.z);
        } else {
            printf("AGM %s t=%.2fs impact au sol\n", this->obj->name.c_str(), (float)this->run_iterations / (float)tps);
        }
        if (!this->is_simulated) {
            // the terrain pair kills the missile; only its explosion object's blast reaches what is around
            this->explode(position);
        }
        this->alive = false;
        if (this->target != nullptr) {
            this->target->weapon_shooted_at_me = nullptr;
        }
    }
}

namespace {
// EJEC DATA (sub_A6CA0): dword launch speed (8.8), dword chute timer (8.8 s), dword chute ceiling, 8-byte chute name
void readEjecData(TreEntry *entry, EjectionSeatSimulatedObject *seat) {
    if (entry == nullptr) {
        return;
    }
    const uint8_t *d = entry->data;
    size_t n = entry->size;
    for (size_t i = 0; i + 8 + 20 <= n; i++) {
        if (d[i] == 'E' && d[i + 1] == 'J' && d[i + 2] == 'E' && d[i + 3] == 'C' && i + 12 + 28 <= n &&
            d[i + 4] == 'D' && d[i + 5] == 'A' && d[i + 6] == 'T' && d[i + 7] == 'A') {
            const uint8_t *p = d + i + 12;
            auto le32 = [](const uint8_t *q) {
                return (int32_t)(q[0] | (q[1] << 8) | (q[2] << 16) | ((uint32_t)q[3] << 24));
            };
            seat->launch_speed = le32(p) / 256.0f;
            seat->chute_timer = le32(p + 4) / 256.0f;
            seat->chute_ceiling = (float)le32(p + 8);
            std::string name;
            for (int k = 0; k < 8 && p[12 + k] != 0; k++) {
                name.push_back((char)p[12 + k]);
            }
            if (!name.empty()) {
                seat->chute_name = name;
            }
            return;
        }
    }
}

// Approximate quadratic drag, kept only as a fallback when AIRDENS.TBL cannot be read: the seat (AGRV) and the
// chute (PARA, whose linear motion is AGRV's) use the original's formula.
Vector3D applyDrag(Vector3D velocity, float k, float dt) {
    float speed = velocity.Length();
    if (speed <= 0.0f) {
        return velocity;
    }
    float factor = 1.0f - k * speed * dt;
    if (factor < 0.0f) {
        factor = 0.0f;
    }
    return velocity * factor;
}
}

EjectionSeatSimulatedObject::EjectionSeatSimulatedObject() {
    AssetManager &Assets = AssetManager::getInstance();
    std::string path = "..\\..\\DATA\\OBJECTS\\EJECSEAT.IFF";
    TreEntry *smk = Assets.GetEntryByName(path.c_str());
    this->ejection_seat_obj = new RSEntity();
    this->ejection_seat_obj->InitFromRAM(smk->data, smk->size, "EJECSEAT.IFF");
    readEjecData(smk, this);
    smk = Assets.GetEntryByName("..\\..\\DATA\\OBJECTS\\EJGUY.IFF");
    this->pilot_obj = new RSEntity();
    this->pilot_obj->InitFromRAM(smk->data, smk->size, "EJGUY.IFF");
    this->weight = 150.0f;
}

EjectionSeatSimulatedObject::~EjectionSeatSimulatedObject() {
    if (this->ejection_seat_obj != nullptr) {
        delete this->ejection_seat_obj;
        this->ejection_seat_obj = nullptr;
    }
}

void EjectionSeatSimulatedObject::launch(Vector3D position, Vector3D jet_velocity, Vector3D up) {
    up.Normalize();
    Vector3D start = position + up * 2.0f;
    this->x = start.x;
    this->y = start.y;
    this->z = start.z;
    Vector3D v = jet_velocity + up * this->launch_speed;
    this->vx = v.x;
    this->vy = v.y;
    this->vz = v.z;
}

bool EjectionSeatSimulatedObject::readyForChute() {
    if (this->chute_timer > 0.0f) {
        return false;
    }
    float ground = this->mission != nullptr ? this->mission->area->getY(this->x, this->z) : 0.0f;
    return this->y - ground < this->chute_ceiling;
}

void EjectionSeatSimulatedObject::Simulate(float tps) {
    if (tps <= 0) {
        return;
    }
    this->tps = tps;
    float deltaTime = 1.0f / (float)tps;
    this->chute_timer -= deltaTime;
    Vector3D velocity = {this->vx, this->vy, this->vz};
    // EJECSEAT.IFF's DYNM form is "DYNM 250, ATMO 314 (1.227), GRAV, AGRV": the seat moves with the AGRV class
    // (sub_47211), a = g - (Catmo * q / m) * v_hat, q = 0.5 * rho * |v|^2 with rho = AIRDENS.TBL / 1024, as the
    // bombs do; terminal speed about 56 at sea level. Before, an approximation with a terminal speed of about 70.
    {
        static RSAirdens seat_airdens;
        if (!seat_airdens.isLoaded()) {
            TreEntry *airdens_entry = AssetManager::getInstance().GetEntryByName("..\\..\\DATA\\AIRDENS.TBL");
            if (airdens_entry != nullptr) {
                seat_airdens.initFromRam(airdens_entry->data, airdens_entry->size);
            }
        }
        const float catmo = 314.0f / 256.0f;
        const float mass = 250.0f;
        velocity.y -= 9.797f * deltaTime;
        float speed = velocity.Length();
        if (speed > 0.0f && seat_airdens.isLoaded()) {
            float q = 0.5f * (seat_airdens.rawAt(this->y) / 1024.0f) * speed * speed;
            float dv = (catmo * q / mass) * deltaTime;
            velocity = dv >= speed ? Vector3D{0.0f, 0.0f, 0.0f} : velocity * (1.0f - dv / speed);
        } else if (!seat_airdens.isLoaded()) {
            velocity = applyDrag(velocity, 0.002f, deltaTime);
        }
    }
    // sub_A6DF2 gives the seat a -90 deg/s rotation rate (vtable +2Ch, 0xFFFFA600)
    this->tumble -= 90.0f * deltaTime;
    this->vx = velocity.x;
    this->vy = velocity.y;
    this->vz = velocity.z;
    this->x += velocity.x * deltaTime;
    this->y += velocity.y * deltaTime;
    this->z += velocity.z * deltaTime;
    if (this->y < this->mission->area->getY(this->x, this->z)) {
        this->alive = false;
    }
}
void EjectionSeatSimulatedObject::Render() {
    Vector3D position = { this->x, this->y, this->z };
    Vector3D orientation = { 0.0f, -1.5f, this->tumble * (float)M_PI / 180.0f };
    Renderer.drawModel(this->ejection_seat_obj, position, orientation);
    // EJGUY is the seat's CHLD: the pilot rides the seat until the chute replaces it
    Renderer.drawModel(this->pilot_obj, position, orientation);
}

EjectedPilotSimulatedObject::EjectedPilotSimulatedObject() {
    AssetManager &Assets = AssetManager::getInstance();
    std::string path = "..\\..\\DATA\\OBJECTS\\CHUTE.IFF";
    TreEntry *smk = Assets.GetEntryByName(path.c_str());
    this->ejected_pilot_obj = new RSEntity();
    this->ejected_pilot_obj->InitFromRAM(smk->data, smk->size, "CHUTE.IFF");
    this->weight = 20.0f;
}

EjectedPilotSimulatedObject::~EjectedPilotSimulatedObject() {
    if (this->ejected_pilot_obj != nullptr) {
        delete this->ejected_pilot_obj;
        this->ejected_pilot_obj = nullptr;
    }
}

void EjectedPilotSimulatedObject::Simulate(float tps) {
    if (tps <= 0) {
        return;
    }
    this->tps = tps;
    float deltaTime = 1.0f / (float)tps;
    Vector3D velocity = {this->vx, this->vy, this->vz};
    // CHUTE.IFF's DYNM form is "DYNM 113, ORDY, STBL, ATMO 12.4, GRAV, PARA". The PARA class (vtable 1D4Ah, update
    // loc_4F4EE) computes its force with the same routines as AGRV (gravity sub_47140, drag sub_46F5E reading the
    // ATMO value, integration sub_46392) and only adds an orientation step (sub_4791E / sub_4696C). So the canopy
    // falls with a = g - (Catmo * q / m) * v_hat: terminal speed about 11.8 at sea level. Before, an approximation
    // (one fifth of the speed per second of drag) that settled at about 7.
    {
        static RSAirdens chute_airdens;
        if (!chute_airdens.isLoaded()) {
            TreEntry *airdens_entry = AssetManager::getInstance().GetEntryByName("..\\..\\DATA\\AIRDENS.TBL");
            if (airdens_entry != nullptr) {
                chute_airdens.initFromRam(airdens_entry->data, airdens_entry->size);
            }
        }
        float catmo = 3174.0f / 256.0f;
        float mass = 113.0f;
        if (this->ejected_pilot_obj != nullptr && this->ejected_pilot_obj->drag_coefficient > 0.0f &&
            this->ejected_pilot_obj->weight_in_kg > 0) {
            catmo = this->ejected_pilot_obj->drag_coefficient;
            mass = (float) this->ejected_pilot_obj->weight_in_kg;
        }
        velocity.y -= 9.797f * deltaTime;
        float speed = velocity.Length();
        float rho = chute_airdens.isLoaded() ? chute_airdens.rawAt(this->y) / 1024.0f : 0.0f;
        if (speed > 0.0f && chute_airdens.isLoaded()) {
            float q = 0.5f * rho * speed * speed;
            float dv = (catmo * q / mass) * deltaTime;
            velocity = dv >= speed ? Vector3D{0.0f, 0.0f, 0.0f} : velocity * (1.0f - dv / speed);
        } else if (!chute_airdens.isLoaded()) {
            velocity = applyDrag(velocity, 0.2f, deltaTime);
        }
        this->stabilise(velocity, rho, deltaTime);
    }
    this->vx = velocity.x;
    this->vy = velocity.y;
    this->vz = velocity.z;
    this->x += velocity.x * deltaTime;
    this->y += velocity.y * deltaTime;
    this->z += velocity.z * deltaTime;
    if (this->y < this->mission->area->getY(this->x, this->z)) {
        this->alive = false;
    }
}

// PARA orientation step, STBL (sub_4791E, then sub_4696C integrates its output into the rates): a weathervane.
// Two flow angles are measured from the body-frame velocity (SC body: x right, y nose, z up), in "degrees" as
// 57.29 x sine: a1 = -57.29 vz / |(vy, vz)| and a2 = -57.29 vx / |(vx, vy)|, both forced to +/-90 when the flow
// comes from behind (vy < 0). Against the trims (0, zeroed by sub_A52FD) each loop asks for the rate
// 2 sqrt(k |e|), k = q x C / 100 (q = 0.5 rho V^2, C the STBL dword), the second loop with the opposite sign, capped
// at |e| x fps so it cannot overshoot in a frame, and 0 under the 0x38-raw (0.219 deg) deadband. The angular
// acceleration that would reach it in one frame is limited to +/-3k unless the rate is braking. fps is the frame
// rate clamped to [2, 25] (dword_70454).
void EjectedPilotSimulatedObject::stabilise(const Vector3D &velocity, float rho, float dt) {
    if (dt <= 0.0f || this->ejected_pilot_obj == nullptr) {
        return;
    }
    float C = this->ejected_pilot_obj->stability_gain;
    Vector3D f = this->canopy_nose;
    Vector3D u = this->canopy_up;
    Vector3D r = f.CrossProduct(&u);
    Vector3D v = velocity;
    float vbx = v.DotProduct(&r);
    float vby = v.DotProduct(&f);
    float vbz = v.DotProduct(&u);
    const float K = 57.29f;
    float h1 = sqrtf(vby * vby + vbz * vbz);
    float h2 = sqrtf(vbx * vbx + vby * vby);
    float a1 = h1 > 0.0f ? -K * vbz / h1 : 0.0f;
    float a2 = h2 > 0.0f ? -K * vbx / h2 : 0.0f;
    if (vby < 0.0f) {
        a1 = a1 > 0.0f ? 90.0f : -90.0f;
        a2 = a2 > 0.0f ? 90.0f : -90.0f;
    }
    float e1 = 0.0f - a1;
    float e2 = 0.0f - a2;
    float speed = v.Length();
    float k = 0.5f * rho * speed * speed * C / 100.0f;
    float fps = (std::min)(GameTimer::ORIGINAL_FPS, (std::max)(2.0f, 1.0f / dt));
    float w1 = (e1 > 0.0f ? 1.0f : -1.0f) * 2.0f * sqrtf(k * fabsf(e1));
    float w2 = -(e2 > 0.0f ? 1.0f : -1.0f) * 2.0f * sqrtf(k * fabsf(e2));
    float L1 = e1 * fps;
    float L2 = e2 * fps;
    w1 = L1 > 0.0f ? (std::min)(w1, L1) : (std::max)(w1, L1);
    w2 = L2 > 0.0f ? (std::max)(w2, -L2) : (std::min)(w2, -L2);
    if (fabsf(e1) < 56.0f / 256.0f) {
        w1 = 0.0f;
    }
    if (fabsf(e2) < 56.0f / 256.0f) {
        w2 = 0.0f;
    }
    float acc1 = (w1 - this->stbl_rate1) * fps;
    float acc2 = (w2 - this->stbl_rate2) * fps;
    float amax = 3.0f * k;
    float c1 = (std::max)(-amax, (std::min)(amax, acc1));
    float c2 = (std::max)(-amax, (std::min)(amax, acc2));
    if ((w1 > 0.0f && this->stbl_rate1 > w1) || (w1 < 0.0f && this->stbl_rate1 < w1)) {
        c1 = acc1;
    }
    if ((w2 > 0.0f && this->stbl_rate2 > w2) || (w2 < 0.0f && this->stbl_rate2 < w2)) {
        c2 = acc2;
    }
    this->stbl_rate1 += c1 * dt;
    this->stbl_rate2 += c2 * dt;
    // the rates turn the body frame: loop 1 swings the nose toward its up axis (a positive error, flow below the
    // nose's up side), loop 2 swings it sideways (its sign is opposite, so a negative rate turns the nose right)
    float t1 = this->stbl_rate1 * dt * (float) M_PI / 180.0f;
    float t2 = this->stbl_rate2 * dt * (float) M_PI / 180.0f;
    Vector3D nf = f * cosf(t1) + u * sinf(t1);
    Vector3D nu = u * cosf(t1) - f * sinf(t1);
    f = nf * cosf(t2) - r * sinf(t2);
    f.Normalize();
    r = f.CrossProduct(&nu);
    r.Normalize();
    u = r.CrossProduct(&f);
    u.Normalize();
    this->canopy_nose = f;
    this->canopy_up = u;
    this->run_iterations++;
    if (this->tps > 0 && this->run_iterations % (std::max)(1, (int) lroundf(this->tps)) == 0) {
        Vector3D down = {0.0f, -1.0f, 0.0f};
        printf("CANOPY t=%ds C=%.2f k=%.2f nose %.1f deg off vertical, flow %.1f deg off vertical, rates %.1f %.1f\n",
               (int) (this->run_iterations / this->tps), C, k, f.AngleBetween(down), speed > 0.0f ? v.AngleBetween(down) : 0.0f,
               this->stbl_rate1, this->stbl_rate2);
    }
}

void EjectedPilotSimulatedObject::Render() {
    Vector3D position = { this->x, this->y, this->z };
    // body frame -> the renderer's yaw (about Y), pitch (about Z) and roll (about the model's X): nose =
    // (cos el cos az, sin el, -cos el sin az); at roll 0 the model's up is d(nose)/d(el), its +Z (sin az, 0, cos az)
    const Vector3D &f = this->canopy_nose;
    float el = asinf((std::max)(-1.0f, (std::min)(1.0f, f.y)));
    float az = atan2f(-f.z, f.x);
    Vector3D up0 = {-sinf(el) * cosf(az), cosf(el), sinf(el) * sinf(az)};
    Vector3D z0 = {sinf(az), 0.0f, cosf(az)};
    float roll = atan2f(this->canopy_up.DotProduct(&z0), this->canopy_up.DotProduct(&up0));
    Vector3D orientation = {az, el, roll};
    Renderer.drawModel(this->ejected_pilot_obj, position, orientation);
}
