// src/cdp/network.cp
// CDP Network & Storage Domain Handler for CapSurf
// Migrated from vendor/kitesurf/packages/engine/src/cdp/network.ts and cookies.ts

import { OwnedBytes, ManagedVec } from "cap:col";
import { CdpRequest, CdpResponse, extractJsonString, extractJsonInt, extractJsonBool } from "./types.cp";
import { CdpPageSession, escapeJsonString } from "./session.cp";
import { CookieEntry, entryToCdp, parseUrlParts, domainMatches, pathMatches } from "../net/cookies.cp";
import { markFreshExtraHeaders, RedirectHop } from "../net/http_loader.cp";

pub struct StoredResponseBody {
    request_id_buf: [64]u8 = [0; 64],
    request_id_len: usize = 0,
    body: []u8 = [],
    base64_encoded: bool = false,
    used: bool = false,
    reader_session_bufs: [8][64]u8 = [[0; 64]; 8],
    reader_session_lens: [8]usize = [0; 8],
    reader_session_count: usize = 0,
    has_reader_scope: bool = false,
}

const MAX_STORED_BODIES: usize = 256;
@tls let g_stored_bodies: [MAX_STORED_BODIES]StoredResponseBody = undefined;
@tls let g_stored_bodies_inited: bool = false;
@tls let g_stored_body_cursor: usize = 0;
@tls let g_doc_req_seq: u64 = 0;

fn ensureStoredBodiesInit() {
    if (g_stored_bodies_inited) return;
    g_stored_bodies_inited = true;
    let i: usize = 0;
    while (i < MAX_STORED_BODIES) : (i += 1) {
        g_stored_bodies[i] = StoredResponseBody{};
    }
}

pub struct CachedDocEntry {
    used: bool = false,
    url_buf: [2048]u8 = [0; 2048],
    url_len: usize = 0,
    raw_headers: []u8 = [],
    content_type_buf: [256]u8 = [0; 256],
    content_type_len: usize = 0,
    raw_body: []u8 = [],
    raw_body_base64: bool = false,
    html: []u8 = [],
}

const MAX_CACHED_DOCS: usize = 16;
@tls let g_cached_docs: [MAX_CACHED_DOCS]CachedDocEntry = undefined;
@tls let g_cached_docs_inited: bool = false;
@tls let g_cached_doc_cursor: usize = 0;

fn ensureCachedDocsInit() {
    if (g_cached_docs_inited) return;
    g_cached_docs_inited = true;
    let i: usize = 0;
    while (i < MAX_CACHED_DOCS) : (i += 1) {
        g_cached_docs[i] = CachedDocEntry{};
    }
}

pub fn recordCachedDoc(
    url: []const u8,
    raw_headers: []const u8,
    content_type: []const u8,
    raw_body: []const u8,
    raw_body_base64: bool,
    html: []const u8,
) {
    if (url.len == 0 || url.len > 2048) return;
    ensureCachedDocsInit();
    let slot: *CachedDocEntry = &g_cached_docs[0];
    let found = false;
    let i: usize = 0;
    while (i < MAX_CACHED_DOCS) : (i += 1) {
        if (g_cached_docs[i].used && g_cached_docs[i].url_len == url.len && std.mem.eql(u8, g_cached_docs[i].url_buf[0..g_cached_docs[i].url_len], url)) {
            slot = &g_cached_docs[i];
            found = true;
            break;
        }
    }
    if (!found) {
        slot = &g_cached_docs[g_cached_doc_cursor % MAX_CACHED_DOCS];
        g_cached_doc_cursor += 1;
    }
    if (slot.used) {
        // Fixed-size TLS cached document ring buffer with manual slot eviction.
        unsafe {
            if (slot.raw_headers.len > 0) std.heap.c_allocator.free(slot.raw_headers);
            if (slot.raw_body.len > 0) std.heap.c_allocator.free(slot.raw_body);
            if (slot.html.len > 0) std.heap.c_allocator.free(slot.html);
        }
        slot.raw_headers = [];
        slot.raw_body = [];
        slot.html = [];
    }
    @memcpy(slot.url_buf[0..url.len], url);
    slot.url_len = url.len;
    const ct_n = @min(content_type.len, slot.content_type_buf.len);
    if (ct_n > 0) @memcpy(slot.content_type_buf[0..ct_n], content_type[0..ct_n]);
    slot.content_type_len = ct_n;
    slot.raw_body_base64 = raw_body_base64;
    if (raw_headers.len > 0) {
        if (d := unsafe { std.heap.c_allocator.alloc(u8, raw_headers.len) } catch null) {
            @memcpy(d, raw_headers);
            slot.raw_headers = d;
        }
    }
    if (raw_body.len > 0) {
        if (d := unsafe { std.heap.c_allocator.alloc(u8, raw_body.len) } catch null) {
            @memcpy(d, raw_body);
            slot.raw_body = d;
        }
    }
    if (html.len > 0) {
        if (d := unsafe { std.heap.c_allocator.alloc(u8, html.len) } catch null) {
            @memcpy(d, html);
            slot.html = d;
        }
    }
    slot.used = true;
}

pub fn findCachedDoc(url: []const u8): (*const CachedDocEntry)? {
    if (url.len == 0 || !g_cached_docs_inited) return null;
    let i: usize = 0;
    while (i < MAX_CACHED_DOCS) : (i += 1) {
        if (g_cached_docs[i].used && g_cached_docs[i].url_len == url.len && std.mem.eql(u8, g_cached_docs[i].url_buf[0..g_cached_docs[i].url_len], url)) {
            return &g_cached_docs[i];
        }
    }
    return null;
}

pub fn nextDocRequestId(out_buf: []u8): []const u8 {
    g_doc_req_seq += 1;
    return std.fmt.bufPrint(out_buf, "doc-req-{d}", .{g_doc_req_seq}) catch "doc-req-1";
}

pub fn clearDocResponseBodies() {
    if (!g_stored_bodies_inited) return;
    let k: usize = 0;
    while (k < MAX_STORED_BODIES) : (k += 1) {
        if (g_stored_bodies[k].used) {
            const rid = g_stored_bodies[k].request_id_buf[0..g_stored_bodies[k].request_id_len];
            if (std.mem.startsWith(u8, rid, "doc-req-") || std.mem.startsWith(u8, rid, "capsurf-loader-")) {
                if (g_stored_bodies[k].body.len > 0) {
                    // Fixed-size TLS stored body ring buffer with manual eviction.
                    unsafe { std.heap.c_allocator.free(g_stored_bodies[k].body); }
                }
                g_stored_bodies[k].body = [];
                g_stored_bodies[k].used = false;
            }
        }
    }
}

