// test/unit/render/test_image_codec.cp
// Unit tests for src/render/image_codec.cp wrapping CP built-in `cap:image`.

import { test, expect_eq } from "cap:test";
import { PngFilterType } from "cap:image";
import {
    DetectedFormat,
    detectImageFormat,
    probeImage,
    probeImageDims,
    hasPngSignature,
    encodeRgbaPng,
    encodeRgbaPngWithFilter,
    decodePngRgba,
} from "../../../src/render/image_codec.cp";

fn testPngRoundTrip()! {
    // 2x2 RGBA image with distinct colors
    const rgba: [16]u8 = [
        255, 0, 0, 255,     // (0,0) red
        0, 255, 0, 255,     // (1,0) green
        0, 0, 255, 255,     // (0,1) blue
        128, 64, 32, 200,   // (1,1) translucent brown
    ];

    const png_bytes = encodeRgbaPng(rgba[0..16], 2, 2);
    expect_eq(png_bytes.len > 32, true);
    expect_eq(hasPngSignature(png_bytes), true);
    expect_eq(detectImageFormat(png_bytes) == .png, true);

    // Probe encoded PNG via cap:image
    const probed = probeImage(png_bytes);
    expect_eq(probed != null, true);
    if (info := probed) {
        expect_eq(info.format == .png, true);
        expect_eq(info.width, @as(u32, 2));
        expect_eq(info.height, @as(u32, 2));
        expect_eq(info.has_alpha, true);
        expect_eq(info.pixelCount(), @as(u64, 4));
        expect_eq(std.mem.eql(u8, info.mimeType(), "image/png"), true);
    }

    const dims = probeImageDims(png_bytes);
    expect_eq(dims != null, true);
    if (d := dims) {
        expect_eq(d.width, @as(u32, 2));
        expect_eq(d.height, @as(u32, 2));
    }

    // Decode encoded PNG via cap:image and verify every pixel
    const decoded = decodePngRgba(png_bytes);
    expect_eq(decoded != null, true);
    if (img := decoded) {
        expect_eq(img.width, @as(u32, 2));
        expect_eq(img.height, @as(u32, 2));
        expect_eq(img.rgba.len, @as(usize, 16));

        const p00 = img.getPixel(0, 0);
        expect_eq(p00.r, @as(u8, 255));
        expect_eq(p00.g, @as(u8, 0));
        expect_eq(p00.b, @as(u8, 0));
        expect_eq(p00.a, @as(u8, 255));

        const p10 = img.getPixel(1, 0);
        expect_eq(p10.r, @as(u8, 0));
        expect_eq(p10.g, @as(u8, 255));
        expect_eq(p10.b, @as(u8, 0));
        expect_eq(p10.a, @as(u8, 255));

        const p01 = img.getPixel(0, 1);
        expect_eq(p01.r, @as(u8, 0));
        expect_eq(p01.g, @as(u8, 0));
        expect_eq(p01.b, @as(u8, 255));
        expect_eq(p01.a, @as(u8, 255));

        const p11 = img.getPixel(1, 1);
        expect_eq(p11.r, @as(u8, 128));
        expect_eq(p11.g, @as(u8, 64));
        expect_eq(p11.b, @as(u8, 32));
        expect_eq(p11.a, @as(u8, 200));
    }

    // Round-trip with Paeth filter
    const paeth_png = encodeRgbaPngWithFilter(rgba[0..16], 2, 2, PngFilterType.Paeth);
    expect_eq(paeth_png.len > 32, true);
    if (img2 := decodePngRgba(paeth_png)) {
        const p11 = img2.getPixel(1, 1);
        expect_eq(p11.r, @as(u8, 128));
        expect_eq(p11.g, @as(u8, 64));
        expect_eq(p11.b, @as(u8, 32));
        expect_eq(p11.a, @as(u8, 200));
    } else {
        expect_eq(true, false);
    }
}

