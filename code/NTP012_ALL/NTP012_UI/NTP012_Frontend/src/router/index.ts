import { createRouter,createWebHashHistory } from 'vue-router'

const routes = [
  {
    path: '/',
    name: 'Screen',
    component: () => import('../views/screen/index.vue')
  },
  {
    path: '/mobile',
    name: 'MobileGateway',
    component: () => import('../views/mobile/index.vue')
  }
]

const router = createRouter({
    history: createWebHashHistory(),
    routes
})

export default router