fn recordResponseBodyImpl(
    request_id: []const u8,
    body: []const u8,
    base64_encoded: bool,
    session_opt: (*const CdpPageSession)?,
) {
    if (request_id.len == 0) return;
    ensureStoredBodiesInit();
    let slot: *StoredResponseBody = &g_stored_bodies[0];
    let found_existing = false;
    let k: usize = 0;
    while (k < MAX_STORED_BODIES) : (k += 1) {
        if (g_stored_bodies[k].used && std.mem.eql(u8, g_stored_bodies[k].request_id_buf[0..g_stored_bodies[k].request_id_len], request_id)) {
            slot = &g_stored_bodies[k];
            found_existing = true;
            break;
        }
    }
    if (!found_existing) {
        slot = &g_stored_bodies[g_stored_body_cursor % MAX_STORED_BODIES];
        g_stored_body_cursor += 1;
    }
    if (slot.used && slot.body.len > 0) {
        unsafe { std.heap.c_allocator.free(slot.body); }
        slot.body = [];
    }
    const id_len = @min(request_id.len, slot.request_id_buf.len);
    @memcpy(slot.request_id_buf[0..id_len], request_id[0..id_len]);
    slot.request_id_len = id_len;
    slot.base64_encoded = base64_encoded;
    slot.reader_session_count = 0;
    slot.has_reader_scope = false;
    if (sess := session_opt) {
        slot.has_reader_scope = true;
        let si: usize = 0;
        while (si < sess.network_enabled_sid_count && slot.reader_session_count < 8) : (si += 1) {
            const slen = sess.network_enabled_sid_lens[si];
            if (slen > 0) {
                const dst_idx = slot.reader_session_count;
                @memcpy(slot.reader_session_bufs[dst_idx][0..slen], sess.network_enabled_sids[si][0..slen]);
                slot.reader_session_lens[dst_idx] = slen;
                slot.reader_session_count += 1;
            }
        }
        if (sess.child_network_session_id_len > 0 && slot.reader_session_count < 8) {
            const csid = sess.child_network_session_id_buf[0..sess.child_network_session_id_len];
            let dup_sid = false;
            let ci: usize = 0;
            while (ci < slot.reader_session_count) : (ci += 1) {
                if (std.mem.eql(u8, slot.reader_session_bufs[ci][0..slot.reader_session_lens[ci]], csid)) {
                    dup_sid = true;
                    break;
                }
            }
            if (!dup_sid) {
                const dst_idx = slot.reader_session_count;
                @memcpy(slot.reader_session_bufs[dst_idx][0..csid.len], csid);
                slot.reader_session_lens[dst_idx] = csid.len;
                slot.reader_session_count += 1;
            }
        }
    }
    if (body.len > 0) {
        const dup = unsafe { std.heap.c_allocator.alloc(u8, body.len) } catch {
            slot.body = [];
            slot.used = true;
            return;
        };
        @memcpy(dup, body);
        slot.body = dup;
    } else {
        slot.body = [];
    }
    slot.used = true;
}

pub fn recordResponseBody(request_id: []const u8, body: []const u8, base64_encoded: bool) {
    recordResponseBodyImpl(request_id, body, base64_encoded, null);
}

pub fn recordResponseBodyForSession(session: *const CdpPageSession, request_id: []const u8, body: []const u8, base64_encoded: bool) {
    recordResponseBodyImpl(request_id, body, base64_encoded, session);
}

pub fn findResponseBody(request_id: []const u8): (*const StoredResponseBody)? {
    if (request_id.len == 0 || !g_stored_bodies_inited) return null;
    let i: usize = 0;
    while (i < MAX_STORED_BODIES) : (i += 1) {
        const slot = &g_stored_bodies[i];
        if (slot.used && std.mem.eql(u8, slot.request_id_buf[0..slot.request_id_len], request_id)) {
            return slot;
        }
    }
    return null;
}

pub struct HttpHeaderJoinEntry {
    key: []const u8 = "",
    val: OwnedBytes = OwnedBytes.init(std.heap.page_allocator),
}

pub fn formatHttpHeadersJsonWithSep(raw_headers: []const u8, allocator: std.mem.Allocator, default_sep: []const u8): []const u8 {
    if (raw_headers.len == 0) return "{}";
    let entries = ManagedVec<HttpHeaderJoinEntry>.init(allocator);
    let it = std.mem.splitSequence(u8, raw_headers, "\r\n");
    while (line := it.next()) {
        if (line.len == 0) continue;
        if (colon := std.mem.indexOfScalar(u8, line, ':')) {
            const k_raw = std.mem.trim(u8, line[0..colon], " \t");
            const v_raw = std.mem.trim(u8, line[colon + 1 ..], " \t");
            if (k_raw.len == 0) continue;
            let matched = false;
            let ei: usize = 0;
            while (ei < entries.items.len) : (ei += 1) {
                if (std.ascii.eqlIgnoreCase(entries.items[ei].key, k_raw)) {
                    const sep = if (std.ascii.eqlIgnoreCase(k_raw, "set-cookie")) "\n" else default_sep;
                    entries.items[ei].val.appendSlice(sep) catch break;
                    entries.items[ei].val.appendSlice(v_raw) catch break;
                    matched = true;
                    break;
                }
            }
            if (!matched) {
                let entry = HttpHeaderJoinEntry{
                    key: k_raw,
                    val: OwnedBytes.init(allocator),
                };
                entry.val.appendSlice(v_raw) catch continue;
                entries.push(entry) catch continue;
            }
        }
    }
    if (entries.items.len == 0) return "{}";
    let list = OwnedBytes.init(allocator);
    list.appendByte('{') catch return "{}";
    let i: usize = 0;
    while (i < entries.items.len) : (i += 1) {
        let k_esc_buf: [256]u8 = [0; 256];
        let v_esc_buf: [4096]u8 = [0; 4096];
        const k_esc = escapeJsonString(entries.items[i].key, &k_esc_buf);
        const v_esc = escapeJsonString(entries.items[i].val.items, &v_esc_buf);
        if (i > 0) list.appendByte(',') catch break;
        list.appendByte('"') catch break;
        list.appendSlice(k_esc) catch break;
        list.appendSlice("\":\"") catch break;
        list.appendSlice(v_esc) catch break;
        list.appendByte('"') catch break;
    }
    list.appendByte('}') catch return "{}";
    return list.toOwnedSlice() catch return "{}";
}

pub fn formatHttpHeadersJson(raw_headers: []const u8, allocator: std.mem.Allocator): []const u8 {
    return formatHttpHeadersJsonWithSep(raw_headers, allocator, ", ");
}

pub fn formatHttpHeadersExtraInfoJson(raw_headers: []const u8, allocator: std.mem.Allocator): []const u8 {
    return formatHttpHeadersJsonWithSep(raw_headers, allocator, "\n");
}

