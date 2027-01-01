#include "ui/Theme.h"

#include <redline/Textures.h>

#include <sstream>

namespace sandbox::ui::theme {

std::vector<std::string> wrap(const redline::OverlayCanvas& canvas, const std::string& text, float px, float width)
{
    std::vector<std::string> lines;
    std::string paragraph;
    std::istringstream paragraphs(text);
    while (std::getline(paragraphs, paragraph)) {
        std::istringstream words(paragraph);
        std::string word, line;
        while (words >> word) {
            const std::string tryLine = line.empty() ? word : line + " " + word;
            if (!line.empty() && canvas.textWidth(tryLine, px) > width) {
                lines.push_back(line);
                line = word;
            } else {
                line = tryLine;
            }
        }
        lines.push_back(line);
    }
    return lines;
}

float keyCap(redline::OverlayCanvas& canvas, const std::string& label, glm::vec2 p, float px, float alpha)
{
    const int font = canvas.font();
    canvas.setFont(kTextFont);
    const float tw = canvas.textWidth(label, px * 0.8f);
    const float padX = px * 0.42f, h = px * 1.25f;
    const float w = tw + padX * 2.0f;
    const glm::vec2 top{p.x, p.y - h * 0.8f};
    canvas.rect(top, {w, h}, redline::Rgba{1.0f, 1.0f, 1.0f, 0.1f * alpha});
    canvas.frame(top, {w, h}, std::max(1.0f, px * 0.07f), text(0.65f * alpha));
    canvas.text(label, {p.x + padX, top.y + h * 0.5f + canvas.capHeight(px * 0.8f) * 0.5f}, px * 0.8f, text(alpha));
    canvas.setFont(font);
    return w;
}

int bakeMenuFonts(redline::OverlayCanvas& canvas)
{
    if (!canvas.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf")))
        return -1;
    if (canvas.addFont(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"), {24.0f, 44.0f}) != kTextFont)
        return -1;
    if (canvas.addFont(redline::assetPath("fonts/atkinsonhyperlegible/AtkinsonHyperlegible-Regular.ttf"), {24.0f, 44.0f}) != kReadableFont)
        return -1;
    const int brush = canvas.addFont(redline::assetPath("fonts/permanentmarker/PermanentMarker-Regular.ttf"), {kBrushSize}, kBrushLetters);
    return brush == kBrushFont ? brush : -1;
}

} // namespace sandbox::ui::theme
