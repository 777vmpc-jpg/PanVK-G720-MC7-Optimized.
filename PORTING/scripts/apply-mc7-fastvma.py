#!/usr/bin/env python3
"""Apply the MC7 FastVMA registry to the reconstructed RC4 Mesa source tree."""
from pathlib import Path
import sys

root = Path(sys.argv[1])
def edit(rel, replacements):
    path = root / rel
    text = path.read_text()
    for old, new, label in replacements:
        count = text.count(old)
        if count != 1:
            raise SystemExit(f"{rel}: expected one anchor for {label}, found {count}")
        text = text.replace(old, new, 1)
    path.write_text(text)

edit("src/panfrost/vulkan/panvk_device.h", [
    ('#include "util/simple_mtx.h"\n',
     '#include "util/simple_mtx.h"\n#include "util/rb_tree.h"\n',
     "include rb_tree"),
    ('       simple_mtx_t lock;\n       struct util_vma_heap heap;\n',
     '       simple_mtx_t lock;\n       struct rb_tree host_vma_tree;\n       struct util_vma_heap heap;\n',
     "device VMA tree"),
])

edit("src/panfrost/vulkan/panvk_device_memory.h", [
    ('#include "vk_device_memory.h"\n',
     '#include "vk_device_memory.h"\n#include "util/rb_tree.h"\n',
     "include rb_tree"),
    ('struct panvk_priv_bo;\n',
     'struct panvk_priv_bo;\nstruct panvk_device;\n',
     "device forward declaration"),
    ('   struct pan_kmod_bo *bo;\n',
     '   struct pan_kmod_bo *bo;\n'
     '   struct rb_node host_vma_node;\n'
     '   uintptr_t host_vma_start, host_vma_end;\n'
     '   bool host_vma_registered;\n',
     "memory VMA fields"),
    ('VK_DEFINE_NONDISP_HANDLE_CASTS(panvk_device_memory, vk.base, VkDeviceMemory,\n',
     'bool panvk_host_vma_contains(struct panvk_device *device,\n'
     '                             struct panvk_device_memory *mem,\n'
     '                             const void *address, uint64_t size);\n\n'
     'VK_DEFINE_NONDISP_HANDLE_CASTS(panvk_device_memory, vk.base, VkDeviceMemory,\n',
     "VMA query declaration"),
])

edit("src/panfrost/vulkan/panvk_vX_device.c", [
    ('   simple_mtx_init(&device->as.lock, mtx_plain);\n',
     '   simple_mtx_init(&device->as.lock, mtx_plain);\n'
     '   rb_tree_init(&device->as.host_vma_tree);\n',
     "initialize VMA tree"),
])

