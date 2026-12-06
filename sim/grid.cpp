#include "grid.hpp"

#include <cassert>
#include <limits>

void Grid::build(const float* px, const float* py, const float* pz, int count, float cellSize) {
    assert(cellSize > 0.0f);

    // 1. Bounding box of all birds.
    float maxX = std::numeric_limits<float>::lowest(), maxY = maxX, maxZ = maxX;
    minX_ = minY_ = minZ_ = std::numeric_limits<float>::max();
    for (int i = 0; i < count; ++i) {
        minX_ = std::min(minX_, px[i]);
        maxX = std::max(maxX, px[i]);
        minY_ = std::min(minY_, py[i]);
        maxY = std::max(maxY, py[i]);
        minZ_ = std::min(minZ_, pz[i]);
        maxZ = std::max(maxZ, pz[i]);
    }
    if (count == 0) minX_ = minY_ = minZ_ = maxX = maxY = maxZ = 0.0f;

    // 2. Cell size: at least what was asked for, but cap cells per axis to bound memory.
    constexpr int kMaxCellsPerAxis = 64;
    const float extent = std::max({maxX - minX_, maxY - minY_, maxZ - minZ_});
    cellSize_ = std::max(cellSize, extent / kMaxCellsPerAxis);
    invCell_ = 1.0f / cellSize_;
    nx_ = static_cast<int>((maxX - minX_) * invCell_) + 1;
    ny_ = static_cast<int>((maxY - minY_) * invCell_) + 1;
    nz_ = static_cast<int>((maxZ - minZ_) * invCell_) + 1;
    const int cells = nx_ * ny_ * nz_;

    // 3. Count birds per cell. Counts go into cellStart_[c + 1] so step 4 can
    //    turn them into start offsets in place.
    cellStart_.assign(cells + 1, 0);
    birdCell_.resize(count);
    for (int i = 0; i < count; ++i) {
        const int c = cellIndex(coord(px[i], minX_, nx_), coord(py[i], minY_, ny_),
                                coord(pz[i], minZ_, nz_));
        birdCell_[i] = c;
        ++cellStart_[c + 1];
    }

    // 4. Prefix sum: cellStart_[c] = number of birds in all cells before c.
    for (int c = 0; c < cells; ++c) cellStart_[c + 1] += cellStart_[c];

    // 5. Scatter bird indices into their cell's slot range.
    //    Birds are visited in index order, so each cell's list is sorted: deterministic.
    sorted_.resize(count);
    cursor_.assign(cellStart_.begin(), cellStart_.end() - 1);
    for (int i = 0; i < count; ++i) sorted_[cursor_[birdCell_[i]]++] = i;
}
