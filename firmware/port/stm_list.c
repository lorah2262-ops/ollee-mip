/* interrupts stay masked in this firmware, so no critical sections are needed */
#include "stm_list.h"
void LST_init_head(tListNode *h) { h->next = h; h->prev = h; }
uint8_t LST_is_empty(tListNode *h) { return h->next == h; }
void LST_insert_head(tListNode *h, tListNode *n) { n->next = h->next; n->prev = h; h->next = n; n->next->prev = n; }
void LST_insert_tail(tListNode *h, tListNode *n) { n->next = h; n->prev = h->prev; h->prev = n; n->prev->next = n; }
void LST_remove_node(tListNode *n) { n->prev->next = n->next; n->next->prev = n->prev; }
void LST_remove_head(tListNode *h, tListNode **n) { *n = h->next; LST_remove_node(h->next); }
void LST_remove_tail(tListNode *h, tListNode **n) { *n = h->prev; LST_remove_node(h->prev); }
void LST_insert_node_after(tListNode *n, tListNode *r) { n->next = r->next; n->prev = r; r->next = n; n->next->prev = n; }
void LST_insert_node_before(tListNode *n, tListNode *r) { n->next = r; n->prev = r->prev; r->prev = n; n->prev->next = n; }
int LST_get_size(tListNode *h) { int s = 0; for (tListNode *t = h->next; t != h; t = t->next) s++; return s; }
void LST_get_next_node(tListNode *r, tListNode **n) { *n = r->next; }
void LST_get_prev_node(tListNode *r, tListNode **n) { *n = r->prev; }
