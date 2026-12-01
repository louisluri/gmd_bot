#include "env.hpp"
#include "socket.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <chrono>
#include <cstdint>

using namespace geode::prelude;
using namespace rl;

class $modify(MyGameLayer, GJBaseGameLayer) 
{
    void update(float dt) 
    {
        // Allow non-gameplay layers to update normally
        if (!PlayLayer::get()) 
        {
            GJBaseGameLayer::update(dt);
            return;
        }

        static auto last_time = std::chrono::steady_clock::now();
        static int total_updates = 0;
        static int successful_updates = 0;

        if (settings.debug_logging)
        {
            total_updates++;
            auto now = std::chrono::steady_clock::now();
            double elapsed = std::chrono::duration<double>(now - last_time).count();
            if (elapsed >= 5.0)
            {
                log::info("Updates/sec: {:.1f}", total_updates / elapsed);
                log::info("Successful steps/sec: {:.1f}", successful_updates / elapsed);
                total_updates = 0;
                successful_updates = 0;
                last_time = now;
            }
        }
        

        if (sim.frame_requested || sim.terminal_requested) 
        {
            capture_and_send_data();
        }

        // Check whether Python sent a command
        receive_python_input();

        // Wait for Python to request a step
        if (!sim.step_requested) {return;}

		sim.step_requested = false;

        // Only send input when the button state changes
        if (sim.jump_requested != sim.jump_held) 
        {
            sim.injecting_input = true;
            handleButton(sim.jump_requested, 1, true);
            sim.injecting_input = false;

            sim.jump_held = sim.jump_requested;
    	}

        // Advance the simulation
        GJBaseGameLayer::update(settings.step_dt);

        if (settings.debug_logging) {successful_updates++;}

        // request another frame
        sim.frame_requested = true;
        capture_and_send_data();
    }

	void handleButton(bool down, int button, bool player1) 
    {
        // Ignore real gameplay inputs during simulation
        if (!sim.injecting_input) {return;}

        // Otherwise process the input normally
        GJBaseGameLayer::handleButton(down, button, player1);
    }
};

class $modify(MyPlayLayer, PlayLayer)
{
    bool init(GJGameLevel* level, bool dontCreateObjects) 
    {
        icon_manager.capture();
        icon_manager.apply_defaults();

        if (!PlayLayer::init(level, dontCreateObjects)) 
        {
            icon_manager.restore();
            return false;
        }

        if (m_progressBar) {m_progressBar->setVisible(false);}

        // settings that may have been changed
        load_settings();

        // Set up socket
        initialize_socket();

        // initialize a texture to load new frames into
        initialize_texture();

        reset_sim();

        sim.injecting_input = true;
        GJBaseGameLayer::handleButton(false, 1, true);
        sim.injecting_input = false;

        return true;
    }

    void resetLevel()
    {
        PlayLayer::resetLevel();
        if (settings.debug_logging) {log::info("resetLevel hook called");}

        sim.injecting_input = true;
        GJBaseGameLayer::handleButton(false, 1, true);
        sim.injecting_input = false;

        reset_sim();
    }
    
    void destroyPlayer(PlayerObject* player, GameObject* cause) 
    {
        bool wasDead = m_playerDied;

        terminal_progress = static_cast<uint32_t>(getCurrentPercent() * 100.0f);

        PlayLayer::destroyPlayer(player, cause);

        // Only report a death if the player actually died
        if (!wasDead && m_playerDied) 
        {
            dead = true;
            sim.terminal_requested = true;
            sim.reset_pending = true;

            if (settings.debug_logging) {log::info("Player actually died!");}
        }
    }

    void levelComplete() 
    {
        if (settings.debug_logging) {log::info("Level complete hook called!");}

        terminal_progress = 10000; // 100%
        won = true;
        sim.terminal_requested = true;
        sim.reset_pending = true;

        resetLevel(); // my reset level hook
    }

    void onQuit() 
    {
        if (python_socket != INVALID_SOCKET) 
        {
            if (!sim.terminal_requested) 
            {
                terminal_progress = static_cast<uint32_t>(getCurrentPercent() * 100.0f);
            }
            quit = true;
            sim.terminal_requested = true;

            capture_and_send_data();
        }

        icon_manager.restore();
        
        PlayLayer::onQuit();
    }
};