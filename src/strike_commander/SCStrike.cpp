//
//  SCStrike.cpp
//  libRealSpace
//
//  Created by fabien sanglard on 1/28/2014.
//  Copyright (c) 2014 Fabien Sanglard. All rights reserved.
//

#include "precomp.h"
#include <cctype>
#include <tuple>
#include <optional>
#include <algorithm>
#include <cmath>
#include "SCStrike.h"
#include "SCAIBrain.h"
#include "GameInput.h"
#include "GameSettings.h"
#include "../realspace/block_def.h"
#include "../engine/gametimer.h"
#define SC_WORLD 1100
#define RENDER_DISTANCE 40000.0f
// The autopilot is the AUTOPILT fly-by (about 3.4 s in the original's RAM, MISN-1A), then the jump; the original's
// further 1 s still, from behind the jet, is dropped (the player flies again at once).

static Matrix invertRigidBodyMatrix(const Matrix& m) {
    Matrix out;
    out.Identity();
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            out.v[c][r] = m.v[r][c];
        }
    }
    const float tx = m.v[3][0];
    const float ty = m.v[3][1];
    const float tz = m.v[3][2];
    out.v[3][0] = -(out.v[0][0] * tx + out.v[1][0] * ty + out.v[2][0] * tz);
    out.v[3][1] = -(out.v[0][1] * tx + out.v[1][1] * ty + out.v[2][1] * tz);
    out.v[3][2] = -(out.v[0][2] * tx + out.v[1][2] * ty + out.v[2][2] * tz);
    return out;
}

static void drawTargetSquareOverlay(int32_t viewportW,
                                int32_t viewportH,
                                const Matrix& projection,
                                const Matrix& view,
                                const Vector3D& targetWorldPos) {
    Vector3DHomogeneous v = {targetWorldPos.x, targetWorldPos.y, targetWorldPos.z, 1.0f};
    Matrix viewM = view;
    Matrix projM = projection;
    Vector3DHomogeneous viewPos = viewM.multiplyMatrixVector(v);
    Vector3DHomogeneous clipPos = projM.multiplyMatrixVector(viewPos);

    if (clipPos.w <= 0.0f) {
        return;
    }

    const float ndcX = clipPos.x / clipPos.w;
    const float ndcY = clipPos.y / clipPos.w;
    const float ndcZ = clipPos.z / clipPos.w;

    if (ndcX < -1.0f || ndcX > 1.0f || ndcY < -1.0f || ndcY > 1.0f || ndcZ < -1.0f || ndcZ > 1.0f) {
        return;
    }

    const int px = (int)((ndcX * 0.5f + 0.5f) * (float)viewportW);
    const int py = (int)((0.5f - ndcY * 0.5f) * (float)viewportH);
    
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0.0, (double)viewportW, (double)viewportH, 0.0, -1.0, 1.0);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_DEPTH_TEST);

    glColor3f(0.0f, 1.0f, 0.0f);
    const float s = 8.0f;
    glBegin(GL_LINE_LOOP);
    glVertex2f((float)px - s, (float)py - s);
    glVertex2f((float)px + s, (float)py - s);
    glVertex2f((float)px + s, (float)py + s);
    glVertex2f((float)px - s, (float)py + s);
    glEnd();

    glEnable(GL_DEPTH_TEST);
    

    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);

}
void SCStrike::renderVirtualCockpit() {
    if (this->virtual_cockpit != nullptr) {
        VirtualCockpitContext ctx;
        ctx.camera = this->camera;
        ctx.plane = this->player_plane;
        ctx.eye_y = this->eye_y;
        ctx.gunsight_hud_offset = this->gunsight_hud_offset;
        ctx.mouse_control = this->mouse_control;
        this->virtual_cockpit->render(ctx);
    }
    this->afterCockpitSceneRendered();
}
/**
 * @brief Constructor
 *
 * Initializes the SCStrike object with a default camera position and
 * other variables.
 */
SCStrike::SCStrike() {
    this->camera_mode = 0;
    this->camera_pos = {-169.0f, 79.0f, -189.0f};
    this->counter = 0;
    if (Game == nullptr) {
        Game = &GameEngine::instance();
    }
    this->m_keyboard = Game->getKeyboard();
    if (this->Screen == nullptr) {
        this->Screen = &RSScreen::instance();
    }
    RSScreen &scr = RSScreen::instance();
    this->max_stick_x = scr.width / 2;
    this->max_stick_y = scr.height / 2;
}

SCStrike::~SCStrike() {
    Game->direct_mouse_control = false;
    Mixer.stopAllSoundFx();
    delete this->flight_options;
    this->flight_options = nullptr;
    delete this->virtual_cockpit;
    this->virtual_cockpit = nullptr;
    if (this->current_mission != nullptr) {
        printf("STRIKE: destruction de la mission %s\n", this->miss_file_name.c_str());
        this->current_mission->cleanup();
        delete this->current_mission;
        this->current_mission = nullptr;
    }
}
void SCStrike::registerSimulatorInputs() {
    
}
// STRIKE.EXE's approximate vector length (sub_5828E) on 24.8 integers: max + min/4 + mid/4 + mid/8 - mid/32, each
// shift on the integer.
static int64_t originalApproxLength(const int64_t v[3]) {
    uint64_t a = (uint64_t) std::llabs(v[0]), b = (uint64_t) std::llabs(v[1]), c = (uint64_t) std::llabs(v[2]);
    if (a < b) std::swap(a, b);
    if (a < c) std::swap(a, c);
    if (b < c) std::swap(b, c);
    uint64_t len = a + (c >> 2);
    b >>= 2;
    len += b;
    b >>= 1;
    len += b;
    b >>= 2;
    len -= b;
    return (int64_t) len;
}

// sub_5593A: each component (24.8) becomes (component << 8) / approximate length, the division truncating toward zero
static void originalNormalize(int64_t v[3]) {
    int64_t len = originalApproxLength(v);
    if (len == 0) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        v[i] = (v[i] * 256) / len;
    }
}

// One step of the autopilot jump (sub_7A054 loc_7A5DC), in the original's arithmetic: the vector to the nav point
// (24.8, x east, y north, z up) is first brought under 256 m by arithmetic shifts of 3 bits (sub_55B04 -> sub_55868),
// then normalized to a 1/256 unit vector (sub_5593A, twice through sub_55A9E) and scaled to the step (imul, shrd 8).
// The small vertical component loses most to the truncations: in MISN-1A the second jump ends at 5811 m in the
// original, not the 5691 m of an exact straight line from 7110 m to the 5100 m nav point. Remake axes in and out.
static Vector3D originalJumpStep(const Vector3D &from, const Vector3D &to, float step_length) {
    int64_t v[3] = {
        (int64_t) lroundf(to.x * 256.0f) - (int64_t) lroundf(from.x * 256.0f),
        (int64_t) lroundf(-to.z * 256.0f) - (int64_t) lroundf(-from.z * 256.0f),
        (int64_t) lroundf(to.y * 256.0f) - (int64_t) lroundf(from.y * 256.0f),
    };
    int64_t a[3] = {std::llabs(v[0]), std::llabs(v[1]), std::llabs(v[2])};
    int shift = 0;
    while (a[0] > 0x10000 || a[1] > 0x10000 || a[2] > 0x10000) {
        for (int i = 0; i < 3; i++) {
            a[i] >>= 3;
        }
        shift += 3;
    }
    if (shift != 0) {
        for (int i = 0; i < 3; i++) {
            v[i] >>= shift;
        }
    }
    originalNormalize(v);
    originalNormalize(v);
    int64_t step = (int64_t) lroundf(step_length * 256.0f);
    if (step != 0x100) {
        for (int i = 0; i < 3; i++) {
            v[i] = (v[i] * step) >> 8;
        }
    }
    return Vector3D((float) v[0] / 256.0f, (float) v[2] / 256.0f, -(float) v[1] / 256.0f);
}

// sub_5828E on a remake-axes vector, in metres
static float originalDistance(const Vector3D &d) {
    int64_t v[3] = {(int64_t) lroundf(d.x * 256.0f), (int64_t) lroundf(d.z * 256.0f), (int64_t) lroundf(d.y * 256.0f)};
    return (float) originalApproxLength(v) / 256.0f;
}

// sub_7A054 -> sub_6CE60 (sub_A8A87): the flight is the mission's friendly list in its own order, live aircraft only
std::vector<SCMissionActors *> SCStrike::autopilotFlight() {
    std::vector<SCMissionActors *> flight;
    SCMissionActors *player_actor = this->current_mission->player;
    for (auto team : this->current_mission->friendlies) {
        if (team == player_actor) {
            flight.push_back(team);
            continue;
        }
        if (!team->is_active || team->plane == nullptr || team->is_destroyed) {
            continue;
        }
        if (team->plane == this->player_plane || team->plane->crached || team->plane->ejected) {
            continue;
        }
        flight.push_back(team);
    }
    if (std::find(flight.begin(), flight.end(), player_actor) == flight.end()) {
        flight.insert(flight.begin(), player_actor);
    }
    return flight;
}

// sub_79DA0 (GOG ovr006 a64b:0000): member 1 at leader + B + A, member 2 at leader + B - A, member 3 at
// leader + 3B + A, ... with A = the leader's right x 100 m and B = its nose x -50 m, both doubled when the last
// argument is set
static std::vector<Vector3D> flightSlots(Vector3D leader, float azimuth_deg, size_t count, bool doubled) {
    float az = degreeToRad(azimuth_deg);
    const float scale = doubled ? 2.0f : 1.0f;
    const Vector3D heading(-sinf(az), 0.0f, -cosf(az));
    // right = forward x up = (-fz, 0, fx)
    const Vector3D right(-heading.z * 100.0f * scale, 0.0f, heading.x * 100.0f * scale);
    const Vector3D back(heading.x * -50.0f * scale, 0.0f, heading.z * -50.0f * scale);
    std::vector<Vector3D> slots;
    Vector3D slot = leader + back + right;
    for (size_t i = 0; i < count; i++) {
        if (i == 0) {
            slots.push_back(leader);
            continue;
        }
        slots.push_back(slot);
        if ((i & 1) == 1) {
            slot = slot - right - right;
        } else {
            slot = slot + right + right + back + back;
        }
    }
    return slots;
}

// sub_7A054 before the AUTOPILT fly-by (GOG ovr006 a64b:049c-0651): the leader (list[0]) is raised to at least 2000 m
// above the ground (0x7D000), turned level toward the nav point and given 350 m/s (0x15E00, sub_348C); then
// sub_79DA0 with its last argument 0 puts every other member, the player included, 100 m to the side and 50 m back
// per slot, with the leader's heading and speed. Measured in the original (MISN-1A, 54 frames after A): STERN
// 101 m abeam and 52 m ahead of the player, the C-130 199 m abeam. Before, the flight kept its formation (STERN
// about 500 m away in his PROG slot) through the fly-by, so the camera never passed within the whoosh's 200 m.
void SCStrike::autopilotLineUp() {
    SCMission *m = this->current_mission;
    if (m == nullptr || this->nav_point_id >= m->waypoints.size()) {
        return;
    }
    std::vector<SCMissionActors *> flight = this->autopilotFlight();
    SCMissionActors *player_actor = m->player;
    SCPlane *leader = flight.front() == player_actor ? this->player_plane : flight.front()->plane;
    Vector3D start = {leader->x, leader->y, leader->z};
    float ground = m->aiGroundHeight(start);
    if (start.y - ground < 2000.0f) {
        start.y = ground + 2000.0f;
    }
    Vector3D destination = m->waypoints[this->nav_point_id]->spot->position;
    float azimuth = radToDegree(atan2(start.x - destination.x, start.z - destination.z));
    std::vector<Vector3D> slots = flightSlots(start, azimuth, flight.size(), false);
    const float lineup_speed = 350.0f;
    this->releaseAutopilotLineUp();
    this->autopilot_lineup_azimuth = azimuth;
    Vector3D player_slot = slots[0];
    for (size_t i = 0; i < flight.size(); i++) {
        if (flight[i] == player_actor) {
            player_slot = slots[i];
        }
    }
    for (size_t i = 0; i < flight.size(); i++) {
        if (flight[i] != player_actor && flight[i]->plane != nullptr) {
            this->autopilot_lineup.push_back({flight[i], slots[i] - player_slot});
            flight[i]->autopilot_held = true;
        }
    }
    for (size_t i = 0; i < flight.size(); i++) {
        SCMissionActors *team = flight[i];
        SCPlane *plane = team == player_actor ? this->player_plane : team->plane;
        if (plane == nullptr) {
            continue;
        }
        if (team != player_actor && team->pilot != nullptr) {
            team->pilot->disengageAutopilot();
            team->pilot->CmdKinematic(false, plane->worldVelocity(), plane->forward, team->pilot->NosePitch());
            MessageBus::getInstance().processEvents();
        }
        plane->x = slots[i].x;
        plane->y = slots[i].y;
        plane->z = slots[i].z;
        plane->yaw = azimuth * 10.0f;
        plane->pitch = 0;
        plane->roll = 0;
        plane->ptw.Identity();
        plane->ptw.translateM(plane->x, plane->y, plane->z);
        plane->ptw.rotateM(degreeToRad(azimuth), 0, 1, 0);
        plane->Simulate();
        plane->alignVelocityToNose();
        plane->velocity = plane->forward * lineup_speed;
    }
    printf("AUTOPILOT line-up: %zu aircraft around (%.0f, %.0f, %.0f), heading %.0f\n", flight.size(), start.x,
           start.y, start.z, azimuth);
}

// During the fly-by the original's flight keeps its line-up: STERN is still 101 m abeam and 52 m ahead 54 frames
// after A, and only the jump's own line-up (200 / 100 m) moves him. Here the formation AI would steer him back to his
// PROG slot at once (across the player's path), so each fly-by frame puts the wingmen back at their line-up offset from
// the player, with the line-up heading and the player's speed.
void SCStrike::releaseAutopilotLineUp() {
    for (auto &held : this->autopilot_lineup) {
        held.first->autopilot_held = false;
    }
    this->autopilot_lineup.clear();
}

void SCStrike::holdAutopilotLineUp() {
    if (this->player_plane == nullptr) {
        return;
    }
    Vector3D player = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
    float speed = this->player_plane->velocity.Length();
    for (auto &held : this->autopilot_lineup) {
        SCMissionActors *team = held.first;
        if (team->plane == nullptr || team->is_destroyed || team->plane->crached || team->plane->ejected) {
            continue;
        }
        SCPlane *plane = team->plane;
        plane->x = player.x + held.second.x;
        plane->y = player.y + held.second.y;
        plane->z = player.z + held.second.z;
        plane->yaw = this->autopilot_lineup_azimuth * 10.0f;
        plane->pitch = 0;
        plane->roll = 0;
        plane->ptw.Identity();
        plane->ptw.translateM(plane->x, plane->y, plane->z);
        plane->ptw.rotateM(degreeToRad(this->autopilot_lineup_azimuth), 0, 1, 0);
        plane->Simulate();
        plane->alignVelocityToNose();
        plane->velocity = plane->forward * speed;
    }
}

void SCStrike::autopilotCompute() {
    // The jump moves the flight's first member (list[0]): the start point and the heading are that aircraft's, and it
    // lands on the jump's end point; sub_79DA0 then puts every other member, the player included, in the slots around
    // it. In MISN-1A the list starts with STERN: in the original's RAM he lands exactly on the RENDEZVOUS nav point
    // and the player 200 m to his right and 100 m behind. Before, the player always took the end point and the
    // wingmen were slotted around the player, which put Stern on the player's right instead of his left.
    std::vector<SCMissionActors *> flight = this->autopilotFlight();
    SCMissionActors *player_actor = this->current_mission->player;
    SCPlane *jump_leader = flight.front() == player_actor ? this->player_plane : flight.front()->plane;
    Vector3D jump_start = {jump_leader->x, jump_leader->y, jump_leader->z};
    Vector3D player_start = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
    // sub_49242 gives the aircraft 350 m/s along the nose (sub_7A054 passes 0x15E00) and charges the fuel of
    // distance / 350 s
    const float jump_speed = 350.0f;
    // sub_7A054 also drops time compression back to 1x (word_7046E = 1, dword_70468 = 0x100)
    this->time_compression = 1;
    Vector3D destination3 = this->current_mission->waypoints[this->nav_point_id]->spot->position;
    Vector2D destination = {destination3.x, destination3.z};
    this->autopilot_target_azimuth = atan2(jump_start.x - destination.x, jump_start.z - destination.y);
    this->autopilot_target_azimuth = radToDegree(this->autopilot_target_azimuth);
    this->player_plane->yaw = 0.0f;
    this->player_plane->pitch = 0.0f;
    this->player_plane->roll = 0.0f;
    // sub_7A054: the jump starts from the aircraft, raised to at least 2000 m above the ground under it (0x7D000)
    Vector3D pos = jump_start;
    {
        float start_ground = this->current_mission->aiGroundHeight(pos);
        if (pos.y - start_ground < 2000.0f) {
            pos.y = start_ground + 2000.0f;
        }
        printf("AUTOPILOT start (%.0f, %.0f, %.0f) ground %.0f nav (%.0f, %.0f, %.0f)\n", pos.x, pos.y, pos.z,
               start_ground, destination3.x, destination3.y, destination3.z);
    }
    // Then it walks toward the nav point in 500 m steps (var_8, 0x1F400), looking up at each step the first enabled
    // scene whose area holds the point (sub_53236), and stops:
    //  - in the nav point's own scene (var_E): at once on the nav point when the scene has no cast (+14h == 0),
    //    else when within 500 m of it (var_4), or when the scene still has live enemies (sub_6CF49 > 0), which also
    //    leaves the nav point current (var_4B = 0);
    //  - in any other scene but the one it started in (var_48): when that scene has live enemies.
    // With no scene around the nav point (var_E == 0) there is no jump. Before, the jump stopped on the edge of the
    // first active area on the way, even the nav point's own: in MISN-1A 24 km short of the RENDEZVOUS nav point,
    // which the original reaches.
    SCMission *m = this->current_mission;
    // sub_AA4BD: the scene's cast members on side 0xFF (the enemy) that are not destroyed. A scene's cast entry is
    // the part's position in the PART chunk (sub_52D45, base + n x 55h, as the scene's activation sub_530FF and
    // SCMissionScene::spawnCast), not the part's cast index (+1Bh, the actor id). They differ in MISN-5C, where the
    // NAV 1 scene's 14 and 15 are a truck and a ZSU-23 on side 0 (ids 9 and 8) and the actors #14 / #15 two enemy
    // 40 mm guns at the fort: the jump stopped 19 km short of NAV 1 and never moved again.
    auto scene_actors = [m](SCMissionScene *scene) {
        std::vector<SCMissionActors *> found;
        const std::vector<MISN_PART *> &parts = m->mission->mission_data.parts;
        for (uint16_t position : scene->scene->cast) {
            if (position >= parts.size()) {
                continue;
            }
            for (auto actor : m->actors) {
                if (actor->actor_id == parts[position]->id && actor != m->player) {
                    found.push_back(actor);
                    break;
                }
            }
        }
        return found;
    };
    auto live_enemies = [scene_actors](SCMissionScene *scene) {
        int count = 0;
        for (auto actor : scene_actors(scene)) {
            if (actor->team_id == 255 && !actor->is_destroyed) {
                count++;
            }
        }
        return count;
    };
    SCMissionScene *destination_scene = m->findSceneAt(destination3);
    SCMissionScene *start_scene = m->current_scene;
    SCMissionScene *scene = start_scene;
    bool reached = false;
    if (destination_scene != nullptr) {
        float step = 500.0f;
        for (int guard = 0; guard < 100000; guard++) {
            Vector3D delta = destination3 - pos;
            bool stop = false;
            if (scene != nullptr) {
                if (scene == destination_scene) {
                    reached = true;
                    if (scene->scene->cast.empty()) {
                        pos = destination3;
                        break;
                    }
                    // var_8 = min(var_8, distance), and within 500 m (var_4) the jump ends; both with sub_5828E
                    float distance = originalDistance(delta);
                    step = (std::min)(step, distance);
                    if (distance < 500.0f) {
                        stop = true;
                    }
                    if (live_enemies(scene) > 0) {
                        reached = false;
                        stop = true;
                    }
                } else if (scene != start_scene && live_enemies(scene) > 0) {
                    stop = true;
                }
            }
            if (stop) {
                if (scene != nullptr) {
                    printf("AUTOPILOT stops in a scene of %d cast (%s), live enemies:", (int) scene->scene->cast.size(),
                           scene == destination_scene ? "the nav point's" : "on the way");
                    for (auto actor : scene_actors(scene)) {
                        if (actor->team_id == 255 && !actor->is_destroyed) {
                            printf(" %s#%d%s", actor->actor_name.c_str(), actor->actor_id,
                                   actor->is_active ? "" : "(inactive)");
                        }
                    }
                    printf("\n");
                }
                break;
            }
            if (delta.Length() < 1e-3f) {
                break;
            }
            pos = pos + originalJumpStep(pos, destination3, step);
            scene = m->findSceneAt(pos);
        }
    }
    // the scene stopped in may give its own arrival point and heading (+18h, +19h, +1Bh)
    float exit_heading = -1.0f;
    if (destination_scene != nullptr && scene != nullptr && scene->scene->has_arrival_point) {
        pos = scene->scene->arrival_position;
        exit_heading = (float) scene->scene->arrival_heading;
    }
    printf("AUTOPILOT jump to (%.0f, %.0f, %.0f) reached %d heading %.0f\n", pos.x, pos.y, pos.z, reached ? 1 : 0,
           exit_heading);
    this->autopilot_reached = reached;
    if (exit_heading >= 0.0f) {
        // The scene's heading turns the north vector (0, 100h, 0) by -heading with sub_556D4 (x' = x cos + y sin,
        // y' = y cos - x sin; sub_580A7 cos, sub_58063 sin, quarter degrees): 0 north, 90 west, 180 south,
        // counter-clockwise. The remake nose is (-sin, -cos) of the azimuth in x/z (z south), so the azimuth is the
        // heading itself. Seen live: MISN-8C (90) leaves its NAV scene flying west and TO MISN-A2 (180) south.
        // Before, 180 - heading turned 0 and 180 around (A2 flew north) and made 1C's 135 a 45.
        this->autopilot_target_azimuth = exit_heading;
        this->player_plane->frame_nose_scale = 1.0f;
    } else {
        // sub_49242 turns the aircraft to the jump direction: z cleared, then normalized with the approximate length
        // (sub_5593A), which leaves the nose row short by that length's error; the span row is built normalized.
        // Seen live in MISN-3B: (68, 232, 0)/256 = 0.944, where this gives (67, 232). Kept until the stick moves.
        int64_t v[3] = {(int64_t) lroundf((destination3.x - jump_start.x) * 256.0f),
                        (int64_t) lroundf(-(destination3.z - jump_start.z) * 256.0f), 0};
        originalNormalize(v);
        float scale = sqrtf((float) (v[0] * v[0] + v[1] * v[1])) / 256.0f;
        this->player_plane->frame_nose_scale = scale > 0.0f ? scale : 1.0f;
        printf("AUTOPILOT frame nose (%lld, %lld)/256, length %.4f\n", (long long) v[0], (long long) v[1], scale);
    }
    // sub_79DA0 after the jump (GOG a64b:091d, last argument 1, which doubles both offsets): A = right * 200 m,
    // B = forward * -100 m, from the leader's matrix once sub_3E469 has turned it to the exit heading. The heading
    // is the one the fly-by gives every aircraft at its end (yaw = autopilot_target_azimuth), whose nose points along
    // (-sin, -cos) in x/z (x east, z south).
    std::vector<Vector3D> flight_slots = flightSlots(pos, this->autopilot_target_azimuth, flight.size(), true);
    Vector3D player_end = pos;
    for (size_t i = 0; i < flight.size(); i++) {
        if (flight[i] == player_actor) {
            player_end = flight_slots[i];
        }
    }
    this->player_plane->x = player_end.x;
    this->player_plane->y = player_end.y;
    this->player_plane->z = player_end.z;
    // IDA sub_49242: the jump costs the fuel of its flight time (distance / speed) at the current burn rate
    {
        Vector3D jump_end = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
        float distance = (jump_end - player_start).Length();
        if (jump_speed > 1.0f) {
            this->player_plane->burnFuelFor(distance / jump_speed);
        }
        // same routine: the speed brake is retracted, and the flaps too unless FLAPS is damaged (stuck)
        if (this->player_plane->GetSpoilers() != 0) {
            this->player_plane->SetSpoilers();
        }
        if (this->player_plane->GetFlaps() != 0 && !this->player_plane->systemDamaged("FLAPS")) {
            this->player_plane->SetFlaps();
        }
        // sub_12DB3 also sets the pilot's throttle to notch 4 (es:[bx+1Eh] = 4) and centres the stick: the jump
        // ends at 40 % power. Checked in the original's RAM (MISN-1A): full throttle before the autopilot, 4 after.
        // Before, the jet kept full afterburner and left the jump at three times the original's acceleration.
        this->player_plane->SetThrottle(40);
        this->player_plane->control_stick_x = 0;
        this->player_plane->control_stick_y = 0;
        // sub_7A054+0x3C6 -> sub_3E469 runs sub_49242, then sub_12DB3, which raises the landing gear (and [+75h],
        // 0FBh) without testing LANDGEAR damage
        if (this->player_plane->GetWheel() != 0) {
            this->player_plane->SetWheel();
        }
        // the jump stands for minutes of flight: the gear is already stowed when the AUTO_PILOT fly-by shows the jet.
        // Before, the flag went up but the model's gear animation (frozen while the fly-by pauses the simulation)
        // still drew the wheels down, so the gear looked as if it had stayed out.
        if (this->player_plane->GetWheel() == 0) {
            this->player_plane->StowGear();
        }
    }

    
    
    this->player_plane->ptw.Identity();
    this->player_plane->ptw.translateM(this->player_plane->x, this->player_plane->y, this->player_plane->z);
    this->player_plane->ptw.rotateM(0, 0, 1, 0);
    this->player_plane->ptw.rotateM(0, 1, 0, 0);
    this->player_plane->ptw.rotateM(0, 0, 0, 1);
    this->player_plane->Simulate();
    this->player_plane->alignVelocityToNose();
    // the second sub_3E469 call, at the end of the jump, sets the aircraft off at 200 m/s (0xC800)
    const float exit_speed = 200.0f;
    this->player_plane->velocity = this->player_plane->forward * exit_speed;
    // The whole flight moves before any queued event runs: processEvents below also delivers the frame's AI refresh,
    // and a wingman still at his old place was then 33 km from his slot, so his formation step dropped out and, on
    // the next tick, refilled its leader-nose history with his own nose. GOG's jump moves the flight at once and the
    // history carries on (MISN-3C, live after the second jump: its mean stays the leader's short pre-jump nose, so
    // the wingman sags back and in for the first seconds; GAPS item 17).
    for (size_t member = 0; member < flight.size(); member++) {
        SCMissionActors *team = flight[member];
        if (team != player_actor) {
            team->plane->x = flight_slots[member].x;
            team->plane->y = flight_slots[member].y;
            team->plane->z = flight_slots[member].z;
            team->plane->position = flight_slots[member];
        }
    }
    // the rest of the flight goes to the slots computed above (sub_3E469 at 200 m/s for each)
    for (size_t member = 0; member < flight.size(); member++) {
        SCMissionActors *team = flight[member];
        Vector3D prev = flight_slots[member];
        {
            if (team != player_actor) {
                // ailier en mode cinematique (formation, pilote automatique) : simulateKinematic ecraserait l'attitude
                if (team->pilot != nullptr) {
                    team->pilot->disengageAutopilot();
                    team->pilot->CmdKinematic(false, team->plane->worldVelocity(), team->plane->forward, team->pilot->NosePitch());
                    MessageBus::getInstance().processEvents();
                }
                team->taken_off = true;
                team->plane->x = prev.x;
                team->plane->z = prev.z;
                team->plane->y = prev.y;
                team->plane->yaw=0;
                team->plane->pitch=0;
                team->plane->roll=0;
                team->plane->ptw.Identity();
                team->plane->ptw.translateM(team->plane->x, team->plane->y, team->plane->z);
                team->plane->ptw.rotateM(0, 0, 1, 0);
                team->plane->ptw.rotateM(0, 1, 0, 0);
                team->plane->ptw.rotateM(0, 0, 0, 1);
                team->plane->Simulate();
                team->plane->alignVelocityToNose();
                team->plane->velocity = team->plane->forward * exit_speed;
            }
        }
    }
    for (size_t member = 0; member < flight.size(); member++) {
        SCMissionActors *team = flight[member];
        printf("AUTOPILOT jump slot %zu: %s#%d%s at (%.0f, %.0f, %.0f) leader end (%.0f, %.0f, %.0f)\n", member,
               team->actor_name.c_str(), team->actor_id, team == player_actor ? " (player)" : "", flight_slots[member].x,
               flight_slots[member].y, flight_slots[member].z, pos.x, pos.y, pos.z);
    }
    // No camera sequence after the jump (the original's 4 s view from behind the jet is gone, the fly-by is enough):
    // the flight takes its heading and the player is back in the cockpit view at once
    this->settleAfterAutopilotJump();
    // the jump (sub_7A054) also clears byte_7046C, ending a Time Burst
    this->endTimeBurst();
}

