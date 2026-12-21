#include "DebugStrike.h"
#include "../../strike_commander/SCAIBrain.h"
#include "../../strike_commander/SCTrig.h"
#include "../../engine/gametimer.h"
#include <cctype>
#include <cmath>
#include <imgui.h>
#include <imgui_impl_opengl2.h>
#include <imgui_impl_sdl2.h>
#include <optional>
#include <tuple>
#include <fstream>
#include <sstream>

struct imperial_plane_data {
    float LmaxDef{0.0f};
    float LminDef{0.0f};
    float Fmax{0.0f};
    float Fmin{0.0f};
    float ELEVF_CSTE{0.0f};
    float ROLLF_CSTE{0.0f};
    float s{0.0f};
    float W{0.0f};
    float fuel_weight{0.0f};
    float Mthrust{0.0f};
    float b{0.0f};
    float ie_pi_AR{0.0f};
    float MIN_LIFT_SPEED{0.0f};
};

std::unordered_map<std::string, imperial_plane_data> imperial_planes = {
    {"747", {4.0f, -2.0f, 50.0f, 80.0f, 25.0f, 50.0f, 5500.0f, 500000.0f, 100000.0f, 200000.0f, 220.0f, .83f, 200.0f}},
    {"F-18", {9.0f, - 6.0f, 50.0f, 60.0f, 30.0f, 100.0f, 510.0f, 24000.0f, 12000.0f, 32000.0f, 38.0f, .90f, 200.0f}},
    {"F-16DES", {10.0f, -7.0f, 40.0f, 40.0f, 30.0f, 100.0f, 390.0f, 18000.0f, 8000.0f, 23000.0f, 32.0f, .93f, 120.0f}},
    {"F-16GRAY", {10.0f, -7.0f, 40.0f, 40.0f, 30.0f, 100.0f, 390.0f, 18000.0f, 8000.0f, 23000.0f, 32.0f, .93f, 120.0f}},
    {"F-15", {8.0f, -5.0f, 30.0f, 60.0f, 32.0f, 140.0f, 608.0f, 28000.0f, 14000.0f, 46000.0f, 43.0f, .87f, 100.0f}}};

DebugStrike::DebugStrike() : SCStrike() {}

DebugStrike::~DebugStrike() {}


void DebugStrike::setMission(std::string mission_name) {
    bool reload = this->current_mission != nullptr;
    if (reload) {
        printf("DEBUG: nettoyage de la mission %s avant %s\n", this->miss_file_name.c_str(), mission_name.c_str());
        this->disablePlayerAI();
        target = nullptr;
        this->debug_entity_mode = DebugEntityMode::Actor;
        this->debug_entity = nullptr;
        this->debug_scene = nullptr;
        this->debug_area = nullptr;
        this->debug_spot = nullptr;
        this->debug_order_command = prog_op::OP_NOOP;
        this->debug_order_arg = 0;
        this->debug_order_arg2 = 0xFF;
        this->debug_order_executed = false;
        this->debug_order_target = nullptr;
        this->saved_target = nullptr;
        this->player_ai_accumulator = 0.0f;
        this->maneuver_test = false;
        this->bench_active = false;
        this->bench_trace.clear();
        this->decision_trace_active = false;
        this->decision_actor_id = -1;
        this->decision_last.clear();
        this->decision_lines.clear();
        for (auto object : this->simulated_objects) {
            delete object;
        }
        this->simulated_objects.clear();
        this->ejected_object = nullptr;
    }
    SCStrike::setMission(mission_name.c_str());
    if (reload) {
        printf("DEBUG: musique arretee (%u), musique de la nouvelle mission\n", Mixer.getMusicID());
        Mixer.stopMusic();
        this->current_mission->startMusic();
    }
}

void DebugStrike::init() {
    SCStrike::init();
}
void DebugStrike::runFrame(void) {
    SCMissionActors *player = this->current_mission->player;
    if (player->brain != nullptr && !this->pause_simu && this->camera_mode != View::AUTO_PILOT) {
        player->pilot->plane = this->player_plane;
        this->player_ai_accumulator += GameTimer::getInstance().getDeltaTime();
        if (this->player_ai_accumulator > 1.0f) {
            this->player_ai_accumulator = 1.0f;
        }
        while (this->player_ai_accumulator >= SCAIBrain::TICK_DURATION) {
            this->player_ai_accumulator -= SCAIBrain::TICK_DURATION;
            if (this->bench_active) {
                this->benchTick();
            } else if (this->maneuver_test) {
                this->maneuverTestTick();
            } else if (this->bot_strike_run) {
                // the bot flies its own attack run: the AI waits (it would fire its stores out of their seeker cone)
            } else {
                this->restoreDebugOrder();
                player->brain->tick();
                this->debug_order_executed = player->current_command_executed;
            }
        }
        player->pilot->FlyTo();
        this->botAssist();
    }
    if (this->debug_tail != nullptr && this->current_mission != nullptr) {
        this->current_mission->player_tail_seen = this->debug_tail;
    }
    this->botTick();
    SCStrike::runFrame();
    this->decisionTracePoll();
    this->autotestTick();
}

// The game's nav map, which also runs the autotest script while it is open (the flight's own frame, which
// normally runs it, is paused under the map)
class DebugNavMap : public SCNavMap {
public:
    DebugStrike *strike{nullptr};
    ~DebugNavMap() {
        if (this->strike != nullptr && this->strike->open_map == this) {
            this->strike->open_map = nullptr;
        }
    }
    void runFrame(void) override {
        SCNavMap::runFrame();
        if (this->strike != nullptr && this->isRunning()) {
            this->strike->autotestTick();
        }
    }
};

void DebugStrike::afterInput() {
    SCStrike::afterInput();
    if (this->stick_frames > 0 && this->player_plane != nullptr) {
        this->stick_frames--;
        if (this->stick_dir > 0) {
            this->keyPitchDown();
        } else {
            this->keyPitchUp();
        }
    }
    if (this->roll_frames > 0 && this->player_plane != nullptr) {
        this->roll_frames--;
        if (this->roll_dir > 0) {
            this->keyRollRight();
        } else {
            this->keyRollLeft();
        }
    }
}

void DebugStrike::keyShowNavMap() {
    if (this->open_map != nullptr) {
        this->open_map->stop();
        this->open_map = nullptr;
        return;
    }
    DebugNavMap *nav_screen = new DebugNavMap();
    nav_screen->init();
    nav_screen->SetName((char *) this->current_mission->world->tera.c_str());
    nav_screen->mission = this->current_mission;
    nav_screen->missionObj = this->current_mission->mission;
    nav_screen->current_nav_point = &this->nav_point_id;
    nav_screen->strike = this;
    this->open_map = nav_screen;
    Game->addActivity(nav_screen);
}

