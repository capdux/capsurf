// src/eval/wpt_csp_helper.cp
// Parser-phase CSP enforcement helpers for WPT native runner:
//   - script-src-attr (inline on* event handlers)
//   - style-src-attr (inline style="..." attributes)
//   - img-src (<img src="..."> elements, including data: URIs)
//   - style-src-elem violation queueing (dispatched after inline <script> listeners attach)

import { Document, NodeId, NodeType, NULL_NODE } from "../dom/dom.cp";
import {
    CspPolicy,
    computeHashBase64,
    isInlineScriptAllowed,
    isInlineEventHandlerAllowed,
    isStyleAttrAllowed,
    isImageAllowed,
    isEvalAllowed,
    isSourceAllowed,
} from "../net/csp.cp";
import {
    JSContext,
    JS_TAG_OBJECT,
    JS_GetGlobalObject,
    JS_SetPropertyStr,
    JS_FreeValue,
    JS_Eval,
    jsIsException,
    JS_GetException,
} from "../js/qjs_engine.cp";
import { JsDomContext, createJsElement } from "../js/dom_binding.cp";
import { OwnedBytes, ManagedVec } from "cap:col";

pub struct PendingCspEvent {
    node_id: NodeId = NULL_NODE;
    uri_off: usize = 0;
    uri_len: usize = 0;
    sample_off: usize = 0;
    sample_len: usize = 0;
    effective_dir: []const u8 = "";
    violated_dir: []const u8 = "";
    is_img_error: bool = false;
}

fn wptPolicyHasRequireTrustedTypesScript(policy: *const CspPolicy): bool {
    let i: usize = 0;
    while (i < policy.directive_count) : (i += 1) {
        const dir = &policy.directives[i];
        if (std.ascii.eqlIgnoreCase(dir.name, "require-trusted-types-for")) {
            let j: usize = 0;
            while (j < dir.count) : (j += 1) {
                if (std.ascii.eqlIgnoreCase(dir.values[j], "'script'")) return true;
            }
        }
    }
    return false;
}

fn wptPolicyHasScriptKeyword(policy: *const CspPolicy, keyword: []const u8): bool {
    let primary_idx: usize? = null;
    let fallback_idx: usize? = null;
    let di: usize = 0;
    while (di < policy.directive_count) : (di += 1) {
        const dname = policy.directives[di].name;
        if (std.ascii.eqlIgnoreCase(dname, "script-src")) {
            primary_idx = di;
            break;
        } else if (std.ascii.eqlIgnoreCase(dname, "default-src")) {
            fallback_idx = di;
        }
    }
    const dir_idx_opt: usize? = primary_idx ?? fallback_idx;
    if (dir_idx_opt == null) return false;
    const dir = &policy.directives[dir_idx_opt.?];
    let i: usize = 0;
    while (i < dir.count) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(dir.values[i], keyword)) return true;
    }
    return false;
}

pub fn wptAreAllPoliciesAllowEval(policies: []const CspPolicy): bool {
    let any_require_tt_script = false;
    let i: usize = 0;
    while (i < policies.len) : (i += 1) {
        if (wptPolicyHasRequireTrustedTypesScript(&policies[i])) {
            any_require_tt_script = true;
            break;
        }
    }
    i = 0;
    while (i < policies.len) : (i += 1) {
        if (!isEvalAllowed(&policies[i])) {
            if (!(any_require_tt_script && wptPolicyHasScriptKeyword(&policies[i], "'trusted-types-eval'"))) {
                return false;
            }
        }
    }
    return true;
}

