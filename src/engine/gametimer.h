#pragma once

#include "timer.h"
#include <memory>

class GameTimer {
public:
    static GameTimer& getInstance() {
        static GameTimer instance;
        return instance;
    }
    
    void setTimer(std::unique_ptr<Timer> timer) {
        m_timer = std::move(timer);
    }
    
    Timer* getTimer() const {
        return m_timer.get();
    }
    
    // Raccourcis pratiques
    void update() {
        if (m_timer) m_timer->update();
    }
    
    // Inside a simulation tick (SimScope) the time step is the fixed tick, else the rendered frame's time.
    float getDeltaTime() const {
        if (m_inSim) {
            return SIM_DT;
        }
        return m_timer ? m_timer->getDeltaTime() : 0.0f;
    }

    // The rendered frame's time, whatever scope.
    float getFrameDeltaTime() const {
        return m_timer ? m_timer->getDeltaTime() : 0.0f;
    }

    // The simulation (flight models, AI, weapons, mission) ticks at a fixed rate, independent of the renderer:
    // STRIKE.EXE steps everything once per drawn frame by the frame time DS:322F, which its frame timer (5b34:07b2)
    // sets to 1/fps truncated to 1/256 s with fps clamped to 25: at most 25.6 steps a second of 10/256 s each. The
    // remake always steps 10/256 s, and draws in between with the state interpolated (simAlpha).
    static constexpr float SIM_DT = 10.0f / 256.0f;
    static constexpr float SIM_HZ = 256.0f / 10.0f;
    static constexpr int SIM_MAX_TICKS_PER_FRAME = 8;

    // Adds this frame's time and returns the ticks now due (at most SIM_MAX_TICKS_PER_FRAME; a longer stall drops
    // the extra time rather than running the simulation in a burst).
    int takeSimTicks() {
        m_simAccumulator += getFrameDeltaTime();
        int ticks = (int) (m_simAccumulator / SIM_DT);
        if (ticks > SIM_MAX_TICKS_PER_FRAME) {
            ticks = SIM_MAX_TICKS_PER_FRAME;
            m_simAccumulator = 0.0f;
        } else {
            m_simAccumulator -= (float) ticks * SIM_DT;
        }
        return ticks;
    }

    // How far the rendered frame lies between the last tick (0) and the next one (1).
    float simAlpha() const {
        float a = m_simAccumulator / SIM_DT;
        return a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
    }

    void resetSimClock() { m_simAccumulator = 0.0f; }

    // Marks the code run inside one simulation tick: getDeltaTime() gives SIM_DT there.
    class SimScope {
    public:
        SimScope() : m_previous(GameTimer::getInstance().m_inSim) { GameTimer::getInstance().m_inSim = true; }
        ~SimScope() { GameTimer::getInstance().m_inSim = m_previous; }
        SimScope(const SimScope &) = delete;
        SimScope &operator=(const SimScope &) = delete;
    private:
        bool m_previous;
    };
    bool inSim() const { return m_inSim; }
    
    bool shouldSimulate() {
        return m_timer ? m_timer->shouldSimulate() : false;
    }
    
    float getFixedDeltaTime() const {
        return m_timer ? m_timer->getFixedDeltaTime() : 1.0f / 30.0f;
    }
    
private:
    GameTimer() = default;
    std::unique_ptr<Timer> m_timer;
    float m_simAccumulator{0.0f};
    bool m_inSim{false};
};
