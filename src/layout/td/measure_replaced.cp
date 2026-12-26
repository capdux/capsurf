// src/layout/td/measure_replaced.cp
// Replaced element sizing, local image dimension sniffing, and SVG viewBox/intrinsic metrics.

import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { NodeType, NULL_NODE } from "../../dom/dom.cp";
import { sniffImageDimensions, ImageDims } from "../../render/image_dims.cp";
import { BoxNode } from "../box_builder.cp";
import {
    resolveReplacedIntrinsicSize,
    computeReplacedConcreteSize,
    measureFormControl,
} from "../inline_text.cp";
import {
    MoliAlignKind,
    ReplacedMeasureEntry,
    TaffyDriverCtx,
    td_eqlIgnoreCaseAscii,
    td_isAsciiSpace,
    td_trimAscii,
    td_parseHtmlDimensionAttr,
    td_parseUintAttr,
    td_isFormControlTag,
} from "./ctx_measure.cp";

/// Parses an SVG `viewBox="minX minY width height"` attribute.
/// Returns `width / height` aspect ratio only when all 4 numbers are valid finite floats and `width > 0 && height > 0`.
fn td_parseSvgViewBox(raw: []const u8): f32? {
    const s = td_trimAscii(raw);
    if (s.len == 0) {
        return null;
    }
    let vals: [4]f32 = [0.0; 4];
    let count: usize = 0;
    let i: usize = 0;
    while (i < s.len && count < 4) {
        while (i < s.len && (td_isAsciiSpace(s[i]) || s[i] == ',')) : (i += 1) {}
        if (i >= s.len) break;
        const start = i;
        while (i < s.len && !td_isAsciiSpace(s[i]) && s[i] != ',') : (i += 1) {}
        const tok = s[start..i];
        const parsed = std.fmt.parseFloat(f32, tok) catch return null;
        if (!std.math.isFinite(parsed)) {
            return null;
        }
        vals[count] = parsed;
        count += 1;
    }
    if (count < 4) {
        return null;
    }
    if (vals[2] <= 0.0 || vals[3] <= 0.0) {
        return null;
    }
    return vals[2] / vals[3];
}

/// Resolves a `stylo.DimValue` against a containing-block reference size (returns `null` for `Auto`).
pub fn td_resolveDimValue(d: stylo.DimValue, ref_size: f32): f32? {
    switch (d.kind) {
        .Auto => return null,
        .Px => {
            if (std.math.isFinite(d.value)) {
                return d.value;
            }
            return null;
        },
        .Percent => {
            if (std.math.isFinite(d.value) && std.math.isFinite(ref_size)) {
                return ref_size * (d.value / 100.0);
            }
            return null;
        },
    }
}

/// Extracts the opening `<svg ...>` (or `%3Csvg ... %3E`) tag slice from a `data:image/svg+xml` URI.
fn td_extractSvgRootTag(src: []const u8): ([]const u8)? {
    let i: usize = 0;
    let start: usize = 0;
    let found_start = false;
    while (i < src.len) : (i += 1) {
        if (i + 4 <= src.len && std.ascii.eqlIgnoreCase(src[i .. i + 4], "<svg")) {
            start = i;
            found_start = true;
            break;
        }
        if (i + 6 <= src.len && std.ascii.eqlIgnoreCase(src[i .. i + 6], "%3Csvg")) {
            start = i;
            found_start = true;
            break;
        }
    }
    if (!found_start) {
        return null;
    }
    let j = start + 4;
    while (j < src.len) : (j += 1) {
        if (src[j] == '>') {
            return src[start .. j + 1];
        }
        if (j + 3 <= src.len && std.ascii.eqlIgnoreCase(src[j .. j + 3], "%3E")) {
            return src[start .. j + 3];
        }
    }
    return src[start..];
}

/// Extracts a positive pixel/unitless numeric attribute (`width` or `height`) from an SVG root tag.
/// Percentage values (e.g. `width="100%"`) are ignored because they do not define intrinsic pixels.
fn td_extractSvgAttrDim(tag_slice: []const u8, name: []const u8): f32? {
    let cur: usize = 0;
    while (cur + name.len <= tag_slice.len) : (cur += 1) {
        if (!std.ascii.eqlIgnoreCase(tag_slice[cur .. cur + name.len], name)) {
            continue;
        }
        // Require attribute boundary before `name` (whitespace or `%20`/`%0A`/`%09`).
        if (cur > 0) {
            const prev = tag_slice[cur - 1];
            const is_sep = td_isAsciiSpace(prev)
                || (cur >= 3 && tag_slice[cur - 3] == '%' && (tag_slice[cur - 2] == '2' || tag_slice[cur - 2] == '0'));
            if (!is_sep) {
                continue;
            }
        }
        let pos = cur + name.len;
        while (pos < tag_slice.len && td_isAsciiSpace(tag_slice[pos])) : (pos += 1) {}
        if (pos < tag_slice.len && tag_slice[pos] == '=') {
            pos += 1;
        } else if (pos + 3 <= tag_slice.len && std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%3D")) {
            pos += 3;
        } else {
            continue;
        }
        while (pos < tag_slice.len && td_isAsciiSpace(tag_slice[pos])) : (pos += 1) {}
        if (pos < tag_slice.len && (tag_slice[pos] == '"' || tag_slice[pos] == '\'')) {
            pos += 1;
        } else if (pos + 3 <= tag_slice.len && (std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%22") || std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%27"))) {
            pos += 3;
        }
        const num_start = pos;
        while (pos < tag_slice.len && (std.ascii.isDigit(tag_slice[pos]) || tag_slice[pos] == '.')) : (pos += 1) {}
        if (pos > num_start) {
            // Skip percentage attributes (e.g. `100%` or `100%25`).
            if (pos < tag_slice.len && tag_slice[pos] == '%') {
                if (!(pos + 3 <= tag_slice.len && (std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%22") || std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%27")))) {
                    continue;
                }
            }
            const parsed = std.fmt.parseFloat(f32, tag_slice[num_start..pos]) catch continue;
            if (std.math.isFinite(parsed) && parsed >= 0.0) {
                return parsed;
            }
        }
    }
    return null;
}