pub fn wptIsExternalScriptIntegrityAllowed(policy: *const CspPolicy, integrity_attr: []const u8): bool {
    const trimmed = std.mem.trim(u8, integrity_attr, " \t\r\n");
    if (trimmed.len == 0) return false;

    let primary_idx: usize? = null;
    let fallback1_idx: usize? = null;
    let fallback2_idx: usize? = null;
    let di: usize = 0;
    while (di < policy.directive_count) : (di += 1) {
        const dname = policy.directives[di].name;
        if (std.ascii.eqlIgnoreCase(dname, "script-src-elem")) {
            primary_idx = di;
            break;
        } else if (std.ascii.eqlIgnoreCase(dname, "script-src")) {
            fallback1_idx = di;
        } else if (std.ascii.eqlIgnoreCase(dname, "default-src")) {
            fallback2_idx = di;
        }
    }
    const dir_idx_opt: usize? = primary_idx ?? fallback1_idx ?? fallback2_idx;
    if (dir_idx_opt == null) return true;
    const dir = &policy.directives[dir_idx_opt.?];
    if (dir.count == 0) return false;

    let it = std.mem.tokenizeAny(u8, trimmed, " \t\r\n");
    while (tok := it.next()) {
        if (!(tok.len > 7 && (std.ascii.eqlIgnoreCase(tok[0..7], "sha256-") ||
            std.ascii.eqlIgnoreCase(tok[0..7], "sha384-") ||
            std.ascii.eqlIgnoreCase(tok[0..7], "sha512-"))))
        {
            continue;
        }
        const tok_algo = tok[0..7];
        const tok_digest = tok[7..];
        let si: usize = 0;
        while (si < dir.count) : (si += 1) {
            const src = dir.values[si];
            const inner = if (src.len >= 2 && src[0] == '\'' && src[src.len - 1] == '\'')
                src[1 .. src.len - 1]
            else
                src;
            if (inner.len > 7 &&
                std.ascii.eqlIgnoreCase(inner[0..7], tok_algo) &&
                std.mem.eql(u8, inner[7..], tok_digest))
            {
                return true;
            }
        }
    }
    return false;
}

pub fn wptAreAllPoliciesAllowJsUrl(policies: []const CspPolicy): bool {
    let i: usize = 0;
    while (i < policies.len) : (i += 1) {
        if (!isInlineScriptAllowed(&policies[i], "", "")) return false;
    }
    return true;
}

fn wptPolicyAllowsJsUrl(policy: *const CspPolicy, js_url: []const u8): bool {
    if (js_url.len == 0) return isInlineScriptAllowed(policy, "", "");

    let primary_idx: usize? = null;
    let fallback1_idx: usize? = null;
    let fallback2_idx: usize? = null;
    let di: usize = 0;
    while (di < policy.directive_count) : (di += 1) {
        const dname = policy.directives[di].name;
        if (std.ascii.eqlIgnoreCase(dname, "script-src-elem")) {
            primary_idx = di;
            break;
        } else if (std.ascii.eqlIgnoreCase(dname, "script-src")) {
            fallback1_idx = di;
        } else if (std.ascii.eqlIgnoreCase(dname, "default-src")) {
            fallback2_idx = di;
        }
    }
    const dir_idx_opt: usize? = primary_idx ?? fallback1_idx ?? fallback2_idx;
    if (dir_idx_opt == null) return true;
    const dir = &policy.directives[dir_idx_opt.?];
    if (dir.count == 0) return false;

    let has_unsafe_inline = false;
    let has_unsafe_hashes = false;
    let has_nonce_or_hash = false;
    let matched_hash = false;
    let b64_buf: [128]u8 = [0; 128];

    let i: usize = 0;
    while (i < dir.count) : (i += 1) {
        const src = dir.values[i];
        if (std.ascii.eqlIgnoreCase(src, "'unsafe-inline'")) {
            has_unsafe_inline = true;
        } else if (std.ascii.eqlIgnoreCase(src, "'unsafe-hashes'")) {
            has_unsafe_hashes = true;
        } else {
            const inner = if (src.len >= 2 && src[0] == '\'' && src[src.len - 1] == '\'')
                src[1 .. src.len - 1]
            else
                src;
            if (inner.len > 6 && std.ascii.eqlIgnoreCase(inner[0..6], "nonce-")) {
                has_nonce_or_hash = true;
            } else if ((inner.len > 7 && std.ascii.eqlIgnoreCase(inner[0..7], "sha256-")) ||
                (inner.len > 7 && std.ascii.eqlIgnoreCase(inner[0..7], "sha384-")) ||
                (inner.len > 7 && std.ascii.eqlIgnoreCase(inner[0..7], "sha512-")))
            {
                has_nonce_or_hash = true;
                if (!matched_hash) {
                    if (dash := std.mem.indexOfScalar(u8, inner, '-')) {
                        const algo = inner[0..dash];
                        const expected = inner[dash + 1 ..];
                        if (actual := computeHashBase64(algo, js_url, &b64_buf)) {
                            if (std.mem.eql(u8, actual, expected)) {
                                matched_hash = true;
                            }
                        }
                    }
                }
            }
        }
    }

    if (has_unsafe_hashes && matched_hash) return true;
    return has_unsafe_inline && !has_nonce_or_hash;
}

