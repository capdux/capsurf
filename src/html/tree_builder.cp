// src/html/tree_builder.cp
// CapSurf W3C HTML5 High-Performance Tree Construction Engine
// 100% Native CP implementation modeled after html5ever's TreeSink architecture.
// Operates directly on u32 NodeIds in contiguous Arena DOM storage, eliminating borrow
// conflicts and providing Adoption Agency Algorithm (AAA) and Foster Parenting.

import { OwnedBytes } from "cap:col";
import { NodeId, NULL_NODE, Document, NodeType } from "../dom/dom.cp";
import { HtmlTag } from "./tags.cp";
import { Token, TagToken, TagKind, Attribute, DoctypeToken, NextTokenizerState } from "./tokens.cp";
import { decodeEntity } from "./entities.cp";

pub enum InsertionMode: u8 {
    Initial,
    BeforeHtml,
    BeforeHead,
    InHead,
    InHeadNoscript,
    AfterHead,
    InBody,
    Text,
    InTable,
    InTableText,
    InCaption,
    InColumnGroup,
    InTableBody,
    InRow,
    InCell,
    InTemplate,
    AfterBody,
    InFrameset,
    AfterFrameset,
    AfterAfterBody,
    AfterAfterFrameset,
}

pub struct FormattingEntry {
    is_marker: bool = false,
    node_id: NodeId = NULL_NODE,
    tag: HtmlTag = HtmlTag.Unknown,
    token: TagToken = TagToken{},
}

pub const OnBeforeInsertElementFn = *const fn(userdata: *void, doc: *Document, parent_id: NodeId, elem_id: NodeId);
pub const OnNodeInsertedFn = *const fn(userdata: *void, doc: *Document, parent_id: NodeId, child_id: NodeId, prev_sib_id: NodeId);
pub const OnScriptEndFn = *const fn(userdata: *void, doc: *Document, script_id: NodeId);

pub struct ParserHooks {
    userdata: *void,
    on_before_insert_element: (OnBeforeInsertElementFn)? = null,
    on_node_inserted: (OnNodeInsertedFn)? = null,
    on_script_end: (OnScriptEndFn)? = null,
}

pub struct TreeBuilder {
    doc: *Document,
    hooks: (*const ParserHooks)? = null,
    mode: InsertionMode = InsertionMode.Initial,
    orig_mode: InsertionMode = InsertionMode.Initial,
    text_tokenizer_state: NextTokenizerState = NextTokenizerState.Data,

    open_elements: [128]NodeId = [NULL_NODE; 128],
    open_elements_len: usize = 0,

    active_formatting: [128]FormattingEntry = [FormattingEntry{}; 128],
    active_formatting_len: usize = 0,

    template_modes: [16]InsertionMode = [InsertionMode.Initial; 16],
    template_modes_len: usize = 0,

    head_element: NodeId = NULL_NODE,
    form_element: NodeId = NULL_NODE,

    frameset_ok: bool = true,
    foster_parenting: bool = false,
    is_xhtml: bool = false,
    ignore_leading_lf: bool = false,
    is_fragment: bool = false,
    context_tag: HtmlTag = HtmlTag.Unknown,
    context_name: []const u8 = "",
    context_is_svg: bool = false,
    context_is_math: bool = false,
    in_foreign_fragment: bool = false,

    static fn initInPlace(tb: *TreeBuilder, doc: *Document) {
        tb.doc = doc;
        tb.hooks = null;
        tb.mode = InsertionMode.Initial;
        tb.orig_mode = InsertionMode.Initial;
        tb.text_tokenizer_state = NextTokenizerState.Data;
        tb.open_elements_len = 0;
        tb.active_formatting_len = 0;
        tb.template_modes_len = 0;
        tb.head_element = NULL_NODE;
        tb.form_element = NULL_NODE;
        tb.frameset_ok = true;
        tb.foster_parenting = false;
        tb.ignore_leading_lf = false;
        tb.is_fragment = false;
        tb.context_tag = HtmlTag.Unknown;
        tb.context_name = "";
        tb.context_is_svg = false;
        tb.context_is_math = false;
        tb.in_foreign_fragment = false;
    }

    static fn init(doc: *Document): TreeBuilder {
        return TreeBuilder {
            doc: doc,
            mode: InsertionMode.Initial,
            orig_mode: InsertionMode.Initial,
            text_tokenizer_state: NextTokenizerState.Data,
            open_elements: [NULL_NODE; 128],
            open_elements_len: 0,
            active_formatting: [FormattingEntry{}; 128],
            active_formatting_len: 0,
            template_modes: [InsertionMode.Initial; 16],
            template_modes_len: 0,
            head_element: NULL_NODE,
            form_element: NULL_NODE,
            frameset_ok: true,
            foster_parenting: false,
            ignore_leading_lf: false,
            is_fragment: false,
            context_tag: HtmlTag.Unknown,
            context_name: "",
            context_is_svg: false,
            context_is_math: false,
            in_foreign_fragment: false,
        };
    }

    // Stack of Open Elements Operations

    fn currentNode(*_): NodeId {
        if (_.open_elements_len == 0) return NULL_NODE;
        return _.open_elements[_.open_elements_len - 1];
    }

    fn currentTag(*_): HtmlTag {
        const nid = _.currentNode();
        if (nid == NULL_NODE || @as(usize, nid) >= _.doc.nodes.items.len) {
            return HtmlTag.Unknown;
        }
        return HtmlTag.fromStr(_.doc.nodes.items[@as(usize, nid)].tag_name);
    }

    fn pushElement(*_, nid: NodeId) {
        if (nid == NULL_NODE) return;
        if (_.open_elements_len < 128) {
            _.open_elements[_.open_elements_len] = nid;
            _.open_elements_len += 1;
        }
    }

    fn popElement(*_): NodeId {
        if (_.open_elements_len == 0) return NULL_NODE;
        _.open_elements_len -= 1;
        return _.open_elements[_.open_elements_len];
    }

    fn popUntil(*_, tag: HtmlTag) {
        while (_.open_elements_len > 0) {
            const popped = _.popElement();
            if (popped != NULL_NODE && @as(usize, popped) < _.doc.nodes.items.len) {
                if (HtmlTag.fromStr(_.doc.nodes.items[@as(usize, popped)].tag_name) == tag) {
                    break;
                }
            }
        }
    }

    fn popUntilName(*_, tag: HtmlTag, name: []const u8) {
        while (_.open_elements_len > 0) {
            const popped = _.popElement();
            if (popped != NULL_NODE && @as(usize, popped) < _.doc.nodes.items.len) {
                const node = &_.doc.nodes.items[@as(usize, popped)];
                const t = HtmlTag.fromStr(node.tag_name);
                if (tag != HtmlTag.Unknown) {
                    if (t == tag) break;
                } else {
                    if (std.ascii.eqlIgnoreCase(node.tag_name, name)) break;
                }
            }
        }
    }

    fn isElementInStack(*_, nid: NodeId): bool {
        let i: usize = 0;
        while (i < _.open_elements_len) : (i += 1) {
            if (_.open_elements[i] == nid) return true;
        }
        return false;
    }

    fn findTagInStack(*_, tag: HtmlTag): NodeId {
        let i: usize = 0;
        while (i < _.open_elements_len) : (i += 1) {
            const nid = _.open_elements[i];
            if (nid != NULL_NODE && @as(usize, nid) < _.doc.nodes.items.len) {
                if (HtmlTag.fromStr(_.doc.nodes.items[@as(usize, nid)].tag_name) == tag) {
                    return nid;
                }
            }
        }
        return NULL_NODE;
    }

    fn isTagInStack(*_, tag: HtmlTag): bool {
        return _.findTagInStack(tag) != NULL_NODE;
    }

    fn mergeMissingAttrs(*_, nid: NodeId, tag_tok: *const TagToken) {
        if (nid == NULL_NODE) return;
        let i: usize = 0;
        while (i < tag_tok.attr_count) : (i += 1) {
            const attr_name = tag_tok.attrs[i].name;
            if (_.doc.getAttribute(nid, attr_name) == null) {
                const decoded_val = TreeBuilder.decodeAttrValue(_.doc, tag_tok.attrs[i].value);
                _.doc.setAttribute(nid, attr_name, decoded_val);
            }
        }
    }

    fn removeElementFromStack(*_, nid: NodeId) {
        let i: usize = 0;
        while (i < _.open_elements_len) : (i += 1) {
            if (_.open_elements[i] == nid) {
                _.removeElementFromStackAt(i);
                return;
            }
        }
    }

    fn removeElementFromStackAt(*_, idx: usize) {
        if (idx >= _.open_elements_len) return;
        let i = idx;
        while (i + 1 < _.open_elements_len) : (i += 1) {
            _.open_elements[i] = _.open_elements[i + 1];
        }
        _.open_elements_len -= 1;
        _.open_elements[_.open_elements_len] = NULL_NODE;
    }

    fn insertElementIntoStackAfter(*_, ref_elem: NodeId, new_elem: NodeId) {
        if (_.open_elements_len >= 128) return;
        let ref_idx: usize = _.open_elements_len;
        let i: usize = 0;
        while (i < _.open_elements_len) : (i += 1) {
            if (_.open_elements[i] == ref_elem) {
                ref_idx = i;
                break;
            }
        }
        if (ref_idx >= _.open_elements_len) {
            _.pushElement(new_elem);
            return;
        }
        const insert_pos = ref_idx + 1;
        let j = _.open_elements_len;
        while (j > insert_pos) {
            _.open_elements[j] = _.open_elements[j - 1];
            j -= 1;
        }
        _.open_elements[insert_pos] = new_elem;
        _.open_elements_len += 1;
    }

    // Active Formatting Elements Operations

    fn pushActiveFormatting(*_, nid: NodeId, tag_tok: *const TagToken) {
        if (_.active_formatting_len >= 128) return;
        // HTML5 Noah's Ark condition: keep at most 3 identical formatting elements
        let count: usize = 0;
        if (_.active_formatting_len > 0) {
            let i = _.active_formatting_len;
            while (i > 0) {
                i -= 1;
                if (_.active_formatting[i].is_marker) break;
                if (_.active_formatting[i].tag == tag_tok.tag) {
                    count += 1;
                }
            }
        }
        if (count >= 3) {
            // Remove the earliest of the 3 identical entries
            let i = _.active_formatting_len;
            while (i > 0) {
                i -= 1;
                if (_.active_formatting[i].is_marker) break;
                if (_.active_formatting[i].tag == tag_tok.tag) {
                    count -= 1;
                    if (count == 2) {
                        _.removeActiveFormattingAt(i);
                        break;
                    }
                }
            }
        }
        _.active_formatting[_.active_formatting_len] = FormattingEntry {
            is_marker: false,
            node_id: nid,
            tag: tag_tok.tag,
            token: tag_tok.*,
        };
        _.active_formatting_len += 1;
    }

    fn pushActiveFormattingMarker(*_) {
        if (_.active_formatting_len >= 128) return;
        _.active_formatting[_.active_formatting_len] = FormattingEntry {
            is_marker: true,
            node_id: NULL_NODE,
            tag: HtmlTag.Unknown,
            token: TagToken{},
        };
        _.active_formatting_len += 1;
    }

    fn clearActiveFormattingToMarker(*_) {
        while (_.active_formatting_len > 0) {
            _.active_formatting_len -= 1;
            const entry = _.active_formatting[_.active_formatting_len];
            if (entry.is_marker) {
                break;
            }
        }
    }

    fn isInActiveFormatting(*_, nid: NodeId): bool {
        let i: usize = 0;
        while (i < _.active_formatting_len) : (i += 1) {
            if (!_.active_formatting[i].is_marker && _.active_formatting[i].node_id == nid) {
                return true;
            }
        }
        return false;
    }

    fn findInActiveFormatting(*_, nid: NodeId): usize? {
        let i: usize = 0;
        while (i < _.active_formatting_len) : (i += 1) {
            if (!_.active_formatting[i].is_marker && _.active_formatting[i].node_id == nid) {
                return i;
            }
        }
        return null;
    }