fn testMultiFormatProbing()! {
    // 1. GIF (320x240)
    const gif_data = "GIF89a\x40\x01\xf0\x00\x00\x00\x00";
    expect_eq(detectImageFormat(gif_data) == .gif, true);
    if (info := probeImage(gif_data)) {
        expect_eq(info.format == .gif, true);
        expect_eq(info.width, @as(u32, 320));
        expect_eq(info.height, @as(u32, 240));
    } else {
        expect_eq(true, false);
    }

    // 2. BMP (64x48, full 54-byte BITMAPFILEHEADER + BITMAPINFOHEADER, 24bpp)
    const bmp_data =
        "BM\x36\x00\x00\x00\x00\x00\x00\x00\x36\x00\x00\x00" ++
        "\x28\x00\x00\x00\x40\x00\x00\x00\x30\x00\x00\x00\x01\x00\x18\x00" ++
        "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00" ++
        "\x00\x00\x00\x00\x00\x00\x00\x00";
    expect_eq(detectImageFormat(bmp_data) == .bmp, true);
    if (info := probeImage(bmp_data)) {
        expect_eq(info.format == .bmp, true);
        expect_eq(info.width, @as(u32, 64));
        expect_eq(info.height, @as(u32, 48));
    } else {
        expect_eq(true, false);
    }

    // 3. JPEG (300x150)
    const jpeg_data = "\xff\xd8\xff\xc0\x00\x11\x08\x00\x96\x01\x2c\x03\x01\x11\x00\x02\x11\x01\x03\x11\x01";
    expect_eq(detectImageFormat(jpeg_data) == .jpeg, true);
    if (info := probeImage(jpeg_data)) {
        expect_eq(info.format == .jpeg, true);
        expect_eq(info.width, @as(u32, 300));
        expect_eq(info.height, @as(u32, 150));
    } else {
        expect_eq(true, false);
    }

    // 4. WebP VP8X (512x256 -> stored as 511, 255)
    const webp_data = "RIFF\x24\x00\x00\x00WEBPVP8X\x0a\x00\x00\x00\x10\x00\x00\x00\xff\x01\x00\xff\x00\x00";
    expect_eq(detectImageFormat(webp_data) == .webp, true);
    if (info := probeImage(webp_data)) {
        expect_eq(info.format == .webp, true);
        expect_eq(info.width, @as(u32, 512));
        expect_eq(info.height, @as(u32, 256));
    } else {
        expect_eq(true, false);
    }

    // 5. ICO (1 entry: 32x32)
    const ico_data = "\x00\x00\x01\x00\x01\x00\x20\x20\x00\x00\x01\x00\x20\x00\x00\x00\x00\x00\x16\x00\x00\x00";
    expect_eq(detectImageFormat(ico_data) == .ico, true);
    if (info := probeImage(ico_data)) {
        expect_eq(info.format == .ico, true);
        expect_eq(info.width, @as(u32, 32));
        expect_eq(info.height, @as(u32, 32));
    } else {
        expect_eq(true, false);
    }

    // 6. Invalid / edge inputs
    const small: [4]u8 = [1, 2, 3, 4];
    expect_eq(detectImageFormat("NOT_AN_IMAGE") == .unknown, true);
    expect_eq(probeImage("NOT_AN_IMAGE") == null, true);
    expect_eq(probeImageDims("") == null, true);
    expect_eq(decodePngRgba("NOT_A_PNG") == null, true);
    expect_eq(encodeRgbaPng(small[0..4], 0, 2).len, @as(usize, 0));
    expect_eq(encodeRgbaPng(small[0..4], 2, 2).len, @as(usize, 0));
}

fn main() {
    test("image_codec PNG encode -> probe -> decode round-trip via cap:image", () => {
        testPngRoundTrip()?;
    });
    test("image_codec multi-format probing (GIF/BMP/JPEG/WebP/ICO) and edge cases", () => {
        testMultiFormatProbing()?;
    });
}
