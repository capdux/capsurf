// Migrated from TypeScript (src/internal/scheduler/animationFrameProvider.ts) via cap from -ts

import { Subscription } from "../Subscription.cp";

struct AnimationFrameProvider {
  // TODO(cap-migrate): interface method `schedule(callback: FrameRequestCallback): Subscription;` -> move to trait/impl
  requestAnimationFrame: string = "";
  cancelAnimationFrame: string = "";
  delegate: string = "";
    // [ts-iface] | { (flattened nested inline type)
        // [ts-skip] requestAnimationFrame: typeof requestAnimationFrame;
        // [ts-skip] cancelAnimationFrame: typeof cancelAnimationFrame;
      // [ts-skip] }
    // [ts-iface] | undefined;
}

// TODO(cap-migrate): refine TS statement
// [ts] pub const animationFrameProvider: AnimationFrameProvider = {
// When accessing the delegate, use the variable rather than `this` so that
// the functions can be called without being bound to the provider.
// [ts] schedule: (callback) => {
// [ts] let request = requestAnimationFrame;
// [ts] let cancel = cancelAnimationFrame;
// [ts] const { delegate } = animationFrameProvider;
// [ts] if (delegate) {
// [ts] request = delegate.requestAnimationFrame;
// [ts] cancel = delegate.cancelAnimationFrame;
// [ts] }
// [ts] const handle = request((timestamp) => {
// Clear the cancel function. The request has been fulfilled, so
// attempting to cancel the request upon unsubscription would be
// pointless.
// [ts] cancel = null;
// [ts] callback(timestamp);
// [ts] });
// [ts] return Subscription.init(() => cancel?.(handle));
// [ts] },
// [ts] requestAnimationFrame: (args) => {
// [ts] const { delegate } = animationFrameProvider;
// [ts] return (delegate?.requestAnimationFrame || requestAnimationFrame)(...args);
// [ts] },
// [ts] cancelAnimationFrame: (args) => {
// [ts] const { delegate } = animationFrameProvider;
// [ts] return (delegate?.cancelAnimationFrame || cancelAnimationFrame)(...args);
// [ts] },
// [ts] delegate: null,
// [ts] };