pub fn wptAreAllPoliciesAllowJsUrlWithTarget(policies: []const CspPolicy, js_url: []const u8): bool {
    let i: usize = 0;
    while (i < policies.len) : (i += 1) {
        if (!wptPolicyAllowsJsUrl(&policies[i], js_url)) return false;
    }
    return true;
}

fn wptMatchesOrigin(doc_origin: []const u8, target_url: []const u8): bool {
    if (doc_origin.len == 0) return false;
    if (target_url.len < doc_origin.len) return false;
    if (!std.ascii.startsWithIgnoreCase(target_url, doc_origin)) return false;
    if (target_url.len == doc_origin.len) return true;
    const ch = target_url[doc_origin.len];
    return ch == '/' || ch == '?' || ch == '#';
}

pub fn wptIsExternalStyleAllowed(
    policy: *const CspPolicy,
    doc_origin: []const u8,
    target_url: []const u8,
    nonce: []const u8,
): bool {
    let primary_idx: usize? = null;
    let fallback1_idx: usize? = null;
    let fallback2_idx: usize? = null;
    let di: usize = 0;
    while (di < policy.directive_count) : (di += 1) {
        const dname = policy.directives[di].name;
        if (std.ascii.eqlIgnoreCase(dname, "style-src-elem")) {
            primary_idx = di;
            break;
        } else if (std.ascii.eqlIgnoreCase(dname, "style-src")) {
            fallback1_idx = di;
        } else if (std.ascii.eqlIgnoreCase(dname, "default-src")) {
            fallback2_idx = di;
        }
    }
    const dir_idx_opt: usize? = primary_idx ?? fallback1_idx ?? fallback2_idx;
    if (dir_idx_opt == null) return true;
    const dir_idx = dir_idx_opt.?;
    const dir = &policy.directives[dir_idx];
    if (dir.count == 0) return false;

    let vi: usize = 0;
    while (vi < dir.count) : (vi += 1) {
        const src = dir.values[vi];
        if (std.ascii.eqlIgnoreCase(src, "'none'")) continue;
        if (std.ascii.eqlIgnoreCase(src, "'self'")) {
            if (wptMatchesOrigin(doc_origin, target_url)) return true;
            continue;
        }
        if (nonce.len > 0 && src.len > 8 && std.ascii.startsWithIgnoreCase(src, "'nonce-") && src[src.len - 1] == '\'') {
            const expected = src[7 .. src.len - 1];
            if (std.mem.eql(u8, expected, nonce)) return true;
            continue;
        }
    }

    return isSourceAllowed(policy, dir.name, target_url);
}

pub fn wptQueueCspEvent(
    events: *ManagedVec<PendingCspEvent>,
    pool: *OwnedBytes,
    node_id: NodeId,
    blocked_uri: []const u8,
    effective_dir: []const u8,
    violated_dir: []const u8,
    sample: []const u8,
    is_img_error: bool,
)! {
    const uri_off = pool.items.len;
    if (blocked_uri.len > 0) {
        pool.appendSlice(blocked_uri)?;
    }
    const s_len = @min(sample.len, 40);
    const sample_off = pool.items.len;
    if (s_len > 0) {
        pool.appendSlice(sample[0..s_len])?;
    }
    events.push(PendingCspEvent{
        node_id: node_id,
        uri_off: uri_off,
        uri_len: blocked_uri.len,
        sample_off: sample_off,
        sample_len: s_len,
        effective_dir: effective_dir,
        violated_dir: violated_dir,
        is_img_error: is_img_error,
    })?;
}

