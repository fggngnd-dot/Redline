#pragma once
// Drawing park chess (activities/ParkChess.h): turned wooden Staunton pieces
// on the stone table's inlaid board, the piece in Teo's hand, where it can
// go, the last move, a two-faced chess clock, the camera from Teo's stool and
// the HUD (both clocks, the moves so far, the hustler's mouth).

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <array>
#include <memory>
#include <vector>

namespace sandbox::activities {

class ParkChess;

// The inlaid squares' colours: the place's tables are built with them, the view tints over them.
extern const float kChessLight[3];
extern const float kChessDark[3];

class ChessView {
public:
    ChessView();
    ~ChessView();
    void draw(const ParkChess& game, std::vector<redline::MeshInstance>& out) const;
    bool camera(const ParkChess& game, glm::vec3& position, glm::vec3& lookAt, float& fovY) const;
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const ParkChess& game, float now, bool hidden) const;

private:
    std::array<std::unique_ptr<redline::Mesh>, 14> m_pieces; // [colour * 7 + type]
    std::unique_ptr<redline::Mesh> m_dot, m_frame, m_clock, m_lightMark, m_darkMark;
};

} // namespace sandbox::activities
