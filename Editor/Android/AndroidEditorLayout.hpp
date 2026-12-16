#pragma once

#include <algorithm>

namespace gmc::editor::android {
struct AndroidEditorLayout {
    bool landscape{false};
    float displayWidth{0.0f};
    float displayHeight{0.0f};
    float menuTop{38.0f};
    float toolbarTop{74.0f};
    float workspaceTop{174.0f};
    float leftWidth{0.0f};
    float detailsWidth{0.0f};
    float outlinerWidth{0.0f};
    float bottomHeight{210.0f};
    float viewportLeft{0.0f};
    float viewportRight{0.0f};
    float viewportTop{64.0f};
    float viewportBottom{0.0f};

    AndroidEditorLayout(float width, float height)
        : landscape(width > height * 1.25f), displayWidth(width), displayHeight(height) {
        if (landscape) {
            leftWidth = std::clamp(width * 0.17f, 190.0f, 250.0f);
            detailsWidth = std::clamp(width * 0.21f, 250.0f, 330.0f);
            outlinerWidth = std::clamp(width * 0.17f, 190.0f, 260.0f);
            bottomHeight = std::clamp(height * 0.27f, 150.0f, 210.0f);
            viewportLeft = leftWidth;
            viewportRight = width - detailsWidth - outlinerWidth;
            viewportTop = workspaceTop;
            viewportBottom = height - bottomHeight;
        } else {
            bottomHeight = std::clamp(height * 0.42f, 280.0f, 410.0f);
            viewportLeft = 0.0f;
            viewportRight = width;
            viewportTop = 64.0f;
            viewportBottom = std::max(viewportTop + 100.0f, height - bottomHeight);
        }
    }

    float ViewportWidth() const { return std::max(1.0f, viewportRight - viewportLeft); }
    float ViewportHeight() const { return std::max(1.0f, viewportBottom - viewportTop); }
};
}
