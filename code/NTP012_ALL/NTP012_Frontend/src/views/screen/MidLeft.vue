<template>
  <div ref="chartRef" class="mid-left">
    <!-- 第一个盒子 -->
    <div class="mid-left-box box-1">
      <el-card>
        <template #header>
          <div class="card-header">
            <span>设备数据值显示</span>
          </div>
        </template>
        <div class="el-table">
          <el-table :data="deviceData" stripe>
            <el-table-column prop="item" label="参数名称" />
            <el-table-column prop="value" label="数值" />
            <el-table-column prop="unit" label="单位" />
          </el-table>
        </div>
      </el-card>
    </div>

    <!-- 第二个盒子 -->
    <div class="mid-left-box box-2">
      <div ref="tempChartRef" class="temp-chart"></div>
    </div>
  </div>
</template>

<script setup lang="ts">// 导入Vue的响应式函数
import { ref, inject, onMounted, onUnmounted, watch } from "vue";
import * as echarts from "echarts";

// 定义串口功能接口
interface SerialPortInterface {
  connectToSerialPort: () => Promise<any>;
  sendData: (data: string) => void;
  cutPort: () => Promise<void>;
  port: any;
  reader: any;
  voltageData: any;
  updateVoltageData: (value: number) => void;
  // 共享电堆电压数据和更新方法
  stackVoltageData: any;
  updateStackVoltageData: (value: number) => void;
  // 共享温度数据和更新方法
  stackTempData: any;
  updateStackTempData: (value: number) => void;
  envTempData: any;
  updateEnvTempData: (value: number) => void;
  // 共享功率数据和更新方法
  powerData: any;
  updatePowerData: (value: number) => void;
  // 提供设备数据和更新方法
  deviceData: any;
  parseSerialResponse: (data: Uint8Array) => void;
}

// 从父组件注入串口功能
const serialPort = inject<SerialPortInterface | null>("serialPort", null);

// 温度曲线相关
// 获取 DOM 元素的引用（用于初始化温度图表）
const tempChartRef = ref<HTMLElement | null>(null);
// 存储温度图表 ECharts 实例
let tempChartInstance: echarts.ECharts | null = null;

// 从父组件注入设备数据
const deviceData = serialPort?.deviceData;

// 初始化温度图表的方法
const initTempChart = () => {
  if (tempChartRef.value) {
    // 初始化 echarts 实例
    tempChartInstance = echarts.init(tempChartRef.value);

    // 配置项
    const option = {
      title: {
        text: "温度实时曲线",
      },
      grid: {
        left: "3%",
        right: "4%",
        bottom: "15%", // 增加底部边距以容纳dataZoom滑块
        containLabel: true,
      },
      tooltip: {
        trigger: "axis",
        axisPointer: {
          type: "cross",
          label: {
            backgroundColor: "#6a7985",
          },
        },
        formatter: function (params: any) {
          let result = params[0].name + "<br/>";
          params.forEach((param: any) => {
            result +=
              param.marker + param.seriesName + ": " + param.value + "℃<br/>";
          });
          return result;
        },
      },
      legend: {
        data: ["电堆温度"],
      },
      toolbox: {
        feature: {
          saveAsImage: {},
        },
      },
      // 添加dataZoom组件以支持拖拽查看历史记录
      dataZoom: [
        {
          type: "inside", // 内置型dataZoom，支持鼠标滚轮缩放和拖拽
          xAxisIndex: [0], // 控制x轴
          start: 67, // 初始显示最近1/3的数据（约100个点）
          end: 100, // 初始显示数据的结束位置（百分比）
          zoomOnMouseWheel: true, // 鼠标滚轮缩放
          moveOnMouseMove: true, // 鼠标拖拽平移
          preventDefaultMouseMove: false // 不阻止默认鼠标移动事件
        },
        {
          type: "slider", // 滑动条型dataZoom
          xAxisIndex: [0], // 控制x轴
          start: 67, // 初始显示最近1/3的数据（约100个点）
          end: 100, // 初始显示数据的结束位置（百分比）
          height: 15, // 滑块高度
          bottom: 5, // 滑块位置
          backgroundColor: "rgba(0,0,0,0.1)", // 背景色
          fillerColor: "rgba(135,206,250,0.4)", // 填充色
          borderColor: "rgba(135,206,250,0.8)", // 边框色
          handleIcon: "M10.7,11.9v-1.3H9.3v1.3c-4.9,0.3-8.8,4.4-8.8,9.4c0,5,3.9,9.1,8.8,9.4v1.3h1.3v-1.3c4.9-0.3,8.8-4.4,8.8-9.4C19.5,16.3,15.6,12.2,10.7,11.9z M13.3,24.4H6.7V23h6.6V24.4z M13.3,19.6H6.7v-1.4h6.6V19.6z",
          handleSize: 10, // 手柄大小
          handleStyle: {
            color: "rgba(135,206,250,0.8)", // 手柄颜色
            shadowBlur: 3, // 阴影模糊
            shadowColor: "rgba(0,0,0,0.6)", // 阴影颜色
            shadowOffsetX: 2, // 阴影X偏移
            shadowOffsetY: 2 // 阴影Y偏移
          }
        }
      ],
      xAxis: [
        {
          type: "category",
          boundaryGap: false,
          data: [],
        },
      ],
      yAxis: [
        {
          type: "value",
          name: "温度(℃)",
          // 初始化时不设置固定范围，由updateChart动态计算
        },
      ],
      series: [
        {
          name: "电堆温度",
          type: "line",
          stack: "Total",
          areaStyle: {},
          emphasis: {
            focus: "series",
          },
          data: [],
          lineStyle: {
            color: "#FF6384",
            width: 2,
          },
          itemStyle: {
            color: "#FF6384",
            radius: 3,
          },
          smooth: true,
          animation: false,
        },
      ],
    };

    // 使用配置项渲染图表
    tempChartInstance.setOption(option);
  }
};

