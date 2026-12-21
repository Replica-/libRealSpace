#include "precomp.h"
#include <limits>
#include "SCMission.h"
#include "SCAIBrain.h"
#include "../engine/gametimer.h"

SCMission::SCMission() {
    this->camera_director = new SCCameraDirector();
    this->last_time = SDL_GetTicks();
    this->last_tick = 0;
    this->tick_counter = 0;
    this->tps = 0;
    this->digital_fx = SCGameOptions::get(SCGameOptions::DIGITAL_FX);
    this->music_applied = SCGameOptions::get(SCGameOptions::MUSIC);
    this->sound_applied = SCGameOptions::get(SCGameOptions::SOUND_FX);
}
SCMission::SCMission(std::string mission_name, std::unordered_map<std::string, RSEntity *> *objCache) {
    this->camera_director = new SCCameraDirector();
    this->mission_name = mission_name;
    this->obj_cache = objCache;
    this->last_time = SDL_GetTicks();
    this->last_tick = 0;
    this->tick_counter = 0;
    this->tps = 0;
    this->digital_fx = SCGameOptions::get(SCGameOptions::DIGITAL_FX);
    this->music_applied = SCGameOptions::get(SCGameOptions::MUSIC);
    this->sound_applied = SCGameOptions::get(SCGameOptions::SOUND_FX);
    this->loadMission();
    subscription_id = this->messageBus.subscribeEvent(std::bind(&SCMission::onEvent, this, std::placeholders::_1));
}
SCMission::~SCMission() {
    if (subscription_id != -1) {
        this->messageBus.unsubscribe(subscription_id);
    }
    this->cleanup();
}
void SCMission::cleanup() {
    if (this->camera_director != nullptr) {
        delete this->camera_director;
        this->camera_director = nullptr;
    }
    if (this->mission != nullptr) {
        delete this->mission;
        this->mission = nullptr;
    }
    if (this->area != nullptr) {
        delete this->area;
        this->area = nullptr;
    }
    
    for (auto actor : this->actors) {
        delete actor;
    }
    this->actors.clear();
    this->actors.shrink_to_fit();
    for (auto wp : this->waypoints) {
        delete wp;
    }
    this->waypoints.clear();
    this->waypoints.shrink_to_fit();
    for (auto &ejection : this->ai_ejections) {
        delete ejection.seat;
        delete ejection.chute;
    }
    this->ai_ejections.clear();
    for (auto *piece : this->debris) {
        delete piece;
    }
    this->debris.clear();
    this->messageBus.reset();
}

// Autopilot on the player's OBJ_LAND nav point (STRIKE.EXE sub_7A79E case 0xA2 -> sub_7A054 mode 1): after the jump
// to the approach point, the player gets the same landing behaviour as the AI (start sub_75746, tick sub_75C18):
// placed on the approach, flown down the glide path to the touchdown spot, rolled out and stopped.
bool SCMission::startPlayerAutoland(uint8_t approach, uint8_t touchdown) {
    SCMissionActors *p = this->player;
    if (p == nullptr || p->plane == nullptr || p->profile == nullptr || this->player_autoland != nullptr) {
        return false;
    }
    if (p->pilot == nullptr) {
        p->pilot = new SCPilot();
        p->pilot->actor = p;
        p->pilot->plane = p->plane;
    }
    this->player_autoland = new SCAIBrain(p);
    // LandingBehavior start (raw 0x7c518): the player's automatic landing costs 35 points
    this->kill_score -= 35.0f;
    this->autoland_approach = approach;
    this->autoland_touchdown = touchdown;
    if (p->plane->GetWheel() == 0) {
        p->plane->SetWheel();
    }
    printf("MISSION: atterrissage automatique, approche %d, toucher %d\n", approach, touchdown);
    return true;
}

// An AI pilot who bails out leaves the jet on an ejection seat (sub_A6DF2: the EJEC object named by the jet, launched
// along the jet's up axis), then the seat is replaced by a parachute (loc_4F351), like the player's own ejection.
void SCMission::spawnEjection(Vector3D position, Vector3D velocity, Vector3D up) {
    AIEjection ejection;
    ejection.seat = new EjectionSeatSimulatedObject();
    ejection.seat->mission = this;
    ejection.seat->launch(position, velocity, up);
    this->ai_ejections.push_back(ejection);
}

void SCMission::spawnDebris(RSEntity *model, Vector3D position, Vector3D velocity, int count) {
    if (model == nullptr || model->debris_pieces.empty() || count <= 0 || this->area == nullptr) {
        return;
    }
    // sub_54E1C(n): rand() * 2n / 32768 - n
    auto spread = [](int n) -> float {
        return (float) ((std::rand() % 32768) * 2 * n / 32768 - n);
    };
    Vector3D base = velocity * (153.0f / 256.0f);
    printf("DEBRIS %d pieces from a table of %zu\n", count, model->debris_pieces.size());
    for (int i = 0; i < count; i++) {
        const RSEntity::DEBRIS_PIECE &piece = model->debris_pieces[std::rand() % model->debris_pieces.size()];
        if (piece.objct == nullptr) {
            continue;
        }
        // DEBR entries are in the SC frame (x east, y north, z up); the engine's world has y up and z south
        Vector3D offset = {spread(piece.position_spread[0]), spread(piece.position_spread[2]),
                           -spread(piece.position_spread[1])};
        Vector3D kick = {(float) piece.velocity_base[0] + spread(piece.velocity_spread[0]),
                         (float) piece.velocity_base[2] + spread(piece.velocity_spread[2]),
                         -((float) piece.velocity_base[1] + spread(piece.velocity_spread[1]))};
        Vector3D v = base + kick;
        DebrisSimulatedObject *object = new DebrisSimulatedObject();
        object->obj = piece.objct;
        object->mission = this;
        object->x = position.x + offset.x;
        object->y = position.y + offset.y;
        object->z = position.z + offset.z;
        float tps = 30.0f;
        if (this->player != nullptr && this->player->plane != nullptr && this->player->plane->tps > 0) {
            tps = (float) this->player->plane->tps;
        }
        // AgravSimulatedObject keeps its velocity per frame
        object->vx = v.x / tps;
        object->vy = v.y / tps;
        object->vz = v.z / tps;
        object->weight = (float) piece.objct->weight_in_kg;
        object->lifetime_left = (float) piece.objct->debris_lifetime;
        object->azimuthf = (float) (std::rand() % 360) * (float) M_PI / 180.0f;
        this->debris.push_back(object);
    }
}

void SCMission::renderEjections() {
    for (auto piece : this->debris) {
        if (piece->alive) {
            piece->Render();
        }
    }
    for (auto &ejection : this->ai_ejections) {
        if (ejection.seat->alive) {
            ejection.seat->Render();
        }
        if (ejection.chute != nullptr && ejection.chute->alive) {
            ejection.chute->Render();
        }
    }
}

void SCMission::updateEjections(float tps, bool render) {
    if (tps <= 0) {
        return;
    }
    for (auto it = this->debris.begin(); it != this->debris.end();) {
        SCSimulatedObject *piece = *it;
        if (piece->alive) {
            piece->Simulate(tps);
        }
        if (!piece->alive) {
            delete piece;
            it = this->debris.erase(it);
            continue;
        }
        if (render) {
            piece->Render();
        }
        ++it;
    }
    for (auto &ejection : this->ai_ejections) {
        if (ejection.seat->alive) {
            ejection.seat->Simulate(tps);
            if (render) {
                ejection.seat->Render();
            }
        }
        if (ejection.chute == nullptr && ejection.seat->alive && ejection.seat->readyForChute()) {
            // loc_4F412: the chute takes the seat's position and velocity, and the seat is no longer drawn
            ejection.chute = new EjectedPilotSimulatedObject();
            ejection.chute->x = ejection.seat->x;
            ejection.chute->y = ejection.seat->y;
            ejection.chute->z = ejection.seat->z;
            ejection.chute->vx = ejection.seat->vx;
            ejection.chute->vy = ejection.seat->vy;
            ejection.chute->vz = ejection.seat->vz;
            ejection.chute->mission = this;
            ejection.seat->alive = false;
        }
        if (ejection.chute != nullptr && ejection.chute->alive) {
            ejection.chute->Simulate(tps);
            if (render) {
                ejection.chute->Render();
            }
        }
    }
}
// Cockpit_ReadControlsFrame_8F720 : avions du camp ennemi (+0x50 == 0xFF) -> PilotProfile_RescaleSkillByDifficulty_12FC9,
// FL, AG, AA du fichier decales a droite de word_7235F (0 = intacts, 1 = moitie, 2 = quart)
void SCMission::applyDifficulty() {
    int shift = (std::clamp)(this->difficulty, 0, 2);
    for (auto actor : this->actors) {
        if (actor->plane == nullptr || actor->profile == nullptr || actor->team_id != 255) {
            continue;
        }
        AI_ATTR &file = actor->profile->ai.atrb_file;
        actor->profile->ai.atrb.FL = file.FL >> shift;
        actor->profile->ai.atrb.AG = file.AG >> shift;
        actor->profile->ai.atrb.AA = file.AA >> shift;
    }
}
RSProf *SCMission::LoadProfile(std::string name) {
    RSProf *profile = new RSProf();
    std::string filename = Assets.intel_root_path+ name + ".IFF";
    TreEntry *profile_tre = Assets.GetEntryByName(filename);
    if (profile_tre != nullptr) {
        profile->InitFromRAM(profile_tre->data, profile_tre->size);
    } else {
        printf("Unable to load profile %s\n", name.c_str());
        return nullptr;
    }
    return profile;
}
void SCMission::onEvent(const EventMessage &event) {
    if (dynamic_cast<const MusicUpdateEvent *>(&event) != nullptr) {
        this->onMusicUpdate();
        return;
    }
    auto destroyed_event = dynamic_cast<const MissionEventActorDestroyed *>(&event);
    if (destroyed_event != nullptr) {
        this->onActorDestroyed(destroyed_event->actor);
    }
}

void SCMission::respawnActor(SCMissionActors *actor) {
    printf("MISSION: %s#%d remis à l'état de création par la scène\n", actor->actor_name.c_str(), actor->actor_id);
    *actor->object = actor->creation_part;
    MISN_PART *part = actor->object;
    actor->is_destroyed = false;
    actor->health = part->entity->health;
    actor->team_id = part->team;
    actor->target = nullptr;
    actor->attacker = nullptr;
    actor->escort_of = nullptr;
    actor->last_hit_by = nullptr;
    actor->weapon_shooted_at_me = nullptr;
    actor->current_target = SCMissionActors::NO_TARGET;
    actor->current_command = prog_op::OP_NOOP;
    actor->current_command_arg = 0;
    actor->current_command_arg2 = 0xFF;
    actor->current_command_executed = false;
    actor->prog_executed = false;
    actor->taken_off = false;
    actor->executed_opcodes.clear();
    actor->wait_timer = 0.0f;
    delete actor->smoke;
    actor->smoke = nullptr;
    /*if (actor->brain != nullptr) {
        delete actor->brain;
        actor->brain = new SCAIBrain(actor);
    }*/
    if (actor->plane == nullptr) {
        return;
    }
    for (auto weapon : actor->plane->weaps_object) {
        this->onWeaponRemoved(weapon);
    }
    delete actor->plane;
    actor->plane = nullptr;
    delete actor->pilot;
    actor->pilot = nullptr;
    this->createAiPlane(actor);
}

