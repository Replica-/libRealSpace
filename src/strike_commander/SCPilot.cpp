//
//  SCPilot.cpp
//  libRealSpace
//
//  Created by Rémi LEONARD on 23/09/2024.
//  Copyright (c) 2014 Fabien Sanglard. All rights reserved.
//
#include <algorithm>
#include "precomp.h"
#include "../engine/gametimer.h"
#include "SCMissionEvent.h"
#include "SCAIBrain.h"
#include "SCJetpPlane.h"

SCPilot::SCPilot() {
    target_speed = 0;
    target_climb = 0;
    target_azimut = 0;
}

SCPilot::~SCPilot() {}

void SCPilot::SetGuidanceDirection(Vector3D direction) {
    this->attitude_mode = false;
    this->manual_throttle = -1;
    this->guidance_mode = GUIDANCE_DIRECTION;
    this->guidance_direction = direction;
}

void SCPilot::SetPitchCommand(float pitch_deg, float deadzone_deg) {
    this->attitude_mode = false;
    this->manual_throttle = -1;
    this->guidance_mode = GUIDANCE_PITCH;
    this->guidance_pitch = pitch_deg;
    this->guidance_deadzone = deadzone_deg;
}

void SCPilot::ClearGuidance() {
    this->guidance_mode = GUIDANCE_NONE;
    this->target_speed_ms = 0.0f;
}

void SCPilot::SetAttitudeError(float heading_error_deg, float pitch_error_deg, float deadband_deg) {
    this->guidance_mode = GUIDANCE_NONE;
    this->attitude_mode = true;
    this->attitude_heading_error = heading_error_deg;
    this->attitude_pitch_error = pitch_error_deg;
    this->attitude_deadband = deadband_deg;
}

void SCPilot::SetTargetWaypoint(Vector3D waypoint) {
    this->guidance_mode = GUIDANCE_NONE;
    this->attitude_mode = false;
    this->has_waypoint = true;
    this->target_waypoint = {
        waypoint.x, waypoint.y, waypoint.z
    };
    this->steer_waypoint = waypoint;
    Vector2D weapoint_direction = {
        waypoint.x - plane->x,
        waypoint.z - plane->z
    };
    float az = (atan2f((float)weapoint_direction.y, (float)weapoint_direction.x) * 180.0f / (float)M_PI);
    if (turning) {
        return;
    }
    //turning = true;
    az -= 360.0f;
    az += 90.0f;
    if (az > 360.0f) {
        az -= 360.0f;
    }
    while (az < 0.0f) {
        az += 360.0f;
    }
    this->target_azimut = az*10.0f;
    float ground_y = this->plane->area->getY(waypoint.x, waypoint.z);
    if (waypoint.y < ground_y) {
        waypoint.y = ground_y+1000;
    }
    float ground_level = this->plane->area->getY(this->plane->x, this->plane->z);
    if (this->plane->y < ground_y + 1000) {
        waypoint.y = ground_y + 1000;
    }
    target_climb = (int) waypoint.y;
    if (waypoint.y > plane->y || this->land) {
        
    } else {
        target_climb = (int) plane->y;
    }
}

float SCPilot::calculateMaxTurnRate(float airspeed, float maxG) {
    // Constantes
    const float G = 9.81f;          // Accélération gravitationnelle en m/s²
    const float KNOTS_TO_MS = 0.514444f;  // Facteur de conversion noeuds -> m/s
    
    // Vitesse en m/s
    float speed_ms = airspeed * KNOTS_TO_MS;
    
    // Calcul de l'angle de roulis maximum pour le facteur G donné
    float max_bank_angle_rad = acosf(1.0f / maxG);
    
    // Formule physique du taux de virage maximum (en degrés/seconde)
    float max_turn_rate_deg_sec = (G * tanf(max_bank_angle_rad)) / (M_PI * speed_ms / 180.0f);
    
    // Convertir en unités du jeu (dixièmes de degrés)
    return max_turn_rate_deg_sec * 10.0f;
}



/**
 * Retourne le delta time courant du moteur, avec une valeur de repli
 * cohérente avec la simulation si le timer n'est pas disponible.
 */
float SCPilot::getDeltaTime() {
    float dt = GameTimer::getInstance().getDeltaTime();
    if (dt <= 0.0f) {
        if (this->plane != nullptr && this->plane->tps > 0) {
            dt = 1.0f / this->plane->tps;
        } else {
            dt = 1.0f / 30.0f;
        }
    }
    return dt;
}

/**
 * Calcule l'angle de roulis maximum (en dixiemes de degres) que l'avion
 * peut soutenir pour son facteur de charge maximum.
 * bank = acos(1 / G)
 */
float SCPilot::maxBankForG(float maxG) {
    if (maxG <= 1.0f) {
        return 450.0f;
    }
    float bank_rad = acosf(1.0f / maxG);
    return radToDegree(bank_rad) * 10.0f;
}

/**
 * Gere les gaz pour atteindre la vitesse cible.
 * Rappel : vz est negatif quand l'avion avance, target_speed est negatif aussi.
 */
void SCPilot::controlThrottle() {
    if (this->target_speed_ms > 0.0f) {
        // GOG 13fc:0740 (the behaviours' speed demand 4E85)
        this->gogSpeedHold(this->plane->worldVelocity().Length(), this->target_speed_ms);
        return;
    }
    if (this->plane->forwardSpeedPerTick() > this->target_speed) {
        this->throttle = 100;
    } else {
        this->throttle = this->plane->GetThrottle() - 10;
        if (this->throttle < 0) {
            this->throttle = 0;
        }
    }
}

/**
 * Pilote automatique pilotant l'avion comme un humain : il n'agit QUE sur le
 * manche (control_stick_x / control_stick_y) et sur les gaz. La physique de
 * SCJdynPlane applique ensuite les forces reelles (portance, G, inertie, stall).
 *
 * Trois cascades de boucles :
 *   - lateral  : cap -> inclinaison voulue -> manche gauche/droite
 *   - vertical : altitude -> vitesse verticale voulue -> assiette -> manche cabrer/piquer
 *   - vitesse  : vitesse cible -> gaz
 *
 * La cascade verticale surveille la vitesse verticale reelle (vy) pour anticiper
 * l'inertie et eviter que l'avion n'oscille autour de l'altitude voulue.
 */
