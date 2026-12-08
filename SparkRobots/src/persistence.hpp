#ifndef PERSISTENCE_H
#define PERSISTENCE_H

#include <string>
#include <vector>
#include "config.hpp"
#include "neuralnet.hpp"
#include "evolution.hpp"

// Estado salvo de um modo de treino (um arquivo por modo, ver save_path).
// Gravado no fim de cada geração: a população que vai começar a próxima.
struct SaveData {
    FitnessMode mode = FitnessMode::Exploration;
    int generation = 1;
    NetLayout layout;
    int bot_count = 10, asteroid_count = 10, world_count = 8, gen_duration = 2000;
    int genocide_interval = 0, stagnation_patience = 30;
    std::vector<Individual> pop;
    std::vector<float> hist_avg, hist_best, hist_champ;   // gráfico
    std::vector<int> cataclysm_gens, genocide_gens;
};

// Resumo mostrado nos cards da tela inicial.
struct SaveInfo {
    bool exists = false;
    int  generation = 0;
    int  bot_count = 0;
    int  genome_size = 0;
};

std::string save_path(FitnessMode m);                 // saves/population_<modo>.txt

// grava em .tmp e renomeia: um crash no meio nunca corrompe o save anterior
bool save_population(const std::string& path, const SaveData& d);
// false se o arquivo não existe, está corrompido ou é de outro modo/topologia
bool load_population(const std::string& path, SaveData& d, std::string& error);
SaveInfo read_save_info(const std::string& path);     // lê só o cabeçalho

// best_genome.txt: "# generation=.. score=.. hidden=H genome_size=N inputs=I mode=m" + genes.
// false (com 'err') se o arquivo for inválido ou de outro modo; nunca lança exceção.
bool load_best_genome(const std::string& path, FitnessMode mode, NetLayout& layout,
                      std::vector<double>& genome, std::string& err);

// genoma do campeão salvo (indivíduo com ROLE_CHAMPION; vazio se não houver)
std::vector<double> saved_champion(const SaveData& d);

#endif
