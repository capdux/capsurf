// test/e2e/cp/direct_cdp.cp
// Pure CP Direct-to-Kernel CDP Client (zero WebSocket / zero subprocess overhead)

import { CdpPageSession } from "../../../src/cdp/session.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { performPendingNavigation } from "../../../src/cdp/page.cp";

@c {
    fn usleep(usec: u32): i32;
}

const DIRECT_CDP_OUT_BUF_SIZE: usize = 262144;
const DIRECT_CDP_PROMISE_MAX_POLLS: usize = 5000;

fn appendSlice(buf: []u8, pos: *usize, s: []const u8): bool {
    if (pos.* + s.len > buf.len) return false;
    std.mem.copyForwards(u8, buf[pos.* .. pos.* + s.len], s);
    pos.* += s.len;
    return true;
}

fn appendJsonQuoted(buf: []u8, pos: *usize, s: []const u8): bool {
    if (!appendSlice(buf, pos, "\"")) return false;
    const hex = "0123456789abcdef";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '"') {
            if (!appendSlice(buf, pos, "\\\"")) return false;
        } else if (c == '\\') {
            if (!appendSlice(buf, pos, "\\\\")) return false;
        } else if (c == '\n') {
            if (!appendSlice(buf, pos, "\\n")) return false;
        } else if (c == '\r') {
            if (!appendSlice(buf, pos, "\\r")) return false;
        } else if (c == '\t') {
            if (!appendSlice(buf, pos, "\\t")) return false;
        } else if (c < 0x20) {
            const esc: [6]u8 = [
                '\\',
                'u',
                '0',
                '0',
                hex[@as(usize, (c >> 4) & 0x0f)],
                hex[@as(usize, c & 0x0f)],
            ];
            if (!appendSlice(buf, pos, esc[0..])) return false;
        } else {
            if (pos.* + 1 > buf.len) return false;
            buf[pos.*] = c;
            pos.* += 1;
        }
    }
    return appendSlice(buf, pos, "\"");
}

pub struct DirectCdpClient {
    alloc: std.mem.Allocator,
    session: *CdpPageSession,
    out_buf: []u8,
    next_id: i64 = 1,

    static fn init(alloc: std.mem.Allocator): DirectCdpClient! {
        const sess = CdpPageSession.init(alloc)?;
        errdefer sess.deinit();
        const buf = alloc.alloc(u8, DIRECT_CDP_OUT_BUF_SIZE)?;
        return DirectCdpClient{
            alloc: alloc,
            session: sess,
            out_buf: buf,
            next_id: 1,
        };
    }

    fn deinit(*_) {
        _.session.deinit();
        _.alloc.free(_.out_buf);
    }

    fn send(*_, method: []const u8, params_json: []const u8): ([]u8)! {
        const id = _.next_id;
        _.next_id += 1;

        let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
        let evt_cnt: usize = 0;

        const req = CdpRequest{
            id: id,
            method: method,
            params_raw: params_json,
        };
        const resp = CdpDispatcher.dispatch(_.session, req, _.out_buf, &out_evts, &evt_cnt);
        if (!resp.isOk()) {
            return error.CdpCommandFailed;
        }

        if (std.mem.eql(u8, resp.result_json, "{\"__capsurf_promise_pending\":true}")) {
            if (slot := _.session.takeLastParkedPromiseSlot()) {
                let polls: usize = 0;
                while (polls < DIRECT_CDP_PROMISE_MAX_POLLS) : (polls += 1) {
                    let res_len: usize = 0;
                    const st = _.session.tryResolveParkedPromiseSlot(slot, true, _.out_buf, &res_len);
                    if (st == 0) {
                        * = usleep(1000);
                        continue;
                    }
                    _.session.freeParkedPromiseSlot(slot);
                    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
                    let nav_evt_cnt: usize = 0;
                    * = performPendingNavigation(_.session, &nav_evts, &nav_evt_cnt);
                    if (st == 1) {
                        return _.alloc.dupe(u8, _.out_buf[0..res_len]);
                    }
                    return error.CdpPromiseRejected;
                }
                _.session.freeParkedPromiseSlot(slot);
                return error.CdpPromiseTimeout;
            }
            return error.CdpPromiseMissingSlot;
        }

        let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
        let nav_evt_cnt: usize = 0;
        * = performPendingNavigation(_.session, &nav_evts, &nav_evt_cnt);

        return _.alloc.dupe(u8, resp.result_json);
    }

    fn setContent(*_, html: []const u8): bool {
        const cap = html.len * 6 + _.session.frame_id.len * 6 + 64;
        const buf = _.alloc.alloc(u8, cap) catch return false;
        defer _.alloc.free(buf);

        let pos: usize = 0;
        if (!appendSlice(buf, &pos, "{\"frameId\":")) return false;
        if (!appendJsonQuoted(buf, &pos, _.session.frame_id)) return false;
        if (!appendSlice(buf, &pos, ",\"html\":")) return false;
        if (!appendJsonQuoted(buf, &pos, html)) return false;
        if (!appendSlice(buf, &pos, "}")) return false;

        const res = _.send("Page.setDocumentContent", buf[0..pos]) catch return false;
        _.alloc.free(res);
        return true;
    }

    fn navigate(*_, url: []const u8): bool {
        const cap = url.len * 6 + 32;
        const buf = _.alloc.alloc(u8, cap) catch return false;
        defer _.alloc.free(buf);

        let pos: usize = 0;
        if (!appendSlice(buf, &pos, "{\"url\":")) return false;
        if (!appendJsonQuoted(buf, &pos, url)) return false;
        if (!appendSlice(buf, &pos, "}")) return false;

        const res = _.send("Page.navigate", buf[0..pos]) catch return false;
        _.alloc.free(res);
        return true;
    }

    fn eval(*_, expr: []const u8): ([]u8)! {
        const cap = expr.len * 6 + 96;
        const buf = _.alloc.alloc(u8, cap)?;
        defer _.alloc.free(buf);

        let pos: usize = 0;
        if (!appendSlice(buf, &pos, "{\"expression\":")) return error.OutOfMemory;
        if (!appendJsonQuoted(buf, &pos, expr)) return error.OutOfMemory;
        if (!appendSlice(buf, &pos, ",\"returnByValue\":true,\"awaitPromise\":true}")) return error.OutOfMemory;

        return _.send("Runtime.evaluate", buf[0..pos]);
    }

    fn evalTrue(*_, expr: []const u8): bool {
        const res = _.eval(expr) catch return false;
        defer _.alloc.free(res);
        if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return false;
        return std.mem.indexOf(u8, res, "\"value\":true") != null;
    }

    fn evalContains(*_, expr: []const u8, needle: []const u8): bool {
        const res = _.eval(expr) catch return false;
        defer _.alloc.free(res);
        if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return false;
        return std.mem.indexOf(u8, res, needle) != null;
    }

    fn setViewport(*_, width: u32, height: u32): bool {
        let buf: [256]u8 = [0; 256];
        const params = std.fmt.bufPrint(
            &buf,
            "{{\"width\":{d},\"height\":{d},\"deviceScaleFactor\":1,\"mobile\":false}}",
            .{ width, height },
        ) catch return false;
        const res = _.send("Emulation.setDeviceMetricsOverride", params) catch return false;
        _.alloc.free(res);
        return true;
    }
}
