<template>
  <svg class="app-icon" viewBox="0 0 24 24" aria-hidden="true">
    <template v-if="name === 'overview'">
      <rect x="4" y="4" width="6" height="6" rx="1.5" />
      <rect x="14" y="4" width="6" height="6" rx="1.5" />
      <rect x="4" y="14" width="6" height="6" rx="1.5" />
      <rect x="14" y="14" width="6" height="6" rx="1.5" />
    </template>
    <template v-else-if="name === 'diagnostic'">
      <path d="M3 12h4l2-6 5 12 2-6h5" />
    </template>
    <template v-else-if="name === 'logs'">
      <path d="M7 3h7l4 4v14H7z" />
      <path d="M14 3v5h4" />
      <path d="M9.5 12h5M9.5 16h5" />
    </template>
    <template v-else-if="name === 'settings'">
      <path d="M12 4c1 0 1.7 1.4 1 2.4l-.2.3 2.8 2.1a3 3 0 0 1 3.8 3.7l2.4 1.1c1 .5 1 2-.1 2.5l-.3.1-2.5 1.2a3 3 0 0 1-3.6 3.7l-1.8 2.6c-.6.9-2 .8-2.5-.1l-.1-.3-1.3-2.7a3 3 0 0 1-3.7-3.8l-2.4-1.1c-1-.5-1-2 .1-2.5l.3-.1 2.5-1.2a3 3 0 0 1 3.6-3.7l1.8-2.6c.4-.6.9-.9 1.4-.9Z" />
      <circle cx="12" cy="14" r="2.2" />
    </template>
    <template v-else-if="name === 'stack'">
      <rect x="5" y="7" width="14" height="10" rx="1.5" />
      <path d="M7 5v3M10 5v3M13 5v3M16 5v3M7 17v2M10 17v2M13 17v2M16 17v2" />
      <path d="M8 10h8M8 13h8" />
    </template>
    <template v-else-if="name === 'dcdc'">
      <rect x="5" y="5" width="14" height="14" rx="2" />
      <path d="M8 15 16 7M8 9h4M12 15h4" />
      <path d="M8 18h8" />
    </template>
    <template v-else-if="name === 'bus'">
      <path d="M5 9h14v5H5z" />
      <path d="M8 14v5M12 14v5M16 14v5" />
      <path d="M8 6v3M12 6v3M16 6v3" />
    </template>
    <template v-else-if="name === 'error'">
      <path d="M12 3.5 21 20H3z" />
      <path d="M12 9v5M12 17h.01" />
    </template>
    <template v-else-if="name === 'shield'">
      <path d="M12 3 19 6v6c0 4.8-2.8 7.8-7 9-4.2-1.2-7-4.2-7-9V6z" />
      <path d="m8.5 12.2 2.2 2.2 4.8-5" />
    </template>
    <template v-else-if="name === 'counter'">
      <circle cx="12" cy="12" r="8" />
      <path d="M12 8v4l3 2" />
    </template>
    <template v-else-if="name === 'link'">
      <path d="M9.5 14.5 8 16a3.2 3.2 0 0 1-4.5-4.5L6 9a3.2 3.2 0 0 1 4.5 0" />
      <path d="M14.5 9.5 16 8a3.2 3.2 0 0 1 4.5 4.5L18 15a3.2 3.2 0 0 1-4.5 0" />
      <path d="m9 15 6-6" />
    </template>
    <template v-else-if="name === 'play'">
      <circle cx="12" cy="12" r="9" />
      <path class="app-icon-fill" d="M10 8.5 16 12l-6 3.5z" />
    </template>
    <template v-else-if="name === 'stop'">
      <circle cx="12" cy="12" r="9" />
      <rect class="app-icon-fill" x="9" y="9" width="6" height="6" rx="1.2" />
    </template>
    <template v-else-if="name === 'reset'">
      <path d="M18 8a7 7 0 1 0 1 7" />
      <path d="M18 4v4h-4" />
    </template>
    <template v-else-if="name === 'emergency'">
      <circle cx="12" cy="12" r="9" />
      <circle cx="12" cy="12" r="4" />
    </template>
    <template v-else>
      <circle cx="12" cy="12" r="8" />
    </template>
  </svg>
</template>

<script setup lang="ts">
defineProps<{
  name: string;
}>();
</script>
