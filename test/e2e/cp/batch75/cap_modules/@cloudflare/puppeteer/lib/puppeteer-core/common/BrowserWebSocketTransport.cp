// Migrated from TypeScript (lib/puppeteer-core/common/BrowserWebSocketTransport.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { DEBUG_PREFIXES } from "./Debug.cp";

/**
 * @internal
 */
class BrowserWebSocketTransport {

    // TODO(cap-migrate): refine TS function
    // [ts] pub static fn create(url: auto, _headers: auto, logger: auto, // Accepted so this stays call-compatible with NodeWebSocketTransport: auto, which // BrowserConnector picks between at runtime. The keep-alive options are // Node-only: the browser WebSocket API exposes no ping frame. _options) {
    // [ts] return Promise.init((resolve, reject) => {
    // [ts] const ws = WebSocket.init(url);
    // [ts] ws.addEventListener("open", () => {
    // [ts] return resolve(BrowserWebSocketTransport.init(ws, logger));
    // [ts] });
    // [ts] ws.addEventListener("error", reject);
    // [ts] });
    // [ts] }
    // [ts] _priv_ws;
    // [ts] _priv_logger;
    // [ts] onmessage;
    // [ts] onclose;
    // [ts] constructor(ws: JsVal, logger: JsVal) {
    // [ts] _._priv_ws = ws;
    // [ts] _._priv_logger = logger;
    // [ts] _._priv_ws.addEventListener("message", event => {
    // [ts] if (_.onmessage) {
    // [ts] _.onmessage.call(null, event.data);
    // [ts] }
    // [ts] });
    // [ts] _._priv_ws.addEventListener("close", () => {
    // [ts] if (_.onclose) {
    // [ts] _.onclose.call(null);
    // [ts] }
    // [ts] });
    // Silently log all errors - we don't know what to do with them.
    // [ts] _._priv_ws.addEventListener("error", () => {
    // [ts] _._priv_logger?.(DEBUG_PREFIXES.error);
    // [ts] });
    // [ts] }
    // [ts] send(message: JsVal) {
    // [ts] _._priv_ws.send(message);
    // [ts] }
    // [ts] close() {
    // [ts] _._priv_ws.close();
    // [ts] }
    // [ts] }
    // [ts] export { BrowserWebSocketTransport
}
