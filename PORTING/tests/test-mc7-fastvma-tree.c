#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "util/rb_tree.h"

struct region {
   struct rb_node node;
   uintptr_t start, end;
   unsigned id;
};

static bool
insert_region(struct rb_tree *tree, struct region *r)
{
   if (r->start >= r->end)
      return false;
   struct rb_node *parent = NULL, *node = tree->root;
   bool left = false;
   while (node) {
      struct region *other = rb_node_data(struct region, node, node);
      parent = node;
      if (r->end <= other->start) {
         left = true;
         node = node->left;
      } else if (r->start >= other->end) {
         left = false;
         node = node->right;
      } else {
         return false;
      }
   }
   rb_tree_insert_at(tree, parent, &r->node, left);
   return true;
}

static struct region *
lookup(struct rb_tree *tree, uintptr_t start, uintptr_t end)
{
   struct rb_node *node = tree->root;
   while (node) {
      struct region *r = rb_node_data(struct region, node, node);
      if (start < r->start)
         node = node->left;
      else if (start >= r->end)
         node = node->right;
      else
         return end <= r->end ? r : NULL;
   }
   return NULL;
}

int main(void)
{
   struct rb_tree tree;
   rb_tree_init(&tree);
   enum { N = 4096 };
   static struct region regions[N];

   for (unsigned i = 0; i < N; i++) {
      regions[i].start = (uintptr_t)i * 8192 + 4096;
      regions[i].end = regions[i].start + 4096;
      regions[i].id = i;
      assert(insert_region(&tree, &regions[i]));
   }

   for (unsigned i = 0; i < N; i++) {
      struct region *r = lookup(&tree, regions[i].start + 64,
                                regions[i].start + 128);
      assert(r == &regions[i] && r->id == i);
      assert(lookup(&tree, regions[i].start - 1,
                    regions[i].start + 1) == NULL);
      assert(lookup(&tree, regions[i].end - 8,
                    regions[i].end + 1) == NULL);
   }

   /* Adjacent regions are legal; overlapping regions are not. */
   struct region adjacent = {.start = 4096 + 4096, .end = 4096 + 8192};
   assert(insert_region(&tree, &adjacent));
   struct region overlap = {.start = 4096 + 100, .end = 4096 + 200};
   assert(!insert_region(&tree, &overlap));

   for (unsigned i = 0; i < N; i += 2)
      rb_tree_remove(&tree, &regions[i].node);
   for (unsigned i = 0; i < N; i++) {
      struct region *r = lookup(&tree, regions[i].start, regions[i].start + 1);
      assert((i & 1) ? r == &regions[i] : r == NULL);
   }
   for (unsigned i = 1; i < N; i += 2)
      rb_tree_remove(&tree, &regions[i].node);
   rb_tree_remove(&tree, &adjacent.node);
   assert(rb_tree_is_empty(&tree));
   puts("MC7 FastVMA interval tree: 4096 inserts/lookups, overlap, boundary and removal tests passed");
   return 0;
}
