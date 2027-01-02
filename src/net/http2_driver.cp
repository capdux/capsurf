// src/net/http2_driver.cp
// Pure-CP, Strict-RAII HTTP/2 Client Driver (RFC 9113 / RFC 7541).
// Reuses `cap:http` H2 framing, HPACK codec, and `H2FrameDispatcher` with zero raw allocations.

import { ManagedVec } from "cap:col";
import {
    H2_DEFAULT_MAX_FRAME_SIZE,
    H2_FLAG_END_HEADERS,
    H2_FLAG_END_STREAM,
    H2ClientSession,
    H2DispatchEventKind,
    H2FlowControl,
    H2FrameDispatcher,
    H2Stream,
    H2StreamState,
    HPACK_DEFAULT_MAX_HEADER_LIST_SIZE,
    HpackIndexMode,
    HpackSessionCodec,
    encodeClientPreface,
    encodeDataWindowed,
    encodeHeaderBlockFrames,
    isSensitiveHeader,
    lowercaseHeaderName,
    shouldSkipRequestHeader,
} from "cap:http";
import { DataWindowState, DataWriteResult } from "cap:http";

const H2_LOCAL_INITIAL_WINDOW: u32 = 4 * 1024 * 1024;
const H2_LOCAL_MAX_HEADER_LIST: u32 = 65536;
const H2_WINDOW_REPLENISH_THRESHOLD: u32 = 2 * 1024 * 1024;
const H2_INITIAL_REMOTE_WINDOW: i32 = 65535;
const H2_ERROR_REFUSED_STREAM: u32 = 0x07;
const H2_ERROR_HTTP_1_1_REQUIRED: u32 = 0x0D;
const H2_CLIENT_STREAM_ID: u32 = 1;
const H2_HPACK_NAME_SCRATCH_LEN: usize = 8192;
const H2_HPACK_VAL_SCRATCH_LEN: usize = 16384;
const H2_READ_CHUNK_LEN: usize = 16384;
const H2_MAX_FRAME_HEADER_BUF: usize = 128;

pub enum H2FetchOutcome: u8 {
    Ok = 0,
    FallbackHttp11 = 1,
    Error = 2,
}

pub struct H2RawResponse {
    status_code: u32 = 0;
    raw_headers: ManagedVec<u8>;
    body: ManagedVec<u8>;
    wire_headers_len: usize = 0;
    wire_body_len: usize = 0;
    saw_final_headers: bool = false;

    static fn init(allocator: std.mem.Allocator): H2RawResponse {
        return H2RawResponse{
            status_code: 0,
            raw_headers: ManagedVec<u8>.init(allocator),
            body: ManagedVec<u8>.init(allocator),
            wire_headers_len: 0,
            wire_body_len: 0,
            saw_final_headers: false,
        };
    }

    fn deinit(*_) {
        _.~init();
    }

    ~init() {
        _.raw_headers.deinit();
        _.body.deinit();
    }
}

fn h2TrimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
        start += 1;
    }
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        end -= 1;
    }
    return s[start..end];
}

fn h2IsIdempotentMethod(method: []const u8): bool {
    return std.ascii.eqlIgnoreCase(method, "GET") ||
        std.ascii.eqlIgnoreCase(method, "HEAD") ||
        std.ascii.eqlIgnoreCase(method, "OPTIONS") ||
        std.ascii.eqlIgnoreCase(method, "PUT") ||
        std.ascii.eqlIgnoreCase(method, "DELETE");
}

fn h2HasExpectContinue(req_headers_raw: []const u8): bool {
    let pos: usize = 0;
    while (pos < req_headers_raw.len) {
        const nl_opt = std.mem.indexOfScalar(u8, req_headers_raw[pos..], '\n');
        const line_end = if (nl_opt != null) pos + nl_opt.? else req_headers_raw.len;
        const line = h2TrimAscii(req_headers_raw[pos..line_end]);
        pos = if (nl_opt != null) line_end + 1 else req_headers_raw.len;
        if (line.len == 0) continue;
        if (colon := std.mem.indexOfScalar(u8, line, ':')) {
            const name = h2TrimAscii(line[0..colon]);
            const value = h2TrimAscii(line[colon + 1 ..]);
            if (std.ascii.eqlIgnoreCase(name, "expect") && std.ascii.eqlIgnoreCase(value, "100-continue")) {
                return true;
            }
        }
    }
    return false;
}