/**
void SCStrike::settleAfterAutopilotJump() {
    this->player_plane->ptw.Identity();
    this->player_plane->ptw.translateM(this->player_plane->x, this->player_plane->y, this->player_plane->z);
    this->player_plane->ptw.rotateM(degreeToRad(this->autopilot_target_azimuth), 0, 1, 0);
    this->player_plane->yaw = this->autopilot_target_azimuth * 10.0f;
    this->player_plane->Simulate();
    this->player_plane->alignVelocityToNose();
    this->camera_mode = View::FRONT;
    for (auto team: this->current_mission->friendlies) {
        if (team->is_active) {
            if (team->plane != nullptr && team->plane != this->player_plane) {
                team->plane->yaw = this->autopilot_target_azimuth * 10.0f;
                team->plane->Simulate();
                team->plane->alignVelocityToNose();
            }
        }
    }
}

 * @brief Handle keyboard events
 *
 * This function peeks at the SDL event queue to check for keyboard events.
 * If a key is pressed, it updates the game state based on the key pressed.
 * The supported keys are escape, space, and return.
 *
 * @return None
 */
// Appui sur la détente : tir de l'arme choisie.
// The trigger fires the selected store with or without a target (gun, bombs and rockets need none; a
// missile with no lock flies unguided). Before, nothing was fired while no target was selected.
// ---------------------------------------------------------------------------------------------------------------
// CCRP. In the original the HUD delivery mode (player +95h, sub_16988) is the selected store's +4Dh, its WDAT
// weapon category: 4 CCIP, 5 CCRP; W flips it on Mk20 / Mk82 racks (sub_40A33). Here it is the cockpit's weapon
// mode (WM_HUD_CCIP / WM_HUD_CCRP) on a bomb station (launch class 9).
// ---------------------------------------------------------------------------------------------------------------

SCWeaponLoadoutHardPoint *SCStrike::ccrpStation() {
    if (this->player_plane == nullptr || this->cockpit == nullptr ||
        this->cockpit->weapon_mode != Hud_weapon_mode::WM_HUD_CCRP) {
        return nullptr;
    }
    int sel = this->player_plane->selected_weapon;
    if (sel < 0 || sel >= (int) this->player_plane->weaps_load.size()) {
        return nullptr;
    }
    SCWeaponLoadoutHardPoint *st = this->player_plane->weaps_load[sel];
    if (st == nullptr || st->objct == nullptr || st->objct->wdat == nullptr || st->objct->wdat->launch_class != 9) {
        return nullptr;
    }
    return st;
}

// |roll| > 90 degrees (125445-125481, 127441-127477): no bomb release while inverted
bool SCStrike::playerInverted() {
    float r = fmodf(this->player_plane->twist / 10.0f, 360.0f);
    if (r > 180.0f) {
        r -= 360.0f;
    } else if (r < -180.0f) {
        r += 360.0f;
    }
    return fabsf(r) > 90.0f;
}

// Bomb PredictImpact (Bomb vtable 2460h slot +18h, loc_41311). Modes 4 / 5 (HUD aim point, designation): the
// ground 3000 ahead along the horizontal velocity (2500 for the Durandal). Mode 2 (release test): time of fall
// t = (vy + sqrt(vy^2 + 2 g h)) / g, g = 9.797 (dword_6FFD7), h the height above target_y, less 1.0 s for a store
// in CCRP mode; the impact is the position plus the horizontal velocity times t (no drag). The world here is
// y-up (z-up in the original).
Vector3D SCStrike::ccrpPredict(RSEntity *store, int mode, float target_y) {
    Vector3D pos{this->player_plane->x, this->player_plane->y, this->player_plane->z};
    Vector3D vel = this->player_plane->worldVelocity();
    Vector3D p = pos;
    if (mode >= 4) {
        float hx = vel.x;
        float hz = vel.z;
        float hl = sqrtf(hx * hx + hz * hz);
        if (hl < 0.01f) {
            hx = this->player_plane->forward.x;
            hz = this->player_plane->forward.z;
            hl = sqrtf(hx * hx + hz * hz);
        }
        if (hl > 0.0f) {
            float range = (store != nullptr && store->wdat != nullptr && store->wdat->weapon_id == ID_DURANDAL)
                              ? 2500.0f : 3000.0f;
            p.x += hx / hl * range;
            p.z += hz / hl * range;
        }
    } else {
        const float G = 9.797f;
        float h = pos.y - target_y;
        float disc = vel.y * vel.y + 2.0f * G * h;
        float t = (vel.y + sqrtf((std::max)(0.0f, disc))) / G;
        if (this->cockpit->weapon_mode == Hud_weapon_mode::WM_HUD_CCRP) {
            t -= 1.0f;
        }
        p.x += vel.x * t;
        p.z += vel.z * t;
    }
    p.y = this->current_mission->area->getY(p.x, p.z);
    return p;
}

// Trigger on a CCRP store (sub_3E744 bomb case, 126624-126936). With a point designated, not inverted and the bomb
// timer (+28h) run out, the trigger drops the pair at once and ends the designation (the normal fire path does the
// drop). Otherwise it designates the ground 3000 ahead, resets the miss and sets the bomb timer to 1.0 s, so a held
// trigger keeps moving the point with the jet and letting go fixes it. Returns true when the trigger was used up.
bool SCStrike::ccrpTrigger() {
    SCWeaponLoadoutHardPoint *st = this->ccrpStation();
    if (st == nullptr) {
        return false;
    }
    int slot = this->player_plane->weaponTimerSlot(st->objct);
    float cd = slot >= 0 ? this->player_plane->weapon_timers[slot] : 0.0f;
    if (this->cockpit->ccrp_designated && !this->playerInverted() && cd <= 0.0f) {
        this->cockpit->ccrp_designated = false;
        return false;
    }
    this->cockpit->ccrp_point = this->ccrpPredict(st->objct, 5, 0.0f);
    this->cockpit->ccrp_designated = true;
    this->cockpit->ccrp_miss = 0.0f;
    if (slot >= 0) {
        this->player_plane->weapon_timers[slot] = 1.0f;
    }
    return true;
}

// Every tick (sub_3F8C0 127557-127764, sub_9E027): with a point designated, the horizontal miss between the
// predicted impact and the point must keep shrinking, else the point was overflown and the designation is dropped;
// once it is under the store's WDAT effective range (Durandal: the hundreds are a lead distance, the rest the
// tolerance, measured from the point below the jet) and the jet is not inverted, a pair is released at once,
// without the trigger and without the bomb timer. The HUD symbol shows the designated point, else the aim point.
void SCStrike::ccrpUpdate() {
    if (this->cockpit == nullptr || this->player_plane == nullptr || this->current_mission == nullptr ||
        this->current_mission->area == nullptr) {
        return;
    }
    SCWeaponLoadoutHardPoint *st = this->ccrpStation();
    this->cockpit->ccrp_visible = st != nullptr;
    if (st != nullptr) {
        this->cockpit->ccrp_symbol_point =
            this->cockpit->ccrp_designated ? this->cockpit->ccrp_point : this->ccrpPredict(st->objct, 4, 0.0f);
    }
    if (!this->cockpit->ccrp_designated || st == nullptr || st->nb_weap <= 0 || this->player_plane->crached ||
        this->player_plane->ejected) {
        return;
    }
    Vector3D pos{this->player_plane->x, this->player_plane->y, this->player_plane->z};
    if (pos.x == this->ccrp_last_check_pos.x && pos.y == this->ccrp_last_check_pos.y &&
        pos.z == this->ccrp_last_check_pos.z) {
        return; // no simulation step since the last check (pause)
    }
    this->ccrp_last_check_pos = pos;
    Vector3D tgt = this->cockpit->ccrp_point;
    float tol = (float) st->objct->wdat->effective_range;
    float off = 0.0f;
    Vector3D imp;
    if (st->objct->wdat->weapon_id == ID_DURANDAL) {
        imp = pos;
        off = floorf(tol / 100.0f) * 100.0f;
        tol -= off;
    } else {
        imp = this->ccrpPredict(st->objct, 2, tgt.y);
    }
    float dx = imp.x - tgt.x;
    float dz = imp.z - tgt.z;
    float miss = fabsf(sqrtf(dx * dx + dz * dz) - off);
    float prev = this->cockpit->ccrp_miss == 0.0f ? miss + 10.0f : this->cockpit->ccrp_miss;
    if (!(miss < prev)) {
        printf("CCRP: point overflown (miss %.0f), designation dropped\n", miss);
        this->cockpit->ccrp_designated = false;
        return;
    }
    this->cockpit->ccrp_miss = miss;
    if (miss < tol && !this->playerInverted()) {
        printf("CCRP: release, miss %.1f < %.0f\n", miss, tol);
        this->cockpit->ccrp_designated = false;
        int slot = this->player_plane->weaponTimerSlot(st->objct);
        if (slot >= 0) {
            this->player_plane->weapon_timers[slot] = 0.0f;
        }
        size_t launched_before = this->player_plane->weaps_object.size();
        this->player_plane->Shoot(this->player_plane->selected_weapon, nullptr, this->current_mission);
        if (this->player_plane->weaps_object.size() > launched_before) {
            this->onPlayerWeaponLaunched(this->player_plane->weaps_object.back(), this->target);
        }
    }
}

void SCStrike::firePrimary() {
    // sub_13100: the trigger raises byte_6E4C7 for the frame
    this->current_mission->player_fired = true;
    if (this->player_plane->no_store) {
        return;
    }
    if (this->ccrpTrigger()) {
        return;
    }
    // WeaponSystem_FrameUpdate_3F8C0 : le missile ne recoit la cible que si le point d'emport est accroche (+0x0B)
    SCMissionActors *weapon_target = target;
    if (weapon_target != nullptr && weapon_target->is_destroyed) {
        weapon_target = nullptr;
    }
    SCWeaponLoadoutHardPoint *station = this->player_plane->weaps_load[this->player_plane->selected_weapon];
    if (station != nullptr && weapon_target != nullptr && station->objct->wdat->weapon_aspec != 0 &&
        !this->player_plane->seekerLocks(station->objct, weapon_target)) {
        weapon_target = nullptr;
    }
    size_t launched_before = this->player_plane->weaps_object.size();
    this->player_plane->Shoot(this->player_plane->selected_weapon, weapon_target, this->current_mission);
    this->cockpit->is_shooting = true;
    if (this->player_plane->weaps_object.size() > launched_before) {
        this->onPlayerWeaponLaunched(this->player_plane->weaps_object.back(),
                                     weapon_target != nullptr ? weapon_target : this->target);
    }
}

/**
 * WEAPON CAMERA (byte_72367, toggled in flight by F10 in the original): a store the player launches (not the gun)
 * takes the view, which follows it (MISSILE_CAM) until it is gone. VICTIM VIEW (byte_72368, F9): if what it was
 * aimed at is then destroyed, the view looks at the victim for a few seconds. AUTO SWITCHING (byte_7236A): the view
 * then goes back by itself to the one in use before the launch; without it the last view stays.
 */
void SCStrike::onPlayerWeaponLaunched(SCSimulatedObject *weapon, SCMissionActors *aimed_at) {
    if (weapon == nullptr || weapon->obj == nullptr || weapon->obj->entity_type == EntityType::tracer) {
        return;
    }
    if (!SCGameOptions::get(SCGameOptions::WEAPON_CAMERA)) {
        return;
    }
    if (!this->weapon_cam_active) {
        this->view_before_weapon_cam = (View) this->camera_mode;
    }
    this->weapon_cam_active = true;
    this->weapon_cam_object = weapon;
    this->weapon_cam_target = aimed_at;
    this->victim_actor = nullptr;
    this->victim_timer = 0.0f;
    this->camera_mode = View::MISSILE_CAM;
    // sub_2330B: "Weapon Camera" for 2.0 s once the store's camera has taken the view (sub_23CCC)
    this->current_mission->showCockpitText("Weapon Camera", 2.0f);
}

void SCStrike::updateWeaponCamera(float dt) {
    if (!this->weapon_cam_active) {
        return;
    }
    auto &weapons = this->player_plane->weaps_object;
    bool weapon_flying = this->weapon_cam_object != nullptr &&
                         std::find(weapons.begin(), weapons.end(), this->weapon_cam_object) != weapons.end() &&
                         this->weapon_cam_object->alive;
    // the player took another view, or the flight is over: the sequence ends here
    bool own_view = this->camera_mode == View::MISSILE_CAM || this->camera_mode == View::OBJECT;
    if (!own_view || this->player_plane->crached || this->player_plane->ejected) {
        this->weapon_cam_active = false;
        this->weapon_cam_object = nullptr;
        this->victim_actor = nullptr;
        return;
    }
    if (weapon_flying) {
        return;
    }
    this->weapon_cam_object = nullptr;
    if (this->victim_actor == nullptr && this->victim_timer <= 0.0f) {
        SCMissionActors *hit = this->weapon_cam_target;
        if (SCGameOptions::get(SCGameOptions::VICTIM_VIEW) && hit != nullptr && hit->object != nullptr &&
            (hit->is_destroyed || !hit->object->alive)) {
            for (size_t i = 0; i < this->current_mission->actors.size(); i++) {
                if (this->current_mission->actors[i] == hit) {
                    this->victim_actor = hit;
                    this->victim_timer = 3.0f;
                    this->current_object_to_view = (uint8_t) i;
                    this->camera_mode = View::OBJECT;
                    // sub_23241: "Victim Camera" for 2.0 s once the victim's camera has taken the view
                    this->current_mission->showCockpitText("Victim Camera", 2.0f);
                    break;
                }
            }
        }
        if (this->victim_actor == nullptr) {
            this->victim_timer = -1.0f;
        }
    }
    if (this->victim_actor != nullptr) {
        this->victim_timer -= dt;
        if (this->victim_timer > 0.0f) {
            return;
        }
    }
    // sequence over
    this->weapon_cam_active = false;
    this->victim_actor = nullptr;
    this->victim_timer = 0.0f;
    if (SCGameOptions::get(SCGameOptions::AUTO_SWITCHING)) {
        this->camera_mode = this->view_before_weapon_cam;
    }
}

// Touche des armes : arme suivante et mode du viseur.
void SCStrike::selectNextWeapon() {
    // sub_3F8C0+0x35B: W always steps the selection (the weapons MFD comes up with it)
    this->cockpit->show_weapons = true;
    this->mfd_timeout = 400;
    auto &load = this->player_plane->weaps_load;
    bool none = this->player_plane->no_store;
    SCWeaponLoadoutHardPoint *cur = none ? nullptr : load[this->player_plane->selected_weapon];
    int cur_id = (cur != nullptr && cur->objct != nullptr && cur->objct->wdat != nullptr) ? cur->objct->wdat->weapon_id
                                                                                         : -1;
    // sub_40A33 (129521-129534): on an Mk20 / Mk82 rack the first W switches its delivery mode 4 -> 5 (CCIP ->
    // CCRP) and stays on it; the next W sets 4 back and moves on to the next store
    if (cur_id == weapon_ids::ID_MK20 || cur_id == weapon_ids::ID_MK82) {
        if (this->cockpit->weapon_mode == Hud_weapon_mode::WM_HUD_CCIP) {
            this->cockpit->weapon_mode = Hud_weapon_mode::WM_HUD_CCRP;
            return;
        }
        if (this->cockpit->weapon_mode == Hud_weapon_mode::WM_HUD_CCRP) {
            this->cockpit->weapon_mode = Hud_weapon_mode::WM_HUD_CCIP;
        }
    }
    // sub_40A33 (800h, the gun): arriving on it gives STRF (+13h = 2); the next W stays on it in DGFT (+13h = 1,
    // +55h set); the one after moves on. The air mode (G, sub_40D3B) has the gun in DGFT only.
    if (cur_id == weapon_ids::ID_20MM && !this->air_weapons_mode &&
        this->cockpit->weapon_mode == Hud_weapon_mode::WM_HUD_STRAF) {
        this->cockpit->weapon_mode = Hud_weapon_mode::WM_HUD_LCOS;
        return;
    }
    // sub_9EDD4 builds the list from the plane's loadout entries (WEAP: count + store name), in file order, closed
    // by an empty entry; sub_40A33 / sub_40D3B step its index (+0), wrapping, and take the next entry whose store a
    // hardpoint still holds (sub_410AC: rounds > 0, searched from both ends of the hardpoint list); in the air mode
    // (+56h, G) ground stores are passed over too. The empty entry has no rounds: W never comes back to it.
    int nb_hardpoint = (int) this->player_plane->object->entity->hpts.size() / 2 + 1;
    auto hasRounds = [&](int i) {
        SCWeaponLoadoutHardPoint *s = load[i];
        if (s != nullptr && s->nb_weap > 0) {
            return true;
        }
        int mirror = (int) this->player_plane->object->entity->hpts.size() - i;
        return i > 0 && mirror > 0 && mirror < (int) load.size() && load[mirror] != nullptr &&
               load[mirror]->nb_weap > 0;
    };
    auto stationOf = [&](int weapon_id) {
        for (int i = 0; i < nb_hardpoint && i < (int) load.size(); i++) {
            if (load[i] != nullptr && load[i]->objct != nullptr && load[i]->objct->wdat != nullptr &&
                load[i]->objct->wdat->weapon_id == weapon_id && hasRounds(i)) {
                return i;
            }
        }
        return -1;
    };
    auto isAir = [](int id) {
        return id == weapon_ids::ID_20MM || id == weapon_ids::ID_AIM120 || id == weapon_ids::ID_AIM9J ||
               id == weapon_ids::ID_AIM9M;
    };
    std::vector<int> order;
    for (auto *w : this->player_plane->object->entity->weaps) {
        int id = (w != nullptr && w->objct != nullptr && w->objct->wdat != nullptr) ? w->objct->wdat->weapon_id : -1;
        if (id >= 0 && std::find(order.begin(), order.end(), id) == order.end()) {
            order.push_back(id);
        }
    }
    int count = (int) order.size() + 1; // + the empty entry
    int index = (int) order.size();
    if (!none) {
        auto it = std::find(order.begin(), order.end(), cur_id);
        index = it != order.end() ? (int) (it - order.begin()) : (int) order.size();
    }
    int start = index;
    int picked = -1;
    do {
        index = (index + 1) % count;
        if (index < (int) order.size() && (!this->air_weapons_mode || isAir(order[index]))) {
            picked = stationOf(order[index]);
        }
    } while (picked < 0 && index != start);
    if (picked < 0) {
        return;
    }
    this->player_plane->selected_weapon = picked;
    this->player_plane->no_store = false;
    switch (load[picked]->objct->wdat->weapon_id) {
    case weapon_ids::ID_20MM:
        this->cockpit->weapon_mode =
            this->air_weapons_mode ? Hud_weapon_mode::WM_HUD_LCOS : Hud_weapon_mode::WM_HUD_STRAF;
        break;
    case weapon_ids::ID_AIM120:
        this->cockpit->weapon_mode = Hud_weapon_mode::WM_HUD_LRM;
        break;
    case weapon_ids::ID_AIM9J:
    case weapon_ids::ID_AIM9M:
        this->cockpit->weapon_mode = Hud_weapon_mode::WM_HUD_SRM;
        break;
    case weapon_ids::ID_AGM65D:
    case weapon_ids::ID_GBU15:
        this->cockpit->weapon_mode = Hud_weapon_mode::WM_HUD_IRST;
        break;
    case weapon_ids::ID_MK20:
    case weapon_ids::ID_MK82:
    case weapon_ids::ID_DURANDAL:
        this->cockpit->weapon_mode = Hud_weapon_mode::WM_HUD_CCIP;
        break;
    case weapon_ids::ID_LAU3:
        this->cockpit->weapon_mode = Hud_weapon_mode::WM_HUD_STRAF;
        break;
    default:
        this->cockpit->weapon_mode = Hud_weapon_mode::WM_HUD_NONE;
        break;
    }
    this->syncTargetMode();
}

