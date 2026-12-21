// src/render/parkable_image.cp
// Memory-pressure-aware Parkable Image Pool (ported from Moli's moli-parkable-image).
// Tracks decoded RGBA image buffers, locks/unlocks active images to prevent eviction
// while in use, and parks idle images via pure-CP `cap:pack` (`Lz4Block`) compression
// to keep RSS minimal for million-agent workloads.

import { ManagedVec } from "cap:col";
import { Lz4Block } from "cap:pack";

pub enum ParkableState {
    unparked,
    parked,
}

pub struct ParkableImage {
    allocator: std.mem.Allocator,
    width: u32,
    height: u32,
    state: ParkableState,
    lock_count: u32,
    raw_pixels: ([]u8)?,
    compressed_pixels: ([]u8)?,
    raw_size: usize,
    compress_level: i32,

    /// Creates a new unparked ParkableImage owning a copy of the decoded RGBA bytes.
    static fn init(
        allocator: std.mem.Allocator,
        width: u32,
        height: u32,
        rgba: []const u8,
    ): ParkableImage! {
        let owned_raw: ([]u8)? = null;
        if (rgba.len > 0) {
            // Raw RGBA buffer is swapped directly with Lz4Block allocator-owned compressed buffer on park/unpark.
            const buf = unsafe { allocator.alloc(u8, rgba.len) } catch return error.OutOfMemory;
            @memcpy(buf[0..rgba.len], rgba[0..rgba.len]);
            owned_raw = buf;
        }
        return ParkableImage{
            allocator: allocator,
            width: width,
            height: height,
            state: .unparked,
            lock_count: 0,
            raw_pixels: owned_raw,
            compressed_pixels: null,
            raw_size: rgba.len,
            compress_level: 6,
        };
    }

    /// Releases all owned pixel buffers (both raw and compressed).
    fn deinit(*_) {
        if (raw := _.raw_pixels) {
            unsafe { _.allocator.free(raw); }
            _.raw_pixels = null;
        }
        if (comp := _.compressed_pixels) {
            unsafe { _.allocator.free(comp); }
            _.compressed_pixels = null;
        }
        _.lock_count = 0;
        _.raw_size = 0;
    }

    /// Acquires a reader lock on the image. If the image is currently parked,
    /// it is synchronously unparked (decompressed) before incrementing `lock_count`.
    /// Returns true on success, false if decompression failed.
    fn lock(*_): bool {
        if (_.state == .parked) {
            if (!_.unpark()) {
                return false;
            }
        }
        _.lock_count += 1;
        return true;
    }

    /// Releases one reader lock. When `lock_count` reaches 0, the image becomes
    /// eligible for parking again.
    fn unlock(*_) {
        if (_.lock_count > 0) {
            _.lock_count -= 1;
        }
    }

    /// Returns whether the image currently has at least one active reader lock.
    fn isLocked(): bool {
        return _.lock_count > 0;
    }

    /// Returns whether the image is currently unparked and unlocked (eligible to park).
    fn canPark(): bool {
        return _.state == .unparked && _.lock_count == 0;
    }

    /// Returns a read-only slice of the decoded RGBA pixels if unparked, or null if parked.
    fn pixels(): ([]const u8)? {
        if (raw := _.raw_pixels) {
            return raw;
        }
        return null;
    }

    /// Compresses raw RGBA pixels via pure-CP `cap:pack` (`Lz4Block`) and discards
    /// the uncompressed buffer when `lock_count == 0`. Returns false if the image is
    /// locked or compression fails.
    fn park(*_): bool {
        if (_.lock_count > 0) {
            return false;
        }
        if (_.state == .parked) {
            return true;
        }
        if (_.raw_size == 0) {
            _.state = .parked;
            return true;
        }

        if (raw := _.raw_pixels) {
            const comp = Lz4Block.compress(_.allocator, raw) catch return false;
            if (comp.len == 0) {
                unsafe { _.allocator.free(comp); }
                return false;
            }

            if (old_comp := _.compressed_pixels) {
                unsafe { _.allocator.free(old_comp); }
            }
            _.compressed_pixels = comp;

            unsafe { _.allocator.free(raw); }
            _.raw_pixels = null;
            _.state = .parked;
            return true;
        }
        return false;
    }

    /// Decompresses the parked buffer on demand via pure-CP `cap:pack` (`Lz4Block`),
    /// restoring the exact original RGBA pixels and discarding the compressed buffer.
    fn unpark(*_): bool {
        if (_.state == .unparked) {
            return true;
        }
        if (_.raw_size == 0) {
            _.state = .unparked;
            return true;
        }

        if (comp := _.compressed_pixels) {
            const out = Lz4Block.decompress(_.allocator, comp, _.raw_size) catch return false;
            if (out.len != _.raw_size) {
                unsafe { _.allocator.free(out); }
                return false;
            }

            unsafe { _.allocator.free(comp); }
            _.compressed_pixels = null;
            _.raw_pixels = out;
            _.state = .unparked;
            return true;
        }
        return false;
    }

