#include "precomp.h"
#include "SCAIBrain.h"
#include "SCMissionActors.h"
#include "../engine/gametimer.h"
#include <cstdlib>
#include <ctime>
#include <cmath>
#include <set>

/**
 * @brief Deactivates an actor in the mission based on the provided actor ID.
 *
 * This function iterates through the list of actors in the mission and sets the
 * `is_active` flag to `false` for the actor whose `actor_id` matches the provided argument.
 *
 * @param arg The ID of the actor to deactivate.
 * @return true if an actor with the specified ID was found and deactivated, false otherwise.
 */
bool SCMissionActors::deactivate(uint8_t arg) {
    for (auto actor: this->mission->actors) {
        if (actor->actor_id == arg) {
            actor->is_active = false;
            return true;
        }
    }
    return false;
}
/**
 * @brief Sets a message for the mission actor.
 * 
 * This function sets a message for the mission actor based on the provided argument.
 * 
 * @param arg The index of the message to be set.
 * @return true Always returns true.
 */
bool SCMissionActors::setMessage(uint8_t arg) {
    if (!this->talkative) {
        return false;
    }
    for (auto message: this->profile->radi.msgs) {
        if (message.first == arg) {
            std::string *message = new std::string();
            *message = this->profile->radi.info.callsign + ": " + this->profile->radi.msgs[arg];
            RadioMessages *msg = new RadioMessages();
            msg->message = *message;
            
            if (this->mission->sound.inGameVoices.size() > 0) {
                
                if (this->mission->sound.inGameVoices.find(this->profile->radi.spch) != this->mission->sound.inGameVoices.end()) {
                    if (this->mission->sound.inGameVoices[this->profile->radi.spch]->messages.find(arg) != this->mission->sound.inGameVoices[this->profile->radi.spch]->messages.end()) {
                        MemSound *message_sound = this->mission->sound.inGameVoices[this->profile->radi.spch]->messages[arg];
                        msg->sound = message_sound;
                    }
                }
                
                
            }
            this->mission->queueRadio(msg);
            return true;
        }
    }
    return false;    
}
/**
 * SCMissionActors::ifTargetInSameArea (PROG opcode 0x92, IF_TARGET_IN_AREA)
 *
 * STRIKE.EXE (PROG switch sub_51106, case 0x92): the part named by arg (255 = this one, sub_510CC) has bit 0 of
 * its byte +39h tested, and the compare flag follows it. That bit is the part's "active" bit: set by the
 * activation sub_5247D, cleared by the deactivation sub_5242A and by the destruction sub_524B4 (which sets bit 1).
 * Despite its name the opcode reads no area: it is true while the target is active and not destroyed.
 * (No mission tests the player's own part with it.)
 */
bool SCMissionActors::ifTargetInSameArea(uint8_t arg) {
    if (arg == 255) {
        return this->is_active && !this->is_destroyed;
    }
    for (auto actor: this->mission->actors) {
        if (actor->actor_id == arg) {
            return actor->is_active && !actor->is_destroyed;
        }
    }
    return false;
}
bool SCMissionActors::respondToRadioMessage(int message_id, SCMission *mission, SCMissionActors *sender) {
    int cpt = 1;
    if (this->brain != nullptr) {
        // faithful handler (STRIKE.EXE 0911:0cfd) for the AI wingmen
        for (auto ask : this->profile->radi.opts) {
            if (cpt == message_id) {
                int reply = this->brain->radioCommand(ask, sender);
                if (reply >= 0) {
                    this->setMessage(reply);
                }
                return false;
            }
            cpt++;
        }
        return false;
    }
    float health_remaing = this->health / (float) this->object->entity->health * 100.0f;
    bool obeying = true;
    for (auto ask: this->profile->radi.opts) {
        if (cpt == message_id) {
            switch (ask) {
                case 'd':
                {
                    // request status 2 - 5 
                    
                    if (health_remaing > 75.0f) {
                        this->setMessage(2); // All is well
                    } else if (health_remaing > 50.0f) {
                        this->setMessage(3); // Minor damage
                    } else if (health_remaing > 25.0f) {
                        this->setMessage(4); // Major damage
                    } else {
                        this->setMessage(5); // Critical damage
                    }
                }
                break;
                case 'e':
                    // request take off
                break;
                case 'f':
                    // request land 
                break;
                case 'g':
                {
                    uint8_t area_to_defend = this->mission->getAreaID({this->plane->x, this->plane->y, this->plane->z});
                    this->override_progs.clear();
                    this->override_progs.push_back({prog_op::OP_SET_OBJ_DEFEND_AREA, area_to_defend});
                    this->setMessage(1);
                }
                break;
                case 'h':
                    // build formation
                    this->override_progs.clear();
                    this->setMessage(1);
                break;
                case 'i':
                    // attack my target
                    if (sender != nullptr && sender->target != nullptr) {
                        // original (0x1200D, 0x1250A): obedience is the deterministic discipline test
                        // (LY + {7,4,-3,-5}[morale-2] > 7, refreshed every 3 s), and a friendly target is refused
                        // unless LY > 14
                        obeying = this->brain == nullptr || this->brain->isDisciplined();
                        if (sender->target->team_id == this->team_id && this->profile->ai.atrb.LY <= 14) {
                            obeying = false;
                        }
                        if (obeying) {
                            this->override_progs.clear();
                            this->override_progs.push_back({prog_op::OP_SET_OBJ_DESTROY_TARGET, sender->target->actor_id});
                            this->setMessage(1);
                        } else {
                            this->setMessage(0);
                        }
                    }
                break;
                case 'j':
                    // original: "go home" is accepted when LY > 12 or the morale is 4 or 5
                    obeying = this->profile->ai.atrb.LY > 12 ||
                              (this->brain != nullptr && (this->brain->morale == 4 || this->brain->morale == 5));
                    if (obeying) {
                        this->override_progs.clear();
                        this->override_progs.push_back({prog_op::OP_SET_OBJ_LAND, 0});
                        this->setMessage(1);
                    } else {
                        this->setMessage(0);
                    }
                    
                break;
                case 'k':
                    if (sender != nullptr) {
                        this->override_progs.clear();
                        this->override_progs.push_back({prog_op::OP_SET_OBJ_DEFEND_TARGET, sender->actor_id});
                        this->setMessage(1);
                    }
                break;
                case 'l':
                    // maintain radio silence
                    this->talkative = false;
                break;
                case 'm':
                    // break radio silence
                    this->talkative = true;
                    this->setMessage(1);
                break;
                default:
                break;
            }
        }
        cpt++;
    }
    return false;
}
/**
 * @brief Activates the target actor with the specified ID.
 *
 * This function iterates through the list of actors in the mission and sets the
 * `is_active` flag to true for the actor whose `actor_id` matches the provided argument.
 *
 * @param arg The ID of the actor to be activated.
 * @return true if the actor with the specified ID was found and activated, false otherwise.
 */
bool SCMissionActors::activateTarget(uint8_t arg) {
    for (auto actor: this->mission->actors) {
        // ACTIVATE_OBJ (case 0x90 of sub_51106) is sub_51EDC, which does nothing for a part that has its object
        // (+52h): one spawned before, since destroyed or deactivated, is not brought back
        if (actor->actor_id == arg && actor->is_active == false && !actor->spawned) {
            actor->spawned = true;
            actor->is_active = true;
            actor->is_hidden = false;
            Vector3D correction = {0.0f, 0.0f, 0.0f};
            if (actor->object->placement != 0) {
                // Repère de l'avion du joueur : décalage tourné, cap = cap du joueur + cap du fichier.
                this->mission->placeRelativeToPlayer(actor);
            } else if (actor->object->area_id != 255) {
                bool spot_found = false;
                for (auto spot: this->mission->mission->mission_data.spots) {
                    if (spot->area_id == actor->object->area_id) {
                        correction = spot->position;
                        spot_found = true;
                        break;
                    }
                }
                if (!spot_found) {
                    correction = this->mission->mission->mission_data.areas[actor->object->area_id]->position;
                }
                actor->object->position += correction;
            }
            float ground_y = this->mission->area->getY(actor->object->position.x, actor->object->position.z);
            if (actor->object->position.y < ground_y) {
                // only an aircraft is lifted; a ground object keeps its area-relative height (sub_51EDC never reads
                // the terrain, GAPS item 9)
                if (actor->plane != nullptr) {
                    actor->object->position.y = ground_y;
                }
            } else {
                // Vitesse initiale nulle : l'avion reste au sol (PartEntry_ResolveSpawnPositionAndActivate_51EDC).
                if (actor->plane != nullptr && actor->object->speed != 0) {
                    actor->pilot->target_climb = (int) (actor->object->position.y);
                    actor->pilot->target_speed = -20;
                    actor->plane->vz = -20;
                }
            }
            if (actor->plane != nullptr) {
                if (actor->object->position.y <= ground_y) {
                    actor->object->position.y = ground_y+10.0f;
                    actor->plane->on_ground = true;
                } else {
                    actor->plane->on_ground = actor->object->speed == 0;
                }
                if (actor->plane->on_ground) {
                    if (actor->plane->GetWheel() == 0) {
                        actor->plane->SetWheel();
                    }
                } else if (actor->pilot != nullptr) {
                    // spawned in flight: gear up (the pilot no longer raises it by itself once airborne)
                    actor->pilot->CmdGearUp();
                    if (actor->plane->GetWheel() != 0) {
                        actor->plane->SetWheel();
                    }
                }
                actor->plane->x = actor->object->position.x;
                actor->plane->y = actor->object->position.y;
                actor->plane->z = actor->object->position.z;
            }
            if (actor->plane == nullptr) {
                if (actor->object->position.y > ground_y) {
                    actor->object->position.y = ground_y+2.0f;
                } else if (actor->object->position.y < ground_y) {
                    actor->object->position.y = ground_y+2.0f;
                }
            }
            actor->wait_timer = 0.0f;
            if (actor->on_is_activated.size() > 0) {
                SCProg *p = this->mission->createProg(actor, actor->on_is_activated, actor->object->on_is_activated);
                p->execute();
            }
            if (actor->object->entity->entity_type == EntityType::rnwy) {
                for (auto runway: this->mission->area->objectOverlay) {
                    Vector3D pos = actor->object->position;
                    
                    // Vérifier si la position de l'objet est à l'intérieur de la piste
                    if (pos.x >= runway.lx && pos.x <= runway.hx && 
                        pos.z >= runway.ly && pos.z <= runway.hy) {
                        
                        // Calculer les dimensions de la piste
                        float width = (float)std::abs(runway.lx - runway.hx); 
                        float length = (float)std::abs(runway.ly - runway.hy);
                        
                        
                        // Recalculer la bounding box
                        actor->object->entity->bb.min.x = -width / 2.0f;
                        actor->object->entity->bb.max.x = width / 2.0f;
                        actor->object->entity->bb.min.y = -5;
                        actor->object->entity->bb.max.y = 5;
                        actor->object->entity->bb.min.z = -length / 2.0f;
                        actor->object->entity->bb.max.z = length / 2.0f;
                        
                        // the box above is built along the world axes (width on x, length on z): a heading of 270 (a half turn,
                        // see the renderer's 360 - azimuth + 90) keeps it so. The angle of the box's diagonal was taken here and
                        // stored negative in the unsigned field (-92 -> 65444, 284 once taken modulo 360): MISN-5B's runway box
                        // stood 14 degrees off the runway, its ends about 280 m to the side.
                        actor->object->azymuth = 270;
                        
                        break;
                    }
                }
            }
            return true;
        }
    }
    return false;
}
/**
 * SCMissionActors::setObjective
 *
 * Pose l'objectif courant sans l'executer — voir la note dans
 * SCMissionActors.h. Ne reinitialise current_command_executed que lors
 * d'une vraie transition (commande ou argument different de l'actuel) :
 * le script PROG repasse par cet appel a chaque frame tant que l'objectif
 * reste le meme, et ne doit donc pas ecraser le resultat calcule par le
 * dernier passage du GOAL loop (sinon OP_GOTO_IF_CURRENT_COMMAND_IN_PROGRESS
 * ne verrait jamais l'objectif comme termine).
 */
