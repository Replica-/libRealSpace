//
//  campaign_check/main.cpp
//  libRealSpace
//
//  Headless campaign checker for Strike Commander.
//
//  Runs the real SCGameFlow script interpreter without a window, sound or input. Every scene hotspot the player could
//  click is tried, every flight is answered with a chosen outcome (won or lost), and the whole campaign state graph is
//  explored breadth first. The report says whether the victory ending (midgame 36 then credits) can be reached, the
//  shortest path to it, which missions lie on that path and which states are dead ends.
//
//  Usage: campaign_check [--max-states N] [--success-only] [--report FILE]
//  Run it from a folder that holds SC.DAT and assets/ (the same folder neosc runs from).
//

#include "../../strike_commander/precomp.h"

#include <cstdio>
#include <deque>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
// A crash prints the faulting address and a symbolised stack (from the PDB next to the exe) before the process dies,
// so a crashing mission run shows where it failed.
static LONG WINAPI printCrashStack(EXCEPTION_POINTERS *info) {
    HANDLE process = GetCurrentProcess();
    HANDLE thread = GetCurrentThread();
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
    SymInitialize(process, nullptr, TRUE);
    CONTEXT context = *info->ContextRecord;
    STACKFRAME64 frame = {};
    frame.AddrPC.Offset = context.Rip;
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Offset = context.Rbp;
    frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrStack.Offset = context.Rsp;
    frame.AddrStack.Mode = AddrModeFlat;
    std::printf("CRASH: exception 0x%08lX at %p\n", info->ExceptionRecord->ExceptionCode,
                info->ExceptionRecord->ExceptionAddress);
    for (int i = 0; i < 32; i++) {
        if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, thread, &frame, &context, nullptr, SymFunctionTableAccess64,
                         SymGetModuleBase64, nullptr) ||
            frame.AddrPC.Offset == 0) {
            break;
        }
        char buffer[sizeof(SYMBOL_INFO) + 256] = {};
        SYMBOL_INFO *symbol = reinterpret_cast<SYMBOL_INFO *>(buffer);
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = 255;
        DWORD64 displacement = 0;
        IMAGEHLP_LINE64 line = {};
        line.SizeOfStruct = sizeof(line);
        DWORD line_displacement = 0;
        const char *name = SymFromAddr(process, frame.AddrPC.Offset, &displacement, symbol) ? symbol->Name : "?";
        if (SymGetLineFromAddr64(process, frame.AddrPC.Offset, &line_displacement, &line)) {
            std::printf("CRASH:   %s  %s:%lu\n", name, line.FileName, line.LineNumber);
        } else {
            std::printf("CRASH:   %s\n", name);
        }
    }
    std::fflush(stdout);
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

namespace {

enum class FlightOutcome { Won, Lost };

struct Step {
    std::string text;
};

struct Snapshot {
    uint8_t miss{0};
    uint8_t scen{0};
    SCState state;
    bool game_over{false};
    bool victory{false};
    std::vector<std::string> path;
};

} // namespace

// SCGameFlow with every screen, sound and wait replaced by a log line. The script interpreter itself (instruction table,
// tests, flags, mission choice, mission report, campaign changes) is the game's own code.
class HeadlessGameFlow : public SCGameFlow {
public:
    FlightOutcome outcome{FlightOutcome::Won};
    bool accept{true};
    // Missions that are always lost, whatever outcome is being explored (--lose).
    std::set<std::string> always_lost;
    // Pay of a won mission, in thousands, as its own script reports it (--pay, from the mission checks).
    std::map<std::string, int> mission_pay;
    // STAT[2] of a won mission (--pay lines with stat2=N), tested by gameflow opcode 37
    std::map<std::string, int> mission_stat2;
    bool strict_money{false};
    bool op37_failed{false};
    std::vector<std::string> events;
    std::vector<std::string> flights;
    bool victory{false};
    bool money_game_over{false};
    bool insurance_game_over{false};

