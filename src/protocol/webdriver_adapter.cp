// src/protocol/webdriver_adapter.cp
// CapSurf Thin WebDriver BiDi & WebDriver Classic Protocol Adapter
// Mounts W3C WebDriver BiDi JSON-RPC and WebDriver Classic HTTP REST envelopes
// directly onto the native Beam PageActor kernel (src/actor/protocol.cp + page_actor.cp).

import { NodeType } from "../dom/dom.cp";
import { PageActor } from "../actor/page_actor.cp";
import {
    DumpFormat,
    DumpPayload,
    NavigatePayload,
    PageCommand,
    parseDumpFormat,
} from "../actor/protocol.cp";

// --- JSON serialization helpers (prefixed with wd to prevent module-flattening collisions) ---

fn wdAppendJsonEscaped(allocator: std.mem.Allocator, out: *std.ArrayListUnmanaged(u8), s: []const u8)! {
    const hex = "0123456789abcdef";
    out.append(allocator, '"')?;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '"') {
            out.appendSlice(allocator, "\\\"")?;
        } else if (c == '\\') {
            out.appendSlice(allocator, "\\\\")?;
        } else if (c == '\n') {
            out.appendSlice(allocator, "\\n")?;
        } else if (c == '\r') {
            out.appendSlice(allocator, "\\r")?;
        } else if (c == '\t') {
            out.appendSlice(allocator, "\\t")?;
        } else if (c == 0x08) {
            out.appendSlice(allocator, "\\b")?;
        } else if (c == 0x0c) {
            out.appendSlice(allocator, "\\f")?;
        } else if (c < 0x20) {
            out.appendSlice(allocator, "\\u00")?;
            out.append(allocator, hex[(c >> 4) & 0x0f])?;
            out.append(allocator, hex[c & 0x0f])?;
        } else {
            out.append(allocator, c)?;
        }
    }
    out.append(allocator, '"')?;
}

fn wdAppendU64(allocator: std.mem.Allocator, out: *std.ArrayListUnmanaged(u8), val: u64)! {
    let buf: [32]u8 = undefined;
    const s = std.fmt.bufPrint(&buf, "{d}", .{val}) catch "0";
    out.appendSlice(allocator, s)?;
}

fn wdBidiSuccess(allocator: std.mem.Allocator, id: u64?, result_json: []const u8): ([]u8)! {
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    out.appendSlice(allocator, "{\"type\":\"success\"")?;
    if (req_id := id) {
        out.appendSlice(allocator, ",\"id\":")?;
        wdAppendU64(allocator, &out, req_id)?;
    }
    out.appendSlice(allocator, ",\"result\":")?;
    out.appendSlice(allocator, result_json)?;
    out.append(allocator, '}')?;
    return out.toOwnedSlice(allocator);
}

fn wdBidiError(allocator: std.mem.Allocator, id: u64?, code: []const u8, message: []const u8): ([]u8)! {
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    out.appendSlice(allocator, "{\"type\":\"error\"")?;
    if (req_id := id) {
        out.appendSlice(allocator, ",\"id\":")?;
        wdAppendU64(allocator, &out, req_id)?;
    }
    out.appendSlice(allocator, ",\"error\":")?;
    wdAppendJsonEscaped(allocator, &out, code)?;
    out.appendSlice(allocator, ",\"message\":")?;
    wdAppendJsonEscaped(allocator, &out, message)?;
    out.appendSlice(allocator, ",\"stacktrace\":\"\"}")?;
    return out.toOwnedSlice(allocator);
}

fn wdClassicSuccessRaw(allocator: std.mem.Allocator, value_json: []const u8): ([]u8)! {
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    out.appendSlice(allocator, "{\"value\":")?;
    out.appendSlice(allocator, value_json)?;
    out.append(allocator, '}')?;
    return out.toOwnedSlice(allocator);
}

fn wdClassicSuccessString(allocator: std.mem.Allocator, val: []const u8): ([]u8)! {
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    out.appendSlice(allocator, "{\"value\":")?;
    wdAppendJsonEscaped(allocator, &out, val)?;
    out.append(allocator, '}')?;
    return out.toOwnedSlice(allocator);
}

fn wdClassicError(allocator: std.mem.Allocator, code: []const u8, message: []const u8): ([]u8)! {
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    out.appendSlice(allocator, "{\"value\":{\"error\":")?;
    wdAppendJsonEscaped(allocator, &out, code)?;
    out.appendSlice(allocator, ",\"message\":")?;
    wdAppendJsonEscaped(allocator, &out, message)?;
    out.appendSlice(allocator, ",\"stacktrace\":\"\"}}")?;
    return out.toOwnedSlice(allocator);
}