pub struct PendingRedirectHop {
    url: []u8 = [],
    method: []u8 = [],
    status_code: u32 = 0,
    status_text: []u8 = [],
    raw_headers: []u8 = [],
    req_headers_text: []u8 = [],
    resp_headers_text: []u8 = [],
    wire_body_len: usize = 0,
}

pub struct PendingFetchBody {
    url_buf: [1024]u8 = [0; 1024],
    url_len: usize = 0,
    final_url: []u8 = [],
    body: []u8 = [],
    status_code: u32 = 200,
    status_text_buf: [64]u8 = [0; 64],
    status_text_len: usize = 0,
    mime_buf: [128]u8 = [0; 128],
    mime_len: usize = 0,
    raw_headers: []u8 = [],
    req_headers_text: []u8 = [],
    resp_headers_text: []u8 = [],
    wire_body_len: usize = 0,
    redirect_count: usize = 0,
    redirect_hops: [6]PendingRedirectHop = [PendingRedirectHop{}; 6],
    has_meta: bool = false,
    failed: bool = false,
    active: bool = false,
    session_ptr: (*void)? = null,
}

const MAX_PENDING_FETCH_BODIES: usize = 32;
@tls let g_pending_fetch_bodies: [MAX_PENDING_FETCH_BODIES]PendingFetchBody = undefined;
@tls let g_pending_fetch_bodies_inited: bool = false;
@tls let g_pending_fetch_cursor: usize = 0;

fn ensurePendingFetchBodiesInit() {
    if (g_pending_fetch_bodies_inited) return;
    g_pending_fetch_bodies_inited = true;
    let i: usize = 0;
    while (i < MAX_PENDING_FETCH_BODIES) : (i += 1) {
        g_pending_fetch_bodies[i] = PendingFetchBody{};
    }
}

fn dupePendingSlice(src: []const u8): []u8 {
    if (src.len == 0) return [];
    // Fixed-size TLS pending fetch ring buffer with manual slot eviction.
    const dup = unsafe { std.heap.c_allocator.alloc(u8, src.len) } catch return [];
    @memcpy(dup, src);
    return dup;
}

fn freePendingRedirectHop(hop: *PendingRedirectHop) {
    unsafe {
        if (hop.url.len > 0) {
            std.heap.c_allocator.free(hop.url);
            hop.url = [];
        }
        if (hop.method.len > 0) {
            std.heap.c_allocator.free(hop.method);
            hop.method = [];
        }
        if (hop.status_text.len > 0) {
            std.heap.c_allocator.free(hop.status_text);
            hop.status_text = [];
        }
        if (hop.raw_headers.len > 0) {
            std.heap.c_allocator.free(hop.raw_headers);
            hop.raw_headers = [];
        }
        if (hop.req_headers_text.len > 0) {
            std.heap.c_allocator.free(hop.req_headers_text);
            hop.req_headers_text = [];
        }
        if (hop.resp_headers_text.len > 0) {
            std.heap.c_allocator.free(hop.resp_headers_text);
            hop.resp_headers_text = [];
        }
    }
    hop.status_code = 0;
    hop.wire_body_len = 0;
}

fn writePendingFetchSlot(
    session_ptr: (*void)?,
    url: []const u8,
    final_url: []const u8,
    body: []const u8,
    status_code: u32,
    status_text: []const u8,
    raw_headers: []const u8,
    mime_type: []const u8,
    req_headers_text: []const u8,
    resp_headers_text: []const u8,
    wire_body_len: usize,
    redirect_count: usize,
    redirect_hops: []const RedirectHop,
    has_meta: bool,
    failed: bool,
) {
    if (url.len == 0) return;
    ensurePendingFetchBodiesInit();
    let slot = &g_pending_fetch_bodies[g_pending_fetch_cursor % MAX_PENDING_FETCH_BODIES];
    g_pending_fetch_cursor += 1;
    unsafe {
        if (slot.active && slot.body.len > 0) {
            std.heap.c_allocator.free(slot.body);
        }
        slot.body = [];
        if (slot.active && slot.final_url.len > 0) {
            std.heap.c_allocator.free(slot.final_url);
        }
        slot.final_url = [];
        if (slot.active && slot.raw_headers.len > 0) {
            std.heap.c_allocator.free(slot.raw_headers);
        }
        slot.raw_headers = [];
        if (slot.active && slot.req_headers_text.len > 0) {
            std.heap.c_allocator.free(slot.req_headers_text);
        }
        slot.req_headers_text = [];
        if (slot.active && slot.resp_headers_text.len > 0) {
            std.heap.c_allocator.free(slot.resp_headers_text);
        }
        slot.resp_headers_text = [];
    }
    let hi: usize = 0;
    while (hi < 6) : (hi += 1) {
        if (slot.active) {
            freePendingRedirectHop(&slot.redirect_hops[hi]);
        } else {
            slot.redirect_hops[hi] = PendingRedirectHop{};
        }
    }
    slot.redirect_count = 0;

    const u_len = @min(url.len, slot.url_buf.len);
    @memcpy(slot.url_buf[0..u_len], url[0..u_len]);
    slot.url_len = u_len;
    slot.final_url = dupePendingSlice(final_url);
    slot.status_code = status_code;
    const st_len = @min(status_text.len, slot.status_text_buf.len);
    if (st_len > 0) @memcpy(slot.status_text_buf[0..st_len], status_text[0..st_len]);
    slot.status_text_len = st_len;
    const m_len = @min(mime_type.len, slot.mime_buf.len);
    if (m_len > 0) @memcpy(slot.mime_buf[0..m_len], mime_type[0..m_len]);
    slot.mime_len = m_len;
    slot.wire_body_len = wire_body_len;
    slot.has_meta = has_meta;
    slot.failed = failed;
    slot.body = dupePendingSlice(body);
    slot.raw_headers = dupePendingSlice(raw_headers);
    slot.req_headers_text = dupePendingSlice(req_headers_text);
    slot.resp_headers_text = dupePendingSlice(resp_headers_text);
    const hop_cap = @min(redirect_count, @min(redirect_hops.len, 6));
    slot.redirect_count = hop_cap;
    let hj: usize = 0;
    while (hj < hop_cap) : (hj += 1) {
        const src_hop = redirect_hops[hj];
        slot.redirect_hops[hj] = PendingRedirectHop{
            url: dupePendingSlice(src_hop.url),
            method: dupePendingSlice(src_hop.method),
            status_code: src_hop.status_code,
            status_text: dupePendingSlice(src_hop.status_text),
            raw_headers: dupePendingSlice(src_hop.raw_headers),
            req_headers_text: dupePendingSlice(src_hop.req_headers_text),
            resp_headers_text: dupePendingSlice(src_hop.resp_headers_text),
            wire_body_len: src_hop.wire_body_len,
        };
    }
    slot.active = true;
    slot.session_ptr = session_ptr;
}

