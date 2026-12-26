// src/actor/daemon.cp
// CapSurf Multi-Tab CSIP Daemon (v1 14B + v2 22B binary IPC framing)
// Supports Unix Domain Socket (--socket <path>) via cap:net/uring createUdsListener
// and stdio fallback (fd 0 / fd 1) compatible with capflow/src/browser/pool.cp.
// Each TabSlot owns an isolated ArenaAllocator + PageActor with per-tab memory
// and timeout enforcement so one misbehaving tab never impacts sibling tabs.

import * as BuildProfile from "../build_profile.cp";
import { OwnedBytes, ManagedVec } from "cap:col";
import { createUdsListener, UdsListener } from "cap:net/uring";
import { PageActor } from "./page_actor.cp";
import {
    DumpFormat,
    LayoutPolicy,
    ResourcePolicy,
    PageCommand,
    DumpPayload,
    ClickNodePayload,
    FillNodePayload,
    parseDumpFormat,
} from "./protocol.cp";
import { getHostMilliTimestamp } from "../eval/host_clock.cp";
import { fetchHttpSimple } from "../net/http_simple.cp";

@c {
    struct DaemonPollFd {
        fd: i32;
        events: i16;
        revents: i16;
    }
    fn accept(fd: i32, addr: *!?, len: *!?): i32;
    fn poll(fds: *DaemonPollFd, nfds: u64, timeout: i32): i32;
}

pub struct DaemonOptions {
    socket_path: []const u8 = "";
    max_tabs: u32 = 16;
    tab_mem_mb: u32 = 25;
    tab_timeout_ms: u32 = 30000;
    window_width: u32 = 1280;
    window_height: u32 = 720;
}

fn extractJsonString(json: []const u8, key: []const u8): ([]const u8)? {
    let key_pat_buf: [64]u8 = [0; 64];
    if (key.len + 3 > key_pat_buf.len) return null;
    key_pat_buf[0] = '"';
    @memcpy(key_pat_buf[1 .. 1 + key.len], key);
    key_pat_buf[1 + key.len] = '"';
    const key_pat = key_pat_buf[0 .. 2 + key.len];

    const pos = std.mem.indexOf(u8, json, key_pat) ?? return null;
    let idx = pos + key_pat.len;
    while (idx < json.len && (json[idx] == ' ' || json[idx] == ':' || json[idx] == '\t' || json[idx] == '\r' || json[idx] == '\n')) : (idx += 1) {}
    if (idx >= json.len || json[idx] != '"') return null;
    idx += 1;

    const start = idx;
    while (idx < json.len) : (idx += 1) {
        if (json[idx] == '\\') {
            idx += 1;
            continue;
        }
        if (json[idx] == '"') {
            return json[start..idx];
        }
    }
    return null;
}

fn extractJsonInt(json: []const u8, key: []const u8): (i64)? {
    let key_pat_buf: [64]u8 = [0; 64];
    if (key.len + 3 > key_pat_buf.len) return null;
    key_pat_buf[0] = '"';
    @memcpy(key_pat_buf[1 .. 1 + key.len], key);
    key_pat_buf[1 + key.len] = '"';
    const key_pat = key_pat_buf[0 .. 2 + key.len];

    const pos = std.mem.indexOf(u8, json, key_pat) ?? return null;
    let idx = pos + key_pat.len;
    while (idx < json.len && (json[idx] == ' ' || json[idx] == ':' || json[idx] == '\t' || json[idx] == '\r' || json[idx] == '\n')) : (idx += 1) {}
    if (idx >= json.len) return null;

    let is_neg = false;
    if (json[idx] == '-') {
        is_neg = true;
        idx += 1;
    }
    let val: i64 = 0;
    let has_digits = false;
    while (idx < json.len && json[idx] >= '0' && json[idx] <= '9') : (idx += 1) {
        val = val * 10 + @as(i64, json[idx] - '0');
        has_digits = true;
    }
    if (!has_digits) return null;
    return if (is_neg) -val else val;
}

pub const CSIP_MAGIC: []const u8 = "CSIP";
pub const CSIP_VERSION_1: u8 = 1;
pub const CSIP_VERSION_2: u8 = 2;
pub const CSIP_V1_HEADER_BYTES: usize = 14;
pub const CSIP_V2_HEADER_BYTES: usize = 22;
pub const CSIP_MAX_PAYLOAD_BYTES: usize = 16 * 1024 * 1024;
pub const CSIP_FLAG_ERROR: u32 = 1;

const POLLIN_EVENT: i16 = 1;
const POLLHUP_EVENT: i16 = 16;
const POLLERR_EVENT: i16 = 8;

pub enum CsipCmd {
    SessionOpen = 1,
    PageGoto = 2,
    PageSnapshot = 3,
    PageAct = 4,
    PageScreenshot = 5,
    PageSomAnnotate = 6,
    SessionExportState = 7,
    SessionRestoreState = 8,
    SessionClose = 9,
    WorkerPing = 10,
}

pub struct CsipHeader {
    version: u8 = CSIP_VERSION_1;
    cmd: u8 = 0;
    req_id: u32 = 0;
    tab_id: u32 = 0;
    payload_len: u32 = 0;
    flags: u32 = 0;
}

pub struct TabSlot {
    active: bool = false;
    tab_id: u32 = 0;
    arena: std.heap.ArenaAllocator = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    actor: PageActor? = null;
    mem_bytes: usize = 0;
    created_ms: i64 = 0;
    last_active_ms: i64 = 0;
    url_buf: [2048]u8 = [0; 2048];
    url_len: usize = 0;
    cookies_json: OwnedBytes = OwnedBytes.init(std.heap.c_allocator);
    local_storage_json: OwnedBytes = OwnedBytes.init(std.heap.c_allocator);
    session_storage_json: OwnedBytes = OwnedBytes.init(std.heap.c_allocator);

