import { createRouter,createWebHashHistory } from 'vue-router'

const routes = [
  {
    path: '/',
    name: 'Screen',
    component: () => import('../views/screen/index.vue')
  }
]

const router = createRouter({
    history: createWebHashHistory(),
    routes
})

export default router


