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
        <span :class="['status-pill', topSerialStatusClass]"><i></i>{{ topSerialStatusText }}</span
        ><span class="status-pill">{{ topRefreshStatusText }}</span
        ><span class="status-pill">{{ topClockText }}</span>
        <label class="search-box"
          ><span>搜索</span><input placeholder="参数 / 告警 / 功能" /></label
        ><button class="icon-button" type="button">告警 {{ topAlertCount }}</button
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
                    <span>运行结论</span><strong>{{ overviewVerdictText }}</strong>
                    <p>{{ overviewVerdictNote }}</p>
                    <div class="runtime-meta">
                      <b>启动计时</b><strong>{{ startupTimerText }}</strong>
                      <small>{{ startupTimerHint }}</small>
                    </div>
                    <div class="tag-row">
                      <em v-for="tag in overviewStatusTags" :key="tag">{{ tag }}</em>
                    </div>
                  </div>
                </article>
                <article
                  v-for="metric in overviewKeyMetrics"
                  :key="metric.name"
                  class="metric-card"
                >
                  <span class="metric-symbol" :class="`metric-symbol--${metric.icon}`">
                    <svg
                      v-if="metric.icon === 'voltage'"
                      viewBox="0 0 24 24"
                      aria-hidden="true"
                    >
                      <path d="M13 2 6 13h4l-1 9 9-13h-5l0-7Z" />
                    </svg>
                    <svg
                      v-else-if="metric.icon === 'current'"
                      viewBox="0 0 24 24"
                      aria-hidden="true"
                    >
                      <path d="M3 15c2.5-6 5.5-6 8 0s5.5 6 8 0" />
                      <path d="M17 9h2v6h-2" />
                    </svg>
                    <svg
                      v-else-if="metric.icon === 'dcdc'"
                      viewBox="0 0 24 24"
                      aria-hidden="true"
                    >
                      <rect x="4" y="7" width="12" height="10" rx="3" />
                      <path d="M18 10h2m-2 4h2" />
                      <path d="M10 9l-2 4h3l-1 4 4-6h-3l1-2Z" />
                    </svg>
                    <svg
                      v-else-if="metric.icon === 'temperature'"
                      viewBox="0 0 24 24"
                      aria-hidden="true"
                    >
                      <path d="M10 5a2 2 0 1 1 4 0v7.4a4.5 4.5 0 1 1-4 0V5Z" />
                      <path d="M12 8v7" />
                    </svg>
                    <svg
                      v-else-if="metric.icon === 'pressure'"
                      viewBox="0 0 24 24"
                      aria-hidden="true"
                    >
                      <path d="M5 16a7 7 0 1 1 14 0" />
                      <path d="M12 13l4-4" />
                      <path d="M12 13l2.5-1.2" />
                    </svg>
                    <svg v-else viewBox="0 0 24 24" aria-hidden="true">
                      <path d="M12 4c1 0 1.7 1.4 1 2.4l-.2.3 2.8 2.1a3 3 0 0 1 3.8 3.7l2.4 1.1c1 .5 1 2-.1 2.5l-.3.1-2.5 1.2a3 3 0 0 1-3.6 3.7l-1.8 2.6c-.6.9-2 .8-2.5-.1l-.1-.3-1.3-2.7a3 3 0 0 1-3.7-3.8l-2.4-1.1c-1-.5-1-2 .1-2.5l.3-.1 2.5-1.2a3 3 0 0 1 3.6-3.7l1.8-2.6c.4-.6.9-.9 1.4-.9Z" />
                      <circle cx="12" cy="14" r="2.2" />
                    </svg>
                  </span>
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
                    <p>数据来自系统状态 / 事件码，非原始文本。</p>
                  </div>
                  <span>当前：{{ startupSummaryHeadline }}</span>
                </div>
                <div class="stepper">
                  <div
                    v-for="step in overviewStartupSteps"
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
                    <p>当前版本 SW {{ softwareVersionDisplayText }}</p>
                  </div>
                  <button type="button" disabled title="OTA功能待接入">›</button>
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
                <button type="button" disabled title="功能待接入">抓取快照</button
                ><button type="button" disabled title="功能待接入">暂停刷新</button
                ><button type="button" disabled title="功能待接入">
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
                  >日志策略：启动阶段1s快照 · 稳态5s快照 · 故障自动冻结前10s/后30s</small
                >
              </div>
              <div class="tool-row">
                <button class="log-tool time-range" type="button" disabled title="功能待接入">
                  <el-icon><Calendar /></el-icon><span>选择时间段</span><i>▾</i></button
                ><button class="log-tool" type="button" disabled title="功能待接入">
                  <el-icon><Download /></el-icon><span>导出CSV</span></button
                ><button class="log-tool" type="button" disabled title="功能待接入">
                  <el-icon><Upload /></el-icon><span>导出诊断包</span></button
                ><button class="log-tool" type="button" disabled title="功能待接入">
                  <el-icon><FolderOpened /></el-icon><span>载入历史文件</span>
                </button>
              </div>
            </div>
            <div class="logs-main-grid">
              <div class="logs-primary">
                <div class="log-stats">
                  <article
                    v-for="item in logStats"
                    :key="item.label"
                    class="summary-card"
                  >
                    <span class="stat-icon" :class="item.tone">
                      <el-icon><component :is="item.icon" /></el-icon>
                    </span>
                    <span>{{ item.label }}</span
                    ><strong>{{ item.value }}</strong>
                    <p>{{ item.note }}</p>
                  </article>
                  <article class="panel-card log-filter-card">
                    <div class="log-tabs">
                      <button
                        v-for="item in logFilters"
                        :key="item.key"
                        type="button"
                        :class="{ active: activeLogFilter === item.key }"
                        @click="activeLogFilter = item.key"
                      >
                        {{ item.label }}
                      </button>
                    </div>
                  </article>
                </div>
                <HistoryTrendChart />
                <div class="log-bottom"><FreezeCard /><RecordPolicyCard /></div>
              </div>
              <EventTimelineCard />
            </div>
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
                <button type="button" disabled title="功能待接入">
                  读取设备配置</button
                ><button class="primary" type="button" disabled title="功能待接入">
                  保存到设备</button
                ><button type="button" @click="handleRestoreSettingsDefaults">恢复默认</button
                ><button type="button" disabled title="功能待接入">导出配置</button
                ><span class="warn-pill">未保存更改 0</span>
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
                  <label>
                    协议
                    <el-select v-model="protocol" size="large">
                      <el-option label="Modbus RTU" value="modbus" />
                    </el-select>
                  </label>
                  <label>
                    串口链路
                    <el-select v-model="serialLink" size="large">
                      <el-option label="串口转485" value="485" />
                    </el-select>
                  </label>
                  <label>
                    <span class="field-label">波特率</span>
                    <div class="field-control field-control--solo">
                      <el-select v-model="baudRate" size="large">
                        <el-option label="9600" value="9600" />
                      </el-select>
                    </div>
                  </label>
                  <label>
                    <span class="field-label">数据位</span>
                    <div class="field-control field-control--solo">
                      <el-select v-model="dataBits" size="large">
                        <el-option label="8" value="8" />
                      </el-select>
                    </div>
                  </label>
                  <label>
                    <span class="field-label">停止位</span>
                    <div class="field-control field-control--solo">
                      <el-select v-model="stopBits" size="large">
                        <el-option label="1" value="1" />
                      </el-select>
                    </div>
                  </label>
                  <label>
                    <span class="field-label">轮询周期</span>
                    <div class="field-control">
                      <el-input-number
                        v-model="pollInterval"
                        :min="0.2"
                        :max="5"
                        :step="0.1"
                        size="large"
                      />
                      <span class="field-unit">s</span>
                    </div>
                  </label>
                  <label>
                    <span class="field-label">设备ID</span>
                    <div class="field-control field-control--solo">
                      <el-input v-model="deviceId" size="large" />
                    </div>
                  </label>
                </div>
                <div class="action-line">
                  <span>低速链路建议仅刷新关键诊断量</span
                  ><button type="button" @click="handleSerialConnect">
                    测试连接
                  </button
                  ><button
                    class="primary-action"
                    type="button"
                    :disabled="communicationApplyBusy"
                    @click="handleApplyCommunicationSettings"
                  >
                    {{ communicationApplyBusy ? "应用中..." : "应用通信设置" }}
                  </button>
                </div>
              </article>
              <article class="panel-card target-settings">
                <h2>目标参数</h2>
                <div class="form-grid two">
                  <label>
                    <span class="field-label">目标电压</span>
                    <div class="field-control">
                      <el-input-number
                        v-model="targetVoltage"
                        :min="0"
                        :max="80"
                        :step="0.1"
                        size="large"
                      />
                      <span class="field-unit">V</span>
                    </div>
                  </label>
                  <label>
                    <span class="field-label">目标电流</span>
                    <div class="field-control">
                      <el-input-number
                        v-model="targetCurrent"
                        :min="0"
                        :max="20"
                        :step="0.1"
                        size="large"
                      />
                      <span class="field-unit">A</span>
                    </div>
                  </label>
                  <label>
                    <span class="field-label">默认风扇占空比</span>
                    <div class="field-control">
                      <el-input-number
                        v-model="fanDuty"
                        :min="0"
                        :max="100"
                        size="large"
                      />
                      <span class="field-unit">%</span>
                    </div>
                  </label>
                  <label>
                    <span class="field-label">DCDC模式</span>
                    <div class="field-control field-control--solo">
                      <el-select v-model="dcdcMode" size="large">
                        <el-option label="恒压模式" value="cv" />
                      </el-select>
                    </div>
                  </label>
                </div>
                <div class="action-line">
                  <button
                    class="primary-action"
                    type="button"
                    :disabled="targetApplyBusy"
                    @click="handleApplyTargetSettings"
                  >
                    {{ targetApplyBusy ? "应用中..." : "应用目标参数" }}
                  </button
                  ><button type="button" @click="handleResetTargetDefaults">
                    写入默认值
                  </button>
                </div>
              </article>
              <article class="panel-card cloud-settings">
                <h2>云端 / 4G预留 <em>Mode: 未启用</em></h2>
                <div class="form-grid two">
                  <label>
                    <span class="field-label">API地址</span>
                    <div class="field-control field-control--solo">
                      <el-input v-model="apiUrl" size="large" />
                    </div>
                  </label>
                  <label>
                    <span class="field-label">设备编号</span>
                    <div class="field-control field-control--solo">
                      <el-input v-model="cloudDeviceId" size="large" />
                    </div>
                  </label>
                  <label>
                    <span class="field-label">上报周期</span>
                    <div class="field-control">
                      <el-input-number
                        v-model="cloudPeriod"
                        :min="1"
                        :max="60"
                        size="large"
                      />
                      <span class="field-unit">s</span>
                    </div>
                  </label>
                  <label>
                    <span class="field-label">异常确认</span>
                    <div class="field-control field-control--solo">
                      <el-select v-model="cloudAck" size="large">
                        <el-option label="异常确认" value="ack" />
                      </el-select>
                    </div>
                  </label>
                </div>
                <div class="chip-row">
                  <span>MQTT/HTTP预留</span
                  ><span class="warn">Token未配置</span>
                </div>
                <button type="button" disabled title="功能待接入">
                  配置云端接入
                </button>
              </article>
              <article class="panel-card protect-settings">
                <h2>保护阈值<em>修改需二次确认</em></h2>
                <div class="form-grid five">
                  <label>
                    电堆过压保护
                    <el-input-number
                      v-model="pileOverVoltage"
                      size="large"
                    />
                    V
                  </label>
                  <label>
                    电堆欠压告警
                    <el-input-number
                      v-model="pileLowVoltage"
                      size="large"
                    />
                    V
                  </label>
                  <label>
                    温度上限
                    <el-input-number
                      v-model="tempLimit"
                      size="large"
                    />
                    °C
                  </label>
                  <label>
                    供氢压力下限
                    <el-input-number
                      v-model="pressureLow"
                      size="large"
                    />
                    kPa
                  </label>
                  <label>
                    通信超时
                    <el-input-number
                      v-model="commTimeout"
                      size="large"
                    />
                    s
                  </label>
                </div>
                <div class="action-line">
                  <button
                    class="danger-outline"
                    type="button"
                    disabled
                    title="功能待接入"
                  >
                    申请修改
                  </button
                  ><button type="button" disabled title="功能待接入">
                    查看当前阈值
                  </button>
                </div>
              </article>
              <article class="panel-card log-policy">
                <h2>日志策略</h2>
                <div class="form-grid four">
                  <label>
                    <span class="field-label">启动阶段快照</span>
                    <div class="field-control">
                      <el-input-number
                        v-model="logStart"
                        size="large"
                      />
                      <span class="field-unit">s</span>
                    </div>
                  </label>
                  <label>
                    <span class="field-label">稳态运行快照</span>
                    <div class="field-control">
                      <el-input-number
                        v-model="logStable"
                        size="large"
                      />
                      <span class="field-unit">s</span>
                    </div>
                  </label>
                  <label>
                    <span class="field-label">故障冻结帧</span>
                    <div class="field-control field-control--solo">
                      <el-select v-model="freezeWindow" size="large">
                        <el-option label="前10s / 后30s" value="10-30" />
                      </el-select>
                    </div>
                  </label>
                  <label>
                    <span class="field-label">本地日志缓存上限</span>
                    <div class="field-control">
                      <el-input-number
                        v-model="cacheHours"
                        size="large"
                      />
                      <span class="field-unit">h</span>
                    </div>
                  </label>
                </div>
                <div class="action-line">
                  <button
                    class="primary-action"
                    type="button"
                    disabled
                    title="功能待接入"
                  >
                    应用日志策略
                  </button
                  ><button type="button" disabled title="功能待接入">
                    清理本地缓存
                  </button>
                </div>
              </article>
              <article class="panel-card device-card">
                <h2>设备信息 / 维护</h2>
                <div class="setting-list">
                  <span>设备ID <strong>{{ deviceRuntimeIdText }}</strong></span
                  ><span>硬件版本 <strong>HW {{ hardwareVersionDisplayText }}</strong></span
                  ><span>软件版本 <strong>SW {{ softwareVersionDisplayText }}</strong></span
                  ><span>协议版本 <strong>{{ protocolVersionDisplayText }}</strong></span
                  ><span>OTA状态<strong>未升级</strong></span>
                </div>
                <div class="action-line">
                  <button type="button" disabled title="功能待接入">检查OTA</button
                  ><button type="button" disabled title="功能待接入">
                    导入固件</button
                  ><button
                    class="danger-outline"
                    type="button"
                    disabled
                    title="功能待接入"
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
          <button
            type="button"
            class="serial-connect-button"
            :data-status="serialStatusText"
            :title="serialDebugTitle"
            :class="{ connected: serialConnectionState === 'connected' }"
            @click="handleSerialConnect"
          >
            <i class="quick-icon link-icon"></i><span>连接</span
            ><small>{{ serialStatusText }}</small></button
          ><button
            type="button"
            class="success"
            :disabled="controlCommandBusy != null"
            @click="handleSystemControlCommand('poweron')"
          >
            <i class="quick-icon play-icon"></i><span>开机</span
            ><small>启动系统</small></button
          ><button
            type="button"
            class="danger"
            :disabled="controlCommandBusy != null"
            @click="handleSystemControlCommand('shutdown')"
          >
            <i class="quick-icon stop-icon"></i><span>关机</span
            ><small>停止系统</small></button
          ><button
            type="button"
            :disabled="controlCommandBusy != null"
            @click="handleSystemControlCommand('reset')"
          >
            <i class="quick-icon reset-icon"></i><span>复位</span
            ><small>系统复位</small></button
          ><button
            type="button"
            class="danger solid"
            :disabled="controlCommandBusy != null"
            @click="handleSystemControlCommand('emergencyStop')"
          >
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
        ><button
          class="primary-action"
          type="button"
          :disabled="targetApplyBusy"
          @click="handleApplyTargetSettings"
        >
          {{ targetApplyBusy ? "应用中..." : "应用" }}
        </button>
      </div>
    </footer>
    <div class="status-footer">
      <span>通信状态：<b>{{ serialStatusText }}</b></span
      ><span>协议：{{ protocol.toUpperCase() }} RTU</span><span>设备ID：{{ deviceRuntimeIdText }}</span
      ><span>波特率：{{ baudRate }}</span><span>硬件版本：HW {{ hardwareVersionDisplayText }}</span
      ><span>软件版本：SW {{ softwareVersionDisplayText }}</span><span>数据刷新：{{ pollInterval.toFixed(1) }}s</span>
    </div>
  </div>