void SCPilot::FlyTo() {
    if (this->plane == nullptr) {
        return;
    }
    if (!this->alive) {
        return;
    }

    // Avion detruit : sequence de chute
    if (!this->plane->object->alive) {
        this->disengageAutopilot();
        this->target_speed = 0;
        this->target_climb = 0;
        this->target_azimut = 0;
        this->throttle = 0;
        this->control_stick_x = 0;
        this->control_stick_y = 0;
        this->publishControls();
        PlaneWreckEvent wreckEvent;
        wreckEvent.plane = this->plane;
        MessageBus::getInstance().publish(std::make_unique<PlaneWreckEvent>(wreckEvent));
        this->alive = false;
        return;
    }

    if (this->ground_ops) {
        this->throttle = (float) this->ground_throttle;
        this->control_stick_x = 0.0f;
        this->control_stick_y = this->ground_pitch_stick / 16.0f;
        this->publishControls(true);
        return;
    }
    // the gear is not raised here as soon as the aircraft leaves the ground: the original's take-off raises it at
    // 300 m (phase 2), formation flight and the end of a behaviour raise it too; a jet hopping on the runway with
    // its gear already up failed the touchdown test
    if (this->plane->on_ground && this->target_climb == 0) {
        this->throttle = 0;
        this->publishControls();
        return;
    }

    float dt = this->getDeltaTime();
    if (this->autopilotActive()) {
        this->runAutopilot(dt);
        return;
    }
    // en manoeuvre, le cran de gaz du bloc de commande (+0x1E) garde sa derniere valeur s'il n'est pas reecrit
    if (this->guidance_mode != GUIDANCE_MANUAL) {
        if (this->manual_throttle >= 0) {
            this->throttle = (float) this->manual_throttle;
        } else {
            this->controlThrottle();
        }
    }

    float roll_signed = signedRoll(this->plane->roll);

    // ============ PROTECTION ANTI-STALL (priorite absolue) ============
    if (this->plane->wing_stall > 0 && !this->plane->on_ground) {
        this->throttle = 100;
        this->control_stick_y = 80; // pousser pour reprendre de la vitesse
        // Remettre les ailes a plat (roll_signed -> 0).
        // control_stick_x > 0 fait DIMINUER roll_signed ; amortissement de meme signe que roll_speed.
        float recover_stick = 0.50f * roll_signed + 1.0f * this->plane->roll_speed;
        this->control_stick_x = (std::clamp)((int)recover_stick, -160, 160);
        this->publishControls();
        return;
    }
    if (this->guidance_mode == GUIDANCE_MANUAL) {
        if (this->manual_throttle >= 0) {
            this->throttle = (float) this->manual_throttle;
        }
        this->control_stick_x = this->roll_stick / 16.0f;
        this->control_stick_y = this->pitch_stick / 16.0f;
        this->publishControls(true);
        return;
    }
    if (this->guidance_mode != GUIDANCE_NONE) {
        this->runGuidance(dt);
        return;
    }
    if (!this->attitude_mode && !this->land && !this->plane->on_ground) {
        Vector3D direction;
        if (this->has_waypoint) {
            direction = Vector3D(this->steer_waypoint.x - this->plane->x, (float) this->target_climb - this->plane->y, this->steer_waypoint.z - this->plane->z);
        } else {
            float heading_yaw = tenthOfDegreeToRad(norm3600(3600.0f - this->target_azimut));
            direction = Vector3D(-sinf(heading_yaw) * 5000.0f, (float) this->target_climb - this->plane->y, -cosf(heading_yaw) * 5000.0f);
        }
        this->guidance_direction = direction;
        this->guidance_mode = GUIDANCE_DIRECTION;
        this->runGuidance(dt);
        this->guidance_mode = GUIDANCE_NONE;
        return;
    }

    // ============ LATERAL: cap -> angle de bank -> manche ============
    //
    // Conventions REELLES (verifiees) :
    //   control_stick_x > 0  => roule a DROITE => roll_signed DIMINUE (roll_speed < 0)
    //   control_stick_x < 0  => roule a GAUCHE => roll_signed AUGMENTE (roll_speed > 0)
    //   roll_signed : + = aile gauche basse, - = aile droite basse
    //   cap affiche = 360 - yaw/10  => virer a droite (cap+) <=> yaw diminue
    //
    float target_yaw  = norm3600(3600.0f - this->target_azimut);
    float heading_err = signed1800(target_yaw - this->plane->yaw);
    if (this->attitude_mode) {
        heading_err = -this->attitude_heading_error * 10.0f;
        if (fabsf(heading_err) <= this->attitude_deadband * 10.0f) {
            heading_err = 0.0f;
        }
    }

    float bank_limit = this->maxBankForG(this->plane->object->entity->jdyn->max_g);
    bank_limit = (std::clamp)(bank_limit, 250.0f, 600.0f);
    if (this->actor != nullptr &&
        this->actor->current_command == prog_op::OP_SET_OBJ_DEFEND_TARGET) {
        bank_limit = (std::clamp)(bank_limit * 1.25f, 250.0f, 900.0f);
    }

    // Angle de bank vise (convention roll_signed) : virer a droite => bank NEGATIF.
    const float HEADING_DEADZONE = 15.0f; // 1.5 deg : cap considere atteint

    // --- Serrage du virage : par le ROULIS (le tangage ne sert qu'a l'altitude) ---
    float turn_demand = (std::clamp)((fabsf(heading_err) - HEADING_DEADZONE) / 250.0f, 0.0f, 1.0f);
    float g_scale = this->plane->object->entity->jdyn->max_g / 10.0f;
    float skill   = (this->actor && this->actor->profile) ? (this->actor->profile->ai.atrb.AA / 16.0f) : 0.5f;

    // On incline davantage pour tourner plus fort (la portance sup. part a l'horizontale).
    float extra_bank = 250.0f * turn_demand * g_scale * (0.6f + 0.8f * skill);
    float hard_bank_limit = (std::clamp)(bank_limit + extra_bank, 250.0f, 850.0f);
    float bank_cmd = (std::clamp)(heading_err * 2.5f, -hard_bank_limit, hard_bank_limit);
    if (fabsf(heading_err) < HEADING_DEADZONE) {
        bank_cmd = 0.0f;
    }
    if (bank_cmd < -1.0f) {
        this->turnState = TURN_RIGHT;
    } else if (bank_cmd > 1.0f)  {
        this->turnState = TURN_LEFT;
    } else {
        this->turnState = TURN_NONE;
    }

    // bank_err > 0 => il faut AUGMENTER roll_signed (rouler a gauche) => stick NEGATIF.
    // D'ou le -Kp. Amortissement +Kd*roll_speed : un stick de meme signe que roll_speed
    // s'oppose a la rotation (roll_speed < 0 en roulant a droite => freine).
    float bank_err  = bank_cmd - roll_signed;
    float roll_stick = -0.50f * bank_err + 1.0f * this->plane->roll_speed;
    this->control_stick_x = (std::clamp)((int)roll_stick, -160, 160);

    // ============ VERTICAL: altitude -> vario -> assiette -> manche (inchange) ============
    const float pitch_stick_sign = 1.0f;
    float lead_time  = 0.70f;
    float lead_ticks = (std::clamp)(lead_time / dt, 4.0f, 24.0f);

    float predicted_y = this->plane->y + this->plane->vy * lead_ticks;
    float alt_err     = (float)this->target_climb - predicted_y;

    float vario_cmd = (std::clamp)(alt_err * 0.08f, -150.0f, 200.0f);
    float vario_err = vario_cmd - this->plane->vy;

    // Feed-forward de facteur de charge : tirer juste ce qu'il faut pour tenir
    // l'altitude a l'inclinaison courante => pas de montee parasite.
    float bank_rad       = tenthOfDegreeToRad(fabsf(roll_signed));
    float load_factor_ff = 1.0f / (std::max)(0.20f, cosf(bank_rad)) - 1.0f;
    float pitch_cmd = 1.35f * vario_err + load_factor_ff * 120.0f;
    pitch_cmd = (std::clamp)(pitch_cmd, -220.0f, 320.0f);
    if (this->attitude_mode) {
        float pitch_error = this->attitude_pitch_error * 10.0f;
        if (fabsf(pitch_error) <= this->attitude_deadband * 10.0f) {
            pitch_error = 0.0f;
        }
        pitch_cmd = (std::clamp)(this->plane->pitch + pitch_error, -450.0f, 450.0f) + load_factor_ff * 120.0f;
    }
    
    float pitch_err = pitch_cmd - this->plane->pitch;
    float desired_pitch_speed = 0.6f * pitch_err - 2.00f * this->plane->pitch_speed;

    float pitch_stick = pitch_stick_sign * desired_pitch_speed * 3.0f;
    this->control_stick_y = (std::clamp)((int)pitch_stick, -160, 160);

    this->publishControls();
}
void SCPilot::publishControls(bool normalized) {
    PlaneControlEvent planeControlEvent;
    planeControlEvent.normalized_stick = normalized;
    planeControlEvent.plane = this->plane;
    planeControlEvent.control_stick_x = this->control_stick_x;
    planeControlEvent.control_stick_y = this->control_stick_y;
    planeControlEvent.throttle = this->throttle;
    planeControlEvent.flaps = this->flap;
    // GOG's speed brake comes in the tick the speed hold does not run (13fc:002b's toggle, see gog_brake)
    if (this->gog_brake && !this->gog_speed_ran) {
        this->gog_brake = false;
        this->spoilers = 0;
    }
    this->gog_speed_ran = false;
    planeControlEvent.spoilers = this->spoilers;
    planeControlEvent.rudder = this->rudder_stick / 16.0f * 10.0f;  // the plane's rudder is +-10 full
    this->rudder_stick = 0.0f;  // 13fc:002b zeroes it every tick; only 04eb sets it again
    planeControlEvent.wheel = this->gear;
    // debug: SC_PILOTLOG=NAME prints that pilot's controls and attitude about once a second (every
    // SC_PILOTLOG_EVERY ticks, default 25)
    static const char *pilot_log = std::getenv("SC_PILOTLOG");
    static const int pilot_log_every =
        std::getenv("SC_PILOTLOG_EVERY") != nullptr ? (std::max)(1, std::atoi(std::getenv("SC_PILOTLOG_EVERY"))) : 25;
    if (pilot_log != nullptr && this->plane != nullptr && this->plane->pilot != nullptr && this->plane->pilot->actor_name == pilot_log) {
        static int pilot_log_tick = 0;
        if (pilot_log_tick++ % pilot_log_every == 0) {
            printf("PILOT %s#%d stick x %.2f y %.2f rudder %.1f throttle %d bank %.1f pitch %.1f speed %.0f alt %.0f "
                   "roll_rate %.1f pitch_rate %.1f\n",
                   pilot_log, this->plane->pilot->actor_id, this->control_stick_x, this->control_stick_y,
                   planeControlEvent.rudder, this->throttle, this->bankAngle(), this->nosePitch(),
                   this->plane->worldVelocity().Length(), this->plane->y, this->plane->roll_speed,
                   this->plane->pitch_speed);
        }
    }
    MessageBus::getInstance().publish(std::make_unique<PlaneControlEvent>(planeControlEvent));
}
void SCPilot::Fire(uint16_t weapon_mask, SCMissionActors *target) {
    // sub_8D30: the trigger on a store other than the gun (mask 800h) at the player raises byte_6E4C0. GOG has no
    // such flag: its counterparts (DS:1645h, and DS:509Ch that its 11h call and camera auto-switch test) have no
    // writer and stayed 0 live (MISN-1A, MISN-8A, `flag_watch.py`), so only the listing's AI raises it.
    if (std::getenv("SC_LISTING_COMBAT") != nullptr && (weapon_mask & 0x800) == 0 && target != nullptr &&
        this->actor != nullptr && this->actor->mission != nullptr &&
        target == this->actor->mission->player) {
        this->actor->mission->fired_at_player = true;
    }
    for (size_t hardpoint = 0; hardpoint < this->plane->weaps_load.size(); hardpoint++) {
        SCWeaponLoadoutHardPoint *weap = this->plane->weaps_load[hardpoint];
        if (weap == nullptr || weap->nb_weap <= 0) {
            continue;
        }
        int weapon_id = weap->objct->wdat->weapon_id;
        if (weapon_id >= 1 && ((1 << (weapon_id - 1)) & weapon_mask) != 0) {
            PlaneFireEvent fireEvent;
            fireEvent.plane = this->plane;
            fireEvent.hardpoint = (int) hardpoint;
            fireEvent.target = target;
            fireEvent.mission = this->actor->mission;
            MessageBus::getInstance().publish(std::make_unique<PlaneFireEvent>(fireEvent));
            return;
        }
    }
}

