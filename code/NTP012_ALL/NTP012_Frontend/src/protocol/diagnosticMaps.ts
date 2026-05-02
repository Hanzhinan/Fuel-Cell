export const systemErrorCodeMap: Record<number, string> = {
  0x00: "无故障",
  0x81: "电堆过压",
  0x82: "电堆欠压",
  0x83: "电堆过流",
  0x84: "电堆过温",
  0x85: "电堆低温",
  0x86: "进氢高压",
  0x87: "进氢低压",
  0x88: "储氢低压",
  0x89: "氢浓度超限",
  0x90: "DCDC过温",
  0x91: "环温过高",
  0x92: "环温过低",
  0x93: "DCDC故障",
  0xa0: "风扇故障",
};

export const formatSystemErrorCode = (code: number): string => {
  const label = systemErrorCodeMap[code];
  if (label) return `${label} (0x${code.toString(16).toUpperCase().padStart(2, "0")})`;
  return `未知故障 (0x${code.toString(16).toUpperCase().padStart(2, "0")})`;
};