    void initHeadless() {
        TreEntry *gameflowIFF = Assets.GetEntryByName(Assets.gameflow_filename);
        TreEntry *optionIFF = Assets.GetEntryByName(Assets.option_filename);
        this->optionParser.InitFromRam(optionIFF->data, optionIFF->size);
        this->gameFlowParser.InitFromRam(gameflowIFF->data, gameflowIFF->size);
        this->efect = nullptr;
    }

    // State at rest (no script running): enough to resume the campaign.
    Snapshot snapshot() const {
        Snapshot s;
        s.miss = this->current_miss;
        s.scen = this->current_scen;
        s.state = SCState::getInstance();
        s.game_over = this->isGameOver;
        s.victory = this->victory;
        return s;
    }

    void restore(const Snapshot &s) {
        this->current_miss = s.miss;
        this->current_scen = s.scen;
        SCState::getInstance() = s.state;
        this->isGameOver = s.game_over;
        this->victory = s.victory;
        this->next_miss = 0;
        this->efect = nullptr;
        this->currentOptCode = 0;
        this->missionToFly = nullptr;
        this->money_game_over = false;
        this->insurance_game_over = false;
        this->events.clear();
        this->flights.clear();
        this->pending_flights.clear();
    }

    // New game: same as SCMainMenu::OnStartNewGame (GameState.Reset, then init -> createMiss of node 0).
    void startNewGame() {
        GameState.Reset();
        this->current_miss = 0;
        this->current_scen = 0;
        this->createMiss();
        this->settle();
    }

    struct Choice {
        uint8_t sprite_id;
        std::vector<EFCT *> *script;
        std::string label;
    };

    // Hotspots of the current scene the player can click: the sprite exists in the scene's option data and its REQU
    // flags allow it (SCScene::init + SCZone::isActive).
    std::vector<Choice> choices() {
        std::vector<Choice> out;
        auto missIt = this->gameFlowParser.game.game.find(this->current_miss);
        if (missIt == this->gameFlowParser.game.game.end() || missIt->second == nullptr) {
            return out;
        }
        MISS *miss = missIt->second;
        if (this->current_scen >= miss->scen.size()) {
            return out;
        }
        GAMEFLOW_SCEN *scene = miss->scen[this->current_scen];
        auto optIt = this->optionParser.opts.find(scene->info.ID);
        if (optIt == this->optionParser.opts.end() || optIt->second == nullptr || optIt->second->foreground == nullptr) {
            return out;
        }
        for (auto sprite : scene->sprt) {
            uint8_t id = sprite->info.ID;
            auto sp = optIt->second->foreground->sprites.find(id);
            if (sp == optIt->second->foreground->sprites.end()) {
                continue;
            }
            if (sprite->efct == nullptr || sprite->efct->empty()) {
                continue;
            }
            animatedSprites anim;
            anim.requ = sprite->requ;
            SCZone zone;
            zone.sprite = &anim;
            bool active = zone.isActive(&GameState.requierd_flags);
            zone.sprite = nullptr;
            if (!active) {
                continue;
            }
            std::string label;
            if (sp->second->label != nullptr) {
                label = *sp->second->label;
            }
            out.push_back({id, sprite->efct, label});
        }
        return out;
    }

    uint8_t sceneId() {
        auto missIt = this->gameFlowParser.game.game.find(this->current_miss);
        if (missIt == this->gameFlowParser.game.game.end() || this->current_scen >= missIt->second->scen.size()) {
            return 255;
        }
        return missIt->second->scen[this->current_scen]->info.ID;
    }

    // Click: what SCGameFlow::clicked does, without the fade and the tune.
    void click(const Choice &c) {
        this->efect = c.script;
        this->currentSpriteId = c.sprite_id;
        this->currentOptCode = 0;
        this->runEffect();
        this->settle();
    }

    static std::string script(std::vector<EFCT *> *s) {
        std::string out;
        if (s == nullptr) return "(none)";
        for (auto e : *s) out += std::to_string(e->opcode) + ":" + std::to_string(e->value) + " ";
        return out;
    }