fn h2AppendEncodedHeader(
    hpack: *HpackSessionCodec,
    out: *ManagedVec<u8>,
    name: []const u8,
    value: []const u8,
    mode: HpackIndexMode,
): bool {
    const needed = name.len + value.len + 32;
    out.reserve(needed) catch return false;
    const avail = out.buf[out.len..out.buf.len];
    const written = hpack.encodeHeader(avail, name, value, mode, true);
    if (written == 0) return false;
    out.len += written;
    out.items = out.buf[0..out.len];
    return true;
}

fn h2ParseStatusCode(s: []const u8): u32? {
    if (s.len == 0 || s.len > 3) return null;
    let code: u32 = 0;
    for (ch of s) {
        if (ch < '0' || ch > '9') return null;
        code = code * 10 + @as(u32, ch - '0');
    }
    if (code < 100 || code > 599) return null;
    return code;
}

fn h2DecodeResponseHeaderBlock(
    allocator: std.mem.Allocator,
    hpack: *HpackSessionCodec,
    block: []const u8,
    resp: *H2RawResponse,
)! {
    let name_scratch = ManagedVec<u8>.init(allocator);
    defer name_scratch.deinit();
    name_scratch.reserve(H2_HPACK_NAME_SCRATCH_LEN)?;

    let val_scratch = ManagedVec<u8>.init(allocator);
    defer val_scratch.deinit();
    val_scratch.reserve(H2_HPACK_VAL_SCRATCH_LEN)?;

    let pos: usize = 0;
    let seen_header = false;
    let saw_status = false;
    let total_list_size: usize = 0;
    let status_code: u32 = 0;
    let tmp_headers = ManagedVec<u8>.init(allocator);
    defer tmp_headers.deinit();

    while (pos < block.len) {
        const first = block[pos];
        const is_table_update = (first & 0xE0) == 0x20;
        if (is_table_update && seen_header) {
            return error.Http2HpackDecodeFailed;
        }

        const dec_opt = hpack.decodeHeader(
            block[pos..],
            name_scratch.buf[0..H2_HPACK_NAME_SCRATCH_LEN],
            val_scratch.buf[0..H2_HPACK_VAL_SCRATCH_LEN],
        );
        const hdr_dec = dec_opt ?? return error.Http2HpackDecodeFailed;
        pos += hdr_dec.bytes_read;

        if (is_table_update && hdr_dec.name.len == 0 && hdr_dec.value.len == 0) {
            continue;
        }
        seen_header = true;

        const entry_cost = hdr_dec.name.len + hdr_dec.value.len + 32;
        if (entry_cost > HPACK_DEFAULT_MAX_HEADER_LIST_SIZE || total_list_size > HPACK_DEFAULT_MAX_HEADER_LIST_SIZE - entry_cost) {
            return error.Http2HeaderListTooLarge;
        }
        total_list_size += entry_cost;

        if (hdr_dec.name.len > 0 && hdr_dec.name[0] == ':') {
            if (std.mem.eql(u8, hdr_dec.name, ":status")) {
                const parsed = h2ParseStatusCode(hdr_dec.value) ?? return error.Http2InvalidStatus;
                status_code = parsed;
                saw_status = true;
            }
            continue;
        }

        // RFC 9113 §8.2.2: ignore transfer-encoding in HTTP/2 responses so downstream
        // HTTP/1.1 consumers (http_loader.cp) do not attempt to de-chunk the body.
        if (std.ascii.eqlIgnoreCase(hdr_dec.name, "transfer-encoding")) {
            continue;
        }

        // Preserve repeated headers such as `set-cookie` as independent CRLF lines.
        tmp_headers.appendSlice(hdr_dec.name)?;
        tmp_headers.appendSlice(": ")?;
        tmp_headers.appendSlice(hdr_dec.value)?;
        tmp_headers.appendSlice("\r\n")?;
    }

    if (!saw_status) {
        return error.Http2InvalidStatus;
    }

    if (status_code >= 100 && status_code <= 199) {
        // Ignore 1xx interim informational response headers; wait for final headers.
        return;
    }

    resp.status_code = status_code;
    resp.raw_headers.clear();
    if (tmp_headers.len > 0) {
        resp.raw_headers.appendSlice(tmp_headers.asSlice())?;
    }
    resp.saw_final_headers = true;
}

