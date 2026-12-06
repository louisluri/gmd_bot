#include "env.hpp"
#include "socket.hpp"
#include "capture.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GameManager.hpp>

#include <string_view>
#include <chrono>
#include <cstdint>
#include <vector>

using namespace geode::prelude;
using namespace rl;

class $modify(MyGameLayer, GJBaseGameLayer) 
{
    struct Fields
    {
        float accumulated_dt = 0.0f;
    };

    void handleButton(bool down, int button, bool player1) 
    {
        // Ignore real gameplay inputs during simulation
        if (!sim.injecting_input)
        {
            if (settings.record_mode) {sim.jump_requested = down;}
            return;
        }

        // Otherwise process the input normally
        GJBaseGameLayer::handleButton(down, button, player1);
    }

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

        if (!settings.record_mode)
        {
            if (sim.first_frame_requested) 
            {
                if (capture_and_send_data())
                {sim.first_frame_requested = false;}
                m_fields->accumulated_dt = 0.0f;
            }

            // Check whether Python sent a command
            receive_python_input();
        }
        else 
        {
            if (!sim.reset_pending)
            {
                if (sim.first_frame_requested)
                {
                    capture_frame();
                    record_frame(false);
                    sim.first_frame_requested = false;
                    m_fields->accumulated_dt = 0.0f;
                }
                sim.step_requested = true;
            }
        }

        if (settings.synchronous)
        {
            m_fields->accumulated_dt = std::min(
                m_fields->accumulated_dt + dt,
                settings.step_dt * 2
            );
        }
        
        // Wait for Python to request a step
        if (!sim.step_requested) {return;}

        if (settings.synchronous)
        {
            if (m_fields->accumulated_dt < settings.step_dt)
            {
                return;
            }
            else
            {
                m_fields->accumulated_dt -= settings.step_dt;
            }
        }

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

        if (!settings.record_mode)
        {
            if (terminal.requested) {send_terminal_packet();}
            else {capture_and_send_data();}
        }
        else
        {
            capture_frame();
            record_frame(sim.jump_held);

            if (terminal.requested) {terminal_recording();}
        }
    }
};

class $modify(MyPlayLayer, PlayLayer)
{
    struct Fields
    {
        std::vector<StartPosObject*> start_positions;
        std::vector<uint32_t> start_percents;
        size_t current_sp = 0;
    };

    uint32_t get_progress(uint32_t percent)
    {
        if (percent < m_fields->start_percents[m_fields->current_sp])
        {
            log::error("Current progress is less than start progress: {}, {}", 
                percent, m_fields->start_percents[m_fields->current_sp]);
            return 0;
        }

        return percent - m_fields->start_percents[m_fields->current_sp];
    }

    uint32_t position_to_percent(float x)
    {
        if (m_levelLength <= 0.0f)
        {
            log::error("Invalid level length");
            return 0;
        }

        if (x > m_levelLength || x < 0)
        {
            log::error("Player x position is outside of level bounds: {}", x);
        }

        return static_cast<uint32_t>(std::clamp(x / m_levelLength, 0.0f, 1.0f) * 10000.0f);
    }

    void load_start_positions()
    {
        m_fields->start_positions.clear();
        m_fields->start_percents.clear();
        m_fields->current_sp = 0;

        auto positions = getStartPosObjectsForCurrentMode();

        m_fields->start_positions.push_back(nullptr); // Normal level start
        m_fields->start_percents.push_back(0);

        if (!positions) {return;}

        for (size_t i = 0; i < positions->count(); ++i) 
        {
            StartPosObject* startpos = static_cast<StartPosObject*>(positions->objectAtIndex(i));

            m_fields->start_positions.push_back(startpos);

            if (m_levelLength <= 0.0f) 
            {
                log::error("Level length returning 0!");
                m_fields->start_percents.push_back(0);
            }
            else if (!startpos) 
            {
                m_fields->start_percents.push_back(0);
            }
            else
            {
                m_fields->start_percents.push_back(position_to_percent(startpos->getPosition().x));
            }
        }

        if (m_fields->start_percents.size() != m_fields->start_positions.size())
        {
            log::error("Start-position arrays have different sizes");
        }
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) 
    {
        reset_mod();

        // settings that may have been changed
        load_settings();
        
        icon_manager.capture();
        icon_manager.apply_defaults();

        if (!PlayLayer::init(level, dontCreateObjects)) 
        {
            icon_manager.restore();
            return false;
        }

        if (m_progressBar) {m_progressBar->setVisible(false);}

        load_start_positions();

        if (!settings.record_mode)
        {
            initialize_socket(); // Set up socket
        }

        // initialize a texture to load new frames into
        initialize_texture();

        return true;
    }

