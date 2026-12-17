import { afterEach, describe, test } from "node:test";
import assert from "node:assert/strict";
import { platform } from "node:os";
import { startAnnounce, startBrowse } from "mdns-browse";
import {
  announceOptionsFromService,
  announceService,
  browseCriteriaFromService,
  combineCleanup,
  compareServiceAndResult,
  randomizeServiceName,
  waitFor,
} from "./helpers.js";

const type = "_ttest._tcp";

// Windows does not report name conflicts.
const reportsConflicts = platform() !== "win32";

// Time for a registration to settle, see announceSettled().
const settleTime = 2000;

// Collects the state changes of one announcement.
function recordAnnounce(options) {
  const states = [];
  let resolveDone;
  const done = new Promise((resolve) => (resolveDone = resolve));

  const stop = startAnnounce(options, (state, name, error) => {
    states.push({ state, name, error });
    if (state !== "registering") resolveDone({ state, name, error });
  });

  return { stop, states, done };
}

describe("announce", () => {
  let cleanup;

  afterEach(() => {
    if (!cleanup) return;
    try {
      cleanup();
    } catch (err) {
      console.error("failed", err);
    }
    cleanup = null;
  });

  test("reports the registered name", async () => {
    const service = randomizeServiceName({ type });
    const { stop, done } = recordAnnounce(announceOptionsFromService(service));
    cleanup = stop;

    const { state, name, error } = await done;
    assert.equal(error, null);
    assert.equal(state, "registered");
    assert.equal(name, service.name);
  });

  test("re-announcing right after stop does not conflict", async () => {
    const first = randomizeServiceName({ type, txtRecords: { v: "1" } });
    const second = { ...first, txtRecords: { v: "2" } };
    const criteria = browseCriteriaFromService(first);
    let results = [];
    const matches = (txt) => (result) =>
      result.name === first.name &&
      result.txtRecords.some(({ key, value }) => key === "v" && value === txt);

    const stopBrowse = startBrowse(criteria, (res) => (results = res));
    const stopFirst = announceService(first);
    cleanup = combineCleanup(stopBrowse, () => stopFirst());
    await stopFirst.registered;
    await waitFor(() => results.find(matches("1")), 60 * 1000);

    // Same name, no rename allowed: a conflict with the first announcement
    // would fail the second one.
    stopFirst();
    const stopSecond = announceService(second);
    cleanup = combineCleanup(stopBrowse, () => stopSecond());
    assert.equal(await stopSecond.registered, first.name);

    await waitFor(() => results.find(matches("2")), 60 * 1000);
    results
      .filter(matches("2"))
      .forEach((result) => compareServiceAndResult(second, result));
  });

  // Announces service and waits until it is registered and settled. A
  // registration that is reported but still being announced can lose its
  // name to a newer one on the same machine (seen with mDNSResponder), which
  // would make the outcome of the conflict tests random.
  async function announceSettled(service) {
    const announce = recordAnnounce(announceOptionsFromService(service));
    cleanup = announce.stop;
    const { state, error } = await announce.done;
    assert.equal(error, null);
    assert.equal(state, "registered");
    await new Promise((resolve) => setTimeout(resolve, settleTime));
    return announce;
  }

  test(
    "renames on a conflict if allowed",
    { skip: !reportsConflicts && "conflicts are not reported" },
    async () => {
      const service = randomizeServiceName({ type });
      const first = await announceSettled(service);

      const second = recordAnnounce(
        announceOptionsFromService(
          { ...service, port: service.port + 1 },
          { allowRename: true }
        )
      );
      cleanup = combineCleanup(first.stop, second.stop);

      const { state, name, error } = await second.done;
      assert.equal(error, null);
      assert.equal(state, "registered");
      assert.notEqual(name, service.name);
      // e.g. "name (2)" (dns_sd)
      assert.ok(name.startsWith(service.name), name);

      // The first one keeps its name.
      assert.deepEqual(
        first.states.map(({ state, name }) => ({ state, name })),
        [{ state: "registered", name: service.name }]
      );
    }
  );

  test(
    "fails on a conflict if renaming is not allowed",
    { skip: !reportsConflicts && "conflicts are not reported" },
    async () => {
      const service = randomizeServiceName({ type });
      const first = await announceSettled(service);

      const second = recordAnnounce(
        announceOptionsFromService({ ...service, port: service.port + 1 })
      );
      cleanup = combineCleanup(first.stop, second.stop);

      const { state, error } = await second.done;
      assert.equal(state, "failed");
      assert.equal(error.code, "ERR_MDNS_PLATFORM");

      // The first one keeps its name.
      assert.deepEqual(
        first.states.map(({ state, name }) => ({ state, name })),
        [{ state: "registered", name: service.name }]
      );
    }
  );
});
