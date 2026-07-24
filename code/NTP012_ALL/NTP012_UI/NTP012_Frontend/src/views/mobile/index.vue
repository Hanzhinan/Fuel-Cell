<template>
  <div class="mobile-panel-page">
    <header class="mobile-header">
      <div>
        <p class="eyebrow">NTP012</p>
        <h1>手机简版控制</h1>
      </div>
      <span class="status-pill" :class="{ online: snapshot != null && !snapshotError }">
        {{ snapshot != null && !snapshotError ? "在线" : "离线" }}
      </span>
    </header>

    <main class="mobile-content">
      <section class="panel-card gateway-card">
        <div class="card-head">
          <div>
            <h2>电脑网关</h2>
            <p>{{ activeBaseUrlText }}</p>
          </div>
          <button class="ghost-button" type="button" @click="useSameOrigin">同源</button>
        </div>
        <div class="base-url-row">
          <input
            v-model="gatewayBaseUrl"
            class="text-input"
            inputmode="url"
            placeholder="http://192.168.137.1:8080"
            @change="saveGatewayBaseUrl"
          />
          <button class="primary-button small" type="button" @click="saveGatewayBaseUrl">
            保存
          </button>
        </div>
      </section>

      <section class="summary-card">
        <div>
          <span>系统状态码</span>
          <strong>{{ formatNumber(snapshot?.system_status_code, 0) }}</strong>
        </div>
        <div>
          <span>当前错误码</span>
          <strong :class="{ danger: currentFaultCode !== 0 }">
            {{ formatFaultCode(currentFaultCode) }}
          </strong>
        </div>
      </section>

      <section class="metric-section">
        <div class="section-head">
          <h2>系统输出</h2>
          <p>DCDC 输出侧</p>
        </div>
        <div class="metric-grid">
          <article class="metric-card emphasis">
            <span>电压</span>
            <strong>{{ formatNumber(snapshot?.system_voltage_v, 1) }}</strong>
            <small>V</small>
          </article>
          <article class="metric-card">
            <span>电流</span>
            <strong>{{ formatNumber(snapshot?.system_current_a, 1) }}</strong>
            <small>A</small>
          </article>
          <article class="metric-card">
            <span>功率</span>
            <strong>{{ formatNumber(snapshot?.system_power_w, 1) }}</strong>
            <small>W</small>
          </article>
        </div>
      </section>

      <section class="metric-section">
        <div class="section-head">
          <h2>电堆侧</h2>
          <p>燃料电池输出</p>
        </div>
        <div class="metric-grid">
          <article class="metric-card">
            <span>电压</span>
            <strong>{{ formatNumber(snapshot?.stack_voltage_v, 1) }}</strong>
            <small>V</small>
          </article>
          <article class="metric-card">
            <span>电流</span>
            <strong>{{ formatNumber(snapshot?.stack_current_a, 1) }}</strong>
            <small>A</small>
          </article>
          <article class="metric-card">
            <span>功率</span>
            <strong>{{ formatNumber(snapshot?.stack_power_w, 1) }}</strong>
            <small>W</small>
          </article>
        </div>
      </section>

      <section class="control-card">
        <button
          class="control-button start"
          type="button"
          :disabled="controlBusy != null"
          @click="sendControl('start')"
        >
          开机
        </button>
        <button
          class="control-button stop"
          type="button"
          :disabled="controlBusy != null"
          @click="sendControl('stop')"
        >
          关机
        </button>
      </section>

      <section class="panel-card">
        <div class="card-head compact">
          <div>
            <h2>刷新状态</h2>
            <p>{{ lastRefreshText }}</p>
          </div>
          <button class="ghost-button" type="button" :disabled="loadingSnapshot" @click="loadSnapshot">
            刷新
          </button>
        </div>
        <p v-if="snapshotError" class="error-text">{{ snapshotError }}</p>
      </section>
    </main>
  </div>
</template>

<script setup lang="ts">
import { computed, onMounted, onUnmounted, ref } from "vue";

interface GatewaySnapshot {
  system_voltage_v: number;
  system_current_a: number;
  system_power_w: number;
  stack_voltage_v: number;
  stack_current_a: number;
  stack_power_w: number;
  current_fault_code: number;
  active_fault_bits: number;
  system_status_code: number;
}

type ControlCommand = "start" | "stop";