    fn setUrl(*_, url: []const u8) {
        const n = @min(url.len, _.url_buf.len);
        if (n > 0) {
            std.mem.copyForwards(u8, _.url_buf[0..n], url[0..n]);
        }
        _.url_len = n;
    }

    fn getUrl(): []const u8 {
        return _.url_buf[0.._.url_len];
    }

    fn setCookiesJson(*_, s: []const u8) {
        _.cookies_json.clearRetainingCapacity();
        if (s.len > 0) * = _.cookies_json.appendSlice(s) catch {};
    }

    fn setLocalStorageJson(*_, s: []const u8) {
        _.local_storage_json.clearRetainingCapacity();
        if (s.len > 0) * = _.local_storage_json.appendSlice(s) catch {};
    }

    fn setSessionStorageJson(*_, s: []const u8) {
        _.session_storage_json.clearRetainingCapacity();
        if (s.len > 0) * = _.session_storage_json.appendSlice(s) catch {};
    }

    fn getCookiesJson(): []const u8 {
        const s = _.cookies_json.asSlice();
        return if (s.len > 0) s else "[]";
    }

    fn getLocalStorageJson(): []const u8 {
        const s = _.local_storage_json.asSlice();
        return if (s.len > 0) s else "{}";
    }

    fn getSessionStorageJson(): []const u8 {
        const s = _.session_storage_json.asSlice();
        return if (s.len > 0) s else "{}";
    }

    fn resetAndDestroy(*_) {
        if (*act := _.actor) {
            act.deinit();
            _.actor = null;
        }
        _.arena.deinit();
        _.arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        _.cookies_json.clearRetainingCapacity();
        _.local_storage_json.clearRetainingCapacity();
        _.session_storage_json.clearRetainingCapacity();
        _.active = false;
        _.tab_id = 0;
        _.mem_bytes = 0;
        _.created_ms = 0;
        _.last_active_ms = 0;
        _.url_len = 0;
    }

    fn refreshMemBytes(*_) {
        const cap = _.arena.queryCapacity();
        if (cap > _.mem_bytes) {
            _.mem_bytes = cap;
        }
    }
}

pub struct DaemonState {
    allocator: std.mem.Allocator;
    max_tabs: u32 = 16;
    tab_mem_limit_bytes: usize = 25 * 1024 * 1024;
    tab_timeout_ms: i64 = 30000;
    viewport_width: f32 = 1280.0;
    viewport_height: f32 = 720.0;
    next_tab_id: u32 = 1;
    slots: ManagedVec<TabSlot>;

    static fn init(allocator: std.mem.Allocator, opts: DaemonOptions): DaemonState! {
        const max_t = if (opts.max_tabs == 0) @as(u32, 16) else opts.max_tabs;
        const mem_mb = if (opts.tab_mem_mb == 0) @as(u32, 25) else opts.tab_mem_mb;
        const timeout = if (opts.tab_timeout_ms == 0) @as(u32, 30000) else opts.tab_timeout_ms;

        let slots = ManagedVec<TabSlot>.init(allocator);
        slots.reserve(@as(usize, max_t))?;
        let i: u32 = 0;
        while (i < max_t) : (i += 1) {
            slots.push(TabSlot{})?;
        }

        return DaemonState{
            allocator: allocator,
            max_tabs: max_t,
            tab_mem_limit_bytes: @as(usize, mem_mb) * 1024 * 1024,
            tab_timeout_ms: @as(i64, timeout),
            viewport_width: @as(f32, @floatFromInt(opts.window_width)),
            viewport_height: @as(f32, @floatFromInt(opts.window_height)),
            next_tab_id: 1,
            slots: slots,
        };
    }

    fn deinit(*_) {
        for (*slot of _.slots.asMutSlice()) {
            if (slot.active) {
                slot.resetAndDestroy();
            } else {
                slot.arena.deinit();
            }
        }
        _.slots.deinit();
    }

    fn activeTabCount(): u32 {
        let count: u32 = 0;
        for (slot of _.slots.asSlice()) {
            if (slot.active) count += 1;
        }
        return count;
    }

    fn reapExpiredTabs(*_, now_ms: i64) {
        for (*slot of _.slots.asMutSlice()) {
            if (!slot.active) continue;
            slot.refreshMemBytes();
            const timed_out = _.tab_timeout_ms > 0 && (now_ms - slot.last_active_ms) > _.tab_timeout_ms;
            const oom = _.tab_mem_limit_bytes > 0 && slot.mem_bytes > _.tab_mem_limit_bytes;
            if (timed_out || oom) {
                slot.resetAndDestroy();
            }
        }
    }

    fn findSlotIndex(tab_id: u32): usize? {
        let idx: usize = 0;
        for (slot of _.slots.asSlice()) {
            if (slot.active && slot.tab_id == tab_id) return idx;
            idx += 1;
        }
        return null;
    }

    fn openTab(*_, requested_tab_id: u32, now_ms: i64): (usize)! {
        if (existing := _.findSlotIndex(requested_tab_id)) {
            if (requested_tab_id != 0) {
                let s = _.slots.asMutSlice();
                s[existing].last_active_ms = now_ms;
                return existing;
            }
        }

        let free_idx: usize? = null;
        let idx: usize = 0;
        for (slot of _.slots.asSlice()) {
            if (!slot.active) {
                free_idx = idx;
                break;
            }
            idx += 1;
        }

        const slot_idx = free_idx ?? return error.MaxTabsReached;
        const tid = if (requested_tab_id != 0) requested_tab_id else blk: {
            const assigned = _.next_tab_id;
            _.next_tab_id += 1;
            if (_.next_tab_id == 0) _.next_tab_id = 1;
            break :blk assigned;
        };

        let sl = _.slots.asMutSlice();
        sl[slot_idx].resetAndDestroy();
        sl[slot_idx].active = true;
        sl[slot_idx].tab_id = tid;
        sl[slot_idx].created_ms = now_ms;
        sl[slot_idx].last_active_ms = now_ms;
        sl[slot_idx].setUrl("about:blank");

        const tab_alloc = sl[slot_idx].arena.allocator();
        let actor = PageActor.init(tab_alloc, _.viewport_width, _.viewport_height)?;
        * = actor.handleCommand(tab_alloc, PageCommand{ set_layout_policy: LayoutPolicy.mock });
        * = actor.handleCommand(tab_alloc, PageCommand{ set_resource_policy: ResourcePolicy.structureOnly() });
        sl[slot_idx].actor = actor;
        sl[slot_idx].refreshMemBytes();
        return slot_idx;
    }

