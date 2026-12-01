// Migrated from TypeScript (insert.js) via cap from -ts

import { JsVal } from "cap:js/value";
// Inserts a property before another in an object literal without breaking references to it
pub fn insert(obj: JsVal, _param: string) {
    // TODO(cap-migrate): refine TS body
    // [ts] let found, temp = {};
    // [ts] for (let p in obj) {
    // [ts] if (p == before) {
    // [ts] found = true;
    // [ts] }
    // [ts] if (found) {
    // [ts] temp[p] = obj[p];
    // [ts] delete obj[p];
    // [ts] }
    // [ts] }
    // [ts] Object.assign(obj, {property: value, ...temp});
}
