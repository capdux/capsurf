// Migrated from TypeScript (src/internal/scheduler/intervalProvider.ts) via cap from -ts

// [cap-migrate] import { TimerHandle } from "./timerHandle.cp";
type SetIntervalFunction = string; // TODO(cap-migrate): complex TS conditional/mapped type
type ClearIntervalFunction = string; // TODO(cap-migrate): complex TS conditional/mapped type

struct IntervalProvider {
  setInterval: SetIntervalFunction;
  clearInterval: ClearIntervalFunction;
  delegate: string = "";
    // [ts-iface] | { (flattened nested inline type)
        // [ts-skip] setInterval: SetIntervalFunction;
        // [ts-skip] clearInterval: ClearIntervalFunction;
      // [ts-skip] }
    // [ts-iface] | undefined;
}

// TODO(cap-migrate): refine TS statement
// [ts] pub const intervalProvider: IntervalProvider = {
// When accessing the delegate, use the variable rather than `this` so that
// the functions can be called without being bound to the provider.
// [ts] setInterval: (handler, timeout, args) => {
// [ts] const { delegate } = intervalProvider;
// [ts] if (delegate?.setInterval) {
// [ts] return delegate.setInterval(handler, timeout, ...args);
// [ts] }
// [ts] return setInterval(handler, timeout, ...args);
// [ts] },
// [ts] clearInterval: (handle) => {
// [ts] const { delegate } = intervalProvider;
// [ts] return (delegate?.clearInterval || clearInterval)(handle);
// [ts] },
// [ts] delegate: null,
// [ts] };