fn wdDumpFormatName(fmt: DumpFormat): []const u8 {
    if (fmt == DumpFormat.html) return "html";
    if (fmt == DumpFormat.markdown) return "markdown";
    if (fmt == DumpFormat.semantic_tree_text) return "semantic_tree_text";
    if (fmt == DumpFormat.semantic_tree_json) return "semantic_tree_json";
    if (fmt == DumpFormat.screenshot) return "screenshot";
    if (fmt == DumpFormat.screenshot_full) return "screenshot_full";
    if (fmt == DumpFormat.pdf) return "pdf";
    return "none";
}

fn wdHexVal(c: u8): u8? {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return null;
}

/// Extract and percent-decode HTML payload from a `data:text/html,...` URL.
/// Returns null if the URL is not a `data:text/html` URL.
fn wdDecodeDataHtml(allocator: std.mem.Allocator, url: []const u8): (([]u8)?)! {
    const prefix = "data:text/html";
    if (!std.mem.startsWith(u8, url, prefix)) return null;
    const rest = url[prefix.len..];
    const comma_idx = std.mem.indexOfScalar(u8, rest, ',');
    if (comma_idx == null) return null;
    const raw = rest[comma_idx.? + 1 ..];

    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    let i: usize = 0;
    while (i < raw.len) {
        if (raw[i] == '%' && i + 2 < raw.len) {
            const hi = wdHexVal(raw[i + 1]);
            const lo = wdHexVal(raw[i + 2]);
            if (hi != null && lo != null) {
                const byte: u8 = (hi.? << 4) | lo.?;
                out.append(allocator, byte)?;
                i += 3;
                continue;
            }
        }
        out.append(allocator, raw[i])?;
        i += 1;
    }
    const owned = out.toOwnedSlice(allocator)?;
    return owned;
}

/// Read the text content of the first `<title>` element in the actor's DOM.
fn wdExtractDocumentTitle(allocator: std.mem.Allocator, actor: *PageActor): ([]u8)! {
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    const nodes = actor.doc.nodes.items;
    let i: usize = 1;
    while (i < nodes.len) : (i += 1) {
        const node = nodes[i];
        if (node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(node.tag_name, "title")) {
            let child = node.first_child;
            while (child != 0 && @as(usize, child) < nodes.len) {
                const cn = nodes[@as(usize, child)];
                if (cn.node_type == NodeType.Text) {
                    out.appendSlice(allocator, cn.text_content)?;
                }
                child = cn.next_sibling;
            }
            break;
        }
    }
    return out.toOwnedSlice(allocator);
}

fn wdGetObjString(obj: std.json.ObjectMap, key: []const u8): ([]const u8)? {
    if (val := obj.get(key)) {
        if (val == .string) return val.string;
    }
    return null;
}

/// Classify whether an HTTP request path targets a W3C WebDriver Classic REST endpoint.
/// Matches: `/status`, `/session`, and `/session/...`
pub fn isWebDriverClassicPath(path: []const u8): bool {
    if (std.mem.eql(u8, path, "/status")) return true;
    if (std.mem.eql(u8, path, "/session")) return true;
    if (std.mem.startsWith(u8, path, "/session/")) return true;
    return false;
}

/// Classify whether a WebSocket upgrade path targets a W3C WebDriver BiDi endpoint.
/// Matches: `/session` and `/session/...`
pub fn isWebDriverBidiWsPath(path: []const u8): bool {
    if (std.mem.eql(u8, path, "/session")) return true;
    if (std.mem.startsWith(u8, path, "/session/")) return true;
    return false;
}

/// Classify whether a raw JSON WebSocket frame targets a WebDriver BiDi command
/// (`session.*`, `browsingContext.*`, or `capsurf.*`).
pub fn isBidiMethod(raw_json: []const u8): bool {
    const needle = "\"method\"";
    let pos: usize = 0;
    while (pos < raw_json.len) {
        const found = std.mem.indexOfPos(u8, raw_json, pos, needle);
        if (found == null) return false;
        let i = found.? + needle.len;
        while (i < raw_json.len && (raw_json[i] == ' ' || raw_json[i] == '\t' || raw_json[i] == '\r' || raw_json[i] == '\n')) : (i += 1) {}
        if (i < raw_json.len && raw_json[i] == ':') {
            i += 1;
            while (i < raw_json.len && (raw_json[i] == ' ' || raw_json[i] == '\t' || raw_json[i] == '\r' || raw_json[i] == '\n')) : (i += 1) {}
            if (i < raw_json.len && raw_json[i] == '"') {
                const rest = raw_json[i + 1 ..];
                if (std.mem.startsWith(u8, rest, "session.") ||
                    std.mem.startsWith(u8, rest, "browsingContext.") ||
                    std.mem.startsWith(u8, rest, "capsurf."))
                {
                    return true;
                }
                return false;
            }
        }
        pos = found.? + needle.len;
    }
    return false;
}

