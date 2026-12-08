#include <vector>
#include <memory>
#include <algorithm>
#include <chrono>
#include <thread>
#include <ctime>
#include <cmath>
#include <climits>
#include <fstream>
#include <sstream>
#include "raylib.h"
#include "config.hpp"
#include "world.hpp"
#include "evolution.hpp"
#include "neuralnet.hpp"
#include "logger.hpp"
#include "threads.hpp"
#include "rng.hpp"
#include "persistence.hpp"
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
    bool can_save = false;             // já há algo desta execução que vale salvar (evita apagar um save com "New run")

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

// Ambiente interativo: uma nave (o campeão) num mundo sem fim.
struct Sandbox {
    unique_ptr<World> world;
    Config cfg;                        // cópia ajustada (1 bot, duração infinita)
    NetLayout layout;
    vector<double> genome;
    FitnessMode mode = FitnessMode::Exploration;
    Screen return_to = Screen::Training;
    int asteroids = -1;                // último valor aplicado do slider
};

static NetLayout layout_for(FitnessMode m, int hidden) {
    return NetLayout{ hidden, mode_inputs(m), mode_rot_threshold(m) };
}

// --- save ------------------------------------------------------------------------------------
static SaveData make_save(const Sim& sim, const UiState& ui) {
    SaveData d;
    d.mode = sim.cfg.fitness;
    d.generation = sim.generation;
    d.layout = sim.layout;
    d.bot_count = sim.cfg.bot_count;
    d.asteroid_count = sim.cfg.asteroid_count;
    d.world_count = sim.cfg.world_count;
    d.gen_duration = sim.cfg.gen_duration;
    d.genocide_interval = sim.cfg.genocide_interval;
    d.stagnation_patience = sim.cfg.stagnation_patience;
    d.pop = sim.pop;
    d.hist_avg = ui.hist_avg;
    d.hist_best = ui.hist_best;
    d.hist_champ = ui.hist_champ;
    d.cataclysm_gens = ui.cataclysm_gens;
    d.genocide_gens = ui.genocide_gens;
    return d;
}

static void autosave(Sim& sim, UiState& ui) {
    if (!sim.can_save || sim.pop.empty()) return;
    if (!save_population(save_path(sim.cfg.fitness), make_save(sim, ui)))
        ui_toast(ui, "Could not write " + save_path(sim.cfg.fitness));
}

static void refresh_saves(UiState& ui) {
    for (int m = 0; m < (int)FitnessMode::COUNT; m++) ui.saves[m] = read_save_info(save_path((FitnessMode)m));
}

