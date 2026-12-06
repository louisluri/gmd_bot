#pragma once

#include<cstdint>

namespace rl
{
    struct RLSettings 
    {
        int port = 5555;
        float step_dt = 1.0f / 240.0f;
        int render_scale = 4;
        bool debug_logging = false;
        bool use_startpos = true;
        bool record_mode = false;
        bool synchronous = false;
    };

    struct IconManager 
    {
        int player;
        int ship;
        int ball;
        int bird;
        int dart;
        int robot;
        int spider;
        int swing;
        int jetpack;
        int color;
        int color2;
        bool glow;
        int trail;
        int ship_fire;

        bool captured = false;

        void capture();
        void restore();
        void apply_defaults();
    };

	struct SimulationState 
	{
        bool jump_requested = false;
		bool jump_held = false;
		bool step_requested = false;
		bool injecting_input = false;
        bool first_frame_requested = false;
        bool reset_pending = false;
    };

    struct TerminalState
    {
        bool requested = false;
        bool dead = false;
        bool won = false;
        bool quit = false;
        uint32_t progress = 0;
    };  

    extern RLSettings settings;
    extern IconManager icon_manager;
    extern SimulationState sim;
    extern TerminalState terminal;

    void load_settings();
    void reset_mod();
    void reset_sim();
    void reset_terminal();
}