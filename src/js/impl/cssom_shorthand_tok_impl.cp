// src/js/impl/cssom_shorthand_tok_impl.cp
// Pure CP native implementation of CSSOM shorthand tables, CSS token splitting,
// contain-intrinsic-size parsing, and CSS url() call normalization.

import { OwnedBytes, ManagedVec } from "cap:col";
import {
    JSContext,
    JSValue,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunctionData2,
    JS_IsFunction,
    JS_Call,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    jsNull,
    jsUndefined,
    jsNewString,
    defineMethod,
} from "../qjs_engine.cp";

// ============================================================================
// String & Character Helpers
// ============================================================================

fn isCssWs(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == 0x0B || ch == 0x0C;
}

fn trimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && isCssWs(s[start])) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && isCssWs(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

fn toLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    // Allocated from caller-owned per-call ArenaAllocator.
    let buf = unsafe { alloc.alloc(u8, s.len) } catch return s;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        buf[i] = std.ascii.toLower(s[i]);
    }
    return buf;
}

fn startsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.ascii.eqlIgnoreCase(s[0..prefix.len], prefix);
}

fn isIdentChar(ch: u8): bool {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
}

fn jsValToAllocSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]const u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    // Allocated from caller-owned per-call ArenaAllocator.
    return unsafe { alloc.dupe(u8, s) } catch null;
}

// ============================================================================
// 1. splitCssTokens
// ============================================================================

pub fn splitCssTokensCp(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    // Uses caller-owned per-call ArenaAllocator; ManagedVec returned via toOwnedSlice.
    let out = ManagedVec<[]const u8>.init(alloc);
    let cur = OwnedBytes.init(alloc);
    defer cur.deinit();
    let depth: usize = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            cur.appendByte(ch) catch {};
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                cur.appendByte(s[i]) catch {};
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            cur.appendByte(ch) catch {};
            continue;
        }
        if (ch == '\\' && i + 1 < s.len) {
            cur.appendByte(ch) catch {};
            i += 1;
            cur.appendByte(s[i]) catch {};
            continue;
        }
        if (ch == '(') {
            depth += 1;
        } else if (ch == ')' && depth > 0) {
            depth -= 1;
        }
        if (depth == 0 && isCssWs(ch)) {
            if (cur.items.len > 0) {
                const tok = unsafe { alloc.dupe(u8, cur.items) } catch "";
                out.push(tok) catch {};
                cur.clearRetainingCapacity();
            }
        } else {
            cur.appendByte(ch) catch {};
        }
    }
    if (cur.items.len > 0) {
        const tok = unsafe { alloc.dupe(u8, cur.items) } catch "";
        out.push(tok) catch {};
    }
    return out.toOwnedSlice() catch [];
}

@c fn qjs_splitCssTokens(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const arr = JS_NewArray(ctx);
    if (argc < 1) return arr;
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const s = jsValToAllocSlice(ctx, unsafe { argv[0] }, alloc) ?? return arr;
    const toks = splitCssTokensCp(alloc, s);
    let idx: usize = 0;
    while (idx < toks.len) : (idx += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(idx)), jsNewString(ctx, toks[idx]));
    }
    return arr;
}

// ============================================================================
// 2. parseContainIntrinsicSize
// ============================================================================

const INTRINSIC_UNITS: [20][]const u8 = [
    "px", "em", "rem", "vw", "vh", "vmin", "vmax",
    "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax",
    "ex", "ch", "pt", "pc", "in", "cm", "mm",
];

fn isIntrinsicUnit(u: []const u8): bool {
    if (std.ascii.eqlIgnoreCase(u, "q")) return true;
    for (unit of INTRINSIC_UNITS) {
        if (std.ascii.eqlIgnoreCase(u, unit)) return true;
    }
    return false;
}

fn isIntrinsicLength(t: []const u8): bool {
    const tl = trimAscii(t);
    if (tl.len == 0) return false;
    if (std.mem.indexOfScalar(u8, tl, '%') != null) return false;
    if (tl[0] == '-' && tl.len >= 2 && tl[1] >= '0' && tl[1] <= '9') return false;
    if (startsWithIgnoreCase(tl, "calc(") ||
        startsWithIgnoreCase(tl, "min(") ||
        startsWithIgnoreCase(tl, "max(") ||
        startsWithIgnoreCase(tl, "clamp("))
    {
        return true;
    }

    let pos: usize = 0;
    if (tl[pos] == '+') pos += 1;
    if (pos >= tl.len) return false;

    if (tl[pos] >= '0' && tl[pos] <= '9') {
        while (pos < tl.len && tl[pos] >= '0' && tl[pos] <= '9') : (pos += 1) {}
        if (pos < tl.len && tl[pos] == '.') {
            pos += 1;
            if (pos >= tl.len || tl[pos] < '0' || tl[pos] > '9') return false;
            while (pos < tl.len && tl[pos] >= '0' && tl[pos] <= '9') : (pos += 1) {}
        }
    } else if (tl[pos] == '.') {
        pos += 1;
        if (pos >= tl.len || tl[pos] < '0' || tl[pos] > '9') return false;
        while (pos < tl.len && tl[pos] >= '0' && tl[pos] <= '9') : (pos += 1) {}
    } else {
        return false;
    }

    const unit = tl[pos..];
    if (unit.len == 0) {
        return std.mem.eql(u8, tl, "0") || std.mem.eql(u8, tl, "+0");
    }
    return isIntrinsicUnit(unit);
}

fn parseSingleIntrinsic(alloc: std.mem.Allocator, toks: []const []const u8): ([]const u8)? {
    if (toks.len == 0) return null;
    if (toks.len == 1) {
        if (std.ascii.eqlIgnoreCase(toks[0], "none")) return "none";
        if (isIntrinsicLength(toks[0])) return toks[0];
        return null;
    }
    if (toks.len == 2) {
        if (std.ascii.eqlIgnoreCase(toks[0], "auto")) {
            if (std.ascii.eqlIgnoreCase(toks[1], "none")) return "auto none";
            if (isIntrinsicLength(toks[1])) {
                return std.fmt.allocPrint(alloc, "auto {s}", .{toks[1]}) catch null;
            }
        }
        return null;
    }
    return null;
}

fn makeIntrinsicPair(a: []const u8, b: []const u8): [2][]const u8 {
    let o: [2][]const u8 = [a, b];
    return o;
}

