// test/unit/layout/test_moli_group4.cp
// Phase 1078 runtime verification for Moli Group 4 (inline_extras.cp):
// 1. FontSourceRegistry (family registration, alias resolution, weight/slope matching)
// 2. NumericReuseCache (isNumericReusableText, measureNumericRunFast, hit/miss caching)
// 3. LineClampPlan (computeLineClampPlan clamped vs unclamped)
// 4. Replaced object-fit & SvgViewBox (resolveSvgViewBoxRatio, resolveObjectFitRect)
// 5. FormControlMetrics (Text, Checkbox, Radio, Textarea, Select, Progress, Hidden)
// 6. CSS Counter Styles 3 & OutsideMarkerGeometry (formatCounterStyle, computeOutsideMarkerGeometry)

import { test, expect_eq } from "cap:test";
import { LayoutRect } from "../../../src/layout/layout_model.cp";
import {
    FontStyleSlope,
    FontRegistrationError,
    FontSourceRegistry,
    NumericGlyphMetrics,
    NumericReuseCache,
    isNumericReusableText,
    measureNumericRunFast,
    LineClampPlan,
    computeLineClampPlan,
    ObjectFitMode,
    SvgViewBox,
    resolveSvgViewBoxRatio,
    resolveObjectFitRect,
    FormInputKind,
    FormControlMetrics,
    computeFormControlMetrics,
    ListStyleTypeExt,
    formatCounterStyle,
    OutsideMarkerGeometry,
    computeOutsideMarkerGeometry,
} from "../../../src/layout/inline_extras.cp";

fn approxEq(a: f32, b: f32): bool {
    const d = if (a > b) a - b else b - a;
    return d < 0.5;
}

fn runFontSourceRegistryTest()! {
    const alloc = std.heap.page_allocator;

    let reg = FontSourceRegistry.init(alloc);
    defer reg.deinit();

    const r1 = reg.registerFace("Inter", 400, FontStyleSlope.Normal, 1024);
    expect_eq(r1 == FontRegistrationError.None, true);
    const r2 = reg.registerFace("Inter", 700, FontStyleSlope.Normal, 1024);
    expect_eq(r2 == FontRegistrationError.None, true);
    reg.registerAlias("sans-ui", "Inter")?;

    expect_eq(reg.familyCount() >= 1, true);
    expect_eq(reg.hasFamily("Inter"), true);

    const resolved = reg.resolveAlias("sans-ui");
    expect_eq(std.mem.eql(u8, resolved, "Inter"), true);

    const matched = reg.matchBestFace("Inter", 700, FontStyleSlope.Normal);
    expect_eq(matched != null, true);
    if (face := matched) {
        expect_eq(face.descriptor.weight == 700, true);
    }
}

fn runNumericReuseCacheTest()! {
    const alloc = std.heap.page_allocator;

    expect_eq(isNumericReusableText("12,345.67%"), true);
    expect_eq(isNumericReusableText("abc"), false);

    const metrics = NumericGlyphMetrics{
        digit_advance: 9.0,
        minus_advance: 8.0,
        plus_advance: 8.0,
        dot_advance: 4.5,
        comma_advance: 4.5,
        colon_advance: 4.5,
        slash_advance: 6.0,
        percent_advance: 12.0,
        space_advance: 4.0,
        line_height: 19.2,
        ascent: 14.0,
        descent: 4.0,
    };

    const fast_w = measureNumericRunFast("12,345.67%", metrics, 0.0);
    expect_eq(fast_w > 0.0, true);

    let cache = NumericReuseCache.init(alloc);
    defer cache.deinit();

    const w1 = cache.lookupOrMeasure(0x1234, 16.0, "12,345.67%", metrics, 0.0);
    expect_eq(cache.hitCount() == 0, true);
    expect_eq(cache.missCount() == 1, true);

    const w2 = cache.lookupOrMeasure(0x1234, 16.0, "12,345.67%", metrics, 0.0);
    expect_eq(cache.hitCount() == 1, true);
    expect_eq(cache.missCount() == 1, true);

    expect_eq(approxEq(w1, w2), true);
    expect_eq(approxEq(w1, fast_w), true);
}