void SCPilot::engageAutopilot(Vector3D target_point, Vector3D desired_velocity) {
    this->setAutopilotTarget(target_point, desired_velocity);
    this->autopilot_state = 0;
    this->autopilot_reached = false;
    float dt = this->getDeltaTime();
    this->autopilot_world_velocity = this->plane->worldVelocity();
    this->autopilot_hspeed = sqrtf(this->autopilot_world_velocity.x * this->autopilot_world_velocity.x + this->autopilot_world_velocity.z * this->autopilot_world_velocity.z);
}

void SCPilot::setAutopilotTarget(Vector3D target_point, Vector3D desired_velocity) {
    this->autopilot_point = target_point;
    this->autopilot_velocity = desired_velocity;
    this->autopilot_reached = false;
    this->target_waypoint = target_point;
}

void SCPilot::disengageAutopilot() {
    if (this->autopilot_state < 0) {
        return;
    }
    this->autopilot_state = -1;
    this->autopilot_reached = false;
    PlaneKinematicEvent event;
    event.plane = this->plane;
    event.engaged = false;
    MessageBus::getInstance().publish(std::make_unique<PlaneKinematicEvent>(event));
}

void SCPilot::runAutopilot(float dt) {
    // sub_49C2E works in the original's axes: x east, y north, headings clockwise from north. The remake's z points
    // south and Vector3D::Azimuth() turns the other way, so the original's formulas copied as they are flew the mirror
    // image of its path. Here every input is taken into the original's frame (z -> north = -z), the original algorithm
    // runs unchanged, and the heading comes back as remake heading = 180 - compass heading. Checked in MISN-1A: given
    // the target the original's Stern steers to after take-off (read from its RAM), the remake now turns the same way,
    // settles on the same heading within 1 degree and levels off within 15 m of it.
    auto north = [](Vector3D v) { return Vector3D(v.x, v.y, -v.z); };
    Vector3D P = north(this->autopilot_point);
    Vector3D W = north(this->autopilot_velocity);
    Vector3D own = north(Vector3D(this->plane->x, this->plane->y, this->plane->z));
    float w_length = sqrtf(W.x * W.x + W.z * W.z);
    float w_heading = W.Azimuth();
    float R = w_length * 180.0f / (20.0f * (float) M_PI);
    float r = R - w_length * dt;
    // centres P -/+ (Wy, -Wx) r: P - perp on the left of W (state 1, left turns), P + perp on its right
    Vector3D perp(W.z / w_length * r, 0.0f, -W.x / w_length * r);
    Vector3D right_center = P + perp;
    Vector3D left_center = P - perp;
    float d_left = sqrtf((left_center.x - own.x) * (left_center.x - own.x) + (left_center.z - own.z) * (left_center.z - own.z));
    float d_right = sqrtf((right_center.x - own.x) * (right_center.x - own.x) + (right_center.z - own.z) * (right_center.z - own.z));
    if (this->autopilot_state == 0) {
        this->autopilot_state = ((d_left < d_right && d_left > r) || d_right < r) ? 1 : 2;
    }
    Vector3D center = this->autopilot_state == 1 ? left_center : right_center;
    float d = this->autopilot_state == 1 ? d_left : d_right;

    float nose_heading = north(this->plane->forward).Azimuth();
    float error = 0.0f;
    if (d < R) {
        error = 0.0f;
    } else if (d < R + w_length * dt) {
        error = signed180(w_heading - nose_heading);
        if (this->autopilot_state == 1 && error > 0.0f) {
            error -= 360.0f;
        }
        if (this->autopilot_state == 2 && error < 0.0f) {
            error += 360.0f;
        }
    } else {
        float tangent = radToDegree(asinf(R / d));
        float aim = (center - own).Azimuth() + (this->autopilot_state == 1 ? tangent : -tangent);
        error = signed180(signed180(aim) - nose_heading);
    }
    float unclamped = error;
    error = (std::clamp)(error, -20.0f * dt, 20.0f * dt);
    float compass = nose_heading + error;
    // back to the remake's heading (Azimuth of the remake's own vectors)
    float heading = 180.0f - compass;

    Vector3D nose = this->plane->forward;
    float nose_pitch = this->nosePitch();
    Vector3D v = this->autopilot_world_velocity;
    float velocity_elevation = v.Elevation();
    float pitch_gap = velocity_elevation - nose_pitch;
    if (pitch_gap != 0.0f) {
        float f = (std::min)(1.0f, 5.0f * dt / std::fabs(pitch_gap));
        Vector3D level(nose.x, 0.0f, nose.z);
        level.Normalize();
        nose = nose + (level - nose) * f;
        nose.Normalize();
        nose_pitch = nose.Elevation();
    }

    float roll_deg = signed180(this->plane->roll / 10.0f);
    // the bank follows the turn as the remake measures it (a clockwise turn lowers the remake heading)
    float roll_target = std::fabs(unclamped) > 10.0f ? (error < 0.0f ? 10.0f : -10.0f) : 0.0f;
    float roll_step = this->plane->object->entity->jdyn->max_turn_rate_dps * dt;
    roll_deg += (std::clamp)(roll_target - roll_deg, -roll_step, roll_step);

    float floor = this->actor->mission->aiGroundHeight(this->plane->position) + 250.0f;
    float target_y = P.y;
    if (target_y < floor) {
        target_y = own.y < floor ? floor : own.y;
    }
    float vertical_speed = (std::clamp)(target_y - own.y, -50.0f, 50.0f);

    float speed_gap = w_length - this->autopilot_hspeed;
    if (std::fabs(speed_gap) < 25.0f * dt) {
        this->autopilot_hspeed = w_length;
    } else {
        this->autopilot_hspeed += speed_gap > 0.0f ? 25.0f * dt : -25.0f * dt;
    }

    Vector3D horizontal(sinf(degreeToRad(heading)), 0.0f, cosf(degreeToRad(heading)));
    this->autopilot_world_velocity = horizontal * this->autopilot_hspeed + Vector3D(0.0f, vertical_speed, 0.0f);

    float reach_distance = 20.0f * w_length * (std::max)(dt, 0.2f);
    this->autopilot_reached = std::fabs(signed180(w_heading - compass)) < 5.0f && (P - own).Length() < reach_distance;

    PlaneKinematicEvent event;
    event.plane = this->plane;
    event.engaged = true;
    event.velocity = this->autopilot_world_velocity;
    event.yaw = norm3600((heading - 180.0f) * 10.0f);
    event.pitch = nose_pitch * 10.0f;
    event.roll = norm3600(roll_deg * 10.0f);
    MessageBus::getInstance().publish(std::make_unique<PlaneKinematicEvent>(event));
}