fn h2EncodeWindowedDataChunk(
    req_body: []const u8,
    body_offset: usize,
    eff_max_frame: usize,
    send_win: *DataWindowState,
    data_buf: *ManagedVec<u8>,
): DataWriteResult? {
    const rem = req_body.len - body_offset;
    const min_win_i32 = if (send_win.stream_window < send_win.conn_window) send_win.stream_window else send_win.conn_window;
    const max_send: usize = if (rem == 0) 0 else if (min_win_i32 > 0) (if ((min_win_i32 as usize) < rem) (min_win_i32 as usize) else rem) else 0;
    const max_data_frames = (max_send / eff_max_frame) + 2;
    const data_reserve = max_send + max_data_frames * 9;
    data_buf.clear();
    data_buf.reserve(data_reserve) catch return null;
    const data_res = encodeDataWindowed(
        H2_CLIENT_STREAM_ID,
        req_body[body_offset..req_body.len],
        eff_max_frame,
        true,
        rem,
        send_win,
        data_buf.buf[0..data_buf.buf.len],
    ) ?? return null;
    if (data_res.bytes_written > 0) {
        data_buf.len = data_res.bytes_written;
        data_buf.items = data_buf.buf[0..data_buf.len];
    }
    return data_res;
}

fn buildH2RequestPrefixBytes(
    allocator: std.mem.Allocator,
    method: []const u8,
    scheme: []const u8,
    authority: []const u8,
    path: []const u8,
    req_headers_raw: []const u8,
    cookie_value: []const u8,
    end_stream_on_headers: bool,
    max_frame_size: usize,
): ManagedVec<u8>! {
    const eff_max_frame: usize = if (max_frame_size > 0) max_frame_size else (H2_DEFAULT_MAX_FRAME_SIZE as usize);
    const req_path: []const u8 = if (path.len > 0) path else "/";
    const req_scheme: []const u8 = if (scheme.len > 0) scheme else "https";

    let out = ManagedVec<u8>.init(allocator);
    errdefer out.deinit();

    // 1. Client preface + SETTINGS + initial connection WINDOW_UPDATE (4 MiB).
    out.reserve(H2_MAX_FRAME_HEADER_BUF)?;
    const pref_len = encodeClientPreface(
        H2_LOCAL_INITIAL_WINDOW,
        H2_LOCAL_MAX_HEADER_LIST,
        out.buf[out.len..out.buf.len],
    ) ?? return error.Http2PrefaceEncodeFailed;
    out.len += pref_len;
    out.items = out.buf[0..out.len];

    // 2. Encode HPACK header block.
    let hpack = HpackSessionCodec.init(allocator, 4096);
    defer hpack.deinit();

    let hpack_block = ManagedVec<u8>.init(allocator);
    defer hpack_block.deinit();

    if (!h2AppendEncodedHeader(&hpack, &hpack_block, ":method", method, HpackIndexMode.Incremental)) {
        return error.Http2HeaderEncodeFailed;
    }
    if (!h2AppendEncodedHeader(&hpack, &hpack_block, ":scheme", req_scheme, HpackIndexMode.Incremental)) {
        return error.Http2HeaderEncodeFailed;
    }
    if (authority.len > 0) {
        if (!h2AppendEncodedHeader(&hpack, &hpack_block, ":authority", authority, HpackIndexMode.Incremental)) {
            return error.Http2HeaderEncodeFailed;
        }
    }
    if (!h2AppendEncodedHeader(&hpack, &hpack_block, ":path", req_path, HpackIndexMode.Incremental)) {
        return error.Http2HeaderEncodeFailed;
    }

    const has_expect_continue = h2HasExpectContinue(req_headers_raw);
    let lower_buf = ManagedVec<u8>.init(allocator);
    defer lower_buf.deinit();

    let pos: usize = 0;
    while (pos < req_headers_raw.len) {
        const nl_opt = std.mem.indexOfScalar(u8, req_headers_raw[pos..], '\n');
        const line_end = if (nl_opt != null) pos + nl_opt.? else req_headers_raw.len;
        const line = h2TrimAscii(req_headers_raw[pos..line_end]);
        pos = if (nl_opt != null) line_end + 1 else req_headers_raw.len;
        if (line.len == 0) continue;

        const colon = std.mem.indexOfScalar(u8, line, ':') ?? continue;
        const raw_name = h2TrimAscii(line[0..colon]);
        const value = h2TrimAscii(line[colon + 1 ..]);
        if (raw_name.len == 0 || raw_name[0] == ':') continue;
        if (shouldSkipRequestHeader(raw_name, value, has_expect_continue)) continue;
        if (cookie_value.len > 0 && std.ascii.eqlIgnoreCase(raw_name, "cookie")) continue;

        lower_buf.clear();
        lower_buf.reserve(raw_name.len)?;
        const low_len = lowercaseHeaderName(raw_name, lower_buf.buf[0..raw_name.len]) ?? return error.Http2HeaderEncodeFailed;
        const low_name = lower_buf.buf[0..low_len];
        const mode: HpackIndexMode = if (isSensitiveHeader(low_name)) HpackIndexMode.NeverIndexed else HpackIndexMode.Incremental;
        if (!h2AppendEncodedHeader(&hpack, &hpack_block, low_name, value, mode)) {
            return error.Http2HeaderEncodeFailed;
        }
    }

    if (cookie_value.len > 0) {
        if (!h2AppendEncodedHeader(&hpack, &hpack_block, "cookie", cookie_value, HpackIndexMode.NeverIndexed)) {
            return error.Http2HeaderEncodeFailed;
        }
    }

    // 3. Emit HEADERS (+ CONTINUATION if block exceeds max_frame_size).
    const max_header_frames = (hpack_block.len / eff_max_frame) + 2;
    const hdr_reserve = hpack_block.len + max_header_frames * 9;
    out.reserve(hdr_reserve)?;
    const hdr_res = encodeHeaderBlockFrames(
        H2_CLIENT_STREAM_ID,
        hpack_block.asSlice(),
        eff_max_frame,
        end_stream_on_headers,
        out.buf[out.len..out.buf.len],
    ) ?? return error.Http2HeaderEncodeFailed;
    out.len += hdr_res.bytes_written;
    out.items = out.buf[0..out.len];

    return out;
}

