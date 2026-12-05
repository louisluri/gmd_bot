#include "env.hpp"
#include "socket.hpp"
#include "capture.hpp"

#include <Geode/Geode.hpp>

using namespace geode::prelude;

namespace rl
{
    RLSettings settings;       
    IconManager icon_manager{};
    SimulationState sim;
    TerminalState terminal;
    
    void IconManager::capture() 
    {
        if (captured) {return;}

        auto gm = GameManager::get();

        player = gm->getPlayerFrame();
        ship = gm->getPlayerShip();
        ball = gm->getPlayerBall();
        bird = gm->getPlayerBird();
        dart = gm->getPlayerDart();
        robot = gm->getPlayerRobot();
        spider = gm->getPlayerSpider();
        swing = gm->getPlayerSwing();
        jetpack = gm->getPlayerJetpack();
        color = gm->getPlayerColor();
        color2 = gm->getPlayerColor2();
        glow = gm->getPlayerGlow();
        trail = gm->getPlayerStreak();
        ship_fire = gm->getPlayerShipFire();

        captured = true;
    }

    void IconManager::restore() 
    {
        if (!captured) {return;}

        auto gm = GameManager::get();

        gm->setPlayerFrame(player);
        gm->setPlayerShip(ship);
        gm->setPlayerBall(ball);
        gm->setPlayerBird(bird);
        gm->setPlayerDart(dart);
        gm->setPlayerRobot(robot);
        gm->setPlayerSpider(spider);
        gm->setPlayerSwing(swing);
        gm->setPlayerJetpack(jetpack);
        gm->setPlayerColor(color);
        gm->setPlayerColor2(color2);
        gm->setPlayerGlow(glow);
        gm->setPlayerStreak(trail);
        gm->setPlayerShipStreak(ship_fire);

        captured = false;
    }

    void IconManager::apply_defaults() 
    {
        auto gm = GameManager::get();

        gm->setPlayerFrame(1);
        gm->setPlayerShip(1);
        gm->setPlayerBall(1);
        gm->setPlayerBird(1);
        gm->setPlayerDart(1);
        gm->setPlayerRobot(1);
        gm->setPlayerSpider(1);
        gm->setPlayerSwing(1);
        gm->setPlayerJetpack(1);
        gm->setPlayerColor(0);
        gm->setPlayerColor2(3);
        gm->setPlayerGlow(false);
        gm->setPlayerStreak(1);
        gm->setPlayerShipStreak(1);
    }
}

void rl::load_settings()
{
    auto* mod = Mod::get();

    settings.port = static_cast<int>(
        mod->getSettingValue<int64_t>("port")
    );

    settings.step_dt = 1.0f / static_cast<int>(
        mod->getSettingValue<int64_t>("step-size")
    );

    settings.render_scale = static_cast<int>(
        mod->getSettingValue<int64_t>("render-scale")
    );

    settings.debug_logging =
        mod->getSettingValue<bool>("debug-logging");

    settings.use_startpos = 
        mod->getSettingValue<bool>("use-startpos");

    settings.record_mode = 
        mod->getSettingValue<bool>("record-mode");

    settings.synchronous = 
        mod->getSettingValue<bool>("synchronous");
}

void rl::reset_mod()
{
    // Close Python connection
    if (python_socket != INVALID_SOCKET) {
        closesocket(python_socket);
        python_socket = INVALID_SOCKET;
    }

    // Close listening socket
    if (sock != INVALID_SOCKET) {
        closesocket(sock);
        sock = INVALID_SOCKET;
    }

    // Clean up Winsock
    if (socket_initialized) {
        WSACleanup();
        socket_initialized = false;
    }

    // Reset connection state
    p_socket_initialized = false;

    // Release texture
    if (texture) {
        texture->release();
        texture = nullptr;
    }

    gray.clear();

    // Reset simulation
    sim = SimulationState{};

    // Reset terminal state
    terminal = TerminalState{};

    icon_manager.restore();

    log::info("RL mod successfully reset!");
}

void rl::reset_sim()
{
    sim.jump_requested = false;
    sim.jump_held = false;
    sim.step_requested = false;
    sim.injecting_input = false;
    sim.frame_requested = true;
    sim.reset_pending = false;
}

void rl::reset_terminal()
{
    terminal.requested = false;
    terminal.dead = false;
    terminal.won = false;
    terminal.quit = false;
    terminal.progress = 0;
}