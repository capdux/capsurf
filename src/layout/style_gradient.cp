// Source: 1:1 port from _ref/moli/moli-layout/src/{style/numeric,style/numeric/grid,gradient,gradient/stops,gradient/interpolation}.rs | Synced: 2026-12-04
//
// Pure CP implementation of two core layout/paint subsystems from moli-layout:
//   Subsystem A: Complete NumericStyle & NumericGridStyle value snapshot, grid track/area/placement
//                parsing & bidirectional Taffy conversion, copy-on-write box overrides, and
//                deterministic FNV-1a 64-bit fingerprinting for incremental layout & repaint gating.
//   Subsystem B: Complete CSS Images 3/4 gradient engine covering linear, radial, conic, and
//                repeating variants, CSS Color 4 color space interpolation (sRGB, sRGB-linear,
//                Oklab, Oklch, HSL, HWB, Lab, Lch), Blink/Moli stop resolution & 9-point
//                interpolation-hint expansion, full CSS gradient string parsing, and pixel sampling.

import { ManagedVec } from "cap:col";
import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import * as sb from "./style_bridge.cp";
import * as lm from "./layout_model.cp";

// ============================================================================
// Global Constants & Math Helpers
// ============================================================================

const FNV1A_OFFSET_BASIS_64: u64 = 0xcbf29ce484222325;
const FNV1A_PRIME_64: u64 = 0x00000100000001b3;

const F32_EPSILON: f32 = 1.1920929e-7;
const F32_MAX_FINITE: f32 = 3.4028234e+38;
const F64_PI: f64 = 3.14159265358979323846;
const F64_TAU: f64 = 6.28318530717958647692;
const F32_PI: f32 = 3.1415927;
const F32_TAU: f32 = 6.2831855;
const F32_FRAC_PI_2: f32 = 1.5707964;
const F32_SQRT_2: f32 = 1.41421356;

const SCROLLBAR_WIDTH_AUTO_PX: f32 = 15.0;
const SCROLLBAR_WIDTH_THIN_PX: f32 = 8.0;
const UNSUPPORTED_INTERPOLATION_SAMPLE_STEPS: usize = 16;
const MAX_INLINE_REPEAT_TRACKS: usize = 16;

const TRANSPARENT_RGBA: stylo.RgbaColor = stylo.RgbaColor{ r: 0, g: 0, b: 0, a: 0 };

fn sg_isFiniteF32(v: f32): bool {
    return !std.math.isNan(v) && !std.math.isInf(v);
}

fn sg_isFiniteF64(v: f64): bool {
    return !std.math.isNan(v) && !std.math.isInf(v);
}

fn sg_finiteOrZero(v: f32?): f32 {
    if (val := v) {
        if (sg_isFiniteF32(val)) {
            return val;
        }
    }
    return 0.0;
}

fn sg_absF32(v: f32): f32 {
    return if (v < 0.0) -v else v;
}

fn sg_absF64(v: f64): f64 {
    return if (v < 0.0) -v else v;
}

fn sg_minF32(a: f32, b: f32): f32 {
    return if (a < b) a else b;
}

fn sg_maxF32(a: f32, b: f32): f32 {
    return if (a > b) a else b;
}

fn sg_clampF32(v: f32, lo: f32, hi: f32): f32 {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

fn sg_clamp01(v: f32): f32 {
    return sg_clampF32(v, 0.0, 1.0);
}

fn sg_hypotF32(dx: f32, dy: f32): f32 {
    const x64: f64 = @floatCast(dx);
    const y64: f64 = @floatCast(dy);
    const sum: f64 = x64 * x64 + y64 * y64;
    const root: f64 = std.math.sqrt(sum);
    const out: f32 = @floatCast(root);
    return out;
}

fn sg_nearlyEqual(left: f32, right: f32): bool {
    const diff = sg_absF32(left - right);
    const scale = sg_maxF32(sg_maxF32(sg_absF32(left), sg_absF32(right)), 1.0);
    return diff <= F32_EPSILON * 8.0 * scale;
}

fn sg_canonicalF32Bits(v: f32): u32 {
    if (std.math.isNan(v)) {
        return 0x7fc00000;
    }
    if (v == 0.0) {
        return 0;
    }
    return @as(u32, @bitCast(v));
}

fn sg_f32BitEq(a: f32, b: f32): bool {
    return sg_canonicalF32Bits(a) == sg_canonicalF32Bits(b);
}

fn sg_optF32BitEq(a: f32?, b: f32?): bool {
    if (av := a) {
        if (bv := b) {
            return sg_f32BitEq(av, bv);
        }
        return false;
    }
    return b == null;
}

fn sg_bytesEq(a: []const u8, b: []const u8): bool {
    return std.mem.eql(u8, a, b);
}

fn sg_asciiLower(ch: u8): u8 {
    if (ch >= 'A' && ch <= 'Z') {
        return ch + 32;
    }
    return ch;
}

fn sg_asciiEqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) {
        return false;
    }
    let idx: usize = 0;
    while (idx < a.len) : (idx += 1) {
        if (sg_asciiLower(a[idx]) != sg_asciiLower(b[idx])) {
            return false;
        }
    }
    return true;
}

fn sg_asciiHasPrefixIgnoreCase(haystack: []const u8, prefix: []const u8): bool {
    if (haystack.len < prefix.len) {
        return false;
    }
    return sg_asciiEqlIgnoreCase(haystack[0..prefix.len], prefix);
}

fn sg_isWhitespace(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == 0x0c;
}

