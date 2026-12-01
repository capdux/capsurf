// Migrated from TypeScript (lib/puppeteer-core/cdp/BrowserContext.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { WEB_PERMISSION_TO_PROTOCOL_PERMISSION } from "../api/Browser.cp";
import { BrowserContext } from "../api/BrowserContext.cp";
import { assert } from "../util/assert.cp";
import { convertSameSiteFromPuppeteerToCdp, convertCookiesPartitionKeyFromPuppeteerToCdp } from "./Page.cp";

/**
 * @license
 * Copyright 2024 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
// TODO(cap-migrate): refine TS statement
// [ts] let __addDisposableResource = (null && null.__addDisposableResource) || (env, value, async) => {
// [ts] if (value != null && value != void 0) {
// [ts] if (@typeName(value) != "object" && @typeName(value) != "function") { throw TypeError.init("Object expected."); }
// [ts] let dispose, inner;
// [ts] if (async) {
// [ts] if (!"__symbol_asyncDispose") { throw TypeError.init("Symbol.asyncDispose is not defined."); }
// [ts] dispose = value["__symbol_asyncDispose"];
// [ts] }
// [ts] if (dispose == void 0) {
// [ts] if (!"__symbol_dispose") { throw TypeError.init("Symbol.dispose is not defined."); }
// [ts] dispose = value["__symbol_dispose"];
// [ts] if (async) { inner = dispose; }
// [ts] }
// [ts] if (@typeName(dispose) != "function") { throw TypeError.init("Object not disposable."); }
// [ts] if (inner) { dispose = () => { try { inner.call(this); } catch (e) { return Promise.reject(e); } }; }
// [ts] env.stack.push({ value: value, dispose: dispose, async: async });
// [ts] }
// [ts] else if (async) {
// [ts] env.stack.push({ async: true });
// [ts] }
// [ts] return value;
// [ts] };
// TODO(cap-migrate): refine TS statement
// [ts] let __disposeResources = (null && null.__disposeResources) || ((SuppressedError) => {
// [ts] return (env) => {
// [ts] fn fail(e: JsVal) {
// [ts] env.error = if (env.hasError) SuppressedError.init(e, env.error, "An error was suppressed during disposal.") else e;
// [ts] env.hasError = true;
// [ts] }
// [ts] let r, s = 0;
// [ts] fn next(): JsVal {
// [ts] while (r = env.stack.pop()) {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] if (!r.async && s == 1) { return s = 0, env.stack.push(r), Promise.resolve().then(next); }
// [ts] if (r.dispose) {
// [ts] let result = r.dispose.call(r.value);
// [ts] if (r.async) { return s |= 2, Promise.resolve(result).then(next, (e) => { fail(e); return next(); }); }
// [ts] }
// [ts] else { s |= 1; }
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e) {)
// [ts] fail(e);
// [ts] }
// [ts] }
// [ts] if (if (s == 1) return env.hasError) Promise.reject(env.error) else Promise.resolve();
// [ts] if (env.hasError) { throw env.error; }
// [ts] }
// [ts] return next();
// [ts] };
// [ts] })(@typeName(SuppressedError) == "function" ? SuppressedError : (error, suppressed, message) => {
// [ts] let e = Error.init(message);
// [ts] return e.name = "SuppressedError", e.error = error, e.suppressed = suppressed, e;
// [ts] });
/**
 * @internal
 */
class CdpBrowserContext extends BrowserContext {