void SCMission::createAiPlane(SCMissionActors *actor) {
    MISN_PART *part = actor->object;
    actor->pilot = new SCPilot();
    actor->pilot->actor = actor;
    BoudingBox *bb = actor->object->entity->GetBoudingBpx();

    actor->plane = new SCJetpPlane(
        actor->object->entity->jdyn->max_g,
        -(float)actor->object->entity->jdyn->max_g / 2.0f,
        40.0f,
        60.0f,
        (float)actor->object->entity->jdyn->pitch_rate_limit_dps / 2.0f,
        (float)actor->object->entity->jdyn->rate_limit_dps / 2.0f,
        actor->object->entity->wing_area,
        (float)actor->object->entity->weight_in_kg,
        (float)actor->object->entity->jdyn->fuel_capacity,
        (float)actor->object->entity->thrust_in_newton,
        sqrtf(actor->object->entity->wing_area / ((float)M_PI * 0.83f * actor->object->entity->jdyn->induced_drag_k)),
        actor->object->entity->jdyn->induced_drag_k,
        (int)actor->object->entity->jdyn->stall_speed_ms,
        this->area,
        part->position.x,
        part->position.y,
        part->position.z);
    actor->plane->yaw = (360 - part->azymuth) * 10.0f;
    SCMissionActors::applyGogSystemTable(actor->object->entity);
    for (auto &sys : actor->object->entity->sysm) {
        for (auto &subsys : sys.second) {
            actor->plane->system_health[sys.first][subsys.first] = subsys.second;
        }
    }
    part->weapon_load.shrink_to_fit();
    if (part->weapon_load.size() > 0) {
        std::string weapon_path_name = Assets.object_root_path + part->weapon_load + ".IFF";
        std::transform(weapon_path_name.begin(), weapon_path_name.end(), weapon_path_name.begin(), ::toupper);
        TreEntry *weapon_entry = Assets.GetEntryByName(weapon_path_name.c_str());
        part->entity->weaps.clear();
        part->entity->weaps.shrink_to_fit();
        part->entity->parseREAL_OBJT_JETP(weapon_entry->data, weapon_entry->size);
    }
    actor->plane->object = part;
    actor->plane->InitLoadout();
    actor->plane->pilot = actor;
    
    if (abs(this->area->getY(part->position.x, part->position.z) - part->position.y) <= 10) {
        part->position.y = this->area->getY(part->position.x, part->position.z);
    }
    actor->plane->on_ground = part->speed == 0;
    if (part->position.y < this->area->getY(part->position.x, part->position.z)) {
        actor->plane->on_ground = true;
    }
    if (actor->plane->on_ground) {
        if (actor->plane->GetWheel() == 0) {
            actor->plane->SetWheel();
        }
    }
    if (!actor->plane->on_ground) {
        // spawned in flight: gear up (the pilot no longer raises it by itself once airborne)
        actor->pilot->CmdGearUp();
        if (actor->plane->GetWheel() != 0) {
            actor->plane->SetWheel();
        }
        actor->plane->SetThrottle(100);
        actor->pilot->target_climb = (int)(part->position.y);
        actor->plane->vz = -20;
        float spawn_yaw = tenthOfDegreeToRad(actor->plane->yaw);
        float spawn_speed = (float)part->speed;
        actor->plane->velocity = Vector3D(-sinf(spawn_yaw) * spawn_speed, 0.0f, -cosf(spawn_yaw) * spawn_speed);
        actor->pilot->target_azimut = actor->plane->azimuthf / 10.0f;
        actor->pilot->target_speed = -20;
    } else {
        actor->plane->SetThrottle(0);
        actor->pilot->target_climb = 0;
        actor->plane->vz = 0;
        actor->pilot->target_azimut = actor->plane->azimuthf / 10.0f;
        actor->pilot->target_speed = 0;
    }
    actor->pilot->plane = actor->plane;
}
void SCMission::loadMission() {
    
    this->difficulty = Config::getInstance().getInt("Gameplay", "difficulty", 0);
    std::string miss_file_name = Assets.mission_root_path + this->mission_name; 
    std::transform(miss_file_name.begin(), miss_file_name.end(), miss_file_name.begin(), ::toupper);
    TreEntry *mission_tre = Assets.GetEntryByName(miss_file_name.c_str());
    this->mission = new RSMission();
    this->mission->InitFromRAM(mission_tre->data, mission_tre->size);
    if (GameState.training_active) {
        SCTrainingMenu::applyTraining(this->mission, GameState.training);
    }

    TreEntry *intel_tre = Assets.GetEntryByName(Assets.intel_root_path + "INTEL.IFF");
    if (intel_tre != nullptr) {
        this->intel.InitFromRAM(intel_tre->data, intel_tre->size);
    }
    // GOG's INTL loader (FUN_a000_068f) reads NUMS only from a VERS 6 file; the CD's INTEL.IFF is VERS 2, so GOG
    // always runs on its built-in ranges (DS:4E39..4E51, read in the original's RAM). Two differ from the CD file:
    // the gun range (1400, file 1800) and the height limit of two behaviours (8333, file 25000).
    if (this->intel.version != 6) {
        this->intel.range_gun = 1400.0f;
        this->intel.range_medium = 4000;
        this->intel.range_far = 45000;
        this->intel.range_close = 1800;
        this->intel.range_long = 17700;
        this->intel.range_ground = 5000;
        this->intel.unknown_range = 8333;
    }


    std::string area_filename = Assets.mission_root_path+this->mission->mission_data.world_filename + ".IFF";
    std::transform(area_filename.begin(), area_filename.end(), area_filename.begin(), ::toupper);   
    this->world = new RSWorld();
    TreEntry *treEntry = NULL;
    treEntry = Assets.GetEntryByName(area_filename.c_str());
    if (treEntry != NULL) {
        this->world->InitFromRAM(treEntry->data, treEntry->size);
    }
    if (this->world->has_light) {
        Renderer.setObjectLight(this->world->light_ambient_weight, this->world->light_weight,
                                this->world->light_direction[0], this->world->light_direction[1],
                                this->world->light_direction[2]);
    }
    std::string area_fn = this->world->tera+".PAK";
    std::transform(area_fn.begin(), area_fn.end(), area_fn.begin(), ::toupper);
    this->area = new RSArea();
    this->area->InitFromPAKFileName(area_fn.c_str());

    Renderer.InvalidateAABBCache();           // ou InvalidateAABBCache(oldArea);
    Renderer.PrecomputeAABBs(this->area, 0, 1);  // optionnel: pré-calc LOD 0-1

    for (auto &area_entity: this->area->objects) {
        area_entity.entity = LoadEntity(area_entity.name);
    }
    for (auto scene : this->mission->mission_data.scenes) {
        this->scenes.push_back(new SCMissionScene(this, scene));
    }
    int cpt_actor=0;
    for (auto part : mission->mission_data.parts) {
        int search_id = 0;
        if (part->entity == nullptr) {
            part->entity = LoadEntity(part->member_name);
        }
        for (auto cast : mission->mission_data.casting) {
            if (part->id == search_id) {
                SCMissionActors *actor = new SCMissionActors();
                if (cast->actor == "PLAYER") {
                    actor = new SCMissionActorsPlayer();
                    if (part->area_id != 255 && part->placement == 0) {
                        Vector3D correction = this->mission->mission_data.areas[part->area_id]->position;
                        part->position.x += correction.x;
                        part->position.y += correction.y;
                        part->position.z += correction.z;
                    }
                } else if (cast->actor == "STRIBASE") {
                    actor = new SCMissionActorsStrikeBase();
                } else if (part->entity != nullptr && part->entity->entity_type == EntityType::swpn) {
                    actor = new SCMissionActorsSwpn();
                }
                if (cast->actor == "TEAM0") {
                    cast->actor = GameState.wingman;
                }
                actor->team_id = part->team;
                actor->actor_name = cast->actor;
                actor->actor_id = part->id;
                actor->object = part;
                actor->creation_part = *part;
                actor->health = part->entity->health;
                actor->profile = this->LoadProfile(cast->actor);
                actor->mission = this;
                if (actor->object->on_is_activated != 255) {
                    for (auto op: *this->mission->mission_data.prog[actor->object->on_is_activated]) {
                        actor->on_is_activated.push_back(op);
                    }
                }
                if (actor->object->on_is_destroyed != 255) {
                    for (auto op: *this->mission->mission_data.prog[actor->object->on_is_destroyed]) {
                        actor->on_is_destroyed.push_back(op);
                    }
                }
                if (actor->object->on_missions_init != 255) {
                    for (auto op: *this->mission->mission_data.prog[actor->object->on_missions_init]) {
                        actor->on_mission_start.push_back(op);
                    }
                }
                if (actor->object->on_mission_update != 255) {
                    for (auto op: *this->mission->mission_data.prog[actor->object->on_mission_update]) {
                        actor->on_update.push_back(op);
                    }
                }
                
                if (actor->profile != nullptr && actor->profile->ai.isAI) {
                    actor->brain = new SCAIBrain(actor);
                    if (actor->profile->ai.goal.size() > 0) {
                        this->createAiPlane(actor);
                    }
                    this->actors.push_back(actor);
                } else if (actor->profile != nullptr && cast->actor == "PLAYER") {
                    /*actor->plane = new SCPlane(10.0f, -7.0f, 40.0f, 40.0f, 30.0f, 100.0f, 390.0f, 18000.0f, 8000.0f,
                                                23000.0f, 32.0f, .93f, 120, this->area, part->position.x,
                                                part->position.y, part->position.z);*/
                    BoudingBox *bb = actor->object->entity->GetBoudingBpx();
                    actor->plane = new SCJetpPlane(
                        actor->object->entity->jdyn->max_g,
                        -actor->object->entity->jdyn->max_g/2.0f,
                        40.0f,
                        60.0f,
                        (float) actor->object->entity->jdyn->pitch_rate_limit_dps/2.0f,
                        (float) actor->object->entity->jdyn->rate_limit_dps/2.0f,
                        actor->object->entity->wing_area,
                        (float) actor->object->entity->weight_in_kg,
                        (float) actor->object->entity->jdyn->fuel_capacity,
                        (float) actor->object->entity->thrust_in_newton,
                        sqrtf(actor->object->entity->wing_area / ((float)M_PI * 0.83f * actor->object->entity->jdyn->induced_drag_k)),
                        actor->object->entity->jdyn->induced_drag_k,
                        (int) actor->object->entity->jdyn->stall_speed_ms,
                        this->area,
                        part->position.x,
                        part->position.y,
                        part->position.z
                    );
                    SCMissionActors::applyGogSystemTable(actor->object->entity);
                    for (auto &sys: actor->object->entity->sysm) {
                        for (auto &subsys: sys.second) {
                            actor->plane->system_health[sys.first][subsys.first] = subsys.second;
                        }
                    }
                    actor->plane->yaw = (360 - part->azymuth) * 10.0f;
                    actor->plane->simple_simulation = false;
                    part->weapon_load.shrink_to_fit();
                    if (part->weapon_load.size() > 0) {
                        std::string weapon_path_name = Assets.object_root_path + part->weapon_load + ".IFF";
                        std::transform(weapon_path_name.begin(), weapon_path_name.end(), weapon_path_name.begin(), ::toupper);
                        TreEntry *weapon_entry = Assets.GetEntryByName(weapon_path_name.c_str());
                        part->entity->weaps.clear();
                        part->entity->weaps.shrink_to_fit();
                        part->entity->parseREAL_OBJT_JETP(weapon_entry->data, weapon_entry->size);
                        printf("MISSION: emport impose du joueur %s\n", part->weapon_load.c_str());
                    }
                    actor->plane->object = part;
                    actor->plane->InitLoadout();
                    actor->plane->pilot = actor;
                    this->actors.push_back(actor);
                    this->player = actor;
                    actor->on_nav_map = true;
                } else {
                    this->actors.push_back(actor);
                }
                cpt_actor++;
                break;
            }
            search_id++;
        }
    }
    for (auto area_actor: this->area->objects) {
        SCMissionActors *actor = new SCMissionActors();
        if (area_actor.entity != nullptr && area_actor.entity->entity_type == EntityType::swpn) {
            actor = new SCMissionActorsSwpn();
        }
        MISN_PART *part = new MISN_PART();
        part->id = cpt_actor++;
        part->member_name = area_actor.name;
        part->member_name_destroyed = area_actor.destroyedName;
        part->entity = area_actor.entity;
        part->position = area_actor.position;
        {
            // the map's object record carries a 3x3 orientation (file axes, z up): its first row is the object's x
            // axis, turned counter-clockwise (seen from above) by theta. Every map object took heading 0 before, so
            // MISN-5B's hangars (rows (0,1,0) / (-1,0,0)) stood 90 degrees off the original's. Only the turn about
            // the vertical is kept (no map object here is tilted). The hangar has a door at each end, so it does
            // not show which way round the matrix is meant.
            float theta = radToDegree(atan2f(area_actor.orientation[0][1], area_actor.orientation[0][0]));
            int az = (int) roundf(360.0f - theta);
            part->azymuth = (uint16_t) (((az % 360) + 360) % 360);
        }
        actor->actor_name = area_actor.name;
        actor->health = area_actor.entity->health;
        actor->plane = nullptr;
        actor->pilot = nullptr;
        actor->actor_id = part->id;
        actor->object = part;
        actor->profile = nullptr;
        actor->is_active = true;
        actor->is_hidden = false;
        actor->area_object = true;
        actor->team_id = 255; // by default set it to enemy
        if (area_actor.entity == nullptr) {
            continue;
        }
        actor->mission = this;
        if (actor->object->entity->entity_type == EntityType::rnwy) {
            for (auto runway: this->area->objectOverlay) {
                Vector3D pos = actor->object->position;
                
                // Vérifier si la position de l'objet est à l'intérieur de la piste
                if (pos.x >= runway.lx && pos.x <= runway.hx && 
                    pos.z >= runway.ly && pos.z <= runway.hy) {
                    
                    // Calculer les dimensions de la piste
                    float width = std::abs(runway.lx - runway.hx); 
                    float length = std::abs(runway.ly - runway.hy);
                    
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
        this->actors.push_back(actor);
    }
    for (auto member: this->mission->mission_data.team) {
        MISN_PART *part = this->mission->mission_data.parts[member];
        int id = part->id;
        for (auto actor: this->actors) {
            if (actor->actor_id == id) {
                this->friendlies.push_back(actor);
            }
            if (actor->object == part) {
                this->team.push_back(actor);
            }
        }
    }
    for (auto enemis : this->actors) {
        if (std::find(this->friendlies.begin(), this->friendlies.end(), enemis) == this->friendlies.end()) {
            this->enemies.push_back(enemis);
        }
    }
    this->applyDifficulty();
    if (this->player->on_is_activated.size() > 0) {
        SCProg *p = this->createProg(this->player, this->player->on_is_activated, this->player->object->on_is_activated);
        p->execute();
    }
    if (this->player->on_mission_start.size() > 0 && this->player->prog_executed == false) {
        SCProg *p = this->createProg(this->player, this->player->on_mission_start, this->player->object->on_missions_init);
        p->execute();
        this->player->prog_executed = true;
    }
    for (auto spot: this->mission->mission_data.spots) {
        spot->origin = {spot->position.x, spot->position.y, spot->position.z};
        if (spot->area_id >= 0 && (size_t) spot->area_id < this->mission->mission_data.areas.size()) {
            AREA *ar = this->mission->mission_data.areas[spot->area_id];
            spot->position += ar->position;
        }
    }

    if (this->player != nullptr && this->player->plane != nullptr) {
        this->camera_director->init(this->world, this->player);
    }
    this->startScenes();
}

void SCMission::startMusic() {
    if (Mixer.isSoundPlaying(5)) {
        Mixer.stopSound(5);
    }
    this->Mixer.switchBank(2);
    this->musicRequest(this->mission->mission_data.tune, "TUNE de la mission");
}
// SoundFX_PlayOrUpdate (GOG 67d1:003d): with DIGITAL FX (DS:511F) a digitized take of the effect's slot, at full
// volume; when none plays, with SOUND FX (DS:511D) its SOUNDFX sequence, its volume by the distance. SOUND FX off
// therefore silences only the sequences (GOG's Alt+S flips 511D; the digitized effects play on).
void SCMission::playOrUpdateEffect(SoundEffectIds id, const void *emitter, float distance) {
    int slot = gogSlot(id);
    if (slot == 255 && !this->sound.gog_take_slot.empty()) {
        return;
    }
    int fx = this->sound.fxEffect(id);
    MemSound *sound = slot >= 0 && !this->sound.gog_take_slot.empty() ? this->sound.gogTake(slot, distance)
                                                                    : this->sound.effect(id);
    bool digital = sound != nullptr && (this->digital_fx || fx < 0);
    if (!digital && (!this->sound_applied || fx < 0)) {
        return;
    }
    if (!this->Mixer.isEmitterPlaying(emitter)) {
        printf("SFX start %d %s distance %.0f (emitter %p)\n", (int) id, digital ? "digital" : "fm", distance, emitter);
    }
    if (digital) {
        this->Mixer.playOrUpdateSoundVoc(sound->data, sound->size, emitter, 0.0f);
        return;
    }
    this->Mixer.playOrUpdateSoundFx(fx, emitter, distance);
}

int SCMission::gogSlot(SoundEffectIds id) {
    switch (id) {
    case SoundEffectIds::MK82_DROP:
    case SoundEffectIds::MK20_DROP:
        return 8; // bomb release, sub_9E289 (4be1:071d)
    case SoundEffectIds::EXPLOSION_1:
    case SoundEffectIds::EXPLOSION_2:
    case SoundEffectIds::EXPLOSION_3:
        return 3; // explosion (4310:047c)
    case SoundEffectIds::GUN_IMPACT_1:
    case SoundEffectIds::GUN_IMPACT_2:
    case SoundEffectIds::GUN_IMPACT_3:
        return 10; // a gun round hits an aircraft (58d5:09cd)
    case SoundEffectIds::GUN_IMPACT_4:
    case SoundEffectIds::GUN_IMPACT_5:
    case SoundEffectIds::GUN_IMPACT_6:
    case SoundEffectIds::PLAYER_HIT:
        return 9; // the player's jet hit, F1 view only (58d5:0918)
    case SoundEffectIds::GEARS_UP:
        return 4;
    case SoundEffectIds::GEARS_DOWN:
        return 5;
    case SoundEffectIds::EXPLOSION_4:
    case SoundEffectIds::AIM9_SHOOT:
    case SoundEffectIds::AIM120_SHOOT:
    case SoundEffectIds::POD_SHOOT:
    case SoundEffectIds::MAVERICK_SHOOT:
        return 255; // clips 5-9: slot 255 in the take table, and no caller plays a launch sound
    default:
        return -1;
    }
}

// sub_59B10 -> slot 0Bh: nothing new starts while the slot is still sounding (sub_59AD7); one digitized take is
// picked for the whole pass
// GOG 67d1:06b9 plays slot 0Bh with the "distance" code * 2EEh. The digitized player (6865:0139) uses it only to
// choose the take: above 1000 one of the takes flagged far (clips 16, 17), else the near one (clip 18), at full
// volume (table read from the running game, DS:D4F2). The sequenced player (sub_59902) turns it into a volume:
// 100 - 750 / 10 = 25, or 5.
void SCMission::playPassBy(bool close_pass) {
    float code_distance = close_pass ? 750.0f : 1500.0f;
    int fx = this->sound.fxEffect(SoundEffectIds::PLANE_PASS_BY_1);
    SoundEffectIds take = close_pass ? SoundEffectIds::PLANE_PASS_BY_3
                               : (std::rand() % 2 == 0 ? SoundEffectIds::PLANE_PASS_BY_1 : SoundEffectIds::PLANE_PASS_BY_2);
    MemSound *sound = this->sound.clip(take);
    if (sound != nullptr && (this->digital_fx || fx < 0)) {
        // 67d1:06b9 plays the digitized take with DIGITAL FX alone (511F), the sequence only with SOUND FX (511D)
        if (this->Mixer.isEmitterPlaying(&this->pass_by_emitter)) {
            return;
        }
        printf("SFX start %d digital pass-by %s\n", (int) take, close_pass ? "close" : "far");
        this->Mixer.playOrUpdateSoundVoc(sound->data, sound->size, &this->pass_by_emitter, 0.0f);
        return;
    }
    if (fx >= 0 && this->sound_applied) {
        this->Mixer.playOrUpdateSoundFx(fx, &this->pass_by_emitter, code_distance);
    }
}

// Effet ponctuel à une position : volume selon la distance à la caméra, même choix que playOrUpdateEffect.
void SCMission::playEffect(SoundEffectIds id, Vector3D position) {
    float distance = (position - this->Renderer.getCamera()->getPosition()).Length();
    int slot = gogSlot(id);
    if (slot >= 0 && !this->sound.gog_take_slot.empty()) {
        // GOG 67d1:003d / 00d6 for its slots: a digitized take (DIGITAL FX), at full volume whatever the distance
        // (6865:0139 uses it only to choose a far or a near take), else the slot's SOUNDFX sequence (SOUND FX)
        if (slot == 255) {
            return;
        }
        MemSound *take = this->digital_fx ? this->sound.gogTake(slot, distance) : nullptr;
        if (take != nullptr) {
            printf("SFX start %d digital slot %d distance %.0f (one-shot)\n", (int) id, slot, distance);
            this->Mixer.playSoundVocAtDistance(take->data, take->size, 0.0f);
            return;
        }
        if (this->sound_applied) {
            printf("SFX start %d fm slot %d distance %.0f (one-shot)\n", (int) id, slot, distance);
            this->Mixer.playSoundFxAtDistance(slot, distance);
        }
        return;
    }
    if (!this->sound_applied) {
        return;
    }
    int fx = this->sound.fxEffect(id);
    MemSound *sound = this->sound.effect(id);
    printf("SFX start %d %s distance %.0f (one-shot)\n", (int) id,
           sound != nullptr && (this->digital_fx || fx < 0) ? "digital" : "fm", distance);
    if (sound != nullptr && (this->digital_fx || fx < 0)) {
        this->Mixer.playSoundVocAtDistance(sound->data, sound->size, distance);
        return;
    }
    this->Mixer.playSoundFxAtDistance(fx, distance);
}
void SCMission::stopEffect(SoundEffectIds id, const void *emitter) {
    this->Mixer.stopSoundFx(this->sound.fxEffect(id), emitter);
}
void SCMission::onWeaponSpawned(SCSimulatedObject *weapon) {
    if (weapon->obj->wdat->target_domain == 1) {
        this->aa_missile_launched = true;
    }
}
void SCMission::onWeaponRemoved(SCSimulatedObject *weapon) {
    for (auto actor : this->actors) {
        if (actor->brain != nullptr && actor->brain->missile_threat == weapon) {
            actor->brain->missile_threat = nullptr;
        }
        if (actor->plane != nullptr) {
            for (auto missile : actor->plane->weaps_object) {
                if (missile->decoy_target == weapon) {
                    missile->decoy_target = nullptr;
                }
            }
        }
        for (auto missile : actor->weapons_shooted) {
            if (missile->decoy_target == weapon) {
                missile->decoy_target = nullptr;
            }
        }
    }
}
RSEntity *SCMission::createEntity() {
    return new RSEntity();
}
RSEntity * SCMission::LoadEntity(std::string name) {
    std::string tmpname = Assets.object_root_path + name + ".IFF";
    RSEntity *objct = this->createEntity();
    TreEntry *entry = Assets.GetEntryByName((char *)tmpname.c_str());
    if (entry != nullptr) {
        objct->InitFromRAM(entry->data, entry->size, tmpname);
        if (SCGameOptions::get(SCGameOptions::REALISTIC_FLIGHT)) {
            this->loadEntityDynamics(objct, name, true);
        }
        return objct;
    }
    return nullptr;
}

bool SCMission::loadEntityDynamics(RSEntity *entity, const std::string &name, bool realistic) {
    if (entity == nullptr) {
        return false;
    }
    entity->realistic_dynamics = realistic;
    // the loader keeps the first 7 letters and writes "H.IFF" after them (d10a:0a7e); only F-16DESH.IFF exists
    if (realistic && name.size() >= 7) {
        std::string hname = Assets.object_root_path + name.substr(0, 7) + "H.IFF";
        TreEntry *h = Assets.GetEntryByName((char *)hname.c_str());
        if (h != nullptr && entity->loadDynamicsFrom(h->data, h->size)) {
            printf("REALISTIC: %s takes the dynamics of %s\n", name.c_str(), hname.c_str());
            return true;
        }
    }
    std::string base = Assets.object_root_path + name + ".IFF";
    TreEntry *entry = Assets.GetEntryByName((char *)base.c_str());
    if (entry != nullptr) {
        entity->loadDynamicsFrom(entry->data, entry->size);
    }
    return false;
}
// The original changes the camp counters at the moment a part is activated (sub_51EDC, not when it was already
// destroyed), deactivated without being destroyed (sub_5242A) or destroyed (sub_53A94, once per part), and resets
// them when the player enters a new area (sub_544DC: activated = active undestroyed parts, destroyed = 0). The
// engine changes those states in many places, so the events are detected here once per frame.
void SCMission::updateCampCounters(bool reset) {
    if (reset) {
        camp_activated[0] = camp_activated[1] = 0;
        camp_destroyed[0] = camp_destroyed[1] = 0;
    }
    for (auto actor : this->actors) {
        if (actor->area_object) {
            continue;
        }
        int i = campIndex(actor->team_id);
        if (reset) {
            actor->camp_counted = actor->is_active && !actor->is_destroyed;
            if (actor->camp_counted && i >= 0) {
                camp_activated[i]++;
            }
            if (actor->is_destroyed) {
                actor->camp_destroy_counted = true;
            }
            continue;
        }
        if (!actor->camp_counted && actor->is_active && !actor->is_destroyed && !actor->camp_destroy_counted) {
            actor->camp_counted = true;
            if (i >= 0) {
                camp_activated[i]++;
            }
        } else if (actor->camp_counted && !actor->is_active && !actor->is_destroyed) {
            actor->camp_counted = false;
            if (i >= 0) {
                camp_activated[i]--;
            }
        }
        if (actor->is_destroyed && !actor->camp_destroy_counted) {
            actor->camp_destroy_counted = true;
            if (i >= 0) {
                camp_destroyed[i]++;
            }
        }
    }
}

void SCMission::areaBlast(const Vector3D &center, int radius, int damage, SCMissionActors *attacker,
                          SCMissionActors *skip, EntityType weapon_type, RSEntity *expl_obj) {
    if (radius <= 0 || damage <= 0 || radius > 2000 || attacker == nullptr) {
        return;
    }
    RSEntity blast_entity;
    std::remove_pointer_t<decltype(blast_entity.wdat)> blast_data;
    blast_data.damage = (uint16_t) damage;
    blast_data.radius = (uint16_t) radius;
    // the blast falls off like a bomb's; the kill is scored under weapon_type
    blast_entity.entity_type = EntityType::bomb;
    blast_entity.wdat = &blast_data;
    SCSimulatedObject blast;
    blast.obj = &blast_entity;
    blast.x = center.x;
    blast.y = center.y;
    blast.z = center.z;
    blast.shooter = attacker;
    blast.mission = this;
    blast.score_type = weapon_type == EntityType::bomb ? 0 : (int) weapon_type;
    // the blast object is the explosion model (EXPLODE2...): with no EXTE parts it is one sphere of its EXTE radius
    blast.part_radius = expl_obj != nullptr && expl_obj->exte_radius > 0.0f ? expl_obj->exte_radius : -1.0f;
    Vector3D c = center;
    // copy: a kill can chain into another blast
    std::vector<SCMissionActors *> in_range;
    for (auto actor : this->actors) {
        // the player's actor is never flagged active (its part is not activated by a program), but it is in the
        // world like any other object and the blast reaches it
        if (actor == skip || actor->object == nullptr || !actor->object->alive ||
            (!actor->is_active && actor != this->player) || actor->is_destroyed) {
            continue;
        }
        float distance = actor->object->position.Distance(&c);
        if (!(distance <= (float) radius + 100.0f)) {
            continue;
        }
        // the explosion object meets the actor only if the broad phase pairs them
        float blast_radius = expl_obj != nullptr && expl_obj->exte_radius > 0.0f ? expl_obj->exte_radius : (float) radius;
        Vector3D actor_pos = actor->plane != nullptr ? actor->plane->position : actor->object->position;
        if (!this->broadPhasePair(c, blast_radius, actor_pos, collisionRadius(actor->object->entity))) {
            continue;
        }
        // The blast acts through the collision pass (sub_441DC, damage asked by the pair handlers loc_383DF /
        // sub_9C9A0, one pass only): it reaches an object only when the two EXTE spheres overlap, the explosion
        // model's radius plus the object's (model +10h). The damage radius R only scales the damage.
        if (expl_obj != nullptr && expl_obj->exte_radius > 0.0f && actor->object->entity != nullptr) {
            float target_radius = actor->object->entity->exte_radius;
            if (target_radius <= 0.0f) {
                BoudingBox *bb = actor->object->entity->GetBoudingBpx();
                if (bb != nullptr) {
                    target_radius = (std::max)((std::max)(fabsf(bb->min.x), fabsf(bb->max.x)),
                                               (std::max)(fabsf(bb->min.z), fabsf(bb->max.z)));
                }
            }
            if (distance >= expl_obj->exte_radius + target_radius) {
                continue;
            }
        }
        in_range.push_back(actor);
    }
    for (auto actor : in_range) {
        if (actor->object->alive) {
            printf("BLAST r=%d dmg=%d obj=%s exte=%.0f hits %s#%d at %.0f\n", radius, damage,
                   expl_obj != nullptr ? expl_obj->name.c_str() : "-", expl_obj != nullptr ? expl_obj->exte_radius : -1.0f,
                   actor->actor_name.c_str(), actor->actor_id, actor->object->position.Distance(&c));
            actor->hasBeenHit(&blast, attacker);
        }
    }
    blast_entity.wdat = nullptr;
}

float SCMission::collisionRadius(RSEntity *model) {
    if (model == nullptr) {
        return 0.0f;
    }
    if (model->exte_radius > 0.0f) {
        return model->exte_radius;
    }
    BoudingBox *bb = model->GetBoudingBpx();
    if (bb == nullptr) {
        return 0.0f;
    }
    return (std::max)({fabsf(bb->min.x), fabsf(bb->max.x), fabsf(bb->min.y), fabsf(bb->max.y), fabsf(bb->min.z),
                       fabsf(bb->max.z)});
}

// The collision pass's broad phase, decoded:
// - sub_44B39 centres a grid on the player (word_722E6, copied to +80Eh) and enters every collidable object (+4 bit
//   2) through sub_4479D.
// - sub_4479D: an object whose model radius (shape +8 -> +10h) is over 256 goes into the "big" list. Any other goes
//   into cell (cx, cy), cx = clamp((x - px) + 480h, 0, 7FFh) >> 8, the same for y: an 8 x 8 grid of 256-unit cells,
//   the player in cell (4, 4), and objects farther out clamped into the edge cells.
// - sub_44917 walks the cells by rows (y), then columns (x). Each object in a cell is paired with every big object,
//   with the objects after it in its cell, and with the cells to the right (x + 1), below-right (x + 1, y + 1) and
//   below (y + 1). Nothing pairs a cell with the one below-left: two objects in cells (x, y) and (x + 1, y - 1)
//   are never tested. Two big objects are never paired either.
// The original's y is the engine's -z.
bool SCMission::broadPhasePair(const Vector3D &a, float ra, const Vector3D &b, float rb) const {
    if (this->player == nullptr || this->player->object == nullptr) {
        return true;
    }
    Vector3D p = this->player->plane != nullptr ? this->player->plane->position : this->player->object->position;
    bool big_a = ra > 256.0f;
    bool big_b = rb > 256.0f;
    if (big_a && big_b) {
        return false;
    }
    if (big_a || big_b) {
        return true;
    }
    auto cell = [](float d) {
        float v = floorf(d) + 1152.0f;
        v = (std::clamp)(v, 0.0f, 2047.0f);
        return (int) v >> 8;
    };
    int ax = cell(a.x - p.x);
    int ay = cell(p.z - a.z);
    int bx = cell(b.x - p.x);
    int by = cell(p.z - b.z);
    int dx = bx - ax;
    int dy = by - ay;
    if (abs(dx) > 1 || abs(dy) > 1) {
        return false;
    }
    if (dx * dy == -1) {
        // the below-left neighbour (x + 1, y - 1) the original never pairs
        return false;
    }
    return true;
}

// STRIKE.EXE: the player's plane is destroyed at once when it collides in flight with any object that is not a
// weapon (another aircraft, with the MIDAIR COLLISIONS option on, a building, a ship). The engine has no per-part collision: the test is the player's
// position inside the other object's box (shrunk a little, as the box ignores the object's heading).
// Collision test (sub_44DB9 / sub_441DC): when the objects are apart but closing, their closest approach within the
// frame is tested, so a head-on pass (20 m and more per step) cannot step through the other aircraft. a0 -> a1 and
// b0 -> b1 are the two objects' moves over the last step; the test is point a inside b's box (shrunk by k) at the
// end of the step or at the closest approach. A move over 100 m in one step is a jump (autopilot, debugger), not a
// flight, and gets the end test only.
bool SCMission::sweptInsideBox(const Vector3D &a0, const Vector3D &a1, const Vector3D &b0, const Vector3D &b1,
                               BoudingBox *bb, float k) {
    auto inside = [bb, k](const Vector3D &r) {
        return r.x >= bb->min.x * k && r.x <= bb->max.x * k && r.y >= bb->min.y * k && r.y <= bb->max.y * k &&
               r.z >= bb->min.z * k && r.z <= bb->max.z * k;
    };
    Vector3D r1 = a1 - b1;
    if (inside(r1)) {
        return true;
    }
    Vector3D r0 = a0 - b0;
    Vector3D d = r1 - r0;
    float dd = d.DotProduct(&d);
    if (dd <= 0.0f || (a1 - a0).Length() > 100.0f || (b1 - b0).Length() > 100.0f) {
        return false;
    }
    float t = -r0.DotProduct(&d) / dd;
    if (t <= 0.0f || t >= 1.0f) {
        return false;
    }
    return inside(r0 + d * t);
}

// Length in seconds of a Creative Voice file: block 1 (sound data: rate byte, codec byte, samples at
// 1000000 / (256 - rate) Hz) and block 2 (more samples at the last rate). The original waits for the voice channel
// (sub_5AB2C channel 2) before it delivers the next radio message; the length stands in for that test.
static float vocSeconds(const MemSound *sound) {
    if (sound == nullptr || sound->data == nullptr || sound->size < 26) {
        return 0.0f;
    }
    const uint8_t *d = sound->data;
    size_t pos = d[20] | (d[21] << 8);
    float seconds = 0.0f;
    float rate = 0.0f;
    while (pos + 4 <= sound->size && d[pos] != 0) {
        uint8_t type = d[pos];
        size_t len = d[pos + 1] | (d[pos + 2] << 8) | (d[pos + 3] << 16);
        const uint8_t *body = d + pos + 4;
        if (type == 1 && len >= 2 && pos + 6 <= sound->size) {
            rate = 1000000.0f / (float) (256 - body[0]);
            seconds += (float) (len - 2) / rate;
        } else if (type == 2 && rate > 0.0f) {
            seconds += (float) len / rate;
        }
        pos += 4 + len;
    }
    return seconds;
}

// sub_1EAC5: a free slot if there is one (8 at most), else the slot with the least time left; 8.0 s of life
void SCMission::queueRadio(RadioMessages *msg) {
    if (msg == nullptr) {
        return;
    }
    msg->life = 8.0f;
    printf("RADIO queued at %.1f s: \"%s\"\n", this->radio_clock, msg->message.c_str());
    if (this->radio_messages.size() < 8) {
        this->radio_messages.push_back(msg);
        return;
    }
    size_t oldest = 0;
    for (size_t i = 1; i < this->radio_messages.size(); i++) {
        if (this->radio_messages[i]->life < this->radio_messages[oldest]->life) {
            oldest = i;
        }
    }
    printf("RADIO queue full: \"%s\" replaced by \"%s\"\n", this->radio_messages[oldest]->message.c_str(),
           msg->message.c_str());
    delete this->radio_messages[oldest];
    this->radio_messages[oldest] = msg;
}

// sub_1EA36 (every slot loses the frame time; at 0 it is dropped, the last slot moving into its place), sub_1EFFE
// (the message on show for 4.0 s), sub_1EC46 (delivery to the player when nothing is on show and, with SPEECH on, the
// voice channel is free: the slot with the least time left; it leaves the queue), sub_146A8 (cockpit text time)
void SCMission::updateRadio(float dt, bool radio_out) {
    this->radio_clock += dt;
    for (size_t i = 0; i < this->radio_messages.size();) {
        this->radio_messages[i]->life -= dt;
        if (this->radio_messages[i]->life <= 0.0f) {
            printf("RADIO dropped unheard at %.1f s: \"%s\"\n", this->radio_clock, this->radio_messages[i]->message.c_str());
            delete this->radio_messages[i];
            this->radio_messages[i] = this->radio_messages.back();
            this->radio_messages.pop_back();
        } else {
            i++;
        }
    }
    if (this->radio_on_show != nullptr) {
        this->radio_show_left -= dt;
        if (this->radio_show_left < 0.0f) {
            delete this->radio_on_show;
            this->radio_on_show = nullptr;
            this->radio_show_left = 0.0f;
        }
    }
    if (this->radio_voice_left > 0.0f) {
        this->radio_voice_left -= dt;
    }
    bool voice_busy = SCGameOptions::get(SCGameOptions::SPEECH) && this->radio_voice_left > 0.0f;
    if (!radio_out && this->radio_on_show == nullptr && !voice_busy && !this->radio_messages.empty()) {
        size_t oldest = 0;
        for (size_t i = 1; i < this->radio_messages.size(); i++) {
            if (this->radio_messages[i]->life < this->radio_messages[oldest]->life) {
                oldest = i;
            }
        }
        this->radio_on_show = this->radio_messages[oldest];
        this->radio_messages[oldest] = this->radio_messages.back();
        this->radio_messages.pop_back();
        this->radio_show_left = 4.0f;
        this->radio_voice_left = vocSeconds(this->radio_on_show->sound);
        printf("RADIO shown at %.1f s: \"%s\" (voice %.1f s, %d waiting)\n", this->radio_clock, this->radio_on_show->message.c_str(),
               this->radio_voice_left, (int) this->radio_messages.size());
    }
    if (this->cockpit_text_active) {
        this->cockpit_text_elapsed += dt;
        if (this->cockpit_text_elapsed > this->cockpit_text_duration) {
            this->clearCockpitText();
        }
    }
}

// sub_80467: the slot is emptied, then set to the new text with the caller's duration
void SCMission::showCockpitText(const std::string &text, float seconds) {
    this->cockpit_text = text;
    this->cockpit_text_duration = seconds;
    this->cockpit_text_elapsed = 0.0f;
    this->cockpit_text_active = true;
}

void SCMission::clearCockpitText() {
    this->cockpit_text.clear();
    this->cockpit_text_duration = 0.0f;
    this->cockpit_text_elapsed = 0.0f;
    this->cockpit_text_active = false;
}

// Generic object hit handler (loc_383DF, every non-aircraft object class): with a partner other than TERRAIN and
// type byte +3 clear (DAMG 0xFFFF sets it), the damage the partner's slot +84h returns is added to the object's
// damage word (+2Ah); the handler answers "destroyed" once that reaches the type's +6 (DAMG, 10 when absent) and the
// pair resolution (sub_44F08) then runs the object's kill with the partner as the killer.
// Slot +84h is sub_38210 in both the static and the mobile vtables (loc_37CF4 + 84h): the approximate length
// (sub_5828E) of the sum of the two objects' velocities, squared and divided by 200, capped at 10, times the striker's
// type +6. An aircraft's DAMG is a FORM (SYSM), which the chunk lookup of the type loader (sub_9BA85) does not
// match, so its +6 is the default 10 (at more than 45 m/s a jet deals 100) unless its file also has a plain DAMG
// chunk (MiG-29: 29, so 290). RSEntity::type_damg holds that value.
void SCMission::ramObject(SCMissionActors *object_actor, SCMissionActors *aircraft, const Vector3D &aircraft_velocity) {
    if (object_actor == nullptr || object_actor->object == nullptr || object_actor->object->entity == nullptr ||
        !object_actor->object->alive || object_actor->object->entity->indestructible || aircraft == nullptr ||
        aircraft->object == nullptr || aircraft->object->entity == nullptr) {
        return;
    }
    float a = std::fabs(aircraft_velocity.x), b = std::fabs(aircraft_velocity.y), c = std::fabs(aircraft_velocity.z);
    if (a < b) std::swap(a, b);
    if (b < c) std::swap(b, c);
    if (a < b) std::swap(a, b);
    float speed = a + b * 11.0f / 32.0f + c / 4.0f;
    float factor = speed * speed / 200.0f;
    if (factor > 10.0f) {
        factor = 10.0f;
    }
    int damage = (int) (factor * (float) aircraft->object->entity->type_damg);
    object_actor->health -= damage;
    printf("COLLISION: %s#%d rammed by %s#%d at %.0f: damage %d, %d left\n", object_actor->actor_name.c_str(),
           object_actor->actor_id, aircraft->actor_name.c_str(), aircraft->actor_id, speed, damage,
           object_actor->health);
    if (object_actor->health <= 0) {
        object_actor->destroyedBy(aircraft, nullptr);
    }
}

void SCMission::checkPlayerCollision() {
    if (this->player == nullptr || this->player->plane == nullptr || this->player->object == nullptr ||
        !this->player->object->alive) {
        return;
    }
    SCPlane *pp = this->player->plane;
    if (pp->on_ground || pp->ejected || pp->crached) {
        return;
    }
    Vector3D p = {pp->x, pp->y, pp->z};
    for (auto actor : this->actors) {
        if (actor == this->player || actor->object == nullptr || actor->object->entity == nullptr ||
            !actor->object->alive || !actor->is_active) {
            continue;
        }
        RSEntity *e = actor->object->entity;
        // MIDAIR COLLISIONS option (byte_72356, collide pass sub_44A70): with it off every pair of the player and
        // another aircraft is skipped
        if (actor->plane != nullptr && !SCGameOptions::get(SCGameOptions::MIDAIR_COLLISIONS)) {
            continue;
        }
        if (e->entity_type == EntityType::rnwy || e->entity_type == EntityType::explosion ||
            e->entity_type == EntityType::debris || e->entity_type == EntityType::lson ||
            e->entity_type == EntityType::carr) {
            continue;
        }
        Vector3D c = actor->plane != nullptr ? Vector3D(actor->plane->x, actor->plane->y, actor->plane->z)
                                              : actor->object->position;
        BoudingBox *bb = e->GetBoudingBpx();
        if (bb == nullptr) {
            continue;
        }
        const float k = 0.7f;
        if (!this->broadPhasePair(p, collisionRadius(this->player->object->entity), c, collisionRadius(e))) {
            continue;
        }
        Vector3D p0 = {pp->last_px, pp->last_py, pp->last_pz};
        Vector3D c0 = actor->plane != nullptr
                          ? Vector3D(actor->plane->last_px, actor->plane->last_py, actor->plane->last_pz)
                          : c;
        if (sweptInsideBox(p0, p, c0, c, bb, k)) {
            printf("COLLISION: player hit %s\n", actor->actor_name.c_str());
            this->player_collided = true;
            // loc_A002 -> loc_A1AF: an aircraft of the player's side (flight object +50h == 1) struck by the player's
            // own aircraft says message 6 through the talk gate (sub_CB45 flag 0)
            if (actor->plane != nullptr && actor->brain != nullptr && actor->team_id == 1) {
                actor->brain->say(6);
            }
            this->player->object->alive = false;
            this->player->last_hit_by = actor;
            if (this->player->object->entity->explos != nullptr) {
                this->explosions.push_back(
                    new SCExplosion(this->player->object->entity->explos->objct, this->player->object->position));
            }
            // sub_44F08 gives both objects their hit handler. The aircraft's (sub_9D910) takes the ramming damage
            // min(|v1 + v2|^2 / 200, 10) x the striker's hit points (sub_38210), which at flight speeds is the x10
            // cap and more than any aircraft holds: the other aircraft goes down too, killed by the player's
            // aircraft (kill handler with owner == object == player)
            if (actor->plane != nullptr && !actor->plane->on_ground) {
                actor->destroyedBy(this->player, nullptr);
            } else if (actor->plane == nullptr) {
                this->ramObject(actor, this->player, pp->worldVelocity());
            }
            return;
        }
    }
}

// The same pass (sub_44B39 / sub_44F08) runs for every pair, not only those with the player: the MIDAIR COLLISIONS
// option only skips aircraft pairs that include the player (sub_44A70). Two AI aircraft that collide in flight both
// go down, each killed by the other. Same box test as the player's.
void SCMission::checkAICollisions() {
    std::vector<SCMissionActors *> flying;
    for (auto actor : this->actors) {
        if (actor == this->player || actor->plane == nullptr || actor->object == nullptr ||
            actor->object->entity == nullptr || !actor->object->alive || !actor->is_active || actor->plane->on_ground ||
            actor->object->entity->GetBoudingBpx() == nullptr) {
            continue;
        }
        flying.push_back(actor);
    }
    const float k = 0.7f;
    for (size_t i = 0; i < flying.size(); i++) {
        for (size_t j = i + 1; j < flying.size(); j++) {
            SCMissionActors *a = flying[i];
            SCMissionActors *b = flying[j];
            if (!a->object->alive || !b->object->alive) {
                continue;
            }
            Vector3D pa = {a->plane->x, a->plane->y, a->plane->z};
            Vector3D pb = {b->plane->x, b->plane->y, b->plane->z};
            Vector3D pa0 = {a->plane->last_px, a->plane->last_py, a->plane->last_pz};
            Vector3D pb0 = {b->plane->last_px, b->plane->last_py, b->plane->last_pz};
            if (!this->broadPhasePair(pa, collisionRadius(a->object->entity), pb, collisionRadius(b->object->entity))) {
                continue;
            }
            if (sweptInsideBox(pa0, pa, pb0, pb, b->object->entity->GetBoudingBpx(), k) ||
                sweptInsideBox(pb0, pb, pa0, pa, a->object->entity->GetBoudingBpx(), k)) {
                printf("COLLISION: %s#%d and %s#%d\n", a->actor_name.c_str(), a->actor_id, b->actor_name.c_str(),
                       b->actor_id);
                a->destroyedBy(b, nullptr);
                b->destroyedBy(a, nullptr);
            }
        }
    }
    // an AI aircraft striking a non-mobile object (building, ground target, ship) is destroyed by it, like the
    // player's (aircraft hit handler sub_9D910, the partner as the killer), and the object takes the ramming damage
    // (ramObject). Airborne aircraft only: the boxes ignore heading, and aircraft parked by a hangar would otherwise
    // touch it.
    for (auto a : flying) {
        if (!a->object->alive) {
            continue;
        }
        Vector3D pa = {a->plane->x, a->plane->y, a->plane->z};
            // squad mates never collide (their avoidance, SCAIBrain::collisionCourse, keeps them apart; this is the
            // backstop when a pair is placed or steered into each other)
            if (a->team_id == b->team_id) {
                continue;
            }
        Vector3D pa0 = {a->plane->last_px, a->plane->last_py, a->plane->last_pz};
        for (auto b : this->actors) {
            if (b == a || b == this->player || b->plane != nullptr || b->object == nullptr ||
                b->object->entity == nullptr || !b->object->alive || !b->is_active || b->is_destroyed) {
                continue;
            }
            RSEntity *e = b->object->entity;
            if (e->entity_type == EntityType::rnwy || e->entity_type == EntityType::explosion ||
                e->entity_type == EntityType::debris || e->entity_type == EntityType::lson ||
                e->entity_type == EntityType::carr || e->GetBoudingBpx() == nullptr) {
                continue;
            }
            Vector3D c = b->object->position;
            if (!this->broadPhasePair(pa, collisionRadius(a->object->entity), c, collisionRadius(e))) {
                continue;
            }
            if (sweptInsideBox(pa0, pa, c, c, e->GetBoudingBpx(), k)) {
                printf("COLLISION: %s#%d flew into %s#%d\n", a->actor_name.c_str(), a->actor_id,
                       b->actor_name.c_str(), b->actor_id);
                Vector3D v = a->plane->worldVelocity();
                a->destroyedBy(b, nullptr);
                this->ramObject(b, a, v);
                break;
            }
        }
    }
}

void SCMission::update() {
    
    this->messageBus.processEvents();
    this->tps = 1.0f/GameTimer::getInstance().getDeltaTime();
    if (this->mission_ended) {
        return;
    }
    this->tick_counter++;
    uint8_t area_id = this->getAreaID({this->player->plane->x, this->player->plane->y, this->player->plane->z});
    bool area_changed = !this->camp_counters_ready || area_id != this->current_area_id;
    if (area_id != this->current_area_id) {
        this->current_area_id = area_id;
    }
    this->updateCampCounters(area_changed);
    this->camp_counters_ready = true;
    MissionUpdateEvent mission_update_event;
    mission_update_event.delta_time = GameTimer::getInstance().getDeltaTime();
    mission_update_event.tick = this->tick_counter;
    mission_update_event.area_id = area_id;
    mission_update_event.mission = this;
    this->messageBus.publish(std::make_unique<MissionUpdateEvent>(mission_update_event));
    this->checkPlayerCollision();
    this->checkAICollisions();
    this->updateRadio(mission_update_event.delta_time,
                      this->player->plane != nullptr && this->player->plane->systemDamaged("RADIO"));
    for (auto actor : this->actors) {
        actor->updateSmoke(mission_update_event.delta_time);
    }

    this->ai_refresh_accumulator += mission_update_event.delta_time;
    if (this->ai_refresh_accumulator > 1.0f) {
        this->ai_refresh_accumulator = 1.0f;
    }
    while (this->ai_refresh_accumulator >= AI_REFRESH_INTERVAL) {
        this->ai_refresh_accumulator -= AI_REFRESH_INTERVAL;
        this->player_tail_threat = this->player_tail_seen;
        this->player_tail_seen = nullptr;
        this->player_on_enemy_tail = this->player_on_enemy_tail_seen;
        this->player_on_enemy_tail_seen = false;
        this->enemy_attack = this->enemy_attack_seen;
        this->enemy_attack_seen = false;
        this->aa_missile_launched_last = this->aa_missile_launched;
        this->aa_missile_launched = false;
        AIRefreshEvent ai_refresh_event;
        ai_refresh_event.mission = this;
        this->messageBus.publish(std::make_unique<AIRefreshEvent>(ai_refresh_event));
        // the player's automatic landing ticks with the AI (LandingBehavior tick 75C18); the stop phase
        // (Landing_Phase5_Stop_76E67) leaves the aircraft landed, which ends the mission with exit 1
        if (this->player_autoland != nullptr && this->player != nullptr && this->player->plane != nullptr &&
            !this->player->plane->landed && this->player->object->alive) {
            if (this->player_autoland->runLanding(this->autoland_approach, this->autoland_touchdown)) {
                this->player->plane->landed = true;
                printf("MISSION: atterrissage automatique termine\n");
            }
        }
    }

    this->music_clock += mission_update_event.delta_time;
    this->music_accumulator += mission_update_event.delta_time;
    if (this->music_accumulator > 1.0f) {
        this->music_accumulator = 1.0f;
    }
    while (this->music_accumulator >= MUSIC_UPDATE_INTERVAL) {
        this->music_accumulator -= MUSIC_UPDATE_INTERVAL;
        MusicUpdateEvent music_update_event;
        music_update_event.mission = this;
        this->messageBus.publish(std::make_unique<MusicUpdateEvent>(music_update_event));
    }
    this->musicPollEvents();
    SCPlane *player_plane = this->player->plane;
    if (player_plane->ejected && !this->music_eject_requested) {
        this->music_eject_requested = true;
        this->musicRequest(10, "ejection du joueur");
    }
    if ((player_plane->crached || !this->player->object->alive) && !player_plane->ejected &&
        !this->music_shot_down_requested) {
        this->music_shot_down_requested = true;
        this->musicRequest(11, "avion du joueur detruit");
    }
    if (player_plane->landed && !this->music_landing_requested) {
        this->music_landing_requested = true;
        this->musicRequest(20, "atterrissage");
    }

    if (this->global_scene != nullptr) {
        MissionEventSceneUpdate global_update;
        global_update.scene = this->global_scene->scene;
        global_update.mission = this;
        this->messageBus.publish(std::make_unique<MissionEventSceneUpdate>(global_update));
    }
    Vector3D player_position = {
        this->player->plane->x,
        this->player->plane->y,
        this->player->plane->z
    };
    SCMissionScene *found = this->findSceneAt(player_position);
    if (found != this->current_scene) {
        printf("MISSION: scene courante, zone %d -> %d, joueur %.0f %.0f %.0f\n",
               this->current_scene != nullptr ? this->current_scene->scene->area_id : -1,
               found != nullptr ? found->scene->area_id : -1, player_position.x, player_position.y,
               player_position.z);
        if (this->current_scene != nullptr) {
            MissionEventSceneLeft left;
            left.scene = this->current_scene->scene;
            left.mission = this;
            this->messageBus.publish(std::make_unique<MissionEventSceneLeft>(left));
        }
        if (found != nullptr) {
            MissionEventSceneActivated activated;
            activated.scene = found->scene;
            activated.mission = this;
            this->messageBus.publish(std::make_unique<MissionEventSceneActivated>(activated));
        }
        this->current_scene = found;
    }
    if (this->current_scene != nullptr) {
        MissionEventSceneUpdate current_update;
        current_update.scene = this->current_scene->scene;
        current_update.mission = this;
        this->messageBus.publish(std::make_unique<MissionEventSceneUpdate>(current_update));
    }
    this->in_combat = false;

    if (this->player->plane->landed && this->exit_code == 0) {
        this->setExitCode(1, "joueur arrete au sol (Landing_Phase5_Stop_76E67)");
    }
    // GOG 5F30C (the listing's sub_53586), the main loop's test each frame: with the mission decided (mission block
    // +A1h or +AFh: the success / failure radio messages), the player's aircraft on the ground, not out of play
    // (+59h), and slower than 500h (5 m/s, 24.8), the flight ends with the exit byte left at 0. No landing needed:
    // a jet still parked on the runway when the mission is decided goes straight back to the base.
    SCPlane *pp = this->player->plane;
    if (!this->mission_ended && this->exit_code == 0 && this->mission_over && pp->on_ground && !pp->crached &&
        !pp->ejected && this->player->object->alive) {
        float metres_per_second = sqrtf(pp->vx * pp->vx + pp->vy * pp->vy + pp->vz * pp->vz) * pp->tps * 0.3048f;
        if (metres_per_second < 5.0f) {
            printf("MISSION: mission decided, player stopped on the ground (%.1f m/s): end of flight, exit 0\n",
                   metres_per_second);
            this->finishScenes();
            this->mission_ended = true;
        }
    }
}

void SCMission::setExitCode(uint8_t code, const char *reason) {
    printf("MISSION: code de sortie %d (%s), precedent %d\n", code, reason, this->exit_code);
    this->exit_code = code;
    if (code != 0) {
        if (!this->mission_ended) {
            this->finishScenes();
        }
        this->mission_ended = true;
    }
}

void SCMission::takeTeamWeaponsFromStock(bool take_from_stock) {
    this->stock_left.clear();
    for (size_t i = 0; i < 9; i++) {
        weapon_ids id = optest_weapon_ids[i];
        this->stock_left[id] = GameState.weapon_inventory[id];
    }
    this->stock_taken = true;
    if (!take_from_stock) {
        printf("STOCK: pas de chargement PLYR, aucun prelevement\n");
        return;
    }
    for (auto member : this->team) {
        if (member->plane == nullptr) {
            continue;
        }
        for (auto hardpoint : member->plane->weaps_load) {
            if (hardpoint == nullptr || hardpoint->objct == nullptr || hardpoint->objct->wdat == nullptr) {
                continue;
            }
            uint8_t weapon_id = hardpoint->objct->wdat->weapon_id;
            if (weapon_id == ID_20MM) {
                continue;
            }
            int available = 0;
            auto stock = this->stock_left.find(weapon_id);
            if (stock != this->stock_left.end()) {
                available = stock->second;
            }
            int taken = (std::min)(hardpoint->nb_weap, available);
            printf("STOCK: %s, arme %d, demande %d, disponible %d, pris %d\n", member->actor_name.c_str(), weapon_id,
                   hardpoint->nb_weap, available, taken);
            hardpoint->nb_weap = taken;
            if (stock != this->stock_left.end()) {
                stock->second -= taken;
            }
        }
    }
}
MissionReport SCMission::buildReport(const std::string &report_name) {
    MissionReport report;
    report.exit_code = this->exit_code;
    report.mission_name = report_name;
    for (size_t i = 0; i < report.results.size(); i++) {
        auto found = this->gameflow_registers.find(static_cast<uint16_t>(i));
        if (found != this->gameflow_registers.end()) {
            report.results[i] = found->second;
        }
    }
    if (std::find(this->team.begin(), this->team.end(), this->player) == this->team.end()) {
        printf("REPORT: le joueur n'est pas dans TEAM (%zu participants)\n", this->team.size());
    }
    if (this->stock_taken) {
        report.weapons_left = this->stock_left;
        report.weapons_reported = true;
    }
    for (auto member : this->team) {
        bool destroyed = !member->object->alive;
        bool lost = destroyed || (member == this->player && member->plane != nullptr && member->plane->ejected);
        bool f16 = member->object->member_name.rfind("F-16", 0) == 0;
        if (lost && f16) {
            report.planes_lost++;
        }
        bool returned = this->stock_taken && !lost && member->plane != nullptr;
        if (returned) {
            for (auto hardpoint : member->plane->weaps_load) {
                if (hardpoint == nullptr || hardpoint->objct == nullptr || hardpoint->objct->wdat == nullptr) {
                    continue;
                }
                auto stock = report.weapons_left.find(hardpoint->objct->wdat->weapon_id);
                if (stock != report.weapons_left.end()) {
                    stock->second += hardpoint->nb_weap;
                }
            }
        }
        uint8_t pilot_id = PilotsId::PLAYER;
        if (member != this->player) {
            auto pilot = pilot_profile.find(member->actor_name);
            if (pilot == pilot_profile.end()) {
                printf("REPORT: TEAM %s (%s), detruit %d perdu %d, pas de pilote de campagne, victoires %d air %d sol\n",
                       member->actor_name.c_str(), member->object->member_name.c_str(), destroyed, lost,
                       member->plane_down, member->ground_down);
                continue;
            }
            pilot_id = pilot->second;
        }
        report.kills[pilot_id][KillBoardType::AIR_KILL] += member->plane_down;
        report.kills[pilot_id][KillBoardType::GROUND_KILL] += member->ground_down;
        printf("REPORT: TEAM %s (%s), detruit %d perdu %d F-16 %d armes rendues %d, pilote %d, victoires %d air %d sol\n",
               member->actor_name.c_str(), member->object->member_name.c_str(), destroyed, lost, f16, returned, pilot_id,
               member->plane_down, member->ground_down);
    }
    const std::string &wingman = GameState.wingman;
    if (!wingman.empty()) {
        for (auto actor : this->actors) {
            if (actor->actor_name == wingman) {
                printf("REPORT: ailier %s, detruit %d\n", wingman.c_str(), !actor->object->alive);
                if (!actor->object->alive) {
                    report.died.push_back(wingman);
                }
                break;
            }
        }
    }
    for (auto &weapon : report.weapons_left) {
        printf("REPORT: arme %d, reste %d\n", weapon.first, weapon.second);
    }
    printf("REPORT: %s, sortie %d, F-16 perdus %d, morts %zu, resultats %d %d %d %d %d %d %d %d\n",
           report.mission_name.c_str(), report.exit_code, report.planes_lost, report.died.size(), report.results[0],
           report.results[1], report.results[2], report.results[3], report.results[4], report.results[5],
           report.results[6], report.results[7]);
    // SCOR (raw 0x57956..0x579eb, read back at 0x547f7): +350 when STAT[0] (low byte) is set; -100 when STAT[7]
    // (low byte) is set, or when both STAT[0] and STAT[7] are zero. The total, kill points included, is floored at 0.
    float score = this->kill_score;
    if ((report.results[0] & 0xFF) != 0) {
        score += 350.0f;
    }
    if ((report.results[7] & 0xFF) != 0 || (report.results[0] == 0 && report.results[7] == 0)) {
        score -= 100.0f;
    }
    report.score = score > 0.0f ? (int32_t) score : 0;
    printf("REPORT: score %d (kills %.1f)\n", report.score, this->kill_score);
    return report;
}

// Kill points, STRIKE.EXE raw 0x57d0b..0x57fe0: only kills credited to the player count. Value by victim class
// (object vtable type code) and side (object +0x50: 1 friendly, 0xff enemy, 0 neutral):
//   ORNT/BOBJ structures (type 1): -100 / +40 / +20      JETP aircraft (type 6): -150 / +50 / 0
//   SWPN sites (0x13), XMIT radars (0x15): -100 / +50 / +25      everything else (GRND, ships...): 0
// times the weapon class (MISS x1.0, BOMB/DURD x1.2, TRCR guns x1.5), times the realism-option factor
// (1.0 at full realism; the remake has no such options, so it stays 1.0).
void SCMission::scoreKill(SCMissionActors *victim, SCMissionActors *attacker, SCSimulatedObject *weapon) {
    if (victim == nullptr || victim->kill_credited) {
        return;
    }
    victim->kill_credited = true;
    // kill handler sub_53A94: any kill with a killer clears the pending team-kill call (byte_6E4BB); killer and
    // victim on the same side raise byte_6E4BE, a team kill when the killer (word_722EC) is the player
    if (attacker != nullptr) {
        this->team_kill_pending = false;
        if (attacker == this->player && attacker != victim && victim->team_id == attacker->team_id) {
            this->player_team_kill = true;
        }
        if (attacker != victim && victim->team_id != attacker->team_id) {
            this->cross_side_killer = attacker;
        }
        // byte_6E4BF (kill across sides) with the killing object of class 0Dh (a gun round, byte_6E4C4)
        if (attacker == this->player && attacker != victim && victim->team_id != attacker->team_id &&
            weapon != nullptr && weapon->obj != nullptr && weapon->obj->entity_type == EntityType::tracer) {
            this->player_gun_kill = true;
        }
    }
    if (attacker == nullptr || attacker != this->player || victim->object == nullptr ||
        victim->object->entity == nullptr) {
        return;
    }
    int side = victim->team_id == 1 ? 1 : (victim->team_id == 255 ? -1 : (victim->team_id == 0 ? 0 : 2));
    int points = 0;
    switch (victim->object->entity->entity_type) {
    case EntityType::ornt:
        points = side == 1 ? -100 : side == -1 ? 40 : side == 0 ? 20 : 0;
        break;
    case EntityType::jet:
        points = side == 1 ? -150 : side == -1 ? 50 : 0;
        break;
    case EntityType::swpn:
    case EntityType::xmit:
        points = side == 1 ? -100 : side == -1 ? 50 : side == 0 ? 25 : 0;
        break;
    default:
        break;
    }
    float factor = 1.0f;
    int weapon_type = weapon == nullptr || weapon->obj == nullptr ? -1
                      : weapon->score_type != 0                   ? weapon->score_type
                                                                  : (int) weapon->obj->entity_type;
    if (weapon_type == EntityType::tracer) {
        factor = 1.5f;
    } else if (weapon_type == EntityType::bomb) {
        factor = 1.2f;
    }
    // realism factor (raw 0x57eb1..0x57f9f), in 1/256, from the options record (OPTIONS.CFG). With the shipped
    // defaults (OPTDFLT.CFG) it is 254: mid-air collisions are off, which GOG penalises (G effects / glare: when off).
    // sub_53D92: every easy option of the options record lowers it (SCGameOptions::realism)
    int realism = SCGameOptions::realism();
    factor = factor * (float) realism / 256.0f;
    this->kill_score += points * factor;
    printf("SCORE: %s#%d (type %d, team %d) killed by weapon type %d, %+.1f -> %.1f\n", victim->actor_name.c_str(),
           victim->actor_id, (int) victim->object->entity->entity_type, victim->team_id,
           weapon_type, points * factor,
           this->kill_score);
}

void SCMission::musicRequest(int tune, const char *reason) {
    printf("MUSIC request %d (%s) current=%u requested=%u%s\n", tune, reason, this->Mixer.getMusicID(),
           this->Mixer.getRequestedMusicID(), this->music_applied ? "" : " (music off)");
    if (!musicIsPunctuation(tune)) {
        this->last_music_tune = tune;
    }
    // GOG's request 6502:000b: 20 sets 38E3, any other tune stamps 38E8 (the selector's 15 s punctuation hold)
    if (tune == 20) {
        this->music_landing_asked = true;
    } else {
        this->music_request_time = this->music_clock;
    }
    // MUSIC off (byte_7236B = 0): no tune is started
    if (!this->music_applied) {
        return;
    }
    this->Mixer.playMusic((uint32_t)tune);
}

// AUDIO options applied in flight (options panel, Alt+M / Alt+S, sub_26F7E):
// - MUSIC off stops the music (sub_5A9E6(0)); back on, the music starts again (sub_5AA02), here the last tune;
// - SOUND FX off: no effect is started any more (sub_5A906 tests byte_7236C). The original's stop call
//   (sub_5AA73) tests the flag after it was cleared and so does nothing, which would leave a looping effect (gun,
//   seeker tone) running with no way to stop it; the engine stops every effect instead;
// - DIGITAL FX chooses the digitized clips over the SOUNDFX sequences.
void SCMission::applyAudioOptions() {
    bool music = SCGameOptions::get(SCGameOptions::MUSIC);
    bool sound = SCGameOptions::get(SCGameOptions::SOUND_FX);
    this->digital_fx = SCGameOptions::get(SCGameOptions::DIGITAL_FX);
    if (music != this->music_applied) {
        this->music_applied = music;
        printf("AUDIO music %s\n", music ? "on" : "off");
        if (!music) {
            this->Mixer.stopMusic();
        } else if (this->last_music_tune >= 0) {
            this->Mixer.playMusic((uint32_t)this->last_music_tune);
        }
    }
    if (sound != this->sound_applied) {
        this->sound_applied = sound;
        printf("AUDIO sound fx %s\n", sound ? "on" : "off");
        if (!sound) {
            this->Mixer.stopAllSoundFx();
            this->Mixer.stopSound(5);
        }
    }
}

// Ponctuations de victoire du joueur : 16 (avion), 17 (défense fixe ou objet au sol), 18 (décor ou XMIT).
bool SCMission::musicIsPunctuation(int tune) {
    return tune >= 16 && tune <= 18;
}

void SCMission::musicPollEvents() {
    SCMusicEvent music_event;
    while (this->Mixer.pollMusicEvent(music_event)) {
        printf("MUSIC event type=%d track=%d from=%d link=%d measure=%d\n", (int)music_event.type, music_event.track,
               music_event.fromTrack, music_event.link, music_event.measure);
        bool punctuation = this->musicIsPunctuation(music_event.track);
        if (music_event.type == SCMusicEvent::TRACK_STARTED && punctuation && this->music_resume_tune >= 0) {
            this->musicRequest(this->music_resume_tune, "reprise apres la ponctuation");
        }
        if (music_event.type == SCMusicEvent::TRACK_FINISHED && this->music_resume_tune >= 0) {
            this->musicRequest(this->music_resume_tune, "piste terminee, reprise");
        }
    }
}

uint8_t SCMission::musicScanEnemies(SCMissionActors *excluded) {
    uint8_t flags = 0;
    Vector3D player_position = this->player->plane->position;
    for (auto actor : this->actors) {
        if (actor == excluded || actor == this->player || !actor->is_active || actor->is_destroyed) {
            continue;
        }
        if (actor->object == nullptr || actor->object->entity == nullptr || !actor->object->alive ||
            actor->team_id != 255) {
            continue;
        }
        Vector3D position = actor->plane != nullptr ? actor->plane->position : actor->object->position;
        if ((position - player_position).Length() >= 18520.0f) {
            continue;
        }
        EntityType type = actor->object->entity->entity_type;
        if (actor->plane != nullptr && type == EntityType::jet && !actor->plane->ejected) {
            flags |= 1;
        }
        if (type == EntityType::swpn || type == EntityType::ground || type == EntityType::xmit ||
            type == EntityType::ship || type == EntityType::carr) {
            flags |= 2;
        }
    }
    return flags;
}

float SCMission::playerDamage() {
    float current = 0.0f;
    float initial = 0.0f;
    for (auto &system : this->player->object->entity->sysm) {
        auto health_system = this->player->plane->system_health.find(system.first);
        for (auto &sub_system : system.second) {
            initial += (float)sub_system.second;
            if (health_system != this->player->plane->system_health.end() &&
                health_system->second.find(sub_system.first) != health_system->second.end()) {
                current += (float)health_system->second[sub_system.first];
            } else {
                current += (float)sub_system.second;
            }
        }
    }
    return initial > 0.0f ? 1.0f - current / initial : 0.0f;
}

bool SCMission::enemyOnPlayerSix() {
    SCPlane *player_plane = this->player->plane;
    for (auto actor : this->actors) {
        if (actor == this->player || actor->plane == nullptr || !actor->is_active || actor->is_destroyed ||
            actor->team_id != 255 || actor->plane->ejected) {
            continue;
        }
        Vector3D to_player = player_plane->position - actor->plane->position;
        if (to_player.Length() >= 3500.0f) {
            continue;
        }
        Vector3D from_player = actor->plane->position - player_plane->position;
        bool nose_on_player = actor->plane->forward.AngleBetween(to_player) < 45.0f;
        bool behind_player = player_plane->forward.DotProduct(&from_player) < 0.0f;
        if (nose_on_player && behind_player) {
            return true;
        }
    }
    return false;
}

bool SCMission::musicFallback() {
    if (this->mission_over && this->mission_won) {
        this->musicRequest(12, "fin de combat, mission terminee et gagnee");
        return true;
    }
    if (this->music_combat_happened && !this->music_end_played) {
        this->music_end_played = true;
        this->musicRequest(13, "fin de combat");
        return true;
    }
    return false;
}

int SCMission::playerDamagePoints() {
    // GOG 504e:002e: the sum of the 23 damage bytes of the player's systems (max - left for each)
    int total = 0;
    for (auto &zone : this->player->object->entity->sysm) {
        auto hz = this->player->plane->system_health.find(zone.first);
        for (auto &system : zone.second) {
            int left = system.second;
            if (hz != this->player->plane->system_health.end()) {
                auto hs = hz->second.find(system.first);
                if (hs != hz->second.end()) {
                    left = hs->second;
                }
            }
            total += (std::max)(0, (int) system.second - left);
        }
    }
    return total;
}

// GOG 6502:0061, run by the selector on every pass (from_kill false) and by the kill handler for an enemy's death
// (sub_5AA49, from_kill true). A finished, won mission (+A1h and sub_1CB83 on +68h): 0Ch the first pass without
// enemies (latch 38EB, time 38E4), 0Ch again within 45 s while none come back, an enemy clears the latch, and
// after 45 s without enemies 14h if 20 was ever asked for. From a kill only: 0Dh when the last pass saw no enemy
// and the clock's second has moved on. It stores the tune and answers whether it chose one. The listing's version
// ran only when the enemies had just gone, and rescanned around the killed object (19 for the last aircraft).
bool SCMission::gogMusicFallback(bool from_kill) {
    int tune = -1;
    const char *reason = "";
    uint8_t flags = this->music_enemy_flags;
    if (this->mission_over && this->mission_won) {
        if (!this->music_won_latch) {
            if (flags == 0) {
                this->music_won_latch = true;
                this->music_won_time = this->music_clock;
                tune = 12;
                reason = "mission gagnee, plus d'ennemis";
            }
        } else if (this->music_clock - this->music_won_time < 45.0f) {
            if (flags == 0) {
                tune = 12;
                reason = "mission gagnee, plus d'ennemis";
            } else {
                this->music_won_latch = false;
            }
        } else if (flags != 0) {
            this->music_won_latch = false;
        } else if (this->music_landing_asked) {
            tune = 20;
            reason = "mission gagnee, 45 s sans ennemis";
        }
    }
    int second = (int) floorf(this->music_clock) % 60;
    if (flags == 0 && from_kill && tune < 0 && this->music_last_second < second) {
        tune = 13;
        reason = "fin de combat";
    }
    if (tune < 0) {
        return false;
    }
    if ((uint32_t) tune != this->Mixer.getRequestedMusicID()) {
        this->musicRequest(tune, reason);
    }
    return true;
}

void SCMission::onMusicUpdate() {
    SCPlane *player_plane = this->player->plane;
    if (player_plane->ejected || player_plane->crached || !this->player->object->alive) {
        return;
    }
    if (std::getenv("SC_LISTING_COMBAT") == nullptr) {
        // GOG 6519:0004, every 16 frames (683c:018c). Not while 20 plays or is asked for, nor within 15 s of asking
        // for 0Eh / 0Fh. The enemy flags are this frame's events: an enemy AI thought (DS:1653), an enemy site
        // ticked (1654), with no distance test (live MISN-1A: 1653 set all the way, tune 4 long before the MiGs).
        uint32_t requested = this->Mixer.getRequestedMusicID();
        if (this->Mixer.getMusicID() == 20 || requested == 20) {
            return;
        }
        if ((requested == 14 || requested == 15) && this->music_clock - this->music_request_time < 15.0f) {
            return;
        }
        uint8_t flags = (this->enemy_air_up ? 1 : 0) | (this->enemy_ground_up ? 2 : 0);
        this->music_enemy_flags = flags;
        int second = (int) floorf(this->music_clock) % 60;
        int tune = -1;
        const char *reason = "";
        if (!this->gogMusicFallback(false) && flags != 0) {
            this->music_combat_happened = true;
            // DS:509C (a store fired at the player, listing sub_58ED5) has no writer in GOG: only the tail threat
            if (this->player_tail_threat != nullptr) {
                tune = 9;
                reason = "avion ennemi dans les six heures";
            } else if (this->player_on_enemy_tail) {
                tune = 5;
                reason = "le joueur dans les six heures d'un ennemi";
            } else {
                int damage = this->playerDamagePoints();
                if (damage > this->music_damage_ref) {
                    tune = 7;
                    reason = "degats recus";
                } else if (this->gun_site_fire_latched) {
                    tune = 6;
                    reason = "site de tir sur le joueur";
                } else if (this->enemy_attack) {
                    tune = 6;
                    reason = "attaque ennemie";
                    this->music_attack_time = this->music_clock;
                } else if (this->music_clock - this->music_attack_time < 20.0f) {
                    tune = 6;
                    reason = "attaque ennemie (20 s)";
                } else if (flags & 1) {
                    tune = 4;
                    reason = "avion ennemi actif";
                } else if (flags & 2) {
                    tune = 19;
                    reason = "sites ennemis seuls";
                }
                // the damage reference is resampled once the clock's second has moved on (not at the minute wrap)
                if (this->music_last_second < second) {
                    this->music_damage_ref = damage;
                }
            }
        }
        this->music_last_second = second;
        if (tune >= 0 && (uint32_t) tune != requested) {
            this->musicRequest(tune, reason);
        }
        return;
    }
    if (this->Mixer.getMusicID() == 20 || this->Mixer.getRequestedMusicID() != this->Mixer.getMusicID()) {
        return;
    }
    uint8_t flags = this->musicScanEnemies(nullptr);
    this->music_enemy_flags = flags;
    if (flags == 0) {
        this->musicFallback();
        return;
    }
    this->music_combat_happened = true;
    int tune = 19;
    const char *reason = "menaces au sol seules";
    float damage = this->playerDamage();
    if (this->player->weapon_shooted_at_me != nullptr || this->player_tail_threat != nullptr) {
        tune = 9;
        reason = "missile ou avion sur le joueur";
    } else if (this->enemyOnPlayerSix()) {
        tune = 5;
        reason = "ennemi dans les six heures";
    } else if (damage >= 0.75f) {
        tune = 7;
        reason = "degats >= 75 %";
    } else if (damage >= 0.35f) {
        tune = 6;
        reason = "degats >= 35 %";
    } else if (flags & 1) {
        tune = 4;
        reason = "avion ennemi proche";
    }
    if ((uint32_t)tune != this->Mixer.getMusicID()) {
        this->musicRequest(tune, reason);
    }
}

void SCMission::onActorDestroyed(SCMissionActors *actor) {
    SCPlane *player_plane = this->player->plane;
    if (actor == this->player || player_plane->crached || !this->player->object->alive) {
        return;
    }
    if (actor->plane != nullptr && actor->plane->ejected) {
        return;
    }
    if (actor->object == nullptr || actor->object->entity == nullptr) {
        return;
    }
    EntityType type = actor->object->entity->entity_type;
    if (type != EntityType::jet && type != EntityType::swpn && type != EntityType::ground && type != EntityType::ornt &&
        type != EntityType::xmit && type != EntityType::ship && type != EntityType::carr && type != EntityType::lson) {
        return;
    }
    printf("MUSIC destroyed %s#%d team=%d by=%s\n", actor->actor_name.c_str(), actor->actor_id, actor->team_id,
           actor->last_hit_by != nullptr ? actor->last_hit_by->actor_name.c_str() : "none");
    if (actor->team_id == 255 && std::getenv("SC_LISTING_COMBAT") == nullptr) {
        // GOG sub_5AA49 -> 6502:0061 with the last pass's enemy flags (no rescan, no 19 for the last aircraft)
        if (this->gogMusicFallback(true) || actor->last_hit_by != this->player) {
            return;
        }
        int punctuation = 18;
        if (type == EntityType::jet) {
            punctuation = 16;
        } else if (type == EntityType::swpn || type == EntityType::ground || type == EntityType::ship ||
                   type == EntityType::carr) {
            punctuation = 17;
        }
        int current = (int)this->Mixer.getMusicID();
        this->music_resume_tune = current;
        if (current == 5) {
            this->music_resume_tune = 4;
        } else if (current == 8) {
            this->music_resume_tune = (this->music_enemy_flags & 1) ? 4 : 19;
        } else if (current == 21) {
            this->music_resume_tune = 19;
        }
        this->musicRequest(punctuation, "victoire du joueur");
        return;
    }
    if (actor->team_id == 255) {
        uint8_t before = this->music_enemy_flags;
        uint8_t after = this->musicScanEnemies(actor);
        this->music_enemy_flags = after;
        bool changed = false;
        if ((before & 1) && !(after & 1)) {
            this->musicRequest(19, "dernier avion ennemi abattu");
            changed = true;
        } else if (before != 0 && after == 0) {
            changed = this->musicFallback();
        }
        if (changed || actor->last_hit_by != this->player) {
            return;
        }
        int punctuation = 18;
        if (type == EntityType::jet) {
            punctuation = 16;
        } else if (type == EntityType::swpn || type == EntityType::ground || type == EntityType::ship ||
                   type == EntityType::carr) {
            punctuation = 17;
        }
        int current = (int)this->Mixer.getMusicID();
        this->music_resume_tune = current;
        if (current == 5) {
            this->music_resume_tune = 4;
        } else if (current == 8) {
            this->music_resume_tune = (this->music_enemy_flags & 1) ? 4 : 19;
        } else if (current == 21) {
            this->music_resume_tune = 19;
        }
        this->musicRequest(punctuation, "victoire du joueur");
        return;
    }
    if (actor->team_id == this->player->team_id) {
        this->musicRequest(14, "objet de l'equipe du joueur detruit");
    } else {
        this->musicRequest(15, "objet allie detruit");
    }
}

void SCMission::executeProg(std::vector<PROG> *prog) {
    
}
// sub_378CA: sub_32901 reads the terrain's AVG table (PAK entry 6), one height per 20 km block, the highest ground of
// the block. While the point is at or above that height the routine returns it as the ground; only below it does it
// look for the surface under the point (the objects of the block, sub_32F55 / sub_33080), which the mesh height
// stands for here. The AI's floors therefore sit on the block's highest ground once it flies above it: in MISN-1A
// the C-130 at 6500 m over a block of AVG 5110 keeps its altitude, its FLY_TO_WP point at 5100 m being under that
// floor (ground + 250 m, sub_49C2E), as in the original's RAM. Before, the floor used the mesh height (4600 m) and
// the C-130 dived to 5100 m.
float SCMission::aiGroundHeight(Vector3D position) {
    RSArea *terrain = this->area;
    if (terrain == nullptr) {
        return 0.0f;
    }
    float mesh = terrain->getY(position.x, position.z);
    int centre = BLOCK_WIDTH * BLOCK_PER_MAP_SIDE_DIV_2;
    float fx = position.x + centre;
    float fz = position.z + centre;
    if (fx < 0.0f || fz < 0.0f) {
        return mesh;
    }
    int bx = (int) fx / BLOCK_WIDTH;
    int bz = (int) fz / BLOCK_WIDTH;
    if (bx >= BLOCK_PER_MAP_SIDE || bz >= BLOCK_PER_MAP_SIDE) {
        return mesh;
    }
    float block_top = terrain->elevation[bz * BLOCK_PER_MAP_SIDE + bx];
    if (position.y >= block_top) {
        return block_top;
    }
    return mesh;
}

uint8_t SCMission::getAreaID(Vector3D position) {
    uint8_t area_id = 255;
    float smallest_area_width = (std::numeric_limits<float>::max)();
    
    for (auto ar: this->mission->mission_data.areas) {
        if (ar->contains(position)) {
            if (area_id == 255 || ar->AreaWidth <= smallest_area_width) {
                smallest_area_width = ar->AreaWidth;
                area_id = ar->id;
            }
        }
    }
    
    return area_id;
}
SCMissionScene *SCMission::findSceneAt(Vector3D position) {
    std::vector<AREA *> &areas = this->mission->mission_data.areas;
    for (auto sc_scene: this->scenes) {
        MISN_SCEN *scene = sc_scene->scene;
        if (scene->is_enabled == 0) {
            continue;
        }
        uint16_t area_index = (uint16_t) scene->area_id;
        if (area_index >= areas.size()) {
            continue;
        }
        if (areas[area_index]->contains(position)) {
            return sc_scene;
        }
    }
    return nullptr;
}

void SCMission::placeRelativeToPlayer(SCMissionActors *actor) {
    if (this->player == nullptr || this->player->plane == nullptr) {
        return;
    }
    SCPlane *player_plane = this->player->plane;
    MISN_PART *part = actor->object;
    Matrix orientation;
    orientation.Identity();
    orientation.rotateM(tenthOfDegreeToRad(player_plane->yaw), 0, 1, 0);
    orientation.rotateM(tenthOfDegreeToRad(player_plane->pitch), 1, 0, 0);
    orientation.rotateM(tenthOfDegreeToRad(player_plane->roll), 0, 0, 1);
    Vector3D offset = part->relative_position;
    Vector3D position = {
        player_plane->x,
        player_plane->y,
        player_plane->z
    };
    position.x += offset.x * orientation.v[0][0] + offset.y * orientation.v[1][0] + offset.z * orientation.v[2][0];
    position.y += offset.x * orientation.v[0][1] + offset.y * orientation.v[1][1] + offset.z * orientation.v[2][1];
    position.z += offset.x * orientation.v[0][2] + offset.y * orientation.v[1][2] + offset.z * orientation.v[2][2];
    part->position = position;

    float nose_x = -orientation.v[2][0];
    float nose_z = -orientation.v[2][2];
    float heading = radToDegree(atan2f(nose_x, -nose_z)) + (float) part->relative_azymuth;
    heading = fmodf(heading, 360.0f);
    if (heading < 0.0f) {
        heading += 360.0f;
    }
    part->azymuth = (uint16_t) roundf(heading) % 360;
    printf("PLACE %s#%d offset (%.0f %.0f %.0f) azimuth %d speed %d -> (%.1f %.1f %.1f) heading %.1f; player yaw %d "
           "pitch %d roll %d\n",
           actor->actor_name.c_str(), actor->actor_id, offset.x, offset.y, offset.z, (int) part->relative_azymuth,
           (int) part->speed, position.x, position.y, position.z, heading, (int) player_plane->yaw,
           (int) player_plane->pitch, (int) player_plane->roll);

    if (actor->plane != nullptr) {
        actor->plane->x = position.x;
        actor->plane->y = position.y;
        actor->plane->z = position.z;
        actor->plane->yaw = norm3600((360.0f - heading) * 10.0f);
        // Vitesse initiale le long du nouveau nez (AIAircraft_SpawnAndConditionalLoadProfile_53363).
        if (part->speed != 0) {
            float spawn_yaw = tenthOfDegreeToRad(actor->plane->yaw);
            float spawn_speed = (float) part->speed;
            actor->plane->velocity = Vector3D(-sinf(spawn_yaw) * spawn_speed, 0.0f, -cosf(spawn_yaw) * spawn_speed);
        }
        if (actor->pilot != nullptr) {
            // the pilot's hold targets are the new state (GOG's tick 13fc:002b sets every target to the current one):
            // its fallback steering runs once before the brain's first think and reads target_azimut as a heading in
            // tenths (3600 - yaw) and target_climb as an altitude; yaw / 10 and the load-time 0 had MISN-13A's MiGs
            // roll left toward a 59 deg dive on their first tick, where GOG's roll right toward the player
            actor->pilot->target_azimut = norm3600(3600.0f - actor->plane->yaw);
            actor->pilot->target_climb = (int) position.y;
        }
    }
}

void SCMission::startScenes() {
    std::vector<AREA *> &areas = this->mission->mission_data.areas;
    this->global_scene = nullptr;
    this->current_scene = nullptr;
    for (auto sc_scene: this->scenes) {
        if ((uint16_t) sc_scene->scene->area_id >= areas.size()) {
            this->global_scene = sc_scene;
            break;
        }
    }
    if (this->global_scene != nullptr) {
        MissionEventSceneActivated global_activated;
        global_activated.scene = this->global_scene->scene;
        global_activated.mission = this;
        this->messageBus.publish(std::make_unique<MissionEventSceneActivated>(global_activated));
    }
    if (this->player != nullptr && this->player->plane != nullptr) {
        Vector3D player_position = {
            this->player->plane->x,
            this->player->plane->y,
            this->player->plane->z
        };
        this->current_scene = this->findSceneAt(player_position);
        if (this->current_scene != nullptr) {
            MissionEventSceneActivated current_activated;
            current_activated.scene = this->current_scene->scene;
            current_activated.mission = this;
            this->messageBus.publish(std::make_unique<MissionEventSceneActivated>(current_activated));
        }
    }
}
void SCMission::finishScenes() {
    if (this->global_scene != nullptr) {
        this->global_scene->runLeaving();
    }
    if (this->current_scene != nullptr && this->current_scene != this->global_scene) {
        this->current_scene->runLeaving();
    }
}

SCProg *SCMission::createProg(SCMissionActors *actor, std::vector<PROG> prog, uint8_t prog_id) {
    return new SCProg(actor, prog, this, prog_id);
}