fn sg_trimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && sg_isWhitespace(s[start])) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && sg_isWhitespace(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

// ============================================================================
// Deterministic FNV-1a 64-bit Fingerprint Hasher
// ============================================================================

/// Streaming 64-bit FNV-1a hasher used to compute deterministic layout and grid
/// style fingerprints for incremental invalidation and repaint-only gating.
pub struct Fnv1aHasher {
    state: u64 = FNV1A_OFFSET_BASIS_64,

    static fn init(): Fnv1aHasher {
        return Fnv1aHasher{ state: FNV1A_OFFSET_BASIS_64 };
    }

    fn writeU8(*_, v: u8) {
        const b: u64 = v as u64;
        _.state = (_.state ^ b) *% FNV1A_PRIME_64;
    }

    fn writeBool(*_, v: bool) {
        _.writeU8(if (v) 1 else 0);
    }

    fn writeU16(*_, v: u16) {
        _.writeU8((v & 0xff) as u8);
        _.writeU8(((v >> 8) & 0xff) as u8);
    }

    fn writeI16(*_, v: i16) {
        const raw = @as(u16, @bitCast(v));
        _.writeU16(raw);
    }

    fn writeU32(*_, v: u32) {
        _.writeU8((v & 0xff) as u8);
        _.writeU8(((v >> 8) & 0xff) as u8);
        _.writeU8(((v >> 16) & 0xff) as u8);
        _.writeU8(((v >> 24) & 0xff) as u8);
    }

    fn writeI32(*_, v: i32) {
        const raw = @as(u32, @bitCast(v));
        _.writeU32(raw);
    }

    fn writeU64(*_, v: u64) {
        _.writeU32((v & 0xffffffff) as u32);
        _.writeU32(((v >> 32) & 0xffffffff) as u32);
    }

    fn writeF32(*_, v: f32) {
        _.writeU32(sg_canonicalF32Bits(v));
    }

    fn writeOptF32(*_, v: f32?) {
        if (val := v) {
            _.writeU8(1);
            _.writeF32(val);
        } else {
            _.writeU8(0);
        }
    }

    fn writeBytes(*_, data: []const u8) {
        _.writeU64(data.len as u64);
        let idx: usize = 0;
        while (idx < data.len) : (idx += 1) {
            _.writeU8(data[idx]);
        }
    }

    fn finish(): u64 {
        return _.state;
    }
}

// ============================================================================
// SUBSYSTEM A: NumericStyle & NumericGridStyle
// (1:1 port of _ref/moli/moli-layout/src/style/numeric.rs & numeric/grid.rs)
// ============================================================================

/// Discriminant for a CSS box/sizing/margin/inset/gap numeric length value.
/// Covers intrinsic sizing keywords and linear calc() expressions in addition
/// to standard auto/px/percent values.
pub enum NumericLengthKind: u8 {
    Auto = 0,
    Px = 1,
    Percent = 2,
    MinContent = 3,
    MaxContent = 4,
    FitContentPx = 5,
    FitContentPercent = 6,
    Calc = 7,

    fn isIntrinsic(): bool {
        return _ == .MinContent
            || _ == .MaxContent
            || _ == .FitContentPx
            || _ == .FitContentPercent;
    }

    fn isAbsoluteOrAuto(): bool {
        return _ == .Auto || _ == .Px;
    }
}

/// Complete numeric length representation supporting absolute pixels, percentages
/// (stored as 0.0..=1.0 ratio matching Taffy), intrinsic keywords, fit-content(),
/// and linear `calc(px + pct * basis)` expressions with optional clamping.
pub struct NumericLength {
    kind: NumericLengthKind = .Auto,
    /// Primary numeric payload: px for `Px`/`FitContentPx`, 0..1 ratio for `Percent`/`FitContentPercent`,
    /// or pixel term for `Calc`.
    value: f32 = 0.0,
    /// Secondary percentage ratio (0..1) used when `kind == .Calc`.
    calc_pct: f32 = 0.0,

    static fn auto(): NumericLength {
        return NumericLength{ kind: .Auto, value: 0.0, calc_pct: 0.0 };
    }

    static fn zero(): NumericLength {
        return NumericLength{ kind: .Px, value: 0.0, calc_pct: 0.0 };
    }

    static fn px(v: f32): NumericLength {
        return NumericLength{ kind: .Px, value: v, calc_pct: 0.0 };
    }

    /// Creates a percentage length from a CSS percentage in `[0.0, 100.0]`
    /// (normalized internally to `[0.0, 1.0]` ratio).
    static fn percentFromCss(pct: f32): NumericLength {
        return NumericLength{ kind: .Percent, value: pct / 100.0, calc_pct: 0.0 };
    }

    /// Creates a percentage length from an already-normalized ratio in `[0.0, 1.0]`.
    static fn percent(ratio: f32): NumericLength {
        return NumericLength{ kind: .Percent, value: ratio, calc_pct: 0.0 };
    }

    static fn minContent(): NumericLength {
        return NumericLength{ kind: .MinContent, value: 0.0, calc_pct: 0.0 };
    }

    static fn maxContent(): NumericLength {
        return NumericLength{ kind: .MaxContent, value: 0.0, calc_pct: 0.0 };
    }

    static fn fitContentPx(limit_px: f32): NumericLength {
        return NumericLength{ kind: .FitContentPx, value: limit_px, calc_pct: 0.0 };
    }

    static fn fitContentPercent(ratio: f32): NumericLength {
        return NumericLength{ kind: .FitContentPercent, value: ratio, calc_pct: 0.0 };
    }

    static fn calc(px_term: f32, pct_ratio: f32): NumericLength {
        return NumericLength{ kind: .Calc, value: px_term, calc_pct: pct_ratio };
    }

    static fn fromStyloDim(d: stylo.DimValue): NumericLength {
        switch (d.kind) {
            .Auto => return NumericLength.auto(),
            .Px => return NumericLength.px(d.value),
            .Percent => return NumericLength.percentFromCss(d.value),
        }
    }

    static fn fromTaffyDimension(d: taffy.Dimension): NumericLength {
        switch (d.kind) {
            .Auto => return NumericLength.auto(),
            .Length => return NumericLength.px(d.value),
            .Percent => return NumericLength.percent(d.value),
            else => return NumericLength.auto(),
        }
    }

    static fn fromTaffyLpa(lpa: taffy.LengthPercentageAuto): NumericLength {
        switch (lpa.kind) {
            .Auto => return NumericLength.auto(),
            .Length => return NumericLength.px(lpa.value),
            .Percent => return NumericLength.percent(lpa.value),
            else => return NumericLength.auto(),
        }
    }

    static fn fromTaffyLp(lp: taffy.LengthPercentage): NumericLength {
        switch (lp.kind) {
            .Length => return NumericLength.px(lp.value),
            .Percent => return NumericLength.percent(lp.value),
            else => return NumericLength.zero(),
        }
    }

    fn isAuto(): bool {
        return _.kind == .Auto;
    }

    fn isAbsoluteOrAuto(): bool {
        if (_.kind == .Auto || _.kind == .Px) {
            return true;
        }
        if (_.kind == .Calc) {
            return _.calc_pct == 0.0;
        }
        return false;
    }

    fn isIntrinsic(): bool {
        return _.kind.isIntrinsic();
    }

    fn isPercentageDependent(): bool {
        if (_.kind == .Percent || _.kind == .FitContentPercent) {
            return true;
        }
        if (_.kind == .Calc) {
            return _.calc_pct != 0.0;
        }
        return false;
    }

    fn isZero(): bool {
        if (_.kind == .Px) {
            return _.value == 0.0;
        }
        if (_.kind == .Percent) {
            return _.value == 0.0;
        }
        if (_.kind == .Calc) {
            return _.value == 0.0 && _.calc_pct == 0.0;
        }
        return false;
    }

    /// Resolves this length against an optional containing-block basis in CSS pixels.
    /// Returns `null` for `Auto` and intrinsic keywords, or when a percentage basis is absent.
    fn resolve(basis: f32?): f32? {
        switch (_.kind) {
            .Px => return _.value,
            .Percent => {
                if (b := basis) {
                    return _.value * b;
                }
                return null;
            },
            .Calc => {
                if (_.calc_pct == 0.0) {
                    return _.value;
                }
                if (b := basis) {
                    return _.value + _.calc_pct * b;
                }
                return null;
            },
            .Auto, .MinContent, .MaxContent, .FitContentPx, .FitContentPercent => return null,
        }
    }

    fn resolveOrZero(basis: f32?): f32 {
        if (v := _.resolve(basis)) {
            return v;
        }
        return 0.0;
    }

    fn toTaffyDimension(): taffy.Dimension {
        switch (_.kind) {
            .Px => return taffy.Dimension.length(_.value),
            .Percent => return taffy.Dimension.percent(_.value),
            .Calc => {
                if (_.calc_pct == 0.0) {
                    return taffy.Dimension.length(_.value);
                }
                if (_.value == 0.0) {
                    return taffy.Dimension.percent(_.calc_pct);
                }
                return taffy.Dimension.length(_.value);
            },
            .Auto, .MinContent, .MaxContent, .FitContentPx, .FitContentPercent => return taffy.Dimension.auto(),
        }
    }

    fn toTaffyLpa(): taffy.LengthPercentageAuto {
        switch (_.kind) {
            .Px => return taffy.LengthPercentageAuto.length(_.value),
            .Percent => return taffy.LengthPercentageAuto.percent(_.value),
            .Calc => {
                if (_.calc_pct == 0.0) {
                    return taffy.LengthPercentageAuto.length(_.value);
                }
                if (_.value == 0.0) {
                    return taffy.LengthPercentageAuto.percent(_.calc_pct);
                }
                return taffy.LengthPercentageAuto.length(_.value);
            },
            .Auto, .MinContent, .MaxContent, .FitContentPx, .FitContentPercent => return taffy.LengthPercentageAuto.auto(),
        }
    }

    fn toTaffyLp(): taffy.LengthPercentage {
        switch (_.kind) {
            .Px => return taffy.LengthPercentage.length(sg_maxF32(_.value, 0.0)),
            .Percent => return taffy.LengthPercentage.percent(sg_maxF32(_.value, 0.0)),
            .Calc => {
                if (_.calc_pct == 0.0) {
                    return taffy.LengthPercentage.length(sg_maxF32(_.value, 0.0));
                }
                if (_.value == 0.0) {
                    return taffy.LengthPercentage.percent(sg_maxF32(_.calc_pct, 0.0));
                }
                return taffy.LengthPercentage.length(sg_maxF32(_.value, 0.0));
            },
            .Auto, .MinContent, .MaxContent, .FitContentPx, .FitContentPercent => return taffy.LengthPercentage.zero(),
        }
    }

    fn eql(other: NumericLength): bool {
        if (_.kind != other.kind) {
            return false;
        }
        return sg_f32BitEq(_.value, other.value) && sg_f32BitEq(_.calc_pct, other.calc_pct);
    }

    fn hashInto(h: *Fnv1aHasher) {
        h.writeU8(@intFromEnum(_.kind));
        h.writeF32(_.value);
        h.writeF32(_.calc_pct);
    }
}

/// 2D numeric size (`width`, `height`) for `size`, `min_size`, `max_size`, and `gap`.
pub struct NumericSize {
    width: NumericLength = NumericLength.auto(),
    height: NumericLength = NumericLength.auto(),

    static fn auto(): NumericSize {
        return NumericSize{
            width: NumericLength.auto(),
            height: NumericLength.auto(),
        };
    }

    static fn zero(): NumericSize {
        return NumericSize{
            width: NumericLength.zero(),
            height: NumericLength.zero(),
        };
    }

    static fn fromPx(w: f32, h: f32): NumericSize {
        return NumericSize{
            width: NumericLength.px(w),
            height: NumericLength.px(h),
        };
    }

    static fn fromTaffySizeDimension(s: taffy.Size<taffy.Dimension>): NumericSize {
        return NumericSize{
            width: NumericLength.fromTaffyDimension(s.width),
            height: NumericLength.fromTaffyDimension(s.height),
        };
    }

    static fn fromTaffySizeLp(s: taffy.Size<taffy.LengthPercentage>): NumericSize {
        return NumericSize{
            width: NumericLength.fromTaffyLp(s.width),
            height: NumericLength.fromTaffyLp(s.height),
        };
    }

    fn toTaffySizeDimension(): taffy.Size<taffy.Dimension> {
        return taffy.Size<taffy.Dimension>{
            width: _.width.toTaffyDimension(),
            height: _.height.toTaffyDimension(),
        };
    }

    fn toTaffySizeLp(): taffy.Size<taffy.LengthPercentage> {
        return taffy.Size<taffy.LengthPercentage>{
            width: _.width.toTaffyLp(),
            height: _.height.toTaffyLp(),
        };
    }

    fn allAbsoluteOrAuto(): bool {
        return _.width.isAbsoluteOrAuto() && _.height.isAbsoluteOrAuto();
    }

    fn eql(other: NumericSize): bool {
        return _.width.eql(other.width) && _.height.eql(other.height);
    }

    fn hashInto(h: *Fnv1aHasher) {
        _.width.hashInto(h);
        _.height.hashInto(h);
    }
}

/// Physical 4-edge numeric rect (`top`, `right`, `bottom`, `left`) for
/// `margin`, `padding`, `border`, and `inset`.
pub struct NumericRect {
    top: NumericLength = NumericLength.zero(),
    right: NumericLength = NumericLength.zero(),
    bottom: NumericLength = NumericLength.zero(),
    left: NumericLength = NumericLength.zero(),

    static fn zero(): NumericRect {
        return NumericRect{
            top: NumericLength.zero(),
            right: NumericLength.zero(),
            bottom: NumericLength.zero(),
            left: NumericLength.zero(),
        };
    }

    static fn auto(): NumericRect {
        return NumericRect{
            top: NumericLength.auto(),
            right: NumericLength.auto(),
            bottom: NumericLength.auto(),
            left: NumericLength.auto(),
        };
    }

    static fn allPx(v: f32): NumericRect {
        return NumericRect{
            top: NumericLength.px(v),
            right: NumericLength.px(v),
            bottom: NumericLength.px(v),
            left: NumericLength.px(v),
        };
    }

    static fn fromPxEdges(t: f32, r: f32, b: f32, l: f32): NumericRect {
        return NumericRect{
            top: NumericLength.px(t),
            right: NumericLength.px(r),
            bottom: NumericLength.px(b),
            left: NumericLength.px(l),
        };
    }

    static fn fromTaffyRectLpa(r: taffy.Rect<taffy.LengthPercentageAuto>): NumericRect {
        return NumericRect{
            top: NumericLength.fromTaffyLpa(r.top),
            right: NumericLength.fromTaffyLpa(r.right),
            bottom: NumericLength.fromTaffyLpa(r.bottom),
            left: NumericLength.fromTaffyLpa(r.left),
        };
    }

    static fn fromTaffyRectLp(r: taffy.Rect<taffy.LengthPercentage>): NumericRect {
        return NumericRect{
            top: NumericLength.fromTaffyLp(r.top),
            right: NumericLength.fromTaffyLp(r.right),
            bottom: NumericLength.fromTaffyLp(r.bottom),
            left: NumericLength.fromTaffyLp(r.left),
        };
    }

    fn toTaffyRectLpa(): taffy.Rect<taffy.LengthPercentageAuto> {
        return taffy.Rect<taffy.LengthPercentageAuto>{
            left: _.left.toTaffyLpa(),
            right: _.right.toTaffyLpa(),
            top: _.top.toTaffyLpa(),
            bottom: _.bottom.toTaffyLpa(),
        };
    }

    fn toTaffyRectLp(): taffy.Rect<taffy.LengthPercentage> {
        return taffy.Rect<taffy.LengthPercentage>{
            left: _.left.toTaffyLp(),
            right: _.right.toTaffyLp(),
            top: _.top.toTaffyLp(),
            bottom: _.bottom.toTaffyLp(),
        };
    }

    fn horizontalSum(basis: f32?): f32 {
        return _.left.resolveOrZero(basis) + _.right.resolveOrZero(basis);
    }

    fn verticalSum(basis: f32?): f32 {
        return _.top.resolveOrZero(basis) + _.bottom.resolveOrZero(basis);
    }

    fn allAbsoluteOrAuto(): bool {
        return _.top.isAbsoluteOrAuto()
            && _.right.isAbsoluteOrAuto()
            && _.bottom.isAbsoluteOrAuto()
            && _.left.isAbsoluteOrAuto();
    }

    fn eql(other: NumericRect): bool {
        return _.top.eql(other.top)
            && _.right.eql(other.right)
            && _.bottom.eql(other.bottom)
            && _.left.eql(other.left);
    }

    fn hashInto(h: *Fnv1aHasher) {
        _.top.hashInto(h);
        _.right.hashInto(h);
        _.bottom.hashInto(h);
        _.left.hashInto(h);
    }
}

// ============================================================================
// CSS Grid Track, Placement, Area & NumericGridStyle
// (1:1 port of _ref/moli/moli-layout/src/style/numeric/grid.rs + track parsing)
// ============================================================================

/// Discriminant for a single CSS Grid track sizing function or repetition.
pub enum NumericGridTrackKind: u8 {
    Auto = 0,
    Px = 1,
    Percent = 2,
    Fr = 3,
    MinContent = 4,
    MaxContent = 5,
    FitContentPx = 6,
    FitContentPercent = 7,
    MinMax = 8,
    RepeatCount = 9,
    RepeatAutoFill = 10,
    RepeatAutoFit = 11,

    fn isRepeat(): bool {
        return _ == .RepeatCount || _ == .RepeatAutoFill || _ == .RepeatAutoFit;
    }

    fn isIntrinsic(): bool {
        return _ == .Auto
            || _ == .MinContent
            || _ == .MaxContent
            || _ == .FitContentPx
            || _ == .FitContentPercent;
    }
}

/// Leaf track sizing function used inside `repeat(...)` inline lists to avoid
/// recursive value layout while supporting multi-track patterns like
/// `repeat(3, 100px 1fr minmax(50px, auto))`.
pub struct NumericGridSubTrack {
    kind: NumericGridTrackKind = .Auto,
    value: f32 = 0.0,
    min_kind: NumericGridTrackKind = .Auto,
    min_value: f32 = 0.0,
    max_kind: NumericGridTrackKind = .Auto,
    max_value: f32 = 0.0,

    static fn fromTaffy(t: taffy.TrackSizingFunction): NumericGridSubTrack {
        return NumericGridSubTrack{
            kind: sg_taffyTrackKindToNumeric(t.kind),
            value: t.value,
            min_kind: sg_taffyTrackKindToNumeric(t.min_kind),
            min_value: t.min_value,
            max_kind: sg_taffyTrackKindToNumeric(t.max_kind),
            max_value: t.max_value,
        };
    }

    fn toTaffy(): taffy.TrackSizingFunction {
        return taffy.TrackSizingFunction{
            kind: sg_numericTrackKindToTaffy(_.kind),
            value: _.value,
            min_kind: sg_numericTrackKindToTaffy(_.min_kind),
            min_value: _.min_value,
            max_kind: sg_numericTrackKindToTaffy(_.max_kind),
            max_value: _.max_value,
            repeat_count: 1,
            repeat_tracks: [],
        };
    }

    fn eql(other: NumericGridSubTrack): bool {
        return _.kind == other.kind
            && sg_f32BitEq(_.value, other.value)
            && _.min_kind == other.min_kind
            && sg_f32BitEq(_.min_value, other.min_value)
            && _.max_kind == other.max_kind
            && sg_f32BitEq(_.max_value, other.max_value);
    }

    fn hashInto(h: *Fnv1aHasher) {
        h.writeU8(@intFromEnum(_.kind));
        h.writeF32(_.value);
        h.writeU8(@intFromEnum(_.min_kind));
        h.writeF32(_.min_value);
        h.writeU8(@intFromEnum(_.max_kind));
        h.writeF32(_.max_value);
    }
}

fn sg_taffyTrackKindToNumeric(k: taffy.TrackSizingKind): NumericGridTrackKind {
    switch (k) {
        .Auto => return .Auto,
        .Length => return .Px,
        .Percent => return .Percent,
        .Fr => return .Fr,
        .MinContent => return .MinContent,
        .MaxContent => return .MaxContent,
        .FitContentPx => return .FitContentPx,
        .FitContentPercent => return .FitContentPercent,
        .MinMax => return .MinMax,
        .RepeatCount => return .RepeatCount,
        .RepeatAutoFill => return .RepeatAutoFill,
        .RepeatAutoFit => return .RepeatAutoFit,
    }
}

fn sg_numericTrackKindToTaffy(k: NumericGridTrackKind): taffy.TrackSizingKind {
    switch (k) {
        .Auto => return .Auto,
        .Px => return .Length,
        .Percent => return .Percent,
        .Fr => return .Fr,
        .MinContent => return .MinContent,
        .MaxContent => return .MaxContent,
        .FitContentPx => return .FitContentPx,
        .FitContentPercent => return .FitContentPercent,
        .MinMax => return .MinMax,
        .RepeatCount => return .RepeatCount,
        .RepeatAutoFill => return .RepeatAutoFill,
        .RepeatAutoFit => return .RepeatAutoFit,
    }
}

const DEFAULT_SUB_TRACK: NumericGridSubTrack = NumericGridSubTrack{};
const EMPTY_SUB_TRACKS: [MAX_INLINE_REPEAT_TRACKS]NumericGridSubTrack = [DEFAULT_SUB_TRACK; MAX_INLINE_REPEAT_TRACKS];

/// Complete CSS Grid track sizing entry supporting scalar breadths, `minmax(min, max)`,
/// `fit-content(len|pct)`, and `repeat(N|auto-fill|auto-fit, track...)`.
pub struct NumericGridTrack {
    kind: NumericGridTrackKind = .Auto,
    value: f32 = 0.0,
    min_kind: NumericGridTrackKind = .Auto,
    min_value: f32 = 0.0,
    max_kind: NumericGridTrackKind = .Auto,
    max_value: f32 = 0.0,
    repeat_count: u16 = 1,
    repeat_len: u8 = 0,
    repeat_tracks: [MAX_INLINE_REPEAT_TRACKS]NumericGridSubTrack = EMPTY_SUB_TRACKS,

    static fn auto(): NumericGridTrack {
        return NumericGridTrack{ kind: .Auto };
    }

    static fn px(v: f32): NumericGridTrack {
        return NumericGridTrack{ kind: .Px, value: v };
    }

    static fn percent(ratio: f32): NumericGridTrack {
        return NumericGridTrack{ kind: .Percent, value: ratio };
    }

    static fn fr(v: f32): NumericGridTrack {
        return NumericGridTrack{ kind: .Fr, value: v };
    }

    static fn minContent(): NumericGridTrack {
        return NumericGridTrack{ kind: .MinContent };
    }

    static fn maxContent(): NumericGridTrack {
        return NumericGridTrack{ kind: .MaxContent };
    }

    static fn fitContentPx(v: f32): NumericGridTrack {
        return NumericGridTrack{
            kind: .FitContentPx,
            value: v,
            min_kind: .Auto,
            min_value: 0.0,
            max_kind: .Px,
            max_value: v,
        };
    }

    static fn fitContentPercent(ratio: f32): NumericGridTrack {
        return NumericGridTrack{
            kind: .FitContentPercent,
            value: ratio,
            min_kind: .Auto,
            min_value: 0.0,
            max_kind: .Percent,
            max_value: ratio,
        };
    }

    static fn minmax(min_track: NumericGridTrack, max_track: NumericGridTrack): NumericGridTrack {
        return NumericGridTrack{
            kind: .MinMax,
            value: 0.0,
            min_kind: min_track.kind,
            min_value: min_track.value,
            max_kind: max_track.kind,
            max_value: max_track.value,
        };
    }

    static fn repeatCount(count: u16, track: NumericGridTrack): NumericGridTrack {
        let out = NumericGridTrack{
            kind: .RepeatCount,
            value: track.value,
            min_kind: if (track.kind == .MinMax) track.min_kind else track.kind,
            min_value: if (track.kind == .MinMax) track.min_value else track.value,
            max_kind: if (track.kind == .MinMax) track.max_kind else track.kind,
            max_value: if (track.kind == .MinMax) track.max_value else track.value,
            repeat_count: if (count > 0) count else 1,
            repeat_len: 1,
            repeat_tracks: EMPTY_SUB_TRACKS,
        };
        out.repeat_tracks[0] = NumericGridSubTrack{
            kind: track.kind,
            value: track.value,
            min_kind: track.min_kind,
            min_value: track.min_value,
            max_kind: track.max_kind,
            max_value: track.max_value,
        };
        return out;
    }

    static fn repeatAutoFill(track: NumericGridTrack): NumericGridTrack {
        let out = NumericGridTrack{
            kind: .RepeatAutoFill,
            value: track.value,
            min_kind: if (track.kind == .MinMax) track.min_kind else track.kind,
            min_value: if (track.kind == .MinMax) track.min_value else track.value,
            max_kind: if (track.kind == .MinMax) track.max_kind else track.kind,
            max_value: if (track.kind == .MinMax) track.max_value else track.value,
            repeat_count: 1,
            repeat_len: 1,
            repeat_tracks: EMPTY_SUB_TRACKS,
        };
        out.repeat_tracks[0] = NumericGridSubTrack{
            kind: track.kind,
            value: track.value,
            min_kind: track.min_kind,
            min_value: track.min_value,
            max_kind: track.max_kind,
            max_value: track.max_value,
        };
        return out;
    }

    static fn repeatAutoFit(track: NumericGridTrack): NumericGridTrack {
        let out = NumericGridTrack{
            kind: .RepeatAutoFit,
            value: track.value,
            min_kind: if (track.kind == .MinMax) track.min_kind else track.kind,
            min_value: if (track.kind == .MinMax) track.min_value else track.value,
            max_kind: if (track.kind == .MinMax) track.max_kind else track.kind,
            max_value: if (track.kind == .MinMax) track.max_value else track.value,
            repeat_count: 1,
            repeat_len: 1,
            repeat_tracks: EMPTY_SUB_TRACKS,
        };
        out.repeat_tracks[0] = NumericGridSubTrack{
            kind: track.kind,
            value: track.value,
            min_kind: track.min_kind,
            min_value: track.min_value,
            max_kind: track.max_kind,
            max_value: track.max_value,
        };
        return out;
    }

    static fn fromTaffy(t: taffy.TrackSizingFunction): NumericGridTrack {
        let out = NumericGridTrack{
            kind: sg_taffyTrackKindToNumeric(t.kind),
            value: t.value,
            min_kind: sg_taffyTrackKindToNumeric(t.min_kind),
            min_value: t.min_value,
            max_kind: sg_taffyTrackKindToNumeric(t.max_kind),
            max_value: t.max_value,
            repeat_count: t.repeat_count,
            repeat_len: 0,
            repeat_tracks: EMPTY_SUB_TRACKS,
        };
        if (t.repeat_tracks.len > 0) {
            const count = if (t.repeat_tracks.len > MAX_INLINE_REPEAT_TRACKS) MAX_INLINE_REPEAT_TRACKS else t.repeat_tracks.len;
            let idx: usize = 0;
            while (idx < count) : (idx += 1) {
                out.repeat_tracks[idx] = NumericGridSubTrack.fromTaffy(t.repeat_tracks[idx]);
            }
            out.repeat_len = count as u8;
        }
        return out;
    }

    /// Converts this track to a single Taffy `TrackSizingFunction`.
    /// For multi-track `repeat(...)`, callers needing all repeated sub-tracks can use
    /// `toTaffyWithAllocator(allocator)`.
    fn toTaffy(): taffy.TrackSizingFunction {
        switch (_.kind) {
            .Auto => return taffy.TrackSizingFunction.auto(),
            .Px => return taffy.TrackSizingFunction.length(_.value),
            .Percent => return taffy.TrackSizingFunction.percent(_.value),
            .Fr => return taffy.TrackSizingFunction.fr(_.value),
            .MinContent => return taffy.TrackSizingFunction.minContent(),
            .MaxContent => return taffy.TrackSizingFunction.maxContent(),
            .FitContentPx => {
                return taffy.TrackSizingFunction.fitContentPx(_.value);
            },
            .FitContentPercent => {
                return taffy.TrackSizingFunction.fitContentPercent(_.value);
            },
            .MinMax => {
                return taffy.TrackSizingFunction{
                    kind: .MinMax,
                    value: 0.0,
                    min_kind: sg_numericTrackKindToTaffy(_.min_kind),
                    min_value: _.min_value,
                    max_kind: sg_numericTrackKindToTaffy(_.max_kind),
                    max_value: _.max_value,
                    repeat_count: 1,
                    repeat_tracks: [],
                };
            },
            .RepeatCount, .RepeatAutoFill, .RepeatAutoFit => {
                return taffy.TrackSizingFunction{
                    kind: sg_numericTrackKindToTaffy(_.kind),
                    value: _.value,
                    min_kind: sg_numericTrackKindToTaffy(_.min_kind),
                    min_value: _.min_value,
                    max_kind: sg_numericTrackKindToTaffy(_.max_kind),
                    max_value: _.max_value,
                    repeat_count: _.repeat_count,
                    repeat_tracks: [],
                };
            },
        }
    }

    fn toTaffyWithAllocator(allocator: std.mem.Allocator): taffy.TrackSizingFunction! {
        if (!_.kind.isRepeat() || _.repeat_len <= 1) {
            return _.toTaffy();
        }
        const n: usize = _.repeat_len as usize;
        // Taffy ABI slice transferred into TrackSizingFunction.
        let buf = unsafe { allocator.alloc(taffy.TrackSizingFunction, n) }?;
        let idx: usize = 0;
        while (idx < n) : (idx += 1) {
            buf[idx] = _.repeat_tracks[idx].toTaffy();
        }
        if (_.kind == .RepeatCount) {
            return taffy.TrackSizingFunction.repeatTracks(_.repeat_count, buf);
        }
        if (_.kind == .RepeatAutoFill) {
            return taffy.TrackSizingFunction.repeatAutoFillTracks(buf);
        }
        return taffy.TrackSizingFunction.repeatAutoFitTracks(buf);
    }

    fn isAuto(): bool {
        return _.kind == .Auto;
    }

    fn isFlexible(): bool {
        if (_.kind == .Fr) {
            return true;
        }
        if (_.kind == .MinMax) {
            return _.max_kind == .Fr;
        }
        return false;
    }

    fn isFixed(): bool {
        return _.kind == .Px;
    }

    fn isRepeat(): bool {
        return _.kind.isRepeat();
    }

    fn eql(other: NumericGridTrack): bool {
        if (_.kind != other.kind) {
            return false;
        }
        if (!sg_f32BitEq(_.value, other.value)) {
            return false;
        }
        if (_.min_kind != other.min_kind || !sg_f32BitEq(_.min_value, other.min_value)) {
            return false;
        }
        if (_.max_kind != other.max_kind || !sg_f32BitEq(_.max_value, other.max_value)) {
            return false;
        }
        if (_.repeat_count != other.repeat_count || _.repeat_len != other.repeat_len) {
            return false;
        }
        const n: usize = _.repeat_len as usize;
        let idx: usize = 0;
        while (idx < n) : (idx += 1) {
            if (!_.repeat_tracks[idx].eql(other.repeat_tracks[idx])) {
                return false;
            }
        }
        return true;
    }

    fn hashInto(h: *Fnv1aHasher) {
        h.writeU8(@intFromEnum(_.kind));
        h.writeF32(_.value);
        h.writeU8(@intFromEnum(_.min_kind));
        h.writeF32(_.min_value);
        h.writeU8(@intFromEnum(_.max_kind));
        h.writeF32(_.max_value);
        h.writeU16(_.repeat_count);
        h.writeU8(_.repeat_len);
        const n: usize = _.repeat_len as usize;
        let idx: usize = 0;
        while (idx < n) : (idx += 1) {
            _.repeat_tracks[idx].hashInto(h);
        }
    }
}

/// Named grid line record (`[line-name]` at 1-based grid line index).
pub struct NumericGridLineName {
    name: []const u8 = "",
    line: u16 = 1,

    fn toTaffy(): taffy.NamedGridLine {
        return taffy.NamedGridLine{
            name: _.name,
            line: _.line,
        };
    }

    static fn fromTaffy(nl: taffy.NamedGridLine): NumericGridLineName {
        return NumericGridLineName{
            name: nl.name,
            line: nl.line,
        };
    }

    fn eql(other: NumericGridLineName): bool {
        return _.line == other.line && sg_bytesEq(_.name, other.name);
    }

    fn hashInto(h: *Fnv1aHasher) {
        h.writeU16(_.line);
        h.writeBytes(_.name);
    }
}

/// Named rectangular grid template area derived from `grid-template-areas`.
pub struct NumericGridArea {
    name: []const u8 = "",
    row_start: u16 = 1,
    row_end: u16 = 2,
    column_start: u16 = 1,
    column_end: u16 = 2,

    fn toTaffy(): taffy.GridTemplateArea {
        return taffy.GridTemplateArea{
            name: _.name,
            row_start: _.row_start,
            row_end: _.row_end,
            column_start: _.column_start,
            column_end: _.column_end,
        };
    }

    static fn fromTaffy(a: taffy.GridTemplateArea): NumericGridArea {
        return NumericGridArea{
            name: a.name,
            row_start: a.row_start,
            row_end: a.row_end,
            column_start: a.column_start,
            column_end: a.column_end,
        };
    }

    fn eql(other: NumericGridArea): bool {
        return _.row_start == other.row_start
            && _.row_end == other.row_end
            && _.column_start == other.column_start
            && _.column_end == other.column_end
            && sg_bytesEq(_.name, other.name);
    }

    fn hashInto(h: *Fnv1aHasher) {
        h.writeBytes(_.name);
        h.writeU16(_.row_start);
        h.writeU16(_.row_end);
        h.writeU16(_.column_start);
        h.writeU16(_.column_end);
    }
}

/// Discriminant for a CSS Grid line placement (`grid-column-start/end`, `grid-row-start/end`).
pub enum NumericGridPlacementKind: u8 {
    Auto = 0,
    Line = 1,
    Span = 2,
    NamedLine = 3,
    NamedSpan = 4,
}

/// Single grid line placement value with bidirectional Taffy conversion.
pub struct NumericGridPlacement {
    kind: NumericGridPlacementKind = .Auto,
    value: i16 = 0,
    name: []const u8 = "",

    static fn auto(): NumericGridPlacement {
        return NumericGridPlacement{ kind: .Auto, value: 0, name: "" };
    }

    static fn line(index: i16): NumericGridPlacement {
        return NumericGridPlacement{ kind: .Line, value: index, name: "" };
    }

    static fn span(count: u16): NumericGridPlacement {
        let c: i16 = count as i16;
        if (c < 1) {
            c = 1;
        }
        return NumericGridPlacement{ kind: .Span, value: c, name: "" };
    }

    static fn namedLine(line_name: []const u8, nth: i16): NumericGridPlacement {
        const idx: i16 = if (nth == 0) 1 else nth;
        return NumericGridPlacement{ kind: .NamedLine, value: idx, name: line_name };
    }

    static fn namedSpan(line_name: []const u8, count: u16): NumericGridPlacement {
        let c: i16 = count as i16;
        if (c < 1) {
            c = 1;
        }
        return NumericGridPlacement{ kind: .NamedSpan, value: c, name: line_name };
    }

    static fn fromTaffy(p: taffy.GridPlacement): NumericGridPlacement {
        switch (p.kind) {
            .Auto => return NumericGridPlacement.auto(),
            .Line => return NumericGridPlacement.line(p.value),
            .Span => return NumericGridPlacement{ kind: .Span, value: p.value, name: "" },
            .NamedLine => return NumericGridPlacement{ kind: .NamedLine, value: p.value, name: p.name },
            .NamedSpan => return NumericGridPlacement{ kind: .NamedSpan, value: p.value, name: p.name },
        }
    }

    fn toTaffy(): taffy.GridPlacement {
        switch (_.kind) {
            .Auto => return taffy.GridPlacement.auto(),
            .Line => return taffy.GridPlacement.line(_.value),
            .Span => {
                const c: u16 = if (_.value > 0) (_.value as u16) else 1;
                return taffy.GridPlacement.span(c);
            },
            .NamedLine => return taffy.GridPlacement.namedLine(_.name, _.value),
            .NamedSpan => {
                const c: u16 = if (_.value > 0) (_.value as u16) else 1;
                return taffy.GridPlacement.namedSpan(_.name, c);
            },
        }
    }

    fn isAuto(): bool {
        return _.kind == .Auto;
    }

    fn eql(other: NumericGridPlacement): bool {
        return _.kind == other.kind
            && _.value == other.value
            && sg_bytesEq(_.name, other.name);
    }

    fn hashInto(h: *Fnv1aHasher) {
        h.writeU8(@intFromEnum(_.kind));
        h.writeI16(_.value);
        h.writeBytes(_.name);
    }
}

/// Start/end pair for `grid-column` or `grid-row`.
pub struct NumericGridLine {
    start: NumericGridPlacement = NumericGridPlacement.auto(),
    end: NumericGridPlacement = NumericGridPlacement.auto(),

    static fn auto(): NumericGridLine {
        return NumericGridLine{
            start: NumericGridPlacement.auto(),
            end: NumericGridPlacement.auto(),
        };
    }

    /// 1:1 port of `table_track_placement((start, span))` from `moli-layout/src/style/numeric.rs`.
    static fn tableTrackPlacement(start_line: i16, span_count: u16): NumericGridLine {
        return NumericGridLine{
            start: NumericGridPlacement.line(start_line),
            end: NumericGridPlacement.span(span_count),
        };
    }

    static fn fromTaffy(line: taffy.Line<taffy.GridPlacement>): NumericGridLine {
        return NumericGridLine{
            start: NumericGridPlacement.fromTaffy(line.start),
            end: NumericGridPlacement.fromTaffy(line.end),
        };
    }

    fn toTaffy(): taffy.Line<taffy.GridPlacement> {
        return taffy.Line<taffy.GridPlacement>{
            start: _.start.toTaffy(),
            end: _.end.toTaffy(),
        };
    }

    fn isAuto(): bool {
        return _.start.isAuto() && _.end.isAuto();
    }

    fn eql(other: NumericGridLine): bool {
        return _.start.eql(other.start) && _.end.eql(other.end);
    }

    fn hashInto(h: *Fnv1aHasher) {
        _.start.hashInto(h);
        _.end.hashInto(h);
    }
}

/// CSS `grid-auto-flow` value.
pub enum NumericGridAutoFlow: u8 {
    Row = 0,
    Column = 1,
    RowDense = 2,
    ColumnDense = 3,

    static fn fromTaffy(flow: taffy.GridAutoFlow): NumericGridAutoFlow {
        switch (flow) {
            .Row => return .Row,
            .Column => return .Column,
            .RowDense => return .RowDense,
            .ColumnDense => return .ColumnDense,
        }
    }

    fn toTaffy(): taffy.GridAutoFlow {
        switch (_) {
            .Row => return .Row,
            .Column => return .Column,
            .RowDense => return .RowDense,
            .ColumnDense => return .ColumnDense,
        }
    }

    static fn fromStylo(cv: *const stylo.ComputedValues): NumericGridAutoFlow {
        if (cv.flex_grid.grid_auto_flow_column) {
            return .Column;
        }
        switch (cv.grid_extra.grid_auto_flow) {
            .Row => return .Row,
            .Column => return .Column,
            .RowDense => return .RowDense,
            .ColumnDense => return .ColumnDense,
        }
    }
}

// ============================================================================
// CSS Grid Track List, Template Areas & Placement Parsers
// ============================================================================

/// Result of parsing a CSS `grid-template-columns` or `grid-template-rows` track list,
/// capturing both tracks and any bracketed `[line-name ...]` declarations.
pub struct ParsedGridTrackList {
    tracks: ManagedVec<NumericGridTrack> = ManagedVec<NumericGridTrack>.init(std.heap.page_allocator),
    line_names: ManagedVec<NumericGridLineName> = ManagedVec<NumericGridLineName>.init(std.heap.page_allocator),

    static fn init(allocator: std.mem.Allocator): ParsedGridTrackList {
        return ParsedGridTrackList{
            tracks: ManagedVec<NumericGridTrack>.init(allocator),
            line_names: ManagedVec<NumericGridLineName>.init(allocator),
        };
    }

    fn deinit(*_, allocator: std.mem.Allocator) {
        * = allocator;
        _.tracks.deinit();
        _.line_names.deinit();
    }
}

/// Result of parsing a CSS `grid-template-areas` string list.
pub struct ParsedGridAreas {
    areas: ManagedVec<NumericGridArea> = ManagedVec<NumericGridArea>.init(std.heap.page_allocator),
    row_count: u16 = 0,
    column_count: u16 = 0,
    valid: bool = true,

    static fn init(allocator: std.mem.Allocator): ParsedGridAreas {
        return ParsedGridAreas{
            areas: ManagedVec<NumericGridArea>.init(allocator),
        };
    }

    fn deinit(*_, allocator: std.mem.Allocator) {
        * = allocator;
        _.areas.deinit();
    }
}

fn sg_parseF32Prefix(s: []const u8): f32? {
    const trimmed = sg_trimAscii(s);
    if (trimmed.len == 0) {
        return null;
    }
    const parsed = std.fmt.parseFloat(f32, trimmed) catch return null;
    if (!sg_isFiniteF32(parsed)) {
        return null;
    }
    return parsed;
}

fn sg_parseI16Strict(s: []const u8): i16? {
    const trimmed = sg_trimAscii(s);
    if (trimmed.len == 0) {
        return null;
    }
    const parsed = std.fmt.parseInt(i16, trimmed, 10) catch return null;
    return parsed;
}

fn sg_parseU16Strict(s: []const u8): u16? {
    const trimmed = sg_trimAscii(s);
    if (trimmed.len == 0) {
        return null;
    }
    const parsed = std.fmt.parseInt(u16, trimmed, 10) catch return null;
    return parsed;
}

/// Parses a single CSS length/percentage/fr/intrinsic track breadth token such as
/// `auto`, `min-content`, `max-content`, `100px`, `25%`, `1.5fr`, `10rem`, `2em`.
pub fn parseGridTrackBreadth(raw: []const u8): NumericGridTrack? {
    const token = sg_trimAscii(raw);
    if (token.len == 0) {
        return null;
    }
    if (sg_asciiEqlIgnoreCase(token, "auto")) {
        return NumericGridTrack.auto();
    }
    if (sg_asciiEqlIgnoreCase(token, "min-content")) {
        return NumericGridTrack.minContent();
    }
    if (sg_asciiEqlIgnoreCase(token, "max-content")) {
        return NumericGridTrack.maxContent();
    }
    if (token.len >= 2 && sg_asciiEqlIgnoreCase(token[token.len - 2..token.len], "fr")) {
        if (v := sg_parseF32Prefix(token[0..token.len - 2])) {
            return NumericGridTrack.fr(sg_maxF32(v, 0.0));
        }
        return null;
    }
    if (token.len >= 2 && sg_asciiEqlIgnoreCase(token[token.len - 2..token.len], "px")) {
        if (v := sg_parseF32Prefix(token[0..token.len - 2])) {
            return NumericGridTrack.px(sg_maxF32(v, 0.0));
        }
        return null;
    }
    if (token.len >= 3 && sg_asciiEqlIgnoreCase(token[token.len - 3..token.len], "rem")) {
        if (v := sg_parseF32Prefix(token[0..token.len - 3])) {
            return NumericGridTrack.px(sg_maxF32(v * 16.0, 0.0));
        }
        return null;
    }
    if (token.len >= 2 && sg_asciiEqlIgnoreCase(token[token.len - 2..token.len], "em")) {
        if (v := sg_parseF32Prefix(token[0..token.len - 2])) {
            return NumericGridTrack.px(sg_maxF32(v * 16.0, 0.0));
        }
        return null;
    }
    if (token.len >= 1 && token[token.len - 1] == '%') {
        if (v := sg_parseF32Prefix(token[0..token.len - 1])) {
            return NumericGridTrack.percent(sg_maxF32(v / 100.0, 0.0));
        }
        return null;
    }
    if (v := sg_parseF32Prefix(token)) {
        if (v == 0.0) {
            return NumericGridTrack.px(0.0);
        }
    }
    return null;
}

fn sg_findMatchingParen(s: []const u8, open_idx: usize): usize? {
    if (open_idx >= s.len || s[open_idx] != '(') {
        return null;
    }
    let depth: usize = 0;
    let idx: usize = open_idx;
    while (idx < s.len) : (idx += 1) {
        if (s[idx] == '(') {
            depth += 1;
        } else if (s[idx] == ')') {
            depth -= 1;
            if (depth == 0) {
                return idx;
            }
        }
    }
    return null;
}

fn sg_findTopLevelComma(s: []const u8): usize? {
    let depth: usize = 0;
    let idx: usize = 0;
    while (idx < s.len) : (idx += 1) {
        const ch = s[idx];
        if (ch == '(' || ch == '[') {
            depth += 1;
        } else if ((ch == ')' || ch == ']') && depth > 0) {
            depth -= 1;
        } else if (ch == ',' && depth == 0) {
            return idx;
        }
    }
    return null;
}

/// Parses a single track item: breadth, `minmax(a, b)`, `fit-content(len)`, or `repeat(n, tracks)`.
pub fn parseGridTrackItem(raw: []const u8): NumericGridTrack? {
    const token = sg_trimAscii(raw);
    if (token.len == 0) {
        return null;
    }
    if (sg_asciiHasPrefixIgnoreCase(token, "minmax(") && token[token.len - 1] == ')') {
        const inner = sg_trimAscii(token[7..token.len - 1]);
        if (comma := sg_findTopLevelComma(inner)) {
            const min_part = sg_trimAscii(inner[0..comma]);
            const max_part = sg_trimAscii(inner[comma + 1..inner.len]);
            let min_t = NumericGridTrack.auto();
            if (mt := parseGridTrackBreadth(min_part)) {
                min_t = mt;
            } else {
                return null;
            }
            let max_t = NumericGridTrack.auto();
            if (xt := parseGridTrackBreadth(max_part)) {
                max_t = xt;
            } else {
                return null;
            }
            return NumericGridTrack.minmax(min_t, max_t);
        }
        return null;
    }
    if (sg_asciiHasPrefixIgnoreCase(token, "fit-content(") && token[token.len - 1] == ')') {
        const inner = sg_trimAscii(token[12..token.len - 1]);
        if (b := parseGridTrackBreadth(inner)) {
            if (b.kind == .Px) {
                return NumericGridTrack.fitContentPx(b.value);
            }
            if (b.kind == .Percent) {
                return NumericGridTrack.fitContentPercent(b.value);
            }
        }
        return null;
    }
    if (sg_asciiHasPrefixIgnoreCase(token, "repeat(") && token[token.len - 1] == ')') {
        const inner = sg_trimAscii(token[7..token.len - 1]);
        let comma: usize = 0;
        if (ci := sg_findTopLevelComma(inner)) {
            comma = ci;
        } else {
            return null;
        }
        const count_part = sg_trimAscii(inner[0..comma]);
        const body_part = sg_trimAscii(inner[comma + 1..inner.len]);

        let rep_kind: NumericGridTrackKind = .RepeatCount;
        let rep_count: u16 = 1;
        if (sg_asciiEqlIgnoreCase(count_part, "auto-fill")) {
            rep_kind = .RepeatAutoFill;
        } else if (sg_asciiEqlIgnoreCase(count_part, "auto-fit")) {
            rep_kind = .RepeatAutoFit;
        } else {
            if (parsed_n := sg_parseU16Strict(count_part)) {
                if (parsed_n == 0) {
                    return null;
                }
                rep_count = parsed_n;
            } else {
                return null;
            }
        }

        let sub_tracks: [MAX_INLINE_REPEAT_TRACKS]NumericGridSubTrack = EMPTY_SUB_TRACKS;
        let sub_len: usize = 0;
        let pos: usize = 0;
        while (pos < body_part.len && sub_len < MAX_INLINE_REPEAT_TRACKS) {
            while (pos < body_part.len && sg_isWhitespace(body_part[pos])) : (pos += 1) {}
            if (pos >= body_part.len) {
                break;
            }
            if (body_part[pos] == '[') {
                // Skip inline line name brackets inside repeat body.
                while (pos < body_part.len && body_part[pos] != ']') : (pos += 1) {}
                if (pos < body_part.len) {
                    pos += 1;
                }
                continue;
            }
            const start = pos;
            let depth: usize = 0;
            while (pos < body_part.len) : (pos += 1) {
                const ch = body_part[pos];
                if (ch == '(') {
                    depth += 1;
                } else if (ch == ')' && depth > 0) {
                    depth -= 1;
                } else if (depth == 0 && (sg_isWhitespace(ch) || ch == '[')) {
                    break;
                }
            }
            const seg = body_part[start..pos];
            if (item := parseGridTrackItem(seg)) {
                sub_tracks[sub_len] = NumericGridSubTrack{
                    kind: item.kind,
                    value: item.value,
                    min_kind: item.min_kind,
                    min_value: item.min_value,
                    max_kind: item.max_kind,
                    max_value: item.max_value,
                };
                sub_len += 1;
            }
        }
        if (sub_len == 0) {
            return null;
        }
        const first = sub_tracks[0];
        let out = NumericGridTrack{
            kind: rep_kind,
            value: first.value,
            min_kind: if (first.kind == .MinMax) first.min_kind else first.kind,
            min_value: if (first.kind == .MinMax) first.min_value else first.value,
            max_kind: if (first.kind == .MinMax) first.max_kind else first.kind,
            max_value: if (first.kind == .MinMax) first.max_value else first.value,
            repeat_count: rep_count,
            repeat_len: sub_len as u8,
            repeat_tracks: sub_tracks,
        };
        return out;
    }
    return parseGridTrackBreadth(token);
}

/// Parses a full CSS `grid-template-columns` / `grid-template-rows` raw declaration
/// into `NumericGridTrack` entries and associated 1-based named grid lines.
pub fn parseGridTrackList(allocator: std.mem.Allocator, raw: []const u8): ParsedGridTrackList! {
    let result = ParsedGridTrackList.init(allocator);
    const trimmed = sg_trimAscii(raw);
    if (trimmed.len == 0 || sg_asciiEqlIgnoreCase(trimmed, "none")) {
        return result;
    }

    let pos: usize = 0;
    let current_line: u16 = 1;
    while (pos < trimmed.len) {
        while (pos < trimmed.len && sg_isWhitespace(trimmed[pos])) : (pos += 1) {}
        if (pos >= trimmed.len) {
            break;
        }
        if (trimmed[pos] == '[') {
            pos += 1;
            const bracket_start = pos;
            while (pos < trimmed.len && trimmed[pos] != ']') : (pos += 1) {}
            const names_slice = trimmed[bracket_start..pos];
            if (pos < trimmed.len && trimmed[pos] == ']') {
                pos += 1;
            }
            // Split whitespace-separated line names inside `[name1 name2]`.
            let npos: usize = 0;
            while (npos < names_slice.len) {
                while (npos < names_slice.len && sg_isWhitespace(names_slice[npos])) : (npos += 1) {}
                if (npos >= names_slice.len) {
                    break;
                }
                const nstart = npos;
                while (npos < names_slice.len && !sg_isWhitespace(names_slice[npos])) : (npos += 1) {}
                const lname = names_slice[nstart..npos];
                if (lname.len > 0) {
                    result.line_names.push(NumericGridLineName{
                        name: lname,
                        line: current_line,
                    })?;
                }
            }
            continue;
        }

        const start = pos;
        let depth: usize = 0;
        while (pos < trimmed.len) : (pos += 1) {
            const ch = trimmed[pos];
            if (ch == '(') {
                depth += 1;
            } else if (ch == ')' && depth > 0) {
                depth -= 1;
            } else if (depth == 0 && (sg_isWhitespace(ch) || ch == '[')) {
                break;
            }
        }
        const seg = trimmed[start..pos];
        if (track := parseGridTrackItem(seg)) {
            result.tracks.push(track)?;
            current_line += 1;
        }
    }
    return result;
}

/// Parses CSS `grid-template-areas` strings such as `"header header" "nav main" "footer ."`.
/// Validates uniform column counts and rectangularity of each named area per CSS Grid 1.
pub fn parseGridTemplateAreas(allocator: std.mem.Allocator, raw: []const u8): ParsedGridAreas! {
    let result = ParsedGridAreas.init(allocator);
    const trimmed = sg_trimAscii(raw);
    if (trimmed.len == 0 || sg_asciiEqlIgnoreCase(trimmed, "none")) {
        return result;
    }

    let pos: usize = 0;
    let row_idx: u16 = 0;
    let expected_cols: u16 = 0;

    while (pos < trimmed.len) {
        while (pos < trimmed.len && sg_isWhitespace(trimmed[pos])) : (pos += 1) {}
        if (pos >= trimmed.len) {
            break;
        }
        const quote = trimmed[pos];
        if (quote != '"' && quote != '\'') {
            result.valid = false;
            break;
        }
        pos += 1;
        const row_start = pos;
        while (pos < trimmed.len && trimmed[pos] != quote) : (pos += 1) {}
        if (pos >= trimmed.len) {
            result.valid = false;
            break;
        }
        const row_str = trimmed[row_start..pos];
        pos += 1;

        let col_idx: u16 = 0;
        let rpos: usize = 0;
        while (rpos < row_str.len) {
            while (rpos < row_str.len && sg_isWhitespace(row_str[rpos])) : (rpos += 1) {}
            if (rpos >= row_str.len) {
                break;
            }
            const tstart = rpos;
            while (rpos < row_str.len && !sg_isWhitespace(row_str[rpos])) : (rpos += 1) {}
            const cell_name = row_str[tstart..rpos];
            col_idx += 1;

            // Null cell token: one or more '.' characters.
            let is_dot = true;
            let di: usize = 0;
            while (di < cell_name.len) : (di += 1) {
                if (cell_name[di] != '.') {
                    is_dot = false;
                    break;
                }
            }
            if (is_dot) {
                continue;
            }

            const cur_row: u16 = row_idx + 1;
            const cur_col: u16 = col_idx;
            let found_idx: usize? = null;
            let ai: usize = 0;
            while (ai < result.areas.items.len) : (ai += 1) {
                if (sg_bytesEq(result.areas.items[ai].name, cell_name)) {
                    found_idx = ai;
                    break;
                }
            }
            if (idx := found_idx) {
                let area_ptr = *result.areas.items[idx];
                if (cur_row < area_ptr.row_start) {
                    area_ptr.row_start = cur_row;
                }
                if (cur_row + 1 > area_ptr.row_end) {
                    area_ptr.row_end = cur_row + 1;
                }
                if (cur_col < area_ptr.column_start) {
                    area_ptr.column_start = cur_col;
                }
                if (cur_col + 1 > area_ptr.column_end) {
                    area_ptr.column_end = cur_col + 1;
                }
            } else {
                result.areas.push(NumericGridArea{
                    name: cell_name,
                    row_start: cur_row,
                    row_end: cur_row + 1,
                    column_start: cur_col,
                    column_end: cur_col + 1,
                })?;
            }
        }

        if (col_idx == 0) {
            result.valid = false;
            break;
        }
        if (row_idx == 0) {
            expected_cols = col_idx;
        } else if (col_idx != expected_cols) {
            result.valid = false;
            break;
        }
        row_idx += 1;
    }

    result.row_count = row_idx;
    result.column_count = expected_cols;
    return result;
}

/// Parses a single grid line placement token (`auto`, `2`, `-1`, `span 2`, `header-start`, `span 2 col`).
pub fn parseGridPlacementToken(raw: []const u8): NumericGridPlacement {
    const token = sg_trimAscii(raw);
    if (token.len == 0 || sg_asciiEqlIgnoreCase(token, "auto")) {
        return NumericGridPlacement.auto();
    }
    if (line_num := sg_parseI16Strict(token)) {
        if (line_num != 0) {
            return NumericGridPlacement.line(line_num);
        }
        return NumericGridPlacement.auto();
    }
    // Split up to 3 whitespace-separated parts for `span N`, `span N ident`, `ident N`.
    let parts: [3][]const u8 = ["", "", ""];
    let pcount: usize = 0;
    let pos: usize = 0;
    while (pos < token.len && pcount < 3) {
        while (pos < token.len && sg_isWhitespace(token[pos])) : (pos += 1) {}
        if (pos >= token.len) {
            break;
        }
        const start = pos;
        while (pos < token.len && !sg_isWhitespace(token[pos])) : (pos += 1) {}
        parts[pcount] = token[start..pos];
        pcount += 1;
    }
    if (pcount == 1) {
        return NumericGridPlacement.namedLine(parts[0], 1);
    }
    if (sg_asciiEqlIgnoreCase(parts[0], "span")) {
        if (pcount == 2) {
            if (n := sg_parseU16Strict(parts[1])) {
                return NumericGridPlacement.span(n);
            }
            return NumericGridPlacement.namedSpan(parts[1], 1);
        }
        if (n := sg_parseU16Strict(parts[1])) {
            return NumericGridPlacement.namedSpan(parts[2], n);
        }
        if (n := sg_parseU16Strict(parts[2])) {
            return NumericGridPlacement.namedSpan(parts[1], n);
        }
        return NumericGridPlacement.auto();
    }
    if (pcount == 2) {
        if (n := sg_parseI16Strict(parts[0])) {
            return NumericGridPlacement.namedLine(parts[1], n);
        }
        if (n := sg_parseI16Strict(parts[1])) {
            return NumericGridPlacement.namedLine(parts[0], n);
        }
    }
    return NumericGridPlacement.auto();
}

/// Parses a shorthand `grid-column` or `grid-row` declaration such as `1 / 3` or `2 / span 2`.
pub fn parseGridLineShorthand(raw: []const u8): NumericGridLine {
    const trimmed = sg_trimAscii(raw);
    if (trimmed.len == 0) {
        return NumericGridLine.auto();
    }
    let slash_idx: usize? = null;
    let idx: usize = 0;
    while (idx < trimmed.len) : (idx += 1) {
        if (trimmed[idx] == '/') {
            slash_idx = idx;
            break;
        }
    }
    if (si := slash_idx) {
        const left = sg_trimAscii(trimmed[0..si]);
        const right = sg_trimAscii(trimmed[si + 1..trimmed.len]);
        return NumericGridLine{
            start: parseGridPlacementToken(left),
            end: parseGridPlacementToken(right),
        };
    }
    const start_p = parseGridPlacementToken(trimmed);
    // Per CSS Grid 1: if start is a custom-ident without integer, end copies the ident.
    if (start_p.kind == .NamedLine && start_p.value == 1) {
        return NumericGridLine{
            start: start_p,
            end: start_p,
        };
    }
    return NumericGridLine{
        start: start_p,
        end: NumericGridPlacement.auto(),
    };
}

// ============================================================================
// GridTrackIter & TemplateTrackView (1:1 port of style/numeric/grid.rs)
// ============================================================================

/// Source tag mirroring Moli's `GridIter<C, E>` / `TemplateTracks<'a>` enum so
/// Taffy grid layout sees one uniform iterator over either computed Stylo tracks
/// or explicit layout-engine tracks.
pub enum GridTrackSourceKind: u8 {
    Computed = 0,
    Explicit = 1,
}

/// Unified read-only iterator over either computed or explicit `NumericGridTrack` slices.
pub struct GridTrackIter {
    source_kind: GridTrackSourceKind = .Computed,
    tracks: []const NumericGridTrack = [],
    cursor: usize = 0,

    static fn fromComputed(tracks: []const NumericGridTrack): GridTrackIter {
        return GridTrackIter{
            source_kind: .Computed,
            tracks: tracks,
            cursor: 0,
        };
    }

    static fn fromExplicit(tracks: []const NumericGridTrack): GridTrackIter {
        return GridTrackIter{
            source_kind: .Explicit,
            tracks: tracks,
            cursor: 0,
        };
    }

    fn next(*_): NumericGridTrack? {
        if (_.cursor >= _.tracks.len) {
            return null;
        }
        const item = _.tracks[_.cursor];
        _.cursor += 1;
        return item;
    }

    fn remaining(): usize {
        if (_.cursor >= _.tracks.len) {
            return 0;
        }
        return _.tracks.len - _.cursor;
    }

    fn reset(*_) {
        _.cursor = 0;
    }
}

// ============================================================================
// NumericGridStyle (Complete Grid Container & Item Snapshot + Fingerprint)
// ============================================================================

/// Owned numeric snapshot of all CSS Grid container and item properties,
/// supporting Stylo extraction, bidirectional Taffy conversion, structural track
/// comparison, and deterministic 64-bit FNV-1a fingerprinting.
pub struct NumericGridStyle {
    template_columns: ManagedVec<NumericGridTrack> = ManagedVec<NumericGridTrack>.init(std.heap.page_allocator),
    template_rows: ManagedVec<NumericGridTrack> = ManagedVec<NumericGridTrack>.init(std.heap.page_allocator),
    template_areas: ManagedVec<NumericGridArea> = ManagedVec<NumericGridArea>.init(std.heap.page_allocator),
    template_area_row_count: u16 = 0,
    template_area_column_count: u16 = 0,
    column_line_names: ManagedVec<NumericGridLineName> = ManagedVec<NumericGridLineName>.init(std.heap.page_allocator),
    row_line_names: ManagedVec<NumericGridLineName> = ManagedVec<NumericGridLineName>.init(std.heap.page_allocator),
    auto_columns: ManagedVec<NumericGridTrack> = ManagedVec<NumericGridTrack>.init(std.heap.page_allocator),
    auto_rows: ManagedVec<NumericGridTrack> = ManagedVec<NumericGridTrack>.init(std.heap.page_allocator),
    auto_flow: NumericGridAutoFlow = .Row,
    grid_column: NumericGridLine = NumericGridLine.auto(),
    grid_row: NumericGridLine = NumericGridLine.auto(),
    grid_area_name: []const u8 = "",
    raw_template_columns: []const u8 = "",
    raw_template_rows: []const u8 = "",

    static fn initEmpty(): NumericGridStyle {
        return NumericGridStyle{};
    }

    fn deinit(*_, allocator: std.mem.Allocator) {
        * = allocator;
        _.template_columns.deinit();
        _.template_rows.deinit();
        _.template_areas.deinit();
        _.column_line_names.deinit();
        _.row_line_names.deinit();
        _.auto_columns.deinit();
        _.auto_rows.deinit();
    }

    fn clone(allocator: std.mem.Allocator): NumericGridStyle! {
        let out = NumericGridStyle{
            template_columns: ManagedVec<NumericGridTrack>.init(allocator),
            template_rows: ManagedVec<NumericGridTrack>.init(allocator),
            template_areas: ManagedVec<NumericGridArea>.init(allocator),
            column_line_names: ManagedVec<NumericGridLineName>.init(allocator),
            row_line_names: ManagedVec<NumericGridLineName>.init(allocator),
            auto_columns: ManagedVec<NumericGridTrack>.init(allocator),
            auto_rows: ManagedVec<NumericGridTrack>.init(allocator),
            template_area_row_count: _.template_area_row_count,
            template_area_column_count: _.template_area_column_count,
            auto_flow: _.auto_flow,
            grid_column: _.grid_column,
            grid_row: _.grid_row,
            grid_area_name: _.grid_area_name,
            raw_template_columns: _.raw_template_columns,
            raw_template_rows: _.raw_template_rows,
        };
        if (_.template_columns.items.len > 0) {
            out.template_columns.appendSlice(_.template_columns.items)?;
        }
        if (_.template_rows.items.len > 0) {
            out.template_rows.appendSlice(_.template_rows.items)?;
        }
        if (_.template_areas.items.len > 0) {
            out.template_areas.appendSlice(_.template_areas.items)?;
        }
        if (_.column_line_names.items.len > 0) {
            out.column_line_names.appendSlice(_.column_line_names.items)?;
        }
        if (_.row_line_names.items.len > 0) {
            out.row_line_names.appendSlice(_.row_line_names.items)?;
        }
        if (_.auto_columns.items.len > 0) {
            out.auto_columns.appendSlice(_.auto_columns.items)?;
        }
        if (_.auto_rows.items.len > 0) {
            out.auto_rows.appendSlice(_.auto_rows.items)?;
        }
        return out;
    }

    /// Extracts grid track definitions, line names, and auto-flow from `stylo.ComputedValues`.
    static fn fromStylo(allocator: std.mem.Allocator, cv: *const stylo.ComputedValues): NumericGridStyle! {
        let out = NumericGridStyle{
            template_columns: ManagedVec<NumericGridTrack>.init(allocator),
            template_rows: ManagedVec<NumericGridTrack>.init(allocator),
            template_areas: ManagedVec<NumericGridArea>.init(allocator),
            column_line_names: ManagedVec<NumericGridLineName>.init(allocator),
            row_line_names: ManagedVec<NumericGridLineName>.init(allocator),
            auto_columns: ManagedVec<NumericGridTrack>.init(allocator),
            auto_rows: ManagedVec<NumericGridTrack>.init(allocator),
            auto_flow: NumericGridAutoFlow.fromStylo(cv),
            raw_template_columns: cv.grid_extra.grid_template_columns_raw,
            raw_template_rows: cv.grid_extra.grid_template_rows_raw,
        };
        if (cv.grid_extra.grid_template_columns_raw.len > 0) {
            let parsed_cols = parseGridTrackList(allocator, cv.grid_extra.grid_template_columns_raw)?;
            out.template_columns.appendSlice(parsed_cols.tracks.asSlice())?;
            out.column_line_names.appendSlice(parsed_cols.line_names.asSlice())?;
        }
        if (cv.grid_extra.grid_template_rows_raw.len > 0) {
            let parsed_rows = parseGridTrackList(allocator, cv.grid_extra.grid_template_rows_raw)?;
            out.template_rows.appendSlice(parsed_rows.tracks.asSlice())?;
            out.row_line_names.appendSlice(parsed_rows.line_names.asSlice())?;
        }
        return out;
    }

    /// Extracts all grid container and item properties from a `taffy.Style`.
    static fn fromTaffyStyle(allocator: std.mem.Allocator, ts: *const taffy.Style): NumericGridStyle! {
        let out = NumericGridStyle{
            template_columns: ManagedVec<NumericGridTrack>.init(allocator),
            template_rows: ManagedVec<NumericGridTrack>.init(allocator),
            template_areas: ManagedVec<NumericGridArea>.init(allocator),
            column_line_names: ManagedVec<NumericGridLineName>.init(allocator),
            row_line_names: ManagedVec<NumericGridLineName>.init(allocator),
            auto_columns: ManagedVec<NumericGridTrack>.init(allocator),
            auto_rows: ManagedVec<NumericGridTrack>.init(allocator),
            auto_flow: NumericGridAutoFlow.fromTaffy(ts.grid_auto_flow),
            grid_column: NumericGridLine.fromTaffy(ts.grid_column),
            grid_row: NumericGridLine.fromTaffy(ts.grid_row),
            grid_area_name: ts.grid_area,
        };
        let ci: usize = 0;
        while (ci < ts.grid_template_columns.len) : (ci += 1) {
            out.template_columns.push(NumericGridTrack.fromTaffy(ts.grid_template_columns[ci]))?;
        }
        let ri: usize = 0;
        while (ri < ts.grid_template_rows.len) : (ri += 1) {
            out.template_rows.push(NumericGridTrack.fromTaffy(ts.grid_template_rows[ri]))?;
        }
        let cn: usize = 0;
        while (cn < ts.grid_template_column_names.len) : (cn += 1) {
            out.column_line_names.push(NumericGridLineName.fromTaffy(ts.grid_template_column_names[cn]))?;
        }
        let rn: usize = 0;
        while (rn < ts.grid_template_row_names.len) : (rn += 1) {
            out.row_line_names.push(NumericGridLineName.fromTaffy(ts.grid_template_row_names[rn]))?;
        }
        if (ts.grid_auto_columns.kind != .Auto) {
            out.auto_columns.push(NumericGridTrack.fromTaffy(ts.grid_auto_columns))?;
        }
        if (ts.grid_auto_rows.kind != .Auto) {
            out.auto_rows.push(NumericGridTrack.fromTaffy(ts.grid_auto_rows))?;
        }
        return out;
    }

    /// Applies this `NumericGridStyle` onto a `taffy.Style`, allocating track and line-name slices.
    fn applyToTaffyStyle(allocator: std.mem.Allocator, target: *taffy.Style)! {
        target.grid_auto_flow = _.auto_flow.toTaffy();
        target.grid_column = _.grid_column.toTaffy();
        target.grid_row = _.grid_row.toTaffy();
        target.grid_area = _.grid_area_name;

        if (_.template_columns.items.len > 0) {
            // Taffy ABI slice transferred into taffy.Style.
            let cols = unsafe { allocator.alloc(taffy.TrackSizingFunction, _.template_columns.items.len) }?;
            let idx: usize = 0;
            while (idx < _.template_columns.items.len) : (idx += 1) {
                cols[idx] = _.template_columns.items[idx].toTaffyWithAllocator(allocator)?;
            }
            target.grid_template_columns = cols;
        }
        if (_.template_rows.items.len > 0) {
            // Taffy ABI slice transferred into taffy.Style.
            let rows = unsafe { allocator.alloc(taffy.TrackSizingFunction, _.template_rows.items.len) }?;
            let idx: usize = 0;
            while (idx < _.template_rows.items.len) : (idx += 1) {
                rows[idx] = _.template_rows.items[idx].toTaffyWithAllocator(allocator)?;
            }
            target.grid_template_rows = rows;
        }
        if (_.column_line_names.items.len > 0) {
            // Taffy ABI slice transferred into taffy.Style.
            let cnames = unsafe { allocator.alloc(taffy.NamedGridLine, _.column_line_names.items.len) }?;
            let idx: usize = 0;
            while (idx < _.column_line_names.items.len) : (idx += 1) {
                cnames[idx] = _.column_line_names.items[idx].toTaffy();
            }
            target.grid_template_column_names = cnames;
        }
        if (_.row_line_names.items.len > 0) {
            // Taffy ABI slice transferred into taffy.Style.
            let rnames = unsafe { allocator.alloc(taffy.NamedGridLine, _.row_line_names.items.len) }?;
            let idx: usize = 0;
            while (idx < _.row_line_names.items.len) : (idx += 1) {
                rnames[idx] = _.row_line_names.items[idx].toTaffy();
            }
            target.grid_template_row_names = rnames;
        }
        if (_.auto_columns.items.len > 0) {
            target.grid_auto_columns = _.auto_columns.items[0].toTaffy();
        } else {
            target.grid_auto_columns = taffy.TrackSizingFunction.auto();
        }
        if (_.auto_rows.items.len > 0) {
            target.grid_auto_rows = _.auto_rows.items[0].toTaffy();
        } else {
            target.grid_auto_rows = taffy.TrackSizingFunction.auto();
        }
    }

    fn setTemplateAreasFromRaw(*_, allocator: std.mem.Allocator, raw: []const u8)! {
        _.template_areas.clearRetainingCapacity();
        let parsed = parseGridTemplateAreas(allocator, raw)?;
        if (parsed.valid) {
            _.template_areas.appendSlice(parsed.areas.asSlice())?;
            _.template_area_row_count = parsed.row_count;
            _.template_area_column_count = parsed.column_count;
        } else {
            parsed.deinit(allocator);
            _.template_area_row_count = 0;
            _.template_area_column_count = 0;
        }
    }

    fn resolveAreaPlacement(area_name: []const u8): NumericGridArea? {
        if (area_name.len == 0) {
            return null;
        }
        let idx: usize = 0;
        while (idx < _.template_areas.items.len) : (idx += 1) {
            if (sg_bytesEq(_.template_areas.items[idx].name, area_name)) {
                return _.template_areas.items[idx];
            }
        }
        return null;
    }

    fn hasExplicitTracks(): bool {
        return _.template_columns.items.len > 0 || _.template_rows.items.len > 0;
    }

    fn hasAutoTracks(): bool {
        return _.auto_columns.items.len > 0 || _.auto_rows.items.len > 0;
    }

    fn hasNamedAreas(): bool {
        return _.template_areas.items.len > 0;
    }

    fn templateColumnsIter(source_kind: GridTrackSourceKind): GridTrackIter {
        return GridTrackIter{
            source_kind: source_kind,
            tracks: _.template_columns.items,
            cursor: 0,
        };
    }

    fn templateRowsIter(source_kind: GridTrackSourceKind): GridTrackIter {
        return GridTrackIter{
            source_kind: source_kind,
            tracks: _.template_rows.items,
            cursor: 0,
        };
    }

    fn autoColumnsIter(source_kind: GridTrackSourceKind): GridTrackIter {
        return GridTrackIter{
            source_kind: source_kind,
            tracks: _.auto_columns.items,
            cursor: 0,
        };
    }

    fn autoRowsIter(source_kind: GridTrackSourceKind): GridTrackIter {
        return GridTrackIter{
            source_kind: source_kind,
            tracks: _.auto_rows.items,
            cursor: 0,
        };
    }

    /// 1:1 port of `same_grid_tracks` from `moli-layout/src/style/numeric.rs`.
    /// Checks structural equality of template columns/rows, template areas, and auto tracks.
    fn sameGridTracks(other: *const NumericGridStyle): bool {
        if (_.template_columns.items.len != other.template_columns.items.len) {
            return false;
        }
        if (_.template_rows.items.len != other.template_rows.items.len) {
            return false;
        }
        if (_.template_areas.items.len != other.template_areas.items.len) {
            return false;
        }
        if (_.auto_columns.items.len != other.auto_columns.items.len) {
            return false;
        }
        if (_.auto_rows.items.len != other.auto_rows.items.len) {
            return false;
        }
        if (!sg_bytesEq(_.raw_template_columns, other.raw_template_columns)) {
            return false;
        }
        if (!sg_bytesEq(_.raw_template_rows, other.raw_template_rows)) {
            return false;
        }
        let i: usize = 0;
        while (i < _.template_columns.items.len) : (i += 1) {
            if (!_.template_columns.items[i].eql(other.template_columns.items[i])) {
                return false;
            }
        }
        i = 0;
        while (i < _.template_rows.items.len) : (i += 1) {
            if (!_.template_rows.items[i].eql(other.template_rows.items[i])) {
                return false;
            }
        }
        i = 0;
        while (i < _.template_areas.items.len) : (i += 1) {
            if (!_.template_areas.items[i].eql(other.template_areas.items[i])) {
                return false;
            }
        }
        i = 0;
        while (i < _.auto_columns.items.len) : (i += 1) {
            if (!_.auto_columns.items[i].eql(other.auto_columns.items[i])) {
                return false;
            }
        }
        i = 0;
        while (i < _.auto_rows.items.len) : (i += 1) {
            if (!_.auto_rows.items[i].eql(other.auto_rows.items[i])) {
                return false;
            }
        }
        return true;
    }

    fn equalsGrid(other: *const NumericGridStyle): bool {
        if (!_.sameGridTracks(other)) {
            return false;
        }
        if (_.auto_flow != other.auto_flow) {
            return false;
        }
        if (!_.grid_column.eql(other.grid_column) || !_.grid_row.eql(other.grid_row)) {
            return false;
        }
        if (!sg_bytesEq(_.grid_area_name, other.grid_area_name)) {
            return false;
        }
        if (_.column_line_names.items.len != other.column_line_names.items.len) {
            return false;
        }
        if (_.row_line_names.items.len != other.row_line_names.items.len) {
            return false;
        }
        let i: usize = 0;
        while (i < _.column_line_names.items.len) : (i += 1) {
            if (!_.column_line_names.items[i].eql(other.column_line_names.items[i])) {
                return false;
            }
        }
        i = 0;
        while (i < _.row_line_names.items.len) : (i += 1) {
            if (!_.row_line_names.items[i].eql(other.row_line_names.items[i])) {
                return false;
            }
        }
        return true;
    }

    fn hashInto(h: *Fnv1aHasher) {
        h.writeU8(@intFromEnum(_.auto_flow));
        _.grid_column.hashInto(h);
        _.grid_row.hashInto(h);
        h.writeBytes(_.grid_area_name);
        h.writeBytes(_.raw_template_columns);
        h.writeBytes(_.raw_template_rows);
        h.writeU16(_.template_area_row_count);
        h.writeU16(_.template_area_column_count);

        h.writeU64(_.template_columns.items.len as u64);
        let i: usize = 0;
        while (i < _.template_columns.items.len) : (i += 1) {
            _.template_columns.items[i].hashInto(h);
        }
        h.writeU64(_.template_rows.items.len as u64);
        i = 0;
        while (i < _.template_rows.items.len) : (i += 1) {
            _.template_rows.items[i].hashInto(h);
        }
        h.writeU64(_.template_areas.items.len as u64);
        i = 0;
        while (i < _.template_areas.items.len) : (i += 1) {
            _.template_areas.items[i].hashInto(h);
        }
        h.writeU64(_.column_line_names.items.len as u64);
        i = 0;
        while (i < _.column_line_names.items.len) : (i += 1) {
            _.column_line_names.items[i].hashInto(h);
        }
        h.writeU64(_.row_line_names.items.len as u64);
        i = 0;
        while (i < _.row_line_names.items.len) : (i += 1) {
            _.row_line_names.items[i].hashInto(h);
        }
        h.writeU64(_.auto_columns.items.len as u64);
        i = 0;
        while (i < _.auto_columns.items.len) : (i += 1) {
            _.auto_columns.items[i].hashInto(h);
        }
        h.writeU64(_.auto_rows.items.len as u64);
        i = 0;
        while (i < _.auto_rows.items.len) : (i += 1) {
            _.auto_rows.items[i].hashInto(h);
        }
    }

    fn fingerprint(): u64 {
        let h = Fnv1aHasher.init();
        _.hashInto(*h);
        return h.finish();
    }
}

/// 1:1 port of `same_grid_tracks(old, new)` from `moli-layout/src/style/numeric.rs` L32-41.
pub fn sameGridTracks(old_cv: *const stylo.ComputedValues, new_cv: *const stylo.ComputedValues): bool {
    if (old_cv == new_cv) {
        return true;
    }
    return sg_bytesEq(old_cv.grid_extra.grid_template_columns_raw, new_cv.grid_extra.grid_template_columns_raw)
        && sg_bytesEq(old_cv.grid_extra.grid_template_rows_raw, new_cv.grid_extra.grid_template_rows_raw)
        && old_cv.grid_extra.grid_auto_flow == new_cv.grid_extra.grid_auto_flow
        && old_cv.flex_grid.grid_auto_flow_column == new_cv.flex_grid.grid_auto_flow_column;
}

// ============================================================================
// BoxAdjustments, BoxOverrides & ComparisonLengths (moli style/numeric.rs)
// ============================================================================

pub const BOX_ADJ_CLEAR_INSETS: u8 = 1 << 0;
pub const BOX_ADJ_NO_SCROLLBAR_WIDTH: u8 = 1 << 1;
pub const BOX_ADJ_TABLE: u8 = 1 << 2;
pub const BOX_ADJ_REPLACED: u8 = 1 << 3;
pub const BOX_ADJ_COMPRESSIBLE_REPLACED: u8 = 1 << 4;
pub const BOX_ADJ_ASPECT_RATIO: u8 = 1 << 5;
pub const BOX_ADJ_ZERO_TOP_MARGIN: u8 = 1 << 6;
pub const BOX_ADJ_ZERO_BOTTOM_MARGIN: u8 = 1 << 7;

/// Bit-packed per-box layout adjustments matching `BoxAdjustments` in `moli-layout/src/style/numeric.rs`.
pub struct BoxAdjustments {
    display: taffy.Display = .Block,
    overflow_x: taffy.Overflow = .Visible,
    overflow_y: taffy.Overflow = .Visible,
    position: taffy.Position = .Relative,
    flags: u8 = 0,

    static fn initial(display: taffy.Display, is_table: bool): BoxAdjustments {
        let adj = BoxAdjustments{
            display: display,
            overflow_x: .Visible,
            overflow_y: .Visible,
            position: .Static,
            flags: BOX_ADJ_CLEAR_INSETS,
        };
        adj.setTable(is_table);
        return adj;
    }

    static fn fromComputed(cv: *const stylo.ComputedValues): BoxAdjustments {
        const ld = sb.classifyDisplay(cv);
        const pos = sg_mapStyloPosition(cv.position.position);
        let adj = BoxAdjustments{
            display: sb.toTaffyDisplay(ld),
            overflow_x: sg_mapStyloOverflow(cv.box.overflow_x),
            overflow_y: sg_mapStyloOverflow(cv.box.overflow_y),
            position: pos,
            flags: 0,
        };
        // The leaf algorithm may transfer the ratio before replaced measurement.
        let has_ratio = false;
        if (ar := cv.containment.aspect_ratio) {
            if (sg_isFiniteF32(ar) && ar > 0.0) {
                has_ratio = true;
            }
        }
        adj.set(BOX_ADJ_ASPECT_RATIO, has_ratio);
        adj.setTable(ld.isTable());
        // Sticky thresholds are applied after normal-flow layout.
        if (pos == .Static || pos == .Sticky) {
            adj.clearInsets();
        }
        return adj;
    }

    static fn fromExplicit(ts: *const taffy.Style): BoxAdjustments {
        let adj = BoxAdjustments{
            display: ts.display,
            overflow_x: ts.overflow.x,
            overflow_y: ts.overflow.y,
            position: ts.position,
            flags: 0,
        };
        let has_ratio = false;
        if (ar := ts.aspect_ratio) {
            if (sg_isFiniteF32(ar) && ar > 0.0) {
                has_ratio = true;
            }
        }
        adj.set(BOX_ADJ_ASPECT_RATIO, has_ratio);
        return adj;
    }

    fn has(flag: u8): bool {
        return (_.flags & flag) != 0;
    }

    fn set(*_, flag: u8, value: bool) {
        if (value) {
            _.flags = _.flags | flag;
        } else {
            _.flags = _.flags & (~flag);
        }
    }

    fn clearInsets(*_) {
        _.flags = _.flags | BOX_ADJ_CLEAR_INSETS;
    }

    fn setTable(*_, is_table: bool) {
        _.set(BOX_ADJ_TABLE, is_table);
    }

    fn markReplaced(*_, is_form_control: bool) {
        _.set(BOX_ADJ_REPLACED, !is_form_control);
        _.set(BOX_ADJ_COMPRESSIBLE_REPLACED, is_form_control);
    }

    fn eql(other: BoxAdjustments): bool {
        return _.display == other.display
            && _.overflow_x == other.overflow_x
            && _.overflow_y == other.overflow_y
            && _.position == other.position
            && _.flags == other.flags;
    }

    fn hashInto(h: *Fnv1aHasher) {
        h.writeU8(@intFromEnum(_.display));
        h.writeU8(@intFromEnum(_.overflow_x));
        h.writeU8(@intFromEnum(_.overflow_y));
        h.writeU8(@intFromEnum(_.position));
        h.writeU8(_.flags);
    }
}

/// Optional box-local overrides layered on top of a `NumericStyle` snapshot
/// (1:1 port of `BoxOverrides` in `moli-layout/src/style/numeric.rs`).
pub struct BoxOverrides {
    size: NumericSize? = null,
    min_size: NumericSize? = null,
    max_size: NumericSize? = null,
    padding: NumericRect? = null,
    border: NumericRect? = null,
    has_table_cell_tracks: bool = false,
    table_row_start: i16 = 1,
    table_row_span: u16 = 1,
    table_col_start: i16 = 1,
    table_col_span: u16 = 1,
    flex_direction: taffy.FlexDirection? = null,
    has_float_clear: bool = false,
    float_override: taffy.Float = .None,
    clear_override: taffy.Clear = .None,
    align_content: taffy.AlignContent? = null,

    fn isEmpty(): bool {
        return _.size == null
            && _.min_size == null
            && _.max_size == null
            && _.padding == null
            && _.border == null
            && !_.has_table_cell_tracks
            && _.flex_direction == null
            && !_.has_float_clear
            && _.align_content == null;
    }

    fn eql(other: BoxOverrides): bool {
        if (s1 := _.size) {
            if (s2 := other.size) {
                if (!s1.eql(s2)) {
                    return false;
                }
            } else {
                return false;
            }
        } else if (other.size != null) {
            return false;
        }
        if (m1 := _.min_size) {
            if (m2 := other.min_size) {
                if (!m1.eql(m2)) {
                    return false;
                }
            } else {
                return false;
            }
        } else if (other.min_size != null) {
            return false;
        }
        if (x1 := _.max_size) {
            if (x2 := other.max_size) {
                if (!x1.eql(x2)) {
                    return false;
                }
            } else {
                return false;
            }
        } else if (other.max_size != null) {
            return false;
        }
        if (p1 := _.padding) {
            if (p2 := other.padding) {
                if (!p1.eql(p2)) {
                    return false;
                }
            } else {
                return false;
            }
        } else if (other.padding != null) {
            return false;
        }
        if (b1 := _.border) {
            if (b2 := other.border) {
                if (!b1.eql(b2)) {
                    return false;
                }
            } else {
                return false;
            }
        } else if (other.border != null) {
            return false;
        }
        if (_.has_table_cell_tracks != other.has_table_cell_tracks) {
            return false;
        }
        if (_.has_table_cell_tracks) {
            if (_.table_row_start != other.table_row_start
                || _.table_row_span != other.table_row_span
                || _.table_col_start != other.table_col_start
                || _.table_col_span != other.table_col_span)
            {
                return false;
            }
        }
        if (_.flex_direction != other.flex_direction) {
            return false;
        }
        if (_.has_float_clear != other.has_float_clear) {
            return false;
        }
        if (_.has_float_clear) {
            if (_.float_override != other.float_override || _.clear_override != other.clear_override) {
                return false;
            }
        }
        if (_.align_content != other.align_content) {
            return false;
        }
        return true;
    }

    fn hashInto(h: *Fnv1aHasher) {
        if (s := _.size) {
            h.writeU8(1);
            s.hashInto(h);
        } else {
            h.writeU8(0);
        }
        if (m := _.min_size) {
            h.writeU8(1);
            m.hashInto(h);
        } else {
            h.writeU8(0);
        }
        if (x := _.max_size) {
            h.writeU8(1);
            x.hashInto(h);
        } else {
            h.writeU8(0);
        }
        if (p := _.padding) {
            h.writeU8(1);
            p.hashInto(h);
        } else {
            h.writeU8(0);
        }
        if (b := _.border) {
            h.writeU8(1);
            b.hashInto(h);
        } else {
            h.writeU8(0);
        }
        h.writeBool(_.has_table_cell_tracks);
        if (_.has_table_cell_tracks) {
            h.writeI16(_.table_row_start);
            h.writeU16(_.table_row_span);
            h.writeI16(_.table_col_start);
            h.writeU16(_.table_col_span);
        }
        if (fd := _.flex_direction) {
            h.writeU8(1);
            h.writeU8(@intFromEnum(fd));
        } else {
            h.writeU8(0);
        }
        h.writeBool(_.has_float_clear);
        if (_.has_float_clear) {
            h.writeU8(@intFromEnum(_.float_override));
            h.writeU8(@intFromEnum(_.clear_override));
        }
        if (ac := _.align_content) {
            h.writeU8(1);
            h.writeU8(@intFromEnum(ac));
        } else {
            h.writeU8(0);
        }
    }
}

/// Pre-extracted comparison lengths used by inline/block measurement caching to
/// detect whether a box's edges or sizing inputs changed across layout passes.
pub struct ComparisonLengths {
    horizontal_margin_px: f32 = 0.0,
    vertical_margin_px: f32 = 0.0,
    horizontal_padding_border_px: f32 = 0.0,
    vertical_padding_border_px: f32 = 0.0,
    has_percentage_edge: bool = false,
    has_intrinsic_size: bool = false,

    static fn forNumericStyle(ns: *const NumericStyle): ComparisonLengths {
        const eff_margin = ns.effectiveMargin();
        const eff_padding = ns.effectivePadding();
        const eff_border = ns.effectiveBorder();
        const eff_size = ns.effectiveSize();

        const has_pct = eff_margin.left.isPercentageDependent()
            || eff_margin.right.isPercentageDependent()
            || eff_margin.top.isPercentageDependent()
            || eff_margin.bottom.isPercentageDependent()
            || eff_padding.left.isPercentageDependent()
            || eff_padding.right.isPercentageDependent()
            || eff_padding.top.isPercentageDependent()
            || eff_padding.bottom.isPercentageDependent();

        const has_intr = eff_size.width.isIntrinsic() || eff_size.height.isIntrinsic();

        return ComparisonLengths{
            horizontal_margin_px: eff_margin.horizontalSum(null),
            vertical_margin_px: eff_margin.verticalSum(null),
            horizontal_padding_border_px: eff_padding.horizontalSum(null) + eff_border.horizontalSum(null),
            vertical_padding_border_px: eff_padding.verticalSum(null) + eff_border.verticalSum(null),
            has_percentage_edge: has_pct,
            has_intrinsic_size: has_intr,
        };
    }

    fn eql(other: ComparisonLengths): bool {
        return sg_f32BitEq(_.horizontal_margin_px, other.horizontal_margin_px)
            && sg_f32BitEq(_.vertical_margin_px, other.vertical_margin_px)
            && sg_f32BitEq(_.horizontal_padding_border_px, other.horizontal_padding_border_px)
            && sg_f32BitEq(_.vertical_padding_border_px, other.vertical_padding_border_px)
            && _.has_percentage_edge == other.has_percentage_edge
            && _.has_intrinsic_size == other.has_intrinsic_size;
    }
}

// ============================================================================
// Private Stylo -> Taffy Mapping Helpers
// ============================================================================

fn sg_mapStyloOverflow(ov: stylo.OverflowKind): taffy.Overflow {
    switch (ov) {
        .Visible => return .Visible,
        .Hidden => return .Hidden,
        .Scroll => return .Scroll,
        .Auto => return .Scroll,
        .Clip => return .Clip,
    }
}

fn sg_mapStyloPosition(pos: stylo.PositionKind): taffy.Position {
    switch (pos) {
        .Static => return .Static,
        .Relative => return .Relative,
        .Absolute => return .Absolute,
        .Fixed => return .Fixed,
        .Sticky => return .Sticky,
    }
}

fn sg_mapStyloBoxSizing(bs: stylo.BoxSizingKind): taffy.BoxSizing {
    switch (bs) {
        .ContentBox => return .ContentBox,
        .BorderBox => return .BorderBox,
    }
}

fn sg_mapStyloDirection(dir: stylo.Direction): taffy.Direction {
    switch (dir) {
        .Ltr => return .Ltr,
        .Rtl => return .Rtl,
    }
}

fn sg_mapStyloFloat(f: stylo.FloatKind): taffy.Float {
    switch (f) {
        .None => return .None,
        .Left => return .Left,
        .Right => return .Right,
    }
}

fn sg_mapStyloClear(c: stylo.ClearKind): taffy.Clear {
    switch (c) {
        .None => return .None,
        .Left => return .Left,
        .Right => return .Right,
        .Both => return .Both,
    }
}

fn sg_mapStyloFlexDirection(fd: stylo.FlexDirectionKind): taffy.FlexDirection {
    switch (fd) {
        .Row => return .Row,
        .RowReverse => return .RowReverse,
        .Column => return .Column,
        .ColumnReverse => return .ColumnReverse,
    }
}

fn sg_mapStyloFlexWrap(fw: stylo.FlexWrapKind): taffy.FlexWrap {
    switch (fw) {
        .NoWrap => return .NoWrap,
        .Wrap => return .Wrap,
        .WrapReverse => return .WrapReverse,
    }
}

fn sg_mapStyloJustifyContent(a: stylo.AlignKind): taffy.JustifyContent? {
    switch (a) {
        .FlexStart => return .FlexStart,
        .FlexEnd => return .FlexEnd,
        .Center => return .Center,
        .SpaceBetween => return .SpaceBetween,
        .SpaceAround => return .SpaceAround,
        .SpaceEvenly => return .SpaceEvenly,
        .Stretch => return .Stretch,
        else => return null,
    }
}

fn sg_mapStyloAlignItems(a: stylo.AlignKind): taffy.AlignItems? {
    switch (a) {
        .FlexStart => return .FlexStart,
        .FlexEnd => return .FlexEnd,
        .Center => return .Center,
        .Stretch => return .Stretch,
        .Baseline => return .Baseline,
        else => return null,
    }
}

fn sg_mapStyloAlignSelf(a: stylo.AlignKind): taffy.AlignSelf {
    switch (a) {
        .Auto => return .Auto,
        .FlexStart => return .FlexStart,
        .FlexEnd => return .FlexEnd,
        .Center => return .Center,
        .Stretch => return .Stretch,
        .Baseline => return .Baseline,
        else => return .Auto,
    }
}

fn sg_mapStyloTableLayout(tl: stylo.TableLayoutKind): taffy.TableLayout {
    switch (tl) {
        .Auto => return .Auto,
        .Fixed => return .Fixed,
    }
}

fn sg_mapStyloBorderCollapse(bc: stylo.BorderCollapseKind): taffy.BorderCollapse {
    switch (bc) {
        .Separate => return .Separate,
        .Collapse => return .Collapse,
    }
}

fn sg_mapStyloTextAlign(ta: stylo.TextAlignKind): taffy.TextAlign {
    switch (ta) {
        .Left => return .LegacyLeft,
        .Right => return .LegacyRight,
        .Center => return .LegacyCenter,
        else => return .Auto,
    }
}

fn sg_effectiveBorderWidth(width_px: f32, style: stylo.BorderStyleKind): f32 {
    if (style == .None || style == .Hidden || width_px <= 0.0) {
        return 0.0;
    }
    return width_px;
}

fn sg_resolveScrollbarWidthPx(cv: *const stylo.ComputedValues): f32 {
    const needs_bar: bool = cv.box.overflow_x == .Scroll || cv.box.overflow_y == .Scroll;
    if (!needs_bar && !cv.containment.scrollbar_gutter_stable) {
        return 0.0;
    }
    switch (cv.containment.scrollbar_width) {
        .None => return 0.0,
        .Thin => return SCROLLBAR_WIDTH_THIN_PX,
        .Auto => return SCROLLBAR_WIDTH_AUTO_PX,
    }
}

// ============================================================================
// NumericStyle (Complete Box Model Numeric Snapshot + Fingerprinting)
// ============================================================================

/// Complete numeric style snapshot capturing all box model dimensions, edges,
/// flexbox/grid parameters, table/containment flags, box-local overrides, and
/// deterministic 64-bit FNV-1a fingerprinting for incremental layout invalidation.
pub struct NumericStyle {
    layout_display: sb.LayoutDisplay = .Block,
    display: taffy.Display = .Block,
    position: taffy.Position = .Static,
    box_sizing: taffy.BoxSizing = .ContentBox,
    direction: taffy.Direction = .Ltr,
    overflow_x: taffy.Overflow = .Visible,
    overflow_y: taffy.Overflow = .Visible,
    scrollbar_width: f32 = 0.0,

    // Box dimensions
    size: NumericSize = NumericSize.auto(),
    min_size: NumericSize = NumericSize.auto(),
    max_size: NumericSize = NumericSize.auto(),
    aspect_ratio: f32? = null,

    // Physical edges
    margin: NumericRect = NumericRect.zero(),
    padding: NumericRect = NumericRect.zero(),
    border: NumericRect = NumericRect.zero(),
    inset: NumericRect = NumericRect.auto(),

    // Gap (width = column-gap, height = row-gap)
    gap: NumericSize = NumericSize.zero(),

    // Block / Float / Clear / Table
    text_align: taffy.TextAlign = .Auto,
    float_mode: taffy.Float = .None,
    clear_mode: taffy.Clear = .None,
    table_layout: taffy.TableLayout = .Auto,
    border_collapse: taffy.BorderCollapse = .Separate,
    border_spacing_h: f32 = 0.0,
    border_spacing_v: f32 = 0.0,
    contain_bits: u8 = 0,

    // Flexbox
    flex_direction: taffy.FlexDirection = .Row,
    flex_wrap: taffy.FlexWrap = .NoWrap,
    justify_content: taffy.JustifyContent? = null,
    align_items: taffy.AlignItems? = null,
    align_self: taffy.AlignSelf = .Auto,
    align_content: taffy.AlignContent? = null,
    justify_items: taffy.AlignItems? = null,
    justify_self: taffy.AlignSelf = .Auto,
    flex_grow: f32 = 0.0,
    flex_shrink: f32 = 1.0,
    flex_basis: NumericLength = NumericLength.auto(),
    order: i32 = 0,

    // Stacking
    z_index: i32 = 0,
    z_index_auto: bool = true,

    // Box adjustments & copy-on-write overrides (moli style/numeric.rs)
    adjustments: BoxAdjustments = BoxAdjustments{},
    overrides: BoxOverrides = BoxOverrides{},
    has_overrides: bool = false,

    // Grid container & item snapshot
    grid: NumericGridStyle = NumericGridStyle{},

    static fn initDefault(): NumericStyle {
        return NumericStyle{};
    }

    fn deinit(*_, allocator: std.mem.Allocator) {
        _.grid.deinit(allocator);
    }

    static fn initial(display: sb.LayoutDisplay, is_table: bool): NumericStyle {
        const td = sb.toTaffyDisplay(display);
        return NumericStyle{
            layout_display: display,
            display: td,
            position: .Static,
            adjustments: BoxAdjustments.initial(td, is_table),
        };
    }

    /// Constructs a `NumericStyle` from an explicit `taffy.Style` (used by
    /// anonymous boxes and synthetic layout containers).
    static fn explicit(allocator: std.mem.Allocator, ts: *const taffy.Style): NumericStyle! {
        let out = NumericStyle{
            display: ts.display,
            position: ts.position,
            box_sizing: ts.box_sizing,
            direction: ts.direction,
            overflow_x: ts.overflow.x,
            overflow_y: ts.overflow.y,
            scrollbar_width: ts.scrollbar_width,
            size: NumericSize.fromTaffySizeDimension(ts.size),
            min_size: NumericSize.fromTaffySizeDimension(ts.min_size),
            max_size: NumericSize.fromTaffySizeDimension(ts.max_size),
            aspect_ratio: ts.aspect_ratio,
            margin: NumericRect.fromTaffyRectLpa(ts.margin),
            padding: NumericRect.fromTaffyRectLp(ts.padding),
            border: NumericRect.fromTaffyRectLp(ts.border),
            inset: NumericRect.fromTaffyRectLpa(ts.inset),
            gap: NumericSize.fromTaffySizeLp(ts.gap),
            text_align: ts.text_align,
            float_mode: ts.float,
            clear_mode: ts.clear,
            table_layout: ts.table_layout,
            border_collapse: ts.border_collapse,
            border_spacing_h: ts.border_spacing_h,
            border_spacing_v: ts.border_spacing_v,
            flex_direction: ts.flex_direction,
            flex_wrap: ts.flex_wrap,
            justify_content: ts.justify_content,
            align_items: ts.align_items,
            align_self: ts.align_self,
            align_content: ts.align_content,
            justify_items: ts.justify_items,
            justify_self: ts.justify_self,
            flex_grow: ts.flex_grow,
            flex_shrink: ts.flex_shrink,
            flex_basis: NumericLength.fromTaffyDimension(ts.flex_basis),
            adjustments: BoxAdjustments.fromExplicit(ts),
            grid: NumericGridStyle.fromTaffyStyle(allocator, ts)?,
        };
        return out;
    }

    fn trimVerticalMargin(*_, top: bool) {
        const flag: u8 = if (top) BOX_ADJ_ZERO_TOP_MARGIN else BOX_ADJ_ZERO_BOTTOM_MARGIN;
        _.adjustments.set(flag, true);
    }

    fn setSize(*_, size: NumericSize) {
        _.overrides.size = size;
        _.has_overrides = true;
    }

    fn setMinSize(*_, min_size: NumericSize) {
        _.overrides.min_size = min_size;
        _.has_overrides = true;
    }

    fn setMaxSize(*_, max_size: NumericSize) {
        _.overrides.max_size = max_size;
        _.has_overrides = true;
    }

    fn setPadding(*_, padding: NumericRect) {
        _.overrides.padding = padding;
        _.has_overrides = true;
    }

    fn setBorder(*_, border: NumericRect) {
        _.overrides.border = border;
        _.has_overrides = true;
    }

    fn setTableCellTracks(*_, row_start: i16, row_span: u16, col_start: i16, col_span: u16) {
        _.overrides.has_table_cell_tracks = true;
        _.overrides.table_row_start = row_start;
        _.overrides.table_row_span = row_span;
        _.overrides.table_col_start = col_start;
        _.overrides.table_col_span = col_span;
        _.has_overrides = true;
    }

    fn setTableCellRows(*_, row_start: i16, row_span: u16) {
        _.overrides.has_table_cell_tracks = true;
        _.overrides.table_row_start = row_start;
        _.overrides.table_row_span = row_span;
        _.has_overrides = true;
    }

    fn applyTableCellSizing(*_, is_horizontal: bool) {
        if (is_horizontal) {
            _.overrides.size = NumericSize.auto();
            _.overrides.min_size = NumericSize.auto();
            _.overrides.max_size = NumericSize.auto();
        } else {
            const cur_size = _.effectiveSize();
            const cur_min = _.effectiveMinSize();
            const cur_max = _.effectiveMaxSize();
            _.overrides.size = NumericSize{ width: cur_size.width, height: NumericLength.auto() };
            _.overrides.min_size = NumericSize{ width: cur_min.width, height: NumericLength.auto() };
            _.overrides.max_size = NumericSize{ width: cur_max.width, height: NumericLength.auto() };
        }
        _.has_overrides = true;
    }

    fn setFlexDirection(*_, fd: taffy.FlexDirection) {
        _.overrides.flex_direction = fd;
        _.has_overrides = true;
    }

    fn setFloatClear(*_, fl: taffy.Float, cl: taffy.Clear) {
        _.overrides.has_float_clear = true;
        _.overrides.float_override = fl;
        _.overrides.clear_override = cl;
        _.has_overrides = true;
    }

    fn setAlignContent(*_, ac: taffy.AlignContent) {
        _.overrides.align_content = ac;
        _.has_overrides = true;
    }

    fn suppressAspectRatio(*_) {
        if (_.adjustments.has(BOX_ADJ_ASPECT_RATIO)) {
            _.adjustments.set(BOX_ADJ_ASPECT_RATIO, false);
        }
    }

    fn setNumericOverflow(*_, ox: taffy.Overflow, oy: taffy.Overflow) {
        const has_sb = !_.adjustments.has(BOX_ADJ_NO_SCROLLBAR_WIDTH)
            && sg_canonicalF32Bits(_.scrollbar_width) != 0;
        if (_.adjustments.overflow_x != ox || _.adjustments.overflow_y != oy || has_sb) {
            _.adjustments.overflow_x = ox;
            _.adjustments.overflow_y = oy;
            if (has_sb) {
                _.adjustments.set(BOX_ADJ_NO_SCROLLBAR_WIDTH, true);
            }
        }
    }

    fn zeroBox(*_) {
        _.overrides.size = NumericSize.zero();
        _.overrides.min_size = NumericSize.zero();
        _.overrides.max_size = NumericSize.zero();
        _.overrides.padding = NumericRect.zero();
        _.overrides.border = NumericRect.zero();
        _.has_overrides = true;
        _.suppressAspectRatio();
    }

    fn effectiveDisplay(): taffy.Display {
        return _.adjustments.display;
    }

    fn effectivePosition(): taffy.Position {
        return _.adjustments.position;
    }

    fn effectiveScrollbarWidth(): f32 {
        if (_.adjustments.has(BOX_ADJ_NO_SCROLLBAR_WIDTH)) {
            return 0.0;
        }
        return _.scrollbar_width;
    }

    fn effectiveSize(): NumericSize {
        if (_.has_overrides) {
            if (s := _.overrides.size) {
                return s;
            }
        }
        return _.size;
    }

    fn effectiveMinSize(): NumericSize {
        if (_.has_overrides) {
            if (s := _.overrides.min_size) {
                return s;
            }
        }
        return _.min_size;
    }

    fn effectiveMaxSize(): NumericSize {
        if (_.has_overrides) {
            if (s := _.overrides.max_size) {
                return s;
            }
        }
        return _.max_size;
    }

    fn effectiveMargin(): NumericRect {
        if (_.has_overrides && _.overrides.has_table_cell_tracks) {
            return NumericRect.zero();
        }
        const top_len = if (_.adjustments.has(BOX_ADJ_ZERO_TOP_MARGIN)) NumericLength.zero() else _.margin.top;
        const bot_len = if (_.adjustments.has(BOX_ADJ_ZERO_BOTTOM_MARGIN)) NumericLength.zero() else _.margin.bottom;
        return NumericRect{
            top: top_len,
            right: _.margin.right,
            bottom: bot_len,
            left: _.margin.left,
        };
    }

    fn effectivePadding(): NumericRect {
        if (_.has_overrides) {
            if (p := _.overrides.padding) {
                return p;
            }
        }
        return _.padding;
    }

    fn effectiveBorder(): NumericRect {
        if (_.has_overrides) {
            if (b := _.overrides.border) {
                return b;
            }
        }
        return _.border;
    }

    fn effectiveInset(): NumericRect {
        if (_.adjustments.has(BOX_ADJ_CLEAR_INSETS)) {
            return NumericRect.auto();
        }
        return _.inset;
    }

    fn effectiveAspectRatio(): f32? {
        if (!_.adjustments.has(BOX_ADJ_ASPECT_RATIO)) {
            return null;
        }
        return _.aspect_ratio;
    }

    fn effectiveFlexDirection(): taffy.FlexDirection {
        if (_.has_overrides) {
            if (fd := _.overrides.flex_direction) {
                return fd;
            }
        }
        return _.flex_direction;
    }

    fn effectiveFloat(): taffy.Float {
        if (_.has_overrides && _.overrides.has_float_clear) {
            return _.overrides.float_override;
        }
        return _.float_mode;
    }

    fn effectiveClear(): taffy.Clear {
        if (_.has_overrides && _.overrides.has_float_clear) {
            return _.overrides.clear_override;
        }
        return _.clear_mode;
    }

    fn effectiveAlignContent(): taffy.AlignContent? {
        if (_.has_overrides) {
            if (ac := _.overrides.align_content) {
                return ac;
            }
        }
        return _.align_content;
    }

    fn effectiveGridRow(): NumericGridLine {
        if (_.has_overrides && _.overrides.has_table_cell_tracks) {
            return NumericGridLine.tableTrackPlacement(_.overrides.table_row_start, _.overrides.table_row_span);
        }
        return _.grid.grid_row;
    }

    fn effectiveGridColumn(): NumericGridLine {
        if (_.has_overrides && _.overrides.has_table_cell_tracks) {
            return NumericGridLine.tableTrackPlacement(_.overrides.table_col_start, _.overrides.table_col_span);
        }
        return _.grid.grid_column;
    }

    /// Returns `true` when every box-model length (width/height/min/max/margin/padding/border/inset/gap/flex-basis)
    /// is either `Auto` or an absolute pixel length (no percentage or intrinsic dependency).
    fn allLengthsAbsoluteOrAuto(): bool {
        const es = _.effectiveSize();
        const emin = _.effectiveMinSize();
        const emax = _.effectiveMaxSize();
        const em = _.effectiveMargin();
        const ep = _.effectivePadding();
        const eb = _.effectiveBorder();
        const ei = _.effectiveInset();

        return es.allAbsoluteOrAuto()
            && emin.allAbsoluteOrAuto()
            && emax.allAbsoluteOrAuto()
            && em.allAbsoluteOrAuto()
            && ep.allAbsoluteOrAuto()
            && eb.allAbsoluteOrAuto()
            && ei.allAbsoluteOrAuto()
            && _.gap.allAbsoluteOrAuto()
            && _.flex_basis.isAbsoluteOrAuto();
    }

    /// 1:1 port of `LayoutStyleView::same_scalar_values` from `moli-layout/src/style/numeric.rs` L533-576.
    fn sameScalarValues(other: *const NumericStyle): bool {
        if (_.effectiveDisplay() != other.effectiveDisplay()) {
            return false;
        }
        if (_.effectivePosition() != other.effectivePosition()) {
            return false;
        }
        if (_.direction != other.direction || _.box_sizing != other.box_sizing) {
            return false;
        }
        if (_.adjustments.overflow_x != other.adjustments.overflow_x
            || _.adjustments.overflow_y != other.adjustments.overflow_y)
        {
            return false;
        }
        if (!sg_f32BitEq(_.effectiveScrollbarWidth(), other.effectiveScrollbarWidth())) {
            return false;
        }
        if (_.contain_bits != other.contain_bits) {
            return false;
        }
        if (_.adjustments.has(BOX_ADJ_TABLE) != other.adjustments.has(BOX_ADJ_TABLE)
            || _.adjustments.has(BOX_ADJ_REPLACED) != other.adjustments.has(BOX_ADJ_REPLACED)
            || _.adjustments.has(BOX_ADJ_COMPRESSIBLE_REPLACED) != other.adjustments.has(BOX_ADJ_COMPRESSIBLE_REPLACED))
        {
            return false;
        }
        if (_.effectiveFloat() != other.effectiveFloat() || _.effectiveClear() != other.effectiveClear()) {
            return false;
        }
        if (!_.effectiveSize().eql(other.effectiveSize())
            || !_.effectiveMinSize().eql(other.effectiveMinSize())
            || !_.effectiveMaxSize().eql(other.effectiveMaxSize()))
        {
            return false;
        }
        if (!_.effectiveInset().eql(other.effectiveInset())
            || !_.effectiveMargin().eql(other.effectiveMargin())
            || !_.effectivePadding().eql(other.effectivePadding())
            || !_.effectiveBorder().eql(other.effectiveBorder()))
        {
            return false;
        }
        if (!sg_optF32BitEq(_.effectiveAspectRatio(), other.effectiveAspectRatio())) {
            return false;
        }
        if (_.effectiveAlignContent() != other.effectiveAlignContent()
            || _.align_items != other.align_items
            || _.align_self != other.align_self
            || _.justify_content != other.justify_content
            || _.justify_items != other.justify_items
            || _.justify_self != other.justify_self)
        {
            return false;
        }
        if (!_.gap.eql(other.gap)) {
            return false;
        }
        if (_.effectiveFlexDirection() != other.effectiveFlexDirection()
            || _.flex_wrap != other.flex_wrap
            || !_.flex_basis.eql(other.flex_basis)
            || !sg_f32BitEq(_.flex_grow, other.flex_grow)
            || !sg_f32BitEq(_.flex_shrink, other.flex_shrink)
            || _.order != other.order)
        {
            return false;
        }
        if (_.text_align != other.text_align
            || _.table_layout != other.table_layout
            || _.border_collapse != other.border_collapse
            || !sg_f32BitEq(_.border_spacing_h, other.border_spacing_h)
            || !sg_f32BitEq(_.border_spacing_v, other.border_spacing_v))
        {
            return false;
        }
        if (_.grid.auto_flow != other.grid.auto_flow
            || !_.effectiveGridRow().eql(other.effectiveGridRow())
            || !_.effectiveGridColumn().eql(other.effectiveGridColumn()))
        {
            return false;
        }
        return true;
    }

    /// Full numeric equality including both scalar box values and grid track definitions.
    fn equalsNumeric(other: *const NumericStyle): bool {
        if (!_.sameScalarValues(other)) {
            return false;
        }
        return _.grid.equalsGrid(*other.grid);
    }

    /// Retained snapshot equality check (1:1 port of `NumericStyle::same_snapshot`).
    fn sameSnapshot(other: *const NumericStyle): bool {
        if (!_.adjustments.eql(other.adjustments)) {
            return false;
        }
        if (_.has_overrides != other.has_overrides) {
            return false;
        }
        if (_.has_overrides && !_.overrides.eql(other.overrides)) {
            return false;
        }
        return _.equalsNumeric(other);
    }

    /// Repaint-only gate: returns `true` when changing from `_` to `other` does not
    /// require re-running layout (identical scalar numeric values AND grid tracks).
    fn canRepaintWith(other: *const NumericStyle): bool {
        return _.sameScalarValues(other) && _.grid.sameGridTracks(*other.grid);
    }

    /// Deterministic 64-bit FNV-1a fingerprint covering every layout-relevant numeric
    /// field, adjustment bit, override, and grid track list.
    fn fingerprint(): u64 {
        let h = Fnv1aHasher.init();
        h.writeU8(@intFromEnum(_.effectiveDisplay()));
        h.writeU8(@intFromEnum(_.effectivePosition()));
        h.writeU8(@intFromEnum(_.box_sizing));
        h.writeU8(@intFromEnum(_.direction));
        h.writeU8(@intFromEnum(_.adjustments.overflow_x));
        h.writeU8(@intFromEnum(_.adjustments.overflow_y));
        h.writeF32(_.effectiveScrollbarWidth());
        h.writeU8(_.contain_bits);

        _.effectiveSize().hashInto(*h);
        _.effectiveMinSize().hashInto(*h);
        _.effectiveMaxSize().hashInto(*h);
        h.writeOptF32(_.effectiveAspectRatio());

        _.effectiveMargin().hashInto(*h);
        _.effectivePadding().hashInto(*h);
        _.effectiveBorder().hashInto(*h);
        _.effectiveInset().hashInto(*h);
        _.gap.hashInto(*h);

        h.writeU8(@intFromEnum(_.text_align));
        h.writeU8(@intFromEnum(_.effectiveFloat()));
        h.writeU8(@intFromEnum(_.effectiveClear()));
        h.writeU8(@intFromEnum(_.table_layout));
        h.writeU8(@intFromEnum(_.border_collapse));
        h.writeF32(_.border_spacing_h);
        h.writeF32(_.border_spacing_v);

        h.writeU8(@intFromEnum(_.effectiveFlexDirection()));
        h.writeU8(@intFromEnum(_.flex_wrap));
        if (jc := _.justify_content) {
            h.writeU8(1);
            h.writeU8(@intFromEnum(jc));
        } else {
            h.writeU8(0);
        }
        if (ai := _.align_items) {
            h.writeU8(1);
            h.writeU8(@intFromEnum(ai));
        } else {
            h.writeU8(0);
        }
        h.writeU8(@intFromEnum(_.align_self));
        if (ac := _.effectiveAlignContent()) {
            h.writeU8(1);
            h.writeU8(@intFromEnum(ac));
        } else {
            h.writeU8(0);
        }
        if (ji := _.justify_items) {
            h.writeU8(1);
            h.writeU8(@intFromEnum(ji));
        } else {
            h.writeU8(0);
        }
        h.writeU8(@intFromEnum(_.justify_self));
        h.writeF32(_.flex_grow);
        h.writeF32(_.flex_shrink);
        _.flex_basis.hashInto(*h);
        h.writeI32(_.order);

        _.adjustments.hashInto(*h);
        h.writeBool(_.has_overrides);
        if (_.has_overrides) {
            _.overrides.hashInto(*h);
        }
        _.grid.hashInto(*h);
        return h.finish();
    }

    /// Lowers this `NumericStyle` snapshot into a `taffy.Style`.
    fn toTaffyStyle(allocator: std.mem.Allocator): taffy.Style! {
        let s = taffy.Style.default();
        s.display = _.effectiveDisplay();
        if (_.layout_display == .None) {
            s.box_generation_mode = .None;
        } else {
            s.box_generation_mode = .Normal;
        }
        s.box_sizing = _.box_sizing;
        s.position = _.effectivePosition();
        s.overflow.x = _.adjustments.overflow_x;
        s.overflow.y = _.adjustments.overflow_y;
        s.scrollbar_width = _.effectiveScrollbarWidth();

        s.size = _.effectiveSize().toTaffySizeDimension();
        s.min_size = _.effectiveMinSize().toTaffySizeDimension();
        s.max_size = _.effectiveMaxSize().toTaffySizeDimension();
        s.aspect_ratio = _.effectiveAspectRatio();

        s.margin = _.effectiveMargin().toTaffyRectLpa();
        s.padding = _.effectivePadding().toTaffyRectLp();
        s.border = _.effectiveBorder().toTaffyRectLp();
        s.inset = _.effectiveInset().toTaffyRectLpa();

        s.text_align = _.text_align;
        s.float = _.effectiveFloat();
        s.clear = _.effectiveClear();
        s.direction = _.direction;

        s.flex_direction = _.effectiveFlexDirection();
        s.flex_wrap = _.flex_wrap;
        s.justify_content = _.justify_content;
        s.align_items = _.align_items;
        s.align_self = _.align_self;
        s.align_content = _.effectiveAlignContent();
        s.justify_items = _.justify_items;
        s.justify_self = _.justify_self;
        s.flex_grow = _.flex_grow;
        s.flex_shrink = _.flex_shrink;
        s.flex_basis = _.flex_basis.toTaffyDimension();
        s.gap = _.gap.toTaffySizeLp();

        s.table_layout = _.table_layout;
        s.border_collapse = _.border_collapse;
        if (s.display == .Table && s.border_collapse == .Collapse) {
            s.padding.top = taffy.LengthPercentage.length(0.0);
            s.padding.right = taffy.LengthPercentage.length(0.0);
            s.padding.bottom = taffy.LengthPercentage.length(0.0);
            s.padding.left = taffy.LengthPercentage.length(0.0);
        }
        s.border_spacing_h = _.border_spacing_h;
        s.border_spacing_v = _.border_spacing_v;
        s.contain = taffy.Contain.fromBits(_.contain_bits);

        _.grid.applyToTaffyStyle(allocator, *s)?;
        s.grid_row = _.effectiveGridRow().toTaffy();
        s.grid_column = _.effectiveGridColumn().toTaffy();
        return s;
    }

    fn comparisonLengths(): ComparisonLengths {
        return ComparisonLengths.forNumericStyle(_);
    }

    fn view(): LayoutStyleView {
        return LayoutStyleView{ style: _ };
    }
}

/// Borrowed read-only view over a `NumericStyle`, mirroring Moli's `LayoutStyleView<'a>`
/// consumed by Taffy layout algorithms.
pub struct LayoutStyleView {
    style: *const NumericStyle,

    fn display(): taffy.Display {
        return _.style.effectiveDisplay();
    }

    fn position(): taffy.Position {
        return _.style.effectivePosition();
    }

    fn usesBlockLayout(): bool {
        const d = _.display();
        return d == .Block || d == .FlowRoot;
    }

    fn isBlock(): bool {
        return _.display() == .Block;
    }

    fn isTable(): bool {
        return _.style.adjustments.has(BOX_ADJ_TABLE);
    }

    fn isReplaced(): bool {
        return _.style.adjustments.has(BOX_ADJ_REPLACED);
    }

    fn isCompressibleReplaced(): bool {
        return _.style.adjustments.has(BOX_ADJ_REPLACED)
            || _.style.adjustments.has(BOX_ADJ_COMPRESSIBLE_REPLACED);
    }

    fn size(): NumericSize {
        return _.style.effectiveSize();
    }

    fn minSize(): NumericSize {
        return _.style.effectiveMinSize();
    }

    fn maxSize(): NumericSize {
        return _.style.effectiveMaxSize();
    }

    fn margin(): NumericRect {
        return _.style.effectiveMargin();
    }

    fn padding(): NumericRect {
        return _.style.effectivePadding();
    }

    fn border(): NumericRect {
        return _.style.effectiveBorder();
    }

    fn inset(): NumericRect {
        return _.style.effectiveInset();
    }

    fn aspectRatio(): f32? {
        return _.style.effectiveAspectRatio();
    }

    fn sameScalarValues(other: LayoutStyleView): bool {
        return _.style.sameScalarValues(other.style);
    }
}

/// Extracts a complete stack-owned `NumericStyle` snapshot from `stylo.ComputedValues`
/// without heap allocation (raw grid track strings are preserved for fingerprinting).
/// Use `extractNumericStyleWithGrid(allocator, cv)` when parsed grid track arrays are needed.
pub fn extractNumericStyle(cv: *const stylo.ComputedValues): NumericStyle {
    const ld = sb.classifyDisplay(cv);
    const td = sb.toTaffyDisplay(ld);
    const pos = sg_mapStyloPosition(cv.position.position);
    const adj = BoxAdjustments.fromComputed(cv);
    const contain = sb.ContainmentFlags.fromStylo(cv.containment);
    const contain_bits: u8 = contain.toTaffyContain().bits;

    let usable_ratio: f32? = null;
    if (ar := cv.containment.aspect_ratio) {
        if (sg_isFiniteF32(ar) && ar > 0.0) {
            usable_ratio = ar;
        }
    }

    const inset_rect = if (pos == .Static || pos == .Sticky)
        NumericRect.auto()
    else
        NumericRect{
            top: NumericLength.fromStyloDim(cv.position.top),
            right: NumericLength.fromStyloDim(cv.position.right),
            bottom: NumericLength.fromStyloDim(cv.position.bottom),
            left: NumericLength.fromStyloDim(cv.position.left),
        };

    const pad_top = sg_maxF32(cv.mpb.padding_top_px, 0.0);
    const pad_right = sg_maxF32(cv.mpb.padding_right_px, 0.0);
    const pad_bottom = sg_maxF32(cv.mpb.padding_bottom_px, 0.0);
    const pad_left = sg_maxF32(cv.mpb.padding_left_px, 0.0);

    const bdr_top = sg_effectiveBorderWidth(cv.mpb.border_top_width_px, cv.mpb.border_top_style);
    const bdr_right = sg_effectiveBorderWidth(cv.mpb.border_right_width_px, cv.mpb.border_right_style);
    const bdr_bottom = sg_effectiveBorderWidth(cv.mpb.border_bottom_width_px, cv.mpb.border_bottom_style);
    const bdr_left = sg_effectiveBorderWidth(cv.mpb.border_left_width_px, cv.mpb.border_left_style);

    return NumericStyle{
        layout_display: ld,
        display: td,
        position: pos,
        box_sizing: sg_mapStyloBoxSizing(cv.box.box_sizing),
        direction: sg_mapStyloDirection(cv.inherited_box.direction),
        overflow_x: sg_mapStyloOverflow(cv.box.overflow_x),
        overflow_y: sg_mapStyloOverflow(cv.box.overflow_y),
        scrollbar_width: sg_resolveScrollbarWidthPx(cv),
        size: NumericSize{
            width: NumericLength.fromStyloDim(cv.box.width),
            height: NumericLength.fromStyloDim(cv.box.height),
        },
        min_size: NumericSize{
            width: NumericLength.fromStyloDim(cv.box.min_width),
            height: NumericLength.fromStyloDim(cv.box.min_height),
        },
        max_size: NumericSize{
            width: NumericLength.fromStyloDim(cv.box.max_width),
            height: NumericLength.fromStyloDim(cv.box.max_height),
        },
        aspect_ratio: usable_ratio,
        margin: NumericRect{
            top: NumericLength.fromStyloDim(cv.mpb.margin_top),
            right: NumericLength.fromStyloDim(cv.mpb.margin_right),
            bottom: NumericLength.fromStyloDim(cv.mpb.margin_bottom),
            left: NumericLength.fromStyloDim(cv.mpb.margin_left),
        },
        padding: NumericRect.fromPxEdges(pad_top, pad_right, pad_bottom, pad_left),
        border: NumericRect.fromPxEdges(bdr_top, bdr_right, bdr_bottom, bdr_left),
        inset: inset_rect,
        gap: NumericSize.fromPx(
            sg_maxF32(cv.flex_grid.column_gap_px, 0.0),
            sg_maxF32(cv.flex_grid.row_gap_px, 0.0),
        ),
        text_align: sg_mapStyloTextAlign(cv.inherited_text.text_align),
        float_mode: sg_mapStyloFloat(cv.box.float_mode),
        clear_mode: sg_mapStyloClear(cv.box.clear_mode),
        table_layout: sg_mapStyloTableLayout(cv.box.table_layout),
        border_collapse: sg_mapStyloBorderCollapse(cv.inherited_table.border_collapse),
        border_spacing_h: sg_maxF32(cv.inherited_table.border_spacing_h_px, 0.0),
        border_spacing_v: sg_maxF32(cv.inherited_table.border_spacing_v_px, 0.0),
        contain_bits: contain_bits,
        flex_direction: sg_mapStyloFlexDirection(cv.flex_grid.flex_direction),
        flex_wrap: sg_mapStyloFlexWrap(cv.flex_grid.flex_wrap),
        justify_content: sg_mapStyloJustifyContent(cv.flex_grid.justify_content),
        align_items: sg_mapStyloAlignItems(cv.flex_grid.align_items),
        align_self: sg_mapStyloAlignSelf(cv.flex_grid.align_self),
        align_content: null,
        justify_items: null,
        justify_self: .Auto,
        flex_grow: sg_maxF32(cv.flex_grid.flex_grow, 0.0),
        flex_shrink: if (cv.flex_grid.flex_shrink >= 0.0) cv.flex_grid.flex_shrink else 1.0,
        flex_basis: NumericLength.fromStyloDim(cv.flex_grid.flex_basis),
        order: cv.flex_grid.order,
        z_index: cv.position.z_index,
        z_index_auto: cv.position.z_index_auto,
        adjustments: adj,
        overrides: BoxOverrides{},
        has_overrides: false,
        grid: NumericGridStyle{
            auto_flow: NumericGridAutoFlow.fromStylo(cv),
            raw_template_columns: cv.grid_extra.grid_template_columns_raw,
            raw_template_rows: cv.grid_extra.grid_template_rows_raw,
        },
    };
}

/// Extracts a `NumericStyle` snapshot and parses all CSS Grid template columns/rows
/// and named line lists from `stylo.ComputedValues`.
pub fn extractNumericStyleWithGrid(allocator: std.mem.Allocator, cv: *const stylo.ComputedValues): NumericStyle! {
    let ns = extractNumericStyle(cv);
    ns.grid = NumericGridStyle.fromStylo(allocator, cv)?;
    return ns;
}

// ============================================================================
// SUBSYSTEM B: CSS Images 3/4 Gradient Engine
// (1:1 port of _ref/moli/moli-layout/src/gradient.rs, gradient/stops.rs,
//  and gradient/interpolation.rs + full CSS parser & pixel sampler)
// ============================================================================

/// Kind of CSS gradient function.
pub enum GradientKind: u8 {
    Linear = 0,
    RepeatingLinear = 1,
    Radial = 2,
    RepeatingRadial = 3,
    Conic = 4,
    RepeatingConic = 5,

    fn isRepeating(): bool {
        return _ == .RepeatingLinear || _ == .RepeatingRadial || _ == .RepeatingConic;
    }

    fn isLinear(): bool {
        return _ == .Linear || _ == .RepeatingLinear;
    }

    fn isRadial(): bool {
        return _ == .Radial || _ == .RepeatingRadial;
    }

    fn isConic(): bool {
        return _ == .Conic || _ == .RepeatingConic;
    }
}

/// Out-of-domain extension behavior matching `PaintGradientExtend` in moli-layout.
pub enum GradientExtend: u8 {
    Pad = 0,
    Repeat = 1,
    Reflect = 2,

    static fn fromRepeating(repeating: bool): GradientExtend {
        if (repeating) {
            return .Repeat;
        }
        return .Pad;
    }
}

/// CSS Color 4 interpolation color spaces.
pub enum ColorSpaceKind: u8 {
    Srgb = 0,
    SrgbLinear = 1,
    Oklab = 2,
    Oklch = 3,
    Hsl = 4,
    Hwb = 5,
    Lab = 6,
    Lch = 7,
    DisplayP3 = 8,
    DisplayP3Linear = 9,
    A98Rgb = 10,
    ProphotoRgb = 11,
    Rec2020 = 12,
    XyzD50 = 13,
    XyzD65 = 14,

    fn isPolar(): bool {
        return _ == .Oklch || _ == .Hsl || _ == .Hwb || _ == .Lch;
    }

    /// Mirrors `paint_interpolation` in `moli-layout/src/gradient/interpolation.rs`:
    /// `DisplayP3Linear` requires CPU stop sampling fallback.
    fn requiresSamplingFallback(): bool {
        return _ == .DisplayP3Linear;
    }
}

/// CSS Color 4 polar hue interpolation methods.
pub enum HueInterpolationMethod: u8 {
    Shorter = 0,
    Longer = 1,
    Increasing = 2,
    Decreasing = 3,
    Specified = 4,
}

/// Combined color interpolation method (space + hue direction).
pub struct ColorInterpolationSpec {
    space: ColorSpaceKind = .Srgb,
    hue: HueInterpolationMethod = .Shorter,

    static fn srgb(): ColorInterpolationSpec {
        return ColorInterpolationSpec{ space: .Srgb, hue: .Shorter };
    }

    static fn oklab(): ColorInterpolationSpec {
        return ColorInterpolationSpec{ space: .Oklab, hue: .Shorter };
    }

    fn requiresSamplingFallback(): bool {
        return _.space.requiresSamplingFallback() || _.hue == .Specified;
    }
}

// ============================================================================
// Linear, Radial & Conic Geometry Specifications
// ============================================================================

/// 8 side/corner keywords plus arbitrary angle for CSS linear-gradient().
pub enum LinearDirectionKind: u8 {
    Angle = 0,
    ToTop = 1,
    ToRight = 2,
    ToBottom = 3,
    ToLeft = 4,
    ToTopRight = 5,
    ToBottomRight = 6,
    ToBottomLeft = 7,
    ToTopLeft = 8,
}

/// Resolved linear gradient start/end points and gradient line length in CSS px.
pub struct LinearEndpoints {
    x0: f32 = 0.0,
    y0: f32 = 0.0,
    x1: f32 = 0.0,
    y1: f32 = 0.0,
    gradient_line_len: f32 = 1.0,
}

/// CSS linear-gradient direction supporting `<angle>` (`deg`/`rad`/`grad`/`turn`)
/// and all 8 `to <side-or-corner>` directions.
pub struct LinearDirection {
    kind: LinearDirectionKind = .ToBottom,
    /// Angle in radians (0 = to top, pi/2 = to right, pi = to bottom, 3pi/2 = to left).
    angle_rad: f64 = F64_PI,

    static fn toBottom(): LinearDirection {
        return LinearDirection{ kind: .ToBottom, angle_rad: F64_PI };
    }

    static fn toTop(): LinearDirection {
        return LinearDirection{ kind: .ToTop, angle_rad: 0.0 };
    }

    static fn toRight(): LinearDirection {
        return LinearDirection{ kind: .ToRight, angle_rad: F64_PI * 0.5 };
    }

    static fn toLeft(): LinearDirection {
        return LinearDirection{ kind: .ToLeft, angle_rad: F64_PI * 1.5 };
    }

    static fn toTopRight(): LinearDirection {
        return LinearDirection{ kind: .ToTopRight, angle_rad: F64_PI * 0.25 };
    }

    static fn toBottomRight(): LinearDirection {
        return LinearDirection{ kind: .ToBottomRight, angle_rad: F64_PI * 0.75 };
    }

    static fn toBottomLeft(): LinearDirection {
        return LinearDirection{ kind: .ToBottomLeft, angle_rad: F64_PI * 1.25 };
    }

    static fn toTopLeft(): LinearDirection {
        return LinearDirection{ kind: .ToTopLeft, angle_rad: F64_PI * 1.75 };
    }

    static fn fromDegrees(deg: f64): LinearDirection {
        return LinearDirection{ kind: .Angle, angle_rad: deg * (F64_PI / 180.0) };
    }

    static fn fromRadians(rad: f64): LinearDirection {
        return LinearDirection{ kind: .Angle, angle_rad: rad };
    }

    static fn fromGradians(grad: f64): LinearDirection {
        return LinearDirection{ kind: .Angle, angle_rad: grad * (F64_PI / 200.0) };
    }

    static fn fromTurns(turns: f64): LinearDirection {
        return LinearDirection{ kind: .Angle, angle_rad: turns * F64_TAU };
    }

    /// Computes exact CSS Images 3/4 gradient line endpoints `(x0, y0) -> (x1, y1)`
    /// and axis length `gradient_line_len` for container box `(box_x, box_y, box_w, box_h)`.
    /// 1:1 port of `linear_gradient` direction math in `moli-layout/src/gradient.rs` L113-157.
    fn computeEndpoints(box_x: f32, box_y: f32, box_w: f32, box_h: f32): LinearEndpoints {
        const cx = box_x + box_w * 0.5;
        const cy = box_y + box_h * 0.5;
        const right_edge = box_x + box_w;
        const bottom_edge = box_y + box_h;

        let x0: f32 = cx;
        let y0: f32 = box_y;
        let x1: f32 = cx;
        let y1: f32 = bottom_edge;

        switch (_.kind) {
            .Angle => {
                // CSS angle: 0deg points up (0, -1), 90deg points right (+1, 0), 180deg points down (0, +1).
                // Moli formula: angle = -rad + PI; offset_len = (w/2)*|sin| + (h/2)*|cos|.
                const angle = -_.angle_rad + F64_PI;
                const sin_a = std.math.sin(angle);
                const cos_a = std.math.cos(angle);
                const w64: f64 = @floatCast(box_w);
                const h64: f64 = @floatCast(box_h);
                const offset_len = w64 * 0.5 * sg_absF64(sin_a) + h64 * 0.5 * sg_absF64(cos_a);
                const ox: f32 = @floatCast(sin_a * offset_len);
                const oy: f32 = @floatCast(cos_a * offset_len);
                x0 = cx - ox;
                y0 = cy - oy;
                x1 = cx + ox;
                y1 = cy + oy;
            },
            .ToRight => {
                x0 = box_x;
                y0 = cy;
                x1 = right_edge;
                y1 = cy;
            },
            .ToLeft => {
                x0 = right_edge;
                y0 = cy;
                x1 = box_x;
                y1 = cy;
            },
            .ToTop => {
                x0 = cx;
                y0 = bottom_edge;
                x1 = cx;
                y1 = box_y;
            },
            .ToBottom => {
                x0 = cx;
                y0 = box_y;
                x1 = cx;
                y1 = bottom_edge;
            },
            .ToTopRight => {
                // Magic corner: perpendicular to the diagonal from top-left to bottom-right.
                // Match CSS Images 3/4 corner angle atan2(w, h) or Moli direct corner projection.
                const w64: f64 = @floatCast(box_w);
                const h64: f64 = @floatCast(box_h);
                const corner_angle = std.math.atan2(h64, w64);
                const sin_a = std.math.sin(corner_angle);
                const cos_a = std.math.cos(corner_angle);
                const half_len = w64 * 0.5 * sg_absF64(sin_a) + h64 * 0.5 * sg_absF64(cos_a);
                const ox: f32 = @floatCast(sin_a * half_len);
                const oy: f32 = @floatCast(cos_a * half_len);
                x0 = cx - ox;
                y0 = cy + oy;
                x1 = cx + ox;
                y1 = cy - oy;
            },
            .ToBottomRight => {
                const w64: f64 = @floatCast(box_w);
                const h64: f64 = @floatCast(box_h);
                const corner_angle = F64_PI - std.math.atan2(h64, w64);
                const sin_a = std.math.sin(corner_angle);
                const cos_a = std.math.cos(corner_angle);
                const half_len = w64 * 0.5 * sg_absF64(sin_a) + h64 * 0.5 * sg_absF64(cos_a);
                const ox: f32 = @floatCast(sin_a * half_len);
                const oy: f32 = @floatCast(cos_a * half_len);
                x0 = cx - ox;
                y0 = cy + oy;
                x1 = cx + ox;
                y1 = cy - oy;
            },
            .ToBottomLeft => {
                const w64: f64 = @floatCast(box_w);
                const h64: f64 = @floatCast(box_h);
                const corner_angle = F64_PI + std.math.atan2(h64, w64);
                const sin_a = std.math.sin(corner_angle);
                const cos_a = std.math.cos(corner_angle);
                const half_len = w64 * 0.5 * sg_absF64(sin_a) + h64 * 0.5 * sg_absF64(cos_a);
                const ox: f32 = @floatCast(sin_a * half_len);
                const oy: f32 = @floatCast(cos_a * half_len);
                x0 = cx - ox;
                y0 = cy + oy;
                x1 = cx + ox;
                y1 = cy - oy;
            },
            .ToTopLeft => {
                const w64: f64 = @floatCast(box_w);
                const h64: f64 = @floatCast(box_h);
                const corner_angle = -std.math.atan2(h64, w64);
                const sin_a = std.math.sin(corner_angle);
                const cos_a = std.math.cos(corner_angle);
                const half_len = w64 * 0.5 * sg_absF64(sin_a) + h64 * 0.5 * sg_absF64(cos_a);
                const ox: f32 = @floatCast(sin_a * half_len);
                const oy: f32 = @floatCast(cos_a * half_len);
                x0 = cx - ox;
                y0 = cy + oy;
                x1 = cx + ox;
                y1 = cy - oy;
            },
        }

        const len = sg_maxF32(sg_hypotF32(x1 - x0, y1 - y0), F32_EPSILON);
        return LinearEndpoints{
            x0: x0,
            y0: y0,
            x1: x1,
            y1: y1,
            gradient_line_len: len,
        };
    }
}

/// CSS radial-gradient ending shape.
pub enum RadialShape: u8 {
    Circle = 0,
    Ellipse = 1,
}

/// CSS radial-gradient extent keyword or explicit radii.
pub enum RadialExtent: u8 {
    ClosestSide = 0,
    FarthestSide = 1,
    ClosestCorner = 2,
    FarthestCorner = 3,
    Explicit = 4,
}

/// 2D gradient center position (`at <x> <y>`), defaulting to `50% 50%`.
pub struct GradientPosition {
    x: NumericLength = NumericLength.percent(0.5),
    y: NumericLength = NumericLength.percent(0.5),

    static fn center(): GradientPosition {
        return GradientPosition{
            x: NumericLength.percent(0.5),
            y: NumericLength.percent(0.5),
        };
    }

    fn resolve(box_x: f32, box_y: f32, box_w: f32, box_h: f32): lm.LayoutPoint {
        const px = box_x + _.x.resolveOrZero(box_w);
        const py = box_y + _.y.resolveOrZero(box_h);
        return lm.LayoutPoint{ x: px, y: py };
    }
}

/// Resolved radial gradient center `(cx, cy)` and ellipse semi-axes `(rx, ry)`.
pub struct RadialGeometry {
    cx: f32 = 0.0,
    cy: f32 = 0.0,
    rx: f32 = 1.0,
    ry: f32 = 1.0,
}

/// CSS radial-gradient geometry specification.
pub struct RadialSpec {
    shape: RadialShape = .Ellipse,
    extent: RadialExtent = .FarthestCorner,
    position: GradientPosition = GradientPosition.center(),
    explicit_rx: NumericLength = NumericLength.auto(),
    explicit_ry: NumericLength = NumericLength.auto(),

    static fn defaultSpec(): RadialSpec {
        return RadialSpec{};
    }

    /// Computes center `(cx, cy)` and radii `(rx, ry)` for container `(box_x, box_y, box_w, box_h)`.
    /// 1:1 port of `radial_gradient` geometry math in `moli-layout/src/gradient.rs` L200-254.
    fn computeGeometry(box_x: f32, box_y: f32, box_w: f32, box_h: f32): RadialGeometry {
        const center = _.position.resolve(box_x, box_y, box_w, box_h);
        const left = sg_maxF32(center.x - box_x, 0.0);
        const right = sg_maxF32((box_x + box_w) - center.x, 0.0);
        const top = sg_maxF32(center.y - box_y, 0.0);
        const bottom = sg_maxF32((box_y + box_h) - center.y, 0.0);

        let rx: f32 = 0.0;
        let ry: f32 = 0.0;

        if (_.shape == .Circle) {
            let radius: f32 = 0.0;
            switch (_.extent) {
                .FarthestSide => {
                    radius = sg_maxF32(sg_maxF32(left, right), sg_maxF32(top, bottom));
                },
                .ClosestSide => {
                    radius = sg_minF32(sg_minF32(left, right), sg_minF32(top, bottom));
                },
                .FarthestCorner => {
                    const d0 = sg_hypotF32(left, top);
                    const d1 = sg_hypotF32(right, top);
                    const d2 = sg_hypotF32(right, bottom);
                    const d3 = sg_hypotF32(left, bottom);
                    radius = sg_maxF32(sg_maxF32(d0, d1), sg_maxF32(d2, d3));
                },
                .ClosestCorner => {
                    const d0 = sg_hypotF32(left, top);
                    const d1 = sg_hypotF32(right, top);
                    const d2 = sg_hypotF32(right, bottom);
                    const d3 = sg_hypotF32(left, bottom);
                    radius = sg_minF32(sg_minF32(d0, d1), sg_minF32(d2, d3));
                },
                .Explicit => {
                    radius = sg_maxF32(_.explicit_rx.resolveOrZero(box_w), 0.0);
                },
            }
            rx = radius;
            ry = radius;
        } else {
            switch (_.extent) {
                .FarthestSide => {
                    rx = sg_maxF32(left, right);
                    ry = sg_maxF32(top, bottom);
                },
                .ClosestSide => {
                    rx = sg_minF32(left, right);
                    ry = sg_minF32(top, bottom);
                },
                .FarthestCorner => {
                    rx = sg_maxF32(left, right) * F32_SQRT_2;
                    ry = sg_maxF32(top, bottom) * F32_SQRT_2;
                },
                .ClosestCorner => {
                    rx = sg_minF32(left, right) * F32_SQRT_2;
                    ry = sg_minF32(top, bottom) * F32_SQRT_2;
                },
                .Explicit => {
                    rx = sg_maxF32(_.explicit_rx.resolveOrZero(box_w), 0.0);
                    ry = sg_maxF32(_.explicit_ry.resolveOrZero(box_h), 0.0);
                },
            }
        }

        return RadialGeometry{
            cx: center.x,
            cy: center.y,
            rx: sg_maxF32(rx, F32_EPSILON),
            ry: sg_maxF32(ry, F32_EPSILON),
        };
    }
}

/// Resolved conic gradient center `(cx, cy)` and starting angle in radians.
pub struct ConicGeometry {
    cx: f32 = 0.0,
    cy: f32 = 0.0,
    from_angle_rad: f32 = 0.0,
}

/// CSS conic-gradient geometry specification (`from <angle> at <position>`).
pub struct ConicSpec {
    from_angle_rad: f32 = 0.0,
    position: GradientPosition = GradientPosition.center(),

    static fn defaultSpec(): ConicSpec {
        return ConicSpec{};
    }

    fn computeGeometry(box_x: f32, box_y: f32, box_w: f32, box_h: f32): ConicGeometry {
        const center = _.position.resolve(box_x, box_y, box_w, box_h);
        return ConicGeometry{
            cx: center.x,
            cy: center.y,
            from_angle_rad: _.from_angle_rad,
        };
    }
}

// ============================================================================
// CSS Color 4 Space Conversions & Interpolation Engine
// (1:1 port of _ref/moli/moli-layout/src/gradient/interpolation.rs + Color 4 math)
// ============================================================================

/// High-precision floating-point RGBA color in `[0.0, 1.0]` channel range.
pub struct ColorF32 {
    r: f32 = 0.0,
    g: f32 = 0.0,
    b: f32 = 0.0,
    a: f32 = 1.0,

    static fn fromRgba(c: stylo.RgbaColor): ColorF32 {
        return ColorF32{
            r: @as(f32, @floatFromInt(c.r)) / 255.0,
            g: @as(f32, @floatFromInt(c.g)) / 255.0,
            b: @as(f32, @floatFromInt(c.b)) / 255.0,
            a: @as(f32, @floatFromInt(c.a)) / 255.0,
        };
    }

    fn toRgba(): stylo.RgbaColor {
        const cr = sg_clamp01(_.r) * 255.0 + 0.5;
        const cg = sg_clamp01(_.g) * 255.0 + 0.5;
        const cb = sg_clamp01(_.b) * 255.0 + 0.5;
        const ca = sg_clamp01(_.a) * 255.0 + 0.5;
        return stylo.RgbaColor{
            r: @as(u8, @intFromFloat(cr)),
            g: @as(u8, @intFromFloat(cg)),
            b: @as(u8, @intFromFloat(cb)),
            a: @as(u8, @intFromFloat(ca)),
        };
    }
}

/// Internal 3-channel color + alpha + powerless/achromatic flag for polar spaces.
struct ColorChannels3 {
    c0: f32 = 0.0,
    c1: f32 = 0.0,
    c2: f32 = 0.0,
    alpha: f32 = 1.0,
    hue_missing: bool = false,
}

/// Converts a single sRGB gamma-encoded channel in `[0, 1]` to linear light.
pub fn srgbToLinearChannel(c: f32): f32 {
    const sign: f32 = if (c < 0.0) -1.0 else 1.0;
    const abs_c = sg_absF32(c);
    if (abs_c <= 0.04045) {
        return c / 12.92;
    }
    const base: f64 = @floatCast((abs_c + 0.055) / 1.055);
    const lin: f32 = @floatCast(std.math.pow(f64, base, 2.4));
    return sign * lin;
}

/// Converts a single linear-light channel to sRGB gamma-encoded `[0, 1]`.
pub fn linearToSrgbChannel(c: f32): f32 {
    const sign: f32 = if (c < 0.0) -1.0 else 1.0;
    const abs_c = sg_absF32(c);
    if (abs_c <= 0.0031308) {
        return c * 12.92;
    }
    const base: f64 = @floatCast(abs_c);
    const gamma: f32 = @floatCast(1.055 * std.math.pow(f64, base, 1.0 / 2.4) - 0.055);
    return sign * gamma;
}

fn sg_cbrtF32(v: f32): f32 {
    const v64: f64 = @floatCast(v);
    const r64: f64 = std.math.cbrt(v64);
    const out: f32 = @floatCast(r64);
    return out;
}

/// Converts sRGB `ColorF32` to Oklab `(L, a, b)` using Björn Ottosson's exact matrices.
fn sg_srgbToOklab(c: ColorF32): ColorChannels3 {
    const lr = srgbToLinearChannel(c.r);
    const lg = srgbToLinearChannel(c.g);
    const lb = srgbToLinearChannel(c.b);

    const l_lin = 0.4122214708 * lr + 0.5363325363 * lg + 0.0514459929 * lb;
    const m_lin = 0.2119034982 * lr + 0.6806995451 * lg + 0.1073969566 * lb;
    const s_lin = 0.0883024619 * lr + 0.2817188376 * lg + 0.6299787005 * lb;

    const l_ = sg_cbrtF32(l_lin);
    const m_ = sg_cbrtF32(m_lin);
    const s_ = sg_cbrtF32(s_lin);

    return ColorChannels3{
        c0: 0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_,
        c1: 1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_,
        c2: 0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_,
        alpha: c.a,
        hue_missing: false,
    };
}

/// Converts Oklab `(L, a, b)` back to sRGB `ColorF32`.
fn sg_oklabToSrgb(ch: ColorChannels3): ColorF32 {
    const l_ = ch.c0 + 0.3963377774 * ch.c1 + 0.2158037573 * ch.c2;
    const m_ = ch.c0 - 0.1055613458 * ch.c1 - 0.0638541728 * ch.c2;
    const s_ = ch.c0 - 0.0894841775 * ch.c1 - 1.2914855480 * ch.c2;

    const l_lin = l_ * l_ * l_;
    const m_lin = m_ * m_ * m_;
    const s_lin = s_ * s_ * s_;

    const lr = 4.0767416621 * l_lin - 3.3077115913 * m_lin + 0.2309699292 * s_lin;
    const lg = -1.2684380046 * l_lin + 2.6097574011 * m_lin - 0.3413193965 * s_lin;
    const lb = -0.0041960863 * l_lin - 0.7034186147 * m_lin + 1.7076147010 * s_lin;

    return ColorF32{
        r: linearToSrgbChannel(lr),
        g: linearToSrgbChannel(lg),
        b: linearToSrgbChannel(lb),
        a: ch.alpha,
    };
}

/// Converts sRGB to Oklch `(L, C, H_deg)`. Marks hue missing when chroma is achromatic.
fn sg_srgbToOklch(c: ColorF32): ColorChannels3 {
    const lab = sg_srgbToOklab(c);
    const chroma = sg_hypotF32(lab.c1, lab.c2);
    let hue_deg: f32 = 0.0;
    let missing = false;
    if (chroma < 1.0e-5) {
        missing = true;
    } else {
        const b64: f64 = @floatCast(lab.c2);
        const a64: f64 = @floatCast(lab.c1);
        let deg: f64 = std.math.atan2(b64, a64) * (180.0 / F64_PI);
        if (deg < 0.0) {
            deg += 360.0;
        }
        const deg32: f32 = @floatCast(deg);
        hue_deg = deg32;
    }
    return ColorChannels3{
        c0: lab.c0,
        c1: chroma,
        c2: hue_deg,
        alpha: c.a,
        hue_missing: missing,
    };
}

/// Converts Oklch `(L, C, H_deg)` back to sRGB `ColorF32`.
fn sg_oklchToSrgb(ch: ColorChannels3): ColorF32 {
    const h_rad: f64 = @floatCast(ch.c2 * (F32_PI / 180.0));
    const c64: f64 = @floatCast(ch.c1);
    const a_val: f32 = @floatCast(c64 * std.math.cos(h_rad));
    const b_val: f32 = @floatCast(c64 * std.math.sin(h_rad));
    return sg_oklabToSrgb(ColorChannels3{
        c0: ch.c0,
        c1: a_val,
        c2: b_val,
        alpha: ch.alpha,
        hue_missing: false,
    });
}

/// Converts sRGB to CIE Lab (D50) via sRGB-linear -> XYZ D65 -> Bradford D50 -> Lab.
fn sg_srgbToLab(c: ColorF32): ColorChannels3 {
    const lr = srgbToLinearChannel(c.r);
    const lg = srgbToLinearChannel(c.g);
    const lb = srgbToLinearChannel(c.b);

    // sRGB-linear -> XYZ D65
    const x65 = 0.4123907993 * lr + 0.3575843394 * lg + 0.1804807884 * lb;
    const y65 = 0.2126390059 * lr + 0.7151686788 * lg + 0.0721923154 * lb;
    const z65 = 0.0193308187 * lr + 0.1191947798 * lg + 0.9505321522 * lb;

    // Bradford chromatic adaptation D65 -> D50
    const x50 = 1.0479298208 * x65 + 0.0229467933 * y65 - 0.0501922295 * z65;
    const y50 = 0.0296278157 * x65 + 0.9904344846 * y65 - 0.0170738250 * z65;
    const z50 = -0.0092430582 * x65 + 0.0150551449 * y65 + 0.7518742899 * z65;

    // D50 reference white
    const xr = x50 / 0.96422;
    const yr = y50 / 1.00000;
    const zr = z50 / 0.82521;

    const eps: f32 = 216.0 / 24389.0;
    const kappa: f32 = 24389.0 / 27.0;
    const fx = if (xr > eps) sg_cbrtF32(xr) else (kappa * xr + 16.0) / 116.0;
    const fy = if (yr > eps) sg_cbrtF32(yr) else (kappa * yr + 16.0) / 116.0;
    const fz = if (zr > eps) sg_cbrtF32(zr) else (kappa * zr + 16.0) / 116.0;

    return ColorChannels3{
        c0: 116.0 * fy - 16.0,
        c1: 500.0 * (fx - fy),
        c2: 200.0 * (fy - fz),
        alpha: c.a,
        hue_missing: false,
    };
}

/// Converts CIE Lab (D50) back to sRGB `ColorF32`.
fn sg_labToSrgb(ch: ColorChannels3): ColorF32 {
    const eps: f32 = 216.0 / 24389.0;
    const kappa: f32 = 24389.0 / 27.0;

    const fy = (ch.c0 + 16.0) / 116.0;
    const fx = ch.c1 / 500.0 + fy;
    const fz = fy - ch.c2 / 200.0;

    const fx3 = fx * fx * fx;
    const fz3 = fz * fz * fz;

    const xr = if (fx3 > eps) fx3 else (116.0 * fx - 16.0) / kappa;
    const yr = if (ch.c0 > kappa * eps) fy * fy * fy else ch.c0 / kappa;
    const zr = if (fz3 > eps) fz3 else (116.0 * fz - 16.0) / kappa;

    const x50 = xr * 0.96422;
    const y50 = yr * 1.00000;
    const z50 = zr * 0.82521;

    // Bradford D50 -> D65
    const x65 = 0.9554734527 * x50 - 0.0230985369 * y50 + 0.0632593087 * z50;
    const y65 = -0.0283697069 * x50 + 1.0099954580 * y50 + 0.0210413990 * z50;
    const z65 = 0.0123140017 * x50 - 0.0205076964 * y50 + 1.3303659366 * z50;

    // XYZ D65 -> sRGB-linear
    const lr = 3.2409699419 * x65 - 1.5373831776 * y65 - 0.4986107603 * z65;
    const lg = -0.9692436363 * x65 + 1.8759675015 * y65 + 0.0415550574 * z65;
    const lb = 0.0556300797 * x65 - 0.2039769589 * y65 + 1.0569715142 * z65;

    return ColorF32{
        r: linearToSrgbChannel(lr),
        g: linearToSrgbChannel(lg),
        b: linearToSrgbChannel(lb),
        a: ch.alpha,
    };
}

/// Converts sRGB to CIE Lch `(L, C, H_deg)`.
fn sg_srgbToLch(c: ColorF32): ColorChannels3 {
    const lab = sg_srgbToLab(c);
    const chroma = sg_hypotF32(lab.c1, lab.c2);
    let hue_deg: f32 = 0.0;
    let missing = false;
    if (chroma < 1.0e-4) {
        missing = true;
    } else {
        const b64: f64 = @floatCast(lab.c2);
        const a64: f64 = @floatCast(lab.c1);
        let deg: f64 = std.math.atan2(b64, a64) * (180.0 / F64_PI);
        if (deg < 0.0) {
            deg += 360.0;
        }
        const deg32: f32 = @floatCast(deg);
        hue_deg = deg32;
    }
    return ColorChannels3{
        c0: lab.c0,
        c1: chroma,
        c2: hue_deg,
        alpha: c.a,
        hue_missing: missing,
    };
}

/// Converts CIE Lch `(L, C, H_deg)` back to sRGB.
fn sg_lchToSrgb(ch: ColorChannels3): ColorF32 {
    const h_rad: f64 = @floatCast(ch.c2 * (F32_PI / 180.0));
    const c64: f64 = @floatCast(ch.c1);
    const a_val: f32 = @floatCast(c64 * std.math.cos(h_rad));
    const b_val: f32 = @floatCast(c64 * std.math.sin(h_rad));
    return sg_labToSrgb(ColorChannels3{
        c0: ch.c0,
        c1: a_val,
        c2: b_val,
        alpha: ch.alpha,
        hue_missing: false,
    });
}

/// Converts sRGB to HSL `(H_deg [0, 360), S [0, 1], L [0, 1])`.
fn sg_srgbToHsl(c: ColorF32): ColorChannels3 {
    const max_c = sg_maxF32(sg_maxF32(c.r, c.g), c.b);
    const min_c = sg_minF32(sg_minF32(c.r, c.g), c.b);
    const delta = max_c - min_c;
    const l_val = (max_c + min_c) * 0.5;

    if (delta <= 1.0e-6) {
        return ColorChannels3{
            c0: 0.0,
            c1: 0.0,
            c2: l_val,
            alpha: c.a,
            hue_missing: true,
        };
    }

    const denom = 1.0 - sg_absF32(2.0 * l_val - 1.0);
    const s_val = if (denom > 1.0e-6) sg_clamp01(delta / denom) else 0.0;

    let h_deg: f32 = 0.0;
    if (max_c == c.r) {
        h_deg = 60.0 * ((c.g - c.b) / delta);
        if (c.g < c.b) {
            h_deg += 360.0;
        }
    } else if (max_c == c.g) {
        h_deg = 60.0 * ((c.b - c.r) / delta + 2.0);
    } else {
        h_deg = 60.0 * ((c.r - c.g) / delta + 4.0);
    }
    return ColorChannels3{
        c0: sg_wrapHue360(h_deg),
        c1: s_val,
        c2: l_val,
        alpha: c.a,
        hue_missing: false,
    };
}

/// Converts HSL `(H_deg, S [0, 1], L [0, 1])` back to sRGB.
fn sg_hslToSrgb(ch: ColorChannels3): ColorF32 {
    const h = sg_wrapHue360(ch.c0);
    const s = sg_clamp01(ch.c1);
    const l_val = sg_clamp01(ch.c2);

    const c_val = (1.0 - sg_absF32(2.0 * l_val - 1.0)) * s;
    const h_prime = h / 60.0;
    const rem = h_prime - 2.0 * std.math.floor(h_prime * 0.5);
    const x_val = c_val * (1.0 - sg_absF32(rem - 1.0));
    const m_val = l_val - c_val * 0.5;

    let r1: f32 = 0.0;
    let g1: f32 = 0.0;
    let b1: f32 = 0.0;
    if (h < 60.0) {
        r1 = c_val;
        g1 = x_val;
    } else if (h < 120.0) {
        r1 = x_val;
        g1 = c_val;
    } else if (h < 180.0) {
        g1 = c_val;
        b1 = x_val;
    } else if (h < 240.0) {
        g1 = x_val;
        b1 = c_val;
    } else if (h < 300.0) {
        r1 = x_val;
        b1 = c_val;
    } else {
        r1 = c_val;
        b1 = x_val;
    }
    return ColorF32{
        r: r1 + m_val,
        g: g1 + m_val,
        b: b1 + m_val,
        a: ch.alpha,
    };
}

/// Converts sRGB to HWB `(H_deg [0, 360), W [0, 1], B [0, 1])`.
fn sg_srgbToHwb(c: ColorF32): ColorChannels3 {
    const hsl = sg_srgbToHsl(c);
    const w_val = sg_minF32(sg_minF32(c.r, c.g), c.b);
    const b_val = 1.0 - sg_maxF32(sg_maxF32(c.r, c.g), c.b);
    return ColorChannels3{
        c0: hsl.c0,
        c1: w_val,
        c2: b_val,
        alpha: c.a,
        hue_missing: hsl.hue_missing || (w_val + b_val >= 1.0 - 1.0e-5),
    };
}

/// Converts HWB `(H_deg, W [0, 1], B [0, 1])` back to sRGB per CSS Color 4.
fn sg_hwbToSrgb(ch: ColorChannels3): ColorF32 {
    const w = sg_maxF32(ch.c1, 0.0);
    const b = sg_maxF32(ch.c2, 0.0);
    if (w + b >= 1.0) {
        const gray = w / (w + b);
        return ColorF32{ r: gray, g: gray, b: gray, a: ch.alpha };
    }
    const pure = sg_hslToSrgb(ColorChannels3{
        c0: ch.c0,
        c1: 1.0,
        c2: 0.5,
        alpha: ch.alpha,
        hue_missing: false,
    });
    const scale = 1.0 - w - b;
    return ColorF32{
        r: pure.r * scale + w,
        g: pure.g * scale + w,
        b: pure.b * scale + w,
        a: ch.alpha,
    };
}

fn sg_wrapHue360(h: f32): f32 {
    let v = h - 360.0 * std.math.floor(h / 360.0);
    if (v < 0.0) {
        v += 360.0;
    }
    if (v >= 360.0) {
        v -= 360.0;
    }
    return v;
}

/// Interpolates two hue angles in degrees `[0, 360)` using CSS Color 4
/// `shorter`, `longer`, `increasing`, or `decreasing` hue interpolation.
pub fn interpolateHue(h1_raw: f32, h2_raw: f32, t: f32, method: HueInterpolationMethod): f32 {
    let h1 = sg_wrapHue360(h1_raw);
    let h2 = sg_wrapHue360(h2_raw);
    const diff = h2 - h1;

    switch (method) {
        .Shorter, .Specified => {
            if (diff > 180.0) {
                h1 += 360.0;
            } else if (diff < -180.0) {
                h2 += 360.0;
            }
        },
        .Longer => {
            if (diff > 0.0 && diff < 180.0) {
                h1 += 360.0;
            } else if (diff > -180.0 && diff <= 0.0) {
                h2 += 360.0;
            }
        },
        .Increasing => {
            if (h2 < h1) {
                h2 += 360.0;
            }
        },
        .Decreasing => {
            if (h1 < h2) {
                h1 += 360.0;
            }
        },
    }
    return sg_wrapHue360(h1 + (h2 - h1) * t);
}

fn sg_lerpPremulChannel(v1: f32, a1: f32, v2: f32, a2: f32, t: f32, out_a: f32): f32 {
    if (out_a <= 1.0e-6) {
        return v1 + (v2 - v1) * t;
    }
    const p1 = v1 * a1;
    const p2 = v2 * a2;
    return (p1 + (p2 - p1) * t) / out_a;
}

fn sg_resolvePolarHue(h1: f32, missing1: bool, h2: f32, missing2: bool, t: f32, method: HueInterpolationMethod): f32 {
    if (missing1 && missing2) {
        return 0.0;
    }
    if (missing1) {
        return sg_wrapHue360(h2);
    }
    if (missing2) {
        return sg_wrapHue360(h1);
    }
    return interpolateHue(h1, h2, t, method);
}

/// Interpolates two `stylo.RgbaColor` values at parameter `t` in `[0, 1]` using CSS Color 4
/// premultiplied alpha interpolation in the specified `ColorSpaceKind` and `HueInterpolationMethod`.
pub fn interpolateGradientColor(
    c1: stylo.RgbaColor,
    c2: stylo.RgbaColor,
    t_raw: f32,
    space: ColorSpaceKind,
    hue_method: HueInterpolationMethod,
): stylo.RgbaColor {
    const t = sg_clamp01(t_raw);
    if (t <= 0.0) {
        return c1;
    }
    if (t >= 1.0) {
        return c2;
    }

    const f1 = ColorF32.fromRgba(c1);
    const f2 = ColorF32.fromRgba(c2);
    const out_a = sg_clamp01(f1.a + (f2.a - f1.a) * t);

    switch (space) {
        .Srgb => {
            const out = ColorF32{
                r: sg_lerpPremulChannel(f1.r, f1.a, f2.r, f2.a, t, out_a),
                g: sg_lerpPremulChannel(f1.g, f1.a, f2.g, f2.a, t, out_a),
                b: sg_lerpPremulChannel(f1.b, f1.a, f2.b, f2.a, t, out_a),
                a: out_a,
            };
            return out.toRgba();
        },
        .SrgbLinear, .DisplayP3, .DisplayP3Linear, .A98Rgb, .ProphotoRgb, .Rec2020, .XyzD50, .XyzD65 => {
            const r1 = srgbToLinearChannel(f1.r);
            const g1 = srgbToLinearChannel(f1.g);
            const b1 = srgbToLinearChannel(f1.b);
            const r2 = srgbToLinearChannel(f2.r);
            const g2 = srgbToLinearChannel(f2.g);
            const b2 = srgbToLinearChannel(f2.b);
            const out = ColorF32{
                r: linearToSrgbChannel(sg_lerpPremulChannel(r1, f1.a, r2, f2.a, t, out_a)),
                g: linearToSrgbChannel(sg_lerpPremulChannel(g1, f1.a, g2, f2.a, t, out_a)),
                b: linearToSrgbChannel(sg_lerpPremulChannel(b1, f1.a, b2, f2.a, t, out_a)),
                a: out_a,
            };
            return out.toRgba();
        },
        .Oklab => {
            const ch1 = sg_srgbToOklab(f1);
            const ch2 = sg_srgbToOklab(f2);
            const mixed = ColorChannels3{
                c0: sg_lerpPremulChannel(ch1.c0, f1.a, ch2.c0, f2.a, t, out_a),
                c1: sg_lerpPremulChannel(ch1.c1, f1.a, ch2.c1, f2.a, t, out_a),
                c2: sg_lerpPremulChannel(ch1.c2, f1.a, ch2.c2, f2.a, t, out_a),
                alpha: out_a,
                hue_missing: false,
            };
            return sg_oklabToSrgb(mixed).toRgba();
        },
        .Oklch => {
            const ch1 = sg_srgbToOklch(f1);
            const ch2 = sg_srgbToOklch(f2);
            const mixed = ColorChannels3{
                c0: sg_lerpPremulChannel(ch1.c0, f1.a, ch2.c0, f2.a, t, out_a),
                c1: sg_lerpPremulChannel(ch1.c1, f1.a, ch2.c1, f2.a, t, out_a),
                c2: sg_resolvePolarHue(ch1.c2, ch1.hue_missing, ch2.c2, ch2.hue_missing, t, hue_method),
                alpha: out_a,
                hue_missing: false,
            };
            return sg_oklchToSrgb(mixed).toRgba();
        },
        .Lab => {
            const ch1 = sg_srgbToLab(f1);
            const ch2 = sg_srgbToLab(f2);
            const mixed = ColorChannels3{
                c0: sg_lerpPremulChannel(ch1.c0, f1.a, ch2.c0, f2.a, t, out_a),
                c1: sg_lerpPremulChannel(ch1.c1, f1.a, ch2.c1, f2.a, t, out_a),
                c2: sg_lerpPremulChannel(ch1.c2, f1.a, ch2.c2, f2.a, t, out_a),
                alpha: out_a,
                hue_missing: false,
            };
            return sg_labToSrgb(mixed).toRgba();
        },
        .Lch => {
            const ch1 = sg_srgbToLch(f1);
            const ch2 = sg_srgbToLch(f2);
            const mixed = ColorChannels3{
                c0: sg_lerpPremulChannel(ch1.c0, f1.a, ch2.c0, f2.a, t, out_a),
                c1: sg_lerpPremulChannel(ch1.c1, f1.a, ch2.c1, f2.a, t, out_a),
                c2: sg_resolvePolarHue(ch1.c2, ch1.hue_missing, ch2.c2, ch2.hue_missing, t, hue_method),
                alpha: out_a,
                hue_missing: false,
            };
            return sg_lchToSrgb(mixed).toRgba();
        },
        .Hsl => {
            const ch1 = sg_srgbToHsl(f1);
            const ch2 = sg_srgbToHsl(f2);
            const mixed = ColorChannels3{
                c0: sg_resolvePolarHue(ch1.c0, ch1.hue_missing, ch2.c0, ch2.hue_missing, t, hue_method),
                c1: sg_lerpPremulChannel(ch1.c1, f1.a, ch2.c1, f2.a, t, out_a),
                c2: sg_lerpPremulChannel(ch1.c2, f1.a, ch2.c2, f2.a, t, out_a),
                alpha: out_a,
                hue_missing: false,
            };
            return sg_hslToSrgb(mixed).toRgba();
        },
        .Hwb => {
            const ch1 = sg_srgbToHwb(f1);
            const ch2 = sg_srgbToHwb(f2);
            const mixed = ColorChannels3{
                c0: sg_resolvePolarHue(ch1.c0, ch1.hue_missing, ch2.c0, ch2.hue_missing, t, hue_method),
                c1: sg_lerpPremulChannel(ch1.c1, f1.a, ch2.c1, f2.a, t, out_a),
                c2: sg_lerpPremulChannel(ch1.c2, f1.a, ch2.c2, f2.a, t, out_a),
                alpha: out_a,
                hue_missing: false,
            };
            return sg_hwbToSrgb(mixed).toRgba();
        },
    }
}

// ============================================================================
// CSS Images 4 Stop Resolution, Hint Expansion & Normalization
// (1:1 port of _ref/moli/moli-layout/src/gradient/stops.rs & interpolation.rs)
// ============================================================================

/// Discriminant for a raw CSS gradient item: color stop vs. color interpolation hint.
pub enum RawColorStopKind: u8 {
    ColorStop = 0,
    InterpolationHint = 1,
}

/// Unit of a raw gradient stop offset before axis-length resolution.
pub enum RawStopOffsetKind: u8 {
    None = 0,
    Px = 1,
    Percent = 2,
    AngleRad = 3,
}

/// Raw parsed CSS color stop or interpolation hint. Supports CSS Images 4
/// double-position color stops (e.g. `red 20% 40%`).
pub struct RawColorStop {
    kind: RawColorStopKind = .ColorStop,
    color: stylo.RgbaColor = TRANSPARENT_RGBA,
    offset_kind: RawStopOffsetKind = .None,
    /// Value in CSS px (`Px`), `[0.0, 1.0]` ratio (`Percent`), or radians (`AngleRad`).
    offset_value: f32 = 0.0,
    has_second_offset: bool = false,
    second_offset_kind: RawStopOffsetKind = .None,
    second_offset_value: f32 = 0.0,

    static fn simple(color: stylo.RgbaColor): RawColorStop {
        return RawColorStop{
            kind: .ColorStop,
            color: color,
            offset_kind: .None,
            offset_value: 0.0,
        };
    }

    static fn atPercent(color: stylo.RgbaColor, ratio: f32): RawColorStop {
        return RawColorStop{
            kind: .ColorStop,
            color: color,
            offset_kind: .Percent,
            offset_value: ratio,
        };
    }

    static fn atPx(color: stylo.RgbaColor, px: f32): RawColorStop {
        return RawColorStop{
            kind: .ColorStop,
            color: color,
            offset_kind: .Px,
            offset_value: px,
        };
    }

    static fn atAngleRad(color: stylo.RgbaColor, rad: f32): RawColorStop {
        return RawColorStop{
            kind: .ColorStop,
            color: color,
            offset_kind: .AngleRad,
            offset_value: rad,
        };
    }

    static fn hintPercent(ratio: f32): RawColorStop {
        return RawColorStop{
            kind: .InterpolationHint,
            color: TRANSPARENT_RGBA,
            offset_kind: .Percent,
            offset_value: ratio,
        };
    }

    static fn hintPx(px: f32): RawColorStop {
        return RawColorStop{
            kind: .InterpolationHint,
            color: TRANSPARENT_RGBA,
            offset_kind: .Px,
            offset_value: px,
        };
    }
}

/// Resolved gradient stop with normalized offset and concrete RGBA color.
pub struct ResolvedColorStop {
    offset: f32 = 0.0,
    color: stylo.RgbaColor = TRANSPARENT_RGBA,
}

/// Result of resolving, hint-expanding, and normalizing CSS gradient stops.
pub struct ResolvedStopsResult {
    stops: ManagedVec<ResolvedColorStop> = ManagedVec<ResolvedColorStop>.init(std.heap.page_allocator),
    first_offset: f32 = 0.0,
    last_offset: f32 = 1.0,
    normalized: bool = false,

    fn deinit(*_, allocator: std.mem.Allocator) {
        * = allocator;
        _.stops.deinit();
    }
}

/// Internal positioned stop item during Blink/Moli stop fixup.
struct PositionedStopItem {
    offset: f32? = null,
    color: stylo.RgbaColor? = null,
}

fn sg_resolveRawOffset(kind: RawStopOffsetKind, value: f32, axis_len: f32): f32? {
    switch (kind) {
        .None => return null,
        .Percent => return sg_finiteOrZero(value),
        .Px => {
            if (axis_len <= F32_EPSILON) {
                return 0.0;
            }
            return sg_finiteOrZero(value / axis_len);
        },
        .AngleRad => {
            return sg_finiteOrZero(value / F32_TAU);
        },
    }
}

fn sg_appendSolidStops(
    allocator: std.mem.Allocator,
    out: *ManagedVec<ResolvedColorStop>,
    color: stylo.RgbaColor,
)! {
    * = allocator;
    out.push(ResolvedColorStop{ offset: 0.0, color: color })?;
    out.push(ResolvedColorStop{ offset: 1.0, color: color })?;
}

/// 1:1 port of `append_interpolation_hint_stops` from `moli-layout/src/gradient/stops.rs` L136-199.
/// Expands a CSS color transition hint between `left` and `right` into 9 intermediate stops
/// matching Blink's `CSSGradientValue::NormalizeAndAddStops` power-curve sampling.
fn sg_appendInterpolationHintStops(
    allocator: std.mem.Allocator,
    stops: *ManagedVec<ResolvedColorStop>,
    left: ResolvedColorStop,
    right: ResolvedColorStop,
    hint_offset: f32,
    space: ColorSpaceKind,
    hue_method: HueInterpolationMethod,
)! {
    const left_distance = hint_offset - left.offset;
    const right_distance = right.offset - hint_offset;
    const total_distance = right.offset - left.offset;
    if (sg_nearlyEqual(left_distance, right_distance)) {
        return;
    }
    if (sg_nearlyEqual(left_distance, 0.0)) {
        stops.push(ResolvedColorStop{
            offset: hint_offset,
            color: right.color,
        })?;
        return;
    }
    if (sg_nearlyEqual(right_distance, 0.0)) {
        stops.push(ResolvedColorStop{
            offset: hint_offset,
            color: left.color,
        })?;
        return;
    }
    if (total_distance <= 0.0) {
        return;
    }

    let offsets: [9]f32 = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0];
    if (left_distance > right_distance) {
        let idx: usize = 0;
        while (idx < 7) : (idx += 1) {
            const idx_f: f32 = @floatFromInt(idx);
            offsets[idx] = left.offset + left_distance * (7.0 + idx_f) / 13.0;
        }
        offsets[7] = hint_offset + right_distance / 3.0;
        offsets[8] = hint_offset + right_distance * 2.0 / 3.0;
    } else {
        offsets[0] = left.offset + left_distance / 3.0;
        offsets[1] = left.offset + left_distance * 2.0 / 3.0;
        let idx: usize = 0;
        while (idx < 7) : (idx += 1) {
            const idx_f: f32 = @floatFromInt(idx);
            offsets[idx + 2] = hint_offset + right_distance * idx_f / 13.0;
        }
    }

    const hint_rel: f64 = @floatCast(left_distance / total_distance);
    const exponent: f64 = std.math.log(f64, std.math.e, 0.5) / std.math.log(f64, std.math.e, hint_rel);

    let i: usize = 0;
    while (i < 9) : (i += 1) {
        const off = offsets[i];
        const point_rel: f64 = @floatCast((off - left.offset) / total_distance);
        const weight64: f64 = std.math.pow(f64, point_rel, exponent);
        const weight: f32 = @floatCast(weight64);
        if (sg_isFiniteF32(weight)) {
            stops.push(ResolvedColorStop{
                offset: off,
                color: interpolateGradientColor(left.color, right.color, sg_clamp01(weight), space, hue_method),
            })?;
        }
    }
}

