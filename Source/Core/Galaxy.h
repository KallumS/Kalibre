/*
    Galaxy - where everything goes on the browser's map (decision 0213): each
    group of things a round cluster, the first of them in its middle, and the
    clusters that belong together packed round one another as a galaxy.

    Everything on a map takes a cell of the same size, so nothing overlaps
    however many there are, and the same things always land in the same places.
    Places are in the map's own units; how near it's looked at is the view's.
*/

#pragma once

#include <cstddef>
#include <vector>

namespace kal::galaxy
{

struct Point { float x = 0, y = 0; };
struct Disc { Point at; float r = 0; };

// Cells in staggered rows, counted from the middle outward.
class Cells
{
public:
    Cells (float width, float height) : w (width), h (height) {}
    void upTo (int count);                 // so many can be asked for
    Point at (int n) const { return places[(size_t) n]; }
    int size() const { return (int) places.size(); }
    float reach (int count) const;         // a circle that holds the first so many, corners and all
    float width() const { return w; }
    float height() const { return h; }

private:
    float w, h;
    std::vector<Point> places;
};

struct Cluster { int galaxy = 0, count = 0; };
struct Layout
{
    std::vector<Disc> clusters, galaxies;   // as they were given; an empty one has no radius
    Disc all;
};
// The clusters of each galaxy side by side, `between` apart, then the galaxies, four times that.
Layout lay (const std::vector<Cluster>&, int galaxies, Cells&, float between);

// Circles packed round the first ones, touching at most: the biggest nearest the middle.
std::vector<Point> pack (const std::vector<float>& radii);

} // namespace kal::galaxy
