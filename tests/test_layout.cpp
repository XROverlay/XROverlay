#include "test_framework.hpp"

#include "lang/lang_parser.hpp"
#include "ui/ui_builder.hpp"
#include "ui/ui_layout.hpp"

#include <string>
#include <string_view>

namespace {

ui::Widget Build(std::string_view svSource)
{
    const lang::ParseResult objParsed = lang::Parse(svSource);
    if (objParsed.error) {
        throw xrtest::Failure{"parse error: " + objParsed.error->message, __FILE__, __LINE__};
    }
    ui::BuildResult objBuilt = ui::Build(*objParsed.document);
    if (objBuilt.error) {
        throw xrtest::Failure{"build error: " + objBuilt.error->message, __FILE__, __LINE__};
    }
    return std::move(*objBuilt.root);
}

const ui::LayoutContext& Context()
{
    static const ui::LayoutContext objContext{&ui::EstimateText, [](const ui::Widget& objW) { return objW.text; }};
    return objContext;
}

ui::Widget Layout(std::string_view svSource, float fWidth, float fHeight)
{
    ui::Widget objRoot = Build(svSource);
    ui::ComputeLayout(objRoot, {0.0f, 0.0f, fWidth, fHeight}, Context());
    return objRoot;
}

void CheckRect(const xr::Rect& rcR, double dX, double dY, double dW, double dH)
{
    XR_CHECK_NEAR(rcR.x, dX, 1e-3);
    XR_CHECK_NEAR(rcR.y, dY, 1e-3);
    XR_CHECK_NEAR(rcR.width, dW, 1e-3);
    XR_CHECK_NEAR(rcR.height, dH, 1e-3);
}

}

XR_TEST(layout, row_distributes_fill_by_grow_after_padding_and_gaps)
{
    const ui::Widget objRoot = Layout("row { padding: 10; gap: 5; panel { width: 100 } panel { width: fill } panel { width: fill; grow: 3 } }", 500, 100);
    CheckRect(objRoot.rect, 0, 0, 500, 100);
    CheckRect(objRoot.children[0].rect, 10, 10, 100, 80);
    CheckRect(objRoot.children[1].rect, 115, 10, 92.5, 80);
    CheckRect(objRoot.children[2].rect, 212.5, 10, 277.5, 80);
}

XR_TEST(layout, column_justify_and_align_center)
{
    const ui::Widget objRoot =
        Layout("column { justify: center; align: center; panel { width: 40; height: 20 } panel { width: 60; height: 30 } }", 200, 100);
    CheckRect(objRoot.children[0].rect, 80, 25, 40, 20);
    CheckRect(objRoot.children[1].rect, 70, 45, 60, 30);
}

XR_TEST(layout, justify_space_between_and_end)
{
    const ui::Widget objBetween = Layout("row { justify: space_between; panel { width: 10 } panel { width: 10 } panel { width: 10 } }", 100, 10);
    XR_CHECK_NEAR(objBetween.children[0].rect.x, 0.0, 1e-3);
    XR_CHECK_NEAR(objBetween.children[1].rect.x, 45.0, 1e-3);
    XR_CHECK_NEAR(objBetween.children[2].rect.x, 90.0, 1e-3);

    const ui::Widget objEnd = Layout("row { justify: end; gap: 4; panel { width: 10 } panel { width: 20 } }", 100, 10);
    XR_CHECK_NEAR(objEnd.children[0].rect.x, 66.0, 1e-3);
    XR_CHECK_NEAR(objEnd.children[1].rect.x, 80.0, 1e-3);
}

XR_TEST(layout, percent_sizes_resolve_against_content_box)
{
    const ui::Widget objRoot = Layout("row { padding: 0 50; panel { width: 25%; height: 50% } panel { width: 50% } }", 500, 80);
    CheckRect(objRoot.children[0].rect, 50, 0, 100, 40);
    CheckRect(objRoot.children[1].rect, 150, 0, 200, 80);
}