fn parseContainIntrinsicSizeCp(alloc: std.mem.Allocator, str: []const u8): ([2][]const u8)? {
    const trimmed = trimAscii(str);
    if (trimmed.len == 0) return null;
    const toks = splitCssTokensCp(alloc, trimmed);
    if (toks.len == 0) return null;
    if (toks.len == 1) {
        const it = parseSingleIntrinsic(alloc, toks[0..1]) ?? return null;
        return makeIntrinsicPair(it, it);
    }
    if (toks.len == 2) {
        if (std.ascii.eqlIgnoreCase(toks[0], "auto")) {
            const it = parseSingleIntrinsic(alloc, toks[0..2]) ?? return null;
            return makeIntrinsicPair(it, it);
        }
        const it1 = parseSingleIntrinsic(alloc, toks[0..1]) ?? return null;
        const it2 = parseSingleIntrinsic(alloc, toks[1..2]) ?? return null;
        return makeIntrinsicPair(it1, it2);
    }
    if (toks.len == 3) {
        if (std.ascii.eqlIgnoreCase(toks[0], "auto")) {
            const it1 = parseSingleIntrinsic(alloc, toks[0..2]) ?? return null;
            const it2 = parseSingleIntrinsic(alloc, toks[2..3]) ?? return null;
            return makeIntrinsicPair(it1, it2);
        } else if (std.ascii.eqlIgnoreCase(toks[1], "auto")) {
            const it1 = parseSingleIntrinsic(alloc, toks[0..1]) ?? return null;
            const it2 = parseSingleIntrinsic(alloc, toks[1..3]) ?? return null;
            return makeIntrinsicPair(it1, it2);
        }
        return null;
    }
    if (toks.len == 4) {
        if (std.ascii.eqlIgnoreCase(toks[0], "auto") && std.ascii.eqlIgnoreCase(toks[2], "auto")) {
            const it1 = parseSingleIntrinsic(alloc, toks[0..2]) ?? return null;
            const it2 = parseSingleIntrinsic(alloc, toks[2..4]) ?? return null;
            return makeIntrinsicPair(it1, it2);
        }
        return null;
    }
    return null;
}

@c fn qjs_parseContainIntrinsicSize(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const arg0 = unsafe { argv[0] };
    if (arg0.tag == 2 || arg0.tag == 3) return jsNull(); // null or undefined
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const s = jsValToAllocSlice(ctx, arg0, alloc) ?? return jsNull();
    const pair = parseContainIntrinsicSizeCp(alloc, s) ?? return jsNull();
    const arr = JS_NewArray(ctx);
    * = JS_SetPropertyUint32(ctx, arr, 0, jsNewString(ctx, pair[0]));
    * = JS_SetPropertyUint32(ctx, arr, 1, jsNewString(ctx, pair[1]));
    return arr;
}

// ============================================================================
// 3. SHORTHAND_EXPAND_LONGHANDS & ALL_EXPAND_LONGHANDS & serializeShorthandMap
// ============================================================================

struct ShorthandExpandEntry {
    name: [*:0]const u8,
    longhands: []const []const u8,
}

