#include <vector>
#include <memory>
#include <algorithm>
#include <chrono>
#include <thread>
#include <ctime>
#include <cmath>
#include "raylib.h"
#include "config.hpp"
#include "world.hpp"
#include "evolution.hpp"
#include "neuralnet.hpp"
#include "logger.hpp"
#include "threads.hpp"
#include "rng.hpp"
#include "ui.hpp"

using namespace std;
using Clock = chrono::steady_clock;

// Estado da execução: universo (mundos em paralelo), população e log.
struct Sim {
    Config cfg;
    NetLayout layout;
    vector<Texture2D> textures;
    vector<unique_ptr<World>> universe;
    vector<Individual> pop;            // população atual (bot i de cada mundo = pop[i])
    int generation = 1;
    EvoLogger log;
    Individual champion;               // campeão da última geração avaliada
    StagnationMonitor stagnation;

    void build_universe() {
        vector<Genome> genomes;
        vector<int> roles;
        for (auto& ind : pop) { genomes.push_back(ind.genes); roles.push_back(ind.role); }

        universe.clear();
        for (int i = 0; i < cfg.world_count; i++)
            universe.push_back(make_unique<World>(cfg, layout, textures, genomes, roles, i == 0 && cfg.player_active));

        // 1ª geração: os genomas aleatórios nascem no mundo 0 e são copiados para os demais
        if (pop.empty() && !universe.empty()) {
            for (auto& b : universe[0]->getBots()) {
                Individual ind;
                ind.genes = b.get_genome();
                pop.push_back(std::move(ind));
                genomes.push_back(pop.back().genes);
            }
            for (int i = 1; i < cfg.world_count; i++)
                universe[i] = make_unique<World>(cfg, layout, textures, genomes, roles, false);
        }
    }

    bool finished() const {
        return all_of(universe.begin(), universe.end(), [](auto& w) { return w->isFinished(); });
    }
};

static void restart(Sim& sim, UiState& ui) {
    sim.layout.hidden = ui.pending_hidden;
    sim.cfg.hidden_neurons = ui.pending_hidden;
    sim.cfg.fitness = (FitnessMode)ui.pending_fitness;
    ui.fitness_active = ui.pending_fitness;
    // genes mutados em média nunca passam do tamanho do genoma
    sim.cfg.ops.expected_mut_genes = min(sim.cfg.ops.expected_mut_genes, (double)sim.layout.genome_size());
    sim.generation = 1;
    sim.pop.clear();
    sim.champion = Individual{};
    sim.stagnation.reset();
    ui.cataclysms = 0;
    ui.stagnant_for = 0;
    ui.cataclysm_gens.clear();
    sim.build_universe();
    sim.log.open(sim.cfg, sim.layout);
    ui.hist_avg.clear();
    ui.hist_best.clear();
    ui.hist_champ.clear();
    ui.diversity = 0;
    ui.selected_bot = -1;
    ui.generation = 1;
    ui.hidden_active = sim.layout.hidden;
    ui.genome_size = sim.layout.genome_size();
    ui.log_dir = sim.log.path().string();
}

// fim de geração: agrega scores, atualiza históricos, registra, evolui e cria o novo universo
static void next_generation(Sim& sim, UiState& ui) {
    vector<vector<float>> per_world;
    double alive_sum = 0;
    for (auto& w : sim.universe) {
        per_world.push_back(w->getScores());
        alive_sum += w->getAlive();
    }
    vector<float> scores = aggregate_scores(per_world);

    // hereditariedade: cada indivíduo acumula seus scores (janela da média móvel)
    const size_t window = (size_t)max(1, sim.cfg.ma_window);
    // reavaliação do campeão anterior (clone com ROLE_CHAMPION): score novo, sem viés de seleção
    double champ_reeval = NAN;
    for (size_t i = 0; i < sim.pop.size() && i < scores.size(); i++)
        if (sim.pop[i].role == ROLE_CHAMPION) champ_reeval = scores[i];
    for (size_t i = 0; i < sim.pop.size() && i < scores.size(); i++)
        sim.pop[i].record(scores[i], (int)window);

    const Individual& champ = sim.pop[find_champion(sim.pop)];
    sim.champion = champ;

    double pop_mean = 0;
    for (float x : scores) pop_mean += x;
    pop_mean /= max<size_t>(1, scores.size());
    const double champ_est = champion_estimate(champ, pop_mean);

    GenStats st = compute_stats(sim.generation, scores, alive_sum / sim.universe.size());
    st.champion_ma     = champ_est;
    st.champion_evals  = (int)champ.history.size();
    st.champion_reeval = champ_reeval;
    st.diversity       = genetic_diversity(sim.pop);
    ui.diversity       = (float)st.diversity;

    // estagnação: reconstrói a população quando a média não melhora há N gerações
    bool cataclysm = sim.stagnation.update(st.avg, sim.cfg.stagnation_patience);
    st.cataclysm = cataclysm;
    ui.stagnant_for = sim.stagnation.since;
    if (cataclysm) {
        ui.cataclysms++;
        ui_toast(ui, TextFormat("Stagnation: population rebuilt at generation %d", sim.generation));
    }

    sim.log.log_generation(st, sim.cfg, sim.layout);
    sim.log.log_bots(sim.generation, scores);
    // só salva campeões com a janela completa: um score de 1 avaliação (sortudo) não vira recorde
    if (champ.history.size() >= window)
        sim.log.save_best(champ.genes, sim.layout, champ_est, sim.generation);

    ui.hist_avg.push_back((float)st.avg);
    ui.hist_best.push_back((float)st.best);
    // linha do campeão: reavaliação sem viés (na 1ª geração ainda não existe; usa a estimativa)
    ui.hist_champ.push_back((float)(std::isnan(champ_reeval) ? champ_est : champ_reeval));
    if (cataclysm) ui.cataclysm_gens.push_back((int)ui.hist_avg.size() - 1);

    EvoParams p{ sim.cfg.ops, sim.cfg.tournament_k, sim.cfg.extra_elites, sim.cfg.ma_window,
                 sim.layout.hidden, cataclysm };
    Evo evo(sim.pop, p);
    sim.pop = evo.repopulation(sim.cfg.bot_count);

    sim.generation++;
    sim.log.log_config_changes(sim.generation, sim.cfg);
    sim.build_universe();
    ui.generation = sim.generation;
    ui.selected_bot = -1;
}

