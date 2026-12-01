// Migrated from TypeScript (lib/puppeteer-core/common/ConsoleMessage.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2020 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * ConsoleMessage objects are dispatched by page via the 'console' event.
 * @public
 */
class ConsoleMessage {

    _priv_type: string = "";
    _priv_text: string = "";
    _priv_args: string = "";
    _priv_stackTraceLocations: string = "";
    _priv_frame: string = "";
    _priv_rawStackTrace: string = "";
    _priv_targetId: string = "";
    /**
     * @internal
     */
    pub static fn init(type: JsVal, text: JsVal, args: JsVal, stackTraceLocations: JsVal, frame: JsVal, rawStackTrace: JsVal, targetId: JsVal): ConsoleMessage {
        // TODO(cap-migrate): refine TS body
        // [ts] let self_val: ConsoleMessage = ConsoleMessage{};
        // [ts] self_val._priv_type = type;
        // [ts] self_val._priv_text = text;
        // [ts] self_val._priv_args = args;
        // [ts] self_val._priv_stackTraceLocations = stackTraceLocations;
        // [ts] self_val._priv_frame = frame;
        // [ts] self_val._priv_rawStackTrace = rawStackTrace;
        // [ts] self_val._priv_targetId = targetId;
        // [ts] return self_val;
    }
    /**
     * The type of the console message.
     */
    pub fn type(): JsVal {
        return _._priv_type;
    }
    /**
     * The text of the console message.
     */
    pub fn text(): JsVal {
        return _._priv_text;
    }
    /**
     * An array of arguments passed to the console.
     */
    pub fn args(): JsVal {
        return _._priv_args;
    }
    /**
     * The location of the console message.
     */
    pub fn location(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return (_._priv_stackTraceLocations[0] ??
        // [ts] (if (_._priv_frame) { url: _._priv_frame.url() } else {}));
    }
    /**
     * The array of locations on the stack of the console message.
     */
    pub fn stackTrace(): JsVal {
        return _._priv_stackTraceLocations;
    }
    /**
     * The underlying protocol stack trace if available.
     *
     * @internal
     */
    pub fn _rawStackTrace(): JsVal {
        return _._priv_rawStackTrace;
    }
    /**
     * The targetId from which this console message originated.
     *
     * @internal
     */
    pub fn _targetId(): JsVal {
        return _._priv_targetId;
    }
}

export { ConsoleMessage };
