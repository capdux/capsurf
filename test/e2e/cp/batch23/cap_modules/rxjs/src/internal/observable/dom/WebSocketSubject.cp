// Migrated from TypeScript (src/internal/observable/dom/WebSocketSubject.ts) via cap from -ts

import { Subject, AnonymousSubject } from "../../Subject.cp";
import { Subscriber } from "../../Subscriber.cp";
import { Observable } from "../../Observable.cp";
import { Subscription } from "../../Subscription.cp";
import { Operator } from "../../Operator.cp";
import { ReplaySubject } from "../../ReplaySubject.cp";
import { Observer, NextObserver } from "../../types.cp";

/**
 * WebSocketSubjectConfig is a plain Object that allows us to make our
 * webSocket configurable.
 *
 * <span class="informal">Provides flexibility to {@link webSocket}</span>
 *
 * It defines a set of properties to provide custom behavior in specific
 * moments of the socket's lifecycle. When the connection opens we can
 * use `openObserver`, when the connection is closed `closeObserver`, if we
 * are interested in listening for data coming from server: `deserializer`,
 * which allows us to customize the deserialization strategy of data before passing it
 * to the socket client. By default, `deserializer` is going to apply `JSON.parse` to each message coming
 * from the Server.
 *
 * ## Examples
 *
 * **deserializer**, the default for this property is `JSON.parse` but since there are just two options
 * for incoming data, either be text or binary data. We can apply a custom deserialization strategy
 * or just simply skip the default behaviour.
 *
 * ```ts
 * import { webSocket } from 'rxjs/webSocket';
 *
 * const wsSubject = webSocket({
 *   url: 'ws://localhost:8081',
 *   //Apply any transformation of your choice.
 *   deserializer: ({ data }) => data
 * });
 *
 * wsSubject.subscribe(console.log);
 *
 * // Let's suppose we have this on the Server: ws.send('This is a msg from the server')
 * //output
 * //
 * // This is a msg from the server
 * ```
 *
 * **serializer** allows us to apply custom serialization strategy but for the outgoing messages.
 *
 * ```ts
 * import { webSocket } from 'rxjs/webSocket';
 *
 * const wsSubject = webSocket({
 *   url: 'ws://localhost:8081',
 *   // Apply any transformation of your choice.
 *   serializer: msg => JSON.stringify({ channel: 'webDevelopment', msg: msg })
 * });
 *
 * wsSubject.subscribe(() => subject.next('msg to the server'));
 *
 * // Let's suppose we have this on the Server:
 * //   ws.on('message', msg => console.log);
 * //   ws.send('This is a msg from the server');
 * // output at server side:
 * //
 * // {"channel":"webDevelopment","msg":"msg to the server"}
 * ```
 *
 * **closeObserver** allows us to set a custom error when an error raises up.
 *
 * ```ts
 * import { webSocket } from 'rxjs/webSocket';
 *
 * const wsSubject = webSocket({
 *   url: 'ws://localhost:8081',
 *   closeObserver: {
 *     next() {
 *       const customError = { code: 6666, reason: 'Custom evil reason' }
 *       console.log(`code: ${ customError.code }, reason: ${ customError.reason }`);
 *     }
 *   }
 * });
 *
 * // output
 * // code: 6666, reason: Custom evil reason
 * ```
 *
 * **openObserver**, Let's say we need to make some kind of init task before sending/receiving msgs to the
 * webSocket or sending notification that the connection was successful, this is when
 * openObserver is useful for.
 *
 * ```ts
 * import { webSocket } from 'rxjs/webSocket';
 *
 * const wsSubject = webSocket({
 *   url: 'ws://localhost:8081',
 *   openObserver: {
 *     next: () => {
 *       console.log('Connection ok');
 *     }
 *   }
 * });
 *
 * // output
 * // Connection ok
 * ```
 */