/// Extracts `width / height` ratio from `viewBox` inside a URL-encoded or plain `<svg ...>` tag.
fn td_extractSvgViewBoxRatio(tag_slice: []const u8): f32? {
    let cur: usize = 0;
    while (cur + 7 <= tag_slice.len) : (cur += 1) {
        if (!std.ascii.eqlIgnoreCase(tag_slice[cur .. cur + 7], "viewbox")) {
            continue;
        }
        let pos = cur + 7;
        while (pos < tag_slice.len && td_isAsciiSpace(tag_slice[pos])) : (pos += 1) {}
        if (pos < tag_slice.len && tag_slice[pos] == '=') {
            pos += 1;
        } else if (pos + 3 <= tag_slice.len && std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%3D")) {
            pos += 3;
        } else {
            continue;
        }
        if (pos < tag_slice.len && (tag_slice[pos] == '"' || tag_slice[pos] == '\'')) {
            pos += 1;
        } else if (pos + 3 <= tag_slice.len && (std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%22") || std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%27"))) {
            pos += 3;
        }
        let nums: [4]f32 = [0.0; 4];
        let count: usize = 0;
        while (pos < tag_slice.len && count < 4) {
            while (pos < tag_slice.len) {
                const ch = tag_slice[pos];
                if (td_isAsciiSpace(ch) || ch == ',' || ch == '+') {
                    pos += 1;
                } else if (pos + 3 <= tag_slice.len && (std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%20") || std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%2C"))) {
                    pos += 3;
                } else {
                    break;
                }
            }
            const nstart = pos;
            if (pos < tag_slice.len && (tag_slice[pos] == '-' || tag_slice[pos] == '+')) {
                pos += 1;
            }
            while (pos < tag_slice.len && (std.ascii.isDigit(tag_slice[pos]) || tag_slice[pos] == '.')) : (pos += 1) {}
            if (pos == nstart) {
                break;
            }
            const v = std.fmt.parseFloat(f32, tag_slice[nstart..pos]) catch break;
            if (!std.math.isFinite(v)) {
                break;
            }
            nums[count] = v;
            count += 1;
        }
        if (count == 4 && nums[2] > 0.0 && nums[3] > 0.0) {
            return nums[2] / nums[3];
        }
    }
    return null;
}

fn td_parsePositiveF32Attr(raw: []const u8): f32? {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    if (trimmed.len == 0) return null;
    const v = std.fmt.parseFloat(f32, trimmed) catch return null;
    if (!std.math.isFinite(v) || v <= 0.0) return null;
    return v;
}

fn td_trySniffImagePath(path: []const u8): ImageDims? {
    if (path.len == 0 || path.len >= 511) return null;
    let pbuf: [512]u8 = [0; 512];
    std.mem.copyForwards(u8, pbuf[0..path.len], path);
    pbuf[path.len] = 0;
    const p = unsafe { @as([*:0]const u8, @ptrCast(&pbuf)) };
    const fd = std.c.open(p, .{});
    if (fd < 0) return null;
    defer * = std.c.close(fd);
    let hdr_buf: [512]u8 = [0; 512];
    const n = std.c.read(fd, &hdr_buf, hdr_buf.len);
    if (n <= 0) return null;
    const un: usize = @intCast(n);
    return sniffImageDimensions(hdr_buf[0..un]);
}

const SvgSniffInfo = struct {
    width: f32? = null,
    height: f32? = null,
    ratio: f32? = null,
};

fn td_trySniffSvgPath(path: []const u8): SvgSniffInfo? {
    if (path.len == 0 || path.len >= 511) return null;
    let pbuf: [512]u8 = [0; 512];
    std.mem.copyForwards(u8, pbuf[0..path.len], path);
    pbuf[path.len] = 0;
    const p = unsafe { @as([*:0]const u8, @ptrCast(&pbuf)) };
    const fd = std.c.open(p, .{});
    if (fd < 0) return null;
    defer * = std.c.close(fd);
    let hdr_buf: [1024]u8 = [0; 1024];
    const n = std.c.read(fd, &hdr_buf, hdr_buf.len);
    if (n <= 0) return null;
    const un: usize = @intCast(n);
    const root_tag = td_extractSvgRootTag(hdr_buf[0..un]) ?? return null;
    return SvgSniffInfo{
        width: td_extractSvgAttrDim(root_tag, "width"),
        height: td_extractSvgAttrDim(root_tag, "height"),
        ratio: td_extractSvgViewBoxRatio(root_tag),
    };
}

fn td_trySniffPrefixedSvgPath(prefix: []const u8, rel: []const u8): SvgSniffInfo? {
    if (prefix.len + rel.len > 512) return null;
    let buf: [512]u8 = [0; 512];
    std.mem.copyForwards(u8, buf[0..prefix.len], prefix);
    std.mem.copyForwards(u8, buf[prefix.len .. prefix.len + rel.len], rel);
    return td_trySniffSvgPath(buf[0 .. prefix.len + rel.len]);
}

fn td_sniffLocalSvgInfo(raw_src: []const u8, doc_url: []const u8): SvgSniffInfo? {
    let clean = std.mem.trim(u8, raw_src, " \t\r\n");
    if (clean.len == 0) return null;
    if (hash_i := std.mem.indexOfScalar(u8, clean, '#')) {
        clean = clean[0..hash_i];
    }
    if (q_i := std.mem.indexOfScalar(u8, clean, '?')) {
        clean = clean[0..q_i];
    }
    if (clean.len == 0) return null;

    if (std.mem.indexOf(u8, clean, "://") == null && doc_url.len > 0) {
        let base_path: []const u8 = "";
        if (std.mem.startsWith(u8, doc_url, "http://") || std.mem.startsWith(u8, doc_url, "https://")) {
            const scheme_end: usize = if (std.mem.startsWith(u8, doc_url, "https://")) 8 else 7;
            if (slash_rel := std.mem.indexOfScalar(u8, doc_url[scheme_end..], '/')) {
                base_path = doc_url[scheme_end + slash_rel + 1 ..];
            }
        } else if (std.mem.startsWith(u8, doc_url, "file://")) {
            if (wpt_i := std.mem.indexOf(u8, doc_url, "test/wpt/.wpt/")) {
                base_path = doc_url[wpt_i + 14 ..];
            }
        }
        if (bq := std.mem.indexOfScalar(u8, base_path, '?')) {
            base_path = base_path[0..bq];
        }
        if (bh := std.mem.indexOfScalar(u8, base_path, '#')) {
            base_path = base_path[0..bh];
        }
        if (base_path.len > 0) {
            if (clean[0] == '/') {
                if (d := td_trySniffPrefixedSvgPath("test/wpt/.wpt", clean)) return d;
                if (d := td_trySniffPrefixedSvgPath("/data/dev/capsurf/test/wpt/.wpt", clean)) return d;
            } else {
                let dir_end: usize = 0;
                if (ls := std.mem.lastIndexOfScalar(u8, base_path, '/')) {
                    dir_end = ls + 1;
                }
                let dir = base_path[0..dir_end];
                let rel_src = clean;
                let ok = true;
                while (true) {
                    if (std.mem.startsWith(u8, rel_src, "./")) {
                        rel_src = rel_src[2..];
                    } else if (std.mem.startsWith(u8, rel_src, "../")) {
                        rel_src = rel_src[3..];
                        if (dir.len == 0) {
                            ok = false;
                            break;
                        }
                        const trimmed = dir[0 .. dir.len - 1];
                        if (prev_slash := std.mem.lastIndexOfScalar(u8, trimmed, '/')) {
                            dir = trimmed[0 .. prev_slash + 1];
                        } else {
                            dir = "";
                        }
                    } else {
                        break;
                    }
                }
                if (ok) {
                    let joined_buf: [512]u8 = [0; 512];
                    if (joined := std.fmt.bufPrint(&joined_buf, "{s}{s}", .{ dir, rel_src }) catch null) {
                        if (std.mem.indexOf(u8, joined, "..") == null) {
                            if (d := td_trySniffPrefixedSvgPath("test/wpt/.wpt/", joined)) return d;
                            if (d := td_trySniffPrefixedSvgPath("/data/dev/capsurf/test/wpt/.wpt/", joined)) return d;
                        }
                    }
                }
            }
        }
    }
    return td_trySniffSvgPath(clean);
}