helper = r'''
/*
 * MC7 FastVMA registry.
 *
 * This indexes only host mappings created by PanVK for VkDeviceMemory. It is
 * not a replacement for the kernel PROCMAP_QUERY ioctl and must not be used
 * to make claims about arbitrary application mappings.
 *
 * The address-space mutex protects the tree and its mapping lifetimes.
 */
static bool
panvk_host_vma_range_available_locked(struct panvk_device *device,
                                      uintptr_t start, uint64_t size)
{
   if (!size || size > UINTPTR_MAX - start)
      return false;

   const uintptr_t end = start + (uintptr_t)size;
   struct rb_node *node = device->as.host_vma_tree.root;
   while (node) {
      struct panvk_device_memory *other =
         rb_node_data(struct panvk_device_memory, node, host_vma_node);
      if (end <= other->host_vma_start)
         node = node->left;
      else if (start >= other->host_vma_end)
         node = node->right;
      else
         return false;
   }
   return true;
}

static bool
panvk_host_vma_insert_locked(struct panvk_device *device,
                             struct panvk_device_memory *mem,
                             uintptr_t start, uint64_t size)
{
   if (!size || size > UINTPTR_MAX - start || mem->host_vma_registered)
      return false;

   const uintptr_t end = start + (uintptr_t)size;
   struct rb_node *parent = NULL;
   struct rb_node *node = device->as.host_vma_tree.root;
   bool insert_left = false;

   while (node) {
      struct panvk_device_memory *other =
         rb_node_data(struct panvk_device_memory, node, host_vma_node);
      parent = node;
      if (end <= other->host_vma_start) {
         insert_left = true;
         node = node->left;
      } else if (start >= other->host_vma_end) {
         insert_left = false;
         node = node->right;
      } else {
         return false;
      }
   }

   mem->host_vma_start = start;
   mem->host_vma_end = end;
   mem->host_vma_registered = true;
   rb_tree_insert_at(&device->as.host_vma_tree, parent,
                     &mem->host_vma_node, insert_left);
   return true;
}

static void
panvk_host_vma_remove(struct panvk_device *device,
                      struct panvk_device_memory *mem)
{
   simple_mtx_lock(&device->as.lock);
   if (mem->host_vma_registered) {
      rb_tree_remove(&device->as.host_vma_tree, &mem->host_vma_node);
      mem->host_vma_registered = false;
      mem->host_vma_start = mem->host_vma_end = 0;
   }
   simple_mtx_unlock(&device->as.lock);
}

bool
panvk_host_vma_contains(struct panvk_device *device,
                        struct panvk_device_memory *mem,
                        const void *address, uint64_t size)
{
   const uintptr_t start = (uintptr_t)address;
   if (!address || !size || size > UINTPTR_MAX - start)
      return false;

   const uintptr_t end = start + (uintptr_t)size;
   bool found = false;
   simple_mtx_lock(&device->as.lock);
   struct rb_node *node = device->as.host_vma_tree.root;
   while (node) {
      struct panvk_device_memory *entry =
         rb_node_data(struct panvk_device_memory, node, host_vma_node);
      if (start < entry->host_vma_start) {
         node = node->left;
      } else if (start >= entry->host_vma_end) {
         node = node->right;
      } else {
         found = entry == mem && end <= entry->host_vma_end;
         break;
      }
   }
   simple_mtx_unlock(&device->as.lock);
   return found;
}

static void *
panvk_host_vma_map(struct panvk_device *device,
                   struct panvk_device_memory *mem, int prot, int flags,
                   void *requested_address)
{
   const uint64_t size = pan_kmod_bo_size(mem->bo);
   simple_mtx_lock(&device->as.lock);

   /* MAP_FIXED must not replace another mapping already owned by PanVK. */
   if (requested_address &&
       !panvk_host_vma_range_available_locked(
          device, (uintptr_t)requested_address, size)) {
      simple_mtx_unlock(&device->as.lock);
      errno = EEXIST;
      return MAP_FAILED;
   }

   void *address =
      pan_kmod_bo_mmap(mem->bo, prot, flags, requested_address);
   if (address != MAP_FAILED &&
       !panvk_host_vma_insert_locked(device, mem, (uintptr_t)address, size)) {
      ASSERTED int ret = pan_kmod_bo_munmap(mem->bo, address, size);
      assert(!ret);
      address = MAP_FAILED;
      errno = EEXIST;
   }

   simple_mtx_unlock(&device->as.lock);
   return address;
}
'''
edit("src/panfrost/vulkan/panvk_device_memory.c", [
    ('   if (mem == NULL)\n'
     '      return panvk_error(device, VK_ERROR_OUT_OF_HOST_MEMORY);\n\n',
     '   if (mem == NULL)\n'
     '      return panvk_error(device, VK_ERROR_OUT_OF_HOST_MEMORY);\n\n'
     '   mem->host_vma_registered = false;\n'
     '   mem->host_vma_start = mem->host_vma_end = 0;\n\n',
     "initialize VMA metadata"),
    ('#include "genxml/decode.h"\n',
     '#include <errno.h>\n#include <stdint.h>\n\n#include "genxml/decode.h"\n',
     "standard includes"),
    ('#include "vk_log.h"\n',
     '#include "vk_log.h"\n' + helper + '\n',
     "FastVMA implementation"),
    ('   if (mem->addr.host) {\n'
     '      ASSERTED int ret = pan_kmod_bo_munmap(mem->bo, mem->addr.host,\n'
     '                                            pan_kmod_bo_size(mem->bo));\n'
     '      assert(!ret);\n'
     '   }\n',
     '   if (mem->addr.host) {\n'
     '      ASSERTED int ret = pan_kmod_bo_munmap(mem->bo, mem->addr.host,\n'
     '                                            pan_kmod_bo_size(mem->bo));\n'
     '      assert(!ret);\n'
     '      panvk_host_vma_remove(device, mem);\n'
     '   }\n',
     "unregister freed mapping"),
    ('   void *addr =\n'
     '      pan_kmod_bo_mmap(mem->bo, PROT_READ | PROT_WRITE, map_flags, host_addr);\n',
     '   void *addr = panvk_host_vma_map(device, mem, PROT_READ | PROT_WRITE,\n'
     '                                   map_flags, host_addr);\n',
     "register map"),
    ('   mem->addr.host = NULL;\n',
     '   panvk_host_vma_remove(device, mem);\n'
     '   mem->addr.host = NULL;\n',
     "unregister unmap"),
    ('      VK_FROM_HANDLE(panvk_device_memory, memory, r->memory);\n\n'
     '      pan_kmod_queue_bo_map_sync(\n'
     '         memory->bo, r->offset, (char *)memory->addr.host + r->offset,\n'
     '         vk_device_memory_range(&memory->vk, r->offset, r->size), type);\n',
     '      VK_FROM_HANDLE(panvk_device_memory, memory, r->memory);\n\n'
     '      const uint64_t range_size =\n'
     '         vk_device_memory_range(&memory->vk, r->offset, r->size);\n'
     '      const uintptr_t host_base = (uintptr_t)memory->addr.host;\n'
     '      if (!memory->addr.host || r->offset > UINTPTR_MAX - host_base ||\n'
     '          !panvk_host_vma_contains(device, memory,\n'
     '                                   (const void *)(host_base + r->offset),\n'
     '                                   range_size))\n'
     '         return panvk_errorf(device, VK_ERROR_MEMORY_MAP_FAILED,\n'
     '                             "Mapped range is absent from the PanVK FastVMA registry.");\n\n'
     '      pan_kmod_queue_bo_map_sync(\n'
     '         memory->bo, r->offset, (char *)memory->addr.host + r->offset,\n'
     '         range_size, type);\n',
     "validate sync range"),
])
print("MC7 FastVMA source integration applied successfully")
