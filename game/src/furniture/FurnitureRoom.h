#pragma once
// A furnished test room, high above the city, to look at the catalogue and
// time it: --furniture-room NAME stands every piece of a group ("seating"),
// one piece in all its variants, or everything ("all") in rows on a wooden
// floor under the game's room light. "empty" is the bare room, to compare
// frame times with.

#include "furniture/FurnitureStream.h"

#include <memory>

namespace sandbox::furniture {

class FurnitureRoom {
public:
    // Loads what it needs (waits for it). `copies`: that many of each; `variants`: one piece brings all its variants.
    FurnitureRoom(FurnitureStream& stream, redline::Renderer& renderer, const std::string& what, int copies,
                  const glm::vec3& origin, bool variants = true);

    // `open`: how far every door and drawer stands open (0..1).
    void draw(FurnitureStream& stream, float open, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out,
              bool furnished = true);

    // Where to stand to see it all: `angle` degrees round from the front, `height` metres above the
    // floor, `zoom` 1 = it just fills the picture (0.5 = twice as near). Yaw and pitch in degrees (fly camera).
    void frame(float angle, float height, float zoom, glm::vec3& position, float& yaw, float& pitch, float fovY = 70.0f) const;
    void turn(float yaw); // every piece on its own spot (radians)

    size_t count() const { return m_placed.size(); }
    // The room's lights, and the soft shade under what stands on its floor.
    void light(const FurnitureStream& stream, redline::Renderer& renderer) const;

private:
    std::vector<Placed> m_placed;
    std::vector<float> m_open;
    std::unique_ptr<redline::Mesh> m_room;
    glm::vec3 m_origin{0.0f};
    redline::Bounds m_filled; // what the pieces take up, relative to the origin
    redline::Bounds m_inside; // the room's air
};

// A photo shoot (--furniture-shoot FOLDER): each piece the name stands for, alone in the room, from
// the front, the side, behind, close by and with its doors open, then with its variants. One picture
// every kFrames frames; the log gets each piece's GPU time.
class FurnitureShoot {
public:
    static constexpr long kFrames = 24;
    struct View {
        const char* name;
        float angle, height, zoom, open;
        bool variants;
        float turn = 0.0f; // degrees the piece is turned round (to see its back: it stands by the wall)
    };
    FurnitureShoot(const FurnitureStream& stream, const std::string& what, std::string folder);

    // Start of frame `frame` (0 = the first of the shoot). Swaps the room when it's the next piece's turn,
    // aims the camera, and names the picture to take this frame. False when there is nothing left.
    bool step(long frame, float gpuMs, FurnitureStream& stream, redline::Renderer& renderer, const glm::vec3& origin,
              std::unique_ptr<FurnitureRoom>& room, glm::vec3& position, float& yaw, float& pitch, float& fovY, float& open,
              std::string& picture);

private:
    struct Shot {
        int piece;
        View view;
    };
    std::vector<Shot> m_shots;
    std::vector<std::unique_ptr<FurnitureRoom>> m_old; // the card may still be drawing them
    std::string m_folder;
    int m_piece = -1;
    bool m_variants = false;
    double m_ms = 0.0;
    int m_timed = 0;
};

// --furniture-bench: what the furniture costs. Shows and hides it every kFrames frames in one run, so
// whatever else is using the computer weighs on both sides alike; the log gets both medians.
class FurnitureBench {
public:
    static constexpr long kFrames = 40, kTurns = 24;
    // Is the furniture drawn in frame `frame` (0 = the first of the test)? Notes last frame's GPU time.
    bool shown(long frame, float gpuMs, size_t triangles);
    bool done(long frame) const { return frame >= kFrames * kTurns; }
    void report(const FurnitureRoom& room, const FurnitureStream& stream) const;

private:
    std::vector<float> m_ms[2];
    size_t m_triangles[2] = {};
};

} // namespace sandbox::furniture