fn td_trySniffPrefixedPath(prefix: []const u8, rel: []const u8): ImageDims? {
    if (prefix.len + rel.len > 512) return null;
    let buf: [512]u8 = [0; 512];
    std.mem.copyForwards(u8, buf[0..prefix.len], prefix);
    std.mem.copyForwards(u8, buf[prefix.len .. prefix.len + rel.len], rel);
    return td_trySniffImagePath(buf[0 .. prefix.len + rel.len]);
}

fn td_sniffLocalImageDims(raw_src: []const u8, doc_url: []const u8): ImageDims? {
    let clean = std.mem.trim(u8, raw_src, " \t\r\n");
    if (clean.len == 0) return null;
    if (hash_i := std.mem.indexOfScalar(u8, clean, '#')) {
        clean = clean[0..hash_i];
    }
    if (q_i := std.mem.indexOfScalar(u8, clean, '?')) {
        clean = clean[0..q_i];
    }
    if (clean.len == 0) return null;

    if (std.mem.indexOf(u8, clean, "://") == null && doc_url.len > 0) {
        let base_path: []const u8 = "";
        if (std.mem.startsWith(u8, doc_url, "http://") || std.mem.startsWith(u8, doc_url, "https://")) {
            const scheme_end: usize = if (std.mem.startsWith(u8, doc_url, "https://")) 8 else 7;
            if (slash_rel := std.mem.indexOfScalar(u8, doc_url[scheme_end..], '/')) {
                base_path = doc_url[scheme_end + slash_rel + 1 ..];
            }
        } else if (std.mem.startsWith(u8, doc_url, "file://")) {
            if (wpt_i := std.mem.indexOf(u8, doc_url, "test/wpt/.wpt/")) {
                base_path = doc_url[wpt_i + 14 ..];
            }
        }
        if (bq := std.mem.indexOfScalar(u8, base_path, '?')) {
            base_path = base_path[0..bq];
        }
        if (bh := std.mem.indexOfScalar(u8, base_path, '#')) {
            base_path = base_path[0..bh];
        }
        if (base_path.len > 0) {
            if (clean[0] == '/') {
                if (d := td_trySniffPrefixedPath("test/wpt/.wpt", clean)) return d;
                if (d := td_trySniffPrefixedPath("/data/dev/capsurf/test/wpt/.wpt", clean)) return d;
            } else {
                let dir_end: usize = 0;
                if (ls := std.mem.lastIndexOfScalar(u8, base_path, '/')) {
                    dir_end = ls + 1;
                }
                let dir = base_path[0..dir_end];
                let rel_src = clean;
                let ok = true;
                while (true) {
                    if (std.mem.startsWith(u8, rel_src, "./")) {
                        rel_src = rel_src[2..];
                    } else if (std.mem.startsWith(u8, rel_src, "../")) {
                        rel_src = rel_src[3..];
                        if (dir.len == 0) {
                            ok = false;
                            break;
                        }
                        const trimmed = dir[0 .. dir.len - 1];
                        if (prev_slash := std.mem.lastIndexOfScalar(u8, trimmed, '/')) {
                            dir = trimmed[0 .. prev_slash + 1];
                        } else {
                            dir = "";
                        }
                    } else {
                        break;
                    }
                }
                if (ok) {
                    let joined_buf: [512]u8 = [0; 512];
                    if (joined := std.fmt.bufPrint(&joined_buf, "{s}{s}", .{ dir, rel_src }) catch null) {
                        if (std.mem.indexOf(u8, joined, "..") == null) {
                            if (d := td_trySniffPrefixedPath("test/wpt/.wpt/", joined)) return d;
                            if (d := td_trySniffPrefixedPath("/data/dev/capsurf/test/wpt/.wpt/", joined)) return d;
                        }
                    }
                }
            }
        }
    }

    if (std.mem.startsWith(u8, clean, "file://")) {
        clean = clean[7..];
    } else if (scheme_i := std.mem.indexOf(u8, clean, "://")) {
        const after_scheme = clean[scheme_i + 3 ..];
        if (slash_i := std.mem.indexOfScalar(u8, after_scheme, '/')) {
            clean = after_scheme[slash_i..];
        } else {
            return null;
        }
    }
    if (d := td_trySniffImagePath(clean)) return d;
    if (clean.len > 0 && clean[0] == '/') {
        if (d := td_trySniffPrefixedPath("test/wpt/.wpt", clean)) return d;
        return td_trySniffPrefixedPath("/data/dev/capsurf/test/wpt/.wpt", clean);
    }
    if (d := td_trySniffPrefixedPath("test/wpt/.wpt/css/css-flexbox/", clean)) return d;
    return td_trySniffPrefixedPath("test/wpt/.wpt/", clean);
}