// Scripted test (debugger --autotest SCRIPT MISSION). Each script line is "FRAME COMMAND [ARG]":
//   t / ctrl_t / alt_t : the target key with that modifier      zin / zout : radar range keys
//   radar : radar MFD on/off      gnd : air/ground radar          weapon : next weapon (opens the MFD first)
//   fire : trigger for one frame  autopilot : autopilot key       throttle N
//   log : write target, radar and weapon state to autotest.log    shot NAME : save the frame as NAME.bmp
//   sfx 0|1 / music 0|1 : SOUND FX / MUSIC off or on, as Alt+S / Alt+M
//   tune N : play flight tune N on the mixer (after "music 0": reference recordings of each tune)
//   engine 0|1 / digital 0|1 : ENGINE / DIGITAL FX          fx N : effect N at the camera, full volume
//   quit : leave the program
void DebugStrike::autotestTick() {
    if (autotest_script.empty()) {
        return;
    }
    // runFrame leaves the drawn, interpolated state in place until the next frame's restore(): a command that moves
    // an aircraft (the autopilot's line-up, a placement) would be overwritten by it. The script acts on the exact
    // state, as a key pressed in checkKeyboard does. (Before, the autopilot line-up was undone: the player kept its
    // climb and heading through the fly-by and the camera looked down on it.)
    this->render_interp.restore();
    if (!this->autotest_loaded) {
        this->autotest_loaded = true;
        std::ifstream f(autotest_script);
        std::string line;
        while (std::getline(f, line)) {
            std::istringstream is(line);
            int frame;
            if (!(is >> frame)) {
                continue;
            }
            std::string rest;
            std::getline(is, rest);
            size_t p = rest.find_first_not_of(" \t");
            this->autotest.push_back({frame, p == std::string::npos ? "" : rest.substr(p)});
        }
    }
    this->autotest_frame++;
    if (this->current_mission != nullptr && this->current_mission->mission_ended) {
        FILE *end_log = fopen("autotest.log", "a");
        if (end_log != nullptr) {
            fprintf(end_log, "frame %d: mission ended, exit %d, score %d, landed %d, alt %.0f speed %.0f\n",
                    this->autotest_frame, (int) this->current_mission->exit_code, (int) GameState.mission_report.score, (int) this->player_plane->landed, this->player_plane->y,
                    this->player_plane->worldVelocity().Length());
            fclose(end_log);
        }
        std::exit(0);
    }
    if (this->hold_frames > 0 && this->hold_actor != nullptr) {
        // the target is fixed in the world on the path of the first round fired, hold_distance from where that
        // round was, raised by hold_offset m (the round flies straight into the point, or passes that far below it)
        if (!this->hold_point_set) {
            for (auto round : this->player_plane->weaps_object) {
                if (round->alive && round->obj != nullptr && round->obj->entity_type == EntityType::tracer) {
                    Vector3D v = {round->vx, round->vy, round->vz};
                    if (v.Length() > 1.0f) {
                        this->hold_point = Vector3D{round->x, round->y, round->z} + v * (this->hold_distance / v.Length()) +
                                           Vector3D{0.0f, this->hold_offset, 0.0f};
                        this->hold_point_set = true;
                    }
                    break;
                }
            }
        }
        Vector3D p = this->hold_point_set ? this->hold_point
                                          : Vector3D{this->player_plane->x, this->player_plane->y + 2000.0f, this->player_plane->z};
        this->hold_actor->plane->x = p.x;
        this->hold_actor->plane->y = p.y;
        this->hold_actor->plane->z = p.z;
        this->hold_actor->object->position = p;
        this->keyFirePrimary();
        if (--this->hold_frames == 0) {
            FILE *hold_log = fopen("autotest.log", "a");
            if (hold_log != nullptr) {
                fprintf(hold_log, "frame %d: held %s at %.0f m: health %d alive %d\n", this->autotest_frame,
                        this->hold_actor->actor_name.c_str(), this->hold_distance, (int) this->hold_actor->health,
                        this->hold_actor->object->alive ? 1 : 0);
                fclose(hold_log);
            }
        }
    }
    if (this->gunat_frames > 0 && this->gunat_actor != nullptr) {
        SCMissionActors *t = this->gunat_actor;
        bool down = t->is_destroyed || t->object == nullptr || !t->object->alive;
        if (down || --this->gunat_frames == 0) {
            FILE *g = fopen("autotest.log", "a");
            if (g != nullptr) {
                fprintf(g, "frame %d: gunat %s %s after %d frames\n", this->autotest_frame, t->actor_name.c_str(),
                        down ? "down" : "still up", this->autotest_frame - this->gunat_start);
                fclose(g);
            }
            printf("GUNAT END %s %s\n", t->actor_name.c_str(), down ? "down" : "up");
            this->gunat_frames = 0;
        } else {
            if ((this->autotest_frame - this->gunat_start) % 18 == 0) {
                Vector3D v = this->player_plane->worldVelocity();
                float len = v.Length();
                Vector3D dir = len > 1.0f ? v * (1.0f / len) : this->player_plane->forward;
                Vector3D p = Vector3D{this->player_plane->x, this->player_plane->y, this->player_plane->z} +
                             dir * this->gunat_distance;
                t->plane->x = p.x;
                t->plane->y = p.y;
                t->plane->z = p.z;
                t->object->position = p;
                if (this->gunat_astern) {
                    // how far the target's nose turned from the player's since the last copy
                    Vector3D tf = t->plane->forward;
                    Vector3D pf = this->player_plane->forward;
                    float c = tf.DotProduct(&pf) / (std::max)(1e-6f, tf.Length() * pf.Length());
                    float drift = acosf((std::max)(-1.0f, (std::min)(1.0f, c))) * 180.0f / (float) M_PI;
                    if (((this->autotest_frame - this->gunat_start) / 18) % 20 == 0) {
                        // and the player's nose above its track (angle of attack): the target sits on the track,
                        // the rounds leave along the nose
                        Vector3D pu = this->player_plane->upAxis();
                        float aoa = atan2f(-dir.DotProduct(&pu), dir.DotProduct(&pf)) * 180.0f / (float) M_PI;
                        printf("GUNAT DRIFT %.0f deg, player nose above its track %.1f deg\n", drift, aoa);
                    }
                    // track: the target also flies the player's track at its own speed. Not in the original's
                    // copy (tu20_hits.py --astern): its target keeps its own world velocity, measured on the
                    // wingman: 10 m right, 36 m back and 8 m down of the player in 15 frames after a copy
                    Vector3D pv = this->player_plane->velocity;
                    float pl = pv.Length();
                    if (this->gunat_track && pl > 1e-3f) {
                        t->plane->velocity = pv * (t->plane->velocity.Length() / pl);
                    }
                    t->plane->pitch = this->player_plane->pitch;
                    t->plane->yaw = this->player_plane->yaw;
                    t->plane->roll = this->player_plane->roll;
                }
            }
            this->keyFireGun();
        }
    }
    for (auto &entry : this->autotest) {
        if (entry.first != this->autotest_frame) {
            continue;
        }
        std::istringstream is(entry.second);
        std::string cmd, arg;
        is >> cmd >> arg;
        if (cmd == "bot") {
            // bot: fly the rest of the mission (take-off, autopilot, fights, strikes, landing); "bot off" stops it.
            // Outside the chain below (MSVC's nesting limit)
            if (arg == "off") {
                this->bot_state = BotState::Off;
                this->botReleaseJet();
            } else {
                this->bot_state = BotState::Cruise;
                this->bot_next_frame = 0;
                // the objectives, as the ESC menu lists them
                for (const MissionObjective &o : this->missionObjectives()) {
                    printf("BOT objective %s: %s | %s\n", o.state == 2 ? "done" : (o.state == 1 ? "now " : "    "),
                           o.order.c_str(), o.text.c_str());
                }
            }
            continue;
        }
        if (cmd == "killme") {
            // killme: the player's aircraft is killed where it is (as the kill handler leaves it: not alive, the
            // wreck falls), e.g. on the automatic landing's glide path. Outside the chain below (MSVC's nesting limit)
            this->current_mission->player->object->alive = false;
            continue;
        }
        if (cmd == "behind" || cmd == "dist") {
            FILE *log = fopen("autotest.log", "a");
            // behind A B DIST: put aircraft B DIST behind aircraft A along A's flight path (position only, B keeps
            // its heading and speed); dist A B: log their distance. Names as NAME or NAME#ID (MISN-1A: does a MiG
            // run into the C-130, compared with scripts/dosbox_x/c130_watch.py)
            std::string other;
            float behind_dist = 0.0f;
            is >> other >> behind_dist;
            auto named = [](SCMissionActors *actor, const std::string &n) {
                return actor->actor_name == n || actor->actor_name + "#" + std::to_string(actor->actor_id) == n;
            };
            SCMissionActors *a = nullptr;
            SCMissionActors *b = nullptr;
            for (auto actor : this->current_mission->actors) {
                if (actor->plane != nullptr && actor->object != nullptr && actor->object->alive) {
                    if (named(actor, arg) && a == nullptr) {
                        a = actor;
                    } else if (named(actor, other) && b == nullptr) {
                        b = actor;
                    }
                }
            }
            if (a != nullptr && b != nullptr) {
                Vector3D pa = {a->plane->x, a->plane->y, a->plane->z};
                if (cmd == "behind") {
                    Vector3D v = a->plane->worldVelocity();
                    if (v.Length() > 1.0f) {
                        v.Normalize();
                    } else {
                        v = a->plane->forward;
                    }
                    Vector3D p = pa - v * behind_dist;
                    b->plane->x = p.x;
                    b->plane->y = p.y;
                    b->plane->z = p.z;
                    b->object->position = p;
                }
                Vector3D pb = {b->plane->x, b->plane->y, b->plane->z};
                Vector3D d = pb - pa;
                if (log != nullptr) {
                    fprintf(log, "frame %d: %s %s %s distance %.0f speeds %.0f %.0f\n", this->autotest_frame,
                            cmd.c_str(), arg.c_str(), other.c_str(), d.Length(), a->plane->worldVelocity().Length(),
                            b->plane->worldVelocity().Length());
                }
            } else if (log != nullptr) {
                fprintf(log, "frame %d: %s %s %s: not both alive\n", this->autotest_frame, cmd.c_str(), arg.c_str(),
                        other.c_str());
            }
            if (log != nullptr) {
                fclose(log);
            }
            continue;
        }
        if (cmd == "fbdump") {
            // fbdump NAME: the last 320x200 indexed picture (cockpit, HUD) as NAME.idx and the palette in use as
            // NAME.pal (256 x RGB, 8 bits a component), to read which palette index a pixel has. Outside the chain
            // below, which is at MSVC's nesting limit.
            FrameBuffer *vfb = VGA.getFrameBuffer();
            VGAPalette *pal = VGA.getPalette();
            if (FILE *f = fopen((arg + ".idx").c_str(), "wb")) {
                fwrite(vfb->framebuffer, 1, (size_t) vfb->width * vfb->height, f);
                fclose(f);
            }
            if (FILE *f = fopen((arg + ".pal").c_str(), "wb")) {
                for (int k = 0; k < 256; k++) {
                    uint8_t rgb[3] = {pal->colors[k].r, pal->colors[k].g, pal->colors[k].b};
                    fwrite(rgb, 1, 3, f);
                }
                fclose(f);
            }
            if (this->cockpit != nullptr && this->cockpit->cockpit != nullptr) {
                RLEShape &norm = this->cockpit->cockpit->MONI.INST.RAWS.NORM;
                // the RAWS NORM shape's bytes as decoded (RLE, after any LZ), as far as Expand reads them
                if (FILE *f = fopen((arg + ".norm").c_str(), "wb")) {
                    if (norm.data != nullptr) {
                        std::vector<uint8_t> scratch(320 * 200 * 4, 0);
                        size_t used = 0;
                        Point2D keep = norm.position;
                        Point2D mid = {160, 100};
                        norm.SetPosition(&mid);
                        norm.Expand(scratch.data(), &used);
                        norm.SetPosition(&keep);
                        fwrite(norm.data, 1, used, f);
                    }
                    fclose(f);
                }
            }
            continue;
        }
        if (cmd == "setflag") {
            // setflag N,V: mission flag N = V (as scripts/dosbox_x/m3c_watch.py writes it in the original). Outside
            // the chain below, which is at MSVC's nesting limit (C1061).
            int n = 0, v = 0;
            std::vector<int16_t> &flags = this->current_mission->mission->mission_data.flags;
            if (std::sscanf(arg.c_str(), "%d,%d", &n, &v) == 2 && n >= 0 && (size_t) n < flags.size()) {
                flags[n] = (int16_t) v;
            }
            continue;
        }
        if (cmd == "sfx" || cmd == "music" || cmd == "engine" || cmd == "digital") {
            // sfx / music / engine / digital 0|1: SOUND FX, MUSIC, ENGINE, DIGITAL FX as Alt+S / Alt+M / Alt+E and
            // the AUDIO screen set them in flight (recordings of one kind of sound); outside the chain below (C1061)
            SCGameOptions::Id id = cmd == "sfx"      ? SCGameOptions::SOUND_FX
                                   : cmd == "music"  ? SCGameOptions::MUSIC
                                   : cmd == "engine" ? SCGameOptions::ENGINE_SOUND
                                                     : SCGameOptions::DIGITAL_FX;
            SCGameOptions::set(id, std::atoi(arg.c_str()) != 0);
            if (this->current_mission != nullptr) {
                this->current_mission->applyAudioOptions();
            }
            continue;
        }
        if (cmd == "fx") {
            // fx N: effect N (SoundEffectIds) at the camera, full volume, as the game chooses it (digitized clip or
            // SOUNDFX sequence): reference recordings of each effect; outside the chain below (C1061)
            if (this->current_mission != nullptr) {
                this->current_mission->playEffect((SoundEffectIds) std::atoi(arg.c_str()),
                                                  SCRenderer::getInstance().getCamera()->getPosition());
            }
            printf("AUTOTEST frame %d: fx %s\n", this->autotest_frame, arg.c_str());
            continue;
        }
        if (cmd == "tune") {
            // tune N: play flight tune N straight on the mixer (with "music 0" first the selector starts none of its
            // own): reference recordings of each tune; outside the chain below (C1061)
            Mixer.playMusic((uint32_t) std::atoi(arg.c_str()));
            printf("AUTOTEST frame %d: tune %s\n", this->autotest_frame, arg.c_str());
            continue;
        }
        if (cmd == "stick") {
            // stick X Y: hold the stick at X % roll right, Y % pull up (stick 0 0 centres it; "stick off" gives the
            // keys back). Outside the chain below (C1061)
            int sx = 0, sy = 0;
            this->script_stick = arg != "off";
            std::sscanf(arg.c_str(), "%d %d", &sx, &sy);
            this->script_stick_x = sx;
            this->script_stick_y = sy;
            continue;
        }
        if (cmd == "groundat") {
            // outside the chain below (C1061)
            FILE *log = fopen("autotest.log", "a");
            // groundat X,Z;X,Z...: the terrain height under each point (to read an original's height above ground
            // from the positions its debugger logs: the same terrain)
            std::string spaced = arg;
            for (char &c : spaced) {
                if (c == ',' || c == ';') {
                    c = ' ';
                }
            }
            std::istringstream points(spaced);
            float gx = 0.0f, gz = 0.0f;
            while (points >> gx >> gz) {
                fprintf(log, "frame %d: ground at %.0f %.0f = %.1f\n", this->autotest_frame, gx, gz,
                        this->player_plane->area->getY(gx, gz));
            }
            fclose(log);
            continue;
        }
        FILE *log = fopen("autotest.log", "a");
        if (cmd == "gunat") {
            // gunat DIST FRAMES NAME: see DebugStrike.h; the named aircraft is made active (MISN-5A's TU-20s only
            // come after the MiG wave)
            int frames = 0;
            std::string name, mode;
            is >> frames >> name >> mode;
            this->gunat_astern = mode == "astern" || mode == "track";
            this->gunat_track = mode == "track";
            this->gunat_actor = nullptr;
            // an active one first (spawned by the mission, flying its own route), else the first inactive one
            for (int pass = 0; pass < 2 && this->gunat_actor == nullptr; pass++) {
                for (auto actor : this->current_mission->actors) {
                    if (actor != this->current_mission->player && actor->plane != nullptr && actor->object != nullptr &&
                        actor->object->alive && !actor->is_destroyed && actor->actor_name == name &&
                        (pass == 1 || actor->is_active)) {
                        this->gunat_actor = actor;
                        break;
                    }
                }
            }
            if (this->gunat_actor != nullptr) {
                this->gunat_actor->is_active = true;
                this->gunat_actor->is_hidden = false;
                this->gunat_actor->plane->on_ground = false;
                this->gunat_distance = (float) std::atof(arg.c_str());
                this->gunat_frames = frames;
                this->gunat_start = this->autotest_frame;
                Vector3D tv = this->gunat_actor->plane->worldVelocity();
                Vector3D pv = this->player_plane->worldVelocity();
                float tl = tv.Length(), pl = pv.Length();
                float cosang = (tl > 1.0f && pl > 1.0f) ? tv.DotProduct(&pv) / (tl * pl) : 1.0f;
                printf("GUNAT START %s#%d active %d speed %.0f player speed %.0f angle between tracks %.0f alt %.0f\n",
                       name.c_str(), this->gunat_actor->actor_id, this->gunat_actor->is_active ? 1 : 0, tl, pl,
                       acosf((std::max)(-1.0f, (std::min)(1.0f, cosang))) * 57.2958f, this->gunat_actor->plane->y);
            }
            if (log != nullptr) {
                fprintf(log, "frame %d: gunat %s %s\n", this->autotest_frame, name.c_str(),
                        this->gunat_actor != nullptr ? "start" : "not found");
                fclose(log);
            }
            continue;
        }
        if (cmd == "comm") {
            // comm WHO LINE: open the comm menu, pick the WHO-th receiver, then its LINE-th listed option (the
            // original's C, WHO, LINE keys); kept out of the else-if chain below, which is at MSVC's nesting limit
            int line = 0;
            is >> line;
            this->cockpit->show_comm = false;
            this->keyCommRadio();
            this->sendCommRadioMessage(std::atoi(arg.c_str()));
            this->sendCommRadioMessage(line);
            if (log != nullptr) {
                fprintf(log, "frame %d: comm %s %d\n", this->autotest_frame, arg.c_str(), line);
            }
        }
        if (cmd == "t" || cmd == "ctrl_t" || cmd == "alt_t" || cmd == "shift_t") {
            SDL_SetModState(cmd == "ctrl_t" ? KMOD_LCTRL : (cmd == "alt_t" ? KMOD_LALT : (cmd == "shift_t" ? KMOD_LSHIFT : KMOD_NONE)));
            this->keyTargetNearest();
            SDL_SetModState(KMOD_NONE);
        } else if (cmd == "w" || cmd == "ctrl_w" || cmd == "alt_w" || cmd == "shift_w" || cmd == "g") {
            SDL_SetModState(cmd == "ctrl_w" ? KMOD_LCTRL : (cmd == "alt_w" ? KMOD_LALT : (cmd == "shift_w" ? KMOD_LSHIFT : KMOD_NONE)));
            if (cmd == "g") {
                this->keyWeaponModeToggle();
            } else {
                this->keyMfdWeapons();
            }
            SDL_SetModState(KMOD_NONE);
            if (log != nullptr) {
                fprintf(log, "%s: selected %d mode %d show_stores %d", cmd.c_str(), this->player_plane->selected_weapon,
                        (int) this->cockpit->weapon_mode, this->player_plane->show_stores ? 1 : 0);
                for (size_t i = 0; i < this->player_plane->weaps_load.size(); i++) {
                    auto *h = this->player_plane->weaps_load[i];
                    if (h != nullptr) {
                        fprintf(log, " [%zu %s x%d]", i, h->name.c_str(), h->nb_weap);
                    }
                }
                fprintf(log, "\n");
            }
        } else if (cmd == "zin") {
            this->keyRadarZoomIn();
        } else if (cmd == "zout") {
            this->keyRadarZoomOut();
        } else if (cmd == "radar") {
            this->keyMfdRadar();
        } else if (cmd == "commlog" && log != nullptr) {
            // commlog: the comm menu options each friendly would list now (seg016:0x2AC filter)
            fprintf(log, "frame %d: comm D4 %d D5 %d D6 %d CD %d on_ground %d target %d\n", this->autotest_frame,
                    this->current_mission->wing_in_formation, this->current_mission->wing_state2,
                    this->current_mission->wing_silent, this->current_mission->enemy_air_up,
                    (int)this->player_plane->on_ground, this->target != nullptr ? 1 : 0);
            for (auto actor : this->current_mission->friendlies) {
                if (actor == this->current_mission->player || actor->profile == nullptr) {
                    continue;
                }
                fprintf(log, "  %s: ", actor->actor_name.c_str());
                for (char c : actor->profile->radi.opts) {
                    fprintf(log, "%c%s", c, this->cockpit->commOptionAvailable(actor, c) ? "+ " : "- ");
                }
                fprintf(log, "\n");
            }
        } else if (cmd == "hitcall" && log != nullptr) {
            // hitcall NAME SHOOTER [DAMAGE]: the hit call (loc_A002) of the AI named NAME, as if SHOOTER's weapon hit
            // it ("none" for no shooter); DAMAGE 1 first takes one point off the aircraft's first system
            std::string shooter_name;
            int damage = 0;
            is >> shooter_name >> damage;
            SCMissionActors *victim = nullptr, *shooter = nullptr;
            for (auto actor : this->current_mission->actors) {
                if (victim == nullptr && actor->actor_name == arg && actor->brain != nullptr && actor->plane != nullptr) {
                    victim = actor;
                }
                if (shooter == nullptr && actor->actor_name == shooter_name) {
                    shooter = actor;
                }
            }
            if (victim != nullptr) {
                if (damage > 0 && !victim->plane->system_health.empty() &&
                    !victim->plane->system_health.begin()->second.empty()) {
                    victim->plane->system_health.begin()->second.begin()->second -= damage;
                }
                victim->brain->hitCall(shooter);
                fprintf(log, "frame %d: TH %d gate6 %d gate7 %d team %d clock %.1f last %d leader_state %d muted %d\n",
                        this->autotest_frame, victim->profile->ai.atrb.TH, victim->brain->talkGate(6) ? 1 : 0,
                        victim->brain->talkGate(7) ? 1 : 0, victim->team_id, victim->brain->aiClock(),
                        victim->brain->last_message_time, victim->brain->leaderState(), victim->brain->muted ? 1 : 0);
                fprintf(log, "frame %d: hitcall %s by %s (target type %d) last message %02X\n", this->autotest_frame,
                        victim->actor_name.c_str(), shooter != nullptr ? shooter->actor_name.c_str() : "none",
                        shooter != nullptr && shooter->object->entity != nullptr ? shooter->object->entity->target_type : -1,
                        victim->brain->last_message & 0xFF);
            }
        } else if (cmd == "tail") {
            this->debug_tail = nullptr;
            for (auto actor : this->current_mission->actors) {
                if (actor->actor_name == arg && actor->plane != nullptr) {
                    this->debug_tail = actor;
                    break;
                }
            }
            if (log != nullptr) {
                fprintf(log, "frame %d: tail %s\n", this->autotest_frame,
                        this->debug_tail != nullptr ? this->debug_tail->actor_name.c_str() : "none");
            }
        } else if (cmd == "radilog" && log != nullptr) {
            // radilog: every actor with a radio profile, its object type, RADI options and messages
            for (auto actor : this->current_mission->actors) {
                if (actor->profile == nullptr) {
                    continue;
                }
                int type = actor->object != nullptr && actor->object->entity != nullptr
                               ? (int) actor->object->entity->entity_type : -1;
                fprintf(log, "RADI %s#%d type %d team %d brain %d active %d info %04X spch %04X opts '",
                        actor->actor_name.c_str(), actor->actor_id, type, actor->team_id,
                        actor->brain != nullptr ? 1 : 0, actor->is_active ? 1 : 0, actor->profile->radi.info.id,
                        actor->profile->radi.spch);
                for (char c : actor->profile->radi.opts) {
                    fprintf(log, "%c", c);
                }
                fprintf(log, "'\n");
                for (auto &kv : actor->profile->radi.msgs) {
                    fprintf(log, "    %02X %s\n", (int) kv.first, kv.second.c_str());
                }
            }
        } else if (cmd == "storeat") {
            // storeat NAME HEIGHT OFFSET: move the player's newest live store (not a gun round) HEIGHT above the first
            // live actor named NAME, OFFSET units off it along x, at rest and with no target, so it falls straight
            float height = 100.0f, offset = 0.0f;
            is >> height >> offset;
            SCMissionActors *target = nullptr;
            for (auto actor : this->current_mission->actors) {
                if (actor->actor_name == arg && actor->object != nullptr && actor->object->alive && !actor->is_destroyed) {
                    target = actor;
                    break;
                }
            }
            SCSimulatedObject *store = nullptr;
            for (auto w : this->player_plane->weaps_object) {
                if (w != nullptr && w->alive && w->obj != nullptr && w->obj->entity_type != EntityType::tracer) {
                    store = w;
                }
            }
            if (target != nullptr && store != nullptr) {
                Vector3D t = target->object->position;
                store->x = t.x + offset;
                store->y = t.y + height;
                store->z = t.z;
                store->vx = store->vy = store->vz = 0.0f;
                // and with no target, so a guided store (GBU-15) falls instead of flying on to it
                if (store->target != nullptr) {
                    store->target->weapon_shooted_at_me = nullptr;
                    store->target = nullptr;
                }
                if (log != nullptr) {
                    fprintf(log, "frame %d: storeat %s over %s#%d (%.0f %.0f %.0f), %.0f up, %.0f off\n",
                            this->autotest_frame, store->obj->name.c_str(), arg.c_str(), target->actor_id, t.x, t.y,
                            t.z, height, offset);
                }
            }
        } else if (cmd == "approach") {
            // approach NAME DIST HEIGHT: put the flying player DIST units short of the first live actor named NAME,
            // along the player's current heading (so the target is straight ahead), HEIGHT above the ground there
            float dist = 3000.0f, height = 500.0f;
            is >> dist >> height;
            for (auto actor : this->current_mission->actors) {
                if (actor->actor_name != arg || actor->object == nullptr || !actor->object->alive ||
                    actor->is_destroyed) {
                    continue;
                }
                Vector3D t = actor->object->position;
                Vector3D f = this->player_plane->worldVelocity();
                f.y = 0.0f;
                if (f.Length() < 0.01f) {
                    f = {1.0f, 0.0f, 0.0f};
                }
                f.Normalize();
                float px = t.x - f.x * dist, pz = t.z - f.z * dist;
                this->player_plane->x = px;
                this->player_plane->z = pz;
                this->player_plane->y = this->current_mission->area->getY(px, pz) + height;
                this->player_plane->last_px = this->player_plane->x;
                this->player_plane->last_py = this->player_plane->y;
                this->player_plane->last_pz = this->player_plane->z;
                if (log != nullptr) {
                    fprintf(log, "frame %d: approach %s#%d at (%.0f %.0f %.0f) from %.0f, %.0f up\n",
                            this->autotest_frame, arg.c_str(), actor->actor_id, t.x, t.y, t.z, dist, height);
                }
                break;
            }
        } else if (cmd == "approachjet") {
            // approachjet DIST HEIGHT_OFFSET SIDE: put the player DIST short of the first live jet that is not the
            // player along the player's own heading (HEIGHT_OFFSET above, SIDE to the right), and make it the target
            float dist = 1500.0f, dh = 0.0f, side = 0.0f;
            is >> dist >> dh >> side;
            // (the first word, "x" in older scripts, names the jet to take when it is not "x")
            for (auto actor : this->current_mission->actors) {
                if (actor == this->current_mission->player || actor->plane == nullptr || actor->object == nullptr ||
                    !actor->object->alive || actor->is_destroyed || (arg != "x" && actor->actor_name != arg)) {
                    continue;
                }
                Vector3D f = this->player_plane->forward;
                Vector3D r = {this->player_plane->ptw.v[0][0], this->player_plane->ptw.v[0][1],
                              this->player_plane->ptw.v[0][2]};
                Vector3D t = actor->object->position;
                this->player_plane->x = t.x - f.x * dist + r.x * side;
                this->player_plane->y = t.y - f.y * dist + dh;
                this->player_plane->z = t.z - f.z * dist + r.z * side;
                this->player_plane->last_px = this->player_plane->x;
                this->player_plane->last_py = this->player_plane->y;
                this->player_plane->last_pz = this->player_plane->z;
                this->target = actor;
                this->current_mission->player->target = actor;
                this->cockpit->target = actor->object;
                if (log != nullptr) {
                    fprintf(log, "frame %d: approachjet %s (%s) from %.0f\n", this->autotest_frame,
                            actor->actor_name.c_str(), actor->object->member_name.c_str(), dist);
                }
                break;
            }
        } else if (cmd == "blog" && log != nullptr) {
            // blog NAME: bank (+ right wing down) and nose pitch of every live aircraft named NAME, in degrees
            for (auto actor : this->current_mission->actors) {
                if (actor->actor_name != arg || actor->plane == nullptr || actor->object == nullptr ||
                    !actor->object->alive) {
                    continue;
                }
                SCPlane *p = actor->plane;
                fprintf(log, "frame %d: %s#%d bank %.1f pitch %.1f\n", this->autotest_frame, arg.c_str(),
                        actor->actor_id, -signedRoll(p->roll) / 10.0f,
                        radToDegree(asinf((std::max)(-1.0f, (std::min)(1.0f, p->forward.y)))));
            }
        } else if (cmd == "where" && log != nullptr) {
            // where NAME: positions of every actor named NAME (aircraft: also the previous step's position)
            for (auto actor : this->current_mission->actors) {
                if (actor->actor_name != arg || actor->object == nullptr) {
                    continue;
                }
                Vector3D o = actor->object->position;
                if (actor->plane != nullptr) {
                    fprintf(log, "frame %d: %s#%d plane %.1f %.1f %.1f last %.1f %.1f %.1f object %.1f %.1f %.1f alive %d\n",
                            this->autotest_frame, arg.c_str(), actor->actor_id, actor->plane->x, actor->plane->y,
                            actor->plane->z, actor->plane->last_px, actor->plane->last_py, actor->plane->last_pz, o.x,
                            o.y, o.z, actor->object->alive ? 1 : 0);
                } else {
                    fprintf(log, "frame %d: %s#%d object %.1f %.1f %.1f alive %d\n", this->autotest_frame,
                            arg.c_str(), actor->actor_id, o.x, o.y, o.z, actor->object->alive ? 1 : 0);
                }
            }
        } else if (cmd == "rawslog" && log != nullptr) {
            // rawslog: each live aircraft's distance and nose angle to the player (SMART RAW SCOPE's 60 deg test)
            fprintf(log, "frame %d: smart raw scope %d\n", this->autotest_frame,
                    SCGameOptions::get(SCGameOptions::SMART_RAW_SCOPE) ? 1 : 0);
            for (auto actor : this->current_mission->actors) {
                if (actor == this->current_mission->player || actor->plane == nullptr || actor->object == nullptr ||
                    !actor->object->alive) {
                    continue;
                }
                Vector3D to_player = this->current_mission->player->object->position - actor->object->position;
                fprintf(log, "  %s team %d: %.0f m, nose %.0f deg off the player, on ground %d active %d\n",
                        actor->actor_name.c_str(), actor->team_id, to_player.Length(),
                        actor->plane->forward.AngleBetween(to_player), actor->plane->on_ground ? 1 : 0,
                        actor->is_active ? 1 : 0);
            }
        } else if (cmd == "rawsdebug") {
            // rawsdebug: toggle the RAWS overlay (rings, range of each contact in km)
            this->cockpit->raws_debug = !this->cockpit->raws_debug;
        } else if (cmd == "rawssymb") {
            // rawssymb: with rawsdebug, draw every RAWS symbol with its index instead of the contact list
            this->cockpit->raws_symbol_sheet = !this->cockpit->raws_symbol_sheet;
        } else if (cmd == "rawsdump" && log != nullptr) {
            // rawsdump: the contacts the RAWS drew last frame (needs rawsdebug), with their scope offsets in pixels
            Vector3D pp = this->player_plane->position;
            fprintf(log, "frame %d: player %.0f %.0f %.0f heading %.1f, %zu RAWS contacts\n", this->autotest_frame,
                    pp.x, pp.y, pp.z, 360.0f - this->player_plane->azimuthf / 10.0f,
                    this->cockpit->raws_debug_lines.size());
            for (auto &line : this->cockpit->raws_debug_lines) {
                fprintf(log, "  %s\n", line.c_str());
            }
        } else if (cmd == "gunkill") {
            // gunkill: as if the player had just killed an enemy with the gun (byte_6E4CB + byte_6E4D2)
            this->current_mission->player_gun_kill = true;
        } else if (cmd == "pause") {
            // pause: Alt+P toggle (sub_4FBF1)
            this->keyPause();
        } else if (cmd == "firedat") {
            // firedat: as if an AI had just fired a store other than the gun at the player (byte_6E4C0)
            this->current_mission->fired_at_player = true;
        } else if (cmd == "tgtwing") {
            // tgtwing: make the first friendly AI the player's target
            for (auto actor : this->current_mission->friendlies) {
                if (actor != this->current_mission->player && actor->brain != nullptr) {
                    this->target = actor;
                    break;
                }
            }
        } else if (cmd == "teamkill") {
            // teamkill: as if the player had just destroyed something of his own side (byte_6E4BE)
            this->current_mission->player_team_kill = true;
        } else if (cmd == "ffire") {
            // ffire: as if the player's weapon had just hit every friendly AI (byte_6E4BD, last attacker +289h)
            for (auto actor : this->current_mission->friendlies) {
                if (actor != this->current_mission->player && actor->brain != nullptr) {
                    actor->brain->last_attacker = this->current_mission->player;
                }
            }
            this->current_mission->player_hit_friendly = true;
        } else if (cmd == "trigtest") {
            // trigtest: the original's fixed-point cos / sin / atan (SCTrig) on sample values
            const int degrees[] = {0, 1, 30, 45, 60, 89, 90, 135, -30, -120, 180, 270};
            for (int d : degrees) {
                printf("TRIG %d deg: cos %d sin %d\n", d, SCTrig::cos88(d * 256), SCTrig::sin88(d * 256));
            }
            const float ratios[][2] = {{1, 1}, {1, 2}, {3, 1}, {-1, 1}, {1, -1}, {0.001f, 1}, {300, 0.5f}, {5, 0}, {-5, 0}};
            for (auto &r : ratios) {
                int32_t a = SCTrig::atan2xy88(SCTrig::toFixed(r[0]), SCTrig::toFixed(r[1]));
                printf("TRIG atan(%g / %g) = %.2f deg (float %.2f)\n", r[0], r[1], a / 256.0f,
                       std::atan2(r[0], r[1]) * 180.0f / 3.14159265f);
            }
        } else if (cmd == "bptest") {
            // bptest: the collision broad phase (SCMission::broadPhasePair) on pairs placed around the player.
            // Offsets are engine (x, z); the original's cell y is -z, so (+256 x, +256 z) is its missed (x+1, y-1)
            Vector3D p = this->player_plane->position;
            struct Case {
                float ax, az, bx, bz, ra, rb;
                const char *what;
            };
            Case cases[] = {
                {0, 0, 10, 10, 5, 5, "same cell"},
                {100, 0, 160, 0, 5, 5, "right neighbour (+x)"},
                {0, 100, 0, 160, 5, 5, "neighbour in z"},
                {100, 100, 160, 160, 5, 5, "diagonal +x +z (orig x+1, y-1): missed"},
                {100, -100, 160, -160, 5, 5, "diagonal +x -z (orig x+1, y+1)"},
                {-100, 100, -160, 160, 5, 5, "diagonal -x +z (orig x-1, y-1)"},
                {0, 0, 600, 0, 5, 5, "two cells apart"},
                {5000, 0, 9000, 0, 5, 5, "both clamped into the edge column"},
                {0, 0, 600, 600, 300, 5, "big object and a far one"},
                {0, 0, 10, 10, 300, 300, "two big objects"},
            };
            for (auto &cs : cases) {
                Vector3D a = {p.x + cs.ax, p.y, p.z + cs.az};
                Vector3D b = {p.x + cs.bx, p.y, p.z + cs.bz};
                printf("BPTEST %-45s -> %s\n", cs.what,
                       this->current_mission->broadPhasePair(a, cs.ra, b, cs.rb) ? "paired" : "not paired");
            }
        } else if (cmd == "exte") {
            // exte NAME: the model NAME's EXTE (collision radius and parts, model frame x nose, y up, z right)
            RSEntity *model = this->loadWeapon(arg);
            if (model == nullptr) {
                printf("EXTE %s: not found\n", arg.c_str());
            } else {
                printf("EXTE %s: radius %.2f, %d parts, type %d\n", arg.c_str(), model->exte_radius,
                       (int) model->exte_parts.size(), (int) model->entity_type);
                for (auto &p : model->exte_parts) {
                    printf("EXTE   %c %-8s min (%.2f %.2f %.2f) max (%.2f %.2f %.2f) r %.2f\n", p.type, p.name.c_str(),
                           p.min[0], p.min[1], p.min[2], p.max[0], p.max[1], p.max[2], p.radius);
                }
            }
        } else if (cmd == "say") {
            // say NAME N: actor NAME posts its radio message N (queue test)
            std::string name = arg.substr(0, arg.find(' '));
            int number = arg.find(' ') != std::string::npos ? std::atoi(arg.substr(arg.find(' ') + 1).c_str()) : 0;
            for (auto actor : this->current_mission->actors) {
                if (actor->actor_name == name) {
                    actor->setMessage((uint8_t) number);
                    break;
                }
            }
        } else if (cmd == "msgs" && log != nullptr) {
            // msgs: the numbered radio messages of every actor with a pilot profile
            for (auto actor : this->current_mission->actors) {
                if (actor->profile == nullptr) {
                    continue;
                }
                fprintf(log, "actor %s (%s):\n", actor->actor_name.c_str(), actor->profile->radi.info.callsign.c_str());
                for (auto &m : actor->profile->radi.msgs) {
                    fprintf(log, "  %02X: %s\n", m.first, m.second.c_str());
                }
                fprintf(log, "  opts: ");
                for (char c : actor->profile->radi.opts) {
                    fprintf(log, "%c", c);
                }
                fprintf(log, "\n");
                for (auto &a : actor->profile->radi.asks) {
                    fprintf(log, "  ask %s: %s\n", a.first.c_str(), a.second.c_str());
                }
            }
        } else if (cmd == "ejlog" && log != nullptr) {
            for (auto &e : this->current_mission->ai_ejections) {
                fprintf(log, "frame %d: seat alive %d y %.0f vy %.1f ground %.0f chute %s\n", this->autotest_frame, e.seat->alive ? 1 : 0, e.seat->y, e.seat->vy, this->current_mission->area->getY(e.seat->x, e.seat->z), e.chute == nullptr ? "none" : (e.chute->alive ? "alive" : "dead"));
            }
        } else if (cmd == "aieject") {
            Vector3D p = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
            this->current_mission->spawnEjection(p + this->player_plane->forward * 400.0f + Vector3D{0.0f, 10.0f, 0.0f},
                                                 this->player_plane->worldVelocity(), this->player_plane->upAxis());
        } else if (cmd == "eject") {
            this->keyEject();
        } else if (cmd == "plog" && log != nullptr && this->ejected_object != nullptr) {
            fprintf(log, "frame %d: player ejected object y %.0f vy %.1f v %.1f camera %d\n", this->autotest_frame,
                    this->ejected_object->y, this->ejected_object->vy,
                    Vector3D{this->ejected_object->vx, this->ejected_object->vy, this->ejected_object->vz}.Length(),
                    (int)this->camera_mode);
        } else if (cmd == "flog" && log != nullptr) {
            // flog: the player's flight-model state
            SCPlane *p = this->player_plane;
            fprintf(log, "frame %d: flog pos (%.1f %.1f %.1f) v (%.3f %.3f %.3f) a (%.3f %.3f %.3f) az %.3f el %.3f "
                         "twist %.3f roll_rate %.2f airspeed %d ae %.3f Cl %.3f on_ground %d\n",
                    this->autotest_frame, p->x, p->y, p->z, p->vx, p->vy, p->vz, p->ax, p->ay, p->az, p->azimuthf,
                    p->elevationf, p->twist, p->roll_speed, p->airspeed, p->ae, p->Cl, (int) p->on_ground);
        } else if (cmd == "k") {
            this->keySingleTargetMode();
        } else if (cmd == "kill" && this->target != nullptr && this->target->object != nullptr) {
            // the current target is lost at once (victim view test)
            this->target->object->alive = false;
        } else if (cmd == "vlog" && log != nullptr) {
            SCMissionActors *a = this->current_object_to_view < this->current_mission->actors.size()
                                     ? this->current_mission->actors[this->current_object_to_view]
                                     : nullptr;
            Vector3D cp = this->camera->getPosition();
            fprintf(log, "frame %d: camera %d view object %s at %.0f %.0f %.0f, camera at %.0f %.0f %.0f\n",
                    this->autotest_frame, (int) this->camera_mode, a ? a->actor_name.c_str() : "-",
                    a ? a->object->position.x : 0.0f, a ? a->object->position.y : 0.0f,
                    a ? a->object->position.z : 0.0f, cp.x, cp.y, cp.z);
        } else if (cmd == "endweapon" && this->weapon_cam_object != nullptr) {
            this->weapon_cam_object->alive = false;
        } else if (cmd == "gforce") {
            // gforce G: G load used by the G effects instead of the flight model's (0 = off)
            this->g_load_override = (float) std::atof(arg.c_str());
        } else if (cmd == "glog" && log != nullptr) {
            float sun_angle = -1.0f;
            if (this->current_mission->world != nullptr && this->current_mission->world->has_sun) {
                const int32_t *s = this->current_mission->world->sun_position;
                sun_angle = this->camera->getForward().AngleBetween(Vector3D{(float) s[0], (float) s[2], (float) -s[1]});
            }
            fprintf(log, "frame %d: G %.1f tolerance %.1f blackout %d redout %d sun %s at %.0f deg glare %.2f\n",
                    this->autotest_frame,
                    this->g_load_override != 0.0f ? this->g_load_override : this->player_plane->g_load,
                    this->g_tolerance, this->g_blackout ? 1 : 0, this->g_redout ? 1 : 0,
                    this->current_mission->world != nullptr ? this->current_mission->world->sky_name.c_str() : "-",
                    sun_angle, this->sun_glare);
        } else if (cmd == "agrd") {
            this->cockpit->radar_mode = RadarMode::AGRD;
        } else if (cmd == "gnd") {
            this->keyRadarModeToggle();
        } else if (cmd == "weapon") {
            this->cockpit->show_weapons = true;
            this->selectNextWeapon();
        } else if (cmd == "fire") {
            this->keyFirePrimary();
        } else if (cmd == "ai" || cmd == "takeoff") {
            // hand the jet to the AI pilot with a wingman's profile; "takeoff" also orders the take-off from the
            // first nav point's spot
            RSProf *profile = nullptr;
            for (auto actor : this->current_mission->friendlies) {
                if (actor != this->current_mission->player && actor->profile != nullptr) {
                    profile = actor->profile;
                    break;
                }
            }
            if (profile != nullptr && this->current_mission->player->brain == nullptr) {
                this->enablePlayerAI(profile);
            }
            if (cmd == "takeoff" && !this->current_mission->waypoints.empty()) {
                auto &spots = this->current_mission->mission->mission_data.spots;
                for (size_t i = 0; i < spots.size(); i++) {
                    if (spots[i] == this->current_mission->waypoints[0]->spot) {
                        this->giveDebugOrder(OP_SET_OBJ_TAKE_OFF, (uint8_t) i, 0xFF);
                    }
                }
            }
        } else if (cmd == "endflight") {
            // the end-of-flight dialog's choice: 6 RESTART, 4 ABORT, 1 CONTINUE
            this->endFlightFromDialog(std::atoi(arg.c_str()));
        } else if (cmd == "nav") {
            this->nav_point_id = (uint8_t) std::atoi(arg.c_str());
        } else if (cmd == "gear") {
            this->keyLandingGear();
        } else if (cmd == "noai") {
            this->disablePlayerAI();
        } else if (cmd == "cockpit") {
            this->keyViewCockpit();
        } else if (cmd == "front") {
            this->keyLookForward();
            this->zoom_cockpit = false;
        } else if (cmd == "f1") {
            this->keyLookForward();
        } else if (cmd == "f2") {
            this->keyViewBehind();
        } else if (cmd == "f3") {
            this->keyLookLeft();
        } else if (cmd == "f4") {
            this->keyLookRight();
        } else if (cmd == "map") {
            this->keyShowNavMap();
        } else if (cmd == "f5") {
            this->keyLookBehind();
        } else if (cmd == "f7") {
            this->keyViewTarget();
        } else if (cmd == "f8") {
            this->keyViewWeapons();
        } else if (cmd == "y") {
            this->keyEyesOnTarget();
        } else if (cmd == "flaps") {
            this->keyToggleFlaps();
        } else if (cmd == "brakes") {
            int before = this->player_plane->GetSpoilers();
            this->keyToggleBrakes();
            printf("BRAKES key: spoilers %d -> %d\n", before, this->player_plane->GetSpoilers());
        } else if (cmd == "ccrplog" && log != nullptr) {
            Vector3D p{this->player_plane->x, this->player_plane->y, this->player_plane->z};
            fprintf(log, "ccrp: mode %d visible %d desig %d miss %.1f point (%.0f %.0f %.0f) jet (%.0f %.0f %.0f) agl %.0f\n",
                    (int) this->cockpit->weapon_mode, this->cockpit->ccrp_visible ? 1 : 0,
                    this->cockpit->ccrp_designated ? 1 : 0, this->cockpit->ccrp_miss, this->cockpit->ccrp_point.x,
                    this->cockpit->ccrp_point.y, this->cockpit->ccrp_point.z, p.x, p.y, p.z,
                    p.y - this->current_mission->area->getY(p.x, p.z));
            Vector3D v = this->player_plane->worldVelocity();
            Vector3D imp = this->ccrpPredict(nullptr, 2, this->current_mission->area->getY(p.x, p.z));
            fprintf(log, "      vel (%.1f %.1f %.1f) |%.1f| tps %d impact ahead %.0f\n", v.x, v.y, v.z, v.Length(),
                    (int) this->player_plane->tps, sqrtf((imp.x - p.x) * (imp.x - p.x) + (imp.z - p.z) * (imp.z - p.z)));
        } else if (cmd == "droptest" && log != nullptr) {
            // droptest V H: an Mk82 (or the first bomb carried) released level at V m/s from H m over flat ground,
            // stepped at 30 ticks/s with the bomb's own motion; logs the range and time of fall
            float v0 = (float) std::atof(arg.c_str());
            float h0 = 0.0f;
            is >> h0;
            RSEntity *bomb = nullptr;
            for (auto w : this->player_plane->weaps_load) {
                if (w != nullptr && w->objct != nullptr && w->objct->wdat != nullptr && w->objct->wdat->launch_class == 9) {
                    bomb = w->objct;
                    break;
                }
            }
            if (bomb != nullptr) {
                GunSimulatedObject g;
                g.obj = bomb;
                g.weight = bomb->weight_in_kg;
                g.x = 0.0f;
                g.y = h0;
                g.z = 0.0f;
                g.vx = v0;
                g.vy = 0.0f;
                g.vz = 0.0f;
                int ticks = 0;
                Vector3D p{0, 0, 0};
                Vector3D vel{0, 0, 0};
                while (g.y > 0.0f && ticks < 100000) {
                    std::tie(p, vel) = g.ComputeTrajectory(30);
                    g.x = p.x; g.y = p.y; g.z = p.z;
                    g.vx = vel.x; g.vy = vel.y; g.vz = vel.z;
                    ticks++;
                }
                fprintf(log, "droptest %s v %.0f h %.0f: range %.0f time %.2f s (ATMO %.4f mass %d)\n",
                        bomb->wdat->weapon_id == ID_MK82 ? "MK82" : "bomb", v0, h0, g.x, ticks / 30.0f,
                        bomb->drag_coefficient, bomb->weight_in_kg);
            }
        } else if (cmd == "loadstore") {
            // loadstore NAME N: replace the player's stores (gun kept) by N of the store NAME (e.g. DURANDAL), as the
            // PLYR loadout path in SCStrike::setMission does
            int count = 0;
            is >> count;
            auto &weaps = this->player_plane->object->entity->weaps;
            RSEntity::WEAPS *gun = nullptr;
            for (auto *w : weaps) {
                if (w != nullptr && w->name == "20MM") {
                    gun = w;
                }
            }
            weaps.clear();
            if (gun != nullptr) {
                weaps.push_back(gun);
            }
            RSEntity::WEAPS *store = new RSEntity::WEAPS();
            store->name = arg;
            store->nb_weap = count;
            store->objct = this->loadWeapon(arg);
            weaps.push_back(store);
            for (auto &slot : this->player_plane->weaps_load) {
                slot = nullptr;
            }
            this->player_plane->InitLoadout();
            if (log != nullptr) {
                fprintf(log, "loadstore %s x%d: wdat %d\n", arg.c_str(), count,
                        store->objct != nullptr && store->objct->wdat != nullptr ? 1 : 0);
            }
        } else if (cmd == "durtest" && log != nullptr) {
            // durtest V H: load DURANDAL.IFF, log what the loader read, then release one level at V m/s, H above
            // the ground under the player, and log its scripted DURD flight every 0.5 s until it hits the ground
            float v0 = (float) std::atof(arg.c_str());
            float h0 = 0.0f;
            is >> h0;
            AssetManager &am = AssetManager::getInstance();
            std::string dname = am.object_root_path + "DURANDAL.IFF";
            TreEntry *entry = am.GetEntryByName(dname);
            if (entry == nullptr) {
                fprintf(log, "durtest: %s not found\n", dname.c_str());
            } else {
                RSEntity *dur = new RSEntity();
                dur->InitFromRAM(entry->data, entry->size, dname);
                fprintf(log, "durtest load: wdat %d id %d class %d radius %d type %d arming %d dapr %d (verts %d) mass %d\n",
                        dur->wdat != nullptr ? 1 : 0, dur->wdat != nullptr ? dur->wdat->weapon_id : -1,
                        dur->wdat != nullptr ? dur->wdat->launch_class : -1,
                        dur->wdat != nullptr ? (int) dur->wdat->radius : -1, (int) dur->entity_type,
                        (int) dur->bomb_arming_delay, dur->dapr_appearance != nullptr ? 1 : 0,
                        dur->dapr_appearance != nullptr ? (int) dur->dapr_appearance->vertices.size() : 0,
                        dur->weight_in_kg);
                Vector3D pp = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
                float gy = this->current_mission->area->getY(pp.x, pp.z);
                GunSimulatedObject g;
                g.obj = dur;
                g.mission = this->current_mission;
                g.weight = dur->weight_in_kg;
                g.x = pp.x;
                g.y = gy + h0;
                g.z = pp.z;
                g.vx = v0;
                g.vy = 0.0f;
                g.vz = 0.0f;
                fprintf(log, "durtest v %.0f h %.0f over ground %.0f\n", v0, h0, gy);
                int ticks = 0;
                Vector3D p{0, 0, 0};
                Vector3D vel{0, 0, 0};
                while (ticks < 30 * 120) {
                    std::tie(p, vel) = g.ComputeTrajectory(30);
                    g.x = p.x; g.y = p.y; g.z = p.z;
                    g.vx = vel.x; g.vy = vel.y; g.vz = vel.z;
                    ticks++;
                    float ground = this->current_mission->area->getY(g.x, g.z);
                    bool hit = g.y < ground;
                    if (ticks % 15 == 0 || hit) {
                        fprintf(log, "  t %.2f dx %.0f dz %.0f agl %.1f v (%.1f %.1f %.1f) phase2 %d\n", ticks / 30.0f,
                                g.x - pp.x, g.z - pp.z, g.y - ground, g.vx, g.vy, g.vz, g.durd_phase2 ? 1 : 0);
                    }
                    if (hit) {
                        break;
                    }
                }
            }
        } else if (cmd == "decoylog" && log != nullptr) {
            // decoylog: chaff and flares of every aircraft in the mission (WEAP/DCOY)
            for (auto *a : this->current_mission->actors) {
                if (a != nullptr && a->plane != nullptr && a->object != nullptr && a->object->entity != nullptr) {
                    fprintf(log, "decoys %s#%d (%s, load %s): chaff %d flares %d\n", a->actor_name.c_str(), a->actor_id,
                            a->object->member_name.c_str(), a->object->weapon_load.c_str(), a->plane->chaffs,
                            a->plane->flares);
                }
            }
        } else if (cmd == "catlog" && log != nullptr) {
            for (auto w : this->player_plane->weaps_load) {
                if (w != nullptr && w->objct != nullptr && w->objct->wdat != nullptr) {
                    fprintf(log, "store %s id %d category %d domain %d aspec %d class %d eff %d\n", w->name.c_str(),
                            w->objct->wdat->weapon_id, w->objct->wdat->weapon_category, w->objct->wdat->target_domain,
                            w->objct->wdat->weapon_aspec, w->objct->wdat->launch_class, (int) w->objct->wdat->effective_range);
                }
            }
        } else if (cmd == "samtest" || cmd == "samrun" || cmd == "placeat") {
          if (cmd == "placeat") {
            // placeat X Y Z: move the player there (engine axes), course and speed kept (AAA runs, GAPS item 2;
            // in this branch because the command chain is at MSVC's nesting limit)
            float px = (float) std::atof(arg.c_str()), py = 0.0f, pz = 0.0f;
            is >> py >> pz;
            this->player_plane->x = px;
            this->player_plane->y = py;
            this->player_plane->z = pz;
            this->player_plane->last_px = px;
            this->player_plane->last_py = py;
            this->player_plane->last_pz = pz;
            if (log != nullptr) {
                fprintf(log, "frame %d: placeat %.0f %.0f %.0f\n", this->autotest_frame, px, py, pz);
            }
          } else {
            // samtest DIST HEIGHT: put the player DIST units (horizontally, along +x) from the first live enemy SAM
            // launcher (a SWPN whose weapon is a missile), HEIGHT above it (blast hit-zone test)
            // samrun DIST HEIGHT: the same, but DIST behind the launcher along the player's course, so that the
            // player flies straight over it (SAM lethality runs, GAPS item 2)
            float height = 1000.0f;
            is >> height;
            float dist = arg.empty() ? 3000.0f : (float) std::atof(arg.c_str());
            for (auto actor : this->current_mission->actors) {
                RSEntity *e = actor->object != nullptr ? actor->object->entity : nullptr;
                if (e == nullptr || e->swpn_data == nullptr || e->swpn_data->weapon_entity == nullptr ||
                    e->swpn_data->weapon_entity->entity_type != EntityType::missiles || !actor->object->alive ||
                    actor->is_destroyed || actor->team_id == this->current_mission->player->team_id ||
                    actor->object->position.y == 0.0f) {
                    // (a launcher on a ship still at its placeholder position, 0 high, is skipped)
                    continue;
                }
                if (dist >= 0.0f && !actor->is_active) {
                    // the mission's own activation: area offset added, set on the ground
                    actor->activateTarget(actor->actor_id);
                }
                Vector3D p = actor->object->position;
                if (dist < 0.0f) {
                    // samtest -1: log the launcher's state instead of moving the player
                    if (log != nullptr) {
                        Vector3D to = this->current_mission->player->object->position - p;
                        fprintf(log, "frame %d: sam %s#%d active %d ammo %d distance %.0f height %.0f detection %d "
                                "player (%.0f %.0f %.0f) v (%.1f %.1f %.1f) sam (%.0f %.0f %.0f)\n",
                                this->autotest_frame, actor->actor_name.c_str(), actor->actor_id,
                                actor->is_active ? 1 : 0, e->swpn_data->weapons_round, to.Length(), to.y,
                                e->swpn_data->detection_range, this->player_plane->x, this->player_plane->y,
                                this->player_plane->z, this->player_plane->vx, this->player_plane->vy,
                                this->player_plane->vz, p.x, p.y, p.z);
                    }
                    break;
                }
                float dx = dist, dz = 0.0f;
                if (cmd == "samrun") {
                    // course from the last step's move (vx / vz are not in world axes)
                    float vx = this->player_plane->x - this->player_plane->last_px;
                    float vz = this->player_plane->z - this->player_plane->last_pz;
                    float h = sqrtf(vx * vx + vz * vz);
                    if (h > 0.001f) {
                        dx = -vx / h * dist;
                        dz = -vz / h * dist;
                    }
                }
                this->player_plane->x = p.x + dx;
                this->player_plane->y = p.y + height;
                this->player_plane->z = p.z + dz;
                this->player_plane->last_px = this->player_plane->x;
                this->player_plane->last_py = this->player_plane->y;
                this->player_plane->last_pz = this->player_plane->z;
                if (log != nullptr) {
                    fprintf(log, "frame %d: samtest near %s#%d (%s) at %.0f, %.0f up\n", this->autotest_frame,
                            actor->actor_name.c_str(), actor->actor_id, e->swpn_data->weapon_entity->name.c_str(), dist,
                            height);
                }
                break;
            }
          }
        } else if (cmd == "hitme") {
            // hitme: the damage routine's player-hit flag, as a hit would set it
            this->current_mission->player_hit = true;
        } else if (cmd == "viewlog" && log != nullptr) {
            fprintf(log, "view %d auto_switching %d\n", (int) this->camera_mode,
                    SCGameOptions::get(SCGameOptions::AUTO_SWITCHING) ? 1 : 0);
        } else if (cmd == "bomblog" && log != nullptr) {
            // bomblog: every store the player dropped (launch class 9, or any bomb object), its position, velocity
            // per frame, height above ground and distance to the CCRP point
            for (auto w : this->player_plane->weaps_object) {
                if (w == nullptr || w->obj == nullptr || w->obj->wdat == nullptr ||
                    (w->obj->wdat->launch_class != 9 && w->obj->entity_type != EntityType::bomb)) {
                    continue;
                }
                float gy = this->current_mission->area->getY(w->x, w->z);
                float dx = w->x - this->cockpit->ccrp_point.x;
                float dz = w->z - this->cockpit->ccrp_point.z;
                fprintf(log, "frame %d: bomb %s alive %d pos (%.0f %.0f %.0f) v (%.1f %.1f %.1f) agl %.0f to_point %.0f "
                             "target %s\n",
                        this->autotest_frame, w->obj->name.c_str(), w->alive ? 1 : 0, w->x, w->y, w->z, w->vx, w->vy,
                        w->vz, w->y - gy, sqrtf(dx * dx + dz * dz),
                        w->target != nullptr ? w->target->actor_name.c_str() : "-");
            }
        } else if (cmd == "dive") {
            // dive N: put the jet N units above the ground under it, level
            float n = (float) std::atof(arg.c_str());
            this->player_plane->y = this->current_mission->area->getY(this->player_plane->x, this->player_plane->z) + n;
            this->player_plane->last_py = this->player_plane->y;
        } else if (cmd == "f9" || cmd == "f10") {
            if (cmd == "f9") {
                this->keyVictimViewToggle();
            } else {
                this->keyWeaponCameraToggle();
            }
            if (log != nullptr) {
                fprintf(log, "%s: victim_view %d weapon_camera %d msg \"%s\"\n", cmd.c_str(),
                        SCGameOptions::get(SCGameOptions::VICTIM_VIEW) ? 1 : 0,
                        SCGameOptions::get(SCGameOptions::WEAPON_CAMERA) ? 1 : 0,
                        this->current_mission->cockpit_text.c_str());
            }
        } else if (cmd == "s") {
            this->keyAirspeedMode();
        } else if (cmd == "options") {
            this->openFlightOptions();
        } else if (cmd == "optscreen" && this->flight_options != nullptr) {
            // optscreen N: show options sub-screen N (SCFlightOptions::Screen order)
            this->flight_options->showScreen((SCFlightOptions::Screen) std::atoi(arg.c_str()));
        } else if (cmd == "inpath") {
            // inpath NAME [DIST]: put aircraft NAME on the path of the player's newest live missile, DIST m ahead of
            // it (missile launcher-clearance / en-route collision test)
            float ahead = 60.0f;
            is >> ahead;
            SCSimulatedObject *m = nullptr;
            for (auto w : this->player_plane->weaps_object) {
                if (w != nullptr && w->alive) {
                    m = w;
                }
            }
            for (auto actor : this->current_mission->actors) {
                if (m != nullptr && actor->actor_name == arg && actor->plane != nullptr && actor->object->alive) {
                    Vector3D v = {m->vx, m->vy, m->vz};
                    v.Normalize();
                    Vector3D p = Vector3D{m->x, m->y, m->z} + v * ahead;
                    actor->plane->x = p.x;
                    actor->plane->y = p.y;
                    actor->plane->z = p.z;
                    actor->object->position = p;
                    if (log != nullptr) {
                        fprintf(log, "frame %d: %s put %.0f m ahead of the missile\n", this->autotest_frame,
                                arg.c_str(), ahead);
                    }
                    break;
                }
            }
        } else if (cmd == "ramai") {
            // ramai A B: put aircraft B on aircraft A (AI midair collision test)
            std::string other;
            is >> other;
            SCMissionActors *a = nullptr;
            SCMissionActors *b = nullptr;
            for (auto actor : this->current_mission->actors) {
                if (actor->plane != nullptr && actor->object->alive) {
                    if (actor->actor_name == arg && a == nullptr) {
                        a = actor;
                    } else if (actor->actor_name == other && b == nullptr) {
                        b = actor;
                    }
                }
            }
            if (a != nullptr && b != nullptr) {
                b->plane->x = a->plane->x;
                b->plane->y = a->plane->y;
                b->plane->z = a->plane->z;
                b->object->position = a->object->position;
                if (log != nullptr) {
                    fprintf(log, "frame %d: ramai %s on %s ground %d/%d\n", this->autotest_frame, other.c_str(),
                            arg.c_str(), a->plane->on_ground ? 1 : 0, b->plane->on_ground ? 1 : 0);
                }
            }
        } else if (cmd == "ramobj") {
            // ramobj A [NAME]: put aircraft A halfway up the box of ground object NAME (or of the first ground
            // object with a box), AI aircraft against a building test
            std::string other;
            is >> other;
            SCMissionActors *a = nullptr;
            SCMissionActors *b = nullptr;
            for (auto actor : this->current_mission->actors) {
                if (actor->object == nullptr || !actor->object->alive || actor->object->entity == nullptr) {
                    continue;
                }
                if (actor->plane != nullptr && actor->actor_name == arg && a == nullptr) {
                    a = actor;
                } else if (actor->plane == nullptr && actor->is_active && b == nullptr &&
                           actor->object->entity->GetBoudingBpx() != nullptr &&
                           actor->object->entity->entity_type != EntityType::rnwy &&
                           (other.empty() || actor->actor_name == other)) {
                    b = actor;
                }
            }
            if (other == "list" && log != nullptr) {
                for (auto actor : this->current_mission->actors) {
                    if (actor->plane == nullptr && actor->object != nullptr && actor->object->entity != nullptr &&
                        actor->object->entity->GetBoudingBpx() != nullptr) {
                        BoudingBox *bb = actor->object->entity->GetBoudingBpx();
                        fprintf(log, "frame %d: object %s#%d type %d active %d box %.0f..%.0f %.0f..%.0f %.0f..%.0f\n",
                                this->autotest_frame, actor->actor_name.c_str(), actor->actor_id,
                                (int) actor->object->entity->entity_type, actor->is_active ? 1 : 0, bb->min.x,
                                bb->max.x, bb->min.y, bb->max.y, bb->min.z, bb->max.z);
                    }
                }
                b = nullptr;
            }
            if (a != nullptr && b != nullptr) {
                Vector3D c = b->object->position;
                c.y += b->object->entity->GetBoudingBpx()->max.y * 0.35f;
                a->plane->x = c.x;
                a->plane->y = c.y;
                a->plane->z = c.z;
                a->object->position = c;
                if (log != nullptr) {
                    fprintf(log, "frame %d: ramobj %s into %s#%d (type %d) ground %d\n", this->autotest_frame,
                            arg.c_str(), b->actor_name.c_str(), b->actor_id, (int) b->object->entity->entity_type,
                            a->plane->on_ground ? 1 : 0);
                }
            }
        } else if (cmd == "esc") {
            // the Esc key's action (end of flight; skips the player's automatic landing)
            this->keyEndMission();
        } else if (cmd == "altx") {
            // altx: the Alt+X "exit to DOS?" dialog (sub_27F9E)
            this->openFlightOptions(true);
        } else if (cmd == "altxno") {
            // altxno: answer NO (N / Esc) to the Alt+X dialog
            if (this->flight_options != nullptr) {
                this->flight_options->answerExitConfirm(false);
            }
        } else if (cmd == "preset") {
            SCGameOptions::applyPreset(std::atoi(arg.c_str()));
            this->applyGameOptions();
        } else if (cmd == "opt") {
            // opt ID VALUE: set one SCGameOptions entry (enum order) and apply it
            int value = 0;
            is >> value;
            SCGameOptions::set((SCGameOptions::Id) std::atoi(arg.c_str()), value != 0);
            this->applyGameOptions();
        } else if (cmd == "hold") {
            // hold D N [OFFSET]
            int frames = 0;
            float offset = 0.0f;
            is >> frames >> offset;
            this->hold_distance = (float) std::atof(arg.c_str());
            this->hold_frames = frames;
            this->hold_offset = offset;
            this->hold_point_set = false;
            this->hold_actor = nullptr;
            for (auto actor : this->current_mission->actors) {
                if (actor->team_id == 255 && actor->plane != nullptr && actor->object->alive && !actor->plane->on_ground) {
                    this->hold_actor = actor;
                    break;
                }
            }
            if (log != nullptr && this->hold_actor != nullptr) {
                BoudingBox *bb = this->hold_actor->object->entity->GetBoudingBpx();
                SCWeaponLoadoutHardPoint *gun = this->player_plane->weaps_load[this->player_plane->selected_weapon];
                if (gun != nullptr && gun->objct != nullptr && gun->objct->wdat != nullptr) {
                    fprintf(log, "frame %d: gun %s effective range %u\n", this->autotest_frame, gun->objct->name.c_str(),
                            (unsigned) gun->objct->wdat->effective_range);
                }
                fprintf(log, "frame %d: hold %s health %d box %.0f..%.0f %.0f..%.0f %.0f..%.0f\n", this->autotest_frame,
                        this->hold_actor->actor_name.c_str(), (int) this->hold_actor->health,
                        bb ? (float) bb->min.x : 0.0f, bb ? (float) bb->max.x : 0.0f, bb ? (float) bb->min.y : 0.0f,
                        bb ? (float) bb->max.y : 0.0f, bb ? (float) bb->min.z : 0.0f, bb ? (float) bb->max.z : 0.0f);
            }
        } else if (cmd == "ram") {
            // ram [DIST [NAME]]: put the first other airborne aircraft (or the one named) just ahead of the player
            // (midair collision test)
            std::string ram_name;
            is >> ram_name;
            for (auto actor : this->current_mission->actors) {
                if (actor != this->current_mission->player && actor->plane != nullptr && actor->object->alive &&
                    !actor->plane->on_ground && (ram_name.empty() || actor->actor_name == ram_name)) {
                    Vector3D p = Vector3D{this->player_plane->x, this->player_plane->y, this->player_plane->z} +
                                 this->player_plane->forward * (arg.empty() ? 3.0f : (float) std::atof(arg.c_str()));
                    actor->plane->x = p.x;
                    actor->plane->y = p.y;
                    actor->plane->z = p.z;
                    actor->object->position = p;
                    if (log != nullptr) {
                        fprintf(log, "frame %d: ram %s\n", this->autotest_frame, actor->actor_name.c_str());
                    }
                    break;
                }
            }
        } else if (cmd == "sweeptest" && log != nullptr) {
            // sweeptest: the collision closest-approach test on the player's box with synthetic passes, relative
            // move per step 40 m (a head-on pass at 600 m/s closure and 15 steps/s)
            BoudingBox *bb = this->current_mission->player->object->entity->GetBoudingBpx();
            Vector3D o = {0.0f, 0.0f, 0.0f};
            struct Case {
                const char *name;
                Vector3D a0, a1;
            } cases[] = {
                {"head-on through the centre", {0, 0, 20}, {0, 0, -20}},
                {"head-on 1 m off", {1, 0, 20}, {1, 0, -20}},
                {"head-on 30 m off", {30, 0, 20}, {30, 0, -20}},
                {"still closing, 30 m ahead", {0, 0, 70}, {0, 0, 30}},
                {"jump of 500 m through it", {0, 0, 250}, {0, 0, -250}},
            };
            fprintf(log, "frame %d: player box x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f\n", this->autotest_frame,
                    bb->min.x, bb->max.x, bb->min.y, bb->max.y, bb->min.z, bb->max.z);
            for (auto &c : cases) {
                fprintf(log, "frame %d: sweep %s: end-only %d swept %d\n", this->autotest_frame, c.name,
                        SCMission::sweptInsideBox(c.a1, c.a1, o, o, bb, 0.7f) ? 1 : 0,
                        SCMission::sweptInsideBox(c.a0, c.a1, o, o, bb, 0.7f) ? 1 : 0);
            }
        } else if (cmd == "perf" && log != nullptr) {
            // perf: wall time per frame since the last perf, and the counts of live objects (slowdown hunt)
            static uint64_t last_ticks = 0;
            static int last_frame = 0;
            uint64_t now = SDL_GetTicks64();
            float ms = (last_ticks != 0 && this->autotest_frame > last_frame)
                           ? (float) (now - last_ticks) / (float) (this->autotest_frame - last_frame)
                           : 0.0f;
            size_t weaps = 0, plane_smoke = 0, weap_smoke = 0;
            for (auto actor : this->current_mission->actors) {
                if (actor->plane == nullptr) {
                    continue;
                }
                weaps += actor->plane->weaps_object.size();
                if (actor->plane->smoke_set != nullptr) {
                    plane_smoke += actor->plane->smoke_set->getParticles().size();
                }
                for (auto w : actor->plane->weaps_object) {
                    weap_smoke += w->smokeParticleCount();
                }
            }
            size_t debris_smoke = 0;
            for (auto d : this->current_mission->debris) {
                debris_smoke += d->smokeParticleCount();
            }
            fprintf(log, "frame %d: perf %.2f ms/frame weaps %zu debris %zu (smoke %zu) explosions %zu plane_smoke %zu weap_smoke %zu actors %zu\n",
                    this->autotest_frame, ms, weaps, this->current_mission->debris.size(), debris_smoke,
                    this->current_mission->explosions.size(), plane_smoke, weap_smoke,
                    this->current_mission->actors.size());
            fflush(log);
            last_ticks = now;
            last_frame = this->autotest_frame;
        } else if (cmd == "actors" && log != nullptr) {
            // actors: every aircraft's position, heading, speed and throttle
            for (auto actor : this->current_mission->actors) {
                if (actor->plane == nullptr) {
                    continue;
                }
                SCPlane *p = actor->plane;
                fprintf(log,
                        "frame %d: %s#%d team %d pos %.1f %.1f %.1f heading %.1f speed %d throttle %d gear %d part_speed "
                        "%d on_ground %d%s\n",
                        this->autotest_frame, actor->actor_name.c_str(), actor->actor_id, actor->team_id, p->x, p->y,
                        p->z, 360.0f - p->azimuthf / 10.0f, p->airspeed, p->GetThrottle(), p->GetWheel(),
                        actor->object != nullptr ? (int) actor->object->speed : -1, p->on_ground ? 1 : 0,
                        p == this->player_plane ? " PLAYER" : "");
            }
        } else if (cmd == "objects" && log != nullptr) {
            // objects: every actor with a world object (aircraft and ground), its position and whether it is alive
            for (auto actor : this->current_mission->actors) {
                if (actor->object == nullptr) {
                    continue;
                }
                Vector3D o = actor->object->position;
                fprintf(log, "frame %d: object %s#%d team %d entity %s pos %.1f %.1f %.1f az %d alive %d%s\n",
                        this->autotest_frame, actor->actor_name.c_str(), actor->actor_id, actor->team_id,
                        actor->object->entity != nullptr ? actor->object->entity->name.c_str() : "-", o.x, o.y, o.z,
                        (int) actor->object->azymuth,
                        actor->object->alive ? 1 : 0, actor->plane != nullptr ? " plane" : "");
            }
        } else if (cmd == "areas" && log != nullptr) {
            // areas: the mission's AREA records and every PART's file position, area and placement flag
            auto &md = this->current_mission->mission->mission_data;
            for (size_t i = 0; i < md.areas.size(); i++) {
                AREA *a = md.areas[i];
                fprintf(log, "area %zu type %c '%s' pos %.1f %.1f %.1f radius %.1f\n", i, a->AreaType, a->AreaName,
                        a->position.x, a->position.y, a->position.z, a->radius);
            }
            for (auto part : md.parts) {
                fprintf(log, "part %d %s area %d placement %d file %.1f %.1f %.1f now %.1f %.1f %.1f azimuth %d\n",
                        part->id, part->member_name.c_str(), part->area_id, part->placement,
                        part->relative_position.x, part->relative_position.y, part->relative_position.z,
                        part->position.x, part->position.y, part->position.z, part->azymuth);
            }
        } else if (cmd == "atrb" && log != nullptr) {
            // atrb: every actor's pilot attributes, in file order (TH CN VB LY FL AG AA SM AR), as used and as in the file
            for (auto actor : this->current_mission->actors) {
                if (actor->profile == nullptr) {
                    continue;
                }
                const AI_ATTR &a = actor->profile->ai.atrb, &f = actor->profile->ai.atrb_file;
                fprintf(log, "frame %d: %s#%d atrb %d %d %d %d %d %d %d %d %d ej %d file %d %d %d %d %d %d %d %d %d level %d\n",
                        this->autotest_frame, actor->actor_name.c_str(), actor->actor_id, a.TH, a.CN, a.VB, a.LY, a.FL,
                        a.AG, a.AA, a.SM, a.AR, a.EJ, f.TH, f.CN, f.VB, f.LY, f.FL, f.AG, f.AA, f.SM, f.AR,
                        actor->brain != nullptr ? actor->brain->pilotLevel() : -1);
                fprintf(log, "frame %d: %s#%d goals", this->autotest_frame, actor->actor_name.c_str(), actor->actor_id);
                for (uint8_t goal : actor->profile->ai.goal) {
                    fprintf(log, " %d", (int) goal);
                }
                fprintf(log, "\n");
            }
        } else if (cmd == "alive" && log != nullptr) {
            fprintf(log, "frame %d: player alive %d crashed %d blown_up %d\n", this->autotest_frame,
                    this->current_mission->player->object->alive ? 1 : 0, this->player_plane->crached ? 1 : 0,
                    this->player_plane->blown_up ? 1 : 0);
        } else if (cmd == "olog" && log != nullptr) {
            int enemy_aa = -1;
            for (auto actor : this->current_mission->actors) {
                if (actor->plane != nullptr && actor->profile != nullptr && actor->team_id == 255) {
                    enemy_aa = actor->profile->ai.atrb.AA;
                    break;
                }
            }
            fprintf(log, "frame %d: realism %d difficulty %d unlimited_ammo %d stalls %d enemy AA %d\n",
                    this->autotest_frame, SCGameOptions::realism(), SCGameOptions::difficulty(),
                    this->player_plane->infinite_ammo ? 1 : 0, SCGameOptions::get(SCGameOptions::STALLS) ? 1 : 0,
                    enemy_aa);
        } else if (cmd == "drive") {
            // drive DX DZ: the first ground vehicle is activated and driven (FLY_TO_WP) to its position + (DX, DZ)
            float dz = 0.0f;
            is >> dz;
            float dx = (float) std::atof(arg.c_str());
            for (auto actor : this->current_mission->actors) {
                if (actor->isGroundVehicle() && actor->object->alive) {
                    actor->is_active = true;
                    actor->ground_point = actor->object->position + Vector3D{dx, 0.0f, dz};
                    actor->ground_driving = true;
                    actor->current_command = prog_op::OP_SET_OBJ_FLY_TO_WP;
                    printf("DRIVE %s#%d from (%.0f, %.0f) heading %d to (%.0f, %.0f)\n", actor->actor_name.c_str(),
                           actor->actor_id, actor->object->position.x, actor->object->position.z,
                           (int) actor->object->azymuth, actor->ground_point.x, actor->ground_point.z);
                    break;
                }
            }
        } else if (cmd == "prog" && log != nullptr) {
            // prog: the mission flags (GET / SET FLAG) and gameflow registers (STAT), then each AI aircraft's current
            // order and its start / update programs (opcode:arg)
            fprintf(log, "frame %d: flags", this->autotest_frame);
            for (int16_t f : this->current_mission->mission->mission_data.flags) {
                fprintf(log, " %d", f);
            }
            fprintf(log, " stat");
            for (auto &r : this->current_mission->gameflow_registers) {
                fprintf(log, " %d=%d", (int) r.first, (int) r.second);
            }
            fprintf(log, "\n");
            for (auto actor : this->current_mission->actors) {
                if (actor->plane == nullptr || actor == this->current_mission->player) {
                    continue;
                }
                fprintf(log, "frame %d: %s#%d command %d arg %d arg2 %d active %d start", this->autotest_frame,
                        actor->actor_name.c_str(), actor->actor_id, (int) actor->current_command,
                        (int) actor->current_command_arg, (int) actor->current_command_arg2, actor->is_active ? 1 : 0);
                for (auto &op : actor->on_mission_start) {
                    fprintf(log, " %d:%d", (int) op.opcode, (int) op.arg);
                }
                fprintf(log, " update");
                for (auto &op : actor->on_update) {
                    fprintf(log, " %d:%d", (int) op.opcode, (int) op.arg);
                }
                fprintf(log, "\n");
            }
        } else if (cmd == "avg" && log != nullptr) {
            // avg: the terrain's per-block AVG heights (PAK entry 6), row by row
            for (int i = 0; i < BLOCKS_PER_MAP; i++) {
                fprintf(log, "%.0f%c", this->current_mission->area->elevation[i],
                        (i + 1) % BLOCK_PER_MAP_SIDE == 0 ? '\n' : ' ');
            }
        } else if (cmd == "ground" && log != nullptr) {
            // ground: each aircraft's altitude, its groundlevel field and the terrain height under it
            // ground X Z: the terrain height at that point (engine axes)
            if (!arg.empty() && (isdigit((unsigned char) arg[0]) || arg[0] == '-')) {
                float gx = (float) std::atof(arg.c_str()), gz = 0.0f;
                is >> gz;
                fprintf(log, "frame %d: terrain at %.0f %.0f: %.1f\n", this->autotest_frame, gx, gz,
                        this->current_mission->area->getY(gx, gz));
            }
            for (auto actor : this->current_mission->actors) {
                if (actor->plane != nullptr && actor->is_active) {
                    int centre = BLOCK_WIDTH * BLOCK_PER_MAP_SIDE_DIV_2;
                    int bx = (int) (actor->plane->x + centre) / BLOCK_WIDTH;
                    int bz = (int) (actor->plane->z + centre) / BLOCK_WIDTH;
                    int block = bz * BLOCK_PER_MAP_SIDE + bx;
                    float avg = block >= 0 && block < BLOCKS_PER_MAP ? this->current_mission->area->elevation[block] : -1.0f;
                    fprintf(log, "frame %d: %s#%d alt %.0f groundlevel %.0f terrain %.0f block %d avg %.0f\n",
                            this->autotest_frame, actor->actor_name.c_str(), actor->actor_id, actor->plane->y,
                            actor->plane->groundlevel, this->current_mission->area->getY(actor->plane->x, actor->plane->z),
                            block, avg);
                }
                // ground NAME: also every object named NAME (ground weapons, buildings) against the terrain under it
                if (!arg.empty() && actor->actor_name == arg && actor->object != nullptr) {
                    Vector3D o = actor->object->position;
                    fprintf(log, "frame %d: %s#%d object %.0f %.1f %.0f terrain %.1f active %d\n", this->autotest_frame,
                            arg.c_str(), actor->actor_id, o.x, o.y, o.z, this->current_mission->area->getY(o.x, o.z),
                            actor->is_active ? 1 : 0);
                }
            }
        } else if (cmd == "forces" && log != nullptr) {
            // forces: the player's drag and thrust terms (SCJetpPlane)
            auto jet = dynamic_cast<SCJetpPlane *>(this->player_plane);
            if (jet != nullptr) {
                float v = jet->velocity.Length();
                fprintf(log, "frame %d: forces alt %.0f v %.1f rho %.3f q %.0f alpha %.2f ae %.2f beta %.2f k %.5f par %.4f "
                             "Cd %.4f drag %.0f thrust %.0f lapse %.3f mass %.0f throttle %d lift %.0f G %.2f\n",
                        this->autotest_frame, jet->y, v, jet->airDensity(jet->y), jet->dynamic_pressure, jet->alpha_deg,
                        jet->alpha_eff_deg, jet->beta_deg, jet->induced_drag_k, jet->parasite_drag, jet->Cd,
                        jet->drag_force, jet->thrust_vector.Length(), jet->altitudeLapseFraction(jet->y), jet->mass_kg,
                        jet->GetThrottle(), jet->lift_vector.Length(),
                        jet->lift_vector.Length() / (jet->mass_kg * 9.81f));
            }
        } else if (cmd == "mass" && log != nullptr) {
            // mass: every aircraft's total mass, empty mass and fuel (flight model SCJetpPlane)
            for (auto actor : this->current_mission->actors) {
                auto jet = actor->plane != nullptr ? dynamic_cast<SCJetpPlane *>(actor->plane) : nullptr;
                if (jet != nullptr) {
                    fprintf(log, "frame %d: %s#%d mass %.0f empty %.0f fuel %.0f stores", this->autotest_frame,
                            actor->actor_name.c_str(), actor->actor_id, jet->mass_kg, jet->empty_mass_kg, jet->fuel_kg);
                    for (auto hardpoint : jet->weaps_load) {
                        if (hardpoint != nullptr && hardpoint->objct != nullptr && hardpoint->nb_weap > 0) {
                            fprintf(log, " %s x%d (%d kg)", hardpoint->objct->name.c_str(), hardpoint->nb_weap,
                                    (int) hardpoint->objct->weight_in_kg);
                        }
                    }
                    fprintf(log, "\n");
                }
            }
        } else if (cmd == "thinks" && log != nullptr) {
            // thinks: each AI aircraft's think count, its last think's time step and the frame's simulation steps
            for (auto actor : this->current_mission->actors) {
                if (actor->brain != nullptr && actor->plane != nullptr && actor != this->current_mission->player) {
                    fprintf(log, "frame %d: steps %d %s#%d thinks %d dt %.3f pos %.0f %.0f %.0f\n", this->autotest_frame,
                            this->current_mission->frame_steps, actor->actor_name.c_str(), actor->actor_id,
                            actor->brain->debug_ticks, actor->brain->tick_dt, actor->plane->x, actor->plane->y,
                            actor->plane->z);
                }
            }
        } else if (cmd == "pull" || cmd == "push") {
            // pull N: Down arrow (stick back) held N frames; push N: Up arrow
            this->stick_frames = std::atoi(arg.c_str());
            this->stick_dir = cmd == "pull" ? 1 : -1;
        } else if (cmd == "roll") {
            // roll N: Left arrow (stick left) held N frames; roll -N: Right arrow
            int n = std::atoi(arg.c_str());
            this->roll_frames = n < 0 ? -n : n;
            this->roll_dir = n < 0 ? 1 : -1;
        } else if (cmd == "trace") {
            // trace N: print a DECISION line each time actor N's decision path changes
            this->decisionSelect(std::atoi(arg.c_str()));
            this->decision_trace_active = true;
        } else if (cmd == "spots" && log != nullptr) {
            // spots: the mission's spots and areas (remake axes: y up, z = -north)
            auto &md = this->current_mission->mission->mission_data;
            for (auto spot : md.spots) {
                fprintf(log, "spot %d area %d pos %.0f %.0f %.0f\n", spot->id, (int) spot->area_id, spot->position.x,
                        spot->position.y, spot->position.z);
            }
            for (auto area : md.areas) {
                fprintf(log, "area %d type %c '%s' pos %.0f %.0f %.0f size %u %u radius %.0f height %.0f e/w/n/s %.0f %.0f %.0f %.0f\n",
                        area->id, area->AreaType, area->AreaName, area->position.x, area->position.y,
                        area->position.z, area->AreaWidth, area->AreaHeight, area->radius, area->height, area->east,
                        area->west, area->north, area->south);
            }
            int scene_index = 0;
            for (auto scene : md.scenes) {
                fprintf(log, "scene %d area %d enabled %d arrival %d heading %d pos %.0f %.0f %.0f cast", scene_index++,
                        (int) scene->area_id, (int) scene->is_enabled, scene->has_arrival_point ? 1 : 0,
                        (int) scene->arrival_heading, scene->arrival_position.x, scene->arrival_position.y,
                        scene->arrival_position.z);
                for (auto id : scene->cast) {
                    fprintf(log, " %u", (unsigned) id);
                }
                fprintf(log, "\n");
            }
        } else if (cmd == "veh" && log != nullptr) {
            // veh: every driving ground vehicle's position, speed and heading, with the steps of this frame
            for (auto actor : this->current_mission->actors) {
                if (actor->isGroundVehicle() && actor->object->alive) {
                    float s = sqrtf(actor->ground_velocity.x * actor->ground_velocity.x +
                                    actor->ground_velocity.z * actor->ground_velocity.z);
                    if (s > 0.0f || actor->ground_driving) {
                        fprintf(log, "frame %d: steps %d %s#%d pos %.1f %.1f speed %.2f heading %d\n",
                                this->autotest_frame, this->current_mission->frame_steps, actor->actor_name.c_str(),
                                actor->actor_id, actor->object->position.x, actor->object->position.z, s,
                                (int) actor->object->azymuth);
                    }
                }
            }
        } else if (cmd == "tc") {
            this->keyTimeCompression();
        } else if (cmd == "tab") {
            // tab N: hold Tab (Time Burst) for N frames
            this->tab_hold_override = std::atoi(arg.c_str());
        } else if (cmd == "burstlog" && log != nullptr) {
            std::string msgs;
            if (this->current_mission->cockpit_text_active) {
                msgs += "[" + this->current_mission->cockpit_text + "]";
            }
            if (this->current_mission->radio_on_show != nullptr) {
                msgs += "[" + this->current_mission->radio_on_show->message + "]";
            }
            for (auto *m : this->current_mission->radio_messages) {
                msgs += "[" + m->message + "]";
            }
            fprintf(log, "frame %d: burst %d steps %d pacing %d window %.2f pause %.2f tc %dx pos %.0f %.0f messages %s\n",
                    this->autotest_frame, this->time_burst ? 1 : 0, this->time_burst ? 6 : this->time_compression,
                    this->compression_frame, this->burst_window, this->burst_pause, this->time_compression, this->player_plane->x,
                    this->player_plane->z, msgs.c_str());
        } else if (cmd == "autopilot") {
            this->keyAutopilot();
        } else if (cmd == "fuelpct") {
            // fuelpct N: set the player's fuel to N% of the capacity
            if (auto *jp = dynamic_cast<SCJetpPlane *>(this->player_plane)) {
                jp->setFuelKg(jp->fuelCapacityKg() * (float) std::atof(arg.c_str()) / 100.0f);
                if (log != nullptr) {
                    fprintf(log, "fuelpct: fuel %.0f of %.0f kg\n", jp->fuelKg(), jp->fuelCapacityKg());
                }
            }
        } else if (cmd == "throttle") {
            this->player_plane->SetThrottle(std::atoi(arg.c_str()));
        } else if (cmd == "shot") {
            pending_shot = arg + ".bmp";
        } else if (cmd == "quit") {
            if (log != nullptr) {
                fclose(log);
            }
            std::exit(0);
        } else if (cmd == "log" && log != nullptr) {
            SCWeaponLoadoutHardPoint *station = this->player_plane->weaps_load[this->player_plane->selected_weapon];
            int rounds = 0;
            for (auto w : this->player_plane->weaps_load) {
                if (w != nullptr) {
                    rounds += w->nb_weap;
                }
            }
            fprintf(log, "frame %d: dt %.4f msg %d %.2f paused %d tc %dx target %s", this->autotest_frame,
                    GameTimer::getInstance().getDeltaTime(), (int)this->current_mission->radio_messages.size(),
                    this->current_mission->radio_show_left, this->pause_simu ? 1 : 0, this->time_compression,
                    this->target != nullptr ? this->target->actor_name.c_str() : "none");
            if (this->target != nullptr) {
                Vector3D tp = this->target->plane != nullptr ? this->target->plane->position : this->target->object->position;
                Vector3D d = tp - Vector3D{this->player_plane->x, this->player_plane->y, this->player_plane->z};
                fprintf(log, " (%s %s team %d, %.0f m, %.0f deg off nose)", this->target->object->member_name.c_str(),
                        this->target->plane != nullptr ? "air" : "ground", this->target->team_id, d.Length(),
                        this->player_plane->forward.AngleBetween(d));
            }
            {
                // radar check: how far each jet's mission part (what the radar reads) is from its flight model
                float worst = 0.0f;
                for (auto a : this->current_mission->actors) {
                    if (a->plane != nullptr && a->is_active && a->plane != this->player_plane) {
                        worst = (std::max)(worst, (a->object->position - a->plane->position).Length());
                    }
                }
                fprintf(log, " part_vs_plane %.0f", worst);
                const std::vector<uint8_t> &mi = this->cockpit->cockpit->MONI.INFO;
                const std::vector<uint8_t> &ai = this->cockpit->cockpit->MONI.MFDS.AARD.INFO;
                auto w16 = [](const std::vector<uint8_t> &v, size_t i) { return i + 1 < v.size() ? (int)(int16_t)(v[i] | (v[i + 1] << 8)) : -1; };
                fprintf(log, " radar_screen %d,%d %dx%d aard_w9 %d", w16(mi, 7), w16(mi, 9), w16(mi, 11), w16(mi, 13), w16(ai, 9));
                {
                    auto &moni = this->cockpit->cockpit->MONI;
                    RLEShape *bg = moni.MFDS.AARD.ARTS.GetShape(4);
                    fprintf(log, " moni %dx%d", moni.SHAP.GetWidth(), moni.SHAP.GetHeight());
                    if (bg != nullptr) {
                        // bg drawn at x = -5 + moni_w/2 - bg_w/2, y = moni_h/2 - bg_h/2 (RenderMFDSRadarImplementation)
                        fprintf(log, " aard_bg %dx%d at %d,%d", bg->GetWidth(), bg->GetHeight(),
                                -5 + moni.SHAP.GetWidth() / 2 - bg->GetWidth() / 2, moni.SHAP.GetHeight() / 2 - bg->GetHeight() / 2);
                    }
                    std::string info_hex;
                    char b[8];
                    for (size_t k = 0; k < moni.INFO.size() && k < 24; k++) {
                        snprintf(b, sizeof(b), "%02X", moni.INFO[k]);
                        info_hex += b;
                    }
                    fprintf(log, " moni_info %s", info_hex.c_str());
                }
            }
            fprintf(log, " gear %d wheel_index %d on_ground %d cam %d", (int)this->player_plane->GetWheel(),
                    this->player_plane->wheel_index, (int)this->player_plane->on_ground, (int)this->camera_mode);
            fprintf(log, ", weapon %s, stores %d, radar %s air %d nm gnd %.0f m %dx, alt %.0f\n",
                    station != nullptr ? station->objct->name.c_str() : "none", rounds,
                    this->cockpit->radar_mode == RadarMode::AGRD ? "GND" : (this->cockpit->radar_mode == RadarMode::ASST ? "SINGLE" : "AIR"), this->cockpit->air_range_nm,
                    this->cockpit->gnd_range, this->cockpit->gnd_zoom, this->player_plane->y);
            std::string nav_obj;
            if (this->nav_point_id < this->current_mission->waypoints.size() &&
                this->current_mission->waypoints[this->nav_point_id]->objective != nullptr) {
                nav_obj = *this->current_mission->waypoints[this->nav_point_id]->objective;
                std::replace(nav_obj.begin(), nav_obj.end(), '\n', ' ');
            }
            fprintf(log, "    pos %.0f %.0f speed %.0f nav %d/%zu \"%s\" on_ground %d camera %d throttle %d\n",
                    this->player_plane->x, this->player_plane->z, this->player_plane->worldVelocity().Length(),
                    this->nav_point_id, this->current_mission->waypoints.size(), nav_obj.c_str(),
                    (int) this->player_plane->on_ground, (int) this->camera_mode, this->player_plane->GetThrottle());
        }
        if (log != nullptr) {
            fclose(log);
        }
    }
}
static std::string actorLabel(SCMissionActors *actor);
// changer d'acteur suivi repart d'une trace vide, pour ne pas melanger deux acteurs
void DebugStrike::decisionSelect(int actor_id) {
    if (actor_id == this->decision_actor_id) {
        return;
    }
    this->decision_actor_id = actor_id;
    this->decision_lines.clear();
    this->decision_last.clear();
    this->decision_time = 0.0f;
}
// acteur suivi par la trace, choisi dans la liste des acteurs de la mission qui ont un cerveau
SCMissionActors *DebugStrike::decisionActor() {
    for (auto actor : this->current_mission->actors) {
        if (actor->actor_id == this->decision_actor_id && actor->brain != nullptr) {
            return actor;
        }
    }
    return nullptr;
}
// le chemin sans les valeurs entre parentheses (distances, caps), qui changent a chaque tick
std::string DebugStrike::decisionKey(const std::string &path) {
    std::string key;
    int depth = 0;
    for (char c : path) {
        if (c == '(') {
            depth++;
        } else if (c == ')') {
            depth--;
        } else if (depth == 0) {
            key += c;
        }
    }
    return key;
}
// une ligne a chaque changement du chemin de decision (le cerveau le reecrit a chaque tick d'IA)
void DebugStrike::decisionTracePoll() {
    if (!this->decision_trace_active || this->pause_simu) {
        return;
    }
    this->decision_time += GameTimer::getInstance().getDeltaTime();
    SCMissionActors *actor = this->decisionActor();
    if (actor == nullptr || actor->plane == nullptr) {
        return;
    }
    // every 0.5 s: the traced actor's last guidance solution (sub_702A h / v / r) and its attitude and sticks
    if (actor->pilot != nullptr && this->decision_time - this->steer_last >= 0.5f) {
        this->steer_last = this->decision_time;
        SCPilot *p = actor->pilot;
        Vector3D v = actor->plane->worldVelocity();
        if (this->steer_last < 0.6f) {
            JDYN *j = actor->object->entity->jdyn;
            printf("STEER jdyn max_g %d max_bank %d turn %.1f roll_accel %.1f pitch_rate %d stick_gain %d FL %d\n",
                   j->max_g, j->max_bank_deg, j->max_turn_rate_dps, j->rate_limit_dps, j->pitch_rate_limit_dps,
                   j->pitch_stick_gain, actor->profile != nullptr ? actor->profile->ai.atrb.FL : -1);
        }
        printf("STEER t=%7.2f %s pos %.0f %.0f %.0f v %.1f h=%.1f v=%.1f r=%.1f t=%.1f s=%.1f bank=%.1f pitch=%.1f stick %.2f %.2f thr %.0f ias %.1f ref %.1f\n",
               this->decision_time, actor->actor_name.c_str(), actor->plane->x, actor->plane->y, actor->plane->z,
               v.Length(), p->guidance_log_h, p->guidance_log_v, p->guidance_log_r, p->guidance_log_t,
               p->guidance_log_s, p->bankAngle(), p->nosePitch(), p->roll_stick, p->pitch_stick, p->throttle,
               actor->plane->indicatedAirspeed(), p->ReferenceSpeed());
    }
    std::string path = actor->brain->decision;
    std::string key = DebugStrike::decisionKey(path);
    if (path.empty() || key == this->decision_last) {
        return;
    }
    this->decision_last = key;
    SCAIBrain *brain = actor->brain;
    float reference_distance = -1.0f;
    if (brain->nav.reference != nullptr) {
        Vector3D reference = brain->nav.reference->plane != nullptr ? brain->nav.reference->plane->position : brain->nav.reference->object->position;
        reference_distance = (reference - actor->plane->position).Length();
    }
    float target_distance = -1.0f;
    if (brain->air_target != nullptr && brain->air_target->plane != nullptr) {
        target_distance = (brain->air_target->plane->position - actor->plane->position).Length();
    }
    char line[512];
    snprintf(line, sizeof(line), "t=%7.2f s  %s : %s  | d reference %.0f  d cible air %.0f  alt %.0f", this->decision_time, actor->actor_name.c_str(), path.c_str(),
             reference_distance, target_distance, actor->plane->y);
    this->decision_lines.push_back(line);
    if (this->decision_lines.size() > 2000) {
        this->decision_lines.erase(this->decision_lines.begin());
    }
    printf("DECISION %s\n", line);
}
void DebugStrike::decisionTraceWindow() {
    SCMissionActors *actor = this->decisionActor();
    ImGui::PushItemWidth(260.0f);
    if (ImGui::BeginCombo("Acteur suivi", actor != nullptr ? actorLabel(actor).c_str() : "aucun", 0)) {
        for (auto candidate : this->current_mission->actors) {
            if (candidate->brain == nullptr) {
                continue;
            }
            std::string label = actorLabel(candidate) + (candidate->is_active ? "" : " (inactif)") + (candidate->is_destroyed ? " (detruit)" : "");
            if (ImGui::Selectable(label.c_str(), candidate->actor_id == this->decision_actor_id)) {
                this->decisionSelect(candidate->actor_id);
            }
        }
        ImGui::EndCombo();
    }
    ImGui::PopItemWidth();
    actor = this->decisionActor();
    ImGui::Checkbox("Enregistrer", &this->decision_trace_active);
    ImGui::SameLine();
    if (ImGui::Button("Effacer")) {
        this->decision_lines.clear();
        this->decision_last.clear();
        this->decision_time = 0.0f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Copier")) {
        std::string all;
        for (auto &line : this->decision_lines) {
            all += line + "\n";
        }
        ImGui::SetClipboardText(all.c_str());
    }
    if (actor != nullptr) {
        ImGui::TextWrapped("Dernier tick : %s", actor->brain->decision);
    }
    ImGui::BeginChild("Lignes de decision", ImVec2(0, 0), true, ImGuiWindowFlags_HorizontalScrollbar);
    for (auto &line : this->decision_lines) {
        ImGui::TextUnformatted(line.c_str());
    }
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
}
void DebugStrike::enablePlayerAI(RSProf *profile) {
    SCMissionActors *player = this->current_mission->player;
    this->player_profile_saved = player->profile;
    player->profile = profile;
    player->pilot = new SCPilot();
    player->pilot->actor = player;
    player->pilot->plane = this->player_plane;
    player->pilot->throttle = (float) this->player_plane->GetThrottle();
    player->brain = new SCAIBrain(player);
    this->player_ai_accumulator = 0.0f;
    this->saved_command = player->current_command;
    this->saved_command_arg = player->current_command_arg;
    this->saved_command_arg2 = player->current_command_arg2;
    this->saved_command_executed = player->current_command_executed;
    this->saved_target = player->target;
    this->debug_order_command = player->current_command;
    this->debug_order_arg = player->current_command_arg;
    this->debug_order_arg2 = player->current_command_arg2;
    this->debug_order_executed = player->current_command_executed;
    this->debug_order_target = player->target;
    // les PROG de mission sont ignores : le cerveau demarre en errance (0xBE) et ne suit que les ordres de test
    this->giveDebugOrder(OP_PACIFY_TARGET, 0, 0xFF);
    this->maneuver_test = false;
    this->bench_active = false;
    this->autopilot = true;
}
void DebugStrike::disablePlayerAI() {
    SCMissionActors *player = this->current_mission->player;
    if (player->brain == nullptr) {
        return;
    }
    player->pilot->disengageAutopilot();
    player->pilot->CmdKinematic(false, this->player_plane->worldVelocity(), this->player_plane->forward, player->pilot->NosePitch());
    PlaneControlEvent release;
    release.plane = this->player_plane;
    release.normalized_stick = false;
    release.control_stick_x = 0;
    release.control_stick_y = 0;
    release.throttle = (float) this->player_plane->GetThrottle();
    release.flaps = this->player_plane->GetFlaps();
    release.spoilers = this->player_plane->GetSpoilers();
    release.wheel = this->player_plane->GetWheel();
    MessageBus::getInstance().publish(std::make_unique<PlaneControlEvent>(release));
    MessageBus::getInstance().processEvents();
    delete player->brain;
    player->brain = nullptr;
    delete player->pilot;
    player->pilot = nullptr;
    player->profile = this->player_profile_saved;
    this->player_profile_saved = nullptr;
    this->bench_active = false;
    player->current_command = this->saved_command;
    player->current_command_arg = this->saved_command_arg;
    player->current_command_arg2 = this->saved_command_arg2;
    player->current_command_executed = this->saved_command_executed;
    player->target = this->saved_target;
    this->player_plane->alignVelocityToNose();
    this->autopilot = false;
}
// le script du joueur repasse par setObjective a chaque frame : l'ordre de test est repose avant chaque tick du cerveau
void DebugStrike::restoreDebugOrder() {
    SCMissionActors *player = this->current_mission->player;
    player->current_command = this->debug_order_command;
    player->current_command_arg = this->debug_order_arg;
    player->current_command_arg2 = this->debug_order_arg2;
    player->current_command_executed = this->debug_order_executed;
    if (this->debug_order_command == OP_SET_OBJ_DESTROY_TARGET || this->debug_order_command == OP_SET_OBJ_DEFEND_TARGET) {
        player->target = this->debug_order_target;
    }
}
void DebugStrike::giveDebugOrder(prog_op command, uint8_t arg, uint8_t arg2) {
    SCMissionActors *player = this->current_mission->player;
    this->restoreDebugOrder();
    player->SCMissionActors::setObjective(command, arg);
    player->current_command_arg2 = arg2;
    this->debug_order_command = player->current_command;
    this->debug_order_arg = player->current_command_arg;
    this->debug_order_arg2 = player->current_command_arg2;
    this->debug_order_executed = player->current_command_executed;
    this->debug_order_target = player->target;
}
// ---------------------------------------------------------------------------
//  Mission bot (autotest `bot`)
// ---------------------------------------------------------------------------

