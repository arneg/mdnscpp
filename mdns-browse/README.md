# mdns-browse

**mdns-browse** is a Node.js native addon that provides cross-platform mDNS (DNS-SD) service discovery by integrating using the [mdnscpp](https://github.com/arneg/mdnscpp) C++ library.

This module exposes a simple and consistent JavaScript interface for browsing local network services using the native DNS-SD APIs on each platform (Bonjour, Avahi, or Windows).

## 📦 Installation

```bash
npm install mdns-browse
```

The package ships prebuilt binaries, so no compiler is needed. Requires Node.js 22 or newer.

On Linux the Avahi client library must be installed at runtime (e.g. `apt install libavahi-client3`) and `avahi-daemon` must be running.

## 🚀 Usage

```ts
import { startBrowse } from "mdns-browse";

const criteria = {
  type: "_http",
  protocol: "_tcp",
  ipProtocol: "ipv4",
};

const browser = startBrowse(criteria, (services, error) => {
  if (error) {
    console.error(error);
    return;
  }
  console.log("Discovered services:", services);
});
```

### Announcing a service

```ts
import { startAnnounce } from "mdns-browse";

const stop = startAnnounce(
  {
    name: "My App",
    type: "_http",
    protocol: "_tcp",
    port: 8080,
    txtRecords: [{ key: "path", value: "/" }],
  },
  (state, name, error) => {
    // state: "registering" | "registered" | "failed"
    // name differs from the requested one after a rename on conflict.
    if (error) console.error(error);
    else console.log(state, name);
  }
);

// Later: withdraw the announcement.
stop();
```

## 📜 License

This library is released under the terms of the MIT License.

Copyright (c) 2024-2025 Arne G&ouml;deke