bool SCMissionActors::setObjective(prog_op command, uint8_t arg) {
    if (this->brain != nullptr && this->brain->objective_locked) {
        this->brain->onObjectiveSet(false);
        return true;
    }
    if (command == OP_SET_OBJ_FLY_TO_AREA) {
        return false;
    }
    // A ground weapon (SAM / AAA) ignores every goal but PACIFY in the original (its handler 3fbb:091a only answers
    // 0xBE); its target field is its firing target, so a goal must not overwrite it (MISN-6C: DEF_T(4) on the guns
    // pointed them at a ground object and crashed the firing code).
    if (this->plane == nullptr && this->object != nullptr && this->object->entity != nullptr &&
        this->object->entity->entity_type == EntityType::swpn) {
        return false;
    }
    if (this->isGroundVehicle()) {
        return this->groundSetObjective(command, arg);
    }
    if (this->current_command != command || this->current_command_arg != arg) {
        this->current_command_executed = false;
    }
    this->current_command = command;
    this->current_command_arg = arg;
    if ((command == OP_SET_OBJ_DESTROY_TARGET || command == OP_SET_OBJ_DEFEND_TARGET) && (this->target == nullptr || this->target->actor_id != arg)) {
        for (auto actor : this->mission->actors) {
            if (actor->actor_id == arg && !actor->is_destroyed) {
                this->target = actor;
                break;
            }
        }
    }
    if (this->brain != nullptr) {
        this->brain->onObjectiveSet(true);
    }
    return !this->current_command_executed;
}

int SCMissionActors::getDistanceToTarget(uint8_t arg) {
    Vector3D position;
    if (this->plane == nullptr) {
        position = {this->object->position.x, this->object->position.y, this->object->position.z};
    } else {
        position = {this->plane->x, this->plane->y, this->plane->z};
    }
    Vector3D diff;
    for (auto actor: this->mission->actors) {
        if (actor->actor_id == arg) {
            if (actor->plane == nullptr) {
                diff = actor->object->position - position;
            } else {
                Vector3D target_pos = {actor->plane->x, actor->plane->y, actor->plane->z};
                diff = target_pos - position;
            }
            break;
        }
    }
    return (int) diff.Length()/1000;
}

int SCMissionActors::getDistanceToSpot(uint8_t arg) { 
    Vector3D position = this->mission->mission->mission_data.spots[arg]->position;
    Vector3D plane_pos = this->plane != nullptr ? Vector3D{this->plane->x, this->plane->y, this->plane->z}
                                                : this->object->position;
    Vector3D diff = plane_pos - position;
    return (int) diff.Length()/1000;
}
bool SCMissionActors::isGroundVehicle() const {
    return this->plane == nullptr && this->object != nullptr && this->object->entity != nullptr &&
           this->object->entity->entity_type == EntityType::ground;
}
/**
 * GRND order setter (STRIKE.EXE loc_453E3): stores the command (+55h), its target (+57h) and, for FLY_TO_WP (A5h),
 * the spot to drive to (+59h). An order to drive to a point already within 100 m (0x6400, 2D) is cleared at once and
 * answers "done" (0); any other order answers "in progress" (1). Only FLY_TO_WP moves the vehicle, every other
 * command makes it brake to a stop.
 */
bool SCMissionActors::groundSetObjective(prog_op command, uint8_t arg) {
    this->current_command = command;
    this->current_command_arg = arg;
    this->ground_driving = false;
    if (command != OP_SET_OBJ_FLY_TO_WP) {
        return true;
    }
    auto &spots = this->mission->mission->mission_data.spots;
    if (arg >= spots.size() || spots[arg] == nullptr) {
        this->current_command = prog_op::OP_NOOP;
        return false;
    }
    this->ground_point = spots[arg]->position;
    float dx = this->ground_point.x - this->object->position.x;
    float dz = this->ground_point.z - this->object->position.z;
    if (dx * dx + dz * dz < 100.0f * 100.0f) {
        this->current_command = prog_op::OP_NOOP;
        return false;
    }
    this->ground_driving = true;
    return true;
}
/**
 * GRND tick and move (STRIKE.EXE loc_45883 / loc_458C8), run at the AI cadence:
 *  - driving to a point: sub_45675 accelerates by min(0.25, 12.5 - speed) up to 12.5 (0xC80), along the velocity or,
 *    from a stop, along the vehicle's heading; sub_454A6 then turns the velocity's heading 1 degree toward the point
 *    when the whole-degree difference (wrapped to +-180) is not zero, keeping the speed;
 *  - any other order: sub_45797 brakes by min(0.25, speed);
 *  - move: position += velocity x dt, height snapped to the ground (sub_378CA), heading from the motion.
 * Timing: the original runs the tick (method 10h) once per frame (sub_221F2, no frame time in it) and the move
 * (method 14h, sub_22320) with the frame time. sub_500F6 holds every frame until the frame rate is 25 or less
 * (1900h), so the tick runs at 25 Hz, which is the engine's AI rate. Under time compression or a time burst it still
 * draws 25 frames per real second and only scales the frame time (dword_70468), so a vehicle accelerates, brakes and
 * turns once per drawn frame while it moves 2, 4 or 6 times as far. The engine runs that many 25 Hz steps instead,
 * so the tick runs on one AI step in frame_steps and the move on every one.
 */
