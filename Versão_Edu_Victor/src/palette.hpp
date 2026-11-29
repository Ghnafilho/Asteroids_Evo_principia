#ifndef PALETTE_H
#define PALETTE_H

#include "raylib.h"

// Paleta neutra e escura, com um único acento quente usado com moderação.
namespace pal {
    inline constexpr Color bg       = {  11,  11,  10, 255 };  // fora do mundo
    inline constexpr Color world    = {  15,  15,  14, 255 };  // área do mundo
    inline constexpr Color surface  = {  19,  19,  18, 255 };  // painéis
    inline constexpr Color raised   = {  28,  27,  25, 255 };  // trilhas, hover
    inline constexpr Color line     = {  38,  37,  34, 255 };  // bordas finas
    inline constexpr Color ink      = { 228, 224, 216, 255 };  // texto principal
    inline constexpr Color muted    = { 140, 136, 128, 255 };  // texto secundário
    inline constexpr Color faint    = { 104, 100,  94, 255 };  // texto terciário
    inline constexpr Color accent   = { 206, 140,  96, 255 };  // acento (melhor, seleção)
}

#endif