/// 1:1 port of `stops_require_normalization` from `moli-layout/src/gradient/stops.rs` L201-205.
pub fn stopsRequireNormalization(stops: []const ResolvedColorStop, is_repeating: bool): bool {
    if (is_repeating) {
        return true;
    }
    if (stops.len == 0) {
        return false;
    }
    return stops[0].offset < 0.0 || stops[stops.len - 1].offset > 1.0;
}

/// 1:1 port of `clamp_negative_radial_offsets` from `moli-layout/src/gradient/stops.rs` L274-296.
pub fn clampNegativeRadialOffsets(
    stops: *[]ResolvedColorStop,
    space: ColorSpaceKind,
    hue_method: HueInterpolationMethod,
) {
    let last_negative_offset: f32 = 0.0;
    let idx: usize = 0;
    while (idx < stops.len) : (idx += 1) {
        const current_offset = stops[idx].offset;
        if (current_offset >= 0.0) {
            if (idx > 0 && last_negative_offset < 0.0) {
                const denom = current_offset - last_negative_offset;
                if (denom > F32_EPSILON) {
                    const ratio = sg_clamp01(-last_negative_offset / denom);
                    stops[idx - 1].color = interpolateGradientColor(
                        stops[idx - 1].color,
                        stops[idx].color,
                        ratio,
                        space,
                        hue_method,
                    );
                }
            }
            break;
        }
        stops[idx].offset = 0.0;
        last_negative_offset = current_offset;
    }
}

