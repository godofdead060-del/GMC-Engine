#pragma once

#include <algorithm>

namespace gmc::editor::android {
// One shared geometry contract for the Android renderer, touch picking and UI.
// Keeping these values together prevents panels from covering the scene or
// touch selection from targeting the wrong part of the viewport.
struct AndroidEditorLayout {
    bool landscape{false};
    float displayWidth{0.0f};
    float displayHeight{0.0f};
    float menuTop{42.0f};
    float toolbarTop{82.0f};
    float workspaceTop{174.0f};
    float leftWidth{0.0f};
    float detailsWidth{0.0f};
    float bottomHeight{210.0f};
    float viewportLeft{0.0f};
    float viewportRight{0.0f};
    float viewportTop{174.0f};
    float viewportBottom{0.0f};

    AndroidEditorLayout(float width, float height, float hierarchyRatio = 0.17f,
                        float inspectorRatio = 0.22f, float bottomRatio = 0.28f)
        : landscape(width > height * 1.25f), displayWidth(width), displayHeight(height) {
        if (landscape) {
            // Landscape phones use a full-width scene viewport. Hierarchy,
            // Inspector, Content and Console live in the touch tab dock below.
            // Never squeeze three desktop columns onto a narrow touchscreen.
            leftWidth = 0.0f;
            detailsWidth = 0.0f;
            bottomHeight = std::clamp(height * 0.31f, 185.0f, 245.0f);
            viewportLeft = 0.0f;
            viewportRight = width;
            viewportTop = workspaceTop;
            viewportBottom = std::max(viewportTop + 100.0f, height - bottomHeight);
        } else {
            bottomHeight = std::clamp(height * bottomRatio, 240.0f, 430.0f);
            viewportLeft = 0.0f;
            viewportRight = width;
            viewportTop = workspaceTop;
            viewportBottom = std::max(viewportTop + 100.0f, height - bottomHeight);
        }
    }

    float ViewportWidth() const { return std::max(1.0f, viewportRight - viewportLeft); }
    float ViewportHeight() const { return std::max(1.0f, viewportBottom - viewportTop); }
};
}
