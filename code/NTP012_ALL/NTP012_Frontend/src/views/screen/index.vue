<template>
  <div class="ntp-shell">
    <header class="topbar">
      <div class="brand-block">
        <div class="h2-logo" aria-label="H2 logo">H<sub>2</sub></div>
        <div>
          <div class="brand-row">
            <strong>风氢源科技</strong>
            <span></span>
            <b>氢燃料电池控制系统</b>
          </div>
          <p>安全 · 高效 · 智能 · 可靠</p>
        </div>
      </div>
      <div class="top-actions">
        <span class="status-pill"><i></i>串口/485 已连接</span>
        <span class="status-pill">数据刷新 1.0s</span>
        <span class="status-pill">2025-05-26 10:24:36</span>
        <label class="search-box">
          <span>搜索</span>
          <input placeholder="参数 / 告警 / 功能" />
        </label>
        <button class="icon-button" aria-label="notifications">告警 3</button>
        <button class="user-button">管理员</button>
      </div>
    </header>

    <div class="workbench">
      <aside class="dock-panel">
        <button
          v-for="item in pages"
          :key="item.key"
          class="dock-item"
          :class="{ active: activePage === item.key }"
          type="button"
          @click="activePage = item.key"
        >
          <span>{{ item.mark }}</span>
          {{ item.label }}
        </button>
        <button class="dock-collapse" type="button">«</button>
      </aside>

      <main class="content-shell">
        <nav class="tab-strip" aria-label="page tabs">
          <button class="tab-home" type="button" @click="activePage = 'overview'">首页</button>
          <button
            v-for="item in pages"
            :key="item.key"
            type="button"
            :class="{ active: activePage === item.key }"
            @click="activePage = item.key"
          >
            {{ item.label }} <span v-if="item.key !== 'overview'">×</span>
          </button>
        </nav>

        <section class="page-scroll">
          <section v-if="activePage === 'overview'" class="page-grid overview-grid">
            <div class="page-main">
              <div class="section-title">
                <span class="section-mark">01</span>
                <div>
                  <h1>系统总览</h1>
                  <p>面向操作人员的结论优先视图，同时保留开发调试关键线索。</p>
                </div>
              </div>

              <div class="overview-hero">
                <article class="verdict-card">
                  <svg class="shield" viewBox="0 0 80 92" aria-hidden="true">
                    <defs>
                      <linearGradient id="shieldGradient" x1="0" y1="0" x2="0" y2="1">
                        <stop offset="0%" stop-color="#19d38c" />
                        <stop offset="100%" stop-color="#0da464" />
                      </linearGradient>
                    </defs>
                    <path d="M40 4 70 16v28c0 20-12 34-30 43C22 78 10 64 10 44V16L40 4Z" fill="url(#shieldGradient)" />
                    <path d="m26 45 9 10 20-24" />
                  </svg>
                  <div>
                    <span>泵行结论</span>
                    <strong>可启动</strong>
                    <p>系统状态：待机</p>
                    <div class="tag-row">
                      <em>oldStatus SYSTEM_STANDBY</em>
                      <em>DCDC SYS_IDLE</em>
                      <em>串口转485</em>
                    </div>
                  </div>
                </article>

                <article v-for="metric in keyMetrics" :key="metric.name" class="metric-card">
                  <span class="metric-symbol">{{ metric.symbol }}</span>
                  <p>{{ metric.name }}</p>
                  <strong>{{ metric.value }} <small>{{ metric.unit }}</small></strong>
                  <svg class="sparkline" viewBox="0 0 140 42" preserveAspectRatio="none" aria-hidden="true">
                    <path class="spark-area" :d="sparkArea(metric.spark)" :style="{ fill: metric.color }" />
                    <polyline class="spark-line" :points="sparkPolyline(metric.spark)" :style="{ stroke: metric.color }" />
                  </svg>
                </article>
              </div>

              <div class="chart-grid two-cols">
                <TrendChart v-bind="voltageChart" />
                <TrendChart v-bind="currentChart" />
              </div>

              <article class="panel-card startup-card">
                <div class="panel-head">
                  <div>
                    <h2>启动状态摘要</h2>
                    <p>数据来自状态机/事件码，非原始文本。</p>
                  </div>
                  <span>当前：启动吹扫</span>
                </div>
                <div class="stepper">
                  <div v-for="step in startupSteps" :key="step.name" class="step" :class="step.status">
                    <span>{{ step.mark }}</span>
                    <strong>{{ step.name }}</strong>
                    <small>{{ step.time }}</small>
                  </div>
                </div>
              </article>
            </div>

            <aside class="page-side">
              <article class="panel-card exception-card">
                <div class="panel-head">
                  <h2>开发诊断信息</h2>
                  <span>可展开</span>
                </div>
                <div class="diagnostic-mini-grid">
                  <div v-for="item in diagnosticMini" :key="item.label">
                    <span>{{ item.label }}</span>
                    <strong>{{ item.value }}</strong>
                  </div>
                </div>
              </article>

              <article class="panel-card alert-card">
                <div class="panel-head">
                  <h2>告警列表</h2>
                  <span>全部 3</span>
                </div>
                <div class="alert-list">
                  <div v-for="alert in alerts" :key="alert.text" :class="['alert-row', alert.level]">
                    <b>{{ alert.levelText }}</b>
                    <span>{{ alert.text }}</span>
                    <time>{{ alert.time }}</time>
                  </div>
                </div>
                <button class="link-button" type="button" @click="activePage = 'logs'">查看更多</button>
              </article>

              <article class="panel-card ota-card">
                <div class="panel-head">
                  <h2>维护升级</h2>
                  <span>总览入口</span>
                </div>
                <div class="ota-entry">
                  <div class="cloud-icon">OTA</div>
                  <div>
                    <strong>OTA 固件升级</strong>
                    <p>当前版本 SW V2.1.0</p>
                  </div>
                  <button type="button" @click="showMockNotice">进入</button>
                </div>
              </article>
            </aside>
          </section>

          <section v-else-if="activePage === 'diagnostic'" class="diagnostic-page">
            <div class="section-title compact">
              <span class="section-mark">02</span>
              <div>
                <h1>开发诊断</h1>
                <p>电压 / 电流 / 温度为核心监控区，启动条件用于定位开机阶段阻塞点。</p>
              </div>
              <div class="tool-row">
                <button type="button" @click="showMockNotice">抓取快照</button>
                <button type="button" @click="showMockNotice">暂停刷新</button>
                <button type="button" @click="showMockNotice">导出诊断包</button>
              </div>
            </div>

            <div class="diagnostic-summary">
              <article v-for="item in diagnosticSummary" :key="item.label" class="summary-card">
                <span>{{ item.label }}</span>
                <strong>{{ item.value }}</strong>
                <p>{{ item.note }}</p>
              </article>
            </div>

            <div class="diagnostic-core">
              <div class="diagnostic-charts">
                <TrendChart v-bind="voltageChart" />
                <TrendChart v-bind="currentChart" />
                <TrendChart v-bind="temperatureChart" />
              </div>
              <aside class="diagnostic-side">
                <article class="panel-card small-card">
                  <h2>通信质量</h2>
                  <div class="quality-grid">
                    <span>响应<strong>42ms</strong></span>
                    <span>CRC<strong>0</strong></span>
                    <span>超时<strong>0</strong></span>
                    <span>丢包<strong>0%</strong></span>
                  </div>
                </article>
                <article class="panel-card small-card">
                  <h2>保护 / 故障</h2>
                  <div class="fault-grid">
                    <span>当前错误码<strong>{{ currentErrorLabel }}</strong></span>
                    <span>最近错误码<strong>{{ lastErrorLabel }}</strong></span>
                    <span>保护来源<strong>无</strong></span>
                    <span>DCDC故障码<strong>--</strong></span>
                    <span>触发次数<strong>0</strong></span>
                  </div>
                </article>
              </aside>
            </div>

            <article class="panel-card matrix-card">
              <div class="panel-head">
                <h2>启动条件矩阵</h2>
                <span>只在启动阶段重点关注</span>
              </div>
              <table class="data-table">
                <thead>
                  <tr>
                    <th>条件名称</th>
                    <th>当前值</th>
                    <th>阈值/目标</th>
                    <th>结果</th>
                    <th>备注</th>
                  </tr>
                </thead>
                <tbody>
                  <tr v-for="row in startMatrix" :key="row.name">
                    <td>{{ row.name }}</td>
                    <td>{{ row.current }}</td>
                    <td>{{ row.target }}</td>
                    <td><span :class="['result-pill', row.result]">{{ row.resultText }}</span></td>
                    <td>{{ row.note }}</td>
                  </tr>
                </tbody>
              </table>
            </article>
          </section>

          <section v-else-if="activePage === 'logs'" class="logs-page">
            <div class="section-title compact">
              <span class="section-mark">03</span>
              <div>
                <h1>日志回放</h1>
                <p>按时间间隔记录系统快照，把运行状态、告警和关键曲线串起来。</p>
              </div>
              <div class="tool-row">
                <button type="button" @click="showMockNotice">导出 CSV</button>
                <button type="button" @click="showMockNotice">清空本地日志</button>
              </div>
            </div>

            <div class="log-layout">
              <article class="panel-card timeline-card">
                <div class="panel-head">
                  <h2>系统快照时间线</h2>
                  <span>采样间隔 5s</span>
                </div>
                <div class="timeline">
                  <div v-for="item in timeline" :key="item.time" class="timeline-item">
                    <time>{{ item.time }}</time>
                    <strong>{{ item.state }}</strong>
                    <p>{{ item.detail }}</p>
                  </div>
                </div>
              </article>

              <article class="panel-card log-table-card">
                <div class="panel-head">
                  <h2>事件 / 故障记录</h2>
                  <span>最近 20 条</span>
                </div>
                <table class="data-table">
                  <thead>
                    <tr>
                      <th>时间</th>
                      <th>类型</th>
                      <th>内容</th>
                      <th>快照</th>
                    </tr>
                  </thead>
                  <tbody>
                    <tr v-for="log in eventLogs" :key="log.time + log.text">
                      <td>{{ log.time }}</td>
                      <td><span :class="['level-tag', log.level]">{{ log.levelText }}</span></td>
                      <td>{{ log.text }}</td>
                      <td>{{ log.snapshot }}</td>
                    </tr>
                  </tbody>
                </table>
              </article>
            </div>

            <div class="chart-grid three-cols">
              <TrendChart v-bind="voltageChart" />
              <TrendChart v-bind="currentChart" />
              <TrendChart v-bind="temperatureChart" />
            </div>
          </section>

          <section v-else class="settings-page">
            <div class="section-title compact">
              <span class="section-mark">04</span>
              <div>
                <h1>系统设置</h1>
                <p>当前为 Mock 设置页，真实写入等待 Modbus 参数区确认后接入。</p>
              </div>
            </div>

            <div class="settings-grid">
              <article class="panel-card">
                <h2>通信设置</h2>
                <div class="form-grid">
                  <label>协议<el-select v-model="protocol" size="large"><el-option label="Modbus RTU" value="modbus" /></el-select></label>
                  <label>波特率<el-select v-model="baudRate" size="large"><el-option label="9600" value="9600" /><el-option label="115200" value="115200" /></el-select></label>
                  <label>轮询周期<el-input-number v-model="pollInterval" :min="0.2" :max="5" :step="0.1" size="large" /> 秒</label>
                </div>
              </article>

              <article class="panel-card">
                <h2>目标设置</h2>
                <div class="form-grid">
                  <label>目标电压<el-input-number v-model="targetVoltage" :min="0" :max="80" :step="0.1" size="large" /> V</label>
                  <label>目标电流<el-input-number v-model="targetCurrent" :min="0" :max="20" :step="0.1" size="large" /> A</label>
                  <button class="primary-action" type="button" @click="showMockNotice">应用</button>
                </div>
              </article>

              <article class="panel-card wide-card">
                <div class="panel-head">
                  <h2>工程参数</h2>
                  <span>后续接 0x0100~0x011B</span>
                </div>
                <table class="data-table">
                  <thead>
                    <tr>
                      <th>参数</th>
                      <th>当前值</th>
                      <th>单位</th>
                      <th>状态</th>
                    </tr>
                  </thead>
                  <tbody>
                    <tr v-for="item in settingParams" :key="item.name">
                      <td>{{ item.name }}</td>
                      <td>{{ item.value }}</td>
                      <td>{{ item.unit }}</td>
                      <td>{{ item.status }}</td>
                    </tr>
                  </tbody>
                </table>
              </article>

              <article class="panel-card">
                <h2>日志策略</h2>
                <div class="setting-list">
                  <span>采样间隔 <strong>5s</strong></span>
                  <span>保存时长 <strong>24h</strong></span>
                  <span>故障冻结帧 <strong>等待底层确认</strong></span>
                </div>
              </article>

              <article class="panel-card">
                <h2>设备信息</h2>
                <div class="setting-list">
                  <span>设备 ID <strong>FCU-20250526-001</strong></span>
                  <span>硬件版本 <strong>HW V1.0</strong></span>
                  <span>软件版本 <strong>SW V2.1.0</strong></span>
                  <span>协议版本 <strong>Mock 0.1</strong></span>
                </div>
              </article>
            </div>
          </section>
        </section>
      </main>
    </div>

    <footer class="quick-footer">
      <div class="quick-actions">
        <button type="button" @click="showMockNotice"><span>连接</span><small>已连接</small></button>
        <button type="button" class="success" @click="showMockNotice"><span>开机</span><small>启动系统</small></button>
        <button type="button" class="danger" @click="showMockNotice"><span>关机</span><small>停止系统</small></button>
        <button type="button" @click="showMockNotice"><span>复位</span><small>系统复位</small></button>
        <button type="button" class="danger solid" @click="showMockNotice"><span>急停</span><small>紧急停止</small></button>
      </div>
      <div class="target-box">
        <strong>目标设置</strong>
        <span>目标电压 <b>{{ targetVoltage.toFixed(1) }} V</b></span>
        <span>目标电流 <b>{{ targetCurrent.toFixed(1) }} A</b></span>
        <button class="primary-action" type="button" @click="showMockNotice">应用</button>
      </div>
    </footer>

    <div class="status-footer">
      <span>通信状态：<b>良好</b></span>
      <span>协议：Modbus RTU</span>
      <span>设备ID：01</span>
      <span>波特率：9600</span>
      <span>硬件版本：HW V1.0</span>
      <span>软件版本：SW V2.1.0</span>
      <span>丢包率：0%</span>
      <span>运行时长：00:12:34</span>
    </div>
  </div>
