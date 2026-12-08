#include "world.hpp"
#include "rng.hpp"
#include "palette.hpp"
#include <cmath>
#include <functional>
#include <algorithm>
#include <raymath.h>

using namespace std;

World::World(const Config& cfg, NetLayout layout, vector<Texture2D>& textures,
             const vector<Genome>& genomes, const vector<int>& roles, bool spawnplayer)
: alive(0),
  Duration(cfg.gen_duration),
  timer(0),
  finished(false),
  Entity_count(0),
  World_width(cfg.world_width),
  World_height(cfg.world_height),
  Textures(textures),
  grid(64.0f, cfg.world_width, cfg.world_height),
  mode(cfg.fitness)
{
    // objetivos fixos nos cantos (mesma ordem da versão original)
    if(mode == FitnessMode::Corners){
        corner_goals = {
            { World_width * 0.05f, World_height * 0.95f },   // esquerda inferior
            { World_width * 0.95f, World_height * 0.95f },   // direita inferior
            { World_width * 0.95f, World_height * 0.05f },   // direita superior
            { World_width * 0.05f, World_height * 0.05f },   // esquerda superior
        };
    }

    owned.reserve(cfg.bot_count + cfg.asteroid_count + 1);

    if(spawnplayer) player = static_cast<Ship*>(Spawn_entity(0));

    for(int i = 0; i < cfg.asteroid_count; i++) Spawn_entity(1);

    const int gsize = layout.genome_size();
    alive = cfg.bot_count;
    population.reserve(cfg.bot_count);
    for(int i = 0; i < cfg.bot_count; i++) {
        Ship* ship = static_cast<Ship*>(Spawn_entity(2));
        ship->fitness_mode = (int)cfg.fitness;
        ship->gen_duration = cfg.gen_duration;
        if(mode == FitnessMode::Corners)      ship->set_goals(corner_goals);
        else if(mode == FitnessMode::OwnGoal) ship->generate_goal();
        Genome g;
        if(i < (int)genomes.size() && (int)genomes[i].size() == gsize) {
            g = genomes[i];
            if(i < (int)roles.size()) ship->set_role(roles[i]);
        } else {
            g = net_random_genome(layout);
        }
        population.emplace_back(ship, std::move(g), layout);
    }

    grid.build(Entities);
    grid.computeFOV(Entities);   // sensores válidos já no primeiro tick
}

vector<float> World::getScores(){
    vector<float> r(population.size());
    for(size_t i = 0; i < population.size(); i++) r[i] = population[i].get_score();
    return r;
}

//spawn a new entity. types: 0- player ship, 1- asteroid, 2- bot ship
Entity* World::Spawn_entity(int type){
    unique_ptr<Entity> e;
    // só a morte de bots conta para "alive"
    std::function<void(void)> on_death = [this](){ alive--; };
    std::function<void(void)> nothing  = [](){};

    switch(type){
        case 0:
            e = make_unique<Ship>(World_width/2, World_height/2, World_width, World_height, Textures[0], Entity_count++, nothing);
            break;
        case 1:
            e = make_unique<Asteroid>(World_width/2, World_height/2, World_width, World_height, Textures[1], Entity_count++, nothing);
            break;
        default:
            e = make_unique<Ship>(World_width/2, World_height/2, World_width, World_height, Textures[2], Entity_count++, on_death);
            e->collisionradius = 20;
            e->type = 2;
            break;
    }

    // tenta posições aleatórias até achar uma livre (com limite, para não travar)
    for(int tries = 0; tries < 10000 && !check_valid_spawn(e.get()); tries++){
        e->randomize_position();
    }

    Entity* raw = e.get();
    owned.push_back(std::move(e));
    Entities.push_back(raw);
    return raw;
}

//update position, check for and respond to collision for all entities
void World::update(){
    if(finished) return;
    if(timer >= Duration || Entities.empty() || alive <= 0){
        finished = true;
        return;
    }

    timer++;

    // os bots decidem com os sensores calculados no fim do tick anterior
    for(auto& bot : population) bot.movement();

    for(auto e : Entities) e->update();

    grid.build(Entities);
    grid.computeCollisions(Entities);
    // visão calculada com a grade atual (antes usava a grade do tick anterior)
    grid.computeFOV(Entities);
}

void World::update_n(int ticks){
    for(int i = 0; i < ticks && !finished; i++) update();
}