float SCPilot::bankAngle() {
    return -signedRoll(this->plane->roll) / 10.0f;
}

// GOG's AI controller reads the bank (13fc:013a -> 4E8B) with 611e:2bb9 on the object's 24.8 rows (east-north-up,
// 256 = 1; span, nose, up): w = (nose.y, -nose.x, 0), the horizontal right of the nose; x = (up . w) >> 8 (floored)
// x 256 / |w| (truncated; |w| a floored square root), an index in 1/256; bank = 90 - acos(x) from a word table of
// 257 entries (67B7:0169, 50b1:0154 / 6415:01cf: 0 past |x| > 1, 180 - entry for x < 0), mirrored to 180 - bank /
// -180 - bank when up.z < 0; the controller wraps it to +-180 and keeps whole degrees (the 24.8 value >> 8). Near
// 90 deg the index steps through few entries (90 - acos gives 82.8, 84.9, 90, then 95.1 mirrored), so the bank
// read live jumps 81 -> 97 and 97 -> 79 as the aircraft rolls through it (out/m5c/ctl2.txt). The bank hold then
// ends its full stick on the way back sooner and at a lower roll rate, and MISN-5C's Mirage settles on its third
// swing; read with the remake's continuous angle it overshot past the 30 deg band every time and hunted.
int SCPilot::gogBank() {
    static int32_t acos_table[257];
    static bool built = false;
    if (!built) {
        // floor(acos(i / 256) in 24.8 degrees), and five entries one higher in GOG's table (read from the EXE)
        for (int i = 0; i <= 256; i++) {
            acos_table[i] = (int32_t) floor(acos(i / 256.0) * 180.0 / M_PI * 256.0);
        }
        for (int i : {62, 88, 133, 145, 241}) {
            acos_table[i] += 1;
        }
        built = true;
    }
    Matrix m = this->plane->ptw;
    // GOG turns the attitude and runs the controller once a frame; the remake runs the controller every 10/256 s tick
    // and turns the attitude once an original frame (22.5 a second, SCJetpPlane::gogRotate) with the roll of the ticks
    // in between summed up. One tick in eight the controller read the bank one tick old: rolling at 270 deg/s it saw
    // 38, 38, 58 and took the stick off 10 deg late, so the bank hold swung -10 <-> 126 for seconds around a bank
    // target of 50 and hardly pulled (MISN-1A's STERN dived into the ground, GAPS item 69). The bank is read with the
    // roll already flown in this frame.
    SCJetpPlane *jet = dynamic_cast<SCJetpPlane *>(this->plane);
    if (jet != nullptr && jet->pendingGogRoll() != 0.0f) {
        m.rotateM(degreeToRad(jet->pendingGogRoll()), 0, 0, 1);
    }
    // the remake's rows in GOG's world (x, -z, y): nose = -row 2, up = row 1
    int32_t nose_x = (int32_t) lroundf(-m.v[2][0] * 256.0f);
    int32_t nose_y = (int32_t) lroundf(m.v[2][2] * 256.0f);
    int32_t up_x = (int32_t) lroundf(m.v[1][0] * 256.0f);
    int32_t up_y = (int32_t) lroundf(-m.v[1][2] * 256.0f);
    int32_t up_z = (int32_t) lroundf(m.v[1][1] * 256.0f);
    int64_t wx = nose_y, wy = -nose_x;
    int64_t dot = (wx * up_x + wy * up_y) >> 8;  // arithmetic shift: floor, as shrd
    int64_t len = (int64_t) floor(sqrt((double) (wx * wx + wy * wy)));
    int32_t a = 0;
    if (len != 0) {
        int64_t x = (dot * 256) / len;  // idiv truncates
        if (x >= -256 && x <= 256) {
            a = x >= 0 ? acos_table[x] : 180 * 256 - acos_table[-x];
        }
    }
    int32_t bank = 90 * 256 - a;
    if (len == 0) {
        bank = 90 * 256;
    }
    if (up_z < 0) {
        if (bank > 0) {
            bank = 180 * 256 - bank;
        } else if (bank < 0) {
            bank = -180 * 256 - bank;
        }
    }
    if (bank > 180 * 256) {
        bank -= 360 * 256;
    } else if (bank < -180 * 256) {
        bank += 360 * 256;
    }
    return bank >> 8;
}