// Table des touches du simulateur de Strike Commander : action → fonction membre.
std::map<int, SCStrike::KeyCommand> SCStrike::buildKeyCommandTable() {
    std::map<int, KeyCommand> table;
    table[SimActionOfst::THROTTLE_UP] = { &SCStrike::keyThrottleUp, true };
    table[SimActionOfst::THROTTLE_DOWN] = { &SCStrike::keyThrottleDown, true };
    table[SimActionOfst::THROTTLE_10] = { &SCStrike::keyThrottle10 };
    table[SimActionOfst::THROTTLE_20] = { &SCStrike::keyThrottle20 };
    table[SimActionOfst::THROTTLE_30] = { &SCStrike::keyThrottle30 };
    table[SimActionOfst::THROTTLE_40] = { &SCStrike::keyThrottle40 };
    table[SimActionOfst::THROTTLE_50] = { &SCStrike::keyThrottle50 };
    table[SimActionOfst::THROTTLE_60] = { &SCStrike::keyThrottle60 };
    table[SimActionOfst::THROTTLE_70] = { &SCStrike::keyThrottle70 };
    table[SimActionOfst::THROTTLE_80] = { &SCStrike::keyThrottle80 };
    table[SimActionOfst::THROTTLE_90] = { &SCStrike::keyThrottle90 };
    table[SimActionOfst::THROTTLE_100] = { &SCStrike::keyThrottle100 };
    table[SimActionOfst::AUTOPILOT] = { &SCStrike::keyAutopilot };
    table[SimActionOfst::LOOK_LEFT] = { &SCStrike::keyLookLeft };
    table[SimActionOfst::LOOK_RIGHT] = { &SCStrike::keyLookRight };
    table[SimActionOfst::LOOK_BEHIND] = { &SCStrike::keyLookBehind };
    table[SimActionOfst::LOOK_FORWARD] = { &SCStrike::keyLookForward };
    table[SimActionOfst::PITCH_UP] = { &SCStrike::keyPitchUp, true };
    table[SimActionOfst::PITCH_DOWN] = { &SCStrike::keyPitchDown, true };
    table[SimActionOfst::ROLL_LEFT] = { &SCStrike::keyRollLeft, true };
    table[SimActionOfst::ROLL_RIGHT] = { &SCStrike::keyRollRight, true };
    table[SimActionOfst::FIRE_PRIMARY] = { &SCStrike::keyFirePrimary, true };
    table[SimActionOfst::FIRE_GUN] = { &SCStrike::keyFireGun, true };
    table[SimActionOfst::FIRE_MISSILE] = { &SCStrike::keyFireMissile };
    table[SimActionOfst::TARGET_CLOSEST] = { &SCStrike::keyTargetClosest };
    table[SimActionOfst::ENGINE_SOUND_TOGGLE] = { &SCStrike::keyEngineSoundToggle };
    table[SimActionOfst::TOGGLE_MOUSE] = { &SCStrike::keyToggleMouse };
    table[SimActionOfst::LANDING_GEAR] = { &SCStrike::keyLandingGear };
    table[SimActionOfst::TOGGLE_BRAKES] = { &SCStrike::keyToggleBrakes };
    table[SimActionOfst::TOGGLE_FLAPS] = { &SCStrike::keyToggleFlaps };
    table[SimActionOfst::TARGET_NEAREST] = { &SCStrike::keyTargetNearest };
    table[SimActionOfst::MDFS_RADAR] = { &SCStrike::keyMfdRadar };
    table[SimActionOfst::MDFS_DAMAGE] = { &SCStrike::keyMfdDamage };
    table[SimActionOfst::MDFS_WEAPONS] = { &SCStrike::keyMfdWeapons };
    table[SimActionOfst::SHOW_NAVMAP] = { &SCStrike::keyShowNavMap };
    table[SimActionOfst::CHAFF] = { &SCStrike::keyChaff };
    table[SimActionOfst::FLARE] = { &SCStrike::keyFlare };
    table[SimActionOfst::RADAR_ZOOM_IN] = { &SCStrike::keyRadarZoomIn };
    table[SimActionOfst::RADAR_ZOOM_OUT] = { &SCStrike::keyRadarZoomOut };
    table[SimActionOfst::COMM_RADIO] = { &SCStrike::keyCommRadio };
    table[SimActionOfst::COMM_RADIO_M1] = { &SCStrike::keyCommRadioM1 };
    table[SimActionOfst::COMM_RADIO_M2] = { &SCStrike::keyCommRadioM2 };
    table[SimActionOfst::COMM_RADIO_M3] = { &SCStrike::keyCommRadioM3 };
    table[SimActionOfst::COMM_RADIO_M4] = { &SCStrike::keyCommRadioM4 };
    table[SimActionOfst::COMM_RADIO_M5] = { &SCStrike::keyCommRadioM5 };
    table[SimActionOfst::VIEW_TARGET] = { &SCStrike::keyViewTarget };
    table[SimActionOfst::VIEW_BEHIND] = { &SCStrike::keyViewBehind };
    table[SimActionOfst::VIEW_COCKPIT] = { &SCStrike::keyViewCockpit };
    table[SimActionOfst::VIEW_WEAPONS] = { &SCStrike::keyViewWeapons };
    table[SimActionOfst::MDFS_TARGET_CAMERA] = { &SCStrike::keyMfdTargetCamera };
    table[SimActionOfst::PAUSE] = { &SCStrike::keyPause };
    table[SimActionOfst::TIME_COMPRESSION] = { &SCStrike::keyTimeCompression };
    table[SimActionOfst::EYES_ON_TARGET] = { &SCStrike::keyEyesOnTarget };
    table[SimActionOfst::END_MISSION] = { &SCStrike::keyEndMission, false, true };
    table[SimActionOfst::COMM_RADIO_M6] = { &SCStrike::keyCommRadioM6 };
    table[SimActionOfst::COMM_RADIO_M7] = { &SCStrike::keyCommRadioM7 };
    table[SimActionOfst::COMM_RADIO_M8] = { &SCStrike::keyCommRadioM8 };
    table[SimActionOfst::RADAR_MODE_TOGGLE] = { &SCStrike::keyRadarModeToggle };
    table[SimActionOfst::SPEC_KEY_1] = { &SCStrike::keySpecKey1 };
    table[SimActionOfst::SPEC_KEY_2] = { &SCStrike::keySpecKey2 };
    table[SimActionOfst::WEAPON_MODE_TOGGLE] = { &SCStrike::keyWeaponModeToggle };
    table[SimActionOfst::INFINIT_AMMO_TOGGLE] = { &SCStrike::keyInfiniteAmmoToggle };
    table[SimActionOfst::SINGLE_TARGET_MODE] = { &SCStrike::keySingleTargetMode };
    table[SimActionOfst::RUDDER_LEFT] = { &SCStrike::keyRudderLeft, true };
    table[SimActionOfst::RUDDER_RIGHT] = { &SCStrike::keyRudderRight, true };
    table[SimActionOfst::EJECT] = { &SCStrike::keyEject };
    table[SimActionOfst::AIRSPEED_MODE] = { &SCStrike::keyAirspeedMode };
    table[SimActionOfst::THROTTLE_0] = { &SCStrike::keyThrottle0 };
    table[SimActionOfst::VICTIM_VIEW_TOGGLE] = { &SCStrike::keyVictimViewToggle };
    table[SimActionOfst::WEAPON_CAMERA_TOGGLE] = { &SCStrike::keyWeaponCameraToggle };
    return table;
}

// Construite au premier appel, puis partagée par tous les SCStrike.
const std::map<int, SCStrike::KeyCommand> &SCStrike::keyCommandTable() {
    static const std::map<int, KeyCommand> table = SCStrike::buildKeyCommandTable();
    return table;
}

void SCStrike::checkKeyboard(void) {
    int msx = 0;
    int msy = 0;
    
    float dx = m_keyboard->getActionValue(CreateAction(InputAction::SIM_START, SimActionOfst::MOUSE_X));
    float dy = m_keyboard->getActionValue(CreateAction(InputAction::SIM_START, SimActionOfst::MOUSE_Y));

    msy = dy - (Screen->logical_height / 2);
    msx = dx - (Screen->logical_width / 2);
    //Mouse.setPosition({(int)dx, (int)dy});
    // Panneau CONFIGURATION ouvert : les commandes de vol sont ignorées.
    if (this->flight_options != nullptr && this->flight_options->is_open) {
        this->flight_options->checkKeys(m_keyboard);
        return;
    }
    // ALT+O (Input_AltKeyCommands_26F7E), liaison avec KEY_MOD_ALT.
    // Escape opens the same panel (a remake convenience; the original only has Alt+O)
    if (m_keyboard->isActionJustPressed(CreateAction(InputAction::SIM_START, SimActionOfst::FLIGHT_OPTIONS)) ||
        m_keyboard->isKeyJustPressed(SDL_SCANCODE_ESCAPE)) {
        this->openFlightOptions();
        return;
    }
    // Alt+X (sub_26F7E case 2Dh): sub_27F9E asks "exit to DOS?"; YES sets byte_6E345 and the game unwinds to DOS
    if (m_keyboard->isActionJustPressed(CreateAction(InputAction::SIM_START, SimActionOfst::EXIT_GAME))) {
        this->openFlightOptions(true);
        return;
    }
    if (this->camera_mode == View::AUTO_PILOT) {
        return;
    }
    if (!this->autopilot) {
        if (this->script_stick) {
            this->player_plane->control_stick_x = this->max_stick_x * this->script_stick_x / 100;
            this->player_plane->control_stick_y = -this->max_stick_y * this->script_stick_y / 100;
        } else if (this->mouse_control) {
            this->player_plane->control_stick_x = msx;
            this->player_plane->control_stick_y = msy;
        } else {
            this->player_plane->control_stick_x = 0;
            this->player_plane->control_stick_y = 0;
        }
    }
    if (this->camera_mode == View::REAL) {
        this->pilote_lookat.x = ((Screen->width / 360) * msx) / 6;
        this->pilote_lookat.y = ((Screen->height / 360) * msy) / 6;
    }
    // Après un écrasement ou une éjection, seules les touches when_disabled agissent.
    bool disabled = this->player_plane->crached || this->player_plane->ejected;
    if (!disabled) {
        this->cockpit->is_shooting = false;
    }
    this->rudder_pressed = false;
    for (const auto &entry : this->keyCommandTable()) {
        const KeyCommand &command = entry.second;
        if (disabled && !command.when_disabled) {
            continue;
        }
        InputAction action = CreateAction(InputAction::SIM_START, entry.first);
        bool active = command.held ? m_keyboard->isActionPressed(action) : m_keyboard->isActionJustPressed(action);
        if (active) {
            (this->*(command.handler))();
        }
    }
    if (disabled) {
        return;
    }
    if (!this->rudder_pressed) {
        this->player_plane->rudder = 0;
    } else {
        this->player_plane->rudder = (std::clamp)(this->player_plane->rudder, -10.0f, 10.0f);
    }
    float lx = m_keyboard->getActionValue(CreateAction(InputAction::SIM_START, SimActionOfst::CONTROLLER_STICK_LEFT_X)); 
    float ly = m_keyboard->getActionValue(CreateAction(InputAction::SIM_START, SimActionOfst::CONTROLLER_STICK_LEFT_Y)); 

    float rx = m_keyboard->getActionValue(CreateAction(InputAction::SIM_START, SimActionOfst::CONTROLLER_STICK_RIGHT_X));
    float ry = m_keyboard->getActionValue(CreateAction(InputAction::SIM_START, SimActionOfst::CONTROLLER_STICK_RIGHT_Y));

    if (fabs(lx) > 0.1f) {
        this->player_plane->control_stick_x = static_cast<int>(lx * (Screen->width/2.5f));
        this->mouse_control = false;
    }
    if (fabs(ly) > 0.1f) {
        this->player_plane->control_stick_y = static_cast<int>(-ly * (Screen->height/2.5f));
        this->mouse_control = false;
    }
    if (fabs(rx) > 0.1f) {
        this->pilote_lookat.x = static_cast<int>((rx * Screen->width) / 6);
        this->camera_mode = View::CONTROLLER_LOOK;
    }
    if (fabs(ry) > 0.1f) {
        this->pilote_lookat.y = static_cast<int>((ry * Screen->height) / 6);
        this->camera_mode = View::CONTROLLER_LOOK;
    }
    if (fabs(rx) < 0.1f && fabs(ry) < 0.1f && this->camera_mode == View::CONTROLLER_LOOK) {
        this->camera_mode = View::FRONT;
        this->pilote_lookat.x = 0;
        this->pilote_lookat.y = 0;
    }
    this->cockpit->mouse_control = this->mouse_control;
}

bool SCStrike::setMissionFlag(int n, int v) {
    if (this->current_mission == nullptr) {
        return false;
    }
    std::vector<int16_t> &flags = this->current_mission->mission->mission_data.flags;
    if (n < 0 || (size_t) n >= flags.size()) {
        return false;
    }
    flags[n] = (int16_t) v;
    return true;
}

bool SCStrike::endMissionWithCode(uint8_t code) {
    if (this->current_mission == nullptr || this->current_mission->exit_code != 0) {
        return false;
    }
    this->current_mission->setExitCode(code, "script de test");
    return true;
}

// a mission text for the ESC menu: one line, capitals (the menu font)
static std::string menuText(const std::string *s) {
    if (s == nullptr) {
        return "";
    }
    std::string out = *s;
    for (char &c : out) {
        if (c == '\n' || c == '\r') {
            c = ' ';
        }
        c = (char) toupper((unsigned char) c);
    }
    return out;
}

std::vector<SCStrike::MissionObjective> SCStrike::missionObjectives() const {
    std::vector<MissionObjective> list;
    SCMission *m = this->current_mission;
    if (m == nullptr) {
        return list;
    }
    for (size_t i = 0; i < m->waypoints.size(); i++) {
        SCMissionWaypoint *wp = m->waypoints[i];
        MissionObjective o;
        o.order = menuText(wp->objective);
        o.text = menuText(wp->message);
        o.state = i < this->nav_point_id ? 2 : (i == this->nav_point_id ? 1 : 0);
        if (m->mission_won) {
            o.state = 2;
        }
        list.push_back(o);
    }
    return list;
}

std::vector<std::string> SCStrike::missionProgress() const {
    std::vector<std::string> lines;
    SCMission *m = this->current_mission;
    if (m == nullptr || m->player == nullptr) {
        return lines;
    }
    size_t navs = m->waypoints.size();
    if (navs > 0) {
        if (this->nav_point_id < navs) {
            lines.push_back("NAV POINT " + std::to_string(this->nav_point_id + 1) + " OF " + std::to_string(navs));
        } else {
            lines.push_back("ALL NAV POINTS FLOWN");
        }
    }
    // hostiles (camp FFh) that can be destroyed and have been in play: those of areas not reached yet are not counted.
    // Ground objects get no total: a base area's buildings are all hostile, which says nothing of the goal. The
    // menu font has no slash, hence "OF".
    int air_total = 0, air_down = 0, ground_total = 0, ground_down = 0, friends_lost = 0;
    for (auto a : m->actors) {
        if (a == m->player || a->object == nullptr || a->object->entity == nullptr) {
            continue;
        }
        if (a->team_id == m->player->team_id) {
            if (a->plane != nullptr && a->is_destroyed) {
                friends_lost++;
            }
            continue;
        }
        if (a->team_id != 0xFF || a->object->entity->indestructible || !(a->is_active || a->is_destroyed)) {
            continue;
        }
        if (a->plane != nullptr) {
            air_total++;
            air_down += a->is_destroyed ? 1 : 0;
        } else {
            ground_total++;
            ground_down += a->is_destroyed ? 1 : 0;
        }
    }
    if (air_total > 0) {
        lines.push_back("ENEMY PLANES DOWN " + std::to_string(air_down) + " OF " + std::to_string(air_total));
    }
    if (ground_total > 0) {
        lines.push_back("GROUND TARGETS KILLED " + std::to_string(ground_down));
    }
    lines.push_back("FRIENDLY PLANES LOST " + std::to_string(friends_lost));
    if (m->mission_won) {
        lines.push_back("MISSION ACCOMPLISHED");
    }
    return lines;
}

bool SCStrike::canSkipLanding() const {
    SCMission *m = this->current_mission;
    return m != nullptr && m->player_autoland != nullptr && m->player != nullptr && m->player->plane != nullptr &&
           !m->player->plane->landed && m->player->object->alive;
}

// the player's automatic landing (LandingBehavior tick sub_75C18): Esc sets the aircraft down where it is and
// ends the flight landed (byte_706AF = 1), without the end-of-flight dialog
void SCStrike::skipLanding() {
    if (!this->canSkipLanding()) {
        return;
    }
    SCMission *m = this->current_mission;
    if (m->player_autoland->skipLanding(m->autoland_approach, m->autoland_touchdown)) {
        m->player->plane->landed = true;
        printf("MISSION: automatic landing skipped\n");
    }
}

void SCStrike::keyEndMission() {
    if (this->canSkipLanding()) {
        this->skipLanding();
        return;
    }
    if (!this->confirmEndMission()) {
        return;
    }
    // Exit codes of the original (STRIKE.EXE 0x57859..0x578C4): 3 = the player was killed (OPTTEST plays midgame 33
    // and the game ends), 2 = the player ejected and survived (no kill marks, conversation 253), 1 = normal end.
    if (this->current_mission->exit_code == 0) {
        uint8_t code = 1;
        if (this->player_plane->ejected) {
            code = 2;
        } else if (this->player_plane->crached) {
            code = 3;
        } else if (!this->player_plane->landed) {
            // end-of-flight dialog (raw 0x9db75): "EXIT GAME" while not landed ends with exit 1 and halves the score
            this->current_mission->kill_score *= 0.5f;
        }
        this->current_mission->setExitCode(code, "touche fin de mission");
    }
    Mixer.stopSound();
    Mixer.stopSound(5);
    Mixer.stopAllSoundFx();
}

// End-of-flight dialog (STRIKE.EXE raw 0x9db49..0x9db98, main loop 0x57925): ABORT ends the flight with exit 4,
// CONTINUE with exit 1 and, when the player has not landed ("EXIT GAME"), half the score; RESTART (exit 6) reloads
// the mission and flies it again from the start, with no report.
void SCStrike::endFlightFromDialog(int choice) {
    SCMission *m = this->current_mission;
    if (m == nullptr || m->exit_code != 0) {
        return;
    }
    if (choice == 6) {
        this->restart_pending = true;
        return;
    }
    if (choice == 1 && !this->player_plane->landed && !this->player_plane->ejected && !this->player_plane->crached) {
        m->kill_score *= 0.5f;
    }
    uint8_t code = (uint8_t) choice;
    if (this->player_plane->ejected) {
        code = 2;
    } else if (this->player_plane->crached) {
        code = 3;
    }
    m->setExitCode(code, "dialogue de fin de vol");
}

void SCStrike::keyRudderLeft() {
    this->player_plane->rudder -= 0.1f;
    this->rudder_pressed = true;
}

void SCStrike::keyRudderRight() {
    this->player_plane->rudder += 0.1f;
    this->rudder_pressed = true;
}

void SCStrike::keyThrottleUp() {
    if (this->player_plane->GetThrottle() == 0) {
        this->player_plane->SetThrottle(21);
    }
    if (this->player_plane->GetThrottle() < 100) {
        this->player_plane->SetThrottle(this->player_plane->GetThrottle() + 1);
    }
}

void SCStrike::keyThrottleDown() {
    if (this->player_plane->GetThrottle() > -30) {
        this->player_plane->SetThrottle(this->player_plane->GetThrottle() - 1);
    }
}

void SCStrike::keyFirePrimary() {
    this->firePrimary();
}

// Remake extras for stick buttons (the original has one trigger, firing the selected store): fire from a given
// station by selecting it for this one trigger pull and putting the selection back.
void SCStrike::fireFromStation(int station) {
    if (this->player_plane == nullptr || station < 0 || station >= (int) this->player_plane->weaps_load.size()) {
        return;
    }
    int selected = this->player_plane->selected_weapon;
    bool no_store = this->player_plane->no_store;
    this->player_plane->selected_weapon = station;
    this->player_plane->no_store = false;
    this->firePrimary();
    this->player_plane->selected_weapon = selected;
    this->player_plane->no_store = no_store;
}

// the gun, whatever store is selected
void SCStrike::keyFireGun() {
    if (this->player_plane == nullptr) {
        return;
    }
    auto &load = this->player_plane->weaps_load;
    for (int i = 0; i < (int) load.size(); i++) {
        if (load[i] != nullptr && load[i]->objct != nullptr && load[i]->objct->wdat != nullptr &&
            load[i]->objct->wdat->weapon_id == ID_20MM) {
            this->fireFromStation(i);
            return;
        }
    }
}

// remake extra: the nearest target in the search cone, whatever is targeted now (T steps to the next farther one).
// With no candidate the current target is kept, as with T.
void SCStrike::keyTargetClosest() {
    this->syncTargetMode();
    SCMissionActors *kept = this->target;
    int kept_index = this->current_target;
    this->target = nullptr;
    this->findTarget(1);
    if (this->target == nullptr && kept != nullptr && !kept->is_destroyed) {
        this->target = kept;
        this->current_target = kept_index;
        this->current_mission->player->target = kept;
        this->cockpit->target = kept->object;
    }
}

// an air-to-air missile: the selected one if a missile is selected, else the first station still holding one
void SCStrike::keyFireMissile() {
    if (this->player_plane == nullptr) {
        return;
    }
    auto &load = this->player_plane->weaps_load;
    auto isAirMissile = [&load](int i) {
        if (i < 0 || i >= (int) load.size() || load[i] == nullptr || load[i]->nb_weap <= 0 ||
            load[i]->objct == nullptr || load[i]->objct->wdat == nullptr) {
            return false;
        }
        int id = load[i]->objct->wdat->weapon_id;
        return id == ID_AIM9M || id == ID_AIM9J || id == ID_AIM120;
    };
    if (!this->player_plane->no_store && isAirMissile(this->player_plane->selected_weapon)) {
        this->firePrimary();
        return;
    }
    for (int i = 0; i < (int) load.size(); i++) {
        if (isAirMissile(i)) {
            this->fireFromStation(i);
            return;
        }
    }
}

// Alt+E (GOG 32B4:00F2): the engine sound byte DS:5120 flips (Alt alone, as Alt+M / Alt+S)
void SCStrike::keyEngineSoundToggle() {
    this->toggleAudioOption(SCGameOptions::ENGINE_SOUND);
}

// GOG 683C:0097 (every frame): with DS:5120 on, the digital engine sound of the aircraft in view (6865:0564, digital
// driver; the FM sequence 0Dh of 657C:02E9 only without one); off, it is stopped. Sounds 16h-1Eh, by the engine's
// throttle notch s (+31h: 0 off, 1-5 MIL, 6-10 afterburner) and the sound playing ([+8Eh]):
//   none: s > 0 after s == 0 -> 19h (s < 6) / 1Ah start; else 17h MIL / 18h AFB loop, nothing (16h) for s == 0
//   17h MIL: s == 0 -> 1Bh shut down, s >= 6 -> 1Ch (to AFB)     18h AFB: s == 0 -> 1Dh, s < 6 -> 1Eh (to MIL)
//   19h: s == 0 -> 1Bh, s >= 6 -> 1Ch     1Ah: s == 0 -> 1Dh, s < 6 -> 1Eh     1Ch: s == 0 -> 1Dh, s < 6 -> 1Eh
//   1Eh: s == 0 -> 1Bh, s >= 6 -> 1Ch     1Bh / 1Dh play out; 19h / 1Ah / 1Ch / 1Eh are cut after 2.5 s (frames x
//   DS:322F > 280h, 1/256 s); when one ends the loop of s takes over. A one-shot kept playing leaves the last
//   notch (3A5A) and object (3A5B) as they were; a new object in view goes straight to its loop. Without an
//   aircraft in view the sound stops. The remake follows the player's aircraft.
void SCStrike::updateEngineSound() {
    SCMission *m = this->current_mission;
    auto stop = [this]() {
        if (this->engine_sound >= 0) {
            Mixer.stopSound(5);
        }
        this->engine_sound = -1;
    };
    // SOUND FX does not gate it: 683C:0097 tests only DS:5120 (ENGINE) and 511F (digital driver), not 511D (SOUND FX,
    // the byte GOG's Alt+S flips, 32B4:018C); live, GAUNTLET's engine noise played on at -24 dBFS after Alt+S and
    // stopped only at Alt+E
    if (m == nullptr || this->player_plane == nullptr || m->sound.sounds.empty() ||
        !SCGameOptions::get(SCGameOptions::ENGINE_SOUND) || this->player_plane->ejected ||
        this->player_plane->crached) {
        stop();
        return;
    }
    if (this->engine_sound >= 0 && !Mixer.isSoundPlaying(5)) {
        this->engine_sound = -1;
    }
    int s = (std::clamp)(this->player_plane->GetThrottle() / 10, 0, 10);
    int cur = this->engine_sound;
    if (cur == 0x19 || cur == 0x1A || cur == 0x1C || cur == 0x1E) {
        if (this->engine_sound_time > 2.5f) {
            stop();
            cur = -1;
        }
        this->engine_sound_time += GameTimer::getInstance().getFrameDeltaTime();
    }
    int next = -1;
    if (this->player_plane == this->engine_last_plane) {
        switch (cur) {
        case -1:
        case 0x16:
            if (s > 0 && this->engine_last_stage == 0) {
                next = s < 6 ? 0x19 : 0x1A;
            } else if (s == 0) {
                next = 0x16;
            }
            break;
        case 0x17:
            next = s == 0 ? 0x1B : (s >= 6 ? 0x1C : 0x17);
            break;
        case 0x18:
            next = s == 0 ? 0x1D : (s < 6 ? 0x1E : 0x18);
            break;
        case 0x19:
            if (s > 0 && s < 6) {
                return;
            }
            next = s == 0 ? 0x1B : 0x1C;
            break;
        case 0x1A:
        case 0x1C:
            if (s >= 6) {
                return;
            }
            next = s == 0 ? 0x1D : 0x1E;
            break;
        case 0x1B:
        case 0x1D:
            return;
        case 0x1E:
            if (s > 0 && s < 6) {
                return;
            }
            next = s == 0 ? 0x1B : 0x1C;
            break;
        }
    }
    if (next == -1) {
        next = s == 0 ? 0x16 : (s < 6 ? 0x17 : 0x18);
    }
    if (cur != next) {
        stop();
        this->engine_sound_time = 0.0f;
    }
    this->engine_last_stage = s;
    this->engine_last_plane = this->player_plane;
    if (next == 0x16 || next == this->engine_sound) {
        return;
    }
    MemSound *sample = m->sound.effect((SoundEffectIds) next);
    if (sample == nullptr) {
        return;
    }
    printf("ENGINE: sound %02Xh, notch %d, was %d\n", next, s, cur);
    Mixer.playSoundVoc(sample->data, sample->size, 5, (next == 0x17 || next == 0x18) ? -1 : 0);
    this->engine_sound = next;
}

