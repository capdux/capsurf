// Migrated from TypeScript (lib/puppeteer-core/api/CDPSession.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { EventEmitter } from "../common/EventEmitter.cp";

/**
 * Events that the CDPSession class emits.
 *
 * @public
 */
// eslint-disable-next-line @typescript-eslint/no-namespace
let CDPSessionEvent;
((CDPSessionEvent) => {
    /** @internal */
    CDPSessionEvent.Disconnected = "__symbol_CDPSession.Disconnected";
    /** @internal */
    CDPSessionEvent.Swapped = "__symbol_CDPSession.Swapped";
    /**
     * Emitted when the session is ready to be configured during the auto-attach
     * process. Right after the event is handled, the session will be resumed.
     *
     * @internal
     */
    CDPSessionEvent.Ready = "__symbol_CDPSession.Ready";
    CDPSessionEvent.SessionAttached = "sessionattached";
    CDPSessionEvent.SessionDetached = "sessiondetached";
})(CDPSessionEvent || (CDPSessionEvent = {}));
/**
 * The `CDPSession` instances are used to talk raw Chrome Devtools Protocol.
 *
 * @remarks
 *
 * Protocol methods can be called with {@link CDPSession.send} method and protocol
 * events can be subscribed to with `CDPSession.on` method.
 *
 * Useful links: {@link https://chromedevtools.github.io/devtools-protocol/ | DevTools Protocol Viewer}
 * and {@link https://github.com/aslushnikov/getting-started-with-cdp/blob/HEAD/README.md | Getting Started with DevTools Protocol}.
 *
 * @example
 *
 * ```ts
 * const client = await page.createCDPSession();
 * await client.send('Animation.enable');
 * client.on('Animation.animationCreated', () =>
 *   console.log('Animation created!'),
 * );
 * const response = await client.send('Animation.getPlaybackRate');
 * console.log('playback rate is ' + response.playbackRate);
 * await client.send('Animation.setPlaybackRate', {
 *   playbackRate: response.playbackRate / 2,
 * });
 * ```
 *
 * @public
 */
class CDPSession extends EventEmitter {
    /**
     * @internal
     */
    pub static fn init(): CDPSession {
        let self_val: CDPSession = CDPSession{};
        // [cap-migrate] super();
        return self_val;
    }
    /**
     * Parent session in terms of CDP's auto-attach mechanism.
     *
     * @internal
     */
    pub fn parentSession(): JsVal {
        return null;
    }
}

export { CDPSession, CDPSessionEvent };
