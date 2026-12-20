// frontend_check: plays a timed script on the remake's real front end (intro, main menu, game flow, conversations,
// cutscenes, file requester...) in a hidden window, and saves screenshots, the sound and optionally a video, to
// compare with the original DOS game run by scripts/run_original.ps1 (same script commands).
//
//   frontend_check.exe SCRIPT OUTDIR [--realtime] [--video] [--sc] [--midgame N]
//
// --sc starts the Strike Commander front end (its intro, then the main menu) as the original's SCCD.EXE -g does;
// without it the start is neosc's: the CD movie and the game choice menu, as the original's plain SCCD.EXE.
// --midgame N plays campaign cutscene N (MID_N.IFF; 34 = MID_4.IFF) as the game flow does, then the main menu.
//
// Script lines "<ms> <command> [args]", times in milliseconds from the end of loading (wall clock with --realtime,
// else frames x 1/60 s; it runs on while the ESC options menu freezes the game):
//   <ms> move X Y            cursor to X,Y in the game's 320x200 picture
//   <ms> click X Y [right]   move there, press and release (held 6 frames)
//   <ms> key NAME            press and release a key (SDL key names: Escape, Return, Space, A, F1, Up...)
//   <ms> down NAME / up NAME
//   <ms> type STRING         typed text (SDL_TEXTINPUT, for name fields; run_original.ps1 presses the keys)
//   <ms> shot NAME           OUTDIR/NAME.bmp, the 320x200 picture (window 1280x960 read back and scaled down)
//   <ms> skip                end the current cutscene (the original: ESC; the remake: what SKIP SCENE does)
//   <ms> flag N V            mission flag N = V in the flight in progress
//   <ms> exit N              end the flight in progress with exit code N (3 = the player killed)
//   <ms> quit
// Lines starting with # are ignored.
//
// --realtime: the game runs at wall-clock speed (needed for the sound: SDL's audio thread runs in real time);
//   without it every frame is 1/60 s of game time and the run is as fast as the machine allows.
// The whole sound output (music + effects + speech) is written to OUTDIR/sound.wav (44.1 kHz stereo) when
// --realtime is given; --video pipes the picture at 30 fps to ffmpeg (OUTDIR/video.mp4), muxed with the sound.
//
// Run from a folder with ./SC.DAT and ./assets, like neosc. Exit code 0 when the script ran to its end.

#include "../../strike_commander/precomp.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <mutex>
#include <map>
#include "../../engine/desktoptimer.h"
#include "../../engine/gametimer.h"
#include "../../engine/EventManager.h"
#include "../../strike_commander/SCGameEngine.h"
#include "../../tactical_operation/TOGameSelectMenu.h"
#include "../../realspace/SCAnimationArchive.h"
#include <SDL2/SDL_mixer_ext.h>

namespace {

class HeadlessTimer : public Timer {
public:
    HeadlessTimer() { m_fixedDeltaTime = 1.0f / 60.0f; }
    void update() override {
        m_deltaTime = m_fixedDeltaTime;
        m_totalTime += m_fixedDeltaTime;
        m_frameCount++;
    }
    float getDeltaTime() const override { return m_fixedDeltaTime; }
    double getTotalTime() const override { return m_totalTime; }
    uint32_t getFrameCount() const override { return m_frameCount; }
    bool shouldSimulate() override { return true; }
    float getFixedDeltaTime() const override { return m_fixedDeltaTime; }
};

struct Command {
    int at{0};
    std::string cmd;
    std::string arg;
};

// ---- sound: SDL_mixer's post-mix callback copies the final mix into a WAV file
std::mutex g_wavLock;
FILE *g_wav = nullptr;
uint32_t g_wavBytes = 0;
bool g_wavRunning = false;

void writeWavHeader(FILE *f, uint32_t dataBytes) {
    auto u32 = [f](uint32_t v) { fwrite(&v, 4, 1, f); };
    auto u16 = [f](uint16_t v) { fwrite(&v, 2, 1, f); };
    fseek(f, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, f);
    u32(36 + dataBytes);
    fwrite("WAVEfmt ", 1, 8, f);
    u32(16);
    u16(1);
    u16(2);
    u32(44100);
    u32(44100 * 4);
    u16(4);
    u16(16);
    fwrite("data", 1, 4, f);
    u32(dataBytes);
}

void postMix(void *, Uint8 *stream, int len) {
    std::lock_guard<std::mutex> lock(g_wavLock);
    if (g_wav != nullptr && g_wavRunning) {
        fwrite(stream, 1, (size_t) len, g_wav);
        g_wavBytes += (uint32_t) len;
    }
}

void closeWav() {
    std::lock_guard<std::mutex> lock(g_wavLock);
    if (g_wav != nullptr) {
        writeWavHeader(g_wav, g_wavBytes);
        fclose(g_wav);
        g_wav = nullptr;
    }
}

class FrontendEngine : public SCGameEngine {
public:
    std::vector<Command> commands;
    std::string outDir;
    bool video{false};