void SCMissionActors::groundTick(float dt) {
    Vector3D &pos = this->object->position;
    Vector3D &v = this->ground_velocity;
    float speed = sqrtf(v.x * v.x + v.z * v.z);
    int steps = (std::max)(1, this->mission->frame_steps);
    bool tick = ++this->ground_ticks >= steps;
    if (tick) {
        this->ground_ticks = 0;
    }
    if (!tick) {
        // a further simulation step of the same drawn frame: move only
    } else if (this->ground_driving) {
        if (speed < 12.5f) {
            float add = std::min(0.25f, 12.5f - speed);
            if (speed > 0.0f) {
                v.x += v.x / speed * add;
                v.z += v.z / speed * add;
            } else {
                float az = degreeToRad((float) this->object->azymuth);
                v.x = sinf(az) * add;
                v.z = -cosf(az) * add;
            }
            speed = sqrtf(v.x * v.x + v.z * v.z);
        }
        float dx = this->ground_point.x - pos.x;
        float dz = this->ground_point.z - pos.z;
        int heading = (int) radToDegree(atan2f(v.x, -v.z));
        int wanted = (int) radToDegree(atan2f(dx, -dz));
        int diff = wanted - heading;
        while (diff > 180) {
            diff -= 360;
        }
        while (diff < -180) {
            diff += 360;
        }
        if (diff != 0 && speed > 0.0f) {
            float h = degreeToRad(radToDegree(atan2f(v.x, -v.z)) + (diff > 0 ? 1.0f : -1.0f));
            v.x = sinf(h) * speed;
            v.z = -cosf(h) * speed;
        }
    } else if (speed > 0.0f) {
        float brake = std::min(0.25f, speed);
        v.x -= v.x / speed * brake;
        v.z -= v.z / speed * brake;
        speed -= brake;
        if (speed <= 0.0f) {
            v.x = v.z = 0.0f;
        }
    }
    if (speed <= 0.0f) {
        return;
    }
    pos.x += v.x * dt;
    pos.z += v.z * dt;
    pos.y = this->mission->area->getY(pos.x, pos.z);
    float heading = radToDegree(atan2f(v.x, -v.z));
    if (heading < 0.0f) {
        heading += 360.0f;
    }
    this->object->azymuth = (uint16_t) roundf(heading) % 360;
    // loc_458C8: sub_378CA also returns the terrain normal there; the frame is rebuilt with that normal as up and the
    // motion as forward (sub_576E5: right = forward x up, forward = up x right, so the forward follows the slope)
    const float d = 1.0f;
    float slope_x = (this->mission->area->getY(pos.x + d, pos.z) - this->mission->area->getY(pos.x - d, pos.z)) / (2.0f * d);
    float slope_z = (this->mission->area->getY(pos.x, pos.z + d) - this->mission->area->getY(pos.x, pos.z - d)) / (2.0f * d);
    Vector3D up = {-slope_x, 1.0f, -slope_z};
    up.Normalize();
    Vector3D forward = {v.x / speed, 0.0f, v.z / speed};
    Vector3D right = forward.CrossProduct(&up);
    right.Normalize();
    forward = up.CrossProduct(&right);
    forward.Normalize();
    // the renderer turns the model by the heading, then pitches it about its side axis and rolls it about its
    // nose: pitch = the forward's climb, roll = the climb of the model's side axis (forward x up)
    float pitch = radToDegree(asinf(std::clamp(forward.y, -1.0f, 1.0f)));
    Vector3D side = forward.CrossProduct(&up);
    float roll = radToDegree(asinf(std::clamp(side.y, -1.0f, 1.0f)));
    this->object->pitch = (uint16_t) (((int) roundf(pitch) % 360 + 360) % 360);
    this->object->roll = (uint16_t) (((int) roundf(roll) % 360 + 360) % 360);
}
int SCMissionActors::weaponDamage(SCSimulatedObject *weapon) {
    RSEntity *w = weapon->obj;
    int base = w->wdat->damage;
    if (w->entity_type == EntityType::tracer) {
        // TRCR damage method (raw 0x519f3): damage x factor x (0.5 + 0.5 x life left). The engine ends a round by
        // distance (WDAT range x 10), so the life left is the share of that distance still to fly.
        int factor = (w->tracer_info != nullptr && w->tracer_info->damage_factor > 0) ? w->tracer_info->damage_factor : 1;
        float max_distance = (float) w->wdat->effective_range * 10.0f;
        float life_left = max_distance > 0.0f ? 1.0f - weapon->distance / max_distance : 1.0f;
        life_left = life_left < 0.0f ? 0.0f : (life_left > 1.0f ? 1.0f : life_left);
        int dmg = (int) ((float) (base * factor) * (0.5f + 0.5f * life_left));
        return dmg < 1 ? 1 : dmg;
    }
    if (w->entity_type == EntityType::bomb || w->entity_type == EntityType::torp || w->entity_type == EntityType::nplm) {
        // blast (IDA loc_4BE51): d = max(0, distance - target radius), damage x (R - d) / R
        float R = (float) w->wdat->radius;
        if (R <= 0.0f || this->object == nullptr) {
            return base;
        }
        Vector3D impact = {weapon->x, weapon->y, weapon->z};
        float dist = this->object->position.Distance(&impact);
        // the target's radius is its model's EXTE bounding radius (model +10h); the box is the fallback for a model
        // with no EXTE
        float target_radius = 0.0f;
        if (this->object->entity != nullptr && this->object->entity->exte_radius > 0.0f) {
            target_radius = this->object->entity->exte_radius;
        } else if (this->object->entity != nullptr) {
            BoudingBox *bb = this->object->entity->GetBoudingBpx();
            if (bb != nullptr) {
                target_radius = (std::max)((std::max)(fabsf(bb->min.x), fabsf(bb->max.x)),
                                           (std::max)(fabsf(bb->min.z), fabsf(bb->max.z)));
            }
        }
        float d = (std::max)(0.0f, dist - target_radius);
        return d < R ? (int) ((float) base * (R - d) / R) : 0;
    }
    // direct missile hit (raw 0x46f68): 60% to 100% of the blast damage, plus the impact (raw 0x3b199):
    // min(speed^2 / 200, 10) x DAMG, which is at its cap of 10 for any flying missile
    int impact = 10 * (int) w->weapon_damg;
    return base * (10 - std::rand() % 5) / 10 + impact;
}

std::string SCMissionActors::hitPart(SCSimulatedObject *weapon) {
    if (weapon == nullptr || weapon->obj == nullptr || this->plane == nullptr || this->object == nullptr ||
        this->object->entity == nullptr || this->object->entity->exte_parts.empty()) {
        return "";
    }
    if (weapon->obj->entity_type == EntityType::missiles) {
        return "FUSELAGE";
    }
    // a gun round ran its own part test (GunSimulatedObject::partTest) or hit the BIGSPHER of EASY GUN HITS
    if (weapon->hit_part_known) {
        return weapon->hit_part;
    }
    // A blast is its explosion object (EXPLODE2.IFF for a Sidewinder, FORM EXPL, blast class vtable 302Ah built by
    // loc_4BCF4), whose EXTE has no parts and an 80 m radius (GRNDEX4 / FUELEXP1 40): one sphere that reaches every
    // part, so the first part in file order is touched (the F-16's COCKPIT, the MiG-21's LWING). A bomb's direct
    // hit, with no known reach, keeps the BIGSPHER split.
    float radius = 0.0f;
    if (weapon->part_radius >= 0.0f) {
        radius = weapon->part_radius;
    } else if (weapon->obj->exte_radius > 0.0f) {
        // a store's direct hit without a part test of its own (bombs run SCSimulatedObject::partContact, which
        // names the part): the store's EXTE sphere against each part's box
        radius = weapon->obj->exte_radius;
    } else {
        return "";
    }
    const auto &parts = this->object->entity->exte_parts;
    // the point in the model frame: x along the nose, y up, z = nose x up (the right wing)
    Vector3D nose = this->plane->forward;
    Vector3D up = this->plane->upAxis();
    Vector3D right = nose.CrossProduct(&up);
    Vector3D d = Vector3D{weapon->x, weapon->y, weapon->z} -
                 Vector3D{this->plane->x, this->plane->y, this->plane->z};
    float p[3] = {d.DotProduct(&nose), d.DotProduct(&up), d.DotProduct(&right)};
    // distance from the point to a part (0 inside a box)
    auto gap = [&p](const RSEntity::ExtePart &part) {
        float sq = 0.0f;
        for (int a = 0; a < 3; a++) {
            float e = p[a] < part.min[a] ? part.min[a] - p[a] : (p[a] > part.max[a] ? p[a] - part.max[a] : 0.0f);
            sq += e * e;
        }
        return sqrtf(sq) - part.radius;
    };
    const RSEntity::ExtePart *nearest = nullptr;
    float nearest_gap = 0.0f;
    for (const auto &part : parts) {
        if (part.type != 'B' && part.type != 'S') {
            continue;
        }
        float g = gap(part);
        if (g <= radius) {
            return part.name;
        }
        if (nearest == nullptr || g < nearest_gap) {
            nearest = &part;
            nearest_gap = g;
        }
    }
    // the engine's hit test is coarser than the original's (which would let the round pass): the nearest part
    return nearest != nullptr ? nearest->name : "";
}

const char *const SCMissionActors::SYSTEM_SLOTS[23] = {
    "ENGINE", "FUEL",   "RUDDER",  "ELEVATOR", "AILERON", "LWING",   "RWING",   "LANDGEAR",
    "FLAPS",  "BRAKES", "HYDRLIC", "GUN",      "RADAR",   "RADIO",   "PLAYER",  "HARDPT1",
    "HARDPT2", "HARDPT3", "HARDPT4", "HARDPT5", "HARDPT6", "HARDPT7", "HARDPT8"};
const char *const SCMissionActors::SYSTEM_ZONES[7] = {"COCKPIT", "FUSELAGE", "LWING", "RWING",
                                                      "ELEVATOR", "TAIL", "BIGSPHER"};

// GOG ovr080 (file A5440): +48h reads the SYSM chunk record by record into the 47h-byte system record it has zeroed:
// slot = the system name's index in the 23 slot names (+0, 8-byte compare), or 0 (ENGINE) for a name not in the table;
// max[slot] = the value's low byte, dmg[slot] = its high byte, zone[slot] = the zone name's index, 0 (COCKPIT) for a
// name not among the 7 zones (seen live: MISN-5A's TU-20, whose RUDDER zone "RUDDER" is COCKPIT there). A later
// record for the same slot overwrites the earlier one. So a system the slots lack takes ENGINE's place: the TU-20's
// FLCS 5/COCKPIT replaces its ENGINE 15/FUSELAGE, and its systems come to 134 (read live), not the file's 149.
void SCMissionActors::applyGogSystemTable(RSEntity *entity) {
    if (entity == nullptr || entity->sysm_gog || entity->sysm_records.empty()) {
        return;
    }
    entity->sysm_gog = true;
    int max[23] = {0};
    int zone[23] = {0};
    bool used[23] = {false};
    for (const auto &rec : entity->sysm_records) {
        int slot = 0;
        for (int i = 0; i < 23; i++) {
            if (rec.system == SYSTEM_SLOTS[i]) {
                slot = i;
                break;
            }
        }
        int z = 0;
        for (int i = 0; i < 7; i++) {
            if (rec.zone == SYSTEM_ZONES[i]) {
                z = i;
                break;
            }
        }
        max[slot] = rec.value & 0xFF;
        zone[slot] = z;
        used[slot] = true;
        if ((rec.value >> 8) != 0) {
            // dmg[slot] = high byte: no shipped aircraft is known to start damaged; say so if one does
            printf("SYSM %s: %s starts with damage %d (not ported)\n", entity->name.c_str(), rec.system.c_str(),
                   rec.value >> 8);
        }
    }
    entity->sysm.clear();
    entity->health = 0;
    for (int i = 0; i < 23; i++) {
        if (used[i]) {
            entity->sysm[SYSTEM_ZONES[zone[i]]][SYSTEM_SLOTS[i]] = (uint16_t) max[i];
            entity->health += max[i];
        }
    }
}