</template>

<script setup lang="ts">
import { computed, defineComponent, h, onBeforeUnmount, onMounted, reactive, ref } from "vue";
import { ElIcon, ElMessage } from "element-plus";
import {
  Calendar,
  CollectionTag,
  Coin,
  Document,
  Download,
  Flag,
  FolderOpened,
  Position,
  Search,
  Upload,
  WarningFilled,
} from "@element-plus/icons-vue";
import {
  connectBrowserSerial,
  disconnectBrowserSerial,
  isBrowserSerialSupported,
  sendBrowserSerialWriteRegisters,
  subscribeRealtimeSnapshots,
  subscribeSerialConnection,
  subscribeSerialFrames,
  type ModbusRealtimeSnapshot,
  type SerialConnectionState,
} from "../../api/deviceApi";
import HistoryTrendChart from "../../components/HistoryTrendChart.vue";
import TrendChart from "../../components/TrendChart.vue";
import { formatSystemErrorCode, systemErrorCodeMap } from "../../protocol/diagnosticMaps";

type PageKey = "overview" | "diagnostic" | "logs" | "settings";
type ResultState = "pass" | "wait" | "fail";
type LogFilterKey = "all" | "event" | "warning" | "fault" | "operation";
type TableRow = Record<string, string>;

const activePage = ref<PageKey>("overview");
const activeLogFilter = ref<LogFilterKey>("all");
const timelineSearchQuery = ref("");
const targetVoltage = ref(54.0);
const targetCurrent = ref(20.0);
const pollInterval = ref(0.5);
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
const serialConnectionState = ref<SerialConnectionState>(
  isBrowserSerialSupported() ? "idle" : "unsupported",
);
const serialErrorMessage = ref("");
const lastSerialFrameHex = ref("");
const lastSerialFrameAt = ref("");
const lastSerialFrameTimestamp = ref<number | null>(null);
const realtimeSnapshot = ref<ModbusRealtimeSnapshot | null>(null);
const wallClockMs = ref(Date.now());
const stateEnteredAt = ref<number | null>(null);
const lastTransitionText = ref("--");
const currentStateDurationText = ref("--");
const lastNonZeroFaultCode = ref(0);
const protectionTriggerCount = ref(0);
const lastProtectionSource = ref("无");
const resetStatusText = ref("未复位");
const hasRealtimeChartData = ref(false);
const controlCommandBusy = ref<string | null>(null);
const targetApplyBusy = ref(false);
const communicationApplyBusy = ref(false);
const startupTimerArmed = ref(false);
const startupTimerStartedAt = ref<number | null>(null);
const startupTimerLastDurationMs = ref<number | null>(null);

const chartHistoryWindowMs = 10 * 60 * 1000;
const legacyFaultTextMap: Record<number, string> = {
  9: "氢气供压不足",
  12: "电压过压",
};
const pages: Array<{ key: PageKey; label: string; mark: string }> = [
  { key: "overview", label: "总览", mark: "总" },
  { key: "diagnostic", label: "诊断", mark: "诊" },
  { key: "logs", label: "日志", mark: "志" },
  { key: "settings", label: "设置", mark: "设" },
];

const voltageChart = reactive({
  title: "电压实时曲线",
  subtitle: "系统电压 / 电堆电压",
  unit: "V",
  categories: [] as string[],
  timestamps: [] as number[],
  yMin: 15,
  yMax: 60,
  yInterval: 5,
  thresholds: [
    { name: "目标", value: 54, color: "#f59e0b" },
    { name: "保护", value: 58, color: "#ef4444" },
  ],
  series: [
    {
      name: "系统电压",
      color: "#1f6dff",
      data: [] as number[],
    },
    {
      name: "电堆电压",
      color: "#7c3aed",
      data: [] as number[],
    },
  ],
});
const currentChart = reactive({
  title: "电流实时曲线",
  subtitle: "系统电流 / 电堆电流",
  unit: "A",
  categories: [] as string[],
  timestamps: [] as number[],
  yMin: 0,
  yMax: 10,
  yInterval: 2,
  thresholds: [
    { name: "目标", value: 20, color: "#f59e0b" },
    { name: "保护", value: 25, color: "#ef4444" },
  ],
  series: [
    {
      name: "系统电流",
      color: "#1f6dff",
      data: [] as number[],
    },
    {
      name: "电堆电流",
      color: "#7c3aed",
      data: [] as number[],
    },
  ],
});
const temperatureChart = reactive({
  title: "温度实时曲线",
  subtitle: "电堆温度",
  unit: "°C",
  categories: [] as string[],
  timestamps: [] as number[],
  yMin: 0,
  yMax: 100,
  yInterval: 10,
  series: [
    {
      name: "电堆温度",
      color: "#16a34a",
      data: [] as number[],
    },
  ],
});
const metricSparkPointLimit = 10;
const pressureSparkHistory = ref<number[]>([]);
const fanSparkHistory = ref<number[]>([]);
const getFaultText = (code: number): string => {
  if (code === 0) return "\u65e0\u6545\u969c";
  return legacyFaultTextMap[code] || systemErrorCodeMap[code] || `\u672a\u77e5\u6545\u969c(${code})`;
};

