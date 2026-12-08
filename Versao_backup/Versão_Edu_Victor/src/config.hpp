#ifndef CONFIG_H
#define CONFIG_H

#include "operators.hpp"

// Como o score de cada nave é calculado (ver Ship::update).
enum class FitnessMode {
    Exploration,   // pontos por entrar em células "frescas"; penalidade fixa por colisão
    Speed,         // original: soma de velocidade x alinhamento, x (1 - 0.15 x colisões)
    COUNT
};
inline const char* fitness_name(FitnessMode m) { return m == FitnessMode::Speed ? "Speed" : "Exploration"; }

// Parâmetros da simulação editáveis em tempo de execução.
// Valores padrão = comportamento original do projeto.
struct Config {
    // mundo (fixo: o mundo é a janela)
    int   world_width     = 1600;
    int   world_height    = 1000;

    // simulação (aplicados na próxima geração)
    int   bot_count       = 10;
    int   asteroid_count  = 10;
    int   world_count     = 8;
    int   gen_duration    = 2000;   // ticks por geração

    // evolução (aplicados na próxima geração)
    OperatorParams ops;             // crossover, mutação e seus parâmetros
    int   tournament_k    = 2;
    int   extra_elites    = 0;      // clones além do campeão e do melhor da geração
    int   ma_window       = 5;      // gerações na média móvel do campeão
    int   stagnation_patience = 30; // gerações sem melhora até reconstruir a população (0 = desligado)

    // fitness (exige reiniciar a evolução: scores de modos diferentes não se comparam)
    FitnessMode fitness   = FitnessMode::Speed;   // Explore ainda precisa de calibração (custo da colisão)

    // rede neural (exige reiniciar a evolução)
    int   hidden_neurons  = 0;      // 0 = perceptron original

    // execução / visual (imediatos)
    int   ticks_per_frame = 1;
    bool  turbo           = false;  // sem renderização, simula o máximo possível
    bool  paused          = false;
    bool  capped_fps      = true;
    bool  player_active   = false;
    bool  draw_graphics   = true;
    bool  draw_debug      = false;
    bool  draw_trails     = true;
    bool  show_network    = true;

    // logging
    bool  log_bots        = false;  // gera bots.csv (score de cada bot por geração)
};

#endif
