#pragma once

#include <algorithm>

namespace gmc::editor::android {
// Unreal-inspired landscape workspace: World Outliner on the left,
// large Scene viewport in the centre, Details on the right, Content Browser
// and Output Log along the bottom. Ratios adapt to phone and tablet widths.
struct AndroidEditorLayout {
    bool landscape{false};
    float displayWidth{0.0f};
    float displayHeight{0.0f};
    float menuTop{0.0f};
    float toolbarTop{40.0f};
    float workspaceTop{132.0f};
    float leftWidth{0.0f};
    float detailsWidth{0.0f};
    float bottomHeight{210.0f};
    float viewportLeft{0.0f};
    float viewportRight{0.0f};
    float viewportTop{162.0f};
    float viewportBottom{0.0f};

    AndroidEditorLayout(float width, float height, float hierarchyRatio = 0.18f,
                        float inspectorRatio = 0.23f, float bottomRatio = 0.28f)
        : landscape(width > height * 1.25f), displayWidth(width), displayHeight(height) {
        if (landscape) {
            // Keep all four Unreal-style work areas visible at once. The
            // centre viewport remains the largest region on phone screens.
            leftWidth = std::clamp(width * hierarchyRatio, 210.0f, 300.0f);
            detailsWidth = std::clamp(width * inspectorRatio, 270.0f, 360.0f);
            bottomHeight = std::clamp(height * bottomRatio, 175.0f, 245.0f);
        } else {
            // Portrait fallback keeps the editor usable without compressing
            // the viewport into three desktop columns.
            leftWidth = 0.0f;
            detailsWidth = 0.0f;
            bottomHeight = std::clamp(height * 0.30f, 230.0f, 360.0f);
        }
        viewportLeft = leftWidth;
        viewportRight = std::max(viewportLeft + 120.0f, width - detailsWidth);
        viewportTop = workspaceTop + 30.0f;
        viewportBottom = std::max(viewportTop + 100.0f, height - bottomHeight);
    }

    float ViewportWidth() const { return std::max(1.0f, viewportRight - viewportLeft); }
    float ViewportHeight() const { return std::max(1.0f, viewportBottom - viewportTop); }
};
}
