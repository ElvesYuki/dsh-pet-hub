/** Layout evidence is supplied by a bound peer, never inferred from a version string. */
const MiB = 1048576;
export const deviceLayouts = Object.freeze({
  legacy: {id: 1, slotBytes: 2 * MiB, format: 1, project: 'round_pet_175c_ota'},
  split: {id: 2, slotBytes: 3 * MiB, format: 2, project: 'round_pet_175c_ota'},
  shared: {id: 3, slotBytes: 3 * MiB, format: 3, project: 'round_pet_175c_resources'},
});
for (const entry of Object.values(deviceLayouts)) Object.freeze(entry);

export function validLayout(input) {
  const layout = input && Object.hasOwn(deviceLayouts, input.layout) && deviceLayouts[input.layout];
  return Boolean(layout && typeof input.layout === 'string' && layout.slotBytes === input.slotBytes && layout.format === input.format);
}

export function layoutMatches(device, release) {
  if (!release.layout) return !release.requireLayout && !device.layout;
  return validLayout(device) && validLayout(release) && device.layout === release.layout;
}

export function layoutFields(device) {
  if (!validLayout(device)) return {};
  const {layout, slotBytes, format, features} = device;
  return {layout, slotBytes, format, ...(features === undefined ? {} : {features})};
}
