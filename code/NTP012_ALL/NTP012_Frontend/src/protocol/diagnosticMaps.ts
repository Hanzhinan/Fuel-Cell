export const systemErrorCodeMap: Record<number, string> = {
  0x0000: "\u65e0\u6545\u969c",
  0x0101: "\u7535\u5806\u8fc7\u538b\u62a5\u8b66",
  0x0102: "\u7535\u5806\u8fc7\u538b\u4fdd\u62a4",
  0x0103: "\u7535\u5806\u6b20\u538b\u62a5\u8b66",
  0x0104: "\u7535\u5806\u6b20\u538b\u4fdd\u62a4",
  0x0105: "\u7535\u5806\u8fc7\u6d41\u62a5\u8b66",
  0x0106: "\u7535\u5806\u8fc7\u6d41\u4fdd\u62a4",
  0x0107: "\u7535\u5806\u8fc7\u6e29\u62a5\u8b66",
  0x0108: "\u7535\u5806\u8fc7\u6e29\u4fdd\u62a4",
  0x0109: "\u7535\u5806\u4f4e\u6e29\u4fdd\u62a4",
  0x010a: "\u7535\u5806\u6e29\u5ea6\u4f20\u611f\u5668\u6545\u969c",
  0x01ff: "\u672a\u6620\u5c04\u7684\u5916\u90e8\u4fdd\u62a4/\u62a5\u8b66",
  0x0201: "\u8fdb\u6c22\u8fc7\u538b\u62a5\u8b66",
  0x0202: "\u8fdb\u6c22\u8fc7\u538b\u4fdd\u62a4",
  0x0203: "\u8fdb\u6c22\u6b20\u538b\u62a5\u8b66",
  0x0204: "\u8fdb\u6c22\u6b20\u538b\u4fdd\u62a4",
  0x0205: "\u8fdb\u6c22\u538b\u529b\u4f20\u611f\u5668\u6545\u969c",
  0x0301: "DCDC\u8f93\u51fa\u8fc7\u538b",
  0x0302: "DCDC\u8fc7\u6d41",
  0x0303: "DCDC\u53cd\u6d41\u4fdd\u62a4",
  0x0304: "DCDC\u8fc7\u6e29\u4fdd\u62a4",
  0x0305: "DCDC\u8f93\u5165\u6b20\u538b",
  0x0306: "DCDC\u8d85\u65f6/\u5185\u90e8\u903b\u8f91\u8d85\u65f6",
  0x03ff: "\u672a\u6620\u5c04\u7684DCDC\u5185\u90e8\u6545\u969c",
};

export const formatSystemErrorCode = (code: number): string => {
  const label = systemErrorCodeMap[code];
  const hexCode = `0x${code.toString(16).toUpperCase().padStart(4, "0")}`;
  if (label) return `${label} (${hexCode})`;
  return `\u672a\u77e5\u6545\u969c (${hexCode})`;
};

export const dcdcFaultCodeMap: Record<number, string> = {
  0x00: "\u65e0\u6545\u969c",
  0x01: "DCDC\u8f93\u51fa\u8fc7\u538b",
  0x02: "DCDC\u8fc7\u6d41",
  0x03: "DCDC\u53cd\u6d41\u4fdd\u62a4",
  0x04: "DCDC\u8fc7\u6e29\u4fdd\u62a4",
  0x05: "DCDC\u8f93\u5165\u6b20\u538b",
  0x06: "DCDC\u8d85\u65f6/\u5185\u90e8\u903b\u8f91\u8d85\u65f6",
};

export const formatDcdcFaultCode = (code: number): string => {
  const label = dcdcFaultCodeMap[code];
  const hexCode = `0x${code.toString(16).toUpperCase().padStart(2, "0")}`;
  if (label) return `${label} (${hexCode})`;
  return `\u672a\u77e5DCDC\u6545\u969c (${hexCode})`;
};