// 更新温度图表数据和动态Y轴范围
const updateTempChart = () => {
  if (!tempChartInstance || !serialPort) {
    return;
  }

  // 定义数据点类型
  interface DataPoint {
    time: string;
    value: number;
  }

  // 从stackTempData中提取时间和值
  const timeData = serialPort.stackTempData?.value?.map((item: DataPoint) => item.time) || [];
  const stackTempValues = serialPort.stackTempData?.value?.map((item: DataPoint) => item.value) || [];

  // 计算温度数据的最小值和最大值，用于动态调整Y轴范围
  const maxTemp = Math.max(...stackTempValues, 0);
  const minTemp = Math.min(...stackTempValues, 0);

  // 动态调整Y轴范围：下限为最小值-2，上限为最大值+4，确保能显示负数
  const yAxisMin = minTemp - 2;
  const yAxisMax = maxTemp + 4;

  // 更新图表数据
  tempChartInstance.setOption({
    xAxis: {
      data: timeData,
    },
    yAxis: {
      min: yAxisMin,
      max: yAxisMax,
    },
    series: [
      {
        data: stackTempValues,
      },
    ],
  });
};

// 窗口大小变化时调整温度图表尺寸
const resizeTempChart = () => {
  tempChartInstance?.resize();
};

// 监听温度数据变化，实时更新图表
if (serialPort && serialPort.stackTempData) {
  watch(
    () => serialPort.stackTempData.value,
    (newVal) => {
      if (newVal && newVal.length > 0) {
        updateTempChart();
      }
    },
    { deep: true }
  );
}

// 组件挂载时执行初始化
onMounted(() => {
  // 初始化温度图表
  initTempChart();
  // 监听窗口大小变化事件以支持响应式
  window.addEventListener("resize", resizeTempChart);
  // 初始更新一次图表
  updateTempChart();
});

// 组件卸载时清理资源
onUnmounted(async () => {
  // 清理温度图表资源
  window.removeEventListener("resize", resizeTempChart);
  if (tempChartInstance) {
    tempChartInstance.dispose(); // 销毁 echarts 实例
    tempChartInstance = null;
  }
});
</script>

<style lang="scss" scoped>
.mid-left {
  grid-area: mid-left;
  /* 使用flex布局实现上下排列 */
  display: flex;
  flex-direction: column;
  gap: 15px;
  padding: 10px;
}

.mid-left-box {
  /* 两个盒子各占一半高度 */
  flex: 1;
  display: flex;
  flex-direction: column;
  width: 100%;
}

.mid-left-box .el-card {
  height: 100%;
  width: 100%;
  display: flex;
  flex-direction: column;
}

.box-1 {
  background-color: #f8f9fa;
  width: 100%;
  flex: 1;
  display: flex;
  flex-direction: column;
}

.box-2 {
  background-color: white;
}

/* 温度图表样式 */
.temp-chart {
  width: 100%;
  height: 100%;
  display: flex;
  justify-content: center;
  align-items: center;
}

/* 确保表格能撑满卡片 */
.box-1 .el-table {
  width: 100%;
  margin: 0;
  padding: 0;
}

.card-header {
  display: flex;
  justify-content: center;
  /* 水平居中 */
  align-items: center;
  /* 垂直居中 */
  width: 100%;
  height: 100%;
  padding: 10px 0;
  /* 增加上下内边距 */
  box-sizing: border-box;
}

/* 确保卡片头部有足够的高度 */
:deep(.el-card__header) {
  padding: 0;
  height: 50px;
  display: flex;
  align-items: center;
}

.el-table {
  font-size: 20px;
}

.box-content {
  padding: 20px;
  text-align: center;
}

.demo-form-inline .el-input {
  --el-input-width: 50px;
}

.demo-form-inline .el-select {
  --el-select-width: 100px;
}
</style>