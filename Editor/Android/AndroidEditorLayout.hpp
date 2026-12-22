#pragma once

#include <algorithm>

namespace gmc::editor::android {
// Responsive Android workspace. Phones use a full-width viewport with a
// bottom tab dock; only larger tablets use the simultaneous desktop columns.
struct AndroidEditorLayout {
    bool landscape{false};
    bool phone{false};
    float displayWidth{0.0f};
    float displayHeight{0.0f};
    float menuHeight{40.0f};
    float toolbarHeight{92.0f};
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
        : landscape(width > height * 1.25f), phone(std::min(width,height) < 600.0f),
          displayWidth(width), displayHeight(height) {
        if (phone && landscape) {
            // Compact, three-dock editor on a phone held horizontally:
            // Outliner | large Scene View | Details, with an asset/output dock.
            // Dimensions are intentionally bounded for an 800-900 px display.
            menuHeight = 46.0f;
            toolbarHeight = 68.0f;
            workspaceTop = menuHeight + toolbarHeight;
            leftWidth = std::clamp(width * 0.19f, 150.0f, 182.0f);
            detailsWidth = std::clamp(width * 0.23f, 180.0f, 218.0f);
            bottomHeight = std::clamp(height * 0.27f, 96.0f, 116.0f);
        } else if (phone) {
            // Portrait remains touch-first: full-width scene with tabbed tools.
            menuHeight = 34.0f;
            toolbarHeight = 56.0f;
            workspaceTop = menuHeight + toolbarHeight;
            leftWidth = 0.0f;
            detailsWidth = 0.0f;
            bottomHeight = std::clamp(height * 0.30f, 230.0f, 360.0f);
        } else if (landscape) {
            menuHeight = 40.0f;
            toolbarHeight = 92.0f;
            workspaceTop = menuHeight + toolbarHeight;
            leftWidth = std::clamp(width * hierarchyRatio, 210.0f, 300.0f);
            detailsWidth = std::clamp(width * inspectorRatio, 270.0f, 360.0f);
            bottomHeight = std::clamp(height * bottomRatio, 175.0f, 245.0f);
        } else {
            menuHeight = 40.0f;
            toolbarHeight = 92.0f;
            workspaceTop = menuHeight + toolbarHeight;
            leftWidth = 0.0f;
            detailsWidth = 0.0f;
            bottomHeight = std::clamp(height * 0.30f, 230.0f, 360.0f);
        }
        viewportLeft = leftWidth;
        viewportRight = std::max(viewportLeft + 120.0f, width - detailsWidth);
        viewportTop = workspaceTop + (phone ? 24.0f : 30.0f);
        viewportBottom = std::max(viewportTop + 80.0f, height - bottomHeight);
    }

    float ViewportWidth() const { return std::max(1.0f, viewportRight - viewportLeft); }
    float ViewportHeight() const { return std::max(1.0f, viewportBottom - viewportTop); }
};
}
