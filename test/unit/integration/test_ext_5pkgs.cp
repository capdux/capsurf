// test/unit/integration/test_ext_5pkgs.cp
// External CapSurf cap run verification for all 5 newly fixed CP packages/libs:
// structured-clone, opfs, indexeddb, web-streams, cap:gfx (TextShaper)

import { CloneGraph, structuredClone } from "cap:web/clone";
import { OpfsStorage } from "cap:web/opfs";
import { IDBKey } from "cap:web/idb";
import { ReadableStream } from "cap:web/streams";
import { TextShaper } from "cap:gfx";

pub fn main()! {
    const allocator = std.heap.page_allocator;

    // 1. structured-clone
    let graph = CloneGraph.init(allocator);
    defer graph.deinit();
    const root_id = graph.addString("hello-capsurf")?;
    const empty_transfers: [0]u32 = [];
    let cloned = structuredClone(allocator, &graph, root_id, empty_transfers[0..0])?;
    defer cloned.deinit();

    // 2. opfs
    let store = OpfsStorage.init(allocator, "/tmp/capsurf_ext_5pkgs_opfs", "https://example.com", 1024 * 1024)?;
    defer store.deinit();

    // 3. indexeddb
    let k = IDBKey.fromString(allocator, "user:1")?;
    defer k.deinit(allocator);
    const enc = k.encodeOrdered(allocator)?;
    defer allocator.free(enc);
    if (enc.len == 0) return error.IdbEncodeEmpty;

    // 4. web-streams
    let rs = ReadableStream.initDefault(allocator);
    defer rs.deinit();

    // 5. cap:gfx TextShaper
    const shaper = TextShaper{};
    const m = shaper.measureText("CapSurf", 16.0);
    if (m.width <= 0.0) return error.TextShaperZeroWidth;

    std.debug.print("[PASS] test_ext_5pkgs: structured-clone + opfs + indexeddb + web-streams + cap:gfx TextShaper ALL OK!\n", .{});
}