pub fn recordPendingFetchBody(url: []const u8, body: []const u8) {
    writePendingFetchSlot(null, url, "", body, 200, "OK", "", "", "", "", 0, 0, [], false, false);
}

pub fn recordPendingFetchBodyForSession(session_ptr: (*void)?, url: []const u8, body: []const u8) {
    writePendingFetchSlot(session_ptr, url, "", body, 200, "OK", "", "", "", "", 0, 0, [], false, false);
}

pub fn recordPendingFetchFailed(url: []const u8) {
    writePendingFetchSlot(null, url, "", "", 0, "", "", "", "", "", 0, 0, [], false, true);
}

pub fn recordPendingFetchFailedWithError(url: []const u8, err_text: []const u8) {
    writePendingFetchSlot(null, url, "", "", 0, err_text, "", "", "", "", 0, 0, [], false, true);
}

pub fn recordPendingFetchFailedWithErrorForSession(session_ptr: (*void)?, url: []const u8, err_text: []const u8) {
    writePendingFetchSlot(session_ptr, url, "", "", 0, err_text, "", "", "", "", 0, 0, [], false, true);
}

pub fn recordPendingFetchMeta(
    url: []const u8,
    body: []const u8,
    status_code: u32,
    status_text: []const u8,
    raw_headers: []const u8,
    mime_type: []const u8,
    req_headers_text: []const u8,
    resp_headers_text: []const u8,
    wire_body_len: usize,
) {
    writePendingFetchSlot(null, url, "", body, status_code, status_text, raw_headers, mime_type, req_headers_text, resp_headers_text, wire_body_len, 0, [], true, false);
}

pub fn recordPendingFetchMetaForSession(
    session_ptr: (*void)?,
    url: []const u8,
    body: []const u8,
    status_code: u32,
    status_text: []const u8,
    raw_headers: []const u8,
    mime_type: []const u8,
    req_headers_text: []const u8,
    resp_headers_text: []const u8,
    wire_body_len: usize,
) {
    writePendingFetchSlot(session_ptr, url, "", body, status_code, status_text, raw_headers, mime_type, req_headers_text, resp_headers_text, wire_body_len, 0, [], true, false);
}

pub fn recordPendingFetchMetaWithRedirects(
    url: []const u8,
    final_url: []const u8,
    body: []const u8,
    status_code: u32,
    status_text: []const u8,
    raw_headers: []const u8,
    mime_type: []const u8,
    req_headers_text: []const u8,
    resp_headers_text: []const u8,
    wire_body_len: usize,
    redirect_count: usize,
    redirect_hops: [6]RedirectHop,
) {
    writePendingFetchSlot(null, url, final_url, body, status_code, status_text, raw_headers, mime_type, req_headers_text, resp_headers_text, wire_body_len, redirect_count, redirect_hops[0..], true, false);
}

pub fn recordPendingFetchMetaWithRedirectsForSession(
    session_ptr: (*void)?,
    url: []const u8,
    final_url: []const u8,
    body: []const u8,
    status_code: u32,
    status_text: []const u8,
    raw_headers: []const u8,
    mime_type: []const u8,
    req_headers_text: []const u8,
    resp_headers_text: []const u8,
    wire_body_len: usize,
    redirect_count: usize,
    redirect_hops: [6]RedirectHop,
) {
    writePendingFetchSlot(session_ptr, url, final_url, body, status_code, status_text, raw_headers, mime_type, req_headers_text, resp_headers_text, wire_body_len, redirect_count, redirect_hops[0..], true, false);
}

pub struct PendingFetchResult {
    found: bool = false,
    final_url: []const u8 = "",
    body: []const u8 = "",
    status_code: u32 = 200,
    status_text_buf: [64]u8 = [0; 64],
    status_text_len: usize = 0,
    mime_buf: [128]u8 = [0; 128],
    mime_len: usize = 0,
    raw_headers: []const u8 = "",
    req_headers_text: []const u8 = "",
    resp_headers_text: []const u8 = "",
    wire_body_len: usize = 0,
    redirect_count: usize = 0,
    redirect_hops: [6]PendingRedirectHop = [PendingRedirectHop{}; 6],
    has_meta: bool = false,
    failed: bool = false,
}

fn takePendingFetchSlot(slot: *PendingFetchBody): PendingFetchResult {
    const b = slot.body;
    const fu = slot.final_url;
    const h = slot.raw_headers;
    const req_ht = slot.req_headers_text;
    const resp_ht = slot.resp_headers_text;
    const rc = slot.redirect_count;
    const is_failed = slot.failed;
    slot.body = [];
    slot.final_url = [];
    slot.raw_headers = [];
    slot.req_headers_text = [];
    slot.resp_headers_text = [];
    slot.redirect_count = 0;
    slot.failed = false;
    slot.active = false;
    slot.session_ptr = null;
    let res = PendingFetchResult{
        found: true,
        final_url: fu,
        body: b,
        status_code: slot.status_code,
        status_text_len: slot.status_text_len,
        mime_len: slot.mime_len,
        raw_headers: h,
        req_headers_text: req_ht,
        resp_headers_text: resp_ht,
        wire_body_len: slot.wire_body_len,
        redirect_count: rc,
        has_meta: slot.has_meta,
        failed: is_failed,
    };
    let hi: usize = 0;
    while (hi < 6) : (hi += 1) {
        res.redirect_hops[hi] = slot.redirect_hops[hi];
        slot.redirect_hops[hi] = PendingRedirectHop{};
    }
    if (slot.status_text_len > 0) @memcpy(res.status_text_buf[0..slot.status_text_len], slot.status_text_buf[0..slot.status_text_len]);
    if (slot.mime_len > 0) @memcpy(res.mime_buf[0..slot.mime_len], slot.mime_buf[0..slot.mime_len]);
    return res;
}

pub fn consumePendingFetchBody(url: []const u8): PendingFetchResult {
    return consumePendingFetchBodyForSession(null, url);
}

pub fn consumePendingFetchBodyForSession(session_ptr: (*void)?, url: []const u8): PendingFetchResult {
    if (url.len == 0 || !g_pending_fetch_bodies_inited) return PendingFetchResult{};
    let i: usize = 0;
    while (i < MAX_PENDING_FETCH_BODIES) : (i += 1) {
        let slot = &g_pending_fetch_bodies[i];
        if (!slot.active || !std.mem.eql(u8, slot.url_buf[0..slot.url_len], url)) continue;
        if (session_ptr != null) {
            if (slot.session_ptr != null && unsafe { @intFromPtr(slot.session_ptr.?) == @intFromPtr(session_ptr.?) }) {
                return takePendingFetchSlot(slot);
            }
        } else if (slot.session_ptr == null) {
            return takePendingFetchSlot(slot);
        }
    }
    if (session_ptr != null) {
        let j: usize = 0;
        while (j < MAX_PENDING_FETCH_BODIES) : (j += 1) {
            let slot = &g_pending_fetch_bodies[j];
            if (slot.active && slot.session_ptr == null && std.mem.eql(u8, slot.url_buf[0..slot.url_len], url)) {
                return takePendingFetchSlot(slot);
            }
        }
    }
    return PendingFetchResult{};
}

