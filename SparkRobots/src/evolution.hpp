#ifndef EVO_H
#define EVO_H

#include <vector>
#include "operators.hpp"
#include "neuralnet.hpp"
#include <deque>
#include "config.hpp"

// Papel de cada indivíduo na geração (para desenho e log).
enum Role { ROLE_CHILD = 0, ROLE_CHAMPION = 1, ROLE_GEN_BEST = 2, ROLE_ELITE = 3 };

// Um indivíduo: genes + scores das últimas gerações em que sobreviveu.
// Clones herdam o histórico; filhos começam sem histórico.
struct Individual {
    std::vector<double> genes;
    std::vector<float>  history;     // mais recente por último (janela da média móvel)
    bool first_dropped = false;      // a avaliação de seleção já saiu da janela
    int role = ROLE_CHILD;

    double moving_avg() const;
    // registra o score desta geração mantendo só as últimas 'window' avaliações
    void record(float score, int window);
    float  last() const { return history.empty() ? 0.0f : history.back(); }
};

struct EvoParams {
    OperatorParams ops;
    int tournament_k = 2;
    int extra_elites = 0;    // além do campeão e do melhor da geração
    int ma_window    = 5;    // gerações na média móvel
    NetLayout layout;        // topologia (para gerar genomas aleatórios no cataclismo)
    bool cataclysm   = false;// reconstruir a população nesta geração (estagnação)
    GenocideType genocide = GenocideType::None;   // genocídio periódico nesta geração (tem prioridade)
};

// Detecta estagnação: a média da população, suavizada em SMOOTH gerações,
// não supera o próprio recorde há 'patience' gerações.
struct StagnationMonitor {
    static constexpr int SMOOTH = 10;
    std::deque<double> recent;
    double best = -1e300;
    int since = 0;           // gerações sem melhora
    // retorna true quando deve disparar (e reinicia a contagem)
    bool update(double pop_avg, int patience);
    void reset() { recent.clear(); best = -1e300; since = 0; }
};

// Campeão: maior média móvel "encolhida" em direção à média da população,
//   estimativa = (soma das avaliações + K * média_pop) / (n + K)
// Funciona como K avaliações extras com o valor médio: um filho com 1 score alto
// (provável sorte) não passa à frente de um veterano consistente.
// Viés de sobrevivência: a 1ª avaliação foi a que fez o indivíduo ser selecionado
// (em parte sorte). Quando já há reavaliações, ela é descartada da estimativa.
constexpr double CHAMPION_PRIOR = 2.0;
double champion_estimate(const Individual& ind, double pop_mean);
int find_champion(const std::vector<Individual>& pop);

// Índice do melhor da geração (maior score atual).
int find_gen_best(const std::vector<Individual>& pop);

class Evo{
private:
    std::vector<double> last_best_scores;
    std::vector<Individual> pop;
    int current_k;
    EvoParams params;

    double mean();
    double variance();
    int k_tournament_selection(int k);

public:
    // pop já deve ter o score desta geração no fim de cada history
    Evo(std::vector<Individual> population, EvoParams p);

    int get_k();

    // pressão seletiva adaptativa: mantida, mas desativada (k fixo)
    void SaveBestGenScore(int gen, double score);
    int updateK(int pop_size);

    // nova geração com target_size indivíduos:
    // campeão + melhor da geração + elites extras (clones, histórico herdado) + filhos;
    // no genocídio: campeão + genomas aleatórios (ou filhos de pais aleatórios)
    std::vector<Individual> repopulation(int target_size);
};

// Diversidade genética: desvio padrão médio de cada gene na população.
// Perto de 0 = população de quase-clones (convergência prematura).
double genetic_diversity(const std::vector<Individual>& pop);

// Score final de cada bot: média aparada entre os mundos (descarta melhor e pior)
// quando há 3+ mundos; média simples caso contrário.
std::vector<float> aggregate_scores(const std::vector<std::vector<float>>& per_world);

#endif