fn runLineClampPlanTest()! {
    const clamped: LineClampPlan = computeLineClampPlan(5, 3, 200.0, 18.0);
    expect_eq(clamped.clamped, true);
    expect_eq(clamped.visible_lines == 3, true);
    expect_eq(approxEq(clamped.available_last_line_width, 182.0), true);

    const unclamped: LineClampPlan = computeLineClampPlan(2, 3, 200.0, 18.0);
    expect_eq(unclamped.clamped, false);
}

fn runObjectFitAndSvgViewBoxTest()! {
    const ratio = resolveSvgViewBoxRatio(SvgViewBox{
        min_x: 0.0,
        min_y: 0.0,
        width: 200.0,
        height: 100.0,
    });
    expect_eq(ratio != null, true);
    if (r := ratio) {
        expect_eq(approxEq(r, 2.0), true);
    }

    const container = LayoutRect.new(0.0, 0.0, 100.0, 100.0);

    const fit_contain = resolveObjectFitRect(container, 200.0, 100.0, ObjectFitMode.Contain, 0.5, 0.5);
    expect_eq(approxEq(fit_contain.paint_rect.width, 100.0), true);
    expect_eq(approxEq(fit_contain.paint_rect.height, 50.0), true);
    expect_eq(fit_contain.clipped, false);

    const fit_cover = resolveObjectFitRect(container, 200.0, 100.0, ObjectFitMode.Cover, 0.5, 0.5);
    expect_eq(approxEq(fit_cover.paint_rect.width, 200.0), true);
    expect_eq(approxEq(fit_cover.paint_rect.height, 100.0), true);
    expect_eq(fit_cover.clipped, true);

    const fit_fill = resolveObjectFitRect(container, 200.0, 100.0, ObjectFitMode.Fill, 0.5, 0.5);
    expect_eq(approxEq(fit_fill.paint_rect.width, 100.0), true);
    expect_eq(approxEq(fit_fill.paint_rect.height, 100.0), true);
    expect_eq(fit_fill.clipped, false);

    const fit_scale_down = resolveObjectFitRect(container, 200.0, 100.0, ObjectFitMode.ScaleDown, 0.5, 0.5);
    expect_eq(approxEq(fit_scale_down.paint_rect.width, 100.0), true);
    expect_eq(approxEq(fit_scale_down.paint_rect.height, 50.0), true);
    expect_eq(fit_scale_down.clipped, false);
}

fn runFormControlMetricsTest()! {
    const text_m: FormControlMetrics = computeFormControlMetrics(FormInputKind.Text, 16.0, 19.2, 20, 1);
    expect_eq(text_m.intrinsic_width > 0.0, true);
    expect_eq(text_m.intrinsic_height > 0.0, true);
    expect_eq(text_m.baseline_offset > 0.0, true);

    const checkbox_m: FormControlMetrics = computeFormControlMetrics(FormInputKind.Checkbox, 16.0, 19.2, 0, 0);
    expect_eq(checkbox_m.intrinsic_width > 0.0, true);
    expect_eq(approxEq(checkbox_m.intrinsic_width, checkbox_m.intrinsic_height), true);

    const radio_m: FormControlMetrics = computeFormControlMetrics(FormInputKind.Radio, 16.0, 19.2, 0, 0);
    expect_eq(radio_m.intrinsic_width > 0.0, true);
    expect_eq(approxEq(radio_m.intrinsic_width, radio_m.intrinsic_height), true);

    const ta_small: FormControlMetrics = computeFormControlMetrics(FormInputKind.Textarea, 16.0, 19.2, 20, 2);
    const ta_large: FormControlMetrics = computeFormControlMetrics(FormInputKind.Textarea, 16.0, 19.2, 20, 6);
    expect_eq(ta_large.intrinsic_height > ta_small.intrinsic_height, true);

    const select_m: FormControlMetrics = computeFormControlMetrics(FormInputKind.Select, 16.0, 19.2, 0, 1);
    expect_eq(select_m.intrinsic_width > 0.0, true);
    expect_eq(select_m.intrinsic_height > 0.0, true);

    const progress_m: FormControlMetrics = computeFormControlMetrics(FormInputKind.Progress, 16.0, 19.2, 0, 0);
    expect_eq(progress_m.intrinsic_width > 0.0, true);
    expect_eq(progress_m.intrinsic_height > 0.0, true);

    const hidden_m: FormControlMetrics = computeFormControlMetrics(FormInputKind.Hidden, 16.0, 19.2, 0, 0);
    expect_eq(approxEq(hidden_m.intrinsic_width, 0.0), true);
    expect_eq(approxEq(hidden_m.intrinsic_height, 0.0), true);
}

