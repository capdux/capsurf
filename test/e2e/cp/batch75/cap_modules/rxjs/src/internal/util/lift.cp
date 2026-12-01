// Migrated from TypeScript (src/internal/util/lift.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { Subscriber } from "../Subscriber.cp";
import { OperatorFunction } from "../types.cp";
import { isFunction } from "./isFunction.cp";

/**
 * Used to determine if an object is an Observable with a lift function.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn hasLift(source: string): source is { lift: InstanceType<@typeName(Observable)>["lift"] } {
// [ts] return isFunction(source?.lift);
// [ts] }

/**
 * Creates an `OperatorFunction`. Used to define operators throughout the library in a concise way.
 * @param init The logic to connect the liftedSource to the subscriber at the moment of subscription.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn operate<T, R>(init: liftedSource: Observable<T>, subscriber: Subscriber<R> = > (() => void) | void): OperatorFunction<T, R> {
// [ts] return (source) => {
// [ts] if (hasLift(source)) {
// [ts] return source.lift((this, liftedSource) => {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] return init(liftedSource, this);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
// [ts] _.error(err);
// [ts] }
// [ts] });
// [ts] }
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new TypeError('Unable to lift unknown Observable type');)
// [ts] };
// [ts] }
