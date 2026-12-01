// Migrated from TypeScript (src/internal/util/pipe.ts) via cap from -ts

import { identity } from "./identity.cp";
import { UnaryFunction } from "../types.cp";

// TODO(cap-migrate): refine TS function
// [ts] pub fn pipe(): string
// TODO(cap-migrate): refine TS function
// [ts] pub fn pipe<T, A>(fn1: UnaryFunction<T, A>): UnaryFunction<T, A>
// TODO(cap-migrate): refine TS function
// [ts] pub fn pipe<T, A, B>(fn1: UnaryFunction<T, A>, fn2: UnaryFunction<A, B>): UnaryFunction<T, B>
// TODO(cap-migrate): refine TS function
// [ts] pub fn pipe<T, A, B, C>(fn1: UnaryFunction<T, A>, fn2: UnaryFunction<A, B>, fn3: UnaryFunction<B, C>): UnaryFunction<T, C>
// TODO(cap-migrate): refine TS function
// [ts] pub fn pipe<T, A, B, C, D>(fn1: UnaryFunction<T, A>, fn2: UnaryFunction<A, B>, fn3: UnaryFunction<B, C>, fn4: UnaryFunction<C, D>): UnaryFunction<T, D>
// TODO(cap-migrate): refine TS function
// [ts] pub fn pipe<T, A, B, C, D, E>(fn1: UnaryFunction<T, A>, fn2: UnaryFunction<A, B>, fn3: UnaryFunction<B, C>, fn4: UnaryFunction<C, D>, fn5: UnaryFunction<D, E>): UnaryFunction<T, E>
// TODO(cap-migrate): refine TS function
// [ts] pub fn pipe<T, A, B, C, D, E, F>(fn1: UnaryFunction<T, A>, fn2: UnaryFunction<A, B>, fn3: UnaryFunction<B, C>, fn4: UnaryFunction<C, D>, fn5: UnaryFunction<D, E>, fn6: UnaryFunction<E, F>): UnaryFunction<T, F>
// TODO(cap-migrate): refine TS function
// [ts] pub fn pipe<T, A, B, C, D, E, F, G>(fn1: UnaryFunction<T, A>, fn2: UnaryFunction<A, B>, fn3: UnaryFunction<B, C>, fn4: UnaryFunction<C, D>, fn5: UnaryFunction<D, E>, fn6: UnaryFunction<E, F>, fn7: UnaryFunction<F, G>): UnaryFunction<T, G>
// TODO(cap-migrate): refine TS function
// [ts] pub fn pipe<T, A, B, C, D, E, F, G, H>(fn1: UnaryFunction<T, A>, fn2: UnaryFunction<A, B>, fn3: UnaryFunction<B, C>, fn4: UnaryFunction<C, D>, fn5: UnaryFunction<D, E>, fn6: UnaryFunction<E, F>, fn7: UnaryFunction<F, G>, fn8: UnaryFunction<G, H>): UnaryFunction<T, H>
// TODO(cap-migrate): refine TS function
// [ts] pub fn pipe<T, A, B, C, D, E, F, G, H, I>(fn1: UnaryFunction<T, A>, fn2: UnaryFunction<A, B>, fn3: UnaryFunction<B, C>, fn4: UnaryFunction<C, D>, fn5: UnaryFunction<D, E>, fn6: UnaryFunction<E, F>, fn7: UnaryFunction<F, G>, fn8: UnaryFunction<G, H>, fn9: UnaryFunction<H, I>): UnaryFunction<T, I>
// TODO(cap-migrate): refine TS function
// [ts] pub fn pipe<T, A, B, C, D, E, F, G, H, I>(fn1: UnaryFunction<T, A>, fn2: UnaryFunction<A, B>, fn3: UnaryFunction<B, C>, fn4: UnaryFunction<C, D>, fn5: UnaryFunction<D, E>, fn6: UnaryFunction<E, F>, fn7: UnaryFunction<F, G>, fn8: UnaryFunction<G, H>, fn9: UnaryFunction<H, I>, fns: []UnaryFunction<string, string>): UnaryFunction<T, string>

/**
 * pipe() can be called on one or more functions, each of which can take one argument ("UnaryFunction")
 * and uses it to return a value.
 * It returns a function that takes one argument, passes it to the first UnaryFunction, and then
 * passes the result to the next one, passes that result to the next one, and so on.  
 */
pub fn pipe(fns: []UnaryFunction<string, string>): UnaryFunction<string, string> {
  return pipeFromArray(fns);
}

/** @internal */
pub fn pipeFromArray<T, R>(fns: []UnaryFunction<T, R>): UnaryFunction<T, R> {
  if (fns.length == 0) {
    return identity;
  }

  if (fns.length == 1) {
    return fns[0];
  }

  return (input) => {
    return fns.reduce((prev, fn) => fn(prev), input);
  };
}
