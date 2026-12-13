import {closeSync, constants, fstatSync, lstatSync, openSync, readSync, realpathSync} from 'node:fs';
import {join} from 'node:path';
import {keys, requireThat, same} from '../../packages/core/protocol.mjs';
import {openDeviceBindingIndex} from '../../packages/runtime/device-binding-index.mjs';
import {firmwareError} from '../../packages/runtime/firmware-route.mjs';
import {openDesktopFirmware} from '../../packages/runtime/desktop-firmware.mjs';
import {openDeviceLanPins} from '../../packages/runtime/device-lan-pin.mjs';
import {createBootKeychain, enrollmentDirectory} from '../../packages/runtime/device-keychain.mjs';
import {createEnrollmentCoordinator} from '../../packages/runtime/device-enrollment-owner.mjs';
import {createBootSerial} from '../../packages/runtime/device-enrollment-serial.mjs';
import {desktopUsbOpener, desktopUsbStatus, trackDesktopUsbTarget} from '../../packages/runtime/desktop-usb-ownership.mjs';
import {privatePath} from '../../packages/runtime/paths.mjs';
import {mountEnrollmentSettings} from './enrollment-routes.mjs';

export const name = 'dsh-pet-hub-boot-review';
export const inject = ['connection'];

function readPeer(root) {
  const fd = openSync(join(root, 'review-peer.json'), constants.O_RDONLY | constants.O_NOFOLLOW | constants.O_NONBLOCK);
  const raw = Buffer.alloc(1025);
  let peer;
  try {
    const stat = fstatSync(fd);
    requireThat(stat.isFile() && stat.uid === process.getuid() && stat.nlink === 1 &&
      (stat.mode & 0o777) === 0o600 && stat.size > 0 && stat.size < raw.length, 'device_review_peer');
    let size = 0;
    while (size < raw.length) {
      const count = readSync(fd, raw, size, raw.length - size);
      if (!count) break;
      size += count;
    }
    requireThat(size === stat.size, 'device_review_peer');
    peer = JSON.parse(new TextDecoder('utf-8', {fatal: true}).decode(raw.subarray(0, size)));
  } finally { closeSync(fd); }
  keys(peer, ['schema', 'mode', 'port', 'usbIdentity']);
  requireThat(peer.schema === 1 && ['pty', 'usb'].includes(peer.mode), 'device_review_peer');
  return peer;
}

function openPeer(root, peer, openTty) {
  const helper = join(root, 'tty-helper');
  privatePath(helper, 'file');
  const stat = lstatSync(helper);
  requireThat(stat.nlink === 1 && (stat.mode & 0o777) === 0o700, 'device_review_peer');
  return createBootSerial({port: peer.port, usbIdentity: peer.usbIdentity, helper, fixture: peer.mode === 'pty'},
    {openTty});
}

/** Explicit maintenance CLI only. The pinned descriptor still verifies identity on open. */
export function openUsbEnrollment(directory) {
  const root = enrollmentDirectory(directory), peer = readPeer(root);
  requireThat(peer.mode === 'usb', 'device_review_peer');
  return {peer, openSession: openPeer(root, peer)};
}

/** Only the separate review package uses this entry. An authorized Connection
 * owner has already passed the packaged rc.3 cookie gate before dispatch. */
export function apply(ctx) {
  const root = enrollmentDirectory(process.env.DSH_PET_HUB_BOOT_REVIEW);
  const home = join(root, 'dsh'), userData = join(root, 'electron');
  privatePath(home, 'directory');
  privatePath(userData, 'directory');
  const authorized = () => process.platform === 'darwin' && Boolean(process.versions.electron) &&
    ctx.get('profileContext')?.name === 'desktop' && process.env.DSH_HOME === home &&
    realpathSync(home) === home && realpathSync(userData) === userData;
  requireThat(authorized(), 'device_review_profile');
  const mode = process.env.DSH_PET_HUB_BOOT_MODE;
  requireThat(mode === undefined || mode === 'boot' || mode === 'usb', 'device_review_mode');
  const usbEnrollment = mode === 'usb';
  const owner = createDeviceEnrollmentOwner(root, {usbEnrollment});
  try { mountEnrollmentSettings(ctx, {owner, authorize: authorized, transport: 'desktop-rc3-connection', usbEnrollment}); }
  catch (error) { void owner.close(); throw error; }
}

