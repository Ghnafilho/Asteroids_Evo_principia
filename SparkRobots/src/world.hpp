#ifndef WORLD_H
#define WORLD_H

#include "asteroid.hpp"
#include "raylib.h"
#include "entity.hpp"
#include "ship.hpp"
#include "bot.hpp"
#include "spatial_hash.hpp"
#include "neuralnet.hpp"
#include "config.hpp"
#include <vector>
#include <memory>

using Genome           = std::vector<double>;

class World{
private:
    int alive;                      //count of currently living bots
    int Duration;                   //number of ticks to simulate
    int timer;                      //ticks passed
    bool finished;                  //is simulation done
    unsigned int Entity_count;      //next entity id

    int World_width;
    int World_height;
    std::vector<std::unique_ptr<Entity>> owned;   // dono das entidades (sem vazamento)
    std::vector<Entity*> Entities;                // visão crua para grade/desenho
    std::vector<Bot> population;
    Ship* player = nullptr;
    FitnessMode mode = FitnessMode::Speed;
    std::vector<Vector2> corner_goals;            // objetivos fixos do modo Corners
    Ship* food_ship = nullptr;                    // nave do ambiente interativo

    std::vector<Texture2D> Textures;  //texture dictionary
    SpatialHashGrid grid;             //collision grid

    Entity* Spawn_entity(int type);
    bool check_valid_spawn(Entity* candidate);
    void remove_entity(Entity* e);                // tira de 'owned' e de 'Entities'
    void rebuild_grid();                          // após adicionar/remover entidades fora do update

public:
    // genomes vazio -> genomas aleatórios em [-1, 1]; roles = papel de cada bot (opcional)
    World(const Config& cfg, NetLayout layout, std::vector<Texture2D>& textures,
          const std::vector<Genome>& genomes, const std::vector<int>& roles, bool spawnplayer);
    ~World() = default;
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    //getters
    int getTime() const { return timer; }
    int getAlive() const { return alive; }
    int getDuration() const { return Duration; }
    bool isFinished() const { return finished; }
    const std::vector<Bot>& getBots() const { return population; }
    std::vector<float> getScores();

    //methods
    void update();
    void update_n(int ticks);
    void Draw(bool trails, int selected_bot);
    void DrawExtra();

    // ambiente interativo (sandbox)
    void start_food_mode();                       // a nave (única) não morre e persegue as comidas
    void add_food(Vector2 p);
    bool add_static_asteroid(Vector2 p);          // asteroide parado no ponto (se não colidir com nada)
    void remove_asteroid_near(Vector2 p);         // remove o asteroide que contém o ponto
    void set_asteroid_count(int count);
    void set_player(bool on);
    int  pending_food() const { return food_ship ? food_ship->pending_food() : 0; }
};

#endif
