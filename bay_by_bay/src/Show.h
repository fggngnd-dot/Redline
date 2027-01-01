#pragma once
// The demonstration: one vehicle goes through everything it can do, by itself, while you look on.
// It is only drawn: what is solid stays as it stood, so nothing is knocked over and nothing can tip it up.
#include "Fleet.h"

#include <future>
#include <map>

namespace bay {

class Show {
public:
    // `work` is how its gear stands now: it starts from there and ends there.
    Show(const Model& m, const std::array<float, 8>& work, bool inRow);
    ~Show();

    bool ready() const;        // (its separate pieces are on the card)
    void load(int most);       // once a frame: puts at most so many pieces there
    void step(float dt);
    void stop() { m_ending = std::max(m_ending, 0.001f); }
    bool over() const { return m_ending >= 1 || m_t >= m_length; }
    float time() const { return m_t; }
    float length() const { return m_length; }
    void jump(float t) { m_t = t; }

    struct Line { float from; std::string text; };
    const std::vector<Line>& lines() const { return m_lines; }
    int line() const; // the one being shown
    float steer() const { return value("steer"); } // -1..1, + = left
    float engine() const { return value("engine"); }

    void draw(Fleet& fleet, sandbox::OneOffDetail& detail, std::vector<redline::MeshInstance>& out, const glm::vec3& at, const glm::quat& turn, int lights,
              const glm::vec3& eye, const std::array<redline::physics::WheelState, 4>& wheels, const sandbox::OneOffPose& now);
    void bike(sandbox::bikes::BikePackPose& p, glm::vec3& at, int& lights) const;
    std::string check(); // for tests: says which controls never move, or don't come back

private:
    enum class How { Fixed, Use, Steer, SteerSlide, Gear, Pedal, Needle, Wiper, Spin, Axle, Aim, Lever, Level, Posed, Spot };
    struct Part {
        std::string name;
        int parent = -1, which = 0;
        How how = How::Fixed;
        glm::vec3 pivot{0.0f}, axis{0, 1, 0};
        float degrees = 0, slide = 0, both = 0, far = 0.5f; // (far: how far its own shape goes from the pivot)
        std::string control;
        std::vector<glm::vec4> track;
        std::vector<glm::vec3> path;
    };
    struct Scene { int depth; std::string text; std::vector<std::string> controls; };
    struct Move { glm::vec3 by{0.0f}, turn{0.0f}; };
    struct Key { float seconds, lift, roll; std::map<int, Move> moves; };
    struct Play { std::string text; std::vector<Key> keys; float from = 0; std::vector<std::pair<float, int>> at; }; // (when each key is reached; -1 = at rest)
    struct Piece { int part; bool glass; std::shared_ptr<redline::Mesh> mesh; };

    void readOwn();
    void build(const std::array<float, 8>& work, bool inRow);
    void say(const std::string& text) { m_lines.push_back({m_cursor, text}); }
    void key(const std::string& c, float in, float to); // in so many seconds from the cursor it has got there
    void sweep(const std::string& c, float seconds, float to); // there, a moment, and back
    void wait(float s) { m_cursor += s; }
    void scenes(size_t from, size_t to);
    void work();
    float low(const std::array<float, 8>& work) const; // the lowest point of its moving gear
    float value(const std::string& c) const;
    void places(const sandbox::OneOffPose& pose, std::vector<glm::mat3>& turn, std::vector<glm::vec3>& shift, float& lift, float& roll) const;

    const Model& m_model;
    bool m_own = false, m_ownSteer = false, m_detailReady = false;
    std::vector<Part> m_parts;
    std::vector<Scene> m_scenes;
    std::vector<Play> m_plays;
    std::vector<Piece> m_pieces;
    std::future<std::vector<std::pair<std::string, redline::MeshData>>> m_reading;
    std::vector<std::pair<std::string, redline::MeshData>> m_waiting;
    std::map<std::string, std::vector<glm::vec2>> m_keys; // (when, how far)
    std::vector<std::string> m_use; // a catalogue vehicle's pieces opened by hand
    std::vector<Line> m_lines;
    float m_cursor = 0, m_t = 0, m_length = 0, m_ending = 0;
};

} // namespace bay
