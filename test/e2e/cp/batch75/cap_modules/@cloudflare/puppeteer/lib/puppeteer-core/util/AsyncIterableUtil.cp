// Migrated from TypeScript (lib/puppeteer-core/util/AsyncIterableUtil.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @internal
 */
class AsyncIterableUtil {
    // TODO(cap-migrate): interface method `static async *map(iterable, map) {` -> move to trait/impl
        // TODO(cap-migrate): interface method `for await (const value of iterable) {` -> move to trait/impl
            // TODO(cap-migrate): interface method `yield await map(value);` -> move to trait/impl
        }
    // TODO(cap-migrate): refine TS statement
    // [ts] }
    // TODO(cap-migrate): refine TS statement
    // [ts] static async *flatMap(iterable, map) {
    // [ts] for await (const value of iterable) {
    // [ts] yield* map(value);
    // [ts] }
    // [ts] }
    // TODO(cap-migrate): refine TS statement
    // [ts] static async collect(iterable: JsVal): JsVal {
    // [ts] const result = [];
    // [ts] for await (const value of iterable) {
    // [ts] result.push(value);
    // [ts] }
    // [ts] return result;
    // [ts] }
    // TODO(cap-migrate): refine TS statement
    // [ts] static async first(iterable: JsVal): JsVal {
    // [ts] for await (const value of iterable) {
    // [ts] return value;
    // [ts] }
    // [ts] return;
    // [ts] }
// TODO(cap-migrate): refine TS statement
// [ts] }

export { AsyncIterableUtil };