    void pumpEvents() override {
        GameEngine::pumpEvents();
        const int ms = (int) (this->clock() * 1000.0);
        this->frames++;
        // keys pressed by "key" are let go 4 frames later
        for (auto it = this->pendingUp.begin(); it != this->pendingUp.end();) {
            if (this->frames >= it->second) {
                EventManager::getInstance().injectKey(it->first, false);
                it = this->pendingUp.erase(it);
            } else {
                ++it;
            }
        }
        while (this->next < this->commands.size() && this->commands[this->next].at <= ms) {
            this->runCommand(this->commands[this->next], ms);
            this->next++;
        }
        if (this->next >= this->commands.size() && this->pendingUp.empty() && !this->quitting) {
            this->quitting = true;
        }
        // the scripted cursor and buttons replace the real mouse
        Point2D p{this->mouseX, this->mouseY};
        this->lastControllerPosition = p;
        Mouse.setPosition(p);
        Mouse.setVisible(true);
        for (int i = 0; i < 3; i++) {
            MouseButton::EventType e = MouseButton::NONE;
            if (this->buttonDown[i] && !this->buttonWasDown[i]) {
                e = MouseButton::PRESSED;
            } else if (!this->buttonDown[i] && this->buttonWasDown[i]) {
                e = MouseButton::RELEASED;
            }
            Mouse.buttons[i].event = e;
            this->buttonWasDown[i] = this->buttonDown[i];
        }
        if (this->releaseAt > 0 && this->frames >= this->releaseAt) {
            this->buttonDown[0] = this->buttonDown[2] = false;
            this->releaseAt = 0;
        }
    }

    bool finished() const { return this->quitting; }
    bool realtime{false};
    // script clock: wall time (--realtime) or frames x 1/60 s; it runs on while the options menu freezes the game clock
    double clock() const {
        if (this->realtime) {
            return (SDL_GetTicks64() - this->startTicks) / 1000.0;
        }
        return this->frames / 60.0;
    }
    Uint64 startTicks{0};

protected:
    void beforeSwap() override {
        int w = 0, h = 0;
        SDL_GL_GetDrawableSize(Screen->getSDLWindow(), &w, &h);
        const double t = this->clock();
        if (!this->shotName.empty() || this->videoPipe != nullptr || (this->video && this->videoPipe == nullptr)) {
            std::vector<unsigned char> pixels((size_t) w * h * 3);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadBuffer(GL_BACK);
            glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
            if (!this->shotName.empty()) {
                this->saveShot(pixels, w, h);
            }
            if (this->video) {
                this->writeVideo(pixels, w, h, t);
            }
        }
        if (this->quitting) {
            this->finish(0);
        }
    }

private:
    int frames{0};
    size_t next{0};
    int mouseX{160};
    int mouseY{100};
    bool buttonDown[3]{false, false, false};
    bool buttonWasDown[3]{false, false, false};
    int releaseAt{0};
    std::vector<std::pair<SDL_Scancode, int>> pendingUp;
    std::string shotName;
    bool quitting{false};
    FILE *videoPipe{nullptr};
    long videoFrames{0};

    static SDL_Scancode scancode(const std::string &key) {
        // run_original.ps1's key names, so one script drives both games
        static const std::map<std::string, std::string> names = {
            {"esc", "Escape"}, {"enter", "Return"}, {"bksp", "Backspace"}, {"backspace", "Backspace"},
            {"pgup", "PageUp"}, {"pgdn", "PageDown"}, {"ins", "Insert"}, {"del", "Delete"}, {"ctrl", "Left Ctrl"},
            {"alt", "Left Alt"}, {"shift", "Left Shift"}, {"rshift", "Right Shift"}};
        auto it = names.find(key);
        const std::string name = it != names.end() ? it->second : key;
        SDL_Scancode sc = SDL_GetScancodeFromName(name.c_str());
        if (sc == SDL_SCANCODE_UNKNOWN) {
            printf("unknown key '%s'\n", name.c_str());
        }
        return sc;
    }

