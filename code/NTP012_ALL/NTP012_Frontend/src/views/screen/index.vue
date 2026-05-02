<template>
  <div class="screen-container">
    <TopLeft />
    <TopRight />
    <MidLeft />
    <MidCenterTop />
    <MidCenterBottom />
    <DiagnosticPanel />
    <MidRightBottom />
    <Bottom />
  </div>
</template>

<script setup lang="ts">
// 导入新创建的组件
import TopLeft from "./TopLeft.vue";
import TopRight from "./TopRight.vue";
import MidLeft from "./MidLeft.vue";
import MidCenterTop from "./MidCenterTop.vue";
import MidCenterBottom from "./MidCenterBottom.vue";
import DiagnosticPanel from "./DiagnosticPanel.vue";
import MidRightBottom from "./MidRightBottom.vue";
import Bottom from "./Bottom.vue";

// 导入Vue的reactive和provide函数
import { ref, provide } from "vue";
import { ElMessage } from "element-plus";

// 扩展全局Navigator接口，添加serial属性支持
interface SerialPort {
  readable: ReadableStream | null;
  writable: WritableStream | null;
  open(options: any): Promise<void>;
  close(): Promise<void>;
}

declare global {
  interface Navigator {
    serial: {
      requestPort(): Promise<SerialPort>;
      getPorts(): Promise<SerialPort[]>;
    };
  }
}

const port = ref<SerialPort | null>(null);
const ports = ref<SerialPort[]>([]);
const reader = ref<any>(null);

// 定义数据点类型
interface DataPoint {
  time: string;
  value: number;
}

// 系统电压数据，用于MidCenterTop图表显示
const voltageData = ref<DataPoint[]>([]);
// 电堆电压数据，用于MidCenterTop图表显示
const stackVoltageData = ref<DataPoint[]>([]);
// 电堆温度实时数据（用于图表显示）
const stackTempData = ref<DataPoint[]>([]);
// 环境温度实时数据（用于图表显示）
const envTempData = ref<DataPoint[]>([]);
// 功率数据，用于MidRightTop图表显示
const powerData = ref<DataPoint[]>([]);
// 数据的最大点数
const MAX_DATA_POINTS = 300;

// 设备数据表格
const deviceData = ref([
  { item: "系统运行状态", value: "--", unit: "--" },
  { item: "故障等级", value: "--", unit: "--" },
  { item: "系统输出功率", value: "--", unit: "W" },
  { item: "系统电压", value: "--", unit: "V" },
  { item: "系统电流", value: "--", unit: "A" },
  { item: "电堆电压", value: "--", unit: "V" },
  { item: "电堆电流", value: "--", unit: "A" },
  { item: "电堆温度", value: "--", unit: "℃" },
  { item: "供氢压力", value: "--", unit: "KPa" },
  { item: "风扇开度", value: "--", unit: "%" },
  { item: "鼓风机开度", value: "--", unit: "%" },
  { item: "进气阀状态", value: "--", unit: "--" },
  { item: "排气阀状态", value: "--", unit: "--" },
  { item: "故障码1-1", value: "--", unit: "--" },
  { item: "故障码1-2", value: "--", unit: "--" },
]);

// 数据缓冲区，用于处理分块接收的数据
const dataBuffer = ref(new Uint8Array(0));
// 读取间隔定时器
const readInterval = ref<any>(null);

// 诊断数据接口定义
interface DiagnosticData {
  diagVersion: number; // 诊断寄存器表版本
  currentStatus: number; // 当前旧SYSTEM_*状态
  lastStatus: number; // 上一次旧SYSTEM_*状态
  activeBugNumber: number; // 当前正在生效的错误码
  lastBugNumber: number; // 最近一次事件记录的错误码
  dcdcFaultCode: number; // DCDC当前故障码
  severity: number; // 最近一次诊断事件等级
  protectId: number; // 最近一次保护来源
  triggerCount: number; // 上电后诊断事件累计次数
  tickHigh: number; // 最近一次事件时间戳高16位
  tickLow: number; // 最近一次事件时间戳低16位
  pileVoltage: number; // 事件快照电堆输入电压 (/10 V)
  pileCurrent: number; // 事件快照电堆输入电流 (/10 A)
  dcVoltage: number; // 事件快照DCDC输出电压 (/10 V)
  dcCurrent: number; // 事件快照DCDC输出电流 (/10 A)
  pileTemp: number; // 事件快照电堆温度 (℃)
  dcTemp: number; // 事件快照DCDC温度 (℃)
  envTemp: number; // 事件快照环境温度 (℃)
  inH2Pressure: number; // 事件快照进氢压力 (/10 kPa)
  bottleH2Pressure: number; // 事件快照氢瓶压力 (/10 kPa)
  fanDutyPct: number; // 当前跟跑镜像风扇占空比 (%)
  valveStatusBits: number; // 阀门状态位 (bit0=进氢阀, bit1=排氢/吹扫阀)
  stateMachineState: number; // 新状态机跟跑状态
  stateMachineLastState: number; // 新状态机上一次跟跑状态
  legacyStatus: number; // 旧SYSTEM_*当前状态镜像
  legacyLastStatus: number; // 旧SYSTEM_*上一次状态镜像
  dcdcEnable: number; // DCDC运行阶段镜像 (0=未使能,1=使能)
  dcdcTargetVoltage: number; // DCDC目标输出电压 (/10 V)
  dcdcTargetCurrent: number; // DCDC目标限流值 (/10 A)
}