bool SCMissionActors::damageAircraft(int damage, bool blast, const std::string &part) {
    if (this->plane == nullptr || this->plane->system_health.empty()) {
        return false;
    }
    // the player takes half damage, at least 1 (raw 0xa52c2)
    if (this->mission != nullptr && this == this->mission->player) {
        damage >>= 1;
        if (damage == 0) {
            damage = 1;
        }
    }
    auto &health = this->plane->system_health;
    auto &maxima = this->object->entity->sysm;
    // sub_9C9A0: the zone is the touched part's name. A target without EXTE parts was touched on its BIGSPHER, which
    // gives FUSELAGE 50%, LWING 25%, RWING 25% (raw 0xa52d1). A part with no SYSM zone of its name (the F-16's TAIL,
    // RELAVE) damages no system.
    (void) blast;
    std::string zone = part;
    bool split = zone.empty();
    if (split) {
        int r = std::rand() % 4;
        zone = r < 2 ? "FUSELAGE" : (r == 2 ? "LWING" : "RWING");
        if (health.find(zone) == health.end() || health[zone].empty()) {
            int pick = std::rand() % (int) health.size();
            auto it = health.begin();
            std::advance(it, pick);
            zone = it->first;
        }
    }
    static std::remove_reference_t<decltype(health)> no_zone;
    auto zit = health.find(zone);
    auto &systems = zit != health.end() ? zit->second : no_zone[""];
    if (!systems.empty()) {
        // GOG ovr079 (raw A5290): the systems are 23 fixed slots (names at raw 71030); the zone's systems are listed
        // in slot order and filled round-robin from a random position, one pass; what is left over is lost. GOG
        // sizes each step from the room left in slot <position> (raw A5290+9Ah), not in the system being filled:
        // step = min(left, max - damage of that slot), added to the system (capped at its max) and taken off the
        // damage left in full. The listing (sub_9C9A0) used the filled system's room.
        const char *const *slots = SYSTEM_SLOTS;
        auto room_of_slot = [&](size_t slot) -> int {
            for (auto &z : health) {
                auto it = z.second.find(slots[slot]);
                if (it != z.second.end()) {
                    return it->second;
                }
            }
            return 0;
        };
        std::vector<std::string> names;
        for (int s = 0; s < 23; s++) {
            if (systems.count(slots[s]) != 0 && names.size() <= 16) {
                names.push_back(slots[s]);
            }
        }
        for (auto &s : systems) {
            // a system the slot table lacks (none once applyGogSystemTable ran) keeps the listing's place at the end
            if (std::find(names.begin(), names.end(), s.first) == names.end()) {
                names.push_back(s.first);
            }
        }
        size_t n = names.size();
        size_t i = std::rand() % n;
        int left = damage;
        for (size_t k = 0; k < n && left > 0; k++, i = (i + 1) % n) {
            int room = i < 23 ? (std::min)(room_of_slot(i), 255) : 0;
            int step = room < left ? room : (left & 0xFF);
            uint16_t &remaining = systems[names[i]];
            remaining = (uint16_t) (std::max)(0, (int) remaining - step);
            left -= step;
        }
        if (std::getenv("SC_DAMAGE_LOG") != nullptr) {
            printf("DAMAGE %s#%d zone %s damage %d unspent %d\n", this->actor_name.c_str(), this->actor_id, zone.c_str(),
                   damage, (std::max)(0, left));
        }
    }
    // stores (IDA sub_9F784, run after every hit on an aircraft): a hardpoint whose HARDPTn system has taken any damage
    // loses its stores (sub_43D43 "damaged", sub_9E651 clears the record); a destroyed GUN loses its rounds
    auto systemState = [&](const std::string &name, int &max, int &remaining) {
        for (auto &zone_max : maxima) {
            auto it = zone_max.second.find(name);
            if (it == zone_max.second.end()) {
                continue;
            }
            max = it->second;
            remaining = max;
            auto hz = health.find(zone_max.first);
            if (hz != health.end()) {
                auto hs = hz->second.find(name);
                if (hs != hz->second.end()) {
                    remaining = hs->second;
                }
            }
            return true;
        }
        return false;
    };
    for (size_t i = 1; i < this->plane->weaps_load.size() && i <= 8; i++) {
        auto *hardpoint = this->plane->weaps_load[i];
        int max = 0;
        int remaining = 0;
        if (hardpoint == nullptr || hardpoint->nb_weap <= 0 ||
            !systemState("HARDPT" + std::to_string(i), max, remaining) || remaining >= max) {
            continue;
        }
        printf("%s#%d: hardpoint %zu hit, %d x %s lost\n", this->actor_name.c_str(), this->actor_id, i,
               hardpoint->nb_weap, hardpoint->name.c_str());
        hardpoint->nb_weap = 0;
    }
    {
        int max = 0;
        int remaining = 0;
        if (!this->plane->weaps_load.empty() && this->plane->weaps_load[0] != nullptr &&
            this->plane->weaps_load[0]->nb_weap > 0 && systemState("GUN", max, remaining) && max > 0 &&
            remaining == 0) {
            printf("%s#%d: gun destroyed\n", this->actor_name.c_str(), this->actor_id);
            this->plane->weaps_load[0]->nb_weap = 0;
        }
    }
    // share damaged (raw 0xa53dc): 100 once the PLAYER system is destroyed
    int sum_max = 0;
    int sum_dmg = 0;
    bool pilot_hit = false;
    for (auto &zone_max : maxima) {
        for (auto &sys : zone_max.second) {
            int max = sys.second;
            int remaining = max;
            auto hz = health.find(zone_max.first);
            if (hz != health.end()) {
                auto hs = hz->second.find(sys.first);
                if (hs != hz->second.end()) {
                    remaining = hs->second;
                }
            }
            if (sys.first == "PLAYER" && max > 0 && remaining == 0) {
                pilot_hit = true;
            }
            sum_max += max;
            sum_dmg += max - remaining;
        }
    }
    int pct = pilot_hit ? 100 : (sum_max > 0 ? sum_dmg * 100 / sum_max : 0);
    int threshold = this->object->entity->destroy_threshold;
    if (std::getenv("SC_DAMAGE_LOG") != nullptr) {
        std::string state;
        for (auto &z : health) {
            state += " " + z.first + ":";
            for (auto &s : z.second) {
                int max = 0;
                auto mz = maxima.find(z.first);
                if (mz != maxima.end() && mz->second.count(s.first) != 0) {
                    max = mz->second.at(s.first);
                }
                state += " " + s.first + "=" + std::to_string(s.second) + "/" + std::to_string(max);
            }
        }
        printf("DAMAGE %s#%d now %d%% of %d%% (%d/%d)%s\n", this->actor_name.c_str(), this->actor_id, pct, threshold,
               sum_dmg, sum_max, state.c_str());
    }
    if (pct >= threshold * 8 / 10) {
        this->plane->damaged_smoking = true;
    }
    return pct >= threshold;
}

void SCMissionActors::explodeBlast(SCMissionActors *attacker) {
    static int depth = 0;
    if (this->object == nullptr || this->object->entity == nullptr || this->object->entity->explos == nullptr ||
        this->mission == nullptr || attacker == nullptr) {
        return;
    }
    auto *ex = this->object->entity->explos;
    if (depth >= 8) {
        return;
    }
    depth++;
    this->mission->areaBlast(this->object->position, ex->x, ex->y, attacker, this, EntityType::bomb, ex->objct);
    depth--;
}

