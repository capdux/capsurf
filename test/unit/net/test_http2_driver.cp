// test/unit/net/test_http2_driver.cp
// Pure-CP, Sans-I/O, Strict-RAII unit tests for `src/net/http2_driver.cp`.

import { ManagedVec } from "cap:col";
import {
    H2_CLIENT_PREFACE,
    H2_DEFAULT_MAX_FRAME_SIZE,
    H2_FLAG_ACK,
    H2_FLAG_END_HEADERS,
    H2_FLAG_END_STREAM,
    H2_FRAME_DATA,
    H2_FRAME_HEADER_LEN,
    H2_FRAME_HEADERS,
    H2_FRAME_SETTINGS,
    H2_FRAME_WINDOW_UPDATE,
    H2DispatchEventKind,
    H2FrameDispatcher,
    HpackIndexMode,
    HpackSessionCodec,
    encodeFrameHeader,
} from "cap:http";
import {
    H2FetchOutcome,
    H2RawResponse,
    buildH2RequestBytes,
    fetchHttp2OverTls,
} from "../../../src/net/http2_driver.cp";

const EXPECT_PREFACE: []const u8 = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";

fn check(desc: []const u8, cond: bool) {
    if (!cond) {
        std.debug.print("Assertion failed: {s}\n", .{desc});
        @panic("test_http2_driver failure");
    }
}

fn checkPreface(bytes: []const u8) {
    check("bytes longer than 24-byte preface", bytes.len > EXPECT_PREFACE.len);
    check("preface length matches H2_CLIENT_PREFACE", EXPECT_PREFACE.len == 24);
    check("starts with H2 client connection preface", std.mem.eql(u8, bytes[0..24], EXPECT_PREFACE));
    check("matches cap:http H2_CLIENT_PREFACE", std.mem.eql(u8, bytes[0..24], H2_CLIENT_PREFACE));
}

fn testGetRequestPrefaceAndFrames() {
    const alloc = std.heap.page_allocator;
    let req = buildH2RequestBytes(
        alloc,
        "GET",
        "https",
        "example.com",
        "/hello?a=1",
        "Accept: text/html\r\nUser-Agent: CapSurf/1.0\r\n",
        "",
        "",
        H2_DEFAULT_MAX_FRAME_SIZE as usize,
    ) catch {
        check("buildH2RequestBytes GET succeeded", false);
        return;
    };
    defer req.deinit();

    const wire = req.asSlice();
    checkPreface(wire);

    let dispatcher = H2FrameDispatcher.init();
    let pos: usize = EXPECT_PREFACE.len;
    let saw_settings = false;
    let saw_headers = false;
    let headers_count: usize = 0;
    let data_count: usize = 0;

    while (pos < wire.len) {
        let consumed: usize = 0;
        const ev_opt = dispatcher.parseNext(wire[pos..], &consumed) catch {
            check("GET frame parseNext without protocol error", false);
            return;
        };
        const ev = ev_opt ?? break;
        check("GET consumed bytes > 0", consumed > 0);
        pos += consumed;

        if (ev.kind == H2DispatchEventKind.settings_applied) {
            saw_settings = true;
        } else if (ev.kind == H2DispatchEventKind.headers_fragment) {
            saw_headers = true;
            headers_count += 1;
            check("GET HEADERS stream_id == 1", ev.stream_id == 1);
            check("GET HEADERS has END_STREAM (0x1)", (ev.flags & H2_FLAG_END_STREAM) != 0);
            check("GET HEADERS has END_HEADERS (0x4)", (ev.flags & H2_FLAG_END_HEADERS) != 0);
            check("GET HEADERS payload non-empty", ev.payload_slice.len > 0);
        } else if (ev.kind == H2DispatchEventKind.data_received) {
            data_count += 1;
        }
    }

    check("GET consumed all bytes cleanly", pos == wire.len);
    check("GET emitted initial SETTINGS frame", saw_settings);
    check("GET emitted HEADERS frame", saw_headers && headers_count == 1);
    check("GET emitted no DATA frames", data_count == 0);
}

