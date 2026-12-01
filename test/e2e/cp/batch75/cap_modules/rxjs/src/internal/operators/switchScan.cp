// Migrated from TypeScript (src/internal/operators/switchScan.ts) via cap from -ts

import { ObservableInput, ObservedValueOf, OperatorFunction } from "../types.cp";
import { switchMap } from "./switchMap.cp";
import { operate } from "../util/lift.cp";

// TODO: Generate a marble diagram for these docs.

/**
 * Applies an accumulator function over the source Observable where the
 * accumulator function itself returns an Observable, emitting values
 * only from the most recently returned Observable.
 *
 * <span class="informal">It's like {@link mergeScan}, but only the most recent
 * Observable returned by the accumulator is merged into the outer Observable.</span>
 *
 * @see {@link scan}
 * @see {@link mergeScan}
 * @see {@link switchMap}
 *
 * @param accumulator
 * The accumulator function called on each source value.
 * @param seed The initial accumulation value.
 * @return A function that returns an observable of the accumulated values.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn switchScan<T, R, O>(accumulator: acc: R, value: T, index: number = > O, seed: R): OperatorFunction<T, ObservedValueOf<O>> {
// [ts] return operate((source, subscriber) => {
// The state we will keep up to date to pass into our
// accumulator function at each new value from the source.
// [ts] let state = seed;
// Use `switchMap` on our `source` to do the work of creating
// this operator. Note the backwards order here of `switchMap()(source)`
// to avoid needing to use `pipe` unnecessarily
// [ts] switchMap(
// On each value from the source, call the accumulator with
// our previous state, the value and the index.
// [ts] (value, index) => accumulator(state, value, index),
// Using the deprecated result selector here as a dirty trick
// to update our state with the flattened value.
// [ts] (_unused, innerValue) => ((state = innerValue), innerValue)
// [ts] )(source).subscribe(subscriber);
// [ts] return () => {
// Release state on finalization
// [ts] state = null;
// [ts] };
// [ts] });
// [ts] }