// 诊断数据响应
const diagData = ref<DiagnosticData>({
  diagVersion: 0,
  currentStatus: 0,
  lastStatus: 0,
  activeBugNumber: 0,
  lastBugNumber: 0,
  dcdcFaultCode: 0,
  severity: 0,
  protectId: 0,
  triggerCount: 0,
  tickHigh: 0,
  tickLow: 0,
  pileVoltage: 0,
  pileCurrent: 0,
  dcVoltage: 0,
  dcCurrent: 0,
  pileTemp: 0,
  dcTemp: 0,
  envTemp: 0,
  inH2Pressure: 0,
  bottleH2Pressure: 0,
  fanDutyPct: 0,
  valveStatusBits: 0,
  stateMachineState: 0,
  stateMachineLastState: 0,
  legacyStatus: 0,
  legacyLastStatus: 0,
  dcdcEnable: 0,
  dcdcTargetVoltage: 0,
  dcdcTargetCurrent: 0,
});

// 状态映射表
const stateMachineStateMap: Record<number, string> = {
  0: "自检",
  1: "待机",
  2: "启动",
  3: "运行",
  4: "告警",
  5: "停机",
  6: "故障停机",
  7: "测试",
};

const legacySystemStatusMap: Record<number, string> = {
  0: "待机",
  1: "自检中",
  2: "启动中",
  3: "运行中",
  4: "停机中",
  5: "已停机",
  11: "保护停机",
  12: "严重保护停机",
  15: "告警",
  17: "启动失败",
  100: "测试",
};

const protectIdMap: Record<number, string> = {
  0: "无保护来源",
  1: "电堆过压",
  2: "电堆欠压",
  3: "电堆过流",
  4: "电堆过温",
  5: "电堆低温",
  6: "进氢压力过高",
  7: "进氢压力过低",
  8: "氢瓶压力过低",
  9: "氢气泄漏",
  10: "DCDC过温",
  11: "环境过温",
  12: "环境低温",
  13: "DCDC故障",
  20: "自检电堆温度异常",
  21: "自检进氢压力异常",
  22: "自检氢瓶压力异常",
  23: "自检环境温度异常",
};

const severityMap: Record<number, string> = {
  0: "无事件",
  1: "告警",
  2: "保护",
};

const dcdcEnableMap: Record<number, string> = {
  0: "未使能",
  1: "使能",
};

// 十六进制请求帧: 01 04 00 00 00 0F CRC
// 从地址0开始读取15个寄存器 (0x0F = 15)
const requestFrame = new Uint8Array([
  0x01, 0x04, 0x00, 0x00, 0x00, 0x0f, 0xb0, 0x0e,
]);

// 诊断寄存器请求帧: 01 04 00 10 00 1D CRC
// 从地址0x0010开始读取29个寄存器 (0x1D = 29)
const diagRequestFrame = new Uint8Array([
  0x01, 0x04, 0x00, 0x10, 0x00, 0x1d, 0x31, 0xc6,
]);