    // Raw data of one campaign node: its entry script and, per scene, each hotspot's REQU flags and script.
    void dumpNode(uint8_t id) {
        auto missIt = this->gameFlowParser.game.game.find(id);
        if (missIt == this->gameFlowParser.game.game.end()) {
            std::printf("node %d not found\n", id);
            return;
        }
        MISS *miss = missIt->second;
        if (id == 0) {
            for (size_t m = 0; m < this->gameFlowParser.game.mlst->data.size(); m++) {
                std::printf("MLST %zu %s\n", m, this->missionName((uint8_t)m).c_str());
            }
        }
        std::printf("NODE %d entry script: %s\n", id, script(miss->efct).c_str());
        // Campaign changes (APPLY_CHANGE, opcode 34) used by this node's scripts.
        std::set<int> changes;
        auto collect = [&](std::vector<EFCT *> *s) {
            if (s == nullptr) return;
            for (auto e : *s)
                if (e->opcode == 34) changes.insert(e->value);
        };
        collect(miss->efct);
        for (auto scene : miss->scen)
            for (auto sprite : scene->sprt) collect(sprite->efct);
        for (int c : changes) {
            auto it = this->gameFlowParser.game.stat.find((uint8_t)c);
            if (it == this->gameFlowParser.game.stat.end() || it->second == nullptr) continue;
            CHNG *chng = it->second;
            std::printf("  CHANGE %d:", c);
            if (chng->cash) std::printf(" cash op %d value %u (as signed %d)", chng->cash->op, chng->cash->value,
                                        (int32_t)chng->cash->value);
            if (chng->over) std::printf(" overhead op %d value %u (as signed %d)", chng->over->op, chng->over->value,
                                        (int32_t)chng->over->value);
            std::printf("\n");
        }
        for (auto scene : miss->scen) {
            auto optIt = this->optionParser.opts.find(scene->info.ID);
            std::printf("  SCENE %d", scene->info.ID);
            if (optIt != this->optionParser.opts.end() && optIt->second && optIt->second->tune)
                std::printf("  tune %d", (int)optIt->second->tune->ID);
            std::printf("\n");
            for (auto sprite : scene->sprt) {
                std::string label = "(not in scene art)";
                char where[96] = "";
                if (optIt != this->optionParser.opts.end() && optIt->second && optIt->second->foreground) {
                    auto sp = optIt->second->foreground->sprites.find(sprite->info.ID);
                    if (sp != optIt->second->foreground->sprites.end()) {
                        label = sp->second->label ? *sp->second->label : "";
                        // the hot spot (scene art's zone rectangle or quad), for driving the original's menus
                        if (sp->second->zone != nullptr) {
                            std::snprintf(where, sizeof(where), " at (%d,%d)-(%d,%d)", sp->second->zone->X1,
                                          sp->second->zone->Y1, sp->second->zone->X2, sp->second->zone->Y2);
                        } else if (sp->second->quad != nullptr) {
                            QUAD *q = sp->second->quad;
                            std::snprintf(where, sizeof(where), " quad (%d,%d) (%d,%d) (%d,%d) (%d,%d)", q->xa1, q->ya1,
                                          q->xa2, q->ya2, q->xb1, q->yb1, q->xb2, q->yb2);
                        }
                    }
                }
                label += where;
                if (optIt != this->optionParser.opts.end() && optIt->second && optIt->second->foreground) {
                    auto sp2 = optIt->second->foreground->sprites.find(sprite->info.ID);
                    if (sp2 != optIt->second->foreground->sprites.end() && sp2->second->tune)
                        label += " [click tune " + std::to_string((int)sp2->second->tune->ID) + "]";
                }
                std::string requ;
                if (sprite->requ) {
                    for (auto r : *sprite->requ) requ += std::to_string(r->op) + ":" + std::to_string(r->value) + " ";
                }
                std::printf("    sprite %d \"%s\" requ[%s] script: %s\n", sprite->info.ID, label.c_str(), requ.c_str(),
                            script(sprite->efct).c_str());
            }
        }
    }

