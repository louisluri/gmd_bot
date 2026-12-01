#pragma once

#include<cstdint>

namespace rl
{
    struct RLSettings 
    {
        int port = 5555;
        bool debug_logging = false;
        float step_dt = 1.0f / 240.0f;
        int render_scale = 4;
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
        bool frame_requested = false;
        bool terminal_requested = false;
        bool reset_pending = false;
    };

    extern RLSettings settings;
    extern IconManager icon_manager;
    extern SimulationState sim;

    extern bool dead;
    extern bool won;
    extern bool quit;
    extern uint32_t terminal_progress;
}

void load_settings();

void reset_mod();

void reset_sim();