void SCStrike::keyToggleMouse() {
    // Alt+M: music on/off (sub_26F7E case 32h, byte_7236B); plain M stays the remake's mouse control switch
    if (SDL_GetModState() & KMOD_ALT) {
        this->toggleAudioOption(SCGameOptions::MUSIC);
        return;
    }
    this->mouse_control = !this->mouse_control;
}

// Alt+M / Alt+S (sub_26F7E): Alt with neither Shift nor Ctrl flips the byte and applies it at once
void SCStrike::toggleAudioOption(SCGameOptions::Id id) {
    SDL_Keymod mod = SDL_GetModState();
    if (mod & (KMOD_SHIFT | KMOD_CTRL)) {
        return;
    }
    SCGameOptions::set(id, !SCGameOptions::get(id));
    if (this->current_mission != nullptr) {
        this->current_mission->applyAudioOptions();
    }
}

// STRIKE.EXE sub_54503: reasons the autopilot refuses to engage, checked in this order (strings at 0x77DF0).
const char *SCStrike::autopilotRefusal(bool landing) {
    SCMission *m = this->current_mission;
    if (m == nullptr || m->player == nullptr || m->player->plane == nullptr) {
        return nullptr;
    }
    // PROG D0 cleared: refused while air-to-ground stores remain (weapon type mask & 0xF03 == 0, ids 3..8)
    if (!m->autopilot_with_ordnance) {
        for (auto w : this->player_plane->weaps_load) {
            if (w == nullptr || w->nb_weap <= 0 || w->objct == nullptr || w->objct->wdat == nullptr) {
                continue;
            }
            int id = w->objct->wdat->weapon_id;
            if (id >= ID_AGM65D && id <= ID_GBU15) {
                return "STAY ON TARGET";
            }
        }
    }
    // sub_54121(camp 0xFF): an active enemy aircraft within 18520, or one destroyed and still falling. GOG 5c6a:382f
    // measures with the approximate length (6415:027a = sub_5828E), which reads up to 5% long: TO MISN-F2's carrier
    // CAP at 17.6 km is 18.4 km to it
    Vector3D pos = m->player->plane->position;
    for (auto a : m->actors) {
        if (a->team_id != 0xFF || !a->is_active || a->plane == nullptr) {
            continue;
        }
        if (a->is_destroyed || originalDistance(a->plane->position - pos) < 18520.0f) {
            return "ENEMIES NEAR";
        }
    }
    if (this->player_plane->GetFuel() <= 0) {
        return "OUT OF FUEL";
    }
    // sub_47FCD: the ENGINE system's health share is 0 (not tested for a landing, mode 1)
    if (!landing && this->player_plane->systemDestroyed("ENGINE")) {
        return "ENGINE OUT";
    }
    if (!landing && this->nav_point_id < m->waypoints.size() && m->waypoints[this->nav_point_id]->spot != nullptr) {
        Vector3D dest = m->waypoints[this->nav_point_id]->spot->position;
        // 5c6a:3e7c: the same approximate length against 1F400h (500 m)
        if (m->current_area_id == m->getAreaID(dest) && originalDistance(dest - pos) < 500.0f) {
            return "ALREADY NEAR";
        }
    }
    return nullptr;
}

// sub_7A054 (GOG overlay 6 +025C, the autopilot run, landing mode included), once the run is allowed: when the nav
// point's scene (sub_53236 on the nav point) is not the current one (mission +50h, the current scene sub_532EA
// returns every update), it walks every object (+0404..0499): an object with a part is deactivated (sub_5242A,
// 5c6a:15ee) when overlay 116's test (+0000) holds: the part has an object (+52h), a home area (+1Dh) and is not in
// the autopilot flight (+39h bit 20h, set by JOIN_PLAYER_TEAM 0xB8: the remake's friendlies). Seen live in MISN-8A:
// the second press (NAV 1 to NAV 2) deactivates the first scene's F-16A and F-16 and its NULL marker within 20 ms;
// the remake kept the two F-16s chasing from 56 km. Not ported: the test's other case (flag DS:165B, a team member
// picked by +32h) and the removal of partless objects whose flag +4 has 20h without 01h.
void SCStrike::autopilotLeaveScene() {
    SCMission *m = this->current_mission;
    if (this->nav_point_id >= m->waypoints.size() || m->waypoints[this->nav_point_id]->spot == nullptr) {
        return;
    }
    SCMissionScene *nav_scene = m->findSceneAt(m->waypoints[this->nav_point_id]->spot->position);
    if (nav_scene == nullptr || nav_scene == m->current_scene) {
        return;
    }
    const std::vector<MISN_PART *> &parts = m->mission->mission_data.parts;
    for (auto actor : m->actors) {
        if (actor == m->player || !actor->is_active || actor->object == nullptr || actor->object->area_id == 255) {
            continue;
        }
        // only the mission's parts: an area's ground objects (guns, SAM sites) have no part record
        if (std::find(parts.begin(), parts.end(), actor->object) == parts.end()) {
            continue;
        }
        if (std::find(m->friendlies.begin(), m->friendlies.end(), actor) != m->friendlies.end()) {
            continue;
        }
        printf("AUTOPILOT leaves the scene: %s#%d deactivated (area %d)\n", actor->actor_name.c_str(),
               actor->actor_id, actor->object->area_id);
        actor->is_active = false;
    }
}

void SCStrike::keyAutopilot() {
    SCMission *m = this->current_mission;
    if (m->player_autoland != nullptr) {
        return;
    }
    // sub_7A79E: the player's current order decides the mode; on the landing nav point (OBJ_LAND, 0xA2) the
    // autopilot runs in mode 1, which ends in an automatic landing
    SCMissionWaypoint *wp = this->nav_point_id < m->waypoints.size() ? m->waypoints[this->nav_point_id] : nullptr;
    // only LAND (0xA2) and the fly-to orders (0xA4..0xA6) start the autopilot: during TAKE_OFF (0xA1) the key does
    // nothing, the player takes off by hand
    if (wp != nullptr && wp->objective != nullptr && *wp->objective == "take off") {
        return;
    }
    bool landing = wp != nullptr && wp->objective != nullptr && *wp->objective == "landing" && wp->spot_id != 0xFF;
    const char *why = this->autopilotRefusal(landing);
    if (why == nullptr) {
        this->autopilotLeaveScene();
    }
    if (why == nullptr && landing && this->player_plane->systemDestroyed("LANDGEAR")) {
        // LandingBehavior start (sub_75746), player only: LANDGEAR destroyed -> 5 s message, no landing
        why = "LANDING GEAR DAMAGED";
        landing = false;
        m->showCockpitText(why, 5.0f);
        this->autopilotCompute();
        return;
    }
    if (why != nullptr) {
        // sub_54503: autopilot refusals are cockpit text for 5.0 s (500h)
        m->showCockpitText(why, 5.0f);
        return;
    }
    if (landing && m->startPlayerAutoland(wp->spot_id, wp->touchdown_spot)) {
        this->setTimeCompression(1, false);
        // the landing behaviour's tick shows the LANDING camera sequence for the player
        this->camera_mode = View::CAM_DIRECTOR;
        this->last_director_view = View::CAM_DIRECTOR;
        CameraViewRequest landing_cam;
        landing_cam.view = View::CAM_DIRECTOR;
        landing_cam.sequence_name = "LANDING";
        landing_cam.subject = m->player;
        MessageBus::getInstance().publish(std::make_unique<CameraViewRequest>(landing_cam));
        return;
    }
    // sub_7A054 shows the AUTOPILT camera sequence over the flight as it flies on, then jumps. Measured in GOG's
    // build (MISN-1A): the camera starts about 70 m ahead of the jet and 5 m above, keeps its altitude and moves
    // along the course at 2/3 of the jet's speed, so the flight (STERN 110 m abeam) overtakes it and the fly-by
    // whoosh plays. Before, the remake jumped first and showed a frozen flight in the jump's wider formation, which
    // left the wingman 215 m from the camera, out of the whoosh's 200 m.
    if (this->autopilot_flyby_frames < 0 && m->camera_director != nullptr &&
        m->camera_director->hasSequence("AUTOPILT")) {
        this->setTimeCompression(1, false);
        this->autopilotLineUp();
        this->autopilot_flyby_frames = 0;
        this->autopilot_flyby_shown = false;
        this->camera_mode = View::CAM_DIRECTOR;
        this->last_director_view = View::CAM_DIRECTOR;
        CameraViewRequest flyby;
        flyby.view = View::CAM_DIRECTOR;
        flyby.sequence_name = "AUTOPILT";
        flyby.subject = m->player;
        MessageBus::getInstance().publish(std::make_unique<CameraViewRequest>(flyby));
        return;
    }
    this->autopilotCompute();
    // sub_7A054+0x740 -> sub_1CBCB: the nav point just flown to is done, the next one becomes current, unless the jump
    // was stopped short of its scene or by live enemies in it (var_4B = 0)
    if (this->autopilot_reached) {
        this->advanceNavPoint();
    }
}

// End of the AUTOPILT fly-by: the jump, then about 1 s still (MISN-1A in GOG's build: 4.9 s and 4.2 s from the A
// key to flying again, about 3.4 s of it fly-by).
void SCStrike::endAutopilotFlyby() {
        // The gear goes up before the fly-by (as the G key would, still in the cockpit view so its sound plays), so the
        // wheels are seen folding away while the camera passes the jet; the jump finds them already up and stowed. A
        // destroyed LANDGEAR does not move.
        if (this->player_plane->GetWheel() != 0) {
            this->keyLandingGear();
        }
    printf("AUTOPILOT fly-by ends after %d frames (view %d)\n", this->autopilot_flyby_frames, (int) this->camera_mode);
    this->autopilot_flyby_frames = -1;
    this->releaseAutopilotLineUp();
    this->autopilotCompute();
    if (this->autopilot_reached) {
        this->advanceNavPoint();
    }
}

// sub_1CBCB / sub_1CB28: mark the current nav point done and make the next one current (the last one stays)
void SCStrike::advanceNavPoint() {
    if (this->nav_point_id + 1 < this->current_mission->waypoints.size()) {
        this->nav_point_id++;
    }
}

// sub_1CBF3, every frame: the player's current nav point is done (and the next one becomes current) when
// TAKE_OFF: the aircraft is off the ground; LAND: it is on the ground; FLY_TO_WP: it is within 1750 m of the spot
// horizontally (0x6D600 in 8.8); FLY_TO_AREA: it is inside the spot's area. Before, the nav point changed only from
// the navigation map, so a second autopilot jump was refused as ALREADY NEAR.
void SCStrike::updateNavPoint() {
    SCMission *m = this->current_mission;
    if (m == nullptr || this->player_plane == nullptr || this->nav_point_id >= m->waypoints.size()) {
        return;
    }
    SCMissionWaypoint *wp = m->waypoints[this->nav_point_id];
    if (wp == nullptr || wp->objective == nullptr || wp->spot == nullptr) {
        return;
    }
    const std::string &objective = *wp->objective;
    bool done = false;
    if (objective == "take off") {
        done = !this->player_plane->on_ground;
    } else if (objective == "landing") {
        done = this->player_plane->on_ground;
    } else {
        Vector3D pos = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
        AREA *area = nullptr;
        auto &areas = m->mission->mission_data.areas;
        if (objective == "Fly to\nWay Area" && wp->spot->area_id >= 0 && wp->spot->area_id < (short) areas.size()) {
            area = areas[wp->spot->area_id];
        }
        if (area != nullptr) {
            done = area->contains(pos);
        } else {
            float dx = pos.x - wp->spot->position.x;
            float dz = pos.z - wp->spot->position.z;
            done = dx * dx + dz * dz < 1750.0f * 1750.0f;
        }
    }
    if (done) {
        this->advanceNavPoint();
    }
}

void SCStrike::keyLandingGear() {
    // flight model (IDA seg103:2C14): the gear does not move once LANDGEAR is destroyed (no message)
    if (this->player_plane->systemDestroyed("LANDGEAR")) {
        return;
    }
    this->player_plane->SetWheel();
    // sub_3DEA2 (the gear's part animation): slot 4 as it starts up, slot 5 as it starts down, only for the player and
    // only in the F1 cockpit view (byte_72A8E == 4); outside views the gear moves silently
    if (this->camera_mode == View::FRONT && this->current_mission->sound.sounds.size() > 0 &&
        this->current_mission->sound_applied) {
        if (this->player_plane->GetWheel()) {
            MemSound *gears = this->current_mission->sound.effect(SoundEffectIds::GEARS_UP);
            if (gears != nullptr) {
                Mixer.playSoundVoc(gears->data, gears->size, 4, 0);
            }
        } else {
            MemSound *gears = this->current_mission->sound.effect(SoundEffectIds::GEARS_DOWN);
            if (gears != nullptr) {
                Mixer.playSoundVoc(gears->data, gears->size, 4, 0);
            }
        }
    }
}

// sub_13100 cases 1Fh (F) and 2Eh (B): the key only asks the flight model for the change (+1Ch bit 10h / 20h); outside
// the F1 cockpit view (var_2: byte_72A8E == 4 with the panel up) it also shows "Flaps ON / OFF" or "Brakes ON / OFF"
// for 2.0 s, read from the state before the change (dynamics +75h bit 1 flaps, bit 0 speed brake), damaged or not.
void SCStrike::keyToggleBrakes() {
    if (this->camera_mode != View::FRONT && this->current_mission != nullptr) {
        this->current_mission->showCockpitText(this->player_plane->GetSpoilers() != 0 ? "Brakes OFF" : "Brakes ON",
                                               2.0f);
    }
    this->player_plane->SetSpoilers();
}

void SCStrike::keyToggleFlaps() {
    if (this->camera_mode != View::FRONT && this->current_mission != nullptr) {
        this->current_mission->showCockpitText(this->player_plane->GetFlaps() != 0 ? "Flaps OFF" : "Flaps ON", 2.0f);
    }
    // flight model (IDA seg103:2B27): the flaps do not move once FLAPS has taken any damage
    if (this->player_plane->systemDamaged("FLAPS")) {
        return;
    }
    this->player_plane->SetFlaps();
}

// STRIKE.EXE sub_13100 case T (scancode 14h), tested in this order: Alt+T does nothing; Ctrl+T drops the target
// (+0x1C bit 0); Shift+T asks for the previous one (+0x1B 0x80); T the next one (+0x1B 0x40). byte_722D3's
// modifier bits are 0Ch Shift, 30h Ctrl, C0h Alt: the key-state fallbacks they pair with are the bytes of the
// scancode table at 72DC8h for 2Ah/36h (Shift), 1Dh (Ctrl) and 38h (Alt).
void SCStrike::keyTargetNearest() {
    SDL_Keymod mod = SDL_GetModState();
    if (mod & KMOD_ALT) {
        return;
    } else if (mod & KMOD_CTRL) {
        this->findTarget(0);
    } else if (mod & KMOD_SHIFT) {
        this->findTarget(-1);
    } else {
        this->findTarget(1);
    }
}

void SCStrike::keyMfdRadar() {
    this->cockpit->show_radars = !this->cockpit->show_radars;
}

void SCStrike::keyMfdDamage() {
    this->cockpit->show_damage = !this->cockpit->show_damage;
}

// W (sub_13100 case 11h, scancode 11h), modifiers tested in this order (byte_722D3: C0h Alt, 30h Ctrl, 0Ch Shift):
// Alt+W toggles SHOW WEAPONS (byte_72357, the stores drawn on the jet) at once; Ctrl+W sets control bit
// +0x1B 0x10, Shift+W +0x1B 0x20, W +0x1B 0x04. The weapon system tick (sub_3F8C0) reads them: 0x04 selects the
// next store, 0x10 jettisons every store of the selected store's type (not the gun), 0x20 every air-to-ground
// store (types without 0F03h).
void SCStrike::keyMfdWeapons() {
    SDL_Keymod mod = SDL_GetModState();
    if (mod & KMOD_ALT) {
        SCGameOptions::set(SCGameOptions::SHOW_WEAPONS, !SCGameOptions::get(SCGameOptions::SHOW_WEAPONS));
        this->player_plane->show_stores = SCGameOptions::get(SCGameOptions::SHOW_WEAPONS);
    } else if (mod & KMOD_CTRL) {
        this->jettisonStores(false);
    } else if (mod & KMOD_SHIFT) {
        this->jettisonStores(true);
    } else {
        this->selectNextWeapon();
    }
}

// Jettison (sub_3F8C0 +0x1B bits 0x10 / 0x20). The store type word (object +4Bh) is one bit per weapon id,
// 1 << (id - 1): 800h is the 20 mm gun, 0F03h the air weapons (AIM-9M, AIM-9J, AIM-120, SA-2, SA-6, gun).
// Selected type (bit 0x10): every station holding the selected store's type is emptied, unless it is the gun.
// Ground (bit 0x20): every station whose type has no 0F03h bit is emptied. Each emptied station is cleared by
// sub_9E651 (type, stores and count to 0; the stores simply go) after its weight is taken off the loadout's
// total (sub_3F87F; the engine's flight model has no store weight). The selection then goes back to the weapon
// system's first entry (+6), the gun here.
void SCStrike::jettisonStores(bool ground) {
    if (this->player_plane == nullptr) {
        return;
    }
    auto &load = this->player_plane->weaps_load;
    auto typeOf = [&](size_t i) -> int {
        if (i >= load.size() || load[i] == nullptr || load[i]->nb_weap <= 0 || load[i]->objct == nullptr ||
            load[i]->objct->wdat == nullptr) {
            return 0;
        }
        return 1 << (load[i]->objct->wdat->weapon_id - 1);
    };
    int selected_type = this->player_plane->no_store ? 0 : typeOf((size_t)this->player_plane->selected_weapon);
    if (!ground && (selected_type == 0 || selected_type == 0x800)) {
        return;
    }
    bool dropped = false;
    for (size_t i = 1; i < load.size(); i++) {
        int type = typeOf(i);
        if (type == 0) {
            continue;
        }
        if (ground ? (type & 0x0F03) == 0 : type == selected_type) {
            printf("JETTISON: station %zu, %d x %s\n", i, load[i]->nb_weap, load[i]->name.c_str());
            load[i]->nb_weap = 0;
            dropped = true;
        }
    }
    if (!dropped) {
        return;
    }
    this->player_plane->selected_weapon = 0;
    this->player_plane->no_store = false;
    this->cockpit->weapon_mode = (load.size() > 0 && load[0] != nullptr) ? Hud_weapon_mode::WM_HUD_LCOS
                                                                         : Hud_weapon_mode::WM_HUD_NONE;
    this->syncTargetMode();
}

void SCStrike::keyShowNavMap() {
    SCNavMap *nav_screen = new SCNavMap();
    nav_screen->init();
    nav_screen->SetName((char *)this->current_mission->world->tera.c_str());
    nav_screen->mission = this->current_mission;
    nav_screen->missionObj = this->current_mission->mission = this->current_mission->mission;
    nav_screen->current_nav_point = &this->nav_point_id;
    Game->addActivity(nav_screen);
}

void SCStrike::keyChaff() {
    this->player_plane->DeployCountermeasure(true);
}

void SCStrike::keyFlare() {
    this->player_plane->DeployCountermeasure(false);
}

void SCStrike::keyRadarZoomIn() {
    // radar range keys do nothing once RADAR is damaged (IDA seg030:1303)
    if (this->player_plane->systemDamaged("RADAR")) {
        return;
    }
    // '[' halves the shown radar's range (seg030 sub_1CF1F air, seg030:1337 ground)
    this->cockpit->radarRangeStep(true);
}

void SCStrike::keyRadarZoomOut() {
    // radar range keys do nothing once RADAR is damaged (IDA seg030:1303)
    if (this->player_plane->systemDamaged("RADAR")) {
        return;
    }
    // ']' doubles it (seg030 sub_1CF64 air, seg030:133C ground)
    this->cockpit->radarRangeStep(false);
}

void SCStrike::keyCommRadio() {
    this->cockpit->show_comm = !this->cockpit->show_comm;
    this->mfd_timeout = 400;
}

void SCStrike::keyEject() {
    if (this->player_plane->blown_up) {
        return;
    }
    this->cockpit->frame = 0;
    this->camera_mode = View::EJECT_VIEW_P1;
    this->player_plane->ejected = true;
}

void SCStrike::keyViewTarget() {
    CameraViewRequest target_req;
    this->camera_mode = View::CAM_DIRECTOR;
    target_req.camera_type = RSCameraType::RSCAM_TARG;

    SCMissionActors *player = this->current_mission->player;
    SCMissionActors *enemy  = player->target;
    bool already_on_target = this->current_mission->camera_director->activeCameraType() == RSCameraType::RSCAM_TARG;
    bool player_is_subject = this->current_mission->camera_director->activeSubject() == player;

    if (already_on_target && player_is_subject) {
        target_req.subject = enemy;
        target_req.target  = player;
    } else {
        target_req.subject = player;
        target_req.target  = enemy;
    }
    // sub_22F53 F7 (view 9): "Target View" for 2.0 s when the view changes (sub_23C82 returns non-zero only when the
    // camera is new and could be made)
    if (!already_on_target && enemy != nullptr) {
        this->current_mission->showCockpitText("Target View", 2.0f);
    }
    MessageBus::getInstance().publish(std::make_unique<CameraViewRequest>(target_req));
}

void SCStrike::keyViewBehind() {
    // sub_22F53 F2 (view 3): "Chase Plane" for 2.0 s when the view changes
    if (this->camera_mode != View::CAM_DIRECTOR ||
        this->current_mission->camera_director->activeCameraType() != RSCameraType::RSCAM_CHAS) {
        this->current_mission->showCockpitText("Chase Plane", 2.0f);
    }
    CameraViewRequest chase;
    this->camera_mode = View::CAM_DIRECTOR;
    chase.camera_type = RSCameraType::RSCAM_CHAS;   // = 3, défini dans RSWorld.h
    chase.subject = this->current_mission->player;
    MessageBus::getInstance().publish(std::make_unique<CameraViewRequest>(chase));
}

void SCStrike::keyViewCockpit() {
    this->mouse_control = false;
    this->zoom_cockpit = false;
    this->camera_mode = View::REAL;
    this->cockpit->is_3d_cockpit = true;
}

void SCStrike::keyRadarModeToggle() {
    if (this->cockpit->radar_mode == RadarMode::AARD) {
        this->cockpit->radar_mode = RadarMode::AGRD;
    } else if (this->cockpit->radar_mode == RadarMode::AGRD) {
        this->cockpit->radar_mode = RadarMode::AARD;
    }
}

void SCStrike::keyViewWeapons() {
    if (this->camera_mode != View::MISSILE_CAM) {
        this->camera_mode = View::MISSILE_CAM;
    } else {
        this->camera_mode = View::REAL;
    }
}

