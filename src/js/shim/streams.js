// src/js/shim/streams.js
// WHATWG Streams Standard: ReadableStream, WritableStream, TransformStream,
// TextEncoderStream, TextDecoderStream, ByteLengthQueuingStrategy, CountQueuingStrategy

(function () {
  const _promiseThen = Promise.prototype.then;
  const _domException = typeof DOMException === "function" ? DOMException : null;
  function createDeferred() {
    let resolve, reject;
    const promise = new Promise(function (res, rej) {
      resolve = res;
      reject = rej;
    });
    return { promise: promise, resolve: resolve, reject: reject };
  }

  const _countSizeFn = () => 1;
  Object.defineProperty(_countSizeFn, "name", { value: "size", configurable: true });
  function CountQueuingStrategy(init) {
    if (!(this instanceof CountQueuingStrategy)) {
      throw new TypeError("Failed to construct 'CountQueuingStrategy': Please use the 'new' operator.");
    }
    if (!init || (typeof init !== "object" && typeof init !== "function") || init.highWaterMark === undefined) {
      throw new TypeError("CountQueuingStrategy requires an options object with highWaterMark");
    }
    this._highWaterMark = Number(init.highWaterMark);
  }
  Object.defineProperty(CountQueuingStrategy.prototype, "highWaterMark", {
    get: function () {
      if (!(this instanceof CountQueuingStrategy)) throw new TypeError("Illegal invocation");
      return this._highWaterMark;
    },
    configurable: true,
  });
  Object.defineProperty(CountQueuingStrategy.prototype, "size", {
    get: function () {
      if (!(this instanceof CountQueuingStrategy)) throw new TypeError("Illegal invocation");
      return _countSizeFn;
    },
    configurable: true,
  });

  const _byteLengthSizeFn = (chunk) => chunk.byteLength;
  Object.defineProperty(_byteLengthSizeFn, "name", { value: "size", configurable: true });
  function ByteLengthQueuingStrategy(init) {
    if (!(this instanceof ByteLengthQueuingStrategy)) {
      throw new TypeError("Failed to construct 'ByteLengthQueuingStrategy': Please use the 'new' operator.");
    }
    if (!init || (typeof init !== "object" && typeof init !== "function") || init.highWaterMark === undefined) {
      throw new TypeError("ByteLengthQueuingStrategy requires an options object with highWaterMark");
    }
    this._highWaterMark = Number(init.highWaterMark);
  }
  Object.defineProperty(ByteLengthQueuingStrategy.prototype, "highWaterMark", {
    get: function () {
      if (!(this instanceof ByteLengthQueuingStrategy)) throw new TypeError("Illegal invocation");
      return this._highWaterMark;
    },
    configurable: true,
  });
  Object.defineProperty(ByteLengthQueuingStrategy.prototype, "size", {
    get: function () {
      if (!(this instanceof ByteLengthQueuingStrategy)) throw new TypeError("Illegal invocation");
      return _byteLengthSizeFn;
    },
    configurable: true,
  });

  function extractSize(strategy, defaultHwm) {
    if (strategy === undefined) {
      return { highWaterMark: defaultHwm, size: function () { return 1; } };
    }
    if (strategy === null || (typeof strategy !== "object" && typeof strategy !== "function")) {
      throw new TypeError("Invalid queuing strategy");
    }
    const hwm = strategy.highWaterMark !== undefined ? Number(strategy.highWaterMark) : defaultHwm;
    const rawSize = strategy.size;
    if (rawSize !== undefined && typeof rawSize !== "function") {
      throw new TypeError("Queuing strategy 'size' is not a function");
    }
    if (Number.isNaN(hwm) || hwm < 0) {
      throw new RangeError("Invalid highWaterMark");
    }
    const size = typeof rawSize === "function" ? rawSize : function () { return 1; };
    return { highWaterMark: hwm, size: size };
  }

  // ==================== ReadableStream ====================
  function ReadableStreamDefaultController(stream) {
    this._stream = stream;
  }
  Object.defineProperty(ReadableStreamDefaultController.prototype, "desiredSize", {
    get: function () {
      const s = this._stream;
      if (s._state === "errored") return null;
      if (s._state === "closed") return 0;
      return s._highWaterMark - s._queueTotalSize;
    },
    configurable: true,
  });
  ReadableStreamDefaultController.prototype.enqueue = function (chunk) {
    const s = this._stream;
    if (s._closeRequested || s._state !== "readable") {
      throw new TypeError("Cannot enqueue into a closed or errored ReadableStream");
    }
    if (s._readRequests.length > 0) {
      const req = s._readRequests.shift();
      if (req.chunkSteps) req.chunkSteps(chunk);
      else req.resolve({ value: chunk, done: false });
      s._callPullIfNeeded();
      return;
    }
    let chunkSize = 1;
    try {
      const sizeFn = s._sizeFn;
      chunkSize = Number(Reflect.apply(sizeFn, undefined, [chunk]));
      if (!Number.isFinite(chunkSize) || chunkSize < 0) throw new RangeError("Invalid chunk size");
    } catch (e) {
      this.error(e);
      throw e;
    }
    if (s._state !== "readable") return;
    s._queue.push({ value: chunk, size: chunkSize });
    s._queueTotalSize += chunkSize;
    s._callPullIfNeeded();
  };
  ReadableStreamDefaultController.prototype.close = function () {
    const s = this._stream;
    if (s._closeRequested || s._state !== "readable") {
      throw new TypeError("Cannot close a ReadableStream that is not readable");
    }
    s._closeRequested = true;
    if (s._queue.length === 0) {
      s._finishClose();
    }
  };
  ReadableStreamDefaultController.prototype.error = function (e) {
    const s = this._stream;
    if (s._state !== "readable") return;
    s._errorInternal(e);
  };

  function ReadableStreamDefaultReader(stream) {
    if (!(stream instanceof ReadableStream)) {
      throw new TypeError("Illegal constructor");
    }
    if (stream.locked) {
      throw new TypeError("ReadableStream is locked");
    }
    this._stream = stream;
    stream._reader = this;
    this._closedDeferred = createDeferred();
    if (stream._state === "closed") {
      this._closedDeferred.resolve(undefined);
    } else if (stream._state === "errored") {
      this._closedDeferred.reject(stream._storedError);
    }
  }
  Object.defineProperty(ReadableStreamDefaultReader.prototype, "closed", {
    get: function () { return this._closedDeferred.promise; },
    configurable: true,
  });
  ReadableStreamDefaultReader.prototype._readRequest = function (chunkSteps, closeSteps, errorSteps) {
    const s = this._stream;
    if (!s) {
      errorSteps(new TypeError("Reader is released"));
      return;
    }
    s._disturbed = true;
    if (s._state === "errored") {
      errorSteps(s._storedError);
      return;
    }
    if (s._queue.length > 0) {
      const item = s._queue.shift();
      s._queueTotalSize = Math.max(0, s._queueTotalSize - item.size);
      if (s._closeRequested && s._queue.length === 0) {
        s._finishClose();
      } else {
        s._callPullIfNeeded();
      }
      chunkSteps(item.value);
      return;
    }
    if (s._state === "closed") {
      closeSteps();
      return;
    }
    s._readRequests.push({ chunkSteps: chunkSteps, closeSteps: closeSteps, errorSteps: errorSteps });
    s._callPullIfNeeded();
  };
  ReadableStreamDefaultReader.prototype.read = function () {
    const s = this._stream;
    if (!s) return Promise.reject(new TypeError("Reader is released"));
    s._disturbed = true;
    if (s._state === "errored") return Promise.reject(s._storedError);
    if (s._queue.length > 0) {
      const item = s._queue.shift();
      s._queueTotalSize = Math.max(0, s._queueTotalSize - item.size);
      if (s._closeRequested && s._queue.length === 0) {
        s._finishClose();
      } else {
        s._callPullIfNeeded();
      }
      return Promise.resolve({ value: item.value, done: false });
    }
    if (s._state === "closed") {
      return Promise.resolve({ value: undefined, done: true });
    }
    const def = createDeferred();
    s._readRequests.push(def);
    s._callPullIfNeeded();
    return def.promise;
  };
  ReadableStreamDefaultReader.prototype.releaseLock = function () {
    const s = this._stream;
    if (!s) return;
    while (s._readRequests.length > 0) {
      const req = s._readRequests.shift();
      if (req.errorSteps) req.errorSteps(new TypeError("Reader lock released"));
      else req.reject(new TypeError("Reader lock released"));
    }
    s._reader = null;
    this._stream = null;
    if (s._state !== "readable") {
      this._closedDeferred = createDeferred();
    }
    this._closedDeferred.reject(new TypeError("Reader lock released"));
  };
  ReadableStreamDefaultReader.prototype.cancel = function (reason) {
    const s = this._stream;
    if (!s) return Promise.reject(new TypeError("Reader is released"));
    return s._cancelInternal(reason);
  };

  function ReadableStream(underlyingSource, strategy) {
    if (underlyingSource === null) {
      throw new TypeError("Failed to construct 'ReadableStream': parameter 1 is not an object.");
    }
    if (underlyingSource === undefined) {
      underlyingSource = {};
    } else if (typeof underlyingSource !== "object" && typeof underlyingSource !== "function") {
      throw new TypeError("Failed to construct 'ReadableStream': parameter 1 is not an object.");
    }
    const rawType = Object.prototype.hasOwnProperty.call(underlyingSource, "type") ? underlyingSource.type : undefined;
    let isByteStream = false;
    if (rawType !== undefined) {
      const typeStr = String(rawType);
      if (typeStr !== "bytes") {
        throw new TypeError("Failed to construct 'ReadableStream': Invalid type '" + typeStr + "'.");
      }
      isByteStream = true;
    }
    this._isByteStream = isByteStream;
    const strat = strategy === undefined ? { highWaterMark: isByteStream ? 0 : 1, size: isByteStream ? undefined : function () { return 1; } } : extractSize(strategy, isByteStream ? 0 : 1);
    const startFn = underlyingSource.start;
    if (startFn !== undefined && typeof startFn !== "function") {
      throw new TypeError("Failed to construct 'ReadableStream': 'start' is not a function.");
    }
    const pullFn = underlyingSource.pull;
    if (pullFn !== undefined && typeof pullFn !== "function") {
      throw new TypeError("Failed to construct 'ReadableStream': 'pull' is not a function.");
    }
    const cancelFn = underlyingSource.cancel;
    if (cancelFn !== undefined && typeof cancelFn !== "function") {
      throw new TypeError("Failed to construct 'ReadableStream': 'cancel' is not a function.");
    }
    this._underlyingSource = underlyingSource;
    this._pullFn = pullFn;
    this._cancelFn = cancelFn;
    this._highWaterMark = strat.highWaterMark;
    this._sizeFn = strat.size;
    this._state = "readable";
    this._storedError = undefined;
    this._queue = [];
    this._queueTotalSize = 0;
    this._readRequests = [];
    this._reader = null;
    this._disturbed = false;
    this._closeRequested = false;
    this._started = false;
    this._pulling = false;
    this._pullAgain = false;
    this._controller = new ReadableStreamDefaultController(this);

    const self = this;
    if (typeof startFn === "function") {
      const startResult = startFn.call(underlyingSource, this._controller);
      if (startResult && typeof startResult.then === "function") {
        _promiseThen.call(startResult, function () {
          self._started = true;
          self._callPullIfNeeded();
        }, function (e) {
          self._errorInternal(e);
        });
      } else {
        _promiseThen.call(Promise.resolve(), function () {
          self._started = true;
          self._callPullIfNeeded();
        });
      }
    } else {
      _promiseThen.call(Promise.resolve(), function () {
        self._started = true;
        self._callPullIfNeeded();
      });
    }
  }
  Object.defineProperty(ReadableStream.prototype, "locked", {
    get: function () { return this._reader !== null; },
    configurable: true,
  });
  ReadableStream.prototype._callPullIfNeeded = function () {
    if (!this._started || this._state !== "readable" || this._closeRequested) return;
    if (typeof this._pullFn !== "function") return;
    const desired = this._highWaterMark - this._queueTotalSize;
    if (desired <= 0 && this._readRequests.length === 0) return;
    if (this._pulling) {
      this._pullAgain = true;
      return;
    }
    this._pulling = true;
    const self = this;
    let pullPromise;
    try {
      pullPromise = Promise.resolve(this._pullFn.call(this._underlyingSource, this._controller));
    } catch (syncErr) {
      pullPromise = Promise.reject(syncErr);
    }
    pullPromise.then(function () {
      self._pulling = false;
      if (self._pullAgain) {
        self._pullAgain = false;
        self._callPullIfNeeded();
      }
    }, function (e) {
      self._pulling = false;
      self._errorInternal(e);
    });
  };
  ReadableStream.prototype._finishClose = function () {
    if (this._state !== "readable") return;
    this._state = "closed";
    if (this._reader) {
      this._reader._closedDeferred.resolve(undefined);
    }
    while (this._readRequests.length > 0) {
      const req = this._readRequests.shift();
      if (req.closeSteps) req.closeSteps();
      else req.resolve({ value: undefined, done: true });
    }
  };
  ReadableStream.prototype._errorInternal = function (e) {
    if (this._state !== "readable") return;
    this._state = "errored";
    this._storedError = e;
    this._queue = [];
    this._queueTotalSize = 0;
    if (this._reader) {
      this._reader._closedDeferred.reject(e);
    }
    while (this._readRequests.length > 0) {
      const req = this._readRequests.shift();
      if (req.errorSteps) req.errorSteps(e);
      else req.reject(e);
    }
  };
  ReadableStream.prototype._cancelInternal = function (reason) {
    this._disturbed = true;
    if (this._state === "closed") return Promise.resolve(undefined);
    if (this._state === "errored") return Promise.reject(this._storedError);
    this._queue = [];
    this._queueTotalSize = 0;
    this._finishClose();
    if (typeof this._underlyingSource.cancel === "function") {
      try {
        return Promise.resolve(this._underlyingSource.cancel(reason)).then(function () { return undefined; });
      } catch (e) {
        return Promise.reject(e);
      }
    }
    return Promise.resolve(undefined);
  };
  ReadableStream.prototype.getReader = function (options) {
    if (options !== undefined && options !== null) {
      if (typeof options !== "object" && typeof options !== "function") {
        throw new TypeError("Failed to execute 'getReader' on 'ReadableStream': parameter 1 is not an object.");
      }
      if (options.mode !== undefined) {
        const mode = String(options.mode);
        if (mode !== "byob") {
          throw new TypeError("Failed to execute 'getReader' on 'ReadableStream': Invalid mode '" + mode + "'.");
        }
        if (!this._isByteStream) {
          throw new TypeError("Failed to execute 'getReader' on 'ReadableStream': Cannot get BYOB reader for a non-byte stream.");
        }
        return new ReadableStreamBYOBReader(this);
      }
    }
    return new ReadableStreamDefaultReader(this);
  };

  ReadableStream.prototype._readInternal = function () {
    const s = this;
    s._disturbed = true;
    if (s._state === "errored") return Promise.reject(s._storedError);
    if (s._queue.length > 0) {
      const item = s._queue.shift();
      s._queueTotalSize = Math.max(0, s._queueTotalSize - item.size);
      if (s._closeRequested && s._queue.length === 0) {
        s._finishClose();
      } else {
        s._callPullIfNeeded();
      }
      return Promise.resolve({ value: item.value, done: false });
    }
    if (s._state === "closed") {
      return Promise.resolve({ value: undefined, done: true });
    }
    const def = createDeferred();
    s._readRequests.push(def);
    s._callPullIfNeeded();
    return def.promise;
  };

  function ReadableStreamBYOBReader(stream) {
    if (!(stream instanceof ReadableStream)) {
      throw new TypeError("ReadableStreamBYOBReader requires a ReadableStream.");
    }
    if (stream._reader !== null) {
      throw new TypeError("ReadableStream is already locked.");
    }
    this._stream = stream;
    stream._reader = this;
    this._closedDeferred = createDeferred();
    this.closed = this._closedDeferred.promise;
    if (stream._state === "closed") {
      this._closedDeferred.resolve(undefined);
    } else if (stream._state === "errored") {
      this._closedDeferred.reject(stream._storedError);
    }
  }
  ReadableStreamBYOBReader.prototype.read = function (view) {
    if (!this._stream) {
      return Promise.reject(new TypeError("Reader is released."));
    }
    if (!view || !ArrayBuffer.isView(view) || view instanceof DataView) {
      return Promise.reject(new TypeError("Failed to execute 'read' on 'ReadableStreamBYOBReader': parameter 1 is not of type 'ArrayBufferView'."));
    }
    if (view.byteLength === 0) {
      return Promise.reject(new TypeError("Failed to execute 'read' on 'ReadableStreamBYOBReader': view must have non-zero byteLength."));
    }
    const stream = this._stream;
    return _promiseThen.call(stream._readInternal(), function (res) {
      if (res.done) return { value: undefined, done: true };
      const val = res.value;
      let srcBytes;
      if (val instanceof Uint8Array) {
        srcBytes = val;
      } else if (val instanceof ArrayBuffer) {
        srcBytes = new Uint8Array(val);
      } else if (ArrayBuffer.isView(val)) {
        srcBytes = new Uint8Array(val.buffer, val.byteOffset, val.byteLength);
      } else {
        return { value: val, done: false };
      }
      const nCopy = Math.min(view.byteLength, srcBytes.byteLength);
      const dst = new Uint8Array(view.buffer, view.byteOffset, view.byteLength);
      dst.set(srcBytes.subarray(0, nCopy), 0);
      if (nCopy < srcBytes.byteLength) {
        stream._queue.unshift({ value: srcBytes.subarray(nCopy), size: 1 });
        stream._queueTotalSize += 1;
      }
      const elemSize = view.BYTES_PER_ELEMENT || 1;
      const outLen = Math.floor(nCopy / elemSize);
      const Ctor = view.constructor;
      return { value: new Ctor(view.buffer, view.byteOffset, outLen), done: false };
    });
  };
  ReadableStreamBYOBReader.prototype.releaseLock = function () {
    if (!this._stream) return;
    if (this._stream._reader === this) {
      this._stream._reader = null;
    }
    this._stream = null;
  };
  ReadableStreamBYOBReader.prototype.cancel = function (reason) {
    if (!this._stream) {
      return Promise.reject(new TypeError("Reader is released."));
    }
    return this._stream._cancelInternal(reason);
  };
  ReadableStream.prototype.cancel = function (reason) {
    if (this.locked) return Promise.reject(new TypeError("Cannot cancel a locked ReadableStream"));
    return this._cancelInternal(reason);
  };
  ReadableStream.prototype.tee = function () {
    const reader = this.getReader();
    let canceled1 = false, canceled2 = false;
    let reason1, reason2;
    let ctrl1, ctrl2;
    const cancelPromise = createDeferred();
    let reading = false;
    let readAgain = false;
    let hasClosedError = false;
    let closedError = undefined;
    _promiseThen.call(reader.closed, undefined, function (e) {
      if (reading) {
        hasClosedError = true;
        closedError = e;
        return;
      }
      try { ctrl1.error(e); } catch (_) {}
      try { ctrl2.error(e); } catch (_) {}
      if (!canceled1 || !canceled2) {
        cancelPromise.resolve(undefined);
      }
    });
    function pullAlgorithm() {
      if (reading) { readAgain = true; return Promise.resolve(); }
      reading = true;
      reader._readRequest(
        function (value) {
          queueMicrotask(function () {
            readAgain = false;
            if (!canceled1) try { ctrl1.enqueue(value); } catch (e) {}
            if (!canceled2) {
              let value2 = value;
              if (ArrayBuffer.isView(value)) {
                const Ctor = value.constructor;
                const elemSize = Ctor.BYTES_PER_ELEMENT || 1;
                value2 = new Ctor(value.buffer.slice(0), value.byteOffset, Math.floor(value.byteLength / elemSize));
              } else if (value instanceof ArrayBuffer) {
                value2 = value.slice(0);
              }
              try { ctrl2.enqueue(value2); } catch (e) {}
            }
            reading = false;
            if (hasClosedError) {
              try { ctrl1.error(closedError); } catch (_) {}
              try { ctrl2.error(closedError); } catch (_) {}
              if (!canceled1 || !canceled2) cancelPromise.resolve(undefined);
              return;
            }
            if (readAgain) { pullAlgorithm(); }
          });
        },
        function () {
          queueMicrotask(function () {
            reading = false;
            if (!canceled1) try { ctrl1.close(); } catch (e) {}
            if (!canceled2) try { ctrl2.close(); } catch (e) {}
            if (!canceled1 || !canceled2) cancelPromise.resolve(undefined);
          });
        },
        function (e) {
          reading = false;
          try { ctrl1.error(e); } catch (_) {}
          try { ctrl2.error(e); } catch (_) {}
          if (!canceled1 || !canceled2) cancelPromise.resolve(undefined);
        }
      );
      return Promise.resolve();
    }
    const us1 = Object.create(null);
    us1.start = function (c) { ctrl1 = c; };
    us1.pull = pullAlgorithm;
    us1.cancel = function (r) {
      canceled1 = true; reason1 = r;
      if (canceled2) {
        _promiseThen.call(_origReaderCancel.call(reader, [reason1, reason2]), cancelPromise.resolve, cancelPromise.reject);
      }
      return cancelPromise.promise;
    };
    const s1 = new ReadableStream(us1);
    const us2 = Object.create(null);
    us2.start = function (c) { ctrl2 = c; };
    us2.pull = pullAlgorithm;
    us2.cancel = function (r) {
      canceled2 = true; reason2 = r;
      if (canceled1) {
        _promiseThen.call(_origReaderCancel.call(reader, [reason1, reason2]), cancelPromise.resolve, cancelPromise.reject);
      }
      return cancelPromise.promise;
    };
    const s2 = new ReadableStream(us2);
    return [s1, s2];
  };
  const _origGetReader = ReadableStream.prototype.getReader;
  const _origReaderRead = ReadableStreamDefaultReader.prototype.read;
  const _origReaderCancel = ReadableStreamDefaultReader.prototype.cancel;
  const _origReaderReleaseLock = ReadableStreamDefaultReader.prototype.releaseLock;
  function parsePipeOptions(options) {
    if (options !== undefined && options !== null && typeof options !== "object") {
      throw new TypeError("options must be an object");
    }
    const opts = options || {};
    const preventAbort = Boolean(opts.preventAbort);
    const preventCancel = Boolean(opts.preventCancel);
    const preventClose = Boolean(opts.preventClose);
    const signal = opts.signal;
    if (signal !== undefined) {
      let isSignal = false;
      if (signal && typeof signal === "object" && Object.getOwnPropertyNames(signal).length > 0) {
        try {
          const desc = typeof AbortSignal === "function" ? Object.getOwnPropertyDescriptor(AbortSignal.prototype, "aborted") : null;
          if (desc && typeof desc.get === "function") {
            isSignal = typeof desc.get.call(signal) === "boolean";
          } else if (typeof AbortSignal === "function" && signal instanceof AbortSignal) {
            isSignal = true;
          }
        } catch (_e) {
          isSignal = false;
        }
      }
      if (!isSignal) {
        throw new TypeError("signal must be an AbortSignal");
      }
    }
    return { preventAbort: preventAbort, preventCancel: preventCancel, preventClose: preventClose, signal: signal };
  }
  function pipeToImpl(source, dest, opts) {
    const preventClose = opts.preventClose;
    const preventAbort = opts.preventAbort;
    const preventCancel = opts.preventCancel;
    const signal = opts.signal;
    if (source.locked) return Promise.reject(new TypeError("ReadableStream is locked"));
    if (dest.locked) return Promise.reject(new TypeError("WritableStream is locked"));
    let reader, writer;
    try {
      reader = source.getReader();
      writer = dest.getWriter();
    } catch (e) {
      if (reader) try { reader.releaseLock(); } catch (_) {}
      return Promise.reject(e);
    }
    source._disturbed = true;
    let shuttingDown = false;
    let reading = false;
    let inFlightWrite = false;
    let currentWrite = Promise.resolve();
    let resolvePipe, rejectPipe;
    const pipePromise = new Promise(function (res, rej) {
      resolvePipe = res;
      rejectPipe = rej;
    });
    let abortAlgorithm = null;
    function cleanupSignal() {
      if (signal && abortAlgorithm && typeof signal.removeEventListener === "function") {
        signal.removeEventListener("abort", abortAlgorithm);
      }
      abortAlgorithm = null;
    }
    function closeDest() {
      if (dest._state === "closed" || dest._closeRequest !== null || dest._inFlightClose) {
        return Promise.resolve(undefined);
      }
      if (dest._state === "errored") {
        return Promise.reject(dest._storedError);
      }
      return writer.close();
    }
    function finalize(isError, error) {
      try { reader.releaseLock(); } catch (_) {}
      try { writer.releaseLock(); } catch (_) {}
      if (isError) rejectPipe(error);
      else resolvePipe(undefined);
    }
    function shutdownWithAction(action, originalIsError, originalError) {
      if (shuttingDown) return;
      shuttingDown = true;
      cleanupSignal();
      function runAction() {
        let p;
        try {
          p = action();
        } catch (e) {
          finalize(true, e);
          return;
        }
        _promiseThen.call(Promise.resolve(p), function () {
          finalize(originalIsError, originalError);
        }, function (newError) {
          finalize(true, newError);
        });
      }
      if (!inFlightWrite) {
        runAction();
      } else {
        _promiseThen.call(currentWrite, runAction, runAction);
      }
    }
    function shutdown(isError, error) {
      if (shuttingDown) return;
      shuttingDown = true;
      cleanupSignal();
      if (!inFlightWrite) {
        finalize(isError, error);
      } else {
        _promiseThen.call(currentWrite, function () {
          finalize(isError, error);
        }, function () {
          finalize(isError, error);
        });
      }
    }
    function abortAction(error) {
      let abortPromise = Promise.resolve(undefined);
      if (!preventAbort) {
        const shouldPropagateAbortError = dest._state === "writable" || dest._state === "erroring";
        abortPromise = _promiseThen.call(writer.abort(error), undefined, function (e) {
          if (shouldPropagateAbortError) throw e;
        });
      }
      function runCancel() {
        if (preventCancel) return Promise.resolve(undefined);
        const wasErrored = source._state === "errored";
        const p = reader.cancel(error);
        return wasErrored ? _promiseThen.call(p, undefined, function () {}) : p;
      }
      return _promiseThen.call(abortPromise,
        function () { return runCancel(); },
        function (abortErr) {
          return _promiseThen.call(runCancel(),
            function () { throw abortErr; },
            function () { throw abortErr; }
          );
        }
      );
    }
    if (signal) {
      abortAlgorithm = function () {
        const error = signal.reason !== undefined
          ? signal.reason
          : (_domException ? new _domException("The operation was aborted.", "AbortError") : Object.assign(new Error("Aborted"), { name: "AbortError" }));
        shutdownWithAction(function () { return abortAction(error); }, true, error);
      };
      if (signal.aborted) {
        abortAlgorithm();
        return pipePromise;
      }
      if (typeof signal.addEventListener === "function") {
        signal.addEventListener("abort", abortAlgorithm, { once: true });
      }
    }
    if (source._state === "errored") {
      const err = source._storedError;
      if (!preventAbort) {
        shutdownWithAction(function () { return writer.abort(err); }, true, err);
      } else {
        shutdown(true, err);
      }
      return pipePromise;
    }
    if (dest._state === "errored" || dest._state === "erroring") {
      const err = dest._storedError;
      if (!preventCancel) {
        shutdownWithAction(function () { return reader.cancel(err); }, true, err);
      } else {
        shutdown(true, err);
      }
      return pipePromise;
    }
    if (source._state === "closed") {
      if (!preventClose) {
        shutdownWithAction(closeDest, false, undefined);
      } else {
        shutdown(false, undefined);
      }
      return pipePromise;
    }
    if (dest._state === "closed" || dest._closeRequest !== null || dest._inFlightClose) {
      const err = new TypeError("Cannot pipe to a closing or closed WritableStream");
      if (!preventCancel) {
        shutdownWithAction(function () { return reader.cancel(err); }, true, err);
      } else {
        shutdown(true, err);
      }
      return pipePromise;
    }
    _promiseThen.call(reader.closed, function () {
      if (reading || shuttingDown) return;
      if (!preventClose) {
        shutdownWithAction(closeDest, false, undefined);
      } else {
        shutdown(false, undefined);
      }
    }, function (err) {
      if (shuttingDown) return;
      if (!preventAbort) {
        shutdownWithAction(function () { return writer.abort(err); }, true, err);
      } else {
        shutdown(true, err);
      }
    });
    _promiseThen.call(writer.closed, function () {
      if (shuttingDown) return;
      const err = new TypeError("Cannot pipe to a closing or closed WritableStream");
      if (!preventCancel) {
        shutdownWithAction(function () { return reader.cancel(err); }, true, err);
      } else {
        shutdown(true, err);
      }
    }, function (err) {
      if (shuttingDown) return;
      if (!preventCancel) {
        shutdownWithAction(function () { return reader.cancel(err); }, true, err);
      } else {
        shutdown(true, err);
      }
    });
    function pump() {
      if (shuttingDown) return;
      _promiseThen.call(writer.ready, function () {
        if (shuttingDown) return;
        reading = true;
        reader._readRequest(
          function (value) {
            queueMicrotask(function () {
              reading = false;
              if (shuttingDown) return;
              inFlightWrite = true;
              currentWrite = _promiseThen.call(writer.write(value), function () {
                inFlightWrite = false;
              }, function () {
                inFlightWrite = false;
              });
              pump();
            });
          },
          function () {
            reading = false;
            if (shuttingDown) return;
            if (!preventClose) {
              shutdownWithAction(closeDest, false, undefined);
            } else {
              shutdown(false, undefined);
            }
          },
          function (err) {
            reading = false;
            if (shuttingDown) return;
            if (!preventAbort) {
              shutdownWithAction(function () { return writer.abort(err); }, true, err);
            } else {
              shutdown(true, err);
            }
          }
        );
      }, function () {});
    }
    pump();
    return pipePromise;
  }
  ReadableStream.prototype.pipeTo = function (dest, options) {
    if (!(this instanceof ReadableStream)) return Promise.reject(new TypeError("Illegal invocation"));
    if (!(dest instanceof WritableStream)) return Promise.reject(new TypeError("dest must be a WritableStream"));
    let opts;
    try {
      opts = parsePipeOptions(options);
    } catch (e) {
      return Promise.reject(e);
    }
    return pipeToImpl(this, dest, opts);
  };
  ReadableStream.prototype.pipeThrough = function (transform, options) {
    if (!this || typeof this !== "object" || !("_readableController" in this || "_controller" in this) || !("_state" in this)) {
      throw new TypeError("Illegal invocation");
    }
    if (!transform || typeof transform !== "object") {
      throw new TypeError("pipeThrough requires a TransformStream");
    }
    const readable = transform.readable;
    if (!readable || typeof readable !== "object" || !("_state" in readable) || !("_reader" in readable)) {
      throw new TypeError("readable must be a ReadableStream");
    }
    const writable = transform.writable;
    if (!writable || typeof writable !== "object" || !("_state" in writable) || !("_writer" in writable)) {
      throw new TypeError("writable must be a WritableStream");
    }
    const opts = parsePipeOptions(options);
    if (this.locked) throw new TypeError("ReadableStream is locked");
    if (writable.locked) throw new TypeError("WritableStream is locked");
    const promise = pipeToImpl(this, writable, opts);
    _promiseThen.call(promise, undefined, function () {});
    return readable;
  };
  let AsyncIterProto = Object.prototype;
  try {
    AsyncIterProto = Object.getPrototypeOf(Object.getPrototypeOf((async function* () {}).prototype));
  } catch (_e) {
    try {
      AsyncIterProto = Object.getPrototypeOf(Object.getPrototypeOf((async function* () {})()));
    } catch (_e2) {}
  }
  const ReadableStreamAsyncIteratorPrototype = Object.create(AsyncIterProto);
  ReadableStreamAsyncIteratorPrototype.next = function next() {
    const state = this && this._rsAsyncIterState;
    if (!state) return Promise.reject(new TypeError("Illegal invocation"));
    function doNext() {
      if (state.isFinished) return Promise.resolve({ value: undefined, done: true });
      return _promiseThen.call(_origReaderRead.call(state.reader), function (res) {
        if (res.done) {
          state.isFinished = true;
          try { _origReaderReleaseLock.call(state.reader); } catch (_) {}
        }
        return res;
      }, function (e) {
        state.isFinished = true;
        try { _origReaderReleaseLock.call(state.reader); } catch (_) {}
        throw e;
      });
    }
    const p = state.ongoingPromise
      ? _promiseThen.call(state.ongoingPromise, doNext, doNext)
      : doNext();
    state.ongoingPromise = _promiseThen.call(p, function () {}, function () {});
    return p;
  };
  const _rsAsyncIterReturn = function (value) {
    const state = this && this._rsAsyncIterState;
    if (!state) return Promise.reject(new TypeError("Illegal invocation"));
    function doReturn() {
      if (state.isFinished) return Promise.resolve({ value: value, done: true });
      state.isFinished = true;
      if (!state.preventCancel) {
        const cancelPromise = _origReaderCancel.call(state.reader, value);
        try { _origReaderReleaseLock.call(state.reader); } catch (_) {}
        return _promiseThen.call(cancelPromise, function () {
          return { value: value, done: true };
        });
      }
      try { _origReaderReleaseLock.call(state.reader); } catch (_) {}
      return Promise.resolve({ value: value, done: true });
    }
    const p = state.ongoingPromise
      ? _promiseThen.call(state.ongoingPromise, doReturn, doReturn)
      : doReturn();
    state.ongoingPromise = _promiseThen.call(p, function () {}, function () {});
    return p;
  };
  Object.defineProperty(_rsAsyncIterReturn, "name", { value: "return", configurable: true });
  ReadableStreamAsyncIteratorPrototype.return = _rsAsyncIterReturn;
  ReadableStream.prototype.values = function (options) {
    if (!(this instanceof ReadableStream)) throw new TypeError("Illegal invocation");
    const preventCancel = Boolean(options && options.preventCancel);
    const reader = _origGetReader.call(this);
    const it = Object.create(ReadableStreamAsyncIteratorPrototype);
    Object.defineProperty(it, "_rsAsyncIterState", {
      value: { reader: reader, preventCancel: preventCancel, isFinished: false, ongoingPromise: null },
      writable: false,
      enumerable: false,
      configurable: false,
    });
    return it;
  };
  ReadableStream.prototype[Symbol.asyncIterator] = ReadableStream.prototype.values;
  ReadableStream.from = function (asyncIterable) {
    if (asyncIterable === null || (typeof asyncIterable !== "object" && typeof asyncIterable !== "function")) {
      throw new TypeError("Failed to execute 'from' on 'ReadableStream': parameter 1 is not an object.");
    }
    let iterMethod = asyncIterable[Symbol.asyncIterator];
    if (iterMethod === undefined || iterMethod === null) {
      iterMethod = asyncIterable[Symbol.iterator];
    }
    if (typeof iterMethod !== "function") {
      throw new TypeError("Failed to execute 'from' on 'ReadableStream': object is not iterable.");
    }
    const iter = iterMethod.call(asyncIterable);
    if (!iter || (typeof iter !== "object" && typeof iter !== "function")) {
      throw new TypeError("Failed to execute 'from' on 'ReadableStream': iterator is not an object.");
    }
    return new ReadableStream({
      pull: function (controller) {
        return Promise.resolve().then(function () {
          return iter.next();
        }).then(function (res) {
          if (!res || (typeof res !== "object" && typeof res !== "function")) {
            throw new TypeError("Iterator result is not an object");
          }
          if (res.done) {
            controller.close();
          } else {
            return Promise.resolve(res.value).then(function (val) {
              controller.enqueue(val);
            });
          }
        });
      },
      cancel: function (reason) {
        const ret = iter.return;
        if (ret === undefined || ret === null) {
          return Promise.resolve(undefined);
        }
        if (typeof ret !== "function") {
          return Promise.reject(new TypeError("Iterator return is not a function"));
        }
        try {
          return Promise.resolve(ret.call(iter, reason)).then(function (res) {
            if (!res || (typeof res !== "object" && typeof res !== "function")) {
              throw new TypeError("Iterator result is not an object");
            }
          });
        } catch (e) {
          return Promise.reject(e);
        }
      },
    }, { highWaterMark: 0 });
  };

  // ==================== WritableStream ====================
  const _wsCtrlToken = {};
  function WritableStreamDefaultController(stream, token) {
    if (token !== _wsCtrlToken) {
      throw new TypeError("Illegal constructor");
    }
    this._stream = stream;
    this._abortController = typeof AbortController === "function" ? new AbortController() : null;
  }
  Object.defineProperty(WritableStreamDefaultController.prototype, "signal", {
    get: function () {
      if (!(this instanceof WritableStreamDefaultController)) throw new TypeError("Illegal invocation");
      return this._abortController ? this._abortController.signal : undefined;
    },
    configurable: true,
  });
  WritableStreamDefaultController.prototype.error = function (e) {
    if (!(this instanceof WritableStreamDefaultController)) throw new TypeError("Illegal invocation");
    if (this._stream._state !== "writable") return;
    this._stream._startErroring(e);
  };

  function WritableStreamDefaultWriter(stream) {
    if (!(stream instanceof WritableStream)) throw new TypeError("Illegal constructor");
    if (stream.locked) throw new TypeError("WritableStream is locked");
    this._stream = stream;
    stream._writer = this;
    this._readyDeferred = createDeferred();
    this._closedDeferred = createDeferred();
    this._readySettled = false;
    this._readyRejected = false;
    this._closedSettled = false;
    if (stream._state === "writable") {
      if (stream._highWaterMark - stream._queueTotalSize > 0) {
        this._readyDeferred.resolve(undefined);
        this._readySettled = true;
      }
    } else if (stream._state === "closed") {
      this._readyDeferred.resolve(undefined);
      this._readySettled = true;
      this._closedDeferred.resolve(undefined);
      this._closedSettled = true;
    } else if (stream._state === "errored" || stream._state === "erroring") {
      this._readyDeferred.reject(stream._storedError);
      this._readyDeferred.promise.catch(function () {});
      this._readySettled = true;
      this._readyRejected = true;
      if (stream._state === "errored") {
        this._closedDeferred.reject(stream._storedError);
        this._closedDeferred.promise.catch(function () {});
        this._closedSettled = true;
      }
    }
  }
  Object.defineProperty(WritableStreamDefaultWriter.prototype, "desiredSize", {
    get: function () {
      const s = this._stream;
      if (!s) throw new TypeError("Writer is released");
      if (s._state === "errored" || s._state === "erroring") return null;
      if (s._state === "closed") return 0;
      return s._highWaterMark - s._queueTotalSize;
    },
    configurable: true,
  });
  Object.defineProperty(WritableStreamDefaultWriter.prototype, "ready", {
    get: function () { return this._readyDeferred.promise; },
    configurable: true,
  });
  Object.defineProperty(WritableStreamDefaultWriter.prototype, "closed", {
    get: function () { return this._closedDeferred.promise; },
    configurable: true,
  });
  WritableStreamDefaultWriter.prototype.write = function (chunk) {
    const s = this._stream;
    if (!s) return Promise.reject(new TypeError("Writer is released"));
    if (s._state === "errored" || s._state === "erroring") return Promise.reject(s._storedError);
    if (s._closeRequest || s._state === "closed") {
      return Promise.reject(new TypeError("Cannot write to a closed WritableStream"));
    }
    let sz = 1;
    try {
      const sizeFn = s._sizeFn;
      sz = Number(Reflect.apply(sizeFn, undefined, [chunk]));
      if (Number.isNaN(sz) || sz < 0 || !Number.isFinite(sz)) {
        throw new RangeError("Invalid chunk size");
      }
    } catch (e) {
      if (s._state === "writable") s._startErroring(e);
      return Promise.reject(e);
    }
    if (this._stream !== s || s._state !== "writable" || s._closeRequest) {
      const err = s._state === "errored" || s._state === "erroring"
        ? s._storedError
        : new TypeError("Cannot write to a closed or released WritableStream");
      return Promise.reject(err);
    }
    const def = createDeferred();
    s._writeQueue.push({ type: "write", chunk: chunk, size: sz, deferred: def });
    s._queueTotalSize += sz;
    if (s._highWaterMark - s._queueTotalSize <= 0 && this._readySettled) {
      this._readyDeferred = createDeferred();
      this._readySettled = false;
      this._readyRejected = false;
    }
    s._advanceQueue();
    return def.promise;
  };
  WritableStreamDefaultWriter.prototype.close = function () {
    const s = this._stream;
    if (!s) return Promise.reject(new TypeError("Writer is released"));
    if (s._closeRequest || s._state === "closed") {
      return Promise.reject(new TypeError("WritableStream is already closed"));
    }
    if (s._state === "errored") {
      return Promise.reject(new TypeError("Cannot close an errored WritableStream"));
    }
    const def = createDeferred();
    s._closeRequest = def;
    s._writeQueue.push({ type: "close", deferred: def });
    if (s._state === "writable" && !this._readySettled) {
      this._readyDeferred.resolve(undefined);
      this._readySettled = true;
    }
    s._advanceQueue();
    return def.promise;
  };
  WritableStreamDefaultWriter.prototype.abort = function (reason) {
    const s = this._stream;
    if (!s) return Promise.reject(new TypeError("Writer is released"));
    return s._abortInternal(reason);
  };
  WritableStreamDefaultWriter.prototype.releaseLock = function () {
    const s = this._stream;
    if (!s) return;
    const err = new TypeError("Writer lock released");
    if (this._readySettled) {
      this._readyDeferred = createDeferred();
    }
    this._readyDeferred.reject(err);
    this._readyDeferred.promise.catch(function () {});
    this._readySettled = true;
    this._readyRejected = true;
    if (this._closedSettled) {
      this._closedDeferred = createDeferred();
    }
    this._closedDeferred.reject(err);
    this._closedDeferred.promise.catch(function () {});
    this._closedSettled = true;
    s._writer = null;
    this._stream = null;
  };

  function WritableStream(underlyingSink, strategy) {
    if (underlyingSink === null) {
      throw new TypeError("Failed to construct 'WritableStream': parameter 1 is not an object.");
    }
    if (underlyingSink === undefined) {
      underlyingSink = {};
    } else if (typeof underlyingSink !== "object" && typeof underlyingSink !== "function") {
      throw new TypeError("Failed to construct 'WritableStream': parameter 1 is not an object.");
    }
    const strat = strategy === undefined ? { highWaterMark: 1, size: function () { return 1; } } : extractSize(strategy, 1);
    if (underlyingSink.type !== undefined) {
      throw new RangeError("Failed to construct 'WritableStream': Invalid type is specified");
    }
    const startFn = underlyingSink.start;
    if (startFn !== undefined && typeof startFn !== "function") {
      throw new TypeError("Failed to construct 'WritableStream': 'start' is not a function.");
    }
    const writeFn = underlyingSink.write;
    if (writeFn !== undefined && typeof writeFn !== "function") {
      throw new TypeError("Failed to construct 'WritableStream': 'write' is not a function.");
    }
    const closeFn = underlyingSink.close;
    if (closeFn !== undefined && typeof closeFn !== "function") {
      throw new TypeError("Failed to construct 'WritableStream': 'close' is not a function.");
    }
    const abortFn = underlyingSink.abort;
    if (abortFn !== undefined && typeof abortFn !== "function") {
      throw new TypeError("Failed to construct 'WritableStream': 'abort' is not a function.");
    }
    this._underlyingSink = underlyingSink;
    this._writeFn = writeFn;
    this._closeFn = closeFn;
    this._abortFn = abortFn;
    this._highWaterMark = strat.highWaterMark;
    this._sizeFn = strat.size;
    this._state = "writable";
    this._storedError = undefined;
    this._writeQueue = [];
    this._queueTotalSize = 0;
    this._inFlight = false;
    this._inFlightClose = false;
    this._closeRequest = null;
    this._pendingAbortRequest = null;
    this._writer = null;
    this._started = false;
    this._controller = new WritableStreamDefaultController(this, _wsCtrlToken);

    const self = this;
    const startResult = typeof startFn === "function"
      ? Reflect.apply(startFn, underlyingSink, [this._controller])
      : undefined;
    _promiseThen.call(Promise.resolve(startResult), function () {
      self._started = true;
      if (self._state === "erroring") {
        self._finishErroring();
      } else {
        self._advanceQueue();
      }
    }, function (e) {
      self._started = true;
      if (self._state === "erroring") {
        self._finishErroring();
      } else {
        self._startErroring(e);
      }
    });
  }
  Object.defineProperty(WritableStream.prototype, "locked", {
    get: function () { return this._writer !== null; },
    configurable: true,
  });
  WritableStream.prototype._advanceQueue = function () {
    if (!this._started || this._inFlight || this._state !== "writable") return;
    if (this._writeQueue.length === 0) return;
    const item = this._writeQueue.shift();
    this._inFlight = true;
    const self = this;
    if (item.type === "close") {
      this._inFlightClose = true;
      const closeFn = this._closeFn;
      let closePromise;
      try {
        const res = typeof closeFn === "function" ? Reflect.apply(closeFn, self._underlyingSink, []) : undefined;
        closePromise = Promise.resolve(res);
      } catch (e) {
        closePromise = Promise.reject(e);
      }
      closePromise.then(function () {
        self._inFlight = false;
        self._inFlightClose = false;
        self._closeRequest = null;
        item.deferred.resolve(undefined);
        if (self._state === "erroring") {
          self._storedError = undefined;
          if (self._pendingAbortRequest) {
            const req = self._pendingAbortRequest;
            self._pendingAbortRequest = null;
            req.deferred.resolve(undefined);
          }
        }
        self._state = "closed";
        if (self._pendingAbortRequest) {
          const req = self._pendingAbortRequest;
          self._pendingAbortRequest = null;
          req.deferred.resolve(undefined);
        }
        if (self._writer && !self._writer._closedSettled) {
          self._writer._closedDeferred.resolve(undefined);
          self._writer._closedSettled = true;
        }
      }, function (e) {
        self._inFlight = false;
        self._inFlightClose = false;
        item.deferred.reject(e);
        if (self._pendingAbortRequest && !self._pendingAbortRequest.wasAlreadyErroring) {
          const req = self._pendingAbortRequest;
          self._pendingAbortRequest = null;
          req.deferred.reject(e);
        }
        if (self._state === "erroring") {
          self._finishErroring();
        } else {
          self._finishErroringWith(e);
        }
      });
      return;
    }
    const writeFn = this._writeFn;
    let writePromise;
    try {
      const res = typeof writeFn === "function" ? Reflect.apply(writeFn, self._underlyingSink, [item.chunk, self._controller]) : undefined;
      writePromise = Promise.resolve(res);
    } catch (e) {
      writePromise = Promise.reject(e);
    }
    writePromise.then(function () {
      self._inFlight = false;
      self._queueTotalSize = Math.max(0, self._queueTotalSize - item.size);
      if (self._state === "erroring") {
        item.deferred.resolve(undefined);
        self._finishErroring();
        return;
      }
      item.deferred.resolve(undefined);
      if (self._writer && !self._writer._readySettled && self._highWaterMark - self._queueTotalSize > 0) {
        self._writer._readyDeferred.resolve(undefined);
        self._writer._readySettled = true;
      }
      self._advanceQueue();
    }, function (e) {
      self._inFlight = false;
      item.deferred.reject(e);
      if (self._state === "erroring") {
        self._finishErroring();
      } else {
        self._finishErroringWith(e);
      }
    });
  };
  WritableStream.prototype._ensureReadyRejected = function (e) {
    if (!this._writer) return;
    if (this._writer._readySettled) {
      if (this._writer._readyRejected) return;
      this._writer._readyDeferred = createDeferred();
    }
    this._writer._readyDeferred.reject(e);
    this._writer._readyDeferred.promise.catch(function () {});
    this._writer._readySettled = true;
    this._writer._readyRejected = true;
  };
  WritableStream.prototype._startErroring = function (e) {
    if (this._state === "errored" || this._state === "closed" || this._state === "erroring") return;
    this._storedError = e;
    if (!this._inFlight && this._started) {
      this._finishErroring();
      return;
    }
    this._state = "erroring";
    this._ensureReadyRejected(e);
  };
  WritableStream.prototype._finishErroringWith = function (e) {
    this._storedError = e;
    this._finishErroring();
  };
  WritableStream.prototype._rejectCloseAndClosedIfNeeded = function (e) {
    if (this._closeRequest) {
      this._closeRequest.reject(e);
      this._closeRequest = null;
    }
    if (this._writer && !this._writer._closedSettled) {
      this._writer._closedDeferred.reject(e);
      this._writer._closedDeferred.promise.catch(function () {});
      this._writer._closedSettled = true;
    }
  };
  WritableStream.prototype._finishErroring = function () {
    if (this._state === "errored" || this._state === "closed") return;
    this._state = "errored";
    const e = this._storedError;
    this._ensureReadyRejected(e);
    const remaining = [];
    while (this._writeQueue.length > 0) {
      const it = this._writeQueue.shift();
      if (it.type === "close") {
        remaining.push(it);
      } else {
        it.deferred.reject(e);
      }
    }
    if (this._pendingAbortRequest) {
      const req = this._pendingAbortRequest;
      if (req.wasAlreadyErroring) {
        this._pendingAbortRequest = null;
        req.deferred.reject(e);
        this._rejectCloseAndClosedIfNeeded(e);
      } else if (typeof this._abortFn === "function") {
        const self = this;
        let abortPromise;
        try {
          const res = Reflect.apply(self._abortFn, self._underlyingSink, [req.reason]);
          abortPromise = Promise.resolve(res);
        } catch (e) {
          abortPromise = Promise.reject(e);
        }
        abortPromise.then(function () {
          if (self._pendingAbortRequest === req) self._pendingAbortRequest = null;
          req.deferred.resolve(undefined);
          self._rejectCloseAndClosedIfNeeded(e);
        }, function (abortErr) {
          if (self._pendingAbortRequest === req) self._pendingAbortRequest = null;
          req.deferred.reject(abortErr);
          self._rejectCloseAndClosedIfNeeded(e);
        });
      } else {
        this._pendingAbortRequest = null;
        req.deferred.resolve(undefined);
        this._rejectCloseAndClosedIfNeeded(e);
      }
    } else {
      this._rejectCloseAndClosedIfNeeded(e);
    }
  };
  WritableStream.prototype._errorInternal = function (e) {
    this._startErroring(e);
  };
  WritableStream.prototype._abortInternal = function (reason) {
    if (this._state === "closed" || this._state === "errored") return Promise.resolve(undefined);
    if (this._pendingAbortRequest) return this._pendingAbortRequest.deferred.promise;
    const wasErroring = this._state === "erroring";
    const err = wasErroring ? this._storedError : reason;
    if (this._controller && this._controller._abortController) {
      try { this._controller._abortController.abort(err); } catch (_e) {}
      if (this._state === "closed" || this._state === "errored") return Promise.resolve(undefined);
      if (this._pendingAbortRequest) return this._pendingAbortRequest.deferred.promise;
    }
    const def = createDeferred();
    this._pendingAbortRequest = { reason: err, deferred: def, wasAlreadyErroring: wasErroring };
    if (!wasErroring) {
      this._startErroring(err);
    }
    return def.promise;
  };
  WritableStream.prototype.getWriter = function () {
    return new WritableStreamDefaultWriter(this);
  };
  WritableStream.prototype.abort = function (reason) {
    if (this.locked) return Promise.reject(new TypeError("Cannot abort a locked WritableStream"));
    return this._abortInternal(reason);
  };
  WritableStream.prototype.close = function () {
    if (this.locked) return Promise.reject(new TypeError("Cannot close a locked WritableStream"));
    if (this._closeRequest || this._state === "closed") {
      return Promise.reject(new TypeError("WritableStream is already closed"));
    }
    if (this._state === "errored") {
      return Promise.reject(new TypeError("Cannot close an errored WritableStream"));
    }
    const def = createDeferred();
    this._closeRequest = def;
    this._writeQueue.push({ type: "close", deferred: def });
    this._advanceQueue();
    return def.promise;
  };

  // ==================== TransformStream ====================
  const _tsCtrlToken = {};
  function TransformStreamDefaultController(ts, token) {
    if (token !== _tsCtrlToken) {
      throw new TypeError("Illegal constructor");
    }
    this._ts = ts;
  }
  Object.defineProperty(TransformStreamDefaultController.prototype, "desiredSize", {
    get: function () { return this._ts._readableController.desiredSize; },
    configurable: true,
  });
  TransformStreamDefaultController.prototype.enqueue = function (chunk) {
    if (!(this instanceof TransformStreamDefaultController)) throw new TypeError("Illegal invocation");
    const r = this._ts._readable;
    if (r._state !== "readable" || r._closeRequested) {
      throw new TypeError("TransformStream is not readable");
    }
    try {
      this._ts._readableController.enqueue(chunk);
    } catch (e) {
      this._ts._writableController.error(e);
      this._ts._setBackpressure(false);
      throw this._ts._readable._state === "errored" ? this._ts._readable._storedError : e;
    }
    if (this._ts.readable._state === "readable") {
      const ds = this._ts._readableController.desiredSize;
      if (this._ts._backpressure === false && ds !== null && ds <= 0) {
        this._ts._setBackpressure(true);
      }
    }
  };
  TransformStreamDefaultController.prototype.terminate = function () {
    if (!(this instanceof TransformStreamDefaultController)) throw new TypeError("Illegal invocation");
    const r = this._ts.readable;
    if (r._state === "readable" && !r._closeRequested) {
      this._ts._readableController.close();
    }
    const err = new TypeError("TransformStream terminated");
    this._ts._writableController.error(err);
    this._ts._setBackpressure(false);
  };
  TransformStreamDefaultController.prototype.error = function (reason) {
    if (!(this instanceof TransformStreamDefaultController)) throw new TypeError("Illegal invocation");
    if (!this._ts._hasControllerError) {
      this._ts._hasControllerError = true;
      this._ts._controllerError = reason;
    }
    this._ts._readableController.error(reason);
    this._ts._writableController.error(reason);
    this._ts._setBackpressure(false);
  };

  function TransformStream(transformer, writableStrategy, readableStrategy) {
    if (transformer === null) {
      throw new TypeError("Failed to construct 'TransformStream': parameter 1 is not an object.");
    }
    if (transformer === undefined) {
      transformer = {};
    } else if (typeof transformer !== "object" && typeof transformer !== "function") {
      throw new TypeError("Failed to construct 'TransformStream': parameter 1 is not an object.");
    }
    if (transformer.readableType !== undefined || transformer.writableType !== undefined) {
      throw new RangeError("Failed to construct 'TransformStream': Invalid type is specified");
    }
    const startFn = transformer.start;
    if (startFn !== undefined && typeof startFn !== "function") {
      throw new TypeError("Failed to construct 'TransformStream': 'start' is not a function.");
    }
    const transformFn = transformer.transform;
    if (transformFn !== undefined && typeof transformFn !== "function") {
      throw new TypeError("Failed to construct 'TransformStream': 'transform' is not a function.");
    }
    const flushFn = transformer.flush;
    if (flushFn !== undefined && typeof flushFn !== "function") {
      throw new TypeError("Failed to construct 'TransformStream': 'flush' is not a function.");
    }
    const cancelFn = transformer.cancel;
    if (cancelFn !== undefined && typeof cancelFn !== "function") {
      throw new TypeError("Failed to construct 'TransformStream': 'cancel' is not a function.");
    }
    const wStrat = extractSize(writableStrategy, 1);
    const rStrat = readableStrategy === undefined ? { highWaterMark: 0 } : extractSize(readableStrategy, 0);

    const self = this;
    this._transformer = transformer;
    this._controller = new TransformStreamDefaultController(this, _tsCtrlToken);
    this._backpressure = undefined;
    this._backpressureChangePromise = undefined;
    this._backpressureChangeResolve = undefined;
    this._setBackpressure = function (backpressure) {
      if (self._backpressure === backpressure) return;
      if (self._backpressureChangePromise !== undefined && self._backpressureChangeResolve) {
        self._backpressureChangeResolve();
      }
      self._backpressureChangePromise = new Promise(function (res) {
        self._backpressureChangeResolve = res;
      });
      self._backpressure = backpressure;
    };
    this._cancelPromise = null;
    this._flushPromise = null;
    this._finishPromise = null;
    this._abortCalled = false;
    let startResolve;
    const startPromise = new Promise(function (res) { startResolve = res; });

    const runCancelOnce = function (reason) {
      if (self._flushPromise) return self._flushPromise;
      if (self._cancelPromise) return self._cancelPromise;
      const cancelDef = createDeferred();
      self._cancelPromise = cancelDef.promise;
      if (typeof cancelFn === "function") {
        try {
          Promise.resolve(Reflect.apply(cancelFn, transformer, [reason])).then(cancelDef.resolve, cancelDef.reject);
        } catch (e) {
          cancelDef.reject(e);
        }
      } else {
        cancelDef.resolve(undefined);
      }
      return self._cancelPromise;
    };

    this._readable = new ReadableStream({
      start: function (c) {
        self._readableController = c;
        return startPromise;
      },
      pull: function () {
        self._setBackpressure(false);
        if (self._pullResolve) {
          const r = self._pullResolve;
          self._pullResolve = null;
          r();
        }
        return Promise.resolve(undefined);
      },
      cancel: function (reason) {
        if (self._finishPromise) return self._finishPromise;
        const finishDef = createDeferred();
        self._finishPromise = finishDef.promise;
        const abortBeforeCancel = self._writable._state === "erroring" || self._writable._state === "errored";
        runCancelOnce(reason).then(function () {
          if (!abortBeforeCancel && (self._writable._state === "errored" || (self._abortCalled && self._writable._state === "erroring"))) {
            finishDef.reject(self._writable._storedError);
            return;
          }
          if (self._readable._state === "errored") {
            finishDef.reject(self._readable._storedError);
            return;
          }
          self._writableController.error(reason);
          self._setBackpressure(false);
          finishDef.resolve(undefined);
        }, function (e) {
          self._controller.error(e);
          finishDef.reject(e);
        });
        return self._finishPromise;
      },
    }, rStrat);
    if (this._readableController && this._readableController.desiredSize <= 0) {
      this._setBackpressure(true);
    } else {
      this._setBackpressure(false);
    }

    this._writable = new WritableStream({
      start: function (c) {
        self._writableController = c;
        return startPromise;
      },
      write: function (chunk) {
        const doTransform = function () {
          if (self._writable._state === "erroring" && self._readable._state === "closed") {
            return Promise.resolve(undefined);
          }
          if (self._writable._state !== "writable" || self._readable._state !== "readable") {
            return Promise.reject(self._writable._storedError);
          }
          try {
            if (typeof transformFn === "function") {
              return Promise.resolve(Reflect.apply(transformFn, transformer, [chunk, self._controller])).then(undefined, function (e) {
                self._controller.error(e);
                throw e;
              });
            }
            self._controller.enqueue(chunk);
            return Promise.resolve(undefined);
          } catch (e) {
            self._controller.error(e);
            return Promise.reject(e);
          }
        };
        if (self._backpressure === true && self._backpressureChangePromise) {
          return self._backpressureChangePromise.then(doTransform);
        }
        return doTransform();
      },
      close: function () {
        if (self._cancelPromise) {
          return self._cancelPromise.then(function () {
            if (self._readable._state === "errored") {
              throw self._readable._storedError;
            }
            if (self._hasControllerError) {
              throw self._controllerError;
            }
          });
        }
        const flushDef = createDeferred();
        self._flushPromise = flushDef.promise;
        try {
          if (typeof flushFn === "function") {
            Promise.resolve(Reflect.apply(flushFn, transformer, [self._controller])).then(flushDef.resolve, flushDef.reject);
          } else {
            flushDef.resolve(undefined);
          }
        } catch (e) {
          self._controller.error(e);
          flushDef.reject(e);
          return flushDef.promise;
        }
        return flushDef.promise.then(function () {
          if (self._readable._state === "errored") {
            return Promise.reject(self._readable._storedError);
          }
          if (self._readable._state === "readable" && !self._readable._closeRequested) {
            self._readableController.close();
          }
        }, function (e) {
          self._controller.error(e);
          throw e;
        });
      },
      abort: function (reason) {
        self._abortCalled = true;
        if (self._finishPromise) {
          return self._finishPromise;
        }
        const finishDef = createDeferred();
        self._finishPromise = finishDef.promise;
        runCancelOnce(reason).then(function () {
          if (self._readable._state === "errored") {
            finishDef.reject(self._readable._storedError);
            return;
          }
          self._readableController.error(reason);
          self._setBackpressure(false);
          finishDef.resolve(undefined);
        }, function (e) {
          self._controller.error(e);
          finishDef.reject(e);
        });
        return self._finishPromise;
      },
    }, wStrat);

    if (typeof startFn === "function") {
      const sRes = Reflect.apply(startFn, transformer, [this._controller]);
      Promise.resolve(sRes).then(startResolve, function (e) {
        self._controller.error(e);
        startResolve();
      });
    } else {
      startResolve();
    }
  }
  Object.defineProperty(TransformStream.prototype, "readable", {
    get: function () {
      if (!(this instanceof TransformStream)) throw new TypeError("Illegal invocation");
      return this._readable;
    },
    configurable: true,
  });
  Object.defineProperty(TransformStream.prototype, "writable", {
    get: function () {
      if (!(this instanceof TransformStream)) throw new TypeError("Illegal invocation");
      return this._writable;
    },
    configurable: true,
  });

  // ==================== TextEncoderStream & TextDecoderStream ====================
  function TextEncoderStream() {
    const encoder = new TextEncoder();
    let pendingHighSurrogate = null;
    const ts = new TransformStream({
      transform: function (chunk, controller) {
        let str = String(chunk);
        if (str.length === 0) return;
        if (pendingHighSurrogate !== null) {
          const first = str.charCodeAt(0);
          if (first >= 0xDC00 && first <= 0xDFFF) {
            str = pendingHighSurrogate + str;
          } else {
            str = "\uFFFD" + str;
          }
          pendingHighSurrogate = null;
        }
        const last = str.charCodeAt(str.length - 1);
        if (last >= 0xD800 && last <= 0xDBFF) {
          pendingHighSurrogate = str.charAt(str.length - 1);
          str = str.slice(0, -1);
        }
        if (str.length > 0) {
          controller.enqueue(encoder.encode(str));
        }
      },
      flush: function (controller) {
        if (pendingHighSurrogate !== null) {
          pendingHighSurrogate = null;
          controller.enqueue(new Uint8Array([0xef, 0xbf, 0xbd]));
        }
      },
    });
    this.readable = ts.readable;
    this.writable = ts.writable;
  }
  Object.defineProperty(TextEncoderStream.prototype, "encoding", {
    get: function () { return "utf-8"; },
    configurable: true,
  });

  function TextDecoderStream(label, options) {
    if (label !== undefined && String(label).trim().toLowerCase() === "iso-2022-kr") {
      throw new RangeError("Failed to construct 'TextDecoderStream': The encoding label provided ('iso-2022-kr') is invalid.");
    }
    const decoder = new TextDecoder(label, options);
    const enc = String(decoder.encoding || "utf-8").toLowerCase();
    const ENC_NORM = {
      "latin1": "windows-1252",
      "iso-8859-1": "windows-1252",
      "ascii": "windows-1252",
      "us-ascii": "windows-1252",
      "utf-16": "utf-16le",
      "sjis": "shift_jis",
      "gb2312": "gbk",
    };
    this._encoding = ENC_NORM[enc] || enc;
    this._fatal = decoder.fatal;
    this._ignoreBOM = decoder.ignoreBOM;
    const ts = new TransformStream({
      transform: function (chunk, controller) {
        if (!(chunk instanceof ArrayBuffer) && !ArrayBuffer.isView(chunk)) {
          throw new TypeError("Failed to execute 'transform' on 'TextDecoderStream': parameter 1 is not of type 'BufferSource'.");
        }
        const out = decoder.decode(chunk, { stream: true });
        if (out.length > 0) controller.enqueue(out);
      },
      flush: function (controller) {
        const out = decoder.decode();
        if (out.length > 0) controller.enqueue(out);
      },
    });
    this.readable = ts.readable;
    this.writable = ts.writable;
  }
  Object.defineProperty(TextDecoderStream.prototype, "encoding", {
    get: function () { return this._encoding; },
    configurable: true,
  });
  Object.defineProperty(TextDecoderStream.prototype, "fatal", {
    get: function () { return this._fatal; },
    configurable: true,
  });
  Object.defineProperty(TextDecoderStream.prototype, "ignoreBOM", {
    get: function () { return this._ignoreBOM; },
    configurable: true,
  });

  const exports = {
    ReadableStream: ReadableStream,
    ReadableStreamDefaultReader: ReadableStreamDefaultReader,
    ReadableStreamDefaultController: ReadableStreamDefaultController,
    WritableStream: WritableStream,
    WritableStreamDefaultWriter: WritableStreamDefaultWriter,
    WritableStreamDefaultController: WritableStreamDefaultController,
    TransformStream: TransformStream,
    TransformStreamDefaultController: TransformStreamDefaultController,
    TextEncoderStream: TextEncoderStream,
    TextDecoderStream: TextDecoderStream,
    CountQueuingStrategy: CountQueuingStrategy,
    ByteLengthQueuingStrategy: ByteLengthQueuingStrategy,
  };
  for (const k of Object.keys(exports)) {
    global[k] = exports[k];
    if (typeof globalThis !== "undefined") globalThis[k] = exports[k];
    if (typeof window !== "undefined") window[k] = exports[k];
  }
})();