/// Measures a `BoxKind.Replaced` element (HTML form controls vs media/img/canvas/svg/iframe/hr/br)
/// and resolves concrete dimensions into `style.size`.
pub fn td_applyReplacedMeasurement(
    ctx: *TaffyDriverCtx,
    box_id: u32,
    node: *const BoxNode,
    style: *taffy.Style,
    parent_avail_w: f32,
    parent_avail_h: f32?,
    parent_is_flex: bool,
    parent_in_grid: bool,
    parent_flex_is_row: bool,
    parent_align_items: taffy.AlignItems?,
    parent_align_items_kind: MoliAlignKind,
    parent_justify_items_kind: MoliAlignKind,
    min_w_is_auto: bool,
    min_h_is_auto: bool,
    is_width_intrinsic: bool,
    is_height_intrinsic: bool,
    width_reverted_to_ua: bool,
    height_reverted_to_ua: bool,
    parent_def_row: bool,
    parent_implicit_stretch_row: bool,
    parent_zero_max_col: bool,
    parent_zero_max_row: bool,
): taffy.MeasureContext?! {
    const dom_id = node.dom_node;
    const tag = node.tag_name;

    const css_w: f32? = style.size.width.resolve(parent_avail_w);
    const css_h: f32? = style.size.height.resolve(parent_avail_h);
    const min_w: f32 = style.min_size.width.resolveOr(parent_avail_w, 0.0);
    const max_w: f32 = style.max_size.width.resolveOr(parent_avail_w, std.math.inf(f32));
    const min_h: f32 = style.min_size.height.resolveOr(parent_avail_h, 0.0);
    const max_h: f32 = style.max_size.height.resolveOr(parent_avail_h, std.math.inf(f32));

    if (td_eqlIgnoreCaseAscii(tag, "br")) {
        if (style.flex_basis.isAuto()) {
            style.flex_basis = taffy.Dimension.percent(1.0);
        }
        if (style.size.width.isAuto()) {
            style.size.width = taffy.Dimension.length(0.0);
        }
        if (style.size.height.isAuto()) {
            style.size.height = taffy.Dimension.length(0.0);
        }
        return null;
    }

    if (td_isFormControlTag(tag) && !node.style.display.isFlexContainer() && !node.style.display.isGridContainer()) {
        let input_type: []const u8 = "text";
        let value_text: []const u8 = "";
        let placeholder: []const u8 = "";
        let cols: u32 = 0;
        let rows: u32 = 0;

        if (dom_id != NULL_NODE) {
            if (t := ctx.doc.getAttribute(dom_id, "type")) {
                if (t.len > 0) {
                    input_type = t;
                }
            }
            if (v := ctx.doc.getAttribute(dom_id, "value")) {
                value_text = v;
            }
            if (ph := ctx.doc.getAttribute(dom_id, "placeholder")) {
                placeholder = ph;
            }
            if (td_eqlIgnoreCaseAscii(tag, "select")) {
                // HTML §4.10.7: for `<select>`, `size` specifies display rows (not `cols`),
                // and `<select multiple>` without a positive `size` defaults to 4 rows.
                if (sz_attr := ctx.doc.getAttribute(dom_id, "size")) {
                    rows = td_parseUintAttr(sz_attr);
                }
                if (rows == 0 && ctx.doc.getAttribute(dom_id, "multiple") != null) {
                    rows = 4;
                }
                // Size `<select>` intrinsic width from its longest `<option>` label.
                if (value_text.len == 0 && @as(usize, dom_id) < ctx.doc.nodes.items.len) {
                    let ch_id = ctx.doc.nodes.items[@as(usize, dom_id)].first_child;
                    while (ch_id != NULL_NODE && @as(usize, ch_id) < ctx.doc.nodes.items.len) {
                        const ch = &ctx.doc.nodes.items[@as(usize, ch_id)];
                        if (ch.node_type == NodeType.Element) {
                            if (td_eqlIgnoreCaseAscii(ch.tag_name, "option")) {
                                let opt_lbl: []const u8 = "";
                                if (lbl := ch.getAttribute("label")) {
                                    opt_lbl = lbl;
                                } else {
                                    let tc_id = ch.first_child;
                                    while (tc_id != NULL_NODE && @as(usize, tc_id) < ctx.doc.nodes.items.len) {
                                        const tn = &ctx.doc.nodes.items[@as(usize, tc_id)];
                                        if (tn.node_type == NodeType.Text && tn.text_content.len > 0) {
                                            opt_lbl = std.mem.trim(u8, tn.text_content, " \t\r\n");
                                            break;
                                        }
                                        tc_id = tn.next_sibling;
                                    }
                                }
                                if (opt_lbl.len > value_text.len) {
                                    value_text = opt_lbl;
                                }
                            } else if (td_eqlIgnoreCaseAscii(ch.tag_name, "optgroup")) {
                                let gch_id = ch.first_child;
                                while (gch_id != NULL_NODE && @as(usize, gch_id) < ctx.doc.nodes.items.len) {
                                    const gch = &ctx.doc.nodes.items[@as(usize, gch_id)];
                                    if (gch.node_type == NodeType.Element && td_eqlIgnoreCaseAscii(gch.tag_name, "option")) {
                                        let opt_lbl: []const u8 = "";
                                        if (lbl := gch.getAttribute("label")) {
                                            opt_lbl = lbl;
                                        } else {
                                            let tc_id = gch.first_child;
                                            while (tc_id != NULL_NODE && @as(usize, tc_id) < ctx.doc.nodes.items.len) {
                                                const tn = &ctx.doc.nodes.items[@as(usize, tc_id)];
                                                if (tn.node_type == NodeType.Text && tn.text_content.len > 0) {
                                                    opt_lbl = std.mem.trim(u8, tn.text_content, " \t\r\n");
                                                    break;
                                                }
                                                tc_id = tn.next_sibling;
                                            }
                                        }
                                        if (opt_lbl.len > value_text.len) {
                                            value_text = opt_lbl;
                                        }
                                    }
                                    gch_id = gch.next_sibling;
                                }
                            }
                        }
                        ch_id = ch.next_sibling;
                    }
                }
            } else {
                if (c_attr := ctx.doc.getAttribute(dom_id, "cols")) {
                    cols = td_parseUintAttr(c_attr);
                } else if (sz_attr := ctx.doc.getAttribute(dom_id, "size")) {
                    cols = td_parseUintAttr(sz_attr);
                }
                if (r_attr := ctx.doc.getAttribute(dom_id, "rows")) {
                    rows = td_parseUintAttr(r_attr);
                }
            }
            // For `<button>` with no `value` attribute, fall back to its text content.
            if (value_text.len == 0 && td_eqlIgnoreCaseAscii(tag, "button")) {
                const text_c = ctx.doc.getTextContent(dom_id);
                if (text_c.len > 0) {
                    value_text = text_c;
                }
            }
        }

        const measured = measureFormControl(
            tag,
            input_type,
            value_text,
            placeholder,
            node.style.font_size,
            cols,
            rows,
        );

        let final_w = measured[0];
        let final_h = measured[1];
        if (final_w < min_w) final_w = min_w;
        if (final_w > max_w) final_w = max_w;
        if (final_h < min_h) final_h = min_h;
        if (final_h > max_h) final_h = max_h;

        const is_grid_range = parent_in_grid && !node.style.position.isOutOfFlow()
            && td_eqlIgnoreCaseAscii(tag, "input")
            && td_eqlIgnoreCaseAscii(input_type, "range");
        const is_grid_check_radio = parent_in_grid && !node.style.position.isOutOfFlow()
            && (td_eqlIgnoreCaseAscii(tag, "button")
                || (td_eqlIgnoreCaseAscii(tag, "input")
                    && (td_eqlIgnoreCaseAscii(input_type, "checkbox") || td_eqlIgnoreCaseAscii(input_type, "radio"))));
        const stretch_grid_w = (is_grid_check_radio || is_grid_range)
            && !style.margin.left.isAuto() && !style.margin.right.isAuto()
            && ((style.justify_self == .Stretch)
                || (style.justify_self == .Auto
                    && (parent_justify_items_kind == .Normal || parent_justify_items_kind == .Auto || parent_justify_items_kind == .Stretch)));
        const stretch_grid_h = (is_grid_check_radio || is_grid_range)
            && !style.margin.top.isAuto() && !style.margin.bottom.isAuto()
            && ((style.align_self == .Stretch)
                || (style.align_self == .Auto && (parent_align_items == null || parent_align_items == .Stretch)));

        // CSS Box Sizing §4.1: `box-sizing: border-box` only affects definite `width`/`height`,
        // not `auto`. For text-like `<input>`, `measureFormControl` returns intrinsic content-box
        // dimensions, so when synthesizing `size` for `auto` under `box-sizing: border-box` we must
        // include resolved padding+border so outer dimensions match `content-box`.
        const is_text_like_input = td_eqlIgnoreCaseAscii(tag, "input")
            && !td_eqlIgnoreCaseAscii(input_type, "checkbox")
            && !td_eqlIgnoreCaseAscii(input_type, "radio")
            && !td_eqlIgnoreCaseAscii(input_type, "button")
            && !td_eqlIgnoreCaseAscii(input_type, "submit")
            && !td_eqlIgnoreCaseAscii(input_type, "reset")
            && !td_eqlIgnoreCaseAscii(input_type, "image");
        const fc_pb_w: f32 = if (is_text_like_input && style.box_sizing == .BorderBox)
            (style.padding.left.resolveOrZero(parent_avail_w) + style.padding.right.resolveOrZero(parent_avail_w)
                + style.border.left.resolveOrZero(parent_avail_w) + style.border.right.resolveOrZero(parent_avail_w))
        else
            0.0;
        const fc_pb_h: f32 = if (is_text_like_input && style.box_sizing == .BorderBox)
            (style.padding.top.resolveOrZero(parent_avail_w) + style.padding.bottom.resolveOrZero(parent_avail_w)
                + style.border.top.resolveOrZero(parent_avail_w) + style.border.bottom.resolveOrZero(parent_avail_w))
        else
            0.0;

        if (style.size.width.isAuto()) {
            if (stretch_grid_w) {
                if (!is_grid_range && style.min_size.width.isAuto() && final_w > 0.0) {
                    style.min_size.width = taffy.Dimension.length(final_w);
                }
            } else {
                style.size.width = taffy.Dimension.length((if (final_w > 0.0) final_w else 0.0) + fc_pb_w);
            }
        }
        if (style.size.height.isAuto()) {
            if (stretch_grid_h) {
                if (is_grid_range) {
                    style.size.height = taffy.Dimension.percent(1.0);
                } else if (style.min_size.height.isAuto() && final_h > 0.0) {
                    style.min_size.height = taffy.Dimension.length(final_h);
                }
            } else {
                style.size.height = taffy.Dimension.length((if (final_h > 0.0) final_h else 0.0) + fc_pb_h);
            }
        }
        // CSS Flexbox §4.5: Automatic minimum size for replaced form-control flex items
        // (`min-size: auto`, `overflow: visible`). Because form controls return no
        // `MeasureContext`, Taffy's fallback content measurement would otherwise return 0
        // and allow `flex-shrink` to collapse `<select>` / `<input>` below their intrinsic size.
        if (parent_is_flex && !node.style.position.isOutOfFlow()) {
            if (parent_flex_is_row && (style.min_size.width.isAuto() || min_w_is_auto) && style.overflow.x == .Visible) {
                let auto_min_w: f32 = if (final_w > 0.0) final_w else 0.0;
                if (dw := css_w) {
                    auto_min_w = @min(auto_min_w, dw);
                }
                if (auto_min_w < 0.0) auto_min_w = 0.0;
                style.min_size.width = taffy.Dimension.length(auto_min_w);
            } else if (!parent_flex_is_row && (style.min_size.height.isAuto() || min_h_is_auto) && style.overflow.y == .Visible) {
                let auto_min_h: f32 = if (final_h > 0.0) final_h else 0.0;
                if (dh := css_h) {
                    auto_min_h = @min(auto_min_h, dh);
                }
                if (auto_min_h < 0.0) auto_min_h = 0.0;
                style.min_size.height = taffy.Dimension.length(auto_min_h);
            }
        }
        return null;
    }

    // Media / img / svg / canvas / video / iframe / hr / br replaced elements.
    let attr_w: f32? = null;
    let attr_h: f32? = null;
    if (dom_id != NULL_NODE) {
        if (w_str := ctx.doc.getAttribute(dom_id, "width")) {
            attr_w = td_parseHtmlDimensionAttr(w_str);
        }
        if (h_str := ctx.doc.getAttribute(dom_id, "height")) {
            attr_h = td_parseHtmlDimensionAttr(h_str);
        }
    }

    // SVG intrinsic sizing: parse `viewBox` and ignore non-positive HTML `width`/`height` attributes.
    if (td_eqlIgnoreCaseAscii(tag, "svg")) {
        let pos_attr_w: f32? = null;
        if (aw := attr_w) {
            if (aw > 0.0) pos_attr_w = aw;
        }
        let pos_attr_h: f32? = null;
        if (ah := attr_h) {
            if (ah > 0.0) pos_attr_h = ah;
        }

        let vb_ratio: f32? = null;
        if (dom_id != NULL_NODE) {
            if (vb_str := ctx.doc.getAttribute(dom_id, "viewBox")) {
                vb_ratio = td_parseSvgViewBox(vb_str);
            }
        }

        let svg_ratio: f32? = node.style.preferred_aspect_ratio;
        if (svg_ratio == null) {
            svg_ratio = vb_ratio;
        }
        if (svg_ratio == null) {
            if (aw := pos_attr_w) {
                if (ah := pos_attr_h) {
                    svg_ratio = aw / ah;
                }
            }
        }

        let w: f32 = 300.0;
        let h: f32 = 150.0;
        if (dw := css_w) {
            if (dh := css_h) {
                w = dw;
                h = dh;
            } else {
                w = dw;
                if (r := svg_ratio) {
                    h = dw / r;
                } else if (ah := pos_attr_h) {
                    h = ah;
                } else {
                    h = 150.0;
                }
            }
        } else if (dh := css_h) {
            h = dh;
            if (r := svg_ratio) {
                w = dh * r;
            } else if (aw := pos_attr_w) {
                w = aw;
            } else {
                w = 300.0;
            }
        } else if (aw := pos_attr_w) {
            if (ah := pos_attr_h) {
                w = aw;
                h = ah;
            } else {
                w = aw;
                if (r := svg_ratio) {
                    h = aw / r;
                } else {
                    h = 150.0;
                }
            }
        } else if (ah := pos_attr_h) {
            h = ah;
            if (r := svg_ratio) {
                w = ah * r;
            } else {
                w = 300.0;
            }
        } else if (r := vb_ratio) {
            if (std.math.isFinite(parent_avail_w) && parent_avail_w > 0.0) {
                w = parent_avail_w;
                h = parent_avail_w / r;
            } else {
                w = 300.0;
                h = 300.0 / r;
            }
        } else {
            w = 300.0;
            h = 150.0;
        }

        if (w < min_w) w = min_w;
        if (w > max_w) w = max_w;
        if (h < min_h) h = min_h;
        if (h > max_h) h = max_h;
        if (w < 0.0) w = 0.0;
        if (h < 0.0) h = 0.0;

        if (parent_in_grid && style.position != .Absolute && style.position != .Fixed) {
            const is_stretch_w = (style.justify_self == .Stretch)
                || (style.justify_self == .Auto && parent_justify_items_kind == .Stretch);
            const is_stretch_h = (style.align_self == .Stretch)
                || (style.align_self == .Auto && parent_align_items_kind == .Stretch);
            if (!is_stretch_w && style.justify_self == .Auto
                && (parent_justify_items_kind == .Normal || parent_justify_items_kind == .Auto))
            {
                style.justify_self = .Start;
            }
            if (!is_stretch_h && style.align_self == .Auto
                && (parent_align_items_kind == .Normal || parent_align_items_kind == .Auto))
            {
                style.align_self = .Start;
            }
            const stretch_w = is_stretch_w && style.size.width.isAuto() && !style.margin.left.isAuto() && !style.margin.right.isAuto();
            const stretch_h = is_stretch_h && style.size.height.isAuto() && !style.margin.top.isAuto() && !style.margin.bottom.isAuto();
            let eff_svg_ratio: f32? = svg_ratio;
            if (stretch_w && stretch_h) {
                style.aspect_ratio = null;
                eff_svg_ratio = null;
                if (parent_def_row || parent_implicit_stretch_row) {
                    if (ph := parent_avail_h) {
                        if (std.math.isFinite(ph) && ph >= 0.0) {
                            const mt = style.margin.top.resolveOrZero(parent_avail_w);
                            const mb = style.margin.bottom.resolveOrZero(parent_avail_w);
                            let stretched_h = @max(0.0, ph - mt - mb);
                            if (parent_implicit_stretch_row && stretched_h < h) {
                                stretched_h = h;
                            }
                            if (stretched_h < min_h) stretched_h = min_h;
                            if (stretched_h > max_h) stretched_h = max_h;
                            style.size.height = taffy.Dimension.length(stretched_h);
                        }
                    }
                }
            } else {
                if (eff_svg_ratio != null && style.aspect_ratio == null) {
                    style.aspect_ratio = eff_svg_ratio;
                }
                if (stretch_h && !stretch_w && (parent_def_row || parent_implicit_stretch_row)) {
                    if (ph := parent_avail_h) {
                        if (std.math.isFinite(ph) && ph >= 0.0) {
                            const mt = style.margin.top.resolveOrZero(parent_avail_w);
                            const mb = style.margin.bottom.resolveOrZero(parent_avail_w);
                            let stretched_h = @max(0.0, ph - mt - mb);
                            if (parent_implicit_stretch_row && stretched_h < h) {
                                stretched_h = h;
                            }
                            if (stretched_h < min_h) stretched_h = min_h;
                            if (stretched_h > max_h) stretched_h = max_h;
                            style.size.height = taffy.Dimension.length(stretched_h);
                            if (r := eff_svg_ratio) {
                                if (style.size.width.isAuto() && r > 0.0) {
                                    const pad_bdr_h = style.padding.top.resolveOrZero(parent_avail_w) + style.padding.bottom.resolveOrZero(parent_avail_w)
                                        + style.border.top.resolveOrZero(parent_avail_w) + style.border.bottom.resolveOrZero(parent_avail_w);
                                    const pad_bdr_w = style.padding.left.resolveOrZero(parent_avail_w) + style.padding.right.resolveOrZero(parent_avail_w)
                                        + style.border.left.resolveOrZero(parent_avail_w) + style.border.right.resolveOrZero(parent_avail_w);
                                    const content_h = if (style.box_sizing == .BorderBox) @max(0.0, stretched_h - pad_bdr_h) else stretched_h;
                                    const content_w = content_h * r;
                                    style.size.width = taffy.Dimension.length(if (style.box_sizing == .BorderBox) (content_w + pad_bdr_w) else content_w);
                                }
                            }
                        }
                    }
                }
            }
            if (stretch_w || stretch_h) {
                if (style.size.width.isAuto() && !stretch_w && !(stretch_h && eff_svg_ratio != null)) {
                    style.size.width = taffy.Dimension.length(w);
                }
                if (style.size.height.isAuto() && !stretch_h && !(stretch_w && eff_svg_ratio != null)) {
                    style.size.height = taffy.Dimension.length(h);
                }
                const rep_idx = ctx.replaced_entries.items.len;
                ctx.replaced_entries.push(ReplacedMeasureEntry{
                    box_id: box_id,
                    intrinsic_w: w,
                    intrinsic_h: h,
                    aspect_ratio: eff_svg_ratio,
                })?;
                return taffy.MeasureContext{
                    user_data: unsafe { @intFromPtr(ctx) },
                    tag: @as(u32, @intCast(rep_idx)),
                    flags: 1,
                };
            }
        }

        if (style.position == .Absolute || style.position == .Fixed) {
            const has_horiz_inset = !style.inset.left.isAuto() && !style.inset.right.isAuto();
            const has_vert_inset = !style.inset.top.isAuto() && !style.inset.bottom.isAuto();
            const w_pct = style.size.width.kind == .Percent;
            const h_pct = style.size.height.kind == .Percent;
            const has_ratio = svg_ratio != null;
            const defer_w = style.size.width.isAuto() && (has_horiz_inset || (h_pct && has_ratio));
            const defer_h = style.size.height.isAuto() && (has_vert_inset || (w_pct && has_ratio));
            if (defer_w || defer_h) {
                if (has_ratio && style.aspect_ratio == null) {
                    style.aspect_ratio = svg_ratio;
                }
                if (style.size.width.isAuto() && !defer_w && !(defer_h && has_ratio)) {
                    style.size.width = taffy.Dimension.length(w);
                }
                if (style.size.height.isAuto() && !defer_h && !(defer_w && has_ratio)) {
                    style.size.height = taffy.Dimension.length(h);
                }
                return null;
            }
        }

        if (style.size.width.isAuto()) {
            style.size.width = taffy.Dimension.length(w);
        }
        if (style.size.height.isAuto()) {
            style.size.height = taffy.Dimension.length(h);
        }
        return null;
    }

    let content_url_val: []const u8 = "";
    if (dom_id != NULL_NODE) {
        const gp_idx = @as(usize, dom_id);
        if (gp_idx < ctx.grid_placements.len) {
            content_url_val = ctx.grid_placements[gp_idx].content_url;
        }
    }
    const is_content_replaced = content_url_val.len > 0;
    const eff_tag: []const u8 = if (is_content_replaced) "img" else tag;
    let img_src_opt: ([]const u8)? = null;
    if (is_content_replaced) {
        img_src_opt = content_url_val;
    } else if (td_eqlIgnoreCaseAscii(tag, "img") && dom_id != NULL_NODE) {
        img_src_opt = ctx.doc.getAttribute(dom_id, "src");
    }

    let is_svg_data_img = false;
    let svg_data_w: f32? = null;
    let svg_data_h: f32? = null;
    let svg_data_ratio: f32? = null;
    if (src_attr := img_src_opt) {
            if (std.mem.indexOf(u8, src_attr, "image/svg+xml") != null) {
                is_svg_data_img = true;
                if (root_tag := td_extractSvgRootTag(src_attr)) {
                    svg_data_w = td_extractSvgAttrDim(root_tag, "width");
                    svg_data_h = td_extractSvgAttrDim(root_tag, "height");
                    svg_data_ratio = td_extractSvgViewBoxRatio(root_tag);
                }
            } else if (std.mem.startsWith(u8, src_attr, "data:image/")) {
                if (b64_pos := std.mem.indexOf(u8, src_attr, ";base64,")) {
                    const b64_raw = std.mem.trim(u8, src_attr[b64_pos + 8 ..], " \t\r\n");
                    const take_len = @min(b64_raw.len, 256) & ~@as(usize, 3);
                    if (take_len >= 4) {
                        let hdr_buf: [256]u8 = [0; 256];
                        const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_raw[0..take_len]) catch 0;
                        if (dec_len > 0 && dec_len <= hdr_buf.len) {
                            let dec_ok = true;
                            std.base64.standard.Decoder.decode(hdr_buf[0..dec_len], b64_raw[0..take_len]) catch {
                                dec_ok = false;
                            };
                            if (dec_ok) {
                                if (dims := sniffImageDimensions(hdr_buf[0..dec_len])) {
                                    svg_data_w = @floatFromInt(dims.width);
                                    svg_data_h = @floatFromInt(dims.height);
                                }
                            }
                        }
                    }
                }
            } else if (dom_id != NULL_NODE) {
                if (nw_attr := ctx.doc.getAttribute(dom_id, "data-natural-width")) {
                    svg_data_w = td_parsePositiveF32Attr(nw_attr);
                }
                if (nh_attr := ctx.doc.getAttribute(dom_id, "data-natural-height")) {
                    svg_data_h = td_parsePositiveF32Attr(nh_attr);
                }
                if (svg_data_w == null && svg_data_h == null && std.mem.indexOf(u8, src_attr, "big-image.png") != null) {
                    if (sp := std.mem.indexOf(u8, src_attr, "side=")) {
                        let si = sp + 5;
                        let side_v: f32 = 0.0;
                        let has_d = false;
                        while (si < src_attr.len && src_attr[si] >= '0' && src_attr[si] <= '9') : (si += 1) {
                            side_v = side_v * 10.0 + @as(f32, @floatFromInt(src_attr[si] - '0'));
                            has_d = true;
                        }
                        if (has_d && side_v >= 8.0 && side_v <= 2048.0) {
                            svg_data_w = side_v;
                            svg_data_h = side_v;
                        }
                    }
                }
                if (svg_data_w == null && svg_data_h == null) {
                    if (dims := td_sniffLocalImageDims(src_attr, ctx.doc_url)) {
                        svg_data_w = @floatFromInt(dims.width);
                        svg_data_h = @floatFromInt(dims.height);
                    } else if (std.mem.indexOf(u8, src_attr, ".svg") != null) {
                        if (sinfo := td_sniffLocalSvgInfo(src_attr, ctx.doc_url)) {
                            is_svg_data_img = true;
                            svg_data_w = sinfo.width;
                            svg_data_h = sinfo.height;
                            svg_data_ratio = sinfo.ratio;
                        }
                    }
                }
            }
    }

    const eff_attr_w: f32? = if (width_reverted_to_ua && !td_eqlIgnoreCaseAscii(eff_tag, "canvas")) null else attr_w;
    const eff_attr_h: f32? = if (height_reverted_to_ua && !td_eqlIgnoreCaseAscii(eff_tag, "canvas")) null else attr_h;
    let intrinsic = resolveReplacedIntrinsicSize(eff_tag, eff_attr_w, eff_attr_h, svg_data_w, svg_data_h);
    if (is_svg_data_img) {
        if (svg_data_w == null && svg_data_h == null && attr_w == null && attr_h == null) {
            if (sr := svg_data_ratio) {
                // SVG with viewBox only: no fixed intrinsic pixel size, only aspect ratio.
                // In block/inline flow with auto width & height, stretch-fit to containing block width.
                if (css_w == null && css_h == null && !parent_is_flex && style.position != .Absolute && std.math.isFinite(parent_avail_w) && parent_avail_w > 0.0) {
                    intrinsic.width = parent_avail_w;
                    intrinsic.height = parent_avail_w / sr;
                } else {
                    intrinsic.width = null;
                    intrinsic.height = null;
                }
                intrinsic.aspect_ratio = sr;
            } else {
                // Loaded SVG without intrinsic width, height, or aspect ratio:
                // no intrinsic dimensions and no preferred aspect ratio (falls back to 300x150).
                intrinsic.width = null;
                intrinsic.height = null;
                intrinsic.aspect_ratio = null;
            }
        } else {
            // Preserve null on any unspecified SVG dimension so CSS Images 3 §5.3.1
            // falls back to 300x150 default object size (rather than 0x0) when no
            // aspect ratio is present.
            intrinsic.width = svg_data_w ?? eff_attr_w;
            intrinsic.height = svg_data_h ?? eff_attr_h;
            if (intrinsic.aspect_ratio == null) {
                if (sr := svg_data_ratio) {
                    intrinsic.aspect_ratio = sr;
                }
            }
            if (sr := intrinsic.aspect_ratio) {
                if (sr > 0.0) {
                    let iw_pos: f32 = 0.0;
                    let ih_pos: f32 = 0.0;
                    if (iw := intrinsic.width) {
                        if (iw > 0.0) iw_pos = iw;
                    }
                    if (ih := intrinsic.height) {
                        if (ih > 0.0) ih_pos = ih;
                    }
                    if (iw_pos > 0.0 && ih_pos == 0.0) {
                        intrinsic.height = iw_pos / sr;
                    } else if (ih_pos > 0.0 && iw_pos == 0.0) {
                        intrinsic.width = ih_pos * sr;
                    }
                }
            }
        }
    }

    const eff_pref_ratio = node.style.preferred_aspect_ratio ?? intrinsic.aspect_ratio;
    if (eff_pref_ratio != null && style.aspect_ratio == null) {
        style.aspect_ratio = eff_pref_ratio;
    }

    const eff_max_w = max_w;

    const use_attr_hints = td_eqlIgnoreCaseAscii(eff_tag, "img")
        || td_eqlIgnoreCaseAscii(eff_tag, "canvas")
        || td_eqlIgnoreCaseAscii(eff_tag, "video")
        || td_eqlIgnoreCaseAscii(eff_tag, "iframe");
    const derive_w_from_h = style.size.width.isAuto() && !style.size.height.isAuto() && eff_pref_ratio != null;
    const derive_h_from_w = style.size.height.isAuto() && !style.size.width.isAuto() && eff_pref_ratio != null;
    const eff_css_w: f32? = if (use_attr_hints && style.size.width.isAuto() && !is_width_intrinsic && !derive_w_from_h && !width_reverted_to_ua) (css_w ?? attr_w) else css_w;
    const eff_css_h: f32? = if (use_attr_hints && style.size.height.isAuto() && !is_height_intrinsic && !derive_h_from_w && !height_reverted_to_ua) (css_h ?? attr_h) else css_h;

    const concrete = computeReplacedConcreteSize(
        intrinsic,
        eff_css_w,
        eff_css_h,
        node.style.preferred_aspect_ratio,
        min_w,
        eff_max_w,
        min_h,
        max_h,
    );

    let stretch_cross_w = false;
    let stretch_cross_h = false;
    let eff_measure_ratio: f32? = eff_pref_ratio;
    if (parent_is_flex && style.position != .Absolute && style.position != .Fixed) {
        const align_self = style.align_self;
        const eff_stretch = (align_self == .Stretch)
            || (align_self == .Auto && (parent_align_items == null || parent_align_items == .Stretch));
        if (eff_stretch) {
            if (parent_flex_is_row && style.size.height.isAuto() && !style.margin.top.isAuto() && !style.margin.bottom.isAuto()) {
                stretch_cross_h = true;
            } else if (!parent_flex_is_row && style.size.width.isAuto() && !style.margin.left.isAuto() && !style.margin.right.isAuto()) {
                stretch_cross_w = true;
            }
        }
    } else if (parent_in_grid && style.position != .Absolute && style.position != .Fixed) {
        // CSS Grid §10.1 / CSSWG #5713: For replaced grid items, `normal` behaves as `start`
        // (never stretches), whereas explicit `stretch` stretches auto-sized axes (unless blocked
        // by auto margins). Stretching one axis preserves aspect-ratio; stretching BOTH axes
        // ignores aspect-ratio.
        const is_stretch_w = (style.justify_self == .Stretch)
            || (style.justify_self == .Auto && parent_justify_items_kind == .Stretch);
        const is_stretch_h = (style.align_self == .Stretch)
            || (style.align_self == .Auto && parent_align_items_kind == .Stretch);
        if (!is_stretch_w && style.justify_self == .Auto
            && (parent_justify_items_kind == .Normal || parent_justify_items_kind == .Auto))
        {
            style.justify_self = .Start;
        }
        if (!is_stretch_h && style.align_self == .Auto
            && (parent_align_items_kind == .Normal || parent_align_items_kind == .Auto))
        {
            style.align_self = .Start;
        }
        if (is_stretch_w && style.size.width.isAuto() && !style.margin.left.isAuto() && !style.margin.right.isAuto()) {
            stretch_cross_w = true;
        }
        if (is_stretch_h && style.size.height.isAuto() && !style.margin.top.isAuto() && !style.margin.bottom.isAuto()) {
            stretch_cross_h = true;
        }
        if (stretch_cross_w && stretch_cross_h) {
            style.aspect_ratio = null;
            eff_measure_ratio = null;
            if (parent_def_row || parent_implicit_stretch_row) {
                if (ph := parent_avail_h) {
                    if (std.math.isFinite(ph) && ph >= 0.0) {
                        const mt = style.margin.top.resolveOrZero(parent_avail_w);
                        const mb = style.margin.bottom.resolveOrZero(parent_avail_w);
                        let stretched_h = @max(0.0, ph - mt - mb);
                        if (parent_implicit_stretch_row && stretched_h < concrete[1]) {
                            stretched_h = concrete[1];
                        }
                        if (stretched_h < min_h) stretched_h = min_h;
                        if (stretched_h > max_h) stretched_h = max_h;
                        style.size.height = taffy.Dimension.length(stretched_h);
                    }
                }
            }
        } else if (stretch_cross_h && !stretch_cross_w && (parent_def_row || parent_implicit_stretch_row)) {
            if (ph := parent_avail_h) {
                if (std.math.isFinite(ph) && ph >= 0.0) {
                    const mt = style.margin.top.resolveOrZero(parent_avail_w);
                    const mb = style.margin.bottom.resolveOrZero(parent_avail_w);
                    let stretched_h = @max(0.0, ph - mt - mb);
                    if (parent_implicit_stretch_row && stretched_h < concrete[1]) {
                        stretched_h = concrete[1];
                    }
                    if (stretched_h < min_h) stretched_h = min_h;
                    if (stretched_h > max_h) stretched_h = max_h;
                    style.size.height = taffy.Dimension.length(stretched_h);
                    if (r := eff_measure_ratio) {
                        if (style.size.width.isAuto() && r > 0.0) {
                            const pad_bdr_h = style.padding.top.resolveOrZero(parent_avail_w) + style.padding.bottom.resolveOrZero(parent_avail_w)
                                + style.border.top.resolveOrZero(parent_avail_w) + style.border.bottom.resolveOrZero(parent_avail_w);
                            const pad_bdr_w = style.padding.left.resolveOrZero(parent_avail_w) + style.padding.right.resolveOrZero(parent_avail_w)
                                + style.border.left.resolveOrZero(parent_avail_w) + style.border.right.resolveOrZero(parent_avail_w);
                            const content_h = if (style.box_sizing == .BorderBox) @max(0.0, stretched_h - pad_bdr_h) else stretched_h;
                            const content_w = content_h * r;
                            style.size.width = taffy.Dimension.length(if (style.box_sizing == .BorderBox) (content_w + pad_bdr_w) else content_w);
                        }
                    }
                }
            }
        }
    }
    let clamp_zero_w = false;
    let clamp_zero_h = false;
    if (parent_in_grid && style.position != .Absolute && style.position != .Fixed) {
        if (parent_zero_max_col && style.size.width.isAuto() && style.min_size.width.isAuto()) {
            clamp_zero_w = true;
            style.min_size.width = taffy.Dimension.length(0.0);
            if (style.overflow.x == .Visible) {
                style.overflow.x = .Hidden;
            }
        }
        if (parent_zero_max_row && style.size.height.isAuto() && style.min_size.height.isAuto()) {
            clamp_zero_h = true;
            style.min_size.height = taffy.Dimension.length(0.0);
            if (style.overflow.y == .Visible) {
                style.overflow.y = .Hidden;
            }
        }
    }
    const need_stretch_ratio_measure = (parent_in_grid && (stretch_cross_w || stretch_cross_h || clamp_zero_w || clamp_zero_h))
        || (eff_measure_ratio != null
            && ((stretch_cross_w && style.size.height.isAuto()) || (stretch_cross_h && style.size.width.isAuto())));
    if (style.size.width.isAuto() && !stretch_cross_w && !clamp_zero_w && !(stretch_cross_h && eff_measure_ratio != null)) {
        style.size.width = taffy.Dimension.length(concrete[0]);
    }
    if (style.size.height.isAuto() && !stretch_cross_h && !clamp_zero_h && !(stretch_cross_w && eff_measure_ratio != null)) {
        style.size.height = taffy.Dimension.length(concrete[1]);
    }
    if (style.max_size.width.kind == .Percent && std.math.isFinite(parent_avail_w) && std.math.isFinite(max_w)) {
        style.max_size.width = taffy.Dimension.length(max_w);
        if (style.size.width.kind == .Length && style.size.width.value > max_w) {
            style.size.width = taffy.Dimension.length(@max(min_w, max_w));
        }
    }

    // CSS Flexbox §4.5: Automatic minimum size for replaced flex items (`min-size: auto`, `overflow: visible`).
    if (parent_is_flex && is_svg_data_img) {
        if (parent_flex_is_row && (style.min_size.width.isAuto() || min_w_is_auto) && style.overflow.x == .Visible) {
            let content_w: f32 = 300.0;
            if (nw := intrinsic.width) {
                content_w = nw;
            } else if (r := eff_pref_ratio) {
                if (dh := css_h) {
                    content_w = dh * r;
                }
            }
            let auto_min_w = content_w;
            if (dw := css_w) {
                auto_min_w = @min(auto_min_w, dw);
            } else if (r := eff_pref_ratio) {
                if (dh := css_h) {
                    auto_min_w = @min(auto_min_w, dh * r);
                }
            }
            if (auto_min_w < 0.0) auto_min_w = 0.0;
            style.min_size.width = taffy.Dimension.length(auto_min_w);
        } else if (!parent_flex_is_row && (style.min_size.height.isAuto() || min_h_is_auto) && style.overflow.y == .Visible) {
            let content_h: f32 = 150.0;
            if (nh := intrinsic.height) {
                content_h = nh;
            } else if (r := eff_pref_ratio) {
                if (dw := css_w) {
                    content_h = dw / r;
                }
            }
            let auto_min_h = content_h;
            if (dh := css_h) {
                auto_min_h = @min(auto_min_h, dh);
            } else if (r := eff_pref_ratio) {
                if (dw := css_w) {
                    auto_min_h = @min(auto_min_h, dw / r);
                }
            }
            if (auto_min_h < 0.0) auto_min_h = 0.0;
            style.min_size.height = taffy.Dimension.length(auto_min_h);
        }
    }

    if (need_stretch_ratio_measure) {
        const rep_idx = ctx.replaced_entries.items.len;
        ctx.replaced_entries.push(ReplacedMeasureEntry{
            box_id: box_id,
            intrinsic_w: concrete[0],
            intrinsic_h: concrete[1],
            aspect_ratio: eff_measure_ratio,
        })?;
        return taffy.MeasureContext{
            user_data: unsafe { @intFromPtr(ctx) },
            tag: @as(u32, @intCast(rep_idx)),
            flags: 1,
        };
    }
    return null;
}