</template>

<script setup lang="ts">
import { computed, ref } from "vue";
import { ElMessage } from "element-plus";
import TrendChart from "../../components/TrendChart.vue";
import { formatSystemErrorCode } from "../../protocol/diagnosticMaps";

type PageKey = "overview" | "diagnostic" | "logs" | "settings";
type ResultState = "pass" | "wait" | "fail";

const activePage = ref<PageKey>("overview");
const targetVoltage = ref(54.0);
const targetCurrent = ref(20.0);
const pollInterval = ref(1.0);
const baudRate = ref("9600");
const protocol = ref("modbus");

const pages: Array<{ key: PageKey; label: string; mark: string }> = [
  { key: "overview", label: "总览", mark: "总" },
  { key: "diagnostic", label: "诊断", mark: "诊" },
  { key: "logs", label: "日志", mark: "志" },
  { key: "settings", label: "设置", mark: "设" },
];

const categories = ["10:23:36", "10:23:42", "10:23:48", "10:23:54", "10:24:00", "10:24:06", "10:24:12", "10:24:18", "10:24:24", "10:24:30", "10:24:36"];

const voltageChart = {
  title: "电压实时曲线",
  subtitle: "电堆电压 / DCDC 输出电压",
  unit: "V",
  categories,
  yMin: 0,
  yMax: 80,
  thresholds: [
    { name: "目标54V", value: 54, color: "#f59e0b" },
    { name: "保护58V", value: 58, color: "#ef4444" },
  ],
  series: [
    { name: "电堆电压", color: "#1f6dff", data: [20.4, 21.2, 20.1, 23.5, 20.8, 21.5, 22.4, 19.8, 21.9, 21.4, 22.3] },
    { name: "DCDC输出电压", color: "#7c3aed", data: [0, 0.1, 0, 0, 0.2, 0.1, 0, 0.1, 0, 0.1, 0] },
  ],
};