pub fn wptCspResolveUrl(base_url: []const u8, rel_in: []const u8, out_buf: []u8): []const u8 {
    const rel = std.mem.trim(u8, rel_in, " \t\r\n");
    if (rel.len == 0) return "";
    if (std.mem.indexOf(u8, rel, "://") != null ||
        std.ascii.startsWithIgnoreCase(rel, "data:") ||
        std.ascii.startsWithIgnoreCase(rel, "blob:") ||
        std.ascii.startsWithIgnoreCase(rel, "about:") ||
        std.ascii.startsWithIgnoreCase(rel, "javascript:"))
    {
        const n = @min(rel.len, out_buf.len);
        @memcpy(out_buf[0..n], rel[0..n]);
        return out_buf[0..n];
    }

    let origin: []const u8 = "http://web-platform.test:8000";
    let base_path: []const u8 = "/";
    if (scheme_i := std.mem.indexOf(u8, base_url, "://")) {
        const after = base_url[scheme_i + 3 ..];
        if (slash_i := std.mem.indexOfScalar(u8, after, '/')) {
            origin = base_url[0 .. scheme_i + 3 + slash_i];
            base_path = after[slash_i..];
        } else {
            origin = base_url;
            base_path = "/";
        }
    }
    if (q_i := std.mem.indexOfScalar(u8, base_path, '?')) base_path = base_path[0..q_i];
    if (h_i := std.mem.indexOfScalar(u8, base_path, '#')) base_path = base_path[0..h_i];

    // Protocol-relative URL: //host/path
    if (rel.len >= 2 && rel[0] == '/' && rel[1] == '/') {
        let scheme: []const u8 = "http:";
        if (scheme_i := std.mem.indexOf(u8, origin, "://")) {
            scheme = origin[0 .. scheme_i + 1];
        }
        let pos: usize = 0;
        const s_n = @min(scheme.len, out_buf.len);
        @memcpy(out_buf[0..s_n], scheme[0..s_n]);
        pos += s_n;
        const r_n = @min(rel.len, out_buf.len - pos);
        @memcpy(out_buf[pos .. pos + r_n], rel[0..r_n]);
        pos += r_n;
        return out_buf[0..pos];
    }

    let rel_path = rel;
    let rel_suffix: []const u8 = "";
    if (q_i := std.mem.indexOfScalar(u8, rel, '?')) {
        rel_path = rel[0..q_i];
        rel_suffix = rel[q_i..];
    } else if (h_i := std.mem.indexOfScalar(u8, rel, '#')) {
        rel_path = rel[0..h_i];
        rel_suffix = rel[h_i..];
    }

    let combined_buf: [2048]u8 = undefined;
    let combined_len: usize = 0;
    if (rel_path.len > 0 && rel_path[0] == '/') {
        const n = @min(rel_path.len, combined_buf.len);
        @memcpy(combined_buf[0..n], rel_path[0..n]);
        combined_len = n;
    } else {
        const last_slash = std.mem.lastIndexOfScalar(u8, base_path, '/') ?? 0;
        const dir_len = @min(last_slash + 1, combined_buf.len);
        @memcpy(combined_buf[0..dir_len], base_path[0..dir_len]);
        combined_len = dir_len;
        const rem = @min(rel_path.len, combined_buf.len - combined_len);
        @memcpy(combined_buf[combined_len .. combined_len + rem], rel_path[0..rem]);
        combined_len += rem;
    }

    const combined = combined_buf[0..combined_len];
    let segs: [64][]const u8 = undefined;
    let seg_count: usize = 0;
    const trailing_slash = combined.len > 0 && combined[combined.len - 1] == '/';
    let it = std.mem.splitScalar(u8, combined, '/');
    while (seg := it.next()) {
        if (seg.len == 0 || std.mem.eql(u8, seg, ".")) continue;
        if (std.mem.eql(u8, seg, "..")) {
            if (seg_count > 0) seg_count -= 1;
            continue;
        }
        if (seg_count < segs.len) {
            segs[seg_count] = seg;
            seg_count += 1;
        }
    }

    let pos: usize = 0;
    const o_n = @min(origin.len, out_buf.len);
    @memcpy(out_buf[0..o_n], origin[0..o_n]);
    pos += o_n;
    if (pos < out_buf.len) {
        out_buf[pos] = '/';
        pos += 1;
    }
    let si: usize = 0;
    while (si < seg_count) : (si += 1) {
        if (si > 0 && pos < out_buf.len) {
            out_buf[pos] = '/';
            pos += 1;
        }
        const seg = segs[si];
        const n = @min(seg.len, out_buf.len - pos);
        @memcpy(out_buf[pos .. pos + n], seg[0..n]);
        pos += n;
    }
    if (trailing_slash && seg_count > 0 && pos < out_buf.len) {
        out_buf[pos] = '/';
        pos += 1;
    }
    if (rel_suffix.len > 0 && pos < out_buf.len) {
        const n = @min(rel_suffix.len, out_buf.len - pos);
        @memcpy(out_buf[pos .. pos + n], rel_suffix[0..n]);
        pos += n;
    }
    return out_buf[0..pos];
}