// 请求切换标志，用于交替发送普通请求和诊断请求
let isDiagRequest = false;
// 连接串口函数
const connectToSerialPort = async () => {
  try {
    // 提示用户选择一个串口
    console.log("请求用户选择串口...");
    port.value = await navigator.serial.requestPort();
    console.log("用户选择了串口:", port.value);

    // 获取用户之前授予该网站访问权限的所有串口
    ports.value = await navigator.serial.getPorts();
    console.log("已授予访问权限的串口列表:", ports.value);

    // 配置串口参数
    const serialOptions = {
      baudRate: 9600,
      dataBits: 8,
      stopBits: 1,
      parity: "none",
      bufferSize: 256,
    };

    console.log("尝试打开串口，参数:", serialOptions);
    // 等待串口打开
    await port.value.open(serialOptions);

    // 等待串口完全初始化，添加轮询机制确保readable为true
    console.log("等待串口初始化...");
    const maxWaitTime = 5000; // 最大等待时间5秒
    const startTime = Date.now();
    const pollInterval = 200; // 每200ms检查一次

    while (!port.value.readable && Date.now() - startTime < maxWaitTime) {
      console.log(
        `等待串口可读，当前状态: ${port.value?.readable ?? "null"}，已等待 ${
          Date.now() - startTime
        }ms`,
      );
      await new Promise((resolve) => setTimeout(resolve, pollInterval));
    }

    // 检查是否超时
    if (!port.value.readable) {
      throw new Error(`串口初始化超时，${maxWaitTime}ms内未变为可读状态`);
    }

    // 检查串口状态
    console.log("串口打开成功!");
    console.log("串口readable属性:", port.value.readable);
    console.log("串口writable属性:", port.value.writable);

    ElMessage({
      message: "成功连接串口",
      type: "success",
    });

    // 启动持续的串口监听
    startSerialListening();

    // 启动500ms定时发送请求帧
    readInterval.value = setInterval(async () => {
      await sendRequestFrame();
    }, 500);

    return port.value; // 返回打开的串口对象
  } catch (error: any) {
    // 处理连接串口出错的情况
    console.error("连接串口错误:", error);
    ElMessage({
      message: `连接串口失败: ${error.message}`,
      type: "error",
    });
    throw error; // 重新抛出错误，让调用者知道连接失败
  }
};

// 发送请求帧并读取响应
const sendRequestFrame = async () => {
  if (!port.value || !port.value.writable) {
    console.log("发送失败: 串口未连接或不可写");
    return;
  }

  const writer = port.value.writable.getWriter();
  try {
    // 交替发送普通请求和诊断请求
    const frameToSend = isDiagRequest ? diagRequestFrame : requestFrame;
    await writer.write(frameToSend);
    console.log(isDiagRequest ? "诊断请求帧发送成功" : "请求帧发送成功");
    // 切换请求类型
    isDiagRequest = !isDiagRequest;
  } catch (error: any) {
    ElMessage.error(`数据发送失败: ${error.message}`);
    console.error("发送错误:", error);
  } finally {
    await writer.releaseLock();
  }
};

// 持续监听串口数据
const startSerialListening = async () => {
  console.log("\n=== 尝试启动串口监听 ===");

  // 添加重试机制，最多重试5次，每次间隔500ms
  let retryCount = 0;
  const maxRetries = 5;
  const retryDelay = 500;

  const checkAndStartListening = async () => {
    if (!port.value) {
      console.error("串口已断开连接或未初始化");
      return;
    }

    // 确保串口是打开的
    if (port.value.readable) {
      try {
        const newReader = port.value.readable.getReader();
        reader.value = newReader; // 保存reader引用到共享对象

        console.log("已创建reader，开始读取循环");

        // 持续读取循环
        const readLoop = async () => {
          try {
            while (true) {
              console.log("等待接收串口数据...");
              const { value, done } = await newReader.read();

              if (done) {
                console.log("读取器已关闭");
                break;
              }

              console.log("接收到串口数据，准备解析");
              // 解析响应数据
              parseSerialResponse(value);
            }
          } catch (error: any) {
            // 如果是串口关闭导致的错误，不显示错误信息
            if (error.name !== "AbortError") {
              console.error("持续读取错误:", error);
              ElMessage.error(`数据读取失败: ${error.message}`);
            } else {
              console.log("串口连接已关闭，停止读取循环");
            }
          } finally {
            console.log("释放reader锁");
            await newReader.releaseLock();
          }
        };

        // 启动读取循环
        readLoop();
      } catch (error: any) {
        console.error("创建reader失败:", error);
        ElMessage.error(`创建串口读取器失败: ${error.message}`);
      }
    } else {
      retryCount++;
      if (retryCount <= maxRetries) {
        console.log(`串口当前不可读，第${retryCount}次重试...`);
        setTimeout(checkAndStartListening, retryDelay);
      } else {
        console.error("达到最大重试次数，串口仍不可读");
        ElMessage.error("串口不可读，请检查串口连接状态");
      }
    }
  };

  // 启动检查和监听
  checkAndStartListening();
};

// CRC16校验函数 (MODBUS RTU模式)
const crc16 = (data: Uint8Array): number[] => {
  let crc = 0xffff;
  for (const byte of data) {
    crc ^= byte;
    for (let i = 0; i < 8; i++) {
      crc = crc & 0x0001 ? (crc >> 1) ^ 0xa001 : crc >> 1;
    }
  }
  return [crc & 0xff, crc >> 8]; // 返回低字节、高字节
};

