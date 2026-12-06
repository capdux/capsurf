// src/render/png.cp
// CapSurf Pure-CP PNG Codec Delegated to `cap:image` (Phase 1309)

import { Png, PngFilterType } from "cap:image";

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

pub class PngCodec {
    /// Encodes RGBA8 pixels to standard PNG byte stream with tunable filter level (0..=9).
    pub static fn encodeRgbaWithLevel(rgba: []const u8, width: u32, height: u32, compress_level: u8): []u8 {
        const needed = @as(usize, width) * @as(usize, height) * 4;
        if (width == 0 || height == 0 || rgba.len < needed) {
            return "";
        }
        const ft = if (compress_level == 0) PngFilterType.None else PngFilterType.Sub;
        return Png.encodeRgbaWithFilter(rgba[0..needed], width, height, ft);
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
    let res = allocator.alloc(u8, raw.len)?;
    @memcpy(res, raw);
    return res;
}
