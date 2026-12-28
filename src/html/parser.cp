// src/html/parser.cp
// CapSurf W3C HTML5 High-Performance Parser Driver
// Connects streaming Tokenizer and TreeBuilder via the decoupled feedback loop.

import { OwnedBytes, ManagedVec } from "cap:col";
import { Document } from "../dom/dom.cp";
import { Tokenizer } from "./tokenizer.cp";
import { TreeBuilder, ParserHooks } from "./tree_builder.cp";
import { Token, NextTokenizerState } from "./tokens.cp";
import { HtmlTag } from "./tags.cp";

struct XhtmlEntityDef {
    name: []const u8,
    value: []const u8,
}

fn isXmlSpace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

fn expandXhtmlInternalEntities(
    alloc: std.mem.Allocator,
    input: []const u8,
    out: *OwnedBytes,
): !bool {
    let i: usize = 0;
    if (input.len >= 3 && input[0] == 0xef && input[1] == 0xbb && input[2] == 0xbf) {
        i = 3;
    }

    let sub_start: usize = 0;
    let sub_end: usize = 0;
    let dt_end: usize = 0;
    let found_subset = false;

    while (i < input.len) {
        while (i < input.len && isXmlSpace(input[i])) : (i += 1) {}
        if (i + 1 >= input.len || input[i] != '<') break;
        const nc = input[i + 1];
        if (nc == '?') {
            i += 2;
            while (i + 1 < input.len) : (i += 1) {
                if (input[i] == '?' && input[i + 1] == '>') {
                    i += 2;
                    break;
                }
            }
            continue;
        }
        if (nc == '!') {
            if (i + 3 < input.len && input[i + 2] == '-' && input[i + 3] == '-') {
                i += 4;
                while (i + 2 < input.len) : (i += 1) {
                    if (input[i] == '-' && input[i + 1] == '-' && input[i + 2] == '>') {
                        i += 3;
                        break;
                    }
                }
                continue;
            }
            if (i + 8 < input.len && std.ascii.eqlIgnoreCase(input[i + 2 .. i + 9], "DOCTYPE")) {
                i += 9;
                let quote: u8 = 0;
                let depth: usize = 0;
                while (i < input.len) : (i += 1) {
                    const c = input[i];
                    if (quote != 0) {
                        if (c == quote) quote = 0;
                        continue;
                    }
                    if (c == '"' || c == '\'') {
                        quote = c;
                    } else if (c == '[') {
                        if (depth == 0 && !found_subset) {
                            sub_start = i;
                        }
                        depth += 1;
                    } else if (c == ']' && depth > 0) {
                        depth -= 1;
                        if (depth == 0 && !found_subset) {
                            sub_end = i;
                            found_subset = true;
                        }
                    } else if (c == '>' && depth == 0) {
                        dt_end = i;
                        break;
                    }
                }
                break;
            }
        }
        break;
    }

    if (!found_subset || dt_end <= sub_end || sub_end <= sub_start) return false;

    const subset = input[sub_start + 1 .. sub_end];
    let entities = ManagedVec<XhtmlEntityDef>.init(alloc);
    defer entities.deinit();

    let p: usize = 0;
    while (p + 8 < subset.len) {
        const pos_opt = std.mem.indexOfPos(u8, subset, p, "<!ENTITY");
        if (pos_opt == null) break;
        let q = pos_opt.? + 8;
        if (q >= subset.len || !isXmlSpace(subset[q])) {
            p = q;
            continue;
        }
        while (q < subset.len && isXmlSpace(subset[q])) : (q += 1) {}
        const nstart = q;
        while (q < subset.len && !isXmlSpace(subset[q]) && subset[q] != '"' && subset[q] != '\'' && subset[q] != '>') : (q += 1) {}
        const ename = subset[nstart..q];
        while (q < subset.len && isXmlSpace(subset[q])) : (q += 1) {}
        if (ename.len > 0 && q < subset.len && (subset[q] == '"' || subset[q] == '\'')) {
            const delim = subset[q];
            q += 1;
            const vstart = q;
            while (q < subset.len && subset[q] != delim) : (q += 1) {}
            if (q < subset.len && subset[q] == delim) {
                const eval = subset[vstart..q];
                q += 1;
                entities.push(XhtmlEntityDef{ name: ename, value: eval }) catch return error.OutOfMemory;
            }
        }
        p = q;
    }

    if (entities.items.len == 0) return false;

    out.appendSlice(input[0..sub_start]) catch return error.OutOfMemory;
    out.appendSlice(input[sub_end + 1 .. dt_end + 1]) catch return error.OutOfMemory;

    let pos: usize = dt_end + 1;
    while (pos < input.len) {
        const c = input[pos];
        if (c == '<') {
            if (pos + 9 <= input.len && std.mem.eql(u8, input[pos .. pos + 9], "<![CDATA[")) {
                const start = pos;
                pos += 9;
                while (pos + 2 < input.len) : (pos += 1) {
                    if (input[pos] == ']' && input[pos + 1] == ']' && input[pos + 2] == '>') {
                        pos += 3;
                        break;
                    }
                }
                if (pos > input.len) pos = input.len;
                out.appendSlice(input[start..pos]) catch return error.OutOfMemory;
                continue;
            }
            if (pos + 4 <= input.len && std.mem.eql(u8, input[pos .. pos + 4], "<!--")) {
                const start = pos;
                pos += 4;
                while (pos + 2 < input.len) : (pos += 1) {
                    if (input[pos] == '-' && input[pos + 1] == '-' && input[pos + 2] == '>') {
                        pos += 3;
                        break;
                    }
                }
                if (pos > input.len) pos = input.len;
                out.appendSlice(input[start..pos]) catch return error.OutOfMemory;
                continue;
            }
            if (pos + 2 <= input.len && input[pos + 1] == '?') {
                const start = pos;
                pos += 2;
                while (pos + 1 < input.len) : (pos += 1) {
                    if (input[pos] == '?' && input[pos + 1] == '>') {
                        pos += 2;
                        break;
                    }
                }
                if (pos > input.len) pos = input.len;
                out.appendSlice(input[start..pos]) catch return error.OutOfMemory;
                continue;
            }
        }
        if (c == '&') {
            let s: usize = pos + 1;
            const limit = @min(input.len, pos + 65);
            while (s < limit) : (s += 1) {
                const sc = input[s];
                if (sc == ';' || sc == '<' || sc == '&' || isXmlSpace(sc)) break;
            }
            if (s < limit && input[s] == ';' && s > pos + 1) {
                const ename = input[pos + 1 .. s];
                let matched = false;
                for (ent of entities.items) {
                    if (std.mem.eql(u8, ent.name, ename)) {
                        out.appendSlice(ent.value) catch return error.OutOfMemory;
                        pos = s + 1;
                        matched = true;
                        break;
                    }
                }
                if (matched) continue;
            }
        }
        out.appendByte(c) catch return error.OutOfMemory;
        pos += 1;
    }

    return true;
}