// the AI pilot takes the jet (a wingman's profile, as `ai`) with an order
void DebugStrike::botTakeJet(prog_op order, uint8_t arg, const char *why) {
    SCMissionActors *player = this->current_mission->player;
    if (player->brain == nullptr) {
        RSProf *profile = nullptr;
        for (auto actor : this->current_mission->friendlies) {
            if (actor != player && actor->profile != nullptr) {
                profile = actor->profile;
                break;
            }
        }
        if (profile == nullptr) {
            for (auto actor : this->current_mission->actors) {
                if (actor != player && actor->profile != nullptr && actor->plane != nullptr) {
                    profile = actor->profile;
                    break;
                }
            }
        }
        if (profile == nullptr) {
            printf("BOT frame %d: no AI profile in this mission, cannot %s\n", this->bot_frame, why);
            return;
        }
        this->enablePlayerAI(profile);
    }
    this->giveDebugOrder(order, arg, 0xFF);
    printf("BOT frame %d: AI flies the jet (%s, order %d arg %d)\n", this->bot_frame, why, (int) order, (int) arg);
}

void DebugStrike::botReleaseJet() {
    if (this->current_mission->player->brain != nullptr) {
        this->disablePlayerAI();
        printf("BOT frame %d: the jet is back to the bot\n", this->bot_frame);
    }
}

