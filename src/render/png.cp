// src/render/png.cp
// CapSurf Pure-CP PNG Codec Delegated to `cap:image` (Phase 1309)

import { OwnedBytes } from "cap:col";
import { Png } from "cap:image";
import { deflate, Crc32 } from "cap:pack";

pub struct RgbaPixel {
    r: u8 = 0;
    g: u8 = 0;
    b: u8 = 0;
    a: u8 = 255;
}

pub struct DecodedImage {
    width: u32 = 0;
    height: u32 = 0;
    rgba: []u8 = [];

    pub fn getPixel(x: u32, y: u32): RgbaPixel {
        if (x >= _.width || y >= _.height) {
            return RgbaPixel{ r: 0, g: 0, b: 0, a: 0 };
        }
        const idx = (@as(usize, y) * @as(usize, _.width) + @as(usize, x)) * 4;
        if (idx + 3 >= _.rgba.len) {
            return RgbaPixel{ r: 0, g: 0, b: 0, a: 0 };
        }
        return RgbaPixel{
            r: _.rgba[idx],
            g: _.rgba[idx + 1],
            b: _.rgba[idx + 2],
            a: _.rgba[idx + 3],
        };
    }
}

fn writeU32Be(buf: []u8, offset: usize, val: u32) {
    buf[offset] = ((val >> 24) & 0xFF) as u8;
    buf[offset + 1] = ((val >> 16) & 0xFF) as u8;
    buf[offset + 2] = ((val >> 8) & 0xFF) as u8;
    buf[offset + 3] = (val & 0xFF) as u8;
}

pub class PngCodec {
    /// Encodes RGBA8 pixels to standard PNG byte stream with tunable compression level (0..=9).
    /// Level 0 uses uncompressed Zlib stored blocks + None filter; levels 1..=9 use Sub filter + Deflate.
    pub static fn encodeRgbaWithLevel(rgba: []const u8, width: u32, height: u32, compress_level: u8): []u8 {
        const needed = @as(usize, width) * @as(usize, height) * 4;
        if (width == 0 || height == 0 || rgba.len < needed) {
            return "";
        }

        const row_stride = @as(usize, width) * 4;
        const filtered_row_len = row_stride + 1;
        const raw_scanlines_len = @as(usize, height) * filtered_row_len;
        let scanlines_buf = OwnedBytes.init(std.heap.page_allocator);
        scanlines_buf.reserve(raw_scanlines_len) catch return "";
        let scanlines = scanlines_buf.buf[0..raw_scanlines_len];

        const use_sub = compress_level > 0;
        let y: usize = 0;
        while (y < @as(usize, height)) : (y += 1) {
            const row_offset = y * filtered_row_len;
            const src_offset = y * row_stride;
            const cur_row = rgba[src_offset .. src_offset + row_stride];
            if (!use_sub) {
                scanlines[row_offset] = 0; // Filter None
                @memcpy(scanlines[row_offset + 1 .. row_offset + filtered_row_len], cur_row);
            } else if (y > 0 && std.mem.eql(u8, cur_row, rgba[src_offset - row_stride .. src_offset])) {
                // Kitesurf de37669: equal-row fast path -> Filter Up (2) produces all-zero residuals for deflate.
                scanlines[row_offset] = 2;
                @memset(scanlines[row_offset + 1 .. row_offset + filtered_row_len], 0);
            } else {
                scanlines[row_offset] = 1; // Filter Sub
                let i: usize = 0;
                while (i < row_stride) : (i += 1) {
                    const left: u8 = if (i >= 4) cur_row[i - 4] else 0;
                    scanlines[row_offset + 1 + i] = cur_row[i] -% left;
                }
            }
        }

        const lvl: i32 = if (compress_level > 9) 9 else @as(i32, compress_level);
        const comp_buf = deflate(scanlines, lvl);
        const comp_len = comp_buf.len;

        // 8 (sig) + 25 (IHDR) + (12 + comp_len) (IDAT) + 12 (IEND)
        const total_png_size: usize = comp_len + 57;
        const out_png_ptr: [*]u8 = @alloc(total_png_size);
        let out_png = unsafe { out_png_ptr[0..total_png_size] };
        let pos: usize = 0;

        // [1] PNG Signature
        out_png[0] = 0x89;
        out_png[1] = 0x50;
        out_png[2] = 0x4E;
        out_png[3] = 0x47;
        out_png[4] = 0x0D;
        out_png[5] = 0x0A;
        out_png[6] = 0x1A;
        out_png[7] = 0x0A;
        pos += 8;

        // [2] IHDR Chunk
        writeU32Be(out_png, pos, 13);
        out_png[pos + 4] = 0x49; // 'I'
        out_png[pos + 5] = 0x48; // 'H'
        out_png[pos + 6] = 0x44; // 'D'
        out_png[pos + 7] = 0x52; // 'R'
        writeU32Be(out_png, pos + 8, width);
        writeU32Be(out_png, pos + 12, height);
        out_png[pos + 16] = 8; // bit depth: 8
        out_png[pos + 17] = 6; // color type: RGBA
        out_png[pos + 18] = 0; // compression: deflate
        out_png[pos + 19] = 0; // filter: adaptive
        out_png[pos + 20] = 0; // interlace: none
        const ihdr_crc = Crc32.checksum(out_png[pos + 4 .. pos + 21]);
        writeU32Be(out_png, pos + 21, ihdr_crc);
        pos += 25;

        // [3] IDAT Chunk
        writeU32Be(out_png, pos, comp_len as u32);
        out_png[pos + 4] = 0x49; // 'I'
        out_png[pos + 5] = 0x44; // 'D'
        out_png[pos + 6] = 0x41; // 'A'
        out_png[pos + 7] = 0x54; // 'T'
        @memcpy(out_png[pos + 8 .. pos + 8 + comp_len], comp_buf[0..comp_len]);
        const idat_crc = Crc32.checksum(out_png[pos + 4 .. pos + 8 + comp_len]);
        writeU32Be(out_png, pos + 8 + comp_len, idat_crc);
        pos += 12 + comp_len;

        // [4] IEND Chunk
        writeU32Be(out_png, pos, 0);
        out_png[pos + 4] = 0x49; // 'I'
        out_png[pos + 5] = 0x45; // 'E'
        out_png[pos + 6] = 0x4E; // 'N'
        out_png[pos + 7] = 0x44; // 'D'
        const iend_crc = Crc32.checksum(out_png[pos + 4 .. pos + 8]);
        writeU32Be(out_png, pos + 8, iend_crc);

        return out_png;
    }

    /// Standard encode with default filter level.
    pub static fn encode(rgba: []const u8, width: u32, height: u32): []u8 {
        return encodeRgbaWithLevel(rgba, width, height, 6);
    }

    /// Decodes any standard PNG byte stream to RGBA8 image object via `cap:image`.
    pub static fn decode(bytes: []const u8): DecodedImage? {
        if (img := Png.decode(bytes)) {
            return DecodedImage{
                width: img.width,
                height: img.height,
                rgba: img.rgba,
            };
        }
        return null;
    }
}

/// Standalone helper for test harness and general callers.
pub fn encodePng(allocator: std.mem.Allocator, canvas: anytype): ([]u8)! {
    const raw = PngCodec.encodeRgbaWithLevel(canvas.pixels, canvas.width, canvas.height, 6);
    if (raw.len == 0) return error.EncodeFailed;
    let res = OwnedBytes.fromSlice(allocator, raw)?;
    return res.toOwnedSlice()?;
}