const LH_BORDER_RADIUS: [4][]const u8 = ["border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius"];
const LH_BORDER_TOP_RADIUS: [2][]const u8 = ["border-top-left-radius", "border-top-right-radius"];
const LH_BORDER_BOTTOM_RADIUS: [2][]const u8 = ["border-bottom-left-radius", "border-bottom-right-radius"];
const LH_BORDER_LEFT_RADIUS: [2][]const u8 = ["border-top-left-radius", "border-bottom-left-radius"];
const LH_BORDER_RIGHT_RADIUS: [2][]const u8 = ["border-top-right-radius", "border-bottom-right-radius"];
const LH_BORDER_COLOR: [4][]const u8 = ["border-top-color", "border-right-color", "border-bottom-color", "border-left-color"];
const LH_BORDER_STYLE: [4][]const u8 = ["border-top-style", "border-right-style", "border-bottom-style", "border-left-style"];
const LH_BORDER_WIDTH: [4][]const u8 = ["border-top-width", "border-right-width", "border-bottom-width", "border-left-width"];
const LH_BORDER: [17][]const u8 = [
    "border-top-width", "border-top-style", "border-top-color",
    "border-right-width", "border-right-style", "border-right-color",
    "border-bottom-width", "border-bottom-style", "border-bottom-color",
    "border-left-width", "border-left-style", "border-left-color",
    "border-image-source", "border-image-slice", "border-image-width", "border-image-outset", "border-image-repeat",
];
const LH_BORDER_TOP: [3][]const u8 = ["border-top-width", "border-top-style", "border-top-color"];
const LH_BORDER_RIGHT: [3][]const u8 = ["border-right-width", "border-right-style", "border-right-color"];
const LH_BORDER_BOTTOM: [3][]const u8 = ["border-bottom-width", "border-bottom-style", "border-bottom-color"];
const LH_BORDER_LEFT: [3][]const u8 = ["border-left-width", "border-left-style", "border-left-color"];
const LH_OFFSET: [5][]const u8 = ["offset-position", "offset-path", "offset-distance", "offset-rotate", "offset-anchor"];
const LH_POSITION_TRY: [2][]const u8 = ["position-try-order", "position-try-fallbacks"];
const LH_BORDER_IMAGE: [5][]const u8 = ["border-image-source", "border-image-slice", "border-image-width", "border-image-outset", "border-image-repeat"];
const LH_TEXT_DECORATION: [4][]const u8 = ["text-decoration-line", "text-decoration-style", "text-decoration-thickness", "text-decoration-color"];
const LH_LIST_STYLE: [3][]const u8 = ["list-style-position", "list-style-image", "list-style-type"];
const LH_PLACE_CONTENT: [2][]const u8 = ["align-content", "justify-content"];
const LH_PLACE_ITEMS: [2][]const u8 = ["align-items", "justify-items"];
const LH_PLACE_SELF: [2][]const u8 = ["align-self", "justify-self"];
const LH_FLEX_FLOW: [2][]const u8 = ["flex-direction", "flex-wrap"];
const LH_FLEX: [3][]const u8 = ["flex-grow", "flex-shrink", "flex-basis"];
const LH_TEXT_EMPHASIS: [2][]const u8 = ["text-emphasis-style", "text-emphasis-color"];
const LH_TEXT_WRAP: [2][]const u8 = ["text-wrap-mode", "text-wrap-style"];
const LH_WHITE_SPACE: [2][]const u8 = ["white-space-collapse", "text-wrap-mode"];
const LH_TEXT_SPACING: [2][]const u8 = ["text-spacing-trim", "text-autospace"];
const LH_ANIMATION: [11][]const u8 = [
    "animation-duration", "animation-timing-function", "animation-delay",
    "animation-iteration-count", "animation-direction", "animation-fill-mode",
    "animation-play-state", "animation-name", "animation-timeline",
    "animation-range-start", "animation-range-end",
];
const LH_ANIMATION_RANGE: [2][]const u8 = ["animation-range-start", "animation-range-end"];
const LH_TRANSITION: [5][]const u8 = ["transition-property", "transition-duration", "transition-timing-function", "transition-delay", "transition-behavior"];
const LH_OUTLINE: [3][]const u8 = ["outline-color", "outline-style", "outline-width"];
const LH_COLUMN_RULE: [3][]const u8 = ["column-rule-width", "column-rule-style", "column-rule-color"];
const LH_ROW_RULE: [3][]const u8 = ["row-rule-width", "row-rule-style", "row-rule-color"];
const LH_RULE: [3][]const u8 = ["rule-width", "rule-style", "rule-color"];
const LH_COLUMNS: [4][]const u8 = ["column-width", "column-count", "column-height", "column-wrap"];
const LH_OVERFLOW: [2][]const u8 = ["overflow-x", "overflow-y"];
const LH_GAP: [2][]const u8 = ["row-gap", "column-gap"];
const LH_CONTAIN_INTRINSIC_SIZE: [2][]const u8 = ["contain-intrinsic-width", "contain-intrinsic-height"];
const LH_CONTAINER: [2][]const u8 = ["container-name", "container-type"];
const LH_SCROLL_MARGIN: [4][]const u8 = ["scroll-margin-top", "scroll-margin-right", "scroll-margin-bottom", "scroll-margin-left"];
const LH_SCROLL_MARGIN_BLOCK: [2][]const u8 = ["scroll-margin-block-start", "scroll-margin-block-end"];
const LH_SCROLL_MARGIN_INLINE: [2][]const u8 = ["scroll-margin-inline-start", "scroll-margin-inline-end"];
const LH_SCROLL_PADDING: [4][]const u8 = ["scroll-padding-top", "scroll-padding-right", "scroll-padding-bottom", "scroll-padding-left"];
const LH_SCROLL_PADDING_BLOCK: [2][]const u8 = ["scroll-padding-block-start", "scroll-padding-block-end"];
const LH_SCROLL_PADDING_INLINE: [2][]const u8 = ["scroll-padding-inline-start", "scroll-padding-inline-end"];
const LH_INSET: [4][]const u8 = ["top", "right", "bottom", "left"];
const LH_MARGIN: [4][]const u8 = ["margin-top", "margin-right", "margin-bottom", "margin-left"];
const LH_PADDING: [4][]const u8 = ["padding-top", "padding-right", "padding-bottom", "padding-left"];
const LH_INSET_BLOCK: [2][]const u8 = ["inset-block-start", "inset-block-end"];
const LH_INSET_INLINE: [2][]const u8 = ["inset-inline-start", "inset-inline-end"];
const LH_MARGIN_BLOCK: [2][]const u8 = ["margin-block-start", "margin-block-end"];
const LH_MARGIN_INLINE: [2][]const u8 = ["margin-inline-start", "margin-inline-end"];
const LH_PADDING_BLOCK: [2][]const u8 = ["padding-block-start", "padding-block-end"];
const LH_PADDING_INLINE: [2][]const u8 = ["padding-inline-start", "padding-inline-end"];
const LH_BORDER_BLOCK_WIDTH: [2][]const u8 = ["border-block-start-width", "border-block-end-width"];
const LH_BORDER_BLOCK_STYLE: [2][]const u8 = ["border-block-start-style", "border-block-end-style"];
const LH_BORDER_BLOCK_COLOR: [2][]const u8 = ["border-block-start-color", "border-block-end-color"];
const LH_BORDER_INLINE_WIDTH: [2][]const u8 = ["border-inline-start-width", "border-inline-end-width"];
const LH_BORDER_INLINE_STYLE: [2][]const u8 = ["border-inline-start-style", "border-inline-end-style"];
const LH_BORDER_INLINE_COLOR: [2][]const u8 = ["border-inline-start-color", "border-inline-end-color"];
const LH_BORDER_BLOCK_START: [3][]const u8 = ["border-block-start-width", "border-block-start-style", "border-block-start-color"];
const LH_BORDER_BLOCK_END: [3][]const u8 = ["border-block-end-width", "border-block-end-style", "border-block-end-color"];
const LH_BORDER_INLINE_START: [3][]const u8 = ["border-inline-start-width", "border-inline-start-style", "border-inline-start-color"];
const LH_BORDER_INLINE_END: [3][]const u8 = ["border-inline-end-width", "border-inline-end-style", "border-inline-end-color"];
const LH_BORDER_BLOCK: [6][]const u8 = ["border-block-start-width", "border-block-start-style", "border-block-start-color", "border-block-end-width", "border-block-end-style", "border-block-end-color"];
const LH_BORDER_INLINE: [6][]const u8 = ["border-inline-start-width", "border-inline-start-style", "border-inline-start-color", "border-inline-end-width", "border-inline-end-style", "border-inline-end-color"];
const LH_GRID_ROW: [2][]const u8 = ["grid-row-start", "grid-row-end"];
const LH_GRID_COLUMN: [2][]const u8 = ["grid-column-start", "grid-column-end"];
const LH_GRID_AREA: [4][]const u8 = ["grid-row-start", "grid-column-start", "grid-row-end", "grid-column-end"];
const LH_GRID_TEMPLATE: [3][]const u8 = ["grid-template-rows", "grid-template-columns", "grid-template-areas"];
const LH_GRID_LANES: [4][]const u8 = ["grid-template-rows", "grid-template-columns", "grid-template-areas", "grid-lanes-direction"];
const LH_GRID: [6][]const u8 = ["grid-template-rows", "grid-template-columns", "grid-template-areas", "grid-auto-flow", "grid-auto-rows", "grid-auto-columns"];
const LH_OVERSCROLL_BEHAVIOR: [2][]const u8 = ["overscroll-behavior-x", "overscroll-behavior-y"];
const LH_FONT_VARIANT: [7][]const u8 = ["font-variant-ligatures", "font-variant-caps", "font-variant-alternates", "font-variant-numeric", "font-variant-east-asian", "font-variant-position", "font-variant-emoji"];
const LH_FONT: [7][]const u8 = ["font-style", "font-variant-caps", "font-weight", "font-stretch", "font-size", "line-height", "font-family"];
const LH_BACKGROUND: [8][]const u8 = ["background-image", "background-position", "background-size", "background-repeat", "background-attachment", "background-origin", "background-clip", "background-color"];
const LH_MASK: [13][]const u8 = ["mask-image", "mask-position", "mask-size", "mask-repeat", "mask-origin", "mask-clip", "mask-composite", "mask-mode", "mask-border-source", "mask-border-slice", "mask-border-width", "mask-border-outset", "mask-border-repeat"];

