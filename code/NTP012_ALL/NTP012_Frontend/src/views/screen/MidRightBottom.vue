<template>
  <div ref="chartRef" class="mid-right-bottom">
    <el-card class="half-height-card">
      <template #header>
        <div class="card-header">
          <span>故障报警</span>
        </div>
      </template>
      <div class="table-container">
        <el-table :data="alarmData.slice().reverse()" style="
            width: 100%;
            max-width: 100%;
            table-layout: fixed;
            font-size: 17px;
          " stripe border>
          <el-table-column prop="id" label="编号" width="80" align="center" />
          <el-table-column prop="content" label="报警内容" align="left" show-overflow-tooltip min-width="180" />
          <el-table-column prop="date" label="日期" width="290" align="center" />
        </el-table>
      </div>
    </el-card>
    <el-card class="half-height-card">
      <template #header>
        <div class="card-header">
          <span>设备控制</span>
        </div>
      </template>
      <div class="form-container">
        <el-form :model="controlForm" label-position="right" label-width="100px" :rules="formRules">
          <!-- 第一个盒子：目标电压、目标电流和风扇开度 -->
          <div class="control-box">
            <el-form-item label="目标电压" class="control-item" prop="targetVoltage">
              <el-input v-model="controlForm.targetVoltage" placeholder="目标电压:0-48V"
                @change="handleVoltageAndCurrentChange" @blur="handleVoltageAndCurrentChange" />
            </el-form-item>
            <el-form-item label="目标电流" class="control-item" prop="targetCurrent">
              <el-input v-model="controlForm.targetCurrent" placeholder="目标电流:0-20A"
                @change="handleVoltageAndCurrentChange" @blur="handleVoltageAndCurrentChange" />
            </el-form-item>
            <el-form-item label="风扇开度" class="control-item" prop="fanSpeed">
              <el-input v-model="controlForm.fanSpeed" placeholder="风扇开度:0-100%" @change="handleFanSpeedChange"
                @blur="handleFanSpeedChange" />
            </el-form-item>
          </div>

          <!-- 第二个盒子：进氢阀、排氢阀、开关机和重启 -->
          <div class="control-box">
            <!-- 氢阀容器 -->
            <div class="valve-container">
              <el-form-item label="进氢阀" class="control-item">
                <el-switch v-model="controlForm.hydrogenInletValve" active-color="#67C23A" inactive-color="#F56C6C"
                  active-text="开" inactive-text="关" @change="toggleHydrogenInletValve" style="font-size: 16px;" />
              </el-form-item>
              <el-form-item label="排氢阀" class="control-item">
                <el-switch v-model="controlForm.hydrogenOutletValve" active-color="#67C23A" inactive-color="#F56C6C"
                  active-text="开" inactive-text="关" @change="toggleHydrogenOutletValve" style="font-size: 16px;" />
              </el-form-item>
            </div>
            <!-- 按钮组 -->
            <div class="control-item button-group-container">
              <el-button type="success" plain @click="handlePowerOn" class="large-button">开机</el-button>
              <el-button type="danger" plain @click="handlePowerOff" class="large-button">关机</el-button>
              <el-button type="warning" plain @click="handleRestart" class="large-button restart-button">重启</el-button>
            </div>
          </div>
        </el-form>
      </div>
    </el-card>
  </div>
</template>

<script setup lang="ts">
import { ref, inject, watch } from "vue";
import { ElForm } from 'element-plus';
import type { Ref } from "vue";

// 定义deviceData的类型
interface DeviceDataItem {
  item: string;
  value: string;
  unit: string;
}

// 使用inject获取设备数据

// 定义serialPort的类型
interface SerialPortType {
  sendData?: (hexData: string) => Promise<void>;
  // 其他可能用到的属性和方法
}

// 使用inject获取父组件提供的串口功能
const serialPort = inject<SerialPortType>("serialPort");

// 使用inject获取设备数据
const deviceData = inject<Ref<DeviceDataItem[]>>("deviceData");

// 故障报警表格数据
const alarmData = ref([
  { id: 1, content: "电堆温度超出上限!", date: "2024-01-20 14:30:00" },
  { id: 2, content: "电瓶电流超出上限！", date: "2024-01-20 14:31:25" },
  { id: 3, content: "进氢压力过低！", date: "2024-01-20 14:32:10" },
  { id: 4, content: "出氢阀开度过大！", date: "2024-01-20 14:33:05" },
  { id: 5, content: "风扇转速异常！", date: "2024-01-20 14:34:00" },
  { id: 6, content: "冷却水流量不足！", date: "2024-01-20 14:35:15" },
  { id: 7, content: "系统压力异常！", date: "2024-01-20 14:36:20" },
  { id: 8, content: "电池电压过低！", date: "2024-01-20 14:37:30" },
  { id: 9, content: "氢浓度超标！", date: "2024-01-20 14:38:45" },
  { id: 10, content: "氧气供应不足！", date: "2024-01-20 14:39:50" },
  { id: 11, content: "控制器通讯故障！", date: "2024-01-20 14:40:30" },
  { id: 12, content: "传感器信号异常！", date: "2024-01-20 14:41:15" },
]);

