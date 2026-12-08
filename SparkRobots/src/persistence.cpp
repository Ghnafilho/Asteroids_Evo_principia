#include "persistence.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <format>

namespace fs = std::filesystem;
using namespace std;

static const char* MAGIC = "SPARKROBOTS_SAVE";
static const int VERSION = 1;

string save_path(FitnessMode m) {
    return (fs::path("saves") / format("population_{}.txt", fitness_key(m))).string();
}

template<class T>
static void write_list(ostream& o, const char* name, const vector<T>& v) {
    o << name << " " << v.size();
    for (auto& x : v) o << " " << x;
    o << "\n";
}

bool save_population(const string& path, const SaveData& d) {
    error_code ec;
    fs::path p(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    fs::path tmp = p;
    tmp += ".tmp";
    {
        ofstream o(tmp);
        if (!o) return false;
        o << MAGIC << " " << VERSION << "\n"
          << "mode " << fitness_key(d.mode) << "\n"
          << "generation " << d.generation << "\n"
          << "hidden " << d.layout.hidden << "\n"
          << "inputs " << d.layout.inputs << "\n"
          << "bot_count " << d.bot_count << "\n"
          << "asteroid_count " << d.asteroid_count << "\n"
          << "world_count " << d.world_count << "\n"
          << "gen_duration " << d.gen_duration << "\n"
          << "genocide_interval " << d.genocide_interval << "\n"
          << "stagnation_patience " << d.stagnation_patience << "\n";
        const size_t G = d.pop.empty() ? 0 : d.pop[0].genes.size();
        o << "population " << d.pop.size() << " " << G << "\n";
        // por indivíduo: papel, 1ª avaliação descartada, histórico, genes
        for (auto& ind : d.pop) {
            o << ind.role << " " << (ind.first_dropped ? 1 : 0) << " " << ind.history.size();
            for (float h : ind.history) o << " " << format("{:.9g}", h);
            for (double g : ind.genes)  o << " " << format("{:.17g}", g);
            o << "\n";
        }
        write_list(o, "hist_avg", d.hist_avg);
        write_list(o, "hist_best", d.hist_best);
        write_list(o, "hist_champ", d.hist_champ);
        write_list(o, "cataclysm_gens", d.cataclysm_gens);
        write_list(o, "genocide_gens", d.genocide_gens);
        o << "end\n";
        if (!o) return false;
    }
    fs::rename(tmp, p, ec);
    if (ec) {
        // Windows antigo: rename não sobrescreve
        fs::remove(p, ec);
        fs::rename(tmp, p, ec);
    }
    return !ec;
}

template<class T>
static bool read_list(istream& in, const char* name, vector<T>& v) {
    string key; size_t n;
    if (!(in >> key >> n) || key != name) return false;
    v.resize(n);
    for (auto& x : v) if (!(in >> x)) return false;
    return true;
}

template<class T>
static bool read_field(istream& in, const char* name, T& v) {
    string key;
    return (in >> key >> v) && key == name;
}

bool load_population(const string& path, SaveData& d, string& error) {
    ifstream in(path);
    if (!in) { error = "no save"; return false; }
    string magic, mode;
    int version = 0;
    if (!(in >> magic >> version) || magic != MAGIC || version != VERSION) { error = "unknown save format"; return false; }
    if (!read_field(in, "mode", mode)) { error = "corrupted save"; return false; }
    bool found = false;
    for (int m = 0; m < (int)FitnessMode::COUNT; m++)
        if (mode == fitness_key((FitnessMode)m)) { d.mode = (FitnessMode)m; found = true; }
    if (!found) { error = "unknown mode in save"; return false; }

    bool ok = read_field(in, "generation", d.generation)
           && read_field(in, "hidden", d.layout.hidden)
           && read_field(in, "inputs", d.layout.inputs)
           && read_field(in, "bot_count", d.bot_count)
           && read_field(in, "asteroid_count", d.asteroid_count)
           && read_field(in, "world_count", d.world_count)
           && read_field(in, "gen_duration", d.gen_duration)
           && read_field(in, "genocide_interval", d.genocide_interval)
           && read_field(in, "stagnation_patience", d.stagnation_patience);
    if (!ok) { error = "corrupted save"; return false; }
    d.layout.rot_threshold = mode_rot_threshold(d.mode);
    if (d.layout.inputs != mode_inputs(d.mode) || d.layout.hidden < 0 || d.layout.hidden > NET_MAX_HIDDEN) {
        error = "save topology does not match its mode"; return false;
    }

    string key; size_t P = 0, G = 0;
    if (!(in >> key >> P >> G) || key != "population" || (int)G != d.layout.genome_size()) {
        error = "save genome size does not match the network"; return false;
    }
    d.pop.assign(P, Individual{});
    for (auto& ind : d.pop) {
        int fd; size_t nh;
        if (!(in >> ind.role >> fd >> nh)) { error = "corrupted save"; return false; }
        ind.first_dropped = fd != 0;
        ind.history.resize(nh);
        for (auto& h : ind.history) if (!(in >> h)) { error = "corrupted save"; return false; }
        ind.genes.resize(G);
        for (auto& g : ind.genes) if (!(in >> g)) { error = "corrupted save"; return false; }
    }
    ok = read_list(in, "hist_avg", d.hist_avg) && read_list(in, "hist_best", d.hist_best)
      && read_list(in, "hist_champ", d.hist_champ) && read_list(in, "cataclysm_gens", d.cataclysm_gens)
      && read_list(in, "genocide_gens", d.genocide_gens);
    if (!ok || !(in >> key) || key != "end") { error = "corrupted save"; return false; }
    return true;
}

SaveInfo read_save_info(const string& path) {
    SaveInfo info;
    SaveData d;
    string err;
    if (!load_population(path, d, err)) return info;
    info.exists = true;
    info.generation = d.generation;
    info.bot_count = (int)d.pop.size();
    info.genome_size = d.layout.genome_size();
    return info;
}

vector<double> saved_champion(const SaveData& d) {
    for (auto& ind : d.pop) if (ind.role == ROLE_CHAMPION) return ind.genes;
    return {};
}