/// Pure Sans-I/O builder: encodes HTTP/2 client connection preface, SETTINGS, WINDOW_UPDATE,
/// HPACK-encoded HEADERS(+CONTINUATION), and optional windowed DATA frames for stream 1.
pub fn buildH2RequestBytes(
    allocator: std.mem.Allocator,
    method: []const u8,
    scheme: []const u8,
    authority: []const u8,
    path: []const u8,
    req_headers_raw: []const u8,
    req_body: []const u8,
    cookie_value: []const u8,
    max_frame_size: usize,
): ManagedVec<u8>! {
    const eff_max_frame: usize = if (max_frame_size > 0) max_frame_size else (H2_DEFAULT_MAX_FRAME_SIZE as usize);
    let out = buildH2RequestPrefixBytes(
        allocator,
        method,
        scheme,
        authority,
        path,
        req_headers_raw,
        cookie_value,
        req_body.len == 0,
        eff_max_frame,
    )?;
    errdefer out.deinit();

    // 4. Emit DATA frames if a request body is present.
    if (req_body.len > 0) {
        let win = DataWindowState{
            stream_window: H2_INITIAL_REMOTE_WINDOW,
            conn_window: H2_INITIAL_REMOTE_WINDOW,
        };
        const max_data_frames = (req_body.len / eff_max_frame) + 2;
        const data_reserve = req_body.len + max_data_frames * 9;
        out.reserve(data_reserve)?;
        const data_res = encodeDataWindowed(
            H2_CLIENT_STREAM_ID,
            req_body,
            eff_max_frame,
            true,
            req_body.len,
            &win,
            out.buf[out.len..out.buf.len],
        ) ?? return error.Http2DataEncodeFailed;
        out.len += data_res.bytes_written;
        out.items = out.buf[0..out.len];
    }

    return out;
}