// 控制表单数据
const controlForm = ref({
  targetVoltage: '',
  targetCurrent: '',
  hydrogenInletValve: false,
  hydrogenOutletValve: false,
  fanSpeed: '',
  devicePowered: false // 设备电源状态：false为关机，true为开机，默认关机状态
});

// 目标电压验证
const validateVoltage = (_rule: any, value: string, callback: any) => {
  if (!value) {
    return callback(new Error('请输入目标电压'));
  }
  const voltage = parseFloat(value);
  if (isNaN(voltage)) {
    return callback(new Error('请输入有效的数字'));
  }
  if (voltage < 0) {
    return callback(new Error('目标电压不能低于0V'));
  }
  if (voltage > 48) {
    return callback(new Error('目标电压不能超过48V'));
  }
  callback();
};

// 目标电流验证
const validateCurrent = (_rule: any, value: string, callback: any) => {
  if (!value) {
    return callback(new Error('请输入目标电流'));
  }
  const current = parseFloat(value);
  if (isNaN(current)) {
    return callback(new Error('请输入有效的数字'));
  }
  if (current < 0) {
    return callback(new Error('目标电流不能低于0A'));
  }
  if (current > 20) {
    return callback(new Error('目标电流不能超过20A'));
  }
  callback();
};

// 风扇开度验证
const validateFanSpeed = (_rule: any, value: string, callback: any) => {
  if (!value) {
    return callback(new Error('请输入风扇开度'));
  }
  const speed = parseFloat(value);
  if (isNaN(speed)) {
    return callback(new Error('请输入有效的数字'));
  }
  if (speed < 0 || speed > 100) {
    return callback(new Error('风扇开度必须在0-100之间'));
  }
  callback();
};

// 表单验证规则
const formRules = {
  targetVoltage: [
    { validator: validateVoltage, trigger: ['blur', 'change'] }
  ],
  targetCurrent: [
    { validator: validateCurrent, trigger: ['blur', 'change'] }
  ],
  fanSpeed: [
    { validator: validateFanSpeed, trigger: ['blur', 'change'] }
  ]
};

// 切换进氢阀状态
const toggleHydrogenInletValve = () => {
  // 根据阀门状态发送不同的固定十六进制数据
  const hydrogenInletCommand = controlForm.value.hydrogenInletValve
    ? "01 10 00 02 00 01 A0 09"  // 开
    : "01 10 00 02 00 00 61 C9"; // 关
  if (serialPort && serialPort.sendData) {
    serialPort.sendData(hydrogenInletCommand);
  }
};

// 切换排氢阀状态
const toggleHydrogenOutletValve = () => {
  // 根据阀门状态发送不同的固定十六进制数据
  const hydrogenOutletCommand = controlForm.value.hydrogenOutletValve
    ? "01 10 00 03 00 01 F1 C9"  // 开
    : "01 10 00 03 00 00 30 09"; // 关
  if (serialPort && serialPort.sendData) {
    serialPort.sendData(hydrogenOutletCommand);
  }
};

// 开机按钮点击事件 - 发送固定的十六进制数据
const handlePowerOn = () => {
  // 发送开机命令
  const powerCommand = "01 10 00 00 00 AA 40 76";
  if (serialPort && serialPort.sendData) {
    serialPort.sendData(powerCommand);
  }
  // 更新电源状态为开机
  controlForm.value.devicePowered = true;
};

// 关机按钮点击事件 - 发送固定的十六进制数据
const handlePowerOff = () => {
  // 发送关机命令
  const powerCommand = "01 10 00 00 00 55 00 36";
  if (serialPort && serialPort.sendData) {
    serialPort.sendData(powerCommand);
  }
  // 更新电源状态为关机
  controlForm.value.devicePowered = false;
};

// 重启按钮点击事件 - 发送固定的十六进制数据
const handleRestart = () => {
  const restartCommand = "01 10 00 00 00 66 40 23";
  if (serialPort && serialPort.sendData) {
    serialPort.sendData(restartCommand);
  }
};

