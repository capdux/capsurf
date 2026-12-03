// test/unit/render/test_parkable_image.cp
// Unit tests for src/render/parkable_image.cp (Moli-inspired Parkable Image Memory Manager).

import { test, expect_eq } from "cap:test";
import {
    ParkableState,
    ParkableImage,
    ParkableImageManager,
} from "../../../src/render/parkable_image.cp";

fn makeTestRgba(allocator: std.mem.Allocator, width: u32, height: u32, seed: u8): ([]u8)! {
    const total = @as(usize, width) * @as(usize, height) * 4;
    let buf = allocator.alloc(u8, total) catch return error.OutOfMemory;
    let y: u32 = 0;
    while (y < height) : (y += 1) {
        let x: u32 = 0;
        while (x < width) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, width) + @as(usize, x)) * 4;
            // Structured gradient + banded pattern (realistic UI/web image compressibility)
            buf[idx + 0] = @as(u8, @truncate((x / 4) +% seed));
            buf[idx + 1] = @as(u8, @truncate((y / 4) +% seed));
            buf[idx + 2] = @as(u8, @truncate(((x + y) / 8) +% seed));
            buf[idx + 3] = 255;
        }
    }
    return buf;
}

fn testLockPreventsParkingAndRoundTrip()! {
    const alloc = std.heap.page_allocator;
    const width: u32 = 64;
    const height: u32 = 64;
    const expected_size: usize = @as(usize, width) * @as(usize, height) * 4; // 16384 bytes

    const original = makeTestRgba(alloc, width, height, 17)?;
    defer alloc.free(original);

    let img = ParkableImage.init(alloc, width, height, original)?;
    defer img.deinit();

    // Initial state: unparked, unlocked, full raw_size resident
    expect_eq(img.state == .unparked, true);
    expect_eq(img.lock_count, @as(u32, 0));
    expect_eq(img.raw_size, expected_size);
    expect_eq(img.residentBytes(), expected_size);
    expect_eq(img.canPark(), true);

    // Lock twice -> park() must be rejected while lock_count > 0
    expect_eq(img.lock(), true);
    expect_eq(img.lock(), true);
    expect_eq(img.lock_count, @as(u32, 2));
    expect_eq(img.isLocked(), true);
    expect_eq(img.canPark(), false);
    expect_eq(img.park(), false);
    expect_eq(img.state == .unparked, true);
    expect_eq(img.residentBytes(), expected_size);

    // Unlock once -> still locked (lock_count == 1), park() still rejected
    img.unlock();
    expect_eq(img.lock_count, @as(u32, 1));
    expect_eq(img.park(), false);
    expect_eq(img.state == .unparked, true);

    // Unlock second time -> lock_count == 0, now park() compresses and shrinks residentBytes
    img.unlock();
    expect_eq(img.lock_count, @as(u32, 0));
    expect_eq(img.canPark(), true);
    expect_eq(img.park(), true);
    expect_eq(img.state == .parked, true);
    expect_eq(img.raw_pixels == null, true);
    expect_eq(img.compressed_pixels != null, true);
    expect_eq(img.pixels() == null, true);

    const parked_bytes = img.residentBytes();
    expect_eq(parked_bytes > 0, true);
    expect_eq(parked_bytes < expected_size / 2, true);

    // unpark() restores exact original RGBA pixels bit-for-bit
    expect_eq(img.unpark(), true);
    expect_eq(img.state == .unparked, true);
    expect_eq(img.compressed_pixels == null, true);
    expect_eq(img.residentBytes(), expected_size);

    if (restored := img.pixels()) {
        expect_eq(restored.len, expected_size);
        expect_eq(std.mem.eql(u8, restored, original), true);
    } else {
        expect_eq(true, false);
    }

    // Re-park and verify lock() auto-unparks transparently
    expect_eq(img.park(), true);
    expect_eq(img.state == .parked, true);
    expect_eq(img.lock(), true);
    expect_eq(img.state == .unparked, true);
    expect_eq(img.lock_count, @as(u32, 1));
    if (restored2 := img.pixels()) {
        expect_eq(std.mem.eql(u8, restored2, original), true);
    } else {
        expect_eq(true, false);
    }
    img.unlock();
}

fn testManagerParkEligibleReclaimsMemory()! {
    const alloc = std.heap.page_allocator;
    const width: u32 = 64;
    const height: u32 = 64;
    const img_size: usize = @as(usize, width) * @as(usize, height) * 4; // 16384 bytes

    const raw0 = makeTestRgba(alloc, width, height, 1)?;
    defer alloc.free(raw0);
    const raw1 = makeTestRgba(alloc, width, height, 42)?;
    defer alloc.free(raw1);
    const raw2 = makeTestRgba(alloc, width, height, 99)?;
    defer alloc.free(raw2);

    // Set budget to 28000 bytes (below 2 unparked images = 32768, above 1 unparked + 2 compressed)
    let mgr = ParkableImageManager.init(alloc, 28000);
    defer mgr.deinit();

    const id0 = mgr.addImage(width, height, raw0)?;
    const id1 = mgr.addImage(width, height, raw1)?;
    const id2 = mgr.addImage(width, height, raw2)?;

    expect_eq(mgr.count(), @as(usize, 3));
    expect_eq(mgr.unparkedCount(), @as(usize, 3));
    expect_eq(mgr.parkedCount(), @as(usize, 0));
    expect_eq(mgr.totalResidentBytes(), img_size * 3);

    // Lock image 0 so it stays resident while images 1 and 2 are eligible for parking
    expect_eq(mgr.lockImage(id0), true);

    const reclaimed = mgr.parkEligible();
    expect_eq(reclaimed > img_size, true);

    // Image 0 must remain unparked; images 1 and 2 must be parked; total <= budget
    expect_eq(mgr.images.items[id0].state == .unparked, true);
    expect_eq(mgr.images.items[id1].state == .parked, true);
    expect_eq(mgr.images.items[id2].state == .parked, true);
    expect_eq(mgr.parkedCount(), @as(usize, 2));
    expect_eq(mgr.unparkedCount(), @as(usize, 1));
    expect_eq(mgr.totalResidentBytes() <= mgr.budget_bytes, true);

    // Calling parkEligible() again while under budget does no extra work
    expect_eq(mgr.parkEligible(), @as(usize, 0));

    // Unpark images 1 and 2 and verify exact bit-for-bit restoration
    expect_eq(mgr.unparkImage(id1), true);
    expect_eq(mgr.unparkImage(id2), true);

    if (p1 := mgr.getImagePixels(id1)) {
        expect_eq(std.mem.eql(u8, p1, raw1), true);
    } else {
        expect_eq(true, false);
    }
    if (p2 := mgr.getImagePixels(id2)) {
        expect_eq(std.mem.eql(u8, p2, raw2), true);
    } else {
        expect_eq(true, false);
    }

    // Unlock image 0 and forceParkAll() -> all 3 images parked
    expect_eq(mgr.unlockImage(id0), true);
    const forced_reclaimed = mgr.forceParkAll();
    expect_eq(forced_reclaimed > img_size * 2, true);
    expect_eq(mgr.parkedCount(), @as(usize, 3));
    expect_eq(mgr.unparkedCount(), @as(usize, 0));
    expect_eq(mgr.totalResidentBytes() < img_size, true);
}

fn main() {
    test("ParkableImage lock prevents parking, park compresses, unpark restores exact RGBA", () => {
        testLockPreventsParkingAndRoundTrip()?;
    });
    test("ParkableImageManager parkEligible reclaims memory across unlocked images", () => {
        testManagerParkEligibleReclaimsMemory()?;
    });
}