    std::string missionName(uint8_t id) {
        auto mlst = this->gameFlowParser.game.mlst;
        if (mlst != nullptr && id < mlst->data.size() && mlst->data[id] != nullptr) {
            return *mlst->data[id];
        }
        return "?";
    }

protected:
    // Runs what runFrame would run once the screens are gone: pending flights, their reports, the next campaign node.
    void settle() {
        int guard = 0;
        while (guard++ < 64) {
            if (this->efect != nullptr && this->currentOptCode > 0 && !this->script_waiting) {
                this->runEffect();
                continue;
            }
            if (!this->pending_flights.empty()) {
                std::string name = this->pending_flights.front();
                this->pending_flights.erase(this->pending_flights.begin());
                this->landFlight(name);
                continue;
            }
            if (this->next_miss > 0) {
                this->current_miss = this->next_miss;
                this->next_miss = 0;
                this->current_scen = 0;
                this->events.push_back("-> node " + std::to_string(this->current_miss));
                this->createMiss();
                continue;
            }
            break;
        }
    }

    // The flight leaves once the script has ended (runFrame), and its report is applied when it comes back.
    std::vector<std::string> pending_flights;

    void flyMission(uint8_t) override {
        std::string name = this->missionToFly != nullptr ? this->missionToFly : "(none)";
        this->missionToFly = nullptr;
        this->next_miss = GameState.mission_id;
        this->pending_flights.push_back(name);
    }

    void landFlight(const std::string &name) {
        MissionReport report;
        report.mission_name = name;
        report.exit_code = 1;
        bool forced_loss = this->always_lost.count(name) > 0;
        if (this->outcome == FlightOutcome::Won && !forced_loss) {
            report.results[0] = 1;
            // STAT[2] (tested by gameflow opcode 37), as the recorded winning flight left it
            auto stat2 = this->mission_stat2.find(name);
            if (stat2 != this->mission_stat2.end()) {
                report.results[2] = stat2->second;
            }
            auto pay = this->mission_pay.find(name);
            if (pay != this->mission_pay.end()) {
                report.results[1] = (int16_t)pay->second;
            }
        }
        GameState.mission_report = report;
        this->applyMissionReport();
        std::string tag = (this->outcome == FlightOutcome::Won && !forced_loss ? "WON " : "LOST ") + name + " (#" +
                          std::to_string(GameState.mission_flyed) + ")";
        this->flights.push_back(tag);
        this->events.push_back("fly " + tag + " bank " + std::to_string(GameState.proj_cash / 1000) + "k overhead " +
                               std::to_string(GameState.over_head / 1000) + "k");
    }

    void createScen() override {}
    void playShot(uint8_t id) override { this->events.push_back("shot " + std::to_string(id)); }
    // A conversation that asks the player to take a contract sets mission_accepted to the answer (SCConvPlayer).
    void playConv(uint8_t id) override {
        this->events.push_back("conv " + std::to_string(id));
        GameState.mission_accepted = this->accept;
    }
    void playMapShot(std::vector<MAP_POINT *> *) override { this->events.push_back("map"); }
    void playMidGame(uint8_t id) override {
        this->events.push_back("midgame " + std::to_string(id));
        if (id == 36) {
            this->victory = true;
        }
    }
    void playCredits(bool the_end_only, bool) override {
        this->events.push_back(the_end_only ? "THE END" : "credits");
    }
    void playEndMission() override {
        // Loadout screen: the player leaves it by taking off.
        this->openTest(true, "WEAPON_LOADOUT");
        this->flyMission(0);
    }
    void lookAtLedger() override { this->events.push_back("ledger"); }
    void lookAtKillBoard() override { this->events.push_back("killboard"); }
    void viewCatalog() override { this->events.push_back("catalog"); }
    void opSetMusic(EFCT *) override {}
    void opTuneModifier(EFCT *instruction) override {
        if (this->scriptExecuting()) {
            GameState.tune_modifier = instruction->value;
        }
    }
    // --op37-failed: read gameflow opcode 37 as "last mission failed" (its meaning before commit 13210b0).
    void opIfLastMissSuccess(EFCT *instruction) override {
        if (this->op37_failed) {
            this->openTest(!GameState.mission_flyed_success[GameState.mission_flyed], "IF_LAST_MISS_FAILED");
            return;
        }
        SCGameFlow::opIfLastMissSuccess(instruction);
    }
    void opShowKillMarks(EFCT *) override {}
    void opLoadGame(EFCT *) override {}
    void opSaveGame(EFCT *) override {}
    void opCheckBalance(EFCT *instruction) override {
        if (!this->scriptExecuting()) {
            return;
        }
        if (GameState.lost_aircraft > 16) {
            this->insurance_game_over = true;
            SCGameFlow::opCheckBalance(instruction);
        } else if (GameState.proj_cash < 0) {
            // Without real mission pay (--pay) an empty bank is only reported; with --strict-money it ends the
            // campaign, as in the game.
            this->money_game_over = true;
            if (this->strict_money) {
                SCGameFlow::opCheckBalance(instruction);
                return;
            }
            this->events.push_back("WARNING bank below zero (" + std::to_string(GameState.cash) + ")");
        }
    }
};