    fn closeTab(*_, tab_id: u32): bool {
        if (idx := _.findSlotIndex(tab_id)) {
            let sl = _.slots.asMutSlice();
            sl[idx].resetAndDestroy();
            return true;
        }
        return false;
    }

    fn checkTabHealth(*_, slot_idx: usize, now_ms: i64): ([]const u8)? {
        let sl = _.slots.asMutSlice();
        sl[slot_idx].refreshMemBytes();
        if (_.tab_timeout_ms > 0 && (now_ms - sl[slot_idx].last_active_ms) > _.tab_timeout_ms) {
            sl[slot_idx].resetAndDestroy();
            return "TAB_TIMEOUT";
        }
        if (_.tab_mem_limit_bytes > 0 && sl[slot_idx].mem_bytes > _.tab_mem_limit_bytes) {
            sl[slot_idx].resetAndDestroy();
            return "TAB_OOM";
        }
        return null;
    }
}

fn readU32LE(bytes: []const u8): u32 {
    return @as(u32, bytes[0]) |
        (@as(u32, bytes[1]) << 8) |
        (@as(u32, bytes[2]) << 16) |
        (@as(u32, bytes[3]) << 24);
}

fn writeU32LE(out: []u8, val: u32) {
    out[0] = @as(u8, @intCast(val & 0xFF));
    out[1] = @as(u8, @intCast((val >> 8) & 0xFF));
    out[2] = @as(u8, @intCast((val >> 16) & 0xFF));
    out[3] = @as(u8, @intCast((val >> 24) & 0xFF));
}

fn readExactFd(fd: i32, buf: []u8): bool {
    let off: usize = 0;
    while (off < buf.len) {
        const n = std.c.read(fd, buf.ptr + off, buf.len - off);
        if (n <= 0) return false;
        off += @as(usize, @intCast(n));
    }
    return true;
}

fn writeAllFd(fd: i32, buf: []const u8): bool {
    let off: usize = 0;
    while (off < buf.len) {
        const n = std.c.write(fd, buf.ptr + off, buf.len - off);
        if (n <= 0) return false;
        off += @as(usize, @intCast(n));
    }
    return true;
}

fn readCsipFrame(fd: i32, scratch_alloc: std.mem.Allocator, payload_out: *OwnedBytes): CsipHeader? {
    let prefix: [CSIP_V1_HEADER_BYTES]u8 = [0; CSIP_V1_HEADER_BYTES];
    if (!readExactFd(fd, prefix[0..CSIP_V1_HEADER_BYTES])) return null;
    if (!std.mem.eql(u8, prefix[0..4], CSIP_MAGIC)) return null;

    const ver = prefix[4];
    const cmd = prefix[5];
    const req_id = readU32LE(prefix[6..10]);
    let tab_id: u32 = 0;
    let payload_len: u32 = 0;
    let flags: u32 = 0;

    if (ver == CSIP_VERSION_1) {
        payload_len = readU32LE(prefix[10..14]);
    } else if (ver == CSIP_VERSION_2) {
        let extra: [8]u8 = [0; 8];
        if (!readExactFd(fd, extra[0..8])) return null;
        tab_id = readU32LE(prefix[10..14]);
        payload_len = readU32LE(extra[0..4]);
        flags = readU32LE(extra[4..8]);
    } else {
        return null;
    }

    const plen: usize = @as(usize, payload_len);
    if (plen > CSIP_MAX_PAYLOAD_BYTES) return null;

    * = scratch_alloc;
    payload_out.clearRetainingCapacity();
    if (plen > 0) {
        payload_out.reserve(plen) catch return null;
        let chunk: [8192]u8 = [0; 8192];
        let remaining: usize = plen;
        while (remaining > 0) {
            const want = @min(remaining, chunk.len);
            if (!readExactFd(fd, chunk[0..want])) return null;
            payload_out.appendSlice(chunk[0..want]) catch return null;
            remaining -= want;
        }
    }

    return CsipHeader{
        version: ver,
        cmd: cmd,
        req_id: req_id,
        tab_id: tab_id,
        payload_len: payload_len,
        flags: flags,
    };
}

fn writeCsipFrame(fd: i32, hdr: CsipHeader, payload: []const u8, flags: u32): bool {
    const plen: u32 = @as(u32, @intCast(payload.len));
    if (hdr.version == CSIP_VERSION_2) {
        let frame: [CSIP_V2_HEADER_BYTES]u8 = [0; CSIP_V2_HEADER_BYTES];
        std.mem.copyForwards(u8, frame[0..4], CSIP_MAGIC);
        frame[4] = CSIP_VERSION_2;
        frame[5] = hdr.cmd;
        writeU32LE(frame[6..10], hdr.req_id);
        writeU32LE(frame[10..14], hdr.tab_id);
        writeU32LE(frame[14..18], plen);
        writeU32LE(frame[18..22], flags);
        if (!writeAllFd(fd, frame[0..CSIP_V2_HEADER_BYTES])) return false;
    } else {
        let frame: [CSIP_V1_HEADER_BYTES]u8 = [0; CSIP_V1_HEADER_BYTES];
        std.mem.copyForwards(u8, frame[0..4], CSIP_MAGIC);
        frame[4] = CSIP_VERSION_1;
        frame[5] = hdr.cmd;
        writeU32LE(frame[6..10], hdr.req_id);
        writeU32LE(frame[10..14], plen);
        if (!writeAllFd(fd, frame[0..CSIP_V1_HEADER_BYTES])) return false;
    }
    if (payload.len > 0) {
        return writeAllFd(fd, payload);
    }
    return true;
}

