// src/render/image_codec.cp
// Unified CapSurf image probing (PNG/JPEG/WebP/GIF/BMP/ICO) and RGBA PNG encode/decode
// helpers backed directly by CP built-in `cap:image` (zero duplicated codec logic).

import {
    ProbeImageFormat,
    ImageInfo,
    probe,
    detectFormat,
    Png,
    PngImage,
    PngFilterType,
    RgbaColor,
    isIcoOrCur,
    findBestIcoEntry,
} from "cap:image";
import { ImageDims, MAX_IMAGE_DIMENSION } from "./image_dims.cp";

let empty_u8_buf: [0]u8 = [];

pub enum DetectedFormat: u8 {
    unknown = 0,
    png = 1,
    jpeg = 2,
    webp = 3,
    gif = 4,
    bmp = 5,
    ico = 6,

    fn mimeType(): string {
        return switch (_) {
            .unknown => "application/octet-stream",
            .png => "image/png",
            .jpeg => "image/jpeg",
            .webp => "image/webp",
            .gif => "image/gif",
            .bmp => "image/bmp",
            .ico => "image/x-icon",
        };
    }

    fn extension(): string {
        return switch (_) {
            .unknown => "",
            .png => "png",
            .jpeg => "jpg",
            .webp => "webp",
            .gif => "gif",
            .bmp => "bmp",
            .ico => "ico",
        };
    }
}

pub struct ProbedImage {
    format: DetectedFormat = .unknown,
    width: u32 = 0,
    height: u32 = 0,
    has_alpha: bool = false,
    is_animated: bool = false,

    fn mimeType(): string {
        return _.format.mimeType();
    }

    fn pixelCount(): u64 {
        return (_.width as u64) * (_.height as u64);
    }
}

pub struct DecodedRgba {
    width: u32 = 0,
    height: u32 = 0,
    rgba: []u8 = [],

    fn getPixel(x: u32, y: u32): RgbaColor {
        if (x >= _.width || y >= _.height) {
            return RgbaColor{ r: 0, g: 0, b: 0, a: 0 };
        }
        const idx = ((y as usize) * (_.width as usize) + (x as usize)) * 4;
        if (idx + 3 >= _.rgba.len) {
            return RgbaColor{ r: 0, g: 0, b: 0, a: 0 };
        }
        return RgbaColor{
            r: _.rgba[idx],
            g: _.rgba[idx + 1],
            b: _.rgba[idx + 2],
            a: _.rgba[idx + 3],
        };
    }
}

fn mapProbeFormat(fmt: ProbeImageFormat): DetectedFormat {
    return switch (fmt) {
        .png => .png,
        .jpeg => .jpeg,
        .webp => .webp,
        .bmp => .bmp,
        .gif => .gif,
    };
}

/// Fast magic-byte format detection via `cap:image` (PNG/JPEG/WebP/GIF/BMP/ICO).
pub fn detectImageFormat(bytes: []const u8): DetectedFormat {
    if (fmt := detectFormat(bytes)) {
        return mapProbeFormat(fmt);
    }
    if (isIcoOrCur(bytes)) {
        return .ico;
    }
    return .unknown;
}

/// Zero-decode header probe for PNG, JPEG, WebP, GIF, BMP, and ICO via `cap:image`.
pub fn probeImage(bytes: []const u8): ProbedImage? {
    const res: ImageInfo? = probe(bytes) catch null;
    if (info := res) {
        return ProbedImage{
            format: mapProbeFormat(info.format),
            width: info.width,
            height: info.height,
            has_alpha: info.has_alpha,
            is_animated: info.is_animated,
        };
    }
    if (isIcoOrCur(bytes)) {
        if (entry := findBestIcoEntry(bytes, 256)) {
            return ProbedImage{
                format: .ico,
                width: entry.width as u32,
                height: entry.height as u32,
                has_alpha: true,
                is_animated: false,
            };
        }
    }
    return null;
}

/// Unified dimension probing delegating to `probeImage` with CapSurf dimension bounds.
pub fn probeImageDims(bytes: []const u8): ImageDims? {
    if (info := probeImage(bytes)) {
        if (info.width == 0 || info.height == 0 ||
            info.width > MAX_IMAGE_DIMENSION || info.height > MAX_IMAGE_DIMENSION)
        {
            return null;
        }
        return ImageDims{ width: info.width, height: info.height };
    }
    return null;
}

/// Checks whether `bytes` starts with the 8-byte PNG signature via `cap:image`.
pub fn hasPngSignature(bytes: []const u8): bool {
    return Png.hasSignature(bytes);
}

/// Encodes RGBA8 pixels into a standard PNG byte stream via `cap:image`.
pub fn encodeRgbaPng(rgba: []const u8, width: u32, height: u32): []u8 {
    if (width == 0 || height == 0) {
        return empty_u8_buf[0..0];
    }
    const needed = (width as usize) * (height as usize) * 4;
    if (rgba.len < needed) {
        return empty_u8_buf[0..0];
    }
    return Png.encodeRgba(rgba, width, height);
}

/// Encodes RGBA8 pixels into a PNG byte stream with an explicit scanline filter via `cap:image`.
pub fn encodeRgbaPngWithFilter(
    rgba: []const u8,
    width: u32,
    height: u32,
    filter_type: PngFilterType,
): []u8 {
    if (width == 0 || height == 0) {
        return empty_u8_buf[0..0];
    }
    const needed = (width as usize) * (height as usize) * 4;
    if (rgba.len < needed) {
        return empty_u8_buf[0..0];
    }
    return Png.encodeRgbaWithFilter(rgba, width, height, filter_type);
}

/// Decodes a PNG byte stream into RGBA8 pixels via `cap:image`.
pub fn decodePngRgba(bytes: []const u8): DecodedRgba? {
    const img_opt: PngImage? = Png.decode(bytes);
    if (img := img_opt) {
        return DecodedRgba{
            width: img.width,
            height: img.height,
            rgba: img.rgba,
        };
    }
    return null;
}
