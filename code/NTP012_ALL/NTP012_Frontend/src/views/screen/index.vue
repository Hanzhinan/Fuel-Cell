<template>
  <div class="ntp-shell">
    <header class="topbar">
      <div class="brand-block">
        <svg
          class="h2-logo"
          viewBox="0 0 56 64"
          role="img"
          aria-label="H2 logo"
        >
          <path d="M28 2 52 16v32L28 62 4 48V16L28 2Z" />
          <text class="logo-h" x="17" y="33">H</text>
          <text class="logo-2" x="33" y="45">2</text>
        </svg>
        <div>
          <div class="brand-row">
            <strong>风氢源科技</strong><span></span><b>氢燃料电池控制系统</b>
          </div>
          <p>安全 · 高效 · 智能 · 可靠</p>
        </div>
      </div>
      <div class="top-actions">
        <span class="status-pill"><i></i>串口/485 已连接</span
        ><span class="status-pill">数据刷新 1.0s</span
        ><span class="status-pill">2025-05-26 10:24:36</span>
        <label class="search-box"
          ><span>搜索</span><input placeholder="参数 / 告警 / 功能" /></label
        ><button class="icon-button" type="button">告警 3</button
        ><button class="user-button" type="button">管理员</button>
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
          {{ item.label }}
        </button>
        <button class="dock-collapse" type="button">‹</button>
      </aside>
      <main class="content-shell">
        <nav class="tab-strip" aria-label="page tabs">
          <button type="button" @click="activePage = 'overview'">首页</button
          ><button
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
          <section v-if="activePage === 'overview'" class="overview-page">
            <div class="overview-main">
              <div class="title-row">
                <div>
                  <h1>系统总览</h1>
                  <p>面向操作人员的结论优先视图，同时保留开发调试关键线索。</p>
                </div>
              </div>
              <div class="overview-hero">
                <article class="verdict-card">
                  <svg class="shield" viewBox="0 0 80 92" aria-hidden="true">
                    <defs>
                      <linearGradient
                        id="shieldGradient"
                        x1="0"
                        y1="0"
                        x2="0"
                        y2="1"
                      >
                        <stop offset="0%" stop-color="#19d38c" />
                        <stop offset="100%" stop-color="#0da464" />
                      </linearGradient>
                    </defs>
                    <path
                      d="M40 4 70 16v28c0 20-12 34-30 43C22 78 10 64 10 44V16L40 4Z"
                      fill="url(#shieldGradient)"
                    />
                    <path d="m26 45 9 10 20-24" />
                  </svg>
                  <div>
                    <span>运行结论</span><strong>可启动</strong>
                    <p>系统状态：待机</p>
                    <div class="tag-row">
                      <em>oldStatus SYSTEM_STANDBY</em><em>DCDC SYS_IDLE</em
                      ><em>串口转485</em>
                    </div>
                  </div>
                </article>
                <article
                  v-for="metric in keyMetrics"
                  :key="metric.name"
                  class="metric-card"
                >
                  <span class="metric-symbol">{{ metric.symbol }}</span>
                  <p>{{ metric.name }}</p>
                  <strong
                    >{{ metric.value }} <small>{{ metric.unit }}</small></strong
                  ><svg
                    class="sparkline"
                    viewBox="0 0 140 42"
                    preserveAspectRatio="none"
                    aria-hidden="true"
                  >
                    <polyline
                      class="spark-line"
                      :points="sparkPolyline(metric.spark)"
                      :style="{ stroke: metric.color }"
                    />
                  </svg>
                </article>
              </div>
              <div class="chart-grid two-cols">
                <TrendChart v-bind="voltageChart" /><TrendChart
                  v-bind="currentChart"
                />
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
                  <div
                    v-for="step in startupSteps"
                    :key="step.name"
                    class="step"
                    :class="step.status"
                  >
                    <span>{{ step.mark }}</span
                    ><strong>{{ step.name }}</strong
                    ><small>{{ step.time }}</small>
                  </div>
                </div>
              </article>
            </div>
            <aside class="overview-side">
              <DevDiagnosticCard /><AlertListCard />
              <article class="panel-card">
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
                  <button type="button" @click="showMockNotice">›</button>
                </div>
              </article>
            </aside>
          </section>

          <section
            v-else-if="activePage === 'diagnostic'"
            class="diagnostic-page"
          >
            <div class="page-head">
              <div>
                <h1>开发诊断</h1>
                <p>实时曲线 / 启动条件 / 错误码映射 / 保护故障</p>
              </div>
              <div class="tool-row">
                <button type="button" @click="showMockNotice">抓取快照</button
                ><button type="button" @click="showMockNotice">暂停刷新</button
                ><button type="button" @click="showMockNotice">
                  导出诊断包</button
                ><span>低速链路模式：仅刷新关键诊断量</span>
              </div>
            </div>
            <div class="diagnostic-topline">
              <div class="diagnostic-stats">
                <article
                  v-for="item in diagnosticSummary"
                  :key="item.label"
                  class="summary-card"
                >
                  <span>{{ item.label }}</span
                  ><strong>{{ item.value }}</strong>
                  <p>{{ item.note }}</p>
                </article>
              </div>
              <ErrorMappingCard />
            </div>
            <div class="diagnostic-layout">
              <div class="diagnostic-center">
                <div class="diag-row top">
                  <TrendChart class="voltage-wide" v-bind="voltageChart" />
                  <div class="start-matrix-slot"><StartMatrixCard /></div>
                </div>
                <div class="diag-row bottom">
                  <TrendChart
                    class="current-wide"
                    v-bind="currentChart"
                  /><TrendChart
                    class="temperature-small"
                    v-bind="temperatureChart"
                  />
                </div>
              </div>
              <aside class="diagnostic-right">
                <ProtectCard /><CommStatusCard /><StartupTraceCard />
              </aside>
            </div>
          </section>

          <section v-else-if="activePage === 'logs'" class="logs-page">
            <div class="page-head">
              <div>
                <h1>运行日志</h1>
                <p>周期快照 / 事件链 / 故障冻结帧 / 历史曲线</p>
                <small
                  >日志策略：启动阶段1s快照 · 稳态5s快照 ·
                  故障自动冻结前10s/后30s</small
                >
              </div>
              <div class="tool-row">
                <button type="button" @click="showMockNotice">
                  选择时间段⌄</button
                ><button type="button" @click="showMockNotice">导出CSV</button
                ><button type="button" @click="showMockNotice">
                  导出诊断包</button
                ><button type="button" @click="showMockNotice">
                  载入历史文件
                </button>
              </div>
            </div>
            <div class="log-stats">
              <article
                v-for="item in logStats"
                :key="item.label"
                class="summary-card"
              >
                <span>{{ item.label }}</span
                ><strong>{{ item.value }}</strong>
                <p>{{ item.note }}</p>
              </article>
              <div class="log-tabs">
                <button class="active">全部</button><button>事件</button
                ><button>告警</button><button>故障</button><button>操作</button>
              </div>
            </div>
            <div class="log-layout">
              <HistoryTrendChart /><EventTimelineCard />
            </div>
            <div class="log-bottom"><FreezeCard /><RecordPolicyCard /></div>
            <article class="panel-card">
              <div class="panel-head"><h2>快照明细</h2></div>
              <DataTable :rows="snapshotRows" />
            </article>
          </section>

          <section v-else class="settings-page">
            <div class="page-head">
              <div>
                <h1>系统设置</h1>
                <p>通信方式 / 目标参数 / 保护阈值 / 日志策略 / 云端接入</p>
              </div>
              <div class="tool-row">
                <button type="button" @click="showMockNotice">
                  读取设备配置</button
                ><button class="primary" type="button" @click="showMockNotice">
                  保存到设备</button
                ><button type="button" @click="showMockNotice">恢复默认</button
                ><button type="button" @click="showMockNotice">导出配置</button
                ><span class="warn-pill">未保存更改 2</span>
              </div>
            </div>
            <div class="settings-stats">
              <article
                v-for="item in settingStats"
                :key="item.label"
                class="summary-card"
              >
                <span>{{ item.label }}</span
                ><strong>{{ item.value }}</strong>
                <p>{{ item.note }}</p>
              </article>
            </div>
            <div class="settings-layout">
              <article class="panel-card comm-settings">
                <div class="panel-head">
                  <h2>通信设置</h2>
                  <div class="segmented">
                    <button class="active">本地串口</button
                    ><button>云端/4G</button><button>Mock仿真</button>
                  </div>
                </div>
                <div class="form-grid three">
                  <label
                    >协议<el-select v-model="protocol" size="large"
                      ><el-option
                        label="Modbus RTU"
                        value="modbus" /></el-select></label
                  ><label
                    >串口链路<el-select v-model="serialLink" size="large"
                      ><el-option
                        label="串口转485"
                        value="485" /></el-select></label
                  ><label
                    >波特率<el-select v-model="baudRate" size="large"
                      ><el-option
                        label="9600"
                        value="9600" /></el-select></label
                  ><label
                    >数据位<el-select v-model="dataBits" size="large"
                      ><el-option label="8" value="8" /></el-select></label
                  ><label
                    >停止位<el-select v-model="stopBits" size="large"
                      ><el-option label="1" value="1" /></el-select></label
                  ><label
                    >轮询周期<el-input-number
                      v-model="pollInterval"
                      :min="0.2"
                      :max="5"
                      :step="0.1"
                      size="large"
                    />
                    s</label
                  ><label
                    >设备ID<el-input v-model="deviceId" size="large"
                  /></label>
                </div>
                <div class="action-line">
                  <span>低速链路建议仅刷新关键诊断量</span
                  ><button type="button" @click="showMockNotice">
                    测试连接</button
                  ><button
                    class="primary-action"
                    type="button"
                    @click="showMockNotice"
                  >
                    应用通信设置
                  </button>
                </div>
              </article>
              <article class="panel-card target-settings">
                <h2>目标参数</h2>
                <div class="form-grid two">
                  <label
                    >目标电压<el-input-number
                      v-model="targetVoltage"
                      :min="0"
                      :max="80"
                      :step="0.1"
                      size="large"
                    />
                    V</label
                  ><label
                    >目标电流<el-input-number
                      v-model="targetCurrent"
                      :min="0"
                      :max="20"
                      :step="0.1"
                      size="large"
                    />
                    A</label
                  ><label
                    >默认风扇占空比<el-input-number
                      v-model="fanDuty"
                      :min="0"
                      :max="100"
                      size="large"
                    />
                    %</label
                  ><label
                    >DCDC模式<el-select v-model="dcdcMode" size="large"
                      ><el-option label="恒压模式" value="cv" /></el-select
                  ></label>
                </div>
                <div class="action-line">
                  <button
                    class="primary-action"
                    type="button"
                    @click="showMockNotice"
                  >
                    应用目标参数</button
                  ><button type="button" @click="showMockNotice">
                    写入默认值
                  </button>
                </div>
              </article>
              <article class="panel-card cloud-settings">
                <h2>云端 / 4G预留 <em>Mode: 未启用</em></h2>
                <div class="form-grid two">
                  <label
                    >API地址<el-input v-model="apiUrl" size="large" /></label
                  ><label
                    >设备编号<el-input
                      v-model="cloudDeviceId"
                      size="large" /></label
                  ><label
                    >上报周期<el-input-number
                      v-model="cloudPeriod"
                      :min="1"
                      :max="60"
                      size="large"
                    />
                    s</label
                  ><label
                    >异常确认<el-select v-model="cloudAck" size="large"
                      ><el-option label="异常确认" value="ack" /></el-select
                  ></label>
                </div>
                <div class="chip-row">
                  <span>MQTT/HTTP预留</span
                  ><span class="warn">Token未配置</span>
                </div>
                <button type="button" @click="showMockNotice">
                  配置云端接入
                </button>
              </article>
              <article class="panel-card protect-settings">
                <h2>保护阈值 <em>修改需二次确认</em></h2>
                <div class="form-grid five">
                  <label
                    >电堆过压保护<el-input-number
                      v-model="pileOverVoltage"
                      size="large"
                    />
                    V</label
                  ><label
                    >电堆欠压告警<el-input-number
                      v-model="pileLowVoltage"
                      size="large"
                    />
                    V</label
                  ><label
                    >温度上限<el-input-number
                      v-model="tempLimit"
                      size="large"
                    />
                    °C</label
                  ><label
                    >供氢压力下限<el-input-number
                      v-model="pressureLow"
                      size="large"
                    />
                    kPa</label
                  ><label
                    >通信超时<el-input-number
                      v-model="commTimeout"
                      size="large"
                    />
                    s</label
                  >
                </div>
                <div class="action-line">
                  <button
                    class="danger-outline"
                    type="button"
                    @click="showMockNotice"
                  >
                    申请修改</button
                  ><button type="button" @click="showMockNotice">
                    查看当前阈值
                  </button>
                </div>
              </article>
              <article class="panel-card log-policy">
                <h2>日志策略</h2>
                <div class="form-grid four">
                  <label
                    >启动阶段快照<el-input-number
                      v-model="logStart"
                      size="large"
                    />
                    s</label
                  ><label
                    >稳态运行快照<el-input-number
                      v-model="logStable"
                      size="large"
                    />
                    s</label
                  ><label
                    >故障冻结帧<el-select v-model="freezeWindow" size="large"
                      ><el-option
                        label="前10s / 后30s"
                        value="10-30" /></el-select></label
                  ><label
                    >本地缓存上限<el-input-number
                      v-model="cacheHours"
                      size="large"
                    />
                    h</label
                  >
                </div>
                <div class="action-line">
                  <button
                    class="primary-action"
                    type="button"
                    @click="showMockNotice"
                  >
                    应用日志策略</button
                  ><button type="button" @click="showMockNotice">
                    清理本地缓存
                  </button>
                </div>
              </article>
              <article class="panel-card device-card">
                <h2>设备信息 / 维护</h2>
                <div class="setting-list">
                  <span>硬件版本 <strong>HW V1.0</strong></span
                  ><span>软件版本 <strong>SW V2.1.0</strong></span
                  ><span>协议版本 <strong>ntp012-v1</strong></span
                  ><span>OTA状态 <strong>未升级</strong></span>
                </div>
                <div class="action-line">
                  <button type="button" @click="showMockNotice">检查OTA</button
                  ><button type="button" @click="showMockNotice">
                    导入固件</button
                  ><button
                    class="danger-outline"
                    type="button"
                    @click="showMockNotice"
                  >
                    重启设备
                  </button>
                </div>
              </article>
              <article class="panel-card change-log">
                <div class="panel-head"><h2>配置变更记录</h2></div>
                <DataTable :rows="configRows" />
              </article>
            </div>
          </section>
        </section>
      </main>
    </div>

    <footer class="quick-footer">
      <div class="quick-section">
        <strong>快捷操作</strong>
        <div class="quick-actions">
          <button type="button" @click="showMockNotice">
            <i class="quick-icon link-icon"></i><span>连接</span
            ><small>已连接</small></button
          ><button type="button" class="success" @click="showMockNotice">
            <i class="quick-icon play-icon"></i><span>开机</span
            ><small>启动系统</small></button
          ><button type="button" class="danger" @click="showMockNotice">
            <i class="quick-icon stop-icon"></i><span>关机</span
            ><small>停止系统</small></button
          ><button type="button" @click="showMockNotice">
            <i class="quick-icon reset-icon"></i><span>复位</span
            ><small>系统复位</small></button
          ><button type="button" class="danger solid" @click="showMockNotice">
            <i class="quick-icon estop-icon"></i><span>急停</span
            ><small>紧急停止</small>
          </button>
        </div>
      </div>
      <div class="target-box">
        <strong
          >目标设置 <small>仅供参考，详细设置请前往【设置】页</small></strong
        ><span
          >目标电压 <b>{{ targetVoltage.toFixed(1) }} V</b></span
        ><span
          >目标电流 <b>{{ targetCurrent.toFixed(1) }} A</b></span
        ><button class="primary-action" type="button" @click="showMockNotice">
          应用
        </button>
      </div>
    </footer>
    <div class="status-footer">
      <span>通信状态：<b>良好</b></span
      ><span>协议：Modbus RTU</span><span>设备ID：01</span
      ><span>波特率：9600</span><span>硬件版本：HW V1.0</span
      ><span>软件版本：SW V2.1.0</span><span>数据刷新：1.0s</span
      ><span>丢包率：0%</span><span>运行时长：00:12:34</span>
    </div>
  </div>