static std::string stateKey(HeadlessGameFlow &flow) {
    SCState &gs = SCState::getInstance();
    std::ostringstream k;
    k << (int)flow.snapshot().miss << '/' << (int)flow.snapshot().scen << '|';
    std::set<int> flags;
    for (auto &f : gs.requierd_flags) {
        if (f.second) flags.insert(f.first);
    }
    for (int f : flags) k << f << ',';
    k << '|';
    std::set<int> won;
    for (auto &m : gs.mission_flyed_success) {
        if (m.second) won.insert(m.first);
    }
    for (int m : won) k << m << ',';
    k << '|' << gs.mission_accepted << '|' << (int)gs.mission_id << '|' << (int)gs.mission_flyed << '|'
      << gs.lost_aircraft;
    std::set<int> pilots;
    for (auto &p : gs.pilot_roaster) {
        if (p.second) pilots.insert(p.first);
    }
    k << '|';
    for (int p : pilots) k << p << ',';
    return k.str();
}

int runMissionCheck(const std::string &mission_file, float max_minutes, bool dump, bool strike);
extern bool g_strike_neutral;
extern float g_landing_test_sink;
extern bool g_autoland;

static bool loadAssets() {
    AssetManager &assets = AssetManager::getInstance();
    assets.SetBase("./assets");
    if (!assets.ReadISOImage("./SC.DAT")) {
        return false;
    }
    std::vector<std::string> cdTreFiles = {"BIGTRE.TRE", "LILTRE.TRE", "VOCLIST.TRE"};
    assets.init(cdTreFiles);
    assets.intel_root_path = "..\\..\\DATA\\INTEL\\";
    assets.mission_root_path = "..\\..\\DATA\\MISSIONS\\";
    assets.object_root_path = "..\\..\\DATA\\OBJECTS\\";
    assets.sound_root_path = "..\\..\\DATA\\SOUND\\";
    assets.texture_root_path = "..\\..\\DATA\\TXM\\";
    assets.gameflow_root_path = "..\\..\\DATA\\GAMEFLOW\\";
    assets.gameflow_filename = assets.gameflow_root_path + "GAMEFLOW.IFF";
    assets.optshps_filename = assets.gameflow_root_path + "OPTSHPS.PAK";
    assets.optpals_filename = assets.gameflow_root_path + "OPTPALS.PAK";
    assets.option_filename = assets.gameflow_root_path + "OPTIONS.IFF";
    assets.optfont_filename = assets.gameflow_root_path + "OPTFONT.IFF";
    assets.navmap_filename = "..\\..\\DATA\\COCKPITS\\NAVMAP.IFF";
    assets.conv_pak_filename = assets.gameflow_root_path + "CONVSHPS.PAK";
    assets.conv_data_filename = assets.gameflow_root_path + "CONVDATA.IFF";
    assets.conv_pal_filename = assets.gameflow_root_path + "CONVPALS.PAK";
    assets.txm_filename = assets.texture_root_path + "TXMPACK.PAK";
    assets.acc_filename = assets.texture_root_path + "ACCPACK.PAK";
    assets.convpak_filename = assets.gameflow_root_path + "CONV.PAK";
    return assets.GetEntryByName(assets.gameflow_filename) != nullptr;
}

