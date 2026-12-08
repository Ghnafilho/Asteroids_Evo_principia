#ifndef CONFIG_H
#define CONFIG_H

#include "operators.hpp"

// Modo de treino: como o score de cada nave é calculado (ver Ship::update).
//  Exploration e Speed vêm da versão do Edu; Corners e OwnGoal reproduzem as
//  funções objetivo das versões originais (objetivos nos cantos / meta própria).
enum class FitnessMode {
    Exploration,   // pontos por entrar em células "frescas"; penalidade fixa por colisão
    Speed,         // soma de velocidade x alinhamento, x (1 - 0.15 x colisões)
    Corners,       // Speed + 10000 por objetivo fixo alcançado (4 cantos, em sequência)
    OwnGoal,       // Speed + 5000 x alinhamento por objetivo próprio alcançado (sorteado a 300 px)
    COUNT
};
inline const char* fitness_name(FitnessMode m) {
    switch (m) {
        case FitnessMode::Speed:   return "Speed";
        case FitnessMode::Corners: return "Corners";
        case FitnessMode::OwnGoal: return "OwnGoal";
        default:                   return "Exploration";
    }
}
// nome curto usado nos arquivos de save
inline const char* fitness_key(FitnessMode m) {
    switch (m) {
        case FitnessMode::Speed:   return "speed";
        case FitnessMode::Corners: return "corners";
        case FitnessMode::OwnGoal: return "owngoal";
        default:                   return "explore";
    }
}
inline bool mode_has_goals(FitnessMode m) { return m == FitnessMode::Corners || m == FitnessMode::OwnGoal; }
// modos com objetivo têm 2 sensores a mais (direção/alinhamento ou distância/direção até o objetivo)
inline int  mode_inputs(FitnessMode m)    { return mode_has_goals(m) ? 9 : 7; }
// na meta própria, girar só ativa acima de 0.3 (como na versão original)
inline float mode_rot_threshold(FitnessMode m) { return m == FitnessMode::OwnGoal ? 0.3f : 0.0f; }

// Genocídio periódico das versões originais (mantém o campeão e sorteia o resto).
//  Corners: genocidio()  -> resto com genes aleatórios
//  OwnGoal: genocidio1() -> resto filhos de pais aleatórios
enum class GenocideType { None, RandomPop, RandomParents };
inline GenocideType mode_genocide(FitnessMode m) {
    if (m == FitnessMode::OwnGoal) return GenocideType::RandomParents;
    if (m == FitnessMode::Corners) return GenocideType::RandomPop;
    return GenocideType::RandomPop;   // modos do Edu: genes aleatórios, se o usuário ligar
}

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
    int   genocide_interval = 0;    // genocídio a cada N gerações (0 = desligado)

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

// Valores padrão de cada modo (aplicados ao escolher o modo na tela inicial).
// Os modos com objetivo usam os parâmetros das versões originais.
inline void apply_mode_defaults(Config& c, FitnessMode m) {
    c.fitness = m;
    if (mode_has_goals(m)) {
        c.gen_duration      = 1000;
        c.genocide_interval = (m == FitnessMode::Corners) ? 60 : 100;
        c.hidden_neurons    = 6;
    } else {
        Config d;
        c.gen_duration      = d.gen_duration;
        c.genocide_interval = 0;
        c.hidden_neurons    = d.hidden_neurons;
    }
}

#endif