/// Handle a W3C WebDriver BiDi JSON command against a PageActor.
/// Always returns an owned JSON string allocated with `allocator`.
pub fn handleBidiMessage(allocator: std.mem.Allocator, actor: *PageActor, raw_json: []const u8): ([]u8)! {
    const parsed = std.json.parseFromSlice(std.json.Value, allocator, raw_json, .{}) catch {
        return wdBidiError(allocator, null, "invalid argument", "Invalid JSON payload");
    };
    defer parsed.deinit();

    if (parsed.value != .object) {
        return wdBidiError(allocator, null, "invalid argument", "BiDi message must be a JSON object");
    }
    const root = parsed.value.object;

    let req_id: u64? = null;
    if (id_val := root.get("id")) {
        if (id_val == .integer && id_val.integer >= 0) {
            req_id = @as(u64, @intCast(id_val.integer));
        } else {
            return wdBidiError(allocator, null, "invalid argument", "BiDi command id must be a non-negative integer");
        }
    }

    const method = wdGetObjString(root, "method");
    if (method == null) {
        return wdBidiError(allocator, req_id, "invalid argument", "Missing or invalid BiDi method");
    }
    const method_str = method.?;

    let params_obj: std.json.ObjectMap? = null;
    if (p_val := root.get("params")) {
        if (p_val == .object) {
            params_obj = p_val.object;
        }
    }

    // 1. session.status
    if (std.mem.eql(u8, method_str, "session.status")) {
        const res = if (actor.closed)
            "{\"ready\":false,\"message\":\"CapSurf BiDi session closed\"}"
        else
            "{\"ready\":true,\"message\":\"CapSurf BiDi ready\"}";
        return wdBidiSuccess(allocator, req_id, res);
    }

    // 2. session.new
    if (std.mem.eql(u8, method_str, "session.new")) {
        if (actor.closed) {
            return wdBidiError(allocator, req_id, "session not created", "PageActor is closed");
        }
        return wdBidiSuccess(
            allocator,
            req_id,
            "{\"sessionId\":\"capsurf-session-1\",\"capabilities\":{\"browserName\":\"capsurf\",\"browserVersion\":\"1.0.0\"}}",
        );
    }

    // 3. session.end
    if (std.mem.eql(u8, method_str, "session.end")) {
        const rep = actor.handleCommand(allocator, PageCommand.close);
        switch (rep) {
            .ok => return wdBidiSuccess(allocator, req_id, "{}"),
            .failure => |f| return wdBidiError(allocator, req_id, "invalid session id", f.message),
            else => return wdBidiSuccess(allocator, req_id, "{}"),
        }
    }

    // 4. browsingContext.getTree
    if (std.mem.eql(u8, method_str, "browsingContext.getTree")) {
        if (actor.closed) {
            return wdBidiError(allocator, req_id, "invalid session id", "PageActor is closed");
        }
        let res = std.ArrayListUnmanaged(u8).empty;
        defer res.deinit(allocator);
        res.appendSlice(allocator, "{\"contexts\":[{\"context\":\"ctx-1\",\"url\":")?;
        wdAppendJsonEscaped(allocator, &res, actor.url)?;
        res.appendSlice(allocator, ",\"children\":[]}]}")?;
        return wdBidiSuccess(allocator, req_id, res.items);
    }

    // 5. browsingContext.navigate
    if (std.mem.eql(u8, method_str, "browsingContext.navigate")) {
        if (actor.closed) {
            return wdBidiError(allocator, req_id, "invalid session id", "PageActor is closed");
        }
        if (params_obj == null) {
            return wdBidiError(allocator, req_id, "invalid argument", "Missing params for browsingContext.navigate");
        }
        const url_opt = wdGetObjString(params_obj.?, "url");
        if (url_opt == null) {
            return wdBidiError(allocator, req_id, "invalid argument", "Missing url parameter");
        }
        const url = url_opt.?;

        const data_html = wdDecodeDataHtml(actor.allocator, url)?;
        if (html := data_html) {
            const rep = actor.handleCommand(allocator, PageCommand{ set_content: html });
            switch (rep) {
                .ok => {
                    actor.url = actor.allocator.dupe(u8, url) catch actor.url;
                    let res = std.ArrayListUnmanaged(u8).empty;
                    defer res.deinit(allocator);
                    res.appendSlice(allocator, "{\"navigation\":\"nav-1\",\"url\":")?;
                    wdAppendJsonEscaped(allocator, &res, url)?;
                    res.append(allocator, '}')?;
                    return wdBidiSuccess(allocator, req_id, res.items);
                },
                .failure => |f| {
                    actor.allocator.free(html);
                    return wdBidiError(allocator, req_id, "unknown error", f.message);
                },
                else => {
                    actor.allocator.free(html);
                    return wdBidiError(allocator, req_id, "unknown error", "Unexpected reply from PageActor");
                },
            }
        }

        const rep = actor.handleCommand(allocator, PageCommand{
            navigate: NavigatePayload{ url: url },
        });
        switch (rep) {
            .ok => {
                actor.url = actor.allocator.dupe(u8, url) catch actor.url;
                let res = std.ArrayListUnmanaged(u8).empty;
                defer res.deinit(allocator);
                res.appendSlice(allocator, "{\"navigation\":\"nav-1\",\"url\":")?;
                wdAppendJsonEscaped(allocator, &res, url)?;
                res.append(allocator, '}')?;
                return wdBidiSuccess(allocator, req_id, res.items);
            },
            .failure => |f| {
                return wdBidiError(allocator, req_id, "unsupported operation", f.message);
            },
            else => {
                return wdBidiError(allocator, req_id, "unknown error", "Unexpected reply from PageActor");
            },
        }
    }

    // 6. browsingContext.captureSemanticTree / capsurf.dump
    if (std.mem.eql(u8, method_str, "browsingContext.captureSemanticTree") ||
        std.mem.eql(u8, method_str, "capsurf.dump"))
    {
        if (actor.closed) {
            return wdBidiError(allocator, req_id, "invalid session id", "PageActor is closed");
        }
        let fmt = DumpFormat.semantic_tree_text;
        if (p := params_obj) {
            if (fmt_str := wdGetObjString(p, "format")) {
                const parsed_fmt = parseDumpFormat(fmt_str);
                if (parsed_fmt == DumpFormat.none) {
                    return wdBidiError(allocator, req_id, "invalid argument", "Unsupported dump format");
                }
                fmt = parsed_fmt;
            }
        }
        const rep = actor.handleCommand(allocator, PageCommand{
            dump: DumpPayload{ format: fmt, with_frames: false },
        });
        switch (rep) {
            .text => |t| {
                defer allocator.free(t.content);
                let res = std.ArrayListUnmanaged(u8).empty;
                defer res.deinit(allocator);
                res.appendSlice(allocator, "{\"format\":")?;
                wdAppendJsonEscaped(allocator, &res, wdDumpFormatName(fmt))?;
                res.appendSlice(allocator, ",\"content\":")?;
                wdAppendJsonEscaped(allocator, &res, t.content)?;
                res.appendSlice(allocator, ",\"documentGen\":")?;
                wdAppendU64(allocator, &res, t.fence.document_gen)?;
                res.appendSlice(allocator, ",\"layoutGen\":")?;
                wdAppendU64(allocator, &res, t.fence.layout_gen)?;
                res.append(allocator, '}')?;
                return wdBidiSuccess(allocator, req_id, res.items);
            },
            .failure => |f| {
                return wdBidiError(allocator, req_id, "unknown error", f.message);
            },
            else => {
                return wdBidiError(allocator, req_id, "unknown error", "Unexpected dump reply");
            },
        }
    }

    // 7. Unsupported command -> W3C BiDi "unknown command" error envelope
    let msg_buf = std.ArrayListUnmanaged(u8).empty;
    defer msg_buf.deinit(allocator);
    msg_buf.appendSlice(allocator, "Unknown command: ")?;
    msg_buf.appendSlice(allocator, method_str)?;
    return wdBidiError(allocator, req_id, "unknown command", msg_buf.items);
}