// 解析串口响应数据
const parseSerialResponse = (data: Uint8Array) => {
  try {
    console.log("\n=== 开始解析串口数据 ===");
    console.log("原始输入数据:", data);
    console.log("输入数据类型:", typeof data);
    console.log("输入数据长度:", data?.length);

    // 验证响应基本格式
    if (!(data instanceof Uint8Array)) {
      console.log("无效的响应数据类型:", data);
      ElMessage.warning("无效的响应数据类型");
      return;
    }

    // 将新接收到的数据添加到缓冲区
    const newBuffer = new Uint8Array(dataBuffer.value.length + data.length);
    newBuffer.set(dataBuffer.value);
    newBuffer.set(data, dataBuffer.value.length);
    dataBuffer.value = newBuffer;

    console.log("添加到缓冲区后的数据:", dataBuffer.value);
    console.log("当前缓冲区长度:", dataBuffer.value.length);
    console.log(
      "当前缓冲区十六进制:",
      Array.from(dataBuffer.value)
        .map((b) => b.toString(16).padStart(2, "0"))
        .join(" "),
    );

    // 检查缓冲区中是否有完整的MODBUS RTU帧
    // MODBUS RTU帧格式: [设备地址(1)][功能码(1)][数据长度(1)][数据(n)][CRC(2)]
    while (dataBuffer.value.length >= 5) {
      try {
        // 帧同步：寻找有效的帧起始位置 (设备地址0x01 + 功能码0x04)
        let frameStart = -1;
        for (let i = 0; i < dataBuffer.value.length - 1; i++) {
          if (
            dataBuffer.value[i] === 0x01 &&
            dataBuffer.value[i + 1] === 0x04
          ) {
            frameStart = i;
            break;
          }
        }

        // 如果找不到有效的帧起始位置，清空缓冲区
        if (frameStart === -1) {
          console.log("未找到有效的帧起始位置，清空缓冲区");
          dataBuffer.value = new Uint8Array(0);
          break;
        }

        // 如果帧起始位置不是0，移除前面的无效数据
        if (frameStart > 0) {
          console.log(`移除${frameStart}字节的无效前置数据`);
          dataBuffer.value = dataBuffer.value.slice(frameStart);
          continue; // 重新开始循环，使用新的缓冲区
        }

        // 尝试解析缓冲区中的数据
        const deviceAddress = dataBuffer.value[frameStart] || 0;
        const functionCode = dataBuffer.value[frameStart + 1] || 0;
        const dataLength = dataBuffer.value[frameStart + 2] || 0;

        // 计算完整帧的预期长度
        const expectedFrameLength = 3 + dataLength + 2; // 设备地址(1) + 功能码(1) + 数据长度(1) + 数据(n) + CRC(2)

        // 检查数据长度是否合理，避免过大的预期帧长度
        if (dataLength > 100) {
          console.log("数据长度异常，跳过该帧");
          dataBuffer.value = dataBuffer.value.slice(1); // 移除错误的起始位
          continue;
        }

        console.log("尝试解析帧:");
        console.log("  设备地址:", deviceAddress);
        console.log("  功能码:", functionCode);
        console.log("  数据长度:", dataLength);
        console.log("  预期帧长度:", expectedFrameLength);
        console.log("  当前缓冲区长度:", dataBuffer.value.length);

        // 如果缓冲区长度小于预期的完整帧长度，等待更多数据
        if (dataBuffer.value.length < expectedFrameLength) {
          console.log("缓冲区数据不足，等待更多数据...");
          break; // 使用break而不是return，允许后续数据继续解析
        }

        // 提取完整的帧
        const frame = dataBuffer.value.slice(
          frameStart,
          frameStart + expectedFrameLength,
        );

        // 从缓冲区中移除已处理的帧
        dataBuffer.value = dataBuffer.value.slice(
          frameStart + expectedFrameLength,
        );

        console.log("提取到完整帧:", frame);
        console.log(
          "帧十六进制:",
          Array.from(frame)
            .map((b) => b.toString(16).padStart(2, "0"))
            .join(" "),
        );
        console.log("剩余缓冲区数据:", dataBuffer.value.length, "字节");

        // 验证设备地址和功能码
        if (deviceAddress !== 0x01) {
          console.log(
            `设备地址不匹配: 预期0x01，实际0x${deviceAddress.toString(16)}`,
          );
        }
        if (functionCode !== 0x04) {
          console.log(
            `功能码不匹配: 预期0x04，实际0x${functionCode.toString(16)}`,
          );
        }
        if (deviceAddress !== 0x01 || functionCode !== 0x04) {
          ElMessage.warning(
            `响应设备地址或功能码不匹配: 预期地址0x01功能码0x04，实际地址0x${deviceAddress.toString(
              16,
            )}功能码0x${functionCode.toString(16)}`,
          );
          continue; // 继续处理缓冲区中的下一帧
        }

        // 验证CRC
        const receivedCrc = [frame[frame.length - 2], frame[frame.length - 1]];
        const calculatedCrc = crc16(frame.slice(0, frame.length - 2));
        console.log("CRC验证:");
        console.log("  接收的CRC:", receivedCrc);
        console.log("  计算的CRC:", calculatedCrc);

        if (
          receivedCrc[0] !== calculatedCrc[0] ||
          receivedCrc[1] !== calculatedCrc[1]
        ) {
          ElMessage.warning("响应CRC校验失败");
          continue; // 继续处理下一帧
        }

        // 解析数据 - 根据数据长度区分普通响应和诊断响应
        if (dataLength === 30 && frame) {
          // 15个寄存器 × 2字节 = 30字节 - 普通数据响应
          let index = 3; // 数据开始位置
          try {
            // 1. 系统运行状态: 0: 初始化；1: 待机；2: 运行；3: 故障
            const systemState =
              ((frame[index] || 0) << 8) | (frame[index + 1] || 0);
            const stateMap = { 0: "初始化", 1: "待机", 2: "运行", 3: "故障" };
            const systemStateStr =
              stateMap[systemState as keyof typeof stateMap] ||
              `未知(${systemState})`;
            console.log("  系统状态:", systemStateStr);

            // 2. 故障等级: 0: 无故障；1: 告警；2: 故障
            const faultLevel =
              ((frame[index + 2] || 0) << 8) | (frame[index + 3] || 0);
            const levelMap = { 0: "无故障", 1: "告警", 2: "故障" };
            const faultLevelStr =
              levelMap[faultLevel as keyof typeof levelMap] ||
              `未知(${faultLevel})`;
            console.log("  故障等级:", faultLevelStr);

            // 3. 系统输出功率: 单位1W，范围0~3500W
            const powerValue =
              ((frame[index + 4] || 0) << 8) | (frame[index + 5] || 0);
            console.log("  系统输出功率:", powerValue, "W");
            updatePowerData(powerValue);

            // 4. 系统电压: 单位0.1V，范围0~999.9V
            const voltageValue =
              (((frame[index + 6] || 0) << 8) | (frame[index + 7] || 0)) / 10;
            console.log("  系统电压:", voltageValue, "V");
            updateVoltageData(voltageValue);

            // 5. 系统电流: 单位0.1A，范围0~99.9A
            const currentValue =
              (((frame[index + 8] || 0) << 8) | (frame[index + 9] || 0)) / 10;
            console.log("  系统电流:", currentValue, "A");

            // 6. 电堆电压: 单位0.1V，范围0~999.9V
            const stackVoltageValue =
              (((frame[index + 10] || 0) << 8) | (frame[index + 11] || 0)) / 10;
            console.log("  电堆电压:", stackVoltageValue, "V");
            updateStackVoltageData(stackVoltageValue);

            // 7. 电堆电流: 单位0.1A，范围0~99.9A
            const stackCurrentValue =
              (((frame[index + 12] || 0) << 8) | (frame[index + 13] || 0)) / 10;
            console.log("  电堆电流:", stackCurrentValue, "A");

            // 8. 电堆温度: 单位1℃，范围-20~200℃
            const stackTempValue =
              ((frame[index + 14] || 0) << 8) | (frame[index + 15] || 0);
            console.log("  电堆温度:", stackTempValue, "℃");
            updateStackTempData(stackTempValue);

            // 9. 供氢压力: 单位1kPa，范围0~100kPa
            const hydrogenPressureValue =
              ((frame[index + 16] || 0) << 8) | (frame[index + 17] || 0);
            console.log("  供氢压力:", hydrogenPressureValue, "kPa");

            // 10. 风扇开度: 单位1%，范围0~100%
            const fanSpeedValue =
              ((frame[index + 18] || 0) << 8) | (frame[index + 19] || 0);
            console.log("  风扇开度:", fanSpeedValue, "%");

            // 11. 鼓风机开度: 单位1%，范围0~100%
            const blowerSpeedValue =
              ((frame[index + 20] || 0) << 8) | (frame[index + 21] || 0);
            console.log("  鼓风机开度:", blowerSpeedValue, "%");

            // 12. 进气阀状态: 0:关，1:开
            const intakeValveState =
              ((frame[index + 22] || 0) << 8) | (frame[index + 23] || 0);
            const valveStateMap = { 0: "关", 1: "开" };
            const intakeValveStateStr =
              valveStateMap[intakeValveState as keyof typeof valveStateMap] ||
              `未知(${intakeValveState})`;
            console.log("  进气阀状态:", intakeValveStateStr);

            // 13. 排气阀状态: 0:关，1:开
            const exhaustValveState =
              ((frame[index + 24] || 0) << 8) | (frame[index + 25] || 0);
            const exhaustValveStateStr =
              valveStateMap[exhaustValveState as keyof typeof valveStateMap] ||
              `未知(${exhaustValveState})`;
            console.log("  排气阀状态:", exhaustValveStateStr);

            // 14. 故障码1-1: 无定义
            const faultCode1_1 =
              ((frame[index + 26] || 0) << 8) | (frame[index + 27] || 0);
            console.log("  故障码1-1:", faultCode1_1);

            // 15. 故障码1-2: 无定义
            const faultCode1_2 =
              ((frame[index + 28] || 0) << 8) | (frame[index + 29] || 0);
            console.log("  故障码1-2:", faultCode1_2);

            // 更新设备数据表格
            deviceData.value = [
              { item: "系统运行状态", value: systemStateStr, unit: "--" },
              { item: "故障等级", value: faultLevelStr, unit: "--" },
              { item: "系统输出功率", value: powerValue.toString(), unit: "W" },
              { item: "系统电压", value: voltageValue.toFixed(1), unit: "V" },
              { item: "系统电流", value: currentValue.toFixed(1), unit: "A" },
              {
                item: "电堆电压",
                value: stackVoltageValue.toFixed(1),
                unit: "V",
              },
              {
                item: "电堆电流",
                value: stackCurrentValue.toFixed(1),
                unit: "A",
              },
              { item: "电堆温度", value: stackTempValue.toString(), unit: "℃" },
              {
                item: "供氢压力",
                value: hydrogenPressureValue.toString(),
                unit: "KPa",
              },
              { item: "风扇开度", value: fanSpeedValue.toString(), unit: "%" },
              {
                item: "鼓风机开度",
                value: blowerSpeedValue.toString(),
                unit: "%",
              },
              { item: "进气阀状态", value: intakeValveStateStr, unit: "--" },
              { item: "排气阀状态", value: exhaustValveStateStr, unit: "--" },
              { item: "故障码1-1", value: faultCode1_1.toString(), unit: "--" },
              { item: "故障码1-2", value: faultCode1_2.toString(), unit: "--" },
            ];

            console.log("普通数据解析完成!");
          } catch (dataParseError: any) {
            console.error("普通数据项解析错误:", dataParseError);
            ElMessage.warning("部分普通数据项解析失败");
          }
        } else if (dataLength === 58 && frame) {
          // 29个寄存器 × 2字节 = 58字节 - 诊断数据响应
          let index = 3; // 数据开始位置
          try {
            console.log("\n=== 开始解析诊断数据 ===");

            // 辅助函数：读取无符号16位寄存器（大端）
            const readUint16 = (offset: number): number => {
              return (
                ((frame[index + offset] || 0) << 8) |
                (frame[index + offset + 1] || 0)
              );
            };

            // 辅助函数：读取有符号16位寄存器（大端）
            const readInt16 = (offset: number): number => {
              const raw = readUint16(offset);
              return raw >= 0x8000 ? raw - 0x10000 : raw;
            };

            // 诊断寄存器解析
            diagData.value = {
              diagVersion: readUint16(0), // 0x0010
              currentStatus: readUint16(2), // 0x0011
              lastStatus: readUint16(4), // 0x0012
              activeBugNumber: readUint16(6), // 0x0013
              lastBugNumber: readUint16(8), // 0x0014
              dcdcFaultCode: readUint16(10), // 0x0015
              severity: readUint16(12), // 0x0016
              protectId: readUint16(14), // 0x0017
              triggerCount: readUint16(16), // 0x0018
              tickHigh: readUint16(18), // 0x0019
              tickLow: readUint16(20), // 0x001A
              pileVoltage: readUint16(22), // 0x001B
              pileCurrent: readUint16(24), // 0x001C
              dcVoltage: readUint16(26), // 0x001D
              dcCurrent: readUint16(28), // 0x001E
              pileTemp: readInt16(30), // 0x001F
              dcTemp: readInt16(32), // 0x0020
              envTemp: readInt16(34), // 0x0021
              inH2Pressure: readUint16(36), // 0x0022
              bottleH2Pressure: readUint16(38), // 0x0023
              fanDutyPct: readUint16(40), // 0x0024
              valveStatusBits: readUint16(42), // 0x0025
              stateMachineState: readUint16(44), // 0x0026
              stateMachineLastState: readUint16(46), // 0x0027
              legacyStatus: readUint16(48), // 0x0028
              legacyLastStatus: readUint16(50), // 0x0029
              dcdcEnable: readUint16(52), // 0x002A
              dcdcTargetVoltage: readUint16(54), // 0x002B
              dcdcTargetCurrent: readUint16(56), // 0x002C
            };

            console.log("诊断数据解析完成:", diagData.value);
          } catch (diagParseError: any) {
            console.error("诊断数据项解析错误:", diagParseError);
            ElMessage.warning("部分诊断数据项解析失败");
          }
        } else {
          console.log(
            `数据长度${dataLength}字节，不是预期的30或58字节，跳过解析`,
          );
        }
      } catch (frameError: any) {
        console.error("解析单帧数据时出错:", frameError);
        // 移除错误的起始位，继续解析
        dataBuffer.value = dataBuffer.value.slice(1);
      }

      console.log("缓冲区处理完成");
    }
  } catch (error: any) {
    console.error("严重解析错误:", error);
    ElMessage.error("数据解析失败，已重置缓冲区");
    // 清空缓冲区，防止错误数据累积
    dataBuffer.value = new Uint8Array(0);
  }
};

