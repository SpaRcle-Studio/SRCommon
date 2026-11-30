//
// Created by Monika on 27.08.2022.
//

#include <Utils/Math/Noise.h>

/// Table mask which is used to create indexing values
/// (must be length of the tables - 1)
#define SR_NOISE_TABLE_MASK 0xff

namespace SR_MATH_NS {
    uint8_t TableIndex2D(int32_t ix, int32_t iy) {
        return NoiseTable::perm[(ix + NoiseTable::perm[iy & SR_NOISE_TABLE_MASK]) & SR_NOISE_TABLE_MASK];
    }

    uint8_t TableIndex3D(int32_t ix, int32_t iy, int32_t iz) {
        return NoiseTable::perm[(ix + NoiseTable::perm[(iy + NoiseTable::perm[iz & SR_NOISE_TABLE_MASK]) & SR_NOISE_TABLE_MASK]) & SR_NOISE_TABLE_MASK];
    }

    uint8_t TableIndex4D(int32_t ix, int32_t iy, int32_t iz, int32_t it) {
        return NoiseTable::perm[(it + NoiseTable::perm[(ix + NoiseTable::perm[(iy + NoiseTable::perm[iz & SR_NOISE_TABLE_MASK]) & SR_NOISE_TABLE_MASK]) & SR_NOISE_TABLE_MASK]) & SR_NOISE_TABLE_MASK];
    }

    double_t SNoise(double_t x, double_t y) {
        return NoiseTemplate(TableIndex2D, x, y);
    }

    double_t SNoise(double_t x, double_t y, double_t z) {
        return NoiseTemplate(TableIndex3D, x, y, z);
    }

    double_t SNoise(double_t x, double_t y, double_t z, double_t t) {
        return NoiseTemplate(TableIndex4D, x, y, z, t);
    }
}