fn wptIsAttrHashAllowed(
    policy: *const CspPolicy,
    primary: []const u8,
    fallback1: []const u8,
    fallback2: []const u8,
    attr_value: []const u8,
): bool {
    let primary_idx: usize? = null;
    let fallback1_idx: usize? = null;
    let fallback2_idx: usize? = null;
    let di: usize = 0;
    while (di < policy.directive_count) : (di += 1) {
        const dname = policy.directives[di].name;
        if (std.ascii.eqlIgnoreCase(dname, primary)) {
            primary_idx = di;
            break;
        } else if (fallback1.len > 0 && std.ascii.eqlIgnoreCase(dname, fallback1)) {
            fallback1_idx = di;
        } else if (fallback2.len > 0 && std.ascii.eqlIgnoreCase(dname, fallback2)) {
            fallback2_idx = di;
        }
    }
    const dir_idx_opt: usize? = primary_idx ?? fallback1_idx ?? fallback2_idx;
    if (dir_idx_opt == null) return true;
    const dir = &policy.directives[dir_idx_opt.?];
    if (dir.count == 0) return false;

    let has_unsafe_hashes = false;
    let matched_hash = false;
    let b64_buf: [128]u8 = [0; 128];

    let i: usize = 0;
    while (i < dir.count) : (i += 1) {
        const src = dir.values[i];
        if (std.ascii.eqlIgnoreCase(src, "'unsafe-hashes'")) {
            has_unsafe_hashes = true;
        } else {
            const inner = if (src.len >= 2 && src[0] == '\'' && src[src.len - 1] == '\'')
                src[1 .. src.len - 1]
            else
                src;
            if ((inner.len > 7 && std.ascii.eqlIgnoreCase(inner[0..7], "sha256-")) ||
                (inner.len > 7 && std.ascii.eqlIgnoreCase(inner[0..7], "sha384-")) ||
                (inner.len > 7 && std.ascii.eqlIgnoreCase(inner[0..7], "sha512-")))
            {
                if (!matched_hash) {
                    if (dash := std.mem.indexOfScalar(u8, inner, '-')) {
                        const algo = inner[0..dash];
                        const expected = inner[dash + 1 ..];
                        if (actual := computeHashBase64(algo, attr_value, &b64_buf)) {
                            if (std.mem.eql(u8, actual, expected)) {
                                matched_hash = true;
                            }
                        }
                    }
                }
            }
        }
    }

    return has_unsafe_hashes && matched_hash;
}