// 解析十六进制字符串为字节数组
function parseHexString(str: string): number[] {
  return str
    .trim()
    .split(/\s+/)
    .filter((part) => part.length > 0)
    .map((part) => {
      const normalized = part.length === 1 ? "0" + part : part;
      return parseInt(normalized, 16);
    });
}

// 发送数据函数
const sendData = async (hexData: string) => {
  if (port.value && port.value.writable) {
    try {
      const writer = port.value.writable.getWriter();
      const dataBytes = parseHexString(hexData);
      await writer.write(new Uint8Array(dataBytes));
      await writer.close();
      ElMessage({
        message: `成功发送数据: ${hexData}`,
        type: "success",
      });
    } catch (error: any) {
      console.log("Error sending data:", error);
      ElMessage({
        message: "发送数据失败",
        type: "error",
      });
    }
  } else {
    ElMessage({
      message: "串口未连接或不可写",
      type: "warning",
    });
  }
};

// 断开接口
const cutPort = async () => {
  if (port.value) {
    try {
      // 清除定时发送请求帧的定时器
      if (readInterval.value) {
        clearInterval(readInterval.value);
        readInterval.value = null;
        console.log("Read interval cleared");
      }

      // 先中断所有读取操作，确保reader正确释放
      if (reader.value) {
        try {
          // 取消读取器操作
          await reader.value.cancel();
          console.log("Reader cancelled successfully");
        } catch (cancelError: any) {
          console.error("Error cancelling reader:", cancelError);
        }

        // 确保释放reader锁
        try {
          await reader.value.releaseLock();
          console.log("Reader lock released");
        } catch (releaseError: any) {
          console.error("Error releasing reader lock:", releaseError);
        }

        // 等待读取器锁完全释放
        await new Promise((resolve) => setTimeout(resolve, 300));
        reader.value = null;
      }

      // 强制关闭所有可能存在的reader实例
      if (port.value.readable) {
        try {
          const tempReader = port.value.readable.getReader();
          try {
            await tempReader.cancel();
            console.log("Temporary reader cancelled");
          } catch (cancelError: any) {
            console.error("Error cancelling temporary reader:", cancelError);
          }
          await tempReader.releaseLock();
          console.log("Force released any remaining reader locks");
        } catch (forceReleaseError: any) {
          console.error(
            "Error force releasing reader locks:",
            forceReleaseError,
          );
        }
      }

      // 清理可写流的writer实例
      if (port.value.writable) {
        try {
          const tempWriter = port.value.writable.getWriter();
          await tempWriter.releaseLock();
          console.log("Writable stream lock released");
        } catch (writerError: any) {
          console.error("Error releasing writer lock:", writerError);
        }
      }

      // 关闭串口
      await port.value.close();
      console.log("Port closed successfully");
      port.value = null;

      ElMessage({
        message: "已成功断开串口连接",
        type: "success",
      });
    } catch (error: any) {
      console.error("Error closing port:", error);
      ElMessage.error(`断开串口失败: ${error.message}`);

      // 即使出现错误，也要尝试清理资源
      try {
        // 确保reader被释放
        if (reader.value) {
          try {
            await reader.value.releaseLock();
          } catch (e: any) {
            console.error("Error releasing reader lock during cleanup:", e);
          }
          reader.value = null;
        }

        // 确保端口引用被清空
        if (port.value) {
          port.value = null;
        }
      } catch (cleanupError: any) {
        console.error("Error during cleanup:", cleanupError);
      }
    }
  } else {
    ElMessage({
      message: "请先连接串口",
      type: "warning",
    });
  }
};

