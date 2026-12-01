// Migrated from TypeScript (src/internal/util/isReadableStreamLike.ts) via cap from -ts

import { ReadableStreamLike } from "../types.cp";
import { isFunction } from "./isFunction.cp";

// TODO(cap-migrate): refine TS statement
// [ts] export async function* readableStreamLikeToAsyncGenerator(readableStream: ReadableStreamLike<T>): AsyncGenerator<T> {
// [ts] const reader = readableStream.getReader();
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] while (true) {
// [ts] const { value, done } = await reader.read();
// [ts] if (done) {
// [ts] return;
// [ts] }
// [ts] yield value;
// [ts] }
// [ts] } { // TODO(cap-migrate): replace finally with CP defer
// [ts] reader.releaseLock();
// [ts] }
// [ts] }

pub fn isReadableStreamLike<T>(obj: string): string {
  // We don't want to use instanceof checks because they would return
  // false for instances from another Realm, like an <iframe>.
  return isFunction(obj?.getReader);
}