    void runCommand(const Command &c, int ms) {
        std::istringstream in(c.arg);
        printf("%7d ms  %s %s\n", ms, c.cmd.c_str(), c.arg.c_str());
        fflush(stdout);
        if (c.cmd == "move" || c.cmd == "click") {
            std::string right;
            in >> this->mouseX >> this->mouseY >> right;
            if (c.cmd == "click") {
                this->buttonDown[right == "right" ? 2 : 0] = true;
                this->releaseAt = this->frames + 6;
            }
        } else if (c.cmd == "key") {
            SDL_Scancode sc = scancode(c.arg);
            EventManager::getInstance().injectKey(sc, true);
            this->pendingUp.push_back({sc, this->frames + 4});
            // the keydown event too, for screens that listen to events (text fields, key callbacks)
            SDL_Event ev{};
            ev.type = SDL_KEYDOWN;
            ev.key.keysym.scancode = sc;
            ev.key.keysym.sym = SDL_GetKeyFromScancode(sc);
            ev.key.state = SDL_PRESSED;
            SDL_PushEvent(&ev);
        } else if (c.cmd == "down" || c.cmd == "up") {
            EventManager::getInstance().injectKey(scancode(c.arg), c.cmd == "down");
        } else if (c.cmd == "text" || c.cmd == "type") {
            SDL_Event ev{};
            ev.type = SDL_TEXTINPUT;
            snprintf(ev.text.text, sizeof(ev.text.text), "%s", c.arg.c_str());
            SDL_PushEvent(&ev);
        } else if (c.cmd == "shot") {
            this->shotName = c.arg;
        } else if (c.cmd == "skip") {
            // the original's ESC on a cutscene; here ESC opens the options menu, whose SKIP SCENE stops the activity
            this->stopTopActivity();
        } else if (c.cmd == "flag") {
            // flag N V: mission flag N = V in the flight in progress (the original: the flag words under the
            // debugger, scripts/dosbox_x/m2_flags.py); MISN-1A's flag 13 wins it
            int n = 0, v = 0;
            SCStrike *strike = this->hasActivity() ? dynamic_cast<SCStrike *>(this->getCurrentActivity()) : nullptr;
            if (std::sscanf(c.arg.c_str(), "%d %d", &n, &v) != 2 || strike == nullptr || !strike->setMissionFlag(n, v)) {
                printf("flag %s: no flight or no such flag\n", c.arg.c_str());
            }
        } else if (c.cmd == "exit") {
            // exit N: the flight ends with exit code N (3 = killed: midgame 33; the original: set_flag.py exit 3)
            SCStrike *strike = this->hasActivity() ? dynamic_cast<SCStrike *>(this->getCurrentActivity()) : nullptr;
            if (strike == nullptr || !strike->endMissionWithCode((uint8_t) std::atoi(c.arg.c_str()))) {
                printf("exit %s: no flight\n", c.arg.c_str());
            }
        } else if (c.cmd == "quit") {
            this->quitting = true;
        } else if (c.cmd == "music") {
            // music SET TRACK: stop, then play track TRACK of the game flow bank's music set SET (tune identification:
            // the sound goes to sound.wav, to be matched against the original's recording)
            int set = 0, track = 0;
            if (std::sscanf(c.arg.c_str(), "%d %d", &set, &track) == 2) {
                RSMixer &mixer = RSMixer::getInstance();
                mixer.stopMusic();
                mixer.switchBank(1);
                mixer.music->SelectSet(1, (size_t) set);
                mixer.playMusic((uint32_t) track);
            }
        } else if (c.cmd == "video" || c.cmd == "mem" || c.cmd == "wav") {
            // run_original.ps1 commands with no meaning here
        } else {
            printf("unknown command '%s'\n", c.cmd.c_str());
        }
    }