fn readProcRssKb(): u64 {
    const fd = std.c.open("/proc/self/status", .{});
    if (fd < 0) return 0;
    defer * = std.c.close(fd);

    let buf: [4096]u8 = [0; 4096];
    const n = std.c.read(fd, &buf, buf.len);
    if (n <= 0) return 0;
    const text = buf[0..@as(usize, @intCast(n))];

    const key = "VmRSS:";
    if (pos := std.mem.indexOf(u8, text, key)) {
        let i = pos + key.len;
        while (i < text.len && (text[i] == ' ' || text[i] == '\t')) : (i += 1) {}
        let end = i;
        while (end < text.len && text[end] >= '0' && text[end] <= '9') : (end += 1) {}
        if (end > i) {
            return std.fmt.parseInt(u64, text[i..end], 10) catch 0;
        }
    }
    return 0;
}

fn readLocalFileToOwned(scratch_alloc: std.mem.Allocator, path: []const u8): ([]const u8)! {
    if (path.len == 0 || path.len >= 4095) return error.PathTooLong;
    let path_buf: [4096]u8 = [0; 4096];
    std.mem.copyForwards(u8, path_buf[0..path.len], path);
    path_buf[path.len] = 0;
    const path_ptr = unsafe { @as([*:0]const u8, @ptrCast(&path_buf)) };
    const fd = std.c.open(path_ptr, .{});
    if (fd < 0) return error.FileOpenFailed;
    defer * = std.c.close(fd);

    let out = OwnedBytes.init(scratch_alloc);
    let chunk: [8192]u8 = [0; 8192];
    while (true) {
        const n = std.c.read(fd, &chunk, chunk.len);
        if (n <= 0) break;
        out.appendSlice(chunk[0..@as(usize, @intCast(n))])?;
        if (out.len > 16 * 1024 * 1024) break;
    }
    return out.asSlice();
}

fn extractTargetUrl(payload: []const u8): []const u8 {
    const trimmed = std.mem.trim(u8, payload, " \t\r\n");
    if (trimmed.len > 0 && trimmed[0] == '{') {
        if (u := extractJsonString(trimmed, "url")) {
            return u;
        }
    }
    return trimmed;
}

fn writeErrorJson(out: *OwnedBytes, code: []const u8, message: []const u8) {
    out.clearRetainingCapacity();
    let buf: [512]u8 = [0; 512];
    const s = std.fmt.bufPrint(&buf, "{{\"ok\":false,\"code\":\"{s}\",\"error\":\"{s}\"}}", .{ code, message }) catch "{\"ok\":false,\"error\":\"internal\"}";
    * = out.appendSlice(s) catch {};
}

fn handlePageGoto(
    state: *DaemonState,
    slot_idx: usize,
    payload: []const u8,
    scratch_alloc: std.mem.Allocator,
    resp: *OwnedBytes,
): bool {
    const url = extractTargetUrl(payload);
    if (url.len == 0) {
        writeErrorJson(resp, "EMPTY_URL", "Missing navigation URL");
        return false;
    }

    let html_slice: []const u8 = "";
    if (std.mem.startsWith(u8, url, "data:text/html,")) {
        html_slice = url["data:text/html,".len..];
    } else if (std.mem.startsWith(u8, url, "file://")) {
        const path = url["file://".len..];
        const data = readLocalFileToOwned(scratch_alloc, path) catch {
            writeErrorJson(resp, "FILE_READ_FAILED", "Failed to read file URL");
            return false;
        };
        html_slice = data;
    } else if (std.mem.startsWith(u8, url, "http://") || std.mem.startsWith(u8, url, "https://")) {
        let fetched = fetchHttpSimple(scratch_alloc, url) catch {
            writeErrorJson(resp, "HTTP_FETCH_FAILED", "Failed to fetch HTTP URL");
            return false;
        };
        html_slice = fetched.toOwnedSlice() catch {
            writeErrorJson(resp, "HTTP_OOM", "Failed to finalize HTTP buffer");
            return false;
        };
    } else {
        html_slice = payload;
    }

    let sl = state.slots.asMutSlice();
    const tab_alloc = sl[slot_idx].arena.allocator();
    if (*act := sl[slot_idx].actor) {
        let html_owned = OwnedBytes.fromSlice(tab_alloc, html_slice) catch {
            writeErrorJson(resp, "TAB_OOM", "Failed to copy HTML into tab arena");
            return false;
        };
        const persistent_html = html_owned.toOwnedSlice() catch {
            writeErrorJson(resp, "TAB_OOM", "Failed to finalize HTML buffer");
            return false;
        };
        const reply = act.handleCommand(tab_alloc, PageCommand{ set_content: persistent_html });
        switch (reply) {
            .failure => {
                writeErrorJson(resp, "PARSE_FAILED", "Failed to parse HTML content");
                return false;
            },
            else => {},
        }
        sl[slot_idx].setUrl(url);
        sl[slot_idx].mem_bytes += html_slice.len;
        sl[slot_idx].refreshMemBytes();

        let buf: [256]u8 = [0; 256];
        const s = std.fmt.bufPrint(
            &buf,
            "{{\"ok\":true,\"tab_id\":{d},\"bytes\":{d}}}",
            .{ sl[slot_idx].tab_id, html_slice.len },
        ) catch "{\"ok\":true}";
        * = resp.appendSlice(s) catch {};
        return true;
    }
    writeErrorJson(resp, "TAB_CLOSED", "Tab actor is not initialized");
    return false;
}