// 监听deviceData变化，同步氢阀状态
watch(
  () => deviceData?.value?.[11]?.value,
  (newVal) => {
    if (newVal) {
      console.log('进气阀状态变化:', newVal);
      controlForm.value.hydrogenInletValve = newVal === "开";
    }
  },
  { immediate: true }
);

watch(
  () => deviceData?.value?.[12]?.value,
  (newVal) => {
    if (newVal) {
      console.log('排气阀状态变化:', newVal);
      controlForm.value.hydrogenOutletValve = newVal === "开";
    }
  },
  { immediate: true }
);

// CRC-16 MODBUS 校验算法
const calculateCRC16 = (data: Uint8Array): string => {
  let crc = 0xFFFF;
  for (let i = 0; i < data.length; i++) {
    const byte = data[i] ?? 0;
    crc ^= byte;
    for (let j = 0; j < 8; j++) {
      if ((crc & 0x0001) !== 0) {
        crc >>= 1;
        crc ^= 0xA001;
      } else {
        crc >>= 1;
      }
    }
  }
  // 将CRC转换为十六进制字符串，确保两位数
  const crcHex = crc.toString(16).padStart(4, '0');
  // MODBUS CRC是低字节在前，高字节在后
  return crcHex.slice(2, 4) + crcHex.slice(0, 2);
};

// 十六进制字符串转Uint8Array
const hexStringToUint8Array = (hexString: string): Uint8Array => {
  const hex = hexString.replace(/\s/g, '');
  const length = hex.length / 2;
  const result = new Uint8Array(length);
  for (let i = 0; i < length; i++) {
    result[i] = parseInt(hex.substr(i * 2, 2), 16);
  }
  return result;
};

// 防抖函数
const debounce = <T extends (...args: any[]) => any>(func: T, delay: number): ((...args: Parameters<T>) => void) => {
  let timeoutId: ReturnType<typeof setTimeout> | null = null;
  return (...args: Parameters<T>) => {
    if (timeoutId !== null) {
      clearTimeout(timeoutId);
    }
    timeoutId = setTimeout(() => {
      func(...args);
      timeoutId = null;
    }, delay);
  };
};

// 合并发送目标电压和目标电流
const handleVoltageAndCurrentChange = debounce(() => {
  // 输入检查：确保电压和电流都有值
  const voltage = parseFloat(controlForm.value.targetVoltage);
  const current = parseFloat(controlForm.value.targetCurrent);

  // 输入验证
  if (isNaN(voltage) || voltage < 0 || voltage > 48) {
    console.log('电压值无效：必须是0-48V之间的数字');
    return;
  }

  if (isNaN(current) || current < 0 || current > 20) {
    console.log('电流值无效：必须是0-20A之间的数字');
    return;
  }

  // 生成请求帧：01 10 00 05 [电流值] [电压值]
  // 注意：用户要求电流值在前，电压值在后
  const currentHex = Math.round(current).toString(16).padStart(2, '0');
  const voltageHex = Math.round(voltage).toString(16).padStart(2, '0');

  const dataString = `01 10 00 05 ${currentHex} ${voltageHex}`;
  const dataBuffer = hexStringToUint8Array(dataString);
  const crc = calculateCRC16(dataBuffer);

  // 将4位CRC值拆分为两个字节，中间添加空格
  const crcByte1 = crc.substr(0, 2);
  const crcByte2 = crc.substr(2, 2);

  const combinedCommand = `${dataString} ${crcByte1} ${crcByte2}`;

  // 检查serialPort状态并发送数据
  if (serialPort && serialPort.sendData) {
    serialPort.sendData(combinedCommand)
      .then(() => {
        console.log('发送成功:', combinedCommand);
      })
      .catch((error) => {
        console.log('发送失败:', error);
      });
  } else {
    console.log('serialPort或sendData方法不可用');
  }
}, 300);

// 风扇开度变化事件
const handleFanSpeedChange = debounce(() => {
  // 直接发送数据，不进行表单验证
  const fanSpeed = parseFloat(controlForm.value.fanSpeed);
  if (!isNaN(fanSpeed) && fanSpeed >= 0 && fanSpeed <= 100) {
    const hexValue = Math.round(fanSpeed).toString(16).padStart(4, '0');
    // 将4位十六进制值拆分为两个字节，中间添加空格
    const byte1 = hexValue.substr(0, 2);
    const byte2 = hexValue.substr(2, 2);
    const dataString = `01 10 00 04 ${byte1} ${byte2}`;
    const dataBuffer = hexStringToUint8Array(dataString);
    const crc = calculateCRC16(dataBuffer);
    // 将4位CRC值拆分为两个字节，中间添加空格
    const crcByte1 = crc.substr(0, 2);
    const crcByte2 = crc.substr(2, 2);
    const fanSpeedCommand = `${dataString} ${crcByte1} ${crcByte2}`;

    // 检查serialPort状态并发送数据
    if (serialPort && serialPort.sendData) {
      serialPort.sendData(fanSpeedCommand)
        .then(() => {
          console.log('发送成功:', fanSpeedCommand);
        })
        .catch((error) => {
          console.log('发送失败:', error);
        });
    } else {
      console.log('serialPort或sendData方法不可用');
    }
  }
}, 300);
</script>

