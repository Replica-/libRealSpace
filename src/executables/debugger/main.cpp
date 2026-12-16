//
//  main.cpp
//  libRealSpace
//
//  Created by Fabien Sanglard on 1/25/2014.
//  Copyright (c) 2014 Fabien Sanglard. All rights reserved.
//

#include "../../strike_commander/precomp.h"
#include <csignal>
#include "DebugGame.h"
#include "DebugScreen.h"
#include "DebugEmptyActivity.h"
#include "DebugStrike.h"
#include "../../engine/gametimer.h"
#include "../../engine/desktoptimer.h"
#define FLOPPY 0

// --headless: every frame is exactly 1/60 s of game time (frame-numbered test scripts then mean the same simulated
// moment on any machine, however fast it renders)
class HeadlessTimer : public Timer {
public:
    HeadlessTimer() { m_fixedDeltaTime = 1.0f / 60.0f; }
    void update() override {
        m_deltaTime = m_fixedDeltaTime;
        m_totalTime += m_fixedDeltaTime;
        m_frameCount++;
        // SC_REALTIME=1: no faster than real time, so the music and sound (played on the audio clock) keep pace with
        // the game, as in a recording of the original (SC_WAV)
        static const bool paced = std::getenv("SC_REALTIME") != nullptr;
        if (paced) {
            static const uint64_t start = SDL_GetTicks64();
            uint64_t due = start + (uint64_t) (m_totalTime * 1000.0);
            uint64_t now = SDL_GetTicks64();
            if (due > now) {
                SDL_Delay((uint32_t) (due - now));
            }
        }
    }
    float getDeltaTime() const override { return m_fixedDeltaTime; }
    double getTotalTime() const override { return m_totalTime; }
    uint32_t getFrameCount() const override { return m_frameCount; }
    bool shouldSimulate() override { return true; }
    float getFixedDeltaTime() const override { return m_fixedDeltaTime; }
};


int main(int argc, char* argv[]) {
    // SC_SEED=N: another random sequence (the default, never seeded, is the same in every run)
    if (const char *seed = std::getenv("SC_SEED")) {
        std::srand((unsigned) std::atoi(seed));
    }
    // --headless: hidden window and no sound (SDL's dummy audio driver), for scripted test runs
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "--headless") {
            DebugScreen::headless = true;
            SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
            SDL_SetHint(SDL_HINT_AUDIODRIVER, "dummy");
#ifdef _WIN32
            // no Windows error dialog if a scripted run crashes
            SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
            // print the crash address (offset in debugger.exe, for llvm-symbolizer) instead
            SetUnhandledExceptionFilter([](EXCEPTION_POINTERS *info) -> LONG {
                uintptr_t address = (uintptr_t) info->ExceptionRecord->ExceptionAddress;
                uintptr_t base = (uintptr_t) GetModuleHandleA(nullptr);
                fprintf(stderr, "CRASH: exception 0x%08lX at debugger.exe+0x%llX\n",
                        (unsigned long) info->ExceptionRecord->ExceptionCode, (unsigned long long) (address - base));
                // values on the faulting thread's stack that point into debugger.exe's code: likely return addresses
                IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *) (base + ((IMAGE_DOS_HEADER *) base)->e_lfanew);
                uintptr_t end = base + nt->OptionalHeader.SizeOfImage;
                uintptr_t *sp = (uintptr_t *) info->ContextRecord->Rsp;
                int shown = 0;
                for (int i = 0; i < 2048 && shown < 24; i++) {
                    uintptr_t v = sp[i];
                    if (v > base + 0x1000 && v < end) {
                        fprintf(stderr, "CRASH stack [rsp+0x%X]: +0x%llX\n", i * 8, (unsigned long long) (v - base));
                        shown++;
                    }
                }
                fflush(stderr);
                return EXCEPTION_EXECUTE_HANDLER;
            });
            // abort() (and std::terminate, an uncaught exception) ends in a fail-fast (0xC0000409) that skips the
            // filter above, but raises SIGABRT first: print the calling thread's return addresses there
            signal(SIGABRT, [](int) {
                void *frames[48];
                USHORT n = RtlCaptureStackBackTrace(0, 48, frames, nullptr);
                uintptr_t base = (uintptr_t) GetModuleHandleA(nullptr);
                fflush(stdout);
                fprintf(stderr, "CRASH: abort on thread %lu\n", (unsigned long) GetCurrentThreadId());
                for (USHORT i = 0; i < n; i++) {
                    uintptr_t v = (uintptr_t) frames[i];
                    HMODULE module = nullptr;
                    char name[MAX_PATH] = "?";
                    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR) v, &module)) {
                        GetModuleFileNameA(module, name, MAX_PATH);
                    }
                    const char *file = strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name;
                    fprintf(stderr, "CRASH abort [%u]: %s+0x%llX\n", i, file,
                            (unsigned long long) (v - (module ? (uintptr_t) module : base)));
                }
                fflush(stderr);
            });