fn handlePageSnapshot(
    state: *DaemonState,
    slot_idx: usize,
    payload: []const u8,
    scratch_alloc: std.mem.Allocator,
    resp: *OwnedBytes,
): bool {
    let fmt = DumpFormat.semantic_tree_text;
    const trimmed = std.mem.trim(u8, payload, " \t\r\n");
    if (trimmed.len > 0) {
        if (trimmed[0] == '{') {
            if (f := extractJsonString(trimmed, "format")) {
                const parsed = parseDumpFormat(f);
                if (parsed != DumpFormat.none) fmt = parsed;
            }
        } else {
            const parsed = parseDumpFormat(trimmed);
            if (parsed != DumpFormat.none) fmt = parsed;
        }
    }

    let sl = state.slots.asMutSlice();
    if (*act := sl[slot_idx].actor) {
        const reply = act.handleCommand(scratch_alloc, PageCommand{
            dump: DumpPayload{ format: fmt, with_frames: false },
        });
        switch (reply) {
            .text => |t| {
                * = resp.appendSlice(t.content) catch {};
                return true;
            },
            .failure => |e| {
                writeErrorJson(resp, "SNAPSHOT_FAILED", e.message);
                return false;
            },
            else => {
                writeErrorJson(resp, "SNAPSHOT_EMPTY", "Unexpected snapshot reply");
                return false;
            },
        }
    }
    writeErrorJson(resp, "TAB_CLOSED", "Tab actor is not initialized");
    return false;
}

fn extractJsonBalancedValue(json: []const u8, key: []const u8): ([]const u8)? {
    let key_pat: [96]u8 = [0; 96];
    const pat = std.fmt.bufPrint(&key_pat, "\"{s}\"", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) ?? return null;
    let i = pos + pat.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t' || json[i] == '\r' || json[i] == '\n')) : (i += 1) {}
    if (i >= json.len || json[i] != ':') return null;
    i += 1;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t' || json[i] == '\r' || json[i] == '\n')) : (i += 1) {}
    if (i >= json.len) return null;
    const open = json[i];
    if (open != '[' && open != '{') return null;
    const close: u8 = if (open == '[') ']' else '}';
    const start = i;
    let depth: i32 = 0;
    let in_str = false;
    let esc = false;
    while (i < json.len) : (i += 1) {
        const c = json[i];
        if (in_str) {
            if (esc) {
                esc = false;
            } else if (c == '\\') {
                esc = true;
            } else if (c == '"') {
                in_str = false;
            }
            continue;
        }
        if (c == '"') {
            in_str = true;
        } else if (c == open) {
            depth += 1;
        } else if (c == close) {
            depth -= 1;
            if (depth == 0) {
                return json[start..(i + 1)];
            }
        }
    }
    return null;
}

fn appendJsonEscapedStr(out: *OwnedBytes, s: []const u8) {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '"') {
            * = out.appendSlice("\\\"") catch {};
        } else if (c == '\\') {
            * = out.appendSlice("\\\\") catch {};
        } else if (c == '\n') {
            * = out.appendSlice("\\n") catch {};
        } else if (c == '\r') {
            * = out.appendSlice("\\r") catch {};
        } else if (c == '\t') {
            * = out.appendSlice("\\t") catch {};
        } else {
            * = out.appendByte(c) catch {};
        }
    }
}

fn handlePageAct(
    state: *DaemonState,
    slot_idx: usize,
    payload: []const u8,
    scratch_alloc: std.mem.Allocator,
    resp: *OwnedBytes,
): bool {
    const trimmed = std.mem.trim(u8, payload, " \t\r\n");
    let action_name: []const u8 = "click_node";
    if (a := extractJsonString(trimmed, "action")) {
        action_name = a;
    } else if (t := extractJsonString(trimmed, "type")) {
        action_name = t;
    }

    let node_id: u32 = 0;
    if (nid := extractJsonInt(trimmed, "backend_node_id")) {
        if (nid > 0) node_id = @as(u32, @intCast(nid));
    } else if (nid2 := extractJsonInt(trimmed, "node_id")) {
        if (nid2 > 0) node_id = @as(u32, @intCast(nid2));
    }

    let sl = state.slots.asMutSlice();
    if (*act := sl[slot_idx].actor) {
        if (std.mem.eql(u8, action_name, "click_xy")) {
            const x_i = extractJsonInt(trimmed, "x") ?? 0;
            const y_i = extractJsonInt(trimmed, "y") ?? 0;
            const hit = act.hitTestXY(@as(f32, @floatFromInt(x_i)), @as(f32, @floatFromInt(y_i)));
            sl[slot_idx].refreshMemBytes();
            let buf: [192]u8 = [0; 192];
            const s = std.fmt.bufPrint(
                &buf,
                "{{\"ok\":true,\"action\":\"click_xy\",\"x\":{d},\"y\":{d},\"hit_node_id\":{d},\"focused_node_id\":{d}}}",
                .{ x_i, y_i, hit, act.focused_node_id },
            ) catch "{\"ok\":true}";
            * = resp.appendSlice(s) catch {};
            return true;
        }
        if (std.mem.eql(u8, action_name, "type_text")) {
            const txt = extractJsonString(trimmed, "text") ?? (extractJsonString(trimmed, "value") ?? "");
            const tid = act.typeText(txt);
            sl[slot_idx].refreshMemBytes();
            let buf: [160]u8 = [0; 160];
            const s = std.fmt.bufPrint(
                &buf,
                "{{\"ok\":true,\"action\":\"type_text\",\"node_id\":{d},\"len\":{d}}}",
                .{ tid, txt.len },
            ) catch "{\"ok\":true}";
            * = resp.appendSlice(s) catch {};
            return true;
        }
        if (std.mem.eql(u8, action_name, "press_key")) {
            const key = extractJsonString(trimmed, "key") ?? "Enter";
            const kid = act.pressKey(key);
            sl[slot_idx].refreshMemBytes();
            * = resp.appendSlice("{\"ok\":true,\"action\":\"press_key\",\"key\":\"") catch {};
            appendJsonEscapedStr(resp, key);
            let buf: [128]u8 = [0; 128];
            const s = std.fmt.bufPrint(
                &buf,
                "\",\"node_id\":{d},\"scroll_y\":{d}}}",
                .{ kid, @as(i64, @intFromFloat(act.scroll_y)) },
            ) catch "\"}";
            * = resp.appendSlice(s) catch {};
            return true;
        }
        if (std.mem.eql(u8, action_name, "scroll")) {
            const dx_i = extractJsonInt(trimmed, "delta_x") ?? (extractJsonInt(trimmed, "dx") ?? (extractJsonInt(trimmed, "x") ?? 0));
            const dy_i = extractJsonInt(trimmed, "delta_y") ?? (extractJsonInt(trimmed, "dy") ?? (extractJsonInt(trimmed, "y") ?? 0));
            act.scrollBy(@as(f32, @floatFromInt(dx_i)), @as(f32, @floatFromInt(dy_i)));
            let buf: [160]u8 = [0; 160];
            const s = std.fmt.bufPrint(
                &buf,
                "{{\"ok\":true,\"action\":\"scroll\",\"scroll_x\":{d},\"scroll_y\":{d}}}",
                .{ @as(i64, @intFromFloat(act.scroll_x)), @as(i64, @intFromFloat(act.scroll_y)) },
            ) catch "{\"ok\":true}";
            * = resp.appendSlice(s) catch {};
            return true;
        }
        if (std.mem.eql(u8, action_name, "fill_node") || std.mem.eql(u8, action_name, "fill")) {
            const val = extractJsonString(trimmed, "value") ?? "";
            const reply = act.handleCommand(scratch_alloc, PageCommand{
                fill_node: FillNodePayload{ backend_node_id: node_id, value: val },
            });
            switch (reply) {
                .failure => |e| {
                    writeErrorJson(resp, "ACT_FAILED", e.message);
                    return false;
                },
                else => {
                    let buf: [128]u8 = [0; 128];
                    const s = std.fmt.bufPrint(&buf, "{{\"ok\":true,\"action\":\"fill_node\",\"node_id\":{d}}}", .{node_id}) catch "{\"ok\":true}";
                    * = resp.appendSlice(s) catch {};
                    return true;
                },
            }
        }
        const reply = act.handleCommand(scratch_alloc, PageCommand{
            click_node: ClickNodePayload{ backend_node_id: node_id },
        });
        switch (reply) {
            .failure => |e| {
                writeErrorJson(resp, "ACT_FAILED", e.message);
                return false;
            },
            else => {
                let buf: [128]u8 = [0; 128];
                const s = std.fmt.bufPrint(&buf, "{{\"ok\":true,\"action\":\"click_node\",\"node_id\":{d}}}", .{node_id}) catch "{\"ok\":true}";
                * = resp.appendSlice(s) catch {};
                return true;
            },
        }
    }
    writeErrorJson(resp, "TAB_CLOSED", "Tab actor is not initialized");
    return false;
}

