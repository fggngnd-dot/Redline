#pragma once
// The hand-built places as you play them: doors that open for you (or stay
// locked until you own the place, or until the vault's time lock is
// drilled), the staff at their posts, robbing a till, a teller's drawer, the
// back-office safe or the bank vault, ordering food, buying a home, sleeping
// in it to save, keeping cars in its garage and furnishing it.
//
// Nothing here draws: PlacesView turns this into meshes and the HUD.

#include "furniture/FurnitureCatalog.h"
#include "places/PlaceDesign.h"
#include "services/Services.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>

#include <glm/vec3.hpp>
#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox {

class Simulation;

struct PlaceInput {
    bool interact = false;     // E pressed this frame
    bool interactHeld = false; // E held down
    int browse = 0;            // furniture mode: -1 / +1 through the catalogue (N / M)
    int colour = 0;            // furniture mode: -1 / +1 through the piece's colours (Shift + N / M)
    int rotate = 0;            // furniture mode: turn the piece (Z / C)
    bool place = false;        // furniture mode: buy and put it down (Enter)
    bool remove = false;       // furniture mode: sell the nearest piece back (Backspace)
    glm::vec3 viewPos{0.0f}, viewDir{0.0f, 0.0f, -1.0f};
};

struct DoorState {
    float open = 0.0f; // 0 shut .. 1 wide open
    bool locked = false;
    JPH::BodyID blocker; // a solid panel while it is locked shut
};

// A car kept in a home's garage or parking pad.
struct StoredCar {
    int bay = 0;
    int model = 0;
    uint32_t paint = 0;
    glm::vec3 position{0.0f};
    float yaw = 0.0f;
    float damage = 0.0f; // 0 new .. 1 wrecked: it comes back as it was left
    uint32_t carId = 0; // the car standing there now (0: not spawned)
};

// Something heard at a place this frame (audio A3: WorldAudio::placeSounds plays them).
enum class PlaceSoundKind : uint8_t {
    TillOpen, // a till's drawer springing open (robbed, or a sale rung up)
    Sale,     // a sale: the till, then the receipt printing (scan: the scanner beeps first)
    SafeOpen, // a safe's lock giving
};
struct PlaceSound {
    PlaceSoundKind kind = PlaceSoundKind::TillOpen;
    glm::vec3 at{0.0f};
    bool scan = false;
};

// A piece of the hand-built catalogue (furniture/) standing in a home. Kept by name, so the catalogue
// can grow or change its order without disturbing a saved home.
struct HomePiece {
    std::string id, variant; // variant empty: as modelled
    glm::vec3 position{0.0f};
    float yaw = 0.0f;
    std::vector<float> open; // per moving part, 0 shut .. 1 open (drawn; not saved)
    std::vector<bool> opened; // where each is heading
    float turned = 0.0f, spin = 0.0f;    // a desk chair's top (radians, and a second; not saved)
    float rock = 0.0f, rocking = 0.0f;   // a rocking chair, back from level (the same)
};

struct PlaceState {
    PlaceDesign design;
    std::vector<DoorState> doors;
    std::vector<uint32_t> staffIds; // pedestrians at the staff posts (while the player is near)
    bool staffHere = false;
    std::vector<uint8_t> spotUsed;  // per spot: already emptied
    uint32_t incident = 0;          // the robbery under way (0: none)
    float robbedAt = -1.0f;
    bool alarm = false;             // the police were called
    bool bell = false;              // the alarm bell is ringing (the vault's; a teller's alarm is silent)
    float drill = -1.0f;            // vault time lock: seconds drilled (-1: no drill)
    bool vaultOpen = false;
    bool owned = false;             // homes
    std::vector<Fitting> furniture; // homes: what's in it
    std::vector<HomePiece> pieces;  // homes: the same, from the hand-built catalogue
    std::vector<StoredCar> cars;    // homes: kept cars
    std::vector<JPH::BodyID> furnitureBodies;
    bool furnitureDirty = true;
    // Staff who were taken down or killed (per post: game time, -1 fine). They
    // stay gone until a relief shift comes in while you're away.
    std::vector<float> staffOutAt;
    float rackWreckedAt = -1.0f;    // the police HQ's radio equipment was ripped out
};