    fn removeActiveFormattingAt(*_, idx: usize) {
        if (idx >= _.active_formatting_len) return;
        let i = idx;
        while (i + 1 < _.active_formatting_len) : (i += 1) {
            _.active_formatting[i] = _.active_formatting[i + 1];
        }
        _.active_formatting_len -= 1;
        _.active_formatting[_.active_formatting_len] = FormattingEntry{};
    }

    fn removeElementFromActiveFormatting(*_, nid: NodeId) {
        let i: usize = 0;
        while (i < _.active_formatting_len) : (i += 1) {
            if (!_.active_formatting[i].is_marker && _.active_formatting[i].node_id == nid) {
                _.removeActiveFormattingAt(i);
                return;
            }
        }
    }

    fn reconstructActiveFormattingElements(*_) {
        if (_.active_formatting_len == 0) return;
        const last_idx = _.active_formatting_len - 1;
        if (_.active_formatting[last_idx].is_marker || _.isElementInStack(_.active_formatting[last_idx].node_id)) {
            return;
        }

        let entry_idx = last_idx;
        while (entry_idx > 0) {
            entry_idx -= 1;
            if (_.active_formatting[entry_idx].is_marker || _.isElementInStack(_.active_formatting[entry_idx].node_id)) {
                entry_idx += 1;
                break;
            }
        }

        while (entry_idx < _.active_formatting_len) : (entry_idx += 1) {
            let entry = &_.active_formatting[entry_idx];
            if (entry.is_marker) continue;
            const new_id = _.insertElement(&entry.token);
            entry.node_id = new_id;
        }
    }

    // Scope Checks

    fn inDefaultScope(*_, tag: HtmlTag): bool {
        if (_.open_elements_len == 0) return false;
        let i = _.open_elements_len;
        while (i > 0) {
            i -= 1;
            const nid = _.open_elements[i];
            if (nid == NULL_NODE || @as(usize, nid) >= _.doc.nodes.items.len) continue;
            const t = HtmlTag.fromStr(_.doc.nodes.items[@as(usize, nid)].tag_name);
            if (t == tag) return true;
            if (t.isDefaultScope()) return false;
        }
        return false;
    }

    fn inDefaultScopeName(*_, tag: HtmlTag, name: []const u8): bool {
        if (_.open_elements_len == 0) return false;
        let i = _.open_elements_len;
        while (i > 0) {
            i -= 1;
            const nid = _.open_elements[i];
            if (nid == NULL_NODE || @as(usize, nid) >= _.doc.nodes.items.len) continue;
            const node = &_.doc.nodes.items[@as(usize, nid)];
            const t = HtmlTag.fromStr(node.tag_name);
            if (tag != HtmlTag.Unknown) {
                if (t == tag) return true;
            } else {
                if (std.ascii.eqlIgnoreCase(node.tag_name, name)) return true;
            }
            if (t.isDefaultScope()) return false;
        }
        return false;
    }

    fn inListItemScope(*_, tag: HtmlTag): bool {
        if (_.open_elements_len == 0) return false;
        let i = _.open_elements_len;
        while (i > 0) {
            i -= 1;
            const nid = _.open_elements[i];
            if (nid == NULL_NODE || @as(usize, nid) >= _.doc.nodes.items.len) continue;
            const t = HtmlTag.fromStr(_.doc.nodes.items[@as(usize, nid)].tag_name);
            if (t == tag) return true;
            if (t.isListItemScope()) return false;
        }
        return false;
    }

    fn inButtonScope(*_, tag: HtmlTag): bool {
        if (_.open_elements_len == 0) return false;
        let i = _.open_elements_len;
        while (i > 0) {
            i -= 1;
            const nid = _.open_elements[i];
            if (nid == NULL_NODE || @as(usize, nid) >= _.doc.nodes.items.len) continue;
            const t = HtmlTag.fromStr(_.doc.nodes.items[@as(usize, nid)].tag_name);
            if (t == tag) return true;
            if (t.isButtonScope()) return false;
        }
        return false;
    }

    fn inTableScope(*_, tag: HtmlTag): bool {
        if (_.open_elements_len == 0) return false;
        let i = _.open_elements_len;
        while (i > 0) {
            i -= 1;
            const nid = _.open_elements[i];
            if (nid == NULL_NODE || @as(usize, nid) >= _.doc.nodes.items.len) continue;
            const t = HtmlTag.fromStr(_.doc.nodes.items[@as(usize, nid)].tag_name);
            if (t == tag) return true;
            if (t.isTableScope()) return false;
        }
        return false;
    }

    fn isElementInDefaultScope(*_, nid: NodeId): bool {
        if (_.open_elements_len == 0) return false;
        let i = _.open_elements_len;
        while (i > 0) {
            i -= 1;
            const sid = _.open_elements[i];
            if (sid == nid) return true;
            if (sid != NULL_NODE && @as(usize, sid) < _.doc.nodes.items.len) {
                const t = HtmlTag.fromStr(_.doc.nodes.items[@as(usize, sid)].tag_name);
                if (t.isDefaultScope()) return false;
            }
        }
        return false;
    }

    fn generateImpliedEndTags(*_, except_tag: HtmlTag) {
        while (_.open_elements_len > 0) {
            const t = _.currentTag();
            if (t == except_tag || !t.isCursoryImpliedEnd()) {
                break;
            }
            _.popElement();
        }
    }

    fn generateThoroughImpliedEndTags(*_, except_tag: HtmlTag) {
        while (_.open_elements_len > 0) {
            const t = _.currentTag();
            if (t == except_tag || !t.isThoroughImpliedEnd()) {
                break;
            }
            _.popElement();
        }
    }

    // Node Insertion & Foster Parenting

    static fn isFosterParentTarget(tag: HtmlTag): bool {
        return tag == HtmlTag.Table || tag == HtmlTag.Tbody || tag == HtmlTag.Tfoot || tag == HtmlTag.Thead || tag == HtmlTag.Tr;
    }

    fn currentAppropriatePlace(*_): NodeId {
        if (_.foster_parenting) {
            let foster = true;
            if (_.open_elements_len > 0) {
                const cur = _.currentNode();
                if (cur != NULL_NODE && @as(usize, cur) < _.doc.nodes.items.len) {
                    const cur_tag = HtmlTag.fromStr(_.doc.nodes.items[@as(usize, cur)].tag_name);
                    if (!TreeBuilder.isFosterParentTarget(cur_tag)) {
                        foster = false;
                    }
                }
            }
            if (foster) {
                let i = _.open_elements_len;
                while (i > 0) {
                    i -= 1;
                    const sid = _.open_elements[i];
                    if (sid != NULL_NODE && @as(usize, sid) < _.doc.nodes.items.len) {
                        if (HtmlTag.fromStr(_.doc.nodes.items[@as(usize, sid)].tag_name) == HtmlTag.Table) {
                            const table_parent = _.doc.nodes.items[@as(usize, sid)].parent;
                            if (table_parent != NULL_NODE) {
                                return table_parent;
                            }
                            if (i > 0) {
                                return _.open_elements[i - 1];
                            }
                        }
                    }
                }
            }
        }
        if (_.open_elements_len > 0) {
            return _.currentNode();
        }
        if (_.doc.root_element != NULL_NODE) {
            return _.doc.root_element;
        }
        return NULL_NODE;
    }

    fn fosterParentInsert(*_, child_id: NodeId) {
        if (_.open_elements_len > 0) {
            const cur = _.currentNode();
            if (cur != NULL_NODE && @as(usize, cur) < _.doc.nodes.items.len) {
                const cur_tag = HtmlTag.fromStr(_.doc.nodes.items[@as(usize, cur)].tag_name);
                if (!TreeBuilder.isFosterParentTarget(cur_tag)) {
                    _.doc.appendChild(cur, child_id);
                    return;
                }
            }
        }
        let i = _.open_elements_len;
        while (i > 0) {
            i -= 1;
            const sid = _.open_elements[i];
            if (sid != NULL_NODE && @as(usize, sid) < _.doc.nodes.items.len) {
                if (HtmlTag.fromStr(_.doc.nodes.items[@as(usize, sid)].tag_name) == HtmlTag.Table) {
                    const table_parent = _.doc.nodes.items[@as(usize, sid)].parent;
                    if (table_parent != NULL_NODE) {
                        _.doc.insertBefore(table_parent, child_id, sid);
                        return;
                    }
                    if (i > 0) {
                        _.doc.appendChild(_.open_elements[i - 1], child_id);
                        return;
                    }
                }
            }
        }
        if (_.open_elements_len > 0) {
            _.doc.appendChild(_.currentNode(), child_id);
        } else if (_.doc.root_element != NULL_NODE) {
            _.doc.appendChild(_.doc.root_element, child_id);
        }
    }

    static fn decodeAttrValue(doc: *Document, raw: []const u8): []const u8 {
        if (std.mem.indexOfScalar(u8, raw, '&') == null) return raw;
        let buf = OwnedBytes.init(doc.allocator);
        let pos: usize = 0;
        while (pos < raw.len) {
            if (raw[pos] == '&') {
                if (ent := decodeEntity(raw[pos..], true)) {
                    let eb: [8]u8 = [0; 8];
                    const written = ent.toUtf8(eb[0..8]);
                    buf.appendSlice(eb[0..written]) catch return raw;
                    pos += ent.bytes_consumed;
                    continue;
                }
            }
            buf.appendByte(raw[pos]) catch return raw;
            pos += 1;
        }
        return doc.allocString(buf.asSlice()) catch raw;
    }

    static fn adjustSvgAttrName(name: []const u8): []const u8 {
        if (std.mem.eql(u8, name, "refx")) return "refX";
        if (std.mem.eql(u8, name, "refy")) return "refY";
        if (std.mem.eql(u8, name, "viewbox")) return "viewBox";
        if (std.mem.eql(u8, name, "attributename")) return "attributeName";
        if (std.mem.eql(u8, name, "attributetype")) return "attributeType";
        if (std.mem.eql(u8, name, "basefrequency")) return "baseFrequency";
        if (std.mem.eql(u8, name, "calcmode")) return "calcMode";
        if (std.mem.eql(u8, name, "clippathunits")) return "clipPathUnits";
        if (std.mem.eql(u8, name, "diffuseconstant")) return "diffuseConstant";
        if (std.mem.eql(u8, name, "edgemode")) return "edgeMode";
        if (std.mem.eql(u8, name, "filterunits")) return "filterUnits";
        if (std.mem.eql(u8, name, "glyphref")) return "glyphRef";
        if (std.mem.eql(u8, name, "gradienttransform")) return "gradientTransform";
        if (std.mem.eql(u8, name, "gradientunits")) return "gradientUnits";
        if (std.mem.eql(u8, name, "kernelmatrix")) return "kernelMatrix";
        if (std.mem.eql(u8, name, "kernelunitlength")) return "kernelUnitLength";
        if (std.mem.eql(u8, name, "keypoints")) return "keyPoints";
        if (std.mem.eql(u8, name, "keysplines")) return "keySplines";
        if (std.mem.eql(u8, name, "keytimes")) return "keyTimes";
        if (std.mem.eql(u8, name, "lengthadjust")) return "lengthAdjust";
        if (std.mem.eql(u8, name, "limitingconeangle")) return "limitingConeAngle";
        if (std.mem.eql(u8, name, "markerheight")) return "markerHeight";
        if (std.mem.eql(u8, name, "markerunits")) return "markerUnits";
        if (std.mem.eql(u8, name, "markerwidth")) return "markerWidth";
        if (std.mem.eql(u8, name, "maskcontentunits")) return "maskContentUnits";
        if (std.mem.eql(u8, name, "maskunits")) return "maskUnits";
        if (std.mem.eql(u8, name, "numoctaves")) return "numOctaves";
        if (std.mem.eql(u8, name, "pathlength")) return "pathLength";
        if (std.mem.eql(u8, name, "patterncontentunits")) return "patternContentUnits";
        if (std.mem.eql(u8, name, "patterntransform")) return "patternTransform";
        if (std.mem.eql(u8, name, "patternunits")) return "patternUnits";
        if (std.mem.eql(u8, name, "pointsatx")) return "pointsAtX";
        if (std.mem.eql(u8, name, "pointsaty")) return "pointsAtY";
        if (std.mem.eql(u8, name, "pointsatz")) return "pointsAtZ";
        if (std.mem.eql(u8, name, "preservealpha")) return "preserveAlpha";
        if (std.mem.eql(u8, name, "preserveaspectratio")) return "preserveAspectRatio";
        if (std.mem.eql(u8, name, "primitiveunits")) return "primitiveUnits";
        if (std.mem.eql(u8, name, "repeatcount")) return "repeatCount";
        if (std.mem.eql(u8, name, "repeatdur")) return "repeatDur";
        if (std.mem.eql(u8, name, "requiredextensions")) return "requiredExtensions";
        if (std.mem.eql(u8, name, "requiredfeatures")) return "requiredFeatures";
        if (std.mem.eql(u8, name, "specularconstant")) return "specularConstant";
        if (std.mem.eql(u8, name, "specularexponent")) return "specularExponent";
        if (std.mem.eql(u8, name, "spreadmethod")) return "spreadMethod";
        if (std.mem.eql(u8, name, "startoffset")) return "startOffset";
        if (std.mem.eql(u8, name, "stddeviation")) return "stdDeviation";
        if (std.mem.eql(u8, name, "stitchtiles")) return "stitchTiles";
        if (std.mem.eql(u8, name, "surfacescale")) return "surfaceScale";
        if (std.mem.eql(u8, name, "systemlanguage")) return "systemLanguage";
        if (std.mem.eql(u8, name, "tablevalues")) return "tableValues";
        if (std.mem.eql(u8, name, "targetx")) return "targetX";
        if (std.mem.eql(u8, name, "targety")) return "targetY";
        if (std.mem.eql(u8, name, "textlength")) return "textLength";
        if (std.mem.eql(u8, name, "xchannelselector")) return "xChannelSelector";
        if (std.mem.eql(u8, name, "ychannelselector")) return "yChannelSelector";
        if (std.mem.eql(u8, name, "zoomandpan")) return "zoomAndPan";
        return name;
    }