// the nearest live enemy ground object that can be destroyed, within 20 km (what STAY ON TARGET is about)
SCMissionActors *DebugStrike::botGroundTarget() {
    SCMission *m = this->current_mission;
    SCMissionActors *best = nullptr;
    float best_d = 20000.0f;
    Vector3D pos = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
    for (auto a : m->actors) {
        if (a->team_id != 0xFF || a->plane != nullptr || a->is_destroyed || !a->is_active || a->object == nullptr ||
            !a->object->alive || a->object->entity == nullptr || a->object->entity->indestructible) {
            continue;
        }
        Vector3D d = a->object->position - pos;
        float len = d.Length();
        if (len < best_d) {
            best_d = len;
            best = a;
        }
    }
    if (best != nullptr) {
        return best;
    }
    // none near the jet: the autopilot may have stopped short of the target (it stops in the first scene with live
    // enemies). The one nearest the current nav point, within 10 km of it, is what the nav point is about
    SCMissionWaypoint *wp = this->nav_point_id < m->waypoints.size() ? m->waypoints[this->nav_point_id] : nullptr;
    if (wp == nullptr || wp->spot == nullptr) {
        return nullptr;
    }
    best_d = 10000.0f;
    for (auto a : m->actors) {
        if (a->team_id != 0xFF || a->plane != nullptr || a->is_destroyed || !a->is_active || a->object == nullptr ||
            !a->object->alive || a->object->entity == nullptr || a->object->entity->indestructible) {
            continue;
        }
        float len = (a->object->position - wp->spot->position).Length();
        if (len < best_d) {
            best_d = len;
            best = a;
        }
    }
    return best;
}

// the station of the air-to-ground store the bot uses next: Mavericks first, then rockets, then bombs
int DebugStrike::botGroundStation() {
    static const int order[] = {ID_AGM65D, ID_GBU15, ID_LAU3, ID_MK82, ID_MK20, ID_DURANDAL};
    auto &load = this->player_plane->weaps_load;
    for (int id : order) {
        // three Maverick passes at this target without a shot: the next store type (MISN-3A ran Maverick passes on
        // one ZSU-23 for 13 minutes, its flight path seldom inside the 2 deg the shot needs)
        if (id == ID_AGM65D && this->bot_strike_target != nullptr && this->bot_strike_target == this->bot_pass_target &&
            this->bot_dry_passes >= 3) {
            continue;
        }
        for (int i = 0; i < (int) load.size(); i++) {
            if (load[i] != nullptr && load[i]->nb_weap > 0 && load[i]->objct != nullptr &&
                load[i]->objct->wdat != nullptr && load[i]->objct->wdat->weapon_id == id) {
                return i;
            }
        }
    }
    return -1;
}

// the stick to turn the nose onto a direction: the error in the jet's own axes, rolled over the head when far off,
// both sticks in proportion near it (the air attack's aimer)
void DebugStrike::botSteer(Vector3D want, float throttle) {
    SCPlane *pl = this->player_plane;
    want.Normalize();
    Vector3D err = want - pl->forward;
    Vector3D up = pl->upAxis();
    Vector3D right = {pl->ptw.v[0][0], pl->ptw.v[0][1], pl->ptw.v[0][2]};
    float eu = radToDegree(err.x * up.x + err.y * up.y + err.z * up.z);
    float er = radToDegree(err.x * right.x + err.y * right.y + err.z * right.z);
    float total = sqrtf(eu * eu + er * er);
    PlaneControlEvent c;
    c.plane = pl;
    c.normalized_stick = true;
    // the bank, right wing down positive (positive roll stick rolls right)
    float bank = radToDegree(atan2f(-right.y, up.y));
    float behind = want.x * pl->forward.x + want.y * pl->forward.y + want.z * pl->forward.z;
    if (total <= 60.0f && behind >= 0.0f) {
        this->bot_turn_side = 0.0f;  // no big turn in progress
    }
    if (total > 60.0f || behind < 0.0f) {
        // a big turn: a banked turn toward its side, the nose kept off the ground (rolling the error over the head
        // there would be a split-S, half a loop down)
        // the side in world terms: which side of the jet's horizontal heading the target lies on. The side error in
        // the jet's own axes turned over with the bank (banked 70 deg left, a target behind showed on the right), so
        // the bank command flipped every second, the jet rocked between +70 and -70 deg and only climbed away (7A's
        // and 3C's bomb runs went from 7 to 12 km, 150-180 deg off). Within 25 deg of dead astern, where even that
        // sign is noise, the side of the last frame is kept
        // (the jet's right axis projected flat swings toward the tail in a banked climb: at 80 deg of bank and 30
        // up it flipped the side every 1.5 s, so the horizontal right is the heading turned by 90 deg, its sense
        // read off the right axis in near-level flight, a constant of the axes)
        Vector3D right_level = {-pl->forward.z, 0.0f, pl->forward.x};
        if (std::abs(bank) < 30.0f && std::abs(pl->forward.y) < 0.5f) {
            this->bot_right_sense = right_level.x * right.x + right_level.z * right.z >= 0.0f ? 1.0f : -1.0f;
        }
        right_level = right_level * this->bot_right_sense;
        float side = want.x * right_level.x + want.z * right_level.z >= 0.0f ? 1.0f : -1.0f;
        if (behind < -0.9f && this->bot_turn_side != 0.0f) {
            side = this->bot_turn_side;
        }
        this->bot_turn_side = side;
        float bank_cmd = side * (pl->forward.y < -0.15f ? 30.0f : 70.0f);
        c.control_stick_x = (std::clamp)((bank_cmd - bank) / 30.0f, -1.0f, 1.0f);
        c.control_stick_y = std::abs(bank_cmd - bank) < 20.0f ? 0.8f : 0.2f;
    } else if (total > 8.0f && eu < 0.0f) {
        // the nose has to come down: push, rolling only toward the side error, no more than 60 deg of bank (rolling
        // the error over the head turned the jet inverted in a low dive: MISN-8B's attack run flew into the ground)
        float bank_cmd = (std::clamp)(radToDegree(atan2f(er, -eu)), -60.0f, 60.0f);
        c.control_stick_x = (std::clamp)((bank_cmd - bank) / 30.0f, -1.0f, 1.0f);
        c.control_stick_y = (std::clamp)(eu / 10.0f, -0.5f, 0.0f);
    } else if (total > 8.0f) {
        c.control_stick_x = (std::clamp)(radToDegree(atan2f(er, eu)) / 30.0f, -1.0f, 1.0f);
        c.control_stick_y = eu > 0.0f ? (std::clamp)(eu / 10.0f, 0.0f, 1.0f) : 0.0f;
    } else {
        c.control_stick_x = (std::clamp)(er / 4.0f, -1.0f, 1.0f);
        c.control_stick_y = (std::clamp)(eu / 4.0f, -1.0f, 1.0f);
    }
    c.throttle = throttle;
    c.flaps = pl->GetFlaps();
    c.spoilers = 0;
    c.wheel = pl->GetWheel();
    MessageBus::getInstance().publish(std::make_unique<PlaneControlEvent>(c));
}

// The bot's own attack run on the strike target, inside 9 km (the AI brings the jet there and waits meanwhile):
//  - over 6 km: level at the present height toward the target;
//  - in the run: the nose on the target for a Maverick (fired once its seeker locks, inside 3.5 km and 5 deg) or for
//    rockets (inside 2.5 km and 1.5 deg); for bombs the nose on the target plus the predicted impact's miss
//    (the bomb's own trajectory, as SCAIBrain::predictBombImpact), released when the impact is within 25 m;
//  - after a release, or overshooting (more than 30 deg off inside 5 km): extend away climbing, back in from 7 km.
void DebugStrike::botStrikeRun(SCMissionActors *target, float d, float agl) {
    SCPlane *pl = this->player_plane;
    Vector3D pos = {pl->x, pl->y, pl->z};
    Vector3D tp = target->object->position;
    Vector3D to_tgt = tp - pos;
    to_tgt.Normalize();
    Vector3D nose = pl->forward;
    float off = radToDegree(acosf((std::clamp)(to_tgt.x * nose.x + to_tgt.y * nose.y + to_tgt.z * nose.z, -1.0f, 1.0f)));
    this->target = target;
    if (this->bot_extend) {
        // (not within 2 s of a release: a bomb goes from up to 9 km, past this, and the bot flipped between
        // extending and coming back in every frame)
        if (d > 7000.0f && agl > 1200.0f && this->bot_frame - this->bot_last_release >= 120) {
            this->bot_extend = false;
            // a pass that ended without a release counts toward giving up the Mavericks on this target
            if (target != this->bot_pass_target) {
                this->bot_pass_target = target;
                this->bot_dry_passes = 0;
            } else if (!this->bot_pass_fired) {
                this->bot_dry_passes++;
                // the Mavericks given up: the next store gets its own four minutes at the target (the dry passes
                // had used them up, so 7A's and 8B's bomb runs ended after 5 s)
                if (this->bot_dry_passes == 3) {
                    this->bot_strike_since = this->bot_frame;
                    printf("BOT frame %d: 3 passes without a shot: next store, the strike time starts again\n",
                           this->bot_frame);
                }
            }
            this->bot_pass_fired = false;
            printf("BOT frame %d: back in on %s#%d from %.0f m (%d passes without a shot)\n", this->bot_frame,
                   target->actor_name.c_str(), target->actor_id, d, this->bot_dry_passes);
        } else {
            Vector3D away = {pos.x - tp.x, 0.0f, pos.z - tp.z};
            away.Normalize();
            away.y = agl < 2500.0f ? 0.25f : 0.0f;
            this->botSteer(away, 100.0f);
            return;
        }
    }
    // a bomb run from height has the target well under the nose (40 deg at 4 km up and 5 km out): for bombs the
    // break-off test takes the heading error alone (it ended every Mk 82 pass of MISN-3A at 5 km)
    int run_station = this->botGroundStation();
    int run_id = run_station >= 0 ? pl->weaps_load[run_station]->objct->wdat->weapon_id : 0;
    float test_off = off;
    if (run_id != ID_AGM65D && run_id != ID_LAU3) {
        Vector3D hn = {nose.x, 0.0f, nose.z};
        Vector3D ht = {tp.x - pos.x, 0.0f, tp.z - pos.z};
        hn.Normalize();
        ht.Normalize();
        test_off = radToDegree(acosf((std::clamp)(hn.x * ht.x + hn.z * ht.z, -1.0f, 1.0f)));
    }
    if (this->bot_frame - this->bot_last_release < 120 || (d < 5000.0f && test_off > 30.0f)) {
        this->bot_extend = true;
        printf("BOT frame %d: extend (%.0f m, %.0f deg off)\n", this->bot_frame, d, off);
        return;
    }
    int station = this->botGroundStation();
    RSEntity *store = pl->weaps_load[station]->objct;
    int id = store->wdat->weapon_id;
    // guided stores and rockets close to 6 km level; a bomb aims from 9 km (from 4 km up at 230 m/s a Mk 82 carries
    // 6.5 km, so inside 5 km it always fell long: MISN-3A's bomb passes ended 550 m long and never dropped)
    bool bomb = id != ID_AGM65D && id != ID_LAU3;
    if (d > (bomb ? 9000.0f : 6000.0f)) {
        Vector3D level = {tp.x - pos.x, 0.0f, tp.z - pos.z};
        this->botSteer(level, bomb ? 70.0f : 100.0f);
        return;
    }
    bool fire = false;
    float miss = -1.0f;
    if (id == ID_AGM65D) {
        // GAPS 73: the Maverick's turn limit rounds to nothing after its first seconds, so it flies on along its
        // launch heading: the direction of its launch velocity (AgmSimulatedObject's first step), which is the jet's
        // velocity plus 1 m/s along the nose (getWeaponIntialVector(1)), so in effect the jet's flight path, not its
        // nose (that leads by the angle of attack: a shot with the nose 1 deg off left 2.9 deg off). Steer the
        // flight path onto the target and fire between 2.5 and 1.2 km with it within 2 deg (its path holds 1-3 deg
        // off; 1.2 or 0.7 deg never came; 2 deg: 1 direct hit in 3 shots, the others 105 and 135 m to the side);
        // break off a pass that gets inside 1.2 km without the shot (the dive would go under the run's 6 s floor)
        // Unsteered it also falls: launched 0.9 deg off, its nose went 4.5, 7.1, 9.8 deg off at 1, 2, 3 s. So aim
        // above the target by the drop over the flight, 1/2 g T^2, T the time at about 310 m/s (boost to 330)
        float flight_time = d / 310.0f;
        Vector3D aim_point = tp + Vector3D(0.0f, 0.5f * 9.81f * flight_time * flight_time, 0.0f);
        Vector3D to_aim = aim_point - pos;
        to_aim.Normalize();
        Vector3D vel = pl->worldVelocity();
        vel.Normalize();
        float fpv_off =
            radToDegree(acosf((std::clamp)(to_aim.x * vel.x + to_aim.y * vel.y + to_aim.z * vel.z, -1.0f, 1.0f)));
        // the nose on the aim point plus half the flight path's error (the full error doubled made it swing 6-22 deg)
        this->botSteer(to_aim + (to_aim - vel) * 0.5f, 80.0f);
        miss = fpv_off;
        if (d < 1200.0f) {
            this->bot_extend = true;
            printf("BOT frame %d: Maverick pass too close (%.0f m, path %.1f deg off): extend\n", this->bot_frame, d,
                   fpv_off);
            return;
        }
        fire = d < 2500.0f && fpv_off < 2.0f && pl->seekerLocks(store, target);
    } else if (id == ID_LAU3) {
        this->botSteer(to_tgt, 80.0f);
        fire = d < 2500.0f && off < 1.5f;
    } else {
        GunSimulatedObject sim;
        Vector3D v0 = pl->getWeaponIntialVector(1.0f);
        sim.obj = store;
        sim.x = pos.x;
        sim.y = pos.y;
        sim.z = pos.z;
        sim.vx = v0.x;
        sim.vy = v0.y;
        sim.vz = v0.z;
        sim.weight = store->weight_in_kg;
        sim.azimuthf = pl->yaw;
        sim.elevationf = pl->pitch;
        sim.target = nullptr;
        sim.mission = this->current_mission;
        Vector3D impact, vel;
        std::tie(impact, vel) = sim.ComputeTrajectoryUntilGround(pl->tps);
        // level bombing: the heading takes out the cross-track error (the predicted impact to the side of the
        // target), the height is held in a shallow descent, and the bomb goes when the impact, closing along the
        // track, reaches the target. Steering the nose at the ground point (target plus the miss) dived the jet,
        // which moved the impact with it: MISN-3A's passes ended with the miss still about 2 km
        Vector3D gap = {tp.x - impact.x, 0.0f, tp.z - impact.z};
        Vector3D track = {tp.x - pos.x, 0.0f, tp.z - pos.z};
        track.Normalize();
        Vector3D side = {-track.z, 0.0f, track.x};
        float along = gap.x * track.x + gap.z * track.z;  // > 0: the impact falls short of the target
        float cross = gap.x * side.x + gap.z * side.z;
        miss = gap.Length();
        Vector3D aim_h = Vector3D{tp.x - pos.x, 0.0f, tp.z - pos.z} + side * cross;
        aim_h.Normalize();
        aim_h.y = agl > 1500.0f ? -0.05f : 0.0f;
        // at 70% throttle: the turn-round came at 380 m/s, a 5 km radius at 70 deg of bank, and the pass came back
        // in 15-30 deg off its line and broke off at 5 km (MISN-3A, after the turn-side fix)
        this->botSteer(aim_h, 70.0f);
        if (this->bot_frame - this->bot_last_aim_log >= 30) {
            printf("BOT bomb frame %d: along %.0f cross %.0f (impact %.0f m ahead)\n", this->bot_frame, along, cross,
                   Vector3D{impact.x - pos.x, 0.0f, impact.z - pos.z}.Length());
        }
        fire = std::abs(cross) < 30.0f && along < 15.0f && along > -60.0f && d < 9000.0f;
        if (fire) {
            printf("BOT bomb frame %d: target at (%.0f %.0f %.0f), predicted impact (%.0f %.0f %.0f)\n", this->bot_frame,
                   tp.x, tp.y, tp.z, impact.x, impact.y, impact.z);
        }
    }
    if (this->bot_frame - this->bot_last_aim_log >= 30) {
        this->bot_last_aim_log = this->bot_frame;
        printf("BOT run frame %d: %s#%d store %d d %.0f off %.1f height %.0f miss %.0f\n", this->bot_frame,
               target->actor_name.c_str(), target->actor_id, id, d, off, agl, miss);
    }
    if (fire) {
        printf("BOT frame %d: release store %d at %s#%d, %.0f m (miss %.0f)\n", this->bot_frame, id,
               target->actor_name.c_str(), target->actor_id, d, miss);
        this->bot_last_release = this->bot_frame;
        this->bot_pass_fired = true;
        this->bot_pass_target = target;
        this->bot_dry_passes = 0;
        this->fireFromStation(station);
    }
}

// Every frame while the AI flies the jet for the bot: the bot's own help, which GOG's pilots do not have.
//  - ground safety: low and sinking (under 1500 m above the ground at -40 m/s or 20 deg nose down, or under 700 m and
//    descending), wings level and full pull at full throttle until climbing above 1200 m (the AI dived into the
//    ground in MISN-1A: the bank hold seldom lets it pull at pitch errors over 30, GAPS 69 / 71);
//  - attack: with an enemy aircraft within 4 km ahead and 45 deg of the nose, the bot flies the stick itself to put
//    the gun line (SCPlane::gunPredict, as the HUD's LCOS) on it: roll the error over the head when it is far off,
//    then both sticks in proportion (GOG's AI aim stays 2-4 deg off, too coarse to hit). It fires the gun inside
//    1200 m with the line within 1.5 deg, and an AIM-9 / AIM-120 at 800-3000 m inside 20 deg once the seeker locks
//    and the target has no flares or chaff in the air, at most every 4 s.
void DebugStrike::botAssist() {
    SCMission *m = this->current_mission;
    SCMissionActors *player = m->player;
    if (this->bot_state == BotState::Off || this->bot_state == BotState::TakeOff || player->brain == nullptr ||
        player->pilot == nullptr || this->player_plane->on_ground || this->player_plane->crached) {
        this->bot_recovering = false;
        return;
    }
    SCPlane *pl = this->player_plane;
    float agl = pl->y - pl->area->getY(pl->x, pl->z);
    float vy = pl->worldVelocity().y;
    float pitch = player->pilot->nosePitch();
    float bank = player->pilot->bankAngle();
    SCMissionActors *strike = this->bot_strike_target;
    bool strike_ok = this->bot_state == BotState::Strike && strike != nullptr && !strike->is_destroyed &&
                     strike->object != nullptr && strike->object->alive && this->botGroundStation() >= 0;
    float strike_d = strike_ok ? (strike->object->position - Vector3D{pl->x, pl->y, pl->z}).Length() : 1e9f;
    // in from 9 km, out past 12 (the turns back in can swing out past 9)
    bool run = strike_ok && strike_d < (this->bot_strike_run ? 12000.0f : 9000.0f);
    if (run != this->bot_strike_run) {
        this->bot_strike_run = run;
        this->bot_extend = false;
        printf("BOT frame %d: %s (state %d, target %s, station %d, %.0f m)\n", this->bot_frame, run ? "own attack run" : "the AI flies again", (int) this->bot_state, strike == nullptr ? "none" : (strike->is_destroyed ? "destroyed" : "live"), this->botGroundStation(), strike_d);
    }
    // in a fight: under 1500 m and sinking or nose down, or under 700 m and descending. In an attack run, which dives
    // on purpose: under 6 s from the ground at the present sink rate, or under 250 m and descending
    bool danger = run ? (agl < 250.0f && vy < 0.0f) || (vy < 0.0f && agl / -vy < 6.0f)
                      : (agl < 1500.0f && (vy < -40.0f || pitch < -20.0f)) || (agl < 700.0f && vy < 0.0f);
    if (danger && !this->bot_recovering) {
        this->bot_recovering = true;
        printf("BOT frame %d: pull up (height %.0f, vy %.0f, pitch %.0f, bank %.0f)\n", this->bot_frame, agl, vy,
               pitch, bank);
    } else if (this->bot_recovering && agl > 1200.0f && vy > 0.0f) {
        this->bot_recovering = false;
        printf("BOT frame %d: recovered at height %.0f\n", this->bot_frame, agl);
    }
    if (this->bot_recovering) {
        PlaneControlEvent pull;
        pull.plane = pl;
        pull.normalized_stick = true;
        pull.control_stick_x = (std::clamp)(-bank / 30.0f, -1.0f, 1.0f);
        pull.control_stick_y = std::abs(bank) < 45.0f ? 1.0f : 0.2f;
        pull.throttle = 100.0f;
        pull.flaps = pl->GetFlaps();
        pull.spoilers = 0;
        pull.wheel = pl->GetWheel();
        MessageBus::getInstance().publish(std::make_unique<PlaneControlEvent>(pull));
        return;
    }
    // a missile coming for the jet (a SAM, mostly: MISN-3A's SA-6s shot the bot down in every attack run): the
    // attack run and the gun aim give way. Put it on the beam (90 deg off, where it has to turn hardest), level or
    // a little down while high, and drop chaff and a flare every 0.75 s inside 5 km
    SCSimulatedObject *inbound = player->weapon_shooted_at_me;
    if (inbound != nullptr && inbound->alive && inbound->target == player && inbound->obj != nullptr &&
        inbound->obj->entity_type == EntityType::missiles) {
        Vector3D los = {inbound->x - pl->x, 0.0f, inbound->z - pl->z};
        float md = (Vector3D{inbound->x, inbound->y, inbound->z} - Vector3D{pl->x, pl->y, pl->z}).Length();
        if (md < 8000.0f) {
            if (inbound != this->bot_evading) {
                this->bot_evading = inbound;
                printf("BOT frame %d: missile %s at %.0f m: beam it\n", this->bot_frame, inbound->obj->name.c_str(),
                       md);
            }
            los.Normalize();
            Vector3D beam = {-los.z, 0.0f, los.x};
            if (beam.x * pl->forward.x + beam.z * pl->forward.z < 0.0f) {
                beam = -beam;
            }
            beam.y = agl < 1500.0f ? 0.1f : -0.1f;
            this->botSteer(beam, 100.0f);
            if (md < 5000.0f && this->bot_frame - this->bot_last_decoy >= 45) {
                this->bot_last_decoy = this->bot_frame;
                pl->DeployCountermeasure(true);
                pl->DeployCountermeasure(false);
            }
            return;
        }
    }
    if (run) {
        this->botStrikeRun(strike, strike_d, agl);
        return;
    }
    Vector3D pos = {pl->x, pl->y, pl->z};
    Vector3D nose = pl->forward;
    // attack: the nearest enemy aircraft within 4 km and 90 deg of the nose
    SCMissionActors *best = nullptr;
    float best_d = 4000.0f;
    for (auto a : m->actors) {
        if (a->team_id != 0xFF || a->plane == nullptr || a->is_destroyed || !a->is_active || a->plane->ejected ||
            a->object == nullptr || !a->object->alive) {
            continue;
        }
        Vector3D rel = Vector3D{a->plane->x, a->plane->y, a->plane->z} - pos;
        float d = rel.Length();
        if (d < best_d && d > 50.0f && rel.x * nose.x + rel.y * nose.y + rel.z * nose.z > 0.0f) {
            best_d = d;
            best = a;
        }
    }
    if (best == nullptr) {
        return;
    }
    Vector3D tp = {best->plane->x, best->plane->y, best->plane->z};
    float d = best_d;
    // the gun line: SCPlane::gunPredict, where a round fired now along the nose is seen against the target (the AI aim
    // sub_6469 and the HUD LCOS use it: muzzle speed, both velocities, gravity). Aimed when it meets the target's
    // direction. Without a gun line (no gun), the target itself
    Vector3D to_tgt = tp - pos;
    to_tgt.Normalize();
    Vector3D line = nose;
    bool has_line = pl->gunPredict(tp, best->plane->worldVelocity(), line);
    float cos_line = has_line ? line.x * to_tgt.x + line.y * to_tgt.y + line.z * to_tgt.z
                              : nose.x * to_tgt.x + nose.y * to_tgt.y + nose.z * to_tgt.z;
    float cos_nose = nose.x * to_tgt.x + nose.y * to_tgt.y + nose.z * to_tgt.z;
    if (this->bot_frame - this->bot_last_aim_log >= 30) {
        this->bot_last_aim_log = this->bot_frame;
        printf("BOT aim frame %d: %s#%d d %.0f off %.1f deg (gun line %.1f), speeds %.0f / %.0f\n", this->bot_frame,
               best->actor_name.c_str(), best->actor_id, d, radToDegree(acosf((std::clamp)(cos_nose, -1.0f, 1.0f))),
               radToDegree(acosf((std::clamp)(cos_line, -1.0f, 1.0f))), pl->worldVelocity().Length(),
               best->plane->worldVelocity().Length());
    }
    // the bot takes the stick only for the final aim (within 45 deg): the AI's own maneuvers bring it there without
    // the hard turns that bled the jet to 160-200 m/s against MiGs at 280 (MISN-5A)
    if (cos_nose > cosf(degreeToRad(45.0f))) {
        // the error the nose must turn by (target direction minus gun line), in the jet's own axes: roll it over
        // the head when it is mostly sideways and far off, then pull it in, both sticks in proportion near the aim
        Vector3D err = to_tgt - (has_line ? line : nose);
        Vector3D up = pl->upAxis();
        Vector3D right = {pl->ptw.v[0][0], pl->ptw.v[0][1], pl->ptw.v[0][2]};
        float eu = radToDegree(err.x * up.x + err.y * up.y + err.z * up.z);
        float er = radToDegree(err.x * right.x + err.y * right.y + err.z * right.z);
        float total = sqrtf(eu * eu + er * er);
        PlaneControlEvent aim;
        aim.plane = pl;
        aim.normalized_stick = true;
        if (total > 8.0f) {
            float roll_err = radToDegree(atan2f(er, eu));
            aim.control_stick_x = (std::clamp)(roll_err / 30.0f, -1.0f, 1.0f);
            aim.control_stick_y = eu > 0.0f ? (std::clamp)(eu / 10.0f, 0.0f, 1.0f) : 0.0f;
        } else {
            aim.control_stick_x = (std::clamp)(er / 4.0f, -1.0f, 1.0f);
            aim.control_stick_y = (std::clamp)(eu / 4.0f, -1.0f, 1.0f);
        }
        aim.throttle = 100.0f;
        aim.flaps = pl->GetFlaps();
        aim.spoilers = 0;
        aim.wheel = pl->GetWheel();
        MessageBus::getInstance().publish(std::make_unique<PlaneControlEvent>(aim));
        if (this->bot_frame - this->bot_last_aim_log < 1) {
            printf("BOT stick frame %d: err up %.1f right %.1f -> x %.2f y %.2f\n", this->bot_frame, eu, er,
                   aim.control_stick_x, aim.control_stick_y);
        }
    }
    this->target = best;
    if (d < 1200.0f && cos_line > cosf(degreeToRad(1.5f))) {
        this->keyFireGun();
        if (this->bot_frame - this->bot_last_shot_log > 60) {
            this->bot_last_shot_log = this->bot_frame;
            printf("BOT frame %d: gun at %s#%d, %.0f m\n", this->bot_frame, best->actor_name.c_str(), best->actor_id, d);
        }
    }
    // a Sidewinder or AMRAAM at 800-3000 m inside 20 deg of the target itself, once its seeker locks, at most every 4 s
    float cos_t = cos_nose;
    // a missile at a target with its flares or chaff in the air goes for them (SeekerChoose; GOG's pilots drop them
    // as soon as a missile is fired at them): wait until they are gone
    int target_decoys = 0;
    for (auto w : best->plane->weaps_object) {
        auto *dc = dynamic_cast<AgravSimulatedObject *>(w);
        if (dc != nullptr && dc->alive && dc->obj->target_type == 4) {
            target_decoys++;
        }
    }
    if (target_decoys == 0 && d > 800.0f && d < 3000.0f && cos_t > cosf(degreeToRad(20.0f)) &&
        this->bot_frame - this->bot_last_missile > 240) {
        auto &load = pl->weaps_load;
        for (int i = 0; i < (int) load.size(); i++) {
            if (load[i] == nullptr || load[i]->nb_weap <= 0 || load[i]->objct == nullptr ||
                load[i]->objct->wdat == nullptr) {
                continue;
            }
            int id = load[i]->objct->wdat->weapon_id;
            if ((id == ID_AIM9J || id == ID_AIM9M || id == ID_AIM120) && pl->seekerLocks(load[i]->objct, best)) {
                this->bot_last_missile = this->bot_frame;
                printf("BOT frame %d: missile %d at %s#%d, %.0f m\n", this->bot_frame, id, best->actor_name.c_str(),
                       best->actor_id, d);
                this->fireFromStation(i);
                break;
            }
        }
    }
}

