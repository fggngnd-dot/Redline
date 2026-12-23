#pragma once
// Drawing a heavy truck's load as it leaves the truck and lies on the road (Cars.h Car::pourRate, LoadHeap):
// a dump body's stone running off the floor's end over the hanging tailgate in a loose stream, dust rolling up
// where it lands, and the heap it builds; a mixer's concrete running down its chute, off the lip and spreading
// into a grey pool.

#include "../Cars.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox {

class HeavyLoadView {
public:
    HeavyLoadView();
    ~HeavyLoadView();

    // Every pouring truck near `view` and every heap left on the road. `time` drives the stream (seconds).
    void draw(const CarSystem& cars, const glm::vec3& view, float time, std::vector<redline::MeshInstance>& out) const;

private:
    std::unique_ptr<redline::Mesh> m_heap, m_stone, m_dust, m_pool, m_slurry;
};

} // namespace sandbox