bool World::check_valid_spawn(Entity* candidate){
    for(auto e : Entities){
        if (!e->active) continue;
        if (candidate->coll_check(e)) return false;
    }
    return true;
}

void World::Draw(bool trails, int selected_bot){
    if(trails){
        for(auto& b : population){
            Ship* s = b.get_ship();
            s->DrawTrail(s->is_best ? pal::accent : pal::ink);
        }
    }

    for(auto e: Entities) e->Draw();
    if(food_ship) food_ship->draw_food();

    // anéis finos: campeão (acento), melhor da geração e elites (neutros), selecionado (claro)
    for(int i = 0; i < (int)population.size(); i++){
        Ship* s = population[i].get_ship();
        if(!s->active) continue;
        float r = s->collisionradius;
        if(i == selected_bot)
            DrawRing(s->position, r*1.55f, r*1.55f + 1.5f, 0, 360, 48, pal::ink);
        else if(s->role == 1)
            DrawRing(s->position, r*1.45f, r*1.45f + 1.2f, 0, 360, 48, Fade(pal::accent, 0.85f));
        else if(s->role == 2)
            DrawRing(s->position, r*1.45f, r*1.45f + 1.0f, 0, 360, 48, Fade(pal::ink, 0.45f));
        else if(s->role == 3)
            DrawRing(s->position, r*1.45f, r*1.45f + 1.0f, 0, 360, 48, Fade(pal::ink, 0.2f));
    }
}

void World::DrawExtra(){
    // cantos numerados (o objetivo atual de cada nave aparece no DrawExtra dela)
    for(int i = 0; i < (int)corner_goals.size(); i++){
        Vector2 g = corner_goals[i];
        DrawRing(g, Ship::GOAL_REACH - 1.0f, Ship::GOAL_REACH, 0, 360, 48, Fade(pal::ink, 0.25f));
        DrawCircleV(g, 3.0f, Fade(pal::ink, 0.5f));
        DrawText(TextFormat("%d", i + 1), (int)g.x - 3, (int)(g.y - Ship::GOAL_REACH - 14), 12, pal::muted);
    }
    for(auto e: Entities) e->DrawExtra();
}

// ambiente interativo --------------------------------------------------------------------------
void World::rebuild_grid(){
    grid.build(Entities);
    grid.computeFOV(Entities);
}

void World::remove_entity(Entity* e){
    Entities.erase(std::remove(Entities.begin(), Entities.end(), e), Entities.end());
    owned.erase(std::remove_if(owned.begin(), owned.end(), [e](auto& u){ return u.get() == e; }), owned.end());
}

void World::start_food_mode(){
    if(population.empty()) return;
    corner_goals.clear();
    food_ship = population[0].get_ship();
    food_ship->start_food_mode();
}

void World::add_food(Vector2 p){
    if(food_ship) food_ship->add_food(p);
}

bool World::add_static_asteroid(Vector2 p){
    auto e = std::make_unique<Asteroid>(p.x, p.y, World_width, World_height, Textures[1], Entity_count++, [](){});
    e->position = p;
    e->speeds = {0, 0};
    if(!check_valid_spawn(e.get())) return false;
    Entities.push_back(e.get());
    owned.push_back(std::move(e));
    rebuild_grid();
    return true;
}

void World::remove_asteroid_near(Vector2 p){
    for(auto e : Entities){
        if(e->type == 1 && Vector2Distance(e->position, p) <= e->collisionradius){
            remove_entity(e);
            rebuild_grid();
            return;
        }
    }
}

void World::set_asteroid_count(int count){
    auto is_asteroid = [](Entity* e){ return e->type == 1; };
    int n = (int)std::count_if(Entities.begin(), Entities.end(), is_asteroid);
    if(n == count) return;
    for(; n < count; n++) Spawn_entity(1);
    for(; n > count; n--){
        // remove o mais recente (os colocados à mão ficam por último)
        auto it = std::find_if(Entities.rbegin(), Entities.rend(), is_asteroid);
        remove_entity(*it);
    }
    rebuild_grid();
}

void World::set_player(bool on){
    if(on == (player != nullptr)) return;
    if(on){
        player = static_cast<Ship*>(Spawn_entity(0));
        player->start_food_mode();   // não morre no ambiente interativo
    }else{
        remove_entity(player);
        player = nullptr;
    }
    rebuild_grid();
}
