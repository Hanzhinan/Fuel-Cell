<template>
  <article class="panel-card startup-trace-card">
    <div class="panel-head"><h2>启动链路追踪</h2></div>
    <div class="trace-mini arrow-trace">
      <div v-for="step in steps" :key="step.name" :class="['step', step.status]">
        <span>{{ step.mark }}</span><strong>{{ step.name }}</strong><small>{{ step.time }}</small>
      </div>
    </div>
  </article>
</template>

<script setup lang="ts">
import type { StartupStep } from '../../../api/types';

defineProps<{ steps: StartupStep[] }>();
</script>