fn handlePageScreenshot(
    state: *DaemonState,
    slot_idx: usize,
    payload: []const u8,
    scratch_alloc: std.mem.Allocator,
    resp: *OwnedBytes,
): bool {
    const trimmed = std.mem.trim(u8, payload, " \t\r\n");
    let req_w: u32 = 0;
    let req_h: u32 = 0;
    if (trimmed.len > 0 && trimmed[0] == '{') {
        if (fmt := extractJsonString(trimmed, "format")) {
            if (std.mem.eql(u8, fmt, "meta")) {
                return handlePageLayoutInfo(state, slot_idx, false, resp);
            }
        }
        if (wi := extractJsonInt(trimmed, "width")) {
            if (wi > 0) req_w = @as(u32, @intCast(wi));
        }
        if (hi := extractJsonInt(trimmed, "height")) {
            if (hi > 0) req_h = @as(u32, @intCast(hi));
        }
    }
    let sl = state.slots.asMutSlice();
    if (*act := sl[slot_idx].actor) {
        const png_bytes = act.renderPng(scratch_alloc, req_w, req_h) catch {
            writeErrorJson(resp, "SCREENSHOT_FAILED", "Failed to render PNG frame");
            return false;
        };
        sl[slot_idx].refreshMemBytes();
        * = resp.appendSlice(png_bytes) catch {
            writeErrorJson(resp, "SCREENSHOT_OOM", "Failed to buffer PNG frame");
            return false;
        };
        return true;
    }
    writeErrorJson(resp, "TAB_CLOSED", "Tab actor is not initialized");
    return false;
}

fn handleSessionExportState(
    state: *DaemonState,
    slot_idx: usize,
    resp: *OwnedBytes,
): bool {
    let sl = state.slots.asSlice();
    let vw: i64 = @as(i64, @intFromFloat(state.viewport_width));
    let vh: i64 = @as(i64, @intFromFloat(state.viewport_height));
    let sx: i64 = 0;
    let sy: i64 = 0;
    let focused: u32 = 0;
    if (act := sl[slot_idx].actor) {
        vw = @as(i64, @intFromFloat(act.viewport_width));
        vh = @as(i64, @intFromFloat(act.viewport_height));
        sx = @as(i64, @intFromFloat(act.scroll_x));
        sy = @as(i64, @intFromFloat(act.scroll_y));
        focused = act.focused_node_id;
    }
    let hdr_buf: [256]u8 = [0; 256];
    const h = std.fmt.bufPrint(&hdr_buf, "{{\"ok\":true,\"tab_id\":{d},\"url\":\"", .{sl[slot_idx].tab_id}) catch "{\"ok\":true,\"url\":\"";
    * = resp.appendSlice(h) catch {};
    appendJsonEscapedStr(resp, sl[slot_idx].getUrl());
    let mid_buf: [256]u8 = [0; 256];
    const m = std.fmt.bufPrint(
        &mid_buf,
        "\",\"viewport\":{{\"width\":{d},\"height\":{d}}},\"scroll\":{{\"x\":{d},\"y\":{d}}},\"focused_node_id\":{d},\"cookies\":",
        .{ vw, vh, sx, sy, focused },
    ) catch "\",\"cookies\":";
    * = resp.appendSlice(m) catch {};
    * = resp.appendSlice(sl[slot_idx].getCookiesJson()) catch {};
    * = resp.appendSlice(",\"local_storage\":") catch {};
    * = resp.appendSlice(sl[slot_idx].getLocalStorageJson()) catch {};
    * = resp.appendSlice(",\"session_storage\":") catch {};
    * = resp.appendSlice(sl[slot_idx].getSessionStorageJson()) catch {};
    * = resp.appendByte('}') catch {};
    return true;
}

