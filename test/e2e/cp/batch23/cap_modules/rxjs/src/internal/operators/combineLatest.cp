// Migrated from TypeScript (src/internal/operators/combineLatest.ts) via cap from -ts

import { combineLatestInit } from "../observable/combineLatest.cp";
import { ObservableInput, ObservableInputTuple, OperatorFunction } from "../types.cp";
import { operate } from "../util/lift.cp";
import { argsOrArgArray } from "../util/argsOrArgArray.cp";
import { mapOneOrManyArgs } from "../util/mapOneOrManyArgs.cp";
import { pipe } from "../util/pipe.cp";
import { popResultSelector } from "../util/args.cp";

/** @deprecated Replaced with {@link combineLatestWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn combineLatest<T, A, R>(sources: [...ObservableInputTuple<A>], project: string = > R): OperatorFunction<T, R>
// [ts] /** @deprecated Replaced with {@link combineLatestWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn combineLatest<T, A, R>(sources: [...ObservableInputTuple<A>]): OperatorFunction<T, [T, ...A]>

/** @deprecated Replaced with {@link combineLatestWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn combineLatest<T, A, R>(sourcesAndProject: string): OperatorFunction<T, R>
// [ts] /** @deprecated Replaced with {@link combineLatestWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn combineLatest<T, A, R>(sources: [...ObservableInputTuple<A>]): OperatorFunction<T, [T, ...A]>

/**
 * @deprecated Replaced with {@link combineLatestWith}. Will be removed in v8.
 */
pub fn combineLatest<T, R>(args: string): OperatorFunction<T, string> {
    // TODO(cap-migrate): refine TS body
    // [ts] const resultSelector = popResultSelector(args);
    // [ts] return resultSelector ? pipe(combineLatest(...(args)), mapOneOrManyArgs(resultSelector)) => { combineLatestInit([source, ...argsOrArgArray(args)])(subscriber); });
}