const SHORTHAND_EXPAND_ENTRIES: [82]ShorthandExpandEntry = [
    ShorthandExpandEntry{ name: "border-radius", longhands: LH_BORDER_RADIUS[0..] },
    ShorthandExpandEntry{ name: "border-top-radius", longhands: LH_BORDER_TOP_RADIUS[0..] },
    ShorthandExpandEntry{ name: "border-bottom-radius", longhands: LH_BORDER_BOTTOM_RADIUS[0..] },
    ShorthandExpandEntry{ name: "border-left-radius", longhands: LH_BORDER_LEFT_RADIUS[0..] },
    ShorthandExpandEntry{ name: "border-right-radius", longhands: LH_BORDER_RIGHT_RADIUS[0..] },
    ShorthandExpandEntry{ name: "border-block-start-radius", longhands: LH_BORDER_TOP_RADIUS[0..] },
    ShorthandExpandEntry{ name: "border-block-end-radius", longhands: LH_BORDER_BOTTOM_RADIUS[0..] },
    ShorthandExpandEntry{ name: "border-inline-start-radius", longhands: LH_BORDER_LEFT_RADIUS[0..] },
    ShorthandExpandEntry{ name: "border-inline-end-radius", longhands: LH_BORDER_RIGHT_RADIUS[0..] },
    ShorthandExpandEntry{ name: "border-color", longhands: LH_BORDER_COLOR[0..] },
    ShorthandExpandEntry{ name: "border-style", longhands: LH_BORDER_STYLE[0..] },
    ShorthandExpandEntry{ name: "border-width", longhands: LH_BORDER_WIDTH[0..] },
    ShorthandExpandEntry{ name: "border", longhands: LH_BORDER[0..] },
    ShorthandExpandEntry{ name: "border-top", longhands: LH_BORDER_TOP[0..] },
    ShorthandExpandEntry{ name: "border-right", longhands: LH_BORDER_RIGHT[0..] },
    ShorthandExpandEntry{ name: "border-bottom", longhands: LH_BORDER_BOTTOM[0..] },
    ShorthandExpandEntry{ name: "border-left", longhands: LH_BORDER_LEFT[0..] },
    ShorthandExpandEntry{ name: "offset", longhands: LH_OFFSET[0..] },
    ShorthandExpandEntry{ name: "position-try", longhands: LH_POSITION_TRY[0..] },
    ShorthandExpandEntry{ name: "border-image", longhands: LH_BORDER_IMAGE[0..] },
    ShorthandExpandEntry{ name: "text-decoration", longhands: LH_TEXT_DECORATION[0..] },
    ShorthandExpandEntry{ name: "list-style", longhands: LH_LIST_STYLE[0..] },
    ShorthandExpandEntry{ name: "place-content", longhands: LH_PLACE_CONTENT[0..] },
    ShorthandExpandEntry{ name: "place-items", longhands: LH_PLACE_ITEMS[0..] },
    ShorthandExpandEntry{ name: "place-self", longhands: LH_PLACE_SELF[0..] },
    ShorthandExpandEntry{ name: "flex-flow", longhands: LH_FLEX_FLOW[0..] },
    ShorthandExpandEntry{ name: "flex", longhands: LH_FLEX[0..] },
    ShorthandExpandEntry{ name: "text-emphasis", longhands: LH_TEXT_EMPHASIS[0..] },
    ShorthandExpandEntry{ name: "text-wrap", longhands: LH_TEXT_WRAP[0..] },
    ShorthandExpandEntry{ name: "white-space", longhands: LH_WHITE_SPACE[0..] },
    ShorthandExpandEntry{ name: "text-spacing", longhands: LH_TEXT_SPACING[0..] },
    ShorthandExpandEntry{ name: "animation", longhands: LH_ANIMATION[0..] },
    ShorthandExpandEntry{ name: "animation-range", longhands: LH_ANIMATION_RANGE[0..] },
    ShorthandExpandEntry{ name: "transition", longhands: LH_TRANSITION[0..] },
    ShorthandExpandEntry{ name: "outline", longhands: LH_OUTLINE[0..] },
    ShorthandExpandEntry{ name: "column-rule", longhands: LH_COLUMN_RULE[0..] },
    ShorthandExpandEntry{ name: "row-rule", longhands: LH_ROW_RULE[0..] },
    ShorthandExpandEntry{ name: "rule", longhands: LH_RULE[0..] },
    ShorthandExpandEntry{ name: "columns", longhands: LH_COLUMNS[0..] },
    ShorthandExpandEntry{ name: "overflow", longhands: LH_OVERFLOW[0..] },
    ShorthandExpandEntry{ name: "gap", longhands: LH_GAP[0..] },
    ShorthandExpandEntry{ name: "grid-gap", longhands: LH_GAP[0..] },
    ShorthandExpandEntry{ name: "contain-intrinsic-size", longhands: LH_CONTAIN_INTRINSIC_SIZE[0..] },
    ShorthandExpandEntry{ name: "container", longhands: LH_CONTAINER[0..] },
    ShorthandExpandEntry{ name: "scroll-margin", longhands: LH_SCROLL_MARGIN[0..] },
    ShorthandExpandEntry{ name: "scroll-margin-block", longhands: LH_SCROLL_MARGIN_BLOCK[0..] },
    ShorthandExpandEntry{ name: "scroll-margin-inline", longhands: LH_SCROLL_MARGIN_INLINE[0..] },
    ShorthandExpandEntry{ name: "scroll-padding", longhands: LH_SCROLL_PADDING[0..] },
    ShorthandExpandEntry{ name: "scroll-padding-block", longhands: LH_SCROLL_PADDING_BLOCK[0..] },
    ShorthandExpandEntry{ name: "scroll-padding-inline", longhands: LH_SCROLL_PADDING_INLINE[0..] },
    ShorthandExpandEntry{ name: "inset", longhands: LH_INSET[0..] },
    ShorthandExpandEntry{ name: "margin", longhands: LH_MARGIN[0..] },
    ShorthandExpandEntry{ name: "padding", longhands: LH_PADDING[0..] },
    ShorthandExpandEntry{ name: "inset-block", longhands: LH_INSET_BLOCK[0..] },
    ShorthandExpandEntry{ name: "inset-inline", longhands: LH_INSET_INLINE[0..] },
    ShorthandExpandEntry{ name: "margin-block", longhands: LH_MARGIN_BLOCK[0..] },
    ShorthandExpandEntry{ name: "margin-inline", longhands: LH_MARGIN_INLINE[0..] },
    ShorthandExpandEntry{ name: "padding-block", longhands: LH_PADDING_BLOCK[0..] },
    ShorthandExpandEntry{ name: "padding-inline", longhands: LH_PADDING_INLINE[0..] },
    ShorthandExpandEntry{ name: "border-block-width", longhands: LH_BORDER_BLOCK_WIDTH[0..] },
    ShorthandExpandEntry{ name: "border-block-style", longhands: LH_BORDER_BLOCK_STYLE[0..] },
    ShorthandExpandEntry{ name: "border-block-color", longhands: LH_BORDER_BLOCK_COLOR[0..] },
    ShorthandExpandEntry{ name: "border-inline-width", longhands: LH_BORDER_INLINE_WIDTH[0..] },
    ShorthandExpandEntry{ name: "border-inline-style", longhands: LH_BORDER_INLINE_STYLE[0..] },
    ShorthandExpandEntry{ name: "border-inline-color", longhands: LH_BORDER_INLINE_COLOR[0..] },
    ShorthandExpandEntry{ name: "border-block-start", longhands: LH_BORDER_BLOCK_START[0..] },
    ShorthandExpandEntry{ name: "border-block-end", longhands: LH_BORDER_BLOCK_END[0..] },
    ShorthandExpandEntry{ name: "border-inline-start", longhands: LH_BORDER_INLINE_START[0..] },
    ShorthandExpandEntry{ name: "border-inline-end", longhands: LH_BORDER_INLINE_END[0..] },
    ShorthandExpandEntry{ name: "border-block", longhands: LH_BORDER_BLOCK[0..] },
    ShorthandExpandEntry{ name: "border-inline", longhands: LH_BORDER_INLINE[0..] },
    ShorthandExpandEntry{ name: "grid-row", longhands: LH_GRID_ROW[0..] },
    ShorthandExpandEntry{ name: "grid-column", longhands: LH_GRID_COLUMN[0..] },
    ShorthandExpandEntry{ name: "grid-area", longhands: LH_GRID_AREA[0..] },
    ShorthandExpandEntry{ name: "grid-template", longhands: LH_GRID_TEMPLATE[0..] },
    ShorthandExpandEntry{ name: "grid-lanes", longhands: LH_GRID_LANES[0..] },
    ShorthandExpandEntry{ name: "grid", longhands: LH_GRID[0..] },
    ShorthandExpandEntry{ name: "overscroll-behavior", longhands: LH_OVERSCROLL_BEHAVIOR[0..] },
    ShorthandExpandEntry{ name: "font-variant", longhands: LH_FONT_VARIANT[0..] },
    ShorthandExpandEntry{ name: "font", longhands: LH_FONT[0..] },
    ShorthandExpandEntry{ name: "background", longhands: LH_BACKGROUND[0..] },
    ShorthandExpandEntry{ name: "mask", longhands: LH_MASK[0..] },
];

