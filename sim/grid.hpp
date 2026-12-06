#pragma once

#include <algorithm>
#include <vector>

// Uniform grid that buckets birds by cell so neighbor queries only look nearby.
// Rebuilt from scratch every step with a counting sort: O(n), no per-cell allocations.
class Grid {
public:
    // Fit the grid to the birds' bounding box and bucket them.
    // cellSize must be >= the query radius used with forEachNear().
    void build(const float* px, const float* py, const float* pz, int count, float cellSize);

    // Call fn(j) for every bird j in the 3x3x3 block of cells around point (x, y, z).
    // Includes the querying bird itself; callers filter by distance.
    template <class Fn>
    void forEachNear(float x, float y, float z, Fn&& fn) const {
        const int cx = coord(x, minX_, nx_);
        const int cy = coord(y, minY_, ny_);
        const int cz = coord(z, minZ_, nz_);
        for (int z2 = std::max(cz - 1, 0); z2 <= std::min(cz + 1, nz_ - 1); ++z2)
            for (int y2 = std::max(cy - 1, 0); y2 <= std::min(cy + 1, ny_ - 1); ++y2)
                for (int x2 = std::max(cx - 1, 0); x2 <= std::min(cx + 1, nx_ - 1); ++x2) {
                    const int c = cellIndex(x2, y2, z2);
                    for (int k = cellStart_[c]; k < cellStart_[c + 1]; ++k) fn(sorted_[k]);
                }
    }

    // Find the k nearest birds to bird `self` (excluding itself), searching at most
    // `maxRing` rings of cells outward. Writes indices to out[] and squared distances to
    // outD2[], nearest first. Returns how many were found (< k only for isolated birds).
    int kNearest(int self, const float* px, const float* py, const float* pz, int k, int* out,
                 float* outD2, int maxRing = 3) const;

    // Bird indices grouped by cell (used to reorder memory in Stage 3).
    const std::vector<int>& sortedIndices() const { return sorted_; }
    float cellSize() const { return cellSize_; }

private:
    int coord(float v, float minV, int n) const {
        return std::clamp(static_cast<int>((v - minV) * invCell_), 0, n - 1);
    }
    int cellIndex(int x, int y, int z) const { return (z * ny_ + y) * nx_ + x; }

    float minX_ = 0, minY_ = 0, minZ_ = 0;
    float cellSize_ = 1, invCell_ = 1;
    int nx_ = 1, ny_ = 1, nz_ = 1;
    std::vector<int> cellStart_; // cells+1 entries; cell c owns sorted_[cellStart_[c]..[c+1])
    std::vector<int> sorted_;    // bird indices grouped by cell
    std::vector<int> birdCell_;  // cell of each bird
    std::vector<int> cursor_;    // scratch write positions for the scatter pass
};
