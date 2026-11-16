#include <iostream>
#include <cmath>
#include <fstream>
#include <vector>
#include <ctime>
#include <memory>
#include <algorithm>
#include <thread>
#include <format>
#include <climits>
#include <cstdlib>
#include <cstdio>
#include "raylib.h"
#define RAYGUI_IMPLEMENTATION
#include "raygui.h"
#include "asteroid.hpp"
#include "ship.hpp"
#include "fitnessgraph.cpp"
#include "entity.hpp"
#include "world.hpp"
#include "evolution.hpp"
#include "bot.hpp"
#include "threads.cpp"
#include "persistence.hpp"
#include "mode.hpp"

// --- SETTINGS ---


#define CELL_SIZE 32
#define worldWidth 1600
#define worldHeight 1000
#define GENOME_SIZE 130  // (9 sensores + 1 bias) x 4 saidas
#define WORLD_COUNT 8

#define DEFAULT_GEN_DURATION 1000
#define DEFAULT_BOT_COUNT 10
#define DEFAULT_ASTEROID_COUNT 10

using namespace std;
using Genome = vector<vector<double>>;
using ScoredGenome = pair<vector<double>, float>;
using ScoredGenomeList = vector<ScoredGenome>;

// --- VERSIONS ---

// everything that changes between the versions shown in the menu
struct ModeInfo {
    GameMode mode;
    const char* name;
    const char* description;
    string save_file;
    string log_file;
    int genocide_interval;      // run a genocide every N generations
};

const ModeInfo MODES[] = {
    {
        GameMode::SharedGoals,
        "Objetivos fixos nos cantos",
        "Todos os robôs perseguem os mesmos 4\n"
        "objetivos, nos cantos da tela, em sequência.\n\n"
        "Sensores: direção e alinhamento até o\n"
        "objetivo atual.\n"
        "Recompensa: +10000 por objetivo alcançado.\n"
        "Genocídio a cada 60 gerações: mantém o\n"
        "melhor e sorteia o resto da população.",
        "population_cantos.txt",
        "log_cantos.txt",
        60,
    },
    {
        GameMode::OwnGoal,
        "Cada robô com meta própria",
        "Cada robô sorteia o próprio objetivo a 300 px\n"
        "de distância; ao alcançar, ganha um novo.\n\n"
        "Sensores: distância e direção até o objetivo.\n"
        "Recompensa: +5000 x alinhamento por objetivo.\n"
        "Girar exige ativação acima de 0.3.\n"
        "Genocídio a cada 100 gerações: mantém o\n"
        "melhor e cruza pais aleatórios.",
        "population_meta_propria.txt",
        "log_meta_propria.txt",
        100,
    }
};
const int MODE_COUNT = sizeof(MODES) / sizeof(MODES[0]);

// what the menu shows about each version's save file
struct SaveInfo {
    bool exists = false;
    int generation = 0;
    int bot_count = 0;
    int gen_duration = 0;
};

SaveInfo read_save_info(const string& path){
    SaveInfo info;
    int asteroids;
    Genome genomes;
    info.exists = Persistence::loadGenomes(path, info.generation, info.bot_count, info.gen_duration, asteroids, genomes);
    return info;
}


