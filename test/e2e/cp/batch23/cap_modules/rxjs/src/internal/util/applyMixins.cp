// Migrated from TypeScript (src/internal/util/applyMixins.ts) via cap from -ts

pub fn applyMixins(derivedCtor: string, baseCtors: []string) {
    // TODO(cap-migrate): refine TS body
    // [ts] let i = 0, len = baseCtors.length;
    // [ts] while (i < len) { // [cap-migrate] for-step: i++
    // [ts] const baseCtor = baseCtors[i];
    // [ts] const propertyKeys = Object.getOwnPropertyNames(baseCtor.prototype);
    // [ts] let j = 0, len2 = propertyKeys.length;
    // [ts] while (j < len2) { // [cap-migrate] for-step: j++
    // [ts] const name = propertyKeys[j];
    // [ts] derivedCtor.prototype[name] = baseCtor.prototype[name];
    // [ts] }
    // [ts] }
}