const defaultGatewayBaseUrl = "http://192.168.137.1:8080";
const gatewayBaseUrlStorageKey = "ntp012.mobileGatewayBaseUrl.v1";

const getInitialGatewayBaseUrl = (): string => {
  try {
    const stored = window.localStorage.getItem(gatewayBaseUrlStorageKey);
    if (stored != null) return stored;
  } catch {
    // 只影响默认地址。
  }
  return window.location.port === "8080" ? "" : defaultGatewayBaseUrl;
};

const gatewayBaseUrl = ref(getInitialGatewayBaseUrl());
const snapshot = ref<GatewaySnapshot | null>(null);
const snapshotError = ref("");
const loadingSnapshot = ref(false);
const controlBusy = ref<ControlCommand | null>(null);
const lastRefreshAt = ref<number | null>(null);
let snapshotTimer: number | undefined;

const normalizedBaseUrl = computed(() => gatewayBaseUrl.value.trim().replace(/\/+$/, ""));
const activeBaseUrlText = computed(() => normalizedBaseUrl.value || "同源网关");
const currentFaultCode = computed(() => snapshot.value?.current_fault_code ?? 0);
const lastRefreshText = computed(() => {
  if (lastRefreshAt.value == null) return "等待读取 /api/snapshot";
  return `最近刷新 ${new Date(lastRefreshAt.value).toLocaleTimeString("zh-CN", {
    hour12: false,
    hour: "2-digit",
    minute: "2-digit",
    second: "2-digit",
  })}`;
});

const requestGateway = async <T,>(path: string, init?: RequestInit): Promise<T> => {
  const response = await fetch(`${normalizedBaseUrl.value}${path}`, {
    ...init,
    headers: {
      "content-type": "application/json",
      ...(init?.headers ?? {}),
    },
  });
  if (!response.ok) {
    throw new Error(`HTTP ${response.status}`);
  }
  const payload = await response.json();
  if (payload?.ok === false) {
    throw new Error(payload?.error || payload?.message || "网关返回失败");
  }
  return (payload?.snapshot ?? payload?.data ?? payload) as T;
};

const saveGatewayBaseUrl = (): void => {
  gatewayBaseUrl.value = normalizedBaseUrl.value;
  try {
    window.localStorage.setItem(gatewayBaseUrlStorageKey, gatewayBaseUrl.value);
  } catch {
    // 只影响刷新后的默认值。
  }
  loadSnapshot();
};

const useSameOrigin = (): void => {
  gatewayBaseUrl.value = "";
  saveGatewayBaseUrl();
};

const loadSnapshot = async (): Promise<void> => {
  loadingSnapshot.value = true;
  try {
    snapshot.value = await requestGateway<GatewaySnapshot>("/api/snapshot");
    snapshotError.value = "";
    lastRefreshAt.value = Date.now();
  } catch (error) {
    snapshotError.value = error instanceof Error ? error.message : "读取实时数据失败";
  } finally {
    loadingSnapshot.value = false;
  }
};

const sendControl = async (cmd: ControlCommand): Promise<void> => {
  controlBusy.value = cmd;
  try {
    await requestGateway("/api/control", {
      method: "POST",
      body: JSON.stringify({ cmd }),
    });
    await loadSnapshot();
  } catch (error) {
    snapshotError.value = error instanceof Error ? error.message : "控制命令发送失败";
  } finally {
    controlBusy.value = null;
  }
};

const formatNumber = (value: number | null | undefined, digits: number): string => {
  if (typeof value !== "number" || !Number.isFinite(value)) return "--";
  return value.toFixed(digits);
};

const formatFaultCode = (code: number): string =>
  `0x${code.toString(16).toUpperCase().padStart(4, "0")}`;

onMounted(() => {
  loadSnapshot();
  snapshotTimer = window.setInterval(loadSnapshot, 1000);
});

onUnmounted(() => {
  if (snapshotTimer != null) window.clearInterval(snapshotTimer);
});
</script>

<style scoped>
.mobile-panel-page {
  min-height: 100%;
  overflow-y: auto;
  background:
    linear-gradient(180deg, rgba(37, 99, 235, 0.1), rgba(247, 250, 255, 0) 220px),
    #f7faff;
  color: #16213d;
}