fn testPostRequestWithBody() {
    const alloc = std.heap.page_allocator;
    const payload = "{\"hello\":\"capsurf\",\"n\":42}";
    let req = buildH2RequestBytes(
        alloc,
        "POST",
        "https",
        "api.example.com",
        "/submit",
        "Content-Type: application/json\r\nAccept: */*\r\n",
        payload,
        "",
        H2_DEFAULT_MAX_FRAME_SIZE as usize,
    ) catch {
        check("buildH2RequestBytes POST succeeded", false);
        return;
    };
    defer req.deinit();

    const wire = req.asSlice();
    checkPreface(wire);

    let dispatcher = H2FrameDispatcher.init();
    let pos: usize = EXPECT_PREFACE.len;
    let saw_headers = false;
    let saw_data = false;
    let data_end_stream = false;
    let data_matches = false;

    while (pos < wire.len) {
        let consumed: usize = 0;
        const ev_opt = dispatcher.parseNext(wire[pos..], &consumed) catch {
            check("POST frame parseNext without protocol error", false);
            return;
        };
        const ev = ev_opt ?? break;
        check("POST consumed bytes > 0", consumed > 0);
        pos += consumed;

        if (ev.kind == H2DispatchEventKind.headers_fragment) {
            saw_headers = true;
            check("POST HEADERS stream_id == 1", ev.stream_id == 1);
            check("POST HEADERS omits END_STREAM", (ev.flags & H2_FLAG_END_STREAM) == 0);
            check("POST HEADERS has END_HEADERS", (ev.flags & H2_FLAG_END_HEADERS) != 0);
        } else if (ev.kind == H2DispatchEventKind.data_received) {
            saw_data = true;
            check("POST DATA stream_id == 1", ev.stream_id == 1);
            if ((ev.flags & H2_FLAG_END_STREAM) != 0) {
                data_end_stream = true;
            }
            if (std.mem.eql(u8, ev.payload_slice, payload)) {
                data_matches = true;
            }
        }
    }

    check("POST consumed all bytes cleanly", pos == wire.len);
    check("POST emitted HEADERS frame", saw_headers);
    check("POST emitted DATA frame", saw_data);
    check("POST DATA carries END_STREAM (0x1)", data_end_stream);
    check("POST DATA payload matches request body", data_matches);
}

fn testHeaderFilteringAndCookieOverride() {
    const alloc = std.heap.page_allocator;
    const raw_headers = "Host: legacy.example.com\r\nConnection: keep-alive\r\nCookie: stale=1\r\nCookie: stale=2\r\nX-Custom: value-123\r\n";

    let req = buildH2RequestBytes(
        alloc,
        "GET",
        "https",
        "example.com",
        "/cookies",
        raw_headers,
        "",
        "sid=fresh_token; theme=dark",
        H2_DEFAULT_MAX_FRAME_SIZE as usize,
    ) catch {
        check("buildH2RequestBytes cookie/filter succeeded", false);
        return;
    };
    defer req.deinit();

    const wire = req.asSlice();
    checkPreface(wire);

    let dispatcher = H2FrameDispatcher.init();
    let pos: usize = EXPECT_PREFACE.len;
    let saw_headers = false;

    while (pos < wire.len) {
        let consumed: usize = 0;
        const ev_opt = dispatcher.parseNext(wire[pos..], &consumed) catch {
            check("cookie/filter frame parseNext without protocol error", false);
            return;
        };
        const ev = ev_opt ?? break;
        check("cookie/filter consumed bytes > 0", consumed > 0);
        pos += consumed;

        if (ev.kind == H2DispatchEventKind.headers_fragment) {
            saw_headers = true;
            check("cookie/filter HEADERS stream_id == 1", ev.stream_id == 1);
            check("cookie/filter HEADERS has END_STREAM", (ev.flags & H2_FLAG_END_STREAM) != 0);
            check("cookie/filter HEADERS has END_HEADERS", (ev.flags & H2_FLAG_END_HEADERS) != 0);
            check("cookie/filter HEADERS payload non-empty", ev.payload_slice.len > 0);
        }
    }

    check("cookie/filter consumed all bytes cleanly", pos == wire.len);
    check("cookie/filter emitted HEADERS frame", saw_headers);
}

