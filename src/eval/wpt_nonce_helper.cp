import { Document, NodeId, NodeType } from "../dom/dom.cp";
import { JSContext, JS_TAG_OBJECT, JS_NewStringLen, JS_DefinePropertyValueStr, JS_FreeValue, JS_PROP_CONFIGURABLE, JS_PROP_WRITABLE } from "../js/qjs_engine.cp";
import { JsDomContext, createJsElement } from "../js/dom_binding.cp";

pub fn wptHideAndSyncNonces(doc: *Document, raw_ctx: *JSContext, dom_ctx: (*JsDomContext)?) {
    doc.hideNonceAttributes();
    if (dc := dom_ctx) {
        const total_nonce_nodes = doc.nodeCount();
        let nn: usize = 1;
        while (nn < total_nonce_nodes) : (nn += 1) {
            const nnode = &doc.nodes.items[nn];
            if (nnode.node_type == NodeType.Element && nnode.cryptographic_nonce.len > 0) {
                const el_js = createJsElement(raw_ctx, dc, @as(NodeId, @intCast(nn)));
                if (el_js.tag == JS_TAG_OBJECT) {
                    const nonce_js = JS_NewStringLen(raw_ctx, nnode.cryptographic_nonce.ptr, nnode.cryptographic_nonce.len);
                    * = JS_DefinePropertyValueStr(raw_ctx, el_js, "_cryptographicNonce", nonce_js, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
                }
                JS_FreeValue(raw_ctx, el_js);
            }
        }
    }
}