// Cockpit voice warnings (sub_15FD3, once per frame; sub_15155 plays clip n of BETTY.PAK only in the F1 cockpit view,
// byte_72A8E == 4). In order, the first that applies:
//  - a missile (object type 8) whose target is the player: clip 1, once until no missile tracks him (byte_6D8AD);
//  - a dive the player could not pull out of under 4 g (sub_46889 > 0x400), after the first 2 frames: clip 2
//    (byte_6D8AE);
//  - the stall flag (dynamics +75h bit 6): clip 0 (byte_6D8AF);
//  - fuel under 1/8 of the capacity: clip 0 (byte_6D8B0).
// Each latch is cleared when its own test is reached and fails.
// AIM-9 seeker tones, the tail of sub_15FD3, run every frame whatever the view. When the selected store's delivery
// mode (cockpit +95h = WDAT +4Dh) is 1, the I-R missile, and rounds of it are left (+8Fh, sub_40F39): with a target
// (+5Ch) the seeker has locked (+96h = weapon system +0Bh, the seeker's pick sub_3F7CA is the target) it plays
// SoundFX effect 7 and stops 6, otherwise it plays 6 and stops 7, both at full volume (distance 0). Any other store
// stops both.
void SCStrike::updateSeekerTone(bool active) {
    if (this->current_mission == nullptr || this->player_plane == nullptr) {
        return;
    }
    int tone = -1;
    if (active && !this->player_plane->no_store) {
        SCWeaponLoadoutHardPoint *station = this->player_plane->weaps_load[this->player_plane->selected_weapon];
        if (station != nullptr && station->objct != nullptr && station->objct->wdat != nullptr &&
            (station->objct->wdat->weapon_id == weapon_ids::ID_AIM9M ||
             station->objct->wdat->weapon_id == weapon_ids::ID_AIM9J)) {
            int rounds = 0;
            for (auto *w : this->player_plane->weaps_load) {
                if (w != nullptr && w->objct != nullptr && w->objct->wdat != nullptr &&
                    w->objct->wdat->weapon_id == station->objct->wdat->weapon_id) {
                    rounds += w->nb_weap;
                }
            }
            if (rounds > 0) {
                bool locked = this->target != nullptr && !this->target->is_destroyed &&
                              this->player_plane->seekerLocks(station->objct, this->target);
                tone = locked ? SoundEffectIds::SEEKER_LOCK : SoundEffectIds::SEEKER_SEARCH;
            }
        }
    }
    if (tone != this->seeker_tone) {
        printf("SEEKER tone %s\n", tone == SoundEffectIds::SEEKER_LOCK ? "lock" : (tone < 0 ? "off" : "search"));
    }
    this->seeker_tone = tone;
    if (tone != SoundEffectIds::SEEKER_SEARCH) {
        this->current_mission->stopEffect(SoundEffectIds::SEEKER_SEARCH, this);
    }
    if (tone != SoundEffectIds::SEEKER_LOCK) {
        this->current_mission->stopEffect(SoundEffectIds::SEEKER_LOCK, this);
    }
    if (tone >= 0) {
        this->current_mission->playOrUpdateEffect((SoundEffectIds) tone, this, 0.0f);
    }
}

void SCStrike::updateBetty() {
    if (this->player_plane == nullptr || this->current_mission == nullptr || this->current_mission->player == nullptr) {
        return;
    }
    this->betty_frames++;
    auto play = [this](size_t clip) {
        RSSound &sound = RSSound::getInstance();
        printf("BETTY clip %zu (%s, %zu clips loaded)\n", clip, this->camera_mode == View::FRONT ? "cockpit" : "muted",
               sound.betty.size());
        // SPEECH off (byte_7236D = 0): sub_5AB09 plays no voice
        if (this->camera_mode == View::FRONT && clip < sound.betty.size() && sound.betty[clip] != nullptr &&
            SCGameOptions::get(SCGameOptions::SPEECH)) {
            Mixer.playSoundVoc(sound.betty[clip]->data, sound.betty[clip]->size);
        }
    };
    SCMissionActors *player = this->current_mission->player;
    bool missile = false;
    auto tracks = [player](SCSimulatedObject *w) {
        return w != nullptr && w->alive && w->target == player && w->obj != nullptr &&
               w->obj->entity_type == EntityType::missiles;
    };
    for (auto *actor : this->current_mission->actors) {
        if (actor == player || actor == nullptr) {
            continue;
        }
        for (auto *w : actor->weapons_shooted) {
            missile = missile || tracks(w);
        }
        if (actor->plane != nullptr) {
            for (auto *w : actor->plane->weaps_object) {
                missile = missile || tracks(w);
            }
        }
        if (missile) {
            break;
        }
    }
    if (missile) {
        if (!this->betty_missile) {
            this->betty_missile = true;
            play(1);
        }
        return;
    }
    this->betty_missile = false;
    if (this->player_plane->pullOutLoadFactor() > 4.0f && this->betty_frames > 2) {
        if (!this->betty_pullup) {
            this->betty_pullup = true;
            play(2);
        }
        return;
    }
    this->betty_pullup = false;
    if (this->player_plane->wing_stall > 0) {
        if (!this->betty_stall) {
            this->betty_stall = true;
            play(0);
        }
        return;
    }
    this->betty_stall = false;
    auto *jp = dynamic_cast<SCJetpPlane *>(this->player_plane);
    if (jp != nullptr && jp->fuelKg() < jp->fuelCapacityKg() / 8.0f) {
        if (!this->betty_fuel) {
            this->betty_fuel = true;
            play(0);
        }
        return;
    }
    this->betty_fuel = false;
}

// AUTO SWITCHING (byte_7236A) in the damage routine sub_9D910 (loc_9DBE5): when the living player is hit, the view
// goes to the cockpit (sub_23C82 mode 4, the F1 view). The camera switcher sub_22F53 does the same when the pull-out
// test (sub_46889 > 4.0) fires, or when an AI has fired a store other than the gun at the player (byte_6E4CC).
void SCStrike::autoSwitchOnHit() {
    if (!SCGameOptions::get(SCGameOptions::AUTO_SWITCHING) || this->player_plane == nullptr ||
        this->player_plane->crached || this->player_plane->ejected || this->camera_mode == View::FRONT) {
        return;
    }
    this->weapon_cam_active = false;
    this->weapon_cam_object = nullptr;
    this->victim_actor = nullptr;
    this->camera_mode = View::FRONT;
    this->cockpit->is_3d_cockpit = false;
    this->pilote_lookat.x = 0;
}

void SCStrike::keyLookForward() {
    // sub_23C82 with the cockpit view already up runs sub_15B15: target tracking on -> "Target tracking OFF" (1.0 s)
    if (this->camera_mode == View::EYE_ON_TARGET && this->current_mission != nullptr) {
        this->current_mission->showCockpitText("Target tracking OFF", 1.0f);
    }
    // sub_84FE2: the zoom flag (cockpit+21Dh) flips only when the front view is already up (+21Eh); from a look
    // left/right/back or an outside view, F1 returns to the front view with the zoom it had (sub_85078)
    if (this->camera_mode == View::FRONT) {
        zoom_cockpit = !zoom_cockpit;
    }
    this->camera_mode = View::FRONT;
    this->cockpit->is_3d_cockpit = false;
    this->pilote_lookat.x = 0;
}

void SCStrike::keyLookLeft() {
    this->camera_mode = View::LEFT;
    this->pilote_lookat.x = 270;
}

void SCStrike::keyLookRight() {
    this->camera_mode = View::RIGHT;
    this->pilote_lookat.x = 90;
}

void SCStrike::keyLookBehind() {
    this->camera_mode = View::REAR;
    this->pilote_lookat.x = 180;
}

// F9 / F10 (sub_22F53 loc_23193 / loc_231E1): flip VICTIM VIEW (byte_72368) / WEAPON CAMERA (byte_72367) and show
// "Victim View ON" / "OFF" or "Weapon Camera ON" / "OFF" in the cockpit for 2 s (200h). With Shift held the key
// belongs to the engine's Shift+F9 / Shift+F10 actions (an unmodified binding also fires under a modifier).
void SCStrike::keyVictimViewToggle() {
    if (SDL_GetModState() & KMOD_SHIFT) {
        return;
    }
    bool on = !SCGameOptions::get(SCGameOptions::VICTIM_VIEW);
    SCGameOptions::set(SCGameOptions::VICTIM_VIEW, on);
    this->showCockpitText(on ? "Victim View ON" : "Victim View OFF");
}

void SCStrike::keyWeaponCameraToggle() {
    if (SDL_GetModState() & KMOD_SHIFT) {
        return;
    }
    bool on = !SCGameOptions::get(SCGameOptions::WEAPON_CAMERA);
    SCGameOptions::set(SCGameOptions::WEAPON_CAMERA, on);
    this->showCockpitText(on ? "Weapon Camera ON" : "Weapon Camera OFF");
}

void SCStrike::showCockpitText(const std::string &text) {
    if (this->current_mission == nullptr) {
        return;
    }
    // view and camera names (seg 0x699xx..0x703xx callers of sub_6AEF3): 2.0 s (200h)
    this->current_mission->showCockpitText(text, 2.0f);
}

void SCStrike::keyMfdTargetCamera() {
    this->cockpit->show_cam = !this->cockpit->show_cam;
}

// G (sub_13100 case 20h -> control +1Ch bit 3, read by sub_3F8C0): flips the weapon system's air mode (+56h).
// Entering it with a store that is not an air weapon selected (or nothing left on it), the weapon system selects
// the gun (sub_40FD8 type 800h, +55h = 1), else an air-to-air missile (type mask 0F03h).
void SCStrike::keyWeaponModeToggle() {
    this->air_weapons_mode = !this->air_weapons_mode;
    if (!this->air_weapons_mode || this->player_plane == nullptr) {
        return;
    }
    auto &load = this->player_plane->weaps_load;
    auto isAir = [](int id) {
        return id == weapon_ids::ID_20MM || id == weapon_ids::ID_AIM120 || id == weapon_ids::ID_AIM9J ||
               id == weapon_ids::ID_AIM9M;
    };
    int sel = this->player_plane->selected_weapon;
    SCWeaponLoadoutHardPoint *cur =
        (!this->player_plane->no_store && sel >= 0 && sel < (int) load.size()) ? load[sel] : nullptr;
    if (cur != nullptr && cur->nb_weap > 0 && cur->objct != nullptr && cur->objct->wdat != nullptr &&
        isAir(cur->objct->wdat->weapon_id)) {
        return;
    }
    int pick = -1;
    if (!load.empty() && load[0] != nullptr && load[0]->nb_weap > 0) {
        pick = 0;
    } else {
        for (size_t i = 1; i < load.size(); i++) {
            if (load[i] != nullptr && load[i]->nb_weap > 0 && load[i]->objct != nullptr &&
                load[i]->objct->wdat != nullptr && isAir(load[i]->objct->wdat->weapon_id)) {
                pick = (int) i;
                break;
            }
        }
    }
    if (pick < 0) {
        return;
    }
    this->player_plane->selected_weapon = pick;
    this->player_plane->no_store = false;
    switch (load[pick]->objct->wdat->weapon_id) {
    case weapon_ids::ID_20MM:
        this->cockpit->weapon_mode = Hud_weapon_mode::WM_HUD_LCOS;
        break;
    case weapon_ids::ID_AIM120:
        this->cockpit->weapon_mode = Hud_weapon_mode::WM_HUD_LRM;
        break;
    default:
        this->cockpit->weapon_mode = Hud_weapon_mode::WM_HUD_SRM;
        break;
    }
    this->syncTargetMode();
}

void SCStrike::keyInfiniteAmmoToggle() {
    this->player_plane->infinite_ammo = !this->player_plane->infinite_ammo;
}

// S (sub_13100 loc_13949, command 1Fh): byte_72366 = !byte_72366, the airspeed tape switches between true and
// calibrated airspeed and the HUD's CALA tag between "T" and "C".
void SCStrike::keyAirspeedMode() {
    // Alt+S is the sound on/off command (sub_26F7E case 1Fh, byte_7236C), handled before the flight keys
    if (SDL_GetModState() & KMOD_ALT) {
        this->toggleAudioOption(SCGameOptions::SOUND_FX);
        return;
    }
    SCGameOptions::set(SCGameOptions::CALIBRATED_AIRSPEED, !SCGameOptions::get(SCGameOptions::CALIBRATED_AIRSPEED));
}

// K, air radar key handler (loc_1CFA7, key 25h): with a target the radar goes to single-target track (+1Bh = 1,
// sweep period 0, only the target drawn); K again goes back to search. The ground radar ignores the key.
void SCStrike::keySingleTargetMode() {
    if (this->cockpit->radar_mode == RadarMode::ASST) {
        this->cockpit->radar_mode = RadarMode::AARD;
    } else if (this->cockpit->radar_mode == RadarMode::AARD && this->target != nullptr && this->target->plane != nullptr) {
        this->cockpit->radar_mode = RadarMode::ASST;
    }
}

// Throttle notch key (the engine sound follows in updateEngineSound)
void SCStrike::setThrottlePreset(int throttle) {
    this->player_plane->SetThrottle(throttle);
}

// Les crans 10 à 50 partagent leurs touches avec les messages radio : inactifs quand le menu radio est ouvert.
// ` (sub_13100 case 27h): throttle notch 0. Its key is not shared with the radio messages.
void SCStrike::keyThrottle0() {
    this->setThrottlePreset(0);
}

void SCStrike::keyThrottle10() {
    if (!this->cockpit->show_comm) {
        this->setThrottlePreset(10);
    }
}

void SCStrike::keyThrottle20() {
    if (!this->cockpit->show_comm) {
        this->setThrottlePreset(20);
    }
}

void SCStrike::keyThrottle30() {
    if (!this->cockpit->show_comm) {
        this->setThrottlePreset(30);
    }
}

void SCStrike::keyThrottle40() {
    if (!this->cockpit->show_comm) {
        this->setThrottlePreset(40);
    }
}

void SCStrike::keyThrottle50() {
    if (!this->cockpit->show_comm) {
        this->setThrottlePreset(50);
    }
}

void SCStrike::keyThrottle60() {
    this->setThrottlePreset(60);
}

void SCStrike::keyThrottle70() {
    this->setThrottlePreset(70);
}

void SCStrike::keyThrottle80() {
    this->setThrottlePreset(80);
}

void SCStrike::keyThrottle90() {
    this->setThrottlePreset(90);
}

void SCStrike::keyThrottle100() {
    this->setThrottlePreset(100);
}

// Menu radio ouvert : premier appui, choix du destinataire ; second appui, envoi du message.
void SCStrike::sendCommRadioMessage(int message) {
    if (!this->cockpit->show_comm) {
        return;
    }
    // comm menu (IDA seg016:0045): with RADIO damaged nothing can be sent, the menu only closes
    if (this->player_plane->systemDamaged("RADIO")) {
        this->cockpit->show_comm = false;
        this->cockpit->comm_target = 0;
        return;
    }
    if (this->cockpit->comm_target == 0) {
        this->cockpit->SetCommActorTarget(message);
        return;
    }
    if (this->cockpit->comm_actor != nullptr) {
        this->cockpit->comm_actor->respondToRadioMessage(this->cockpit->CommMessageId(message), this->current_mission, this->current_mission->player);
        this->cockpit->show_comm = false;
    }
    this->cockpit->comm_target = 0;
    this->mfd_timeout = 400;
}

void SCStrike::keyCommRadioM1() {
    this->sendCommRadioMessage(1);
}

void SCStrike::keyCommRadioM2() {
    this->sendCommRadioMessage(2);
}

void SCStrike::keyCommRadioM3() {
    this->sendCommRadioMessage(3);
}

void SCStrike::keyCommRadioM4() {
    this->sendCommRadioMessage(4);
}

void SCStrike::keyCommRadioM5() {
    this->sendCommRadioMessage(5);
}

void SCStrike::keyCommRadioM6() {
    this->sendCommRadioMessage(6);
}

void SCStrike::keyCommRadioM7() {
    this->sendCommRadioMessage(7);
}

void SCStrike::keyCommRadioM8() {
    this->sendCommRadioMessage(8);
}

void SCStrike::keyPause() {
    this->pause_simu = !this->pause_simu;
}

// sub_4FBF1, Shift+Tab: word_7046E cycles 1 -> 2 -> 4 -> 1, dword_70468 = factor << 8 scales the frame time, and the
// cockpit shows "Time Compression %dx"
void SCStrike::keyTimeCompression() {
    int next = this->time_compression >= 4 ? 1 : this->time_compression * 2;
    this->setTimeCompression(next, true);
}

void SCStrike::setTimeCompression(int factor, bool announce) {
    // Shift+Tab (loc_4FCA5) and the 1x resets (loc_4FFAE, autopilot) clear byte_7046C / 7046D as well
    this->endTimeBurst();
    this->time_burst_message = false;
    this->time_compression = factor;
    // loc_4FD11: entering 2x / 4x restarts the pacing counter
    if (factor > 1) {
        this->compression_frame = 0;
    }
    if (announce && this->current_mission != nullptr) {
        // sub_4FBF1: "Time Compression %dx" for 2.0 s (200h)
        this->current_mission->showCockpitText("Time Compression " + std::to_string(factor) + "x", 2.0f);
    }
}

// End of a Time Burst (sub_500F6 loc_50256, loc_4FFAE): byte_7046C cleared and the cockpit message slot emptied
// (byte_72B34 / dword_72B35 / 72B39 cleared, byte_72B41 set).
void SCStrike::endTimeBurst() {
    if (!this->time_burst) {
        return;
    }
    this->time_burst = false;
    if (this->current_mission != nullptr) {
        // the cockpit text slot is emptied, whatever it holds
        this->current_mission->clearCockpitText();
    }
}

// Time Burst keys (sub_4FBF1). The Tab key state is byte_72DD7 (scancode table 72DC8h + 0Fh); Shift is byte_722D3
// & 0Ch or the Shift key states 72DF2h / 72DFEh.
// - Tab pressed (loc_4FC6D): byte_7046D = 1; without Shift (loc_4FD78) the burst window dword_72A65 = 5.0 s and the
//   pause dword_72A69 = -1.0 (burst allowed).
// - Tab held without Shift: if the pause is negative, the burst runs (dword_70468 = 600h, byte_7046C = 1, timer
//   59B0h = 2 frames); otherwise the window is set back to 5.0 s and byte_7046D = 1.
// - byte_7046D with the burst running shows "Time Burst" (loc_4FF80).
void SCStrike::updateTimeBurstKeys() {
    bool shift = (SDL_GetModState() & KMOD_SHIFT) != 0;
    const Uint8 *keys = SDL_GetKeyboardState(nullptr);
    bool tab = (keys != nullptr && keys[SDL_SCANCODE_TAB]) || this->tab_hold_override > 0;
    if (this->tab_hold_override > 0) {
        this->tab_hold_override--;
    }
    bool pressed = tab && !this->tab_was_down;
    this->tab_was_down = tab;
    if (pressed && !shift) {
        this->time_burst_message = true;
        this->burst_window = 5.0f;
        this->burst_pause = -1.0f;
    }
    if (tab && !shift) {
        if (this->burst_pause < 0.0f) {
            this->time_burst = true;
            this->burst_hold = 2;
        } else {
            this->burst_window = 5.0f;
            this->time_burst_message = true;
        }
    }
    if (this->time_burst_message && this->time_burst && this->current_mission != nullptr) {
        // sub_4FBF1+3A9: "Time Burst" for 3600 s (0E1000h), i.e. until the burst's end clears the slot
        this->current_mission->showCockpitText("Time Burst", 3600.0f);
        this->time_burst_message = false;
    }
}

// Time Burst frame timing (sub_500F6), once per drawn frame with the frame's real time:
// - the pause dword_72A69 counts down while it is not negative;
// - at 1x with no burst nothing else happens; otherwise the burst's timer 59B0h counts down one per frame and the
//   burst ends when it runs out, and the window dword_72A65 counts down; once it is negative the pause is set to
//   4Ch / 256 = 0.297 s, so a held Tab bursts for 5 s, stops for 0.3 s and starts again.
void SCStrike::updateTimeBurstFrame() {
    float dt = GameTimer::getInstance().getDeltaTime();
    if (this->burst_pause >= 0.0f) {
        this->burst_pause -= dt;
    }
    if (this->time_compression == 1 && !this->time_burst) {
        return;
    }
    if (this->time_burst) {
        this->burst_hold--;
        if (this->burst_hold <= 0) {
            this->endTimeBurst();
        }
    }
    this->burst_window -= dt;
    if (this->burst_window < 0.0f) {
        this->burst_pause = 0x4C / 256.0f;
    }
}

void SCStrike::keyPitchUp() {
    this->player_plane->control_stick_y = -this->max_stick_y;
    this->mouse_control = false;
}

void SCStrike::keyPitchDown() {
    this->player_plane->control_stick_y = this->max_stick_y;
    this->mouse_control = false;
}

void SCStrike::keyRollLeft() {
    this->player_plane->control_stick_x = -this->max_stick_x;
    this->mouse_control = false;
}

void SCStrike::keyRollRight() {
    this->player_plane->control_stick_x = this->max_stick_x;
    this->mouse_control = false;
}

// seg015:05B6 (cockpit key 15h): with a target the key flips target tracking (cockpit +1BBh) and shows "Eyes locked
// on target" or "Target tracking OFF" for 1.0 s (100h); with no target it does nothing.
void SCStrike::keyEyesOnTarget() {
    if (this->camera_mode != View::EYE_ON_TARGET) {
        if (this->current_mission->player->target == nullptr) {
            return;
        }
        this->camera_mode = View::EYE_ON_TARGET;
        this->cockpit->is_3d_cockpit = true;
        this->current_mission->showCockpitText("Eyes locked on target", 1.0f);
    } else {
        this->camera_mode = View::FRONT;
        this->cockpit->is_3d_cockpit = false;
        this->current_mission->showCockpitText("Target tracking OFF", 1.0f);
    }
}

void SCStrike::keySpecKey1() {
    this->current_mission->gameflow_registers[0] = 1;
    this->current_mission->gameflow_registers[1] = 2;
    this->current_mission->setExitCode(1, "touche de mise au point SPEC_KEY_1");
}

void SCStrike::keySpecKey2() {
    this->current_mission->gameflow_registers[0] = 0;
    this->current_mission->setExitCode(1, "touche de mise au point SPEC_KEY_2");
}
// STRIKE.EXE WeaponSystem_FrameUpdate (IDA sub_3F8C0+0xC01): the target keys act only when the selected store
// can be aimed (WDAT aspect != 0) or is the gun. The search mode follows the store (sub_40A33): gun and
// air-to-air stores search aircraft, air-to-ground stores search ground objects; each mode keeps its own target.
int SCStrike::targetSearchMode(RSEntity **weapon_out) {
    if (weapon_out != nullptr) {
        *weapon_out = nullptr;
    }
    if (this->player_plane == nullptr || this->player_plane->no_store || this->player_plane->selected_weapon < 0 ||
        this->player_plane->selected_weapon >= (int) this->player_plane->weaps_load.size()) {
        return 0;
    }
    SCWeaponLoadoutHardPoint *station = this->player_plane->weaps_load[this->player_plane->selected_weapon];
    if (station == nullptr || station->objct == nullptr || station->objct->wdat == nullptr) {
        return 0;
    }
    RSEntity *weapon = station->objct;
    if (weapon_out != nullptr) {
        *weapon_out = weapon;
    }
    if (weapon->wdat->weapon_id == ID_20MM) {
        return 1;
    }
    if (weapon->wdat->weapon_aspec == 0) {
        return 0;
    }
    return weapon->wdat->target_domain == 2 ? 2 : 1;
}

// Switch the kept target when the search mode changes (sub_40A33 swaps weapon system +0x0D and +0x0F).
void SCStrike::syncTargetMode() {
    int mode = this->targetSearchMode(nullptr);
    if (mode == 0 || mode == this->target_mode) {
        return;
    }
    std::swap(this->target, this->other_mode_target);
    this->target_mode = mode;
    if (this->target != nullptr && this->target->is_destroyed) {
        this->target = nullptr;
    }
    this->current_target = -1;
    for (int i = 0; i < (int) this->current_mission->actors.size(); i++) {
        if (this->current_mission->actors[i] == this->target) {
            this->current_target = i;
        }
    }
    this->current_mission->player->target = this->target;
    this->cockpit->target = this->target != nullptr ? this->target->object : nullptr;
}

namespace {
// FADE chunk of the cockpit (read by sub_86B53 into the player record +1BFh..+1EEh): 8.8 fixed-point dwords and
// colour bytes. Defaults are the ones sub_86B53 sets before reading the chunk.
struct GFade {
    float onset{7.0f};          // +1BFh: positive G where the tolerance starts to drain
    float full{8.0f};           // second dword: rate = scale / (full - onset)
    float neg_onset{-2.0f};     // +1C7h
    float neg_full{-3.0f};
    float scale{1.0f};
    float recovery{3.0f};       // +1CFh: tolerance regained per second
    float tolerance{10.0f};     // +1D3h
    float grey_floor{5.0f};     // +1DBh: above it the picture greys, below it goes black
    uint8_t red[3]{0x20, 5, 0}; // +1E1h: redout colour (VGA 6-bit)
    float glare_strength{0.0f}; // +1E8h
    float glare_angle{0.0f};    // +1ECh: degrees off the sun where the glare starts
    uint8_t glare[3]{63, 63, 63}; // +1E5h: glare colour (VGA 6-bit)
};

GFade readGFade(const std::vector<uint8_t> &d) {
    GFade f;
    auto fixed = [&d](size_t at) {
        int32_t v = (int32_t) ((uint32_t) d[at] | ((uint32_t) d[at + 1] << 8) | ((uint32_t) d[at + 2] << 16) |
                               ((uint32_t) d[at + 3] << 24));
        return (float) v / 256.0f;
    };
    if (d.size() < 46) {
        return f;
    }
    f.onset = fixed(0);
    f.full = fixed(4);
    f.neg_onset = fixed(8);
    f.neg_full = fixed(12);
    f.scale = fixed(16);
    f.recovery = fixed(20);
    f.tolerance = fixed(24);
    f.grey_floor = fixed(28);
    f.red[0] = d[32];
    f.red[1] = d[33];
    f.red[2] = d[34];
    f.glare_strength = fixed(35);
    f.glare_angle = fixed(39);
    f.glare[0] = d[43];
    f.glare[1] = d[44];
    f.glare[2] = d[45];
    return f;
}

const GFade &playerGFade(SCCockpit *cockpit) {
    static GFade fade;
    static const void *read_from = nullptr;
    if (cockpit != nullptr && cockpit->cockpit != nullptr && read_from != cockpit->cockpit) {
        fade = readGFade(cockpit->cockpit->fadeData());
        read_from = cockpit->cockpit;
    }
    return fade;
}
}