/// Executes a single HTTP/2 request/response exchange over a duck-typed TLS connection
/// providing `conn.writeAll(bytes: []const u8)!` and `conn.readSome(buf: []u8): usize?!` (`null` = EOF).
pub fn fetchHttp2OverTls(
    allocator: std.mem.Allocator,
    conn: auto,
    method: []const u8,
    scheme: []const u8,
    authority: []const u8,
    path: []const u8,
    req_headers_raw: []const u8,
    req_body: []const u8,
    cookie_value: []const u8,
    out_body_cap: usize,
): H2RawResponse! {
    let resp = H2RawResponse.init(allocator);
    errdefer resp.deinit();

    let req_bytes = buildH2RequestPrefixBytes(
        allocator,
        method,
        scheme,
        authority,
        path,
        req_headers_raw,
        cookie_value,
        req_body.len == 0,
        H2_DEFAULT_MAX_FRAME_SIZE as usize,
    )?;
    defer req_bytes.deinit();

    conn.writeAll(req_bytes.asSlice())?;
    const headers_sent = true;

    let body_offset: usize = 0;
    let sent_end_stream: bool = req_body.len == 0;
    let send_win = DataWindowState{
        stream_window: H2_INITIAL_REMOTE_WINDOW,
        conn_window: H2_INITIAL_REMOTE_WINDOW,
    };

    let data_buf = ManagedVec<u8>.init(allocator);
    defer data_buf.deinit();

    let dispatcher = H2FrameDispatcher.init();
    dispatcher.local_max_header_list_size = H2_LOCAL_MAX_HEADER_LIST;

    let flow = H2FlowControl{
        conn_send_window: H2_INITIAL_REMOTE_WINDOW,
        conn_recv_window: H2_LOCAL_INITIAL_WINDOW as i32,
        conn_unacked_bytes: 0,
        remote_initial_window_size: H2_INITIAL_REMOTE_WINDOW as u32,
        local_initial_window_size: H2_LOCAL_INITIAL_WINDOW,
    };
    let stream = H2Stream{
        id: H2_CLIENT_STREAM_ID,
        state: H2StreamState.Open,
        window_size: H2_INITIAL_REMOTE_WINDOW,
        recv_window: H2_LOCAL_INITIAL_WINDOW as i32,
        unacked_bytes: 0,
        rst_done: false,
    };

    // Emit initial window-allowed DATA frames right after HEADERS.
    if (!sent_end_stream) {
        const init_res = h2EncodeWindowedDataChunk(
            req_body,
            body_offset,
            H2_DEFAULT_MAX_FRAME_SIZE as usize,
            &send_win,
            &data_buf,
        ) ?? return error.Http2DataEncodeFailed;
        body_offset += init_res.payload_consumed;
        if (init_res.sent_end_stream) {
            sent_end_stream = true;
        }
        flow.conn_send_window = send_win.conn_window;
        stream.window_size = send_win.stream_window;
        if (init_res.bytes_written > 0) {
            conn.writeAll(data_buf.asSlice())?;
        }
    }

    let hpack = HpackSessionCodec.init(allocator, 4096);
    defer hpack.deinit();

    let in_buf = ManagedVec<u8>.init(allocator);
    defer in_buf.deinit();
    let header_block = ManagedVec<u8>.init(allocator);
    defer header_block.deinit();

    let read_buf = ManagedVec<u8>.init(allocator);
    defer read_buf.deinit();
    read_buf.reserve(H2_READ_CHUNK_LEN)?;

    let ctrl_buf: [32]u8 = [0; 32];
    let in_pos: usize = 0;
    let stream_end_received = false;

    while (true) {
        let consumed_any = false;
        let need_body_flush = false;
        while (in_pos < in_buf.len) {
            let consumed: usize = 0;
            const ev_opt = dispatcher.parseNext(in_buf.asSlice()[in_pos..], &consumed) catch {
                return error.Http2ProtocolError;
            };
            const ev = ev_opt ?? break;
            in_pos += consumed;
            consumed_any = true;

            switch (ev.kind) {
                .settings_applied => {
                    if (dispatcher.remote_initial_window_size != flow.remote_initial_window_size) {
                        const delta: i64 = @as(i64, dispatcher.remote_initial_window_size) - @as(i64, flow.remote_initial_window_size);
                        flow.remote_initial_window_size = dispatcher.remote_initial_window_size;
                        const next_win: i64 = @as(i64, stream.window_size) + delta;
                        if (next_win > 0x7FFFFFFF || next_win < -2147483648) {
                            return error.Http2FlowControlError;
                        }
                        stream.window_size = @as(i32, next_win);
                        send_win.stream_window = stream.window_size;
                        need_body_flush = true;
                    }
                    const n = H2ClientSession.buildSettingsAck(&ctrl_buf);
                    if (n > 0) conn.writeAll(ctrl_buf[0..n])?;
                },
                .settings_ack => {},
                .ping_received => {
                    const n = H2ClientSession.buildPing(&ctrl_buf, ev.ping_data, true);
                    if (n > 0) conn.writeAll(ctrl_buf[0..n])?;
                },
                .ping_ack => {},
                .window_update_conn => {
                    if (!flow.creditConnSend(ev.window_increment)) {
                        return error.Http2FlowControlError;
                    }
                    send_win.conn_window = flow.conn_send_window;
                    need_body_flush = true;
                },
                .window_update_stream => {
                    if (ev.stream_id == H2_CLIENT_STREAM_ID) {
                        if (!stream.creditSend(ev.window_increment)) {
                            return error.Http2FlowControlError;
                        }
                        send_win.stream_window = stream.window_size;
                        need_body_flush = true;
                    }
                },
                .goaway_received => {
                    if (!resp.saw_final_headers && (ev.last_stream_id < H2_CLIENT_STREAM_ID || ev.error_code == H2_ERROR_HTTP_1_1_REQUIRED || ev.error_code == H2_ERROR_REFUSED_STREAM)) {
                        if (!headers_sent || h2IsIdempotentMethod(method)) {
                            return error.FallbackHttp11;
                        }
                        return error.Http2Goaway;
                    }
                    if (!resp.saw_final_headers && ev.error_code != 0) {
                        return error.Http2Goaway;
                    }
                },
                .rst_stream_received => {
                    if (ev.stream_id == H2_CLIENT_STREAM_ID) {
                        if ((ev.error_code == H2_ERROR_HTTP_1_1_REQUIRED || ev.error_code == H2_ERROR_REFUSED_STREAM) && !resp.saw_final_headers) {
                            return error.FallbackHttp11;
                        }
                        return error.Http2StreamReset;
                    }
                },
                .headers_fragment, .continuation_fragment => {
                    if (ev.stream_id != H2_CLIENT_STREAM_ID) continue;
                    resp.wire_headers_len += ev.payload_slice.len;
                    if (!resp.saw_final_headers && ev.payload_slice.len > 0) {
                        header_block.appendSlice(ev.payload_slice)?;
                    }
                    if (ev.kind == H2DispatchEventKind.headers_fragment && (ev.flags & H2_FLAG_END_STREAM) != 0) {
                        stream_end_received = true;
                    }
                    if ((ev.flags & H2_FLAG_END_HEADERS) != 0) {
                        if (!resp.saw_final_headers) {
                            h2DecodeResponseHeaderBlock(allocator, &hpack, header_block.asSlice(), &resp)?;
                        }
                        header_block.clear();
                        if (stream_end_received && resp.saw_final_headers) {
                            return resp;
                        }
                    }
                },
                .data_received => {
                    if (ev.stream_id != H2_CLIENT_STREAM_ID) continue;
                    const data = ev.payload_slice;
                    resp.wire_body_len += data.len;
                    if (data.len > 0) {
                        const dlen = data.len as u32;
                        flow.conn_unacked_bytes += dlen;
                        stream.unacked_bytes += dlen;
                        if (resp.body.len < out_body_cap) {
                            const room = out_body_cap - resp.body.len;
                            const copy_len = if (data.len < room) data.len else room;
                            resp.body.appendSlice(data[0..copy_len])?;
                        }
                    }
                    if ((ev.flags & H2_FLAG_END_STREAM) != 0) {
                        stream_end_received = true;
                        stream.recvEndStream();
                        return resp;
                    }
                    if (flow.conn_unacked_bytes >= H2_WINDOW_REPLENISH_THRESHOLD) {
                        const inc = flow.takeConnReplenish();
                        const n = H2ClientSession.buildWindowUpdate(&ctrl_buf, 0, inc);
                        if (n > 0) conn.writeAll(ctrl_buf[0..n])?;
                    }
                    if (stream.unacked_bytes >= H2_WINDOW_REPLENISH_THRESHOLD) {
                        const inc = flow.takeStreamReplenish(&stream);
                        const n = H2ClientSession.buildWindowUpdate(&ctrl_buf, H2_CLIENT_STREAM_ID, inc);
                        if (n > 0) conn.writeAll(ctrl_buf[0..n])?;
                    }
                },
                else => {},
            }
        }

        if (need_body_flush && !sent_end_stream && body_offset <= req_body.len) {
            const rem = req_body.len - body_offset;
            const min_win_i32 = if (send_win.stream_window < send_win.conn_window) send_win.stream_window else send_win.conn_window;
            if (rem == 0 || min_win_i32 > 0) {
                const eff_max_frame: usize = if (dispatcher.remote_max_frame_size > 0) (dispatcher.remote_max_frame_size as usize) else (H2_DEFAULT_MAX_FRAME_SIZE as usize);
                const next_res = h2EncodeWindowedDataChunk(
                    req_body,
                    body_offset,
                    eff_max_frame,
                    &send_win,
                    &data_buf,
                ) ?? return error.Http2DataEncodeFailed;
                body_offset += next_res.payload_consumed;
                if (next_res.sent_end_stream) {
                    sent_end_stream = true;
                }
                flow.conn_send_window = send_win.conn_window;
                stream.window_size = send_win.stream_window;
                if (next_res.bytes_written > 0) {
                    conn.writeAll(data_buf.asSlice())?;
                }
            }
        }

        if (in_pos > 0) {
            if (in_pos >= in_buf.len) {
                in_buf.clear();
                in_pos = 0;
            } else if (in_pos >= 65536 || in_pos * 2 >= in_buf.len) {
                const rem = in_buf.len - in_pos;
                std.mem.copyForwards(u8, in_buf.buf[0..rem], in_buf.buf[in_pos..in_buf.len]);
                in_buf.truncate(rem);
                in_pos = 0;
            }
        }

        const read_opt = conn.readSome(read_buf.buf[0..H2_READ_CHUNK_LEN])?;
        if (n := read_opt) {
            if (n == 0) {
                if (resp.saw_final_headers) return resp;
                return error.Http2UnexpectedEof;
            }
            in_buf.appendSlice(read_buf.buf[0..n])?;
        } else {
            if (resp.saw_final_headers) return resp;
            return error.Http2UnexpectedEof;
        }
        * = consumed_any;
    }
}