// 更新系统电压数据
const updateVoltageData = (voltageValue: number) => {
  // 获取当前时间，格式化为HH:MM:SS
  const now = new Date();
  const timeStr = now.toTimeString().slice(0, 8);

  // 限制数据点数量，保持图表简洁
  if (voltageData.value.length >= MAX_DATA_POINTS) {
    voltageData.value.shift(); // 移除最旧的数据点
  }

  // 添加新的数据点
  voltageData.value.push({
    time: timeStr,
    value: voltageValue,
  });
};

// 更新电堆温度数据
const updateStackTempData = (value: number) => {
  // 获取当前时间，格式化为HH:MM:SS
  const now = new Date();
  const timeStr = now.toTimeString().slice(0, 8);

  // 限制数据点数量，保持图表简洁
  if (stackTempData.value.length >= MAX_DATA_POINTS) {
    stackTempData.value.shift(); // 移除最旧的数据点
  }

  // 添加新的数据点
  stackTempData.value.push({
    time: timeStr,
    value: value,
  });
};

// 更新环境温度数据
const updateEnvTempData = (value: number) => {
  // 获取当前时间，格式化为HH:MM:SS
  const now = new Date();
  const timeStr = now.toTimeString().slice(0, 8);

  // 限制数据点数量，保持图表简洁
  if (envTempData.value.length >= MAX_DATA_POINTS) {
    envTempData.value.shift(); // 移除最旧的数据点
  }

  // 添加新的数据点
  envTempData.value.push({
    time: timeStr,
    value: value,
  });
};

