// Migrated from TypeScript (src/internal/operators/concat.ts) via cap from -ts

import { ObservableInputTuple, OperatorFunction, SchedulerLike } from "../types.cp";
import { operate } from "../util/lift.cp";
import { concatAll } from "./concatAll.cp";
import { popScheduler } from "../util/args.cp";
import { from } from "../observable/from.cp";

/** @deprecated Replaced with {@link concatWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn concat<T, A>(sources: [...ObservableInputTuple<A>]): OperatorFunction<T, string>
// [ts] /** @deprecated Replaced with {@link concatWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn concat<T, A>(sourcesAndScheduler: [...ObservableInputTuple<A>, SchedulerLike]): OperatorFunction<T, string>

/**
 * @deprecated Replaced with {@link concatWith}. Will be removed in v8.
 */
pub fn concat<T, R>(args: []string): OperatorFunction<T, R> {
    // TODO(cap-migrate): refine TS body
    // [ts] const scheduler = popScheduler(args);
    // [ts] return operate((source, subscriber) => {
    // [ts] concatAll()(from([source, ...args], scheduler)).subscribe(subscriber);
    // [ts] });
}
