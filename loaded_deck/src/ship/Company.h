#pragma once
// Who's aboard tonight: the house's people at their posts and the guests.
#include "../People.h"
#include "Hall.h"

namespace deck {

class Company {
public:
    explicit Company(uint64_t seed);
    void step(float dt, const glm::vec3& player);
    void draw(const Stage& s, const People& people, const glm::vec3& eye, float seconds, const glm::vec3& down) const;

private:
    struct Stroller {
        Person who;
        size_t from = 0, to = 0;
        float along = 0.0f, rest = 0.0f;
    };
    std::vector<Person> m_posts;
    std::vector<Stroller> m_strollers;
    Rng m_rng;
};

} // namespace deck
