// test/unit/net/test_http_compression.cp
// Pure-CP whitebox unit tests for CapSurf HTTP compression/decompression via `cap:pack`.
// Note: `SIMPLE_DEFAULT_USER_AGENT` and `SIMPLE_DEFAULT_ACCEPT_ENCODING` in `src/net/http_simple.cp`
// are currently module-private (`const`, not `pub const`); `fetchHttpSimple` is the only exported
// symbol, so header constant assertions are omitted here to avoid modifying `http_simple.cp`.

import {
    brotliCompress,
    brotliDecompress,
    deflate,
    gunzip,
    gzip,
    inflate,
    zstdCompress,
    zstdDecompress,
} from "cap:pack";

const MAX_TEST_OUT_BYTES: usize = 1024 * 1024;
const INVALID_MAGIC: [8]u8 = [0xDE, 0xAD, 0xBE, 0xEF, 0x00, 0x01, 0x02, 0x03];
const SAMPLE_TEXT: []const u8 = "CapSurf HTTP compression roundtrip payload! 0123456789 abcdefghijklmnopqrstuvwxyz\n";
const SAMPLE_REPEATED: []const u8 = "<html><body><h1>CapSurf</h1><p>million-agent native headless browser</p></body></html><html><body><h1>CapSurf</h1><p>million-agent native headless browser</p></body></html><html><body><h1>CapSurf</h1><p>million-agent native headless browser</p></body></html><html><body><h1>CapSurf</h1><p>million-agent native headless browser</p></body></html>";

fn expect(cond: bool) {
    if (!cond) @panic("test_http_compression assertion failed");
}

fn isNullOrEmpty(opt: ([]u8)?): bool {
    if (buf := opt) {
        return buf.len == 0;
    }
    return true;
}

fn runEmptyAndInvalidMagicTests()! {
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const empty: []const u8 = "";
    const bad: []const u8 = INVALID_MAGIC[0..];

    // 1. gunzip: empty returns null or empty slice; invalid magic returns null or empty slice
    expect(isNullOrEmpty(gunzip(empty)));
    expect(isNullOrEmpty(gunzip(bad)));

    // 2. inflate: empty returns null or empty slice; invalid magic returns null or empty slice
    expect(isNullOrEmpty(inflate(empty)));
    expect(isNullOrEmpty(inflate(bad)));

    // 3. brotliDecompress: empty returns error or empty slice; invalid magic returns error or empty slice
    const br_empty = brotliDecompress(alloc, empty) catch "";
    expect(br_empty.len == 0);
    const br_bad = brotliDecompress(alloc, bad) catch "";
    expect(br_bad.len == 0);

    // 4. zstdDecompress: empty and invalid magic must safely return error or empty slice
    const zstd_empty = zstdDecompress(alloc, empty, MAX_TEST_OUT_BYTES) catch "";
    expect(zstd_empty.len == 0);
    const zstd_bad = zstdDecompress(alloc, bad, MAX_TEST_OUT_BYTES) catch "";
    expect(zstd_bad.len == 0);
}

fn runGzipRoundtripTests()! {
    const compressed = gzip(SAMPLE_TEXT);
    expect(compressed.len > 2);
    expect(compressed[0] == 0x1F && compressed[1] == 0x8B);

    const decoded = gunzip(compressed);
    expect(decoded != null);
    expect(std.mem.eql(u8, decoded.?, SAMPLE_TEXT));

    const compressed_rep = gzip(SAMPLE_REPEATED);
    expect(compressed_rep.len > 0);
    expect(compressed_rep.len < SAMPLE_REPEATED.len);

    const decoded_rep = gunzip(compressed_rep);
    expect(decoded_rep != null);
    expect(std.mem.eql(u8, decoded_rep.?, SAMPLE_REPEATED));
}

fn runDeflateRoundtripTests()! {
    const compressed = deflate(SAMPLE_TEXT);
    expect(compressed.len > 2);

    const decoded = inflate(compressed);
    expect(decoded != null);
    expect(std.mem.eql(u8, decoded.?, SAMPLE_TEXT));

    const compressed_rep = deflate(SAMPLE_REPEATED);
    expect(compressed_rep.len > 0);
    expect(compressed_rep.len < SAMPLE_REPEATED.len);

    const decoded_rep = inflate(compressed_rep);
    expect(decoded_rep != null);
    expect(std.mem.eql(u8, decoded_rep.?, SAMPLE_REPEATED));
}

fn runBrotliRoundtripTests()! {
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const compressed = brotliCompress(alloc, SAMPLE_TEXT)?;
    expect(compressed.len > 0);

    const decoded = brotliDecompress(alloc, compressed)?;
    expect(std.mem.eql(u8, decoded, SAMPLE_TEXT));

    const compressed_rep = brotliCompress(alloc, SAMPLE_REPEATED)?;
    expect(compressed_rep.len > 0);

    const decoded_rep = brotliDecompress(alloc, compressed_rep)?;
    expect(std.mem.eql(u8, decoded_rep, SAMPLE_REPEATED));
}

fn runZstdRoundtripTests()! {
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const compressed = zstdCompress(alloc, SAMPLE_TEXT, true)?;
    expect(compressed.len > 4);
    // Zstd frame magic: 0xFD2FB528 (little-endian: 28 B5 2F FD)
    expect(compressed[0] == 0x28 && compressed[1] == 0xB5 && compressed[2] == 0x2F && compressed[3] == 0xFD);

    const decoded = zstdDecompress(alloc, compressed, MAX_TEST_OUT_BYTES)?;
    expect(std.mem.eql(u8, decoded, SAMPLE_TEXT));

    const compressed_rep = zstdCompress(alloc, SAMPLE_REPEATED, false)?;
    expect(compressed_rep.len > 4);

    const decoded_rep = zstdDecompress(alloc, compressed_rep, MAX_TEST_OUT_BYTES)?;
    expect(std.mem.eql(u8, decoded_rep, SAMPLE_REPEATED));
}

pub fn main() {
    runEmptyAndInvalidMagicTests() catch @panic("runEmptyAndInvalidMagicTests failed");
    runGzipRoundtripTests() catch @panic("runGzipRoundtripTests failed");
    runDeflateRoundtripTests() catch @panic("runDeflateRoundtripTests failed");
    runBrotliRoundtripTests() catch @panic("runBrotliRoundtripTests failed");
    runZstdRoundtripTests() catch @panic("runZstdRoundtripTests failed");
}
