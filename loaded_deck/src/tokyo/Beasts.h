#pragma once
// Tokyo's cats and rats. Each body is modelled as one smooth solid (ellipsoids
// and tapered limbs melted together, see Beasts.cpp), turned into a mesh when
// the game starts, given fur, and moved by its own little skeleton: feet stay
// where they're put down, the back flexes at a run, tails and ears live.
#include "../ship/Stage.h"

#include <redline/Skinning.h>

#include <array>
#include <memory>
#include <vector>

namespace deck::tokyo {

class Beasts {
public:
    enum class Coat : uint8_t { Calico, Kijitora, Chatora, Tuxedo, Count }; // tortoise and white, brown tabby, red tabby, black and white
    enum class Pose : uint8_t { Stand, Sit, Loaf, Count };                  // Stand also walks and runs

    struct Cat {
        Coat coat = Coat::Kijitora;
        glm::vec3 at{0.0f}; // under the middle of the body
        float yaw = 0.0f;   // faces (sin, cos)
        float speed = 0.0f, phase = 0.0f;
        Pose pose = Pose::Stand; // what it's settling into
        float eat = 0.0f;        // 0..1: head down at a dish
        float lookYaw = 0.0f, lookPitch = 0.0f; // of the head, against the body
        float tail = 0.0f;       // 1 = straight up, pleased to see you
        float fear = 0.0f;       // low, ears flat
        uint32_t seed = 0;
        // One moment on: metres covered at that many metres a second.
        void step(float dt, float metres, float mps);

    private:
        friend class Beasts;
        Pose m_in = Pose::Stand;
        float m_settle = 0.0f;              // 0 standing .. 1 down
        float m_yaw = 0.0f, m_pitch = 0.0f; // the head, catching up
    };
    struct Rat {
        glm::vec3 at{0.0f};
        float yaw = 0.0f, speed = 0.0f, phase = 0.0f;
        float up = 0.0f; // 0..1: sat up, sniffing
        uint32_t seed = 0;
        void step(float metres, float mps);
    };

    void load(); // all cores, a second or two
    void upload();
    void draw(const Stage& s, const Cat& c, const glm::vec3& eye, float seconds) const;
    void draw(const Stage& s, const Rat& r, const glm::vec3& eye, float seconds) const;

private:
    struct Body {
        redline::SkinnedMeshData full, light, fur; // fur: what the shells are drawn from
        std::unique_ptr<redline::Mesh> fullMesh, lightMesh, furMesh;
    };
    void put(const Stage& s, const Body& b, const glm::vec3& at, float yaw, const glm::vec3& eye, float close, float pad) const;
    std::array<std::array<Body, size_t(Pose::Count)>, size_t(Coat::Count)> m_cats;
    Body m_rat;
    mutable std::vector<glm::mat4> m_bones;
};

} // namespace deck::tokyo