    void resetLevel()
    {
        if (settings.debug_logging) {log::info("resetLevel hook called");}

        sim.injecting_input = true;
        GJBaseGameLayer::handleButton(false, 1, true);
        sim.injecting_input = false;

        if (!settings.use_startpos || m_fields->start_positions.empty()) 
        {
            setActiveStartPosObject(nullptr); // start at the beginning always
            PlayLayer::resetLevel();
        }
        else
        {
            m_fields->current_sp = (m_fields->current_sp + 1) % m_fields->start_positions.size();

            auto startPos = m_fields->start_positions[m_fields->current_sp];

            if (startPos == m_startPosObject) 
            {
                // Avoid switchToStartPosObject() recursively calling resetLevel().
                PlayLayer::resetLevel();
            }
            else 
            {
                // nullptr means the normal level beginning.
                switchToStartPosObject(startPos);
            }
        }

        reset_sim();
    }
    
    void destroyPlayer(PlayerObject* player, GameObject* cause) 
    {
        bool wasDead = m_playerDied;

        terminal.progress = get_progress(position_to_percent(m_player1->getPositionX()));

        PlayLayer::destroyPlayer(player, cause);

        // Only report a death if the player actually died
        if (!wasDead && m_playerDied) 
        {
            terminal.dead = true;
            terminal.requested = true;
            sim.reset_pending = true;

            if (settings.debug_logging) {log::info("Player actually died!");}
        }
    }

    void playEndAnimationToPos(cocos2d::CCPoint position)
    {
        if (settings.debug_logging) {log::info("End anim hook called!");}

        terminal.progress = get_progress(10000); // 100%
        terminal.won = true;
        terminal.requested = true;
        sim.reset_pending = true;

        PlayLayer::playEndAnimationToPos(position);
    }

    void levelComplete() 
    {
        if (settings.debug_logging) {log::info("Level complete hook called!");}

        resetLevel(); // my reset level hook
    }

    void onQuit() 
    {
        if (python_socket != INVALID_SOCKET) 
        {
            if (!terminal.requested) 
            {
                terminal.progress = get_progress(static_cast<uint32_t>(getCurrentPercent() * 100.0f));
            }
            terminal.quit = true;
            terminal.requested = true;

            send_terminal_packet();
        }

        m_fields->start_positions.clear();
        m_fields->start_percents.clear();
        m_fields->current_sp = 0;

        icon_manager.restore();
        
        PlayLayer::onQuit();

        reset_mod();
    }
};

class $modify(GameManager) 
{
    bool getGameVariable(char const* key) 
    {
        std::string_view id(key);

        if (
            id == "0177" || // CBS
            id == "0176" || // COS
            id == "0040" || // Show Percentage
            id == "0115" || // Show FPS
            id == "0179" || // Hitboxes on Death
            id == "0129" || // Disable Portal Guide
            id == "0060" || // Default Mini Icon
            id == "0096" || // Switch Wave Trail Color	false
            id == "0061" || // Switch Spider Teleport Color	false
            id == "0062" || // Switch Dash Fire Color	false
            id == "0145" || // Show Time	false
            id == "0144" || // Audio Visualizer
            id == "0197"	// Disable Wave Trail
        )
        {
            return false;
        }

        if (
            id == "0014" || // Disable Explosion Shake
            id == "0072" || // Disable Gravity Effect
            id == "0081" || // Disable Shake Effects
            id == "0172" || // Disable Shake (2.2)
            id == "0130" || // Enable Orb Guide
            id == "0140" || // Disable Orb Scale
            id == "0141" || // Disable Trigger Orb Scale
            id == "0134" ||	// Hide Attempts
            id == "0207" || // Disable Death Markers
            id == "0196" || // Disable Player Trail
            id == "0135" 	// Hide Practice Attempts
        )
        {
            return true;
        }

        return GameManager::getGameVariable(key);
    }
};