struct ClassicSessionRoute {
    session_id: []const u8 = "";
    subpath: []const u8 = "";
}

fn wdParseSessionRoute(path: []const u8): ClassicSessionRoute? {
    const prefix = "/session/";
    if (!std.mem.startsWith(u8, path, prefix)) return null;
    const rest = path[prefix.len..];
    if (rest.len == 0) return null;
    if (slash := std.mem.indexOfScalar(u8, rest, '/')) {
        if (slash == 0) return null;
        return ClassicSessionRoute{
            session_id: rest[0..slash],
            subpath: rest[slash..],
        };
    }
    return ClassicSessionRoute{
        session_id: rest,
        subpath: "",
    };
}

/// Handle a W3C WebDriver Classic HTTP REST request against a PageActor.
/// Always returns an owned JSON string (`{"value":...}`) allocated with `allocator`.
pub fn handleClassicRequest(
    allocator: std.mem.Allocator,
    actor: *PageActor,
    method: []const u8,
    path: []const u8,
    body: []const u8,
): ([]u8)! {
    // 1. GET /status
    if (std.mem.eql(u8, method, "GET") && std.mem.eql(u8, path, "/status")) {
        const val = if (actor.closed)
            "{\"ready\":false,\"message\":\"CapSurf WebDriver closed\"}"
        else
            "{\"ready\":true,\"message\":\"CapSurf WebDriver ready\"}";
        return wdClassicSuccessRaw(allocator, val);
    }

    // 2. POST /session
    if (std.mem.eql(u8, method, "POST") && std.mem.eql(u8, path, "/session")) {
        if (actor.closed) {
            return wdClassicError(allocator, "session not created", "PageActor is closed");
        }
        return wdClassicSuccessRaw(
            allocator,
            "{\"sessionId\":\"capsurf-session-1\",\"capabilities\":{\"browserName\":\"capsurf\",\"browserVersion\":\"1.0.0\"}}",
        );
    }

    // 3. /session/{id}... routes
    if (route := wdParseSessionRoute(path)) {
        // DELETE /session/{id}
        if (std.mem.eql(u8, method, "DELETE") && route.subpath.len == 0) {
            const rep = actor.handleCommand(allocator, PageCommand.close);
            switch (rep) {
                .ok => return wdClassicSuccessRaw(allocator, "null"),
                .failure => |f| return wdClassicError(allocator, "invalid session id", f.message),
                else => return wdClassicSuccessRaw(allocator, "null"),
            }
        }

        if (actor.closed) {
            return wdClassicError(allocator, "invalid session id", "PageActor is closed");
        }

        // GET /session/{id}/title
        if (std.mem.eql(u8, method, "GET") && std.mem.eql(u8, route.subpath, "/title")) {
            const title = wdExtractDocumentTitle(allocator, actor)?;
            defer allocator.free(title);
            return wdClassicSuccessString(allocator, title);
        }

        // GET /session/{id}/source
        if (std.mem.eql(u8, method, "GET") && std.mem.eql(u8, route.subpath, "/source")) {
            const rep = actor.handleCommand(allocator, PageCommand{
                dump: DumpPayload{ format: DumpFormat.html, with_frames: false },
            });
            switch (rep) {
                .text => |t| {
                    defer allocator.free(t.content);
                    return wdClassicSuccessString(allocator, t.content);
                },
                .failure => |f| return wdClassicError(allocator, "unknown error", f.message),
                else => return wdClassicError(allocator, "unknown error", "Unexpected source reply"),
            }
        }

        // GET /session/{id}/url
        if (std.mem.eql(u8, method, "GET") && std.mem.eql(u8, route.subpath, "/url")) {
            return wdClassicSuccessString(allocator, actor.url);
        }

        // POST /session/{id}/url
        if (std.mem.eql(u8, method, "POST") && std.mem.eql(u8, route.subpath, "/url")) {
            const parsed = std.json.parseFromSlice(std.json.Value, allocator, body, .{}) catch {
                return wdClassicError(allocator, "invalid argument", "Invalid JSON body");
            };
            defer parsed.deinit();
            if (parsed.value != .object) {
                return wdClassicError(allocator, "invalid argument", "Body must be a JSON object");
            }
            const url_opt = wdGetObjString(parsed.value.object, "url");
            if (url_opt == null) {
                return wdClassicError(allocator, "invalid argument", "Missing url field");
            }
            const url = url_opt.?;
            const data_html = wdDecodeDataHtml(actor.allocator, url)?;
            if (html := data_html) {
                const rep = actor.handleCommand(allocator, PageCommand{ set_content: html });
                switch (rep) {
                    .ok => {
                        actor.url = actor.allocator.dupe(u8, url) catch actor.url;
                        return wdClassicSuccessRaw(allocator, "null");
                    },
                    .failure => |f| {
                        actor.allocator.free(html);
                        return wdClassicError(allocator, "unknown error", f.message);
                    },
                    else => {
                        actor.allocator.free(html);
                        return wdClassicError(allocator, "unknown error", "Unexpected reply");
                    },
                }
            }
            return wdClassicError(allocator, "unsupported operation", "Only data:text/html URLs supported in thin adapter");
        }
    }

    return wdClassicError(allocator, "unknown command", "Unknown WebDriver Classic endpoint");
}
