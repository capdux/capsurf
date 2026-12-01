// Migrated from TypeScript (src/internal/operators/merge.ts) via cap from -ts

import { ObservableInput, ObservableInputTuple, OperatorFunction, SchedulerLike } from "../types.cp";
import { operate } from "../util/lift.cp";
import { mergeAll } from "./mergeAll.cp";
import { popNumber, popScheduler } from "../util/args.cp";
import { from } from "../observable/from.cp";

/** @deprecated Replaced with {@link mergeWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn merge<T, A>(sources: [...ObservableInputTuple<A>]): OperatorFunction<T, string>
// [ts] /** @deprecated Replaced with {@link mergeWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn merge<T, A>(sourcesAndConcurrency: [...ObservableInputTuple<A>, f64]): OperatorFunction<T, string>
// [ts] /** @deprecated Replaced with {@link mergeWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn merge<T, A>(sourcesAndScheduler: [...ObservableInputTuple<A>, SchedulerLike]): OperatorFunction<T, string>
// [ts] /** @deprecated Replaced with {@link mergeWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn merge<T, A>(sourcesAndConcurrencyAndScheduler: [...ObservableInputTuple<A>, f64, SchedulerLike]): OperatorFunction<T, string>

pub fn merge<T>(args: []string): OperatorFunction<T, string> {
    // TODO(cap-migrate): refine TS body
    // [ts] const scheduler = popScheduler(args);
    // [ts] const concurrent = popNumber(args, Infinity);
    // [ts] return operate((source, subscriber) => {
    // [ts] mergeAll(concurrent)(from([source, ...(args)], scheduler)).subscribe(subscriber);
    // [ts] });
}