// --- execução --------------------------------------------------------------------------------
// reinicia a evolução no modo ui.pending_fitness; com 'from', continua do save
static void restart(Sim& sim, UiState& ui, const SaveData* from = nullptr) {
    FitnessMode mode = (FitnessMode)ui.pending_fitness;
    if (mode != sim.cfg.fitness) {
        // troca de modo: parâmetros padrão do novo modo (duração, genocídio)
        int hidden = ui.pending_hidden;
        apply_mode_defaults(sim.cfg, mode);
        ui.pending_hidden = hidden;
    }
    sim.cfg.fitness = mode;
    if (from) {
        ui.pending_hidden          = from->layout.hidden;
        sim.cfg.bot_count          = from->bot_count;
        sim.cfg.asteroid_count     = from->asteroid_count;
        sim.cfg.world_count        = from->world_count;
        sim.cfg.gen_duration       = from->gen_duration;
        sim.cfg.genocide_interval  = from->genocide_interval;
        sim.cfg.stagnation_patience = from->stagnation_patience;
    }
    sim.layout = layout_for(mode, ui.pending_hidden);
    sim.cfg.hidden_neurons = ui.pending_hidden;
    ui.fitness_active = ui.pending_fitness;
    // genes mutados em média nunca passam do tamanho do genoma
    sim.cfg.ops.expected_mut_genes = min(sim.cfg.ops.expected_mut_genes, (double)sim.layout.genome_size());
    sim.generation = 1;
    sim.pop.clear();
    sim.champion = Individual{};
    sim.stagnation.reset();
    sim.can_save = false;
    ui.cataclysms = 0;
    ui.stagnant_for = 0;
    ui.cataclysm_gens.clear();
    ui.genocide_gens.clear();
    ui.hist_avg.clear();
    ui.hist_best.clear();
    ui.hist_champ.clear();

    if (from) {
        sim.pop = from->pop;
        sim.generation = from->generation;
        sim.champion.genes = saved_champion(*from);
        ui.hist_avg = from->hist_avg;
        ui.hist_best = from->hist_best;
        ui.hist_champ = from->hist_champ;
        ui.cataclysm_gens = from->cataclysm_gens;
        ui.genocide_gens = from->genocide_gens;
        sim.can_save = true;
    }
    sim.build_universe();
    sim.log.open(sim.cfg, sim.layout);
    ui.diversity = 0;
    ui.selected_bot = -1;
    ui.generation = sim.generation;
    ui.hidden_active = sim.layout.hidden;
    ui.genome_size = sim.layout.genome_size();
    ui.log_dir = sim.log.path().string();
    ui.has_champion = !sim.champion.genes.empty();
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
    ui.has_champion = true;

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

    // genocídio periódico (versões originais) tem prioridade sobre o cataclismo
    bool genocide = sim.cfg.genocide_interval > 0 && sim.generation % sim.cfg.genocide_interval == 0;
    // estagnação: reconstrói a população quando a média não melhora há N gerações
    bool cataclysm = sim.stagnation.update(st.avg, sim.cfg.stagnation_patience) && !genocide;
    if (genocide) sim.stagnation.reset();
    st.cataclysm = cataclysm;
    st.genocide  = genocide;
    ui.stagnant_for = sim.stagnation.since;
    if (cataclysm) {
        ui.cataclysms++;
        ui_toast(ui, TextFormat("Stagnation: population rebuilt at generation %d", sim.generation));
    }
    if (genocide) ui_toast(ui, TextFormat("Genocide at generation %d: only the champion survives", sim.generation));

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
    if (genocide)  ui.genocide_gens.push_back((int)ui.hist_avg.size() - 1);

    EvoParams p{ sim.cfg.ops, sim.cfg.tournament_k, sim.cfg.extra_elites, sim.cfg.ma_window,
                 sim.layout, cataclysm, genocide ? mode_genocide(sim.cfg.fitness) : GenocideType::None };
    Evo evo(sim.pop, p);
    sim.pop = evo.repopulation(sim.cfg.bot_count);

    sim.generation++;
    sim.log.log_config_changes(sim.generation, sim.cfg);
    sim.build_universe();
    ui.generation = sim.generation;
    ui.selected_bot = -1;

    // save automático: a população que começa a próxima geração
    sim.can_save = true;
    autosave(sim, ui);
}

// --- ambiente interativo ---------------------------------------------------------------------
static void build_sandbox(Sandbox& sb, const Sim& sim, const UiState& ui) {
    sb.cfg = sim.cfg;
    sb.cfg.fitness = sb.mode;
    sb.cfg.bot_count = 1;
    sb.cfg.asteroid_count = ui.sandbox_asteroids;
    sb.cfg.gen_duration = INT_MAX;
    sb.world = make_unique<World>(sb.cfg, sb.layout, const_cast<vector<Texture2D>&>(sim.textures),
                                  vector<Genome>{ sb.genome }, vector<int>{ ROLE_CHAMPION }, false);
    sb.world->start_food_mode();
    sb.asteroids = ui.sandbox_asteroids;
}