float SCPilot::nosePitch() {
    return radToDegree(asinf(std::clamp(this->plane->forward.y, -1.0f, 1.0f)));
}

void SCPilot::runGuidance(float dt) {
    this->roll_stick = 0.0f;
    this->pitch_stick = 0.0f;
    if (this->guidance_mode == GUIDANCE_DIRECTION) {
        this->guidanceSolution(this->guidance_direction, dt);
    } else {
        this->pitchToAngle(this->guidance_pitch, this->guidance_deadzone, dt);
    }
    this->control_stick_x = this->roll_stick / 16.0f;
    this->control_stick_y = this->pitch_stick / 16.0f;
    if (++this->guidance_log_counter >= 25) {
        this->guidance_log_counter = 0;
        printf("PILOT %s mode=%d h=%.1f v=%.1f r=%.1f bank=%.1f pitch=%.1f stick_x=%.2f stick_y=%.2f throttle=%.0f\n", this->actor != nullptr ? this->actor->actor_name.c_str() : "?", (int) this->guidance_mode, this->guidance_log_h, this->guidance_log_v, this->guidance_log_r, this->bankAngle(), this->nosePitch(), this->control_stick_x, this->control_stick_y, this->throttle);
    }
    this->publishControls(true);
}

// AI_GuidanceSolution_Major : reference = mon nez (AI_GuidanceCmd_FromOwnPos ; AI_Sensor_WeaponVelocityCache
// renvoie aussi le nez pour le canon et les missiles, loc_42E80 donnant un vecteur nul)
bool SCPilot::guidanceSolution(Vector3D direction, float dt, const Vector3D *reference_dir) {
    Vector3D reference = reference_dir != nullptr ? *reference_dir : this->plane->forward;
    float h = signed180(reference.Azimuth() - direction.Azimuth());
    float p = this->nosePitch();
    float e = std::fabs(h) >= 90.0f ? 0.0f : direction.Elevation();
    float deck = 200.0f;
    float floor = this->plane->groundlevel + deck;
    float altitude = this->plane->y;
    bool corrected = false;
    if (altitude <= floor && e < p) {
        e = (std::min)(80.0f, 80.0f * (floor - altitude) / deck);
        corrected = true;
    } else {
        float m = 0.0f;
        float n = (float) this->plane->object->entity->jdyn->max_g;
        if (n >= 2.0f) {
            float speed = this->plane->worldVelocity().Length();
            float radius = speed * speed / (9.8f * n / 2.0f);
            float above = altitude - floor;
            m = (radius <= 0.0f || above >= radius) ? -90.0f : -radToDegree(acosf((radius - above) / radius));
        }
        if (e < m) {
            e = m;
            corrected = true;
        } else if (p < -45.0f && e < p) {
            e = -45.0f;
            corrected = true;
        } else if (p >= 45.0f && e > p) {
            e = 45.0f;
            corrected = true;
        }
    }
    if (corrected) {
        float horizontal = sqrtf(direction.x * direction.x + direction.z * direction.z);
        direction.y = sinf(degreeToRad(e)) * horizontal;
    }
    float v = signed180(direction.Elevation() - reference.Elevation());
    float bank = this->bankAngle();
    float r = 0.0f;
    if (h >= 90.0f) {
        r = 90.0f - bank - (v > 0.0f ? v : 0.0f);
    } else if (h <= -90.0f) {
        r = -90.0f - bank + (v > 0.0f ? v : 0.0f);
    } else {
        r = this->BearingToRef(direction);
    }
    r = signed180(r);
    this->guidance_log_h = h;
    this->guidance_log_v = v;
    this->guidance_log_r = r;
    // GOG's build steers through its stick controller (13fc:031c) where the listing's build ran sub_702A's decision
    // (combatDecision, kept for reference)
    return this->gogSteer(direction, reference);
}

// ---------------------------------------------------------------------------------------------------------------
// GOG's AI stick controller (read 2026-12-09 in GOG's code, ovr-free segment 13fc). Each AI tick 13fc:002b zeroes
// the stick (+32h pitch, +34h roll, +36h rudder) and sets every target to the current state; the behaviours write a
// wanted direction (4E6B) against the current one (4E77), a pitch / bank target or a speed; 13fc:031c then moves
// the stick in fixed steps chosen by bands of the error, each band filtered by a hysteresis (13fc:025f). Angles are
// whole degrees, speeds m/s. Level tables (pilot +B0h): 4E55 pitch stick 8 / 12 / 16, 4E58 roll stick 8 / 10 / 16,
// 4E5B turn bank 50 / 60 / 70.
namespace {
const int GOG_PITCH_STICK[3] = {8, 12, 16};
const int GOG_ROLL_STICK[3] = {8, 10, 16};
const int GOG_TURN_BANK[3] = {50, 60, 70};

// 13fc:000b
int gogWrap180(int a) {
    if (a < -180) {
        return a + 360;
    }
    if (a > 180) {
        return a - 360;
    }
    return a;
}

// the bands every hold uses: > hi -> 2, > mid -> 4, >= 0 -> 6, > -mid2 -> 5, > -hi2 -> 3, else 1
uint8_t gogBand(int error, int hi, int mid, int low_mid, int low_hi) {
    if (error > hi) {
        return 2;
    }
    if (error > mid) {
        return 4;
    }
    if (error >= 0) {
        return 6;
    }
    if (error > low_mid) {
        return 5;
    }
    if (error > low_hi) {
        return 3;
    }
    return 1;
}

// 13fc:025f: the state kept against the new band. 0, 5, 6 take the band; 1 stays for bands 1 and 3 and goes to 3 on
// band 5; 2 stays for 2 and 4 and goes to 4 on 6; 3 stays for 3 and 5; 4 stays for 4 and 6
uint8_t gogHysteresis(uint8_t state, uint8_t band) {
    switch (state) {
    case 1:
        if (band == 1 || band == 3) {
            return 1;
        }
        return band == 5 ? 3 : band;
    case 2:
        if (band == 2 || band == 4) {
            return 2;
        }
        return band == 6 ? 4 : band;
    case 3:
        return (band == 3 || band == 5) ? 3 : band;
    case 4:
        return (band == 4 || band == 6) ? 4 : band;
    default:
        return band;
    }
}
} // namespace

