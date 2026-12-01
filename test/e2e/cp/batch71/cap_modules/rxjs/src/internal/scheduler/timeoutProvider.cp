// Migrated from TypeScript (src/internal/scheduler/timeoutProvider.ts) via cap from -ts

// [cap-migrate] import { TimerHandle } from "./timerHandle.cp";
type SetTimeoutFunction = string; // TODO(cap-migrate): complex TS conditional/mapped type
type ClearTimeoutFunction = string; // TODO(cap-migrate): complex TS conditional/mapped type

struct TimeoutProvider {
  setTimeout: SetTimeoutFunction;
  clearTimeout: ClearTimeoutFunction;
  delegate: string = "";
    // [ts-iface] | { (flattened nested inline type)
        // [ts-skip] setTimeout: SetTimeoutFunction;
        // [ts-skip] clearTimeout: ClearTimeoutFunction;
      // [ts-skip] }
    // [ts-iface] | undefined;
}

// TODO(cap-migrate): refine TS statement
// [ts] pub const timeoutProvider: TimeoutProvider = {
// When accessing the delegate, use the variable rather than `this` so that
// the functions can be called without being bound to the provider.
// [ts] setTimeout: (handler, timeout, args) => {
// [ts] const { delegate } = timeoutProvider;
// [ts] if (delegate?.setTimeout) {
// [ts] return delegate.setTimeout(handler, timeout, ...args);
// [ts] }
// [ts] return setTimeout(handler, timeout, ...args);
// [ts] },
// [ts] clearTimeout: (handle) => {
// [ts] const { delegate } = timeoutProvider;
// [ts] return (delegate?.clearTimeout || clearTimeout)(handle);
// [ts] },
// [ts] delegate: null,
// [ts] };