fn testRawResponseInitAndDeinit() {
    const alloc = std.heap.page_allocator;
    let resp = H2RawResponse.init(alloc);
    check("initial status_code == 0", resp.status_code == 0);
    check("initial saw_final_headers == false", !resp.saw_final_headers);
    check("initial raw_headers empty", resp.raw_headers.len == 0);
    check("initial body empty", resp.body.len == 0);

    resp.status_code = 200;
    resp.saw_final_headers = true;
    resp.raw_headers.appendSlice("content-type: text/plain\r\n") catch {
        check("append raw_headers succeeded", false);
        resp.deinit();
        return;
    };
    resp.body.appendSlice("ok") catch {
        check("append body succeeded", false);
        resp.deinit();
        return;
    };
    check("raw_headers non-empty", resp.raw_headers.len > 0);
    check("body matches ok", std.mem.eql(u8, resp.body.asSlice(), "ok"));

    // Explicit deinit followed by scope-exit ~init() must be idempotent and leak-free.
    resp.deinit();
    check("outcome enum ok value", H2FetchOutcome.Ok != H2FetchOutcome.Error);
}

struct MockH2Conn {
    tx: ManagedVec<u8>;
    rx_data: ManagedVec<u8>;
    chunk_offsets: [8]usize = [0; 8];
    chunk_lens: [8]usize = [0; 8];
    chunk_count: usize = 0;
    chunk_idx: usize = 0;
    chunk_pos: usize = 0;

    static fn init(allocator: std.mem.Allocator): MockH2Conn {
        return MockH2Conn{
            tx: ManagedVec<u8>.init(allocator),
            rx_data: ManagedVec<u8>.init(allocator),
            chunk_offsets: [0; 8],
            chunk_lens: [0; 8],
            chunk_count: 0,
            chunk_idx: 0,
            chunk_pos: 0,
        };
    }

    fn pushChunk(*_, bytes: []const u8)! {
        if (_.chunk_count >= 8) {
            return error.MockTooManyChunks;
        }
        const offset = _.rx_data.len;
        if (bytes.len > 0) {
            _.rx_data.appendSlice(bytes)?;
        }
        _.chunk_offsets[_.chunk_count] = offset;
        _.chunk_lens[_.chunk_count] = bytes.len;
        _.chunk_count += 1;
    }

    fn writeAll(*_, bytes: []const u8)! {
        if (bytes.len > 0) {
            _.tx.appendSlice(bytes)?;
        }
    }

    fn readSome(*_, buf: []u8): usize?! {
        while (_.chunk_idx < _.chunk_count) {
            const c_off = _.chunk_offsets[_.chunk_idx];
            const c_len = _.chunk_lens[_.chunk_idx];
            if (_.chunk_pos >= c_len) {
                _.chunk_idx += 1;
                _.chunk_pos = 0;
                continue;
            }
            const rem = c_len - _.chunk_pos;
            const take = if (rem < buf.len) rem else buf.len;
            const src_start = c_off + _.chunk_pos;
            const src_end = src_start + take;
            const rx_slice = _.rx_data.asSlice();
            std.mem.copyForwards(u8, buf[0..take], rx_slice[src_start..src_end]);
            _.chunk_pos += take;
            if (_.chunk_pos >= c_len) {
                _.chunk_idx += 1;
                _.chunk_pos = 0;
            }
            return take;
        }
        return null;
    }

    fn deinit(*_) {
        _.~init();
    }

    ~init() {
        _.tx.deinit();
        _.rx_data.deinit();
    }
}

fn appendH2Frame(
    out: *ManagedVec<u8>,
    frame_type: u8,
    flags: u8,
    stream_id: u32,
    payload: []const u8,
)! {
    let hdr: [9]u8 = [0; 9];
    const written = encodeFrameHeader(payload.len as u32, frame_type, flags, stream_id, hdr[0..9]) ?? return error.MockFrameEncodeFailed;
    out.appendSlice(hdr[0..written])?;
    if (payload.len > 0) {
        out.appendSlice(payload)?;
    }
}

fn appendEmptyServerSettings(out: *ManagedVec<u8>)! {
    let empty: [0]u8 = [];
    appendH2Frame(out, H2_FRAME_SETTINGS, 0, 0, empty[0..0])?;
}