const formatFaultCodeLabel = (code: number): string => {
  if (code === 0) return "\u65e0\u6545\u969c (0x00)";
  if (legacyFaultTextMap[code]) {
    return `${code.toString().padStart(3, "0")} \u2192 ${legacyFaultTextMap[code]}`;
  }
  return formatSystemErrorCode(code);
};

const getProtectionSourceText = (faultText: string): string => {
  if (faultText === "\u65e0\u6545\u969c") return "\u65e0";
  if (faultText.includes("\u8fc7\u538b")) return "\u7535\u538b\u4fdd\u62a4";
  if (faultText.includes("\u6b20\u538b")) return "\u6b20\u538b\u4fdd\u62a4";
  if (faultText.includes("\u8fc7\u6e29")) return "\u6e29\u5ea6\u4fdd\u62a4";
  if (faultText.includes("\u4f9b\u538b")) return "\u4f9b\u538b\u4fdd\u62a4";
  return faultText;
};

const formatDurationText = (durationMs: number): string =>
  `${Math.max(0, durationMs / 1000).toFixed(1)}s`;

const formatElapsedTimerText = (durationMs: number): string => {
  const totalSeconds = Math.max(0, Math.floor(durationMs / 1000));
  const hours = Math.floor(totalSeconds / 3600);
  const minutes = Math.floor((totalSeconds % 3600) / 60);
  const seconds = totalSeconds % 60;
  const pad = (value: number) => value.toString().padStart(2, "0");
  return `${pad(hours)}:${pad(minutes)}:${pad(seconds)}`;
};