.mobile-header {
  position: sticky;
  top: 0;
  z-index: 2;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  padding: 18px 16px 12px;
  border-bottom: 1px solid rgba(206, 218, 238, 0.7);
  background: rgba(247, 250, 255, 0.9);
  backdrop-filter: blur(14px);
}

.eyebrow,
h1,
h2,
p {
  margin: 0;
}

.eyebrow {
  color: #2f6ff5;
  font-size: 12px;
  font-weight: 800;
  letter-spacing: 0;
}

h1 {
  margin-top: 2px;
  font-size: 22px;
  line-height: 1.2;
}

h2 {
  font-size: 17px;
  line-height: 1.35;
}

button {
  min-height: 42px;
  border: 0;
  border-radius: 11px;
  font-weight: 800;
}

button:disabled {
  opacity: 0.55;
}

.mobile-content {
  display: grid;
  gap: 12px;
  padding: 12px 12px 24px;
}

.panel-card,
.metric-section,
.control-card,
.summary-card {
  border: 1px solid #d8e3f5;
  border-radius: 14px;
  background: rgba(255, 255, 255, 0.94);
  box-shadow: 0 14px 34px rgba(48, 77, 124, 0.08);
}

.panel-card,
.metric-section {
  padding: 14px;
}

.card-head,
.section-head {
  display: flex;
  justify-content: space-between;
  gap: 12px;
  margin-bottom: 12px;
}

.card-head.compact {
  align-items: center;
  margin-bottom: 0;
}

.card-head p,
.section-head p {
  margin-top: 3px;
  color: #74839d;
  font-size: 13px;
}

.status-pill {
  flex: 0 0 auto;
  padding: 7px 10px;
  border-radius: 999px;
  background: #fff0f0;
  color: #ef4444;
  font-size: 13px;
  font-weight: 800;
}

.status-pill.online {
  background: #e7f8ee;
  color: #0a9e58;
}

.base-url-row {
  display: grid;
  grid-template-columns: 1fr auto;
  gap: 8px;
}

.text-input {
  width: 100%;
  min-height: 42px;
  padding: 0 12px;
  border: 1px solid #d8e3f5;
  border-radius: 11px;
  outline: none;
  background: #f8fbff;
  color: #17233f;
  font-size: 15px;
}

.text-input:focus {
  border-color: #2f6ff5;
  box-shadow: 0 0 0 3px rgba(47, 111, 245, 0.12);
}

.ghost-button {
  padding: 0 12px;
  border: 1px solid #d8e3f5;
  background: #fff;
  color: #586983;
}

.primary-button {
  background: #2f6ff5;
  color: #fff;
}

.small {
  padding: 0 14px;
}

.summary-card {
  display: grid;
  grid-template-columns: 1fr 1fr;
  overflow: hidden;
}

.summary-card div {
  min-height: 82px;
  padding: 14px;
  border-right: 1px solid #e4ebf7;
}

.summary-card div:last-child {
  border-right: 0;
}

.summary-card span,
.metric-card span {
  display: block;
  color: #74839d;
  font-size: 13px;
  font-weight: 700;
}

.summary-card strong {
  display: block;
  margin-top: 8px;
  font-size: 24px;
}

.summary-card strong.danger {
  color: #ef4444;
}

.metric-grid {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 8px;
}

.metric-card {
  min-height: 104px;
  padding: 12px;
  border: 1px solid #e4ebf7;
  border-radius: 13px;
  background: #fbfdff;
}

.metric-card.emphasis {
  background: #f1f6ff;
}

.metric-card strong {
  display: block;
  margin-top: 12px;
  color: #17233f;
  font-size: 27px;
  line-height: 1;
}

.metric-card small {
  display: block;
  margin-top: 7px;
  color: #74839d;
  font-size: 13px;
  font-weight: 800;
}

.control-card {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 10px;
  padding: 12px;
}

.control-button {
  min-height: 66px;
  font-size: 20px;
}

.control-button.start {
  background: #10b981;
  color: #fff;
}

.control-button.stop {
  background: #fff0f0;
  color: #ef4444;
}

.error-text {
  margin-top: 12px;
  color: #ef4444;
  font-size: 14px;
  line-height: 1.45;
}

@media (min-width: 720px) {
  .mobile-panel-page {
    max-width: 520px;
    margin: 0 auto;
    border-left: 1px solid #d8e3f5;
    border-right: 1px solid #d8e3f5;
  }
}
</style>