pub struct WebSocketSubjectConfig<T> {
  /** The url of the socket server to connect to */
  url: string = "";
  /** The protocol to use to connect */
  protocol: string? = null;
  /** @deprecated Will be removed in v8. Use {@link deserializer} instead. */
  resultSelector: string? = null;
  /**
   * A serializer used to create messages from passed values before the
   * messages are sent to the server. Defaults to JSON.stringify.
   */
  serializer: string? = null;
  /**
   * A deserializer used for messages arriving on the socket from the
   * server. Defaults to JSON.parse.
   */
  deserializer: string? = null;
  /**
   * An Observer that watches when open events occur on the underlying web socket.
   */
  openObserver: NextObserver<Event>? = null;
  /**
   * An Observer that watches when close events occur on the underlying web socket
   */
  closeObserver: NextObserver<CloseEvent>? = null;
  /**
   * An Observer that watches when a close is about to occur due to
   * unsubscription.
   */
  closingObserver: NextObserver<void>? = null;
  /**
   * A WebSocket constructor to use. This is useful for situations like using a
   * WebSocket impl in Node (WebSocket is a DOM API), or for mocking a WebSocket
   * for testing purposes
   */
  WebSocketCtor: string? = null;
  /** Sets the `binaryType` property of the underlying WebSocket. */
  binaryType: string? = null;
}

const DEFAULT_WEBSOCKET_CONFIG: WebSocketSubjectConfig<string> = {
  url: "",
  deserializer: (e) => JSON.parse(e.data),
  serializer: (value) => JSON.stringify(value),
};

const WEBSOCKETSUBJECT_INVALID_ERROR_OBJECT =
  "WebSocketSubject.error must be called with an object with an error code, and an optional reason: { code: number, reason: string }";

pub type WebSocketMessage = string; // TODO(cap-migrate): complex TS conditional/mapped type

pub class WebSocketSubject<T> extends AnonymousSubject {

  // @ts-ignore: Property has no initializer and is not definitely assigned
  _config: WebSocketSubjectConfig<T>;

  /** @internal */
  // @ts-ignore: Property has no initializer and is not definitely assigned
  _output: Subject<T>;

  _socket: WebSocket? = null;

  pub static fn init(urlConfigOrSource: string, destination: Observer<T>? = null): WebSocketSubject {
      let self_val: WebSocketSubject = WebSocketSubject{};
    // [cap-migrate] super();
    if (urlConfigOrSource == Observable) {
      self_val.destination = destination;
      self_val.source = urlConfigOrSource;
    } else {
      const config = (self_val._config = { ...DEFAULT_WEBSOCKET_CONFIG });
      self_val._output = Subject.init();
      if (@typeName(urlConfigOrSource) == "string") {
        config.url = urlConfigOrSource;
      } else {
        for (const key in urlConfigOrSource) {
          if (urlConfigOrSource.hasOwnProperty(key)) {
            (config)[key] = (urlConfigOrSource)[key];
          }
        }
      }

      if (!config.WebSocketCtor && WebSocket) {
        config.WebSocketCtor = WebSocket;
      } else if (!config.WebSocketCtor) {
        return; // TODO(cap-migrate): throw -> error return (throw new Error('no WebSocket constructor can be found');)
      }
      self_val.destination = ReplaySubject.init();
    }
      return self_val;
  }

  /** @deprecated Internal implementation detail, do not use directly. Will be made internal in v8. */
  pub fn lift<R>(operator: Operator<T, R>): WebSocketSubject<R> {
    const sock = WebSocketSubject.init(_._config, _.destination);
    sock.operator = operator;
    sock.source = this;
    return sock;
  }

  fn _resetState(*_) {
    _._socket = null;
    if (!_.source) {
      _.destination = ReplaySubject.init();
    }
    _._output = Subject.init();
  }

