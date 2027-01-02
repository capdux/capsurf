// src/actor/protocol.cp
// CapSurf Native Beam Actor Mailbox Protocol (Zero-Copy Typed Command / Reply / Event)
// Inspired by Moli's kernel command/fence decoupling (moli-core + moli-command-types).
// Same-process Beam actors communicate directly via @send / @reply using these typed
// unions/structs without JSON or Base64 overhead; CDP, WebDriver BiDi/Classic, and CLI
// all sit as thin adapters on top of this native kernel contract.

import { ManagedVec } from "cap:col";

pub enum LayoutPolicy {
    /// Default structure-first mode: deterministic mock geometry, zero layout/paint cost
    mock,
    /// On-demand mode: computes layout once when geometry/hit-test/screenshot is needed
    /// and freezes canonical boxes into an immutable FrozenLayoutSnapshot
    on_demand,
}

pub enum DumpFormat {
    none,
    html,
    markdown,
    semantic_tree_text,
    semantic_tree_json,
    screenshot,
    screenshot_full,
    pdf,
}

pub enum WaitUntil {
    dom_content_loaded,
    load,
    network_idle,
    done,
}

pub struct ResourcePolicy {
    fetch_images: bool = false;
    fetch_fonts: bool = false;
    fetch_audio: bool = false;
    fetch_video: bool = false;
    fetch_media: bool = false;
    fetch_text_tracks: bool = false;

    static fn structureOnly(): ResourcePolicy {
        return ResourcePolicy{};
    }

    static fn allResources(): ResourcePolicy {
        return ResourcePolicy{
            fetch_images: true,
            fetch_fonts: true,
            fetch_audio: true,
            fetch_video: true,
            fetch_media: true,
            fetch_text_tracks: true,
        };
    }

    fn allowsVisualMedia(): bool {
        return _.fetch_images || _.fetch_fonts || _.fetch_video || _.fetch_media;
    }
}

/// Monotonic generation token preventing stale async replies from overtaking
/// newer document mutations or screencast frames (mirrors Moli RendererOutputFence).
pub struct OutputFence {
    document_gen: u64 = 0;
    style_gen: u64 = 0;
    layout_gen: u64 = 0;

    fn isNewerThan(other: OutputFence): bool {
        if (_.document_gen != other.document_gen) return _.document_gen > other.document_gen;
        if (_.style_gen != other.style_gen) return _.style_gen > other.style_gen;
        return _.layout_gen > other.layout_gen;
    }

    fn equals(other: OutputFence): bool {
        return _.document_gen == other.document_gen &&
            _.style_gen == other.style_gen &&
            _.layout_gen == other.layout_gen;
    }
}

/// Compact immutable box geometry frozen from a one-shot on-demand layout pass.
pub struct FrozenBox {
    node_id: u32 = 0;
    x: f32 = 0.0;
    y: f32 = 0.0;
    width: f32 = 0.0;
    height: f32 = 0.0;
    visible: bool = false;
    z_index: i32 = 0;

    fn containsPoint(px: f32, py: f32): bool {
        if (!_.visible || _.width <= 0.0 || _.height <= 0.0) return false;
        return px >= _.x && px <= (_.x + _.width) && py >= _.y && py <= (_.y + _.height);
    }
}

/// DOM-independent immutable layout snapshot retained after an on-demand layout pass.
pub struct FrozenLayoutSnapshot {
    fence: OutputFence = OutputFence{},
    viewport_width: f32 = 1280.0;
    viewport_height: f32 = 720.0;
    boxes: ManagedVec<FrozenBox> = ManagedVec<FrozenBox>.init(std.heap.page_allocator),

    static fn init(fence: OutputFence, vw: f32, vh: f32): FrozenLayoutSnapshot {
        return FrozenLayoutSnapshot{
            fence: fence,
            viewport_width: vw,
            viewport_height: vh,
            boxes: ManagedVec<FrozenBox>.init(std.heap.page_allocator),
        };
    }

    fn deinit(*_, allocator: std.mem.Allocator) {
        * = allocator;
        _.boxes.deinit();
    }

    fn pushBox(*_, allocator: std.mem.Allocator, box: FrozenBox)! {
        if (_.boxes.len == 0 && _.boxes.buf.len == 0) {
            _.boxes.alloc = allocator;
        }
        _.boxes.push(box)?;
    }

    fn findBox(node_id: u32): FrozenBox? {
        for (b of _.boxes.items) {
            if (b.node_id == node_id) return b;
        }
        return null;
    }