/// 1:1 port of `color_at_offset` from `moli-layout/src/gradient/stops.rs` L330-373.
pub fn colorAtOffset(
    stops: []const ResolvedColorStop,
    offset: f32,
    space: ColorSpaceKind,
    hue_method: HueInterpolationMethod,
): stylo.RgbaColor {
    if (stops.len == 0) {
        return TRANSPARENT_RGBA;
    }
    const first = stops[0];
    if (offset < first.offset) {
        return first.color;
    }
    const last = stops[stops.len - 1];
    if (offset > last.offset) {
        return last.color;
    }

    let right_index: usize = stops.len - 1;
    let idx: usize = 0;
    while (idx < stops.len) : (idx += 1) {
        if (stops[idx].offset >= offset) {
            right_index = idx;
            break;
        }
    }

    let equal_index = right_index;
    while (equal_index + 1 < stops.len && sg_nearlyEqual(stops[equal_index + 1].offset, offset)) : (equal_index += 1) {}
    if (sg_nearlyEqual(stops[equal_index].offset, offset)) {
        return stops[equal_index].color;
    }
    if (right_index == 0) {
        return stops[0].color;
    }

    const left = stops[right_index - 1];
    const right = stops[right_index];
    const span = right.offset - left.offset;
    if (span <= F32_EPSILON) {
        return right.color;
    }
    const ratio = sg_clamp01((offset - left.offset) / span);
    return interpolateGradientColor(left.color, right.color, ratio, space, hue_method);
}

