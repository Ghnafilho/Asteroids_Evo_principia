#include "bot.hpp"
#include "rng.hpp"
#include <utility>

using namespace std;

Bot::Bot(Ship* body, vector<double> dna, NetLayout net)
: ship(body), genome(std::move(dna)), layout(net), score(0)
{
    body->facing_angle = rand_int(0,359) * DEG2RAD;
}

bool Bot::get_alive_status(){ return ship->active; }

float Bot::get_coll_radius(){ return ship->get_collRadius(); }

float Bot::get_score(){
    score = ship->score;
    return score;
}

// lê os sensores, passa pela rede e aplica os comandos na nave
void Bot::movement(){
    if(!ship->active) return;
    SensorArray sensors;
    InputArray press;
    ship->getSensors(sensors);
    net_forward(layout, genome, sensors, state, press);
    ship->movement(press);
}