const ALL_SKIP_PROPS: [9][]const u8 = [
    "all", "direction", "unicode-bidi", "word-wrap",
    "grid-row-gap", "grid-column-gap", "grid-gap", "css-float", "cssfloat",
];

// Exact insertion-ordered deduplicated list from STANDARD_CSS_PROPERTIES in cssom.js
const STANDARD_CSS_PROPS_LIST: [568][]const u8 = [
    "accent-color", "align-content", "align-items", "align-self", "alignment-baseline", "all",
    "anchor-scope",
    "animation", "animation-composition", "animation-delay", "animation-direction",
    "anchor-name", "animation-duration", "animation-fill-mode", "animation-iteration-count",
    "animation-name", "animation-play-state", "animation-range", "animation-range-end", "animation-range-start",
    "animation-timeline", "animation-timing-function",
    "appearance", "aspect-ratio", "backdrop-filter", "backface-visibility",
    "background", "background-attachment", "background-blend-mode", "background-clip",
    "background-color", "background-image", "background-origin", "background-position",
    "background-position-x", "background-position-y", "background-repeat", "background-size",
    "base-palette", "baseline-shift", "block-ellipsis", "block-size", "bookmark-level", "bookmark-state",
    "border", "border-block", "border-block-color", "border-block-end", "border-block-end-color",
    "border-block-end-style", "border-block-end-width", "border-block-start", "border-block-start-color",
    "border-block-start-style", "border-block-start-width", "border-block-style", "border-block-width",
    "border-bottom", "border-bottom-color", "border-bottom-left-radius", "border-bottom-right-radius",
    "border-bottom-style", "border-bottom-width", "border-clip", "border-collapse", "border-color",
    "border-end-end-radius", "border-end-start-radius", "border-image", "border-image-outset",
    "border-image-repeat", "border-image-slice", "border-image-source", "border-image-width",
    "border-inline", "border-inline-color", "border-inline-end", "border-inline-end-color",
    "border-inline-end-style", "border-inline-end-width", "border-inline-start",
    "border-inline-start-color", "border-inline-start-style", "border-inline-start-width",
    "border-inline-style", "border-inline-width", "border-left", "border-left-color",
    "border-left-style", "border-left-width", "border-radius", "border-right",
    "border-right-color", "border-right-style", "border-right-width", "border-shape", "border-spacing",
    "border-start-end-radius", "border-start-start-radius", "border-style", "border-top",
    "border-top-color", "border-top-left-radius", "border-top-radius", "border-top-right-radius", "border-top-style",
    "border-top-width", "border-bottom-radius", "border-left-radius", "border-right-radius",
    "border-block-start-radius", "border-block-end-radius", "border-inline-start-radius", "border-inline-end-radius",
    "border-width", "bottom", "box-decoration-break", "box-shadow", "box-shadow-blur", "box-shadow-color",
    "box-shadow-offset", "box-shadow-position", "box-shadow-spread",
    "box-sizing", "break-after", "break-before", "break-inside", "caption-side", "caret-color", "caret-shape",
    "dynamic-range-limit", "math-depth", "math-style",
    "clear", "clip", "clip-path", "clip-rule", "color", "color-adjust", "color-interpolation-filters", "color-scheme",
    "column-count", "column-fill",
    "column-gap", "column-height", "column-rule", "column-rule-color", "column-rule-style", "column-rule-width",
    "column-span", "column-width", "column-wrap", "columns", "contain", "contain-intrinsic-block-size",
    "contain-intrinsic-height", "contain-intrinsic-inline-size", "contain-intrinsic-size",
    "contain-intrinsic-width", "container", "container-name", "container-type", "content",
    "content-visibility", "continue", "counter-increment", "counter-reset", "counter-set", "cursor",
    "direction", "display", "dominant-baseline", "empty-cells", "field-sizing", "filter", "flex",
    "flex-basis", "flex-direction", "flood-color", "flood-opacity",
    "flex-flow", "flex-grow", "flex-shrink", "flex-wrap", "float", "flow-tolerance", "font", "font-family",
    "font-feature-settings", "font-kerning", "font-language-override", "font-optical-sizing", "font-palette",
    "font-size", "font-size-adjust", "font-stretch", "font-style", "font-synthesis",
    "font-synthesis-position", "font-synthesis-small-caps", "font-synthesis-style", "font-synthesis-weight",
    "font-variant", "font-variant-alternates", "font-variant-caps", "font-variant-east-asian", "font-variant-emoji",
    "font-variant-ligatures", "font-variant-numeric", "font-variant-position",
    "font-variation-settings", "font-weight", "font-width", "font-display", "forced-color-adjust", "print-color-adjust", "gap",
    "grid", "grid-area", "grid-auto-columns", "grid-auto-flow", "grid-auto-rows",
    "grid-column", "grid-column-end", "grid-column-gap", "grid-column-start", "grid-gap",
    "grid-row", "grid-row-end", "grid-row-gap", "grid-row-start", "grid-lanes", "grid-lanes-direction", "grid-lanes-pack", "grid-template",
    "grid-template-areas", "grid-template-columns", "grid-template-rows", "hanging-punctuation", "height",
    "hyphenate-character", "hyphenate-limit-chars", "hyphens", "image-orientation", "image-rendering", "image-resolution",
    "initial-letter", "inline-size", "inset", "inset-block", "inset-block-end", "inset-block-start",
    "inset-inline", "inset-inline-end", "inset-inline-start", "interactivity", "interest-delay-end", "interest-delay-start", "interpolate-size", "isolation", "justify-content",
    "justify-items", "justify-self", "left", "letter-spacing", "lighting-color", "line-break", "line-clamp", "line-height",
    "list-style", "list-style-image", "list-style-position", "list-style-type", "margin",
    "margin-block", "margin-block-end", "margin-block-start", "margin-bottom",
    "margin-inline", "margin-inline-end", "margin-inline-start", "margin-left",
    "margin-right", "margin-top", "margin-trim", "mask",
    "mask-border-mode", "mask-border-outset", "mask-border-repeat", "mask-border-slice", "mask-border-source", "mask-border-width",
    "mask-clip", "mask-composite", "mask-image",
    "mask-mode", "mask-origin", "mask-position", "mask-repeat", "mask-size", "mask-type", "max-lines",
    "nav-down", "nav-left", "nav-right", "nav-up",
    "max-block-size", "max-height", "max-inline-size", "max-width", "min-block-size",
    "min-height", "min-inline-size", "min-width", "mix-blend-mode", "object-fit", "object-view-box",
    "object-position", "offset", "offset-anchor", "offset-distance", "offset-path",
    "offset-position", "offset-rotate", "opacity", "order", "orphans", "outline",
    "outline-color", "outline-offset", "outline-style", "outline-width", "overflow",
    "overflow-anchor", "overflow-block", "overflow-clip-margin", "overflow-inline",
    "overflow-wrap", "overflow-x", "overflow-y", "overlay", "overscroll-behavior",
    "overscroll-behavior-block", "overscroll-behavior-inline", "overscroll-behavior-x",
    "overscroll-behavior-y", "override-colors", "padding", "padding-block",
    "padding-block-end", "padding-block-start", "padding-bottom", "padding-inline",
    "padding-inline-end", "padding-inline-start", "padding-left", "padding-right",
    "padding-top", "page", "page-break-after", "page-break-before", "page-break-inside",
    "paint-order", "perspective", "perspective-origin", "place-content", "place-items",
    "place-self", "pointer-events", "position", "position-anchor", "position-try", "position-try-fallbacks",
    "position-try-order", "position-visibility", "quotes", "reading-flow", "reading-order", "resize", "right", "rotate",
    "row-gap", "row-rule", "row-rule-color", "row-rule-style", "row-rule-width", "ruby-align", "ruby-merge",
    "ruby-overhang", "ruby-position", "rule", "rule-color", "rule-style", "rule-width", "scale", "scroll-behavior",
    "scroll-margin", "scroll-margin-block",
    "scroll-margin-block-end", "scroll-margin-block-start", "scroll-margin-bottom",
    "scroll-margin-inline", "scroll-margin-inline-end", "scroll-margin-inline-start",
    "scroll-margin-left", "scroll-margin-right", "scroll-margin-top", "scroll-padding",
    "scroll-padding-block", "scroll-padding-block-end", "scroll-padding-block-start",
    "scroll-padding-bottom", "scroll-padding-inline", "scroll-padding-inline-end",
    "scroll-padding-inline-start", "scroll-padding-left", "scroll-padding-right",
    "scroll-initial-target", "scroll-axis-lock", "scroll-marker-group", "scroll-target-group",
    "scroll-padding-top", "scroll-snap-align", "scroll-snap-stop", "scroll-snap-type",
    "scrollbar-color", "scrollbar-gutter", "scrollbar-width", "shape-image-threshold",
    "shape-margin", "shape-outside", "size", "tab-size", "table-layout",
    "text-align", "text-align-all", "text-align-last", "text-autospace", "text-combine-upright", "text-decoration",
    "text-box-edge", "text-decoration-color", "text-decoration-inset", "text-decoration-line", "text-decoration-skip-ink",
    "text-decoration-skip-spaces", "text-decoration-style", "text-decoration-thickness", "text-emphasis",
    "text-emphasis-color", "text-emphasis-position", "text-emphasis-style", "text-fit", "text-group-align", "text-indent",
    "text-justify", "text-orientation", "text-overflow", "text-rendering", "text-shadow", "text-spacing", "text-spacing-trim",
    "text-transform", "text-underline-offset", "text-underline-position",
    "text-wrap", "text-wrap-mode", "text-wrap-style", "top",
    "touch-action", "transform", "transform-box", "transform-origin", "transform-style",
    "transition", "transition-behavior", "transition-delay", "transition-duration", "transition-property",
    "transition-timing-function", "translate", "unicode-bidi", "unicode-range",
    "user-select", "vertical-align", "view-transition-class", "view-transition-group", "view-transition-name",
    "visibility", "white-space", "white-space-collapse", "widows", "width",
    "will-change", "word-break", "word-space-transform", "word-spacing", "word-wrap", "writing-mode", "z-index", "zoom",
    "text-size-adjust", "text-box-trim",
    "cx", "cy", "x", "y", "r", "rx", "ry", "d", "fill", "fill-opacity", "fill-rule",
    "stroke", "stroke-dasharray", "stroke-dashoffset", "stroke-linecap", "stroke-linejoin",
    "stroke-miterlimit", "stroke-opacity", "stroke-width",
    "color-interpolation", "glyph-orientation-vertical", "kerning", "marker", "marker-start", "marker-mid", "marker-end",
    "shape-rendering", "stop-color", "stop-opacity", "text-anchor", "vector-effect",
    "position-area",
    "-webkit-border-radius", "-webkit-border-top-left-radius", "-webkit-border-top-right-radius",
    "-webkit-border-bottom-right-radius", "-webkit-border-bottom-left-radius", "-webkit-transform",
    "-webkit-transform-origin", "-webkit-perspective", "-webkit-transition", "-webkit-animation",
    "-webkit-user-select", "-webkit-box-sizing", "-webkit-appearance", "-webkit-line-clamp",
    "-webkit-align-content", "-webkit-align-items", "-webkit-align-self", "-webkit-flex",
    "-webkit-flex-basis", "-webkit-flex-direction", "-webkit-flex-flow", "-webkit-flex-grow",
    "-webkit-flex-shrink", "-webkit-flex-wrap", "-webkit-justify-content", "-webkit-order",
    "-webkit-box-orient", "-webkit-box-direction", "-webkit-background-clip",
    "-moz-animation", "-moz-transform", "-moz-box-sizing", "-moz-appearance",
];