/**
 * Lazy local release, replaced only on explicit refresh. A failed check remains
 * visible until the next refresh. Closing waits for any in-flight verification.
 */
export function manageDesktopRelease(open) {
  let current, loading, failure, closed = false;
  function load(refresh) {
    requireThat(!closed, 'firmware_closed');
    if (loading) return loading;
    if (!refresh && (current || failure)) return;
    requireThat(!current || current.canRefresh(), 'firmware_busy');
    const previous = current;
    current = undefined;
    loading = Promise.resolve().then(async () => {
      await previous?.close();
      if (closed) return;
      try {
        current = await open();
        failure = undefined;
      } catch (error) {
        failure = firmwareError(error) === 'object_rejected' ? 'object_rejected' : 'release_unavailable';
      }
    }).finally(() => { loading = undefined; });
    return loading;
  }
  async function status(refresh = false) {
    await load(refresh);
    requireThat(!closed, 'firmware_closed');
    return current?.status() ?? {update:null, error:failure};
  }
  return {
    firmwareStatus: () => status(),
    async firmwareCommand(input, {signal}) {
      signal.throwIfAborted();
      if (input.operation === 'refresh') return status(true);
      requireThat(!closed && !loading && current, 'firmware_release_unavailable');
      return current.command(input);
    },
    async close() {
      closed = true;
      await loading;
      await current?.close();
      current = undefined;
    },
  };
}

/** Shared by the dedicated rc.3 package and the isolated native smoke test. */
export function createDeviceEnrollmentOwner(directory, {usbEnrollment = false, sharedUsb = false, lanCandidate = false,
  lanDiscovery = false, settingTarget, firmwareTarget, statusV2} = {}) {
  const root = enrollmentDirectory(directory), keys = createBootKeychain(root);
  const identity = lstatSync(root, {bigint: true});
  const selected = sharedUsb ? readPeer(root) : undefined;
  const openTty = sharedUsb ? desktopUsbOpener() : undefined;
  const store = openDeviceBindingIndex({directory: root});
  let untrack, owner;
  try {
    if (selected?.mode === 'usb') untrack = trackDesktopUsbTarget('binding', selected.usbIdentity);
    const networkAllowed = usbEnrollment && selected?.mode === 'usb' ?
      () => desktopUsbStatus().sameUsbTarget !== false : undefined;
    owner = createEnrollmentCoordinator({store, keys, usbEnrollment, networkAllowed, settingTarget, statusV2,
      lanUsbIdentity: lanCandidate && networkAllowed ? selected.usbIdentity : undefined,
      lanPins: lanDiscovery && lanCandidate && networkAllowed ? openDeviceLanPins(root, selected.usbIdentity) : undefined,
      openSession(options) {
      const current = lstatSync(root, {bigint: true});
      requireThat(current.dev === identity.dev && current.ino === identity.ino &&
        enrollmentDirectory(root) === root, 'device_review_peer');
      const peer = readPeer(root);
      requireThat(!selected || same(peer, selected), 'device_review_peer_changed');
      return openPeer(root, peer, openTty)(options);
    }});
  } catch (error) { untrack?.(); store.close(); throw error; }
  let disposed = false;
  const managedFirmware = statusV2 && sharedUsb && selected?.mode === 'usb';
  const firmware = manageDesktopRelease(() => openDesktopFirmware({root, peer: selected, store, keychain: keys, openTty, firmwareTarget,
      allowed: () => {
        const binding = owner.status();
        return !disposed && binding.phase === 'bound' && !binding.busy && desktopUsbStatus().sameUsbTarget === true;
      }}));
  return {...(managedFirmware ? firmware : {}), status: owner.status, command: owner.command, ...(owner.network ? {network: owner.network, weather: owner.weather, sound: owner.sound, panel: owner.panel, clock: owner.clock, settingsOnline: owner.settingsOnline} : {}),
    ...(owner.lanArm ? {lanArm: owner.lanArm, lanDisableDiscovery: owner.lanDisableDiscovery, lanUsbIdentity: selected.usbIdentity} : {}),
    ...(owner.lanLoad ? {lanLoad: owner.lanLoad} : {}),
    async close() {
      disposed = true;
      try { await firmware.close(); }
      finally { try { await owner.close(); } finally { untrack?.(); store.close(); } }
    }};
}
