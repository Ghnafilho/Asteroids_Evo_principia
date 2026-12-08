#include "evolution.hpp"
#include "rng.hpp"
#include <algorithm>
#include <numeric>
#include <cmath>

using namespace std;

double Individual::moving_avg() const {
    if (history.empty()) return 0;
    return accumulate(history.begin(), history.end(), 0.0) / history.size();
}

double champion_estimate(const Individual& ind, double pop_mean) {
    auto first = ind.history.begin();
    // descarta a avaliação de seleção (a primeira) se ainda estiver na janela e houver outras
    if (!ind.first_dropped && ind.history.size() >= 2) ++first;
    double sum = accumulate(first, ind.history.end(), 0.0);
    double n = (double)(ind.history.end() - first);
    return (sum + CHAMPION_PRIOR * pop_mean) / (n + CHAMPION_PRIOR);
}

bool StagnationMonitor::update(double pop_avg, int patience) {
    recent.push_back(pop_avg);
    if ((int)recent.size() > SMOOTH) recent.pop_front();
    double smooth = accumulate(recent.begin(), recent.end(), 0.0) / recent.size();
    // melhora = superar o recorde em pelo menos 1% (evita contar ruído como progresso)
    if (smooth > best + 0.01 * std::fabs(best) || best == -1e300) { best = smooth; since = 0; }
    else since++;
    if (patience > 0 && since >= patience && (int)recent.size() >= SMOOTH) {
        since = 0;
        recent.clear();
        best = -1e300;   // novo recorde será medido a partir da população reconstruída
        return true;
    }
    return false;
}

void Individual::record(float score, int window) {
    history.push_back(score);
    size_t w = (size_t)max(1, window);
    if (history.size() > w) {
        history.erase(history.begin(), history.end() - w);
        first_dropped = true;   // a avaliação de seleção saiu da janela
    }
}

int find_champion(const vector<Individual>& pop) {
    if (pop.empty()) return 0;
    double mu = 0;
    for (auto& p : pop) mu += p.last();
    mu /= pop.size();
    int best = 0;
    double best_est = champion_estimate(pop[0], mu);
    for (int i = 1; i < (int)pop.size(); i++) {
        double e = champion_estimate(pop[i], mu);
        if (e > best_est) { best_est = e; best = i; }
    }
    return best;
}

int find_gen_best(const vector<Individual>& pop) {
    int best = 0;
    for (int i = 1; i < (int)pop.size(); i++)
        if (pop[i].last() > pop[best].last()) best = i;
    return best;
}

// constructor -----------------------------------------------------------------------------
Evo::Evo(vector<Individual> population, EvoParams p)
: last_best_scores{0,0,0,0,0}, pop(std::move(population)), params(p)
{
    // k fixo vindo da interface: a pressão seletiva adaptativa (updateK/SaveBestGenScore)
    // continua propositalmente desativada.
    current_k = max(1, p.tournament_k);
}

int Evo::get_k(){
    return(current_k);
}

// methods ---------------------------------------------------------------------------------

void Evo::SaveBestGenScore(int gen, double score){
    int position = gen % 5;
    last_best_scores[position] = score;
}

int Evo::updateK(int pop_size){
    double var = variance();
    double mean_best = mean();
    double stddev = sqrt(var);
    double VAR_THRESHOLD = stddev/(mean_best + 1e-9);

    if(VAR_THRESHOLD < 0.1) {
        // stagnated
        current_k = current_k / 2;
        if(current_k < 2) current_k = 2;
    } else {
        // evolving
        current_k = current_k * 2;
        if(current_k > pop_size) current_k = pop_size;
    }

    // Adaptive selection pressure is purposefully, temporarily disabled while running
    // tests without it. The line below overrides whatever was computed above and pins
    // tournament size at 2. Remove this line to re-enable adaptive k.
    current_k = 2;
    return current_k;
}