int SCPilot::pilotLevel() {
    if (this->actor == nullptr || this->actor->brain == nullptr) {
        return 0;
    }
    return (std::clamp)(this->actor->brain->pilotLevel(), 0, 2);
}

// 13fc:0674: bank hold. Error = bank target - bank, bands 30 / 10 / -11 / -31; roll stick -4E58 / +4E58 / -2 / +2 in
// states 1-4, 0 in 5-6.
void SCPilot::gogBankHold(int bank, int bank_target, int level) {
    int error = gogWrap180(bank_target - bank);
    this->gog_bank_state = gogHysteresis(this->gog_bank_state, gogBand(error, 30, 10, -11, -31));
    switch (this->gog_bank_state) {
    case 1:
        this->roll_stick = (float) -GOG_ROLL_STICK[level];
        break;
    case 2:
        this->roll_stick = (float) GOG_ROLL_STICK[level];
        break;
    case 3:
        this->roll_stick = -2.0f;
        break;
    case 4:
        this->roll_stick = 2.0f;
        break;
    default:
        this->roll_stick = 0.0f;
        break;
    }
}

// 13fc:055e: pitch hold. Error = pitch target - pitch, bands 15 / 3 / -4 / -16. State 1 (well below) rolls inverted
// (bank target 180) to pull the nose down, every other state levels the wings (0). Pitch stick: 4E55 in states 1-2,
// -6 in 3, +6 in 4, 0 in 5-6, written once the bank is within 15 deg of its target (or with DS:4EA1 set, which only
// the behaviours set; not ported).
void SCPilot::gogPitchHold(int pitch, int pitch_target, int &bank_target, int bank, int level) {
    int error = pitch_target - pitch;
    this->gog_pitch_state = gogHysteresis(this->gog_pitch_state, gogBand(error, 15, 3, -4, -16));
    bank_target = this->gog_pitch_state == 1 ? 180 : 0;
    int stick = 0;
    switch (this->gog_pitch_state) {
    case 1:
    case 2:
        stick = GOG_PITCH_STICK[level];
        break;
    case 3:
        stick = -6;
        break;
    case 4:
        stick = 6;
        break;
    default:
        stick = 0;
        break;
    }
    this->gogBankHold(bank, bank_target, level);
    if (this->gog_pull) {
        // DS:4EA1 (set by the climb-out, the slow recovery and the missile evasion): the stick is written whatever the
        // bank, and states 1-4 all take 4E55
        this->pitch_stick = this->gog_pitch_state >= 1 && this->gog_pitch_state <= 4 ? (float) GOG_PITCH_STICK[level] : 0.0f;
    } else if (std::abs(gogWrap180(bank_target - bank)) < 15) {
        this->pitch_stick = (float) stick;
    }
}

// 13fc:031c with targets a behaviour wrote itself: the turn angle 4E8F (non-zero: 0373 with the pitch target), else
// the pitch hold 055e when the pitch is off its target, else the bank hold 0674 when the bank is off its target.
// Whole degrees; pull = DS:4EA1.
void SCPilot::CmdGogTargets(int turn_angle, int pitch_target, int bank_target, bool pull) {
    int level = this->pilotLevel();
    int bank = this->gogBank();
    int pitch = (int) floorf(this->nosePitch());
    this->gog_pull = pull;
    if (turn_angle != 0) {
        // gogSteer's angle branch, with a direction of that heading and pitch
        float heading = degreeToRad(this->plane->forward.Azimuth() - (float) turn_angle);
        float elevation = degreeToRad((float) pitch_target + 0.25f);  // floored back to pitch_target by gogSteer
        // Azimuth() = atan2(x, z), Elevation() = atan2(y, horizontal)
        Vector3D direction(cosf(elevation) * sinf(heading), sinf(elevation), cosf(elevation) * cosf(heading));
        this->gogSteer(direction, this->plane->forward);
    } else if (pitch_target != pitch) {
        int ignored = 0;
        this->gogPitchHold(pitch, pitch_target, ignored, bank, level);
    } else if (bank_target != bank) {
        this->gogBankHold(bank, bank_target, level);
    }
    this->gog_pull = false;
}

// 13fc:0740 for a behaviour's wanted speed 4E85 (the reset value is the current speed, which gives notch 5)
void SCPilot::CmdGogSpeed(float wanted) {
    this->gogSpeedHold(this->plane->worldVelocity().Length(), wanted);
    this->manual_throttle = (int) this->throttle;
}

// 13fc:0740: speed hold. Error = wanted - current speed (m/s), bands 200 / 20 / -21 / -70; throttle byte +31h:
// 10 in states 2 and 4, 5 in 5-6 (on speed), 1 in 3, 1 with the speed brake in 1 (see gog_brake). Notch x 10 %.
void SCPilot::gogSpeedHold(float speed, float target) {
    int error = (int) floorf(target) - (int) floorf(speed);
    this->gog_speed_state = gogHysteresis(this->gog_speed_state, gogBand(error, 200, 20, -21, -70));
    this->gog_speed_ran = true;
    this->gog_brake = this->gog_speed_state == 1;
    this->spoilers = this->gog_brake ? 1 : 0;
    switch (this->gog_speed_state) {
    case 2:
    case 4:
        this->throttle = 100.0f;
        break;
    case 1:
    case 3:
        this->throttle = 10.0f;
        break;
    default:
        this->throttle = 50.0f;
        break;
    }
}