XR_TEST(layout, spacer_pushes_following_widgets_to_the_end)
{
    const ui::Widget objRoot = Layout(R"(row { text { text: "ab"; font_size: 10 } spacer {} button { text: "ok"; width: 50 } })", 300, 40);
    const double dTextWidth = 2 * 10 * 0.52;
    XR_CHECK_NEAR(objRoot.children[0].rect.width, dTextWidth, 1e-3);
    XR_CHECK_NEAR(objRoot.children[1].rect.width, 300 - dTextWidth - 50, 1e-3);
    CheckRect(objRoot.children[2].rect, 250, 0, 50, 40);
}

XR_TEST(layout, stack_overlays_children_with_alignment)
{
    const ui::Widget objCentered = Layout("stack { padding: 5; align: center; panel { width: 20; height: 10 } }", 100, 50);
    CheckRect(objCentered.children[0].rect, 40, 20, 20, 10);

    const ui::Widget objStretched = Layout("stack { padding: 5; panel {} panel { width: 30 } }", 100, 50);
    CheckRect(objStretched.children[0].rect, 5, 5, 90, 40);
    CheckRect(objStretched.children[1].rect, 5, 5, 30, 40);
}

XR_TEST(layout, intrinsic_size_includes_padding_gaps_and_widget_defaults)
{
    const ui::Widget objRoot = Build(R"(column { padding: 2 4; gap: 3; text { text: "abcd"; font_size: 10 } slider {} })");
    const ui::Size objSize = ui::MeasureIntrinsic(objRoot, Context());
    XR_CHECK_NEAR(objSize.width, 120 + 8, 1e-3);
    XR_CHECK_NEAR(objSize.height, 13 + 24 + 3 + 4, 1e-3);

    const ui::Widget objRow = Build(R"(row { gap: 10; button { text: "ab"; font_size: 10 } toggle {} })");
    const ui::Size objRowSize = ui::MeasureIntrinsic(objRow, Context());
    XR_CHECK_NEAR(objRowSize.width, (2 * 10 * 0.56 + 28) + 10 + 40, 1e-3);
    XR_CHECK_NEAR(objRowSize.height, 13 + 12, 1e-3);
}

XR_TEST(layout, overflow_shrinks_auto_children_only)
{
    const ui::Widget objRoot = Layout(R"(row { panel { width: 100 } text { text: "aaaaaaaaaa"; font_size: 20 } })", 150, 30);
    XR_CHECK_NEAR(objRoot.children[0].rect.width, 100.0, 1e-3);
    XR_CHECK_NEAR(objRoot.children[1].rect.width, 50.0, 1e-3);
    XR_CHECK_NEAR(objRoot.children[1].rect.x, 100.0, 1e-3);
}

XR_TEST(layout, nested_boxes_are_offset_by_parent_position)
{
    const ui::Widget objRoot = Layout("column { padding: 10; row { height: 40; padding: 5; panel { width: 20 } } }", 200, 100);
    CheckRect(objRoot.children[0].rect, 10, 10, 180, 40);
    CheckRect(objRoot.children[0].children[0].rect, 15, 15, 20, 30);
}

XR_TEST(layout, slider_and_toggle_geometry)
{
    const ui::Widget objRoot = Layout("column { slider { height: 24 } toggle { height: 30 } }", 200, 100);
    const ui::SliderGeometry objG = ui::SliderGeometryFor(objRoot.children[0]);
    XR_CHECK_NEAR(objG.left, 9.0, 1e-3);
    XR_CHECK_NEAR(objG.right, 191.0, 1e-3);
    XR_CHECK_NEAR(objG.centerY, 12.0, 1e-3);
    const xr::Rect rcT = ui::ToggleRectFor(objRoot.children[1]);
    CheckRect(rcT, 0, 24 + 4, 40, 22);
    XR_CHECK(ui::Contains(objRoot.children[0].rect, 100.0f, 12.0f));
    XR_CHECK(!ui::Contains(objRoot.children[0].rect, 100.0f, 24.0f));
}