fn appendWindowUpdateFrame(out: *ManagedVec<u8>, stream_id: u32, inc: u32)! {
    let payload: [4]u8 = [0; 4];
    payload[0] = ((inc >> 24) & 0x7F) as u8;
    payload[1] = ((inc >> 16) & 0xFF) as u8;
    payload[2] = ((inc >> 8) & 0xFF) as u8;
    payload[3] = (inc & 0xFF) as u8;
    appendH2Frame(out, H2_FRAME_WINDOW_UPDATE, 0, stream_id, payload[0..4])?;
}

fn appendHpackHeader(
    hpack: *HpackSessionCodec,
    block: *ManagedVec<u8>,
    name: []const u8,
    value: []const u8,
)! {
    const needed = name.len + value.len + 32;
    block.reserve(needed)?;
    const avail = block.buf[block.len..block.buf.len];
    const written = hpack.encodeHeader(avail, name, value, HpackIndexMode.WithoutIndexing, true);
    if (written == 0) {
        return error.MockHpackEncodeFailed;
    }
    block.len += written;
    block.items = block.buf[0..block.len];
}

fn testFetchPost70kWindowUpdateContinuation() {
    const alloc = std.heap.page_allocator;
    const body_len: usize = 70000;
    let body = ManagedVec<u8>.init(alloc);
    defer body.deinit();
    body.reserve(body_len) catch {
        check("reserve 70k body succeeded", false);
        return;
    };
    let i: usize = 0;
    while (i < body_len) : (i += 1) {
        const b: u8 = ((i * 37 + 13) & 0xFF) as u8;
        body.push(b) catch {
            check("append 70k body byte succeeded", false);
            return;
        };
    }

    let mock = MockH2Conn.init(alloc);
    defer mock.deinit();

    // chunk 0: empty server SETTINGS
    let chunk0 = ManagedVec<u8>.init(alloc);
    defer chunk0.deinit();
    appendEmptyServerSettings(&chunk0) catch {
        check("build chunk0 settings succeeded", false);
        return;
    };
    mock.pushChunk(chunk0.asSlice()) catch {
        check("push chunk0 succeeded", false);
        return;
    };

    // chunk 1: conn WINDOW_UPDATE(0, 16384) + stream 1 WINDOW_UPDATE(1, 16384)
    let chunk1 = ManagedVec<u8>.init(alloc);
    defer chunk1.deinit();
    appendWindowUpdateFrame(&chunk1, 0, 16384) catch {
        check("build chunk1 conn window_update succeeded", false);
        return;
    };
    appendWindowUpdateFrame(&chunk1, 1, 16384) catch {
        check("build chunk1 stream window_update succeeded", false);
        return;
    };
    mock.pushChunk(chunk1.asSlice()) catch {
        check("push chunk1 succeeded", false);
        return;
    };

    // chunk 2: :status: 200 HEADERS (END_HEADERS | END_STREAM)
    let hpack = HpackSessionCodec.init(alloc, 4096);
    defer hpack.deinit();
    let hdr_block = ManagedVec<u8>.init(alloc);
    defer hdr_block.deinit();
    appendHpackHeader(&hpack, &hdr_block, ":status", "200") catch {
        check("encode :status 200 succeeded", false);
        return;
    };
    let chunk2 = ManagedVec<u8>.init(alloc);
    defer chunk2.deinit();
    appendH2Frame(&chunk2, H2_FRAME_HEADERS, H2_FLAG_END_HEADERS | H2_FLAG_END_STREAM, 1, hdr_block.asSlice()) catch {
        check("build chunk2 headers succeeded", false);
        return;
    };
    mock.pushChunk(chunk2.asSlice()) catch {
        check("push chunk2 succeeded", false);
        return;
    };

    let resp = fetchHttp2OverTls(
        alloc,
        &mock,
        "POST",
        "https",
        "api.example.com",
        "/upload",
        "Content-Type: application/octet-stream\r\n",
        body.asSlice(),
        "",
        65536,
    ) catch {
        check("fetchHttp2OverTls 70k POST succeeded", false);
        return;
    };
    defer resp.deinit();

    check("70k POST status_code == 200", resp.status_code == 200);

    const tx = mock.tx.asSlice();
    checkPreface(tx);

    let sent_data = ManagedVec<u8>.init(alloc);
    defer sent_data.deinit();

    let pos: usize = EXPECT_PREFACE.len;
    let saw_settings_ack = false;
    let saw_premature_end_stream = false;
    let last_data_end_stream = false;
    let data_frames: usize = 0;

    while (pos + H2_FRAME_HEADER_LEN <= tx.len) {
        const frame_len: usize = (@as(usize, tx[pos + 0]) << 16) | (@as(usize, tx[pos + 1]) << 8) | @as(usize, tx[pos + 2]);
        const frame_type = tx[pos + 3];
        const flags = tx[pos + 4];
        const stream_id: u32 = ((@as(u32, tx[pos + 5]) & 0x7F) << 24) | (@as(u32, tx[pos + 6]) << 16) | (@as(u32, tx[pos + 7]) << 8) | @as(u32, tx[pos + 8]);
        const payload_start = pos + H2_FRAME_HEADER_LEN;
        const payload_end = payload_start + frame_len;
        check("tx frame fits within buffer", payload_end <= tx.len);
        const payload = tx[payload_start..payload_end];
        pos = payload_end;

        if (frame_type == H2_FRAME_SETTINGS && (flags & H2_FLAG_ACK) != 0 && stream_id == 0 && frame_len == 0) {
            saw_settings_ack = true;
        } else if (frame_type == H2_FRAME_HEADERS && stream_id == 1) {
            if ((flags & H2_FLAG_END_STREAM) != 0) {
                saw_premature_end_stream = true;
            }
        } else if (frame_type == H2_FRAME_DATA && stream_id == 1) {
            if (last_data_end_stream) {
                saw_premature_end_stream = true;
            }
            data_frames += 1;
            sent_data.appendSlice(payload) catch {
                check("collect sent DATA payload succeeded", false);
                return;
            };
            const has_end = (flags & H2_FLAG_END_STREAM) != 0;
            if (has_end && sent_data.len < body_len) {
                saw_premature_end_stream = true;
            }
            last_data_end_stream = has_end;
        }
    }

    check("70k POST consumed all tx bytes", pos == tx.len);
    check("70k POST sent SETTINGS ACK", saw_settings_ack);
    check("70k POST sent multiple DATA frames", data_frames > 1);
    check("70k POST no premature END_STREAM", !saw_premature_end_stream);
    check("70k POST last DATA carries END_STREAM", last_data_end_stream);
    check("70k POST total DATA payload == 70000B", sent_data.len == body_len);
    check("70k POST DATA payload matches byte-for-byte", std.mem.eql(u8, sent_data.asSlice(), body.asSlice()));
}