/// 1:1 port of `clip_stops_to_unit_domain` from `moli-layout/src/gradient/stops.rs` L298-328.
/// Clips non-repeating conic stops into `[0.0, 1.0]` before applying the `from` angle.
pub fn clipStopsToUnitDomain(
    allocator: std.mem.Allocator,
    stops: []const ResolvedColorStop,
    space: ColorSpaceKind,
    hue_method: HueInterpolationMethod,
): ManagedVec<ResolvedColorStop>! {
    let clipped = ManagedVec<ResolvedColorStop>.init(allocator);
    if (stops.len == 0) {
        return clipped;
    }
    if (stops[0].offset >= 0.0 && stops[stops.len - 1].offset <= 1.0) {
        clipped.appendSlice(stops)?;
        return clipped;
    }

    clipped.push(ResolvedColorStop{
        offset: 0.0,
        color: colorAtOffset(stops, 0.0, space, hue_method),
    })?;
    let idx: usize = 0;
    while (idx < stops.len) : (idx += 1) {
        if (stops[idx].offset > 0.0 && stops[idx].offset < 1.0) {
            clipped.push(stops[idx])?;
        }
    }
    clipped.push(ResolvedColorStop{
        offset: 1.0,
        color: colorAtOffset(stops, 1.0, space, hue_method),
    })?;
    return clipped;
}

