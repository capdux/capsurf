// Migrated from TypeScript (lib/puppeteer-core/cdp/JSHandle.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { JSHandle } from "../api/JSHandle.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { valueFromPrimitiveRemoteObject } from "./utils.cp";

/**
 * @license
 * Copyright 2019 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class CdpJSHandle extends JSHandle {

    _priv_disposed: string = false;
    _priv_remoteObject: string = "";
    _priv_world: string = "";
    _priv_logger: string = "";
    pub static fn init(world: JsVal, remoteObject: JsVal, logger: JsVal): CdpJSHandle {
        let self_val: CdpJSHandle = CdpJSHandle{};
        // [cap-migrate] super(logger);
        self_val._priv_world = world;
        self_val._priv_remoteObject = remoteObject;
        self_val._priv_logger = logger;
        return self_val;
    }
    pub fn get_disposed(): JsVal {
        return _._priv_disposed;
    }
    pub fn get_realm(): JsVal {
        return _._priv_world;
    }
    pub fn get_client(): JsVal {
        return _.realm.environment.client;
    }
    pub async fn jsonValue(): JsVal {
        if (!_._priv_remoteObject.objectId) {
            return valueFromPrimitiveRemoteObject(_._priv_remoteObject);
        }
        const value = await _.evaluate(object => {
            return object;
        });
        if (value == null) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('Could not serialize referenced object');)
        }
        return value;
    }
    /**
     * Either `null` or the handle itself if the handle is an
     * instance of {@link ElementHandle}.
     */
    pub fn asElement(): JsVal {
        return null;
    }
    pub async fn dispose(*_) {
        if (_._priv_disposed) {
            return;
        }
        _._priv_disposed = true;
        await releaseObject(_.client, _._priv_remoteObject, _._priv_logger);
    }
    pub fn toString(): string {
        // TODO(cap-migrate): refine TS body
        // [ts] if (!_._priv_remoteObject.objectId) {
        // [ts] return "JSHandle:" + valueFromPrimitiveRemoteObject(_._priv_remoteObject);
        // [ts] }
        // [ts] const type = _._priv_remoteObject.subtype || _._priv_remoteObject.type;
        // [ts] return "JSHandle@" + type;
    }
    pub fn get_id(): JsVal {
        return _._priv_remoteObject.objectId;
    }
    pub fn remoteObject(): JsVal {
        return _._priv_remoteObject;
    }
    pub async fn getProperties(): JsVal {
        // We use Runtime.getProperties rather than iterative version for
        // improved performance as it allows getting everything at once.
        const response = await _.client.send("Runtime.getProperties", {
            objectId: _._priv_remoteObject.objectId,
            ownProperties: true,
        });
        const result = Map.init();
        for (const property of response.result) {
            if (!property.enumerable || !property.value) {
                continue;
            }
            result.set(property.name, _._priv_world.createCdpHandle(property.value));
        }
        return result;
    }
}
/**
 * @internal
 */
async fn releaseObject(client: CDPSession, remoteObject: Protocol.Runtime.RemoteObject, logger: Logger) {
    // TODO(cap-migrate): refine TS body
    // [ts] if (!remoteObject.objectId) {
    // [ts] return;
    // [ts] }
    // [ts] await client
    // [ts] .send("Runtime.releaseObject", { objectId: remoteObject.objectId })
    // [ts] .catch(error => {
    // Exceptions might happen in case of a page been navigated or closed.
    // Swallow these since they are harmless and we don't leak anything in this case.
    // [ts] logger?.(DEBUG_PREFIXES.error)?.(error);
    // [ts] });
}

export { CdpJSHandle, releaseObject };