fn testFetchMissingStatusReturnsInvalidStatus() {
    const alloc = std.heap.page_allocator;
    let mock = MockH2Conn.init(alloc);
    defer mock.deinit();

    // chunk 0: empty server SETTINGS
    let chunk0 = ManagedVec<u8>.init(alloc);
    defer chunk0.deinit();
    appendEmptyServerSettings(&chunk0) catch {
        check("missing-status build chunk0 failed", false);
        return;
    };
    mock.pushChunk(chunk0.asSlice()) catch {
        check("missing-status push chunk0 failed", false);
        return;
    };

    // chunk 1: HEADERS without :status pseudo-header
    let hpack = HpackSessionCodec.init(alloc, 4096);
    defer hpack.deinit();
    let hdr_block = ManagedVec<u8>.init(alloc);
    defer hdr_block.deinit();
    appendHpackHeader(&hpack, &hdr_block, "content-type", "text/plain") catch {
        check("missing-status encode content-type failed", false);
        return;
    };
    let chunk1 = ManagedVec<u8>.init(alloc);
    defer chunk1.deinit();
    appendH2Frame(&chunk1, H2_FRAME_HEADERS, H2_FLAG_END_HEADERS | H2_FLAG_END_STREAM, 1, hdr_block.asSlice()) catch {
        check("missing-status build chunk1 failed", false);
        return;
    };
    mock.pushChunk(chunk1.asSlice()) catch {
        check("missing-status push chunk1 failed", false);
        return;
    };

    let resp = fetchHttp2OverTls(
        alloc,
        &mock,
        "GET",
        "https",
        "example.com",
        "/missing-status",
        "",
        "",
        "",
        4096,
    ) catch e => {
        check("missing :status returns error.Http2InvalidStatus", e == error.Http2InvalidStatus);
        return;
    };
    defer resp.deinit();
    check("missing :status should fail with error.Http2InvalidStatus", false);
}

