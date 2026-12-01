// Migrated from TypeScript (src/internal/operators/OperatorSubscriber.ts) via cap from -ts

import { Subscriber } from "../Subscriber.cp";

/**
 * Creates an instance of an `OperatorSubscriber`.
 * @param destination The downstream subscriber.
 * @param onNext Handles next values, only called if this subscriber is not stopped or closed. Any
 * error that occurs in this function is caught and sent to the `error` method of this subscriber.
 * @param onError Handles errors from the subscription, any errors that occur in this handler are caught
 * and send to the `destination` error handler.
 * @param onComplete Handles completion notification from the subscription. Any errors that occur in
 * this handler are sent to the `destination` error handler.
 * @param onFinalize Additional teardown logic here. This will only be called on teardown if the
 * subscriber itself is not already closed. This is called after all other teardown logic is executed.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn createOperatorSubscriber<T>(destination: Subscriber<string>, onNext: value: T? = > void, onComplete: ? = > void, onError: err: any? = > void, onFinalize: ? = > void): Subscriber<T> {
// [ts] return OperatorSubscriber.init(destination, onNext, onComplete, onError, onFinalize);
// [ts] }

/**
 * A generic helper for allowing operators to be created with a Subscriber and
 * use closures to capture necessary state from the operator function itself.
 */
pub class OperatorSubscriber<T> extends Subscriber {

  // TODO(cap-migrate): refine TS class member
  // [ts] /**
  // [ts] * Creates an instance of an `OperatorSubscriber`.
  // [ts] * @param destination The downstream subscriber.
  // [ts] * @param onNext Handles next values, only called if this subscriber is not stopped or closed. Any
  // [ts] * error that occurs in this function is caught and sent to the `error` method of this subscriber.
  // [ts] * @param onError Handles errors from the subscription, any errors that occur in this handler are caught
  // [ts] * and send to the `destination` error handler.
  // [ts] * @param onComplete Handles completion notification from the subscription. Any errors that occur in
  // [ts] * this handler are sent to the `destination` error handler.
  // [ts] * @param onFinalize Additional finalization logic here. This will only be called on finalization if the
  // [ts] * subscriber itself is not already closed. This is called after all other finalization logic is executed.
  // [ts] * @param shouldUnsubscribe An optional check to see if an unsubscribe call should truly unsubscribe.
  // [ts] * NOTE: This currently **ONLY** exists to support the strange behavior of {@link groupBy}, where unsubscription
  // [ts] * to the resulting observable does not actually disconnect from the source if there are active subscriptions
  // [ts] * to any grouped observable. (DO NOT EXPOSE OR USE EXTERNALLY!!!)
  // [ts] */
  // [ts] onFinalize: ? = null;
  // TODO(cap-migrate): refine TS class member
  // [ts] shouldUnsubscribe: ? = null;
  // TODO(cap-migrate): refine TS function
  // [ts] pub static fn init(destination: Subscriber<string>, onNext: value: T? = > void, onComplete: ? = > void, onError: err: any? = > void, onFinalize: ? = > void, shouldUnsubscribe: ? = > boolean): OperatorSubscriber {
  // [ts] let self_val: OperatorSubscriber = OperatorSubscriber{};
  // [ts] self_val.onFinalize = onFinalize;
  // [ts] self_val.shouldUnsubscribe = shouldUnsubscribe;
  // It's important - for performance reasons - that all of this class's
  // members are initialized and that they are always initialized in the same
  // order. This will ensure that all OperatorSubscriber instances have the
  // same hidden class in V8. This, in turn, will help keep the number of
  // hidden classes involved in property accesses within the base class as
  // low as possible. If the number of hidden classes involved exceeds four,
  // the property accesses will become megamorphic and performance penalties
  // will be incurred - i.e. inline caches won't be used.
  //
  // The reasons for ensuring all instances have the same hidden class are
  // further discussed in this blog post from Benedikt Meurer:
  // https://benediktmeurer.de/2018/03/23/impact-of-polymorphism-on-component-based-frameworks-like-react/
  // [cap-migrate] super(destination);
  // [ts] self_val._next = onNext ? (this, value) => {
  // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
  // [ts] onNext(value);
  // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
  // [ts] destination.error(err);
  // [ts] }
  // [ts] } : super._next;
  // [ts] self_val._error = onError ? (this, err) => {
  // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
  // [ts] onError(err);
  // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
  // Send any errors that occur down stream.
  // [ts] destination.error(err);
  // [ts] } { // TODO(cap-migrate): replace finally with CP defer
  // Ensure finalization.
  // [ts] self_val.unsubscribe();
  // [ts] }
  // [ts] } : super._error;
  // [ts] self_val._complete = onComplete ? (this) => {
  // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
  // [ts] onComplete();
  // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
  // Send any errors that occur down stream.
  // [ts] destination.error(err);
  // [ts] } { // TODO(cap-migrate): replace finally with CP defer
  // Ensure finalization.
  // [ts] self_val.unsubscribe();
  // [ts] }
  // [ts] } : super._complete;
  // [ts] return self_val;
  // [ts] }

  pub fn unsubscribe() {
      // TODO(cap-migrate): refine TS body
      // [ts] if (!_.shouldUnsubscribe || _.shouldUnsubscribe()) {
      // [ts] const { closed } = this;
      // [ts] super.unsubscribe();
      // Execute additional teardown if we have any and we didn't already do so.
      // [ts] !closed && _.onFinalize?.();
  }
}