void SCMissionActors::hasBeenHit(SCSimulatedObject *weapon, SCMissionActors *attacker) {
    this->last_hit_by = attacker;
    if (this->brain != nullptr) {
        this->brain->just_hit = true;
        this->brain->last_attacker = attacker;
    }
    // seg004 loc_A002 (pilot hit handler): the player's weapon on an aircraft of the player's side raises byte_6E4BD
    if (this->plane != nullptr && this->mission != nullptr && attacker != nullptr && attacker == this->mission->player &&
        attacker != this && this->team_id == attacker->team_id) {
        this->mission->player_hit_friendly = true;
    }
    // loc_A002 runs before the damage (sub_9D910 calls the pilot's +18h, then applies the hit with sub_6C0E0): a
    // friendly AI hit by anything but the player's own weapons calls for help
    if (this->plane != nullptr && this->brain != nullptr && this->mission != nullptr &&
        this->mission->player != nullptr && attacker != this->mission->player && attacker != this) {
        this->brain->hitCall(attacker);
    }
    // an object whose DAMG is 0xFFFF never takes damage (STRIKE.EXE generic collide handler, def+3)
    if (this->plane == nullptr && this->object != nullptr && this->object->entity != nullptr &&
        this->object->entity->indestructible) {
        return;
    }
    // a pilot whose tenth ATRB byte is 3 (pilot +BAh) takes no damage: GOG's aircraft damage routine (ovr089:ca11
    // 032D) jumps over the system damage and the kill test straight to the debris throw of a survived hit
    if (this->plane != nullptr && this->profile != nullptr && this->profile->ai.atrb.EJ == 3) {
        if (this->object->entity->debris_count > 1) {
            int pieces = std::rand() % (this->object->entity->debris_count / 2);
            this->mission->spawnDebris(this->object->entity, this->plane->position, this->plane->worldVelocity(), pieces);
        }
        return;
    }
    int damage = this->weaponDamage(weapon);
    if (damage <= 0) {
        return;
    }
    bool destroyed;
    if (this->plane != nullptr && !this->plane->system_health.empty()) {
        bool blast = weapon->obj->entity_type != EntityType::tracer;
        std::string part = this->hitPart(weapon);
        printf("HIT %s#%d: weapon type %d, damage %d, part %s (at %.1f s)\n", this->actor_name.c_str(), this->actor_id,
               (int) weapon->obj->entity_type, damage, part.empty() ? "(none: 50/25/25)" : part.c_str(),
               this->mission != nullptr ? this->mission->radio_clock : 0.0f);
        destroyed = this->damageAircraft(damage, blast, part);
        this->health -= damage;
    } else {
        // ground objects add the damage up until it reaches DAMG
        this->health -= damage;
        destroyed = this->health <= 0;
    }
    if (this->object->alive == false) {
        return;
    }
    if (destroyed) {
        this->destroyedBy(attacker, weapon);
    } else if (this->plane != nullptr && this->object->entity->debris_count > 1) {
        // sub_9D910 loc_9DCF4: a hit an aircraft survives throws rand(DEBR count / 2) pieces
        int pieces = std::rand() % (this->object->entity->debris_count / 2);
        this->mission->spawnDebris(this->object->entity, this->plane->position, this->plane->worldVelocity(), pieces);
    }
}

// the kill part of the hit handlers: STRIKE.EXE generic +0Ch (sub_3863A) and the aircraft's (sub_9D770). `weapon` is
// null for a collision (sub_44F08), where the killer is the collision partner itself.
void SCMissionActors::destroyedBy(SCMissionActors *attacker, SCSimulatedObject *weapon) {
    if (this->object == nullptr || !this->object->alive) {
        return;
    }
    // one line per death: who died, who killed it and with what (gun round, missile / bomb, nothing = collision or
    // terrain); the comparison with the original's kill handler log (gun_scan.py)
    printf("KILL %s#%d by %s#%d with %s\n", this->actor_name.c_str(), this->actor_id, attacker->actor_name.c_str(),
           attacker->actor_id,
           weapon == nullptr ? (attacker == this ? "crash" : "contact")
                             : (weapon->obj->entity_type == EntityType::tracer ? "gun" : "missile"));
    {
        // kill handler (raw 0xa5ff0, sub_9D770): first the JINF explode-at-once roll; an aircraft that blows up has
        // no time to eject and its pilot says nothing
        bool exploded = this->plane != nullptr && std::rand() % 100 < (int) this->object->entity->explode_chance;
        // then, with an ejection seat (EJEC), the AI pilot bails out and says 09, else it says 0Ah; both through the
        // talk gate (flag 0), which sub_CB45 turns into the enemy cries. Whether he bails out is the pilot file's
        // tenth ATRB byte (GOG kill handler ovr088:c9f6, pilot +BAh): 1 always, 2 never, else the 30% roll
        // (sub_54E4F(1Eh)). Its two free-memory tests (C800h, FFFFh) only pick the low-memory seat.
        int eject_rule = this->profile != nullptr ? this->profile->ai.atrb.EJ : 0;
        // (rule 2 still draws the roll first, as the original does)
        bool bails_out = this->plane != nullptr && !exploded && this->object->entity->can_eject &&
                         (eject_rule == 1 || (std::rand() % 100 < 30 && eject_rule != 2));
        if (bails_out) {
            this->pilot_ejected = true;
            // the kill handler sets flight +96h bit 5 as sub_50FF does: the empty jet has no thrust or aero force
            this->plane->ejected = true;
            printf("AI %s#%d bails out\n", this->actor_name.c_str(), this->actor_id);
            this->mission->spawnEjection(this->object->position, this->plane->worldVelocity(), this->plane->upAxis());
        }
        if (this->plane != nullptr && this->brain != nullptr && !exploded && this->mission->player != nullptr) {
            this->brain->say(bails_out ? 9 : 0x0A);
        }
        this->object->alive = false;
        // the kill handlers (sub_9D770 loc_9D8F5, sub_3863A) throw the model's DEBR count of pieces (sub_3844F)
        {
            Vector3D velocity = this->plane != nullptr ? this->plane->worldVelocity() : Vector3D(0.0f, 0.0f, 0.0f);
            Vector3D position = this->plane != nullptr ? this->plane->position : this->object->position;
            this->mission->spawnDebris(this->object->entity, position, velocity, this->object->entity->debris_count);
        }
        if (this->object->entity->explos != nullptr) {
            SCExplosion *explosion = new SCExplosion(this->object->entity->explos->objct, this->object->position);
            this->mission->explosions.push_back(explosion);
            this->mission->playEffect(weapon != nullptr && weapon->obj->entity_type == EntityType::tracer ? SoundEffectIds::GUN_IMPACT_1 : SoundEffectIds::EXPLOSION_1, this->object->position);
        }
        attacker->score += 100;
        this->mission->scoreKill(this, attacker, weapon);
        if (this->plane != nullptr) {
            attacker->plane_down += 1;
            // kill handler (raw 0xa5ff0): on a roll under the JINF explode chance (rolled above) the aircraft blows up
            // at once instead of falling, and its blast hits whatever is close
            if (exploded) {
                this->is_active = false;
                this->explodeBlast(attacker);
            }
        } else {
            attacker->ground_down += 1;
            // the wreck's explosion damages what is around it
            this->explodeBlast(attacker);
        }
    }

}
SCMissionActors::SCMissionActors() {
    subscription_id = MessageBus::getInstance().subscribeEvent(std::bind(&SCMissionActors::onEvent, this, std::placeholders::_1));
}
SCMissionActors::~SCMissionActors() {
    delete this->brain;
    delete this->smoke;
    if (subscription_id != -1) {
        MessageBus::getInstance().unsubscribe(subscription_id);
    }
}
void SCMissionActors::startSmokeGenerator() {
    RSEntity *entity = this->object->entity;
    if (this->plane != nullptr || this->smoke != nullptr || !entity->has_smoke_generator) {
        return;
    }
    this->smoke = new SCSmokeSet();
    this->smoke->init(&RSSmokeSet::getInstance(), entity->smoke_generator.type, (uint32_t)(uintptr_t)this);
    this->smoke->startGenerator(entity->smoke_generator);
    printf("[SMOKE] %s : générateur SMKG, modèle %u, durée %.2f s, montée %.2f m/s, intervalle %.3f s, chance %u, "
           "suppression %u -> %s\n",
           this->actor_name.c_str(), entity->smoke_generator.type, entity->smoke_generator.duration,
           entity->smoke_generator.rise, entity->smoke_generator.interval, entity->smoke_generator.chance,
           entity->smoke_generator.removeAtEnd, this->smoke->isGeneratorActive() ? "actif" : "inactif (tirage)");
}
void SCMissionActors::updateSmoke(float dt) {
    if (this->smoke == nullptr) {
        return;
    }
    bool was_active = this->smoke->isGeneratorActive();
    if (!this->smoke->emitGenerator(this->object->position, dt)) {
        this->is_hidden = true;
        printf("[SMOKE] %s : fin du générateur SMKG, objet supprimé\n", this->actor_name.c_str());
    } else if (was_active && !this->smoke->isGeneratorActive()) {
        printf("[SMOKE] %s : fin du générateur SMKG, émission arrêtée\n", this->actor_name.c_str());
    }
    this->smoke->update(dt);
}
void SCMissionActors::onEvent(const EventMessage &event) {
    if (auto eventData = dynamic_cast<const MissionEventActorHit*>(&event)) {
        this->onGettingHit(*eventData);
        return;
    }
    if (auto eventData = dynamic_cast<const MissionUpdateEvent*>(&event)) {
        this->onMissionUpdate(*eventData);
        return;
    }
    if (auto eventData = dynamic_cast<const AIRefreshEvent*>(&event)) {
        this->onAIRefresh(*eventData);
        return;
    }
    if (auto eventData = dynamic_cast<const MissionEventActorDestroyed*>(&event)) {
        this->onActorDestroyed(*eventData);
        return;
    }
}
void SCMissionActors::onGettingHit(const MissionEventActorHit &event) {
    if (event.attacker != nullptr && event.target != nullptr && event.target == this) {
        event.weapon->alive = false;
        this->hasBeenHit(event.weapon, event.attacker);
        // the missile's own blast follows the direct hit and also reaches whatever else is close
        event.weapon->detonateBlast({event.weapon->x, event.weapon->y, event.weapon->z});

        // only the missile that hit stops being a threat; a gun hit must not make the AI forget an inbound missile
        // (the original scores every live missile aimed at it, sub_3314)
        if (event.target->weapon_shooted_at_me == event.weapon) {
            event.target->weapon_shooted_at_me = nullptr;
        }
        if (event.target->object->alive == true) {
            if (event.weapon->obj->entity_type == EntityType::tracer) {
                // GOG 58d5:0904: the player's hit sound (slot 9) only in the F1 view (DS:572E == 4); other aircraft
                // slot 10 at their distance
                if (this != this->mission->player || this->mission->cockpit_view) {
                    this->mission->playEffect(this == this->mission->player ? SoundEffectIds::PLAYER_HIT : SoundEffectIds::GUN_IMPACT_1, this->object->position);
                }
            } else {
                if (event.weapon->obj->explos != nullptr && event.weapon->obj->explos->objct != nullptr) {
                    this->mission->explosions.push_back(new SCExplosion(event.weapon->obj->explos->objct, event.weapon->obj->position));
                }
                if (this->object->entity->explos != nullptr && this->object->entity->explos->objct != nullptr) {
                    this->mission->explosions.push_back(new SCExplosion(this->object->entity->explos->objct, this->object->position));
                }
                this->mission->playEffect(SoundEffectIds::EXPLOSION_1, this->object->position);
            }
        }
    }
}
void SCMissionActors::onMissionUpdate(const MissionUpdateEvent &event) {
    /*if (this->is_active == false) {
        return;
    }*/
    if (this->is_destroyed == true && this->is_active == false) {
        return;
    }
    if (this->object == nullptr) {
        return;
    }
    SCMissionActors *ai_actor = this;
    SCMission *mission = event.mission;

    if (ai_actor->object->alive == false && ai_actor->is_destroyed == false) {
        ai_actor->is_destroyed = true;
        // kill points (raw 0x57d60): an aircraft lost with no killer (crashed while fighting) credits its last attacker
        if (!ai_actor->kill_credited && ai_actor->plane != nullptr && ai_actor->brain != nullptr) {
            mission->scoreKill(ai_actor, ai_actor->brain->last_attacker, nullptr);
        }
        MissionEventActorDestroyed destroyed_event;
        destroyed_event.actor = ai_actor;
        destroyed_event.mission = mission;
        this->messageBus.publish(std::make_unique<MissionEventActorDestroyed>(destroyed_event));
    }
    for (auto weapon: ai_actor->weapons_shooted) {
        if (weapon) {
            weapon->Simulate(mission->tps);
        }
    }

    for (auto it = ai_actor->weapons_shooted.begin(); it != ai_actor->weapons_shooted.end(); ) {
        auto weapon = *it;
        if (weapon->alive == false) {
            it = ai_actor->weapons_shooted.erase(it);
            mission->onWeaponRemoved(weapon);
            delete weapon;
            weapon = nullptr;
        } else {
            ++it;
        }
    }

    if (ai_actor->profile == nullptr) {
        // a GRND vehicle runs its own update program like every mission object; its FLY_TO_WP orders drive it
        if (ai_actor->isGroundVehicle() && ai_actor->is_active && !ai_actor->is_destroyed &&
            ai_actor->on_update.size() > 0) {
            SCProg *p = mission->createProg(ai_actor, ai_actor->on_update, ai_actor->object->on_mission_update);
            p->execute();
            delete p;
        }
        return;
    }
    if (ai_actor->profile->radi.info.callsign == "Strike Base") {
        SCProg *p = mission->createProg(ai_actor, ai_actor->on_update, ai_actor->object->on_mission_update);
        p->execute();
        delete p;
        return;
    }
    if (ai_actor->is_active == false) {
        return;
    }

    if (ai_actor->on_update.size() > 0 && ai_actor->is_destroyed == false && ai_actor->override_progs.size() == 0) {
        mission->in_combat = ai_actor->target != nullptr && ai_actor->target == mission->player;
        SCProg *p = mission->createProg(ai_actor, ai_actor->on_update, ai_actor->object->on_mission_update);
        p->execute();
        delete p;
    }

    if (ai_actor->pilot == nullptr || ai_actor == mission->player) {
        return;
    }
    if (ai_actor->plane == nullptr) {
        return;
    }
    
    bool was_finite = std::isfinite(ai_actor->plane->x) && std::isfinite(ai_actor->plane->y) && std::isfinite(ai_actor->plane->z);
    ai_actor->plane->Simulate();
    if (was_finite && !std::isfinite(ai_actor->plane->y)) {
        printf("NAN %s#%d after Simulate: vx=%f vy=%f vz=%f throttle=%d on_ground=%d stall=%d\n", ai_actor->actor_name.c_str(),
               ai_actor->actor_id, ai_actor->plane->vx, ai_actor->plane->vy, ai_actor->plane->vz, ai_actor->plane->GetThrottle(),
               (int) ai_actor->plane->on_ground, (int) ai_actor->plane->wing_stall);
    } else if (!was_finite) {
        static std::set<SCMissionActors *> reported;
        if (reported.insert(ai_actor).second) {
            printf("NAN %s#%d before Simulate (spawned or set non-finite)\n", ai_actor->actor_name.c_str(), ai_actor->actor_id);
        }
    }

    ai_actor->pilot->FlyTo();
    
    Vector3D npos;
    ai_actor->plane->getPosition(&npos);
    
    ai_actor->object->position.x = npos.x;
    ai_actor->object->position.z = npos.z;
    ai_actor->object->position.y = npos.y;
    ai_actor->object->azymuth = 360 - (uint16_t)(ai_actor->plane->azimuthf / 10.0f);
    ai_actor->object->roll = (uint16_t)(ai_actor->plane->twist / 10.0f);
    ai_actor->object->pitch = (uint16_t)(ai_actor->plane->elevationf / 10.0f);
    if (ai_actor->is_destroyed == true && ai_actor->object->position.y < mission->area->getY(ai_actor->object->position.x, ai_actor->object->position.z)) {
        ai_actor->object->alive = false;
        ai_actor->is_active = false;
        mission->explosions.push_back(new SCExplosion(ai_actor->object->entity->explos->objct, ai_actor->object->position));
        mission->playEffect(SoundEffectIds::EXPLOSION_4, ai_actor->object->position);
        if (ai_actor->object->entity->destroyed_object != nullptr && ai_actor->plane == nullptr) {
            ai_actor->object->entity = ai_actor->object->entity->destroyed_object;
        }
    }
}
/**
 * SCMissionActors::onAIRefresh
 *
 * Point d'entree de la decision IA (equivalent AIEntity_MasterTick /
 * AI_TopLevelThink, cf. analysis/AI_SYSTEM.md §4/§6), declenche par
 * SCMission a cadence fixe ~25fps (AIRefreshEvent) plutot qu'a chaque
 * frame reelle du port. Ne s'applique qu'aux acteurs actifs porteurs d'un
 * profil GOAL complet (plane + pilot deja assignes, cf. SCMission.cpp).
 */
