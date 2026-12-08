#ifndef SHIP_H
#define SHIP_H

#include <raylib.h>
#include <array>
#include <vector>
#include "entity.hpp"
#include "neuralnet.hpp"

class Ship : public Entity {
public:
    static const int NUM_RAYS  = 5;
    static const int TRAIL_LEN = 12;     // posições guardadas no rastro

    // fitness de exploração
    static constexpr float EXPLORE_CELL   = 100.0f;  // lado da célula (px)
    static constexpr int   EXPLORE_FRESH  = 400;     // ticks até uma célula valer pontos de novo
    static constexpr float EXPLORE_POINTS = 10.0f;   // por célula fresca
    static constexpr float COLLISION_COST = 15.0f;   // por colisão

    // objetivos (modos Corners e OwnGoal, valores das versões originais)
    static constexpr float GOAL_GEN_RADIUS = 300.0f;    // distância do objetivo sorteado (OwnGoal)
    static constexpr float GOAL_REACH      = 50.0f;     // raio para alcançar o objetivo
    static constexpr float GOAL_MARGIN     = 50.0f;     // objetivo sorteado não fica colado na borda
    static constexpr float OWN_GOAL_REWARD = 5000.0f;   // x alinhamento ao alcançar (OwnGoal)
    static constexpr float CORNER_REWARD   = 10000.0f;  // por canto alcançado (Corners)

private:
    float ray_max_dist;                      // alcance máximo da visão
    std::array<float, NUM_RAYS> ray_sensors; // valores atuais (0.0 a 1.0)

    // rastro (ring buffer, custo desprezível)
    std::array<Vector2, TRAIL_LEN> trail;
    int trail_head  = 0;
    int trail_count = 0;
    int tick_count  = 0;

    // última visita (tick) a cada célula do mapa, para o fitness de exploração
    std::vector<int> last_visit;
    int explore_cols = 1;

    // objetivos: Corners usa a lista 'goals' em sequência; OwnGoal usa 'current_goal';
    // no ambiente interativo (food_mode) 'goals' é a fila de comidas clicadas
    std::vector<Vector2> goals;
    int     current_goal_idx = 0;
    Vector2 current_goal = {0, 0};
    bool    has_goal = false;

public:
    float acceleration;             // linear acceleration
    float drag;                     // linear drag
    float angular_acceleration;     // angular acceleration
    float angular_drag;             // angular drag
    float desired_movement_accumulator;
    float desired_movement_accumulator2 = 0;   // bônus dos objetivos alcançados
    bool  food_mode = false;                   // ambiente interativo: não morre, objetivos = comidas
    float score;
    float max_angular_velocity;     // angular speed cap
    int  role = 0;                 // ROLE_* de evolution.hpp (0 = filho)
    int  fitness_mode = 0;         // (int)FitnessMode
    int  fresh_cells = 0;          // células frescas visitadas (fitness de exploração)
    float explore_points = 0;      // soma de max(0, alinhamento) nas entradas em células frescas
    int   gen_duration = 2000;     // ticks da geração (fração sobrevivida multiplica a exploração)
    bool is_best;                  // campeão (role == 1)
    static inline float debug_text_size = 10;   // ajustado ao zoom da câmera para ficar legível

    // Constructor
    Ship(float x, float y, int window_w, int window_h, Texture2D& ship_tex, unsigned int id, std::function<void(void)> callback);

    // Overridden methods
    void update() override;
    void DrawExtra() override;

    // Ship specific methods
    InputArray scan_inputs();
    void movement(const InputArray& inputs);
    void set_role(int r) { role = r; is_best = (r == 1); }
    void reset_sensors();
    void sense_walls();
    void update_sensor_with_entity(Entity* other);
    float get_ray_max_dist() const { return ray_max_dist; }
    void DrawTrail(Color c) const;

    // objetivos
    void set_goals(const std::vector<Vector2>& new_goals);
    void generate_goal();                       // sorteia um objetivo a GOAL_GEN_RADIUS (OwnGoal)
    void start_food_mode();
    void add_food(Vector2 food);
    void draw_food() const;
    int  pending_food() const { return food_mode ? (int)goals.size() - current_goal_idx : 0; }

    // Preenche os sensores normalizados (entrada da rede neural)
    void getSensors(SensorArray& s) const;
};

#endif
