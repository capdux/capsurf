// src/js/impl/wtg/wtg_console_intl_notif.cp
// Split module from window_tail_globals_impl.cp

import {
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_BOOL,
    JS_TAG_FLOAT64,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_GetProperty,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_Call,
    JS_CallConstructor,
    JS_Eval,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToFloat64,
    JS_ToInt32,
    JS_FreeValue,
    JS_DupValue,
    JS_IsArray,
    JS_IsFunction,
    JS_GetTypedArrayType,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsToBool,
} from "../../qjs_engine.cp";
import { webidlDefineMethod, webidlDefineToStringTag, webidlThrowTypeError } from "../../webidl_runtime.cp";
import { OwnedBytes } from "cap:col";
import {
    JS_DeleteProperty,
    JS_IsInstanceOf,
    JS_SetProperty,
    JS_ValueToAtom,
    WTG_CFUNC_CONSTRUCTOR_OR_FUNC,
    wtgClearExc,
    wtgDateNow,
    wtgDefineGlobalCWEAll,
    wtgGetArg,
    wtgIsObj,
    wtgMarkNative,
    wtgObjectCreate,
    wtgPromiseResolve,
    wtgSetGlobalAll,
    wtgToJsString,
} from "./wtg_common.cp";

pub fn installIntlFallback(ctx: *JSContext, global: JSValue) {
    const cur_intl = unsafe { JS_GetPropertyStr(ctx, global, "Intl") };
    const is_undef = jsIsUndefined(cur_intl);
    JS_FreeValue(ctx, cur_intl);
    if (!is_undef) return;

    const intl_js: []const u8 =
        \\(function(g) {
        \\  var Obj = g.Object;
        \\  var Sym = g.Symbol;
        \\  var toStringTag = Sym && Sym.toStringTag;
        \\  var symIterator = Sym && Sym.iterator;
        \\  var defTag = function(proto, tag) {
        \\    if (toStringTag) {
        \\      Obj.defineProperty(proto, toStringTag, { value: tag, configurable: true });
        \\    }
        \\  };
        \\  var getDefaultLocale = function() {
        \\    var loc = g.__capsurf_profile_locale;
        \\    if (typeof loc === "string" && loc.length > 0) return canonicalizeTag(loc);
        \\    return "en-US";
        \\  };
        \\  var getDefaultTimeZone = function() {
        \\    var tz = g.__capsurf_profile_timezone;
        \\    if (typeof tz === "string" && tz.length > 0) return tz;
        \\    return "UTC";
        \\  };
        \\  var canonicalizeTag = function(tag) {
        \\    if (tag && typeof tag === "object" && typeof tag.toString === "function") {
        \\      tag = tag.toString();
        \\    }
        \\    if (typeof tag !== "string") throw new g.TypeError("Language ID should be string or Locale");
        \\    var s = tag.trim().replace(/_/g, "-");
        \\    if (!s) throw new g.RangeError("Invalid language tag: " + tag);
        \\    var parts = s.split("-");
        \\    var out = [];
        \\    var inExt = false;
        \\    for (var i = 0; i < parts.length; i++) {
        \\      var p = parts[i];
        \\      if (!p || !/^[A-Za-z0-9]+$/.test(p)) throw new g.RangeError("Invalid language tag: " + tag);
        \\      if (i === 0) {
        \\        if (p.length < 2 || p.length > 8 || !/^[A-Za-z]+$/.test(p)) throw new g.RangeError("Invalid language tag: " + tag);
        \\        out.push(p.toLowerCase());
        \\      } else if (!inExt && p.length === 1) {
        \\        inExt = true;
        \\        out.push(p.toLowerCase());
        \\      } else if (inExt) {
        \\        out.push(p.toLowerCase());
        \\      } else if (p.length === 4 && /^[A-Za-z]{4}$/.test(p) && out.length === 1) {
        \\        out.push(p.charAt(0).toUpperCase() + p.slice(1).toLowerCase());
        \\      } else if ((p.length === 2 && /^[A-Za-z]{2}$/.test(p)) || (p.length === 3 && /^[0-9]{3}$/.test(p))) {
        \\        out.push(p.toUpperCase());
        \\      } else {
        \\        out.push(p.toLowerCase());
        \\      }
        \\    }
        \\    return out.join("-");
        \\  };
        \\  var normalizeLocales = function(locales) {
        \\    if (locales === undefined) return [];
        \\    if (typeof locales === "string" || (locales && typeof locales === "object" && locales instanceof Locale)) {
        \\      return [canonicalizeTag(locales)];
        \\    }
        \\    var arr = g.Array.from(locales);
        \\    var seen = Obj.create(null);
        \\    var res = [];
        \\    for (var i = 0; i < arr.length; i++) {
        \\      var c = canonicalizeTag(arr[i]);
        \\      if (!seen[c]) { seen[c] = true; res.push(c); }
        \\    }
        \\    return res;
        \\  };
        \\  var resolveLocale = function(locales) {
        \\    var list = normalizeLocales(locales);
        \\    return list.length > 0 ? list[0] : getDefaultLocale();
        \\  };
        \\  var supportedLocalesOf = function(locales) {
        \\    return normalizeLocales(locales);
        \\  };
        \\  var pad2 = function(n) { return n < 10 ? "0" + n : "" + n; };
        \\  var pad4 = function(n) {
        \\    var s = "" + g.Math.abs(n);
        \\    while (s.length < 4) s = "0" + s;
        \\    return n < 0 ? "-" + s : s;
        \\  };
        \\
        \\  // 1. Intl.Locale
        \\  var LIKELY_SUBTAGS = {
        \\    en: ["Latn", "US"], zh: ["Hans", "CN"], "zh-TW": ["Hant", "TW"], "zh-HK": ["Hant", "HK"],
        \\    "zh-MO": ["Hant", "MO"], "zh-Hant": ["Hant", "TW"], "zh-Hans": ["Hans", "CN"],
        \\    ja: ["Jpan", "JP"], ko: ["Kore", "KR"], fr: ["Latn", "FR"], de: ["Latn", "DE"],
        \\    es: ["Latn", "ES"], pt: ["Latn", "BR"], ru: ["Cyrl", "RU"], ar: ["Arab", "EG"],
        \\    hi: ["Deva", "IN"], it: ["Latn", "IT"], nl: ["Latn", "NL"], pl: ["Latn", "PL"],
        \\    tr: ["Latn", "TR"], vi: ["Latn", "VN"], th: ["Thai", "TH"], id: ["Latn", "ID"],
        \\    sv: ["Latn", "SE"], da: ["Latn", "DK"], fi: ["Latn", "FI"], nb: ["Latn", "NO"],
        \\    no: ["Latn", "NO"], cs: ["Latn", "CZ"], el: ["Grek", "GR"], he: ["Hebr", "IL"],
        \\    uk: ["Cyrl", "UA"], ro: ["Latn", "RO"], hu: ["Latn", "HU"], sr: ["Cyrl", "RS"]
        \\  };
        \\  function Locale(tag, options) {
        \\    if (!(this instanceof Locale)) return new Locale(tag, options);
        \\    var canon = canonicalizeTag(tag);
        \\    var opts = options === undefined ? {} : Obj(options);
        \\    var parts = canon.split("-");
        \\    var lang = parts[0];
        \\    var script = undefined;
        \\    var region = undefined;
        \\    var extIdx = -1;
        \\    for (var i = 1; i < parts.length; i++) {
        \\      var p = parts[i];
        \\      if (p.length === 1) { extIdx = i; break; }
        \\      if (!script && p.length === 4 && /^[A-Z][a-z]{3}$/.test(p)) {
        \\        script = p;
        \\      } else if (!region && (/^[A-Z]{2}$/.test(p) || /^[0-9]{3}$/.test(p))) {
        \\        region = p;
        \\      }
        \\    }
        \\    var extMap = {};
        \\    if (extIdx !== -1 && parts[extIdx] === "u") {
        \\      for (var j = extIdx + 1; j < parts.length; j++) {
        \\        if (parts[j].length === 1) break;
        \\        if (parts[j].length === 2 && j + 1 < parts.length && parts[j + 1].length > 2) {
        \\          extMap[parts[j]] = parts[j + 1];
        \\          j++;
        \\        }
        \\      }
        \\    }
        \\    if (opts.language !== undefined) lang = String(opts.language).toLowerCase();
        \\    if (opts.script !== undefined) {
        \\      var sc = String(opts.script);
        \\      script = sc.charAt(0).toUpperCase() + sc.slice(1).toLowerCase();
        \\    }
        \\    if (opts.region !== undefined) region = String(opts.region).toUpperCase();
        \\    var calendar = opts.calendar !== undefined ? String(opts.calendar) : extMap.ca;
        \\    var collation = opts.collation !== undefined ? String(opts.collation) : extMap.co;
        \\    var hourCycle = opts.hourCycle !== undefined ? String(opts.hourCycle) : extMap.hc;
        \\    var caseFirst = opts.caseFirst !== undefined ? String(opts.caseFirst) : extMap.kf;
        \\    var numeric = opts.numeric !== undefined ? !!opts.numeric : (extMap.kn !== undefined ? extMap.kn !== "false" : false);
        \\    var numberingSystem = opts.numberingSystem !== undefined ? String(opts.numberingSystem) : extMap.nu;
        \\    var base = lang + (script ? "-" + script : "") + (region ? "-" + region : "");
        \\    var extParts = [];
        \\    if (calendar) extParts.push("ca", calendar);
        \\    if (collation) extParts.push("co", collation);
        \\    if (hourCycle) extParts.push("hc", hourCycle);
        \\    if (caseFirst) extParts.push("kf", caseFirst);
        \\    if (opts.numeric !== undefined || extMap.kn !== undefined) extParts.push("kn", numeric ? "true" : "false");
        \\    if (numberingSystem) extParts.push("nu", numberingSystem);
        \\    var full = extParts.length > 0 ? base + "-u-" + extParts.join("-") : base;
        \\    this.baseName = base;
        \\    this.language = lang;
        \\    this.script = script;
        \\    this.region = region;
        \\    this.calendar = calendar;
        \\    this.collation = collation;
        \\    this.hourCycle = hourCycle;
        \\    this.caseFirst = caseFirst;
        \\    this.numeric = numeric;
        \\    this.numberingSystem = numberingSystem;
        \\    this._tag = full;
        \\  }
        \\  defTag(Locale.prototype, "Intl.Locale");
        \\  Locale.prototype.toString = function() { return this._tag; };
        \\  Locale.prototype.maximize = function() {
        \\    var key1 = this.language + (this.script ? "-" + this.script : "") + (this.region ? "-" + this.region : "");
        \\    var key2 = this.language + (this.region ? "-" + this.region : "");
        \\    var key3 = this.language + (this.script ? "-" + this.script : "");
        \\    var info = LIKELY_SUBTAGS[key1] || LIKELY_SUBTAGS[key2] || LIKELY_SUBTAGS[key3] || LIKELY_SUBTAGS[this.language] || ["Latn", "US"];
        \\    return new Locale(this._tag, {
        \\      script: this.script || info[0],
        \\      region: this.region || info[1]
        \\    });
        \\  };
        \\  Locale.prototype.minimize = function() {
        \\    var max = this.maximize();
        \\    var def = LIKELY_SUBTAGS[max.language] || ["Latn", "US"];
        \\    var s = max.script;
        \\    var r = max.region;
        \\    if (s === def[0] && r === def[1]) {
        \\      return new Locale(max.language);
        \\    }
        \\    var byReg = LIKELY_SUBTAGS[max.language + "-" + r];
        \\    if (byReg && byReg[0] === s) {
        \\      return new Locale(max.language + "-" + r);
        \\    }
        \\    if (r === def[1]) {
        \\      return new Locale(max.language + "-" + s);
        \\    }
        \\    return max;
        \\  };
        \\  Locale.prototype.resolvedOptions = function() {
        \\    return {
        \\      baseName: this.baseName,
        \\      language: this.language,
        \\      script: this.script,
        \\      region: this.region
        \\    };
        \\  };
        \\  Locale.supportedLocalesOf = supportedLocalesOf;
        \\
        \\  // 2. Intl.DateTimeFormat
        \\  var DAYS_SHORT = ["Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"];
        \\  var DAYS_LONG = ["Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"];
        \\  var MONTHS_SHORT = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
        \\  var MONTHS_LONG = ["January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"];
        \\  function DateTimeFormat(locales, options) {
        \\    if (!(this instanceof DateTimeFormat)) return new DateTimeFormat(locales, options);
        \\    var opts = options ? Obj(options) : {};
        \\    this._locales = locales;
        \\    this._options = opts;
        \\    this._locale = resolveLocale(locales);
        \\    this._timeZone = (typeof opts.timeZone === "string" && opts.timeZone.length > 0) ? opts.timeZone : getDefaultTimeZone();
        \\    this._calendar = (typeof opts.calendar === "string" && opts.calendar.length > 0) ? opts.calendar : "gregory";
        \\    this._numberingSystem = (typeof opts.numberingSystem === "string" && opts.numberingSystem.length > 0) ? opts.numberingSystem : "latn";
        \\    this._hasCustom = !!(opts.year || opts.month || opts.day || opts.hour || opts.minute || opts.second || opts.weekday || opts.dateStyle || opts.timeStyle || opts.timeZoneName);
        \\  }
        \\  defTag(DateTimeFormat.prototype, "Intl.DateTimeFormat");
        \\  DateTimeFormat.prototype._toDate = function(date) {
        \\    var ts = date === undefined ? g.Date.now() : (date instanceof g.Date ? date.getTime() : Number(date));
        \\    if (!g.Number.isFinite(ts)) throw new g.RangeError("Invalid time value");
        \\    return new g.Date(ts);
        \\  };
        \\  DateTimeFormat.prototype.formatToParts = function(date) {
        \\    var d = this._toDate(date);
        \\    var opts = this._options;
        \\    var parts = [];
        \\    var yr = d.getUTCFullYear();
        \\    var mo = d.getUTCMonth();
        \\    var dy = d.getUTCDate();
        \\    var wd = d.getUTCDay();
        \\    var hr = d.getUTCHours();
        \\    var mn = d.getUTCMinutes();
        \\    var sc = d.getUTCSeconds();
        \\    var wantDate = !!(opts.year || opts.month || opts.day || opts.weekday || opts.dateStyle);
        \\    var wantTime = !!(opts.hour || opts.minute || opts.second || opts.timeStyle);
        \\    if (!wantDate && !wantTime) {
        \\      parts.push({ type: "month", value: String(mo + 1) });
        \\      parts.push({ type: "literal", value: "/" });
        \\      parts.push({ type: "day", value: String(dy) });
        \\      parts.push({ type: "literal", value: "/" });
        \\      parts.push({ type: "year", value: pad4(yr) });
        \\      if (opts.timeZoneName) {
        \\        parts.push({ type: "literal", value: " " });
        \\        parts.push({ type: "timeZoneName", value: this._timeZone });
        \\      }
        \\      return parts;
        \\    }
        \\    if (opts.weekday || opts.dateStyle === "full") {
        \\      var wv = opts.weekday === "long" || opts.dateStyle === "full" ? DAYS_LONG[wd] : (opts.weekday === "narrow" ? DAYS_LONG[wd].charAt(0) : DAYS_SHORT[wd]);
        \\      parts.push({ type: "weekday", value: wv });
        \\      if (opts.year || opts.month || opts.day || opts.dateStyle) parts.push({ type: "literal", value: ", " });
        \\    }
        \\    var showMo = opts.month || opts.dateStyle;
        \\    var showDy = opts.day || opts.dateStyle;
        \\    var showYr = opts.year || opts.dateStyle;
        \\    if (showMo) {
        \\      var mv = (opts.month === "long" || opts.dateStyle === "full" || opts.dateStyle === "long") ? MONTHS_LONG[mo] :
        \\               (opts.month === "short" || opts.dateStyle === "medium") ? MONTHS_SHORT[mo] :
        \\               (opts.month === "narrow") ? MONTHS_LONG[mo].charAt(0) :
        \\               (opts.month === "2-digit") ? pad2(mo + 1) : String(mo + 1);
        \\      parts.push({ type: "month", value: mv });
        \\      if (showDy) parts.push({ type: "literal", value: (opts.month === "long" || opts.month === "short" || opts.dateStyle === "full" || opts.dateStyle === "long" || opts.dateStyle === "medium") ? " " : "/" });
        \\    }
        \\    if (showDy) {
        \\      parts.push({ type: "day", value: opts.day === "2-digit" ? pad2(dy) : String(dy) });
        \\      if (showYr) parts.push({ type: "literal", value: (opts.month === "long" || opts.month === "short" || opts.dateStyle === "full" || opts.dateStyle === "long" || opts.dateStyle === "medium") ? ", " : "/" });
        \\    }
        \\    if (showYr) {
        \\      parts.push({ type: "year", value: opts.year === "2-digit" ? pad2(yr % 100) : pad4(yr) });
        \\    }
        \\    if (wantTime) {
        \\      if (parts.length > 0) parts.push({ type: "literal", value: ", " });
        \\      var use12 = opts.hour12 === true || (opts.hour12 !== false && opts.hourCycle !== "h23" && opts.hourCycle !== "h24" && this._locale.indexOf("en") === 0);
        \\      var showHr = opts.hour || opts.timeStyle;
        \\      var showMn = opts.minute || opts.timeStyle;
        \\      var showSc = opts.second || opts.timeStyle === "medium" || opts.timeStyle === "long" || opts.timeStyle === "full";
        \\      if (showHr) {
        \\        var dh = use12 ? (hr % 12 === 0 ? 12 : hr % 12) : hr;
        \\        parts.push({ type: "hour", value: opts.hour === "2-digit" ? pad2(dh) : String(dh) });
        \\        if (showMn) parts.push({ type: "literal", value: ":" });
        \\      }
        \\      if (showMn) {
        \\        parts.push({ type: "minute", value: pad2(mn) });
        \\        if (showSc) parts.push({ type: "literal", value: ":" });
        \\      }
        \\      if (showSc) {
        \\        parts.push({ type: "second", value: pad2(sc) });
        \\      }
        \\      if (showHr && use12) {
        \\        parts.push({ type: "literal", value: " " });
        \\        parts.push({ type: "dayPeriod", value: hr >= 12 ? "PM" : "AM" });
        \\      }
        \\    }
        \\    if (opts.timeZoneName || opts.timeStyle === "long" || opts.timeStyle === "full") {
        \\      if (parts.length > 0) parts.push({ type: "literal", value: " " });
        \\      parts.push({ type: "timeZoneName", value: this._timeZone });
        \\    }
        \\    return parts;
        \\  };
        \\  DateTimeFormat.prototype.format = function(date) {
        \\    if (!this._hasCustom) {
        \\      var d = this._toDate(date);
        \\      return d.toUTCString();
        \\    }
        \\    var parts = this.formatToParts(date);
        \\    var out = "";
        \\    for (var i = 0; i < parts.length; i++) out += parts[i].value;
        \\    return out;
        \\  };
        \\  DateTimeFormat.prototype.resolvedOptions = function() {
        \\    var res = {
        \\      locale: this._locale,
        \\      calendar: this._calendar,
        \\      numberingSystem: this._numberingSystem,
        \\      timeZone: this._timeZone
        \\    };
        \\    var opts = this._options;
        \\    var keys = ["year", "month", "day", "weekday", "hour", "minute", "second", "timeZoneName", "dateStyle", "timeStyle", "hour12", "hourCycle"];
        \\    for (var i = 0; i < keys.length; i++) {
        \\      if (opts[keys[i]] !== undefined) res[keys[i]] = opts[keys[i]];
        \\    }
        \\    return res;
        \\  };
        \\  DateTimeFormat.supportedLocalesOf = supportedLocalesOf;
        \\
        \\  // 3. Intl.NumberFormat
        \\  var CURRENCY_SYMBOLS = {
        \\    USD: "$", EUR: "\u20ac", GBP: "\u00a3", CNY: "CN\u00a5", JPY: "\u00a5",
        \\    KRW: "\u20a9", INR: "\u20b9", RUB: "\u20bd", AUD: "A$", CAD: "CA$",
        \\    HKD: "HK$", TWD: "NT$", CHF: "CHF", SGD: "S$"
        \\  };
        \\  var ZERO_DECIMAL_CURRENCIES = { JPY: true, KRW: true, VND: true };
        \\  function NumberFormat(locales, options) {
        \\    if (!(this instanceof NumberFormat)) return new NumberFormat(locales, options);
        \\    var opts = options ? Obj(options) : {};
        \\    this._locale = resolveLocale(locales);
        \\    this._style = opts.style || "decimal";
        \\    this._currency = opts.currency !== undefined ? String(opts.currency).toUpperCase() : undefined;
        \\    this._currencyDisplay = opts.currencyDisplay || "symbol";
        \\    this._useGrouping = opts.useGrouping !== false;
        \\    this._signDisplay = opts.signDisplay || "auto";
        \\    this._minInt = opts.minimumIntegerDigits !== undefined ? g.Math.max(1, opts.minimumIntegerDigits | 0) : 1;
        \\    var defMinFrac = this._style === "currency" ? (ZERO_DECIMAL_CURRENCIES[this._currency] ? 0 : 2) : 0;
        \\    var defMaxFrac = this._style === "currency" ? defMinFrac : (this._style === "percent" ? 0 : 3);
        \\    this._minFrac = opts.minimumFractionDigits !== undefined ? g.Math.max(0, opts.minimumFractionDigits | 0) : defMinFrac;
        \\    this._maxFrac = opts.maximumFractionDigits !== undefined ? g.Math.max(this._minFrac, opts.maximumFractionDigits | 0) : g.Math.max(this._minFrac, defMaxFrac);
        \\  }
        \\  defTag(NumberFormat.prototype, "Intl.NumberFormat");
        \\  NumberFormat.prototype.formatToParts = function(value) {
        \\    var num = Number(value);
        \\    var parts = [];
        \\    if (g.Number.isNaN(num)) {
        \\      parts.push({ type: "nan", value: "NaN" });
        \\      return parts;
        \\    }
        \\    var isNeg = num < 0 || (num === 0 && 1 / num === -Infinity);
        \\    var absVal = g.Math.abs(num);
        \\    if (isNeg && this._signDisplay !== "never") {
        \\      parts.push({ type: "minusSign", value: "-" });
        \\    } else if (!isNeg && (this._signDisplay === "always" || (this._signDisplay === "exceptZero" && absVal > 0))) {
        \\      parts.push({ type: "plusSign", value: "+" });
        \\    }
        \\    if (this._style === "currency" && this._currency) {
        \\      var sym = this._currencyDisplay === "code" ? this._currency : (CURRENCY_SYMBOLS[this._currency] || this._currency);
        \\      parts.push({ type: "currency", value: sym });
        \\      if (this._currencyDisplay === "code" || !CURRENCY_SYMBOLS[this._currency]) {
        \\        parts.push({ type: "literal", value: "\u00a0" });
        \\      }
        \\    }
        \\    if (!g.Number.isFinite(absVal)) {
        \\      parts.push({ type: "infinity", value: "\u221e" });
        \\      return parts;
        \\    }
        \\    if (this._style === "percent") absVal = absVal * 100;
        \\    var fixed = absVal.toFixed(this._maxFrac);
        \\    var dotIdx = fixed.indexOf(".");
        \\    var intStr = dotIdx >= 0 ? fixed.slice(0, dotIdx) : fixed;
        \\    var fracStr = dotIdx >= 0 ? fixed.slice(dotIdx + 1) : "";
        \\    while (fracStr.length > this._minFrac && fracStr.charAt(fracStr.length - 1) === "0") {
        \\      fracStr = fracStr.slice(0, -1);
        \\    }
        \\    while (intStr.length < this._minInt) intStr = "0" + intStr;
        \\    if (this._useGrouping && intStr.length > 3) {
        \\      var firstLen = intStr.length % 3 || 3;
        \\      parts.push({ type: "integer", value: intStr.slice(0, firstLen) });
        \\      for (var i = firstLen; i < intStr.length; i += 3) {
        \\        parts.push({ type: "group", value: "," });
        \\        parts.push({ type: "integer", value: intStr.slice(i, i + 3) });
        \\      }
        \\    } else {
        \\      parts.push({ type: "integer", value: intStr });
        \\    }
        \\    if (fracStr.length > 0) {
        \\      parts.push({ type: "decimal", value: "." });
        \\      parts.push({ type: "fraction", value: fracStr });
        \\    }
        \\    if (this._style === "percent") {
        \\      parts.push({ type: "percentSign", value: "%" });
        \\    }
        \\    return parts;
        \\  };
        \\  NumberFormat.prototype.format = function(value) {
        \\    var parts = this.formatToParts(value);
        \\    var out = "";
        \\    for (var i = 0; i < parts.length; i++) out += parts[i].value;
        \\    return out;
        \\  };
        \\  NumberFormat.prototype.resolvedOptions = function() {
        \\    var res = {
        \\      locale: this._locale,
        \\      numberingSystem: "latn",
        \\      style: this._style,
        \\      useGrouping: this._useGrouping,
        \\      minimumIntegerDigits: this._minInt,
        \\      minimumFractionDigits: this._minFrac,
        \\      maximumFractionDigits: this._maxFrac
        \\    };
        \\    if (this._currency) {
        \\      res.currency = this._currency;
        \\      res.currencyDisplay = this._currencyDisplay;
        \\    }
        \\    return res;
        \\  };
        \\  NumberFormat.supportedLocalesOf = supportedLocalesOf;
        \\
        \\  // 4. Intl.RelativeTimeFormat
        \\  var RTF_UNITS = {
        \\    second: "second", seconds: "second", minute: "minute", minutes: "minute",
        \\    hour: "hour", hours: "hour", day: "day", days: "day",
        \\    week: "week", weeks: "week", month: "month", months: "month",
        \\    quarter: "quarter", quarters: "quarter", year: "year", years: "year"
        \\  };
        \\  var RTF_SHORT = { second: "sec.", minute: "min.", hour: "hr.", day: "day", week: "wk.", month: "mo.", quarter: "qtr.", year: "yr." };
        \\  var RTF_NARROW = { second: "s", minute: "m", hour: "h", day: "d", week: "w", month: "mo", quarter: "q", year: "y" };
        \\  var RTF_AUTO = {
        \\    second: { "0": "now" },
        \\    day: { "-1": "yesterday", "0": "today", "1": "tomorrow" },
        \\    week: { "-1": "last week", "0": "this week", "1": "next week" },
        \\    month: { "-1": "last month", "0": "this month", "1": "next month" },
        \\    quarter: { "-1": "last quarter", "0": "this quarter", "1": "next quarter" },
        \\    year: { "-1": "last year", "0": "this year", "1": "next year" }
        \\  };
        \\  function RelativeTimeFormat(locales, options) {
        \\    if (!(this instanceof RelativeTimeFormat)) return new RelativeTimeFormat(locales, options);
        \\    var opts = options ? Obj(options) : {};
        \\    this._locale = resolveLocale(locales);
        \\    this._style = opts.style || "long";
        \\    this._numeric = opts.numeric || "always";
        \\    this._nf = new NumberFormat(this._locale);
        \\  }
        \\  defTag(RelativeTimeFormat.prototype, "Intl.RelativeTimeFormat");
        \\  RelativeTimeFormat.prototype.formatToParts = function(value, unit) {
        \\    var num = Number(value);
        \\    if (!g.Number.isFinite(num)) throw new g.RangeError("Value need to be finite number for Intl.RelativeTimeFormat");
        \\    var u = RTF_UNITS[String(unit)];
        \\    if (!u) throw new g.RangeError("Invalid unit argument for Intl.RelativeTimeFormat: " + unit);
        \\    if (this._numeric === "auto" && RTF_AUTO[u] && RTF_AUTO[u][String(num)]) {
        \\      return [{ type: "literal", value: RTF_AUTO[u][String(num)] }];
        \\    }
        \\    var isNeg = num < 0 || (num === 0 && 1 / num === -Infinity);
        \\    var absVal = g.Math.abs(num);
        \\    var numParts = this._nf.formatToParts(absVal);
        \\    for (var i = 0; i < numParts.length; i++) numParts[i].unit = u;
        \\    var label = this._style === "narrow" ? RTF_NARROW[u] :
        \\                (this._style === "short" ? RTF_SHORT[u] : (absVal === 1 ? u : u + "s"));
        \\    var parts = [];
        \\    if (isNeg) {
        \\      for (var j = 0; j < numParts.length; j++) parts.push(numParts[j]);
        \\      parts.push({ type: "literal", value: " " + label + " ago" });
        \\    } else {
        \\      parts.push({ type: "literal", value: "in " });
        \\      for (var k = 0; k < numParts.length; k++) parts.push(numParts[k]);
        \\      parts.push({ type: "literal", value: " " + label });
        \\    }
        \\    return parts;
        \\  };
        \\  RelativeTimeFormat.prototype.format = function(value, unit) {
        \\    var parts = this.formatToParts(value, unit);
        \\    var out = "";
        \\    for (var i = 0; i < parts.length; i++) out += parts[i].value;
        \\    return out;
        \\  };
        \\  RelativeTimeFormat.prototype.resolvedOptions = function() {
        \\    return {
        \\      locale: this._locale,
        \\      style: this._style,
        \\      numeric: this._numeric,
        \\      numberingSystem: "latn"
        \\    };
        \\  };
        \\  RelativeTimeFormat.supportedLocalesOf = supportedLocalesOf;
        \\
        \\  // 5. Intl.PluralRules
        \\  var NO_PLURAL_LANGS = { zh: true, ja: true, ko: true, vi: true, th: true, id: true, ms: true };
        \\  function PluralRules(locales, options) {
        \\    if (!(this instanceof PluralRules)) return new PluralRules(locales, options);
        \\    var opts = options ? Obj(options) : {};
        \\    this._locale = resolveLocale(locales);
        \\    this._lang = this._locale.split("-")[0].toLowerCase();
        \\    this._type = opts.type || "cardinal";
        \\    this._minInt = opts.minimumIntegerDigits !== undefined ? (opts.minimumIntegerDigits | 0) : 1;
        \\    this._minFrac = opts.minimumFractionDigits !== undefined ? (opts.minimumFractionDigits | 0) : 0;
        \\    this._maxFrac = opts.maximumFractionDigits !== undefined ? (opts.maximumFractionDigits | 0) : g.Math.max(this._minFrac, 3);
        \\  }
        \\  defTag(PluralRules.prototype, "Intl.PluralRules");
        \\  PluralRules.prototype.select = function(n) {
        \\    var v = Number(n);
        \\    if (!g.Number.isFinite(v)) return "other";
        \\    if (NO_PLURAL_LANGS[this._lang]) return "other";
        \\    var av = g.Math.abs(v);
        \\    if (this._type === "ordinal") {
        \\      var m10 = av % 10;
        \\      var m100 = av % 100;
        \\      if (m10 === 1 && m100 !== 11) return "one";
        \\      if (m10 === 2 && m100 !== 12) return "two";
        \\      if (m10 === 3 && m100 !== 13) return "few";
        \\      return "other";
        \\    }
        \\    return (av === 1 && this._minFrac === 0) ? "one" : "other";
        \\  };
        \\  PluralRules.prototype.resolvedOptions = function() {
        \\    var cats = NO_PLURAL_LANGS[this._lang] ? ["other"] : (this._type === "ordinal" ? ["one", "two", "few", "other"] : ["one", "other"]);
        \\    return {
        \\      locale: this._locale,
        \\      type: this._type,
        \\      minimumIntegerDigits: this._minInt,
        \\      minimumFractionDigits: this._minFrac,
        \\      maximumFractionDigits: this._maxFrac,
        \\      pluralCategories: cats
        \\    };
        \\  };
        \\  PluralRules.supportedLocalesOf = supportedLocalesOf;
        \\
        \\  // 6. Intl.ListFormat
        \\  function ListFormat(locales, options) {
        \\    if (!(this instanceof ListFormat)) return new ListFormat(locales, options);
        \\    var opts = options ? Obj(options) : {};
        \\    this._locale = resolveLocale(locales);
        \\    this._type = opts.type || "conjunction";
        \\    this._style = opts.style || "long";
        \\  }
        \\  defTag(ListFormat.prototype, "Intl.ListFormat");
        \\  ListFormat.prototype.formatToParts = function(iterable) {
        \\    var items = iterable === undefined ? [] : g.Array.from(iterable);
        \\    var len = items.length;
        \\    var parts = [];
        \\    if (len === 0) return parts;
        \\    for (var i = 0; i < len; i++) {
        \\      if (typeof items[i] !== "string") throw new g.TypeError("Iterable yielded non-string");
        \\    }
        \\    if (len === 1) return [{ type: "element", value: items[0] }];
        \\    var pairSep = this._type === "disjunction" ? " or " :
        \\                  (this._type === "unit" ? (this._style === "narrow" ? " " : ", ") :
        \\                  (this._style === "short" ? " & " : " and "));
        \\    var midSep = this._type === "unit" && this._style === "narrow" ? " " : ", ";
        \\    var endSep = this._type === "disjunction" ? ", or " :
        \\                 (this._type === "unit" ? midSep :
        \\                 (this._style === "short" ? ", & " : ", and "));
        \\    if (len === 2) {
        \\      return [
        \\        { type: "element", value: items[0] },
        \\        { type: "literal", value: pairSep },
        \\        { type: "element", value: items[1] }
        \\      ];
        \\    }
        \\    for (var k = 0; k < len; k++) {
        \\      parts.push({ type: "element", value: items[k] });
        \\      if (k < len - 2) parts.push({ type: "literal", value: midSep });
        \\      else if (k === len - 2) parts.push({ type: "literal", value: endSep });
        \\    }
        \\    return parts;
        \\  };
        \\  ListFormat.prototype.format = function(iterable) {
        \\    var parts = this.formatToParts(iterable);
        \\    var out = "";
        \\    for (var i = 0; i < parts.length; i++) out += parts[i].value;
        \\    return out;
        \\  };
        \\  ListFormat.prototype.resolvedOptions = function() {
        \\    return { locale: this._locale, type: this._type, style: this._style };
        \\  };
        \\  ListFormat.supportedLocalesOf = supportedLocalesOf;
        \\
        \\  // 7. Intl.Segmenter
        \\  var isCombining = function(cp) {
        \\    return (cp >= 0x0300 && cp <= 0x036F) || (cp >= 0xFE00 && cp <= 0xFE0F) || cp === 0x200D || (cp >= 0x1F3FB && cp <= 0x1F3FF);
        \\  };
        \\  var isWordChar = function(cp) {
        \\    return (cp >= 0x30 && cp <= 0x39) || (cp >= 0x41 && cp <= 0x5A) || (cp >= 0x61 && cp <= 0x7A) ||
        \\           cp === 0x5F || (cp >= 0xC0 && cp <= 0x024F) || (cp >= 0x0400 && cp <= 0x04FF);
        \\  };
        \\  var isCjkChar = function(cp) {
        \\    return (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0x3400 && cp <= 0x4DBF) ||
        \\           (cp >= 0x3040 && cp <= 0x30FF) || (cp >= 0xAC00 && cp <= 0xD7AF);
        \\  };
        \\  var computeSegments = function(str, gran) {
        \\    var segs = [];
        \\    var len = str.length;
        \\    if (len === 0) return segs;
        \\    if (gran === "word") {
        \\      var i = 0;
        \\      while (i < len) {
        \\        var cp = str.codePointAt(i);
        \\        var clen = cp > 0xFFFF ? 2 : 1;
        \\        if (isCjkChar(cp)) {
        \\          segs.push({ segment: str.slice(i, i + clen), index: i, input: str, isWordLike: true });
        \\          i += clen;
        \\        } else if (isWordChar(cp)) {
        \\          var start = i;
        \\          i += clen;
        \\          while (i < len) {
        \\            var ncp = str.codePointAt(i);
        \\            if (!isWordChar(ncp) && !(ncp === 0x27 && i + 1 < len && isWordChar(str.codePointAt(i + 1)))) break;
        \\            i += ncp > 0xFFFF ? 2 : 1;
        \\          }
        \\          segs.push({ segment: str.slice(start, i), index: start, input: str, isWordLike: true });
        \\        } else if (cp === 0x20 || cp === 0x09 || cp === 0x0A || cp === 0x0D) {
        \\          var ws = i;
        \\          i += clen;
        \\          while (i < len) {
        \\            var wcp = str.codePointAt(i);
        \\            if (wcp !== 0x20 && wcp !== 0x09 && wcp !== 0x0A && wcp !== 0x0D) break;
        \\            i += 1;
        \\          }
        \\          segs.push({ segment: str.slice(ws, i), index: ws, input: str, isWordLike: false });
        \\        } else {
        \\          segs.push({ segment: str.slice(i, i + clen), index: i, input: str, isWordLike: false });
        \\          i += clen;
        \\        }
        \\      }
        \\      return segs;
        \\    }
        \\    if (gran === "sentence") {
        \\      var s = 0;
        \\      var k = 0;
        \\      while (k < len) {
        \\        var ch = str.charAt(k);
        \\        if (ch === "." || ch === "!" || ch === "?" || ch === "\u3002" || ch === "\uff01" || ch === "\uff1f" || ch === "\n") {
        \\          k++;
        \\          while (k < len && (str.charAt(k) === "\"" || str.charAt(k) === "'" || str.charAt(k) === ")" || str.charAt(k) === "]")) k++;
        \\          while (k < len && (str.charAt(k) === " " || str.charAt(k) === "\t")) k++;
        \\          segs.push({ segment: str.slice(s, k), index: s, input: str });
        \\          s = k;
        \\        } else {
        \\          k++;
        \\        }
        \\      }
        \\      if (s < len) segs.push({ segment: str.slice(s, len), index: s, input: str });
        \\      return segs;
        \\    }
        \\    var gIdx = 0;
        \\    while (gIdx < len) {
        \\      var gStart = gIdx;
        \\      var gcp = str.codePointAt(gIdx);
        \\      gIdx += gcp > 0xFFFF ? 2 : 1;
        \\      while (gIdx < len) {
        \\        var nextCp = str.codePointAt(gIdx);
        \\        if (nextCp === 0x200D) {
        \\          gIdx += 1;
        \\          if (gIdx < len) {
        \\            var joinCp = str.codePointAt(gIdx);
        \\            gIdx += joinCp > 0xFFFF ? 2 : 1;
        \\          }
        \\        } else if (isCombining(nextCp)) {
        \\          gIdx += nextCp > 0xFFFF ? 2 : 1;
        \\        } else {
        \\          break;
        \\        }
        \\      }
        \\      segs.push({ segment: str.slice(gStart, gIdx), index: gStart, input: str });
        \\    }
        \\    return segs;
        \\  };
        \\  function Segmenter(locales, options) {
        \\    if (!(this instanceof Segmenter)) return new Segmenter(locales, options);
        \\    var opts = options ? Obj(options) : {};
        \\    this._locale = resolveLocale(locales);
        \\    this._granularity = opts.granularity || "grapheme";
        \\  }
        \\  defTag(Segmenter.prototype, "Intl.Segmenter");
        \\  Segmenter.prototype.segment = function(input) {
        \\    var str = String(input);
        \\    var segs = computeSegments(str, this._granularity);
        \\    var segmentsObj = {
        \\      containing: function(index) {
        \\        var idx = g.Math.trunc(Number(index)) || 0;
        \\        if (idx < 0 || idx >= str.length) return undefined;
        \\        for (var i = 0; i < segs.length; i++) {
        \\          var sg = segs[i];
        \\          if (idx >= sg.index && idx < sg.index + sg.segment.length) return sg;
        \\        }
        \\        return undefined;
        \\      }
        \\    };
        \\    if (symIterator) {
        \\      segmentsObj[symIterator] = function() {
        \\        var pos = 0;
        \\        var iter = {
        \\          next: function() {
        \\            if (pos < segs.length) return { value: segs[pos++], done: false };
        \\            return { value: undefined, done: true };
        \\          }
        \\        };
        \\        iter[symIterator] = function() { return iter; };
        \\        return iter;
        \\      };
        \\    }
        \\    return segmentsObj;
        \\  };
        \\  Segmenter.prototype.resolvedOptions = function() {
        \\    return { locale: this._locale, granularity: this._granularity };
        \\  };
        \\  Segmenter.supportedLocalesOf = supportedLocalesOf;
        \\
        \\  // 8. Intl.DisplayNames
        \\  var DN_LANG = {
        \\    en: "English", zh: "Chinese", "zh-Hans": "Simplified Chinese", "zh-Hant": "Traditional Chinese",
        \\    ja: "Japanese", ko: "Korean", fr: "French", de: "German", es: "Spanish", pt: "Portuguese",
        \\    ru: "Russian", ar: "Arabic", hi: "Hindi", it: "Italian", nl: "Dutch", sv: "Swedish",
        \\    pl: "Polish", tr: "Turkish", vi: "Vietnamese", th: "Thai", id: "Indonesian", uk: "Ukrainian",
        \\    he: "Hebrew", el: "Greek", cs: "Czech", da: "Danish", fi: "Finnish", no: "Norwegian",
        \\    nb: "Norwegian Bokm\u00e5l", ro: "Romanian", hu: "Hungarian"
        \\  };
        \\  var DN_REGION = {
        \\    US: "United States", CN: "China", JP: "Japan", GB: "United Kingdom", UK: "United Kingdom",
        \\    DE: "Germany", FR: "France", KR: "South Korea", CA: "Canada", AU: "Australia",
        \\    IN: "India", BR: "Brazil", RU: "Russia", IT: "Italy", ES: "Spain", MX: "Mexico",
        \\    NL: "Netherlands", SE: "Sweden", CH: "Switzerland", SG: "Singapore", HK: "Hong Kong SAR China",
        \\    TW: "Taiwan", NZ: "New Zealand", IE: "Ireland", PL: "Poland", TR: "T\u00fcrkiye",
        \\    VN: "Vietnam", TH: "Thailand", ID: "Indonesia", MY: "Malaysia", PH: "Philippines",
        \\    ZA: "South Africa", AE: "United Arab Emirates", SA: "Saudi Arabia", IL: "Israel",
        \\    AR: "Argentina", CL: "Chile", CO: "Colombia", AT: "Austria", BE: "Belgium",
        \\    DK: "Denmark", FI: "Finland", NO: "Norway", PT: "Portugal", CZ: "Czechia",
        \\    GR: "Greece", UA: "Ukraine", EU: "European Union"
        \\  };
        \\  var DN_CURRENCY = {
        \\    USD: "US Dollar", EUR: "Euro", GBP: "British Pound", CNY: "Chinese Yuan", JPY: "Japanese Yen",
        \\    KRW: "South Korean Won", CAD: "Canadian Dollar", AUD: "Australian Dollar", CHF: "Swiss Franc",
        \\    HKD: "Hong Kong Dollar", SGD: "Singapore Dollar", TWD: "New Taiwan Dollar", INR: "Indian Rupee",
        \\    BRL: "Brazilian Real", RUB: "Russian Ruble", MXN: "Mexican Peso", SEK: "Swedish Krona",
        \\    NOK: "Norwegian Krone", DKK: "Danish Krone", NZD: "New Zealand Dollar", ZAR: "South African Rand",
        \\    TRY: "Turkish Lira", PLN: "Polish Zloty", THB: "Thai Baht", VND: "Vietnamese Dong",
        \\    IDR: "Indonesian Rupiah", MYR: "Malaysian Ringgit", PHP: "Philippine Peso", AED: "UAE Dirham",
        \\    SAR: "Saudi Riyal"
        \\  };
        \\  var DN_SCRIPT = {
        \\    Latn: "Latin", Hans: "Simplified", Hant: "Traditional", Jpan: "Japanese", Kore: "Korean",
        \\    Cyrl: "Cyrillic", Arab: "Arabic", Deva: "Devanagari", Grek: "Greek", Hebr: "Hebrew",
        \\    Thai: "Thai", Hang: "Hangul", Hani: "Han", Hira: "Hiragana", Kana: "Katakana"
        \\  };
        \\  function DisplayNames(locales, options) {
        \\    if (!(this instanceof DisplayNames)) return new DisplayNames(locales, options);
        \\    if (!options || typeof options !== "object" || !options.type) {
        \\      throw new g.TypeError("Intl.DisplayNames requires options with a valid type");
        \\    }
        \\    this._locale = resolveLocale(locales);
        \\    this._type = String(options.type);
        \\    this._style = options.style || "long";
        \\    this._fallback = options.fallback || "code";
        \\    this._languageDisplay = options.languageDisplay || "dialect";
        \\  }
        \\  defTag(DisplayNames.prototype, "Intl.DisplayNames");
        \\  DisplayNames.prototype.of = function(code) {
        \\    var s = String(code);
        \\    var res = undefined;
        \\    if (this._type === "language") {
        \\      var canon = canonicalizeTag(s);
        \\      res = DN_LANG[canon];
        \\      if (!res) {
        \\        var ps = canon.split("-");
        \\        var base = DN_LANG[ps[0]];
        \\        if (base && ps.length > 1 && DN_REGION[ps[ps.length - 1]]) {
        \\          res = base + " (" + DN_REGION[ps[ps.length - 1]] + ")";
        \\        } else {
        \\          res = base;
        \\        }
        \\      }
        \\    } else if (this._type === "region") {
        \\      res = DN_REGION[s.toUpperCase()];
        \\    } else if (this._type === "currency") {
        \\      res = DN_CURRENCY[s.toUpperCase()];
        \\    } else if (this._type === "script") {
        \\      var sc = s.charAt(0).toUpperCase() + s.slice(1).toLowerCase();
        \\      res = DN_SCRIPT[sc];
        \\    }
        \\    if (res !== undefined) return res;
        \\    return this._fallback === "none" ? undefined : s;
        \\  };
        \\  DisplayNames.prototype.resolvedOptions = function() {
        \\    var r = { locale: this._locale, style: this._style, type: this._type, fallback: this._fallback };
        \\    if (this._type === "language") r.languageDisplay = this._languageDisplay;
        \\    return r;
        \\  };
        \\  DisplayNames.supportedLocalesOf = supportedLocalesOf;
        \\
        \\  // 9. Intl.Collator (lightweight bonus)
        \\  function Collator(locales, options) {
        \\    if (!(this instanceof Collator)) return new Collator(locales, options);
        \\    var opts = options ? Obj(options) : {};
        \\    this._locale = resolveLocale(locales);
        \\    this._usage = opts.usage || "sort";
        \\    this._sensitivity = opts.sensitivity || "variant";
        \\    this._numeric = !!opts.numeric;
        \\  }
        \\  defTag(Collator.prototype, "Intl.Collator");
        \\  Collator.prototype.compare = function(a, b) {
        \\    var sa = String(a);
        \\    var sb = String(b);
        \\    if (this._sensitivity === "base" || this._sensitivity === "accent") {
        \\      sa = sa.toLowerCase();
        \\      sb = sb.toLowerCase();
        \\    }
        \\    return sa < sb ? -1 : (sa > sb ? 1 : 0);
        \\  };
        \\  Collator.prototype.resolvedOptions = function() {
        \\    return {
        \\      locale: this._locale,
        \\      usage: this._usage,
        \\      sensitivity: this._sensitivity,
        \\      ignorePunctuation: false,
        \\      collation: "default",
        \\      numeric: this._numeric,
        \\      caseFirst: "false"
        \\    };
        \\  };
        \\  Collator.supportedLocalesOf = supportedLocalesOf;
        \\
        \\  var intl = {
        \\    DateTimeFormat: DateTimeFormat,
        \\    NumberFormat: NumberFormat,
        \\    RelativeTimeFormat: RelativeTimeFormat,
        \\    PluralRules: PluralRules,
        \\    ListFormat: ListFormat,
        \\    Segmenter: Segmenter,
        \\    Locale: Locale,
        \\    DisplayNames: DisplayNames,
        \\    Collator: Collator,
        \\    getCanonicalLocales: function(locales) { return normalizeLocales(locales); }
        \\  };
        \\  defTag(intl, "Intl");
        \\  return intl;
        \\})
    ;

    const fn_val = unsafe { JS_Eval(ctx, intl_js.ptr, intl_js.len, "<wtg-intl>", 0) };
    if (jsIsException(fn_val)) {
        wtgClearExc(ctx);
        JS_FreeValue(ctx, fn_val);
        return;
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;

    const args: [1]JSValue = [ global ];
    const intl_obj = unsafe { JS_Call(ctx, fn_val, jsUndefined(), 1, @ptrCast(&args[0])) };
    if (jsIsException(intl_obj)) {
        wtgClearExc(ctx);
        JS_FreeValue(ctx, intl_obj);
        return;
    }
    wtgSetGlobalAll(ctx, global, "Intl", intl_obj);
    JS_FreeValue(ctx, intl_obj);
}

@c fn wtgNotifCtor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!wtgIsObj(this_val)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Notification': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Notification': 1 argument required, but only 0 present.");
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const notif_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Notification") };
    defer JS_FreeValue(ctx, notif_ctor);

    let proto = unsafe { JS_GetPropertyStr(ctx, this_val, "prototype") };
    if (!wtgIsObj(proto)) {
        JS_FreeValue(ctx, proto);
        proto = unsafe { JS_GetPropertyStr(ctx, notif_ctor, "prototype") };
    }
    const inst = wtgObjectCreate(ctx, global, proto);
    JS_FreeValue(ctx, proto);
    if (jsIsException(inst)) return inst;

    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        const et_res = unsafe { JS_Call(ctx, et_ctor, inst, 0, @ptrCast(&et_ctor)) };
        if (jsIsException(et_res)) wtgClearExc(ctx);
        JS_FreeValue(ctx, et_res);
    }
    JS_FreeValue(ctx, et_ctor);

    const title_js = wtgToJsString(ctx, wtgGetArg(argc, argv, 0));
    if (jsIsException(title_js)) {
        JS_FreeValue(ctx, inst);
        return title_js;
    }
    unsafe { * = JS_SetPropertyStr(ctx, inst, "title", title_js); }

    const raw_opts = wtgGetArg(argc, argv, 1);
    const has_opts = wtgIsObj(raw_opts);

    let body_v = jsNewString(ctx, "");
    let icon_v = jsNewString(ctx, "");
    let tag_v = jsNewString(ctx, "");
    let lang_v = jsNewString(ctx, "");
    let dir_v = jsNewString(ctx, "auto");
    let silent_v = jsBool(false);
    let req_int_v = jsBool(false);
    let data_v = jsNull();

    if (has_opts) {
        const ob = unsafe { JS_GetPropertyStr(ctx, raw_opts, "body") };
        if (!jsIsUndefined(ob)) {
            JS_FreeValue(ctx, body_v);
            body_v = wtgToJsString(ctx, ob);
            if (jsIsException(body_v)) { JS_FreeValue(ctx, ob); return body_v; }
        }
        JS_FreeValue(ctx, ob);

        const oi = unsafe { JS_GetPropertyStr(ctx, raw_opts, "icon") };
        if (!jsIsUndefined(oi)) {
            JS_FreeValue(ctx, icon_v);
            icon_v = wtgToJsString(ctx, oi);
            if (jsIsException(icon_v)) { JS_FreeValue(ctx, oi); return icon_v; }
        }
        JS_FreeValue(ctx, oi);

        const ot = unsafe { JS_GetPropertyStr(ctx, raw_opts, "tag") };
        if (!jsIsUndefined(ot)) {
            JS_FreeValue(ctx, tag_v);
            tag_v = wtgToJsString(ctx, ot);
            if (jsIsException(tag_v)) { JS_FreeValue(ctx, ot); return tag_v; }
        }
        JS_FreeValue(ctx, ot);

        const ol = unsafe { JS_GetPropertyStr(ctx, raw_opts, "lang") };
        if (!jsIsUndefined(ol)) {
            JS_FreeValue(ctx, lang_v);
            lang_v = wtgToJsString(ctx, ol);
            if (jsIsException(lang_v)) { JS_FreeValue(ctx, ol); return lang_v; }
        }
        JS_FreeValue(ctx, ol);

        const od = unsafe { JS_GetPropertyStr(ctx, raw_opts, "dir") };
        if (!jsIsUndefined(od)) {
            JS_FreeValue(ctx, dir_v);
            dir_v = wtgToJsString(ctx, od);
            if (jsIsException(dir_v)) { JS_FreeValue(ctx, od); return dir_v; }
        }
        JS_FreeValue(ctx, od);

        const os = unsafe { JS_GetPropertyStr(ctx, raw_opts, "silent") };
        silent_v = jsBool(jsToBool(ctx, os));
        JS_FreeValue(ctx, os);

        const or_i = unsafe { JS_GetPropertyStr(ctx, raw_opts, "requireInteraction") };
        req_int_v = jsBool(jsToBool(ctx, or_i));
        JS_FreeValue(ctx, or_i);

        const odata = unsafe { JS_GetPropertyStr(ctx, raw_opts, "data") };
        if (!jsIsUndefined(odata)) {
            const sc_fn = unsafe { JS_GetPropertyStr(ctx, global, "structuredClone") };
            let cloned_data = odata;
            if (JS_IsFunction(ctx, sc_fn)) {
                const sc_args: [1]JSValue = [ odata ];
                cloned_data = unsafe { JS_Call(ctx, sc_fn, jsUndefined(), 1, @ptrCast(&sc_args[0])) };
                JS_FreeValue(ctx, odata);
            }
            JS_FreeValue(ctx, sc_fn);
            if (jsIsException(cloned_data)) {
                JS_FreeValue(ctx, body_v);
                JS_FreeValue(ctx, icon_v);
                JS_FreeValue(ctx, tag_v);
                JS_FreeValue(ctx, lang_v);
                JS_FreeValue(ctx, dir_v);
                JS_FreeValue(ctx, silent_v);
                JS_FreeValue(ctx, req_int_v);
                JS_FreeValue(ctx, data_v);
                JS_FreeValue(ctx, inst);
                return cloned_data;
            }
            JS_FreeValue(ctx, data_v);
            data_v = cloned_data;
        } else {
            JS_FreeValue(ctx, odata);
        }
    }

    unsafe {
        * = JS_SetPropertyStr(ctx, inst, "body", body_v);
        * = JS_SetPropertyStr(ctx, inst, "icon", icon_v);
        * = JS_SetPropertyStr(ctx, inst, "tag", tag_v);
        * = JS_SetPropertyStr(ctx, inst, "lang", lang_v);
        * = JS_SetPropertyStr(ctx, inst, "dir", dir_v);
        * = JS_SetPropertyStr(ctx, inst, "silent", silent_v);
        * = JS_SetPropertyStr(ctx, inst, "requireInteraction", req_int_v);
        * = JS_SetPropertyStr(ctx, inst, "data", data_v);
    }
    return inst;
}