/**
 * G EFFECTS option (byte_72364), STRIKE.EXE sub_15B67 with the cockpit's FADE values (F-16: drain from 8.5 G and
 * under -2.5 G, tolerance 100). Above the positive onset the tolerance drains by scale / (full - onset) x the excess
 * G per second; at 0 the pilot is blacked out. Under the negative onset it drains the same way into a redout. Back
 * inside the limits it comes back at the recovery rate (sub_8523B) and the screen clears once it is full again.
 * A redout must clear before a blackout can start, and the other way round.
 */
void SCStrike::updateGEffects(float dt) {
    if (this->player_plane == nullptr) {
        return;
    }
    if (!SCGameOptions::get(SCGameOptions::G_EFFECTS) || this->player_plane->ejected || this->player_plane->crached) {
        this->g_blackout = false;
        this->g_redout = false;
        this->g_tolerance = playerGFade(this->cockpit).tolerance;
        return;
    }
    // sub_15B67 loc_15BB5: only while the view is the cockpit (the camera's +34h method returns 6) is the tolerance
    // drained or restored; any other view (the autopilot fly-by, the outside views) skips it and leaves the state
    // as it is. The autopilot line-up snaps the jet level, whose negative lift read under -2.5 G and drained a
    // redout over the fly-by that the original never shows.
    if (this->camera_mode != View::FRONT && this->camera_mode != View::LEFT && this->camera_mode != View::RIGHT &&
        this->camera_mode != View::REAR && this->camera_mode != View::REAL) {
        return;
    }
    const GFade &f = playerGFade(this->cockpit);
    float g = this->g_load_override != 0.0f ? this->g_load_override : this->player_plane->g_load;
    auto recover = [&]() {
        if (this->g_tolerance < f.tolerance) {
            this->g_tolerance = (std::min)(f.tolerance, this->g_tolerance + f.recovery * dt);
        } else {
            this->g_blackout = false;
            this->g_redout = false;
        }
    };
    if (g > f.onset) {
        if (this->g_redout) {
            recover();
        } else if (f.full != f.onset) {
            this->g_tolerance -= f.scale / (f.full - f.onset) * (g - f.onset) * dt;
            this->g_tolerance = (std::max)(0.0f, this->g_tolerance);
            this->g_blackout = true;
        }
    } else if (g < f.neg_onset) {
        if (this->g_blackout) {
            recover();
        } else if (f.neg_full != f.neg_onset) {
            this->g_tolerance -= f.scale / (f.neg_full - f.neg_onset) * (g - f.neg_onset) * dt;
            this->g_tolerance = (std::max)(0.0f, this->g_tolerance);
            this->g_redout = true;
        }
    } else if (this->g_blackout || this->g_redout) {
        recover();
    }
}

/**
 * The original fades the whole palette (sub_85103 / sub_851D5); here a quad is blended over the finished frame.
 * Blackout: down to the grey floor the picture greys ((max - t) / (max - floor)), below it fades to black
 * (1 - t / floor). Redout: fades towards the FADE red colour by (max - t) / max. Sun glare washes the picture
 * towards the glare colour.
 */
void SCStrike::renderGEffects() {
    const GFade &f = playerGFade(this->cockpit);
    // SUN GLARE (byte_72365, loc_15E83): with a sun in the sky (SKYS, byte_70477) and no blackout or redout, a view
    // within the FADE glare angle of the sun (F-16: 15 deg) is washed towards the glare colour by
    // strength x (1 - angle / limit) (F-16: 0.75 looking straight at it)
    this->sun_glare = 0.0f;
    if (SCGameOptions::get(SCGameOptions::SUN_GLARE) && !this->g_blackout && !this->g_redout &&
        this->current_mission != nullptr && this->current_mission->world != nullptr &&
        this->current_mission->world->has_sun && this->camera != nullptr && f.glare_angle > 0.0f &&
        this->player_plane != nullptr && !this->player_plane->crached) {
        const int32_t *s = this->current_mission->world->sun_position;
        // file axes (x, y, z up) -> world (x, z, -y), as for the LGHT direction (SCRenderer::setObjectLight)
        Vector3D sun = {(float) s[0], (float) s[2], (float) -s[1]};
        Vector3D forward = this->camera->getForward();
        float angle = forward.AngleBetween(sun);
        if (angle < f.glare_angle) {
            this->sun_glare = f.glare_strength * (1.0f - angle / f.glare_angle);
        }
    }
    struct Layer {
        float r, g, b, a;
    };
    std::vector<Layer> layers;
    if (this->g_blackout && f.tolerance > 0.0f) {
        float t = this->g_tolerance;
        if (t >= f.grey_floor) {
            float grey = f.tolerance > f.grey_floor ? (f.tolerance - t) / (f.tolerance - f.grey_floor) : 1.0f;
            layers.push_back({0.35f, 0.35f, 0.35f, 0.6f * grey});
        } else {
            layers.push_back({0.35f, 0.35f, 0.35f, 0.6f});
            layers.push_back({0.0f, 0.0f, 0.0f, f.grey_floor > 0.0f ? 1.0f - t / f.grey_floor : 1.0f});
        }
    }
    if (this->g_redout && f.tolerance > 0.0f) {
        layers.push_back({f.red[0] / 63.0f, f.red[1] / 63.0f, f.red[2] / 63.0f,
                          (f.tolerance - this->g_tolerance) / f.tolerance});
    }
    if (this->sun_glare > 0.0f) {
        layers.push_back({f.glare[0] / 63.0f, f.glare[1] / 63.0f, f.glare[2] / 63.0f, this->sun_glare});
    }
    if (layers.empty()) {
        return;
    }
    int width = 0;
    int height = 0;
    SDL_Window *window = SDL_GL_GetCurrentWindow();
    if (window == nullptr) {
        return;
    }
    SDL_GL_GetDrawableSize(window, &width, &height);
    glViewport(0, 0, width, height);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, 1, 0, 1, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (const Layer &l : layers) {
        glColor4f(l.r, l.g, l.b, (std::clamp)(l.a, 0.0f, 1.0f));
        glBegin(GL_QUADS);
        glVertex2f(0, 0);
        glVertex2f(1, 0);
        glVertex2f(1, 1);
        glVertex2f(0, 1);
        glEnd();
    }
    glColor4f(1, 1, 1, 1);
}

// T: next target (farther than the current one, else the nearest); Ctrl+T: previous (nearer, else the
// farthest); Alt+T: no target. STRIKE.EXE sub_22795: every object of the searched class (aircraft for the
// air mode, ground objects for the ground mode) other than the player, closer than the range and within the
// half cone off the nose (no cone test at 180). Air mode: the aircraft's WEAP INFO (F-16: 80 km, 90 degrees);
// ground mode: the store's WDAT range and cone (AGM-65D: 6 km, 25 degrees). Friend or foe is tested only with
// the SMART TARGETING option. With no candidate the target is kept.
void SCStrike::findTarget(int direction) {
    if (direction == 0) {
        this->target = nullptr;
        this->current_target = -1;
        this->current_mission->player->target = nullptr;
        this->cockpit->target = nullptr;
        return;
    }
    this->syncTargetMode();
    RSEntity *weapon = nullptr;
    int mode = this->targetSearchMode(&weapon);
    if (mode == 0) {
        return;
    }
    float range = 0.0f;
    float cone = 180.0f;
    if (mode == 1) {
        RSEntity *jet = this->player_plane->object != nullptr ? this->player_plane->object->entity : nullptr;
        range = jet != nullptr ? (float) jet->air_target_range : 0.0f;
        cone = jet != nullptr ? (float) jet->air_target_cone : 180.0f;
    } else {
        range = (float) weapon->wdat->target_range;
        cone = (float) weapon->wdat->tracking_cone;
    }
    if (this->target != nullptr && this->target->is_destroyed) {
        this->target = nullptr;
    }
    Vector3D own = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
    auto positionOf = [](SCMissionActors *a) {
        return a->plane != nullptr ? a->plane->position : a->object->position;
    };
    float current_distance = this->target != nullptr ? (positionOf(this->target) - own).Length() : 0.0f;
    bool smart = SCGameOptions::get(SCGameOptions::SMART_TARGETING);

    SCMissionActors *nearest = nullptr, *farthest = nullptr, *best = nullptr;
    float nearest_d = range, farthest_d = 0.0f;
    float best_gap = direction > 0 ? range - current_distance : -current_distance;
    for (auto actor : this->current_mission->actors) {
        if (actor == this->current_mission->player || actor == this->target || actor->object == nullptr) {
            continue;
        }
        if (!actor->is_active || actor->is_destroyed) {
            continue;
        }
        if ((mode == 1) != (actor->plane != nullptr)) {
            continue;
        }
        // SMART TARGETING (byte_7235A, sub_3F8C0+0xA50): a candidate whose team byte (+50h) is neither enemy (FFh)
        // nor neutral (0) is passed over and the search goes on to the next one (GOG 4A41:0A51 skips the player's own
        // team instead: the same in every mission, whose teams are only 0, 1 = the player's side, and FFh); so is an
        // aircraft whose pilot has ejected (plane flags bit 5, +75h / GOG +96h: an AI that bailed out of a live jet)
        if (smart && actor->team_id != 255 && actor->team_id != 0) {
            continue;
        }
        if (smart && actor->plane != nullptr && actor->plane->ejected) {
            continue;
        }
        Vector3D delta = positionOf(actor) - own;
        float d = delta.Length();
        if (d >= range) {
            continue;
        }
        if (cone != 180.0f && this->player_plane->forward.AngleBetween(delta) > cone) {
            continue;
        }
        if (d < nearest_d) {
            nearest_d = d;
            nearest = actor;
        }
        if (d > farthest_d) {
            farthest_d = d;
            farthest = actor;
        }
        float gap = d - current_distance;
        if (direction > 0 ? (gap > 0.0f && gap < best_gap) : (gap < 0.0f && gap > best_gap)) {
            best_gap = gap;
            best = actor;
        }
    }
    if (best == nullptr) {
        best = direction > 0 ? nearest : farthest;
    }
    if (best == nullptr) {
        return;
    }
    this->target = best;
    this->current_target = -1;
    for (int i = 0; i < (int) this->current_mission->actors.size(); i++) {
        if (this->current_mission->actors[i] == best) {
            this->current_target = i;
        }
    }
    this->current_mission->player->target = this->target;
    this->cockpit->target = this->target->object;
}
/**
 * SCStrike::Init
 *
 * Initialize the game state with default values and a starting mission.
 *
 * This function initializes the game state by setting the mouse control
 * flag to false, setting the mission to "TEMPLATE.IFF", initializing the
 * cockpit object, and setting the pilot's lookat position to the origin.
 */
void SCStrike::start(void) {
    IActivity::start();
    if (this->current_mission != nullptr) {
        this->current_mission->startMusic();
    }
}

void SCStrike::init(void) {
    this->mouse_control = false;
    Game->direct_mouse_control = true;
    this->pilote_lookat = {0, 0};
    this->registerSimulatorInputs();
    Config &cfg = Config::getInstance();
    this->world_lod = cfg.getInt("Game", "world_detail", 0);
    GameState.f16_replacements=0;
}

RSEntity * SCStrike::loadWeapon(std::string name) {
    std::string tmpname = Assets.object_root_path + name + ".IFF";
    RSEntity *objct = new RSEntity();
    TreEntry *entry = Assets.GetEntryByName(tmpname);
    if (entry != nullptr) {
        objct->InitFromRAM(entry->data, entry->size, tmpname);
        return objct;
    }
    return nullptr;
}

/**
 * SetMission
 *
 * Sets the current mission to the one specified in the missionName argument.
 *
 * This function initializes the game state by setting the mission to the one
 * specified in the missionName argument, clearing the list of AI planes,
 * initializing the cockpit object, and setting the pilot's lookat position to
 * the origin. It also loads the necessary data from the mission file, such as
 * the player's coordinates and the objects in the mission.
 *
 * @param[in] missionName The name of the mission file to load.
 */
SCCockpit *SCStrike::createCockpit() {
    return new SCCockpit();
}
SCVirtualCockpit *SCStrike::createVirtualCockpit(SCCockpit *cockpit) {
    return new SCJetVirtualCockpit(
        cockpit, cockpit->is_f16_cockpit ? SCJetVirtualCockpit::f16Layout() : SCJetVirtualCockpit::f22Layout());
}
void SCStrike::initCockpit() {
    this->cockpit = this->createCockpit();
    this->cockpit->player_plane = this->player_plane;
    this->cockpit->init();
    this->cockpit->current_mission = this->current_mission;
    this->cockpit->nav_point_id = &this->nav_point_id;
    delete this->virtual_cockpit;
    // The virtual cockpit depends on the cockpit type, only known after init().
    this->virtual_cockpit = this->createVirtualCockpit(this->cockpit);
}
SCMission *SCStrike::createMission(char const *missionName) {
    return new SCMission(missionName, &object_cache);
}
void SCStrike::setMission(char const *missionName) {
    // the old mission's aircraft and objects go: nothing of theirs is interpolated or put back
    this->render_interp.reset();
    GameTimer::getInstance().resetSimClock();
    if (this->current_mission != nullptr) {
        this->current_mission->cleanup();
        delete this->current_mission;
        this->current_mission = nullptr;
    } 
    this->miss_file_name = missionName;
    this->current_mission = this->createMission(missionName);
    ai_planes.clear();
    ai_planes.shrink_to_fit();
    
    MISN_PART *playerCoord = this->current_mission->player->object;
    this->area = this->current_mission->area;
    new_position.x = playerCoord->position.x;
    new_position.z = playerCoord->position.z;
    new_position.y = playerCoord->position.y;

    camera = Renderer.getCamera();
    camera->SetPosition(&new_position);
    // The flight starts with no target (weapon system +0x0D cleared; the "auto target" option is off by default).
    this->current_target = -1;
    this->target = nullptr;
    this->other_mode_target = nullptr;
    this->time_compression = 1;
    // mission start: byte_7046C cleared, dword_72A69 = 0
    this->time_burst = false;
    this->time_burst_message = false;
    this->burst_pause = 0.0f;
    this->burst_window = 0.0f;
    this->burst_hold = 0;
    this->betty_frames = 0; // word_70466 cleared at mission start
    this->betty_missile = this->betty_pullup = this->betty_stall = this->betty_fuel = false;
    this->target_mode = 1;
    if (this->cockpit != nullptr) {
        this->cockpit->target = nullptr;
        // the radars are built with each flight, at their longest range
        this->cockpit->air_range_nm = 0;
        this->cockpit->air_range_doubled = true;
        this->cockpit->gnd_range = 0.0f;
    }
    this->nav_point_id = 0;
    // no touchdown sound for a jet that starts on the runway, nor a fly-by on the first frame
    this->touchdown_on_ground = true;
    this->pass_by_view = -1;
    this->player_plane = this->current_mission->player->plane;
    this->player_plane->yaw = (360 - playerCoord->azymuth) * 10.0f;
    this->player_plane->object = playerCoord;
    this->applyGameOptions();
    float ground = this->area->getY(new_position.x, new_position.z);
    if (fabs(ground - new_position.y) > 10.0f) {
        // notch 4: the original's HUD reads "MIL 4" through GAUNTLET's airborne start (live, 10 s to 150 s); 100
        // (AFT 5) took the remake's jet to 1170 kt and 9.7 km, out of the fight, where the original's held Mach 0.8-1.2
        // with the enemies on its tail (combat tune 9)
        this->player_plane->SetThrottle(40);
        this->player_plane->SetWheel();
        this->player_plane->vz = -20;
        // an airborne start flies off along the nose at its PART speed (GAUNTLET: 250; the original's HUD reads
        // ~480 kt at 10 s). The cast PLAYER spawn (SCMission) left the jet at rest: it stalled and fell, got shot
        // down within a minute and the combat music ended on tune 11 where the original's held its fight tunes.
        if (playerCoord->speed != 0) {
            float spawn_yaw = tenthOfDegreeToRad(this->player_plane->yaw);
            float spawn_speed = (float) playerCoord->speed;
            this->player_plane->velocity =
                Vector3D(-sinf(spawn_yaw) * spawn_speed, 0.0f, -cosf(spawn_yaw) * spawn_speed);
        }
        this->player_plane->Simulate();
    }
    // MissionScenario_LoadFromIFF_A8C44 : sans PLYR, l'avion garde les armes de son fichier.
    if (this->player_loadout && GameState.weapon_load_out.size() > 1) {
        this->player_plane->object->entity->weaps.clear();
        std::unordered_map<weapon_type_shp_id, std::string> weapon_names = {
            {AIM9J, "SWINDERJ"},
            {AIM9M, "SWINDERM"},
            {AIM120, "AMRAAM"},
            {AGM65D, "AGM-65D"},
            {DURANDAL, "DURANDAL"},
            {MK20, "MK20"},
            {MK82, "MK82"},
            {GBU15, "GBU-15G"},
            {LAU3, "POD"}
        };
        RSEntity::WEAPS *weap = new RSEntity::WEAPS();
        weap->name = "20MM";
        weap->nb_weap = 1000;
        weap->objct = loadWeapon(weap->name);
        this->player_plane->object->entity->weaps.push_back(weap);
        std::unordered_map<weapon_type_shp_id, bool> loaded;
        for (int i=1; i<5; i++) {
            if (loaded.find(weapon_type_shp_id(GameState.weapon_load_out[i])) != loaded.end()) {
                continue;
            }
            RSEntity::WEAPS *weap = new RSEntity::WEAPS();
            weap->name = weapon_names[weapon_type_shp_id(GameState.weapon_load_out[i])];
            weap->nb_weap = GameState.weapon_load_out[GameState.weapon_load_out[i]];
            weap->objct = loadWeapon(weap->name);
            this->player_plane->object->entity->weaps.push_back(weap);
            loaded[weapon_type_shp_id(GameState.weapon_load_out[i])] = true;
        }
        // Chargement PLYR : remplace l'emport posé au chargement de la mission (WeaponSys_LoadFormWEAP_9EF74).
        this->player_plane->InitLoadout();
    }
    this->current_mission->takeTeamWeaponsFromStock(this->player_loadout);
    this->player_prof = this->current_mission->player->profile;
    this->initCockpit();
    // sub_9EDD4: the selection starts on the store list's closing empty entry ("000 NONE", no HUD mode)
    this->player_plane->no_store = true;
    this->cockpit->weapon_mode = Hud_weapon_mode::WM_HUD_NONE;

    // Déclencheur : plan d'ouverture STARTCAM. camera_mode suit le directeur : on
    // le pose direct sur CAM_DIRECTOR et on synchronise last_director_view.
    SCCameraSequence::s_debug = false;   // trace stdout pour le debug caméra
    this->camera_mode = View::CAM_DIRECTOR;
    this->last_director_view = View::CAM_DIRECTOR;
    CameraViewRequest startcam;
    startcam.view = View::CAM_DIRECTOR;
    startcam.sequence_name = "STARTCAM";
    startcam.subject = this->current_mission->player;
    MessageBus::getInstance().publish(std::make_unique<CameraViewRequest>(startcam));
}
Vector3D SCStrike::cockpitEye() {
    Vector3D eye = this->new_position;
    if (this->cockpit == nullptr) {
        return eye;
    }
    int entry = 0;
    switch (this->camera_mode) {
    case View::LEFT:
        entry = 1;
        break;
    case View::RIGHT:
        entry = 2;
        break;
    case View::REAR:
        entry = 3;
        break;
    default:
        entry = this->zoom_cockpit ? 4 : 0;
        break;
    }
    return eye + this->cockpit->eyeOffset(entry);
}
void SCStrike::setCameraFront() {
    Vector3D pos = this->cockpitEye();
    camera->SetPosition(&pos);
    camera->resetRotate();
    camera->rotate(
        -tenthOfDegreeToRad(this->player_plane->elevationf),
        -tenthOfDegreeToRad(this->player_plane->azimuthf),
        -tenthOfDegreeToRad(this->player_plane->twist)
    );
}
void SCStrike::setCameraFollow(SCPlane *plane) {
    const float distanceBehind = -60.0f;
    float r_azim = tenthOfDegreeToRad(plane->azimuthf);
    float r_elev = tenthOfDegreeToRad(plane->elevationf-100.0f);
    float r_twist = tenthOfDegreeToRad(plane->twist);
    Vector3D camPos;
    camPos.x = plane->x - distanceBehind * cos(r_elev) * sin(r_azim);
    camPos.y = plane->y + distanceBehind * sin(r_elev);
    camPos.z = plane->z - distanceBehind * cos(r_elev) * cos(r_azim);
    camera->SetPosition(&camPos);

    Vector3D camLookAt = {plane->x, plane->y, plane->z};
    float cosT = cos(r_twist), sinT = sin(r_twist);
    float cosE = cos(r_elev), sinE = sin(r_elev);
    float cosA = cos(r_azim), sinA = sin(r_azim);

    // Compute the up vector as the second column of the composite rotation matrix
    // R = Ry(azim) * Rx(elev) * Rz(twist)
    Vector3D up;
    up.x = -cosA * sinT + sinA * sinE * cosT;
    up.y = cosE * cosT;
    up.z = sinA * sinT + cosA * sinE * cosT;
    if (follow_dynamic) {
        camera->lookAt(&camLookAt, &up);
    } else {
        camera->lookAt(&camLookAt);
    }
}
void SCStrike::setCameraRLR() {
    Vector3D pos = this->cockpitEye();
    camera->SetPosition(&pos);
    camera->resetRotate();
    camera->rotate(0.0f, this->pilote_lookat.x * ((float)M_PI / 180.0f), 0.0f);
    camera->rotate(
        -tenthOfDegreeToRad(this->player_plane->elevationf),
        -tenthOfDegreeToRad(this->player_plane->azimuthf),
        -tenthOfDegreeToRad(this->player_plane->twist)
    );
}
void SCStrike::setCameraRLRUpDown() {
    camera->SetPosition(&this->new_position);
    camera->resetRotate();
    camera->rotate(-this->pilote_lookat.y * ((float)M_PI / 180.0f), this->pilote_lookat.x * ((float)M_PI / 180.0f), 0.0f);
    camera->rotate(
        -tenthOfDegreeToRad(this->player_plane->elevationf),
        -tenthOfDegreeToRad(this->player_plane->azimuthf),
        -tenthOfDegreeToRad(this->player_plane->twist)
    );
}
void SCStrike::setCameraLookat(Vector3D obj_pos, Vector3D offset) {
    Vector3D pos = {
        this->player_plane->x + offset.x,
        this->player_plane->y + offset.y,
        this->player_plane->z + offset.z
    };
    Vector3D dir = {
        obj_pos.x - pos.x,
        obj_pos.y - pos.y,
        obj_pos.z - pos.z
    };
    Vector3D lookAt;
    Vector3D camPos;

    float len = dir.Length();
    if (len > 20000.0f) {
        Vector3D forward = this->player_plane->forward;
        forward.Normalize();
        lookAt = {
            pos.x + forward.x * 10.0f,
            pos.y + forward.y * 10.0f,
            pos.z + forward.z * 10.0f
        };
        camPos = pos;
    } else {
        dir.Normalize();

        // Calcul de la taille réelle de la cible via sa BoundingBox
        float targetSize = 30.0f; // valeur par défaut
        if (this->target != nullptr && this->target->object != nullptr && this->target->object->entity != nullptr) {
            BoudingBox *bb = this->target->object->entity->GetBoudingBpx();
            if (bb != nullptr) {
                float sizeX = bb->max.x - bb->min.x;
                float sizeY = bb->max.y - bb->min.y;
                float sizeZ = bb->max.z - bb->min.z;
                // On prend la diagonale de la bounding box comme taille de référence
                targetSize = sqrt(sizeX*sizeX + sizeY*sizeY + sizeZ*sizeZ);
            }
        }

        // On veut que la cible occupe toujours TARGET_ANGULAR_SIZE degrés à l'écran
        // d = targetSize / (2 * tan(angle/2))
        const float TARGET_ANGULAR_SIZE = 15.0f; // degrés
        float camDist = targetSize / (2.0f * tan(TARGET_ANGULAR_SIZE * ((float)M_PI / 180.0f) / 2.0f));

        camDist = (std::max)(camDist, 10.0f); // pas trop près
        camDist = (std::min)(camDist, len);   // pas au-delà de la cible

        camPos = {
            obj_pos.x - dir.x * camDist,
            obj_pos.y - dir.y * camDist,
            obj_pos.z - dir.z * camDist
        };
        lookAt = {
            obj_pos.x,
            obj_pos.y + 10.0f,
            obj_pos.z
        };
    }
    Vector3D up;

    float r_twist = tenthOfDegreeToRad(this->player_plane->twist);
    float r_elev  = tenthOfDegreeToRad(this->player_plane->elevationf);
    float r_azim  = tenthOfDegreeToRad(this->player_plane->azimuthf);
    float cosT = cos(r_twist), sinT = sin(r_twist);
    float cosE = cos(r_elev), sinE = sin(r_elev);
    float cosA = cos(r_azim), sinA = sin(r_azim);
    up.x = -cosA * sinT + sinA * sinE * cosT;
    up.y = cosE * cosT;
    up.z = sinA * sinT + cosA * sinE * cosT;
    camera->SetPosition(&camPos);
    camera->lookAt(&lookAt ,&up);
}
void SCStrike::setCameraLookat(Vector3D obj_pos) {
    Vector3D offset = {0, 0, 0};
    this->setCameraLookat(obj_pos, offset);
}
/**
 * @brief Executes a single frame of the game simulation.
 *
 * This function performs the main loop operations for each frame of the game
 * simulation. It handles keyboard input check, updates the states of the player
 * plane and AI planes, adjusts the camera view based on the current mode, and
 * renders the game world and cockpit.
 *
 * Key operations include:
 * - Checking and processing keyboard inputs.
 * - Simulating the player and AI planes' movements and autopilot systems.
 * - Updating positions and orientations of planes and mission objects.
 * - Configuring the camera based on the selected view mode.
 * - Rendering the world, mission objects, and cockpit interface.
 * - Managing the display of cockpit elements like communication and weapons.
 */
