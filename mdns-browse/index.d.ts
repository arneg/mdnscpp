export interface BrowseCriteria {
  type: string;
  protocol: string;
  subtype?: string;
  interfaceIndex?: number;
  ipProtocol?: "ipv4" | "ipv6";
}

export type TxtRecord = {
  key: string;
  value?: string;
};

export type BrowseResult = {
  type: string;
  protocol: string;
  name: string;
  domain: string;
  hostname: string;
  address: string;
  port: number;
  interfaceIndex: number;
  txtRecords: TxtRecord[];
};

export type PlatformType = "dns_sd" | "avahi" | "win32";

export interface PlatformError extends Error {
  code: "ERR_MDNS_PLATFORM";
  platform: PlatformType;
  errno: number;
}

export function find(
  options: BrowseCriteria,
  predicate?: (result: BrowseResult) => boolean,
  signal?: AbortSignal
): Promise<BrowseResult>;

export function startBrowse(
  options: BrowseCriteria,
  callback: (results: BrowseResult[], error: PlatformError | null) => void
): () => void;

export interface AnnounceOptions {
  /** Instance name, 1 to 63 bytes of UTF-8 without dots. */
  name: string;
  /** Service type, e.g. "_http". */
  type: string;
  /** "_tcp" or "_udp". */
  protocol: string;
  port: number;
  txtRecords?: TxtRecord[];
  /** Defaults to "local". */
  domain?: string;
  /** Target host of the SRV record. Defaults to this machine. */
  host?: string;
  /** Defaults to 0 (all interfaces). */
  interfaceIndex?: number;
  /**
   * On a name conflict, register under a new name such as "name (2)"
   * instead of failing. Defaults to true. Has no effect on Windows, which
   * does not report conflicts: avoiding duplicate names is up to the
   * application there.
   */
  allowRename?: boolean;
}

export type AnnounceState = "registering" | "registered" | "failed";

/**
 * Announces a service until the returned function is called.
 *
 * The callback runs whenever the state or the registered name changes. name
 * differs from options.name after a rename. "failed" is final and comes
 * with an error.
 */
export function startAnnounce(
  options: AnnounceOptions,
  callback: (
    state: AnnounceState,
    name: string,
    error: PlatformError | null
  ) => void
): () => void;
