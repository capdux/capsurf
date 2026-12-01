// Migrated from TypeScript (src/internal/scheduled/scheduleReadableStreamLike.ts) via cap from -ts

import { SchedulerLike, ReadableStreamLike } from "../types.cp";
import { Observable } from "../Observable.cp";
import { scheduleAsyncIterable } from "./scheduleAsyncIterable.cp";
import { readableStreamLikeToAsyncGenerator } from "../util/isReadableStreamLike.cp";

pub fn scheduleReadableStreamLike<T>(input: ReadableStreamLike<T>, scheduler: SchedulerLike): Observable<T> {
  return scheduleAsyncIterable(readableStreamLikeToAsyncGenerator(input), scheduler);
}