const currentChart = {
  title: "电流实时曲线",
  subtitle: "电堆电流 / DCDC 输出电流",
  unit: "A",
  categories,
  yMin: -20,
  yMax: 80,
  series: [
    { name: "电堆电流", color: "#1f6dff", data: [0, -0.4, 0.2, 1.1, -0.3, 0.2, 0.1, 4.2, 0.3, 0.4, 0] },
    { name: "DCDC输出电流", color: "#7c3aed", data: [0, 0, 0.1, 0, 0, 0.2, 0, 0.1, 0, 0, 0.1] },
  ],
};

const temperatureChart = {
  title: "温度实时曲线",
  subtitle: "电堆温度 / 环境温度",
  unit: "°C",
  categories,
  yMin: 0,
  yMax: 100,
  series: [
    { name: "电堆温度", color: "#16a34a", data: [28.6, 29.2, 28.9, 30.1, 29.8, 30.4, 31.0, 30.8, 31.4, 31.1, 31.8] },
    { name: "环境温度", color: "#0ea5e9", data: [25.2, 25.1, 25.3, 25.3, 25.4, 25.4, 25.5, 25.4, 25.6, 25.7, 25.7] },
  ],
};

const keyMetrics = [
  { name: "电堆电压", value: "20.4", unit: "V", symbol: "V", color: "#28b883", spark: [28, 35, 22, 40, 31, 46, 29, 38, 33, 44] },
  { name: "电堆电流", value: "0.0", unit: "A", symbol: "A", color: "#4f83ff", spark: [22, 28, 20, 34, 29, 37, 24, 31, 27, 35] },
  { name: "DCDC输出", value: "0.0", unit: "V", symbol: "DC", color: "#8b5cf6", spark: [18, 24, 20, 28, 25, 31, 21, 26, 23, 30] },
  { name: "电堆温度", value: "28.6", unit: "°C", symbol: "T", color: "#20b981", spark: [30, 32, 29, 34, 33, 36, 35, 37, 34, 38] },
  { name: "供氢压力", value: "120.5", unit: "kPa", symbol: "P", color: "#19a873", spark: [48, 45, 52, 50, 55, 53, 58, 56, 59, 57] },
  { name: "风扇占空比", value: "30", unit: "%", symbol: "F", color: "#3b82f6", spark: [24, 28, 20, 31, 26, 34, 23, 29, 25, 33] },
];

