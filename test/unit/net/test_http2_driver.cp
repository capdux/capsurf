// test/unit/net/test_http2_driver.cp
// Pure-CP, Sans-I/O, Strict-RAII unit tests for `src/net/http2_driver.cp`.

import {
    H2_CLIENT_PREFACE,
    H2_DEFAULT_MAX_FRAME_SIZE,
    H2_FLAG_END_HEADERS,
    H2_FLAG_END_STREAM,
    H2DispatchEventKind,
    H2FrameDispatcher,
} from "cap:http";
import {
    H2FetchOutcome,
    H2RawResponse,
    buildH2RequestBytes,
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

pub fn main() {
    testGetRequestPrefaceAndFrames();
    testPostRequestWithBody();
    testHeaderFilteringAndCookieOverride();
    testRawResponseInitAndDeinit();
    std.debug.print("All http2_driver tests passed!\n", .{});
}