fn handleSessionRestoreState(
    state: *DaemonState,
    slot_idx: usize,
    payload: []const u8,
    resp: *OwnedBytes,
): bool {
    const trimmed = std.mem.trim(u8, payload, " \t\r\n");
    let sl = state.slots.asMutSlice();
    if (u := extractJsonString(trimmed, "url")) {
        sl[slot_idx].setUrl(u);
    }
    if (ck := extractJsonBalancedValue(trimmed, "cookies")) {
        sl[slot_idx].setCookiesJson(ck);
    }
    if (ls := extractJsonBalancedValue(trimmed, "local_storage")) {
        sl[slot_idx].setLocalStorageJson(ls);
    }
    if (ss := extractJsonBalancedValue(trimmed, "session_storage")) {
        sl[slot_idx].setSessionStorageJson(ss);
    }
    if (*act := sl[slot_idx].actor) {
        if (vp := extractJsonBalancedValue(trimmed, "viewport")) {
            if (wi := extractJsonInt(vp, "width")) {
                if (wi > 0) act.viewport_width = @as(f32, @floatFromInt(wi));
            }
            if (hi := extractJsonInt(vp, "height")) {
                if (hi > 0) act.viewport_height = @as(f32, @floatFromInt(hi));
            }
            act.invalidateLayout();
        }
        if (sc := extractJsonBalancedValue(trimmed, "scroll")) {
            if (xi := extractJsonInt(sc, "x")) {
                act.scroll_x = @max(0.0, @as(f32, @floatFromInt(xi)));
            }
            if (yi := extractJsonInt(sc, "y")) {
                act.scroll_y = @max(0.0, @as(f32, @floatFromInt(yi)));
            }
        }
        if (fi := extractJsonInt(trimmed, "focused_node_id")) {
            if (fi >= 0) act.focused_node_id = @as(u32, @intCast(fi));
        }
    }
    let buf: [256]u8 = [0; 256];
    const s = std.fmt.bufPrint(&buf, "{{\"ok\":true,\"tab_id\":{d},\"restored\":true,\"url\":\"", .{sl[slot_idx].tab_id}) catch "{\"ok\":true,\"restored\":true,\"url\":\"";
    * = resp.appendSlice(s) catch {};
    appendJsonEscapedStr(resp, sl[slot_idx].getUrl());
    * = resp.appendSlice("\"}") catch {};
    return true;
}

fn handlePageLayoutInfo(
    state: *DaemonState,
    slot_idx: usize,
    is_som: bool,
    resp: *OwnedBytes,
): bool {
    let sl = state.slots.asMutSlice();
    const tab_alloc = sl[slot_idx].arena.allocator();
    if (*act := sl[slot_idx].actor) {
        if (act.layout_policy == LayoutPolicy.mock) {
            * = act.handleCommand(tab_alloc, PageCommand{ set_layout_policy: LayoutPolicy.on_demand });
        }
        act.ensureFrozenLayout() catch {
            writeErrorJson(resp, "LAYOUT_FAILED", "On-demand layout failed");
            return false;
        };
        sl[slot_idx].refreshMemBytes();
        let boxes: usize = 0;
        if (snap := act.frozen_layout) {
            boxes = snap.boxes.len;
        }
        let buf: [256]u8 = [0; 256];
        const kind: []const u8 = if (is_som) "som_annotate" else "screenshot";
        const s = std.fmt.bufPrint(
            &buf,
            "{{\"ok\":true,\"tab_id\":{d},\"mode\":\"{s}\",\"boxes\":{d}}}",
            .{ sl[slot_idx].tab_id, kind, boxes },
        ) catch "{\"ok\":true}";
        * = resp.appendSlice(s) catch {};
        return true;
    }
    writeErrorJson(resp, "TAB_CLOSED", "Tab actor is not initialized");
    return false;
}