</template>

<script setup lang="ts">
import { computed, defineComponent, h, ref } from "vue";
import { ElMessage } from "element-plus";
import HistoryTrendChart from "../../components/HistoryTrendChart.vue";
import TrendChart from "../../components/TrendChart.vue";
import { formatSystemErrorCode } from "../../protocol/diagnosticMaps";

type PageKey = "overview" | "diagnostic" | "logs" | "settings";
type ResultState = "pass" | "wait" | "fail";
type TableRow = Record<string, string>;

const activePage = ref<PageKey>("overview");
const targetVoltage = ref(54.0);
const targetCurrent = ref(20.0);
const pollInterval = ref(1.0);
const baudRate = ref("9600");
const protocol = ref("modbus");
const serialLink = ref("485");
const dataBits = ref("8");
const stopBits = ref("1");
const deviceId = ref("01");
const fanDuty = ref(30);
const dcdcMode = ref("cv");
const apiUrl = ref("https://api.example.com");
const cloudDeviceId = ref("FCU-20260526-001");
const cloudPeriod = ref(5);
const cloudAck = ref("ack");
const pileOverVoltage = ref(58);
const pileLowVoltage = ref(12);
const tempLimit = ref(85);
const pressureLow = ref(100);
const commTimeout = ref(3);
const logStart = ref(1);
const logStable = ref(5);
const freezeWindow = ref("10-30");
const cacheHours = ref(24);

const pages: Array<{ key: PageKey; label: string; mark: string }> = [
  { key: "overview", label: "总览", mark: "总" },
  { key: "diagnostic", label: "诊断", mark: "诊" },
  { key: "logs", label: "日志", mark: "志" },
  { key: "settings", label: "设置", mark: "设" },
];

const categories = [
  "10:23:36",
  "10:23:42",
  "10:23:48",
  "10:23:54",
  "10:24:00",
  "10:24:06",
  "10:24:12",
  "10:24:18",
  "10:24:24",
  "10:24:30",
  "10:24:36",
];