fn isSkipPropForAll(p: []const u8): bool {
    if (p.len > 0 && p[0] == '-') return true;
    for (sp of ALL_SKIP_PROPS) {
        if (std.mem.eql(u8, p, sp)) return true;
    }
    for (entry of SHORTHAND_EXPAND_ENTRIES) {
        if (std.mem.eql(u8, p, std.mem.span(entry.name))) return true;
    }
    return false;
}

@c fn qjs_obj_prop_lookup(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsUndefined();
    const obj = unsafe { func_data[0] };
    let k_len: usize = 0;
    const k_ptr = JS_ToCStringLen2(ctx, &k_len, unsafe { argv[0] }, 0);
    if (k_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, k_ptr);
    return JS_GetPropertyStr(ctx, obj, unsafe { @ptrCast(k_ptr.?) });
}

@c fn qjs_serializeShorthandMap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNewString(ctx, "");
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const ser_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_serializeShorthand");
    defer JS_FreeValue(ctx, ser_fn);
    if (!JS_IsFunction(ctx, ser_fn)) return jsNewString(ctx, "");
    let data_arr: [1]JSValue = [unsafe { argv[1] }];
    const lookup_fn = JS_NewCFunctionData2(
        ctx,
        qjs_obj_prop_lookup,
        "lookup",
        1,
        0,
        1,
        unsafe { @ptrCast(&data_arr) },
    );
    defer JS_FreeValue(ctx, lookup_fn);
    let call_args: [2]JSValue = [unsafe { argv[0] }, lookup_fn];
    return JS_Call(ctx, ser_fn, global_obj, 2, unsafe { @ptrCast(&call_args) });
}