<style lang="scss" scoped>
.mid-right-bottom {
  grid-area: mid-right-bottom;
  display: flex;
  flex-direction: column;
  height: 100%;
  width: 100%;
  overflow: hidden;
  /* 防止容器溢出 */
  box-sizing: border-box;
}

.half-height-card {
  width: 100%;
  flex: 1;
  margin: 0;
  overflow: hidden;
  box-sizing: border-box;
}

/* 确保设备控制卡片允许内容溢出并有足够高度 */
.half-height-card:nth-child(2) {
  overflow: visible;
  min-height: 300px;
}

.half-height-card .el-card__body {
  display: flex;
  flex-direction: column;
  height: calc(100% - 60px);
  /* 减去header高度 */
  padding: 10px;
  overflow: hidden;
}

/* 确保设备控制卡片的内容区域允许滚动 */
.half-height-card:nth-child(2) .el-card__body {
  overflow: visible;
  height: auto;
  min-height: 240px;
}

/* 移除可能导致内容被截断的样式 */
:deep(.el-card__body) {
  overflow: visible !important;
  display: flex;
  flex-direction: column;
}

/* 专门为故障报警卡片设置，确保表格可以正常滚动 */
.half-height-card:first-child :deep(.el-card__body) {
  overflow: hidden !important;
}

/* 设备控制卡片的内容区域允许自适应高度 */
.half-height-card:nth-child(2) :deep(.el-card__body) {
  overflow: visible !important;
  height: auto;
}

/* 表格容器 - 重点修复滚动问题 */
.table-container {
  flex: 1;
  overflow-y: auto !important;
  overflow-x: hidden !important;
  min-width: 0;
  max-width: 100%;
  box-sizing: border-box;
  height: 100%;
}

/* 表单容器 */
.form-container {
  flex: 1;
  overflow: hidden;
  /* 禁止滚动条 */
  box-sizing: border-box;
  padding-bottom: 10px;
}

/* 专门为故障报警卡片设置，确保表格可以滚动 */
.half-height-card:first-child .table-container {
  overflow-y: auto !important;
  overflow-x: hidden !important;
  max-height: calc(100vh - 300px);
}

/* 表单布局 */
:deep(.el-form) {
  display: flex;
  flex-direction: column;
  gap: 20px;
  padding: 10px 0;
  height: auto;
  min-height: 100%;
}

/* 控制盒子样式 */
.control-box {
  display: flex;
  flex-wrap: nowrap;
  align-items: center;
  height: auto;
  min-height: 60px;
  box-sizing: border-box;
}

/* 第二个盒子的特殊布局 */
.control-box:nth-child(2) {
  justify-content: flex-start;
  gap: 20px;
  /* 使用gap属性控制元素间距 */
}

/* 为第二个盒子中的控制项重置样式 */
.control-box:nth-child(2) .control-item {
  margin-left: 0 !important;
  /* 重置所有控制项的左边距 */
  margin-right: 0 !important;
  /* 重置所有控制项的右边距 */
  flex: 1;
  min-width: auto;
}

/* 为氢阀控制项设置合适的宽度 */
.control-box:nth-child(2) .control-item.el-form-item {
  flex: 0.8;
}

/* 为按钮组控制项设置合适的宽度 */
.control-box:nth-child(2) .control-item.button-group-container {
  flex: 1.4;
}

/* 氢阀容器样式 */
.valve-container {
  display: flex;
  align-items: center;
  gap: 10px;
  /* 氢阀之间的间距 */
  flex: 1.07;
}

/* 为氢阀容器中的控制项设置样式 */
.valve-container .control-item {
  margin-left: 0 !important;
  margin-right: 0 !important;
  flex: 1;
  min-width: auto;
}

/* 调整第二个盒子的整体布局 */
.control-box:nth-child(2) {
  justify-content: flex-start;
  gap: 15px;
  /* 氢阀容器与按钮组之间的间距 */
  padding-left: 1%;
}

