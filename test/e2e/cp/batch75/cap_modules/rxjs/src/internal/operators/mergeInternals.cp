// Migrated from TypeScript (src/internal/operators/mergeInternals.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { innerFrom } from "../observable/innerFrom.cp";
import { Subscriber } from "../Subscriber.cp";
import { ObservableInput, SchedulerLike } from "../types.cp";
import { executeSchedule } from "../util/executeSchedule.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";

/**
 * A process embodying the general "merge" strategy. This is used in
 * `mergeMap` and `mergeScan` because the logic is otherwise nearly identical.
 * @param source The original source observable
 * @param subscriber The consumer subscriber
 * @param project The projection function to get our inner sources
 * @param concurrent The number of concurrent inner subscriptions
 * @param onBeforeNext Additional logic to apply before nexting to our consumer
 * @param expand If `true` this will perform an "expand" strategy, which differs only
 * in that it recurses, and the inner subscription must be schedule-able.
 * @param innerSubScheduler A scheduler to use to schedule inner subscriptions,
 * this is to support the expand strategy, mostly, and should be deprecated
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn mergeInternals<T, R>(source: Observable<T>, subscriber: Subscriber<R>, project: value: T, index: number = > ObservableInput<R>, concurrent: f64, onBeforeNext: innerValue: R? = > void, expand: bool? = null, innerSubScheduler: SchedulerLike? = null, additionalFinalizer: ? = > void) {
// Buffered values, in the event of going over our concurrency limit
// [ts] const buffer: []T = [];
// The number of active inner subscriptions.
// [ts] let active = 0;
// An index to pass to our accumulator function
// [ts] let index = 0;
// Whether or not the outer source has completed.
// [ts] let isComplete = false;
// [ts] /**
// [ts] * Checks to see if we can complete our result or not.
// [ts] */
// [ts] const checkComplete = () => {
// If the outer has completed, and nothing is left in the buffer,
// and we don't have any active inner subscriptions, then we can
// Emit the state and complete.
// [ts] if (isComplete && !buffer.length && !active) {
// [ts] subscriber.complete();
// [ts] }
// [ts] };
// If we're under our concurrency limit, just start the inner subscription, otherwise buffer and wait.
// [ts] const outerNext = (value) => (if (active < concurrent) doInnerSub(value) else buffer.push(value));
// [ts] const doInnerSub = (value) => {
// If we're expanding, we need to emit the outer values and the inner values
// as the inners will "become outers" in a way as they are recursively fed
// back to the projection mechanism.
// [ts] expand && subscriber.next(value);
// Increment the number of active subscriptions so we can track it
// against our concurrency limit later.
// [ts] active++;
// A flag used to show that the inner observable completed.
// This is checked during finalization to see if we should
// move to the next item in the buffer, if there is on.
// [ts] let innerComplete = false;
// Start our inner subscription.
// [ts] innerFrom(project(value, index++)).subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (innerValue) => {
// `mergeScan` has additional handling here. For example
// taking the inner value and updating state.
// [ts] onBeforeNext?.(innerValue);
// [ts] if (expand) {
// If we're expanding, then just recurse back to our outer
// handler. It will emit the value first thing.
// [ts] outerNext(innerValue);
// [ts] } else {
// Otherwise, emit the inner value.
// [ts] subscriber.next(innerValue);
// [ts] }
// [ts] },
// [ts] () => {
// Flag that we have completed, so we know to check the buffer
// during finalization.
// [ts] innerComplete = true;
// [ts] },
// Errors are passed to the destination.
// [ts] null,
// [ts] () => {
// During finalization, if the inner completed (it wasn't errored or
// cancelled), then we want to try the next item in the buffer if
// there is one.
// [ts] if (innerComplete) {
// We have to wrap this in a try/catch because it happens during
// finalization, possibly asynchronously, and we want to pass
// any errors that happen (like in a projection function) to
// the outer Subscriber.
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// INNER SOURCE COMPLETE
// Decrement the active count to ensure that the next time
// we try to call `doInnerSub`, the number is accurate.
// [ts] active--;
// If we have more values in the buffer, try to process those
// Note that this call will increment `active` ahead of the
// next conditional, if there were any more inner subscriptions
// to start.
// [ts] while (buffer.length && active < concurrent) {
// [ts] const bufferedValue = buffer.shift();
// Particularly for `expand`, we need to check to see if a scheduler was provided
// for when we want to start our inner subscription. Otherwise, we just start
// are next inner subscription.
// [ts] if (innerSubScheduler) {
// [ts] executeSchedule(subscriber, innerSubScheduler, () => doInnerSub(bufferedValue));
// [ts] } else {
// [ts] doInnerSub(bufferedValue);
// [ts] }
// [ts] }
// Check to see if we can complete, and complete if so.
// [ts] checkComplete();
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
// [ts] subscriber.error(err);
// [ts] }
// [ts] }
// [ts] }
// [ts] )
// [ts] );
// [ts] };
// Subscribe to our source observable.
// [ts] source.subscribe(
// [ts] createOperatorSubscriber(subscriber, outerNext, () => {
// Outer completed, make a note of it, and check to see if we can complete everything.
// [ts] isComplete = true;
// [ts] checkComplete();
// [ts] })
// [ts] );
// Additional finalization (for when the destination is torn down).
// Other finalization is added implicitly via subscription above.
// [ts] return () => {
// [ts] additionalFinalizer?.();
// [ts] };
// [ts] }