fn runCounterStylesAndMarkerTest()! {
    const alloc = std.heap.page_allocator;

    const s_dec = formatCounterStyle(alloc, ListStyleTypeExt.Decimal, 42, true)?;
    defer alloc.free(s_dec);
    expect_eq(std.mem.indexOf(u8, s_dec, "42") != null, true);

    const s_lroman = formatCounterStyle(alloc, ListStyleTypeExt.LowerRoman, 4, false)?;
    defer alloc.free(s_lroman);
    expect_eq(std.mem.eql(u8, s_lroman, "iv"), true);

    const s_uroman = formatCounterStyle(alloc, ListStyleTypeExt.UpperRoman, 1999, false)?;
    defer alloc.free(s_uroman);
    expect_eq(std.mem.eql(u8, s_uroman, "MCMXCIX"), true);

    const s_lalpha_1 = formatCounterStyle(alloc, ListStyleTypeExt.LowerAlpha, 1, false)?;
    defer alloc.free(s_lalpha_1);
    expect_eq(std.mem.eql(u8, s_lalpha_1, "a"), true);

    const s_lalpha_27 = formatCounterStyle(alloc, ListStyleTypeExt.LowerAlpha, 27, false)?;
    defer alloc.free(s_lalpha_27);
    expect_eq(std.mem.eql(u8, s_lalpha_27, "aa"), true);

    const s_dlz = formatCounterStyle(alloc, ListStyleTypeExt.DecimalLeadingZero, 7, false)?;
    defer alloc.free(s_dlz);
    expect_eq(std.mem.eql(u8, s_dlz, "07"), true);

    const content_x: f32 = 40.0;
    const content_width: f32 = 200.0;
    const ltr_geo: OutsideMarkerGeometry = computeOutsideMarkerGeometry(content_x, 10.0, content_width, 16.0, 19.2, 14.0, false);
    expect_eq(ltr_geo.marker_x < content_x, true);

    const rtl_geo: OutsideMarkerGeometry = computeOutsideMarkerGeometry(content_x, 10.0, content_width, 16.0, 19.2, 14.0, true);
    expect_eq(rtl_geo.marker_x >= content_x + content_width, true);
}

pub fn main()! {
    test("1. FontSourceRegistry (family, alias, best face weight match)", fn()! {
        runFontSourceRegistryTest()?;
    });
    test("2. NumericReuseCache (reusable check, fast measure, hit/miss)", fn()! {
        runNumericReuseCacheTest()?;
    });
    test("3. LineClampPlan (clamped & unclamped)", fn()! {
        runLineClampPlanTest()?;
    });
    test("4. Replaced object-fit & SvgViewBox", fn()! {
        runObjectFitAndSvgViewBoxTest()?;
    });
    test("5. FormControlMetrics (Text, Checkbox, Radio, Textarea, Select, Progress, Hidden)", fn()! {
        runFormControlMetricsTest()?;
    });
    test("6. CSS Counter Styles 3 & OutsideMarkerGeometry (LTR & RTL)", fn()! {
        runCounterStylesAndMarkerTest()?;
    });
}