// ============================================================================
// 4. normalizeUrlModifiersStr & normalizeCssUrlCalls
// ============================================================================

struct UrlMod {
    order: u8,
    idx: usize,
    tok: []const u8,
}

fn normalizeIntegritySingleQuotes(alloc: std.mem.Allocator, tok: []const u8): []const u8 {
    // Match /^(integrity\(\s*)'([^']*)'(\s*\))$/i
    if (tok.len < 13) return tok;
    if (!startsWithIgnoreCase(tok, "integrity(")) return tok;
    if (tok[tok.len - 1] != ')') return tok;
    let p: usize = 10;
    while (p < tok.len - 1 && isCssWs(tok[p])) : (p += 1) {}
    if (p >= tok.len - 1 || tok[p] != '\'') return tok;
    const q1 = p;
    p += 1;
    const inner_start = p;
    while (p < tok.len - 1 && tok[p] != '\'') : (p += 1) {}
    if (p >= tok.len - 1 || tok[p] != '\'') return tok;
    const inner_end = p;
    p += 1;
    const tail_start = p;
    while (p < tok.len - 1 && isCssWs(tok[p])) : (p += 1) {}
    if (p != tok.len - 1) return tok;
    return std.fmt.allocPrint(alloc, "integrity({s}\"{s}\"{s})", .{
        tok[10..q1],
        tok[inner_start..inner_end],
        tok[tail_start..tok.len - 1],
    }) catch tok;
}

fn lessThanUrlMod(_: void, a: UrlMod, b: UrlMod): bool {
    if (a.order != b.order) return a.order < b.order;
    return a.idx < b.idx;
}

fn normalizeUrlModifiersStrCp(alloc: std.mem.Allocator, restRaw: []const u8): []const u8 {
    if (restRaw.len == 0) return "";
    let mods = ManagedVec<UrlMod>.init(alloc);
    defer mods.deinit();
    let i: usize = 0;
    const n = restRaw.len;
    while (i < n) {
        while (i < n && isCssWs(restRaw[i])) : (i += 1) {}
        if (i >= n) break;
        const start = i;
        let depth: usize = 0;
        let q: u8 = 0;
        while (i < n) {
            const ch = restRaw[i];
            if (q != 0) {
                if (ch == '\\' && i + 1 < n) {
                    i += 2;
                    continue;
                }
                if (ch == q) q = 0;
                i += 1;
                continue;
            }
            if (ch == '"' || ch == '\'') {
                q = ch;
                i += 1;
                continue;
            }
            if (ch == '(') {
                depth += 1;
                i += 1;
                continue;
            }
            if (ch == ')') {
                if (depth > 0) depth -= 1;
                i += 1;
                if (depth == 0) break;
                continue;
            }
            if (depth == 0 && isCssWs(ch)) break;
            i += 1;
        }
        const raw_tok = trimAscii(restRaw[start..i]);
        if (raw_tok.len == 0) continue;
        const norm_tok = normalizeIntegritySingleQuotes(alloc, raw_tok);
        let order: u8 = 3;
        let final_tok = norm_tok;
        if (startsWithIgnoreCase(norm_tok, "cross-origin(")) {
            order = 0;
            final_tok = toLowerAlloc(alloc, norm_tok);
        } else if (startsWithIgnoreCase(norm_tok, "integrity(")) {
            order = 1;
        } else if (startsWithIgnoreCase(norm_tok, "referrer-policy(")) {
            order = 2;
            final_tok = toLowerAlloc(alloc, norm_tok);
        } else {
            // Unknown <url-modifier>s are silently ignored and dropped from serialization.
            continue;
        }
        mods.push(UrlMod{ order: order, idx: mods.items.len, tok: final_tok }) catch {};
    }
    if (mods.items.len == 0) return "";
    std.mem.sort(UrlMod, mods.items, {}, lessThanUrlMod);
    let out = OwnedBytes.init(alloc);
    let mi: usize = 0;
    while (mi < mods.items.len) : (mi += 1) {
        if (mi > 0) out.appendByte(' ') catch {};
        out.appendSlice(mods.items[mi].tok) catch {};
    }
    return out.toOwnedSlice() catch "";
}

fn containsUrlCallIgnoreCase(s: []const u8): bool {
    if (s.len < 4) return false;
    let i: usize = 0;
    while (i + 4 <= s.len) : (i += 1) {
        if ((s[i] == 'u' || s[i] == 'U') &&
            (s[i + 1] == 'r' || s[i + 1] == 'R') &&
            (s[i + 2] == 'l' || s[i + 2] == 'L') &&
            s[i + 3] == '(')
        {
            return true;
        }
    }
    return false;
}