/// 1:1 port of `normalize_stops` from `moli-layout/src/gradient/stops.rs` L207-272.
pub fn normalizeStops(
    allocator: std.mem.Allocator,
    stops: []const ResolvedColorStop,
    required: bool,
    is_repeating: bool,
): ResolvedStopsResult! {
    const first_offset = if (stops.len > 0) stops[0].offset else 0.0;
    const last_offset = if (stops.len > 0) stops[stops.len - 1].offset else 1.0;

    if (!required) {
        let out_stops = ManagedVec<ResolvedColorStop>.init(allocator);
        if (stops.len > 0) {
            out_stops.appendSlice(stops)?;
        }
        return ResolvedStopsResult{
            stops: out_stops,
            first_offset: first_offset,
            last_offset: last_offset,
            normalized: false,
        };
    }

    const raw_span = last_offset - first_offset;
    const span = if (sg_isFiniteF32(raw_span)) sg_maxF32(raw_span, 0.0) else F32_MAX_FINITE;
    if (span < F32_EPSILON) {
        const first_color = if (stops.len > 0) stops[0].color else TRANSPARENT_RGBA;
        const last_color = if (stops.len > 0) stops[stops.len - 1].color else TRANSPARENT_RGBA;
        const clamped_offset = sg_clamp01(first_offset);
        let out_stops = ManagedVec<ResolvedColorStop>.init(allocator);
        if (is_repeating) {
            sg_appendSolidStops(allocator, *out_stops, last_color)?;
        } else {
            out_stops.push(ResolvedColorStop{ offset: clamped_offset, color: first_color })?;
            out_stops.push(ResolvedColorStop{ offset: clamped_offset, color: last_color })?;
        }
        return ResolvedStopsResult{
            stops: out_stops,
            first_offset: first_offset,
            last_offset: last_offset,
            normalized: false,
        };
    }

    let out_stops = ManagedVec<ResolvedColorStop>.init(allocator);
    let idx: usize = 0;
    while (idx < stops.len) : (idx += 1) {
        const norm_off = sg_clamp01((stops[idx].offset - first_offset) / span);
        out_stops.push(ResolvedColorStop{
            offset: norm_off,
            color: stops[idx].color,
        })?;
    }
    return ResolvedStopsResult{
        stops: out_stops,
        first_offset: first_offset,
        last_offset: last_offset,
        normalized: true,
    };
}