pub struct HtmlParser {
    static fn parse(doc: *Document, html: []const u8)! {
        HtmlParser.parseWithHooks(doc, html, null)?;
    }

    static fn parseWithHooks(doc: *Document, html: []const u8, hooks: (*const ParserHooks)?)! {
        let expanded_buf = OwnedBytes.init(std.heap.c_allocator);
        defer expanded_buf.deinit();
        let effective_html = html;
        if (Tokenizer.sniffXhtml(html) && std.mem.indexOf(u8, html, "<!ENTITY") != null) {
            if (expandXhtmlInternalEntities(std.heap.c_allocator, html, &expanded_buf) catch false) {
                effective_html = expanded_buf.items;
            }
        }

        let tok = Tokenizer.init(effective_html);
        // TreeBuilder exceeds stack comfort size; allocate on heap with deterministic defer cleanup.
        let tb = unsafe { std.heap.c_allocator.create(TreeBuilder) } catch return error.OutOfMemory;
        defer unsafe { std.heap.c_allocator.destroy(tb); }
        TreeBuilder.initInPlace(tb, doc);
        tb.hooks = hooks;
        tb.is_xhtml = tok.is_xhtml;

        while (t := tok.next()) {
            const next_state = tb.processToken(t);
            tok.setState(next_state);
        }
    }

    static fn parseFragment(doc: *Document, context_tag: []const u8, context_is_svg: bool, context_is_math: bool, html: []const u8)! {
        let tok = Tokenizer.init(html);
        // TreeBuilder exceeds stack comfort size; allocate on heap with deterministic defer cleanup.
        let tb = unsafe { std.heap.c_allocator.create(TreeBuilder) } catch return error.OutOfMemory;
        defer unsafe { std.heap.c_allocator.destroy(tb); }
        TreeBuilder.initInPlace(tb, doc);
        tb.is_xhtml = tok.is_xhtml;

        const init_state = tb.setupFragment(context_tag, context_is_svg, context_is_math);
        tok.setState(init_state);

        while (t := tok.next()) {
            const next_state = tb.processToken(t);
            tok.setState(next_state);
        }
        if (tb.is_fragment && tb.context_tag == HtmlTag.Html && !tb.context_is_svg && !tb.context_is_math) {
            * = tb.processToken(Token{ Eof: true });
        }
    }
}