@c fn wtgNotifClose(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn wtgNotifPermissionGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return jsNewString(ctx, "default");
}

@c fn wtgNotifMaxActionsGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsInt(2);
}

@c fn wtgNotifRequestPermission(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const res_str = jsNewString(ctx, "default");
    defer JS_FreeValue(ctx, res_str);
    const cb = wtgGetArg(argc, argv, 0);
    if (JS_IsFunction(ctx, cb)) {
        const args: [1]JSValue = [ res_str ];
        const r = unsafe { JS_Call(ctx, cb, jsUndefined(), 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    return wtgPromiseResolve(ctx, global, res_str);
}

pub fn installNotification(ctx: *JSContext, global: JSValue) {
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global, "EventTarget") };
    let parent_proto = jsUndefined();
    if (JS_IsFunction(ctx, et_ctor)) {
        parent_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
    } else {
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
        parent_proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
        JS_FreeValue(ctx, obj_ctor);
    }
    JS_FreeValue(ctx, et_ctor);

    const proto = wtgObjectCreate(ctx, global, parent_proto);
    JS_FreeValue(ctx, parent_proto);

    const ctor = JS_NewCFunction2(ctx, wtgNotifCtor, "Notification", 2, WTG_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    JS_SetConstructor(ctx, ctor, proto);
    webidlDefineToStringTag(ctx, proto, "Notification");

    const close_fn = JS_NewCFunction2(ctx, wtgNotifClose, "close", 0, JS_CFUNC_generic, 0);
    wtgMarkNative(ctx, global, close_fn, "close");
    unsafe { * = JS_SetPropertyStr(ctx, proto, "close", close_fn); }
    JS_FreeValue(ctx, proto);

    const perm_get = JS_NewCFunction2(ctx, wtgNotifPermissionGet, "get permission", 0, JS_CFUNC_generic, 0);
    const perm_atom = JS_NewAtom(ctx, "permission");
    * = JS_DefinePropertyGetSet(ctx, ctor, perm_atom, perm_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, perm_atom);

    const ma_get = JS_NewCFunction2(ctx, wtgNotifMaxActionsGet, "get maxActions", 0, JS_CFUNC_generic, 0);
    const ma_atom = JS_NewAtom(ctx, "maxActions");
    * = JS_DefinePropertyGetSet(ctx, ctor, ma_atom, ma_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, ma_atom);

    const req_fn = JS_NewCFunction2(ctx, wtgNotifRequestPermission, "requestPermission", 1, JS_CFUNC_generic, 0);
    wtgMarkNative(ctx, global, req_fn, "requestPermission");
    unsafe { * = JS_SetPropertyStr(ctx, ctor, "requestPermission", req_fn); }

    wtgMarkNative(ctx, global, ctor, "Notification");
    wtgDefineGlobalCWEAll(ctx, global, "Notification", ctor);
    JS_FreeValue(ctx, ctor);
}

const WTG_JS_TAG_SYMBOL: i64 = -8;

pub fn wtgGetBidiLogState(ctx: *JSContext, global: JSValue, create_if_missing: bool): JSValue {
    const existing = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_bidi_log") };
    if (wtgIsObj(existing)) return existing;
    JS_FreeValue(ctx, existing);
    if (!create_if_missing) return jsUndefined();
    const st = JS_NewObject(ctx);
    const listeners = JS_NewArray(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "subs", jsInt(0));
        * = JS_SetPropertyStr(ctx, st, "listeners", listeners);
        * = JS_DefinePropertyValueStr(
            ctx,
            global,
            "__capsurf_bidi_log",
            JS_DupValue(ctx, st),
            JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE,
        );
    }
    return st;
}

fn wtgBidiSerializeArg(ctx: *JSContext, val: JSValue): JSValue {
    const o = JS_NewObject(ctx);
    if (val.tag == JS_TAG_STRING) {
        unsafe {
            * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "string"));
            * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, val));
        }
        return o;
    }
    if (val.tag == JS_TAG_INT) {
        unsafe {
            * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "number"));
            * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, val));
        }
        return o;
    }
    if (val.tag == JS_TAG_FLOAT64) {
        let fv: f64 = 0.0;
        * = JS_ToFloat64(ctx, &fv, val);
        unsafe { * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "number")); }
        if (std.math.isNan(fv)) {
            unsafe { * = JS_SetPropertyStr(ctx, o, "value", jsNewString(ctx, "NaN")); }
        } else if (std.math.isPositiveInf(fv)) {
            unsafe { * = JS_SetPropertyStr(ctx, o, "value", jsNewString(ctx, "Infinity")); }
        } else if (std.math.isNegativeInf(fv)) {
            unsafe { * = JS_SetPropertyStr(ctx, o, "value", jsNewString(ctx, "-Infinity")); }
        } else {
            unsafe { * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, val)); }
        }
        return o;
    }
    if (val.tag == JS_TAG_BOOL) {
        unsafe {
            * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "boolean"));
            * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, val));
        }
        return o;
    }
    if (jsIsNull(val)) {
        unsafe { * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "null")); }
        return o;
    }
    if (jsIsUndefined(val)) {
        unsafe { * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "undefined")); }
        return o;
    }
    if (val.tag == WTG_JS_TAG_SYMBOL) {
        unsafe { * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "symbol")); }
        return o;
    }
    unsafe { * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "object")); }
    return o;
}

