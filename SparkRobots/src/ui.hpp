#ifndef UI_H
#define UI_H

#include <string>
#include <vector>
#include "raylib.h"
#include "config.hpp"
#include "world.hpp"
#include "persistence.hpp"

// Telas do programa.
enum class Screen { Start, Training, Sandbox };

// Ação pedida na tela inicial (main executa).
enum class StartAction { None, Continue, NewRun, Sandbox };

// Estado da interface: fontes, escala, câmera do mundo, histórico do gráfico...
struct UiState {
    Screen screen = Screen::Start;

    // tela inicial
    SaveInfo saves[(int)FitnessMode::COUNT];   // resumo do save de cada modo
    StartAction start_action = StartAction::None;
    int  start_mode = 0;            // (int)FitnessMode da ação pedida

    // pedidos para o main
    bool request_menu    = false;   // volta à tela inicial (salva antes)
    bool request_sandbox = false;   // abre o ambiente interativo com o campeão atual
    bool request_back    = false;   // sai do ambiente interativo
    bool has_champion    = false;   // já existe campeão avaliado (habilita o Sandbox)

    // ambiente interativo
    int  sandbox_mode      = 0;     // (int)FitnessMode do campeão em teste
    int  sandbox_asteroids = 4;     // asteroides aleatórios no ambiente
    bool click_pending     = false; // clique no mundo (coordenadas do mundo)
    bool click_right       = false;
    Vector2 click_world{};

    bool panel_open      = true;
    int  selected_bot    = -1;      // índice no mundo 0 (-1 = melhor anterior)
    int  pending_hidden  = 0;       // neurônios ocultos aplicados ao reiniciar
    int  pending_fitness = 0;       // (int)FitnessMode aplicado ao reiniciar
    int  fitness_active  = 0;
    bool request_restart = false;
    bool request_save    = false;

    std::vector<float> hist_avg, hist_best, hist_champ;   // média, melhor da geração, campeão (média móvel)
    int   genome_size   = 32;
    float diversity     = 0;        // diversidade genética da última geração
    int   stagnant_for  = 0;        // gerações sem melhora da média
    int   cataclysms    = 0;        // reconstruções por estagnação nesta execução
    int   patience      = 0;        // cópia de cfg.stagnation_patience para o gráfico
    std::vector<int> cataclysm_gens;// índices no histórico (marcados no gráfico)
    std::vector<int> genocide_gens; // genocídios periódicos (marcados no gráfico)

    // painel de operadores genéticos (modal)
    bool  ops_open = false;
    bool  ops_just_opened = false;  // ignora o clique que abriu o painel
    static constexpr int PREVIEW_BINS = 72;
    float cx_bins[PREVIEW_BINS]{}, mut_bins[PREVIEW_BINS]{};
    float mut_outside = 0;          // fração de passos fora do gráfico
    OperatorParams preview_key{};   // parâmetros da última prévia calculada
    bool  preview_valid = false;
    float ticks_per_sec = 0;
    float gens_per_min  = 0;
    int   generation    = 1;
    int   hidden_active = 0;
    std::string log_dir;

    std::string toast;
    double toast_until = 0;

    // layout (recalculado a cada frame a partir do tamanho da janela)
    float k = 1;                    // escala da interface
    int   sw = 0, sh = 0;           // tamanho da janela
    int   world_w = 0, world_h = 0; // tamanho lógico do mundo
    Rectangle viewport{};           // onde o mundo aparece na tela
    Camera2D cam{};

    Font font{}, font_small{};
    int  font_px = 0;               // tamanho com que a fonte foi carregada
    bool custom_font = false;
    std::string font_path;
    float text_size = 15, small_size = 12;
    RenderTexture2D stars{};
};

void ui_init(UiState& ui, const Config& cfg);
void ui_unload(UiState& ui);
void ui_toast(UiState& ui, const std::string& msg);

void ui_layout(UiState& ui);                       // adapta ao tamanho atual da janela
void ui_handle_input(UiState& ui, Config& cfg, const World* w0);

void ui_draw_background(const UiState& ui);        // fundo + área do mundo (fora da câmera)
void ui_draw_overlay(UiState& ui, Config& cfg, const World* w0);

void ui_draw_start(UiState& ui);                   // tela inicial (escolha do modo)

#endif
