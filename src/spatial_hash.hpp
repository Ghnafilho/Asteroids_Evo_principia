#ifndef SPATIAL_HASH_GRID_H
#define SPATIAL_HASH_GRID_H

#include "entity.hpp"
#include <vector>
#include <cstdint>

// Grade uniforme plana (substitui o unordered_map).
// Cada entidade é inserida em todas as células que sua AABB toca;
// um "carimbo" por consulta evita processar o mesmo par duas vezes.
class SpatialHashGrid {
private:
    float cellSize;
    int cols, rows;
    std::vector<std::vector<Entity*>> cells;   // capacidade reaproveitada entre ticks
    std::vector<uint32_t> stamp;               // indexado por Entity::id
    uint32_t current_stamp = 0;

    void cellRange(float x, float y, float r, int& x0, int& y0, int& x1, int& y1) const;

    // chama f(other) uma única vez para cada entidade cuja AABB cruza o quadrado (x,y,r)
    template<class F> void query(float x, float y, float r, F&& f);

public:
    SpatialHashGrid(float cellSize, int worldW, int worldH);

    void clear();
    void build(const std::vector<Entity*>& entities);
    void computeCollisions(const std::vector<Entity*>& entities);
    void computeFOV(const std::vector<Entity*>& entities);
};

#endif
