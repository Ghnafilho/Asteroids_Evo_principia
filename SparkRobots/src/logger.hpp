#ifndef LOGGER_H
#define LOGGER_H

#include <fstream>
#include <string>
#include <vector>
#include <chrono>
#include <filesystem>
#include "config.hpp"
#include "neuralnet.hpp"

struct GenStats {
    int    gen = 0;
    double avg = 0, median = 0, best = 0, worst = 0, stddev = 0;
    double alive_end_avg = 0;   // bots vivos ao fim (média entre mundos)
    double champion_ma = 0;     // média móvel do campeão
    int    champion_evals = 0;  // quantas gerações entram nessa média
    double diversity = 0;       // desvio padrão médio por gene (0 = clones)
    double champion_reeval = 0; // score do campeão anterior nesta geração (sem viés; NaN na 1ª)
    bool   cataclysm = false;   // população reconstruída por estagnação nesta geração
    bool   genocide  = false;   // genocídio periódico nesta geração
};

GenStats compute_stats(int gen, const std::vector<float>& scores, double alive_end_avg);

// Grava os dados de cada execução em logs/run_AAAAMMDD_HHMMSS/
//  config.txt       parâmetros iniciais + mudanças por geração
//  generations.csv  uma linha por geração
//  best_genome.txt  melhor genoma até agora
//  bots.csv         (opcional) score de cada bot
class EvoLogger {
    std::filesystem::path dir;
    std::ofstream csv, cfg_file, bots;
    Config last_cfg;
    double best_ever = -1e300;
    std::chrono::steady_clock::time_point t0;
    int gens_logged = 0;

public:
    void open(const Config& cfg, const NetLayout& layout);
    void close();
    const std::filesystem::path& path() const { return dir; }

    void log_generation(const GenStats& s, const Config& cfg, const NetLayout& layout);
    void log_bots(int gen, const std::vector<float>& scores);
    void log_config_changes(int gen, const Config& cfg);   // registra diferenças desde a última chamada

    // salva se for o melhor até agora (ou sempre, se force); retorna true se salvou
    bool save_best(const std::vector<double>& genome, const NetLayout& layout, double score, int gen, bool force = false);
    FitnessMode mode = FitnessMode::Exploration;   // gravado no cabeçalho do best_genome.txt
};

#endif
