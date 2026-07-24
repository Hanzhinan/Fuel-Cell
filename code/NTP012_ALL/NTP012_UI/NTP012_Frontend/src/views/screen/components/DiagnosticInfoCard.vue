<template>
  <article class="panel-card">
    <div class="panel-head"><h2>开发诊断信息</h2></div>
    <div class="diagnostic-mini-grid">
      <div v-for="(row, index) in rows" :key="row[0]">
        <AppIcon :name="rowIconMap[index] ?? 'diagnostic'" />
        <span>{{ row[0] }}</span>
        <strong>{{ row[1] }}</strong>
      </div>
    </div>
  </article>
</template>

<script setup lang="ts">
import AppIcon from './AppIcon.vue';

const rowIconMap = ['error', 'shield', 'counter', 'dcdc'];

defineProps<{ rows: string[][] }>();
</script>