fn dispatchCsipRequest(
    state: *DaemonState,
    hdr: CsipHeader,
    payload: []const u8,
    scratch_alloc: std.mem.Allocator,
    resp: *OwnedBytes,
): u32 {
    const now_ms = getHostMilliTimestamp();
    state.reapExpiredTabs(now_ms);
    resp.clearRetainingCapacity();

    if (hdr.cmd == @intFromEnum(CsipCmd.WorkerPing)) {
        const rss_kb = readProcRssKb();
        const active = state.activeTabCount();
        let buf: [256]u8 = [0; 256];
        const s = std.fmt.bufPrint(
            &buf,
            "{{\"ok\":true,\"active_tabs\":{d},\"max_tabs\":{d},\"rss_kb\":{d}}}",
            .{ active, state.max_tabs, rss_kb },
        ) catch "{\"ok\":true}";
        * = resp.appendSlice(s) catch {};
        return 0;
    }

    if (hdr.cmd == @intFromEnum(CsipCmd.SessionOpen)) {
        const idx = state.openTab(hdr.tab_id, now_ms) catch {
            writeErrorJson(resp, "MAX_TABS_REACHED", "No free tab slots available");
            return CSIP_FLAG_ERROR;
        };
        const tid = state.slots.asSlice()[idx].tab_id;
        let buf: [128]u8 = [0; 128];
        const s = std.fmt.bufPrint(&buf, "{{\"ok\":true,\"tab_id\":{d}}}", .{tid}) catch "{\"ok\":true}";
        * = resp.appendSlice(s) catch {};
        return 0;
    }

    if (hdr.cmd == @intFromEnum(CsipCmd.SessionClose)) {
        const closed = state.closeTab(hdr.tab_id);
        let buf: [128]u8 = [0; 128];
        const s = std.fmt.bufPrint(&buf, "{{\"ok\":true,\"closed\":{}}}", .{closed}) catch "{\"ok\":true}";
        * = resp.appendSlice(s) catch {};
        return 0;
    }

    // Resolve target tab (v1 clients with tab_id == 0 auto-open a default slot on first use).
    let slot_idx_opt = state.findSlotIndex(hdr.tab_id);
    if (slot_idx_opt == null) {
        if (hdr.cmd == @intFromEnum(CsipCmd.PageGoto) || hdr.tab_id == 0) {
            slot_idx_opt = state.openTab(hdr.tab_id, now_ms) catch {
                writeErrorJson(resp, "MAX_TABS_REACHED", "No free tab slots available");
                return CSIP_FLAG_ERROR;
            };
        } else {
            writeErrorJson(resp, "TAB_NOT_FOUND", "Unknown tab_id");
            return CSIP_FLAG_ERROR;
        }
    }
    const slot_idx = slot_idx_opt ?? return CSIP_FLAG_ERROR;

    if (err_code := state.checkTabHealth(slot_idx, now_ms)) {
        writeErrorJson(resp, err_code, "Tab destroyed due to resource limit");
        return CSIP_FLAG_ERROR;
    }

    let ok = false;
    if (hdr.cmd == @intFromEnum(CsipCmd.PageGoto)) {
        ok = handlePageGoto(state, slot_idx, payload, scratch_alloc, resp);
    } else if (hdr.cmd == @intFromEnum(CsipCmd.PageSnapshot)) {
        ok = handlePageSnapshot(state, slot_idx, payload, scratch_alloc, resp);
    } else if (hdr.cmd == @intFromEnum(CsipCmd.PageAct)) {
        ok = handlePageAct(state, slot_idx, payload, scratch_alloc, resp);
    } else if (hdr.cmd == @intFromEnum(CsipCmd.PageScreenshot)) {
        ok = handlePageScreenshot(state, slot_idx, payload, scratch_alloc, resp);
    } else if (hdr.cmd == @intFromEnum(CsipCmd.PageSomAnnotate)) {
        ok = handlePageLayoutInfo(state, slot_idx, true, resp);
    } else if (hdr.cmd == @intFromEnum(CsipCmd.SessionExportState)) {
        ok = handleSessionExportState(state, slot_idx, resp);
    } else if (hdr.cmd == @intFromEnum(CsipCmd.SessionRestoreState)) {
        ok = handleSessionRestoreState(state, slot_idx, payload, resp);
    } else {
        writeErrorJson(resp, "UNKNOWN_CMD", "Unsupported CSIP command");
        return CSIP_FLAG_ERROR;
    }

    if (state.slots.asSlice()[slot_idx].active) {
        let sl = state.slots.asMutSlice();
        sl[slot_idx].last_active_ms = getHostMilliTimestamp();
        if (err_code := state.checkTabHealth(slot_idx, sl[slot_idx].last_active_ms)) {
            writeErrorJson(resp, err_code, "Tab destroyed due to resource limit");
            return CSIP_FLAG_ERROR;
        }
    }

    return if (ok) 0 else CSIP_FLAG_ERROR;
}

fn serveFdLoop(state: *DaemonState, in_fd: i32, out_fd: i32) {
    while (true) {
        let scratch = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        defer scratch.deinit();
        const scratch_alloc = scratch.allocator();

        let payload = OwnedBytes.init(scratch_alloc);
        const hdr_opt = readCsipFrame(in_fd, scratch_alloc, &payload);
        const hdr = hdr_opt ?? break;

        let resp = OwnedBytes.init(scratch_alloc);
        const flags = dispatchCsipRequest(state, hdr, payload.asSlice(), scratch_alloc, &resp);
        if (!writeCsipFrame(out_fd, hdr, resp.asSlice(), flags)) {
            break;
        }
    }
}

fn runUdsDaemon(state: *DaemonState, socket_path: []const u8)! {
    let listener: UdsListener = createUdsListener(socket_path, 64)?;
    defer listener.close();

    while (true) {
        state.reapExpiredTabs(getHostMilliTimestamp());
        let pfd = DaemonPollFd{
            fd: listener.fd,
            events: POLLIN_EVENT,
            revents: 0,
        };
        const prc = unsafe { poll(&pfd, 1, 500) };
        if (prc <= 0) continue;
        if ((pfd.revents & (POLLERR_EVENT | POLLHUP_EVENT)) != 0 && (pfd.revents & POLLIN_EVENT) == 0) {
            break;
        }
        const client_fd = unsafe { accept(listener.fd, null, null) };
        if (client_fd < 0) continue;
        defer * = std.c.close(client_fd);
        serveFdLoop(state, client_fd, client_fd);
    }
}

pub fn runMultiTabDaemon(allocator: std.mem.Allocator, opts: DaemonOptions)! {
    let state = DaemonState.init(allocator, opts)?;
    defer state.deinit();

    if (opts.socket_path.len > 0) {
        runUdsDaemon(&state, opts.socket_path)?;
        return;
    }

    // Stdio fallback (fd 0 / fd 1) compatible with capflow/src/browser/pool.cp
    serveFdLoop(&state, 0, 1);
}

pub fn runDaemon(opts: auto)! {
    const d_opts = DaemonOptions{
        socket_path: opts.socket_path,
        max_tabs: opts.max_tabs,
        tab_mem_mb: opts.tab_mem_mb,
        tab_timeout_ms: opts.tab_timeout_ms,
        window_width: opts.window_width,
        window_height: opts.window_height,
    };
    runMultiTabDaemon(std.heap.page_allocator, d_opts)?;
}
