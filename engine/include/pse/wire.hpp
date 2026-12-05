#pragma once

#include <cstdint>

namespace pse {

// A wireframe model: points and the edges between them, nothing else.
//
// The Thumby's screen is one bit and 72x40, and a filled triangle on it is a
// white blob. An outline is what reads, so mono games draw edges. They still
// come from .obj files (rule 11): tools/obj2wire.py keeps each polygon's
// outline and drops the diagonals a triangulation would add, and `l`
// elements come through as edges too, for a line with no face behind it.
//
// Like MeshData, the tables are const and live in flash.
struct WireMesh {
    // x, y, z triplets in model units.
    const int16_t* vertices;
    uint16_t vertex_count;
    // Index pairs into `vertices`.
    const uint16_t* edges;
    uint16_t edge_count;
    // Model units per world unit, so a game can place a model in metres.
    int16_t scale;
};

}  // namespace pse
