<template>
  <div class="top-right">
    <!-- 左边盒子：串口控制按钮 -->
    <div class="top-right-left">
      <el-button type="primary" @click="connectToSerialPort">连接串口</el-button>
      <el-button type="danger" @click="cutPort">断开串口</el-button>
    </div>

    <!-- 右边盒子：日期时间显示 -->
    <div class="top-right-right">
      <div class="datetime-container">
        <div class="date">{{ currentDate }}</div>
        <div class="time">{{ currentTime }}</div>
      </div>
    </div>
  </div>
</template>

<script setup lang="ts">
import { ref, onMounted, onUnmounted, inject } from "vue";

// 定义串口功能接口
interface SerialPortInterface {
  connectToSerialPort: () => Promise<any>;
  sendData: (data: string) => void;
  cutPort: () => Promise<void>;
  port: any;
  reader: any;
  voltageData: any;
  updateVoltageData: (value: number) => void;
  stackVoltageData: any;
  updateStackVoltageData: (value: number) => void;
  stackTempData: any;
  updateStackTempData: (value: number) => void;
  envTempData: any;
  updateEnvTempData: (value: number) => void;
  powerData: any;
  updatePowerData: (value: number) => void;
  parseSerialResponse: (data: Uint8Array) => void;
}

// 从父组件注入串口功能
const serialPort = inject<SerialPortInterface | null>("serialPort", null);

// 定义时间日期状态
const currentDate = ref("");
const currentTime = ref("");
let timer: number | null = null;

// 更新时间日期函数
const updateDateTime = () => {
  const now = new Date();

  // 格式化日期：yyyy年MM月dd日 星期X
  const year = now.getFullYear();
  const month = String(now.getMonth() + 1).padStart(2, "0");
  const day = String(now.getDate()).padStart(2, "0");
  const weekDays = ["日", "一", "二", "三", "四", "五", "六"];
  const weekDay = weekDays[now.getDay()];
  currentDate.value = `${year}年${month}月${day}日 星期${weekDay}`;

  // 格式化时间：HH:mm:ss
  const hours = String(now.getHours()).padStart(2, "0");
  const minutes = String(now.getMinutes()).padStart(2, "0");
  const seconds = String(now.getSeconds()).padStart(2, "0");
  currentTime.value = `${hours}:${minutes}:${seconds}`;
};

// 串口控制方法
const connectToSerialPort = () => {
  if (serialPort && serialPort.connectToSerialPort) {
    serialPort.connectToSerialPort();
  }
};

const cutPort = () => {
  if (serialPort && serialPort.cutPort) {
    serialPort.cutPort();
  }
};

// 组件挂载时启动定时器
onMounted(() => {
  // 立即更新一次
  updateDateTime();
  // 每秒更新一次
  timer = window.setInterval(updateDateTime, 1000);
});

// 组件卸载时清除定时器
onUnmounted(() => {
  if (timer) {
    clearInterval(timer);
  }
});
</script>

<style lang="scss" scoped>
.top-right {
  grid-area: top-right;
  display: flex;
  justify-content: space-between !important;
  /* 强制两端对齐，覆盖父组件样式 */
  align-items: center;
  padding: 0 20px;
  height: 100%;
  color: inherit !important;
  /* 继承默认颜色，移除红色文本 */
  font-size: inherit !important;
  /* 继承默认字体大小 */
}

.top-right-left {
  display: flex;
  gap: 10px;
}

.top-right-right {
  display: flex;
  justify-content: flex-end;
}

.datetime-container {
  display: flex;
  align-items: baseline;
  justify-content: flex-end;
  font-family: "Arial", sans-serif;
  gap: 10px;
}

.date {
  font-size: 14px;
  color: #666;
  margin-bottom: 0;
}

.time {
  font-size: 20px;
  font-weight: bold;
  color: #333;
}
</style>
