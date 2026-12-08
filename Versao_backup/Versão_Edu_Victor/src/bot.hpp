#ifndef AG_H
#define AG_H

#include <vector>
#include "ship.hpp"
#include "neuralnet.hpp"

class Bot{
private:
    Ship* ship;
    std::vector<double> genome;
    NetLayout layout;
    NetState state;      // ativações do último tick (para o visualizador)
    double score;

public:
    Bot(Ship* body, std::vector<double> dna, NetLayout net);

    const std::vector<double>& get_genome() const { return genome; }
    const NetLayout& get_layout() const { return layout; }
    const NetState& get_state() const { return state; }
    Ship* get_ship() const { return ship; }

    bool get_alive_status();
    float get_coll_radius();
    float get_score();

    void movement();
};

#endif