void SCMissionActors::onAIRefresh(const AIRefreshEvent &event) {
    if (!this->is_active || this->is_destroyed || this == this->mission->player) {
        return;
    }
    // During the autopilot fly-by GOG's flight keeps its line-up and its formation step (1911:17f2) records nothing:
    // live in MISN-3C, the wingman's leader-nose history after the jump still points along the pre-press heading
    // (he slides 28 deg inward for the first seconds). Thinking here filled the history with the line-up heading.
    if (this->autopilot_held) {
        return;
    }
    if (this->isGroundVehicle() && this->object->alive) {
        this->groundTick(SCAIBrain::TICK_DURATION);
        return;
    }
    if (this->profile == nullptr || !this->profile->ai.isAI) {
        return;
    }
    if (this->profile->ai.goal.empty()) {
        return;
    }
    if (this->plane == nullptr || this->pilot == nullptr) {
        return;
    }
    // The pilot update (loc_5ACC, a per-object method) runs the think (sub_5E53 -> sub_814C) once per frame, and its
    // clock (+175h) adds the frame time. STRIKE.EXE draws at most 25 frames a second (sub_500F6), and under time
    // compression or a time burst it only stretches each frame's time. The engine runs 2, 4 or 6 AI steps per drawn
    // frame instead, so the think runs on one in frame_steps, standing for all of them.
    int steps = (std::max)(1, this->mission->frame_steps);
    if (++this->ai_ticks < steps) {
        return;
    }
    this->ai_ticks = 0;
    this->brain->tick_dt = SCAIBrain::TICK_DURATION * (float) steps;
    // ordre radio accepte : pose l'objectif comme le script (Goal_SetObjective_A307)
    if (!this->override_progs.empty()) {
        SCProg *p = this->mission->createProg(this, this->override_progs, 255);
        p->execute();
        delete p;
        if (this->current_command_executed) {
            this->override_progs.clear();
            this->override_progs.shrink_to_fit();
        }
    }
    this->brain->tick();
}
void SCMissionActors::onActorDestroyed(const MissionEventActorDestroyed &event) {
    SCMissionActors *ai_actor = this;
    SCMission *mission = event.mission;
    if (ai_actor != event.actor) {
        return;
    }

    if (ai_actor->plane != nullptr) {
        printf("Actor's plane is destroyed (%s y=%.0f ground=%.0f alive=%d)\n", ai_actor->actor_name.c_str(),
               ai_actor->plane->y, ai_actor->plane->groundlevel, (int) ai_actor->plane->object->alive);
    }
    if (ai_actor->on_is_destroyed.size() > 0) {
        SCProg *p = mission->createProg(ai_actor, ai_actor->on_is_destroyed, ai_actor->object->on_is_destroyed);
        p->execute();
        delete p;
    }
    if (ai_actor->plane == nullptr) {
        ai_actor->is_active = false;
    }
    if (ai_actor->object->member_name_destroyed != "") {
        RSEntity *entity = mission->LoadEntity(ai_actor->object->member_name_destroyed);
        if (entity != nullptr && ai_actor->object->entity->jdyn == nullptr) {
            ai_actor->object->entity = entity;
        }
    }
    if (ai_actor->object->entity->destroyed_object != nullptr && ai_actor->plane == nullptr) {
        if (ai_actor->object->entity->jdyn == nullptr) {
            ai_actor->object->entity = ai_actor->object->entity->destroyed_object;
        }
    }
    ai_actor->startSmokeGenerator();
    if (ai_actor->target != nullptr) {
        if (ai_actor->target->attacker == ai_actor) {
            ai_actor->target->attacker = nullptr;
        }
    }
}
/**
 * SCMissionActorsPlayer::takeOff
 *
 * Sets the current objective to a take-off objective with the given
 * argument as the target spot ID.
 *
 * @param arg The ID of the target spot to take off from.
 *
 * @return True if the objective was set successfully, false otherwise.
 */
