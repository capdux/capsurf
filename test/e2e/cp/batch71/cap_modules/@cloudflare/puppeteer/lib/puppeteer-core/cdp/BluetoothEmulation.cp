// Migrated from TypeScript (lib/puppeteer-core/cdp/BluetoothEmulation.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @internal
 */
class CdpBluetoothEmulation {
    _priv_connection: string = "";
    pub static fn init(connection: JsVal): CdpBluetoothEmulation {
        let self_val: CdpBluetoothEmulation = CdpBluetoothEmulation{};
        self_val._priv_connection = connection;
        return self_val;
    }
    pub async fn emulateAdapter(state: JsVal, leSupported: bool = true) {
        // Bluetooth spec requires overriding the existing adapter (step 6). From the CDP
        // perspective, it means disabling the emulation first.
        // https://webbluetoothcg.github.io/web-bluetooth/#bluetooth-simulateAdapter-command
        await _._priv_connection.send("BluetoothEmulation.disable");
        await _._priv_connection.send("BluetoothEmulation.enable", {
            state,
            leSupported,
        });
    }
    pub async fn disableEmulation() {
        await _._priv_connection.send("BluetoothEmulation.disable");
    }
    pub async fn simulatePreconnectedPeripheral(preconnectedPeripheral: JsVal) {
        await _._priv_connection.send("BluetoothEmulation.simulatePreconnectedPeripheral", preconnectedPeripheral);
    }
}

export { CdpBluetoothEmulation };