const startupSteps = [
  { name: "自检完成", time: "10:21:05", status: "pass", mark: "✓" },
  { name: "进氢阀开", time: "10:21:08", status: "pass", mark: "✓" },
  { name: "启动吹扫", time: "运行中", status: "wait", mark: "…" },
  { name: "电压稳定", time: "等待中", status: "wait", mark: "○" },
  { name: "DCDC启动", time: "等待中", status: "wait", mark: "○" },
  { name: "运行中", time: "等待中", status: "wait", mark: "○" },
];

const diagnosticMini = [
  { label: "错误码", value: "--" },
  { label: "保护来源", value: "无" },
  { label: "触发次数", value: "0" },
  { label: "DCDC故障码", value: "--" },
];

const alerts = [
  { level: "fault", levelText: "故障", text: "电堆电压未达到启动条件", time: "10:23:48" },
  { level: "warning", levelText: "警告", text: "进氢压力偏低", time: "10:23:20" },
  { level: "info", levelText: "提示", text: "风扇占空比调整中", time: "10:22:50" },
];

const diagnosticSummary = [
  { label: "当前状态", value: "SYSTEM_STARTING", note: "启动流程中" },
  { label: "阻塞点", value: "等待DCDC启动条件", note: "电压计数未满足" },
  { label: "状态停留", value: "38.2s", note: "超过建议观察时间" },
  { label: "最近跳转", value: "STANDBY → STARTING", note: "来自状态机镜像" },
];