// 13fc:0217 / 031c: the turn angle 4E8F between the wanted and the current direction (1499:0019, horizontal headings,
// whole degrees, positive toward the right here) and the wanted pitch 4E89. A turn angle runs 13fc:0373: bands 30 / 5
// / -6 / -31 with hysteresis (+FAh), then
//  - states 1-2 (over 30 deg off), 043e: bank target 50 when the pitch error is over 30, 140 when it is under -30 or
//    under 0 with the bank past 90, else 4E5B[level]; signed to the turn; held by 0674; full pitch stick 4E55 once
//    within 15 deg of that bank;
//  - states 3-4 (5 to 30 deg), the pitch hold 055e, then, unless the pitch state is 1 or 2, 04eb: bank 25 to the turn,
//    and within 15 deg of it full rudder (16) into the turn and pitch stick 2;
//  - states 5-6 (under 5 deg), the pitch hold alone.
// No turn angle: the pitch hold when the pitch is off, else the bank hold when the bank is off. Returns whether the
// direction is met (no turn angle, pitch on target).
bool SCPilot::gogSteer(Vector3D direction, const Vector3D &reference) {
    int level = this->pilotLevel();
    int bank = this->gogBank();
    int pitch = (int) floorf(this->nosePitch());
    int angle = (int) floorf(signed180(reference.Azimuth() - direction.Azimuth()));
    int pitch_target = (int) floorf(direction.Elevation());
    this->roll_stick = 0.0f;
    this->pitch_stick = 0.0f;
    this->rudder_stick = 0.0f;  // 13fc:0045
    if (angle != 0) {
        uint8_t band = gogBand(angle, 30, 5, -6, -31);
        this->gog_angle_state = gogHysteresis(this->gog_angle_state, band);
        int bank_target = 0;
        switch (this->gog_angle_state) {
        case 1:
        case 2: {
            int pitch_error = pitch_target - pitch;
            if (pitch_error > 30) {
                bank_target = 50;
            } else if (pitch_error < -30 || (std::abs(bank) > 90 && pitch_error < 0)) {
                bank_target = 140;
            } else {
                bank_target = GOG_TURN_BANK[level];
            }
            if (angle < 0) {
                bank_target = -bank_target;
            }
            this->gogBankHold(bank, bank_target, level);
            if (this->gog_pull || std::abs(gogWrap180(bank_target - bank)) < 15) {
                this->pitch_stick = (float) GOG_PITCH_STICK[level];
            }
            break;
        }
        case 3:
        case 4:
            this->gogPitchHold(pitch, pitch_target, bank_target, bank, level);
            if (this->gog_pitch_state != 1 && this->gog_pitch_state != 2) {
                bank_target = angle < 0 ? -25 : 25;
                this->gogBankHold(bank, bank_target, level);
                if (std::abs(gogWrap180(bank_target - bank)) < 15) {
                    // 13fc:052c..0556: full rudder (+36h = -16 / +16) into the turn, then pitch stick 2
                    this->rudder_stick = angle < 0 ? -16.0f : 16.0f;
                    this->pitch_stick = 2.0f;
                }
            }
            break;
        default:
            this->gogPitchHold(pitch, pitch_target, bank_target, bank, level);
            break;
        }
        // debug: SC_CTLLOG=NAME prints the controller's inputs and outputs every tick, as scripts/dosbox_x/ctl_log.py
        // reads GOG's (13fc:0323: 4E87-4E8F)
        static const char *ctl_log = std::getenv("SC_CTLLOG");
        if (ctl_log != nullptr && this->actor != nullptr &&
            (this->actor->actor_name == ctl_log ||
             this->actor->actor_name + "#" + std::to_string(this->actor->actor_id) == ctl_log)) {
            printf("CTL %s pitch %d -> %d bank %d -> %d turn %d | states angle %d bank %d pitch %d | stick roll %.0f "
                   "pitch %.0f roll_rate %.1f true_bank %.1f\n",
                   ctl_log, pitch, pitch_target, bank, bank_target, angle, this->gog_angle_state, this->gog_bank_state,
                   this->gog_pitch_state, this->roll_stick, this->pitch_stick, this->plane->roll_speed,
                   this->bankAngle());
        }
        return false;
    }
    if (pitch_target != pitch) {
        int bank_target = 0;
        this->gogPitchHold(pitch, pitch_target, bank_target, bank, level);
        return false;
    }
    return true;
}

bool SCPilot::combatDecision(float h, float v, float r, float dt) {
    bool too_slow = this->plane->wing_stall > 0 || this->plane->indicatedAirspeed() <= this->ReferenceSpeed();
    if (too_slow) {
        this->throttle = 100;
        v = (std::min)(v, 10.0f);
        h = (std::min)(h, 10.0f);
    }
    // l'original teste h == v == 0 sur des angles issus de tables d'arc indexees au 1/256 : nul sous asin(1/256) = 0,224 deg
    if (std::fabs(h) < 0.224f && std::fabs(v) < 0.224f) {
        this->rollToAngle(0.0f, 2.0f, dt);
        return true;
    }
    float a = sqrtf(h * h + v * v);
    if (a > 20.0f && v > -10.0f) {
        this->bankError(r, 2.0f, dt);
        if (std::fabs(r) < 20.0f) {
            this->throttle = 100;
            this->pitch_stick = this->clampPitch(16.0f);
        }
        return false;
    }
    float w = signed180(this->bankAngle() + r);
    if (std::fabs(w) > 145.0f) {
        float s = (std::max)(-16.0f, -16.0f * (v / 10.0f) * (v / 10.0f));
        if (this->rollToAngle(0.0f, 5.0f, dt)) {
            this->pitch_stick = this->clampPitch(s);
        }
        return false;
    }
    float k = (a / 20.0f) * (a / 20.0f) * this->plane->object->entity->jdyn->max_turn_rate_dps / 270.0f;
    float s = 16.0f * k;
    if (s >= 16.0f) {
        this->throttle = 100;
        s = 16.0f;
    }
    float t = r * k;
    if (std::fabs(t) > std::fabs(r)) {
        t = r;
    }
    this->guidance_log_t = t;
    this->guidance_log_s = s;
    if (this->bankError(t, 5.0f, dt)) {
        this->pitch_stick = this->clampPitch(s);
    }
    return false;
}

bool SCPilot::bankError(float error, float deadzone, float dt) {
    float g = (float) this->plane->object->entity->jdyn->max_g;
    float max_bank = g < 6.0f ? 90.0f * g / 6.0f : 90.0f;
    error = signed180(error);
    if (max_bank < 90.0f) {
        float bank = this->bankAngle();
        float wanted = (std::clamp)(bank + error, -max_bank, max_bank);
        error = wanted - bank;
    }
    if (std::fabs(error) > deadzone) {
        this->roll_stick = this->rollStickFromError(error, dt);
        return false;
    }
    return true;
}

bool SCPilot::rollToAngle(float bank, float deadzone, float dt) {
    float error = signed180(bank - this->bankAngle());
    if (std::fabs(error) > deadzone) {
        this->roll_stick = this->rollStickFromError(error, dt);
        return false;
    }
    return true;
}

bool SCPilot::pitchToAngle(float pitch, float deadzone, float dt) {
    float error = pitch - this->nosePitch();
    float bank = this->bankAngle();
    this->guidance_log_h = 0.0f;
    this->guidance_log_v = error;
    this->guidance_log_r = 0.0f;
    if (std::fabs(error) <= deadzone) {
        this->rollToAngle(0.0f, 5.0f, dt);
        return true;
    }
    if (error < -15.0f || (std::fabs(bank) > 90.0f && error < 0.0f)) {
        this->rollToAngle(180.0f, 5.0f, dt);
        if (std::fabs(bank) > 165.0f) {
            this->pitch_stick = this->clampPitch(16.0f * (std::max)(1.0f, std::fabs(error) / 15.0f));
        }
        return false;
    }
    this->rollToAngle(0.0f, 5.0f, dt);
    if (std::fabs(bank) < 15.0f) {
        this->pitch_stick = this->clampPitch(error < 15.0f ? 16.0f * error / 15.0f : 16.0f);
    }
    return false;
}