pub fn wptEnforceAndCollectCspAttrs(
    doc: *Document,
    policies: []const CspPolicy,
    doc_origin: []const u8,
    doc_base: []const u8,
    events: *ManagedVec<PendingCspEvent>,
    pool: *OwnedBytes,
)! {
    if (policies.len == 0) return;

    let inline_ev_allowed = true;
    let style_attr_allowed = true;
    let pi: usize = 0;
    while (pi < policies.len) : (pi += 1) {
        if (inline_ev_allowed && !isInlineEventHandlerAllowed(&policies[pi])) {
            inline_ev_allowed = false;
        }
        if (style_attr_allowed && !isStyleAttrAllowed(&policies[pi])) {
            style_attr_allowed = false;
        }
    }

    const total_nodes = doc.nodeCount();
    let resolved_buf: [2048]u8 = undefined;
    let ni: usize = 1;
    while (ni < total_nodes) : (ni += 1) {
        const nid = @as(NodeId, @intCast(ni));
        if (doc.nodes.items[ni].node_type != NodeType.Element) continue;

        // 1. script-src-attr: inline on* event handler attributes
        if (!inline_ev_allowed) {
            let blocked_names: [16][]const u8 = [""; 16];
            let blocked_vals: [16][]const u8 = [""; 16];
            let blocked_count: usize = 0;
            const ac = @min(doc.nodes.items[ni].attr_count, 16);
            let ai: usize = 0;
            while (ai < ac) : (ai += 1) {
                const an = doc.nodes.items[ni].attrs[ai].name;
                if (an.len > 2 && std.ascii.startsWithIgnoreCase(an, "on")) {
                    const av = doc.nodes.items[ni].attrs[ai].value;
                    let ev_ok = true;
                    let epi: usize = 0;
                    while (epi < policies.len) : (epi += 1) {
                        if (!isInlineEventHandlerAllowed(&policies[epi]) &&
                            !wptIsAttrHashAllowed(&policies[epi], "script-src-attr", "script-src", "default-src", av))
                        {
                            ev_ok = false;
                            break;
                        }
                    }
                    if (!ev_ok) {
                        blocked_names[blocked_count] = an;
                        blocked_vals[blocked_count] = av;
                        blocked_count += 1;
                    }
                }
            }
            let bi: usize = 0;
            while (bi < blocked_count) : (bi += 1) {
                * = doc.removeAttribute(nid, blocked_names[bi]);
                wptQueueCspEvent(
                    events,
                    pool,
                    nid,
                    "inline",
                    "script-src-attr",
                    "script-src-attr",
                    blocked_vals[bi],
                    false,
                )?;
            }
        }

        // 2. style-src-attr: inline style="..." attribute
        if (!style_attr_allowed) {
            const style_val = doc.getAttribute(nid, "style") ?? doc.nodes.items[ni].inline_style;
            if (style_val.len > 0) {
                let st_ok = true;
                let spi: usize = 0;
                while (spi < policies.len) : (spi += 1) {
                    if (!isStyleAttrAllowed(&policies[spi]) &&
                        !wptIsAttrHashAllowed(&policies[spi], "style-src-attr", "style-src", "default-src", style_val))
                    {
                        st_ok = false;
                        break;
                    }
                }
                if (!st_ok) {
                    doc.nodes.items[ni].inline_style = "";
                    * = doc.removeAttribute(nid, "style");
                    wptQueueCspEvent(
                        events,
                        pool,
                        nid,
                        "inline",
                        "style-src-attr",
                        "style-src-attr",
                        style_val,
                        false,
                    )?;
                }
            }
        }

        // 3. img-src: <img src="..."> elements
        if (std.ascii.eqlIgnoreCase(doc.nodes.items[ni].tag_name, "img")) {
            if (raw_src := doc.getAttribute(nid, "src")) {
                const trimmed = std.mem.trim(u8, raw_src, " \t\r\n");
                if (trimmed.len > 0) {
                    const resolved = wptCspResolveUrl(doc_base, trimmed, &resolved_buf);
                    let img_allowed = true;
                    let ipi: usize = 0;
                    while (ipi < policies.len) : (ipi += 1) {
                        if (!isImageAllowed(&policies[ipi], doc_origin, resolved)) {
                            img_allowed = false;
                            break;
                        }
                    }
                    if (!img_allowed) {
                        const report_uri: []const u8 = if (std.ascii.startsWithIgnoreCase(resolved, "data:"))
                            "data"
                        else if (std.ascii.startsWithIgnoreCase(resolved, "blob:"))
                            "blob"
                        else
                            resolved;
                        wptQueueCspEvent(
                            events,
                            pool,
                            nid,
                            report_uri,
                            "img-src",
                            "img-src",
                            "",
                            true,
                        )?;
                    }
                }
            }
        }

        // 4. style-src-elem: <link rel="stylesheet" href="..."> elements
        if (std.ascii.eqlIgnoreCase(doc.nodes.items[ni].tag_name, "link")) {
            if (rel_attr := doc.getAttribute(nid, "rel")) {
                let has_stylesheet = false;
                let has_alternate = false;
                let rit = std.mem.tokenizeAny(u8, rel_attr, " \t\r\n");
                while (rtok := rit.next()) {
                    if (std.ascii.eqlIgnoreCase(rtok, "stylesheet")) {
                        has_stylesheet = true;
                    } else if (std.ascii.eqlIgnoreCase(rtok, "alternate")) {
                        has_alternate = true;
                    }
                }
                const is_alt_enabled = has_alternate && (doc.getAttribute(nid, "data-capsurf-alt-enabled") != null);
                if (has_stylesheet && (!has_alternate || is_alt_enabled)) {
                    if (raw_href := doc.getAttribute(nid, "href")) {
                        const trimmed = std.mem.trim(u8, raw_href, " \t\r\n");
                        if (trimmed.len > 0) {
                            const resolved = wptCspResolveUrl(doc_base, trimmed, &resolved_buf);
                            const link_nonce = doc.getCryptographicNonce(nid);
                            let style_allowed = true;
                            let lpi: usize = 0;
                            while (lpi < policies.len) : (lpi += 1) {
                                if (!wptIsExternalStyleAllowed(&policies[lpi], doc_origin, resolved, link_nonce)) {
                                    style_allowed = false;
                                    break;
                                }
                            }
                            if (!style_allowed) {
                                doc.setAttribute(nid, "data-capsurf-style-disabled", "1");
                                const report_uri: []const u8 = if (std.ascii.startsWithIgnoreCase(resolved, "data:"))
                                    "data"
                                else if (std.ascii.startsWithIgnoreCase(resolved, "blob:"))
                                    "blob"
                                else
                                    resolved;
                                wptQueueCspEvent(
                                    events,
                                    pool,
                                    nid,
                                    report_uri,
                                    "style-src-elem",
                                    "style-src-elem",
                                    "",
                                    true,
                                )?;
                            }
                        }
                    }
                }
            }
        }
    }
}