const startMatrix: Array<{ name: string; current: string; target: string; result: ResultState; resultText: string; note: string }> = [
  { name: "电堆电压允许", current: "20.4 V", target: "> 12.0 V", result: "pass", resultText: "通过", note: "电压已建立但未升压" },
  { name: "吹扫完成", current: "OK", target: "done", result: "pass", resultText: "通过", note: "startBlow=OK" },
  { name: "启动计数", current: "13/21", target: ">=21", result: "wait", resultText: "等待", note: "继续观察" },
  { name: "DCDC无故障", current: "SYS_IDLE", target: "no fault", result: "pass", resultText: "通过", note: "未收到故障" },
  { name: "过压保护", current: "20.4 V", target: "< 58.0 V", result: "pass", resultText: "通过", note: "未触发保护" },
  { name: "启动命令", current: "未发送", target: "sent", result: "wait", resultText: "等待", note: "DCDC_StartCmd" },
];

const timeline = [
  { time: "10:21:05", state: "自检完成", detail: "传感器基础检查通过，进入待机准备。" },
  { time: "10:21:08", state: "进氢阀打开", detail: "进氢压力开始建立，供氢压力 120.5 kPa。" },
  { time: "10:22:50", state: "风扇调整", detail: "风扇占空比调整到 30%。" },
  { time: "10:23:48", state: "启动阻塞", detail: "电堆电压未达到 DCDC 启动条件。" },
];

const eventLogs = [
  { time: "10:23:48", level: "fault", levelText: "故障", text: "电堆电压未达到启动条件", snapshot: "20.4V / 0.0A / 28.6°C" },
  { time: "10:23:20", level: "warning", levelText: "警告", text: "进氢压力偏低", snapshot: "120.5kPa" },
  { time: "10:22:50", level: "info", levelText: "提示", text: "风扇占空比调整中", snapshot: "30%" },
  { time: "10:21:08", level: "info", levelText: "提示", text: "进氢阀打开", snapshot: "valve=on" },
];

const settingParams = [
  { name: "DCDC 启动电压", value: "12.0", unit: "V", status: "等待底层确认" },
  { name: "电堆目标温度", value: "60", unit: "°C", status: "Mock" },
  { name: "风扇最小占空比 1", value: "20", unit: "%", status: "Mock" },
  { name: "风扇最小占空比 2", value: "35", unit: "%", status: "Mock" },
  { name: "风扇最小占空比 3", value: "55", unit: "%", status: "Mock" },
];

const currentErrorLabel = computed(() => formatSystemErrorCode(0x00));
const lastErrorLabel = computed(() => formatSystemErrorCode(0x86));

const sparkPolyline = (values: number[]) => {
  const max = Math.max(...values);
  const min = Math.min(...values);
  const range = Math.max(max - min, 1);
  return values
    .map((value, index) => {
      const x = (index / Math.max(values.length - 1, 1)) * 136 + 2;
      const y = 36 - ((value - min) / range) * 28;
      return `${x.toFixed(1)},${y.toFixed(1)}`;
    })
    .join(" ");
};

const sparkArea = (values: number[]) => {
  const points = sparkPolyline(values).split(" ");
  return `M2,40 L${points.join(" L")} L138,40 Z`;
};

const showMockNotice = () => {
  ElMessage.info("当前为 Mock UI，真实命令等待协议层接入");
};
</script>