    void saveShot(const std::vector<unsigned char> &rgb, int w, int h) {
        // the window is 1280x960, 4:3 like the picture: take the centre pixel of each 4 x 4.8 block
        SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 320, 200, 24, SDL_PIXELFORMAT_RGB24);
        for (int y = 0; y < 200; y++) {
            for (int x = 0; x < 320; x++) {
                int sx = (x * w) / 320 + w / 640;
                int sy = h - 1 - ((y * h) / 200 + h / 400);
                const unsigned char *p = &rgb[((size_t) sy * w + sx) * 3];
                unsigned char *d = (unsigned char *) s->pixels + (size_t) y * s->pitch + x * 3;
                d[0] = p[0];
                d[1] = p[1];
                d[2] = p[2];
            }
        }
        std::string path = this->outDir + "/" + this->shotName + ".bmp";
        SDL_SaveBMP(s, path.c_str());
        SDL_FreeSurface(s);
        printf("          shot %s\n", path.c_str());
        this->shotName.clear();
    }

    void writeVideo(const std::vector<unsigned char> &rgb, int w, int h, double t) {
        if (this->videoPipe == nullptr) {
            char cmd[1024];
            snprintf(cmd, sizeof(cmd),
                     "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb24 -s 320x200 -r 30 -i - -vf vflip "
                     "-c:v libx264 -preset veryfast -crf 16 -pix_fmt yuv420p \"%s/video_raw.mp4\"",
                     this->outDir.c_str());
            this->videoPipe = _popen(cmd, "wb");
        }
        // one 320x200 frame per 1/30 s of game time (repeated if the game ran slower)
        std::vector<unsigned char> frame320((size_t) 320 * 200 * 3);
        for (int y = 0; y < 200; y++) {
            for (int x = 0; x < 320; x++) {
                int sx = (x * w) / 320 + w / 640;
                int sy = (y * h) / 200 + h / 400;
                memcpy(&frame320[((size_t) y * 320 + x) * 3], &rgb[((size_t) sy * w + sx) * 3], 3);
            }
        }
        while (this->videoFrames < (long) (t * 30.0)) {
            fwrite(frame320.data(), 1, frame320.size(), this->videoPipe);
            this->videoFrames++;
        }
    }

    void finish(int code) {
        g_wavRunning = false;
        closeWav();
        if (this->videoPipe != nullptr) {
            _pclose(this->videoPipe);
            this->videoPipe = nullptr;
        }
        printf("frontend_check: done (%d frames, %.1f s of game time)\n", this->frames,
               GameTimer::getInstance().getTimer()->getTotalTime());
        fflush(stdout);
        exit(code);
    }
};

}  // namespace