/// Resolves raw CSS color stops into absolute/un-normalized stops following CSS Images 4:
///   1. Expand double-position color stops (`color pos1 pos2` -> two stops).
///   2. Default first stop to `0.0` and last stop to `1.0`.
///   3. Clamp specified offsets monotonically non-decreasing.
///   4. Linearly distribute consecutive unspecified stop offsets.
///   5. Expand color interpolation hints into 9 smooth intermediate stops.
pub fn resolveUnnormalizedStops(
    allocator: std.mem.Allocator,
    raw_stops: []const RawColorStop,
    axis_len: f32,
    space: ColorSpaceKind,
    hue_method: HueInterpolationMethod,
): ManagedVec<ResolvedColorStop>! {
    let positioned = ManagedVec<PositionedStopItem>.init(allocator);

    let i: usize = 0;
    while (i < raw_stops.len) : (i += 1) {
        const item = raw_stops[i];
        if (item.kind == .InterpolationHint) {
            const off = sg_resolveRawOffset(item.offset_kind, item.offset_value, axis_len);
            positioned.push(PositionedStopItem{
                offset: sg_finiteOrZero(off),
                color: null,
            })?;
        } else {
            const off1 = sg_resolveRawOffset(item.offset_kind, item.offset_value, axis_len);
            positioned.push(PositionedStopItem{
                offset: off1,
                color: item.color,
            })?;
            if (item.has_second_offset) {
                const off2 = sg_resolveRawOffset(item.second_offset_kind, item.second_offset_value, axis_len);
                positioned.push(PositionedStopItem{
                    offset: off2,
                    color: item.color,
                })?;
            }
        }
    }

    let stops = ManagedVec<ResolvedColorStop>.init(allocator);
    if (positioned.items.len == 0) {
        sg_appendSolidStops(allocator, *stops, TRANSPARENT_RGBA)?;
        return stops;
    }

    if (positioned.items[0].offset == null) {
        positioned.items[0].offset = 0.0;
    }
    const last_index = positioned.items.len - 1;
    if (positioned.items[last_index].offset == null) {
        positioned.items[last_index].offset = 1.0;
    }

    // Step 3: Monotonic non-decreasing clamping of all specified offsets.
    let previous_specified: f32 = positioned.items[0].offset ?? 0.0;
    i = 1;
    while (i < positioned.items.len) : (i += 1) {
        if (off := positioned.items[i].offset) {
            const clamped = sg_maxF32(off, previous_specified);
            positioned.items[i].offset = clamped;
            previous_specified = clamped;
        }
    }

    // Step 4: Evenly distribute consecutive unspecified stop offsets.
    let previous_index: usize = 0;
    while (previous_index < last_index) {
        let next_index: usize = last_index;
        let scan: usize = previous_index + 1;
        while (scan <= last_index) : (scan += 1) {
            if (positioned.items[scan].offset != null) {
                next_index = scan;
                break;
            }
        }
        const start_off = positioned.items[previous_index].offset ?? 0.0;
        const end_raw = positioned.items[next_index].offset ?? start_off;
        const end_off = sg_maxF32(end_raw, start_off);
        const span_f: f32 = @floatFromInt(next_index - previous_index);
        let fill: usize = previous_index + 1;
        while (fill < next_index) : (fill += 1) {
            const step_f: f32 = @floatFromInt(fill - previous_index);
            positioned.items[fill].offset = start_off + (end_off - start_off) * step_f / span_f;
        }
        previous_index = next_index;
    }

    // Step 5: Emit stops and expand color interpolation hints into 9 smooth stops.
    i = 0;
    while (i < positioned.items.len) : (i += 1) {
        const item = positioned.items[i];
        const off = item.offset ?? 0.0;
        if (col := item.color) {
            stops.push(ResolvedColorStop{ offset: off, color: col })?;
            continue;
        }
        if (stops.items.len == 0 || i + 1 >= positioned.items.len) {
            continue;
        }
        const left_stop = stops.items[stops.items.len - 1];
        const right_item = positioned.items[i + 1];
        if (right_col := right_item.color) {
            const right_stop = ResolvedColorStop{
                offset: right_item.offset ?? off,
                color: right_col,
            };
            sg_appendInterpolationHintStops(allocator, *stops, left_stop, right_stop, off, space, hue_method)?;
        }
    }

    if (stops.items.len == 0) {
        sg_appendSolidStops(allocator, *stops, TRANSPARENT_RGBA)?;
    } else if (stops.items.len == 1) {
        const only_color = stops.items[0].color;
        stops.clearRetainingCapacity();
        sg_appendSolidStops(allocator, *stops, only_color)?;
    }
    return stops;
}

/// Complete CSS Images 4 stop resolution + repeating/out-of-range normalization entry point
/// with explicit color space & hue interpolation method.
pub fn resolveGradientStopsWithSpace(
    allocator: std.mem.Allocator,
    raw_stops: []const RawColorStop,
    axis_len: f32,
    is_repeating: bool,
    space: ColorSpaceKind,
    hue_method: HueInterpolationMethod,
): ResolvedStopsResult! {
    let abs_stops = resolveUnnormalizedStops(allocator, raw_stops, axis_len, space, hue_method)?;
    defer abs_stops.deinit(allocator);
    const req = stopsRequireNormalization(abs_stops.items, is_repeating);
    return normalizeStops(allocator, abs_stops.items, req, is_repeating);
}

/// Standard CSS Images 4 stop resolution entry point (defaults to sRGB + shorter hue).
pub fn resolveGradientStops(
    allocator: std.mem.Allocator,
    raw_stops: []const RawColorStop,
    axis_len: f32,
    is_repeating: bool,
): ResolvedStopsResult! {
    return resolveGradientStopsWithSpace(allocator, raw_stops, axis_len, is_repeating, .Srgb, .Shorter);
}

/// 1:1 port of `sample_interpolation` from `moli-layout/src/gradient/interpolation.rs` L87-127.
/// Expands stops into bounded sRGB samples (16 steps per interval) for backends that cannot
/// natively interpolate in the requested color space.
pub fn sampleInterpolationStops(
    allocator: std.mem.Allocator,
    stops: []const ResolvedColorStop,
    space: ColorSpaceKind,
    hue_method: HueInterpolationMethod,
): ManagedVec<ResolvedColorStop>! {
    let sampled = ManagedVec<ResolvedColorStop>.init(allocator);
    if (stops.len == 0) {
        return sampled;
    }
    sampled.push(ResolvedColorStop{
        offset: sg_clamp01(stops[0].offset),
        color: stops[0].color,
    })?;

    let i: usize = 0;
    while (i + 1 < stops.len) : (i += 1) {
        const left = stops[i];
        const right = stops[i + 1];
        if (right.offset <= left.offset) {
            sampled.push(ResolvedColorStop{
                offset: sg_clamp01(right.offset),
                color: right.color,
            })?;
            continue;
        }
        let step: usize = 1;
        while (step <= UNSUPPORTED_INTERPOLATION_SAMPLE_STEPS) : (step += 1) {
            const step_f: f32 = @floatFromInt(step);
            const total_f: f32 = @floatFromInt(UNSUPPORTED_INTERPOLATION_SAMPLE_STEPS);
            const progress = step_f / total_f;
            const off = sg_clamp01(left.offset + (right.offset - left.offset) * progress);
            sampled.push(ResolvedColorStop{
                offset: off,
                color: interpolateGradientColor(left.color, right.color, progress, space, hue_method),
            })?;
        }
    }
    return sampled;
}

/// 1:1 port of `finalize_stops` from `moli-layout/src/gradient/interpolation.rs` L24-85.
/// Guarantees non-empty `[0, 1]` endpoint coverage for non-repeating gradients and expands
/// unsupported interpolation methods into sampled sRGB stops.
pub fn finalizeGradientStops(
    allocator: std.mem.Allocator,
    stops: []const ResolvedColorStop,
    spec: ColorInterpolationSpec,
    is_repeating: bool,
): ManagedVec<ResolvedColorStop>! {
    let out = ManagedVec<ResolvedColorStop>.init(allocator);
    if (spec.requiresSamplingFallback()) {
        out = sampleInterpolationStops(allocator, stops, spec.space, spec.hue)?;
    } else {
        let i: usize = 0;
        while (i < stops.len) : (i += 1) {
            out.push(ResolvedColorStop{
                offset: sg_clamp01(stops[i].offset),
                color: stops[i].color,
            })?;
        }
    }

    if (out.items.len == 0) {
        sg_appendSolidStops(allocator, *out, TRANSPARENT_RGBA)?;
        return out;
    }
    if (out.items.len == 1) {
        const c = out.items[0].color;
        out.clearRetainingCapacity();
        sg_appendSolidStops(allocator, *out, c)?;
        return out;
    }
    if (!is_repeating) {
        if (out.items[0].offset > 0.0) {
            const first_col = out.items[0].color;
            out.insert(0, ResolvedColorStop{ offset: 0.0, color: first_col })?;
        }
        const last_stop = out.items[out.items.len - 1];
        if (last_stop.offset < 1.0) {
            out.push(ResolvedColorStop{ offset: 1.0, color: last_stop.color })?;
        }
    }
    return out;
}

// ============================================================================
// ParsedGradient, ResolvedGradient, Project & Pixel Sampler
// (1:1 port of _ref/moli/moli-layout/src/gradient.rs + CSS string parser)
// ============================================================================

/// Parsed CSS gradient AST ready to be projected against any container `LayoutRect`.
pub struct ParsedGradient {
    kind: GradientKind = .Linear,
    color_space: ColorSpaceKind = .Srgb,
    hue_method: HueInterpolationMethod = .Shorter,
    linear_dir: LinearDirection = LinearDirection.toBottom(),
    radial_spec: RadialSpec = RadialSpec.defaultSpec(),
    conic_spec: ConicSpec = ConicSpec.defaultSpec(),
    raw_stops: ManagedVec<RawColorStop> = ManagedVec<RawColorStop>.init(std.heap.page_allocator),

    fn deinit(*_, allocator: std.mem.Allocator) {
        * = allocator;
        _.raw_stops.deinit();
    }

    fn isRepeating(): bool {
        return _.kind.isRepeating();
    }

    /// Projects this parsed gradient onto `rect` (1:1 port of `project_gradient`,
    /// `linear_gradient`, `radial_gradient`, and `conic_gradient` in `gradient.rs`).
    fn resolve(allocator: std.mem.Allocator, rect: lm.LayoutRect): ResolvedGradient?! {
        if (rect.width <= 0.0 || rect.height <= 0.0) {
            return null;
        }
        const repeating = _.kind.isRepeating();
        const spec = ColorInterpolationSpec{
            space: _.color_space,
            hue: _.hue_method,
        };

        if (_.kind.isLinear()) {
            const ep = _.linear_dir.computeEndpoints(rect.x, rect.y, rect.width, rect.height);
            let x0 = ep.x0;
            let y0 = ep.y0;
            let x1 = ep.x1;
            let y1 = ep.y1;

            let abs_stops = resolveUnnormalizedStops(
                allocator,
                _.raw_stops.items,
                ep.gradient_line_len,
                _.color_space,
                _.hue_method,
            )?;
            defer abs_stops.deinit(allocator);

            const req_norm = stopsRequireNormalization(abs_stops.items, repeating);
            let norm = normalizeStops(allocator, abs_stops.items, req_norm, repeating)?;
            defer norm.deinit(allocator);

            if (norm.normalized) {
                const dx = x1 - x0;
                const dy = y1 - y0;
                const orig_x0 = x0;
                const orig_y0 = y0;
                x0 = orig_x0 + dx * norm.first_offset;
                y0 = orig_y0 + dy * norm.first_offset;
                x1 = orig_x0 + dx * norm.last_offset;
                y1 = orig_y0 + dy * norm.last_offset;
            }

            let final_stops = finalizeGradientStops(allocator, norm.stops.items, spec, repeating)?;
            const final_len = sg_maxF32(sg_hypotF32(x1 - x0, y1 - y0), F32_EPSILON);
            return ResolvedGradient{
                kind: _.kind,
                extend: GradientExtend.fromRepeating(repeating),
                color_space: if (spec.requiresSamplingFallback()) .Srgb else _.color_space,
                hue_method: _.hue_method,
                x0: x0,
                y0: y0,
                x1: x1,
                y1: y1,
                gradient_line_len: final_len,
                stops: final_stops,
            };
        }

        if (_.kind.isRadial()) {
            const geom = _.radial_spec.computeGeometry(rect.x, rect.y, rect.width, rect.height);
            let abs_stops = resolveUnnormalizedStops(
                allocator,
                _.raw_stops.items,
                geom.rx,
                _.color_space,
                _.hue_method,
            )?;
            defer abs_stops.deinit(allocator);

            const req_norm = stopsRequireNormalization(abs_stops.items, repeating);
            if (req_norm && !repeating) {
                clampNegativeRadialOffsets(abs_stops.items, _.color_space, _.hue_method);
            }
            let norm = normalizeStops(allocator, abs_stops.items, req_norm, repeating)?;
            defer norm.deinit(allocator);

            let start_radius: f32 = 0.0;
            let end_radius: f32 = 1.0;
            if (norm.normalized) {
                start_radius = norm.first_offset;
                end_radius = norm.last_offset;
                if (repeating && start_radius < 0.0) {
                    const radius_span = end_radius - start_radius;
                    if (radius_span > F32_EPSILON) {
                        const shift = radius_span * std.math.ceil(-start_radius / radius_span);
                        start_radius += shift;
                        end_radius += shift;
                    }
                }
            } else if (req_norm && !repeating) {
                // Encode sharp transition without degenerate coincident radii (moli gradient.rs L286-306).
                const transition_radius = sg_maxF32(norm.first_offset, 0.0);
                if (transition_radius <= F32_EPSILON) {
                    if (norm.stops.items.len > 0) {
                        const last_col = norm.stops.items[norm.stops.items.len - 1].color;
                        norm.stops.clearRetainingCapacity();
                        sg_appendSolidStops(allocator, *norm.stops, last_col)?;
                    }
                } else {
                    end_radius = transition_radius;
                }
            }

            let final_stops = finalizeGradientStops(allocator, norm.stops.items, spec, repeating)?;
            const rx64: f64 = @floatCast(geom.rx);
            const ry64: f64 = @floatCast(geom.ry);
            const cx64: f64 = @floatCast(geom.cx);
            const cy64: f64 = @floatCast(geom.cy);
            const rad_m: [6]f32 = [geom.rx, 0.0, 0.0, geom.ry, geom.cx, geom.cy];
            return ResolvedGradient{
                kind: _.kind,
                extend: GradientExtend.fromRepeating(repeating),
                color_space: if (spec.requiresSamplingFallback()) .Srgb else _.color_space,
                hue_method: _.hue_method,
                cx: geom.cx,
                cy: geom.cy,
                rx: geom.rx,
                ry: geom.ry,
                start_radius: start_radius,
                end_radius: end_radius,
                transform: lm.LayoutTransform2D.fromMatrix(rad_m),
                stops: final_stops,
            };
        }

        // Conic / RepeatingConic (moli gradient.rs L327-381).
        const geom = _.conic_spec.computeGeometry(rect.x, rect.y, rect.width, rect.height);
        let abs_stops = resolveUnnormalizedStops(
            allocator,
            _.raw_stops.items,
            1.0,
            _.color_space,
            _.hue_method,
        )?;
        defer abs_stops.deinit(allocator);

        let start_angle_rad: f32 = 0.0;
        let end_angle_rad: f32 = F32_TAU;
        let final_stops = ManagedVec<ResolvedColorStop>.init(allocator);

        if (repeating) {
            let norm = normalizeStops(allocator, abs_stops.items, true, true)?;
            defer norm.deinit(allocator);
            if (norm.normalized) {
                start_angle_rad = F32_TAU * norm.first_offset;
                end_angle_rad = F32_TAU * norm.last_offset;
            }
            final_stops = finalizeGradientStops(allocator, norm.stops.items, spec, true)?;
        } else {
            let clipped = clipStopsToUnitDomain(allocator, abs_stops.items, _.color_space, _.hue_method)?;
            defer clipped.deinit(allocator);
            final_stops = finalizeGradientStops(allocator, clipped.items, spec, false)?;
        }

        const rot_angle: f64 = @floatCast(geom.from_angle_rad - F32_FRAC_PI_2);
        const cos_r = std.math.cos(rot_angle);
        const sin_r = std.math.sin(rot_angle);
        const cx64: f64 = @floatCast(geom.cx);
        const cy64: f64 = @floatCast(geom.cy);

        const cos_f32: f32 = @floatCast(cos_r);
        const sin_f32: f32 = @floatCast(sin_r);
        const con_m: [6]f32 = [cos_f32, sin_f32, -sin_f32, cos_f32, geom.cx, geom.cy];

        return ResolvedGradient{
            kind: _.kind,
            extend: GradientExtend.fromRepeating(repeating),
            color_space: if (spec.requiresSamplingFallback()) .Srgb else _.color_space,
            hue_method: _.hue_method,
            cx: geom.cx,
            cy: geom.cy,
            from_angle_rad: geom.from_angle_rad,
            start_angle_rad: start_angle_rad,
            end_angle_rad: end_angle_rad,
            transform: lm.LayoutTransform2D.fromMatrix(con_m),
            stops: final_stops,
        };
    }
}

/// Fully resolved gradient brush geometry + normalized `[0, 1]` stops ready for
/// GPU paint emission or CPU pixel sampling via `sampleGradientAt`.
pub struct ResolvedGradient {
    kind: GradientKind = .Linear,
    extend: GradientExtend = .Pad,
    color_space: ColorSpaceKind = .Srgb,
    hue_method: HueInterpolationMethod = .Shorter,

    // Linear geometry
    x0: f32 = 0.0,
    y0: f32 = 0.0,
    x1: f32 = 0.0,
    y1: f32 = 1.0,
    gradient_line_len: f32 = 1.0,

    // Radial / Conic geometry
    cx: f32 = 0.0,
    cy: f32 = 0.0,
    rx: f32 = 1.0,
    ry: f32 = 1.0,
    start_radius: f32 = 0.0,
    end_radius: f32 = 1.0,
    from_angle_rad: f32 = 0.0,
    start_angle_rad: f32 = 0.0,
    end_angle_rad: f32 = F32_TAU,
    transform: lm.LayoutTransform2D = lm.LayoutTransform2D.identity(),

    stops: ManagedVec<ResolvedColorStop> = ManagedVec<ResolvedColorStop>.init(std.heap.page_allocator),

    fn deinit(*_, allocator: std.mem.Allocator) {
        * = allocator;
        _.stops.deinit();
    }
}

fn sg_applyExtend(t: f32, extend: GradientExtend): f32 {
    switch (extend) {
        .Pad => return sg_clamp01(t),
        .Repeat => {
            let frac = t - std.math.floor(t);
            if (frac < 0.0) {
                frac += 1.0;
            }
            return sg_clamp01(frac);
        },
        .Reflect => {
            let period = t - 2.0 * std.math.floor(t * 0.5);
            if (period < 0.0) {
                period += 2.0;
            }
            if (period > 1.0) {
                return sg_clamp01(2.0 - period);
            }
            return sg_clamp01(period);
        },
    }
}

/// Evaluates a `ResolvedGradient` at pixel coordinate `(px, py)` and returns the
/// interpolated `stylo.RgbaColor`.
pub fn sampleGradientAt(grad: *const ResolvedGradient, px: f32, py: f32): stylo.RgbaColor {
    if (grad.stops.items.len == 0) {
        return TRANSPARENT_RGBA;
    }

    let raw_t: f32 = 0.0;
    if (grad.kind.isLinear()) {
        const dx = grad.x1 - grad.x0;
        const dy = grad.y1 - grad.y0;
        const len_sq = dx * dx + dy * dy;
        if (len_sq <= F32_EPSILON * F32_EPSILON) {
            return grad.stops.items[grad.stops.items.len - 1].color;
        }
        raw_t = ((px - grad.x0) * dx + (py - grad.y0) * dy) / len_sq;
    } else if (grad.kind.isRadial()) {
        const nx = (px - grad.cx) / sg_maxF32(grad.rx, F32_EPSILON);
        const ny = (py - grad.cy) / sg_maxF32(grad.ry, F32_EPSILON);
        const dist = sg_hypotF32(nx, ny);
        const span = grad.end_radius - grad.start_radius;
        if (sg_absF32(span) <= F32_EPSILON) {
            if (dist < grad.start_radius) {
                return grad.stops.items[0].color;
            }
            return grad.stops.items[grad.stops.items.len - 1].color;
        }
        raw_t = (dist - grad.start_radius) / span;
    } else {
        // CSS Conic gradient: 0deg is 12 o'clock (0, -1), increasing clockwise.
        const dy64: f64 = @floatCast(py - grad.cy);
        const dx64: f64 = @floatCast(px - grad.cx);
        const from_rad64: f64 = @floatCast(grad.from_angle_rad);
        let theta: f64 = std.math.atan2(dy64, dx64) + (F64_PI * 0.5) - from_rad64;
        theta = theta - F64_TAU * std.math.floor(theta / F64_TAU);
        if (theta < 0.0) {
            theta += F64_TAU;
        }
        const theta_f: f32 = @floatCast(theta);
        const span = grad.end_angle_rad - grad.start_angle_rad;
        if (sg_absF32(span) <= F32_EPSILON) {
            return grad.stops.items[grad.stops.items.len - 1].color;
        }
        raw_t = (theta_f - grad.start_angle_rad) / span;
    }

    const t = sg_applyExtend(raw_t, grad.extend);
    return colorAtOffset(grad.stops.items, t, grad.color_space, grad.hue_method);
}

// ============================================================================
// CSS Gradient & Color String Parser (`parseCssGradient`)
// ============================================================================

fn sg_hexNibble(ch: u8): u8? {
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return (ch - 'a') + 10;
    }
    if (ch >= 'A' && ch <= 'F') {
        return (ch - 'A') + 10;
    }
    return null;
}

fn sg_parseHexColor(s: []const u8): stylo.RgbaColor? {
    if (s.len < 4 || s[0] != '#') {
        return null;
    }
    const hex = s[1..s.len];
    if (hex.len == 3 || hex.len == 4) {
        const ro = sg_hexNibble(hex[0]);
        const go = sg_hexNibble(hex[1]);
        const bo = sg_hexNibble(hex[2]);
        if (ro == null || go == null || bo == null) {
            return null;
        }
        let a: u8 = 15;
        if (hex.len == 4) {
            if (av := sg_hexNibble(hex[3])) {
                a = av;
            } else {
                return null;
            }
        }
        const r = ro.?;
        const g = go.?;
        const b = bo.?;
        return stylo.RgbaColor{
            r: (r << 4) | r,
            g: (g << 4) | g,
            b: (b << 4) | b,
            a: (a << 4) | a,
        };
    }
    if (hex.len == 6 || hex.len == 8) {
        const r0 = sg_hexNibble(hex[0]);
        const r1 = sg_hexNibble(hex[1]);
        const g0 = sg_hexNibble(hex[2]);
        const g1 = sg_hexNibble(hex[3]);
        const b0 = sg_hexNibble(hex[4]);
        const b1 = sg_hexNibble(hex[5]);
        if (r0 == null || r1 == null || g0 == null || g1 == null || b0 == null || b1 == null) {
            return null;
        }
        let a: u8 = 255;
        if (hex.len == 8) {
            const a0 = sg_hexNibble(hex[6]);
            const a1 = sg_hexNibble(hex[7]);
            if (a0 == null || a1 == null) {
                return null;
            }
            a = (a0.? << 4) | a1.?;
        }
        return stylo.RgbaColor{
            r: (r0.? << 4) | r1.?,
            g: (g0.? << 4) | g1.?,
            b: (b0.? << 4) | b1.?,
            a: a,
        };
    }
    return null;
}

fn sg_parseNamedColor(name: []const u8, current_color: stylo.RgbaColor): stylo.RgbaColor? {
    if (sg_asciiEqlIgnoreCase(name, "transparent")) {
        return stylo.RgbaColor.rgba(0, 0, 0, 0);
    }
    if (sg_asciiEqlIgnoreCase(name, "currentcolor")) {
        return current_color;
    }
    if (sg_asciiEqlIgnoreCase(name, "black")) return stylo.RgbaColor.rgba(0, 0, 0, 255);
    if (sg_asciiEqlIgnoreCase(name, "white")) return stylo.RgbaColor.rgba(255, 255, 255, 255);
    if (sg_asciiEqlIgnoreCase(name, "red")) return stylo.RgbaColor.rgba(255, 0, 0, 255);
    if (sg_asciiEqlIgnoreCase(name, "green")) return stylo.RgbaColor.rgba(0, 128, 0, 255);
    if (sg_asciiEqlIgnoreCase(name, "lime")) return stylo.RgbaColor.rgba(0, 255, 0, 255);
    if (sg_asciiEqlIgnoreCase(name, "blue")) return stylo.RgbaColor.rgba(0, 0, 255, 255);
    if (sg_asciiEqlIgnoreCase(name, "yellow")) return stylo.RgbaColor.rgba(255, 255, 0, 255);
    if (sg_asciiEqlIgnoreCase(name, "cyan") || sg_asciiEqlIgnoreCase(name, "aqua")) return stylo.RgbaColor.rgba(0, 255, 255, 255);
    if (sg_asciiEqlIgnoreCase(name, "magenta") || sg_asciiEqlIgnoreCase(name, "fuchsia")) return stylo.RgbaColor.rgba(255, 0, 255, 255);
    if (sg_asciiEqlIgnoreCase(name, "gray") || sg_asciiEqlIgnoreCase(name, "grey")) return stylo.RgbaColor.rgba(128, 128, 128, 255);
    if (sg_asciiEqlIgnoreCase(name, "silver")) return stylo.RgbaColor.rgba(192, 192, 192, 255);
    if (sg_asciiEqlIgnoreCase(name, "maroon")) return stylo.RgbaColor.rgba(128, 0, 0, 255);
    if (sg_asciiEqlIgnoreCase(name, "olive")) return stylo.RgbaColor.rgba(128, 128, 0, 255);
    if (sg_asciiEqlIgnoreCase(name, "purple")) return stylo.RgbaColor.rgba(128, 0, 128, 255);
    if (sg_asciiEqlIgnoreCase(name, "teal")) return stylo.RgbaColor.rgba(0, 128, 128, 255);
    if (sg_asciiEqlIgnoreCase(name, "navy")) return stylo.RgbaColor.rgba(0, 0, 128, 255);
    if (sg_asciiEqlIgnoreCase(name, "orange")) return stylo.RgbaColor.rgba(255, 165, 0, 255);
    if (sg_asciiEqlIgnoreCase(name, "orangered")) return stylo.RgbaColor.rgba(255, 69, 0, 255);
    if (sg_asciiEqlIgnoreCase(name, "pink")) return stylo.RgbaColor.rgba(255, 192, 203, 255);
    if (sg_asciiEqlIgnoreCase(name, "hotpink")) return stylo.RgbaColor.rgba(255, 105, 180, 255);
    if (sg_asciiEqlIgnoreCase(name, "deeppink")) return stylo.RgbaColor.rgba(255, 20, 147, 255);
    if (sg_asciiEqlIgnoreCase(name, "rebeccapurple")) return stylo.RgbaColor.rgba(102, 51, 153, 255);
    if (sg_asciiEqlIgnoreCase(name, "indigo")) return stylo.RgbaColor.rgba(75, 0, 130, 255);
    if (sg_asciiEqlIgnoreCase(name, "violet")) return stylo.RgbaColor.rgba(238, 130, 238, 255);
    if (sg_asciiEqlIgnoreCase(name, "gold")) return stylo.RgbaColor.rgba(255, 215, 0, 255);
    if (sg_asciiEqlIgnoreCase(name, "coral")) return stylo.RgbaColor.rgba(255, 127, 80, 255);
    if (sg_asciiEqlIgnoreCase(name, "tomato")) return stylo.RgbaColor.rgba(255, 99, 71, 255);
    if (sg_asciiEqlIgnoreCase(name, "crimson")) return stylo.RgbaColor.rgba(220, 20, 60, 255);
    if (sg_asciiEqlIgnoreCase(name, "brown")) return stylo.RgbaColor.rgba(165, 42, 42, 255);
    if (sg_asciiEqlIgnoreCase(name, "chocolate")) return stylo.RgbaColor.rgba(210, 105, 30, 255);
    if (sg_asciiEqlIgnoreCase(name, "tan")) return stylo.RgbaColor.rgba(210, 180, 140, 255);
    if (sg_asciiEqlIgnoreCase(name, "beige")) return stylo.RgbaColor.rgba(245, 245, 220, 255);
    if (sg_asciiEqlIgnoreCase(name, "ivory")) return stylo.RgbaColor.rgba(255, 255, 240, 255);
    if (sg_asciiEqlIgnoreCase(name, "khaki")) return stylo.RgbaColor.rgba(240, 230, 140, 255);
    if (sg_asciiEqlIgnoreCase(name, "lavender")) return stylo.RgbaColor.rgba(230, 230, 250, 255);
    if (sg_asciiEqlIgnoreCase(name, "plum")) return stylo.RgbaColor.rgba(221, 160, 221, 255);
    if (sg_asciiEqlIgnoreCase(name, "orchid")) return stylo.RgbaColor.rgba(218, 112, 214, 255);
    if (sg_asciiEqlIgnoreCase(name, "salmon")) return stylo.RgbaColor.rgba(250, 128, 114, 255);
    if (sg_asciiEqlIgnoreCase(name, "skyblue")) return stylo.RgbaColor.rgba(135, 206, 235, 255);
    if (sg_asciiEqlIgnoreCase(name, "steelblue")) return stylo.RgbaColor.rgba(70, 130, 180, 255);
    if (sg_asciiEqlIgnoreCase(name, "royalblue")) return stylo.RgbaColor.rgba(65, 105, 225, 255);
    if (sg_asciiEqlIgnoreCase(name, "dodgerblue")) return stylo.RgbaColor.rgba(30, 144, 255, 255);
    if (sg_asciiEqlIgnoreCase(name, "cornflowerblue")) return stylo.RgbaColor.rgba(100, 149, 237, 255);
    if (sg_asciiEqlIgnoreCase(name, "deepskyblue")) return stylo.RgbaColor.rgba(0, 191, 255, 255);
    if (sg_asciiEqlIgnoreCase(name, "turquoise")) return stylo.RgbaColor.rgba(64, 224, 208, 255);
    if (sg_asciiEqlIgnoreCase(name, "seagreen")) return stylo.RgbaColor.rgba(46, 139, 87, 255);
    if (sg_asciiEqlIgnoreCase(name, "forestgreen")) return stylo.RgbaColor.rgba(34, 139, 34, 255);
    if (sg_asciiEqlIgnoreCase(name, "darkgreen")) return stylo.RgbaColor.rgba(0, 100, 0, 255);
    if (sg_asciiEqlIgnoreCase(name, "lightgreen")) return stylo.RgbaColor.rgba(144, 238, 144, 255);
    if (sg_asciiEqlIgnoreCase(name, "darkblue")) return stylo.RgbaColor.rgba(0, 0, 139, 255);
    if (sg_asciiEqlIgnoreCase(name, "lightblue")) return stylo.RgbaColor.rgba(173, 216, 230, 255);
    if (sg_asciiEqlIgnoreCase(name, "darkred")) return stylo.RgbaColor.rgba(139, 0, 0, 255);
    if (sg_asciiEqlIgnoreCase(name, "darkgray") || sg_asciiEqlIgnoreCase(name, "darkgrey")) return stylo.RgbaColor.rgba(169, 169, 169, 255);
    if (sg_asciiEqlIgnoreCase(name, "lightgray") || sg_asciiEqlIgnoreCase(name, "lightgrey")) return stylo.RgbaColor.rgba(211, 211, 211, 255);
    if (sg_asciiEqlIgnoreCase(name, "dimgray") || sg_asciiEqlIgnoreCase(name, "dimgrey")) return stylo.RgbaColor.rgba(105, 105, 105, 255);
    if (sg_asciiEqlIgnoreCase(name, "slategray") || sg_asciiEqlIgnoreCase(name, "slategrey")) return stylo.RgbaColor.rgba(112, 128, 144, 255);
    return null;
}