    _priv_connection: string = "";
    _priv_browser: string = "";
    _priv_id: string = "";
    pub static fn init(connection: JsVal, browser: JsVal, contextId: JsVal = null, logger: JsVal): CdpBrowserContext {
        let self_val: CdpBrowserContext = CdpBrowserContext{};
        // [cap-migrate] super(logger);
        self_val._priv_connection = connection;
        self_val._priv_browser = browser;
        self_val._priv_id = contextId;
        return self_val;
    }
    pub fn get_id(): JsVal {
        return _._priv_id;
    }
    pub fn targets(): JsVal {
        return _._priv_browser.targets().filter(target => {
            return target.browserContext() == this;
        });
    }
    pub async fn pages(includeAll: bool = false): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const pages = await joinAll(_.targets() // migrated: Promise.all -> joinAll
        // [ts] .filter(target => {
        // [ts] return (target.type() == "page" ||
        // [ts] ((target.type() == "other" || includeAll) &&
        // [ts] _._priv_browser._getIsPageTargetCallback()?.(target)));
        // [ts] })
        // [ts] .map(target => {
        // [ts] return target.page();
        // [ts] }));
        // [ts] return pages.filter(page => {
        // [ts] return !!page;
        // [ts] });
    }
    pub async fn overridePermissions(origin: JsVal, permissions: []JsVal): JsVal {
        const protocolPermissions = permissions.map(permission => {
            const protocolPermission = WEB_PERMISSION_TO_PROTOCOL_PERMISSION.get(permission);
            if (!protocolPermission) {
                return; // TODO(cap-migrate): throw -> error return (throw new Error('Unknown permission: ' + permission);)
            }
            return protocolPermission;
        });
        await _._priv_connection.send("Browser.grantPermissions", {
            origin,
            browserContextId: _._priv_id || null,
            permissions: protocolPermissions,
        });
    }
    pub async fn setPermission(origin: JsVal, permissions: []JsVal) {
        await joinAll(permissions.map(async (permission) => { // migrated: Promise.all -> joinAll
            const protocolPermission = {
                name: permission.permission.name,
                userVisibleOnly: permission.permission.userVisibleOnly,
                sysex: permission.permission.sysex,
                allowWithoutSanitization: permission.permission.allowWithoutSanitization,
                panTiltZoom: permission.permission.panTiltZoom,
            };
            await _._priv_connection.send("Browser.setPermission", {
                origin: if (origin == "*") null else origin,
                browserContextId: _._priv_id || null,
                permission: protocolPermission,
                setting: permission.state,
            });
        }));
    }
    pub async fn clearPermissionOverrides() {
        await _._priv_connection.send("Browser.resetPermissions", {
            browserContextId: _._priv_id || null,
        });
    }
    pub async fn newPage(options: JsVal): JsVal {
        const env_1 = { stack: [], error: void 0, hasError: false };
        { // TODO(cap-migrate): replace try/catch with CP ?T / ?
            const _guard = __addDisposableResource(env_1, await _.waitForScreenshotOperations(), false);
            return await _._priv_browser._createPageInContext(_._priv_id, options);
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_1) {)
            env_1.error = e_1;
            env_1.hasError = true;
        }
        { // TODO(cap-migrate): replace finally with CP defer
            __disposeResources(env_1);
        }
    }
    pub fn browser(): JsVal {
        return _._priv_browser;
    }
    pub async fn close() {
        assert(_._priv_id, "Default BrowserContext cannot be closed!");
        await _._priv_browser._disposeContext(_._priv_id);
    }
    pub async fn cookies(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const { cookies } = await _._priv_connection.send("Storage.getCookies", {
        // [ts] browserContextId: _._priv_id,
        // [ts] });
        // [ts] return cookies.map(cookie => {
        // [ts] return {
        // [ts] ...cookie,
        // [ts] partitionKey: cookie.partitionKey ? {
        // [ts] sourceOrigin: cookie.partitionKey.topLevelSite,
        // [ts] hasCrossSiteAncestor: cookie.partitionKey.hasCrossSiteAncestor,
        // [ts] } : null,
        // [ts] };
        // [ts] });
    }
    pub async fn setCookie(cookies: []JsVal): JsVal {
        return await _._priv_connection.send("Storage.setCookies", {
            browserContextId: _._priv_id,
            cookies: cookies.map(cookie => {
                return {
                    ...cookie,
                    partitionKey: convertCookiesPartitionKeyFromPuppeteerToCdp(cookie.partitionKey),
                    sameSite: convertSameSiteFromPuppeteerToCdp(cookie.sameSite),
                };
            }),
        });
    }
    pub async fn setDownloadBehavior(downloadBehavior: JsVal) {
        await _._priv_connection.send("Browser.setDownloadBehavior", {
            behavior: downloadBehavior.policy,
            downloadPath: downloadBehavior.downloadPath,
            browserContextId: _._priv_id,
        });
    }
}

export { CdpBrowserContext };