pub fn wptDispatchPendingImgError(raw_ctx: *JSContext, dom_ctx: *JsDomContext, node_id: NodeId) {
    const el_js = createJsElement(raw_ctx, dom_ctx, node_id);
    if (el_js.tag != JS_TAG_OBJECT) {
        JS_FreeValue(raw_ctx, el_js);
        return;
    }
    const g_obj = JS_GetGlobalObject(raw_ctx);
    * = JS_SetPropertyStr(raw_ctx, g_obj, "__capsurf_csp_img", el_js);
    const js_code =
        "(function(g) {\n" ++
        "  try {\n" ++
        "    var el = g.__capsurf_csp_img;\n" ++
        "    if (!el) return;\n" ++
        "    var ev = (typeof g.Event === 'function') ? new g.Event('error', { bubbles: false, cancelable: false }) : { type: 'error', target: el };\n" ++
        "    if (typeof el.onerror === 'function') {\n" ++
        "      var called = false;\n" ++
        "      var origOnError = el.onerror;\n" ++
        "      el.onerror = function(e) { called = true; return origOnError.call(this, e); };\n" ++
        "      if (typeof el.dispatchEvent === 'function') {\n" ++
        "        try { el.dispatchEvent(ev); } catch (_e) {}\n" ++
        "      }\n" ++
        "      el.onerror = origOnError;\n" ++
        "      if (!called) {\n" ++
        "        try { origOnError.call(el, ev); } catch (_e) {}\n" ++
        "      }\n" ++
        "    } else {\n" ++
        "      if (typeof el.dispatchEvent === 'function') {\n" ++
        "        try { el.dispatchEvent(ev); } catch (_e) {}\n" ++
        "      }\n" ++
        "      if (typeof el.getAttribute === 'function') {\n" ++
        "        var h = el.getAttribute('onerror');\n" ++
        "        if (h) {\n" ++
        "          try { (new Function('event', h)).call(el, ev); } catch (_e) {}\n" ++
        "        }\n" ++
        "      }\n" ++
        "    }\n" ++
        "  } catch (_e2) {} finally {\n" ++
        "    delete g.__capsurf_csp_img;\n" ++
        "  }\n" ++
        "})(typeof globalThis !== 'undefined' ? globalThis : this);\n";
    const rv = JS_Eval(raw_ctx, js_code.ptr, js_code.len, "<wpt-csp-img-error>", 0);
    if (jsIsException(rv)) {
        const exc = JS_GetException(raw_ctx);
        JS_FreeValue(raw_ctx, exc);
    } else {
        JS_FreeValue(raw_ctx, rv);
    }
    JS_FreeValue(raw_ctx, g_obj);
}