fn jsonEscapeBody(src: []const u8, allocator: std.mem.Allocator): ([]u8)! {
    let extra: usize = 0;
    let i: usize = 0;
    while (i < src.len) : (i += 1) {
        const c = src[i];
        if (c == '"' || c == '\\' || c == '\n' || c == '\r' || c == '\t') {
            extra += 1;
        } else if (c < 0x20) {
            extra += 5;
        }
    }
    // Caller receives ownership of escaped buffer (freed via session allocator/arena).
    let out = unsafe { allocator.alloc(u8, src.len + extra) } catch return error.OutOfMemory;
    let pos: usize = 0;
    i = 0;
    while (i < src.len) : (i += 1) {
        const c = src[i];
        if (c == '"') {
            out[pos] = '\\'; out[pos + 1] = '"'; pos += 2;
        } else if (c == '\\') {
            out[pos] = '\\'; out[pos + 1] = '\\'; pos += 2;
        } else if (c == '\n') {
            out[pos] = '\\'; out[pos + 1] = 'n'; pos += 2;
        } else if (c == '\r') {
            out[pos] = '\\'; out[pos + 1] = 'r'; pos += 2;
        } else if (c == '\t') {
            out[pos] = '\\'; out[pos + 1] = 't'; pos += 2;
        } else if (c < 0x20) {
            const hex = "0123456789abcdef";
            out[pos] = '\\';
            out[pos + 1] = 'u';
            out[pos + 2] = '0';
            out[pos + 3] = '0';
            out[pos + 4] = hex[(c >> 4) & 0x0F];
            out[pos + 5] = hex[c & 0x0F];
            pos += 6;
        } else {
            out[pos] = c;
            pos += 1;
        }
    }
    return out[0..pos];
}

fn sanitizeAcceptEncoding(allocator: std.mem.Allocator, raw: []const u8): []const u8 {
    const search_key = "accept-encoding";
    let found_idx: usize? = null;
    const key_len = search_key.len;

    let i: usize = 0;
    while (i + key_len <= raw.len) : (i += 1) {
        let is_match = true;
        let j: usize = 0;
        while (j < key_len) : (j += 1) {
            if (std.ascii.toLower(raw[i + j]) != search_key[j]) {
                is_match = false;
                break;
            }
        }
        if (is_match) {
            found_idx = i;
            break;
        }
    }

    if (found_idx == null) {
        return unsafe { allocator.dupe(u8, raw) } catch raw;
    }

    let cursor = found_idx.? + key_len;
    while (cursor < raw.len && (raw[cursor] == '"' || raw[cursor] == ':' || raw[cursor] == ' ' || raw[cursor] == '\t')) : (cursor += 1) {}
    if (cursor >= raw.len) return unsafe { allocator.dupe(u8, raw) } catch raw;

    let val_start: usize = cursor;
    let val_end: usize = cursor;
    if (cursor > 0 && raw[cursor - 1] == '"') {
        while (val_end < raw.len && raw[val_end] != '"') : (val_end += 1) {}
    } else if (raw[cursor] == '"') {
        cursor += 1;
        val_start = cursor;
        val_end = cursor;
        while (val_end < raw.len && raw[val_end] != '"') : (val_end += 1) {}
    } else {
        while (val_end < raw.len && raw[val_end] != '\r' && raw[val_end] != '\n' && raw[val_end] != '}') : (val_end += 1) {}
    }

    const val = raw[val_start..val_end];
    let needs_sanitize = false;
    if (std.mem.indexOf(u8, val, "deflate") != null || std.mem.indexOf(u8, val, "zstd") != null) {
        needs_sanitize = true;
    }

    if (!needs_sanitize) {
        return unsafe { allocator.dupe(u8, raw) } catch raw;
    }

    const repl = "gzip, br";
    const new_len = raw.len - val.len + repl.len;
    let buf = unsafe { allocator.alloc(u8, new_len) } catch return unsafe { allocator.dupe(u8, raw) } catch raw;
    @memcpy(buf[0..val_start], raw[0..val_start]);
    @memcpy(buf[val_start .. val_start + repl.len], repl);
    @memcpy(buf[val_start + repl.len .. new_len], raw[val_end..]);
    return buf;
}

