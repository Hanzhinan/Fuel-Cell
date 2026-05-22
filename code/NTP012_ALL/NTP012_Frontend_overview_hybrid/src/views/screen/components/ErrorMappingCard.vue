<template>
  <article class="panel-card error-mapping-card">
    <div class="panel-head"><h2>错误码映射</h2></div>
    <div class="mapping-split">
      <section>
        <h3>错误码</h3>
        <span v-for="row in errorRows" :key="row[0]">
          <b>{{ row[0] }}</b>
          <strong :class="{ 'danger-text': isDangerValue(row[1]) || (row[0] === 'DCDC原始故障码' && hasActiveDcdcFault) }">{{ row[1] ?? "--" }}</strong>
        </span>
      </section>
      <section>
        <h3>告警码</h3>
        <span v-for="row in warningRows" :key="row[0]">
          <b>{{ row[0] }}</b>
          <strong :class="{ 'warning-text': isWarningValue(row[1]), 'muted-value': isUnavailableValue(row[1]) }">{{ row[1] ?? "--" }}</strong>
        </span>
      </section>
    </div>
    <p class="mapping-note">当前事件等级：{{ eventLevelText }}</p>
  </article>
</template>

<script setup lang="ts">
defineProps<{
  errorRows: string[][];
  warningRows: string[][];
  eventLevelText: string;
  hasActiveDcdcFault: boolean;
}>();

const isUnavailableValue = (value: string | undefined): boolean =>
  value == null ||
  value === "--" || value.includes("底层未提供");

const isDangerValue = (value: string | undefined): boolean =>
  value != null &&
  !isUnavailableValue(value) && !value.includes("无故障") && value !== "正常";

const isWarningValue = (value: string | undefined): boolean =>
  value != null &&
  !isUnavailableValue(value) && value.includes("告警");
</script>