const voltageChart = {
  title: "电压实时曲线",
  subtitle: "电堆电压 / DCDC 输出电压",
  unit: "V",
  categories,
  yMin: 0,
  yMax: 100,
  thresholds: [
    { name: "目标", value: 54, color: "#f59e0b" },
    { name: "保护", value: 58, color: "#ef4444" },
  ],
  series: [
    {
      name: "电堆电压",
      color: "#1f6dff",
      data: [20.4, 21.2, 20.1, 23.5, 20.8, 21.5, 22.4, 19.8, 21.9, 21.4, 22.3],
    },
    {
      name: "DCDC输出电压",
      color: "#7c3aed",
      data: [0, 0.1, 0, 0, 0.2, 0.1, 0, 0.1, 0, 0.1, 0],
    },
  ],
};
const currentChart = {
  title: "电流实时曲线",
  subtitle: "电堆电流 / DCDC 输出电流",
  unit: "A",
  categories,
  yMin: -20,
  yMax: 80,
  thresholds: [
    { name: "目标", value: 20, color: "#f59e0b" },
    { name: "保护", value: 25, color: "#ef4444" },
  ],
  series: [
    {
      name: "电堆电流",
      color: "#1f6dff",
      data: [0, -0.4, 0.2, 1.1, -0.3, 0.2, 0.1, 4.2, 0.3, 0.4, 0],
    },
    {
      name: "DCDC输出电流",
      color: "#7c3aed",
      data: [0, 0, 0.1, 0, 0, 0.2, 0, 0.1, 0, 0, 0.1],
    },
  ],
};
const temperatureChart = {
  title: "温度实时曲线",
  subtitle: "电堆温度",
  unit: "°C",
  categories,
  yMin: 0,
  yMax: 100,
  series: [
    {
      name: "电堆温度",
      color: "#16a34a",
      data: [28.6, 29.2, 28.9, 30.1, 29.8, 30.4, 31.0, 30.8, 31.4, 31.1, 31.8],
    },
  ],
};
const keyMetrics = [
  {
    name: "电堆电压",
    value: "20.4",
    unit: "V",
    symbol: "V",
    color: "#28b883",
    spark: [28, 36, 30, 46, 24, 39, 31, 44, 35, 41],
  },
  {
    name: "电堆电流",
    value: "0.0",
    unit: "A",
    symbol: "A",
    color: "#4f83ff",
    spark: [22, 29, 23, 36, 24, 38, 27, 35, 25, 31],
  },
  {
    name: "DCDC输出",
    value: "0.0",
    unit: "V",
    symbol: "DC",
    color: "#8b5cf6",
    spark: [18, 27, 20, 30, 22, 36, 21, 29, 24, 28],
  },
  {
    name: "电堆温度",
    value: "28.6",
    unit: "°C",
    symbol: "T",
    color: "#20b981",
    spark: [30, 36, 29, 40, 33, 39, 32, 37, 31, 35],
  },
  {
    name: "供氢压力",
    value: "120.5",
    unit: "kPa",
    symbol: "P",
    color: "#19a873",
    spark: [43, 48, 46, 55, 50, 58, 52, 59, 54, 57],
  },
  {
    name: "风扇占空比",
    value: "30",
    unit: "%",
    symbol: "F",
    color: "#3b82f6",
    spark: [24, 30, 22, 33, 26, 35, 23, 31, 25, 34],
  },
];
const startupSteps = [
  { name: "自检完成", time: "10:21:05", status: "pass", mark: "✓" },
  { name: "进氢阀开", time: "10:21:08", status: "pass", mark: "✓" },
  { name: "启动吹扫", time: "运行中", status: "wait", mark: "…" },
  { name: "电压稳定", time: "等待中", status: "wait", mark: "○" },
  { name: "DCDC启动", time: "等待中", status: "wait", mark: "○" },
  { name: "运行中", time: "等待中", status: "wait", mark: "○" },
];
const alerts = [
  {
    level: "fault",
    levelText: "故障",
    text: "电堆电压未达到启动条件",
    time: "10:23:48",
  },
  {
    level: "warning",
    levelText: "警告",
    text: "进氢压力偏低",
    time: "10:23:20",
  },
  {
    level: "info",
    levelText: "提示",
    text: "风扇占空比调整中",
    time: "10:22:50",
  },
];
const diagnosticSummary = [
  { label: "当前状态", value: "SYSTEM_STARTING", note: "启动流程中" },
  { label: "阻塞点", value: "等待DCDC启动条件", note: "电压计数未满足" },
  { label: "状态停留", value: "38.2s", note: "超过建议观察时间" },
  { label: "最近跳转", value: "STANDBY → STARTING", note: "来自状态机镜像" },
];
const startMatrix: Array<{
  name: string;
  current: string;
  target: string;
  result: ResultState;
  resultText: string;
  note: string;
}> = [
  {
    name: "电堆电压允许",
    current: "20.4 V",
    target: ">12.0 V",
    result: "pass",
    resultText: "通过",
    note: "电压已建立",
  },
  {
    name: "吹扫完成",
    current: "OK",
    target: "done",
    result: "pass",
    resultText: "通过",
    note: "startBlow=OK",
  },
  {
    name: "启动计数",
    current: "13/21",
    target: ">=21",
    result: "wait",
    resultText: "等待",
    note: "继续观察",
  },
  {
    name: "DCDC无故障",
    current: "SYS_IDLE",
    target: "no fault",
    result: "pass",
    resultText: "通过",
    note: "未收到故障",
  },
  {
    name: "过压保护",
    current: "20.4 V",
    target: "<58.0 V",
    result: "pass",
    resultText: "通过",
    note: "未触发保护",
  },
  {
    name: "启动命令",
    current: "未发送",
    target: "sent",
    result: "wait",
    resultText: "等待",
    note: "DCDC_StartCmd",
  },
];
const logStats = [
  { label: "当前记录中", value: "运行批次 #20260526-003", note: "启动阶段" },
  { label: "快照数量", value: "1280", note: "本地缓存" },
  { label: "事件数量", value: "37", note: "含提示/告警" },
  { label: "故障冻结帧", value: "2", note: "可回放" },
];
const timeline = [
  { time: "10:21:01", type: "操作", text: "用户点击开机", tone: "ok" },
  { time: "10:21:02", type: "状态", text: "STANDBY → STARTING", tone: "info" },
  { time: "10:21:08", type: "动作", text: "进氢阀打开", tone: "ok" },
  { time: "10:21:12", type: "状态", text: "吹扫完成", tone: "info" },
  { time: "10:21:36", type: "提示", text: "等待DCDC启动条件", tone: "info" },
  { time: "10:24:10", type: "故障", text: "012 → 电压过压", tone: "bad" },
  { time: "10:24:12", type: "保护", text: "系统进入保护停机", tone: "warn" },
  { time: "10:24:35", type: "操作", text: "用户点击复位", tone: "ok" },
];
const snapshotRows: TableRow[] = [
  {
    时间: "10:24:08",
    系统状态: "RUNNING",
    "电堆电压(V)": "53.9",
    "电堆电流(A)": "3.1",
    "DCDC输出(V)": "53.8",
    "温度(°C)": "31.2",
    "压力(kPa)": "121",
    错误码: "--",
    事件: "--",
  },
  {
    时间: "10:24:10",
    系统状态: "PROTECT",
    "电堆电压(V)": "57.8",
    "电堆电流(A)": "3.2",
    "DCDC输出(V)": "54.2",
    "温度(°C)": "31.4",
    "压力(kPa)": "120",
    错误码: "012",
    事件: "电压过压",
  },
  {
    时间: "10:24:12",
    系统状态: "FAULT",
    "电堆电压(V)": "0.0",
    "电堆电流(A)": "0.0",
    "DCDC输出(V)": "0.0",
    "温度(°C)": "31.5",
    "压力(kPa)": "119",
    错误码: "012",
    事件: "保护停机",
  },
];
const settingStats = [
  { label: "当前模式", value: "本地串口调试", note: "串口转485" },
  { label: "通信协议", value: "Modbus RTU", note: "9600 8N1" },
  { label: "设备ID", value: "01", note: "单设备" },
  { label: "配置版本", value: "CFG V1.0", note: "Mock" },
];
const configRows: TableRow[] = [
  {
    时间: "10:20:11",
    操作: "应用目标参数",
    参数: "目标电压",
    原值: "48.0V",
    新值: "54.0V",
    结果: "成功",
  },
  {
    时间: "10:20:35",
    操作: "通信设置",
    参数: "轮询周期",
    原值: "2.0s",
    新值: "1.0s",
    结果: "成功",
  },
  {
    时间: "10:21:04",
    操作: "保护阈值",
    参数: "温度上限",
    原值: "80°C",
    新值: "85°C",
    结果: "待确认",
  },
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
      return x.toFixed(1) + "," + y.toFixed(1);
    })
    .join(" ");
};
const showMockNotice = () =>
  ElMessage.info("当前为 Mock UI，真实命令等待协议层接入");
const panel = (title: string, children: any) =>
  h("article", { class: "panel-card" }, [
    h("div", { class: "panel-head" }, h("h2", title)),
    children,
  ]);