int main(int argc, char *argv[]) {
#ifdef _WIN32
    SetUnhandledExceptionFilter(printCrashStack);
#endif
    size_t max_states = 200000;
    bool success_only = false;
    std::string report_file = "campaign_report.txt";
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--max-states" && i + 1 < argc) {
            max_states = std::stoul(argv[++i]);
        } else if (a == "--success-only") {
            success_only = true;
        } else if (a == "--report" && i + 1 < argc) {
            report_file = argv[++i];
        }
    }

    // Unbuffered, so a crash still leaves the engine's last lines in the log.
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // The engine prints a lot: keep it out of the report.
    std::fprintf(stderr, "Loading SC.DAT ...\n");
    if (!loadAssets()) {
        std::fprintf(stderr, "Could not load ./SC.DAT and the gameflow data.\n");
        return 2;
    }
    SCRenderer::setInstance(std::make_unique<SCRenderer>());

    for (int i = 1; i < argc; i++) {
        // --extract NAME.IFF OUT : save one mission file from SC.DAT, for inspection.
        // --list TEXT : print every archive entry whose name contains TEXT.
        if (std::string(argv[i]) == "--list" && i + 1 < argc) {
            for (auto &kv : AssetManager::getInstance().treEntries) {
                if (kv.first.find(argv[i + 1]) != std::string::npos) {
                    std::printf("%s %zu\n", kv.first.c_str(), (size_t)kv.second->size);
                }
            }
            return 0;
        }
        if (std::string(argv[i]) == "--extract" && i + 2 < argc) {
            std::string path = argv[i + 1];
            if (path.rfind("..\\..\\", 0) != 0) {
                path = AssetManager::getInstance().mission_root_path + path;
            }
            TreEntry *entry = AssetManager::getInstance().GetEntryByName(path);
            if (entry == nullptr) {
                std::fprintf(stderr, "%s not found\n", path.c_str());
                return 2;
            }
            std::ofstream f(argv[i + 2], std::ios::binary);
            f.write(reinterpret_cast<const char *>(entry->data), entry->size);
            return 0;
        }
        if (std::string(argv[i]) == "--mission" && i + 1 < argc) {
            float minutes = 40.0f;
            for (int j = 1; j < argc; j++) {
                if (std::string(argv[j]) == "--minutes" && j + 1 < argc) minutes = std::stof(argv[j + 1]);
            }
            // The flight model reads the screen size to scale the stick; the screen object is never opened.
            RSScreen::setInstance(std::make_unique<RSScreen>());
            std::fprintf(stderr, "init: config\n");
            Config::getInstance().load("./assets/config.ini");
            std::fprintf(stderr, "init: audio (dummy driver)\n");
            SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
            SDL_Init(SDL_INIT_AUDIO);
            RSMixer::getInstance().init();
            std::fprintf(stderr, "init: sounds\n");
            RSSound::getInstance().init();
            std::fprintf(stderr, "init: mission %s\n", argv[i + 1]);
            bool dump = false;
            bool strike = false;
            for (int j = 1; j < argc; j++) {
                if (std::string(argv[j]) == "--dump-progs") dump = true;
                if (std::string(argv[j]) == "--strike") strike = true;
                if (std::string(argv[j]) == "--autoland") g_autoland = true;
                // --landing-test SINK: drop the player on its start runway at SINK m/s and report the touchdown
                if (std::string(argv[j]) == "--landing-test" && j + 1 < argc) {
                    g_landing_test_sink = std::stof(argv[j + 1]);
                }
                // --strike-neutral: also destroy neutral (team 0) ground objects that run a script when destroyed
                if (std::string(argv[j]) == "--strike-neutral") {
                    strike = true;
                    g_strike_neutral = true;
                }
            }
            return runMissionCheck(argv[i + 1], minutes, dump, strike);
        }
    }

    HeadlessGameFlow flow;
    flow.initHeadless();
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "--dump-node" && i + 1 < argc) {
            flow.dumpNode((uint8_t)std::stoi(argv[i + 1]));
            return 0;
        }
    }
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "--pay" && i + 1 < argc) {
            // Lines like: RESULT MISN-1A.IFF mode=air status=WON reg0=1 pay=2500k ...
            std::ifstream in(argv[i + 1]);
            std::string line;
            while (std::getline(in, line)) {
                size_t r = line.find("RESULT ");
                size_t p = line.find(" pay=");
                if (r == std::string::npos || p == std::string::npos) continue;
                std::string mname = line.substr(r + 7, line.find(' ', r + 7) - (r + 7));
                int pay = std::atoi(line.c_str() + p + 5);
                flow.mission_pay[mname] = pay;
                // optional STAT[2] of the flight (tested by gameflow opcode 37)
                size_t s2 = line.find(" stat2=");
                if (s2 != std::string::npos) {
                    flow.mission_stat2[mname] = std::atoi(line.c_str() + s2 + 7);
                }
            }
            std::fprintf(stderr, "Mission pay read for %zu missions\n", flow.mission_pay.size());
        }
        if (std::string(argv[i]) == "--strict-money") {
            flow.strict_money = true;
        }
        if (std::string(argv[i]) == "--op37-failed") {
            flow.op37_failed = true;
        }
        if (std::string(argv[i]) == "--lose" && i + 1 < argc) {
            std::stringstream list(argv[i + 1]);
            std::string item;
            while (std::getline(list, item, ',')) {
                if (item.find(".IFF") == std::string::npos) item += ".IFF";
                flow.always_lost.insert(item);
                std::fprintf(stderr, "Always lost: %s\n", item.c_str());
            }
        }
    }
    flow.startNewGame();

    Snapshot start = flow.snapshot();
    start.path.push_back("new game: " + [&] {
        std::string s;
        for (auto &e : flow.events) s += e + "; ";
        return s;
    }());

    // Best first: the state with the most missions won is expanded first, then the shortest path.
    auto progress = [](const Snapshot &s) {
        int won = 0;
        for (auto &m : s.state.mission_flyed_success) {
            if (m.second) won++;
        }
        return won;
    };
    struct QueueItem {
        int won;
        size_t depth;
        size_t order;
        bool operator<(const QueueItem &o) const {
            if (won != o.won) return won < o.won;
            if (depth != o.depth) return depth > o.depth;
            return order > o.order;
        }
    };
    std::vector<Snapshot> store;
    std::priority_queue<QueueItem> queue;
    std::set<std::string> seen;
    seen.insert(stateKey(flow));
    store.push_back(start);
    queue.push({progress(start), start.path.size(), 0});
    int best_won = 0;
    std::vector<std::string> best_path;

    std::vector<std::string> victory_path;
    std::vector<std::string> victory_flights;
    std::map<std::string, int> missions_won_seen;
    std::map<std::string, int> missions_lost_seen;
    std::map<std::string, std::vector<std::string>> dead_ends;
    std::map<std::string, int> game_over_kinds;
    std::set<int> nodes_seen;
    size_t expanded = 0;

    while (!queue.empty() && expanded < max_states) {
        Snapshot cur = std::move(store[queue.top().order]);
        queue.pop();
        expanded++;
        if (progress(cur) > best_won) {
            best_won = progress(cur);
            best_path = cur.path;
        }
        flow.restore(cur);
        nodes_seen.insert(cur.miss);
        auto cs = flow.choices();
        bool progressed = false;
        for (auto &c : cs) {
            std::vector<std::pair<FlightOutcome, bool>> outcomes = {{FlightOutcome::Won, true},
                                                                    {FlightOutcome::Won, false}};
            if (!success_only) {
                outcomes.push_back({FlightOutcome::Lost, true});
                outcomes.push_back({FlightOutcome::Lost, false});
            }
            for (auto [oc, accept] : outcomes) {
                flow.restore(cur);
                flow.outcome = oc;
                flow.accept = accept;
                uint8_t scene_before = flow.sceneId();
                flow.click(c);
                bool flew = !flow.flights.empty();
                if (!flew && oc == FlightOutcome::Lost) {
                    continue; // same as the Won branch
                }
                for (auto &f : flow.flights) {
                    std::string name = f.substr(f.find(' ') + 1);
                    if (f.rfind("WON", 0) == 0) missions_won_seen[name]++;
                    else missions_lost_seen[name]++;
                }
                std::string key = stateKey(flow);
                Snapshot next = flow.snapshot();
                next.path = cur.path;
                std::string step = "node " + std::to_string(cur.miss) + " scene " + std::to_string(scene_before) +
                                   " click sprite " + std::to_string(c.sprite_id) +
                                   (c.label.empty() ? "" : " \"" + c.label + "\"") +
                                   (accept ? "" : " [answers no]") + ": ";
                for (auto &e : flow.events) step += e + "; ";
                next.path.push_back(step);
                if (flow.victory) {
                    if (victory_path.empty()) {
                        victory_path = next.path;
                        for (auto &p : next.path) {
                            size_t pos = 0;
                            while ((pos = p.find("fly ", pos)) != std::string::npos) {
                                size_t end = p.find(';', pos);
                                victory_flights.push_back(p.substr(pos + 4, end - pos - 4));
                                pos = end;
                            }
                        }
                    }
                    continue;
                }
                if (flow.snapshot().game_over) {
                    std::string kind = flow.money_game_over       ? "out of money"
                                       : flow.insurance_game_over ? "too many aircraft lost"
                                                                  : "player dead / other";
                    game_over_kinds[kind]++;
                    continue;
                }
                if (seen.insert(key).second) {
                    int won = progress(next);
                    size_t depth = next.path.size();
                    store.push_back(std::move(next));
                    queue.push({won, depth, store.size() - 1});
                    progressed = true;
                }
            }
        }
        if (cs.empty()) {
            dead_ends["node " + std::to_string(cur.miss) + " scene " + std::to_string(flow.sceneId())] = cur.path;
        }
        (void)progressed;
        if (!victory_path.empty() && success_only) {
            break;
        }
    }

    std::ofstream out(report_file);
    auto both = [&](const std::string &s) {
        out << s << "\n";
        std::fprintf(stderr, "%s\n", s.c_str());
    };
    both("=== Strike Commander headless campaign check ===");
    both("States explored: " + std::to_string(expanded) + ", distinct states: " + std::to_string(seen.size()) +
         (queue.empty()                          ? " (search complete)"
          : (success_only && !victory_path.empty()) ? " (stopped at the first victory)"
                                                    : " (stopped at --max-states)"));
    both("Campaign nodes reached: " + std::to_string(nodes_seen.size()));
    both(std::string("VICTORY ENDING REACHABLE: ") + (victory_path.empty() ? "NO" : "YES"));
    if (!victory_path.empty()) {
        both("Missions flown on the shortest winning path (" + std::to_string(victory_flights.size()) + "):");
        for (auto &f : victory_flights) both("  " + f);
        out << "\nShortest winning path, step by step:\n";
        for (auto &p : victory_path) out << "  " << p << "\n";
    }
    if (victory_path.empty()) {
        both("Furthest progress: " + std::to_string(best_won) + " missions won. Path to it:");
        for (auto &p : best_path) both("  " + p);
    }
    both("Game-over endings reached while exploring:");
    for (auto &g : game_over_kinds) both("  " + g.first + ": " + std::to_string(g.second));
    both("Distinct missions flown anywhere in the graph: " + std::to_string(missions_won_seen.size()));
    out << "\nMissions seen (won branches):\n";
    for (auto &m : missions_won_seen) out << "  " << m.first << "\n";
    both("Scenes with nothing to click (dead ends): " + std::to_string(dead_ends.size()));
    for (auto &d : dead_ends) {
        out << "\nDead end at " << d.first << ", reached by:\n";
        for (auto &p : d.second) out << "    " << p << "\n";
    }
    both("Full report: " + report_file);
    return victory_path.empty() ? 1 : 0;
}