fn sg_splitFuncArgs(body: []const u8, out: *[4][]const u8): usize {
    let count: usize = 0;
    let pos: usize = 0;
    while (pos < body.len && count < 4) {
        while (pos < body.len && (sg_isWhitespace(body[pos]) || body[pos] == ',' || body[pos] == '/')) : (pos += 1) {}
        if (pos >= body.len) {
            break;
        }
        const start = pos;
        while (pos < body.len && !sg_isWhitespace(body[pos]) && body[pos] != ',' && body[pos] != '/') : (pos += 1) {}
        out[count] = body[start..pos];
        count += 1;
    }
    return count;
}

fn sg_parseAlphaToken(tok: []const u8): f32? {
    const t = sg_trimAscii(tok);
    if (t.len == 0) {
        return null;
    }
    if (t[t.len - 1] == '%') {
        if (v := sg_parseF32Prefix(t[0..t.len - 1])) {
            return sg_clamp01(v / 100.0);
        }
        return null;
    }
    if (v := sg_parseF32Prefix(t)) {
        return sg_clamp01(v);
    }
    return null;
}

fn sg_parseRgbChannel(tok: []const u8): f32? {
    const t = sg_trimAscii(tok);
    if (t.len == 0) {
        return null;
    }
    if (t[t.len - 1] == '%') {
        if (v := sg_parseF32Prefix(t[0..t.len - 1])) {
            return sg_clamp01(v / 100.0);
        }
        return null;
    }
    if (v := sg_parseF32Prefix(t)) {
        return sg_clamp01(v / 255.0);
    }
    return null;
}

fn sg_parseAngleRadians(tok: []const u8): f64? {
    const t = sg_trimAscii(tok);
    if (t.len == 0) {
        return null;
    }
    if (t.len >= 4 && sg_asciiEqlIgnoreCase(t[t.len - 4..t.len], "grad")) {
        if (v := sg_parseF32Prefix(t[0..t.len - 4])) {
            const v64: f64 = @floatCast(v);
            return v64 * (F64_PI / 200.0);
        }
        return null;
    }
    if (t.len >= 4 && sg_asciiEqlIgnoreCase(t[t.len - 4..t.len], "turn")) {
        if (v := sg_parseF32Prefix(t[0..t.len - 4])) {
            const v64: f64 = @floatCast(v);
            return v64 * F64_TAU;
        }
        return null;
    }
    if (t.len >= 3 && sg_asciiEqlIgnoreCase(t[t.len - 3..t.len], "deg")) {
        if (v := sg_parseF32Prefix(t[0..t.len - 3])) {
            const v64: f64 = @floatCast(v);
            return v64 * (F64_PI / 180.0);
        }
        return null;
    }
    if (t.len >= 3 && sg_asciiEqlIgnoreCase(t[t.len - 3..t.len], "rad")) {
        if (v := sg_parseF32Prefix(t[0..t.len - 3])) {
            const v64: f64 = @floatCast(v);
            return v64;
        }
        return null;
    }
    if (v := sg_parseF32Prefix(t)) {
        if (v == 0.0) {
            return 0.0;
        }
    }
    return null;
}

fn sg_parseHueDegrees(tok: []const u8): f32? {
    if (rad := sg_parseAngleRadians(tok)) {
        const deg: f32 = @floatCast(rad * (180.0 / F64_PI));
        return sg_wrapHue360(deg);
    }
    if (v := sg_parseF32Prefix(tok)) {
        return sg_wrapHue360(v);
    }
    return null;
}

/// Parses CSS colors used inside gradients: `#hex`, `rgb/rgba()`, `hsl/hsla()`,
/// `hwb()`, `oklab()`, `oklch()`, `transparent`, `currentcolor`, and named colors.
pub fn parseGradientColor(raw: []const u8, current_color: stylo.RgbaColor): stylo.RgbaColor? {
    const t = sg_trimAscii(raw);
    if (t.len == 0) {
        return null;
    }
    if (t[0] == '#') {
        return sg_parseHexColor(t);
    }
    if (t[t.len - 1] == ')') {
        if (sg_asciiHasPrefixIgnoreCase(t, "rgb(") || sg_asciiHasPrefixIgnoreCase(t, "rgba(")) {
            const open = if (t[3] == '(') @as(usize, 4) else @as(usize, 5);
            let args: [4][]const u8 = ["", "", "", ""];
            const n = sg_splitFuncArgs(t[open..t.len - 1], *args);
            if (n < 3) {
                return null;
            }
            const ro = sg_parseRgbChannel(args[0]);
            const go = sg_parseRgbChannel(args[1]);
            const bo = sg_parseRgbChannel(args[2]);
            if (ro == null || go == null || bo == null) {
                return null;
            }
            let a: f32 = 1.0;
            if (n >= 4) {
                if (av := sg_parseAlphaToken(args[3])) {
                    a = av;
                } else {
                    return null;
                }
            }
            const cf = ColorF32{ r: ro.?, g: go.?, b: bo.?, a: a };
            return cf.toRgba();
        }
        if (sg_asciiHasPrefixIgnoreCase(t, "hsl(") || sg_asciiHasPrefixIgnoreCase(t, "hsla(")) {
            const open = if (t[3] == '(') @as(usize, 4) else @as(usize, 5);
            let args: [4][]const u8 = ["", "", "", ""];
            const n = sg_splitFuncArgs(t[open..t.len - 1], *args);
            if (n < 3) {
                return null;
            }
            const ho = sg_parseHueDegrees(args[0]);
            const so = sg_parseAlphaToken(args[1]);
            const lo = sg_parseAlphaToken(args[2]);
            if (ho == null || so == null || lo == null) {
                return null;
            }
            let a: f32 = 1.0;
            if (n >= 4) {
                if (av := sg_parseAlphaToken(args[3])) {
                    a = av;
                } else {
                    return null;
                }
            }
            return sg_hslToSrgb(ColorChannels3{ c0: ho.?, c1: so.?, c2: lo.?, alpha: a }).toRgba();
        }
        if (sg_asciiHasPrefixIgnoreCase(t, "hwb(")) {
            let args: [4][]const u8 = ["", "", "", ""];
            const n = sg_splitFuncArgs(t[4..t.len - 1], *args);
            if (n < 3) {
                return null;
            }
            const ho = sg_parseHueDegrees(args[0]);
            const wo = sg_parseAlphaToken(args[1]);
            const bo = sg_parseAlphaToken(args[2]);
            if (ho == null || wo == null || bo == null) {
                return null;
            }
            let a: f32 = 1.0;
            if (n >= 4) {
                if (av := sg_parseAlphaToken(args[3])) {
                    a = av;
                } else {
                    return null;
                }
            }
            return sg_hwbToSrgb(ColorChannels3{ c0: ho.?, c1: wo.?, c2: bo.?, alpha: a }).toRgba();
        }
        if (sg_asciiHasPrefixIgnoreCase(t, "oklab(")) {
            let args: [4][]const u8 = ["", "", "", ""];
            const n = sg_splitFuncArgs(t[6..t.len - 1], *args);
            if (n < 3) {
                return null;
            }
            const lo = sg_parseAlphaToken(args[0]);
            const ao = sg_parseF32Prefix(args[1]);
            const bo = sg_parseF32Prefix(args[2]);
            if (lo == null || ao == null || bo == null) {
                return null;
            }
            let a: f32 = 1.0;
            if (n >= 4) {
                if (av := sg_parseAlphaToken(args[3])) {
                    a = av;
                } else {
                    return null;
                }
            }
            return sg_oklabToSrgb(ColorChannels3{ c0: lo.?, c1: ao.?, c2: bo.?, alpha: a }).toRgba();
        }
        if (sg_asciiHasPrefixIgnoreCase(t, "oklch(")) {
            let args: [4][]const u8 = ["", "", "", ""];
            const n = sg_splitFuncArgs(t[6..t.len - 1], *args);
            if (n < 3) {
                return null;
            }
            const lo = sg_parseAlphaToken(args[0]);
            const co = sg_parseF32Prefix(args[1]);
            const ho = sg_parseHueDegrees(args[2]);
            if (lo == null || co == null || ho == null) {
                return null;
            }
            let a: f32 = 1.0;
            if (n >= 4) {
                if (av := sg_parseAlphaToken(args[3])) {
                    a = av;
                } else {
                    return null;
                }
            }
            return sg_oklchToSrgb(ColorChannels3{ c0: lo.?, c1: co.?, c2: ho.?, alpha: a }).toRgba();
        }
    }
    return sg_parseNamedColor(t, current_color);
}

fn sg_parseColorSpaceName(tok: []const u8): ColorSpaceKind? {
    if (sg_asciiEqlIgnoreCase(tok, "srgb")) return .Srgb;
    if (sg_asciiEqlIgnoreCase(tok, "srgb-linear")) return .SrgbLinear;
    if (sg_asciiEqlIgnoreCase(tok, "oklab")) return .Oklab;
    if (sg_asciiEqlIgnoreCase(tok, "oklch")) return .Oklch;
    if (sg_asciiEqlIgnoreCase(tok, "hsl")) return .Hsl;
    if (sg_asciiEqlIgnoreCase(tok, "hwb")) return .Hwb;
    if (sg_asciiEqlIgnoreCase(tok, "lab")) return .Lab;
    if (sg_asciiEqlIgnoreCase(tok, "lch")) return .Lch;
    if (sg_asciiEqlIgnoreCase(tok, "display-p3")) return .DisplayP3;
    if (sg_asciiEqlIgnoreCase(tok, "display-p3-linear")) return .DisplayP3Linear;
    if (sg_asciiEqlIgnoreCase(tok, "a98-rgb")) return .A98Rgb;
    if (sg_asciiEqlIgnoreCase(tok, "prophoto-rgb")) return .ProphotoRgb;
    if (sg_asciiEqlIgnoreCase(tok, "rec2020")) return .Rec2020;
    if (sg_asciiEqlIgnoreCase(tok, "xyz-d50")) return .XyzD50;
    if (sg_asciiEqlIgnoreCase(tok, "xyz-d65") || sg_asciiEqlIgnoreCase(tok, "xyz")) return .XyzD65;
    return null;
}

fn sg_parseHueMethodName(tok: []const u8): HueInterpolationMethod? {
    if (sg_asciiEqlIgnoreCase(tok, "shorter")) return .Shorter;
    if (sg_asciiEqlIgnoreCase(tok, "longer")) return .Longer;
    if (sg_asciiEqlIgnoreCase(tok, "increasing")) return .Increasing;
    if (sg_asciiEqlIgnoreCase(tok, "decreasing")) return .Decreasing;
    return null;
}

struct ParsedOffsetToken {
    kind: RawStopOffsetKind = .None,
    value: f32 = 0.0,
}

fn sg_parseStopOffsetToken(tok: []const u8, is_conic: bool): ParsedOffsetToken? {
    const t = sg_trimAscii(tok);
    if (t.len == 0) {
        return null;
    }
    if (t[t.len - 1] == '%') {
        if (v := sg_parseF32Prefix(t[0..t.len - 1])) {
            return ParsedOffsetToken{ kind: .Percent, value: v / 100.0 };
        }
        return null;
    }
    if (is_conic) {
        if (rad := sg_parseAngleRadians(t)) {
            const rad_f: f32 = @floatCast(rad);
            return ParsedOffsetToken{ kind: .AngleRad, value: rad_f };
        }
        return null;
    }
    if (t.len >= 2 && sg_asciiEqlIgnoreCase(t[t.len - 2..t.len], "px")) {
        if (v := sg_parseF32Prefix(t[0..t.len - 2])) {
            return ParsedOffsetToken{ kind: .Px, value: v };
        }
        return null;
    }
    if (t.len >= 3 && sg_asciiEqlIgnoreCase(t[t.len - 3..t.len], "rem")) {
        if (v := sg_parseF32Prefix(t[0..t.len - 3])) {
            return ParsedOffsetToken{ kind: .Px, value: v * 16.0 };
        }
        return null;
    }
    if (t.len >= 2 && sg_asciiEqlIgnoreCase(t[t.len - 2..t.len], "em")) {
        if (v := sg_parseF32Prefix(t[0..t.len - 2])) {
            return ParsedOffsetToken{ kind: .Px, value: v * 16.0 };
        }
        return null;
    }
    if (v := sg_parseF32Prefix(t)) {
        if (v == 0.0) {
            return ParsedOffsetToken{ kind: .Px, value: 0.0 };
        }
    }
    return null;
}

fn sg_parsePositionLength(tok: []const u8, is_horizontal: bool): NumericLength? {
    if (sg_asciiEqlIgnoreCase(tok, "center")) {
        return NumericLength.percent(0.5);
    }
    if (is_horizontal) {
        if (sg_asciiEqlIgnoreCase(tok, "left")) return NumericLength.percent(0.0);
        if (sg_asciiEqlIgnoreCase(tok, "right")) return NumericLength.percent(1.0);
    } else {
        if (sg_asciiEqlIgnoreCase(tok, "top")) return NumericLength.percent(0.0);
        if (sg_asciiEqlIgnoreCase(tok, "bottom")) return NumericLength.percent(1.0);
    }
    if (off := sg_parseStopOffsetToken(tok, false)) {
        if (off.kind == .Percent) {
            return NumericLength.percent(off.value);
        }
        if (off.kind == .Px) {
            return NumericLength.px(off.value);
        }
    }
    return null;
}

fn sg_splitTopLevelTokens(s: []const u8, out: *[16][]const u8): usize {
    let count: usize = 0;
    let pos: usize = 0;
    while (pos < s.len && count < 16) {
        while (pos < s.len && sg_isWhitespace(s[pos])) : (pos += 1) {}
        if (pos >= s.len) {
            break;
        }
        const start = pos;
        let depth: usize = 0;
        while (pos < s.len) : (pos += 1) {
            const ch = s[pos];
            if (ch == '(') {
                depth += 1;
            } else if (ch == ')' && depth > 0) {
                depth -= 1;
            } else if (depth == 0 && sg_isWhitespace(ch)) {
                break;
            }
        }
        out[count] = s[start..pos];
        count += 1;
    }
    return count;
}

fn sg_parseColorInterpolationTokens(
    tokens: []const []const u8,
    start_idx: usize,
    space: *ColorSpaceKind,
    hue: *HueInterpolationMethod,
): usize {
    if (start_idx + 1 >= tokens.len || !sg_asciiEqlIgnoreCase(tokens[start_idx], "in")) {
        return start_idx;
    }
    if (sp := sg_parseColorSpaceName(tokens[start_idx + 1])) {
        space.* = sp;
        let next_idx = start_idx + 2;
        if (next_idx + 1 < tokens.len && sg_asciiEqlIgnoreCase(tokens[next_idx + 1], "hue")) {
            if (hm := sg_parseHueMethodName(tokens[next_idx])) {
                hue.* = hm;
                next_idx += 2;
            }
        }
        return next_idx;
    }
    return start_idx;
}

fn sg_parseAtPositionTokens(tokens: []const []const u8, start_idx: usize, pos: *GradientPosition): usize {
    if (start_idx >= tokens.len || !sg_asciiEqlIgnoreCase(tokens[start_idx], "at")) {
        return start_idx;
    }
    let idx = start_idx + 1;
    if (idx >= tokens.len) {
        return idx;
    }
    const first = tokens[idx];
    if (sg_asciiEqlIgnoreCase(first, "top") || sg_asciiEqlIgnoreCase(first, "bottom")) {
        pos.y = sg_parsePositionLength(first, false) ?? NumericLength.percent(0.5);
        idx += 1;
        if (idx < tokens.len) {
            if (xlen := sg_parsePositionLength(tokens[idx], true)) {
                pos.x = xlen;
                idx += 1;
            }
        }
        return idx;
    }
    if (xlen := sg_parsePositionLength(first, true)) {
        pos.x = xlen;
        idx += 1;
        if (idx < tokens.len) {
            if (ylen := sg_parsePositionLength(tokens[idx], false)) {
                pos.y = ylen;
                idx += 1;
            }
        }
    }
    return idx;
}

/// Parses a complete CSS Images 3/4 gradient expression string:
///   - `linear-gradient(...)` / `repeating-linear-gradient(...)`
///   - `radial-gradient(...)` / `repeating-radial-gradient(...)`
///   - `conic-gradient(...)` / `repeating-conic-gradient(...)`
/// Supports `in <color-space> [<hue-method> hue]`, angles, side/corner keywords,
/// radial shapes/extents/radii + `at <pos>`, conic `from <angle> at <pos>`,
/// double-position stops, and color interpolation hints.
pub fn parseCssGradient(
    allocator: std.mem.Allocator,
    raw: []const u8,
    current_color: stylo.RgbaColor,
): ParsedGradient? {
    const trimmed = sg_trimAscii(raw);
    if (trimmed.len < 16 || trimmed[trimmed.len - 1] != ')') {
        return null;
    }

    let kind: GradientKind = .Linear;
    let open_idx: usize = 0;
    if (sg_asciiHasPrefixIgnoreCase(trimmed, "linear-gradient(")) {
        kind = .Linear;
        open_idx = 16;
    } else if (sg_asciiHasPrefixIgnoreCase(trimmed, "repeating-linear-gradient(")) {
        kind = .RepeatingLinear;
        open_idx = 26;
    } else if (sg_asciiHasPrefixIgnoreCase(trimmed, "radial-gradient(")) {
        kind = .Radial;
        open_idx = 16;
    } else if (sg_asciiHasPrefixIgnoreCase(trimmed, "repeating-radial-gradient(")) {
        kind = .RepeatingRadial;
        open_idx = 26;
    } else if (sg_asciiHasPrefixIgnoreCase(trimmed, "conic-gradient(")) {
        kind = .Conic;
        open_idx = 15;
    } else if (sg_asciiHasPrefixIgnoreCase(trimmed, "repeating-conic-gradient(")) {
        kind = .RepeatingConic;
        open_idx = 25;
    } else {
        return null;
    }

    const inner = sg_trimAscii(trimmed[open_idx..trimmed.len - 1]);
    if (inner.len == 0) {
        return null;
    }

    // Split top-level comma-separated arguments (respecting nested color function parens).
    let args = ManagedVec<[]const u8>.init(allocator);
    let pos: usize = 0;
    let seg_start: usize = 0;
    let depth: usize = 0;
    while (pos < inner.len) : (pos += 1) {
        const ch = inner[pos];
        if (ch == '(') {
            depth += 1;
        } else if (ch == ')' && depth > 0) {
            depth -= 1;
        } else if (ch == ',' && depth == 0) {
            args.push(sg_trimAscii(inner[seg_start..pos])) catch return null;
            seg_start = pos + 1;
        }
    }
    args.push(sg_trimAscii(inner[seg_start..inner.len])) catch return null;
    if (args.items.len == 0) {
        return null;
    }

    let out = ParsedGradient{
        kind: kind,
        color_space: .Srgb,
        hue_method: .Shorter,
        linear_dir: LinearDirection.toBottom(),
        radial_spec: RadialSpec.defaultSpec(),
        conic_spec: ConicSpec.defaultSpec(),
        raw_stops: ManagedVec<RawColorStop>.init(allocator),
    };

    // Inspect first argument to determine if it is a prelude (direction/shape/from/at/in).
    let stop_start_idx: usize = 0;
    let first_toks: [16][]const u8 = ["", "", "", "", "", "", "", "", "", "", "", "", "", "", "", ""];
    const first_count = sg_splitTopLevelTokens(args.items[0], *first_toks);

    if (first_count > 0) {
        const is_color_first = parseGradientColor(first_toks[0], current_color) != null;
        if (!is_color_first) {
            let consumed_prelude = false;
            let ti: usize = 0;
            while (ti < first_count) {
                const tok = first_toks[ti];
                if (sg_asciiEqlIgnoreCase(tok, "in")) {
                    const next_ti = sg_parseColorInterpolationTokens(first_toks[0..first_count], ti, *out.color_space, *out.hue_method);
                    if (next_ti > ti) {
                        consumed_prelude = true;
                        ti = next_ti;
                        continue;
                    }
                }
                if (kind.isLinear()) {
                    if (sg_asciiEqlIgnoreCase(tok, "to")) {
                        consumed_prelude = true;
                        ti += 1;
                        let has_top = false;
                        let has_bottom = false;
                        let has_left = false;
                        let has_right = false;
                        while (ti < first_count) {
                            if (sg_asciiEqlIgnoreCase(first_toks[ti], "top")) {
                                has_top = true;
                                ti += 1;
                            } else if (sg_asciiEqlIgnoreCase(first_toks[ti], "bottom")) {
                                has_bottom = true;
                                ti += 1;
                            } else if (sg_asciiEqlIgnoreCase(first_toks[ti], "left")) {
                                has_left = true;
                                ti += 1;
                            } else if (sg_asciiEqlIgnoreCase(first_toks[ti], "right")) {
                                has_right = true;
                                ti += 1;
                            } else {
                                break;
                            }
                        }
                        if (has_top && has_right) {
                            out.linear_dir = LinearDirection.toTopRight();
                        } else if (has_bottom && has_right) {
                            out.linear_dir = LinearDirection.toBottomRight();
                        } else if (has_bottom && has_left) {
                            out.linear_dir = LinearDirection.toBottomLeft();
                        } else if (has_top && has_left) {
                            out.linear_dir = LinearDirection.toTopLeft();
                        } else if (has_top) {
                            out.linear_dir = LinearDirection.toTop();
                        } else if (has_right) {
                            out.linear_dir = LinearDirection.toRight();
                        } else if (has_bottom) {
                            out.linear_dir = LinearDirection.toBottom();
                        } else if (has_left) {
                            out.linear_dir = LinearDirection.toLeft();
                        }
                        continue;
                    }
                    if (rad := sg_parseAngleRadians(tok)) {
                        out.linear_dir = LinearDirection.fromRadians(rad);
                        consumed_prelude = true;
                        ti += 1;
                        continue;
                    }
                } else if (kind.isRadial()) {
                    if (sg_asciiEqlIgnoreCase(tok, "circle")) {
                        out.radial_spec.shape = .Circle;
                        consumed_prelude = true;
                        ti += 1;
                        continue;
                    }
                    if (sg_asciiEqlIgnoreCase(tok, "ellipse")) {
                        out.radial_spec.shape = .Ellipse;
                        consumed_prelude = true;
                        ti += 1;
                        continue;
                    }
                    if (sg_asciiEqlIgnoreCase(tok, "closest-side")) {
                        out.radial_spec.extent = .ClosestSide;
                        consumed_prelude = true;
                        ti += 1;
                        continue;
                    }
                    if (sg_asciiEqlIgnoreCase(tok, "farthest-side")) {
                        out.radial_spec.extent = .FarthestSide;
                        consumed_prelude = true;
                        ti += 1;
                        continue;
                    }
                    if (sg_asciiEqlIgnoreCase(tok, "closest-corner")) {
                        out.radial_spec.extent = .ClosestCorner;
                        consumed_prelude = true;
                        ti += 1;
                        continue;
                    }
                    if (sg_asciiEqlIgnoreCase(tok, "farthest-corner")) {
                        out.radial_spec.extent = .FarthestCorner;
                        consumed_prelude = true;
                        ti += 1;
                        continue;
                    }
                    if (sg_asciiEqlIgnoreCase(tok, "at")) {
                        ti = sg_parseAtPositionTokens(first_toks[0..first_count], ti, *out.radial_spec.position);
                        consumed_prelude = true;
                        continue;
                    }
                    if (off := sg_parseStopOffsetToken(tok, false)) {
                        const len_val = if (off.kind == .Percent) NumericLength.percent(off.value) else NumericLength.px(off.value);
                        if (out.radial_spec.extent != .Explicit) {
                            out.radial_spec.extent = .Explicit;
                            out.radial_spec.explicit_rx = len_val;
                            out.radial_spec.explicit_ry = len_val;
                            out.radial_spec.shape = .Circle;
                        } else {
                            out.radial_spec.explicit_ry = len_val;
                            out.radial_spec.shape = .Ellipse;
                        }
                        consumed_prelude = true;
                        ti += 1;
                        continue;
                    }
                } else {
                    // Conic prelude: `from <angle>` and/or `at <position>`
                    if (sg_asciiEqlIgnoreCase(tok, "from") && ti + 1 < first_count) {
                        if (rad := sg_parseAngleRadians(first_toks[ti + 1])) {
                            const rad_f: f32 = @floatCast(rad);
                            out.conic_spec.from_angle_rad = rad_f;
                            consumed_prelude = true;
                            ti += 2;
                            continue;
                        }
                    }
                    if (sg_asciiEqlIgnoreCase(tok, "at")) {
                        ti = sg_parseAtPositionTokens(first_toks[0..first_count], ti, *out.conic_spec.position);
                        consumed_prelude = true;
                        continue;
                    }
                }
                ti += 1;
            }
            if (consumed_prelude) {
                stop_start_idx = 1;
            }
        }
    }

    // Parse remaining comma-separated arguments as color stops or interpolation hints.
    const is_conic = kind.isConic();
    let ai: usize = stop_start_idx;
    while (ai < args.items.len) : (ai += 1) {
        let stoks: [16][]const u8 = ["", "", "", "", "", "", "", "", "", "", "", "", "", "", "", ""];
        const scount = sg_splitTopLevelTokens(args.items[ai], *stoks);
        if (scount == 0) {
            continue;
        }
        if (scount == 1) {
            if (col := parseGradientColor(stoks[0], current_color)) {
                out.raw_stops.push(RawColorStop.simple(col)) catch {
                    out.deinit(allocator);
                    return null;
                };
                continue;
            }
            if (hint := sg_parseStopOffsetToken(stoks[0], is_conic)) {
                out.raw_stops.push(RawColorStop{
                    kind: .InterpolationHint,
                    color: TRANSPARENT_RGBA,
                    offset_kind: hint.kind,
                    offset_value: hint.value,
                }) catch {
                    out.deinit(allocator);
                    return null;
                };
                continue;
            }
            out.deinit(allocator);
            return null;
        }

        const col_opt = parseGradientColor(stoks[0], current_color);
        if (col_opt == null) {
            out.deinit(allocator);
            return null;
        }
        const off1_opt = sg_parseStopOffsetToken(stoks[1], is_conic);
        if (off1_opt == null) {
            out.deinit(allocator);
            return null;
        }
        const col = col_opt.?;
        const off1 = off1_opt.?;
        let stop = RawColorStop{
            kind: .ColorStop,
            color: col,
            offset_kind: off1.kind,
            offset_value: off1.value,
        };
        if (scount >= 3) {
            if (off2 := sg_parseStopOffsetToken(stoks[2], is_conic)) {
                stop.has_second_offset = true;
                stop.second_offset_kind = off2.kind;
                stop.second_offset_value = off2.value;
            }
        }
        out.raw_stops.push(stop) catch {
            out.deinit(allocator);
            return null;
        };
    }

    if (out.raw_stops.items.len == 0) {
        out.deinit(allocator);
        return null;
    }
    return out;
}
