#include <cmath>
#include <algorithm>
#include "spatial_hash.hpp"
#include "ship.hpp"

using namespace std;

SpatialHashGrid::SpatialHashGrid(float cs, int worldW, int worldH)
: cellSize(cs),
  cols(max(1, (int)ceil(worldW / cs) + 1)),
  rows(max(1, (int)ceil(worldH / cs) + 1)),
  cells((size_t)cols * rows)
{
}

void SpatialHashGrid::cellRange(float x, float y, float r, int& x0, int& y0, int& x1, int& y1) const {
    x0 = clamp((int)floor((x - r) / cellSize), 0, cols - 1);
    x1 = clamp((int)floor((x + r) / cellSize), 0, cols - 1);
    y0 = clamp((int)floor((y - r) / cellSize), 0, rows - 1);
    y1 = clamp((int)floor((y + r) / cellSize), 0, rows - 1);
}

template<class F>
void SpatialHashGrid::query(float x, float y, float r, F&& f) {
    if (++current_stamp == 0) { fill(stamp.begin(), stamp.end(), 0u); current_stamp = 1; }
    int x0, y0, x1, y1;
    cellRange(x, y, r, x0, y0, x1, y1);
    for (int cy = y0; cy <= y1; ++cy) {
        for (int cx = x0; cx <= x1; ++cx) {
            for (Entity* other : cells[(size_t)cy * cols + cx]) {
                uint32_t& st = stamp[other->id];
                if (st == current_stamp) continue;
                st = current_stamp;
                f(other);
            }
        }
    }
}

void SpatialHashGrid::clear() {
    for (auto& c : cells) c.clear();
}

void SpatialHashGrid::build(const vector<Entity*>& entities) {
    clear();
    size_t max_id = 0;
    for (auto e : entities) max_id = max<size_t>(max_id, e->id);
    if (stamp.size() < max_id + 1) stamp.resize(max_id + 1, 0);

    for (auto e : entities) {
        if (!e->active) continue;
        int x0, y0, x1, y1;
        cellRange(e->position.x, e->position.y, e->get_collRadius(), x0, y0, x1, y1);
        for (int cy = y0; cy <= y1; ++cy)
            for (int cx = x0; cx <= x1; ++cx)
                cells[(size_t)cy * cols + cx].push_back(e);
    }
}

void SpatialHashGrid::computeCollisions(const vector<Entity*>& entities) {
    for (auto e : entities) {
        if (!e->active) continue;
        query(e->position.x, e->position.y, e->get_collRadius(), [&](Entity* other) {
            // só testa pares com id maior, para não processar A-B e B-A
            if (other->id <= e->id || !other->active || !e->active) return;
            if (e->coll_check(other)) e->coll_response(other);
        });
    }
}

void SpatialHashGrid::computeFOV(const vector<Entity*>& entities) {
    for (auto e : entities) {
        if (!e->active || e->type == 1) continue;   // só naves (tipo 0 e 2) enxergam
        Ship* s = static_cast<Ship*>(e);

        s->reset_sensors();
        s->sense_walls();

        query(s->position.x, s->position.y, s->get_ray_max_dist(), [&](Entity* other) {
            if (other != s && other->active) s->update_sensor_with_entity(other);
        });
    }
}
