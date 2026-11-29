#ifndef THREADS_H
#define THREADS_H

#include <thread>
#include <mutex>
#include <condition_variable>
#include <vector>
#include <memory>
#include <algorithm>
#include "world.hpp"

// Thread que simula um lote de mundos por N ticks a cada acionamento.
// Rodar vários ticks por acionamento evita a sincronização a cada tick.
struct Worker {
    std::thread th;
    std::mutex m;
    std::condition_variable cv_start;
    std::condition_variable cv_done;
    std::vector<World*> worlds;
    int ticks = 1;

    bool do_update = false;
    bool terminate = false;
    bool done = true;

    void start() {
        th = std::thread([this]() {
            while (true) {
                std::unique_lock<std::mutex> lock(m);
                cv_start.wait(lock, [this] { return do_update || terminate; });
                if (terminate) break;

                for (World* w : worlds) w->update_n(ticks);

                do_update = false;
                done = true;
                lock.unlock();
                cv_done.notify_one();
            }
        });
    }

    void triggerUpdate(int n_ticks) {
        std::lock_guard<std::mutex> lock(m);
        ticks = n_ticks;
        do_update = true;
        done = false;
        cv_start.notify_one();
    }

    void waitDone() {
        std::unique_lock<std::mutex> lock(m);
        cv_done.wait(lock, [this] { return done; });
    }

    void stop() {
        {
            std::lock_guard<std::mutex> lock(m);
            terminate = true;
            do_update = true;
        }
        cv_start.notify_one();
        if (th.joinable()) th.join();
    }
};

// Pool fixo (uma thread por núcleo); os mundos são distribuídos em rodízio.
class WorkerPool {
    std::vector<std::unique_ptr<Worker>> workers;
public:
    explicit WorkerPool(int n) {
        n = std::max(1, n);
        for (int i = 0; i < n; i++) {
            workers.push_back(std::make_unique<Worker>());
            workers.back()->start();
        }
    }
    ~WorkerPool() { for (auto& w : workers) w->stop(); }

    void assign(const std::vector<std::unique_ptr<World>>& universe) {
        for (auto& w : workers) w->worlds.clear();
        for (size_t i = 0; i < universe.size(); i++)
            workers[i % workers.size()]->worlds.push_back(universe[i].get());
    }

    // simula todos os mundos por n ticks e espera terminar
    void step(int n_ticks) {
        for (auto& w : workers) if (!w->worlds.empty()) w->triggerUpdate(n_ticks);
        for (auto& w : workers) if (!w->worlds.empty()) w->waitDone();
    }
};

#endif