fn normalizeCssUrlCallsCp(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    str: []const u8,
    has_transform: bool,
    transform_fn: JSValue,
): []const u8 {
    if (!containsUrlCallIgnoreCase(str)) return str;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    const n = str.len;
    let outerQ: u8 = 0;
    while (i < n) {
        const ch = str[i];
        if (outerQ != 0) {
            out.appendByte(ch) catch {};
            if (ch == '\\' && i + 1 < n) {
                out.appendByte(str[i + 1]) catch {};
                i += 2;
                continue;
            }
            if (ch == outerQ) outerQ = 0;
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            outerQ = ch;
            out.appendByte(ch) catch {};
            i += 1;
            continue;
        }
        if ((ch == 'u' || ch == 'U') && i + 4 <= n && startsWithIgnoreCase(str[i..i + 4], "url(")) {
            const valid_prev = (i == 0) || !isIdentChar(str[i - 1]);
            if (valid_prev) {
                let j = i + 4;
                while (j < n && isCssWs(str[j])) : (j += 1) {}
                // Unwrap outer quote wrapper emitted by cssom_norm for url("..." modifiers...):
                // e.g. url(""http://..." cross-origin(anonymous)")
                let inner_slice: []const u8 = "";
                let using_unwrapped = false;
                let outer_end = j;
                if (j + 2 < n && str[j] == '"' && (str[j + 1] == '"' || str[j + 1] == '\'') && str[j + 2] != ')' && !isCssWs(str[j + 2])) {
                    const iq = str[j + 1];
                    let k = j + 2;
                    let iq_closed = false;
                    while (k < n) {
                        if (str[k] == '\\' && k + 1 < n) {
                            k += 2;
                            continue;
                        }
                        if (str[k] == iq) {
                            iq_closed = true;
                            k += 1;
                            break;
                        }
                        k += 1;
                    }
                    if (iq_closed) {
                        let depth_u: usize = 1;
                        let rq_u: u8 = 0;
                        while (k < n && depth_u > 0) {
                            const rc = str[k];
                            if (rq_u != 0) {
                                if (rc == '\\' && k + 1 < n) {
                                    k += 2;
                                    continue;
                                }
                                if (rc == rq_u) rq_u = 0;
                                k += 1;
                                continue;
                            }
                            if (rc == '"' || rc == '\'') {
                                if (rc == '"' && depth_u == 1) {
                                    let peek = k + 1;
                                    while (peek < n && isCssWs(str[peek])) : (peek += 1) {}
                                    if (peek < n && str[peek] == ')') {
                                        inner_slice = str[j + 1 .. k];
                                        outer_end = peek + 1;
                                        using_unwrapped = true;
                                        break;
                                    }
                                }
                                rq_u = rc;
                                k += 1;
                                continue;
                            }
                            if (rc == '(') {
                                depth_u += 1;
                            } else if (rc == ')') {
                                depth_u -= 1;
                                if (depth_u == 0) break;
                            }
                            k += 1;
                        }
                    }
                }
                let rawUrl: []const u8 = "";
                let restRaw: []const u8 = "";
                if (using_unwrapped) {
                    let uj: usize = 0;
                    const uq = inner_slice[0];
                    uj = 1;
                    const uStart = uj;
                    while (uj < inner_slice.len) {
                        if (inner_slice[uj] == '\\' && uj + 1 < inner_slice.len) {
                            uj += 2;
                            continue;
                        }
                        if (inner_slice[uj] == uq) break;
                        uj += 1;
                    }
                    rawUrl = inner_slice[uStart..uj];
                    if (uj < inner_slice.len && inner_slice[uj] == uq) uj += 1;
                    restRaw = trimAscii(inner_slice[uj..]);
                    j = outer_end;
                } else {
                    if (j < n && (str[j] == '"' || str[j] == '\'')) {
                        const uq = str[j];
                        j += 1;
                        const uStart = j;
                        while (j < n) {
                            if (str[j] == '\\' && j + 1 < n) {
                                j += 2;
                                continue;
                            }
                            if (str[j] == uq) break;
                            j += 1;
                        }
                        rawUrl = str[uStart..j];
                        if (j < n && str[j] == uq) j += 1;
                    } else {
                        const uStart = j;
                        while (j < n && !isCssWs(str[j]) && str[j] != ')') : (j += 1) {}
                        rawUrl = str[uStart..j];
                    }
                    const restStart = j;
                    let depth: usize = 1;
                    let rq: u8 = 0;
                    while (j < n && depth > 0) {
                        const rc = str[j];
                        if (rq != 0) {
                            if (rc == '\\' && j + 1 < n) {
                                j += 2;
                                continue;
                            }
                            if (rc == rq) rq = 0;
                            j += 1;
                            continue;
                        }
                        if (rc == '"' || rc == '\'') {
                            rq = rc;
                            j += 1;
                            continue;
                        }
                        if (rc == '(') {
                            depth += 1;
                        } else if (rc == ')') {
                            depth -= 1;
                            if (depth == 0) break;
                        }
                        j += 1;
                    }
                    restRaw = trimAscii(str[restStart..j]);
                    if (j < n && str[j] == ')') j += 1;
                }
                let finalUrl = rawUrl;
                if (has_transform) {
                    let arg_arr: [1]JSValue = [jsNewString(ctx, rawUrl)];
                    defer JS_FreeValue(ctx, arg_arr[0]);
                    const res_val = JS_Call(ctx, transform_fn, jsUndefined(), 1, unsafe { @ptrCast(&arg_arr) });
                    defer JS_FreeValue(ctx, res_val);
                    if (t_s := jsValToAllocSlice(ctx, res_val, alloc)) {
                        finalUrl = t_s;
                    }
                }
                const normRest = if (restRaw.len > 0) normalizeUrlModifiersStrCp(alloc, restRaw) else "";
                out.appendSlice("url(\"") catch {};
                out.appendSlice(finalUrl) catch {};
                out.appendByte('"') catch {};
                if (normRest.len > 0) {
                    out.appendByte(' ') catch {};
                    out.appendSlice(normRest) catch {};
                }
                out.appendByte(')') catch {};
                i = j;
                continue;
            }
        }
        out.appendByte(ch) catch {};
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return str;
    return owned;
}

@c fn qjs_normalizeCssUrlCalls(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "undefined");
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const s = jsValToAllocSlice(ctx, unsafe { argv[0] }, alloc) ?? return jsNewString(ctx, "");
    const has_transform = argc >= 2 && JS_IsFunction(ctx, unsafe { argv[1] });
    const transform_fn = if (has_transform) unsafe { argv[1] } else jsUndefined();
    const out = normalizeCssUrlCallsCp(ctx, alloc, s, has_transform, transform_fn);
    return jsNewString(ctx, out);
}

// ============================================================================
// Registration
// ============================================================================

pub fn registerCssomShorthandTok(ctx: *JSContext, global: JSValue) {
    defineMethod(ctx, global, "__capsurf_parseContainIntrinsicSize", qjs_parseContainIntrinsicSize, 1);
    defineMethod(ctx, global, "__capsurf_splitCssTokens", qjs_splitCssTokens, 1);
    defineMethod(ctx, global, "__capsurf_serializeShorthandMap", qjs_serializeShorthandMap, 2);
    defineMethod(ctx, global, "__capsurf_normalizeCssUrlCalls", qjs_normalizeCssUrlCalls, 2);

    // Mount __capsurf_shorthandLonghands
    const sh_obj = JS_NewObject(ctx);
    for (entry of SHORTHAND_EXPAND_ENTRIES) {
        const arr = JS_NewArray(ctx);
        let li: usize = 0;
        while (li < entry.longhands.len) : (li += 1) {
            * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(li)), jsNewString(ctx, entry.longhands[li]));
        }
        * = JS_SetPropertyStr(ctx, sh_obj, entry.name, arr);
    }
    * = JS_SetPropertyStr(ctx, global, "__capsurf_shorthandLonghands", sh_obj);

    // Mount __capsurf_allExpandLonghands
    const all_arr = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    for (prop of STANDARD_CSS_PROPS_LIST) {
        if (isSkipPropForAll(prop)) continue;
        * = JS_SetPropertyUint32(ctx, all_arr, out_idx, jsNewString(ctx, prop));
        out_idx += 1;
    }
    * = JS_SetPropertyStr(ctx, global, "__capsurf_allExpandLonghands", all_arr);
}
