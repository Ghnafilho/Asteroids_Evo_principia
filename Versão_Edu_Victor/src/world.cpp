#include "world.hpp"
#include "rng.hpp"
#include "palette.hpp"
#include <cmath>
#include <functional>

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
  grid(64.0f, cfg.world_width, cfg.world_height)
{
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
    for(auto e: Entities) e->DrawExtra();
}