class PlaceSystem {
public:
    explicit PlaceSystem(const World& world);
    ~PlaceSystem();

    void update(Simulation& sim, const PlaceInput& in, float dt);
    // Removes every physics body and person the places own (before the simulation goes).
    // People were all cleared (dev menu reset): staff come back as you approach.
    void forgetStaff()
    {
        for (PlaceState& p : m_places) {
            p.staffIds.clear();
            p.staffHere = false;
        }
    }
    void shutdown(Simulation& sim);

    // Is E taken by the places this frame (a prompt, or furniture mode)?
    bool interactKeyTaken() const { return !m_prompt.empty() || m_decorating; }

    const std::vector<PlaceState>& places() const { return m_places; }
    // The 911 room in the police HQ: who's working the consoles, and is the radio in one piece?
    DispatchDesk dispatchDesk(Simulation& sim) const;
    // How long a relief shift takes to come in (seconds, while you're away from the building).
    float reliefAfter = 480.0f;
    static constexpr int kStartingCash = 300000; // a new game's wallet
    int cash() const { return m_cash; }
    // Is this car standing in one of Teo's garage bays (kept, so saved with the home)?
    bool keeps(uint32_t carId) const
    {
        for (const PlaceState& p : m_places)
            for (const StoredCar& c : p.cars)
                if (carId != 0 && c.carId == carId)
                    return true;
        return false;
    }
    // Pays out of the wallet: false (and nothing paid) if there isn't enough.
    bool spend(int dollars)
    {
        if (dollars > m_cash)
            return false;
        m_cash -= dollars;
        return true;
    }
    void addCash(int dollars) { m_cash += dollars; }
    // Sounds at the places since the last call (tills, safes).
    void noteSound(PlaceSoundKind kind, const glm::vec3& at, bool scan = false) { m_sounds.push_back({kind, at, scan}); }
    std::vector<PlaceSound> takeSounds()
    {
        std::vector<PlaceSound> out;
        out.swap(m_sounds);
        return out;
    }
    const std::string& prompt() const { return m_prompt; }
    float progress() const { return m_progress; } // a hold action, 0..1 (negative: none)
    const std::string& message() const { return m_message; }
    float messageAge() const { return m_messageAge; }
    const std::string& status() const { return m_status; } // e.g. "Drilling the time lock: 18 s"

    // The hand-built catalogue (FurnitureStream::pieces(); outlives this). Null: only the old models are sold.
    void setCatalogue(const std::vector<furniture::Piece>* pieces);
    const furniture::Piece* cataloguePiece(const std::string& id) const;
    // For pictures: empties a home and stands these pieces ("id" or "id:variant") round its biggest room.
    void showPieces(int place, const std::vector<std::string>& ids);
    // A home laid out by a file: `piece AREA ID[:VARIANT] X Z DEGREES`, metres from the middle of the place's floor
    // area AREA, and `stand AREA X Z DEGREES`, where the player starts (returned with its angle; else the first area's middle).
    glm::vec4 showLayout(int place, const std::string& file);
    // How high things stand at a point of a home's floor: a table's top, or the floor itself.
    // A chair that turns or rocks, a moment on. `push`: how hard its top is pushed round (radians/s^2).
    void moveChair(HomePiece& h, const furniture::Piece& piece, bool sat, float push, float dt) const;
    float topAt(const PlaceState& p, float x, float z, float floor) const;
    void showSeated(Simulation& sim, int place, int piece); // Teo on the first seat of its piece-th piece
    void shownRoom(int place, glm::vec3& lo, glm::vec3& hi) const; // the room they stand in

    // Teo on a seat of the catalogue's furniture.
    bool seated() const { return m_seatPlace >= 0; }

    // Furniture mode.
    // The catalogue piece about to be bought (null: decorItem(), one of the older models).
    const HomePiece* decorPiece() const { return m_decorPiece >= 0 ? &m_ghostPiece : nullptr; }
    bool decorating() const { return m_decorating; }
    FurnitureId decorItem() const { return m_decorItem; }
    const Fitting& decorGhost() const { return m_ghost; }
    bool decorGhostValid() const { return m_ghostValid; }

    // Rooms with their lights on near `around`, nearest first.
    void litRooms(const glm::vec3& around, float reach, std::vector<redline::Bounds>& out) const;
    // Is p inside one of the places' rooms?
    bool inRoom(const glm::vec3& p) const;