bool SCMissionActorsPlayer::takeOff(uint8_t arg) {
    SCMissionWaypoint *waypoint = new SCMissionWaypoint();
    waypoint->spot = this->mission->mission->mission_data.spots[arg];
    waypoint->objective = new std::string("take off");
    waypoint->order = 0xA1;
    this->mission->waypoints.push_back(waypoint);
    return true;
}
/**
 * SCMissionActorsPlayer::land
 *
 * Sets the current objective to a land objective with the given
 * argument as the target spot ID.
 *
 * @param arg The ID of the target spot to land on.
 *
 * @return True if the objective was set successfully, false otherwise.
 */
bool SCMissionActorsPlayer::land(uint8_t arg) {
    SCMissionWaypoint *waypoint = new SCMissionWaypoint();
    waypoint->spot = this->mission->mission->mission_data.spots[arg];
    waypoint->objective = new std::string("landing");
    waypoint->order = 0xA2;
    waypoint->spot_id = arg;
    this->mission->waypoints.push_back(waypoint);
    return true;
}
/**
 * Sets the current objective to a fly-to-waypoint objective with the given
 * argument as the target waypoint ID.
 *
 * @param arg The ID of the target waypoint to fly to.
 *
 * @return True if the objective was set successfully, false otherwise.
 */
bool SCMissionActorsPlayer::flyToWaypoint(uint8_t arg) {
    SCMissionWaypoint *waypoint = new SCMissionWaypoint();
    if (arg >= this->mission->mission->mission_data.spots.size()) {
        return false; // Invalid waypoint ID
    }
    waypoint->spot = this->mission->mission->mission_data.spots[arg];
    waypoint->objective = new std::string("Fly to\nWay Point");
    waypoint->order = 0xA5;
    this->mission->waypoints.push_back(waypoint);
    return true;
}
/**
 * SCMissionActorsPlayer::flyToArea
 *
 * Sets the current objective to a fly-to-waypoint objective with the given
 * argument as the target waypoint ID.
 *
 * @param arg The ID of the target waypoint to fly to.
 *
 * @return True if the objective was set successfully, false otherwise.
 */
bool SCMissionActorsPlayer::flyToArea(uint8_t arg) {
    SCMissionWaypoint *waypoint = new SCMissionWaypoint();
    waypoint->spot = this->mission->mission->mission_data.spots[arg];
    waypoint->objective = new std::string("Fly to\nWay Area");
    waypoint->order = 0xA6;
    this->mission->waypoints.push_back(waypoint);
    return true;
}

/**
 * SCMissionActorsPlayer::setMessage
 *
 * Sets the current objective to display a message with the given
 * argument as the message ID.
 *
 * @param arg The ID of the message to display.
 *
 * @return True if the objective was set successfully, false otherwise.
 */
bool SCMissionActorsPlayer::setMessage(uint8_t arg) {
    if (arg >= this->mission->mission->mission_data.messages.size()) {
        return true;
    }
    std::transform(this->mission->mission->mission_data.messages[arg]->begin(), this->mission->mission->mission_data.messages[arg]->end(), this->mission->mission->mission_data.messages[arg]->begin(), ::tolower);
    if (this->mission->waypoints.size() > 0) {
        this->mission->waypoints.back()->message = this->mission->mission->mission_data.messages[arg];
    }
    return true;
}

void SCMissionActorsPlayer::hasBeenHit(SCSimulatedObject *weapon, SCMissionActors *attacker) {
    if (this->object->alive == false) {
        return;
    }
    this->last_hit_by = attacker;
    if (this->mission != nullptr) {
        this->mission->player_hit = true;
    }
    if (this->plane != nullptr) {
        // GOG's hit handler (ovr089, listing sub_9D910 loc_9DBE0) sets the player-hit byte (byte_6E4CF); the plane
        // update then starts the 1 s hit shake (listing loc_3E115)
        this->plane->hit_shake_timer88 = 0x100;
    }
    // an object whose DAMG is 0xFFFF never takes damage (STRIKE.EXE generic collide handler, def+3)
    if (this->plane == nullptr && this->object != nullptr && this->object->entity != nullptr &&
        this->object->entity->indestructible) {
        return;
    }
    int damage = this->weaponDamage(weapon);
    if (damage <= 0) {
        return;
    }
    bool destroyed;
    if (this->plane != nullptr && !this->plane->system_health.empty()) {
        bool blast = weapon->obj->entity_type != EntityType::tracer;
        std::string part = this->hitPart(weapon);
        printf("HIT %s#%d: weapon type %d, damage %d, part %s (at %.1f s)\n", this->actor_name.c_str(), this->actor_id,
               (int) weapon->obj->entity_type, damage, part.empty() ? "(none: 50/25/25)" : part.c_str(),
               this->mission != nullptr ? this->mission->radio_clock : 0.0f);
        destroyed = this->damageAircraft(damage, blast, part);
        this->health -= damage;
    } else {
        // ground objects add the damage up until it reaches DAMG
        this->health -= damage;
        destroyed = this->health <= 0;
    }
    
    if (destroyed && this->object->alive && this->mission != nullptr && this->mission->invulnerable_player) {
        // test harness: count the kill that would have happened and repair the aircraft
        this->mission->player_saved_from_kill++;
        if (this->plane != nullptr) {
            for (auto &sys : this->object->entity->sysm) {
                for (auto &sub : sys.second) {
                    this->plane->system_health[sys.first][sub.first] = sub.second;
                }
            }
        }
        return;
    }
    if (destroyed && this->object->alive) {
        this->object->alive = false;
        if (this->object->entity->explos != nullptr) {
            SCExplosion *explosion = new SCExplosion(this->object->entity->explos->objct, this->object->position);
            this->mission->explosions.push_back(explosion);
            this->mission->playEffect(weapon != nullptr && weapon->obj->entity_type == EntityType::tracer ? SoundEffectIds::GUN_IMPACT_1 : SoundEffectIds::EXPLOSION_1, this->object->position);
        }
        attacker->score += 100;
        this->mission->scoreKill(this, attacker, weapon);
        if (this->plane != nullptr) {
            attacker->plane_down += 1;
            // kill handler (raw 0xa5ff0), player branch: the same JINF explode-at-once roll as the AI (entity +0x64);
            // the plane blows up where it is (flag 0x1637) instead of falling, so there is no time to eject
            if (!this->plane->ejected && std::rand() % 100 < (int) this->object->entity->explode_chance) {
                printf("player blown up\n");
                this->plane->blown_up = true;
                this->plane->crached = true;
                // no EXPL blast for the player's own wreck (destroy handler raw 0x3b646)
            }
        } else {
            attacker->ground_down += 1;
        }
    }
}
/**
 * SCMissionActorsPlayer::setObjective
 *
 * Le script de mission du joueur est une liste continue d'objectifs
 * executee UNE SEULE FOIS au chargement de la mission (script
 * d'initialisation) — pas un etat re-evalue en continu comme pour l'IA
 * (GOAL/AIRefresh, cf. SCMissionActors::executeGoalAction). Chaque objectif
 * doit donc etre execute immediatement ici, au moment ou il est pose, pour
 * creer le SCMissionWaypoint correspondant (takeOff/land/flyToWaypoint/...
 * sont surcharges cote joueur pour ca, pas pour piloter).
 */
bool SCMissionActorsPlayer::setObjective(prog_op command, uint8_t arg) {
    switch (command) {
        case OP_SET_OBJ_TAKE_OFF:
            this->current_command_executed = this->takeOff(arg);
        break;
        case OP_SET_OBJ_LAND:
            this->current_command_executed = this->land(arg);
        break;
        case OP_SET_OBJ_FLY_TO_WP:
            this->current_command_executed = this->flyToWaypoint(arg);
        break;
        case OP_SET_OBJ_FLY_TO_AREA:
            this->current_command_executed = this->flyToArea(arg);
        break;
        default:
        break;
    }
    this->current_command = command;
    this->current_command_arg = arg;
    return !this->current_command_executed;
}