    static fn adjustSvgTagName(name: []const u8): []const u8 {
        if (std.ascii.eqlIgnoreCase(name, "altglyph")) return "altGlyph";
        if (std.ascii.eqlIgnoreCase(name, "altglyphdef")) return "altGlyphDef";
        if (std.ascii.eqlIgnoreCase(name, "altglyphitem")) return "altGlyphItem";
        if (std.ascii.eqlIgnoreCase(name, "animatecolor")) return "animateColor";
        if (std.ascii.eqlIgnoreCase(name, "animatemotion")) return "animateMotion";
        if (std.ascii.eqlIgnoreCase(name, "animatetransform")) return "animateTransform";
        if (std.ascii.eqlIgnoreCase(name, "clippath")) return "clipPath";
        if (std.ascii.eqlIgnoreCase(name, "feblend")) return "feBlend";
        if (std.ascii.eqlIgnoreCase(name, "fecolormatrix")) return "feColorMatrix";
        if (std.ascii.eqlIgnoreCase(name, "fecomponenttransfer")) return "feComponentTransfer";
        if (std.ascii.eqlIgnoreCase(name, "fecomposite")) return "feComposite";
        if (std.ascii.eqlIgnoreCase(name, "feconvolvematrix")) return "feConvolveMatrix";
        if (std.ascii.eqlIgnoreCase(name, "fediffuselighting")) return "feDiffuseLighting";
        if (std.ascii.eqlIgnoreCase(name, "fedisplacementmap")) return "feDisplacementMap";
        if (std.ascii.eqlIgnoreCase(name, "fedistantlight")) return "feDistantLight";
        if (std.ascii.eqlIgnoreCase(name, "fedropshadow")) return "feDropShadow";
        if (std.ascii.eqlIgnoreCase(name, "feflood")) return "feFlood";
        if (std.ascii.eqlIgnoreCase(name, "fefunca")) return "feFuncA";
        if (std.ascii.eqlIgnoreCase(name, "fefuncb")) return "feFuncB";
        if (std.ascii.eqlIgnoreCase(name, "fefuncg")) return "feFuncG";
        if (std.ascii.eqlIgnoreCase(name, "fefuncr")) return "feFuncR";
        if (std.ascii.eqlIgnoreCase(name, "fegaussianblur")) return "feGaussianBlur";
        if (std.ascii.eqlIgnoreCase(name, "feimage")) return "feImage";
        if (std.ascii.eqlIgnoreCase(name, "femerge")) return "feMerge";
        if (std.ascii.eqlIgnoreCase(name, "femergenode")) return "feMergeNode";
        if (std.ascii.eqlIgnoreCase(name, "femorphology")) return "feMorphology";
        if (std.ascii.eqlIgnoreCase(name, "feoffset")) return "feOffset";
        if (std.ascii.eqlIgnoreCase(name, "fepointlight")) return "fePointLight";
        if (std.ascii.eqlIgnoreCase(name, "fespecularlighting")) return "feSpecularLighting";
        if (std.ascii.eqlIgnoreCase(name, "fespotlight")) return "feSpotLight";
        if (std.ascii.eqlIgnoreCase(name, "fetile")) return "feTile";
        if (std.ascii.eqlIgnoreCase(name, "feturbulence")) return "feTurbulence";
        if (std.ascii.eqlIgnoreCase(name, "foreignobject")) return "foreignObject";
        if (std.ascii.eqlIgnoreCase(name, "glyphref")) return "glyphRef";
        if (std.ascii.eqlIgnoreCase(name, "lineargradient")) return "linearGradient";
        if (std.ascii.eqlIgnoreCase(name, "radialgradient")) return "radialGradient";
        if (std.ascii.eqlIgnoreCase(name, "textpath")) return "textPath";
        return name;
    }

    fn isInSvgContext(*_): bool {
        let idx: usize = _.open_elements_len;
        while (idx > 0) {
            idx -= 1;
            const el = _.open_elements[idx];
            const tn = _.doc.getTagName(el);
            if (std.ascii.eqlIgnoreCase(tn, "svg")) return true;
            if (std.ascii.eqlIgnoreCase(tn, "foreignobject") || std.ascii.eqlIgnoreCase(tn, "desc") || std.ascii.eqlIgnoreCase(tn, "title")) return false;
        }
        return false;
    }

    fn notifyBeforeInsertElement(*_, parent_id: NodeId, elem_id: NodeId) {
        if (h := _.hooks) {
            if (cb := h.on_before_insert_element) {
                cb(h.userdata, _.doc, parent_id, elem_id);
            }
        }
    }

    fn notifyNodeInserted(*_, parent_id: NodeId, child_id: NodeId, prev_sib_id: NodeId) {
        if (h := _.hooks) {
            if (cb := h.on_node_inserted) {
                cb(h.userdata, _.doc, parent_id, child_id, prev_sib_id);
            }
        }
    }

    fn notifyScriptEnd(*_, script_id: NodeId) {
        if (h := _.hooks) {
            if (cb := h.on_script_end) {
                cb(h.userdata, _.doc, script_id);
            }
        }
    }

    fn insertElement(*_, tag_tok: *const TagToken): NodeId {
        const in_svg_ctx = _.isInSvgContext();
        const is_svg = std.ascii.eqlIgnoreCase(tag_tok.name, "svg") || in_svg_ctx;
        const elem_name = if (in_svg_ctx) TreeBuilder.adjustSvgTagName(tag_tok.name) else tag_tok.name;
        const nid = _.doc.createElement(elem_name) catch NULL_NODE;
        if (nid == NULL_NODE) return NULL_NODE;
        _.doc.nodes.items[@as(usize, nid)].source_line = tag_tok.start_line;
        if (!is_svg && _.form_element != NULL_NODE && !_.isTagInStack(HtmlTag.Template)) {
            const t = tag_tok.tag;
            if (t == HtmlTag.Button || t == HtmlTag.Fieldset || t == HtmlTag.Input ||
                t == HtmlTag.Object || t == HtmlTag.Output || t == HtmlTag.Select ||
                t == HtmlTag.Textarea || t == HtmlTag.Img)
            {
                _.doc.nodes.items[@as(usize, nid)].parser_form_owner = _.form_element;
            }
        }

        let i: usize = 0;
        while (i < tag_tok.attr_count) : (i += 1) {
            const decoded_val = TreeBuilder.decodeAttrValue(_.doc, tag_tok.attrs[i].value);
            const attr_name = if (is_svg) TreeBuilder.adjustSvgAttrName(tag_tok.attrs[i].name) else tag_tok.attrs[i].name;
            _.doc.setAttribute(nid, attr_name, decoded_val);
        }

        if (_.foster_parenting) {
            _.fosterParentInsert(nid);
        } else {
            const parent_id = _.currentAppropriatePlace();
            if (parent_id != NULL_NODE) {
                _.notifyBeforeInsertElement(parent_id, nid);
                const prev_sib = _.doc.nodes.items[@as(usize, parent_id)].last_child;
                _.doc.appendChild(parent_id, nid);
                _.notifyNodeInserted(parent_id, nid, prev_sib);
            }
        }

        _.pushElement(nid);
        return nid;
    }

    fn insertPhantomElement(*_, tag: HtmlTag): NodeId {
        const name = tag.nameStr();
        const nid = _.doc.createElement(name) catch NULL_NODE;
        if (nid == NULL_NODE) return NULL_NODE;

        const parent_id = _.currentAppropriatePlace();
        if (parent_id != NULL_NODE) {
            const prev_sib = _.doc.nodes.items[@as(usize, parent_id)].last_child;
            _.doc.appendChild(parent_id, nid);
            _.notifyNodeInserted(parent_id, nid, prev_sib);
        }
        _.pushElement(nid);
        return nid;
    }

    fn insertCharacter(*_, text: []const u8) {
        if (text.len == 0) return;
        if (!_.foster_parenting) {
            const parent_id = _.currentAppropriatePlace();
            if (parent_id != NULL_NODE) {
                const last_child = _.doc.nodes.items[@as(usize, parent_id)].last_child;
                if (last_child != NULL_NODE && _.doc.nodes.items[@as(usize, last_child)].node_type == NodeType.Text) {
                    const old_text = _.doc.nodes.items[@as(usize, last_child)].text_content;
                    const new_text = _.doc.concatString(old_text, text) catch return;
                    _.doc.nodes.items[@as(usize, last_child)].text_content = new_text;
                    return;
                }
            }
        }

        const text_dup = _.doc.allocString(text) catch text;
        const tid = _.doc.createTextNode(text_dup) catch NULL_NODE;
        if (tid == NULL_NODE) return;

        if (_.foster_parenting) {
            _.fosterParentInsert(tid);
        } else {
            const parent_id = _.currentAppropriatePlace();
            if (parent_id != NULL_NODE) {
                const prev_sib = _.doc.nodes.items[@as(usize, parent_id)].last_child;
                _.doc.appendChild(parent_id, tid);
                _.notifyNodeInserted(parent_id, tid, prev_sib);
            }
        }
    }

    fn insertComment(*_, comment: []const u8) {
        const cid = _.doc.createCommentNode(comment) catch NULL_NODE;
        if (cid == NULL_NODE) return;

        if (_.open_elements_len > 0) {
            const pid = _.currentNode();
            const prev_sib = _.doc.nodes.items[@as(usize, pid)].last_child;
            _.doc.appendChild(pid, cid);
            _.notifyNodeInserted(pid, cid, prev_sib);
        } else if (_.doc.root_element != NULL_NODE) {
            const pid = _.doc.root_element;
            const prev_sib = _.doc.nodes.items[@as(usize, pid)].last_child;
            _.doc.appendChild(pid, cid);
            _.notifyNodeInserted(pid, cid, prev_sib);
        } else {
            _.doc.leading_comments.append(_.doc.allocator, cid) catch {};
        }
    }

    fn insertProcessingInstruction(*_, target: []const u8, data: []const u8) {
        if (std.mem.eql(u8, target, "xml")) return;
        const pid = _.doc.createProcessingInstructionNode(target, data) catch NULL_NODE;
        if (pid == NULL_NODE) return;

        if (_.open_elements_len > 0) {
            _.doc.appendChild(_.currentNode(), pid);
        } else if (_.doc.root_element != NULL_NODE) {
            _.doc.appendChild(_.doc.root_element, pid);
        } else {
            _.doc.leading_comments.append(_.doc.allocator, pid) catch {};
        }
    }

