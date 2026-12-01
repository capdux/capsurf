// Migrated from TypeScript (src/internal/operators/scanInternals.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { Subscriber } from "../Subscriber.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";

/**
 * A basic scan operation. This is used for `scan` and `reduce`.
 * @param accumulator The accumulator to use
 * @param seed The seed value for the state to accumulate
 * @param hasSeed Whether or not a seed was provided
 * @param emitOnNext Whether or not to emit the state on next
 * @param emitBeforeComplete Whether or not to emit the before completion
 */

// TODO(cap-migrate): refine TS function
// [ts] pub fn scanInternals<V, A, S>(accumulator: string = > A, seed: S, hasSeed: bool, emitOnNext: bool, emitBeforeComplete: bool? = null) {
// [ts] return (source, subscriber) => {
// Whether or not we have state yet. This will only be
// false before the first value arrives if we didn't get
// a seed value.
// [ts] let hasState = hasSeed;
// The state that we're tracking, starting with the seed,
// if there is one, and then updated by the return value
// from the accumulator on each emission.
// [ts] let state: string = seed;
// An index to pass to the accumulator function.
// [ts] let index = 0;
// Subscribe to our source. All errors and completions are passed through.
// [ts] source.subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (value) => {
// Always increment the index.
// [ts] const i = index++;
// Set the state
// [ts] state = hasState ? // We already have state, so we can get the new state from the accumulator
// [ts] accumulator(state, value, i) : // We didn't have state yet, a seed value was not provided, so
// we set the state to the first value, and mark that we have state now
// [ts] ((hasState = true), value);
// Maybe send it to the consumer.
// [ts] emitOnNext && subscriber.next(state);
// [ts] },
// If an onComplete was given, call it, otherwise
// just pass through the complete notification to the consumer.
// [ts] emitBeforeComplete &&
// [ts] (() => {
// [ts] hasState && subscriber.next(state);
// [ts] subscriber.complete();
// [ts] })
// [ts] )
// [ts] );
// [ts] };
// [ts] }