const DevDiagnosticCard = defineComponent({
  setup() {
    const rows = [
      ["错误码", "--"],
      ["保护来源", "无"],
      ["触发次数", "0"],
      ["DCDC故障码", "--"],
    ];
    return () =>
      panel(
        "开发诊断信息",
        h(
          "div",
          { class: "diagnostic-mini-grid" },
          rows.map((row) => h("div", [h("span", row[0]), h("strong", row[1])])),
        ),
      );
  },
});
const AlertListCard = defineComponent({
  setup() {
    return () =>
      panel(
        "告警列表",
        h(
          "div",
          { class: "alert-list" },
          alerts.map((item) =>
            h("div", { class: "alert-row " + item.level }, [
              h("b", item.levelText),
              h("span", item.text),
              h("time", item.time),
            ]),
          ),
        ),
      );
  },
});
const StartMatrixCard = defineComponent({
  setup() {
    return () =>
      panel(
        "启动条件矩阵",
        h("table", { class: "data-table compact-table" }, [
          h(
            "thead",
            h(
              "tr",
              ["条件名称", "当前值", "阈值/目标", "结果"].map((text) =>
                h("th", text),
              ),
            ),
          ),
          h(
            "tbody",
            startMatrix.map((row) =>
              h("tr", [
                h("td", row.name),
                h("td", row.current),
                h("td", row.target),
                h(
                  "td",
                  h(
                    "span",
                    { class: "result-pill " + row.result },
                    row.resultText,
                  ),
                ),
              ]),
            ),
          ),
        ]),
      );
  },
});
const ErrorMappingCard = defineComponent({
  setup() {
    const rows = [
      ["当前错误码", currentErrorLabel.value],
      ["当前故障", "电压过压"],
      ["最近错误码", lastErrorLabel.value],
      ["最近故障", "氢气供压不足"],
      ["DCDC故障码", "--"],
      ["事件等级", "故障"],
    ];
    return () =>
      panel(
        "错误码映射",
        h(
          "div",
          { class: "mapping-list" },
          rows.map((row, index) =>
            h(
              "span",
              { class: index === 1 || index === 3 ? "with-divider" : "" },
              [
                h("b", row[0]),
                h("strong", { class: index < 4 ? "danger-text" : "" }, row[1]),
              ],
            ),
          ),
        ),
      );
  },
});
const ProtectCard = defineComponent({
  setup() {
    const rows = [
      ["保护来源", "电压保护"],
      ["触发次数", "1"],
      ["最近保护", "过压保护"],
      ["复位状态", "未复位"],
    ];
    return () =>
      panel(
        "保护/故障",
        h(
          "div",
          { class: "protect-grid" },
          rows.map((row) => h("span", [h("b", row[0]), h("strong", row[1])])),
        ),
      );
  },
});
const CommStatusCard = defineComponent({
  setup() {
    const rows = [
      ["响应", "42ms"],
      ["CRC", "0"],
      ["超时", "0"],
      ["丢包率", "0%"],
    ];
    return () =>
      panel(
        "通信状态",
        h("div", [
          h("p", { class: "muted-line" }, "Modbus RTU / 串口转485"),
          h(
            "div",
            { class: "quality-grid" },
            rows.map((row) => h("span", [row[0], h("strong", row[1])])),
          ),
        ]),
      );
  },
});
const StartupTraceCard = defineComponent({
  setup() {
    return () =>
      panel(
        "启动链路追踪",
        h(
          "div",
          { class: "trace-mini arrow-trace" },
          startupSteps.map((step) =>
            h("div", { class: "step " + step.status }, [
              h("span", step.mark),
              h("strong", step.name),
              h("small", step.time),
            ]),
          ),
        ),
      );
  },
});
const EventTimelineCard = defineComponent({
  setup() {
    const activeIndex = ref(5);
    return () =>
      panel("事件时间线", [
        h("label", { class: "timeline-search" }, [
          h("span", "搜索"),
          h("input", {
            placeholder: "搜索事件 / 错误码",
            onInput: showMockNotice,
          }),
        ]),
        h(
          "div",
          { class: "event-timeline interactive" },
          timeline.map((item, index) =>
            h(
              "button",
              {
                type: "button",
                class: [
                  "event-item",
                  item.tone,
                  activeIndex.value === index ? "selected" : "",
                ],
                onMouseenter: () => {
                  activeIndex.value = index;
                },
                onClick: () => {
                  activeIndex.value = index;
                },
              },
              [h("time", item.time), h("b", item.type), h("span", item.text)],
            ),
          ),
        ),
        h("div", { class: "timeline-footer" }, [
          h("span", "共 8 条事件"),
          h(
            "button",
            { type: "button", onClick: showMockNotice },
            "跳至最新 ↓",
          ),
        ]),
      ]);
  },
});
const FreezeCard = defineComponent({
  setup() {
    const rows = [
      ["故障时电压", "57.8 V"],
      ["DCDC输出", "54.2 V"],
      ["电堆温度", "31.4 °C"],
      ["保护来源", "电压保护"],
    ];
    return () =>
      panel(
        "故障冻结帧",
        h("div", { class: "freeze-card" }, [
          h("div", { class: "freeze-head" }, [
            h("i", { class: "freeze-icon" }),
            h("div", [h("strong", "012"), h("b", "电压过压")]),
            h("div", { class: "freeze-meta" }, [
              h("span", "时间"),
              h("em", "10:24:10"),
              h("small", "故障前10s / 故障后30s"),
            ]),
          ]),
          h(
            "div",
            { class: "freeze-grid" },
            rows.map((row) => h("span", [row[0], h("em", row[1])])),
          ),
          h(
            "button",
            { class: "freeze-action", type: "button", onClick: showMockNotice },
            "查看冻结片段",
          ),
        ]),
      );
  },
});
const RecordPolicyCard = defineComponent({
  setup() {
    return () =>
      panel(
        "记录策略",
        h(
          "div",
          { class: "setting-list" },
          [
            ["启动阶段", "1s"],
            ["稳态运行", "5s"],
            ["故障阶段", "0.5s"],
            ["最大保存", "24h"],
            ["本地缓存", "正常"],
            ["上传策略", "关键事件"],
          ].map((row) => h("span", [row[0], h("strong", row[1])])),
        ),
      );
  },
});
const DataTable = defineComponent({
  props: { rows: { type: Array<TableRow>, required: true } },
  setup(props) {
    const renderCell = (key: string, value: string) => {
      if (key === "系统状态")
        return h("span", { class: "state-tag " + value.toLowerCase() }, value);
      if (key === "事件" && value !== "--")
        return h("span", { class: "event-tag" }, value);
      return value;
    };
    return () => {
      const rows = props.rows as TableRow[];
      const headers = rows.length ? Object.keys(rows[0] ?? {}) : [];
      return h("table", { class: "data-table" }, [
        h(
          "thead",
          h(
            "tr",
            headers.map((key) => h("th", key)),
          ),
        ),
        h(
          "tbody",
          rows.map((row) =>
            h(
              "tr",
              headers.map((key) =>
                h("td", [renderCell(key, String(row[key] ?? ""))]),
              ),
            ),
          ),
        ),
      ]);
    };
  },
});
</script>