// sub_59B10 (GOG 67d1:0429, every 4th frame from 67d1:06b9): the fly-by whoosh. Nothing on the frame the view
// changes. Otherwise, for every aircraft but the one the view is on, within 200 m (0xC8) of the camera: when the line
// of sight to it turns by more than 30 degrees (1Eh) over its next second of flight (position + velocity), it is
// crossing in front of the camera, and slot 0Bh plays for the first such aircraft. Checked in GOG's build (MISN-1A):
// STERN passing the AUTOPILT camera at about 85 m plays it.
void SCStrike::updatePassBySound() {
    SCMission *m = this->current_mission;
    if (m == nullptr || this->camera == nullptr || this->player_plane == nullptr) {
        return;
    }
    int view = (int) this->camera_mode;
    if (view != this->pass_by_view) {
        this->pass_by_view = view;
        return;
    }
    // GOG 67d1:06b9 runs the test only when the frame counter & 3 == 0, and plays for the first aircraft that passes
    if ((this->pass_by_frame++ & 3) != 0) {
        return;
    }
    Vector3D cam = this->camera->getPosition();
    for (auto actor : m->actors) {
        SCPlane *plane = actor->plane;
        if (plane == nullptr || plane == this->player_plane || !actor->is_active || actor->is_destroyed ||
            plane->crached) {
            continue;
        }
        Vector3D pos = {plane->x, plane->y, plane->z};
        Vector3D now = pos - cam;
        float distance = now.Length();
        if (distance >= 200.0f) {
            continue;
        }
        // GOG skips an aircraft whose drawn-object handle (object +0Eh, read through the first virtual call,
        // 67d1:0455) is null: only aircraft on screen count. Live in GAUNTLET the enemy that gunned the player from
        // behind (552 m down to 85 m) never got past it and the whoosh played once in 150 s, for one crossing in
        // front at 28 m; the remake played it every ~3 s while that enemy sat 170-199 m on the player's six
        if (!this->camera->inView(pos)) {
            continue;
        }
        Vector3D later = pos + plane->worldVelocity() - cam;
        float later_length = later.Length();
        if (distance < 1e-3f || later_length < 1e-3f) {
            continue;
        }
        float cosine = (now.x * later.x + now.y * later.y + now.z * later.z) / (distance * later_length);
        cosine = (std::max)(-1.0f, (std::min)(1.0f, cosine));
        float turn = radToDegree(acosf(cosine));
        if (turn > 30.0f) {
            // GOG returns code 1 above 80 deg (50h), code 2 from 30 to 80
            printf("PASSBY %s#%d distance %.0f turn %.0f\n", actor->actor_name.c_str(), actor->actor_id, distance, turn);
            m->playPassBy(turn > 80.0f);
            return;
        }
    }
}

// sub_9D910 (the aircraft's TERRAIN hit handler): when the player's touchdown test holds the jet on the ground (+20h
// set by the contact), slot 0Ch plays, only in the F1 cockpit view (byte_72A8E == 4). Before, TOUCH_DOWN was never
// played.
void SCStrike::updateTouchdownSound() {
    if (this->player_plane == nullptr || this->current_mission == nullptr) {
        return;
    }
    bool on_ground = this->player_plane->on_ground != 0 && !this->player_plane->crached;
    if (on_ground && !this->touchdown_on_ground && this->camera_mode == View::FRONT) {
        Vector3D jet = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
        this->current_mission->playEffect(SoundEffectIds::TOUCH_DOWN, jet);
    }
    this->touchdown_on_ground = on_ground;
}

void SCStrike::runFrame(void) {
    // the previous frame drew the interpolated state: everything below reads and steps the exact one
    this->render_interp.restore();
    // the simulation ticks due this frame (fixed 10/256 s each, GameTimer::SIM_DT)
    const int sim_ticks = GameTimer::getInstance().takeSimTicks();
    if (this->restart_pending) {
        // exit 6: the mission is loaded again and flown from the start (raw 0x5792c -> 0x57807)
        this->restart_pending = false;
        this->render_interp.reset();
        for (auto obj : this->simulated_objects) {
            delete obj;
        }
        this->simulated_objects.clear();
        this->ejected_object = nullptr;
        std::string name = this->miss_file_name;
        printf("STRIKE: mission relancee %s\n", name.c_str());
        this->setMission(name.c_str());
    }
    if (!this->pause_simu) {
        this->updateEngineSound();
    }
    {
        // sub_59CFA (every frame, via sub_5AB79): the engine sound (slot 0Dh) is played at the distance between the
        // view's position (word_72A8F +14h) and the player's aircraft, so in an outside view it fades with the camera's
        // distance and swells as a fly-by camera passes the jet (the autopilot's AUTOPILT sequence). Before, the
        // engine channel kept the same volume whatever the view.
        int volume = this->engine_channel_volume;
        if (this->player_plane != nullptr && this->camera != nullptr) {
            Vector3D jet = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
            float distance = (this->camera->getPosition() - jet).Length();
            volume = volume * RSMixer::distanceVolume(distance) / 100;
        }
        Mixer.setVolume(volume, 5);
    }
    if (this->autopilot_flyby_frames >= 0) {
        // the sequence hands the view back by itself (0FEh + "COCKPIT"); 3.4 s at most, as measured
        // (the director takes the request a frame or two late: the fly-by ends once it has shown the sequence and
        // left it)
        this->autopilot_flyby_frames++;
        this->holdAutopilotLineUp();
        bool showing = this->current_mission->camera_director->currentView() == View::CAM_DIRECTOR;
        if (showing) {
            this->autopilot_flyby_shown = true;
        }
        if ((this->autopilot_flyby_shown && !showing) || this->autopilot_flyby_frames >= 204) {
            this->endAutopilotFlyby();
        }
    }
    this->updatePassBySound();
    if (this->current_mission != nullptr) {
        this->current_mission->cockpit_view = this->camera_mode == View::FRONT;
    }
    this->updateTouchdownSound();
    this->checkKeyboard();
    this->afterInput();
    // sub_3F8C0+0xEF6 -> sub_42D8C: the target is dropped once it is beyond the aircraft's search range (WEAP INFO,
    // F-16 80 km) or, without the 360 TARGET LOCK option (byte_7235D), more than the search cone (90 deg) off the
    // nose; not while the eyes-on-target view tracks it (byte_6D8AC)
    if (this->target != nullptr && this->player_plane != nullptr && this->player_plane->object != nullptr &&
        this->player_plane->object->entity != nullptr && this->camera_mode != View::EYE_ON_TARGET) {
        RSEntity *jet = this->player_plane->object->entity;
        Vector3D own = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
        Vector3D tp = this->target->plane != nullptr ? this->target->plane->position : this->target->object->position;
        Vector3D delta = tp - own;
        bool keep = jet->air_target_range <= 0 || delta.Length() < (float) jet->air_target_range;
        if (keep && !SCGameOptions::get(SCGameOptions::TARGET_LOCK_360) && jet->air_target_cone != 180 &&
            this->player_plane->forward.AngleBetween(delta) > (float) jet->air_target_cone) {
            keep = false;
        }
        if (!keep) {
            this->findTarget(0);
        }
    }
    // AUTO TARGET (byte_72363, sub_3F8C0+0x938): with no current target and a store that can be aimed (or the gun),
    // the weapon system runs the T search by itself every tick
    if (SCGameOptions::get(SCGameOptions::AUTO_TARGET) && this->target == nullptr && this->player_plane != nullptr &&
        !this->player_plane->crached && !this->player_plane->ejected && this->targetSearchMode(nullptr) != 0) {
        this->findTarget(1);
    }
    this->updateWeaponCamera(GameTimer::getInstance().getFrameDeltaTime());
    this->ccrpUpdate();
    // loc_1CFA7: with no current target the air radar leaves single-target track (+1Bh = 0)
    if (this->cockpit->radar_mode == RadarMode::ASST && (this->target == nullptr || this->target->plane == nullptr)) {
        this->cockpit->radar_mode = RadarMode::AARD;
    }
    View director_view = this->current_mission->camera_director->currentView();
    if (director_view != this->last_director_view) {
        this->camera_mode = director_view;
        this->last_director_view = director_view;
    }
    Renderer.setLight(&this->light);
    this->cockpit->paused = this->pause_simu;
    if (!this->pause_simu && this->camera_mode!=View::AUTO_PILOT) {
    // one pass per simulation tick (STRIKE.EXE: one per drawn frame, at most 25.6 a second); the frame's drawing
    // below shows the state interpolated between the last two ticks
    for (int tick = 0; tick < sim_ticks; tick++) {
        GameTimer::SimScope sim_scope;
        this->render_interp.beginTick(this->player_plane, this->current_mission, this->simulated_objects);
        this->current_mission->camera_director->beginTick();
        this->mfd_timeout--;
        this->updateTimeBurstKeys();
        // loc_4FFAE: a hit on the player (byte_6E4CF) drops time compression back to 1x and ends a Time Burst,
        // without a message
        if (this->current_mission->player_hit) {
            this->current_mission->player_hit = false;
            if (this->time_compression > 1 || this->time_burst) {
                this->setTimeCompression(1, false);
            }
            this->autoSwitchOnHit();
        }
        // loc_4FFAE too: so does a dive the player could no longer pull out of under 4 g (sub_46889 on the
        // player's object > 0x400, the load factor needed before the ground)
        bool pull_up = this->player_plane->pullOutLoadFactor() > 4.0f;
        if ((this->time_compression > 1 || this->time_burst) && pull_up) {
            this->setTimeCompression(1, false);
        }
        this->updateTimeBurstFrame();
        // sub_28F08: the frame's events are latched (byte_6E4C0 -> byte_6E4CC) and cleared
        bool fired_at_player = this->current_mission->fired_at_player;
        this->current_mission->fired_at_player = false;
        bool gun_site_fire = this->current_mission->gun_site_fire_at_player;
        this->current_mission->gun_site_fire_at_player = false;
        bool player_hit_friendly = this->current_mission->player_hit_friendly;
        this->current_mission->player_hit_friendly = false;
        bool player_fired = this->current_mission->player_fired;
        this->current_mission->player_fired = false;
        bool player_team_kill = this->current_mission->player_team_kill;
        this->current_mission->player_team_kill = false;
        bool player_gun_kill = this->current_mission->player_gun_kill;
        this->current_mission->player_gun_kill = false;
        bool player_collided = this->current_mission->player_collided;
        this->current_mission->player_collided = false;
        SCMissionActors *cross_side_killer = this->current_mission->cross_side_killer;
        this->current_mission->cross_side_killer = nullptr;
        // byte_6E4C1: an enemy (team FFh) AI pilot was updated (sub_814C); byte_6E4C2: an enemy ground weapon searched
        bool enemy_air = false;
        for (auto actor : this->current_mission->actors) {
            if (actor->brain != nullptr && actor->plane != nullptr && actor->team_id == 255 && actor->is_active &&
                !actor->is_destroyed) {
                enemy_air = true;
                break;
            }
        }
        this->current_mission->enemy_air_up = enemy_air;
        // GOG 3558:0043: DS:1647 -> 1654 and DS:164C -> 165E, read by the music selector
        this->current_mission->enemy_ground_up = this->current_mission->enemy_site_tick;
        this->current_mission->enemy_site_tick = false;
        this->current_mission->gun_site_fire_latched = gun_site_fire;
        for (auto actor : this->current_mission->friendlies) {
            if (actor != this->current_mission->player && actor->brain != nullptr) {
                actor->brain->wingmanStatus(this->current_mission->player, this->current_mission->wing_in_formation,
                                            this->current_mission->wing_state2, this->current_mission->wing_silent);
            }
        }
        bool enemy_ground = this->current_mission->enemy_ground_active;
        this->current_mission->enemy_ground_active = false;
        // sub_BE76 loc_C14E: the AI whose aircraft made the kill says 0Dh, on any side
        if (cross_side_killer != nullptr && cross_side_killer != this->current_mission->player &&
            cross_side_killer->brain != nullptr) {
            cross_side_killer->brain->killerCall();
        }
        // byte_6E4D8 test (loc_C05E): the player's current target, with a store other than the gun selected
        SCMissionActors *fired_on = nullptr;
        if (player_fired && this->target != nullptr && this->player_plane != nullptr &&
            !this->player_plane->no_store && !this->player_plane->weaps_load.empty()) {
            SCWeaponLoadoutHardPoint *station = this->player_plane->weaps_load[this->player_plane->selected_weapon];
            if (station == nullptr || station->objct->wdat->weapon_id != ID_20MM) {
                fired_on = this->target;
            }
        }
        // sub_BE76 (from every AI pilot's update): byte_6E4C9, the friendly the player hit says "What th...!"; then
        // the team kill and the friendly the player fires on
        for (auto actor : this->current_mission->friendlies) {
            if (actor != this->current_mission->player && actor->brain != nullptr) {
                if (player_hit_friendly) {
                    actor->brain->friendlyFireCall(this->current_mission->player);
                }
                if (enemy_air || enemy_ground) {
                    actor->brain->enemyActivityCall(enemy_air, enemy_ground);
                }
                if (player_gun_kill || player_collided) {
                    actor->brain->gunKillCall(this->current_mission->player, player_gun_kill, player_collided);
                }
                if (player_team_kill || fired_on == actor || this->current_mission->team_kill_pending) {
                    actor->brain->playerConductReaction(this->current_mission->player, player_team_kill,
                                                        fired_on == actor);
                }
            }
        }
        // camera switcher (sub_22F53): with AUTO SWITCHING, after the first frame and outside the end-of-flight
        // sequences and the flight menu, the same test, or a store fired at the player (byte_6E4CC), brings the view
        // back to the cockpit (sub_23C82 mode 4)
        if ((pull_up || fired_at_player) && this->betty_frames > 1) {
            this->autoSwitchOnHit();
        }
        // sub_BD3F (from every wingman update): six and missile warnings, then the pending reply
        for (auto actor : this->current_mission->friendlies) {
            if (actor != this->current_mission->player && actor->brain != nullptr) {
                actor->brain->leaderCalls(this->current_mission->player, fired_at_player, gun_site_fire);
            }
        }
        if (!this->player_plane->crached && !this->player_plane->ejected) {
            this->updateBetty();
        }
        this->updateSeekerTone(!this->player_plane->crached && !this->player_plane->ejected);
        // time compression: the original multiplies the frame time by the factor (dword_70468); the simulation
        // here is stepped that many times per frame instead, so the flight model keeps its usual step
        int sim_steps = this->time_burst ? 6 : this->time_compression;
        // sub_500F6 loc_502C7: under 2x / 4x (no burst) word_70495 counts 0..12 and frames 11 and 12 run at 1x
        if (!this->time_burst && this->time_compression > 1) {
            if (++this->compression_frame > 12) {
                this->compression_frame = 0;
            }
            if (this->compression_frame > 10) {
                sim_steps = 1;
            }
        }
        this->current_mission->frame_steps = sim_steps;
        for (int step = 0; step < sim_steps; step++) {
        // the ejection seats, chutes, debris and the SCStrike-owned objects step with everything else (the drawing
        // only draws them now)
        this->current_mission->updateEjections(GameTimer::SIM_HZ, false);
        for (auto objs: this->simulated_objects) {
            if (objs->alive) {
                objs->Simulate(GameTimer::SIM_HZ);
            }
        }
        this->player_plane->Simulate();
        // the player's mission object follows the exact position each tick (the drawing sets it again from the
        // interpolated one, which restore() does not undo)
        if (this->player_plane->object != nullptr) {
            this->player_plane->object->position = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
        }
        this->updateGEffects(GameTimer::SIM_DT);
        this->updateNavPoint();
        this->current_mission->update();
        if (this->current_mission->player_hit && (this->time_compression > 1 || this->time_burst)) {
            this->current_mission->player_hit = false;
            this->setTimeCompression(1, false);
            this->autoSwitchOnHit();
            sim_steps = 1;
        }
        if (this->current_mission->mission_ended) {
            // Compte rendu de vol pour SCGameFlow (misn2op.iff du jeu).
            GameState.mission_report = this->current_mission->buildReport(this->miss_file_name);
            printf("MISSION ENDED %s: exit %d, score %d, landed %d, crashed %d, ejected %d\n",
                   this->miss_file_name.c_str(), (int) this->current_mission->exit_code,
                   (int) GameState.mission_report.score, this->player_plane->landed ? 1 : 0,
                   this->player_plane->crached ? 1 : 0, this->player_plane->ejected ? 1 : 0);
            Renderer.clear();
            Screen->refresh();
            Renderer.clear();
            if (this->virtual_cockpit != nullptr) {
                this->virtual_cockpit->releaseTextures();
            }
            Game->stopTopActivity();
            return;
        }
        }
    }
    }
    // from here on the frame is drawn: the state shown is the blend between the last two ticks (restored at the
    // start of the next frame)
    if (this->pause_simu || this->camera_mode == View::AUTO_PILOT) {
        // nothing steps (paused, or the autopilot's jump moves everything at once): the exact state
        this->render_interp.reset();
    } else {
        this->render_interp.apply(this->player_plane, this->current_mission, this->simulated_objects,
                                  GameTimer::getInstance().simAlpha());
    }
    // projection of this frame: the cockpit views take their FOV and centre from CKPT INFO, the director's cameras
    // (CHASE/TARGET/ROTA/COMP) their file FOV, centred (their CAMR viewport is the whole 320x200 screen); other
    // views keep the engine's own
    this->proj_offset_x = 0.0f;
    this->proj_offset_y = this->verticalOffset;
    if (this->camera_mode == View::CAM_DIRECTOR) {
        SCCameraDirector *director = this->current_mission->camera_director;
        RSCameraType type = director->activeCameraType();
        if (type == RSCameraType::RSCAM_CHAS || type == RSCameraType::RSCAM_TARG || type == RSCameraType::RSCAM_ROTA ||
            type == RSCameraType::RSCAM_COMP) {
            Renderer.camera.fovy = SCCockpit::fovyFromHalfAngle(director->fov());
            this->proj_offset_y = 0.0f;
        } else {
            // other procedural cameras carry no file FOV: the engine's own 45
            Renderer.camera.fovy = director->fov();
        }
        Renderer.camera.update();
    } else if (this->cockpit != nullptr && (this->camera_mode == View::FRONT || this->camera_mode == View::LEFT ||
                                            this->camera_mode == View::RIGHT || this->camera_mode == View::REAR)) {
        int entry = this->camera_mode == View::LEFT    ? 1
                    : this->camera_mode == View::RIGHT ? 2
                    : this->camera_mode == View::REAR  ? 3
                    : this->zoom_cockpit               ? 4
                                                       : 0;
        this->cockpit->viewProjection(entry, Renderer.camera.fovy, this->proj_offset_x, this->proj_offset_y);
        Renderer.camera.update();
    } else if (this->zoom_cockpit) {
        Renderer.camera.fovy = 30.0f;
        Renderer.camera.update();
    } else {
        Renderer.camera.fovy = 45.0f;
        Renderer.camera.update();
    }
    this->player_plane->getPosition(&new_position);
    if (this->player_plane->object != nullptr) {
        this->player_plane->object->position.x = new_position.x;
        this->player_plane->object->position.z = new_position.z;
        this->player_plane->object->position.y = new_position.y;
    }
    this->cockpit->Update();
    if (this->mfd_timeout <= 0) {
        if (this->cockpit->show_comm) {
            this->cockpit->show_comm = false;
        }
        if (this->cockpit->show_weapons) {
            this->cockpit->show_weapons = false;
        }
    }

    Vector3D target_position = {0,0,0};
    if (this->target != nullptr) {
        if (this->target->object != nullptr) {
            target_position = {
                this->target->object->position.x, 
                this->target->object->position.y, 
                this->target->object->position.z
            };
        }
    }
    this->setCameraLookat(target_position);
    Renderer.initRenderToTexture();
    Renderer.verticalOffset = 0.0f;
    Renderer.initRenderCameraView();
    Renderer.renderWorldToTexture(area, SCGameOptions::get(SCGameOptions::TERRAIN_GUN_CAMERA));
    
    if (this->target != nullptr) {
        if (this->target->plane != nullptr) {
            this->target->plane->Render();    
        } else {
            Renderer.drawModel(this->target->object->entity, target_position, {0.0f, 0.0f, 0.0f});
        }
    }
    
    Renderer.getRenderToTexture();
    Renderer.verticalOffset = -0.45f;
    Renderer.initRenderCameraView();
    if (this->player_plane->crached && !this->player_plane->ejected && this->camera_mode != View::CRASH_VIEW_P2 && this->camera_mode != View::CRASH_VIEW_P3 && this->camera_mode != View::CRASH_VIEW_P1) {
        this->camera_mode = View::CRASH_VIEW_P1;
        this->cockpit->frame = 0;
    }
    switch (this->camera_mode) {
    case View::CAM_DIRECTOR: {
        // blended between the last two ticks as the aircraft are drawn (exact while paused, as they are)
        float alpha = this->pause_simu ? 1.0f : GameTimer::getInstance().simAlpha();
        Vector3D scripted_pos = this->current_mission->camera_director->drawPosition(alpha);
        Vector3D scripted_aim = this->current_mission->camera_director->drawAimPoint(alpha);
        Vector3D scripted_up = this->current_mission->camera_director->up();
        this->camera->SetPosition(&scripted_pos);
        this->camera->lookAt(&scripted_aim, &scripted_up);
    } break;
    case View::AUTO_PILOT: {
        // the jump no longer shows this view (settleAfterAutopilotJump): only a stray mode is put right here
        this->settleAfterAutopilotJump();
    } break;
    case View::EJECT_VIEW_P1:
        this->pilote_lookat.y = -45;
        this->pilote_lookat.x = 0;
        this->setCameraRLRUpDown();
    break;
    case View::FRONT: {
        this->setCameraFront();
         // Apply a vertical offset to the projection matrix
    } break;
    case View::FOLLOW: {
        this->setCameraFollow(this->player_plane);
    } break;
    case View::RIGHT:
    case View::LEFT:
    case View::REAR:
        this->setCameraRLR();
        break;
    case View::CRASH_VIEW_P1:
        this->pilote_lookat.x = 180;
        this->setCameraRLR();
    break;
    case View::CRASH_VIEW_P2:
        this->pilote_lookat.x = 0;
        this->setCameraRLR();
    break;
    case View::CRASH_VIEW_P3:
        {   
            static float crash_cam_distance = 20.0f;
            static float crash_cam_distance_max = 100.0f;
            static float crash_cam_travel = 0.1f;
            if (crash_cam_distance > crash_cam_distance_max) {
                crash_cam_distance = crash_cam_distance_max;
            }
            if (crash_cam_travel > crash_cam_distance_max) {
                crash_cam_travel = crash_cam_distance_max;
            }
            crash_cam_distance += 0.1f;
            crash_cam_travel += 0.1f;
            this->setCameraLookat(this->player_plane->position, {crash_cam_travel, 20, crash_cam_distance});
        }
        
    break;
    case View::EJECT_VIEW_P2:
        {
            if (this->ejected_object == nullptr) {
                // sub_A6DF2: the seat leaves along the jet's up axis with the jet's velocity plus its launch speed
                EjectionSeatSimulatedObject *seat = new EjectionSeatSimulatedObject();
                seat->mission = this->current_mission;
                seat->launch(this->player_plane->position, this->player_plane->worldVelocity(),
                             this->player_plane->upAxis());
                this->ejected_object = seat;
                this->simulated_objects.push_back(this->ejected_object);
            }
            Vector3D pos = {
                this->ejected_object->x,
                this->ejected_object->y,
                this->ejected_object->z
            };
            if (static_cast<EjectionSeatSimulatedObject *>(this->ejected_object)->readyForChute()) {
                // loc_4F412: the chute replaces the seat, keeping its position and velocity
                SCSimulatedObject *pilot = this->ejected_object;
                this->ejected_object = new EjectedPilotSimulatedObject();
                this->ejected_object->x = pilot->x;
                this->ejected_object->y = pilot->y;
                this->ejected_object->z = pilot->z;
                this->ejected_object->vx = pilot->vx;
                this->ejected_object->vy = pilot->vy;
                this->ejected_object->vz = pilot->vz;
                pilot->alive = false;
                this->ejected_object->mission = this->current_mission;
                this->simulated_objects.push_back(this->ejected_object);
                this->camera_mode = View::EJECT_VIEW_P3;
            }
            Vector3D cam_eject_pos = {
                this->ejected_object->x,
                this->ejected_object->y + 15.0f,
                this->ejected_object->z - 20.0f
            };
            this->camera->SetPosition(&cam_eject_pos);
            this->camera->lookAt(&pos);
        }
    break;
    case EJECT_VIEW_P3:
        {
            static float eject_cam_y_offset = 15.0f;
            static float eject_cam_z_offset = -20.0f;
            Vector3D pos = {
                this->ejected_object->x,
                this->ejected_object->y,
                this->ejected_object->z
            };
            Vector3D cam_eject_pos = {
                this->ejected_object->x,
                this->ejected_object->y + eject_cam_y_offset,
                this->ejected_object->z - eject_cam_z_offset
            };
            eject_cam_y_offset -= 0.1f;
            eject_cam_z_offset -= 0.1f;
            if (eject_cam_y_offset < -25.0f) {
                eject_cam_y_offset = -25.0f;
            }
            if (eject_cam_z_offset < -160.0f) {
                eject_cam_z_offset = -160.0f;
            }
            this->camera->SetPosition(&cam_eject_pos);
            this->camera->lookAt(&pos);
        }
    break;
    case View::TARGET: {
        if (this->target == nullptr) {
            this->camera_mode = View::FRONT;
            break;
        }
        if (this->target->object == nullptr) {
            this->camera_mode = View::FRONT;
            break;
        }
        setCameraLookat(this->target->object->position);
    }
    break;
    case View::OBJECT: {
        setCameraLookat(this->current_mission->actors[this->current_object_to_view]->object->position);
    }
    break;
    case View::MISSILE_CAM: {
        if (this->player_plane->weaps_object.size() == 0) {
            this->camera_mode = View::FRONT;
            break;
        }
        SCSimulatedObject *missile = this->player_plane->weaps_object.back();
        // the weapon camera follows the store it was started for
        if (this->weapon_cam_object != nullptr &&
            std::find(this->player_plane->weaps_object.begin(), this->player_plane->weaps_object.end(),
                      this->weapon_cam_object) != this->player_plane->weaps_object.end()) {
            missile = this->weapon_cam_object;
        }
        if (missile == nullptr) {
            this->camera_mode = View::FRONT;
            break;
        }
        Vector3D missil_pos{0,0,0};
        missile->GetPosition(&missil_pos);
        Vector3D mpos = {
            missil_pos.x+this->camera_pos.x,
            missil_pos.y+this->camera_pos.y,
            missil_pos.z+this->camera_pos.z
        };
        const float distanceBehind = -60.0f;
        float r_azim = degreeToRad(missile->azimuthf);
        float r_elev = degreeToRad(missile->elevationf);
        float r_twist = 0.0f;
        Vector3D camPos;
        camPos.x = missil_pos.x - distanceBehind * cos(r_elev) * sin(r_azim);
        camPos.y = missil_pos.y + distanceBehind * sin(r_elev);
        camPos.z = missil_pos.z - distanceBehind * cos(r_elev) * cos(r_azim);
        camera->SetPosition(&camPos);
        camera->lookAt(&missil_pos);
    }
    break;
    case View::EYE_ON_TARGET: {
        if (this->target == nullptr) {
            this->camera_mode = View::FRONT;
            break;
        }
        Vector3D pos = {this->new_position.x, this->new_position.y + this->eye_y, this->new_position.z};
        

        Vector3D camPos;
        camPos.x = this->new_position.x;
        camPos.y = this->new_position.y;
        camPos.z = this->new_position.z;
        
        // Compute the up vector as the second column of the composite rotation matrix
        // R = Ry(azim) * Rx(elev) * Rz(twist)
        Vector3D up;

        float r_twist = tenthOfDegreeToRad(this->player_plane->twist);
        float r_elev  = tenthOfDegreeToRad(this->player_plane->elevationf);
        float r_azim  = tenthOfDegreeToRad(this->player_plane->azimuthf);
        float cosT = cos(r_twist), sinT = sin(r_twist);
        float cosE = cos(r_elev), sinE = sin(r_elev);
        float cosA = cos(r_azim), sinA = sin(r_azim);
        up.x = -cosA * sinT + sinA * sinE * cosT;
        up.y = cosE * cosT;
        up.z = sinA * sinT + cosA * sinE * cosT;
        
        Vector3D targetPos = {target->object->position.x, target->object->position.y,target->object->position.z };
        camera->SetPosition(&camPos);
        camera->lookAt(&targetPos, &up);
    } break;
    case View::REAL:
    case View::CONTROLLER_LOOK:
    default: {
        Vector3D pos = {this->new_position.x, this->new_position.y + this->eye_y, this->new_position.z};
        camera->SetPosition(&pos);
        camera->resetRotate();

        camera->rotate(-this->pilote_lookat.y * ((float)M_PI / 180.0f), 0.0f, 0.0f);
        camera->rotate(0.0f, this->pilote_lookat.x * ((float)M_PI / 180.0f), 0.0f);

        camera->rotate(
            -tenthOfDegreeToRad(this->player_plane->elevationf),
            -tenthOfDegreeToRad(this->player_plane->azimuthf),
            -tenthOfDegreeToRad(this->player_plane->twist)
        );
    } break;
    }
    this->afterCameraPlaced();
    if (this->virtual_cockpit != nullptr) {
        // The instruments are updated once per frame, even when the cockpit is rendered for each VR eye.
        this->virtual_cockpit->beginFrame();
    }

    auto renderScene = [&](int32_t viewportW, int32_t viewportH, float projVerticalOffset, bool forceVirtualCockpit) {
        Renderer.bindCameraProjectionAndViewViewport(viewportW, viewportH, projVerticalOffset);
        Renderer.renderWorldSolid(area, this->world_lod, 400);

        if (this->show_bbox) {
            for (auto rrarea: this->current_mission->mission->mission_data.areas) {
                Renderer.renderLineCube(rrarea->position, rrarea->AreaWidth);
            }
        }

        for (auto actor: this->current_mission->actors) {
            if (actor->is_hidden) {
                continue;
            }
            if (actor->plane != nullptr) {
                if (actor->plane != this->player_plane) {
                    Vector3D distance = {
                        actor->plane->x - this->player_plane->x,
                        actor->plane->y - this->player_plane->y,
                        actor->plane->z - this->player_plane->z
                    };
                    if (distance.Length() > RENDER_DISTANCE) {
                        continue; // Skip rendering if the plane is too far away
                    }
                    if (this->show_bbox) {
                        actor->plane->renderPlaneLined();
                        BoudingBox *bb = actor->plane->object->entity->GetBoudingBpx();
                        Vector3D position = {actor->plane->x, actor->plane->y, actor->plane->z};
                        Vector3D orientation = {
                            actor->plane->azimuthf/10.0f + 90,
                            actor->plane->elevationf/10.0f,
                            -actor->plane->twist/10.0f
                        };
                        for (auto vertex: actor->plane->object->entity->vertices) {
                            if (vertex.x == bb->min.x) {
                                Renderer.drawPoint(vertex, {1.0f,0.0f,0.0f}, position, orientation);
                            }
                            if (vertex.x == bb->max.x) {
                                Renderer.drawPoint(vertex, {0.0f,1.0f,0.0f}, position, orientation);
                            }
                            if (vertex.z == bb->min.z) {
                                Renderer.drawPoint(vertex, {1.0f,0.0f,0.0f}, position, orientation);
                            }
                            if (vertex.z == bb->max.z) {
                                Renderer.drawPoint(vertex, {0.0f,1.0f,0.0f}, position, orientation);
                            }
                        }
                        Renderer.renderBBox(position, bb->min, bb->max);
                    } else {
                        actor->plane->Render();
                        this->afterPlaneRendered(actor->plane, Vector3D(actor->plane->x, actor->plane->y, actor->plane->z), actor->plane->getThrust());
                    }
                }
            } else if (actor->object->entity != nullptr) {
                Vector3D actor_position = {actor->object->position.x, actor->object->position.y, actor->object->position.z};
                Vector3D actor_orientation = {(360.0f - static_cast<float>(actor->object->azymuth) + 90.0f), static_cast<float>(actor->object->pitch), -static_cast<float>(actor->object->roll)};
                Vector3D distance = {
                    actor_position.x - this->player_plane->x,
                    actor_position.y - this->player_plane->y,
                    actor_position.z - this->player_plane->z
                };
                if (distance.Length() > RENDER_DISTANCE) {
                    continue; // Skip rendering if the object is too far away
                }
                Renderer.drawModel(actor->object->entity, Renderer.lodLevel, actor_position, actor_orientation);
                if (actor->smoke != nullptr) {
                    actor->smoke->render(Renderer.camera.getPosition());
                }
                if (this->show_bbox) {
                    if (actor->aiming_vector.x != 0.0f || actor->aiming_vector.y != 0.0f || actor->aiming_vector.z != 0.0f) {
                        Vector3D aim_pos = {actor->aiming_vector.x, actor->aiming_vector.y, actor->aiming_vector.z};
                        Renderer.drawLine(actor_position, aim_pos, {1.0f, 0.0f, 0.0f});
                    }
                }
                for (auto weapons : actor->weapons_shooted) {
                    if (weapons->alive) {
                        weapons->Render();
                    }
                }
                if (this->show_bbox) {
                    BoudingBox *bb = actor->object->entity->GetBoudingBpx();
                    Vector3D position = {actor->object->position.x, actor->object->position.y, actor->object->position.z};
                    Renderer.renderBBox(position, bb->min, bb->max);
                }
            }
        }

        for (auto expl: this->current_mission->explosions) {
            if (expl->is_finished) {
                // Remove explosion when finished
                this->current_mission->explosions.erase(
                    std::remove_if(
                        this->current_mission->explosions.begin(),
                        this->current_mission->explosions.end(),
                        [](const auto& expl) { return expl->is_finished; }
                    ),
                    this->current_mission->explosions.end());
                continue;
            }
            expl->render();
        }

        this->cockpit->cam = camera;

        if (this->show_bbox) {
            // debug markers: 10 m ahead of the camera, and the gun's predicted impact point
            Vector3D centerPoint = camera->getPosition() + camera->getForward() * 10.0f;
            Renderer.drawPoint(centerPoint, {0.0f, 1.0f, 0.0f}, {0,0,0}, {0.0f, 0.0f, 0.0f});
            Renderer.drawPoint(this->cockpit->targetImpactPointWorld, {0.0f, 1.0f, 1.0f}, {0,0,0}, {0.0f, 0.0f, 0.0f});
        }
        this->player_plane->RenderSimulatedObject();
        for (auto objs: this->simulated_objects) {
            if (objs->alive) {
                objs->Render();
            }
        }
        this->current_mission->renderEjections();
        switch (this->camera_mode) {
        case View::CAM_DIRECTOR:
        case View::MISSILE_CAM:
        case View::TARGET:
        case View::OBJECT:
        case View::AUTO_PILOT:
        case View::CRASH_VIEW_P3:
        case View::FOLLOW:
            if (!this->show_bbox) {
                this->player_plane->Render();
                this->afterPlaneRendered(this->player_plane, Vector3D(this->player_plane->x, this->player_plane->y, this->player_plane->z), this->player_plane->getThrust());
            } else {
                this->player_plane->renderPlaneLined();
            }
            break;
        case View::FRONT:
            if (!forceVirtualCockpit) {
                this->afterCockpitSceneRendered();
                if (this->zoom_cockpit) {
                    this->cockpit->Render(CockpitFace::CP_BIG);
                } else {
                    this->cockpit->Render(CockpitFace::CP_FRONT);
                }
                break;
            }
        case View::RIGHT:
            if (!forceVirtualCockpit) {
                this->afterCockpitSceneRendered();
                this->cockpit->Render(CockpitFace::CP_RIGHT);
                break;    
            }
        case View::LEFT:
            if (!forceVirtualCockpit) {
                this->afterCockpitSceneRendered();
                this->cockpit->Render(CockpitFace::CP_LEFT);
                break;
            }
        case View::REAR:
            if (!forceVirtualCockpit) {
                this->afterCockpitSceneRendered();
                this->cockpit->Render(CockpitFace::CP_REAR);
                break;
            }
        case View::CRASH_VIEW_P1:
            if (!forceVirtualCockpit) {
                if (this->cockpit->RenderCrashAnimationP1()) {
                    this->camera_mode = View::CRASH_VIEW_P2;
                    this->cockpit->frame = 0;
                }
                break;
            }
        case View::CRASH_VIEW_P2:
            if (!forceVirtualCockpit) {
                if (this->cockpit->RenderCrashAnimationP2()) {
                    this->camera_mode = View::CRASH_VIEW_P3;
                }
                break;
            }
        case View::EJECT_VIEW_P1:
            if (!forceVirtualCockpit) {
                if (this->cockpit->RenderEjectionAnimation()) {
                    this->camera_mode = View::EJECT_VIEW_P2;
                }
                break;
            }
        case View::EYE_ON_TARGET:
        case View::REAL:
        case View::CONTROLLER_LOOK:
            this->renderVirtualCockpit();
            break;
        case View::EJECT_VIEW_P2:
        case View::EJECT_VIEW_P3:
            this->player_plane->Render();
            this->afterPlaneRendered(this->player_plane, Vector3D(this->player_plane->x, this->player_plane->y, this->player_plane->z), this->player_plane->getThrust());
            break;
        
        }
    };

    // VR stéréo: rendu par oeil + cockpit VR uniquement.
    bool vrShouldRender = false;
    const uint32_t eyeCount = Screen ? Screen->vrStereoEyeCount() : 0;
    if (eyeCount >= 2 && Screen->vrPrepareStereoFrame(vrShouldRender)) {
        if (!vrShouldRender) {
            Screen->vrEndStereoFrame();
            return;
        }

        const float metersToWorld = 1.0f;
        const float zNear = 1.5f;
        const float zFar = (float)(BLOCK_WIDTH * BLOCK_PER_MAP_SIDE * 4);

        const Point3D camPos = camera->getPosition();
        Quaternion camOri = camera->getOrientation();
        // Camera::orientation encode la rotation de vue (world->camera).
        // Pour OpenXR, on a besoin d'un repère "local" (cockpit) vers le monde.
        // Donc on prend l'inverse de la rotation (transpose pour une rotation pure).
        Matrix worldFromLocal = camOri.ToMatrix();
        worldFromLocal.Transpose();
        worldFromLocal.v[3][0] = camPos.x;
        worldFromLocal.v[3][1] = camPos.y;
        worldFromLocal.v[3][2] = camPos.z;
        worldFromLocal.v[3][3] = 1.0f;

        for (uint32_t eye = 0; eye < eyeCount; ++eye) {
            VRStereoEyeRenderInfo eyeInfo;
            if (!Screen->vrBeginStereoEye(eye, worldFromLocal, metersToWorld, zNear, zFar, eyeInfo)) {
                continue;
            }
            camera->setCustomMatrices(eyeInfo.projection, eyeInfo.view);
            this->cockpit->is_3d_cockpit = true;
            renderScene(eyeInfo.width, eyeInfo.height, 0.0f, true);

			if (this->cockpit && this->cockpit->target) {
				drawTargetSquareOverlay(
					eyeInfo.width,
					eyeInfo.height,
					eyeInfo.projection,
					eyeInfo.view,
					this->cockpit->target->position);
			}
        }

        camera->clearCustomMatrices();
        Screen->vrEndStereoFrame();
        return;
    }

    Renderer.projOffsetX = this->proj_offset_x;
    renderScene(Renderer.width, Renderer.height, this->proj_offset_y, false);
    Renderer.projOffsetX = 0.0f;
    this->afterFrameRendered();
    this->renderGEffects();
    if (this->flight_options != nullptr && this->flight_options->is_open) {
        this->renderFlightOptions();
    } else if (this->pause_simu && this->cockpit != nullptr) {
        this->renderPauseBox();
    } else {
        this->renderViewLabel();
    }
}