<style scoped>
.ntp-shell { --line:#dfe7f3; --line-soft:#edf3fa; --text:#17233f; --muted:#758198; --blue:#1f6dff; --green:#19a873; --red:#ef3d32; --orange:#f59e0b; min-height:100vh; overflow:hidden; display:grid; grid-template-rows:78px minmax(0,1fr) 92px 36px; color:var(--text); background:linear-gradient(90deg,rgba(215,225,240,.38) 1px,transparent 1px),linear-gradient(0deg,rgba(215,225,240,.38) 1px,transparent 1px),radial-gradient(circle at 8% 0%,rgba(105,158,255,.16),transparent 28%),linear-gradient(135deg,#f8fbff 0%,#fff 52%,#f6f9ff 100%); background-size:32px 32px,32px 32px,auto,auto; }
.topbar,.quick-footer,.status-footer,.content-shell,.dock-panel { background:rgba(255,255,255,.88); border:1px solid rgba(221,229,241,.95); box-shadow:0 16px 45px rgba(54,82,130,.08); }
.topbar { display:flex; align-items:center; justify-content:space-between; padding:14px 18px 12px 24px; border-width:0 0 1px; box-shadow:0 8px 30px rgba(54,82,130,.06); }
.brand-block,.brand-row,.top-actions,.status-pill,.search-box,.quick-actions,.target-box,.panel-head,.section-title,.tool-row { display:flex; align-items:center; }
.brand-block { gap:16px; }
.h2-logo { width:52px; height:52px; display:grid; place-items:center; border:1px solid #bfc8d7; clip-path:polygon(50% 0,94% 24%,94% 76%,50% 100%,6% 76%,6% 24%); color:#121826; font-size:22px; font-weight:800; background:linear-gradient(180deg,#fff,#f6f8fb); }
.h2-logo sub { font-size:12px; }
.brand-row { gap:12px; }
.brand-row strong { font-size:24px; letter-spacing:1px; }
.brand-row span { width:1px; height:18px; background:#c8d2e0; }
.brand-row b { font-size:16px; }
.brand-block p { margin:4px 0 0; color:#6f7b92; font-size:13px; letter-spacing:4px; }
.top-actions { gap:12px; }
.status-pill,.search-box,.icon-button,.user-button { height:38px; border:1px solid #dce5f2; border-radius:14px; background:rgba(255,255,255,.9); color:#2b3752; box-shadow:0 8px 22px rgba(54,82,130,.06); }
.status-pill { gap:8px; padding:0 14px; font-size:13px; white-space:nowrap; }
.status-pill i { width:8px; height:8px; border-radius:50%; background:#17b26a; }
.search-box { gap:8px; padding:0 14px; }
.search-box span { color:var(--blue); font-size:12px; font-weight:700; }
.search-box input { width:160px; border:0; outline:0; color:var(--text); background:transparent; }
.icon-button,.user-button,.tab-strip button,.dock-item,.quick-actions button,.primary-action,.link-button,.tool-row button,.ota-entry button { cursor:pointer; font-family:inherit; }
.icon-button,.user-button { padding:0 14px; font-size:13px; }
.workbench { min-height:0; display:grid; grid-template-columns:138px minmax(0,1fr); gap:14px; padding:12px 14px 10px; }
.dock-panel { min-height:0; display:flex; flex-direction:column; gap:14px; padding:14px 10px; border-radius:18px; }
.dock-item { min-height:60px; border:1px solid #dfe7f3; border-radius:13px; background:#fff; color:#33415f; font-size:15px; font-weight:700; box-shadow:0 10px 26px rgba(54,82,130,.06); transition:transform .16s ease,border-color .16s ease,color .16s ease; }
.dock-item span { display:inline-grid; place-items:center; width:24px; height:24px; margin-right:8px; border-radius:8px; background:#f4f7fb; color:#627089; font-size:12px; }
.dock-item.active { color:var(--blue); border-color:#b7d3ff; box-shadow:inset 3px 0 0 var(--blue),0 12px 28px rgba(31,109,255,.12); }
.dock-item:hover { transform:translateY(-1px); border-color:#b7d3ff; }
.dock-collapse { margin-top:auto; height:36px; border:1px solid #dfe7f3; border-radius:12px; background:#fff; color:#6d7890; }
.content-shell { min-width:0; min-height:0; display:grid; grid-template-rows:50px minmax(0,1fr); border-radius:18px; overflow:hidden; }
.tab-strip { display:flex; align-items:center; gap:8px; padding:10px 14px; border-bottom:1px solid var(--line-soft); }
.tab-strip button { min-width:96px; height:32px; border:1px solid #dfe7f3; border-radius:9px; background:#fff; color:#3b4660; font-weight:700; }
.tab-strip button.active { color:var(--text); border-color:#b7d3ff; box-shadow:inset 0 -2px 0 var(--blue); }
.tab-strip span { color:#8a94a8; margin-left:8px; }
.page-scroll { min-height:0; overflow:auto; padding:14px; }
.page-grid { display:grid; gap:14px; }
.overview-grid { grid-template-columns:minmax(0,1fr) 360px; }
.page-main,.page-side,.diagnostic-page,.logs-page,.settings-page,.diagnostic-charts,.diagnostic-side { min-width:0; display:grid; gap:14px; }
.section-title { gap:12px; margin-bottom:2px; }
.section-title.compact { justify-content:space-between; }
.section-mark { width:30px; height:30px; display:grid; place-items:center; border-radius:10px; background:#eef5ff; color:var(--blue); font-weight:800; font-size:12px; }
.section-title h1 { margin:0; font-size:18px; line-height:1.2; }
.section-title p { margin:4px 0 0; color:var(--muted); font-size:13px; }
.overview-hero { display:grid; grid-template-columns:minmax(280px,1.8fr) repeat(auto-fit,minmax(132px,1fr)); gap:12px; }
.verdict-card,.metric-card,.panel-card,.summary-card { border:1px solid var(--line); border-radius:16px; background:rgba(255,255,255,.92); box-shadow:0 14px 36px rgba(55,82,128,.08); }
.verdict-card { display:flex; align-items:center; gap:18px; padding:20px; }
.shield { width:78px; height:90px; flex:0 0 auto; filter:drop-shadow(0 14px 16px rgba(25,168,115,.18)); }
.shield path:last-child { fill:none; stroke:#fff; stroke-width:8; stroke-linecap:round; stroke-linejoin:round; }
.verdict-card span,.metric-card p,.diagnostic-mini-grid span,.summary-card span,.setting-list span,.fault-grid span,.quality-grid span { color:var(--muted); font-size:13px; }
.verdict-card strong { display:block; margin-top:4px; color:#16a265; font-size:34px; line-height:1.1; }
.verdict-card p { margin:8px 0 10px; font-weight:700; }
.tag-row { display:flex; flex-wrap:wrap; gap:6px; }
.tag-row em { padding:4px 7px; border:1px solid #dfe7f3; border-radius:8px; color:#2f6eea; background:#f4f8ff; font-size:11px; font-style:normal; }
.metric-card { min-height:150px; padding:16px; }
.metric-symbol { display:inline-grid; place-items:center; width:34px; height:34px; border-radius:12px; background:#edf5ff; color:var(--blue); font-weight:900; }
.metric-card p { margin:14px 0 6px; font-weight:700; }
.metric-card strong { display:block; font-size:26px; }
.metric-card small { color:#536079; font-size:14px; }
.sparkline { display:block; width:100%; height:42px; margin-top:12px; overflow:visible; }
.spark-line { fill:none; stroke-width:3.5; stroke-linecap:round; stroke-linejoin:round; }
.spark-area { opacity:.12; }
.chart-grid { display:grid; gap:14px; }
.two-cols { grid-template-columns:repeat(2,minmax(0,1fr)); }
.three-cols { grid-template-columns:repeat(3,minmax(0,1fr)); }
.panel-card { padding:16px; }
.panel-head { justify-content:space-between; gap:12px; margin-bottom:12px; }
.panel-head h2,.panel-card h2 { margin:0; font-size:16px; }
.panel-head p { margin:4px 0 0; color:var(--muted); font-size:12px; }
.panel-head span { color:#5e6a82; font-size:12px; }
.stepper { display:grid; grid-template-columns:repeat(6,minmax(0,1fr)); gap:10px; }
.step { position:relative; display:grid; justify-items:center; gap:5px; padding:10px 6px; color:#7a8498; }
.step span { width:38px; height:38px; display:grid; place-items:center; border:1px solid #dce5f2; border-radius:50%; background:#fff; font-weight:900; }
.step.pass span { color:#14a86c; border-color:#ccefdc; background:#effcf5; }
.step.wait span { color:var(--blue); border-color:#d5e5ff; background:#f2f7ff; }
.step strong { color:#43506a; font-size:13px; }
.step small { color:#7d88a0; }
.diagnostic-mini-grid,.quality-grid,.fault-grid { display:grid; grid-template-columns:repeat(2,minmax(0,1fr)); border:1px solid var(--line-soft); border-radius:12px; overflow:hidden; }
.diagnostic-mini-grid div,.quality-grid span,.fault-grid span { min-height:62px; display:grid; align-content:center; gap:6px; padding:12px; border-right:1px solid var(--line-soft); border-bottom:1px solid var(--line-soft); }
.diagnostic-mini-grid strong,.quality-grid strong,.fault-grid strong { color:var(--text); font-size:18px; }
.alert-list { display:grid; gap:8px; }
.alert-row { display:grid; grid-template-columns:58px minmax(0,1fr) 64px; align-items:center; gap:10px; min-height:48px; padding:0 10px; border-radius:12px; background:#fbfdff; }
.alert-row b,.level-tag { justify-self:start; padding:4px 9px; border-radius:8px; font-size:12px; }
.alert-row.fault b,.level-tag.fault { color:var(--red); background:#fff0ee; }
.alert-row.warning b,.level-tag.warning { color:var(--orange); background:#fff7e6; }
.alert-row.info b,.level-tag.info { color:var(--blue); background:#eef5ff; }
.alert-row span { color:#4b5871; font-size:13px; }
.alert-row time { color:#8a94a8; font-size:12px; }
.link-button { width:100%; margin-top:12px; border:0; background:transparent; color:#55627a; font-weight:700; }
.ota-entry { display:grid; grid-template-columns:56px minmax(0,1fr) auto; align-items:center; gap:12px; padding:12px; border:1px solid var(--line-soft); border-radius:13px; }
.cloud-icon { width:46px; height:46px; display:grid; place-items:center; border-radius:50%; border:1px solid #dfe7f3; color:#2f6eea; font-size:12px; font-weight:900; }
.ota-entry p { margin:4px 0 0; color:var(--muted); font-size:12px; }
.ota-entry button,.tool-row button,.primary-action { border:0; border-radius:10px; background:var(--blue); color:#fff; font-weight:800; }
.ota-entry button { padding:8px 12px; }
.diagnostic-summary { display:grid; grid-template-columns:repeat(4,minmax(0,1fr)); gap:14px; }
.summary-card { padding:16px 18px; }
.summary-card strong { display:block; margin:8px 0 6px; font-size:20px; }
.summary-card p { margin:0; color:var(--muted); font-size:12px; }
.tool-row { gap:8px; }
.tool-row button { height:32px; padding:0 12px; background:#f5f8ff; color:#49607f; border:1px solid #dce5f2; }
.diagnostic-core { display:grid; grid-template-columns:minmax(0,1fr) 320px; gap:14px; }
.diagnostic-charts { grid-template-columns:repeat(2,minmax(0,1fr)); }
.diagnostic-charts :deep(.trend-card:nth-child(3)) { grid-column:1 / -1; }
.small-card { align-content:start; }
.fault-grid { grid-template-columns:1fr; }
.fault-grid span { min-height:50px; }
.data-table { width:100%; border-collapse:collapse; overflow:hidden; border:1px solid var(--line-soft); border-radius:12px; font-size:13px; }
.data-table th,.data-table td { padding:12px 14px; border-bottom:1px solid var(--line-soft); text-align:left; }
.data-table th { color:#667189; background:#f8fbff; font-weight:800; }
.data-table td { color:#34405a; }
.result-pill { display:inline-block; padding:4px 10px; border-radius:999px; font-weight:800; font-size:12px; }
.result-pill.pass { color:#13945e; background:#eafaf1; }
.result-pill.wait { color:#c47a00; background:#fff7e6; }
.result-pill.fail { color:var(--red); background:#fff0ee; }
.log-layout { display:grid; grid-template-columns:360px minmax(0,1fr); gap:14px; }
.timeline { display:grid; gap:12px; }
.timeline-item { position:relative; padding:0 0 0 22px; border-left:2px solid #dce7f7; }
.timeline-item::before { content:""; position:absolute; left:-6px; top:2px; width:10px; height:10px; border-radius:50%; background:var(--blue); }
.timeline-item time { color:#7d879c; font-size:12px; }
.timeline-item strong { display:block; margin:3px 0; }
.timeline-item p { margin:0; color:#69758e; font-size:13px; }
.settings-grid { display:grid; grid-template-columns:repeat(2,minmax(0,1fr)); gap:14px; }
.wide-card { grid-column:1 / -1; }
.form-grid,.setting-list { display:grid; gap:14px; }
.form-grid label { display:grid; grid-template-columns:96px minmax(0,1fr) auto; align-items:center; gap:10px; color:#56627a; font-weight:700; }
.primary-action { height:40px; padding:0 22px; }
.setting-list span { display:flex; justify-content:space-between; gap:12px; padding:11px 0; border-bottom:1px solid var(--line-soft); }
.setting-list strong { color:var(--text); }
.quick-footer { display:grid; grid-template-columns:minmax(0,1fr) 620px; gap:16px; align-items:center; margin:0 14px 10px; padding:12px 16px; border-radius:16px; }
.quick-actions { gap:14px; }
.quick-actions button { min-width:150px; height:58px; display:grid; place-items:center; border:1px solid #dfe7f3; border-radius:14px; background:#fff; color:#33415f; box-shadow:0 8px 20px rgba(54,82,130,.06); }
.quick-actions span { font-size:16px; font-weight:900; }
.quick-actions small { color:#77839a; }
.quick-actions .success span { color:#16a265; }
.quick-actions .danger span { color:var(--red); }
.quick-actions .solid { border-color:#ffd7d2; background:#fff7f6; }
.target-box { justify-content:space-between; gap:16px; padding-left:18px; border-left:1px solid var(--line); }
.target-box span { color:#627089; }
.target-box b { display:inline-block; min-width:78px; margin-left:8px; padding:8px 12px; border:1px solid #dfe7f3; border-radius:10px; color:var(--text); background:#f8fbff; }
.status-footer { display:flex; align-items:center; justify-content:space-between; gap:10px; margin:0 14px 10px; padding:0 16px; border-radius:14px; color:#61708a; font-size:12px; }
.status-footer b { color:#18a76d; }
@media (max-width:1440px) { .top-actions .status-pill:nth-child(3),.search-box { display:none; } .overview-hero { grid-template-columns:repeat(3,minmax(0,1fr)); } .verdict-card { grid-column:1 / -1; } .quick-footer { grid-template-columns:1fr; } }
@media (max-width:1180px) { .ntp-shell { overflow:auto; grid-template-rows:auto auto auto auto; } .topbar,.workbench,.quick-footer,.status-footer { width:1180px; } }
</style>
