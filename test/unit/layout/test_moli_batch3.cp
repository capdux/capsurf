// test/unit/layout/test_moli_batch3.cp
// Batch 3 runtime verification for Moli-layout deep 1:1 port:
// 1. src/layout/style_gradient.cp (NumericStyle fingerprint, CSS Images 4 linear/radial/conic gradients, color-space interpolation)
// 2. src/layout/paint_extras.cp (RoundedRect radii scaling, clip-path polygon hit test, filter ink outset, object-fit, text decoration)

import { test, expect_eq } from "cap:test";
import * as stylo from "cap:css/stylo";
import { LayoutRect, EdgeSizes } from "../../../src/layout/layout_model.cp";
import {
    extractNumericStyle,
    parseCssGradient,
    sampleGradientAt,
    interpolateGradientColor,
    ColorSpaceKind,
    HueInterpolationMethod,
} from "../../../src/layout/style_gradient.cp";
import {
    CornerRadius,
    CornerRadii,
    normalizeCornerRadii,
    parseClipPath,
    clipPathContainsPoint,
    parseFilterChain,
    computeFilterInkOutset,
    ObjectFitKind,
    computeImagePaintPlan,
    TEXT_DECO_UNDERLINE,
    TextDecorationStyleKind,
    TextFontMetrics,
    computeTextDecorationLines,
} from "../../../src/layout/paint_extras.cp";

fn approxEq(a: f32, b: f32): bool {
    const d = if (a > b) a - b else b - a;
    return d < 1.0;
}

fn runStyleAndGradientTest()! {
    const alloc = std.heap.page_allocator;

    // 1. NumericStyle fingerprint stability
    const cv1 = stylo.ComputedValues.initial();
    const ns1 = extractNumericStyle(&cv1);
    const ns2 = extractNumericStyle(&cv1);
    expect_eq(ns1.fingerprint() == ns2.fingerprint(), true);
    expect_eq(ns1.allLengthsAbsoluteOrAuto(), true);

    // 2. CSS Color 4 gradient color interpolation (sRGB 50% red + blue -> purple ~128,0,128)
    const red = stylo.RgbaColor.rgba(255, 0, 0, 255);
    const blue = stylo.RgbaColor.rgba(0, 0, 255, 255);
    const mid = interpolateGradientColor(red, blue, 0.5, .Srgb, .Shorter);
    expect_eq(mid.r >= 125 && mid.r <= 131 && mid.b >= 125 && mid.b <= 131, true);

    // 3. Parse & sample linear-gradient(to right, #ff0000, #0000ff) across a 200x100 box
    const parsed_opt = parseCssGradient(alloc, "linear-gradient(to right, #ff0000, #0000ff)", red);
    expect_eq(parsed_opt != null, true);
    if (p := parsed_opt) {
        let mut_p = p;
        defer mut_p.deinit(alloc);
        const resolved_opt = mut_p.resolve(alloc, LayoutRect.new(0.0, 0.0, 200.0, 100.0))?;
        expect_eq(resolved_opt != null, true);
        if (rv := resolved_opt) {
            let resolved = rv;
            defer resolved.deinit(alloc);
            const c_left = sampleGradientAt(&resolved, 0.0, 50.0);
            const c_mid = sampleGradientAt(&resolved, 100.0, 50.0);
            const c_right = sampleGradientAt(&resolved, 200.0, 50.0);
            expect_eq(c_left.r >= 250 && c_left.b <= 5, true);
            expect_eq(c_mid.r >= 120 && c_mid.r <= 136 && c_mid.b >= 120 && c_mid.b <= 136, true);
            expect_eq(c_right.b >= 250 && c_right.r <= 5, true);
        }
    }
}

fn runPaintExtrasTest()! {
    // 1. CSS Backgrounds 3 proportional corner-radius reduction (w=100, h=100, r=80 each -> reduced to 50)
    const big = CornerRadius{ x: 80.0, y: 80.0 };
    const norm = normalizeCornerRadii(100.0, 100.0, CornerRadii{
        top_left: big,
        top_right: big,
        bottom_right: big,
        bottom_left: big,
    });
    expect_eq(approxEq(norm.top_left.x, 50.0), true);

    const tri = parseClipPath("polygon(0% 0%, 100% 0%, 50% 100%)", LayoutRect.new(0.0, 0.0, 100.0, 100.0));
    const chain = parseFilterChain("blur(10px) drop-shadow(4px 6px 8px #000)");
    const outset = computeFilterInkOutset(&chain);
    const plan = computeImagePaintPlan(LayoutRect.new(0.0, 0.0, 100.0, 100.0), 200.0, 100.0, .Contain, 50.0, 50.0);
    const fm = TextFontMetrics{};
    const deco = computeTextDecorationLines(
        LayoutRect.new(0.0, 0.0, 120.0, 20.0),
        15.0,
        fm,
        TEXT_DECO_UNDERLINE,
        .Wavy,
        stylo.RgbaColor.rgba(0, 0, 255, 255),
    );
    expect_eq(clipPathContainsPoint(&tri, 50.0, 20.0), true);
    expect_eq(clipPathContainsPoint(&tri, 5.0, 90.0), false);
    expect_eq(outset.top > 15.0 && outset.bottom > 20.0, true);
    expect_eq(approxEq(plan.dst_rect.width, 100.0) && approxEq(plan.dst_rect.height, 50.0), true);
    expect_eq(approxEq(plan.dst_rect.y, 25.0), true);
    expect_eq(deco.line_count == 1, true);
}

pub fn main()! {
    test("1. Moli StyleNumeric & CSS Images 4 Gradient Engine", fn()! {
        runStyleAndGradientTest()?;
    });
    test("2. Moli Paint Extras (RoundedRect, clip-path, filter, object-fit, text-decoration)", fn()! {
        runPaintExtrasTest()?;
    });
}
