/**
 * CRC-16/CCITT-FALSE (polynomial 0x1021, initial value 0xFFFF).
 * Used to integrity-check 8-bit payloads before 7-bit SysEx framing.
 */
export function computeCrc16(data: Uint8Array): number {
  let crc = 0xffff;
  for (let i = 0; i < data.length; i++) {
    crc ^= data[i] << 8;
    for (let bit = 0; bit < 8; bit++) {
      if ((crc & 0x8000) !== 0) {
        crc = ((crc << 1) ^ 0x1021) & 0xffff;
      } else {
        crc = (crc << 1) & 0xffff;
      }
    }
  }
  return crc;
}

export function verifyCrc16(dataWithCrc: Uint8Array): boolean {
  if (dataWithCrc.length < 2) return false;
  const payload = dataWithCrc.subarray(0, dataWithCrc.length - 2);
  const expected =
    (dataWithCrc[dataWithCrc.length - 2] << 8) |
    dataWithCrc[dataWithCrc.length - 1];
  return computeCrc16(payload) === expected;
}