// Once a second: the take-off order flies the take-off; then the autopilot is pressed whenever it would run (it jumps
// to the next nav point, and on the landing nav point lands); ENEMIES NEAR hands the jet to the AI to fight until the
// area is clear, STAY ON TARGET to attack the nearest enemy ground object.
// The current scene's live hostile cast: side FFh and not destroyed, as the autopilot's sub_AA4BD counts them (cast
// entries are positions in the PART chunk). These are what the scene is about: the Learjet to intercept, the convoy
// to strike, the fighters sent after the player.
std::vector<SCMissionActors *> DebugStrike::botSceneHostiles() {
    std::vector<SCMissionActors *> found;
    SCMission *m = this->current_mission;
    SCMissionScene *scene = m->current_scene;
    if (scene == nullptr || scene->scene == nullptr) {
        return found;
    }
    const std::vector<MISN_PART *> &parts = m->mission->mission_data.parts;
    for (uint16_t position : scene->scene->cast) {
        if (position >= parts.size()) {
            continue;
        }
        for (auto actor : m->actors) {
            if (actor->actor_id == parts[position]->id && actor != m->player) {
                if (actor->team_id == 0xFF && !actor->is_destroyed) {
                    found.push_back(actor);
                }
                break;
            }
        }
    }
    return found;
}

// Following the objectives (a player does this, the autopilot does not): once the jet is in a nav point's scene, it
// stays while the scene's hostile cast lives. It fights the hostile aircraft in play, strikes the ground ones while it
// has an air-to-ground store, and waits a while for cast still to appear (MISN-2A: the Learjet appears after the
// jump and dies by its script 3 s later, which wins the mission; an autopilot at once switches the scene off first).
// True when the bot stays.
bool DebugStrike::botObjective(bool landing) {
    SCMission *m = this->current_mission;
    SCMissionScene *scene = m->current_scene;
    if (scene != this->bot_scene) {
        // the scene of the take-off is where the flight starts, not one the jet arrived in
        this->bot_scene_arrived = this->bot_scene_known;
        this->bot_scene_known = true;
        this->bot_scene = scene;
        this->bot_scene_frame = this->bot_frame;
        this->bot_air_target = nullptr;
    }
    const int here = this->bot_frame - this->bot_scene_frame;
    const int fight_limit = 5 * 60 * 60;   // five minutes in the scene
    const int wait_limit = 30 * 60;        // half a minute for the cast still to appear
    Vector3D pos = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
    // hostile aircraft in play within 40 km, in any scene (MISN-3B's attack force is not the nav point scene's
    // cast): the autopilot lets the jet go beyond 18.5 km, a pilot sent to intercept them does not
    std::vector<SCMissionActors *> hostiles = this->botSceneHostiles();
    for (auto a : this->current_mission->actors) {
        if (a->team_id == 0xFF && a->plane != nullptr && a->is_active && !a->is_destroyed && a->object != nullptr &&
            a->object->alive && (a->object->position - pos).Length() < 40000.0f &&
            std::find(hostiles.begin(), hostiles.end(), a) == hostiles.end()) {
            hostiles.push_back(a);
        }
    }
    // a new scene with a cast: stay 20 s whatever it holds, for what its arrival brings (MISN-3B's MiG-29s spawn after
    // the jump, and the scene that brings them is not the one the jet stops in), except on the way to land
    const int settle_limit = 20 * 60;
    // (MISN-3B's nav point moves on to the landing once the jump is over, so "landing" alone does not say where the
    // jet is: only the landing nav point's own scene is skipped)
    SCMissionWaypoint *wp = this->nav_point_id < m->waypoints.size() ? m->waypoints[this->nav_point_id] : nullptr;
    bool landing_scene = landing && wp != nullptr && wp->spot != nullptr && m->findSceneAt(wp->spot->position) == scene;
    bool settling = !landing_scene && this->bot_scene_arrived && here < settle_limit && scene != nullptr &&
                    scene->scene != nullptr && !scene->scene->cast.empty();
    if (hostiles.empty()) {
        if (settling) {
            if (this->bot_state != BotState::Wait) {
                this->bot_state = BotState::Wait;
                this->botTakeJet(OP_PACIFY_TARGET, 0, "objective: look around the new scene for 20 s");
            }
            return true;
        }
        return false;
    }
    SCMissionActors *air = nullptr;
    SCMissionActors *ground = nullptr;
    float air_d = 1e9f;
    float ground_d = 1e9f;
    bool pending = false;
    for (auto a : hostiles) {
        if (!a->is_active || a->object == nullptr || !a->object->alive) {
            pending = pending || !a->is_active;
            continue;
        }
        float d = (a->object->position - pos).Length();
        if (a->plane != nullptr) {
            if (d < air_d) {
                air_d = d;
                air = a;
            }
        } else if (a->object->entity != nullptr && !a->object->entity->indestructible && d < ground_d) {
            ground_d = d;
            ground = a;
        }
    }
    if (air != nullptr && here < fight_limit) {
        if (this->bot_state != BotState::Fight || air != this->bot_air_target) {
            this->bot_state = BotState::Fight;
            this->bot_air_target = air;
            std::string what = "objective: fight " + air->actor_name + "#" + std::to_string(air->actor_id);
            this->botTakeJet(OP_SET_OBJ_DESTROY_TARGET, (uint8_t) air->actor_id, what.c_str());
        }
        return true;
    }
    if (ground != nullptr && this->botGroundStation() >= 0 && here < fight_limit) {
        if (this->bot_state != BotState::Strike || ground != this->bot_strike_target) {
            this->bot_state = BotState::Strike;
            this->bot_strike_target = ground;
            this->bot_strike_since = this->bot_frame;
            std::string what = "objective: strike " + ground->actor_name + "#" + std::to_string(ground->actor_id);
            if (ground->object->entity != nullptr) {
                what += " " + ground->object->entity->name;
            }
            this->botTakeJet(OP_SET_OBJ_DESTROY_TARGET, (uint8_t) ground->actor_id, what.c_str());
        }
        return true;
    }
    if ((pending && here < wait_limit) || settling) {
        if (this->bot_state != BotState::Wait) {
            this->bot_state = BotState::Wait;
            this->botTakeJet(OP_PACIFY_TARGET, 0, "objective: wait for the scene's cast");
        }
        return true;
    }
    return false;
}

void DebugStrike::botTick() {
    this->bot_frame++;
    SCMission *m = this->current_mission;
    // shot down or bailed out: the flight ends when the player presses Esc (exit 3 killed / 2 ejected), 5 s on
    if (this->bot_state != BotState::Off && m != nullptr && !m->mission_ended &&
        (this->player_plane->crached || this->player_plane->ejected)) {
        if (this->bot_down_frame < 0) {
            this->bot_down_frame = this->bot_frame;
            printf("BOT frame %d: %s\n", this->bot_frame, this->player_plane->ejected ? "ejected" : "crashed");
        } else if (this->bot_frame - this->bot_down_frame == 300) {
            printf("BOT frame %d: Esc ends the flight\n", this->bot_frame);
            this->keyEndMission();
        }
        return;
    }
    if (this->bot_state == BotState::Off || m == nullptr || m->mission_ended || m->player_autoland != nullptr ||
        this->autopilot_flyby_frames >= 0 || this->camera_mode == View::AUTO_PILOT || this->player_plane->crached ||
        this->player_plane->ejected) {
        this->bot_busy_frame = this->bot_frame;
        return;
    }
    if (this->bot_frame < this->bot_next_frame) {
        return;
    }
    // after an autopilot jump the mission takes its new scene a moment later (MISN-3B: a decision on the jump's last
    // frame still saw the home scene and sent the jet straight back): let 1.5 s pass first
    if (this->bot_frame - this->bot_busy_frame < 90) {
        return;
    }
    this->bot_next_frame = this->bot_frame + 30;
    SCMissionWaypoint *wp = this->nav_point_id < m->waypoints.size() ? m->waypoints[this->nav_point_id] : nullptr;
    bool takeoff = wp != nullptr && wp->objective != nullptr && *wp->objective == "take off";
    if (takeoff) {
        if (this->bot_state != BotState::TakeOff) {
            uint8_t spot_index = 0xFF;
            auto &spots = m->mission->mission_data.spots;
            for (size_t i = 0; i < spots.size(); i++) {
                if (spots[i] == wp->spot) {
                    spot_index = (uint8_t) i;
                }
            }
            this->bot_state = BotState::TakeOff;
            this->botTakeJet(OP_SET_OBJ_TAKE_OFF, spot_index, "take off");
        }
        return;
    }
    bool landing = wp != nullptr && wp->objective != nullptr && *wp->objective == "landing" && wp->spot_id != 0xFF;
    const char *why = this->autopilotRefusal(landing);
    // an attack run takes the jet out of its target's scene, which switches the scene off and lets the autopilot go
    // again (MISN-3A's column): keep at a live target within 15 km for up to four minutes
    SCMissionActors *strike = this->bot_strike_target;
    if (why == nullptr && this->bot_state == BotState::Strike && strike != nullptr && !strike->is_destroyed &&
        strike->object != nullptr && strike->object->alive && this->botGroundStation() >= 0 &&
        this->bot_frame - this->bot_strike_since < 4 * 60 * 60 &&
        (strike->object->position - Vector3D(this->player_plane->x, this->player_plane->y, this->player_plane->z))
                .Length() < 15000.0f) {
        return;
    }
    if (why == nullptr && this->botObjective(landing)) {
        return;
    }
    Vector3D here = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
    if (why == nullptr && this->bot_frame < this->bot_area_until) {
        return;
    }
    // the last jump to this nav point did not move the jet (it stops at once in a scene whose enemies are not out
    // yet, MISN-5A's): fly the nav point's area for a minute instead, as a player would
    if (why == nullptr && !landing && this->bot_ap_nav == this->nav_point_id && (here - this->bot_ap_pos).Length() < 1000.0f &&
        wp != nullptr && wp->spot != nullptr) {
        uint8_t spot_index = 0xFF;
        auto &spots = m->mission->mission_data.spots;
        for (size_t i = 0; i < spots.size(); i++) {
            if (spots[i] == wp->spot) {
                spot_index = (uint8_t) i;
            }
        }
        if (spot_index != 0xFF) {
            this->bot_state = BotState::Transit;
            this->bot_transit_nav = this->nav_point_id;
            this->bot_area_until = this->bot_frame + 60 * 60;
            this->bot_ap_nav = -1;
            std::string what = "the jump did not move the jet: attack the area of nav " + std::to_string(this->nav_point_id);
            this->botTakeJet(OP_SET_OBJ_ATTACK_AREA, spot_index, what.c_str());
            return;
        }
    }
    if (why == nullptr) {
        this->bot_ap_nav = this->nav_point_id;
        this->bot_ap_pos = here;
        this->botReleaseJet();
        this->bot_state = BotState::Cruise;
        printf("BOT frame %d: autopilot (nav %d%s)\n", this->bot_frame, (int) this->nav_point_id,
               landing ? ", landing" : "");
        this->keyAutopilot();
        return;
    }
    std::string reason = why;
    if (reason == "ENEMIES NEAR") {
        // the enemy aircraft that hold the autopilot (autopilotRefusal: active, side FFh, within 18.5 km or destroyed
        // and still falling), logged once a minute with the nearest live one (7A, 8A and 12B fight on for the
        // whole 20 minutes)
        Vector3D at = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
        SCMissionActors *nearest = nullptr;
        float nearest_d = 1e9f;
        int holding = 0;
        for (auto a : m->actors) {
            if (a->team_id != 0xFF || !a->is_active || a->plane == nullptr) {
                continue;
            }
            float ad = (a->plane->position - at).Length();
            if (a->is_destroyed || ad < 18520.0f) {
                holding++;
            }
            if (!a->is_destroyed && a->object != nullptr && a->object->alive && ad < nearest_d) {
                nearest_d = ad;
                nearest = a;
            }
        }
        if (this->bot_frame - this->bot_last_fight_log >= 30 * 60) {
            this->bot_last_fight_log = this->bot_frame;
            printf("BOT frame %d: ENEMIES NEAR: %d holding, nearest %s#%d at %.0f m (alt %.0f)\n", this->bot_frame,
                   holding, nearest != nullptr ? nearest->actor_name.c_str() : "none",
                   nearest != nullptr ? nearest->actor_id : -1, nearest_d,
                   nearest != nullptr ? nearest->plane->y : 0.0f);
        }
        // (sending the AI at the nearest one with DESTROY TARGET was tried: 8A and 12B fought on all the same, and
        // 1A / 2A lost a third of their score, the kills falling to others; the wander order fights on)
        if (this->bot_state != BotState::Fight) {
            this->bot_state = BotState::Fight;
            this->botTakeJet(OP_PACIFY_TARGET, 0, "fight: ENEMIES NEAR");
        }
        return;
    }
    if (reason == "STAY ON TARGET") {
        // keep the target until it is destroyed (the nearest one changes as the jet flies its attack run)
        SCMissionActors *target = this->bot_strike_target;
        if (this->bot_state != BotState::Strike || target == nullptr || target->is_destroyed || target->object == nullptr ||
            !target->object->alive) {
            if (target != nullptr && target->is_destroyed) {
                printf("BOT frame %d: target %s#%d destroyed\n", this->bot_frame, target->actor_name.c_str(),
                       target->actor_id);
            }
            target = this->botGroundTarget();
        }
        if (target == nullptr) {
            // nothing to hit near the jet or the nav point (its area not reached yet, or all destroyed): the stores
            // keep the autopilot off, so the AI flies the route itself, nav point after nav point (each one moves on
            // once flown past)
            if (this->bot_state != BotState::Transit || this->bot_transit_nav != this->nav_point_id) {
                uint8_t spot_index = 0xFF;
                auto &spots = m->mission->mission_data.spots;
                for (size_t i = 0; wp != nullptr && i < spots.size(); i++) {
                    if (spots[i] == wp->spot) {
                        spot_index = (uint8_t) i;
                    }
                }
                this->bot_state = BotState::Transit;
                this->bot_transit_nav = this->nav_point_id;
                std::string what = "STAY ON TARGET, nothing to hit: attack the area of nav " + std::to_string(this->nav_point_id);
                if (spot_index != 0xFF) {
                    // ATTACK AREA (ACh): to the nav point, patrolling around it and fighting what comes up there.
                    // Not FLY TO WP (A5h): with no speed spot its course vector is (0, 0, 0) and the pilot's
                    // autopilot (sub_49C2E) divides by its length, which put the jet at NaN
                    this->botTakeJet(OP_SET_OBJ_ATTACK_AREA, spot_index, what.c_str());
                } else {
                    this->botTakeJet(OP_PACIFY_TARGET, 0, what.c_str());
                }
            }
            return;
        }
        if (this->bot_state != BotState::Strike || target != this->bot_strike_target) {
            this->bot_state = BotState::Strike;
            this->bot_strike_target = target;
            this->bot_strike_since = this->bot_frame;
            // actors without a name in the mission are "NULL": their object's file says what they are
            std::string what = "strike " + target->actor_name + "#" + std::to_string(target->actor_id);
            if (target->object->entity != nullptr) {
                what += " " + target->object->entity->name;
            }
            this->botTakeJet(OP_SET_OBJ_DESTROY_TARGET, (uint8_t) target->actor_id, what.c_str());
        }
        return;
    }
    // ALREADY NEAR and the rest: say it once a second; the nav point moves on by itself once flown past
    printf("BOT frame %d: autopilot refused: %s\n", this->bot_frame, why);
}