/* 控制项基础样式 */
.control-item {
  margin-bottom: 0 !important;
  flex: 1;
  min-width: calc(25% - 3%);
  /* 调整最小宽度计算，避免元素过宽 */
  max-width: none;
  /* 移除最大宽度限制 */
  box-sizing: border-box;
}

/* 为第二个盒子中的按钮控制项单独设置样式 */
.control-box:nth-child(2) .control-item.button-container {
  max-width: 150px;
  /* 为按钮控制项设置合适的最大宽度 */
}

/* 直接调整两个按钮之间的间距 */
.control-box:nth-child(2) .control-item:nth-child(3) .large-button {
  margin-right: -10px;
  /* 减小关机按钮的右侧间距 */
}

.control-box:nth-child(2) .control-item:nth-child(4) .large-button {
  margin-left: -10px;
  /* 减小重启按钮的左侧间距 */
}

/* 第一个盒子间距设置 */
.control-box:first-child .control-item:nth-child(1) {
  margin-left: 1%;
  /* 减小左边距，让盒子离左边更近 */
}

.control-box:first-child .control-item:nth-child(2) {
  margin-left: 3%;
}

.control-box:first-child .control-item:nth-child(3) {
  margin-left: 3%;
}

/* 第二个盒子间距设置 */
.control-box:nth-child(2) .control-item:nth-child(1) {
  margin-left: 1%;
  /* 减小左边距，让盒子离左边更近 */
}

.control-box:nth-child(2) :deep(.el-form-item:nth-child(2)) {
  margin-left: 1.5% !important;
  /* 使用!important确保样式生效 */
  margin-right: 0;
}

.control-box:nth-child(2) .control-item:nth-child(3) {
  margin-left: 1.5% !important;
  /* 使用!important确保样式生效 */
  display: flex;
  align-items: center;
  padding-left: 0;
  padding-right: 0;
}

/* 直接调整氢阀表单元素的间距 */
.control-box:nth-child(2) .control-item.el-form-item {
  margin-right: -10px;
}

/* 为氢阀控件添加自定义间距 */
.control-box:nth-child(2) .control-item:nth-child(1) .el-switch {
  margin-right: -10px;
}

.control-box:nth-child(2) .control-item:nth-child(2) .el-switch {
  margin-right: -10px;
}

/* 按钮组容器样式 */
.button-group-container {
  display: flex;
  align-items: center;
  justify-content: flex-start;
  gap: 15px;
  /* 调整三个按钮之间的间距 */
  flex-wrap: nowrap;
}

/* 调整重启按钮的样式 */
.restart-button {
  margin-left: 0 !important;
}

/* 按钮容器样式 */
.button-container {
  display: flex;
  align-items: center;
}

/* 通用表单项样式 */
:deep(.el-form-item) {
  white-space: nowrap;
  box-sizing: border-box;
}

.large-button {
  font-size: 18px;
  padding: 12px 24px;
  min-width: 100px;
  height: auto;
}

/* 放大表格字体并确保内容不换行 */
:deep(.el-table) {
  font-size: 17px;
  line-height: 1.2;
}

/* 放大表格头部字体 */
:deep(.el-table__header-wrapper th) {
  font-size: 20px;
  font-weight: 600;
  height: 40px;
}

/* 确保表格内容不换行 */
:deep(.el-table__body-wrapper td) {
  white-space: nowrap;
  height: 45px;
  /* 增加行高以容纳更大的字体 */
}

/* 允许表格区域垂直滚动，禁止水平滚动 */
:deep(.el-table__body-wrapper) {
  overflow-y: auto !important;
  overflow-x: hidden !important;
  max-height: none !important;
}

/* 确保卡片内容区域不阻止表格滚动 */
:deep(.el-card__body) {
  overflow: hidden !important;
  display: flex;
  flex-direction: column;
}

/* 专门为故障报警卡片设置，确保表格可以正常滚动 */
.half-height-card:first-child :deep(.el-card__body) {
  overflow: hidden !important;
}

/* 禁止整个页面出现滚动条，但允许表格内部滚动 */
body {
  overflow: hidden;
}

/* 调整卡片头部字体大小 */
:deep(.card-header span) {
  font-size: 22px;
  font-weight: bold;
}

/* 放大表单标签字体 */
:deep(.el-form-item__label) {
  font-size: 18px;
  font-weight: 500;
}

/* 放大输入框字体 */
:deep(.el-input__inner) {
  font-size: 18px;
}

/* 放大开关控件字体 */
:deep(.el-switch__label) {
  font-size: 16px;
}
</style>