bool SCMissionActorsStrikeBase::setMessage(uint8_t arg) {
    RadioMessages *msg = new RadioMessages();
    msg->message = this->profile->radi.msgs[arg];
    if (this->mission->sound.inGameVoices.size() > 0) {
        if (this->mission->sound.inGameVoices.find(this->profile->radi.spch) == this->mission->sound.inGameVoices.end()) {
            printf("No voice found for %d\n", this->profile->radi.spch);
        }
        if (this->mission->sound.inGameVoices[this->profile->radi.spch]->messages.find(arg) == this->mission->sound.inGameVoices[this->profile->radi.spch]->messages.end()) {
            printf("No message found for %d\n", arg);
        }
        MemSound *message_sound = this->mission->sound.inGameVoices[this->profile->radi.spch]->messages[arg];
        msg->sound = message_sound;
    }
    this->mission->queueRadio(msg);
    if (arg == 20) {
        this->mission->mission_over = true;
        this->mission->mission_won = true;
    } else if (arg == 21) {
        this->mission->mission_over = true;
        this->mission->mission_won = false;
    } else if (arg == 22) {
        this->mission->mission_over = true;
        this->mission->mission_won = false;
    }
    return true;
}
/*
@TODO
Fly to#Precise Way
Defend#Point
Follow#Leader
*/
SCMissionActors *SCMissionActorsSwpn::findTarget() {
    SCMissionActors *nearest = nullptr;
    float nearest_distance = (float)this->object->entity->swpn_data->detection_range;
    for (auto actor : this->mission->actors) {
        bool active = actor->is_active || actor == this->mission->player;
        if (actor->plane == nullptr || !active || actor->is_destroyed || !actor->object->alive) {
            continue;
        }
        if (actor->object->entity == nullptr || actor->object->entity->target_type != 1) {
            continue;
        }
        if (actor->team_id == this->team_id || actor->plane->ejected) {
            continue;
        }
        float distance = (actor->plane->position - this->object->position).Length();
        if (distance <= nearest_distance) {
            nearest_distance = distance;
            nearest = actor;
        }
    }
    return nearest;
}

void SCMissionActorsSwpn::fireMissile() {
    RSEntity *weapon_entity = this->object->entity->swpn_data->weapon_entity;
    Vector3D target_position = this->target->plane->position;
    float ground = this->mission->area->getY(target_position.x, target_position.z);
    if (target_position.y - ground <= 305.0f) {
        printf("SWPN %s#%d missile refused %s height=%.0f\n", this->actor_name.c_str(), this->actor_id,
               this->target->actor_name.c_str(), target_position.y - ground);
        return;
    }
    Vector3D start = this->object->position;
    start.y += 2.0f * (float)this->object->entity->swpn_data->launch_offset;
    Vector3D direction = target_position - start;
    direction.Normalize();
    SCSimulatedObject *missile = new SCSimulatedObject();
    missile->obj = weapon_entity;
    missile->target = this->target;
    missile->shooter = this;
    missile->mission = this->mission;
    missile->guidance = true;
    missile->x = start.x;
    missile->y = start.y;
    missile->z = start.z;
    missile->vx = direction.x;
    missile->vy = direction.y;
    missile->vz = direction.z;
    this->weapons_shooted.push_back(missile);
    this->mission->onWeaponSpawned(missile);
    printf("SWPN %s#%d fire missile at %s ammo=%d max_speed=%.1f accel=%.1f turn=%.1f flight_time=%d fuse=%d\n",
           this->actor_name.c_str(), this->actor_id, this->target->actor_name.c_str(),
           this->object->entity->swpn_data->weapons_round - 1, weapon_entity->dynn_miss->velovity_m_per_sec,
           weapon_entity->dynn_miss->acceleration, weapon_entity->dynn_miss->turn_degre_per_sec,
           weapon_entity->missile_flight_time, weapon_entity->missile_fuse_radius);
    this->object->entity->swpn_data->weapons_round--;
    this->fire_delay = this->object->entity->swpn_data->fire_interval;
}

void SCMissionActorsSwpn::fireGun() {
    auto *data = this->object->entity->swpn_data;
    RSEntity *weapon_entity = data->weapon_entity;
    auto *tracer = weapon_entity->tracer_info;
    float dt = GameTimer::getInstance().getDeltaTime();
    Vector3D delta = this->target->plane->position - this->object->position;
    float dist = delta.Length();
    float flight_time = dist / tracer->muzzle_speed;
    // lead = target velocity x shell flight time (STRIKE.EXE 0x48467..0x484CC); worldVelocity is per second, like
    // muzzle_speed, so no frame time belongs here (it cut the lead to about 1/25)
    Vector3D lead = this->target->plane->worldVelocity() * flight_time;

    int spread = (int)data->dispersion * (std::rand() % 32768) / 32768 + (int)delta.y / 100;
    float offset = dist * (float)spread / 200.0f;
    if (spread & 1) {
        offset = -offset;
    }
    Vector3D wing = {this->target->plane->ptw.v[0][0], this->target->plane->ptw.v[0][1],
                     this->target->plane->ptw.v[0][2]};
    Vector3D direction = delta + lead + wing * offset;
    direction.Normalize();

    float speed = tracer->muzzle_speed;
    int jitter = (int)(tracer->speed_jitter * 256.0f);
    speed += (float)(2 * jitter * (std::rand() % 32768) / 32768 - jitter) / 256.0f;
    Vector3D velocity = direction * speed;
    Vector3D position = this->object->position + direction * (float)data->launch_offset;
    position = position + velocity * (tracer->shooter_speed_part * dt);

    GunSimulatedObject *shell = new GunSimulatedObject();
    shell->obj = weapon_entity;
    shell->shooter = this;
    shell->mission = this->mission;
    shell->x = position.x;
    shell->y = position.y;
    shell->z = position.z;
    shell->vx = velocity.x;
    shell->vy = velocity.y;
    shell->vz = velocity.z;
    this->weapons_shooted.push_back(shell);
    this->mission->onWeaponSpawned(shell);
    this->mission->playOrUpdateEffect(SoundEffectIds::TURRET_FIRE, this, (this->object->position - SCRenderer::getInstance().getCamera()->getPosition()).Length());
    printf("SWPN %s#%d fire gun at %s d=%.0f speed=%.0f ammo=%d\n", this->actor_name.c_str(), this->actor_id,
           this->target->actor_name.c_str(), dist, speed, data->weapons_round - 1);
    data->weapons_round--;
    this->fire_delay = data->fire_interval;
    // GOG 4fbb:0655: a round at the player from within 2000 raises DS:164Ch and holds it 16 ticks (DS:295Ah)
    if (this->target == this->mission->player && dist < 2000.0f) {
        this->mission->gun_site_fire_at_player = true;
        this->mission->gun_site_fire_hold = 16;
    }
}

void SCMissionActorsSwpn::onMissionUpdate(const MissionUpdateEvent &event) {
    if (!this->is_destroyed && this->is_active) {
        // GOG's site tick 4fbb:0097 raises DS:1647 for an enemy site on every tick (the music's ground flag)
        if (this->team_id == 255) {
            this->mission->enemy_site_tick = true;
        }
        // GOG's site tick 4fbb:00bf: while DS:295Ah counts down, DS:164Ch stays raised
        if (this->mission->gun_site_fire_hold > 0) {
            this->mission->gun_site_fire_at_player = true;
            this->mission->gun_site_fire_hold--;
        }
        this->updateFire();
    }
    SCMissionActors::onMissionUpdate(event);
}

// cos²(élévation) <= cos 15° : cible à au moins 10,6° au-dessus de l'horizon
bool SCMissionActorsSwpn::inFiringArc(const Vector3D &to_target) {
    float horizontal_part = to_target.x * to_target.x + to_target.z * to_target.z;
    const float max_horizontal_part = cosf(15.0f * (float)M_PI / 180.0f);
    return horizontal_part <= max_horizontal_part;
}

void SCMissionActorsSwpn::updateFire() {
    auto *data = this->object->entity->swpn_data;
    if (data->weapon_entity == nullptr) {
        this->target = nullptr;
        return;
    }
    // loc_43491: the tick counter (sub_4FB46 on +5Bh, its 10-tick flag at +63h) runs before the reload test
    this->frames++;
    if (this->fire_delay > 0.0f) {
        this->fire_delay -= GameTimer::getInstance().getDeltaTime();
        return;
    }
    if (this->frames % 10 == 0) {
        // loc_434BF: only the 10-tick search of an enemy weapon raises byte_6E4C2, whatever rounds it has left
        if (this->team_id == 255 && this->mission != nullptr) {
            this->mission->enemy_ground_active = true;
        }
        SCMissionActors *previous = this->target;
        this->target = this->findTarget();
        if (this->target != previous) {
            printf("SWPN %s#%d target=%s ammo=%d detection=%d range=%d interval=%.2f launcher=%d weapon=%s\n",
                   this->actor_name.c_str(), this->actor_id,
                   this->target != nullptr ? this->target->actor_name.c_str() : "none", data->weapons_round,
                   data->detection_range, data->effective_range, data->fire_interval, data->missile_launcher,
                   data->weapon_name.c_str());
        }
    }
    // the target is only searched every 10 frames: drop one that was shot down (or lost its plane) in between
    if (this->target != nullptr && (this->target->plane == nullptr || this->target->is_destroyed ||
                                    this->target->object == nullptr || !this->target->object->alive)) {
        this->target = nullptr;
    }
    if (this->target == nullptr) {
        return;
    }
    Vector3D to_target = this->target->plane->position - this->object->position;
    this->aiming_vector = to_target;
    float distance = to_target.Length();
    to_target.Normalize();
    if (distance >= (float)data->effective_range || !this->inFiringArc(to_target)) {
        printf("SWPN %s#%d drop %s distance=%.0f range=%d elevation=%.1f\n", this->actor_name.c_str(),
               this->actor_id, this->target->actor_name.c_str(), distance, data->effective_range,
               asinf(to_target.y) * 180.0f / (float)M_PI);
        this->target = nullptr;
        return;
    }
    // loc_436E5: an empty site keeps searching and tracking, it only stops firing
    if (data->weapons_round <= 0) {
        return;
    }
    if (data->missile_launcher != 0) {
        this->fireMissile();
    } else {
        this->fireGun();
    }
}