bool DebugStrike::spotCombo(const char *label, uint8_t &spot, bool allow_none) {
    std::vector<SPOT *> &spots = this->current_mission->mission->mission_data.spots;
    std::string preview = spot < spots.size() ? "Spot " + std::to_string(spots[spot]->id) : "aucun";
    bool changed = false;
    if (ImGui::BeginCombo(label, preview.c_str(), 0)) {
        if (allow_none && ImGui::Selectable("aucun", spot >= spots.size())) {
            spot = 0xFF;
            changed = true;
        }
        for (size_t i = 0; i < spots.size(); i++) {
            std::string name = "Spot " + std::to_string(spots[i]->id) + " (" + std::to_string((int) spots[i]->position.x) + ", " +
                               std::to_string((int) spots[i]->position.y) + ", " + std::to_string((int) spots[i]->position.z) + ")";
            if (ImGui::Selectable(name.c_str(), spot == i)) {
                spot = (uint8_t) i;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}
bool DebugStrike::actorCombo(const char *label, uint8_t &actor_id) {
    std::string preview = "aucun";
    for (auto actor : this->current_mission->actors) {
        if (actor->actor_id == actor_id) {
            preview = actor->actor_name + " [" + std::to_string(actor->actor_id) + "]";
        }
    }
    bool changed = false;
    if (ImGui::BeginCombo(label, preview.c_str(), 0)) {
        for (auto actor : this->current_mission->actors) {
            if (actor == this->current_mission->player || actor->is_destroyed || actor->object == nullptr) {
                continue;
            }
            std::string name = actor->actor_name + " [" + std::to_string(actor->actor_id) + "]";
            if (ImGui::Selectable(name.c_str(), actor->actor_id == actor_id)) {
                actor_id = (uint8_t) actor->actor_id;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}
void DebugStrike::playerAIOrders() {
    static const prog_op orders[] = {
        OP_SET_OBJ_TAKE_OFF,
        OP_SET_OBJ_LAND,
        OP_SET_OBJ_FLY_TO_WP,
        OP_SET_OBJ_DESTROY_TARGET,
        OP_SET_OBJ_DEFEND_TARGET,
        OP_SET_OBJ_DEFEND_AREA,
        OP_SET_OBJ_FOLLOW_ALLY,
        OP_PACIFY_TARGET,
    };
    static const char *order_names[] = {
        "Decoller",
        "Atterrir",
        "Aller au waypoint",
        "Detruire la cible",
        "Defendre la cible",
        "Defendre la zone",
        "Suivre un allie",
        "Errance (0xBE)",
    };
    static int order_index = 3;
    static uint8_t spot_a = 0;
    static uint8_t spot_b = 0xFF;
    static uint8_t actor_arg = 0;
    SCMissionActors *player = this->current_mission->player;
    if (ImGui::BeginCombo("Ordre", order_names[order_index], 0)) {
        for (int i = 0; i < IM_ARRAYSIZE(order_names); i++) {
            if (ImGui::Selectable(order_names[i], i == order_index)) {
                order_index = i;
            }
        }
        ImGui::EndCombo();
    }
    prog_op command = orders[order_index];
    uint8_t arg = 0;
    uint8_t arg2 = 0xFF;
    switch (command) {
    case OP_SET_OBJ_LAND:
        this->spotCombo("Spot d'approche", spot_a, false);
        this->spotCombo("Spot de toucher", spot_b, true);
        arg = spot_a;
        arg2 = spot_b;
        break;
    case OP_SET_OBJ_FLY_TO_WP:
        this->spotCombo("Point", spot_a, false);
        this->spotCombo("Vitesse", spot_b, true);
        arg = spot_a;
        arg2 = spot_b;
        break;
    case OP_SET_OBJ_DEFEND_AREA:
        this->spotCombo("Centre", spot_a, false);
        arg = spot_a;
        break;
    case OP_SET_OBJ_DESTROY_TARGET:
    case OP_SET_OBJ_DEFEND_TARGET:
    case OP_SET_OBJ_FOLLOW_ALLY:
        this->actorCombo("Acteur", actor_arg);
        ImGui::SameLine();
        if (ImGui::Button("Cible radar") && this->target != nullptr) {
            actor_arg = (uint8_t) this->target->actor_id;
        }
        arg = actor_arg;
        break;
    default:
        break;
    }
    if (ImGui::Button("Donner l'ordre")) {
        this->giveDebugOrder(command, arg, arg2);
    }
    ImGui::Text("Ordre : %s arg %d arg2 %d, termine %d, verrouille %d", prog_op_names[this->debug_order_command].c_str(), this->debug_order_arg,
                this->debug_order_arg2, this->debug_order_executed, player->brain->objective_locked);
}
static std::string actorLabel(SCMissionActors *actor) {
    if (actor == nullptr) {
        return "aucun";
    }
    return actor->actor_name + " [" + std::to_string(actor->actor_id) + "]";
}
static void vectorText(const char *label, Vector3D v) {
    ImGui::Text("%s (%.0f, %.0f, %.0f)", label, v.x, v.y, v.z);
}
// AI_ManeuverTournament : scores de chaque candidat, etat de manoeuvre et contexte de combat preserves
void DebugStrike::evaluateTournament() {
    SCAIBrain *brain = this->current_mission->player->brain;
    static const int fixed_ids[8] = {
        20,
        14,
        15,
        16,
        21,
        7,
        19,
        4,
    };
    std::vector<int> ids;
    std::vector<int> weights;
    for (int i = 0; i < 8; i++) {
        ids.push_back(fixed_ids[i]);
        weights.push_back(0);
    }
    for (auto &entry : this->current_mission->player->profile->ai.mvrs) {
        bool fixed = false;
        for (int i = 0; i < 8; i++) {
            if (ids[i] == entry.node_id) {
                weights[i] = entry.value;
                fixed = true;
            }
        }
        if (!fixed && ids.size() < 25) {
            ids.push_back(entry.node_id);
            weights.push_back(entry.value);
        }
    }
    ManeuverState saved_maneuver = brain->maneuver;
    CombatContext saved_ctx = brain->ctx;
    this->tournament_scores.clear();
    for (size_t i = 0; i < ids.size(); i++) {
        brain->maneuver.phase_hint = 0;
        brain->maneuver.bits = 0;
        int score = brain->scoreManeuver(ids[i], brain->air_target);
        this->tournament_scores.push_back(std::make_tuple(ids[i], score, weights[i]));
    }
    brain->maneuver = saved_maneuver;
    brain->ctx = saved_ctx;
}
// manoeuvres traitees par tickManeuver (ID21 est la navigation, hors tournoi direct)
static const int test_maneuver_ids[] = {
    1,
    2,
    3,
    4,
    5,
    6,
    7,
    13,
    14,
    15,
    16,
    19,
};
// geometrie vers la cible de manoeuvre, recalculee a chaque image (pas le contexte du cerveau, qui ne bouge qu'au tick)
void DebugStrike::targetGeometry() {
    SCMissionActors *test_target = this->testManeuverTarget();
    if (test_target == nullptr) {
        ImGui::TextDisabled("Pas de cible de manoeuvre");
        return;
    }
    Vector3D target_position = test_target->plane != nullptr ? test_target->plane->position : test_target->object->position;
    Vector3D delta = target_position - this->player_plane->position;
    float distance = delta.Length();
    float horizontal = sqrtf(delta.x * delta.x + delta.z * delta.z);
    float nose = this->player_plane->forward.AngleBetween(delta);
    float heading = signed180(this->player_plane->forward.Azimuth() - delta.Azimuth());
    ImVec4 ok_color(0.3f, 0.8f, 0.3f, 1.0f);
    ImVec4 ko_color(0.9f, 0.4f, 0.3f, 1.0f);
    ImGui::Text("Distance %.0f m (horizontale %.0f m)", distance, horizontal);
    ImGui::SameLine();
    ImGui::TextColored(distance >= 17700.0f ? ok_color : ko_color, distance >= 17700.0f ? "[> 17 700 : ID 13 possible]" : "[< 17 700 : ID 13 s'arrete]");
    ImGui::SameLine();
    ImGui::TextColored(distance < 1800.0f ? ok_color : ko_color, distance < 1800.0f ? "[< 1800 : recalage de visee]" : "[> 1800]");
    ImGui::Text("Angle nez %.1f deg, ecart de cap %.1f deg, elevation %.1f deg, altitude relative %.0f m", nose, heading, delta.Elevation(), delta.y);
    if (test_target->plane != nullptr) {
        JDYN *jdyn = this->player_plane->object->entity->jdyn;
        ImGui::Text("Vitesse cible %.0f, ma vitesse indiquee %.0f (croisiere %d, mini %d)", test_target->plane->worldVelocity().Length(),
                    this->player_plane->indicatedAirspeed(), jdyn->ai_speed_cruise, jdyn->ai_speed_min);
    }
}
SCMissionActors *DebugStrike::testManeuverTarget() {
    for (auto actor : this->current_mission->actors) {
        if (actor->actor_id == this->test_maneuver_target && !actor->is_destroyed) {
            return actor;
        }
    }
    return nullptr;
}
// tick du mode test : minuterie et reflexes comme AI_TopLevelThink, puis uniquement la manoeuvre testee (ni GOAL ni ordre)
void DebugStrike::maneuverTestTick() {
    SCMissionActors *player = this->current_mission->player;
    SCAIBrain *brain = player->brain;
    SCMissionActors *test_target = this->testManeuverTarget();
    player->pilot->ClearGuidance();
    brain->selector_ran = false;
    brain->updateTimers();
    brain->air_target = test_target;
    bool reacted = false;
    if (this->maneuver_test_reflexes && !this->player_plane->on_ground) {
        reacted = !brain->behaviorRunning() && brain->runReflexes();
        if (!reacted && brain->reaction_level <= REACT_COLLISION) {
            reacted = brain->scanCollisionThreats();
        }
    }
    if (!reacted) {
        if (brain->behaviorRunning()) {
            brain->tickBehavior();
        } else if (this->maneuver_test_policy == 0) {
            int id = test_maneuver_ids[this->test_maneuver_index];
            brain->maneuver.phase_hint = 0;
            brain->maneuver.bits = 0;
            if (test_target != nullptr) {
                brain->scoreManeuver(id, test_target);
            }
            brain->applyManeuver(id, test_target, REACT_NONE);
            this->maneuver_test_runs++;
            brain->tickManeuver();
        } else if (this->maneuver_test_policy == 1 && test_target != nullptr) {
            if (brain->runTournament()) {
                this->maneuver_test_runs++;
            }
        } else {
            brain->wander();
        }
    }
    brain->just_hit = false;
    brain->escort_leader_free = false;
}
// banc de manoeuvre : le tick de la manoeuvre seul, sans score, tournoi, reflexes ni GOAL
void DebugStrike::benchStart() {
    this->maneuver_test = false;
    this->current_mission->player->pilot->throttle = (float) this->player_plane->GetThrottle();
    this->current_mission->player->brain->abandonBehavior();
    this->benchSituation();
    this->benchApply();
    SCAIBrain *brain = this->current_mission->player->brain;
    this->bench_active = true;
    this->bench_runs = 1;
    this->bench_time = 0.0f;
    this->bench_run_start = 0.0f;
    this->bench_last_phase = brain->maneuver.phase;
    this->bench_last_bits = brain->maneuver.bits;
    this->bench_next_sample = 0.5f;
    this->bench_trace.clear();
    std::string start_label = "depart, situation " + std::to_string(this->bench_situation) + ", ordre " + prog_op_names[this->debug_order_command] + " " +
                              std::to_string(this->debug_order_arg);
    this->benchRecord(start_label.c_str());
}
void DebugStrike::benchSituation() {
    SCMissionActors *player = this->current_mission->player;
    printf("BANC situation %d : player_plane %p, acteur %p, pilote %p\n", this->bench_situation, (void *) this->player_plane, (void *) player->plane,
           (void *) player->pilot->plane);
    if (this->bench_situation == 0) {
        return;
    }
    SCPlane *plane = this->player_plane;
    player->pilot->disengageAutopilot();
    plane->kinematic_mode = false;
    JDYN *jdyn = plane->object->entity->jdyn;
    float pitch = 0.0f;
    float speed = (float) jdyn->ai_speed_min;
    if (this->bench_situation == 1) {
        pitch = -10.0f;
        speed = (float) jdyn->ai_speed_cruise;
        plane->y = plane->groundlevel + 150.0f;
    } else if (this->bench_situation == 2) {
        pitch = 45.0f;
    }
    Vector3D level(plane->forward.x, 0.0f, plane->forward.z);
    level.Normalize();
    float cos_pitch = cosf(degreeToRad(pitch));
    Vector3D nose(level.x * cos_pitch, sinf(degreeToRad(pitch)), level.z * cos_pitch);
    plane->pitch = pitch * 10.0f;
    plane->roll = 0.0f;
    plane->forward = nose;
    plane->velocity = nose * speed;
    plane->pitch_speed = 0.0f;
    plane->yaw_speed = 0.0f;
    plane->roll_speed = 0.0f;
}
void DebugStrike::benchApply() {
    SCAIBrain *brain = this->current_mission->player->brain;
    int id = test_maneuver_ids[this->test_maneuver_index];
    SCMissionActors *bench_target = this->testManeuverTarget();
    brain->maneuver.bits = 0;
    brain->maneuver.phase_hint = 3;
    if (this->bench_use_score && bench_target != nullptr) {
        // effets du score seulement (bits, point memorise, phase de depart), resultat ignore
        brain->scoreManeuver(id, bench_target);
    }
    if (this->bench_start_phase > 0) {
        brain->maneuver.phase_hint = this->bench_start_phase;
    }
    brain->applyManeuver(id, bench_target, REACT_NONE);
    if (this->bench_start_phase > 0) {
        brain->maneuver.phase = this->bench_start_phase;
    }
}
void DebugStrike::benchTick() {
    SCMissionActors *player = this->current_mission->player;
    SCAIBrain *brain = player->brain;
    this->bench_time += SCAIBrain::TICK_DURATION;
    player->pilot->ClearGuidance();
    brain->selector_ran = false;
    int last_phase = brain->maneuver.phase;
    brain->tickManeuver();
    if (brain->maneuver.id == 0) {
        std::string reason = "fin : ";
        if (brain->maneuver.end_reason[0] != '\0') {
            reason += brain->maneuver.end_reason;
        } else {
            reason += brain->maneuver.timer <= 0.0f ? "minuteur" : "phase " + std::to_string(last_phase);
        }
        reason += ", ordre " + prog_op_names[player->current_command];
        this->benchRecord(reason.c_str());
        if (!this->bench_repeat) {
            this->bench_active = false;
            return;
        }
        if (this->bench_time - this->bench_run_start < 1.5f * SCAIBrain::TICK_DURATION) {
            this->benchRecord("relance arretee : fin immediate");
            this->bench_active = false;
            return;
        }
        // comme le tournoi qui reprend le meme gagnant : nouvelle application, sans les autres candidats
        this->benchApply();
        this->bench_runs++;
        this->bench_run_start = this->bench_time;
        this->bench_last_phase = brain->maneuver.phase;
        this->bench_last_bits = brain->maneuver.bits;
        std::string relaunch = "relance " + std::to_string(this->bench_runs);
        this->benchRecord(relaunch.c_str());
        return;
    }
    if (brain->maneuver.phase != this->bench_last_phase) {
        this->bench_last_phase = brain->maneuver.phase;
        this->bench_last_bits = brain->maneuver.bits;
        this->benchRecord("phase");
    } else if (brain->maneuver.bits != this->bench_last_bits) {
        this->bench_last_bits = brain->maneuver.bits;
        this->benchRecord("bits");
    } else if (this->bench_time >= this->bench_next_sample) {
        this->benchRecord("");
    } else {
        return;
    }
    while (this->bench_next_sample <= this->bench_time) {
        this->bench_next_sample += 0.5f;
    }
}
void DebugStrike::benchRecord(const char *label) {
    SCMissionActors *player = this->current_mission->player;
    SCAIBrain *brain = player->brain;
    char line[320];
    snprintf(line, sizeof(line),
             "t=%6.2f s  %-60s ID %d phase %d bits %02X  assiette %5.0f  incl %5.0f  vit %5.0f  gaz %3d  minuteur %5.1f  alt %6.0f  d %6.0f  nez %4.0f",
             this->bench_time, label, test_maneuver_ids[this->test_maneuver_index], brain->maneuver.phase, brain->maneuver.bits,
             player->pilot->NosePitch(), player->pilot->BankAngle(), this->player_plane->indicatedAirspeed(), this->player_plane->GetThrottle(),
             brain->maneuver.timer, this->player_plane->y, brain->ctx.dist, brain->ctx.nose_angle);
    std::string full = line;
    SCPilot *pilot = player->pilot;
    char guidance[160];
    snprintf(guidance, sizeof(guidance), "  | h %6.2f v %6.2f r %7.1f t %6.2f s %5.2f  manche roulis %6.2f tangage %6.2f", pilot->guidance_log_h,
             pilot->guidance_log_v, pilot->guidance_log_r, pilot->guidance_log_t, pilot->guidance_log_s, pilot->roll_stick, pilot->pitch_stick);
    full += guidance;
    SCJetpPlane *jetp = dynamic_cast<SCJetpPlane *>(this->player_plane);
    if (jetp != nullptr) {
        Vector3D velocity = jetp->worldVelocity();
        char flight[160];
        snprintf(flight, sizeof(flight), "  | pente %6.2f alpha %6.2f consigne %6.2f vtang %7.2f", velocity.Elevation(), jetp->alpha_deg, jetp->alpha_command_deg,
                 jetp->pitch_speed);
        full += flight;
    }
    this->bench_trace.push_back(full);
    printf("BANC %s\n", full.c_str());
}
void DebugStrike::benchConfig() {
    static const char *phase_names[] = {
        "auto (application)",
        "1",
        "2",
        "3",
        "4",
        "5",
        "6",
        "7",
        "8",
    };
    static const char *situation_names[] = {
        "actuelle",
        "pres du sol, en descente (ID 14)",
        "nez haut, lent (ID 15)",
        "lent, a plat (ID 16)",
    };
    SCAIBrain *brain = this->current_mission->player->brain;
    if (!ImGui::CollapsingHeader("Banc de manoeuvre", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }
    ImGui::TextWrapped("Execute seulement le tick de la manoeuvre choisie ci-dessus : ni score, ni tournoi, ni reflexes, ni GOAL. Cible facultative.");
    ImGui::PushItemWidth(160.0f);
    ImGui::Combo("Phase de depart", &this->bench_start_phase, phase_names, IM_ARRAYSIZE(phase_names));
    ImGui::PopItemWidth();
    ImGui::Text("Situation de depart :");
    for (int i = 0; i < IM_ARRAYSIZE(situation_names); i++) {
        ImGui::SameLine();
        ImGui::RadioButton(situation_names[i], &this->bench_situation, i);
    }
    ImGui::SameLine();
    ImGui::Checkbox("Preparer avec le score", &this->bench_use_score);
    ImGui::SameLine();
    ImGui::Checkbox("Relancer a la fin", &this->bench_repeat);
    if (!this->bench_active) {
        if (ImGui::Button("Executer")) {
            this->benchStart();
        }
    } else {
        if (ImGui::Button("Arreter")) {
            brain->endManeuver(false);
            brain->maneuver.end_reason = "arret manuel";
            this->benchRecord("arret manuel");
            this->bench_active = false;
        }
        ImGui::SameLine();
        ImGui::Text("en cours : ID %d, phase %d, minuteur %.1f, t = %.1f s", brain->maneuver.id, brain->maneuver.phase, brain->maneuver.timer, this->bench_time);
    }
    if (!this->bench_trace.empty()) {
        ImGui::SameLine();
        if (ImGui::Button("Copier la trace")) {
            std::string all;
            for (auto &line : this->bench_trace) {
                all += line + "\n";
            }
            ImGui::SetClipboardText(all.c_str());
        }
        ImGui::BeginChild("Trace du banc", ImVec2(0, 160), true, ImGuiWindowFlags_HorizontalScrollbar);
        for (auto &line : this->bench_trace) {
            ImGui::TextUnformatted(line.c_str());
        }
        ImGui::EndChild();
    }
}
void DebugStrike::maneuverTestConfig() {
    SCAIBrain *brain = this->current_mission->player->brain;
    if (!ImGui::CollapsingHeader("Mode test MVRS", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }
    if (ImGui::Checkbox("Mode test actif", &this->maneuver_test)) {
        this->bench_active = false;
        brain->abandonBehavior();
        this->maneuver_test_runs = 0;
        if (!this->maneuver_test) {
            brain->air_target = nullptr;
        }
    }
    ImGui::SameLine();
    ImGui::Checkbox("Reflexes (decrochage, sol, collision)", &this->maneuver_test_reflexes);
    ImGui::RadioButton("Repeter la manoeuvre choisie", &this->maneuver_test_policy, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Tournoi MVRS", &this->maneuver_test_policy, 1);
    ImGui::SameLine();
    ImGui::RadioButton("Une fois puis errance", &this->maneuver_test_policy, 2);
    if (this->maneuver_test_policy == 2) {
        ImGui::SameLine();
        if (ImGui::Button("Lancer") && this->maneuver_test) {
            int id = test_maneuver_ids[this->test_maneuver_index];
            SCMissionActors *test_target = this->testManeuverTarget();
            brain->abandonBehavior();
            brain->maneuver.phase_hint = 0;
            brain->maneuver.bits = 0;
            if (test_target != nullptr) {
                brain->scoreManeuver(id, test_target);
            }
            brain->applyManeuver(id, test_target, REACT_NONE);
            this->maneuver_test_runs++;
        }
    }
    ImGui::Text("Executions %d, manoeuvre en cours ID %d, derniere terminee %d", this->maneuver_test_runs, brain->maneuver.id,
                brain->last_finished_behavior);
    if (this->maneuver_test_policy == 1 && this->testManeuverTarget() == nullptr) {
        ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Le tournoi demande une cible");
    }
}
void DebugStrike::playerAIControls() {
    SCAIBrain *brain = this->current_mission->player->brain;
    std::string maneuver_preview = "ID " + std::to_string(test_maneuver_ids[this->test_maneuver_index]);
    if (ImGui::BeginCombo("Manoeuvre", maneuver_preview.c_str(), 0)) {
        for (int i = 0; i < IM_ARRAYSIZE(test_maneuver_ids); i++) {
            std::string name = "ID " + std::to_string(test_maneuver_ids[i]);
            if (ImGui::Selectable(name.c_str(), i == this->test_maneuver_index)) {
                this->test_maneuver_index = i;
            }
        }
        ImGui::EndCombo();
    }
    this->actorCombo("Cible de manoeuvre", this->test_maneuver_target);
    ImGui::SameLine();
    if (ImGui::Button("Cible radar##manoeuvre") && this->target != nullptr) {
        this->test_maneuver_target = (uint8_t) this->target->actor_id;
    }
    ImGui::SameLine();
    if (ImGui::Button("Sans cible")) {
        this->test_maneuver_target = 0xFF;
    }
    this->targetGeometry();
    this->benchConfig();
    this->maneuverTestConfig();
    if (!ImGui::CollapsingHeader("Forcage")) {
        return;
    }
    SCMissionActors *chosen = this->testManeuverTarget();
    if (chosen == nullptr) {
        chosen = brain->air_target;
    }
    ImGui::Text("Cible utilisee : %s", actorLabel(chosen).c_str());
    if (ImGui::Button("Forcer la manoeuvre") && chosen != nullptr) {
        // comme AI_ManeuverTournament : le score prepare phase_hint, bits et point, puis la manoeuvre est appliquee
        brain->abandonBehavior();
        brain->maneuver.phase_hint = 0;
        brain->maneuver.bits = 0;
        brain->scoreManeuver(test_maneuver_ids[this->test_maneuver_index], chosen);
        brain->applyManeuver(test_maneuver_ids[this->test_maneuver_index], chosen, REACT_NONE);
    }
    ImGui::SameLine();
    if (ImGui::Button("Finir la manoeuvre")) {
        brain->endManeuver(false);
    }
    ImGui::SameLine();
    if (ImGui::Button("Abandonner le comportement")) {
        brain->abandonBehavior();
    }
    if (ImGui::Button("Prendre comme cible air") && chosen != nullptr) {
        brain->air_target = chosen;
    }
    ImGui::SameLine();
    if (ImGui::Button("Effacer la cible air")) {
        brain->air_target = nullptr;
    }
    ImGui::SameLine();
    if (ImGui::Button("Deverrouiller l'ordre")) {
        brain->objective_locked = false;
    }
    if (ImGui::Button("Evaluer le tournoi (cible air)") && brain->air_target != nullptr) {
        this->evaluateTournament();
    }
    if (!this->tournament_scores.empty() && ImGui::BeginTable("Tournoi", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("ID");
        ImGui::TableSetupColumn("Score");
        ImGui::TableSetupColumn("Poids MVRS");
        ImGui::TableSetupColumn("Total (+/-1 aleatoire)");
        ImGui::TableHeadersRow();
        for (auto &entry : this->tournament_scores) {
            int id = std::get<0>(entry);
            int score = std::get<1>(entry);
            int weight = std::get<2>(entry);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%d", id);
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%d", score);
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%d", weight);
            ImGui::TableSetColumnIndex(3);
            if (score == 0) {
                ImGui::Text("exclu");
            } else {
                ImGui::Text("%d", score + weight);
            }
        }
        ImGui::EndTable();
    }
}
void DebugStrike::brainState(SCMissionActors *actor) {
    static const char *reaction_names[] = {
        "aucune",
        "engage",
        "missile",
        "collision",
        "evitement sol",
        "sortie de decrochage",
    };
    static const char *behavior_names[] = {
        "manoeuvre",
        "navigation",
        "attaque sol",
        "decollage",
        "atterrissage",
    };
    static const char *ground_op_names[] = {
        "aucune",
        "decollage",
        "atterrissage",
    };
    SCMissionActors *player = actor;
    SCAIBrain *brain = player->brain;
    SCPilot *pilot = player->pilot;
    if (ImGui::CollapsingHeader("Ordre et decision", ImGuiTreeNodeFlags_DefaultOpen)) {
        auto order = prog_op_names.find(player->current_command);
        ImGui::Text("Ordre %s, arg %d, arg2 %d, termine %d, verrouille %d", order != prog_op_names.end() ? order->second.c_str() : "?",
                    player->current_command_arg, player->current_command_arg2, player->current_command_executed, brain->objective_locked);
        ImGui::Text("Cible de mission %s, objet de navigation %s", actorLabel(player->target).c_str(), actorLabel(brain->nav.reference).c_str());
        ImGui::TextWrapped("Decision du dernier tick : %s", brain->decision);
    }
    if (ImGui::CollapsingHeader("Etat du cerveau", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("Reaction %s (%d), moral %d, qualite de tir %d", brain->reaction_level < 6 ? reaction_names[brain->reaction_level] : "?",
                    brain->reaction_level, brain->morale, brain->fire_solution_quality);
        ImGui::Text("Cible air %s", actorLabel(brain->air_target).c_str());
        ImGui::Text("Cible sol %s", actorLabel(brain->ground_target).c_str());
        ImGui::Text("Cible de mission %s, engagee %s, annoncee %s", actorLabel(player->target).c_str(), actorLabel(brain->engage_target).c_str(),
                    actorLabel(brain->announced_target).c_str());
        ImGui::Text("Missile menacant %p, alerte %d", (void *) brain->missile_threat, brain->threat_alerted);
        ImGui::Text("Touche %d par %s", brain->just_hit, actorLabel(brain->last_attacker).c_str());
        ImGui::Text("Masque d'armes 0x%04X, attaque sol %d", brain->weapon_mask, brain->ground_attack_active);
        ImGui::Text("Ordre verrouille %d, selecteur passe %d, leader libre %d", brain->objective_locked, brain->selector_ran, brain->escort_leader_free);
        ImGui::Text("Candidats air %d, sol %d, missiles %d", brain->last_air_candidates, brain->last_ground_candidates, brain->last_missile_candidates);
        ImGui::Text("Ciblage : horloge %.2f, masque %d, fenetre lente %d, rapide %d", brain->retarget.clock, brain->retarget.mask, brain->retarget.slow_fired,
                    brain->retarget.fast_fired);
    }
    if (ImGui::CollapsingHeader("Comportements")) {
        std::string stack = "";
        for (auto kind : brain->behaviors) {
            stack += std::string(kind < 5 ? behavior_names[kind] : "?") + " > ";
        }
        ImGui::Text("Pile : %s", stack.empty() ? "vide" : stack.c_str());
        ImGui::Text("Dernier comportement termine : %d", brain->last_finished_behavior);
    }
    if (ImGui::CollapsingHeader("Manoeuvre")) {
        ImGui::Text("ID %d, cible %s, niveau %d", brain->maneuver.id, actorLabel(brain->maneuver.target).c_str(), brain->maneuver.level);
        ImGui::Text("Minuterie %.2f, phase %d (indice %d), segments %d, cote %d, bits 0x%02X", brain->maneuver.timer, brain->maneuver.phase,
                    brain->maneuver.phase_hint, brain->maneuver.segments, brain->maneuver.side, brain->maneuver.bits);
        vectorText("Point", brain->maneuver.point);
        vectorText("Segment", brain->maneuver.segment);
        ImGui::Text("Minuterie du segment %.2f, cap initial %.1f, aspect poursuite %.1f", brain->maneuver.segment_timer, brain->maneuver.start_heading,
                    brain->maneuver.pursuit_aspect);
        std::string uses = "";
        for (int i = 0; i < 32; i++) {
            if (brain->maneuver.uses[i] > 0) {
                uses += "ID" + std::to_string(i) + "x" + std::to_string(brain->maneuver.uses[i]) + " ";
            }
        }
        ImGui::Text("Utilisations : %s", uses.c_str());
    }
    if (ImGui::CollapsingHeader("Contexte de combat")) {
        CombatContext &ctx = brain->ctx;
        ImGui::Text("Cible %s, avion %d", actorLabel(ctx.target).c_str(), ctx.aircraft);
        ImGui::Text("Vitesse %.0f, croisiere %.0f, mini %.0f, IAS %.0f", ctx.my_speed, ctx.cruise, ctx.min_speed, ctx.ias);
        vectorText("D", ctx.D);
        vectorText("Position relative future", ctx.future_rel);
        ImGui::Text("Distance %.0f, angle nez %.1f, angle futur %.1f, angle vitesse cible %.1f", ctx.dist, ctx.nose_angle, ctx.future_angle,
                    ctx.target_vel_angle);
        ImGui::Text("Aspect %.1f, vitesse cible %.0f, cote %.1f, derriere %d, face a face %d", ctx.aspect, ctx.target_speed, ctx.side, ctx.behind,
                    ctx.head_on);
    }
    if (ImGui::CollapsingHeader("Tir")) {
        ImGui::Text("Rafale restante %d, derniere arme %d, dernier tir a %d s", brain->burst_remaining, brain->last_fired_weapon, brain->last_fire_second);
        ImGui::Text("Objet suivi par le point d'emport %s", actorLabel(brain->station_tracked).c_str());
        ImGui::Text("Missile signale %p", (void *) brain->complained_missile);
    }
    if (ImGui::CollapsingHeader("Navigation")) {
        ImGui::Text("Reference %s", actorLabel(brain->nav.reference).c_str());
        vectorText("Centre", brain->nav.center);
        ImGui::Text("Rayon %.0f, altitude %.0f, vitesse %.0f", brain->nav.radius, brain->nav.altitude, brain->nav.speed);
        vectorText("Point", brain->nav.point);
        vectorText("Vitesse voulue", brain->nav.velocity);
        ImGui::Text("Minuterie %.2f, atteint %d", brain->nav.timer, brain->nav.reached);
    }
    if (ImGui::CollapsingHeader("Attaque sol")) {
        ImGui::Text("Cible %s, phase %d, arme %s", actorLabel(brain->ground.target).c_str(), brain->ground.phase,
                    brain->ground.weapon != nullptr ? brain->ground.weapon->name.c_str() : "aucune");
        ImGui::Text("Largue %p, attente %d, temps phase 3 %.2f", (void *) brain->ground.released, brain->ground.release_wait, brain->ground.phase3_time);
        vectorText("Point d'autopilote", brain->ground.autopilot_target);
    }
    if (ImGui::CollapsingHeader("Decollage / atterrissage")) {
        GroundOpsState &ops = brain->ground_ops;
        ImGui::Text("Operation %s, phase %d, temps %.2f, manche %.1f", ops.kind < 3 ? ground_op_names[ops.kind] : "?", ops.phase, ops.time, ops.stick);
        vectorText("Axe", ops.axis);
        vectorText("Origine", ops.origin);
        vectorText("Point de toucher", ops.landing_target);
        vectorText("Direction d'approche", ops.landing_dir);
        ImGui::Text("Vitesse %.0f, duree %.2f, assiette %.1f, compteur %d, palier %d, termine %d", ops.landing_speed, ops.landing_duration, ops.landing_pitch,
                    ops.landing_counter, ops.landing_leveled, ops.landing_done);
    }
    if (ImGui::CollapsingHeader("Formation")) {
        ImGui::Text("Leader %s (arg %d), etat %d, active %d, historique %d, index %d, horloge %.2f", actorLabel(brain->formation.leader).c_str(),
                    brain->formation.leader_arg, brain->formation.leader_state, brain->formation.active, brain->formation.history_ready, brain->formation.index,
                    brain->formation.clock);
        vectorText("Poste", player->follow_slot);
    }
    if (ImGui::CollapsingHeader("Moral")) {
        ImGui::Text("Discipline %d (minuterie %.2f), minuterie %.2f, mutinerie %d, fuite %d", brain->mood.disciplined, brain->mood.discipline_timer,
                    brain->mood.timer, brain->mood.mutiny, brain->mood.fleeing);
        vectorText("Destination", brain->mood.destination);
        vectorText("Base", brain->mood.home);
        ImGui::Text("Ennemis vivants %d, pertes %d, ennemis actifs %d", brain->mood.enemies_alive, brain->mood.own_losses, brain->mood.enemies_active);
    }
    if (ImGui::CollapsingHeader("Pilote")) {
        ImGui::Text("Autopilote %d, atteint %d, operations au sol %d", pilot->autopilotActive(), pilot->autopilotReached(), pilot->GroundOpsActive());
        ImGui::Text("Inclinaison %.1f, assiette %.1f, manche roulis %.1f", pilot->BankAngle(), pilot->NosePitch(), pilot->RollStickValue());
        ImGui::Text("Mode attitude %d : erreur cap %.1f, tangage %.1f, zone morte %.1f", pilot->attitude_mode, pilot->attitude_heading_error,
                    pilot->attitude_pitch_error, pilot->attitude_deadband);
        ImGui::Text("Manche %d %d, gaz %d, cinematique %d", player->plane->control_stick_x, player->plane->control_stick_y,
                    player->plane->GetThrottle(), player->plane->kinematicMode());
    }
}
// vue d'ensemble des cerveaux IA : une ligne par acteur, detail du cerveau de la ligne choisie
void DebugStrike::aiOverview() {
    static const char *reaction_names[] = {
        "-",
        "engage",
        "missile",
        "collision",
        "sol",
        "decrochage",
    };
    static int selected_id = -1;
    static bool active_only = true;
    ImGui::Checkbox("Acteurs actifs seulement", &active_only);
    ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable;
    if (ImGui::BeginTable("Cerveaux IA", 9, flags, ImVec2(0, 260))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Acteur");
        ImGui::TableSetupColumn("Camp");
        ImGui::TableSetupColumn("Ordre");
        ImGui::TableSetupColumn("Reaction");
        ImGui::TableSetupColumn("Comportement");
        ImGui::TableSetupColumn("Cible air");
        ImGui::TableSetupColumn("Vitesse / alt");
        ImGui::TableSetupColumn("Gaz");
        ImGui::TableSetupColumn("Decision");
        ImGui::TableHeadersRow();
        for (auto actor : this->current_mission->actors) {
            if (actor->brain == nullptr || actor->plane == nullptr || actor->pilot == nullptr) {
                continue;
            }
            if (active_only && !actor->is_active && actor != this->current_mission->player) {
                continue;
            }
            SCAIBrain *brain = actor->brain;
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            std::string label = actorLabel(actor) + (actor->is_destroyed ? " (detruit)" : "");
            if (ImGui::Selectable(label.c_str(), selected_id == actor->actor_id, ImGuiSelectableFlags_SpanAllColumns)) {
                selected_id = actor->actor_id;
            }
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%d", actor->team_id);
            ImGui::TableSetColumnIndex(2);
            auto order = prog_op_names.find(actor->current_command);
            std::string order_name = order != prog_op_names.end() ? order->second : "?";
            if (order_name.rfind("OP_SET_OBJ_", 0) == 0) {
                order_name = order_name.substr(11);
            }
            ImGui::Text("%s %d%s%s", order_name.c_str(), actor->current_command_arg, actor->current_command_executed ? " fini" : "",
                        brain->objective_locked ? " verrou" : "");
            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%s", brain->reaction_level < 6 ? reaction_names[brain->reaction_level] : "?");
            ImGui::TableSetColumnIndex(4);
            if (brain->maneuver.id != 0) {
                ImGui::Text("%s ph %d", brain->behaviorLabel().c_str(), brain->maneuver.phase);
            } else {
                ImGui::Text("%s", brain->behaviorLabel().c_str());
            }
            ImGui::TableSetColumnIndex(5);
            if (brain->air_target != nullptr && brain->air_target->plane != nullptr) {
                float distance = (brain->air_target->plane->position - actor->plane->position).Length();
                ImGui::Text("%s %.0f m", brain->air_target->actor_name.c_str(), distance);
            } else {
                ImGui::TextDisabled("-");
            }
            ImGui::TableSetColumnIndex(6);
            ImGui::Text("%.0f / %.0f", actor->plane->indicatedAirspeed(), actor->plane->y);
            ImGui::TableSetColumnIndex(7);
            ImGui::Text("%d", actor->plane->GetThrottle());
            ImGui::TableSetColumnIndex(8);
            ImGui::TextUnformatted(brain->decision);
        }
        ImGui::EndTable();
    }
    SCMissionActors *selected = nullptr;
    for (auto actor : this->current_mission->actors) {
        if (actor->actor_id == selected_id && actor->brain != nullptr && actor->plane != nullptr && actor->pilot != nullptr) {
            selected = actor;
        }
    }
    if (selected == nullptr) {
        ImGui::TextDisabled("Cliquer une ligne pour afficher le detail de son cerveau");
        return;
    }
    ImGui::Separator();
    ImGui::Text("Detail : %s", actorLabel(selected).c_str());
    ImGui::SameLine();
    if (ImGui::Button("Suivre dans la trace de decision")) {
        this->decisionSelect(selected->actor_id);
    }
    ImGui::BeginChild("Detail du cerveau", ImVec2(0, 0), false);
    ImGui::PushID(selected->actor_id);
    this->brainState(selected);
    ImGui::PopID();
    ImGui::EndChild();
}
void DebugStrike::playerAIConfig() {
    static RSProf *selected_profile = nullptr;
    SCMissionActors *player = this->current_mission->player;
    if (player->brain != nullptr) {
        ImGui::Text("Profil %s", player->profile->radi.info.callsign.c_str());
        ImGui::SameLine();
        if (ImGui::Button("Desactiver l'IA")) {
            this->disablePlayerAI();
            return;
        }
        this->playerAIOrders();
        this->playerAIControls();
        this->brainState(this->current_mission->player);
        return;
    }
    std::vector<SCMissionActors *> candidates;
    std::string selected_name = "";
    for (auto actor : this->current_mission->actors) {
        if (actor == player || actor->profile == nullptr || !actor->profile->ai.isAI || actor->profile->ai.goal.empty()) {
            continue;
        }
        candidates.push_back(actor);
        if (actor->profile == selected_profile) {
            selected_name = actor->actor_name;
        }
    }
    if (selected_name.empty()) {
        selected_profile = nullptr;
    }
    if (ImGui::BeginCombo("Profil IA", selected_name.c_str(), 0)) {
        for (auto actor : candidates) {
            if (ImGui::Selectable(actor->actor_name.c_str(), actor->profile == selected_profile)) {
                selected_profile = actor->profile;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("Activer l'IA") && selected_profile != nullptr) {
        this->enablePlayerAI(selected_profile);
    }
}
void DebugStrike::showOffCamera() {
    ImVec2 avail_size = ImGui::GetContentRegionAvail();
    ImGui::Image((void *)(intptr_t)Renderer.texture, avail_size, {0, 1}, {1, 0});
}
void DebugStrike::simInfo() {
    ImGui::Text("Speed %d, Mach %.3f, Altitude %.0f, Heading %.0f", this->player_plane->airspeed,
                this->player_plane->mach, new_position.y, this->player_plane->azimuthf);
    ImGui::Text("Throttle %d", this->player_plane->GetThrottle());
    ImGui::Text("Control Stick %d %d", this->player_plane->control_stick_x, this->player_plane->control_stick_y);

    ImGui::Text("Pitch %.3f, Yaw %.3f, roll %.3f", this->player_plane->elevationf, this->player_plane->azimuthf,
                this->player_plane->twist);
    ImGui::Text("Pich speed %.3f, Roll speed %.3f, Yaw speed %.3f", this->player_plane->elevation_speedf, this->player_plane->roll_speed, this->player_plane->azimuth_speedf);
    ImGui::Text("CCIRP pitch[%.3f] yaw[%.3f]", this->player_plane->m_pitch_var, this->player_plane->m_yaw_var);
    ImGui::Text("Y %.3f, On ground %d", this->player_plane->y, this->player_plane->on_ground);
    ImGui::Text("flight [roller:%4f, elevator:%4f, rudder:%4f]", this->player_plane->rollers,
                this->player_plane->elevator, this->player_plane->rudder);
    ImGui::Text("Acceleration (vx,vy,vz) [%.3f ,%.3f ,%.3f ]", this->player_plane->vx, this->player_plane->vy,
                this->player_plane->vz);
    ImGui::Text("Acceleration (ax,ay,az) [%.3f ,%.3f ,%.3f ]", this->player_plane->ax, this->player_plane->ay,
                this->player_plane->az);
    ImGui::Text("Forces : drag %.3f, gravity drag %.3f, lift drag %.3f, thrust %.3f, lift %.3f, weight %.3f",
                this->player_plane->drag_force, this->player_plane->gravity_drag_force,
                this->player_plane->lift_drag_force, this->player_plane->thrust_force, this->player_plane->lift_force,
                this->player_plane->gravity_force);
    ImGui::Text("Lift %.3f, cl %.3f, ae %.3f, cdp %.3f, titl %.3f, stall %d", this->player_plane->lift,
                this->player_plane->Cl, this->player_plane->ae, this->player_plane->Cdp,
                this->player_plane->tilt_factor, this->player_plane->wing_stall);
    ImGui::Text("Gravity %.3f", this->player_plane->gravity);
    ImGui::Text("Drag %.3f", this->player_plane->drag);
    ImGui::Text("Inv mass %.8f", this->player_plane->inverse_mass);
    ImGui::Text("Thrust %.3f", this->player_plane->thrust_force);
    ImGui::Text("G-Load %.3f", this->player_plane->g_load);
    ImGui::Text("ptw");
    for (int o = 0; o < 4; o++) {
        ImGui::Text("PTW[%d]=[%f,%f,%f,%f]", o, this->player_plane->ptw.v[o][0], this->player_plane->ptw.v[o][1],
                    this->player_plane->ptw.v[o][2], this->player_plane->ptw.v[o][3]);
    }
    ImGui::Text("incremental");
    for (int o = 0; o < 4; o++) {
        ImGui::Text("INC[%d]=[%f,%f,%f,%f]", o, this->player_plane->incremental.v[o][0],
                    this->player_plane->incremental.v[o][1], this->player_plane->incremental.v[o][2],
                    this->player_plane->incremental.v[o][3]);
    }
}
void DebugStrike::loadPlane() {
    std::vector<std::string> planes;
    planes = {
        "747",      "A-10", "AWACS",  "B-1B",    "C130DES", "C130GRN", "F-4",      "F-15",    "F-16DES", "F-16GRAY",
        "F-18",     "F-22", "F-117",  "LEARJET", "MIG21",   "MIG29",   "MIRAGE",   "SU27",    "TORNCG",  "TU-20",
        "YF23",     "F4F3", "TBD",    "SBD",     "TBF",     "HELLCAT", "HELLDIVE", "CORSAIR", "BEARCAT", "ZERO",
        "KATETORP", "VAL",  "CLAUDE", "FRANK",   "JUDY",    "BETTY",   "EMILY",    "BAKA",    "F4F4",
    };
    static float envergure = 0.0f;
    static float thrust = 0.0f;
    static float weight = 0.0f;
    static float fuel = 0.0f;
    static float surface = 0.0f;
    static float wing_aspec_ratio = 0.0f;
    static float ie_pi_AR = 0.0f;
    static float roll_rate_max = 0.0f;
    static float pitch_rate_max = 0.0f;
    static std::string plane_name = "";
    static bool simple_simulation = true;
    static bool jdyn_simulation = false;

    if (ImGui::BeginCombo("Plane", plane_name.c_str(), 0)) {
        for (auto plane : planes) {
            if (ImGui::Selectable(plane.c_str(), !plane_name.compare(plane))) {
                plane_name = plane;
            }
            if (!plane_name.compare(plane)) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }

    // ImGui::SameLine();
    static int sim_type = 0;
    const char *sim_types[] = {"simple sim", "jdyn sim", "sgi sim", "Jetp sim"};
    for (int i = 0; i < IM_ARRAYSIZE(sim_types); ++i) {
        ImGui::RadioButton(sim_types[i], &sim_type, i);
        if (i < IM_ARRAYSIZE(sim_types) - 1)
            ImGui::SameLine();
    }

    if (ImGui::Button("Load") && plane_name != "") {
        // this->plane_to_load = planes.indexOf(plane);
        RSEntity *plane_to_load = new RSEntity();
        TreEntry *entry = Assets.GetEntryByName(Assets.object_root_path + plane_name + ".IFF");
        if (entry == nullptr) {
            printf("Unable to load plane %s\n", plane_name.c_str());
            return;
        }
        plane_to_load->InitFromRAM(entry->data, entry->size, Assets.object_root_path + plane_name + ".IFF");
        BoudingBox *bb = plane_to_load->GetBoudingBpx();
        envergure = (bb->max.z - bb->min.z) / 2.0f;
        surface = plane_to_load->wing_area;

        thrust = plane_to_load->thrust_in_newton / 4.448f;
        weight = plane_to_load->weight_in_kg * 2.208588957f;
        fuel = plane_to_load->jdyn->fuel_capacity * 2.208588957f;

        ie_pi_AR = 4000.0f / plane_to_load->drag;
        roll_rate_max = plane_to_load->jdyn->rate_limit_dps;
        pitch_rate_max = plane_to_load->jdyn->max_turn_rate_dps;
        SCPlane *new_plane = nullptr;
        surface = surface * 10.7639f;
        envergure = envergure * 3.28084f;
        wing_aspec_ratio = (envergure * envergure) / surface;
        float twist_rate = plane_to_load->jdyn->max_turn_rate_dps;
        float roll_rate = plane_to_load->jdyn->rate_limit_dps;
        switch (sim_type) {
        case 0:
            thrust = (float) plane_to_load->thrust_in_newton;
            envergure = (bb->max.z - bb->min.z) / 2.0f;
            surface = plane_to_load->wing_area;
            weight =(float)  plane_to_load->weight_in_kg;
            fuel = (float) plane_to_load->jdyn->fuel_capacity;
            new_plane = new SCSimplePlane(10.0f, -7.0f, 40.0f, 40.0f, twist_rate, roll_rate, surface, weight, fuel,
                                          thrust, envergure, 0.83f, 120, this->current_mission->area, player_plane->x,
                                          player_plane->y, player_plane->z);
            new_plane->yaw = player_plane->azimuthf;
            break;
        case 1:
            thrust = (float) plane_to_load->thrust_in_newton;
            surface = plane_to_load->wing_area;
            envergure = sqrtf(surface / ((float)M_PI * 0.83f * plane_to_load->jdyn->induced_drag_k));
            weight = (float) plane_to_load->weight_in_kg;
            fuel = (float) plane_to_load->jdyn->fuel_capacity;
            twist_rate = (float) plane_to_load->jdyn->pitch_rate_limit_dps/3.0f;
            roll_rate = (float) plane_to_load->jdyn->rate_limit_dps/3.0f;
            new_plane = new SCJdynPlane(plane_to_load->jdyn->max_g, -(float) plane_to_load->jdyn->max_g/2.0f, 40.0f, 60.0f, twist_rate, roll_rate, surface, weight, fuel,
                                        thrust, envergure, plane_to_load->jdyn->induced_drag_k,
                                        (int) plane_to_load->jdyn->stall_speed_ms,
                                        this->current_mission->area, player_plane->x,
                                        player_plane->y, player_plane->z);
            new_plane->yaw = player_plane->azimuthf;
            break;
        case 2:
            if (!imperial_planes.count(plane_name)) {
                twist_rate = 30.0f;
                roll_rate = 100.0f;
                fuel = 0;
                new_plane = new SCPlane(10.0f, -7.0f, 40.0f, 40.0f, twist_rate, roll_rate, surface, weight, fuel,
                                        thrust, envergure, 0.83f, 120, this->current_mission->area, player_plane->x,
                                        player_plane->y, player_plane->z);
            } else {
                imperial_plane_data &plane_data = imperial_planes[plane_name];
                new_plane = new SCPlane(plane_data.LmaxDef, plane_data.LminDef, plane_data.Fmax, plane_data.Fmin,
                                        plane_data.ELEVF_CSTE, plane_data.ROLLF_CSTE, plane_data.s, plane_data.W,
                                        plane_data.fuel_weight, plane_data.Mthrust, plane_data.b, plane_data.ie_pi_AR,
                                        (int) plane_data.MIN_LIFT_SPEED, this->current_mission->area, player_plane->x,
                                        player_plane->y, player_plane->z);
                twist_rate = plane_data.ELEVF_CSTE;
                roll_rate = plane_data.ROLLF_CSTE;
                envergure = plane_data.b;
                surface = plane_data.s;
                weight = plane_data.W;
                fuel = plane_data.fuel_weight;
                thrust = plane_data.Mthrust;
            }
            break;
        case 3:
            thrust =(float)  plane_to_load->thrust_in_newton;
            envergure = (bb->max.z - bb->min.z) / 2.0f;
            surface = plane_to_load->wing_area;
            weight =(float)  plane_to_load->weight_in_kg;
            fuel = (float) plane_to_load->jdyn->fuel_capacity;
            twist_rate = 30.0f;
            roll_rate = 100.0f;
            new_plane = new SCJetpPlane(10.0f, -7.0f, 40.0f, 40.0f, twist_rate, roll_rate, surface, weight, fuel,
                                          thrust, envergure, 0.83f, 120, this->current_mission->area, player_plane->x,
                                          player_plane->y, player_plane->z);
            new_plane->yaw = player_plane->azimuthf;
            break;
        }

        new_plane->simple_simulation = false;
        new_plane->object = player_plane->object;
        new_plane->object->entity = plane_to_load;
        new_plane->yaw = player_plane->yaw;
        new_plane->pilot = player_plane->pilot;
        new_plane->InitLoadout();
        this->player_plane = new_plane;
        this->current_mission->player->plane = this->player_plane;

        this->cockpit->player_plane = this->player_plane;
        this->cockpit->init();
    }
    ImGui::Text("Plane name: %s", plane_name.c_str());
    ImGui::Text("Envergure: %.2f", envergure);
    ImGui::Text("Thrust: %.2f", thrust);
    ImGui::Text("Weight: %.2f", weight);
    ImGui::Text("Fuel: %.2f", fuel);
    ImGui::Text("Surface: %.2f", this->player_plane->s);
    ImGui::Text("Wing aspect ratio: %.2f", wing_aspec_ratio);
    ImGui::Text("Induced efficiency: %.2f", this->player_plane->ie_pi_AR);
    ImGui::Text("Roll rate max: %.2f", roll_rate_max);
    ImGui::Text("Pitch rate max: %.2f", pitch_rate_max);
    ImGui::Text("G-Load: Max %.2f, Min %.2f", this->player_plane->Lmax, this->player_plane->Lmin);
}
void DebugStrike::simConfig() {
    static bool azymuth_control = false;
    static int altitude = 0;
    static int azimuth = 0;
    static int throttle = 0;
    static int speed = 0;
    static bool go_to_nav = false;
    static bool go_autopilot = false;
    ImGui::DragInt("set altitude", &altitude, 100, 0, 30000);
    ImGui::DragInt("set throttle", &throttle, 10, 0, 100);
    ImGui::DragInt("set azimuth", &azimuth, 1, 0, 360);
    ImGui::DragInt("set speed", &speed, 2, 0, 30);
    if (ImGui::Button("set")) {
        this->player_plane->vz = (float)-speed;
        this->player_plane->y = (float)altitude;
        this->player_plane->last_py = this->player_plane->y;
        this->player_plane->rollers = 0;
        this->player_plane->roll_speed = 0;
        this->player_plane->elevation_speedf = 0;
        this->player_plane->elevator = 0;
        this->player_plane->SetThrottle(throttle);
        this->player_plane->ptw.Identity();
        this->player_plane->ptw.translateM(this->player_plane->x, this->player_plane->y, this->player_plane->z);

        this->player_plane->ptw.rotateM(tenthOfDegreeToRad(azimuth * 10.0f), 0, 1, 0);
        this->player_plane->ptw.rotateM(tenthOfDegreeToRad(this->player_plane->elevationf), 1, 0, 0);
        this->player_plane->ptw.rotateM(tenthOfDegreeToRad(this->player_plane->twist), 0, 0, 1);
        this->player_plane->Simulate();

        this->pause_simu = true;
    }
    ImGui::SameLine();
    ImGui::PushID(1);
    if (go_autopilot) {
        this->pilot.target_speed = -speed;
        this->pilot.target_climb = altitude;
        this->pilot.target_azimut = (float)azimuth * 10.0f;
        this->autopilot = true;
        this->pilot.FlyTo();
        ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(120.0f / 355.0f, 100.0f / 100.0f, 60.0f / 100.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.8f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.7f));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 1.0f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.3f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.2f));
    }
    if (ImGui::Button("Autopilot")) {
        this->pilot.plane = this->player_plane;
        go_autopilot = !go_autopilot;
        if (go_autopilot) {
            this->autopilot = true;
        } else {
            this->autopilot = false;
        }
        go_to_nav = false;
    }
    ImGui::PopStyleColor(3);
    ImGui::PopID();
    ImGui::PushID(1);
    if (go_to_nav) {
        this->pilot.plane = this->player_plane;
        this->pilot.target_speed = -speed;
        this->autopilot = true;
        this->pilot.SetTargetWaypoint(this->current_mission->waypoints[this->nav_point_id]->spot->position);
        this->pilot.FlyTo();
        ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(120.0f / 355.0f, 100.0f / 100.0f, 60.0f / 100.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.8f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.7f));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 1.0f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.3f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.2f));
    }
    ImGui::SameLine();
    if (ImGui::Button("Go To Waypoint")) {
        this->pilot.plane = this->player_plane;
        this->pilot.SetTargetWaypoint(this->current_mission->waypoints[this->nav_point_id]->spot->position);
        go_to_nav = !go_to_nav;
        if (go_to_nav) {
            this->autopilot = true;
        } else {
            this->autopilot = false;
        }
        go_autopilot = false;
    }
    ImGui::PopStyleColor(3);
    ImGui::PopID();
    ImGui::Text("turnstate %d", this->pilot.turnState);
    ImGui::Text("target speed %d", this->pilot.target_speed);
    ImGui::Text("target azimuth %.2f", this->pilot.target_azimut);
    ImGui::Text("target climb %d", this->pilot.target_climb);
    ImGui::Text("target roll %.2f", this->pilot.targetRoll);
    if (this->current_mission->player->brain != nullptr) {
        go_autopilot = false;
        go_to_nav = false;
    }
}
void DebugStrike::radar() {
    // Get the canvas parameters for converting world-coordinates to canvas coordinates.
    ImDrawList *draw_list = ImGui::GetWindowDrawList();
    ImVec2 canvas_pos = ImGui::GetCursorScreenPos();
    ImVec2 canvas_size = ImGui::GetContentRegionAvail();
    static float zoom = 1.0f;
    static ImVec2 pan_offset = ImVec2(0, 0);
    ImGuiIO &io = ImGui::GetIO();

    // Check if the mouse is hovering over the window

    if (ImGui::IsWindowHovered() && io.MouseWheel != 0.0f) {
        float prev_zoom = zoom;
        zoom += io.MouseWheel * zoom * 0.1f; // Adjust zoom sensitivity as needed.
        if (zoom < 0.1f)
            zoom = 0.1f;
        ImVec2 mouse_pos = io.MousePos;
        pan_offset.x = pan_offset.x * (zoom / prev_zoom) + (mouse_pos.x - canvas_pos.x) * (1 - (zoom / prev_zoom));
        pan_offset.y = pan_offset.y * (zoom / prev_zoom) + (mouse_pos.y - canvas_pos.y) * (1 - (zoom / prev_zoom));
    }

    bool is_titlebar_hovered = false;
    {
        // Vérifier si la souris est dans la barre de titre
        ImVec2 window_pos = ImGui::GetWindowPos();
        ImVec2 window_size = ImGui::GetWindowSize();
        ImVec2 mouse_pos = ImGui::GetIO().MousePos;

        float title_bar_height = ImGui::GetFrameHeight(); // Hauteur approximative de la barre de titre

        // La souris est sur la barre de titre si elle est dans la partie supérieure de la fenêtre
        if (mouse_pos.x >= window_pos.x && mouse_pos.x <= window_pos.x + window_size.x && mouse_pos.y >= window_pos.y &&
            mouse_pos.y <= window_pos.y + title_bar_height) {
            is_titlebar_hovered = true;
        }
    }

    if (ImGui::IsWindowHovered() && ImGui::IsMouseDragging(ImGuiMouseButton_Left) && !is_titlebar_hovered) {
        pan_offset.x += io.MouseDelta.x;
        pan_offset.y += io.MouseDelta.y;
    }

    // Adjust the canvas position and size using the pan and zoom.
    canvas_pos.x += pan_offset.x;
    canvas_pos.y += pan_offset.y;
    canvas_size.x *= zoom;
    canvas_size.y *= zoom;
    // Set a scale factor to map actor positions to the child window size.
    // You may need to adjust this value depending on your world-to-canvas mapping.

    float scale_x = canvas_size.x / (BLOCK_WIDTH * 18.0f);
    float scale_z = canvas_size.y / (BLOCK_WIDTH * 18.0f);

    // Draw a rectangle to represent the canvas area.
    draw_list->AddRectFilled(canvas_pos, ImVec2(canvas_pos.x + canvas_size.x, canvas_pos.y + canvas_size.y),
                             IM_COL32(6, 57, 112, 255));
    // Optionally, center the drawing within the canvas.
    ImVec2 canvas_center = ImVec2(canvas_pos.x + canvas_size.x * 0.5f, canvas_pos.y + canvas_size.y * 0.5f);
    // Draw a grid for better visualization.
    for (int i = -9; i <= 9; ++i) {
        // Vertical lines
        ImVec2 line_start = ImVec2(canvas_center.x + i * BLOCK_WIDTH * scale_x, canvas_pos.y);
        ImVec2 line_end = ImVec2(line_start.x, canvas_pos.y + canvas_size.y);
        draw_list->AddLine(line_start, line_end, IM_COL32(200, 200, 200, 255));

        // Horizontal lines
        line_start = ImVec2(canvas_pos.x, canvas_center.y + i * BLOCK_WIDTH * scale_z);
        line_end = ImVec2(canvas_pos.x + canvas_size.x, line_start.y);
        draw_list->AddLine(line_start, line_end, IM_COL32(200, 200, 200, 255));
    }

    for (auto runway : this->current_mission->area->objectOverlay) {
        if (runway.vertices && runway.nbTriangles > 0) {
            ImVec2 runway_pos;
            for (int i = 0; i < runway.nbTriangles; i++) {
                AreaOverlayTriangles triangle = runway.trianles[i];
                std::vector<Vector3D> vertices;
                for (auto vid : triangle.verticesIdx) {
                    Vector3D v = {(float)runway.vertices[vid].x, (float)runway.vertices[vid].y, (float)runway.vertices[vid].z};
                    vertices.push_back(v);
                }
                ImVec2 p1 = ImVec2(canvas_center.x + vertices[0].x * scale_x, canvas_center.y + vertices[0].z * scale_z);
                ImVec2 p2 = ImVec2(canvas_center.x + vertices[1].x * scale_x, canvas_center.y + vertices[1].z * scale_z);
                ImVec2 p3 = ImVec2(canvas_center.x + vertices[2].x * scale_x, canvas_center.y + vertices[2].z * scale_z);
                runway_pos = p3;
                draw_list->AddTriangleFilled(p1, p2, p3, IM_COL32(0, 255, 0, 100));
            }
            draw_list->AddText(runway_pos, IM_COL32(255, 255, 255, 255), "RUNWAY");
        }
    }
    MISN_SCEN *current_scene = nullptr;
    if (this->current_mission->current_scene != nullptr) {
        current_scene = this->current_mission->current_scene->scene;
    }
    int area_index = 0;
    for (auto area : this->current_mission->mission->mission_data.areas) {
        if (area) {
            // Vue de dessus : x vers la droite, z vers le bas (le nord, -Z, est en haut).
            ImVec2 area_canvas_pos =
                ImVec2(canvas_center.x + area->position.x * scale_x, canvas_center.y + area->position.z * scale_z);
            ImU32 area_color = IM_COL32(0, 255, 0, 255);
            if (current_scene != nullptr && current_scene->area_id == area_index) {
                area_color = IM_COL32(255, 255, 0, 255);
            }
            ImVec2 top_left;
            ImVec2 bottom_right;
            if (area->AreaType == 'B') {
                top_left = ImVec2(canvas_center.x + (area->position.x - area->west) * scale_x,
                                  canvas_center.y + (area->position.z - area->north) * scale_z);
                bottom_right = ImVec2(canvas_center.x + (area->position.x + area->east) * scale_x,
                                      canvas_center.y + (area->position.z + area->south) * scale_z);
                draw_list->AddRect(top_left, bottom_right, area_color);
            } else {
                top_left = ImVec2(area_canvas_pos.x - area->radius * scale_x, area_canvas_pos.y - area->radius * scale_z);
                bottom_right =
                    ImVec2(area_canvas_pos.x + area->radius * scale_x, area_canvas_pos.y + area->radius * scale_z);
                draw_list->AddCircle(area_canvas_pos, area->radius * scale_x, area_color, 64);
            }
            draw_list->AddCircleFilled(area_canvas_pos, 2.0f, area_color);
            area_index++;

            draw_list->AddText(ImVec2(bottom_right.x + 2, top_left.y), IM_COL32(255, 255, 255, 255), area->AreaName);
            if (ImGui::IsMouseHoveringRect(top_left, bottom_right)) {
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    this->debug_area = area;
                    this->debug_entity_mode = DebugEntityMode::Area;
                }
            }
        }
    }
    for (auto spot : this->current_mission->mission->mission_data.spots) {
        if (spot) {
            // Map world coordinates (using x and z for a top-down view) to canvas coordinates.
            float world_x = spot->position.x;
            float world_z = -spot->position.z;
            ImVec2 spot_canvas_pos = ImVec2(canvas_center.x + world_x * scale_x, canvas_center.y - world_z * scale_z);

            ImVec2 top_left = ImVec2(spot_canvas_pos.x - 5.0f * 0.5f, spot_canvas_pos.y - 5.0f * 0.5f);
            ImVec2 bottom_right = ImVec2(spot_canvas_pos.x + 5.0f * 0.5f, spot_canvas_pos.y + 5.0f * 0.5f);

            draw_list->AddRect(top_left, bottom_right, IM_COL32(0, 255, 255, 255));

            draw_list->AddText(ImVec2(bottom_right.x + 2, top_left.y), IM_COL32(255, 255, 255, 255),
                               ("SPOT: " + std::to_string(spot->id)).c_str());
            if (ImGui::IsMouseHoveringRect(top_left, bottom_right)) {
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    this->debug_spot = spot;
                    this->debug_entity_mode = DebugEntityMode::Spot;
                }
            }
        }
    }
    for (auto actor : this->current_mission->actors) {
        if (actor && actor->plane) {
            // Map world coordinates (using x and z for a top-down view) to canvas coordinates.
            float world_x = actor->plane->x;
            float world_z = -actor->plane->z;

            ImVec2 actor_canvas_pos = ImVec2(canvas_center.x + world_x * scale_x, canvas_center.y - world_z * scale_z);

            // Define square size.
            float square_size = 10.0f;

            // Draw a square centered at the actor's computed canvas position.
            ImVec2 top_left = ImVec2(actor_canvas_pos.x - square_size * 0.5f, actor_canvas_pos.y - square_size * 0.5f);
            ImVec2 bottom_right =
                ImVec2(actor_canvas_pos.x + square_size * 0.5f, actor_canvas_pos.y + square_size * 0.5f);
            ImU32 actor_color = IM_COL32(128, 128, 128, 255);
            if (actor->is_active) {
                actor_color = IM_COL32(0, 255, 0, 255);
            } else if (actor->is_destroyed) {
                actor_color = IM_COL32(128, 0, 128, 255);
            } else if (actor->plane == this->player_plane) {
                actor_color = IM_COL32(255, 0, 0, 255);
            }
            draw_list->AddRect(top_left, bottom_right, actor_color);
            for (auto wp : actor->plane->weaps_object) {
                if (wp) {
                    // Map world coordinates (using x and z for a top-down view) to canvas coordinates.
                    float wp_world_x = wp->x;
                    float wp_world_z = -wp->z;
                    ImVec2 wp_canvas_pos =
                        ImVec2(canvas_center.x + wp_world_x * scale_x, canvas_center.y - wp_world_z * scale_z);

                    // Draw a square centered at the weapon's computed canvas position.
                    ImVec2 wp_top_left = ImVec2(wp_canvas_pos.x - 5.0f * 0.5f, wp_canvas_pos.y - 5.0f * 0.5f);
                    ImVec2 wp_bottom_right = ImVec2(wp_canvas_pos.x + 5.0f * 0.5f, wp_canvas_pos.y + 5.0f * 0.5f);

                    draw_list->AddRect(wp_top_left, wp_bottom_right, IM_COL32(255, 255, 0, 255));
                }
            }
            if (actor->pilot != nullptr) {
                ImVec2 pilot_waypoin = ImVec2(canvas_center.x + actor->pilot->target_waypoint.x * scale_x,
                                              canvas_center.y + actor->pilot->target_waypoint.z * scale_z);
                // Draw a square centered at the pilot's target waypoint.
                ImVec2 pilot_top_left = ImVec2(pilot_waypoin.x - 5.0f * 0.5f, pilot_waypoin.y - 5.0f * 0.5f);
                ImVec2 pilot_bottom_right = ImVec2(pilot_waypoin.x + 5.0f * 0.5f, pilot_waypoin.y + 5.0f * 0.5f);
                draw_list->AddRect(pilot_top_left, pilot_bottom_right, IM_COL32(255, 0, 255, 255));
                draw_list->AddLine(ImVec2(actor_canvas_pos.x, actor_canvas_pos.y),
                                   ImVec2(pilot_waypoin.x, pilot_waypoin.y), IM_COL32(255, 0, 255, 255));
                if (actor->target != nullptr) {
                    ImVec2 actor_target = ImVec2(
                        canvas_center.x + actor->target->object->position.x * scale_x,
                        canvas_center.y + actor->target->object->position.z * scale_z);
                    draw_list->AddLine(
                        ImVec2(actor_canvas_pos.x, actor_canvas_pos.y),
                        ImVec2(actor_target.x, actor_target.y), IM_COL32(255, 0, 0, 255)
                    );
                }
                
            }
            if (actor->is_active || actor->plane == this->player_plane) {
                ImVec2 plane_direction =
                    ImVec2(actor->plane->x - actor->plane->last_px, actor->plane->z - actor->plane->last_pz);
                draw_list->AddLine(ImVec2(actor_canvas_pos.x, actor_canvas_pos.y),
                                   ImVec2(actor_canvas_pos.x + plane_direction.x * 5.0f,
                                          actor_canvas_pos.y + plane_direction.y * 5.0f),
                                   actor_color);
            }

            // Optionally, display the actor id near the square.
            draw_list->AddText(ImVec2(bottom_right.x + 2, top_left.y), IM_COL32(255, 255, 255, 255),
                               actor->actor_name.c_str());
            // if clicked, open a window with actor details
            if (ImGui::IsMouseHoveringRect(top_left, bottom_right)) {
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    this->target = actor;
                    this->current_mission->player->target = actor;
                    this->debug_entity_mode = DebugEntityMode::Actor;
                }
                ImGui::OpenPopup("Actor Details");
                if (ImGui::BeginPopup("Actor Details")) {
                    ImGui::Text("Actor: %s", actor->actor_name.c_str());
                    ImGui::SameLine();
                    ImGui::Text("ID: %d", actor->actor_id);
                    if (actor->plane) {
                        ImGui::Text("Air Speed: %d", actor->plane->airspeed);
                        ImGui::Text("Altitude: %.0f", actor->plane->y);
                        ImGui::Text("Heading: %.0f", 360 - (actor->plane->azimuthf / 10.0f));
                        ImGui::Text("Position: (%.2f, %.2f, %.2f)", actor->plane->x, actor->plane->y, actor->plane->z);
                    } else {
                        ImGui::Text("Position: (%.2f, %.2f, %.2f)", actor->object->position.x,
                                    actor->object->position.y, actor->object->position.z);
                    }
                    ImGui::Text("Current Target: %d" , actor->current_target);

                    ImGui::EndPopup();
                }
            }
        } else if (actor) {
            // Map world coordinates (using x and z for a top-down view) to canvas coordinates.
            float world_x = actor->object->position.x;
            float world_z = -actor->object->position.z;
            ImVec2 actor_canvas_pos = ImVec2(canvas_center.x + world_x * scale_x, canvas_center.y - world_z * scale_z);
            // Define square size.
            float square_size = 10.0f;

            // Draw a square centered at the actor's computed canvas position.
            ImVec2 top_left = ImVec2(actor_canvas_pos.x - square_size * 0.5f, actor_canvas_pos.y - square_size * 0.5f);
            ImVec2 bottom_right =
                ImVec2(actor_canvas_pos.x + square_size * 0.5f, actor_canvas_pos.y + square_size * 0.5f);
            ImVec2 circle_center = ImVec2(actor_canvas_pos.x, actor_canvas_pos.y);
            ImU32 color = IM_COL32(255, 255, 0, 255);
            if (actor->object == nullptr || actor->object->entity == nullptr) {
                continue;
            }
            switch (actor->object->entity->entity_type) {
            case EntityType::swpn:
                color = IM_COL32(0, 255, 0, 255);
                if (!actor->is_active) {
                    color = IM_COL32(0, 128, 0, 255);
                } 
                break;
            case EntityType::ornt:
            case EntityType::lson:
                color = IM_COL32(255, 255, 0, 255);
                break;
            case EntityType::ground:
            case EntityType::ship:
            case EntityType::carr:
                color = IM_COL32(240, 255, 255, 255);
                if (!actor->is_active) {
                    color = IM_COL32(120, 128, 128, 255);
                } 
                break;
            case EntityType::destroyed_object:
                color = IM_COL32(128, 0, 128, 255);
                break;
            default:
                color = IM_COL32(255, 255, 0, 255);
                break;
            }
            
            if (actor->is_destroyed) {
                color = IM_COL32(128, 128, 128, 255);
            }
            draw_list->AddCircle(circle_center, square_size, color);
            draw_list->AddRect(top_left, bottom_right, color);
            if (ImGui::IsMouseHoveringRect(top_left, bottom_right)) {
                ImGui::OpenPopup("Actor Details");
                if (ImGui::BeginPopup("Actor Details")) {
                    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                        this->target = actor;
                        this->debug_entity_mode = DebugEntityMode::Actor;
                    }
                    ImGui::Text("Actor: %s", actor->object->member_name.c_str());
                    ImGui::Text("Position: (%.2f, %.2f, %.2f)", actor->object->position.x, actor->object->position.y,
                                actor->object->position.z);
                    ImGui::EndPopup();
                }
            }
            // Optionally, display the actor id near the square.
            draw_list->AddText(ImVec2(bottom_right.x + 2, top_left.y), IM_COL32(255, 255, 255, 255),
                               actor->object->member_name.c_str());
            for (auto wp : actor->weapons_shooted) {
                if (wp) {
                    // Map world coordinates (using x and z for a top-down view) to canvas coordinates.
                    float wp_world_x = wp->x;
                    float wp_world_z = -wp->z;
                    ImVec2 wp_canvas_pos =
                        ImVec2(canvas_center.x + wp_world_x * scale_x, canvas_center.y - wp_world_z * scale_z);

                    // Draw a square centered at the weapon's computed canvas position.
                    ImVec2 wp_top_left = ImVec2(wp_canvas_pos.x - 5.0f * 0.5f, wp_canvas_pos.y - 5.0f * 0.5f);
                    ImVec2 wp_bottom_right = ImVec2(wp_canvas_pos.x + 5.0f * 0.5f, wp_canvas_pos.y + 5.0f * 0.5f);
                    
                    draw_list->AddRect(wp_top_left, wp_bottom_right, IM_COL32(255, 255, 0, 255));
                }
            }
        }
    }
    int cpt_scenes = 0;
    for (auto scene : this->current_mission->mission->mission_data.scenes) {
        if (scene) {
            int area_id = scene->area_id;
            float world_x = 0.0f;
            float world_z = 0.0f;
            if (area_id < 0 || area_id >= this->current_mission->mission->mission_data.areas.size()) {

            } else {
                world_x = this->current_mission->mission->mission_data.areas[area_id]->position.x;
                world_z = -this->current_mission->mission->mission_data.areas[area_id]->position.z;
            }

            ImVec2 scene_canvas_pos = ImVec2(canvas_center.x + world_x * scale_x, canvas_center.y - world_z * scale_z);

            // Define square size.
            float square_size = 30.0f;

            // Draw a square centered at the scene's computed canvas position.
            ImVec2 top_left = ImVec2(scene_canvas_pos.x - square_size * 0.5f, scene_canvas_pos.y - square_size * 0.5f);
            ImVec2 bottom_right =
                ImVec2(scene_canvas_pos.x + square_size * 0.5f, scene_canvas_pos.y + square_size * 0.5f);
            draw_list->AddRect(top_left, bottom_right, IM_COL32(0, 255, 255, 255));
            draw_list->AddText(ImVec2(bottom_right.x + 2, top_left.y), IM_COL32(255, 255, 255, 255),
                               ("Scene: " + std::to_string(cpt_scenes) + (scene->is_enabled?" ENABLED ": " DISABLED") ).c_str());
            if (ImGui::IsMouseHoveringRect(top_left, bottom_right)) {
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    this->debug_scene = scene;
                    this->debug_entity_mode = DebugEntityMode::Scene;
                }
            }
            cpt_scenes++;
        }
    }
}
void printProgTable(std::vector<PROG> &prog, SCMissionActors *actor, int prog_id = -1) {
    static ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
    SCState &GameState = SCState::getInstance();
    if (ImGui::BeginTable("Flags", 2, flags)) {
        ImGui::TableSetupColumn("Opcode", ImGuiTableColumnFlags_WidthStretch, 0.8f);
        ImGui::TableSetupColumn("Valeur", ImGuiTableColumnFlags_WidthStretch, 0.2f);
        ImGui::TableHeadersRow();
        auto it = GameState.requierd_flags.begin();
        int cpt = 0;
        for (auto op : prog) {
            ImGui::TableNextRow();
            bool executed = false;
            if (prog_id >=0 && actor != nullptr) {
                for (auto opt_traced : actor->mission->progs_traces[prog_id]) {
                    if (opt_traced == cpt) {
                        executed = true;
                        break;
                    }
                }
            } else if (actor != nullptr) {
                for (auto opt_traced : actor->executed_opcodes) {
                    if (opt_traced == cpt) {
                        executed = true;
                        break;
                    }
                }
            }
            ImU32 cell_bg_color = ImGui::GetColorU32(ImVec4(0.3f, 0.3f, 0.7f, 0.65f));
            if (executed) {
                cell_bg_color = ImGui::GetColorU32(ImVec4(0.3f, 0.7f, 0.3f, 0.35f));
            } else {
                cell_bg_color = ImGui::GetColorU32(ImVec4(0.7f, 0.3f, 0.3f, 0.35f));
            }

            ImGui::TableSetColumnIndex(0);
            float tableWidth = ImGui::GetContentRegionAvail().x;
            ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, cell_bg_color);
            ImGui::Text("[%03d] %s ", op.opcode, prog_op_names[prog_op(op.opcode)].c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, cell_bg_color);
            ImGui::Text("[%d]", op.arg);
            cpt++;
        }
        ImGui::EndTable();
    }
}
// Dimensions de la zone selon sa forme (RSMission::parseMISN_AREA) et test du joueur (AREA::contains).
void DebugStrike::renderAreaShape(AREA *area) {
    ImGui::Text("Position: (%.0f, %.0f, %.0f)", area->position.x, area->position.y, area->position.z);
    if (area->AreaType == 'S') {
        ImGui::Text("Sphere, radius %.0f", area->radius);
    } else if (area->AreaType == 'C') {
        ImGui::Text("Cylinder, radius %.0f, height %.0f", area->radius, area->height);
    } else if (area->AreaType == 'B') {
        ImGui::Text("Box, east %.0f, west %.0f, north %.0f, south %.0f, height %.0f", area->east, area->west,
                    area->north, area->south, area->height);
        ImGui::Text("x %.0f .. %.0f, z %.0f .. %.0f", area->position.x - area->west, area->position.x + area->east,
                    area->position.z - area->north, area->position.z + area->south);
    }
    if (area->AreaType == 'S') {
        ImGui::Text("Altitude %.0f .. %.0f", area->position.y - area->radius, area->position.y + area->radius);
    } else {
        ImGui::Text("Altitude %.0f .. %.0f", area->position.y, area->position.y + area->height);
    }
    if (this->player_plane != nullptr) {
        Vector3D player_position = {
            this->player_plane->x,
            this->player_plane->y,
            this->player_plane->z
        };
        ImGui::Text("Player inside: %s (player altitude %.0f)", area->contains(player_position) ? "yes" : "no",
                    player_position.y);
    }
}
void DebugStrike::showActorDetails(SCMissionActors *actor) {
    if (actor->object != nullptr) {
        ImGui::Text("Actor ID: %d", actor->actor_id);
        ImGui::Text("Actor Team Id: %d", actor->team_id);
        ImGui::Text("Active: %d", actor->is_active);
        ImGui::Text("Destroyed: %d", actor->is_destroyed);
        if (ImGui::TreeNode("Object")) {
            RSEntity *entity = actor->object->entity;
            ImGui::Text("Name: %s", actor->object->member_name.c_str());
            if (entity->explos != nullptr) {
                if (ImGui::TreeNode("Explosion")) {
                    ImGui::Text("Explosion: %s", entity->explos->name.c_str());
                    ImGui::Text("X %d, Y%d", entity->explos->x, entity->explos->y);
                    ImGui::TreePop();
                }
            }
            if (entity->jdyn != nullptr) {
                if (ImGui::TreeNode("JDYN")) {
                    ImGui::Text("WEIGHT: %d", entity->weight_in_kg);
                    ImGui::Text("THRUST: %d", entity->thrust_in_newton);
                    ImGui::Text("MAX G-LOAD: %d", entity->jdyn->max_g);
                    ImGui::Text("WING AREA: %.3f", entity->wing_area);
                    ImGui::TreePop();
                }
            }
            if (entity->sysm.size() > 0) {
                if (ImGui::TreeNode("SYSM")) {
                    for (auto& sys_pair : entity->sysm) {
                        if (ImGui::TreeNode(sys_pair.first.c_str())) {
                            for (auto& sys : sys_pair.second) {
                                ImGui::Text("Name: %s, pv %d", sys.first.c_str(), sys.second);
                            }
                            ImGui::TreePop();
                        }
                    }
                    ImGui::TreePop();
                }
            }
            ImGui::TreePop();
        }
    } else {
        ImGui::Text("No object");
    }
    if (actor->profile != nullptr) {
        if (ImGui::TreeNode("Profile")) {
            ImGui::Text("Name %s", actor->profile->radi.info.name.c_str());
            ImGui::Text("CallSign %s", actor->profile->radi.info.callsign.c_str());
            ImGui::Text("Is AI %d", actor->profile->ai.isAI);
            if (ImGui::TreeNode("MSGS")) {
                for (auto msg : actor->profile->radi.msgs) {
                    ImGui::Text("- [%d]: %s", msg.first, msg.second.c_str());
                }
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("ASKS")) {
                for (auto msg : actor->profile->radi.asks) {
                    ImGui::Text("- [%s]: %s", msg.first.c_str(), msg.second.c_str());
                }
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("OPS")) {
                for (auto msg : actor->profile->radi.opts) {
                    ImGui::Text("- %c", msg);
                }
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("AI MVRS")) {
                for (auto ai : actor->profile->ai.mvrs) {
                    ImGui::Text("NODE [%d] - [%d]", ai.node_id, ai.value);
                }
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("AI GOAL")) {
                for (auto goal : actor->profile->ai.goal) {
                    ImGui::Text("[%d]", goal);
                }
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("AI ATRB")) {
                ImGui::Text("TH %d", actor->profile->ai.atrb.TH);
                ImGui::Text("CN %d", actor->profile->ai.atrb.CN);
                ImGui::Text("VB %d", actor->profile->ai.atrb.VB);
                ImGui::Text("LY %d", actor->profile->ai.atrb.LY);
                ImGui::Text("FL %d", actor->profile->ai.atrb.FL);
                ImGui::Text("AG %d", actor->profile->ai.atrb.AG);
                ImGui::Text("AA %d", actor->profile->ai.atrb.AA);
                ImGui::Text("SM %d", actor->profile->ai.atrb.SM);
                ImGui::Text("AR %d", actor->profile->ai.atrb.AR);
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("Score")) {
                ImGui::Text("Score %d", actor->score);
                ImGui::Text("Plane %d", actor->plane_down);
                ImGui::Text("Ground %d", actor->ground_down);
                ImGui::TreePop();
            }
            ImGui::TreePop();
        }
    } else {
        ImGui::Text("Name %s", actor->actor_name.c_str());
        ImGui::Text("No profile");
    }
    if (ImGui::TreeNode("Progs")) {
        int cpt = 0;
        if (actor->on_is_activated.size() > 0) {
            if (ImGui::TreeNode("On is activated")) {
                if (ImGui::TreeNode((void *)(intptr_t)&actor->on_is_activated, "Prog %d", cpt)) {
                    printProgTable(actor->on_is_activated, actor, actor->object->on_is_activated);
                    ImGui::TreePop();
                    cpt++;
                }
                ImGui::TreePop();
            }
        }
        if (actor->on_update.size() > 0) {
            if (ImGui::TreeNode("On update")) {
                if (ImGui::TreeNode((void *)(intptr_t)&actor->on_update, "Prog %d", cpt)) {
                    printProgTable(actor->on_update, actor, actor->object->on_mission_update);
                    ImGui::TreePop();
                    cpt++;
                }

                ImGui::TreePop();
            }
        }
        if (actor->on_is_destroyed.size() > 0) {
            if (ImGui::TreeNode("On is destroyed")) {
                if (ImGui::TreeNode((void *)(intptr_t)&actor->on_is_destroyed, "Prog %d", cpt)) {
                    printProgTable(actor->on_is_destroyed, actor, actor->object->on_is_destroyed);
                    ImGui::TreePop();
                    cpt++;
                }
                ImGui::TreePop();
            }
        }
        if (actor->on_mission_start.size() > 0) {
            if (ImGui::TreeNode("On mission start")) {
                if (ImGui::TreeNode((void *)(intptr_t)&actor->on_mission_start, "Prog %d", cpt)) {
                    printProgTable(actor->on_mission_start, actor, actor->object->on_missions_init);
                    ImGui::TreePop();
                    cpt++;
                }
                ImGui::TreePop();
            }
        }
        ImGui::TreePop();
    }
    if (actor->plane != nullptr) {
        if (ImGui::TreeNode("Plane")) {
            ImGui::Text("Position: (%.2f, %.2f, %.2f)", actor->plane->x, actor->plane->y, actor->plane->z);
            ImGui::Text("Yaw: %.2f", actor->plane->yaw);
            ImGui::Text("Pitch: %.2f", actor->plane->pitch);
            ImGui::Text("Roll: %.2f", actor->plane->roll);
            ImGui::Text("Airspeed: %d", actor->plane->airspeed);
            ImGui::Text("Altitude: %.0f", actor->plane->y);
            if (actor->plane->weaps_load.size() > 0) {
                if (ImGui::TreeNode("Weapons")) {
                    for (auto weap : actor->plane->weaps_load) {
                        if (weap) {
                            ImGui::Text("Weapon: %s", weap->name.c_str());
                            ImGui::Text("Ammo: %d", weap->nb_weap);
                        }
                    }
                    ImGui::TreePop();
                }
            }
            ImGui::TreePop();
        }
    } else {
        ImGui::Text("No plane");
    }
}
void DebugStrike::renderMenu() {
    static bool show_simulation = false;
    static bool show_camera = false;
    static bool show_cockpit = false;
    static bool show_mission = false;
    static bool show_mission_parts_and_areas = false;
    static bool show_simulation_config = false;
    static bool show_textures = false;
    static bool show_music_player = false;
    static bool show_ai = false;
    static bool show_visual_config = false;

    static bool show_offcam = false;
    static bool show_load_plane = false;
    static bool show_radar = false;
    static bool show_gunsight_hud_offset = false;
    static bool show_player_ai = false;
    static bool show_decision_trace = false;
    if (ImGui::BeginMenu("SCStrike")) {
        ImGui::MenuItem("Mission", NULL, &show_mission);
        ImGui::MenuItem("Mission part and Area", NULL, &show_mission_parts_and_areas);
        ImGui::MenuItem("Music", NULL, &show_music_player);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Debug")) {
        ImGui::MenuItem("Simulation", NULL, &show_simulation);
        ImGui::MenuItem("Simulation config", NULL, &show_simulation_config);
        ImGui::MenuItem("Camera", NULL, &show_camera);
        ImGui::MenuItem("GunSight HUD angular offset", NULL, &show_gunsight_hud_offset);
        ImGui::MenuItem("Cockpit", NULL, &show_cockpit);
        ImGui::MenuItem("Show BBox", NULL, &this->show_bbox);
        ImGui::MenuItem("Ai pilot", NULL, &show_ai);
        ImGui::MenuItem("IA sur l'avion du joueur", NULL, &show_player_ai);
        ImGui::MenuItem("Trace de decision IA", NULL, &show_decision_trace);
        ImGui::MenuItem("Off camera", NULL, &show_offcam);
        ImGui::MenuItem("Load plane", NULL, &show_load_plane);
        ImGui::MenuItem("Radar", NULL, &show_radar);
        ImGui::MenuItem("Show Textures", NULL, &show_textures);
        ImGui::MenuItem("Visual config", NULL, &show_visual_config);
        ImGui::EndMenu();
    }
    int sceneid = -1;
    Vector3D plane_player_pos = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
    uint8_t area_id = this->current_mission->getAreaID(plane_player_pos);
    ImGui::Text("Speed %d\tAltitude %.0f\tHeading %.0f\tTPS: %03d\tArea %s\tfilename: %s\tArea ID: %d",
                this->player_plane->airspeed, this->new_position.y, 360 - (this->player_plane->azimuthf / 10.0f),
                this->player_plane->tps, this->current_mission->mission->mission_data.name.c_str(),
                this->miss_file_name.c_str(), area_id);

    if (show_visual_config) {
        ImGui::Begin("Visual Config", &show_visual_config);
        ImGui::Text("Visual Config");
        SCRenderer &renderer = SCRenderer::getInstance();
        if (ImGui::SliderInt("Max view distance", &renderer.max_view_distance, 1000, 300000)) {
            renderer.resetCameraPerspective();
        }
        ImGui::SliderInt("World LOD", &this->world_lod, 0, 2);
        ImGui::SliderInt("Object LOD", &renderer.lodLevel, 0, 2);
        ImGui::Checkbox("Textures", &renderer.show_textured);
        ImGui::Checkbox("Show Fog", &renderer.show_fog);
        ImGui::Checkbox("Show Clouds", &renderer.show_clouds);
        ImGui::End();
    }
    if (show_textures) {
        this->showTextures();
    }
    if (show_player_ai) {
        ImGui::Begin("IA sur l'avion du joueur", &show_player_ai);
        this->playerAIConfig();
        ImGui::End();
    }
    if (show_decision_trace) {
        ImGui::Begin("Trace de decision IA", &show_decision_trace);
        this->decisionTraceWindow();
        ImGui::End();
    }
    if (show_offcam) {
        ImGui::Begin("Offcam", &show_offcam);
        showOffCamera();
        ImGui::End();
    }
    if (show_load_plane) {
        ImGui::Begin("Load plane", &show_load_plane);
        loadPlane();
        ImGui::End();
    }
    if (show_radar) {
        ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoMove;
        static bool is_dragging_window = false;

        if (ImGui::Begin("Actors Position", &show_radar, window_flags)) {
            // Vérifier si la souris est sur la barre de titre
            bool is_titlebar_hovered =
                ImGui::IsMouseHoveringRect(ImGui::GetWindowPos(),
                                           ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowSize().x,
                                                  ImGui::GetWindowPos().y + ImGui::GetFrameHeight()),
                                           false);

            // Commencer à déplacer si on clique sur la barre de titre
            if (is_titlebar_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                is_dragging_window = true;

            // Arrêter de déplacer si on relâche le bouton
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
                is_dragging_window = false;

            // Déplacer la fenêtre si on est en train de la faire glisser
            if (is_dragging_window && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                ImGui::SetWindowPos(ImVec2(ImGui::GetWindowPos().x + ImGui::GetIO().MouseDelta.x,
                                           ImGui::GetWindowPos().y + ImGui::GetIO().MouseDelta.y));
            }

            radar();
            ImGui::End();
        }
    }
    if (show_ai) {
        ImGui::Begin("AI", &show_ai);
        this->aiOverview();
        ImGui::End();
    }
    if (show_music_player) {
        ImGui::Begin("Music Player", &show_music_player);
        static int music_id = 0;
        ImGui::PushItemWidth(80.0f);
        if (ImGui::BeginCombo("Music list", std::to_string(music_id).c_str(), 0)) {
            for (int i = 0; i < Mixer.music->musics[2].size(); i++) {
                if (ImGui::Selectable(std::to_string(i).c_str(), i == music_id)) {
                    music_id = i;
                }
                if (i == music_id) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::PopItemWidth();
        if (ImGui::Button("Play")) {
            Mixer.playMusic(music_id);
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop")) {
            Mixer.stopMusic();
        }
        ImGui::SameLine();
        if (ImGui::Button("Next")) {
            music_id++;
            if (music_id >= Mixer.music->musics[2].size()) {
                music_id = 0;
            }
            Mixer.playMusic(music_id);
        }
        ImGui::SameLine();
        if (ImGui::Button("Prev")) {
            music_id--;
            if (music_id < 0) {
                music_id = (int) Mixer.music->musics[2].size() - 1;
            }
            Mixer.playMusic(music_id);
        }
        ImGui::End();
    }
    if (show_simulation_config) {
        ImGui::Begin("Simulation Config", &show_simulation_config);
        simConfig();
        ImGui::End();
    }
    if (show_simulation) {
        ImGui::Begin("Simulation", &show_simulation);
        simInfo();
        ImGui::End();
    }
    if (show_camera) {
        ImGui::Begin("Camera", &show_camera);
        ImGui::Text("Tps %.1f", this->player_plane->tps);
        ImGui::Text("Camera mode %d", this->camera_mode);
        ImGui::Text("Position [%.3f,%.3f,%.3f]", this->camera_pos.x, this->camera_pos.y, this->camera_pos.z);
        ImGui::Text("Pilot lookat [%d,%d]", this->pilote_lookat.x, this->pilote_lookat.y);
        ImGui::SliderFloat("Camera pos x", &this->camera_pos.x, -150.0f, 150.0f);
        ImGui::SliderFloat("Camera pos y", &this->camera_pos.y, -150.0f, 150.0f);
        ImGui::SliderFloat("Camera pos z", &this->camera_pos.z, -150.0f, 150.0f);
        ImGui::Text("Light position [%.3f,%.3f,%.3f]", this->light.x, this->light.y, this->light.z);
        ImGui::Text("Renderer Light [%.3f,%.3f,%.3f]", Renderer.light.x,
                    Renderer.light.y, Renderer.light.z);
        ImGui::SliderFloat("Light x", &this->light.x, -150.0f, 150.0f);
        ImGui::SliderFloat("Light y", &this->light.y, -150.0f, 150.0f);
        ImGui::SliderFloat("Light z", &this->light.z, -150.0f, 150.0f);
        ImGui::End();
    }
    if (show_gunsight_hud_offset) {
        ImGui::Begin("GunSight HUD angular offset", &show_gunsight_hud_offset);
        ImGui::Text("Current offset: [%.2f, %.2f]", this->gunsight_hud_offset.x,
                    this->gunsight_hud_offset.y);
        ImGui::SliderFloat("Offset X", &this->gunsight_hud_offset.x, -1.0f, 1.0f);
        ImGui::SliderFloat("Offset Y", &this->gunsight_hud_offset.y, -1.0f, 1.0f);
        ImGui::End();
    }
    if (show_cockpit) {
        ImGui::Begin("Cockpit", &show_cockpit);
        ImGui::Text("Throttle %d", this->player_plane->GetThrottle());

        ImGui::SameLine();
        ImGui::PushID(1);
        if (this->player_plane->GetWheel()) {
            ImGui::PushStyleColor(ImGuiCol_Button,
                                  (ImVec4)ImColor::HSV(120.0f / 355.0f, 100.0f / 100.0f, 60.0f / 100.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.8f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.7f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 1.0f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.3f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.2f));
        }
        if (ImGui::Button("Gears")) {
            this->player_plane->SetWheel();
        }
        ImGui::PopStyleColor(3);
        ImGui::PopID();

        ImGui::SameLine();
        ImGui::PushID(1);
        if (this->player_plane->GetFlaps()) {
            ImGui::PushStyleColor(ImGuiCol_Button,
                                  (ImVec4)ImColor::HSV(120.0f / 355.0f, 100.0f / 100.0f, 60.0f / 100.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.8f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.7f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 1.0f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.3f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.2f));
        }
        if (ImGui::Button("Flaps")) {
            this->player_plane->SetFlaps();
        }
        ImGui::PopStyleColor(3);
        ImGui::PopID();

        ImGui::SameLine();
        ImGui::PushID(1);
        if (this->player_plane->GetSpoilers()) {
            ImGui::PushStyleColor(ImGuiCol_Button,
                                  (ImVec4)ImColor::HSV(120.0f / 355.0f, 100.0f / 100.0f, 60.0f / 100.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.8f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.7f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 1.0f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.3f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(0.0f, 0.0f, 0.2f));
        }
        if (ImGui::Button("Breaks")) {
            this->player_plane->SetSpoilers();
        }
        ImGui::PopStyleColor(3);
        ImGui::PopID();
        if (this->mouse_control) {
            ImGui::SameLine();
            ImGui::Text("Mouse control enabled");
        }
        ImGui::Text("Target %s", this->target != nullptr ? this->target->actor_name.c_str() : "none");
        if (this->target != nullptr && this->target->object != nullptr) {
            Vector3D targetPos = {this->target->object->position.x, this->target->object->position.y,
                                this->target->object->position.z};
            Vector3D playerPos = {this->new_position.x, this->new_position.y, this->new_position.z};

            Camera totarget;
            totarget.SetPosition(&playerPos);
            totarget.lookAt(&targetPos);
            float raw;
            float yawn;
            float pitch;
            raw = 0.0f;
            yawn = 0.0f;
            pitch = 0.0f;

            totarget.getOrientation().GetAngles(pitch, yawn, raw);

            Vector3D directionVector = {targetPos.x - playerPos.x, targetPos.y - playerPos.y, targetPos.z - playerPos.z};

            ImGui::Text("Target position [%.3f,%.3f,%.3f]", targetPos.x, targetPos.y, targetPos.z);
            ImGui::Text("Player position [%.3f,%.3f,%.3f]", playerPos.x, playerPos.y, playerPos.z);
            ImGui::Text("Azimuth to target %.3f",
                        (360 - (this->player_plane->azimuthf / 10.0f)) -
                            (atan2(targetPos.z - playerPos.z, targetPos.x - playerPos.x) * (180.0 / M_PI) + 90.0f));
            ImGui::Text("Q angles [%.3f,%.3f,%.3f] rel %.3f", pitch * 180.0 / M_PI, yawn * 180.0 / M_PI,
                        180.0f - (raw * 180.0 / M_PI),
                        (180.0f - (raw * 180.0 / M_PI)) - (360 - (this->player_plane->azimuthf / 10.0f)));
            if (ImGui::TreeNode("missiles")) {
                for (auto missils : this->player_plane->weaps_object) {
                    ImGui::Text("VX:%.3f\tVY:%.3f\tVZ:%.3f\televation:%.3f\tazimut:%.3f\tspeed%.3f", missils->vx,
                                missils->vy, missils->vz, missils->elevationf, missils->azimuthf,
                                Vector3D(missils->vx, missils->vy, missils->vz).Length());
                    ImGui::Text("X:%.3f\tY:%.3f\tZ:%.3f", missils->x + 180000.0f, missils->y, missils->z + 180000.0f);
                    if (missils->target != nullptr) {
                        ImGui::Text("Target X:%.0f\tY:%.0f\tZ:%.0f", missils->target->object->position.x,
                                    missils->target->object->position.y, missils->target->object->position.z);
                    }
                }
                ImGui::TreePop();
            }
        }
        ImGui::End();
    }
    if (show_mission) {
        renderMissionLoadingDialog(show_mission);
    }

    if (show_mission_parts_and_areas) {
        ImGui::Begin("Mission Parts and Areas", &show_mission_parts_and_areas);
        ImGui::Text("Mission %s", this->current_mission->mission->mission_data.name.c_str());
        ImGui::Text("Area %s", this->current_mission->mission->mission_data.world_filename.c_str());
        ImGui::Text("Player Coord %.0f %.0f %.0f", this->current_mission->mission->getPlayerCoord()->position.x,
                    this->current_mission->mission->getPlayerCoord()->position.y,
                    this->current_mission->mission->getPlayerCoord()->position.z);
        ImGui::Text("Messages %d", this->current_mission->mission->mission_data.messages.size());
        if (ImGui::TreeNode("Messages")) {
            for (auto msg : this->current_mission->mission->mission_data.messages) {
                ImGui::Text("- %s", msg->c_str());
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Areas")) {
            for (auto area : this->current_mission->mission->mission_data.areas) {
                if (ImGui::TreeNode((void *)(intptr_t)area->id, "Area id %d", area->id)) {
                    ImGui::Text("Area name %s", area->AreaName);
                    ImGui::Text("Area Type %c", area->AreaType);
                    this->renderAreaShape(area);
                    ImGui::TreePop();
                }
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Area Objects")) {
            for (int g = 0; g < area->objects.size(); g++) {
                auto obj = &area->objects.at(g);
                if (ImGui::TreeNode((void *)(intptr_t)g, "Object id %d", g)) {
                    ImGui::Text("Object name %s", obj->name);
                    ImGui::Text("Object x %.3f y %.3f z %.3f", obj->position.x, obj->position.y, obj->position.z);
                    for (auto unknown_byte : obj->unknowns) {
                        ImGui::Text("ub %d", unknown_byte);
                    }
                    ImGui::TreePop();
                }
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Area overlay")) {
            for (auto overlay : this->current_mission->area->objectOverlay) {
                ImGui::Text("Overlay nbtrianbles %d", overlay.nbTriangles);
                ImGui::Text("Overlay nbvertices %d", overlay.verticesVec.size());
                for (auto vertex : overlay.verticesVec) {
                    ImGui::Text("Overlay vertex x %d y %d z %d", vertex.x, vertex.y, vertex.z);
                }
                for (int i=0; i < overlay.verticesVec.size(); i++) {
                    ImGui::Text("Overlay vertices [%d] (%d, %d, %d)",i, overlay.vertices[i].x, overlay.vertices[i].y, overlay.vertices[i].z);
                }
                for (int i=0; i < overlay.nbTriangles; i++) {
                    ImGui::Text("Overlay triangle [%d] vertices:%d, %d, %d",i, 
                        overlay.trianles[i].verticesIdx[0],
                        overlay.trianles[i].verticesIdx[1],
                        overlay.trianles[i].verticesIdx[2]
                    );
                }
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("SPOT")) {
            for (auto spot : this->current_mission->mission->mission_data.spots) {
                if (ImGui::TreeNode((void *)(intptr_t)spot, "Spot %d", spot->id)) {
                    ImGui::Text("Spot area_id %d", spot->area_id);
                    ImGui::Text("Spot x %.0f y %.0f z %.0f", spot->position.x, spot->position.y, spot->position.z);
                    ImGui::Text("Spot from file x %.0f y %.0f z %.0f", spot->origin.x, spot->origin.y, spot->origin.z);
                    ImGui::TreePop();
                }
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("PROG")) {
            int id = 1;
            for (auto prog : this->current_mission->mission->mission_data.prog) {
                if (ImGui::TreeNode((void *)(intptr_t)prog, "Prog %d", id)) {
                    static ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
                    if (ImGui::BeginTable("Flags", 2, flags)) {
                        auto it = GameState.requierd_flags.begin();
                        for (auto op : *prog) {
                            ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::Text("opcode:[%03d] %s ", op.opcode, prog_op_names[prog_op(op.opcode)].c_str());
                            ImGui::TableSetColumnIndex(1);
                            ImGui::Text("arg:[%d]", op.arg);
                        }
                        ImGui::EndTable();
                    }

                    ImGui::TreePop();
                }
                id++;
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Flags")) {
            int cpt_flags = 0;
            bool only_set = this->current_mission->mission->mission_data.flags.size() > 256;
            for (auto flag : this->current_mission->mission->mission_data.flags) {
                if (!only_set || flag != 0) {
                    ImGui::Text("Flag %d : %d", cpt_flags, flag);
                }
                cpt_flags++;
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Scenes")) {
            int cpt_scenes = 0;
            for (auto scene : this->current_mission->mission->mission_data.scenes) {
                if (ImGui::TreeNode((void *)(intptr_t)scene, "Scene %d", cpt_scenes)) {
                    if (scene->area_id >= 0) {
                        ImGui::Text("Scene area_id %s",
                                    this->current_mission->mission->mission_data.areas[scene->area_id]->AreaName);
                    } else {
                        ImGui::Text("Scene area_id %d", scene->area_id);
                    }
                    ImGui::Text("IS ENABLED %d", scene->is_enabled);
                    ImGui::Text("Arrival point %d, heading %d, position %.0f %.0f %.0f", scene->has_arrival_point,
                                scene->arrival_heading, scene->arrival_position.x, scene->arrival_position.y,
                                scene->arrival_position.z);
                    for (auto cast : scene->cast) {
                        ImGui::Text("Cast %d", cast);
                    }
                    for (auto prog : scene->progs_id) {
                        ImGui::Text("Prog %d", prog);
                    }
                    ImGui::TreePop();
                }
                cpt_scenes++;
            }
            ImGui::TreePop();
        }
        ImGui::Text("Mission Parts %d", this->current_mission->mission->mission_data.parts.size());
        if (ImGui::TreeNode("Parts")) {
            for (auto part : this->current_mission->mission->mission_data.parts) {
                if (ImGui::TreeNode((void *)(intptr_t)part->id, "Parts id %d, area id %d", part->id, part->area_id)) {
                    ImGui::Text("placement %d", part->placement);
                    ImGui::Text("x %.0f y %.0f z %.0f", part->position.x, part->position.y, part->position.z);
                    ImGui::Text("azymuth %d", part->azymuth);
                    ImGui::Text("Name %s", part->member_name.c_str());
                    ImGui::Text("Destroyed %s", part->member_name_destroyed.c_str());
                    ImGui::Text("speed %d", part->speed);
                    ImGui::Text("team %d", part->team);
                    ImGui::Text("follow ally %d", part->follow_ally);
                    ImGui::Text("formation %d %d %d", part->formation_side, part->formation_ahead, part->formation_up);
                    ImGui::Text("Weapon load %s", part->weapon_load.c_str());
                    if (ImGui::TreeNode("RS ENTITY")) {
                        ImGui::Text("weight %d", part->entity->weight_in_kg);
                        ImGui::Text("Thrust %d", part->entity->thrust_in_newton);
                        if (ImGui::TreeNode("childs")) {
                            for (auto child : part->entity->chld) {
                                ImGui::Text("%s - %.3f %.3f %.3f", child->name.c_str(), child->x, child->y, child->z);
                            }
                            ImGui::TreePop();
                        }
                        if (ImGui::TreeNode("weapons")) {
                            for (auto weapon : part->entity->weaps) {
                                ImGui::Text("%s - %d", weapon->name.c_str(), weapon->nb_weap);
                                if (weapon->objct != nullptr) {
                                    if (ImGui::TreeNode("weapons")) {
                                        if (weapon->objct->wdat != nullptr) {
                                            ImGui::Text(
                                                "Weapon DATA %d, %d, %d, %d, %d", weapon->objct->wdat->damage,
                                                weapon->objct->wdat->effective_range, weapon->objct->wdat->target_range,
                                                weapon->objct->wdat->tracking_cone, weapon->objct->wdat->radius);
                                        }
                                        if (weapon->objct->dynn_miss != nullptr) {
                                            ImGui::Text("Dynamics: %.2f, %.2f, %d, %d",
                                                        weapon->objct->dynn_miss->velovity_m_per_sec,
                                                        weapon->objct->dynn_miss->turn_degre_per_sec,
                                                        weapon->objct->dynn_miss->proximity_cm,
                                                        weapon->objct->weight_in_kg);
                                        }
                                        ImGui::TreePop();
                                    }
                                }
                            }
                            ImGui::TreePop();
                        }
                        if (ImGui::TreeNode("hpts")) {
                            for (auto hpt : part->entity->hpts) {
                                ImGui::Text("%d - %d %d %d", hpt->id, hpt->x, hpt->y, hpt->z);
                            }
                            ImGui::TreePop();
                        }
                        ImGui::TreePop();
                    }
                    ImGui::TreePop();
                }
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Mission Actors")) {
            for (auto actor : current_mission->actors) {
                if (ImGui::TreeNode((void *)(intptr_t)actor, "Actor %d", actor->actor_id)) {
                    showActorDetails(actor);
                    ImGui::TreePop();
                }
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Casting")) {
            for (auto cast : this->current_mission->mission->mission_data.casting) {
                if (ImGui::TreeNode((void *)(intptr_t)cast, "Actor %s", cast->actor.c_str())) {
                    if (cast->profile != nullptr) {
                        ImGui::Text("Name %s", cast->profile->radi.info.name.c_str());
                        ImGui::Text("CallSign %s", cast->profile->radi.info.callsign.c_str());
                        ImGui::Text("Is AI %d", cast->profile->ai.isAI);
                        if (ImGui::TreeNode("MSGS")) {
                            for (auto msg : cast->profile->radi.msgs) {
                                ImGui::Text("- [%d]: %s", msg.first, msg.second.c_str());
                            }
                            ImGui::TreePop();
                        }
                        if (ImGui::TreeNode("ASKS")) {
                            for (auto msg : cast->profile->radi.asks) {
                                ImGui::Text("- [%s]: %s", msg.first.c_str(), msg.second.c_str());
                            }
                            ImGui::TreePop();
                        }
                        if (ImGui::TreeNode("ASKS_VECTOR")) {
                            for (auto msg : cast->profile->radi.asks_vector) {
                                ImGui::Text("- %s", msg.c_str());
                            }
                            ImGui::TreePop();
                        }
                    }
                    ImGui::TreePop();
                }
            }
            ImGui::TreePop();
        }

        ImGui::End();
    }
}

void DebugStrike::renderUI() {
    if (ImGui::BeginTabBar("DebugTabs")) {
        if (ImGui::BeginTabItem("Mission Info")) {
            ImGui::BeginChild("Radar", ImVec2(0, 400), true);
            radar();
            ImGui::EndChild();
            ImGui::BeginChild("View", ImVec2(0, 200), true);
            ImGui::BeginChild("Camera", ImVec2(250, 0), true);
            showOffCamera();
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("Target", ImVec2(0, 0), true);
            if (this->target != nullptr && this->target->object != nullptr) {
                ImGui::Text("Target: %s", this->target->object->member_name.c_str());
                if (this->target->plane) {
                    ImGui::Text("Air Speed: %d", this->target->plane->airspeed);
                    ImGui::Text("Altitude: %.0f", this->target->plane->y);
                    ImGui::Text("Heading: %.0f", 360 - (this->target->plane->azimuthf / 10.0f));
                    ImGui::Text("Position: (%.2f, %.2f, %.2f)", this->target->plane->x, this->target->plane->y,
                                this->target->plane->z);
                } else {
                    ImGui::Text("Position: (%.2f, %.2f, %.2f)", this->target->object->position.x,
                                this->target->object->position.y, this->target->object->position.z);
                }
                if (this->target->pilot != nullptr) {
                    ImGui::Text("{TH %.0f TA %d}", this->target->pilot->target_azimut,
                                this->target->pilot->target_climb);
                    ImGui::Text("Turning %d, L/R/N %d, TRoll %.3f", this->target->pilot->turning,
                                this->target->pilot->turnState, this->target->pilot->targetRoll);
                    ImGui::Text("AI OBJ %d", this->target->current_objective);

                    ImGui::Text("AI Target %d", this->target->current_target);
                }
                if (ImGui::Button("Destroy")) {
                    this->target->object->alive = false;
                }
            }
            ImGui::EndChild();
            ImGui::EndChild();
            ImGui::BeginChild("Target info", ImVec2(0, 0), true);
            switch (debug_entity_mode) {
            case DebugEntityMode::None:
                ImGui::Text("No entity selected");
                break;
            case DebugEntityMode::Actor:
                if (this->target != nullptr) {
                    showActorDetails(this->target);
                } else {
                    ImGui::Text("No target selected");
                }
                break;
            case DebugEntityMode::Spot:
                if (this->debug_spot != nullptr) {
                    ImGui::Text("Spot ID: %d", this->debug_spot->id);
                    ImGui::Text("Position: (%.0f, %.0f, %.0f)", this->debug_spot->position.x,
                                this->debug_spot->position.y, this->debug_spot->position.z);
                    ImGui::Text("Origin: (%.0f, %.0f, %.0f)", this->debug_spot->origin.x, this->debug_spot->origin.y,
                                this->debug_spot->origin.z);
                    ImGui::Text("Area ID: %d", this->debug_spot->area_id);
                } else {
                    ImGui::Text("No spot selected");
                }
                break;
            case DebugEntityMode::Area:
                if (this->debug_area != nullptr) {
                    ImGui::Text("Area ID: %d", this->debug_area->id);
                    ImGui::Text("Area Name: %s", this->debug_area->AreaName);
                    this->renderAreaShape(this->debug_area);
                } else {
                    ImGui::Text("No area selected");
                }
                break;
            case DebugEntityMode::Scene:
                if (this->debug_scene != nullptr) {
                    ImGui::Text("Scene ID: %d", this->debug_scene->area_id);
                    ImGui::Text("Is Enabled: %d", this->debug_scene->is_enabled);
                    ImGui::Text("Autopilot arrival point: %d", this->debug_scene->has_arrival_point);
                    if (this->debug_scene->cast.size() > 0) {
                        if (ImGui::TreeNode("Cast Actors")) {
                            for (auto cast_actor : this->debug_scene->cast) {
                                if (ImGui::TreeNode((void *)(intptr_t)cast_actor, "Cast Actor [SCENE ID:%d]", cast_actor)) {
                                    int i = 0;
                                    for (auto part : this->current_mission->mission->mission_data.parts) {
                                        if (i == cast_actor) {
                                            for (auto actor : this->current_mission->actors) {
                                                if (actor->actor_id == part->id) {
                                                    showActorDetails(actor);
                                                    break;
                                                }
                                            }
                                            break;
                                        }
                                        i++;
                                    }
                                    ImGui::TreePop();
                                }
                            }
                            ImGui::TreePop();
                        }
                    }

                    bool has_progs = false;
                    for (auto prog : this->debug_scene->progs_id) {
                        if (prog != -1) {
                            has_progs = true;
                            break;
                        }
                    }
                    if (has_progs) {
                        if (this->debug_scene->on_is_activated > 0) {
                            if (ImGui::TreeNode("On is activated Prog")) {
                                ImGui::Text("On is activated: %d", this->debug_scene->on_is_activated);
                                std::vector<PROG> &p = *(this->current_mission->mission->mission_data.prog[this->debug_scene->on_is_activated]);
                                printProgTable(p, this->current_mission->player, this->debug_scene->on_is_activated);
                                ImGui::TreePop();
                            }
                        }
                        if (this->debug_scene->on_mission_update > 0) {
                            if (ImGui::TreeNode("On updated Prog")) {
                                ImGui::Text("On updated: %d", this->debug_scene->on_mission_update);
                                std::vector<PROG> &p = *(this->current_mission->mission->mission_data.prog[this->debug_scene->on_mission_update]);
                                printProgTable(p, this->current_mission->player, this->debug_scene->on_mission_update);
                                ImGui::TreePop();
                            }
                        }
                        if (this->debug_scene->on_leaving > 0) {
                            if (ImGui::TreeNode("On leaving Prog")) {
                                ImGui::Text("On leaving: %d", this->debug_scene->on_leaving);
                                std::vector<PROG> &p = *(this->current_mission->mission->mission_data.prog[this->debug_scene->on_leaving]);
                                printProgTable(p, this->current_mission->player, this->debug_scene->on_leaving);
                                ImGui::TreePop();
                            }
                        }
                    }
                    if (this->debug_scene->has_arrival_point) {
                        ImGui::Text("Arrival heading: %d", this->debug_scene->arrival_heading);
                        ImGui::Text("Arrival position: %.0f %.0f %.0f", this->debug_scene->arrival_position.x,
                                    this->debug_scene->arrival_position.y, this->debug_scene->arrival_position.z);
                    }
                } else {
                    ImGui::Text("No scene selected");
                }
                break;
                default:
                    ImGui::Text("No entity selected");
                break;
            }

            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Simulation")) {
            ImGui::BeginChild("Simulation Info", ImVec2(0, 370), true);
            simInfo();
            ImGui::EndChild();
            ImGui::BeginChild("Simulation config", ImVec2(0, 250), true);
            simConfig();
            ImGui::EndChild();
            ImGui::BeginChild("Planes", ImVec2(0, 0), true);
            loadPlane();
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Missions Scripts")) {
            ImGui::BeginChild("Working Registers", ImVec2(0, 400), true);
            renderWorkingRegisters();
            ImGui::EndChild();
            ImGui::BeginChild("Progs", ImVec2(0, 0), true);
            static int selectedProgIndex = 0;

            ImGui::Text("Mission Programs");
            ImGui::Separator();

            // Get the list of progs
            auto& progs = this->current_mission->mission->mission_data.prog;
            std::vector<std::string> progLabels;

            // Create labels for each prog
            for (int i = 0; i < progs.size(); i++) {
                progLabels.push_back("Program #" + std::to_string(i));
            }

            if (selectedProgIndex >= progs.size()) {
                selectedProgIndex = progs.size() - 1;
            }
            // Combo box for selecting a prog
            if (ImGui::BeginCombo("Select Program", progLabels.empty() ? "No programs" : progLabels[selectedProgIndex].c_str())) {
                for (int i = 0; i < progLabels.size(); i++) {
                    bool isSelected = (selectedProgIndex == i);
                    if (ImGui::Selectable(progLabels[i].c_str(), isSelected)) {
                        selectedProgIndex = i;
                    }

                    if (isSelected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }

            // Display the selected prog's contents
            if (!progLabels.empty() && selectedProgIndex >= 0 && selectedProgIndex < progs.size()) {
                ImGui::Separator();
                ImGui::Text("Program #%d Operations", selectedProgIndex);
                
                // Using the existing printProgTable function to display the program
                if (progs[selectedProgIndex]) {
                    printProgTable(*progs[selectedProgIndex], this->current_mission->player, selectedProgIndex);
                    if (ImGui::Button("Run Program")) {
                        SCProg *program = this->current_mission->createProg(this->current_mission->player, *progs[selectedProgIndex], selectedProgIndex);
                        program->execute();
                        delete program;
                    }
                } else {
                    ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Program is nullptr");
                }
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        // Additional tabs can be added here.
        ImGui::EndTabBar();
    }
}

void DebugStrike::renderWorkingRegisters() {
    static ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
    
    if (ImGui::BeginTable("Mission Flags", 2, tableFlags)) {
        ImGui::TableSetupColumn("Flag Index");
        ImGui::TableSetupColumn("Value");
        ImGui::TableHeadersRow();
        
        int cpt_flags = 0;
        for (auto flag : this->current_mission->mission->mission_data.flags) {
            
            if (flag != 0) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::Text("%d", cpt_flags);
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%d", flag);
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 0.0f, 0.5f)));
            }
            cpt_flags++;
        }
        ImGui::EndTable();
    }
    if (ImGui::BeginTable("GameFlow Register", 2, tableFlags)) {
        ImGui::TableSetupColumn("GameFlow Register");
        ImGui::TableSetupColumn("Value");
        ImGui::TableHeadersRow();
        
        int cpt_flags = 0;
        for (auto flag : this->current_mission->gameflow_registers) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%d", flag.first);
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%d", flag.second);
            if (flag.second != 0) {
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 0.0f, 0.5f)));
            }
            cpt_flags++;
        }
        ImGui::EndTable();
    }
}
void DebugStrike::showTextures() {
    ImGui::Begin("Textures");
    std::vector<Texture *> textures;
    for (const auto part: this->current_mission->mission->mission_data.parts) {
        if (part->entity != nullptr) {
            for (const auto &texture : part->entity->images) {
                textures.push_back(texture->GetTexture());
            }
        }
    }
    ImGui::Text("Textures loaded: %d", textures.size());
    if (ImGui::BeginTable("TexturesTable", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Texture Name");
        ImGui::TableSetupColumn("Texture ID");
        ImGui::TableHeadersRow();
        for (const auto &texture : textures) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%s", texture->name);
            ImGui::TableSetColumnIndex(1);
            ImGui::Image((ImTextureID)(intptr_t)texture->id, ImVec2(100, 100));
        }
        ImGui::EndTable();
    }
    ImGui::End();
}
void DebugStrike::renderMissionLoadingDialog(bool &show_mission) {
    ImGui::Begin("Mission", &show_mission);
    std::vector<const char *> to_mission_list = {
        "MISN-a1.IFF", "MISN-a2.IFF", "MISN-b1.IFF", "MISN-bw.IFF", "MISN-b2.IFF", "MISN-b3.IFF",
        "MISN-b4.IFF", "MISN-c1.IFF", "MISN-cw.IFF", "MISN-c2.IFF", "MISN-c3.IFF", "MISN-cy.IFF",
        "MISN-c4.IFF", "MISN-cz.IFF", "MISN-d1.IFF", "MISN-dw.IFF", "MISN-d2.IFF", "MISN-e1.IFF",
        "MISN-e2.IFF", "MISN-e3.IFF", "MISN-e4.IFF", "MISN-f1.IFF", "MISN-f2.IFF", "MISN-fx.IFF",
        "MISN-f3.IFF", "MISN-f4.IFF", "MISN-g1.IFF", "MISN-g2.IFF", "MISN-g3.IFF", "MISN-h1.IFF"};
    static ImGuiComboFlags flags = 0;
    static int to_mission_idx = 0;
    ImGui::PushItemWidth(120.0f);
    if (ImGui::BeginCombo("Strike Commander", mission_list[mission_idx], flags)) {
        for (int n = 0; n < SCSTRIKE_MAX_MISSIONS; n++) {
            const bool is_selected = (mission_idx == n);
            if (ImGui::Selectable(mission_list[n], is_selected))
                mission_idx = n;
            if (is_selected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    ImGui::SameLine(300);
    if (ImGui::Button("Load SC Mission")) {
        Assets.navmap_filename = "..\\..\\DATA\\COCKPITS\\NAVMAP.IFF";
        Assets.navmap_add_filename = "";
        this->setMission((char *)mission_list[mission_idx]);
    }
    ImGui::PopItemWidth();
    ImGui::PushItemWidth(120.0f);
    if (ImGui::BeginCombo("Tactical Operation", to_mission_list[to_mission_idx], flags)) {
        for (int n = 0; n < to_mission_list.size(); n++) {
            const bool is_selected = (to_mission_idx == n);
            if (ImGui::Selectable(to_mission_list[n], is_selected))
                to_mission_idx = n;
            if (is_selected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    ImGui::SameLine(300);
    if (ImGui::Button("Load TO Mission")) {
        Assets.navmap_filename = "..\\..\\DATA\\COCKPITS\\NAVMAP.IFF";
        Assets.navmap_add_filename = "..\\..\\DATA\\COCKPITS\\NAVMAP2.IFF";
        this->setMission((char *)to_mission_list[to_mission_idx]);
    }
    ImGui::PopItemWidth();
    ImGui::End();
}