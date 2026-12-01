// Migrated from TypeScript (src/internal/operators/sequenceEqual.ts) via cap from -ts

import { OperatorFunction, ObservableInput } from "../types.cp";
import { operate } from "../util/lift.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";
import { innerFrom } from "../observable/innerFrom.cp";

/**
 * Compares all values of two observables in sequence using an optional comparator function
 * and returns an observable of a single boolean value representing whether or not the two sequences
 * are equal.
 *
 * <span class="informal">Checks to see of all values emitted by both observables are equal, in order.</span>
 *
 * ![](sequenceEqual.png)
 *
 * `sequenceEqual` subscribes to source observable and `compareTo` `ObservableInput` (that internally
 * gets converted to an observable) and buffers incoming values from each observable. Whenever either
 * observable emits a value, the value is buffered and the buffers are shifted and compared from the bottom
 * up; If any value pair doesn't match, the returned observable will emit `false` and complete. If one of the
 * observables completes, the operator will wait for the other observable to complete; If the other
 * observable emits before completing, the returned observable will emit `false` and complete. If one observable never
 * completes or emits after the other completes, the returned observable will never complete.
 *
 * ## Example
 *
 * Figure out if the Konami code matches
 *
 * ```ts
 * import { from, fromEvent, map, bufferCount, mergeMap, sequenceEqual } from 'rxjs';
 *
 * const codes = from([
 *   'ArrowUp',
 *   'ArrowUp',
 *   'ArrowDown',
 *   'ArrowDown',
 *   'ArrowLeft',
 *   'ArrowRight',
 *   'ArrowLeft',
 *   'ArrowRight',
 *   'KeyB',
 *   'KeyA',
 *   'Enter', // no start key, clearly.
 * ]);
 *
 * const keys = fromEvent<KeyboardEvent>(document, 'keyup').pipe(map(e => e.code));
 * const matches = keys.pipe(
 *   bufferCount(11, 1),
 *   mergeMap(last11 => from(last11).pipe(sequenceEqual(codes)))
 * );
 * matches.subscribe(matched => console.log('Successful cheat at Contra? ', matched));
 * ```
 *
 * @see {@link combineLatest}
 * @see {@link zip}
 * @see {@link withLatestFrom}
 *
 * @param compareTo The `ObservableInput` sequence to compare the source sequence to.
 * @param comparator An optional function to compare each value pair.
 *
 * @return A function that returns an Observable that emits a single boolean
 * value representing whether or not the values emitted by the source
 * Observable and provided `ObservableInput` were equal in sequence.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn sequenceEqual<T>(compareTo: ObservableInput<T>, comparator: a: T, b: T = > boolean = (a, b) = > a =  =  = b): OperatorFunction<T, bool> {
// [ts] return operate((source, subscriber) => {
// The state for the source observable
// [ts] const aState = createState();
// The state for the compareTo observable;
// [ts] const bState = createState();
// [ts] /** A utility to emit and complete */
// [ts] const emit = (isEqual) => {
// [ts] subscriber.next(isEqual);
// [ts] subscriber.complete();
// [ts] };
// [ts] /**
// [ts] * Creates a subscriber that subscribes to one of the sources, and compares its collected
// [ts] * state -- `selfState` -- to the other source's collected state -- `otherState`. This
// [ts] * is used for both streams.
// [ts] */
// [ts] const createSubscriber = (selfState, otherState) => {
// [ts] const sequenceEqualSubscriber = createOperatorSubscriber(
// [ts] subscriber,
// [ts] (a) => {
// [ts] const { buffer, complete } = otherState;
// [ts] if (buffer.length == 0) {
// If there's no values in the other buffer
// and the other stream is complete, we know
// this isn't a match, because we got one more value.
// Otherwise, we push onto our buffer, so when the other
// stream emits, it can pull this value off our buffer and check it
// at the appropriate time.
// [ts] if (complete) emit(false) else selfState.buffer.push(a);
// [ts] } else {
// If the other stream *does* have values in its buffer,
// pull the oldest one off so we can compare it to what we
// just got. If it wasn't a match, emit `false` and complete.
// [ts] !comparator(a, buffer.shift()) && emit(false);
// [ts] }
// [ts] },
// [ts] () => {
// Or observable completed
// [ts] selfState.complete = true;
// [ts] const { complete, buffer } = otherState;
// If the other observable is also complete, and there's
// still stuff left in their buffer, it doesn't match, if their
// buffer is empty, then it does match. This is because we can't
// possibly get more values here anymore.
// [ts] complete && emit(buffer.length == 0);
// Be sure to clean up our stream as soon as possible if we can.
// [ts] sequenceEqualSubscriber?.unsubscribe();
// [ts] }
// [ts] );
// [ts] return sequenceEqualSubscriber;
// [ts] };
// Subscribe to each source.
// [ts] source.subscribe(createSubscriber(aState, bState));
// [ts] innerFrom(compareTo).subscribe(createSubscriber(bState, aState));
// [ts] });
// [ts] }

/**
 * A simple structure for the data used to test each sequence
 */
struct SequenceState<T> {
  /** A temporary store for arrived values before they are checked */
  buffer: []T = [];
  /** Whether or not the sequence source has completed. */
  complete: bool = false;
}

/**
 * Creates a simple structure that is used to represent
 * data used to test each sequence.
 */
fn createState<T>(): SequenceState<T> {
  return {
    buffer: [],
    complete: false,
  };
}
