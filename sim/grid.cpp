#include "grid.hpp"

#include <cassert>
#include <cstdlib>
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

int Grid::kNearest(int self, const float* px, const float* py, const float* pz, int k, int* out,
                   float* outD2, int maxRing) const {
    const float x = px[self], y = py[self], z = pz[self];
    const int cx = coord(x, minX_, nx_), cy = coord(y, minY_, ny_), cz = coord(z, minZ_, nz_);
    int found = 0;

    for (int ring = 0; ring <= maxRing; ++ring) {
        // Visit only the shell of cells exactly `ring` steps away (Chebyshev distance).
        for (int z2 = cz - ring; z2 <= cz + ring; ++z2) {
            if (z2 < 0 || z2 >= nz_) continue;
            for (int y2 = cy - ring; y2 <= cy + ring; ++y2) {
                if (y2 < 0 || y2 >= ny_) continue;
                for (int x2 = cx - ring; x2 <= cx + ring; ++x2) {
                    if (x2 < 0 || x2 >= nx_) continue;
                    const bool onShell = std::abs(x2 - cx) == ring || std::abs(y2 - cy) == ring ||
                                         std::abs(z2 - cz) == ring;
                    if (!onShell) continue;

                    const int c = cellIndex(x2, y2, z2);
                    for (int s = cellStart_[c]; s < cellStart_[c + 1]; ++s) {
                        const int j = sorted_[s];
                        if (j == self) continue;
                        const float dx = px[j] - x, dy = py[j] - y, dz = pz[j] - z;
                        const float d2 = dx * dx + dy * dy + dz * dz;
                        if (found == k && d2 >= outD2[k - 1]) continue; // not better than worst

                        // Insertion into the small sorted list (k is ~7, so this is fast).
                        int pos = found < k ? found++ : k - 1;
                        while (pos > 0 && outD2[pos - 1] > d2) {
                            outD2[pos] = outD2[pos - 1];
                            out[pos] = out[pos - 1];
                            --pos;
                        }
                        outD2[pos] = d2;
                        out[pos] = j;
                    }
                }
            }
        }
        // The bird sits inside its own cell, so every unvisited cell is at least
        // ring * cellSize away. If our k-th best is closer than that, we're done.
        const float safe = static_cast<float>(ring) * cellSize_;
        if (found == k && outD2[k - 1] <= safe * safe) break;
        if (ring >= nx_ && ring >= ny_ && ring >= nz_) break; // searched the whole grid
    }
    return found;
}