    // Puts the player at a place's front door (cycles with P).
    void teleport(Simulation& sim, int index);
    void teleportNext(Simulation& sim) { teleport(sim, (m_lastTeleport + 1) % kPlaceCount); }

    // Saves and loads the game (cash, homes owned, their furniture and cars).
    bool save(const std::string& path) const;
    bool load(const std::string& path);
    // The places' own save lines (cash, homes, furniture, kept cars), for a
    // save file that holds the rest of the game too (story/SaveGame.h).
    void writeLines(std::ostream& out) const;
    void beginLoad();                       // forget homes, furniture and kept cars
    bool readLine(const std::string& line); // one line; true if it was the places'
    // Saves after something worth keeping (bought a home, slept, kept a car):
    // through `onPersist` when the game sets it (the autosave slot), else to savePath.
    bool persist() const { return onPersist ? onPersist() : save(savePath); }
    std::function<bool()> onPersist;
    // Every home bought and furnished with its starter pieces (for screenshots).
    void ownAllHomes();
    std::string savePath = "redline_save.txt";
    // Other systems' lines in the same save file (the body): written after the
    // places' own, and every line of the file is offered on load.
    std::function<void(std::ostream&)> saveExtra;
    std::function<void(const std::string&)> loadExtra;

private:
    std::vector<PlaceSound> m_sounds;
    void updateDoors(Simulation& sim, PlaceState& p, int index, const glm::vec3& player, bool inCar, float dt);
    void updateStaff(Simulation& sim, PlaceState& p, float distance);
    void updateRobbery(Simulation& sim, PlaceState& p, const PlaceInput& in);
    void updateGarage(Simulation& sim, PlaceState& p, float distance);
    void updateFurnitureBodies(Simulation& sim, PlaceState& p, float distance);
    void interact(Simulation& sim, PlaceState& p, int index, const PlaceInput& in, const glm::vec3& player, float dt,
                  bool& prompted);
    void updateSeat(Simulation& sim, const PlaceInput& in, float dt);
    void leaveSeat(Simulation& sim, bool standUp);
    void updatePieces(Simulation& sim, int place, PlaceState& p, const PlaceInput& in, const glm::vec3& player, bool canUse, float dt,
                      bool& prompted);
    void decorate(Simulation& sim, PlaceState& p, const PlaceInput& in, const glm::vec3& player);
    void say(const std::string& text);
    bool guardComplies(Simulation& sim, const PlaceState& p, int guards) const;

    const World& m_world;
    std::vector<PlaceState> m_places;
    int m_cash = kStartingCash;
    std::string m_prompt, m_message, m_status;
    float m_messageAge = 100.0f;
    float m_progress = -1.0f;
    int m_holdPlace = -1, m_holdSpot = -1;
    bool m_decorating = false;
    int m_decorPlace = -1;
    FurnitureId m_decorItem = FurnitureId::Sofa;
    float m_decorYaw = 0.0f;
    Fitting m_ghost;
    const std::vector<furniture::Piece>* m_catalogue = nullptr;
    // Sitting: which home, piece and seat; how far through sitting down (or getting up) he is.
    int m_seatPlace = -1, m_seatPiece = -1, m_seatNumber = 0;
    glm::vec3 m_seatAt{0.0f}, m_seatFrom{0.0f}; // the seat; where he stood
    float m_seatYaw = 0.0f, m_seatFromYaw = 0.0f, m_seatT = 0.0f, m_seatTime = 0.0f;
    bool m_seatLeaving = false;
    bool m_seatRising = false;    // about to get up: the chair turns back and comes to rest first
    float m_seatTurned = 0.0f;    // how the chair stood when he sat down
    float m_seatLook = 0.0f, m_seatLookFrom = 0.0f; // how far round he has looked since he sat; the view's yaw last frame
    glm::vec3 m_lastMe{0.0f};
    int m_decorPiece = -1;  // index into the catalogue; -1: m_decorItem
    int m_decorColour = -1; // its variant; -1: as modelled
    HomePiece m_ghostPiece;
    bool m_ghostValid = false;
    int m_lastTeleport = -1;
    uint64_t m_rng = 0x9E3779B97F4A7C15ull;
};

} // namespace sandbox