// 更新功率数据
const updatePowerData = (value: number) => {
  // 获取当前时间，格式化为HH:MM:SS
  const now = new Date();
  const timeStr = now.toTimeString().slice(0, 8);

  // 限制数据点数量，保持图表简洁
  if (powerData.value.length >= MAX_DATA_POINTS) {
    powerData.value.shift(); // 移除最旧的数据点
  }

  // 添加新的数据点
  powerData.value.push({
    time: timeStr,
    value: value,
  });
};

// 更新电堆电压数据
const updateStackVoltageData = (value: number) => {
  // 获取当前时间，格式化为HH:MM:SS
  const now = new Date();
  const timeStr = now.toTimeString().slice(0, 8);

  // 限制数据点数量，保持图表简洁
  if (stackVoltageData.value.length >= MAX_DATA_POINTS) {
    stackVoltageData.value.shift(); // 移除最旧的数据点
  }

  // 添加新的数据点
  stackVoltageData.value.push({
    time: timeStr,
    value: value,
  });
};

// 使用provide将串口功能和状态提供给子组件
provide("serialPort", {
  connectToSerialPort,
  sendData,
  cutPort,
  port,
  reader,
  voltageData,
  updateVoltageData,
  // 共享电堆电压数据和更新方法
  stackVoltageData,
  updateStackVoltageData,
  // 共享温度数据和更新方法
  stackTempData,
  updateStackTempData,
  envTempData,
  updateEnvTempData,
  // 共享功率数据和更新方法
  powerData,
  updatePowerData,
  // 提供设备数据和更新方法
  deviceData,
  parseSerialResponse,
  // 诊断数据
  diagData,
  // 状态映射表
  stateMachineStateMap,
  legacySystemStatusMap,
  protectIdMap,
  severityMap,
  dcdcEnableMap,
});