void SCPilot::BeginManual() {
    this->attitude_mode = false;
    this->guidance_mode = GUIDANCE_MANUAL;
    this->roll_stick = 0.0f;
    this->pitch_stick = 0.0f;
    this->manual_throttle = -1;
}

bool SCPilot::CmdRollTo(float bank_deg, float deadzone_deg) {
    return this->rollToAngle(bank_deg, deadzone_deg, SCAIBrain::TICK_DURATION);
}

bool SCPilot::CmdPitchTo(float pitch_deg, float deadzone_deg) {
    return this->pitchToAngle(pitch_deg, deadzone_deg, SCAIBrain::TICK_DURATION);
}

bool SCPilot::CmdGuidance(Vector3D direction) {
    return this->guidanceSolution(direction, SCAIBrain::TICK_DURATION);
}
// AI_InterceptDispatcher_6F5C -> sub_702A(plane, D, W): the gun line W stands in for the nose
bool SCPilot::CmdGuidance(Vector3D direction, Vector3D reference_dir) {
    return this->guidanceSolution(direction, SCAIBrain::TICK_DURATION, &reference_dir);
}
// GOG's pursuit (167c:0779) and attack ticks write the line of sight to 4E6B as it is and the stick controller
// steers to it: no deck and no dive limit, which guidanceSolution adds from the listing's build. Their only ground
// protection is the climb-out the next choice may pick (1797:0161, at or below the level's floor while diving). With
// the limit MISN-6D's F-16Rs levelled off 1000-1400 m above ground after their dive (a 2.5 km pull-out radius at
// 330 m/s), the original's went down to 300-840 m and climbed out, and one zoom-climbed (out/m6d/orig1-3.txt).
bool SCPilot::CmdGogSteer(Vector3D direction, Vector3D reference_dir) {
    return this->gogSteer(direction, reference_dir);
}

// Matrix_OrthonormalizeKeepRow1_57660 : nez garde, envergure = ancienne envergure projetee ; attitude en dixiemes de degre
void SCPilot::AttitudeFromAxes(Vector3D nose, Vector3D span, float &yaw, float &pitch, float &roll) {
    span = span - nose * span.DotProduct(&nose);
    span.Normalize();
    float yaw_deg = (-nose).Azimuth();
    float pitch_deg = nose.Elevation();
    Matrix zero_roll;
    zero_roll.Identity();
    zero_roll.rotateM(degreeToRad(yaw_deg), 0, 1, 0);
    zero_roll.rotateM(degreeToRad(pitch_deg), 1, 0, 0);
    Vector3D right0(zero_roll.v[0][0], zero_roll.v[0][1], zero_roll.v[0][2]);
    Vector3D up0(zero_roll.v[1][0], zero_roll.v[1][1], zero_roll.v[1][2]);
    float roll_deg = Vector2D(span.DotProduct(&right0), span.DotProduct(&up0)).Angle();
    yaw = norm3600(yaw_deg * 10.0f);
    pitch = pitch_deg * 10.0f;
    roll = norm3600(roll_deg * 10.0f);
}

void SCPilot::CmdPitchStick(float stick16) {
    this->pitch_stick = this->clampPitch(stick16);
}

void SCPilot::CmdRollStick(float stick16) {
    this->roll_stick = (std::clamp)(stick16, -16.0f, 16.0f);
}

void SCPilot::CmdThrottle(int notch) {
    this->manual_throttle = (std::clamp)(notch, 0, 10) * 10;
}

void SCPilot::BeginGroundOps() {
    this->ground_ops = true;
}

void SCPilot::EndGroundOps() {
    this->ground_ops = false;
}

void SCPilot::CmdGearUp() {
    this->gear = 0;
}

void SCPilot::CmdGroundControls(float pitch_stick16, int throttle_notch, int flaps, int gear, int spoilers) {
    this->ground_pitch_stick = (std::clamp)(pitch_stick16, -16.0f, 16.0f);
    this->ground_throttle = (throttle_notch < 0 || throttle_notch > 10) ? 0 : throttle_notch * 10;
    this->flap = flaps;
    this->gear = gear;
    this->spoilers = spoilers;
}

float SCPilot::YawOf(Vector3D heading_dir) {
    return norm3600((heading_dir.Azimuth() - 180.0f) * 10.0f);
}

void SCPilot::CmdKinematic(bool engaged, Vector3D velocity, Vector3D heading_dir, float pitch_deg) {
    PlaneKinematicEvent event;
    event.plane = this->plane;
    event.engaged = engaged;
    event.velocity = velocity;
    event.yaw = YawOf(heading_dir);
    event.pitch = pitch_deg * 10.0f;
    MessageBus::getInstance().publish(std::make_unique<PlaneKinematicEvent>(event));
}

void SCPilot::CmdPlaceAt(Vector3D position, Vector3D heading_dir, float pitch_deg) {
    PlaneKinematicEvent event;
    event.plane = this->plane;
    event.engaged = true;
    event.yaw = YawOf(heading_dir);
    event.pitch = pitch_deg * 10.0f;
    event.set_position = true;
    event.position = position;
    MessageBus::getInstance().publish(std::make_unique<PlaneKinematicEvent>(event));
}

float SCPilot::BankAngle() {
    return this->bankAngle();
}

float SCPilot::NosePitch() {
    return this->nosePitch();
}

// vitesse minimale de manoeuvre : la minimale, plus sin(assiette) * (croisiere - minimale) / 2 quand le nez monte
float SCPilot::ReferenceSpeed() {
    JDYN *jdyn = this->plane->object->entity->jdyn;
    float speed = (float) jdyn->ai_speed_min;
    float pitch = this->nosePitch();
    if (pitch > 0.0f) {
        speed += sinf(degreeToRad(pitch)) * (float) (jdyn->ai_speed_cruise - jdyn->ai_speed_min) / 2.0f;
    }
    return speed;
}

float SCPilot::BearingToRef(Vector3D direction) {
    Matrix &m = this->plane->ptw;
    float lx = direction.x * m.v[0][0] + direction.y * m.v[0][1] + direction.z * m.v[0][2];
    float ly = direction.x * m.v[1][0] + direction.y * m.v[1][1] + direction.z * m.v[1][2];
    return radToDegree(atan2f(lx, ly));
}

float SCPilot::rollStickFromError(float error, float dt) {
    float accel = this->plane->object->entity->jdyn->rate_limit_dps;
    float max_rate = this->maxRollRate(dt);
    if (max_rate == 0.0f) {
        return 0.0f;
    }
    float rate = sqrtf(accel * dt * accel * dt + 2.0f * accel * std::fabs(error)) - accel * dt;
    rate = (std::min)(rate, max_rate);
    return copysignf(16.0f * rate / max_rate, error);
}

float SCPilot::maxRollRate(float dt) {
    return this->plane->maxRollRate();
}

float SCPilot::clampPitch(float stick) {
    float flying = (float) std::max<int>(this->actor->profile->ai.atrb.FL, 8);
    float limit = 9.0f * flying / (float) this->plane->object->entity->jdyn->max_g;
    return (std::clamp)(stick, -limit, limit);
}