    // Adoption Agency Algorithm (W3C HTML5 § 13.2.6.4.7)

    fn adoptionAgencyAlgorithm(*_, subject: HtmlTag) {
        // 1. If current node is subject and not in active_formatting, pop and return
        if (_.open_elements_len > 0 && _.currentTag() == subject) {
            if (!_.isInActiveFormatting(_.currentNode())) {
                _.popElement();
                return;
            }
        }

        // 2. Loop up to 8 times
        let outer_loop: usize = 0;
        while (outer_loop < 8) : (outer_loop += 1) {
            // 5. Find formatting element in active_formatting matching subject
            let fmt_idx: usize = 0;
            let found_fmt = false;
            if (_.active_formatting_len > 0) {
                let i = _.active_formatting_len;
                while (i > 0) {
                    i -= 1;
                    if (_.active_formatting[i].is_marker) break;
                    if (_.active_formatting[i].tag == subject) {
                        fmt_idx = i;
                        found_fmt = true;
                        break;
                    }
                }
            }
            if (!found_fmt) {
                _.popUntil(subject);
                return;
            }

            const fmt_entry = _.active_formatting[fmt_idx];
            const fmt_elem = fmt_entry.node_id;

            // 6. Find fmt_elem in open_elements
            let stack_idx: usize = 0;
            let found_in_stack = false;
            if (_.open_elements_len > 0) {
                let si = _.open_elements_len;
                while (si > 0) {
                    si -= 1;
                    if (_.open_elements[si] == fmt_elem) {
                        stack_idx = si;
                        found_in_stack = true;
                        break;
                    }
                }
            }
            if (!found_in_stack) {
                _.removeActiveFormattingAt(fmt_idx);
                return;
            }

            // 7. Check if fmt_elem is in default scope
            if (!_.isElementInDefaultScope(fmt_elem)) {
                return;
            }

            // 9. Find furthest_block: first special tag in open_elements above fmt_elem
            let furthest_block: NodeId = NULL_NODE;
            let furthest_idx: usize = 0;
            let fi = stack_idx + 1;
            while (fi < _.open_elements_len) : (fi += 1) {
                const sid = _.open_elements[fi];
                if (sid != NULL_NODE && @as(usize, sid) < _.doc.nodes.items.len) {
                    const stag = HtmlTag.fromStr(_.doc.nodes.items[@as(usize, sid)].tag_name);
                    if (stag.isSpecial()) {
                        furthest_block = sid;
                        furthest_idx = fi;
                        break;
                    }
                }
            }

            if (furthest_block == NULL_NODE) {
                // 10. No furthest block: truncate open_elements to stack_idx, remove from formatting
                _.open_elements_len = stack_idx;
                _.removeActiveFormattingAt(fmt_idx);
                return;
            }

            // 11. common_ancestor is open_elements[stack_idx - 1]
            const common_ancestor = if (stack_idx > 0) _.open_elements[stack_idx - 1] else NULL_NODE;

            // 12 & 13. Step backward from furthest_block to fmt_elem
            let node_idx = furthest_idx;
            let last_node = furthest_block;
            let inner_counter: usize = 0;

            while (true) {
                inner_counter += 1;
                node_idx -= 1;
                const node = _.open_elements[node_idx];
                if (node == fmt_elem) break;

                if (inner_counter > 3) {
                    _.removeElementFromActiveFormatting(node);
                    _.removeElementFromStackAt(node_idx);
                    continue;
                }

                const af_pos = _.findInActiveFormatting(node);
                if (af_pos == null) {
                    _.removeElementFromStackAt(node_idx);
                    continue;
                }

                // Clone node
                const cloned_node = _.doc.cloneElementNode(node) catch node;
                _.open_elements[node_idx] = cloned_node;
                _.active_formatting[af_pos.?].node_id = cloned_node;

                // Reparent last_node into cloned_node
                _.doc.removeChild(last_node);
                _.doc.appendChild(cloned_node, last_node);
                last_node = cloned_node;
            }

            // 14. Insert last_node into common_ancestor
            _.doc.removeChild(last_node);
            if (common_ancestor != NULL_NODE) {
                _.doc.appendChild(common_ancestor, last_node);
            }

            // 15. Create new element for fmt_elem
            const new_element = _.doc.cloneElementNode(fmt_elem) catch fmt_elem;

            // 16. Move children of furthest_block to new_element
            _.doc.reparentChildren(furthest_block, new_element);

            // 17. Append new_element into furthest_block
            _.doc.appendChild(furthest_block, new_element);

            // 18. Update active_formatting
            _.active_formatting[fmt_idx].node_id = new_element;

            // 19. Remove old fmt_elem from open_elements
            _.removeElementFromStack(fmt_elem);
            _.insertElementIntoStackAfter(furthest_block, new_element);
        }
    }

    // Table Context Helpers

    fn clearStackToTableContext(*_) {
        while (_.open_elements_len > 0) {
            const t = _.currentTag();
            if (t == HtmlTag.Table || t == HtmlTag.Template || t == HtmlTag.Html) {
                break;
            }
            _.popElement();
        }
    }

    fn clearStackToTableBodyContext(*_) {
        while (_.open_elements_len > 0) {
            const t = _.currentTag();
            if (t.isTableBodyContext() || t == HtmlTag.Template || t == HtmlTag.Html) {
                break;
            }
            _.popElement();
        }
    }

    fn clearStackToTableRowContext(*_) {
        while (_.open_elements_len > 0) {
            const t = _.currentTag();
            if (t.isTableRowContext() || t == HtmlTag.Template || t == HtmlTag.Html) {
                break;
            }
            _.popElement();
        }
    }

    fn closeCell(*_) {
        _.generateImpliedEndTags(HtmlTag.Unknown);
        const t = _.currentTag();
        if (t == HtmlTag.Td || t == HtmlTag.Th) {
            _.popElement();
        }
        _.clearActiveFormattingToMarker();
        _.mode = InsertionMode.InRow;
    }

    static fn isForeignBreakoutTag(name: []const u8): bool {
        return std.ascii.eqlIgnoreCase(name, "b") ||
            std.ascii.eqlIgnoreCase(name, "big") ||
            std.ascii.eqlIgnoreCase(name, "blockquote") ||
            std.ascii.eqlIgnoreCase(name, "body") ||
            std.ascii.eqlIgnoreCase(name, "br") ||
            std.ascii.eqlIgnoreCase(name, "center") ||
            std.ascii.eqlIgnoreCase(name, "code") ||
            std.ascii.eqlIgnoreCase(name, "dd") ||
            std.ascii.eqlIgnoreCase(name, "div") ||
            std.ascii.eqlIgnoreCase(name, "dl") ||
            std.ascii.eqlIgnoreCase(name, "dt") ||
            std.ascii.eqlIgnoreCase(name, "em") ||
            std.ascii.eqlIgnoreCase(name, "embed") ||
            std.ascii.eqlIgnoreCase(name, "h1") ||
            std.ascii.eqlIgnoreCase(name, "h2") ||
            std.ascii.eqlIgnoreCase(name, "h3") ||
            std.ascii.eqlIgnoreCase(name, "h4") ||
            std.ascii.eqlIgnoreCase(name, "h5") ||
            std.ascii.eqlIgnoreCase(name, "h6") ||
            std.ascii.eqlIgnoreCase(name, "head") ||
            std.ascii.eqlIgnoreCase(name, "hr") ||
            std.ascii.eqlIgnoreCase(name, "i") ||
            std.ascii.eqlIgnoreCase(name, "img") ||
            std.ascii.eqlIgnoreCase(name, "li") ||
            std.ascii.eqlIgnoreCase(name, "listing") ||
            std.ascii.eqlIgnoreCase(name, "menu") ||
            std.ascii.eqlIgnoreCase(name, "meta") ||
            std.ascii.eqlIgnoreCase(name, "nobr") ||
            std.ascii.eqlIgnoreCase(name, "ol") ||
            std.ascii.eqlIgnoreCase(name, "p") ||
            std.ascii.eqlIgnoreCase(name, "pre") ||
            std.ascii.eqlIgnoreCase(name, "ruby") ||
            std.ascii.eqlIgnoreCase(name, "s") ||
            std.ascii.eqlIgnoreCase(name, "small") ||
            std.ascii.eqlIgnoreCase(name, "span") ||
            std.ascii.eqlIgnoreCase(name, "strong") ||
            std.ascii.eqlIgnoreCase(name, "sub") ||
            std.ascii.eqlIgnoreCase(name, "sup") ||
            std.ascii.eqlIgnoreCase(name, "table") ||
            std.ascii.eqlIgnoreCase(name, "tt") ||
            std.ascii.eqlIgnoreCase(name, "u") ||
            std.ascii.eqlIgnoreCase(name, "ul") ||
            std.ascii.eqlIgnoreCase(name, "var");
    }

    static fn isForeignFontBreakout(tag_tok: *const TagToken): bool {
        if (!std.ascii.eqlIgnoreCase(tag_tok.name, "font")) return false;
        let i: usize = 0;
        while (i < tag_tok.attr_count) : (i += 1) {
            const an = tag_tok.attrs[i].name;
            if (std.ascii.eqlIgnoreCase(an, "color") ||
                std.ascii.eqlIgnoreCase(an, "face") ||
                std.ascii.eqlIgnoreCase(an, "size"))
            {
                return true;
            }
        }
        return false;
    }

    static fn isSvgHtmlIntegrationPoint(name: []const u8): bool {
        return std.ascii.eqlIgnoreCase(name, "foreignobject") ||
            std.ascii.eqlIgnoreCase(name, "desc") ||
            std.ascii.eqlIgnoreCase(name, "title");
    }

    static fn isMathTextIntegrationPoint(name: []const u8): bool {
        return std.ascii.eqlIgnoreCase(name, "mi") ||
            std.ascii.eqlIgnoreCase(name, "mo") ||
            std.ascii.eqlIgnoreCase(name, "mn") ||
            std.ascii.eqlIgnoreCase(name, "ms") ||
            std.ascii.eqlIgnoreCase(name, "mtext");
    }

    fn fragmentInitialMode(*_): InsertionMode {
        const t = _.context_tag;
        if (t == HtmlTag.Td || t == HtmlTag.Th) {
            return InsertionMode.InBody;
        } else if (t == HtmlTag.Caption) {
            return InsertionMode.InCaption;
        } else if (t == HtmlTag.Tr) {
            return InsertionMode.InRow;
        } else if (t == HtmlTag.Tbody || t == HtmlTag.Tfoot || t == HtmlTag.Thead) {
            return InsertionMode.InTableBody;
        } else if (t == HtmlTag.Colgroup) {
            return InsertionMode.InColumnGroup;
        } else if (t == HtmlTag.Table) {
            return InsertionMode.InTable;
        } else if (t == HtmlTag.Head) {
            return InsertionMode.InHead;
        } else if (t == HtmlTag.Html) {
            return InsertionMode.BeforeHead;
        } else if (t == HtmlTag.Frameset) {
            return InsertionMode.InFrameset;
        }
        return InsertionMode.InBody;
    }

    fn setupFragment(*_, context_tag: []const u8, context_is_svg: bool, context_is_math: bool): NextTokenizerState {
        _.is_fragment = true;
        _.context_name = context_tag;
        _.context_tag = HtmlTag.fromStr(context_tag);
        _.context_is_svg = context_is_svg;
        _.context_is_math = context_is_math;

        const root_id = _.insertPhantomElement(HtmlTag.Html);
        _.doc.root_element = root_id;

        if (context_is_svg) {
            if (!TreeBuilder.isSvgHtmlIntegrationPoint(context_tag)) {
                _.in_foreign_fragment = true;
            }
            _.mode = InsertionMode.InBody;
            return NextTokenizerState.Data;
        }
        if (context_is_math) {
            if (!TreeBuilder.isMathTextIntegrationPoint(context_tag)) {
                _.in_foreign_fragment = true;
            }
            _.mode = InsertionMode.InBody;
            return NextTokenizerState.Data;
        }

        _.mode = _.fragmentInitialMode();
        if (std.ascii.eqlIgnoreCase(context_tag, "title") || std.ascii.eqlIgnoreCase(context_tag, "textarea")) {
            return NextTokenizerState.RcData;
        }
        if (std.ascii.eqlIgnoreCase(context_tag, "style") ||
            std.ascii.eqlIgnoreCase(context_tag, "xmp") ||
            std.ascii.eqlIgnoreCase(context_tag, "iframe") ||
            std.ascii.eqlIgnoreCase(context_tag, "noembed") ||
            std.ascii.eqlIgnoreCase(context_tag, "noframes") ||
            std.ascii.eqlIgnoreCase(context_tag, "noscript"))
        {
            return NextTokenizerState.RawText;
        }
        if (std.ascii.eqlIgnoreCase(context_tag, "script")) {
            return NextTokenizerState.ScriptData;
        }
        if (std.ascii.eqlIgnoreCase(context_tag, "plaintext")) {
            return NextTokenizerState.PlainText;
        }
        return NextTokenizerState.Data;
    }