#endif
        }
    }
    if (DebugScreen::headless) {
        GameTimer::getInstance().setTimer(std::make_unique<HeadlessTimer>());
    } else {
        GameTimer::getInstance().setTimer(std::make_unique<DesktopTimer>());
    }
    SCRenderer::setInstance(std::make_unique<SCRenderer>());
    RSScreen::setInstance(std::make_unique<DebugScreen>());
    GameEngine::setInstance(std::make_unique<DebugGame>());
    RSScreen &screen = RSScreen::instance();  
    Loader& loader = Loader::getInstance();
    AssetManager& assets = AssetManager::getInstance();
    Config &config = Config::getInstance();
    config.load("./assets/config.ini");
    // SC_WINDOW=WxH sets the window (default 1200x800); 4:3 (e.g. 1200x900) shows the 320x200 screens as the
    // original did on a 4:3 monitor, as sc.exe's 800x600 default does
    int width = 1200;
    int height = 800;
    if (const char *win = std::getenv("SC_WINDOW")) {
        int w = 0, h = 0;
        if (sscanf(win, "%dx%d", &w, &h) == 2 && w > 0 && h > 0) {
            width = w;
            height = h;
        }
    }
    screen.init(width,height,0);
    if (DebugScreen::headless) {
        const char *audio_driver = SDL_GetCurrentAudioDriver();
        SDL_Window *window = SDL_GL_GetCurrentWindow();
        bool shown = window != nullptr && (SDL_GetWindowFlags(window) & SDL_WINDOW_SHOWN) != 0;
        printf("HEADLESS: window %s, audio driver %s\n", shown ? "SHOWN" : "hidden",
               audio_driver != nullptr ? audio_driver : "none");
    }
    assets.SetBase("./assets");
    loader.init();
    screen.is_spfx_finished = DebugScreen::headless;
    while (!screen.is_spfx_finished) {
        screen.fxTurnOnTv();
        screen.refresh();
        SDL_PumpEvents();
    }
    loader.startLoading([&assets](Loader* loader) {
        loader->setProgress(0.0f);
        RSFontManager& FontManager = RSFontManager::getInstance();
        // Load all TREs and PAKs
        std::vector<std::string> cdTreFiles = {
            "BIGTRE.TRE",
            "LILTRE.TRE",
        };
        loader->setProgress(10.0f);
        assets.ReadISOImage("./SC.DAT");
        loader->setProgress(20.0f);
        assets.init(cdTreFiles);
        loader->setProgress(30.0f);
        
        loader->setProgress(35.0f);
        FontManager.init();
        loader->setProgress(40.0f);
        GameEngine *game = &GameEngine::instance();
        game->let_mouse_escape = true;
        loader->setProgress(100.0f);
    });
    
     
    // Boucle de chargement
    while (!loader.isLoadingComplete()) {
        loader.runFrame();
        screen.refresh();
        SDL_Delay(10);
        SDL_PumpEvents();
    }
    loader.close();
    
    GameEngine *game = &GameEngine::instance();
    DebugEmptyActivity *main = new DebugEmptyActivity();
    game->init();
    main->init();
    game->addActivity(main);
    // --autotest SCRIPT MISSION: fly MISSION at once and run SCRIPT (DebugStrike::autotestTick)
    for (int i = 1; i + 2 < argc; i++) {
        if (std::string(argv[i]) == "--autotest") {
            DebugStrike::autotest_script = argv[i + 1];
            DebugStrike::autotest_mission = argv[i + 2];
            static_cast<DebugGame *>(game)->testMissionSC();
        }
    }
    game->run();
    return EXIT_SUCCESS;
}