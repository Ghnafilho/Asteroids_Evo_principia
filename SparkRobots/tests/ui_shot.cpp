// Renderiza as telas principais numa janela oculta e salva PNGs (conferência visual).
// Uso: ui_shot <pasta de saída>
#include <string>
#include <climits>
#include "raylib.h"
#include "config.hpp"
#include "world.hpp"
#include "ui.hpp"
#include "rng.hpp"

static void shot(const std::string& path, auto draw) {
    for (int i = 0; i < 3; i++) { BeginDrawing(); draw(); EndDrawing(); }
    Image img = LoadImageFromScreen();
    ExportImage(img, path.c_str());
    UnloadImage(img);
}

int main(int argc, char** argv) {
    std::string out = argc > 1 ? argv[1] : ".";
    rng_seed(7);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(1600, 900, "ui_shot");
    std::vector<Texture2D> tex = { LoadTexture("../assets/millenium.png"), LoadTexture("../assets/asteroid.png"), LoadTexture("../assets/xwing.png") };

    Config cfg;
    UiState ui;
    ui_init(ui, cfg);
    ui_layout(ui);
    ui.saves[(int)FitnessMode::Corners] = { true, 152, 10, 88 };
    ui.saves[(int)FitnessMode::Speed]   = { true, 12, 10, 32 };
    shot(out + "/1_start.png", [&]{ ui_draw_start(ui); });

    // treino no modo Corners
    apply_mode_defaults(cfg, FitnessMode::Corners);
    cfg.draw_debug = true;
    NetLayout L{ 6, 9, 0.0f };
    World w(cfg, L, tex, {}, {}, false);
    w.update_n(120);
    ui.screen = Screen::Training;
    ui.pending_fitness = ui.fitness_active = (int)FitnessMode::Corners;
    ui.pending_hidden = ui.hidden_active = 6;
    ui.has_champion = true;
    ui.hist_avg = { 100, 300, 2000, 2500, 5000 }; ui.hist_best = { 500, 900, 10400, 10600, 20800 }; ui.hist_champ = { 300, 600, 8000, 9000, 15000 };
    ui.genocide_gens = { 3 };
    shot(out + "/2_training_corners.png", [&]{
        ui_draw_background(ui);
        BeginMode2D(ui.cam); w.Draw(true, -1); w.DrawExtra(); EndMode2D();
        ui_draw_overlay(ui, cfg, &w);
    });

    // sandbox no modo OwnGoal
    Config sc = cfg;
    apply_mode_defaults(sc, FitnessMode::OwnGoal);
    sc.bot_count = 1; sc.asteroid_count = 4; sc.gen_duration = INT_MAX;
    NetLayout LO{ 6, 9, 0.3f };
    World s(sc, LO, tex, {}, {}, false);
    s.start_food_mode();
    s.add_food({ 300, 300 }); s.add_food({ 1200, 700 }); s.add_food({ 900, 200 });
    s.update_n(60);
    ui.screen = Screen::Sandbox;
    ui.sandbox_mode = (int)FitnessMode::OwnGoal;
    ui.selected_bot = 0;
    shot(out + "/3_sandbox_owngoal.png", [&]{
        ui_draw_background(ui);
        BeginMode2D(ui.cam); s.Draw(true, 0); s.DrawExtra(); EndMode2D();
        ui_draw_overlay(ui, sc, &s);
    });

    ui_unload(ui);
    CloseWindow();
    return 0;
}
