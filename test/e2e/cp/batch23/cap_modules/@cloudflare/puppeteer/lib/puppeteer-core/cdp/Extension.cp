// Migrated from TypeScript (lib/puppeteer-core/cdp/Extension.js) via cap from -ts

import { JsVal } from "cap:js/value";
// [cap-migrate] side-effect import "../third_party/rxjs/rxjs.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
// [cap-migrate] side-effect import "../util/disposable.cp";
// [cap-migrate] side-effect import "../environment.cp";
// [cap-migrate] side-effect import "../api/CDPSession.cp";
// [cap-migrate] side-effect import "../api/ElementHandle.cp";
import { Extension } from "../api/Extension.cp";
// [cap-migrate] side-effect import "../api/Frame.cp";
// [cap-migrate] side-effect import "../api/HTTPRequest.cp";
// [cap-migrate] side-effect import "../api/JSHandle.cp";
// [cap-migrate] side-effect import "../api/Page.cp";
import { isErrorLike } from "../util/ErrorLike.cp";
// [cap-migrate] side-effect import "../api/Target.cp";
// [cap-migrate] side-effect import "../api/WebWorker.cp";
// [cap-migrate] side-effect import "../api/locators/locators.cp";
import { isTargetClosedError } from "./Connection.cp";

class CdpExtension extends Extension {

    // needed to access the CDPSession to trigger an extension action.
    _priv_browser: string = "";
    _priv_logger: string = "";
    /*
     * @internal
     */
    pub static fn init(id: JsVal, version: JsVal, name: JsVal, path: JsVal, enabled: JsVal, browser: JsVal, logger: JsVal): CdpExtension {
        let self_val: CdpExtension = CdpExtension{};
        // [cap-migrate] super(id, version, name, path, enabled);
        self_val._priv_browser = browser;
        self_val._priv_logger = logger;
        return self_val;
    }
    pub async fn workers(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const targets = _._priv_browser.targets();
        // [ts] const extensionWorkers = targets.filter((target) => {
        // [ts] const targetUrl = target.url();
        // [ts] return (target.type() == "service_worker" &&
        // [ts] targetUrl.startsWith("chrome-extension://" + _.id));
        // [ts] });
        // [ts] const workers = await joinAll(extensionWorkers.map(async (target) => { // migrated: Promise.all -> joinAll
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] return await target.worker();
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (err) {)
        // [ts] if (_._priv_canIgnoreError(err)) {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] return null;
        // [ts] }
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw err;)
        // [ts] }
        // [ts] }));
        // [ts] return workers.filter((worker) => {
        // [ts] return worker != null;
        // [ts] });
    }
    pub async fn pages(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const targets = _._priv_browser.targets();
        // [ts] const extensionPages = targets.filter((target) => {
        // [ts] const targetUrl = target.url();
        // [ts] return ((target.type() == "page" || target.type() == "background_page") &&
        // [ts] targetUrl.startsWith("chrome-extension://" + _.id));
        // [ts] });
        // [ts] const pages = await joinAll(extensionPages.map(async (target) => { // migrated: Promise.all -> joinAll
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] return await target.asPage();
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (err) {)
        // [ts] if (_._priv_canIgnoreError(err)) {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] return null;
        // [ts] }
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw err;)
        // [ts] }
        // [ts] }));
        // [ts] return pages.filter((page) => {
        // [ts] return page != null;
        // [ts] });
    }
    pub async fn triggerAction(page: JsVal) {
        await _._priv_browser._connection.send("Extensions.triggerAction", {
            id: _.id,
            targetId: page._tabId,
        });
    }
    fn _priv_canIgnoreError(error: auto) {
        return (isErrorLike(error) &&
            (isTargetClosedError(error) ||
                error.message.includes("No target with given id found")));
    }
}

export { CdpExtension };