vector<Individual> Evo::repopulation(int target_size){
    vector<Individual> next;
    next.reserve(target_size);
    if (pop.empty() || target_size <= 0) return next;

    vector<bool> kept(pop.size(), false);
    auto keep = [&](int i, int role) {
        if ((int)next.size() >= target_size || kept[i]) return;
        kept[i] = true;
        Individual c;
        c.genes   = pop[i].genes;
        c.history = pop[i].history;   // hereditariedade: o clone carrega o histórico
        c.first_dropped = pop[i].first_dropped;
        c.role    = role;
        next.push_back(std::move(c));
    };

    // 1. campeão (maior média móvel) e melhor da geração atual nunca morrem
    keep(find_champion(pop), ROLE_CHAMPION);

    // genocídio periódico das versões originais: só o campeão sobrevive
    //  RandomPop     (genocidio)  -> resto com genes em U(0,1), como no original
    //  RandomParents (genocidio1) -> resto filhos (crossover + mutação) de dois pais U(0,1)
    if (params.genocide != GenocideType::None) {
        const size_t G = pop[0].genes.size();
        auto random_genes = [G]() {
            std::vector<double> g(G);
            for (auto& x : g) x = rand_double(0, 1);
            return g;
        };
        while ((int)next.size() < target_size) {
            Individual c;
            if (params.genocide == GenocideType::RandomParents) {
                c.genes = crossover(random_genes(), random_genes(), params.ops);
                mutate(c.genes, params.ops);
            } else {
                c.genes = random_genes();
            }
            next.push_back(std::move(c));
        }
        return next;
    }

    keep(find_gen_best(pop), ROLE_GEN_BEST);

    // 2. elites extras pelo score atual
    vector<int> order(pop.size());
    iota(order.begin(), order.end(), 0);
    stable_sort(order.begin(), order.end(), [&](int a, int b){ return pop[a].last() > pop[b].last(); });
    int extras = 0;
    for (int i : order) {
        if (params.cataclysm || extras >= params.extra_elites) break;
        if (!kept[i]) { keep(i, ROLE_ELITE); extras++; }
    }

    // cataclismo (estagnação): sem elites extras; metade do resto vira cópias fortemente
    // mutadas do campeão, metade vira genomas aleatórios
    if (params.cataclysm) {
        const std::vector<double>& champ = pop[find_champion(pop)].genes;
        OperatorParams heavy;
        heavy.mutation = MutationType::Gaussian;
        heavy.gauss_sigma = 0.5;
        heavy.expected_mut_genes = std::max(1.0, 0.25 * champ.size());
        bool copy = true;
        while ((int)next.size() < target_size) {
            Individual c;
            if (copy) { c.genes = champ; mutate(c.genes, heavy); }
            else      { c.genes = net_random_genome(params.layout); }
            copy = !copy;
            next.push_back(std::move(c));
        }
        return next;
    }

    // 3. filhos: torneio -> crossover -> mutação
    while ((int)next.size() < target_size) {
        const auto& a = pop[k_tournament_selection(current_k)].genes;
        const auto& b = pop[k_tournament_selection(current_k)].genes;
        Individual c;
        c.genes = crossover(a, b, params.ops);
        mutate(c.genes, params.ops);
        next.push_back(std::move(c));
    }
    return next;
}

double Evo::mean(){
    double m = 0;
    for(double x : last_best_scores) m += x;
    return m / last_best_scores.size();
}

double Evo::variance(){
    double mean_best = mean();
    double v = 0;
    for(double x : last_best_scores) v += (x - mean_best)*(x - mean_best);
    return v / last_best_scores.size();
}

int Evo::k_tournament_selection(int k){
    int best = rand_int(0, pop.size() - 1);
    for(int i = 1; i < k; i++){
        int challenger = rand_int(0, pop.size() - 1);
        if(pop[challenger].last() > pop[best].last()) best = challenger;
    }
    return best;
}

vector<float> aggregate_scores(const vector<vector<float>>& per_world){
    const int W = (int)per_world.size();
    vector<float> out(per_world.empty() ? 0 : per_world[0].size());
    vector<float> s(W);
    for(size_t j = 0; j < out.size(); j++){
        for(int i = 0; i < W; i++) s[i] = per_world[i][j];
        sort(s.begin(), s.end());
        int lo = W >= 3 ? 1 : 0, hi = W >= 3 ? W - 1 : W;
        float sum = 0;
        for(int k = lo; k < hi; k++) sum += s[k];
        out[j] = sum / (hi - lo);
    }
    return out;
}

double genetic_diversity(const vector<Individual>& pop){
    if (pop.size() < 2 || pop[0].genes.empty()) return 0;
    const size_t G = pop[0].genes.size();
    double total = 0;
    for (size_t j = 0; j < G; j++) {
        double m = 0, v = 0;
        for (auto& p : pop) m += p.genes[j];
        m /= pop.size();
        for (auto& p : pop) v += (p.genes[j] - m) * (p.genes[j] - m);
        total += sqrt(v / pop.size());
    }
    return total / G;
}