// best_genome.txt: "# generation=.. score=.. hidden=H genome_size=N inputs=I mode=m" + genes
static bool load_best_genome(const string& path, FitnessMode mode, NetLayout& layout, vector<double>& genome, string& err) {
    ifstream f(path);
    string header;
    if (!f || !getline(f, header) || header.rfind("#", 0) != 0) { err = "not a best_genome.txt"; return false; }
    int hidden = -1, size = -1, inputs = 7;   // arquivos antigos (sem inputs=) são de 7 entradas
    istringstream hs(header);
    string tok;
    while (hs >> tok) {
        auto eq = tok.find('=');
        if (eq == string::npos) continue;
        string k = tok.substr(0, eq), v = tok.substr(eq + 1);
        if (k == "hidden") hidden = stoi(v);
        else if (k == "genome_size") size = stoi(v);
        else if (k == "inputs") inputs = stoi(v);
    }
    if (inputs != mode_inputs(mode)) {
        err = TextFormat("genome has %d inputs, this mode needs %d", inputs, mode_inputs(mode));
        return false;
    }
    if (hidden < 0 || hidden > NET_MAX_HIDDEN) { err = "invalid hidden size"; return false; }
    NetLayout L = layout_for(mode, hidden);
    vector<double> g;
    double x;
    while (f >> x) g.push_back(x);
    if ((int)g.size() != L.genome_size() || (size >= 0 && size != (int)g.size())) { err = "genome size mismatch"; return false; }
    layout = L;
    genome = std::move(g);
    return true;
}

