#pragma once
// What the street's characters carry, all built here: the guitar, the flower
// basket, the clappers and lantern of the fire watch, the noodle rider's
// bicycle and tower of trays, paper bags, a map, a camera, a box of sushi.
// Each is in its own frame, given beside it; metres.
#include "../Geo.h"

#include <redline/Textures.h>

namespace deck::tokyo::props {

// Before TextureLibrary::build: the printed sheet (lantern paper, map, newsprint, wrapping).
void registerTextures(redline::TextureLibrary& lib);

// Strings along x with the headstock at +x, the front faces +y, the bass side
// is -z. Origin: the sound hole, on the face of the soundboard.
redline::MeshData guitar();
inline constexpr float kGuitarDepth = 0.098f;
inline constexpr glm::vec3 kGuitarTail{-0.315f, -0.05f, 0.0f}, kGuitarHeel{0.185f, -0.07f, -0.035f}; // strap ends

// Upright; origin: where a hand closes round the handle (along z).
redline::MeshData flowerBasket(uint32_t seed);
// A wrapped bunch, flowers up; origin: where it's held.
redline::MeshData flowers(uint32_t seed);

// A block of oak; origin: where it's held, long way up +y, strikes on -x. The cord hangs from the end.
redline::MeshData clapper();
// Hangs from the origin.
redline::MeshData lantern();      // rims, hook, cage
redline::MeshData lanternPaper(); // the lit paper
inline constexpr float kLanternMiddle = 0.24f; // below the hook
// A stick, held at the origin, running along +z to the lantern's hook at kPoleTip.
redline::MeshData lanternPole();
inline constexpr glm::vec3 kPoleTip{0.0f, 0.035f, 0.42f};

// The board they stand on is at y = 0, held under the origin. `tall` layers of boxes.
redline::MeshData trays(int tall, uint32_t seed);
redline::MeshData fallenTrays(uint32_t seed); // after the crash: strewn on the ground

// A roadster for deliveries: nose +z, on the ground, x to the left, the origin under the bottom bracket.
struct Bicycle {
    static constexpr float wheel = 0.335f, rear = -0.485f, front = 0.665f; // radius; where the axles are
    static constexpr float crank = 0.165f, bracket = 0.285f, pedalOut = 0.105f, saddleTop = 0.835f;
    static constexpr glm::vec3 head{0.0f, 0.90f, 0.445f};     // on the steering axis
    static constexpr glm::vec3 grip{0.255f, 1.005f, 0.265f};  // the left one, steering straight
    static constexpr glm::vec3 saddle{0.0f, 0.835f, -0.190f}; // where he sits
    static glm::vec3 steerAxis() { return glm::normalize(glm::vec3(0.0f, 0.90f - 0.335f, 0.445f - 0.665f)); }
    static constexpr glm::vec3 lamp{0.0f, 0.80f, 0.565f};
};
redline::MeshData bicycleFrame();
redline::MeshData bicycleFork();   // everything that steers, in the bicycle's frame
redline::MeshData bicycleWheel();  // spins about x
redline::MeshData bicycleCranks(); // spins about x; the left crank up at 0
redline::MeshData bicyclePedal();  // origin: its axle, the tread level

// A brown paper bag, its top rolled over; hangs from the origin.
redline::MeshData paperBag(uint32_t seed);
// Wrapped sushi on a loop of string; hangs from the origin.
redline::MeshData sushiBox();
// A camera on its front (+z), origin: the middle of its back.
redline::MeshData camera();
inline constexpr glm::vec3 kCameraLug{0.068f, 0.030f, 0.012f};
// A sheet map open like a book, facing -z (its reader), origin: the middle of its bottom edge.
redline::MeshData map();
inline constexpr glm::vec2 kMapSize{0.56f, 0.38f};
// A newspaper the wind has opened: 0 one sheet, curled; 1 folded and crushed. Lies in x and y, two-sided.
redline::MeshData news(int how);
// Handle at the origin, shaft up +y. 0 and 1 oiled paper, 2 black cloth, 3 a lady's.
redline::MeshData umbrella(int kind);
// A tin dish of rice and fish, for a cat.
redline::MeshData catDish();

// A flat ribbon along a line, `across` its width (at each point); two-sided.
redline::MeshData ribbon(const std::vector<glm::vec3>& line, const std::vector<glm::vec3>& across, float width, float thick, const Skin& s);

} // namespace deck::tokyo::props