// sub_14795 in the outside views: the cockpit text ("Chase Plane"...) as a plaque at the bottom of the view. The
// cockpit views show it in their own message bar (SCCockpit::RenderCommMessages).
void SCStrike::renderViewLabel() {
    if (this->cockpit == nullptr || this->current_mission == nullptr || !this->current_mission->cockpit_text_active) {
        return;
    }
    bool outside = this->camera_mode == View::CAM_DIRECTOR || this->camera_mode == View::FOLLOW ||
                   this->camera_mode == View::MISSILE_CAM || this->camera_mode == View::OBJECT;
    if (!outside) {
        return;
    }
    bool upscale = VGA.upscale;
    bool wide_screen = VGA.wide_screen;
    VGA.upscale = false;
    VGA.wide_screen = false;
    VGA.activate();
    VGA.setPalette(&this->cockpit->palette);
    FrameBuffer *fb = VGA.getFrameBuffer();
    fb->clear();
    this->cockpit->RenderViewLabel(fb, this->current_mission->cockpit_text);
    VGA.vSync();
    VGA.upscale = upscale;
    VGA.wide_screen = wide_screen;
}

// Alt+P (sub_4FBF1): "game paused" over the frozen view, in every view (drawn into the view buffer word_70E62)
void SCStrike::renderPauseBox() {
    bool upscale = VGA.upscale;
    bool wide_screen = VGA.wide_screen;
    VGA.upscale = false;
    VGA.wide_screen = false;
    VGA.activate();
    VGA.setPalette(&this->cockpit->palette);
    FrameBuffer *fb = VGA.getFrameBuffer();
    fb->clear();
    this->cockpit->RenderPauseBox(fb);
    VGA.vSync();
    VGA.upscale = upscale;
    VGA.wide_screen = wide_screen;
}

// ALT+O (Input_AltKeyCommands_26F7E) : effets sonores coupés (SoundFX_StopAll_5AA95), vol figé, curseur des menus.
void SCStrike::applyGameOptions() {
    if (this->current_mission != nullptr) {
        // sub_12FC9 rescales the enemy skills from word_7235F, so a new difficulty acts at once
        this->current_mission->difficulty = SCGameOptions::difficulty();
        this->current_mission->applyDifficulty();
        this->current_mission->applyAudioOptions();
    }
    if (this->player_plane != nullptr) {
        this->player_plane->infinite_ammo = SCGameOptions::get(SCGameOptions::UNLIMITED_AMMO);
        this->player_plane->show_stores = SCGameOptions::get(SCGameOptions::SHOW_WEAPONS);
        SCJetpPlane *jet = dynamic_cast<SCJetpPlane *>(this->player_plane);
        if (jet != nullptr) {
            jet->setRealisticStall(SCGameOptions::get(SCGameOptions::STALLS));
            // be7e:1474: REALISTIC changed -> the player's dynamics object is loaded again (the AI's keep theirs)
            bool realistic = SCGameOptions::get(SCGameOptions::REALISTIC_FLIGHT);
            RSEntity *entity = this->player_plane->object != nullptr ? this->player_plane->object->entity : nullptr;
            if (entity != nullptr && realistic != entity->realistic_dynamics && this->current_mission != nullptr &&
                this->current_mission->player != nullptr && this->current_mission->player->object != nullptr) {
                this->current_mission->loadEntityDynamics(entity,
                                                          this->current_mission->player->object->member_name,
                                                          realistic);
                jet->reloadDynamics();
            }
        }
    }
}

void SCStrike::openFlightOptions(bool exit_confirm) {
    if (this->flight_options == nullptr) {
        this->flight_options = new SCFlightOptions();
        this->flight_options->init();
        this->flight_options->on_options_changed = [this]() { this->applyGameOptions(); };
    }
    this->flight_options->area = this->area;
    this->options_pause_before = this->pause_simu;
    this->options_mouse_before = Game->direct_mouse_control;
    this->pause_simu = true;
    Game->direct_mouse_control = false;
    Mixer.stopSound();
    Mixer.stopSound(5);
    Mixer.stopAllSoundFx();
    if (exit_confirm) {
        this->flight_options->openExitConfirm();
        if (!this->flight_options->is_open) {
            this->closeFlightOptions();
        }
    } else {
        this->flight_options->open();
    }
}

void SCStrike::closeFlightOptions() {
    this->pause_simu = this->options_pause_before;
    Game->direct_mouse_control = this->options_mouse_before;
}

// Options_DrawPanel_8FA4C : le panneau par-dessus l'image du vol, comme le cockpit 2D (zones à 255 transparentes).
void SCStrike::renderFlightOptions() {
    bool upscale = VGA.upscale;
    bool wide_screen = VGA.wide_screen;
    VGA.upscale = false;
    VGA.wide_screen = false;
    VGA.activate();
    VGA.setPalette(&this->cockpit->palette);
    FrameBuffer *fb = VGA.getFrameBuffer();
    fb->clear();
    this->flight_options->checkButtons();
    this->flight_options->draw(fb);
    this->flight_options->applyPending();
    if (!this->flight_options->is_open) {
        this->closeFlightOptions();
        int choice = this->flight_options->exit_choice;
        this->flight_options->exit_choice = 0;
        if (choice == SCFlightOptions::EXIT_TO_DOS) {
            Game->terminate("Alt+X: exit to DOS.");
        } else if (choice != 0) {
            this->endFlightFromDialog(choice);
        }
    }
    Mouse.draw();
    VGA.vSync();
    VGA.upscale = upscale;
    VGA.wide_screen = wide_screen;
}

// Takes the switches of the ESC menu (GameSettings) that act inside a flight and the bound joystick axes.
void SCStrike::afterInput() {
    const gamemenu::GameSettings &s = gamemenu::GameSettings::get();
    this->engine_channel_volume = s.engineVolume;
    // only when the switch changes, so the I key still toggles it during a flight
    if (this->player_plane != nullptr && this->appliedInfiniteAmmo != (s.infiniteAmmo ? 1 : 0)) {
        this->player_plane->infinite_ammo = s.infiniteAmmo;
        this->appliedInfiniteAmmo = s.infiniteAmmo ? 1 : 0;
    }
    const bool setupOpen = this->flight_options != nullptr && this->flight_options->is_open;
    if (!setupOpen) {
        this->applyJoystickAxes();
    }
}

// Runs after SCStrike::checkKeyboard, so an axis that moves wins over the keys of the same frame.
void SCStrike::applyJoystickAxes() {
    SCPlane *plane = this->player_plane;
    if (plane == nullptr || plane->crached || plane->ejected || this->autopilot || this->camera_mode == View::AUTO_PILOT) {
        return;
    }
    float lever = 0.0f;
    if (gamemenu::GameSettings::get().throttleLever(lever)) {
        // lever 0..1 -> 10 (idle, like the idle key) .. 100 (full afterburner); only when it moves, so the keys still work
        if (std::fabs(lever - this->lastThrottleAxis) > 0.01f) {
            this->lastThrottleAxis = lever;
            const int target = (std::min)(100, (std::max)(10, (int)std::lround(10.0f + lever * 90.0f)));
            const int old = plane->GetThrottle();
            if (target != old) {
                if (old == 0 || (old < 60) != (target < 60)) {
                    this->setThrottlePreset(target); // also switches the engine sound (military / afterburner)
                } else {
                    plane->SetThrottle(target);
                }
            }
        }
    }
    const float rudder = m_keyboard->getActionValue(gamemenu::ACTION_RUDDER_AXIS);
    if (std::fabs(rudder) > 0.05f) {
        plane->rudder = rudder * 10.0f;
    }
    if (gamemenu::GameSettings::get().invertPitchAxis) {
        const float ly = m_keyboard->getActionValue(CreateAction(InputAction::SIM_START, SimActionOfst::CONTROLLER_STICK_LEFT_Y));
        if (std::fabs(ly) > 0.1f) {
            plane->control_stick_y = static_cast<int>(ly * (Screen->height / 2.5f));
        }
    }
}