<style>
.ntp-shell {
  --line: #dfe7f3;
  --line-soft: #edf3fa;
  --text: #17233f;
  --muted: #758198;
  --blue: #1f6dff;
  --green: #19a873;
  --red: #ef3d32;
  --orange: #f59e0b;
  min-height: 100vh;
  overflow: hidden;
  display: grid;
  grid-template-rows: 78px minmax(0, 1fr) 92px 36px;
  color: var(--text);
  background:
    linear-gradient(90deg, rgba(215, 225, 240, 0.38) 1px, transparent 1px),
    linear-gradient(0deg, rgba(215, 225, 240, 0.38) 1px, transparent 1px),
    radial-gradient(
      circle at 8% 0%,
      rgba(105, 158, 255, 0.14),
      transparent 28%
    ),
    linear-gradient(135deg, #f8fbff 0%, #fff 52%, #f6f9ff 100%);
  background-size:
    32px 32px,
    32px 32px,
    auto,
    auto;
}
.topbar,
.quick-footer,
.status-footer,
.content-shell,
.dock-panel,
.panel-card,
.summary-card,
.metric-card,
.verdict-card {
  background: rgba(255, 255, 255, 0.9);
  border: 1px solid rgba(221, 229, 241, 0.95);
  box-shadow: 0 14px 36px rgba(55, 82, 128, 0.07);
}
.topbar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 12px 18px 10px 24px;
  border-width: 0 0 1px;
  box-shadow: 0 8px 30px rgba(54, 82, 130, 0.06);
}
.brand-block,
.brand-row,
.top-actions,
.status-pill,
.search-box,
.quick-actions,
.target-box,
.panel-head,
.title-row,
.page-head,
.tool-row,
.action-line {
  display: flex;
  align-items: center;
}
.brand-block {
  gap: 16px;
}
.h2-logo {
  width: 52px;
  height: 60px;
  flex: 0 0 auto;
  overflow: visible;
}
.h2-logo path {
  fill: #fff;
  stroke: #bfc8d7;
  stroke-width: 1.5;
}
.h2-logo text {
  fill: #0f172a;
  font-family: Arial, sans-serif;
  font-weight: 800;
  dominant-baseline: middle;
}
.h2-logo .logo-h {
  font-size: 22px;
}
.h2-logo .logo-2 {
  font-size: 12px;
}
.brand-row {
  gap: 12px;
}
.brand-row strong {
  font-size: 24px;
  letter-spacing: 1px;
}
.brand-row span {
  width: 1px;
  height: 18px;
  background: #c8d2e0;
}
.brand-row b {
  font-size: 16px;
}
.brand-block p {
  margin: 4px 0 0;
  color: #6f7b92;
  font-size: 13px;
  letter-spacing: 4px;
}
.top-actions {
  gap: 12px;
}
.status-pill,
.search-box,
.icon-button,
.user-button {
  height: 38px;
  border: 1px solid #dce5f2;
  border-radius: 14px;
  background: rgba(255, 255, 255, 0.9);
  color: #2b3752;
  box-shadow: 0 8px 22px rgba(54, 82, 130, 0.05);
}
.status-pill {
  gap: 8px;
  padding: 0 14px;
  font-size: 13px;
  white-space: nowrap;
}
.status-pill i {
  width: 8px;
  height: 8px;
  border-radius: 50%;
  background: #17b26a;
}
.search-box {
  gap: 8px;
  padding: 0 14px;
}
.search-box span {
  color: var(--blue);
  font-size: 12px;
  font-weight: 700;
}
.search-box input {
  width: 160px;
  border: 0;
  outline: 0;
  color: var(--text);
  background: transparent;
}
button {
  cursor: pointer;
  font-family: inherit;
}
.icon-button,
.user-button {
  padding: 0 14px;
  font-size: 13px;
}
.workbench {
  min-height: 0;
  display: grid;
  grid-template-columns: 138px minmax(0, 1fr);
  gap: 14px;
  padding: 12px 14px 10px;
}
.dock-panel {
  min-height: 0;
  display: flex;
  flex-direction: column;
  gap: 14px;
  padding: 14px 10px;
  border-radius: 18px;
}
.dock-item {
  min-height: 60px;
  border: 1px solid #dfe7f3;
  border-radius: 13px;
  background: #fff;
  color: #33415f;
  font-size: 15px;
  font-weight: 700;
  box-shadow: 0 10px 26px rgba(54, 82, 130, 0.05);
}
.dock-item span {
  display: inline-grid;
  place-items: center;
  width: 24px;
  height: 24px;
  margin-right: 8px;
  border-radius: 8px;
  background: #f4f7fb;
  color: #627089;
  font-size: 12px;
}
.dock-item.active {
  color: var(--blue);
  border-color: #b7d3ff;
  box-shadow:
    inset 3px 0 0 var(--blue),
    0 12px 28px rgba(31, 109, 255, 0.1);
}
.dock-collapse {
  margin-top: auto;
  height: 36px;
  border: 1px solid #dfe7f3;
  border-radius: 12px;
  background: #fff;
  color: #6d7890;
}
.content-shell {
  min-width: 0;
  min-height: 0;
  display: grid;
  grid-template-rows: 50px minmax(0, 1fr);
  border-radius: 18px;
  overflow: hidden;
}
.tab-strip {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 10px 14px;
  border-bottom: 1px solid var(--line-soft);
}
.tab-strip button {
  min-width: 112px;
  height: 34px;
  border: 1px solid #dfe7f3;
  border-radius: 9px;
  background: #fff;
  color: #3b4660;
  font-weight: 700;
}
.tab-strip button.active {
  color: var(--text);
  border-color: #b7d3ff;
  box-shadow: inset 0 -2px 0 var(--blue);
}
.tab-strip span {
  color: #8a94a8;
  margin-left: 8px;
}
.page-scroll {
  min-height: 0;
  overflow: auto;
  padding: 14px;
}
.overview-page {
  display: grid;
  grid-template-columns: minmax(0, 1fr) 360px;
  gap: 14px;
}
.overview-main,
.overview-side,
.diagnostic-page,
.logs-page,
.settings-page,
.diagnostic-right {
  min-width: 0;
  display: grid;
  gap: 14px;
}
.title-row {
  gap: 10px;
}
.title-icon {
  width: 28px;
  height: 28px;
  display: grid;
  place-items: center;
  border-radius: 9px;
  color: var(--blue);
  background: #eef5ff;
  font-weight: 900;
}
h1 {
  margin: 0;
  font-size: 22px;
  line-height: 1.2;
}
h2 {
  margin: 0;
  font-size: 16px;
}
p {
  margin: 0;
}
.title-row p,
.page-head p,
.page-head small,
.panel-head p,
.muted-line {
  color: var(--muted);
  font-size: 13px;
}
.page-head {
  justify-content: space-between;
  gap: 14px;
}
.tool-row {
  gap: 8px;
  flex-wrap: wrap;
  justify-content: flex-end;
}
.tool-row button,
.action-line button,
.ota-entry button {
  height: 34px;
  padding: 0 14px;
  border: 1px solid #dce5f2;
  border-radius: 10px;
  background: #fff;
  color: #44546f;
  font-weight: 800;
}
.tool-row .primary,
.primary-action {
  background: var(--blue);
  color: #fff;
  border-color: var(--blue);
}
.tool-row span,
.warn-pill {
  color: #6d7890;
  font-size: 12px;
}
.warn-pill {
  padding: 8px 12px;
  border-radius: 10px;
  background: #fff7e6;
  color: #e07800;
  font-weight: 800;
}
.overview-hero {
  display: grid;
  grid-template-columns: minmax(280px, 1.8fr) repeat(
      auto-fit,
      minmax(132px, 1fr)
    );
  gap: 12px;
}
.verdict-card {
  display: flex;
  align-items: center;
  gap: 18px;
  padding: 20px;
  border-radius: 16px;
}
.shield {
  width: 78px;
  height: 90px;
  flex: 0 0 auto;
  filter: drop-shadow(0 14px 16px rgba(25, 168, 115, 0.18));
}
.shield path:last-child {
  fill: none;
  stroke: #fff;
  stroke-width: 8;
  stroke-linecap: round;
  stroke-linejoin: round;
}
.verdict-card span,
.metric-card p,
.summary-card span,
.diagnostic-mini-grid span,
.setting-list span {
  color: var(--muted);
  font-size: 13px;
}
.verdict-card strong {
  display: block;
  margin-top: 4px;
  color: #16a265;
  font-size: 34px;
  line-height: 1.1;
}
.verdict-card p {
  margin: 8px 0 10px;
  font-weight: 700;
}
.tag-row {
  display: flex;
  flex-wrap: wrap;
  gap: 6px;
}
.tag-row em {
  padding: 4px 7px;
  border: 1px solid #dfe7f3;
  border-radius: 8px;
  color: #2f6eea;
  background: #f4f8ff;
  font-size: 11px;
  font-style: normal;
}
.metric-card {
  min-height: 150px;
  padding: 16px;
  border-radius: 16px;
}
.metric-symbol {
  display: inline-grid;
  place-items: center;
  width: 34px;
  height: 34px;
  border-radius: 12px;
  background: #edf5ff;
  color: var(--blue);
  font-weight: 900;
}
.metric-card p {
  margin: 14px 0 6px;
  font-weight: 700;
}
.metric-card strong {
  display: block;
  font-size: 26px;
}
.metric-card small {
  color: #536079;
  font-size: 14px;
}
.sparkline {
  display: block;
  width: 100%;
  height: 42px;
  margin-top: 12px;
  overflow: visible;
}
.spark-line {
  fill: none;
  stroke-width: 3.5;
  stroke-linecap: round;
  stroke-linejoin: round;
}
.chart-grid {
  display: grid;
  gap: 14px;
}
.two-cols {
  grid-template-columns: repeat(2, minmax(0, 1fr));
}
.panel-card,
.summary-card {
  border-radius: 16px;
  padding: 16px;
}
.panel-head {
  justify-content: space-between;
  gap: 12px;
  margin-bottom: 12px;
}
.panel-head span {
  color: #5e6a82;
  font-size: 12px;
}
.stepper,
.trace-mini {
  display: grid;
  grid-template-columns: repeat(6, minmax(0, 1fr));
  gap: 10px;
}
.step {
  display: grid;
  justify-items: center;
  gap: 5px;
  padding: 10px 4px;
  color: #7a8498;
}
.step span {
  width: 36px;
  height: 36px;
  display: grid;
  place-items: center;
  border: 1px solid #dce5f2;
  border-radius: 50%;
  background: #fff;
  font-weight: 900;
}
.step.pass span {
  color: #14a86c;
  border-color: #ccefdc;
  background: #effcf5;
}
.step.wait span {
  color: var(--orange);
  border-color: #ffe2ab;
  background: #fff8ed;
}
.step strong {
  color: #43506a;
  font-size: 13px;
}
.step small {
  color: #7d88a0;
  font-size: 12px;
}
.diagnostic-mini-grid,
.quality-grid,
.protect-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  border: 1px solid var(--line-soft);
  border-radius: 12px;
  overflow: hidden;
}
.diagnostic-mini-grid div,
.quality-grid span,
.protect-grid span {
  min-height: 58px;
  display: grid;
  align-content: center;
  gap: 6px;
  padding: 12px;
  border-right: 1px solid var(--line-soft);
  border-bottom: 1px solid var(--line-soft);
  color: var(--muted);
  font-size: 13px;
}
.diagnostic-mini-grid strong,
.quality-grid strong,
.protect-grid strong {
  color: var(--text);
  font-size: 18px;
}
.alert-list {
  display: grid;
  gap: 8px;
}
.alert-row {
  display: grid;
  grid-template-columns: 58px minmax(0, 1fr) 64px;
  align-items: center;
  gap: 10px;
  min-height: 48px;
  padding: 0 10px;
  border-radius: 12px;
  background: #fbfdff;
}
.alert-row b,
.level-tag {
  justify-self: start;
  padding: 4px 9px;
  border-radius: 8px;
  font-size: 12px;
}
.alert-row.fault b {
  color: var(--red);
  background: #fff0ee;
}
.alert-row.warning b {
  color: var(--orange);
  background: #fff7e6;
}
.alert-row.info b {
  color: var(--blue);
  background: #eef5ff;
}
.alert-row span {
  color: #4b5871;
  font-size: 13px;
}
.alert-row time {
  color: #8a94a8;
  font-size: 12px;
}
.ota-entry {
  display: grid;
  grid-template-columns: 56px minmax(0, 1fr) auto;
  align-items: center;
  gap: 12px;
  padding: 12px;
  border: 1px solid var(--line-soft);
  border-radius: 13px;
}
.cloud-icon {
  width: 46px;
  height: 46px;
  display: grid;
  place-items: center;
  border-radius: 50%;
  border: 1px solid #dfe7f3;
  color: #2f6eea;
  font-size: 12px;
  font-weight: 900;
}
.ota-entry p {
  margin-top: 4px;
  color: var(--muted);
  font-size: 12px;
}
.diagnostic-stats,
.log-stats,
.settings-stats {
  display: grid;
  grid-template-columns: repeat(4, minmax(0, 1fr));
  gap: 14px;
}
.summary-card strong {
  display: block;
  margin: 8px 0 6px;
  font-size: 20px;
}
.summary-card p {
  color: var(--muted);
  font-size: 12px;
}
.diagnostic-layout {
  display: grid;
  grid-template-columns: minmax(0, 1fr) 380px;
  gap: 14px;
}
.diagnostic-center {
  display: grid;
  gap: 14px;
}
.diag-row {
  display: grid;
  gap: 14px;
}
.diag-row.top {
  grid-template-columns: minmax(0, 1fr) 360px;
}
.diag-row.bottom {
  grid-template-columns: minmax(0, 1fr) 360px;
}
.mapping-list,
.event-timeline {
  display: grid;
  gap: 10px;
}
.mapping-list span {
  display: flex;
  justify-content: space-between;
  gap: 12px;
  padding: 6px 0;
  color: #5b6680;
}
.mapping-list b {
  font-weight: 700;
}
.mapping-list strong {
  color: #17233f;
}
.danger-text {
  color: var(--red) !important;
}
.trace-mini {
  display: grid;
  grid-template-columns: repeat(6, minmax(52px, 1fr));
  overflow: auto;
}
.trace-mini .step {
  padding: 4px 0;
}
.trace-mini .step span {
  width: 30px;
  height: 30px;
}
.data-table {
  width: 100%;
  border-collapse: collapse;
  border: 1px solid var(--line-soft);
  border-radius: 12px;
  overflow: hidden;
  font-size: 13px;
}
.data-table th,
.data-table td {
  padding: 10px 12px;
  border-bottom: 1px solid var(--line-soft);
  text-align: left;
}
.data-table th {
  color: #667189;
  background: #f8fbff;
  font-weight: 800;
}
.data-table td {
  color: #34405a;
}
.compact-table th,
.compact-table td {
  padding: 8px 10px;
}
.result-pill {
  display: inline-block;
  padding: 4px 10px;
  border-radius: 999px;
  font-weight: 800;
  font-size: 12px;
}
.result-pill.pass {
  color: #13945e;
  background: #eafaf1;
}
.result-pill.wait {
  color: #c47a00;
  background: #fff7e6;
}
.log-stats {
  grid-template-columns: repeat(4, minmax(0, 1fr)) 260px;
}
.log-tabs {
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  border: 1px solid var(--line);
  border-radius: 16px;
  background: #fff;
}
.log-tabs button {
  height: 34px;
  border: 0;
  border-radius: 10px;
  background: transparent;
  padding: 0 12px;
  color: #65718a;
  font-weight: 800;
}
.log-tabs .active {
  background: #eef5ff;
  color: var(--blue);
}
.log-layout {
  display: grid;
  grid-template-columns: minmax(0, 1fr) 360px;
  gap: 14px;
}
.history-panel {
  min-height: 310px;
}
.history-chart {
  position: relative;
  height: 260px;
  display: grid;
  grid-template-columns: 90px minmax(0, 1fr);
}
.history-labels {
  display: grid;
  grid-template-rows: repeat(4, 1fr);
  color: #65718a;
  font-size: 12px;
}
.history-chart svg {
  width: 100%;
  height: 260px;
}
.history-chart polyline {
  fill: none;
  stroke-width: 3;
  stroke-linecap: round;
  stroke-linejoin: round;
}
.history-chart line {
  stroke: #d8e3f2;
  stroke-dasharray: 3 4;
}
.history-tip {
  position: absolute;
  right: 145px;
  top: 70px;
  display: grid;
  gap: 6px;
  padding: 12px 14px;
  border-radius: 14px;
  background: #fff;
  box-shadow: 0 12px 36px rgba(55, 82, 128, 0.18);
  font-size: 12px;
}
.history-tip strong {
  font-size: 15px;
}
.event-item {
  display: grid;
  grid-template-columns: 64px 56px minmax(0, 1fr);
  align-items: center;
  gap: 10px;
  padding: 9px 10px;
  border-radius: 12px;
}
.event-item time {
  color: #7c879b;
}
.event-item b {
  justify-self: start;
  padding: 4px 9px;
  border-radius: 8px;
  font-size: 12px;
}
.event-item.ok b {
  color: #13945e;
  background: #eafaf1;
}
.event-item.info b {
  color: var(--blue);
  background: #eef5ff;
}
.event-item.warn b {
  color: #c47a00;
  background: #fff7e6;
}
.event-item.bad {
  background: #fff1f1;
}
.event-item.bad b {
  color: var(--red);
  background: #ffe4e1;
}
.log-bottom {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 14px;
}
.freeze-card {
  display: grid;
  grid-template-columns: auto auto 1fr;
  align-items: center;
  gap: 10px;
}
.freeze-card > strong {
  font-size: 22px;
}
.freeze-card > b {
  color: var(--red);
}
.freeze-grid {
  grid-column: 1 / -1;
  display: grid;
  grid-template-columns: repeat(4, 1fr);
  gap: 10px;
}
.freeze-grid span {
  display: grid;
  gap: 4px;
  padding: 10px;
  border: 1px solid var(--line-soft);
  border-radius: 10px;
  color: #667189;
}
.freeze-grid em {
  color: #17233f;
  font-style: normal;
  font-weight: 800;
}
.settings-layout {
  display: grid;
  grid-template-columns: 1.35fr 1fr 1fr;
  gap: 14px;
}
.comm-settings,
.protect-settings,
.change-log {
  grid-column: span 2;
}
.form-grid {
  display: grid;
  gap: 14px;
}
.form-grid.two {
  grid-template-columns: repeat(2, minmax(0, 1fr));
}
.form-grid.three {
  grid-template-columns: repeat(3, minmax(0, 1fr));
}
.form-grid.four {
  grid-template-columns: repeat(4, minmax(0, 1fr));
}
.form-grid.five {
  grid-template-columns: repeat(5, minmax(0, 1fr));
}
.form-grid label {
  display: grid;
  gap: 6px;
  color: #56627a;
  font-weight: 700;
  font-size: 13px;
}
.segmented {
  display: flex;
  gap: 6px;
}
.segmented button {
  height: 32px;
  padding: 0 18px;
  border: 1px solid #dfe7f3;
  border-radius: 9px;
  background: #fff;
  color: #51607b;
  font-weight: 800;
}
.segmented .active {
  color: var(--blue);
  background: #eef5ff;
  border-color: #b7d3ff;
}
.action-line {
  justify-content: space-between;
  gap: 12px;
  margin-top: 14px;
}
.action-line span {
  color: #718096;
  font-size: 12px;
}
.chip-row {
  display: flex;
  gap: 10px;
  margin: 12px 0;
}
.chip-row span {
  padding: 6px 10px;
  border-radius: 9px;
  background: #eef5ff;
  color: var(--blue);
  font-weight: 800;
  font-size: 12px;
}
.chip-row .warn {
  color: #e07800;
  background: #fff7e6;
}
.cloud-settings em,
.protect-settings em {
  margin-left: 10px;
  color: #8a94a8;
  font-size: 12px;
  font-style: normal;
}
.danger-outline {
  color: var(--red) !important;
  border-color: #ffc5bf !important;
  background: #fff !important;
}
.setting-list {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 10px;
}
.setting-list span {
  display: grid;
  gap: 4px;
  padding: 10px;
  border: 1px solid var(--line-soft);
  border-radius: 10px;
}
.setting-list strong {
  color: var(--text);
}
.quick-footer {
  display: grid;
  grid-template-columns: minmax(0, 1fr) 620px;
  gap: 16px;
  align-items: center;
  margin: 0 14px 10px;
  padding: 12px 16px;
  border-radius: 16px;
}
.quick-actions {
  gap: 14px;
}
.quick-actions button {
  min-width: 150px;
  height: 58px;
  display: grid;
  place-items: center;
  border: 1px solid #dfe7f3;
  border-radius: 14px;
  background: #fff;
  color: #33415f;
  box-shadow: 0 8px 20px rgba(54, 82, 130, 0.05);
}
.quick-actions span {
  font-size: 16px;
  font-weight: 900;
}
.quick-actions small {
  color: #77839a;
}
.quick-actions .success span {
  color: #16a265;
}
.quick-actions .danger span {
  color: var(--red);
}
.quick-actions .solid {
  border-color: #ffd7d2;
  background: #fff7f6;
}
.target-box {
  justify-content: space-between;
  gap: 16px;
  padding-left: 18px;
  border-left: 1px solid var(--line);
}
.target-box span {
  color: #627089;
}
.target-box b {
  display: inline-block;
  min-width: 78px;
  margin-left: 8px;
  padding: 8px 12px;
  border: 1px solid #dfe7f3;
  border-radius: 10px;
  color: var(--text);
  background: #f8fbff;
}
.primary-action {
  height: 40px;
  padding: 0 22px;
  border: 0;
  border-radius: 10px;
  background: var(--blue);
  color: #fff;
  font-weight: 800;
}
.status-footer {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  margin: 0 14px 10px;
  padding: 0 16px;
  border-radius: 14px;
  color: #61708a;
  font-size: 12px;
}
.status-footer b {
  color: #18a76d;
}
.settings-layout {
  grid-template-columns: repeat(12, minmax(0, 1fr));
  align-items: start;
}
.comm-settings {
  grid-column: span 6;
}
.target-settings,
.cloud-settings {
  grid-column: span 3;
}
.protect-settings {
  grid-column: span 6;
}
.log-policy,
.device-card {
  grid-column: span 3;
}
.change-log {
  grid-column: span 12;
}
.settings-layout .panel-card {
  min-height: 0;
}
.settings-layout .el-select,
.settings-layout .el-input-number {
  width: 100%;
}
.comm-settings .form-grid.three {
  grid-template-columns: 1.2fr 1.2fr 0.8fr 0.7fr 0.7fr;
}
.comm-settings .form-grid label:nth-child(6),
.comm-settings .form-grid label:nth-child(7) {
  max-width: 190px;
}
.target-settings .form-grid.two,
.cloud-settings .form-grid.two {
  grid-template-columns: repeat(2, minmax(0, 1fr));
}
.target-settings .action-line,
.cloud-settings .action-line {
  justify-content: flex-start;
}
.quick-footer {
  grid-template-columns: minmax(0, 1fr) 590px;
  align-items: stretch;
  padding: 10px 16px;
}
.quick-section {
  display: grid;
  gap: 8px;
  min-width: 0;
}
.quick-section > strong,
.target-box > strong {
  color: #1b2944;
  font-size: 14px;
}
.quick-section > strong {
  line-height: 1;
}
.quick-actions {
  display: grid;
  grid-template-columns: repeat(5, minmax(118px, 1fr));
  gap: 12px;
  min-width: 0;
}
.quick-actions button {
  min-width: 0;
  height: 54px;
  grid-template-columns: 38px minmax(0, 1fr);
  grid-template-rows: 1fr 1fr;
  place-items: center start;
  column-gap: 8px;
  padding: 0 14px;
}
.quick-actions button::before {
  content: "";
  grid-row: 1 / 3;
  width: 32px;
  height: 32px;
  border-radius: 50%;
  background: #eef5ff;
  box-shadow: inset 0 0 0 1px #dbe8ff;
}
.quick-actions .success::before {
  background: #eafaf1;
  box-shadow: inset 0 0 0 1px #c9efd9;
}
.quick-actions .danger::before,
.quick-actions .solid::before {
  background: #fff0ee;
  box-shadow: inset 0 0 0 1px #ffd6d1;
}
.quick-actions span {
  align-self: end;
  font-size: 15px;
  line-height: 1.1;
}
.quick-actions small {
  align-self: start;
  font-size: 12px;
}
.target-box {
  display: grid;
  grid-template-columns: auto auto auto 86px;
  align-content: center;
  align-items: center;
  gap: 14px;
}
.target-box > strong {
  display: grid;
  gap: 2px;
  min-width: 160px;
}
.target-box > strong small {
  color: #7f8aa0;
  font-size: 11px;
  font-weight: 600;
}
.target-box b {
  min-width: 72px;
  padding: 7px 12px;
  text-align: center;
}
.logs-page .summary-card {
  min-height: 72px;
  display: grid;
  grid-template-columns: 42px minmax(0, 1fr);
  align-items: center;
  column-gap: 12px;
  padding: 12px 14px;
}
.logs-page .summary-card::before {
  content: "";
  grid-row: 1 / 4;
  width: 34px;
  height: 34px;
  border-radius: 12px;
  background: #eef5ff;
  box-shadow: inset 0 0 0 1px #dbe8ff;
}
.logs-page .summary-card span,
.logs-page .summary-card strong,
.logs-page .summary-card p {
  grid-column: 2;
}
.logs-page .summary-card strong {
  margin: 2px 0;
}
.history-legend {
  display: flex;
  flex-wrap: wrap;
  gap: 12px;
  color: #667189;
  font-size: 12px;
}
.history-legend span::before {
  content: "";
  display: inline-block;
  width: 10px;
  height: 2px;
  margin-right: 5px;
  vertical-align: middle;
  background: currentColor;
}
.history-legend .blue {
  color: #2f73ff;
}
.history-legend .purple {
  color: #7a4cff;
}
.history-legend .cyan {
  color: #18b6d6;
}
.history-legend .green {
  color: #18a867;
}
.history-legend .orange {
  color: #f59e0b;
}
.history-chart {
  height: 302px;
  padding-top: 34px;
}
.history-chart svg {
  height: 260px;
}
.history-events {
  position: absolute;
  left: 100px;
  right: 18px;
  top: 0;
  height: 32px;
}
.history-events span {
  position: absolute;
  left: var(--x);
  transform: translateX(-50%);
  padding: 4px 9px;
  border-radius: 8px;
  font-size: 12px;
  font-weight: 800;
}
.history-events .ok {
  color: #13945e;
  background: #eafaf1;
}
.history-events .dc {
  color: #7a4cff;
  background: #f1edff;
}
.history-events .bad {
  color: #ef3d32;
  background: #ffe8e5;
}
.history-events .info {
  color: #1f6dff;
  background: #eef5ff;
}
.event-timeline {
  position: relative;
  padding-left: 10px;
}
.event-timeline::before {
  content: "";
  position: absolute;
  left: 86px;
  top: 8px;
  bottom: 8px;
  border-left: 1px dashed #cbd8ea;
}
.event-item {
  position: relative;
  grid-template-columns: 70px 56px minmax(0, 1fr);
  padding: 10px 12px 10px 0;
}
.event-item::before {
  content: "";
  position: absolute;
  left: 71px;
  top: 50%;
  width: 7px;
  height: 7px;
  transform: translate(-50%, -50%);
  border: 2px solid #98a6bd;
  border-radius: 50%;
  background: #fff;
}
.event-item.bad::before {
  border-color: #ef3d32;
}
.state-tag,
.event-tag {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  min-width: 72px;
  padding: 4px 10px;
  border-radius: 999px;
  font-weight: 900;
  font-size: 12px;
}
.state-tag.running {
  color: #13945e;
  background: #eafaf1;
}
.state-tag.protect {
  color: #e07800;
  background: #fff3df;
}
.state-tag.fault,
.event-tag {
  color: #ef3d32;
  background: #ffe8e5;
}
.history-panel {
  min-height: 390px;
}
.history-chart {
  height: 332px;
  padding-top: 0;
  grid-template-columns: 170px minmax(0, 1fr);
  gap: 12px;
  align-items: stretch;
}
.history-scale {
  display: grid;
  grid-template-rows: repeat(4, 1fr);
  padding: 34px 0 28px;
}
.axis-block {
  position: relative;
  display: grid;
  grid-template-columns: 68px 38px minmax(0, 1fr);
  grid-template-rows: repeat(3, 1fr);
  align-items: center;
  column-gap: 8px;
  color: #63718a;
  font-size: 12px;
}
.axis-block strong {
  grid-row: 1 / 4;
  color: #526079;
  font-size: 12px;
  font-weight: 800;
}
.axis-block span {
  color: #718096;
  text-align: right;
}
.axis-block em {
  grid-column: 3;
  display: block;
  font-style: normal;
  font-weight: 700;
  line-height: 1.5;
}
.axis-block em::before {
  content: "";
  display: inline-block;
  width: 12px;
  height: 2px;
  margin-right: 6px;
  vertical-align: middle;
  background: currentColor;
}
.history-plot {
  position: relative;
  min-width: 0;
  padding-top: 28px;
}
.history-plot svg {
  width: 100%;
  height: 320px;
  overflow: visible;
}
.history-grid line {
  stroke: #e8eef7;
  stroke-width: 1;
}
.event-lines line {
  stroke: #cbdfff;
  stroke-width: 1.5;
  stroke-dasharray: 3 4;
}
.history-line {
  fill: none;
  stroke-width: 2.2;
  stroke-linecap: round;
  stroke-linejoin: round;
}
.history-point {
  stroke-width: 1.4;
  filter: drop-shadow(0 1px 1px rgba(42, 66, 110, 0.18));
}
.time-axis text {
  fill: #718096;
  font-size: 12px;
  text-anchor: middle;
}
.history-events {
  left: 18px;
  right: 30px;
  top: 0;
  height: 28px;
}
.history-events span {
  left: auto;
  transform: translateX(-50%);
  white-space: nowrap;
  box-shadow: 0 4px 12px rgba(48, 72, 112, 0.08);
}
.history-tip {
  right: 10%;
  top: 112px;
  min-width: 166px;
  gap: 7px;
  padding: 13px 15px;
  font-size: 12px;
}
.history-tip span {
  display: grid;
  grid-template-columns: 12px 1fr auto;
  align-items: center;
  gap: 6px;
  color: #33415f;
}
.history-tip i {
  width: 7px;
  height: 7px;
  border-radius: 50%;
}
.history-tip i.blue {
  background: #1f6dff;
}
.history-tip i.purple {
  background: #7c3aed;
}
.history-tip i.cyan {
  background: #06b6d4;
}
.history-tip i.green {
  background: #16a34a;
}
.history-tip i.orange {
  background: #f59e0b;
}
.history-tip b {
  color: #17233f;
}
.history-tip em {
  margin-top: 2px;
  color: #ef3d32;
  font-style: normal;
  font-weight: 900;
}
.quick-actions button::before {
  content: none;
  display: none;
}
.quick-icon {
  grid-row: 1 / 3;
  position: relative;
  width: 32px;
  height: 32px;
  display: grid;
  place-items: center;
  border-radius: 50%;
  background: #eef5ff;
  box-shadow: inset 0 0 0 1px #dbe8ff;
}
.success .quick-icon {
  background: #eafaf1;
  box-shadow: inset 0 0 0 1px #c9efd9;
}
.danger .quick-icon,
.solid .quick-icon {
  background: #fff0ee;
  box-shadow: inset 0 0 0 1px #ffd6d1;
}
.link-icon::before,
.link-icon::after {
  content: "";
  position: absolute;
  width: 11px;
  height: 7px;
  border: 2px solid #1f6dff;
  border-radius: 8px;
  transform: rotate(-35deg);
}
.link-icon::before {
  left: 6px;
  top: 10px;
}
.link-icon::after {
  right: 6px;
  bottom: 10px;
}
.play-icon::before {
  content: "";
  width: 0;
  height: 0;
  margin-left: 3px;
  border-top: 7px solid transparent;
  border-bottom: 7px solid transparent;
  border-left: 11px solid #19a873;
}
.stop-icon::before {
  content: "";
  width: 12px;
  height: 12px;
  border-radius: 3px;
  background: #ef3d32;
}
.reset-icon::before {
  content: "";
  width: 15px;
  height: 15px;
  border: 2px solid #1f6dff;
  border-left-color: transparent;
  border-radius: 50%;
  transform: rotate(-35deg);
}
.reset-icon::after {
  content: "";
  position: absolute;
  right: 8px;
  top: 7px;
  width: 0;
  height: 0;
  border-left: 5px solid #1f6dff;
  border-top: 4px solid transparent;
  border-bottom: 4px solid transparent;
}
.estop-icon::before {
  content: "";
  width: 14px;
  height: 14px;
  border: 3px solid #ef3d32;
  border-radius: 50%;
  box-sizing: border-box;
}
.ntp-shell {
  grid-template-rows: 78px minmax(0, 1fr) 88px 32px;
}
.dock-item {
  display: flex;
  align-items: center;
  justify-content: center;
  text-align: center;
}
.dock-item span,
.title-icon {
  display: none;
}
.diagnostic-layout {
  grid-template-columns: minmax(0, 1fr) 340px;
  align-items: start;
}
.diag-row {
  align-items: start;
}
.diag-row.top {
  grid-template-columns: minmax(0, 1fr) 320px;
}
.diag-row.bottom {
  grid-template-columns: minmax(0, 1fr) 320px;
}
.diagnostic-page .trend-card {
  padding: 14px 14px 8px;
}
.diagnostic-page .trend-chart {
  height: 176px;
}
.diagnostic-page .trend-head {
  min-height: 58px;
}
.mapping-list span {
  padding: 10px 0;
  border-bottom: 1px solid var(--line-soft);
}
.mapping-list span:last-child {
  border-bottom: 0;
}
.mapping-list .with-divider {
  border-bottom-color: #dbe5f2;
}
.step {
  position: relative;
}
.stepper .step:not(:last-child)::after,
.arrow-trace .step:not(:last-child)::after {
  content: "→";
  position: absolute;
  top: 17px;
  right: -10px;
  color: #9aa8bd;
  font-weight: 900;
}
.quick-footer {
  grid-template-columns: minmax(0, 1fr) 520px;
  gap: 12px;
  align-items: stretch;
  margin: 0 14px 6px;
  padding: 7px 14px;
  overflow: hidden;
}
.quick-section {
  gap: 5px;
}
.quick-section > strong,
.target-box > strong {
  font-size: 13px;
}
.quick-actions {
  grid-template-columns: repeat(5, minmax(104px, 1fr));
  gap: 10px;
}
.quick-actions button {
  height: 42px;
  grid-template-columns: 30px minmax(0, 1fr);
  padding: 0 10px;
  border-radius: 12px;
}
.quick-icon {
  width: 26px;
  height: 26px;
}
.quick-actions span {
  font-size: 14px;
}
.quick-actions small {
  font-size: 11px;
}
.target-box {
  grid-template-columns: auto auto auto 74px;
  gap: 10px;
  padding-left: 12px;
}
.target-box > strong {
  min-width: 150px;
}
.target-box > strong small {
  font-size: 10px;
  white-space: nowrap;
}
.target-box b {
  min-width: 66px;
  padding: 6px 10px;
}
.primary-action {
  height: 36px;
  padding: 0 18px;
}
.freeze-card {
  display: grid;
  gap: 12px;
}
.freeze-head {
  display: grid;
  grid-template-columns: 34px minmax(90px, auto) minmax(0, 1fr);
  align-items: center;
  gap: 10px;
}
.freeze-icon {
  width: 28px;
  height: 28px;
  display: grid;
  place-items: center;
  border-radius: 50%;
  background: #fff0ee;
  box-shadow: inset 0 0 0 1px #ffd5cf;
}
.freeze-icon::before {
  content: "";
  width: 13px;
  height: 13px;
  border-radius: 50%;
  border: 3px solid var(--red);
  box-sizing: border-box;
}
.freeze-head strong {
  display: inline-block;
  margin-right: 8px;
  font-size: 20px;
}
.freeze-head b {
  color: var(--red);
}
.freeze-meta {
  display: grid;
  grid-template-columns: auto auto;
  justify-content: end;
  gap: 4px 10px;
  color: #667189;
  font-size: 12px;
}
.freeze-meta em {
  color: #17233f;
  font-style: normal;
  font-weight: 900;
}
.freeze-meta small {
  grid-column: 1 / -1;
  color: #667189;
}
.freeze-action {
  justify-self: end;
  height: 30px;
  padding: 0 16px;
  border: 1px solid #bfd6ff;
  border-radius: 9px;
  color: #1f6dff;
  background: #fff;
  font-weight: 800;
}
.timeline-search {
  height: 34px;
  display: flex;
  align-items: center;
  gap: 8px;
  margin-bottom: 10px;
  padding: 0 12px;
  border: 1px solid var(--line-soft);
  border-radius: 11px;
  background: #fbfdff;
  color: #1f6dff;
  font-size: 12px;
  font-weight: 800;
}
.timeline-search input {
  min-width: 0;
  flex: 1;
  border: 0;
  outline: 0;
  background: transparent;
  color: #33415f;
}
.event-timeline.interactive {
  gap: 6px;
}
.event-timeline.interactive::before {
  left: 74px;
}
.event-item {
  border: 0;
  background: transparent;
  text-align: left;
  transition:
    transform 0.16s ease,
    background-color 0.16s ease,
    box-shadow 0.16s ease;
}
.event-item::before {
  left: 59px;
}
.event-item:hover,
.event-item.selected {
  transform: translateX(2px);
  background: #f7fbff;
  box-shadow: 0 8px 18px rgba(55, 82, 128, 0.08);
}
.event-item.selected.bad {
  background: #fff0ee;
}
.timeline-footer {
  display: flex;
  align-items: center;
  justify-content: space-between;
  margin-top: 10px;
  color: #667189;
  font-size: 12px;
}
.timeline-footer button {
  height: 30px;
  padding: 0 12px;
  border: 1px solid #cfe0ff;
  border-radius: 9px;
  color: #1f6dff;
  background: #fff;
  font-weight: 800;
}
.ntp-shell {
  grid-template-rows: 78px minmax(0, 1fr) 104px 34px;
}
.page-scroll {
  overflow-y: auto;
  overflow-x: hidden;
}
.diagnostic-layout {
  grid-template-columns: minmax(0, 1fr) 330px;
  gap: 12px;
  align-items: start;
}
.diagnostic-center {
  grid-template-columns: minmax(0, 1fr) 630px;
  gap: 12px;
  align-items: start;
}
.diagnostic-page .diag-row {
  display: contents;
}
.diagnostic-page .trend-chart {
  height: 238px;
}
.diagnostic-page .trend-head {
  min-height: 54px;
}
.diagnostic-right {
  gap: 12px;
}
.diagnostic-right .panel-card {
  min-width: 0;
  padding: 14px;
  overflow: hidden;
}
.mapping-list span {
  display: grid;
  grid-template-columns: 92px minmax(0, 1fr);
  align-items: center;
  gap: 10px;
}
.mapping-list strong {
  justify-self: end;
  min-width: 0;
  text-align: right;
  white-space: normal;
  word-break: break-word;
}
.stepper .step:not(:last-child)::after,
.arrow-trace .step:not(:last-child)::after {
  content: "\2192";
}
.log-layout {
  grid-template-columns: minmax(0, 1fr) 340px;
  gap: 12px;
  align-items: start;
}
.logs-page .history-trend-card {
  align-self: start;
  min-height: 314px;
}
.logs-page .history-trend-chart {
  height: 276px;
}
.log-bottom {
  grid-template-columns: minmax(0, 1fr) minmax(0, 1fr);
  gap: 12px;
  align-items: start;
}
.logs-page .freeze-card,
.logs-page .panel-card {
  min-height: 0;
}
.logs-page .freeze-grid span,
.logs-page .setting-list span {
  padding: 9px 10px;
}
.quick-footer {
  grid-template-columns: minmax(0, 1fr) 560px;
  gap: 14px;
  margin: 0 14px 8px;
  padding: 10px 14px;
}
.quick-section {
  gap: 7px;
}
.quick-actions {
  grid-template-columns: repeat(5, minmax(116px, 1fr));
  gap: 10px;
}
.quick-actions button {
  height: 54px;
  grid-template-columns: 36px minmax(0, 1fr);
  padding: 0 12px;
}
.quick-icon {
  width: 32px;
  height: 32px;
}
.quick-actions span {
  font-size: 15px;
}
.quick-actions small {
  font-size: 12px;
}
.target-box {
  grid-template-columns: minmax(136px, auto) auto auto 78px;
  gap: 12px;
  padding-left: 14px;
}
.primary-action {
  height: 40px;
}
.diagnostic-topline {
  position: relative;
  padding-right: 462px;
}
.diagnostic-topline > .panel-card {
  position: absolute;
  top: 0;
  right: 0;
  width: 450px;
  min-width: 0;
  height: 260px;
  padding: 14px 16px;
  overflow: visible;
}
.diagnostic-topline .mapping-list {
  height: calc(100% - 34px);
  display: grid;
  grid-template-rows: repeat(6, minmax(0, 1fr));
  gap: 0;
}
.diagnostic-topline .mapping-list span {
  min-height: 0;
  padding: 0;
  border-bottom: 1px solid var(--line-soft);
  font-size: 15.5px;
}
.diagnostic-topline .mapping-list span:last-child {
  border-bottom: 0;
}
.diagnostic-topline .mapping-list b {
  color: #5f6d84;
  font-weight: 800;
}
.diagnostic-topline .mapping-list strong {
  font-weight: 900;
}
.diagnostic-page .diagnostic-stats {
  gap: 12px;
  align-items: start;
}
.diagnostic-page .diagnostic-stats .summary-card {
  position: relative;
  height: 82px;
  min-height: 82px;
  align-self: start;
  display: grid;
  grid-template-columns: 46px minmax(0, 1fr);
  align-content: center;
  column-gap: 12px;
  padding: 12px 14px;
}
.diagnostic-page .diagnostic-stats .summary-card::before {
  content: "";
  position: absolute;
  left: 16px;
  top: 50%;
  width: 42px;
  height: 42px;
  transform: translateY(-50%);
  border-radius: 14px;
  background: #eef5ff;
  box-shadow: inset 0 0 0 1px #dbe8ff;
}
.diagnostic-page .diagnostic-stats .summary-card::after {
  content: "";
  position: absolute;
  left: 25px;
  top: 50%;
  width: 24px;
  height: 24px;
  transform: translateY(-50%);
  border: 0;
  border-radius: 0;
  background: var(--summary-icon) center / contain no-repeat;
}
.diagnostic-page .diagnostic-stats .summary-card:nth-child(1) {
  --summary-icon: url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%231f6dff' stroke-width='2.2' stroke-linecap='round' stroke-linejoin='round'%3E%3Crect x='6' y='5' width='12' height='16' rx='2'/%3E%3Cpath d='M9 5a3 3 0 0 1 6 0'/%3E%3Cpath d='M9 12h6M9 16h4'/%3E%3C/svg%3E");
}
.diagnostic-page .diagnostic-stats .summary-card:nth-child(2)::before {
  background: #fff6eb;
  box-shadow: inset 0 0 0 1px #ffe0b8;
}
.diagnostic-page .diagnostic-stats .summary-card:nth-child(2) {
  --summary-icon: url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23f59e0b' stroke-width='2.2' stroke-linecap='round' stroke-linejoin='round'%3E%3Cpath d='M6 3h12M6 21h12M8 3c0 5 8 5 8 9s-8 4-8 9M16 3c0 5-8 5-8 9s8 4 8 9'/%3E%3C/svg%3E");
}
.diagnostic-page .diagnostic-stats .summary-card:nth-child(3) {
  --summary-icon: url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%231f6dff' stroke-width='2.2' stroke-linecap='round' stroke-linejoin='round'%3E%3Ccircle cx='12' cy='12' r='8'/%3E%3Cpath d='M12 7v5l3 2'/%3E%3C/svg%3E");
}
.diagnostic-page .diagnostic-stats .summary-card:nth-child(4) {
  --summary-icon: url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%231f6dff' stroke-width='2.2' stroke-linecap='round' stroke-linejoin='round'%3E%3Ccircle cx='12' cy='12' r='8'/%3E%3Cpath d='M9 12h6M13 8l4 4-4 4'/%3E%3C/svg%3E");
}
.diagnostic-page .diagnostic-stats .summary-card span,
.diagnostic-page .diagnostic-stats .summary-card strong,
.diagnostic-page .diagnostic-stats .summary-card p {
  grid-column: 2;
}
.diagnostic-page .diagnostic-stats .summary-card strong {
  margin: 2px 0 4px;
  font-size: 18px;
}
.diagnostic-layout {
  grid-template-columns: minmax(0, 1fr) 450px;
}
.diagnostic-center {
  gap: 10px;
}
.diagnostic-right {
  gap: 10px;
  padding-top: 190px;
}
.diagnostic-right .panel-card {
  overflow: visible;
}
.diagnostic-right > .panel-card:first-child .protect-grid span {
  min-height: 52px;
  padding: 10px 12px;
}
.diagnostic-page .trend-card {
  border-radius: 15px;
}
.diagnostic-page .voltage-wide .trend-chart,
.diagnostic-page .current-wide .trend-chart {
  height: 360px;
}
.diagnostic-page .temperature-small .trend-chart {
  height: 360px;
}
.diagnostic-page .start-matrix-slot {
  height: 455px;
  min-height: 360px;
  align-self: start;
}
.diagnostic-page .start-matrix-slot > .panel-card {
  height: 100%;
}
.diagnostic-page .start-matrix-slot .data-table {
  height: auto;
  font-size: 14px;
}
.diagnostic-page .start-matrix-slot .result-pill {
  font-size: 13px;
}
@media (max-width: 1500px) {
  .top-actions .status-pill:nth-child(3),
  .search-box {
    display: none;
  }
  .overview-page,
  .diagnostic-layout,
  .log-layout {
    grid-template-columns: 1fr;
  }
  .settings-layout {
    grid-template-columns: 1fr 1fr;
  }
  .quick-footer {
    grid-template-columns: 1fr;
  }
}
@media (max-width: 1180px) {
  .ntp-shell {
    overflow: auto;
    grid-template-rows: auto auto auto auto;
  }
  .topbar,
  .workbench,
  .quick-footer,
  .status-footer {
    width: 1180px;
  }
}
</style>