pub struct NetworkHandler {
    static fn handle(session: *CdpPageSession, req: CdpRequest, out_buf: []u8): CdpResponse {
        // 1. Network lifecycle & buffering
        if (std.mem.eql(u8, req.method, "Network.enable")) {
            if (req.session_id.len > 0 && session.dedicated_workers.findWorkerBySessionId(req.session_id) != null) {
                return CdpResponse.ok(req.id, "{}");
            }
            const max_buf = extractJsonInt(req.params_raw, "maxTotalBufferSize");
            * = max_buf;
            session.enableNetworkSession(req.session_id);
            if (req.session_id.len > 0 && !std.mem.eql(u8, req.session_id, "capsurf-session-001")) {
                if (session.target_registry.findFrameIdBySessionId(req.session_id) != null) {
                    const slen = @min(req.session_id.len, session.child_network_session_id_buf.len);
                    @memcpy(session.child_network_session_id_buf[0..slen], req.session_id[0..slen]);
                    session.child_network_session_id_len = slen;
                }
            }
            return CdpResponse.ok(req.id, "{}");
        }

        if (std.mem.eql(u8, req.method, "Network.disable")) {
            session.disableNetworkSession(req.session_id);
            return CdpResponse.ok(req.id, "{}");
        }

        // 2. Cache & ServiceWorker controls
        if (std.mem.eql(u8, req.method, "Network.setCacheDisabled") ||
            std.mem.eql(u8, req.method, "Network.setBypassServiceWorker") ||
            std.mem.eql(u8, req.method, "Network.clearBrowserCache")) {
            return CdpResponse.ok(req.id, "{}");
        }

        // 3. UserAgent & Extra HTTP Headers
        if (std.mem.eql(u8, req.method, "Network.setUserAgentOverride")) {
            const ua = extractJsonString(req.params_raw, "userAgent") ?? "";
            session.setUserAgentOverride(ua);
            return CdpResponse.ok(req.id, "{}");
        }

        if (std.mem.eql(u8, req.method, "Network.setExtraHTTPHeaders")) {
            // Save extra headers JSON object `{...}` for subsequent fetch and navigation pipelines
            let raw_to_save: []const u8 = "{}";
            if (h_key_pos := std.mem.indexOf(u8, req.params_raw, "\"headers\"")) {
                let p = h_key_pos + 9;
                while (p < req.params_raw.len && (req.params_raw[p] == ' ' || req.params_raw[p] == ':' || req.params_raw[p] == '\t')) : (p += 1) {}
                if (p < req.params_raw.len && req.params_raw[p] == '{') {
                    const obj_start = p;
                    let depth: usize = 0;
                    let in_str = false;
                    let esc = false;
                    while (p < req.params_raw.len) : (p += 1) {
                        const ch = req.params_raw[p];
                        if (in_str) {
                            if (esc) { esc = false; }
                            else if (ch == '\\') { esc = true; }
                            else if (ch == '"') { in_str = false; }
                        } else {
                            if (ch == '"') { in_str = true; }
                            else if (ch == '{') { depth += 1; }
                            else if (ch == '}') {
                                if (depth > 0) depth -= 1;
                                if (depth == 0) {
                                    p += 1;
                                    break;
                                }
                            }
                        }
                    }
                    if (depth == 0 && p > obj_start) {
                        raw_to_save = req.params_raw[obj_start..p];
                    }
                }
            } else {
                const headers_str = extractJsonString(req.params_raw, "headers") ?? "";
                if (headers_str.len > 0) raw_to_save = headers_str;
            }
            session.extra_headers = sanitizeAcceptEncoding(session.allocator, raw_to_save);
            markFreshExtraHeaders();
            if (session.dom_ctx != null) {
                session.dom_ctx.?.extra_headers = session.extra_headers;
            }
            return CdpResponse.ok(req.id, "{}");
        }

fn extractUrlsParam(params_raw: []const u8, out_urls: *[16][]const u8): usize {
    const key_pos = std.mem.indexOf(u8, params_raw, "\"urls\"") orelse return 0;
    let p = key_pos + 6;
    while (p < params_raw.len && (params_raw[p] == ' ' || params_raw[p] == ':' || params_raw[p] == '\t' || params_raw[p] == '\r' || params_raw[p] == '\n')) : (p += 1) {}
    if (p >= params_raw.len || params_raw[p] != '[') return 0;
    p += 1;
    let count: usize = 0;
    while (p < params_raw.len && count < out_urls.len) {
        while (p < params_raw.len && (params_raw[p] == ' ' || params_raw[p] == ',' || params_raw[p] == '\t' || params_raw[p] == '\r' || params_raw[p] == '\n')) : (p += 1) {}
        if (p >= params_raw.len || params_raw[p] == ']') break;
        if (params_raw[p] != '"') break;
        p += 1;
        const start = p;
        while (p < params_raw.len && params_raw[p] != '"') : (p += 1) {
            if (params_raw[p] == '\\' && p + 1 < params_raw.len) p += 1;
        }
        if (p >= params_raw.len) break;
        out_urls[count] = params_raw[start..p];
        count += 1;
        p += 1;
    }
    return count;
}

fn cookieMatchesAnyUrl(ck: *const CookieEntry, urls: []const []const u8): bool {
    if (urls.len == 0) return true;
    for (u of urls) {
        if (parts := parseUrlParts(u)) {
            const host_ok = if (ck.host_only) std.ascii.eqlIgnoreCase(ck.host, parts.host) else domainMatches(ck.host, parts.host);
            if (!host_ok) continue;
            if (ck.secure && !parts.trustworthy) continue;
            if (!pathMatches(ck.path, parts.path)) continue;
            return true;
        }
    }
    return false;
}

// 4. Cookie retrieval: real integration with session.cookie_jar
        if (std.mem.eql(u8, req.method, "Network.getCookies") ||
            std.mem.eql(u8, req.method, "Network.getAllCookies") ||
            std.mem.eql(u8, req.method, "Storage.getCookies")) {
            const bctx = extractJsonString(req.params_raw, "browserContextId") ?? "";
            if (bctx.len > 0 && !session.getBrowserTargetRegistry().hasBrowserContext(bctx)) {
                return CdpResponse.err(req.id, -32000, "Failed to find browser context");
            }
            const jar = session.getCookieJarForContext(bctx) ?? session.getActiveCookieJar();
            const cookies = jar.getAll();
            if (cookies.len == 0) {
                return CdpResponse.ok(req.id, "{\"cookies\":[]}");
            }

            let url_slices: [16][]const u8 = ["" ; 16];
            let url_count: usize = 0;
            if (std.mem.eql(u8, req.method, "Network.getCookies")) {
                url_count = extractUrlsParam(req.params_raw, &url_slices);
            }
            const filter_urls = url_slices[0..url_count];

            let cursor: usize = 0;
            const prefix = "{\"cookies\":[";
            @memcpy(out_buf[cursor .. cursor + prefix.len], prefix);
            cursor += prefix.len;

            let first: bool = true;
            let i: usize = 0;
            while (i < cookies.len) : (i += 1) {
                if (!cookieMatchesAnyUrl(&cookies[i], filter_urls)) continue;
                const cdp_ck = entryToCdp(&cookies[i]);
                if (!first) {
                    if (cursor < out_buf.len) {
                        out_buf[cursor] = ',';
                        cursor += 1;
                    }
                }
                first = false;
                const chunk = std.fmt.bufPrint(
                    out_buf[cursor..],
                    "{{\"name\":\"{s}\",\"value\":\"{s}\",\"domain\":\"{s}\",\"path\":\"{s}\",\"size\":{d},\"httpOnly\":{s},\"secure\":{s},\"session\":{s},\"sameSite\":\"{s}\"}}",
                    .{
                        cdp_ck.name,
                        cdp_ck.value,
                        cdp_ck.domain,
                        cdp_ck.path,
                        cdp_ck.size,
                        if (cdp_ck.http_only) "true" else "false",
                        if (cdp_ck.secure) "true" else "false",
                        if (cdp_ck.session) "true" else "false",
                        cdp_ck.same_site,
                    },
                ) catch break;
                cursor += chunk.len;
            }
            if (cursor + 2 <= out_buf.len) {
                out_buf[cursor] = ']';
                out_buf[cursor + 1] = '}';
                cursor += 2;
            }
            return CdpResponse.ok(req.id, out_buf[0..cursor]);
        }

        // 5. Cookie mutation: real storage into session.cookie_jar
        if (std.mem.eql(u8, req.method, "Network.setCookie")) {
            const bctx = extractJsonString(req.params_raw, "browserContextId") ?? "";
            if (bctx.len > 0 && !session.getBrowserTargetRegistry().hasBrowserContext(bctx)) {
                return CdpResponse.err(req.id, -32000, "Failed to find browser context");
            }
            const jar = session.getCookieJarForContext(bctx) ?? session.getActiveCookieJar();

            const name = extractJsonString(req.params_raw, "name") ?? "";
            const val = extractJsonString(req.params_raw, "value") ?? "";
            const domain = extractJsonString(req.params_raw, "domain") ?? "";
            const path = extractJsonString(req.params_raw, "path") ?? "";
            const url_param = extractJsonString(req.params_raw, "url") ?? "";
            const is_secure_opt = extractJsonBool(req.params_raw, "secure");
            const same_site = extractJsonString(req.params_raw, "sameSite") ?? "";
            const is_http_only = extractJsonBool(req.params_raw, "httpOnly") ?? false;

            if (name.len > 0) {
                let url_str: []const u8 = "";
                if (url_param.len > 0) {
                    url_str = url_param;
                } else {
                    let d = if (domain.len > 0) domain else "localhost";
                    if (d.len > 0 && d[0] == '.') d = d[1..];
                    const p = if (path.len > 0) path else "/";
                    const is_sec = is_secure_opt ?? false;
                    const scheme = if (is_sec) "https" else "http";
                    url_str = std.fmt.allocPrint(
                        session.allocator,
                        "{s}://{s}{s}",
                        .{ scheme, d, p },
                    ) catch "";
                }

                let d_buf: [256]u8 = [0; 256];
                let d_str: []const u8 = "";
                if (domain.len > 0) {
                    let d = domain;
                    if (d.len > 0 && d[0] == '.') d = d[1..];
                    d_str = std.fmt.bufPrint(&d_buf, "; Domain={s}", .{d}) catch "";
                }

                let p_buf: [256]u8 = [0; 256];
                let p = path;
                if (p.len == 0 && url_param.len > 0) {
                    if (up := parseUrlParts(url_param)) {
                        p = up.path;
                    }
                }
                if (p.len == 0) p = "/";
                const p_str = std.fmt.bufPrint(&p_buf, "; Path={s}", .{p}) catch "; Path=/";

                let ss_buf: [32]u8 = [0; 32];
                let ss_str: []const u8 = "";
                if (same_site.len > 0) {
                    ss_str = std.fmt.bufPrint(&ss_buf, "; SameSite={s}", .{same_site}) catch "";
                }

                let is_sec = is_secure_opt ?? false;
                if (is_secure_opt == null && url_param.len > 0 && std.mem.startsWith(u8, url_param, "https://")) {
                    is_sec = true;
                }
                const sec_str = if (is_sec) "; Secure" else "";
                const ho_str = if (is_http_only) "; HttpOnly" else "";

                let set_cookie_buf = OwnedBytes.init(session.allocator);
                set_cookie_buf.appendFmt(
                    "{s}={s}{s}{s}{s}{s}{s}",
                    .{ name, val, d_str, p_str, sec_str, ho_str, ss_str },
                ) catch {};
                const set_cookie_str = set_cookie_buf.asSlice();

                if (url_str.len > 0 && set_cookie_str.len > 0) {
                    * = jar.setFromHeader(url_str, set_cookie_str, null);
                }
            }
            return CdpResponse.ok(req.id, "{\"success\":true}");
        }

        if (std.mem.eql(u8, req.method, "Network.setCookies") ||
            std.mem.eql(u8, req.method, "Storage.setCookies")) {
            const bctx = extractJsonString(req.params_raw, "browserContextId") ?? "";
            if (bctx.len > 0 && !session.getBrowserTargetRegistry().hasBrowserContext(bctx)) {
                return CdpResponse.err(req.id, -32000, "Failed to find browser context");
            }
            const jar = session.getCookieJarForContext(bctx) ?? session.getActiveCookieJar();

            const cookies_key = "\"cookies\"";
            if (cookies_pos := std.mem.indexOf(u8, req.params_raw, cookies_key)) {
                let pos = cookies_pos + cookies_key.len;
                while (pos < req.params_raw.len && req.params_raw[pos] != '[') : (pos += 1) {}
                if (pos < req.params_raw.len && req.params_raw[pos] == '[') {
                    pos += 1;
                    while (pos < req.params_raw.len) {
                        while (pos < req.params_raw.len && (req.params_raw[pos] == ' ' || req.params_raw[pos] == ',' || req.params_raw[pos] == '\t' || req.params_raw[pos] == '\r' || req.params_raw[pos] == '\n')) : (pos += 1) {}
                        if (pos >= req.params_raw.len || req.params_raw[pos] == ']') break;
                        if (req.params_raw[pos] == '{') {
                            const obj_start = pos;
                            let depth: i32 = 0;
                            let in_str = false;
                            let escaped = false;
                            while (pos < req.params_raw.len) : (pos += 1) {
                                const ch = req.params_raw[pos];
                                if (escaped) {
                                    escaped = false;
                                    continue;
                                }
                                if (ch == '\\' && in_str) {
                                    escaped = true;
                                    continue;
                                }
                                if (ch == '"') {
                                    in_str = !in_str;
                                    continue;
                                }
                                if (!in_str) {
                                    if (ch == '{') depth += 1;
                                    if (ch == '}') {
                                        depth -= 1;
                                        if (depth == 0) {
                                            pos += 1;
                                            break;
                                        }
                                    }
                                }
                            }
                            const obj_str = req.params_raw[obj_start..pos];
                            const name = extractJsonString(obj_str, "name") ?? "";
                            const val = extractJsonString(obj_str, "value") ?? "";
                            const domain = extractJsonString(obj_str, "domain") ?? "";
                            const path = extractJsonString(obj_str, "path") ?? "";
                            const url_param = extractJsonString(obj_str, "url") ?? "";
                            const is_secure_opt = extractJsonBool(obj_str, "secure");
                            const same_site = extractJsonString(obj_str, "sameSite") ?? "";
                            const is_http_only = extractJsonBool(obj_str, "httpOnly") ?? false;

                            if (name.len > 0) {
                                let url_str: []const u8 = "";
                                if (url_param.len > 0) {
                                    url_str = url_param;
                                } else {
                                    let d = if (domain.len > 0) domain else "localhost";
                                    if (d.len > 0 && d[0] == '.') d = d[1..];
                                    const p = if (path.len > 0) path else "/";
                                    const is_sec = is_secure_opt ?? false;
                                    const scheme = if (is_sec) "https" else "http";
                                    url_str = std.fmt.allocPrint(
                                        session.allocator,
                                        "{s}://{s}{s}",
                                        .{ scheme, d, p },
                                    ) catch "";
                                }

                                let d_buf: [256]u8 = [0; 256];
                                let d_str: []const u8 = "";
                                if (domain.len > 0) {
                                    let d = domain;
                                    if (d.len > 0 && d[0] == '.') d = d[1..];
                                    d_str = std.fmt.bufPrint(&d_buf, "; Domain={s}", .{d}) catch "";
                                }

                                let p_buf: [256]u8 = [0; 256];
                                let p = path;
                                if (p.len == 0 && url_param.len > 0) {
                                    if (up := parseUrlParts(url_param)) {
                                        p = up.path;
                                    }
                                }
                                if (p.len == 0) p = "/";
                                const p_str = std.fmt.bufPrint(&p_buf, "; Path={s}", .{p}) catch "; Path=/";

                                let ss_buf: [32]u8 = [0; 32];
                                let ss_str: []const u8 = "";
                                if (same_site.len > 0) {
                                    ss_str = std.fmt.bufPrint(&ss_buf, "; SameSite={s}", .{same_site}) catch "";
                                }

                                let is_sec = is_secure_opt ?? false;
                                if (is_secure_opt == null && url_param.len > 0 && std.mem.startsWith(u8, url_param, "https://")) {
                                    is_sec = true;
                                }
                                const sec_str = if (is_sec) "; Secure" else "";
                                const ho_str = if (is_http_only) "; HttpOnly" else "";

                                let set_cookie_buf = OwnedBytes.init(session.allocator);
                                set_cookie_buf.appendFmt(
                                    "{s}={s}{s}{s}{s}{s}{s}",
                                    .{ name, val, d_str, p_str, sec_str, ho_str, ss_str },
                                ) catch {};
                                const set_cookie_str = set_cookie_buf.asSlice();

                                if (url_str.len > 0 && set_cookie_str.len > 0) {
                                    * = jar.setFromHeader(url_str, set_cookie_str, null);
                                }
                            }
                        } else {
                            pos += 1;
                        }
                    }
                }
            }
            return CdpResponse.ok(req.id, "{}");
        }

        if (std.mem.eql(u8, req.method, "Network.deleteCookies")) {
            const bctx = extractJsonString(req.params_raw, "browserContextId") ?? "";
            if (bctx.len > 0 && !session.getBrowserTargetRegistry().hasBrowserContext(bctx)) {
                return CdpResponse.err(req.id, -32000, "Failed to find browser context");
            }
            const jar = session.getCookieJarForContext(bctx) ?? session.getActiveCookieJar();
            const name = extractJsonString(req.params_raw, "name") ?? "";
            if (name.len > 0) {
                const url = extractJsonString(req.params_raw, "url") ?? "";
                const domain = extractJsonString(req.params_raw, "domain") ?? "";
                const path = extractJsonString(req.params_raw, "path") ?? "";
                * = jar.remove(name, url, domain, path);
            } else {
                jar.clear();
            }
            return CdpResponse.ok(req.id, "{}");
        }

        if (std.mem.eql(u8, req.method, "Network.clearBrowserCookies") ||
            std.mem.eql(u8, req.method, "Storage.clearCookies")) {
            const bctx = extractJsonString(req.params_raw, "browserContextId") ?? "";
            if (bctx.len > 0 && !session.getBrowserTargetRegistry().hasBrowserContext(bctx)) {
                return CdpResponse.err(req.id, -32000, "Failed to find browser context");
            }
            const jar = session.getCookieJarForContext(bctx) ?? session.getActiveCookieJar();
            jar.clear();
            return CdpResponse.ok(req.id, "{}");
        }

        // 6. Network emulation & response body stubs
        if (std.mem.eql(u8, req.method, "Network.emulateNetworkConditions")) {
            const offline = extractJsonBool(req.params_raw, "offline") ?? false;
            const prev_offline = session.network_offline;
            session.network_offline = offline;
            session.applyNetworkConditionsToJs(prev_offline != offline);
            return CdpResponse.ok(req.id, "{}");
        }

        if (std.mem.eql(u8, req.method, "Network.emulateNetworkConditionsByRule")) {
            return CdpResponse.ok(req.id, "{\"ruleIds\":[]}");
        }

        if (std.mem.eql(u8, req.method, "Network.getResponseBody")) {
            const req_id = extractJsonString(req.params_raw, "requestId") ?? "";
            const rec_opt = findResponseBody(req_id);
            if (rec_opt == null) {
                return CdpResponse.err(req.id, -32000, "No resource with given identifier found");
            }
            const rec = rec_opt.?;
            if (req.session_id.len > 0 && rec.has_reader_scope) {
                let allowed = false;
                let ri: usize = 0;
                while (ri < rec.reader_session_count) : (ri += 1) {
                    if (std.mem.eql(u8, rec.reader_session_bufs[ri][0..rec.reader_session_lens[ri]], req.session_id)) {
                        allowed = true;
                        break;
                    }
                }
                if (!allowed) {
                    return CdpResponse.err(req.id, -32000, "No resource with given identifier found");
                }
            }
            const prefix = "{\"body\":\"";
            const suffix = if (rec.base64_encoded) "\",\"base64Encoded\":true}" else "\",\"base64Encoded\":false}";

            let body_escaped: []const u8 = rec.body;
            let allocated_escaped: ([]u8)? = null;
            if (!rec.base64_encoded) {
                const esc = jsonEscapeBody(rec.body, session.allocator) catch return CdpResponse.err(req.id, -32000, "Out of memory");
                allocated_escaped = esc;
                body_escaped = esc;
            }
            defer if (allocated_escaped != null) {
                unsafe { session.allocator.free(allocated_escaped.?); }
            }

            const total_len = prefix.len + body_escaped.len + suffix.len;
            if (out_buf.len >= total_len) {
                @memcpy(out_buf[0..prefix.len], prefix);
                @memcpy(out_buf[prefix.len .. prefix.len + body_escaped.len], body_escaped);
                @memcpy(out_buf[prefix.len + body_escaped.len .. total_len], suffix);
                return CdpResponse.ok(req.id, out_buf[0..total_len]);
            } else {
                // Returned CDP response payload slice owned by session allocator/arena.
                let res_mem = unsafe { session.allocator.alloc(u8, total_len) } catch return CdpResponse.err(req.id, -32000, "Out of memory");
                @memcpy(res_mem[0..prefix.len], prefix);
                @memcpy(res_mem[prefix.len .. prefix.len + body_escaped.len], body_escaped);
                @memcpy(res_mem[prefix.len + body_escaped.len .. total_len], suffix);
                return CdpResponse.ok(req.id, res_mem);
            }
        }

        // 7. Generic fallback for any other Network or Storage domain methods
        if (std.mem.startsWith(u8, req.method, "Network.") ||
            std.mem.startsWith(u8, req.method, "Storage.")) {
            return CdpResponse.ok(req.id, "{}");
        }

        return CdpResponse.err(req.id, -32601, "'Network' domain method not implemented");
    }
}