int main(int argc, char *argv[]) {
    if (argc < 3) {
        printf("usage: frontend_check SCRIPT OUTDIR [--realtime] [--video]\n");
        return 2;
    }
    bool realtime = false;
    bool video = false;
    bool scStart = false;  // --sc: the Strike Commander front end at once (intro, main menu), as SCCD.EXE -g
    int midgameId = -1;    // --midgame N: that campaign cutscene, then the main menu
    for (int i = 3; i < argc; i++) {
        realtime |= std::string(argv[i]) == "--realtime";
        video |= std::string(argv[i]) == "--video";
        scStart |= std::string(argv[i]) == "--sc";
        if (std::string(argv[i]) == "--midgame" && i + 1 < argc) midgameId = std::atoi(argv[++i]);
    }
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
    std::srand(1);
    Config &config = Config::getInstance();
    config.load("./assets/config.ini");
    if (realtime) {
        GameTimer::getInstance().setTimer(std::make_unique<DesktopTimer>());
    } else {
        GameTimer::getInstance().setTimer(std::make_unique<HeadlessTimer>());
    }
    SCRenderer::setInstance(std::make_unique<SCRenderer>());
    RSScreen::setInstance(std::make_unique<RSScreen>());
    GameEngine::setInstance(std::make_unique<FrontendEngine>());
    FrontendEngine *game = static_cast<FrontendEngine *>(&GameEngine::instance());
    game->outDir = argv[2];
    game->video = video;
    std::filesystem::create_directories(game->outDir);
    std::ifstream script(argv[1]);
    if (!script) {
        printf("cannot read %s\n", argv[1]);
        return 2;
    }
    std::string line;
    while (std::getline(script, line)) {
        std::istringstream in(line);
        Command c;
        if (!(in >> c.at >> c.cmd) || c.cmd.empty() || line[line.find_first_not_of(" \t")] == '#') {
            continue;
        }
        std::getline(in, c.arg);
        c.arg.erase(0, c.arg.find_first_not_of(" \t"));
        while (!c.arg.empty() && (c.arg.back() == '\r' || c.arg.back() == ' ')) {
            c.arg.pop_back();
        }
        std::transform(c.cmd.begin(), c.cmd.end(), c.cmd.begin(), ::tolower);
        game->commands.push_back(c);
    }
    std::stable_sort(game->commands.begin(), game->commands.end(),
                     [](const Command &a, const Command &b) { return a.at < b.at; });

    RSScreen &screen = RSScreen::instance();
    Loader &loader = Loader::getInstance();
    AssetManager &assets = AssetManager::getInstance();
    config.setString("Window", "fullscreen", "false");
    screen.init(1280, 960, false);  // 4:3: the 320x200 picture fills the window (4 x 4.8 pixels each)
    SDL_HideWindow(screen.getSDLWindow());
    config.setInt("Window", "width", screen.width);
    config.setInt("Window", "height", screen.height);
    screen.is_spfx_finished = true;
    assets.SetBase("./assets");
    loader.init();
    loader.startLoading([](Loader *loader) {
        AssetManager &assets = AssetManager::getInstance();
        std::vector<std::string> cdTreFiles = {"BIGTRE.TRE", "LILTRE.TRE", "VOCLIST.TRE"};
        assets.ReadISOImage("./SC.DAT");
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
        assets.optfont_filename = assets.gameflow_root_path + "OPTFONT.IFF";
        assets.navmap_filename = "..\\..\\DATA\\COCKPITS\\NAVMAP.IFF";
        assets.conv_pak_filename = assets.gameflow_root_path + "CONVSHPS.PAK";
        assets.option_filename = assets.gameflow_root_path + "OPTIONS.IFF";
        assets.conv_data_filename = assets.gameflow_root_path + "CONVDATA.IFF";
        assets.conv_pal_filename = assets.gameflow_root_path + "CONVPALS.PAK";
        assets.txm_filename = assets.texture_root_path + "TXMPACK.PAK";
        assets.acc_filename = assets.texture_root_path + "ACCPACK.PAK";
        assets.convpak_filename = assets.gameflow_root_path + "CONV.PAK";
        RSMixer::getInstance().init();
        RSFontManager::getInstance().init();
        ConvAssetManager::getInstance().init();
        RSSound::getInstance().init();
        loader->setProgress(100.0f);
    });
    while (!loader.isLoadingComplete()) {
        loader.runFrame();
        screen.refresh();
        SDL_PumpEvents();
    }
    if (realtime) {
        std::string path = game->outDir + "/sound.wav";
        g_wav = fopen(path.c_str(), "wb");
        if (g_wav != nullptr) {
            writeWavHeader(g_wav, 0);
            g_wavRunning = true;
            Mix_SetPostMix(postMix, nullptr);
        }
    }
    game->realtime = realtime;
    game->startTicks = SDL_GetTicks64();
    game->let_mouse_escape = true;  // never grab or move the real mouse pointer
    game->init();
    // the same start as neosc (sc/main.cpp)
    if (midgameId >= 0) {
        SCMainMenu *mainMenu = new SCMainMenu();
        mainMenu->init();
        game->addActivity(mainMenu);
        // as SCGameFlow::playMidGame
        std::string file = "./assets/MID_" + std::to_string(midgameId == 34 ? 4 : midgameId) + ".IFF";
        SCAnimationArchive archive;
        std::vector<MIDGAME_SHOT *> shots;
        if (!archive.LoadFromFile(file.c_str(), shots)) {
            printf("frontend_check: cannot load %s\n", file.c_str());
            return 2;
        }
        SCAnimationPlayer *midgame = new SCAnimationPlayer();
        midgame->init();
        midgame->midgames_shots[1] = shots;
        for (auto shot : shots) midgame->resetShot(shot);
        midgame->appendFadeOut();
        game->addActivity(midgame);
    } else if (SCFlicPlayer::IsAvailable() && !scStart) {
        TOGameSelectMenu *select = new TOGameSelectMenu();
        select->init();
        game->addActivity(select);
        SCFlicPlayer *flic = new SCFlicPlayer();
        flic->init();
        game->addActivity(flic);
    } else {
        SCMainMenu *mainMenu = new SCMainMenu();
        mainMenu->init();
        game->addActivity(mainMenu);
        SCAnimationPlayer *intro = new SCAnimationPlayer();
        intro->init();
        game->addActivity(intro);
    }
    game->run();
    printf("frontend_check: the game loop ended before the script\n");
    closeWav();
    return 1;
}