int main() {
    // init ------------------------------------------------------------------------------------
    SetRandomSeed((time(NULL)));
    InitWindow(worldWidth, worldHeight, "SparkRobots");
    SetTargetFPS(60);

    // simulation state (reset every time a version is started from the menu)
    float gen_duration = DEFAULT_GEN_DURATION;
    int bot_count = DEFAULT_BOT_COUNT;
    int asteroid_count = DEFAULT_ASTEROID_COUNT;
    int generation = 1;

    bool draw_graphics = true;
    bool player_active = false;
    bool render_anything = true;
    bool draw_debug = true;
    bool capped_fps = true;
    bool paused = false;
    bool show_features = true;
    int next_bot_count = bot_count;
    int next_asteroid_count = asteroid_count;
    float next_gen_duration = DEFAULT_GEN_DURATION;

    // Campos de entrada numerica do menu de pausa
    char duration_input[16] = "1000";
    char bots_input[16] = "10";
    char asteroids_input[16] = "10";

    bool duration_editing = false;
    bool bots_editing = false;
    bool asteroids_editing = false;
    Fitness_graph avg_graph = Fitness_graph(10,130,300,100);
    Fitness_graph best_graph = Fitness_graph(10,240,300,100,"BEST GEN FITNESS");
    ofstream logfile;

    // menu state
    bool in_menu = true;
    bool back_to_menu = false;
    int start_option = 0;           // 0 = continue from save, 1 = start from scratch
    const ModeInfo* mode_info = &MODES[0];
    SaveInfo saves[MODE_COUNT];
    unique_ptr<World> sandbox;      // interactive environment, null while it isn't running
    for(int i = 0; i < MODE_COUNT; i++) saves[i] = read_save_info(MODES[i].save_file);

    //------------------------------------------------------------------------------------------


    // load textures ---------------------------------------------------------------------------

    vector<Texture2D> textures;
    textures.emplace_back(LoadTexture("../assets/millenium.png"));
    textures.emplace_back(LoadTexture("../assets/asteroid.png"));
    textures.emplace_back(LoadTexture("../assets/xwing.png"));

    //------------------------------------------------------------------------------------------

    // create universe -------------------------------------------------------------------------

    vector<unique_ptr<World>> universe;

    // Initialize Thread Pool
    vector<Worker> workers(WORLD_COUNT);
    for (int i = 0; i < WORLD_COUNT; i++) {
        workers[i].start();
    }

    // starts the chosen version, loading its save unless start_fresh is set
    auto start_simulation = [&](const ModeInfo& info, bool start_fresh){
        mode_info = &info;
        current_mode = info.mode;

        gen_duration = DEFAULT_GEN_DURATION;
        bot_count = DEFAULT_BOT_COUNT;
        asteroid_count = DEFAULT_ASTEROID_COUNT;
        generation = 1;

        int saved_generation, saved_bot_count, saved_gen_duration, saved_asteroid_count;
        Genome loaded_genomes;
        bool has_save = !start_fresh && Persistence::loadGenomes(info.save_file, saved_generation, saved_bot_count, saved_gen_duration, saved_asteroid_count, loaded_genomes);
        if(has_save){
            generation = saved_generation;
            gen_duration = saved_gen_duration;
            bot_count = saved_bot_count;
            asteroid_count = saved_asteroid_count;
        }
        next_bot_count = bot_count;
        next_asteroid_count = asteroid_count;
        next_gen_duration = gen_duration;

        snprintf(duration_input, sizeof(duration_input), "%.0f", next_gen_duration);
        snprintf(bots_input, sizeof(bots_input), "%d", next_bot_count);
        snprintf(asteroids_input, sizeof(asteroids_input), "%d", next_asteroid_count);

        duration_editing = false;
        bots_editing = false;
        asteroids_editing = false;
        paused = false;

        avg_graph = Fitness_graph(10,130,300,100);
        best_graph = Fitness_graph(10,240,300,100,"BEST GEN FITNESS");

        logfile.open(info.log_file, has_save ? ios::app : ios::trunc);
        logfile << (has_save ? "Retomando de save existente.\n" : "Nenhum save encontrado. Iniciando do zero.\n");
        logfile << "-- STARTING NEW SIMULATION --\n";
        logfile << "Initial params:\n";
        logfile << "VERSION: " << info.name << "\n";
        logfile << "WORLD_COUNT: " << WORLD_COUNT << "\n";
        logfile << "GENOME_SIZE: " << GENOME_SIZE << "\n";
        logfile << "WORLD WIDTH: " << worldWidth << "\n";
        logfile << "WORLD HEIGHT: " << worldHeight << "\n";
        logfile << "GENERATION DURATION: " << gen_duration << "\n";

        // create first worlds with random genomes
        for(int i = 0; i < WORLD_COUNT; i++) {
            bool spawn = false;
            if(i == 0) spawn = player_active;
            if (has_save) {
                universe.push_back(make_unique<World>(bot_count, asteroid_count, worldWidth, worldHeight, CELL_SIZE, textures, gen_duration, loaded_genomes, spawn));
            } else {
                universe.push_back(make_unique<World>(bot_count, asteroid_count, worldWidth, worldHeight, CELL_SIZE, textures, gen_duration, player_active));
            }
        }

        logfile << format("starting generation {:d} ------------------------------- \n", generation);
        in_menu = false;
    };

    //------------------------------------------------------------------------------------------

    // controls shared by the training and interactive screens
    auto draw_controls = [&](){
        if(show_features){
            if (GuiButton({940, 20, 120, 30 }, "Toggle Graphics")) draw_graphics = !draw_graphics;
            if (GuiButton({1080, 20, 100, 30 }, "Toggle Debug")) draw_debug = !draw_debug;
            if (GuiButton({1190, 20, 100, 30 }, "Toggle Player")) player_active = !player_active;
            if (GuiButton({1300, 20, 120, 30 }, "Toggle FPS cap")){
                SetTargetFPS(capped_fps ? 0 : 60);
                capped_fps = !capped_fps;
            }
            if (GuiButton({1425, 20, 50, 30 }, "Pause")) {
                paused = !paused;
                if (paused) {
                    snprintf(duration_input, sizeof(duration_input), "%.0f", next_gen_duration);
                    snprintf(bots_input, sizeof(bots_input), "%d", next_bot_count);
                    snprintf(asteroids_input, sizeof(asteroids_input), "%d", next_asteroid_count);
                    duration_editing = false;
                    bots_editing = false;
                    asteroids_editing = false;
                }
            }
        }
        if (GuiButton({1480, 20, 60, 30 }, "Features")) show_features = !show_features;
        if (GuiButton({1545, 20, 50, 30 }, "Menu")) back_to_menu = true;
    };

    auto draw_pause_menu = [&]() {
        // Fundo escurecido
        DrawRectangle(0, 0, worldWidth, worldHeight, Fade(BLACK, 0.78f));

        const int panel_w = 680;
        const int panel_h = 570;
        const int panel_x = (worldWidth - panel_w) / 2;
        const int panel_y = (worldHeight - panel_h) / 2;

        // Painel principal
        DrawRectangle(panel_x, panel_y, panel_w, panel_h,
                      Color{15, 25, 38, 255});
        DrawRectangleLinesEx(
            {(float)panel_x, (float)panel_y,
             (float)panel_w, (float)panel_h},
            2.0f, GREEN
        );

        DrawText("SIMULACAO PAUSADA",
                 panel_x + 35, panel_y + 25, 30, GREEN);
        DrawText("CONFIGURACOES DA PROXIMA GERACAO",
                 panel_x + 35, panel_y + 75, 18, LIGHTGRAY);

        // Campo numerico reutilizavel.
        // Enter ou clique fora confirma o valor; entradas invalidas
        // retornam ao ultimo valor valido.
        auto numeric_field = [&](const char* label,
                                 char* buffer,
                                 int buffer_size,
                                 int& value,
                                 int min_value,
                                 int max_value,
                                 bool& editing,
                                 int y) {
            DrawText(label, panel_x + 35, y + 5, 20, RAYWHITE);

            Rectangle field = {
                (float)panel_x + 390,
                (float)y - 2,
                220.0f,
                38.0f
            };

            bool clicked_outside = false;

            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                const bool inside =
                    CheckCollisionPointRec(GetMousePosition(), field);

                if (inside) {
                    editing = true;
                } else if (editing) {
                    editing = false;
                    clicked_outside = true;
                }
            }

            const bool enter_pressed =
                GuiTextBox(field, buffer, buffer_size, editing);

            if (enter_pressed) {
                editing = false;
            }

            if (enter_pressed || clicked_outside) {
                char* end = nullptr;
                const long parsed = strtol(buffer, &end, 10);

                if (end != buffer && *end == '\0') {
                    value = (int)std::clamp(
                        parsed,
                        (long)min_value,
                        (long)max_value
                    );
                }

                // Reescreve o campo com o valor validado.
                snprintf(buffer, buffer_size, "%d", value);
            }

            DrawText(TextFormat("%d - %d", min_value, max_value),
                     (int)field.x + 5, (int)field.y + 42, 12, GRAY);
        };

        // Duracao da geracao
        int duration_value = (int)next_gen_duration;
        numeric_field(
            "Duracao da geracao",
            duration_input,
            sizeof(duration_input),
            duration_value,
            250, 3000,
            duration_editing,
            panel_y + 130
        );
        next_gen_duration = (float)duration_value;

        // Quantidade de naves
        numeric_field(
            "Quantidade de naves",
            bots_input,
            sizeof(bots_input),
            next_bot_count,
            2, 40,
            bots_editing,
            panel_y + 215
        );

        // Quantidade de asteroides
        numeric_field(
            "Quantidade de asteroides",
            asteroids_input,
            sizeof(asteroids_input),
            next_asteroid_count,
            1, 20,
            asteroids_editing,
            panel_y + 300
        );

        DrawLine(panel_x + 35, panel_y + 390,
                 panel_x + panel_w - 35, panel_y + 390,
                 Color{55, 75, 90, 255});

        DrawText("PARAMETROS DA GERACAO ATUAL",
                 panel_x + 35, panel_y + 410, 16, GRAY);
        DrawText(
            TextFormat("Naves: %d    Asteroides: %d    Duracao: %.0f",
                       bot_count, asteroid_count, gen_duration),
            panel_x + 35, panel_y + 438, 17, RAYWHITE
        );

        DrawText("As alteracoes serao aplicadas somente na proxima geracao.",
                 panel_x + 35, panel_y + 470, 14, YELLOW);

        // Botoes
        if (GuiButton(
            {(float)panel_x + 35, (float)panel_y + 510, 285, 42},
            "CONTINUAR"
        )) {
            paused = false;
        }

        if (GuiButton(
            {(float)panel_x + 350, (float)panel_y + 510, 285, 42},
            "VOLTAR AO MENU"
        )) {
            back_to_menu = true;
        }
    };

    // main loop -------------------------------------------------------------------------------
    while (!WindowShouldClose()) {

        // Interactive environment -------------------------------------------------------------
        if(sandbox){
            if(!paused) sandbox->update();
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && GetMouseY() > 60) sandbox->add_food(GetMousePosition());   // y <= 60 is the GUI bar

            BeginDrawing();
            ClearBackground(BLACK);
            if(draw_graphics){
                sandbox->Draw();
                if(draw_debug) sandbox->DrawExtra();
            }

            DrawFPS(worldWidth - 100, 60);
            DrawText(TextFormat("MODELO: %s", mode_info->name), 10, 20, 15, YELLOW);
            DrawText("Clique na tela para adicionar comida", 10, 45, 15, GREEN);

            draw_controls();
            sandbox->set_asteroid_count(next_asteroid_count);
            sandbox->set_player(player_active);
            EndDrawing();

            if(back_to_menu){
                back_to_menu = false;
                sandbox.reset();
            }
            continue;
        }

        // Menu --------------------------------------------------------------------------------
        if(in_menu){
            if(!capped_fps){
                SetTargetFPS(60);
                capped_fps = true;
            }
            int chosen = -1;
            int sandbox_choice = -1;

            BeginDrawing();
            ClearBackground(BLACK);

            const char* title = "SparkRobots";
            DrawText(title, (worldWidth - MeasureText(title, 60))/2, 90, 60, GREEN);
            const char* subtitle = "Escolha qual versão do código rodar";
            DrawText(subtitle, (worldWidth - MeasureText(subtitle, 25))/2, 170, 25, LIME);

            // one card per version
            const int card_w = 560, card_h = 470, card_gap = 80, card_y = 250;
            const int first_card_x = (worldWidth - (MODE_COUNT*card_w + (MODE_COUNT-1)*card_gap))/2;
            for(int i = 0; i < MODE_COUNT; i++){
                int x = first_card_x + i*(card_w + card_gap);
                DrawRectangle(x, card_y, card_w, card_h, Fade(DARKGREEN, 0.2f));
                DrawRectangleLines(x, card_y, card_w, card_h, GREEN);

                DrawText(MODES[i].name, x + 25, card_y + 25, 30, GREEN);
                DrawText(MODES[i].description, x + 25, card_y + 80, 20, RAYWHITE);

                if(saves[i].exists){
                    DrawText(TextFormat("Save: geração %d, %d robôs", saves[i].generation, saves[i].bot_count), x + 25, card_y + 330, 20, YELLOW);
                }else{
                    DrawText("Sem save: começa do zero", x + 25, card_y + 330, 20, GRAY);
                }
                DrawText(TextFormat("Arquivo: %s", MODES[i].save_file.c_str()), x + 25, card_y + 358, 15, GRAY);

                GuiSetStyle(DEFAULT, TEXT_SIZE, 20);
                const float button_w = (card_w - 65)/2.0f;
                if(GuiButton({(float)x + 25, (float)card_y + card_h - 75, button_w, 50}, "Rodar esta versão")) chosen = i;
                if(saves[i].exists && GuiButton({(float)x + 40 + button_w, (float)card_y + card_h - 75, button_w, 50}, "Ambiente interativo")) sandbox_choice = i;
                GuiSetStyle(DEFAULT, TEXT_SIZE, 10);
            }

            // start option
            const int option_y = card_y + card_h + 50;
            const char* option_label = "Ao iniciar:";
            DrawText(option_label, (worldWidth - MeasureText(option_label, 20))/2, option_y, 20, LIME);
            GuiSetStyle(DEFAULT, TEXT_SIZE, 20);
            GuiToggleGroup({(float)worldWidth/2 - 300, (float)option_y + 35, 300, 45}, "Continuar do save;Começar do zero", &start_option);
            GuiSetStyle(DEFAULT, TEXT_SIZE, 10);
            if(start_option == 1){
                const char* warning = "Atenção: ao fim da primeira geração, o save antigo dessa versão é substituído.";
                DrawText(warning, (worldWidth - MeasureText(warning, 18))/2, option_y + 100, 18, ORANGE);
            }

            EndDrawing();

            if(chosen >= 0) start_simulation(MODES[chosen], start_option == 1);
            if(sandbox_choice >= 0){
                const ModeInfo& info = MODES[sandbox_choice];
                int saved_generation, saved_bot_count, saved_gen_duration;
                Genome genomes;
                if(Persistence::loadGenomes(info.save_file, saved_generation, saved_bot_count, saved_gen_duration, next_asteroid_count, genomes) && !genomes.empty()){
                    mode_info = &info;
                    current_mode = info.mode;
                    // genomes[0] is the best bot: repopulation and both genocides put it first
                    paused = false;
                    sandbox = make_unique<World>(1, next_asteroid_count, worldWidth, worldHeight, CELL_SIZE, textures, INT_MAX, Genome{genomes[0]}, false);
                    sandbox->start_food_mode();
                }
            }
            continue;
        }

        //--------------------------------------------------------------------------------------

        //update worlds if not paused
        if(!paused){
            // Wake all threads and assign them their specific world for this tick
            for(int i = 0; i < WORLD_COUNT ; i++) {
                workers[i].triggerUpdate(universe[i].get());
            }

            // Wait for all physics simulations to finish before proceeding
            for(int i = 0; i < WORLD_COUNT ; i++) {
                workers[i].waitDone();
            }
        }

        //on epoch finish:
        if (!paused && all_of(universe.begin(), universe.end(), [&](auto& a) { return a->isFinished(); })){

            //get results from all worlds
            vector<ScoredGenomeList> all_results;
            for(int i = 0; i < WORLD_COUNT; i++) {
                all_results.push_back(universe[i]->getResult());
            }

            //save genomes from first world
            ScoredGenomeList avgScores = all_results[0];

            //get trimmed avg for each bot
            for (int j = 0; j < bot_count; j++) {
                vector<float> bot_scores;

                //get this bot's scores from all worlds
                for (int i = 0; i < WORLD_COUNT; i++) {
                    bot_scores.push_back(all_results[i][j].second);
                }

                //sort the scores
                sort(bot_scores.begin(), bot_scores.end());

                float score_sum = 0.0f;
                int valid_scores = 0;

                //ignore the highest and lowest
                for (int k = 1; k < WORLD_COUNT - 1; k++) {
                    score_sum += bot_scores[k];
                    valid_scores++;
                }

                //put the avg in results list
                avgScores[j].second = score_sum/valid_scores;

                logfile << format("avg score of bot {:d} in generation {:d} {:f}\n", j, generation, avgScores[j].second);
            }

            //free the universe
            universe.clear();

            //add info to avg graph
            float accum = 0;
            for (int i=0; i<bot_count; i++){
                accum += avgScores[i].second;
            }
            accum /= bot_count*1.0;
            logfile << format("generation {:d} avg score: {:f}\n", generation, accum);
            avg_graph.add_datapoint(accum);

            //add info to best graph
            float best_score = 0;
            for (int i=0; i<bot_count; i++){
                if(avgScores[i].second > best_score) best_score = avgScores[i].second;
            }
            logfile << format("generation {:d} best score: {:f}\n", generation, best_score);
            best_graph.add_datapoint(best_score);
            //use avg to evolve algorithm
            bot_count = next_bot_count;
            asteroid_count = next_asteroid_count;
            gen_duration = next_gen_duration;
            Evo evo(bot_count, avgScores, GENOME_SIZE);
            Genome next_genomes;
            if(generation % mode_info->genocide_interval == 0){
                next_genomes = evo.genocidio();
            }
            else{
                next_genomes = evo.repopulation();
            }

                Persistence::saveGenomes(mode_info->save_file, generation + 1, bot_count,next_gen_duration, next_asteroid_count, next_genomes);

            //make new universes
            for(int i = 0; i < WORLD_COUNT; i++) {
                bool spawn = false;
                if(i == 0) spawn = player_active;
                universe.push_back(std::make_unique<World>(bot_count, asteroid_count, worldWidth, worldHeight, CELL_SIZE, textures, gen_duration, next_genomes, spawn));
            }
            generation++;
            logfile << format("starting generation {:d} ------------------------------- \n", generation);
        }

        // Draw --------------------------------------------------------------------------------

        BeginDrawing();
        if(render_anything){
            ClearBackground(BLACK);

            if(draw_graphics){
                universe[0]->Draw();
                if(draw_debug) universe[0]->DrawExtra();
            }

            // GUI ----------------------------------------------------------------------------
            DrawFPS(worldWidth - 100, 60);
            avg_graph.Draw();
            best_graph.Draw();
            DrawText(TextFormat("GENERATION: %i", generation), 10, 50, 20, GREEN);
            DrawText(TextFormat("TIME: %i", universe[0]->getTime()), 10, 85, 20, GREEN);
            DrawText(TextFormat("WORLDS: %d", WORLD_COUNT), 200, 50, 20, GREEN);
            DrawText(TextFormat("ALIVE: %d", universe[0]->getAlive()), 320, 50, 10, GREEN);
            DrawText(TextFormat("VERSÃO: %s", mode_info->name), 10, 110, 15, YELLOW);

            if (paused) {
                draw_pause_menu();
            } else {
                draw_controls();
            }
            //----------------------------------------------------------------------------------
        }
        EndDrawing();

        // go back to the menu: progress up to the start of this generation is already saved
        if(back_to_menu){
            back_to_menu = false;
            universe.clear();
            logfile << format("returned to menu during generation {:d}\n", generation);
            logfile.close();
            for(int i = 0; i < MODE_COUNT; i++) saves[i] = read_save_info(MODES[i].save_file);
            start_option = 0;   // never keep "start from scratch" selected, so a save isn't overwritten by accident
            in_menu = true;
        }

        //--------------------------------------------------------------------------------------
    }
    //------------------------------------------------------------------------------------------

    for (auto& w : workers) {
        w.stop();
    }

    CloseWindow();

    return 0;
}