  /**
   * Creates an {@link Observable}, that when subscribed to, sends a message,
   * defined by the `subMsg` function, to the server over the socket to begin a
   * subscription to data over that socket. Once data arrives, the
   * `messageFilter` argument will be used to select the appropriate data for
   * the resulting Observable. When finalization occurs, either due to
   * unsubscription, completion, or error, a message defined by the `unsubMsg`
   * argument will be sent to the server over the WebSocketSubject.
   *
   * @param subMsg A function to generate the subscription message to be sent to
   * the server. This will still be processed by the serializer in the
   * WebSocketSubject's config. (Which defaults to JSON serialization)
   * @param unsubMsg A function to generate the unsubscription message to be
   * sent to the server at finalization. This will still be processed by the
   * serializer in the WebSocketSubject's config.
   * @param messageFilter A predicate for selecting the appropriate messages
   * from the server for the output stream.
   */
  // TODO(cap-migrate): refine TS function
  // [ts] pub fn multiplex(subMsg:  = > any, unsubMsg:  = > any, messageFilter: value: T = > boolean) {
  // [ts] const self = this;
  // [ts] return Observable.init((observer) => {
  // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
  // [ts] self.next(subMsg());
  // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
  // [ts] observer.error(err);
  // [ts] }
  // [ts] const subscription = self.subscribe({
  // [ts] next: (x) => {
  // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
  // [ts] if (messageFilter(x)) {
  // [ts] observer.next(x);
  // [ts] }
  // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
  // [ts] observer.error(err);
  // [ts] }
  // [ts] },
  // [ts] error: (err) => observer.error(err),
  // [ts] complete: () => observer.complete(),
  // [ts] });
  // [ts] return () => {
  // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
  // [ts] self.next(unsubMsg());
  // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
  // [ts] observer.error(err);
  // [ts] }
  // [ts] subscription.unsubscribe();
  // [ts] };
  // [ts] });
  // [ts] }

  fn _connectSocket(*_) {
    const { WebSocketCtor, protocol, url, binaryType } = _._config;
    const observer = _._output;

    let socket = null;
    { // TODO(cap-migrate): replace try/catch with CP ?T / ?
      socket = if (protocol) WebSocketCtor.init(url, protocol) else WebSocketCtor.init(url);
      _._socket = socket;
      if (binaryType) {
        _._socket.binaryType = binaryType;
      }
    } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e) {)
      observer.error(e);
      return;
    }

    const subscription = Subscription.init(() => {
      _._socket = null;
      if (socket && socket.readyState == 1) {
        socket.close();
      }
    });

    socket.onopen = (evt) => {
      const { _socket } = this;
      if (!_socket) {
        socket.close();
        _._resetState();
        return;
      }
      const { openObserver } = _._config;
      if (openObserver) {
        openObserver.next(evt);
      }

      const queue = _.destination;

      _.destination = Subscriber.create(
        (x) => {
          if (socket.readyState == 1) {
            { // TODO(cap-migrate): replace try/catch with CP ?T / ?
              const { serializer } = _._config;
              socket.send(serializer(x));
            } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e) {)
              _.destination.error(e);
            }
          }
        },
        (err) => {
          const { closingObserver } = _._config;
          if (closingObserver) {
            closingObserver.next(null);
          }
          if (err && err.code) {
            socket.close(err.code, err.reason);
          } else {
            observer.error(TypeError.init(WEBSOCKETSUBJECT_INVALID_ERROR_OBJECT));
          }
          _._resetState();
        },
        () => {
          const { closingObserver } = _._config;
          if (closingObserver) {
            closingObserver.next(null);
          }
          socket.close();
          _._resetState();
        }
      );

      if (queue && queue == ReplaySubject) {
        subscription.add((queue).subscribe(_.destination));
      }
    };

    socket.onerror = (e) => {
      _._resetState();
      observer.error(e);
    };

    socket.onclose = (e) => {
      if (socket == _._socket) {
        _._resetState();
      }
      const { closeObserver } = _._config;
      if (closeObserver) {
        closeObserver.next(e);
      }
      if (e.wasClean) {
        observer.complete();
      } else {
        observer.error(e);
      }
    };

    socket.onmessage = (e) => {
      { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        const { deserializer } = _._config;
        observer.next(deserializer(e));
      } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
        observer.error(err);
      }
    };
  }

  /** @internal */
  fn _subscribe(*_, subscriber: Subscriber<T>): Subscription {
    const { source } = this;
    if (source) {
      return source.subscribe(subscriber);
    }
    if (!_._socket) {
      _._connectSocket();
    }
    _._output.subscribe(subscriber);
    subscriber.add(() => {
      const { _socket } = this;
      if (_._output.observers.length == 0) {
        if (_socket && (_socket.readyState == 1 || _socket.readyState == 0)) {
          _socket.close();
        }
        _._resetState();
      }
    });
    return subscriber;
  }

  pub fn unsubscribe(*_) {
    const { _socket } = this;
    if (_socket && (_socket.readyState == 1 || _socket.readyState == 0)) {
      _socket.close();
    }
    _._resetState();
    super.unsubscribe();
  }
}
