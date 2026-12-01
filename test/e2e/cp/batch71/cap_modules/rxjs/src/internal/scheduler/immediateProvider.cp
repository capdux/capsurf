// Migrated from TypeScript (src/internal/scheduler/immediateProvider.ts) via cap from -ts

import { Immediate } from "../util/Immediate.cp";
// [cap-migrate] import { TimerHandle } from "./timerHandle.cp";
const { setImmediate, clearImmediate } = Immediate;

type SetImmediateFunction = string; // TODO(cap-migrate): complex TS conditional/mapped type
type ClearImmediateFunction = string; // TODO(cap-migrate): complex TS conditional/mapped type

struct ImmediateProvider {
  setImmediate: SetImmediateFunction;
  clearImmediate: ClearImmediateFunction;
  delegate: string = "";
    // [ts-iface] | { (flattened nested inline type)
        // [ts-skip] setImmediate: SetImmediateFunction;
        // [ts-skip] clearImmediate: ClearImmediateFunction;
      // [ts-skip] }
    // [ts-iface] | undefined;
}

// TODO(cap-migrate): refine TS statement
// [ts] pub const immediateProvider: ImmediateProvider = {
// When accessing the delegate, use the variable rather than `this` so that
// the functions can be called without being bound to the provider.
// [ts] setImmediate: (args) => {
// [ts] const { delegate } = immediateProvider;
// [ts] return (delegate?.setImmediate || setImmediate)(...args);
// [ts] },
// [ts] clearImmediate: (handle) => {
// [ts] const { delegate } = immediateProvider;
// [ts] return (delegate?.clearImmediate || clearImmediate)(handle);
// [ts] },
// [ts] delegate: null,
// [ts] };