    /// Topmost hit-test over frozen geometry (higher z_index, then later paint order wins).
    fn hitTest(px: f32, py: f32): u32 {
        let best_id: u32 = 0;
        let best_z: i32 = -2147483648;
        let found: bool = false;
        for (b of _.boxes.items) {
            if (b.containsPoint(px, py)) {
                if (!found || b.z_index >= best_z) {
                    best_id = b.node_id;
                    best_z = b.z_index;
                    found = true;
                }
            }
        }
        return best_id;
    }
}

pub struct NavigatePayload {
    url: []const u8 = "";
    wait_until: WaitUntil = WaitUntil.done;
    timeout_ms: u32 = 30000;
}

pub struct WaitSelectorPayload {
    selector: []const u8 = "";
    timeout_ms: u32 = 10000;
}

pub struct DumpPayload {
    format: DumpFormat = DumpFormat.semantic_tree_text;
    with_frames: bool = false;
}

pub struct EvalPayload {
    expression: []const u8 = "";
    await_promise: bool = true;
}

pub struct ClickNodePayload {
    backend_node_id: u32 = 0;
}

pub struct ClickPointPayload {
    x: f32 = 0.0;
    y: f32 = 0.0;
}

pub struct FillNodePayload {
    backend_node_id: u32 = 0;
    value: []const u8 = "";
}

pub struct RawProtocolPayload {
    method: []const u8 = "";
    params_json: []const u8 = "{}";
}

/// First-class Beam Actor request union (zero-copy over same-process mailbox).
pub union(enum) PageCommand {
    navigate: NavigatePayload,
    set_content: []const u8,
    wait_selector: WaitSelectorPayload,
    dump: DumpPayload,
    eval_js: EvalPayload,
    click_node: ClickNodePayload,
    click_point: ClickPointPayload,
    fill_node: FillNodePayload,
    get_bounding_rect: u32,
    set_layout_policy: LayoutPolicy,
    set_resource_policy: ResourcePolicy,
    raw_cdp: RawProtocolPayload,
    raw_bidi: RawProtocolPayload,
    close: void,
}

pub struct PageErrorReply {
    code: i32 = -1;
    message: []const u8 = "";
}

pub struct TextReply {
    fence: OutputFence = OutputFence{},
    content: []const u8 = "";
}

pub struct BinaryReply {
    fence: OutputFence = OutputFence{},
    mime_type: []const u8 = "application/octet-stream",
    data: []const u8 = "",
}

pub struct RectReply {
    fence: OutputFence = OutputFence{},
    box: FrozenBox = FrozenBox{},
}

/// First-class Beam Actor reply union.
pub union(enum) PageReply {
    ok: OutputFence,
    text: TextReply,
    binary: BinaryReply,
    rect: RectReply,
    failure: PageErrorReply,
}

pub struct ConsoleEventPayload {
    level: []const u8 = "log";
    text: []const u8 = "";
}

pub struct NavigationEventPayload {
    url: []const u8 = "";
    fence: OutputFence = OutputFence{},
}

/// Unsolicited events pushed from Page Actor to subscribed Agent Actors.
pub union(enum) PageEvent {
    navigated: NavigationEventPayload,
    console_log: ConsoleEventPayload,
    page_error: []const u8,
    dom_mutated: OutputFence,
    closed: void,
}

pub fn parseDumpFormat(raw: []const u8): DumpFormat {
    if (std.mem.eql(u8, raw, "html")) return DumpFormat.html;
    if (std.mem.eql(u8, raw, "markdown") || std.mem.eql(u8, raw, "md")) return DumpFormat.markdown;
    if (std.mem.eql(u8, raw, "text") || std.mem.eql(u8, raw, "semantic") || std.mem.eql(u8, raw, "semantic_tree_text")) return DumpFormat.semantic_tree_text;
    if (std.mem.eql(u8, raw, "json") || std.mem.eql(u8, raw, "ax") || std.mem.eql(u8, raw, "semantic_tree") || std.mem.eql(u8, raw, "semantic_tree_json")) return DumpFormat.semantic_tree_json;
    if (std.mem.eql(u8, raw, "screenshot")) return DumpFormat.screenshot;
    if (std.mem.eql(u8, raw, "screenshot_full") || std.mem.eql(u8, raw, "screenshot-full")) return DumpFormat.screenshot_full;
    if (std.mem.eql(u8, raw, "pdf")) return DumpFormat.pdf;
    return DumpFormat.none;
}

pub fn parseWaitUntil(raw: []const u8): WaitUntil {
    if (std.mem.eql(u8, raw, "domcontentloaded")) return WaitUntil.dom_content_loaded;
    if (std.mem.eql(u8, raw, "load")) return WaitUntil.load;
    if (std.mem.eql(u8, raw, "networkidle")) return WaitUntil.network_idle;
    return WaitUntil.done;
}