fn wtgConsoleAppendValSafe(ctx: *JSContext, alloc: std.mem.Allocator, out: *OwnedBytes, val: JSValue) {
    if (val.tag == WTG_JS_TAG_SYMBOL) {
        out.appendSlice("Symbol()") catch {};
        return;
    }
    if (wtgConsoleIsLargeArrayOrTypedArray(ctx, val)) {
        out.appendSlice("[Array]") catch {};
        return;
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        wtgClearExc(ctx);
        out.appendSlice("[object]") catch {};
        return;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len > 0) {
        out.appendSlice(unsafe { ptr.?[0..len] }) catch {};
    }
}

fn wtgConsoleFormatArgs(ctx: *JSContext, alloc: std.mem.Allocator, argc: i32, argv: [*]const JSValue!): []u8 {
    if (argc <= 0) return "";
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    const n: usize = @intCast(argc);
    const first = unsafe { argv[0] };
    if (n >= 2 && first.tag == JS_TAG_STRING) {
        let flen: usize = 0;
        const fptr = JS_ToCStringLen2(ctx, &flen, first, 0);
        if (fptr != null) {
            defer JS_FreeCString(ctx, fptr);
            const fmt_s = unsafe { fptr.?[0..flen] };
            let has_pct = false;
            let k: usize = 0;
            while (k + 1 < fmt_s.len) : (k += 1) {
                if (fmt_s[k] == '%') {
                    has_pct = true;
                    break;
                }
            }
            if (has_pct) {
                let arg_idx: usize = 1;
                let i: usize = 0;
                while (i < fmt_s.len) {
                    if (fmt_s[i] == '%' && i + 1 < fmt_s.len) {
                        const spec = fmt_s[i + 1];
                        if (spec == '%') {
                            out.appendByte('%') catch {};
                            i += 2;
                            continue;
                        }
                        if (arg_idx < n && (spec == 'd' || spec == 'i' || spec == 'f' || spec == 's' || spec == 'o' || spec == 'O' || spec == 'c')) {
                            const arg = unsafe { argv[arg_idx] };
                            arg_idx += 1;
                            if (spec == 'd' || spec == 'i') {
                                if (arg.tag == WTG_JS_TAG_SYMBOL) {
                                    out.appendSlice("NaN") catch {};
                                } else {
                                    let fv: f64 = 0.0;
                                    if (JS_ToFloat64(ctx, &fv, arg) < 0) {
                                        wtgClearExc(ctx);
                                        out.appendSlice("NaN") catch {};
                                    } else if (std.math.isNan(fv) || std.math.isInf(fv)) {
                                        out.appendSlice("NaN") catch {};
                                    } else {
                                        const iv = @as(i64, @intFromFloat(@trunc(fv)));
                                        let nbuf: [64]u8 = [0; 64];
                                        const ns = std.fmt.bufPrint(&nbuf, "{d}", .{ iv }) catch "0";
                                        out.appendSlice(ns) catch {};
                                    }
                                }
                            } else if (spec == 'f') {
                                if (arg.tag == WTG_JS_TAG_SYMBOL) {
                                    out.appendSlice("NaN") catch {};
                                } else {
                                    let fv: f64 = 0.0;
                                    if (JS_ToFloat64(ctx, &fv, arg) < 0) {
                                        wtgClearExc(ctx);
                                        out.appendSlice("NaN") catch {};
                                    } else if (std.math.isNan(fv)) {
                                        out.appendSlice("NaN") catch {};
                                    } else {
                                        let nbuf: [64]u8 = [0; 64];
                                        const ns = std.fmt.bufPrint(&nbuf, "{d}", .{ fv }) catch "0";
                                        out.appendSlice(ns) catch {};
                                    }
                                }
                            } else if (spec == 'c') {
                                // CSS format specifier consumes arg without emitting text
                            } else {
                                wtgConsoleAppendValSafe(ctx, alloc, &out, arg);
                            }
                            i += 2;
                            continue;
                        }
                    }
                    out.appendByte(fmt_s[i]) catch {};
                    i += 1;
                }
                while (arg_idx < n) : (arg_idx += 1) {
                    if (out.items.len > 0) out.appendByte(' ') catch {};
                    wtgConsoleAppendValSafe(ctx, alloc, &out, unsafe { argv[arg_idx] });
                }
                return unsafe { alloc.dupe(u8, out.items) } catch unreachable;
            }
        }
    }
    let i: usize = 0;
    while (i < n) : (i += 1) {
        if (i > 0) out.appendByte(' ') catch {};
        wtgConsoleAppendValSafe(ctx, alloc, &out, unsafe { argv[i] });
    }
    return unsafe { alloc.dupe(u8, out.items) } catch unreachable;
}