// 诊断面板单独 inject 这些映射表，这里同步 provide，避免显示成“未知(0)”。
provide("stateMachineStateMap", stateMachineStateMap);
provide("legacySystemStatusMap", legacySystemStatusMap);
provide("protectIdMap", protectIdMap);
provide("severityMap", severityMap);
provide("dcdcEnableMap", dcdcEnableMap);
</script>

<style scoped lang="scss">
/* 全局样式控制 */
:deep(body),
:deep(html) {
  margin: 0;
  padding: 0;
  overflow-x: hidden;
  /* 禁用水平滚动 */
  width: 100%;
  height: 100%;
}

.screen-container {
  display: grid;
  grid-template-columns: 600px 1.2fr 0.8fr;
  grid-template-rows: 80px 0.9fr 0.9fr 100px;
  grid-template-areas:
    "top-left top-right top-right"
    "mid-left mid-center-top mid-right-top"
    "mid-left mid-center-bottom mid-right-bottom"
    "mid-left bottom bottom";
  gap: 5px;
  height: 100vh;
  padding: 10px;
  box-sizing: border-box;
  background-color: #fff;
  overflow: hidden;
  /* 防止容器本身溢出 */
  max-width: 100vw;
  /* 限制最大宽度 */
}

.screen-container > div {
  border: 2px solid red;
  display: flex;
  justify-content: center;
  align-items: center;
  font-size: 24px;
  color: red;
  overflow: hidden;
  /* 防止所有网格项溢出 */
  box-sizing: border-box;
}

.top-left {
  grid-area: top-left;
}

.top-right {
  grid-area: top-right;
}

.mid-left {
  grid-area: mid-left;
}

.mid-center-top {
  grid-area: mid-center-top;
}

.mid-center-bottom {
  grid-area: mid-center-bottom;
}

.mid-right-top {
  grid-area: mid-right-top;
}

.mid-right-bottom {
  grid-area: mid-right-bottom;
  overflow: hidden;
  /* 关键：防止网格项溢出 */
  box-sizing: border-box;
}

.bottom {
  grid-area: bottom;
}
</style>