int main() {
    rng_seed((uint64_t)time(nullptr));
    SetRandomSeed((unsigned)time(nullptr));
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);

    Sim sim;
    // o mundo tem tamanho lógico fixo (cfg.world_*) e é desenhado escalado;
    // a janela abre em tela cheia sem bordas no monitor atual (F11 alterna)
    InitWindow(1280, 720, "Asteroids Evo");
    SetWindowMinSize(800, 500);
    ToggleBorderlessWindowed();
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);   // ESC não fecha a janela por acidente

    sim.textures.push_back(LoadTexture("../assets/millenium.png"));
    sim.textures.push_back(LoadTexture("../assets/asteroid.png"));
    sim.textures.push_back(LoadTexture("../assets/xwing.png"));
    for (auto& t : sim.textures) SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);

    UiState ui;
    ui_init(ui, sim.cfg);
    restart(sim, ui);

    int threads = (int)max(1u, min(16u, thread::hardware_concurrency()));
    WorkerPool pool(threads);
    pool.assign(sim.universe);

    // medição de ticks/s e gerações/min (janela de 1 s)
    long long ticks_window = 0, gens_window = 0;
    auto window_start = Clock::now();

    auto advance = [&](int n) {
        pool.step(n);
        ticks_window += n;
        if (sim.finished()) {
            next_generation(sim, ui);
            pool.assign(sim.universe);
            gens_window++;
        }
    };

    while (!WindowShouldClose()) {
        if (IsKeyPressed(KEY_F11)) {
            ToggleBorderlessWindowed();
            if (!IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE)) {
                // janela comum: 85% do monitor, centralizada
                int m = GetCurrentMonitor();
                int w = GetMonitorWidth(m) * 85 / 100, h = GetMonitorHeight(m) * 85 / 100;
                SetWindowSize(w, h);
                Vector2 mp = GetMonitorPosition(m);
                SetWindowPosition((int)mp.x + (GetMonitorWidth(m) - w) / 2, (int)mp.y + (GetMonitorHeight(m) - h) / 2);
            }
        }
        ui_layout(ui);
        ui_handle_input(ui, sim.cfg, sim.universe.empty() ? nullptr : sim.universe[0].get());
        if (IsKeyPressed(KEY_F12)) {
            TakeScreenshot(TextFormat("screenshot_%ld.png", (long)time(nullptr)));
            ui_toast(ui, "Screenshot saved");
        }

        if (ui.request_restart) {
            ui.request_restart = false;
            restart(sim, ui);
            pool.assign(sim.universe);
        }
        if (ui.request_save) {
            ui.request_save = false;
            if (sim.champion.genes.empty()) ui_toast(ui, "No evaluated generation yet");
            else if (sim.log.save_best(sim.champion.genes, sim.layout, champion_estimate(sim.champion, sim.champion.moving_avg()), sim.generation - 1, true))
                ui_toast(ui, "Saved to " + (sim.log.path() / "best_genome.txt").string());
        }

        // simulação
        if (!sim.cfg.paused) {
            if (sim.cfg.turbo) {
                // roda lotes até gastar ~25 ms, depois desenha um HUD mínimo
                auto t0 = Clock::now();
                do advance(50);
                while (Clock::now() - t0 < chrono::milliseconds(25));
            } else {
                advance(max(1, sim.cfg.ticks_per_frame));
            }
        }

        auto now = Clock::now();
        double elapsed = chrono::duration<double>(now - window_start).count();
        if (elapsed >= 1.0) {
            ui.ticks_per_sec = (float)(ticks_window / elapsed);
            ui.gens_per_min  = (float)(gens_window * 60.0 / elapsed);
            ticks_window = gens_window = 0;
            window_start = now;
        }

        // desenho
        BeginDrawing();
        World* w0 = sim.universe[0].get();
        ui_draw_background(ui);
        if (!sim.cfg.turbo && sim.cfg.draw_graphics) {
            BeginScissorMode((int)ui.viewport.x, (int)ui.viewport.y, (int)ui.viewport.width, (int)ui.viewport.height);
            BeginMode2D(ui.cam);
            w0->Draw(sim.cfg.draw_trails, ui.selected_bot);
            Ship::debug_text_size = std::round(10.0f / std::min(1.0f, ui.cam.zoom));
            if (sim.cfg.draw_debug) w0->DrawExtra();
            EndMode2D();
            EndScissorMode();
        }
        ui_draw_overlay(ui, sim.cfg, w0);
        EndDrawing();
    }

    sim.universe.clear();
    sim.log.close();
    ui_unload(ui);
    for (auto& t : sim.textures) UnloadTexture(t);
    CloseWindow();
    return 0;
}