    fn resetInsertionMode(*_) {
        let i = _.open_elements_len;
        while (i > 0) {
            i -= 1;
            if (_.is_fragment && i == 0) {
                _.mode = _.fragmentInitialMode();
                return;
            }
            const nid = _.open_elements[i];
            if (nid == NULL_NODE || @as(usize, nid) >= _.doc.nodes.items.len) continue;
            const t = HtmlTag.fromStr(_.doc.nodes.items[@as(usize, nid)].tag_name);

            if (t == HtmlTag.Td || t == HtmlTag.Th) {
                _.mode = InsertionMode.InCell;
                return;
            } else if (t == HtmlTag.Tr) {
                _.mode = InsertionMode.InRow;
                return;
            } else if (t.isTableBodyContext()) {
                _.mode = InsertionMode.InTableBody;
                return;
            } else if (t == HtmlTag.Caption) {
                _.mode = InsertionMode.InCaption;
                return;
            } else if (t == HtmlTag.Colgroup) {
                _.mode = InsertionMode.InColumnGroup;
                return;
            } else if (t == HtmlTag.Table) {
                _.mode = InsertionMode.InTable;
                return;
            } else if (t == HtmlTag.Head) {
                _.mode = InsertionMode.InHead;
                return;
            } else if (t == HtmlTag.Body) {
                _.mode = InsertionMode.InBody;
                return;
            } else if (t == HtmlTag.Frameset) {
                _.mode = InsertionMode.InFrameset;
                return;
            }
        }
        _.mode = InsertionMode.InBody;
    }

