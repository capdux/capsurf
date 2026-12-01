// Migrated from TypeScript (lib/puppeteer-core/common/Errors.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2018 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * The base class for all Puppeteer-specific errors
 *
 * @public
 */
class PuppeteerError {

    /**
     * @internal
     */
    pub static fn init(message: JsVal, options: JsVal): PuppeteerError {
        let self_val: PuppeteerError = PuppeteerError{};
        // [cap-migrate] super(message, options);
        self_val.name = self_val.constructor.name;
        return self_val;
    }
    /**
     * @internal
     */
    // TODO(cap-migrate): interface method `get [Symbol.toStringTag]() {` -> move to trait/impl
        // TODO(cap-migrate): refine TS class member
        // [ts] return _.constructor.name;
    
}
// TODO(cap-migrate): refine TS statement
// [ts] }
/**
 * TimeoutError is emitted whenever certain operations are terminated due to
 * timeout.
 *
 * @remarks
 * Example operations are {@link Page.waitForSelector | page.waitForSelector} or
 * {@link PuppeteerNode.launch | puppeteer.launch}.
 *
 * @public
 */
class TimeoutError extends PuppeteerError {
}
/**
 * TouchError is thrown when an attempt is made to move or end a touch that does
 * not exist.
 * @public
 */
class TouchError extends PuppeteerError {
}
/**
 * ProtocolError is emitted whenever there is an error from the protocol.
 *
 * @public
 */
class ProtocolError extends PuppeteerError {
    _priv_code: string = "";
    _priv_originalMessage: string = "";
    pub fn set_code(*_, code: JsVal) {
        _._priv_code = code;
    }
    /**
     * @readonly
     * @public
     */
    pub fn get_code(): JsVal {
        return _._priv_code;
    }
    pub fn set_originalMessage(*_, originalMessage: JsVal) {
        _._priv_originalMessage = originalMessage;
    }
    /**
     * @readonly
     * @public
     */
    pub fn get_originalMessage(): JsVal {
        return _._priv_originalMessage;
    }
}
/**
 * Puppeteer will throw this error if a method is not
 * supported by the currently used protocol
 *
 * @public
 */
class UnsupportedOperation extends PuppeteerError {
}
/**
 * @internal
 */
class TargetCloseError extends ProtocolError {
}
/**
 * Thrown if underlying protocol connection has been closed.
 *
 * @public
 */
class ConnectionClosedError extends ProtocolError {
}

export { ConnectionClosedError, ProtocolError, PuppeteerError, TargetCloseError, TimeoutError, TouchError, UnsupportedOperation };
