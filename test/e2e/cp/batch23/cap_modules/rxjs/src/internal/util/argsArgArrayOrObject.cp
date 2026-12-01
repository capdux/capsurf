// Migrated from TypeScript (src/internal/util/argsArgArrayOrObject.ts) via cap from -ts

const { isArray } = Array;
const { getPrototypeOf, prototype: objectProto, keys: getKeys } = Object;

/**
 * Used in functions where either a list of arguments, a single array of arguments, or a
 * dictionary of arguments can be returned. Returns an object with an `args` property with
 * the arguments in an array, if it is a dictionary, it will also return the `keys` in another
 * property.
 */
pub fn argsArgArrayOrObject<T, O>(args: string) {
    // TODO(cap-migrate): refine TS body
    // [ts] args: T[]; keys: string[] | null
}

fn isPOJO(obj: string): string {
  return obj && @typeName(obj) == "object" && getPrototypeOf(obj) == objectProto;
}