    static fn isAllWhitespace(s: []const u8): bool {
        let i: usize = 0;
        while (i < s.len) : (i += 1) {
            const c = s[i];
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n' && c != 0x0c) {
                return false;
            }
        }
        return true;
    }

    // Token Dispatcher

    fn processForeignFragment(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Characters => |text| {
                _.insertCharacter(text);
                return NextTokenizerState.Data;
            },
            .Comment => |comment| {
                _.insertComment(comment);
                return NextTokenizerState.Data;
            },
            .Tag => |*tag_tok| {
                if (tag_tok.kind == TagKind.Start) {
                    if (TreeBuilder.isForeignBreakoutTag(tag_tok.name) || TreeBuilder.isForeignFontBreakout(tag_tok)) {
                        while (_.open_elements_len > 1) {
                            * = _.popElement();
                        }
                        _.in_foreign_fragment = false;
                        const res = _.processInBody(tok);
                        if (_.open_elements_len <= 1) {
                            _.in_foreign_fragment = true;
                        }
                        return res;
                    }
                    const elem_name = if (_.context_is_svg) TreeBuilder.adjustSvgTagName(tag_tok.name) else tag_tok.name;
                    const nid = _.doc.createElement(elem_name) catch NULL_NODE;
                    if (nid != NULL_NODE) {
                        _.doc.nodes.items[@as(usize, nid)].source_line = tag_tok.start_line;
                        if (_.context_is_svg) {
                            _.doc.nodes.items[@as(usize, nid)].namespace = "http://www.w3.org/2000/svg";
                        } else if (_.context_is_math) {
                            _.doc.nodes.items[@as(usize, nid)].namespace = "http://www.w3.org/1998/Math/MathML";
                        }
                        let ai: usize = 0;
                        while (ai < tag_tok.attr_count) : (ai += 1) {
                            const decoded_val = TreeBuilder.decodeAttrValue(_.doc, tag_tok.attrs[ai].value);
                            const attr_name = if (_.context_is_svg) TreeBuilder.adjustSvgAttrName(tag_tok.attrs[ai].name) else tag_tok.attrs[ai].name;
                            _.doc.setAttribute(nid, attr_name, decoded_val);
                        }
                        const parent_id = _.currentAppropriatePlace();
                        if (parent_id != NULL_NODE) {
                            _.doc.appendChild(parent_id, nid);
                        }
                        if (!tag_tok.self_closing) {
                            _.pushElement(nid);
                        }
                    }
                    return NextTokenizerState.Data;
                } else {
                    if (std.ascii.eqlIgnoreCase(tag_tok.name, "p") || std.ascii.eqlIgnoreCase(tag_tok.name, "br")) {
                        while (_.open_elements_len > 1) {
                            * = _.popElement();
                        }
                        _.in_foreign_fragment = false;
                        const res = _.processInBody(tok);
                        if (_.open_elements_len <= 1) {
                            _.in_foreign_fragment = true;
                        }
                        return res;
                    }
                    // End tag in foreign fragment: pop matching open element above fragment root (index 0)
                    let idx = _.open_elements_len;
                    while (idx > 1) {
                        idx -= 1;
                        const nid = _.open_elements[idx];
                        if (nid != NULL_NODE && @as(usize, nid) < _.doc.nodes.items.len) {
                            if (std.ascii.eqlIgnoreCase(_.doc.nodes.items[@as(usize, nid)].tag_name, tag_tok.name)) {
                                _.open_elements_len = idx;
                                break;
                            }
                        }
                    }
                    return NextTokenizerState.Data;
                }
            },
            * => {
                return NextTokenizerState.Data;
            },
        }
    }

    fn processToken(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .ProcessingInstruction => |pi| {
                _.insertProcessingInstruction(pi.target, pi.data);
                return NextTokenizerState.Data;
            },
            * => {},
        }
        if (_.in_foreign_fragment) {
            return _.processForeignFragment(tok);
        }
        const res = switch (_.mode) {
            .Initial => _.processInitial(tok),
            .BeforeHtml => _.processBeforeHtml(tok),
            .BeforeHead => _.processBeforeHead(tok),
            .InHead => _.processInHead(tok),
            .AfterHead => _.processAfterHead(tok),
            .InBody => _.processInBody(tok),
            .Text => _.processText(tok),
            .InTable => _.processInTable(tok),
            .InCaption => _.processInCaption(tok),
            .InTableBody => _.processInTableBody(tok),
            .InColumnGroup => _.processInColumnGroup(tok),
            .InRow => _.processInRow(tok),
            .InCell => _.processInCell(tok),
            .AfterBody => _.processAfterBody(tok),
            .InFrameset => _.processInFrameset(tok),
            .AfterAfterBody => _.processAfterAfterBody(tok),
            * => _.processInBody(tok),
        };
        if (_.is_fragment && _.open_elements_len <= 1 && !_.in_foreign_fragment) {
            if ((_.context_is_svg && !TreeBuilder.isSvgHtmlIntegrationPoint(_.context_name)) ||
                (_.context_is_math && !TreeBuilder.isMathTextIntegrationPoint(_.context_name)))
            {
                _.in_foreign_fragment = true;
            }
        }
        return res;
    }

    fn processInitial(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Characters => |text| {
                if (TreeBuilder.isAllWhitespace(text)) {
                    return NextTokenizerState.Data;
                }
            },
            .Comment => |comment| {
                _.insertComment(comment);
                return NextTokenizerState.Data;
            },
            .Doctype => |dt| {
                _.doc.has_doctype = true;
                if (dt.name.len > 0) {
                    let dn_buf = OwnedBytes.init(_.doc.allocator);
                    let dn_ok = true;
                    dn_buf.reserve(dt.name.len) catch { dn_ok = false; };
                    if (dn_ok) {
                        let di: usize = 0;
                        while (di < dt.name.len) : (di += 1) {
                            dn_buf.appendByte(std.ascii.toLower(dt.name[di])) catch {
                                dn_ok = false;
                                break;
                            };
                        }
                    }
                    if (dn_ok) {
                        if (owned_dn := dn_buf.toOwnedSlice() catch null) {
                            _.doc.doctype_name = owned_dn;
                        } else {
                            _.doc.doctype_name = _.doc.allocString(dt.name) catch "";
                        }
                    } else {
                        _.doc.doctype_name = _.doc.allocString(dt.name) catch "";
                    }
                } else {
                    _.doc.doctype_name = "";
                }
                if (pub_id := dt.public_id) {
                    _.doc.doctype_public_id = _.doc.allocString(pub_id) catch "";
                } else {
                    _.doc.doctype_public_id = "";
                }
                if (sys_id := dt.system_id) {
                    _.doc.doctype_system_id = _.doc.allocString(sys_id) catch "";
                } else {
                    _.doc.doctype_system_id = "";
                }
                _.doc.in_quirks_mode = dt.force_quirks || !std.ascii.eqlIgnoreCase(dt.name, "html");
                _.mode = InsertionMode.BeforeHtml;
                return NextTokenizerState.Data;
            },
            * => {},
        }
        _.doc.in_quirks_mode = true;
        _.mode = InsertionMode.BeforeHtml;
        return _.processBeforeHtml(tok);
    }

    fn processBeforeHtml(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Characters => |text| {
                if (TreeBuilder.isAllWhitespace(text)) {
                    return NextTokenizerState.Data;
                }
            },
            .Comment => |comment| {
                _.insertComment(comment);
                return NextTokenizerState.Data;
            },
            .Tag => |*tag_tok| {
                if (tag_tok.kind == TagKind.Start && tag_tok.tag == HtmlTag.Html) {
                    const html_id = _.insertElement(tag_tok);
                    _.doc.root_element = html_id;
                    _.mode = InsertionMode.BeforeHead;
                    return NextTokenizerState.Data;
                }
            },
            * => {},
        }
        const html_id = _.insertPhantomElement(HtmlTag.Html);
        _.doc.root_element = html_id;
        _.mode = InsertionMode.BeforeHead;
        return _.processBeforeHead(tok);
    }

    fn processBeforeHead(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Characters => |text| {
                if (TreeBuilder.isAllWhitespace(text)) {
                    return NextTokenizerState.Data;
                }
            },
            .Comment => |comment| {
                _.insertComment(comment);
                return NextTokenizerState.Data;
            },
            .Tag => |*tag_tok| {
                if (tag_tok.kind == TagKind.Start && tag_tok.tag == HtmlTag.Head) {
                    _.head_element = _.insertElement(tag_tok);
                    _.mode = InsertionMode.InHead;
                    return NextTokenizerState.Data;
                }
            },
            * => {},
        }
        _.head_element = _.insertPhantomElement(HtmlTag.Head);
        _.mode = InsertionMode.InHead;
        return _.processInHead(tok);
    }

    fn processInHead(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Characters => |text| {
                let ws: usize = 0;
                while (ws < text.len) {
                    const c = text[ws];
                    if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == 0x0c) {
                        ws += 1;
                    } else {
                        break;
                    }
                }
                if (ws >= text.len) {
                    return NextTokenizerState.Data;
                }
                if (ws > 0) {
                    _.popElement();
                    _.mode = InsertionMode.AfterHead;
                    return _.processAfterHead(Token{ Characters: text[ws..] });
                }
            },
            .Comment => |comment| {
                _.insertComment(comment);
                return NextTokenizerState.Data;
            },
            .Tag => |*tag_tok| {
                if (tag_tok.kind == TagKind.Start) {
                    if (tag_tok.tag == HtmlTag.Title) {
                        * = _.insertElement(tag_tok);
                        if (tag_tok.self_closing && (_.is_xhtml || !(_.is_fragment && _.context_is_math))) {
                            * = _.popElement();
                            return NextTokenizerState.Data;
                        }
                        _.orig_mode = InsertionMode.InHead;
                        _.mode = InsertionMode.Text;
                        _.text_tokenizer_state = NextTokenizerState.RcData;
                        return NextTokenizerState.RcData;
                    } else if (tag_tok.tag == HtmlTag.Style) {
                        * = _.insertElement(tag_tok);
                        if (tag_tok.self_closing && (_.is_xhtml || !(_.is_fragment && _.context_is_math))) {
                            * = _.popElement();
                            return NextTokenizerState.Data;
                        }
                        _.orig_mode = InsertionMode.InHead;
                        _.mode = InsertionMode.Text;
                        _.text_tokenizer_state = NextTokenizerState.RawText;
                        return NextTokenizerState.RawText;
                    } else if (tag_tok.tag == HtmlTag.Script) {
                        * = _.insertElement(tag_tok);
                        if (tag_tok.self_closing && (_.is_xhtml || !(_.is_fragment && _.context_is_math))) {
                            * = _.popElement();
                            return NextTokenizerState.Data;
                        }
                        _.orig_mode = InsertionMode.InHead;
                        _.mode = InsertionMode.Text;
                        _.text_tokenizer_state = NextTokenizerState.ScriptData;
                        return NextTokenizerState.ScriptData;
                    } else if (tag_tok.tag == HtmlTag.Base ||
                               tag_tok.tag == HtmlTag.Link ||
                               tag_tok.tag == HtmlTag.Meta) {
                        const nid = _.insertElement(tag_tok);
                        _.popElement();
                        * = nid;
                        return NextTokenizerState.Data;
                    }
                } else {
                    if (tag_tok.tag == HtmlTag.Head) {
                        _.popElement();
                        _.mode = InsertionMode.AfterHead;
                        return NextTokenizerState.Data;
                    }
                }
            },
            .Eof => {
                if (_.is_fragment) {
                    return NextTokenizerState.Data;
                }
            },
            * => {},
        }
        _.popElement();
        _.mode = InsertionMode.AfterHead;
        return _.processAfterHead(tok);
    }

    fn processAfterHead(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Characters => |text| {
                let ws: usize = 0;
                while (ws < text.len) {
                    const c = text[ws];
                    if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == 0x0c) {
                        ws += 1;
                    } else {
                        break;
                    }
                }
                if (ws >= text.len) {
                    return NextTokenizerState.Data;
                }
                if (ws > 0) {
                    _.insertPhantomElement(HtmlTag.Body);
                    _.mode = InsertionMode.InBody;
                    return _.processInBody(Token{ Characters: text[ws..] });
                }
            },
            .Comment => |comment| {
                _.insertComment(comment);
                return NextTokenizerState.Data;
            },
            .Tag => |*tag_tok| {
                if (tag_tok.kind == TagKind.Start) {
                    if (tag_tok.tag == HtmlTag.Body) {
                        _.insertElement(tag_tok);
                        _.mode = InsertionMode.InBody;
                        return NextTokenizerState.Data;
                    } else if (tag_tok.tag == HtmlTag.Frameset) {
                        _.insertElement(tag_tok);
                        _.mode = InsertionMode.InFrameset;
                        return NextTokenizerState.Data;
                    } else if (tag_tok.tag == HtmlTag.Title) {
                        * = _.insertElement(tag_tok);
                        if (tag_tok.self_closing && (_.is_xhtml || !(_.is_fragment && _.context_is_math))) {
                            * = _.popElement();
                            return NextTokenizerState.Data;
                        }
                        _.orig_mode = InsertionMode.AfterHead;
                        _.mode = InsertionMode.Text;
                        _.text_tokenizer_state = NextTokenizerState.RcData;
                        return NextTokenizerState.RcData;
                    } else if (tag_tok.tag == HtmlTag.Style) {
                        * = _.insertElement(tag_tok);
                        if (tag_tok.self_closing && (_.is_xhtml || !(_.is_fragment && _.context_is_math))) {
                            * = _.popElement();
                            return NextTokenizerState.Data;
                        }
                        _.orig_mode = InsertionMode.AfterHead;
                        _.mode = InsertionMode.Text;
                        _.text_tokenizer_state = NextTokenizerState.RawText;
                        return NextTokenizerState.RawText;
                    } else if (tag_tok.tag == HtmlTag.Script) {
                        * = _.insertElement(tag_tok);
                        if (tag_tok.self_closing && (_.is_xhtml || !(_.is_fragment && _.context_is_math))) {
                            * = _.popElement();
                            return NextTokenizerState.Data;
                        }
                        _.orig_mode = InsertionMode.AfterHead;
                        _.mode = InsertionMode.Text;
                        _.text_tokenizer_state = NextTokenizerState.ScriptData;
                        return NextTokenizerState.ScriptData;
                    } else if (tag_tok.tag == HtmlTag.Base ||
                               tag_tok.tag == HtmlTag.Link ||
                               tag_tok.tag == HtmlTag.Meta) {
                        const nid = _.insertElement(tag_tok);
                        _.popElement();
                        * = nid;
                        return NextTokenizerState.Data;
                    }
                }
            },
            .Eof => {
                // In quirks mode without a body tag/content, skip synthesizing a
                // phantom <body> at EOF so head-only scripts that replace
                // documentElement before a body would exist do not inherit body
                // styles (quirks/tables-inherit-color-from-body-quirk-{006,007}).
                if (_.is_fragment || _.doc.in_quirks_mode) {
                    return NextTokenizerState.Data;
                }
            },
            * => {},
        }
        _.insertPhantomElement(HtmlTag.Body);
        _.mode = InsertionMode.InBody;
        return _.processInBody(tok);
    }

    fn processInBody(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Characters => |text| {
                let eff_text = text;
                if (_.ignore_leading_lf) {
                    _.ignore_leading_lf = false;
                    if (eff_text.len > 0 && eff_text[0] == '\n') {
                        if (eff_text.len == 1) return NextTokenizerState.Data;
                        eff_text = eff_text[1..];
                    }
                }
                _.reconstructActiveFormattingElements();
                _.insertCharacter(eff_text);
                for (c of eff_text) {
                    if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != 0x0C) {
                        _.frameset_ok = false;
                        break;
                    }
                }
                return NextTokenizerState.Data;
            },
            .Comment => |comment| {
                _.ignore_leading_lf = false;
                _.insertComment(comment);
                return NextTokenizerState.Data;
            },
            .Tag => |*tag_tok| {
                _.ignore_leading_lf = false;
                if (tag_tok.kind == TagKind.Start) {
                    const tag = tag_tok.tag;
                    if (_.isInSvgContext() && (TreeBuilder.isForeignBreakoutTag(tag_tok.name) || TreeBuilder.isForeignFontBreakout(tag_tok))) {
                        while (_.isInSvgContext() && _.open_elements_len > 1) {
                            * = _.popElement();
                        }
                    }
                    if (_.is_fragment && _.context_tag == HtmlTag.Select && tag == HtmlTag.Input) {
                        return NextTokenizerState.Data;
                    }
                    // HTML5 13.2.6.5: inside a MathML text integration point, mglyph and malignmark stay in MathML namespace.
                    if (_.is_fragment && _.context_is_math && TreeBuilder.isMathTextIntegrationPoint(_.context_name) &&
                        (std.ascii.eqlIgnoreCase(tag_tok.name, "mglyph") || std.ascii.eqlIgnoreCase(tag_tok.name, "malignmark")))
                    {
                        const mnid = _.doc.createElement(tag_tok.name) catch NULL_NODE;
                        if (mnid != NULL_NODE) {
                            _.doc.nodes.items[@as(usize, mnid)].source_line = tag_tok.start_line;
                            _.doc.nodes.items[@as(usize, mnid)].namespace = "http://www.w3.org/1998/Math/MathML";
                            let ai: usize = 0;
                            while (ai < tag_tok.attr_count) : (ai += 1) {
                                const decoded_val = TreeBuilder.decodeAttrValue(_.doc, tag_tok.attrs[ai].value);
                                _.doc.setAttribute(mnid, tag_tok.attrs[ai].name, decoded_val);
                            }
                            const parent_id = _.currentAppropriatePlace();
                            if (parent_id != NULL_NODE) {
                                _.doc.appendChild(parent_id, mnid);
                            }
                            if (!tag_tok.self_closing) {
                                _.pushElement(mnid);
                            }
                        }
                        return NextTokenizerState.Data;
                    }

                    if (tag == HtmlTag.Head) {
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Html) {
                        if (!_.isTagInStack(HtmlTag.Template)) {
                            const html_nid = _.findTagInStack(HtmlTag.Html);
                            _.mergeMissingAttrs(html_nid, tag_tok);
                        }
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Body) {
                        if (!_.isTagInStack(HtmlTag.Template)) {
                            const body_nid = _.findTagInStack(HtmlTag.Body);
                            _.mergeMissingAttrs(body_nid, tag_tok);
                        }
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.P) {
                        if (_.inButtonScope(HtmlTag.P)) {
                            _.generateImpliedEndTags(HtmlTag.P);
                            _.popUntil(HtmlTag.P);
                        }
                        _.insertElement(tag_tok);
                        return NextTokenizerState.Data;
                    } else if (tag.isHeading()) {
                        if (_.inButtonScope(HtmlTag.P)) {
                            _.generateImpliedEndTags(HtmlTag.P);
                            _.popUntil(HtmlTag.P);
                        }
                        if (_.currentTag().isHeading()) {
                            _.popElement();
                        }
                        _.insertElement(tag_tok);
                        return NextTokenizerState.Data;
                    } else if (tag.isFormatting()) {
                        if (tag == HtmlTag.A) {
                            if (_.isTagInStack(HtmlTag.A)) {
                                _.adoptionAgencyAlgorithm(HtmlTag.A);
                                if (_.isTagInStack(HtmlTag.A)) {
                                    _.popUntil(HtmlTag.A);
                                }
                            }
                        }
                        _.reconstructActiveFormattingElements();
                        const nid = _.insertElement(tag_tok);
                        _.pushActiveFormatting(nid, tag_tok);
                        return NextTokenizerState.Data;
                    } else if (tag.isVoid() || (tag == HtmlTag.Unknown && std.ascii.eqlIgnoreCase(tag_tok.name, "keygen"))) {
                        _.reconstructActiveFormattingElements();
                        if (tag == HtmlTag.Hr && _.inButtonScope(HtmlTag.P)) {
                            _.generateImpliedEndTags(HtmlTag.P);
                            _.popUntil(HtmlTag.P);
                        }
                        const nid = _.insertElement(tag_tok);
                        _.popElement();
                        * = nid;
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Ul || tag == HtmlTag.Ol || tag == HtmlTag.Menu) {
                        if (_.inButtonScope(HtmlTag.P)) {
                            _.generateImpliedEndTags(HtmlTag.P);
                            _.popUntil(HtmlTag.P);
                        }
                        _.insertElement(tag_tok);
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Li) {
                        if (_.inButtonScope(HtmlTag.P)) {
                            _.generateImpliedEndTags(HtmlTag.P);
                            _.popUntil(HtmlTag.P);
                        }
                        if (_.inListItemScope(HtmlTag.Li)) {
                            _.generateImpliedEndTags(HtmlTag.Li);
                            _.popUntil(HtmlTag.Li);
                        }
                        _.insertElement(tag_tok);
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Dd || tag == HtmlTag.Dt) {
                        if (_.inButtonScope(HtmlTag.P)) {
                            _.generateImpliedEndTags(HtmlTag.P);
                            _.popUntil(HtmlTag.P);
                        }
                        if (_.currentTag() == HtmlTag.Dd || _.currentTag() == HtmlTag.Dt) {
                            _.popElement();
                        }
                        _.insertElement(tag_tok);
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Option) {
                        if (_.currentTag() == HtmlTag.Option) {
                            _.popElement();
                        }
                        _.insertElement(tag_tok);
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Optgroup) {
                        if (_.currentTag() == HtmlTag.Option) {
                            _.popElement();
                        }
                        if (_.currentTag() == HtmlTag.Optgroup) {
                            _.popElement();
                        }
                        _.insertElement(tag_tok);
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Table) {
                        if (_.inButtonScope(HtmlTag.P)) {
                            _.generateImpliedEndTags(HtmlTag.P);
                            _.popUntil(HtmlTag.P);
                        }
                        _.insertElement(tag_tok);
                        _.mode = InsertionMode.InTable;
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Style || tag == HtmlTag.Xmp || tag == HtmlTag.Iframe || tag == HtmlTag.Noembed || tag == HtmlTag.Noframes) {
                        * = _.insertElement(tag_tok);
                        if (tag_tok.self_closing && (_.is_xhtml || !(_.is_fragment && _.context_is_math))) {
                            * = _.popElement();
                            return NextTokenizerState.Data;
                        }
                        _.orig_mode = InsertionMode.InBody;
                        _.mode = InsertionMode.Text;
                        _.text_tokenizer_state = NextTokenizerState.RawText;
                        return NextTokenizerState.RawText;
                    } else if (tag == HtmlTag.Script) {
                        if (_.isInSvgContext()) {
                            * = _.insertElement(tag_tok);
                            if (tag_tok.self_closing) {
                                * = _.popElement();
                            }
                            return NextTokenizerState.Data;
                        }
                        * = _.insertElement(tag_tok);
                        if (tag_tok.self_closing && (_.is_xhtml || !(_.is_fragment && _.context_is_math))) {
                            * = _.popElement();
                            return NextTokenizerState.Data;
                        }
                        _.orig_mode = InsertionMode.InBody;
                        _.mode = InsertionMode.Text;
                        _.text_tokenizer_state = NextTokenizerState.ScriptData;
                        return NextTokenizerState.ScriptData;
                    } else if (tag == HtmlTag.Plaintext) {
                        _.insertElement(tag_tok);
                        _.mode = InsertionMode.InBody;
                        return NextTokenizerState.PlainText;
                    } else if (tag == HtmlTag.Frameset) {
                        // HTML5 13.2.6.4.7: start tag "frameset" in body
                        if (_.open_elements_len < 2 || !_.doc.nodes.items[@as(usize, _.open_elements[1])].hasTag("body")) {
                            return NextTokenizerState.Data;
                        }
                        if (!_.frameset_ok) {
                            return NextTokenizerState.Data;
                        }
                        const body_id = _.open_elements[1];
                        const body_parent = _.doc.nodes.items[@as(usize, body_id)].parent;
                        if (body_parent != NULL_NODE) {
                            _.doc.removeChild(body_id);
                        }
                        while (_.open_elements_len > 1) {
                            * = _.popElement();
                        }
                        * = _.insertElement(tag_tok);
                        _.mode = InsertionMode.InFrameset;
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Form) {
                        if (_.form_element != NULL_NODE && !_.isTagInStack(HtmlTag.Template)) {
                            return NextTokenizerState.Data;
                        }
                        if (_.inButtonScope(HtmlTag.P)) {
                            _.generateImpliedEndTags(HtmlTag.P);
                            _.popUntil(HtmlTag.P);
                        }
                        const form_node = _.insertElement(tag_tok);
                        if (!_.isTagInStack(HtmlTag.Template)) {
                            _.form_element = form_node;
                        }
                        return NextTokenizerState.Data;
                    } else {
                        // General block/inline element
                        const is_listing = tag == HtmlTag.Unknown && std.ascii.eqlIgnoreCase(tag_tok.name, "listing");
                        if ((tag.closesP() || is_listing) && _.inButtonScope(HtmlTag.P)) {
                            _.generateImpliedEndTags(HtmlTag.P);
                            _.popUntil(HtmlTag.P);
                        }
                        _.reconstructActiveFormattingElements();
                        const nid = _.insertElement(tag_tok);
                        if (tag_tok.self_closing && (_.is_xhtml || !(_.is_fragment && _.context_is_math))) {
                            * = _.popElement();
                        } else if (tag == HtmlTag.Textarea) {
                            _.ignore_leading_lf = true;
                            _.orig_mode = _.mode;
                            _.mode = InsertionMode.Text;
                            _.text_tokenizer_state = NextTokenizerState.RcData;
                            _.frameset_ok = false;
                            * = nid;
                            return NextTokenizerState.RcData;
                        } else if (tag == HtmlTag.Pre || is_listing) {
                            _.ignore_leading_lf = true;
                        }
                        _.frameset_ok = false;
                        * = nid;
                        return NextTokenizerState.Data;
                    }
                } else {
                    // End Tag
                    const tag = tag_tok.tag;
                    if (_.isInSvgContext() && (tag == HtmlTag.P || tag == HtmlTag.Br)) {
                        while (_.isInSvgContext() && _.open_elements_len > 1) {
                            * = _.popElement();
                        }
                    }

                    if (tag == HtmlTag.Body) {
                        if (_.inDefaultScope(HtmlTag.Body)) {
                            _.mode = InsertionMode.AfterBody;
                        }
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Html) {
                        if (_.inDefaultScope(HtmlTag.Body)) {
                            _.mode = InsertionMode.AfterBody;
                            return _.processAfterBody(tok);
                        }
                        return NextTokenizerState.Data;
                    } else if (tag.isFormatting()) {
                        _.adoptionAgencyAlgorithm(tag);
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.P) {
                        if (!_.inButtonScope(HtmlTag.P)) {
                            _.insertPhantomElement(HtmlTag.P);
                        }
                        _.generateImpliedEndTags(HtmlTag.P);
                        _.popUntil(HtmlTag.P);
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Br) {
                        _.reconstructActiveFormattingElements();
                        const br_nid = _.insertPhantomElement(HtmlTag.Br);
                        _.popElement();
                        * = br_nid;
                        return NextTokenizerState.Data;
                    } else if (tag.isHeading()) {
                        let i = _.open_elements_len;
                        let has_heading = false;
                        while (i > 0) {
                            i -= 1;
                            const sid = _.open_elements[i];
                            if (sid != NULL_NODE && @as(usize, sid) < _.doc.nodes.items.len) {
                                if (HtmlTag.fromStr(_.doc.nodes.items[@as(usize, sid)].tag_name).isHeading()) {
                                    has_heading = true;
                                    break;
                                }
                            }
                        }
                        if (has_heading) {
                            _.generateImpliedEndTags(HtmlTag.Unknown);
                            while (_.open_elements_len > 0) {
                                const popped = _.popElement();
                                if (popped != NULL_NODE && @as(usize, popped) < _.doc.nodes.items.len) {
                                    if (HtmlTag.fromStr(_.doc.nodes.items[@as(usize, popped)].tag_name).isHeading()) {
                                        break;
                                    }
                                }
                            }
                        }
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Form) {
                        if (!_.isTagInStack(HtmlTag.Template)) {
                            const form_node = _.form_element;
                            _.form_element = NULL_NODE;
                            if (form_node != NULL_NODE) {
                                _.generateImpliedEndTags(HtmlTag.Unknown);
                                _.removeElementFromStack(form_node);
                            }
                        } else if (_.inDefaultScope(HtmlTag.Form)) {
                            _.generateImpliedEndTags(HtmlTag.Unknown);
                            _.popUntil(HtmlTag.Form);
                        }
                        return NextTokenizerState.Data;
                    } else {
                        // General End Tag
                        if (_.inDefaultScopeName(tag, tag_tok.name)) {
                            _.generateImpliedEndTags(tag);
                            _.popUntilName(tag, tag_tok.name);
                        }
                        return NextTokenizerState.Data;
                    }
                }
            },
            .Eof => {
                return NextTokenizerState.Data;
            },
            * => {},
        }
        return NextTokenizerState.Data;
    }

    fn processText(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .CData => |text| {
                _.ignore_leading_lf = false;
                _.insertCharacter(text);
                return _.text_tokenizer_state;
            },
            .Characters => |text| {
                let eff_text = text;
                if (_.ignore_leading_lf) {
                    _.ignore_leading_lf = false;
                    if (eff_text.len > 0 && eff_text[0] == '\n') {
                        if (eff_text.len == 1) return _.text_tokenizer_state;
                        eff_text = eff_text[1..];
                    }
                }
                if (_.is_xhtml && _.text_tokenizer_state == NextTokenizerState.ScriptData && std.mem.indexOfScalar(u8, eff_text, '&') != null) {
                    let dec_buf = OwnedBytes.init(std.heap.c_allocator);
                    let ri: usize = 0;
                    while (ri < eff_text.len) {
                        if (eff_text[ri] == '&') {
                            if (ri + 4 <= eff_text.len && std.mem.eql(u8, eff_text[ri .. ri + 4], "&lt;")) {
                                dec_buf.appendByte('<') catch {};
                                ri += 4;
                                continue;
                            }
                            if (ri + 4 <= eff_text.len && std.mem.eql(u8, eff_text[ri .. ri + 4], "&gt;")) {
                                dec_buf.appendByte('>') catch {};
                                ri += 4;
                                continue;
                            }
                            if (ri + 5 <= eff_text.len && std.mem.eql(u8, eff_text[ri .. ri + 5], "&amp;")) {
                                dec_buf.appendByte('&') catch {};
                                ri += 5;
                                continue;
                            }
                            if (ri + 6 <= eff_text.len && std.mem.eql(u8, eff_text[ri .. ri + 6], "&quot;")) {
                                dec_buf.appendByte('"') catch {};
                                ri += 6;
                                continue;
                            }
                            if (ri + 6 <= eff_text.len && std.mem.eql(u8, eff_text[ri .. ri + 6], "&apos;")) {
                                dec_buf.appendByte('\'') catch {};
                                ri += 6;
                                continue;
                            }
                        }
                        dec_buf.appendByte(eff_text[ri]) catch {};
                        ri += 1;
                    }
                    _.insertCharacter(dec_buf.asSlice());
                } else {
                    _.insertCharacter(eff_text);
                }
                return _.text_tokenizer_state;
            },
            .Tag => |*tag_tok| {
                _.ignore_leading_lf = false;
                if (tag_tok.kind == TagKind.End) {
                    const was_script = (_.text_tokenizer_state == NextTokenizerState.ScriptData);
                    const popped = _.popElement();
                    _.mode = _.orig_mode;
                    _.text_tokenizer_state = NextTokenizerState.Data;
                    if (was_script && popped != NULL_NODE) {
                        _.notifyScriptEnd(popped);
                    }
                    return NextTokenizerState.Data;
                }
            },
            .Eof => {
                _.ignore_leading_lf = false;
                _.popElement();
                _.mode = _.orig_mode;
                _.text_tokenizer_state = NextTokenizerState.Data;
                return _.processToken(tok);
            },
            * => {},
        }
        return _.text_tokenizer_state;
    }

    fn processInTable(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Characters => |text| {
                let all_ws = true;
                for (ch of text) {
                    if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r' && ch != 0x0C) {
                        all_ws = false;
                        break;
                    }
                }
                if (all_ws) {
                    _.insertCharacter(text);
                } else {
                    _.foster_parenting = true;
                    _.insertCharacter(text);
                    _.foster_parenting = false;
                }
                return NextTokenizerState.Data;
            },
            .Comment => |comment| {
                _.insertComment(comment);
                return NextTokenizerState.Data;
            },
            .Tag => |*tag_tok| {
                if (tag_tok.kind == TagKind.Start) {
                    const tag = tag_tok.tag;
                    if (tag == HtmlTag.Caption) {
                        _.clearStackToTableContext();
                        _.pushActiveFormattingMarker();
                        _.insertElement(tag_tok);
                        _.mode = InsertionMode.InCaption;
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Colgroup) {
                        _.clearStackToTableContext();
                        _.insertElement(tag_tok);
                        _.mode = InsertionMode.InColumnGroup;
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Col) {
                        _.clearStackToTableContext();
                        _.insertPhantomElement(HtmlTag.Colgroup);
                        _.mode = InsertionMode.InColumnGroup;
                        return _.processToken(tok);
                    } else if (tag.isTableBodyContext()) {
                        _.clearStackToTableContext();
                        _.insertElement(tag_tok);
                        _.mode = InsertionMode.InTableBody;
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Tr) {
                        _.clearStackToTableContext();
                        _.insertPhantomElement(HtmlTag.Tbody);
                        _.mode = InsertionMode.InTableBody;
                        return _.processInTableBody(tok);
                    } else if (tag == HtmlTag.Td || tag == HtmlTag.Th) {
                        _.clearStackToTableContext();
                        _.insertPhantomElement(HtmlTag.Tbody);
                        _.mode = InsertionMode.InTableBody;
                        return _.processInTableBody(tok);
                    } else if (tag == HtmlTag.Form) {
                        if (_.form_element == NULL_NODE) {
                            const prev_foster = _.foster_parenting;
                            _.foster_parenting = false;
                            _.insertElement(tag_tok);
                            const form_node = _.popElement();
                            _.form_element = form_node;
                            _.foster_parenting = prev_foster;
                        }
                        return NextTokenizerState.Data;
                    } else if (tag == HtmlTag.Script || tag == HtmlTag.Style || tag == HtmlTag.Template) {
                        return _.processInHead(tok);
                    } else if (tag == HtmlTag.Table) {
                        if (_.is_fragment) {
                            return NextTokenizerState.Data;
                        }
                        if (_.inTableScope(HtmlTag.Table)) {
                            _.popUntil(HtmlTag.Table);
                            _.resetInsertionMode();
                            return _.processToken(tok);
                        }
                        return NextTokenizerState.Data;
                    }
                } else {
                    if (tag_tok.tag == HtmlTag.Table) {
                        if (_.inTableScope(HtmlTag.Table)) {
                            _.popUntil(HtmlTag.Table);
                            _.resetInsertionMode();
                        }
                        return NextTokenizerState.Data;
                    }
                }
            },
            * => {},
        }
        // Foster parent anything else
        _.foster_parenting = true;
        const res = _.processInBody(tok);
        _.foster_parenting = false;
        return res;
    }

    fn processInCaption(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Tag => |tag_tok| {
                const is_end_caption = tag_tok.kind == TagKind.End && tag_tok.tag == HtmlTag.Caption;
                const is_implicit_close = (tag_tok.kind == TagKind.Start && (tag_tok.tag == HtmlTag.Caption ||
                    tag_tok.tag == HtmlTag.Col || tag_tok.tag == HtmlTag.Colgroup ||
                    tag_tok.tag == HtmlTag.Tbody || tag_tok.tag == HtmlTag.Tfoot ||
                    tag_tok.tag == HtmlTag.Thead || tag_tok.tag == HtmlTag.Tr ||
                    tag_tok.tag == HtmlTag.Td || tag_tok.tag == HtmlTag.Th)) ||
                    (tag_tok.kind == TagKind.End && tag_tok.tag == HtmlTag.Table);
                if (is_end_caption || is_implicit_close) {
                    if (!_.inTableScope(HtmlTag.Caption)) {
                        return NextTokenizerState.Data;
                    }
                    _.generateImpliedEndTags(HtmlTag.Unknown);
                    _.popUntil(HtmlTag.Caption);
                    _.clearActiveFormattingToMarker();
                    _.mode = InsertionMode.InTable;
                    if (is_end_caption) {
                        return NextTokenizerState.Data;
                    }
                    return _.processInTable(tok);
                }
            },
            * => {},
        }
        return _.processInBody(tok);
    }

    fn processInTableBody(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Tag => |*tag_tok| {
                if (tag_tok.kind == TagKind.Start) {
                    if (tag_tok.tag == HtmlTag.Tr) {
                        _.clearStackToTableBodyContext();
                        _.insertElement(tag_tok);
                        _.mode = InsertionMode.InRow;
                        return NextTokenizerState.Data;
                    } else if (tag_tok.tag == HtmlTag.Td || tag_tok.tag == HtmlTag.Th) {
                        _.clearStackToTableBodyContext();
                        _.insertPhantomElement(HtmlTag.Tr);
                        _.mode = InsertionMode.InRow;
                        return _.processInRow(tok);
                    } else if (tag_tok.tag == HtmlTag.Caption ||
                               tag_tok.tag == HtmlTag.Col ||
                               tag_tok.tag == HtmlTag.Colgroup ||
                               tag_tok.tag.isTableBodyContext()) {
                        if (_.inTableScope(HtmlTag.Tbody) || _.inTableScope(HtmlTag.Tfoot) || _.inTableScope(HtmlTag.Thead)) {
                            _.clearStackToTableBodyContext();
                            _.popElement();
                            _.mode = InsertionMode.InTable;
                            return _.processInTable(tok);
                        }
                        return NextTokenizerState.Data;
                    }
                } else {
                    if (tag_tok.tag.isTableBodyContext()) {
                        if (_.inTableScope(tag_tok.tag)) {
                            _.clearStackToTableBodyContext();
                            _.popElement();
                            _.mode = InsertionMode.InTable;
                        }
                        return NextTokenizerState.Data;
                    } else if (tag_tok.tag == HtmlTag.Table) {
                        if (_.inTableScope(HtmlTag.Table)) {
                            _.clearStackToTableBodyContext();
                            _.popElement();
                            _.mode = InsertionMode.InTable;
                            return _.processInTable(tok);
                        }
                        return NextTokenizerState.Data;
                    }
                }
            },
            * => {},
        }
        return _.processInTable(tok);
    }

    fn processInColumnGroup(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Characters => |text| {
                if (TreeBuilder.isAllWhitespace(text)) {
                    _.insertCharacter(text);
                    return NextTokenizerState.Data;
                }
            },
            .Comment => |comment| {
                _.insertComment(comment);
                return NextTokenizerState.Data;
            },
            .Tag => |*tag_tok| {
                if (tag_tok.kind == TagKind.Start) {
                    if (tag_tok.tag == HtmlTag.Col) {
                        * = _.insertElement(tag_tok);
                        _.popElement();
                        return NextTokenizerState.Data;
                    } else if (tag_tok.tag == HtmlTag.Template) {
                        return _.processInHead(tok);
                    }
                } else {
                    if (tag_tok.tag == HtmlTag.Colgroup) {
                        if (_.currentTag() == HtmlTag.Colgroup) {
                            * = _.popElement();
                            _.mode = InsertionMode.InTable;
                        }
                        return NextTokenizerState.Data;
                    } else if (tag_tok.tag == HtmlTag.Col) {
                        return NextTokenizerState.Data;
                    }
                }
            },
            * => {},
        }
        if (_.currentTag() == HtmlTag.Colgroup) {
            * = _.popElement();
            _.mode = InsertionMode.InTable;
            return _.processInTable(tok);
        }
        return NextTokenizerState.Data;
    }

    fn processInRow(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Tag => |*tag_tok| {
                if (tag_tok.kind == TagKind.Start) {
                    if (tag_tok.tag == HtmlTag.Td || tag_tok.tag == HtmlTag.Th) {
                        _.clearStackToTableRowContext();
                        _.insertElement(tag_tok);
                        _.mode = InsertionMode.InCell;
                        _.pushActiveFormattingMarker();
                        return NextTokenizerState.Data;
                    } else if (tag_tok.tag == HtmlTag.Caption ||
                               tag_tok.tag == HtmlTag.Col ||
                               tag_tok.tag == HtmlTag.Colgroup ||
                               tag_tok.tag.isTableBodyContext() ||
                               tag_tok.tag == HtmlTag.Tr) {
                        if (_.inTableScope(HtmlTag.Tr)) {
                            _.clearStackToTableRowContext();
                            _.popElement();
                            _.mode = InsertionMode.InTableBody;
                            return _.processInTableBody(tok);
                        }
                        return NextTokenizerState.Data;
                    }
                } else {
                    if (tag_tok.tag == HtmlTag.Tr) {
                        if (_.inTableScope(HtmlTag.Tr)) {
                            _.clearStackToTableRowContext();
                            _.popElement();
                            _.mode = InsertionMode.InTableBody;
                        }
                        return NextTokenizerState.Data;
                    } else if (tag_tok.tag == HtmlTag.Table) {
                        if (_.inTableScope(HtmlTag.Table)) {
                            _.clearStackToTableRowContext();
                            _.popElement();
                            _.mode = InsertionMode.InTableBody;
                            return _.processInTableBody(tok);
                        }
                        return NextTokenizerState.Data;
                    }
                }
            },
            * => {},
        }
        return _.processInTable(tok);
    }

    fn processInCell(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Tag => |*tag_tok| {
                if (tag_tok.kind == TagKind.End) {
                    if (tag_tok.tag == HtmlTag.Td || tag_tok.tag == HtmlTag.Th) {
                        if (_.inTableScope(tag_tok.tag)) {
                            _.closeCell();
                        }
                        return NextTokenizerState.Data;
                    }
                    if (tag_tok.tag == HtmlTag.Table || tag_tok.tag.isTableBodyContext() || tag_tok.tag == HtmlTag.Tr) {
                        if (_.inTableScope(tag_tok.tag)) {
                            _.closeCell();
                            return _.processToken(tok);
                        }
                        return NextTokenizerState.Data;
                    }
                } else {
                    if (tag_tok.tag == HtmlTag.Caption ||
                        tag_tok.tag == HtmlTag.Col ||
                        tag_tok.tag == HtmlTag.Colgroup ||
                        tag_tok.tag.isTableBodyContext() ||
                        tag_tok.tag == HtmlTag.Tr ||
                        tag_tok.tag == HtmlTag.Td ||
                        tag_tok.tag == HtmlTag.Th) {
                        if (_.inTableScope(HtmlTag.Td) || _.inTableScope(HtmlTag.Th)) {
                            _.closeCell();
                            return _.processToken(tok);
                        }
                    }
                }
            },
            * => {},
        }
        return _.processInBody(tok);
    }

    fn processInFrameset(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Characters => |text| {
                // Only ASCII whitespace is inserted in frameset mode
                let has_ws = false;
                for (c of text) {
                    if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0C) {
                        has_ws = true;
                        break;
                    }
                }
                if (has_ws) {
                    _.insertCharacter(text);
                }
                return NextTokenizerState.Data;
            },
            .Comment => |c| {
                _.insertComment(c);
                return NextTokenizerState.Data;
            },
            .Tag => |*tag_tok| {
                if (tag_tok.kind == TagKind.Start) {
                    if (tag_tok.tag == HtmlTag.Html) {
                        return _.processInBody(tok);
                    } else if (tag_tok.tag == HtmlTag.Frameset) {
                        * = _.insertElement(tag_tok);
                    } else if (tag_tok.tag == HtmlTag.Frame) {
                        * = _.insertElement(tag_tok);
                        * = _.popElement();
                    }
                    // Other start tags (like <span>) are ignored in frameset mode
                } else if (tag_tok.tag == HtmlTag.Frameset) {
                    if (_.open_elements_len > 1) {
                        * = _.popElement();
                    }
                }
                return NextTokenizerState.Data;
            },
            * => return NextTokenizerState.Data,
        }
    }

    fn processAfterBody(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Characters => |text| {
                if (TreeBuilder.isAllWhitespace(text)) {
                    return NextTokenizerState.Data;
                }
            },
            .Comment => |comment| {
                if (_.doc.root_element != NULL_NODE) {
                    const cid = _.doc.createCommentNode(comment) catch NULL_NODE;
                    if (cid != NULL_NODE) {
                        _.doc.appendChild(_.doc.root_element, cid);
                    }
                }
                return NextTokenizerState.Data;
            },
            .Tag => |*tag_tok| {
                if (tag_tok.kind == TagKind.End && tag_tok.tag == HtmlTag.Html) {
                    if (_.is_fragment) {
                        return NextTokenizerState.Data;
                    }
                    _.mode = InsertionMode.AfterAfterBody;
                    return NextTokenizerState.Data;
                }
            },
            .Eof => {
                return NextTokenizerState.Data;
            },
            * => {},
        }
        _.mode = InsertionMode.InBody;
        return _.processInBody(tok);
    }

    fn processAfterAfterBody(*_, tok: Token): NextTokenizerState {
        switch (tok) {
            .Comment => |comment| {
                _.insertComment(comment);
                return NextTokenizerState.Data;
            },
            .Characters => |text| {
                if (TreeBuilder.isAllWhitespace(text)) {
                    return NextTokenizerState.Data;
                }
            },
            .Eof => {
                return NextTokenizerState.Data;
            },
            * => {},
        }
        _.mode = InsertionMode.InBody;
        return _.processInBody(tok);
    }
}