const formatDateTimeLabel = (timestampMs: number): string => {
  const date = new Date(timestampMs);
  const pad = (value: number) => value.toString().padStart(2, "0");
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}`;
};

const formatTimeLabel = (receivedAt: number): string => {
  const date = new Date(receivedAt);
  const pad = (value: number, size = 2) => value.toString().padStart(size, "0");
  const base = `${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}`;
  if (pollInterval.value < 1) {
    return `${base}.${pad(Math.floor(date.getMilliseconds() / 10), 2)}`;
  }
  return base;
};

const topSerialStatusClass = computed(() => {
  if (serialConnectionState.value === "connected") {
    if (!lastSerialFrameTimestamp.value) return "is-warn";
    const staleThresholdMs = Math.max(2500, Math.round(Number(pollInterval.value) * 3000));
    return wallClockMs.value - lastSerialFrameTimestamp.value <= staleThresholdMs
      ? "is-connected"
      : "is-warn";
  }

  if (serialConnectionState.value === "error") return "is-error";
  if (serialConnectionState.value === "connecting") return "is-warn";
  return "is-idle";
});

const topSerialStatusText = computed(() => {
  const prefix = `串口/${serialLink.value}`;
  switch (serialConnectionState.value) {
    case "connecting":
      return `${prefix} 连接中`;
    case "connected":
      if (!lastSerialFrameTimestamp.value) return `${prefix} 已连接·等待数据`;
      return topSerialStatusClass.value === "is-connected"
        ? `${prefix} 已连接`
        : `${prefix} 已连接·无新帧`;
    case "disconnecting":
      return `${prefix} 断开中`;
    case "error":
      return `${prefix} 连接异常`;
    case "unsupported":
      return `${prefix} 浏览器不支持`;
    default:
      return `${prefix} 未连接`;
  }
});

const topRefreshStatusText = computed(() => {
  if (lastSerialFrameAt.value) return `最近帧 ${lastSerialFrameAt.value}`;
  return `轮询 ${pollInterval.value.toFixed(1)}s`;
});

const topClockText = computed(() => formatDateTimeLabel(wallClockMs.value));
const topAlertCount = computed(() => overviewAlerts.value.length);
const deviceRuntimeIdText = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return deviceId.value;
  if (snapshot.deviceIdHigh === 0 && snapshot.deviceIdLow <= 0xff) {
    return snapshot.deviceIdLow.toString(16).toUpperCase().padStart(2, "0");
  }
  return `${snapshot.deviceIdHigh.toString(16).toUpperCase().padStart(4, "0")}-${snapshot.deviceIdLow.toString(16).toUpperCase().padStart(4, "0")}`;
});
const hardwareVersionDisplayText = computed(
  () => realtimeSnapshot.value?.hardwareVersionText ?? "V1.0",
);
const softwareVersionDisplayText = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return "V2.1.0";
  if (snapshot.softwareVersionHigh <= 99 && snapshot.softwareVersionLow <= 9999) {
    return `V${snapshot.softwareVersionHigh}.${snapshot.softwareVersionLow}`;
  }
  return snapshot.softwareVersionText;
});
const protocolVersionDisplayText = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return "Modbus v4";
  return snapshot.payloadSupported ? "Modbus v4" : "Modbus 未识别";
});
const startupTimerText = computed(() => {
  if (startupTimerStartedAt.value != null) {
    return formatElapsedTimerText(wallClockMs.value - startupTimerStartedAt.value);
  }
  if (startupTimerLastDurationMs.value != null) {
    return formatElapsedTimerText(startupTimerLastDurationMs.value);
  }
  if (startupTimerArmed.value) {
    return "等待建压";
  }
  return "--";
});
const startupTimerHint = computed(() => {
  if (startupTimerStartedAt.value != null) {
    return "点击开机后，电堆电压大于 18V 开始计时";
  }
  if (startupTimerArmed.value) {
    return "已收到开机操作，等待电堆电压大于 18V";
  }
  return "未开始计时";
});
const getActiveFaultCode = (snapshot: ModbusRealtimeSnapshot | null): number => {
  if (!snapshot) return 0;
  return snapshot.currentFaultCode || 0;
};

const hasBitFlag = (value: number | null | undefined, bitIndex: number): boolean =>
  value != null && ((value >> bitIndex) & 0x0001) === 0x0001;

const resetChartSeries = (
  chart: { categories: string[]; timestamps: number[]; series: Array<{ data: number[] }> },
): void => {
  chart.categories.splice(0, chart.categories.length);
  chart.timestamps.splice(0, chart.timestamps.length);
  chart.series.forEach((series) => {
    series.data.splice(0, series.data.length);
  });
};

const pushChartPoint = (
  chart: { categories: string[]; timestamps: number[]; series: Array<{ data: number[] }> },
  timeLabel: string,
  timestampMs: number,
  values: number[],
): void => {
  chart.categories.push(timeLabel);
  chart.timestamps.push(timestampMs);
  chart.series.forEach((series, index) => {
    series.data.push(values[index] ?? 0);
  });

  const cutoffTimestamp = timestampMs - chartHistoryWindowMs;
  while (chart.timestamps.length && chart.timestamps[0]! < cutoffTimestamp) {
    chart.timestamps.shift();
    chart.categories.shift();
    chart.series.forEach((series) => {
      series.data.shift();
    });
  }
};

const getAxisStep = (range: number): number => {
  if (range <= 3) return 0.5;
  if (range <= 8) return 1;
  if (range <= 16) return 2;
  if (range <= 35) return 5;
  if (range <= 80) return 10;
  if (range <= 200) return 20;
  return 50;
};

const roundAxisValue = (
  value: number,
  step: number,
  direction: "down" | "up",
): number => {
  const ratio = value / step;
  const rounded = direction === "down" ? Math.floor(ratio) : Math.ceil(ratio);
  return Number((rounded * step).toFixed(2));
};

const updateChartAxisRange = (
  chart: {
    yMin: number;
    yMax: number;
    yInterval?: number;
    series: Array<{ data: number[] }>;
  },
  options: {
    minSpan: number;
    minPadding: number;
    paddingRatio: number;
    preferZeroFloor?: boolean;
  },
): void => {
  const values = chart.series
    .flatMap((series) => series.data)
    .filter((value) => Number.isFinite(value));
  if (!values.length) return;

  const minValue = Math.min(...values);
  const maxValue = Math.max(...values);
  const span = Math.max(maxValue - minValue, options.minSpan);
  const padding = Math.max(options.minPadding, span * options.paddingRatio);

  let axisMin = minValue - padding;
  let axisMax = maxValue + padding;

  if (options.preferZeroFloor && minValue >= 0) {
    axisMin = Math.max(0, axisMin);
  }

  const currentSpan = axisMax - axisMin;
  if (currentSpan < options.minSpan) {
    const extend = (options.minSpan - currentSpan) / 2;
    axisMin -= extend;
    axisMax += extend;
    if (options.preferZeroFloor && minValue >= 0) {
      axisMin = Math.max(0, axisMin);
    }
  }

  const axisStep = getAxisStep(axisMax - axisMin);
  chart.yMin = roundAxisValue(axisMin, axisStep, "down");
  chart.yMax = roundAxisValue(axisMax, axisStep, "up");
  chart.yInterval = axisStep;

  if (chart.yMax <= chart.yMin) {
    chart.yMax = Number((chart.yMin + axisStep).toFixed(2));
  }
};

updateChartAxisRange(voltageChart, {
  minSpan: 8,
  minPadding: 1.5,
  paddingRatio: 0.12,
  preferZeroFloor: true,
});
updateChartAxisRange(currentChart, {
  minSpan: 4,
  minPadding: 0.5,
  paddingRatio: 0.15,
  preferZeroFloor: true,
});

const keyMetrics = [
  {
    name: "\u7535\u5806\u7535\u538b",
    value: "--",
    unit: "V",
    symbol: "V",
    icon: "voltage",
    color: "#28b883",
    spark: [] as number[],
  },
  {
    name: "\u7535\u5806\u7535\u6d41",
    value: "--",
    unit: "A",
    symbol: "A",
    icon: "current",
    color: "#4f83ff",
    spark: [] as number[],
  },
  {
    name: "DCDC\u8f93\u51fa",
    value: "--",
    unit: "V",
    symbol: "DC",
    icon: "dcdc",
    color: "#8b5cf6",
    spark: [] as number[],
  },
  {
    name: "\u7535\u5806\u6e29\u5ea6",
    value: "--",
    unit: "\u00b0C",
    symbol: "T",
    icon: "temperature",
    color: "#20b981",
    spark: [] as number[],
  },
  {
    name: "\u4f9b\u6c22\u538b\u529b",
    value: "--",
    unit: "kPa",
    symbol: "P",
    icon: "pressure",
    color: "#19a873",
    spark: [] as number[],
  },
  {
    name: "\u98ce\u6247\u5360\u7a7a\u6bd4",
    value: "--",
    unit: "%",
    symbol: "F",
    icon: "fan",
    color: "#3b82f6",
    spark: [] as number[],
  },
];
const stackVoltageMetric = keyMetrics[0]!;
const stackCurrentMetric = keyMetrics[1]!;
const dcdcVoltageMetric = keyMetrics[2]!;
const stackTemperatureMetric = keyMetrics[3]!;
const hydrogenPressureMetric = keyMetrics[4]!;
const fanDutyMetric = keyMetrics[5]!;

const startupSteps = [
  { name: "\u81ea\u68c0\u5b8c\u6210", time: "--", status: "wait", mark: "\u25cb" },
  { name: "\u8fdb\u6c22\u9600\u5f00", time: "--", status: "wait", mark: "\u25cb" },
  { name: "\u542f\u52a8\u5439\u626b", time: "--", status: "wait", mark: "\u25cb" },
  { name: "\u7535\u538b\u7a33\u5b9a", time: "--", status: "wait", mark: "\u25cb" },
  { name: "DCDC\u542f\u52a8", time: "--", status: "wait", mark: "\u25cb" },
  { name: "\u8fd0\u884c\u4e2d", time: "--", status: "wait", mark: "\u25cb" },
];

const logStats = computed(() => {
  const snapshot = realtimeSnapshot.value;
  return [
    {
      label: "\u5f53\u524d\u8bb0\u5f55\u4e2d",
      value: snapshot ? formatTimeLabel(snapshot.receivedAt) : "--",
      note: snapshot ? snapshot.systemStateText : "\u7b49\u5f85\u8bbe\u5907\u6570\u636e",
      tone: "blue",
      icon: Document,
    },
    {
      label: "\u5feb\u7167\u6570\u91cf",
      value: snapshot ? "1" : "0",
      note: "\u5f53\u524d\u9875\u5185\u5b58",
      tone: "green",
      icon: Coin,
    },
    {
      label: "\u4e8b\u4ef6\u6570\u91cf",
      value: String(filteredTimeline.value.length),
      note: "\u5f53\u524d\u5df2\u89e3\u6790\u4e8b\u4ef6",
      tone: "orange",
      icon: Flag,
    },
    {
      label: "\u6545\u969c\u51bb\u7ed3\u5e27",
      value: snapshot && snapshot.currentFaultCode !== 0 ? "1" : "0",
      note: "\u57fa\u4e8e\u5f53\u524d\u5feb\u7167",
      tone: "red",
      icon: WarningFilled,
    },
  ];
});

const logFilters: Array<{ key: LogFilterKey; label: string }> = [
  { key: "all", label: "全部" },
  { key: "event", label: "事件" },
  { key: "warning", label: "告警" },
  { key: "fault", label: "故障" },
  { key: "operation", label: "操作" },
];

type TimelineRow = {
  time: string;
  type: string;
  text: string;
  tone: "ok" | "info" | "warn" | "bad";
};

const timeline = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) {
    return [] as TimelineRow[];
  }

  const rows: TimelineRow[] = [
    {
      time: formatTimeLabel(snapshot.receivedAt),
      type: "\u72b6\u6001",
      text: snapshot.systemStateText,
      tone: "info",
    },
  ];

  if (snapshot.currentFaultCode !== 0) {
    rows.push({
      time: formatTimeLabel(snapshot.receivedAt),
      type: "\u6545\u969c",
      text: formatFaultCodeLabel(snapshot.currentFaultCode),
      tone: "bad",
    });
  }

  if (snapshot.protectSourceCode !== 0) {
    rows.push({
      time: formatTimeLabel(snapshot.receivedAt),
      type: "\u4fdd\u62a4",
      text: snapshot.protectSourceText,
      tone: "warn",
    });
  }

  return rows;
});

const filteredTimeline = computed(() =>
  timeline.value.filter((item) => {
    const keyword = timelineSearchQuery.value.trim().toLowerCase();
    const matchesKeyword =
      !keyword ||
      item.time.toLowerCase().includes(keyword) ||
      item.type.toLowerCase().includes(keyword) ||
      item.text.toLowerCase().includes(keyword);
    if (!matchesKeyword) {
      return false;
    }
    switch (activeLogFilter.value) {
      case "event":
        return item.type === "\u72b6\u6001" || item.type === "\u52a8\u4f5c" || item.type === "\u63d0\u793a";
      case "warning":
        return item.type === "\u4fdd\u62a4" || item.tone === "warn";
      case "fault":
        return item.type === "\u6545\u969c" || item.tone === "bad";
      case "operation":
        return item.type === "\u64cd\u4f5c";
      default:
        return true;
    }
  }),
);

const snapshotRows = computed<TableRow[]>(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return [];

  return [
    {
      "\u65f6\u95f4": formatTimeLabel(snapshot.receivedAt),
      "\u7cfb\u7edf\u72b6\u6001": snapshot.systemStateText,
      "\u7535\u5806\u7535\u538b(V)": snapshot.stackVoltage.toFixed(1),
      "\u7535\u5806\u7535\u6d41(A)": snapshot.stackCurrent.toFixed(1),
      "DCDC\u8f93\u51fa(V)": snapshot.systemVoltage.toFixed(1),
      "\u6e29\u5ea6(\u00b0C)": snapshot.stackTemperature.toFixed(1),
      "\u538b\u529b(kPa)": snapshot.hydrogenPressure.toFixed(1),
      "\u9519\u8bef\u7801": snapshot.currentFaultCode ? formatFaultCodeLabel(snapshot.currentFaultCode) : "--",
      "\u4e8b\u4ef6": snapshot.protectSourceCode ? snapshot.protectSourceText : "--",
    },
  ];
});

const settingStats = computed(() => [
  { label: "\u5f53\u524d\u6a21\u5f0f", value: "\u672c\u5730\u4e32\u53e3\u8c03\u8bd5", note: "\u4e32\u53e3\u8f6c485" },
  { label: "\u901a\u4fe1\u534f\u8bae", value: "Modbus RTU", note: "9600 8N1" },
  { label: "\u8bbe\u5907ID", value: deviceRuntimeIdText.value, note: "\u5b9e\u65f6\u8bbe\u5907\u6807\u8bc6" },
  {
    label: "\u534f\u8bae\u7248\u672c",
    value: protocolVersionDisplayText.value,
    note: `HW ${hardwareVersionDisplayText.value} / SW ${softwareVersionDisplayText.value}`,
  },
]);

const configRows = computed<TableRow[]>(() => []);

const activeFaultCode = computed(() => getActiveFaultCode(realtimeSnapshot.value));
const currentFaultText = computed(() => getFaultText(activeFaultCode.value));
const currentErrorLabel = computed(() => formatFaultCodeLabel(activeFaultCode.value));
const lastErrorLabel = computed(() =>
  formatFaultCodeLabel(realtimeSnapshot.value?.lastFaultCode ?? lastNonZeroFaultCode.value),
);
const communicationChannelText = computed(() => `Modbus RTU / \u4e32\u53e3\u8f6c${serialLink.value}`);
const eventLevelText = computed(
  () => realtimeSnapshot.value?.faultSeverityText ?? "\u6b63\u5e38",
);

const diagnosticSummary = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) {
    return [
      {
        label: "\u5f53\u524d\u72b6\u6001",
        value: "--",
        note: "\u7b49\u5f85\u5b9e\u65f6\u5feb\u7167",
      },
      {
        label: "\u963b\u585e\u70b9",
        value: "--",
        note: "\u524d\u7aef\u5c06\u5728\u63a5\u6536\u5230\u72b6\u6001\u540e\u81ea\u52a8\u5206\u6790",
      },
      {
        label: "\u72b6\u6001\u505c\u7559",
        value: "--",
        note: "\u7b49\u5f85\u72b6\u6001\u8fdb\u5165",
      },
      {
        label: "\u6700\u8fd1\u8df3\u8f6c",
        value: "--",
        note: "\u6682\u65e0\u72b6\u6001\u8f68\u8ff9",
      },
    ];
  }

  const stackVoltage = snapshot.stackVoltage;
  const blockReason = activeFaultCode.value !== 0
    ? currentFaultText.value
    : snapshot?.payloadSupported && snapshot.startBlockReasonCode != null
      ? (snapshot.startBlockReasonCode === 0
          ? "\u65e0\u963b\u585e"
          : snapshot.startBlockReasonText)
      : stackVoltage < 12
        ? "\u7b49\u5f85DCDC\u542f\u52a8\u6761\u4ef6"
        : snapshot?.systemStateText === "SYSTEM_RUNNING"
          ? "\u65e0\u963b\u585e"
          : "\u542f\u52a8\u4e2d";

  return [
    {
      label: "\u5f53\u524d\u72b6\u6001",
      value: snapshot?.systemStateText ?? "SYSTEM_STARTING",
      note: snapshot ? "\u6765\u81ea\u5b9e\u65f6\u5feb\u7167" : "\u542f\u52a8\u6d41\u7a0b\u4e2d",
    },
    {
      label: "\u963b\u585e\u70b9",
      value: blockReason,
      note: stackVoltage < 12 ? "\u7535\u5806\u7535\u538b\u672a\u8fbe\u5230\u542f\u52a8\u9608\u503c" : "\u5b9e\u65f6\u72b6\u6001\u5206\u6790",
    },
    {
      label: "\u72b6\u6001\u505c\u7559",
      value: currentStateDurationText.value,
      note: "\u5f53\u524d\u72b6\u6001\u6301\u7eed\u65f6\u957f",
    },
    {
      label: "\u6700\u8fd1\u8df3\u8f6c",
      value: lastTransitionText.value,
      note: "\u6765\u81ea\u7cfb\u7edf\u72b6\u6001\u8f68\u8ff9",
    },
  ];
});

const overviewVerdictText = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return "待数据";
  if (activeFaultCode.value !== 0) {
    return snapshot.faultLevelCode >= 2 ? "保护中" : "告警中";
  }
  if (snapshot.systemStateText === "SYSTEM_RUNNING") return "运行中";
  if (
    snapshot.stackVoltage >= pileLowVoltage.value &&
    snapshot.hydrogenPressure >= pressureLow.value
  ) {
    return "可启动";
  }
  if (snapshot.systemStateText === "SYSTEM_STANDBY") return "待机中";
  return "启动中";
});

const overviewVerdictNote = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return "等待串口实时数据";
  return `系统状态：${snapshot.systemStateText}`;
});

const overviewStatusTags = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return ["等待数据", `串口转${serialLink.value}`];

  const tags = [snapshot.systemStateText, `串口转${serialLink.value}`];
  if (activeFaultCode.value !== 0) {
    tags.splice(1, 0, currentFaultText.value);
  } else {
    tags.splice(1, 0, snapshot.faultLevelText);
  }
  return tags;
});

const getSparkValues = (series: number[]) =>
  series.length ? [...series.slice(-metricSparkPointLimit)] : [];

const pushMetricSparkPoint = (target: number[], value: number): void => {
  target.push(value);
  if (target.length > metricSparkPointLimit) {
    target.splice(0, target.length - metricSparkPointLimit);
  }
};

const overviewKeyMetrics = computed(() => {
  const snapshot = realtimeSnapshot.value;
  const voltagePrimarySpark = voltageChart.series[0]?.data ?? [];
  const voltageSecondarySpark = voltageChart.series[1]?.data ?? [];
  const currentSecondarySpark = currentChart.series[1]?.data ?? [];
  const temperatureSpark = temperatureChart.series[0]?.data ?? [];
  const pressureSpark = pressureSparkHistory.value;
  const fanSpark = fanSparkHistory.value;

  return [
    {
      ...stackVoltageMetric,
      value: snapshot ? snapshot.stackVoltage.toFixed(1) : "--",
      spark: getSparkValues(voltageSecondarySpark),
    },
    {
      ...stackCurrentMetric,
      value: snapshot ? snapshot.stackCurrent.toFixed(1) : "--",
      spark: getSparkValues(currentSecondarySpark),
    },
    {
      ...dcdcVoltageMetric,
      value: snapshot ? snapshot.systemVoltage.toFixed(1) : "--",
      spark: getSparkValues(voltagePrimarySpark),
    },
    {
      ...stackTemperatureMetric,
      value: snapshot ? snapshot.stackTemperature.toFixed(1) : "--",
      spark: getSparkValues(temperatureSpark),
    },
    {
      ...hydrogenPressureMetric,
      value: snapshot ? snapshot.hydrogenPressure.toFixed(1) : "--",
      spark: getSparkValues(pressureSpark),
    },
    {
      ...fanDutyMetric,
      value: snapshot ? String(snapshot.fanDuty) : "--",
      spark: getSparkValues(fanSpark),
    },
  ];
});

const overviewStartupSteps = computed(() =>
  realtimeSnapshot.value ? diagnosticStartupSteps.value : startupSteps,
);
const startupSummaryHeadline = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return "等待数据";
  return snapshot.systemStateText;
});

const overviewDiagnosticRows = computed(() => [
  ["错误码", currentErrorLabel.value],
  [
    "保护来源",
    realtimeSnapshot.value?.protectSourceText ??
      (activeFaultCode.value !== 0
        ? getProtectionSourceText(currentFaultText.value)
        : lastProtectionSource.value),
  ],
  [
    "触发次数",
    String(realtimeSnapshot.value?.protectionTriggerCount ?? protectionTriggerCount.value),
  ],
  [
    "DCDC故障码",
    realtimeSnapshot.value
      ? formatSystemErrorCode(realtimeSnapshot.value.dcdcFaultCode)
      : "--",
  ],
]);

const overviewAlerts = computed(() => {
  const snapshot = realtimeSnapshot.value;
  const rows: Array<{
    level: string;
    levelText: string;
    text: string;
    time: string;
  }> = [];

  if (snapshot && activeFaultCode.value !== 0) {
    rows.push({
      level: "fault",
      levelText: "故障",
      text: currentFaultText.value,
      time: formatTimeLabel(snapshot.receivedAt),
    });
  }

  if (snapshot && snapshot.hydrogenPressure < pressureLow.value) {
    rows.push({
      level: "warning",
      levelText: "警告",
      text: `供氢压力偏低（${snapshot.hydrogenPressure.toFixed(0)} kPa）`,
      time: formatTimeLabel(snapshot.receivedAt),
    });
  }

  if (snapshot) {
    rows.push({
      level: "info",
      levelText: "提示",
      text: `风扇占空比 ${snapshot.fanDuty}%`,
      time: formatTimeLabel(snapshot.receivedAt),
    });
  }

  return rows.slice(0, 3);
});

const startMatrix = computed<Array<{
  name: string;
  current: string;
  target: string;
  result: ResultState;
  resultText: string;
  note: string;
}>>(() => {
  const snapshot = realtimeSnapshot.value;
  const payloadUnavailableNote = "payload_version != 4，当前启动语义字段不可用";
  if (!snapshot) {
    return [
      {
        name: "电堆电压允许",
        current: "--",
        target: `>=${pileLowVoltage.value.toFixed(1)} V`,
        result: "wait",
        resultText: "等待",
        note: "等待实时快照",
      },
      {
        name: "供氢压力允许",
        current: "--",
        target: `>=${pressureLow.value.toFixed(0)} kPa`,
        result: "wait",
        resultText: "等待",
        note: "等待实时快照",
      },
      {
        name: "温传自检",
        current: "--",
        target: "传感器有效",
        result: "wait",
        resultText: "等待",
        note: "等待实时快照",
      },
      {
        name: "压传自检",
        current: "--",
        target: "传感器有效",
        result: "wait",
        resultText: "等待",
        note: "等待实时快照",
      },
      {
        name: "进氢阀状态",
        current: "--",
        target: "就绪",
        result: "wait",
        resultText: "等待",
        note: "等待实时快照",
      },
      {
        name: "排气阀状态",
        current: "--",
        target: "就绪",
        result: "wait",
        resultText: "等待",
        note: "等待实时快照",
      },
    ];
  }

  if (!snapshot.payloadSupported) {
    return [
      {
        name: "电堆电压允许",
        current: `${snapshot.stackVoltage.toFixed(1)} V`,
        target: `>=${pileLowVoltage.value.toFixed(1)} V`,
        result: "wait",
        resultText: "不可用",
        note: payloadUnavailableNote,
      },
      {
        name: "供氢压力允许",
        current: `${snapshot.hydrogenPressure.toFixed(0)} kPa`,
        target: `>=${pressureLow.value.toFixed(0)} kPa`,
        result: "wait",
        resultText: "不可用",
        note: payloadUnavailableNote,
      },
      {
        name: "温传自检",
        current: "不可用",
        target: "传感器有效",
        result: "wait",
        resultText: "不可用",
        note: payloadUnavailableNote,
      },
      {
        name: "压传自检",
        current: "不可用",
        target: "传感器有效",
        result: "wait",
        resultText: "不可用",
        note: payloadUnavailableNote,
      },
      {
        name: "进氢阀状态",
        current: snapshot.intakeValveText,
        target: "就绪",
        result: "wait",
        resultText: "不可用",
        note: payloadUnavailableNote,
      },
      {
        name: "排气阀状态",
        current: snapshot.exhaustValveText,
        target: "就绪",
        result: "wait",
        resultText: "不可用",
        note: payloadUnavailableNote,
      },
    ];
  }

  const stackVoltagePass = hasBitFlag(snapshot.startConditionBits, 0);
  const hydrogenPressurePass = hasBitFlag(snapshot.startConditionBits, 1);
  const stackTempSensorPass =
    snapshot.stackTempSensorOk ?? hasBitFlag(snapshot.startConditionBits, 2);
  const inletPressureSensorPass =
    snapshot.inH2PressureSensorOk ?? hasBitFlag(snapshot.startConditionBits, 3);
  const intakeValveReady = hasBitFlag(snapshot.startConditionBits, 4);
  const exhaustValveReady = hasBitFlag(snapshot.startConditionBits, 5);
  const startBlockNote =
    snapshot.startBlockReasonCode && snapshot.startBlockReasonCode !== 0
      ? `阻塞原因：${snapshot.startBlockReasonText}`
      : "直接读取 start_condition_bits / start_block_reason";

  return [
    {
      name: "电堆电压允许",
      current: `${snapshot.stackVoltage.toFixed(1)} V`,
      target: `>=${pileLowVoltage.value.toFixed(1)} V`,
      result: stackVoltagePass ? "pass" : "wait",
      resultText: stackVoltagePass ? "通过" : "阻塞",
      note: startBlockNote,
    },
    {
      name: "供氢压力允许",
      current: `${snapshot.hydrogenPressure.toFixed(0)} kPa`,
      target: `>=${pressureLow.value.toFixed(0)} kPa`,
      result: hydrogenPressurePass ? "pass" : "wait",
      resultText: hydrogenPressurePass ? "通过" : "阻塞",
      note: startBlockNote,
    },
    {
      name: "温传自检",
      current: stackTempSensorPass ? "通过" : "失败",
      target: "传感器有效",
      result: stackTempSensorPass ? "pass" : "fail",
      resultText: stackTempSensorPass ? "通过" : "失败",
      note: startBlockNote,
    },
    {
      name: "压传自检",
      current: inletPressureSensorPass ? "通过" : "失败",
      target: "传感器有效",
      result: inletPressureSensorPass ? "pass" : "fail",
      resultText: inletPressureSensorPass ? "通过" : "失败",
      note: startBlockNote,
    },
    {
      name: "进氢阀状态",
      current: snapshot.intakeValveText,
      target: "就绪",
      result: intakeValveReady ? "pass" : "wait",
      resultText: intakeValveReady ? "通过" : "阻塞",
      note: "直接读取 start_condition_bits.bit4 / valve_status_bits.bit0",
    },
    {
      name: "排气阀状态",
      current: snapshot.exhaustValveText,
      target: "就绪",
      result: exhaustValveReady ? "pass" : "wait",
      resultText: exhaustValveReady ? "通过" : "阻塞",
      note: "直接读取 start_condition_bits.bit5 / valve_status_bits.bit1",
    },
  ];
});

const errorMappingRows = computed(() => [
  ["\u5f53\u524d\u9519\u8bef\u7801", currentErrorLabel.value],
  ["\u5f53\u524d\u6545\u969c", currentFaultText.value],
  ["\u6700\u8fd1\u9519\u8bef\u7801", lastErrorLabel.value],
  [
    "\u6700\u8fd1\u6545\u969c",
    getFaultText(realtimeSnapshot.value?.lastFaultCode ?? lastNonZeroFaultCode.value),
  ],
  [
    "DCDC\u6545\u969c\u7801",
    realtimeSnapshot.value
      ? formatSystemErrorCode(realtimeSnapshot.value.dcdcFaultCode)
      : "--",
  ],
  ["\u4e8b\u4ef6\u7b49\u7ea7", eventLevelText.value],
]);

const protectRows = computed(() => {
  const activeProtectionSource =
    realtimeSnapshot.value?.protectSourceText ??
    getProtectionSourceText(currentFaultText.value);
  return [
    ["\u4fdd\u62a4\u6765\u6e90", activeProtectionSource],
    [
      "\u89e6\u53d1\u6b21\u6570",
      String(realtimeSnapshot.value?.protectionTriggerCount ?? protectionTriggerCount.value),
    ],
    ["\u6700\u8fd1\u4fdd\u62a4", realtimeSnapshot.value?.protectSourceText ?? lastProtectionSource.value],
    ["\u590d\u4f4d\u539f\u56e0", realtimeSnapshot.value?.resetReasonText ?? resetStatusText.value],
  ];
});

const commRows = computed(() => [
  ["\u54cd\u5e94", realtimeSnapshot.value?.responseTimeMs != null ? `${realtimeSnapshot.value.responseTimeMs}ms` : "--"],
  ["CRC", "0"],
  ["\u8d85\u65f6", serialConnectionState.value === "error" ? "1" : "0"],
  ["\u4e22\u5305\u7387", realtimeSnapshot.value ? "0%" : "--"],
]);

const diagnosticStartupSteps = computed(() => {
  const snapshot = realtimeSnapshot.value;
  const stackVoltage = snapshot?.stackVoltage ?? 0;
  const running = snapshot?.systemStateText === "SYSTEM_RUNNING";
  const selfTestComplete = snapshot
    ? snapshot.systemStateText !== "SYSTEM_SELF_TESTING" &&
      snapshot.systemStateText !== "SYSTEM_STANDBY"
    : false;
  const intakeReady = snapshot?.payloadSupported
    ? hasBitFlag(snapshot.startConditionBits, 4)
    : snapshot?.intakeValveCode === 1;
  const dcdcAllowed = snapshot?.payloadSupported
    ? hasBitFlag(snapshot.startConditionBits, 7) || snapshot.dcdcEnableCode !== 0 || running
    : running;
  const blowCompleteByBit = snapshot?.payloadSupported
    ? hasBitFlag(snapshot.startConditionBits, 6)
    : false;
  const blowComplete = snapshot?.payloadSupported
    ? blowCompleteByBit || dcdcAllowed || snapshot.dcdcEnableCode !== 0 || running
    : snapshot?.exhaustValveCode === 0;

  return [
    {
      name: "\u81ea\u68c0\u5b8c\u6210",
      time: snapshot ? formatTimeLabel(snapshot.receivedAt) : "--",
      status: selfTestComplete ? "pass" : "wait",
      mark: selfTestComplete ? "\u2713" : "\u25cb",
    },
    {
      name: "\u8fdb\u6c22\u9600\u6253\u5f00",
      time: snapshot?.intakeValveText ?? "--",
      status: intakeReady ? "pass" : "wait",
      mark: intakeReady ? "\u2713" : "\u25cb",
    },
    {
      name: "\u5439\u626b\u5b8c\u6210",
      time: blowComplete
        ? (blowCompleteByBit ? "\u5df2\u5b8c\u6210" : "\u63a8\u65ad\u5b8c\u6210")
        : "\u7b49\u5f85\u4e2d",
      status: blowComplete ? "pass" : "wait",
      mark: blowComplete ? "\u2713" : "\u25cb",
    },
    {
      name: "\u7535\u538b\u7a33\u5b9a",
      time: snapshot ? `${stackVoltage.toFixed(1)}V` : "--",
      status: snapshot?.payloadSupported
        ? hasBitFlag(snapshot.startConditionBits, 0) ? "pass" : "wait"
        : stackVoltage >= 12 ? "pass" : "wait",
      mark: snapshot?.payloadSupported
        ? hasBitFlag(snapshot.startConditionBits, 0) ? "\u2713" : "\u25cb"
        : stackVoltage >= 12 ? "\u2713" : "\u25cb",
    },
    {
      name: "DCDC\u542f\u52a8",
      time: snapshot ? `${snapshot.systemVoltage.toFixed(1)}V` : "--",
      status: dcdcAllowed ? "pass" : "wait",
      mark: dcdcAllowed ? "\u2713" : "\u25cb",
    },
    {
      name: "\u8fd0\u884c\u4e2d",
      time: running ? "\u8fd0\u884c\u4e2d" : "\u7b49\u5f85\u4e2d",
      status: running ? "pass" : "wait",
      mark: running ? "\u2713" : "\u25cb",
    },
  ];
});

const serialStatusText = computed(() => {
  switch (serialConnectionState.value) {
    case "connecting":
      return "连接中";
    case "connected":
      return "已连接";
    case "disconnecting":
      return "断开中";
    case "error":
      return "连接异常";
    case "unsupported":
      return "浏览器不支持";
    default:
      return "未连接";
  }
});
const serialDebugTitle = computed(() => {
  const parts = [`Web Serial: ${serialStatusText.value}`];
  if (serialErrorMessage.value) parts.push(serialErrorMessage.value);
  if (lastSerialFrameAt.value) parts.push(`最近帧 ${lastSerialFrameAt.value}`);
  if (lastSerialFrameHex.value) parts.push(lastSerialFrameHex.value);
  return parts.join(" | ");
});

const sparkPolyline = (values: number[]) => {
  if (!values.length) return "";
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

const resetCommunicationSettings = (): void => {
  pollInterval.value = 0.5;
  baudRate.value = "9600";
  protocol.value = "modbus";
  serialLink.value = "485";
  dataBits.value = "8";
  stopBits.value = "1";
  deviceId.value = "01";
};

const resetTargetDefaults = (): void => {
  targetVoltage.value = 54.0;
  targetCurrent.value = 20.0;
  fanDuty.value = 30;
  dcdcMode.value = "cv";
};

const resetProtectDefaults = (): void => {
  pileOverVoltage.value = 58;
  pileLowVoltage.value = 12;
  tempLimit.value = 85;
  pressureLow.value = 100;
  commTimeout.value = 3;
};

const resetLogPolicyDefaults = (): void => {
  logStart.value = 1;
  logStable.value = 5;
  freezeWindow.value = "10-30";
  cacheHours.value = 24;
};

const resetCloudDefaults = (): void => {
  apiUrl.value = "";
  cloudDeviceId.value = "";
  cloudPeriod.value = 5;
  cloudAck.value = "ack";
};

const getActiveDeviceAddress = (): number =>
  Number.parseInt(deviceId.value, 10) || 1;

const getRequestedPowerFromTargets = (): number =>
  Math.round(targetVoltage.value * targetCurrent.value);

const systemControlRegisterMap = {
  poweron: 0x00aa,
  shutdown: 0x0055,
  emergencyStop: 0x00cc,
  reset: 0x0066,
} as const;

const systemControlLabelMap = {
  poweron: "开机",
  shutdown: "关机",
  emergencyStop: "急停",
  reset: "复位",
} as const;

type SystemControlAction = keyof typeof systemControlRegisterMap;

const handleSystemControlCommand = async (
  action: SystemControlAction,
): Promise<void> => {
  if (serialConnectionState.value !== "connected") {
    ElMessage.error("串口未连接，无法发送控制命令。");
    return;
  }

  const label = systemControlLabelMap[action];
  const value = systemControlRegisterMap[action];
  controlCommandBusy.value = action;

  try {
    await sendBrowserSerialWriteRegisters({
      deviceAddress: getActiveDeviceAddress(),
      startAddress: 0x0000,
      values: [value],
    });
    if (action === "poweron") {
      startupTimerArmed.value = true;
      startupTimerStartedAt.value = null;
      startupTimerLastDurationMs.value = null;
    } else {
      if (startupTimerStartedAt.value != null) {
        startupTimerLastDurationMs.value = Math.max(
          0,
          wallClockMs.value - startupTimerStartedAt.value,
        );
      }
      startupTimerArmed.value = false;
      startupTimerStartedAt.value = null;
    }
    ElMessage.success(`${label}命令已发送。`);
  } catch (error) {
    const message =
      error instanceof Error ? error.message : `${label}命令发送失败。`;
    ElMessage.error(message);
  } finally {
    controlCommandBusy.value = null;
  }
};

const handleApplyTargetSettings = async (): Promise<void> => {
  const requestPower = getRequestedPowerFromTargets();

  if (!Number.isFinite(requestPower)) {
    ElMessage.error("目标参数无效，无法计算请求功率。");
    return;
  }

  if (requestPower < 0 || requestPower > 3000) {
    ElMessage.error("请求功率超出底层允许范围 0~3000W。");
    return;
  }

  if (serialConnectionState.value !== "connected") {
    ElMessage.error("串口未连接，无法发送目标设置。");
    return;
  }

  targetApplyBusy.value = true;

  try {
    await sendBrowserSerialWriteRegisters({
      deviceAddress: getActiveDeviceAddress(),
      startAddress: 0x0001,
      values: [requestPower],
    });
    ElMessage.success(
      `已按 ${requestPower}W 下发请求功率（由 ${targetVoltage.value.toFixed(1)}V × ${targetCurrent.value.toFixed(1)}A 换算）。`,
    );
  } catch (error) {
    const message =
      error instanceof Error ? error.message : "目标设置发送失败。";
    ElMessage.error(message);
  } finally {
    targetApplyBusy.value = false;
  }
};

const connectWithCurrentSettings = async (): Promise<void> => {
  await connectBrowserSerial({
    baudRate: Number(baudRate.value),
    dataBits: Number(dataBits.value),
    stopBits: Number(stopBits.value) === 2 ? 2 : 1,
    pollIntervalMs: Math.max(200, Math.round(Number(pollInterval.value) * 1000)),
    deviceAddress: getActiveDeviceAddress(),
  });
};

const handleApplyCommunicationSettings = async (): Promise<void> => {
  if (!isBrowserSerialSupported()) {
    ElMessage.error("当前浏览器不支持 Web Serial，请使用 Chrome 或 Edge。");
    return;
  }

  communicationApplyBusy.value = true;
  try {
    if (serialConnectionState.value === "connected") {
      await disconnectBrowserSerial();
    }
    await connectWithCurrentSettings();
    ElMessage.success("通信设置已应用。");
  } catch (error) {
    if (error instanceof DOMException && error.name === "NotFoundError") {
      ElMessage.warning("你取消了串口选择。");
      return;
    }
    const message = error instanceof Error ? error.message : "通信设置应用失败。";
    ElMessage.error(message);
  } finally {
    communicationApplyBusy.value = false;
  }
};

const handleRestoreSettingsDefaults = (): void => {
  resetCommunicationSettings();
  resetTargetDefaults();
  resetProtectDefaults();
  resetLogPolicyDefaults();
  resetCloudDefaults();
  ElMessage.success("已恢复本页默认设置。");
};

const handleResetTargetDefaults = (): void => {
  resetTargetDefaults();
  ElMessage.success("已恢复目标参数默认值。");
};

const handleSerialConnect = async () => {
  if (!isBrowserSerialSupported()) {
    ElMessage.error(
      "当前浏览器不支持 Web Serial，请使用 Chrome 或 Edge。",
    );
    return;
  }

  try {
    if (serialConnectionState.value === "connected") {
      await disconnectBrowserSerial();
      ElMessage.success("串口已断开。");
      return;
    }

    ElMessage.info("请在弹窗中选择 COM3 或 COM4。");
    await connectWithCurrentSettings();
    ElMessage.success("串口已连接，正在轮询实时快照。");
  } catch (error) {
    if (error instanceof DOMException && error.name === "NotFoundError") {
      ElMessage.warning("你取消了串口选择。");
      return;
    }
    const message = error instanceof Error ? error.message : "串口连接失败。";
    ElMessage.error(message);
  }
};

let stopSerialStateSync: (() => void) | null = null;
let stopSerialFrameSync: (() => void) | null = null;
let stopRealtimeSnapshotSync: (() => void) | null = null;
let stopWallClockTimer: ReturnType<typeof setInterval> | null = null;

onMounted(() => {
  stopWallClockTimer = setInterval(() => {
    wallClockMs.value = Date.now();
  }, 1000);
  stopSerialStateSync = subscribeSerialConnection((state, errorMessage) => {
    serialConnectionState.value = state;
    serialErrorMessage.value = errorMessage;
  });
  stopSerialFrameSync = subscribeSerialFrames((chunk) => {
    lastSerialFrameHex.value = chunk.hex;
    lastSerialFrameTimestamp.value = chunk.receivedAt;
    lastSerialFrameAt.value = new Date(chunk.receivedAt).toLocaleTimeString("zh-CN", {
      hour12: false,
    });
    console.info("[NTP012 serial rx]", chunk.hex, chunk.text);
  });
  stopRealtimeSnapshotSync = subscribeRealtimeSnapshots((snapshot: ModbusRealtimeSnapshot) => {
    const previousState = realtimeSnapshot.value?.systemStateText ?? null;
    const nextFaultCode = getActiveFaultCode(snapshot);
    const startupVoltageReady = snapshot.stackVoltage > 18;

    realtimeSnapshot.value = snapshot;
    wallClockMs.value = snapshot.receivedAt;

    if (startupTimerArmed.value && startupTimerStartedAt.value == null && startupVoltageReady) {
      startupTimerStartedAt.value = snapshot.receivedAt;
    }
    if (startupTimerStartedAt.value != null) {
      startupTimerLastDurationMs.value = Math.max(
        0,
        snapshot.receivedAt - startupTimerStartedAt.value,
      );
    }

    if (!stateEnteredAt.value || previousState !== snapshot.systemStateText) {
      if (previousState) {
        lastTransitionText.value = `${previousState} → ${snapshot.systemStateText}`;
      }
      stateEnteredAt.value = snapshot.receivedAt;
    }

    if (stateEnteredAt.value) {
      currentStateDurationText.value = formatDurationText(
        snapshot.receivedAt - stateEnteredAt.value,
      );
    }

    if (!hasRealtimeChartData.value) {
      resetChartSeries(voltageChart);
      resetChartSeries(currentChart);
      resetChartSeries(temperatureChart);
      pressureSparkHistory.value.splice(0, pressureSparkHistory.value.length);
      fanSparkHistory.value.splice(0, fanSparkHistory.value.length);
      hasRealtimeChartData.value = true;
    }

    const timeLabel = formatTimeLabel(snapshot.receivedAt);
    pushChartPoint(voltageChart, timeLabel, snapshot.receivedAt, [
      snapshot.systemVoltage,
      snapshot.stackVoltage,
    ]);
    pushChartPoint(currentChart, timeLabel, snapshot.receivedAt, [
      snapshot.systemCurrent,
      snapshot.stackCurrent,
    ]);
    pushChartPoint(temperatureChart, timeLabel, snapshot.receivedAt, [snapshot.stackTemperature]);
    pushMetricSparkPoint(pressureSparkHistory.value, snapshot.hydrogenPressure);
    pushMetricSparkPoint(fanSparkHistory.value, snapshot.fanDuty);
    updateChartAxisRange(voltageChart, {
      minSpan: 8,
      minPadding: 1.5,
      paddingRatio: 0.12,
      preferZeroFloor: true,
    });
    updateChartAxisRange(currentChart, {
      minSpan: 4,
      minPadding: 0.5,
      paddingRatio: 0.15,
      preferZeroFloor: true,
    });

    if (snapshot.lastFaultCode !== 0) {
      lastNonZeroFaultCode.value = snapshot.lastFaultCode;
    } else if (nextFaultCode !== 0) {
      lastNonZeroFaultCode.value = nextFaultCode;
    }

    protectionTriggerCount.value = snapshot.protectionTriggerCount;
    lastProtectionSource.value = snapshot.protectSourceText;
    resetStatusText.value = snapshot.resetReasonText;

    console.info("[NTP012 parsed snapshot]", snapshot);
  });
});

onBeforeUnmount(() => {
  stopSerialStateSync?.();
  stopSerialStateSync = null;
  stopSerialFrameSync?.();
  stopSerialFrameSync = null;
  stopRealtimeSnapshotSync?.();
  stopRealtimeSnapshotSync = null;
  if (stopWallClockTimer) {
    clearInterval(stopWallClockTimer);
    stopWallClockTimer = null;
  }
});

const panel = (title: string, children: any) =>
  h("article", { class: "panel-card" }, [
    h("div", { class: "panel-head" }, h("h2", title)),
    children,
  ]);

const renderHeadIcon = (icon: any, tone: string) =>
  h("span", { class: ["head-icon", tone] }, [
    h(ElIcon, { size: 18 }, { default: () => h(icon) }),
  ]);

const DevDiagnosticCard = defineComponent({
  setup() {
    return () =>
      panel(
        "开发诊断信息",
        h(
          "div",
          { class: "diagnostic-mini-grid" },
          overviewDiagnosticRows.value.map((row) =>
            h("div", [h("span", row[0]), h("strong", row[1])]),
          ),
        ),
      );
  },
});
const AlertListCard = defineComponent({
  setup() {
    return () =>
      panel(
        "告警列表",
        overviewAlerts.value.length
          ? h(
              "div",
              { class: "alert-list" },
              overviewAlerts.value.map((item) =>
                h("div", { class: "alert-row " + item.level }, [
                  h("b", item.levelText),
                  h("span", item.text),
                  h("time", item.time),
                ]),
              ),
            )
          : h("div", { class: "empty-note" }, "暂无告警数据"),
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
            startMatrix.value.map((row) =>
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
    return () =>
      panel(
        "错误码映射",
        h(
          "div",
          { class: "mapping-list" },
          errorMappingRows.value.map((row, index) =>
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
    return () =>
      panel(
        "保护/故障",
        h(
          "div",
          { class: "protect-grid" },
          protectRows.value.map((row) =>
            h("span", [h("b", row[0]), h("strong", row[1])]),
          ),
        ),
      );
  },
});
const CommStatusCard = defineComponent({
  setup() {
    return () =>
      panel(
        "通信状态",
        h("div", [
          h("p", { class: "muted-line" }, communicationChannelText.value),
          h(
            "div",
            { class: "quality-grid" },
            commRows.value.map((row) => h("span", [row[0], h("strong", row[1])])),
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
          diagnosticStartupSteps.value.map((step) =>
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
    const activeIndex = ref(0);
    const moveToLatest = () => {
      activeIndex.value = Math.max(filteredTimeline.value.length - 1, 0);
    };
    return () =>
      h("article", { class: "panel-card timeline-card" }, [
        h("div", { class: "panel-head timeline-head" }, [
          h("h2", "事件时间线"),
          h("label", { class: "timeline-search" }, [
            h(
              ElIcon,
              { size: 14 },
              { default: () => h(Search) },
            ),
            h("input", {
              placeholder: "搜索事件 / 错误码",
              value: timelineSearchQuery.value,
              onInput: (event: Event) => {
                timelineSearchQuery.value = (event.target as HTMLInputElement).value;
              },
            }),
          ]),
        ]),
        h(
          "div",
          { class: "event-timeline interactive" },
          filteredTimeline.value.length
            ? filteredTimeline.value.map((item, index) =>
                h(
                  "button",
                  {
                    type: "button",
                    class: [
                      "event-item",
                      item.tone,
                      Math.min(activeIndex.value, Math.max(filteredTimeline.value.length - 1, 0)) === index
                        ? "selected"
                        : "",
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
              )
            : h("div", { class: "empty-note" }, "暂无事件数据"),
        ),
        h("div", { class: "timeline-footer" }, [
          h("span", `共 ${filteredTimeline.value.length} 条事件`),
          h(
            "button",
            {
              type: "button",
              disabled: filteredTimeline.value.length === 0,
              onClick: moveToLatest,
            },
            [
              h(ElIcon, { size: 13 }, { default: () => h(Position) }),
              h("span", "跳至最新"),
            ],
          ),
        ]),
      ]);
  },
});
const FreezeCard = defineComponent({
  setup() {
    return () =>
      h("article", { class: "panel-card freeze-panel" }, [
        h("div", { class: "panel-head freeze-panel-head" }, [
          h("div", { class: "head-with-icon" }, [
            renderHeadIcon(WarningFilled, "red"),
            h("h2", "故障冻结帧"),
          ]),
        ]),
        h("div", { class: "freeze-card" }, [
          h("div", { class: "freeze-head" }, [
            renderHeadIcon(WarningFilled, "red"),
            h("div", [
              h("strong", realtimeSnapshot.value?.currentFaultCode?.toString().padStart(3, "0") ?? "---"),
              h("b", realtimeSnapshot.value?.currentFaultCode ? currentFaultText.value : "等待冻结帧"),
            ]),
            h("div", { class: "freeze-meta" }, [
              h("span", "时间"),
              h("em", realtimeSnapshot.value ? formatTimeLabel(realtimeSnapshot.value.receivedAt) : "--"),
              h("small", realtimeSnapshot.value ? "基于当前快照" : "暂无冻结帧数据"),
            ]),
          ]),
          h(
            "div",
            { class: "freeze-grid" },
            [
              ["故障时电压", realtimeSnapshot.value ? `${realtimeSnapshot.value.snapshotStackVoltage.toFixed(1)} V` : "--"],
              ["DCDC输出", realtimeSnapshot.value ? `${realtimeSnapshot.value.snapshotDcVoltage.toFixed(1)} V` : "--"],
              ["电堆温度", realtimeSnapshot.value ? `${realtimeSnapshot.value.snapshotStackTemperature.toFixed(1)} °C` : "--"],
              ["保护来源", realtimeSnapshot.value?.protectSourceText ?? "--"],
            ].map((row) => h("span", [row[0], h("em", row[1])])),
          ),
          h(
            "button",
            {
              class: "freeze-action",
              type: "button",
              disabled: !realtimeSnapshot.value || realtimeSnapshot.value.currentFaultCode === 0,
            },
            "查看冻结片段",
          ),
        ]),
      ]);
  },
});
const RecordPolicyCard = defineComponent({
  setup() {
    return () =>
      h("article", { class: "panel-card record-policy-card" }, [
        h("div", { class: "panel-head record-policy-head" }, [
          h("div", { class: "head-with-icon" }, [
            renderHeadIcon(CollectionTag, "blue"),
            h("h2", "记录策略"),
          ]),
        ]),
        h(
          "div",
          { class: "setting-list" },
          [
            ["启动阶段", `${logStart.value}s`],
            ["稳态运行", `${logStable.value}s`],
            ["故障阶段", freezeWindow.value === "10-30" ? "0.5s" : freezeWindow.value],
            ["最大保存", "24h"],
            ["本地缓存", "正常"],
            ["上传策略", "关键事件"],
          ].map((row) => h("span", [row[0], h("strong", row[1])])),
        ),
      ]);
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
      if (!rows.length) {
        return h("div", { class: "empty-note" }, "暂无记录");
      }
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
.status-pill.is-connected i {
  background: #17b26a;
}
.status-pill.is-warn i {
  background: #f59e0b;
}
.status-pill.is-error i {
  background: #ef4444;
}
.status-pill.is-idle i {
  background: #94a3b8;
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
button:disabled {
  cursor: not-allowed;
  opacity: 0.52;
  box-shadow: none;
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
.empty-note {
  display: grid;
  place-items: center;
  min-height: 84px;
  color: #8a95ab;
  font-size: 13px;
  font-weight: 700;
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
.metric-symbol svg {
  width: 19px;
  height: 19px;
  fill: none;
  stroke: currentColor;
  stroke-width: 1.9;
  stroke-linecap: round;
  stroke-linejoin: round;
}
.metric-symbol--voltage {
  color: #2c72f6;
}
.metric-symbol--current {
  color: #5a6ef8;
}
.metric-symbol--dcdc {
  color: #7c3aed;
}
.metric-symbol--temperature {
  color: #ef7f2d;
}
.metric-symbol--pressure {
  color: #17a673;
}
.metric-symbol--fan {
  color: #3b82f6;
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
  font-size: 12px;
  white-space: nowrap;
}
.step small {
  color: #7d88a0;
  font-size: 11px;
  white-space: nowrap;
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
  grid-template-columns: repeat(6, minmax(64px, 1fr));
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
  align-content: start;
}
.field-label {
  line-height: 1.2;
}
.field-control {
  display: grid;
  grid-template-columns: minmax(0, 1fr) auto;
  align-items: center;
  gap: 8px;
  min-height: 40px;
}
.field-control--solo {
  grid-template-columns: minmax(0, 1fr);
}
.field-control .el-input,
.field-control .el-input-number,
.field-control .el-select {
  width: 100%;
}
.field-unit {
  min-width: 16px;
  color: #7f8aa0;
  font-size: 12px;
  font-weight: 700;
  text-align: center;
  white-space: nowrap;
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
.quick-actions button:disabled {
  opacity: 0.58;
  box-shadow: none;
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
  flex-wrap: wrap;
  column-gap: 26px;
  row-gap: 8px;
  margin: 0 14px 10px;
  padding: 6px 18px;
  border-radius: 14px;
  color: #61708a;
  font-size: 12px;
}
.status-footer span {
  display: inline-flex;
  align-items: center;
  min-width: max-content;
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
  display: flex;
  flex-direction: column;
  gap: 14px;
}
.settings-layout .el-select,
.settings-layout .el-input-number,
.settings-layout .el-input {
  width: 100%;
}
.settings-layout .panel-card > .action-line {
  margin-top: auto;
  padding-top: 2px;
  flex-wrap: wrap;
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
.log-policy .form-grid.four {
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 16px 14px;
}
.log-policy .field-control .el-input-number {
  min-width: 132px;
}
.target-settings .action-line,
.cloud-settings .action-line {
  justify-content: flex-start;
}
.cloud-settings > button {
  align-self: flex-start;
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
  padding-left: 0;
}
.event-timeline::before {
  content: "";
  position: absolute;
  left: 18px;
  top: 10px;
  bottom: 10px;
  border-left: 1px dashed #cbd8ea;
}
.event-item {
  position: relative;
  grid-template-columns: 78px 56px minmax(0, 1fr);
  padding: 10px 12px 10px 34px;
}
.event-item::before {
  content: "";
  position: absolute;
  left: 18px;
  top: 50%;
  width: 8px;
  height: 8px;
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
  content: "\2192";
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
  justify-self: start;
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
  left: 18px;
}
.event-item {
  border: 0;
  background: transparent;
  text-align: left;
  transition:
    background-color 0.16s ease,
    box-shadow 0.16s ease;
}
.event-item::before {
  left: 18px;
}
.event-item:hover,
.event-item.selected {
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
  grid-template-columns: minmax(0, 1fr) 560px;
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
  padding-right: 552px;
}
.diagnostic-topline > .panel-card {
  position: absolute;
  top: 0;
  right: 0;
  width: 540px;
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
  display: flex;
  align-items: center;
  justify-content: center;
  background: none;
  color: var(--summary-icon-color, #1f6dff);
  font-size: 22px;
  font-weight: 700;
  line-height: 1;
}
.diagnostic-page .diagnostic-stats .summary-card:nth-child(1)::after {
  content: "\25A3";
}
.diagnostic-page .diagnostic-stats .summary-card:nth-child(2)::before {
  background: #fff6eb;
  box-shadow: inset 0 0 0 1px #ffe0b8;
}
.diagnostic-page .diagnostic-stats .summary-card:nth-child(2)::after {
  content: "\231B";
  color: #f59e0b;
}
.diagnostic-page .diagnostic-stats .summary-card:nth-child(3)::after {
  content: "\25F7";
}
.diagnostic-page .diagnostic-stats .summary-card:nth-child(4)::after {
  content: "\279C";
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
  grid-template-columns: minmax(0, 1fr) 540px;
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
.serial-connect-button {
  position: relative;
}
.serial-connect-button small {
  display: none;
}
.serial-connect-button::after {
  content: attr(data-status);
  display: block;
  margin-top: 2px;
  color: #7f8aa3;
  font-size: 11px;
  font-weight: 600;
  line-height: 1.2;
}
.serial-connect-button.connected::after {
  color: #13945e;
}
.tab-strip button span {
  margin-left: 8px;
  color: #8d99ae;
  font-weight: 700;
}
.logs-page .page-head {
  align-items: flex-start;
}
.logs-page .tool-row {
  flex-wrap: nowrap;
  gap: 10px;
}
.logs-main-grid {
  display: grid;
  grid-template-columns: minmax(0, 1fr) 344px;
  gap: 14px;
  align-items: start;
}
.logs-primary {
  display: grid;
  gap: 14px;
  align-items: start;
}
.logs-page .log-tool {
  height: 40px;
  display: inline-flex;
  align-items: center;
  gap: 8px;
  padding: 0 14px;
  border: 1px solid #dfe7f3;
  border-radius: 11px;
  background: #fff;
  color: #41506e;
  font-weight: 800;
  box-shadow: 0 8px 18px rgba(55, 82, 128, 0.04);
}
.logs-page .log-tool .el-icon {
  color: #60728f;
  font-size: 15px;
}
.logs-page .log-tool i {
  color: #78859c;
  font-style: normal;
  font-weight: 900;
}
.logs-page .log-stats {
  grid-template-columns: repeat(4, minmax(0, 1fr)) 330px;
  align-items: stretch;
}
.logs-page .summary-card {
  min-height: 92px;
  grid-template-columns: 46px minmax(0, 1fr);
  column-gap: 14px;
  padding: 14px 16px;
}
.logs-page .summary-card::before {
  content: none;
}
.logs-page .summary-card .stat-icon {
  grid-row: 1 / 4;
  width: 42px;
  height: 42px;
  display: grid;
  place-items: center;
  border-radius: 14px;
  border: 1px solid #dce7f8;
  background: #eef5ff;
  color: #2f73ff;
}
.logs-page .summary-card .stat-icon .el-icon {
  font-size: 20px;
}
.logs-page .summary-card .stat-icon.green {
  border-color: #cfeeda;
  background: #edf9f1;
  color: #19a873;
}
.logs-page .summary-card .stat-icon.orange {
  border-color: #ffe0b9;
  background: #fff6eb;
  color: #f59e0b;
}
.logs-page .summary-card .stat-icon.red {
  border-color: #ffd3cd;
  background: #fff0ee;
  color: #ef3d32;
}
.logs-page .summary-card span,
.logs-page .summary-card strong,
.logs-page .summary-card p {
  grid-column: 2;
}
.logs-page .summary-card strong {
  margin: 4px 0 2px;
  font-size: 16px;
}
.logs-page .summary-card p {
  margin: 0;
}
.logs-page .log-filter-card {
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 14px 16px;
}
.logs-page .log-tabs {
  width: 100%;
  gap: 8px;
  border: 0;
  border-radius: 0;
  background: transparent;
}
.logs-page .log-tabs button {
  flex: 1;
  height: 40px;
  padding: 0 6px;
  border-radius: 11px;
}
.logs-page .log-tabs .active {
  box-shadow: inset 0 0 0 1px #cfe0ff;
}
.logs-primary > .history-trend-card {
  min-height: 408px;
}
.logs-primary > .history-trend-card .history-trend-chart {
  height: 318px;
}
.logs-page .log-layout {
  grid-template-columns: minmax(0, 1fr) 352px;
  gap: 14px;
  align-items: start;
}
.logs-page .log-bottom {
  grid-template-columns: minmax(0, 1.05fr) minmax(0, 0.95fr);
  gap: 14px;
  align-items: start;
}
.logs-main-grid > .timeline-card {
  min-height: 650px;
  display: grid;
  align-content: start;
}
.logs-main-grid > .timeline-card .event-timeline {
  min-height: 470px;
  align-content: start;
}
.logs-main-grid > .timeline-card .timeline-footer {
  margin-top: 12px;
}
.timeline-card .panel-head,
.freeze-panel .panel-head,
.record-policy-card .panel-head {
  margin-bottom: 14px;
}
.timeline-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
}
.timeline-head .timeline-search {
  min-width: 172px;
  margin: 0;
}
.head-with-icon {
  display: inline-flex;
  align-items: center;
  gap: 10px;
}
.head-icon {
  width: 30px;
  height: 30px;
  display: grid;
  place-items: center;
  border-radius: 50%;
  border: 1px solid #dce7f8;
  background: #eef5ff;
  color: #2f73ff;
}
.head-icon.red {
  border-color: #ffd3cd;
  background: #fff0ee;
  color: #ef3d32;
}
.head-icon .el-icon {
  font-size: 16px;
}
.timeline-card .timeline-search {
  height: 36px;
  padding: 0 12px;
}
.timeline-card .timeline-search span {
  display: none;
}
.timeline-card .timeline-footer button {
  display: inline-flex;
  align-items: center;
  gap: 6px;
}
.timeline-card .event-item span {
  line-height: 1.35;
}
.freeze-panel .freeze-card {
  gap: 14px;
}
.freeze-panel .freeze-head > .head-icon {
  width: 28px;
  height: 28px;
}
.record-policy-card .setting-list {
  grid-template-columns: repeat(3, minmax(0, 1fr));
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
  .logs-main-grid {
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