int main() {
    rng_seed((uint64_t)time(nullptr));
    SetRandomSeed((unsigned)time(nullptr));
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);

    Sim sim;
    // o mundo tem tamanho lógico fixo (cfg.world_*) e é desenhado escalado;
    // a janela abre em tela cheia sem bordas no monitor atual (F11 alterna)
    InitWindow(1280, 720, "SparkRobots");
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
    refresh_saves(ui);
    ui.screen = Screen::Start;

    int threads = (int)max(1u, min(16u, thread::hardware_concurrency()));
    WorkerPool pool(threads);
    Sandbox sb;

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

    auto go_to_menu = [&]() {
        autosave(sim, ui);
        sim.universe.clear();
        pool.assign(sim.universe);
        sim.log.close();
        sb.world.reset();
        refresh_saves(ui);
        sim.cfg.paused = false;
        ui.ops_open = false;
        ui.screen = Screen::Start;
    };

    auto start_training = [&](FitnessMode mode, bool fresh) {
        SaveData d;
        string err;
        bool loaded = !fresh && load_population(save_path(mode), d, err);
        if (!fresh && !loaded) ui_toast(ui, "Could not load save: " + err);
        if (sim.cfg.fitness != mode || fresh) {
            apply_mode_defaults(sim.cfg, mode);
            ui.pending_hidden = sim.cfg.hidden_neurons;
        }
        ui.pending_fitness = (int)mode;
        restart(sim, ui, loaded ? &d : nullptr);
        pool.assign(sim.universe);
        sim.cfg.paused = false;
        ui.screen = Screen::Training;
        if (loaded) ui_toast(ui, TextFormat("Continuing %s from generation %d", fitness_name(mode), sim.generation));
    };

    auto open_sandbox = [&](FitnessMode mode, const vector<double>& genome, NetLayout layout, Screen back) {
        sb.mode = mode;
        sb.genome = genome;
        sb.layout = layout;
        sb.return_to = back;
        ui.sandbox_mode = (int)mode;
        ui.selected_bot = 0;
        build_sandbox(sb, sim, ui);
        sim.cfg.paused = false;
        ui.screen = Screen::Sandbox;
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
        if (IsKeyPressed(KEY_F12)) {
            TakeScreenshot(TextFormat("screenshot_%ld.png", (long)time(nullptr)));
            ui_toast(ui, "Screenshot saved");
        }

        // tela inicial ----------------------------------------------------------------------
        if (ui.screen == Screen::Start) {
            BeginDrawing();
            ui_draw_start(ui);
            EndDrawing();

            StartAction a = ui.start_action;
            ui.start_action = StartAction::None;
            FitnessMode m = (FitnessMode)ui.start_mode;
            if (a == StartAction::Continue) start_training(m, false);
            else if (a == StartAction::NewRun) start_training(m, true);
            else if (a == StartAction::Sandbox) {
                SaveData d;
                string err;
                vector<double> champ;
                if (load_population(save_path(m), d, err)) champ = saved_champion(d);
                if (champ.empty() && !d.pop.empty()) champ = d.pop[0].genes;
                if (champ.empty()) ui_toast(ui, "No champion in this save yet");
                else open_sandbox(m, champ, d.layout, Screen::Start);
            }
            continue;
        }

        // ambiente interativo ---------------------------------------------------------------
        if (ui.screen == Screen::Sandbox) {
            World* w = sb.world.get();
            ui_handle_input(ui, sim.cfg, w);

            if (ui.click_pending) {
                ui.click_pending = false;
                if (ui.click_right) w->remove_asteroid_near(ui.click_world);
                else if (mode_has_goals(sb.mode)) w->add_food(ui.click_world);
                else if (!w->add_static_asteroid(ui.click_world)) ui_toast(ui, "Too close to something else");
            }
            if (IsFileDropped()) {
                FilePathList files = LoadDroppedFiles();
                if (files.count > 0) {
                    string err;
                    NetLayout L;
                    vector<double> g;
                    if (load_best_genome(files.paths[0], sb.mode, L, g, err)) {
                        sb.genome = g;
                        sb.layout = L;
                        build_sandbox(sb, sim, ui);
                        w = sb.world.get();
                        ui_toast(ui, "Genome loaded");
                    } else ui_toast(ui, "Could not load: " + err);
                }
                UnloadDroppedFiles(files);
            }
            if (ui.sandbox_asteroids != sb.asteroids) {
                w->set_asteroid_count(ui.sandbox_asteroids);
                sb.asteroids = ui.sandbox_asteroids;
            }
            w->set_player(sim.cfg.player_active);
            if (!sim.cfg.paused) w->update_n(max(1, sim.cfg.ticks_per_frame));

            BeginDrawing();
            ui_draw_background(ui);
            if (sim.cfg.draw_graphics) {
                BeginScissorMode((int)ui.viewport.x, (int)ui.viewport.y, (int)ui.viewport.width, (int)ui.viewport.height);
                BeginMode2D(ui.cam);
                w->Draw(sim.cfg.draw_trails, 0);
                Ship::debug_text_size = std::round(10.0f / std::min(1.0f, ui.cam.zoom));
                if (sim.cfg.draw_debug) w->DrawExtra();
                EndMode2D();
                EndScissorMode();
            }
            ui_draw_overlay(ui, sim.cfg, w);
            EndDrawing();

            if (ui.request_back) {
                ui.request_back = false;
                sb.world.reset();
                ui.selected_bot = -1;
                ui.screen = sb.return_to;
                if (ui.screen == Screen::Start) refresh_saves(ui);
            }
            if (ui.request_menu) {
                ui.request_menu = false;
                go_to_menu();
            }
            continue;
        }

        // treino ----------------------------------------------------------------------------
        ui_handle_input(ui, sim.cfg, sim.universe.empty() ? nullptr : sim.universe[0].get());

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

        if (ui.request_sandbox) {
            ui.request_sandbox = false;
            if (!sim.champion.genes.empty())
                open_sandbox(sim.cfg.fitness, sim.champion.genes, sim.layout, Screen::Training);
        }
        if (ui.request_menu) {
            ui.request_menu = false;
            go_to_menu();
        }
    }

    // fechar a janela também salva o treino em andamento
    if (ui.screen != Screen::Start) autosave(sim, ui);
    sim.universe.clear();
    sim.log.close();
    ui_unload(ui);
    for (auto& t : sim.textures) UnloadTexture(t);
    CloseWindow();
    return 0;
}