fn wtgBidiEmitConsole(ctx: *JSContext, method: []const u8, level: []const u8, text: []const u8, argc: i32, argv: [*]const JSValue!) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const st = wtgGetBidiLogState(ctx, global, false);
    if (!wtgIsObj(st)) return;
    defer JS_FreeValue(ctx, st);

    const subs_v = unsafe { JS_GetPropertyStr(ctx, st, "subs") };
    let subs: i32 = 0;
    * = JS_ToInt32(ctx, &subs, subs_v);
    JS_FreeValue(ctx, subs_v);
    if (subs <= 0) return;

    const listeners = unsafe { JS_GetPropertyStr(ctx, st, "listeners") };
    defer JS_FreeValue(ctx, listeners);
    if (!wtgIsObj(listeners)) return;
    const len_v = unsafe { JS_GetPropertyStr(ctx, listeners, "length") };
    let llen: i32 = 0;
    * = JS_ToInt32(ctx, &llen, len_v);
    JS_FreeValue(ctx, len_v);
    if (llen <= 0) return;

    const entry = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, entry);
    const args_arr = JS_NewArray(ctx);
    let ai: i32 = 0;
    while (ai < argc) : (ai += 1) {
        const idx: usize = @intCast(ai);
        const ser = wtgBidiSerializeArg(ctx, unsafe { argv[idx] });
        * = JS_SetPropertyUint32(ctx, args_arr, @intCast(ai), ser);
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, entry, "type", jsNewString(ctx, "console"));
        * = JS_SetPropertyStr(ctx, entry, "method", jsNewString(ctx, method));
        * = JS_SetPropertyStr(ctx, entry, "level", jsNewString(ctx, level));
        * = JS_SetPropertyStr(ctx, entry, "text", jsNewString(ctx, text));
        * = JS_SetPropertyStr(ctx, entry, "timestamp", jsFloat(wtgDateNow(ctx, global)));
        * = JS_SetPropertyStr(ctx, entry, "args", args_arr);
    }

    const alloc = std.heap.c_allocator;
    const count: usize = @intCast(llen);
    let snap = unsafe { alloc.alloc(JSValue, count) } catch return;
    defer unsafe { alloc.free(snap); }
    let i: usize = 0;
    while (i < count) : (i += 1) {
        snap[i] = JS_GetPropertyUint32(ctx, listeners, @intCast(i));
    }
    i = 0;
    while (i < count) : (i += 1) {
        if (JS_IsFunction(ctx, snap[i])) {
            const call_args: [1]JSValue = [ entry ];
            const r = unsafe { JS_Call(ctx, snap[i], jsUndefined(), 1, @ptrCast(&call_args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, snap[i]);
    }
}

fn wtgConsoleLabelToSlice(ctx: *JSContext, alloc: std.mem.Allocator, argc: i32, argv: [*]const JSValue!): ([]u8)? {
    if (argc < 1 || jsIsUndefined(unsafe { argv[0] })) {
        return unsafe { alloc.dupe(u8, "default") } catch unreachable;
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const out = unsafe { alloc.alloc(u8, len) } catch return "";
    if (len > 0) unsafe { @memcpy(out, ptr.?[0..len]); }
    return out;
}

fn wtgConsoleAtomFromSlice(ctx: *JSContext, s: []const u8): u32 {
    const js_s = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, js_s);
    return JS_ValueToAtom(ctx, js_s);
}

@c fn wtgConsoleTime(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const timers = unsafe { JS_GetPropertyStr(ctx, state, "timers") };
    defer JS_FreeValue(ctx, timers);
    const alloc = std.heap.c_allocator;
    const k = wtgConsoleLabelToSlice(ctx, alloc, argc, argv) orelse return jsException();
    defer unsafe { alloc.free(k); }
    const atom = wtgConsoleAtomFromSlice(ctx, k);
    defer JS_FreeAtom(ctx, atom);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    * = JS_SetProperty(ctx, timers, atom, jsFloat(wtgDateNow(ctx, global)));
    return jsUndefined();
}

@c fn wtgConsoleTimeLog(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const timers = unsafe { JS_GetPropertyStr(ctx, state, "timers") };
    defer JS_FreeValue(ctx, timers);

    const alloc = std.heap.c_allocator;
    const k = wtgConsoleLabelToSlice(ctx, alloc, argc, argv) orelse return jsException();
    defer unsafe { alloc.free(k); }
    const atom = wtgConsoleAtomFromSlice(ctx, k);
    defer JS_FreeAtom(ctx, atom);

    const start_v = JS_GetProperty(ctx, timers, atom);
    defer JS_FreeValue(ctx, start_v);
    if (jsIsUndefined(start_v)) {
        const msg = std.fmt.allocPrint(alloc, "Timer '{s}' does not exist", .{ k }) catch return jsUndefined();
        defer unsafe { alloc.free(msg); }
        const mv = jsNewString(ctx, msg);
        defer JS_FreeValue(ctx, mv);
        const args: [1]JSValue = [ mv ];
        unsafe { wtgBidiEmitConsole(ctx, "timeLog", "warn", msg, 1, @ptrCast(&args[0])); }
        const warn_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_warn") };
        defer JS_FreeValue(ctx, warn_fn);
        if (JS_IsFunction(ctx, warn_fn)) {
            const r = unsafe { JS_Call(ctx, warn_fn, c_obj, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
        return jsUndefined();
    }

    let start_ms: f64 = 0.0;
    * = JS_ToFloat64(ctx, &start_ms, start_v);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const elapsed = wtgDateNow(ctx, global) - start_ms;
    const msg = std.fmt.allocPrint(alloc, "{s}: {d} ms", .{ k, elapsed }) catch return jsUndefined();
    defer unsafe { alloc.free(msg); }

    const extra_count: usize = if (argc > 1) @intCast(argc - 1) else 0;
    let args = unsafe { alloc.alloc(JSValue, 1 + extra_count) } catch return jsUndefined();
    defer unsafe { alloc.free(args); }
    args[0] = jsNewString(ctx, msg);
    defer JS_FreeValue(ctx, args[0]);
    let i: usize = 0;
    while (i < extra_count) : (i += 1) {
        args[1 + i] = unsafe { argv[i + 1] };
    }
    const total_argc: i32 = @intCast(1 + extra_count);
    const full_text = unsafe { wtgConsoleFormatArgs(ctx, alloc, total_argc, @ptrCast(&args[0])) };
    defer unsafe { alloc.free(full_text); }
    unsafe { wtgBidiEmitConsole(ctx, "timeLog", "info", full_text, total_argc, @ptrCast(&args[0])); }

    const log_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_log") };
    defer JS_FreeValue(ctx, log_fn);
    if (JS_IsFunction(ctx, log_fn)) {
        const r = unsafe { JS_Call(ctx, log_fn, c_obj, total_argc, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn wtgConsoleTimeEnd(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const timers = unsafe { JS_GetPropertyStr(ctx, state, "timers") };
    defer JS_FreeValue(ctx, timers);

    const alloc = std.heap.c_allocator;
    const k = wtgConsoleLabelToSlice(ctx, alloc, argc, argv) orelse return jsException();
    defer unsafe { alloc.free(k); }
    const atom = wtgConsoleAtomFromSlice(ctx, k);
    defer JS_FreeAtom(ctx, atom);

    const start_v = JS_GetProperty(ctx, timers, atom);
    defer JS_FreeValue(ctx, start_v);
    if (jsIsUndefined(start_v)) {
        const msg = std.fmt.allocPrint(alloc, "Timer '{s}' does not exist", .{ k }) catch return jsUndefined();
        defer unsafe { alloc.free(msg); }
        const mv = jsNewString(ctx, msg);
        defer JS_FreeValue(ctx, mv);
        const args: [1]JSValue = [ mv ];
        unsafe { wtgBidiEmitConsole(ctx, "timeEnd", "warn", msg, 1, @ptrCast(&args[0])); }
        const warn_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_warn") };
        defer JS_FreeValue(ctx, warn_fn);
        if (JS_IsFunction(ctx, warn_fn)) {
            const r = unsafe { JS_Call(ctx, warn_fn, c_obj, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
        return jsUndefined();
    }

    * = JS_DeleteProperty(ctx, timers, atom, 0);
    let start_ms: f64 = 0.0;
    * = JS_ToFloat64(ctx, &start_ms, start_v);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const elapsed = wtgDateNow(ctx, global) - start_ms;
    const msg = std.fmt.allocPrint(alloc, "{s}: {d} ms", .{ k, elapsed }) catch return jsUndefined();
    defer unsafe { alloc.free(msg); }
    const mv = jsNewString(ctx, msg);
    defer JS_FreeValue(ctx, mv);
    const args: [1]JSValue = [ mv ];
    unsafe { wtgBidiEmitConsole(ctx, "timeEnd", "info", msg, 1, @ptrCast(&args[0])); }

    const te_fn = unsafe { JS_GetPropertyStr(ctx, state, "native_timeEnd") };
    defer JS_FreeValue(ctx, te_fn);
    if (JS_IsFunction(ctx, te_fn)) {
        const r = unsafe { JS_Call(ctx, te_fn, c_obj, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    } else {
        const log_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_log") };
        defer JS_FreeValue(ctx, log_fn);
        if (JS_IsFunction(ctx, log_fn)) {
            const r = unsafe { JS_Call(ctx, log_fn, c_obj, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
    }
    return jsUndefined();
}

@c fn wtgConsoleCount(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const counters = unsafe { JS_GetPropertyStr(ctx, state, "counters") };
    defer JS_FreeValue(ctx, counters);

    const alloc = std.heap.c_allocator;
    const k = wtgConsoleLabelToSlice(ctx, alloc, argc, argv) orelse return jsException();
    defer unsafe { alloc.free(k); }
    const atom = wtgConsoleAtomFromSlice(ctx, k);
    defer JS_FreeAtom(ctx, atom);

    const cur_v = JS_GetProperty(ctx, counters, atom);
    defer JS_FreeValue(ctx, cur_v);
    let cur: i32 = 0;
    if (!jsIsUndefined(cur_v)) {
        * = JS_ToInt32(ctx, &cur, cur_v);
    }
    const next = cur + 1;
    * = JS_SetProperty(ctx, counters, atom, jsInt(next));

    const msg = std.fmt.allocPrint(alloc, "{s}: {d}", .{ k, next }) catch return jsUndefined();
    defer unsafe { alloc.free(msg); }
    const mv = jsNewString(ctx, msg);
    defer JS_FreeValue(ctx, mv);
    const args: [1]JSValue = [ mv ];
    unsafe { wtgBidiEmitConsole(ctx, "count", "info", msg, 1, @ptrCast(&args[0])); }
    const log_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_log") };
    defer JS_FreeValue(ctx, log_fn);
    if (JS_IsFunction(ctx, log_fn)) {
        const r = unsafe { JS_Call(ctx, log_fn, c_obj, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn wtgConsoleCountReset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const counters = unsafe { JS_GetPropertyStr(ctx, state, "counters") };
    defer JS_FreeValue(ctx, counters);

    const alloc = std.heap.c_allocator;
    const k = wtgConsoleLabelToSlice(ctx, alloc, argc, argv) orelse return jsException();
    defer unsafe { alloc.free(k); }
    const atom = wtgConsoleAtomFromSlice(ctx, k);
    defer JS_FreeAtom(ctx, atom);

    const cur_v = JS_GetProperty(ctx, counters, atom);
    defer JS_FreeValue(ctx, cur_v);
    if (jsIsUndefined(cur_v)) {
        const msg = std.fmt.allocPrint(alloc, "Count for '{s}' does not exist", .{ k }) catch return jsUndefined();
        defer unsafe { alloc.free(msg); }
        const mv = jsNewString(ctx, msg);
        defer JS_FreeValue(ctx, mv);
        const args: [1]JSValue = [ mv ];
        unsafe { wtgBidiEmitConsole(ctx, "countReset", "warn", msg, 1, @ptrCast(&args[0])); }
        const warn_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_warn") };
        defer JS_FreeValue(ctx, warn_fn);
        if (JS_IsFunction(ctx, warn_fn)) {
            const r = unsafe { JS_Call(ctx, warn_fn, c_obj, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
        return jsUndefined();
    }
    * = JS_DeleteProperty(ctx, counters, atom, 0);
    return jsUndefined();
}

fn wtgConsoleIsLargeArrayOrTypedArray(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    const is_arr = JS_IsArray(val);
    const is_ta = JS_GetTypedArrayType(val) >= 0;
    if (!is_arr && !is_ta) return false;
    const len_v = unsafe { JS_GetPropertyStr(ctx, val, "length") };
    defer JS_FreeValue(ctx, len_v);
    if (jsIsException(len_v)) {
        wtgClearExc(ctx);
        return false;
    }
    let len_f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &len_f, len_v) < 0) {
        wtgClearExc(ctx);
        return false;
    }
    return len_f > 1024.0;
}

@c fn wtgConsoleLogWrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const c_obj = unsafe { func_data[0] };
    const orig_log = unsafe { func_data[1] };
    const method: []const u8 = if (magic == 1) "info" else if (magic == 2) "warn" else if (magic == 3) "error" else if (magic == 4) "debug" else "log";
    const level: []const u8 = if (magic == 2) "warn" else if (magic == 3) "error" else if (magic == 4) "debug" else "info";
    if (argc <= 0) {
        wtgBidiEmitConsole(ctx, method, level, "", 0, argv);
        return unsafe { JS_Call(ctx, orig_log, c_obj, 0, argv) };
    }
    const alloc = std.heap.c_allocator;
    const formatted = wtgConsoleFormatArgs(ctx, alloc, argc, argv);
    defer unsafe { alloc.free(formatted); }
    wtgBidiEmitConsole(ctx, method, level, formatted, argc, argv);

    let has_large = false;
    let i: usize = 0;
    const n: usize = @intCast(argc);
    while (i < n) : (i += 1) {
        if (wtgConsoleIsLargeArrayOrTypedArray(ctx, unsafe { argv[i] })) {
            has_large = true;
            break;
        }
    }
    if (!has_large) {
        return unsafe { JS_Call(ctx, orig_log, c_obj, argc, argv) };
    }
    let safe_args = unsafe { alloc.alloc(JSValue, n) } catch return jsUndefined();
    defer unsafe { alloc.free(safe_args); }
    let owned = unsafe { alloc.alloc(bool, n) } catch return jsUndefined();
    defer unsafe { alloc.free(owned); }
    i = 0;
    while (i < n) : (i += 1) {
        const a = unsafe { argv[i] };
        if (wtgConsoleIsLargeArrayOrTypedArray(ctx, a)) {
            safe_args[i] = jsNewString(ctx, "[Array]");
            owned[i] = true;
        } else {
            safe_args[i] = a;
            owned[i] = false;
        }
    }
    const res = unsafe { JS_Call(ctx, orig_log, c_obj, argc, @ptrCast(&safe_args[0])) };
    i = 0;
    while (i < n) : (i += 1) {
        if (owned[i]) JS_FreeValue(ctx, safe_args[i]);
    }
    return res;
}

@c fn wtgConsoleAssert(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const c_obj = unsafe { func_data[0] };
    const cond = wtgGetArg(argc, argv, 0);
    if (jsToBool(ctx, cond)) return jsUndefined();

    const err_fn = unsafe { JS_GetPropertyStr(ctx, c_obj, "error") };
    defer JS_FreeValue(ctx, err_fn);
    if (!JS_IsFunction(ctx, err_fn)) return jsUndefined();

    if (argc <= 1) {
        const mv = jsNewString(ctx, "Assertion failed");
        defer JS_FreeValue(ctx, mv);
        const args: [1]JSValue = [ mv ];
        const r = unsafe { JS_Call(ctx, err_fn, c_obj, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
        return jsUndefined();
    }
    const alloc = std.heap.c_allocator;
    const n: usize = @intCast(argc);
    let args = unsafe { alloc.alloc(JSValue, n) } catch return jsUndefined();
    defer unsafe { alloc.free(args); }
    args[0] = jsNewString(ctx, "Assertion failed:");
    defer JS_FreeValue(ctx, args[0]);
    let i: usize = 1;
    while (i < n) : (i += 1) {
        args[i] = unsafe { argv[i] };
    }
    const r = unsafe { JS_Call(ctx, err_fn, c_obj, argc, @ptrCast(&args[0])) };
    if (jsIsException(r)) wtgClearExc(ctx);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn wtgConsoleFirstArgLog(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsUndefined();
    const c_obj = unsafe { func_data[0] };
    const log_fn = unsafe { JS_GetPropertyStr(ctx, c_obj, "log") };
    defer JS_FreeValue(ctx, log_fn);
    if (JS_IsFunction(ctx, log_fn)) {
        const args: [1]JSValue = [ unsafe { argv[0] } ];
        const r = unsafe { JS_Call(ctx, log_fn, c_obj, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn wtgConsoleForwardLog(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const alloc = std.heap.c_allocator;
    const formatted = wtgConsoleFormatArgs(ctx, alloc, argc, argv);
    defer unsafe { alloc.free(formatted); }
    wtgBidiEmitConsole(ctx, "dirxml", "info", formatted, argc, argv);
    const log_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_log") };
    defer JS_FreeValue(ctx, log_fn);
    if (JS_IsFunction(ctx, log_fn)) {
        const r = unsafe { JS_Call(ctx, log_fn, c_obj, argc, argv) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn wtgConsoleForwardNonEmptyLog(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const method: []const u8 = if (magic == 1) "groupCollapsed" else "group";
    if (argc < 1) {
        wtgBidiEmitConsole(ctx, method, "info", "", 0, argv);
        return jsUndefined();
    }
    const alloc = std.heap.c_allocator;
    const formatted = wtgConsoleFormatArgs(ctx, alloc, argc, argv);
    defer unsafe { alloc.free(formatted); }
    wtgBidiEmitConsole(ctx, method, "info", formatted, argc, argv);
    const log_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_log") };
    defer JS_FreeValue(ctx, log_fn);
    if (JS_IsFunction(ctx, log_fn)) {
        const r = unsafe { JS_Call(ctx, log_fn, c_obj, argc, argv) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn wtgConsoleTrace(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const log_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_log") };
    defer JS_FreeValue(ctx, log_fn);
    if (argc > 0) {
        const alloc = std.heap.c_allocator;
        const formatted = wtgConsoleFormatArgs(ctx, alloc, argc, argv);
        defer unsafe { alloc.free(formatted); }
        wtgBidiEmitConsole(ctx, "trace", "info", formatted, argc, argv);
        if (JS_IsFunction(ctx, log_fn)) {
            const r = unsafe { JS_Call(ctx, log_fn, c_obj, argc, argv) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
    } else {
        const mv = jsNewString(ctx, "console.trace");
        defer JS_FreeValue(ctx, mv);
        const args: [1]JSValue = [ mv ];
        unsafe { wtgBidiEmitConsole(ctx, "trace", "info", "console.trace", 1, @ptrCast(&args[0])); }
        if (JS_IsFunction(ctx, log_fn)) {
            const r = unsafe { JS_Call(ctx, log_fn, c_obj, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
    }
    return jsUndefined();
}

@c fn wtgConsoleNoop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

fn wtgFuncLenIsZero(ctx: *JSContext, fn_val: JSValue): bool {
    const len_v = unsafe { JS_GetPropertyStr(ctx, fn_val, "length") };
    defer JS_FreeValue(ctx, len_v);
    let n: i32 = -1;
    if (JS_ToInt32(ctx, &n, len_v) < 0) {
        wtgClearExc(ctx);
        return false;
    }
    return n == 0;
}

fn wtgWrapConsoleZeroLen(ctx: *JSContext, c_obj: JSValue, name: [*:0]const u8!, magic: i32) {
    const cur_fn = unsafe { JS_GetPropertyStr(ctx, c_obj, name) };
    if (JS_IsFunction(ctx, cur_fn)) {
        let log_data: [2]JSValue = [ c_obj, cur_fn ];
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleLogWrap, name, 0, magic, 2, @ptrCast(&log_data[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, name, f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_fn);
}

pub fn installConsoleMethods(ctx: *JSContext, global: JSValue) {
    const c_obj = unsafe { JS_GetPropertyStr(ctx, global, "console") };
    defer JS_FreeValue(ctx, c_obj);
    if (!wtgIsObj(c_obj)) return;

    // Per Console Standard / WebIDL namespace: global.console is { writable: true, enumerable: false, configurable: true }
    unsafe {
        * = JS_DefinePropertyValueStr(
            ctx,
            global,
            "console",
            JS_DupValue(ctx, c_obj),
            JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE,
        );
    }

    // Per Console Standard: console's [[Prototype]] is an empty ordinary object whose [[Prototype]] is %Object.prototype%
    const empty_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, c_obj, empty_proto);
    JS_FreeValue(ctx, empty_proto);

    webidlDefineToStringTag(ctx, c_obj, "console");

    const state = JS_NewObject(ctx);
    const timers = JS_NewObject(ctx);
    const counters = JS_NewObject(ctx);
    const orig_log = unsafe { JS_GetPropertyStr(ctx, c_obj, "log") };
    const orig_warn = unsafe { JS_GetPropertyStr(ctx, c_obj, "warn") };
    const native_te = unsafe { JS_GetPropertyStr(ctx, c_obj, "__capsurf_timeEnd") };
    unsafe {
        * = JS_SetPropertyStr(ctx, state, "console", JS_DupValue(ctx, c_obj));
        * = JS_SetPropertyStr(ctx, state, "timers", timers);
        * = JS_SetPropertyStr(ctx, state, "counters", counters);
        * = JS_SetPropertyStr(ctx, state, "orig_log", orig_log);
        * = JS_SetPropertyStr(ctx, state, "orig_warn", orig_warn);
        if (JS_IsFunction(ctx, native_te)) {
            * = JS_SetPropertyStr(ctx, state, "native_timeEnd", native_te);
            const te_atom = JS_NewAtom(ctx, "__capsurf_timeEnd");
            * = JS_DeleteProperty(ctx, c_obj, te_atom, 0);
            JS_FreeAtom(ctx, te_atom);
        } else {
            JS_FreeValue(ctx, native_te);
        }
    }
    defer JS_FreeValue(ctx, state);
    let state_arr: [1]JSValue = [ state ];
    let c_arr: [1]JSValue = [ c_obj ];

    const cur_time = unsafe { JS_GetPropertyStr(ctx, c_obj, "time") };
    if (!JS_IsFunction(ctx, cur_time) || !wtgFuncLenIsZero(ctx, cur_time)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleTime, "time", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "time", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_time);

    const cur_timelog = unsafe { JS_GetPropertyStr(ctx, c_obj, "timeLog") };
    if (!JS_IsFunction(ctx, cur_timelog) || !wtgFuncLenIsZero(ctx, cur_timelog)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleTimeLog, "timeLog", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "timeLog", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_timelog);

    const cur_timeend = unsafe { JS_GetPropertyStr(ctx, c_obj, "timeEnd") };
    if (!JS_IsFunction(ctx, cur_timeend) || !wtgFuncLenIsZero(ctx, cur_timeend)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleTimeEnd, "timeEnd", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "timeEnd", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_timeend);

    const cur_count = unsafe { JS_GetPropertyStr(ctx, c_obj, "count") };
    if (!JS_IsFunction(ctx, cur_count) || !wtgFuncLenIsZero(ctx, cur_count)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleCount, "count", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "count", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_count);

    const cur_countreset = unsafe { JS_GetPropertyStr(ctx, c_obj, "countReset") };
    if (!JS_IsFunction(ctx, cur_countreset) || !wtgFuncLenIsZero(ctx, cur_countreset)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleCountReset, "countReset", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "countReset", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_countreset);

    wtgWrapConsoleZeroLen(ctx, c_obj, "log", 0);
    wtgWrapConsoleZeroLen(ctx, c_obj, "info", 1);
    wtgWrapConsoleZeroLen(ctx, c_obj, "warn", 2);
    wtgWrapConsoleZeroLen(ctx, c_obj, "error", 3);
    wtgWrapConsoleZeroLen(ctx, c_obj, "debug", 4);

    const cur_assert = unsafe { JS_GetPropertyStr(ctx, c_obj, "assert") };
    if (!JS_IsFunction(ctx, cur_assert) || !wtgFuncLenIsZero(ctx, cur_assert)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleAssert, "assert", 0, 0, 1, @ptrCast(&c_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "assert", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_assert);

    const cur_dir = unsafe { JS_GetPropertyStr(ctx, c_obj, "dir") };
    if (!JS_IsFunction(ctx, cur_dir) || !wtgFuncLenIsZero(ctx, cur_dir)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleFirstArgLog, "dir", 0, 0, 1, @ptrCast(&c_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "dir", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_dir);

    const cur_dirxml = unsafe { JS_GetPropertyStr(ctx, c_obj, "dirxml") };
    if (!JS_IsFunction(ctx, cur_dirxml) || !wtgFuncLenIsZero(ctx, cur_dirxml)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleForwardLog, "dirxml", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "dirxml", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_dirxml);

    const cur_table = unsafe { JS_GetPropertyStr(ctx, c_obj, "table") };
    if (!JS_IsFunction(ctx, cur_table) || !wtgFuncLenIsZero(ctx, cur_table)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleFirstArgLog, "table", 0, 0, 1, @ptrCast(&c_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "table", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_table);

    const cur_trace = unsafe { JS_GetPropertyStr(ctx, c_obj, "trace") };
    if (!JS_IsFunction(ctx, cur_trace) || !wtgFuncLenIsZero(ctx, cur_trace)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleTrace, "trace", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "trace", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_trace);

    const cur_group = unsafe { JS_GetPropertyStr(ctx, c_obj, "group") };
    if (!JS_IsFunction(ctx, cur_group) || !wtgFuncLenIsZero(ctx, cur_group)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleForwardNonEmptyLog, "group", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "group", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_group);

    const cur_gc = unsafe { JS_GetPropertyStr(ctx, c_obj, "groupCollapsed") };
    if (!JS_IsFunction(ctx, cur_gc) || !wtgFuncLenIsZero(ctx, cur_gc)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleForwardNonEmptyLog, "groupCollapsed", 0, 1, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "groupCollapsed", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_gc);

    const cur_ge = unsafe { JS_GetPropertyStr(ctx, c_obj, "groupEnd") };
    if (!JS_IsFunction(ctx, cur_ge) || !wtgFuncLenIsZero(ctx, cur_ge)) {
        webidlDefineMethod(ctx, c_obj, "groupEnd", wtgConsoleNoop, 0);
    }
    JS_FreeValue(ctx, cur_ge);

    const cur_clear = unsafe { JS_GetPropertyStr(ctx, c_obj, "clear") };
    if (!JS_IsFunction(ctx, cur_clear) || !wtgFuncLenIsZero(ctx, cur_clear)) {
        webidlDefineMethod(ctx, c_obj, "clear", wtgConsoleNoop, 0);
    }
    JS_FreeValue(ctx, cur_clear);
}