    /// Returns the number of heap bytes currently retained by this image's pixel storage.
    fn residentBytes(): usize {
        let total: usize = 0;
        if (raw := _.raw_pixels) {
            total += raw.len;
        }
        if (comp := _.compressed_pixels) {
            total += comp.len;
        }
        return total;
    }
}

pub struct ParkableImageManager {
    allocator: std.mem.Allocator,
    images: ManagedVec<ParkableImage>,
    budget_bytes: usize,
    min_size_to_park: usize,

    /// Initializes a pool manager with the given resident memory budget (in bytes).
    /// Setting `budget_bytes = 0` causes `parkEligible()` to park all unlocked images.
    static fn init(allocator: std.mem.Allocator, budget_bytes: usize): ParkableImageManager {
        return ParkableImageManager{
            allocator: allocator,
            images: ManagedVec<ParkableImage>.init(allocator),
            budget_bytes: budget_bytes,
            min_size_to_park: 0,
        };
    }

    /// Releases all managed images and the internal pool storage.
    fn deinit(*_) {
        for (*img of _.images.items) {
            img.deinit();
        }
        _.images.deinit();
    }

    /// Registers a new decoded RGBA image in the pool and returns its pool index.
    fn addImage(*_, width: u32, height: u32, rgba: []const u8): usize! {
        let img = ParkableImage.init(_.allocator, width, height, rgba)?;
        _.images.push(img) catch {
            img.deinit();
            return error.OutOfMemory;
        };
        return _.images.items.len - 1;
    }

    /// Returns the total number of images tracked by this manager.
    fn count(): usize {
        return _.images.items.len;
    }

    /// Returns the sum of `residentBytes()` across all managed images.
    fn totalResidentBytes(): usize {
        let total: usize = 0;
        for (img of _.images.items) {
            total += img.residentBytes();
        }
        return total;
    }

    /// Returns the number of images currently in the `parked` state.
    fn parkedCount(): usize {
        let n: usize = 0;
        for (img of _.images.items) {
            if (img.state == .parked) {
                n += 1;
            }
        }
        return n;
    }

    /// Returns the number of images currently in the `unparked` state.
    fn unparkedCount(): usize {
        let n: usize = 0;
        for (img of _.images.items) {
            if (img.state == .unparked) {
                n += 1;
            }
        }
        return n;
    }

    /// Locks the image at `index` (unparking on demand if parked).
    fn lockImage(*_, index: usize): bool {
        if (index >= _.images.items.len) {
            return false;
        }
        return _.images.items[index].lock();
    }

    /// Unlocks the image at `index`.
    fn unlockImage(*_, index: usize): bool {
        if (index >= _.images.items.len) {
            return false;
        }
        _.images.items[index].unlock();
        return true;
    }

    /// Explicitly parks the image at `index` if unlocked.
    fn parkImage(*_, index: usize): bool {
        if (index >= _.images.items.len) {
            return false;
        }
        return _.images.items[index].park();
    }

    /// Explicitly unparks the image at `index`.
    fn unparkImage(*_, index: usize): bool {
        if (index >= _.images.items.len) {
            return false;
        }
        return _.images.items[index].unpark();
    }

    /// Returns the current resident pixel slice of the image at `index`, or null if parked/invalid.
    fn getImagePixels(index: usize): ([]const u8)? {
        if (index >= _.images.items.len) {
            return null;
        }
        return _.images.items[index].pixels();
    }

    /// Returns the resident bytes of the image at `index`, or 0 if out of bounds.
    fn getImageResidentBytes(index: usize): usize {
        if (index >= _.images.items.len) {
            return 0;
        }
        return _.images.items[index].residentBytes();
    }

    /// Reclaims memory under pressure by parking eligible (unlocked, unparked) images
    /// until `totalResidentBytes() <= budget_bytes` (or all eligible images are parked
    /// when `budget_bytes == 0`). Returns total bytes reclaimed.
    fn parkEligible(*_): usize {
        let current_total = _.totalResidentBytes();
        if (_.budget_bytes > 0 && current_total <= _.budget_bytes) {
            return 0;
        }

        let reclaimed: usize = 0;
        for (*img of _.images.items) {
            if (_.budget_bytes > 0 && current_total <= _.budget_bytes) {
                break;
            }
            if (!img.canPark()) {
                continue;
            }
            if (img.raw_size < _.min_size_to_park) {
                continue;
            }
            const before = img.residentBytes();
            if (img.park()) {
                const after = img.residentBytes();
                if (before > after) {
                    const saved = before - after;
                    reclaimed += saved;
                    current_total -= saved;
                }
            }
        }
        return reclaimed;
    }

    /// Force-parks all eligible unlocked images regardless of `budget_bytes`.
    /// Returns total bytes reclaimed.
    fn forceParkAll(*_): usize {
        let reclaimed: usize = 0;
        for (*img of _.images.items) {
            if (!img.canPark()) {
                continue;
            }
            if (img.raw_size < _.min_size_to_park) {
                continue;
            }
            const before = img.residentBytes();
            if (img.park()) {
                const after = img.residentBytes();
                if (before > after) {
                    reclaimed += before - after;
                }
            }
        }
        return reclaimed;
    }
}
