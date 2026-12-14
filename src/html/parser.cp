// src/html/parser.cp
// CapSurf W3C HTML5 High-Performance Parser Driver
// Connects streaming Tokenizer and TreeBuilder via the decoupled feedback loop.

import { Document } from "../dom/dom.cp";
import { Tokenizer } from "./tokenizer.cp";
import { TreeBuilder } from "./tree_builder.cp";
import { Token, NextTokenizerState } from "./tokens.cp";
import { HtmlTag } from "./tags.cp";

pub struct HtmlParser {
    static fn parse(doc: *Document, html: []const u8)! {
        let tok = Tokenizer.init(html);
        let tb = std.heap.c_allocator.create(TreeBuilder) catch return error.OutOfMemory;
        defer std.heap.c_allocator.destroy(tb);
        TreeBuilder.initInPlace(tb, doc);
        tb.is_xhtml = tok.is_xhtml;

        while (t := tok.next()) {
            const next_state = tb.processToken(t);
            tok.setState(next_state);
        }
    }

    static fn parseFragment(doc: *Document, context_tag: []const u8, context_is_svg: bool, context_is_math: bool, html: []const u8)! {
        let tok = Tokenizer.init(html);
        let tb = std.heap.c_allocator.create(TreeBuilder) catch return error.OutOfMemory;
        defer std.heap.c_allocator.destroy(tb);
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