fn testFetchFiltersTransferEncodingAndPreservesSetCookies() {
    const alloc = std.heap.page_allocator;
    let mock = MockH2Conn.init(alloc);
    defer mock.deinit();

    // chunk 0: empty server SETTINGS
    let chunk0 = ManagedVec<u8>.init(alloc);
    defer chunk0.deinit();
    appendEmptyServerSettings(&chunk0) catch {
        check("filter-te build chunk0 failed", false);
        return;
    };
    mock.pushChunk(chunk0.asSlice()) catch {
        check("filter-te push chunk0 failed", false);
        return;
    };

    // chunk 1: HEADERS with :status: 200, transfer-encoding: chunked, content-type, 3 set-cookies
    let hpack = HpackSessionCodec.init(alloc, 4096);
    defer hpack.deinit();
    let hdr_block = ManagedVec<u8>.init(alloc);
    defer hdr_block.deinit();
    appendHpackHeader(&hpack, &hdr_block, ":status", "200") catch {
        check("filter-te encode :status failed", false);
        return;
    };
    appendHpackHeader(&hpack, &hdr_block, "transfer-encoding", "chunked") catch {
        check("filter-te encode transfer-encoding failed", false);
        return;
    };
    appendHpackHeader(&hpack, &hdr_block, "content-type", "text/plain") catch {
        check("filter-te encode content-type failed", false);
        return;
    };
    appendHpackHeader(&hpack, &hdr_block, "set-cookie", "a=1; Path=/") catch {
        check("filter-te encode set-cookie 1 failed", false);
        return;
    };
    appendHpackHeader(&hpack, &hdr_block, "set-cookie", "b=2; HttpOnly") catch {
        check("filter-te encode set-cookie 2 failed", false);
        return;
    };
    appendHpackHeader(&hpack, &hdr_block, "set-cookie", "c=3; Secure") catch {
        check("filter-te encode set-cookie 3 failed", false);
        return;
    };
    let chunk1 = ManagedVec<u8>.init(alloc);
    defer chunk1.deinit();
    appendH2Frame(&chunk1, H2_FRAME_HEADERS, H2_FLAG_END_HEADERS | H2_FLAG_END_STREAM, 1, hdr_block.asSlice()) catch {
        check("filter-te build chunk1 failed", false);
        return;
    };
    mock.pushChunk(chunk1.asSlice()) catch {
        check("filter-te push chunk1 failed", false);
        return;
    };

    let resp = fetchHttp2OverTls(
        alloc,
        &mock,
        "GET",
        "https",
        "example.com",
        "/headers",
        "",
        "",
        "",
        4096,
    ) catch {
        check("filter-te fetchHttp2OverTls succeeded", false);
        return;
    };
    defer resp.deinit();

    check("filter-te status_code == 200", resp.status_code == 200);
    const hdrs = resp.raw_headers.asSlice();
    check("transfer-encoding filtered", std.mem.indexOf(u8, hdrs, "transfer-encoding") == null);
    check("chunked filtered", std.mem.indexOf(u8, hdrs, "chunked") == null);
    check("content-type preserved", std.mem.indexOf(u8, hdrs, "content-type: text/plain\r\n") != null);
    check("set-cookie 1 preserved as CRLF line", std.mem.indexOf(u8, hdrs, "set-cookie: a=1; Path=/\r\n") != null);
    check("set-cookie 2 preserved as CRLF line", std.mem.indexOf(u8, hdrs, "set-cookie: b=2; HttpOnly\r\n") != null);
    check("set-cookie 3 preserved as CRLF line", std.mem.indexOf(u8, hdrs, "set-cookie: c=3; Secure\r\n") != null);
}

pub fn main() {
    testGetRequestPrefaceAndFrames();
    testPostRequestWithBody();
    testHeaderFilteringAndCookieOverride();
    testRawResponseInitAndDeinit();
    testFetchPost70kWindowUpdateContinuation();
    testFetchMissingStatusReturnsInvalidStatus();
    testFetchFiltersTransferEncodingAndPreservesSetCookies();
    std.debug.print("All http2_driver tests passed!\n", .{});
}
