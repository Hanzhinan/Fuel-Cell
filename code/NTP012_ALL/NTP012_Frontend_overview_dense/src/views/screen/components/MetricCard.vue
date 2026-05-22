<template>
  <article class="metric-card" :class="'metric-card--' + metric.icon">
    <div class="metric-title-row">
      <span class="metric-symbol" :class="'metric-symbol--' + metric.icon">
        <svg v-if="metric.icon === 'voltage'" viewBox="0 0 24 24" aria-hidden="true"><path d="M13 2 6 13h4l-1 9 9-13h-5l0-7Z" /></svg>
        <svg v-else-if="metric.icon === 'current'" viewBox="0 0 24 24" aria-hidden="true"><path d="M3 15c2.5-6 5.5-6 8 0s5.5 6 8 0" /><path d="M17 9h2v6h-2" /></svg>
        <svg v-else-if="metric.icon === 'dcdc'" viewBox="0 0 24 24" aria-hidden="true"><rect x="4" y="7" width="12" height="10" rx="3" /><path d="M18 10h2m-2 4h2" /><path d="M10 9l-2 4h3l-1 4 4-6h-3l1-2Z" /></svg>
        <svg v-else-if="metric.icon === 'power'" viewBox="0 0 24 24" aria-hidden="true"><path d="M13 2 5 14h6l-1 8 9-13h-6l0-7Z" /></svg>
        <svg v-else-if="metric.icon === 'temperature'" viewBox="0 0 24 24" aria-hidden="true"><path d="M10 5a2 2 0 1 1 4 0v7.4a4.5 4.5 0 1 1-4 0V5Z" /><path d="M12 8v7" /></svg>
        <svg v-else-if="metric.icon === 'pressure'" viewBox="0 0 24 24" aria-hidden="true"><path d="M5 16a7 7 0 1 1 14 0" /><path d="M12 13l4-4" /><path d="M12 13l2.5-1.2" /></svg>
        <svg v-else viewBox="0 0 24 24" aria-hidden="true"><path d="M12 4c1 0 1.7 1.4 1 2.4l-.2.3 2.8 2.1a3 3 0 0 1 3.8 3.7l2.4 1.1c1 .5 1 2-.1 2.5l-.3.1-2.5 1.2a3 3 0 0 1-3.6 3.7l-1.8 2.6c-.6.9-2 .8-2.5-.1l-.1-.3-1.3-2.7a3 3 0 0 1-3.7-3.8l-2.4-1.1c-1-.5-1-2 .1-2.5l.3-.1 2.5-1.2a3 3 0 0 1 3.6-3.7l1.8-2.6c.4-.6.9-.9 1.4-.9Z" /><circle cx="12" cy="14" r="2.2" /></svg>
      </span>
      <p>{{ metric.name }}</p>
    </div>
    <strong>{{ metric.value }} <small>{{ metric.unit }}</small></strong>
    <svg class="sparkline" viewBox="0 0 140 42" preserveAspectRatio="none" aria-hidden="true">
      <polyline class="spark-line" :points="sparkPolyline(metric.spark)" :style="{ stroke: metric.color }" />
    </svg>
  </article>
</template>

<script setup lang="ts">
import type { MetricCard } from '../../../api/types';

defineProps<{
  metric: MetricCard;
  sparkPolyline: (values: number[]) => string;
}>();
</script>
